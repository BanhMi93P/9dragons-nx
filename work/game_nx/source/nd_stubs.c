/* nd_stubs.c -- Stub implementations required by inherited sd2-nx / cwkingdom_nx modules
 * when linking without libpng or switch-ffmpeg in Milestone 1. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#include "nx_pointer.h"
#include "sd2_root.h"
#include "sd2_video.h"
#include "debug_log.h"
#include "nd_config.h"
#include "util.h"
#include "sd2_touch.h"
#include "text2bitmap.h"
#include "movie_player.h"
#include "editbox.h"
#include "sd2_jni.h"

/* ---- cwkingdom_nx vapk.c helper ---- */
/* Reads directly into a buffer; on libnx newlib read() already bounces cleanly. */
ssize_t nx_ipc_read(int fd, void *buf, size_t n) {
  return read(fd, buf, n);
}

/* ---- Legacy paths / boot state ---- */
const char *data_dir(void) {
  return cp_game_root();
}

void android_mark_main_finished(void) {
  LOGI("boot", "android_main signaled finished");
}

void fs_log_skipped(const char *what, const char *path) {
  if (g_nd_debug_cfg.verbose)
    LOGW("fs", "Skipped %s on virtual/blocked path: %s", what ? what : "op", path ? path : "(null)");
}

static void *g_main_tls = NULL;
void cp_set_main_tls(void *buf) { g_main_tls = buf; }
void cp_reassert_main_tls(void) { if (g_main_tls) install_bionic_tls(g_main_tls); }

void cp_game_ad_unavailable(void) {
}

void *firebase_stub_lookup(const char *name) {
  (void)name;
  return NULL;
}

/* ---- sd2-nx stubs matching text2bitmap.h / movie_player.h / editbox.h ---- */
void text2bitmap_init(void) {}
FakeBitmap *text2bitmap_render(const char *text, int pixel_size) {
  (void)text; (void)pixel_size;
  return NULL;
}
int text2bitmap_measure_width(const char *text, int pixel_size) {
  (void)text; (void)pixel_size;
  return 0;
}
int text2bitmap_measure_height(const char *text, int pixel_size) {
  (void)text; (void)pixel_size;
  return 0;
}
void text2bitmap_free(FakeBitmap *bmp) { (void)bmp; }

void movie_player_init(void) {}
void movie_set_db(const char *db_path) { (void)db_path; }
int  movie_play(const char *name, int looping) { (void)name; (void)looping; return 0; }
void movie_stop(void) {}
void movie_pause(void) {}
void movie_resume(void) {}
int  movie_is_playing(void) { return 0; }

void editbox_show(const char *initial, int maxlen) { (void)initial; (void)maxlen; }
int  editbox_is_open(void) { return 0; }
const char *editbox_text(void) { return ""; }
void editbox_close(void) {}

/* ---- nx_pointer stubs (CP_ENABLE_POINTER_INPUT=0) ---- */
void nxp_init(const NxpConfig *cfg) { (void)cfg; }
void nxp_update(void) {}
int  nxp_poll(NxpEvent *out, int max) { (void)out; (void)max; return 0; }
void nxp_draw(void) {}
int   nxp_cursor_visible(void) { return 0; }
void  nxp_cursor_pos(float *x, float *y) { if (x) *x = 0.0f; if (y) *y = 0.0f; }
float nxp_stick_speed(void) { return 14.0f; }
float nxp_mouse_sens(void) { return 1.0f; }
float nxp_gyro_sens(void) { return 1.0f; }
int   nxp_gyro_enabled(void) { return 0; }
int   nxp_mouse_connected(void) { return 0; }
void  nxp_save_settings(void) {}

/* ---- sd2_video stubs (CP_VIDEO=0) ---- */
void cp_video_init(const char *game_root) { (void)game_root; }
void cp_video_play(double length_seconds) { (void)length_seconds; }
void cp_video_stop(void) {}
void cp_video_draw(void) {}
int  cp_video_mix_audio(short *dst, int frames, int channels) {
  (void)dst; (void)frames; (void)channels;
  return 0;
}
int  cp_video_is_playing(void) { return 0; }

/* ---- sd2_touch stubs ---- */
void nx_input_hook_update_multi(const NxTouchIn *in, int n) { (void)in; (void)n; }
void nx_input_hook_update(int active, float ux, float uy) { (void)active; (void)ux; (void)uy; }
int  cp_touch_poll(cp_touch *out, int max) { (void)out; (void)max; return 0; }
int  cp_touch_any_down(void) { return 0; }

/* ---- sd2_jni stubs ---- */
int      sd2_owns_class(const char *cls) { (void)cls; return 0; }
void    *sd2_dispatch_object(void *recv, const void *id, va_list va) {
  (void)recv; (void)id; (void)va; return NULL;
}
uint64_t sd2_dispatch_int(void *recv, const void *id, va_list va) {
  (void)recv; (void)id; (void)va; return 0;
}
void     sd2_dispatch_void(void *recv, const void *id, va_list va) {
  (void)recv; (void)id; (void)va;
}
void     cp_jni_rumble_tick(void) {}
