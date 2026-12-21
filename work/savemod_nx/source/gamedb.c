#include "gamedb.h"
#include "admin_data.h"
#include "json_dom.h"
#include "lang.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

DbItem     *g_db_items = NULL;
int         g_db_item_count = 0;
DbSet      *g_db_sets = NULL;
int         g_db_set_count = 0;
DbTitle    *g_db_titles = NULL;
int         g_db_title_count = 0;
DbFameTier  g_db_fame[16];
int         g_db_fame_count = 0;
DbMap       g_db_maps[64];
int         g_db_map_count = 0;

static int hex_nib(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

uint32_t db_parse_hex_color(const char *hex, size_t n) {
  if (!hex || n < 6) return 0;
  int d[6];
  for (int i = 0; i < 6; i++) {
    d[i] = hex_nib(hex[i]);
    if (d[i] < 0) return 0;
  }
  uint32_t r = (uint32_t)((d[0] << 4) | d[1]);
  uint32_t g = (uint32_t)((d[2] << 4) | d[3]);
  uint32_t b = (uint32_t)((d[4] << 4) | d[5]);
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static void copy_field(char *dst, size_t cap, const char *s, size_t n) {
  if (n >= cap) n = cap - 1;
  memcpy(dst, s, n);
  dst[n] = '\0';
}

static void load_items(void) {
  size_t len = 0;
  char *buf = nd_read_file("romfs:/items_vi.tsv", &len);
  if (!buf) return;
  int lines = 1;
  for (size_t i = 0; i < len; i++) if (buf[i] == '\n') lines++;
  g_db_items = calloc((size_t)lines, sizeof(DbItem));
  if (!g_db_items) { free(buf); return; }

  const char *p = buf, *end = buf + len;
  while (p < end) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t llen = eol ? (size_t)(eol - p) : (size_t)(end - p);
    if (llen > 0 && p[llen - 1] == '\r') llen--;

    const char *fs[30];
    size_t      fl[30];
    int nf = 0;
    const char *cur = p;
    const char *lend = p + llen;
    while (nf < 30 && cur <= lend) {
      const char *tab = (cur < lend) ? memchr(cur, '\t', (size_t)(lend - cur)) : NULL;
      fs[nf] = cur;
      fl[nf] = tab ? (size_t)(tab - cur) : (size_t)(lend - cur);
      nf++;
      if (!tab) break;
      cur = tab + 1;
    }

    if (nf >= 22) {
      DbItem *it = &g_db_items[g_db_item_count++];
      copy_field(it->category, sizeof(it->category), fs[0], fl[0]);
      it->id         = atoi(fs[1]);
      it->group      = (uint8_t)atoi(fs[2]);
      it->is_set     = (uint8_t)(atoi(fs[3]) != 0);
      it->req_level  = atoi(fs[4]);
      it->icon_idx   = (int16_t)atoi(fs[5]);
      it->phys_min   = atoi(fs[6]);
      it->phys_max   = atoi(fs[7]);
      it->chi_min    = atoi(fs[8]);
      it->chi_max    = atoi(fs[9]);
      it->def_p      = atoi(fs[10]);
      it->def_p_max  = atoi(fs[11]);
      it->def_c      = atoi(fs[12]);
      it->def_c_max  = atoi(fs[13]);
      it->power      = atoi(fs[14]);
      it->sockets    = atoi(fs[15]);
      it->set_id     = atoi(fs[16]);
      it->price_buy  = atoi(fs[17]);
      it->price_sell = atoi(fs[18]);
      it->cash_price = atoi(fs[19]);
      copy_field(it->sub_vi, sizeof(it->sub_vi), fs[20], fl[20]);
      copy_field(it->name,   sizeof(it->name),   fs[21], fl[21]);
      if (nf > 22) copy_field(it->set_bonus, sizeof(it->set_bonus), fs[22], fl[22]);
      if (nf > 23) copy_field(it->desc,      sizeof(it->desc),      fs[23], fl[23]);
      if (nf > 24) it->gender = (uint8_t)atoi(fs[24]);
      if (nf > 25) it->clan   = (uint8_t)atoi(fs[25]);
      if (nf > 26) copy_field(it->opts, sizeof(it->opts), fs[26], fl[26]);
      if (nf > 27) it->color = db_parse_hex_color(fs[27], fl[27]);
      if (nf > 28) copy_field(it->nick, sizeof(it->nick), fs[28], fl[28]);
      if (nf > 29) it->is_new = (uint8_t)(atoi(fs[29]) != 0);
    }
    p = eol ? eol + 1 : end;
  }
  free(buf);
}

/* ---- Lazy LRU Cache over romfs:/icons.bin (NDIC) ---- */
typedef struct { uint32_t off; uint32_t csz; } __attribute__((packed)) NdIconEntry;
#define ICON_CACHE_CAP 128
#define ICON_MAX_DIM   48
typedef struct {
  int      idx;
  uint32_t stamp;
  uint16_t px[ICON_MAX_DIM * ICON_MAX_DIM];
} IconCacheSlot;

static FILE          *g_icon_fp   = NULL;
static NdIconEntry   *g_icon_tbl  = NULL;
static uint32_t       g_icon_cnt  = 0;
static uint16_t       g_icon_w    = 0;
static uint16_t       g_icon_h    = 0;
static IconCacheSlot *g_icon_lru  = NULL;
static uint32_t       g_icon_tick = 1;

static void load_icons_index(void) {
  g_icon_fp = fopen("romfs:/icons.bin", "rb");
  if (!g_icon_fp) return;
  uint8_t hdr[12];
  if (fread(hdr, 1, 12, g_icon_fp) != 12 || memcmp(hdr, "NDIC", 4) != 0) {
    fclose(g_icon_fp); g_icon_fp = NULL; return;
  }
  memcpy(&g_icon_cnt, hdr + 4, 4);
  memcpy(&g_icon_w,   hdr + 8, 2);
  memcpy(&g_icon_h,   hdr + 10, 2);
  if (g_icon_cnt == 0 || g_icon_w != ICON_MAX_DIM || g_icon_h != ICON_MAX_DIM) {
    fclose(g_icon_fp); g_icon_fp = NULL; g_icon_cnt = 0; return;
  }
  g_icon_tbl = malloc((size_t)g_icon_cnt * sizeof(NdIconEntry));
  g_icon_lru = calloc(ICON_CACHE_CAP, sizeof(IconCacheSlot));
  if (!g_icon_tbl || !g_icon_lru ||
      fread(g_icon_tbl, sizeof(NdIconEntry), g_icon_cnt, g_icon_fp) != g_icon_cnt) {
    free(g_icon_tbl); g_icon_tbl = NULL;
    free(g_icon_lru); g_icon_lru = NULL;
    fclose(g_icon_fp); g_icon_fp = NULL;
    g_icon_cnt = 0;
    return;
  }
  for (int i = 0; i < ICON_CACHE_CAP; i++) g_icon_lru[i].idx = -1;
}

const uint16_t *db_get_icon(int icon_idx, int *out_w, int *out_h) {
  if (icon_idx < 0 || !g_icon_fp || !g_icon_tbl || !g_icon_lru ||
      (uint32_t)icon_idx >= g_icon_cnt)
    return NULL;

  int victim = 0;
  uint32_t best_stamp = UINT32_MAX;
  for (int i = 0; i < ICON_CACHE_CAP; i++) {
    if (g_icon_lru[i].idx == icon_idx) {
      g_icon_lru[i].stamp = ++g_icon_tick;
      if (out_w) *out_w = (int)g_icon_w;
      if (out_h) *out_h = (int)g_icon_h;
      return g_icon_lru[i].px;
    }
    if (g_icon_lru[i].idx < 0) {
      victim = i;
      best_stamp = 0;
    } else if (g_icon_lru[i].stamp < best_stamp) {
      best_stamp = g_icon_lru[i].stamp;
      victim = i;
    }
  }

  NdIconEntry ent = g_icon_tbl[icon_idx];
  if (ent.csz == 0 || ent.csz > 65536u) return NULL;
  uint8_t *zbuf = malloc(ent.csz);
  if (!zbuf) return NULL;
  if (fseek(g_icon_fp, (long)ent.off, SEEK_SET) != 0 ||
      fread(zbuf, 1, ent.csz, g_icon_fp) != ent.csz) {
    free(zbuf);
    return NULL;
  }

  IconCacheSlot *slot = &g_icon_lru[victim];
  uLongf dlen = (uLongf)sizeof(slot->px);
  int zrc = uncompress((Bytef *)slot->px, &dlen, zbuf, ent.csz);
  free(zbuf);
  if (zrc != Z_OK || dlen != (uLongf)sizeof(slot->px)) {
    slot->idx = -1;
    return NULL;
  }
  slot->idx = icon_idx;
  slot->stamp = ++g_icon_tick;
  if (out_w) *out_w = (int)g_icon_w;
  if (out_h) *out_h = (int)g_icon_h;
  return slot->px;
}

static void load_titles(void) {
  size_t len = 0;
  char *buf = nd_read_file("romfs:/titles_vi.tsv", &len);
  if (!buf) return;
  int lines = 1;
  for (size_t i = 0; i < len; i++) if (buf[i] == '\n') lines++;
  g_db_titles = calloc((size_t)lines, sizeof(DbTitle));
  if (!g_db_titles) { free(buf); return; }

  const char *p = buf, *end = buf + len;
  while (p < end) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t llen = eol ? (size_t)(eol - p) : (size_t)(end - p);
    if (llen > 0 && p[llen - 1] == '\r') llen--;
    const char *t1 = memchr(p, '\t', llen);
    const char *t2 = t1 ? memchr(t1 + 1, '\t', (size_t)(p + llen - (t1 + 1))) : NULL;
    const char *t3 = t2 ? memchr(t2 + 1, '\t', (size_t)(p + llen - (t2 + 1))) : NULL;
    const char *t4 = t3 ? memchr(t3 + 1, '\t', (size_t)(p + llen - (t3 + 1))) : NULL;
    const char *t5 = t4 ? memchr(t4 + 1, '\t', (size_t)(p + llen - (t4 + 1))) : NULL;
    if (t1 && t2 && t3 && t4 && t5) {
      DbTitle *tt = &g_db_titles[g_db_title_count++];
      tt->id = atoi(p);
      tt->slot_first = atoi(t1 + 1);
      tt->slot_count = atoi(t2 + 1);
      tt->clan = atoi(t3 + 1);
      copy_field(tt->name, sizeof(tt->name), t4 + 1, (size_t)(t5 - (t4 + 1)));
      copy_field(tt->eff, sizeof(tt->eff), t5 + 1, (size_t)(p + llen - (t5 + 1)));
    }
    p = eol ? eol + 1 : end;
  }
  free(buf);
}

static void load_fame(void) {
  size_t len = 0;
  char *buf = nd_read_file("romfs:/fame_vi.tsv", &len);
  if (!buf) return;
  const char *p = buf, *end = buf + len;
  while (p < end && g_db_fame_count < 16) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t llen = eol ? (size_t)(eol - p) : (size_t)(end - p);
    if (llen > 0 && p[llen - 1] == '\r') llen--;
    const char *t1 = memchr(p, '\t', llen);
    const char *t2 = t1 ? memchr(t1 + 1, '\t', (size_t)(p + llen - (t1 + 1))) : NULL;
    const char *t3 = t2 ? memchr(t2 + 1, '\t', (size_t)(p + llen - (t2 + 1))) : NULL;
    const char *t4 = t3 ? memchr(t3 + 1, '\t', (size_t)(p + llen - (t3 + 1))) : NULL;
    if (t1 && t2 && t3 && t4) {
      DbFameTier *ft = &g_db_fame[g_db_fame_count++];
      ft->tier = atoi(p);
      ft->fame_need = strtoll(t1 + 1, NULL, 10);
      copy_field(ft->fame_vi, sizeof(ft->fame_vi), t2 + 1, (size_t)(t3 - (t2 + 1)));
      ft->infamy_need = strtoll(t3 + 1, NULL, 10);
      copy_field(ft->infamy_vi, sizeof(ft->infamy_vi), t4 + 1, (size_t)(p + llen - (t4 + 1)));
    }
    p = eol ? eol + 1 : end;
  }
  free(buf);
}

static void load_maps(void) {
  size_t len = 0;
  char *buf = nd_read_file("romfs:/maps_vi.tsv", &len);
  if (!buf) return;
  const char *p = buf, *end = buf + len;
  while (p < end && g_db_map_count < 64) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t llen = eol ? (size_t)(eol - p) : (size_t)(end - p);
    if (llen > 0 && p[llen - 1] == '\r') llen--;
    const char *t1 = memchr(p, '\t', llen);
    const char *t2 = t1 ? memchr(t1 + 1, '\t', (size_t)(p + llen - (t1 + 1))) : NULL;
    const char *t3 = t2 ? memchr(t2 + 1, '\t', (size_t)(p + llen - (t2 + 1))) : NULL;
    if (t1 && t2 && t3) {
      DbMap *m = &g_db_maps[g_db_map_count++];
      copy_field(m->scene, sizeof(m->scene), p, (size_t)(t1 - p));
      copy_field(m->name, sizeof(m->name), t1 + 1, (size_t)(t2 - (t1 + 1)));
      m->x = atoi(t2 + 1);
      m->z = atoi(t3 + 1);
    }
    p = eol ? eol + 1 : end;
  }
  free(buf);
}

static void load_sets(void) {
  size_t len = 0;
  char *buf = nd_read_file("romfs:/sets_vi.tsv", &len);
  if (!buf) return;
  int lines = 1;
  for (size_t i = 0; i < len; i++) if (buf[i] == '\n') lines++;
  g_db_sets = calloc((size_t)lines, sizeof(DbSet));
  if (!g_db_sets) { free(buf); return; }

  const char *p = buf, *end = buf + len;
  while (p < end) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t llen = eol ? (size_t)(eol - p) : (size_t)(end - p);
    if (llen > 0 && p[llen - 1] == '\r') llen--;

    const char *fs[10];
    size_t      fl[10];
    int nf = 0;
    const char *cur = p;
    const char *lend = p + llen;
    while (nf < 10 && cur <= lend) {
      const char *tab = (cur < lend) ? memchr(cur, '\t', (size_t)(lend - cur)) : NULL;
      fs[nf] = cur;
      fl[nf] = tab ? (size_t)(tab - cur) : (size_t)(lend - cur);
      nf++;
      if (!tab) break;
      cur = tab + 1;
    }

    if (nf >= 10) {
      DbSet *st = &g_db_sets[g_db_set_count++];
      st->id        = atoi(fs[0]);
      copy_field(st->name, sizeof(st->name), fs[1], fl[1]);
      st->color     = db_parse_hex_color(fs[2], fl[2]);
      st->req_level = atoi(fs[3]);
      st->gender    = (uint8_t)atoi(fs[4]);
      st->clan      = (uint8_t)atoi(fs[5]);
      st->icon_idx  = (int16_t)atoi(fs[6]);
      copy_field(st->bonuses, sizeof(st->bonuses), fs[9], fl[9]);

      /* Parse pieces_spec: cat:id:rec:dur_max;... */
      char spec_buf[512], lbl_buf[640];
      copy_field(spec_buf, sizeof(spec_buf), fs[7], fl[7]);
      copy_field(lbl_buf, sizeof(lbl_buf), fs[8], fl[8]);
      char *sp = spec_buf, *lp = lbl_buf;
      st->piece_count = 0;
      while (sp && *sp && st->piece_count < 8) {
        char *snext = strchr(sp, ';');
        if (snext) *snext++ = '\0';
        char *lnext = lp ? strchr(lp, ';') : NULL;
        if (lnext) *lnext++ = '\0';

        DbSetPiece *pc = &st->pieces[st->piece_count];
        char *c1 = strchr(sp, ':');
        char *c2 = c1 ? strchr(c1 + 1, ':') : NULL;
        char *c3 = c2 ? strchr(c2 + 1, ':') : NULL;
        if (c1) {
          size_t clen = (size_t)(c1 - sp);
          if (clen >= sizeof(pc->category)) clen = sizeof(pc->category) - 1;
          memcpy(pc->category, sp, clen);
          pc->category[clen] = '\0';
          pc->id = atoi(c1 + 1);
          pc->rec = c2 ? atoi(c2 + 1) : 0;
          pc->dur_max = c3 ? atoi(c3 + 1) : 0;
          snprintf(pc->label, sizeof(pc->label), "%s", lp && *lp ? lp : sp);
          st->piece_count++;
        }
        sp = snext;
        lp = lnext;
      }
    }
    p = eol ? eol + 1 : end;
  }
  free(buf);
}

/* ---- Lazy LRU Cache over previews.bin (NDPV v1) ---- */
typedef struct { uint32_t off; uint32_t csz; } __attribute__((packed)) NdPreviewEntry;
typedef struct {
  uint8_t  kind;
  uint8_t  _pad;
  uint16_t img_idx;
  int32_t  item_id;
} __attribute__((packed)) NdPreviewMap;

#define PREVIEW_CACHE_CAP 16
#define PREVIEW_MAX_W     144
#define PREVIEW_MAX_H     192
typedef struct {
  int      idx;
  uint32_t stamp;
  uint16_t px[PREVIEW_MAX_W * PREVIEW_MAX_H];
} PreviewCacheSlot;

static FILE             *g_prev_fp   = NULL;
static NdPreviewEntry   *g_prev_tbl  = NULL;
static NdPreviewMap     *g_prev_map  = NULL;
static uint32_t          g_prev_cnt  = 0;
static uint32_t          g_prev_mcnt = 0;
static uint16_t          g_prev_w    = 0;
static uint16_t          g_prev_h    = 0;
static PreviewCacheSlot *g_prev_lru  = NULL;
static uint32_t          g_prev_tick = 1;

static void load_previews_index(void) {
  g_prev_fp = fopen("romfs:/previews.bin", "rb");
  if (!g_prev_fp) g_prev_fp = fopen("sdmc:/switch/9d_admin/previews.bin", "rb");
  if (!g_prev_fp) return;
  uint8_t hdr[16];
  if (fread(hdr, 1, 16, g_prev_fp) != 16 || memcmp(hdr, "NDPV", 4) != 0) {
    fclose(g_prev_fp); g_prev_fp = NULL; return;
  }
  memcpy(&g_prev_cnt,  hdr + 4, 4);
  memcpy(&g_prev_mcnt, hdr + 8, 4);
  memcpy(&g_prev_w,    hdr + 12, 2);
  memcpy(&g_prev_h,    hdr + 14, 2);
  if (g_prev_cnt == 0 || g_prev_mcnt == 0 ||
      g_prev_w == 0 || g_prev_w > PREVIEW_MAX_W ||
      g_prev_h == 0 || g_prev_h > PREVIEW_MAX_H) {
    fclose(g_prev_fp); g_prev_fp = NULL; g_prev_cnt = 0; g_prev_mcnt = 0; return;
  }
  g_prev_tbl = malloc((size_t)g_prev_cnt * sizeof(NdPreviewEntry));
  g_prev_map = malloc((size_t)g_prev_mcnt * sizeof(NdPreviewMap));
  g_prev_lru = calloc(PREVIEW_CACHE_CAP, sizeof(PreviewCacheSlot));
  if (!g_prev_tbl || !g_prev_map || !g_prev_lru ||
      fread(g_prev_tbl, sizeof(NdPreviewEntry), g_prev_cnt, g_prev_fp) != g_prev_cnt ||
      fread(g_prev_map, sizeof(NdPreviewMap), g_prev_mcnt, g_prev_fp) != g_prev_mcnt) {
    free(g_prev_tbl); g_prev_tbl = NULL;
    free(g_prev_map); g_prev_map = NULL;
    free(g_prev_lru); g_prev_lru = NULL;
    fclose(g_prev_fp); g_prev_fp = NULL;
    g_prev_cnt = 0; g_prev_mcnt = 0;
    return;
  }
  for (int i = 0; i < PREVIEW_CACHE_CAP; i++) g_prev_lru[i].idx = -1;
}

static int find_preview_img_idx(uint8_t kind, int id) {
  if (!g_prev_map || g_prev_mcnt == 0) return -1;
  uint32_t lo = 0, hi = g_prev_mcnt;
  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2u;
    const NdPreviewMap *m = &g_prev_map[mid];
    if (m->kind < kind || (m->kind == kind && m->item_id < id)) lo = mid + 1u;
    else if (m->kind > kind || m->item_id > id) hi = mid;
    else return (int)m->img_idx;
  }
  return -1;
}

static const uint16_t *load_preview_idx(int img_idx, int *out_w, int *out_h) {
  if (img_idx < 0 || !g_prev_fp || !g_prev_tbl || !g_prev_lru ||
      (uint32_t)img_idx >= g_prev_cnt)
    return NULL;

  int victim = 0;
  uint32_t best_stamp = UINT32_MAX;
  for (int i = 0; i < PREVIEW_CACHE_CAP; i++) {
    if (g_prev_lru[i].idx == img_idx) {
      g_prev_lru[i].stamp = ++g_prev_tick;
      if (out_w) *out_w = (int)g_prev_w;
      if (out_h) *out_h = (int)g_prev_h;
      return g_prev_lru[i].px;
    }
    if (g_prev_lru[i].idx < 0) {
      victim = i;
      best_stamp = 0;
    } else if (g_prev_lru[i].stamp < best_stamp) {
      best_stamp = g_prev_lru[i].stamp;
      victim = i;
    }
  }

  NdPreviewEntry ent = g_prev_tbl[img_idx];
  size_t raw_bytes = (size_t)g_prev_w * (size_t)g_prev_h * sizeof(uint16_t);
  if (ent.csz == 0 || ent.csz > 262144u) return NULL;
  uint8_t *zbuf = malloc(ent.csz);
  if (!zbuf) return NULL;
  if (fseek(g_prev_fp, (long)ent.off, SEEK_SET) != 0 ||
      fread(zbuf, 1, ent.csz, g_prev_fp) != ent.csz) {
    free(zbuf);
    return NULL;
  }

  PreviewCacheSlot *slot = &g_prev_lru[victim];
  uLongf dlen = (uLongf)raw_bytes;
  int zrc = uncompress((Bytef *)slot->px, &dlen, zbuf, ent.csz);
  free(zbuf);
  if (zrc != Z_OK || dlen != (uLongf)raw_bytes) {
    slot->idx = -1;
    return NULL;
  }
  slot->idx = img_idx;
  slot->stamp = ++g_prev_tick;
  if (out_w) *out_w = (int)g_prev_w;
  if (out_h) *out_h = (int)g_prev_h;
  return slot->px;
}

const uint16_t *db_get_preview(const char *cat, int id, int *out_w, int *out_h) {
  if (!cat || id <= 0) return NULL;
  uint8_t kind = 0;
  if (strcasecmp(cat, "Weapon") == 0) kind = 1;
  else if (strcasecmp(cat, "Clothes") == 0 || strcasecmp(cat, "Cloth") == 0) kind = 2;
  else return NULL;
  int idx = find_preview_img_idx(kind, id);
  if (idx < 0) return NULL;
  return load_preview_idx(idx, out_w, out_h);
}

const uint16_t *db_get_set_preview(int set_id, int *out_w, int *out_h) {
  if (set_id <= 0) return NULL;
  int idx = find_preview_img_idx(3, set_id);
  if (idx < 0) return NULL;
  return load_preview_idx(idx, out_w, out_h);
}

void db_load_all(void) {
  load_items();
  load_sets();
  load_icons_index();
  load_previews_index();
  load_titles();
  load_fame();
  load_maps();
}

void db_free_all(void) {
  if (g_prev_fp) { fclose(g_prev_fp); g_prev_fp = NULL; }
  free(g_prev_tbl); g_prev_tbl = NULL;
  free(g_prev_map); g_prev_map = NULL;
  free(g_prev_lru); g_prev_lru = NULL;
  g_prev_cnt = 0; g_prev_mcnt = 0;
  if (g_icon_fp) { fclose(g_icon_fp); g_icon_fp = NULL; }
  free(g_icon_tbl); g_icon_tbl = NULL;
  free(g_icon_lru); g_icon_lru = NULL;
  g_icon_cnt = 0;
  free(g_db_items); g_db_items = NULL; g_db_item_count = 0;
  free(g_db_sets);  g_db_sets = NULL;  g_db_set_count = 0;
  free(g_db_titles); g_db_titles = NULL; g_db_title_count = 0;
  g_db_fame_count = 0;
  g_db_map_count = 0;
}

const DbSet *db_find_set(int set_id) {
  if (!g_db_sets || set_id <= 0) return NULL;
  for (int i = 0; i < g_db_set_count; i++) {
    if (g_db_sets[i].id == set_id) return &g_db_sets[i];
  }
  return NULL;
}

static int cat_alias_eq(const char *db_cat, const char *cat) {
  if (strcasecmp(db_cat, cat) == 0) return 1;
  if ((strcasecmp(db_cat, "Clothes") == 0 && strcasecmp(cat, "Cloth") == 0) ||
      (strcasecmp(db_cat, "Cloth") == 0   && strcasecmp(cat, "Clothes") == 0)) return 1;
  if ((strcasecmp(db_cat, "CashShop") == 0 && (strcasecmp(cat, "Cash") == 0 || strcasecmp(cat, "Costume") == 0)) ||
      (strcasecmp(cat, "CashShop") == 0    && (strcasecmp(db_cat, "Cash") == 0 || strcasecmp(db_cat, "Costume") == 0))) return 1;
  if ((strcasecmp(db_cat, "Consuming") == 0 && strcasecmp(cat, "Consumable") == 0) ||
      (strcasecmp(db_cat, "Consumable") == 0 && strcasecmp(cat, "Consuming") == 0)) return 1;
  if ((strcasecmp(db_cat, "Resource") == 0 && strcasecmp(cat, "Material") == 0) ||
      (strcasecmp(db_cat, "Material") == 0 && strcasecmp(cat, "Resource") == 0)) return 1;
  return 0;
}

const DbItem *db_find_item(const char *cat, int id) {
  if (!cat || !g_db_items) return NULL;
  for (int i = 0; i < g_db_item_count; i++) {
    if (g_db_items[i].id == id && strcasecmp(g_db_items[i].category, cat) == 0)
      return &g_db_items[i];
  }
  for (int i = 0; i < g_db_item_count; i++) {
    if (g_db_items[i].id == id && cat_alias_eq(g_db_items[i].category, cat))
      return &g_db_items[i];
  }
  return NULL;
}

const DbTitle *db_find_title(int id) {
  if (!g_db_titles) return NULL;
  for (int i = 0; i < g_db_title_count; i++) {
    if (g_db_titles[i].id == id) return &g_db_titles[i];
  }
  return NULL;
}

const char *db_fame_tier_name(int64_t val) {
  const char *res = TR("Vô Danh (Cấp 0)", "Nameless (Tier 0)");
  for (int i = 0; i < g_db_fame_count; i++) {
    if (val >= g_db_fame[i].fame_need) res = g_db_fame[i].fame_vi;
  }
  return res;
}

const char *db_infamy_tier_name(int64_t val) {
  const char *res = TR("Trong Sạch (Cấp 0)", "Pure (Tier 0)");
  for (int i = 0; i < g_db_fame_count; i++) {
    if (val >= g_db_fame[i].infamy_need) res = g_db_fame[i].infamy_vi;
  }
  return res;
}

const char *db_clan_name(int clan) {
  switch (clan) {
    case 0: return TR("Lãng Nhân", "Vagabond");
    case 1: return TR("Cái Bang",  "The League of Beggars");
    case 2: return TR("Bí Cung",   "Sacred Flower");
    case 3: return TR("Thiếu Lâm", "Shaolin");
    case 4: return TR("Lục Lâm",   "Brotherhood of Thieves");
    case 5: return TR("Võ Đang",   "Wu-Tang");
    case 6: return TR("Ma Giáo",   "Heavenly Demon");
    default: return TR("Khác",     "Other");
  }
}

const char *db_item_gender_name(uint8_t gender) {
  switch (gender) {
    case 1: return TR("Nam", "Male");
    case 2: return TR("Nữ", "Female");
    case 3: return TR("Nam / Nữ", "Male / Female");
    default: return TR("Chung", "Any");
  }
}

const char *db_item_clan_name(uint8_t clan) {
  if (clan >= 1 && clan <= 6) return db_clan_name((int)clan);
  return TR("Mọi phái", "All Clans");
}

const char *db_class_name(int clan, int class_id) {
  if (class_id == 0) return TR("Chưa chọn (0)", "None (0)");
  if (clan == 6) {
    switch (class_id) {
      case 1: return TR("Huyết Chiến Ma (1)", "Blood Demon (1)");
      case 2: return TR("Huyết Ma (2)", "Blood Sutra (2)");
      case 3: return TR("Cuồng Bạo Ma (3)", "Berserk Demon (3)");
      case 4: return TR("Quỷ Hồn Ma (4)", "Phantom Demon (4)");
      default: break;
    }
  }
  switch (class_id) {
    case 1:  return TR("Chiến đấu (1)", "Warrior (1)");
    case 2:  return TR("Chữa trị (2)", "Healer (2)");
    case 3:  return TR("Hoàn hảo (3)", "Hybrid (3)");
    case 4:  return TR("Khí công (4)", "Chi Kung (4)");
    case 7:  return TR("Chú thuật (7)", "Spellcaster (7)");
    case 8:  return TR("Ngoại công (8)", "External (8)");
    default: return TR("Khác", "Other");
  }
}

static char fold_cp(uint32_t cp) {
  if (cp < 0x80u) return (char)tolower((unsigned char)cp);
  if (cp == 0x0110u || cp == 0x0111u) return 'd';
  if (cp == 0x0102u || cp == 0x0103u || (cp >= 0x00C0u && cp <= 0x00C5u) ||
      (cp >= 0x00E0u && cp <= 0x00E5u) || (cp >= 0x1EA0u && cp <= 0x1EB7u)) return 'a';
  if ((cp >= 0x00C8u && cp <= 0x00CBu) || (cp >= 0x00E8u && cp <= 0x00EBu) ||
      (cp >= 0x1EB8u && cp <= 0x1EC7u)) return 'e';
  if (cp == 0x0128u || cp == 0x0129u || (cp >= 0x00CCu && cp <= 0x00CFu) ||
      (cp >= 0x00ECu && cp <= 0x00EFu) || (cp >= 0x1EC8u && cp <= 0x1ECBu)) return 'i';
  if (cp == 0x01A0u || cp == 0x01A1u || (cp >= 0x00D2u && cp <= 0x00D6u) ||
      (cp >= 0x00F2u && cp <= 0x00F6u) || (cp >= 0x1ECCu && cp <= 0x1EE3u)) return 'o';
  if (cp == 0x0168u || cp == 0x0169u || cp == 0x01AFu || cp == 0x01B0u ||
      (cp >= 0x00D9u && cp <= 0x00DCu) || (cp >= 0x00F9u && cp <= 0x00FCu) ||
      (cp >= 0x1EE4u && cp <= 0x1EF1u)) return 'u';
  if (cp == 0x00DDu || cp == 0x00FDu || cp == 0x00FFu ||
      (cp >= 0x1EF2u && cp <= 0x1EF9u)) return 'y';
  return '?';
}

static void fold_utf8(const char *s, char *out, size_t cap) {
  size_t o = 0;
  const uint8_t *p = (const uint8_t *)(s ? s : "");
  while (*p && o + 1 < cap) {
    uint32_t c = p[0];
    uint32_t cp = '?';
    if (c < 0x80u) { cp = c; p += 1; }
    else if ((c & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
      cp = ((c & 0x1Fu) << 6) | (p[1] & 0x3Fu);
      p += 2;
    } else if ((c & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u) {
      cp = ((c & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
      p += 3;
    } else {
      p += 1;
    }
    out[o++] = fold_cp(cp);
  }
  out[o] = '\0';
}

int db_str_contains_fold(const char *haystack, const char *needle) {
  if (!needle || !needle[0]) return 1;
  if (!haystack || !haystack[0]) return 0;
  char fh[256], fn[128];
  fold_utf8(haystack, fh, sizeof(fh));
  fold_utf8(needle, fn, sizeof(fn));
  return strstr(fh, fn) != NULL;
}
