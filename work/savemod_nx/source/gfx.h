#ifndef GFX_H
#define GFX_H

#include <stdint.h>

#define SCREEN_W 1280
#define SCREEN_H 720

#define COL_RGB(r, g, b)    (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define COL_RGBA(r, g, b, a) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))

/* Wuxia Obsidian + Gold/Jade palette */
#define C_BG        COL_RGB(13, 17, 23)
#define C_HEADER    COL_RGB(19, 25, 34)
#define C_PANEL     COL_RGB(22, 27, 36)
#define C_CARD      COL_RGB(29, 36, 48)
#define C_SEL       COL_RGB(34, 51, 74)
#define C_BORDER    COL_RGB(56, 68, 88)
#define C_GOLD      COL_RGB(232, 186, 92)
#define C_GOLD_DIM  COL_RGB(160, 128, 62)
#define C_TEXT      COL_RGB(240, 236, 225)
#define C_MUTED     COL_RGB(148, 160, 178)
#define C_GREEN     COL_RGB(46, 178, 92)
#define C_RED       COL_RGB(224, 72, 72)
#define C_BLUE      COL_RGB(88, 166, 255)
#define C_ORANGE    COL_RGB(235, 148, 62)
#define C_DIM_BG    COL_RGBA(6, 9, 14, 210)

typedef struct {
  uint32_t codepoint;
  int16_t  xoff;
  int16_t  yoff;
  uint16_t w;
  uint16_t h;
  uint16_t advance;
  uint16_t _pad;
  uint32_t data_off;
} __attribute__((packed)) NdfGlyph;

typedef struct {
  uint32_t  glyph_count;
  uint32_t  line_height;
  uint32_t  ascent;
  uint32_t  bitmap_bytes;
  NdfGlyph *glyphs;
  uint8_t  *bitmaps;
} NdFont;

extern NdFont g_font16;
extern NdFont g_font20;
extern NdFont g_font26;

int  gfx_init(void);
void gfx_exit(void);
void gfx_begin_frame(uint32_t bg_col);
void gfx_end_frame(void);

void gfx_set_clip(int x, int y, int w, int h);
void gfx_clear_clip(void);

void gfx_fill_rect(int x, int y, int w, int h, uint32_t col);
void gfx_blend_rect(int x, int y, int w, int h, uint32_t col);
void gfx_stroke_rect(int x, int y, int w, int h, int thick, uint32_t col);

int  gfx_measure(const NdFont *f, const char *utf8);
void gfx_text(const NdFont *f, int x, int y, uint32_t col, const char *utf8);
void gfx_text_trunc(const NdFont *f, int x, int y, int max_w, uint32_t col, const char *utf8);
void gfx_text_right(const NdFont *f, int right_x, int y, uint32_t col, const char *utf8);
int  gfx_text_wrap(const NdFont *f, int x, int y, int max_w, int max_lines, uint32_t col, const char *utf8);
void gfx_blit_rgb565(int x, int y, int dst_w, int dst_h, const uint16_t *src, int src_w, int src_h);

#endif
