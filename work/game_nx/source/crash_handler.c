/* crash_handler.c -- Switch user-mode exception handler & crash log writer.
 *
 * Adapted from nx_crash_handler.c (sd2-nx, MIT) and extended per 9dragons_nx
 * logging specification:
 *   - Writes crash_YYYYMMDD_HHMMSS.log into <root>/logs/ (keeps max 5 recent)
 *   - Dumps X0-X30, SP, FP, PC, LR, FAR, ESR, PSTATE
 *   - Maps addresses to module + 0xoffset (6 .so modules + NRO)
 *   - Dumps X29 backtrace, 64 stack words, 64 bytes around PC, memory maps,
 *     and the 256-line RAM ring buffer.
 */
#include <switch.h>
#include <stdalign.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#include "so_util.h"
#include "debug_log.h"
#include "crash_handler.h"
#include "util.h"

alignas(16) u8 __nx_exception_stack[0x8000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);

static uintptr_t g_nro_base = 0;
static size_t    g_nro_size = 0;

void nd_crash_set_nro_base(uintptr_t base, size_t size) {
  g_nro_base = base;
  g_nro_size = size;
}

__attribute__((weak))
int crash_resolve_module(uintptr_t addr, char *name_out, size_t name_cap, uintptr_t *base_out) {
  (void)addr; (void)name_out; (void)name_cap; (void)base_out;
  return 0;
}

static int mem_readable(uintptr_t addr, size_t len) {
  if (!addr || addr < 0x1000) return 0;
  uintptr_t a = addr, end = addr + len;
  if (end < a) return 0;
  while (a < end) {
    MemoryInfo mi; u32 pi;
    if (R_FAILED(svcQueryMemory(&mi, &pi, a))) return 0;
    if (mi.type == MemType_Unmapped) return 0;
    if ((mi.perm & Perm_R) == 0) return 0;
    uintptr_t block_end = (uintptr_t)mi.addr + mi.size;
    if (block_end <= a) return 0;
    a = block_end;
  }
  return 1;
}

static const char *fmt_sym(uintptr_t v, char *buf, size_t cap) {
  char mod[64];
  uintptr_t base = 0;
  if (crash_resolve_module(v, mod, sizeof(mod), &base)) {
    snprintf(buf, cap, "%s + 0x%lx", mod, (unsigned long)(v - base));
    return buf;
  }
  if (g_nro_base && v >= g_nro_base && v < g_nro_base + g_nro_size) {
    snprintf(buf, cap, "9dragons_nx.nro + 0x%lx", (unsigned long)(v - g_nro_base));
    return buf;
  }
  snprintf(buf, cap, "0x%016lx", (unsigned long)v);
  return buf;
}

static void rotate_crash_logs(const char *dir) {
  char files[32][256];
  int cnt = 0;
  DIR *d = opendir(dir);
  if (!d) return;
  struct dirent *de;
  while ((de = readdir(d)) && cnt < 32) {
    if (strncmp(de->d_name, "crash_", 6) == 0 && strstr(de->d_name, ".log")) {
      snprintf(files[cnt++], 256, "%s", de->d_name);
    }
  }
  closedir(d);
  if (cnt <= 4) return;
  /* Simple bubble sort ascending so oldest names are first */
  for (int i = 0; i < cnt - 1; i++) {
    for (int j = i + 1; j < cnt; j++) {
      if (strcmp(files[i], files[j]) > 0) {
        char tmp[256];
        strcpy(tmp, files[i]);
        strcpy(files[i], files[j]);
        strcpy(files[j], tmp);
      }
    }
  }
  for (int i = 0; i < cnt - 4; i++) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", dir, files[i]);
    unlink(p);
  }
}

static FILE *open_crash_file(char *out_path, size_t cap) {
  const char *dir = nd_log_dir();
  rotate_crash_logs(dir);
  time_t t = time(NULL);
  struct tm tm_now;
  if (t > 100000 && localtime_r(&t, &tm_now)) {
    snprintf(out_path, cap, "%s/crash_%04d%02d%02d_%02d%02d%02d.log",
             dir, tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
             tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);
  } else {
    snprintf(out_path, cap, "%s/crash_%08llu.log",
             dir, (unsigned long long)nd_log_uptime_ms());
  }
  FILE *f = fopen(out_path, "w");
  if (!f) {
    snprintf(out_path, cap, "sdmc:/crash_%08llu.log", (unsigned long long)nd_log_uptime_ms());
    f = fopen(out_path, "w");
  }
  return f;
}

void __libnx_exception_handler(ThreadExceptionDump *ctx) {
  char path[512] = {0};
  FILE *f = open_crash_file(path, sizeof(path));
  char b1[96], b2[96];

  if (f) {
    setvbuf(f, NULL, _IONBF, 0);
    fprintf(f, "=== 9DRAGONS_NX CRASH REPORT ===\n");
    fprintf(f, "Uptime: %llu ms\n", (unsigned long long)nd_log_uptime_ms());
    fprintf(f, "error_desc=0x%x  esr=0x%08x  far=0x%016lx  pstate=0x%08x\n",
            ctx->error_desc, ctx->esr, (unsigned long)ctx->far.x, ctx->pstate);
    fprintf(f, "PC: %s\n", fmt_sym(ctx->pc.x, b1, sizeof(b1)));
    fprintf(f, "LR: %s\n", fmt_sym(ctx->lr.x, b2, sizeof(b2)));
    fprintf(f, "SP: 0x%016lx  FP(X29): 0x%016lx\n\n",
            (unsigned long)ctx->sp.x, (unsigned long)ctx->fp.x);

    fprintf(f, "Registers:\n");
    for (int i = 0; i < 29; i++) {
      fprintf(f, "  X%-2d = 0x%016lx%s", i, (unsigned long)ctx->cpu_gprs[i].x,
              (i % 2 == 1) ? "\n" : "   ");
    }
    fprintf(f, "\n  X29 = 0x%016lx   X30 = 0x%016lx\n\n",
            (unsigned long)ctx->fp.x, (unsigned long)ctx->lr.x);

    /* 64 bytes around PC */
    uintptr_t pc_start = (ctx->pc.x >= 32) ? (ctx->pc.x - 32) : ctx->pc.x;
    if (mem_readable(pc_start, 64)) {
      fprintf(f, "Code bytes around PC (0x%016lx):\n ", (unsigned long)pc_start);
      const uint8_t *p = (const uint8_t *)pc_start;
      for (int i = 0; i < 64; i++) {
        fprintf(f, " %02x", p[i]);
        if ((i & 15) == 15) fprintf(f, "\n ");
      }
      fprintf(f, "\n");
    }

    /* Frame-pointer stack trace */
    fprintf(f, "Stack Trace (X29):\n");
    uintptr_t fp = (uintptr_t)ctx->fp.x;
    if (!fp || !mem_readable(fp, 16)) {
      fprintf(f, "  (khong unwind duoc - invalid FP)\n");
    } else {
      for (int d = 0; d < 20 && fp; d++) {
        if (!mem_readable(fp, 16)) break;
        uintptr_t next = ((uintptr_t *)fp)[0];
        uintptr_t ret  = ((uintptr_t *)fp)[1];
        if (!ret) break;
        fprintf(f, "  #%02d %s\n", d, fmt_sym(ret, b1, sizeof(b1)));
        if (next <= fp) break;
        fp = next;
      }
    }

    /* 64 words of stack */
    uintptr_t sp = (uintptr_t)ctx->sp.x;
    if (mem_readable(sp, 64 * 8)) {
      fprintf(f, "\nStack (64 words @ 0x%016lx):\n", (unsigned long)sp);
      const u64 *q = (const u64 *)sp;
      for (int i = 0; i < 64; i += 2) {
        fprintf(f, "  +%03x: %016lx (%s) | %016lx (%s)\n",
                i * 8,
                (unsigned long)q[i], fmt_sym(q[i], b1, sizeof(b1)),
                (unsigned long)q[i + 1], fmt_sym(q[i + 1], b2, sizeof(b2)));
      }
    }

    /* Loaded .so memory map */
    char maps[2048];
    if (so_dump_maps(maps, sizeof(maps)) > 0) {
      fprintf(f, "\nLoaded .so Maps:\n%s\n", maps);
    }

    fprintf(f, "\nLast Ring Buffer Log Lines:\n");
    nd_log_dump_ring(f);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
    fsdevCommitDevice("sdmc");
  }

  LOGF("crash", "Exception 0x%x PC=%s LR=%s FAR=0x%lx -> %s",
       ctx->error_desc, fmt_sym(ctx->pc.x, b1, sizeof(b1)),
       fmt_sym(ctx->lr.x, b2, sizeof(b2)), (unsigned long)ctx->far.x, path);
  debug_log_flush();

  svcBreak(BreakReason_Panic, 0, 0);
  for (;;) svcSleepThread(1000000000ULL);
}
