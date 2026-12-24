/* main.c -- 9Dragons Mobile (9D Origin 0.3.61) Nintendo Switch loader entry point.
 *
 * Adapted from sd2-nx & cwkingdom_nx (MIT).
 * Phase 2: Heap/VA reservation, Unity 6000.3.27f1 EGL/GLES3 bring-up via
 * switch-mesa, FMOD OpenSL->SDL2 audio, structural libunity patches, plus
 * optional Milestone 1 console self-test mode (selftest_only=1 in debug.cfg).
 */
#include <dirent.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>
#include <SDL2/SDL.h>

#include "config.h"
#include "util.h"
#include "error.h"
#include "so_util.h"
#include "imports.h"
#include "libc_shim.h"
#include "jni_fake.h"
#include "android_native_unity.h"
#include "opensles.h"
#include "diag.h"
#include "vapk.h"
#include "android_fs.h"
#include "debug_log.h"
#include "crash_handler.h"
#include "nd_config.h"
#include "nd_il2cpp.h"
#include "nd_input.h"
#include "nd_patches.h"
#include "nd_pgo.h"
#include "nd_boot.h"
#include "nd_datapack.h"
#include "nd_vidcal.h"

extern void crx_resolve_imports(so_module *mod);
extern void unity_environment_init(const char *data_root);
extern void nx_sd_flush(void);
extern void cp_gpua_enable(void);
extern int  oc_arena_init(void *window, size_t window_bytes, void *pool, size_t pool_bytes);
extern void *fake_vm;

#define DATA_ROOT cp_game_root()
#define SO_REGION_BYTES (120u * 1024 * 1024)

/* Override libnx weak 8 MB GPU TransferMemory default (verified u32 in libnx 4.9.0). */
u32 __nx_nv_transfermem_size = 0x2000000u; /* 32 MB */

/* Globals consumed by inherited shims */
int screen_width  = CP_FORCE_SCREEN_W;
int screen_height = CP_FORCE_SCREEN_H;

void  *g_mmap_arena_base = NULL;
size_t g_mmap_arena_size = 0;
int    g_overcommit      = 0;
u64    g_alias_base      = 0;
u64    g_alias_size      = 0;

static volatile uint32_t g_frame_count = 0;
uint32_t port_frame_count(void) { return g_frame_count; }
void     port_frame_tick(void)  { g_frame_count++; nd_input_tick(); }

static void  *heap_so_base  = NULL;
static size_t heap_so_limit = 0;

so_module main_mod, libcpp_mod, burst_mod, game_mod, unity_mod, il2cpp_mod;

/* Strong override of crash_handler.c's weak stub */
int crash_resolve_module(uintptr_t addr, char *name_out, size_t name_cap, uintptr_t *base_out) {
  const struct {
    const char *name;
    so_module  *mod;
  } mods[] = {
    { "libmain.so",            &main_mod },
    { "libc++_shared.so",      &libcpp_mod },
    { "lib_burst_generated.so",&burst_mod },
    { "libgame.so",            &game_mod },
    { "libunity.so",           &unity_mod },
    { "libil2cpp.so",          &il2cpp_mod },
  };
  for (unsigned i = 0; i < (unsigned)(sizeof(mods) / sizeof(mods[0])); i++) {
    uintptr_t b = (uintptr_t)mods[i].mod->load_virtbase;
    if (b && addr >= b && addr < b + mods[i].mod->load_size) {
      snprintf(name_out, name_cap, "%s", mods[i].name);
      *base_out = b;
      return 1;
    }
  }
  return 0;
}

static int overcommit_setup(void *addr, size_t size, size_t so_zone,
                            void **out_addr, size_t *out_fake) {
  (void)addr; (void)size; (void)so_zone; (void)out_addr; (void)out_fake;
  svcGetInfo(&g_alias_base, InfoType_AliasRegionAddress, CUR_PROCESS_HANDLE, 0);
  svcGetInfo(&g_alias_size, InfoType_AliasRegionSize,    CUR_PROCESS_HANDLE, 0);
  return 0; /* heap-backed */
}

void __libnx_initheap(void) {
  void  *addr = NULL;
  size_t size = 0;
  size_t mem_available = 0, mem_used = 0;

  if (envHasHeapOverride()) {
    addr = envGetHeapOverrideAddr();
    size = envGetHeapOverrideSize();
  } else {
    svcGetInfo(&mem_available, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&mem_used,      InfoType_UsedMemorySize,  CUR_PROCESS_HANDLE, 0);
    const size_t gfx_reserve = (size_t)GFX_RESERVE_MB * 1024 * 1024;
    if (mem_available > mem_used + gfx_reserve)
      size = (mem_available - mem_used - gfx_reserve) & ~0x1FFFFFul;
    if (size == 0)
      size = (size_t)MEMORY_MB * 1024 * 1024;
    Result rc = svcSetHeapSize(&addr, size);
    if (R_FAILED(rc))
      diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
  }

  const size_t MB = 1024 * 1024;
  size_t so_zone = SO_REGION_BYTES;
  if (so_zone > size / 2)
    so_zone = size / 2;

  extern char *fake_heap_start;
  extern char *fake_heap_end;

  void *oc_addr = NULL;
  size_t oc_fake = 0;
  if (overcommit_setup(addr, size, so_zone, &oc_addr, &oc_fake)) {
    fake_heap_start = (char *)oc_addr;
    fake_heap_end   = (char *)oc_addr + oc_fake;
    heap_so_base    = (void *)ALIGN_MEM((uintptr_t)oc_addr + oc_fake, 0x1000);
    heap_so_limit   = so_zone;
    return;
  }

  const size_t big_align    = MMAP_ARENA_ALIGN;
  const size_t newlib_floor = 384 * MB;
  size_t arena_sz = MMAP_ARENA_RESERVE;
  size_t fake_heap_size;

  if (size > so_zone + big_align + newlib_floor + 256 * MB) {
    size_t avail = size - so_zone - big_align - newlib_floor;
    if (arena_sz > avail) arena_sz = avail & ~(big_align - 1);
    size_t usable    = size - so_zone - big_align;
    size_t arena_cap = ((usable * 30) / 100) & ~(big_align - 1);
    if (arena_sz > arena_cap) arena_sz = arena_cap;
    {
      /* Overcommit is inactive (g_overcommit == 0), and either svcSetHeapSize
       * already reserved gfx_reserve externally or envHasHeapOverride already
       * handed us the fixed app heap; do NOT leave a 192 MB dead hole at tail. */
      size_t body = size - so_zone - arena_sz - big_align;
      fake_heap_size = body;
    }
  } else {
    fake_heap_size = (size > so_zone) ? size - so_zone : size / 2;
    arena_sz = 0;
  }

  fake_heap_start = (char *)addr;
  fake_heap_end   = (char *)addr + fake_heap_size;

  heap_so_base  = (void *)ALIGN_MEM((uintptr_t)addr + fake_heap_size, 0x1000);
  heap_so_limit = so_zone;

  if (arena_sz) {
    g_mmap_arena_base = (void *)ALIGN_MEM((uintptr_t)heap_so_base + so_zone, big_align);
    g_mmap_arena_size = arena_sz;
  }
}

static const char *applet_type_str(AppletType t) {
  switch (t) {
    case AppletType_Application:
    case AppletType_SystemApplication: return "TitleOverride/Application";
    case AppletType_LibraryApplet:     return "LibraryApplet (APPLET MODE - low RAM!)";
    default:                           return "Other";
  }
}

static int file_exists(const char *rel) {
  char p[512];
  snprintf(p, sizeof(p), "%s/%s", DATA_ROOT, rel);
  struct stat st;
  return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static int load_so_staged(so_module *mod, const char *name, int *out_missing) {
  char path[512];
  snprintf(path, sizeof(path), "%s/%s", DATA_ROOT, name);
  if (out_missing) *out_missing = -1;

  int rc = so_load(mod, path, heap_so_base, heap_so_limit);
  if (rc < 0) {
    LOGE("loader", "so_load(%s) failed rc=%d (limit=%u MB)",
         name, rc, (unsigned)(heap_so_limit >> 20));
    return -1;
  }

  size_t used = ALIGN_MEM(mod->load_size, 0x1000);
  heap_so_base  = (char *)heap_so_base + used;
  heap_so_limit = (heap_so_limit > used) ? (heap_so_limit - used) : 0;

  crx_resolve_imports(mod);
  int missing = so_last_missing_count();
  if (out_missing) *out_missing = missing;

#ifdef ND_BACKEND_DEKO3D
  /* Force Unity 6000.3 SkinnedMeshRenderer onto CPU/Burst skinning on deko3d
   * while keeping GLES 3.2 enabled for URP Constant Buffers (UnityPerDraw/Material).
   * Target: UseGPUSkinning() @ libunity.so + 0xd0e714 -> mov w0, #0; ret. */
  if (strcmp(name, "libunity.so") == 0 && mod->load_base && mod->load_size > 0xd0e71cu) {
    uint32_t *fn = (uint32_t *)((uintptr_t)mod->load_base + 0xd0e714u);
    if (fn[0] == 0xa9bf4ffeu && fn[1] == 0x9408840cu) {
      fn[0] = 0x52800000u; /* mov w0, #0 */
      fn[1] = 0xd65f03c0u; /* ret */
      LOGI("gfx", "Patched libunity.so UseGPUSkinning @ +0xd0e714 -> CPU skinning");
    } else {
      LOGW("gfx", "libunity.so +0xd0e714 signature mismatch: %08x %08x", fn[0], fn[1]);
    }
  }
#endif

  so_finalize(mod);
  so_flush_caches(mod);

  LOGI("loader", "Loaded %-24s virt=%p size=%.2f MB unresolved=%d",
       name, mod->load_virtbase, (double)mod->load_size / (1024.0 * 1024.0), missing);
  return 0;
}

static void patch_boot_config_single_thread(const char *root) {
  char bc[600];
  snprintf(bc, sizeof(bc), "%s/assets/bin/Data/boot.config", root);
  FILE *f = fopen(bc, "r");
  if (!f) {
    LOGW("gfx", "boot.config not found at %s", bc);
    return;
  }
  char buf[2048];
  size_t n = fread(buf, 1, sizeof(buf) - 64, f);
  fclose(f);
  buf[n] = '\0';

  int dirty = 0;
  char *hit = strstr(buf, "gfx-threading-mode=4");
  if (hit) {
    hit[strlen("gfx-threading-mode=")] = '0';
    dirty = 1;
    LOGI("gfx", "boot.config: gfx-threading-mode 4 -> 0 (single-threaded rendering)");
  } else {
    LOGI("gfx", "boot.config: gfx-threading-mode already non-4");
  }

  /* Clean up legacy disable-gpu-skinning=1 line if present from older test build */
  {
    char *dgs = strstr(buf, "disable-gpu-skinning=1");
    if (dgs) {
      char *eol = strchr(dgs, '\n');
      size_t rm = eol ? (size_t)(eol - dgs + 1) : strlen(dgs);
      memmove(dgs, dgs + rm, strlen(dgs + rm) + 1);
      n = strlen(buf);
      dirty = 1;
    }
  }

  if (dirty) {
    f = fopen(bc, "w");
    if (f) {
      fwrite(buf, 1, n, f);
      fclose(f);
    } else {
      LOGW("gfx", "Could not rewrite %s", bc);
    }
  }
}

static void sweep_case_probes(const char *root) {
  DIR *dd = opendir(root);
  int swept = 0;
  if (!dd) return;
  struct dirent *de;
  while ((de = readdir(dd))) {
    if (strncasecmp(de->d_name, "CASESENSITIVETEST", 17) == 0 ||
        strcmp(de->d_name, ".casetest") == 0) {
      char p[320];
      snprintf(p, sizeof(p), "%s/%s", root, de->d_name);
      if (unlink(p) == 0) swept++;
    }
  }
  closedir(dd);
  if (swept) LOGI("boot", "Swept %d case-sensitivity probe file(s)", swept);
}

/* ---- Built-in safe Switch overclock (CPU 1224 MHz / GPU 460.8 MHz) ---- */
#define ND_OC_TARGET_CPU_HZ 1224000000u
#define ND_OC_TARGET_GPU_HZ  460800000u

static int           g_oc_inited = 0;
static ClkrstSession g_oc_cpu_sess;
static ClkrstSession g_oc_gpu_sess;
static int           g_oc_cpu_ok = 0;
static int           g_oc_gpu_ok = 0;
static u32           g_oc_cpu_orig = 0;
static u32           g_oc_gpu_orig = 0;
static int           g_oc_cpu_boosted = 0;
static int           g_oc_gpu_boosted = 0;

static void nd_oc_apply(void) {
  if (!g_oc_inited) return;
  if (g_oc_cpu_ok) {
    u32 cur = 0;
    if (R_SUCCEEDED(clkrstGetClockRate(&g_oc_cpu_sess, &cur)) && cur < ND_OC_TARGET_CPU_HZ) {
      if (R_SUCCEEDED(clkrstSetClockRate(&g_oc_cpu_sess, ND_OC_TARGET_CPU_HZ))) {
        g_oc_cpu_boosted = 1;
        LOGI("oc", "CPU boosted %u -> %u MHz", cur / 1000000u, ND_OC_TARGET_CPU_HZ / 1000000u);
      } else {
        LOGW("oc", "CPU clkrstSetClockRate(%u) failed (cur=%u MHz)", ND_OC_TARGET_CPU_HZ / 1000000u, cur / 1000000u);
      }
    } else {
      LOGI("oc", "CPU kept at %u MHz", cur / 1000000u);
    }
  }
  if (g_oc_gpu_ok) {
    u32 cur = 0;
    if (R_SUCCEEDED(clkrstGetClockRate(&g_oc_gpu_sess, &cur)) && cur < ND_OC_TARGET_GPU_HZ) {
      if (R_SUCCEEDED(clkrstSetClockRate(&g_oc_gpu_sess, ND_OC_TARGET_GPU_HZ))) {
        g_oc_gpu_boosted = 1;
        LOGI("oc", "GPU boosted %u -> %u MHz", cur / 1000000u, ND_OC_TARGET_GPU_HZ / 1000000u);
      } else {
        LOGW("oc", "GPU clkrstSetClockRate(%u) failed (cur=%u MHz)", ND_OC_TARGET_GPU_HZ / 1000000u, cur / 1000000u);
      }
    } else {
      LOGI("oc", "GPU kept at %u MHz", cur / 1000000u);
    }
  }
}

static void nd_oc_restore(void) {
  if (!g_oc_inited) return;
  if (g_oc_cpu_ok && g_oc_cpu_boosted && g_oc_cpu_orig > 0) {
    clkrstSetClockRate(&g_oc_cpu_sess, g_oc_cpu_orig);
    g_oc_cpu_boosted = 0;
  }
  if (g_oc_gpu_ok && g_oc_gpu_boosted && g_oc_gpu_orig > 0) {
    clkrstSetClockRate(&g_oc_gpu_sess, g_oc_gpu_orig);
    g_oc_gpu_boosted = 0;
  }
}

static void nd_oc_init_and_apply(void) {
  if (g_oc_inited || !hosversionAtLeast(8, 0, 0)) return;
  Result rc = clkrstInitialize();
  if (R_FAILED(rc)) {
    LOGW("oc", "clkrstInitialize failed rc=0x%x (skipping OC)", (unsigned)rc);
    return;
  }
  g_oc_inited = 1;
  if (R_SUCCEEDED(clkrstOpenSession(&g_oc_cpu_sess, PcvModuleId_CpuBus, 3))) {
    g_oc_cpu_ok = 1;
    clkrstGetClockRate(&g_oc_cpu_sess, &g_oc_cpu_orig);
  }
  if (R_SUCCEEDED(clkrstOpenSession(&g_oc_gpu_sess, PcvModuleId_GPU, 3))) {
    g_oc_gpu_ok = 1;
    clkrstGetClockRate(&g_oc_gpu_sess, &g_oc_gpu_orig);
  }
  LOGI("oc", "clkrst ready: orig CPU=%u MHz (ok=%d), GPU=%u MHz (ok=%d)",
       g_oc_cpu_orig / 1000000u, g_oc_cpu_ok, g_oc_gpu_orig / 1000000u, g_oc_gpu_ok);
  nd_oc_apply();
}

static void nd_oc_shutdown(void) {
  if (!g_oc_inited) return;
  nd_oc_restore();
  if (g_oc_cpu_ok) { clkrstCloseSession(&g_oc_cpu_sess); g_oc_cpu_ok = 0; }
  if (g_oc_gpu_ok) { clkrstCloseSession(&g_oc_gpu_sess); g_oc_gpu_ok = 0; }
  clkrstExit();
  g_oc_inited = 0;
}

static AppletHookCookie g_applet_cookie;
static void nx_applet_hook(AppletHookType hook, void *param) {
  (void)param;
  if (hook == AppletHookType_OnFocusState && appletGetFocusState() != AppletFocusState_InFocus) {
    nd_pgo_dump_now();
    nd_oc_restore();
  } else if (hook == AppletHookType_OnFocusState && appletGetFocusState() == AppletFocusState_InFocus) {
    nd_oc_apply();
  } else if (hook == AppletHookType_OnExitRequest) {
    nd_pgo_dump_now();
    nd_oc_restore();
  }
  if (hook == AppletHookType_OnFocusState || hook == AppletHookType_OnExitRequest)
    nx_sd_flush();
  if (hook == AppletHookType_OnFocusState)
    cp_boot_focus(appletGetFocusState() == AppletFocusState_InFocus);
}

/* Expose libil2cpp mapping + executable .text bounds for the Boehm GC bridge. */
static void set_il2cpp_gc_bounds(so_module *mod) {
  if (!mod || !mod->load_virtbase) return;
  g_il2cpp_base = (uintptr_t)mod->load_virtbase;
  g_il2cpp_size = mod->load_size;
  g_il2cpp_text_off = 0;
  g_il2cpp_text_size = 0;
  for (int i = 0; i < mod->phnum; i++) {
    Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type == PT_LOAD && (p->p_flags & PF_X)) {
      g_il2cpp_text_off  = (uintptr_t)p->p_vaddr;
      g_il2cpp_text_size = (size_t)p->p_filesz;
      break;
    }
  }
}

static int run_selftest_mode(const char *root, AppletType atype,
                             int svc_ok, int all_files_ok,
                             const char **req_files, unsigned req_n,
                             int nxlink_up) {
  consoleInit(NULL);
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);

  extern char *fake_heap_start;
  extern char *fake_heap_end;

  printf("=== 9Dragons NX v0.1 (9D Origin %s) - Milestone 1 Self-Test ===\n", CS_VERSION_NAME);
  printf("Root   : %s\n", root);
  printf("Mode   : %dx%d | %s\n", screen_width, screen_height, applet_type_str(atype));
  printf("Memory : newlib=%.0f MB | so_zone=%.0f MB | mmap_arena=%.0f MB\n\n",
         (double)((uintptr_t)fake_heap_end - (uintptr_t)fake_heap_start) / (1024.0 * 1024.0),
         (double)heap_so_limit / (1024.0 * 1024.0),
         (double)g_mmap_arena_size / (1024.0 * 1024.0));

  printf("SVCs (Map/Unmap/Perm/OwnProc): %s\n", svc_ok ? "PASS" : "FAIL");
  for (unsigned i = 0; i < req_n; i++) {
    if (!file_exists(req_files[i]))
      printf("  [MISSING] %s\n", req_files[i]);
  }
  printf("SD payload check             : %s\n\n", all_files_ok ? "PASS" : "FAIL");

  struct {
    const char *name;
    so_module  *mod;
    int         loaded;
  } pipeline[] = {
    { "libmain.so",             &main_mod,   0 },
    { "libc++_shared.so",       &libcpp_mod, 0 },
    { "lib_burst_generated.so", &burst_mod,  0 },
    { "libgame.so",             &game_mod,   0 },
    { "libunity.so",            &unity_mod,  0 },
    { "libil2cpp.so",           &il2cpp_mod, 0 },
  };

  int mods_ok = 0, total_unres = 0, vapk_ok = 0, il2cpp_bound = 0;
  if (svc_ok && all_files_ok) {
    for (unsigned i = 0; i < 6; i++) {
      int m = 0;
      if (load_so_staged(pipeline[i].mod, pipeline[i].name, &m) == 0) {
        so_free_temp(pipeline[i].mod);
        pipeline[i].loaded = 1;
        mods_ok++;
        if (m > 0) total_unres += m;
        printf("  [OK] %-24s @ %p (%.2f MB, unres=%d)\n",
               pipeline[i].name, pipeline[i].mod->load_virtbase,
               (double)pipeline[i].mod->load_size / (1024.0 * 1024.0), m);
      } else {
        printf("  [FAIL] %-24s\n", pipeline[i].name);
      }
      consoleUpdate(NULL);
    }
    if (il2cpp_mod.load_virtbase) {
      set_il2cpp_gc_bounds(&il2cpp_mod);
      il2cpp_bound  = nd_il2cpp_bind(&il2cpp_mod);
    }
    printf("Indexing vapk...\n");
    consoleUpdate(NULL);
    uint64_t t0 = nd_log_uptime_ms();
    vapk_ok = vapk_ready();
    uint64_t dt = nd_log_uptime_ms() - t0;
    printf("vapk ready: %s (%.2f MB, %llu ms)\n",
           vapk_ok ? "PASS" : "FAIL",
           (double)vapk_size() / (1024.0 * 1024.0), (unsigned long long)dt);
  }

  printf("\n--- Summary ---\n");
  printf("Modules loaded    : %d/6 (unresolved=%d)\n", mods_ok, total_unres);
  printf("IL2CPP API bind   : %d/12 exports\n", il2cpp_bound);
  printf("Log file          : %s\n", cp_log_path());
  printf("\nPress + or B to exit cleanly.\n");
  consoleUpdate(NULL);

  if (!g_nd_debug_cfg.skip_boot_test) {
    while (appletMainLoop()) {
      padUpdate(&pad);
      if (padGetButtonsDown(&pad) & (HidNpadButton_Plus | HidNpadButton_B))
        break;
      consoleUpdate(NULL);
    }
  }

  for (int i = 5; i >= 0; i--) {
    if (pipeline[i].loaded) so_unload(pipeline[i].mod);
  }
  nd_log_shutdown_ok();
  consoleExit(NULL);
  if (nxlink_up) socketExit();
  return 0;
}

static void *oc_find_stack_window(size_t want, size_t *out_size) {
  *out_size = 0;
  u64 sbase = 0, ssize = 0;
  svcGetInfo(&sbase, InfoType_StackRegionAddress, CUR_PROCESS_HANDLE, 0);
  svcGetInfo(&ssize, InfoType_StackRegionSize,    CUR_PROCESS_HANDLE, 0);
  if (!sbase || !ssize) return NULL;
  u64 end = sbase + ssize, a = sbase;
  u64 aligned = (sbase + (MMAP_ARENA_ALIGN - 1)) & ~(MMAP_ARENA_ALIGN - 1);
  u64 aligned_end = end & ~(MMAP_ARENA_ALIGN - 1);
  const u64 stack_headroom = (u64)256 * 1024 * 1024;
  if (aligned_end <= aligned) return NULL;
  if (aligned_end - aligned > stack_headroom + ((u64)512 << 20))
    aligned_end -= stack_headroom;
  if (aligned_end - aligned > want) aligned_end = aligned + want;

  int holes = 0, mapped = 0;
  u64 unmapped_mb = 0;
  virtmemLock();
  while (a < end) {
    MemoryInfo mi;
    u32 pi = 0;
    if (R_FAILED(svcQueryMemory(&mi, &pi, a))) break;
    u64 ms = mi.addr, me = mi.addr + mi.size;
    if (me <= a) break;
    if (mi.type == MemType_Unmapped) {
      u64 hs = ms < aligned ? aligned : ms;
      u64 he = me > aligned_end ? aligned_end : me;
      if (he > hs) {
        VirtmemReservation *rv = virtmemAddReservation((void *)hs, (size_t)(he - hs));
        if (!rv) {
          LOGW("oc", "virtmemAddReservation failed @ %p (%u MB)", (void *)hs, (unsigned)((he - hs) >> 20));
        }
        unmapped_mb += (he - hs) >> 20;
        if (holes < 8) {
          LOGI("oc", "stack hole %d: %p .. %p (%u MB, reserved=%d)",
               holes++, (void *)hs, (void *)he, (unsigned)((he - hs) >> 20), rv != NULL);
        }
      }
    } else {
      mapped++;
    }
    a = me;
  }
  virtmemUnlock();
  LOGI("oc", "stack scan: base=%p size=%u MB, %d holes (%llu MB usable), %d mapped spans",
       (void *)sbase, (unsigned)(ssize >> 20), holes, (unsigned long long)unmapped_mb, mapped);
  if (!unmapped_mb) return NULL;
  *out_size = (size_t)(aligned_end - aligned);
  return (void *)aligned;
}

int main(int argc, char *argv[]) {
  const char *root = cp_resolve_game_root(argc, argv);
  nd_debug_cfg_load(root);

  int nxlink_up = 0;
  if (g_nd_debug_cfg.nxlink && R_SUCCEEDED(socketInitializeDefault())) {
    nxlinkStdio();
    nxlink_up = 1;
  }

  nd_log_init(root, g_nd_debug_cfg.verbose, nxlink_up);
  int chdir_rc = chdir(root);

  {
    MemoryInfo mi;
    u32 pi = 0;
    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (uintptr_t)&main)))
      nd_crash_set_nro_base((uintptr_t)mi.addr, (size_t)mi.size);
  }

  u32 hos_ver = hosversionGet();
  AppletType atype = appletGetAppletType();
  AppletOperationMode omode = appletGetOperationMode();
  if (omode == AppletOperationMode_Console) {
    screen_width  = CP_DOCKED_SCREEN_W;
    screen_height = CP_DOCKED_SCREEN_H;
  } else {
    screen_width  = CP_FORCE_SCREEN_W;
    screen_height = CP_FORCE_SCREEN_H;
  }

  u64 mem_avail = 0, mem_used = 0;
  svcGetInfo(&mem_avail, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
  svcGetInfo(&mem_used,  InfoType_UsedMemorySize,  CUR_PROCESS_HANDLE, 0);
  extern char *fake_heap_start, *fake_heap_end;

  LOGI("boot", "=== 9dragons_nx v1.0.9 (9D Origin %s, Unity 6000.3.27f1, built %s %s) ===",
       CS_VERSION_NAME, __DATE__, __TIME__);
  nd_oc_init_and_apply();
  cp_root_report(argc, argv);
  LOGI("boot", "chdir(%s)=%d, HOS=%u.%u.%u, Mode=%s (%dx%d), Applet=%s",
       root, chdir_rc, HOSVER_MAJOR(hos_ver), HOSVER_MINOR(hos_ver), HOSVER_MICRO(hos_ver),
       omode == AppletOperationMode_Console ? "Docked" : "Handheld",
       screen_width, screen_height, applet_type_str(atype));
  LOGI("mem", "RAM total=%.1f MB used=%.1f MB | newlib=%.1f MB | so_zone=%.1f MB | mmap_arena=%.1f MB",
       (double)mem_avail / (1024.0 * 1024.0), (double)mem_used / (1024.0 * 1024.0),
       (double)((uintptr_t)fake_heap_end - (uintptr_t)fake_heap_start) / (1024.0 * 1024.0),
       (double)heap_so_limit / (1024.0 * 1024.0), (double)g_mmap_arena_size / (1024.0 * 1024.0));

  android_fs_init();
  nd_mod_rates_load(root);
  nd_dpk_init(root);

  int has_proc_cm = envIsSyscallHinted(0x77) && envIsSyscallHinted(0x78) &&
                    envIsSyscallHinted(0x73) && (envGetOwnProcessHandle() != INVALID_HANDLE);
  int has_cm = 0;
  if (!has_proc_cm) {
    if (envIsSyscallHinted(0x4B) && envIsSyscallHinted(0x4C)) {
      has_cm = 1;
    } else if (envGetOwnProcessHandle() == INVALID_HANDLE) {
      /* Ryujinx direct-NRO fallback: live-probe 4 KB svcCreateCodeMemory (0x4B) */
      void *probe = memalign(0x1000, 0x1000);
      if (probe) {
        Handle ph = INVALID_HANDLE;
        if (R_SUCCEEDED(svcCreateCodeMemory(&ph, probe, 0x1000))) {
          svcCloseHandle(ph);
          has_cm = 1;
        }
        free(probe);
      }
    }
  }
  int svc_ok = has_proc_cm || has_cm;
  if (has_proc_cm)
    LOGI("boot", "code mapping: svcMapProcessCodeMemory (real process handle)");
  else if (has_cm)
    LOGI("boot", "code mapping: CodeMemory 0x4B/0x4C (Ryujinx/fallback)");

  const char *req_files[] = {
    "libmain.so", "libc++_shared.so", "lib_burst_generated.so",
    "libgame.so", "libunity.so", "libil2cpp.so",
    "assets/bin/Data/Managed/Metadata/global-metadata.dat",
    "assets/bin/Data/boot.config",
  };
  unsigned req_n = (unsigned)(sizeof(req_files) / sizeof(req_files[0]));
  int all_files_ok = 1;
  for (unsigned i = 0; i < req_n; i++) {
    if (!file_exists(req_files[i])) {
      LOGE("files", "Missing required file: %s/%s", root, req_files[i]);
      all_files_ok = 0;
    }
  }

  if (g_nd_debug_cfg.selftest_only) {
    return run_selftest_mode(root, atype, svc_ok, all_files_ok, req_files, req_n, nxlink_up);
  }

  if (!svc_ok)
    fatal_error("Required SVCs (0x77/0x78/0x73/OwnProc) unavailable.");
  if (!all_files_ok)
    fatal_error("Missing required .so or assets files under %s.", root);

  nd_vidcal_stage();

  /* Arm Stack-Region Overcommit Arena (256 MB aligned virtual reservations + lazy svcMapMemory pool) */
  {
    void *pool = NULL;
    size_t winsz = 0;
    void *win = oc_find_stack_window(OC_WINDOW_BYTES, &winsz);
    if (win && winsz) {
      size_t pool_sz = OC_POOL_BYTES;
      while (pool_sz >= (size_t)512 * 1024 * 1024) {
        pool = memalign(0x1000, pool_sz);
        if (pool) break;
        pool_sz -= (size_t)64 * 1024 * 1024;
      }
      if (pool && oc_arena_init(win, winsz, pool, pool_sz)) {
        LOGI("oc", "ARMED: full-stack window %u MB @ %p, pool %u MB @ %p",
             (unsigned)(winsz >> 20), win, (unsigned)(pool_sz >> 20), pool);
      } else {
        if (pool) free(pool);
        LOGW("oc", "DISABLED: pool=%p init failed -> heap-backed fallback only", pool);
      }
    } else {
      LOGW("oc", "DISABLED: no usable stack hole -> heap-backed fallback only");
    }
  }

  patch_boot_config_single_thread(root);
  sweep_case_probes(root);

  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_AUDIO) < 0)
    LOGW("sdl", "SDL_Init failed: %s", SDL_GetError());

  /* Load & finalize all 6 modules BEFORE running any init_array */
  if (load_so_staged(&main_mod,   "libmain.so",             NULL) < 0) fatal_error("Load libmain.so failed");
  if (load_so_staged(&libcpp_mod, "libc++_shared.so",       NULL) < 0) fatal_error("Load libc++_shared.so failed");
  if (load_so_staged(&burst_mod,  "lib_burst_generated.so", NULL) < 0) fatal_error("Load lib_burst_generated.so failed");
  if (load_so_staged(&game_mod,   "libgame.so",             NULL) < 0) fatal_error("Load libgame.so failed");
  if (load_so_staged(&unity_mod,  "libunity.so",            NULL) < 0) fatal_error("Load libunity.so failed");
  if (load_so_staged(&il2cpp_mod, "libil2cpp.so",           NULL) < 0) fatal_error("Load libil2cpp.so failed");

  set_il2cpp_gc_bounds(&il2cpp_mod);

  /* Patch libunity.so BEFORE init arrays run */
  nd_patches_install(&unity_mod);

  /* Main-thread bionic TLS before executing C++ constructors */
  static uint8_t main_tls[BIONIC_TLS_SIZE] __attribute__((aligned(16)));
  install_bionic_tls(main_tls);
  cp_set_main_tls(main_tls);
  LOGI("boot", "main bionic TLS @ %p", (void *)main_tls);

  /* Run .init_array (skip libgame.so: GameActivity-only) */
  so_execute_init_array(&main_mod);
  so_execute_init_array(&libcpp_mod);
  so_execute_init_array(&burst_mod);
  so_execute_init_array(&unity_mod);
  so_execute_init_array(&il2cpp_mod);

  /* Release raw ELF staging buffers only AFTER init_array has completed */
  so_free_temp(&main_mod);
  so_free_temp(&libcpp_mod);
  so_free_temp(&burst_mod);
  so_free_temp(&game_mod);
  so_free_temp(&unity_mod);
  so_free_temp(&il2cpp_mod);
  LOGI("boot", "All init arrays executed; ELF staging buffers freed");

  nd_il2cpp_bind(&il2cpp_mod);
  vapk_ready();
  LOGI("vapk", "vapk pre-warmed (%.2f MB)", (double)vapk_size() / (1024.0 * 1024.0));

  jni_init();
  unity_environment_init(DATA_ROOT);
  android_native_update_mode();
  nd_input_init();
  int psm_inited = R_SUCCEEDED(psmInitialize());
  if (psm_inited) LOGI("boot", "psmInitialize OK");
  else            LOGW("boot", "psmInitialize failed");
  appletHook(&g_applet_cookie, nx_applet_hook, NULL);
  install_bionic_tls(main_tls);

  {
    typedef int (*fn_jnionload)(void *, void *);
    fn_jnionload Unity_JNI_OnLoad = (fn_jnionload)so_try_find_addr_rx(&unity_mod, "JNI_OnLoad");
    if (!Unity_JNI_OnLoad) fatal_error("libunity.so JNI_OnLoad not found");
    int jver = Unity_JNI_OnLoad(fake_vm, NULL);
    LOGI("boot", "libunity JNI_OnLoad -> 0x%x", jver);

    fn_jnionload Il2cpp_JNI_OnLoad = (fn_jnionload)so_try_find_addr_rx(&il2cpp_mod, "JNI_OnLoad");
    if (Il2cpp_JNI_OnLoad) {
      int iver = Il2cpp_JNI_OnLoad(fake_vm, NULL);
      LOGI("boot", "libil2cpp JNI_OnLoad -> 0x%x", iver);
    } else {
      LOGW("boot", "libil2cpp JNI_OnLoad not exported");
    }
  }

  /* Pre-initialize nvdrv before gpua so its TransferMemory lives in newlib.
   * Try 32 MB -> 16 MB -> 8 MB if HOS rejects the larger transfer memory pool. */
  int nv_inited = 0;
  {
    const u32 try_tmem[] = { 0x2000000u, 0x1000000u, 0x800000u };
    for (unsigned i = 0; i < (unsigned)(sizeof(try_tmem) / sizeof(try_tmem[0])); i++) {
      __nx_nv_transfermem_size = try_tmem[i];
      Result nv_rc = nvInitialize();
      if (R_SUCCEEDED(nv_rc)) {
        nv_inited = 1;
        LOGI("nv", "nvInitialize OK (transfermem=%u MB)", (unsigned)(__nx_nv_transfermem_size >> 20));
        break;
      }
      LOGW("nv", "nvInitialize(%u MB) failed rc=0x%x -- trying smaller",
           (unsigned)(try_tmem[i] >> 20), (unsigned)nv_rc);
    }
  }

  /* Arm GPU arena only now right before Unity allocates GL/nouveau surfaces */
#ifdef ND_BACKEND_DEKO3D
  LOGI("gfx", "backend: deko3d (native Maxwell dkgles3)");
#else
  cp_gpua_enable();
#endif

  diag_thread_register(NULL, 1);
  diag_set_name(NULL, "nd-main");
  diag_watchdog_start();
  nd_pgo_start();

  int rc = nd_boot_and_run();
  LOGI("boot", "nd_boot_and_run returned %d", rc);

  nd_pgo_stop();
  nd_patches_shutdown();
#ifdef ND_BACKEND_DEKO3D
  { extern void dkgles_shutdown(void); dkgles_shutdown(); }
#endif
  if (psm_inited) psmExit();
  if (nv_inited) nvExit();
  appletUnhook(&g_applet_cookie);
  nd_oc_shutdown();
  nx_sd_flush();
  opensles_shutdown();
  SDL_Quit();
  nd_log_shutdown_ok();
  if (nxlink_up) socketExit();

  extern void NX_NORETURN __libnx_exit(int rc);
  __libnx_exit(0);
  return 0;
}
