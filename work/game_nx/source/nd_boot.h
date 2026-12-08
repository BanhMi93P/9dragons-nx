/* nd_boot.h -- Unity 6000.3.27f1 lifecycle and render loop. */
#ifndef ND_BOOT_H
#define ND_BOOT_H

/* Resolve UnityPlayer natives via RegisterNatives, boot Unity 6000.3.27f1,
 * and pump nativeRender / timing / heartbeats until exit. */
int nd_boot_and_run(void);

/* Focus/pause bridge invoked from main.c applet hook. */
void cp_boot_focus(int focused);

#endif /* ND_BOOT_H */
