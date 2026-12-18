/* nd_local_http.c -- In-process virtual TCP loopback (127.0.0.1:5080) + HTTP/1.1
 *                    dispatcher + atomic SD card persistence under saves/.
 */
#include "nd_local_http.h"
#include "nd_il2cpp.h"
#include "config.h"
#include "nd_config.h"
#include "debug_log.h"
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#include <switch.h>

#define BIONIC_AF_INET     2
#define BIONIC_AF_INET6    10
#define NEWLIB_AF_INET6    28
#define BIONIC_SOCK_STREAM 1
#define BIONIC_SOL_SOCKET  1
#define BIONIC_SO_ERROR    4
#define BIONIC_O_NONBLOCK  04000
#define BIONIC_FIONBIO     0x5421UL

#define BIONIC_POLLIN      0x0001
#define BIONIC_POLLOUT     0x0004
#define BIONIC_POLLRDNORM  0x0040
#define BIONIC_POLLWRNORM  0x0100

struct bionic_sockaddr_in {
  uint16_t sin_family;
  uint16_t sin_port;
  uint32_t sin_addr;
  uint8_t  sin_zero[8];
};

/* Verified against libunity.so+0x9983a0..0x998480 (ARM64 Android Bionic BSD order) */
struct bionic_addrinfo {
  int32_t  ai_flags;     /* +0  */
  int32_t  ai_family;    /* +4  */
  int32_t  ai_socktype;  /* +8  */
  int32_t  ai_protocol;  /* +12 */
  uint32_t ai_addrlen;   /* +16 */
  uint32_t _pad;         /* +20 */
  char    *ai_canonname; /* +24 */
  void    *ai_addr;      /* +32 */
  void    *ai_next;      /* +40 */
};

struct bionic_pollfd {
  int32_t fd;
  int16_t events;
  int16_t revents;
};

typedef struct {
  int      in_use;
  int      connected;
  int      nonblock;
  uint16_t port_be;
  uint32_t addr_be;

  char    *req_buf;
  size_t   req_len;
  size_t   req_cap;
  int      sent_100;

  char    *resp_buf;
  size_t   resp_len;
  size_t   resp_pos;
  int      resp_ready;
  int      resp_done;
} NdVSock;

static NdVSock          g_socks[ND_VSOCK_MAX];
static Mutex            g_net_mtx;
static Mutex            g_save_io_mtx;
static volatile int     g_save_writes_inflight  = 0;
static volatile uint64_t g_http_last_activity_ns = 0;

static uint64_t nd_http_now_ns(void) {
  return armTicksToNs(armGetSystemTick());
}

static void nd_http_note_activity(void) {
  uint64_t now = nd_http_now_ns();
  __atomic_store_n(&g_http_last_activity_ns, now, __ATOMIC_RELEASE);
}

#define ND_GRANT_Q_CAP 32
static NdOfflineGrant g_grant_q[ND_GRANT_Q_CAP];
static int            g_grant_head = 0;
static int            g_grant_tail = 0;
static Mutex          g_grant_mtx;

void nd_http_enqueue_grant(const char *cat, int32_t id, int32_t qty, int32_t rec, int64_t gold) {
  if ((!cat || !cat[0] || id <= 0 || qty <= 0) && gold <= 0) return;
  mutexLock(&g_grant_mtx);
  int next = (g_grant_tail + 1) % ND_GRANT_Q_CAP;
  if (next != g_grant_head) {
    NdOfflineGrant *g = &g_grant_q[g_grant_tail];
    memset(g, 0, sizeof(*g));
    if (cat && cat[0]) snprintf(g->cat, sizeof(g->cat), "%s", cat);
    g->id = id;
    g->qty = qty;
    g->rec = rec;
    g->gold = gold;
    g_grant_tail = next;
  }
  mutexUnlock(&g_grant_mtx);
}

int nd_http_pop_grant(NdOfflineGrant *out) {
  if (!out) return 0;
  int ok = 0;
  mutexLock(&g_grant_mtx);
  if (g_grant_head != g_grant_tail) {
    *out = g_grant_q[g_grant_head];
    g_grant_head = (g_grant_head + 1) % ND_GRANT_Q_CAP;
    ok = 1;
  }
  mutexUnlock(&g_grant_mtx);
  return ok;
}

/* ---- Persistent SD State (saves/meta.json + saves/characters.json) ---- */
#define MAX_CHARS 16

typedef struct {
  int64_t id;
  char    name[64];
  int     female;
  int     face;
  int     hair;
  int     outfit;
  int     level;
  char    clan[16];
  char    scene[64];
  int64_t revision;
  int64_t createdAt;
  int64_t updatedAt;
  int64_t deletePendingUntil;
  int     pickLook;
} NdCharSummary;

static struct {
  int           loaded;
  int64_t       next_id;
  int64_t       account_rev;
  char          account[64];
  int           char_count;
  NdCharSummary chars[MAX_CHARS];
} g_store;

static inline uint16_t nd_htons(uint16_t v) {
  return (uint16_t)((v << 8) | (v >> 8));
}
static inline uint32_t nd_htonl(uint32_t v) {
  return ((v & 0xffu) << 24) | ((v & 0xff00u) << 8) |
         ((v & 0xff0000u) >> 8) | ((v & 0xff000000u) >> 24);
}

static int64_t now_unix_s(void) {
  time_t t = time(NULL);
  return (t > 1000000000LL) ? (int64_t)t : 1765000000LL;
}

static void saves_path(const char *rel, char *out, size_t cap) {
  snprintf(out, cap, "%s/saves/%s", cp_game_root(), rel);
}

static void ensure_saves_dir(void) {
  char dir[320];
  snprintf(dir, sizeof(dir), "%s/saves", cp_game_root());
  mkdir(dir, 0777);
}

static char *read_whole_file(const char *path, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz < 0) { fclose(f); return NULL; }
  fseek(f, 0, SEEK_SET);
  char *buf = malloc((size_t)sz + 1u);
  if (!buf) { fclose(f); return NULL; }
  size_t rd = sz ? fread(buf, 1, (size_t)sz, f) : 0;
  fclose(f);
  buf[rd] = '\0';
  if (out_len) *out_len = rd;
  return buf;
}

static int is_valid_json_object(const char *buf, size_t len) {
  if (!buf || len < 2) return 0;
  const char *s = buf;
  const char *e = buf + len - 1;
  while (s <= e && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) s++;
  while (e >= s && (*e == ' ' || *e == '\t' || *e == '\r' || *e == '\n')) e--;
  if (s >= e || *s != '{' || *e != '}') return 0;
  int depth = 0, in_str = 0;
  for (const char *p = s; p <= e; p++) {
    char ch = *p;
    if (ch == '\0') return 0;
    if (in_str) {
      if (ch == '\\') {
        if (p + 1 > e) return 0;
        p++;
        continue;
      }
      if (ch == '"') in_str = 0;
    } else {
      if (ch == '"') {
        in_str = 1;
      } else if (ch == '{') {
        depth++;
      } else if (ch == '}') {
        depth--;
        if (depth < 0) return 0;
        if (depth == 0 && p != e) return 0;
      }
    }
  }
  return (!in_str && depth == 0) ? 1 : 0;
}

static int path_is_json(const char *path) {
  if (!path) return 0;
  size_t n = strlen(path);
  return (n >= 5 && strcmp(path + n - 5, ".json") == 0);
}

static int write_atomic_file(const char *path, const void *data, size_t len) {
  __atomic_add_fetch(&g_save_writes_inflight, 1, __ATOMIC_ACQ_REL);
  nd_http_note_activity();
  mutexLock(&g_save_io_mtx);

  ensure_saves_dir();
  char tmp[384], bak[384];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  snprintf(bak, sizeof(bak), "%s.bak", path);

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    mutexUnlock(&g_save_io_mtx);
    __atomic_sub_fetch(&g_save_writes_inflight, 1, __ATOMIC_ACQ_REL);
    return -1;
  }
  size_t wr = len ? fwrite(data, 1, len, f) : 0;
  fflush(f);
  int ferr = ferror(f);
  fclose(f);
  if (wr != len || ferr) {
    remove(tmp);
    mutexUnlock(&g_save_io_mtx);
    __atomic_sub_fetch(&g_save_writes_inflight, 1, __ATOMIC_ACQ_REL);
    return -1;
  }
  fsdevCommitDevice("sdmc");

  size_t cur_len = 0;
  char *cur = read_whole_file(path, &cur_len);
  int cur_valid = (cur && cur_len > 0 && (!path_is_json(path) || is_valid_json_object(cur, cur_len)));
  free(cur);

  if (cur_valid) {
    remove(bak);
    if (rename(path, bak) != 0) {
      LOGW("http", "write_atomic_file: rename(%s -> %s) failed errno=%d", path, bak, errno);
      remove(path);
    }
  } else {
    remove(path);
  }

  if (rename(tmp, path) != 0) {
    LOGW("http", "write_atomic_file: rename(%s -> %s) failed errno=%d; direct fallback", tmp, path, errno);
    FILE *df = fopen(path, "wb");
    if (!df) {
      remove(tmp);
      mutexUnlock(&g_save_io_mtx);
      __atomic_sub_fetch(&g_save_writes_inflight, 1, __ATOMIC_ACQ_REL);
      return -1;
    }
    size_t dwr = len ? fwrite(data, 1, len, df) : 0;
    fflush(df);
    int dferr = ferror(df);
    fclose(df);
    remove(tmp);
    if (dwr != len || dferr) {
      mutexUnlock(&g_save_io_mtx);
      __atomic_sub_fetch(&g_save_writes_inflight, 1, __ATOMIC_ACQ_REL);
      return -1;
    }
  }
  fsdevCommitDevice("sdmc");
  nd_http_note_activity();
  mutexUnlock(&g_save_io_mtx);
  __atomic_sub_fetch(&g_save_writes_inflight, 1, __ATOMIC_ACQ_REL);
  return 0;
}

static char *read_save_json_recovered(const char *path, size_t *out_len) {
  if (out_len) *out_len = 0;
  if (!path) return NULL;

  size_t len = 0;
  char *buf = read_whole_file(path, &len);
  if (buf && is_valid_json_object(buf, len)) {
    if (out_len) *out_len = len;
    return buf;
  }
  free(buf);

  char alt[384];
  snprintf(alt, sizeof(alt), "%s.tmp", path);
  len = 0;
  buf = read_whole_file(alt, &len);
  if (buf && is_valid_json_object(buf, len)) {
    LOGW("http", "Recovered %s from .tmp (%zu bytes)", path, len);
    write_atomic_file(path, buf, len);
    if (out_len) *out_len = len;
    return buf;
  }
  free(buf);

  snprintf(alt, sizeof(alt), "%s.bak", path);
  len = 0;
  buf = read_whole_file(alt, &len);
  if (buf && is_valid_json_object(buf, len)) {
    LOGW("http", "Recovered %s from .bak (%zu bytes)", path, len);
    write_atomic_file(path, buf, len);
    if (out_len) *out_len = len;
    return buf;
  }
  free(buf);
  return NULL;
}

/* ---- Dynamic String Buffer ---- */
typedef struct {
  char  *buf;
  size_t len;
  size_t cap;
} SBuf;

static void sb_append(SBuf *sb, const char *s, size_t n) {
  if (!s || n == 0) return;
  if (sb->len + n + 1 > sb->cap) {
    size_t ncap = sb->cap ? sb->cap * 2 : 512;
    while (ncap < sb->len + n + 1) ncap *= 2;
    char *nb = realloc(sb->buf, ncap);
    if (!nb) return;
    sb->buf = nb;
    sb->cap = ncap;
  }
  memcpy(sb->buf + sb->len, s, n);
  sb->len += n;
  sb->buf[sb->len] = '\0';
}

static void sb_append_cstr(SBuf *sb, const char *s) {
  if (s) sb_append(sb, s, strlen(s));
}

static void sb_append_escaped_json_str(SBuf *sb, const char *s, size_t len) {
  sb_append(sb, "\"", 1);
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    switch (c) {
      case '"':  sb_append(sb, "\\\"", 2); break;
      case '\\': sb_append(sb, "\\\\", 2); break;
      case '\b': sb_append(sb, "\\b", 2); break;
      case '\f': sb_append(sb, "\\f", 2); break;
      case '\n': sb_append(sb, "\\n", 2); break;
      case '\r': sb_append(sb, "\\r", 2); break;
      case '\t': sb_append(sb, "\\t", 2); break;
      default:
        if (c < 0x20) {
          char esc[8];
          snprintf(esc, sizeof(esc), "\\u%04x", c);
          sb_append(sb, esc, 6);
        } else {
          sb_append(sb, (const char *)&c, 1);
        }
        break;
    }
  }
  sb_append(sb, "\"", 1);
}

/* ---- Minimal Safe JSON Field Parsers (for flat objects / string extraction) ---- */
static const char *find_json_key(const char *json, size_t len, const char *key) {
  if (!json || !key) return NULL;
  size_t klen = strlen(key);
  const char *p = json;
  const char *end = json + len;
  int depth = 0;
  int in_str = 0;
  while (p < end) {
    char c = *p;
    if (in_str) {
      if (c == '\\' && p + 1 < end) { p += 2; continue; }
      if (c == '"') in_str = 0;
      p++;
      continue;
    }
    if (c == '{' || c == '[') { depth++; p++; continue; }
    if (c == '}' || c == ']') { if (depth > 0) depth--; p++; continue; }
    if (c == '"') {
      const char *qs = p + 1;
      const char *qe = qs;
      while (qe < end) {
        if (*qe == '\\' && qe + 1 < end) qe += 2;
        else if (*qe == '"') break;
        else qe++;
      }
      if (qe >= end) break;
      if (depth == 1 && (size_t)(qe - qs) == klen && memcmp(qs, key, klen) == 0) {
        const char *q = qe + 1;
        while (q < end && isspace((unsigned char)*q)) q++;
        if (q < end && *q == ':') {
          q++;
          while (q < end && isspace((unsigned char)*q)) q++;
          return q;
        }
      }
      p = qe + 1;
      continue;
    }
    p++;
  }
  return NULL;
}

static void sb_append_utf8(uint32_t cp, SBuf *sb) {
  char u[4];
  if (cp <= 0x7F) {
    u[0] = (char)cp;
    sb_append(sb, u, 1);
  } else if (cp <= 0x7FF) {
    u[0] = (char)(0xC0 | (cp >> 6));
    u[1] = (char)(0x80 | (cp & 0x3F));
    sb_append(sb, u, 2);
  } else if (cp <= 0xFFFF) {
    u[0] = (char)(0xE0 | (cp >> 12));
    u[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    u[2] = (char)(0x80 | (cp & 0x3F));
    sb_append(sb, u, 3);
  } else {
    u[0] = (char)(0xF0 | (cp >> 18));
    u[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    u[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    u[3] = (char)(0x80 | (cp & 0x3F));
    sb_append(sb, u, 4);
  }
}

static int hex4(const char *p, uint32_t *out) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) {
    char c = p[i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
    else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
    else return 0;
  }
  *out = v;
  return 1;
}

/* Allocates unescaped string value for `key`; caller frees. Returns NULL if absent or not string. */
static char *json_get_alloc_string(const char *json, size_t len, const char *key, size_t *out_len) {
  const char *v = find_json_key(json, len, key);
  if (!v || *v != '"') return NULL;
  const char *p = v + 1;
  const char *end = json + len;
  SBuf sb = {0};
  while (p < end) {
    char c = *p;
    if (c == '"') {
      if (!sb.buf) sb_append(&sb, "", 0);
      if (!sb.buf) { sb.buf = calloc(1, 1); sb.len = 0; }
      if (out_len) *out_len = sb.len;
      return sb.buf;
    }
    if (c == '\\' && p + 1 < end) {
      char e = p[1];
      p += 2;
      switch (e) {
        case '"':  sb_append(&sb, "\"", 1); break;
        case '\\': sb_append(&sb, "\\", 1); break;
        case '/':  sb_append(&sb, "/", 1); break;
        case 'b':  sb_append(&sb, "\b", 1); break;
        case 'f':  sb_append(&sb, "\f", 1); break;
        case 'n':  sb_append(&sb, "\n", 1); break;
        case 'r':  sb_append(&sb, "\r", 1); break;
        case 't':  sb_append(&sb, "\t", 1); break;
        case 'u':
          if (p + 4 <= end) {
            uint32_t cp = 0;
            if (hex4(p, &cp)) {
              p += 4;
              if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= end && p[0] == '\\' && p[1] == 'u') {
                uint32_t lo = 0;
                if (hex4(p + 2, &lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                  p += 6;
                  cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                }
              }
              sb_append_utf8(cp, &sb);
            }
          }
          break;
        default:
          sb_append(&sb, &e, 1);
          break;
      }
    } else {
      sb_append(&sb, &c, 1);
      p++;
    }
  }
  free(sb.buf);
  return NULL;
}

static int json_get_str(const char *json, size_t len, const char *key, char *out, size_t cap) {
  size_t slen = 0;
  char *s = json_get_alloc_string(json, len, key, &slen);
  if (!s) return 0;
  snprintf(out, cap, "%s", s);
  free(s);
  return 1;
}

static int json_get_i64(const char *json, size_t len, const char *key, int64_t *out) {
  const char *v = find_json_key(json, len, key);
  if (!v) return 0;
  if (*v == '"') v++;
  if (!isdigit((unsigned char)*v) && *v != '-') return 0;
  *out = strtoll(v, NULL, 10);
  return 1;
}

static int json_get_bool(const char *json, size_t len, const char *key, int *out) {
  const char *v = find_json_key(json, len, key);
  if (!v) return 0;
  if (strncmp(v, "true", 4) == 0)  { *out = 1; return 1; }
  if (strncmp(v, "false", 5) == 0) { *out = 0; return 1; }
  return 0;
}

/* ---- Store Serialization ---- */
static void store_save_meta(void) {
  char path[320], buf[512];
  saves_path("meta.json", path, sizeof(path));
  SBuf acct_esc = {0};
  sb_append_escaped_json_str(&acct_esc, g_store.account, strlen(g_store.account));
  snprintf(buf, sizeof(buf),
           "{\"nextId\":%lld,\"accountRevision\":%lld,\"account\":%s}\n",
           (long long)g_store.next_id,
           (long long)g_store.account_rev,
           acct_esc.buf ? acct_esc.buf : "\"offline\"");
  free(acct_esc.buf);
  write_atomic_file(path, buf, strlen(buf));
}

static void sb_append_char_summary(SBuf *sb, const NdCharSummary *c) {
  char num[128];
  sb_append_cstr(sb, "{\"id\":");
  snprintf(num, sizeof(num), "%lld", (long long)c->id);
  sb_append_cstr(sb, num);
  sb_append_cstr(sb, ",\"name\":");
  sb_append_escaped_json_str(sb, c->name, strlen(c->name));
  sb_append_cstr(sb, ",\"female\":");
  sb_append_cstr(sb, c->female ? "true" : "false");
  snprintf(num, sizeof(num), ",\"face\":%d,\"hair\":%d,\"outfit\":%d,\"level\":%d,\"clan\":",
           c->face, c->hair, c->outfit, c->level);
  sb_append_cstr(sb, num);
  sb_append_escaped_json_str(sb, c->clan, strlen(c->clan));
  sb_append_cstr(sb, ",\"scene\":");
  sb_append_escaped_json_str(sb, c->scene, strlen(c->scene));
  snprintf(num, sizeof(num),
           ",\"revision\":%lld,\"createdAt\":%lld,\"updatedAt\":%lld,\"deletePendingUntil\":%lld,\"pickLook\":%s}",
           (long long)c->revision, (long long)c->createdAt,
           (long long)c->updatedAt, (long long)c->deletePendingUntil,
           c->pickLook ? "true" : "false");
  sb_append_cstr(sb, num);
}

static void store_save_chars(void) {
  char path[320];
  saves_path("characters.json", path, sizeof(path));
  SBuf sb = {0};
  sb_append_cstr(&sb, "{\n  \"characters\": [\n");
  for (int i = 0; i < g_store.char_count; i++) {
    sb_append_cstr(&sb, "    ");
    sb_append_char_summary(&sb, &g_store.chars[i]);
    if (i + 1 < g_store.char_count) sb_append_cstr(&sb, ",");
    sb_append_cstr(&sb, "\n");
  }
  sb_append_cstr(&sb, "  ]\n}\n");
  write_atomic_file(path, sb.buf, sb.len);
  free(sb.buf);
}

static void store_load_once(void) {
  if (g_store.loaded) return;
  g_store.loaded = 1;
  g_store.next_id = 1;
  g_store.account_rev = 0;
  snprintf(g_store.account, sizeof(g_store.account), "offline");
  g_store.char_count = 0;
  ensure_saves_dir();

  char path[320];
  size_t mlen = 0;
  saves_path("meta.json", path, sizeof(path));
  char *meta = read_save_json_recovered(path, &mlen);
  if (meta) {
    json_get_i64(meta, mlen, "nextId", &g_store.next_id);
    json_get_i64(meta, mlen, "accountRevision", &g_store.account_rev);
    json_get_str(meta, mlen, "account", g_store.account, sizeof(g_store.account));
    free(meta);
    if (g_store.next_id < 1) g_store.next_id = 1;
  } else {
    store_save_meta();
  }

  size_t clen = 0;
  saves_path("characters.json", path, sizeof(path));
  char *cjson = read_save_json_recovered(path, &clen);
  if (cjson) {
    /* Scan top-level objects inside "characters": [...] */
    const char *arr = strchr(cjson, '[');
    const char *end = cjson + clen;
    if (arr) {
      const char *p = arr + 1;
      while (p < end && g_store.char_count < MAX_CHARS) {
        while (p < end && *p != '{' && *p != ']') p++;
        if (p >= end || *p == ']') break;
        const char *obj_s = p;
        int depth = 0, in_s = 0;
        while (p < end) {
          char ch = *p++;
          if (in_s) {
            if (ch == '\\' && p < end) { p++; continue; }
            if (ch == '"') in_s = 0;
          } else {
            if (ch == '"') in_s = 1;
            else if (ch == '{') depth++;
            else if (ch == '}' && --depth == 0) break;
          }
        }
        size_t olen = (size_t)(p - obj_s);
        NdCharSummary cs;
        memset(&cs, 0, sizeof(cs));
        snprintf(cs.clan, sizeof(cs.clan), "0");
        if (json_get_i64(obj_s, olen, "id", &cs.id) && cs.id > 0) {
          int64_t iv = 0;
          json_get_str(obj_s, olen, "name", cs.name, sizeof(cs.name));
          json_get_bool(obj_s, olen, "female", &cs.female);
          if (json_get_i64(obj_s, olen, "face", &iv)) cs.face = (int)iv;
          if (json_get_i64(obj_s, olen, "hair", &iv)) cs.hair = (int)iv;
          if (json_get_i64(obj_s, olen, "outfit", &iv)) cs.outfit = (int)iv;
          if (json_get_i64(obj_s, olen, "level", &iv)) cs.level = (int)iv;
          if (!json_get_str(obj_s, olen, "clan", cs.clan, sizeof(cs.clan))) {
            if (json_get_i64(obj_s, olen, "clan", &iv))
              snprintf(cs.clan, sizeof(cs.clan), "%lld", (long long)iv);
          }
          json_get_str(obj_s, olen, "scene", cs.scene, sizeof(cs.scene));
          json_get_i64(obj_s, olen, "revision", &cs.revision);
          json_get_i64(obj_s, olen, "createdAt", &cs.createdAt);
          json_get_i64(obj_s, olen, "updatedAt", &cs.updatedAt);
          json_get_i64(obj_s, olen, "deletePendingUntil", &cs.deletePendingUntil);
          json_get_bool(obj_s, olen, "pickLook", &cs.pickLook);
          if (cs.id >= g_store.next_id) g_store.next_id = cs.id + 1;
          g_store.chars[g_store.char_count++] = cs;
        }
      }
    }
    free(cjson);
    LOGI("http", "Loaded local save store: account=%s chars=%d nextId=%lld",
         g_store.account, g_store.char_count, (long long)g_store.next_id);
  }
}

static NdCharSummary *find_char_by_id(int64_t id, int *out_idx) {
  for (int i = 0; i < g_store.char_count; i++) {
    if (g_store.chars[i].id == id) {
      if (out_idx) *out_idx = i;
      return &g_store.chars[i];
    }
  }
  return NULL;
}

static void sb_append_servers_array(SBuf *sb) {
  char tail[128];
  sb_append_cstr(sb, "[{\"id\":\"local\",\"name\":\"9Dragons NX (Offline)\",\"url\":\"http://127.0.0.1:5080\",\"status\":\"online\",\"players\":1,\"capacity\":1000,\"characters\":");
  snprintf(tail, sizeof(tail), "%d}]", g_store.char_count);
  sb_append_cstr(sb, tail);
}

static void sb_append_characters_array(SBuf *sb) {
  sb_append_cstr(sb, "[");
  for (int i = 0; i < g_store.char_count; i++) {
    if (i > 0) sb_append_cstr(sb, ",");
    sb_append_char_summary(sb, &g_store.chars[i]);
  }
  sb_append_cstr(sb, "]");
}

static const char *gm_role_str(void) {
  return g_nd_mod_rates.enable_gm_panel ? "admin" : "";
}

/* ---- Admin Events & Admin Mail (saves/admin_events.json & admin_mail.json) ---- */
#define MAX_ADMIN_EVENTS 64
#define MAX_ADMIN_MAILS  64

typedef struct {
  int64_t id;
  int     enabled;
  char    type[32];
  char    name[96];
  int     level;
  int64_t gold;
  char    itemCat[32];
  int     itemId;
  int     itemQty;
  char    coupon[32];
  char    phaseKey[48];
  int     claimed;
} NdAdminEvent;

typedef struct {
  int64_t id;
  int64_t toChar;
  int64_t fromChar;
  int64_t sentAt;
  int64_t readAt;
  char    fromName[64];
  char    subject[96];
  char    body[256];
  int64_t gold;
  char    itemCat[32];
  int     itemId;
  int     itemQty;
  int     claimed;
} NdAdminMail;

static void create_default_events(NdAdminEvent *evs, int *cnt) {
  static const struct {
    int64_t id; int enabled; const char *type; const char *name;
    int level; int64_t gold; const char *cat; int iid; int qty;
    const char *coupon; const char *pk;
  } defs[] = {
    { 1001, 1, "milestone", "Quà Tân Thủ Giang Hồ",       1,    500000, "Elixir",  1, 5, "",         "ev_newbie" },
    { 1002, 1, "milestone", "Phúc Lợi Khai Mở Server",     12,  2000000, "Socket",  1, 3, "",         "ev_open" },
    { 1003, 1, "milestone", "Mốc Cấp 36 - Huyết Long",     36,  5000000, "Potion",  1, 10,"",         "ev_lv36" },
    { 1004, 1, "milestone", "Mốc Cấp 72 - Cao Thủ",        72, 15000000, "Elixir",  5, 5, "",         "ev_lv72" },
    { 1005, 1, "milestone", "Mốc Cấp 108 - Nhất Tông",    108, 50000000, "Elixir", 10, 5, "",         "ev_lv108" },
    { 1006, 1, "boss",      "Săn Boss Thế Giới Cuối Tuần",  1, 10000000, "Box",     1, 2, "",         "ev_world_boss" },
    { 1007, 1, "festival",  "Lễ Hội Trung Thu Võ Lâm",      1,  3000000, "Clothes", 1, 1, "",         "ev_festival" },
    { 1008, 1, "refine",    "Tuần Lễ Cường Hóa Vũ Khí",     1,  5000000, "Resource",1, 10,"",         "ev_refine" },
    { 1009, 1, "coupon",    "Giftcode Bánh Mì Admin",       1, 20000000, "Elixir",  1, 10,"BANHMI01", "ev_coupon_banhmi" },
    { 1010, 0, "pk",        "Đại Hội Tỷ Võ Giang Hồ",      50, 30000000, "Weapon",  1, 1, "",         "ev_pk_war" },
  };
  int n = (int)(sizeof(defs) / sizeof(defs[0]));
  for (int i = 0; i < n && i < MAX_ADMIN_EVENTS; i++) {
    memset(&evs[i], 0, sizeof(evs[i]));
    evs[i].id      = defs[i].id;
    evs[i].enabled = defs[i].enabled;
    evs[i].level   = defs[i].level;
    evs[i].gold    = defs[i].gold;
    evs[i].itemId  = defs[i].iid;
    evs[i].itemQty = defs[i].qty;
    evs[i].claimed = 0;
    snprintf(evs[i].type, sizeof(evs[i].type), "%s", defs[i].type);
    snprintf(evs[i].name, sizeof(evs[i].name), "%s", defs[i].name);
    snprintf(evs[i].itemCat, sizeof(evs[i].itemCat), "%s", defs[i].cat);
    snprintf(evs[i].coupon, sizeof(evs[i].coupon), "%s", defs[i].coupon);
    snprintf(evs[i].phaseKey, sizeof(evs[i].phaseKey), "%s", defs[i].pk);
  }
  *cnt = n;
}

static void save_admin_events(const NdAdminEvent *evs, int cnt) {
  char path[320], num[256];
  saves_path("admin_events.json", path, sizeof(path));
  SBuf sb = {0};
  sb_append_cstr(&sb, "{\n  \"events\": [\n");
  for (int i = 0; i < cnt; i++) {
    const NdAdminEvent *e = &evs[i];
    sb_append_cstr(&sb, "    {\"id\":");
    snprintf(num, sizeof(num), "%lld,\"enabled\":%s,\"type\":",
             (long long)e->id, e->enabled ? "true" : "false");
    sb_append_cstr(&sb, num);
    sb_append_escaped_json_str(&sb, e->type, strlen(e->type));
    sb_append_cstr(&sb, ",\"name\":");
    sb_append_escaped_json_str(&sb, e->name, strlen(e->name));
    snprintf(num, sizeof(num), ",\"level\":%d,\"gold\":%lld,\"itemCat\":",
             e->level, (long long)e->gold);
    sb_append_cstr(&sb, num);
    sb_append_escaped_json_str(&sb, e->itemCat, strlen(e->itemCat));
    snprintf(num, sizeof(num), ",\"itemId\":%d,\"itemQty\":%d,\"coupon\":",
             e->itemId, e->itemQty);
    sb_append_cstr(&sb, num);
    sb_append_escaped_json_str(&sb, e->coupon, strlen(e->coupon));
    sb_append_cstr(&sb, ",\"phaseKey\":");
    sb_append_escaped_json_str(&sb, e->phaseKey, strlen(e->phaseKey));
    snprintf(num, sizeof(num), ",\"claimed\":%s}%s\n",
             e->claimed ? "true" : "false", (i + 1 < cnt) ? "," : "");
    sb_append_cstr(&sb, num);
  }
  sb_append_cstr(&sb, "  ]\n}\n");
  if (sb.buf) {
    write_atomic_file(path, sb.buf, sb.len);
    free(sb.buf);
  }
}

static int load_admin_events(NdAdminEvent *evs) {
  char path[320];
  saves_path("admin_events.json", path, sizeof(path));
  size_t len = 0;
  char *buf = read_save_json_recovered(path, &len);
  int cnt = 0;
  if (!buf || len == 0) {
    free(buf);
    create_default_events(evs, &cnt);
    save_admin_events(evs, cnt);
    return cnt;
  }
  const char *arr = find_json_key(buf, len, "events");
  if (arr && *arr == '[') {
    const char *p = arr + 1;
    const char *end = buf + len;
    while (p < end && cnt < MAX_ADMIN_EVENTS) {
      while (p < end && *p != '{' && *p != ']') p++;
      if (p >= end || *p == ']') break;
      const char *obj_s = p;
      int d = 0, ins = 0;
      while (p < end) {
        if (ins) {
          if (*p == '\\' && p + 1 < end) { p += 2; continue; }
          if (*p == '"') ins = 0;
        } else {
          if (*p == '"') ins = 1;
          else if (*p == '{') d++;
          else if (*p == '}') { d--; if (d == 0) { p++; break; } }
        }
        p++;
      }
      size_t olen = (size_t)(p - obj_s);
      NdAdminEvent e;
      memset(&e, 0, sizeof(e));
      e.enabled = 1;
      e.level = 1;
      int64_t iv = 0;
      if (json_get_i64(obj_s, olen, "id", &iv)) e.id = iv;
      json_get_bool(obj_s, olen, "enabled", &e.enabled);
      json_get_str(obj_s, olen, "type", e.type, sizeof(e.type));
      json_get_str(obj_s, olen, "name", e.name, sizeof(e.name));
      if (json_get_i64(obj_s, olen, "level", &iv)) e.level = (int)iv;
      json_get_i64(obj_s, olen, "gold", &e.gold);
      json_get_str(obj_s, olen, "itemCat", e.itemCat, sizeof(e.itemCat));
      if (json_get_i64(obj_s, olen, "itemId", &iv)) e.itemId = (int)iv;
      if (json_get_i64(obj_s, olen, "itemQty", &iv)) e.itemQty = (int)iv;
      json_get_str(obj_s, olen, "coupon", e.coupon, sizeof(e.coupon));
      json_get_str(obj_s, olen, "phaseKey", e.phaseKey, sizeof(e.phaseKey));
      json_get_bool(obj_s, olen, "claimed", &e.claimed);
      if (e.id > 0) evs[cnt++] = e;
    }
  }
  free(buf);
  return cnt;
}

static void save_admin_mail(const NdAdminMail *mails, int cnt, int64_t next_id) {
  char path[320], num[256];
  saves_path("admin_mail.json", path, sizeof(path));
  SBuf sb = {0};
  snprintf(num, sizeof(num), "{\n  \"nextId\": %lld,\n  \"mails\": [\n", (long long)next_id);
  sb_append_cstr(&sb, num);
  for (int i = 0; i < cnt; i++) {
    const NdAdminMail *m = &mails[i];
    snprintf(num, sizeof(num),
             "    {\"id\":%lld,\"toChar\":%lld,\"fromChar\":%lld,\"sentAt\":%lld,\"readAt\":%lld,\"fromName\":",
             (long long)m->id, (long long)m->toChar, (long long)m->fromChar,
             (long long)m->sentAt, (long long)m->readAt);
    sb_append_cstr(&sb, num);
    sb_append_escaped_json_str(&sb, m->fromName, strlen(m->fromName));
    sb_append_cstr(&sb, ",\"subject\":");
    sb_append_escaped_json_str(&sb, m->subject, strlen(m->subject));
    sb_append_cstr(&sb, ",\"body\":");
    sb_append_escaped_json_str(&sb, m->body, strlen(m->body));
    snprintf(num, sizeof(num), ",\"gold\":%lld,\"itemCat\":", (long long)m->gold);
    sb_append_cstr(&sb, num);
    sb_append_escaped_json_str(&sb, m->itemCat, strlen(m->itemCat));
    snprintf(num, sizeof(num), ",\"itemId\":%d,\"itemQty\":%d,\"claimed\":%s}%s\n",
             m->itemId, m->itemQty, m->claimed ? "true" : "false", (i + 1 < cnt) ? "," : "");
    sb_append_cstr(&sb, num);
  }
  sb_append_cstr(&sb, "  ]\n}\n");
  if (sb.buf) {
    write_atomic_file(path, sb.buf, sb.len);
    free(sb.buf);
  }
}

static int load_admin_mail(NdAdminMail *mails, int64_t *out_next_id) {
  char path[320];
  saves_path("admin_mail.json", path, sizeof(path));
  *out_next_id = 1;
  size_t len = 0;
  char *buf = read_save_json_recovered(path, &len);
  int cnt = 0;
  if (!buf || len == 0) {
    free(buf);
    return 0;
  }
  json_get_i64(buf, len, "nextId", out_next_id);
  const char *arr = find_json_key(buf, len, "mails");
  if (arr && *arr == '[') {
    const char *p = arr + 1;
    const char *end = buf + len;
    while (p < end && cnt < MAX_ADMIN_MAILS) {
      while (p < end && *p != '{' && *p != ']') p++;
      if (p >= end || *p == ']') break;
      const char *obj_s = p;
      int d = 0, ins = 0;
      while (p < end) {
        if (ins) {
          if (*p == '\\' && p + 1 < end) { p += 2; continue; }
          if (*p == '"') ins = 0;
        } else {
          if (*p == '"') ins = 1;
          else if (*p == '{') d++;
          else if (*p == '}') { d--; if (d == 0) { p++; break; } }
        }
        p++;
      }
      size_t olen = (size_t)(p - obj_s);
      NdAdminMail m;
      memset(&m, 0, sizeof(m));
      int64_t iv = 0;
      if (json_get_i64(obj_s, olen, "id", &iv)) m.id = iv;
      json_get_i64(obj_s, olen, "toChar", &m.toChar);
      json_get_i64(obj_s, olen, "fromChar", &m.fromChar);
      json_get_i64(obj_s, olen, "sentAt", &m.sentAt);
      json_get_i64(obj_s, olen, "readAt", &m.readAt);
      json_get_str(obj_s, olen, "fromName", m.fromName, sizeof(m.fromName));
      json_get_str(obj_s, olen, "subject", m.subject, sizeof(m.subject));
      json_get_str(obj_s, olen, "body", m.body, sizeof(m.body));
      json_get_i64(obj_s, olen, "gold", &m.gold);
      json_get_str(obj_s, olen, "itemCat", m.itemCat, sizeof(m.itemCat));
      if (json_get_i64(obj_s, olen, "itemId", &iv)) m.itemId = (int)iv;
      if (json_get_i64(obj_s, olen, "itemQty", &iv)) m.itemQty = (int)iv;
      json_get_bool(obj_s, olen, "claimed", &m.claimed);
      if (m.id > 0) mails[cnt++] = m;
    }
  }
  free(buf);
  return cnt;
}

/* ---- Dungeon / BossRoom Exit Table & Anti-Wipe Helpers ---- */
typedef struct {
  const char *dungeon_scene;
  const char *exit_scene;
  double      exit_x;
  double      exit_z;
} NdDungeonExit;

static const NdDungeonExit k_dungeon_exits[] = {
  { "SinhTu_Play",            "TrinhChau_Play",    189.464,  237.178  },
  { "DiemVuong_Play",         "DaiDong_Play",       41.201, -205.3535 },
  { "NamchangBoss_Play",      "NamXuong_Play",     128.91,  -424.7915 },
  { "NamchangMainBoss_Play",  "HangChau_Play",     373.5285, 356.6675 },
  { "HangjooBoss_Play",       "HangChau_Play",     373.5285, 356.6675 },
  { "HangjooMainBoss_Play",   "NamXuong_Play",     128.91,  -424.7915 },
  { "YodongBoss_Play",        "LieuDong_Play",     -65.6,   -352.0    },
  { "KimVuong_Play",          "TayTang_Play",      364.7795,-241.4725 },
  { "HacChu_Play",            "TayTang_Play",      -15.519,  377.89   },
  { "NgucBangGia_Play",       "BacHai_Play",       184.331, -453.703  },
  { "HoangKimThanh_Play",     "LauLan_Play",      -137.2015,-413.899  },
  { "BaVuongQuyet_Play",      "BaVuongDong_Play", -235.207,  196.091  },
  { "TeDanHacKyLan_Play",     "ConLon_Play",       352.0,   -402.0    },
  { "TeDanHuyetKyLan_Play",   "ConLon_Play",       352.0,   -402.0    },
  { "VoTanMaGiao_Play",       "ViemMaSon_Play",      0.0,      0.0    },
  { "VoTanVoDang_Play",       "VoDang_Play",         0.0,      0.0    },
};

static const NdDungeonExit k_sinhtu_black_exit = {
  "SinhTu_Play", "ThachGiaTrang_Play", 312.98, -23.13
};

static const NdDungeonExit *find_dungeon_exit(const char *scene, int64_t clan) {
  if (!scene || !scene[0]) return NULL;
  if (strcasecmp(scene, "SinhTu_Play") == 0) {
    /* Black clans (2=Bi Cung, 4=Luc Lam, 6=Ma Giao) enter via Thach Gia Trang; White clans via Trinh Chau */
    if (clan == 2 || clan == 4 || clan == 6) return &k_sinhtu_black_exit;
    return &k_dungeon_exits[0];
  }
  for (size_t i = 0; i < sizeof(k_dungeon_exits) / sizeof(k_dungeon_exits[0]); i++) {
    if (strcasecmp(scene, k_dungeon_exits[i].dungeon_scene) == 0)
      return &k_dungeon_exits[i];
  }
  return NULL;
}

static char *json_replace_scalar_field(const char *json, size_t len,
                                       const char *key, const char *raw_val,
                                       size_t *out_len) {
  if (!json || !len || !key || !raw_val) return NULL;
  const char *v = find_json_key(json, len, key);
  if (!v) return NULL;
  const char *end = json + len;
  const char *ve = v;
  if (*ve == '"') {
    ve++;
    while (ve < end) {
      if (*ve == '\\' && ve + 1 < end) { ve += 2; continue; }
      if (*ve == '"') { ve++; break; }
      ve++;
    }
  } else {
    while (ve < end && *ve != ',' && *ve != '}' && *ve != ']' && !isspace((unsigned char)*ve))
      ve++;
  }
  size_t pre = (size_t)(v - json);
  size_t rlen = strlen(raw_val);
  size_t suf = (size_t)(end - ve);
  char *res = malloc(pre + rlen + suf + 1u);
  if (!res) return NULL;
  memcpy(res, json, pre);
  memcpy(res + pre, raw_val, rlen);
  memcpy(res + pre + rlen, ve, suf);
  res[pre + rlen + suf] = '\0';
  if (!is_valid_json_object(res, pre + rlen + suf)) {
    free(res);
    return NULL;
  }
  if (out_len) *out_len = pre + rlen + suf;
  return res;
}

static char *relocate_dungeon_save_json(char *raw, size_t *io_len,
                                        const NdDungeonExit *ex) {
  if (!raw || !io_len || !ex) return raw;
  char sbuf[96], xbuf[48], zbuf[48];
  snprintf(sbuf, sizeof(sbuf), "\"%s\"", ex->exit_scene);
  snprintf(xbuf, sizeof(xbuf), "%.4f", ex->exit_x);
  snprintf(zbuf, sizeof(zbuf), "%.4f", ex->exit_z);
  size_t nl = *io_len;
  char *p = json_replace_scalar_field(raw, nl, "scene", sbuf, &nl);
  if (p) { free(raw); raw = p; *io_len = nl; }
  p = json_replace_scalar_field(raw, nl, "x", xbuf, &nl);
  if (p) { free(raw); raw = p; *io_len = nl; }
  p = json_replace_scalar_field(raw, nl, "y", "0.0", &nl);
  if (p) { free(raw); raw = p; *io_len = nl; }
  p = json_replace_scalar_field(raw, nl, "z", zbuf, &nl);
  if (p) { free(raw); raw = p; *io_len = nl; }
  return raw;
}

/* ---- HTTP Route Dispatcher ---- */
static int nd_http_dispatch(const char *method, const char *raw_path,
                            const char *body, size_t body_len,
                            SBuf *out_body) {
  store_load_once();

  /* Strip query string into local path buffer */
  char path[512];
  const char *qmark = strchr(raw_path, '?');
  size_t plen = qmark ? (size_t)(qmark - raw_path) : strlen(raw_path);
  if (plen >= sizeof(path)) plen = sizeof(path) - 1;
  memcpy(path, raw_path, plen);
  path[plen] = '\0';

  const int64_t now = now_unix_s();
  char num[160];

  /* Patcher routes -> explicit 404 so PatchUpdater falls through cleanly */
  if (strncmp(path, "/patch/", 7) == 0 || strcmp(path, "/patch") == 0) {
    sb_append_cstr(out_body, "{\"error\":\"not_found\"}");
    return 404;
  }

  /* Health */
  if (strcmp(path, "/health") == 0 || strcmp(path, "/api/v1/health") == 0) {
    snprintf(num, sizeof(num),
             "{\"status\":\"ok\",\"server\":\"9Dragons NX (Offline)\",\"version\":\"0.3.61\",\"serverTime\":%lld,\"uptimeSeconds\":10}",
             (long long)now);
    sb_append_cstr(out_body, num);
    return 200;
  }

  /* Servers */
  if (strcmp(path, "/auth/v1/servers") == 0 || strcmp(path, "/api/v1/servers") == 0 ||
      strcmp(path, "/servers") == 0) {
    sb_append_cstr(out_body, "{\"servers\":");
    sb_append_servers_array(out_body);
    snprintf(num, sizeof(num), ",\"serverTime\":%lld}", (long long)now);
    sb_append_cstr(out_body, num);
    return 200;
  }

  /* Auth & Game Login / Register / Session */
  if (strcmp(path, "/auth/v1/login") == 0 || strcmp(path, "/auth/v1/register") == 0 ||
      strcmp(path, "/api/v1/login") == 0 || strcmp(path, "/api/v1/register") == 0 ||
      strcmp(path, "/api/v1/session") == 0 ||
      strcmp(path, "/login") == 0 || strcmp(path, "/register") == 0 || strcmp(path, "/session") == 0) {
    char acct[64] = "";
    int is_reg = (strstr(path, "register") != NULL);
    if (body && body_len > 0 && json_get_str(body, body_len, "account", acct, sizeof(acct)) && acct[0]) {
      snprintf(g_store.account, sizeof(g_store.account), "%s", acct);
      store_save_meta();
    } else {
      snprintf(acct, sizeof(acct), "%s", g_store.account[0] ? g_store.account : "offline");
    }

    LOGI("http", "%s %s -> account=%s chars=%d", method, path, acct, g_store.char_count);

    sb_append_cstr(out_body, "{\"token\":\"nx_local_token\",\"ticket\":\"nx_local_ticket\",\"account\":");
    sb_append_escaped_json_str(out_body, acct, strlen(acct));
    sb_append_cstr(out_body, ",\"gmRole\":");
    sb_append_escaped_json_str(out_body, gm_role_str(), strlen(gm_role_str()));
    snprintf(num, sizeof(num),
             ",\"created\":%s,\"expiresInSeconds\":86400,\"expiresAt\":4102444800,\"serverTime\":%lld,\"accountId\":1,\"servers\":",
             is_reg ? "true" : "false", (long long)now);
    sb_append_cstr(out_body, num);
    sb_append_servers_array(out_body);
    sb_append_cstr(out_body, ",\"characters\":");
    sb_append_characters_array(out_body);
    sb_append_cstr(out_body, "}");
    return 200;
  }

  /* Character list & creation */
  if (strcmp(path, "/api/v1/characters") == 0 || strcmp(path, "/characters") == 0) {
    if (strcmp(method, "GET") == 0) {
      int fixed_summary = 0;
      for (int i = 0; i < g_store.char_count; i++) {
        int64_t cl = strtoll(g_store.chars[i].clan, NULL, 10);
        const NdDungeonExit *ex = find_dungeon_exit(g_store.chars[i].scene, cl);
        if (ex) {
          snprintf(g_store.chars[i].scene, sizeof(g_store.chars[i].scene), "%s", ex->exit_scene);
          fixed_summary = 1;
        }
      }
      if (fixed_summary) store_save_chars();
      sb_append_cstr(out_body, "{\"characters\":");
      sb_append_characters_array(out_body);
      sb_append_cstr(out_body, "}");
      return 200;
    }
    if (strcmp(method, "POST") == 0) {
      char cname[64] = "TieuHiep";
      int female = 0;
      int64_t face = 0, hair = 0, outfit = 0;
      if (body && body_len > 0) {
        json_get_str(body, body_len, "name", cname, sizeof(cname));
        json_get_bool(body, body_len, "female", &female);
        json_get_i64(body, body_len, "face", &face);
        json_get_i64(body, body_len, "hair", &hair);
        json_get_i64(body, body_len, "outfit", &outfit);
      }
      if (!cname[0]) snprintf(cname, sizeof(cname), "HiepKhach%lld", (long long)g_store.next_id);
      for (int i = 0; i < g_store.char_count; i++) {
        if (strcasecmp(g_store.chars[i].name, cname) == 0) {
          sb_append_cstr(out_body, "{\"error\":\"NameTaken\",\"message\":\"Ten nhan vat da ton tai.\"}");
          return 409;
        }
      }
      if (g_store.char_count >= MAX_CHARS) {
        sb_append_cstr(out_body, "{\"error\":\"TooManyCharacters\",\"message\":\"Da dat gioi han nhan vat.\"}");
        return 400;
      }
      NdCharSummary cs;
      memset(&cs, 0, sizeof(cs));
      cs.id = g_store.next_id++;
      snprintf(cs.name, sizeof(cs.name), "%s", cname);
      cs.female = female;
      cs.face = (int)face;
      cs.hair = (int)hair;
      cs.outfit = (int)outfit;
      cs.level = 1;
      snprintf(cs.clan, sizeof(cs.clan), "0");
      cs.scene[0] = '\0';
      cs.revision = 1;
      cs.createdAt = now;
      cs.updatedAt = now;
      cs.deletePendingUntil = 0;
      cs.pickLook = 0;
      g_store.chars[g_store.char_count++] = cs;
      store_save_meta();
      store_save_chars();

      LOGI("http", "Created character id=%lld name=%s", (long long)cs.id, cs.name);
      sb_append_char_summary(out_body, &cs);
      return 200;
    }
  }

  /* Per-character routes: /api/v1/characters/<id>/... */
  const char *cpre = NULL;
  if (strncmp(path, "/api/v1/characters/", 19) == 0) cpre = path + 19;
  else if (strncmp(path, "/characters/", 12) == 0) cpre = path + 12;
  if (cpre && isdigit((unsigned char)cpre[0])) {
    char *sub = NULL;
    int64_t cid = strtoll(cpre, &sub, 10);
    if (!sub) sub = "";

    /* /save */
    if (strcmp(sub, "/save") == 0) {
      char spath[320], fname[64];
      snprintf(fname, sizeof(fname), "char_%lld.json", (long long)cid);
      saves_path(fname, spath, sizeof(spath));

      if (strcmp(method, "GET") == 0) {
        int cidx = -1;
        NdCharSummary *cs = find_char_by_id(cid, &cidx);
        size_t flen = 0;
        char *raw = read_save_json_recovered(spath, &flen);
        if (!raw || flen == 0) {
          free(raw);
          nd_il2cpp_set_loaded_fury(0, 0);
          snprintf(num, sizeof(num),
                   "{\"characterId\":%lld,\"revision\":0,\"data\":\"\",\"savedAt\":0}",
                   (long long)cid);
          sb_append_cstr(out_body, num);
          LOGI("http", "Load save id=%lld -> new character (empty)", (long long)cid);
          return 200;
        }
        {
          char cur_scene[64] = "";
          int64_t cur_clan = 0;
          json_get_str(raw, flen, "scene", cur_scene, sizeof(cur_scene));
          json_get_i64(raw, flen, "clan", &cur_clan);
          if (cur_clan == 0 && cs && cs->clan[0]) cur_clan = strtoll(cs->clan, NULL, 10);
          const NdDungeonExit *ex = find_dungeon_exit(cur_scene, cur_clan);
          if (ex) {
            raw = relocate_dungeon_save_json(raw, &flen, ex);
            write_atomic_file(spath, raw, flen);
            if (cs) {
              snprintf(cs->scene, sizeof(cs->scene), "%s", ex->exit_scene);
              store_save_chars();
            }
            LOGI("http", "Relocated stuck dungeon save id=%lld: %s -> %s (%.2f, %.2f)",
                 (long long)cid, cur_scene, ex->exit_scene, ex->exit_x, ex->exit_z);
          }
        }
        {
          int64_t fval = 0, fmode = 0;
          json_get_i64(raw, flen, "furyVal", &fval);
          json_get_i64(raw, flen, "furyMode", &fmode);
          nd_il2cpp_set_loaded_fury((int32_t)fval, (int32_t)fmode);
        }
        int64_t rev = cs ? cs->revision : 1;
        int64_t ts  = cs ? cs->updatedAt : now;
        snprintf(num, sizeof(num), "{\"characterId\":%lld,\"revision\":%lld,\"data\":",
                 (long long)cid, (long long)rev);
        sb_append_cstr(out_body, num);
        sb_append_escaped_json_str(out_body, raw, flen);
        snprintf(num, sizeof(num), ",\"savedAt\":%lld}", (long long)ts);
        sb_append_cstr(out_body, num);
        free(raw);
        LOGI("http", "Load save id=%lld rev=%lld (%zu bytes)", (long long)cid, (long long)rev, flen);
        return 200;
      }

      /* PUT or POST /save */
      size_t dlen = 0;
      char *save_data = json_get_alloc_string(body, body_len, "data", &dlen);
      if ((!save_data || dlen == 0) && body && body_len > 2 &&
          find_json_key(body, body_len, "version") && find_json_key(body, body_len, "bag")) {
        free(save_data);
        save_data = malloc(body_len + 1);
        if (save_data) {
          memcpy(save_data, body, body_len);
          save_data[body_len] = '\0';
          dlen = body_len;
        }
      }
      if (!save_data || dlen == 0 || !is_valid_json_object(save_data, dlen)) {
        free(save_data);
        LOGW("http", "PUT /save id=%lld rejected: missing or invalid JSON data (body_len=%zu dlen=%zu)",
             (long long)cid, body_len, dlen);
        sb_append_cstr(out_body, "{\"error\":\"InvalidSaveData\"}");
        return 400;
      }
      {
        char save_scene[64] = "";
        int64_t save_clan = 0;
        if (!json_get_str(save_data, dlen, "scene", save_scene, sizeof(save_scene)) || !save_scene[0])
          json_get_str(body, body_len, "scene", save_scene, sizeof(save_scene));
        json_get_i64(save_data, dlen, "clan", &save_clan);
        const NdDungeonExit *dex = find_dungeon_exit(save_scene, save_clan);
        if (dex) {
          /* Do NOT persist mid-dungeon saves: if the player quits or crashes inside
           * a dungeon, disk retains the exact pre-dungeon snapshot on the parent map
           * (rolling back any gold/items looted inside the dungeon). Completing or
           * exiting back to an overworld map saves normally on the next PUT /save. */
          NdCharSummary *cs_d = find_char_by_id(cid, NULL);
          int64_t keep_rev = cs_d ? cs_d->revision : 1;
          free(save_data);
          snprintf(num, sizeof(num), "{\"revision\":%lld,\"savedAt\":%lld}",
                   (long long)keep_rev, (long long)now);
          sb_append_cstr(out_body, num);
          LOGI("http", "Skipped save inside dungeon scene=%s (id=%lld rev=%lld -> exit=%s)",
               save_scene, (long long)cid, (long long)keep_rev, dex->exit_scene);
          return 200;
        }
      }
      /* Anti-wipe guard: if incoming save suddenly has gold==0 AND empty bag while the
       * existing save on disk had gold>0 & items in bag, preserve a .prewipe snapshot. */
      {
        int64_t new_gold = -1;
        json_get_i64(save_data, dlen, "gold", &new_gold);
        if (new_gold == 0 && strstr(save_data, "\"bag\":[]") != NULL) {
          size_t old_len = 0;
          char *old_raw = read_whole_file(spath, &old_len);
          if (old_raw && old_len >= 16000 && old_len > dlen + 4096 &&
              strstr(old_raw, "\"bag\":[]") == NULL) {
            int64_t old_gold = 0;
            json_get_i64(old_raw, old_len, "gold", &old_gold);
            if (old_gold > 0) {
              char pwpath[340];
              snprintf(pwpath, sizeof(pwpath), "%s.prewipe", spath);
              FILE *chk = fopen(pwpath, "rb");
              if (chk) {
                fclose(chk);
              } else {
                write_atomic_file(pwpath, old_raw, old_len);
              }
              LOGW("http", "Anti-wipe guard: id=%lld shrank %zu->%zu B (gold %lld->0, bag empty) -> saved %s",
                   (long long)cid, old_len, dlen, (long long)old_gold, pwpath);
            }
          }
          free(old_raw);
        }
      }
      if (!find_json_key(save_data, dlen, "furyVal")) {
        int32_t fval = 0, fmode = 0;
        nd_il2cpp_get_fury_save(&fval, &fmode);
        size_t rbrace = dlen;
        while (rbrace > 0 && save_data[rbrace - 1] != '}') rbrace--;
        if (rbrace > 0 && save_data[rbrace - 1] == '}') {
          size_t prev = rbrace - 1;
          while (prev > 0 && isspace((unsigned char)save_data[prev - 1])) prev--;
          int need_comma = (prev > 0 && save_data[prev - 1] != '{');
          char fbuf[64];
          int fl = snprintf(fbuf, sizeof(fbuf), "%s\"furyVal\":%d,\"furyMode\":%d}",
                            need_comma ? "," : "", (int)fval, (int)fmode);
          if (fl > 0) {
            char *patched = malloc(prev + (size_t)fl + 1u);
            if (patched) {
              memcpy(patched, save_data, prev);
              memcpy(patched + prev, fbuf, (size_t)fl);
              patched[prev + (size_t)fl] = '\0';
              if (is_valid_json_object(patched, prev + (size_t)fl)) {
                free(save_data);
                save_data = patched;
                dlen = prev + (size_t)fl;
              } else {
                free(patched);
              }
            }
          }
        }
      }
      int wrc = write_atomic_file(spath, save_data, dlen);
      free(save_data);
      if (wrc != 0) {
        LOGW("http", "PUT /save id=%lld write failed (%zu bytes)", (long long)cid, dlen);
        sb_append_cstr(out_body, "{\"error\":\"WriteFailed\"}");
        return 500;
      }

      NdCharSummary *cs = find_char_by_id(cid, NULL);
      int64_t new_rev = 1;
      if (cs) {
        int64_t iv = 0;
        char tmp_s[64];
        if (json_get_str(body, body_len, "name", tmp_s, sizeof(tmp_s)) && tmp_s[0])
          snprintf(cs->name, sizeof(cs->name), "%s", tmp_s);
        if (json_get_i64(body, body_len, "level", &iv) && iv > 0)
          cs->level = (int)iv;
        if (json_get_str(body, body_len, "clan", tmp_s, sizeof(tmp_s)))
          snprintf(cs->clan, sizeof(cs->clan), "%s", tmp_s);
        else if (json_get_i64(body, body_len, "clan", &iv))
          snprintf(cs->clan, sizeof(cs->clan), "%lld", (long long)iv);
        if (json_get_str(body, body_len, "scene", tmp_s, sizeof(tmp_s)))
          snprintf(cs->scene, sizeof(cs->scene), "%s", tmp_s);
        cs->revision++;
        cs->updatedAt = now;
        new_rev = cs->revision;
        store_save_chars();
      }
      snprintf(num, sizeof(num), "{\"revision\":%lld,\"savedAt\":%lld}",
               (long long)new_rev, (long long)now);
      sb_append_cstr(out_body, num);
      LOGI("http", "Stored save id=%lld rev=%lld (%zu bytes, scene=%s)",
           (long long)cid, (long long)new_rev, dlen, cs ? cs->scene : "");
      return 200;
    }

    /* /look */
    if (strcmp(sub, "/look") == 0) {
      NdCharSummary *cs = find_char_by_id(cid, NULL);
      if (!cs) {
        sb_append_cstr(out_body, "{\"error\":\"NotFound\"}");
        return 404;
      }
      int64_t iv = 0;
      if (json_get_i64(body, body_len, "face", &iv)) cs->face = (int)iv;
      if (json_get_i64(body, body_len, "hair", &iv)) cs->hair = (int)iv;
      cs->pickLook = 0;
      cs->updatedAt = now;
      store_save_chars();
      sb_append_char_summary(out_body, cs);
      return 200;
    }

    /* /delete or DELETE */
    if (strcmp(sub, "/delete") == 0 || (sub[0] == '\0' && strcmp(method, "DELETE") == 0)) {
      int idx = -1;
      if (find_char_by_id(cid, &idx)) {
        for (int j = idx; j + 1 < g_store.char_count; j++)
          g_store.chars[j] = g_store.chars[j + 1];
        g_store.char_count--;
        store_save_chars();
        char spath[320], tpath[336], bpath[336], fname[64];
        snprintf(fname, sizeof(fname), "char_%lld.json", (long long)cid);
        saves_path(fname, spath, sizeof(spath));
        remove(spath);
        snprintf(tpath, sizeof(tpath), "%s.tmp", spath);
        remove(tpath);
        snprintf(bpath, sizeof(bpath), "%s.bak", spath);
        remove(bpath);
        fsdevCommitDevice("sdmc");
        LOGI("http", "Deleted character id=%lld", (long long)cid);
      }
      sb_append_cstr(out_body, "{\"ok\":true,\"deletePendingUntil\":0}");
      return 200;
    }

    if (strcmp(sub, "/delete-cancel") == 0) {
      NdCharSummary *cs = find_char_by_id(cid, NULL);
      if (cs) { cs->deletePendingUntil = 0; store_save_chars(); }
      sb_append_cstr(out_body, "{\"ok\":true}");
      return 200;
    }
  }

  /* Account Save */
  if (strcmp(path, "/api/v1/account/save") == 0 || strcmp(path, "/account/save") == 0) {
    char apath[320];
    saves_path("account.json", apath, sizeof(apath));
    if (strcmp(method, "GET") == 0) {
      size_t flen = 0;
      char *raw = read_save_json_recovered(apath, &flen);
      if (!raw || flen == 0) {
        free(raw);
        sb_append_cstr(out_body, "{\"characterId\":0,\"revision\":0,\"data\":\"\",\"savedAt\":0}");
        return 200;
      }
      snprintf(num, sizeof(num), "{\"characterId\":0,\"revision\":%lld,\"data\":",
               (long long)(g_store.account_rev > 0 ? g_store.account_rev : 1));
      sb_append_cstr(out_body, num);
      sb_append_escaped_json_str(out_body, raw, flen);
      snprintf(num, sizeof(num), ",\"savedAt\":%lld}", (long long)now);
      sb_append_cstr(out_body, num);
      free(raw);
      return 200;
    }
    size_t dlen = 0;
    char *acc_data = json_get_alloc_string(body, body_len, "data", &dlen);
    const char *to_write = NULL;
    size_t to_len = 0;
    if (acc_data && dlen > 0) {
      to_write = acc_data;
      to_len = dlen;
    } else if (body && body_len > 0) {
      to_write = body;
      to_len = body_len;
    }
    if (!to_write || !is_valid_json_object(to_write, to_len)) {
      free(acc_data);
      LOGW("http", "PUT /account/save rejected: missing or invalid JSON (body_len=%zu dlen=%zu)",
           body_len, dlen);
      sb_append_cstr(out_body, "{\"error\":\"InvalidAccountSaveData\"}");
      return 400;
    }
    int awrc = write_atomic_file(apath, to_write, to_len);
    free(acc_data);
    if (awrc != 0) {
      sb_append_cstr(out_body, "{\"error\":\"WriteFailed\"}");
      return 500;
    }
    g_store.account_rev++;
    store_save_meta();
    snprintf(num, sizeof(num), "{\"revision\":%lld,\"savedAt\":%lld}",
             (long long)g_store.account_rev, (long long)now);
    sb_append_cstr(out_body, num);
    return 200;
  }

  /* Account delete (stub ok) */
  if (strcmp(path, "/api/v1/account/delete") == 0 || strcmp(path, "/auth/v1/account/delete") == 0 ||
      strcmp(path, "/account/delete") == 0) {
    sb_append_cstr(out_body, "{\"ok\":true}");
    return 200;
  }

  /* Play lock / Heartbeat */
  if (strcmp(path, "/api/v1/play/enter") == 0 || strcmp(path, "/api/v1/play/heartbeat") == 0 ||
      strcmp(path, "/play/enter") == 0 || strcmp(path, "/play/heartbeat") == 0) {
    int64_t cid = g_store.char_count > 0 ? g_store.chars[0].id : 1;
    if (body && body_len > 0) json_get_i64(body, body_len, "characterId", &cid);
    snprintf(num, sizeof(num),
             "{\"locked\":false,\"mine\":true,\"characterId\":%lld,\"expiresInSeconds\":3600}",
             (long long)cid);
    sb_append_cstr(out_body, num);
    return 200;
  }
  if (strcmp(path, "/api/v1/play/leave") == 0 || strcmp(path, "/play/leave") == 0) {
    sb_append_cstr(out_body, "{\"ok\":true}");
    return 200;
  }

  /* Live gates / Rates */
  if (strcmp(path, "/api/v1/live/gates") == 0 || strcmp(path, "/live/gates") == 0) {
    nd_mod_rates_load(NULL);
    NdAdminEvent *evs = calloc(MAX_ADMIN_EVENTS, sizeof(NdAdminEvent));
    int ecnt = evs ? load_admin_events(evs) : 0;
    snprintf(num, sizeof(num), "{\"code\":\"ok\",\"phase\":%d,\"levelCap\":%d,\"events\":[",
             g_nd_mod_rates.server_phase, g_nd_mod_rates.level_cap);
    sb_append_cstr(out_body, num);
    int first = 1;
    for (int i = 0; i < ecnt; i++) {
      if (evs[i].enabled && evs[i].phaseKey[0]) {
        if (!first) sb_append_cstr(out_body, ",");
        sb_append_escaped_json_str(out_body, evs[i].phaseKey, strlen(evs[i].phaseKey));
        first = 0;
      }
    }
    free(evs);
    sb_append_cstr(out_body, "],\"caps\":[]}");
    return 200;
  }
  if (strcmp(path, "/api/v1/rates") == 0 || strcmp(path, "/rates") == 0) {
    nd_mod_rates_load(NULL);
    snprintf(num, sizeof(num),
             "{\"exp\":%.3f,\"drop\":%.3f,\"skill\":%.3f,\"dataVersion\":\"0.3.61\"}",
             (double)g_nd_mod_rates.monster_exp_pct / 100.0,
             (double)g_nd_mod_rates.drop_rate_pct / 100.0,
             (double)g_nd_mod_rates.skill_exp_pct / 100.0);
    sb_append_cstr(out_body, num);
    return 200;
  }

  /* Events, Mail, Privilege, Rank, World channels */
  if (strncmp(path, "/api/v1/events", 14) == 0 || strncmp(path, "/events", 7) == 0) {
    const char *esub = (strncmp(path, "/api/v1/events", 14) == 0) ? path + 14 : path + 7;
    NdAdminEvent *evs = calloc(MAX_ADMIN_EVENTS, sizeof(NdAdminEvent));
    int ecnt = evs ? load_admin_events(evs) : 0;
    if (strcmp(method, "POST") == 0 && esub[0] == '/' && isdigit((unsigned char)esub[1])) {
      char *act = NULL;
      int64_t eid = strtoll(esub + 1, &act, 10);
      NdAdminEvent *found = NULL;
      for (int i = 0; i < ecnt; i++) {
        if (evs[i].id == eid) { found = &evs[i]; break; }
      }
      if (!found || !found->enabled) {
        free(evs);
        sb_append_cstr(out_body, "{\"error\":\"EventUnavailable\",\"result\":\"unavailable\"}");
        return 404;
      }
      if (act && strcmp(act, "/coupon") == 0 && found->coupon[0]) {
        char code[64] = "";
        if (body && body_len > 0) json_get_str(body, body_len, "code", code, sizeof(code));
        if (strcasecmp(code, found->coupon) != 0) {
          free(evs);
          sb_append_cstr(out_body, "{\"error\":\"InvalidCoupon\",\"result\":\"invalid_coupon\"}");
          return 400;
        }
      }
      found->claimed = 1;
      save_admin_events(evs, ecnt);
      nd_http_enqueue_grant(found->itemCat, found->itemId, found->itemQty, 0, found->gold);
      snprintf(num, sizeof(num), "{\"eventId\":%lld,\"result\":\"ok\",\"gold\":%lld,\"items\":[],\"granted\":[",
               (long long)found->id, (long long)found->gold);
      sb_append_cstr(out_body, num);
      if (found->itemCat[0] && found->itemId > 0 && found->itemQty > 0) {
        sb_append_cstr(out_body, "{\"category\":");
        sb_append_escaped_json_str(out_body, found->itemCat, strlen(found->itemCat));
        snprintf(num, sizeof(num), ",\"id\":%d,\"rec\":0,\"qty\":%d}", found->itemId, found->itemQty);
        sb_append_cstr(out_body, num);
      }
      sb_append_cstr(out_body, "],\"grants\":[");
      if (found->itemCat[0] && found->itemId > 0 && found->itemQty > 0) {
        sb_append_cstr(out_body, "{\"category\":");
        sb_append_escaped_json_str(out_body, found->itemCat, strlen(found->itemCat));
        snprintf(num, sizeof(num), ",\"id\":%d,\"rec\":0,\"qty\":%d}", found->itemId, found->itemQty);
        sb_append_cstr(out_body, num);
      }
      sb_append_cstr(out_body, "]}");
      free(evs);
      return 200;
    }

    sb_append_cstr(out_body, "{\"events\":[");
    int first = 1;
    for (int i = 0; i < ecnt; i++) {
      const NdAdminEvent *e = &evs[i];
      if (!e->enabled) continue;
      if (!first) sb_append_cstr(out_body, ",");
      first = 0;
      snprintf(num, sizeof(num), "{\"id\":%lld,\"type\":", (long long)e->id);
      sb_append_cstr(out_body, num);
      sb_append_escaped_json_str(out_body, e->type, strlen(e->type));
      snprintf(num, sizeof(num), ",\"level\":%d,\"rewardPackage\":\"\",\"name\":", e->level);
      sb_append_cstr(out_body, num);
      sb_append_escaped_json_str(out_body, e->name, strlen(e->name));
      snprintf(num, sizeof(num),
               ",\"sex\":0,\"clan\":99,\"startUtc\":1700000000,\"endUtc\":4102444800,\"claimed\":%s,\"gold\":%lld,\"coupon\":",
               e->claimed ? "true" : "false", (long long)e->gold);
      sb_append_cstr(out_body, num);
      sb_append_escaped_json_str(out_body, e->coupon, strlen(e->coupon));
      sb_append_cstr(out_body, ",\"couponSegments\":1,\"rewards\":[");
      if (e->itemCat[0] && e->itemId > 0 && e->itemQty > 0) {
        sb_append_cstr(out_body, "{\"category\":");
        sb_append_escaped_json_str(out_body, e->itemCat, strlen(e->itemCat));
        sb_append_cstr(out_body, ",\"type\":");
        sb_append_escaped_json_str(out_body, e->itemCat, strlen(e->itemCat));
        snprintf(num, sizeof(num), ",\"id\":%d,\"rec\":0,\"qty\":%d}", e->itemId, e->itemQty);
        sb_append_cstr(out_body, num);
      }
      sb_append_cstr(out_body, "]}");
    }
    sb_append_cstr(out_body, "]}");
    free(evs);
    return 200;
  }

  if (strncmp(path, "/api/v1/mail", 12) == 0 || strncmp(path, "/mail", 5) == 0) {
    const char *msub = (strncmp(path, "/api/v1/mail", 12) == 0) ? path + 12 : path + 5;
    int64_t next_id = 1;
    NdAdminMail *mails = calloc(MAX_ADMIN_MAILS, sizeof(NdAdminMail));
    int mcnt = mails ? load_admin_mail(mails, &next_id) : 0;

    int64_t cid_filter = 0;
    int64_t mail_id = 0;
    const char *tail = "";
    if (msub[0] == '/' && isdigit((unsigned char)msub[1])) {
      char *p1 = NULL;
      cid_filter = strtoll(msub + 1, &p1, 10);
      if (p1 && p1[0] == '/' && isdigit((unsigned char)p1[1])) {
        char *p2 = NULL;
        mail_id = strtoll(p1 + 1, &p2, 10);
        tail = p2 ? p2 : "";
      } else if (p1) {
        tail = p1;
      }
    }

    if (mail_id > 0) {
      int midx = -1;
      for (int i = 0; i < mcnt; i++) {
        if (mails[i].id == mail_id) { midx = i; break; }
      }
      if (midx < 0) {
        free(mails);
        sb_append_cstr(out_body, "{\"code\":\"not_found\"}");
        return 404;
      }
      if (strcmp(method, "DELETE") == 0 || strcmp(tail, "/delete") == 0) {
        for (int j = midx; j + 1 < mcnt; j++) mails[j] = mails[j + 1];
        mcnt--;
        save_admin_mail(mails, mcnt, next_id);
        free(mails);
        sb_append_cstr(out_body, "{\"code\":\"ok\"}");
        return 200;
      }
      if (strcmp(tail, "/claim") == 0) {
        int64_t gdelta = mails[midx].claimed ? 0 : mails[midx].gold;
        mails[midx].claimed = 1;
        if (mails[midx].readAt == 0) mails[midx].readAt = now;
        save_admin_mail(mails, mcnt, next_id);
        if (gdelta > 0) nd_http_enqueue_grant("", 0, 0, 0, gdelta);
        snprintf(num, sizeof(num), "{\"code\":\"ok\",\"state\":\"claimed\",\"goldDelta\":%lld}", (long long)gdelta);
        sb_append_cstr(out_body, num);
        free(mails);
        return 200;
      }
      if (mails[midx].readAt == 0) {
        mails[midx].readAt = now;
        save_admin_mail(mails, mcnt, next_id);
      }
      const NdAdminMail *m = &mails[midx];
      snprintf(num, sizeof(num),
               "{\"id\":%lld,\"toChar\":%lld,\"fromChar\":%lld,\"sentAt\":%lld,\"readAt\":%lld,\"fromName\":",
               (long long)m->id, (long long)m->toChar, (long long)m->fromChar,
               (long long)m->sentAt, (long long)m->readAt);
      sb_append_cstr(out_body, num);
      sb_append_escaped_json_str(out_body, m->fromName, strlen(m->fromName));
      sb_append_cstr(out_body, ",\"subject\":");
      sb_append_escaped_json_str(out_body, m->subject, strlen(m->subject));
      sb_append_cstr(out_body, ",\"body\":");
      sb_append_escaped_json_str(out_body, m->body, strlen(m->body));
      snprintf(num, sizeof(num), ",\"gold\":%lld,\"claimed\":%s}",
               (long long)m->gold, m->claimed ? "true" : "false");
      sb_append_cstr(out_body, num);
      free(mails);
      return 200;
    }

    int match_cnt = 0, unread_cnt = 0;
    for (int i = 0; i < mcnt; i++) {
      if (cid_filter == 0 || mails[i].toChar == 0 || mails[i].toChar == cid_filter) {
        match_cnt++;
        if (mails[i].readAt == 0) unread_cnt++;
      }
    }
    snprintf(num, sizeof(num), "{\"code\":\"ok\",\"count\":%d,\"unread\":%d,\"max\":50,\"mails\":[",
             match_cnt, unread_cnt);
    sb_append_cstr(out_body, num);
    int first = 1;
    for (int i = 0; i < mcnt; i++) {
      const NdAdminMail *m = &mails[i];
      if (cid_filter != 0 && m->toChar != 0 && m->toChar != cid_filter) continue;
      if (!first) sb_append_cstr(out_body, ",");
      first = 0;
      snprintf(num, sizeof(num),
               "{\"id\":%lld,\"toChar\":%lld,\"fromChar\":%lld,\"sentAt\":%lld,\"readAt\":%lld,\"fromName\":",
               (long long)m->id, (long long)m->toChar, (long long)m->fromChar,
               (long long)m->sentAt, (long long)m->readAt);
      sb_append_cstr(out_body, num);
      sb_append_escaped_json_str(out_body, m->fromName, strlen(m->fromName));
      sb_append_cstr(out_body, ",\"subject\":");
      sb_append_escaped_json_str(out_body, m->subject, strlen(m->subject));
      sb_append_cstr(out_body, ",\"body\":");
      sb_append_escaped_json_str(out_body, m->body, strlen(m->body));
      sb_append_cstr(out_body, "}");
    }
    sb_append_cstr(out_body, "]}");
    free(mails);
    return 200;
  }

  if (strncmp(path, "/api/v1/privilege", 17) == 0 || strncmp(path, "/privilege", 10) == 0) {
    nd_mod_rates_load(NULL);
    const char *un = g_nd_mod_rates.unlock_all_privilege ? "true" : "false";
    int cl_days = g_nd_mod_rates.unlock_all_privilege ? 30 : 0;
    int cl_day  = g_nd_mod_rates.unlock_all_privilege ? 1 : 0;
    char priv_buf[768];
    snprintf(priv_buf, sizeof(priv_buf),
             "{\"code\":\"ok\",\"unlocked\":%s,\"bpPaid\":%s,\"cuulongActive\":%s,\"firstTopup\":%s,"
             "\"privilege\":{\"red\":false,"
             "\"pass\":{\"active\":true,\"unlocked\":true,\"unlockLevel\":1,\"paid\":%s,"
             "\"level\":1,\"maxLevel\":40,\"pointsPerLevel\":100,\"pointsInLevel\":0,"
             "\"weekPoints\":0,\"weekCap\":700,\"endsAt\":4102444800,\"freeClaimed\":[],\"paidClaimed\":[],\"tasks\":[]},"
             "\"cuulong\":{\"active\":%s,\"canBuy\":true,\"daysLeft\":%d,\"cycleDay\":%d,"
             "\"loginDays\":%d,\"dailyClaimed\":false,\"milestonesClaimed\":[],\"milestonesReady\":[]},"
             "\"firstTopup\":{\"paid\":%s,\"otherCharacter\":false,\"ready\":[],\"claimed\":[]}}}",
             un, un, un, un,
             un, un, cl_days, cl_day, cl_day, un);
    sb_append_cstr(out_body, priv_buf);
    return 200;
  }
  if (strncmp(path, "/api/v1/arena", 13) == 0 || strncmp(path, "/arena", 6) == 0) {
    const char *asub = (strncmp(path, "/api/v1/arena", 13) == 0) ? path + 13 : path + 6;
    if (strcmp(method, "POST") == 0) {
      sb_append_cstr(out_body, "{\"error\":\"offline\",\"code\":\"offline\"}");
      return 400;
    }
    if (strcmp(asub, "/top") == 0) {
      sb_append_cstr(out_body, "{\"rows\":[");
      for (int i = 0; i < g_store.char_count; i++) {
        const NdCharSummary *c = &g_store.chars[i];
        if (i > 0) sb_append_cstr(out_body, ",");
        snprintf(num, sizeof(num),
                 "{\"rank\":%d,\"clan\":%d,\"level\":%d,\"points\":1000,\"tier\":0,\"division\":0,"
                 "\"characterId\":%lld,\"name\":",
                 i + 1, (int)strtol(c->clan, NULL, 10), c->level, (long long)c->id);
        sb_append_cstr(out_body, num);
        sb_append_escaped_json_str(out_body, c->name, strlen(c->name));
        sb_append_cstr(out_body, ",\"tierCode\":\"\"}");
      }
      sb_append_cstr(out_body, "]}");
      return 200;
    }
    if (strstr(asub, "/history") != NULL) {
      sb_append_cstr(out_body, "{\"rows\":[]}");
      return 200;
    }
    sb_append_cstr(out_body,
        "{\"season\":{\"id\":1,\"startsAt\":1700000000,\"endsAt\":4102444800,\"open\":true,\"running\":true},"
        "\"me\":{\"points\":1000,\"tier\":0,\"division\":0,\"rank\":1,\"bestTier\":0,"
        "\"wins\":0,\"losses\":0,\"draws\":0,\"streak\":0,\"matches\":0,\"todayCounted\":0,"
        "\"weekMatches\":0,\"tierCode\":\"\",\"lockedUntil\":0,\"milestones\":[]},"
        "\"queue\":{\"state\":\"none\",\"since\":0,\"matchId\":0,\"readyExpiresAt\":0,\"iAccepted\":false},"
        "\"last\":null}");
    return 200;
  }
  if (strncmp(path, "/api/v1/rank", 12) == 0 || strncmp(path, "/rank", 5) == 0) {
    if (strcmp(method, "POST") == 0) sb_append_cstr(out_body, "{\"position\":1}");
    else sb_append_cstr(out_body, "{\"questId\":0,\"who\":\"\",\"dataType\":0,\"rows\":[]}");
    return 200;
  }
  if (strncmp(path, "/api/v1/world/channels", 22) == 0 || strncmp(path, "/world/channels", 15) == 0) {
    sb_append_cstr(out_body, "{\"channels\":[{\"zoneId\":1,\"channel\":1,\"players\":1,\"capacity\":200,\"full\":false,\"load\":0}]}");
    return 200;
  }

  /* Explicitly reject online-only authoritative state sync routes (eco/quest) with 503
   * so the client NEVER parses an empty 200 OK JSON as authoritative gold=0 / bag=[]! */
  if (strncmp(path, "/api/v1/eco/", 12) == 0 || strncmp(path, "/eco/", 5) == 0 ||
      strncmp(path, "/api/v1/quest/", 14) == 0 || strncmp(path, "/quest/", 7) == 0) {
    LOGI("http", "Offline sync route rejected cleanly: %s %s -> 503", method, raw_path);
    sb_append_cstr(out_body, "{\"ok\":false,\"error\":\"offline\"}");
    return 503;
  }

  LOGW("http", "Unhandled local endpoint %s %s (returning 200 ok)", method, raw_path);
  sb_append_cstr(out_body, "{\"ok\":true,\"code\":\"ok\"}");
  return 200;
}

/* ---- HTTP Framing + Gzip Inflation ---- */
static const char *find_hdr_end(const char *buf, size_t len) {
  if (len < 4) return NULL;
  for (size_t i = 0; i + 4 <= len; i++) {
    if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n')
      return buf + i;
  }
  return NULL;
}

static int hdr_contains_ci(const char *hdrs, size_t hlen, const char *needle) {
  size_t nlen = strlen(needle);
  if (hlen < nlen) return 0;
  for (size_t i = 0; i + nlen <= hlen; i++) {
    if (strncasecmp(hdrs + i, needle, nlen) == 0) return 1;
  }
  return 0;
}

static long hdr_content_length(const char *hdrs, size_t hlen) {
  const char *p = hdrs;
  const char *end = hdrs + hlen;
  while (p < end) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t l = eol ? (size_t)(eol - p) : (size_t)(end - p);
    if (l >= 15 && strncasecmp(p, "Content-Length:", 15) == 0) {
      return strtol(p + 15, NULL, 10);
    }
    p = eol ? eol + 1 : end;
  }
  return -1;
}

static int parse_chunked_body(const char *raw, size_t raw_len, SBuf *out_body) {
  size_t pos = 0;
  while (pos < raw_len) {
    const char *line = raw + pos;
    const char *cr = memchr(line, '\r', raw_len - pos);
    if (!cr || (size_t)(cr - raw) + 2 > raw_len || cr[1] != '\n') return 0;
    unsigned long chunk_sz = strtoul(line, NULL, 16);
    pos = (size_t)(cr - raw) + 2;
    if (chunk_sz == 0) {
      /* Terminator chunk (needs trailing \r\n) */
      if (pos + 2 <= raw_len && raw[pos] == '\r' && raw[pos + 1] == '\n') return 1;
      return (pos <= raw_len) ? 1 : 0;
    }
    if (pos + chunk_sz + 2 > raw_len) return 0;
    sb_append(out_body, raw + pos, chunk_sz);
    pos += chunk_sz + 2;
  }
  return 0;
}

static char *inflate_gzip(const char *in, size_t in_len, size_t *out_len) {
  z_stream zs;
  memset(&zs, 0, sizeof(zs));
  if (inflateInit2(&zs, 32 + MAX_WBITS) != Z_OK) return NULL;
  zs.next_in = (Bytef *)(uintptr_t)in;
  zs.avail_in = (uInt)in_len;

  size_t cap = in_len * 4 + 1024;
  if (cap < 4096) cap = 4096;
  char *out = malloc(cap);
  if (!out) { inflateEnd(&zs); return NULL; }

  int rc;
  do {
    if (zs.total_out >= cap - 1) {
      size_t ncap = cap * 2;
      char *nb = realloc(out, ncap);
      if (!nb) { free(out); inflateEnd(&zs); return NULL; }
      out = nb;
      cap = ncap;
    }
    zs.next_out = (Bytef *)(out + zs.total_out);
    zs.avail_out = (uInt)(cap - 1 - zs.total_out);
    rc = inflate(&zs, Z_NO_FLUSH);
  } while (rc == Z_OK || (rc == Z_BUF_ERROR && zs.avail_out == 0));

  if (rc != Z_STREAM_END) {
    LOGW("http", "inflate_gzip failed rc=%d in=%zu out=%lu", rc, in_len, (unsigned long)zs.total_out);
    free(out);
    inflateEnd(&zs);
    return NULL;
  }
  *out_len = (size_t)zs.total_out;
  out[*out_len] = '\0';
  inflateEnd(&zs);
  return out;
}

static void vsock_append_resp(NdVSock *s, const char *data, size_t len) {
  char *nb = realloc(s->resp_buf, s->resp_len + len + 1);
  if (!nb) return;
  s->resp_buf = nb;
  memcpy(s->resp_buf + s->resp_len, data, len);
  s->resp_len += len;
  s->resp_buf[s->resp_len] = '\0';
  s->resp_ready = 1;
}

static void try_process_http_request(NdVSock *s, char *log_out, size_t log_cap) {
  if (log_out && log_cap) log_out[0] = '\0';
  if (!s->req_buf || s->req_len < 4) return;
  const char *hend = find_hdr_end(s->req_buf, s->req_len);
  if (!hend) return;

  size_t hlen = (size_t)(hend - s->req_buf);
  const char *body_raw = hend + 4;
  size_t have_body = s->req_len - (hlen + 4);

  int is_chunked = hdr_contains_ci(s->req_buf, hlen, "Transfer-Encoding: chunked");
  long content_len = hdr_content_length(s->req_buf, hlen);
  if (content_len < 0) content_len = 0;

  if (!s->sent_100 && have_body == 0 &&
      hdr_contains_ci(s->req_buf, hlen, "Expect: 100-continue")) {
    s->sent_100 = 1;
    const char *c100 = "HTTP/1.1 100 Continue\r\n\r\n";
    vsock_append_resp(s, c100, strlen(c100));
    return;
  }

  SBuf decoded_body = {0};
  const char *final_body = body_raw;
  size_t final_len = 0;

  if (is_chunked) {
    if (!parse_chunked_body(body_raw, have_body, &decoded_body)) {
      free(decoded_body.buf);
      return; /* wait for more chunks */
    }
    final_body = decoded_body.buf ? decoded_body.buf : "";
    final_len = decoded_body.len;
  } else {
    if (have_body < (size_t)content_len) return; /* wait for full body */
    final_len = (size_t)content_len;
  }

  /* Parse request line: METHOD SP PATH SP HTTP/... */
  char method[16] = "GET", req_path[512] = "/";
  const char *eol = memchr(s->req_buf, '\r', hlen);
  size_t rllen = eol ? (size_t)(eol - s->req_buf) : hlen;
  const char *sp1 = memchr(s->req_buf, ' ', rllen);
  if (sp1) {
    size_t ml = (size_t)(sp1 - s->req_buf);
    if (ml >= sizeof(method)) ml = sizeof(method) - 1;
    memcpy(method, s->req_buf, ml);
    method[ml] = '\0';
    const char *pstart = sp1 + 1;
    const char *sp2 = memchr(pstart, ' ', (size_t)((s->req_buf + rllen) - pstart));
    size_t pl = sp2 ? (size_t)(sp2 - pstart) : (size_t)((s->req_buf + rllen) - pstart);
    if (pl >= sizeof(req_path)) pl = sizeof(req_path) - 1;
    memcpy(req_path, pstart, pl);
    req_path[pl] = '\0';
  }

  char *gunzipped = NULL;
  int has_gz_magic = (final_len >= 2 && (unsigned char)final_body[0] == 0x1f && (unsigned char)final_body[1] == 0x8b);
  int has_gz_hdr = hdr_contains_ci(s->req_buf, hlen, "Content-Encoding") &&
                   hdr_contains_ci(s->req_buf, hlen, "gzip");
  if (final_len > 0 && (has_gz_magic || has_gz_hdr)) {
    size_t gzlen = 0;
    gunzipped = inflate_gzip(final_body, final_len, &gzlen);
    if (gunzipped) {
      final_body = gunzipped;
      final_len = gzlen;
    } else if (has_gz_magic) {
      const char *bad = "{\"error\":\"InvalidGzip\"}";
      size_t badl = strlen(bad);
      char hdr[256];
      int hsz = snprintf(hdr, sizeof(hdr),
                         "HTTP/1.1 400 Bad Request\r\n"
                         "Content-Type: application/json; charset=utf-8\r\n"
                         "Content-Length: %zu\r\n"
                         "Connection: close\r\n\r\n", badl);
      vsock_append_resp(s, hdr, (size_t)hsz);
      vsock_append_resp(s, bad, badl);
      s->resp_done = 1;
      if (log_out && log_cap) snprintf(log_out, log_cap, "[http] %s %s -> 400 (bad gzip %zu B)", method, req_path, final_len);
      free(decoded_body.buf);
      s->req_len = 0;
      return;
    }
  }

  SBuf resp_body = {0};
  int status = nd_http_dispatch(method, req_path, final_body, final_len, &resp_body);
  const char *reason = (status == 200) ? "OK" : (status == 404) ? "Not Found" : (status == 409) ? "Conflict" : (status == 500) ? "Internal Server Error" : "Bad Request";
  const char *bptr = resp_body.buf ? resp_body.buf : "{}";
  size_t blen = resp_body.buf ? resp_body.len : 2;

  char hdr[256];
  int hsz = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: application/json; charset=utf-8\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n\r\n",
                     status, reason, blen);
  vsock_append_resp(s, hdr, (size_t)hsz);
  vsock_append_resp(s, bptr, blen);
  s->resp_done = 1;
  if (log_out && log_cap) {
    snprintf(log_out, log_cap, "[http] %s %s -> %d (%zu B)", method, req_path, status, blen);
  }

  free(resp_body.buf);
  free(gunzipped);
  free(decoded_body.buf);
  s->req_len = 0;
}

/* ---- Socket Table API ---- */
static NdVSock *get_vsock(int fd) {
  if (fd < ND_VSOCK_FD_BASE || fd >= ND_VSOCK_FD_BASE + ND_VSOCK_MAX) return NULL;
  NdVSock *s = &g_socks[fd - ND_VSOCK_FD_BASE];
  return s->in_use ? s : NULL;
}

int nd_net_is_fd(int fd) {
  return (fd >= ND_VSOCK_FD_BASE && fd < ND_VSOCK_FD_BASE + ND_VSOCK_MAX &&
          g_socks[fd - ND_VSOCK_FD_BASE].in_use);
}

int nd_net_socket(int domain, int type, int protocol) {
  (void)protocol;
  /* Permit only AF_INET + SOCK_STREAM (strip Linux SOCK_NONBLOCK/SOCK_CLOEXEC flags) */
  int stype = type & 0xf;
  if (domain == BIONIC_AF_INET && stype == BIONIC_SOCK_STREAM) {
    mutexLock(&g_net_mtx);
    int fd = -1;
    for (int i = 0; i < ND_VSOCK_MAX; i++) {
      if (!g_socks[i].in_use) {
        memset(&g_socks[i], 0, sizeof(g_socks[i]));
        g_socks[i].in_use = 1;
        g_socks[i].nonblock = ((type & 0x800) != 0);
        fd = ND_VSOCK_FD_BASE + i;
        break;
      }
    }
    mutexUnlock(&g_net_mtx);
    if (fd < 0) { errno = EMFILE; return -1; }
    nd_http_note_activity();
    return fd;
  }
  static int logged = 0;
  if (!logged && (domain == BIONIC_AF_INET || domain == BIONIC_AF_INET6 || domain == NEWLIB_AF_INET6)) {
    logged = 1;
    debugPrintf("[net] internet/non-stream socket refused (domain=%d type=%d)\n", domain, type);
  }
  errno = ENETDOWN;
  return -1;
}

int nd_net_connect(int fd, const void *addr, unsigned addrlen) {
  const struct bionic_sockaddr_in *sa = (const struct bionic_sockaddr_in *)addr;
  if (!sa || addrlen < 8 || sa->sin_family != BIONIC_AF_INET) {
    errno = ECONNREFUSED;
    return -1;
  }
  uint32_t ip = nd_htonl(sa->sin_addr);
  uint16_t port = nd_htons(sa->sin_port);
  /* Only permit loopback 127.0.0.1:5080 */
  if (ip != 0x7f000001u || port != 5080u) {
    debugPrintf("[net] connect refused to %u.%u.%u.%u:%u\n",
                (ip >> 24) & 255, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
    errno = ECONNREFUSED;
    return -1;
  }
  mutexLock(&g_net_mtx);
  NdVSock *s = get_vsock(fd);
  if (!s) {
    mutexUnlock(&g_net_mtx);
    errno = EBADF;
    return -1;
  }
  s->connected = 1;
  s->addr_be = sa->sin_addr;
  s->port_be = sa->sin_port;
  mutexUnlock(&g_net_mtx);
  nd_http_note_activity();
  debugPrintf("[net] connect 127.0.0.1:5080 fd=%d\n", fd);
  return 0;
}

long nd_net_send(int fd, const void *buf, size_t len, int flags) {
  (void)flags;
  if (!buf && len > 0) { errno = EINVAL; return -1; }
  char log_line[256] = {0};
  mutexLock(&g_net_mtx);
  NdVSock *s = get_vsock(fd);
  if (!s || !s->connected) {
    mutexUnlock(&g_net_mtx);
    errno = ENOTCONN;
    return -1;
  }
  if (len > 0) {
    if (s->req_len + len + 1 > s->req_cap) {
      size_t ncap = s->req_cap ? s->req_cap * 2 : 4096;
      while (ncap < s->req_len + len + 1) ncap *= 2;
      char *nb = realloc(s->req_buf, ncap);
      if (!nb) {
        mutexUnlock(&g_net_mtx);
        errno = ENOMEM;
        return -1;
      }
      s->req_buf = nb;
      s->req_cap = ncap;
    }
    memcpy(s->req_buf + s->req_len, buf, len);
    s->req_len += len;
    s->req_buf[s->req_len] = '\0';
    try_process_http_request(s, log_line, sizeof(log_line));
  }
  mutexUnlock(&g_net_mtx);
  if (len > 0) nd_http_note_activity();
  if (log_line[0]) debugPrintf("%s\n", log_line);
  return (long)len;
}

long nd_net_recv(int fd, void *buf, size_t len, int flags) {
  (void)flags;
  mutexLock(&g_net_mtx);
  NdVSock *s = get_vsock(fd);
  if (!s || !s->connected) {
    mutexUnlock(&g_net_mtx);
    errno = ENOTCONN;
    return -1;
  }
  size_t avail = s->resp_len - s->resp_pos;
  if (avail == 0) {
    int done = s->resp_done;
    mutexUnlock(&g_net_mtx);
    if (done) return 0; /* EOF cleanly */
    errno = 11; /* EAGAIN / EWOULDBLOCK on bionic */
    return -1;
  }
  size_t n = (len < avail) ? len : avail;
  if (n > 0 && buf) {
    memcpy(buf, s->resp_buf + s->resp_pos, n);
    s->resp_pos += n;
  }
  mutexUnlock(&g_net_mtx);
  return (long)n;
}

long nd_net_sendto(int fd, const void *buf, size_t len, int flags, const void *addr, unsigned alen) {
  (void)addr; (void)alen;
  return nd_net_send(fd, buf, len, flags);
}

long nd_net_recvfrom(int fd, void *buf, size_t len, int flags, void *addr, unsigned *alen) {
  if (addr && alen && *alen >= sizeof(struct bionic_sockaddr_in)) {
    struct bionic_sockaddr_in *sa = (struct bionic_sockaddr_in *)addr;
    memset(sa, 0, sizeof(*sa));
    sa->sin_family = BIONIC_AF_INET;
    sa->sin_addr = nd_htonl(0x7f000001u);
    sa->sin_port = nd_htons(5080u);
    *alen = sizeof(*sa);
  }
  return nd_net_recv(fd, buf, len, flags);
}

int nd_net_close(int fd) {
  mutexLock(&g_net_mtx);
  NdVSock *s = get_vsock(fd);
  if (!s) {
    mutexUnlock(&g_net_mtx);
    errno = EBADF;
    return -1;
  }
  free(s->req_buf);
  free(s->resp_buf);
  memset(s, 0, sizeof(*s));
  mutexUnlock(&g_net_mtx);
  nd_http_note_activity();
  return 0;
}

int nd_net_shutdown(int fd, int how) {
  (void)how;
  return nd_net_is_fd(fd) ? 0 : -1;
}

int nd_net_setsockopt(int fd, int level, int optname, const void *optval, unsigned optlen) {
  (void)fd; (void)level; (void)optname; (void)optval; (void)optlen;
  return 0;
}

int nd_net_getsockopt(int fd, int level, int optname, void *optval, unsigned *optlen) {
  if (nd_net_is_fd(fd) && optval && optlen && *optlen >= 4) {
    if ((level == BIONIC_SOL_SOCKET && optname == BIONIC_SO_ERROR) ||
        (level == 0xffff && optname == 0x1007)) {
      *(int32_t *)optval = 0;
      *optlen = 4;
      return 0;
    }
    memset(optval, 0, *optlen);
    return 0;
  }
  return -1;
}

int nd_net_getsockname(int fd, void *addr, unsigned *addrlen) {
  if (!nd_net_is_fd(fd) || !addr || !addrlen || *addrlen < sizeof(struct bionic_sockaddr_in))
    return -1;
  struct bionic_sockaddr_in *sa = (struct bionic_sockaddr_in *)addr;
  memset(sa, 0, sizeof(*sa));
  sa->sin_family = BIONIC_AF_INET;
  sa->sin_addr = nd_htonl(0x7f000001u);
  sa->sin_port = nd_htons(45000u + (uint16_t)(fd - ND_VSOCK_FD_BASE));
  *addrlen = sizeof(*sa);
  return 0;
}

int nd_net_getpeername(int fd, void *addr, unsigned *addrlen) {
  if (!nd_net_is_fd(fd) || !addr || !addrlen || *addrlen < sizeof(struct bionic_sockaddr_in))
    return -1;
  struct bionic_sockaddr_in *sa = (struct bionic_sockaddr_in *)addr;
  memset(sa, 0, sizeof(*sa));
  sa->sin_family = BIONIC_AF_INET;
  sa->sin_addr = nd_htonl(0x7f000001u);
  sa->sin_port = nd_htons(5080u);
  *addrlen = sizeof(*sa);
  return 0;
}

int nd_net_poll(void *fds, unsigned long nfds, int timeout) {
  struct bionic_pollfd *pf = (struct bionic_pollfd *)fds;
  if (!pf || nfds == 0) {
    if (timeout > 0) svcSleepThread(1000000ULL);
    return 0;
  }
  int ready = 0;
  mutexLock(&g_net_mtx);
  for (unsigned long i = 0; i < nfds; i++) {
    pf[i].revents = 0;
    NdVSock *s = get_vsock(pf[i].fd);
    if (!s) continue;
    if ((pf[i].events & (BIONIC_POLLIN | BIONIC_POLLRDNORM)) &&
        (s->resp_pos < s->resp_len || s->resp_done)) {
      pf[i].revents |= (int16_t)(pf[i].events & (BIONIC_POLLIN | BIONIC_POLLRDNORM));
    }
    if ((pf[i].events & (BIONIC_POLLOUT | BIONIC_POLLWRNORM)) &&
        s->connected && !s->resp_done) {
      pf[i].revents |= (int16_t)(pf[i].events & (BIONIC_POLLOUT | BIONIC_POLLWRNORM));
    }
    if (pf[i].revents != 0) ready++;
  }
  mutexUnlock(&g_net_mtx);
  if (ready == 0 && timeout > 0) svcSleepThread(1000000ULL);
  return ready;
}

int nd_net_select(int nfds, void *rfds, void *wfds, void *efds, void *timeout) {
  (void)timeout;
  if (nfds <= 0) return 0;
  if (nfds > 1024) nfds = 1024;
  uint64_t *r = (uint64_t *)rfds;
  uint64_t *w = (uint64_t *)wfds;
  uint64_t *e = (uint64_t *)efds;

  int ready = 0;
  mutexLock(&g_net_mtx);
  int words = (nfds + 63) / 64;
  for (int wi = 0; wi < words; wi++) {
    uint64_t rmask = r ? r[wi] : 0;
    uint64_t wmask = w ? w[wi] : 0;
    uint64_t r_out = 0, w_out = 0;
    for (int bit = 0; bit < 64; bit++) {
      int fd = wi * 64 + bit;
      if (fd >= nfds) break;
      uint64_t b = 1ULL << bit;
      NdVSock *s = get_vsock(fd);
      if (!s) continue;
      if ((rmask & b) && (s->resp_pos < s->resp_len || s->resp_done)) { r_out |= b; ready++; }
      if ((wmask & b) && s->connected && !s->resp_done) { w_out |= b; ready++; }
    }
    if (r) r[wi] = r_out;
    if (w) w[wi] = w_out;
    if (e) e[wi] = 0;
  }
  mutexUnlock(&g_net_mtx);
  return ready;
}

int nd_net_fcntl(int fd, int cmd, long arg) {
  if (!nd_net_is_fd(fd)) return 0;
  mutexLock(&g_net_mtx);
  NdVSock *s = get_vsock(fd);
  int res = 0;
  if (s) {
    if (cmd == 3 /* F_GETFL */) res = s->nonblock ? BIONIC_O_NONBLOCK : 0;
    else if (cmd == 4 /* F_SETFL */) s->nonblock = ((arg & BIONIC_O_NONBLOCK) != 0);
  }
  mutexUnlock(&g_net_mtx);
  return res;
}

int nd_net_ioctl(int fd, unsigned long req, void *arg) {
  if (nd_net_is_fd(fd)) {
    if (req == BIONIC_FIONBIO && arg) {
      mutexLock(&g_net_mtx);
      NdVSock *s = get_vsock(fd);
      if (s) s->nonblock = (*(int32_t *)arg != 0);
      mutexUnlock(&g_net_mtx);
      return 0;
    }
    return 0;
  }
  return -1;
}

/* ---- DNS + Address Formatting ---- */
int nd_net_getaddrinfo(const char *node, const char *service, const void *hints, void **res) {
  (void)hints;
  if (res) *res = NULL;
  if (!node || (strcmp(node, "127.0.0.1") != 0 && strcasecmp(node, "localhost") != 0)) {
    static int logged = 0;
    if (!logged) {
      logged = 1;
      debugPrintf("[net] name lookup refused: %s (offline port)\n", node ? node : "(null)");
    }
    return -2; /* EAI_NONAME */
  }
  uint16_t port = 5080;
  if (service && isdigit((unsigned char)service[0])) {
    long p = strtol(service, NULL, 10);
    if (p > 0 && p <= 65535) port = (uint16_t)p;
  }
  struct bionic_addrinfo *ai = calloc(1, sizeof(*ai) + sizeof(struct bionic_sockaddr_in));
  if (!ai) return -10; /* EAI_MEMORY */
  struct bionic_sockaddr_in *sa = (struct bionic_sockaddr_in *)(ai + 1);
  sa->sin_family = BIONIC_AF_INET;
  sa->sin_port   = nd_htons(port);
  sa->sin_addr   = nd_htonl(0x7f000001u);

  ai->ai_flags    = 0;
  ai->ai_family   = BIONIC_AF_INET;
  ai->ai_socktype = BIONIC_SOCK_STREAM;
  ai->ai_protocol = 6; /* IPPROTO_TCP */
  ai->ai_addrlen  = sizeof(*sa);
  ai->ai_addr     = sa;
  ai->ai_next     = NULL;
  if (res) *res = ai;
  return 0;
}

void nd_net_freeaddrinfo(void *res) {
  struct bionic_addrinfo *cur = (struct bionic_addrinfo *)res;
  while (cur) {
    struct bionic_addrinfo *next = (struct bionic_addrinfo *)cur->ai_next;
    free(cur);
    cur = next;
  }
}

int nd_net_inet_pton(int af, const char *src, void *dst) {
  if (af != BIONIC_AF_INET || !src || !dst) return 0;
  unsigned a, b, c, d;
  char tail = 0;
  if (sscanf(src, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4) return 0;
  if (a > 255 || b > 255 || c > 255 || d > 255) return 0;
  uint8_t *out = (uint8_t *)dst;
  out[0] = (uint8_t)a; out[1] = (uint8_t)b; out[2] = (uint8_t)c; out[3] = (uint8_t)d;
  return 1;
}

const char *nd_net_inet_ntop(int af, const void *src, char *dst, unsigned size) {
  if (af != BIONIC_AF_INET || !src || !dst || size < 16) return NULL;
  const uint8_t *b = (const uint8_t *)src;
  snprintf(dst, size, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
  return dst;
}

uint32_t nd_net_inet_addr(const char *cp) {
  uint8_t ip[4];
  if (nd_net_inet_pton(BIONIC_AF_INET, cp, ip) != 1) return 0xffffffffu;
  uint32_t v;
  memcpy(&v, ip, 4);
  return v;
}

int nd_net_inet_aton(const char *cp, void *inp) {
  return nd_net_inet_pton(BIONIC_AF_INET, cp, inp) == 1 ? 1 : 0;
}

char *nd_net_inet_ntoa(uint32_t in_addr) {
  static char buf[32];
  const uint8_t *b = (const uint8_t *)&in_addr;
  snprintf(buf, sizeof(buf), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
  return buf;
}

void nd_http_wait_idle(int min_grace_ms, int max_wait_ms) {
  if (min_grace_ms < 0) min_grace_ms = 0;
  if (max_wait_ms < min_grace_ms) max_wait_ms = min_grace_ms;
  if (max_wait_ms > 5000) max_wait_ms = 5000;

  uint64_t start_ns = nd_http_now_ns();
  int elapsed_ms = 0;
  int active_socks = 0;
  int inflight = 0;

  for (;;) {
    elapsed_ms = (int)((nd_http_now_ns() - start_ns) / 1000000ull);

    active_socks = 0;
    mutexLock(&g_net_mtx);
    for (int i = 0; i < ND_VSOCK_MAX; i++) {
      if (g_socks[i].in_use) active_socks++;
    }
    mutexUnlock(&g_net_mtx);

    inflight = __atomic_load_n(&g_save_writes_inflight, __ATOMIC_ACQUIRE);
    uint64_t now_ns = nd_http_now_ns();
    uint64_t last_act = __atomic_load_n(&g_http_last_activity_ns, __ATOMIC_ACQUIRE);
    int idle_ms = (last_act == 0 || now_ns < last_act)
                    ? 999999
                    : (int)((now_ns - last_act) / 1000000ull);

    if (elapsed_ms >= max_wait_ms) break;
    if (elapsed_ms >= min_grace_ms && active_socks == 0 && inflight == 0 && idle_ms >= 150) break;

    svcSleepThread(10000000LL); /* 10 ms slice */
  }

  mutexLock(&g_net_mtx);
  mutexLock(&g_save_io_mtx);
  fsdevCommitDevice("sdmc");
  mutexUnlock(&g_save_io_mtx);
  mutexUnlock(&g_net_mtx);

  LOGI("http", "nd_http_wait_idle done in %d ms (socks=%d inflight=%d)",
       elapsed_ms, active_socks, inflight);
}

char *nd_http_read_char_save_by_name(const char *name, size_t *out_len) {
  if (out_len) *out_len = 0;
  if (!name || !name[0]) return NULL;

  int64_t cid = 0;
  mutexLock(&g_net_mtx);
  store_load_once();
  for (int i = 0; i < g_store.char_count; i++) {
    if (strcmp(g_store.chars[i].name, name) == 0) {
      cid = g_store.chars[i].id;
      break;
    }
  }
  if (cid <= 0) {
    for (int i = 0; i < g_store.char_count; i++) {
      if (strcasecmp(g_store.chars[i].name, name) == 0) {
        cid = g_store.chars[i].id;
        break;
      }
    }
  }
  mutexUnlock(&g_net_mtx);

  if (cid <= 0) return NULL;
  char fname[64], path[320];
  snprintf(fname, sizeof(fname), "char_%lld.json", (long long)cid);
  saves_path(fname, path, sizeof(path));
  return read_save_json_recovered(path, out_len);
}
