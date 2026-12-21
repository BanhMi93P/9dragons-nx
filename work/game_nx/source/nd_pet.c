/* nd_pet.c -- Offline 3D Pet System:
 *   - 3 simultaneous 3D Pets in wingman formation (40 TPL pets, direct 30Hz bone eval)
 *   - Independent [✓] Tự đánh quái & [✓] Tự nhặt đồ checkboxes
 *   - Tier / Level (1..99) / EXP / Enhancement (+0..+15) / Live CharacterStats bonuses
 *   - Feed Hồn Năng (Resource:2529 / Potion:451 / Ngân Lượng) & Enhance (+0..+15)
 *   - Custom circular antique-gold medallions for Linh Thú HUD & Đồ Giám menu icon
 *   - Authentic NineD.UI9D.OriginalUi window with large outlined Vietnamese text
 */
#include "nd_pet.h"
#include "nd_input.h"
#include "config.h"
#include "debug_log.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>

extern const char *cp_game_root(void);

#define ND_PET_MAX_CATALOG   64
#define ND_PET_SLOTS         3
#define ND_PET_ROWS_PER_PAGE 7
#define ND_PET_CLIP_IDLE     0
#define ND_PET_CLIP_WALK     1
#define ND_PET_CLIP_RUN      2
#define ND_PET_CLIP_ATTACK   3
#define ND_PET_CLIP_COUNT    4

#define ND_PET_WIN_W         860.0f
#define ND_PET_WIN_H         564.0f

#define ND_PET_ICON_LINHTHU  (-1)
#define ND_PET_ICON_DOGIAM   (-2)

#define ND_PET_SKILLS        6
#define ND_PET_SKILL_DUR     1800.0f /* 30 phút */
#define ND_AWAKEN_MAX_ICONS  256

typedef struct {
  int32_t     skill_id;
  int32_t     state_id;
  const char *name;
  const char *desc;
} NdPetSkillDef;

static const NdPetSkillDef k_pet_skills[ND_PET_SKILLS] = {
  { 8273, 18, "Thuộc Tính",
    "Sinh lực +3000, Công +250,\nPhòng thủ +300 (30 phút)." },
  { 8271, 22, "Tỷ Thí",
    "Công +350, Chính xác +150,\nChí mạng +10% (30 phút)." },
  { 8272, 45, "Phòng Ngự",
    "Giảm 14% ST, Thủ +2000,\nSinh lực +4000 (30 phút)." },
  { 8275, 70, "Trưởng Thành",
    "x2 Kinh nghiệm nhân vật &\nx2 Võ công (30 phút)." },
  { 8274, 71, "Tốc Chiến",
    "Chí mạng +15%, Công +200,\nTốc chạy +10% (30 phút)." },
  { 8276, 78, "Tài Lộc",
    "x2 Tỉ lệ rơi đồ &\nTốc chạy +15% (30 phút)." },
};

/* Exact 0x44-byte NineD.GameCore.DamageResult value-type layout verified from ARM64 libil2cpp.so */
typedef struct {
  int32_t amount;    /* +0x00 */
  uint8_t isHit;     /* +0x04 */
  uint8_t isDodge;   /* +0x05 */
  uint8_t isCrit;    /* +0x06 */
  uint8_t isBlock;   /* +0x07 */
  int32_t type;      /* +0x08 */
  uint8_t isReflect; /* +0x0c */
  uint8_t pad[0x44 - 0x0d];
} NdDamageResult;

typedef struct {
  int32_t  model_id;
  float    base_scale;
  uint32_t anim_offset;
  uint32_t anim_size;
  char     name[64];
} NdPetCatEntry;

typedef struct {
  int32_t  model_id;
  uint32_t png_offset;
  uint32_t png_size;
} NdPetIconEntry;

typedef struct {
  int32_t level;   /* 1..99 */
  int32_t exp;
  int32_t enhance; /* 0..15 */
} NdPetProg;

typedef struct {
  float     duration;
  float     sample_rate;
  uint32_t  frame_count;
  uint32_t  rot_count;
  uint32_t  pos_count;
  const uint16_t *rot_bidx;
  const uint16_t *pos_bidx;
  const float    *rot_frames;
  const float    *pos_frames;
} NdPetClipView;

typedef struct {
  int32_t       model_id;
  int           cat_idx;
  void         *go_gc;
  void         *tf_gc;
  uint8_t      *anim_buf;
  uint32_t      bone_count;
  void        **bone_gcs;
  NdPetClipView clips[ND_PET_CLIP_COUNT];
  int           cur_clip;
  int           prev_clip;
  float         cur_t;
  float         prev_t;
  float         blend;
  NdPetV3       pos;
  float         yaw;
  int           moving;
  float         next_gy_t;
  float         target_gy;
  void         *loot_gi_gc;
  float         next_atk_t;
  float         lunge_t;
  float         lunge_dur;
} NdPetSlot;

static volatile int g_pet_in_attack = 0;
int nd_pet_is_attacking(void) { return g_pet_in_attack; }

static const float k_form_x[ND_PET_SLOTS] = {  1.65f, -1.65f,  0.00f };
static const float k_form_z[ND_PET_SLOTS] = { -1.25f, -1.25f, -2.35f };
static const float k_scale_mults[3]       = { 0.80f, 1.05f, 1.40f };
static const char *k_scale_names[3]       = { "Nhỏ", "Vừa", "Lớn" };

static NdPetEnv       g_env;
static int            g_inited = 0;
static int            g_catalog_count = 0;
static NdPetCatEntry  g_catalog[ND_PET_MAX_CATALOG];
static NdPetProg      g_prog[ND_PET_MAX_CATALOG];
static int            g_icon_count = 0;
static NdPetIconEntry g_icons[ND_PET_MAX_CATALOG];
static int32_t        g_portrait_mid = -999;

/* Persistent user config */
static int32_t g_cfg_slots[ND_PET_SLOTS] = { 0, 0, 0 };
static int     g_cfg_auto_attack = 1;
static int     g_cfg_auto_loot   = 1;
static int     g_cfg_scale_idx   = 1;
static int     g_cfg_dirty       = 0;
static float   g_next_autosave_t = 0.0f;

/* AssetBundle & runtime slots */
static void     *g_ab_gc          = NULL;
static int       g_ab_failed      = 0;
static NdPetSlot g_slots[ND_PET_SLOTS];
static int       g_respawn_wait   = 0;
static float     g_next_loot_scan = 0.0f;
static float     g_loot_backoff_t = 0.0f;
static uint32_t  g_rng_state      = 0x9E3779B9u;

/* UI state */
static int   g_ui_open           = 0;
static float g_touch_block_until = 0.0f;
static int   g_ui_slot           = 0; /* 0..2 selected summon slot */
static int   g_ui_page           = 0;
static int   g_ui_sel            = 0;
static int   g_ui_right_tab      = 0; /* 0=Thông tin, 1=Kỹ năng Hộ vệ */
static int   g_ui_skill_sel      = 0; /* 0..2 */
static int   g_ui_dir_y          = 0;
static int   g_ui_dir_x          = 0;
static float g_ui_next_rep       = 0.0f;

/* Active guardian skills (remaining seconds) */
static float g_skill_rem[ND_PET_SKILLS] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static float g_last_exp_mul             = 1.0f;
static float g_last_drop_mul            = 1.0f;
static float g_skill_ui_next            = 0.0f;
static float g_buffbar_ui_next          = 0.0f;

/* NDAW01 PC Skill & Guardian Icon pack cache */
typedef struct {
  int32_t  skill_id;
  uint32_t png_offset;
  uint32_t png_size;
  void    *tex_gc;
  void    *sp_gc;
} NdAwakenIcon;
static int          g_aw_loaded = 0;
static int          g_aw_count  = 0;
static NdAwakenIcon g_aw_icons[ND_AWAKEN_MAX_ICONS];

/* NxPetBuffBar (anchored under HudBuffBar) */
static void *g_bbar_go_gc               = NULL;
static void *g_bbar_rt_gc               = NULL;
static void *g_bbar_slot_go_gc[ND_PET_SKILLS];
static void *g_bbar_slot_rt_gc[ND_PET_SKILLS];
static void *g_bbar_slot_ri_gc[ND_PET_SKILLS];
static void *g_bbar_slot_tx_gc[ND_PET_SKILLS];
static float g_bbar_scale               = 1.0f;

/* UI GC handles */
static void *g_hud_root_gc       = NULL;
static void *g_corners_gc        = NULL;
static void *g_tex_row_gc        = NULL;
static void *g_tex_sel_gc        = NULL;
static void *g_tex_act_gc        = NULL;
static void *g_tex_portrait_gc   = NULL;
static void *g_tex_win_fb_gc     = NULL;
static void *g_tex_btn_fb_gc     = NULL;
static void *g_tex_icon_lt_gc    = NULL;
static void *g_tex_icon_dg_gc    = NULL;
static void *g_sp_icon_dg_gc     = NULL;

static void *g_hud_btn_go_gc     = NULL;
static void *g_hud_btn_rt_gc     = NULL;
static void *g_hud_btn_txt_gc    = NULL;

static void *g_panel_canvas_go_gc = NULL;
static void *g_panel_box_rt_gc    = NULL;
static void *g_title_txt_gc       = NULL;
static void *g_close_rt_gc        = NULL;

static void *g_slot_rt_gc[ND_PET_SLOTS];
static void *g_slot_ri_gc[ND_PET_SLOTS];
static void *g_slot_txt_gc[ND_PET_SLOTS];

static void *g_row_rt_gc[ND_PET_ROWS_PER_PAGE];
static void *g_row_ri_gc[ND_PET_ROWS_PER_PAGE];
static void *g_row_txt_gc[ND_PET_ROWS_PER_PAGE];

static void *g_portrait_ri_gc     = NULL;
static void *g_preview_name_gc    = NULL;
static void *g_preview_meta_gc    = NULL;
static void *g_preview_stats_gc   = NULL;
static void *g_total_bonus_gc     = NULL;

static void *g_btn_prev_rt_gc     = NULL;
static void *g_btn_next_rt_gc     = NULL;
static void *g_page_txt_gc        = NULL;

static void *g_btn_atk_rt_gc      = NULL;
static void *g_btn_atk_txt_gc     = NULL;
static void *g_btn_loot_rt_gc     = NULL;
static void *g_btn_loot_txt_gc    = NULL;
static void *g_btn_size_rt_gc     = NULL;
static void *g_btn_size_txt_gc    = NULL;

static void *g_btn_feed_rt_gc     = NULL;
static void *g_btn_feed_txt_gc    = NULL;
static void *g_btn_enh_rt_gc      = NULL;
static void *g_btn_enh_txt_gc     = NULL;

static void *g_btn_summ_rt_gc     = NULL;
static void *g_btn_summ_txt_gc    = NULL;
static void *g_btn_dism_rt_gc     = NULL;
static void *g_btn_dism_txt_gc    = NULL;
static void *g_btn_dismall_rt_gc  = NULL;

/* Right-column tab controls & panes */
static void *g_tab_info_rt_gc     = NULL;
static void *g_tab_info_ri_gc     = NULL;
static void *g_tab_info_txt_gc    = NULL;
static void *g_tab_skill_rt_gc    = NULL;
static void *g_tab_skill_ri_gc    = NULL;
static void *g_tab_skill_txt_gc   = NULL;
static void *g_info_pane_go_gc    = NULL;
static void *g_skill_pane_go_gc   = NULL;
static void *g_skill_card_rt_gc[ND_PET_SKILLS];
static void *g_skill_card_ri_gc[ND_PET_SKILLS];
static void *g_skill_card_ic_gc[ND_PET_SKILLS];
static void *g_skill_card_hdr_gc[ND_PET_SKILLS];
static void *g_skill_card_desc_gc[ND_PET_SKILLS];
static void *g_skill_footer_gc    = NULL;

/* Centered System Modal Dialog (NxPetDlg) */
typedef enum {
  PET_DLG_NONE    = 0,
  PET_DLG_ALERT   = 1, /* single [Đóng] button */
  PET_DLG_CONFIRM = 2, /* [Đồng ý] + [Hủy] buttons */
} NdPetDlgMode;

typedef enum {
  PET_PEND_NONE    = 0,
  PET_PEND_SKILL   = 1,
  PET_PEND_FEED    = 2,
  PET_PEND_ENHANCE = 3,
} NdPetPendKind;

static NdPetDlgMode  g_dlg_mode       = PET_DLG_NONE;
static NdPetPendKind g_dlg_pend_kind  = PET_PEND_NONE;
static int           g_dlg_pend_arg   = 0;
static int64_t       g_dlg_pend_gold  = 0;
static void *g_tex_dlg_dim_gc         = NULL;
static void *g_dlg_go_gc              = NULL;
static void *g_dlg_title_gc           = NULL;
static void *g_dlg_body_gc            = NULL;
static void *g_dlg_ok_rt_gc           = NULL;
static void *g_dlg_ok_txt_gc          = NULL;
static void *g_dlg_cancel_rt_gc       = NULL;
static void *g_dlg_cancel_go_gc       = NULL;
static void *g_dlg_cancel_txt_gc      = NULL;

/* ---- Core Helpers ---- */
static void *gc_get(void *h) {
  return (h && g_env.gchandle_get_target) ? g_env.gchandle_get_target(h) : NULL;
}
static void gc_free(void **h) {
  if (*h && g_env.gchandle_free) g_env.gchandle_free(*h);
  *h = NULL;
}
static void gc_set(void **h, void *obj) {
  gc_free(h);
  if (obj && g_env.gchandle_new) *h = g_env.gchandle_new(obj, 0u);
}
static int alive(void *obj) {
  if (!obj) return 0;
  return g_env.obj_alive ? (int)g_env.obj_alive(obj, NULL) : 1;
}
static float pet_now(void) { return g_env.fn_time_now ? g_env.fn_time_now() : 0.0f; }
static float pet_dt(void) {
  float d = g_env.fn_time_delta ? g_env.fn_time_delta() : 0.033f;
  return (d < 0.0f) ? 0.0f : (d > 0.1f ? 0.1f : d);
}
static uint32_t pet_rand(void) {
  uint32_t x = g_rng_state;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  g_rng_state = x ? x : 1u;
  return g_rng_state;
}
static void pet_toast(const char *msg) {
  if (!msg || !g_env.fn_gm_sys || !g_env.string_new) return;
  void *s = g_env.string_new(msg);
  if (s) g_env.fn_gm_sys(s, NULL);
}
static void pet_click_sfx(void)  { if (g_env.fn_play_click_sfx) g_env.fn_play_click_sfx(); }
static void pet_reward_sfx(void) {
  if (g_env.fn_play_reward_sfx) g_env.fn_play_reward_sfx();
  else if (g_env.fn_play_click_sfx) g_env.fn_play_click_sfx();
}
static void pet_path(char *out, size_t cap, const char *name) {
  snprintf(out, cap, "%s/%s", cp_game_root(), name);
}
static int find_cat_idx(int32_t model_id) {
  for (int i = 0; i < g_catalog_count; i++)
    if (g_catalog[i].model_id == model_id) return i;
  return -1;
}
static int find_icon_idx(int32_t model_id) {
  for (int i = 0; i < g_icon_count; i++)
    if (g_icons[i].model_id == model_id) return i;
  return -1;
}
static int count_active_slots(void) {
  int c = 0;
  for (int s = 0; s < ND_PET_SLOTS; s++)
    if (g_cfg_slots[s] != 0) c++;
  return c;
}
static int find_slot_of_model(int32_t mid) {
  for (int s = 0; s < ND_PET_SLOTS; s++)
    if (g_cfg_slots[s] == mid && mid != 0) return s;
  return -1;
}

/* ---- Progression / Tier / Stats ---- */
static int pet_tier(int32_t mid) {
  switch (mid) {
    case 9001: case 9002: case 9003: case 9004:
      return 4; /* Tuyệt Thế */
    case 2985: case 2986: case 2961: case 2910: case 2970:
      return 3; /* Thần Thú */
    case 2958: case 1933: case 2930: case 1584: case 1581:
    case 1593: case 1595: case 1607: case 1609: case 2300:
    case 253:  case 2971: case 2969:
      return 2; /* Linh Thú */
    default:
      return 1; /* Dã Thú */
  }
}
static const char *pet_tier_name(int tier) {
  if (tier >= 4) return "Tuyệt Thế";
  if (tier == 3) return "Thần Thú";
  if (tier == 2) return "Linh Thú";
  return "Dã Thú";
}
static float pet_tier_mult(int tier) {
  if (tier >= 4) return 1.85f;
  if (tier == 3) return 1.50f;
  if (tier == 2) return 1.25f;
  return 1.00f;
}
static int32_t pet_exp_needed(int32_t lv) {
  if (lv < 1) lv = 1;
  int32_t d = lv - 1;
  return 200 + d * 140 + d * d * 12;
}
static void pet_calc_stats(int cat_idx, NdPetBonus *out, int32_t *out_atk) {
  if (out) memset(out, 0, sizeof(*out));
  if (out_atk) *out_atk = 0;
  if (cat_idx < 0 || cat_idx >= g_catalog_count) return;
  int32_t mid = g_catalog[cat_idx].model_id;
  const NdPetProg *p = &g_prog[cat_idx];
  int32_t lv  = (p->level >= 1) ? p->level : 1;
  int32_t enh = (p->enhance >= 0) ? p->enhance : 0;
  float lv_mult  = 1.0f + (float)(lv - 1) * 0.08f;
  float enh_mult = 1.0f + (float)enh * 0.14f;
  float growth   = lv_mult * enh_mult;
  float cgrowth  = 1.0f + (float)enh * 0.12f;

  /* Distinct unique base stat profiles for the 4 Tuyệt Thế pets */
  float b_atk = 0.0f, b_hp = 0.0f, b_mp = 0.0f, b_ap = 0.0f, b_ac = 0.0f;
  float b_dp = 0.0f, b_dc = 0.0f, b_hit = 0.0f, b_dod = 0.0f, b_cri = 0.0f;
  int custom = 1;
  switch (mid) {
    case 9001: /* Lãnh Mỹ — Công Vật Lý & Chí Mạng */
      b_atk = 320.0f; b_hp = 280.0f; b_mp = 160.0f;
      b_ap = 68.0f; b_ac = 54.0f; b_dp = 40.0f; b_dc = 42.0f;
      b_hit = 28.0f; b_dod = 24.0f; b_cri = 0.012f;
      break;
    case 9002: /* Lãnh Mỹ (Bikini) — Chí Mạng & Né Tránh */
      b_atk = 305.0f; b_hp = 260.0f; b_mp = 210.0f;
      b_ap = 58.0f; b_ac = 62.0f; b_dp = 38.0f; b_dc = 46.0f;
      b_hit = 34.0f; b_dod = 36.0f; b_cri = 0.015f;
      break;
    case 9003: /* Xà Hạt Mỵ Cơ — Nội Công & Khí Công */
      b_atk = 310.0f; b_hp = 250.0f; b_mp = 260.0f;
      b_ap = 46.0f; b_ac = 78.0f; b_dp = 36.0f; b_dc = 58.0f;
      b_hit = 30.0f; b_dod = 28.0f; b_cri = 0.011f;
      break;
    case 9004: /* Bạch Phát Ma Nữ — Sinh Mệnh, Phòng Thủ & Bạo Kích Toàn Diện */
      b_atk = 340.0f; b_hp = 360.0f; b_mp = 220.0f;
      b_ap = 72.0f; b_ac = 68.0f; b_dp = 56.0f; b_dc = 52.0f;
      b_hit = 26.0f; b_dod = 22.0f; b_cri = 0.013f;
      break;
    default:
      custom = 0;
      break;
  }

  if (custom) {
    if (out_atk) *out_atk = (int32_t)(b_atk * growth);
    if (out) {
      out->hp       = (int32_t)(b_hp * growth);
      out->mp       = (int32_t)(b_mp * growth);
      out->atk_phys = b_ap * growth;
      out->atk_chi  = b_ac * growth;
      out->def_phys = b_dp * growth;
      out->def_chi  = b_dc * growth;
      out->hit      = b_hit * growth;
      out->dodge    = b_dod * growth;
      out->crit     = b_cri * cgrowth;
    }
    return;
  }

  float tm = pet_tier_mult(pet_tier(mid));
  float mult = tm * growth;
  if (out_atk) *out_atk = (int32_t)(180.0f * mult);
  if (out) {
    out->hp       = (int32_t)(150.0f * mult);
    out->mp       = (int32_t)(80.0f * mult);
    out->atk_phys = 30.0f * mult;
    out->atk_chi  = 30.0f * mult;
    out->def_phys = 25.0f * mult;
    out->def_chi  = 25.0f * mult;
    out->hit      = 12.0f * mult;
    out->dodge    = 12.0f * mult;
    out->crit     = 0.004f * tm * cgrowth;
  }
}

static void pet_sync_exp_boost(void) {
  int has_pet = (count_active_slots() > 0);
  float exp_mul  = (has_pet && g_skill_rem[3] > 0.0f) ? 2.0f : 1.0f; /* 8275 Trưởng Thành */
  float drop_mul = (has_pet && g_skill_rem[5] > 0.0f) ? 2.0f : 1.0f; /* 8276 Tài Lộc */
  if (exp_mul != g_last_exp_mul) {
    g_last_exp_mul = exp_mul;
    if (g_env.fn_set_exp_boost) g_env.fn_set_exp_boost(exp_mul);
  }
  if (drop_mul != g_last_drop_mul) {
    g_last_drop_mul = drop_mul;
    if (g_env.fn_set_drop_boost) g_env.fn_set_drop_boost(drop_mul);
  }
}

float nd_pet_get_dmg_reduce(void) {
  if (!g_inited) return 0.0f;
  return (count_active_slots() > 0 && g_skill_rem[2] > 0.0f) ? 0.14f : 0.0f; /* 8272 Phòng Ngự */
}

float nd_pet_get_move_speed_mul(void) {
  if (!g_inited || count_active_slots() == 0) return 1.0f;
  float m = 1.0f;
  if (g_skill_rem[4] > 0.0f) m += 0.10f; /* 8274 Tốc Chiến */
  if (g_skill_rem[5] > 0.0f) m += 0.15f; /* 8276 Tài Lộc */
  return m;
}

void nd_pet_get_total_bonus(NdPetBonus *out) {
  if (!out) return;
  memset(out, 0, sizeof(*out));
  int active = 0;
  for (int s = 0; s < ND_PET_SLOTS; s++) {
    int32_t mid = g_cfg_slots[s];
    if (mid == 0) continue;
    int idx = find_cat_idx(mid);
    if (idx < 0) continue;
    active++;
    NdPetBonus b;
    pet_calc_stats(idx, &b, NULL);
    out->hp       += b.hp;
    out->mp       += b.mp;
    out->atk_phys += b.atk_phys;
    out->atk_chi  += b.atk_chi;
    out->def_phys += b.def_phys;
    out->def_chi  += b.def_chi;
    out->hit      += b.hit;
    out->dodge    += b.dodge;
    out->crit     += b.crit;
  }
  if (active > 0) {
    if (g_skill_rem[0] > 0.0f) { /* 8273 Thuộc Tính */
      out->hp       += 3000;
      out->atk_phys += 250.0f;
      out->atk_chi  += 250.0f;
      out->def_phys += 300.0f;
      out->def_chi  += 300.0f;
    }
    if (g_skill_rem[1] > 0.0f) { /* 8271 Tỷ Thí */
      out->atk_phys += 350.0f;
      out->atk_chi  += 350.0f;
      out->hit      += 150.0f;
      out->crit     += 0.10f;
    }
    if (g_skill_rem[2] > 0.0f) { /* 8272 Phòng Ngự */
      out->def_phys += 2000.0f;
      out->def_chi  += 2000.0f;
      out->hp       += 4000;
      out->dodge    += 150.0f;
    }
    if (g_skill_rem[4] > 0.0f) { /* 8274 Tốc Chiến */
      out->atk_phys += 200.0f;
      out->atk_chi  += 200.0f;
      out->crit     += 0.15f;
    }
  }
}

static void pet_refresh_player_stats(void) {
  if (g_env.fn_get_player_items && g_env.fn_pi_apply_stats) {
    void *pi = g_env.fn_get_player_items();
    if (alive(pi)) g_env.fn_pi_apply_stats(pi, NULL);
  }
  if (g_env.fn_get_player_cb && g_env.fn_cb_clamp_pools) {
    void *cb = g_env.fn_get_player_cb();
    if (alive(cb)) g_env.fn_cb_clamp_pools(cb, NULL);
  }
}

static void pet_jump_to_slot(int s) {
  if (s < 0 || s >= ND_PET_SLOTS || g_cfg_slots[s] == 0) return;
  int ci = find_cat_idx(g_cfg_slots[s]);
  if (ci >= 0) {
    g_ui_page = ci / ND_PET_ROWS_PER_PAGE;
    g_ui_sel  = ci % ND_PET_ROWS_PER_PAGE;
  }
}

/* Per-model scale normalization based on measured p96 body height in data_pets.bundle */
static float pet_model_scale_boost(int32_t mid) {
  switch (mid) {
    case 9001: return 1.30f; /* Lãnh Mỹ */
    case 9002: return 1.20f; /* Lãnh Mỹ (Bikini - mob_c7_001_c3) */
    case 9003: return 1.32f; /* Xà Hạt Mỵ Cơ */
    case 9004: return 1.30f; /* Bạch Phát Ma Nữ */
    case 2976: return 2.60f;
    case 2968: return 2.45f;
    case 2907: return 2.20f;
    case 1584: return 1.95f;
    case 2958: return 1.70f;
    case 2983: return 2.05f;
    case 1609: return 1.65f;
    case 1585: return 1.50f;
    case 1933: case 2930: return 1.45f;
    case 2981: return 1.65f;
    case 2975: return 1.50f;
    case 2974: return 1.55f;
    case 2922: case 2986: return 1.45f;
    case 2969: case 2925: case 2971: case 2908: case 2985: return 1.35f;
    case 1579: case 1607: case 2961: case 2910: case 2984: case 2973: return 1.25f;
    default:   return 1.15f;
  }
}

static float pet_effective_scale(int cat_idx) {
  if (cat_idx < 0 || cat_idx >= g_catalog_count) return 1.0f;
  return g_catalog[cat_idx].base_scale * pet_model_scale_boost(g_catalog[cat_idx].model_id) * k_scale_mults[g_cfg_scale_idx];
}

/* ---- Config & Catalog I/O ---- */
static void pet_load_cfg(void) {
  for (int i = 0; i < ND_PET_MAX_CATALOG; i++) {
    g_prog[i].level = 1;
    g_prog[i].exp = 0;
    g_prog[i].enhance = 0;
  }
  char path[256];
  pet_path(path, sizeof(path), "pet_cfg.txt");
  FILE *fp = fopen(path, "r");
  if (!fp) return;
  char line[160];
  while (fgets(line, sizeof(line), fp)) {
    int a = 0, b = 0, c = 0, d = 0;
    if (sscanf(line, "slot0=%d", &a) == 1)      g_cfg_slots[0] = a;
    else if (sscanf(line, "slot1=%d", &a) == 1) g_cfg_slots[1] = a;
    else if (sscanf(line, "slot2=%d", &a) == 1) g_cfg_slots[2] = a;
    else if (sscanf(line, "pet_id=%d", &a) == 1 && g_cfg_slots[0] == 0) g_cfg_slots[0] = a;
    else if (sscanf(line, "auto_attack=%d", &a) == 1) g_cfg_auto_attack = a ? 1 : 0;
    else if (sscanf(line, "auto_loot=%d", &a) == 1)   g_cfg_auto_loot = a ? 1 : 0;
    else if (sscanf(line, "scale_idx=%d", &a) == 1) {
      if (a >= 0 && a < 3) g_cfg_scale_idx = a;
    } else if (sscanf(line, "skill%d_rem=%d", &a, &b) == 2 && a >= 0 && a < ND_PET_SKILLS) {
      g_skill_rem[a] = (b > 0) ? (b > 3600 ? 3600.0f : (float)b) : 0.0f;
    } else if (sscanf(line, "prog=%d,%d,%d,%d", &a, &b, &c, &d) == 4) {
      int idx = find_cat_idx(a);
      if (idx >= 0) {
        g_prog[idx].level   = (b < 1) ? 1 : (b > 99 ? 99 : b);
        g_prog[idx].exp     = (c < 0) ? 0 : c;
        g_prog[idx].enhance = (d < 0) ? 0 : (d > 15 ? 15 : d);
      }
    }
  }
  fclose(fp);
  for (int s = 0; s < ND_PET_SLOTS; s++)
    if (g_cfg_slots[s] != 0 && find_cat_idx(g_cfg_slots[s]) < 0)
      g_cfg_slots[s] = 0;
}

static void pet_save_cfg(void) {
  char path[256];
  pet_path(path, sizeof(path), "pet_cfg.txt");
  FILE *fp = fopen(path, "w");
  if (!fp) return;
  fprintf(fp, "slot0=%d\nslot1=%d\nslot2=%d\nauto_attack=%d\nauto_loot=%d\nscale_idx=%d\n",
          g_cfg_slots[0], g_cfg_slots[1], g_cfg_slots[2],
          g_cfg_auto_attack, g_cfg_auto_loot, g_cfg_scale_idx);
  for (int k = 0; k < ND_PET_SKILLS; k++)
    fprintf(fp, "skill%d_rem=%d\n", k, (int)ceilf(g_skill_rem[k]));
  for (int i = 0; i < g_catalog_count; i++) {
    const NdPetProg *p = &g_prog[i];
    if (p->level > 1 || p->exp > 0 || p->enhance > 0)
      fprintf(fp, "prog=%d,%d,%d,%d\n", g_catalog[i].model_id, p->level, p->exp, p->enhance);
  }
  fclose(fp);
  g_cfg_dirty = 0;
}

static void pet_load_catalog(void) {
  char path[256];
  pet_path(path, sizeof(path), "data_pets_anim.bin");
  FILE *fp = fopen(path, "rb");
  if (!fp) { LOGW("pet", "Missing %s", path); return; }
  uint8_t hdr[24];
  if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) || memcmp(hdr, "NDPET01\0", 8) != 0) {
    fclose(fp); return;
  }
  uint32_t ver = 0, cnt = 0, toff = 0;
  memcpy(&ver, hdr + 8, 4); memcpy(&cnt, hdr + 12, 4); memcpy(&toff, hdr + 16, 4);
  if (ver != 1 || cnt == 0 || cnt > ND_PET_MAX_CATALOG) { fclose(fp); return; }
  if (fseek(fp, (long)toff, SEEK_SET) != 0) { fclose(fp); return; }
  for (uint32_t i = 0; i < cnt; i++) {
    uint8_t rec[80];
    if (fread(rec, 1, sizeof(rec), fp) != sizeof(rec)) break;
    NdPetCatEntry *e = &g_catalog[g_catalog_count++];
    memcpy(&e->model_id,    rec + 0,  4);
    memcpy(&e->base_scale,  rec + 4,  4);
    memcpy(&e->anim_offset, rec + 8,  4);
    memcpy(&e->anim_size,   rec + 12, 4);
    memcpy(e->name,         rec + 16, 64);
    e->name[63] = '\0';
  }
  fclose(fp);
}

static void pet_load_icon_index(void) {
  char path[256];
  pet_path(path, sizeof(path), "data_pets_icons.bin");
  FILE *fp = fopen(path, "rb");
  if (!fp) { LOGW("pet", "Missing %s", path); return; }
  uint8_t hdr[16];
  if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) || memcmp(hdr, "NDPI01\0\0", 8) != 0) {
    fclose(fp); return;
  }
  uint32_t ver = 0, cnt = 0;
  memcpy(&ver, hdr + 8, 4); memcpy(&cnt, hdr + 12, 4);
  if (ver != 1 || cnt == 0 || cnt > ND_PET_MAX_CATALOG) { fclose(fp); return; }
  for (uint32_t i = 0; i < cnt; i++) {
    uint8_t rec[12];
    if (fread(rec, 1, sizeof(rec), fp) != sizeof(rec)) break;
    NdPetIconEntry *ic = &g_icons[g_icon_count++];
    memcpy(&ic->model_id,   rec + 0, 4);
    memcpy(&ic->png_offset, rec + 4, 4);
    memcpy(&ic->png_size,   rec + 8, 4);
  }
  fclose(fp);
}

/* ---- Direct 30Hz Skeletal Animation ---- */
static void slot_free_anim(NdPetSlot *sl) {
  if (sl->bone_gcs) {
    for (uint32_t i = 0; i < sl->bone_count; i++) gc_free(&sl->bone_gcs[i]);
    free(sl->bone_gcs);
    sl->bone_gcs = NULL;
  }
  sl->bone_count = 0;
  if (sl->anim_buf) { free(sl->anim_buf); sl->anim_buf = NULL; }
  memset(sl->clips, 0, sizeof(sl->clips));
}

static int slot_load_anim(NdPetSlot *sl, const NdPetCatEntry *e, void *root_tf) {
  slot_free_anim(sl);
  if (!e || e->anim_size < 8 || !root_tf || !g_env.tf_find || !g_env.string_new) return 0;
  char path[256];
  pet_path(path, sizeof(path), "data_pets_anim.bin");
  FILE *fp = fopen(path, "rb");
  if (!fp) return 0;
  uint8_t *buf = (uint8_t *)malloc(e->anim_size);
  if (!buf) { fclose(fp); return 0; }
  if (fseek(fp, (long)e->anim_offset, SEEK_SET) != 0 ||
      fread(buf, 1, e->anim_size, fp) != e->anim_size) {
    free(buf); fclose(fp); return 0;
  }
  fclose(fp);

  uint32_t bcnt = 0, ccnt = 0;
  memcpy(&bcnt, buf + 0, 4); memcpy(&ccnt, buf + 4, 4);
  if (bcnt > 512 || (ccnt != 3 && ccnt != ND_PET_CLIP_COUNT)) { free(buf); return 0; }
  sl->bone_gcs = (void **)calloc(bcnt ? bcnt : 1, sizeof(void *));
  if (!sl->bone_gcs) { free(buf); return 0; }
  sl->bone_count = bcnt;

  size_t cur = 8;
  int found = 0;
  for (uint32_t i = 0; i < bcnt; i++) {
    if (cur + 2 > e->anim_size) break;
    uint16_t len = 0; memcpy(&len, buf + cur, 2); cur += 2;
    if (cur + len > e->anim_size) break;
    char bp[256];
    size_t cpy = (len < sizeof(bp) - 1) ? len : sizeof(bp) - 1;
    memcpy(bp, buf + cur, cpy); bp[cpy] = '\0'; cur += len;
    void *ps = g_env.string_new(bp);
    void *btf = ps ? g_env.tf_find(root_tf, ps, NULL) : NULL;
    if (alive(btf)) { sl->bone_gcs[i] = g_env.gchandle_new(btf, 0u); found++; }
  }
  cur = (cur + 3u) & ~(size_t)3u;
  for (uint32_t c = 0; c < ccnt && c < ND_PET_CLIP_COUNT; c++) {
    if (cur + 20 > e->anim_size) break;
    NdPetClipView *cv = &sl->clips[c];
    memcpy(&cv->duration,    buf + cur + 0,  4);
    memcpy(&cv->sample_rate, buf + cur + 4,  4);
    memcpy(&cv->frame_count, buf + cur + 8,  4);
    memcpy(&cv->rot_count,   buf + cur + 12, 4);
    memcpy(&cv->pos_count,   buf + cur + 16, 4);
    cur += 20;
    cv->rot_bidx = (const uint16_t *)(buf + cur);
    cur += (size_t)cv->rot_count * 2u; cur = (cur + 3u) & ~(size_t)3u;
    cv->pos_bidx = (const uint16_t *)(buf + cur);
    cur += (size_t)cv->pos_count * 2u; cur = (cur + 3u) & ~(size_t)3u;
    cv->rot_frames = (const float *)(buf + cur);
    cur += (size_t)cv->frame_count * (size_t)cv->rot_count * 16u;
    cv->pos_frames = (const float *)(buf + cur);
    cur += (size_t)cv->frame_count * (size_t)cv->pos_count * 12u;
  }
  if (ccnt < ND_PET_CLIP_COUNT) {
    sl->clips[ND_PET_CLIP_ATTACK] = sl->clips[ND_PET_CLIP_RUN];
  }
  sl->anim_buf = buf;
  sl->cur_clip = ND_PET_CLIP_IDLE; sl->prev_clip = ND_PET_CLIP_IDLE;
  sl->cur_t = (float)(pet_rand() % 100) * 0.01f; sl->prev_t = 0.0f; sl->blend = 1.0f;
  return found;
}

static void sample_q(const NdPetClipView *cv, float t, uint32_t ti, NdPetQ *out) {
  if (cv->frame_count == 0) { *out = (NdPetQ){0,0,0,1}; return; }
  float f = t * cv->sample_rate; if (f < 0.0f) f = 0.0f;
  uint32_t f0 = (uint32_t)f, maxf = cv->frame_count - 1;
  if (f0 >= maxf) {
    const float *p = cv->rot_frames + ((size_t)maxf * cv->rot_count + ti) * 4u;
    *out = (NdPetQ){ p[0], p[1], p[2], p[3] }; return;
  }
  float a = f - (float)f0;
  const float *p0 = cv->rot_frames + ((size_t)f0 * cv->rot_count + ti) * 4u;
  const float *p1 = cv->rot_frames + ((size_t)(f0 + 1) * cv->rot_count + ti) * 4u;
  float s = (p0[0]*p1[0] + p0[1]*p1[1] + p0[2]*p1[2] + p0[3]*p1[3] < 0.0f) ? -1.0f : 1.0f;
  float x = p0[0] + (p1[0]*s - p0[0])*a, y = p0[1] + (p1[1]*s - p0[1])*a;
  float z = p0[2] + (p1[2]*s - p0[2])*a, w = p0[3] + (p1[3]*s - p0[3])*a;
  float inv = 1.0f / sqrtf(fmaxf(1e-12f, x*x + y*y + z*z + w*w));
  *out = (NdPetQ){ x*inv, y*inv, z*inv, w*inv };
}

static void sample_p(const NdPetClipView *cv, float t, uint32_t ti, NdPetV3 *out) {
  if (cv->frame_count == 0) { *out = (NdPetV3){0,0,0}; return; }
  float f = t * cv->sample_rate; if (f < 0.0f) f = 0.0f;
  uint32_t f0 = (uint32_t)f, maxf = cv->frame_count - 1;
  if (f0 >= maxf) {
    const float *p = cv->pos_frames + ((size_t)maxf * cv->pos_count + ti) * 3u;
    *out = (NdPetV3){ p[0], p[1], p[2] }; return;
  }
  float a = f - (float)f0;
  const float *p0 = cv->pos_frames + ((size_t)f0 * cv->pos_count + ti) * 3u;
  const float *p1 = cv->pos_frames + ((size_t)(f0 + 1) * cv->pos_count + ti) * 3u;
  *out = (NdPetV3){ p0[0]+(p1[0]-p0[0])*a, p0[1]+(p1[1]-p0[1])*a, p0[2]+(p1[2]-p0[2])*a };
}

static void slot_eval_anim(NdPetSlot *sl, int want_clip, float dt) {
  if (!sl->anim_buf || !sl->bone_gcs || sl->bone_count == 0) return;
  if (want_clip < 0 || want_clip >= ND_PET_CLIP_COUNT) want_clip = ND_PET_CLIP_IDLE;
  if (want_clip != sl->cur_clip) {
    sl->prev_clip = sl->cur_clip; sl->prev_t = sl->cur_t;
    sl->cur_clip = want_clip; sl->cur_t = 0.0f; sl->blend = 0.0f;
  }
  const NdPetClipView *cv = &sl->clips[sl->cur_clip];
  if (cv->duration > 0.05f) {
    sl->cur_t += dt;
    while (sl->cur_t >= cv->duration) sl->cur_t -= cv->duration;
  }
  const NdPetClipView *pv = &sl->clips[sl->prev_clip];
  int do_blend = 0;
  if (sl->blend < 1.0f) {
    sl->blend += dt / 0.15f;
    if (sl->blend >= 1.0f) sl->blend = 1.0f;
    else if (pv->frame_count > 0) {
      do_blend = 1;
      if (pv->duration > 0.05f) {
        sl->prev_t += dt;
        while (sl->prev_t >= pv->duration) sl->prev_t -= pv->duration;
      }
    }
  }
  if (g_env.tf_set_local_rot && cv->rot_count > 0) {
    for (uint32_t i = 0; i < cv->rot_count; i++) {
      uint16_t bi = cv->rot_bidx[i];
      if (bi >= sl->bone_count || !sl->bone_gcs[bi]) continue;
      void *btf = gc_get(sl->bone_gcs[bi]);
      if (!alive(btf)) continue;
      NdPetQ q; sample_q(cv, sl->cur_t, i, &q);
      if (do_blend) {
        for (uint32_t j = 0; j < pv->rot_count; j++) {
          if (pv->rot_bidx[j] == bi) {
            NdPetQ pq; sample_q(pv, sl->prev_t, j, &pq);
            float s = (pq.x*q.x + pq.y*q.y + pq.z*q.z + pq.w*q.w < 0.0f) ? -1.0f : 1.0f;
            float a = sl->blend;
            float x = pq.x + (q.x*s - pq.x)*a, y = pq.y + (q.y*s - pq.y)*a;
            float z = pq.z + (q.z*s - pq.z)*a, w = pq.w + (q.w*s - pq.w)*a;
            float inv = 1.0f / sqrtf(fmaxf(1e-12f, x*x + y*y + z*z + w*w));
            q = (NdPetQ){ x*inv, y*inv, z*inv, w*inv };
            break;
          }
        }
      }
      g_env.tf_set_local_rot(btf, q, NULL);
    }
  }
  if (g_env.tf_set_local_pos && cv->pos_count > 0) {
    for (uint32_t i = 0; i < cv->pos_count; i++) {
      uint16_t bi = cv->pos_bidx[i];
      if (bi >= sl->bone_count || !sl->bone_gcs[bi]) continue;
      void *btf = gc_get(sl->bone_gcs[bi]);
      if (!alive(btf)) continue;
      NdPetV3 v; sample_p(cv, sl->cur_t, i, &v);
      if (do_blend) {
        for (uint32_t j = 0; j < pv->pos_count; j++) {
          if (pv->pos_bidx[j] == bi) {
            NdPetV3 pv3; sample_p(pv, sl->prev_t, j, &pv3);
            float a = sl->blend;
            v = (NdPetV3){ pv3.x+(v.x-pv3.x)*a, pv3.y+(v.y-pv3.y)*a, pv3.z+(v.z-pv3.z)*a };
            break;
          }
        }
      }
      g_env.tf_set_local_pos(btf, v, NULL);
    }
  }
}

/* ---- Spawn / Despawn Slots ---- */
static void slot_despawn(int s) {
  if (s < 0 || s >= ND_PET_SLOTS) return;
  NdPetSlot *sl = &g_slots[s];
  gc_free(&sl->loot_gi_gc);
  void *go = gc_get(sl->go_gc);
  if (alive(go) && g_env.obj_destroy) g_env.obj_destroy(go, NULL);
  gc_free(&sl->go_gc);
  gc_free(&sl->tf_gc);
  slot_free_anim(sl);
  sl->model_id = 0;
  sl->cat_idx = -1;
  sl->moving = 0;
}

static void slots_apply_scale(void) {
  for (int s = 0; s < ND_PET_SLOTS; s++) {
    NdPetSlot *sl = &g_slots[s];
    if (sl->cat_idx < 0 || sl->cat_idx >= g_catalog_count) continue;
    void *tf = gc_get(sl->tf_gc);
    if (!alive(tf) || !g_env.tf_set_local_scale) continue;
    float sc = pet_effective_scale(sl->cat_idx);
    g_env.tf_set_local_scale(tf, (NdPetV3){ sc, sc, sc }, NULL);
  }
}

static void *pet_ensure_bundle(void) {
  void *ab = gc_get(g_ab_gc);
  if (alive(ab)) return ab;
  gc_free(&g_ab_gc);
  if (g_ab_failed || !g_env.ab_load_from_file || !g_env.string_new) return NULL;
  char path[256];
  pet_path(path, sizeof(path), "data_pets.bundle");
  struct stat st;
  if (stat(path, &st) != 0 || st.st_size <= 0) { g_ab_failed = 1; return NULL; }
  void *ps = g_env.string_new(path);
  ab = ps ? g_env.ab_load_from_file(ps, NULL) : NULL;
  if (!alive(ab)) { g_ab_failed = 1; return NULL; }
  gc_set(&g_ab_gc, ab);
  LOGI("pet", "Loaded %s (%lld bytes)", path, (long long)st.st_size);
  return ab;
}

static int slot_spawn(int s, int idx, void *player_tf) {
  if (s < 0 || s >= ND_PET_SLOTS || idx < 0 || idx >= g_catalog_count || !alive(player_tf))
    return 0;
  if (!g_env.ab_load_asset2 || !g_env.go_type_obj || !g_env.obj_clone_single ||
      !g_env.go_get_tf || !g_env.tf_get_pos || !g_env.tf_set_pos)
    return 0;
  void *ab = pet_ensure_bundle();
  if (!ab) return 0;

  const NdPetCatEntry *e = &g_catalog[idx];
  char aname[32];
  snprintf(aname, sizeof(aname), "pet_%d", e->model_id);
  void *ns = g_env.string_new(aname);
  void *prefab = ns ? g_env.ab_load_asset2(ab, ns, g_env.go_type_obj, NULL) : NULL;
  if (!alive(prefab)) { LOGW("pet", "LoadAsset('%s') null", aname); return 0; }

  slot_despawn(s);

  void *go = g_env.obj_clone_single(prefab, NULL);
  if (!alive(go)) return 0;
  if (g_env.go_set_active) g_env.go_set_active(go, 1u, NULL);
  void *tf = g_env.go_get_tf(go, NULL);
  if (!alive(tf)) { if (g_env.obj_destroy) g_env.obj_destroy(go, NULL); return 0; }

  float sc = pet_effective_scale(idx);
  if (g_env.tf_set_local_scale) g_env.tf_set_local_scale(tf, (NdPetV3){ sc, sc, sc }, NULL);

  NdPetV3 pp = g_env.tf_get_pos(player_tf, NULL);
  NdPetV3 sp = { pp.x + k_form_x[s], pp.y, pp.z + k_form_z[s] };
  if (g_env.fn_gi_ground_y) {
    float gy = g_env.fn_gi_ground_y((NdPetV3){ sp.x, pp.y + 1.5f, sp.z }, NULL);
    if (isfinite(gy) && fabsf(gy - pp.y) <= 4.0f) sp.y = gy;
  }
  NdPetSlot *sl = &g_slots[s];
  sl->pos = sp; sl->target_gy = sp.y; sl->yaw = 0.0f;
  sl->next_atk_t = 0.0f; sl->lunge_t = 0.0f;
  g_env.tf_set_pos(tf, sp, NULL);

  gc_set(&sl->go_gc, go);
  gc_set(&sl->tf_gc, tf);
  sl->model_id = e->model_id;
  sl->cat_idx = idx;
  int nb = slot_load_anim(sl, e, tf);
  slot_eval_anim(sl, ND_PET_CLIP_IDLE, 0.0f);
  LOGI("pet", "Slot %d spawned %s '%s' scale=%.3f bones=%d/%u", s, aname, e->name, (double)sc, nb, sl->bone_count);
  return 1;
}

/* ---- EXP / Feeding Hồn Năng / Enhance ---- */
static void pet_grant_exp(int cat_idx, int32_t add_exp, int announce) {
  if (cat_idx < 0 || cat_idx >= g_catalog_count || add_exp <= 0) return;
  NdPetProg *p = &g_prog[cat_idx];
  if (p->level >= 99) return;
  p->exp += add_exp;
  int leveled = 0;
  while (p->level < 99) {
    int32_t need = pet_exp_needed(p->level);
    if (p->exp < need) break;
    p->exp -= need;
    p->level++;
    leveled = 1;
  }
  if (p->level >= 99) p->exp = 0;
  g_cfg_dirty = 1;
  if (leveled) {
    pet_refresh_player_stats();
    pet_save_cfg();
    if (announce) {
      char msg[128];
      snprintf(msg, sizeof(msg), "Linh Thú %s thăng cấp lên Cấp %d!", g_catalog[cat_idx].name, p->level);
      pet_toast(msg);
      pet_reward_sfx();
    }
  }
}

void nd_pet_on_mob_kill(void) {
  if (!g_inited) return;
  for (int s = 0; s < ND_PET_SLOTS; s++) {
    if (g_slots[s].cat_idx >= 0)
      pet_grant_exp(g_slots[s].cat_idx, 65, 1);
  }
}

static void pet_query_materials(int32_t *out_hncau, int32_t *out_hn, int64_t *out_gold) {
  if (out_hncau) *out_hncau = 0;
  if (out_hn)    *out_hn    = 0;
  if (out_gold)  *out_gold  = 0;
  void *bag = g_env.fn_get_player_bag ? g_env.fn_get_player_bag() : NULL;
  if (alive(bag) && g_env.fn_inv_count_of && g_env.string_new) {
    if (out_hncau) *out_hncau = g_env.fn_inv_count_of(bag, g_env.string_new("Resource"), 2529, NULL);
    if (out_hn)    *out_hn    = g_env.fn_inv_count_of(bag, g_env.string_new("Potion"),   451,  NULL);
  }
  if (out_gold && g_env.fn_get_player_items && g_env.fn_pi_get_purse && g_env.fn_wallet_get_gold) {
    void *pi = g_env.fn_get_player_items();
    void *w  = alive(pi) ? g_env.fn_pi_get_purse(pi, NULL) : NULL;
    if (w) *out_gold = g_env.fn_wallet_get_gold(w, NULL);
  }
}

static void pet_refresh_buffbar(void);
static void pet_refresh_panel(void);
static void pet_ensure_panel(void);
static void pet_dlg_close(void);
static void pet_dlg_show_alert(const char *title, const char *body);
static void pet_dlg_show_confirm(const char *title, const char *body,
                                 NdPetPendKind kind, int arg, int64_t gold_cost);

static void pet_action_feed(int cat_idx, int allow_gold) {
  if (cat_idx < 0 || cat_idx >= g_catalog_count) return;
  if (g_prog[cat_idx].level >= 99) {
    pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", "Linh Thú đã đạt cấp tối đa (Cấp 99).");
    pet_toast("Linh Thú đã đạt cấp tối đa (99).");
    return;
  }
  int32_t hncau = 0, hn = 0; int64_t gold = 0;
  pet_query_materials(&hncau, &hn, &gold);
  void *bag = g_env.fn_get_player_bag ? g_env.fn_get_player_bag() : NULL;
  void *pi  = g_env.fn_get_player_items ? g_env.fn_get_player_items() : NULL;
  void *w   = (alive(pi) && g_env.fn_pi_get_purse) ? g_env.fn_pi_get_purse(pi, NULL) : NULL;

  const int64_t need_gold = 5000;
  int32_t gain = 0;
  const char *used = NULL;
  if (!allow_gold && hncau > 0 && alive(bag) && g_env.fn_inv_remove3) {
    g_env.fn_inv_remove3(bag, g_env.string_new("Resource"), 2529, 1, NULL);
    gain = 2500; used = "1 Hồn Năng Cầu";
  } else if (!allow_gold && hn > 0 && alive(bag) && g_env.fn_inv_remove3) {
    g_env.fn_inv_remove3(bag, g_env.string_new("Potion"), 451, 1, NULL);
    gain = 600; used = "1 Hồn Năng";
  } else if (!allow_gold) {
    char msg[260];
    if (gold >= need_gold) {
      snprintf(msg, sizeof(msg),
               "Không đủ Hồn Năng / Hồn Năng Cầu!\n\nBạn có muốn dùng %lld Ngân lượng\nđể cho %s ăn (+600 EXP) thay thế không?\n(Hiện có: %lld Ngân lượng)",
               (long long)need_gold, g_catalog[cat_idx].name, (long long)gold);
      pet_dlg_show_confirm("THÔNG BÁO HỆ THỐNG", msg, PET_PEND_FEED, cat_idx, need_gold);
    } else {
      snprintf(msg, sizeof(msg),
               "Không đủ Hồn Năng / Hồn Năng Cầu\nvà cũng không đủ Ngân lượng!\n\nCần: 1 Hồn Năng / 1 Hồn Năng Cầu hoặc %lld Ngân lượng.\nHiện có: %d Hồn Năng • %d Hồn Năng Cầu • %lld Ngân lượng.",
               (long long)need_gold, hn, hncau, (long long)gold);
      pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", msg);
      pet_toast("Không đủ Hồn Năng và không đủ 5,000 Ngân lượng.");
    }
    return;
  } else if (w && g_env.fn_wallet_try_spend && g_env.fn_wallet_try_spend(w, need_gold, NULL)) {
    gain = 600; used = "5,000 Ngân lượng";
  } else {
    char msg[220];
    snprintf(msg, sizeof(msg),
             "Không đủ Ngân lượng để thực hiện!\n\nCần: %lld Ngân lượng.\nHiện có: %lld Ngân lượng.",
             (long long)need_gold, (long long)gold);
    pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", msg);
    pet_toast("Không đủ 5,000 Ngân lượng.");
    return;
  }
  int32_t old_lv = g_prog[cat_idx].level;
  pet_grant_exp(cat_idx, gain, 0);
  pet_save_cfg();
  pet_reward_sfx();
  char msg[160];
  if (g_prog[cat_idx].level > old_lv)
    snprintf(msg, sizeof(msg), "Cho ăn (%s): +%d EXP -> THĂNG CẤP %d!", used, gain, g_prog[cat_idx].level);
  else
    snprintf(msg, sizeof(msg), "Cho ăn (%s): +%d EXP cho %s.", used, gain, g_catalog[cat_idx].name);
  pet_toast(msg);
}

static void pet_action_cast_skill(int k, int allow_gold) {
  if (k < 0 || k >= ND_PET_SKILLS) return;
  if (count_active_slots() == 0) {
    pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", "Hãy triệu hồi ít nhất 1 Linh Thú\nđể kích hoạt Kỹ năng Hộ vệ.");
    pet_toast("Hãy triệu hồi ít nhất 1 Linh Thú để dùng Kỹ năng Hộ vệ.");
    return;
  }
  int32_t hncau = 0, hn = 0; int64_t gold = 0;
  pet_query_materials(&hncau, &hn, &gold);
  void *bag = g_env.fn_get_player_bag ? g_env.fn_get_player_bag() : NULL;
  void *pi  = g_env.fn_get_player_items ? g_env.fn_get_player_items() : NULL;
  void *w   = (alive(pi) && g_env.fn_pi_get_purse) ? g_env.fn_pi_get_purse(pi, NULL) : NULL;

  const int64_t need_gold = 1000;
  const char *used = NULL;
  if (!allow_gold && hn > 0 && alive(bag) && g_env.fn_inv_remove3) {
    g_env.fn_inv_remove3(bag, g_env.string_new("Potion"), 451, 1, NULL);
    used = "1 Hồn năng";
  } else if (!allow_gold && hncau > 0 && alive(bag) && g_env.fn_inv_remove3) {
    g_env.fn_inv_remove3(bag, g_env.string_new("Resource"), 2529, 1, NULL);
    used = "1 Hồn Năng Cầu";
  } else if (!allow_gold) {
    char msg[260];
    if (gold >= need_gold) {
      snprintf(msg, sizeof(msg),
               "Không đủ Hồn Năng / Hồn Năng Cầu!\n\nBạn có muốn dùng %lld Ngân lượng\nđể bật [%s] (30 phút) thay thế không?\n(Hiện có: %lld Ngân lượng)",
               (long long)need_gold, k_pet_skills[k].name, (long long)gold);
      pet_dlg_show_confirm("THÔNG BÁO HỆ THỐNG", msg, PET_PEND_SKILL, k, need_gold);
    } else {
      snprintf(msg, sizeof(msg),
               "Không đủ Hồn Năng / Hồn Năng Cầu\nvà cũng không đủ Ngân lượng!\n\nCần: 1 Hồn Năng / 1 Hồn Năng Cầu hoặc %lld Ngân lượng.\nHiện có: %d Hồn Năng • %d Hồn Năng Cầu • %lld Ngân lượng.",
               (long long)need_gold, hn, hncau, (long long)gold);
      pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", msg);
      pet_toast("Không đủ Hồn Năng và không đủ 1,000 Ngân lượng.");
    }
    return;
  } else if (w && g_env.fn_wallet_try_spend && g_env.fn_wallet_try_spend(w, need_gold, NULL)) {
    used = "1,000 Ngân lượng";
  } else {
    char msg[220];
    snprintf(msg, sizeof(msg),
             "Không đủ Ngân lượng để thực hiện!\n\nCần: %lld Ngân lượng.\nHiện có: %lld Ngân lượng.",
             (long long)need_gold, (long long)gold);
    pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", msg);
    pet_toast("Không đủ 1,000 Ngân lượng.");
    return;
  }
  g_skill_rem[k] = ND_PET_SKILL_DUR;
  /* Re-apply directly into native StateSystem so HudBuffBar timer resets cleanly to 30:00 */
  if (g_env.fn_get_player_ss && g_env.fn_ss_remove_state && g_env.fn_ss_apply_skill) {
    void *ss = g_env.fn_get_player_ss();
    void *pcb = g_env.fn_get_player_cb ? g_env.fn_get_player_cb() : NULL;
    if (alive(ss)) {
      g_env.fn_ss_remove_state(ss, k_pet_skills[k].state_id, NULL);
      g_env.fn_ss_apply_skill(ss, k_pet_skills[k].skill_id, 0, pcb, 0u, 0, NULL);
      LOGI("pet", "CastSkill ApplySkill sid=%d state=%d ss=%p",
           k_pet_skills[k].skill_id, k_pet_skills[k].state_id, ss);
    }
  }
  pet_refresh_player_stats();
  pet_sync_exp_boost();
  pet_refresh_buffbar();
  pet_save_cfg();
  pet_reward_sfx();
  char msg[160];
  snprintf(msg, sizeof(msg), "Đã kích hoạt %s (30 phút) • Dùng %s.", k_pet_skills[k].name, used);
  pet_toast(msg);
}

static void pet_action_enhance(int cat_idx, int allow_gold) {
  if (cat_idx < 0 || cat_idx >= g_catalog_count) return;
  NdPetProg *p = &g_prog[cat_idx];
  if (p->enhance >= 15) {
    pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", "Linh Thú đã đạt cường hóa tối đa (+15).");
    pet_toast("Linh Thú đã đạt cường hóa tối đa (+15).");
    return;
  }
  int32_t hncau = 0, hn = 0; int64_t gold = 0;
  pet_query_materials(&hncau, &hn, &gold);
  int32_t need_hn = p->enhance + 1;
  int64_t need_g  = (int64_t)(p->enhance + 1) * 15000;
  void *bag = g_env.fn_get_player_bag ? g_env.fn_get_player_bag() : NULL;
  void *pi  = g_env.fn_get_player_items ? g_env.fn_get_player_items() : NULL;
  void *w   = (alive(pi) && g_env.fn_pi_get_purse) ? g_env.fn_pi_get_purse(pi, NULL) : NULL;

  const char *used = NULL;
  if (!allow_gold && hncau > 0 && alive(bag) && g_env.fn_inv_remove3) {
    g_env.fn_inv_remove3(bag, g_env.string_new("Resource"), 2529, 1, NULL);
    used = "1 Hồn Năng Cầu";
  } else if (!allow_gold && hn >= need_hn && alive(bag) && g_env.fn_inv_remove3) {
    g_env.fn_inv_remove3(bag, g_env.string_new("Potion"), 451, need_hn, NULL);
    used = "Hồn Năng";
  } else if (!allow_gold) {
    char msg[280];
    if (gold >= need_g) {
      snprintf(msg, sizeof(msg),
               "Không đủ Hồn Năng (%d) / Hồn Năng Cầu (1)!\n\nBạn có muốn dùng %lld Ngân lượng\nđể cường hóa %s lên +%d thay thế không?\n(Hiện có: %lld Ngân lượng)",
               need_hn, (long long)need_g, g_catalog[cat_idx].name, p->enhance + 1, (long long)gold);
      pet_dlg_show_confirm("THÔNG BÁO HỆ THỐNG", msg, PET_PEND_ENHANCE, cat_idx, need_g);
    } else {
      snprintf(msg, sizeof(msg),
               "Không đủ Hồn Năng / Hồn Năng Cầu\nvà cũng không đủ Ngân lượng!\n\nCần: %d Hồn Năng / 1 Hồn Năng Cầu hoặc %lld Ngân lượng.\nHiện có: %d Hồn Năng • %d Hồn Năng Cầu • %lld Ngân lượng.",
               need_hn, (long long)need_g, hn, hncau, (long long)gold);
      pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", msg);
      pet_toast("Không đủ Hồn Năng và không đủ Ngân lượng cường hóa.");
    }
    return;
  } else if (w && g_env.fn_wallet_try_spend && g_env.fn_wallet_try_spend(w, need_g, NULL)) {
    used = "Ngân lượng";
  } else {
    char msg[220];
    snprintf(msg, sizeof(msg),
             "Không đủ Ngân lượng để thực hiện!\n\nCần: %lld Ngân lượng.\nHiện có: %lld Ngân lượng.",
             (long long)need_g, (long long)gold);
    pet_dlg_show_alert("THÔNG BÁO HỆ THỐNG", msg);
    pet_toast("Không đủ Ngân lượng cường hóa.");
    return;
  }
  p->enhance++;
  pet_save_cfg();
  pet_refresh_player_stats();
  pet_reward_sfx();
  char msg[160];
  snprintf(msg, sizeof(msg), "Cường hóa %s lên +%d (%s)!", g_catalog[cat_idx].name, p->enhance, used);
  pet_toast(msg);
}

/* Forward decls for UI helpers */
static void *pet_make_tex(void **slot_gc, NdPetCol bg, NdPetCol border);
static void pet_set_txt(void *txt, const char *s);
static void *pet_box_tl(const char *nm, void *parent_rt, void *tex, float x, float y, float w, float h,
                        void **out_ri_gc, void **out_rt_gc);
static void *pet_lbl_tl(const char *nm, void *parent_rt, const char *s, float x, float y, float w, float h,
                        int32_t fsize, int32_t align, int32_t hov, float r, float g, float b, float a);

/* ---- Awaken PC Icon Pack (NDAW01) & NxPetBuffBar Helpers ---- */
static void awaken_load_index(void) {
  if (g_aw_loaded) return;
  g_aw_loaded = 1;
  char path[256];
  pet_path(path, sizeof(path), "data_awaken_icons.bin");
  FILE *fp = fopen(path, "rb");
  if (!fp) { LOGW("pet", "Missing %s", path); return; }
  uint8_t hdr[16];
  if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr) || memcmp(hdr, "NDAW01\0\0", 8) != 0) {
    fclose(fp); return;
  }
  uint32_t cnt = 0;
  memcpy(&cnt, hdr + 8, 4);
  if (cnt == 0 || cnt > ND_AWAKEN_MAX_ICONS) { fclose(fp); return; }
  for (uint32_t i = 0; i < cnt; i++) {
    uint8_t rec[12];
    if (fread(rec, 1, sizeof(rec), fp) != sizeof(rec)) break;
    memcpy(&g_aw_icons[i].skill_id,   rec + 0, 4);
    memcpy(&g_aw_icons[i].png_offset, rec + 4, 4);
    memcpy(&g_aw_icons[i].png_size,   rec + 8, 4);
    g_aw_icons[i].tex_gc = NULL;
    g_aw_icons[i].sp_gc  = NULL;
    g_aw_count++;
  }
  fclose(fp);
  LOGI("pet", "Loaded data_awaken_icons.bin: %d PC icons", g_aw_count);
}

static void *awaken_get_skill_tex(int32_t skill_id) {
  if (!g_inited) return NULL;
  if (!g_aw_loaded) awaken_load_index();
  for (int i = 0; i < g_aw_count; i++) {
    if (g_aw_icons[i].skill_id != skill_id) continue;
    void *tex = gc_get(g_aw_icons[i].tex_gc);
    if (alive(tex)) return tex;
    if (!g_env.fn_ic_load_image || !g_env.byte_cls || !g_env.array_new ||
        !g_env.tex2d_cls || !g_env.object_new || (!g_env.tex_ctor4 && !g_env.tex_ctor2))
      return NULL;
    if (g_aw_icons[i].png_size == 0 || g_aw_icons[i].png_size > 131072u) return NULL;
    char path[256];
    pet_path(path, sizeof(path), "data_awaken_icons.bin");
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    void *arr = g_env.array_new(g_env.byte_cls, g_aw_icons[i].png_size);
    if (!arr) { fclose(fp); return NULL; }
    if (fseek(fp, (long)g_aw_icons[i].png_offset, SEEK_SET) != 0 ||
        fread((uint8_t *)arr + 32, 1, g_aw_icons[i].png_size, fp) != g_aw_icons[i].png_size) {
      fclose(fp); return NULL;
    }
    fclose(fp);
    tex = g_env.object_new(g_env.tex2d_cls);
    if (!tex) return NULL;
    if (g_env.tex_ctor4) g_env.tex_ctor4(tex, 64, 64, 4, 0u, NULL);
    else                 g_env.tex_ctor2(tex, 64, 64, NULL);
    if (g_env.obj_set_hideflags) g_env.obj_set_hideflags(tex, 61, NULL);
    if (g_env.tex_set_wrap)      g_env.tex_set_wrap(tex, 1, NULL);
    if (g_env.fn_ic_load_image(tex, arr, NULL)) {
      gc_set(&g_aw_icons[i].tex_gc, tex);
      return tex;
    }
    return NULL;
  }
  return NULL;
}

void *nd_awaken_get_skill_sprite(int32_t skill_id) {
  if (!g_inited || !g_env.sprite_create3) return NULL;
  if (!g_aw_loaded) awaken_load_index();
  for (int i = 0; i < g_aw_count; i++) {
    if (g_aw_icons[i].skill_id != skill_id) continue;
    void *sp = gc_get(g_aw_icons[i].sp_gc);
    if (alive(sp)) return sp;
    void *tex = awaken_get_skill_tex(skill_id);
    if (!alive(tex)) return NULL;
    sp = g_env.sprite_create3(tex, (NdPetRect){ 0.0f, 0.0f, 64.0f, 64.0f }, (NdPetV2){ 0.5f, 0.5f }, NULL);
    if (alive(sp)) {
      if (g_env.obj_set_hideflags) g_env.obj_set_hideflags(sp, 61, NULL);
      gc_set(&g_aw_icons[i].sp_gc, sp);
      return sp;
    }
    return NULL;
  }
  return NULL;
}

/* Sync all 6 Guardian Buffs directly with native StateSystem / HudBuffBar
 * (native icons, native frame, native countdown timer, native clickable tooltip!) */
static void pet_refresh_buffbar(void) {
  if (!g_inited || !g_env.fn_get_player_ss) return;
  void *ss = g_env.fn_get_player_ss();
  if (!alive(ss)) return;
  void *pcb = g_env.fn_get_player_cb ? g_env.fn_get_player_cb() : NULL;
  int has_pet = (count_active_slots() > 0);
  for (int k = 0; k < ND_PET_SKILLS; k++) {
    int32_t sid = k_pet_skills[k].skill_id;
    int want = (has_pet && g_skill_rem[k] > 0.0f) ? 1 : 0;
    int have = g_env.fn_ss_has_spell ? (g_env.fn_ss_has_spell(ss, sid, NULL) != 0) : 0;
    if (want && !have && g_env.fn_ss_apply_skill) {
      g_env.fn_ss_apply_skill(ss, sid, 0, pcb, 0u, 0, NULL);
      LOGI("pet", "BuffBar ApplySkill sid=%d state=%d rem=%.0fs", sid, k_pet_skills[k].state_id, g_skill_rem[k]);
    } else if (!want && have && g_env.fn_ss_remove_state) {
      g_env.fn_ss_remove_state(ss, k_pet_skills[k].state_id, NULL);
    }
  }
}

void nd_pet_on_buffbar_built(void *parent_rt, float x, float y, float scale) {
  (void)parent_rt; (void)x; (void)y; (void)scale;
  /* Legacy NxPetBuffBar removed: Guardian buffs now render natively inside HudBuffBar! */
  void *old = gc_get(g_bbar_go_gc);
  if (alive(old) && g_env.obj_destroy) g_env.obj_destroy(old, NULL);
  gc_free(&g_bbar_go_gc); gc_free(&g_bbar_rt_gc);
  for (int k = 0; k < ND_PET_SKILLS; k++) {
    gc_free(&g_bbar_slot_go_gc[k]); gc_free(&g_bbar_slot_rt_gc[k]);
    gc_free(&g_bbar_slot_ri_gc[k]); gc_free(&g_bbar_slot_tx_gc[k]);
  }
  pet_refresh_buffbar();
}

/* ---- Icon / Texture / OriginalUi Helpers ---- */
static void *pet_load_png_tex(int32_t model_id, void **tex_gc, int w, int h) {
  void *tex = gc_get(*tex_gc);
  if (alive(tex)) return tex;
  if (!g_env.fn_ic_load_image || !g_env.byte_cls || !g_env.array_new ||
      !g_env.tex2d_cls || !g_env.object_new || (!g_env.tex_ctor4 && !g_env.tex_ctor2))
    return NULL;
  int iidx = find_icon_idx(model_id);
  if (iidx < 0) return NULL;
  const NdPetIconEntry *ic = &g_icons[iidx];
  if (ic->png_size == 0 || ic->png_size > 262144u) return NULL;

  char path[256];
  pet_path(path, sizeof(path), "data_pets_icons.bin");
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  void *arr = g_env.array_new(g_env.byte_cls, ic->png_size);
  if (!arr) { fclose(fp); return NULL; }
  if (fseek(fp, (long)ic->png_offset, SEEK_SET) != 0 ||
      fread((uint8_t *)arr + 32, 1, ic->png_size, fp) != ic->png_size) {
    fclose(fp); return NULL;
  }
  fclose(fp);

  tex = g_env.object_new(g_env.tex2d_cls);
  if (!tex) return NULL;
  if (g_env.tex_ctor4) g_env.tex_ctor4(tex, w, h, 4, 0u, NULL);
  else                 g_env.tex_ctor2(tex, w, h, NULL);
  if (g_env.obj_set_hideflags) g_env.obj_set_hideflags(tex, 61, NULL);
  if (g_env.tex_set_wrap)      g_env.tex_set_wrap(tex, 1, NULL);
  if (g_env.fn_ic_load_image(tex, arr, NULL)) {
    gc_set(tex_gc, tex);
    return tex;
  }
  return NULL;
}

static void *pet_make_tex(void **slot_gc, NdPetCol bg, NdPetCol border) {
  void *tex = gc_get(*slot_gc);
  if (alive(tex)) return tex;
  if (!g_env.tex2d_cls || !g_env.object_new || (!g_env.tex_ctor4 && !g_env.tex_ctor2) ||
      !g_env.tex_set_pixel || (!g_env.tex_apply2 && !g_env.tex_apply0))
    return NULL;
  tex = g_env.object_new(g_env.tex2d_cls);
  if (!tex) return NULL;
  if (g_env.tex_ctor4) g_env.tex_ctor4(tex, 16, 16, 4, 0u, NULL);
  else                 g_env.tex_ctor2(tex, 16, 16, NULL);
  if (g_env.obj_set_hideflags) g_env.obj_set_hideflags(tex, 61, NULL);
  if (g_env.tex_set_filter)    g_env.tex_set_filter(tex, 0, NULL);
  if (g_env.tex_set_wrap)      g_env.tex_set_wrap(tex, 1, NULL);
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++)
      g_env.tex_set_pixel(tex, x, y, (x==0 || x==15 || y==0 || y==15) ? border : bg, NULL);
  if (g_env.tex_apply2) g_env.tex_apply2(tex, 0u, 0u, NULL);
  else                  g_env.tex_apply0(tex, NULL);
  gc_set(slot_gc, tex);
  return tex;
}

static void pet_set_txt(void *txt, const char *s) {
  if (!alive(txt) || !g_env.m_text_set_text || !g_env.string_new || !g_env.runtime_invoke) return;
  void *so = g_env.string_new(s ? s : "");
  if (!so) return;
  void *args[1] = { so }; void *exc = NULL;
  g_env.runtime_invoke(g_env.m_text_set_text, txt, args, &exc);
}
static void pet_set_col(void *txt, float r, float g, float b, float a) {
  if (!alive(txt) || !g_env.m_graphic_set_col || !g_env.runtime_invoke) return;
  float col[4] = { r, g, b, a }; void *args[1] = { col }; void *exc = NULL;
  g_env.runtime_invoke(g_env.m_graphic_set_col, txt, args, &exc);
}
static void pet_style_txt(void *txt, int32_t fsize, int32_t align, int32_t hov, int32_t vov) {
  if (!alive(txt) || !g_env.runtime_invoke) return;
  void *exc = NULL;
  if (g_env.m_text_set_font && g_env.fn_origui_get_main) {
    void *f = g_env.fn_origui_get_main(NULL);
    if (alive(f)) { void *a[1] = { f }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_font, txt, a, &exc); }
  }
  if (g_env.m_text_set_fsize)     { void *a[1] = { &fsize }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_fsize, txt, a, &exc); }
  if (g_env.m_text_set_align)     { void *a[1] = { &align }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_align, txt, a, &exc); }
  if (g_env.m_text_set_hoverflow) { void *a[1] = { &hov };   exc = NULL; g_env.runtime_invoke(g_env.m_text_set_hoverflow, txt, a, &exc); }
  if (g_env.m_text_set_voverflow) { void *a[1] = { &vov };   exc = NULL; g_env.runtime_invoke(g_env.m_text_set_voverflow, txt, a, &exc); }
}

static void *pet_box_tl(const char *nm, void *parent_rt, void *tex, float x, float y, float w, float h,
                        void **out_ri_gc, void **out_rt_gc) {
  if (!g_env.go_cls || !g_env.rawimg_type_obj || !g_env.object_new ||
      !g_env.go_ctor_str || !g_env.go_add_comp || !g_env.gr_get_rt) return NULL;
  void *go = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(go, g_env.string_new(nm), NULL);
  if (!alive(go)) return NULL;
  void *ri = g_env.go_add_comp(go, g_env.rawimg_type_obj, NULL);
  if (!alive(ri)) return NULL;
  if (g_env.gr_set_raycast) g_env.gr_set_raycast(ri, 0u, NULL);
  if (tex && g_env.ri_set_tex) g_env.ri_set_tex(ri, tex, NULL);
  void *rt = g_env.gr_get_rt(ri, NULL);
  if (!alive(rt)) return NULL;
  if (g_env.tf_set_parent) g_env.tf_set_parent(rt, parent_rt, 0u, NULL);
  NdPetV2 tl = { 0.0f, 1.0f };
  if (g_env.rt_set_amin)  g_env.rt_set_amin(rt, tl, NULL);
  if (g_env.rt_set_amax)  g_env.rt_set_amax(rt, tl, NULL);
  if (g_env.rt_set_pivot) g_env.rt_set_pivot(rt, tl, NULL);
  if (g_env.rt_set_apos)  g_env.rt_set_apos(rt, (NdPetV2){ x, -y }, NULL);
  if (g_env.rt_set_size)  g_env.rt_set_size(rt, (NdPetV2){ w, h }, NULL);
  if (out_ri_gc) gc_set(out_ri_gc, ri);
  if (out_rt_gc) gc_set(out_rt_gc, rt);
  return go;
}

static void *pet_lbl_tl(const char *nm, void *parent_rt, const char *s, float x, float y, float w, float h,
                        int32_t fsize, int32_t align, int32_t hov, float r, float g, float b, float a) {
  if (!g_env.go_cls || !g_env.text_type_obj || !g_env.object_new ||
      !g_env.go_ctor_str || !g_env.go_add_comp || !g_env.gr_get_rt) return NULL;
  void *go = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(go, g_env.string_new(nm), NULL);
  if (!alive(go)) return NULL;
  void *tx = g_env.go_add_comp(go, g_env.text_type_obj, NULL);
  if (!alive(tx)) return NULL;
  if (g_env.gr_set_raycast) g_env.gr_set_raycast(tx, 0u, NULL);
  if (g_env.outline_type_obj) g_env.go_add_comp(go, g_env.outline_type_obj, NULL);
  void *rt = g_env.gr_get_rt(tx, NULL);
  if (alive(rt)) {
    if (g_env.tf_set_parent) g_env.tf_set_parent(rt, parent_rt, 0u, NULL);
    NdPetV2 tl = { 0.0f, 1.0f };
    if (g_env.rt_set_amin)  g_env.rt_set_amin(rt, tl, NULL);
    if (g_env.rt_set_amax)  g_env.rt_set_amax(rt, tl, NULL);
    if (g_env.rt_set_pivot) g_env.rt_set_pivot(rt, tl, NULL);
    if (g_env.rt_set_apos)  g_env.rt_set_apos(rt, (NdPetV2){ x, -y }, NULL);
    if (g_env.rt_set_size)  g_env.rt_set_size(rt, (NdPetV2){ w, h }, NULL);
  }
  pet_style_txt(tx, fsize, align, hov, 1);
  pet_set_col(tx, r, g, b, a);
  pet_set_txt(tx, s);
  return tx;
}

static void *pet_lbl_stretch(const char *nm, void *parent_rt, const char *s, int32_t fsize, int32_t align,
                             float pad_x, float r, float g, float b, float a) {
  if (!g_env.go_cls || !g_env.text_type_obj || !g_env.object_new ||
      !g_env.go_ctor_str || !g_env.go_add_comp || !g_env.gr_get_rt) return NULL;
  void *go = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(go, g_env.string_new(nm), NULL);
  if (!alive(go)) return NULL;
  void *tx = g_env.go_add_comp(go, g_env.text_type_obj, NULL);
  if (!alive(tx)) return NULL;
  if (g_env.gr_set_raycast) g_env.gr_set_raycast(tx, 0u, NULL);
  if (g_env.outline_type_obj) g_env.go_add_comp(go, g_env.outline_type_obj, NULL);
  void *rt = g_env.gr_get_rt(tx, NULL);
  if (alive(rt)) {
    if (g_env.tf_set_parent) g_env.tf_set_parent(rt, parent_rt, 0u, NULL);
    if (g_env.rt_set_amin)  g_env.rt_set_amin(rt, (NdPetV2){0,0}, NULL);
    if (g_env.rt_set_amax)  g_env.rt_set_amax(rt, (NdPetV2){1,1}, NULL);
    if (g_env.rt_set_pivot) g_env.rt_set_pivot(rt, (NdPetV2){0.5f,0.5f}, NULL);
    if (g_env.rt_set_omin)  g_env.rt_set_omin(rt, (NdPetV2){pad_x,0}, NULL);
    if (g_env.rt_set_omax)  g_env.rt_set_omax(rt, (NdPetV2){-pad_x,0}, NULL);
  }
  pet_style_txt(tx, fsize, align, 1, 1);
  pet_set_col(tx, r, g, b, a);
  pet_set_txt(tx, s);
  return tx;
}

static void *pet_plate_btn(void *parent_rt, const char *label, float x, float y, float w, float h,
                           uint32_t argb, int32_t fsize, void **out_rt_gc, void **out_txt_gc) {
  void *brt = NULL;
  if (g_env.origui_plate_btn && g_env.string_new) {
    void *btn = g_env.origui_plate_btn(parent_rt, g_env.string_new(""), x, y, w, h, argb, NULL, 1u, NULL);
    if (alive(btn) && g_env.comp_get_tf) brt = g_env.comp_get_tf(btn, NULL);
  }
  if (!alive(brt)) {
    void *fb = pet_make_tex(&g_tex_btn_fb_gc, (NdPetCol){0.22f,0.16f,0.10f,0.96f}, (NdPetCol){0.85f,0.68f,0.30f,1});
    if (pet_box_tl("BtnFb", parent_rt, fb, x, y, w, h, NULL, out_rt_gc)) brt = gc_get(*out_rt_gc);
  } else if (out_rt_gc) gc_set(out_rt_gc, brt);
  if (!alive(brt)) return NULL;
  float r = (float)((argb >> 16) & 0xFF) / 255.0f;
  float g = (float)((argb >>  8) & 0xFF) / 255.0f;
  float b = (float)((argb >>  0) & 0xFF) / 255.0f;
  void *tx = pet_lbl_stretch("Lbl", brt, label, fsize, 4, 4.0f, r, g, b, 1.0f);
  if (out_txt_gc) gc_set(out_txt_gc, tx);
  return brt;
}

static void pet_update_portrait(int32_t model_id) {
  if (model_id == g_portrait_mid) return;
  void *ri = gc_get(g_portrait_ri_gc);
  if (!alive(ri) || !g_env.fn_ic_load_image || !g_env.byte_cls || !g_env.array_new ||
      !g_env.tex2d_cls || !g_env.object_new || (!g_env.tex_ctor4 && !g_env.tex_ctor2)) return;
  int iidx = find_icon_idx(model_id);
  if (iidx < 0) return;
  const NdPetIconEntry *ic = &g_icons[iidx];
  if (ic->png_size == 0 || ic->png_size > 262144u) return;
  char path[256]; pet_path(path, sizeof(path), "data_pets_icons.bin");
  FILE *fp = fopen(path, "rb"); if (!fp) return;
  void *arr = g_env.array_new(g_env.byte_cls, ic->png_size);
  if (!arr) { fclose(fp); return; }
  if (fseek(fp, (long)ic->png_offset, SEEK_SET) != 0 ||
      fread((uint8_t *)arr + 32, 1, ic->png_size, fp) != ic->png_size) { fclose(fp); return; }
  fclose(fp);
  void *tex = gc_get(g_tex_portrait_gc);
  if (!alive(tex)) {
    tex = g_env.object_new(g_env.tex2d_cls);
    if (!tex) return;
    if (g_env.tex_ctor4) g_env.tex_ctor4(tex, 192, 192, 4, 0u, NULL);
    else                 g_env.tex_ctor2(tex, 192, 192, NULL);
    if (g_env.obj_set_hideflags) g_env.obj_set_hideflags(tex, 61, NULL);
    if (g_env.tex_set_wrap)      g_env.tex_set_wrap(tex, 1, NULL);
    gc_set(&g_tex_portrait_gc, tex);
  }
  if (g_env.fn_ic_load_image(tex, arr, NULL)) {
    if (g_env.ri_set_tex) g_env.ri_set_tex(ri, tex, NULL);
    g_portrait_mid = model_id;
  }
}

static void pet_copy_rt_layout(void *dst_rt, void *src_rt) {
  if (!alive(dst_rt) || !alive(src_rt)) return;
  if (g_env.rt_get_amin  && g_env.rt_set_amin)  g_env.rt_set_amin(dst_rt,  g_env.rt_get_amin(src_rt, NULL), NULL);
  if (g_env.rt_get_amax  && g_env.rt_set_amax)  g_env.rt_set_amax(dst_rt,  g_env.rt_get_amax(src_rt, NULL), NULL);
  if (g_env.rt_get_pivot && g_env.rt_set_pivot) g_env.rt_set_pivot(dst_rt, g_env.rt_get_pivot(src_rt, NULL), NULL);
  if (g_env.rt_get_apos  && g_env.rt_set_apos)  g_env.rt_set_apos(dst_rt,  g_env.rt_get_apos(src_rt, NULL), NULL);
  if (g_env.rt_get_size  && g_env.rt_set_size)  g_env.rt_set_size(dst_rt,  g_env.rt_get_size(src_rt, NULL), NULL);
}

static void pet_copy_text_style(void *dst_tx, void *src_tx) {
  if (!alive(dst_tx) || !alive(src_tx) || !g_env.runtime_invoke) return;
  void *exc = NULL;
  if (g_env.text_get_font && g_env.m_text_set_font) {
    void *f = g_env.text_get_font(src_tx, NULL);
    if (alive(f)) { void *a[1] = { f }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_font, dst_tx, a, &exc); }
  }
  if (g_env.text_get_fsize && g_env.m_text_set_fsize) {
    int32_t fs = g_env.text_get_fsize(src_tx, NULL);
    if (fs > 0) { void *a[1] = { &fs }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_fsize, dst_tx, a, &exc); }
  }
  if (g_env.text_get_fstyle && g_env.m_text_set_fstyle) {
    int32_t st = g_env.text_get_fstyle(src_tx, NULL);
    void *a[1] = { &st }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_fstyle, dst_tx, a, &exc);
  }
  if (g_env.text_get_align && g_env.m_text_set_align) {
    int32_t al = g_env.text_get_align(src_tx, NULL);
    void *a[1] = { &al }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_align, dst_tx, a, &exc);
  }
  if (g_env.text_get_bestfit && g_env.m_text_set_bestfit) {
    uint8_t bf = g_env.text_get_bestfit(src_tx, NULL);
    void *a[1] = { &bf }; exc = NULL; g_env.runtime_invoke(g_env.m_text_set_bestfit, dst_tx, a, &exc);
  }
  if (g_env.graphic_get_col && g_env.m_graphic_set_col) {
    NdPetCol col = g_env.graphic_get_col(src_tx, NULL);
    float cf[4] = { col.r, col.g, col.b, col.a };
    void *a[1] = { cf }; exc = NULL; g_env.runtime_invoke(g_env.m_graphic_set_col, dst_tx, a, &exc);
  }
}

/* ---- Sync Đồ Giám Icon, Font & Place Linh Thú Button in MobileHud._menuPage ---- */
typedef struct {
  void *dogiam_btn_tf;
  void *dogiam_im;
  void *dogiam_txt;
  void *dogiam_lbl_rt;
  void *haohuu_btn_tf;
  void *haohuu_icon_rt;
  void *haohuu_txt;
  void *haohuu_lbl_rt;
} MenuIconScan;

static void scan_menu_btn_children(void *btn_tf, void **out_im, void **out_im_rt,
                                   void **out_tx, void **out_tx_rt) {
  if (!alive(btn_tf) || !g_env.tf_get_child_count || !g_env.tf_get_child ||
      !g_env.comp_get_go || !g_env.go_get_comp)
    return;
  int32_t sub = g_env.tf_get_child_count(btn_tf, NULL);
  for (int32_t j = 0; j < sub; j++) {
    void *s_tf = g_env.tf_get_child(btn_tf, j, NULL);
    if (!alive(s_tf)) continue;
    void *s_go = g_env.comp_get_go(s_tf, NULL);
    if (!alive(s_go)) continue;
    if (out_im && !*out_im && g_env.img_type_obj) {
      void *im = g_env.go_get_comp(s_go, g_env.img_type_obj, NULL);
      if (alive(im)) {
        *out_im = im;
        if (out_im_rt) *out_im_rt = s_tf;
      }
    }
    if (out_tx && !*out_tx && g_env.text_type_obj) {
      void *tx = g_env.go_get_comp(s_go, g_env.text_type_obj, NULL);
      if (alive(tx)) {
        *out_tx = tx;
        if (out_tx_rt) *out_tx_rt = s_tf;
      }
    }
  }
}

static void menu_icon_walk(void *tf, int depth, MenuIconScan *st) {
  if (!alive(tf) || depth > 5 || !g_env.tf_get_child_count || !g_env.tf_get_child ||
      !g_env.comp_get_go || !g_env.go_get_comp)
    return;
  if (st->dogiam_btn_tf && st->haohuu_btn_tf) return;
  int32_t cc = g_env.tf_get_child_count(tf, NULL);
  for (int32_t i = 0; i < cc; i++) {
    void *ch = g_env.tf_get_child(tf, i, NULL);
    if (!alive(ch)) continue;
    void *cgo = g_env.comp_get_go(ch, NULL);
    int is_dg = 0, is_hh = 0;
    if (alive(cgo) && g_env.obj_get_name && g_env.str_to_utf8) {
      char nm[96] = {0};
      g_env.str_to_utf8(g_env.obj_get_name(cgo, NULL), nm, sizeof(nm));
      if (strstr(nm, "NxPetHudBtn")) continue;
      if (strstr(nm, "Dress") || strstr(nm, "Gallery") || strstr(nm, "Đồ giám") || strstr(nm, "Đồ Giám"))
        is_dg = 1;
      else if (strstr(nm, "Friend") || strstr(nm, "Hảo hữu") || strstr(nm, "Hảo Hữu"))
        is_hh = 1;
    }
    if (!is_dg && !is_hh && g_env.text_type_obj && g_env.m_text_get_text && g_env.runtime_invoke && g_env.str_to_utf8) {
      int32_t sub = g_env.tf_get_child_count(ch, NULL);
      for (int32_t j = 0; j < sub; j++) {
        void *s_tf = g_env.tf_get_child(ch, j, NULL);
        if (!alive(s_tf)) continue;
        void *s_go = g_env.comp_get_go(s_tf, NULL);
        void *tx = alive(s_go) ? g_env.go_get_comp(s_go, g_env.text_type_obj, NULL) : NULL;
        if (alive(tx)) {
          void *exc = NULL;
          void *so = g_env.runtime_invoke(g_env.m_text_get_text, tx, NULL, &exc);
          if (!exc && so) {
            char tb[96] = {0};
            g_env.str_to_utf8(so, tb, sizeof(tb));
            if (strstr(tb, "giám") || strstr(tb, "Giám") || strstr(tb, "Ngoại")) {
              is_dg = 1;
              break;
            }
            if (strstr(tb, "Hảo") || strstr(tb, "hữu") || strstr(tb, "Hữu")) {
              is_hh = 1;
              break;
            }
          }
        }
      }
    }
    if (is_dg && !st->dogiam_btn_tf) {
      st->dogiam_btn_tf = ch;
      scan_menu_btn_children(ch, &st->dogiam_im, NULL, &st->dogiam_txt, &st->dogiam_lbl_rt);
      if (!st->dogiam_im && alive(cgo) && g_env.img_type_obj)
        st->dogiam_im = g_env.go_get_comp(cgo, g_env.img_type_obj, NULL);
      continue;
    }
    if (is_hh && !st->haohuu_btn_tf) {
      st->haohuu_btn_tf = ch;
      void *hh_im = NULL;
      scan_menu_btn_children(ch, &hh_im, &st->haohuu_icon_rt, &st->haohuu_txt, &st->haohuu_lbl_rt);
      continue;
    }
    menu_icon_walk(ch, depth + 1, st);
  }
}

static void pet_refresh_hud_btn(void);

static void pet_build_menu_btn(void *menu_page_tf, const MenuIconScan *st, NdPetV2 pos) {
  if (!alive(menu_page_tf) || !g_env.go_cls || !g_env.rawimg_type_obj ||
      !g_env.object_new || !g_env.go_ctor_str || !g_env.go_add_comp || !g_env.gr_get_rt)
    return;

  void *old_go = gc_get(g_hud_btn_go_gc);
  if (alive(old_go)) {
    void *old_tf = g_env.go_get_tf ? g_env.go_get_tf(old_go, NULL) : NULL;
    void *old_parent = (alive(old_tf) && g_env.tf_get_parent) ? g_env.tf_get_parent(old_tf, NULL) : NULL;
    if (old_parent == menu_page_tf) {
      if (alive(old_tf) && g_env.rt_set_apos) g_env.rt_set_apos(old_tf, pos, NULL);
      pet_refresh_hud_btn();
      return;
    }
    if (g_env.obj_destroy) g_env.obj_destroy(old_go, NULL);
    gc_free(&g_hud_btn_go_gc); gc_free(&g_hud_btn_rt_gc); gc_free(&g_hud_btn_txt_gc);
  }

  /* Container GameObject + transparent RawImage matching native 64x64 menu button */
  void *go = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(go, g_env.string_new("NxPetHudBtn"), NULL);
  if (!alive(go)) return;
  void *bg = g_env.go_add_comp(go, g_env.rawimg_type_obj, NULL);
  if (!alive(bg)) return;
  if (g_env.gr_set_raycast) g_env.gr_set_raycast(bg, 0u, NULL);
  pet_set_col(bg, 0.0f, 0.0f, 0.0f, 0.0f);
  void *btn_rt = g_env.gr_get_rt(bg, NULL);
  if (!alive(btn_rt)) return;
  if (g_env.tf_set_parent) g_env.tf_set_parent(btn_rt, menu_page_tf, 0u, NULL);

  if (alive(st->haohuu_btn_tf)) {
    pet_copy_rt_layout(btn_rt, st->haohuu_btn_tf);
  } else {
    NdPetV2 half = { 0.5f, 0.5f };
    if (g_env.rt_set_amin)  g_env.rt_set_amin(btn_rt, half, NULL);
    if (g_env.rt_set_amax)  g_env.rt_set_amax(btn_rt, half, NULL);
    if (g_env.rt_set_pivot) g_env.rt_set_pivot(btn_rt, half, NULL);
    if (g_env.rt_set_size)  g_env.rt_set_size(btn_rt, (NdPetV2){ 64.0f, 64.0f }, NULL);
  }
  if (g_env.rt_set_apos) g_env.rt_set_apos(btn_rt, pos, NULL);

  /* Icon child matching native 58x58 icon at (0, 11) */
  void *icon_tex = pet_load_png_tex(ND_PET_ICON_LINHTHU, &g_tex_icon_lt_gc, 128, 128);
  if (!alive(icon_tex)) {
    icon_tex = pet_make_tex(&g_tex_btn_fb_gc, (NdPetCol){0.22f,0.12f,0.08f,0.94f}, (NdPetCol){0.88f,0.70f,0.28f,1});
  }
  void *igo = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(igo, g_env.string_new("Icon"), NULL);
  if (alive(igo)) {
    void *iri = g_env.go_add_comp(igo, g_env.rawimg_type_obj, NULL);
    if (alive(iri)) {
      if (g_env.gr_set_raycast) g_env.gr_set_raycast(iri, 0u, NULL);
      if (icon_tex && g_env.ri_set_tex) g_env.ri_set_tex(iri, icon_tex, NULL);
      void *irt = g_env.gr_get_rt(iri, NULL);
      if (alive(irt)) {
        if (g_env.tf_set_parent) g_env.tf_set_parent(irt, btn_rt, 0u, NULL);
        if (alive(st->haohuu_icon_rt)) {
          pet_copy_rt_layout(irt, st->haohuu_icon_rt);
        } else {
          NdPetV2 half = { 0.5f, 0.5f };
          if (g_env.rt_set_amin)  g_env.rt_set_amin(irt, half, NULL);
          if (g_env.rt_set_amax)  g_env.rt_set_amax(irt, half, NULL);
          if (g_env.rt_set_pivot) g_env.rt_set_pivot(irt, half, NULL);
          if (g_env.rt_set_apos)  g_env.rt_set_apos(irt, (NdPetV2){ 0.0f, 11.0f }, NULL);
          if (g_env.rt_set_size)  g_env.rt_set_size(irt, (NdPetV2){ 58.0f, 58.0f }, NULL);
        }
      }
    }
  }

  /* Label child: clone Hảo Hữu's exact label GameObject to inherit Outline4, Material, font & color */
  void *tx = NULL;
  if (alive(st->haohuu_lbl_rt) && g_env.obj_clone_single && g_env.comp_get_go &&
      g_env.go_get_tf && g_env.go_get_comp && g_env.text_type_obj) {
    void *hh_lgo = g_env.comp_get_go(st->haohuu_lbl_rt, NULL);
    void *lgo = alive(hh_lgo) ? g_env.obj_clone_single(hh_lgo, NULL) : NULL;
    if (alive(lgo)) {
      void *lrt = g_env.go_get_tf(lgo, NULL);
      if (alive(lrt)) {
        if (g_env.tf_set_parent) g_env.tf_set_parent(lrt, btn_rt, 0u, NULL);
        pet_copy_rt_layout(lrt, st->haohuu_lbl_rt);
      }
      tx = g_env.go_get_comp(lgo, g_env.text_type_obj, NULL);
      if (alive(tx)) {
        if (g_env.gr_set_raycast) g_env.gr_set_raycast(tx, 0u, NULL);
        if (g_env.runtime_invoke) {
          int32_t ov = 1; void *a[1] = { &ov }; void *exc = NULL;
          if (g_env.m_text_set_hoverflow) { exc = NULL; g_env.runtime_invoke(g_env.m_text_set_hoverflow, tx, a, &exc); }
          if (g_env.m_text_set_voverflow) { exc = NULL; g_env.runtime_invoke(g_env.m_text_set_voverflow, tx, a, &exc); }
        }
        pet_set_txt(tx, "Linh Thú");
      }
    }
  }
  if (!alive(tx) && g_env.text_type_obj) {
    void *lgo = g_env.object_new(g_env.go_cls);
    g_env.go_ctor_str(lgo, g_env.string_new("Lbl"), NULL);
    if (alive(lgo)) {
      tx = g_env.go_add_comp(lgo, g_env.text_type_obj, NULL);
      if (alive(tx)) {
        if (g_env.gr_set_raycast) g_env.gr_set_raycast(tx, 0u, NULL);
        if (g_env.outline_type_obj) g_env.go_add_comp(lgo, g_env.outline_type_obj, NULL);
        void *lrt = g_env.gr_get_rt(tx, NULL);
        if (alive(lrt)) {
          if (g_env.tf_set_parent) g_env.tf_set_parent(lrt, btn_rt, 0u, NULL);
          if (alive(st->haohuu_lbl_rt)) {
            pet_copy_rt_layout(lrt, st->haohuu_lbl_rt);
          } else {
            NdPetV2 bot = { 0.5f, 0.0f };
            if (g_env.rt_set_amin)  g_env.rt_set_amin(lrt, bot, NULL);
            if (g_env.rt_set_amax)  g_env.rt_set_amax(lrt, bot, NULL);
            if (g_env.rt_set_pivot) g_env.rt_set_pivot(lrt, bot, NULL);
            if (g_env.rt_set_apos)  g_env.rt_set_apos(lrt, (NdPetV2){ 0.0f, 2.0f }, NULL);
            if (g_env.rt_set_size)  g_env.rt_set_size(lrt, (NdPetV2){ 76.0f, 18.0f }, NULL);
          }
        }
        if (alive(st->haohuu_txt)) {
          pet_copy_text_style(tx, st->haohuu_txt);
        } else {
          pet_style_txt(tx, 12, 1, 1, 1);
          pet_set_col(tx, 0.96f, 0.90f, 0.78f, 1.0f);
        }
        if (g_env.runtime_invoke) {
          int32_t ov = 1; void *a[1] = { &ov }; void *exc = NULL;
          if (g_env.m_text_set_hoverflow) { exc = NULL; g_env.runtime_invoke(g_env.m_text_set_hoverflow, tx, a, &exc); }
          if (g_env.m_text_set_voverflow) { exc = NULL; g_env.runtime_invoke(g_env.m_text_set_voverflow, tx, a, &exc); }
        }
        pet_set_txt(tx, "Linh Thú");
      }
    }
  }

  gc_set(&g_hud_btn_go_gc, go);
  gc_set(&g_hud_btn_rt_gc, btn_rt);
  gc_set(&g_hud_btn_txt_gc, tx);
  pet_refresh_hud_btn();
}

void nd_pet_fix_menu_icons(void *menu_root_comp) {
  if (!g_inited || !alive(menu_root_comp) || !g_env.sprite_create3 || !g_env.img_set_sprite)
    return;
  void *sp = gc_get(g_sp_icon_dg_gc);
  if (!alive(sp)) {
    void *tex = pet_load_png_tex(ND_PET_ICON_DOGIAM, &g_tex_icon_dg_gc, 128, 128);
    if (!alive(tex)) return;
    sp = g_env.sprite_create3(tex, (NdPetRect){ 0.0f, 0.0f, 128.0f, 128.0f }, (NdPetV2){ 0.5f, 0.5f }, NULL);
    if (!alive(sp)) return;
    if (g_env.obj_set_hideflags) g_env.obj_set_hideflags(sp, 61, NULL);
    gc_set(&g_sp_icon_dg_gc, sp);
  }
  void *tf = g_env.comp_get_tf ? g_env.comp_get_tf(menu_root_comp, NULL) : NULL;
  if (!alive(tf)) return;
  MenuIconScan st;
  memset(&st, 0, sizeof(st));
  menu_icon_walk(tf, 0, &st);

  int replaced = 0;
  if (alive(st.dogiam_im)) {
    g_env.img_set_sprite(st.dogiam_im, sp, NULL);
    if (g_env.m_graphic_set_col && g_env.runtime_invoke) {
      float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
      void *a[1] = { white }; void *exc = NULL;
      g_env.runtime_invoke(g_env.m_graphic_set_col, st.dogiam_im, a, &exc);
    }
    replaced = 1;
  }

  /* Sync Đồ Giám label font/size/style/color/layout to Hảo Hữu */
  if (alive(st.dogiam_txt) && alive(st.haohuu_txt)) {
    pet_copy_text_style(st.dogiam_txt, st.haohuu_txt);
    if (alive(st.dogiam_lbl_rt) && alive(st.haohuu_lbl_rt))
      pet_copy_rt_layout(st.dogiam_lbl_rt, st.haohuu_lbl_rt);
  }

  /* Place Linh Thú in Row 2 Col 1: aligned horizontally with Hảo Hữu, above Đồ Giám */
  NdPetV2 pos = { 0.0f, 0.0f };
  int built = 0;
  if (alive(st.haohuu_btn_tf) && alive(st.dogiam_btn_tf) && g_env.tf_get_parent && g_env.rt_get_apos) {
    void *mp_hh = g_env.tf_get_parent(st.haohuu_btn_tf, NULL);
    void *mp_dg = g_env.tf_get_parent(st.dogiam_btn_tf, NULL);
    if (alive(mp_hh) && mp_hh == mp_dg) {
      NdPetV2 hh_pos = g_env.rt_get_apos(st.haohuu_btn_tf, NULL);
      NdPetV2 dg_pos = g_env.rt_get_apos(st.dogiam_btn_tf, NULL);
      pos = (NdPetV2){ dg_pos.x, hh_pos.y };
      pet_build_menu_btn(mp_hh, &st, pos);
      built = alive(gc_get(g_hud_btn_go_gc));
    }
  }
  LOGI("pet", "Menu icons synced: dogiam=%d pet_btn=%d hh=%d dg=%d pos=(%.1f,%.1f)",
       replaced, built, alive(st.haohuu_btn_tf), alive(st.dogiam_btn_tf), pos.x, pos.y);
}

/* ---- UI Refresh & Window Builder ---- */
static int pet_hit_rt(void *rt_gc, float ux, float uy) {
  void *rt = gc_get(rt_gc);
  if (!alive(rt) || !g_env.rt_world_corners || !g_env.vec3_cls || !g_env.array_new) return 0;
  void *arr = gc_get(g_corners_gc);
  if (!arr) { arr = g_env.array_new(g_env.vec3_cls, 4); if (!arr) return 0; gc_set(&g_corners_gc, arr); }
  g_env.rt_world_corners(rt, arr, NULL);
  const NdPetV3 *c = (const NdPetV3 *)((const uint8_t *)arr + 32);
  float minx = fminf(fminf(c[0].x, c[1].x), fminf(c[2].x, c[3].x));
  float maxx = fmaxf(fmaxf(c[0].x, c[1].x), fmaxf(c[2].x, c[3].x));
  float miny = fminf(fminf(c[0].y, c[1].y), fminf(c[2].y, c[3].y));
  float maxy = fmaxf(fmaxf(c[0].y, c[1].y), fmaxf(c[2].y, c[3].y));
  return (ux >= minx && ux <= maxx && uy >= miny && uy <= maxy) ? 1 : 0;
}
static int pet_page_count(void) {
  int p = (g_catalog_count + ND_PET_ROWS_PER_PAGE - 1) / ND_PET_ROWS_PER_PAGE;
  return (p < 1) ? 1 : p;
}

static int pet_hud_btn_hit(float ux, float uy) {
  void *go = gc_get(g_hud_btn_go_gc);
  if (!alive(go)) return 0;
  if (g_env.go_active_hier && !g_env.go_active_hier(go, NULL)) return 0;
  return pet_hit_rt(g_hud_btn_rt_gc, ux, uy);
}

static void pet_refresh_hud_btn(void) {
  void *tx = gc_get(g_hud_btn_txt_gc);
  if (!alive(tx)) return;
  int ac = count_active_slots();
  char buf[32];
  if (ac > 0) snprintf(buf, sizeof(buf), "Linh Thú (%d)", ac);
  else        snprintf(buf, sizeof(buf), "Linh Thú");
  pet_set_txt(tx, buf);
}

static void pet_refresh_panel(void) {
  pet_refresh_hud_btn();
  if (!alive(gc_get(g_panel_canvas_go_gc))) return;

  int ac = count_active_slots();
  char title[128];
  snprintf(title, sizeof(title), "LINH THÚ (%d)   •   Đang gọi: %d/%d   •   [L] Đóng", g_catalog_count, ac, ND_PET_SLOTS);
  pet_set_txt(gc_get(g_title_txt_gc), title);

  void *t_row = pet_make_tex(&g_tex_row_gc, (NdPetCol){0.11f,0.09f,0.07f,0.86f}, (NdPetCol){0.34f,0.27f,0.16f,0.65f});
  void *t_sel = pet_make_tex(&g_tex_sel_gc, (NdPetCol){0.46f,0.33f,0.11f,0.96f}, (NdPetCol){1.00f,0.84f,0.30f,1.00f});
  void *t_act = pet_make_tex(&g_tex_act_gc, (NdPetCol){0.12f,0.30f,0.16f,0.94f}, (NdPetCol){0.48f,0.92f,0.52f,1.00f});

  /* 3 Slot Tabs */
  for (int s = 0; s < ND_PET_SLOTS; s++) {
    int is_cur = (s == g_ui_slot);
    int has = (g_cfg_slots[s] != 0);
    if (alive(gc_get(g_slot_ri_gc[s])) && g_env.ri_set_tex)
      g_env.ri_set_tex(gc_get(g_slot_ri_gc[s]), is_cur ? t_sel : (has ? t_act : t_row), NULL);
    char sbuf[48];
    if (has) {
      int ci = find_cat_idx(g_cfg_slots[s]);
      snprintf(sbuf, sizeof(sbuf), "Ô %d: Cấp %d +%d", s + 1, ci >= 0 ? g_prog[ci].level : 1, ci >= 0 ? g_prog[ci].enhance : 0);
    } else {
      snprintf(sbuf, sizeof(sbuf), "Ô %d: Trống", s + 1);
    }
    pet_set_txt(gc_get(g_slot_txt_gc[s]), sbuf);
    pet_set_col(gc_get(g_slot_txt_gc[s]), is_cur ? 1.0f : (has ? 0.64f : 0.86f), is_cur ? 0.94f : (has ? 1.0f : 0.80f), is_cur ? 0.56f : 0.70f, 1.0f);
  }

  /* 8 Pet List Rows */
  int base = g_ui_page * ND_PET_ROWS_PER_PAGE;
  for (int i = 0; i < ND_PET_ROWS_PER_PAGE; i++) {
    int idx = base + i;
    void *rt = gc_get(g_row_rt_gc[i]);
    void *rgo = (alive(rt) && g_env.comp_get_go) ? g_env.comp_get_go(rt, NULL) : NULL;
    if (idx >= g_catalog_count) {
      if (alive(rgo) && g_env.go_set_active) g_env.go_set_active(rgo, 0u, NULL);
      continue;
    }
    if (alive(rgo) && g_env.go_set_active) g_env.go_set_active(rgo, 1u, NULL);
    const NdPetCatEntry *e = &g_catalog[idx];
    const NdPetProg *p = &g_prog[idx];
    int sl_idx = find_slot_of_model(e->model_id);
    int is_sel = (i == g_ui_sel);
    if (alive(gc_get(g_row_ri_gc[i])) && g_env.ri_set_tex)
      g_env.ri_set_tex(gc_get(g_row_ri_gc[i]), is_sel ? t_sel : (sl_idx >= 0 ? t_act : t_row), NULL);
    char line[128];
    if (sl_idx >= 0)
      snprintf(line, sizeof(line), "%02d. %s [★%d]", idx + 1, e->name, sl_idx + 1);
    else if (p->level > 1 || p->enhance > 0)
      snprintf(line, sizeof(line), "%02d. %s [Lv%d +%d]", idx + 1, e->name, p->level, p->enhance);
    else
      snprintf(line, sizeof(line), "%02d. %s", idx + 1, e->name);
    pet_set_txt(gc_get(g_row_txt_gc[i]), line);
    if (is_sel)          pet_set_col(gc_get(g_row_txt_gc[i]), 1.00f, 0.94f, 0.58f, 1.0f);
    else if (sl_idx >= 0) pet_set_col(gc_get(g_row_txt_gc[i]), 0.62f, 1.00f, 0.66f, 1.0f);
    else                 pet_set_col(gc_get(g_row_txt_gc[i]), 0.94f, 0.89f, 0.80f, 1.0f);
  }

  /* Preview & Per-Pet Stats */
  int sel_idx = base + g_ui_sel;
  if (sel_idx >= 0 && sel_idx < g_catalog_count) {
    const NdPetCatEntry *se = &g_catalog[sel_idx];
    const NdPetProg *sp = &g_prog[sel_idx];
    NdPetBonus pb; int32_t patk = 0;
    pet_calc_stats(sel_idx, &pb, &patk);
    pet_update_portrait(se->model_id);
    pet_set_txt(gc_get(g_preview_name_gc), se->name);
    char meta[140];
    snprintf(meta, sizeof(meta), "%s  •  Cấp %d (+%d)\nKinh nghiệm: %d / %d",
             pet_tier_name(pet_tier(se->model_id)), sp->level, sp->enhance,
             sp->exp, sp->level >= 99 ? 0 : pet_exp_needed(sp->level));
    pet_set_txt(gc_get(g_preview_meta_gc), meta);
    char st[360];
    snprintf(st, sizeof(st),
             "Sát thương Linh Thú: %d   •   Chí mạng: +%.1f%%\nSinh mệnh: +%d   •   Nội công: +%d\nCông Vật Lý: +%.0f   •   Công Khí Công: +%.0f\nPhòng thủ: +%.0f   •   Chính xác: +%.0f   •   Né tránh: +%.0f",
             patk, (double)(pb.crit * 100.0f), pb.hp, pb.mp, pb.atk_phys, pb.atk_chi, pb.def_phys, pb.hit, pb.dodge);
    pet_set_txt(gc_get(g_preview_stats_gc), st);
  }

  /* Total Active Character Bonus Strip */
  NdPetBonus tot; nd_pet_get_total_bonus(&tot);
  char tbuf[220];
  snprintf(tbuf, sizeof(tbuf),
           "Cộng nhân vật (%d/3): Sinh mệnh +%d • Nội công +%d\nCông kích +%.0f • Phòng thủ +%.0f • Chí mạng +%.1f%%",
           ac, tot.hp, tot.mp, tot.atk_phys, tot.def_phys, (double)(tot.crit * 100.0f));
  pet_set_txt(gc_get(g_total_bonus_gc), tbuf);

  /* Pagination */
  char pbuf[24];
  snprintf(pbuf, sizeof(pbuf), "%d / %d", g_ui_page + 1, pet_page_count());
  pet_set_txt(gc_get(g_page_txt_gc), pbuf);

  /* Checkboxes & Size */
  char abuf[48], lbuf[48], szbuf[40];
  snprintf(abuf, sizeof(abuf), "[%s] Tự đánh", g_cfg_auto_attack ? "✓" : " ");
  snprintf(lbuf, sizeof(lbuf), "[%s] Tự nhặt", g_cfg_auto_loot   ? "✓" : " ");
  snprintf(szbuf, sizeof(szbuf), "Cỡ: %s [R]", k_scale_names[g_cfg_scale_idx]);
  pet_set_txt(gc_get(g_btn_atk_txt_gc), abuf);
  pet_set_col(gc_get(g_btn_atk_txt_gc), g_cfg_auto_attack ? 0.62f : 0.88f, g_cfg_auto_attack ? 1.0f : 0.62f, g_cfg_auto_attack ? 0.64f : 0.60f, 1.0f);
  pet_set_txt(gc_get(g_btn_loot_txt_gc), lbuf);
  pet_set_col(gc_get(g_btn_loot_txt_gc), g_cfg_auto_loot ? 0.62f : 0.88f, g_cfg_auto_loot ? 1.0f : 0.62f, g_cfg_auto_loot ? 0.64f : 0.60f, 1.0f);
  pet_set_txt(gc_get(g_btn_size_txt_gc), szbuf);

  /* Feed / Enhance material hints */
  int32_t hncau = 0, hn = 0; int64_t gold = 0;
  pet_query_materials(&hncau, &hn, &gold);
  int32_t enh = (sel_idx >= 0 && sel_idx < g_catalog_count) ? g_prog[sel_idx].enhance : 0;
  char fbuf[64], ebuf[64];
  if (hncau > 0) snprintf(fbuf, sizeof(fbuf), "[X] Hồn Năng (Cầu: %d)", hncau);
  else if (hn > 0) snprintf(fbuf, sizeof(fbuf), "[X] Hồn Năng (%d)", hn);
  else snprintf(fbuf, sizeof(fbuf), "[X] Cho ăn (5k Vàng)");
  if (enh >= 15) snprintf(ebuf, sizeof(ebuf), "[Y] Cường hóa TỐI ĐA");
  else if (hncau > 0) snprintf(ebuf, sizeof(ebuf), "[Y] Cường hóa (1 Cầu)");
  else snprintf(ebuf, sizeof(ebuf), "[Y] Cường hóa (%dk Vàng)", (enh + 1) * 15);
  pet_set_txt(gc_get(g_btn_feed_txt_gc), fbuf);
  pet_set_txt(gc_get(g_btn_enh_txt_gc), ebuf);

  char smbuf[48], dmbuf[32];
  snprintf(smbuf, sizeof(smbuf), "Triệu hồi → Ô %d [A]", g_ui_slot + 1);
  snprintf(dmbuf, sizeof(dmbuf), "Cất Ô %d", g_ui_slot + 1);
  pet_set_txt(gc_get(g_btn_summ_txt_gc), smbuf);
  pet_set_txt(gc_get(g_btn_dism_txt_gc), dmbuf);

  /* Right-column tab highlights & pane visibility */
  int active_sk = 0;
  for (int k = 0; k < ND_PET_SKILLS; k++) if (g_skill_rem[k] > 0.0f) active_sk++;
  char sktab[48];
  if (active_sk > 0) snprintf(sktab, sizeof(sktab), "Kỹ năng Hộ vệ (%d/%d)", active_sk, ND_PET_SKILLS);
  else               snprintf(sktab, sizeof(sktab), "Kỹ năng Hộ vệ");
  pet_set_txt(gc_get(g_tab_skill_txt_gc), sktab);

  int is_info = (g_ui_right_tab == 0);
  if (alive(gc_get(g_tab_info_ri_gc)) && g_env.ri_set_tex)
    g_env.ri_set_tex(gc_get(g_tab_info_ri_gc), is_info ? t_sel : t_row, NULL);
  if (alive(gc_get(g_tab_skill_ri_gc)) && g_env.ri_set_tex)
    g_env.ri_set_tex(gc_get(g_tab_skill_ri_gc), !is_info ? t_sel : (active_sk > 0 ? t_act : t_row), NULL);
  pet_set_col(gc_get(g_tab_info_txt_gc), is_info ? 1.0f : 0.86f, is_info ? 0.94f : 0.80f, is_info ? 0.56f : 0.70f, 1.0f);
  pet_set_col(gc_get(g_tab_skill_txt_gc), !is_info ? 1.0f : (active_sk > 0 ? 0.64f : 0.86f), !is_info ? 0.94f : (active_sk > 0 ? 1.0f : 0.80f), !is_info ? 0.56f : 0.70f, 1.0f);

  void *ipgo = gc_get(g_info_pane_go_gc);
  void *spgo = gc_get(g_skill_pane_go_gc);
  if (alive(ipgo) && g_env.go_set_active) g_env.go_set_active(ipgo, is_info ? 1u : 0u, NULL);
  if (alive(spgo) && g_env.go_set_active) g_env.go_set_active(spgo, is_info ? 0u : 1u, NULL);

  /* Skill Cards (2x3 PC Guardian Skill grid) */
  for (int k = 0; k < ND_PET_SKILLS; k++) {
    int on = (g_skill_rem[k] > 0.0f);
    int is_ksel = (k == g_ui_skill_sel);
    if (alive(gc_get(g_skill_card_ri_gc[k])) && g_env.ri_set_tex)
      g_env.ri_set_tex(gc_get(g_skill_card_ri_gc[k]), is_ksel ? t_sel : (on ? t_act : t_row), NULL);
    char hbuf[96];
    if (on) {
      int sec = (int)ceilf(g_skill_rem[k]);
      if (sec < 0) sec = 0;
      snprintf(hbuf, sizeof(hbuf), "%s\n%02d:%02d", k_pet_skills[k].name, sec / 60, sec % 60);
      pet_set_col(gc_get(g_skill_card_hdr_gc[k]), 0.62f, 1.00f, 0.66f, 1.0f);
    } else {
      snprintf(hbuf, sizeof(hbuf), "%s\n[1 Hồn năng]", k_pet_skills[k].name);
      pet_set_col(gc_get(g_skill_card_hdr_gc[k]), is_ksel ? 1.00f : 0.98f, is_ksel ? 0.92f : 0.86f, is_ksel ? 0.56f : 0.48f, 1.0f);
    }
    pet_set_txt(gc_get(g_skill_card_hdr_gc[k]), hbuf);
    pet_set_txt(gc_get(g_skill_card_desc_gc[k]), k_pet_skills[k].desc);
  }
  char ftr[220];
  snprintf(ftr, sizeof(ftr),
           "Hồn Năng: %d  •  Hồn Năng Cầu: %d  •  Đang bật: %d/%d kỹ năng\nChạm ô hoặc nhấn [A] để bật / gia hạn 30 phút  •  [-] Đổi tab",
           hn, hncau, active_sk, ND_PET_SKILLS);
  pet_set_txt(gc_get(g_skill_footer_gc), ftr);
}

static void pet_clear_ui_refs(void) {
  void *cgo = gc_get(g_panel_canvas_go_gc);
  if (alive(cgo) && g_env.obj_destroy) g_env.obj_destroy(cgo, NULL);
  gc_free(&g_hud_root_gc); gc_free(&g_hud_btn_go_gc); gc_free(&g_hud_btn_rt_gc); gc_free(&g_hud_btn_txt_gc);
  gc_free(&g_panel_canvas_go_gc); gc_free(&g_panel_box_rt_gc); gc_free(&g_title_txt_gc); gc_free(&g_close_rt_gc);
  for (int s = 0; s < ND_PET_SLOTS; s++) { gc_free(&g_slot_rt_gc[s]); gc_free(&g_slot_ri_gc[s]); gc_free(&g_slot_txt_gc[s]); }
  for (int i = 0; i < ND_PET_ROWS_PER_PAGE; i++) { gc_free(&g_row_rt_gc[i]); gc_free(&g_row_ri_gc[i]); gc_free(&g_row_txt_gc[i]); }
  gc_free(&g_portrait_ri_gc); gc_free(&g_preview_name_gc); gc_free(&g_preview_meta_gc);
  gc_free(&g_preview_stats_gc); gc_free(&g_total_bonus_gc);
  gc_free(&g_btn_prev_rt_gc); gc_free(&g_btn_next_rt_gc); gc_free(&g_page_txt_gc);
  gc_free(&g_btn_atk_rt_gc); gc_free(&g_btn_atk_txt_gc);
  gc_free(&g_btn_loot_rt_gc); gc_free(&g_btn_loot_txt_gc);
  gc_free(&g_btn_size_rt_gc); gc_free(&g_btn_size_txt_gc);
  gc_free(&g_btn_feed_rt_gc); gc_free(&g_btn_feed_txt_gc);
  gc_free(&g_btn_enh_rt_gc); gc_free(&g_btn_enh_txt_gc);
  gc_free(&g_btn_summ_rt_gc); gc_free(&g_btn_summ_txt_gc);
  gc_free(&g_btn_dism_rt_gc); gc_free(&g_btn_dism_txt_gc);
  gc_free(&g_btn_dismall_rt_gc);
  gc_free(&g_tab_info_rt_gc); gc_free(&g_tab_info_ri_gc); gc_free(&g_tab_info_txt_gc);
  gc_free(&g_tab_skill_rt_gc); gc_free(&g_tab_skill_ri_gc); gc_free(&g_tab_skill_txt_gc);
  gc_free(&g_info_pane_go_gc); gc_free(&g_skill_pane_go_gc);
  for (int k = 0; k < ND_PET_SKILLS; k++) {
    gc_free(&g_skill_card_rt_gc[k]); gc_free(&g_skill_card_ri_gc[k]);
    gc_free(&g_skill_card_ic_gc[k]); gc_free(&g_skill_card_hdr_gc[k]);
    gc_free(&g_skill_card_desc_gc[k]);
  }
  gc_free(&g_skill_footer_gc);
  gc_free(&g_dlg_go_gc); gc_free(&g_dlg_title_gc); gc_free(&g_dlg_body_gc);
  gc_free(&g_dlg_ok_rt_gc); gc_free(&g_dlg_ok_txt_gc);
  gc_free(&g_dlg_cancel_rt_gc); gc_free(&g_dlg_cancel_go_gc); gc_free(&g_dlg_cancel_txt_gc);
  g_dlg_mode = PET_DLG_NONE;
  g_dlg_pend_kind = PET_PEND_NONE;
  void *bgo = gc_get(g_bbar_go_gc);
  if (alive(bgo) && g_env.obj_destroy) g_env.obj_destroy(bgo, NULL);
  gc_free(&g_bbar_go_gc); gc_free(&g_bbar_rt_gc);
  for (int k = 0; k < ND_PET_SKILLS; k++) {
    gc_free(&g_bbar_slot_go_gc[k]); gc_free(&g_bbar_slot_rt_gc[k]);
    gc_free(&g_bbar_slot_ri_gc[k]); gc_free(&g_bbar_slot_tx_gc[k]);
  }
  g_portrait_mid = -999;
  g_ui_open = 0;
  g_touch_block_until = 0.0f;
}

static void pet_build_hud_btn(void *root_rt) {
  if (!alive(root_rt)) return;
  void *icon_tex = pet_load_png_tex(ND_PET_ICON_LINHTHU, &g_tex_icon_lt_gc, 128, 128);
  if (!alive(icon_tex)) {
    icon_tex = pet_make_tex(&g_tex_btn_fb_gc, (NdPetCol){0.22f,0.12f,0.08f,0.94f}, (NdPetCol){0.88f,0.70f,0.28f,1});
  }
  void *go = pet_box_tl("NxPetHudBtn", root_rt, icon_tex, 0, 0, 62.0f, 62.0f, NULL, &g_hud_btn_rt_gc);
  if (!go) return;
  void *rt = gc_get(g_hud_btn_rt_gc);
  /* Place right beside Túi Đồ in matching circular medallion row */
  NdPetV2 tr = { 1.0f, 1.0f };
  if (g_env.rt_set_amin)  g_env.rt_set_amin(rt, tr, NULL);
  if (g_env.rt_set_amax)  g_env.rt_set_amax(rt, tr, NULL);
  if (g_env.rt_set_pivot) g_env.rt_set_pivot(rt, tr, NULL);
  if (g_env.rt_set_apos)  g_env.rt_set_apos(rt, (NdPetV2){ -202.0f, -252.0f }, NULL);
  if (g_env.rt_set_size)  g_env.rt_set_size(rt, (NdPetV2){ 62.0f, 62.0f }, NULL);
  gc_set(&g_hud_btn_go_gc, go);
  void *tx = pet_lbl_tl("Lbl", rt, "Linh Thú", -14.0f, 60.0f, 90.0f, 22.0f, 15, 4, 1, 0.98f, 0.92f, 0.78f, 1.0f);
  gc_set(&g_hud_btn_txt_gc, tx);
  pet_refresh_hud_btn();
}

static void *pet_make_pane(const char *name, void *parent_rt, void **out_go_gc) {
  void *go = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(go, g_env.string_new(name), NULL);
  void *ri = g_env.go_add_comp(go, g_env.rawimg_type_obj, NULL);
  if (g_env.gr_set_raycast) g_env.gr_set_raycast(ri, 0u, NULL);
  void *bt = pet_make_tex(&g_tex_win_fb_gc, (NdPetCol){0,0,0,0}, (NdPetCol){0,0,0,0});
  if (bt && g_env.ri_set_tex) g_env.ri_set_tex(ri, bt, NULL);
  void *rt = g_env.gr_get_rt(ri, NULL);
  if (g_env.tf_set_parent) g_env.tf_set_parent(rt, parent_rt, 0u, NULL);
  if (g_env.rt_set_amin)   g_env.rt_set_amin(rt, (NdPetV2){0,0}, NULL);
  if (g_env.rt_set_amax)   g_env.rt_set_amax(rt, (NdPetV2){1,1}, NULL);
  if (g_env.rt_set_omin)   g_env.rt_set_omin(rt, (NdPetV2){0,0}, NULL);
  if (g_env.rt_set_omax)   g_env.rt_set_omax(rt, (NdPetV2){0,0}, NULL);
  if (out_go_gc) gc_set(out_go_gc, go);
  return rt;
}

static void pet_ensure_panel(void) {
  if (alive(gc_get(g_panel_canvas_go_gc))) return;
  if (!g_env.origui_make_canvas || !g_env.go_cls || !g_env.rawimg_type_obj ||
      !g_env.go_ctor_str || !g_env.go_add_comp || !g_env.gr_get_rt) return;

  void *canvas = g_env.origui_make_canvas(g_env.string_new("NxPetCanvas"), 48, NULL);
  if (!alive(canvas)) return;
  void *canvas_tf = g_env.comp_get_tf ? g_env.comp_get_tf(canvas, NULL) : NULL;
  void *canvas_go = g_env.comp_get_go ? g_env.comp_get_go(canvas, NULL) : NULL;
  if (!alive(canvas_tf) || !alive(canvas_go)) return;
  gc_set(&g_panel_canvas_go_gc, canvas_go);

  int32_t sw = 1280, sh = 720;
  if (g_env.fn_get_screen_wh) g_env.fn_get_screen_wh(&sw, &sh);
  if (sw < 640) sw = 1280; if (sh < 360) sh = 720;
  float box_scale = fminf(((float)sw * 0.85f) / ND_PET_WIN_W, ((float)sh * 0.85f) / ND_PET_WIN_H);
  if (box_scale < 0.85f) box_scale = 0.85f;
  if (box_scale > 2.20f) box_scale = 2.20f;

  void *bgo = g_env.object_new(g_env.go_cls);
  g_env.go_ctor_str(bgo, g_env.string_new("NxPetBox"), NULL);
  void *bri = g_env.go_add_comp(bgo, g_env.rawimg_type_obj, NULL);
  if (g_env.gr_set_raycast) g_env.gr_set_raycast(bri, 0u, NULL);
  void *bt = pet_make_tex(&g_tex_win_fb_gc, (NdPetCol){0,0,0,0}, (NdPetCol){0,0,0,0});
  if (bt && g_env.ri_set_tex) g_env.ri_set_tex(bri, bt, NULL);
  void *box_rt = g_env.gr_get_rt(bri, NULL);
  if (g_env.tf_set_parent)      g_env.tf_set_parent(box_rt, canvas_tf, 0u, NULL);
  NdPetV2 half = { 0.5f, 0.5f };
  if (g_env.rt_set_amin)        g_env.rt_set_amin(box_rt, half, NULL);
  if (g_env.rt_set_amax)        g_env.rt_set_amax(box_rt, half, NULL);
  if (g_env.rt_set_pivot)       g_env.rt_set_pivot(box_rt, half, NULL);
  if (g_env.rt_set_apos)        g_env.rt_set_apos(box_rt, (NdPetV2){ -56.0f, -20.0f }, NULL);
  if (g_env.rt_set_size)        g_env.rt_set_size(box_rt, (NdPetV2){ND_PET_WIN_W, ND_PET_WIN_H}, NULL);
  if (g_env.tf_set_local_scale) g_env.tf_set_local_scale(box_rt, (NdPetV3){box_scale, box_scale, 1.0f}, NULL);
  gc_set(&g_panel_box_rt_gc, box_rt);

  if (g_env.origui_window_back) g_env.origui_window_back(box_rt, ND_PET_WIN_W, ND_PET_WIN_H, NULL);
  if (g_env.origui_frame) {
    g_env.origui_frame(box_rt, 0xFFE0B454u, 0, 0, ND_PET_WIN_W, ND_PET_WIN_H, NULL);
    g_env.origui_frame(box_rt, 0xA06E5224u, 3, 3, ND_PET_WIN_W - 3, ND_PET_WIN_H - 3, NULL);
  }
  if (g_env.origui_fill) {
    g_env.origui_fill(box_rt, 0xEA17100Bu, 3, 3, ND_PET_WIN_W - 6, 44, NULL);
    g_env.origui_fill(box_rt, 0xFFE0B454u, 4, 47, ND_PET_WIN_W - 8, 2.0f, NULL);
  }
  gc_set(&g_title_txt_gc, pet_lbl_tl("Title", box_rt, "LINH THÚ  •  HỆ THỐNG HỘ VỆ", 18, 5, 780, 38, 24, 3, 1, 1.0f, 0.90f, 0.48f, 1.0f));
  pet_plate_btn(box_rt, "✕", ND_PET_WIN_W - 50.0f, 6.0f, 42.0f, 36.0f, 0xFFFFE8A0u, 22, &g_close_rt_gc, NULL);

  /* Left column: 3 Slot Tabs + 7 tall spacious rows + Pagination */
  void *t_row = pet_make_tex(&g_tex_row_gc, (NdPetCol){0.11f,0.09f,0.07f,0.90f}, (NdPetCol){0.42f,0.33f,0.19f,0.75f});
  for (int s = 0; s < ND_PET_SLOTS; s++) {
    char sn[16]; snprintf(sn, sizeof(sn), "Slot%d", s);
    float sx = 14.0f + (float)s * 129.0f;
    pet_box_tl(sn, box_rt, t_row, sx, 56.0f, 122.0f, 36.0f, &g_slot_ri_gc[s], &g_slot_rt_gc[s]);
    gc_set(&g_slot_txt_gc[s], pet_lbl_stretch("T", gc_get(g_slot_rt_gc[s]), "", 17, 4, 2.0f, 0.96f, 0.91f, 0.82f, 1.0f));
  }
  if (g_env.origui_fill)  g_env.origui_fill(box_rt, 0xD80A0806u, 14, 100, 380, 396, NULL);
  if (g_env.origui_frame) g_env.origui_frame(box_rt, 0xFF9A7840u, 14, 100, 394, 496, NULL);
  for (int i = 0; i < ND_PET_ROWS_PER_PAGE; i++) {
    char rn[16]; snprintf(rn, sizeof(rn), "Row%d", i);
    pet_box_tl(rn, box_rt, t_row, 20.0f, 107.0f + (float)i * 55.0f, 368.0f, 50.0f, &g_row_ri_gc[i], &g_row_rt_gc[i]);
    gc_set(&g_row_txt_gc[i], pet_lbl_stretch("T", gc_get(g_row_rt_gc[i]), "", 18, 3, 10.0f, 0.96f, 0.91f, 0.82f, 1.0f));
  }
  pet_plate_btn(box_rt, "< Trước", 14, 506, 122, 44, 0xFFF5E6C8u, 18, &g_btn_prev_rt_gc, NULL);
  gc_set(&g_page_txt_gc, pet_lbl_tl("Pg", box_rt, "1 / 7", 140, 506, 128, 44, 20, 4, 1, 1.00f, 0.88f, 0.50f, 1.0f));
  pet_plate_btn(box_rt, "Sau >", 272, 506, 122, 44, 0xFFF5E6C8u, 18, &g_btn_next_rt_gc, NULL);

  /* Right column: 2 Tab Buttons + InfoPane + SkillPane */
  pet_box_tl("TabInfo",  box_rt, t_row, 408.0f, 56.0f, 215.0f, 36.0f, &g_tab_info_ri_gc,  &g_tab_info_rt_gc);
  gc_set(&g_tab_info_txt_gc,  pet_lbl_stretch("T", gc_get(g_tab_info_rt_gc),  "Thông tin",      18, 4, 2.0f, 1.0f, 0.94f, 0.56f, 1.0f));
  pet_box_tl("TabSkill", box_rt, t_row, 631.0f, 56.0f, 215.0f, 36.0f, &g_tab_skill_ri_gc, &g_tab_skill_rt_gc);
  gc_set(&g_tab_skill_txt_gc, pet_lbl_stretch("T", gc_get(g_tab_skill_rt_gc), "Kỹ năng Hộ vệ",  18, 4, 2.0f, 0.88f, 0.82f, 0.72f, 1.0f));

  /* InfoPane (default visible) */
  void *info_rt = pet_make_pane("InfoPane", box_rt, &g_info_pane_go_gc);
  if (g_env.origui_fill)  g_env.origui_fill(info_rt, 0xDA0C0907u, 408, 100, 438, 258, NULL);
  if (g_env.origui_frame) {
    g_env.origui_frame(info_rt, 0xFFA48042u, 408, 100, 846, 358, NULL);
    g_env.origui_frame(info_rt, 0xFFE0B454u, 418, 110, 542, 234, NULL);
  }
  pet_box_tl("Portrait", info_rt, NULL, 420, 112, 120, 120, &g_portrait_ri_gc, NULL);
  gc_set(&g_preview_name_gc,  pet_lbl_tl("PN", info_rt, "", 552, 108, 286, 54, 22, 0, 0, 1.00f, 0.90f, 0.46f, 1.0f));
  gc_set(&g_preview_meta_gc,  pet_lbl_tl("PM", info_rt, "", 552, 164, 286, 68, 18, 0, 1, 0.70f, 0.96f, 0.74f, 1.0f));
  if (g_env.origui_fill) g_env.origui_fill(info_rt, 0xA05A4524u, 418, 240, 420, 1.5f, NULL);
  gc_set(&g_preview_stats_gc, pet_lbl_tl("PS", info_rt, "", 418, 244, 420, 62, 17, 0, 1, 0.95f, 0.91f, 0.84f, 1.0f));
  if (g_env.origui_fill)  g_env.origui_fill(info_rt, 0xEC1E160Eu, 416, 308, 422, 44, NULL);
  if (g_env.origui_frame) g_env.origui_frame(info_rt, 0xFFB08C48u, 416, 308, 838, 352, NULL);
  gc_set(&g_total_bonus_gc, pet_lbl_tl("TB", info_rt, "", 420, 310, 414, 40, 16, 4, 1, 1.00f, 0.92f, 0.56f, 1.0f));

  /* Behavior Checkboxes + Size */
  pet_plate_btn(info_rt, "[✓] Tự đánh", 408, 366, 142, 42, 0xFFB0FFB4u, 17, &g_btn_atk_rt_gc,  &g_btn_atk_txt_gc);
  pet_plate_btn(info_rt, "[✓] Tự nhặt", 556, 366, 142, 42, 0xFFB0FFB4u, 17, &g_btn_loot_rt_gc, &g_btn_loot_txt_gc);
  pet_plate_btn(info_rt, "Cỡ: Vừa [R]", 704, 366, 142, 42, 0xFFF5E6C8u, 17, &g_btn_size_rt_gc, &g_btn_size_txt_gc);

  /* Feed Hồn Năng & Enhance */
  pet_plate_btn(info_rt, "[X] Hồn Năng",   408, 414, 215, 42, 0xFFFFE27Au, 17, &g_btn_feed_rt_gc, &g_btn_feed_txt_gc);
  pet_plate_btn(info_rt, "[Y] Cường hóa",  631, 414, 215, 42, 0xFFFFD460u, 17, &g_btn_enh_rt_gc,  &g_btn_enh_txt_gc);

  /* Summon / Dismiss Slot / Dismiss All */
  pet_plate_btn(info_rt, "Triệu hồi → Ô 1 [A]", 408, 462, 438, 42, 0xFFFFE88Au, 18, &g_btn_summ_rt_gc,    &g_btn_summ_txt_gc);
  pet_plate_btn(info_rt, "Cất Ô 1",             408, 510, 215, 40, 0xFFF5E6C8u, 17, &g_btn_dism_rt_gc,    &g_btn_dism_txt_gc);
  pet_plate_btn(info_rt, "Cất Tất Cả",          631, 510, 215, 40, 0xFFF5E6C8u, 17, &g_btn_dismall_rt_gc, NULL);

  /* SkillPane (Kỹ năng Hộ vệ — spacious 2x3 PC Guardian Skill grid) */
  void *sk_rt = pet_make_pane("SkillPane", box_rt, &g_skill_pane_go_gc);
  if (g_env.origui_fill)  g_env.origui_fill(sk_rt, 0xDA0C0907u, 408, 100, 438, 450, NULL);
  if (g_env.origui_frame) g_env.origui_frame(sk_rt, 0xFFA48042u, 408, 100, 846, 550, NULL);
  for (int k = 0; k < ND_PET_SKILLS; k++) {
    int row = k / 2, col = k % 2;
    char cn[16]; snprintf(cn, sizeof(cn), "SkCard%d", k);
    float cx = 416.0f + (float)col * 214.0f;
    float cy = 108.0f + (float)row * 119.0f;
    pet_box_tl(cn, sk_rt, t_row, cx, cy, 208.0f, 112.0f, &g_skill_card_ri_gc[k], &g_skill_card_rt_gc[k]);
    void *crt = gc_get(g_skill_card_rt_gc[k]);
    void *ic_tex = awaken_get_skill_tex(k_pet_skills[k].skill_id);
    if (!alive(ic_tex)) ic_tex = t_row;
    pet_box_tl("Ic", crt, ic_tex, 8.0f, 8.0f, 46.0f, 46.0f, &g_skill_card_ic_gc[k], NULL);
    gc_set(&g_skill_card_hdr_gc[k],  pet_lbl_tl("H", crt, k_pet_skills[k].name, 60.0f, 6.0f, 142.0f, 48.0f, 16, 0, 1, 1.00f, 0.90f, 0.50f, 1.0f));
    gc_set(&g_skill_card_desc_gc[k], pet_lbl_tl("D", crt, k_pet_skills[k].desc, 8.0f, 58.0f, 192.0f, 48.0f, 15, 0, 0, 0.96f, 0.92f, 0.84f, 1.0f));
  }
  if (g_env.origui_fill)  g_env.origui_fill(sk_rt, 0xEC1E160Eu, 416, 468, 422, 74, NULL);
  if (g_env.origui_frame) g_env.origui_frame(sk_rt, 0xFFB08C48u, 416, 468, 838, 542, NULL);
  gc_set(&g_skill_footer_gc, pet_lbl_tl("SF", sk_rt, "", 424, 474, 406, 62, 16, 4, 1, 0.98f, 0.90f, 0.64f, 1.0f));
  void *spgo = gc_get(g_skill_pane_go_gc);
  if (alive(spgo) && g_env.go_set_active) g_env.go_set_active(spgo, 0u, NULL);

  /* Centered System Modal Dialog (built last so it draws on top of InfoPane & SkillPane) */
  void *dlg_rt = pet_make_pane("NxPetDlg", box_rt, &g_dlg_go_gc);
  void *t_dim = pet_make_tex(&g_tex_dlg_dim_gc, (NdPetCol){0.0f,0.0f,0.0f,0.72f}, (NdPetCol){0.0f,0.0f,0.0f,0.72f});
  pet_box_tl("Scrim", dlg_rt, t_dim, 0.0f, 0.0f, ND_PET_WIN_W, ND_PET_WIN_H, NULL, NULL);
  const float dx = (ND_PET_WIN_W - 560.0f) * 0.5f;
  const float dy = (ND_PET_WIN_H - 252.0f) * 0.5f;
  if (g_env.origui_window_back) {
    void *card_rt = pet_make_pane("DlgCard", dlg_rt, NULL);
    if (g_env.origui_fill)  g_env.origui_fill(card_rt, 0xF416100Au, dx, dy, 560.0f, 252.0f, NULL);
    if (g_env.origui_fill)  g_env.origui_fill(card_rt, 0xFF281A0Eu, dx + 3.0f, dy + 3.0f, 554.0f, 40.0f, NULL);
    if (g_env.origui_frame) {
      g_env.origui_frame(card_rt, 0xFFE8BA54u, dx, dy, dx + 560.0f, dy + 252.0f, NULL);
      g_env.origui_frame(card_rt, 0xA08A6828u, dx + 3.0f, dy + 3.0f, dx + 557.0f, dy + 249.0f, NULL);
    }
    if (g_env.origui_fill)  g_env.origui_fill(card_rt, 0xFFE0B454u, dx + 4.0f, dy + 43.0f, 552.0f, 2.0f, NULL);
    gc_set(&g_dlg_title_gc, pet_lbl_tl("DT", card_rt, "THÔNG BÁO HỆ THỐNG", dx + 16.0f, dy + 6.0f, 528.0f, 34.0f, 20, 4, 1, 1.00f, 0.90f, 0.48f, 1.0f));
    gc_set(&g_dlg_body_gc,  pet_lbl_tl("DB", card_rt, "", dx + 22.0f, dy + 54.0f, 516.0f, 130.0f, 17, 4, 0, 0.97f, 0.93f, 0.85f, 1.0f));
    pet_plate_btn(card_rt, "[A] Đồng ý", dx + 56.0f, dy + 194.0f, 208.0f, 42.0f, 0xFFA8FFA8u, 18, &g_dlg_ok_rt_gc, &g_dlg_ok_txt_gc);
    void *crt_btn = pet_plate_btn(card_rt, "[B] Hủy", dx + 296.0f, dy + 194.0f, 208.0f, 42.0f, 0xFFFFB0A8u, 18, &g_dlg_cancel_rt_gc, &g_dlg_cancel_txt_gc);
    if (alive(crt_btn) && g_env.comp_get_go) gc_set(&g_dlg_cancel_go_gc, g_env.comp_get_go(crt_btn, NULL));
  }
  void *dgo = gc_get(g_dlg_go_gc);
  if (alive(dgo) && g_env.go_set_active) g_env.go_set_active(dgo, 0u, NULL);
}

static void pet_dlg_close(void) {
  g_dlg_mode = PET_DLG_NONE;
  g_dlg_pend_kind = PET_PEND_NONE;
  g_dlg_pend_arg = 0;
  g_dlg_pend_gold = 0;
  void *dgo = gc_get(g_dlg_go_gc);
  if (alive(dgo) && g_env.go_set_active) g_env.go_set_active(dgo, 0u, NULL);
}

static void pet_dlg_show_alert(const char *title, const char *body) {
  pet_ensure_panel();
  void *dgo = gc_get(g_dlg_go_gc);
  if (!alive(dgo)) return;
  g_dlg_mode = PET_DLG_ALERT;
  g_dlg_pend_kind = PET_PEND_NONE;
  g_dlg_pend_arg = 0;
  g_dlg_pend_gold = 0;
  pet_set_txt(gc_get(g_dlg_title_gc), title ? title : "THÔNG BÁO HỆ THỐNG");
  pet_set_txt(gc_get(g_dlg_body_gc), body ? body : "");
  pet_set_txt(gc_get(g_dlg_ok_txt_gc), "[A/B] Đóng");
  void *cgo = gc_get(g_dlg_cancel_go_gc);
  if (alive(cgo) && g_env.go_set_active) g_env.go_set_active(cgo, 0u, NULL);
  void *ok_rt = gc_get(g_dlg_ok_rt_gc);
  if (alive(ok_rt) && g_env.rt_set_apos) {
    const float dx = (ND_PET_WIN_W - 560.0f) * 0.5f;
    const float dy = (ND_PET_WIN_H - 252.0f) * 0.5f;
    g_env.rt_set_apos(ok_rt, (NdPetV2){ dx + 176.0f, -(dy + 194.0f) }, NULL);
  }
  if (g_env.go_set_active) g_env.go_set_active(dgo, 1u, NULL);
  pet_click_sfx();
}

static void pet_dlg_show_confirm(const char *title, const char *body,
                                 NdPetPendKind kind, int arg, int64_t gold_cost) {
  pet_ensure_panel();
  void *dgo = gc_get(g_dlg_go_gc);
  if (!alive(dgo)) return;
  g_dlg_mode = PET_DLG_CONFIRM;
  g_dlg_pend_kind = kind;
  g_dlg_pend_arg = arg;
  g_dlg_pend_gold = gold_cost;
  pet_set_txt(gc_get(g_dlg_title_gc), title ? title : "THÔNG BÁO HỆ THỐNG");
  pet_set_txt(gc_get(g_dlg_body_gc), body ? body : "");
  pet_set_txt(gc_get(g_dlg_ok_txt_gc), "[A] Đồng ý");
  pet_set_txt(gc_get(g_dlg_cancel_txt_gc), "[B] Hủy");
  void *cgo = gc_get(g_dlg_cancel_go_gc);
  if (alive(cgo) && g_env.go_set_active) g_env.go_set_active(cgo, 1u, NULL);
  void *ok_rt = gc_get(g_dlg_ok_rt_gc);
  if (alive(ok_rt) && g_env.rt_set_apos) {
    const float dx = (ND_PET_WIN_W - 560.0f) * 0.5f;
    const float dy = (ND_PET_WIN_H - 252.0f) * 0.5f;
    g_env.rt_set_apos(ok_rt, (NdPetV2){ dx + 56.0f, -(dy + 194.0f) }, NULL);
  }
  if (g_env.go_set_active) g_env.go_set_active(dgo, 1u, NULL);
  pet_click_sfx();
}

static void pet_dlg_confirm_exec(void) {
  NdPetPendKind kind = g_dlg_pend_kind;
  int arg = g_dlg_pend_arg;
  pet_dlg_close();
  if (kind == PET_PEND_SKILL)        pet_action_cast_skill(arg, 1);
  else if (kind == PET_PEND_FEED)    pet_action_feed(arg, 1);
  else if (kind == PET_PEND_ENHANCE) pet_action_enhance(arg, 1);
  pet_refresh_panel();
}

static void pet_set_panel_open(int open) {
  if (open) {
    if (g_catalog_count <= 0) { pet_toast("Chưa có dữ liệu Linh Thú."); return; }
    pet_ensure_panel();
    void *cgo = gc_get(g_panel_canvas_go_gc);
    if (!alive(cgo)) return;
    if (g_env.go_set_active) g_env.go_set_active(cgo, 1u, NULL);
    g_ui_open = 1;
    g_portrait_mid = -999;
    pet_jump_to_slot(g_ui_slot);
    pet_refresh_panel();
    pet_click_sfx();
  } else {
    pet_dlg_close();
    void *cgo = gc_get(g_panel_canvas_go_gc);
    if (alive(cgo) && g_env.go_set_active) g_env.go_set_active(cgo, 0u, NULL);
    g_ui_open = 0;
    g_touch_block_until = pet_now() + 0.30f;
    pet_refresh_hud_btn();
  }
}

static void pet_action_summon_into_slot(void *player_tf) {
  int idx = g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel;
  if (idx < 0 || idx >= g_catalog_count || !alive(player_tf)) return;
  int32_t mid = g_catalog[idx].model_id;
  /* Prevent exact duplicate in another slot by swapping out the old slot */
  int prev = find_slot_of_model(mid);
  if (prev >= 0 && prev != g_ui_slot) {
    g_cfg_slots[prev] = 0;
    slot_despawn(prev);
  }
  if (slot_spawn(g_ui_slot, idx, player_tf)) {
    g_cfg_slots[g_ui_slot] = mid;
    pet_save_cfg();
    pet_refresh_player_stats();
    pet_sync_exp_boost();
    pet_refresh_buffbar();
    pet_click_sfx();
    char msg[128];
    snprintf(msg, sizeof(msg), "Đã triệu hồi [Ô %d]: %s", g_ui_slot + 1, g_catalog[idx].name);
    pet_toast(msg);
  } else {
    pet_toast("Không thể tải mô hình Linh Thú.");
  }
  pet_refresh_panel();
}

static void pet_action_dismiss_slot(int s) {
  if (s < 0 || s >= ND_PET_SLOTS) return;
  g_cfg_slots[s] = 0;
  slot_despawn(s);
  pet_save_cfg();
  pet_refresh_player_stats();
  pet_sync_exp_boost();
  pet_refresh_buffbar();
  pet_click_sfx();
  pet_refresh_panel();
}

static void pet_action_dismiss_all(void) {
  for (int s = 0; s < ND_PET_SLOTS; s++) { g_cfg_slots[s] = 0; slot_despawn(s); }
  pet_save_cfg();
  pet_refresh_player_stats();
  pet_sync_exp_boost();
  pet_refresh_buffbar();
  pet_click_sfx();
  pet_toast("Đã cất toàn bộ Linh Thú.");
  pet_refresh_panel();
}

/* ---- Coordinated 3-Pet AI (Auto-Loot + Auto-Attack + Wingman Follow) ---- */
static int loot_claimed_by_other(int me, void *gi) {
  for (int s = 0; s < ND_PET_SLOTS; s++) {
    if (s == me) continue;
    if (gc_get(g_slots[s].loot_gi_gc) == gi) return 1;
  }
  return 0;
}

static int pet_target_is_mob(void *obj) {
  if (!alive(obj)) return 0;
  void *cls = *(void **)obj;
  if (g_env.mobai_cls && cls == g_env.mobai_cls) return 1;
  if (g_env.combatant_cls && cls == g_env.combatant_cls)
    return (g_env.fn_cb_is_mob && g_env.fn_cb_is_mob(obj, NULL)) ? 1 : 0;
  return 0;
}

static int pet_target_is_dead(void *obj) {
  if (!alive(obj)) return 1;
  void *cls = *(void **)obj;
  if (g_env.mobai_cls && cls == g_env.mobai_cls)
    return g_env.fn_mobai_is_dead ? (g_env.fn_mobai_is_dead(obj, NULL) ? 1 : 0) : 1;
  if (g_env.combatant_cls && cls == g_env.combatant_cls)
    return g_env.fn_cb_is_dead ? (g_env.fn_cb_is_dead(obj, NULL) ? 1 : 0) : 1;
  return 1;
}

static void pet_target_apply_dmg(void *obj, NdDamageResult *dr, void *player_cb) {
  if (!alive(obj) || !dr) return;
  void *cls = *(void **)obj;
  if (g_env.mobai_cls && cls == g_env.mobai_cls && g_env.fn_mobai_apply_dmg) {
    g_env.fn_mobai_apply_dmg(obj, dr, player_cb, NULL);
  } else if (g_env.combatant_cls && cls == g_env.combatant_cls && g_env.fn_cb_apply_dmg) {
    g_env.fn_cb_apply_dmg(obj, dr, player_cb, NULL);
  }
}

static void *pet_pick_enemy(void *vd_ctrl, void *player_cb, void *player_tf, float max_r) {
  void *hud = g_env.fn_get_mobile_hud ? g_env.fn_get_mobile_hud() : NULL;
  if (!alive(hud) || !g_env.fn_mh_is_enemy || !g_env.comp_get_tf || !g_env.tf_get_pos) return NULL;
  if (!g_env.fn_get_selected_target || (!g_env.mobai_cls && !g_env.fn_cb_is_mob)) return NULL;
  NdPetV3 pp = g_env.tf_get_pos(player_tf, NULL);

  void *sel = g_env.fn_get_selected_target(vd_ctrl);
  if (!alive(sel) || sel == player_cb) return NULL;
  if (!pet_target_is_mob(sel)) return NULL;
  if (pet_target_is_dead(sel)) return NULL;
  if (!g_env.fn_mh_is_enemy(hud, sel, NULL)) return NULL;
  void *stf = g_env.comp_get_tf(sel, NULL);
  if (!alive(stf)) return NULL;
  NdPetV3 sp = g_env.tf_get_pos(stf, NULL);
  if (hypotf(sp.x - pp.x, sp.z - pp.z) <= max_r + 4.0f) return sel;
  return NULL;
}

static void pet_update_all_ai(void *vd_ctrl, float dt, float now) {
  if (!alive(vd_ctrl) || !g_env.comp_get_go || !g_env.comp_get_tf || !g_env.tf_get_pos) return;
  void *player_go = g_env.comp_get_go(vd_ctrl, NULL);
  void *player_tf = g_env.comp_get_tf(vd_ctrl, NULL);
  if (!alive(player_go) || !alive(player_tf)) return;

  if (g_respawn_wait > 0) {
    g_respawn_wait--;
  } else {
    int respawned_any = 0;
    for (int s = 0; s < ND_PET_SLOTS; s++) {
      if (g_cfg_slots[s] != 0 && !alive(gc_get(g_slots[s].go_gc))) {
        int ci = find_cat_idx(g_cfg_slots[s]);
        if (ci < 0 || !slot_spawn(s, ci, player_tf)) {
          LOGW("pet", "Auto-respawn failed slot=%d id=%d; clearing", s, g_cfg_slots[s]);
          g_cfg_slots[s] = 0;
          pet_save_cfg();
        } else {
          respawned_any = 1;
        }
      }
    }
    if (respawned_any) { pet_refresh_player_stats(); pet_sync_exp_boost(); pet_refresh_buffbar(); }
  }

  /* Tick active guardian skill buffs while at least 1 pet is summoned */
  if (count_active_slots() > 0) {
    int expired_any = 0, any_active = 0;
    for (int k = 0; k < ND_PET_SKILLS; k++) {
      if (g_skill_rem[k] > 0.0f) {
        g_skill_rem[k] -= dt;
        if (g_skill_rem[k] <= 0.0f) {
          g_skill_rem[k] = 0.0f;
          expired_any = 1;
          char emsg[128];
          snprintf(emsg, sizeof(emsg), "Hết hiệu lực %s.", k_pet_skills[k].name);
          pet_toast(emsg);
        } else {
          any_active = 1;
        }
      }
    }
    if (expired_any) {
      pet_refresh_player_stats();
      pet_sync_exp_boost();
      pet_save_cfg();
      pet_refresh_buffbar();
      if (g_ui_open) pet_refresh_panel();
    } else if (any_active && now >= g_buffbar_ui_next) {
      g_buffbar_ui_next = now + 0.5f;
      pet_refresh_buffbar();
      g_cfg_dirty = 1;
      if (g_ui_open && g_ui_right_tab == 1 && now >= g_skill_ui_next) {
        g_skill_ui_next = now + 1.0f;
        pet_refresh_panel();
      }
    }
  }

  NdPetV3 pp = g_env.tf_get_pos(player_tf, NULL);

  /* Shared throttled loot scan assigning distinct drops to free Pet slots */
  if (g_cfg_auto_loot && g_env.fn_get_gi_all && g_env.fn_gi_may_pick && g_env.fn_gi_use &&
      now >= g_loot_backoff_t && now >= g_next_loot_scan) {
    g_next_loot_scan = now + 0.25f;
    void *gi_list = g_env.fn_get_gi_all();
    if (gi_list) {
      void *items = *(void *const *)((const uint8_t *)gi_list + 16);
      int32_t sz  = *(const int32_t *)((const uint8_t *)gi_list + 24);
      if (items && sz > 0) {
        uintptr_t cap = *(const uintptr_t *)((const uint8_t *)items + 24);
        int32_t n = ((uintptr_t)sz < cap) ? sz : (int32_t)cap;
        if (n > 256) n = 256;
        void **arr = (void **)((uint8_t *)items + 32);
        for (int s = 0; s < ND_PET_SLOTS; s++) {
          if (g_slots[s].cat_idx < 0 || alive(gc_get(g_slots[s].loot_gi_gc))) continue;
          float best_d = 12.0f; void *best = NULL;
          for (int32_t i = 0; i < n; i++) {
            void *gi = arr[i];
            if (!alive(gi) || loot_claimed_by_other(s, gi)) continue;
            if (g_env.gi_off_picking > 0 && *(const uint8_t *)((const uint8_t *)gi + g_env.gi_off_picking)) continue;
            if (!g_env.fn_gi_may_pick(gi, player_go, NULL)) continue;
            void *gtf = g_env.comp_get_tf(gi, NULL);
            if (!alive(gtf)) continue;
            NdPetV3 gp = g_env.tf_get_pos(gtf, NULL);
            float d = hypotf(gp.x - pp.x, gp.z - pp.z);
            if (d <= best_d) { best_d = d; best = gi; }
          }
          if (best) gc_set(&g_slots[s].loot_gi_gc, best);
        }
      }
    }
  }

  void *player_cb = g_env.fn_get_player_cb ? g_env.fn_get_player_cb() : NULL;
  void *enemy_cb = g_cfg_auto_attack ? pet_pick_enemy(vd_ctrl, player_cb, player_tf, 12.0f) : NULL;

  for (int s = 0; s < ND_PET_SLOTS; s++) {
    NdPetSlot *sl = &g_slots[s];
    void *pet_tf = gc_get(sl->tf_gc);
    if (!alive(pet_tf)) continue;

    /* Validate loot */
    void *loot_gi = gc_get(sl->loot_gi_gc);
    if (!g_cfg_auto_loot || !g_env.fn_gi_may_pick || !g_env.fn_gi_use || now < g_loot_backoff_t ||
        !alive(loot_gi) || !g_env.fn_gi_may_pick(loot_gi, player_go, NULL) ||
        (g_env.gi_off_picking > 0 && *(const uint8_t *)((const uint8_t *)loot_gi + g_env.gi_off_picking))) {
      gc_free(&sl->loot_gi_gc);
      loot_gi = NULL;
    }

    float anchor_x = pp.x + k_form_x[s];
    float anchor_z = pp.z + k_form_z[s];
    float dx_a = anchor_x - sl->pos.x;
    float dz_a = anchor_z - sl->pos.z;
    float dist_a = hypotf(dx_a, dz_a);

    if (hypotf(pp.x - sl->pos.x, pp.z - sl->pos.z) > 15.0f || fabsf(sl->pos.y - pp.y) > 8.0f) {
      sl->pos = (NdPetV3){ anchor_x, pp.y, anchor_z };
      sl->target_gy = pp.y;
      gc_free(&sl->loot_gi_gc);
      loot_gi = NULL;
      dx_a = dz_a = 0.0f; dist_a = 0.0f;
    }

    int want_clip = ND_PET_CLIP_IDLE;
    float move_dx = 0.0f, move_dz = 0.0f, speed = 0.0f;
    float face_dx = 0.0f, face_dz = 0.0f; int do_face = 0;

    if (loot_gi) {
      void *gtf = g_env.comp_get_tf(loot_gi, NULL);
      if (alive(gtf)) {
        NdPetV3 gp = g_env.tf_get_pos(gtf, NULL);
        float lx = gp.x - sl->pos.x, lz = gp.z - sl->pos.z;
        float dl = hypotf(lx, lz);
        if (dl <= 1.2f || hypotf(gp.x - pp.x, gp.z - pp.z) <= 1.3f) {
          if (g_env.tf_set_pos) g_env.tf_set_pos(gtf, pp, NULL);
          g_env.fn_gi_use(loot_gi, player_go, NULL);
          if (alive(loot_gi)) {
            uint8_t pk = (g_env.gi_off_picking > 0) ? *(const uint8_t *)((const uint8_t *)loot_gi + g_env.gi_off_picking) : 0;
            if (!pk) { if (g_env.tf_set_pos) g_env.tf_set_pos(gtf, gp, NULL); g_loot_backoff_t = now + 4.0f; }
          }
          gc_free(&sl->loot_gi_gc);
        } else {
          move_dx = lx / dl; move_dz = lz / dl; speed = 9.5f; want_clip = ND_PET_CLIP_RUN;
        }
      } else gc_free(&sl->loot_gi_gc);
    } else if (g_cfg_auto_attack && alive(enemy_cb) && (g_env.fn_mobai_apply_dmg || g_env.fn_cb_apply_dmg)) {
      void *etf = g_env.comp_get_tf(enemy_cb, NULL);
      if (alive(etf)) {
        NdPetV3 ep = g_env.tf_get_pos(etf, NULL);
        /* Fan out slightly around target for multiple pets */
        float ang = (float)s * 2.0943951f;
        float tx = ep.x + cosf(ang) * 0.9f;
        float tz = ep.z + sinf(ang) * 0.9f;
        float ex = tx - sl->pos.x, ez = tz - sl->pos.z;
        float de = hypotf(ex, ez);
        face_dx = ep.x - sl->pos.x; face_dz = ep.z - sl->pos.z; do_face = 1;
        if (de > 1.75f) {
          move_dx = ex / de; move_dz = ez / de; speed = 8.6f; want_clip = ND_PET_CLIP_RUN;
        } else if (now >= sl->next_atk_t) {
          float adur = sl->clips[ND_PET_CLIP_ATTACK].duration;
          if (!isfinite(adur) || adur < 0.50f) adur = 0.60f;
          if (adur > 1.35f) adur = 1.35f;
          sl->next_atk_t = now + fmaxf(1.25f, adur + 0.45f) + (float)s * 0.15f;
          sl->lunge_dur = adur;
          sl->lunge_t = sl->lunge_dur;
          sl->cur_clip = ND_PET_CLIP_ATTACK;
          sl->cur_t = 0.0f;
          int32_t patk = 180;
          pet_calc_stats(sl->cat_idx, NULL, &patk);
          /* Scale meaningfully with player's combat tier so pet hits visibly move mob HP bars! */
          float p_avg = g_env.fn_get_player_atk_avg ? g_env.fn_get_player_atk_avg() : 0.0f;
          if (p_avg > 0.0f) {
            const NdPetProg *pp_prog = &g_prog[sl->cat_idx];
            float pscale = 0.14f + 0.012f * (float)pp_prog->level + 0.025f * (float)pp_prog->enhance;
            if (pscale > 0.65f) pscale = 0.65f;
            int32_t scaled = (int32_t)(p_avg * pscale);
            if (scaled > patk) patk = scaled;
          }
          float var = 0.88f + (float)(pet_rand() % 25) * 0.01f;
          int crit = ((pet_rand() % 100) < 18) ? 1 : 0;
          int32_t dmg_amt = (int32_t)((float)patk * var * (crit ? 1.5f : 1.0f));
          if (dmg_amt < 1) dmg_amt = 1;
          NdDamageResult dr;
          memset(&dr, 0, sizeof(dr));
          dr.amount = dmg_amt;
          dr.isHit = 1;
          dr.isCrit = (uint8_t)crit;
          dr.type = 0;
          if (enemy_cb != player_cb && pet_target_is_mob(enemy_cb) && !pet_target_is_dead(enemy_cb)) {
            g_pet_in_attack = 1;
            pet_target_apply_dmg(enemy_cb, &dr, player_cb);
            g_pet_in_attack = 0;
            if (g_env.fn_spawn_hit_spark) g_env.fn_spawn_hit_spark(etf, 6002, 0.45f);
            pet_grant_exp(sl->cat_idx, 12, 1);
          }
        }
        if (sl->lunge_t > 0.0f) {
          sl->lunge_t -= dt;
          if (sl->lunge_t < 0.0f) sl->lunge_t = 0.0f;
          want_clip = ND_PET_CLIP_ATTACK;
        }
      }
    } else {
      if (dist_a > 1.45f) sl->moving = 1;
      else if (dist_a <= 0.65f) sl->moving = 0;
      if (sl->moving && dist_a > 0.05f) {
        move_dx = dx_a / dist_a; move_dz = dz_a / dist_a;
        if (dist_a > 3.8f) { speed = fmaxf(8.2f, fminf(16.0f, dist_a * 2.1f)); want_clip = ND_PET_CLIP_RUN; }
        else { speed = 4.4f; want_clip = ND_PET_CLIP_WALK; }
      }
    }

    if (speed > 0.0f) {
      float step = speed * dt;
      if (!loot_gi && !enemy_cb && step > dist_a) step = dist_a;
      sl->pos.x += move_dx * step;
      sl->pos.z += move_dz * step;
      face_dx = move_dx; face_dz = move_dz; do_face = 1;
    }
    if (do_face && (face_dx*face_dx + face_dz*face_dz) > 1e-4f) {
      float tyaw = atan2f(-face_dx, -face_dz);
      float diff = tyaw - sl->yaw;
      while (diff >  3.14159265f) diff -= 6.28318530f;
      while (diff < -3.14159265f) diff += 6.28318530f;
      sl->yaw += diff * fminf(1.0f, 11.0f * dt);
    }

    if (g_env.fn_gi_ground_y && (speed > 0.0f || now >= sl->next_gy_t)) {
      sl->next_gy_t = now + 0.16f;
      float gy = g_env.fn_gi_ground_y((NdPetV3){ sl->pos.x, pp.y + 1.5f, sl->pos.z }, NULL);
      if (isfinite(gy) && fabsf(gy - pp.y) <= 4.0f) sl->target_gy = gy;
      else sl->target_gy = pp.y;
    }
    sl->pos.y += (sl->target_gy - sl->pos.y) * fminf(1.0f, 14.0f * dt);

    NdPetV3 render_pos = sl->pos;
    if (sl->lunge_t > 0.0f && sl->lunge_dur > 0.01f) {
      float prog = 1.0f - (sl->lunge_t / sl->lunge_dur);
      float max_push = (sl->model_id >= 9001 && sl->model_id <= 9004) ? 0.28f : 0.46f;
      float push = sinf(prog * 3.14159265f) * max_push;
      render_pos.x += -sinf(sl->yaw) * push;
      render_pos.z += -cosf(sl->yaw) * push;
    }
    if (g_env.tf_set_pos) g_env.tf_set_pos(pet_tf, render_pos, NULL);
    if (g_env.tf_set_rot) {
      float h = sl->yaw * 0.5f;
      g_env.tf_set_rot(pet_tf, (NdPetQ){ 0.0f, sinf(h), 0.0f, cosf(h) }, NULL);
    }
    slot_eval_anim(sl, want_clip, dt);
  }

  if (g_cfg_dirty && now >= g_next_autosave_t) {
    g_next_autosave_t = now + 10.0f;
    pet_save_cfg();
  }
}

/* ---- Input (Touch + Switch Gamepad) ---- */
static void pet_handle_input(void *vd_ctrl, int npc_dialog_open, float now) {
  void *player_tf = (alive(vd_ctrl) && g_env.comp_get_tf) ? g_env.comp_get_tf(vd_ctrl, NULL) : NULL;

  int tc = nd_input_touch_count();
  for (int i = 0; i < tc; i++) {
    NdUnityTouch t;
    if (!nd_input_get_touch(i, &t) || t.phase != 0) continue;
    float ux = t.pos_x, uy = t.pos_y;
    if (!g_ui_open) {
      if (!npc_dialog_open && pet_hud_btn_hit(ux, uy)) { pet_set_panel_open(1); return; }
      continue;
    }
    if (g_dlg_mode != PET_DLG_NONE) {
      if (pet_hit_rt(g_dlg_ok_rt_gc, ux, uy)) {
        if (g_dlg_mode == PET_DLG_CONFIRM) pet_dlg_confirm_exec();
        else { pet_dlg_close(); pet_click_sfx(); }
      } else if (g_dlg_mode == PET_DLG_CONFIRM && pet_hit_rt(g_dlg_cancel_rt_gc, ux, uy)) {
        pet_dlg_close();
        pet_click_sfx();
      }
      return;
    }
    if (pet_hit_rt(g_close_rt_gc, ux, uy))     { pet_set_panel_open(0); pet_click_sfx(); return; }
    if (pet_hit_rt(g_tab_info_rt_gc, ux, uy))  { g_ui_right_tab = 0; pet_click_sfx(); pet_refresh_panel(); return; }
    if (pet_hit_rt(g_tab_skill_rt_gc, ux, uy)) { g_ui_right_tab = 1; g_skill_ui_next = now + 1.0f; pet_click_sfx(); pet_refresh_panel(); return; }
    if (pet_hit_rt(g_btn_prev_rt_gc, ux, uy))  { g_ui_page = (g_ui_page - 1 + pet_page_count()) % pet_page_count(); g_ui_sel = 0; pet_click_sfx(); pet_refresh_panel(); return; }
    if (pet_hit_rt(g_btn_next_rt_gc, ux, uy))  { g_ui_page = (g_ui_page + 1) % pet_page_count(); g_ui_sel = 0; pet_click_sfx(); pet_refresh_panel(); return; }
    if (g_ui_right_tab == 1) {
      for (int k = 0; k < ND_PET_SKILLS; k++) {
        if (pet_hit_rt(g_skill_card_rt_gc[k], ux, uy)) {
          g_ui_skill_sel = k;
          pet_action_cast_skill(k, 0);
          pet_refresh_panel();
          return;
        }
      }
    } else {
      if (pet_hit_rt(g_btn_atk_rt_gc, ux, uy))   { g_cfg_auto_attack = !g_cfg_auto_attack; pet_save_cfg(); pet_click_sfx(); pet_refresh_panel(); return; }
      if (pet_hit_rt(g_btn_loot_rt_gc, ux, uy))  { g_cfg_auto_loot   = !g_cfg_auto_loot;   pet_save_cfg(); pet_click_sfx(); pet_refresh_panel(); return; }
      if (pet_hit_rt(g_btn_size_rt_gc, ux, uy))  { g_cfg_scale_idx = (g_cfg_scale_idx + 1) % 3; pet_save_cfg(); slots_apply_scale(); pet_click_sfx(); pet_refresh_panel(); return; }
      if (pet_hit_rt(g_btn_feed_rt_gc, ux, uy))  { pet_action_feed(g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel, 0); pet_refresh_panel(); return; }
      if (pet_hit_rt(g_btn_enh_rt_gc, ux, uy))   { pet_action_enhance(g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel, 0); pet_refresh_panel(); return; }
      if (pet_hit_rt(g_btn_summ_rt_gc, ux, uy))  { pet_action_summon_into_slot(player_tf); return; }
      if (pet_hit_rt(g_btn_dism_rt_gc, ux, uy))  { pet_action_dismiss_slot(g_ui_slot); return; }
      if (pet_hit_rt(g_btn_dismall_rt_gc, ux, uy)) { pet_action_dismiss_all(); return; }
    }
    for (int s = 0; s < ND_PET_SLOTS; s++) {
      if (pet_hit_rt(g_slot_rt_gc[s], ux, uy)) { g_ui_slot = s; pet_jump_to_slot(s); pet_click_sfx(); pet_refresh_panel(); return; }
    }
    int base = g_ui_page * ND_PET_ROWS_PER_PAGE;
    for (int r = 0; r < ND_PET_ROWS_PER_PAGE; r++) {
      if (base + r >= g_catalog_count) break;
      if (pet_hit_rt(g_row_rt_gc[r], ux, uy)) {
        if (g_ui_sel == r) pet_action_summon_into_slot(player_tf);
        else { g_ui_sel = r; pet_click_sfx(); pet_refresh_panel(); }
        return;
      }
    }
    if (!pet_hit_rt(g_panel_box_rt_gc, ux, uy)) { pet_set_panel_open(0); return; }
  }

  if (!g_ui_open) {
    if (!npc_dialog_open) {
      if (nd_input_consume_buttons_down(HidNpadButton_L) & HidNpadButton_L) pet_set_panel_open(1);
    }
    return;
  }

  if (g_dlg_mode != PET_DLG_NONE) {
    uint64_t dd = nd_input_consume_buttons_down(
        HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y |
        HidNpadButton_L | HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR |
        HidNpadButton_Minus | HidNpadButton_Up | HidNpadButton_Down |
        HidNpadButton_Left | HidNpadButton_Right);
    if (dd & HidNpadButton_A) {
      if (g_dlg_mode == PET_DLG_CONFIRM) pet_dlg_confirm_exec();
      else { pet_dlg_close(); pet_click_sfx(); }
    } else if (dd & (HidNpadButton_B | HidNpadButton_L)) {
      pet_dlg_close();
      pet_click_sfx();
    }
    return;
  }

  uint64_t held = nd_input_buttons_held();
  float lx = 0.0f, ly = 0.0f; nd_input_left_stick(&lx, &ly);
  int dy = 0, dx = 0;
  if ((held & HidNpadButton_Up) || ly > 0.45f) dy = -1;
  else if ((held & HidNpadButton_Down) || ly < -0.45f) dy = 1;
  if ((held & HidNpadButton_Left) || lx < -0.45f) dx = -1;
  else if ((held & HidNpadButton_Right) || lx > 0.45f) dx = 1;

  if (dy != 0) {
    int fire = (dy != g_ui_dir_y) ? (g_ui_next_rep = now + 0.26f, 1) : (now >= g_ui_next_rep ? (g_ui_next_rep = now + 0.12f, 1) : 0);
    g_ui_dir_y = dy;
    if (fire) {
      if (g_ui_right_tab == 1) {
        g_ui_skill_sel = (g_ui_skill_sel + dy + ND_PET_SKILLS) % ND_PET_SKILLS;
      } else {
        int cur = (g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel + dy + g_catalog_count) % g_catalog_count;
        g_ui_page = cur / ND_PET_ROWS_PER_PAGE; g_ui_sel = cur % ND_PET_ROWS_PER_PAGE;
      }
      pet_click_sfx(); pet_refresh_panel();
    }
  } else g_ui_dir_y = 0;

  if (dx != 0) {
    int fire = (dx != g_ui_dir_x) ? (g_ui_next_rep = now + 0.26f, 1) : (now >= g_ui_next_rep ? (g_ui_next_rep = now + 0.16f, 1) : 0);
    g_ui_dir_x = dx;
    if (fire) {
      int pc = pet_page_count();
      g_ui_page = (g_ui_page + dx + pc) % pc;
      if (g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel >= g_catalog_count)
        g_ui_sel = (g_catalog_count - 1) % ND_PET_ROWS_PER_PAGE;
      pet_click_sfx(); pet_refresh_panel();
    }
  } else g_ui_dir_x = 0;

  uint64_t down = nd_input_consume_buttons_down(
      HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y |
      HidNpadButton_L | HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR |
      HidNpadButton_Minus);
  if (down & (HidNpadButton_B | HidNpadButton_L)) { pet_set_panel_open(0); pet_click_sfx(); }
  else if (down & HidNpadButton_Minus) { g_ui_right_tab = !g_ui_right_tab; g_skill_ui_next = now + 1.0f; pet_click_sfx(); pet_refresh_panel(); }
  else if (down & HidNpadButton_A)  {
    if (g_ui_right_tab == 1) { pet_action_cast_skill(g_ui_skill_sel, 0); pet_refresh_panel(); }
    else pet_action_summon_into_slot(player_tf);
  }
  else if (down & HidNpadButton_X)  { pet_action_feed(g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel, 0); pet_refresh_panel(); }
  else if (down & HidNpadButton_Y)  { pet_action_enhance(g_ui_page * ND_PET_ROWS_PER_PAGE + g_ui_sel, 0); pet_refresh_panel(); }
  else if (down & HidNpadButton_R)  { g_cfg_scale_idx = (g_cfg_scale_idx + 1) % 3; pet_save_cfg(); slots_apply_scale(); pet_click_sfx(); pet_refresh_panel(); }
  else if (down & HidNpadButton_ZL) { g_ui_slot = (g_ui_slot + ND_PET_SLOTS - 1) % ND_PET_SLOTS; pet_jump_to_slot(g_ui_slot); pet_click_sfx(); pet_refresh_panel(); }
  else if (down & HidNpadButton_ZR) { g_ui_slot = (g_ui_slot + 1) % ND_PET_SLOTS; pet_jump_to_slot(g_ui_slot); pet_click_sfx(); pet_refresh_panel(); }
}

/* ---- Public Lifecycle ---- */
void nd_pet_init(const NdPetEnv *env) {
  if (!env) return;
  g_env = *env;
  g_inited = 1;
  for (int s = 0; s < ND_PET_SLOTS; s++) g_slots[s].cat_idx = -1;
  pet_load_catalog();
  pet_load_icon_index();
  awaken_load_index();
  pet_load_cfg();
  pet_sync_exp_boost();
  LOGI("pet", "Init v2: slots=3 catalog=%d icons=%d atk_api=%d/%d stats=%d inv=%d/%d wallet=%d oui=%d/%d",
       g_catalog_count, g_icon_count,
       g_env.fn_cb_apply_dmg != NULL, g_env.fn_mh_next_enemy != NULL,
       g_env.fn_pi_apply_stats != NULL,
       g_env.fn_inv_count_of != NULL, g_env.fn_inv_remove3 != NULL,
       g_env.fn_wallet_try_spend != NULL,
       g_env.sprite_create3 != NULL, g_env.img_set_sprite != NULL);
}

void nd_pet_on_hud_built(void *mobile_hud_root_rt) {
  if (!g_inited || !alive(mobile_hud_root_rt)) return;
  int had_btn = alive(gc_get(g_hud_btn_go_gc));
  if (!had_btn) pet_clear_ui_refs();
  gc_set(&g_hud_root_gc, mobile_hud_root_rt);
  if (!had_btn) {
    nd_pet_fix_menu_icons(mobile_hud_root_rt);
    if (!alive(gc_get(g_hud_btn_go_gc)))
      pet_build_hud_btn(mobile_hud_root_rt);
  }
  g_respawn_wait = 15;
}

void nd_pet_on_hud_destroy(void) { pet_clear_ui_refs(); }

void nd_pet_on_scene_teardown(void) {
  if (g_cfg_dirty) pet_save_cfg();
  for (int s = 0; s < ND_PET_SLOTS; s++) slot_despawn(s);
  pet_clear_ui_refs();
  if (count_active_slots() == 0) {
    void *ab = gc_get(g_ab_gc);
    if (alive(ab) && g_env.ab_unload) g_env.ab_unload(ab, 1u, NULL);
    gc_free(&g_ab_gc);
  }
  g_respawn_wait = 15;
}

void nd_pet_tick(void *vd_ctrl, int npc_dialog_open) {
  if (!g_inited || g_catalog_count <= 0) return;
  float now = pet_now(), dt = pet_dt();
  pet_handle_input(vd_ctrl, npc_dialog_open, now);
  pet_update_all_ai(vd_ctrl, dt, now);
}

int nd_pet_ui_is_open(void) { return g_ui_open; }

int nd_pet_should_block_touch(float ux, float uy) {
  if (!g_inited) return 0;
  if (g_ui_open || pet_now() < g_touch_block_until) return 1;
  return pet_hud_btn_hit(ux, uy);
}
