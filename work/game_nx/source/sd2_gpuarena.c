/* sd2_gpuarena.c -- dedicated contiguous arena for GPU buffers.
 *
 * WHY (this is the actual cause of the fixed-frame-count freeze)
 * libdrm_nouveau backs EVERY GPU buffer with memalign(0x1000, size). Those are
 * large (up to ~22 MB for a 1080p render target), page-aligned, and churned
 * constantly as the engine creates and destroys textures and framebuffers.
 * Serving them from newlib's general heap shreds it: once fragmented, a 20 MB
 * CONTIGUOUS page-aligned run cannot be placed even with a gigabyte free in
 * aggregate. memalign then returns NULL -> nouveau_bo_new fails ->
 * GL_OUT_OF_MEMORY -> incomplete framebuffer -> the compositor is handed
 * something invalid and the console wedges.
 *
 * That explains what nothing else did: the freeze happening at a FIXED frame
 * count (~21-26), independent of threading mode, pacing, vsync and swap
 * interval. It is not a race and not a system-memory shortage -- the memory is
 * there, it is just too fragmented to place one more big buffer. Every earlier
 * theory predicted the freeze would move when those knobs changed. It did not.
 *
 * THE FIX
 * Reserve one big contiguous region ONCE, at first GPU allocation, before the
 * heap has been churned. Hand GPU buffers out of it with a page bitmap, so they
 * can never fragment newlib and newlib can never fragment them. Small or
 * non-page-aligned requests still go to newlib.
 *
 * Ported from pvz_fusion_nx, where this is what made the game render.
 *
 * DEADLOCK NOTE, inherited and important: never call debugPrintf while holding
 * gpua_lock. Logging writes to the SD card and can allocate internally, which
 * re-enters __wrap_memalign -> gpua_alloc -> mutexLock(gpua_lock). libnx mutexes
 * are not recursive, so that self-deadlocks the calling thread. Record the
 * outcome under the lock; report it after releasing.
 *
 * MIT.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <malloc.h>
#include <switch.h>
#ifndef ND_BACKEND_DEKO3D
#include <nouveau.h>
#endif

#include "nd_config.h"
#include "util.h"

/* Provided by the linker's --wrap: the genuine newlib entry points. */
extern void *__real_memalign(size_t align, size_t size);
extern void *__real_malloc(size_t size);
extern void *__real_calloc(size_t n, size_t size);
extern void *__real_realloc(void *p, size_t size);
extern void  __real_free(void *p);

#define GPUA_PAGE  0x1000u
/* Starting request. Shrinks in 64 MB steps until it fits, so a smaller console
 * or a heavier payload degrades instead of failing. With Tegra X1 GM20B hardware
 * ASTC/ETC2 enabled (hw_astc=1), compressed textures stay 3.5-8 bpp instead of
 * expanding 9x to RGBA8888, so 512 MB covers all scenes with generous margin
 * while leaving ~448 MB extra newlib headroom for heap/OC. */
/* 384 MB covers base scenes while reclaiming +128 MB contiguous newlib RAM for
 * Unity/OC & heavy zones; transient spills fall back cleanly to newlib page-aligned alloc. */
#define GPUA_BYTES_SW ((size_t)960 * 1024 * 1024)
#define GPUA_BYTES_HW ((size_t)384 * 1024 * 1024)
#define GPUA_FLOOR ((size_t)96 * 1024 * 1024)
/* Below this, newlib is fine: small allocations do not cause the large-run
 * fragmentation this arena exists to prevent. */
#define GPUA_MIN   (64u * 1024)
/* ABOVE this, it is not a GPU buffer. nouveau's largest is a full-screen render
 * target (~3.5 MB at 720p, ~8 MB at 1080p); 64 MB is generous headroom.
 *
 * Without an upper bound the FIRST caller to hit the wrap was this port's own
 * overcommit pool -- memalign(0x1000, 896 MB) -- which triggered gpua_init(),
 * reserved the whole 512 MB arena before Unity had even loaded, then did not
 * fit in it and fell back to newlib anyway. Net effect: half a gigabyte locked
 * away for nothing and the game regressed to freezing at frame 0. */
#define GPUA_MAX   ((size_t)64 * 1024 * 1024)

static uint8_t  *gpua_base;
static size_t    gpua_pages;
static uint8_t  *gpua_used;      /* 1 byte per page: in use            */
static uint32_t *gpua_runlen;    /* run length, recorded at first page */
static size_t    gpua_hint;
static Mutex     gpua_lock;
static int       gpua_state;     /* 0 = untried, 1 = ready, -1 = disabled */
/* The arena stays inert until cp_gpua_enable() is called, so it can never be
 * triggered by the port's own boot-time allocations -- only by the graphics
 * driver once the engine is actually running. Belt and braces alongside
 * GPUA_MAX: either one alone would have prevented the frame-0 regression. */
static int       gpua_enabled;
static size_t    gpua_live_pages, gpua_peak_pages;

unsigned cp_gpua_peak_mb(void);
unsigned cp_gpua_live_mb(void);

void cp_gpua_enable(void) {
#ifdef ND_BACKEND_DEKO3D
  debugPrintf("[gpua] bypassed on native deko3d backend (RAM reserved for deko3d pools)\n");
#else
  gpua_enabled = 1;
  debugPrintf("[gpua] arena enabled (routing %uKB..%uMB page-aligned allocations)\n",
              (unsigned)(GPUA_MIN >> 10), (unsigned)(GPUA_MAX >> 20));
#endif
}

static void gpua_init(void) {
  if (!gpua_enabled) return;
  if (gpua_state) return;
  size_t got_mb = 0;
  int report = 0;

  mutexLock(&gpua_lock);
  if (!gpua_state) {
    size_t want = g_nd_debug_cfg.hw_astc ? GPUA_BYTES_HW : GPUA_BYTES_SW;
    uint8_t *b = NULL;
    while (want >= GPUA_FLOOR) {
      b = (uint8_t *)__real_memalign(GPUA_PAGE, want);
      if (b) break;
      want -= (size_t)64 * 1024 * 1024;
    }
    if (b) {
      gpua_pages  = want / GPUA_PAGE;
      gpua_used   = (uint8_t *)__real_calloc(gpua_pages, 1);
      gpua_runlen = (uint32_t *)__real_calloc(gpua_pages, sizeof(uint32_t));
      if (gpua_used && gpua_runlen) {
        gpua_base = b; gpua_hint = 0; gpua_state = 1;
        got_mb = want >> 20; report = 1;
      } else {
        __real_free(gpua_used); __real_free(gpua_runlen); __real_free(b);
        gpua_used = NULL; gpua_runlen = NULL;
        gpua_state = -1; report = 2;
      }
    } else {
      gpua_state = -1; report = 3;
    }
  }
  mutexUnlock(&gpua_lock);

  if (report == 1)
    debugPrintf("[gpua] GPU arena reserved: %u MB contiguous\n", (unsigned)got_mb);
  else if (report == 2)
    debugPrintf("[gpua] GPU arena DISABLED (bitmap alloc failed)\n");
  else if (report == 3)
    debugPrintf("[gpua] GPU arena DISABLED (no contiguous region) -- expect the "
                "fragmentation freeze\n");
}

static inline size_t gpua_align_idx(size_t i, size_t base_rem, size_t step) {
  if (step <= 1u) return i;
  if (i <= base_rem) return base_rem;
  size_t rem = (i - base_rem) % step;
  return rem ? (i + (step - rem)) : i;
}

static void *gpua_alloc(size_t sz, size_t align) {
  gpua_init();
  if (gpua_state != 1) return NULL;
  if (align < GPUA_PAGE || (align & (align - 1u)) != 0) return NULL;
  size_t need = (sz + GPUA_PAGE - 1) / GPUA_PAGE;
  if (!need || need > gpua_pages) return NULL;

  size_t step = align / GPUA_PAGE;
  if (!step) step = 1u;
  uintptr_t ba = (uintptr_t)gpua_base;
  size_t mask = align - 1u;
  size_t base_rem = (size_t)((align - (ba & mask)) & mask) / GPUA_PAGE;

  void *out = NULL;
  mutexLock(&gpua_lock);
  if (need > gpua_pages - gpua_live_pages) {
    mutexUnlock(&gpua_lock);
    return NULL;
  }
  for (int pass = 0; pass < 2 && !out; pass++) {     /* hint first, then wrap */
    size_t i   = gpua_align_idx(pass ? 0 : gpua_hint, base_rem, step);
    size_t end = pass ? ((gpua_hint + need < gpua_pages) ? (gpua_hint + need) : gpua_pages) : gpua_pages;
    while (i + need <= end) {
      size_t run = 0;
      while (run < need && !gpua_used[i + run]) run++;
      if (run == need) {
        for (size_t k = 0; k < need; k++) gpua_used[i + k] = 1;
        gpua_runlen[i] = (uint32_t)need;
        gpua_hint = i + need;
        if (gpua_hint >= gpua_pages) gpua_hint = 0;
        gpua_live_pages += need;
        if (gpua_live_pages > gpua_peak_pages) gpua_peak_pages = gpua_live_pages;
        out = gpua_base + i * GPUA_PAGE;
        break;
      }
      size_t blk_pos = i + run;
      size_t skip = (blk_pos < gpua_pages && gpua_runlen[blk_pos] > 0) ? (size_t)gpua_runlen[blk_pos] : 1u;
      i = gpua_align_idx(blk_pos + skip, base_rem, step); /* skip past the allocated block, keep align */
    }
  }
  mutexUnlock(&gpua_lock);
  return out;
}

static int gpua_owns(const void *p) {
  return gpua_state == 1 && (const uint8_t *)p >= gpua_base &&
         (const uint8_t *)p < gpua_base + gpua_pages * GPUA_PAGE;
}

static void gpua_free(void *p) {
  size_t i = (size_t)(((uint8_t *)p - gpua_base) / GPUA_PAGE);
  mutexLock(&gpua_lock);
  uint32_t n = (i < gpua_pages) ? gpua_runlen[i] : 0;
  if (n) {
    for (uint32_t k = 0; k < n; k++) gpua_used[i + k] = 0;
    gpua_runlen[i] = 0;
    gpua_live_pages = (gpua_live_pages >= n) ? gpua_live_pages - n : 0;
    if (i < gpua_hint) gpua_hint = i;
  }
  mutexUnlock(&gpua_lock);
}

/* Peak usage, for the render loop to report once frames are flowing. */
unsigned cp_gpua_peak_mb(void) {
  return (unsigned)((gpua_peak_pages * GPUA_PAGE) >> 20);
}
unsigned cp_gpua_live_mb(void) {
  return (unsigned)((gpua_live_pages * GPUA_PAGE) >> 20);
}

/* ---- the wrapped entry points ------------------------------------------- */

/* Route only nouveau's buffer shape: alignment >= 0x1000 AND size >= GPUA_MIN.
 *
 * The comparison direction matters and was wrong in the first version of this
 * file (`align <= GPUA_PAGE`), which routed every ordinary large allocation
 * with 8- or 16-byte alignment into the GPU arena. That fills the arena with
 * non-GPU data and starves the buffers it exists to serve -- the exact opposite
 * of the intent, and it would have looked like the arena "not helping" rather
 * than like a bug. */
void *__wrap_memalign(size_t align, size_t size) {
  void *p = NULL;
  int tried_arena = 0;
  if (gpua_enabled && align >= GPUA_PAGE &&
      size >= GPUA_MIN && size <= GPUA_MAX) {
    tried_arena = 1;
    p = gpua_alloc(size, align);
    if (!p && gpua_state == 1) {
      static unsigned nspill;
      if (nspill < 3) {
        nspill++;
        debugPrintf("[gpua] arena spill size=%u KB align=0x%zx (live=%u/%u MB)\n",
                    (unsigned)(size >> 10), align,
                    cp_gpua_live_mb(), (unsigned)((gpua_pages * GPUA_PAGE) >> 20));
      }
    }
  }
  if (!p)
    p = __real_memalign(align ? align : 8, size);
  /* A failed page-aligned allocation IS the bug this file exists to prevent, so
   * say so loudly (bounded) rather than letting it surface as a GL error. */
  if (!p && (tried_arena || align >= GPUA_PAGE)) {
    static unsigned nf;
    if (nf < 3) {
      nf++;
      debugPrintf("[gpua] memalign FAILED size=%u KB (arena live=%u MB peak=%u MB)\n",
                  (unsigned)(size >> 10), cp_gpua_live_mb(), cp_gpua_peak_mb());
    }
  }
  return p;
}

void __wrap_free(void *p) {
  if (!p) return;
  if (gpua_owns(p)) { gpua_free(p); return; }
  __real_free(p);
}

/* realloc must respect arena ownership: __real_realloc would treat an arena
 * pointer as a newlib block and corrupt the heap. */
void *__wrap_realloc(void *p, size_t size) {
  if (p && gpua_owns(p)) {
    /* Copy must be bounded by the OLD block, not the new size: on a grow,
     * copying `size` bytes reads past the end of the arena slot. Recover the
     * old length from the run-length table, exactly as PvZ does. */
    size_t old_pages = 0;
    size_t i = (size_t)(((uint8_t *)p - gpua_base) / GPUA_PAGE);
    if (i < gpua_pages) old_pages = gpua_runlen[i];
    size_t oldsz = old_pages * GPUA_PAGE;

    void *q = __real_malloc(size);
    if (q) memcpy(q, p, size < oldsz ? size : oldsz);
    gpua_free(p);
    return q;
  }
  return __real_realloc(p, size);
}

void *__wrap_malloc(size_t size)          { return __real_malloc(size); }
void *__wrap_calloc(size_t n, size_t sz)  { return __real_calloc(n, sz); }

#ifdef ND_BACKEND_DEKO3D
void cp_nvmap_stats(unsigned *live_bo, unsigned *peak_bo, unsigned *live_mb) {
  extern uint32_t dkgles_img_used_bytes(void);
  if (live_bo) *live_bo = 0;
  if (peak_bo) *peak_bo = 0;
  if (live_mb) *live_mb = (unsigned)(dkgles_img_used_bytes() >> 20);
}
#else
/* ---- libnx nvMap / nvAddressSpace wrappers (telemetry + exact failure log) ---- */
extern Result __real_nvMapCreate(NvMap *m, void *cpu_addr, u32 size, u32 align, NvKind kind, bool is_cpu_cacheable);
extern void   __real_nvMapClose(NvMap *m);
extern Result __real_nvAddressSpaceMap(NvAddressSpace *a, u32 nvmap_handle, bool is_gpu_cacheable, NvKind kind, iova_t *iova_out);

static volatile unsigned g_nvmap_live_bo    = 0;
static volatile unsigned g_nvmap_peak_bo    = 0;
static volatile uint64_t g_nvmap_live_bytes = 0;
static volatile uint64_t g_nvmap_peak_bytes = 0;

static void nvmap_update_peak(unsigned bo, uint64_t bytes) {
  unsigned pbo = __atomic_load_n(&g_nvmap_peak_bo, __ATOMIC_RELAXED);
  while (bo > pbo && !__atomic_compare_exchange_n(&g_nvmap_peak_bo, &pbo, bo, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
  uint64_t pby = __atomic_load_n(&g_nvmap_peak_bytes, __ATOMIC_RELAXED);
  while (bytes > pby && !__atomic_compare_exchange_n(&g_nvmap_peak_bytes, &pby, bytes, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

void cp_nvmap_stats(unsigned *live_bo, unsigned *peak_bo, unsigned *live_mb) {
  if (live_bo) *live_bo = __atomic_load_n(&g_nvmap_live_bo, __ATOMIC_RELAXED);
  if (peak_bo) *peak_bo = __atomic_load_n(&g_nvmap_peak_bo, __ATOMIC_RELAXED);
  if (live_mb) *live_mb = (unsigned)(__atomic_load_n(&g_nvmap_live_bytes, __ATOMIC_RELAXED) >> 20);
}

Result __wrap_nvMapCreate(NvMap *m, void *cpu_addr, u32 size, u32 align, NvKind kind, bool is_cpu_cacheable) {
  Result rc = __real_nvMapCreate(m, cpu_addr, size, align, kind, is_cpu_cacheable);
  if (R_SUCCEEDED(rc)) {
    uint64_t add = (m && m->size) ? (uint64_t)m->size : (uint64_t)size;
    unsigned bo = __atomic_add_fetch(&g_nvmap_live_bo, 1u, __ATOMIC_RELAXED);
    uint64_t by = __atomic_add_fetch(&g_nvmap_live_bytes, add, __ATOMIC_RELAXED);
    nvmap_update_peak(bo, by);
  } else {
    static volatile unsigned nfail = 0;
    unsigned idx = __atomic_fetch_add(&nfail, 1u, __ATOMIC_RELAXED);
    if (idx < 16u) {
      unsigned bo = __atomic_load_n(&g_nvmap_live_bo, __ATOMIC_RELAXED);
      unsigned mb = (unsigned)(__atomic_load_n(&g_nvmap_live_bytes, __ATOMIC_RELAXED) >> 20);
      debugPrintf("[nv] nvMapCreate FAIL rc=0x%x addr=%p size=%u KB align=0x%x (live=%u BOs / %u MB, gpua=%u/%u MB)\n",
                  (unsigned)rc, cpu_addr, (unsigned)(size >> 10), (unsigned)align,
                  bo, mb, cp_gpua_live_mb(), (unsigned)((gpua_pages * GPUA_PAGE) >> 20));
    }
  }
  return rc;
}

void __wrap_nvMapClose(NvMap *m) {
  int was_local = (m && m->has_init && m->cpu_addr != NULL);
  u32 sz = was_local ? m->size : 0;
  __real_nvMapClose(m);
  if (was_local) {
    unsigned bo;
    do {
      bo = __atomic_load_n(&g_nvmap_live_bo, __ATOMIC_RELAXED);
      if (bo == 0) break;
    } while (!__atomic_compare_exchange_n(&g_nvmap_live_bo, &bo, bo - 1u, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED));
    if (sz) {
      uint64_t cur;
      do {
        cur = __atomic_load_n(&g_nvmap_live_bytes, __ATOMIC_RELAXED);
        uint64_t nxt = (cur >= sz) ? (cur - sz) : 0;
        if (__atomic_compare_exchange_n(&g_nvmap_live_bytes, &cur, nxt, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) break;
      } while (1);
    }
  }
}

Result __wrap_nvAddressSpaceMap(NvAddressSpace *a, u32 nvmap_handle, bool is_gpu_cacheable, NvKind kind, iova_t *iova_out) {
  Result rc = __real_nvAddressSpaceMap(a, nvmap_handle, is_gpu_cacheable, kind, iova_out);
  if (R_FAILED(rc)) {
    static volatile unsigned nfail = 0;
    unsigned idx = __atomic_fetch_add(&nfail, 1u, __ATOMIC_RELAXED);
    if (idx < 16u) {
      unsigned bo = __atomic_load_n(&g_nvmap_live_bo, __ATOMIC_RELAXED);
      unsigned mb = (unsigned)(__atomic_load_n(&g_nvmap_live_bytes, __ATOMIC_RELAXED) >> 20);
      debugPrintf("[nv] nvAddressSpaceMap FAIL rc=0x%x handle=%u kind=%d (live=%u BOs / %u MB, gpua=%u/%u MB)\n",
                  (unsigned)rc, (unsigned)nvmap_handle, (int)kind,
                  bo, mb, cp_gpua_live_mb(), (unsigned)((gpua_pages * GPUA_PAGE) >> 20));
    }
  }
  return rc;
}

extern int __real_nouveau_device_new(struct nouveau_object *parent, int32_t oclass,
                                     void *data, uint32_t size,
                                     struct nouveau_device **pdev);

/* libdrm_nouveau sets dev->chipset = chars->arch (0x120 = GM200) instead of
 * arch | impl (0x12b = Tegra X1 GM20B). switch-mesa nvc0_screen_is_format_supported
 * gates hardware ASTC/ETC2 strictly on chipset == 0x12b; setting 0x12b avoids
 * 9x uncompressed RGBA8888 expansion and ~40s CPU texture decode stalls. */
int __wrap_nouveau_device_new(struct nouveau_object *parent, int32_t oclass,
                              void *data, uint32_t size,
                              struct nouveau_device **pdev) {
  int rc = __real_nouveau_device_new(parent, oclass, data, size, pdev);
  if (rc == 0 && pdev && *pdev && g_nd_debug_cfg.hw_astc) {
    const nvioctl_gpu_characteristics *chars = nvGpuGetCharacteristics();
    uint32_t old_chip = (*pdev)->chipset;
    if (chars && old_chip == chars->arch &&
        chars->arch == 0x120u && chars->impl == 0xbu) {
      (*pdev)->chipset = chars->arch | chars->impl; /* 0x12b = Tegra X1 GM20B */
      debugPrintf("[nv] GM20B chipset 0x%x -> 0x%x (Tegra X1 hardware ASTC/ETC2 enabled)\n",
                  old_chip, (*pdev)->chipset);
    }
  }
  return rc;
}
#endif /* !ND_BACKEND_DEKO3D */
