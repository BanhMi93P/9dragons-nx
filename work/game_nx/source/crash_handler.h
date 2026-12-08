#ifndef ND_CRASH_HANDLER_H
#define ND_CRASH_HANDLER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Register an additional loaded module (or query) for crash symbolication. */
void nd_crash_set_nro_base(uintptr_t base, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* ND_CRASH_HANDLER_H */
