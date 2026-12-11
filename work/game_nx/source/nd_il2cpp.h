/* nd_il2cpp.h -- Version-agnostic IL2CPP runtime reflection & hook registry. */
#ifndef ND_IL2CPP_H
#define ND_IL2CPP_H

#include <stdint.h>
#include "so_util.h"
#include "nd_config.h"

/* Resolve core il2cpp_* C exports from a loaded libil2cpp.so module.
 * Returns number of bound functions (expected: 12). */
int nd_il2cpp_bind(so_module *il2cpp);

/* Number of bound il2cpp_* functions. */
int nd_il2cpp_bound_count(void);

/* Drive managed UnityEngine.Time getters from monotonic wall clock (1x/frame). */
void    nd_time_tick(void);
float   nd_time_now(void);
float   nd_time_delta(void);
int32_t nd_time_frames(void);

/* Idempotent: resolves UnityEngine.Time/Screen/Display getters BY NAME once
 * il2cpp_domain_get() is ready and hooks their MethodInfo::methodPointer. */
void nd_il2cpp_try_install_runtime_hooks(void);

/* Placeholder for Phase 3/4 runtime rate & GM application after il2cpp_init(). */
void nd_il2cpp_apply_rates(const NdModRates *rates);

/* Fury (%) save/load bridge with nd_local_http.c */
void nd_il2cpp_get_fury_save(int32_t *out_val, int32_t *out_mode);
void nd_il2cpp_set_loaded_fury(int32_t val, int32_t mode);

#endif /* ND_IL2CPP_H */
