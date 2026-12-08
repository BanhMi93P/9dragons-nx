#ifndef ND_DEBUG_LOG_H
#define ND_DEBUG_LOG_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  ND_LOG_INFO = 0,
  ND_LOG_WARN,
  ND_LOG_ERROR,
  ND_LOG_FATAL
} NdLogLevel;

/* Initialize logging to <root>/logs/latest.log (with fallback to <root>/ or sdmc:/).
 * Must be called first in main(). */
void nd_log_init(const char *root, int verbose, int use_nxlink);

/* Structured logger with ms timestamp, level, module tag, fflush + fsync. */
void nd_log_write(NdLogLevel lvl, const char *mod, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

#define LOGI(mod, ...) nd_log_write(ND_LOG_INFO,  mod, __VA_ARGS__)
#define LOGW(mod, ...) nd_log_write(ND_LOG_WARN,  mod, __VA_ARGS__)
#define LOGE(mod, ...) nd_log_write(ND_LOG_ERROR, mod, __VA_ARGS__)
#define LOGF(mod, ...) nd_log_write(ND_LOG_FATAL, mod, __VA_ARGS__)

/* Mark clean exit ("Exit OK" + uptime) and close log file. */
void nd_log_shutdown_ok(void);

/* Dump the 256-line RAM ring buffer into an open FILE* (used by crash handler). */
void nd_log_dump_ring(void *file_ptr);

/* Return the active log directory (<root>/logs or fallback). */
const char *nd_log_dir(void);
uint64_t nd_log_uptime_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* ND_DEBUG_LOG_H */
