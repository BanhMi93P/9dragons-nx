/* nd_patches.c -- Unity 6000.3.27f1 libunity.so locator, patches, and ~60Hz vsync/clock thread.
 *
 * Adapted from sd2_locate.c / sd2_patches.c (MIT).
 * Targets discovered & verified on 9D Origin 0.3.61 (Unity 6000.3.27f1):
 *   - TimeManager::Update(double)               @ 0x6663d8 (fields 0x160/0x168/0x1a8, body +0x24)
 *   - ChoreographerBase::Get()                  @ 0x811d54
 *   - WaitVSync / OnVSync / vsync counter       @ 0x811b78 / 0x811bd8 / 0x16687e0
 *   - AndroidAudio::GetAndroidAudioOutputType   @ 0x822618
 *   - FMOD OpenSL buffer-geometry run           @ 0x1211920 ([x19, #0x410])
 */
#include "nd_patches.h"
#include "nd_region_patch.h"
#include "config.h"
#include "debug_log.h"
#include "util.h"

#include <elf.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <switch.h>

typedef struct {
  uint32_t pattern;
  uint32_t mask;
} NdFpWord;

typedef struct {
  const char     *name;
  const NdFpWord *fp;
  int             n;
  uint32_t        fallback_rva;
  uint32_t        guard;
} NdTarget;

/* Verified 0.3.61 RVAs & guards */
#define ND_RVA_TM_UPDATE      0x006663d8u
#define ND_GUARD_TM_UPDATE    0xf940b008u
#define ND_TM_FIELD_FRAME     0x160u
#define ND_TM_FIELD_RENDER    0x168u
#define ND_TM_FIELD_PAUSE     0x1a8u
#define ND_TM_BODY_DELTA      0x24u

#define ND_RVA_CHOREO_GET     0x00811d54u
#define ND_GUARD_CHOREO_GET   0xd10303ffu

#define ND_RVA_AUDIO_OUTTYPE  0x00822618u
#define ND_GUARD_AUDIO_OUT    0xd10203ffu

#define ND_RVA_WAIT_VSYNC     0x00811b78u
#define ND_RVA_ON_VSYNC_OFF   0x60u
#define ND_GUARD_ON_VSYNC     0xf81e0ffeu
#define ND_RVA_VSYNC_COUNTER  0x016687e0u

#define ND_RVA_FMOD_BUFGEOM   0x01211920u
#define ND_GUARD_FMOD_BLS     0x54000089u /* b.ls +0x10 */
#define ND_PATCH_FMOD_B       0x14000004u /* b    +0x10 */

/* Verified 0.3.61 Unity 6000.3.27f1 QualitySettings / Texture2D deserialization RVAs */
#define ND_RVA_GET_MGR_CTX          0x0058cfc8u
#define ND_RVA_TEX_SET_GMIP         0x0062aa5cu
#define ND_RVA_TEX2D_TRANSFER_READ  0x0060c098u
#define ND_GUARD_TEX2D_TR_0         0xd10443ffu /* sub sp, sp, #0x110 */
#define ND_GUARD_TEX2D_TR_1         0xa90d7bfdu /* stp x29, x30, [sp, #208] */
#define ND_GUARD_TEX2D_TR_2         0xa90e5ff8u /* stp x24, x23, [sp, #224] */
#define ND_GUARD_TEX2D_TR_3         0xa90f57f6u /* stp x22, x21, [sp, #240] */
#define ND_RVA_TEX2D_ALLOC_DATA     0x0060a5acu
#define ND_GUARD_TEX2D_ALLOC_0      0xd101c3ffu /* sub sp, sp, #0x70 */
#define ND_GUARD_TEX2D_ALLOC_1      0xf90013feu /* str x30, [sp, #32] */

/* DestroyWorld Transform-lookup NULL-guard (libunity.so + 0x67bcf0..0x67bd00) */
#define ND_RVA_DW_QUERY_TRANSFORM   0x0067bcf0u
#define ND_RVA_DW_QUERY_RET         0x0067bd00u
#define ND_RVA_GO_QUERY_COMP        0x0058a930u
#define ND_GUARD_DW_0               0xaa1503e0u /* mov  x0, x21 */
#define ND_GUARD_DW_1               0xaa1403e1u /* mov  x1, x20 */
#define ND_GUARD_DW_2               0x97fc3b0eu /* bl   #0x58a930 */
#define ND_GUARD_DW_3               0xf9403408u /* ldr  x8, [x0, #0x68] */
#define ND_GUARD_DW_4               0xb5000148u /* cbnz x8, #0x67bd28 */

typedef void     (*fn_tex2d_transfer_read)(void *tex, void *reader);
typedef void     (*fn_tex2d_alloc_data)(void *tex, uint8_t alloc_pixels);
typedef uint8_t *(*fn_texbuf_get_ptr)(void *buf, uintptr_t arg0);
typedef void    *(*fn_go_query_comp)(void *go, void *rtti);

static fn_tex2d_transfer_read g_orig_tex2d_transfer_read  = NULL;
static fn_tex2d_alloc_data    g_fn_tex2d_alloc_data       = NULL;
static fn_go_query_comp       g_fn_go_query_comp          = NULL;
static volatile int           g_tex_load_mip_drop         = 0;
static volatile uint64_t      g_tex_strip_count           = 0;
static volatile uint64_t      g_tex_strip_saved_bytes     = 0;
static volatile uint64_t      g_null_transform_guard_hits = 0;
uintptr_t                     g_nd_destroy_world_ret __attribute__((used)) = 0;

void *nd_query_transform_father_safe(void *go, void *rtti) __attribute__((used));
void *nd_query_transform_father_safe(void *go, void *rtti) {
  void *tr = g_fn_go_query_comp ? g_fn_go_query_comp(go, rtti) : NULL;
  if (!tr) {
    __atomic_fetch_add(&g_null_transform_guard_hits, 1ULL, __ATOMIC_RELAXED);
    return (void *)(uintptr_t)1; /* non-zero -> cbnz x8, 0x67bd28 skips orphan GO */
  }
  return *(void **)((uint8_t *)tr + 0x68);
}

extern void nd_destroy_world_tramp(void);
__asm__(
  ".section .text.nd_destroy_world_tramp, \"ax\", @progbits\n"
  ".align 2\n"
  ".global nd_destroy_world_tramp\n"
  ".type nd_destroy_world_tramp, %function\n"
  "nd_destroy_world_tramp:\n"
  "  mov  x0, x21\n"
  "  mov  x1, x20\n"
  "  bl   nd_query_transform_father_safe\n"
  "  mov  x8, x0\n"
  "  adrp x17, g_nd_destroy_world_ret\n"
  "  ldr  x17, [x17, :lo12:g_nd_destroy_world_ret]\n"
  "  br   x17\n"
  ".size nd_destroy_world_tramp, .-nd_destroy_world_tramp\n"
  ".previous\n"
);

static uintptr_t g_unity_mod_base  = 0;
static uintptr_t g_unity_text_base = 0;
static size_t    g_unity_text_size = 0;
static int       g_cur_mip_limit   = -1;
static int       g_mip_warned      = 0;

/* Fingerprints */
static const NdFpWord FP_TM_UPDATE[] = {
  { 0xf940b008u, 0xffffffffu },
  { 0xb9416809u, 0xffffffffu },
  { 0x3946a00au, 0xffffffffu },
  { 0x91000508u, 0xffffffffu },
  { 0x11000529u, 0xffffffffu },
  { 0xf900b008u, 0xffffffffu },
  { 0xb9016809u, 0xffffffffu },
  { 0x3400000au, 0xff00001fu },
  { 0xd65f03c0u, 0xffffffffu },
};

static const NdFpWord FP_CHOREO_GET[] = {
  { 0xd10003ffu, 0xffc003ffu },
  { 0xa90a57feu, 0xffffffffu },
  { 0xa90b4ff4u, 0xffffffffu },
  { 0xd53bd054u, 0xffffffffu },
  { 0xf9401688u, 0xffffffffu },
  { 0xf9004fe8u, 0xffffffffu },
  { 0x94000000u, 0xfc000000u },
  { 0x7100041fu, 0xffffffffu },
};

static const NdFpWord FP_AUDIO_OUTTYPE[] = {
  { 0xd10003ffu, 0xffc003ffu },
  { 0xa90467feu, 0xffffffffu },
  { 0xa9055ff8u, 0xffffffffu },
  { 0xa90657f6u, 0xffffffffu },
  { 0xa9074ff4u, 0xffffffffu },
  { 0x2a0003f3u, 0xffffffffu },
};

/* Offset-agnostic FMOD buffer geometry fingerprint (masks str [x19, #imm]) */
static const NdFpWord FP_FMOD_BUFGEOM[] = {
  { 0x51000400u, 0xfffffc00u }, /* sub wA, wB, #1 */
  { 0x1b007c00u, 0xffe0fc00u }, /* mul wA, wA, wC */
  { 0x6b00001fu, 0xffe0fc1fu }, /* cmp wD, wA */
  { 0x54000009u, 0xff00001fu }, /* b.ls +N */
  { 0x53017c00u, 0xfffffc00u }, /* lsr wD, wD, #1 */
  { 0xb9000260u, 0xffc003e0u }, /* str wD, [x19, #imm] */
  { 0x6b00001fu, 0xffe0fc1fu }, /* cmp wD, wA */
  { 0x54000009u, 0xff00001fu }, /* b.ls +0x10 */
};

/* Structural WaitVSync loop fingerprint (starting at pthread_mutex_lock adrp) */
static const NdFpWord FP_WAIT_VSYNC[] = {
  { 0x90000014u, 0x9f00001fu }, /* adrp x20, ... */
  { 0x91000294u, 0xff8003ffu }, /* add  x20, x20, #imm */
  { 0xaa0003f3u, 0xffffffffu }, /* mov  x19, x0 */
  { 0xaa1403e0u, 0xffffffffu }, /* mov  x0, x20 */
  { 0x94000000u, 0xfc000000u }, /* bl   pthread_mutex_lock */
  { 0x90000016u, 0x9f00001fu }, /* adrp x22, counter_page */
  { 0xf94002d5u, 0xffc003ffu }, /* ldr  x21, [x22, #imm] */
  { 0xeb1302bfu, 0xffffffffu }, /* cmp  x21, x19 */
  { 0x5400000au, 0xff00001fu }, /* b.ge ... */
  { 0x9100a280u, 0xffffffffu }, /* add  x0, x20, #0x28 */
};

static int find_text(so_module *mod, uintptr_t *out_base, size_t *out_size) {
  for (int i = 0; i < mod->phnum; i++) {
    Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type == PT_LOAD && (p->p_flags & PF_X)) {
      *out_base = (uintptr_t)mod->load_virtbase + p->p_vaddr;
      *out_size = p->p_filesz;
      return 0;
    }
  }
  return -1;
}

static inline int fp_match(const uint32_t *w, const NdFpWord *fp, int n) {
  for (int j = 0; j < n; j++) {
    if ((w[j] & fp[j].mask) != fp[j].pattern) return 0;
  }
  return 1;
}

static uintptr_t scan_unique_or_fallback(const uint32_t *w, size_t nwords,
                                         uintptr_t text_base, uintptr_t mod_base,
                                         const NdTarget *tg) {
  int hits = 0;
  uintptr_t first = 0;
  uint32_t p0 = tg->fp[0].pattern;
  uint32_t m0 = tg->fp[0].mask;

  for (size_t i = 0; i + (size_t)tg->n < nwords; i++) {
    if ((w[i] & m0) == p0 && fp_match(&w[i], tg->fp, tg->n)) {
      if (hits++ == 0) first = text_base + i * 4;
      if (hits > 1) break;
    }
  }
  if (hits == 1) {
    uint32_t word = *(volatile uint32_t *)first;
    if (!tg->guard || word == tg->guard) {
      LOGI("patch", "%-30s fp @ 0x%06x", tg->name, (unsigned)(first - mod_base));
      return first;
    }
  }
  if (tg->fallback_rva) {
    uintptr_t cand = mod_base + tg->fallback_rva;
    if (cand >= text_base && cand + 4 <= text_base + nwords * 4 &&
        (!tg->guard || *(volatile uint32_t *)cand == tg->guard)) {
      LOGI("patch", "%-30s rva @ 0x%06x (fp hits=%d)", tg->name, tg->fallback_rva, hits);
      return cand;
    }
  }
  LOGW("patch", "%-30s UNRESOLVED (hits=%d)", tg->name, hits);
  return 0;
}

static uint64_t decode_adrp_ldr(uintptr_t adrp_va, uint32_t adrp_insn, uint32_t ldr_insn) {
  int64_t immlo = (adrp_insn >> 29) & 0x3;
  int64_t immhi = (adrp_insn >> 5) & 0x7ffff;
  int64_t imm21 = (immhi << 2) | immlo;
  if (imm21 & (1LL << 20)) imm21 -= (1LL << 21);
  uint64_t page = ((uint64_t)adrp_va & ~0xfffULL) + (uint64_t)(imm21 << 12);
  uint64_t imm12 = ((uint64_t)(ldr_insn >> 10) & 0xfffULL) << 3;
  return page + imm12;
}

/* ---- Background TimeManager + VSync Thread ---- */
typedef void (*fn_tm_body)(void *tm, double newTime);
typedef void (*fn_on_vsync)(int64_t now_ns);

static fn_tm_body   g_tm_body = NULL;
static fn_on_vsync  g_on_vsync = NULL;
static volatile uint64_t *g_vsync_counter = NULL;

static Mutex   g_clock_lock;
static void   *g_tm = NULL;
static uint64_t g_clk_base_ns = 0;
static double   g_last_engine_time = 0.0;
static volatile uint64_t g_last_main_tick_ns = 0;
static volatile int g_clock_thread_run = 0;
static Thread g_clock_thread;
static uint8_t g_clock_tls[BIONIC_TLS_SIZE] __attribute__((aligned(16)));

#define CLOCK_STALL_NS   100000000ull
#define VSYNC_PERIOD_NS   16666667ull

static uint64_t nx_now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void cp_clock_step(void *tm) {
  uint64_t now = nx_now_ns();
  if (!g_clk_base_ns) g_clk_base_ns = now;
  double t = (double)(now - g_clk_base_ns) / 1e9;
  g_last_engine_time = t;
  g_tm_body(tm, t);
}

static void nd_tm_update_hook(void *tm, double newTime) {
  (void)newTime;
  uint64_t *frame_count  = (uint64_t *)((uintptr_t)tm + ND_TM_FIELD_FRAME);
  uint32_t *render_count = (uint32_t *)((uintptr_t)tm + ND_TM_FIELD_RENDER);
  uint8_t  *paused       = (uint8_t  *)((uintptr_t)tm + ND_TM_FIELD_PAUSE);

  (*frame_count)++;
  (*render_count)++;
  if (*paused) return;

  mutexLock(&g_clock_lock);
  g_tm = tm;
  g_last_main_tick_ns = nx_now_ns();
  cp_clock_step(tm);
  mutexUnlock(&g_clock_lock);
}

static void nd_clock_thread_fn(void *arg) {
  (void)arg;
  install_bionic_tls(g_clock_tls);

  uint64_t last_vsync = nx_now_ns();
  while (g_clock_thread_run) {
    svcSleepThread(VSYNC_PERIOD_NS);
    uint64_t now = nx_now_ns();

    while ((int64_t)(now - last_vsync) >= (int64_t)VSYNC_PERIOD_NS) {
      if (g_on_vsync) {
        g_on_vsync((int64_t)now);
      } else if (g_vsync_counter) {
        __atomic_add_fetch(g_vsync_counter, 1, __ATOMIC_RELAXED);
      }
      last_vsync += VSYNC_PERIOD_NS;
    }

    if (g_tm && g_tm_body && (now - g_last_main_tick_ns >= CLOCK_STALL_NS)) {
      if (mutexTryLock(&g_clock_lock)) {
        if (g_tm) cp_clock_step(g_tm);
        mutexUnlock(&g_clock_lock);
      }
    }
  }
}

void *nd_clock_tm(void) { return g_tm; }
double nd_clock_last_time(void) { return g_last_engine_time; }

static int region_match_rule(uint32_t insn, uint32_t *out_to) {
  if ((insn & 0xffffffe0u) == 0x12be0000u) { *out_to = (insn & 0x1fu) | 0x12bf8000u; return 1; }
  if ((insn & 0xfffffc00u) == 0x92648c00u) { *out_to = (insn & 0x3ffu) | 0x92669400u; return 1; }
  if ((insn & 0xfffffc00u) == 0x92646c00u) { *out_to = (insn & 0x3ffu) | 0x92667400u; return 1; }
  if ((insn & 0xffffffe0u) == 0x52a20000u) { *out_to = (insn & 0x1fu) | 0x52a08000u; return 1; }
  if ((insn & 0xffffffe0u) == 0xd2a20000u) { *out_to = (insn & 0x1fu) | 0xd2a08000u; return 1; }
  if ((insn & 0xfffffc00u) == 0xd35cdc00u) { *out_to = (insn & 0x3ffu) | 0xd35ad400u; return 1; }
  if ((insn & 0xfffffc00u) == 0xd35c9c00u) { *out_to = (insn & 0x3ffu) | 0xd35a9400u; return 1; }
  if ((insn & 0xfffffc00u) == 0xd35cfc00u) { *out_to = (insn & 0x3ffu) | 0xd35afc00u; return 1; }
  if ((insn & 0xfffffc00u) == 0xd368fc00u) { *out_to = (insn & 0x3ffu) | 0xd366fc00u; return 1; }
  if ((insn & 0xffffffe0u) == 0xb25c6fe0u) { *out_to = (insn & 0x1fu) | 0xb25e77e0u; return 1; }
  if ((insn & 0xffffffe0u) == 0xf2a20000u) { *out_to = (insn & 0x1fu) | 0xf2a08000u; return 1; }
  if ((insn & 0xffe0fc00u) == 0xcb007000u) { *out_to = (insn & ~0xfc00u) | 0x6800u; return 1; }
  if ((insn & 0xffe0fc00u) == 0x8b007000u) { *out_to = (insn & ~0xfc00u) | 0x6800u; return 1; }
  return 0;
}

/* All-or-nothing 256MB -> 32MB MemoryManager region-granularity patch. */
static int nd_install_region_patch(so_module *unity, uintptr_t text_base, size_t text_size) {
  uintptr_t mod_base = (uintptr_t)unity->load_virtbase;
  const uint32_t *w  = (const uint32_t *)text_base;
  size_t nwords      = text_size / 4;

  /* Tier 1: verified 0.3.61 21-site table */
  int table_ok = 1;
  for (size_t i = 0; i < ND_REGION_WORDS_N; i++) {
    uintptr_t va = mod_base + ND_REGION_WORDS[i].off;
    if (va < text_base || va + 4 > text_base + text_size ||
        *(volatile uint32_t *)va != ND_REGION_WORDS[i].from) {
      table_ok = 0;
      break;
    }
  }
  if (table_ok) {
    for (size_t i = 0; i < ND_REGION_WORDS_N; i++) {
      uint32_t to = ND_REGION_WORDS[i].to;
      if (so_patch_code((void *)(mod_base + ND_REGION_WORDS[i].off), &to, 4) < 0) {
        LOGE("region", "FAILED writing site %u @ +0x%x", (unsigned)i, ND_REGION_WORDS[i].off);
        return 0;
      }
    }
    LOGI("region", "%u/%u sites patched (table): 256MB -> %dMB",
         (unsigned)ND_REGION_WORDS_N, (unsigned)ND_REGION_WORDS_N, ND_REGION_GRANULARITY_MB);
    return 1;
  }

  /* Tier 2: future-APK dynamic rule scan around VirtualAllocator anchor */
  int anchor_hits = 0;
  size_t anchor_idx = 0;
  for (size_t i = 0; i + 1 < nwords; i++) {
    if ((w[i] & 0xffffffe0u) == 0xb25c6fe0u && (w[i + 1] & 0xffffffe0u) == 0xf2a20000u) {
      if (anchor_hits++ == 0) anchor_idx = i;
    }
  }
  if (anchor_hits == 1) {
    size_t lo = (anchor_idx > 0x2000u) ? (anchor_idx - 0x2000u) : 0;
    size_t hi = (anchor_idx + 0x1000u < nwords) ? (anchor_idx + 0x1000u) : nwords;
    NdPatchWord dyn[32];
    size_t dyn_n = 0;
    for (size_t i = lo; i < hi && dyn_n < 32; i++) {
      uint32_t to = 0;
      if (region_match_rule(w[i], &to)) {
        dyn[dyn_n].off  = (uint32_t)(text_base + i * 4 - mod_base);
        dyn[dyn_n].from = w[i];
        dyn[dyn_n].to   = to;
        dyn_n++;
      }
    }
    if (dyn_n == ND_REGION_WORDS_N) {
      for (size_t i = 0; i < dyn_n; i++) {
        if (so_patch_code((void *)(mod_base + dyn[i].off), &dyn[i].to, 4) < 0) {
          LOGE("region", "FAILED writing dynamic site %u", (unsigned)i);
          return 0;
        }
      }
      LOGI("region", "%u/%u sites patched (dynamic): 256MB -> %dMB",
           (unsigned)dyn_n, (unsigned)dyn_n, ND_REGION_GRANULARITY_MB);
      return 1;
    }
    LOGW("region", "SKIP: dynamic found %u sites (expected %u) -- nothing patched",
         (unsigned)dyn_n, (unsigned)ND_REGION_WORDS_N);
    return 0;
  }

  LOGW("region", "SKIP: anchor hits=%d -- nothing patched", anchor_hits);
  return 0;
}

static void hk_tex2d_transfer_read(void *tex, void *reader) {
  if (g_orig_tex2d_transfer_read)
    g_orig_tex2d_transfer_read(tex, reader);

  int drop = __atomic_load_n(&g_tex_load_mip_drop, __ATOMIC_ACQUIRE);
  if (drop <= 0 || !tex || !g_fn_tex2d_alloc_data)
    return;

  uint8_t *t = (uint8_t *)tex;
  uint8_t is_readable = *(const uint8_t *)(t + 318);
  int32_t img_count   = *(const int32_t *)(t + 312);
  int32_t w           = *(const int32_t *)(t + 284);
  int32_t h           = *(const int32_t *)(t + 288);
  int32_t gfmt        = *(const int32_t *)(t + 292);
  int32_t mips        = *(const int32_t *)(t + 104);
  void   *buf         = *(void **)(t + 72);

  if (is_readable != 0 || img_count != 1 || !buf || mips <= 1 ||
      w < 128 || h < 128 || w > 4096 || h > 4096 ||
      (w & (w - 1)) != 0 || (h & (h - 1)) != 0)
    return;

  int bpp = 0;
  if (gfmt == 3 || gfmt == 7)
    bpp = 3; /* RGB24 sRGB / UNorm (opaque 3D world/lightmap textures) */
  else if (gfmt == 87 || gfmt == 88)
    bpp = 4; /* ARGB32 sRGB / UNorm (legacy 3D world/mob textures; UI uses RGBA32) */
  else
    return;

  int actual_drop = 0, nw = w, nh = h, nm = mips;
  while (actual_drop < drop && nm > 1 && nw >= 128 && nh >= 128) {
    nw >>= 1;
    nh >>= 1;
    nm -= 1;
    actual_drop++;
  }
  if (actual_drop <= 0)
    return;

  size_t expected_total = 0;
  size_t skip = 0;
  int cw = w, ch = h;
  for (int m = 0; m < mips; m++) {
    size_t sz = (size_t)cw * (size_t)ch * (size_t)bpp;
    expected_total += sz;
    if (m < actual_drop)
      skip += sz;
    if (cw > 1) cw >>= 1;
    if (ch > 1) ch >>= 1;
  }

  size_t cur_buf_sz = *(const size_t *)((const uint8_t *)buf + 32);
  uint64_t cur_comp_sz = *(const uint64_t *)(t + 304);
  if (cur_buf_sz != expected_total || cur_comp_sz != (uint64_t)expected_total ||
      skip == 0 || skip >= expected_total)
    return;

  void **vt = *(void ***)buf;
  if (!vt || !vt[1])
    return;
  uint8_t *old_ptr = ((fn_texbuf_get_ptr)vt[1])(buf, 0);
  if (!old_ptr)
    return;

  size_t new_size = expected_total - skip;
  uint8_t *tmp = (uint8_t *)malloc(new_size);
  if (!tmp)
    return;
  memcpy(tmp, old_ptr + skip, new_size);

  *(int32_t  *)(t + 284) = nw;
  *(int32_t  *)(t + 288) = nh;
  *(int32_t  *)(t + 104) = nm;
  *(uint64_t *)(t + 304) = (uint64_t)new_size;
  g_fn_tex2d_alloc_data(tex, 1);

  void *new_buf = *(void **)(t + 72);
  if (new_buf && *(const size_t *)((const uint8_t *)new_buf + 32) == new_size) {
    void **nvt = *(void ***)new_buf;
    uint8_t *new_ptr = (nvt && nvt[1]) ? ((fn_texbuf_get_ptr)nvt[1])(new_buf, 0) : NULL;
    if (new_ptr) {
      memcpy(new_ptr, tmp, new_size);
      __atomic_add_fetch(&g_tex_strip_count, 1ULL, __ATOMIC_RELAXED);
      __atomic_add_fetch(&g_tex_strip_saved_bytes, (uint64_t)skip, __ATOMIC_RELAXED);
    }
  }
  free(tmp);
}

int nd_patches_install(so_module *unity) {
  if (!unity || !unity->load_virtbase) return -1;
  mutexInit(&g_clock_lock);

  uintptr_t text_base = 0;
  size_t text_size = 0;
  if (find_text(unity, &text_base, &text_size) < 0) {
    LOGE("patch", "libunity.so has no executable PT_LOAD segment");
    return -1;
  }

  uintptr_t mod_base = (uintptr_t)unity->load_virtbase;
  g_unity_mod_base  = mod_base;
  g_unity_text_base = text_base;
  g_unity_text_size = text_size;
  const uint32_t *w = (const uint32_t *)text_base;
  size_t nwords = text_size / 4;
  int applied = 0;

  /* 0. 256MB -> 32MB MemoryManager region granularity (must precede ctors) */
  applied += nd_install_region_patch(unity, text_base, text_size);

  /* 1. ChoreographerBase::Get() -> NULL */
  {
    NdTarget tg = { "ChoreographerBase::Get", FP_CHOREO_GET,
                    (int)(sizeof(FP_CHOREO_GET) / sizeof(FP_CHOREO_GET[0])),
                    ND_RVA_CHOREO_GET, ND_GUARD_CHOREO_GET };
    uintptr_t va = scan_unique_or_fallback(w, nwords, text_base, mod_base, &tg);
    if (va) {
      static const uint32_t stub[2] = { 0xd2800000u, 0xd65f03c0u }; /* mov x0, #0; ret */
      if (so_patch_code((void *)va, stub, sizeof(stub)) == 0) {
        applied++;
      }
    }
  }

  /* 2. AndroidAudio::GetAndroidAudioOutputType() -> 2 (OpenSL ES) */
  {
    NdTarget tg = { "GetAndroidAudioOutputType", FP_AUDIO_OUTTYPE,
                    (int)(sizeof(FP_AUDIO_OUTTYPE) / sizeof(FP_AUDIO_OUTTYPE[0])),
                    ND_RVA_AUDIO_OUTTYPE, ND_GUARD_AUDIO_OUT };
    uintptr_t va = scan_unique_or_fallback(w, nwords, text_base, mod_base, &tg);
    if (va) {
      static const uint32_t stub[2] = { 0x52800040u, 0xd65f03c0u }; /* mov w0, #2; ret */
      if (so_patch_code((void *)va, stub, sizeof(stub)) == 0) {
        applied++;
      }
    }
  }

  /* 3. FMOD OpenSL buffer geometry + period override */
  {
    NdTarget tg = { "FMOD OpenSL bufgeom", FP_FMOD_BUFGEOM,
                    (int)(sizeof(FP_FMOD_BUFGEOM) / sizeof(FP_FMOD_BUFGEOM[0])),
                    ND_RVA_FMOD_BUFGEOM, 0 };
    uintptr_t run = scan_unique_or_fallback(w, nwords, text_base, mod_base, &tg);
    if (run) {
      uintptr_t br = run + 0x1c;
      if (*(volatile uint32_t *)br == ND_GUARD_FMOD_BLS) {
        static const uint32_t b_uncond = ND_PATCH_FMOD_B;
        if (so_patch_code((void *)br, &b_uncond, sizeof(b_uncond)) == 0) {
          LOGI("patch", "FMOD OpenSL buffer-geometry bypass applied @ +0x%x",
               (unsigned)(br - mod_base));
          applied++;
        }
      }
      uint32_t ldr_w = *(volatile uint32_t *)(run - 8);
      uint32_t cbz_w = *(volatile uint32_t *)(run - 4);
      if ((ldr_w & 0xffc003ffu) == 0xb9400269u && (cbz_w & 0xff00001fu) == 0x34000009u) {
        uint32_t mov_w = 0x52800000u | (((uint32_t)CP_AUDIO_PERIOD_FRAMES & 0xffffu) << 5) | 9u;
        uint32_t str_w = ldr_w & ~0x00400000u;
        if (so_patch_code((void *)(run - 8), &mov_w, 4) == 0 &&
            so_patch_code((void *)(run - 4), &str_w, 4) == 0) {
          LOGI("patch", "FMOD OpenSL period forced -> %d frames @ +0x%x",
               CP_AUDIO_PERIOD_FRAMES, (unsigned)(run - 8 - mod_base));
          applied++;
        }
      }
    }
  }

  /* 3b. Inline Texture2D mip-strip hook on heavy maps to prevent OOM during deserialization */
  {
    uintptr_t tr_va = mod_base + ND_RVA_TEX2D_TRANSFER_READ;
    uintptr_t al_va = mod_base + ND_RVA_TEX2D_ALLOC_DATA;
    if (tr_va >= text_base && tr_va + 16 <= text_base + text_size &&
        al_va >= text_base && al_va + 8 <= text_base + text_size &&
        *(const uint32_t *)(tr_va + 0)  == ND_GUARD_TEX2D_TR_0 &&
        *(const uint32_t *)(tr_va + 4)  == ND_GUARD_TEX2D_TR_1 &&
        *(const uint32_t *)(tr_va + 8)  == ND_GUARD_TEX2D_TR_2 &&
        *(const uint32_t *)(tr_va + 12) == ND_GUARD_TEX2D_TR_3 &&
        *(const uint32_t *)(al_va + 0)  == ND_GUARD_TEX2D_ALLOC_0 &&
        *(const uint32_t *)(al_va + 4)  == ND_GUARD_TEX2D_ALLOC_1) {
      g_fn_tex2d_alloc_data = (fn_tex2d_alloc_data)al_va;
      g_orig_tex2d_transfer_read =
        (fn_tex2d_transfer_read)hook_arm64_trampoline(tr_va, (uintptr_t)&hk_tex2d_transfer_read);
      if (g_orig_tex2d_transfer_read) {
        LOGI("patch", "Texture2D::Transfer mip-strip hook applied @ +0x%x (alloc=+0x%x)",
             (unsigned)(tr_va - mod_base), (unsigned)(al_va - mod_base));
        applied++;
      }
    } else {
      LOGW("patch", "Texture2D::Transfer guard mismatch @ +0x%x / +0x%x",
           (unsigned)(tr_va - mod_base), (unsigned)(al_va - mod_base));
    }
  }

  /* 3c. Defensive NULL-Transform guard inside DestroyWorld (FAR=0x68 prevention) */
  {
    uintptr_t dw_va  = mod_base + ND_RVA_DW_QUERY_TRANSFORM;
    uintptr_t qc_va  = mod_base + ND_RVA_GO_QUERY_COMP;
    uintptr_t ret_va = mod_base + ND_RVA_DW_QUERY_RET;
    if (dw_va >= text_base && dw_va + 20 <= text_base + text_size &&
        qc_va >= text_base && qc_va < text_base + text_size &&
        *(const uint32_t *)(dw_va + 0)  == ND_GUARD_DW_0 &&
        *(const uint32_t *)(dw_va + 4)  == ND_GUARD_DW_1 &&
        *(const uint32_t *)(dw_va + 8)  == ND_GUARD_DW_2 &&
        *(const uint32_t *)(dw_va + 12) == ND_GUARD_DW_3 &&
        *(const uint32_t *)(dw_va + 16) == ND_GUARD_DW_4) {
      g_fn_go_query_comp     = (fn_go_query_comp)qc_va;
      g_nd_destroy_world_ret = ret_va;
      hook_arm64(dw_va, (uintptr_t)&nd_destroy_world_tramp);
      LOGI("patch", "DestroyWorld NULL-Transform guard applied @ +0x%x",
           (unsigned)(dw_va - mod_base));
      applied++;
    } else {
      LOGW("patch", "DestroyWorld NULL-Transform guard mismatch @ +0x%x",
           (unsigned)(dw_va - mod_base));
    }
  }

  /* 4. TimeManager::Update detour */
  {
    NdTarget tg = { "TimeManager::Update", FP_TM_UPDATE,
                    (int)(sizeof(FP_TM_UPDATE) / sizeof(FP_TM_UPDATE[0])),
                    ND_RVA_TM_UPDATE, ND_GUARD_TM_UPDATE };
    uintptr_t va = scan_unique_or_fallback(w, nwords, text_base, mod_base, &tg);
    if (va) {
      uint32_t body_w = *(volatile uint32_t *)(va + ND_TM_BODY_DELTA);
      if ((body_w & 0xffc003ffu) == 0xd10003ffu) {
        g_tm_body = (fn_tm_body)(va + ND_TM_BODY_DELTA);
        hook_arm64(va, (uintptr_t)&nd_tm_update_hook);
        LOGI("patch", "TimeManager::Update hooked @ +0x%x (body +0x%x)",
             (unsigned)(va - mod_base), (unsigned)((uintptr_t)g_tm_body - mod_base));
        applied++;
      } else {
        LOGW("patch", "TimeManager::Update body prologue unexpected (0x%08x)", body_w);
      }
    }
  }

  /* 5. WaitVSync / OnVSync / vsync counter */
  {
    int fp_n = (int)(sizeof(FP_WAIT_VSYNC) / sizeof(FP_WAIT_VSYNC[0]));
    int hits = 0;
    uintptr_t first_loop = 0;
    for (size_t i = 0; i + (size_t)fp_n < nwords; i++) {
      if ((w[i] & FP_WAIT_VSYNC[0].mask) == FP_WAIT_VSYNC[0].pattern &&
          fp_match(&w[i], FP_WAIT_VSYNC, fp_n)) {
        if (hits++ == 0) first_loop = text_base + i * 4;
        if (hits > 1) break;
      }
    }

    uintptr_t wait_fn = 0;
    if (hits == 1) {
      wait_fn = first_loop - 12; /* str/stp prologue 3 insns before adrp x20 */
      uintptr_t adrp_va = first_loop + 5 * 4;
      uint32_t adrp_insn = *(volatile uint32_t *)adrp_va;
      uint32_t ldr_insn  = *(volatile uint32_t *)(adrp_va + 4);
      g_vsync_counter = (volatile uint64_t *)(uintptr_t)decode_adrp_ldr(adrp_va, adrp_insn, ldr_insn);
      LOGI("vsync", "WaitVSync fp @ +0x%x, counter @ %p (+0x%x)",
           (unsigned)(wait_fn - mod_base), (void *)g_vsync_counter,
           (unsigned)((uintptr_t)g_vsync_counter - mod_base));
    } else {
      wait_fn = mod_base + ND_RVA_WAIT_VSYNC;
      g_vsync_counter = (volatile uint64_t *)(mod_base + ND_RVA_VSYNC_COUNTER);
      LOGW("vsync", "WaitVSync fp hits=%d, using fallback +0x%x / counter +0x%x",
           hits, ND_RVA_WAIT_VSYNC, ND_RVA_VSYNC_COUNTER);
    }

    uintptr_t on_vsync = wait_fn + ND_RVA_ON_VSYNC_OFF;
    if (on_vsync >= text_base && on_vsync + 4 <= text_base + text_size &&
        *(volatile uint32_t *)on_vsync == ND_GUARD_ON_VSYNC) {
      g_on_vsync = (fn_on_vsync)on_vsync;
      LOGI("vsync", "OnVSync bound @ +0x%x", (unsigned)(on_vsync - mod_base));
    } else {
      LOGW("vsync", "OnVSync guard mismatch @ +0x%x, falling back to atomic bump",
           (unsigned)(on_vsync - mod_base));
    }

    g_clock_thread_run = 1;
    if (R_SUCCEEDED(threadCreate(&g_clock_thread, nd_clock_thread_fn, NULL, NULL, 0x4000, 0x2C, -2))) {
      threadStart(&g_clock_thread);
      applied++;
    } else {
      LOGE("vsync", "Failed to start clock/vsync thread");
    }
  }

  LOGI("patch", "Installed %d libunity patches/hooks", applied);
  return applied;
}

void nd_patches_shutdown(void) {
  if (!g_clock_thread_run) return;
  g_clock_thread_run = 0;
  threadWaitForExit(&g_clock_thread);
  threadClose(&g_clock_thread);
}

void nd_unity_log_tex_strip_stats(const char *tag) {
  uint64_t cnt = __atomic_load_n(&g_tex_strip_count, __ATOMIC_RELAXED);
  uint64_t bytes = __atomic_load_n(&g_tex_strip_saved_bytes, __ATOMIC_RELAXED);
  uint64_t dw_hits = __atomic_load_n(&g_null_transform_guard_hits, __ATOMIC_RELAXED);
  if (cnt > 0 || bytes > 0) {
    LOGI("mem", "Texture2D inline mip-strip (%s): stripped=%llu tex, saved=%llu MB",
         tag ? tag : "?", (unsigned long long)cnt, (unsigned long long)(bytes >> 20));
  }
  if (dw_hits > 0) {
    LOGW("patch", "DestroyWorld NULL-Transform guard prevented %llu crash(es) (%s)",
         (unsigned long long)dw_hits, tag ? tag : "?");
  }
}

int nd_unity_set_global_mipmap_limit(int limit) {
  if (limit < 0) limit = 0;
  if (limit > 2) limit = 2;

  uint64_t prev_cnt = __atomic_exchange_n(&g_tex_strip_count, 0ULL, __ATOMIC_RELAXED);
  uint64_t prev_bytes = __atomic_exchange_n(&g_tex_strip_saved_bytes, 0ULL, __ATOMIC_RELAXED);
  int prev_drop = __atomic_exchange_n(&g_tex_load_mip_drop, limit, __ATOMIC_RELEASE);

  if (prev_drop != limit || prev_cnt > 0) {
    LOGI("mem", "Set Texture2D inline mip-drop=%d (prev stripped=%llu tex, saved=%llu MB)",
         limit, (unsigned long long)prev_cnt, (unsigned long long)(prev_bytes >> 20));
  }
  g_cur_mip_limit = limit;
  return 1;
}
