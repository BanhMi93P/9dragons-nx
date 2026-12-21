/* vapk.c -- see vapk.h. Layout of the virtual archive:
 *   [LFH0][data0][LFH1][data1]...[central directory][EOCD]
 * Local headers and the directory are synthesised; file data is read from the
 * real files under <install_root>/assets on demand. Entries are STORED, CRC=0.
 * Limits: classic (non-zip64) ZIP, so < 4 GiB total and < 65536 files.
 */
#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <pthread.h>

#include "vapk.h"
#include "android_fs.h"
#include "config.h"
#include "nd_datapack.h"
#include "util.h"

#include <sys/types.h>
ssize_t nx_ipc_read(int fd, void *buf, size_t n);

typedef struct { uint64_t size, lfh_off; uint32_t name_off; uint16_t nlen, rlen; } Ent;

static Ent *g_ents; static size_t g_n, g_cap;
static char *g_names; static size_t g_names_len, g_names_cap;   /* "assets/<rel>\0" pool */
static uint8_t *g_tail; static size_t g_tail_len;
static uint64_t g_cd_off, g_total;
static int g_state;                                             /* 0 new, 1 ok, -1 failed */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

/* In-RAM asset existence/dir/size hash table (lock-free read-only after build) */
#define VAPK_HT_SIZE 32768u
typedef struct {
  uint64_t hash;
  uint64_t size;
  uint32_t name_off;
  uint8_t  used;
  uint8_t  is_dir;
} VapkHtSlot;
static VapkHtSlot g_ht[VAPK_HT_SIZE];
static char      *g_dir_names = NULL;
static size_t     g_dir_len = 0, g_dir_cap = 0;

static uint64_t vapk_fnv1a(const char *s) {
  uint64_t h = 1469598103934665603ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= *p;
    h *= 1099511628211ULL;
  }
  return h ? h : 1ULL;
}

static void ht_insert_ent(const char *name, uint32_t name_off, uint64_t size, int is_dir) {
  uint64_t h = vapk_fnv1a(name);
  uint32_t idx = (uint32_t)(h & (VAPK_HT_SIZE - 1u));
  for (uint32_t probe = 0; probe < VAPK_HT_SIZE; probe++) {
    VapkHtSlot *sl = &g_ht[idx];
    if (!sl->used) {
      sl->hash = h;
      sl->size = size;
      sl->name_off = name_off;
      sl->is_dir = (uint8_t)(is_dir ? 1 : 0);
      sl->used = 1;
      return;
    }
    const char *existing = sl->is_dir ? (g_dir_names + sl->name_off) : (g_names + sl->name_off);
    if (sl->hash == h && strcmp(existing, name) == 0) {
      return;
    }
    idx = (idx + 1u) & (VAPK_HT_SIZE - 1u);
  }
}

static void ht_insert_dir(const char *dir) {
  uint64_t h = vapk_fnv1a(dir);
  uint32_t idx = (uint32_t)(h & (VAPK_HT_SIZE - 1u));
  for (uint32_t probe = 0; probe < VAPK_HT_SIZE; probe++) {
    VapkHtSlot *sl = &g_ht[idx];
    if (!sl->used) {
      size_t nl = strlen(dir);
      while (g_dir_len + nl + 1 > g_dir_cap) {
        g_dir_cap = g_dir_cap ? g_dir_cap * 2 : 8192;
        g_dir_names = realloc(g_dir_names, g_dir_cap);
      }
      uint32_t off = (uint32_t)g_dir_len;
      memcpy(g_dir_names + off, dir, nl + 1);
      g_dir_len += nl + 1;
      sl->hash = h;
      sl->size = 0;
      sl->name_off = off;
      sl->is_dir = 1;
      sl->used = 1;
      return;
    }
    const char *existing = sl->is_dir ? (g_dir_names + sl->name_off) : (g_names + sl->name_off);
    if (sl->hash == h && strcmp(existing, dir) == 0) {
      return;
    }
    idx = (idx + 1u) & (VAPK_HT_SIZE - 1u);
  }
}

static void build_lookup_ht(void) {
  memset(g_ht, 0, sizeof(g_ht));
  g_dir_len = 0;
  ht_insert_dir("assets");
  char tmp[ANDROID_PATH_MAX];
  for (size_t i = 0; i < g_n; i++) {
    const Ent *e = &g_ents[i];
    const char *name = g_names + e->name_off;
    ht_insert_ent(name, e->name_off, e->size, 0);
    snprintf(tmp, sizeof(tmp), "%s", name);
    char *slash = strrchr(tmp, '/');
    while (slash && slash > tmp + 6) { /* keep ancestor dirs under assets/ */
      *slash = '\0';
      ht_insert_dir(tmp);
      slash = strrchr(tmp, '/');
    }
  }
}

#define MAXFD 256
static uint8_t  g_isv[MAXFD];
static int64_t  g_pos[MAXFD];

#define CACHE 24
#define VAPK_RA_WIN (256u * 1024u)
static struct {
  int idx;
  int fd;
  uint8_t *buf;
  uint64_t base;
  size_t   len;
} g_cache[CACHE];
static int g_cache_next;

static void put16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = v >> (8 * i); }

static void add_ent(const char *rel, uint64_t size) {
  char full[ANDROID_PATH_MAX];
  int nl = snprintf(full, sizeof(full), "assets/%s", rel);
  if (nl <= 0 || nl >= (int)sizeof(full) || nl > 0xFFFF) return;
  if (g_n == g_cap) { g_cap = g_cap ? g_cap * 2 : 1024; g_ents = realloc(g_ents, g_cap * sizeof(Ent)); }
  while (g_names_len + nl + 1 > g_names_cap) { g_names_cap = g_names_cap ? g_names_cap * 2 : 65536; g_names = realloc(g_names, g_names_cap); }
  memcpy(g_names + g_names_len, full, nl + 1);
  Ent *e = &g_ents[g_n++];
  e->size = size; e->name_off = (uint32_t)g_names_len; e->nlen = (uint16_t)nl; e->rlen = (uint16_t)(nl - 7); e->lfh_off = 0;
  g_names_len += nl + 1;
}

static void scan(const char *rel) {            /* rel: "" or "bin/Data" */
  char dir[ANDROID_PATH_MAX];
  snprintf(dir, sizeof(dir), "%s/assets%s%s", config.install_root, rel[0] ? "/" : "", rel);
  DIR *d = opendir(dir);
  if (!d) return;
  struct dirent *de;
  while ((de = readdir(d))) {
    if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
    char r[ANDROID_PATH_MAX], p[ANDROID_PATH_MAX * 2];
    snprintf(r, sizeof(r), "%s%s%s", rel, rel[0] ? "/" : "", de->d_name);
    snprintf(p, sizeof(p), "%s/assets/%s", config.install_root, r);
    struct stat st;
    if (stat(p, &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) scan(r);
    else if (S_ISREG(st.st_mode)) add_ent(r, (uint64_t)st.st_size);
  }
  closedir(d);
}

static int load_index(void) {
  char path[ANDROID_PATH_MAX * 2];
  snprintf(path, sizeof(path), "%s/assets/vapk_index.txt", config.install_root);
  FILE *f = fopen(path, "r");
  if (!f) return 0;

  char *io_buf = malloc(65536);
  if (io_buf) setvbuf(f, io_buf, _IOFBF, 65536);

  char line[ANDROID_PATH_MAX + 64];
  while (fgets(line, sizeof(line), f)) {
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = '\0';
    uint64_t sz = strtoull(line, NULL, 10);
    char *rel = tab + 1;
    size_t len = strlen(rel);
    while (len > 0 && (rel[len - 1] == '\n' || rel[len - 1] == '\r')) rel[--len] = '\0';
    if (!len || !strcmp(rel, "vapk_index.txt")) continue;
    add_ent(rel, sz);
  }

  fclose(f);
  free(io_buf);
  return g_n > 0;
}

static int upsert_ent(const char *rel, uint64_t size) {
  char full[ANDROID_PATH_MAX];
  int nl = snprintf(full, sizeof(full), "assets/%s", rel);
  if (nl <= 0 || nl >= (int)sizeof(full) || nl > 0xFFFF) return 0;
  for (size_t i = 0; i < g_n; i++) {
    if (g_ents[i].nlen == (uint16_t)nl && strcmp(g_names + g_ents[i].name_off, full) == 0) {
      if (g_ents[i].size != size) {
        g_ents[i].size = size;
        return 1;
      }
      return 0;
    }
  }
  add_ent(rel, size);
  return 2;
}

static void sync_loose_bin_data(void) {
  char dir[ANDROID_PATH_MAX];
  snprintf(dir, sizeof(dir), "%s/assets/bin/Data", config.install_root);
  DIR *d = opendir(dir);
  if (!d) return;
  int added = 0, resized = 0;
  struct dirent *de;
  while ((de = readdir(d))) {
    const char *nm = de->d_name;
    if (!nm[0] || nm[0] == '.') continue;
    size_t nlen = strlen(nm);
    if (nlen > 4 && strcmp(nm + nlen - 4, ".tmp") == 0) continue;
    char r[ANDROID_PATH_MAX], p[ANDROID_PATH_MAX * 2];
    int rl = snprintf(r, sizeof(r), "bin/Data/%s", nm);
    int pl = snprintf(p, sizeof(p), "%s/%s", dir, nm);
    if (rl <= 0 || rl >= (int)sizeof(r) || pl <= 0 || pl >= (int)sizeof(p)) continue;
    struct stat st;
    if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
    int rc = upsert_ent(r, (uint64_t)st.st_size);
    if (rc == 2) added++;
    else if (rc == 1) resized++;
  }
  closedir(d);
  if (added || resized) {
    debugPrintf("vapk: synced loose bin/Data (+%d added, %d resized)\n", added, resized);
  }
}

static void sync_loose_packs(void) {
  char dir[ANDROID_PATH_MAX];
  snprintf(dir, sizeof(dir), "%s/assets/packs", config.install_root);
  DIR *d = opendir(dir);
  if (!d) return;
  int added = 0, resized = 0;
  struct dirent *de;
  while ((de = readdir(d))) {
    const char *nm = de->d_name;
    if (!nm[0] || nm[0] == '.') continue;
    size_t nlen = strlen(nm);
    if (nlen > 4 && strcmp(nm + nlen - 4, ".tmp") == 0) continue;
    char r[ANDROID_PATH_MAX], p[ANDROID_PATH_MAX * 2];
    int rl = snprintf(r, sizeof(r), "packs/%s", nm);
    int pl = snprintf(p, sizeof(p), "%s/%s", dir, nm);
    if (rl <= 0 || rl >= (int)sizeof(r) || pl <= 0 || pl >= (int)sizeof(p)) continue;
    struct stat st;
    if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
    int rc = upsert_ent(r, (uint64_t)st.st_size);
    if (rc == 2) added++;
    else if (rc == 1) resized++;
  }
  closedir(d);
  if (added || resized) {
    debugPrintf("vapk: synced loose packs (+%d added, %d resized)\n", added, resized);
  }
}

static void build(void) {
  if (g_state) return;
  int from_idx = load_index();
  if (!from_idx) scan("");
  if (from_idx) {
    sync_loose_bin_data();
    sync_loose_packs();
  }
  if (!g_n) { debugPrintf("vapk: no files under %s/assets\n", config.install_root); g_state = -1; return; }
  uint64_t off = 0;
  for (size_t i = 0; i < g_n; i++) { g_ents[i].lfh_off = off; off += 30 + g_ents[i].nlen + g_ents[i].size; }
  g_cd_off = off;
  size_t cd = 0;
  for (size_t i = 0; i < g_n; i++) cd += 46 + g_ents[i].nlen;
  g_tail_len = cd + 22;
  g_tail = calloc(1, g_tail_len);
  uint8_t *p = g_tail;
  for (size_t i = 0; i < g_n; i++) {
    const Ent *e = &g_ents[i];
    put32(p, 0x02014b50); put16(p + 4, 20); put16(p + 6, 20); put16(p + 8, 0); put16(p + 10, 0);
    put16(p + 12, 0); put16(p + 14, 0x21); put32(p + 16, 0); put32(p + 20, (uint32_t)e->size);
    put32(p + 24, (uint32_t)e->size); put16(p + 28, e->nlen); put16(p + 30, 0); put16(p + 32, 0);
    put16(p + 34, 0); put16(p + 36, 0); put32(p + 38, 0); put32(p + 42, (uint32_t)e->lfh_off);
    memcpy(p + 46, g_names + e->name_off, e->nlen);
    p += 46 + e->nlen;
  }
  put32(p, 0x06054b50); put16(p + 4, 0); put16(p + 6, 0);
  put16(p + 8, (uint16_t)g_n); put16(p + 10, (uint16_t)g_n);
  put32(p + 12, (uint32_t)cd); put32(p + 16, (uint32_t)g_cd_off); put16(p + 20, 0);
  g_total = g_cd_off + g_tail_len;
  if (g_total > 0xFFFFFFFFull) debugPrintf("vapk: WARNING total %llu bytes exceeds 4 GiB (no zip64)\n", (unsigned long long)g_total);
  if (g_n > 0xFFFF) debugPrintf("vapk: WARNING %zu files exceeds 65535 (no zip64)\n", g_n);
  for (int i = 0; i < CACHE; i++) g_cache[i].idx = -1;
  build_lookup_ht();
  debugPrintf("vapk: %zu files, %llu bytes virtual (%s)\n",
              g_n, (unsigned long long)g_total, from_idx ? "index" : "scan");
  g_state = 1;
}

int vapk_lookup_asset(const char *path, int *is_dir_out, uint64_t *size_out) {
  if (g_state <= 0 || !path || !path[0]) return -1;
  const char *p = path;
  const char *root = config.install_root;
  size_t rlen = strlen(root);
  if (rlen > 0 && strncmp(p, root, rlen) == 0 && p[rlen] == '/') {
    p += rlen + 1;
  } else {
    const char *colon = strchr(p, ':');
    if (colon && colon[1] == '/') {
      const char *in = colon + 1;
      if (rlen > 0) {
        const char *rc = strchr(root, ':');
        const char *rsub = rc ? rc + 1 : root;
        size_t rslen = strlen(rsub);
        if (rslen > 0 && strncmp(in, rsub, rslen) == 0 && in[rslen] == '/') {
          p = in + rslen + 1;
        }
      }
    }
  }
  while (p[0] == '.' && p[1] == '/') p += 2;
  while (p[0] == '/') p++;

  if (strcmp(p, "assets") != 0 && strncmp(p, "assets/", 7) != 0) return -1;

  char norm[ANDROID_PATH_MAX];
  size_t j = 0;
  for (size_t i = 0; p[i] && j + 1 < sizeof(norm); i++) {
    if (p[i] == '/' && j > 0 && norm[j - 1] == '/') continue;
    norm[j++] = p[i];
  }
  while (j > 1 && norm[j - 1] == '/') j--;
  norm[j] = '\0';

  if (strcmp(norm, "assets/vapk_index.txt") == 0 ||
      strcmp(norm, "assets/bin/data_pack.bin") == 0 ||
      strcmp(norm, "assets/bin/Data/boot.config") == 0) {
    return -1;
  }

  uint64_t h = vapk_fnv1a(norm);
  uint32_t idx = (uint32_t)(h & (VAPK_HT_SIZE - 1u));
  for (uint32_t probe = 0; probe < VAPK_HT_SIZE; probe++) {
    const VapkHtSlot *sl = &g_ht[idx];
    if (!sl->used) return 0; /* definitely not inside assets/ -> ENOENT without SD stat */
    if (sl->hash == h) {
      const char *nm = sl->is_dir ? (g_dir_names + sl->name_off) : (g_names + sl->name_off);
      if (strcmp(nm, norm) == 0) {
        if (is_dir_out) *is_dir_out = sl->is_dir;
        if (size_out) *size_out = sl->size;
        return 1;
      }
    }
    idx = (idx + 1u) & (VAPK_HT_SIZE - 1u);
  }
  return 0;
}

int vapk_ready(void) { pthread_mutex_lock(&g_lock); build(); int r = g_state > 0; pthread_mutex_unlock(&g_lock); return r; }
uint64_t vapk_size(void) { return g_total; }
int vapk_is_path(const char *p) { return p && !strcmp(p, android_apk_path()); }

static int find_ent(uint64_t off) {              /* last entry with lfh_off <= off */
  size_t lo = 0, hi = g_n;
  while (lo + 1 < hi) { size_t mid = (lo + hi) / 2; if (g_ents[mid].lfh_off <= off) lo = mid; else hi = mid; }
  return (int)lo;
}

static int real_slot(int idx) {
  for (int i = 0; i < CACHE; i++) if (g_cache[i].idx == idx) return i;
  char p[ANDROID_PATH_MAX * 2];
  snprintf(p, sizeof(p), "%s/%s", config.install_root, g_names + g_ents[idx].name_off);
  int fd = open(p, O_RDONLY);
  { static int nlog; if (fd < 0 || nlog < 150) { nlog++; debugPrintf("[vapk] open %s -> %s\n", g_names + g_ents[idx].name_off, fd < 0 ? "FAIL" : "ok"); } }
  if (fd < 0) return -1;
  int s = g_cache_next++ % CACHE;
  if (g_cache[s].idx >= 0) close(g_cache[s].fd);
  if (!g_cache[s].buf) g_cache[s].buf = malloc(VAPK_RA_WIN);
  g_cache[s].idx = idx;
  g_cache[s].fd = fd;
  g_cache[s].base = 0;
  g_cache[s].len = 0;
  return s;
}

/* caller holds g_lock */
uint64_t g_vapk_bytes, g_vapk_reads, g_vapk_lastoff;
static ssize_t vread_impl(uint64_t off, uint8_t *dst, size_t n);
static ssize_t vread(uint64_t off, uint8_t *dst, size_t n) {
  g_vapk_reads++; g_vapk_lastoff = off; g_vapk_bytes += n;
  ssize_t r = vread_impl(off, dst, n);
  static int nl, nbig;
  if (r != (ssize_t)n && nl < 40) { nl++; debugPrintf("[vapk] SHORT/ERR read off=%llu n=%zu -> %zd\n", (unsigned long long)off, n, r); }
  else if (n >= 4096 && nbig < 120) { nbig++; debugPrintf("[vapk] big read off=%llu n=%zu\n", (unsigned long long)off, n); }
  return r;
}
static ssize_t vread_impl(uint64_t off, uint8_t *dst, size_t n) {
  size_t done = 0;
  while (done < n && off < g_total) {
    size_t want = n - done;
    if (off >= g_cd_off) {
      size_t o = (size_t)(off - g_cd_off), c = g_tail_len - o;
      if (c > want) c = want;
      memcpy(dst + done, g_tail + o, c);
      done += c; off += c; continue;
    }
    int idx = find_ent(off);
    if (idx < 0 || (size_t)idx >= g_n) break; /* never index the entry table blind */
    const Ent *e = &g_ents[idx];
    uint64_t rel = off - e->lfh_off;
    size_t hl = 30 + e->nlen;
    if (rel < hl) {
      uint8_t h[30 + 1024];
      if (e->nlen > 1024) return -1;
      put32(h, 0x04034b50); put16(h + 4, 20); put16(h + 6, 0); put16(h + 8, 0); put16(h + 10, 0);
      put16(h + 12, 0x21); put32(h + 14, 0); put32(h + 18, (uint32_t)e->size); put32(h + 22, (uint32_t)e->size);
      put16(h + 26, e->nlen); put16(h + 28, 0);
      memcpy(h + 30, g_names + e->name_off, e->nlen);
      size_t c = hl - (size_t)rel; if (c > want) c = want;
      memcpy(dst + done, h + rel, c);
      done += c; off += c; continue;
    }
    uint64_t d = rel - hl;
    size_t c = (size_t)(e->size - d); if (c > want) c = want;
    if (c) {
      const char *ename = g_names + e->name_off;
      if (nd_dpk_ready() && strncmp(ename, "assets/bin/Data/", 16) == 0) {
        ssize_t dr = nd_dpk_pread_by_rel(ename + 7, dst + done, c, d);
        if (dr >= 0) {
          if (dr == 0) return done ? (ssize_t)done : 0;
          done += (size_t)dr;
          off += (uint64_t)dr;
          continue;
        }
      }
      int si = real_slot(idx);
      if (si < 0) return done ? (ssize_t)done : -1;
      int fd = g_cache[si].fd;
      if (!g_cache[si].buf) {
        if (lseek(fd, (off_t)d, SEEK_SET) < 0) return done ? (ssize_t)done : -1;
        ssize_t r = nx_ipc_read(fd, dst + done, c);   /* dst may be code memory: see libc_shim.c */
        if (r <= 0) return done ? (ssize_t)done : -1;
        done += (size_t)r; off += (uint64_t)r;
      } else {
        if (g_cache[si].len == 0 || d < g_cache[si].base || d >= g_cache[si].base + g_cache[si].len) {
          uint64_t fbase = (e->size <= VAPK_RA_WIN) ? 0 : (d & ~(uint64_t)4095ull);
          uint64_t rem = e->size - fbase;
          size_t want = rem < VAPK_RA_WIN ? (size_t)rem : VAPK_RA_WIN;
          if (lseek(fd, (off_t)fbase, SEEK_SET) < 0) return done ? (ssize_t)done : -1;
          size_t r = 0;
          while (r < want) {
            ssize_t k = read(fd, g_cache[si].buf + r, want - r);
            if (k <= 0) break;
            r += (size_t)k;
          }
          if (r == 0) return done ? (ssize_t)done : -1;
          g_cache[si].base = fbase;
          g_cache[si].len = r;
        }
        size_t avail = (size_t)((g_cache[si].base + g_cache[si].len) - d);
        if (avail == 0) return done ? (ssize_t)done : -1;
        if (avail < c) c = avail;
        memcpy(dst + done, g_cache[si].buf + (d - g_cache[si].base), c);
        done += c; off += c;
      }
    } else {
      /* zero-length file: next byte belongs to the following entry */
      off = e->lfh_off + hl + e->size;
      if (off >= g_total) break;
    }
  }
  return (ssize_t)done;
}

int vapk_open(void) {
  if (!vapk_ready()) { errno = ENOENT; return -1; }
  int fd = open(CONFIG_NAME, O_RDONLY);               /* reserve a real fd number */
  if (fd < 0) { char p[ANDROID_PATH_MAX * 2]; snprintf(p, sizeof(p), "%s/%s", config.install_root, g_names + g_ents[0].name_off); fd = open(p, O_RDONLY); }
  if (fd < 0 || fd >= MAXFD) { if (fd >= 0) close(fd); errno = EMFILE; return -1; }
  pthread_mutex_lock(&g_lock);
  g_isv[fd] = 1; g_pos[fd] = 0;
  pthread_mutex_unlock(&g_lock);
  return fd;
}

int vapk_is_fd(int fd) { return fd >= 0 && fd < MAXFD && g_isv[fd]; }

ssize_t vapk_read(int fd, void *buf, size_t n) {
  pthread_mutex_lock(&g_lock);
  ssize_t r = vread((uint64_t)g_pos[fd], buf, n);
  if (r > 0) g_pos[fd] += r;
  pthread_mutex_unlock(&g_lock);
  return r;
}

ssize_t vapk_pread(int fd, void *buf, size_t n, off_t off) {
  if (off < 0) { errno = EINVAL; return -1; }
  pthread_mutex_lock(&g_lock);
  ssize_t r = vread((uint64_t)off, (uint8_t *)buf, n);
  pthread_mutex_unlock(&g_lock);
  return r;
}

off_t vapk_lseek(int fd, off_t off, int whence) {
  pthread_mutex_lock(&g_lock);
  int64_t np = whence == SEEK_SET ? off : whence == SEEK_CUR ? g_pos[fd] + off : (int64_t)g_total + off;
  if (np < 0) { pthread_mutex_unlock(&g_lock); errno = EINVAL; return -1; }
  g_pos[fd] = np;
  pthread_mutex_unlock(&g_lock);
  return (off_t)np;
}

int vapk_close(int fd) {
  pthread_mutex_lock(&g_lock);
  g_isv[fd] = 0;
  pthread_mutex_unlock(&g_lock);
  return close(fd);
}

/* ---- FILE* view (fopencookie) ---- */
typedef struct { uint64_t pos; } Cookie;
static ssize_t ck_read(void *c, char *buf, size_t n) {
  Cookie *k = c;
  pthread_mutex_lock(&g_lock);
  ssize_t r = vread(k->pos, (uint8_t *)buf, n);
  if (r > 0) k->pos += r;
  pthread_mutex_unlock(&g_lock);
  return r < 0 ? -1 : r;
}
static int ck_seek(void *c, off_t *off, int whence) {
  Cookie *k = c;
  int64_t np = whence == SEEK_SET ? *off : whence == SEEK_CUR ? (int64_t)k->pos + *off : (int64_t)g_total + *off;
  if (np < 0) return -1;
  k->pos = np; *off = np; return 0;
}
static int ck_close(void *c) { free(c); return 0; }

FILE *vapk_fopen(void) {
  if (!vapk_ready()) { errno = ENOENT; return NULL; }
  Cookie *k = calloc(1, sizeof(*k));
  cookie_io_functions_t f = { ck_read, NULL, ck_seek, ck_close };
  FILE *fp = fopencookie(k, "r", f);
  if (!fp) free(k);
  return fp;
}
