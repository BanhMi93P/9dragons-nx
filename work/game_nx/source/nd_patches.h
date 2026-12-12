/* nd_patches.h -- Unity 6000.3.27f1 libunity.so structural patches + vsync/clock thread. */
#ifndef ND_PATCHES_H
#define ND_PATCHES_H

#include "so_util.h"

/* Locate and apply critical libunity.so patches (Choreographer, OpenSL audio,
 * FMOD buffer geometry, TimeManager::Update, WaitVSync/OnVSync) and start the
 * background ~60 Hz clock + vsync broadcaster thread.
 * Safe across minor Unity rebuilds via structural opcode fingerprinting + guard checks. */
int nd_patches_install(so_module *unity);

/* Stop the background clock/vsync thread cleanly on shutdown. */
void nd_patches_shutdown(void);

/* Captured TimeManager instance and last stepped wall-clock time (seconds). */
void  *nd_clock_tm(void);
double nd_clock_last_time(void);

/* Dynamically adjust inline Texture2D mip-strip level on heavy maps (0..2). */
int nd_unity_set_global_mipmap_limit(int limit);

/* Log cumulative Texture2D inline mip-strip statistics for a transition phase. */
void nd_unity_log_tex_strip_stats(const char *tag);

#endif /* ND_PATCHES_H */
