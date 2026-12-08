/* debug_log.c -- thread-safe logging, 256-line ring buffer, 8 MB rotation,
 * fflush/fsync persistence, and util.h compatibility bridge for 9dragons_nx.
 */
#include <switch.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>

#include "config.h"
#include "util.h"
#include "debug_log.h"
#include "nd_config.h"

#define RING_LINES 256
#define RING_COLS  256
#define LOG_MAX_BYTES (8u * 1024u * 1024u)

static Mutex    g_lock;
static int      g_lock_init = 0;
static FILE    *g_fp = NULL;
static char     g_log_dir[512] = GAME_HOME "/logs";
static char     g_log_path[576] = LOG_NAME;
static int      g_verbose = 0;
static int      g_nxlink = 0;
static int      g_exit_logged = 0;
static size_t   g_bytes_written = 0;
static uint64_t g_start_ns = 0;
static uint64_t g_last_sync_ns = 0;

static char     g_ring[RING_LINES][RING_COLS];
static unsigned g_ring_head = 0;
static unsigned g_ring_count = 0;

static uint64_t now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

uint64_t nd_log_uptime_ms(void) {
  if (!g_start_ns) return 0;
  return (now_ns() - g_start_ns) / 1000000ull;
}

const char *nd_log_dir(void) { return g_log_dir; }

static void ensure_lock(void) {
  if (!g_lock_init) {
    mutexInit(&g_lock);
    g_lock_init = 1;
  }
}

static void ring_push_locked(const char *line) {
  snprintf(g_ring[g_ring_head], RING_COLS, "%s", line);
  g_ring_head = (g_ring_head + 1) % RING_LINES;
  if (g_ring_count < RING_LINES) g_ring_count++;
}

static void atexit_handler(void) {
  if (!g_exit_logged && g_fp) {
    nd_log_write(ND_LOG_WARN, "atexit", "Process exited without explicit Exit OK");
  }
  debug_log_flush();
}

void nd_log_init(const char *root, int verbose, int use_nxlink) {
  ensure_lock();
  g_start_ns = now_ns();
  g_verbose = verbose;
  g_nxlink = use_nxlink;

  char d1[512], d2[512];
  snprintf(d1, sizeof(d1), "%s/logs", root ? root : GAME_HOME);
  mkdir(root ? root : GAME_HOME, 0777);
  mkdir(d1, 0777);

  snprintf(d2, sizeof(d2), "%s/latest.log", d1);
  FILE *f = fopen(d2, "w");
  if (f) {
    snprintf(g_log_dir, sizeof(g_log_dir), "%s", d1);
    snprintf(g_log_path, sizeof(g_log_path), "%s", d2);
  } else {
    snprintf(d2, sizeof(d2), "%s/latest.log", root ? root : GAME_HOME);
    f = fopen(d2, "w");
    if (f) {
      snprintf(g_log_dir, sizeof(g_log_dir), "%s", root ? root : GAME_HOME);
      snprintf(g_log_path, sizeof(g_log_path), "%s", d2);
    } else {
      f = fopen("sdmc:/9dragons_nx_latest.log", "w");
      snprintf(g_log_dir, sizeof(g_log_dir), "sdmc:");
      snprintf(g_log_path, sizeof(g_log_path), "sdmc:/9dragons_nx_latest.log");
    }
  }

  g_fp = f;
  g_bytes_written = 0;
  g_exit_logged = 0;
  atexit(atexit_handler);

  if (g_fp) {
    setvbuf(g_fp, NULL, _IONBF, 0);
  }
}

static const char *lvl_str(NdLogLevel lvl) {
  switch (lvl) {
    case ND_LOG_INFO:  return "INFO";
    case ND_LOG_WARN:  return "WARN";
    case ND_LOG_ERROR: return "ERROR";
    case ND_LOG_FATAL: return "FATAL";
    default:           return "INFO";
  }
}

static void emit_line(const char *formatted, int force_sync) {
  ensure_lock();
  mutexLock(&g_lock);

  ring_push_locked(formatted);

  if (g_fp) {
    if (g_bytes_written >= LOG_MAX_BYTES) {
      /* Cap latest.log at 8 MB: truncate middle on reopen marker */
      fclose(g_fp);
      g_fp = fopen(g_log_path, "w");
      g_bytes_written = 0;
      if (g_fp) {
        setvbuf(g_fp, NULL, _IONBF, 0);
        const char *hdr = "[0ms][WARN][log] latest.log rotated at 8MB limit\n";
        fputs(hdr, g_fp);
        g_bytes_written += strlen(hdr);
      }
    }
    if (g_fp) {
      size_t len = strlen(formatted);
      fputs(formatted, g_fp);
      if (len == 0 || formatted[len - 1] != '\n') fputc('\n', g_fp);
      fflush(g_fp);
      uint64_t now = now_ns();
      if (force_sync || now - g_last_sync_ns >= 500000000ULL) {
        fsync(fileno(g_fp));
        g_last_sync_ns = now;
      }
      g_bytes_written += len + 1;
    }
  }

  if (g_nxlink) {
    fputs(formatted, stdout);
    size_t len = strlen(formatted);
    if (len == 0 || formatted[len - 1] != '\n') putchar('\n');
    fflush(stdout);
  }

  mutexUnlock(&g_lock);
}

void nd_log_write(NdLogLevel lvl, const char *mod, const char *fmt, ...) {
  char msg[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);

  char line[1280];
  snprintf(line, sizeof(line), "[%llums][%s][%s] %s",
           (unsigned long long)nd_log_uptime_ms(),
           lvl_str(lvl),
           mod ? mod : "core",
           msg);
  emit_line(line, lvl >= ND_LOG_WARN);
}

void nd_log_shutdown_ok(void) {
  g_exit_logged = 1;
  nd_log_write(ND_LOG_INFO, "main", "Exit OK (uptime=%llums)",
               (unsigned long long)nd_log_uptime_ms());
  debug_log_flush();
  ensure_lock();
  mutexLock(&g_lock);
  if (g_fp) {
    fsync(fileno(g_fp));
    fclose(g_fp);
    g_fp = NULL;
  }
  mutexUnlock(&g_lock);
}

void nd_log_dump_ring(void *file_ptr) {
  FILE *out = (FILE *)file_ptr;
  if (!out) return;
  unsigned start = (g_ring_count == RING_LINES) ? g_ring_head : 0;
  for (unsigned i = 0; i < g_ring_count; i++) {
    const char *s = g_ring[(start + i) % RING_LINES];
    fputs(s, out);
    size_t len = strlen(s);
    if (len == 0 || s[len - 1] != '\n') fputc('\n', out);
  }
}

/* ---- util.h compatibility functions used by inherited sd2-nx files ---- */

static int is_noisy(const char *t) {
  if (g_verbose) return 0;
  return !strncmp(t, "dlsym", 5) || !strncmp(t, "dlopen", 6) ||
         !strncmp(t, "JNI ", 4)  || !strncmp(t, "JNI:", 4) || !strncmp(t, "[jni]", 5);
}

int debugPrintf(char *text, ...) {
  char msg[1024];
  va_list ap;
  va_start(ap, text);
  vsnprintf(msg, sizeof(msg), text, ap);
  va_end(ap);

  if (is_noisy(msg)) return 0;

  char line[1280];
  snprintf(line, sizeof(line), "[%llums][INFO][shim] %s",
           (unsigned long long)nd_log_uptime_ms(), msg);
  emit_line(line, 0);
  return 0;
}

static Mutex g_stall_lock;
static int   g_stall_init = 0;
static FILE *g_stall_fp = NULL;

int stallPrintf(char *text, ...) {
  if (!g_stall_init) { mutexInit(&g_stall_lock); g_stall_init = 1; }
  mutexLock(&g_stall_lock);
  if (!g_stall_fp) {
    char path[600];
    snprintf(path, sizeof(path), "%s/stall.log", nd_log_dir());
    g_stall_fp = fopen(path, "w");
    if (g_stall_fp) setvbuf(g_stall_fp, NULL, _IOFBF, 8192);
  }
  if (g_stall_fp) {
    va_list ap;
    va_start(ap, text);
    vfprintf(g_stall_fp, text, ap);
    va_end(ap);
  }
  mutexUnlock(&g_stall_lock);
  return 0;
}

void stallFlush(int do_sync) {
  if (!g_stall_init) return;
  mutexLock(&g_stall_lock);
  if (g_stall_fp) {
    fflush(g_stall_fp);
    if (do_sync) fsync(fileno(g_stall_fp));
  }
  mutexUnlock(&g_stall_lock);
}

void debug_log_flush(void) {
  ensure_lock();
  mutexLock(&g_lock);
  if (g_fp) {
    fflush(g_fp);
    fsync(fileno(g_fp));
  }
  mutexUnlock(&g_lock);
}

void install_bionic_tls(void *buf) {
  memset(buf, 0, BIONIC_TLS_SIZE);
  armSetTlsRw((uint8_t *)buf + BIONIC_TLS_TP_OFFSET);
}

void cpu_boost(int on) {
  /* Intentionally disabled: ApmCpuBoostMode_FastLoad forces Switch GPU to 76.8 MHz
   * and blocks sys-clk from overriding CPU/GPU/RAM clocks. */
  (void)on;
}

int ret0(void) { return 0; }
int retm1(void) { return -1; }
