/* config.h -- 9dragons_nx Nintendo Switch wrapper configuration.
 *
 * Adapted from sd2-nx / cloverpit_nx / cwkingdom_nx (MIT).
 * Target: 9Dragons Mobile (9D Origin v0.3.61, com.ninedragons.origin),
 * Unity 6000.3.27f1 + URP Mobile / IL2CPP / arm64-v8a.
 */
#ifndef __CONFIG_H__
#define __CONFIG_H__

/* Memory layout tuned for 4 GB / 8 GB Switch consoles running Unity 6 + switch-mesa */
#define MEMORY_MB           768
#define GFX_RESERVE_MB      192u
#define MMAP_ARENA_ALIGN    ((size_t)32 * 1024 * 1024)
#define MMAP_ARENA_RESERVE  ((size_t)8 * 1024 * 1024)
#define OC_WINDOW_BYTES     ((size_t)2048 * 1024 * 1024)
#define OC_POOL_BYTES       ((size_t)1024 * 1024 * 1024)
#define MMAP_VIRT_RESERVE   ((size_t)6144 * 1024 * 1024)
#define OVERCOMMIT_HEAP_MB  608u

/* Android identity reported to Unity / JNI shims */
#define CS_PACKAGE       "com.ninedragons.origin"
#define CS_VERSION_NAME  "0.3.61"
#define CS_VERSION_CODE  361
#define CS_APP_GUID      "8516bc62-cba5-471c-bbb6-f59020d01986"

#define GAME_HOME        "sdmc:/switch/9dragons_nx"
#define CONFIG_NAME      "debug.cfg"
#define LOG_NAME         "sdmc:/switch/9dragons_nx/logs/latest.log"

/* Feature toggles */
#define CP_DISABLE_IL2CPP_GC        0
#define CP_STUB_RENDERING_REFRESH   0
#define CP_BUTTON_MAP_UNITY_ORDER   1
#define CP_STICK_Y_INVERT           1
#define CP_AUDIO_PERIOD_FRAMES      256
#define CP_AUDIO_UPFRONT_BUFFERS    0
#define CP_AUDIO_FRAMES_PER_BUFFER  64
#define CP_AUDIO_CALLBACK_FRAMES    1024
#define CP_AUDIO_DEVICE_RATE        24000
#define CP_PATCH_FMOD_BUFFER_GEOMETRY 1
#define CP_ENABLE_POINTER_INPUT     0
#define CP_VIDEO                    0
#define CP_VIDEO_MAX_W              1920
#define CP_VIDEO_MAX_H              1080
#define CP_VIDEO_DECODE_THREADS     2

#define DEBUG_LOG  1
#define TRACE_IO   0
#define TRACE_MMAP 0

#define CP_FORCE_SCREEN_W   1280
#define CP_FORCE_SCREEN_H   720
#define CP_DOCKED_SCREEN_W  1920
#define CP_DOCKED_SCREEN_H  1080

extern int screen_width;
extern int screen_height;

/* Compatibility config struct consumed by vapk.c and android_fs.c */
typedef struct {
  char install_root[256];
  char package[128];
} Config;

extern Config config;

#endif /* __CONFIG_H__ */
