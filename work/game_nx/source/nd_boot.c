/* nd_boot.c -- Unity 6000.3.27f1 lifecycle & render loop for 9Dragons NX.
 *
 * Adapted from sd2_boot.c (MIT), updated for 9D Origin's 5-arg initJni:
 *   initJni(JNIEnv *env, jobject thiz, jobject ctx, int ctxType, jstring extraArgs)
 */
#include "nd_boot.h"
#include "config.h"
#include "sd2_config.h"
#include "debug_log.h"
#include "diag.h"
#include "util.h"
#include "so_util.h"
#include "android_native_unity.h"
#include "nd_patches.h"
#include "nd_il2cpp.h"
#include "nd_local_http.h"
#include "nd_datapack.h"
#include "nd_vidcal.h"
#include "libc_shim.h"
#include "opensles.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <switch.h>

extern void *jni_lookup_unity_native(const char *name);
extern so_module unity_mod, il2cpp_mod;
extern void *fake_env, *fake_vm;
extern void *fake_unityplayer_thiz, *fake_context_obj, *fake_surface_obj;
extern volatile int jni_quit_requested;

extern void nx_sd_flush(void);
extern void nx_prefs_flush(void);
extern void port_frame_tick(void);
extern unsigned cp_gpua_peak_mb(void);
extern unsigned cp_gpua_live_mb(void);
extern void     cp_nvmap_stats(unsigned *live_bo, unsigned *peak_bo, unsigned *live_mb);

/* Unity 6000.3 signatures */
typedef void    (*fn_initJni_u63)(void *env, void *thiz, void *ctx, int32_t ctx_type, void *extra_args);
typedef void    (*fn_gfxstate)(void *env, void *thiz, int32_t idx, void *surface);
typedef void    (*fn_v)(void *env, void *thiz);
typedef uint8_t (*fn_z)(void *env, void *thiz);
typedef void    (*fn_vz)(void *env, void *thiz, int32_t v);
typedef uint8_t (*fn_inject)(void *env, void *thiz, void *event, int32_t src);

static struct {
  fn_initJni_u63 initJni;
  fn_gfxstate    recreateGfxState;
  fn_v           sendSurfaceChanged;
  fn_vz          setRunning;
  fn_z           render;
  fn_v           resume;
  fn_z           pause;
  fn_vz          focusChanged;
  fn_inject      injectEvent;
  fn_v           applicationUnload;
  fn_z           done;
} U;

static void *resolve_native(const char *name, bool required) {
  void *fn = jni_lookup_unity_native(name);
  if (!fn) {
    if (required)
      LOGE("boot", "native %-30s MISSING (FATAL)", name);
    else
      LOGW("boot", "native %-30s missing (optional)", name);
    return NULL;
  }
  uintptr_t rva = (uintptr_t)fn - (uintptr_t)unity_mod.load_virtbase;
  LOGI("boot", "native %-30s @ 0x%06x", name, (unsigned)rva);
  return fn;
}

static int resolve_all(void) {
  memset(&U, 0, sizeof(U));
  U.initJni            = (fn_initJni_u63)resolve_native("initJni", true);
  U.recreateGfxState   = (fn_gfxstate)resolve_native("nativeRecreateGfxState", true);
  U.sendSurfaceChanged = (fn_v)resolve_native("nativeSendSurfaceChangedEvent", true);
  U.setRunning         = (fn_vz)resolve_native("nativeUnityPlayerSetRunning", true);
  U.render             = (fn_z)resolve_native("nativeRender", true);
  U.resume             = (fn_v)resolve_native("nativeResume", true);
  U.done               = (fn_z)resolve_native("nativeDone", true);

  U.pause              = (fn_z)resolve_native("nativePause", false);
  U.focusChanged       = (fn_vz)resolve_native("nativeFocusChanged", false);
  U.injectEvent        = (fn_inject)resolve_native("nativeInjectEvent", false);
  U.applicationUnload  = (fn_v)resolve_native("nativeApplicationUnload", false);

  if (!U.initJni || !U.recreateGfxState || !U.sendSurfaceChanged ||
      !U.setRunning || !U.render || !U.resume || !U.done) {
    return -1;
  }
  return 0;
}

static uint64_t now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void disable_gc(void) {
  void (*gc_set_mode)(int) = (void (*)(int))so_try_find_addr_rx(&il2cpp_mod, "il2cpp_gc_set_mode");
  void (*gc_disable)(void) = (void (*)(void))so_try_find_addr_rx(&il2cpp_mod, "il2cpp_gc_disable");
#if CP_DISABLE_IL2CPP_GC
  if (gc_set_mode) gc_set_mode(1);
  if (gc_disable)  gc_disable();
  LOGI("boot", "il2cpp GC disabled");
#else
  (void)gc_set_mode; (void)gc_disable;
  LOGI("boot", "il2cpp GC left enabled (pthread_kill STW bridge active)");
#endif
}

#define TARGET_FRAME_NS (sd2_config.fps == 30 ? 33333333ull : 16666667ull)

static int g_loop_running = 0;
static int g_focused      = 1;

void cp_boot_focus(int focused) {
  if (!g_loop_running || focused == g_focused) return;
  g_focused = focused;
  LOGI("boot", "focus %s", focused ? "regained -> resume" : "lost -> pause");
  if (focused) {
    U.resume(fake_env, fake_unityplayer_thiz);
    if (U.focusChanged) U.focusChanged(fake_env, fake_unityplayer_thiz, 1);
  } else {
    if (U.focusChanged) U.focusChanged(fake_env, fake_unityplayer_thiz, 0);
    if (U.pause)        U.pause(fake_env, fake_unityplayer_thiz);
    nd_http_wait_idle(200, 1500);
    nx_prefs_flush();
  }
}

int nd_boot_and_run(void) {
  nd_vidcal_verify_seal();
  if (resolve_all() < 0) return -1;

  cp_reassert_main_tls();

  if (!fake_unityplayer_thiz || !fake_context_obj || !fake_surface_obj) {
    LOGF("boot", "fake objects NULL (thiz=%p ctx=%p surface=%p)",
         fake_unityplayer_thiz, fake_context_obj, fake_surface_obj);
    return -1;
  }

  LOGI("boot", "initJni(env, thiz, ctx, 0 [ActivityOrService], NULL)");
  U.initJni(fake_env, fake_unityplayer_thiz, fake_context_obj, 0, NULL);

  LOGI("boot", "nativeRecreateGfxState + nativeSendSurfaceChangedEvent");
  U.recreateGfxState(fake_env, fake_unityplayer_thiz, 0, fake_surface_obj);
  U.sendSurfaceChanged(fake_env, fake_unityplayer_thiz);

  disable_gc();

  LOGI("boot", "nativeUnityPlayerSetRunning(1) + nativeResume + nativeFocusChanged(1)");
  U.setRunning(fake_env, fake_unityplayer_thiz, 1);
  U.resume(fake_env, fake_unityplayer_thiz);
  if (U.focusChanged) U.focusChanged(fake_env, fake_unityplayer_thiz, 1);

  LOGI("boot", "Entering Unity 6 render loop");

  int audio_ticks = 0, audio_logged = 0;
  uint64_t frame_no = 0;
  uint64_t frames   = 0;
  uint64_t last_log = now_ns();

  appletLockExit();
  g_loop_running = 1;

  while (appletMainLoop() && !jni_quit_requested) {
    uint64_t frame_start = now_ns();

    diag_frame((int)frame_no);
    nd_time_tick();
    port_frame_tick();
    android_native_update_mode();

    int mark = (frame_no <= 30);
    if (mark) LOGI("loop", "--> nativeRender frame %llu", (unsigned long long)frame_no);
    uint64_t r0 = now_ns();
    uint8_t rendered = U.render(fake_env, fake_unityplayer_thiz);
    uint64_t rdt = now_ns() - r0;
    if (mark) LOGI("loop", "<-- nativeRender frame %llu returned (%llu ms, ok=%u)",
                   (unsigned long long)frame_no, (unsigned long long)(rdt / 1000000ull), rendered);

    nd_il2cpp_try_install_runtime_hooks();
    if (frame_no == 20)
      ra_prefetch_start();

    if (rdt > 250000000ull) {
      uint64_t ra_hits = 0, ra_fills = 0, ra_sd = 0;
      ra_get_stats(&ra_hits, &ra_fills, &ra_sd);
      uint64_t dpk_o = 0, dpk_h = 0, dpk_f = 0, dpk_b = 0;
      nd_dpk_get_stats(&dpk_o, &dpk_h, &dpk_f, &dpk_b);
      NdIoGlStats st;
      nd_diag_get_io_gl_stats(&st);
      unsigned oc_l = 0, oc_p = 0, oc_o = 0;
      nd_oc_get_stats(&oc_l, &oc_p, &oc_o);
      unsigned nv_bo = 0, nv_pbo = 0, nv_mb = 0;
      cp_nvmap_stats(&nv_bo, &nv_pbo, &nv_mb);
      LOGW("loop", "SLOW nativeRender: %llu ms (frame %llu) | stat(ram=%llu sd=%llu) open(dpk=%llu eno=%llu sd=%llu) dpk(h=%llu f=%llu %lluMB) ra(h=%llu f=%llu %lluMB) astc(%llu/%llums/%lluMB) gpua=%u/%uMB nv=%uBO/%uMB oc=%u/%uMB(+%uMB) last=%s",
           (unsigned long long)(rdt / 1000000ull), (unsigned long long)frame_no,
           (unsigned long long)st.stat_ram, (unsigned long long)st.stat_sd,
           (unsigned long long)st.open_dpk, (unsigned long long)st.open_enoent, (unsigned long long)st.open_sd,
           (unsigned long long)dpk_h, (unsigned long long)dpk_f, (unsigned long long)(dpk_b >> 20),
           (unsigned long long)ra_hits, (unsigned long long)ra_fills, (unsigned long long)(ra_sd >> 20),
           (unsigned long long)st.astc_calls, (unsigned long long)(st.astc_ns / 1000000ull), (unsigned long long)(st.astc_bytes >> 20),
           cp_gpua_live_mb(), cp_gpua_peak_mb(), nv_bo, nv_mb, oc_l, oc_p, oc_o, st.last_open);
    }

    if (!rendered) {
      LOGI("boot", "nativeRender returned false -- engine requested exit");
      break;
    }

    frames++;
    frame_no++;

    if ((frame_no % 120) == 0)
      nx_prefs_flush();
    if ((frame_no % 600) == 0)
      nx_sd_flush();

    uint64_t elapsed = now_ns() - frame_start;
    if (sd2_config.fps == 30 && elapsed < TARGET_FRAME_NS)
      svcSleepThread(TARGET_FRAME_NS - elapsed);
    else if (elapsed < 2000000ull)
      svcSleepThread(1000000ull); /* guard early non-swapping frames from 100% spin */
    else
      svcSleepThread(0);          /* yield without 1ms penalty; eglSwapBuffers paces VSync */

    uint64_t t = now_ns();
    uint64_t log_iv = (frame_no < 120) ? 2000000000ull : 5000000000ull;
    if (t - last_log >= log_iv) {
      double fps = (double)frames * 1e9 / (double)(t - last_log);
      void *tm = nd_clock_tm();
      unsigned oc_l = 0, oc_p = 0, oc_o = 0;
      nd_oc_get_stats(&oc_l, &oc_p, &oc_o);
      unsigned nv_bo = 0, nv_pbo = 0, nv_mb = 0;
      cp_nvmap_stats(&nv_bo, &nv_pbo, &nv_mb);
      if (tm) {
        LOGI("loop", "frame=%llu fps=%.1f | TimeManager active t=%.2fs | gpua=%u/%uMB nv=%uBO/%uMB oc=%u/%uMB(+%uMB)",
             (unsigned long long)frame_no, fps, nd_clock_last_time(),
             cp_gpua_live_mb(), cp_gpua_peak_mb(), nv_bo, nv_mb, oc_l, oc_p, oc_o);
      } else {
        LOGI("loop", "frame=%llu fps=%.1f | managed Time t=%.2fs dt=%.4f f=%d | gpua=%u/%uMB nv=%uBO/%uMB oc=%u/%uMB(+%uMB)",
             (unsigned long long)frame_no, fps, nd_time_now(), nd_time_delta(), nd_time_frames(),
             cp_gpua_live_mb(), cp_gpua_peak_mb(), nv_bo, nv_mb, oc_l, oc_p, oc_o);
      }
      if (frame_no >= 10 && (!audio_logged || (audio_ticks % 5) == 0)) {
        char abuf[128];
        cp_audio_stats(abuf, sizeof(abuf));
        LOGI("audio", "%s", abuf);
        audio_logged = 1;
      }
      audio_ticks++;
      frames   = 0;
      last_log = t;
    }
  }

  g_loop_running = 0;
  ra_prefetch_stop();
  LOGI("boot", "Shutting down Unity loop at frame %llu (calling U.pause)", (unsigned long long)frame_no);
  debug_log_flush();
  if (U.pause) U.pause(fake_env, fake_unityplayer_thiz);
  nd_http_wait_idle(250, 2500);
  LOGI("boot", "U.pause + HTTP save drain done; flushing SD logs");
  nx_prefs_flush();
  nx_sd_flush();
  debug_log_flush();
  appletUnlockExit();
  return 0;
}
