#include "ui_tabs.h"
#include "admin_data.h"
#include "gamedb.h"
#include "gfx.h"
#include "lang.h"
#include "swkbd_util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

UiState g_ui;

static const char *TAB_NAMES_VI[TAB_COUNT] = {
  "Nhân Vật", "Danh Hiệu", "Hành Trang", "Server & Boss", "Admin & Thư", "Sự Kiện", "Hệ Thống"
};
static const char *TAB_NAMES_EN[TAB_COUNT] = {
  "Character", "Titles", "Inventory", "Server & Boss", "Admin & Mail", "Events", "System"
};
static const char *tab_name(int i) {
  return g_admin.lang ? TAB_NAMES_EN[i] : TAB_NAMES_VI[i];
}

static void format_dur_ui(const JsonVal *it, char *out, size_t sz) {
  int64_t dc = json_obj_get_i64(it, "durCur", 0);
  int64_t dm = json_obj_get_i64(it, "durMax", 0);
  if (dm <= 0) {
    snprintf(out, sz, "Auto");
  } else if (dm == 100) {
    snprintf(out, sz, "%lld%%*", (long long)(dc < 0 ? 0 : (dc > 100 ? 100 : dc)));
  } else {
    int64_t ui_c = (dc > 0) ? ((dc + 99) / 100) : 0;
    int64_t ui_m = (dm + 99) / 100;
    snprintf(out, sz, "%lld/%lld", (long long)ui_c, (long long)ui_m);
  }
}

static const char *ITEM_CATS_VI[] = {
  "Tất Cả", "Vũ Khí", "Áo", "Quần", "Đai", "Giày",
  "Phụ Kiện", "Set Trang Bị", "Ngoại Trang", "Item", "Công Cụ",
  "Bí Kíp", "Đan Dược", "Đá Khảm", "Linh Dược", "Nhiệm Vụ", "Nguyên Liệu", "Túi Đeo", "Vật Phẩm Mới", "Skill Đặc Biệt", "Linh Thú & Đồ Giám"
};
static const char *ITEM_CATS_EN[] = {
  "All", "Weapon", "Coat", "Pants", "Bracers", "Boots",
  "Accessory", "Gear Sets", "Costumes", "Item", "Tools",
  "Manuals", "Elixirs", "Gems", "Potions", "Quest", "Materials", "Bags", "New Items", "Special Skills", "Pets & Gallery"
};

static int item_in_cat(const DbItem *it, int cat) {
  if (cat <= 0) return 1;
  if (cat <= 10) return (int)it->group == cat;
  switch (cat) {
    case 11: return strcmp(it->category, "Book") == 0;
    case 12: return strcmp(it->category, "Elixir") == 0;
    case 13: return strcmp(it->category, "Socket") == 0;
    case 14: return strcmp(it->category, "Potion") == 0;
    case 15: return strcmp(it->category, "Quest") == 0;
    case 16: return strcmp(it->category, "Resource") == 0;
    case 17: return strncmp(it->sub_vi, "Túi Đeo", 9) == 0;
    case 18: return it->is_new != 0;
    case 19:
      return strcmp(it->category, "Book") == 0 &&
             ((it->id >= 399 && it->id <= 405) ||
              (it->id >= 420 && it->id <= 431) ||
              (it->id >= 501 && it->id <= 535) ||
              it->id == 484 || it->id == 485);
    case 20:
      return (strcmp(it->category, "Potion") == 0 && it->id == 451) ||
             (strcmp(it->category, "Resource") == 0 && it->id == 2529) ||
             (strcmp(it->category, "Life") == 0 && it->id == 102);
  }
  return 0;
}
#define NUM_ITEM_CATS ((int)(sizeof(ITEM_CATS_VI) / sizeof(ITEM_CATS_VI[0])))
static const char *item_cat_name(int k) {
  return g_admin.lang ? ITEM_CATS_EN[k] : ITEM_CATS_VI[k];
}

static const char *CLAN_FILTERS_VI[] = {
  "Tất cả", "Cái Bang", "Bí Cung", "Thiếu Lâm", "Lục Lâm", "Võ Đang", "Ma Giáo", "Mọi phái"
};
static const char *CLAN_FILTERS_EN[] = {
  "All", "Beggars", "Sacred", "Shaolin", "Thieves", "Wu-Tang", "Demon", "Any Clan"
};
#define NUM_CLAN_FILTERS ((int)(sizeof(CLAN_FILTERS_VI) / sizeof(CLAN_FILTERS_VI[0])))
static const char *clan_filter_name(int k) {
  if (k < 0 || k >= NUM_CLAN_FILTERS) k = 0;
  return g_admin.lang ? CLAN_FILTERS_EN[k] : CLAN_FILTERS_VI[k];
}

static const char *GENDER_FILTERS_VI[] = {
  "Tất cả", "Nam", "Nữ", "Chung"
};
static const char *GENDER_FILTERS_EN[] = {
  "All", "Male", "Female", "Unisex"
};
#define NUM_GENDER_FILTERS ((int)(sizeof(GENDER_FILTERS_VI) / sizeof(GENDER_FILTERS_VI[0])))
static const char *gender_filter_name(int k) {
  if (k < 0 || k >= NUM_GENDER_FILTERS) k = 0;
  return g_admin.lang ? GENDER_FILTERS_EN[k] : GENDER_FILTERS_VI[k];
}

static const int CLAN_IDS[] = { 0, 1, 2, 3, 4, 5, 6 };
#define NUM_CLANS 7

static const char *EV_TYPES[] = { "milestone", "boss", "festival", "refine", "coupon", "pk" };
#define NUM_EV_TYPES 6

#define MAX_HIT 96
typedef struct {
  int x, y, w, h;
  int kind; /* 1=tab, 2=row, 3=hdr_save, 4=hdr_char, 5=subtab, 6=btn_x, 7=btn_y, 8=modal_row, 9=modal_close, 10=modal_act, 11=pick_cat, 12=lang, 13=pick_clan, 14=pick_gender */
  int arg;
} HitBox;

static HitBox g_hits[MAX_HIT];
static int    g_hit_cnt = 0;

typedef struct {
  int active;
  int x, y, w, h;
  int track_y, track_h;
  int total, vis;
} ScrollBarZone;

static ScrollBarZone g_sb;

int ui_touch_on_scrollbar(int tx, int ty) {
  if (!g_sb.active) return 0;
  return tx >= g_sb.x && tx < g_sb.x + g_sb.w &&
         ty >= g_sb.y && ty < g_sb.y + g_sb.h;
}

static void draw_scrollbar(int x, int y, int h, int total, int vis, int scroll) {
  if (total <= vis || vis <= 0 || h < 24) return;
  gfx_fill_rect(x, y, 10, h, C_HEADER);
  gfx_stroke_rect(x, y, 10, h, 1, C_BORDER);

  int max_s = total - vis;
  int thumb_h = (h * vis) / total;
  if (thumb_h < 28) thumb_h = 28;
  if (thumb_h > h - 4) thumb_h = h - 4;
  int travel = h - 4 - thumb_h;
  int thumb_y = y + 2 + ((max_s > 0 && travel > 0) ? (scroll * travel) / max_s : 0);
  gfx_fill_rect(x + 2, thumb_y, 6, thumb_h, C_GOLD);

  g_sb.active  = 1;
  g_sb.x       = x - 14;
  g_sb.y       = y - 4;
  g_sb.w       = 36;
  g_sb.h       = h + 8;
  g_sb.track_y = y;
  g_sb.track_h = h;
  g_sb.total   = total;
  g_sb.vis     = vis;
}

static void add_hit(int x, int y, int w, int h, int kind, int arg) {
  if (g_hit_cnt >= MAX_HIT) return;
  g_hits[g_hit_cnt++] = (HitBox){ x, y, w, h, kind, arg };
}

void ui_init(void) {
  memset(&g_ui, 0, sizeof(g_ui));
  g_ui.mail_item_qty = 1;
  snprintf(g_ui.mail_subj, sizeof(g_ui.mail_subj), "%s",
           TR("Quà Hỗ Trợ từ Admin Bánh Mì", "Gift from Admin Banh Mi"));
  snprintf(g_ui.mail_body, sizeof(g_ui.mail_body), "%s",
           TR("Chúc đại hiệp hành tẩu giang hồ thuận lợi!", "Safe travels across the Land!"));
}

void ui_toast(uint32_t col, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(g_ui.toast, sizeof(g_ui.toast), fmt, ap);
  va_end(ap);
  g_ui.toast_col = col;
  g_ui.toast_frames = 180;
}

static int any_dirty(void) {
  return g_admin.dirty_char || g_admin.dirty_account || g_admin.dirty_rates ||
         g_admin.dirty_events || g_admin.dirty_mail || g_admin.dirty_debug;
}

static void clamp_list(int total, int vis, int *sel, int *scroll) {
  if (total <= 0) { *sel = 0; *scroll = 0; return; }
  if (*sel < 0) *sel = 0;
  if (*sel >= total) *sel = total - 1;
  if (*sel < *scroll) *scroll = *sel;
  if (*sel >= *scroll + vis) *scroll = *sel - vis + 1;
  int max_s = total > vis ? total - vis : 0;
  if (*scroll > max_s) *scroll = max_s;
  if (*scroll < 0) *scroll = 0;
}

static void scroll_list_by(int total, int vis, int *sel, int *scroll, int rows) {
  if (total <= vis || rows == 0) return;
  int max_s = total - vis;
  *scroll += rows;
  if (*scroll < 0) *scroll = 0;
  if (*scroll > max_s) *scroll = max_s;
  if (*sel < *scroll) *sel = *scroll;
  if (*sel >= *scroll + vis) *sel = *scroll + vis - 1;
  if (*sel >= total) *sel = total - 1;
  if (*sel < 0) *sel = 0;
}

static void scrub_list_to_y(int total, int vis, int *sel, int *scroll, int ty) {
  if (total <= vis || g_sb.track_h <= 0) return;
  float frac = (float)(ty - g_sb.track_y) / (float)g_sb.track_h;
  if (frac < 0.0f) frac = 0.0f;
  if (frac > 1.0f) frac = 1.0f;
  int max_s = total - vis;
  *scroll = (int)(frac * (float)max_s + 0.5f);
  if (*scroll < 0) *scroll = 0;
  if (*scroll > max_s) *scroll = max_s;
  if (*sel < *scroll) *sel = *scroll;
  if (*sel >= *scroll + vis) *sel = *scroll + vis - 1;
}

static int filter_items(int *out_idx, int max_out) {
  int cat = g_ui.m_cat_idx;
  int cnt = 0;
  for (int i = 0; i < g_db_item_count && cnt < max_out; i++) {
    const DbItem *it = &g_db_items[i];
    if (cat == 7) {
      continue; /* Handled by filter_sets */
    } else if (cat > 0 && cat < NUM_ITEM_CATS) {
      if (!item_in_cat(it, cat)) continue;
    }
    /* Items without an icon are not real in-game items (game ignores them): hide unless searching or Pets & Gallery tab */
    if (it->icon_idx < 0 && !g_ui.m_search[0] && cat != 20) continue;
    if (g_ui.m_clan_filter >= 1 && g_ui.m_clan_filter <= 6) {
      if ((int)it->clan != g_ui.m_clan_filter) continue;
    } else if (g_ui.m_clan_filter == 7) {
      if (it->clan != 0) continue;
    }
    if (g_ui.m_gender_filter == 1) {
      if (it->gender != 1) continue;
    } else if (g_ui.m_gender_filter == 2) {
      if (it->gender != 2) continue;
    } else if (g_ui.m_gender_filter == 3) {
      if (it->gender != 3 && it->gender != 0) continue;
    }
    if (g_ui.m_search[0]) {
      char idbuf[24];
      snprintf(idbuf, sizeof(idbuf), "%d", it->id);
      if (!db_str_contains_fold(it->name, g_ui.m_search) &&
          !db_str_contains_fold(it->nick, g_ui.m_search) &&
          !db_str_contains_fold(it->sub_vi, g_ui.m_search) &&
          !db_str_contains_fold(it->set_bonus, g_ui.m_search) &&
          !(it->gender > 0 && db_str_contains_fold(db_item_gender_name(it->gender), g_ui.m_search)) &&
          !(it->clan > 0 && db_str_contains_fold(db_item_clan_name(it->clan), g_ui.m_search)) &&
          strstr(idbuf, g_ui.m_search) == NULL)
        continue;
    }
    out_idx[cnt++] = i;
  }
  return cnt;
}

static int filter_sets(int *out_idx, int max_out) {
  int cnt = 0;
  for (int i = 0; i < g_db_set_count && cnt < max_out; i++) {
    const DbSet *st = &g_db_sets[i];
    if (g_ui.m_clan_filter >= 1 && g_ui.m_clan_filter <= 6) {
      if ((int)st->clan != g_ui.m_clan_filter) continue;
    } else if (g_ui.m_clan_filter == 7) {
      if (st->clan != 0) continue;
    }
    if (g_ui.m_gender_filter == 1) {
      if (st->gender != 1) continue;
    } else if (g_ui.m_gender_filter == 2) {
      if (st->gender != 2) continue;
    } else if (g_ui.m_gender_filter == 3) {
      if (st->gender != 3 && st->gender != 0) continue;
    }
    if (g_ui.m_search[0]) {
      char idbuf[24];
      snprintf(idbuf, sizeof(idbuf), "%d", st->id);
      int hit = db_str_contains_fold(st->name, g_ui.m_search) ||
                db_str_contains_fold(st->bonuses, g_ui.m_search) ||
                strstr(idbuf, g_ui.m_search) != NULL;
      if (!hit) {
        for (int p = 0; p < st->piece_count; p++) {
          if (db_str_contains_fold(st->pieces[p].label, g_ui.m_search)) {
            hit = 1;
            break;
          }
        }
      }
      if (!hit) continue;
    }
    out_idx[cnt++] = i;
  }
  return cnt;
}

static void draw_item_icon_idx(int x, int y, int size, int icon_idx, uint8_t grp, uint32_t border_col) {
  gfx_fill_rect(x, y, size, size, C_CARD);
  int iw = 0, ih = 0;
  const uint16_t *px = (icon_idx >= 0) ? db_get_icon(icon_idx, &iw, &ih) : NULL;
  if (px && iw > 0 && ih > 0) {
    gfx_blit_rgb565(x + 2, y + 2, size - 4, size - 4, px, iw, ih);
  } else {
    uint32_t bg = COL_RGB(40, 48, 64);
    const char *tag = "?";
    switch (grp) {
      case 1:  bg = COL_RGB(88, 36, 36);  tag = "VK";  break;
      case 2:  bg = COL_RGB(38, 66, 98);  tag = "ÁO";  break;
      case 3:  bg = COL_RGB(42, 74, 86);  tag = "QN";  break;
      case 4:  bg = COL_RGB(74, 58, 92);  tag = "ĐAI"; break;
      case 5:  bg = COL_RGB(56, 68, 92);  tag = "GY";  break;
      case 6:  bg = COL_RGB(84, 66, 34);  tag = "PK";  break;
      case 7:  bg = COL_RGB(88, 52, 86);  tag = "SET"; break;
      case 8:  bg = COL_RGB(78, 44, 88);  tag = "NT";  break;
      case 9:  bg = COL_RGB(34, 78, 56);  tag = "VP";  break;
      case 10: bg = COL_RGB(62, 62, 72);  tag = "CC";  break;
    }
    gfx_fill_rect(x + 2, y + 2, size - 4, size - 4, bg);
    int tw = gfx_measure(&g_font16, tag);
    gfx_text(&g_font16, x + (size - tw) / 2, y + (size - 20) / 2, C_GOLD, tag);
  }
  gfx_stroke_rect(x, y, size, size, 1, border_col);
}

static void draw_item_icon_box(int x, int y, int size, const DbItem *db, uint32_t border_col) {
  draw_item_icon_idx(x, y, size, db ? (int)db->icon_idx : -1, db ? db->group : 0, border_col);
}

static void draw_set_detail_card(int x, int y, int w, int h, const DbSet *st, int can_add) {
  gfx_fill_rect(x, y, w, h, C_CARD);
  gfx_stroke_rect(x, y, w, h, 1, C_BORDER);
  if (!st) {
    gfx_text(&g_font20, x + 20, y + 30, C_MUTED,
             TR("Chọn một Set để xem món & cộng hưởng.", "Select a Gear Set to inspect pieces & bonuses."));
    return;
  }
  int pw = 0, ph = 0;
  const uint16_t *prev = db_get_set_preview(st->id, &pw, &ph);
  uint32_t ncol = st->color ? st->color : C_GOLD;
  uint32_t bcol = st->color ? st->color : C_GOLD_DIM;
  int cy;
  if (prev) {
    draw_item_icon_idx(x + 14, y + 14, 72, (int)st->icon_idx, 7, bcol);
    int tx = x + 96, tw = w - 110;
    int ny = gfx_text_wrap(&g_font20, tx, y + 12, tw, 2, ncol, st->name);
    char meta[128];
    snprintf(meta, sizeof(meta), "Set #%d  •  %d %s  •  Lv.%d",
             st->id, st->piece_count, TR("món", "pcs"), st->req_level);
    gfx_text_trunc(&g_font16, tx, ny + 1, tw, C_BLUE, meta);
    char cg[64];
    snprintf(cg, sizeof(cg), "%s  |  %s", db_item_gender_name(st->gender), db_item_clan_name(st->clan));
    gfx_text_trunc(&g_font16, tx, ny + 21, tw, st->clan ? C_ORANGE : C_GREEN, cg);
    cy = y + 94;
  } else {
    draw_item_icon_idx(x + 14, y + 14, 88, (int)st->icon_idx, 7, bcol);
    int tx = x + 114, tw = w - 128;
    int ny = gfx_text_wrap(&g_font20, tx, y + 14, tw, 2, ncol, st->name);
    char meta[128];
    snprintf(meta, sizeof(meta), "Set #%d  •  %d %s  •  Lv.%d",
             st->id, st->piece_count, TR("món", "pcs"), st->req_level);
    gfx_text_trunc(&g_font16, tx, ny + 2, tw, C_BLUE, meta);
    char cg[64];
    snprintf(cg, sizeof(cg), "%s  |  %s", db_item_gender_name(st->gender), db_item_clan_name(st->clan));
    gfx_text_trunc(&g_font16, tx, ny + 24, tw, st->clan ? C_ORANGE : C_GREEN, cg);
    cy = y + 110;
  }

  gfx_fill_rect(x + 14, cy, w - 28, 1, C_BORDER);
  cy += 8;
  int bottom_limit = y + h - (can_add ? 52 : 14);
  int sw = w - 28;
  int prev_bot = 0, sw_left = sw;
  if (prev && pw > 0 && ph > 0) {
    int box_w = 144, box_h = 192;
    if (pw != 144 || ph != 192) { box_w = pw; box_h = ph; }
    if (cy + box_h + 6 > bottom_limit) {
      box_h = bottom_limit - cy - 6;
      if (box_h > 48) box_w = (box_h * pw) / ph;
      else prev = NULL;
    }
    if (prev) {
      int px = x + w - 14 - box_w;
      int py = cy;
      gfx_blit_rgb565(px, py, box_w, box_h, prev, pw, ph);
      gfx_stroke_rect(px - 1, py - 1, box_w + 2, box_h + 2, 1, bcol);
      prev_bot = py + box_h + 6;
      sw_left = px - (x + 14) - 10;
    }
  }

  int cw = (prev && cy < prev_bot) ? sw_left : sw;
  gfx_text(&g_font16, x + 14, cy, C_GOLD,
           TR("Trang bị trong Set:", "Pieces in Set:"));
  cy += 20;
  for (int i = 0; i < st->piece_count && cy + 18 < bottom_limit; i++) {
    cw = (prev && cy < prev_bot) ? sw_left : sw;
    char pbuf[112];
    snprintf(pbuf, sizeof(pbuf), "• %s", st->pieces[i].label);
    gfx_text_trunc(&g_font16, x + 14, cy, cw, C_TEXT, pbuf);
    cy += 19;
  }

  cy += 6;
  if (st->bonuses[0] && cy + 26 < bottom_limit) {
    cw = (prev && cy < prev_bot) ? sw_left : sw;
    gfx_text(&g_font16, x + 14, cy, C_GOLD,
             TR("Cộng hưởng trang bị:", "Set Resonance Bonuses:"));
    cy += 20;
    const char *p = st->bonuses;
    while (*p && cy + 18 < bottom_limit) {
      const char *sep = strstr(p, " | ");
      size_t slen = sep ? (size_t)(sep - p) : strlen(p);
      while (slen > 0 && *p == ' ') { p++; slen--; }
      if (slen > 0) {
        cw = (prev && cy < prev_bot) ? sw_left : sw;
        char bbuf[220];
        if (slen > sizeof(bbuf) - 4) slen = sizeof(bbuf) - 4;
        snprintf(bbuf, sizeof(bbuf), "%.*s", (int)slen, p);
        cy = gfx_text_wrap(&g_font16, x + 14, cy, cw, 2, C_GREEN, bbuf);
        cy += 2;
      }
      if (!sep) break;
      p = sep + 3;
    }
  }

  if (can_add) {
    int bx = x + 14, by = y + h - 44, bw = w - 28, bh = 34;
    gfx_fill_rect(bx, by, bw, bh, COL_RGB(34, 88, 52));
    gfx_stroke_rect(bx, by, bw, bh, 1, C_GREEN);
    char lbl[64];
    snprintf(lbl, sizeof(lbl), TR("[A] Thêm Trọn Bộ (%d món)", "[A] Add Full Set (%d pcs)"), st->piece_count);
    int lw = gfx_measure(&g_font20, lbl);
    gfx_text(&g_font20, bx + (bw - lw) / 2, by + 4, C_GOLD, lbl);
    add_hit(bx, by, bw, bh, 10, 3);
  }
}

static void draw_detail_kv(int x, int y, int w, const char *k, const char *v, uint32_t vcol) {
  gfx_text(&g_font16, x, y, C_MUTED, k);
  gfx_text_right(&g_font16, x + w, y, vcol, v);
}

static int admin_book_skill_id(int book_id) {
  if (book_id == 399 || (book_id >= 420 && book_id <= 425)) return 9000;
  if (book_id == 400 || (book_id >= 426 && book_id <= 431)) return 9001;
  switch (book_id) {
    case 401: return 9002;
    case 404: return 9003;
    case 484: return 9004;
    case 402: return 9005;
    case 485: return 9006;
    case 403: return 9009;
    case 405: return 9011;
    case 501: return 9014;
    case 502: return 9015;
    case 503: return 9016;
    case 504: return 9017;
    case 505: return 9018;
    case 506: return 8390;
    case 507: return 8391;
    case 508: return 8395;
    case 509: return 9020;
    case 510: return 8392;
    case 511: return 8393;
    case 512: return 8394;
    case 513: return 707;
    case 514: return 708;
    case 515: return 709;
    case 516: return 710;
    case 517: return 711;
    case 518: return 712;
    case 519: return 713;
    case 520: return 714;
    case 521: return 715;
    case 522: return 716;
    case 523: return 717;
    case 524: return 718;
    case 525: return 101;
    case 526: return 201;
    case 527: return 301;
    case 528: return 401;
    case 529: return 501;
    case 530: return 701;
    case 531: return 702;
    case 532: return 703;
    case 533: return 704;
    case 534: return 705;
    case 535: return 706;
    default:  return 0;
  }
}

static int admin_char_knows_skill(int skill_id) {
  if (skill_id <= 0 || !g_admin.char_doc) return 0;
  JsonVal *sk = json_obj_get(g_admin.char_doc, "skills");
  if (!sk || sk->type != J_ARRAY) return 0;
  for (size_t i = 0; i < sk->len; i++) {
    JsonVal *v = sk->items[i];
    if (v && v->type == J_INT && (int)v->ival == skill_id)
      return 1;
    if (v && v->type == J_DOUBLE && (int)v->dval == skill_id)
      return 1;
  }
  return 0;
}

static void admin_item_status_tag(const char *cat, int id, char *out, size_t cap) {
  out[0] = '\0';
  if (!cat || !g_admin.char_doc) return;
  int bag_cnt = 0, worn_cnt = 0, stor_cnt = 0;
  JsonVal *arr;
  arr = json_obj_get(g_admin.char_doc, "bag");
  if (arr && arr->type == J_ARRAY) {
    for (size_t i = 0; i < arr->len; i++) {
      JsonVal *it = arr->items[i];
      if (!it || it->type != J_OBJECT) continue;
      if ((int)json_obj_get_i64(it, "id", 0) == id &&
          strcmp(json_obj_get_str(it, "category", ""), cat) == 0) {
        int64_t q = json_obj_get_i64(it, "qty", 1);
        bag_cnt += (int)(q > 0 ? q : 1);
      }
    }
  }
  arr = json_obj_get(g_admin.char_doc, "worn");
  if (arr && arr->type == J_ARRAY) {
    for (size_t i = 0; i < arr->len; i++) {
      JsonVal *it = arr->items[i];
      if (!it || it->type != J_OBJECT) continue;
      if ((int)json_obj_get_i64(it, "id", 0) == id &&
          strcmp(json_obj_get_str(it, "category", ""), cat) == 0)
        worn_cnt++;
    }
  }
  if (g_admin.account_doc) {
    arr = json_obj_get(g_admin.account_doc, "storage");
    if (arr && arr->type == J_ARRAY) {
      for (size_t i = 0; i < arr->len; i++) {
        JsonVal *it = arr->items[i];
        if (!it || it->type != J_OBJECT) continue;
        if ((int)json_obj_get_i64(it, "id", 0) == id &&
            strcmp(json_obj_get_str(it, "category", ""), cat) == 0) {
          int64_t q = json_obj_get_i64(it, "qty", 1);
          stor_cnt += (int)(q > 0 ? q : 1);
        }
      }
    }
  }
  int learned = (strcmp(cat, "Book") == 0) ? admin_char_knows_skill(admin_book_skill_id(id)) : 0;
  char parts[128] = "";
  size_t pos = 0;
  if (learned && pos < sizeof(parts))
    pos += (size_t)snprintf(parts + pos, sizeof(parts) - pos, "%s%s", pos ? " • " : "", TR("Đã học", "Learned"));
  if (worn_cnt > 0 && pos < sizeof(parts))
    pos += (size_t)snprintf(parts + pos, sizeof(parts) - pos, "%s%s", pos ? " • " : "", TR("Đang mặc", "Worn"));
  if (bag_cnt > 0 && pos < sizeof(parts))
    pos += (size_t)snprintf(parts + pos, sizeof(parts) - pos, TR("%sĐã có ×%d", "%sIn bag ×%d"), pos ? " • " : "", bag_cnt);
  if (stor_cnt > 0 && pos < sizeof(parts))
    pos += (size_t)snprintf(parts + pos, sizeof(parts) - pos, TR("%sKho ×%d", "%sStorage ×%d"), pos ? " • " : "", stor_cnt);
  if (pos > 0) snprintf(out, cap, " (%s)", parts);
}

static void draw_item_detail_card(int x, int y, int w, int h, const DbItem *db,
                                  JsonVal *owned_item, int show_add_btn) {
  gfx_fill_rect(x, y, w, h, C_CARD);
  gfx_stroke_rect(x, y, w, h, 1, C_BORDER);

  if (!db) {
    if (owned_item) {
      const char *cat = json_obj_get_str(owned_item, "category", "");
      int id = (int)json_obj_get_i64(owned_item, "id", 0);
      draw_item_icon_box(x + 14, y + 14, 96, NULL, C_BORDER);
      char ttl[96];
      snprintf(ttl, sizeof(ttl), "%s #%d", cat, id);
      gfx_text(&g_font20, x + 124, y + 22, C_GOLD, ttl);
      gfx_text(&g_font16, x + 124, y + 54, C_MUTED, TR("Chưa có dữ liệu chi tiết trong ItemDB.", "No ItemDB entry found."));
    } else {
      gfx_text(&g_font20, x + 20, y + 30, C_MUTED, TR("Chọn một vật phẩm để xem chi tiết.", "Select an item to view details."));
    }
    return;
  }

  /* Check if item has a pre-rendered 2D model preview */
  int pw = 0, ph = 0;
  const uint16_t *prev = db_get_preview(db->category, db->id, &pw, &ph);
  uint32_t name_col = db->color ? db->color : C_GOLD;
  uint32_t bcol = db->color ? db->color : C_GOLD_DIM;
  char full_nm[224];
  char otag[96] = "";
  if (!owned_item) admin_item_status_tag(db->category, db->id, otag, sizeof(otag));
  if (db->nick[0]) snprintf(full_nm, sizeof(full_nm), "[%s] %s%s", db->nick, db->name, otag);
  else snprintf(full_nm, sizeof(full_nm), "%s%s", db->name, otag);
  char sub[112];
  snprintf(sub, sizeof(sub), "%s  •  #%d (%s)%s",
           db->sub_vi[0] ? db->sub_vi : db->category, db->id, db->category,
           db->is_new ? TR("  [MỚI]", "  [NEW]") : "");

  int cy;
  if (prev) {
    draw_item_icon_box(x + 14, y + 14, 72, db, bcol);
    int tx = x + 96, tw = w - 110;
    int ny = gfx_text_wrap(&g_font20, tx, y + 12, tw, 2, name_col, full_nm);
    gfx_text_trunc(&g_font16, tx, ny + 1, tw, C_BLUE, sub);
    if (db->req_level > 0) {
      char lvb[48];
      snprintf(lvb, sizeof(lvb), TR("Cấp yêu cầu: Lv.%d", "Required Lv.%d"), db->req_level);
      gfx_text(&g_font16, tx, ny + 21, C_GREEN, lvb);
    }
    cy = y + 94;
  } else {
    draw_item_icon_box(x + 14, y + 14, 96, db, bcol);
    int tx = x + 122, tw = w - 136;
    int ny = gfx_text_wrap(&g_font20, tx, y + 14, tw, 2, name_col, full_nm);
    gfx_text_trunc(&g_font16, tx, ny + 2, tw, C_BLUE, sub);
    if (db->req_level > 0) {
      char lvb[48];
      snprintf(lvb, sizeof(lvb), TR("Cấp yêu cầu: Lv.%d", "Required Lv.%d"), db->req_level);
      gfx_text(&g_font16, tx, ny + 24, C_GREEN, lvb);
    }
    cy = y + 120;
  }
  gfx_fill_rect(x + 14, cy, w - 28, 1, C_BORDER);
  cy += 8;

  /* Live owned item properties (when viewing Bag / Worn / Storage) */
  if (owned_item) {
    const char *ocat = json_obj_get_str(owned_item, "category", "");
    int is_bound = (json_obj_get_i64(owned_item, "bound", 0) != 0 ||
                    json_obj_get_bool(owned_item, "bound", 0) != 0);
    int64_t cuuthan = json_obj_get_i64(owned_item, "cuuThan", 0);
    char dbuf[48];
    format_dur_ui(owned_item, dbuf, sizeof(dbuf));
    char obuf[192];
    snprintf(obuf, sizeof(obuf),
             TR("Ô #%lld | SL:%lld | +%lld | %lld lỗ | Bền:%s%s%s",
                "Slot #%lld | Qty:%lld | +%lld | %lld sock | Dur:%s%s%s"),
             (long long)json_obj_get_i64(owned_item, "slot", 0),
             (long long)json_obj_get_i64(owned_item, "qty", 1),
             (long long)json_obj_get_i64(owned_item, "refine", 0),
             (long long)json_obj_get_i64(owned_item, "holes", 0),
             dbuf,
             cuuthan > 0 ? TR(" | CửuThần", " | 9God") : "",
             is_bound ? TR(" | [Khóa]", " | [Bound]") : "");
    gfx_text_trunc(&g_font16, x + 14, cy, w - 28, C_GREEN, obuf);
    cy += 24;
    if (strcasecmp(ocat, "CashShop") == 0) {
      gfx_text_trunc(&g_font16, x + 14, cy, w - 28, C_RED,
                     TR("! Gói KTC (CashShop) không hiện trong balo game!",
                        "! CashShop bundle does not show in game bag!"));
      cy += 20;
      gfx_text_trunc(&g_font16, x + 14, cy, w - 28, C_ORANGE,
                     TR("Hãy nhấn [A] Xóa rồi thêm Ngoại Trang (Clothes).",
                        "Press [A] to Delete, then add a Costume (Clothes)."));
      cy += 22;
    }
    gfx_fill_rect(x + 14, cy, w - 28, 1, C_BORDER);
    cy += 8;
  }

  /* Detailed equipment / accessory / outfit stats from equip_rt */
  int has_action_btn = (show_add_btn || owned_item != NULL);
  int bottom_limit = y + h - (has_action_btn ? 52 : 14);
  int sw = w - 28;
  int prev_bot = 0, sw_left = sw;
  if (prev && pw > 0 && ph > 0) {
    int box_w = 144, box_h = 192;
    if (pw != 144 || ph != 192) { box_w = pw; box_h = ph; }
    if (cy + box_h + 6 > bottom_limit) {
      box_h = bottom_limit - cy - 6;
      if (box_h > 48) box_w = (box_h * pw) / ph;
      else prev = NULL;
    }
    if (prev) {
      int px = x + w - 14 - box_w;
      int py = cy;
      gfx_blit_rgb565(px, py, box_w, box_h, prev, pw, ph);
      gfx_stroke_rect(px - 1, py - 1, box_w + 2, box_h + 2, 1, bcol);
      prev_bot = py + box_h + 6;
      sw_left = px - (x + 14) - 10;
    }
  }

  /* Combat / equipment stats */
  int has_stats = 0;
  int has_opts = (db->opts[0] != '\0');
  int row_step = has_opts ? 20 : 22;
  char v[96];
  int show_gender = (strcmp(db->category, "Clothes") == 0 || db->gender > 0);
  int show_clan   = (strcmp(db->category, "Clothes") == 0 || strcmp(db->category, "Accessory") == 0 || db->clan > 0);
  if (show_gender && show_clan) {
    snprintf(v, sizeof(v), "%s  |  %s", db_item_gender_name(db->gender), db_item_clan_name(db->clan));
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Giới tính / Phái:", "Gender / Clan:"), v,
                   (db->clan > 0) ? C_ORANGE : C_GREEN);
    cy += row_step; has_stats = 1;
  } else {
    if (show_gender) {
      uint32_t gcol = (db->gender == 1) ? C_BLUE
                    : (db->gender == 2) ? COL_RGB(240, 140, 200)
                                        : C_GREEN;
      draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Giới tính:", "Gender:"), db_item_gender_name(db->gender), gcol);
      cy += row_step; has_stats = 1;
    }
    if (show_clan) {
      uint32_t ccol = (db->clan > 0) ? C_ORANGE : C_GREEN;
      draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Môn phái:", "Clan:"), db_item_clan_name(db->clan), ccol);
      cy += row_step; has_stats = 1;
    }
  }
  if (db->phys_min > 0 || db->phys_max > 0) {
    snprintf(v, sizeof(v), "%d ~ %d", db->phys_min, db->phys_max);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Ngoại công:", "Phys Atk:"), v, C_GOLD);
    cy += row_step; has_stats = 1;
  }
  if (db->chi_min > 0 || db->chi_max > 0) {
    snprintf(v, sizeof(v), "%d ~ %d", db->chi_min, db->chi_max);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Khí công:", "Chi Atk:"), v, C_BLUE);
    cy += row_step; has_stats = 1;
  }
  if (db->def_p > 0 || db->def_p_max > 0) {
    if (db->def_p_max > db->def_p) snprintf(v, sizeof(v), "%d ~ %d", db->def_p, db->def_p_max);
    else snprintf(v, sizeof(v), "%d", db->def_p);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Phòng thủ vật lý:", "Phys Def:"), v, C_GREEN);
    cy += row_step; has_stats = 1;
  }
  if (db->def_c > 0 || db->def_c_max > 0) {
    if (db->def_c_max > db->def_c) snprintf(v, sizeof(v), "%d ~ %d", db->def_c, db->def_c_max);
    else snprintf(v, sizeof(v), "%d", db->def_c);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Phòng thủ khí công:", "Chi Def:"), v, C_GREEN);
    cy += row_step; has_stats = 1;
  }
  if (db->power > 0) {
    snprintf(v, sizeof(v), "+%d", db->power);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Lực chiến (Power):", "Power:"), v, C_ORANGE);
    cy += row_step; has_stats = 1;
  }
  if (db->sockets > 0) {
    snprintf(v, sizeof(v), TR("%d lỗ", "%d slots"), db->sockets);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Lỗ khảm ngọc:", "Socket Slots:"), v, C_TEXT);
    cy += row_step; has_stats = 1;
  }
  if (db->price_buy > 0 || db->price_sell > 0) {
    snprintf(v, sizeof(v), TR("%d / %d Bạc", "%d / %d Gold"), db->price_buy, db->price_sell);
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Giá mua / bán:", "Buy / Sell:"), v, C_MUTED);
    cy += row_step; has_stats = 1;
  }
  if (db->cash_price > 0) {
    snprintf(v, sizeof(v), "%d %s", db->cash_price, TR("Kim Long", "KimLong"));
    draw_detail_kv(x + 14, cy, (prev && cy < prev_bot) ? sw_left : sw, TR("Giá Kỳ Trân Các:", "CashShop Price:"), v, C_GOLD);
    cy += row_step; has_stats = 1;
  }
  if (has_stats) cy += 4;

  if (has_opts && cy + 24 < bottom_limit) {
    gfx_text(&g_font16, x + 14, cy, C_GOLD, TR("Chỉ số / Hiệu ứng trang bị:", "Item Stats / Effects:"));
    cy += 20;
    const char *p = db->opts;
    while (*p && cy + 18 < bottom_limit) {
      const char *sep = strstr(p, "; ");
      size_t slen = sep ? (size_t)(sep - p) : strlen(p);
      while (slen > 0 && *p == ' ') { p++; slen--; }
      if (slen > 0) {
        int cw = (prev && cy < prev_bot) ? sw_left : sw;
        char linebuf[200];
        if (slen > sizeof(linebuf) - 6) slen = sizeof(linebuf) - 6;
        snprintf(linebuf, sizeof(linebuf), "• %.*s", (int)slen, p);
        cy = gfx_text_wrap(&g_font16, x + 14, cy, cw, 2, C_GREEN, linebuf);
        cy += 2;
      }
      if (!sep) break;
      p = sep + 2;
    }
    cy += 4;
  }

  /* Set bonus section */
  if (db->is_set || db->set_bonus[0]) {
    if (cy + 40 < bottom_limit) {
      int cw = (prev && cy < prev_bot) ? sw_left : sw;
      char shdr[64];
      snprintf(shdr, sizeof(shdr), TR("Hiệu ứng Bộ Trang Bị (Set #%d):", "Set Bonus (Set #%d):"), db->set_id);
      gfx_text(&g_font16, x + 14, cy, C_GOLD, shdr);
      cy += 21;
      if (db->set_bonus[0]) {
        cw = (prev && cy < prev_bot) ? sw_left : sw;
        cy = gfx_text_wrap(&g_font16, x + 14, cy, cw, 3, C_GREEN, db->set_bonus);
        cy += 6;
      }
    }
  }

  /* Description */
  if (db->desc[0] && cy + 28 < bottom_limit) {
    int cw = (prev && cy < prev_bot) ? sw_left : sw;
    gfx_text(&g_font16, x + 14, cy, C_BLUE, TR("Mô tả:", "Description:"));
    cy += 21;
    cw = (prev && cy < prev_bot) ? sw_left : sw;
    int max_lines = (bottom_limit - cy) / ((int)g_font16.line_height + 2);
    if (max_lines > 6) max_lines = 6;
    if (max_lines >= 1)
      cy = gfx_text_wrap(&g_font16, x + 14, cy, cw, max_lines, C_TEXT, db->desc);
    cy += 4;
  }

  if (!prev && (strcmp(db->category, "Clothes") == 0 || strcmp(db->category, "Weapon") == 0) &&
      cy + 24 < bottom_limit) {
    gfx_text_wrap(&g_font16, x + 14, cy + 4, sw, 2, C_MUTED,
                  TR("(Vật phẩm này không có model 3D riêng trong game)",
                     "(No dedicated 3D model in game)"));
  }

  if (show_add_btn) {
    int bx = x + 14, by = y + h - 44, bw = w - 28, bh = 34;
    gfx_fill_rect(bx, by, bw, bh, COL_RGB(34, 88, 52));
    gfx_stroke_rect(bx, by, bw, bh, 1, C_GREEN);
    const char *lbl = TR("[A] Thêm Vật Phẩm Này", "[A] Add This Item");
    int lw = gfx_measure(&g_font20, lbl);
    gfx_text(&g_font20, bx + (bw - lw) / 2, by + 4, C_GOLD, lbl);
    add_hit(bx, by, bw, bh, 10, 3);
  } else if (owned_item) {
    int bx = x + 14, by = y + h - 44, bw = w - 28, bh = 34;
    gfx_fill_rect(bx, by, bw, bh, COL_RGB(48, 66, 98));
    gfx_stroke_rect(bx, by, bw, bh, 1, C_BLUE);
    const char *lbl = TR("[A] Chỉnh Sửa / Xóa Vật Phẩm", "[A] Edit / Delete Item");
    int lw = gfx_measure(&g_font20, lbl);
    gfx_text(&g_font20, bx + (bw - lw) / 2, by + 4, C_GOLD, lbl);
    add_hit(bx, by, bw, bh, 2, g_ui.sel[TAB_ITEMS]);
  }
}

static int filter_titles(int *out_idx, int max_out) {
  int cnt = 0;
  for (int i = 0; i < g_db_title_count && cnt < max_out; i++) {
    int tc = g_db_titles[i].clan;
    if (g_ui.m_clan_filter >= 1 && g_ui.m_clan_filter <= 6) {
      if (tc != g_ui.m_clan_filter) continue;
    } else if (g_ui.m_clan_filter == 7) {
      if (tc >= 1 && tc <= 6) continue;
    }
    if (g_ui.m_search[0] && !db_str_contains_fold(g_db_titles[i].name, g_ui.m_search)) continue;
    out_idx[cnt++] = i;
  }
  return cnt;
}

static JsonVal *current_item_arr(void) {
  if (g_ui.item_subtab == 2) return json_obj_get(g_admin.account_doc, "storage");
  if (g_ui.item_subtab == 1) return json_obj_get(g_admin.char_doc, "worn");
  return json_obj_get(g_admin.char_doc, "bag");
}

static int is_valid_save_item(const JsonVal *it) {
  if (!it || it->type != J_OBJECT) return 0;
  const char *cat = json_obj_get_str(it, "category", "");
  int64_t id = json_obj_get_i64(it, "id", 0);
  int64_t qty = json_obj_get_i64(it, "qty", 1);
  return (cat[0] != '\0' && id > 0 && qty > 0);
}

static int collect_valid_items(const JsonVal *arr, int *out_idx, int max_out) {
  if (!arr || arr->type != J_ARRAY) return 0;
  int cnt = 0;
  for (size_t i = 0; i < arr->len && cnt < max_out; i++) {
    if (is_valid_save_item(arr->items[i])) out_idx[cnt++] = (int)i;
  }
  return cnt;
}

static int count_valid_items(const JsonVal *arr) {
  if (!arr || arr->type != J_ARRAY) return 0;
  int cnt = 0;
  for (size_t i = 0; i < arr->len; i++) {
    if (is_valid_save_item(arr->items[i])) cnt++;
  }
  return cnt;
}

static int current_tab_row_count(void) {
  switch (g_ui.tab) {
    case TAB_CHAR:   return g_admin.char_doc ? 24 : 0;
    case TAB_TITLES: {
      if (g_ui.title_subtab == 0) return 6;
      JsonVal *slots = g_admin.title_doc ? json_obj_get(g_admin.title_doc, "slot") : NULL;
      int cnt = 0;
      if (slots && slots->type == J_ARRAY) {
        for (size_t i = 0; i < slots->len; i++) if (slots->items[i]->ival > 0) cnt++;
      }
      return cnt;
    }
    case TAB_ITEMS:  return count_valid_items(current_item_arr());
    case TAB_SERVER: return 14;
    case TAB_ADMIN:  return (g_ui.admin_subtab == 0) ? 11 : g_admin.mail_count;
    case TAB_EVENTS: return g_admin.event_count;
    case TAB_SYSTEM: return 7 + g_admin.backup_count;
    default: return 0;
  }
}

static int find_owned_title_slots(int *out_slots, int max_out) {
  JsonVal *slots = g_admin.title_doc ? json_obj_get(g_admin.title_doc, "slot") : NULL;
  int cnt = 0;
  if (!slots || slots->type != J_ARRAY) return 0;
  for (size_t i = 0; i < slots->len && cnt < max_out; i++) {
    if (slots->items[i]->ival > 0) out_slots[cnt++] = (int)i;
  }
  return cnt;
}

/* ---- Tab Actions ---- */
static void do_char_action(int row, int delta, int is_press_a) {
  JsonVal *c = g_admin.char_doc;
  if (!c) return;
  int step = delta;
  switch (row) {
    case 0: /* Chọn / Đổi nhân vật */
      if (is_press_a) { g_ui.modal = MODAL_CHAR_SWITCH; g_ui.m_sel = 0; g_ui.m_scroll = 0; }
      break;
    case 1: /* Tên nhân vật */
      if (is_press_a) {
        char buf[64] = "";
        if (swkbd_edit_text(TR("Tên nhân vật (hỗ trợ dấu Latin)", "Character Name (Unicode supported)"),
                            json_obj_get_str(c, "name", ""), buf, sizeof(buf), 32) && buf[0]) {
          json_obj_set_str(c, "name", buf);
          g_admin.dirty_char = 1;
        }
      }
      break;
    case 2: /* Giới tính */
      if (is_press_a || delta != 0) {
        json_obj_set_bool(c, "female", !json_obj_get_bool(c, "female", 0));
        g_admin.dirty_char = 1;
      }
      break;
    case 3: /* Môn phái */
      if (is_press_a || delta != 0) {
        int cur = (int)json_obj_get_i64(c, "clan", 0);
        int nxt = (cur + (delta < 0 ? NUM_CLANS - 1 : 1)) % NUM_CLANS;
        json_obj_set_i64(c, "clan", CLAN_IDS[nxt]);
        json_obj_set_str(c, "clanName", db_clan_name(CLAN_IDS[nxt]));
        g_admin.dirty_char = 1;
      }
      break;
    case 4: { /* Chức Trách (Class Role) */
      if (is_press_a || delta != 0) {
        static const int CLASS_IDS[] = { 0, 1, 2, 3, 4, 7, 8 };
        int ncls = (int)(sizeof(CLASS_IDS) / sizeof(CLASS_IDS[0]));
        int cur = (int)json_obj_get_i64(c, "classId", 0);
        int idx = 0;
        for (int i = 0; i < ncls; i++) if (CLASS_IDS[i] == cur) { idx = i; break; }
        int nxt = (idx + (delta < 0 ? ncls - 1 : 1)) % ncls;
        json_obj_set_i64(c, "classId", CLASS_IDS[nxt]);
        g_admin.dirty_char = 1;
      }
      break;
    }
    case 5: { /* Bậc Chức Vị (Grade) */
      if (is_press_a || delta != 0) {
        int cur = (int)json_obj_get_i64(c, "grade", 0);
        int nxt = (cur + (delta < 0 ? 2 : 1)) % 3;
        json_obj_set_i64(c, "grade", nxt);
        g_admin.dirty_char = 1;
      }
      break;
    }
    case 6: { /* Cấp độ */
      int64_t v = json_obj_get_i64(c, "level", 1);
      if (is_press_a) swkbd_edit_i64(TR("Cấp độ (1..300)", "Level (1..300)"), v, 1, 300, &v);
      else v += step;
      if (v < 1) v = 1;
      if (v > 300) v = 300;
      json_obj_set_i64(c, "level", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 7: { /* EXP */
      int64_t v = json_obj_get_i64(c, "exp", 0);
      if (is_press_a) swkbd_edit_i64(TR("Kinh nghiệm (EXP)", "Experience (EXP)"), v, 0, 999999999999LL, &v);
      else v += (int64_t)step * 10000LL;
      if (v < 0) v = 0;
      json_obj_set_i64(c, "exp", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 8: { /* Bạc (Gold) */
      int64_t v = json_obj_get_i64(c, "gold", 0);
      if (is_press_a) swkbd_edit_i64(TR("Bạc (Gold)", "Silver / Gold"), v, 0, 2000000000LL, &v);
      else v += (int64_t)step * 100000LL;
      if (v < 0) v = 0;
      json_obj_set_i64(c, "gold", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 9: case 10: case 11: case 12: case 13: { /* Ngũ Khí: Str, Dex, Int, Zen, Con */
      static const char *flds[5] = { "allocStr", "allocDex", "allocInt", "allocZen", "allocCon" };
      static const char *lbls_vi[5] = { "Cân Lực (Str)", "Mẫn Tiệp (Dex)", "Trí Tuệ (Int)", "Chân Khí (Zen)", "Sinh Lực (Con)" };
      static const char *lbls_en[5] = { "Strength (Str)", "Dexterity (Dex)", "Intelligence (Int)", "Zen / Essence (Zen)", "Constitution (Con)" };
      int k = row - 9;
      int64_t v = json_obj_get_i64(c, flds[k], 8);
      if (is_press_a) swkbd_edit_i64(TR(lbls_vi[k], lbls_en[k]), v, 1, 99999, &v);
      else v += step;
      if (v < 1) v = 1;
      json_obj_set_i64(c, flds[k], v);
      g_admin.dirty_char = 1;
      break;
    }
    case 14: { /* Điểm Tiềm Năng (freePoints) */
      int64_t v = json_obj_get_i64(c, "freePoints", 0);
      if (is_press_a) swkbd_edit_i64(TR("Điểm Tiềm Năng dư", "Free Stat Points"), v, 0, 999999, &v);
      else v += step * 5;
      if (v < 0) v = 0;
      json_obj_set_i64(c, "freePoints", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 15: { /* Điểm Thành Tựu (masteryPoints) */
      int64_t v = json_obj_get_i64(c, "masteryPoints", 0);
      if (is_press_a) swkbd_edit_i64(TR("Điểm Thành Tựu", "Mastery Points"), v, 0, 999999, &v);
      else v += step * 5;
      if (v < 0) v = 0;
      json_obj_set_i64(c, "masteryPoints", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 16: { /* Sinh Mệnh & Nội Công hiện tại */
      int64_t hp = json_obj_get_i64(c, "hp", 200);
      if (is_press_a && swkbd_edit_i64(TR("Sinh mệnh hiện tại (HP)", "Current HP / MP"), hp, 1, 99999999, &hp)) {
        json_obj_set_i64(c, "hp", hp);
        json_obj_set_i64(c, "mp", hp);
        g_admin.dirty_char = 1;
      } else if (delta != 0) {
        hp += (int64_t)step * 1000;
        if (hp < 1) hp = 1;
        json_obj_set_i64(c, "hp", hp);
        g_admin.dirty_char = 1;
      }
      break;
    }
    case 17: /* Hồi phục Nội/Ngoại thương + Tẩy Độc Linh Dược */
      if (is_press_a) {
        json_obj_set_i64(c, "externalInjury", 0);
        json_obj_set_i64(c, "internalInjury", 0);
        json_obj_set_i64(c, "elixirTox", 0);
        json_obj_set_i64(c, "elixirToxAge", 0);
        g_admin.dirty_char = 1;
        ui_toast(C_GREEN, "%s", TR("Đã xóa toàn bộ Nội/Ngoại thương & Độc Linh Dược!",
                                   "Cleared all injuries & elixir toxicity!"));
      }
      break;
    case 18: { /* Cống hiến & Huyết Điểm */
      int64_t v = json_obj_get_i64(c, "bloodPoint", 0);
      if (is_press_a) swkbd_edit_i64(TR("Huyết Điểm (Blood Point)", "Blood Points"), v, 0, 999999999, &v);
      else v += (int64_t)step * 100;
      if (v < 0) v = 0;
      json_obj_set_i64(c, "bloodPoint", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 19: /* Vị trí Bản đồ (Teleport) */
      if (is_press_a) { g_ui.modal = MODAL_MAP_PICK; g_ui.m_sel = 0; g_ui.m_scroll = 0; }
      break;
    case 20: { /* Sức chứa Hành trang */
      int64_t v = json_obj_get_i64(c, "bagCapacity", 125);
      if (is_press_a) swkbd_edit_i64(TR("Số ô Hành Trang", "Bag Capacity"), v, 125, 200, &v);
      else v += step;
      if (v < 125) v = 125;
      if (v > 200) v = 200;
      json_obj_set_i64(c, "bagCapacity", v);
      g_admin.dirty_char = 1;
      break;
    }
    case 21: { /* Kim Long (Account) */
      int64_t v = json_obj_get_i64(g_admin.account_doc, "kimLong", 0);
      if (is_press_a) swkbd_edit_i64(TR("Kim Long Tài Khoản", "Account Cash (KimLong)"), v, 0, 2000000000LL, &v);
      else v += (int64_t)step * 1000;
      if (v < 0) v = 0;
      json_obj_set_i64(g_admin.account_doc, "kimLong", v);
      g_admin.dirty_account = 1;
      break;
    }
    case 22: { /* Bạc Kho & Số Ô Kho (Account) */
      int64_t v = json_obj_get_i64(g_admin.account_doc, "storageGold", 0);
      if (is_press_a) {
        if (swkbd_edit_i64(TR("Bạc Trong Kho Tài Khoản", "Account Storage Gold"), v, 0, 2000000000LL, &v)) {
          json_obj_set_i64(g_admin.account_doc, "storageGold", v);
          json_obj_set_i64(g_admin.account_doc, "storageSlots", 120);
          g_admin.dirty_account = 1;
        }
      } else {
        v += (int64_t)step * 100000LL;
        if (v < 0) v = 0;
        json_obj_set_i64(g_admin.account_doc, "storageGold", v);
        g_admin.dirty_account = 1;
      }
      break;
    }
    case 23: { /* Vải Đồ Giám (dress.fabric) */
      JsonVal *dr = json_obj_get(c, "dress");
      if (!dr || dr->type != J_OBJECT) {
        dr = json_new_object();
        json_obj_set_i64(dr, "slots", 6);
        json_obj_set(dr, "ids", json_new_array());
        json_obj_set_i64(dr, "show", -1);
        json_obj_set_i64(dr, "fabric", 0);
        json_obj_set_i64(dr, "abOpen", 0);
        JsonVal *as = json_new_array();
        JsonVal *ap = json_new_array();
        for (int k = 0; k < 5; k++) { json_arr_push(as, json_new_int(0)); json_arr_push(ap, json_new_int(0)); }
        json_obj_set(dr, "abState", as);
        json_obj_set(dr, "abStep", ap);
        json_obj_set(c, "dress", dr);
      }
      int64_t v = json_obj_get_i64(dr, "fabric", 0);
      if (is_press_a) {
        if (swkbd_edit_i64(TR("Vải Đồ Giám (0..999999)", "Dress Gallery Fabric"), v, 0, 999999, &v)) {
          json_obj_set_i64(dr, "fabric", v);
          g_admin.dirty_char = 1;
        }
      } else if (delta != 0) {
        v += (int64_t)step * 10;
        if (v < 0) v = 0;
        if (v > 999999) v = 999999;
        json_obj_set_i64(dr, "fabric", v);
        g_admin.dirty_char = 1;
      }
      break;
    }
  }
}

static void do_title_action(int row, int delta, int is_press_a) {
  if (g_ui.title_subtab == 0) {
    JsonVal *fb = g_admin.fame_doc;
    JsonVal *pk = g_admin.pk_doc;
    int step = delta;
    switch (row) {
      case 0: { /* Thiện Danh */
        int64_t v = json_obj_get_i64(fb, "fame", 0);
        if (is_press_a) swkbd_edit_i64(TR("Thiện Danh (Fame)", "Fame"), v, 0, 999999999, &v);
        else v += (int64_t)step * 10000;
        if (v < 0) v = 0;
        json_obj_set_i64(fb, "fame", v);
        g_admin.dirty_char = 1;
        break;
      }
      case 1: { /* Ác Danh */
        int64_t v = json_obj_get_i64(fb, "infamy", 0);
        if (is_press_a) swkbd_edit_i64(TR("Ác Danh (Infamy)", "Infamy"), v, 0, 999999999, &v);
        else v += (int64_t)step * 1000;
        if (v < 0) v = 0;
        json_obj_set_i64(fb, "infamy", v);
        g_admin.dirty_char = 1;
        break;
      }
      case 2: /* Rửa Sạch Ác Danh */
        if (is_press_a) {
          json_obj_set_i64(fb, "infamy", 0);
          g_admin.dirty_char = 1;
          ui_toast(C_GREEN, "%s", TR("Đã rửa sạch Ác Danh về 0!", "Cleared Infamy back to 0!"));
        }
        break;
      case 3: { /* PK Thắng */
        int64_t v = json_obj_get_i64(pk, "wins", 0);
        if (is_press_a) swkbd_edit_i64(TR("Số trận PK Thắng", "PK Wins"), v, 0, 999999, &v);
        else v += step;
        if (v < 0) v = 0;
        json_obj_set_i64(pk, "wins", v);
        g_admin.dirty_char = 1;
        break;
      }
      case 4: { /* PK Thua */
        int64_t v = json_obj_get_i64(pk, "losses", 0);
        if (is_press_a) swkbd_edit_i64(TR("Số trận PK Thua", "PK Losses"), v, 0, 999999, &v);
        else v += step;
        if (v < 0) v = 0;
        json_obj_set_i64(pk, "losses", v);
        g_admin.dirty_char = 1;
        break;
      }
      case 5: /* Tắt Cooldown Đổi Danh Hiệu + Max Thiện Danh */
        if (is_press_a && g_admin.title_doc) {
          json_obj_set_i64(g_admin.title_doc, "cooldown", 0);
          json_obj_set_i64(g_admin.title_doc, "displayCooldown", 0);
          g_admin.rates.title_no_cooldown = 1;
          g_admin.dirty_char = 1;
          g_admin.dirty_rates = 1;
          ui_toast(C_GREEN, "%s", TR("Đã xóa Cooldown đổi Danh Hiệu!", "Removed title switch cooldown!"));
        }
        break;
    }
  } else {
    int owned[256];
    int cnt = find_owned_title_slots(owned, 256);
    if (row < 0 || row >= cnt) return;
    int slot = owned[row];
    if (is_press_a) {
      json_obj_set_i64(g_admin.title_doc, "applied", slot);
      json_obj_set_i64(g_admin.title_doc, "display", slot);
      json_obj_set_i64(g_admin.title_doc, "cooldown", 0);
      json_obj_set_i64(g_admin.title_doc, "displayCooldown", 0);
      g_admin.dirty_char = 1;
      ui_toast(C_GREEN, TR("Đã kích hoạt & hiển thị danh hiệu tại slot %d!", "Activated & displayed title in slot %d!"), slot);
    } else if (delta < 0) {
      JsonVal *slots = json_obj_get(g_admin.title_doc, "slot");
      if (slots && (size_t)slot < slots->len) slots->items[slot]->ival = 0;
      if (json_obj_get_i64(g_admin.title_doc, "applied", -1) == slot)
        json_obj_set_i64(g_admin.title_doc, "applied", -1);
      if (json_obj_get_i64(g_admin.title_doc, "display", -1) == slot)
        json_obj_set_i64(g_admin.title_doc, "display", -1);
      g_admin.dirty_char = 1;
      ui_toast(C_ORANGE, TR("Đã gỡ danh hiệu khỏi slot %d!", "Removed title from slot %d!"), slot);
    }
  }
}

static void do_server_action(int row, int delta, int is_press_a) {
  AdminModRates *r = &g_admin.rates;
  int64_t iv = 0;
  switch (row) {
    case 0:
      if (is_press_a && swkbd_edit_i64(TR("EXP Quái (%)", "Monster EXP (%)"), r->monster_exp_pct, 10, 100000, &iv)) r->monster_exp_pct = (int)iv;
      else if (delta) r->monster_exp_pct += delta * 50;
      if (r->monster_exp_pct < 10) r->monster_exp_pct = 10;
      break;
    case 1:
      if (is_press_a && swkbd_edit_i64(TR("EXP Võ Công (%)", "Skill EXP (%)"), r->skill_exp_pct, 10, 100000, &iv)) r->skill_exp_pct = (int)iv;
      else if (delta) r->skill_exp_pct += delta * 50;
      if (r->skill_exp_pct < 10) r->skill_exp_pct = 10;
      break;
    case 2:
      if (is_press_a && swkbd_edit_i64(TR("Tỉ lệ Rơi Đồ (%)", "Drop Rate (%)"), r->drop_rate_pct, 10, 100000, &iv)) r->drop_rate_pct = (int)iv;
      else if (delta) r->drop_rate_pct += delta * 50;
      if (r->drop_rate_pct < 10) r->drop_rate_pct = 10;
      break;
    case 3:
      if (is_press_a && swkbd_edit_i64(TR("Tỉ lệ Rơi Bạc (%)", "Gold Drop (%)"), r->gold_drop_pct, 10, 100000, &iv)) r->gold_drop_pct = (int)iv;
      else if (delta) r->gold_drop_pct += delta * 50;
      if (r->gold_drop_pct < 10) r->gold_drop_pct = 10;
      break;
    case 4:
      if (is_press_a && swkbd_edit_i64(TR("Tỉ lệ Luyện Vũ Khí/Y Phục (%)", "Refine Success Rate (%)"), r->weapon_refine_rate_pct, 100, 10000, &iv)) r->weapon_refine_rate_pct = (int)iv;
      else if (delta) r->weapon_refine_rate_pct += delta * 100;
      if (r->weapon_refine_rate_pct < 100) r->weapon_refine_rate_pct = 100;
      if (r->weapon_refine_rate_pct > 10000) r->weapon_refine_rate_pct = 10000;
      break;
    case 5: if (is_press_a || delta) r->refine_no_break = !r->refine_no_break; break;
    case 6: if (is_press_a || delta) r->refine_no_downgrade = !r->refine_no_downgrade; break;
    case 7:
      if (is_press_a && swkbd_edit_i64(TR("Giới hạn Cấp (Level Cap)", "Level Cap"), r->level_cap, 12, 300, &iv)) r->level_cap = (int)iv;
      else if (delta) r->level_cap += delta * 12;
      if (r->level_cap < 12) r->level_cap = 12;
      if (r->level_cap > 300) r->level_cap = 300;
      break;
    case 8:
      if (is_press_a && swkbd_edit_i64("Server Phase (1..99)", r->server_phase, 1, 99, &iv)) r->server_phase = (int)iv;
      else if (delta) r->server_phase += delta;
      if (r->server_phase < 1) r->server_phase = 1;
      if (r->server_phase > 99) r->server_phase = 99;
      break;
    case 9:
      if (is_press_a && swkbd_edit_i64(TR("Tốc độ Hồi Sinh Quái (%, thấp=nhanh)", "Mob Respawn Time (%, lower=faster)"), r->mob_respawn_pct, 10, 500, &iv)) r->mob_respawn_pct = (int)iv;
      else if (delta) r->mob_respawn_pct += delta * 10;
      if (r->mob_respawn_pct < 10) r->mob_respawn_pct = 10;
      if (r->mob_respawn_pct > 500) r->mob_respawn_pct = 500;
      break;
    case 10:
      if (is_press_a && swkbd_edit_i64(TR("Thời gian Ra Boss (giây, 0=mặc định)", "Field Boss Respawn (sec, 0=default)"), r->boss_respawn_sec, 0, 3600, &iv)) r->boss_respawn_sec = (int)iv;
      else if (delta) r->boss_respawn_sec += delta * 15;
      if (r->boss_respawn_sec < 0) r->boss_respawn_sec = 0;
      if (r->boss_respawn_sec > 3600) r->boss_respawn_sec = 3600;
      break;
    case 11:
      if (is_press_a && swkbd_edit_i64(TR("Tỉ lệ Drop Boss (%)", "Boss Drop Rate (%)"), r->boss_drop_pct, 100, 10000, &iv)) r->boss_drop_pct = (int)iv;
      else if (delta) r->boss_drop_pct += delta * 100;
      if (r->boss_drop_pct < 100) r->boss_drop_pct = 100;
      break;
    case 12:
      if (is_press_a && swkbd_edit_i64(TR("Cộng thêm giây Phòng Boss", "Extra Boss Room Time (sec)"), r->boss_room_extra_sec, 0, 3600, &iv)) r->boss_room_extra_sec = (int)iv;
      else if (delta) r->boss_room_extra_sec += delta * 60;
      if (r->boss_room_extra_sec < 0) r->boss_room_extra_sec = 0;
      break;
    case 13: if (is_press_a || delta) r->boss_room_no_timeout = !r->boss_room_no_timeout; break;
  }
  g_admin.dirty_rates = 1;
}

static void do_admin_action(int row, int delta, int is_press_a) {
  if (g_ui.admin_subtab == 1) {
    if (row >= 0 && row < g_admin.mail_count && delta < 0) {
      for (int j = row; j + 1 < g_admin.mail_count; j++) g_admin.mails[j] = g_admin.mails[j + 1];
      g_admin.mail_count--;
      g_admin.dirty_mail = 1;
      ui_toast(C_ORANGE, "%s", TR("Đã xóa thư!", "Deleted mail!"));
    }
    return;
  }
  AdminModRates *r = &g_admin.rates;
  int64_t iv = 0;
  switch (row) {
    case 0: if (is_press_a || delta) r->enable_gm_panel = !r->enable_gm_panel; break;
    case 1: if (is_press_a || delta) r->gm_god_mode = !r->gm_god_mode; break;
    case 2: if (is_press_a || delta) r->gm_lock_hp_mp = !r->gm_lock_hp_mp; break;
    case 3: if (is_press_a || delta) r->gm_max_damage = !r->gm_max_damage; break;
    case 4: if (is_press_a || delta) r->gm_no_cooldown = !r->gm_no_cooldown; break;
    case 5: if (is_press_a || delta) r->title_no_cooldown = !r->title_no_cooldown; break;
    case 6: if (is_press_a || delta) r->no_elixir_tox = !r->no_elixir_tox; break;
    case 7: if (is_press_a || delta) r->auto_pickup = !r->auto_pickup; break;
    case 8:
      if (is_press_a && swkbd_edit_i64(TR("Tốc độ Di Chuyển (%)", "Move Speed (%)"), r->move_speed_pct, 50, 300, &iv)) r->move_speed_pct = (int)iv;
      else if (delta) r->move_speed_pct += delta * 10;
      if (r->move_speed_pct < 50) r->move_speed_pct = 50;
      if (r->move_speed_pct > 300) r->move_speed_pct = 300;
      break;
    case 9:
      if (delta || is_press_a) {
        r->gm_clock_speed += (delta < 0 ? -0.25f : 0.25f);
        if (r->gm_clock_speed > 5.0f) r->gm_clock_speed = 0.5f;
        if (r->gm_clock_speed < 0.25f) r->gm_clock_speed = 0.25f;
      }
      break;
    case 10: if (is_press_a || delta) r->unlock_all_privilege = !r->unlock_all_privilege; break;
  }
  g_admin.dirty_rates = 1;
}

static void do_system_action(int row, int delta, int is_press_a) {
  if (row == 0 && (is_press_a || delta)) {
    admin_toggle_lang();
    ui_toast(C_GOLD, "%s", TR("Đã chuyển sang Tiếng Việt", "Switched to English"));
    return;
  }
  if (row == 1 && is_press_a) {
    char nm[64] = "";
    admin_create_backup(nm, sizeof(nm));
    ui_toast(C_GREEN, TR("Đã tạo bản sao lưu: %s", "Backup created: %s"), nm);
    return;
  }
  if (row == 2 && is_press_a) {
    g_ui.log_count = admin_read_log_tail(g_ui.log_lines, 28);
    g_ui.modal = MODAL_LOG_VIEW;
    g_ui.m_sel = 0; g_ui.m_scroll = 0;
    return;
  }
  if (row == 3 && (is_press_a || delta)) { g_admin.debug_cfg.verbose = !g_admin.debug_cfg.verbose; g_admin.dirty_debug = 1; return; }
  if (row == 4 && (is_press_a || delta)) { g_admin.debug_cfg.trace_io = !g_admin.debug_cfg.trace_io; g_admin.dirty_debug = 1; return; }
  if (row == 5 && (is_press_a || delta)) { g_admin.debug_cfg.nxlink = !g_admin.debug_cfg.nxlink; g_admin.dirty_debug = 1; return; }
  if (row == 6 && (is_press_a || delta)) {
    g_admin.debug_cfg.fps = (g_admin.debug_cfg.fps == 60) ? 30 : 60;
    g_admin.dirty_debug = 1;
    return;
  }
  int bidx = row - 7;
  if (bidx >= 0 && bidx < g_admin.backup_count && is_press_a) {
    g_ui.modal = MODAL_CONFIRM;
    g_ui.confirm_action = 2;
    g_ui.confirm_arg = bidx;
    snprintf(g_ui.confirm_text, sizeof(g_ui.confirm_text),
             TR("Khôi phục toàn bộ save từ %s?", "Restore all saves from %s?"),
             g_admin.backups[bidx].name);
  }
}

/* ---- Modal Input Handler ---- */
static void handle_modal_input(uint64_t kdown, int tap, int sb_held, int tx, int ty, int scroll_rows) {

  if (tap) {
    for (int i = 0; i < g_hit_cnt; i++) {
      HitBox *h = &g_hits[i];
      if (tx >= h->x && tx < h->x + h->w && ty >= h->y && ty < h->y + h->h) {
        if (h->kind == 9) { g_ui.modal = MODAL_NONE; return; }
        if (h->kind == 8) {
          if (g_ui.m_sel == h->arg) kdown |= HidNpadButton_A;
          else g_ui.m_sel = h->arg;
        }
        if (h->kind == 10) {
          if (h->arg == 1) kdown |= HidNpadButton_Y;
          else if (h->arg == 2) kdown |= HidNpadButton_X;
          else if (h->arg == 3) kdown |= HidNpadButton_A;
        }
        if (h->kind == 11 && g_ui.modal == MODAL_ITEM_PICKER) {
          if (h->arg >= 0 && h->arg < NUM_ITEM_CATS) {
            g_ui.m_cat_idx = h->arg;
            g_ui.m_sel = 0;
            g_ui.m_scroll = 0;
            return;
          }
        }
        if (h->kind == 13 && (g_ui.modal == MODAL_ITEM_PICKER || g_ui.modal == MODAL_TITLE_PICKER)) {
          if (h->arg >= 0 && h->arg < NUM_CLAN_FILTERS) {
            g_ui.m_clan_filter = h->arg;
            g_ui.m_sel = 0;
            g_ui.m_scroll = 0;
            return;
          }
        }
        if (h->kind == 14 && g_ui.modal == MODAL_ITEM_PICKER) {
          if (h->arg >= 0 && h->arg < NUM_GENDER_FILTERS) {
            g_ui.m_gender_filter = h->arg;
            g_ui.m_sel = 0;
            g_ui.m_scroll = 0;
            return;
          }
        }
      }
    }
  }

  if (kdown & HidNpadButton_B) { g_ui.modal = MODAL_NONE; return; }

  if (g_ui.modal == MODAL_CHAR_SWITCH) {
    JsonVal *arr = json_obj_get(g_admin.characters_doc, "characters");
    int cnt = (arr && arr->type == J_ARRAY) ? (int)arr->len : 0;
    if (kdown & HidNpadButton_Up) g_ui.m_sel--;
    if (kdown & HidNpadButton_Down) g_ui.m_sel++;
    scroll_list_by(cnt, 10, &g_ui.m_sel, &g_ui.m_scroll, scroll_rows);
    if (sb_held) scrub_list_to_y(cnt, 10, &g_ui.m_sel, &g_ui.m_scroll, ty);
    clamp_list(cnt, 10, &g_ui.m_sel, &g_ui.m_scroll);
    if ((kdown & HidNpadButton_A) && cnt > 0) {
      admin_select_character(g_ui.m_sel);
      g_ui.modal = MODAL_NONE;
      ui_toast(C_GREEN, "%s", TR("Đã chuyển sang nhân vật đang chọn.", "Switched to selected character."));
    } else if (kdown & HidNpadButton_X) {
      char nm[64] = "";
      if (swkbd_edit_text(TR("Tên nhân vật mới (Hỗ trợ dấu Latin)", "New Character Name"),
                          TR("TiểuHiệp", "Hero"), nm, sizeof(nm), 24) && nm[0]) {
        if (admin_create_character(nm, 0, 0) == 0)
          ui_toast(C_GREEN, TR("Đã tạo nhân vật: %s", "Created character: %s"), nm);
        g_ui.modal = MODAL_NONE;
      }
    } else if ((kdown & HidNpadButton_Y) && cnt > 0) {
      char nm[64] = "";
      if (swkbd_edit_text(TR("Nhân bản nhân vật với tên mới", "Clone Character As"),
                          TR("BảnSao", "Clone"), nm, sizeof(nm), 24) && nm[0]) {
        if (admin_clone_active_character(nm) == 0)
          ui_toast(C_GREEN, TR("Đã nhân bản thành: %s", "Cloned as: %s"), nm);
        g_ui.modal = MODAL_NONE;
      }
    } else if ((kdown & HidNpadButton_Minus) && cnt > 0) {
      g_ui.modal = MODAL_CONFIRM;
      g_ui.confirm_action = 1;
      g_ui.confirm_arg = g_ui.m_sel;
      snprintf(g_ui.confirm_text, sizeof(g_ui.confirm_text), "%s",
               TR("Xóa nhân vật hiện tại?", "Delete active character?"));
    }
  } else if (g_ui.modal == MODAL_MAP_PICK) {
    if (kdown & HidNpadButton_Up) g_ui.m_sel--;
    if (kdown & HidNpadButton_Down) g_ui.m_sel++;
    scroll_list_by(g_db_map_count, 12, &g_ui.m_sel, &g_ui.m_scroll, scroll_rows);
    if (sb_held) scrub_list_to_y(g_db_map_count, 12, &g_ui.m_sel, &g_ui.m_scroll, ty);
    clamp_list(g_db_map_count, 12, &g_ui.m_sel, &g_ui.m_scroll);
    if ((kdown & HidNpadButton_A) && g_admin.char_doc && g_ui.m_sel < g_db_map_count) {
      const DbMap *m = &g_db_maps[g_ui.m_sel];
      json_obj_set_str(g_admin.char_doc, "scene", m->scene);
      json_obj_set_f64(g_admin.char_doc, "x", (double)m->x);
      json_obj_set_f64(g_admin.char_doc, "z", (double)m->z);
      json_obj_set_str(g_admin.char_doc, "respawnScene", m->scene);
      json_obj_set_str(g_admin.char_doc, "respawnName", m->name);
      g_admin.dirty_char = 1;
      g_ui.modal = MODAL_NONE;
      ui_toast(C_GREEN, TR("Đã dịch chuyển save tới: %s", "Teleported save to: %s"), m->name);
    }
  } else if (g_ui.modal == MODAL_ITEM_PICKER) {
    int is_set_tab = (g_ui.m_cat_idx == 7);
    int cap = is_set_tab ? (g_db_set_count > 0 ? g_db_set_count : 1)
                         : (g_db_item_count > 0 ? g_db_item_count : 1);
    int *matches = malloc(sizeof(int) * (size_t)cap);
    int cnt = matches ? (is_set_tab ? filter_sets(matches, cap) : filter_items(matches, cap)) : 0;
    if (kdown & (HidNpadButton_Left | HidNpadButton_L))  { g_ui.m_cat_idx = (g_ui.m_cat_idx + NUM_ITEM_CATS - 1) % NUM_ITEM_CATS; g_ui.m_sel = 0; g_ui.m_scroll = 0; }
    if (kdown & (HidNpadButton_Right | HidNpadButton_R)) { g_ui.m_cat_idx = (g_ui.m_cat_idx + 1) % NUM_ITEM_CATS; g_ui.m_sel = 0; g_ui.m_scroll = 0; }
    if (kdown & HidNpadButton_Minus) { g_ui.m_clan_filter = (g_ui.m_clan_filter + 1) % NUM_CLAN_FILTERS; g_ui.m_sel = 0; g_ui.m_scroll = 0; }
    if (kdown & HidNpadButton_Plus)  { g_ui.m_gender_filter = (g_ui.m_gender_filter + 1) % NUM_GENDER_FILTERS; g_ui.m_sel = 0; g_ui.m_scroll = 0; }
    if (kdown & HidNpadButton_Up)    g_ui.m_sel--;
    if (kdown & HidNpadButton_Down)  g_ui.m_sel++;
    if (kdown & HidNpadButton_ZL)    g_ui.m_sel -= 9;
    if (kdown & HidNpadButton_ZR)    g_ui.m_sel += 9;
    scroll_list_by(cnt, 9, &g_ui.m_sel, &g_ui.m_scroll, scroll_rows);
    if (sb_held) scrub_list_to_y(cnt, 9, &g_ui.m_sel, &g_ui.m_scroll, ty);
    clamp_list(cnt, 9, &g_ui.m_sel, &g_ui.m_scroll);
    if (kdown & HidNpadButton_X) {
      swkbd_edit_text(TR("Tìm kiếm vật phẩm (VD: kiem, huyet, bi kip)", "Search items (e.g. sword, elixir, box)"),
                      g_ui.m_search, g_ui.m_search, sizeof(g_ui.m_search), 48);
      g_ui.m_sel = 0; g_ui.m_scroll = 0;
    } else if (kdown & HidNpadButton_Y) {
      g_ui.m_search[0] = '\0'; g_ui.m_cat_idx = 0;
      g_ui.m_clan_filter = 0; g_ui.m_gender_filter = 0;
      g_ui.m_sel = 0; g_ui.m_scroll = 0;
    } else if ((kdown & HidNpadButton_A) && cnt > 0 && g_ui.m_sel < cnt) {
      if (is_set_tab) {
        const DbSet *st = &g_db_sets[matches[g_ui.m_sel]];
        if (g_ui.item_dest == PICK_FOR_BAG || g_ui.item_dest == PICK_FOR_WORN ||
            g_ui.item_dest == PICK_FOR_STORAGE) {
          int dst = (g_ui.item_dest == PICK_FOR_STORAGE) ? PICK_FOR_STORAGE : PICK_FOR_BAG;
          int arc = admin_add_set(dst, st);
          if (arc == -2) {
            ui_toast(C_ORANGE, TR("Túi đồ không đủ %d ô trống!", "Not enough free slots (need %d)!"), st->piece_count);
          } else if (arc < 0) {
            ui_toast(C_RED, "%s", TR("Không thể thêm Set này.", "Cannot add this set."));
          } else {
            g_ui.m_added_cnt += st->piece_count;
            ui_toast(C_GREEN,
                     (dst == PICK_FOR_STORAGE)
                       ? TR("Đã thêm trọn bộ vào Kho: %s (%d món) • [B] Xong", "Added full set to Storage: %s (%d pcs) • [B] Done")
                       : TR("Đã thêm trọn bộ vào Hành Trang: %s (%d món) • [B] Xong", "Added full set to Bag: %s (%d pcs) • [B] Done"),
                     st->name, st->piece_count);
          }
        } else {
          ui_toast(C_ORANGE, "%s", TR("Hãy mở Set Trang Bị từ tab Hành Trang hoặc Kho!", "Open Gear Sets from Bag or Storage tab!"));
        }
      } else {
        const DbItem *it = &g_db_items[matches[g_ui.m_sel]];
        if (g_ui.item_dest == PICK_FOR_MAIL) {
          snprintf(g_ui.mail_cat, sizeof(g_ui.mail_cat), "%s", it->category);
          g_ui.mail_item_id = it->id;
          g_ui.modal = MODAL_MAIL_COMPOSE;
        } else if (g_ui.item_dest == PICK_FOR_EVENT && g_ui.edit_idx < g_admin.event_count) {
          AdminEvent *ev = &g_admin.events[g_ui.edit_idx];
          snprintf(ev->itemCat, sizeof(ev->itemCat), "%s", it->category);
          ev->itemId = it->id;
          g_admin.dirty_events = 1;
          g_ui.modal = MODAL_EVENT_EDIT;
        } else {
          int qty = 1;
          int64_t qv = 1;
          if (strcmp(it->category, "Potion") == 0 || strcmp(it->category, "Elixir") == 0 ||
              strcmp(it->category, "Resource") == 0 || strcmp(it->category, "Socket") == 0 ||
              strcmp(it->category, "Box") == 0) {
            if (swkbd_edit_i64(TR("Số lượng thêm", "Quantity to add"), 5, 1, 9999, &qv)) qty = (int)qv;
          }
          int add_rc = admin_add_item((int)g_ui.item_dest, it->category, it->id, qty, 0);
          if (add_rc == -2) {
            ui_toast(C_ORANGE, "%s", TR("Túi đồ đã đầy! Gắn thêm balo hoặc thêm vào Kho.", "Bag is full! Equip a bag or add to Storage."));
          } else if (add_rc < 0) {
            ui_toast(C_RED, "%s", TR("Không thể thêm vật phẩm này.", "Cannot add this item."));
          } else {
            g_ui.m_added_cnt++;
            ui_toast(C_GREEN, TR("Đã thêm: %s (x%d) [+%d] • Tiếp tục chọn hoặc [B] Xong", "Added: %s (x%d) [+%d] • Keep picking or [B] Done"),
                     it->name, qty, g_ui.m_added_cnt);
          }
        }
      }
    }
    free(matches);
  } else if (g_ui.modal == MODAL_TITLE_PICKER) {
    int *matches = malloc(sizeof(int) * (size_t)(g_db_title_count > 0 ? g_db_title_count : 1));
    int cnt = matches ? filter_titles(matches, g_db_title_count) : 0;
    if (kdown & (HidNpadButton_Left | HidNpadButton_L)) {
      g_ui.m_clan_filter = (g_ui.m_clan_filter + NUM_CLAN_FILTERS - 1) % NUM_CLAN_FILTERS;
      g_ui.m_sel = 0; g_ui.m_scroll = 0;
    }
    if (kdown & (HidNpadButton_Right | HidNpadButton_R | HidNpadButton_Minus)) {
      g_ui.m_clan_filter = (g_ui.m_clan_filter + 1) % NUM_CLAN_FILTERS;
      g_ui.m_sel = 0; g_ui.m_scroll = 0;
    }
    if (kdown & HidNpadButton_Up)   g_ui.m_sel--;
    if (kdown & HidNpadButton_Down) g_ui.m_sel++;
    if (kdown & HidNpadButton_ZL)   g_ui.m_sel -= 10;
    if (kdown & HidNpadButton_ZR)   g_ui.m_sel += 10;
    scroll_list_by(cnt, 10, &g_ui.m_sel, &g_ui.m_scroll, scroll_rows);
    if (sb_held) scrub_list_to_y(cnt, 10, &g_ui.m_sel, &g_ui.m_scroll, ty);
    clamp_list(cnt, 10, &g_ui.m_sel, &g_ui.m_scroll);
    if (kdown & HidNpadButton_X) {
      swkbd_edit_text(TR("Tìm kiếm danh hiệu", "Search titles"), g_ui.m_search, g_ui.m_search, sizeof(g_ui.m_search), 48);
      g_ui.m_sel = 0; g_ui.m_scroll = 0;
    } else if (kdown & HidNpadButton_Y) {
      g_ui.m_search[0] = '\0'; g_ui.m_clan_filter = 0; g_ui.m_sel = 0; g_ui.m_scroll = 0;
    } else if ((kdown & HidNpadButton_A) && cnt > 0 && g_ui.m_sel < cnt) {
      const DbTitle *t = &g_db_titles[matches[g_ui.m_sel]];
      int slot = admin_add_title(t);
      if (slot >= 0) {
        json_obj_set_i64(g_admin.title_doc, "applied", slot);
        json_obj_set_i64(g_admin.title_doc, "display", slot);
        g_admin.dirty_char = 1;
        ui_toast(C_GREEN, TR("Đã ban & gắn danh hiệu: %s", "Granted & equipped title: %s"), t->name);
      }
      g_ui.modal = MODAL_NONE;
    }
    free(matches);
  } else if (g_ui.modal == MODAL_ITEM_EDIT) {
    JsonVal *arr = current_item_arr();
    JsonVal *it = json_arr_get(arr, (size_t)g_ui.edit_idx);
    if (!it) { g_ui.modal = MODAL_NONE; return; }
    if (kdown & HidNpadButton_Up) g_ui.m_sel--;
    if (kdown & HidNpadButton_Down) g_ui.m_sel++;
    clamp_list(8, 8, &g_ui.m_sel, &g_ui.m_scroll);
    int d = (kdown & HidNpadButton_Right) ? 1 : ((kdown & HidNpadButton_Left) ? -1 : 0);
    int a = (kdown & HidNpadButton_A) != 0;
    int64_t iv = 0;
    if (g_ui.m_sel == 0 && (d || a)) {
      iv = json_obj_get_i64(it, "qty", 1);
      if (a) swkbd_edit_i64(TR("Số lượng", "Quantity"), iv, 1, 9999, &iv); else iv += d;
      if (iv < 1) iv = 1;
      json_obj_set_i64(it, "qty", iv);
    } else if (g_ui.m_sel == 1 && (d || a)) {
      iv = json_obj_get_i64(it, "refine", 0);
      if (a) swkbd_edit_i64(TR("Cấp Cường Hóa (+0..+25)", "Refine Level (+0..+25)"), iv, 0, 25, &iv); else iv += d;
      if (iv < 0) iv = 0;
      if (iv > 25) iv = 25;
      json_obj_set_i64(it, "refine", iv);
    } else if (g_ui.m_sel == 2 && (d || a)) {
      iv = json_obj_get_i64(it, "extreme", 0);
      if (a) swkbd_edit_i64(TR("Cực Hạn / Extreme (+0..+5)", "Extreme (+0..+5)"), iv, 0, 5, &iv); else iv += d;
      if (iv < 0) iv = 0;
      if (iv > 5) iv = 5;
      json_obj_set_i64(it, "extreme", iv);
    } else if (g_ui.m_sel == 3 && (d || a)) {
      iv = json_obj_get_i64(it, "holes", 0) + (a ? 1 : d);
      if (iv < 0) iv = 0;
      if (iv > 4) iv = 4;
      json_obj_set_i64(it, "holes", iv);
    } else if (g_ui.m_sel == 4 && (d || a)) {
      int64_t dm = json_obj_get_i64(it, "durMax", 0);
      if (dm <= 100) {
        json_obj_set_i64(it, "durCur", 0);
        json_obj_set_i64(it, "durMax", 0);
      } else {
        json_obj_set_i64(it, "durCur", dm);
      }
      ui_toast(C_GREEN, "%s", TR("Đã phục hồi độ bền!", "Repaired durability to full!"));
    } else if (g_ui.m_sel == 5 && (d || a)) {
      iv = json_obj_get_i64(it, "cuuThan", 0);
      json_obj_set_i64(it, "cuuThan", iv ? 0 : 1);
    } else if (g_ui.m_sel == 6 && (d || a)) {
      int cur_b = (json_obj_get_i64(it, "bound", 0) != 0 || json_obj_get_bool(it, "bound", 0) != 0);
      json_obj_set_i64(it, "bound", cur_b ? 0 : 1);
    } else if (g_ui.m_sel == 7 && a) {
      json_arr_remove(arr, (size_t)g_ui.edit_idx);
      g_ui.modal = MODAL_NONE;
      ui_toast(C_ORANGE, "%s", TR("Đã xóa vật phẩm!", "Deleted item!"));
    }
    if (d || a) { if (g_ui.item_subtab == 2) g_admin.dirty_account = 1; else g_admin.dirty_char = 1; }
  } else if (g_ui.modal == MODAL_EVENT_EDIT) {
    if (g_ui.edit_idx < 0 || g_ui.edit_idx >= g_admin.event_count) { g_ui.modal = MODAL_NONE; return; }
    AdminEvent *ev = &g_admin.events[g_ui.edit_idx];
    if (kdown & HidNpadButton_Up) g_ui.m_sel--;
    if (kdown & HidNpadButton_Down) g_ui.m_sel++;
    clamp_list(10, 10, &g_ui.m_sel, &g_ui.m_scroll);
    int d = (kdown & HidNpadButton_Right) ? 1 : ((kdown & HidNpadButton_Left) ? -1 : 0);
    int a = (kdown & HidNpadButton_A) != 0;
    int64_t iv = 0;
    if (g_ui.m_sel == 0 && (d || a)) ev->enabled = !ev->enabled;
    else if (g_ui.m_sel == 1 && a) swkbd_edit_text(TR("Tên Sự Kiện", "Event Name"), ev->name, ev->name, sizeof(ev->name), 64);
    else if (g_ui.m_sel == 2 && (d || a)) {
      int cur = 0;
      for (int k = 0; k < NUM_EV_TYPES; k++) if (strcmp(ev->type, EV_TYPES[k]) == 0) cur = k;
      cur = (cur + (d < 0 ? NUM_EV_TYPES - 1 : 1)) % NUM_EV_TYPES;
      snprintf(ev->type, sizeof(ev->type), "%s", EV_TYPES[cur]);
    } else if (g_ui.m_sel == 3 && (d || a)) {
      iv = ev->level;
      if (a) swkbd_edit_i64(TR("Yêu cầu Level", "Required Level"), iv, 1, 300, &iv); else iv += d;
      if (iv < 1) iv = 1;
      ev->level = (int)iv;
    } else if (g_ui.m_sel == 4 && (d || a)) {
      iv = ev->gold;
      if (a) swkbd_edit_i64(TR("Thưởng Bạc", "Gold Reward"), iv, 0, 2000000000LL, &iv); else iv += (int64_t)d * 500000;
      if (iv < 0) iv = 0;
      ev->gold = iv;
    } else if (g_ui.m_sel == 5 && a) {
      g_ui.item_dest = PICK_FOR_EVENT; g_ui.m_added_cnt = 0; g_ui.m_search[0] = '\0'; g_ui.m_cat_idx = 0;
      g_ui.m_clan_filter = 0; g_ui.m_gender_filter = 0;
      g_ui.m_sel = 0; g_ui.m_scroll = 0; g_ui.modal = MODAL_ITEM_PICKER; return;
    } else if (g_ui.m_sel == 6 && (d || a)) {
      iv = ev->itemQty;
      if (a) swkbd_edit_i64(TR("Số lượng vật phẩm thưởng", "Reward Item Quantity"), iv, 1, 999, &iv); else iv += d;
      if (iv < 1) iv = 1;
      ev->itemQty = (int)iv;
    } else if (g_ui.m_sel == 7 && a) {
      swkbd_edit_text(TR("Mã Giftcode (trống = không dùng)", "Giftcode (empty = none)"), ev->coupon, ev->coupon, sizeof(ev->coupon), 24);
    } else if (g_ui.m_sel == 8 && (d || a)) {
      ev->claimed = !ev->claimed;
    } else if (g_ui.m_sel == 9 && a) {
      for (int j = g_ui.edit_idx; j + 1 < g_admin.event_count; j++) g_admin.events[j] = g_admin.events[j + 1];
      g_admin.event_count--;
      g_ui.modal = MODAL_NONE;
    }
    if (d || a) g_admin.dirty_events = 1;
  } else if (g_ui.modal == MODAL_MAIL_COMPOSE) {
    if (kdown & HidNpadButton_Up) g_ui.m_sel--;
    if (kdown & HidNpadButton_Down) g_ui.m_sel++;
    clamp_list(7, 7, &g_ui.m_sel, &g_ui.m_scroll);
    int d = (kdown & HidNpadButton_Right) ? 1 : ((kdown & HidNpadButton_Left) ? -1 : 0);
    int a = (kdown & HidNpadButton_A) != 0;
    if (g_ui.m_sel == 0 && (d || a)) g_ui.mail_to = (g_ui.mail_to == 0) ? g_admin.active_char_id : 0;
    else if (g_ui.m_sel == 1 && a) swkbd_edit_text(TR("Tiêu đề Thư", "Mail Subject"), g_ui.mail_subj, g_ui.mail_subj, sizeof(g_ui.mail_subj), 64);
    else if (g_ui.m_sel == 2 && a) swkbd_edit_text(TR("Nội dung Thư", "Mail Body"), g_ui.mail_body, g_ui.mail_body, sizeof(g_ui.mail_body), 200);
    else if (g_ui.m_sel == 3 && (d || a)) {
      int64_t iv = g_ui.mail_gold;
      if (a) swkbd_edit_i64(TR("Đính kèm Bạc", "Attach Gold"), iv, 0, 2000000000LL, &iv); else iv += (int64_t)d * 500000;
      g_ui.mail_gold = iv < 0 ? 0 : iv;
    } else if (g_ui.m_sel == 4 && a) {
      g_ui.item_dest = PICK_FOR_MAIL; g_ui.m_added_cnt = 0; g_ui.m_search[0] = '\0'; g_ui.m_cat_idx = 0;
      g_ui.m_clan_filter = 0; g_ui.m_gender_filter = 0;
      g_ui.m_sel = 0; g_ui.m_scroll = 0; g_ui.modal = MODAL_ITEM_PICKER; return;
    } else if (g_ui.m_sel == 5 && (d || a)) {
      int64_t iv = g_ui.mail_item_qty;
      if (a) swkbd_edit_i64(TR("Số lượng vật phẩm đính kèm", "Attachment Quantity"), iv, 1, 999, &iv); else iv += d;
      g_ui.mail_item_qty = (int)(iv < 1 ? 1 : iv);
    } else if (g_ui.m_sel == 6 && a) {
      admin_send_mail(g_ui.mail_to, g_ui.mail_subj, g_ui.mail_body, g_ui.mail_gold,
                      g_ui.mail_cat, g_ui.mail_item_id, g_ui.mail_item_qty);
      g_ui.modal = MODAL_NONE;
      ui_toast(C_GREEN, "%s", TR("Đã thêm thư vào Hòm Thư hệ thống!", "Added mail to System Mailbox!"));
    }
  } else if (g_ui.modal == MODAL_LOG_VIEW) {
    if (kdown & HidNpadButton_Up)   g_ui.m_scroll--;
    if (kdown & HidNpadButton_Down) g_ui.m_scroll++;
    g_ui.m_scroll += scroll_rows;
    if (sb_held) {
      int dummy_sel = g_ui.m_scroll;
      scrub_list_to_y(g_ui.log_count, 16, &dummy_sel, &g_ui.m_scroll, ty);
    }
    if (g_ui.m_scroll < 0) g_ui.m_scroll = 0;
    int max_s = g_ui.log_count > 16 ? g_ui.log_count - 16 : 0;
    if (g_ui.m_scroll > max_s) g_ui.m_scroll = max_s;
    if (kdown & HidNpadButton_A) g_ui.modal = MODAL_NONE;
  } else if (g_ui.modal == MODAL_CONFIRM) {
    if (kdown & HidNpadButton_A) {
      if (g_ui.confirm_action == 1) {
        admin_delete_active_character();
        ui_toast(C_ORANGE, "%s", TR("Đã xóa nhân vật!", "Deleted character!"));
      } else if (g_ui.confirm_action == 2) {
        admin_restore_backup(g_ui.confirm_arg);
        ui_toast(C_GREEN, "%s", TR("Đã khôi phục bản sao lưu thành công!", "Backup restored successfully!"));
      }
      g_ui.modal = MODAL_NONE;
    }
  }
}

/* ---- Main Input Handler ---- */
void ui_handle_input(uint64_t kdown, uint64_t kheld,
                     int touch_down, int sb_held, int tx, int ty,
                     int touch_scroll_rows) {
  if (g_ui.toast_frames > 0) g_ui.toast_frames--;

  if (g_ui.modal != MODAL_NONE) {
    handle_modal_input(kdown, touch_down, sb_held, tx, ty, touch_scroll_rows);
    return;
  }

  /* Process Touch Hitboxes on tap */
  if (touch_down) {
    for (int i = 0; i < g_hit_cnt; i++) {
      HitBox *h = &g_hits[i];
      if (tx >= h->x && tx < h->x + h->w && ty >= h->y && ty < h->y + h->h) {
        if (h->kind == 1) { g_ui.tab = (AdminTab)h->arg; return; }
        if (h->kind == 3) { kdown |= HidNpadButton_Plus; break; }
        if (h->kind == 4) { kdown |= HidNpadButton_ZL; break; }
        if (h->kind == 5) {
          if (g_ui.tab == TAB_TITLES) { g_ui.title_subtab = h->arg; g_ui.sel[g_ui.tab] = 0; }
          else if (g_ui.tab == TAB_ITEMS) { g_ui.item_subtab = h->arg; g_ui.sel[g_ui.tab] = 0; }
          else if (g_ui.tab == TAB_ADMIN) { g_ui.admin_subtab = h->arg; g_ui.sel[g_ui.tab] = 0; }
          return;
        }
        if (h->kind == 6) { kdown |= HidNpadButton_X; break; }
        if (h->kind == 7) { kdown |= HidNpadButton_Y; break; }
        if (h->kind == 12) {
          admin_toggle_lang();
          ui_toast(C_GOLD, "%s", TR("Đã chuyển sang Tiếng Việt", "Switched to English"));
          return;
        }
        if (h->kind == 2) {
          if (g_ui.sel[g_ui.tab] == h->arg) kdown |= HidNpadButton_A;
          else g_ui.sel[g_ui.tab] = h->arg;
          break;
        }
      }
    }
  }

  if (kdown & HidNpadButton_StickR) {
    admin_toggle_lang();
    ui_toast(C_GOLD, "%s", TR("Đã chuyển sang Tiếng Việt", "Switched to English"));
    return;
  }
  if (kdown & HidNpadButton_Plus) {
    char msg[128] = "";
    admin_save_all(msg, sizeof(msg));
    ui_toast(C_GREEN, "%s", msg);
    return;
  }
  if (kdown & HidNpadButton_L) { g_ui.tab = (AdminTab)((g_ui.tab + TAB_COUNT - 1) % TAB_COUNT); return; }
  if (kdown & HidNpadButton_R) { g_ui.tab = (AdminTab)((g_ui.tab + 1) % TAB_COUNT); return; }
  if (kdown & HidNpadButton_ZL) { g_ui.modal = MODAL_CHAR_SWITCH; g_ui.m_sel = 0; g_ui.m_scroll = 0; return; }

  int t = g_ui.tab;
  int total = current_tab_row_count();
  int vis = (t == TAB_ITEMS) ? 9 : ((t == TAB_TITLES || t == TAB_ADMIN) ? 11 : 12);

  if (kdown & HidNpadButton_Up)   g_ui.sel[t]--;
  if (kdown & HidNpadButton_Down) g_ui.sel[t]++;
  scroll_list_by(total, vis, &g_ui.sel[t], &g_ui.scroll[t], touch_scroll_rows);
  if (sb_held) scrub_list_to_y(total, vis, &g_ui.sel[t], &g_ui.scroll[t], ty);
  clamp_list(total, vis, &g_ui.sel[t], &g_ui.scroll[t]);

  int row = g_ui.sel[t];
  int mul = (kheld & HidNpadButton_ZR) ? 10 : 1;
  int delta = ((kdown & HidNpadButton_Right) ? 1 : ((kdown & HidNpadButton_Left) ? -1 : 0)) * mul;
  int is_a = (kdown & HidNpadButton_A) != 0;

  if (t == TAB_CHAR) {
    if (kdown & HidNpadButton_X) {
      g_ui.modal = MODAL_CHAR_SWITCH; g_ui.m_sel = 0; g_ui.m_scroll = 0; return;
    }
    if ((kdown & HidNpadButton_Y) && g_admin.char_doc) {
      /* Gói VIP Tân Thủ 1 Chạm */
      json_obj_set_i64(g_admin.char_doc, "level", 120);
      json_obj_set_i64(g_admin.char_doc, "gold", 50000000LL);
      json_obj_set_i64(g_admin.char_doc, "freePoints", 500);
      json_obj_set_i64(g_admin.char_doc, "masteryPoints", 200);
      json_obj_set_i64(g_admin.char_doc, "bagCapacity", 125);
      json_obj_set_i64(g_admin.account_doc, "kimLong", 500000);
      json_obj_set_i64(g_admin.account_doc, "storageSlots", 120);
      g_admin.dirty_char = 1;
      g_admin.dirty_account = 1;
      ui_toast(C_GOLD, "%s", TR("Đã bơm Gói VIP (Lv120, 50M Bạc, 500K Kim Long)!",
                                "Applied VIP Pack (Lv120, 50M Gold, 500K Cash)!"));
      return;
    }
    if (is_a || delta != 0) do_char_action(row, delta, is_a);
  } else if (t == TAB_TITLES) {
    if (kdown & HidNpadButton_Y) { g_ui.title_subtab = !g_ui.title_subtab; g_ui.sel[t] = 0; return; }
    if (kdown & HidNpadButton_X) {
      g_ui.modal = MODAL_TITLE_PICKER; g_ui.m_search[0] = '\0'; g_ui.m_clan_filter = 0;
      g_ui.m_sel = 0; g_ui.m_scroll = 0; return;
    }
    if (is_a || delta != 0) do_title_action(row, delta, is_a);
  } else if (t == TAB_ITEMS) {
    if (kdown & HidNpadButton_Y) { g_ui.item_subtab = (g_ui.item_subtab + 1) % 3; g_ui.sel[t] = 0; return; }
    if (kdown & HidNpadButton_X) {
      g_ui.item_dest = (ItemPickDest)g_ui.item_subtab;
      g_ui.m_added_cnt = 0;
      g_ui.m_search[0] = '\0'; g_ui.m_cat_idx = 0;
      g_ui.m_clan_filter = 0; g_ui.m_gender_filter = 0;
      g_ui.m_sel = 0; g_ui.m_scroll = 0;
      g_ui.modal = MODAL_ITEM_PICKER; return;
    }
    if (is_a && total > 0) {
      int idxs[512];
      int vcnt = collect_valid_items(current_item_arr(), idxs, 512);
      if (row >= 0 && row < vcnt) {
        g_ui.edit_idx = idxs[row];
        g_ui.m_sel = 0; g_ui.m_scroll = 0;
        g_ui.modal = MODAL_ITEM_EDIT;
      }
      return;
    }
  } else if (t == TAB_SERVER) {
    if (kdown & HidNpadButton_Y) {
      /* Cycle presets: 1x -> 5x -> 20x Private + Boss 30s */
      AdminModRates *r = &g_admin.rates;
      if (r->monster_exp_pct < 500) {
        r->monster_exp_pct = 500; r->skill_exp_pct = 500; r->drop_rate_pct = 300;
        r->gold_drop_pct = 300; r->weapon_refine_rate_pct = 300; r->boss_respawn_sec = 60;
        r->boss_drop_pct = 500;
        ui_toast(C_GOLD, "%s", TR("Preset: Cày Vui 5x (Drop 3x, Boss 60s)!",
                                  "Preset: Fun 5x (Drop 3x, Boss 60s)!"));
      } else if (r->monster_exp_pct < 2000) {
        r->monster_exp_pct = 2000; r->skill_exp_pct = 2000; r->drop_rate_pct = 1000;
        r->gold_drop_pct = 1000; r->weapon_refine_rate_pct = 10000;
        r->refine_no_break = 1; r->refine_no_downgrade = 1;
        r->boss_respawn_sec = 30; r->boss_drop_pct = 2000; r->boss_room_no_timeout = 1;
        ui_toast(C_GOLD, "%s", TR("Preset: Private 20x + Đập Đồ 100%% + Boss 30s!",
                                  "Preset: Private 20x + 100% Refine + Boss 30s!"));
      } else {
        r->monster_exp_pct = 100; r->skill_exp_pct = 100; r->drop_rate_pct = 100;
        r->gold_drop_pct = 100; r->weapon_refine_rate_pct = 100;
        r->refine_no_break = 0; r->refine_no_downgrade = 0;
        r->boss_respawn_sec = 0; r->boss_drop_pct = 100; r->boss_room_no_timeout = 0;
        ui_toast(C_MUTED, "%s", TR("Preset: Chuẩn Gốc 1x!", "Preset: Vanilla 1x!"));
      }
      g_admin.dirty_rates = 1;
      return;
    }
    if (is_a || delta != 0) do_server_action(row, delta, is_a);
  } else if (t == TAB_ADMIN) {
    if (kdown & HidNpadButton_Y) { g_ui.admin_subtab = !g_ui.admin_subtab; g_ui.sel[t] = 0; return; }
    if (kdown & HidNpadButton_X) {
      g_ui.modal = MODAL_MAIL_COMPOSE; g_ui.m_sel = 0; g_ui.m_scroll = 0; return;
    }
    if (is_a || delta != 0) do_admin_action(row, delta, is_a);
  } else if (t == TAB_EVENTS) {
    if (kdown & HidNpadButton_X) {
      admin_add_default_event();
      ui_toast(C_GREEN, "%s", TR("Đã thêm sự kiện mới!", "Added new event!"));
      return;
    }
    if (kdown & HidNpadButton_Y) {
      int all_on = 1;
      for (int i = 0; i < g_admin.event_count; i++) if (!g_admin.events[i].enabled) all_on = 0;
      for (int i = 0; i < g_admin.event_count; i++) {
        g_admin.events[i].enabled = all_on ? 0 : 1;
        g_admin.events[i].claimed = 0;
      }
      g_admin.dirty_events = 1;
      ui_toast(C_GOLD, "%s", all_on
        ? TR("Đã TẮT toàn bộ sự kiện!", "Disabled all events!")
        : TR("Đã BẬT & Reset toàn bộ sự kiện!", "Enabled & reset all events!"));
      return;
    }
    if (row >= 0 && row < g_admin.event_count) {
      if (delta != 0) {
        g_admin.events[row].enabled = !g_admin.events[row].enabled;
        g_admin.dirty_events = 1;
      } else if (is_a) {
        g_ui.edit_idx = row; g_ui.m_sel = 0; g_ui.m_scroll = 0;
        g_ui.modal = MODAL_EVENT_EDIT;
      }
    }
  } else if (t == TAB_SYSTEM) {
    if (is_a || delta != 0) do_system_action(row, delta, is_a);
  }
}

/* ---- Rendering ---- */
static void draw_kv_row(int idx, int y, const char *label, const char *val, uint32_t val_col, int selected) {
  int x = 28, w = SCREEN_W - 56, h = 42;
  gfx_fill_rect(x, y, w, h, selected ? C_SEL : C_CARD);
  if (selected) gfx_fill_rect(x, y, 5, h, C_GOLD);
  gfx_text_trunc(&g_font20, x + 16, y + 9, 540, selected ? C_GOLD : C_TEXT, label);
  gfx_text_right(&g_font20, x + w - 18, y + 9, val_col, val);
  add_hit(x, y, w, h, 2, idx);
}

static void draw_tab_char(void) {
  JsonVal *c = g_admin.char_doc;
  if (!c) {
    gfx_text(&g_font26, 40, 180, C_ORANGE, TR("Chưa có nhân vật nào trong saves/.", "No characters found in saves/."));
    gfx_text(&g_font20, 40, 225, C_MUTED, TR("Nhấn [ZL] hoặc [X] để Tạo Nhân Vật mới ngay!", "Press [ZL] or [X] to Create a New Character!"));
    return;
  }
  const char *labels[24] = {
    TR("Đổi / Tạo / Nhân Bản Nhân Vật", "Switch / Create / Clone Character"),
    TR("Tên Nhân Vật (hỗ trợ Unicode)", "Character Name (Unicode)"),
    TR("Giới Tính", "Gender"),
    TR("Môn Phái", "Clan"),
    TR("Chức Trách (Class Role)", "Class Role"),
    TR("Bậc Chức Vị (Grade)", "Class Grade"),
    TR("Cấp Độ (Level)", "Level"),
    TR("Kinh Nghiệm (EXP)", "Experience (EXP)"),
    TR("Bạc Trong Túi (Gold)", "Bag Silver (Gold)"),
    TR("Cân Lực (Str)", "Strength (Str)"),
    TR("Mẫn Tiệp (Dex)", "Agility (Dex)"),
    TR("Trí Tuệ (Int)", "Wisdom (Int)"),
    TR("Chân Khí (Zen)", "Essence (Zen)"),
    TR("Sinh Lực (Con)", "Constitution (Con)"),
    TR("Điểm Tiềm Năng Dư (Free Points)", "Free Stat Points"),
    TR("Điểm Thành Tựu (Mastery Points)", "Mastery Points"),
    TR("Sinh Mệnh Hiện Tại (HP / MP)", "Current Vital / Qi (HP / MP)"),
    TR("Chữa Nội/Ngoại Thương & Tẩy Độc", "Heal Injuries & Detox"),
    TR("Huyết Điểm (Blood Point)", "Blood Points"),
    TR("Dịch Chuyển Map (Scene / Vị Trí)", "Teleport Map (Scene / Pos)"),
    TR("Số Ô Hành Trang (Bag Capacity)", "Bag Capacity (Slots)"),
    TR("Kim Long Tài Khoản (Cash)", "Account Cash (Kim Long)"),
    TR("Bạc Trong Kho Tài Khoản", "Storage Silver"),
    TR("Vải Đồ Giám (Dress Fabric)", "Dress Gallery Fabric")
  };
  int vis = 12, start = g_ui.scroll[TAB_CHAR], y = 112;
  for (int i = start; i < 24 && i < start + vis; i++, y += 45) {
    char vbuf[160] = "";
    uint32_t vc = C_TEXT;
    switch (i) {
      case 0: snprintf(vbuf, sizeof(vbuf), "ID #%lld (%s)", (long long)g_admin.active_char_id, json_obj_get_str(c, "name", "")); vc = C_GOLD; break;
      case 1: snprintf(vbuf, sizeof(vbuf), "%s", json_obj_get_str(c, "name", "")); vc = C_BLUE; break;
      case 2: snprintf(vbuf, sizeof(vbuf), "%s", json_obj_get_bool(c, "female", 0) ? TR("Nữ", "Female") : TR("Nam", "Male")); break;
      case 3: { int cl = (int)json_obj_get_i64(c, "clan", 0); snprintf(vbuf, sizeof(vbuf), "%s (%d)", db_clan_name(cl), cl); vc = C_GOLD; break; }
      case 4: { int cl = (int)json_obj_get_i64(c, "clan", 0); int cid = (int)json_obj_get_i64(c, "classId", 0); snprintf(vbuf, sizeof(vbuf), "%s", db_class_name(cl, cid)); vc = cid ? C_GREEN : C_ORANGE; break; }
      case 5: { int gr = (int)json_obj_get_i64(c, "grade", 0); snprintf(vbuf, sizeof(vbuf), TR("Bậc %d", "Grade %d"), gr); vc = C_GOLD; break; }
      case 6: snprintf(vbuf, sizeof(vbuf), "Lv. %lld", (long long)json_obj_get_i64(c, "level", 1)); vc = C_GREEN; break;
      case 7: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "exp", 0)); break;
      case 8: snprintf(vbuf, sizeof(vbuf), TR("%lld lượng", "%lld Silver"), (long long)json_obj_get_i64(c, "gold", 0)); vc = C_GOLD; break;
      case 9: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "allocStr", 8)); break;
      case 10: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "allocDex", 8)); break;
      case 11: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "allocInt", 8)); break;
      case 12: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "allocZen", 8)); break;
      case 13: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "allocCon", 8)); break;
      case 14: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "freePoints", 0)); vc = C_GREEN; break;
      case 15: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "masteryPoints", 0)); vc = C_GREEN; break;
      case 16: snprintf(vbuf, sizeof(vbuf), "HP %lld / MP %lld", (long long)json_obj_get_i64(c, "hp", 0), (long long)json_obj_get_i64(c, "mp", 0)); break;
      case 17: snprintf(vbuf, sizeof(vbuf), TR("Ngoại:%lld Nội:%lld Độc:%lld [A: Tẩy]", "Ext:%lld Int:%lld Tox:%lld [A: Clear]"), (long long)json_obj_get_i64(c, "externalInjury", 0), (long long)json_obj_get_i64(c, "internalInjury", 0), (long long)json_obj_get_i64(c, "elixirTox", 0)); vc = C_GREEN; break;
      case 18: snprintf(vbuf, sizeof(vbuf), "%lld", (long long)json_obj_get_i64(c, "bloodPoint", 0)); vc = C_RED; break;
      case 19: snprintf(vbuf, sizeof(vbuf), TR("%s (%.0f, %.0f) [A: Chọn]", "%s (%.0f, %.0f) [A: Pick]"), json_obj_get_str(c, "scene", "TruongTruc_Play"), json_obj_get_f64(c, "x", 0), json_obj_get_f64(c, "z", 0)); vc = C_BLUE; break;
      case 20: snprintf(vbuf, sizeof(vbuf), TR("%lld ô", "%lld slots"), (long long)json_obj_get_i64(c, "bagCapacity", 125)); break;
      case 21: snprintf(vbuf, sizeof(vbuf), TR("%lld Kim Long", "%lld Gold Drag."), (long long)json_obj_get_i64(g_admin.account_doc, "kimLong", 0)); vc = C_GOLD; break;
      case 22: snprintf(vbuf, sizeof(vbuf), TR("%lld lượng (%lld ô)", "%lld Silver (%lld slots)"), (long long)json_obj_get_i64(g_admin.account_doc, "storageGold", 0), (long long)json_obj_get_i64(g_admin.account_doc, "storageSlots", 60)); vc = C_GOLD; break;
      case 23: {
        JsonVal *dr = json_obj_get(c, "dress");
        int64_t fab = (dr && dr->type == J_OBJECT) ? json_obj_get_i64(dr, "fabric", 0) : 0;
        snprintf(vbuf, sizeof(vbuf), TR("%lld vải", "%lld fabric"), (long long)fab);
        vc = C_GOLD;
        break;
      }
    }
    draw_kv_row(i, y, labels[i], vbuf, vc, i == g_ui.sel[TAB_CHAR]);
  }
  draw_scrollbar(SCREEN_W - 18, 112, 12 * 45 - 3, 24, 12, g_ui.scroll[TAB_CHAR]);
}

static void draw_subtab_bar(int x, int y, int n, const char **names, int active) {
  int bx = x;
  for (int i = 0; i < n; i++) {
    int bw = gfx_measure(&g_font16, names[i]) + 28;
    gfx_fill_rect(bx, y, bw, 32, (i == active) ? C_GOLD : C_CARD);
    gfx_text(&g_font16, bx + 14, y + 6, (i == active) ? C_BG : C_TEXT, names[i]);
    add_hit(bx, y, bw, 32, 5, i);
    bx += bw + 10;
  }
}

static void draw_tab_titles(void) {
  const char *subs[2] = {
    TR("Thiện Danh / Ác Danh / PK [Y]", "Fame / Infamy / PK [Y]"),
    TR("Kho Danh Hiệu Nhân Vật [Y]", "Character Titles [Y]")
  };
  draw_subtab_bar(28, 108, 2, subs, g_ui.title_subtab);
  gfx_text_right(&g_font16, SCREEN_W - 28, 114, C_GOLD,
                 TR("[X] Tìm & Ban Danh Hiệu (656 loại)", "[X] Browse & Grant Titles (656)"));

  if (g_ui.title_subtab == 0) {
    int64_t fame = json_obj_get_i64(g_admin.fame_doc, "fame", 0);
    int64_t inf  = json_obj_get_i64(g_admin.fame_doc, "infamy", 0);
    int64_t wins = json_obj_get_i64(g_admin.pk_doc, "wins", 0);
    int64_t loss = json_obj_get_i64(g_admin.pk_doc, "losses", 0);
    char b[6][128];
    snprintf(b[0], 128, "%lld  (%s)", (long long)fame, db_fame_tier_name(fame));
    snprintf(b[1], 128, "%lld  (%s)", (long long)inf, db_infamy_tier_name(inf));
    snprintf(b[2], 128, "%s", TR("[Nhấn A để đưa Ác Danh về 0]", "[Press A to clear Infamy]"));
    snprintf(b[3], 128, TR("%lld trận", "%lld matches"), (long long)wins);
    snprintf(b[4], 128, TR("%lld trận", "%lld matches"), (long long)loss);
    snprintf(b[5], 128, TR("%s [A: Xóa ngay]", "%s [A: Clear]"),
             g_admin.rates.title_no_cooldown ? TR("ĐANG TẮT COOLDOWN", "COOLDOWN OFF") : TR("Mặc định", "Default"));
    const char *ls[6] = {
      TR("Thiện Danh (Fame)", "Fame"),
      TR("Ác Danh (Infamy)", "Infamy"),
      TR("Rửa Sạch Ác Danh", "Clear Infamy"),
      TR("PK Thắng (Wins)", "PK Wins"),
      TR("PK Thua (Losses)", "PK Losses"),
      TR("Xóa Cooldown Đổi Danh Hiệu", "Clear Title Cooldown")
    };
    uint32_t cols[6] = { C_GREEN, C_RED, C_BLUE, C_GOLD, C_MUTED, C_GREEN };
    for (int i = 0; i < 6; i++)
      draw_kv_row(i, 152 + i * 45, ls[i], b[i], cols[i], i == g_ui.sel[TAB_TITLES]);
  } else {
    int owned[256];
    int cnt = find_owned_title_slots(owned, 256);
    int applied = (int)json_obj_get_i64(g_admin.title_doc, "applied", -1);
    int display = (int)json_obj_get_i64(g_admin.title_doc, "display", -1);
    JsonVal *slots = json_obj_get(g_admin.title_doc, "slot");
    if (cnt == 0) {
      gfx_text(&g_font20, 40, 180, C_MUTED,
               TR("Chưa có danh hiệu nào. Nhấn [X] để mở kho 656 danh hiệu!",
                  "No titles yet. Press [X] to browse all 656 titles!"));
      return;
    }
    int start = g_ui.scroll[TAB_TITLES], y = 152;
    for (int i = start; i < cnt && i < start + 11; i++, y += 45) {
      int sl = owned[i];
      int tid = (slots && (size_t)sl < slots->len) ? (int)slots->items[sl]->ival : 0;
      const DbTitle *dt = db_find_title(tid);
      char l[160], r[128];
      snprintf(l, sizeof(l), "[Slot %d] %s", sl, dt ? dt->name : TR("Danh Hiệu", "Title"));
      snprintf(r, sizeof(r), "%s%s %s",
               (sl == applied) ? TR("★ ĐANG KÍCH ", "★ ACTIVE ") : "",
               (sl == display) ? TR("(HIỂN THỊ)", "(SHOWN)") : "",
               TR("[A: Gắn | ◀: Xóa]", "[A: Equip | ◀: Remove]"));
      draw_kv_row(i, y, l, r, (sl == applied) ? C_GOLD : C_TEXT, i == g_ui.sel[TAB_TITLES]);
    }
    draw_scrollbar(SCREEN_W - 18, 152, 11 * 45 - 3, cnt, 11, g_ui.scroll[TAB_TITLES]);
  }
}

static void draw_tab_items(void) {
  int c_bag  = count_valid_items(g_admin.char_doc ? json_obj_get(g_admin.char_doc, "bag") : NULL);
  int c_worn = count_valid_items(g_admin.char_doc ? json_obj_get(g_admin.char_doc, "worn") : NULL);
  int c_stor = count_valid_items(g_admin.account_doc ? json_obj_get(g_admin.account_doc, "storage") : NULL);
  char s0[48], s1[48], s2[48];
  snprintf(s0, sizeof(s0), TR("Hành Trang (%d)", "Bag (%d)"), c_bag);
  snprintf(s1, sizeof(s1), TR("Đang Mặc (%d)", "Worn (%d)"), c_worn);
  snprintf(s2, sizeof(s2), TR("Kho TK (%d)", "Storage (%d)"), c_stor);
  const char *subs[3] = { s0, s1, s2 };
  draw_subtab_bar(28, 108, 3, subs, g_ui.item_subtab);

  char add_hint[64];
  snprintf(add_hint, sizeof(add_hint), TR("[X] Thêm Đồ (%d món)", "[X] Add Item (%d)"), g_db_item_count);
  int abw = gfx_measure(&g_font16, add_hint) + 24;
  int abx = SCREEN_W - 28 - abw;
  gfx_fill_rect(abx, 108, abw, 32, COL_RGB(34, 88, 52));
  gfx_stroke_rect(abx, 108, abw, 32, 1, C_GREEN);
  gfx_text(&g_font16, abx + 12, 114, C_GOLD, add_hint);
  add_hit(abx, 108, abw, 32, 6, 0);

  JsonVal *arr = current_item_arr();
  int idxs[512];
  int cnt = collect_valid_items(arr, idxs, 512);
  if (cnt == 0) {
    char emp[160];
    snprintf(emp, sizeof(emp), TR("Túi hiện đang trống (0 vật phẩm). Nhấn [X] để Thêm Đồ từ Kho %d món!", "Container is empty (0 items). Press [X] to add from %d items!"), g_db_item_count);
    gfx_text(&g_font20, 40, 180, C_ORANGE, emp);
    if (g_admin.char_load_note[0])
      gfx_text_trunc(&g_font16, 40, 218, SCREEN_W - 80, C_MUTED, g_admin.char_load_note);
    return;
  }

  int lx = 28, lw = 732;
  int dx = lx + lw + 20, dw = SCREEN_W - 28 - dx;
  int start = g_ui.scroll[TAB_ITEMS], y = 152;
  for (int i = start; i < cnt && i < start + 9; i++, y += 50) {
    JsonVal *it = arr->items[idxs[i]];
    const char *cat = json_obj_get_str(it, "category", "");
    int id = (int)json_obj_get_i64(it, "id", 0);
    int slot = (int)json_obj_get_i64(it, "slot", idxs[i]);
    int qty = (int)json_obj_get_i64(it, "qty", 1);
    int ref = (int)json_obj_get_i64(it, "refine", 0);
    int holes = (int)json_obj_get_i64(it, "holes", 0);
    const DbItem *db = db_find_item(cat, id);
    int sel = (i == g_ui.sel[TAB_ITEMS]);

    gfx_fill_rect(lx, y, lw, 46, sel ? C_SEL : C_CARD);
    if (sel) gfx_fill_rect(lx, y, 4, 46, C_GOLD);
    uint32_t bcol = (db && db->color) ? db->color : (sel ? C_GOLD : C_BORDER);
    uint32_t ncol = (db && db->color) ? db->color : (sel ? C_GOLD : C_TEXT);
    draw_item_icon_box(lx + 8, y + 4, 38, db, bcol);

    char l[160], r[96];
    snprintf(l, sizeof(l), "%s", db ? db->name : cat);
    gfx_text_trunc(&g_font20, lx + 54, y + 4, lw - 210, ncol, l);
    char gtag[32] = "", ctag[32] = "";
    if (db && db->gender > 0)
      snprintf(gtag, sizeof(gtag), " • %s", db_item_gender_name(db->gender));
    if (db && db->clan > 0)
      snprintf(ctag, sizeof(ctag), " • %s", db_item_clan_name(db->clan));
    else if (db && db->group == 8)
      snprintf(ctag, sizeof(ctag), "%s", TR(" • Mọi phái", " • All Clans"));
    if (db && db->req_level > 0) {
      snprintf(l, sizeof(l), TR("Ô #%d  •  %s%s%s  •  #%d  •  Lv.%d", "Slot #%d  •  %s%s%s  •  #%d  •  Lv.%d"),
               slot, db->sub_vi[0] ? db->sub_vi : cat, gtag, ctag, id, db->req_level);
    } else {
      snprintf(l, sizeof(l), TR("Ô #%d  •  %s%s%s  •  #%d", "Slot #%d  •  %s%s%s  •  #%d"),
               slot, db && db->sub_vi[0] ? db->sub_vi : cat, gtag, ctag, id);
    }
    gfx_text_trunc(&g_font16, lx + 54, y + 26, lw - 210, C_MUTED, l);

    snprintf(r, sizeof(r), TR("SL:%d | +%d | %d lỗ", "Qty:%d | +%d | %d sl."), qty, ref, holes);
    gfx_text_right(&g_font16, lx + lw - 12, y + 14, ref > 0 ? C_GOLD : C_TEXT, r);
    add_hit(lx, y, lw, 46, 2, i);
  }

  draw_scrollbar(lx + lw + 4, 152, 9 * 50 - 4, cnt, 9, g_ui.scroll[TAB_ITEMS]);
  JsonVal *sel_it = (g_ui.sel[TAB_ITEMS] >= 0 && g_ui.sel[TAB_ITEMS] < cnt)
                      ? arr->items[idxs[g_ui.sel[TAB_ITEMS]]] : NULL;
  const DbItem *sel_db = sel_it ? db_find_item(json_obj_get_str(sel_it, "category", ""),
                                               (int)json_obj_get_i64(sel_it, "id", 0)) : NULL;
  draw_item_detail_card(dx, 152, dw, 446, sel_db, sel_it, 0);
}

static void draw_tab_server(void) {
  const AdminModRates *r = &g_admin.rates;
  const char *ls[14] = {
    TR("Tỉ Lệ EXP Đánh Quái (%)", "Monster EXP Rate (%)"),
    TR("Tỉ Lệ EXP Võ Công (%)", "Skill EXP Rate (%)"),
    TR("Tỉ Lệ Rơi Đồ (%)", "Item Drop Rate (%)"),
    TR("Tỉ Lệ Rơi Bạc (%)", "Silver Drop Rate (%)"),
    TR("Tỉ Lệ Luyện Vũ Khí / Y Phục (%)", "Refine / Upgrade Success Rate (%)"),
    TR("Chống Vỡ Khi Cường Hóa Thất Bại", "Prevent Item Break on Refine Fail"),
    TR("Chống Tụt Cấp Khi Cường Hóa Thất Bại", "Prevent Downgrade on Refine Fail"),
    TR("Giới Hạn Cấp Server (Level Cap)", "Server Level Cap"),
    TR("Server Phase (Live Gates)", "Server Phase (Live Gates)"),
    TR("Tốc Độ Hồi Sinh Quái (%, thấp = nhanh)", "Mob Respawn Interval (%, lower = faster)"),
    TR("Thời Gian Ra Boss Ngoài Map (giây, 0 = gốc)", "Field Boss Respawn (sec, 0 = default)"),
    TR("Tỉ Lệ Rơi Đồ Boss (Boss Drop %)", "Boss Drop Rate (%)"),
    TR("Cộng Thêm Thời Gian Phòng Boss (giây)", "Extra Boss Room Time (sec)"),
    TR("Phòng Boss Không Hết Giờ (Vô Hạn)", "Infinite Boss Room Timer")
  };
  int start = g_ui.scroll[TAB_SERVER], y = 112;
  for (int i = start; i < 14 && i < start + 12; i++, y += 45) {
    char v[96] = "";
    uint32_t vc = C_TEXT;
    switch (i) {
      case 0: snprintf(v, sizeof(v), "%d%% (x%.1f)", r->monster_exp_pct, r->monster_exp_pct / 100.0); vc = C_GOLD; break;
      case 1: snprintf(v, sizeof(v), "%d%% (x%.1f)", r->skill_exp_pct, r->skill_exp_pct / 100.0); vc = C_GOLD; break;
      case 2: snprintf(v, sizeof(v), "%d%% (x%.1f)", r->drop_rate_pct, r->drop_rate_pct / 100.0); vc = C_BLUE; break;
      case 3: snprintf(v, sizeof(v), "%d%% (x%.1f)", r->gold_drop_pct, r->gold_drop_pct / 100.0); vc = C_GOLD; break;
      case 4: snprintf(v, sizeof(v), "%d%%", r->weapon_refine_rate_pct); vc = C_ORANGE; break;
      case 5: snprintf(v, sizeof(v), "%s", r->refine_no_break ? TR("BẬT", "ON") : TR("TẮT", "OFF")); vc = r->refine_no_break ? C_GREEN : C_RED; break;
      case 6: snprintf(v, sizeof(v), "%s", r->refine_no_downgrade ? TR("BẬT", "ON") : TR("TẮT", "OFF")); vc = r->refine_no_downgrade ? C_GREEN : C_RED; break;
      case 7: snprintf(v, sizeof(v), "Lv.%d", r->level_cap); vc = C_GREEN; break;
      case 8: snprintf(v, sizeof(v), "Phase %d", r->server_phase); break;
      case 9: snprintf(v, sizeof(v), "%d%%", r->mob_respawn_pct); vc = C_BLUE; break;
      case 10:
        if (r->boss_respawn_sec > 0) snprintf(v, sizeof(v), TR("%d giây", "%d sec"), r->boss_respawn_sec);
        else snprintf(v, sizeof(v), "%s", TR("Mặc định (0)", "Default (0)"));
        vc = C_ORANGE;
        break;
      case 11: snprintf(v, sizeof(v), "%d%%", r->boss_drop_pct); vc = C_GOLD; break;
      case 12: snprintf(v, sizeof(v), TR("+%d giây", "+%d sec"), r->boss_room_extra_sec); vc = C_BLUE; break;
      case 13: snprintf(v, sizeof(v), "%s", r->boss_room_no_timeout ? TR("BẬT", "ON") : TR("TẮT", "OFF")); vc = r->boss_room_no_timeout ? C_GREEN : C_RED; break;
    }
    draw_kv_row(i, y, ls[i], v, vc, i == g_ui.sel[TAB_SERVER]);
  }
  draw_scrollbar(SCREEN_W - 18, 112, 12 * 45 - 3, 14, 12, g_ui.scroll[TAB_SERVER]);
}

static void draw_tab_admin(void) {
  const char *subs[2] = {
    TR("Quyền Admin & Bảng GM [Y]", "GM Powers & Panel [Y]"),
    TR("Hòm Thư Hệ Thống [Y]", "System Mailbox [Y]")
  };
  draw_subtab_bar(28, 108, 2, subs, g_ui.admin_subtab);
  gfx_text_right(&g_font16, SCREEN_W - 28, 114, C_GOLD,
                 TR("[X] Soạn & Gửi Thư Kèm Quà", "[X] Compose & Send Gift Mail"));

  if (g_ui.admin_subtab == 1) {
    if (g_admin.mail_count == 0) {
      gfx_text(&g_font20, 40, 180, C_MUTED,
               TR("Chưa có thư Admin nào. Nhấn [X] để gửi thư + quà vào Hòm Thư!",
                  "No Admin mails yet. Press [X] to send mail + gift!"));
      return;
    }
    int start = g_ui.scroll[TAB_ADMIN], y = 152;
    for (int i = start; i < g_admin.mail_count && i < start + 11; i++, y += 45) {
      const AdminMail *m = &g_admin.mails[i];
      char l[160], r[128];
      snprintf(l, sizeof(l), "#%lld %s", (long long)m->id, m->subject);
      snprintf(r, sizeof(r), TR("Tới:%s | %lld Bạc [◀: Xóa]", "To:%s | %lld Silver [◀: Del]"),
               m->toChar == 0 ? TR("Tất Cả", "All") : TR("Nhân vật", "Character"), (long long)m->gold);
      draw_kv_row(i, y, l, r, m->claimed ? C_MUTED : C_GOLD, i == g_ui.sel[TAB_ADMIN]);
    }
    draw_scrollbar(SCREEN_W - 18, 152, 11 * 45 - 3, g_admin.mail_count, 11, g_ui.scroll[TAB_ADMIN]);
    return;
  }

  const AdminModRates *r = &g_admin.rates;
  const char *ls[11] = {
    TR("Mở Khóa Bảng GM Gốc Trong Game (GmPanel Offline)", "Unlock In-Game GM Panel (Offline)"),
    TR("Bất Tử (God Mode)", "God Mode (Invincible)"),
    TR("Khóa Đầy Sinh Mệnh & Nội Công (Lock HP/MP)", "Lock Full HP & MP"),
    TR("Sát Thương Tối Đa 1 Hit (Max Damage)", "One-Hit Max Damage"),
    TR("Không Hồi Chiêu Võ Công (No Cooldown)", "No Skill Cooldown"),
    TR("Không Cooldown Đổi Danh Hiệu", "No Title Switch Cooldown"),
    TR("Không Tăng Độc Tố Linh Dược", "No Elixir Toxicity Gain"),
    TR("Tự Động Nhặt Đồ Rơi (Auto Pickup)", "Auto Pickup Drops"),
    TR("Tốc Độ Chạy Nhân Vật (%)", "Character Move Speed (%)"),
    TR("Tốc Độ Đồng Hồ Game (Time Scale)", "Game Time Scale"),
    TR("Mở Khóa Phúc Lợi / BattlePass", "Unlock All Privileges / Pass")
  };
  int start = g_ui.scroll[TAB_ADMIN], y = 152;
  for (int i = start; i < 11 && i < start + 11; i++, y += 45) {
    char v[64] = "";
    uint32_t vc = C_TEXT;
    int flag = -1;
    switch (i) {
      case 0: flag = r->enable_gm_panel; break;
      case 1: flag = r->gm_god_mode; break;
      case 2: flag = r->gm_lock_hp_mp; break;
      case 3: flag = r->gm_max_damage; break;
      case 4: flag = r->gm_no_cooldown; break;
      case 5: flag = r->title_no_cooldown; break;
      case 6: flag = r->no_elixir_tox; break;
      case 7: flag = r->auto_pickup; break;
      case 8: snprintf(v, sizeof(v), "%d%%", r->move_speed_pct); vc = C_GOLD; break;
      case 9: snprintf(v, sizeof(v), "x%.2f", r->gm_clock_speed); vc = C_BLUE; break;
      case 10: flag = r->unlock_all_privilege; break;
    }
    if (flag >= 0) {
      snprintf(v, sizeof(v), "%s", flag ? TR("BẬT", "ON") : TR("TẮT", "OFF"));
      vc = flag ? C_GREEN : C_RED;
    }
    draw_kv_row(i, y, ls[i], v, vc, i == g_ui.sel[TAB_ADMIN]);
  }
}

static void draw_tab_events(void) {
  int start = g_ui.scroll[TAB_EVENTS], y = 112;
  for (int i = start; i < g_admin.event_count && i < start + 12; i++, y += 45) {
    const AdminEvent *e = &g_admin.events[i];
    char l[160], r[128];
    snprintf(l, sizeof(l), "[%s] %s", e->enabled ? TR("MỞ", "ON") : TR("TẮT", "OFF"), e->name);
    snprintf(r, sizeof(r), TR("Lv.%d | %lld Bạc%s%s", "Lv.%d | %lld Silver%s%s"), e->level, (long long)e->gold,
             e->coupon[0] ? " | Code:" : "", e->coupon[0] ? e->coupon : "");
    draw_kv_row(i, y, l, r, e->enabled ? C_GREEN : C_RED, i == g_ui.sel[TAB_EVENTS]);
  }
  draw_scrollbar(SCREEN_W - 18, 112, 12 * 45 - 3, g_admin.event_count, 12, g_ui.scroll[TAB_EVENTS]);
}

static void draw_tab_system(void) {
  int total = 7 + g_admin.backup_count;
  int start = g_ui.scroll[TAB_SYSTEM], y = 112;
  for (int i = start; i < total && i < start + 12; i++, y += 45) {
    char l[160], r[96];
    uint32_t vc = C_TEXT;
    if (i == 0) { snprintf(l, sizeof(l), "%s", TR("Ngôn Ngữ Giao Diện (Language)", "Interface Language")); snprintf(r, sizeof(r), "%s", TR("Tiếng Việt [A/◀▶]", "English [A/◀▶]")); vc = C_GOLD; }
    else if (i == 1) { snprintf(l, sizeof(l), "%s", TR("Tạo Bản Sao Lưu Toàn Bộ Saves Ngay", "Create Full Saves Snapshot Backup Now")); snprintf(r, sizeof(r), "%s", TR("[Nhấn A]", "[Press A]")); vc = C_GOLD; }
    else if (i == 2) { snprintf(l, sizeof(l), "%s", TR("Xem 28 Dòng Cuối Nhật Ký (logs/latest.log)", "View Last 28 Log Lines (logs/latest.log)")); snprintf(r, sizeof(r), "%s", TR("[Nhấn A]", "[Press A]")); vc = C_BLUE; }
    else if (i == 3) { snprintf(l, sizeof(l), "debug.cfg: Verbose Log"); snprintf(r, sizeof(r), "%s", g_admin.debug_cfg.verbose ? TR("BẬT", "ON") : TR("TẮT", "OFF")); vc = g_admin.debug_cfg.verbose ? C_GREEN : C_RED; }
    else if (i == 4) { snprintf(l, sizeof(l), "debug.cfg: Trace File I/O"); snprintf(r, sizeof(r), "%s", g_admin.debug_cfg.trace_io ? TR("BẬT", "ON") : TR("TẮT", "OFF")); vc = g_admin.debug_cfg.trace_io ? C_GREEN : C_RED; }
    else if (i == 5) { snprintf(l, sizeof(l), "debug.cfg: nxlink Stdout"); snprintf(r, sizeof(r), "%s", g_admin.debug_cfg.nxlink ? TR("BẬT", "ON") : TR("TẮT", "OFF")); vc = g_admin.debug_cfg.nxlink ? C_GREEN : C_RED; }
    else if (i == 6) { snprintf(l, sizeof(l), "debug.cfg: Target FPS"); snprintf(r, sizeof(r), "%d FPS", g_admin.debug_cfg.fps); vc = C_GOLD; }
    else {
      int bi = i - 7;
      snprintf(l, sizeof(l), TR("Khôi Phục Snapshot: %s", "Restore Snapshot: %s"), g_admin.backups[bi].name);
      snprintf(r, sizeof(r), "%s", TR("[A: Khôi Phục]", "[A: Restore]"));
      vc = C_ORANGE;
    }
    draw_kv_row(i, y, l, r, vc, i == g_ui.sel[TAB_SYSTEM]);
  }
  draw_scrollbar(SCREEN_W - 18, 112, 12 * 45 - 3, total, 12, g_ui.scroll[TAB_SYSTEM]);
}

static void draw_modal(void) {
  g_sb.active = 0;
  gfx_blend_rect(0, 0, SCREEN_W, SCREEN_H, C_DIM_BG);
  int mx = 100, my = 70, mw = SCREEN_W - 200, mh = SCREEN_H - 140;
  if (g_ui.modal == MODAL_ITEM_PICKER) {
    mx = 24; my = 20; mw = SCREEN_W - 48; mh = SCREEN_H - 40;
  }
  gfx_fill_rect(mx, my, mw, mh, C_PANEL);
  gfx_stroke_rect(mx, my, mw, mh, 2, C_GOLD);

  /* Close X box */
  gfx_fill_rect(mx + mw - 88, my + 12, 74, 30, C_RED);
  gfx_text(&g_font16, mx + mw - 78, my + 17, C_TEXT, TR("[B] Đóng", "[B] Close"));
  add_hit(mx + mw - 88, my + 12, 74, 30, 9, 0);

  if (g_ui.modal == MODAL_CHAR_SWITCH) {
    gfx_text(&g_font26, mx + 20, my + 14, C_GOLD, TR("Quản Lý Danh Sách Nhân Vật", "Character Manager"));
    gfx_text(&g_font16, mx + 20, my + 48, C_MUTED, TR("[A] Chọn  |  [X] Tạo Mới  |  [Y] Nhân Bản  |  [-] Xóa", "[A] Select  |  [X] Create New  |  [Y] Clone  |  [-] Delete"));
    add_hit(mx + 140, my + 44, 100, 26, 10, 2);
    add_hit(mx + 250, my + 44, 110, 26, 10, 1);
    JsonVal *arr = json_obj_get(g_admin.characters_doc, "characters");
    int cnt = (arr && arr->type == J_ARRAY) ? (int)arr->len : 0;
    int y = my + 84;
    for (int i = g_ui.m_scroll; i < cnt && i < g_ui.m_scroll + 10; i++, y += 44) {
      JsonVal *cs = arr->items[i];
      int sel = (i == g_ui.m_sel);
      gfx_fill_rect(mx + 20, y, mw - 40, 38, sel ? C_SEL : C_CARD);
      char buf[160];
      int cl = (int)strtol(json_obj_get_str(cs, "clan", "0"), NULL, 10);
      snprintf(buf, sizeof(buf), "#%lld  %s  —  Lv.%lld  (%s)  [%s]",
               (long long)json_obj_get_i64(cs, "id", 0),
               json_obj_get_str(cs, "name", ""),
               (long long)json_obj_get_i64(cs, "level", 1),
               db_clan_name(cl),
               json_obj_get_str(cs, "scene", ""));
      gfx_text_trunc(&g_font20, mx + 32, y + 7, mw - 64, sel ? C_GOLD : C_TEXT, buf);
      add_hit(mx + 20, y, mw - 40, 38, 8, i);
    }
    draw_scrollbar(mx + mw - 18, my + 84, 10 * 44 - 6, cnt, 10, g_ui.m_scroll);
  } else if (g_ui.modal == MODAL_MAP_PICK) {
    gfx_text(&g_font26, mx + 20, my + 14, C_GOLD, TR("Chọn Bản Đồ Dịch Chuyển (Save Position)", "Select Teleport Map (Save Position)"));
    int y = my + 68;
    for (int i = g_ui.m_scroll; i < g_db_map_count && i < g_ui.m_scroll + 12; i++, y += 40) {
      int sel = (i == g_ui.m_sel);
      gfx_fill_rect(mx + 20, y, mw - 40, 36, sel ? C_SEL : C_CARD);
      char buf[128];
      snprintf(buf, sizeof(buf), "%s  (%s)", g_db_maps[i].name, g_db_maps[i].scene);
      gfx_text_trunc(&g_font20, mx + 32, y + 6, mw - 64, sel ? C_GOLD : C_TEXT, buf);
      add_hit(mx + 20, y, mw - 40, 36, 8, i);
    }
    draw_scrollbar(mx + mw - 18, my + 68, 12 * 40 - 4, g_db_map_count, 12, g_ui.m_scroll);
  } else if (g_ui.modal == MODAL_ITEM_PICKER) {
    int is_set_tab = (g_ui.m_cat_idx == 7);
    int cap = is_set_tab ? (g_db_set_count > 0 ? g_db_set_count : 1)
                         : (g_db_item_count > 0 ? g_db_item_count : 1);
    int *matches = malloc(sizeof(int) * (size_t)cap);
    int cnt = matches ? (is_set_tab ? filter_sets(matches, cap) : filter_items(matches, cap)) : 0;
    char hdr[224];
    if (g_ui.m_added_cnt > 0) {
      snprintf(hdr, sizeof(hdr),
               TR("Kho Vật Phẩm (%d kết quả) — <%s | %s | %s> [Đã thêm: %d]",
                  "Item Catalog (%d results) — <%s | %s | %s> [Added: %d]"),
               cnt, item_cat_name(g_ui.m_cat_idx),
               clan_filter_name(g_ui.m_clan_filter),
               gender_filter_name(g_ui.m_gender_filter),
               g_ui.m_added_cnt);
    } else {
      snprintf(hdr, sizeof(hdr),
               TR("Kho Vật Phẩm (%d kết quả) — <%s | %s | %s>",
                  "Item Catalog (%d results) — <%s | %s | %s>"),
               cnt, item_cat_name(g_ui.m_cat_idx),
               clan_filter_name(g_ui.m_clan_filter),
               gender_filter_name(g_ui.m_gender_filter));
    }
    gfx_text_trunc(&g_font20, mx + 18, my + 12, mw - 340, C_GOLD, hdr);

    char sub[224];
    snprintf(sub, sizeof(sub),
             TR("Từ khóa: \"%s\"  |  ◀▶/L/R: Loại  •  [-]: Phái  •  [+]: Giới  •  ZL/ZR: Cuộn  •  [A]: Thêm nhiều  •  [B]: Xong",
                "Query: \"%s\"  |  ◀▶/L/R: Type  •  [-]: Clan  •  [+]: Sex  •  ZL/ZR: Scroll  •  [A]: Add more  •  [B]: Done"),
             g_ui.m_search);
    gfx_text_trunc(&g_font16, mx + 18, my + 40, mw - 340, C_MUTED, sub);

    gfx_fill_rect(mx + mw - 310, my + 12, 105, 30, C_CARD);
    gfx_stroke_rect(mx + mw - 310, my + 12, 105, 30, 1, C_BLUE);
    gfx_text(&g_font16, mx + mw - 296, my + 17, C_BLUE, TR("[X] Tìm", "[X] Find"));
    add_hit(mx + mw - 310, my + 12, 105, 30, 10, 2);

    gfx_fill_rect(mx + mw - 198, my + 12, 102, 30, C_CARD);
    gfx_stroke_rect(mx + mw - 198, my + 12, 102, 30, 1, C_ORANGE);
    gfx_text(&g_font16, mx + mw - 188, my + 17, C_ORANGE, TR("[Y] Đặt lại", "[Y] Reset"));
    add_hit(mx + mw - 198, my + 12, 102, 30, 10, 1);

    /* Row 1: Category tabs */
    int tx = mx + 18, ty = my + 66;
    for (int k = 0; k < NUM_ITEM_CATS; k++) {
      const char *cname = item_cat_name(k);
      int kw = gfx_measure(&g_font16, cname) + 14;
      if (tx + kw > mx + mw - 18) { tx = mx + 18; ty += 34; }
      int act = (k == g_ui.m_cat_idx);
      gfx_fill_rect(tx, ty, kw, 28, act ? C_GOLD : C_CARD);
      gfx_stroke_rect(tx, ty, kw, 28, 1, act ? C_GOLD : C_BORDER);
      gfx_text(&g_font16, tx + 7, ty + 4, act ? C_BG : C_TEXT, cname);
      add_hit(tx, ty, kw, 28, 11, k);
      tx += kw + 6;
    }

    /* Row 2: Clan & Gender filter pills */
    int fx = mx + 18, fy = ty + 34;
    const char *clbl = TR("Phái:", "Clan:");
    gfx_text(&g_font16, fx, fy + 4, C_MUTED, clbl);
    fx += gfx_measure(&g_font16, clbl) + 8;
    for (int k = 0; k < NUM_CLAN_FILTERS; k++) {
      const char *fn = clan_filter_name(k);
      int fw = gfx_measure(&g_font16, fn) + 16;
      int act = (k == g_ui.m_clan_filter);
      gfx_fill_rect(fx, fy, fw, 28, act ? C_ORANGE : C_CARD);
      gfx_stroke_rect(fx, fy, fw, 28, 1, act ? C_ORANGE : C_BORDER);
      gfx_text(&g_font16, fx + 8, fy + 4, act ? C_BG : C_TEXT, fn);
      add_hit(fx, fy, fw, 28, 13, k);
      fx += fw + 6;
    }

    fx += 12;
    gfx_fill_rect(fx, fy + 3, 1, 22, C_BORDER);
    fx += 12;

    const char *glbl = TR("Giới:", "Sex:");
    gfx_text(&g_font16, fx, fy + 4, C_MUTED, glbl);
    fx += gfx_measure(&g_font16, glbl) + 8;
    for (int g = 0; g < NUM_GENDER_FILTERS; g++) {
      const char *gn = gender_filter_name(g);
      int gw = gfx_measure(&g_font16, gn) + 16;
      int act = (g == g_ui.m_gender_filter);
      uint32_t acol = (g == 2) ? COL_RGB(235, 130, 195) : C_BLUE;
      gfx_fill_rect(fx, fy, gw, 28, act ? acol : C_CARD);
      gfx_stroke_rect(fx, fy, gw, 28, 1, act ? acol : C_BORDER);
      gfx_text(&g_font16, fx + 8, fy + 4, act ? C_BG : C_TEXT, gn);
      add_hit(fx, fy, gw, 28, 14, g);
      fx += gw + 6;
    }

    int lx = mx + 18, ly = fy + 36, lw = 694;
    int dx = lx + lw + 18, dw = mw - 36 - lw - 18, dh = mh - (ly - my) - 14;
    int y = ly;
    if (is_set_tab) {
      for (int i = g_ui.m_scroll; i < cnt && i < g_ui.m_scroll + 9; i++, y += 54) {
        const DbSet *st = &g_db_sets[matches[i]];
        int sel = (i == g_ui.m_sel);
        uint32_t bcol = st->color ? st->color : (sel ? C_GOLD : C_BORDER);
        uint32_t ncol = st->color ? st->color : (sel ? C_GOLD : C_TEXT);
        gfx_fill_rect(lx, y, lw, 50, sel ? C_SEL : C_CARD);
        if (sel) gfx_fill_rect(lx, y, 4, 50, C_GOLD);
        draw_item_icon_idx(lx + 8, y + 3, 44, (int)st->icon_idx, 7, bcol);
        gfx_text_trunc(&g_font20, lx + 60, y + 4, lw - 74, ncol, st->name);
        char meta[192];
        snprintf(meta, sizeof(meta),
                 TR("Set #%d • %d món • Lv.%d • %s • %s",
                    "Set #%d • %d pcs • Lv.%d • %s • %s"),
                 st->id, st->piece_count, st->req_level,
                 db_item_gender_name(st->gender), db_item_clan_name(st->clan));
        gfx_text_trunc(&g_font16, lx + 60, y + 27, lw - 74, C_MUTED, meta);
        add_hit(lx, y, lw, 50, 8, i);
      }
      draw_scrollbar(lx + lw + 3, ly, 9 * 54 - 4, cnt, 9, g_ui.m_scroll);
      const DbSet *sel_st = (cnt > 0 && g_ui.m_sel >= 0 && g_ui.m_sel < cnt)
                              ? &g_db_sets[matches[g_ui.m_sel]] : NULL;
      int can_add = (sel_st != NULL && (g_ui.item_dest == PICK_FOR_BAG ||
                     g_ui.item_dest == PICK_FOR_WORN || g_ui.item_dest == PICK_FOR_STORAGE));
      draw_set_detail_card(dx, ly, dw, dh, sel_st, can_add);
    } else {
      for (int i = g_ui.m_scroll; i < cnt && i < g_ui.m_scroll + 9; i++, y += 54) {
        const DbItem *it = &g_db_items[matches[i]];
        int sel = (i == g_ui.m_sel);
        uint32_t bcol = it->color ? it->color : (sel ? C_GOLD : C_BORDER);
        uint32_t ncol = it->color ? it->color : (sel ? C_GOLD : C_TEXT);
        gfx_fill_rect(lx, y, lw, 50, sel ? C_SEL : C_CARD);
        if (sel) gfx_fill_rect(lx, y, 4, 50, C_GOLD);
        draw_item_icon_box(lx + 8, y + 3, 44, it, bcol);

        char disp_nm[240];
        char otag[96];
        admin_item_status_tag(it->category, it->id, otag, sizeof(otag));
        snprintf(disp_nm, sizeof(disp_nm), "%s%s", it->name, otag);
        gfx_text_trunc(&g_font20, lx + 60, y + 4, lw - 74, otag[0] ? C_GREEN : ncol, disp_nm);
        char meta[192] = "", gtag[32] = "", ctag[32] = "";
        if (it->gender > 0)
          snprintf(gtag, sizeof(gtag), " • %s", db_item_gender_name(it->gender));
        if (it->clan > 0)
          snprintf(ctag, sizeof(ctag), " • %s", db_item_clan_name(it->clan));
        else if (strcmp(it->category, "Clothes") == 0)
          snprintf(ctag, sizeof(ctag), "%s", TR(" • Mọi phái", " • All Clans"));
        if (it->phys_max > 0)
          snprintf(meta, sizeof(meta), TR("%s%s%s • Lv.%d • #%d • Công %d~%d", "%s%s%s • Lv.%d • #%d • ATK %d~%d"), it->sub_vi, gtag, ctag, it->req_level, it->id, it->phys_min, it->phys_max);
        else if (it->def_p > 0 || it->def_c > 0)
          snprintf(meta, sizeof(meta), TR("%s%s%s • Lv.%d • #%d • Thủ %d/%d", "%s%s%s • Lv.%d • #%d • DEF %d/%d"), it->sub_vi, gtag, ctag, it->req_level, it->id, it->def_p, it->def_c);
        else
          snprintf(meta, sizeof(meta), "%s%s%s • Lv.%d • #%d%s", it->sub_vi, gtag, ctag, it->req_level, it->id, it->is_set ? " • [SET]" : "");
        gfx_text_trunc(&g_font16, lx + 60, y + 27, lw - 74, C_MUTED, meta);
        add_hit(lx, y, lw, 50, 8, i);
      }
      draw_scrollbar(lx + lw + 3, ly, 9 * 54 - 4, cnt, 9, g_ui.m_scroll);

      const DbItem *sel_it = (cnt > 0 && g_ui.m_sel >= 0 && g_ui.m_sel < cnt)
                               ? &g_db_items[matches[g_ui.m_sel]] : NULL;
      draw_item_detail_card(dx, ly, dw, dh, sel_it, NULL, sel_it != NULL);
    }
    free(matches);
  } else if (g_ui.modal == MODAL_TITLE_PICKER) {
    int *matches = malloc(sizeof(int) * (size_t)(g_db_title_count > 0 ? g_db_title_count : 1));
    int cnt = matches ? filter_titles(matches, g_db_title_count) : 0;
    char hdr[192];
    snprintf(hdr, sizeof(hdr),
             TR("Kho Danh Hiệu (%d) — <%s> | [X] Tìm \"%s\" | [A] Ban",
                "Title Catalog (%d) — <%s> | [X] Find \"%s\" | [A] Grant"),
             cnt, clan_filter_name(g_ui.m_clan_filter), g_ui.m_search);
    gfx_text_trunc(&g_font20, mx + 20, my + 16, mw - 120, C_GOLD, hdr);

    int fx = mx + 20, fy = my + 50;
    const char *clbl = TR("Phái:", "Clan:");
    gfx_text(&g_font16, fx, fy + 4, C_MUTED, clbl);
    fx += gfx_measure(&g_font16, clbl) + 8;
    for (int k = 0; k < NUM_CLAN_FILTERS; k++) {
      const char *fn = clan_filter_name(k);
      int fw = gfx_measure(&g_font16, fn) + 16;
      int act = (k == g_ui.m_clan_filter);
      gfx_fill_rect(fx, fy, fw, 28, act ? C_ORANGE : C_CARD);
      gfx_stroke_rect(fx, fy, fw, 28, 1, act ? C_ORANGE : C_BORDER);
      gfx_text(&g_font16, fx + 8, fy + 4, act ? C_BG : C_TEXT, fn);
      add_hit(fx, fy, fw, 28, 13, k);
      fx += fw + 6;
    }

    int y = my + 88;
    for (int i = g_ui.m_scroll; i < cnt && i < g_ui.m_scroll + 10; i++, y += 44) {
      const DbTitle *t = &g_db_titles[matches[i]];
      int sel = (i == g_ui.m_sel);
      gfx_fill_rect(mx + 20, y, mw - 40, 40, sel ? C_SEL : C_CARD);
      char line[220];
      snprintf(line, sizeof(line), "#%d %s — %s", t->id, t->name, t->eff[0] ? t->eff : db_clan_name(t->clan));
      gfx_text_trunc(&g_font16, mx + 30, y + 10, mw - 60, sel ? C_GOLD : C_TEXT, line);
      add_hit(mx + 20, y, mw - 40, 40, 8, i);
    }
    draw_scrollbar(mx + mw - 18, my + 88, 10 * 44 - 4, cnt, 10, g_ui.m_scroll);
    free(matches);
  } else if (g_ui.modal == MODAL_ITEM_EDIT) {
    JsonVal *it = json_arr_get(current_item_arr(), (size_t)g_ui.edit_idx);
    const char *cat = json_obj_get_str(it, "category", "");
    int id = (int)json_obj_get_i64(it, "id", 0);
    const DbItem *db = db_find_item(cat, id);
    draw_item_icon_box(mx + 20, my + 12, 44, db, C_GOLD);
    gfx_text_trunc(&g_font26, mx + 74, my + 16, mw - 180, C_GOLD, db ? db->name : cat);
    const char *ls[8] = {
      TR("Số lượng (Qty)", "Quantity (Qty)"),
      TR("Cấp Cường Hóa (+0..+25)", "Refine Level (+0..+25)"),
      TR("Cực Hạn / Extreme (+0..+5)", "Extreme (+0..+5)"),
      TR("Số lỗ khảm (Holes)", "Socket Holes"),
      TR("Phục hồi Độ Bền", "Repair Durability"),
      TR("Cửu Thân (CuuThan)", "Nine-Spirit (CuuThan)"),
      TR("Khóa (Bound)", "Bound Status"),
      TR("XÓA VẬT PHẨM NÀY", "DELETE THIS ITEM")
    };
    char vs[8][64];
    int is_bound = (json_obj_get_i64(it, "bound", 0) != 0 || json_obj_get_bool(it, "bound", 0) != 0);
    int64_t r_lv = json_obj_get_i64(it, "refine", 0);
    int64_t e_lv = json_obj_get_i64(it, "extreme", 0);
    snprintf(vs[0], 64, "%lld", (long long)json_obj_get_i64(it, "qty", 1));
    if (e_lv > 0) snprintf(vs[1], 64, "+%lld (Tổng +%lld)", (long long)r_lv, (long long)(r_lv + e_lv));
    else          snprintf(vs[1], 64, "+%lld", (long long)r_lv);
    snprintf(vs[2], 64, "+%lld [A: Nhập]", (long long)e_lv);
    snprintf(vs[3], 64, TR("%lld lỗ", "%lld holes"), (long long)json_obj_get_i64(it, "holes", 0));
    char dbuf[48];
    format_dur_ui(it, dbuf, sizeof(dbuf));
    snprintf(vs[4], 64, TR("%s [A: Sửa]", "%s [A: Repair]"), dbuf);
    snprintf(vs[5], 64, "%lld", (long long)json_obj_get_i64(it, "cuuThan", 0));
    snprintf(vs[6], 64, "%s", is_bound ? TR("KHÓA", "BOUND") : TR("KHÔNG KHÓA", "UNBOUND"));
    snprintf(vs[7], 64, "%s", TR("[Nhấn A để Xóa]", "[Press A to Delete]"));
    for (int i = 0; i < 8; i++) {
      int y = my + 72 + i * 48;
      int sel = (i == g_ui.m_sel);
      gfx_fill_rect(mx + 20, y, mw - 40, 42, sel ? C_SEL : C_CARD);
      gfx_text(&g_font20, mx + 32, y + 9, i == 7 ? C_RED : (sel ? C_GOLD : C_TEXT), ls[i]);
      gfx_text_right(&g_font20, mx + mw - 32, y + 9, i == 7 ? C_RED : C_GOLD, vs[i]);
      add_hit(mx + 20, y, mw - 40, 42, 8, i);
    }
  } else if (g_ui.modal == MODAL_EVENT_EDIT && g_ui.edit_idx < g_admin.event_count) {
    AdminEvent *ev = &g_admin.events[g_ui.edit_idx];
    gfx_text(&g_font26, mx + 20, my + 16, C_GOLD, TR("Chỉnh Sửa Sự Kiện Server", "Edit Server Event"));
    const char *ls[10] = {
      TR("Trạng Thái Sự Kiện", "Event Status"),
      TR("Tên Sự Kiện", "Event Name"),
      TR("Loại Sự Kiện", "Event Type"),
      TR("Cấp Yêu Cầu", "Required Level"),
      TR("Thưởng Bạc", "Silver Reward"),
      TR("Vật Phẩm Thưởng", "Reward Item"),
      TR("Số Lượng Vật Phẩm", "Item Quantity"),
      "Giftcode (Coupon)",
      TR("Đã Nhận (Reset về Chưa Nhận)", "Claimed (Reset to Unclaimed)"),
      TR("XÓA SỰ KIỆN NÀY", "DELETE THIS EVENT")
    };
    char vs[10][96];
    const DbItem *db = db_find_item(ev->itemCat, ev->itemId);
    snprintf(vs[0], 96, "%s", ev->enabled ? TR("ĐANG MỞ", "ENABLED") : TR("ĐÃ TẮT", "DISABLED"));
    snprintf(vs[1], 96, "%s", ev->name);
    snprintf(vs[2], 96, "%s", ev->type);
    snprintf(vs[3], 96, "Lv.%d", ev->level);
    snprintf(vs[4], 96, TR("%lld lượng", "%lld Silver"), (long long)ev->gold);
    snprintf(vs[5], 96, "%s #%d (%s)", ev->itemCat, ev->itemId, db ? db->name : "?");
    snprintf(vs[6], 96, "x%d", ev->itemQty);
    snprintf(vs[7], 96, "%s", ev->coupon[0] ? ev->coupon : TR("(Không dùng)", "(None)"));
    snprintf(vs[8], 96, "%s", ev->claimed ? TR("ĐÃ NHẬN (A: Reset)", "CLAIMED (A: Reset)") : TR("Chưa nhận", "Unclaimed"));
    snprintf(vs[9], 96, "%s", TR("[Nhấn A để Xóa]", "[Press A to Delete]"));
    for (int i = 0; i < 10; i++) {
      int y = my + 66 + i * 48;
      int sel = (i == g_ui.m_sel);
      gfx_fill_rect(mx + 20, y, mw - 40, 42, sel ? C_SEL : C_CARD);
      gfx_text(&g_font20, mx + 32, y + 9, i == 9 ? C_RED : (sel ? C_GOLD : C_TEXT), ls[i]);
      gfx_text_right(&g_font20, mx + mw - 32, y + 9, i == 0 ? (ev->enabled ? C_GREEN : C_RED) : C_GOLD, vs[i]);
      add_hit(mx + 20, y, mw - 40, 42, 8, i);
    }
  } else if (g_ui.modal == MODAL_MAIL_COMPOSE) {
    gfx_text(&g_font26, mx + 20, my + 16, C_GOLD, TR("Soạn & Gửi Thư Admin (Kèm Quà)", "Compose Admin Mail (+ Gift)"));
    const char *ls[7] = {
      TR("Người Nhận", "Recipient"),
      TR("Tiêu Đề Thư", "Mail Subject"),
      TR("Nội Dung Thư", "Mail Body"),
      TR("Đính Kèm Bạc", "Attach Silver"),
      TR("Vật Phẩm Đính Kèm", "Attach Item"),
      TR("Số Lượng Vật Phẩm", "Item Quantity"),
      TR("GỬI THƯ NGAY", "SEND MAIL NOW")
    };
    char vs[7][96];
    const DbItem *db = g_ui.mail_item_id > 0 ? db_find_item(g_ui.mail_cat, g_ui.mail_item_id) : NULL;
    snprintf(vs[0], 96, "%s", g_ui.mail_to == 0 ? TR("Tất Cả Nhân Vật", "All Characters") : json_obj_get_str(g_admin.char_doc, "name", "Active"));
    snprintf(vs[1], 96, "%s", g_ui.mail_subj);
    snprintf(vs[2], 96, "%.36s", g_ui.mail_body);
    snprintf(vs[3], 96, TR("%lld lượng", "%lld Silver"), (long long)g_ui.mail_gold);
    snprintf(vs[4], 96, "%s", db ? db->name : TR("(Chưa chọn - Nhấn A)", "(None - Press A)"));
    snprintf(vs[5], 96, "x%d", g_ui.mail_item_qty);
    snprintf(vs[6], 96, "%s", TR("[Nhấn A để Gửi]", "[Press A to Send]"));
    for (int i = 0; i < 7; i++) {
      int y = my + 74 + i * 52;
      int sel = (i == g_ui.m_sel);
      gfx_fill_rect(mx + 20, y, mw - 40, 46, (i == 6) ? COL_RGB(28, 72, 42) : (sel ? C_SEL : C_CARD));
      gfx_text(&g_font20, mx + 32, y + 11, (i == 6) ? C_GREEN : (sel ? C_GOLD : C_TEXT), ls[i]);
      gfx_text_right(&g_font20, mx + mw - 32, y + 11, C_GOLD, vs[i]);
      add_hit(mx + 20, y, mw - 40, 46, 8, i);
    }
  } else if (g_ui.modal == MODAL_LOG_VIEW) {
    gfx_text(&g_font26, mx + 20, my + 16, C_GOLD, TR("28 Dòng Cuối: logs/latest.log", "Last 28 Lines: logs/latest.log"));
    int y = my + 64;
    for (int i = g_ui.m_scroll; i < g_ui.log_count && i < g_ui.m_scroll + 16; i++, y += 29) {
      gfx_text_trunc(&g_font16, mx + 20, y, mw - 40, C_TEXT, g_ui.log_lines[i]);
    }
    draw_scrollbar(mx + mw - 18, my + 64, 16 * 29 - 4, g_ui.log_count, 16, g_ui.m_scroll);
  } else if (g_ui.modal == MODAL_CONFIRM) {
    gfx_text(&g_font26, mx + 40, my + 150, C_ORANGE, g_ui.confirm_text);
    gfx_text(&g_font20, mx + 40, my + 210, C_TEXT, TR("[A] Xác Nhận Thực Hiện    |    [B] Hủy Bỏ", "[A] Confirm Action        |    [B] Cancel"));
    add_hit(mx + 40, my + 205, 220, 36, 10, 3);
  }
}

void ui_render(void) {
  g_hit_cnt = 0;
  g_sb.active = 0;
  gfx_begin_frame(C_BG);

  /* Header Bar */
  gfx_fill_rect(0, 0, SCREEN_W, 52, C_HEADER);
  gfx_fill_rect(0, 50, SCREEN_W, 2, C_GOLD_DIM);
  gfx_text(&g_font26, 24, 10, C_GOLD, "9Dragons Admin Tool");
  gfx_text(&g_font16, 286, 16, C_MUTED, "v0.1  |  Dev: BanhMi93P");

  char cpill[96];
  if (g_admin.char_doc)
    snprintf(cpill, sizeof(cpill), TR("NV: %s (Lv.%lld) [ZL]", "Char: %s (Lv.%lld) [ZL]"), json_obj_get_str(g_admin.char_doc, "name", "?"), (long long)json_obj_get_i64(g_admin.char_doc, "level", 1));
  else
    snprintf(cpill, sizeof(cpill), "%s", TR("Chưa có nhân vật [ZL]", "No Character [ZL]"));
  int cw = gfx_measure(&g_font16, cpill) + 24;
  int lw = 96;
  int lx = SCREEN_W - cw - 190 - lw - 12;
  const char *ltxt = g_admin.lang ? "[EN] R3" : "[VI] R3";
  gfx_fill_rect(lx, 10, lw, 32, C_CARD);
  gfx_stroke_rect(lx, 10, lw, 32, 1, C_GOLD);
  gfx_text(&g_font16, lx + (lw - gfx_measure(&g_font16, ltxt)) / 2, 16, C_GOLD, ltxt);
  add_hit(lx, 10, lw, 32, 12, 0);

  gfx_fill_rect(SCREEN_W - cw - 190, 10, cw, 32, C_CARD);
  gfx_stroke_rect(SCREEN_W - cw - 190, 10, cw, 32, 1, C_BORDER);
  gfx_text(&g_font16, SCREEN_W - cw - 178, 16, C_TEXT, cpill);
  add_hit(SCREEN_W - cw - 190, 10, cw, 32, 4, 0);

  int dirty = any_dirty();
  gfx_fill_rect(SCREEN_W - 176, 10, 152, 32, dirty ? C_ORANGE : C_GREEN);
  gfx_text(&g_font16, SCREEN_W - 166, 16, C_BG, dirty ? TR("* Lưu (+)", "* Save (+)") : TR("Đã đồng bộ (+)", "Synced (+)"));
  add_hit(SCREEN_W - 176, 10, 152, 32, 3, 0);

  /* Tab Bar */
  gfx_fill_rect(0, 52, SCREEN_W, 46, C_PANEL);
  int tx = 20;
  for (int i = 0; i < TAB_COUNT; i++) {
    const char *tname = tab_name(i);
    int tw = gfx_measure(&g_font20, tname) + 28;
    int act = (i == (int)g_ui.tab);
    gfx_fill_rect(tx, 58, tw, 36, act ? C_SEL : C_HEADER);
    if (act) gfx_fill_rect(tx, 91, tw, 3, C_GOLD);
    gfx_text(&g_font20, tx + 14, 64, act ? C_GOLD : C_MUTED, tname);
    add_hit(tx, 58, tw, 36, 1, i);
    tx += tw + 8;
  }

  switch (g_ui.tab) {
    case TAB_CHAR:   draw_tab_char();   break;
    case TAB_TITLES: draw_tab_titles(); break;
    case TAB_ITEMS:  draw_tab_items();  break;
    case TAB_SERVER: draw_tab_server(); break;
    case TAB_ADMIN:  draw_tab_admin();  break;
    case TAB_EVENTS: draw_tab_events(); break;
    case TAB_SYSTEM: draw_tab_system(); break;
    default: break;
  }

  /* Toast Banner */
  if (g_ui.toast_frames > 0 && g_ui.toast[0]) {
    gfx_fill_rect(28, SCREEN_H - 78, SCREEN_W - 56, 36, COL_RGB(24, 30, 42));
    gfx_stroke_rect(28, SCREEN_H - 78, SCREEN_W - 56, 36, 2, g_ui.toast_col);
    gfx_text(&g_font20, 44, SCREEN_H - 71, g_ui.toast_col, g_ui.toast);
  }

  /* Footer */
  gfx_fill_rect(0, SCREEN_H - 36, SCREEN_W, 36, C_HEADER);
  gfx_text(&g_font16, 24, SCREEN_H - 27, C_MUTED,
           TR("L/R: Đổi Tab  |  A: Sửa/Mở  |  ◀▶: Chỉnh (ZR×10)  |  R3: VI/EN  |  X: Thêm  |  +: Lưu  |  -: Thoát",
              "L/R: Tab  |  A: Edit  |  ◀▶: Adj (ZR×10)  |  R3: EN/VI  |  X: Add  |  +: Save  |  -: Exit"));
  gfx_fill_rect(SCREEN_W - 220, SCREEN_H - 32, 95, 28, C_CARD);
  gfx_text(&g_font16, SCREEN_W - 208, SCREEN_H - 26, C_GOLD, TR("[X] Thêm", "[X] Add"));
  add_hit(SCREEN_W - 220, SCREEN_H - 32, 95, 28, 6, 0);
  gfx_fill_rect(SCREEN_W - 118, SCREEN_H - 32, 95, 28, C_CARD);
  gfx_text(&g_font16, SCREEN_W - 106, SCREEN_H - 26, C_BLUE, TR("[Y] Nhanh", "[Y] Quick"));
  add_hit(SCREEN_W - 118, SCREEN_H - 32, 95, 28, 7, 0);

  if (g_ui.modal != MODAL_NONE) draw_modal();

  gfx_end_frame();
}
