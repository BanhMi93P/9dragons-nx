/* nd_pet.h -- Offline 3D Pet System (3-slot multi-summon, custom HUD icons, Auto-Attack + Auto-Loot, stats/level/Hồn Năng/enhance). */
#ifndef ND_PET_H
#define ND_PET_H

#include <stddef.h>
#include <stdint.h>

typedef struct { float x, y; }       NdPetV2;
typedef struct { float x, y, z; }    NdPetV3;
typedef struct { float x, y, z, w; } NdPetQ;
typedef struct { float r, g, b, a; } NdPetCol;
typedef struct { float x, y, w, h; } NdPetRect;

typedef struct {
  int32_t hp;
  int32_t mp;
  float   atk_phys;
  float   atk_chi;
  float   def_phys;
  float   def_chi;
  float   hit;
  float   dodge;
  float   crit; /* ratio (e.g. 0.01 = 1%) */
} NdPetBonus;

typedef struct NdPetEnv {
  /* IL2CPP core */
  void *(*object_new)(void *klass);
  void *(*string_new)(const char *str);
  void *(*runtime_invoke)(void *method, void *obj, void **params, void **exc);
  void *(*array_new)(void *elem_klass, uintptr_t len);
  void *(*gchandle_new)(void *obj, uint8_t pinned);
  void *(*gchandle_get_target)(void *h);
  void  (*gchandle_free)(void *h);
  void  (*str_to_utf8)(void *il2cpp_str, char *out, size_t cap);

  /* Classes & Type objects */
  void *go_cls;
  void *go_type_obj;
  void *rawimg_type_obj;
  void *img_type_obj;
  void *text_type_obj;
  void *outline_type_obj;
  void *tex2d_cls;
  void *vec3_cls;
  void *byte_cls;

  /* GameObject / Object / Component */
  void    (*go_ctor_str)(void *go, void *name_str, void *mi);
  void   *(*go_add_comp)(void *go, void *type_obj, void *mi);
  void   *(*go_get_comp)(void *go, void *type_obj, void *mi);
  void    (*go_set_active)(void *go, uint8_t active, void *mi);
  uint8_t (*go_active_hier)(void *go, void *mi);
  void   *(*go_get_tf)(void *go, void *mi);   /* UnityEngine.GameObject.get_transform */
  void   *(*comp_get_go)(void *comp, void *mi);
  void   *(*comp_get_tf)(void *comp, void *mi); /* UnityEngine.Component.get_transform */
  uint8_t (*obj_alive)(void *obj, void *mi);
  void    (*obj_destroy)(void *obj, void *mi);
  void   *(*obj_clone_single)(void *orig, void *mi);
  void   *(*obj_get_name)(void *obj, void *mi);
  void    (*obj_set_hideflags)(void *obj, int32_t flags, void *mi);

  /* Transform */
  NdPetV3 (*tf_get_pos)(void *tf, void *mi);
  void    (*tf_set_pos)(void *tf, NdPetV3 v, void *mi);
  void    (*tf_set_local_pos)(void *tf, NdPetV3 v, void *mi);
  void    (*tf_set_rot)(void *tf, NdPetQ q, void *mi);
  void    (*tf_set_local_rot)(void *tf, NdPetQ q, void *mi);
  void    (*tf_set_local_scale)(void *tf, NdPetV3 v, void *mi);
  void   *(*tf_find)(void *tf, void *path_str, void *mi);
  void    (*tf_set_parent)(void *tf, void *parent, uint8_t world_stays, void *mi);
  void   *(*tf_get_parent)(void *tf, void *mi);
  void    (*tf_last_sib)(void *tf, void *mi);
  int32_t (*tf_get_child_count)(void *tf, void *mi);
  void   *(*tf_get_child)(void *tf, int32_t index, void *mi);

  /* RectTransform / UI */
  void    (*rt_set_amin)(void *rt, NdPetV2 v, void *mi);
  void    (*rt_set_amax)(void *rt, NdPetV2 v, void *mi);
  void    (*rt_set_pivot)(void *rt, NdPetV2 v, void *mi);
  void    (*rt_set_apos)(void *rt, NdPetV2 v, void *mi);
  void    (*rt_set_size)(void *rt, NdPetV2 v, void *mi);
  NdPetV2 (*rt_get_amin)(void *rt, void *mi);
  NdPetV2 (*rt_get_amax)(void *rt, void *mi);
  NdPetV2 (*rt_get_pivot)(void *rt, void *mi);
  NdPetV2 (*rt_get_apos)(void *rt, void *mi);
  NdPetV2 (*rt_get_size)(void *rt, void *mi);
  void    (*rt_set_omin)(void *rt, NdPetV2 v, void *mi);
  void    (*rt_set_omax)(void *rt, NdPetV2 v, void *mi);
  void    (*rt_world_corners)(void *rt, void *corners_arr, void *mi);
  void   *(*gr_get_rt)(void *gr, void *mi);
  void    (*gr_set_raycast)(void *gr, uint8_t v, void *mi);
  NdPetCol (*graphic_get_col)(void *gr, void *mi);
  void    *m_graphic_set_col;

  /* Texture2D / RawImage / Image / ImageConversion */
  void    (*tex_ctor4)(void *tex, int32_t w, int32_t h, int32_t fmt, uint8_t mips, void *mi);
  void    (*tex_ctor2)(void *tex, int32_t w, int32_t h, void *mi);
  void    (*tex_set_pixel)(void *tex, int32_t x, int32_t y, NdPetCol c, void *mi);
  void    (*tex_apply2)(void *tex, uint8_t update_mips, uint8_t make_unreadable, void *mi);
  void    (*tex_apply0)(void *tex, void *mi);
  void    (*tex_set_filter)(void *tex, int32_t mode, void *mi);
  void    (*tex_set_wrap)(void *tex, int32_t mode, void *mi);
  void    (*ri_set_tex)(void *ri, void *tex, void *mi);
  void    (*img_set_sprite)(void *img, void *sp, void *mi);
  uint8_t (*fn_ic_load_image)(void *tex, void *byte_arr, void *mi);

  /* Text / Font */
  void   *m_text_set_text;
  void   *m_text_get_text;
  void   *m_text_set_fsize;
  void   *m_text_set_fstyle;
  void   *m_text_set_bestfit;
  void   *m_text_set_font;
  void   *m_text_set_align;
  void   *m_text_set_hoverflow;
  void   *m_text_set_voverflow;
  void   *(*text_get_font)(void *txt, void *mi);
  int32_t (*text_get_fsize)(void *txt, void *mi);
  int32_t (*text_get_fstyle)(void *txt, void *mi);
  int32_t (*text_get_align)(void *txt, void *mi);
  uint8_t (*text_get_bestfit)(void *txt, void *mi);
  void   *(*fn_origui_get_main)(void *mi);

  /* NineD.UI9D.OriginalUi authentic chrome */
  void *(*origui_make_canvas)(void *name_str, int32_t order, void *mi);
  void *(*sprite_create3)(void *tex, NdPetRect rect, NdPetV2 pivot, void *mi);
  void  (*origui_window_back)(void *parent_rt, float w, float h, void *mi);
  void  (*origui_fill)(void *parent_rt, uint32_t argb, float x, float y, float w, float h, void *mi);
  void  (*origui_frame)(void *parent_rt, uint32_t argb, float x1, float y1, float x2, float y2, void *mi);
  void *(*origui_plate_btn)(void *parent_rt, void *label_str, float x, float y, float w, float h,
                            uint32_t labelArgb, void *onClick, uint8_t enabled, void *mi);
  void *(*origui_close_x)(void *parent_rt, float x, float y, void *onClick, void *mi);

  /* AssetBundle */
  void *(*ab_load_from_file)(void *path_str, void *mi);
  void *(*ab_load_asset2)(void *ab, void *name_str, void *type_obj, void *mi);
  void  (*ab_unload)(void *ab, uint8_t unload_all, void *mi);

  /* GroundItem / Combat / Inventory / Wallet */
  float   (*fn_gi_ground_y)(NdPetV3 p, void *mi);
  uint8_t (*fn_gi_may_pick)(void *gi, void *player_go, void *mi);
  void    (*fn_gi_use)(void *gi, void *player_go, void *mi);
  void   *(*fn_get_gi_all)(void);
  size_t    gi_off_picking;

  void   *(*fn_get_player_cb)(void);
  void   *(*fn_get_mobile_hud)(void);
  void   *(*fn_get_selected_target)(void *vd_ctrl);
  void   *(*fn_mh_next_enemy)(void *hud, void *after, void *mi);
  uint8_t (*fn_mh_is_enemy)(void *hud, void *cb, void *mi);
  void   *mobai_cls;
  void   *combatant_cls;
  void    (*fn_mobai_apply_dmg)(void *mobai, void *dmg_res_ptr, void *source_cb, void *mi);
  uint8_t (*fn_mobai_is_dead)(void *mobai, void *mi);
  void    (*fn_cb_apply_dmg)(void *target_cb, void *dmg_res_ptr, void *source_cb, void *mi);
  uint8_t (*fn_cb_is_dead)(void *cb, void *mi);
  uint8_t (*fn_cb_is_mob)(void *cb, void *mi);
  void    (*fn_cb_clamp_pools)(void *cb, void *mi);

  void   *(*fn_get_player_items)(void);
  void   *(*fn_get_player_bag)(void);
  int32_t (*fn_inv_count_of)(void *inv, void *cat_str, int32_t id, void *mi);
  int32_t (*fn_inv_remove3)(void *inv, void *cat_str, int32_t id, int32_t qty, void *mi);
  void   *(*fn_pi_get_purse)(void *pi, void *mi);
  int64_t (*fn_wallet_get_gold)(void *wallet, void *mi);
  uint8_t (*fn_wallet_try_spend)(void *wallet, int64_t cost, void *mi);
  void    (*fn_pi_apply_stats)(void *pi, void *mi);

  void    (*fn_gm_sys)(void *msg_str, void *mi);
  void    (*fn_play_click_sfx)(void);
  void    (*fn_play_reward_sfx)(void);
  void    (*fn_set_exp_boost)(float mult); /* multiplies CombatRuntime.GmExpMul & GmSkillExpMul */
  void    (*fn_set_drop_boost)(float mult); /* multiplies CombatRuntime.GmDropMul */

  /* Native HudBuffBar / StateSystem integration & Pet Combat helpers */
  void   *(*fn_get_player_ss)(void);
  void    (*fn_ss_apply_skill)(void *ss, int32_t skill_id, int32_t level, void *source_cb, uint8_t include_b, int32_t bonus, void *mi);
  void    (*fn_ss_remove_state)(void *ss, int32_t state_id, void *mi);
  uint8_t (*fn_ss_has_spell)(void *ss, int32_t skill_id, void *mi);
  float   (*fn_get_player_atk_avg)(void);
  void    (*fn_spawn_hit_spark)(void *target_tf, int32_t eid, float life);

  /* Clock & Screen */
  float (*fn_time_now)(void);
  float (*fn_time_delta)(void);
  void  (*fn_get_screen_wh)(int32_t *w, int32_t *h);
} NdPetEnv;

void nd_pet_init(const NdPetEnv *env);
void nd_pet_on_hud_built(void *mobile_hud_root_rt);
void nd_pet_on_hud_destroy(void);
void nd_pet_on_scene_teardown(void);
void nd_pet_tick(void *vd_ctrl, int npc_dialog_open);
int  nd_pet_ui_is_open(void);
int  nd_pet_should_block_touch(float ux, float uy);
int  nd_pet_is_attacking(void);

void nd_pet_get_total_bonus(NdPetBonus *out);
float nd_pet_get_dmg_reduce(void); /* 0.14f while Kỹ Năng Phòng Ngự active, else 0.0f */
float nd_pet_get_move_speed_mul(void); /* 1.0f base, +0.10f for 8274, +0.15f for 8276 */
void *nd_awaken_get_skill_sprite(int32_t skill_id); /* NDAW01 PC icon Sprite cache */
void nd_pet_on_buffbar_built(void *parent_rt, float x, float y, float scale);
void nd_pet_on_mob_kill(void);
void nd_pet_fix_menu_icons(void *menu_page_obj);

#endif /* ND_PET_H */
