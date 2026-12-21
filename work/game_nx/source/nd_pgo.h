#ifndef ND_PGO_H
#define ND_PGO_H

/* Switch runtime collector for GCC PGO (-fprofile-generate + -fprofile-info-section=gcov_info).
 * No-ops unless compiled with -DND_PGO_GENERATE=1. */
void nd_pgo_start(void);
void nd_pgo_dump_now(void);
void nd_pgo_stop(void);

#endif
