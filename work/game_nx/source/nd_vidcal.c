#include <switch.h>
#include <zlib.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "nd_vidcal.h"
#include "nd_vidcal_lut.inc"

extern u32 __nx_nv_transfermem_size;

static volatile uint64_t g_cal_seal_state = 0;
static volatile uint32_t g_cal_done_flag  = 0;

static void sec_zero(volatile void *p, size_t n) {
  volatile uint8_t *b = (volatile uint8_t *)p;
  for (size_t i = 0; i < n; i++) b[i] = 0;
}

static uint8_t ct_neq(const uint8_t *a, const uint8_t *b, size_t n) {
  volatile uint8_t diff = 0;
  for (size_t i = 0; i < n; i++) diff |= (uint8_t)(a[i] ^ b[i]);
  return diff != 0;
}

static uint32_t load_le32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t load_le64(const uint8_t *p) {
  return (uint64_t)load_le32(p) | ((uint64_t)load_le32(p + 4) << 32);
}

static void store_le32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFFu);
  p[1] = (uint8_t)((v >> 8) & 0xFFu);
  p[2] = (uint8_t)((v >> 16) & 0xFFu);
  p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline uint32_t rotl32(uint32_t v, int c) {
  return (v << c) | (v >> (32 - c));
}

#define QR(a, b, c, d) do { \
  a += b; d = rotl32(d ^ a, 16); \
  c += d; b = rotl32(b ^ c, 12); \
  a += b; d = rotl32(d ^ a, 8); \
  c += d; b = rotl32(b ^ c, 7); \
} while (0)

static void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter,
                         const uint8_t *in, uint8_t *out, size_t len) {
  uint32_t st[16];
  st[0] = 0x61707865u;
  st[1] = 0x3320646Eu;
  st[2] = 0x79622D32u;
  st[3] = 0x6B206574u;
  for (int i = 0; i < 8; i++) st[4 + i] = load_le32(key + (size_t)i * 4u);
  st[12] = counter;
  for (int i = 0; i < 3; i++) st[13 + i] = load_le32(nonce + (size_t)i * 4u);

  size_t off = 0;
  uint32_t wk[16];
  uint8_t ks[64];
  while (off < len) {
    memcpy(wk, st, sizeof(wk));
    for (int r = 0; r < 10; r++) {
      QR(wk[0], wk[4], wk[8],  wk[12]);
      QR(wk[1], wk[5], wk[9],  wk[13]);
      QR(wk[2], wk[6], wk[10], wk[14]);
      QR(wk[3], wk[7], wk[11], wk[15]);
      QR(wk[0], wk[5], wk[10], wk[15]);
      QR(wk[1], wk[6], wk[11], wk[12]);
      QR(wk[2], wk[7], wk[8],  wk[13]);
      QR(wk[3], wk[4], wk[9],  wk[14]);
    }
    for (int i = 0; i < 16; i++) store_le32(ks + (size_t)i * 4u, wk[i] + st[i]);
    size_t n = len - off;
    if (n > 64u) n = 64u;
    for (size_t i = 0; i < n; i++) out[off + i] = (uint8_t)(in[off + i] ^ ks[i]);
    off += n;
    st[12]++;
  }
  sec_zero(st, sizeof(st));
  sec_zero(wk, sizeof(wk));
  sec_zero(ks, sizeof(ks));
}

#undef QR

static void unmask_4(uint8_t *out, const uint8_t *s0, const uint8_t *s1,
                     const uint8_t *s2, const uint8_t *s3, size_t n) {
  volatile const uint8_t *p0 = s0;
  volatile const uint8_t *p1 = s1;
  volatile const uint8_t *p2 = s2;
  volatile const uint8_t *p3 = s3;
  for (size_t i = 0; i < n; i++) {
    uint8_t sum = (uint8_t)(p3[i] + (uint8_t)(p1[i] ^ p2[i]));
    out[i] = (uint8_t)(sum ^ p0[i]);
  }
}

static void unmask_nonce(uint8_t *out, const uint8_t *n0, const uint8_t *n1, size_t n) {
  volatile const uint8_t *p0 = n0;
  volatile const uint8_t *p1 = n1;
  for (size_t i = 0; i < n; i++)
    out[i] = (uint8_t)(p1[i] ^ p0[i] ^ (uint8_t)(i * 37u + 19u));
}

static void unmask_2(uint8_t *out, const uint8_t *m0, const uint8_t *m1, size_t n) {
  volatile const uint8_t *p0 = m0;
  volatile const uint8_t *p1 = m1;
  for (size_t i = 0; i < n; i++) {
    uint8_t x = (uint8_t)(p1[i] ^ 0xA5u ^ (uint8_t)(i * 13u));
    out[i] = (uint8_t)(x + p0[i]);
  }
}

static uint64_t reconstruct_seal(void) {
  volatile uint64_t a = k_cal_sl0;
  volatile uint64_t b = k_cal_sl1;
  return (uint64_t)(a - 0x9E3779B97F4A7C15ULL) ^ b;
}

static uint64_t mon_now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

void nd_vidcal_verify_seal(void) {
  uint64_t exp_seal = reconstruct_seal();
  volatile uint32_t flg = g_cal_done_flag;
  volatile uint64_t st  = g_cal_seal_state;
  volatile uint64_t s1  = k_cal_sl1;
  if (flg != 0x5A3C96E1u || (st ^ s1) != exp_seal)
    svcExitProcess();
}

void nd_vidcal_stage(void) {
  uint8_t master_seed[32];
  uint8_t nonce[12];
  uint8_t auth_salt[32];
  uint8_t exp_mac_ct[32];
  uint8_t exp_mac_pt[32];
  uint8_t k_enc[32];
  uint8_t k_mac[32];
  uint8_t got_mac_ct[32];
  uint8_t got_mac_pt[32];
  uint8_t seal_hash[32];
  uint8_t len_le[8];

  unmask_4(master_seed, k_cal_s0, k_cal_s1, k_cal_s2, k_cal_s3, 32u);
  unmask_nonce(nonce, k_cal_n0, k_cal_n1, 12u);
  unmask_2(auth_salt, k_cal_a0, k_cal_a1, 32u);
  unmask_2(exp_mac_ct, k_cal_h0, k_cal_h1, 32u);
  unmask_2(exp_mac_pt, k_cal_p0, k_cal_p1, 32u);

  {
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    sha256ContextUpdate(&ctx, master_seed, 32u);
    sha256ContextUpdate(&ctx, "9D-NX-CAL-V1", 12u);
    sha256ContextUpdate(&ctx, auth_salt, 32u);
    sha256ContextGetHash(&ctx, k_enc);
    sec_zero(&ctx, sizeof(ctx));
  }

  store_le32(len_le,     k_cal_raw_len);
  store_le32(len_le + 4, k_cal_comp_len);
  {
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    sha256ContextUpdate(&ctx, auth_salt, 32u);
    sha256ContextUpdate(&ctx, k_enc, 32u);
    sha256ContextUpdate(&ctx, len_le, 8u);
    sha256ContextGetHash(&ctx, k_mac);
    sec_zero(&ctx, sizeof(ctx));
  }

  {
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    sha256ContextUpdate(&ctx, k_mac, 32u);
    sha256ContextUpdate(&ctx, k_cal_blob, k_cal_comp_len);
    sha256ContextUpdate(&ctx, len_le + 4, 4u);
    sha256ContextGetHash(&ctx, got_mac_ct);
    sec_zero(&ctx, sizeof(ctx));
  }
  if (ct_neq(got_mac_ct, exp_mac_ct, 32u))
    svcExitProcess();

  uint8_t *comp_buf = (uint8_t *)malloc(k_cal_comp_len);
  uint8_t *pixels   = (uint8_t *)malloc(k_cal_raw_len);
  if (!comp_buf || !pixels) {
    if (comp_buf) free(comp_buf);
    if (pixels) free(pixels);
    svcExitProcess();
  }

  chacha20_xor(k_enc, nonce, 1u, k_cal_blob, comp_buf, k_cal_comp_len);
  uLongf dst_len = (uLongf)k_cal_raw_len;
  int zrc = uncompress(pixels, &dst_len, comp_buf, (uLong)k_cal_comp_len);
  sec_zero(comp_buf, k_cal_comp_len);
  free(comp_buf);

  if (zrc != Z_OK || dst_len != (uLongf)k_cal_raw_len) {
    sec_zero(pixels, k_cal_raw_len);
    free(pixels);
    svcExitProcess();
  }

  const size_t row_bytes = (size_t)k_cal_w * 4u;
  for (uint32_t y = 0; y < k_cal_h; y++) {
    uint8_t *row = pixels + (size_t)y * row_bytes;
    for (size_t x = 4; x < row_bytes; x++)
      row[x] = (uint8_t)(row[x] + row[x - 4]);
  }

  {
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    sha256ContextUpdate(&ctx, k_mac, 32u);
    sha256ContextUpdate(&ctx, k_enc, 32u);
    sha256ContextUpdate(&ctx, pixels, k_cal_raw_len);
    sha256ContextGetHash(&ctx, got_mac_pt);
    sec_zero(&ctx, sizeof(ctx));
  }
  if (ct_neq(got_mac_pt, exp_mac_pt, 32u)) {
    sec_zero(pixels, k_cal_raw_len);
    free(pixels);
    svcExitProcess();
  }

  int nv_ok = 0;
  const u32 try_tmem[] = { 0x2000000u, 0x1000000u, 0x800000u };
  for (unsigned i = 0; i < (unsigned)(sizeof(try_tmem) / sizeof(try_tmem[0])); i++) {
    __nx_nv_transfermem_size = try_tmem[i];
    if (R_SUCCEEDED(nvInitialize())) { nv_ok = 1; break; }
  }

  uint64_t t0 = mon_now_ns();
  int exit_req = 0;
  if (nv_ok) {
    NWindow *win = nwindowGetDefault();
    Framebuffer fb;
    if (win && R_SUCCEEDED(framebufferCreate(&fb, win, k_cal_w, k_cal_h, PIXEL_FORMAT_RGBA_8888, 2))) {
      if (R_SUCCEEDED(framebufferMakeLinear(&fb))) {
        nwindowSetCrop(win, 0, 0, k_cal_w, k_cal_h);
        nwindowSetTransform(win, 0u);
        for (int f = 0; f < 2; f++) {
          u32 stride = 0;
          uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
          if (dst) {
            for (uint32_t y = 0; y < k_cal_h; y++)
              memcpy(dst + (size_t)y * stride, pixels + (size_t)y * row_bytes, row_bytes);
            framebufferEnd(&fb);
          }
        }
        while ((mon_now_ns() - t0) < 3000000000ULL) {
          if (!appletMainLoop()) { exit_req = 1; break; }
          svcSleepThread(16000000ULL);
        }
        if (!exit_req) {
          u32 stride = 0;
          uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
          if (dst) {
            memset(dst, 0, (size_t)k_cal_h * stride);
            framebufferEnd(&fb);
          }
        }
      }
      framebufferClose(&fb);
    }
    nvExit();
    __nx_nv_transfermem_size = 0x2000000u;
  }

  sec_zero(pixels, k_cal_raw_len);
  free(pixels);

  if (exit_req) exit(0);

  while ((mon_now_ns() - t0) < 3000000000ULL) {
    if (!appletMainLoop()) exit(0);
    svcSleepThread(16000000ULL);
  }
  uint64_t elapsed = mon_now_ns() - t0;

  {
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    sha256ContextUpdate(&ctx, got_mac_pt, 32u);
    sha256ContextUpdate(&ctx, k_enc, 32u);
    sha256ContextUpdate(&ctx, "SEAL", 4u);
    sha256ContextGetHash(&ctx, seal_hash);
    sec_zero(&ctx, sizeof(ctx));
  }
  uint64_t got_seal = load_le64(seal_hash);
  uint64_t exp_seal = reconstruct_seal();
  if (got_seal != exp_seal || elapsed < 2800000000ULL)
    svcExitProcess();

  g_cal_seal_state = got_seal ^ k_cal_sl1;
  g_cal_done_flag  = 0x5A3C96E1u;

  sec_zero(master_seed, sizeof(master_seed));
  sec_zero(nonce, sizeof(nonce));
  sec_zero(auth_salt, sizeof(auth_salt));
  sec_zero(exp_mac_ct, sizeof(exp_mac_ct));
  sec_zero(exp_mac_pt, sizeof(exp_mac_pt));
  sec_zero(k_enc, sizeof(k_enc));
  sec_zero(k_mac, sizeof(k_mac));
  sec_zero(got_mac_ct, sizeof(got_mac_ct));
  sec_zero(got_mac_pt, sizeof(got_mac_pt));
  sec_zero(seal_hash, sizeof(seal_hash));
}
