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

#endif /* ND_PATCHES_H */
