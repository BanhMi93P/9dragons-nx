#include "gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

NdFont g_font16;
NdFont g_font20;
NdFont g_font26;

static Framebuffer g_fb;
static uint32_t   *g_buf = NULL;
static uint32_t    g_stride_px = SCREEN_W;
static int         g_clip_x0 = 0, g_clip_y0 = 0, g_clip_x1 = SCREEN_W, g_clip_y1 = SCREEN_H;

static int load_ndf1(const char *path, NdFont *out) {
  memset(out, 0, sizeof(*out));
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  uint8_t hdr[20];
  if (fread(hdr, 1, 20, f) != 20 || memcmp(hdr, "NDF1", 4) != 0) {
    fclose(f);
    return -1;
  }
  uint32_t cnt = 0, lh = 0, asc = 0, bsz = 0;
  memcpy(&cnt, hdr + 4, 4);
  memcpy(&lh,  hdr + 8, 4);
  memcpy(&asc, hdr + 12, 4);
  memcpy(&bsz, hdr + 16, 4);
  out->glyph_count  = cnt;
  out->line_height  = lh;
  out->ascent       = asc;
  out->bitmap_bytes = bsz;
  out->glyphs  = malloc((size_t)cnt * sizeof(NdfGlyph));
  out->bitmaps = malloc((size_t)(bsz ? bsz : 1));
  if (!out->glyphs || !out->bitmaps) {
    free(out->glyphs);
    free(out->bitmaps);
    memset(out, 0, sizeof(*out));
    fclose(f);
    return -1;
  }
  if (cnt && fread(out->glyphs, sizeof(NdfGlyph), cnt, f) != cnt) {
    free(out->glyphs); free(out->bitmaps); memset(out, 0, sizeof(*out)); fclose(f); return -1;
  }
  if (bsz && fread(out->bitmaps, 1, bsz, f) != bsz) {
    free(out->glyphs); free(out->bitmaps); memset(out, 0, sizeof(*out)); fclose(f); return -1;
  }
  fclose(f);
  return 0;
}

static void free_ndf1(NdFont *f) {
  free(f->glyphs);
  free(f->bitmaps);
  memset(f, 0, sizeof(*f));
}

int gfx_init(void) {
  NWindow *win = nwindowGetDefault();
  framebufferCreate(&g_fb, win, SCREEN_W, SCREEN_H, PIXEL_FORMAT_RGBA_8888, 2);
  framebufferMakeLinear(&g_fb);
  load_ndf1("romfs:/font16.bin", &g_font16);
  load_ndf1("romfs:/font20.bin", &g_font20);
  load_ndf1("romfs:/font26.bin", &g_font26);
  return 0;
}

void gfx_exit(void) {
  free_ndf1(&g_font16);
  free_ndf1(&g_font20);
  free_ndf1(&g_font26);
  framebufferClose(&g_fb);
}

void gfx_set_clip(int x, int y, int w, int h) {
  g_clip_x0 = x < 0 ? 0 : x;
  g_clip_y0 = y < 0 ? 0 : y;
  g_clip_x1 = (x + w) > SCREEN_W ? SCREEN_W : (x + w);
  g_clip_y1 = (y + h) > SCREEN_H ? SCREEN_H : (y + h);
}

void gfx_clear_clip(void) {
  g_clip_x0 = 0; g_clip_y0 = 0;
  g_clip_x1 = SCREEN_W; g_clip_y1 = SCREEN_H;
}

void gfx_begin_frame(uint32_t bg_col) {
  u32 stride = 0;
  g_buf = (uint32_t *)framebufferBegin(&g_fb, &stride);
  g_stride_px = stride ? (stride / 4u) : SCREEN_W;
  gfx_clear_clip();
  if (!g_buf) return;
  if (g_stride_px == SCREEN_W) {
    uint32_t n = SCREEN_W * SCREEN_H;
    for (uint32_t i = 0; i < n; i++) g_buf[i] = bg_col;
  } else {
    for (int y = 0; y < SCREEN_H; y++) {
      uint32_t *row = g_buf + (uint32_t)y * g_stride_px;
      for (int x = 0; x < SCREEN_W; x++) row[x] = bg_col;
    }
  }
}

void gfx_end_frame(void) {
  framebufferEnd(&g_fb);
  g_buf = NULL;
}

void gfx_fill_rect(int x, int y, int w, int h, uint32_t col) {
  if (!g_buf || w <= 0 || h <= 0) return;
  int x0 = x < g_clip_x0 ? g_clip_x0 : x;
  int y0 = y < g_clip_y0 ? g_clip_y0 : y;
  int x1 = (x + w) > g_clip_x1 ? g_clip_x1 : (x + w);
  int y1 = (y + h) > g_clip_y1 ? g_clip_y1 : (y + h);
  if (x0 >= x1 || y0 >= y1) return;
  for (int yy = y0; yy < y1; yy++) {
    uint32_t *row = g_buf + (uint32_t)yy * g_stride_px;
    for (int xx = x0; xx < x1; xx++) row[xx] = col;
  }
}

static inline uint32_t alpha_blend(uint32_t dst, uint32_t sr, uint32_t sg, uint32_t sb, uint32_t a) {
  if (a == 0) return dst;
  if (a >= 255) return COL_RGB(sr, sg, sb);
  uint32_t dr = dst & 0xFFu;
  uint32_t dg = (dst >> 8) & 0xFFu;
  uint32_t db = (dst >> 16) & 0xFFu;
  uint32_t ia = 255u - a;
  uint32_t rr = (sr * a + dr * ia + 127u) / 255u;
  uint32_t rg = (sg * a + dg * ia + 127u) / 255u;
  uint32_t rb = (sb * a + db * ia + 127u) / 255u;
  return COL_RGB(rr, rg, rb);
}

void gfx_blend_rect(int x, int y, int w, int h, uint32_t col) {
  uint32_t a = (col >> 24) & 0xFFu;
  if (a >= 255) { gfx_fill_rect(x, y, w, h, col); return; }
  if (!g_buf || a == 0 || w <= 0 || h <= 0) return;
  int x0 = x < g_clip_x0 ? g_clip_x0 : x;
  int y0 = y < g_clip_y0 ? g_clip_y0 : y;
  int x1 = (x + w) > g_clip_x1 ? g_clip_x1 : (x + w);
  int y1 = (y + h) > g_clip_y1 ? g_clip_y1 : (y + h);
  if (x0 >= x1 || y0 >= y1) return;
  uint32_t sr = col & 0xFFu, sg = (col >> 8) & 0xFFu, sb = (col >> 16) & 0xFFu;
  for (int yy = y0; yy < y1; yy++) {
    uint32_t *row = g_buf + (uint32_t)yy * g_stride_px;
    for (int xx = x0; xx < x1; xx++) row[xx] = alpha_blend(row[xx], sr, sg, sb, a);
  }
}

void gfx_stroke_rect(int x, int y, int w, int h, int t, uint32_t col) {
  if (t <= 0 || w <= 0 || h <= 0) return;
  gfx_fill_rect(x, y, w, t, col);
  gfx_fill_rect(x, y + h - t, w, t, col);
  gfx_fill_rect(x, y, t, h, col);
  gfx_fill_rect(x + w - t, y, t, h, col);
}

static uint32_t utf8_next(const char **p) {
  const uint8_t *s = (const uint8_t *)(*p);
  if (!*s) return 0;
  uint32_t c = s[0];
  if (c < 0x80u) { (*p)++; return c; }
  if ((c & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
    (*p) += 2;
    return ((c & 0x1Fu) << 6) | (s[1] & 0x3Fu);
  }
  if ((c & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
    (*p) += 3;
    return ((c & 0x0Fu) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
  }
  if ((c & 0xF8u) == 0xF0u && (s[1] & 0xC0u) == 0x80u &&
      (s[2] & 0xC0u) == 0x80u && (s[3] & 0xC0u) == 0x80u) {
    (*p) += 4;
    return ((c & 0x07u) << 18) | ((s[1] & 0x3Fu) << 12) | ((s[2] & 0x3Fu) << 6) | (s[3] & 0x3Fu);
  }
  (*p)++;
  return '?';
}

static const NdfGlyph *find_glyph(const NdFont *f, uint32_t cp) {
  if (!f || !f->glyphs || f->glyph_count == 0) return NULL;
  uint32_t lo = 0, hi = f->glyph_count;
  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2u;
    uint32_t mc = f->glyphs[mid].codepoint;
    if (mc == cp) return &f->glyphs[mid];
    if (mc < cp) lo = mid + 1u;
    else hi = mid;
  }
  if (cp != '?') return find_glyph(f, '?');
  return NULL;
}

int gfx_measure(const NdFont *f, const char *utf8) {
  if (!f || !utf8) return 0;
  int w = 0;
  const char *p = utf8;
  while (*p) {
    uint32_t cp = utf8_next(&p);
    const NdfGlyph *g = find_glyph(f, cp);
    if (g) w += g->advance;
  }
  return w;
}

static void draw_glyph(const NdFont *f, const NdfGlyph *g, int pen_x, int pen_y, uint32_t sr, uint32_t sg, uint32_t sb) {
  if (!g_buf || !g || g->w == 0 || g->h == 0) return;
  int gx = pen_x + g->xoff;
  int gy = pen_y + g->yoff;
  const uint8_t *alpha = f->bitmaps + g->data_off;
  for (int row = 0; row < (int)g->h; row++) {
    int yy = gy + row;
    if (yy < g_clip_y0 || yy >= g_clip_y1) continue;
    uint32_t *dst = g_buf + (uint32_t)yy * g_stride_px;
    const uint8_t *arow = alpha + row * (int)g->w;
    for (int col = 0; col < (int)g->w; col++) {
      int xx = gx + col;
      if (xx < g_clip_x0 || xx >= g_clip_x1) continue;
      uint32_t a = arow[col];
      if (a) dst[xx] = alpha_blend(dst[xx], sr, sg, sb, a);
    }
  }
}

void gfx_text(const NdFont *f, int x, int y, uint32_t col, const char *utf8) {
  if (!f || !utf8) return;
  uint32_t sr = col & 0xFFu, sg = (col >> 8) & 0xFFu, sb = (col >> 16) & 0xFFu;
  const char *p = utf8;
  int pen = x;
  while (*p) {
    uint32_t cp = utf8_next(&p);
    const NdfGlyph *g = find_glyph(f, cp);
    if (g) {
      draw_glyph(f, g, pen, y, sr, sg, sb);
      pen += g->advance;
    }
  }
}

void gfx_text_trunc(const NdFont *f, int x, int y, int max_w, uint32_t col, const char *utf8) {
  if (!f || !utf8 || max_w <= 0) return;
  if (gfx_measure(f, utf8) <= max_w) { gfx_text(f, x, y, col, utf8); return; }
  int ell_w = gfx_measure(f, "...");
  uint32_t sr = col & 0xFFu, sg = (col >> 8) & 0xFFu, sb = (col >> 16) & 0xFFu;
  const char *p = utf8;
  int pen = x;
  while (*p) {
    uint32_t cp = utf8_next(&p);
    const NdfGlyph *g = find_glyph(f, cp);
    if (!g) continue;
    if (pen - x + g->advance + ell_w > max_w) {
      gfx_text(f, pen, y, col, "...");
      break;
    }
    draw_glyph(f, g, pen, y, sr, sg, sb);
    pen += g->advance;
  }
}

void gfx_text_right(const NdFont *f, int right_x, int y, uint32_t col, const char *utf8) {
  int w = gfx_measure(f, utf8);
  gfx_text(f, right_x - w, y, col, utf8);
}

int gfx_text_wrap(const NdFont *f, int x, int y, int max_w, int max_lines, uint32_t col, const char *utf8) {
  if (!f || !utf8 || !utf8[0] || max_w <= 0 || max_lines <= 0) return y;
  int lh = (int)f->line_height + 2;
  const char *p = utf8;
  int line = 0;
  char cur[256];
  char word[128];

  cur[0] = '\0';
  while (*p && line < max_lines) {
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) break;

    if (*p == '\n') {
      p++;
      gfx_text_trunc(f, x, y + line * lh, max_w, col, cur);
      cur[0] = '\0';
      line++;
      continue;
    }

    size_t wl = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != '\n') {
      if (wl + 1 < sizeof(word)) word[wl++] = *p;
      p++;
    }
    word[wl] = '\0';

    char cand[256];
    if (cur[0]) snprintf(cand, sizeof(cand), "%s %s", cur, word);
    else snprintf(cand, sizeof(cand), "%s", word);

    if (gfx_measure(f, cand) <= max_w) {
      snprintf(cur, sizeof(cur), "%s", cand);
    } else if (!cur[0]) {
      gfx_text_trunc(f, x, y + line * lh, max_w, col, word);
      line++;
    } else if (line + 1 >= max_lines) {
      /* Last line: fit with ellipsis and stop */
      gfx_text_trunc(f, x, y + line * lh, max_w, col, cand);
      cur[0] = '\0';
      line++;
      break;
    } else {
      gfx_text(f, x, y + line * lh, col, cur);
      line++;
      snprintf(cur, sizeof(cur), "%s", word);
    }
  }
  if (cur[0] && line < max_lines) {
    gfx_text_trunc(f, x, y + line * lh, max_w, col, cur);
    line++;
  }
  return y + line * lh;
}

void gfx_blit_rgb565(int x, int y, int dst_w, int dst_h, const uint16_t *src, int src_w, int src_h) {
  if (!g_buf || !src || dst_w <= 0 || dst_h <= 0 || src_w <= 0 || src_h <= 0) return;
  int x0 = x < g_clip_x0 ? g_clip_x0 : x;
  int y0 = y < g_clip_y0 ? g_clip_y0 : y;
  int x1 = (x + dst_w) > g_clip_x1 ? g_clip_x1 : (x + dst_w);
  int y1 = (y + dst_h) > g_clip_y1 ? g_clip_y1 : (y + dst_h);
  if (x0 >= x1 || y0 >= y1) return;

  for (int yy = y0; yy < y1; yy++) {
    int sy = ((yy - y) * src_h) / dst_h;
    if (sy < 0) sy = 0;
    if (sy >= src_h) sy = src_h - 1;
    const uint16_t *srow = src + sy * src_w;
    uint32_t *drow = g_buf + (uint32_t)yy * g_stride_px;
    for (int xx = x0; xx < x1; xx++) {
      int sx = ((xx - x) * src_w) / dst_w;
      if (sx < 0) sx = 0;
      if (sx >= src_w) sx = src_w - 1;
      uint16_t p = srow[sx];
      uint32_t r = (uint32_t)((p >> 11) & 0x1Fu);
      uint32_t g = (uint32_t)((p >> 5) & 0x3Fu);
      uint32_t b = (uint32_t)(p & 0x1Fu);
      r = (r << 3) | (r >> 2);
      g = (g << 2) | (g >> 4);
      b = (b << 3) | (b >> 2);
      drow[xx] = COL_RGB(r, g, b);
    }
  }
}
