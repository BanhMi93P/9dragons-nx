#include "nd_pgo.h"

#if defined(ND_PGO_GENERATE)

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <gcov.h>
#include <switch.h>

#include "debug_log.h"
#include "nd_config.h"

/* Bracketed by GNU ld for -fprofile-info-section=gcov_info */
extern const struct gcov_info *const __start_gcov_info[];
extern const struct gcov_info *const __stop_gcov_info[];

extern void *__real_malloc(size_t size);
extern void  __real_free(void *p);

typedef struct NdPgoAllocNode {
  struct NdPgoAllocNode *next;
} NdPgoAllocNode;

typedef struct {
  FILE           *fp;
  int             ok;
  NdPgoAllocNode *allocs;
} NdPgoStream;

static Mutex   g_dump_lock;
static Mutex   g_thread_lock;
static CondVar g_thread_cv;
static Thread  g_pgo_thread;
static int     g_locks_init   = 0;
static int     g_thread_alive = 0;
static int     g_stop         = 0;
static char    g_stream_path[320];
static char    g_io_buf[256 * 1024];

static void pgo_locks_init(void) {
  if (g_locks_init) return;
  mutexInit(&g_dump_lock);
  mutexInit(&g_thread_lock);
  condvarInit(&g_thread_cv);
  g_locks_init = 1;
}

static void pgo_write_cb(const void *data, unsigned length, void *arg) {
  NdPgoStream *s = (NdPgoStream *)arg;
  if (!s->ok || length == 0) return;
  if (fwrite(data, 1, length, s->fp) != length)
    s->ok = 0;
}

static void pgo_filename_cb(const char *name, void *arg) {
  __gcov_filename_to_gcfn(name, pgo_write_cb, arg);
}

static void *pgo_alloc_cb(unsigned length, void *arg) {
  NdPgoStream *s = (NdPgoStream *)arg;
  size_t total = sizeof(NdPgoAllocNode) + (length ? (size_t)length : 1u);
  NdPgoAllocNode *node = (NdPgoAllocNode *)__real_malloc(total);
  if (!node) {
    s->ok = 0;
    return NULL;
  }
  node->next = s->allocs;
  s->allocs = node;
  return (void *)(node + 1);
}

static void pgo_free_allocs(NdPgoStream *s) {
  NdPgoAllocNode *cur = s->allocs;
  while (cur) {
    NdPgoAllocNode *nxt = cur->next;
    __real_free(cur);
    cur = nxt;
  }
  s->allocs = NULL;
}

void nd_pgo_dump_now(void) {
  if (!g_locks_init || !g_stream_path[0]) return;
  mutexLock(&g_dump_lock);

  char tmp_path[336];
  snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", g_stream_path);

  NdPgoStream s;
  memset(&s, 0, sizeof(s));
  s.fp = fopen(tmp_path, "wb");
  if (!s.fp) {
    mutexUnlock(&g_dump_lock);
    return;
  }
  setvbuf(s.fp, g_io_buf, _IOFBF, sizeof(g_io_buf));
  s.ok = 1;

  const struct gcov_info *const *info = __start_gcov_info;
  const struct gcov_info *const *const end = __stop_gcov_info;
  __asm__("" : "+r"(info));
  size_t obj_count = 0;
  for (; info != end && s.ok; ++info) {
    if (*info) {
      __gcov_info_to_gcda(*info, pgo_filename_cb, pgo_write_cb, pgo_alloc_cb, &s);
      obj_count++;
    }
  }

  int closed_ok = (fflush(s.fp) == 0);
  if (fclose(s.fp) != 0) closed_ok = 0;
  pgo_free_allocs(&s);

  if (s.ok && closed_ok) {
    if (rename(tmp_path, g_stream_path) != 0) {
      unlink(g_stream_path);
      rename(tmp_path, g_stream_path);
    }
    struct stat st;
    unsigned kb = (stat(g_stream_path, &st) == 0) ? (unsigned)(st.st_size >> 10) : 0u;
    LOGI("pgo", "Dumped %zu objects -> %s (%u KB)", obj_count, g_stream_path, kb);
  } else {
    unlink(tmp_path);
    LOGW("pgo", "Stream dump failed (ok=%d closed=%d errno=%d)", s.ok, closed_ok, errno);
  }

  mutexUnlock(&g_dump_lock);
}

static void pgo_thread_entry(void *arg) {
  (void)arg;
  const u64 interval_ns = 120ULL * 1000000000ULL; /* every 2 minutes */
  mutexLock(&g_thread_lock);
  while (!g_stop) {
    condvarWaitTimeout(&g_thread_cv, &g_thread_lock, interval_ns);
    if (g_stop) break;
    mutexUnlock(&g_thread_lock);
    nd_pgo_dump_now();
    mutexLock(&g_thread_lock);
  }
  mutexUnlock(&g_thread_lock);
}

void nd_pgo_start(void) {
  pgo_locks_init();
  const char *root = cp_game_root();
  char dir[288];
  snprintf(dir, sizeof(dir), "%s/pgo", root);
  mkdir(dir, 0777);

  g_stream_path[0] = '\0';
  for (int n = 1; n < 10000; n++) {
    char cand[320], cand_tmp[336];
    snprintf(cand, sizeof(cand), "%s/nd_pgo_%d.stream", dir, n);
    snprintf(cand_tmp, sizeof(cand_tmp), "%s.tmp", cand);
    struct stat st;
    if (stat(cand, &st) != 0 && stat(cand_tmp, &st) != 0) {
      snprintf(g_stream_path, sizeof(g_stream_path), "%s", cand);
      break;
    }
  }
  if (!g_stream_path[0]) {
    LOGW("pgo", "No free nd_pgo_*.stream slot in %s", dir);
    return;
  }

  const struct gcov_info *const *info = __start_gcov_info;
  __asm__("" : "+r"(info));
  size_t count = (size_t)(__stop_gcov_info - info);
  LOGI("pgo", "Instrumented collector active (%zu objects) -> %s", count, g_stream_path);

  mutexLock(&g_thread_lock);
  g_stop = 0;
  mutexUnlock(&g_thread_lock);

  /* Low priority libnx thread so game/audio threads are never starved */
  if (R_SUCCEEDED(threadCreate(&g_pgo_thread, pgo_thread_entry, NULL, NULL, 0x10000, 0x3B, -2))) {
    if (R_SUCCEEDED(threadStart(&g_pgo_thread))) {
      g_thread_alive = 1;
    } else {
      threadClose(&g_pgo_thread);
    }
  }
}

void nd_pgo_stop(void) {
  if (!g_locks_init) return;
  if (g_thread_alive) {
    mutexLock(&g_thread_lock);
    g_stop = 1;
    condvarWakeAll(&g_thread_cv);
    mutexUnlock(&g_thread_lock);
    threadWaitForExit(&g_pgo_thread);
    threadClose(&g_pgo_thread);
    g_thread_alive = 0;
  }
  nd_pgo_dump_now();
}

#else

void nd_pgo_start(void) {}
void nd_pgo_dump_now(void) {}
void nd_pgo_stop(void) {}

#endif
