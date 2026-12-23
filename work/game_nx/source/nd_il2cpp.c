/* nd_il2cpp.c -- Name-based IL2CPP reflection binding & runtime hooks. */
#include "nd_il2cpp.h"
#include "nd_config.h"
#include "nd_input.h"
#include "nd_local_http.h"
#include "nd_patches.h"
#include "nd_pet.h"
#include "nd_vidcal.h"
#include "config.h"
#include "debug_log.h"
#include "diag.h"
#include "libc_shim.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <switch.h>

extern uint32_t    port_frame_count(void);
extern void        cp_reassert_main_tls(void);
extern void        nx_prefs_set(char type, const char *key, const char *val);
extern const char *nx_prefs_get(const char *key);
extern void        nx_prefs_del(const char *key);
extern void        nx_prefs_flush(void);
extern size_t      nd_reclaim_io_caches(size_t target_mb);
extern unsigned    cp_gpua_live_mb(void);
extern void        cp_nvmap_stats(unsigned *live_bo, unsigned *peak_bo, unsigned *live_mb);

typedef void *(*fn_il2cpp_get_corlib)(void);
typedef void *(*fn_il2cpp_domain_get)(void);
typedef void **(*fn_il2cpp_domain_get_assemblies)(void *domain, size_t *size);
typedef void *(*fn_il2cpp_assembly_get_image)(void *assembly);
typedef const char *(*fn_il2cpp_image_get_name)(void *image);
typedef void *(*fn_il2cpp_class_from_name)(void *image, const char *ns, const char *name);
typedef void *(*fn_il2cpp_class_get_field_from_name)(void *klass, const char *name);
typedef size_t (*fn_il2cpp_field_get_offset)(void *field);
typedef void *(*fn_il2cpp_class_get_method_from_name)(void *klass, const char *name, int argsCount);
typedef void  (*fn_il2cpp_field_static_get_value)(void *field, void *value);
typedef void  (*fn_il2cpp_field_static_set_value)(void *field, void *value);
typedef void *(*fn_il2cpp_string_new)(const char *str);
typedef void *(*fn_il2cpp_runtime_invoke)(void *method, void *obj, void **params, void **exc);
typedef void *(*fn_il2cpp_object_unbox)(void *obj);
typedef void  (*fn_il2cpp_runtime_class_init)(void *klass);
typedef void *(*fn_il2cpp_class_get_type)(void *klass);
typedef void *(*fn_il2cpp_type_get_object)(void *type);
typedef void *(*fn_il2cpp_object_get_class)(void *obj);
typedef void *(*fn_il2cpp_class_get_nested_types)(void *klass, void **iter);
typedef const char *(*fn_il2cpp_class_get_name)(void *klass);
typedef void *(*fn_il2cpp_array_new)(void *element_type_info, uintptr_t length);
typedef void *(*fn_il2cpp_gchandle_new)(void *obj, uint8_t pinned);
typedef void *(*fn_il2cpp_gchandle_get_target)(void *gchandle);
typedef void  (*fn_il2cpp_gchandle_free)(void *gchandle);
typedef void *(*fn_il2cpp_object_new)(void *klass);
typedef void *(*fn_il2cpp_class_get_methods)(void *klass, void **iter);
typedef uint32_t (*fn_il2cpp_method_get_param_count)(void *method);
typedef void *(*fn_il2cpp_method_get_param)(void *method, uint32_t index);
typedef const char *(*fn_il2cpp_method_get_name)(void *method);
typedef const char *(*fn_il2cpp_type_get_name)(void *type);
typedef int (*fn_il2cpp_field_get_flags)(void *field);
typedef int (*fn_il2cpp_class_array_element_size)(void *klass);
typedef int32_t (*fn_il2cpp_class_value_size)(void *klass, uint32_t *align);
typedef void *(*fn_il2cpp_field_get_type)(void *field);
typedef void *(*fn_il2cpp_class_from_type)(void *type);
typedef void  (*fn_il2cpp_gc_wbarrier_set_field)(void *obj, void **targetAddress, void *object);
typedef void  (*fn_il2cpp_gc_collect)(int32_t max_generations);

static struct {
  fn_il2cpp_get_corlib                  get_corlib;
  fn_il2cpp_domain_get                  domain_get;
  fn_il2cpp_domain_get_assemblies       domain_get_assemblies;
  fn_il2cpp_assembly_get_image          assembly_get_image;
  fn_il2cpp_image_get_name              image_get_name;
  fn_il2cpp_class_from_name             class_from_name;
  fn_il2cpp_class_get_field_from_name   class_get_field_from_name;
  fn_il2cpp_field_get_offset            field_get_offset;
  fn_il2cpp_class_get_method_from_name  class_get_method_from_name;
  fn_il2cpp_field_static_get_value      field_static_get_value;
  fn_il2cpp_field_static_set_value      field_static_set_value;
  fn_il2cpp_string_new                  string_new;
  fn_il2cpp_runtime_invoke              runtime_invoke;
  fn_il2cpp_object_unbox                object_unbox;
  fn_il2cpp_runtime_class_init          runtime_class_init;
  fn_il2cpp_class_get_type              class_get_type;
  fn_il2cpp_type_get_object             type_get_object;
  fn_il2cpp_object_get_class            object_get_class;
  fn_il2cpp_class_get_nested_types      class_get_nested_types;
  fn_il2cpp_class_get_name              class_get_name;
  fn_il2cpp_array_new                   array_new;
  fn_il2cpp_gchandle_new                gchandle_new;
  fn_il2cpp_gchandle_get_target         gchandle_get_target;
  fn_il2cpp_gchandle_free               gchandle_free;
  fn_il2cpp_object_new                  object_new;
  fn_il2cpp_class_get_methods           class_get_methods;
  fn_il2cpp_method_get_param_count      method_get_param_count;
  fn_il2cpp_method_get_param            method_get_param;
  fn_il2cpp_method_get_name             method_get_name;
  fn_il2cpp_type_get_name               type_get_name;
  fn_il2cpp_field_get_flags             field_get_flags;
  fn_il2cpp_class_array_element_size    class_array_element_size;
  fn_il2cpp_class_value_size            class_value_size;
  fn_il2cpp_field_get_type              field_get_type;
  fn_il2cpp_class_from_type             class_from_type;
  fn_il2cpp_gc_wbarrier_set_field       gc_wbarrier_set_field;
  fn_il2cpp_gc_collect                  gc_collect;
} g_il2cpp;

static void *g_acs_img_cached = NULL;
static int   g_static_rates_reapplied = 0;

static int g_bound_count = 0;

/* ---- Wall-clock cache for UnityEngine.Time hooks ---- */
static uint64_t         g_time_base_ns = 0;
static uint64_t         g_time_prev_ns = 0;
static volatile float   g_time_now_s   = 0.0f;
static volatile float   g_time_delta   = 1.0f / 60.0f;
static volatile int32_t g_time_frames  = 0;

static uint64_t mono_now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

void nd_time_tick(void) {
  uint64_t n = mono_now_ns();
  if (!g_time_base_ns) {
    g_time_base_ns = n;
    g_time_prev_ns = n;
  }
  double d = (double)(n - g_time_prev_ns) / 1e9;
  g_time_prev_ns = n;
  if (d < 0.001) d = 0.001;
  if (d > 0.100) d = 0.100;
  g_time_delta = (float)d;
  g_time_now_s = (float)((double)(n - g_time_base_ns) / 1e9);
  g_time_frames++;
}

float   nd_time_now(void)    { return g_time_now_s; }
float   nd_time_delta(void)  { return g_time_delta; }
int32_t nd_time_frames(void) { return g_time_frames; }

static float   hk_get_timeScale(void) {
  float s = g_nd_mod_rates.gm_clock_speed;
  return (s >= 0.1f && s <= 10.0f) ? s : 1.0f;
}
static float   hk_get_time(void)                   { return g_time_now_s; }
static float   hk_get_deltaTime(void)              { return g_time_delta * hk_get_timeScale(); }
static float   hk_get_unscaledTime(void)           { return g_time_now_s; }
static float   hk_get_unscaledDeltaTime(void)      { return g_time_delta; }
static float   hk_get_smoothDeltaTime(void)        { return g_time_delta * hk_get_timeScale(); }
static int32_t hk_get_frameCount(void)             { return g_time_frames; }
static int32_t hk_get_renderedFrameCount(void)     { return g_time_frames; }
static float   hk_get_realtimeSinceStartup(void)   { return g_time_now_s; }

static int32_t sw(void) { return screen_width  > 0 ? screen_width  : CP_FORCE_SCREEN_W; }
static int32_t sh(void) { return screen_height > 0 ? screen_height : CP_FORCE_SCREEN_H; }
static int32_t hk_get_width(void)  { return sw(); }
static int32_t hk_get_height(void) { return sh(); }
static int32_t hk_disp_w(void *self) { (void)self; return sw(); }
static int32_t hk_disp_h(void *self) { (void)self; return sh(); }

/* ---- Multi-touch, Left/Right stick & Pointer shims ---- */
typedef struct { float x, y; } NdV2;
typedef struct { float x, y, z; } NdV3;
typedef struct {
  int32_t node;  /* +0  */
  int32_t zone;  /* +4  */
  int32_t type;  /* +8  */
  int32_t id;    /* +12 */
  float   x;     /* +16 */
  float   y;     /* +20 */
  float   z;     /* +24 */
} NdQuestNaviRow;
_Static_assert(sizeof(NdQuestNaviRow) == 28, "QuestNavi.Row must be 28 bytes");

static volatile int g_hk_mpos_logged = 0;

/* ---- Switch PSM Battery backing for UnityEngine.SystemInfo ---- */
static uint32_t       g_bat_pct     = 100u;
static PsmChargerType g_bat_charger = PsmChargerType_Unconnected;
static int            g_bat_ok      = 0;
static uint64_t       g_bat_last_ns = 0;

static void nd_psm_refresh(void) {
  uint64_t now = mono_now_ns();
  if (g_bat_last_ns != 0 && (now - g_bat_last_ns) < 1000000000ull)
    return;
  g_bat_last_ns = now;
  u32 pct = 0;
  PsmChargerType ct = PsmChargerType_Unconnected;
  if (R_SUCCEEDED(psmGetBatteryChargePercentage(&pct)) &&
      R_SUCCEEDED(psmGetChargerType(&ct))) {
    if (pct > 100u) pct = 100u;
    g_bat_pct = (uint32_t)pct;
    g_bat_charger = ct;
    g_bat_ok = 1;
  }
}

static float hk_sysinfo_battery_level(void) {
  nd_psm_refresh();
  if (!g_bat_ok) return -1.0f;
  float v = (float)g_bat_pct / 100.0f;
  if (v < 0.0f) v = 0.0f;
  if (v > 1.0f) v = 1.0f;
  return v;
}

static int32_t hk_sysinfo_battery_status(void) {
  nd_psm_refresh();
  if (!g_bat_ok || g_bat_charger == PsmChargerType_Unconnected)
    return 2; /* BatteryStatus.Discharging */
  return (g_bat_pct >= 100u) ? 4 /* Full */ : 1 /* Charging */;
}

static void il2cpp_str_to_utf8(void *il2cpp_str, char *out, size_t out_cap);

static uint8_t  hk_ret_u8_1(void) { return 1; }
static uint8_t  hk_ret_u8_0(void) { return 0; }
static int32_t  hk_ret_i32_0(void) { return 0; }
static uint64_t hk_ret_u64_0(void) { return 0; }
static NdV3 hk_input_get_mousePosition(void) {
  NdV3 v = { 0.0f, 0.0f, 0.0f };
  nd_input_mouse_pos(&v.x, &v.y);
  if (!g_hk_mpos_logged) {
    g_hk_mpos_logged = 1;
    LOGI("input", "UnityEngine.Input.get_mousePosition() hook active -> (%.1f, %.1f)", v.x, v.y);
  }
  return v;
}
static void hk_input_mousePosition_Injected(NdV3 *ret) {
  if (ret) {
    nd_input_mouse_pos(&ret->x, &ret->y);
    ret->z = 0.0f;
  }
}
static int32_t hk_input_get_touchCount(void) {
  if (nd_pet_ui_is_open()) return 0;
  int32_t c = nd_input_touch_count();
  if (c == 1) {
    NdUnityTouch t;
    if (nd_input_get_touch(0, &t) && nd_pet_should_block_touch(t.pos_x, t.pos_y))
      return 0;
  }
  return c;
}
static NdUnityTouch hk_input_GetTouch(int32_t index) {
  NdUnityTouch t;
  memset(&t, 0, sizeof(t));
  if (nd_pet_ui_is_open()) return t;
  nd_input_get_touch(index, &t);
  return t;
}
static void hk_input_GetTouch_Injected(int32_t index, NdUnityTouch *ret) {
  if (!ret) return;
  if (nd_pet_ui_is_open()) {
    memset(ret, 0, sizeof(*ret));
    return;
  }
  nd_input_get_touch(index, ret);
}
static int nd_npc_dialog_is_open(void);

static float hk_input_GetAxisRaw(void *axis_str) {
  if (nd_npc_dialog_is_open() || nd_pet_ui_is_open()) return 0.0f;
  char buf[32];
  il2cpp_str_to_utf8(axis_str, buf, sizeof(buf));
  float lx = 0.0f, ly = 0.0f;
  nd_input_left_stick(&lx, &ly);
  if (strcmp(buf, "Horizontal") == 0) return lx;
  if (strcmp(buf, "Vertical") == 0)   return ly;
  return 0.0f;
}
static float hk_input_GetAxis(void *axis_str) {
  return hk_input_GetAxisRaw(axis_str);
}

/* ---- Right Joy-Con analog camera rotation + player ref cache ---- */
typedef void (*fn_v_pm)(void *self, void *mi);
static fn_v_pm g_orig_vd_handle_touch_look = NULL;
static void   *g_vd_last_ctrl              = NULL;
static size_t  g_vd_off_cam_pitch = 0;
static size_t  g_vd_off_cam_yaw   = 0;
static size_t  g_vd_off_pitch_min = 0;
static size_t  g_vd_off_pitch_max = 0;
static size_t  g_vd_off_ext_cam   = 0;
static int     g_vd_cam_ready     = 0;

typedef void (*fn_v_0)(void *mi);
static fn_v_0 g_fn_roster_save_soon = NULL;

static void nd_apply_static_mod_rates(void *acs_img);
static int  nd_grant_gold_now(int64_t gold);
static int  nd_grant_item_now(const char *cat, int32_t id, int32_t qty, int32_t rec);
static void nd_handle_switch_hotkeys(void *vd_ctrl);

static void hk_vd_handle_touch_look(void *self, void *mi) {
  if (self) g_vd_last_ctrl = self;
  if (!g_static_rates_reapplied && g_acs_img_cached) {
    g_static_rates_reapplied = 1;
    nd_apply_static_mod_rates(g_acs_img_cached);
  }
  /* Drain offline Event/Mail item & gold grants on Unity main thread */
  {
    int granted_any = 0;
    for (int i = 0; i < 16; i++) {
      NdOfflineGrant g;
      if (!nd_http_pop_grant(&g)) break;
      if (g.gold > 0) {
        if (!nd_grant_gold_now(g.gold)) {
          nd_http_enqueue_grant(g.cat, g.id, g.qty, g.rec, g.gold);
          break;
        }
        granted_any = 1;
      }
      if (g.cat[0] && g.id > 0) {
        int r = nd_grant_item_now(g.cat, g.id, g.qty, g.rec);
        if (r == 0) {
          nd_http_enqueue_grant(g.cat, g.id, g.qty, g.rec, 0);
          break;
        }
        if (r < 0) {
          LOGW("shop", "Offline grant dropped (bag full): %s:%d x%d", g.cat, g.id, g.qty);
        } else {
          granted_any = 1;
        }
      }
      LOGI("shop", "Applied HTTP offline grant: cat=%s id=%d qty=%d rec=%d gold=%lld",
           g.cat[0] ? g.cat : "-", (int)g.id, (int)g.qty, (int)g.rec, (long long)g.gold);
    }
    if (granted_any && g_fn_roster_save_soon)
      g_fn_roster_save_soon(NULL);
  }
  if (g_orig_vd_handle_touch_look)
    g_orig_vd_handle_touch_look(self, mi);
  if (!self) return;

  uint8_t *base = (uint8_t *)self;
  if (g_vd_cam_ready && *(const uint8_t *)(base + g_vd_off_ext_cam) != 0) return;

  nd_pet_tick(self, nd_npc_dialog_is_open());
  if (!nd_pet_ui_is_open())
    nd_handle_switch_hotkeys(self);

  if (!g_vd_cam_ready) return;

  float rx = 0.0f, ry = 0.0f;
  nd_input_right_stick(&rx, &ry);
  if (rx == 0.0f && ry == 0.0f) return;

  float dt = nd_time_delta();
  float pitch = *(float *)(base + g_vd_off_cam_pitch);
  float yaw   = *(float *)(base + g_vd_off_cam_yaw);
  float pmin  = *(float *)(base + g_vd_off_pitch_min);
  float pmax  = *(float *)(base + g_vd_off_pitch_max);

  yaw   += rx * 135.0f * dt;
  pitch -= ry * 90.0f  * dt;
  if (pmin <= pmax) {
    if (pitch < pmin) pitch = pmin;
    if (pitch > pmax) pitch = pmax;
  }

  *(float *)(base + g_vd_off_cam_pitch) = pitch;
  *(float *)(base + g_vd_off_cam_yaw)   = yaw;
}

/* ---- Switch native swkbd backing for UnityEngine.TouchScreenKeyboard ---- */
typedef struct {
  uint32_t keyboardType;
  uint32_t autocorrection;
  uint32_t multiline;
  uint32_t secure;
  uint32_t alert;
  int32_t  characterLimit;
} NdTskArgs;

static char    g_swkbd_text[768] = "";
static int32_t g_swkbd_status    = 1; /* 0=Visible, 1=Done, 2=Canceled */

static void il2cpp_str_to_utf8(void *il2cpp_str, char *out, size_t out_cap) {
  if (!out || out_cap == 0) return;
  out[0] = '\0';
  if (!il2cpp_str) return;

  int32_t len = *(const int32_t *)((const uint8_t *)il2cpp_str + 16);
  if (len <= 0) return;
  if (len > 4096) len = 4096;

  const uint16_t *u16 = (const uint16_t *)((const uint8_t *)il2cpp_str + 20);
  size_t pos = 0;
  for (int32_t i = 0; i < len; i++) {
    uint32_t cp = u16[i];
    if (cp >= 0xD800u && cp <= 0xDBFFu && i + 1 < len) {
      uint32_t lo = u16[i + 1];
      if (lo >= 0xDC00u && lo <= 0xDFFFu) {
        cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
        i++;
      }
    }
    if (cp < 0x80u) {
      if (pos + 1 >= out_cap) break;
      out[pos++] = (char)cp;
    } else if (cp < 0x800u) {
      if (pos + 2 >= out_cap) break;
      out[pos++] = (char)(0xC0u | (cp >> 6));
      out[pos++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp < 0x10000u) {
      if (pos + 3 >= out_cap) break;
      out[pos++] = (char)(0xE0u | (cp >> 12));
      out[pos++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
      out[pos++] = (char)(0x80u | (cp & 0x3Fu));
    } else {
      if (pos + 4 >= out_cap) break;
      out[pos++] = (char)(0xF0u | (cp >> 18));
      out[pos++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
      out[pos++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
      out[pos++] = (char)(0x80u | (cp & 0x3Fu));
    }
  }
  out[pos] = '\0';
}

typedef void  (*fn_v_ppm)(void *self, void *arg, void *mi);

static fn_v_pm  g_orig_if_activate   = NULL;
static fn_v_pm  g_orig_if_deactivate = NULL;
static fn_v_ppm g_orig_sel_on_select = NULL;
static int      g_if_hooks_active    = 0;
static uint32_t g_swkbd_armed_until  = 0;
static uint32_t g_swkbd_suppressed   = 0;

static void hk_ret_void(void) {}

/* ---- Admin / Mod Rates / Boss / Refine / MoveSpeed hooks ---- */
typedef int32_t (*fn_spawner_roll)(void *self, void *mi);
static fn_spawner_roll g_orig_spawner_roll_delay = NULL;
static size_t          g_spawner_off_rmin        = 0;

static int32_t hk_spawner_roll_delay(void *self, void *mi) {
  int32_t sec = g_orig_spawner_roll_delay ? g_orig_spawner_roll_delay(self, mi) : 15;
  if (!self || g_spawner_off_rmin == 0) return sec;
  int32_t rmin = *(const int32_t *)((const uint8_t *)self + g_spawner_off_rmin);
  if (rmin >= 60) {
    if (g_nd_mod_rates.boss_respawn_sec > 0)
      return g_nd_mod_rates.boss_respawn_sec;
    if (g_nd_mod_rates.mob_respawn_pct != 100) {
      int32_t s = (int32_t)((int64_t)sec * g_nd_mod_rates.mob_respawn_pct / 100);
      return s < 5 ? 5 : s;
    }
    return sec;
  }
  if (g_nd_mod_rates.mob_respawn_pct != 100) {
    int32_t s = (int32_t)((int64_t)sec * g_nd_mod_rates.mob_respawn_pct / 100);
    return s < 2 ? 2 : s;
  }
  return sec;
}

static size_t g_bossroom_off_deadline = 0;
static float hk_boss_room_seconds_left(void *self, void *mi) {
  (void)mi;
  if (g_nd_mod_rates.boss_room_no_timeout) return 999.0f;
  if (!self || g_bossroom_off_deadline == 0) return 0.0f;
  float deadline = *(const float *)((const uint8_t *)self + g_bossroom_off_deadline);
  float left = (deadline + (float)g_nd_mod_rates.boss_room_extra_sec) - g_time_now_s;
  return left > 0.0f ? left : 0.0f;
}

typedef void *(*fn_roll_mob)(int32_t mobId, int32_t mobLevel, int32_t killerLevel,
                             void *rng, int32_t goldBonus, int32_t itemBonusPct, void *mi);
typedef void *(*fn_mobdb_get)(int32_t monsterId, void *mi);
static fn_roll_mob  g_orig_roll_mob    = NULL;
static fn_mobdb_get g_fn_mobdb_get     = NULL;
static size_t       g_mobrec_off_rank  = 0;

static uint32_t g_loot_rng_state = 0;
static uint32_t nd_loot_rand(uint32_t seed_hint) {
  if (!g_loot_rng_state) {
    g_loot_rng_state = (uint32_t)armGetSystemTick() ^ (seed_hint * 2654435761u) ^ 0x9E3779B9u;
    if (!g_loot_rng_state) g_loot_rng_state = 0xA5A5A5A5u;
  }
  uint32_t x = g_loot_rng_state;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  g_loot_rng_state = x;
  return x;
}

static void nd_loot_append_item(void *list, const char *cat, int32_t item_id, int32_t qty, const char *name_vn) {
  if (!list || !cat || !name_vn || !g_acs_img_cached || !g_il2cpp.class_from_name ||
      !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_get_offset ||
      !g_il2cpp.class_value_size || !g_il2cpp.object_get_class ||
      !g_il2cpp.class_get_method_from_name || !g_il2cpp.runtime_invoke ||
      !g_il2cpp.string_new)
    return;

  static int     s_lr_state = 0; /* 0=uninit, 1=ok, -1=bad */
  static size_t  s_off_kind = 0, s_off_cat = 0, s_off_id = 0, s_off_qty = 0;
  static size_t  s_off_rec = 0, s_off_okind = 0, s_off_gold = 0, s_off_name = 0;
  static int32_t s_lr_size = 0;
  static void   *s_m_add = NULL;
  static void   *s_list_cls = NULL;

  if (s_lr_state == 0) {
    void *lr_cls = g_il2cpp.class_from_name(g_acs_img_cached, "NineD.Items", "LootResult");
    if (!lr_cls) { s_lr_state = -1; return; }
    uint32_t align = 0;
    s_lr_size = g_il2cpp.class_value_size(lr_cls, &align);
    if (s_lr_size <= 0 || s_lr_size > 96) {
      LOGW("il2cpp", "LootResult unexpected value size=%d (max 96)", s_lr_size);
      s_lr_state = -1;
      return;
    }
    void *f_kind  = g_il2cpp.class_get_field_from_name(lr_cls, "kind");
    void *f_cat   = g_il2cpp.class_get_field_from_name(lr_cls, "category");
    void *f_id    = g_il2cpp.class_get_field_from_name(lr_cls, "id");
    void *f_qty   = g_il2cpp.class_get_field_from_name(lr_cls, "qty");
    void *f_rec   = g_il2cpp.class_get_field_from_name(lr_cls, "rec");
    void *f_okind = g_il2cpp.class_get_field_from_name(lr_cls, "okind");
    void *f_gold  = g_il2cpp.class_get_field_from_name(lr_cls, "gold");
    void *f_name  = g_il2cpp.class_get_field_from_name(lr_cls, "nameVn");
    if (!f_kind || !f_cat || !f_id || !f_qty || !f_name) {
      LOGW("il2cpp", "LootResult missing required fields");
      s_lr_state = -1;
      return;
    }
    s_off_kind  = g_il2cpp.field_get_offset(f_kind)  - 0x10;
    s_off_cat   = g_il2cpp.field_get_offset(f_cat)   - 0x10;
    s_off_id    = g_il2cpp.field_get_offset(f_id)    - 0x10;
    s_off_qty   = g_il2cpp.field_get_offset(f_qty)   - 0x10;
    if (f_rec)   s_off_rec   = g_il2cpp.field_get_offset(f_rec)   - 0x10;
    if (f_okind) s_off_okind = g_il2cpp.field_get_offset(f_okind) - 0x10;
    if (f_gold)  s_off_gold  = g_il2cpp.field_get_offset(f_gold)  - 0x10;
    s_off_name  = g_il2cpp.field_get_offset(f_name)  - 0x10;
    if (s_off_kind + 4 > (size_t)s_lr_size || s_off_cat + 8 > (size_t)s_lr_size ||
        s_off_id + 4 > (size_t)s_lr_size || s_off_qty + 4 > (size_t)s_lr_size ||
        s_off_name + 8 > (size_t)s_lr_size) {
      LOGW("il2cpp", "LootResult field offsets out of range (size=%d)", s_lr_size);
      s_lr_state = -1;
      return;
    }
    s_lr_state = 1;
    LOGI("il2cpp", "LootResult layout OK: size=%d kind=%zu cat=%zu id=%zu qty=%zu name=%zu",
         s_lr_size, s_off_kind, s_off_cat, s_off_id, s_off_qty, s_off_name);
  }
  if (s_lr_state < 0) return;

  void *lcls = g_il2cpp.object_get_class(list);
  if (!lcls) return;
  if (!s_m_add || s_list_cls != lcls) {
    s_m_add = g_il2cpp.class_get_method_from_name(lcls, "Add", 1);
    s_list_cls = lcls;
  }
  if (!s_m_add) return;

  uint8_t buf[96];
  memset(buf, 0, sizeof(buf));
  *(int32_t *)(buf + s_off_kind) = 0; /* LootKind.Item */
  *(void **)(buf + s_off_cat)    = g_il2cpp.string_new(cat);
  *(int32_t *)(buf + s_off_id)   = item_id;
  *(int32_t *)(buf + s_off_qty)  = qty;
  if (s_off_rec)   *(int32_t *)(buf + s_off_rec)   = 0;
  if (s_off_okind) *(int32_t *)(buf + s_off_okind) = 0;
  if (s_off_gold)  *(int64_t *)(buf + s_off_gold)  = 0;
  *(void **)(buf + s_off_name)   = g_il2cpp.string_new(name_vn);

  void *args[1] = { buf };
  void *exc = NULL;
  g_il2cpp.runtime_invoke(s_m_add, list, args, &exc);
  if (exc) LOGW("il2cpp", "nd_loot_append_item(%s:%d) threw exception", cat, item_id);
}

static void *hk_roll_mob(int32_t mobId, int32_t mobLevel, int32_t killerLevel,
                         void *rng, int32_t goldBonus, int32_t itemBonusPct, void *mi) {
  int32_t rank = 0;
  if (g_fn_mobdb_get && g_mobrec_off_rank > 0) {
    void *rec = g_fn_mobdb_get(mobId, NULL);
    if (rec) rank = *(const int32_t *)((const uint8_t *)rec + g_mobrec_off_rank);
  }
  goldBonus += (g_nd_mod_rates.gold_drop_pct - 100);
  int32_t extra = (g_nd_mod_rates.drop_rate_pct - 100);
  if (g_nd_mod_rates.boss_drop_pct > 100 && rank >= 2)
    extra += (g_nd_mod_rates.boss_drop_pct - 100);
  itemBonusPct += extra;
  void *list = g_orig_roll_mob ? g_orig_roll_mob(mobId, mobLevel, killerLevel, rng, goldBonus, itemBonusPct, mi) : NULL;
  if (list) {
    uint32_t r1 = nd_loot_rand((uint32_t)mobId) % 100u;
    uint32_t r2 = nd_loot_rand((uint32_t)mobId ^ 0x55aa55aau) % 100u;
    if (rank >= 2) {
      /* Boss/Named: 100% 3x Hồn năng, 50% 1x Hồn Năng Cầu */
      nd_loot_append_item(list, "Potion", 451, 3, "Hồn năng");
      if (r2 < 50u) nd_loot_append_item(list, "Resource", 2529, 1, "Hồn Năng Cầu");
    } else {
      /* Normal mob: 25% 1x Hồn năng, 4% 1x Hồn Năng Cầu */
      if (r1 < 25u) nd_loot_append_item(list, "Potion", 451, 1, "Hồn năng");
      if (r2 < 4u)  nd_loot_append_item(list, "Resource", 2529, 1, "Hồn Năng Cầu");
    }
  }
  return list;
}

static int32_t hk_refine_with_bonus(int32_t p, int32_t bonus, void *mi) {
  (void)mi;
  if (bonus >= 1) {
    if (p > 999) p += (p / 100) * bonus;
    else p += (p * bonus) / 100;
  }
  if (g_nd_mod_rates.weapon_refine_rate_pct != 100) {
    int64_t scaled = (int64_t)p * g_nd_mod_rates.weapon_refine_rate_pct / 100;
    if (scaled < 0) scaled = 0;
    if (scaled > 10000) scaled = 10000;
    p = (int32_t)scaled;
  }
  if (g_nd_mod_rates.refine_no_break && g_nd_mod_rates.refine_no_downgrade &&
      g_nd_mod_rates.weapon_refine_rate_pct >= 1000) {
    p = 10000;
  }
  return p;
}

typedef int32_t (*fn_cloth_roll)(void *rng, void *it, int32_t branch, uint8_t protect, void *mi);
static fn_cloth_roll g_orig_cloth_roll = NULL;
static int32_t hk_cloth_roll(void *rng, void *it, int32_t branch, uint8_t protect, void *mi) {
  if (g_nd_mod_rates.refine_no_break || g_nd_mod_rates.refine_no_downgrade)
    protect = 1;
  return g_orig_cloth_roll ? g_orig_cloth_roll(rng, it, branch, protect, mi) : 0;
}

static void *g_wrfx_aura_gc = NULL;
typedef int32_t (*fn_state_i32)(void *self, void *mi);
typedef uint8_t (*fn_state_u8)(void *self, void *mi);
static fn_state_i32 g_fn_state_move_pct = NULL;
static fn_state_u8  g_fn_state_is_mob   = NULL;

static float hk_state_move_speed_factor(void *self, void *mi) {
  (void)mi;
  if (!self || !g_fn_state_move_pct) return 1.0f;
  int32_t pct = g_fn_state_move_pct(self, NULL);
  float f = (float)pct / 100.0f + 1.0f;
  if (f < 0.0f) f = 1.0f;
  uint8_t is_mob = g_fn_state_is_mob ? g_fn_state_is_mob(self, NULL) : 0;
  if (!is_mob) {
    if (g_nd_mod_rates.move_speed_pct != 100)
      f *= (float)g_nd_mod_rates.move_speed_pct / 100.0f;
    f *= nd_pet_get_move_speed_mul();
  }
  return f;
}

typedef void (*fn_ls_handle_death)(void *self, void *victim, void *killer, void *mi);
static fn_ls_handle_death g_orig_ls_handle_death = NULL;
static size_t             g_ls_off_auto          = 0;

static int set_static_raw(void *img, const char *ns, const char *cls_name, const char *fld_name, void *val_ptr);
static void nd_bp_on_mob_kill(void);
static void nd_fury_on_mob_kill(void *killer);

static void hk_ls_handle_death(void *self, void *victim, void *killer, void *mi) {
  if (self && g_ls_off_auto > 0 && g_nd_mod_rates.auto_pickup)
    *(uint8_t *)((uint8_t *)self + g_ls_off_auto) = 1;
  if (g_orig_ls_handle_death)
    g_orig_ls_handle_death(self, victim, killer, mi);
  if (victim && killer) {
    nd_fury_on_mob_kill(killer);
    nd_bp_on_mob_kill();
  }
}

static void set_static_u8(void *img, const char *ns, const char *cls_name, const char *fld_name, uint8_t val) {
  if (!img || !g_il2cpp.class_from_name || !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_static_set_value)
    return;
  void *cls = g_il2cpp.class_from_name(img, ns, cls_name);
  if (!cls) return;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(cls);
  void *fld = g_il2cpp.class_get_field_from_name(cls, fld_name);
  if (fld) g_il2cpp.field_static_set_value(fld, &val);
}

static void set_static_f32(void *img, const char *ns, const char *cls_name, const char *fld_name, float val) {
  if (!img || !g_il2cpp.class_from_name || !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_static_set_value)
    return;
  void *cls = g_il2cpp.class_from_name(img, ns, cls_name);
  if (!cls) return;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(cls);
  void *fld = g_il2cpp.class_get_field_from_name(cls, fld_name);
  if (fld) g_il2cpp.field_static_set_value(fld, &val);
}

/* Auto-hunt monster search radius: C# const 20.0f / 23.0f are inlined in IL2CPP machine code.
 * Patch all 8 verified instructions from 20m -> 28m (and 23m -> 31m leash), keeping the 3m margin. */
static int nd_patch_insn_near(uintptr_t fn, size_t off, uint32_t expect, uint32_t repl) {
  if (!fn || !g_il2cpp_base || !g_il2cpp_size) return 0;
  uintptr_t lo = g_il2cpp_base;
  uintptr_t hi = g_il2cpp_base + g_il2cpp_size;
  for (int delta = 0; delta <= 16; delta = (delta <= 0) ? (-delta + 4) : -delta) {
    uintptr_t p = fn + off + (ptrdiff_t)delta;
    if (p < lo || p + 4 > hi || (p & 3u) != 0) continue;
    uint32_t cur = *(const uint32_t *)p;
    if (cur == repl) return 1;
    if (cur == expect) {
      so_patch_code((void *)p, &repl, sizeof(repl));
      return (*(const uint32_t *)p == repl) ? 1 : 0;
    }
  }
  return 0;
}

static uintptr_t resolve_method_ptr(void *img, const char *ns, const char *cls,
                                    const char *name, int args);

static void nd_patch_autohunt_radius(void *acs_img) {
  static int s_patched = 0;
  if (s_patched || !acs_img) return;
  uintptr_t fn_foe  = resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "Foe", 0);
  uintptr_t fn_beg  = resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "Begin", 0);
  uintptr_t fn_ring = resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "ShowRing", 0);
  uintptr_t fn_upd  = resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "Update", 0);
  uintptr_t fn_val  = resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "Valid", 1);
  uintptr_t fn_loot = resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "TickLoot", 0);
  struct { uintptr_t fn; size_t off; uint32_t exp_insn; uint32_t new_insn; } sites[8] = {
    { fn_foe,  0x230u, 0x1e26f001u, 0x1e27f001u }, /* fmov s1, #23.0 -> #31.0 */
    { fn_foe,  0x368u, 0x1e26f001u, 0x1e27f001u }, /* fmov s1, #23.0 -> #31.0 */
    { fn_foe,  0x378u, 0x1e269003u, 0x1e279003u }, /* fmov s3, #20.0 -> #28.0 */
    { fn_beg,  0x444u, 0x52800288u, 0x52800388u }, /* mov  w8, #20   -> #28   */
    { fn_ring, 0x27cu, 0x1e269001u, 0x1e279001u }, /* fmov s1, #20.0 -> #28.0 */
    { fn_upd,  0x25cu, 0x1e26f001u, 0x1e27f001u }, /* fmov s1, #23.0 -> #31.0 */
    { fn_val,  0x160u, 0x1e269001u, 0x1e279001u }, /* fmov s1, #20.0 -> #28.0 */
    { fn_loot, 0x2d0u, 0x1e269009u, 0x1e279009u }, /* fmov s9, #20.0 -> #28.0 */
  };
  int ok = 0;
  for (int i = 0; i < 8; i++)
    ok += nd_patch_insn_near(sites[i].fn, sites[i].off, sites[i].exp_insn, sites[i].new_insn);
  if (ok > 0) s_patched = 1;
  LOGI("il2cpp", "AutoHunt.Radius patched %d/8 code sites (20.0 -> 28.0 m, leash 23.0 -> 31.0 m)", ok);
}

static float s_pet_exp_mul  = 1.0f;
static float s_pet_drop_mul = 1.0f;

static void nd_pet_set_exp_boost(float mult) {
  if (mult < 1.0f) mult = 1.0f;
  if (mult > 4.0f) mult = 4.0f;
  s_pet_exp_mul = mult;
  if (!g_acs_img_cached) return;
  set_static_f32(g_acs_img_cached, "NineD.GameCore", "CombatRuntime", "GmExpMul",
                 ((float)g_nd_mod_rates.monster_exp_pct / 100.0f) * s_pet_exp_mul);
  set_static_f32(g_acs_img_cached, "NineD.GameCore", "CombatRuntime", "GmSkillExpMul",
                 ((float)g_nd_mod_rates.skill_exp_pct / 100.0f) * s_pet_exp_mul);
  LOGI("pet", "EXP boost updated: x%.2f (mob=%.2fx skill=%.2fx)",
       (double)s_pet_exp_mul,
       (double)(((float)g_nd_mod_rates.monster_exp_pct / 100.0f) * s_pet_exp_mul),
       (double)(((float)g_nd_mod_rates.skill_exp_pct / 100.0f) * s_pet_exp_mul));
}

static void nd_pet_set_drop_boost(float mult) {
  if (mult < 1.0f) mult = 1.0f;
  if (mult > 4.0f) mult = 4.0f;
  s_pet_drop_mul = mult;
  if (!g_acs_img_cached) return;
  set_static_f32(g_acs_img_cached, "NineD.GameCore", "CombatRuntime", "GmDropMul",
                 ((float)g_nd_mod_rates.drop_rate_pct / 100.0f) * s_pet_drop_mul);
  LOGI("pet", "Drop boost updated: x%.2f (drop=%.2fx)",
       (double)s_pet_drop_mul,
       (double)(((float)g_nd_mod_rates.drop_rate_pct / 100.0f) * s_pet_drop_mul));
}

static void nd_apply_static_mod_rates(void *acs_img) {
  if (!acs_img) return;
  nd_patch_autohunt_radius(acs_img);
  set_static_u8(acs_img, "NineD.GameCore", "CombatRuntime", "GmMaxDamage",
                g_nd_mod_rates.gm_max_damage ? 1 : 0);
  set_static_f32(acs_img, "NineD.GameCore", "CombatRuntime", "GmExpMul",
                 ((float)g_nd_mod_rates.monster_exp_pct / 100.0f) * s_pet_exp_mul);
  set_static_f32(acs_img, "NineD.GameCore", "CombatRuntime", "GmSkillExpMul",
                 ((float)g_nd_mod_rates.skill_exp_pct / 100.0f) * s_pet_exp_mul);
  set_static_f32(acs_img, "NineD.GameCore", "CombatRuntime", "GmDropMul",
                 ((float)g_nd_mod_rates.drop_rate_pct / 100.0f) * s_pet_drop_mul);
  {
    int32_t exp_rate_i32 = 1;
    set_static_raw(acs_img, "NineD.Skills", "SkillExp", "ExpRate", &exp_rate_i32);
  }
  set_static_u8(acs_img, "NineD.Skills", "SkillExp", "NetDriven", 0);
  set_static_u8(acs_img, "NineD.UI", "GmPanel", "GodMode",
                g_nd_mod_rates.gm_god_mode ? 1 : 0);
  set_static_u8(acs_img, "NineD.UI", "GmPanel", "LockFullHpMp",
                g_nd_mod_rates.gm_lock_hp_mp ? 1 : 0);
  set_static_u8(acs_img, "NineD.GameCore", "TitleBook", "GmNoCooldown",
                (g_nd_mod_rates.title_no_cooldown || g_nd_mod_rates.gm_no_cooldown) ? 1 : 0);
  LOGI("il2cpp", "Applied mod rates: exp=%d%% sk=%d%% drop=%d%% bossDrop=%d%% bossSec=%d refine=%d%% gm=%d god=%d lock=%d maxDmg=%d spd=%d%% noTox=%d",
       g_nd_mod_rates.monster_exp_pct, g_nd_mod_rates.skill_exp_pct,
       g_nd_mod_rates.drop_rate_pct, g_nd_mod_rates.boss_drop_pct,
       g_nd_mod_rates.boss_respawn_sec, g_nd_mod_rates.weapon_refine_rate_pct,
       g_nd_mod_rates.enable_gm_panel, g_nd_mod_rates.gm_god_mode,
       g_nd_mod_rates.gm_lock_hp_mp, g_nd_mod_rates.gm_max_damage,
       g_nd_mod_rates.move_speed_pct, g_nd_mod_rates.no_elixir_tox);
}

/* ---- MobileHud lifecycle + DeviceStatusBar restore ---- */
typedef void (*fn_dsb_build)(void *parent, NdV2 centreBottom, void *mi);
static fn_dsb_build g_orig_dsb_build     = NULL;
static size_t       g_mh_off_root        = 0;
static void        *g_mobile_hud_inst    = NULL;
static fn_v_pm      g_orig_hud_on_destroy = NULL;

void nd_il2cpp_purge_scene_memory(const char *tag);
static int g_post_scene_purged = 0;

static void hk_hud_build_joystick(void *self, void *mi) {
  (void)mi;
  if (self) g_mobile_hud_inst = self;
  if (!self || !g_orig_dsb_build || g_mh_off_root == 0) return;
  void *root = *(void **)((uint8_t *)self + g_mh_off_root);
  if (!root) return;
  g_orig_dsb_build(root, (NdV2){ 175.0f, 20.0f }, NULL);
  LOGI("il2cpp", "DeviceStatusBar.Build invoked from BuildJoystick (root=%p)", root);
  nd_pet_on_hud_built(root);
  if (!g_post_scene_purged) {
    g_post_scene_purged = 1;
    nd_il2cpp_purge_scene_memory("PostSceneHud");
  }
}

static void hk_hud_on_destroy(void *self, void *mi) {
  if (self && self == g_mobile_hud_inst) {
    nd_pet_on_hud_destroy();
    g_mobile_hud_inst = NULL;
  }
  if (g_orig_hud_on_destroy)
    g_orig_hud_on_destroy(self, mi);
}

/* ---- Offline Quest Auto-Teleport (NineD.Service.ZoneSession.QuestWarp) ---- */
typedef void   *(*fn_qnavi_rows)(int32_t quest, void *mi);
typedef void   *(*fn_scene_of_zone)(int32_t zone, void *mi);
typedef int32_t (*fn_cur_zone_id)(void *mi);
typedef void   *(*fn_comp_get_go)(void *comp, void *mi);
typedef void   *(*fn_go_find_tag)(void *tag_str, void *mi);
typedef void    (*fn_zt_teleport)(void *player_go, NdV2 xz, void *mi);
typedef void    (*fn_zt_goscene)(void *player_go, void *scene_str, NdV2 xz,
                                 int32_t hp, int32_t mp, float invulSec,
                                 uint8_t serverDecided, void *mi);

static fn_qnavi_rows    g_fn_qnavi_rows    = NULL;
static fn_scene_of_zone g_fn_scene_of_zone = NULL;
static fn_scene_of_zone g_orig_scene_of_zone = NULL;
static fn_cur_zone_id   g_fn_cur_zone_id   = NULL;
static fn_comp_get_go   g_fn_comp_get_go   = NULL;
static fn_go_find_tag   g_fn_go_find_tag   = NULL;
static fn_zt_teleport   g_fn_zt_teleport   = NULL;
static fn_zt_goscene    g_fn_zt_goscene    = NULL;
static fn_zt_goscene    g_orig_zt_goscene  = NULL;
typedef void   (*fn_zs_load_scene)(void *self, void *target, NdV2 xz, void *mi);
static fn_zs_load_scene g_orig_zs_load_scene = NULL;
typedef void  *(*fn_res_unload_unused)(void *mi);
typedef void   (*fn_sys_gc_collect)(void *mi);
typedef int32_t (*fn_sm_get_active_scene)(void *mi);
typedef uint8_t (*fn_scene_bool)(int32_t *scene_handle, void *mi);
typedef void  *(*fn_scene_ptr)(int32_t *scene_handle, void *mi);
typedef void   (*fn_obj_destroy_imm2)(void *obj, uint8_t allow_assets, void *mi);
typedef void   (*fn_mappacks_release_except)(void *scene_str, void *mi);
typedef void   (*fn_skill_assets_clear)(void *mi);
typedef uint8_t (*fn_ls_movenext)(void *self, void *mi);
static fn_res_unload_unused       g_fn_res_unload_unused = NULL;
static fn_sys_gc_collect          g_fn_sys_gc_collect    = NULL;
static fn_sm_get_active_scene     g_fn_sm_get_active_scene = NULL;
static fn_scene_bool              g_fn_scene_is_valid    = NULL;
static fn_scene_bool              g_fn_scene_is_loaded   = NULL;
static fn_scene_ptr               g_fn_scene_get_roots   = NULL;
static fn_obj_destroy_imm2        g_fn_obj_destroy_imm2  = NULL;
static fn_mappacks_release_except g_fn_mappacks_release_except = NULL;
static fn_skill_assets_clear      g_fn_skill_assets_clear      = NULL;
static void                      *g_rt_assets_cls              = NULL;
static void                      *g_rt_assets_fld_cache        = NULL;
static fn_ls_movenext             g_orig_ls_movenext           = NULL;
static void                      *g_ls_pre_unloaded_coro = NULL;
static int                        g_ls_pre_drain_frames  = 0;

static void nd_clear_runtime_assets_cache(void) {
  if (!g_rt_assets_cls || !g_rt_assets_fld_cache || !g_il2cpp.field_static_get_value ||
      !g_il2cpp.object_get_class || !g_il2cpp.class_get_method_from_name)
    return;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(g_rt_assets_cls);
  void *dict = NULL;
  g_il2cpp.field_static_get_value(g_rt_assets_fld_cache, &dict);
  if (!dict) return;
  void *dcls = g_il2cpp.object_get_class(dict);
  if (!dcls) return;
  void *m_clear = g_il2cpp.class_get_method_from_name(dcls, "Clear", 0);
  if (!m_clear) return;
  uintptr_t fn_ptr = *(const uintptr_t *)m_clear;
  if (!fn_ptr || !g_il2cpp_base || !g_il2cpp_size ||
      fn_ptr < g_il2cpp_base || fn_ptr >= g_il2cpp_base + g_il2cpp_size)
    return;
  ((void (*)(void *, void *))fn_ptr)(dict, m_clear);
  LOGI("mem", "Cleared RuntimeAssets._cache");
}

typedef struct {
  const char *scene;
  int         mip;
  int         full_reclaim;
  int         drain_frames;
} NdSceneLoadProfile;

static const NdSceneLoadProfile k_scene_load_profiles[] = {
  { "TayTang_Play",         2, 1, 8 },
  { "HaiNam_Play",          1, 1, 6 },
  { "TeDanHacKyLan_Play",   1, 1, 6 },
  { "TeDanHuyetKyLan_Play", 1, 1, 6 },
  { "HoangKimThanh_Play",   1, 1, 6 },
  { "KimVuong_Play",        1, 1, 6 },
  { "HacChu_Play",          1, 1, 6 },
  { "BaVuongQuyet_Play",    1, 1, 6 },
  { "VoTanMaGiao_Play",     1, 1, 6 },
  { "VoTanVoDang_Play",     1, 1, 6 },
};

static int g_last_loaded_scene_heavy = 0;

static unsigned nd_scene_bundle_size_mb(const char *scene_name) {
  if (!scene_name || !*scene_name) return 0;
  char lower[96];
  size_t i = 0;
  for (; scene_name[i] && i + 1 < sizeof(lower); i++)
    lower[i] = (char)tolower((unsigned char)scene_name[i]);
  lower[i] = '\0';

  char path[256];
  snprintf(path, sizeof(path), "%s/assets/packs/map_%s.bundle", cp_game_root(), lower);
  struct stat st;
  if (stat(path, &st) != 0 || st.st_size <= 0)
    return 0;
  return (unsigned)(((uint64_t)st.st_size + (1ULL << 19)) >> 20);
}

static void nd_classify_scene_load(const char *scene_name,
                                   int        *out_mip,
                                   int        *out_full_reclaim,
                                   int        *out_drain_frames,
                                   unsigned   *out_bundle_mb) {
  unsigned bundle_mb = nd_scene_bundle_size_mb(scene_name);
  int mip          = 0;
  int full_reclaim = 0;
  int drain        = 4;

  /* 1. General bundle-size policy (covers all existing & future map_*.bundle) */
  if (bundle_mb >= 220u) {
    mip          = 2;
    full_reclaim = 1;
    drain        = 8;
  } else if (bundle_mb >= 65u) {
    mip          = 1;
    full_reclaim = 1;
    drain        = 6;
  } else if (bundle_mb >= 45u) {
    mip          = 0;
    full_reclaim = 1;
    drain        = 6;
  }

  /* 2. Per-map explicit override table */
  if (scene_name && *scene_name) {
    size_t n = sizeof(k_scene_load_profiles) / sizeof(k_scene_load_profiles[0]);
    for (size_t i = 0; i < n; i++) {
      if (strcmp(scene_name, k_scene_load_profiles[i].scene) == 0) {
        if (k_scene_load_profiles[i].mip > mip)
          mip = k_scene_load_profiles[i].mip;
        if (k_scene_load_profiles[i].full_reclaim)
          full_reclaim = 1;
        if (k_scene_load_profiles[i].drain_frames > drain)
          drain = k_scene_load_profiles[i].drain_frames;
        break;
      }
    }
  }

  /* 3. Outgoing heavy scene or elevated live GPU/IO pressure -> always full reclaim & drain */
  unsigned gpua = cp_gpua_live_mb();
  unsigned nv_bo = 0, nv_pbo = 0, nv_mb = 0;
  cp_nvmap_stats(&nv_bo, &nv_pbo, &nv_mb);
  unsigned oc_l = 0, oc_p = 0, oc_o = 0;
  nd_oc_get_stats(&oc_l, &oc_p, &oc_o);

  if (g_last_loaded_scene_heavy || gpua >= 240u || nv_mb >= 360u || oc_l >= 720u) {
    full_reclaim = 1;
    if (drain < 6) drain = 6;
  }
  if (mip == 0 && bundle_mb >= 35u && (gpua >= 260u || nv_mb >= 340u))
    mip = 1;

  if (out_mip)          *out_mip = mip;
  if (out_full_reclaim) *out_full_reclaim = full_reclaim;
  if (out_drain_frames) *out_drain_frames = drain;
  if (out_bundle_mb)    *out_bundle_mb = bundle_mb;
}

static void nd_run_gc_collect(void) {
  if (g_il2cpp.gc_collect) g_il2cpp.gc_collect(2);
  else if (g_fn_sys_gc_collect) g_fn_sys_gc_collect(NULL);
}

void nd_il2cpp_purge_scene_memory(const char *tag) {
  static uint64_t last_purge_ms = 0;
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  uint64_t now_ms = (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
  if (now_ms - last_purge_ms < 800ULL) return;
  last_purge_ms = now_ms;
  nd_unity_log_tex_strip_stats(tag);
  if (tag && strcmp(tag, "PostSceneHud") == 0)
    nd_unity_set_global_mipmap_limit(0);
  nd_reclaim_io_caches(0); /* purge transient per-scene blocks only; keep g_ra_pinned hot */
  nd_run_gc_collect();
  if (g_fn_res_unload_unused) g_fn_res_unload_unused(NULL);
  LOGI("mem", "Scene transition memory purge (%s)", tag ? tag : "?");
}

static void nd_apply_custom_loading_bg(void *ls_this, const char *scene_name);

static uint8_t hk_ls_movenext(void *self, void *mi) {
  /* Intercept LoadingScreen.<Run>d__27.MoveNext at state == 1 (after the opaque
   * loading overlay/art covers the screen, BEFORE MapPacks.Ensure and
   * SceneManager.LoadSceneAsync). Tear down the outgoing scene and unload its
   * AssetBundles first, then yield UnloadUnusedAssets + 3 render frames so
   * GL/nvMapClose frees complete before allocating the destination zone. */
  if (self) {
    int32_t state = *(int32_t *)((uint8_t *)self + 16);
    void *target_scene = *(void **)((uint8_t *)self + 40);
    if (state == 1 && target_scene) {
      char tname[96];
      tname[0] = '\0';
      il2cpp_str_to_utf8(target_scene, tname, sizeof(tname));
      int want_mip = 0, full_reclaim = 0, drain_frames = 4;
      unsigned bundle_mb = 0;
      nd_classify_scene_load(tname, &want_mip, &full_reclaim, &drain_frames, &bundle_mb);
      if (self != g_ls_pre_unloaded_coro) {
        if (g_wrfx_aura_gc && g_il2cpp.gchandle_free) {
          g_il2cpp.gchandle_free(g_wrfx_aura_gc);
          g_wrfx_aura_gc = NULL;
        }
        nd_pet_on_scene_teardown();
        int prev_heavy         = g_last_loaded_scene_heavy;
        g_ls_pre_unloaded_coro = self;
        g_ls_pre_drain_frames  = drain_frames;
        g_post_scene_purged    = 0;
        int destroyed = 0;
        void *ls_this = *(void **)((uint8_t *)self + 32);
        nd_apply_custom_loading_bg(ls_this, tname);
        void *ls_go = (ls_this && g_fn_comp_get_go) ? g_fn_comp_get_go(ls_this, NULL) : NULL;
        if (g_fn_sm_get_active_scene && g_fn_scene_is_valid && g_fn_scene_is_loaded &&
            g_fn_scene_get_roots && g_fn_obj_destroy_imm2) {
          int32_t active_scene = g_fn_sm_get_active_scene(NULL);
          if (g_fn_scene_is_valid(&active_scene, NULL) &&
              g_fn_scene_is_loaded(&active_scene, NULL)) {
            void *roots = g_fn_scene_get_roots(&active_scene, NULL);
            if (roots) {
              int32_t count = *(int32_t *)((uint8_t *)roots + 24);
              for (int32_t i = 0; i < count; i++) {
                void *go = *(void **)((uint8_t *)roots + 32 + (size_t)i * 8);
                if (go && go != ls_go) {
                  g_fn_obj_destroy_imm2(go, 0, NULL);
                  destroyed++;
                }
              }
            }
          }
        }
        if (g_fn_skill_assets_clear)
          g_fn_skill_assets_clear(NULL);
        if (g_fn_mappacks_release_except)
          g_fn_mappacks_release_except(target_scene, NULL);
        nd_clear_runtime_assets_cache();
        nd_unity_set_global_mipmap_limit(want_mip);
        nd_run_gc_collect();
        {
          size_t reclaim_mb = 0;
          if (full_reclaim)
            reclaim_mb = (want_mip >= 2 || bundle_mb >= 220u) ? (size_t)-1 : 270u;
          nd_reclaim_io_caches(reclaim_mb);
        }
        unsigned gpua = cp_gpua_live_mb();
        unsigned nv_bo = 0, nv_pbo = 0, nv_mb = 0;
        cp_nvmap_stats(&nv_bo, &nv_pbo, &nv_mb);
        unsigned oc_l = 0, oc_p = 0, oc_o = 0;
        nd_oc_get_stats(&oc_l, &oc_p, &oc_o);
        void **cur_slot = (void **)((uint8_t *)self + 24);
        if (g_fn_res_unload_unused) {
          void *op = g_fn_res_unload_unused(NULL);
          *cur_slot = op;
          if (g_il2cpp.gc_wbarrier_set_field && op)
            g_il2cpp.gc_wbarrier_set_field(self, cur_slot, op);
          LOGI("mem", "Pre-load teardown (%s, bundle=%uMB mip=%d reclaim=%d drain=%d prevHeavy=%d gpua=%uMB nv=%uMB oc=%uMB): destroyed=%d -> yielding UnloadUnusedAssets",
               tname[0] ? tname : "?", bundle_mb, want_mip, full_reclaim, drain_frames,
               prev_heavy, gpua, nv_mb, oc_l, destroyed);
          return 1;
        }
        *cur_slot = NULL;
        LOGI("mem", "Pre-load teardown (%s, bundle=%uMB mip=%d reclaim=%d drain=%d prevHeavy=%d gpua=%uMB nv=%uMB oc=%uMB): destroyed=%d -> draining render frames",
             tname[0] ? tname : "?", bundle_mb, want_mip, full_reclaim, drain_frames,
             prev_heavy, gpua, nv_mb, oc_l, destroyed);
        return 1;
      } else if (g_ls_pre_drain_frames > 0) {
        g_ls_pre_drain_frames--;
        void **cur_slot = (void **)((uint8_t *)self + 24);
        *cur_slot = NULL;
        return 1;
      } else {
        g_ls_pre_unloaded_coro = NULL;
        g_ls_pre_drain_frames  = 0;
        g_last_loaded_scene_heavy = (want_mip > 0 || bundle_mb >= 65u) ? 1 : 0;
        nd_unity_set_global_mipmap_limit(want_mip);
        nd_run_gc_collect();
        nd_reclaim_io_caches((full_reclaim && (want_mip >= 2 || bundle_mb >= 220u)) ? (size_t)-1 : 0);
        LOGI("mem", "Pre-load complete for '%s' (bundle=%uMB mipLimit=%d reclaim=%d) -> starting MapPacks.Ensure / LoadSceneAsync",
             tname[0] ? tname : "?", bundle_mb, want_mip, full_reclaim);
      }
    }
  }
  return g_orig_ls_movenext ? g_orig_ls_movenext(self, mi) : 0;
}

static void *nd_remap_missing_scene(void *scene_str, NdV2 *xz_opt) {
  if (!scene_str || !g_il2cpp.string_new) return scene_str;
  char sc[96];
  sc[0] = '\0';
  il2cpp_str_to_utf8(scene_str, sc, sizeof(sc));
  if (strcmp(sc, "DongThanDien_Play") == 0) {
    if (xz_opt) *xz_opt = (NdV2){ 149.7f, 100.0f };
    LOGI("warp", "Remapped missing scene DongThanDien_Play -> TeDanHacKyLan_Play");
    return g_il2cpp.string_new("TeDanHacKyLan_Play");
  }
  if (strcmp(sc, "TayThanDien_Play") == 0) {
    if (xz_opt) *xz_opt = (NdV2){ 149.7f, 100.0f };
    LOGI("warp", "Remapped missing scene TayThanDien_Play -> TeDanHuyetKyLan_Play");
    return g_il2cpp.string_new("TeDanHuyetKyLan_Play");
  }
  return scene_str;
}

static void hk_zt_goscene(void *player_go, void *scene_str, NdV2 xz,
                          int32_t hp, int32_t mp, float invulSec,
                          uint8_t serverDecided, void *mi) {
  (void)mi;
  scene_str = nd_remap_missing_scene(scene_str, &xz);
  g_post_scene_purged = 0;
  nd_il2cpp_purge_scene_memory("ZoneTravel.GoScene");
  if (g_orig_zt_goscene)
    g_orig_zt_goscene(player_go, scene_str, xz, hp, mp, invulSec, serverDecided, NULL);
}

static void hk_zs_load_scene(void *self, void *target, NdV2 xz, void *mi) {
  (void)mi;
  target = nd_remap_missing_scene(target, &xz);
  g_post_scene_purged = 0;
  nd_il2cpp_purge_scene_memory("ZoneSession.LoadZoneScene");
  if (g_orig_zs_load_scene)
    g_orig_zs_load_scene(self, target, xz, NULL);
}

/* ---- Switch controller gameplay hotkeys (+ Inv, - Char, StickL/StickR QuickBar, ZR Khinh, ZL VanKhi, A Context Action) ---- */
typedef void    (*fn_v_i32)(int32_t a, void *mi);
typedef void    (*fn_v_p)(void *a, void *mi);
typedef uint8_t (*fn_u8_p)(void *a, void *mi);
typedef void   *(*fn_p_p)(void *a, void *mi);
typedef void   *(*fn_p_pp)(void *a, void *b, void *mi);
typedef uint8_t (*fn_u8_pp)(void *a, void *b, void *mi);
typedef void    (*fn_v_pp)(void *a, void *b, void *mi);
typedef NdV3    (*fn_v3_p)(void *a, void *mi);

static fn_v_p   g_fn_gw_bind            = NULL; /* NineD.UI9D.GameWindows.Bind(GameObject) */
static fn_v_0   g_fn_gw_toggle_inv      = NULL; /* NineD.UI9D.GameWindows.ToggleInventory() */
static fn_v_i32 g_fn_gw_toggle_char     = NULL; /* NineD.UI9D.GameWindows.ToggleCharacter(int) */
static fn_v_i32 g_fn_qb_page_step       = NULL; /* NineD.UI.QuickBar.PageStep(int) */
static fn_v_p   g_fn_sr_vankhi_press    = NULL; /* NineD.Skills.SkillRuntime.VanKhiPress() */
static fn_v_p   g_fn_mh_basic_attack    = NULL; /* NineD.UI.MobileHud.BasicAttackPress() */
static fn_v_p   g_fn_mh_talk_press      = NULL; /* NineD.UI.MobileHud.TalkPress() */
static fn_p_pp  g_fn_mh_next_enemy      = NULL; /* NineD.UI.MobileHud.NextEnemy(Combatant) */
static fn_u8_pp g_fn_mh_is_enemy        = NULL; /* NineD.UI.MobileHud.IsEnemy(Combatant) */
static fn_p_p   g_fn_sr_get_sel_combo   = NULL; /* NineD.Skills.SkillRuntime.get_SelectedCombo() */
static fn_u8_pp g_fn_sr_attack_combo    = NULL; /* NineD.Skills.SkillRuntime.AttackWithSelectedCombo(Combatant) */
static fn_v_0   g_fn_gs_target          = NULL; /* NineD.Audio.GameSounds.Target() */
static size_t   g_sr_off_cur_target     = 0;    /* SkillRuntime.CurrentTarget */
static fn_u8_pp g_fn_gi_may_pick        = NULL; /* NineD.Items.GroundItem.MayPick(GameObject) */
static fn_v_pp  g_fn_gi_use             = NULL; /* NineD.Items.GroundItem.Use(GameObject) */
static fn_p_p   g_fn_comp_get_tr        = NULL; /* UnityEngine.Component.get_transform() */
static fn_v3_p  g_fn_tr_get_pos         = NULL; /* UnityEngine.Transform.get_position() */
static fn_u8_p  g_fn_go_active_self     = NULL; /* UnityEngine.GameObject.get_activeSelf() */
static fn_u8_p  g_fn_obj_alive          = NULL; /* UnityEngine.Object.op_Implicit(Object) */
static size_t   g_vd_off_skills         = 0;
static size_t   g_vd_off_hud_khinh_held = 0;
static size_t   g_mh_off_talk_rt        = 0;
static size_t   g_mh_off_talk_npc       = 0;
static size_t   g_gi_off_zone_drop      = 0;
static fn_v_0   g_fn_gs_error           = NULL; /* NineD.Audio.GameSounds.Error() */

/* Vận Công <-> Khinh Công mutual exclusion globals & helpers */
typedef void (*fn_sr_sit_start)(void *self, int32_t skill_id, void *mi);
static fn_u8_p         g_fn_sr_vk_chan        = NULL; /* SkillRuntime.get_VanKhiChanneling */
static fn_u8_p         g_fn_sr_sitting        = NULL; /* SkillRuntime.get_Sitting */
static fn_u8_p         g_fn_sr_standup        = NULL; /* SkillRuntime.get_StandingUp */
static fn_v_pp         g_fn_sr_reject         = NULL; /* SkillRuntime.Reject(string) */
static fn_u8_p         g_fn_vd_khinh_active   = NULL; /* VoDangPlayerController.get_KhinhActive */
static fn_v_pp         g_orig_vd_quick_khinh  = NULL;
static fn_v_p          g_orig_vd_update_khinh = NULL;
static fn_v_p          g_orig_sr_vankhi_press = NULL;
static fn_sr_sit_start g_orig_sr_sit_start    = NULL;
static uint64_t        g_vk_khinh_msg_ms      = 0;

static int nd_is_meditating(void *skills) {
  if (!skills || (g_fn_obj_alive && !g_fn_obj_alive(skills, NULL))) return 0;
  if (g_fn_sr_vk_chan && g_fn_sr_vk_chan(skills, NULL)) return 1;
  if (g_fn_sr_sitting && g_fn_sr_sitting(skills, NULL)) return 1;
  if (g_fn_sr_standup && g_fn_sr_standup(skills, NULL)) return 1;
  return 0;
}

static int nd_is_khinh_active(void *vd_ctrl) {
  if (!vd_ctrl || (g_fn_obj_alive && !g_fn_obj_alive(vd_ctrl, NULL))) return 0;
  if (g_fn_vd_khinh_active && g_fn_vd_khinh_active(vd_ctrl, NULL)) return 1;
  if (g_vd_off_hud_khinh_held > 0 &&
      *(const uint8_t *)((const uint8_t *)vd_ctrl + g_vd_off_hud_khinh_held) != 0)
    return 1;
  return 0;
}

static void nd_vk_khinh_reject(void *skills, const char *msg) {
  uint64_t now_ms = armTicksToNs(armGetSystemTick()) / 1000000ULL;
  if (g_vk_khinh_msg_ms > 0 && now_ms >= g_vk_khinh_msg_ms &&
      (now_ms - g_vk_khinh_msg_ms) < 800ULL)
    return;
  g_vk_khinh_msg_ms = now_ms;
  if (skills && g_fn_sr_reject && g_il2cpp.string_new &&
      (!g_fn_obj_alive || g_fn_obj_alive(skills, NULL))) {
    g_fn_sr_reject(skills, g_il2cpp.string_new(msg), NULL);
  } else if (g_fn_gs_error) {
    g_fn_gs_error(NULL);
  }
}

static int get_static_raw(void *img, const char *ns, const char *cls_name, const char *fld_name, void *out);

static int nd_get_comp_xz(void *comp, float *ox, float *oz) {
  if (!comp || !g_fn_comp_get_tr || !g_fn_tr_get_pos) return 0;
  if (g_fn_obj_alive && !g_fn_obj_alive(comp, NULL)) return 0;
  void *tr = g_fn_comp_get_tr(comp, NULL);
  if (!tr) return 0;
  NdV3 pos = g_fn_tr_get_pos(tr, NULL);
  if (ox) *ox = pos.x;
  if (oz) *oz = pos.z;
  return 1;
}

static void nd_handle_context_action_a(void *vd_ctrl) {
  if (!vd_ctrl) return;
  void *hud = g_mobile_hud_inst;
  if (hud && g_fn_obj_alive && !g_fn_obj_alive(hud, NULL)) {
    g_mobile_hud_inst = NULL;
    hud = NULL;
  }

  void *player_go = g_fn_comp_get_go ? g_fn_comp_get_go(vd_ctrl, NULL) : NULL;
  float px = 0.0f, pz = 0.0f;
  if (!nd_get_comp_xz(vd_ctrl, &px, &pz)) {
    if (hud && g_fn_mh_basic_attack) g_fn_mh_basic_attack(hud, NULL);
    return;
  }

  /* 1. Nearest talkable NPC with visible talk icon */
  float best_npc_d = 1e9f;
  int has_npc = 0;
  if (hud && g_fn_mh_talk_press && g_mh_off_talk_rt > 0 && g_mh_off_talk_npc > 0 &&
      g_fn_comp_get_go && g_fn_go_active_self) {
    void *talk_rt  = *(void **)((uint8_t *)hud + g_mh_off_talk_rt);
    void *talk_npc = *(void **)((uint8_t *)hud + g_mh_off_talk_npc);
    if (talk_rt && talk_npc &&
        (!g_fn_obj_alive || (g_fn_obj_alive(talk_rt, NULL) && g_fn_obj_alive(talk_npc, NULL)))) {
      void *rt_go = g_fn_comp_get_go(talk_rt, NULL);
      if (rt_go && g_fn_go_active_self(rt_go, NULL)) {
        float nx = 0.0f, nz = 0.0f;
        if (nd_get_comp_xz(talk_npc, &nx, &nz)) {
          best_npc_d = hypotf(nx - px, nz - pz);
          has_npc = 1;
        }
      }
    }
  }

  /* 2. Nearest pickable GroundItem within GroundItem.Use pickup radius (1.35m / 1.30m zoneDrop) */
  void *best_item = NULL;
  float best_item_d = 1e9f;
  if (player_go && g_fn_gi_may_pick && g_fn_gi_use && g_acs_img_cached) {
    void *gi_list = NULL;
    if (get_static_raw(g_acs_img_cached, "NineD.Items", "GroundItem", "All", &gi_list) && gi_list) {
      void *items = *(void **)((uint8_t *)gi_list + 16);
      int32_t size = *(const int32_t *)((const uint8_t *)gi_list + 24);
      if (items && size > 0) {
        uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)items + 24);
        int32_t n = ((uintptr_t)size < arr_len) ? size : (int32_t)arr_len;
        if (n > 256) n = 256;
        void **arr = (void **)((uint8_t *)items + 32);
        for (int32_t i = 0; i < n; i++) {
          void *gi = arr[i];
          if (!gi || (g_fn_obj_alive && !g_fn_obj_alive(gi, NULL))) continue;
          if (!g_fn_gi_may_pick(gi, player_go, NULL)) continue;
          float ix = 0.0f, iz = 0.0f;
          if (!nd_get_comp_xz(gi, &ix, &iz)) continue;
          float d = hypotf(ix - px, iz - pz);
          uint8_t is_zone = (g_gi_off_zone_drop > 0)
                              ? *(const uint8_t *)((const uint8_t *)gi + g_gi_off_zone_drop)
                              : 0;
          float max_r = is_zone ? 1.30f : 1.35f;
          if (d <= max_r && d < best_item_d) {
            best_item = gi;
            best_item_d = d;
          }
        }
      }
    }
  }

  /* 3. Nearest living monster */
  float best_mob_d = 1e9f;
  int has_mob = 0;
  if (hud && g_fn_mh_next_enemy) {
    void *enemy = g_fn_mh_next_enemy(hud, NULL, NULL);
    if (enemy && (!g_fn_obj_alive || g_fn_obj_alive(enemy, NULL))) {
      float mx = 0.0f, mz = 0.0f;
      if (nd_get_comp_xz(enemy, &mx, &mz)) {
        best_mob_d = hypotf(mx - px, mz - pz);
        has_mob = 1;
      }
    }
  }
  (void)has_mob;

  if (has_npc && best_npc_d <= best_item_d && best_npc_d <= best_mob_d) {
    g_fn_mh_talk_press(hud, NULL);
  } else if (best_item && best_item_d <= best_mob_d) {
    g_fn_gi_use(best_item, player_go, NULL);
  } else {
    void *skills = (g_vd_off_skills > 0) ? *(void **)((uint8_t *)vd_ctrl + g_vd_off_skills) : NULL;
    if (skills && g_fn_obj_alive && !g_fn_obj_alive(skills, NULL)) skills = NULL;
    void *sel_combo = (skills && g_fn_sr_get_sel_combo && g_fn_sr_attack_combo)
                        ? g_fn_sr_get_sel_combo(skills, NULL)
                        : NULL;
    if (sel_combo) {
      void *tgt = (g_sr_off_cur_target > 0)
                    ? *(void **)((uint8_t *)skills + g_sr_off_cur_target)
                    : NULL;
      int valid = (tgt != NULL) && (!hud || !g_fn_mh_is_enemy || g_fn_mh_is_enemy(hud, tgt, NULL));
      if (!valid && hud && g_fn_mh_next_enemy) {
        tgt = g_fn_mh_next_enemy(hud, NULL, NULL);
        if (tgt) {
          if (g_fn_gs_target) g_fn_gs_target(NULL);
          if (g_sr_off_cur_target > 0)
            *(void **)((uint8_t *)skills + g_sr_off_cur_target) = tgt;
        }
      }
      if (tgt) g_fn_sr_attack_combo(skills, tgt, NULL);
      return;
    }
    if (hud && g_fn_mh_basic_attack)
      g_fn_mh_basic_attack(hud, NULL);
  }
}

static void nd_handle_switch_hotkeys(void *vd_ctrl) {
  if (!vd_ctrl) return;
  const uint64_t mask = HidNpadButton_Plus | HidNpadButton_Minus |
                        HidNpadButton_StickL | HidNpadButton_StickR |
                        HidNpadButton_ZR | HidNpadButton_ZL |
                        HidNpadButton_A;
  uint64_t down = nd_input_consume_buttons_down(mask);
  if (!down) return;

  /* + : Open/Close Inventory (Túi đồ) */
  if ((down & HidNpadButton_Plus) && g_fn_gw_toggle_inv) {
    void *go = g_fn_comp_get_go ? g_fn_comp_get_go(vd_ctrl, NULL) : NULL;
    if (g_fn_gw_bind && go) g_fn_gw_bind(go, NULL);
    g_fn_gw_toggle_inv(NULL);
  }

  /* - : Open/Close Character (Nhân vật) */
  if ((down & HidNpadButton_Minus) && g_fn_gw_toggle_char) {
    void *go = g_fn_comp_get_go ? g_fn_comp_get_go(vd_ctrl, NULL) : NULL;
    if (g_fn_gw_bind && go) g_fn_gw_bind(go, NULL);
    g_fn_gw_toggle_char(0, NULL);
  }

  /* StickL & StickR (Joy-Con stick clicks) : Switch Skill Bar page */
  if (g_fn_qb_page_step) {
    if (down & HidNpadButton_StickL)
      g_fn_qb_page_step(-1, NULL);
    else if (down & HidNpadButton_StickR)
      g_fn_qb_page_step(1, NULL);
  }

  /* ZR : Toggle Khinh Công (exact match to MobileHud Khinh button) */
  if ((down & HidNpadButton_ZR) && g_vd_off_hud_khinh_held > 0) {
    uint8_t *flag = (uint8_t *)vd_ctrl + g_vd_off_hud_khinh_held;
    if (*flag == 0) {
      void *skills = (g_vd_off_skills > 0) ? *(void **)((uint8_t *)vd_ctrl + g_vd_off_skills) : NULL;
      if (nd_is_meditating(skills)) {
        nd_vk_khinh_reject(skills, "Không thể thi triển khinh công khi đang vận công.");
      } else {
        *flag = 1u;
      }
    } else {
      *flag = 0u;
    }
  }

  /* ZL : Vận Công (SkillRuntime.VanKhiPress) */
  if ((down & HidNpadButton_ZL) && g_fn_sr_vankhi_press && g_vd_off_skills > 0) {
    void *skills = *(void **)((uint8_t *)vd_ctrl + g_vd_off_skills);
    if (skills && (!g_fn_obj_alive || g_fn_obj_alive(skills, NULL)))
      g_fn_sr_vankhi_press(skills, NULL);
  }

  /* A : Context-sensitive Talk NPC / Pick up GroundItem / Attack Monster (skip while NPC dialog open) */
  if ((down & HidNpadButton_A) && !nd_npc_dialog_is_open()) {
    nd_handle_context_action_a(vd_ctrl);
  }
}

static uint8_t hk_zone_quest_warp(int32_t quest_id, int32_t index, void *mi) {
  (void)mi;
  if (!g_fn_qnavi_rows || !g_fn_zt_teleport) return 0;

  void *list = g_fn_qnavi_rows(quest_id, NULL);
  if (!list) return 0;

  void *items = *(void **)((const uint8_t *)list + 16);
  int32_t size = *(const int32_t *)((const uint8_t *)list + 24);
  if (!items || size <= 0 || index < 0 || index >= size) return 0;

  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)items + 24);
  if ((uintptr_t)index >= arr_len) return 0;

  const NdQuestNaviRow *rows = (const NdQuestNaviRow *)((const uint8_t *)items + 32);
  NdQuestNaviRow row = rows[index];

  void *player_go = NULL;
  if (g_vd_last_ctrl && g_fn_comp_get_go)
    player_go = g_fn_comp_get_go(g_vd_last_ctrl, NULL);
  if (!player_go && g_fn_go_find_tag && g_il2cpp.string_new)
    player_go = g_fn_go_find_tag(g_il2cpp.string_new("Player"), NULL);
  if (!player_go) {
    LOGW("il2cpp", "Offline QuestWarp: player GameObject not found (quest=%d idx=%d)",
         quest_id, index);
    return 0;
  }

  int32_t cur_zone = g_fn_cur_zone_id ? g_fn_cur_zone_id(NULL) : row.zone;
  LOGI("il2cpp", "Offline QuestWarp: quest=%d idx=%d -> zone=%d (cur=%d) pos=(%.1f, %.1f)",
       quest_id, index, row.zone, cur_zone, (double)row.x, (double)row.z);

  if (row.zone == cur_zone || !g_fn_scene_of_zone || !g_fn_zt_goscene) {
    g_fn_zt_teleport(player_go, (NdV2){ row.x, row.z }, NULL);
  } else {
    void *scene_str = g_fn_scene_of_zone(row.zone, NULL);
    if (scene_str)
      g_fn_zt_goscene(player_go, scene_str, (NdV2){ row.x, row.z }, -1, -1, 0.0f, 1, NULL);
    else
      g_fn_zt_teleport(player_go, (NdV2){ row.x, row.z }, NULL);
  }
  return 1;
}
static void hk_tsk_get_selection(int32_t *start, int32_t *length) {
  if (start)  *start  = 0;
  if (length) *length = 0;
}

static void hk_if_on_select(void *self, void *event_data, void *mi) {
  (void)mi;
  /* Skip InputField.ActivateInputField on focus/Select(): only forward Base. */
  if (g_orig_sel_on_select) g_orig_sel_on_select(self, event_data, NULL);
}

static void hk_if_on_pointer_click(void *self, void *event_data, void *mi) {
  (void)mi;
  if (!self || !event_data) return;
  int32_t button = *(const int32_t *)((const uint8_t *)event_data + 392);
  if (button != 0) return;
  /* Clear any stale sentinel handle so ActivateInputField always opens swkbd. */
  if (g_orig_if_deactivate) g_orig_if_deactivate(self, NULL);
  g_swkbd_armed_until = port_frame_count() + 4u;
  if (g_orig_if_activate) g_orig_if_activate(self, NULL);
}

static void *hk_tsk_ctor_helper(const NdTskArgs *args, void *text_str, void *placeholder_str) {
  if (g_if_hooks_active) {
    uint32_t now_f = port_frame_count();
    if (!g_swkbd_armed_until || now_f > g_swkbd_armed_until) {
      g_swkbd_suppressed++;
      if (g_swkbd_suppressed <= 10) {
        LOGI("swkbd", "suppressed auto-open #%u (frame=%u)", g_swkbd_suppressed, now_f);
      }
      g_swkbd_status = 2; /* Canceled */
      return (void *)(uintptr_t)0x1001;
    }
    g_swkbd_armed_until = 0;
  }

  char init_buf[768];
  char guide_buf[256];
  il2cpp_str_to_utf8(text_str, init_buf, sizeof(init_buf));
  il2cpp_str_to_utf8(placeholder_str, guide_buf, sizeof(guide_buf));

  snprintf(g_swkbd_text, sizeof(g_swkbd_text), "%s", init_buf);

  SwkbdConfig kbd;
  Result rc = swkbdCreate(&kbd, 0);
  if (R_SUCCEEDED(rc)) {
    SwkbdType sw_type = SwkbdType_Normal;
    if (args && args->secure) {
      swkbdConfigMakePresetPassword(&kbd);
      if (args->keyboardType == 4 /* NumberPad */)
        swkbdConfigSetType(&kbd, SwkbdType_NumPad);
      sw_type = kbd.arg.arg.arg.type;
    } else {
      swkbdConfigMakePresetDefault(&kbd);
      if (args && args->keyboardType == 4 /* NumberPad */) {
        sw_type = SwkbdType_NumPad;
      } else {
        /* Default preset sets SwkbdType_QWERTY (HOS KeyboardMode_Ascii), which
         * hides extended Latin / accented characters (á à í ì ...). Use
         * SwkbdType_Normal (HOS KeyboardMode_Full) to expose full Latin/accent
         * keys and Globe language layouts. */
        sw_type = SwkbdType_Normal;
        swkbdConfigSetKeySetDisableBitmask(&kbd, 0);
      }
      swkbdConfigSetType(&kbd, sw_type);
      swkbdConfigSetReturnButtonFlag(&kbd, (args && args->multiline) ? 1 : 0);
    }

    swkbdConfigSetInitialText(&kbd, init_buf);
    if (guide_buf[0])
      swkbdConfigSetGuideText(&kbd, guide_buf);

    u32 maxlen = (args && args->characterLimit > 0 && args->characterLimit < 250)
                   ? (u32)args->characterLimit
                   : 64u;
    swkbdConfigSetStringLenMax(&kbd, maxlen);
    swkbdConfigSetBlurBackground(&kbd, 1);

    diag_frame((int)port_frame_count());
    char tmp[768] = "";
    rc = swkbdShow(&kbd, tmp, sizeof(tmp));
    swkbdClose(&kbd);
    cp_reassert_main_tls();
    diag_frame((int)port_frame_count());
    nd_input_reset_after_applet();

    if (R_SUCCEEDED(rc)) {
      snprintf(g_swkbd_text, sizeof(g_swkbd_text), "%s", tmp);
      g_swkbd_status = 1; /* Done */
    } else {
      snprintf(g_swkbd_text, sizeof(g_swkbd_text), "%s", init_buf);
      g_swkbd_status = 2; /* Canceled */
    }
    LOGI("swkbd", "open secure=%u ktype=%u swtype=%u multi=%u max=%u -> rc=0x%x status=%d len=%zu",
         args ? args->secure : 0u,
         args ? args->keyboardType : 0u,
         (unsigned)sw_type,
         args ? args->multiline : 0u,
         (unsigned)maxlen, (unsigned)rc,
         g_swkbd_status, strlen(g_swkbd_text));
  } else {
    g_swkbd_status = 2;
    LOGW("swkbd", "swkbdCreate failed rc=0x%x", (unsigned)rc);
  }

  return (void *)(uintptr_t)0x1001;
}

static void *hk_tsk_get_text(void *self) {
  (void)self;
  return g_il2cpp.string_new ? g_il2cpp.string_new(g_swkbd_text) : NULL;
}

static void hk_tsk_set_text(void *self, void *val) {
  (void)self;
  il2cpp_str_to_utf8(val, g_swkbd_text, sizeof(g_swkbd_text));
}

static int32_t hk_tsk_get_status(void *self) {
  (void)self;
  return g_swkbd_status;
}

/* ---- PlayerPrefs SD persistence hooks (sdmc:/switch/9dragons_nx/prefs.kv) ---- */
static int g_pp_log = 0;
static int pp_key_sensitive(const char *k) {
  if (!k) return 1;
  return strstr(k, "pass") != NULL || strstr(k, "Pass") != NULL ||
         strstr(k, "pw") != NULL || strstr(k, "Pw") != NULL ||
         strstr(k, "token") != NULL || strstr(k, "Token") != NULL ||
         strstr(k, "auth") != NULL || strstr(k, "Auth") != NULL ||
         strstr(k, "email") != NULL || strstr(k, "Email") != NULL;
}

static uint8_t hk_pp_TrySetInt(void *key_str, int32_t val) {
  char k[256], b[32];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  if (!k[0]) return 0;
  snprintf(b, sizeof(b), "%d", val);
  nx_prefs_set('I', k, b);
  if (g_pp_log < 30 && !pp_key_sensitive(k)) {
    g_pp_log++;
    LOGI("prefs", "SetInt('%s', %d)", k, val);
  }
  return 1;
}

static void hk_pp_SetInt(void *key_str, int32_t val) {
  (void)hk_pp_TrySetInt(key_str, val);
}

static int32_t hk_pp_GetInt_2(void *key_str, int32_t def_val) {
  char k[256];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  if (g_nd_debug_cfg.post_fx >= 0 && strcmp(k, "9d_postfx") == 0)
    return g_nd_debug_cfg.post_fx ? 1 : 0;
  const char *v = k[0] ? nx_prefs_get(k) : NULL;
  int32_t r = v ? (int32_t)strtoll(v, NULL, 10) : def_val;
  if (g_pp_log < 30 && k[0] && !pp_key_sensitive(k)) {
    g_pp_log++;
    LOGI("prefs", "GetInt('%s', def=%d, hit=%d) -> %d", k, def_val, v != NULL, r);
  }
  return r;
}

static int32_t hk_pp_GetInt_1(void *key_str) {
  return hk_pp_GetInt_2(key_str, 0);
}

static uint8_t hk_pp_TrySetFloat(void *key_str, float val) {
  char k[256], b[40];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  if (!k[0]) return 0;
  snprintf(b, sizeof(b), "%.9g", (double)val);
  nx_prefs_set('F', k, b);
  if (g_pp_log < 30 && !pp_key_sensitive(k)) {
    g_pp_log++;
    LOGI("prefs", "SetFloat('%s', %.3f)", k, (double)val);
  }
  return 1;
}

static void hk_pp_SetFloat(void *key_str, float val) {
  (void)hk_pp_TrySetFloat(key_str, val);
}

static float hk_pp_GetFloat_2(void *key_str, float def_val) {
  char k[256];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  const char *v = k[0] ? nx_prefs_get(k) : NULL;
  float r = v ? strtof(v, NULL) : def_val;
  if (g_pp_log < 30 && k[0] && !pp_key_sensitive(k)) {
    g_pp_log++;
    LOGI("prefs", "GetFloat('%s', def=%.3f, hit=%d) -> %.3f", k, (double)def_val, v != NULL, (double)r);
  }
  return r;
}

static float hk_pp_GetFloat_1(void *key_str) {
  return hk_pp_GetFloat_2(key_str, 0.0f);
}

static uint8_t hk_pp_TrySetString(void *key_str, void *val_str) {
  char k[256], v[1024];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  il2cpp_str_to_utf8(val_str, v, sizeof(v));
  if (!k[0]) return 0;
  nx_prefs_set('S', k, v);
  if (g_pp_log < 30) {
    g_pp_log++;
    LOGI("prefs", "SetString('%s', %s, len=%zu)", k, pp_key_sensitive(k) ? "<redacted>" : v, strlen(v));
  }
  return 1;
}

static void hk_pp_SetString(void *key_str, void *val_str) {
  (void)hk_pp_TrySetString(key_str, val_str);
}

static void *hk_pp_GetString_2(void *key_str, void *def_str) {
  char k[256];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  const char *v = k[0] ? nx_prefs_get(k) : NULL;
  if (g_pp_log < 30 && k[0]) {
    g_pp_log++;
    LOGI("prefs", "GetString('%s', hit=%d)", k, v != NULL);
  }
  if (v) return g_il2cpp.string_new ? g_il2cpp.string_new(v) : NULL;
  if (def_str) return def_str;
  return g_il2cpp.string_new ? g_il2cpp.string_new("") : NULL;
}

static void *hk_pp_GetString_1(void *key_str) {
  return hk_pp_GetString_2(key_str, NULL);
}

static uint8_t hk_pp_HasKey(void *key_str) {
  char k[256];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  return (k[0] && nx_prefs_get(k) != NULL) ? 1 : 0;
}

static void hk_pp_DeleteKey(void *key_str) {
  char k[256];
  il2cpp_str_to_utf8(key_str, k, sizeof(k));
  if (k[0]) {
    nx_prefs_del(k);
  }
}

static void hk_pp_Save(void) {
  nx_prefs_flush();
}

/* ---- Offline Backend & Patcher shims ---- */
static void *hk_empty_str(void) {
  return g_il2cpp.string_new ? g_il2cpp.string_new("") : NULL;
}
static void *hk_local_server_url(void) {
  return g_il2cpp.string_new ? g_il2cpp.string_new("http://127.0.0.1:5080") : NULL;
}

static uintptr_t resolve_method_ptr(void *img, const char *ns, const char *cls,
                                      const char *method, int args_count);

/* ---- Offline CashShop (Kỳ Trân Các) & PrivilegeWindow (Phúc Lợi / Cửu Long Thiên Hạ) ---- */
typedef void   *(*fn_go_get_comp_type)(void *go, void *type_obj, void *mi);
typedef void    (*fn_pi_init)(void *pi, void *mi);
typedef void   *(*fn_pi_get_bag)(void *pi, void *mi);
typedef void   *(*fn_pi_get_purse)(void *pi, void *mi);
typedef void    (*fn_pi_pickup_gold)(void *pi, int64_t gold, void *mi);
typedef void    (*fn_wallet_add)(void *wallet, int64_t amount, void *mi);
typedef int32_t (*fn_inv_free_cells)(void *bag, void *mi);
typedef void    (*fn_inv_add_5)(void *bag, void *cat, int32_t id, int32_t qty,
                                int32_t rec, int32_t optKind, void *mi);
typedef void   *(*fn_cs_contents)(int32_t pid, void *mi);
typedef void    (*fn_cs_set_kimlong)(int64_t val, void *mi);
typedef void    (*fn_msg_str)(void *s, void *mi);
typedef uint8_t (*fn_u8_0)(void *mi);
typedef int64_t (*fn_i64_0)(void *mi);
typedef int32_t (*fn_i32_0)(void *mi);
typedef void    (*fn_aius_set)(int32_t item, int64_t expire_unix, void *mi);
typedef void    (*fn_priv_refresh)(void *mi);
typedef void   *(*fn_priv_json_parse)(void *json_str, void *mi);
typedef void   *(*fn_priv_from_server)(void *parsed_obj, void *mi);
typedef uint8_t (*fn_dict_i32_tryget)(void *dict, int32_t key, void **out_val, void *mi);

static fn_go_get_comp_type g_fn_go_get_comp = NULL;
static fn_pi_init          g_fn_pi_init     = NULL;
static fn_pi_get_bag       g_fn_pi_get_bag  = NULL;
static fn_pi_get_purse     g_fn_pi_get_purse = NULL;
static fn_pi_pickup_gold   g_fn_pi_pickup_gold = NULL;
static fn_wallet_add       g_fn_wallet_add  = NULL;
static fn_inv_free_cells   g_fn_inv_free    = NULL;
static fn_inv_add_5        g_fn_inv_add5    = NULL;
static fn_u8_0             g_fn_profile_female = NULL;
static void               *g_pi_type_obj    = NULL;

static fn_cs_contents      g_fn_cs_contents    = NULL;
static fn_cs_set_kimlong   g_fn_cs_set_kimlong = NULL;
static fn_msg_str          g_fn_cs_msg         = NULL;
static fn_v_0              g_fn_cs_refresh     = NULL;

static fn_i64_0            g_fn_aius_now      = NULL;
static fn_i32_0            g_fn_aius_sec_left = NULL;
static fn_aius_set         g_fn_aius_set      = NULL;

static fn_msg_str          g_fn_priv_msg         = NULL;
static fn_u8_0             g_fn_priv_is_open     = NULL;
static fn_v_0              g_fn_priv_load        = NULL;
static fn_v_0              g_fn_priv_build       = NULL;
static fn_v_0              g_fn_priv_demo        = NULL;
static fn_v_0              g_fn_priv_close       = NULL;
static fn_priv_json_parse  g_fn_priv_json_parse  = NULL;
static fn_priv_from_server g_fn_priv_from_server = NULL;

static struct {
  int      loaded;
  int      bp_paid;
  int32_t  bp_level;
  int32_t  bp_points;
  uint64_t bp_free_mask;
  uint64_t bp_paid_mask;
  uint64_t bp_task_mask;
  int      ft_paid;
  uint32_t ft_claimed_mask;
  int      cl_today_claimed;
  int32_t  cl_login_days;
  int32_t  cl_last_day;
  uint32_t cl_ms_mask;
} g_priv_state;

static size_t obj_field_off(void *obj, const char *name) {
  if (!obj || !name || !g_il2cpp.object_get_class ||
      !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_get_offset)
    return 0;
  void *cls = g_il2cpp.object_get_class(obj);
  void *fld = cls ? g_il2cpp.class_get_field_from_name(cls, name) : NULL;
  if (!fld) return 0;
  size_t off = g_il2cpp.field_get_offset(fld);
  return (off >= 16 && off < 2048) ? off : 0;
}

static void obj_set_u8(void *obj, const char *name, uint8_t val) {
  size_t off = obj_field_off(obj, name);
  if (off) *(uint8_t *)((uint8_t *)obj + off) = val;
}

static int32_t obj_get_i32(void *obj, const char *name, int32_t def_val) {
  size_t off = obj_field_off(obj, name);
  return off ? *(const int32_t *)((const uint8_t *)obj + off) : def_val;
}

static void obj_set_i32(void *obj, const char *name, int32_t val) {
  size_t off = obj_field_off(obj, name);
  if (off) *(int32_t *)((uint8_t *)obj + off) = val;
}

static void *obj_get_ptr(void *obj, const char *name) {
  size_t off = obj_field_off(obj, name);
  return off ? *(void *const *)((const uint8_t *)obj + off) : NULL;
}

static int64_t obj_get_i64(void *obj, const char *name, int64_t def_val) {
  size_t off = obj_field_off(obj, name);
  return off ? *(const int64_t *)((const uint8_t *)obj + off) : def_val;
}

static void *dict_i32_try_get(void *dict, int32_t key) {
  if (!dict || !g_il2cpp.object_get_class || !g_il2cpp.class_get_method_from_name)
    return NULL;
  void *cls = g_il2cpp.object_get_class(dict);
  void *mi = cls ? g_il2cpp.class_get_method_from_name(cls, "TryGetValue", 2) : NULL;
  if (!mi) return NULL;
  uintptr_t fn_ptr = *(uintptr_t *)mi;
  if (!fn_ptr || !g_il2cpp_base || !g_il2cpp_size ||
      fn_ptr < g_il2cpp_base || fn_ptr + 16 > g_il2cpp_base + g_il2cpp_size)
    return NULL;
  void *val = NULL;
  uint8_t ok = ((fn_dict_i32_tryget)fn_ptr)(dict, key, &val, mi);
  return ok ? val : NULL;
}

static int nd_is_player_female(void) {
  return (g_fn_profile_female && g_fn_profile_female(NULL) != 0) ? 1 : 0;
}

static int get_static_raw(void *img, const char *ns, const char *cls_name, const char *fld_name, void *out) {
  if (!img || !out || !g_il2cpp.class_from_name || !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_static_get_value)
    return 0;
  void *cls = g_il2cpp.class_from_name(img, ns, cls_name);
  if (!cls) return 0;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(cls);
  void *fld = g_il2cpp.class_get_field_from_name(cls, fld_name);
  if (!fld) return 0;
  g_il2cpp.field_static_get_value(fld, out);
  return 1;
}

static void *nd_get_local_player_items(void) {
  if (!g_fn_go_find_tag || !g_fn_go_get_comp || !g_pi_type_obj ||
      !g_fn_pi_init || !g_il2cpp.string_new)
    return NULL;
  void *player_go = g_fn_go_find_tag(g_il2cpp.string_new("Player"), NULL);
  if (!player_go) return NULL;
  void *pi = g_fn_go_get_comp(player_go, g_pi_type_obj, NULL);
  if (!pi) return NULL;
  g_fn_pi_init(pi, NULL);
  return pi;
}

static void *nd_get_local_player_bag(void) {
  if (!g_fn_pi_get_bag) return NULL;
  void *pi = nd_get_local_player_items();
  return pi ? g_fn_pi_get_bag(pi, NULL) : NULL;
}

static int nd_grant_gold_now(int64_t gold) {
  if (gold <= 0) return 1;
  void *pi = nd_get_local_player_items();
  if (!pi) return 0;
  if (g_fn_pi_pickup_gold) {
    g_fn_pi_pickup_gold(pi, gold, NULL);
    return 1;
  }
  if (g_fn_pi_get_purse && g_fn_wallet_add) {
    void *w = g_fn_pi_get_purse(pi, NULL);
    if (w) {
      g_fn_wallet_add(w, gold, NULL);
      return 1;
    }
  }
  return 0;
}

static int nd_grant_item_now(const char *cat, int32_t id, int32_t qty, int32_t rec) {
  if (!cat || !cat[0] || id <= 0) return 0;
  if (qty <= 0) qty = 1;
  void *bag = nd_get_local_player_bag();
  if (!bag || !g_fn_inv_free || !g_fn_inv_add5 || !g_il2cpp.string_new) return 0;
  if (g_fn_inv_free(bag, NULL) < 1) return -1;
  g_fn_inv_add5(bag, g_il2cpp.string_new(cat), id, qty, rec, 0, NULL);
  return 1;
}

static void nd_priv_resolve_reward(void *rw, int is_female, void **out_cat_str, int32_t *out_id,
                                   int32_t *out_qty, int64_t *out_gold) {
  *out_cat_str = NULL;
  *out_id = 0;
  *out_qty = 1;
  *out_gold = 0;
  if (!rw) return;

  *out_gold = obj_get_i64(rw, "gold", 0);
  int32_t qty = obj_get_i32(rw, "qty", 1);
  if (qty <= 0) qty = 1;
  *out_qty = qty;

  void *cat_obj = obj_get_ptr(rw, "cat");
  int32_t id = obj_get_i32(rw, "id", 0);
  if (is_female) {
    void *catF_obj = obj_get_ptr(rw, "catF");
    int32_t idF = obj_get_i32(rw, "idF", 0);
    char catF_buf[32] = "";
    il2cpp_str_to_utf8(catF_obj, catF_buf, sizeof(catF_buf));
    if (catF_buf[0] && idF > 0) {
      cat_obj = catF_obj;
      id = idF;
    }
  }
  char cat_buf[32] = "";
  il2cpp_str_to_utf8(cat_obj, cat_buf, sizeof(cat_buf));
  if (cat_buf[0] && id > 0) {
    *out_cat_str = cat_obj;
    *out_id = id;
  }
}

static int nd_count_priv_reward_items(void *reward_list, int is_female) {
  if (!reward_list) return 0;
  void *items = *(void *const *)((const uint8_t *)reward_list + 16);
  int32_t size = *(const int32_t *)((const uint8_t *)reward_list + 24);
  if (!items || size <= 0) return 0;
  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)items + 24);
  int32_t n = ((uintptr_t)size <= arr_len) ? size : (int32_t)arr_len;
  int cnt = 0;
  for (int32_t i = 0; i < n; i++) {
    void *rw = *(void *const *)((const uint8_t *)items + 32 + (size_t)i * 8);
    void *cat_obj = NULL;
    int32_t id = 0, qty = 1;
    int64_t gold = 0;
    nd_priv_resolve_reward(rw, is_female, &cat_obj, &id, &qty, &gold);
    if (cat_obj && id > 0) cnt++;
  }
  return cnt;
}

/* Returns 1 on success, 0 if player bag/items not ready, -1 if bag full. */
static int nd_grant_priv_reward_list(void *reward_list, int is_female) {
  if (!reward_list) return 0;
  void *items = *(void *const *)((const uint8_t *)reward_list + 16);
  int32_t size = *(const int32_t *)((const uint8_t *)reward_list + 24);
  if (!items || size <= 0) return 1;
  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)items + 24);
  int32_t n = ((uintptr_t)size <= arr_len) ? size : (int32_t)arr_len;

  int need = nd_count_priv_reward_items(reward_list, is_female);
  void *bag = NULL;
  if (need > 0) {
    bag = nd_get_local_player_bag();
    if (!bag || !g_fn_inv_free || !g_fn_inv_add5) return 0;
    if (g_fn_inv_free(bag, NULL) < need) return -1;
  }

  for (int32_t i = 0; i < n; i++) {
    void *rw = *(void *const *)((const uint8_t *)items + 32 + (size_t)i * 8);
    void *cat_obj = NULL;
    int32_t id = 0, qty = 1;
    int64_t gold = 0;
    nd_priv_resolve_reward(rw, is_female, &cat_obj, &id, &qty, &gold);
    if (gold > 0) nd_grant_gold_now(gold);
    if (cat_obj && id > 0 && bag) {
      g_fn_inv_add5(bag, cat_obj, id, qty, 0, 0, NULL);
    }
  }
  return 1;
}

static int set_static_raw(void *img, const char *ns, const char *cls_name, const char *fld_name, void *val_ptr) {
  if (!img || !val_ptr || !g_il2cpp.class_from_name || !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_static_set_value)
    return 0;
  void *cls = g_il2cpp.class_from_name(img, ns, cls_name);
  if (!cls) return 0;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(cls);
  void *fld = g_il2cpp.class_get_field_from_name(cls, fld_name);
  if (!fld) return 0;
  g_il2cpp.field_static_set_value(fld, val_ptr);
  return 1;
}

/* Reference-type static fields: il2cpp_field_static_set_value stores obj_ptr directly (deref=0). */
static int set_static_obj(void *img, const char *ns, const char *cls_name, const char *fld_name, void *obj_ptr) {
  if (!img || !g_il2cpp.class_from_name || !g_il2cpp.class_get_field_from_name || !g_il2cpp.field_static_set_value)
    return 0;
  void *cls = g_il2cpp.class_from_name(img, ns, cls_name);
  if (!cls) return 0;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(cls);
  void *fld = g_il2cpp.class_get_field_from_name(cls, fld_name);
  if (!fld) return 0;
  g_il2cpp.field_static_set_value(fld, obj_ptr);
  return 1;
}

static uint64_t json_get_u64_field(const char *buf, const char *key, uint64_t def_val) {
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\":", key);
  const char *p = strstr(buf, pat);
  if (!p) return def_val;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t') p++;
  return (uint64_t)strtoull(p, NULL, 10);
}

static void priv_state_load_once(void) {
  if (g_priv_state.loaded) return;
  g_priv_state.loaded = 1;
  g_priv_state.bp_level = 1;

  char path[320];
  snprintf(path, sizeof(path), "%s/saves/privilege.json", cp_game_root());
  FILE *f = fopen(path, "rb");
  if (!f) return;
  char buf[1024];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = '\0';

  if (strstr(buf, "\"bp_paid\":1") || strstr(buf, "\"bp_paid\":true")) g_priv_state.bp_paid = 1;
  if (strstr(buf, "\"ft_paid\":1") || strstr(buf, "\"ft_paid\":true")) g_priv_state.ft_paid = 1;
  if (strstr(buf, "\"cl_today_claimed\":1") || strstr(buf, "\"cl_today_claimed\":true")) g_priv_state.cl_today_claimed = 1;

  int32_t lv = (int32_t)json_get_u64_field(buf, "bp_level", 1);
  if (lv >= 1 && lv <= 40) g_priv_state.bp_level = lv;
  g_priv_state.bp_points = (int32_t)json_get_u64_field(buf, "bp_points", 0);
  g_priv_state.bp_free_mask = json_get_u64_field(buf, "bp_free_mask", 0);
  g_priv_state.bp_paid_mask = json_get_u64_field(buf, "bp_paid_mask", 0);
  g_priv_state.bp_task_mask = json_get_u64_field(buf, "bp_task_mask", 0);
  g_priv_state.ft_claimed_mask = (uint32_t)json_get_u64_field(buf, "ft_claimed_mask", 0);
  g_priv_state.cl_login_days = (int32_t)json_get_u64_field(buf, "cl_login_days", 0);
  g_priv_state.cl_last_day = (int32_t)json_get_u64_field(buf, "cl_last_day", 0);
  g_priv_state.cl_ms_mask = (uint32_t)json_get_u64_field(buf, "cl_ms_mask", 0);
}

static void priv_state_save(void) {
  char sdir[320], path[320], tmp[336], buf[768];
  snprintf(sdir, sizeof(sdir), "%s/saves", cp_game_root());
  mkdir(sdir, 0777);
  snprintf(path, sizeof(path), "%s/privilege.json", sdir);
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  int n = snprintf(
      buf, sizeof(buf),
      "{\"bp_paid\":%d,\"bp_level\":%d,\"bp_points\":%d,"
      "\"bp_free_mask\":%llu,\"bp_paid_mask\":%llu,\"bp_task_mask\":%llu,"
      "\"ft_paid\":%d,\"ft_claimed_mask\":%u,"
      "\"cl_today_claimed\":%d,\"cl_login_days\":%d,\"cl_last_day\":%d,\"cl_ms_mask\":%u}\n",
      g_priv_state.bp_paid ? 1 : 0,
      (int)g_priv_state.bp_level,
      (int)g_priv_state.bp_points,
      (unsigned long long)g_priv_state.bp_free_mask,
      (unsigned long long)g_priv_state.bp_paid_mask,
      (unsigned long long)g_priv_state.bp_task_mask,
      g_priv_state.ft_paid ? 1 : 0,
      (unsigned)g_priv_state.ft_claimed_mask,
      g_priv_state.cl_today_claimed ? 1 : 0,
      (int)g_priv_state.cl_login_days,
      (int)g_priv_state.cl_last_day,
      (unsigned)g_priv_state.cl_ms_mask);
  if (n <= 0 || n >= (int)sizeof(buf)) return;
  FILE *f = fopen(tmp, "wb");
  if (f) {
    size_t wr = fwrite(buf, 1, (size_t)n, f);
    fclose(f);
    if (wr == (size_t)n) {
      remove(path);
      if (rename(tmp, path) != 0) {
        remove(tmp);
        f = fopen(path, "wb");
        if (f) { fwrite(buf, 1, (size_t)n, f); fclose(f); }
      }
      fsdevCommitDevice("sdmc");
    } else {
      remove(tmp);
    }
  }
}

typedef struct {
  char  *buf;
  size_t pos;
  size_t cap;
} NdJBuf;

static void jbuf_app(NdJBuf *j, const char *s) {
  if (!j || !j->buf || !s) return;
  size_t len = strlen(s);
  if (j->pos + len >= j->cap) return;
  memcpy(j->buf + j->pos, s, len);
  j->pos += len;
  j->buf[j->pos] = '\0';
}

static void jbuf_fmt(NdJBuf *j, const char *fmt, ...) {
  if (!j || !j->buf || j->pos >= j->cap) return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(j->buf + j->pos, j->cap - j->pos, fmt, ap);
  va_end(ap);
  if (n > 0) {
    size_t add = (size_t)n;
    if (j->pos + add >= j->cap) add = j->cap - j->pos - 1;
    j->pos += add;
  }
}

static void jbuf_esc_str(NdJBuf *j, const char *s) {
  jbuf_app(j, "\"");
  for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
    if (*p == '\"') jbuf_app(j, "\\\"");
    else if (*p == '\\') jbuf_app(j, "\\\\");
    else if (*p == '\n') jbuf_app(j, "\\n");
    else if (*p == '\r') jbuf_app(j, "\\r");
    else if (*p == '\t') jbuf_app(j, "\\t");
    else if (*p >= 0x20) jbuf_fmt(j, "%c", *p);
  }
  jbuf_app(j, "\"");
}

static void jbuf_mask_arr_1based(NdJBuf *j, uint64_t mask, int max_bits) {
  jbuf_app(j, "[");
  int first = 1;
  for (int i = 0; i < max_bits && i < 64; i++) {
    if (mask & (1ULL << i)) {
      jbuf_fmt(j, "%s%d", first ? "" : ",", i + 1);
      first = 0;
    }
  }
  jbuf_app(j, "]");
}

static void nd_priv_ensure_ready(void) {
  if (!g_acs_img_cached) return;
  if (g_fn_priv_load) g_fn_priv_load(NULL);
  priv_state_load_once();
  if (g_priv_state.bp_level < 1) g_priv_state.bp_level = 1;
  if (g_priv_state.bp_level > 40) g_priv_state.bp_level = 40;

  int64_t now = g_fn_aius_now ? g_fn_aius_now(NULL) : (int64_t)time(NULL);
  if (now <= 0) now = (int64_t)time(NULL);
  int32_t sec = g_fn_aius_sec_left ? g_fn_aius_sec_left(NULL) : 0;
  int32_t cl_active = (sec > 0 || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;
  int32_t cl_days = (sec > 0) ? ((sec + 86399) / 86400) : (g_nd_mod_rates.unlock_all_privilege ? 30 : 0);
  if (cl_days > 180) cl_days = 180;

  if (cl_active) {
    int32_t today = (int32_t)(now / 86400LL);
    if (g_priv_state.cl_login_days < 1) {
      g_priv_state.cl_login_days = 1;
      g_priv_state.cl_last_day = today;
      priv_state_save();
    } else if (g_priv_state.cl_last_day > 0 && today > g_priv_state.cl_last_day) {
      g_priv_state.cl_today_claimed = 0;
      if (g_priv_state.cl_login_days < 30) g_priv_state.cl_login_days++;
      g_priv_state.cl_last_day = today;
      priv_state_save();
    }
  }

  int64_t kimlong = 0;
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "CashShopWindow", "KimLong", &kimlong);

  void *pass_obj = NULL;
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_pass", &pass_obj);
  int32_t max_lv = pass_obj ? obj_get_i32(pass_obj, "levels", 40) : 40;
  if (max_lv <= 0 || max_lv > 63) max_lv = 40;
  int32_t per_lv = pass_obj ? obj_get_i32(pass_obj, "perLevel", 100) : 100;
  if (per_lv <= 0) per_lv = 100;
  int32_t week_cap = pass_obj ? obj_get_i32(pass_obj, "weekCap", 700) : 700;
  if (week_cap <= 0) week_cap = 700;

  int bp_paid = (g_priv_state.bp_paid || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;
  int ft_paid = (g_priv_state.ft_paid || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;
  int32_t cl_login = cl_active ? (g_priv_state.cl_login_days > 0 ? g_priv_state.cl_login_days : 1) : 0;
  int32_t cl_cycle = cl_active ? (((cl_login - 1) % 30) + 1) : 0;

  static const int32_t ms_days[4] = { 7, 14, 21, 28 };
  int any_red = 0;
  if (ft_paid && (g_priv_state.ft_claimed_mask & 0x7u) != 0x7u) any_red = 1;
  if (cl_active && !g_priv_state.cl_today_claimed) any_red = 1;
  for (int i = 0; i < 4; i++) {
    if (cl_active && (cl_login >= ms_days[i] || g_nd_mod_rates.unlock_all_privilege) &&
        !(g_priv_state.cl_ms_mask & (1u << i)))
      any_red = 1;
  }
  for (int lv = 1; lv <= g_priv_state.bp_level && lv <= max_lv; lv++) {
    uint64_t b = 1ULL << (lv - 1);
    if (!(g_priv_state.bp_free_mask & b) || (bp_paid && !(g_priv_state.bp_paid_mask & b))) {
      any_red = 1;
      break;
    }
  }

  char *buf = (char *)calloc(1, 16384);
  if (buf && g_fn_priv_json_parse && g_fn_priv_from_server && g_il2cpp.string_new) {
    NdJBuf jb = { buf, 0, 16384 };
    jbuf_fmt(&jb, "{\"red\":%s,\"kimLong\":%lld,\"pass\":{",
             any_red ? "true" : "false", (long long)kimlong);
    jbuf_fmt(&jb,
             "\"active\":true,\"unlocked\":true,\"unlockLevel\":1,\"paid\":%s,"
             "\"level\":%d,\"maxLevel\":%d,\"pointsPerLevel\":%d,"
             "\"pointsInLevel\":%d,\"weekPoints\":%d,\"weekCap\":%d,"
             "\"endsAt\":4102444800,\"freeClaimed\":",
             bp_paid ? "true" : "false",
             (int)g_priv_state.bp_level, (int)max_lv, (int)per_lv,
             (int)g_priv_state.bp_points, (int)g_priv_state.bp_points, (int)week_cap);
    jbuf_mask_arr_1based(&jb, g_priv_state.bp_free_mask, max_lv);
    jbuf_app(&jb, ",\"paidClaimed\":");
    jbuf_mask_arr_1based(&jb, g_priv_state.bp_paid_mask, max_lv);
    jbuf_app(&jb, ",\"tasks\":[");

    void *tlist = pass_obj ? obj_get_ptr(pass_obj, "tasks") : NULL;
    void *titems = tlist ? *(void *const *)((const uint8_t *)tlist + 16) : NULL;
    int32_t tsize = tlist ? *(const int32_t *)((const uint8_t *)tlist + 24) : 0;
    if (titems && tsize > 0) {
      uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)titems + 24);
      int32_t tn = ((uintptr_t)tsize <= arr_len) ? tsize : (int32_t)arr_len;
      if (tn > 64) tn = 64;
      int first_t = 1;
      for (int32_t i = 0; i < tn; i++) {
        void *t = *(void *const *)((const uint8_t *)titems + 32 + (size_t)i * 8);
        if (!t) continue;
        char tid[64] = "", tkind[32] = "", tname[160] = "";
        il2cpp_str_to_utf8(obj_get_ptr(t, "id"), tid, sizeof(tid));
        il2cpp_str_to_utf8(obj_get_ptr(t, "kind"), tkind, sizeof(tkind));
        il2cpp_str_to_utf8(obj_get_ptr(t, "name"), tname, sizeof(tname));
        int32_t pts = obj_get_i32(t, "points", 30);
        int32_t tgt = obj_get_i32(t, "target", 1);
        int32_t unl = obj_get_i32(t, "unlock", 0);
        if (tgt <= 0) tgt = 1;
        int tclaimed = (g_priv_state.bp_task_mask & (1ULL << i)) ? 1 : 0;
        jbuf_app(&jb, first_t ? "{" : ",{");
        first_t = 0;
        jbuf_app(&jb, "\"id\":");   jbuf_esc_str(&jb, tid);
        jbuf_app(&jb, ",\"kind\":"); jbuf_esc_str(&jb, tkind[0] ? tkind : "daily");
        jbuf_app(&jb, ",\"name\":"); jbuf_esc_str(&jb, tname);
        jbuf_fmt(&jb, ",\"points\":%d,\"target\":%d,\"progress\":%d,\"unlock\":%d,"
                      "\"done\":true,\"claimed\":%s,\"locked\":false,\"alt\":false}",
                 (int)pts, (int)tgt, (int)tgt, (int)unl,
                 tclaimed ? "true" : "false");
      }
    }

    jbuf_fmt(&jb,
             "]},\"cuulong\":{\"active\":%s,\"canBuy\":%s,\"daysLeft\":%d,"
             "\"cycleDay\":%d,\"loginDays\":%d,\"dailyClaimed\":%s,\"milestonesClaimed\":[",
             cl_active ? "true" : "false",
             (cl_days < 180) ? "true" : "false",
             (int)cl_days, (int)cl_cycle, (int)cl_login,
             g_priv_state.cl_today_claimed ? "true" : "false");
    int first_mc = 1;
    for (int i = 0; i < 4; i++) {
      if (g_priv_state.cl_ms_mask & (1u << i)) {
        jbuf_fmt(&jb, "%s%d", first_mc ? "" : ",", (int)ms_days[i]);
        first_mc = 0;
      }
    }
    jbuf_app(&jb, "],\"milestonesReady\":[");
    int first_mr = 1;
    for (int i = 0; i < 4; i++) {
      if (cl_active && (cl_login >= ms_days[i] || g_nd_mod_rates.unlock_all_privilege) &&
          !(g_priv_state.cl_ms_mask & (1u << i))) {
        jbuf_fmt(&jb, "%s%d", first_mr ? "" : ",", (int)ms_days[i]);
        first_mr = 0;
      }
    }
    jbuf_fmt(&jb,
             "]},\"firstTopup\":{\"paid\":%s,\"otherCharacter\":false,\"ready\":[",
             ft_paid ? "true" : "false");
    int first_fr = 1;
    for (int d = 1; d <= 3; d++) {
      if (ft_paid && !(g_priv_state.ft_claimed_mask & (1u << (d - 1)))) {
        jbuf_fmt(&jb, "%s%d", first_fr ? "" : ",", d);
        first_fr = 0;
      }
    }
    jbuf_app(&jb, "],\"claimed\":[");
    int first_fc = 1;
    for (int d = 1; d <= 3; d++) {
      if (g_priv_state.ft_claimed_mask & (1u << (d - 1))) {
        jbuf_fmt(&jb, "%s%d", first_fc ? "" : ",", d);
        first_fc = 0;
      }
    }
    jbuf_app(&jb, "]}}");

    void *parsed = g_fn_priv_json_parse(g_il2cpp.string_new(buf), NULL);
    void *new_st = parsed ? g_fn_priv_from_server(parsed, NULL) : NULL;
    if (new_st) {
      set_static_obj(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "St", new_st);
      void *chk_st = NULL;
      get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "St", &chk_st);
      if (chk_st != new_st) {
        LOGW("shop", "PrivilegeWindow.St verify mismatch: wrote=%p read=%p", new_st, chk_st);
      }
    } else {
      LOGW("shop", "PrivilegeWindow.FromServer returned NULL (parsed=%p)", parsed);
    }
  }
  free(buf);

  /* Fallback only if St is still NULL: populate via Demo() without corrupting HashSet pointers! */
  void *st = NULL;
  if (get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "St", &st) && !st && g_fn_priv_demo) {
    g_fn_priv_demo(NULL);
    get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "St", &st);
    if (st) {
      obj_set_u8(st, "fromServer", 1);
      obj_set_u8(st, "clCanBuy", 1);
      obj_set_u8(st, "clActive", (uint8_t)cl_active);
      obj_set_i32(st, "clDaysLeft", cl_days);
      obj_set_i32(st, "clLoginDays", cl_login);
      obj_set_i32(st, "clCycleDay", cl_cycle);
      obj_set_u8(st, "clTodayClaimed", (uint8_t)(g_priv_state.cl_today_claimed ? 1 : 0));
      obj_set_u8(st, "passActive", 1);
      obj_set_u8(st, "unlocked", 1);
      obj_set_u8(st, "paid", (uint8_t)bp_paid);
      obj_set_i32(st, "level", g_priv_state.bp_level);
      obj_set_u8(st, "ftPaid", (uint8_t)ft_paid);
    }
  }
}

static void nd_sync_privilege_cuulong(int32_t active, int32_t days_left) {
  (void)days_left;
  priv_state_load_once();
  if (active && g_priv_state.cl_login_days < 1) {
    int64_t now = g_fn_aius_now ? g_fn_aius_now(NULL) : (int64_t)time(NULL);
    if (now <= 0) now = (int64_t)time(NULL);
    g_priv_state.cl_login_days = 1;
    g_priv_state.cl_last_day = (int32_t)(now / 86400LL);
    priv_state_save();
  }
  nd_priv_ensure_ready();
}

static void nd_activate_cuulong_offline(int32_t item_id, int32_t add_days) {
  if (!g_acs_img_cached || !g_fn_aius_set) return;
  int64_t now = g_fn_aius_now ? g_fn_aius_now(NULL) : (int64_t)time(NULL);
  if (now <= 0) now = (int64_t)time(NULL);
  int64_t cur_exp = 0;
  get_static_raw(g_acs_img_cached, "NineD.GameCore", "Aius", "ExpireUnix", &cur_exp);
  if (add_days <= 0) add_days = 30;
  int64_t base = (cur_exp > now) ? cur_exp : now;
  int64_t new_exp = base + (int64_t)add_days * 86400LL;
  int64_t max_exp = now + 180LL * 86400LL;
  if (new_exp > max_exp) new_exp = max_exp;
  int32_t iid = (item_id > 0) ? item_id : 126;
  g_fn_aius_set(iid, new_exp, NULL);
  int32_t days_left = (int32_t)((new_exp - now + 86399LL) / 86400LL);
  nd_sync_privilege_cuulong(1, days_left);
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  LOGI("shop", "Offline CuuLong activated: item=%d +%ddays (daysLeft=%d)", iid, add_days, days_left);
}

static int ci_contains(const char *hay, const char *needle) {
  if (!hay || !needle || !needle[0]) return 0;
  size_t nl = strlen(needle);
  for (const char *p = hay; *p; p++) {
    size_t i = 0;
    while (i < nl && p[i]) {
      char a = p[i], b = needle[i];
      if (a >= 'A' && a <= 'Z') a += 32;
      if (b >= 'A' && b <= 'Z') b += 32;
      if (a != b) break;
      i++;
    }
    if (i == nl) return 1;
  }
  return 0;
}

static void hk_cashshop_buy(void *entry, void *mi) {
  (void)mi;
  if (!entry || !g_acs_img_cached || !g_fn_cs_contents || !g_il2cpp.string_new) return;

  int32_t pid = obj_get_i32(entry, "id", 0);
  int32_t price = obj_get_i32(entry, "price", 0);
  size_t off_name = obj_field_off(entry, "name");
  void *name_obj = off_name ? *(void **)((const uint8_t *)entry + off_name) : NULL;
  char ename[128] = "";
  il2cpp_str_to_utf8(name_obj, ename, sizeof(ename));
  if (!ename[0]) snprintf(ename, sizeof(ename), "Gói #%d", pid);

  void *list = g_fn_cs_contents(pid, NULL);
  void *items = list ? *(void **)((const uint8_t *)list + 16) : NULL;
  int32_t size = list ? *(const int32_t *)((const uint8_t *)list + 24) : 0;
  if (!items || size <= 0) {
    if (g_fn_cs_msg) g_fn_cs_msg(g_il2cpp.string_new("Gói này chưa có vật phẩm."), NULL);
    return;
  }

  int64_t kimlong = 0;
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "CashShopWindow", "KimLong", &kimlong);
  if (kimlong < (int64_t)price) {
    if (g_fn_cs_msg) g_fn_cs_msg(g_il2cpp.string_new("Không đủ Kim Long!"), NULL);
    return;
  }

  void *bag = nd_get_local_player_bag();
  if (!bag || !g_fn_inv_free || !g_fn_inv_add5) {
    if (g_fn_cs_msg) g_fn_cs_msg(g_il2cpp.string_new("Không tìm thấy hành trang nhân vật!"), NULL);
    return;
  }
  if (g_fn_inv_free(bag, NULL) < size) {
    if (g_fn_cs_msg) g_fn_cs_msg(g_il2cpp.string_new("Hành trang không đủ ô trống!"), NULL);
    return;
  }

  if (g_fn_cs_set_kimlong) g_fn_cs_set_kimlong(kimlong - (int64_t)price, NULL);

  int is_cuulong = (pid >= 2200001 && pid <= 2200005) ||
                   ci_contains(ename, "Cuu Long") || ci_contains(ename, "Cửu Long");
  int32_t cl_item_id = 0;

  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)items + 24);
  int32_t n = ((uintptr_t)size <= arr_len) ? size : (int32_t)arr_len;
  for (int32_t i = 0; i < n; i++) {
    const uint8_t *elem = (const uint8_t *)items + 32 + (size_t)i * 24;
    void *cat_str = *(void *const *)(elem + 0);
    int32_t iid   = *(const int32_t *)(elem + 8);
    int32_t qty   = *(const int32_t *)(elem + 12);
    int32_t rec   = *(const int32_t *)(elem + 16);
    if (qty <= 0) qty = 1;
    g_fn_inv_add5(bag, cat_str, iid, qty, rec, 0, NULL);

    char cat_buf[32] = "";
    il2cpp_str_to_utf8(cat_str, cat_buf, sizeof(cat_buf));
    if (strcmp(cat_buf, "Potion") == 0 &&
        (iid == 113 || iid == 114 || iid == 115 || iid == 126 ||
         iid == 134 || iid == 140 || iid == 145 || iid == 146 || iid == 147)) {
      is_cuulong = 1;
      cl_item_id = iid;
    }
  }

  if (is_cuulong) {
    int32_t days = 30;
    if (pid == 2200001) days = 15;
    else if (pid == 2200002) days = 30;
    else if (pid == 2200003) days = 60;
    else if (pid == 2200004) days = 90;
    else if (pid == 2200005) days = 7;
    nd_activate_cuulong_offline(cl_item_id > 0 ? cl_item_id : 126, days);
  } else if (g_fn_roster_save_soon) {
    g_fn_roster_save_soon(NULL);
  }

  char msg[224];
  snprintf(msg, sizeof(msg),
           is_cuulong ? "Đã mua & kích hoạt %s thành công!" : "Đã mua thành công: %s!",
           ename);
  if (g_fn_cs_msg) g_fn_cs_msg(g_il2cpp.string_new(msg), NULL);
  if (g_fn_cs_refresh) g_fn_cs_refresh(NULL);
  LOGI("shop", "Offline CashShop.Buy: id=%d name='%s' price=%d items=%d cuulong=%d",
       pid, ename, price, n, is_cuulong);
}

static int32_t json_frag_get_int(const char *fields, const char *key, int32_t def_val) {
  if (!fields || !key) return def_val;
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\":", key);
  const char *p = strstr(fields, pat);
  if (!p) return def_val;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t') p++;
  if (*p == '-' || (*p >= '0' && *p <= '9'))
    return (int32_t)strtol(p, NULL, 10);
  return def_val;
}

static void json_frag_get_str(const char *fields, const char *key, char *out, size_t out_cap) {
  if (!out || out_cap == 0) return;
  out[0] = '\0';
  if (!fields || !key) return;
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\":", key);
  const char *p = strstr(fields, pat);
  if (!p) return;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t') p++;
  if (*p != '\"') return;
  p++;
  size_t pos = 0;
  while (*p && *p != '\"' && pos + 1 < out_cap) {
    if (*p == '\\' && p[1]) p++;
    out[pos++] = *p++;
  }
  out[pos] = '\0';
}

static void hk_privilege_buy_vnd(void *sku_str, void *what_str, int32_t vnd, void *mi) {
  (void)vnd; (void)mi;
  if (!g_acs_img_cached || !g_il2cpp.string_new) return;
  char sku[128] = "", what[160] = "";
  il2cpp_str_to_utf8(sku_str, sku, sizeof(sku));
  il2cpp_str_to_utf8(what_str, what, sizeof(what));

  nd_priv_ensure_ready();
  int female = nd_is_player_female();

  const char *notice = "Đã kích hoạt gói Phúc Lợi thành công!";
  if (ci_contains(sku, "cuu_long") || ci_contains(sku, "cuulong") || ci_contains(what, "Cửu Long")) {
    void *cl_obj = NULL;
    get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_cl", &cl_obj);
    void *instant = cl_obj ? obj_get_ptr(cl_obj, "instant") : NULL;
    if (instant) {
      int gr = nd_grant_priv_reward_list(instant, female);
      if (gr == -1) {
        if (g_fn_priv_msg) g_fn_priv_msg(g_il2cpp.string_new("Hành trang không đủ ô trống!"), NULL);
        return;
      }
      if (gr == 0)
        LOGW("shop", "CuuLong instant rewards skipped (player bag not ready)");
    }
    int64_t now = g_fn_aius_now ? g_fn_aius_now(NULL) : (int64_t)time(NULL);
    if (now <= 0) now = (int64_t)time(NULL);
    if (g_priv_state.cl_login_days < 1) g_priv_state.cl_login_days = 1;
    g_priv_state.cl_last_day = (int32_t)(now / 86400LL);
    priv_state_save();
    nd_activate_cuulong_offline(126, 30);
    notice = "Đã mua & kích hoạt Cửu Long Thiên Hạ (+30 ngày)!";
  } else if (ci_contains(sku, "giang_ho") || ci_contains(sku, "bp_") ||
             ci_contains(sku, "pass") || ci_contains(what, "Giang Hồ")) {
    g_priv_state.bp_paid = 1;
    if (g_priv_state.bp_level < 1) g_priv_state.bp_level = 1;
    priv_state_save();
    nd_priv_ensure_ready();
    notice = "Đã mở khóa Giang Hồ Lệnh!";
  } else if (ci_contains(sku, "first") || ci_contains(sku, "topup") ||
             ci_contains(what, "Tân Thủ") || ci_contains(what, "Nạp Đầu")) {
    g_priv_state.ft_paid = 1;
    priv_state_save();
    nd_priv_ensure_ready();
    notice = "Đã mở khóa Quà Tân Thủ! Bạn có thể nhận quà cả 3 ngày.";
  } else {
    g_priv_state.bp_paid = 1;
    g_priv_state.ft_paid = 1;
    priv_state_save();
    nd_priv_ensure_ready();
  }

  if (g_fn_priv_msg) g_fn_priv_msg(g_il2cpp.string_new(notice), NULL);
  if (g_fn_priv_is_open && g_fn_priv_build && g_fn_priv_is_open(NULL))
    g_fn_priv_build(NULL);
  LOGI("shop", "Offline Privilege.BuyVnd: sku='%s' what='%s'", sku, what);
}

static void hk_privilege_post(void *path_str, void *fields_str, void *what_str, void *mi) {
  (void)mi;
  if (!g_acs_img_cached || !g_il2cpp.string_new) return;
  char path[160] = "", fields[256] = "", what[160] = "";
  il2cpp_str_to_utf8(path_str, path, sizeof(path));
  il2cpp_str_to_utf8(fields_str, fields, sizeof(fields));
  il2cpp_str_to_utf8(what_str, what, sizeof(what));

  nd_priv_ensure_ready();
  void *pass_obj = NULL, *cl_obj = NULL, *ft_obj = NULL;
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_pass", &pass_obj);
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_cl", &cl_obj);
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_ft", &ft_obj);

  int female = nd_is_player_female();
  const char *notice = "Đã nhận Phúc Lợi (Offline)!";

  if (ci_contains(path, "buy-level")) {
    int32_t count = json_frag_get_int(fields, "count", 1);
    int32_t price = json_frag_get_int(fields, "price", 9);
    if (count < 1) count = 1;
    int32_t max_lv = pass_obj ? obj_get_i32(pass_obj, "levels", 40) : 40;
    if (max_lv <= 0 || max_lv > 63) max_lv = 40;
    if (g_priv_state.bp_level >= max_lv) {
      notice = "Đã đạt cấp Giang Hồ Lệnh tối đa!";
    } else {
      int64_t kl = 0;
      get_static_raw(g_acs_img_cached, "NineD.UI9D", "CashShopWindow", "KimLong", &kl);
      if (price > 0 && kl < (int64_t)price) {
        notice = "Không đủ Kim Long!";
      } else {
        if (price > 0 && g_fn_cs_set_kimlong) g_fn_cs_set_kimlong(kl - (int64_t)price, NULL);
        g_priv_state.bp_level += count;
        if (g_priv_state.bp_level > max_lv) g_priv_state.bp_level = max_lv;
        priv_state_save();
        if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
        notice = "Đã tăng cấp Giang Hồ Lệnh!";
      }
    }
  } else if (ci_contains(path, "pass/claim")) {
    int32_t req_lv = json_frag_get_int(fields, "level", 0);
    char track[32] = "";
    json_frag_get_str(fields, "track", track, sizeof(track));
    int want_free = (!track[0] || strcmp(track, "free") == 0 || strcmp(track, "all") == 0);
    int want_paid = (strcmp(track, "paid") == 0 || strcmp(track, "all") == 0);
    int paid_ok = (g_priv_state.bp_paid || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;

    if (strcmp(track, "paid") == 0 && !paid_ok) {
      notice = "Cần mở khóa Giang Hồ Lệnh trước!";
    } else {
      void *rlist = pass_obj ? obj_get_ptr(pass_obj, "rewards") : NULL;
      void *ritems = rlist ? *(void *const *)((const uint8_t *)rlist + 16) : NULL;
      int32_t rsize = rlist ? *(const int32_t *)((const uint8_t *)rlist + 24) : 0;
      int claimed_cnt = 0, bag_full = 0, no_bag = 0;
      if (ritems && rsize > 0) {
        uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)ritems + 24);
        int32_t rn = ((uintptr_t)rsize <= arr_len) ? rsize : (int32_t)arr_len;
        for (int32_t i = 0; i < rn; i++) {
          void *pl = *(void *const *)((const uint8_t *)ritems + 32 + (size_t)i * 8);
          if (!pl) continue;
          int32_t lv = obj_get_i32(pl, "level", 0);
          if (lv < 1 || lv > 63 || lv > g_priv_state.bp_level) continue;
          if (req_lv > 0 && lv != req_lv) continue;
          uint64_t bit = 1ULL << (lv - 1);

          if (want_free && !(g_priv_state.bp_free_mask & bit)) {
            void *fl = obj_get_ptr(pl, "free");
            int gr = fl ? nd_grant_priv_reward_list(fl, female) : 1;
            if (gr == -1) { bag_full = 1; break; }
            if (gr == 0)  { no_bag = 1; break; }
            g_priv_state.bp_free_mask |= bit;
            claimed_cnt++;
          }
          if (want_paid && paid_ok && !(g_priv_state.bp_paid_mask & bit)) {
            void *pl_list = obj_get_ptr(pl, "paid");
            int gr = pl_list ? nd_grant_priv_reward_list(pl_list, female) : 1;
            if (gr == -1) { bag_full = 1; break; }
            if (gr == 0)  { no_bag = 1; break; }
            g_priv_state.bp_paid_mask |= bit;
            claimed_cnt++;
          }
        }
      }
      if (claimed_cnt > 0) {
        priv_state_save();
        if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
        notice = bag_full ? "Đã nhận một phần (hành trang đã đầy)!"
                          : "Đã nhận thưởng Giang Hồ Lệnh!";
      } else if (bag_full) {
        notice = "Hành trang không đủ ô trống!";
      } else if (no_bag) {
        notice = "Không tìm thấy hành trang nhân vật!";
      } else {
        notice = "Chưa có phần thưởng có thể nhận.";
      }
    }
  } else if (ci_contains(path, "pass/task")) {
    char tid_req[64] = "";
    json_frag_get_str(fields, "task", tid_req, sizeof(tid_req));
    void *tlist = pass_obj ? obj_get_ptr(pass_obj, "tasks") : NULL;
    void *titems = tlist ? *(void *const *)((const uint8_t *)tlist + 16) : NULL;
    int32_t tsize = tlist ? *(const int32_t *)((const uint8_t *)tlist + 24) : 0;
    int32_t per_lv = pass_obj ? obj_get_i32(pass_obj, "perLevel", 100) : 100;
    int32_t max_lv = pass_obj ? obj_get_i32(pass_obj, "levels", 40) : 40;
    if (per_lv <= 0) per_lv = 100;
    if (max_lv <= 0 || max_lv > 63) max_lv = 40;

    int found = 0;
    if (titems && tsize > 0 && tid_req[0]) {
      uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)titems + 24);
      int32_t tn = ((uintptr_t)tsize <= arr_len) ? tsize : (int32_t)arr_len;
      if (tn > 64) tn = 64;
      for (int32_t i = 0; i < tn; i++) {
        void *t = *(void *const *)((const uint8_t *)titems + 32 + (size_t)i * 8);
        if (!t) continue;
        char tid[64] = "";
        il2cpp_str_to_utf8(obj_get_ptr(t, "id"), tid, sizeof(tid));
        if (strcmp(tid, tid_req) == 0) {
          found = 1;
          if (g_priv_state.bp_task_mask & (1ULL << i)) {
            notice = "Nhiệm vụ này đã nhận điểm rồi.";
          } else {
            int32_t pts = obj_get_i32(t, "points", 30);
            if (pts <= 0) pts = 30;
            g_priv_state.bp_task_mask |= (1ULL << i);
            g_priv_state.bp_points += pts;
            while (g_priv_state.bp_points >= per_lv && g_priv_state.bp_level < max_lv) {
              g_priv_state.bp_points -= per_lv;
              g_priv_state.bp_level++;
            }
            priv_state_save();
            notice = "Đã nhận điểm nhiệm vụ Giang Hồ Lệnh!";
          }
          break;
        }
      }
    }
    if (!found) notice = "Không tìm thấy nhiệm vụ.";
  } else if (ci_contains(path, "cuulong/daily")) {
    int32_t sec = g_fn_aius_sec_left ? g_fn_aius_sec_left(NULL) : 0;
    int cl_active = (sec > 0 || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;
    if (!cl_active) {
      notice = "Cần kích hoạt Cửu Long Thiên Hạ trước!";
    } else if (g_priv_state.cl_today_claimed) {
      notice = "Hôm nay đã nhận quà ngày rồi!";
    } else {
      void *daily = cl_obj ? obj_get_ptr(cl_obj, "daily") : NULL;
      int gr = daily ? nd_grant_priv_reward_list(daily, female) : 0;
      if (gr == -1) {
        notice = "Hành trang không đủ ô trống!";
      } else if (gr == 0) {
        notice = "Không tìm thấy hành trang nhân vật!";
      } else {
        g_priv_state.cl_today_claimed = 1;
        priv_state_save();
        if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
        notice = "Đã nhận quà ngày Cửu Long Thiên Hạ!";
      }
    }
  } else if (ci_contains(path, "cuulong/milestone")) {
    int32_t day = json_frag_get_int(fields, "day", 0);
    int bit_idx = (day == 7) ? 0 : (day == 14) ? 1 : (day == 21) ? 2 : (day == 28) ? 3 : -1;
    int32_t sec = g_fn_aius_sec_left ? g_fn_aius_sec_left(NULL) : 0;
    int cl_active = (sec > 0 || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;
    if (!cl_active) {
      notice = "Cần kích hoạt Cửu Long Thiên Hạ trước!";
    } else if (bit_idx < 0) {
      notice = "Mốc tích lũy không hợp lệ.";
    } else if (g_priv_state.cl_ms_mask & (1u << bit_idx)) {
      notice = "Mốc tích lũy này đã nhận rồi!";
    } else {
      void *ms_dict = cl_obj ? obj_get_ptr(cl_obj, "milestones") : NULL;
      void *ms_list = ms_dict ? dict_i32_try_get(ms_dict, day) : NULL;
      int gr = ms_list ? nd_grant_priv_reward_list(ms_list, female) : 0;
      if (gr == -1) {
        notice = "Hành trang không đủ ô trống!";
      } else if (gr == 0) {
        notice = "Không tìm thấy phần thưởng mốc hoặc hành trang!";
      } else {
        g_priv_state.cl_ms_mask |= (1u << bit_idx);
        priv_state_save();
        if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
        notice = "Đã nhận quà mốc tích lũy Cửu Long!";
      }
    }
  } else if (ci_contains(path, "first-topup") || ci_contains(path, "topup")) {
    int ft_paid = (g_priv_state.ft_paid || g_nd_mod_rates.unlock_all_privilege) ? 1 : 0;
    if (!ft_paid) {
      notice = "Cần mua Quà Tân Thủ trước!";
    } else {
      int32_t day = json_frag_get_int(fields, "day", 0);
      if (day < 1 || day > 3) {
        for (int d = 1; d <= 3; d++) {
          if (!(g_priv_state.ft_claimed_mask & (1u << (d - 1)))) { day = d; break; }
        }
      }
      if (day < 1 || day > 3 || (g_priv_state.ft_claimed_mask & (1u << (day - 1)))) {
        notice = "Quà Tân Thủ ngày này đã nhận rồi!";
      } else {
        void *days_dict = ft_obj ? obj_get_ptr(ft_obj, "days") : NULL;
        void *day_list = days_dict ? dict_i32_try_get(days_dict, day) : NULL;
        int gr = day_list ? nd_grant_priv_reward_list(day_list, female) : 0;
        if (gr == -1) {
          notice = "Hành trang không đủ ô trống!";
        } else if (gr == 0) {
          notice = "Không tìm thấy hành trang nhân vật!";
        } else {
          g_priv_state.ft_claimed_mask |= (1u << (day - 1));
          priv_state_save();
          if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
          notice = "Đã nhận Quà Tân Thủ!";
        }
      }
    }
  }

  nd_priv_ensure_ready();
  if (g_fn_priv_msg) g_fn_priv_msg(g_il2cpp.string_new(notice), NULL);
  if (g_fn_priv_is_open && g_fn_priv_build && g_fn_priv_is_open(NULL))
    g_fn_priv_build(NULL);
  LOGI("shop", "Offline Privilege.Post: path='%s' fields='%s' -> %s", path, fields, notice);
}

static void hk_privilege_open(int32_t tab, int32_t pass_sub, void *mi) {
  (void)mi;
  if (!g_acs_img_cached) return;
  nd_priv_ensure_ready();
  void *st = NULL, *p = NULL, *cl = NULL, *ft = NULL;
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "St", &st);
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_pass", &p);
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_cl", &cl);
  get_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_ft", &ft);
  if (!st || !p || !cl || !ft) {
    LOGW("shop", "PrivilegeWindow.Open skipped (st=%p _pass=%p _cl=%p _ft=%p)", st, p, cl, ft);
    if (g_fn_priv_msg && g_il2cpp.string_new)
      g_fn_priv_msg(g_il2cpp.string_new("Chưa sẵn sàng dữ liệu Phúc Lợi!"), NULL);
    return;
  }
  set_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_tab", &tab);
  set_static_raw(g_acs_img_cached, "NineD.UI9D", "PrivilegeWindow", "_passSub", &pass_sub);
  if (g_fn_priv_build) g_fn_priv_build(NULL);
  LOGI("shop", "PrivilegeWindow.Open(tab=%d, passSub=%d) built OK", tab, pass_sub);
}

static void hk_privilege_toggle(void *mi) {
  (void)mi;
  if (g_fn_priv_is_open && g_fn_priv_is_open(NULL)) {
    if (g_fn_priv_close) g_fn_priv_close(NULL);
    return;
  }
  hk_privilege_open(0, 0, NULL);
}

static void hk_privilege_refresh(void *mi) {
  (void)mi;
  nd_priv_ensure_ready();
  if (g_fn_priv_is_open && g_fn_priv_build && g_fn_priv_is_open(NULL))
    g_fn_priv_build(NULL);
}

static int decode_arm64_bl_target(uintptr_t pc, uint32_t insn, uintptr_t *out_target) {
  if ((insn & 0xFC000000u) != 0x94000000u) return 0;
  int32_t imm26 = (int32_t)(insn & 0x03FFFFFFu);
  if (imm26 & 0x02000000) imm26 |= ~0x03FFFFFF;
  if (out_target) *out_target = pc + ((intptr_t)imm26 << 2);
  return 1;
}

static int patch_eco_tbz_gate(uintptr_t fn_addr, size_t max_len, uintptr_t fn_eco, const char *label) {
  if (!fn_addr || !fn_eco) return 0;
  for (size_t off = 0; off + 8 <= max_len; off += 4) {
    uint32_t insn = *(const uint32_t *)(fn_addr + off);
    uintptr_t target = 0;
    if (!decode_arm64_bl_target(fn_addr + off, insn, &target) || target != fn_eco) continue;
    uint32_t next = *(const uint32_t *)(fn_addr + off + 4);
    if ((next & 0xFFF8001Fu) == 0x36000000u) {
      uint32_t nop = 0xD503201Fu;
      if (so_patch_code((void *)(fn_addr + off + 4), &nop, 4) == 0) {
        LOGI("il2cpp", "Patched %s +0x%zx (TBZ->NOP)", label, off + 4);
        return 1;
      }
      return 0;
    }
  }
  return 0;
}

/* Guarantee 125-cell Inventory backing (5 pages x 25: Base + Bag1 + Bag2 + TimedBag1 + TimedBag2)
 * so equipping any bag or TimedBag immediately unlocks its extra 25-slot tab in DrawInv. */
static void patch_bag_capacity_125(void *acs_img) {
  uintptr_t fn_pi_ctor = resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", ".ctor", 0);
  if (fn_pi_ctor) {
    int patched = 0;
    for (size_t off = 0; off <= 28; off += 4) {
      uint32_t insn = *(const uint32_t *)(fn_pi_ctor + off);
      if (insn == 0x52800508u) { /* mov w8, #40 */
        uint32_t mov125 = 0x52800FA8u; /* mov w8, #125 */
        if (so_patch_code((void *)(fn_pi_ctor + off), &mov125, 4) == 0) {
          LOGI("il2cpp", "Patched PlayerItems..ctor +0x%zx (bagCapacity 40->125)", off);
          patched = 1;
        }
        break;
      }
    }
    if (!patched)
      LOGW("il2cpp", "PlayerItems..ctor bagCapacity #40 literal not found @ %p", (void *)fn_pi_ctor);
  }

  uintptr_t fn_apply_player = resolve_method_ptr(acs_img, "NineD.Service", "GameSaveService", "ApplyPlayer", 3);
  uintptr_t fn_pi_init      = resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "Init", 0);
  uintptr_t fn_inv_ctor     = resolve_method_ptr(acs_img, "NineD.Items", "Inventory", ".ctor", 1);
  if (fn_apply_player && fn_pi_init && fn_inv_ctor) {
    int patched = 0;
    for (size_t off = 0; off + 0x50 <= 0x1600; off += 4) {
      uintptr_t t1 = 0;
      uint32_t i1 = *(const uint32_t *)(fn_apply_player + off);
      if (!decode_arm64_bl_target(fn_apply_player + off, i1, &t1) || t1 != fn_pi_init) continue;

      int has_inv_ctor = 0;
      for (size_t j = off + 4; j <= off + 0x50; j += 4) {
        uintptr_t t2 = 0;
        if (decode_arm64_bl_target(fn_apply_player + j, *(const uint32_t *)(fn_apply_player + j), &t2) &&
            t2 == fn_inv_ctor) {
          has_inv_ctor = 1;
          break;
        }
      }
      if (!has_inv_ctor) continue;

      for (size_t ldr_off = off + 4; ldr_off <= off + 0x24; ldr_off += 4) {
        uint32_t ldr_w9 = *(const uint32_t *)(fn_apply_player + ldr_off);
        /* ldr w9, [xN, #32] -> imm12=8 (32/4), Rn in bits [9:5], Rt=w9 (9) */
        if ((ldr_w9 & 0xFFFFFC1Fu) == 0xB9402009u) {
          uint32_t mov_w9_125 = 0x52800FA9u; /* mov w9, #125 */
          if (so_patch_code((void *)(fn_apply_player + ldr_off), &mov_w9_125, 4) == 0) {
            LOGI("il2cpp", "Patched GameSaveService.ApplyPlayer +0x%zx (min bagCapacity->125)", ldr_off);
            patched = 1;
          }
          break;
        }
      }
      if (patched) break;
    }
    if (!patched)
      LOGW("il2cpp", "GameSaveService.ApplyPlayer bagCapacity patch point not found");
  } else {
    LOGW("il2cpp", "GameSaveService.ApplyPlayer patch skipped (ap=%p pi=%p inv=%p)",
         (void *)fn_apply_player, (void *)fn_pi_init, (void *)fn_inv_ctor);
  }
}

static uintptr_t resolve_method_ptr(void *img, const char *ns, const char *cls,
                                      const char *method, int args_count) {
  if (!img || !cls || !method) return 0;
  void *klass = g_il2cpp.class_from_name(img, ns ? ns : "", cls);
  if (!klass) return 0;
  void *mi = g_il2cpp.class_get_method_from_name(klass, method, args_count);
  if (!mi) return 0;
  uintptr_t fn = *(uintptr_t *)mi;
  if (!fn || !g_il2cpp_base || !g_il2cpp_size ||
      fn < g_il2cpp_base || fn + 16 > g_il2cpp_base + g_il2cpp_size) {
    LOGW("il2cpp", "Skip %s.%s: ptr=%p out of libil2cpp range", cls, method, (void *)fn);
    return 0;
  }
  return fn;
}

static int hook_by_name(void *img, const char *ns, const char *cls,
                        const char *method, int args_count, void *hook_fn) {
  if (!hook_fn) return 0;
  uintptr_t fn = resolve_method_ptr(img, ns, cls, method, args_count);
  if (!fn) return 0;
  hook_arm64(fn, (uintptr_t)hook_fn);
  return 1;
}

/* ---- Offline ElixirDrink (restores sitting anim + CastGauge + success/fail outcome) ---- */
typedef uint8_t (*fn_elixir_begin)(void *player, int32_t slot, int32_t itemId, void *msg, void *mi);
typedef uint8_t (*fn_elixir_use)(void *items, void *cb, int32_t slot, void *msg, void *mi);
typedef void    (*fn_elixir_on_result)(int32_t code, int32_t eod, void *mi);
typedef void   *(*fn_str_i32)(int32_t id, void *mi);

/* ---- Offline ItemCooldown (Bag/HUD potion & book cooldown radial countdown) ---- */
typedef uint8_t (*fn_item_use_4)(void *items, void *cb, int32_t slot, void *msg, void *mi);
typedef void    (*fn_item_cd_used)(void *cat_str, int32_t id, void *mi);

static fn_item_use_4   g_orig_potion_use = NULL;
static fn_item_use_4   g_orig_book_use   = NULL;
static fn_item_cd_used g_fn_item_cd_used = NULL;
static size_t          g_inv_off_slots   = 0;
static size_t          g_bi_off_cat      = 0;
static size_t          g_bi_off_id       = 0;

static int nd_peek_bag_slot(void *player_items, int32_t slot, void **out_cat, int32_t *out_id) {
  if (out_cat) *out_cat = NULL;
  if (out_id)  *out_id  = 0;
  if (!player_items || slot < 0 || !g_fn_pi_get_bag ||
      g_inv_off_slots == 0 || g_bi_off_cat == 0 || g_bi_off_id == 0)
    return 0;
  void *bag = g_fn_pi_get_bag(player_items, NULL);
  if (!bag) return 0;
  void *arr = *(void **)((uint8_t *)bag + g_inv_off_slots);
  if (!arr) return 0;
  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)arr + 24);
  if ((uintptr_t)slot >= arr_len) return 0;
  void **elems = (void **)((uint8_t *)arr + 32);
  void *bi = elems[slot];
  if (!bi) return 0;
  void *cat = *(void **)((uint8_t *)bi + g_bi_off_cat);
  int32_t id = *(const int32_t *)((const uint8_t *)bi + g_bi_off_id);
  if (!cat || id <= 0) return 0;
  if (out_cat) *out_cat = cat;
  if (out_id)  *out_id  = id;
  return 1;
}

static uint8_t hk_potion_use(void *items, void *cb, int32_t slot, void *msg, void *mi) {
  void *cat = NULL;
  int32_t id = 0;
  int has_item = nd_peek_bag_slot(items, slot, &cat, &id);
  uint8_t ok = g_orig_potion_use ? g_orig_potion_use(items, cb, slot, msg, mi) : 0;
  if (ok && has_item && g_fn_item_cd_used)
    g_fn_item_cd_used(cat, id, NULL);
  return ok;
}

static int nd_try_use_kylan_book(void *items, void *cb, int32_t slot, void *cat, int32_t id);

static int nd_is_special_skill_book(int32_t id) {
  return (id >= 399 && id <= 405) || (id >= 420 && id <= 431) ||
         id == 484 || id == 485 || (id >= 501 && id <= 535);
}

static uint8_t hk_book_use(void *items, void *cb, int32_t slot, void *msg, void *mi) {
  void *cat = NULL;
  int32_t id = 0;
  int has_item = nd_peek_bag_slot(items, slot, &cat, &id);
  if (has_item && nd_is_special_skill_book(id)) {
    int kr = nd_try_use_kylan_book(items, cb, slot, cat, id);
    if (kr >= 0) {
      if (kr > 0 && g_fn_item_cd_used)
        g_fn_item_cd_used(cat, id, NULL);
      return (uint8_t)(kr > 0 ? 1 : 0);
    }
  }
  uint8_t ok = g_orig_book_use ? g_orig_book_use(items, cb, slot, msg, mi) : 0;
  if (ok && has_item && g_fn_item_cd_used)
    g_fn_item_cd_used(cat, id, NULL);
  return ok;
}

/* ---- Skill Bar Cooldown Countdown (Inner Power, Khinh Công, Combo After-Delay) ---- */
typedef uint8_t (*fn_sr_toggle_inner)(void *self, void *sb, uint8_t silent, void *mi);
typedef float   (*fn_sr_cd_query)(void *self, void *sb, void *mi);
typedef float   (*fn_f_p)(void *self, void *mi);
typedef void    (*fn_vd_stop_khinh)(void *self, uint8_t start_cd, void *mi);

static fn_sr_toggle_inner g_orig_sr_toggle_inner = NULL;
static fn_v_p             g_fn_sr_start_cd       = NULL;
static fn_sr_cd_query     g_orig_sr_cd_rem       = NULL;
static fn_sr_cd_query     g_orig_sr_cd_tot       = NULL;
static fn_f_p             g_orig_sr_after_fill   = NULL;
static fn_vd_stop_khinh   g_orig_vd_stop_khinh   = NULL;
static fn_f_p             g_fn_vd_khinh_cd_rem   = NULL;

static size_t g_sr_off_cd_pending = 0; /* SkillRuntime._cdPending */
static size_t g_sr_off_is_casting = 0; /* SkillRuntime.IsCasting */
static size_t g_sr_off_sweep_t0   = 0; /* SkillRuntime._sweepT0 */
static size_t g_sr_off_sweep_len  = 0; /* SkillRuntime._sweepLen */
static size_t g_sb_off_stype      = 0; /* SkillBinding.stypeId */
static float  g_khinh_cd_total    = 2.0f;

static uint8_t hk_sr_toggle_inner(void *self, void *sb, uint8_t silent, void *mi) {
  if (!silent && self && !nd_is_meditating(self) && nd_is_khinh_active(g_vd_last_ctrl)) {
    nd_vk_khinh_reject(self, "Không thể vận công khi đang sử dụng khinh công.");
    return 0;
  }
  uint8_t ok = g_orig_sr_toggle_inner ? g_orig_sr_toggle_inner(self, sb, silent, mi) : 0;
  if (ok && !silent && self && sb && g_sr_off_cd_pending > 0 && g_fn_sr_start_cd) {
    void **pending_ptr = (void **)((uint8_t *)self + g_sr_off_cd_pending);
    if (*pending_ptr != NULL)
      g_fn_sr_start_cd(self, NULL);
    *pending_ptr = sb;
    g_fn_sr_start_cd(self, NULL);
  }
  return ok;
}

static void hk_vd_quick_slot_khinh(void *self, void *sb, void *mi) {
  if (self) {
    void *skills = (g_vd_off_skills > 0) ? *(void **)((uint8_t *)self + g_vd_off_skills) : NULL;
    if (nd_is_meditating(skills)) {
      if (!g_fn_vd_khinh_active || !g_fn_vd_khinh_active(self, NULL)) {
        if (g_vd_off_hud_khinh_held > 0)
          *(uint8_t *)((uint8_t *)self + g_vd_off_hud_khinh_held) = 0;
        nd_vk_khinh_reject(skills, "Không thể thi triển khinh công khi đang vận công.");
        return;
      }
    }
  }
  if (g_orig_vd_quick_khinh)
    g_orig_vd_quick_khinh(self, sb, mi);
}

static void hk_vd_update_khinh(void *self, void *mi) {
  if (self) {
    void *skills = (g_vd_off_skills > 0) ? *(void **)((uint8_t *)self + g_vd_off_skills) : NULL;
    if (nd_is_meditating(skills)) {
      if (g_vd_off_hud_khinh_held > 0) {
        uint8_t *held = (uint8_t *)self + g_vd_off_hud_khinh_held;
        if (*held != 0) {
          *held = 0;
          nd_vk_khinh_reject(skills, "Không thể thi triển khinh công khi đang vận công.");
        }
      }
      if (!g_fn_vd_khinh_active || !g_fn_vd_khinh_active(self, NULL))
        return;
    }
  }
  if (g_orig_vd_update_khinh)
    g_orig_vd_update_khinh(self, mi);
}

static void hk_sr_vankhi_press(void *self, void *mi) {
  if (self && !nd_is_meditating(self) && nd_is_khinh_active(g_vd_last_ctrl)) {
    nd_vk_khinh_reject(self, "Không thể vận công khi đang sử dụng khinh công.");
    return;
  }
  if (g_orig_sr_vankhi_press)
    g_orig_sr_vankhi_press(self, mi);
}

static void hk_sr_sit_start(void *self, int32_t skill_id, void *mi) {
  if (self && !nd_is_meditating(self) && nd_is_khinh_active(g_vd_last_ctrl)) {
    nd_vk_khinh_reject(self, "Không thể vận công khi đang sử dụng khinh công.");
    return;
  }
  if (g_orig_sr_sit_start)
    g_orig_sr_sit_start(self, skill_id, mi);
}

static void hk_vd_stop_khinh(void *self, uint8_t start_cd, void *mi) {
  if (g_orig_vd_stop_khinh) g_orig_vd_stop_khinh(self, start_cd, mi);
  if (start_cd && self && g_fn_vd_khinh_cd_rem) {
    float rem = g_fn_vd_khinh_cd_rem(self, NULL);
    if (rem > 0.05f) g_khinh_cd_total = rem;
  }
}

static float hk_sr_cd_rem(void *self, void *sb, void *mi) {
  float rem = g_orig_sr_cd_rem ? g_orig_sr_cd_rem(self, sb, mi) : 0.0f;
  if (rem <= 0.0f && sb && g_sb_off_stype > 0 &&
      *(const int32_t *)((const uint8_t *)sb + g_sb_off_stype) == 3) {
    if (g_vd_last_ctrl && g_fn_vd_khinh_cd_rem &&
        (!g_fn_obj_alive || g_fn_obj_alive(g_vd_last_ctrl, NULL))) {
      float krem = g_fn_vd_khinh_cd_rem(g_vd_last_ctrl, NULL);
      if (krem > g_khinh_cd_total) g_khinh_cd_total = krem;
      if (krem > 0.0f) return krem;
    }
  }
  return rem;
}

static float hk_sr_cd_tot(void *self, void *sb, void *mi) {
  float tot = g_orig_sr_cd_tot ? g_orig_sr_cd_tot(self, sb, mi) : 0.0f;
  if (tot <= 0.01f && sb && g_sb_off_stype > 0 &&
      *(const int32_t *)((const uint8_t *)sb + g_sb_off_stype) == 3) {
    return (g_khinh_cd_total > 0.01f) ? g_khinh_cd_total : 2.0f;
  }
  return tot;
}

static float hk_sr_after_fill(void *self, void *mi) {
  if (!self || !g_sr_off_is_casting || !g_sr_off_sweep_t0 || !g_sr_off_sweep_len)
    return g_orig_sr_after_fill ? g_orig_sr_after_fill(self, mi) : 0.0f;
  float slen = *(const float *)((const uint8_t *)self + g_sr_off_sweep_len);
  if (slen <= 0.01f) return 0.0f;
  uint8_t casting = *(const uint8_t *)((const uint8_t *)self + g_sr_off_is_casting);
  if (casting) return 0.0f;
  float vis_len = (slen < 0.35f) ? 0.35f : slen;
  float t0 = *(const float *)((const uint8_t *)self + g_sr_off_sweep_t0);
  float dt = nd_time_now() - t0;
  if (dt < 0.0f || dt >= vis_len) return 0.0f;
  return 1.0f - (dt / vis_len);
}

typedef void   *(*fn_p_p)(void *a, void *mi);
static fn_p_p              g_fn_cb_get_stats       = NULL;
static fn_elixir_begin     g_orig_elixir_begin     = NULL;
static fn_elixir_use       g_fn_elixir_use         = NULL;
static fn_elixir_on_result g_fn_elixir_on_result   = NULL;
static fn_str_i32          g_fn_orig_ui_eod        = NULL;
static void               *g_cb_type_obj           = NULL;
static void               *g_elixir_msg_gchandle   = NULL;
static int                 g_elixir_use_in_flight  = 0;
static int32_t             g_elixir_last_eod       = 0;
static void               *g_m_elixir_use          = NULL;
static size_t              g_cs_off_elixir_tox     = 0;

static void hk_elixir_decay_zero(void *st, void *mi) {
  (void)mi;
  if (st && g_cs_off_elixir_tox > 0)
    *(int32_t *)((uint8_t *)st + g_cs_off_elixir_tox) = 0;
}

static void *hk_elixir_use_e(int32_t id, void *mi) {
  (void)mi;
  if (g_elixir_use_in_flight && (id == 0x6b7 || id == 0x6b8 || g_elixir_last_eod == 0))
    g_elixir_last_eod = id;
  return g_fn_orig_ui_eod ? g_fn_orig_ui_eod(id, NULL) : NULL;
}

static uint8_t hk_elixir_drink_begin(void *player, int32_t slot, int32_t itemId, void *msg, void *mi) {
  uint8_t started = g_orig_elixir_begin ? g_orig_elixir_begin(player, slot, itemId, msg, mi) : 0;
  if (started && msg && g_il2cpp.gchandle_new) {
    void *old_h = g_elixir_msg_gchandle;
    g_elixir_msg_gchandle = g_il2cpp.gchandle_new(msg, 0);
    if (old_h && g_il2cpp.gchandle_free)
      g_il2cpp.gchandle_free(old_h);
  }
  return started;
}

static uint8_t hk_zone_use_elixir(int32_t bagSlot, int32_t itemId, void *mi) {
  (void)mi;
  if (!g_fn_elixir_use || !g_fn_elixir_on_result || !g_fn_go_get_comp ||
      !g_pi_type_obj || !g_cb_type_obj)
    return 0;

  void *player_go = NULL;
  if (g_vd_last_ctrl && g_fn_comp_get_go &&
      (!g_fn_obj_alive || g_fn_obj_alive(g_vd_last_ctrl, NULL)))
    player_go = g_fn_comp_get_go(g_vd_last_ctrl, NULL);
  if (!player_go && g_fn_go_find_tag && g_il2cpp.string_new)
    player_go = g_fn_go_find_tag(g_il2cpp.string_new("Player"), NULL);

  void *pi = player_go ? g_fn_go_get_comp(player_go, g_pi_type_obj, NULL) : NULL;
  void *cb = player_go ? g_fn_go_get_comp(player_go, g_cb_type_obj, NULL) : NULL;
  if (!pi || !cb) {
    g_fn_elixir_on_result(1, 0, NULL);
    return 1;
  }

  void *msg = (g_elixir_msg_gchandle && g_il2cpp.gchandle_get_target)
                ? g_il2cpp.gchandle_get_target(g_elixir_msg_gchandle) : NULL;
  g_elixir_use_in_flight = 1;
  g_elixir_last_eod = 0;
  uint8_t ok = 0;
  if (g_m_elixir_use && g_il2cpp.runtime_invoke) {
    void *args[4] = { pi, cb, &bagSlot, msg };
    void *exc = NULL;
    void *ret = g_il2cpp.runtime_invoke(g_m_elixir_use, NULL, args, &exc);
    if (exc) {
      const char *ename = "?";
      if (g_il2cpp.object_get_class && g_il2cpp.class_get_name) {
        void *ek = g_il2cpp.object_get_class(exc);
        if (ek) {
          const char *n = g_il2cpp.class_get_name(ek);
          if (n) ename = n;
        }
      }
      LOGE("il2cpp", "Offline ElixirDrink caught managed exception: %s (slot=%d item=%d)",
           ename, bagSlot, itemId);
      ok = 0;
    } else if (ret) {
      uint8_t *bp = g_il2cpp.object_unbox
                      ? (uint8_t *)g_il2cpp.object_unbox(ret)
                      : ((uint8_t *)ret + 16);
      ok = bp ? *bp : 0;
    }
  } else {
    ok = g_fn_elixir_use(pi, cb, bagSlot, msg, NULL);
  }
  g_elixir_use_in_flight = 0;

  if (ok && g_nd_mod_rates.no_elixir_tox && g_cs_off_elixir_tox > 0 && g_fn_cb_get_stats) {
    void *st = g_fn_cb_get_stats(cb, NULL);
    if (st)
      *(int32_t *)((uint8_t *)st + g_cs_off_elixir_tox) = 0;
  }

  int32_t eod = g_elixir_last_eod;
  if (ok) {
    if (eod == 0) eod = 0x6b7;
    g_fn_elixir_on_result(0, eod, NULL);
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  } else {
    g_fn_elixir_on_result(1, eod, NULL);
  }
  LOGI("il2cpp", "Offline ElixirDrink complete: slot=%d item=%d ok=%u eod=%d",
       bagSlot, itemId, (unsigned)ok, eod);
  return 1;
}

/* ---- Offline SkillEXP / BloodPoint / Fury / HoaHauDan / ChangeTickets / RenameCard / TryPearl ---- */
typedef int32_t (*fn_i32_0_s)(void *mi);
typedef void    (*fn_v_i32_s)(int32_t v, void *mi);
typedef void    (*fn_v_u8_i16_u8)(uint8_t a, int16_t b, uint8_t c, void *mi);
typedef void    (*fn_v_pu8)(void *self, uint8_t v, void *mi);
typedef void    (*fn_v_u8_s)(uint8_t v, void *mi);
typedef uint8_t (*fn_u8_u8i32i32i32p)(uint8_t a, int32_t b, int32_t c, int32_t d, void *e, void *mi);
typedef uint8_t (*fn_u8_u8i32i32)(uint8_t a, int32_t b, int32_t c, void *mi);
typedef void   *(*fn_p_pp)(void *a, void *b, void *mi);
typedef void    (*fn_v_p)(void *a, void *mi);
typedef float   (*fn_f32_0_s)(void *mi);
typedef void    (*fn_v_i32_i32_i32)(int32_t a, int32_t b, int32_t c, void *mi);
typedef void    (*fn_v_f32)(float v, void *mi);
typedef void    (*fn_cb_apply_dmg)(void *self, void *result, void *source, void *mi);
typedef uint8_t (*fn_skill_exp_add)(int32_t id, int32_t cnt, int32_t lv, int32_t hp, void *name, void *mi);
typedef void   *(*fn_hhd_res)(uint8_t code, int32_t val, void *done, void *mi);
typedef void   *(*fn_ct_res)(uint8_t act, uint8_t code, int32_t sec, int32_t val, void *mi);
typedef uint8_t (*fn_rc_is)(void *cat, int32_t id, void *mi);
typedef void    (*fn_v_pii)(void *self, int32_t a, int32_t b, void *mi);
typedef void    (*fn_v_pi)(void *self, int32_t a, void *mi);
typedef uint8_t (*fn_u8_p)(void *p, void *mi);
typedef void   *(*fn_refine_restore)(void *pi, int32_t slot, uint8_t cloth, void *mi);
typedef void    (*fn_v_pu8_s)(void *p, uint8_t v, void *mi);

/* Shared player/combatant/inventory/message handles */
typedef int32_t (*fn_cb_i32_p)(void *self, void *mi);
typedef void    (*fn_mbox_v_pp)(void *a, void *b, void *mi);
static fn_u8_p      g_fn_cb_is_mob         = NULL;
static fn_cb_i32_p  g_fn_cb_get_hp         = NULL;
static fn_v_pii     g_fn_inv_remove        = NULL;
static fn_v_p       g_fn_gm_sys            = NULL;
static fn_mbox_v_pp g_fn_mbox_ok           = NULL;
static fn_v_p       g_fn_gw_msg            = NULL;
static fn_str_i32   g_fn_gw_skill_name     = NULL;
static void        *g_cached_player_cb     = NULL;

/* ---- Weapon refine VFX clamp (>20), WeaponSkill clamp (>17), and offline Ky Lan Books (420..431) ---- */
typedef int32_t (*fn_refine_vfx_id)(int32_t b1, int32_t type, int32_t level, void *nodes_out, void *mi);
typedef int32_t (*fn_ws_level_at)(int32_t rank, int32_t enchant, void *mi);
typedef int32_t (*fn_ws_rank_of)(void *cat, int32_t id, int32_t rec, void *mi);
typedef uint8_t (*fn_book_knows)(int32_t skillId, void *mi);
typedef void    (*fn_npc_grant_skill)(int32_t id, int32_t step, void *mi);
typedef void    (*fn_item_use_snd)(void *cat, int32_t id, void *mi);

static fn_refine_vfx_id   g_orig_refine_vfx_id  = NULL;
static fn_ws_level_at     g_orig_ws_level_at    = NULL;
static fn_ws_rank_of      g_orig_ws_rank_of     = NULL;
static fn_book_knows      g_fn_book_knows       = NULL;
static fn_npc_grant_skill g_fn_npc_grant_skill  = NULL;
static fn_item_use_snd    g_fn_item_use_snd     = NULL;

typedef int32_t (*fn_refine_dmg_bonus)(uint8_t chi, int32_t recMax, int32_t level, void *mi);
typedef void   *(*fn_weap_refine_spawn)(void *body, int32_t id, int32_t level, uint8_t female, void *mi);
typedef void   *(*fn_cloth_refine_gids)(int32_t b1, int32_t level, uint8_t female, void *mi);
static fn_refine_dmg_bonus  g_orig_refine_dmg_bonus  = NULL;
static fn_cloth_refine_gids g_orig_cloth_refine_gids = NULL;

static int32_t hk_refine_vfx_id(int32_t b1, int32_t type, int32_t level, void *nodes_out, void *mi) {
  if (!g_orig_refine_vfx_id) return 0;
  if (level <= 20) return g_orig_refine_vfx_id(b1, type, level, nodes_out, mi);
  int32_t tier = (level > 25) ? 25 : level;
  int32_t eid20 = g_orig_refine_vfx_id(b1, type, 20, nodes_out, mi);
  int32_t out_eid = eid20;
  if (eid20 == 75103 || eid20 == 75303 || eid20 == 75403 || eid20 == 75503 || eid20 == 75603)
    out_eid = eid20 + (tier - 20);
  static uint64_t s_logged_mask = 0;
  uint32_t bit = (tier >= 21 && tier <= 25) ? (uint32_t)(tier - 20) : 0u;
  if (bit && !(s_logged_mask & (1ULL << bit))) {
    s_logged_mask |= (1ULL << bit);
    LOGI("vfx", "RefineData.VfxId(b1=%d type=%d lv=%d) -> %d", b1, type, level, out_eid);
  }
  return out_eid;
}

static int32_t hk_refine_dmg_bonus(uint8_t chi, int32_t recMax, int32_t level, void *mi) {
  if (!g_orig_refine_dmg_bonus) return 0;
  if (level <= 20) return g_orig_refine_dmg_bonus(chi, recMax, level, mi);
  int32_t b20 = g_orig_refine_dmg_bonus(chi, recMax, 20, mi);
  int32_t b19 = g_orig_refine_dmg_bonus(chi, recMax, 19, mi);
  int32_t step = (b20 > b19) ? (b20 - b19) : 180;
  return b20 + (int32_t)((float)(level - 20) * (float)step * 1.15f);
}

static void *hk_cloth_refine_gids(int32_t b1, int32_t level, uint8_t female, void *mi);

static int32_t hk_weapon_skill_level_at(int32_t rank, int32_t enchant, void *mi) {
  if (enchant > 20) enchant = 20;
  return g_orig_ws_level_at ? g_orig_ws_level_at(rank, enchant, mi) : -1;
}

static int32_t hk_weapon_skill_rank_of(void *cat, int32_t id, int32_t rec, void *mi) {
  int32_t r = g_orig_ws_rank_of ? g_orig_ws_rank_of(cat, id, rec, mi) : 0;
  if (r == 0 && rec != 0 && g_orig_ws_rank_of)
    r = g_orig_ws_rank_of(cat, id, 0, mi);
  return r;
}

static uint8_t hk_dress_gallery_enabled(void *mi) {
  (void)mi;
  return 1;
}

static int nd_try_use_kylan_book(void *items, void *cb, int32_t slot, void *cat, int32_t id) {
  (void)cb;
  if (!items || !cat || !nd_is_special_skill_book(id)) return -1;
  char cat_buf[32];
  cat_buf[0] = '\0';
  il2cpp_str_to_utf8(cat, cat_buf, sizeof(cat_buf));
  if (strcmp(cat_buf, "Book") != 0) return -1;
  if (!g_fn_pi_get_bag || !g_fn_npc_grant_skill || !g_fn_inv_remove) return -1;

  void *bag = g_fn_pi_get_bag(items, NULL);
  if (!bag) return -1;

  int32_t skill_id = 0;
  const char *sname = NULL;
  if (id == 399 || (id >= 420 && id <= 425)) {
    skill_id = 9000; sname = "[Thăng thiên] Kỳ Lân Kích";
  } else if (id == 400 || (id >= 426 && id <= 431)) {
    skill_id = 9001; sname = "[Hỗn thiên] Kỳ Lân Công";
  } else if (id == 401) {
    skill_id = 9002; sname = "Hấp Thiên Huyết";
  } else if (id == 404) {
    skill_id = 9003; sname = "Hắc Vũ Thượng Phi";
  } else if (id == 484) {
    skill_id = 9004; sname = "Thiên Hổ Xuất Thủ (Vật Lý)";
  } else if (id == 402) {
    skill_id = 9005; sname = "[Ám Thiên] Kỳ Lân Thuật";
  } else if (id == 485) {
    skill_id = 9006; sname = "Thiên Hổ Xuất Thủ (Khí Công)";
  } else if (id == 403) {
    skill_id = 9009; sname = "Độc Huyết Phiên Thiên Vũ";
  } else if (id == 405) {
    skill_id = 9011; sname = "Kỳ Lân Phá Ảnh (Cận chiến)";
  } else if (id == 501) {
    skill_id = 9014; sname = "Nhất Đại Tông Sư";
  } else if (id == 502) {
    skill_id = 9015; sname = "Bạch Long Khí";
  } else if (id == 503) {
    skill_id = 9016; sname = "Vạn Tượng Minh Hồn";
  } else if (id == 504) {
    skill_id = 9017; sname = "Vạn Tượng Tỳ Sa Môn Thiên";
  } else if (id == 505) {
    skill_id = 9018; sname = "Vạn Tượng Chi Vương";
  } else if (id == 506) {
    skill_id = 8390; sname = "Lôi Thần Cương Khí";
  } else if (id == 507) {
    skill_id = 8391; sname = "Hắc Huyết Nghịch Lưu Cương Khí";
  } else if (id == 508) {
    skill_id = 8395; sname = "Hắc Khí Hộ Thân";
  } else if (id == 509) {
    skill_id = 9020; sname = "Vô Ảnh Hưởng Tiễn";
  } else if (id == 510) {
    skill_id = 8392; sname = "Ám Đoạt Chân Khí";
  } else if (id == 511) {
    skill_id = 8393; sname = "Hắc Toả Toàn Sát";
  } else if (id == 512) {
    skill_id = 8394; sname = "Ám Hắc Yên Vũ";
  } else if (id == 513) {
    skill_id = 707;  sname = "Thiên Nhật Lôi Kiếm";
  } else if (id == 514) {
    skill_id = 708;  sname = "Viêm Lôi Bạo Đao";
  } else if (id == 515) {
    skill_id = 709;  sname = "Diệt Viêm Chi Bổng";
  } else if (id == 516) {
    skill_id = 710;  sname = "Tử Hồn Phá Quyền";
  } else if (id == 517) {
    skill_id = 711;  sname = "Tử Nguyệt Thiên Chủy";
  } else if (id == 518) {
    skill_id = 712;  sname = "Ám Nhật Phá Phủ";
  } else if (id == 519) {
    skill_id = 713;  sname = "Viêm Nhật Cuồng Thương";
  } else if (id == 520) {
    skill_id = 714;  sname = "Liệt Hỏa Nhật Côn";
  } else if (id == 521) {
    skill_id = 715;  sname = "Tử Nguyệt Hồi Luân";
  } else if (id == 522) {
    skill_id = 716;  sname = "Viêm Minh Thiên Liệt Đạn";
  } else if (id == 523) {
    skill_id = 717;  sname = "Đoạt Hồn Tử Nguyệt Trảm";
  } else if (id == 524) {
    skill_id = 718;  sname = "Thiên Phạt Kiếm Vũ";
  } else if (id == 525) {
    skill_id = 101;  sname = "Huyết Sát Phá Giáp Trảm";
  } else if (id == 526) {
    skill_id = 201;  sname = "Ám Ảnh Mê Hồn Chưởng";
  } else if (id == 527) {
    skill_id = 301;  sname = "Thiên Lôi Phản Chấn Kích";
  } else if (id == 528) {
    skill_id = 401;  sname = "Lôi Đình Tê Liệt Quyết";
  } else if (id == 529) {
    skill_id = 501;  sname = "Cửu Huyền Điểm Huyệt Trảm";
  } else if (id == 530) {
    skill_id = 701;  sname = "Bá Vương Chấn Thiên Kích";
  } else if (id == 531) {
    skill_id = 702;  sname = "Bá Vương Chấn Thiên Quyết";
  } else if (id == 532) {
    skill_id = 703;  sname = "Lăng Không Đoạt Mệnh Đột";
  } else if (id == 533) {
    skill_id = 704;  sname = "Lăng Không Đoạt Mệnh Chỉ";
  } else if (id == 534) {
    skill_id = 705;  sname = "Phá Ma Tịnh Hồn Trảm";
  } else if (id == 535) {
    skill_id = 706;  sname = "Phá Ma Tịnh Hồn Chưởng";
  } else {
    return -1;
  }
  if (g_fn_book_knows && g_fn_book_knows(skill_id, NULL)) {
    if (g_fn_gw_msg && g_il2cpp.string_new) {
      char txt[128];
      snprintf(txt, sizeof(txt), "Đã lĩnh ngộ %s trước đó rồi.", sname);
      g_fn_gw_msg(g_il2cpp.string_new(txt), NULL);
    }
    return 0;
  }
  g_fn_npc_grant_skill(skill_id, 1, NULL);
  g_fn_inv_remove(bag, slot, 1, NULL);
  if (g_fn_item_use_snd && g_il2cpp.string_new)
    g_fn_item_use_snd(g_il2cpp.string_new("Book"), id, NULL);
  if (g_fn_gw_msg && g_il2cpp.string_new) {
    char txt[128];
    snprintf(txt, sizeof(txt), "Đã lĩnh ngộ bí kíp %s!", sname);
    g_fn_gw_msg(g_il2cpp.string_new(txt), NULL);
  }
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  LOGI("il2cpp", "Offline Special BookUse: book=%d -> granted skill=%d", id, skill_id);
  return 1;
}

/* ---- Offline RandomSlot (Thanh Long Bảo Rương 1397 / Kim Long Bảo Hạp 1441 / Rương Rồng Vàng 1487) ---- */
/* ---- + Offline RandomBox (Kỳ lân tượng 597 + kính 598 / 1099 + 1100) ---- */
typedef int32_t (*fn_rs_rank_of)(int32_t sid, void *mi);
typedef void   *(*fn_rs_get_rank)(int32_t rank, void *mi);
typedef void   *(*fn_rs_get_state)(int32_t rank, void *mi);
typedef int32_t (*fn_rs_locks)(void *st, void *mi);
typedef int32_t (*fn_rs_luck_range)(void *rank_obj, void *mi);
typedef void   *(*fn_rs_luck_entry)(void *rank_obj, int32_t roll, void *mi);
typedef int32_t (*fn_inv_count_free)(void *inv, void *mi);
typedef int32_t (*fn_inv_count_of)(void *inv, void *cat, int32_t id, void *mi);
typedef void    (*fn_gw_v_p)(void *gw, void *mi);
typedef void    (*fn_gw_v_pp)(void *gw, void *arg, void *mi);
typedef int32_t (*fn_gw_slot_luck)(void *gw, int32_t rank, void *mi);
typedef void   *(*fn_ui_eod)(int32_t id, void *mi);
typedef void    (*fn_rs_spin_yes_t)(void *closure, void *mi);
typedef void    (*fn_rs_spin10_t)(void *gw, void *mi);
typedef void    (*fn_rs_lock_t)(void *gw, int32_t reel, void *mi);
typedef void    (*fn_rs_luck_t)(void *gw, void *mi);
typedef int32_t (*fn_rb_key_slot)(void *bag, int32_t box_slot, void *mi);
typedef void    (*fn_rb_open_yes_t)(void *closure, void *mi);

static void              *g_gw_cls               = NULL;
static void              *g_f_gw_rsluck          = NULL;
static void              *g_f_gw_rsrng           = NULL; /* STATIC field on GameWindows! */
static size_t             g_gw_off_items         = 0;
static size_t             g_gw_off_rs_sid        = 0;
static size_t             g_gw_off_rs_spin       = 0;
static size_t             g_rs_st_off_locks      = 0;
static size_t             g_rs_st_off_reels      = 0;
static size_t             g_rs_res_off_code      = 0;
static size_t             g_rs_res_off_item      = 0;
static size_t             g_rs_res_off_notice    = 0;
static size_t             g_rs_rank_off_succ     = 0;
static size_t             g_rs_cl_off_gw         = 16;
static size_t             g_rs_cl_off_st         = 24;
static size_t             g_rs_cl_off_rank       = 32;
static size_t             g_rb_cl_off_gw         = 16;
static size_t             g_rb_cl_off_slot       = 24;
static void              *g_int32_cls            = NULL;
static void              *g_sys_random_cls       = NULL;
static void              *g_m_sys_random_ctor    = NULL;
static void              *g_rs_fallback_rng      = NULL;
static void              *g_m_rs_spin            = NULL;
static void              *g_m_rs_give            = NULL;
static void              *g_m_gw_rs_run          = NULL;
static void              *g_m_gw_rs_run10        = NULL;
static void              *g_m_start_coro         = NULL;
static void              *g_m_rb_open            = NULL;
static fn_rs_rank_of      g_fn_rs_rank_of        = NULL;
static fn_rs_get_rank     g_fn_rs_get_rank       = NULL;
static fn_rs_get_state    g_fn_rs_get_state      = NULL;
static fn_rs_locks        g_fn_rs_locks          = NULL;
static fn_rs_luck_range   g_fn_rs_luck_range     = NULL;
static fn_rs_luck_entry   g_fn_rs_luck_entry     = NULL;
static fn_inv_count_free  g_fn_inv_count_free    = NULL;
static fn_inv_count_of    g_fn_inv_count_of      = NULL;
static fn_gw_v_p          g_fn_gw_draw_rs        = NULL;
static fn_gw_v_p          g_fn_gw_draw_inv       = NULL;
static fn_v_p             g_fn_gw_slot_msg       = NULL;
static fn_gw_v_pp         g_fn_gw_show_slot_rew  = NULL;
static fn_gw_slot_luck    g_fn_gw_slot_luck      = NULL;
static fn_ui_eod          g_fn_ui_eod            = NULL;
static fn_v_0             g_fn_gs_click          = NULL;
static fn_v_0             g_fn_gs_pickup         = NULL;
static fn_rb_key_slot     g_fn_rb_key_slot       = NULL;
static fn_rs_spin_yes_t   g_orig_rs_spin_yes     = NULL;
static fn_rs_spin10_t     g_orig_rs_spin10       = NULL;
static fn_rs_lock_t       g_orig_rs_lock         = NULL;
static fn_rs_luck_t       g_orig_rs_luck         = NULL;
static fn_rb_open_yes_t   g_orig_rb_open_yes     = NULL;

static void rs_show_msg(const char *msg_utf8) {
  if (g_fn_gw_slot_msg && g_il2cpp.string_new && msg_utf8)
    g_fn_gw_slot_msg(g_il2cpp.string_new(msg_utf8), NULL);
}

static void rs_show_eod(int32_t eod_id, const char *fallback) {
  if (g_fn_gw_slot_msg && g_fn_ui_eod) {
    void *s = g_fn_ui_eod(eod_id, NULL);
    if (s) { g_fn_gw_slot_msg(s, NULL); return; }
  }
  rs_show_msg(fallback);
}

static void *rs_get_rng(void *gw) {
  (void)gw;
  if (g_gw_cls && g_f_gw_rsrng && g_il2cpp.field_static_get_value) {
    if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(g_gw_cls);
    void *r = NULL;
    g_il2cpp.field_static_get_value(g_f_gw_rsrng, &r);
    if (r) return r;
  }
  if (!g_rs_fallback_rng && g_sys_random_cls && g_m_sys_random_ctor &&
      g_il2cpp.object_new && g_il2cpp.runtime_invoke) {
    void *r = g_il2cpp.object_new(g_sys_random_cls);
    if (r) {
      void *exc = NULL;
      g_il2cpp.runtime_invoke(g_m_sys_random_ctor, r, NULL, &exc);
      if (!exc) {
        g_rs_fallback_rng = r;
        if (g_il2cpp.gchandle_new) g_il2cpp.gchandle_new(r, 0);
      } else {
        LOGW("il2cpp", "rs_get_rng fallback System.Random..ctor raised exc=%p", exc);
      }
    }
  }
  return g_rs_fallback_rng;
}

static void *rs_clone_i32_array_or_zero(void *src) {
  if (!g_int32_cls || !g_il2cpp.array_new) return NULL;
  if (src) {
    uint32_t len = *(uint32_t *)((uint8_t *)src + 24);
    if (len > 0 && len <= 16u) {
      void *dst = g_il2cpp.array_new(g_int32_cls, (uintptr_t)len);
      if (dst) {
        memcpy((uint8_t *)dst + 32, (uint8_t *)src + 32, (size_t)len * 4u);
        return dst;
      }
    }
  }
  void *z = g_il2cpp.array_new(g_int32_cls, 3);
  if (z) memset((uint8_t *)z + 32, 0, 12u);
  return z;
}

static void *rs_invoke_spin(void *items, int32_t sid, void *rng) {
  if (!g_m_rs_spin || !g_il2cpp.runtime_invoke || !items || !rng) return NULL;
  void *args[3] = { items, &sid, rng };
  void *exc = NULL;
  void *res = g_il2cpp.runtime_invoke(g_m_rs_spin, NULL, args, &exc);
  if (exc) {
    LOGE("il2cpp", "RandomSlot.Spin threw exc=%p (sid=%d)", exc, sid);
    return NULL;
  }
  return res;
}

static int rs_invoke_give(void *items, void *entry) {
  if (!g_m_rs_give || !g_il2cpp.runtime_invoke || !items || !entry) return 0;
  void *args[2] = { items, entry };
  void *exc = NULL;
  g_il2cpp.runtime_invoke(g_m_rs_give, NULL, args, &exc);
  if (exc) {
    LOGE("il2cpp", "RandomSlot.Give threw exc=%p", exc);
    return 0;
  }
  return 1;
}

static void rs_start_coro(void *gw, void *ie) {
  if (!gw || !ie || !g_m_start_coro || !g_il2cpp.runtime_invoke) return;
  void *args[1] = { ie };
  void *exc = NULL;
  g_il2cpp.runtime_invoke(g_m_start_coro, gw, args, &exc);
  if (exc) LOGE("il2cpp", "StartCoroutine threw exc=%p", exc);
}

static void rs_set_luck(int32_t rank, int32_t val) {
  if (!g_gw_cls || !g_f_gw_rsluck || !g_il2cpp.field_static_get_value ||
      !g_il2cpp.object_get_class || !g_il2cpp.class_get_method_from_name ||
      !g_il2cpp.runtime_invoke)
    return;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(g_gw_cls);
  void *dict = NULL;
  g_il2cpp.field_static_get_value(g_f_gw_rsluck, &dict);
  if (!dict) return;
  void *dcls = g_il2cpp.object_get_class(dict);
  void *m_set = dcls ? g_il2cpp.class_get_method_from_name(dcls, "set_Item", 2) : NULL;
  if (!m_set) return;
  void *args[2] = { &rank, &val };
  void *exc = NULL;
  g_il2cpp.runtime_invoke(m_set, dict, args, &exc);
}

static void hk_rs_spin_yes(void *closure, void *mi) {
  (void)mi;
  if (!closure) return;
  void *gw = *(void **)((uint8_t *)closure + g_rs_cl_off_gw);
  void *st = *(void **)((uint8_t *)closure + g_rs_cl_off_st);
  int32_t rank = *(int32_t *)((uint8_t *)closure + g_rs_cl_off_rank);
  if (!gw || !st) return;
  if (g_gw_off_rs_spin && *(uint8_t *)((uint8_t *)gw + g_gw_off_rs_spin)) return;
  void *items = g_gw_off_items ? *(void **)((uint8_t *)gw + g_gw_off_items) : NULL;
  int32_t sid = g_gw_off_rs_sid ? *(int32_t *)((uint8_t *)gw + g_gw_off_rs_sid) : 0;
  if (!items || sid <= 0 || !g_m_rs_spin) return;

  void *reels = g_rs_st_off_reels ? *(void **)((uint8_t *)st + g_rs_st_off_reels) : NULL;
  void *prev = rs_clone_i32_array_or_zero(reels);
  void *rng = rs_get_rng(gw);
  void *res = rs_invoke_spin(items, sid, rng);
  if (!res) {
    rs_show_msg("Không thể quay bảo rương.");
    return;
  }
  int32_t code = *(int32_t *)((uint8_t *)res + g_rs_res_off_code);
  if (code != 0) {
    if (code == 45) rs_show_eod(5903, "Hành trang đã đầy.");
    else rs_show_eod(5912, "Không đủ bảo rương để quay.");
    return;
  }

  int32_t lk = g_fn_gw_slot_luck ? g_fn_gw_slot_luck(gw, rank, NULL) : 0;
  if (lk < 100) rs_set_luck(rank, lk + 1);

  int started = 0;
  if (g_m_gw_rs_run && g_m_start_coro && g_il2cpp.runtime_invoke) {
    uint8_t given = 0;
    void *args[4] = { &rank, prev, res, &given };
    void *exc = NULL;
    void *ie = g_il2cpp.runtime_invoke(g_m_gw_rs_run, gw, args, &exc);
    if (!exc && ie) {
      rs_start_coro(gw, ie);
      started = 1;
    } else if (exc) {
      LOGE("il2cpp", "GameWindows.RandomSlotRun threw exc=%p", exc);
    }
  }
  if (!started) {
    void *entry = *(void **)((uint8_t *)res + g_rs_res_off_item);
    if (entry) rs_invoke_give(items, entry);
    if (g_fn_gw_draw_inv) g_fn_gw_draw_inv(gw, NULL);
    if (g_fn_gw_draw_rs) g_fn_gw_draw_rs(gw, NULL);
    if (entry && g_fn_gw_show_slot_rew) g_fn_gw_show_slot_rew(gw, entry, NULL);
    if (g_fn_gs_pickup) g_fn_gs_pickup(NULL);
  }
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  LOGI("il2cpp", "Offline RandomSlot Spin x1: sid=%d rank=%d code=%d luck=%d coro=%d",
       sid, rank, code, lk < 100 ? lk + 1 : 100, started);
}

static void hk_rs_spin10(void *gw, void *mi) {
  (void)mi;
  if (!gw) return;
  if (g_gw_off_rs_spin && *(uint8_t *)((uint8_t *)gw + g_gw_off_rs_spin)) return;
  void *items = g_gw_off_items ? *(void **)((uint8_t *)gw + g_gw_off_items) : NULL;
  int32_t sid = g_gw_off_rs_sid ? *(int32_t *)((uint8_t *)gw + g_gw_off_rs_sid) : 0;
  if (!items || sid <= 0 || !g_fn_pi_get_bag || !g_m_rs_spin || !g_m_rs_give ||
      !g_fn_rs_rank_of || !g_fn_rs_get_state || !g_fn_rs_get_rank)
    return;

  void *bag = g_fn_pi_get_bag(items, NULL);
  if (!bag) return;
  if (g_fn_inv_count_of && g_il2cpp.string_new) {
    int32_t have = g_fn_inv_count_of(bag, g_il2cpp.string_new("Resource"), sid, NULL);
    if (have < 10) { rs_show_eod(5912, "Cần ít nhất 10 bảo rương để quay x10."); return; }
  }
  if (g_fn_inv_count_free) {
    int32_t free_c = g_fn_inv_count_free(bag, NULL);
    if (free_c < 11) { rs_show_eod(5903, "Cần ít nhất 11 ô trống trong hành trang."); return; }
  }

  int32_t rank = g_fn_rs_rank_of(sid, NULL);
  void *st = g_fn_rs_get_state(rank, NULL);
  void *R  = g_fn_rs_get_rank(rank, NULL);
  if (!st || !R) return;

  void *reels = g_rs_st_off_reels ? *(void **)((uint8_t *)st + g_rs_st_off_reels) : NULL;
  void *prev = rs_clone_i32_array_or_zero(reels);
  void *succ = g_rs_rank_off_succ ? *(void **)((uint8_t *)R + g_rs_rank_off_succ) : NULL;
  void *got = NULL;
  void *m_add = NULL;
  if (succ && g_il2cpp.object_get_class && g_il2cpp.object_new &&
      g_il2cpp.class_get_method_from_name && g_il2cpp.runtime_invoke) {
    void *lcls = g_il2cpp.object_get_class(succ);
    void *m_ctor = lcls ? g_il2cpp.class_get_method_from_name(lcls, ".ctor", 0) : NULL;
    m_add = lcls ? g_il2cpp.class_get_method_from_name(lcls, "Add", 1) : NULL;
    if (lcls && m_ctor && m_add) {
      got = g_il2cpp.object_new(lcls);
      if (got) {
        void *exc = NULL;
        g_il2cpp.runtime_invoke(m_ctor, got, NULL, &exc);
        if (exc) got = NULL;
      }
    }
  }

  void *rng = rs_get_rng(gw);
  uint8_t has_notice = 0;
  int32_t lk = g_fn_gw_slot_luck ? g_fn_gw_slot_luck(gw, rank, NULL) : 0;
  int done = 0;
  for (int n = 0; n < 10; n++) {
    void *res = rs_invoke_spin(items, sid, rng);
    if (!res) break;
    int32_t code = *(int32_t *)((uint8_t *)res + g_rs_res_off_code);
    if (code != 0) break;
    void *entry = *(void **)((uint8_t *)res + g_rs_res_off_item);
    uint8_t is_notice = *(uint8_t *)((uint8_t *)res + g_rs_res_off_notice);
    if (entry && rs_invoke_give(items, entry)) {
      if (got && m_add) {
        void *args[1] = { entry };
        void *exc = NULL;
        g_il2cpp.runtime_invoke(m_add, got, args, &exc);
      }
      if (is_notice) has_notice = 1;
      done++;
    }
    if (lk < 100) lk++;
  }
  if (done == 0) {
    rs_show_eod(5912, "Không thể quay bảo rương x10.");
    return;
  }
  rs_set_luck(rank, lk);
  if (g_fn_gw_draw_inv) g_fn_gw_draw_inv(gw, NULL);
  if (g_fn_gw_draw_rs) g_fn_gw_draw_rs(gw, NULL);
  int started = 0;
  if (got && g_m_gw_rs_run10 && g_m_start_coro && g_il2cpp.runtime_invoke) {
    void *args[4] = { &rank, prev, got, &has_notice };
    void *exc = NULL;
    void *ie = g_il2cpp.runtime_invoke(g_m_gw_rs_run10, gw, args, &exc);
    if (!exc && ie) {
      rs_start_coro(gw, ie);
      started = 1;
    } else if (exc) {
      LOGE("il2cpp", "GameWindows.RandomSlotRun10 threw exc=%p", exc);
    }
  }
  if (!started) {
    char buf[96];
    snprintf(buf, sizeof(buf), "Đã quay thành công %d lần!", done);
    rs_show_msg(buf);
    if (g_fn_gs_pickup) g_fn_gs_pickup(NULL);
  }
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  LOGI("il2cpp", "Offline RandomSlot Spin x10: sid=%d rank=%d done=%d luck=%d notice=%d coro=%d",
       sid, rank, done, lk, has_notice, started);
}

static void hk_rs_lock(void *gw, int32_t reel, void *mi) {
  (void)mi;
  if (!gw || reel < 0) return;
  if (g_gw_off_rs_spin && *(uint8_t *)((uint8_t *)gw + g_gw_off_rs_spin)) return;
  int32_t sid = g_gw_off_rs_sid ? *(int32_t *)((uint8_t *)gw + g_gw_off_rs_sid) : 0;
  if (sid <= 0 || !g_fn_rs_rank_of || !g_fn_rs_get_state || !g_rs_st_off_locks) return;
  int32_t rank = g_fn_rs_rank_of(sid, NULL);
  void *st = g_fn_rs_get_state(rank, NULL);
  if (!st) return;
  void *locks = *(void **)((uint8_t *)st + g_rs_st_off_locks);
  if (!locks) return;
  uint32_t len = *(uint32_t *)((uint8_t *)locks + 24);
  if ((uint32_t)reel >= len) return;
  ((uint8_t *)locks)[32 + reel] ^= 1u;
  if (g_fn_gs_click) g_fn_gs_click(NULL);
  rs_show_eod(5907, "Đã đổi trạng thái khóa ô.");
  if (g_fn_gw_draw_rs) g_fn_gw_draw_rs(gw, NULL);
}

static void hk_rs_luck(void *gw, void *mi) {
  (void)mi;
  if (!gw) return;
  if (g_gw_off_rs_spin && *(uint8_t *)((uint8_t *)gw + g_gw_off_rs_spin)) return;
  void *items = g_gw_off_items ? *(void **)((uint8_t *)gw + g_gw_off_items) : NULL;
  int32_t sid = g_gw_off_rs_sid ? *(int32_t *)((uint8_t *)gw + g_gw_off_rs_sid) : 0;
  if (!items || sid <= 0 || !g_fn_rs_rank_of || !g_fn_rs_get_rank ||
      !g_fn_rs_luck_range || !g_fn_rs_luck_entry || !g_m_rs_give || !g_fn_pi_get_bag)
    return;
  int32_t rank = g_fn_rs_rank_of(sid, NULL);
  int32_t lk = g_fn_gw_slot_luck ? g_fn_gw_slot_luck(gw, rank, NULL) : 0;
  if (lk < 100) { rs_show_eod(5943, "Cần đủ 100 điểm may mắn."); return; }
  void *bag = g_fn_pi_get_bag(items, NULL);
  if (!bag) return;
  if (g_fn_inv_count_free && g_fn_inv_count_free(bag, NULL) <= 0) {
    rs_show_eod(5944, "Hành trang đã đầy.");
    return;
  }
  void *R = g_fn_rs_get_rank(rank, NULL);
  if (!R) return;
  int32_t range = g_fn_rs_luck_range(R, NULL);
  if (range <= 0) return;
  int32_t roll = (int32_t)((svcGetSystemTick() ^ (uint64_t)rand()) % (uint64_t)range);
  void *entry = g_fn_rs_luck_entry(R, roll, NULL);
  if (!entry) return;
  if (!rs_invoke_give(items, entry)) return;
  rs_set_luck(rank, 0);
  if (g_fn_gw_draw_inv) g_fn_gw_draw_inv(gw, NULL);
  if (g_fn_gw_draw_rs) g_fn_gw_draw_rs(gw, NULL);
  rs_show_eod(5945, "Đã nhận thưởng May Mắn!");
  if (g_fn_gw_show_slot_rew) g_fn_gw_show_slot_rew(gw, entry, NULL);
  if (g_fn_gs_pickup) g_fn_gs_pickup(NULL);
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  LOGI("il2cpp", "Offline RandomSlot Luck claimed: sid=%d rank=%d roll=%d/%d", sid, rank, roll, range);
}

static void hk_rb_open_yes(void *closure, void *mi) {
  (void)mi;
  if (!closure) return;
  void *gw = *(void **)((uint8_t *)closure + g_rb_cl_off_gw);
  int32_t box_slot = *(int32_t *)((uint8_t *)closure + g_rb_cl_off_slot);
  if (!gw || !g_gw_off_items || !g_fn_pi_get_bag || !g_fn_rb_key_slot ||
      !g_m_rb_open || !g_il2cpp.runtime_invoke || !g_il2cpp.object_unbox)
    return;
  void *items = *(void **)((uint8_t *)gw + g_gw_off_items);
  if (!items) return;
  void *bag = g_fn_pi_get_bag(items, NULL);
  if (!bag) return;
  int32_t key_slot = g_fn_rb_key_slot(bag, box_slot, NULL);
  if (key_slot < 0) {
    if (g_fn_gw_msg && g_il2cpp.string_new)
      g_fn_gw_msg(g_il2cpp.string_new("Cần chìa khóa tương ứng để mở vật phẩm này."), NULL);
    return;
  }
  void *rng = rs_get_rng(gw);
  if (!rng) return;
  void *lines = NULL;
  void *args[5] = { items, &box_slot, &key_slot, rng, lines };
  void *exc = NULL;
  void *ret_obj = g_il2cpp.runtime_invoke(g_m_rb_open, NULL, args, &exc);
  if (exc || !ret_obj) {
    LOGE("il2cpp", "Offline RandomBox.Open threw exc=%p (box=%d key=%d)", exc, box_slot, key_slot);
    if (g_fn_gw_msg && g_il2cpp.string_new)
      g_fn_gw_msg(g_il2cpp.string_new("Không thể mở vật phẩm."), NULL);
    return;
  }
  int32_t rc = *(int32_t *)g_il2cpp.object_unbox(ret_obj);
  if (rc == 0) {
    if (g_fn_gs_pickup) g_fn_gs_pickup(NULL);
    if (g_fn_gw_draw_inv) g_fn_gw_draw_inv(gw, NULL);
    if (g_fn_gw_msg && g_il2cpp.string_new)
      g_fn_gw_msg(g_il2cpp.string_new("Mở bảo rương thành công! Hãy kiểm tra hành trang."), NULL);
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    LOGI("il2cpp", "Offline RandomBox.Open OK: boxSlot=%d keySlot=%d", box_slot, key_slot);
  } else if (rc == 2) {
    if (g_fn_gw_msg && g_il2cpp.string_new)
      g_fn_gw_msg(g_il2cpp.string_new("Hành trang đã đầy."), NULL);
  } else {
    if (g_fn_gw_msg && g_il2cpp.string_new)
      g_fn_gw_msg(g_il2cpp.string_new("Không thể mở vật phẩm."), NULL);
  }
}

/* ---- SkillIcon fallback for all special skills (9000..9011) across all 6 UI layers ---- */
typedef void *(*fn_skill_icon_1)(int32_t id, void *mi);
static fn_skill_icon_1 g_orig_mh_skill_icon  = NULL;
static fn_skill_icon_1 g_orig_gw_skill_icon  = NULL;
static fn_skill_icon_1 g_orig_hb_skill_icon  = NULL;
static fn_skill_icon_1 g_orig_hts_skill_icon = NULL;
static fn_skill_icon_1 g_orig_tw_skill_icon  = NULL;
static fn_skill_icon_1 g_orig_ndw_skill_icon = NULL;

static int32_t nd_skill_icon_fallback_id(int32_t id) {
  switch (id) {
    case 9000: return 8163; /* Thần Long Chân Khí — Qilin ascension buff */
    case 9002: return 8141; /* Hấp Huyết — blood lifesteal buff */
    case 9003: return 6154; /* Quỷ Hồn Ma Khí — dark shadow crit/def buff */
    case 9004: return 6152; /* Vô Tình Ma Đao — tiger physical finisher */
    case 9006: return 6156; /* Huyết Ma Bạo Viêm Chưởng — tiger ranged qi */
    case 9009: return 6151; /* Huyết Lôi Phản Thiên — blood AOE storm */
    case 9011: return 6137; /* Tử Linh Diệt Trảm — Qilin shadow slash */
    default:   return 0;
  }
}

static void *hk_mh_skill_icon(int32_t id, void *mi) {
  void *aw = nd_awaken_get_skill_sprite(id);
  if (aw) return aw;
  void *sp = g_orig_mh_skill_icon ? g_orig_mh_skill_icon(id, mi) : NULL;
  if (!sp) {
    int32_t fb = nd_skill_icon_fallback_id(id);
    if (fb && g_orig_mh_skill_icon) sp = g_orig_mh_skill_icon(fb, mi);
  }
  return sp;
}

static void *hk_gw_skill_icon(int32_t id, void *mi) {
  void *aw = nd_awaken_get_skill_sprite(id);
  if (aw) return aw;
  void *sp = g_orig_gw_skill_icon ? g_orig_gw_skill_icon(id, mi) : NULL;
  if (!sp) {
    int32_t fb = nd_skill_icon_fallback_id(id);
    if (fb && g_orig_gw_skill_icon) sp = g_orig_gw_skill_icon(fb, mi);
  }
  return sp;
}

static void *hk_hb_skill_icon(int32_t id, void *mi) {
  void *aw = nd_awaken_get_skill_sprite(id);
  if (aw) return aw;
  void *sp = g_orig_hb_skill_icon ? g_orig_hb_skill_icon(id, mi) : NULL;
  if (!sp) {
    int32_t fb = nd_skill_icon_fallback_id(id);
    if (fb && g_orig_hb_skill_icon) sp = g_orig_hb_skill_icon(fb, mi);
  }
  return sp;
}

static void *hk_hts_skill_icon(int32_t id, void *mi) {
  void *aw = nd_awaken_get_skill_sprite(id);
  if (aw) return aw;
  void *sp = g_orig_hts_skill_icon ? g_orig_hts_skill_icon(id, mi) : NULL;
  if (!sp) {
    int32_t fb = nd_skill_icon_fallback_id(id);
    if (fb && g_orig_hts_skill_icon) sp = g_orig_hts_skill_icon(fb, mi);
  }
  return sp;
}

static void *hk_tw_skill_icon(int32_t id, void *mi) {
  void *aw = nd_awaken_get_skill_sprite(id);
  if (aw) return aw;
  void *sp = g_orig_tw_skill_icon ? g_orig_tw_skill_icon(id, mi) : NULL;
  if (!sp) {
    int32_t fb = nd_skill_icon_fallback_id(id);
    if (fb && g_orig_tw_skill_icon) sp = g_orig_tw_skill_icon(fb, mi);
  }
  return sp;
}

static void *hk_ndw_skill_icon(int32_t id, void *mi) {
  void *aw = nd_awaken_get_skill_sprite(id);
  if (aw) return aw;
  void *sp = g_orig_ndw_skill_icon ? g_orig_ndw_skill_icon(id, mi) : NULL;
  if (!sp) {
    int32_t fb = nd_skill_icon_fallback_id(id);
    if (fb && g_orig_ndw_skill_icon) sp = g_orig_ndw_skill_icon(fb, mi);
  }
  return sp;
}

/* Authentic PC Dark Soul / Eclipse Weapon Icons (Weapon:6121..6140 -> NDAW01 keys 1006121..1006140) */
typedef void *(*fn_item_icons_get)(void *self, void *cat, int32_t id, uint8_t female, void *mi);
static fn_item_icons_get g_orig_item_icons_get = NULL;
static void *hk_item_icons_get(void *self, void *cat, int32_t id, uint8_t female, void *mi) {
  if (cat && id >= 6121 && id <= 6140) {
    char cbuf[24];
    cbuf[0] = '\0';
    il2cpp_str_to_utf8(cat, cbuf, sizeof(cbuf));
    if (strcmp(cbuf, "Weapon") == 0) {
      void *sp = nd_awaken_get_skill_sprite(1000000 + id);
      if (sp) return sp;
    }
  }
  return g_orig_item_icons_get ? g_orig_item_icons_get(self, cat, id, female, mi) : NULL;
}

/* Fix 2: BloodPointHud */
static fn_i32_0_s        g_fn_bp_get_points    = NULL;
static fn_v_i32_s        g_fn_bp_set_points    = NULL;
static fn_v_u8_i16_u8    g_fn_bp_on_server     = NULL;
static fn_v_pu8          g_fn_bp_set_full      = NULL;
static fn_v_pu8          g_fn_bp_pop           = NULL;
static fn_p_pp           g_orig_save_capture   = NULL;
static fn_v_p            g_orig_save_apply_gl  = NULL;
static fn_u8_u8i32i32i32p g_orig_zone_npc_svc  = NULL;
static uintptr_t         g_fn_refine_is_pearl_va = 0;

/* Fix 3: Fury */
static fn_f32_0_s       g_fn_fury_get_val    = NULL;
static fn_i32_0_s       g_fn_fury_get_mode   = NULL;
static fn_v_i32_i32_i32 g_fn_fury_apply      = NULL;
static fn_v_f32         g_orig_fury_tick     = NULL;
static fn_v_p           g_fn_gs_ui           = NULL;
static float            g_fury_sfx_accum     = 0.0f;
static fn_cb_apply_dmg  g_orig_cb_apply_dmg  = NULL;
static size_t           g_cs_off_fury_dmg    = 0;
static size_t           g_cs_off_fury_rate   = 0;
static size_t           g_cs_off_fury_def    = 0;
static size_t           g_cs_off_fury_avoid  = 0;
static size_t           g_cs_off_level       = 0;
static size_t           g_cs_off_class_id    = 16;
static size_t           g_cs_off_grade       = 500;
static volatile int32_t g_fury_saved_val     = 0;
static volatile int32_t g_fury_saved_mode    = 0;
static volatile int32_t g_fury_load_pending  = 0;
static volatile int32_t g_fury_load_val      = 0;
static volatile int32_t g_fury_load_mode     = 0;
static int32_t          g_fury_last_autosave_v = -1;
static int32_t          g_fury_last_autosave_m = -1;

/* Fix 4 & 5: HoaHauDan, ChangeTickets, RenameCard */
typedef int32_t (*fn_i32_i32_s)(int32_t a, void *mi);
typedef int32_t (*fn_se_atk_cnt)(uint8_t hit, int32_t charLevel, int32_t mobLevel,
                                 int32_t casterHp, int32_t casterMaxHp, void *mi);
typedef void    (*fn_v_ppp_mi)(void *a, void *b, void *c, void *mi);
typedef void    (*fn_v_ppi32_mi)(void *a, void *b, int32_t c, void *mi);
typedef void   *(*fn_sr_fire_phase_events)(void *sr, void *sb, int32_t phaseIdx,
                                           uint8_t lastPhase, float phaseSec, void *mi);
typedef void    (*fn_anim_set_speed)(void *anim, float speed, void *mi);
typedef void    (*fn_tr_set_pos)(void *tr, NdV3 pos, void *mi);

static fn_skill_exp_add        g_fn_skill_exp_add     = NULL;
static fn_v_ppp_mi             g_orig_vk_tick         = NULL;
static fn_v_ppi32_mi           g_orig_spawn_fx        = NULL;
static fn_sr_fire_phase_events g_orig_fire_phase_ev   = NULL;
static fn_anim_set_speed       g_fn_anim_set_speed    = NULL;
static fn_tr_set_pos           g_fn_tr_set_pos        = NULL;

/* Direct replacement for SkillExp.AttackCount (0x210b11c has PC-rel b.gt at +8).
   Exact original math formula without the charLevel - mobLevel > 6 -> -1 cutoff. */
static int32_t hk_se_attack_count(uint8_t hit, int32_t charLevel, int32_t mobLevel,
                                  int32_t casterHp, int32_t casterMaxHp, void *mi) {
  (void)mi;
  int32_t d = mobLevel - charLevel;
  int32_t base = (d >= 7) ? 2 : ((d >= -4) ? 1 : 0);
  int32_t low = 0;
  if (casterMaxHp >= 1) {
    int32_t pct = (int32_t)(((int64_t)casterHp * 100) / casterMaxHp);
    if (pct < 10) low = 2;
    else if (pct < 20) low = 1;
  }
  int32_t res = base + low + (hit ? 1 : 0);
  if (hit && res < 1) res = 1;
  return res;
}

/* SkillRuntime.VanKhiTick (0x20ee298): award Skill EXP on every Vận Khí tick (all 6 clans). */
static void hk_sr_vankhi_tick(void *sr, void *sb, void *twin, void *mi) {
  if (g_orig_vk_tick) g_orig_vk_tick(sr, sb, twin, mi);
  if (!sr || !sb || !g_fn_skill_exp_add) return;
  int32_t sid = *(int32_t *)((uint8_t *)sb + 80);
  void *vn    = *(void **)((uint8_t *)sb + 48);
  void *cb    = *(void **)((uint8_t *)sr + 576);
  if (sid <= 0 || !cb) return;
  void *stats = *(void **)((uint8_t *)cb + 56);
  int32_t charLv = stats ? *(int32_t *)((uint8_t *)stats + 20) : 1;
  int32_t hp     = *(int32_t *)((uint8_t *)cb + 72);
  if (hp > 0) g_fn_skill_exp_add(sid, 3, charLv, hp, vn, NULL);
}

/* SkillRuntime.SpawnMotionFx (0x20eb1f4): place FX_18112 dead-center on CurrentTarget. */
static void hk_sr_spawn_motion_fx(void *sr, void *sb, int32_t eid, void *mi) {
  if (g_orig_spawn_fx) g_orig_spawn_fx(sr, sb, eid, mi);
  if (eid != 18112 || !sr || !g_fn_comp_get_tr || !g_fn_tr_get_pos || !g_fn_tr_set_pos) return;
  void *list = *(void **)((uint8_t *)sr + 456);
  if (!list) return;
  int32_t sz = *(int32_t *)((uint8_t *)list + 24);
  void *items = *(void **)((uint8_t *)list + 16);
  if (sz <= 0 || !items) return;
  void *comp = *(void **)((uint8_t *)items + 32 + (size_t)(sz - 1) * 8);
  if (!comp) return;
  if (*(int32_t *)((uint8_t *)comp + 40) != 18112) return;
  if (g_fn_obj_alive && !g_fn_obj_alive(comp, NULL)) return;
  void *tgt = (g_sr_off_cur_target > 0) ? *(void **)((uint8_t *)sr + g_sr_off_cur_target) : NULL;
  if (!tgt) return;
  if (g_fn_obj_alive && !g_fn_obj_alive(tgt, NULL)) return;
  void *tgt_tr = g_fn_comp_get_tr(tgt, NULL);
  void *fx_tr  = g_fn_comp_get_tr(comp, NULL);
  if (!tgt_tr || !fx_tr) return;
  if (g_fn_obj_alive && (!g_fn_obj_alive(tgt_tr, NULL) || !g_fn_obj_alive(fx_tr, NULL))) return;
  NdV3 tpos = g_fn_tr_get_pos(tgt_tr, NULL);
  g_fn_tr_set_pos(fx_tr, tpos, NULL);
}

/* SkillRuntime.FirePhaseEvents (RVA 0x20e8ab8): speed up Dark Soul 707..716 combos (1.6x). */
static void *hk_sr_fire_phase_events(void *sr, void *sb, int32_t phaseIdx,
                                     uint8_t lastPhase, float phaseSec, void *mi) {
  if (sr && sb) {
    int32_t sid = *(int32_t *)((uint8_t *)sb + 80);
    if (sid >= 707 && sid <= 716) {
      const float ds_spd = 1.6f;
      void *anim = *(void **)((uint8_t *)sr + 568);
      if (anim && g_fn_anim_set_speed && (!g_fn_obj_alive || g_fn_obj_alive(anim, NULL))) {
        g_fn_anim_set_speed(anim, ds_spd, NULL);
      }
      *(float *)((uint8_t *)sr + 380) /= ds_spd;
      phaseSec /= ds_spd;
    }
  }
  return g_orig_fire_phase_ev
      ? g_orig_fire_phase_ev(sr, sb, phaseIdx, lastPhase, phaseSec, mi)
      : NULL;
}
static fn_i32_i32_s     g_fn_hhd_of            = NULL;
static fn_hhd_res       g_fn_hhd_result        = NULL;
static fn_str_i32       g_fn_ct_sect_name      = NULL;
static fn_ct_res        g_fn_ct_result         = NULL;
static fn_v_u8_s        g_fn_prof_set_female   = NULL;
static fn_v_i32_s       g_fn_prof_set_clan     = NULL;
static fn_v_p           g_fn_prof_set_clanname = NULL;
static fn_v_p           g_fn_prof_set_charname = NULL;
static fn_v_pu8_s       g_fn_gender_apply      = NULL;
static fn_v_pi          g_fn_cs_set_class      = NULL;
static fn_v_p           g_fn_pi_apply_stats    = NULL;
static fn_v_0           g_fn_npc_forget_all    = NULL;
static fn_rc_is         g_fn_rc_is             = NULL;
static fn_p_p           g_fn_rc_esc            = NULL;

/* Fix 6: RefineSystem.Restore / TryPearl */
static fn_u8_p          g_fn_refine_is_pearl   = NULL;
static fn_refine_restore g_fn_refine_restore   = NULL;

static void *nd_get_local_player_combatant(void) {
  void *go = NULL;
  if (g_fn_go_find_tag && g_il2cpp.string_new)
    go = g_fn_go_find_tag(g_il2cpp.string_new("Player"), NULL);
  if (go && g_fn_go_get_comp && g_cb_type_obj) {
    void *cb = g_fn_go_get_comp(go, g_cb_type_obj, NULL);
    if (cb) {
      g_cached_player_cb = cb;
      return cb;
    }
  }
  return g_cached_player_cb;
}

static void *nd_get_bag_item_at(void *pi, int32_t slot) {
  if (!pi || slot < 0 || !g_fn_pi_get_bag || g_inv_off_slots == 0) return NULL;
  void *bag = g_fn_pi_get_bag(pi, NULL);
  if (!bag) return NULL;
  void *arr = *(void **)((uint8_t *)bag + g_inv_off_slots);
  if (!arr) return NULL;
  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)arr + 24);
  if ((uintptr_t)slot >= arr_len) return NULL;
  void **elems = (void **)((uint8_t *)arr + 32);
  return elems[slot];
}

static int patch_bl_return_true(uintptr_t fn_addr, uintptr_t target_bl, size_t max_insns, const char *label) {
  if (!fn_addr || !target_bl) return 0;
  int count = 0;
  for (size_t i = 0; i < max_insns; i++) {
    uint32_t insn = *(const uint32_t *)(fn_addr + i * 4);
    uintptr_t target = 0;
    if (decode_arm64_bl_target(fn_addr + i * 4, insn, &target) && target == target_bl) {
      uint32_t mov1 = 0x52800020u; /* mov w0, #1 */
      if (so_patch_code((void *)(fn_addr + i * 4), &mov1, 4) == 0) {
        count++;
        LOGI("il2cpp", "Patched %s +0x%zx (BL->MOV W0,#1)", label, i * 4);
      }
    }
  }
  return count;
}

static int patch_blood_point_refresh(void *acs_img) {
  uintptr_t fn_ref = resolve_method_ptr(acs_img, "NineD.UI9D", "BloodPointHud", "Refresh", 0);
  uintptr_t fn_onl = resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "get_Online", 0);
  if (!fn_ref || !fn_onl) return 0;
  int patched = 0;
  for (size_t i = 4; i < 256; i++) {
    uintptr_t bl_pc = fn_ref + i * 4;
    uintptr_t target = 0;
    if (!decode_arm64_bl_target(bl_pc, *(const uint32_t *)bl_pc, &target) || target != fn_onl)
      continue;
    uint32_t insn_cbz = *(const uint32_t *)(bl_pc - 8);
    uint32_t insn_tbz = *(const uint32_t *)(bl_pc + 4);
    if ((insn_cbz & 0xFF00001Fu) != 0xB4000000u || (insn_tbz & 0xFFF8001Fu) != 0x36000000u)
      continue;
    /* Find preceding tbz w0, #0 after Object.op_Implicit */
    for (size_t k = 3; k <= 36 && k <= i; k++) {
      uintptr_t prev_pc = bl_pc - k * 4;
      uint32_t prev_insn = *(const uint32_t *)prev_pc;
      if ((prev_insn & 0xFFF8001Fu) == 0x36000000u) {
        uint32_t nop = 0xD503201Fu;
        if (so_patch_code((void *)prev_pc, &nop, 4) == 0) patched++;
        break;
      }
    }
    /* Jump cbz x0 straight over cbz/mov/bl get_Online/tbz to bl_pc + 8 */
    uint32_t b_skip = 0x14000004u;
    if (so_patch_code((void *)(bl_pc - 8), &b_skip, 4) == 0) patched++;
    LOGI("il2cpp", "BloodPointHud.Refresh offline ungate patched (%d/2 @ +0x%zx)", patched, i * 4);
    break;
  }
  return patched;
}

static void *nd_resolve_item_cat_from_is_pearl(void) {
  if (g_fn_refine_is_pearl && g_fn_refine_is_pearl_va) {
    g_fn_refine_is_pearl(NULL, NULL);
    const uint32_t *insns = (const uint32_t *)g_fn_refine_is_pearl_va;
    int seen_init_adrp = 0;
    for (int i = 0; i < 48; i++) {
      uint32_t i0 = insns[i];
      if ((i0 & 0x9F000000u) != 0x90000000u) continue;
      if ((i0 & 0x1Fu) == 20) continue; /* adrp x20, static flag */
      if (!seen_init_adrp) { seen_init_adrp = 1; continue; }
      uint32_t i1 = insns[i + 1];
      uint32_t i2 = insns[i + 2];
      uint32_t rd = i0 & 0x1Fu;
      /* Look for ldr xR, [xR, #imm] followed soon by ldr x1, [xR] */
      uintptr_t page = (((uintptr_t)&insns[i]) & ~0xFFFull);
      int64_t immlo = (i0 >> 29) & 3;
      int64_t immhi = (i0 >> 5) & 0x7FFFF;
      int64_t imm = (immhi << 2) | immlo;
      if (imm & 0x100000) imm |= ~0x1FFFFFull;
      uintptr_t addr = page + (uintptr_t)(imm << 12);
      for (int j = 1; j <= 3; j++) {
        uint32_t cand = insns[i + j];
        if ((cand & 0xFFC003E0u) == (0xF9400000u | (rd << 5)) && (cand & 0x1Fu) == rd) {
          uint32_t imm12 = ((cand >> 10) & 0xFFFu) * 8u;
          void **slot_ptr = *(void ***)(addr + imm12);
          void *str_obj = slot_ptr ? *slot_ptr : NULL;
          if (str_obj) return str_obj;
        }
      }
      (void)i1; (void)i2;
    }
  }
  return g_il2cpp.string_new ? g_il2cpp.string_new("Material") : NULL;
}

static int32_t nd_bp_get_cap(void) {
  int32_t cap = 999;
  if (g_acs_img_cached &&
      get_static_raw(g_acs_img_cached, "NineD.UI9D", "BloodPointHud", "Cap", &cap) &&
      cap > 0 && cap <= 9999)
    return cap;
  return 999;
}

static void *hk_save_capture(void *player, void *rec, void *mi) {
  void *save = g_orig_save_capture ? g_orig_save_capture(player, rec, mi) : NULL;
  if (save && g_fn_bp_get_points) {
    int32_t pts = g_fn_bp_get_points(NULL);
    int32_t cap = nd_bp_get_cap();
    if (pts < 0) pts = 0;
    if (pts > cap) pts = cap;
    obj_set_i32(save, "bloodPoint", pts);
  }
  return save;
}

static void hk_save_apply_global(void *save, void *mi) {
  if (g_orig_save_apply_gl)
    g_orig_save_apply_gl(save, mi);
  if (save && g_fn_bp_set_points) {
    int32_t pts = obj_get_i32(save, "bloodPoint", 0);
    int32_t cap = nd_bp_get_cap();
    if (pts < 0) pts = 0;
    if (pts > cap) pts = cap;
    g_fn_bp_set_points(pts, NULL);
    void *hud = NULL;
    if (g_acs_img_cached &&
        get_static_raw(g_acs_img_cached, "NineD.UI9D", "BloodPointHud", "_i", &hud) && hud) {
      if (g_fn_bp_set_full) g_fn_bp_set_full(hud, (pts >= cap) ? 1u : 0u, NULL);
      if (g_fn_bp_pop) g_fn_bp_pop(hud, 0u, NULL);
    }
  }
}

static void nd_bp_on_mob_kill(void) {
  if (!g_fn_bp_get_points || !g_fn_bp_on_server) return;
  int32_t cap = nd_bp_get_cap();
  int32_t pts = g_fn_bp_get_points(NULL);
  if (pts < 0) pts = 0;
  if (pts < cap) {
    pts++;
    g_fn_bp_on_server(0, (int16_t)pts, 0, NULL);
  }
}

static uint8_t hk_zone_npc_service(uint8_t role, int32_t npcUid, int32_t index,
                                   int32_t price, void *done, void *mi) {
  if (role == 201) {
    int32_t pts = g_fn_bp_get_points ? g_fn_bp_get_points(NULL) : 0;
    int32_t cap = nd_bp_get_cap();
    if (pts < cap) {
      if (g_fn_bp_on_server) g_fn_bp_on_server(4, 0, 1, NULL);
      return 1;
    }
    void *bag = nd_get_local_player_bag();
    if (!bag || !g_fn_inv_free || !g_fn_inv_add5 || g_fn_inv_free(bag, NULL) < 1) {
      if (g_fn_bp_on_server) g_fn_bp_on_server(4, 0, 0, NULL);
      return 1;
    }
    void *cat = nd_resolve_item_cat_from_is_pearl();
    g_fn_inv_add5(bag, cat, 19, 1, 0, 0, NULL);
    if (g_fn_bp_on_server) g_fn_bp_on_server(3, 0, 0, NULL);
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    LOGI("il2cpp", "BloodPointHud exchanged %d/%d -> item id=19", pts, cap);
    return 1;
  }
  return g_orig_zone_npc_svc ? g_orig_zone_npc_svc(role, npcUid, index, price, done, mi) : 0;
}

static void nd_apply_fury_stats_to_player(int burst_on) {
  void *cb = nd_get_local_player_combatant();
  if (!cb || !g_fn_cb_get_stats) return;
  void *st = g_fn_cb_get_stats(cb, NULL);
  if (!st) return;
  if (g_cs_off_fury_dmg)   *(int32_t *)((uint8_t *)st + g_cs_off_fury_dmg)   = burst_on ? 30 : 0;
  if (g_cs_off_fury_rate)  *(int32_t *)((uint8_t *)st + g_cs_off_fury_rate)  = burst_on ? 15 : 0;
  if (g_cs_off_fury_def)   *(int32_t *)((uint8_t *)st + g_cs_off_fury_def)   = burst_on ? 15 : 0;
  if (g_cs_off_fury_avoid) *(int32_t *)((uint8_t *)st + g_cs_off_fury_avoid) = burst_on ? 10 : 0;
}

static void nd_add_fury_offline(float delta) {
  if (!g_fn_fury_get_val || !g_fn_fury_get_mode || !g_fn_fury_apply || delta <= 0.0f)
    return;
  int32_t mode = g_fn_fury_get_mode(NULL);
  if (mode != 0) return;
  float val = g_fn_fury_get_val(NULL);
  if (val < 0.0f) val = 0.0f;
  val += delta;
  if (val > 10000.0f) val = 10000.0f;
  int32_t new_mode = (val >= 10000.0f) ? 1 : 0;
  g_fn_fury_apply((int32_t)val, new_mode, 0, NULL);
  __atomic_store_n(&g_fury_saved_val, (int32_t)val, __ATOMIC_RELEASE);
  __atomic_store_n(&g_fury_saved_mode, new_mode, __ATOMIC_RELEASE);
}

void nd_il2cpp_get_fury_save(int32_t *out_val, int32_t *out_mode) {
  int32_t v = __atomic_load_n(&g_fury_saved_val, __ATOMIC_ACQUIRE);
  int32_t m = __atomic_load_n(&g_fury_saved_mode, __ATOMIC_ACQUIRE);
  if (v < 0) v = 0;
  if (v > 10000) v = 10000;
  if (m < 0 || m > 2 || v <= 0) m = 0;
  if (out_val) *out_val = v;
  if (out_mode) *out_mode = m;
}

void nd_il2cpp_set_loaded_fury(int32_t val, int32_t mode) {
  if (val < 0) val = 0;
  if (val > 10000) val = 10000;
  if (mode < 0 || mode > 2 || val <= 0) mode = 0;
  __atomic_store_n(&g_fury_load_val, val, __ATOMIC_RELEASE);
  __atomic_store_n(&g_fury_load_mode, mode, __ATOMIC_RELEASE);
  __atomic_store_n(&g_fury_saved_val, val, __ATOMIC_RELEASE);
  __atomic_store_n(&g_fury_saved_mode, mode, __ATOMIC_RELEASE);
  __atomic_store_n(&g_fury_load_pending, 1, __ATOMIC_RELEASE);
  g_fury_last_autosave_v = val;
  g_fury_last_autosave_m = mode;
}

static void nd_fury_on_mob_kill(void *killer) {
  if (!killer || !g_fn_cb_is_mob) return;
  if (!g_fn_cb_is_mob(killer, NULL)) {
    g_cached_player_cb = killer;
    nd_add_fury_offline(80.0f);
    nd_pet_on_mob_kill();
  }
}

static void hk_combatant_apply_damage(void *self, void *result, void *source, void *mi) {
  uint8_t mod_res[0x44];
  void *use_res = result;
  if (self && result && source && g_fn_cb_is_mob && !g_fn_cb_is_mob(self, NULL) && g_fn_cb_is_mob(source, NULL)) {
    float dr = nd_pet_get_dmg_reduce();
    if (dr > 0.0f) {
      memcpy(mod_res, result, sizeof(mod_res));
      int32_t *amt = (int32_t *)mod_res;
      if (*amt > 1) {
        int32_t red = (int32_t)((float)(*amt) * (1.0f - dr));
        *amt = (red < 1) ? 1 : red;
      }
      use_res = mod_res;
    }
  }
  if (g_orig_cb_apply_dmg)
    g_orig_cb_apply_dmg(self, use_res, source, mi);
  if (!self || !source || !g_fn_cb_is_mob) return;
  uint8_t self_mob = g_fn_cb_is_mob(self, NULL);
  uint8_t src_mob  = g_fn_cb_is_mob(source, NULL);
  if (self_mob && !src_mob) {
    g_cached_player_cb = source;
    nd_add_fury_offline(25.0f);
  } else if (!self_mob && src_mob) {
    g_cached_player_cb = self;
    nd_add_fury_offline(20.0f);
  }
}

static void hk_fury_request_burst(void *mi) {
  (void)mi;
  if (!g_fn_fury_get_mode || !g_fn_fury_apply) return;
  if (g_fn_fury_get_mode(NULL) == 1) {
    g_fury_sfx_accum = 0.0f;
    g_fn_fury_apply(10000, 2, 50000, NULL);
    nd_apply_fury_stats_to_player(1);
    __atomic_store_n(&g_fury_saved_val, 10000, __ATOMIC_RELEASE);
    __atomic_store_n(&g_fury_saved_mode, 2, __ATOMIC_RELEASE);
    g_fury_last_autosave_v = 10000;
    g_fury_last_autosave_m = 2;
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    LOGI("il2cpp", "Offline Fury Mode 2 burst activated (10000 -> 0 in 50s)");
  } else if (g_fn_gm_sys && g_fn_orig_ui_eod) {
    void *msg = g_fn_orig_ui_eod(3694, NULL);
    if (msg) g_fn_gm_sys(msg, NULL);
  }
}

static void hk_fury_tick(float dt, void *mi) {
  if (__atomic_load_n(&g_fury_load_pending, __ATOMIC_ACQUIRE) &&
      g_fn_fury_apply && nd_get_local_player_combatant() != NULL) {
    __atomic_store_n(&g_fury_load_pending, 0, __ATOMIC_RELEASE);
    int32_t lval  = __atomic_load_n(&g_fury_load_val, __ATOMIC_ACQUIRE);
    int32_t lmode = __atomic_load_n(&g_fury_load_mode, __ATOMIC_ACQUIRE);
    if (lval < 0) lval = 0;
    if (lval > 10000) lval = 10000;
    if (lmode < 0 || lmode > 2 || lval <= 0) lmode = 0;
    int32_t ms_left = (lmode == 1) ? (lval * 20) : (lmode == 2) ? (lval * 5) : 0;
    g_fn_fury_apply(lval, lmode, ms_left, NULL);
    nd_apply_fury_stats_to_player(lmode == 2 ? 1 : 0);
    __atomic_store_n(&g_fury_saved_val, lval, __ATOMIC_RELEASE);
    __atomic_store_n(&g_fury_saved_mode, lmode, __ATOMIC_RELEASE);
    g_fury_last_autosave_v = lval;
    g_fury_last_autosave_m = lmode;
    g_fury_sfx_accum = 0.0f;
    LOGI("il2cpp", "Restored Fury from save: val=%d mode=%d ms=%d", lval, lmode, ms_left);
  }
  int32_t prev_mode = g_fn_fury_get_mode ? g_fn_fury_get_mode(NULL) : 0;
  if (g_orig_fury_tick)
    g_orig_fury_tick(dt, mi);
  int32_t cur_mode = g_fn_fury_get_mode ? g_fn_fury_get_mode(NULL) : 0;
  float   cur_val  = g_fn_fury_get_val  ? g_fn_fury_get_val(NULL)  : 0.0f;
  if (prev_mode != 0 && cur_val <= 0.0f && g_fn_fury_apply) {
    g_fury_sfx_accum = 0.0f;
    g_fn_fury_apply(0, 0, 0, NULL);
    if (prev_mode == 2) nd_apply_fury_stats_to_player(0);
    cur_mode = 0;
    cur_val = 0.0f;
  } else if (cur_mode == 2 && cur_val > 0.0f) {
    if (prev_mode != 2) {
      g_fury_sfx_accum = 0.0f;
      nd_apply_fury_stats_to_player(1);
    }
    if (dt > 0.0f && dt < 1.0f) {
      g_fury_sfx_accum += dt;
      if (g_fury_sfx_accum >= 12.4f) {
        g_fury_sfx_accum -= 12.4f;
        if (cur_val > 2400.0f && g_fn_gs_ui && g_il2cpp.string_new) {
          void *wav = g_il2cpp.string_new("AngerFire01.wav");
          if (wav) g_fn_gs_ui(wav, NULL);
        }
      }
    }
  } else {
    g_fury_sfx_accum = 0.0f;
  }
  if (nd_get_local_player_combatant() != NULL) {
    int32_t iv = (int32_t)(cur_val + 0.5f);
    if (iv < 0) iv = 0;
    if (iv > 10000) iv = 10000;
    int32_t cm = (cur_mode >= 0 && cur_mode <= 2 && iv > 0) ? cur_mode : 0;
    __atomic_store_n(&g_fury_saved_val, iv, __ATOMIC_RELEASE);
    __atomic_store_n(&g_fury_saved_mode, cm, __ATOMIC_RELEASE);
    if (g_fury_last_autosave_m != cm ||
        iv - g_fury_last_autosave_v >= 250 ||
        g_fury_last_autosave_v - iv >= 250) {
      g_fury_last_autosave_v = iv;
      g_fury_last_autosave_m = cm;
      if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    }
  }
}

static uint8_t hk_zone_send_progress(uint8_t action, int32_t value, int32_t count, void *mi) {
  (void)mi;
  if (action == 14) {
    int32_t skill_id = value;
    int32_t bag_slot = (count & 0xFF) - 1;
    int32_t qty = (count >> 8);
    if (qty <= 0) qty = 1;
    void *pi = nd_get_local_player_items();
    void *bag = (pi && g_fn_pi_get_bag) ? g_fn_pi_get_bag(pi, NULL) : NULL;
    void *bi = nd_get_bag_item_at(pi, bag_slot);
    if (!bag || !bi || !g_fn_hhd_of || !g_fn_skill_exp_add || !g_fn_inv_remove)
      return 1;
    int32_t item_id = obj_get_i32(bi, "id", 0);
    int32_t item_qty = obj_get_i32(bi, "qty", 0);
    int32_t hh = g_fn_hhd_of(item_id, NULL);
    if (hh <= 0 || item_qty < qty) {
      if (g_fn_hhd_result && g_fn_gm_sys) {
        void *err = g_fn_hhd_result(1, skill_id, NULL, NULL);
        if (err) g_fn_gm_sys(err, NULL);
      }
      return 1;
    }
    int32_t char_lv = 1;
    int32_t caster_hp = 100;
    void *cb = nd_get_local_player_combatant();
    if (cb) {
      if (g_fn_cb_get_hp) caster_hp = g_fn_cb_get_hp(cb, NULL);
      if (g_fn_cb_get_stats && g_cs_off_level) {
        void *st = g_fn_cb_get_stats(cb, NULL);
        if (st) char_lv = *(const int32_t *)((const uint8_t *)st + g_cs_off_level);
      }
    }
    if (char_lv <= 0) char_lv = 1;
    int64_t total_add = (int64_t)hh * (int64_t)qty;
    if (total_add > 0x7FFFFFFF) total_add = 0x7FFFFFFF;
    g_fn_inv_remove(bag, bag_slot, qty, NULL);
    void *sname = g_fn_gw_skill_name ? g_fn_gw_skill_name(skill_id, NULL) : NULL;
    g_fn_skill_exp_add(skill_id, (int32_t)total_add, char_lv, caster_hp, sname, NULL);
    if (g_fn_hhd_result && g_fn_gm_sys) {
      void *msg = g_fn_hhd_result(0, skill_id, NULL, NULL);
      if (msg) g_fn_gm_sys(msg, NULL);
    }
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    LOGI("il2cpp", "Offline HoaHauDan poured +%lld onto skill=%d (qty=%d slot=%d)",
         (long long)total_add, skill_id, qty, bag_slot);
    return 1;
  }

  if (action == 12 || action == 9 || action == 8) {
    int32_t bag_slot = count - 1;
    void *pi = nd_get_local_player_items();
    void *bag = (pi && g_fn_pi_get_bag) ? g_fn_pi_get_bag(pi, NULL) : NULL;
    void *bi = nd_get_bag_item_at(pi, bag_slot);
    if (!bag || !bi || !g_fn_inv_remove) return 1;
    g_fn_inv_remove(bag, bag_slot, 1, NULL);

    if (action == 12) {
      uint8_t new_female = (value & 1) ? 1u : 0u;
      if (g_fn_prof_set_female) g_fn_prof_set_female(new_female, NULL);
      if (g_fn_go_find_tag && g_il2cpp.string_new && g_fn_gender_apply) {
        void *pgo = g_fn_go_find_tag(g_il2cpp.string_new("Player"), NULL);
        if (pgo) g_fn_gender_apply(pgo, new_female, NULL);
      }
      if (g_fn_ct_result && g_fn_gm_sys) {
        void *msg = g_fn_ct_result(12, 0, 0, value, NULL);
        if (msg) g_fn_gm_sys(msg, NULL);
      }
      LOGI("il2cpp", "Offline ChangeGender applied: female=%u", (unsigned)new_female);
    } else if (action == 9) {
      int32_t new_cls = value & 0xFF;
      void *cb = nd_get_local_player_combatant();
      void *st = (cb && g_fn_cb_get_stats) ? g_fn_cb_get_stats(cb, NULL) : NULL;
      if (st && g_fn_cs_set_class) g_fn_cs_set_class(st, new_cls, NULL);
      if (pi && g_fn_pi_apply_stats) g_fn_pi_apply_stats(pi, NULL);
      if (g_fn_ct_result && g_fn_gm_sys) {
        void *msg = g_fn_ct_result(9, 0, 0, value, NULL);
        if (msg) g_fn_gm_sys(msg, NULL);
      }
      LOGI("il2cpp", "Offline ChangeRole applied: cls=%d", new_cls);
    } else {
      int32_t new_clan = value & 0xFF;
      int32_t new_cls  = (value >> 8) & 0xFF;
      if (g_fn_prof_set_clan) g_fn_prof_set_clan(new_clan, NULL);
      if (g_fn_ct_sect_name && g_fn_prof_set_clanname) {
        void *sname = g_fn_ct_sect_name(new_clan, NULL);
        if (sname) g_fn_prof_set_clanname(sname, NULL);
      }
      void *cb = nd_get_local_player_combatant();
      void *st = (cb && g_fn_cb_get_stats) ? g_fn_cb_get_stats(cb, NULL) : NULL;
      if (st && g_fn_cs_set_class) g_fn_cs_set_class(st, new_cls, NULL);
      if (pi && g_fn_pi_apply_stats) g_fn_pi_apply_stats(pi, NULL);
      if (g_fn_npc_forget_all) g_fn_npc_forget_all(NULL);
      if (g_fn_ct_result) {
        void *msg = g_fn_ct_result(8, 0, 0, value, NULL);
        if (msg) {
          if (g_fn_gm_sys) g_fn_gm_sys(msg, NULL);
          if (g_fn_mbox_ok) g_fn_mbox_ok(msg, NULL, NULL);
        }
      }
      LOGI("il2cpp", "Offline ChangeSect applied: clan=%d cls=%d", new_clan, new_cls);
    }
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    return 1;
  }

  return 0;
}

static uint8_t hk_rename_card_movenext(void *self, void *mi) {
  (void)mi;
  if (!self) return 0;
  int32_t state = *(const int32_t *)((const uint8_t *)self + 16);
  if (state != 0) return 0;
  *(int32_t *)((uint8_t *)self + 16) = -1;

  int32_t bag_slot = *(const int32_t *)((const uint8_t *)self + 32);
  void *raw_name = *(void *const *)((const uint8_t *)self + 40);
  void *clean_str = (raw_name && g_fn_rc_esc) ? g_fn_rc_esc(raw_name, NULL) : raw_name;
  char utf8[128] = "";
  il2cpp_str_to_utf8(clean_str, utf8, sizeof(utf8));
  int cp = 0;
  for (const unsigned char *p = (const unsigned char *)utf8; *p; p++) {
    if ((*p & 0xC0u) != 0x80u) cp++;
  }
  if (cp < 1 || cp > 12) return 0;

  void *pi = nd_get_local_player_items();
  void *bag = (pi && g_fn_pi_get_bag) ? g_fn_pi_get_bag(pi, NULL) : NULL;
  void *cat = NULL;
  int32_t id = 0;
  if (!bag || !nd_peek_bag_slot(pi, bag_slot, &cat, &id) || !g_fn_inv_remove || !g_fn_prof_set_charname)
    return 0;
  if (g_fn_rc_is ? !g_fn_rc_is(cat, id, NULL) : (id != 9106))
    return 0;

  g_fn_inv_remove(bag, bag_slot, 1, NULL);
  g_fn_prof_set_charname(clean_str, NULL);
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);

  if (g_il2cpp.string_new) {
    char ok_buf[192];
    snprintf(ok_buf, sizeof(ok_buf), "Đã đổi tên nhân vật thành: %s", utf8);
    void *msg = g_il2cpp.string_new(ok_buf);
    if (g_fn_gm_sys) g_fn_gm_sys(msg, NULL);
    if (g_fn_mbox_ok) g_fn_mbox_ok(msg, NULL, NULL);
  }
  LOGI("il2cpp", "Offline RenameCard applied -> '%s' (slot=%d)", utf8, bag_slot);
  return 0;
}

static uint8_t hk_gw_try_pearl(void *self, int32_t slot, void *s, void *mi) {
  (void)self;
  (void)mi;
  if (!s || !g_fn_refine_is_pearl || !g_fn_refine_is_pearl(s, NULL))
    return 0;
  void *pi = nd_get_local_player_items();
  if (!pi || !g_fn_refine_restore) return 1;
  void *lw = NULL;
  if (g_acs_img_cached)
    get_static_raw(g_acs_img_cached, "NineD.Items", "RefineSystem", "LostWeapon", &lw);
  uint8_t cloth = lw ? 0u : 1u;
  void *msg = g_fn_refine_restore(pi, slot, cloth, NULL);
  if (msg && g_fn_gw_msg) g_fn_gw_msg(msg, NULL);
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  LOGI("il2cpp", "Offline RefineSystem.Restore pearl slot=%d cloth=%u", slot, (unsigned)cloth);
  return 1;
}

/* ---- Unlock 8 extra right-hand Accessory slots (slots 25..32) ---- */
typedef int32_t (*fn_i32_p)(void *self, void *mi);
typedef uint8_t (*fn_u8_pi)(void *self, int32_t idx, void *mi);
typedef int32_t (*fn_i32_pi)(void *self, int32_t a, void *mi);
typedef int32_t (*fn_i32_pii)(void *self, int32_t a, int32_t b, void *mi);
typedef void    (*fn_v_pp)(void *self, void *p, void *mi);

static fn_i32_p   g_fn_eq_coat_pockets      = NULL;
static fn_i32_p   g_fn_eq_pants_pockets     = NULL;
static fn_u8_pi   g_fn_eq_has               = NULL;
static fn_i32_p   g_fn_esd_b1               = NULL;
static fn_i32_pi  g_orig_pi_equip_from_bag  = NULL;
static fn_i32_pii g_fn_pi_equip_from_bag_to = NULL;
static fn_v_pp    g_orig_gw_draw_equip      = NULL;
static void      *g_vec2int_cls             = NULL;
static int        g_slot_xy_expanded        = 0;

static uint8_t hk_itemtypes_is_shown(int32_t slot, void *mi) {
  (void)mi;
  return (slot >= 0 && slot < 33 && slot != 8 && slot != 9 && slot != 20) ? 1u : 0u;
}

static uint8_t hk_itemtypes_is_pocket(int32_t slot, void *mi) {
  (void)mi;
  return ((slot >= 12 && slot <= 19) || (slot >= 25 && slot <= 32)) ? 1u : 0u;
}

static uint8_t hk_eq_pocket_open(void *self, int32_t s, void *mi) {
  (void)mi;
  if (!self) return 0u;
  if (s >= 25 && s <= 32) return 1u;
  if (s >= 12 && s <= 15) {
    int32_t cp = g_fn_eq_coat_pockets ? g_fn_eq_coat_pockets(self, NULL) : 0;
    return ((s - 12) < cp) ? 1u : 0u;
  }
  if (s >= 16 && s <= 19) {
    int32_t pp = g_fn_eq_pants_pockets ? g_fn_eq_pants_pockets(self, NULL) : 0;
    return ((s - 16) < pp) ? 1u : 0u;
  }
  return 0u;
}

static uint8_t hk_eq_counts(void *self, int32_t s, void *mi) {
  (void)mi;
  if (!self || s < 0) return 0u;
  if (s >= 25 && s <= 32) return 1u;
  if (s == 8 || s == 9 || s == 11 || s > 19) return 0u;
  if (s >= 12 && s <= 19) return hk_eq_pocket_open(self, s, NULL);
  return 1u;
}

static int32_t hk_pi_equip_from_bag(void *self, int32_t bagSlot, void *mi) {
  if (self && bagSlot >= 0 && g_fn_pi_init && g_fn_pi_equip_from_bag_to &&
      g_fn_eq_has && g_fn_esd_b1) {
    g_fn_pi_init(self, NULL);
    void *bag  = *(void **)((uint8_t *)self + 48);
    void *worn = *(void **)((uint8_t *)self + 56);
    if (bag && worn) {
      void *arr = *(void **)((uint8_t *)bag + 16);
      if (arr && (uint32_t)bagSlot < *(const uint32_t *)((const uint8_t *)arr + 24)) {
        void *it = *(void **)((uint8_t *)arr + 32 + (size_t)bagSlot * 8);
        if (it) {
          void *cat_str = *(void **)((uint8_t *)it + 16);
          char cat[32];
          il2cpp_str_to_utf8(cat_str, cat, sizeof(cat));
          if (strcmp(cat, "Accessory") == 0) {
            int32_t b1 = g_fn_esd_b1(it, NULL);
            if ((b1 & ~1) != 50) {
              int32_t cp = g_fn_eq_coat_pockets ? g_fn_eq_coat_pockets(worn, NULL) : 0;
              int32_t pp = g_fn_eq_pants_pockets ? g_fn_eq_pants_pockets(worn, NULL) : 0;
              if (cp < 0) cp = 0;
              if (cp > 4) cp = 4;
              if (pp < 0) pp = 0;
              if (pp > 4) pp = 4;
              for (int32_t s = 12; s < 12 + cp; s++)
                if (!g_fn_eq_has(worn, s, NULL))
                  return g_fn_pi_equip_from_bag_to(self, bagSlot, s, NULL);
              for (int32_t s = 16; s < 16 + pp; s++)
                if (!g_fn_eq_has(worn, s, NULL))
                  return g_fn_pi_equip_from_bag_to(self, bagSlot, s, NULL);
              for (int32_t s = 25; s <= 32; s++)
                if (!g_fn_eq_has(worn, s, NULL))
                  return g_fn_pi_equip_from_bag_to(self, bagSlot, s, NULL);
              int32_t fb = (cp > 0) ? 12 : ((pp > 0) ? 16 : 25);
              return g_fn_pi_equip_from_bag_to(self, bagSlot, fb, NULL);
            }
          }
        }
      }
    }
  }
  return g_orig_pi_equip_from_bag ? g_orig_pi_equip_from_bag(self, bagSlot, mi) : 2;
}

static void hk_gw_draw_equip_slots(void *self, void *p, void *mi) {
  if (!g_slot_xy_expanded && g_acs_img_cached && g_il2cpp.array_new && g_vec2int_cls) {
    void *arr = NULL;
    if (get_static_raw(g_acs_img_cached, "NineD.UI9D", "GameWindows", "SlotXY", &arr) && arr) {
      uint32_t len = *(const uint32_t *)((const uint8_t *)arr + 24);
      if (len == 25) {
        void *na = g_il2cpp.array_new(g_vec2int_cls, 33);
        if (na) {
          memcpy((uint8_t *)na + 32, (const uint8_t *)arr + 32, 25 * 8);
          static const int32_t extra_xy[8][2] = {
            {274, 210}, {308, 210},
            {274, 244}, {308, 244},
            {274, 278}, {308, 278},
            {274, 312}, {308, 312},
          };
          int32_t *dst = (int32_t *)((uint8_t *)na + 32 + 25 * 8);
          for (int i = 0; i < 8; i++) {
            dst[i * 2 + 0] = extra_xy[i][0];
            dst[i * 2 + 1] = extra_xy[i][1];
          }
          set_static_obj(g_acs_img_cached, "NineD.UI9D", "GameWindows", "SlotXY", na);
          g_slot_xy_expanded = 1;
          LOGI("il2cpp", "Expanded GameWindows.SlotXY 25 -> 33 (8 extra accessory slots unlocked)");
        }
      } else if (len >= 33) {
        g_slot_xy_expanded = 1;
      }
    }
  }
  if (g_orig_gw_draw_equip)
    g_orig_gw_draw_equip(self, p, mi);
}

static int patch_cmp_25_to_33(uintptr_t fn_addr, size_t max_len, const char *label) {
  if (!fn_addr) return 0;
  for (size_t off = 0; off + 4 <= max_len; off += 4) {
    uint32_t insn = *(const uint32_t *)(fn_addr + off);
    if ((insn & 0xFFFFFC1Fu) == 0x7100641Fu) { /* cmp wN, #25 */
      uint32_t patched = (insn & ~0x003FFC00u) | (0x21u << 10); /* #33 */
      if (so_patch_code((void *)(fn_addr + off), &patched, 4) == 0) {
        LOGI("il2cpp", "Patched %s +0x%zx (cmp #25->#33)", label, off);
        return 1;
      }
      return 0;
    }
  }
  return 0;
}

static void patch_unlock_extra_accessory_slots(void *acs_img, void *core_img) {
  if (!g_il2cpp.array_new) {
    LOGW("il2cpp", "Extra accessory slots skipped (il2cpp_array_new missing)");
    return;
  }

  g_vec2int_cls = g_il2cpp.class_from_name(core_img, "UnityEngine", "Vector2Int");
  g_fn_eq_coat_pockets      = (fn_i32_p)resolve_method_ptr(acs_img, "NineD.Items", "Equipment", "get_CoatPockets", 0);
  g_fn_eq_pants_pockets     = (fn_i32_p)resolve_method_ptr(acs_img, "NineD.Items", "Equipment", "get_PantsPockets", 0);
  g_fn_eq_has               = (fn_u8_pi)resolve_method_ptr(acs_img, "NineD.Items", "Equipment", "Has", 1);
  g_fn_esd_b1               = (fn_i32_p)resolve_method_ptr(acs_img, "NineD.Items", "EquipSlotData", "B1", 1);
  g_fn_pi_equip_from_bag_to = (fn_i32_pii)resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "EquipFromBagTo", 2);

  uintptr_t fn_eq_ctor    = resolve_method_ptr(acs_img, "NineD.Items", "Equipment", ".ctor", 0);
  uintptr_t fn_can_place  = resolve_method_ptr(acs_img, "NineD.Items", "Equipment", "CanPlace", 3);
  uintptr_t fn_pocket_op  = resolve_method_ptr(acs_img, "NineD.Items", "Equipment", "PocketOpen", 1);
  uintptr_t fn_srv_slot   = resolve_method_ptr(acs_img, "NineD.Items", "EquipRules", "ServerSlot", 1);
  uintptr_t fn_from_srv   = resolve_method_ptr(acs_img, "NineD.Items", "EquipRules", "FromServer", 1);
  uintptr_t fn_penalty    = resolve_method_ptr(acs_img, "NineD.Items", "EquipRules", "Penalty", 3);
  uintptr_t fn_draw_equip = resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "DrawEquipSlots", 1);
  uintptr_t fn_equip_bag  = resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "EquipFromBag", 1);

  if (!g_vec2int_cls || !g_fn_eq_coat_pockets || !g_fn_eq_pants_pockets || !g_fn_eq_has ||
      !g_fn_esd_b1 || !g_fn_pi_equip_from_bag_to || !fn_eq_ctor || !fn_can_place ||
      !fn_pocket_op || !fn_srv_slot || !fn_from_srv || !fn_penalty ||
      !fn_draw_equip || !fn_equip_bag) {
    LOGW("il2cpp", "Extra accessory slots skipped (missing symbols)");
    return;
  }

  /* Patch A: Equipment..ctor Slots array length 25 -> 33 */
  int ok_a = 0;
  for (size_t off = 0; off + 4 <= 0x100; off += 4) {
    if (*(const uint32_t *)(fn_eq_ctor + off) == 0x52800321u) { /* mov w1, #25 */
      uint32_t mov33 = 0x52800421u;
      if (so_patch_code((void *)(fn_eq_ctor + off), &mov33, 4) == 0) {
        LOGI("il2cpp", "Patched Equipment..ctor +0x%zx (Slots 25->33)", off);
        ok_a = 1;
      }
      break;
    }
  }
  if (!ok_a) LOGW("il2cpp", "Equipment..ctor mov w1,#25 not found");

  /* Patch B: Equipment.CanPlace bypass CoatPockets/PantsPockets pre-gate -> straight to PocketOpen */
  int ok_b = 0;
  for (size_t off = 0x100; off + 0x40 <= 0x600; off += 4) {
    uintptr_t t1 = 0;
    if (!decode_arm64_bl_target(fn_can_place + off, *(const uint32_t *)(fn_can_place + off), &t1) ||
        t1 != (uintptr_t)g_fn_eq_coat_pockets)
      continue;
    int has_pants = 0;
    for (size_t j = off + 4; j <= off + 0x20; j += 4) {
      uintptr_t t2 = 0;
      if (decode_arm64_bl_target(fn_can_place + j, *(const uint32_t *)(fn_can_place + j), &t2) &&
          t2 == (uintptr_t)g_fn_eq_pants_pockets) {
        has_pants = 1;
        break;
      }
    }
    if (!has_pants) continue;
    for (size_t k = off + 4; k <= off + 0x38; k += 4) {
      uintptr_t t3 = 0;
      if (decode_arm64_bl_target(fn_can_place + k, *(const uint32_t *)(fn_can_place + k), &t3) &&
          t3 == fn_pocket_op && off >= 4 && k >= 8) {
        size_t from_off = off - 4;
        size_t to_off   = k - 8;
        uint32_t b_insn = 0x14000000u | (((uint32_t)((to_off - from_off) >> 2)) & 0x03FFFFFFu);
        if (so_patch_code((void *)(fn_can_place + from_off), &b_insn, 4) == 0) {
          LOGI("il2cpp", "Patched Equipment.CanPlace +0x%zx -> +0x%zx", from_off, to_off);
          ok_b = 1;
        }
        break;
      }
    }
    if (ok_b) break;
  }
  if (!ok_b) LOGW("il2cpp", "Equipment.CanPlace pocket pre-gate not found");

  /* Patch C: EquipRules ServerSlot/FromServer/Penalty limit 25 -> 33 */
  int ok_c = 0;
  ok_c += patch_cmp_25_to_33(fn_srv_slot, 0x20, "EquipRules.ServerSlot");
  ok_c += patch_cmp_25_to_33(fn_from_srv, 0x20, "EquipRules.FromServer");
  ok_c += patch_cmp_25_to_33(fn_penalty, 0x200, "EquipRules.Penalty");

  /* Patch D: GameWindows.DrawEquipSlots skip 8 placeholder lock buttons + expand loop 25 -> 33 */
  int ok_d = 0;
  for (size_t off = 0x100; off + 0x180 <= 0x800; off += 4) {
    if (*(const uint32_t *)(fn_draw_equip + off) != 0x52802228u) continue; /* mov w8, #0x111 */
    size_t cmp159_off = 0;
    for (size_t j = off + 4; j <= off + 0x160; j += 4) {
      if (*(const uint32_t *)(fn_draw_equip + j) == 0x7105673Fu) { /* cmp w25, #0x159 */
        cmp159_off = j;
        break;
      }
    }
    if (!cmp159_off) continue;

    size_t start_off = 0, end_off = 0;
    for (size_t b = off; b > off - 0x40; b -= 4) {
      if ((*(const uint32_t *)(fn_draw_equip + b) & 0xFF00001Fu) == 0x54000001u) { /* b.ne */
        start_off = b + 4;
        break;
      }
    }
    int bne_cnt = 0;
    for (size_t f = cmp159_off + 4; f <= cmp159_off + 0x28; f += 4) {
      if ((*(const uint32_t *)(fn_draw_equip + f) & 0xFF00001Fu) == 0x54000001u) {
        bne_cnt++;
        if (bne_cnt == 2) {
          end_off = f + 4;
          break;
        }
      }
    }
    if (start_off && end_off > start_off) {
      uint32_t b_skip = 0x14000000u | (((uint32_t)((end_off - start_off) >> 2)) & 0x03FFFFFFu);
      if (so_patch_code((void *)(fn_draw_equip + start_off), &b_skip, 4) == 0) {
        LOGI("il2cpp", "Patched GameWindows.DrawEquipSlots lock loop +0x%zx -> +0x%zx",
             start_off, end_off);
        ok_d++;
      }
      ok_d += patch_cmp_25_to_33(fn_draw_equip + end_off, 0xC00 - end_off,
                                 "GameWindows.DrawEquipSlots.loop");
      break;
    }
  }

  /* Hooks & trampolines (after code patches to DrawEquipSlots!) */
  int eq_h = 0;
  eq_h += hook_by_name(acs_img, "NineD.Items", "ItemTypes", "IsShown", 1, (void *)hk_itemtypes_is_shown);
  eq_h += hook_by_name(acs_img, "NineD.Items", "ItemTypes", "IsPocket", 1, (void *)hk_itemtypes_is_pocket);
  eq_h += hook_by_name(acs_img, "NineD.Items", "Equipment", "PocketOpen", 1, (void *)hk_eq_pocket_open);
  eq_h += hook_by_name(acs_img, "NineD.Items", "Equipment", "Counts", 1, (void *)hk_eq_counts);
  g_orig_pi_equip_from_bag = (fn_i32_pi)hook_arm64_trampoline(fn_equip_bag, (uintptr_t)hk_pi_equip_from_bag);
  g_orig_gw_draw_equip     = (fn_v_pp)hook_arm64_trampoline(fn_draw_equip, (uintptr_t)hk_gw_draw_equip_slots);
  LOGI("il2cpp", "Unlocked 8 extra accessory slots (patches=%d/%d/%d/%d hooks=%d eqBag=%p draw=%p)",
       ok_a, ok_b, ok_c, ok_d, eq_h, (void *)g_orig_pi_equip_from_bag, (void *)g_orig_gw_draw_equip);
}

/* ---- v1.0.1 Fixes: Combat Audio, Char Select VFX, Stance Transition & NPC Shop ---- */

static int32_t il2cpp_str_len(void *il2cpp_str) {
  if (!il2cpp_str) return 0;
  return *(const int32_t *)((const uint8_t *)il2cpp_str + 16);
}

static uintptr_t resolve_method_ptr_param_substr(void *img, const char *ns, const char *cls,
                                                 const char *method, int args_count,
                                                 int param_idx, const char *type_substr) {
  if (!img || !cls || !method || !g_il2cpp.class_from_name) return 0;
  void *klass = g_il2cpp.class_from_name(img, ns ? ns : "", cls);
  if (!klass) return 0;
  if (g_il2cpp.class_get_methods && g_il2cpp.method_get_name &&
      g_il2cpp.method_get_param_count && g_il2cpp.method_get_param &&
      g_il2cpp.type_get_name && type_substr) {
    void *iter = NULL;
    void *mi = NULL;
    while ((mi = g_il2cpp.class_get_methods(klass, &iter)) != NULL) {
      const char *mn = g_il2cpp.method_get_name(mi);
      if (!mn || strcmp(mn, method) != 0) continue;
      if ((int)g_il2cpp.method_get_param_count(mi) != args_count) continue;
      if (param_idx >= 0 && param_idx < args_count) {
        void *pt = g_il2cpp.method_get_param(mi, (uint32_t)param_idx);
        const char *tn = pt ? g_il2cpp.type_get_name(pt) : NULL;
        if (!tn || !strstr(tn, type_substr)) continue;
      }
      uintptr_t fn = *(uintptr_t *)mi;
      if (fn && g_il2cpp_base && g_il2cpp_size &&
          fn >= g_il2cpp_base && fn + 16 <= g_il2cpp_base + g_il2cpp_size)
        return fn;
    }
  }
  return resolve_method_ptr(img, ns, cls, method, args_count);
}

/* -- 3A. Combat Audio (Female Voice + Hit Impact & Fallback Weapon Sound) -- */
typedef void    (*fn_ca_on_damage)(void *self, void *attacker, void *victim, void *r_ptr, void *mi);
typedef void    (*fn_ca_play)(void *wav, NdV3 at, float vol, void *mi);
typedef void   *(*fn_cp_wpn_sound)(int32_t index, void *mi);
typedef void   *(*fn_wm_set_of)(void *combatant, void *mi);
typedef void   *(*fn_sa_load_audio)(void *wav, void *mi);
typedef float   (*fn_gs_f_0)(void *mi);
typedef void   *(*fn_gs_host)(void *mi);
typedef void    (*fn_as_play_oneshot)(void *src, void *clip, float vol, void *mi);
typedef void   *(*fn_go_add_comp_type)(void *go, void *sys_type, void *mi);
typedef void    (*fn_as_set_bool)(void *obj, uint8_t val, void *mi);
typedef void    (*fn_as_set_f32)(void *src, float val, void *mi);
typedef uint8_t (*fn_beh_get_bool)(void *beh, void *mi);
typedef void   *(*fn_cam_get_main)(void *mi);
typedef void    (*fn_sr_play_sound)(void *self, void *wav, void *mi);
typedef void   *(*fn_ah_get_local)(void *mi);
typedef uint8_t (*fn_ah_get_running)(void *self, void *mi);

static fn_ca_on_damage     g_orig_ca_on_damage     = NULL;
static fn_ca_play          g_orig_ca_play          = NULL;
static fn_cp_wpn_sound     g_orig_cp_wpn_sound     = NULL;
static fn_sr_play_sound    g_orig_sr_play_sound    = NULL;
static fn_wm_set_of        g_fn_wm_set_of          = NULL;
static fn_sa_load_audio    g_fn_sa_load_audio      = NULL;
static fn_gs_f_0           g_fn_gs_eff_vol         = NULL;
static fn_gs_host          g_fn_gs_host            = NULL;
static fn_as_play_oneshot  g_fn_as_play_oneshot    = NULL;
static fn_go_add_comp_type g_fn_go_add_comp        = NULL;
static fn_as_set_bool      g_fn_go_set_active      = NULL;
static fn_as_set_bool      g_fn_as_set_play_awake  = NULL;
static fn_as_set_f32       g_fn_as_set_spatial     = NULL;
static fn_as_set_f32       g_fn_as_set_volume      = NULL;
static fn_as_set_bool      g_fn_beh_set_enabled    = NULL;
static fn_beh_get_bool     g_fn_beh_active_enabled = NULL;
static fn_cam_get_main     g_fn_cam_get_main       = NULL;
static fn_ah_get_local     g_fn_ah_get_local       = NULL;
static fn_ah_get_running   g_fn_ah_get_running     = NULL;
static void               *g_as_type_obj           = NULL;
static void               *g_ca_2d_src_gchandle    = NULL;
static int                 g_ca_play_log_cnt       = 0;
static int                 g_sr_play_log_cnt       = 0;
static int                 g_ca_dmg_log_cnt        = 0;
static int                 g_ca_auto_play_log_cnt  = 0;
static int                 g_sr_auto_play_log_cnt  = 0;
static int                 g_ca_auto_dmg_log_cnt   = 0;
static int32_t             g_ca_last_ws_idx        = -1;
static int                 g_ca_ws_log_cnt         = 0;
static uint64_t            g_ca_last_hit_ms        = 0;
static int                 g_ca_in_local_hit       = 0;
static char                g_ca_last_play_wav[64]  = "";
static uint64_t            g_ca_last_play_ms       = 0;
static size_t              g_ca_off_female         = 0;
static size_t              g_sr_off_basic_target   = 0;
static size_t              g_sr_off_basic_swing    = 0;
static int32_t             g_ca_fallback_snd       = 10;

static void hk_combat_audio_play(void *wav, NdV3 at, float vol, void *mi);

static int ca_starts_with_ci(const char *s, const char *pfx) {
  if (!s || !pfx) return 0;
  while (*pfx) {
    char a = *s++, b = *pfx++;
    if (a >= 'A' && a <= 'Z') a += 32;
    if (b >= 'A' && b <= 'Z') b += 32;
    if (a != b) return 0;
  }
  return 1;
}

static uint64_t ca_now_ms(void) {
  return armTicksToNs(armGetSystemTick()) / 1000000ULL;
}

static int ca_streq_ci(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *b) {
    char ca = *a++, cb = *b++;
    if (ca >= 'A' && ca <= 'Z') ca += 32;
    if (cb >= 'A' && cb <= 'Z') cb += 32;
    if (ca != cb) return 0;
  }
  return *a == '\0' && *b == '\0';
}

static int ca_is_auto_running(void) {
  if (!g_fn_ah_get_local || !g_fn_ah_get_running) return 0;
  void *ah = g_fn_ah_get_local(NULL);
  if (!ah || (g_fn_obj_alive && !g_fn_obj_alive(ah, NULL))) return 0;
  return g_fn_ah_get_running(ah, NULL) ? 1 : 0;
}

static int ca_is_skill_swing_wav(const char *s) {
  if (!s || !s[0]) return 0;
  static const char *const k_pfx[] = {
    "nang_", "ma_", "moo_", "sor_", "bee_", "bi_", "gae_", "nok_"
  };
  const char *p = NULL;
  for (size_t i = 0; i < sizeof(k_pfx) / sizeof(k_pfx[0]); i++) {
    if (ca_starts_with_ci(s, k_pfx[i])) {
      p = s + strlen(k_pfx[i]);
      break;
    }
  }
  if (!p) return 0;
  if (*p < '0' || *p > '9') return 0;
  int id = 0;
  while (*p >= '0' && *p <= '9') {
    if (id < 100000) id = id * 10 + (*p - '0');
    p++;
  }
  if (*p != '_') return 0;
  p++;
  if (*p < '0' || *p > '9') return 0;
  while (*p >= '0' && *p <= '9') p++;
  if (*p == 'c' || *p == 'C') p++;
  if (*p != '\0' && !ca_streq_ci(p, ".wav")) return 0;
  if (id < 1000) {
    if (id == 1 || id == 25) return 0; /* meditation / basic lightfoot */
  } else {
    int sub = id % 1000;
    if (sub == 4 || sub == 5 || sub == 31 || sub >= 63) return 0; /* clan lightfoot / heal / buff / basegong */
  }
  return 1;
}

static int32_t snd_fallback_for_set(const char *set_str) {
  if (!set_str || !set_str[0]) return 10;
  if (strcmp(set_str, "sword") == 0) return 28; /* WPO08_01.wav */
  if (strcmp(set_str, "short") == 0) return 18; /* WPO05_02.wav */
  if (strcmp(set_str, "axe")   == 0) return 13; /* WPO04_01.wav */
  if (strcmp(set_str, "long")  == 0) return 21; /* WPO06_01.wav */
  if (strcmp(set_str, "bare")  == 0) return 4;  /* WPO02_01.wav */
  return 10;                                    /* WPO03_02.wav */
}

static void hk_combat_audio_on_damage(void *self, void *attacker, void *victim, void *r_ptr, void *mi) {
  /* Pet attacks pass player_cb as source for kill credit; suppress player voice/weapon clash! */
  if (nd_pet_is_attacking()) {
    if (g_il2cpp.string_new && victim) {
      NdV3 zero_v3 = { 0.0f, 0.0f, 0.0f };
      hk_combat_audio_play(g_il2cpp.string_new("WPO03_02.wav"), zero_v3, 0.50f, NULL);
    }
    return;
  }
  if (self && g_ca_off_female > 0 && g_fn_profile_female)
    *(uint8_t *)((uint8_t *)self + g_ca_off_female) = nd_is_player_female() ? 1u : 0u;

  char sbuf[32] = "";
  int32_t fb = 10;
  if (attacker && g_fn_wm_set_of) {
    void *set_obj = g_fn_wm_set_of(attacker, NULL);
    if (set_obj) {
      il2cpp_str_to_utf8(set_obj, sbuf, sizeof(sbuf));
      fb = snd_fallback_for_set(sbuf);
    }
  }
  int is_bare = (strcmp(sbuf, "bare") == 0);

  int is_local_attacker = 0;
  if (attacker && g_fn_go_find_tag && g_fn_go_get_comp && g_cb_type_obj && g_il2cpp.string_new) {
    void *pgo = g_fn_go_find_tag(g_il2cpp.string_new("Player"), NULL);
    if (pgo && (!g_fn_obj_alive || g_fn_obj_alive(pgo, NULL))) {
      void *pcb = g_fn_go_get_comp(pgo, g_cb_type_obj, NULL);
      if (pcb == attacker) is_local_attacker = 1;
    }
  }

  int local_hit = 0;
  if (is_local_attacker && victim && r_ptr) {
    const uint8_t *r = (const uint8_t *)r_ptr;
    uint8_t is_hit   = r[4];
    uint8_t is_dodge = r[5];
    uint8_t is_crit  = r[6];
    uint8_t is_block = r[7];
    int auto_on = ca_is_auto_running();
    if (g_ca_dmg_log_cnt < 24 || (auto_on && g_ca_auto_dmg_log_cnt < 16)) {
      int n = (g_ca_dmg_log_cnt < 24) ? ++g_ca_dmg_log_cnt : ++g_ca_auto_dmg_log_cnt;
      LOGI("audio", "OnDamage #%d hit=%u dodge=%u crit=%u block=%u set=%s auto=%d",
           n, is_hit, is_dodge, is_crit, is_block, sbuf, auto_on);
    }
    NdV3 zero_v3 = { 0.0f, 0.0f, 0.0f };
    if (!is_hit || is_dodge) {
      if (g_il2cpp.string_new) {
        const char *mwav = is_bare ? "FlourishPunch01.wav" : "FlourishMetalMedium01.wav";
        hk_combat_audio_play(g_il2cpp.string_new(mwav), zero_v3, 0.70f, NULL);
      }
      return;
    }
    if (is_block) {
      if (g_il2cpp.string_new) {
        const char *bwav = is_bare ? "BareKnuckleBlock.wav" : "MetalLightBlock.wav";
        hk_combat_audio_play(g_il2cpp.string_new(bwav), zero_v3, 0.85f, NULL);
      }
      return;
    }
    g_ca_last_hit_ms = ca_now_ms();
    local_hit = 1;
  }

  g_ca_fallback_snd = fb;
  g_ca_in_local_hit = local_hit;
  if (g_orig_ca_on_damage)
    g_orig_ca_on_damage(self, attacker, victim, r_ptr, mi);
  g_ca_in_local_hit = 0;
  g_ca_fallback_snd = 10;
}

static void *hk_cp_weapon_sound(int32_t index, void *mi) {
  void *res = g_orig_cp_wpn_sound ? g_orig_cp_wpn_sound(index, mi) : NULL;
  if (!res || il2cpp_str_len(res) <= 0) {
    int32_t fb = (g_ca_fallback_snd >= 1 && g_ca_fallback_snd <= 31) ? g_ca_fallback_snd : 10;
    if (g_orig_cp_wpn_sound && fb != index)
      res = g_orig_cp_wpn_sound(fb, mi);
    if ((!res || il2cpp_str_len(res) <= 0) && g_il2cpp.string_new)
      res = g_il2cpp.string_new("WPO03_02.wav");
  }
  if (index != g_ca_last_ws_idx && g_ca_ws_log_cnt < 16) {
    char outbuf[64] = "";
    if (res) il2cpp_str_to_utf8(res, outbuf, sizeof(outbuf));
    LOGI("audio", "WeaponSound idx=%d fb=%d -> %s", index, g_ca_fallback_snd, outbuf);
    g_ca_last_ws_idx = index;
    g_ca_ws_log_cnt++;
  }
  return res;
}

static void *ca_get_or_create_2d_source(void) {
  void *src = NULL;
  if (g_ca_2d_src_gchandle && g_il2cpp.gchandle_get_target)
    src = g_il2cpp.gchandle_get_target(g_ca_2d_src_gchandle);

  if (src && (!g_fn_obj_alive || g_fn_obj_alive(src, NULL))) {
    if (g_fn_beh_active_enabled && !g_fn_beh_active_enabled(src, NULL)) {
      void *host = g_fn_gs_host ? g_fn_gs_host(NULL) : NULL;
      if (host && g_fn_go_set_active)
        g_fn_go_set_active(host, 1, NULL);
      if (g_fn_beh_set_enabled)
        g_fn_beh_set_enabled(src, 1, NULL);
    }
    if (!g_fn_beh_active_enabled || g_fn_beh_active_enabled(src, NULL))
      return src;
  }

  if (g_ca_2d_src_gchandle && g_il2cpp.gchandle_free) {
    g_il2cpp.gchandle_free(g_ca_2d_src_gchandle);
    g_ca_2d_src_gchandle = NULL;
  }

  void *host = g_fn_gs_host ? g_fn_gs_host(NULL) : NULL;
  if (!host || (g_fn_obj_alive && !g_fn_obj_alive(host, NULL)))
    return NULL;
  if (g_fn_go_set_active)
    g_fn_go_set_active(host, 1, NULL);

  src = (g_fn_go_add_comp && g_as_type_obj) ? g_fn_go_add_comp(host, g_as_type_obj, NULL) : NULL;
  if (!src || (g_fn_obj_alive && !g_fn_obj_alive(src, NULL)))
    return NULL;

  if (g_fn_as_set_play_awake) g_fn_as_set_play_awake(src, 0, NULL);
  if (g_fn_as_set_spatial)    g_fn_as_set_spatial(src, 0.0f, NULL);
  if (g_fn_as_set_volume)     g_fn_as_set_volume(src, 1.0f, NULL);
  if (g_fn_beh_set_enabled)   g_fn_beh_set_enabled(src, 1, NULL);

  if (g_il2cpp.gchandle_new)
    g_ca_2d_src_gchandle = g_il2cpp.gchandle_new(src, 0);
  return src;
}

static void hk_combat_audio_play(void *wav, NdV3 at, float vol, void *mi) {
  if (!wav || vol <= 0.0f) return;
  float eff = g_fn_gs_eff_vol ? g_fn_gs_eff_vol(NULL) : 1.0f;
  if (eff <= 0.0f) return;
  if (vol >= 0.89f && vol < 1.0f) vol = 1.0f;

  char wbuf[64];
  il2cpp_str_to_utf8(wav, wbuf, sizeof(wbuf));
  if (g_ca_in_local_hit && ca_starts_with_ci(wbuf, "Flourish") && g_il2cpp.string_new) {
    wav = g_il2cpp.string_new("WPO05_02.wav");
    snprintf(wbuf, sizeof(wbuf), "WPO05_02.wav");
    LOGI("audio", "Replaced local-hit flourish -> WPO05_02.wav");
  }

  uint64_t now_ms = ca_now_ms();
  if (g_ca_last_play_wav[0] && ca_streq_ci(wbuf, g_ca_last_play_wav) &&
      now_ms >= g_ca_last_play_ms && (now_ms - g_ca_last_play_ms) < 50ULL) {
    return;
  }
  snprintf(g_ca_last_play_wav, sizeof(g_ca_last_play_wav), "%s", wbuf);
  g_ca_last_play_ms = now_ms;

  int auto_on = ca_is_auto_running();
  if (g_fn_sa_load_audio && g_fn_as_play_oneshot) {
    void *clip = g_fn_sa_load_audio(wav, NULL);
    if (!clip || (g_fn_obj_alive && !g_fn_obj_alive(clip, NULL)))
      return;

    void *src = ca_get_or_create_2d_source();
    if (src && (!g_fn_beh_active_enabled || g_fn_beh_active_enabled(src, NULL))) {
      float final_vol = vol * eff;
      if (final_vol > 1.0f) final_vol = 1.0f;
      g_fn_as_play_oneshot(src, clip, final_vol, NULL);
      if (g_ca_play_log_cnt < 24 || (auto_on && g_ca_auto_play_log_cnt < 20)) {
        int n = (g_ca_play_log_cnt < 24) ? ++g_ca_play_log_cnt : ++g_ca_auto_play_log_cnt;
        LOGI("audio", "CombatAudio.Play #%d wav=%s vol=%.2f eff=%.2f via=2d auto=%d",
             n, wbuf, vol, eff, auto_on);
      }
      return;
    }
  }

  if (g_fn_cam_get_main && g_fn_comp_get_tr && g_fn_tr_get_pos) {
    void *cam = g_fn_cam_get_main(NULL);
    if (cam && (!g_fn_obj_alive || g_fn_obj_alive(cam, NULL))) {
      void *tr = g_fn_comp_get_tr(cam, NULL);
      if (tr) at = g_fn_tr_get_pos(tr, NULL);
    }
  }
  if (g_ca_play_log_cnt < 24 || (auto_on && g_ca_auto_play_log_cnt < 20)) {
    int n = (g_ca_play_log_cnt < 24) ? ++g_ca_play_log_cnt : ++g_ca_auto_play_log_cnt;
    LOGI("audio", "CombatAudio.Play #%d wav=%s vol=%.2f eff=%.2f via=cam_fb auto=%d",
         n, wbuf, vol, eff, auto_on);
  }
  if (g_orig_ca_play)
    g_orig_ca_play(wav, at, vol, mi);
}

static void hk_sr_play_sound(void *self, void *wav, void *mi) {
  if (!wav) return;
  char wbuf[64];
  il2cpp_str_to_utf8(wav, wbuf, sizeof(wbuf));

  int auto_on = ca_is_auto_running();
  uint64_t now_ms = ca_now_ms();
  int is_step = (strstr(wbuf, "Step") != NULL || strstr(wbuf, "step") != NULL);

  int in_combat = auto_on;
  if (!in_combat && self && g_sr_off_basic_target > 0 &&
      *(void *const *)((const uint8_t *)self + g_sr_off_basic_target) != NULL)
    in_combat = 1;
  if (!in_combat && self && g_sr_off_basic_swing > 0 &&
      *(const uint8_t *)((const uint8_t *)self + g_sr_off_basic_swing) != 0)
    in_combat = 1;
  if (!in_combat && g_ca_last_hit_ms > 0 && now_ms >= g_ca_last_hit_ms &&
      (now_ms - g_ca_last_hit_ms) <= 2500ULL)
    in_combat = 1;

  int is_casting = (self && g_sr_off_is_casting > 0 &&
                    *(const uint8_t *)((const uint8_t *)self + g_sr_off_is_casting) != 0);

  int can_log = (!is_step && (g_sr_play_log_cnt < 24 || (auto_on && g_sr_auto_play_log_cnt < 20)));

  if (ca_starts_with_ci(wbuf, "Flourish") && (in_combat || is_casting)) {
    if (can_log) {
      int n = (g_sr_play_log_cnt < 24) ? ++g_sr_play_log_cnt : ++g_sr_auto_play_log_cnt;
      LOGI("audio", "SkillRuntime.PlaySound #%d wav=%s sup=1 auto=%d", n, wbuf, auto_on);
    }
    return;
  }

  if (ca_is_skill_swing_wav(wbuf) && (in_combat || is_casting)) {
    if (can_log) {
      int n = (g_sr_play_log_cnt < 24) ? ++g_sr_play_log_cnt : ++g_sr_auto_play_log_cnt;
      LOGI("audio", "SkillRuntime.PlaySound #%d wav=%s sup=2 auto=%d", n, wbuf, auto_on);
    }
    return;
  }

  if (can_log) {
    int n = (g_sr_play_log_cnt < 24) ? ++g_sr_play_log_cnt : ++g_sr_auto_play_log_cnt;
    LOGI("audio", "SkillRuntime.PlaySound #%d wav=%s sup=0 auto=%d", n, wbuf, auto_on);
  }
  if (g_orig_sr_play_sound)
    g_orig_sr_play_sound(self, wav, mi);
}

/* -- 3B. Char Select Full Weapon, Cloth & Set VFX (FrontEndFlow.BuildSlotModel) -- */
typedef void    (*fn_fe_build_slot)(void *self, int32_t slot_idx, void *rec, void *mi);
typedef void   *(*fn_cloth_refine_spawn)(void *body, int32_t id, int32_t level, uint8_t female, void *into, void *mi);
typedef int32_t (*fn_setbonus_aura)(void *eq, uint8_t skip_outfit, void *mi);
typedef void   *(*fn_charfx_spawnv4)(int32_t eid, void *tr, float life, void *target, void *mi);
typedef void   *(*fn_eq_place)(void *eq, void *bag_item, int32_t slot, void *mi);

static fn_fe_build_slot     g_orig_fe_build_slot_model = NULL;
static fn_p_p               g_fn_go_get_tr_fe          = NULL;
static fn_cloth_refine_spawn g_fn_cloth_refine_spawn   = NULL;
static fn_setbonus_aura     g_fn_setbonus_aura         = NULL;
static fn_charfx_spawnv4    g_fn_charfx_spawnv4        = NULL;
static void                *g_eq_cls                   = NULL;
static void                *g_bi_cls                   = NULL;
static fn_v_p               g_fn_eq_ctor               = NULL;
static fn_eq_place          g_fn_eq_place              = NULL;
static fn_v_p               g_fn_bi_ctor               = NULL;
static size_t               g_cr_off_name              = 0;
static size_t               g_cr_off_female            = 0;
static size_t               g_cr_off_weapon_id         = 0;
static size_t               g_cr_off_weapon_refine     = 0;
static size_t               g_fe_off_sel_models        = 0;
static size_t               g_bi_off_qty_fe            = 0;

typedef struct {
  int32_t slot;
  char    cat[24];
  int32_t id;
  int32_t refine;
  int32_t extreme;
} NdSavedWornItem;

static const char *fe_skip_ws(const char *p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
  return p;
}

static const char *fe_skip_json_string(const char *p, const char *end) {
  if (p >= end || *p != '"') return p;
  p++;
  while (p < end) {
    if (*p == '\\') { p += (p + 1 < end) ? 2 : 1; continue; }
    if (*p == '"') return p + 1;
    p++;
  }
  return end;
}

static const char *fe_find_top_key_in_slice(const char *s, const char *end, const char *key) {
  size_t klen = strlen(key);
  int depth = 0;
  const char *p = s;
  while (p < end) {
    char c = *p;
    if (c == '"') {
      const char *ks = p + 1;
      const char *ke = fe_skip_json_string(p, end);
      if (depth == 1 && ke > ks && (size_t)(ke - 1 - ks) == klen && memcmp(ks, key, klen) == 0) {
        const char *q = fe_skip_ws(ke, end);
        if (q < end && *q == ':')
          return fe_skip_ws(q + 1, end);
      }
      p = ke;
      continue;
    }
    if (c == '{' || c == '[') depth++;
    else if ((c == '}' || c == ']') && depth > 0) depth--;
    p++;
  }
  return NULL;
}

static int fe_read_json_i32(const char *s, const char *end, const char *key, int32_t def_val) {
  const char *v = fe_find_top_key_in_slice(s, end, key);
  if (!v || v >= end) return def_val;
  if (*v == '"') v++;
  if (v >= end || ((*v < '0' || *v > '9') && *v != '-')) return def_val;
  return (int32_t)strtol(v, NULL, 10);
}

static int fe_read_json_str(const char *s, const char *end, const char *key, char *out, size_t cap) {
  if (!out || cap == 0) return 0;
  out[0] = '\0';
  const char *v = fe_find_top_key_in_slice(s, end, key);
  if (!v || v >= end || *v != '"') return 0;
  v++;
  size_t pos = 0;
  while (v < end && *v != '"') {
    if (*v == '\\' && v + 1 < end) v++;
    if (pos + 1 < cap) out[pos++] = *v;
    v++;
  }
  out[pos] = '\0';
  return 1;
}

static int fe_parse_saved_worn(const char *json, size_t jlen,
                               NdSavedWornItem *out, int max_items, int32_t *out_layout) {
  if (!json || jlen < 4 || !out || max_items <= 0) return 0;
  const char *end = json + jlen;
  int32_t layout = fe_read_json_i32(json, end, "wornLayout", 2);
  if (out_layout) *out_layout = layout;

  const char *arr = fe_find_top_key_in_slice(json, end, "worn");
  if (!arr || arr >= end || *arr != '[') return 0;
  const char *p = arr + 1;
  int count = 0;
  int arr_depth = 1;
  while (p < end && arr_depth > 0) {
    char c = *p;
    if (c == '"') {
      p = fe_skip_json_string(p, end);
      continue;
    }
    if (c == '[') { arr_depth++; p++; continue; }
    if (c == ']') { arr_depth--; p++; continue; }
    if (c == '{' && arr_depth == 1) {
      const char *obj_s = p;
      int bdepth = 0;
      while (p < end) {
        if (*p == '"') { p = fe_skip_json_string(p, end); continue; }
        if (*p == '{') bdepth++;
        else if (*p == '}') {
          bdepth--;
          p++;
          if (bdepth <= 0) break;
          continue;
        }
        p++;
      }
      const char *obj_e = p;
      if (count < max_items) {
        NdSavedWornItem it;
        memset(&it, 0, sizeof(it));
        it.slot    = fe_read_json_i32(obj_s, obj_e, "slot", -1);
        it.id      = fe_read_json_i32(obj_s, obj_e, "id", 0);
        it.refine  = fe_read_json_i32(obj_s, obj_e, "refine", 0);
        it.extreme = fe_read_json_i32(obj_s, obj_e, "extreme", 0);
        fe_read_json_str(obj_s, obj_e, "category", it.cat, sizeof(it.cat));
        if (it.id >= 1 && it.cat[0])
          out[count++] = it;
      }
      continue;
    }
    p++;
  }
  return count;
}

static void hk_fe_build_slot_model(void *self, int32_t slot_idx, void *rec, void *mi) {
  NdSavedWornItem worn[32];
  int n_worn = 0;
  int32_t worn_layout = 2;

  if (rec && g_cr_off_name) {
    void *name_obj = *(void **)((uint8_t *)rec + g_cr_off_name);
    if (name_obj) {
      char cname[128];
      il2cpp_str_to_utf8(name_obj, cname, sizeof(cname));
      if (cname[0]) {
        size_t jlen = 0;
        char *json = nd_http_read_char_save_by_name(cname, &jlen);
        if (json) {
          n_worn = fe_parse_saved_worn(json, jlen, worn, 32, &worn_layout);
          free(json);
        }
      }
    }
  }

  /* Ensure CharacterRecord carries the latest weapon ID + refine + extreme before model build */
  if (n_worn > 0 && rec && g_cr_off_weapon_id && g_cr_off_weapon_refine) {
    int32_t pref_slot = (worn_layout > 1) ? 10 : 0;
    const NdSavedWornItem *wpn = NULL;
    for (int i = 0; i < n_worn; i++) {
      if (strcmp(worn[i].cat, "Weapon") == 0) {
        if (!wpn || worn[i].slot == pref_slot) wpn = &worn[i];
      }
    }
    if (wpn && wpn->id >= 1) {
      int32_t total_ref = wpn->refine + wpn->extreme;
      if (total_ref < 0) total_ref = 0;
      *(int32_t *)((uint8_t *)rec + g_cr_off_weapon_id)     = wpn->id;
      *(int32_t *)((uint8_t *)rec + g_cr_off_weapon_refine) = total_ref;
    }
  }

  if (g_orig_fe_build_slot_model)
    g_orig_fe_build_slot_model(self, slot_idx, rec, mi);

  if (n_worn <= 0 || !self || !rec || !g_fe_off_sel_models || !g_fn_go_get_tr_fe)
    return;

  void *models_arr = *(void **)((uint8_t *)self + g_fe_off_sel_models);
  if (!models_arr) return;
  uintptr_t arr_len = *(const uintptr_t *)((const uint8_t *)models_arr + 24);
  if (slot_idx < 0 || (uintptr_t)slot_idx >= arr_len) return;
  void *go = ((void **)((uint8_t *)models_arr + 32))[slot_idx];
  if (!go || (g_fn_obj_alive && !g_fn_obj_alive(go, NULL))) return;

  void *body = g_fn_go_get_tr_fe(go, NULL);
  if (!body || (g_fn_obj_alive && !g_fn_obj_alive(body, NULL))) return;

  uint8_t female = g_cr_off_female ? *(const uint8_t *)((const uint8_t *)rec + g_cr_off_female) : 0;

  /* Spawn worn Clothes refine effects (+7..+15) */
  if (g_fn_cloth_refine_spawn) {
    for (int i = 0; i < n_worn; i++) {
      if (strcmp(worn[i].cat, "Clothes") == 0 && worn[i].id >= 1) {
        int32_t lvl = worn[i].refine + worn[i].extreme;
        if (lvl >= 7)
          g_fn_cloth_refine_spawn(body, worn[i].id, lvl, female ? 1u : 0u, NULL, NULL);
      }
    }
  }

  /* Build temporary Equipment object and spawn Set Bonus Aura if active */
  if (g_fn_setbonus_aura && g_fn_charfx_spawnv4 && g_il2cpp.object_new &&
      g_eq_cls && g_bi_cls && g_fn_eq_ctor && g_fn_eq_place && g_fn_bi_ctor &&
      g_bi_off_cat && g_bi_off_id && g_il2cpp.string_new) {
    if (g_il2cpp.runtime_class_init) {
      g_il2cpp.runtime_class_init(g_eq_cls);
      g_il2cpp.runtime_class_init(g_bi_cls);
    }
    void *eq = g_il2cpp.object_new(g_eq_cls);
    if (!eq) return;
    g_fn_eq_ctor(eq, NULL);

    uint8_t used[25];
    memset(used, 0, sizeof(used));
    for (int i = 0; i < n_worn; i++) {
      int32_t s = (worn[i].slot >= 0 && worn[i].slot < 25 && !used[worn[i].slot]) ? worn[i].slot : -1;
      if (s < 0) {
        for (int k = 0; k < 25; k++) {
          if (!used[k]) { s = k; break; }
        }
      }
      if (s < 0) continue;
      used[s] = 1;

      void *bi = g_il2cpp.object_new(g_bi_cls);
      if (!bi) continue;
      g_fn_bi_ctor(bi, NULL);
      *(void **)((uint8_t *)bi + g_bi_off_cat) = g_il2cpp.string_new(worn[i].cat);
      *(int32_t *)((uint8_t *)bi + g_bi_off_id) = worn[i].id;
      if (g_bi_off_qty_fe) *(int32_t *)((uint8_t *)bi + g_bi_off_qty_fe) = 1;
      g_fn_eq_place(eq, bi, s, NULL);
    }

    int32_t aura_eid = g_fn_setbonus_aura(eq, 0, NULL);
    if (aura_eid >= 1)
      g_fn_charfx_spawnv4(aura_eid, body, 10000000.0f, NULL, NULL);
  }
}

/* -- 3C. Peace <-> Battle Stance Transition Animation (PlayerBattleMode.ApplyClips) -- */
typedef void  (*fn_pbm_apply_clips)(void *self, uint8_t battle, uint8_t shot, void *mi);
typedef void *(*fn_pbm_clip)(void *self, void *name_str, void *mi);
typedef void *(*fn_pbm_play_then)(void *self, void *shot_clip, void *shot_name, void *idle_clip, void *run_clip, void *mi);
typedef void *(*fn_mb_start_coro)(void *self, void *routine, void *mi);
typedef void  (*fn_anim_crossfade_sf)(void *anim, void *state_str, float duration, void *mi);

static fn_pbm_apply_clips   g_orig_pbm_apply_clips  = NULL;
static fn_pbm_clip          g_fn_pbm_clip           = NULL;
static fn_pbm_play_then     g_fn_pbm_play_then      = NULL;
static fn_mb_start_coro     g_fn_mb_start_coro      = NULL;
static fn_anim_crossfade_sf g_fn_anim_crossfade_sf  = NULL;
static fn_i32_0             g_fn_profile_clan       = NULL;
static size_t               g_pbm_off_skills        = 0;
static size_t               g_pbm_off_draw_co       = 0;
static size_t               g_pbm_off_applied_set   = 0;
static size_t               g_pbm_off_applied_gen   = 0;
static size_t               g_sr_off_animator       = 0;

static void hk_pbm_apply_clips(void *self, uint8_t battle, uint8_t shot, void *mi) {
  if (g_orig_pbm_apply_clips)
    g_orig_pbm_apply_clips(self, battle, shot, mi);

  if (!shot || !self || !g_pbm_off_draw_co || !g_pbm_off_applied_set) return;
  if (*(void *const *)((const uint8_t *)self + g_pbm_off_draw_co) != NULL) return;

  void *set_obj = *(void *const *)((const uint8_t *)self + g_pbm_off_applied_set);
  if (!set_obj) return;
  char set_buf[32];
  il2cpp_str_to_utf8(set_obj, set_buf, sizeof(set_buf));
  if (!set_buf[0]) return;

  int female = nd_is_player_female();
  if (g_pbm_off_applied_gen) {
    void *gen_obj = *(void *const *)((const uint8_t *)self + g_pbm_off_applied_gen);
    if (gen_obj) {
      char gbuf[32];
      il2cpp_str_to_utf8(gen_obj, gbuf, sizeof(gbuf));
      if (gbuf[0]) female = (strcmp(gbuf, "Female") == 0) ? 1 : 0;
    }
  }
  int32_t clan = g_fn_profile_clan ? g_fn_profile_clan(NULL) : 0;

  const char *shot_name = NULL;
  if (battle) {
    if (strcmp(set_buf, "sword") == 0) {
      shot_name = female ? "Wz_b_s_ready_d" : "Mz_b_s_ready_d";
    } else if (strcmp(set_buf, "long") == 0) {
      shot_name = female ? "Wi_b_b_stan02_a" : (clan == 3 ? "Mh_b_b_stan01_d" : "Mi_b_b_stan02_a");
    } else if (strcmp(set_buf, "short") == 0 || strcmp(set_buf, "axe") == 0) {
      if (female)
        shot_name = (clan == 2) ? "Wd_b_c_stan01_a" : (clan == 4) ? "Wi_b_c_stan01_a" : (clan == 6) ? "Wf_b_c_stan01_d" : "Wb_b_c_stan01_d";
      else
        shot_name = (clan == 4) ? "Mi_b_c_stan01_a" : (clan == 6) ? "Mf_b_c_stan01_d" : "Mb_b_c_stan01_d";
    } else {
      if (female)
        shot_name = (clan == 5) ? "We_a_x_stan02_d" : (clan == 6) ? "Wf_a_x_stan02_d" : "Wb_a_x_stan01_d";
      else
        shot_name = (clan == 3) ? "Mh_a_x_stan01_d" : (clan == 5) ? "Me_a_x_stan02_d" : (clan == 6) ? "Mf_a_x_stan02_d" : "Mb_a_x_stan01_d";
    }
  } else {
    if (strcmp(set_buf, "sword") == 0) {
      shot_name = female ? "Wz_b_s_ready_e" : "Mz_b_s_ready_e";
    } else {
      /* Non-sword weapons have no *_e sheathe clip in bundles: blend smoothly into Locomotion */
      if (g_pbm_off_skills && g_sr_off_animator && g_fn_anim_crossfade_sf && g_il2cpp.string_new) {
        void *sk = *(void *const *)((const uint8_t *)self + g_pbm_off_skills);
        void *anim = sk ? *(void *const *)((const uint8_t *)sk + g_sr_off_animator) : NULL;
        if (anim && (!g_fn_obj_alive || g_fn_obj_alive(anim, NULL)))
          g_fn_anim_crossfade_sf(anim, g_il2cpp.string_new("Locomotion"), 0.28f, NULL);
      }
      return;
    }
  }

  if (shot_name && g_fn_pbm_clip && g_fn_pbm_play_then && g_fn_mb_start_coro && g_il2cpp.string_new) {
    void *s_str = g_il2cpp.string_new(shot_name);
    void *clip = g_fn_pbm_clip(self, s_str, NULL);
    if (clip && (!g_fn_obj_alive || g_fn_obj_alive(clip, NULL))) {
      void *co_enum = g_fn_pbm_play_then(self, clip, s_str, NULL, NULL, NULL);
      if (co_enum) {
        void *coro = g_fn_mb_start_coro(self, co_enum, NULL);
        *(void **)((uint8_t *)self + g_pbm_off_draw_co) = coro;
      }
    }
  }
}

/* -- 3D. Offline NPC Shop Buy & Sell (NpcDialogWindow.DoBuy / DoSell -> NpcServices) -- */
typedef void *(*fn_npc_svc_buy)(void *player, void *entry, int32_t qty, int32_t shop_type, void *mi);
typedef void *(*fn_npc_svc_sell)(void *player, int32_t slot, int32_t qty, void *mi);

static fn_npc_svc_buy  g_fn_npc_svc_buy     = NULL;
static fn_npc_svc_sell g_fn_npc_svc_sell    = NULL;
static fn_msg_str      g_fn_ndw_msg         = NULL;
static fn_v_p          g_fn_ndw_refresh     = NULL;
static fn_v_0          g_fn_gs_money_pay    = NULL;
static fn_v_0          g_fn_gs_money_reward = NULL;
static size_t          g_ndw_off_player     = 0;
static size_t          g_ndw_off_shop_type  = 0;

typedef void (*fn_npc_open_trade)(void *self, void *list, int32_t shop_type, uint8_t gamble, void *mi);
static fn_npc_open_trade g_orig_npc_open_trade = NULL;

static void hk_npc_open_trade(void *self, void *list, int32_t shop_type, uint8_t gamble, void *mi) {
  if (list && shop_type == 0 && !gamble && g_il2cpp.object_get_class &&
      g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset &&
      g_il2cpp.class_get_method_from_name && g_il2cpp.object_new &&
      g_il2cpp.string_new && g_il2cpp.runtime_invoke) {
    static void  *s_list_cls = NULL;
    static void  *s_m_add = NULL;
    static size_t s_off_items = 0, s_off_size = 0;
    static void  *s_entry_cls = NULL;
    static size_t s_e_kind = 0, s_e_slot = 0, s_e_sid = 0, s_e_dbid = 0, s_e_id = 0;
    static size_t s_e_price = 0, s_e_sell = 0, s_e_cat = 0, s_e_name = 0;
    static int    s_e_state = 0;

    void *lcls = g_il2cpp.object_get_class(list);
    if (lcls && (s_list_cls != lcls || !s_m_add)) {
      void *fi = g_il2cpp.class_get_field_from_name(lcls, "_items");
      void *fs = g_il2cpp.class_get_field_from_name(lcls, "_size");
      s_off_items = fi ? g_il2cpp.field_get_offset(fi) : 0;
      s_off_size  = fs ? g_il2cpp.field_get_offset(fs) : 0;
      s_m_add     = g_il2cpp.class_get_method_from_name(lcls, "Add", 1);
      s_list_cls  = lcls;
    }

    if (s_off_items && s_off_size && s_m_add) {
      void *arr = *(void **)((uint8_t *)list + s_off_items);
      int32_t sz = *(int32_t *)((uint8_t *)list + s_off_size);
      if (arr && sz > 0 && sz < 512) {
        void **elems = (void **)((uint8_t *)arr + 0x20);
        void *e0 = NULL;
        for (int32_t i = 0; i < sz; i++) {
          if (elems[i]) { e0 = elems[i]; break; }
        }
        if (e0 && s_e_state == 0) {
          void *ec = g_il2cpp.object_get_class(e0);
          if (ec) {
            void *fk   = g_il2cpp.class_get_field_from_name(ec, "kind");
            void *fl   = g_il2cpp.class_get_field_from_name(ec, "slot");
            void *fsid = g_il2cpp.class_get_field_from_name(ec, "sid");
            void *fd   = g_il2cpp.class_get_field_from_name(ec, "dbid");
            void *fi   = g_il2cpp.class_get_field_from_name(ec, "id");
            void *fp   = g_il2cpp.class_get_field_from_name(ec, "price");
            void *fs   = g_il2cpp.class_get_field_from_name(ec, "sell");
            void *fc   = g_il2cpp.class_get_field_from_name(ec, "cat");
            void *fn   = g_il2cpp.class_get_field_from_name(ec, "name");
            if (fk && fl && fsid && fd && fi && fp && fs && fc && fn) {
              s_entry_cls = ec;
              s_e_kind  = g_il2cpp.field_get_offset(fk);
              s_e_slot  = g_il2cpp.field_get_offset(fl);
              s_e_sid   = g_il2cpp.field_get_offset(fsid);
              s_e_dbid  = g_il2cpp.field_get_offset(fd);
              s_e_id    = g_il2cpp.field_get_offset(fi);
              s_e_price = g_il2cpp.field_get_offset(fp);
              s_e_sell  = g_il2cpp.field_get_offset(fs);
              s_e_cat   = g_il2cpp.field_get_offset(fc);
              s_e_name  = g_il2cpp.field_get_offset(fn);
              s_e_state = 1;
            } else {
              LOGW("shop", "OpenTrade Entry missing expected fields");
              s_e_state = -1;
            }
          }
        }
        if (s_e_state == 1 && s_entry_cls) {
          int already = 0;
          for (int32_t i = 0; i < sz; i++) {
            void *ei = elems[i];
            if (!ei) continue;
            int32_t dbid = *(int32_t *)((uint8_t *)ei + s_e_dbid);
            if (dbid != 451) continue;
            void *cs = *(void **)((uint8_t *)ei + s_e_cat);
            char cb[32] = "";
            il2cpp_str_to_utf8(cs, cb, sizeof(cb));
            if (strcmp(cb, "Potion") == 0) { already = 1; break; }
          }
          if (!already) {
            static const struct {
              const char *cat;
              int32_t id;
              int32_t price;
              int32_t sell;
              const char *name;
            } k_shop_add[3] = {
              { "Potion",   451,  5000,  1000, "Hồn năng" },
              { "Resource", 2529, 25000, 5000, "Hồn Năng Cầu" },
              { "Life",     102,  50000, 10000, "Đồ giám khuếch trương phù" },
            };
            for (int k = 0; k < 3; k++) {
              void *ent = g_il2cpp.object_new(s_entry_cls);
              if (!ent) continue;
              *(void **)((uint8_t *)ent + s_e_kind)    = g_il2cpp.string_new("item");
              *(int32_t *)((uint8_t *)ent + s_e_slot)  = sz + k;
              *(int32_t *)((uint8_t *)ent + s_e_sid)   = k_shop_add[k].id; /* Entry.IsEmpty requires sid >= 1 when kind=="item" */
              *(int32_t *)((uint8_t *)ent + s_e_dbid)  = k_shop_add[k].id;
              *(int32_t *)((uint8_t *)ent + s_e_id)    = k_shop_add[k].id;
              *(int32_t *)((uint8_t *)ent + s_e_price) = k_shop_add[k].price;
              *(int32_t *)((uint8_t *)ent + s_e_sell)  = k_shop_add[k].sell;
              *(void **)((uint8_t *)ent + s_e_cat)     = g_il2cpp.string_new(k_shop_add[k].cat);
              *(void **)((uint8_t *)ent + s_e_name)    = g_il2cpp.string_new(k_shop_add[k].name);
              void *args[1] = { ent };
              void *exc = NULL;
              g_il2cpp.runtime_invoke(s_m_add, list, args, &exc);
            }
            LOGI("shop", "OpenTrade injected 3 pet/gallery items (shopType=%d orig_sz=%d)", shop_type, sz);
          }
        }
      }
    }
  }
  if (g_orig_npc_open_trade) g_orig_npc_open_trade(self, list, shop_type, gamble, mi);
}

static void hk_npc_do_buy(void *self, void *entry, int32_t qty, void *mi) {
  (void)mi;
  if (!self || !g_fn_npc_svc_buy) return;
  void *player = g_ndw_off_player ? *(void **)((uint8_t *)self + g_ndw_off_player) : NULL;
  int32_t stype = g_ndw_off_shop_type ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_shop_type) : 0;
  void *err = g_fn_npc_svc_buy(player, entry, qty, stype, NULL);
  if (err && il2cpp_str_len(err) > 0) {
    if (g_fn_gs_error) g_fn_gs_error(NULL);
    if (g_fn_ndw_msg)  g_fn_ndw_msg(err, NULL);
  } else {
    if (g_fn_gs_money_pay) g_fn_gs_money_pay(NULL);
    if (g_fn_ndw_refresh)  g_fn_ndw_refresh(self, NULL);
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  }
}

static void hk_npc_do_sell(void *self, int32_t slot, int32_t qty, void *mi) {
  (void)mi;
  if (!self || !g_fn_npc_svc_sell) return;
  void *player = g_ndw_off_player ? *(void **)((uint8_t *)self + g_ndw_off_player) : NULL;
  void *err = g_fn_npc_svc_sell(player, slot, qty, NULL);
  if (err && il2cpp_str_len(err) > 0) {
    if (g_fn_gs_error) g_fn_gs_error(NULL);
    if (g_fn_ndw_msg)  g_fn_ndw_msg(err, NULL);
  } else {
    if (g_fn_gs_money_reward) g_fn_gs_money_reward(NULL);
    if (g_fn_ndw_refresh)     g_fn_ndw_refresh(self, NULL);
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  }
}

/* -- 3E. Offline Clan Donation (NpcDialogWindow.<DrawDonate>b__2 -> NpcServices.Donate / DonateItem) -- */
typedef void   *(*fn_npc_svc_donate)(void *player, int64_t gold, void *mi);
typedef void   *(*fn_npc_svc_donate_item)(void *player, int32_t slot, int32_t count, void *mi);
typedef int32_t (*fn_npc_get_contrib)(void *mi);

static fn_npc_svc_donate      g_fn_npc_svc_donate      = NULL;
static fn_npc_svc_donate_item g_fn_npc_svc_donate_item = NULL;
static fn_npc_get_contrib     g_fn_npc_get_contrib     = NULL;
static fn_v_p                 g_orig_npc_donate_submit = NULL;
static size_t                 g_dc36_off_this          = 24;
static size_t                 g_ndw_off_don_slot       = 80;
static size_t                 g_ndw_off_don_count      = 84;
static size_t                 g_ndw_off_don_gold       = 88;

static void hk_npc_donate_submit(void *disp, void *mi) {
  void *w = (disp && g_dc36_off_this) ? *(void **)((uint8_t *)disp + g_dc36_off_this) : NULL;
  if (!w) return;

  void *player  = g_ndw_off_player ? *(void **)((uint8_t *)w + g_ndw_off_player) : NULL;
  int64_t gold  = *(const int64_t *)((const uint8_t *)w + g_ndw_off_don_gold);
  int32_t slot  = *(const int32_t *)((const uint8_t *)w + g_ndw_off_don_slot);
  int32_t count = *(const int32_t *)((const uint8_t *)w + g_ndw_off_don_count);

  if (gold >= 1 && g_fn_npc_svc_donate) {
    *(int64_t *)((uint8_t *)w + g_ndw_off_don_gold) = 0;
    int32_t before = g_fn_npc_get_contrib ? g_fn_npc_get_contrib(NULL) : 0;
    void *msg = g_fn_npc_svc_donate(player, gold, NULL);
    int32_t after = g_fn_npc_get_contrib ? g_fn_npc_get_contrib(NULL) : before;
    if (after > before) {
      if (g_fn_gs_money_pay)     g_fn_gs_money_pay(NULL);
      if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    } else {
      if (g_fn_gs_error) g_fn_gs_error(NULL);
      if ((!msg || il2cpp_str_len(msg) == 0) && g_il2cpp.string_new)
        msg = g_il2cpp.string_new("Cần đóng góp ít nhất 5 lượng.");
    }
    if (msg && il2cpp_str_len(msg) > 0 && g_fn_ndw_msg)
      g_fn_ndw_msg(msg, NULL);
    if (g_fn_ndw_refresh) g_fn_ndw_refresh(w, NULL);
    LOGI("il2cpp", "Offline Donate gold=%lld contrib=%d->%d", (long long)gold, before, after);
    return;
  }

  if (slot >= 0 && g_fn_npc_svc_donate_item) {
    *(int32_t *)((uint8_t *)w + g_ndw_off_don_slot) = -1;
    int32_t before = g_fn_npc_get_contrib ? g_fn_npc_get_contrib(NULL) : 0;
    void *msg = g_fn_npc_svc_donate_item(player, slot, count, NULL);
    int32_t after = g_fn_npc_get_contrib ? g_fn_npc_get_contrib(NULL) : before;
    if (after > before) {
      if (g_fn_gs_money_pay) g_fn_gs_money_pay(NULL);
    } else {
      if (g_fn_gs_error) g_fn_gs_error(NULL);
    }
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
    if (msg && il2cpp_str_len(msg) > 0 && g_fn_ndw_msg)
      g_fn_ndw_msg(msg, NULL);
    if (g_fn_ndw_refresh) g_fn_ndw_refresh(w, NULL);
    LOGI("il2cpp", "Offline DonateItem slot=%d count=%d contrib=%d->%d", slot, count, before, after);
    return;
  }

  if (g_orig_npc_donate_submit)
    g_orig_npc_donate_submit(disp, mi);
}

/* -- 3J. BaVuongDong Floor 3->4 WarpDoor Dest Fix + Offline Blacksmith Refine (Weapon/Cloth/Seal) -- */
typedef void    (*fn_warpdoor_use)(void *self, void *player, void *mi);
static fn_warpdoor_use g_orig_warpdoor_use = NULL;
static size_t g_wd_off_inside  = 0;
static size_t g_wd_off_outside = 0;
static size_t g_wd_off_iyaw    = 0;
static size_t g_wd_off_oyaw    = 0;

static void hk_warpdoor_use(void *self, void *player, void *mi) {
  if (self && g_wd_off_inside && g_wd_off_outside) {
    float *in_d  = (float *)((uint8_t *)self + g_wd_off_inside);
    float *out_d = (float *)((uint8_t *)self + g_wd_off_outside);
    if (fabsf(in_d[0] - 159.81f) < 1.5f &&
        fabsf(in_d[1] - 53.23f)  < 2.0f &&
        fabsf(in_d[2] - (-62.37f)) < 1.5f) {
      in_d[0] = 155.5f;  in_d[1] = 50.2f;  in_d[2] = -47.0f;
      out_d[0] = 155.5f; out_d[1] = 50.2f; out_d[2] = -47.0f;
      if (g_wd_off_iyaw) *(float *)((uint8_t *)self + g_wd_off_iyaw) = 0.0f;
      if (g_wd_off_oyaw) *(float *)((uint8_t *)self + g_wd_off_oyaw) = 0.0f;
      LOGI("warp", "Patched BaVuongDong 3F->4F WarpDoor dest -> (155.5, 50.2, -47.0)");
    }
  }
  if (g_orig_warpdoor_use)
    g_orig_warpdoor_use(self, player, mi);
}

typedef void   *(*fn_p_p_mi)(void *self, void *mi);
typedef void    (*fn_v_p_mi)(void *self, void *mi);
typedef void   *(*fn_ndw_refine_gauge)(void *self, int32_t res, void *msg, void *apply_cb, void *mi);
typedef void   *(*fn_ndw_cloth_gauge)(void *self, int32_t res, void *msg, void *apply_cb, int32_t blood, void *mi);
typedef void   *(*fn_ndw_fmte)(int32_t eod, int32_t d, void *s, void *mi);
typedef void    (*fn_ndw_seal_done)(void *self, uint8_t expand, void *it, int32_t slots_before, void *mi);
typedef void    (*fn_ndw_cloth_run)(void *self, void *row, int32_t branch, void *mi);
typedef void    (*fn_ndw_seal_run)(void *self, uint8_t expand, int32_t price, void *mi);
typedef int32_t (*fn_rs_refine)(void *pi, int32_t wslot, int32_t mslot, void **out_msg, void *mi);
typedef uint8_t (*fn_bi_empty)(void *it, void *mi);
typedef void   *(*fn_bi_clone)(void *it, void *mi);
typedef void    (*fn_inv_remove_at)(void *inv, int32_t slot, int32_t qty, void *mi);
typedef void    (*fn_inv_touch)(void *inv, void *mi);
typedef uint8_t (*fn_wallet_spend)(void *w, int64_t cost, void *mi);
typedef void   *(*fn_svc_item_name1)(void *it, void *mi);
typedef void   *(*fn_sr_run)(void *job, void *mi);
typedef int32_t (*fn_seal_i32_1)(void *it, void *mi);
typedef uint8_t (*fn_seal_expand)(void *rng, void *it, int32_t kind, void **out_err, void *mi);
typedef uint8_t (*fn_seal_roll)(void *rng, void *it, int32_t slot, int32_t tier, void *mi);
typedef void    (*fn_ndw_fail)(void *self, void *msg, void *mi);
typedef void    (*fn_rfok_b1)(void *disp, void *mi);

static fn_rfok_b1          g_orig_ndw_rfok_b1      = NULL;
static fn_ndw_cloth_run    g_orig_ndw_cloth_run    = NULL;
static fn_ndw_seal_run     g_orig_ndw_seal_run     = NULL;

static fn_p_p_mi           g_fn_ndw_get_items      = NULL;
static fn_v_p_mi           g_fn_ndw_draw_refine    = NULL;
static fn_v_p_mi           g_fn_ndw_draw_inv       = NULL;
static fn_ndw_fail         g_fn_ndw_fail           = NULL;
static fn_ndw_refine_gauge g_fn_ndw_refine_gauge   = NULL;
static fn_ndw_cloth_gauge  g_fn_ndw_cloth_gauge    = NULL;
static fn_ndw_fmte         g_fn_ndw_fmte           = NULL;
static fn_ndw_seal_done    g_fn_ndw_seal_done      = NULL;
static fn_rs_refine        g_fn_rs_refine          = NULL;
static fn_cloth_roll       g_fn_cloth_roll_entry   = NULL;
static fn_bi_empty         g_fn_bi_is_empty        = NULL;
static fn_bi_clone         g_fn_bi_clone           = NULL;
static fn_inv_remove_at    g_fn_inv_remove_at      = NULL;
static fn_inv_touch        g_fn_inv_touch          = NULL;
static fn_wallet_spend     g_fn_wallet_try_spend   = NULL;
static fn_svc_item_name1   g_fn_svc_item_name1     = NULL;
static fn_sr_run           g_fn_sr_run             = NULL;
static fn_seal_i32_1       g_fn_seal_slots         = NULL;
static fn_seal_i32_1       g_fn_seal_jade_tier     = NULL;
static fn_seal_i32_1       g_fn_seal_stone_kind    = NULL;
static fn_seal_expand      g_fn_seal_expand        = NULL;
static fn_seal_roll        g_fn_seal_roll          = NULL;

static void  *g_cloth_refine_cls   = NULL;
static void  *g_cloth_lost_fld     = NULL;
static void  *g_rf_random_cls      = NULL;
static void  *g_rf_random_ctor     = NULL;

static size_t g_dc140_off_this     = 0;
static size_t g_dc140_off_w        = 0;
static size_t g_ndw_off_rf_weapon  = 0;
static size_t g_ndw_off_rf_mat     = 0;
static size_t g_ndw_off_rf_mode    = 0;
static size_t g_ndw_off_rf_frozen  = 0;
static size_t g_ndw_off_cr_item    = 0;
static size_t g_ndw_off_cr_mat     = 0;
static size_t g_ndw_off_cr_prot    = 0;
static size_t g_ndw_off_cr_busy    = 0;
static size_t g_ndw_off_cr_rng     = 0;
static size_t g_ndw_off_sl_item    = 0;
static size_t g_ndw_off_sl_mat     = 0;
static size_t g_ndw_off_sl_slot    = 0;
static size_t g_ndw_off_sl_busy    = 0;
static size_t g_rf_pi_off_bag      = 0;
static size_t g_rf_pi_off_purse    = 0;
static size_t g_rf_inv_off_slots   = 0;
static size_t g_rf_wallet_off_gold = 0;
static size_t g_rf_bi_off_qty      = 0;
static size_t g_crow_off_level     = 0;
static size_t g_crow_off_succ      = 0;
static size_t g_crow_off_price     = 0;
static size_t g_crow_off_blood     = 0;

static void *nd_rf_ensure_rng(void *ndw) {
  if (!ndw || !g_ndw_off_cr_rng) return NULL;
  void *rng = *(void **)((uint8_t *)ndw + g_ndw_off_cr_rng);
  if (rng) return rng;
  if (!g_rf_random_cls || !g_rf_random_ctor || !g_il2cpp.object_new || !g_il2cpp.runtime_invoke)
    return NULL;
  rng = g_il2cpp.object_new(g_rf_random_cls);
  if (!rng) return NULL;
  void *exc = NULL;
  g_il2cpp.runtime_invoke(g_rf_random_ctor, rng, NULL, &exc);
  if (exc) return NULL;
  *(void **)((uint8_t *)ndw + g_ndw_off_cr_rng) = rng;
  if (g_il2cpp.gc_wbarrier_set_field)
    g_il2cpp.gc_wbarrier_set_field(ndw, (void **)((uint8_t *)ndw + g_ndw_off_cr_rng), rng);
  return rng;
}

static void *nd_rf_slot_item(void *bag, int32_t slot) {
  if (!bag || !g_rf_inv_off_slots || slot < 0) return NULL;
  void *arr = *(void **)((uint8_t *)bag + g_rf_inv_off_slots);
  if (!arr) return NULL;
  int32_t len = *(const int32_t *)((const uint8_t *)arr + 24);
  if (slot >= len) return NULL;
  return *(void **)((uint8_t *)arr + 32 + (size_t)slot * 8);
}

static void *nd_rf_fmt_int(void *tmpl_str, int32_t val) {
  if (!tmpl_str || !g_il2cpp.string_new) return tmpl_str;
  char src[512];
  src[0] = '\0';
  il2cpp_str_to_utf8(tmpl_str, src, sizeof(src));
  if (!src[0]) return tmpl_str;
  char vbuf[32];
  snprintf(vbuf, sizeof(vbuf), "%d", val);
  char out[640];
  size_t oi = 0;
  for (size_t i = 0; src[i] && oi + 1 < sizeof(out); ) {
    if (src[i] == '{' && src[i + 1] == '0' && src[i + 2] == '}') {
      for (size_t k = 0; vbuf[k] && oi + 1 < sizeof(out); k++) out[oi++] = vbuf[k];
      i += 3;
    } else if (src[i] == '%' && src[i + 1] == 'd') {
      for (size_t k = 0; vbuf[k] && oi + 1 < sizeof(out); k++) out[oi++] = vbuf[k];
      i += 2;
    } else {
      out[oi++] = src[i++];
    }
  }
  out[oi] = '\0';
  return g_il2cpp.string_new(out);
}

static void *nd_rf_concat_nl(void *a, void *b) {
  if (!a || !g_il2cpp.string_new) return b ? b : a;
  if (!b) return a;
  char sa[512], sb[512], out[1040];
  sa[0] = '\0'; sb[0] = '\0';
  il2cpp_str_to_utf8(a, sa, sizeof(sa));
  il2cpp_str_to_utf8(b, sb, sizeof(sb));
  snprintf(out, sizeof(out), "%s\n%s", sa, sb);
  return g_il2cpp.string_new(out);
}

static void hk_ndw_rfok_b1(void *disp, void *mi) {
  (void)mi;
  if (!disp || !g_dc140_off_this || !g_dc140_off_w) return;
  void *self = *(void **)((uint8_t *)disp + g_dc140_off_this);
  void *w    = *(void **)((uint8_t *)disp + g_dc140_off_w);
  if (!self || !w || !g_fn_rs_refine || !g_fn_ndw_get_items) return;

  if (g_fn_bi_clone && g_ndw_off_rf_frozen) {
    void *cloned = g_fn_bi_clone(w, NULL);
    *(void **)((uint8_t *)self + g_ndw_off_rf_frozen) = cloned;
    if (g_il2cpp.gc_wbarrier_set_field)
      g_il2cpp.gc_wbarrier_set_field(self, (void **)((uint8_t *)self + g_ndw_off_rf_frozen), cloned);
  }
  if (g_ndw_off_rf_mode)
    *(int32_t *)((uint8_t *)self + g_ndw_off_rf_mode) = 5;
  if (g_fn_ndw_draw_refine)
    g_fn_ndw_draw_refine(self, NULL);

  void *pi = g_fn_ndw_get_items(self, NULL);
  int32_t wslot = g_ndw_off_rf_weapon ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_rf_weapon) : -1;
  int32_t mslot = g_ndw_off_rf_mat    ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_rf_mat)    : -1;

  void *msg = NULL;
  int32_t res = g_fn_rs_refine(pi, wslot, mslot, &msg, NULL);
  if (res == 0) {
    if (g_fn_gs_error) g_fn_gs_error(NULL);
    if (msg && il2cpp_str_len(msg) > 0 && g_fn_ndw_msg)
      g_fn_ndw_msg(msg, NULL);
    if (g_ndw_off_rf_frozen)
      *(void **)((uint8_t *)self + g_ndw_off_rf_frozen) = NULL;
    if (g_ndw_off_rf_mode)
      *(int32_t *)((uint8_t *)self + g_ndw_off_rf_mode) = 0;
    if (g_ndw_off_rf_weapon)
      *(int32_t *)((uint8_t *)self + g_ndw_off_rf_weapon) = -1;
    if (g_ndw_off_rf_mat)
      *(int32_t *)((uint8_t *)self + g_ndw_off_rf_mat) = -1;
    if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);
    if (g_fn_ndw_draw_inv)    g_fn_ndw_draw_inv(self, NULL);
    LOGI("refine", "Weapon offline failed (res=0) wslot=%d mslot=%d", wslot, mslot);
    return;
  }

  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  if (g_fn_ndw_refine_gauge && g_fn_sr_run) {
    void *job = g_fn_ndw_refine_gauge(self, res, msg, NULL, NULL);
    if (job) g_fn_sr_run(job, NULL);
  } else {
    if (g_ndw_off_rf_frozen) *(void **)((uint8_t *)self + g_ndw_off_rf_frozen) = NULL;
    if (g_ndw_off_rf_mode)   *(int32_t *)((uint8_t *)self + g_ndw_off_rf_mode) = 1;
    if (g_ndw_off_rf_mat)    *(int32_t *)((uint8_t *)self + g_ndw_off_rf_mat) = -1;
    if (res == 3 && g_ndw_off_rf_weapon)
      *(int32_t *)((uint8_t *)self + g_ndw_off_rf_weapon) = -1;
    if (msg && il2cpp_str_len(msg) > 0 && g_fn_ndw_msg) g_fn_ndw_msg(msg, NULL);
    if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);
    if (g_fn_ndw_draw_inv)    g_fn_ndw_draw_inv(self, NULL);
  }
  LOGI("refine", "Weapon offline res=%d wslot=%d mslot=%d", res, wslot, mslot);
}

static void hk_ndw_cloth_run(void *self, void *row, int32_t branch, void *mi) {
  (void)mi;
  if (!self || !row || !g_fn_ndw_get_items || !g_fn_cloth_roll_entry) return;
  void *pi = g_fn_ndw_get_items(self, NULL);
  void *bag   = (pi && g_rf_pi_off_bag)   ? *(void **)((uint8_t *)pi + g_rf_pi_off_bag)   : NULL;
  void *purse = (pi && g_rf_pi_off_purse) ? *(void **)((uint8_t *)pi + g_rf_pi_off_purse) : NULL;
  int32_t islot = g_ndw_off_cr_item ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_cr_item) : -1;
  int32_t mslot = g_ndw_off_cr_mat  ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_cr_mat)  : -1;
  int32_t pslot = g_ndw_off_cr_prot ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_cr_prot) : -1;

  void *it  = nd_rf_slot_item(bag, islot);
  void *mat = nd_rf_slot_item(bag, mslot);
  if (!it || (g_fn_bi_is_empty && g_fn_bi_is_empty(it, NULL)) ||
      !mat || (g_fn_bi_is_empty && g_fn_bi_is_empty(mat, NULL))) {
    void *err = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(4791, NULL) : NULL;
    if (g_fn_ndw_fail) g_fn_ndw_fail(self, err, NULL);
    return;
  }

  if (g_ndw_off_cr_busy) *(uint8_t *)((uint8_t *)self + g_ndw_off_cr_busy) = 1;
  if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);

  int32_t level = g_crow_off_level ? *(const int32_t *)((const uint8_t *)row + g_crow_off_level) : 0;
  int32_t succ  = g_crow_off_succ  ? *(const int32_t *)((const uint8_t *)row + g_crow_off_succ)  : 0;
  int32_t price = g_crow_off_price ? *(const int32_t *)((const uint8_t *)row + g_crow_off_price) : 0;
  int32_t blood = g_crow_off_blood ? *(const int32_t *)((const uint8_t *)row + g_crow_off_blood) : 0;

  int64_t gold = (purse && g_rf_wallet_off_gold) ? *(const int64_t *)((const uint8_t *)purse + g_rf_wallet_off_gold) : 0;
  if (!purse || gold < (int64_t)price) {
    void *err = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(1761, NULL) : NULL;
    if (g_fn_ndw_fail) g_fn_ndw_fail(self, err, NULL);
    return;
  }

  if (g_fn_wallet_try_spend && price > 0) g_fn_wallet_try_spend(purse, (int64_t)price, NULL);
  if (g_fn_inv_remove_at) g_fn_inv_remove_at(bag, mslot, 1, NULL);

  uint8_t use_prot = (pslot >= 0 && succ <= 999999) ? 1u : 0u;
  if (use_prot && g_fn_inv_remove_at)
    g_fn_inv_remove_at(bag, pslot, 1, NULL);

  void *rng = nd_rf_ensure_rng(self);
  int32_t res = g_fn_cloth_roll_entry(rng, it, branch, use_prot, NULL);
  if (res == 0) {
    void *err = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(4791, NULL) : NULL;
    if (g_fn_ndw_fail) g_fn_ndw_fail(self, err, NULL);
    return;
  }

  void *msg = NULL;
  if (res == 1) {
    void *t = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(1764, NULL) : NULL;
    msg = nd_rf_fmt_int(t, level);
  } else if (res == 2) {
    void *t = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(4762, NULL) : NULL;
    msg = nd_rf_fmt_int(t, level);
  } else if (res == 3) {
    void *t = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(4763, NULL) : NULL;
    msg = nd_rf_fmt_int(t, level);
  } else if (res == 4) {
    if (g_fn_bi_clone && g_cloth_lost_fld && g_il2cpp.field_static_set_value) {
      void *lost = g_fn_bi_clone(it, NULL);
      if (lost && g_rf_bi_off_qty) *(int32_t *)((uint8_t *)lost + g_rf_bi_off_qty) = 1;
      if (g_cloth_refine_cls && g_il2cpp.runtime_class_init)
        g_il2cpp.runtime_class_init(g_cloth_refine_cls);
      g_il2cpp.field_static_set_value(g_cloth_lost_fld, lost);
    }
    void *iname = g_fn_svc_item_name1 ? g_fn_svc_item_name1(it, NULL) : NULL;
    if (g_fn_ndw_fmte) msg = g_fn_ndw_fmte(1765, level, iname, NULL);
    if (blood > 0 && g_fn_inv_add5 && g_il2cpp.string_new) {
      g_fn_inv_add5(bag, g_il2cpp.string_new("Resource"), 19, blood, 0, -1, NULL);
      void *bt = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(1766, NULL) : NULL;
      msg = nd_rf_concat_nl(msg, nd_rf_fmt_int(bt, blood));
    }
    int32_t cnt = g_rf_bi_off_qty ? *(const int32_t *)((const uint8_t *)it + g_rf_bi_off_qty) : 1;
    if (cnt < 1) cnt = 1;
    if (g_fn_inv_remove_at) g_fn_inv_remove_at(bag, islot, cnt, NULL);
  }

  if (g_fn_inv_touch) g_fn_inv_touch(bag, NULL);
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);

  if (g_fn_ndw_cloth_gauge && g_fn_sr_run) {
    void *job = g_fn_ndw_cloth_gauge(self, res, msg, NULL, blood, NULL);
    if (job) g_fn_sr_run(job, NULL);
  } else {
    if (g_ndw_off_cr_busy) *(uint8_t *)((uint8_t *)self + g_ndw_off_cr_busy) = 0;
    if (msg && il2cpp_str_len(msg) > 0 && g_fn_ndw_msg) g_fn_ndw_msg(msg, NULL);
    if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);
    if (g_fn_ndw_draw_inv)    g_fn_ndw_draw_inv(self, NULL);
  }
  LOGI("refine", "Cloth offline res=%d level=%d branch=%d prot=%u", res, level, branch, use_prot);
}

static void hk_ndw_seal_run(void *self, uint8_t expand, int32_t price, void *mi) {
  (void)mi;
  if (!self || !g_fn_ndw_get_items) return;
  void *pi = g_fn_ndw_get_items(self, NULL);
  void *bag   = (pi && g_rf_pi_off_bag)   ? *(void **)((uint8_t *)pi + g_rf_pi_off_bag)   : NULL;
  void *purse = (pi && g_rf_pi_off_purse) ? *(void **)((uint8_t *)pi + g_rf_pi_off_purse) : NULL;
  int32_t islot = g_ndw_off_sl_item ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_sl_item) : -1;
  int32_t mslot = g_ndw_off_sl_mat  ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_sl_mat)  : -1;
  int32_t sslot = g_ndw_off_sl_slot ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_sl_slot) : 0;

  void *it  = nd_rf_slot_item(bag, islot);
  void *mat = nd_rf_slot_item(bag, mslot);
  if (!it || (g_fn_bi_is_empty && g_fn_bi_is_empty(it, NULL)) ||
      !mat || (g_fn_bi_is_empty && g_fn_bi_is_empty(mat, NULL))) {
    if (g_ndw_off_sl_busy) *(uint8_t *)((uint8_t *)self + g_ndw_off_sl_busy) = 0;
    if (g_fn_gs_error) g_fn_gs_error(NULL);
    if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);
    return;
  }

  if (g_ndw_off_sl_busy) *(uint8_t *)((uint8_t *)self + g_ndw_off_sl_busy) = 1;
  if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);

  int64_t gold = (purse && g_rf_wallet_off_gold) ? *(const int64_t *)((const uint8_t *)purse + g_rf_wallet_off_gold) : 0;
  if (!purse || gold < (int64_t)price) {
    if (g_ndw_off_sl_busy) *(uint8_t *)((uint8_t *)self + g_ndw_off_sl_busy) = 0;
    if (g_fn_gs_error) g_fn_gs_error(NULL);
    void *err = g_fn_orig_ui_eod ? g_fn_orig_ui_eod(1761, NULL) : NULL;
    if (err && g_fn_ndw_msg) g_fn_ndw_msg(err, NULL);
    if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);
    return;
  }

  int32_t slots_before = g_fn_seal_slots ? g_fn_seal_slots(it, NULL) : 0;
  void *rng = nd_rf_ensure_rng(self);

  if (expand) {
    int32_t kind = g_fn_seal_stone_kind ? g_fn_seal_stone_kind(mat, NULL) : 0;
    if (g_fn_wallet_try_spend && price > 0) g_fn_wallet_try_spend(purse, (int64_t)price, NULL);
    if (g_fn_inv_remove_at) g_fn_inv_remove_at(bag, mslot, 1, NULL);
    void *err = NULL;
    if (g_fn_seal_expand) g_fn_seal_expand(rng, it, kind, &err, NULL);
    if (err && il2cpp_str_len(err) > 0 && g_fn_ndw_msg) g_fn_ndw_msg(err, NULL);
  } else {
    int32_t tier = g_fn_seal_jade_tier ? g_fn_seal_jade_tier(mat, NULL) : 0;
    if (g_fn_wallet_try_spend && price > 0) g_fn_wallet_try_spend(purse, (int64_t)price, NULL);
    if (g_fn_inv_remove_at) g_fn_inv_remove_at(bag, mslot, 1, NULL);
    if (g_fn_seal_roll) g_fn_seal_roll(rng, it, sslot, tier, NULL);
  }

  if (g_fn_inv_touch) g_fn_inv_touch(bag, NULL);
  if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);

  if (g_ndw_off_sl_busy) *(uint8_t *)((uint8_t *)self + g_ndw_off_sl_busy) = 0;
  if (g_ndw_off_sl_mat)  *(int32_t *)((uint8_t *)self + g_ndw_off_sl_mat) = -1;
  if (g_fn_ndw_seal_done)   g_fn_ndw_seal_done(self, expand, it, slots_before, NULL);
  if (g_fn_ndw_draw_refine) g_fn_ndw_draw_refine(self, NULL);
  if (g_fn_ndw_draw_inv)    g_fn_ndw_draw_inv(self, NULL);
  LOGI("refine", "Seal offline expand=%u price=%d slotsBefore=%d", expand, price, slots_before);
}

/* -- 3G. Missing WeaponAttach/ClassPoints Entries (IDs 452, 1654..1680) + NPC Heal/Repair SFX -- */
typedef struct {
  int32_t     id;
  const char *glb;
  const char *motion;
  uint8_t     need_combat;
  int32_t     crit;
  int32_t     acc;
  int32_t     bal;
  int32_t     b1;
  int32_t     snd;
  int32_t     wt;
} NdMissingWeaponSpec;

static const NdMissingWeaponSpec k_missing_weapons[28] = {
  {  452, "mitem_wea_w20_001.glb", "fist",  0,    0,   0,  0, 0,  0, 0 },
  { 1654, "mitem_wea_w1_007.glb",  "sword", 1, 1700,  -7, 25, 0, 28, 0 },
  { 1655, "mitem_wea_w2_007.glb",  "short", 1, 1700,  -7, 25, 0, 11, 1 },
  { 1656, "mitem_wea_w3_007.glb",  "short", 1, 1700,  -7, 25, 0, 24, 2 },
  { 1657, "mitem_wea_w5_007.glb",  "fist",  1, 1700,  -7, 25, 0,  4, 4 },
  { 1658, "mitem_wea_w6_007.glb",  "short", 1, 1700,  -7, 25, 0, 18, 5 },
  { 1659, "mitem_wea_w7_007.glb",  "axe",   1, 1700,  -7, 25, 0, 13, 6 },
  { 1660, "mitem_wea_w22_007.glb", "short", 1, 1700,  -7, 25, 0, 11, 7 },
  { 1661, "mitem_wea_w9_007.glb",  "long",  1, 1700,  -7, 25, 1, 21, 1 },
  { 1662, "mitem_wea_w10_007.glb", "long",  1, 1700,  -7, 25, 1,  2, 2 },
  { 1663, "mitem_wea_w23_001.glb", "fist",  1, 1700,   0, 25, 5,  0, 0 },
  { 1664, "mitem_wea_w1_011.glb",  "sword", 1, 1700, -11, 25, 0, 28, 0 },
  { 1665, "mitem_wea_w2_011.glb",  "short", 1, 1700, -11, 25, 0, 11, 1 },
  { 1666, "mitem_wea_w3_011.glb",  "short", 1, 1700, -11, 25, 0, 24, 2 },
  { 1667, "mitem_wea_w5_011.glb",  "fist",  1, 1700, -11, 25, 0,  4, 4 },
  { 1668, "mitem_wea_w6_011.glb",  "short", 1, 1700, -11, 25, 0, 18, 5 },
  { 1669, "mitem_wea_w7_011.glb",  "axe",   1, 1700, -11, 25, 0, 13, 6 },
  { 1670, "mitem_wea_w22_011.glb", "short", 1, 1700, -11, 25, 0, 11, 7 },
  { 1671, "mitem_wea_w9_011.glb",  "long",  1, 1700, -11, 25, 1, 21, 1 },
  { 1672, "mitem_wea_w10_011.glb", "long",  1, 1700, -11, 25, 1,  2, 2 },
  { 1673, "mitem_wea_w23_001.glb", "fist",  1, 1700,   0, 25, 5,  0, 0 },
  { 1674, "mitem_wea_w1_015.glb",  "sword", 1, 1700, -15, 25, 0, 28, 0 },
  { 1675, "mitem_wea_w2_015.glb",  "short", 1, 1700, -15, 25, 0, 11, 1 },
  { 1676, "mitem_wea_w3_015.glb",  "short", 1, 1700, -15, 25, 0, 24, 2 },
  { 1677, "mitem_wea_w5_015.glb",  "fist",  1, 1700, -15, 25, 0,  4, 4 },
  { 1678, "mitem_wea_w6_015.glb",  "short", 1, 1700, -15, 25, 0, 18, 5 },
  { 1679, "mitem_wea_w7_015.glb",  "axe",   1, 1700, -15, 25, 0, 13, 6 },
  { 1680, "mitem_wea_w22_015.glb", "short", 1, 1700, -15, 25, 0, 11, 7 },
};

typedef void *(*fn_wpn_lookup)(int32_t item_id, void *mi);
static fn_wpn_lookup g_orig_wa_lookup        = NULL;
static fn_wpn_lookup g_orig_cp_weapon_fields = NULL;

static void  *g_wa_entry_cls     = NULL;
static size_t g_wa_off_cat       = 0;
static size_t g_wa_off_id        = 0;
static size_t g_wa_off_glb       = 0;
static size_t g_wa_off_mset      = 0;
static void  *g_wa_entry_cache[28] = { NULL };
static void  *g_wa_entry_gc[28]    = { NULL };

static void  *g_cp_wpn_cls       = NULL;
static size_t g_cp_off_id        = 0;
static size_t g_cp_off_crit      = 0;
static size_t g_cp_off_acc       = 0;
static size_t g_cp_off_bal       = 0;
static size_t g_cp_off_b1        = 0;
static size_t g_cp_off_snd       = 0;
static size_t g_cp_off_wt        = 0;
static void  *g_cp_wpn_cache[28] = { NULL };
static void  *g_cp_wpn_gc[28]    = { NULL };

static int nd_find_missing_weapon_idx(int32_t id) {
  if (id == 452) return 0;
  if (id >= 1654 && id <= 1680) return (int)(id - 1653);
  return -1;
}

static void *hk_wa_lookup(int32_t item_id, void *mi) {
  void *res = g_orig_wa_lookup ? g_orig_wa_lookup(item_id, mi) : NULL;
  if (res) return res;
  int idx = nd_find_missing_weapon_idx(item_id);
  if (idx < 0 || !g_wa_entry_cls || !g_il2cpp.object_new || !g_il2cpp.string_new) return NULL;
  if (g_wa_entry_cache[idx]) return g_wa_entry_cache[idx];
  const NdMissingWeaponSpec *sp = &k_missing_weapons[idx];
  void *obj = g_il2cpp.object_new(g_wa_entry_cls);
  if (!obj) return NULL;
  if (g_wa_off_cat)  *(void **)((uint8_t *)obj + g_wa_off_cat)    = g_il2cpp.string_new("Weapon");
  if (g_wa_off_id)   *(int32_t *)((uint8_t *)obj + g_wa_off_id)   = sp->id;
  if (g_wa_off_glb)  *(void **)((uint8_t *)obj + g_wa_off_glb)    = g_il2cpp.string_new(sp->glb);
  if (g_wa_off_mset) *(void **)((uint8_t *)obj + g_wa_off_mset)   = g_il2cpp.string_new(sp->motion);
  if (g_il2cpp.gchandle_new) g_wa_entry_gc[idx] = g_il2cpp.gchandle_new(obj, 0);
  g_wa_entry_cache[idx] = obj;
  LOGI("il2cpp", "WeaponAttach.Lookup fallback id=%d -> glb='%s' motion='%s'", sp->id, sp->glb, sp->motion);
  return obj;
}

static void *hk_cp_weapon_fields(int32_t weapon_id, void *mi) {
  void *res = g_orig_cp_weapon_fields ? g_orig_cp_weapon_fields(weapon_id, mi) : NULL;
  if (res) return res;
  int idx = nd_find_missing_weapon_idx(weapon_id);
  if (idx < 0 || !k_missing_weapons[idx].need_combat || !g_cp_wpn_cls || !g_il2cpp.object_new) return NULL;
  if (g_cp_wpn_cache[idx]) return g_cp_wpn_cache[idx];
  const NdMissingWeaponSpec *sp = &k_missing_weapons[idx];
  void *obj = g_il2cpp.object_new(g_cp_wpn_cls);
  if (!obj) return NULL;
  if (g_cp_off_id)   *(int32_t *)((uint8_t *)obj + g_cp_off_id)   = sp->id;
  if (g_cp_off_crit) *(int32_t *)((uint8_t *)obj + g_cp_off_crit) = sp->crit;
  if (g_cp_off_acc)  *(int32_t *)((uint8_t *)obj + g_cp_off_acc)  = sp->acc;
  if (g_cp_off_bal)  *(int32_t *)((uint8_t *)obj + g_cp_off_bal)  = sp->bal;
  if (g_cp_off_b1)   *(int32_t *)((uint8_t *)obj + g_cp_off_b1)   = sp->b1;
  if (g_cp_off_snd)  *(int32_t *)((uint8_t *)obj + g_cp_off_snd)  = sp->snd;
  if (g_cp_off_wt)   *(int32_t *)((uint8_t *)obj + g_cp_off_wt)   = sp->wt;
  if (g_il2cpp.gchandle_new) g_cp_wpn_gc[idx] = g_il2cpp.gchandle_new(obj, 0);
  g_cp_wpn_cache[idx] = obj;
  LOGI("il2cpp", "ClassPoints.WeaponFields fallback id=%d -> b1=%d wt=%d snd=%d", sp->id, sp->b1, sp->wt, sp->snd);
  return obj;
}

/* NPC Heal & Weapon/Armor Repair SFX */
static fn_v_0     g_orig_npc_cure_injuries = NULL;
static fn_v_p     g_orig_er_repair         = NULL;
static fn_i32_0   g_fn_npc_injury_a        = NULL;
static fn_i32_0   g_fn_npc_injury_b        = NULL;
static float      g_last_heal_sfx_t        = -10.0f;
static float      g_last_repair_sfx_t      = -10.0f;
static size_t     g_bi_off_dur_cur         = 128;
static size_t     g_bi_off_dur_max         = 132;

static void nd_play_ui_sfx_wav(const char *wav) {
  if (!wav || !g_fn_gs_ui || !g_il2cpp.string_new) return;
  void *s = g_il2cpp.string_new(wav);
  if (s) g_fn_gs_ui(s, NULL);
}

static void hk_npc_cure_injuries(void *mi) {
  int32_t before = 0;
  if (g_fn_npc_injury_a) before += g_fn_npc_injury_a(NULL);
  if (g_fn_npc_injury_b) before += g_fn_npc_injury_b(NULL);
  if (g_orig_npc_cure_injuries)
    g_orig_npc_cure_injuries(mi);
  int32_t after = 0;
  if (g_fn_npc_injury_a) after += g_fn_npc_injury_a(NULL);
  if (g_fn_npc_injury_b) after += g_fn_npc_injury_b(NULL);
  if (before > 0 && after < before) {
    float now = nd_time_now();
    if (now - g_last_heal_sfx_t > 0.20f) {
      g_last_heal_sfx_t = now;
      nd_play_ui_sfx_wav("Elixir_yes.wav");
    }
  }
}

static void hk_equip_repair(void *it, void *mi) {
  if (g_orig_er_repair)
    g_orig_er_repair(it, mi);
  if (!it || !g_bi_off_dur_cur || !g_bi_off_dur_max) return;
  int32_t cur = *(const int32_t *)((const uint8_t *)it + g_bi_off_dur_cur);
  int32_t mx  = *(const int32_t *)((const uint8_t *)it + g_bi_off_dur_max);
  if (mx >= 1 && cur >= mx) {
    float now = nd_time_now();
    if (now - g_last_repair_sfx_t > 0.20f) {
      g_last_repair_sfx_t = now;
      nd_play_ui_sfx_wav("FORGE.wav");
    }
  }
}

/* ---- v1.0.2 Fixes: Minimap NPC Icons, Strict Bag Open, BuffBar Y, Durability ---- */

typedef struct { float x, y; }       NdVec2;
typedef struct { float x, y, z; }    NdVec3;
typedef struct { float x, y, w, h; } NdRect;
typedef struct { float r, g, b, a; } NdColor;
typedef struct {
  uint8_t has_value;
  uint8_t pad[3];
  float   x;
  float   y;
} NdNullableVec2;

/* -- 3F. Skill Teach UX, Autosave & DrawSkillTeach Circle #1/#2 Overlays -- */
typedef void *(*fn_npc_learn_skill)(void *player, void *entry, uint8_t gold_mode, void *mi);
typedef void *(*fn_ndw_status_text)(void *self, void *entry, int32_t st, uint32_t *out_col, void *mi);
typedef void *(*fn_ndw_teach_refusal)(void *self, int32_t st, void *mi);
typedef void *(*fn_orig_ui_text12)(
    void *parent, void *name, void *text,
    float x, float y, float w, float h,
    NdColor col, int32_t align, uint8_t shadow, uint8_t outline,
    NdNullableVec2 pivot, void *mi);
typedef int32_t (*fn_tf_child_count)(void *tf, void *mi);
typedef void   *(*fn_tf_get_child)(void *tf, int32_t idx, void *mi);
typedef void   *(*fn_gamedata_get_skill)(int32_t skill_id, void *mi);

static fn_npc_learn_skill    g_orig_npc_learn_skill  = NULL;
static fn_ndw_status_text    g_orig_ndw_status_text  = NULL;
static fn_ndw_teach_refusal  g_orig_ndw_teach_refusal= NULL;
static fn_v_p                g_orig_ndw_draw_skill_teach = NULL;
static fn_str_i32            g_fn_realm_text         = NULL;
static fn_orig_ui_text12     g_fn_orig_ui_text12     = NULL;
static fn_tf_child_count     g_fn_tf_child_count     = NULL;
static fn_tf_get_child       g_fn_tf_get_child       = NULL;
static fn_gamedata_get_skill g_fn_gamedata_get_skill = NULL;
static size_t g_ndw_off_skill      = 312;
static size_t g_ndw_off_skill_list = 440;
static size_t g_ndw_off_skills     = 408;
static size_t g_ndw_off_skill_top  = 376;
static size_t g_ndw_off_skill_sel  = 380;
static size_t g_sd_off_usage       = 0;

static int32_t nd_get_player_class_id(void) {
  void *cb = nd_get_local_player_combatant();
  if (!cb || !g_fn_cb_get_stats || !g_cs_off_class_id) return -1;
  void *st = g_fn_cb_get_stats(cb, NULL);
  if (!st) return -1;
  return *(const int32_t *)((const uint8_t *)st + g_cs_off_class_id);
}

static int32_t nd_get_player_level(void) {
  void *cb = nd_get_local_player_combatant();
  if (!cb || !g_fn_cb_get_stats || !g_cs_off_level) return 1;
  void *st = g_fn_cb_get_stats(cb, NULL);
  if (!st) return 1;
  return *(const int32_t *)((const uint8_t *)st + g_cs_off_level);
}

static const char *nd_skill_usage_vi(int32_t u) {
  switch (u) {
    case 0:  return "Thượng khách";
    case 1:
    case 4:  return "Đạo dẫn công";
    case 2:  return "Chiêu thức kỹ";
    case 3:  return "Tất sát kỹ";
    case 5:  return "Hoá khí công";
    case 6:  return "Vận khí công";
    case 7:  return "Phi kích kỹ";
    case 8:  return "Nhất khí công";
    case 10: return "Nhất kích kỹ";
    case 11: return "Võ Lâm Tạp Kĩ";
    case 13: return "Ngộ ý đặc biệt";
    case 14: return "Trận pháp";
    case 15: return "Ngộ ý đồng hành";
    default: return NULL;
  }
}

static void *hk_npc_learn_skill(void *player, void *entry, uint8_t gold_mode, void *mi) {
  void *ret = g_orig_npc_learn_skill ? g_orig_npc_learn_skill(player, entry, gold_mode, mi) : NULL;
  if (!ret || il2cpp_str_len(ret) == 0) {
    if (g_fn_roster_save_soon) g_fn_roster_save_soon(NULL);
  }
  return ret;
}

static void *hk_ndw_status_text(void *self, void *entry, int32_t st, uint32_t *out_col, void *mi) {
  void *ret = g_orig_ndw_status_text ? g_orig_ndw_status_text(self, entry, st, out_col, mi) : NULL;
  if (st == 5 && g_il2cpp.string_new) {
    int32_t cls_id = nd_get_player_class_id();
    if (out_col) *out_col = 0xFFE04848u;
    if (cls_id == 0)
      return g_il2cpp.string_new("Chưa chọn chức trách");
    if (g_fn_profile_clan && g_fn_profile_clan(NULL) != 0)
      return g_il2cpp.string_new("Khác chức trách");
  } else if (st == 12 && g_il2cpp.string_new) {
    if (out_col) *out_col = 0xFFE04848u;
    return g_il2cpp.string_new("Cần chức vị bậc 2");
  }
  return ret;
}

static void *hk_ndw_teach_refusal(void *self, int32_t st, void *mi) {
  if (st == 5 && g_il2cpp.string_new) {
    int32_t cls_id = nd_get_player_class_id();
    if (cls_id == 0)
      return g_il2cpp.string_new("Chưa chọn chức trách môn phái (làm NV chọn chức trách cấp 25 tại môn phái hoặc chỉnh trong 9D Admin).");
    return g_il2cpp.string_new("Võ công này thuộc chức trách hoặc môn phái khác.");
  }
  if (st == 12 && g_il2cpp.string_new)
    return g_il2cpp.string_new("Cần thăng chức vị bậc 2 mới có thể học võ công này.");
  return g_orig_ndw_teach_refusal ? g_orig_ndw_teach_refusal(self, st, mi) : NULL;
}

static void hk_ndw_draw_skill_teach(void *self, void *mi) {
  if (g_orig_ndw_draw_skill_teach)
    g_orig_ndw_draw_skill_teach(self, mi);
  if (!self || !g_fn_orig_ui_text12 || !g_il2cpp.string_new) return;

  void *skill_panel = g_ndw_off_skill ? *(void **)((uint8_t *)self + g_ndw_off_skill) : NULL;
  void *skill_list  = g_ndw_off_skill_list ? *(void **)((uint8_t *)self + g_ndw_off_skill_list) : NULL;
  void *skills      = g_ndw_off_skills ? *(void **)((uint8_t *)self + g_ndw_off_skills) : NULL;
  int32_t top       = g_ndw_off_skill_top ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_skill_top) : 0;
  int32_t sel       = g_ndw_off_skill_sel ? *(const int32_t *)((const uint8_t *)self + g_ndw_off_skill_sel) : -1;

  if (!skills) return;
  void *items_arr = *(void **)((uint8_t *)skills + 16);
  int32_t count   = *(const int32_t *)((const uint8_t *)skills + 24);
  if (!items_arr || count <= 0) return;
  int32_t arr_len = *(const int32_t *)((const uint8_t *)items_arr + 24);
  if (count > arr_len) count = arr_len;
  if (top < 0) top = 0;

  NdNullableVec2 no_pivot = { 0, {0, 0, 0}, 0.0f, 0.0f };

  /* Circle #1: Top header bar between '<' (x=12) and '>' (x=325) */
  if (skill_panel) {
    char cat_buf[128] = "";
    const char *seen[3] = { NULL, NULL, NULL };
    int seen_n = 0;

    if (g_fn_gamedata_get_skill && g_sd_off_usage >= 16) {
      if (sel >= 0 && sel < count) {
        void *e = *(void **)((uint8_t *)items_arr + 32 + (size_t)sel * sizeof(void *));
        if (e) {
          int32_t sid = *(const int32_t *)((const uint8_t *)e + 48);
          void *sd = g_fn_gamedata_get_skill(sid, NULL);
          if (sd) {
            int32_t usage = *(const int32_t *)((const uint8_t *)sd + g_sd_off_usage);
            const char *nm = nd_skill_usage_vi(usage);
            if (nm) seen[seen_n++] = nm;
          }
        }
      } else {
        for (int i = 0; i < 3 && (top + i) < count; i++) {
          void *e = *(void **)((uint8_t *)items_arr + 32 + (size_t)(top + i) * sizeof(void *));
          if (!e) continue;
          int32_t sid = *(const int32_t *)((const uint8_t *)e + 48);
          void *sd = g_fn_gamedata_get_skill(sid, NULL);
          if (!sd) continue;
          int32_t usage = *(const int32_t *)((const uint8_t *)sd + g_sd_off_usage);
          const char *nm = nd_skill_usage_vi(usage);
          if (!nm) continue;
          int dup = 0;
          for (int k = 0; k < seen_n; k++) {
            if (strcmp(seen[k], nm) == 0) { dup = 1; break; }
          }
          if (!dup && seen_n < 3) seen[seen_n++] = nm;
        }
      }
    }

    if (seen_n > 0) {
      size_t pos = 0;
      for (int k = 0; k < seen_n && pos + 8 < sizeof(cat_buf); k++) {
        pos += (size_t)snprintf(cat_buf + pos, sizeof(cat_buf) - pos, "%s%s",
                                (k > 0) ? " / " : "", seen[k]);
      }
    } else {
      snprintf(cat_buf, sizeof(cat_buf), "Võ công môn phái");
    }

    int32_t page  = (top / 3) + 1;
    int32_t pages = (count + 2) / 3;
    char page_buf[64];
    snprintf(page_buf, sizeof(page_buf), "Trang %d/%d  (%d võ công)", page, pages, count);

    void *s_nm1 = g_il2cpp.string_new("TeachCat");
    void *s_txt1 = g_il2cpp.string_new(cat_buf);
    if (s_nm1 && s_txt1) {
      NdColor gold = { 0.93f, 0.80f, 0.42f, 1.0f };
      g_fn_orig_ui_text12(skill_panel, s_nm1, s_txt1,
                          36.0f, -24.0f, 284.0f, 22.0f,
                          gold, 4, 1, 0, no_pivot, NULL);
    }

    void *s_nm2 = g_il2cpp.string_new("TeachPage");
    void *s_txt2 = g_il2cpp.string_new(page_buf);
    if (s_nm2 && s_txt2) {
      NdColor cream = { 0.80f, 0.76f, 0.66f, 1.0f };
      g_fn_orig_ui_text12(skill_panel, s_nm2, s_txt2,
                          36.0f, -46.0f, 284.0f, 18.0f,
                          cream, 4, 1, 0, no_pivot, NULL);
    }
  }

  /* Circle #2: Required realm text on lower-left of each skill row */
  if (skill_list && g_fn_tf_child_count && g_fn_tf_get_child) {
    int32_t list_cnt = g_fn_tf_child_count(skill_list, NULL);
    int32_t plv = nd_get_player_level();
    for (int32_t i = 0; i < 3 && i < list_cnt && (top + i) < count; i++) {
      void *row_tf = g_fn_tf_get_child(skill_list, i, NULL);
      void *entry  = *(void **)((uint8_t *)items_arr + 32 + (size_t)(top + i) * sizeof(void *));
      if (!row_tf || !entry) continue;

      if (g_fn_comp_get_go && g_fn_go_set_active) {
        int32_t rc = g_fn_tf_child_count(row_tf, NULL);
        if (rc >= 2) {
          void *bar_tf = g_fn_tf_get_child(row_tf, rc - 2, NULL);
          void *bar_go = bar_tf ? g_fn_comp_get_go(bar_tf, NULL) : NULL;
          if (bar_go) g_fn_go_set_active(bar_go, 0, NULL);
        }
      }

      int32_t req_lv = *(const int32_t *)((const uint8_t *)entry + 36);
      void *realm_str = (req_lv > 0 && g_fn_realm_text)
                          ? g_fn_realm_text(req_lv, NULL)
                          : g_il2cpp.string_new("Không yêu cầu");
      void *s_rnm = g_il2cpp.string_new("ReqRealm");
      if (realm_str && s_rnm) {
        NdColor rcol = (plv >= req_lv)
                         ? (NdColor){ 0.78f, 0.86f, 0.58f, 1.0f }
                         : (NdColor){ 0.90f, 0.66f, 0.36f, 1.0f };
        g_fn_orig_ui_text12(row_tf, s_rnm, realm_str,
                            45.0f, -26.0f, 185.0f, 18.0f,
                            rcol, 0, 1, 0, no_pivot, NULL);
      }
    }
  }
}

/* 4. HudBuffBar Y shift (+31*scale from +10 [Lv] row to +41 red HP bar row) */
typedef void *(*fn_hud_buffbar_build)(void *parent, float x, float y, float scale, void *player, void *mi);
static fn_hud_buffbar_build g_orig_hud_buffbar_build = NULL;

static void *hk_hud_buffbar_build(void *parent, float x, float y, float scale, void *player, void *mi) {
  float new_y = y + scale * 31.0f;
  LOGI("il2cpp", "HudBuffBar.Build y %.1f -> %.1f (x=%.1f scale=%.2f)", y, new_y, x, scale);
  void *res = g_orig_hud_buffbar_build
                  ? g_orig_hud_buffbar_build(parent, x, new_y, scale, player, mi)
                  : NULL;
  /* Guardian buffs now render natively inside HudBuffBar via StateSystem! */
  nd_pet_on_buffbar_built(parent, x, new_y + scale * 32.0f, scale);
  return res;
}

/* 5. Durability: heal legacy durMax==100 from equip_rt (keep stock Mobile wear) */
typedef void  (*fn_er_ensure_dur)(void *it, void *mi);
typedef void *(*fn_er_get_item)(void *it, void *mi);

static fn_er_ensure_dur g_orig_er_ensure_dur = NULL;
static fn_er_get_item   g_fn_er_get_item     = NULL;

static size_t   g_er_row_off_dm  = 0;
static int      g_dur_heal_logs  = 0;

static void hk_equip_ensure_dur(void *it, void *mi) {
  if (g_orig_er_ensure_dur)
    g_orig_er_ensure_dur(it, mi);
  if (!it || !g_fn_er_get_item) return;

  int32_t cur = *(int32_t *)((uint8_t *)it + g_bi_off_dur_cur);
  int32_t mx  = *(int32_t *)((uint8_t *)it + g_bi_off_dur_max);
  if (mx == 100) {
    void *row = g_fn_er_get_item(it, NULL);
    if (row) {
      if (!g_er_row_off_dm && g_il2cpp.object_get_class &&
          g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *rcls = g_il2cpp.object_get_class(row);
        void *fdm = rcls ? g_il2cpp.class_get_field_from_name(rcls, "dm") : NULL;
        g_er_row_off_dm = fdm ? g_il2cpp.field_get_offset(fdm) : 36;
      }
      int32_t dm = *(const int32_t *)((const uint8_t *)row + (g_er_row_off_dm ? g_er_row_off_dm : 36));
      if (dm > 100) {
        int32_t new_cur = (cur >= 100) ? dm : (int32_t)(((int64_t)cur * (int64_t)dm + 99) / 100);
        if (new_cur < 1 && cur > 0) new_cur = 1;
        if (new_cur > dm) new_cur = dm;
        *(int32_t *)((uint8_t *)it + g_bi_off_dur_max) = dm;
        *(int32_t *)((uint8_t *)it + g_bi_off_dur_cur) = new_cur;
        if (g_dur_heal_logs < 16) {
          char cbuf[32] = "";
          void *cs = g_bi_off_cat ? *(void **)((uint8_t *)it + g_bi_off_cat) : NULL;
          int32_t iid = g_bi_off_id ? *(const int32_t *)((const uint8_t *)it + g_bi_off_id) : 0;
          if (cs) il2cpp_str_to_utf8(cs, cbuf, sizeof(cbuf));
          LOGI("il2cpp", "Healed legacy dur %d/%d -> %d/%d (%s:%d)", cur, mx, new_cur, dm, cbuf, iid);
          g_dur_heal_logs++;
        }
      }
    }
  } else if (mx > 0 && cur > mx) {
    *(int32_t *)((uint8_t *)it + g_bi_off_dur_cur) = mx;
  }
}

/* 2. Strict Bag Cell Open enforcement + Full-bag system warning */
typedef uint8_t (*fn_pi_bag_cell_open)(void *self, int32_t cell, void *mi);
typedef int32_t (*fn_inv_i32_0)(void *self, void *mi);
typedef int32_t (*fn_pi_pickup_item)(void *self, void *cat, int32_t id, int32_t qty,
                                     int32_t rec, int32_t optKind, void *mi);
typedef uint8_t (*fn_del_i32_bool)(void *target, int32_t idx, void *method);

static fn_pi_pickup_item   g_orig_pi_pickup_item   = NULL;

static size_t g_pi_off_bag      = 48;
static size_t g_pi_off_worn     = 56;
static size_t g_eq_off_slots    = 16;
static size_t g_bi_off_qty      = 28;
static size_t g_inv_off_isopen  = 24;

static void    *g_last_player_pi_gc  = NULL;
static void    *g_last_player_bag_gc = NULL;
static uint32_t g_last_bag_diag_sig  = 0xFFFFFFFFu;
static float    g_last_bag_full_t    = -100.0f;

static void *nd_gc_target(void *h) {
  return (h && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(h) : NULL;
}

static void nd_gc_set(void **slot, void *obj) {
  if (!slot) return;
  void *cur = nd_gc_target(*slot);
  if (cur == obj) return;
  if (*slot && g_il2cpp.gchandle_free) {
    g_il2cpp.gchandle_free(*slot);
    *slot = NULL;
  }
  if (obj && g_il2cpp.gchandle_new)
    *slot = g_il2cpp.gchandle_new(obj, 0);
}

static uint8_t nd_bag_item_nonempty(void *it) {
  if (!it) return 0u;
  int32_t q = *(const int32_t *)((const uint8_t *)it + g_bi_off_qty);
  if (q < 1) return 0u;
  size_t off_cat = g_bi_off_cat ? g_bi_off_cat : 16;
  void *cat = *(void **)((uint8_t *)it + off_cat);
  return (cat && il2cpp_str_len(cat) > 0) ? 1u : 0u;
}

static uint32_t nd_worn_bag_mask(void *pi) {
  if (!pi) return 0u;
  void *worn = *(void **)((uint8_t *)pi + g_pi_off_worn);
  if (!worn) return 0u;
  void *slots = *(void **)((uint8_t *)worn + g_eq_off_slots);
  if (!slots) return 0u;
  uint32_t len = *(const uint32_t *)((const uint8_t *)slots + 24);
  void **elems = (void **)((uint8_t *)slots + 32);
  uint32_t mask = 0u;
  if (23u < len && nd_bag_item_nonempty(elems[23])) mask |= 1u; /* Bag1 -> page 1 (25..49) */
  if (24u < len && nd_bag_item_nonempty(elems[24])) mask |= 2u; /* Bag2 -> page 2 (50..74) */
  if (21u < len && nd_bag_item_nonempty(elems[21])) mask |= 4u; /* TimedBag1 -> page 3 (75..99) */
  if (22u < len && nd_bag_item_nonempty(elems[22])) mask |= 8u; /* TimedBag2 -> page 4 (100..124) */
  return mask;
}

static uint8_t nd_pi_cell_open_strict(void *pi, int32_t cell) {
  if (!pi || cell < 0 || cell >= 125) return 0u;
  if (cell < 25) return 1u;
  uint32_t mask = nd_worn_bag_mask(pi);
  if (cell < 50)  return (mask & 1u) ? 1u : 0u;
  if (cell < 75)  return (mask & 2u) ? 1u : 0u;
  if (cell < 100) return (mask & 4u) ? 1u : 0u;
  return (mask & 8u) ? 1u : 0u;
}

static void nd_log_bag_diag_once(void *pi) {
  if (!pi) return;
  void *bag = g_fn_pi_get_bag ? g_fn_pi_get_bag(pi, NULL) : *(void **)((uint8_t *)pi + g_pi_off_bag);
  nd_gc_set(&g_last_player_pi_gc, pi);
  nd_gc_set(&g_last_player_bag_gc, bag);

  uint32_t mask = nd_worn_bag_mask(pi);
  int32_t cap = 0;
  int page_occ[5] = {0, 0, 0, 0, 0};
  int has_isopen = 0;
  if (bag) {
    has_isopen = (*(void **)((uint8_t *)bag + g_inv_off_isopen) != NULL) ? 1 : 0;
    size_t off_slots = g_inv_off_slots ? g_inv_off_slots : 16;
    void *arr = *(void **)((uint8_t *)bag + off_slots);
    if (arr) {
      cap = (int32_t)*(const uint32_t *)((const uint8_t *)arr + 24);
      void **elems = (void **)((uint8_t *)arr + 32);
      for (int32_t i = 0; i < cap && i < 125; i++) {
        if (nd_bag_item_nonempty(elems[i]))
          page_occ[i / 25]++;
      }
    }
  }
  uint32_t sig = (mask << 16) ^ (uint32_t)cap ^ ((uint32_t)page_occ[2] << 8) ^ ((uint32_t)page_occ[3] << 4) ^ (uint32_t)page_occ[4];
  if (sig != g_last_bag_diag_sig) {
    g_last_bag_diag_sig = sig;
    LOGI("il2cpp", "BagState: cap=%d isOpen=%d wornMask=0x%x (B1=%u B2=%u TB1=%u TB2=%u) occ=[%d,%d,%d,%d,%d]",
         cap, has_isopen, mask, mask & 1u, (mask >> 1) & 1u, (mask >> 2) & 1u, (mask >> 3) & 1u,
         page_occ[0], page_occ[1], page_occ[2], page_occ[3], page_occ[4]);
  }
}

static int nd_inv_is_player_bag(void *inv, void **out_pi) {
  if (out_pi) *out_pi = NULL;
  if (!inv) return 0;
  void *pi  = nd_gc_target(g_last_player_pi_gc);
  void *bag = nd_gc_target(g_last_player_bag_gc);
  if (pi && inv == bag && *(void **)((uint8_t *)pi + g_pi_off_bag) == inv) {
    if (out_pi) *out_pi = pi;
    return 1;
  }
  return 0;
}

static uint8_t nd_inv_cell_is_open(void *inv, void *player_pi, int32_t idx) {
  if (!inv || idx < 0) return 0u;
  if (player_pi) return nd_pi_cell_open_strict(player_pi, idx);
  void *del = *(void **)((uint8_t *)inv + g_inv_off_isopen);
  if (!del) return 1u;
  fn_del_i32_bool fn = *(fn_del_i32_bool *)((uint8_t *)del + 24);
  void *method       = *(void **)((uint8_t *)del + 40);
  void *target       = *(void **)((uint8_t *)del + 64);
  return fn ? (uint8_t)(fn(target, idx, method) & 1u) : 1u;
}

static uint8_t hk_pi_bag_cell_open(void *self, int32_t cell, void *mi) {
  (void)mi;
  nd_log_bag_diag_once(self);
  return nd_pi_cell_open_strict(self, cell);
}

static int32_t hk_inv_first_empty(void *self, void *mi) {
  (void)mi;
  if (!self) return -1;
  size_t off_slots = g_inv_off_slots ? g_inv_off_slots : 16;
  void *arr = *(void **)((uint8_t *)self + off_slots);
  if (!arr) return -1;
  void *pi = NULL;
  if (nd_inv_is_player_bag(self, &pi))
    nd_log_bag_diag_once(pi);
  int32_t len = (int32_t)*(const uint32_t *)((const uint8_t *)arr + 24);
  void **elems = (void **)((uint8_t *)arr + 32);
  for (int32_t i = 0; i < len; i++) {
    if (nd_bag_item_nonempty(elems[i])) continue;
    if (nd_inv_cell_is_open(self, pi, i)) return i;
  }
  return -1;
}

static int32_t hk_inv_free_cells(void *self, void *mi) {
  (void)mi;
  if (!self) return 0;
  size_t off_slots = g_inv_off_slots ? g_inv_off_slots : 16;
  void *arr = *(void **)((uint8_t *)self + off_slots);
  if (!arr) return 0;
  void *pi = NULL;
  if (nd_inv_is_player_bag(self, &pi))
    nd_log_bag_diag_once(pi);
  int32_t len = (int32_t)*(const uint32_t *)((const uint8_t *)arr + 24);
  void **elems = (void **)((uint8_t *)arr + 32);
  int32_t free_n = 0;
  for (int32_t i = 0; i < len; i++) {
    if (nd_bag_item_nonempty(elems[i])) continue;
    if (nd_inv_cell_is_open(self, pi, i)) free_n++;
  }
  return free_n;
}

static int32_t hk_pi_pickup_item(void *self, void *cat, int32_t id, int32_t qty,
                                 int32_t rec, int32_t optKind, void *mi) {
  nd_log_bag_diag_once(self);
  int32_t rem = g_orig_pi_pickup_item
                    ? g_orig_pi_pickup_item(self, cat, id, qty, rec, optKind, mi)
                    : qty;
  if (rem > 0 && qty > 0 && g_fn_gm_sys && g_il2cpp.string_new) {
    float now = nd_time_now();
    if (now - g_last_bag_full_t >= 2.0f) {
      g_last_bag_full_t = now;
      void *msg = g_il2cpp.string_new("Túi đồ đã đầy, không còn chỗ trống.");
      if (msg) g_fn_gm_sys(msg, NULL);
    }
  }
  return rem;
}

/* 1. Minimap & Expanded Big Map NPC Icons (functional roles + talk dots on big map) */
typedef void    (*fn_mh_update_qmarks)(void *self, float u, float v, float w, float h, void *mi);
typedef uint8_t (*fn_mh_mini_uv)(NdVec3 p, float *out_u, float *out_v, void *mi);
typedef void    (*fn_go_ctor_str)(void *go, void *name_str, void *mi);
typedef void    (*fn_go_set_active_bool)(void *go, uint8_t active, void *mi);
typedef uint8_t (*fn_go_get_bool)(void *go, void *mi);
typedef void   *(*fn_comp_get_obj)(void *comp, void *mi);
typedef NdVec3  (*fn_tf_get_pos)(void *tf, void *mi);
typedef void    (*fn_tf_set_parent)(void *tf, void *parent, uint8_t world_stays, void *mi);
typedef void    (*fn_tf_set_sib)(void *tf, int32_t idx, void *mi);
typedef void    (*fn_rt_set_v2)(void *rt, NdVec2 v, void *mi);
typedef void    (*fn_tex_ctor2)(void *tex, int32_t w, int32_t h, void *mi);
typedef void    (*fn_tex_ctor4)(void *tex, int32_t w, int32_t h, int32_t fmt, uint8_t mip_chain, void *mi);
typedef void    (*fn_tex_set_pixel)(void *tex, int32_t x, int32_t y, NdColor c, void *mi);
typedef void    (*fn_tex_apply0)(void *tex, void *mi);
typedef void    (*fn_tex_apply2)(void *tex, uint8_t update_mips, uint8_t make_unreadable, void *mi);
typedef void    (*fn_tex_set_filter)(void *tex, int32_t mode, void *mi);
typedef void    (*fn_tex_set_wrap)(void *tex, int32_t mode, void *mi);
typedef void    (*fn_obj_dont_destroy)(void *obj, void *mi);
typedef void    (*fn_obj_set_hideflags)(void *obj, int32_t flags, void *mi);
typedef void    (*fn_obj_destroy)(void *obj, void *mi);
typedef void   *(*fn_ri_get_tex)(void *ri, void *mi);
typedef void    (*fn_ri_set_tex)(void *ri, void *tex, void *mi);
typedef NdRect  (*fn_ri_get_uvrect)(void *ri, void *mi);
typedef void    (*fn_gr_set_raycast)(void *gr, uint8_t v, void *mi);
typedef void   *(*fn_gr_get_rt)(void *gr, void *mi);
typedef void   *(*fn_npc_db_get)(int32_t uid, void *mi);

static fn_mh_update_qmarks   g_orig_mh_update_qmarks = NULL;
static fn_mh_mini_uv         g_fn_mh_mini_uv         = NULL;
static fn_go_ctor_str        g_fn_go_ctor_str        = NULL;
static fn_go_set_active_bool g_fn_go_set_active2     = NULL;
static fn_go_get_bool        g_fn_go_active_hier     = NULL;
static fn_comp_get_obj       g_fn_comp_get_tf        = NULL;
static fn_tf_get_pos         g_fn_tf_get_pos         = NULL;
static fn_tf_set_parent      g_fn_tf_set_parent      = NULL;
static fn_tf_set_sib         g_fn_tf_set_sib         = NULL;
static fn_v_p                g_fn_tf_last_sib        = NULL;
static fn_rt_set_v2          g_fn_rt_set_amin        = NULL;
static fn_rt_set_v2          g_fn_rt_set_amax        = NULL;
static fn_rt_set_v2          g_fn_rt_set_pivot       = NULL;
static fn_rt_set_v2          g_fn_rt_set_apos        = NULL;
static fn_rt_set_v2          g_fn_rt_set_size        = NULL;
static fn_tex_ctor2          g_fn_tex_ctor2          = NULL;
static fn_tex_ctor4          g_fn_tex_ctor4          = NULL;
static fn_tex_set_pixel      g_fn_tex_set_pixel      = NULL;
static fn_tex_apply0         g_fn_tex_apply0         = NULL;
static fn_tex_apply2         g_fn_tex_apply2         = NULL;
static fn_tex_set_filter     g_fn_tex_set_filter     = NULL;
static fn_tex_set_wrap       g_fn_tex_set_wrap       = NULL;
static fn_obj_dont_destroy   g_fn_obj_dont_destroy   = NULL;
static fn_obj_set_hideflags  g_fn_obj_set_hideflags  = NULL;
static fn_obj_destroy        g_fn_obj_destroy        = NULL;

static void (*g_fn_tf_set_lscale)(void *tf, NdPetV3 s, void *mi) = NULL;

static void *hk_cloth_refine_gids(int32_t b1, int32_t level, uint8_t female, void *mi) {
  if (!g_orig_cloth_refine_gids) return NULL;
  if (level < 16) return g_orig_cloth_refine_gids(b1, level, female, mi);
  void *arr15 = g_orig_cloth_refine_gids(b1, 15, female, mi);
  if (!arr15 || !g_int32_cls || !g_il2cpp.array_new) return arr15;
  int32_t len = *(int32_t *)((uint8_t *)arr15 + 24);
  if (len <= 0 || len > 16) return arr15;
  void *dst = g_il2cpp.array_new(g_int32_cls, (uintptr_t)len);
  if (!dst) return arr15;
  int32_t *src_d = (int32_t *)((uint8_t *)arr15 + 32);
  int32_t *dst_d = (int32_t *)((uint8_t *)dst + 32);
  int32_t delta = (level >= 17) ? 20 : 10; /* exact PC Cloth_Effect.txt: +15->+16 (+10), +17/+18 (+20) */
  for (int32_t i = 0; i < len; i++) dst_d[i] = (src_d[i] > 0) ? (src_d[i] + delta) : 0;
  return dst;
}
static fn_ri_get_tex         g_fn_ri_get_tex         = NULL;
static fn_ri_set_tex         g_fn_ri_set_tex         = NULL;
static fn_ri_get_uvrect      g_fn_ri_get_uvrect      = NULL;
static fn_gr_set_raycast     g_fn_gr_set_raycast     = NULL;
static fn_gr_get_rt          g_fn_gr_get_rt          = NULL;
static fn_npc_db_get         g_fn_npc_db_get         = NULL;

/* ---- QuickBar Skill Thành (1..12) badge overlay on MobileHud._skillBtns ---- */
typedef int32_t (*fn_i32_i32_mi)(int32_t a, void *mi);
typedef void    (*fn_v_pmi)(void *self, void *mi);

typedef struct {
  void    *btn;
  void    *txt;
  int32_t  last_lv;
} NdQbLvSlot;

#define ND_QB_LV_MAX 32
static NdQbLvSlot      g_qb_lv_cache[ND_QB_LV_MAX];
static void           *g_qb_lv_hud         = NULL;
static int32_t         g_qb_lv_list_ver    = -1;
static uint32_t        g_qb_lv_tick        = 0;
static size_t          g_mh_off_skill_btns = 0;
static size_t          g_sbtn_off_cdtext   = 0;
static size_t          g_sbtn_off_sb       = 0;
static size_t          g_sb_off_skillid    = 0;
static fn_i32_i32_mi   g_fn_skillexp_thanh = NULL;
static fn_i32_i32_mi   g_fn_sr_ws_level    = NULL;
typedef int32_t (*fn_sr_skill_lv_of)(int32_t skillId, void *mi);
static fn_sr_skill_lv_of g_orig_sr_skill_lv_of = NULL;
static int32_t hk_sr_skill_level_of(int32_t skillId, void *mi) {
  int32_t lv = g_orig_sr_skill_lv_of ? g_orig_sr_skill_lv_of(skillId, mi) : 0;
  if (g_fn_sr_ws_level) {
    int32_t wlv = g_fn_sr_ws_level(skillId, NULL);
    if (wlv > lv) lv = wlv;
  }
  if (skillId >= 707 && skillId <= 716 && lv < 4) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0);
    if (g_il2cpp_base && ra == g_il2cpp_base + 0x210e518u) {
      lv = 4; /* Unlock all 3 authentic PC phases in CastRoutineV2 even at 1 thành */
    }
  }
  if (lv < 0) lv = 0;
  if (lv > 11) lv = 11;
  return lv;
}
static fn_v_pmi        g_orig_mh_update_lv = NULL;
static fn_v_pmi        g_orig_mh_qb_chg    = NULL;
static void           *g_m_mh_count_text   = NULL;
static void           *g_m_tf_get_parent   = NULL;
static void           *g_m_text_set_text   = NULL;
static void           *g_m_text_set_fsize  = NULL;
static void           *g_m_graphic_set_col = NULL;

static void qb_lv_clear(void) {
  memset(g_qb_lv_cache, 0, sizeof(g_qb_lv_cache));
  g_qb_lv_list_ver = -1;
}

static void hk_mh_qb_chg(void *hud, void *mi) {
  if (g_orig_mh_qb_chg) g_orig_mh_qb_chg(hud, mi);
  qb_lv_clear();
}

static void hk_mh_update_lv(void *hud, void *mi) {
  if (g_orig_mh_update_lv) g_orig_mh_update_lv(hud, mi);
  if (!hud || !g_mh_off_skill_btns || !g_sbtn_off_cdtext || !g_sbtn_off_sb ||
      !g_sb_off_skillid || !g_fn_skillexp_thanh || !g_m_mh_count_text ||
      !g_m_tf_get_parent || !g_m_text_set_text || !g_il2cpp.runtime_invoke ||
      !g_il2cpp.string_new || !g_fn_comp_get_tf || !g_fn_comp_get_go)
    return;

  if ((++g_qb_lv_tick % 6u) != 0u) return;

  if (hud != g_qb_lv_hud) {
    g_qb_lv_hud = hud;
    qb_lv_clear();
  }
  void *list = *(void **)((uint8_t *)hud + g_mh_off_skill_btns);
  if (!list) return;
  void *items = *(void **)((uint8_t *)list + 0x10);
  int32_t size = *(int32_t *)((uint8_t *)list + 0x18);
  int32_t ver  = *(int32_t *)((uint8_t *)list + 0x1c);
  if (!items || size <= 0) return;
  if (ver != g_qb_lv_list_ver) {
    qb_lv_clear();
    g_qb_lv_list_ver = ver;
  }
  if (size > ND_QB_LV_MAX) size = ND_QB_LV_MAX;
  void **elems = (void **)((uint8_t *)items + 0x20);

  for (int32_t i = 0; i < size; i++) {
    void *btn = elems[i];
    if (!btn) continue;
    void *sb = *(void **)((uint8_t *)btn + g_sbtn_off_sb);
    void *cd = *(void **)((uint8_t *)btn + g_sbtn_off_cdtext);
    if (!sb || !cd) continue;
    int32_t skill_id = *(int32_t *)((uint8_t *)sb + g_sb_off_skillid);
    if (skill_id <= 0) continue;

    int32_t lv = g_fn_skillexp_thanh(skill_id, NULL);
    if (g_fn_sr_ws_level) {
      int32_t wsl = g_fn_sr_ws_level(skill_id, NULL);
      if (wsl >= 0 && wsl + 1 > lv) lv = wsl + 1;
    }
    if (lv < 1) lv = 1;
    if (lv > 12) lv = 12;

    NdQbLvSlot *slot = &g_qb_lv_cache[i];
    if (slot->btn != btn || !slot->txt) {
      slot->btn = btn;
      slot->txt = NULL;
      slot->last_lv = -1;
      void *tf = g_fn_comp_get_tf(cd, NULL);
      if (!tf) continue;
      void *exc = NULL;
      void *parent_tf = g_il2cpp.runtime_invoke(g_m_tf_get_parent, tf, NULL, &exc);
      if (exc || !parent_tf) continue;
      void *slot_go = g_fn_comp_get_go(parent_tf, NULL);
      if (!slot_go) continue;
      void *args1[1] = { slot_go };
      exc = NULL;
      void *txt = g_il2cpp.runtime_invoke(g_m_mh_count_text, hud, args1, &exc);
      if (exc || !txt) continue;

      if (g_m_text_set_fsize) {
        int32_t fsz = 14;
        void *fargs[1] = { &fsz };
        exc = NULL;
        g_il2cpp.runtime_invoke(g_m_text_set_fsize, txt, fargs, &exc);
      }
      if (g_m_graphic_set_col) {
        float col[4] = { 1.0f, 0.90f, 0.45f, 1.0f };
        void *cargs[1] = { col };
        exc = NULL;
        g_il2cpp.runtime_invoke(g_m_graphic_set_col, txt, cargs, &exc);
      }
      if (g_fn_gr_get_rt && g_fn_rt_set_apos) {
        void *rt = g_fn_gr_get_rt(txt, NULL);
        if (rt) g_fn_rt_set_apos(rt, (NdVec2){ -2.0f, 19.0f }, NULL);
      }
      slot->txt = txt;
    }

    if (lv != slot->last_lv) {
      char buf[8];
      snprintf(buf, sizeof(buf), "%d", lv);
      void *s_obj = g_il2cpp.string_new(buf);
      if (s_obj) {
        void *targs[1] = { s_obj };
        void *exc = NULL;
        g_il2cpp.runtime_invoke(g_m_text_set_text, slot->txt, targs, &exc);
        if (!exc) slot->last_lv = lv;
      }
    }
  }
}

static void *g_go_cls          = NULL;
static void *g_tex2d_cls       = NULL;
static void *g_rawimg_type_obj = NULL;
static void *g_npc_role_db_cls = NULL;

static size_t g_mh_off_mini_rt  = 680;
static size_t g_mh_off_mini_raw = 688;
static size_t g_mh_off_npcs     = 1384;
static size_t g_mh_off_mini_exp = 0;

static size_t g_npc_off_uid     = 0;
static size_t g_npc_off_title   = 0;
static size_t g_npc_off_dname   = 0;
#if 0 /* Custom NPC minimap circle classification removed (clean TPL-style minimap). */
static size_t g_nr_off_roles    = 0;
static size_t g_nr_off_trade    = 0;
static size_t g_role_off_cidx   = 0;
static int    g_npc_role_inited = 0;
#endif

enum {
  NPC_ICON_SMITH = 0,
  NPC_ICON_STORE,
  NPC_ICON_MED,
  NPC_ICON_SHOP,
  NPC_ICON_WARP,
  NPC_ICON_MASTER,
  NPC_ICON_EVENT,
  NPC_ICON_TALK,
  NPC_ICON_BOSS,
  NPC_ICON_COUNT
};

/* Live field-boss minimap sync (populates ZoneSession.MapBosses for native _bossDots,
 * with NPC_ICON_BOSS fallback pins if ZoneSession.I is absent offline). */
typedef struct {
  int32_t monsterId;
  int16_t x;
  int16_t z;
} NdBossMark;

typedef struct {
  int32_t monsterId;
  float   x;
  float   z;
} NdBossPos;

typedef void   *(*fn_obj_find_by_type3)(void *type_obj, int32_t include_inactive, int32_t sort_mode, void *mi);
typedef uint8_t (*fn_mob_is_dead)(void *mob_ai, void *mi);
typedef void   *(*fn_zs_get_i)(void *mi);
typedef void   *(*fn_origui_sprite5)(void *tex_name, int32_t x1, int32_t y1, int32_t x2, int32_t y2, void *mi);
typedef void    (*fn_img_set_sprite)(void *img, void *sp, void *mi);
typedef void   *(*fn_img_get_sprite)(void *img, void *mi);

static fn_obj_find_by_type3 g_fn_obj_find_by_type3   = NULL;
static fn_mob_is_dead       g_fn_mob_is_dead         = NULL;
static fn_zs_get_i          g_fn_zs_get_i            = NULL;
static fn_origui_sprite5    g_fn_orig_ui_sprite5     = NULL;
static fn_img_set_sprite    g_fn_img_set_sprite      = NULL;
static fn_img_get_sprite    g_fn_img_get_sprite      = NULL;
static void                *g_orig_ui_cls            = NULL;
static void                *g_img_type_obj           = NULL;
static void                *g_boss_sprite_gc         = NULL;
static void                *g_mobai_type_obj         = NULL;
static void                *g_mgs_type_obj           = NULL;
static void                *g_zs_cls                 = NULL;
static void                *g_zs_fld_map_bosses      = NULL;
static void                *g_zs_fld_map_bosses_zone = NULL;
static void                *g_boss_mark_cls          = NULL;
static size_t               g_zs_off_zone            = 488;
static size_t               g_mob_off_mid            = 0;
static size_t               g_mob_off_hp             = 0;
static size_t               g_mob_off_rec            = 0;
static size_t               g_mob_off_spawner        = 0;
static size_t               g_mob_off_state          = 0;
static size_t               g_mgs_off_mid            = 0;
static size_t               g_mgs_off_alive          = 0;
static size_t               g_mgs_off_points         = 0;
static size_t               g_mgs_off_members        = 0;
static size_t               g_mgs_off_proto          = 0;
static size_t               g_mgs_off_hidden         = 0;
static size_t               g_mgs_off_rmin           = 0;
static size_t               g_mobrec_off_rmin        = 0;
static size_t               g_mobrec_off_hp          = 0;
static size_t               g_mobrec_off_level       = 0;
static size_t               g_mobrec_off_atk         = 0;

#define MINI_BOSS_MAX 64
static NdBossPos g_boss_cache[MINI_BOSS_MAX];
static int       g_boss_cache_count    = 0;
static int       g_boss_using_native   = 0;
static void     *g_boss_last_rt_native = NULL;
static uint64_t  g_boss_last_scan_ms   = 0;
static int       g_boss_log_done       = 0;

typedef struct {
  void   *go_gc;
  void   *comp_gc;
  void   *rt_gc;
  uint8_t is_sprite_img;
  void   *bound_native;
  float   last_sz;
  uint8_t active;
} MiniBossSlot;

static MiniBossSlot g_boss_pool[MINI_BOSS_MAX];
static int          g_boss_pool_count = 0;

static void *g_npc_icon_tex_gc[NPC_ICON_COUNT] = { NULL };
static int   g_npc_icon_rebuilds = 0;
static int   g_npc_icons_warned  = 0;
static int   g_npc_tex_first_log = 0;

#define MINI_NPC_POOL_MAX 80
typedef struct {
  void   *go_gc;
  void   *ri_gc;
  void   *rt_gc;
  int32_t tex_idx;
  void   *tex_native;
  float   last_sz;
  uint8_t active;
} MiniNpcSlot;

static MiniNpcSlot g_mini_pool[MINI_NPC_POOL_MAX];
static int         g_mini_pool_count     = 0;

#if 0 /* Custom NPC minimap circle classification removed (clean TPL-style minimap). */
typedef struct {
  int32_t uid;
  int32_t kind;
} NpcUidKind;
static NpcUidKind g_uid_kind_cache[128];
static int        g_uid_kind_count    = 0;
static int        g_mini_map_log_done = 0;

static int nd_mini_str_has(const char *hay, const char *needle) {
  if (!hay || !needle || !*needle) return 0;
  size_t nlen = strlen(needle);
  for (const char *p = hay; *p; p++) {
    size_t k = 0;
    while (k < nlen && p[k]) {
      unsigned char a = (unsigned char)p[k];
      unsigned char b = (unsigned char)needle[k];
      if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 32);
      if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + 32);
      if (a != b) break;
      k++;
    }
    if (k == nlen) return 1;
  }
  return 0;
}

static int nd_map_role_idx_to_icon(int32_t r) {
  switch (r) {
    case 1: case 18: case 28: case 32: case 40:
      return NPC_ICON_SMITH;
    case 10: case 16:
      return NPC_ICON_STORE;
    case 4: case 19: case 21:
      return NPC_ICON_MED;
    case 0: case 3: case 5: case 6: case 41: case 44:
      return NPC_ICON_SHOP;
    case 8: case 9: case 34:
      return NPC_ICON_WARP;
    case 17: case 20: case 23: case 42: case 43:
      return NPC_ICON_MASTER;
    case 24: case 25: case 26: case 27: case 29:
    case 30: case 31: case 33: case 35: case 36: case 37: case 38:
      return NPC_ICON_EVENT;
    default:
      return NPC_ICON_TALK;
  }
}

static int nd_classify_npc_icon(void *npc) {
  if (!npc) return NPC_ICON_TALK;
  int32_t uid = g_npc_off_uid ? *(const int32_t *)((const uint8_t *)npc + g_npc_off_uid) : 0;
  if (uid > 0) {
    for (int i = 0; i < g_uid_kind_count; i++) {
      if (g_uid_kind_cache[i].uid == uid)
        return g_uid_kind_cache[i].kind;
    }
  }

  int best = NPC_ICON_TALK;
  if (uid > 0 && g_fn_npc_db_get && g_npc_role_db_cls) {
    if (!g_npc_role_inited && g_il2cpp.runtime_class_init) {
      g_il2cpp.runtime_class_init(g_npc_role_db_cls);
      g_npc_role_inited = 1;
    }
    void *entry = g_fn_npc_db_get(uid, NULL);
    if (entry) {
      if ((!g_nr_off_roles || !g_nr_off_trade) && g_il2cpp.object_get_class &&
          g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *ecls = g_il2cpp.object_get_class(entry);
        if (ecls) {
          void *fr = g_il2cpp.class_get_field_from_name(ecls, "roles");
          void *ft = g_il2cpp.class_get_field_from_name(ecls, "trade");
          g_nr_off_roles = fr ? g_il2cpp.field_get_offset(fr) : 56;
          g_nr_off_trade = ft ? g_il2cpp.field_get_offset(ft) : 36;
        }
      }
      if (g_nr_off_roles) {
        void *rarr = *(void **)((uint8_t *)entry + g_nr_off_roles);
        if (rarr) {
          uint32_t rlen = *(const uint32_t *)((const uint8_t *)rarr + 24);
          void **relems = (void **)((uint8_t *)rarr + 32);
          for (uint32_t i = 0; i < rlen && i < 16; i++) {
            void *ro = relems[i];
            if (!ro) continue;
            if (!g_role_off_cidx && g_il2cpp.object_get_class &&
                g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
              void *rcls = g_il2cpp.object_get_class(ro);
              void *fc = rcls ? g_il2cpp.class_get_field_from_name(rcls, "class_idx") : NULL;
              g_role_off_cidx = fc ? g_il2cpp.field_get_offset(fc) : 24;
            }
            int32_t cidx = *(const int32_t *)((const uint8_t *)ro + (g_role_off_cidx ? g_role_off_cidx : 24));
            int k = nd_map_role_idx_to_icon(cidx);
            if (k < best) best = k;
          }
        }
      }
      if (best == NPC_ICON_TALK && g_nr_off_trade) {
        int32_t tr = *(const int32_t *)((const uint8_t *)entry + g_nr_off_trade);
        if (tr > 0) best = NPC_ICON_SHOP;
      }
    }
  }

  /* Vietnamese title / displayName fallback */
  if (best == NPC_ICON_TALK) {
    char buf[192] = "";
    if (g_npc_off_title) {
      void *ts = *(void **)((uint8_t *)npc + g_npc_off_title);
      if (ts) il2cpp_str_to_utf8(ts, buf, sizeof(buf));
    }
    if (!buf[0] && g_npc_off_dname) {
      void *ds = *(void **)((uint8_t *)npc + g_npc_off_dname);
      if (ds) il2cpp_str_to_utf8(ds, buf, sizeof(buf));
    }
    if (buf[0]) {
      if (nd_mini_str_has(buf, "thợ rèn") || nd_mini_str_has(buf, "rèn") ||
          nd_mini_str_has(buf, "binh khí") || nd_mini_str_has(buf, "vũ khí") ||
          nd_mini_str_has(buf, "tinh luyện") || nd_mini_str_has(buf, "sửa")) {
        best = NPC_ICON_SMITH;
      } else if (nd_mini_str_has(buf, "kho") || nd_mini_str_has(buf, "tiêu cục") ||
                 nd_mini_str_has(buf, "bảo khố")) {
        best = NPC_ICON_STORE;
      } else if (nd_mini_str_has(buf, "dược") || nd_mini_str_has(buf, "y quán") ||
                 nd_mini_str_has(buf, "thầy thuốc") || nd_mini_str_has(buf, "lữ điếm") ||
                 nd_mini_str_has(buf, "tửu điếm") || nd_mini_str_has(buf, "tửu lâu")) {
        best = NPC_ICON_MED;
      } else if (nd_mini_str_has(buf, "cửa hàng") || nd_mini_str_has(buf, "tạp hóa") ||
                 nd_mini_str_has(buf, "y phục") || nd_mini_str_has(buf, "trang sức") ||
                 nd_mini_str_has(buf, "tiệm") || nd_mini_str_has(buf, "bùa")) {
        best = NPC_ICON_SHOP;
      } else if (nd_mini_str_has(buf, "xa phu") || nd_mini_str_has(buf, "dịch chuyển") ||
                 nd_mini_str_has(buf, "trạm dịch")) {
        best = NPC_ICON_WARP;
      } else if (nd_mini_str_has(buf, "chưởng môn") || nd_mini_str_has(buf, "trưởng lão") ||
                 nd_mini_str_has(buf, "sư phụ") || nd_mini_str_has(buf, "võ quán") ||
                 nd_mini_str_has(buf, "môn phái")) {
        best = NPC_ICON_MASTER;
      }
    }
  }

  if (uid > 0 && g_uid_kind_count < 128) {
    g_uid_kind_cache[g_uid_kind_count].uid  = uid;
    g_uid_kind_cache[g_uid_kind_count].kind = best;
    g_uid_kind_count++;
  }
  return best;
}
#endif

static inline int nd_unity_obj_alive(void *obj) {
  return (uintptr_t)obj >= 0x100000ULL && *(void **)((uint8_t *)obj + 0x10) != NULL;
}

static void *nd_build_npc_icon_tex(int k) {
  static const NdColor bg_col[NPC_ICON_COUNT] = {
    { 0.96f, 0.56f, 0.14f, 1.0f }, /* 0 SMITH  orange-gold */
    { 0.98f, 0.84f, 0.20f, 1.0f }, /* 1 STORE  bright yellow-gold */
    { 0.18f, 0.82f, 0.36f, 1.0f }, /* 2 MED    emerald green */
    { 0.22f, 0.84f, 0.98f, 1.0f }, /* 3 SHOP   cyan */
    { 0.32f, 0.62f, 1.00f, 1.0f }, /* 4 WARP   royal blue */
    { 0.78f, 0.45f, 1.00f, 1.0f }, /* 5 MASTER violet */
    { 0.98f, 0.42f, 0.58f, 1.0f }, /* 6 EVENT  coral pink */
    { 0.88f, 0.84f, 0.70f, 0.92f },/* 7 TALK   warm ivory */
    { 0.90f, 0.08f, 0.08f, 1.0f }, /* 8 BOSS   crimson red */
  };
  static const NdColor fg_col[NPC_ICON_COUNT] = {
    { 1.0f, 0.96f, 0.86f, 1.0f }, /* 0 hammer */
    { 0.45f, 0.26f, 0.04f, 1.0f },/* 1 chest clasp */
    { 1.0f, 1.0f, 1.0f, 1.0f },   /* 2 medical cross */
    { 1.0f, 0.96f, 0.65f, 1.0f }, /* 3 coin/bag tie */
    { 1.0f, 1.0f, 1.0f, 1.0f },   /* 4 portal diamond */
    { 1.0f, 0.96f, 0.75f, 1.0f }, /* 5 star */
    { 1.0f, 1.0f, 1.0f, 1.0f },   /* 6 sparkle */
    { 1.0f, 1.0f, 1.0f, 1.0f },   /* 7 dot center */
    { 1.0f, 0.94f, 0.78f, 1.0f }, /* 8 boss demon face */
  };
  const NdColor clear_c = { 0.0f, 0.0f, 0.0f, 0.0f };
  const NdColor out_c   = { 0.07f, 0.05f, 0.04f, 0.96f };

  void *tex = g_il2cpp.object_new(g_tex2d_cls);
  if (!tex) return NULL;
  if (g_fn_tex_ctor4)
    g_fn_tex_ctor4(tex, 16, 16, 4 /* TextureFormat.RGBA32 */, 0u, NULL);
  else
    g_fn_tex_ctor2(tex, 16, 16, NULL);
  if (!nd_unity_obj_alive(tex)) return NULL;

  /* HideFlags.HideAndDontSave (61) includes DontUnloadUnusedAsset so Resources.UnloadUnusedAssets keeps runtime icons alive. */
  if (g_fn_obj_set_hideflags) g_fn_obj_set_hideflags(tex, 61, NULL);
  else if (g_fn_obj_dont_destroy) g_fn_obj_dont_destroy(tex, NULL);

  if (g_fn_tex_set_filter) g_fn_tex_set_filter(tex, 0, NULL); /* Point */
  if (g_fn_tex_set_wrap)   g_fn_tex_set_wrap(tex, 1, NULL);   /* Clamp */

  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      float dx = (float)x - 7.5f;
      float dy = (float)y - 7.5f;
      float r2 = dx * dx + dy * dy;
      NdColor c = clear_c;

      if (k == NPC_ICON_TALK) {
        float md = fabsf(dx) + fabsf(dy);
        if (md <= 6.2f) c = (md >= 4.4f) ? out_c : bg_col[k];
        if (r2 <= 2.2f) c = fg_col[k];
      } else {
        if (r2 <= 54.0f) {
          c = (r2 >= 36.0f) ? out_c : bg_col[k];
          int glyph = 0;
          if (k == NPC_ICON_SMITH) {
            if ((y >= 9 && y <= 11 && x >= 4 && x <= 11) || (y >= 4 && y <= 9 && x >= 7 && x <= 8))
              glyph = 1;
          } else if (k == NPC_ICON_STORE) {
            if ((y == 8 && x >= 4 && x <= 11) || (x >= 7 && x <= 8 && y >= 6 && y <= 9))
              glyph = 1;
          } else if (k == NPC_ICON_MED) {
            if ((x >= 7 && x <= 8 && y >= 4 && y <= 11) || (y >= 7 && y <= 8 && x >= 4 && x <= 11))
              glyph = 1;
          } else if (k == NPC_ICON_SHOP) {
            if (((x == 7 || x == 8) && y >= 4 && y <= 11) || (y == 10 && x >= 6 && x <= 9))
              glyph = 1;
          } else if (k == NPC_ICON_WARP) {
            if (fabsf(dx) + fabsf(dy) <= 3.6f)
              glyph = 1;
          } else if (k == NPC_ICON_MASTER || k == NPC_ICON_EVENT) {
            if (((x >= 7 && x <= 8) && y >= 4 && y <= 11 && y != 6) || (y >= 7 && y <= 8 && x >= 5 && x <= 10 && k == NPC_ICON_MASTER))
              glyph = 1;
          } else if (k == NPC_ICON_BOSS) {
            /* Horned demon/boss face silhouette inside crimson badge */
            if (((x == 4 || x == 11) && y >= 10 && y <= 12) ||
                ((x == 5 || x == 10) && y == 10) ||
                ((x == 5 || x == 6 || x == 9 || x == 10) && y == 8) ||
                (y == 5 && x >= 5 && x <= 10 && (x != 7 && x != 8)) ||
                (y == 4 && x >= 6 && x <= 9))
              glyph = 1;
          }
          if (glyph) c = fg_col[k];
        }
      }
      g_fn_tex_set_pixel(tex, x, y, c, NULL);
    }
  }
  if (g_fn_tex_apply2)
    g_fn_tex_apply2(tex, 0u, 0u, NULL);
  else
    g_fn_tex_apply0(tex, NULL);
  if (!nd_unity_obj_alive(tex)) return NULL;

  if (!g_npc_tex_first_log) {
    g_npc_tex_first_log = 1;
    LOGI("il2cpp", "Minimap NPC tex init: ctor4=%d apply2=%d hf=%d wrap=%d destroy=%d",
         g_fn_tex_ctor4 != NULL, g_fn_tex_apply2 != NULL,
         g_fn_obj_set_hideflags != NULL, g_fn_tex_set_wrap != NULL,
         g_fn_obj_destroy != NULL);
  }
  return tex;
}

static void *nd_ensure_npc_icon_tex(int k) {
  if (k < 0 || k >= NPC_ICON_COUNT) return NULL;
  if (g_npc_icon_tex_gc[k] && g_il2cpp.gchandle_get_target) {
    void *tex = g_il2cpp.gchandle_get_target(g_npc_icon_tex_gc[k]);
    if (nd_unity_obj_alive(tex)) return tex;
    if (g_il2cpp.gchandle_free) g_il2cpp.gchandle_free(g_npc_icon_tex_gc[k]);
    g_npc_icon_tex_gc[k] = NULL;
    g_npc_icon_rebuilds++;
  }
  if (!g_tex2d_cls || !g_il2cpp.object_new || (!g_fn_tex_ctor4 && !g_fn_tex_ctor2) ||
      !g_fn_tex_set_pixel || (!g_fn_tex_apply2 && !g_fn_tex_apply0) || !g_il2cpp.gchandle_new) {
    if (!g_npc_icons_warned) {
      g_npc_icons_warned = 1;
      LOGW("il2cpp", "Minimap NPC icon textures unavailable (missing Texture2D symbols)");
    }
    return NULL;
  }
  void *tex = nd_build_npc_icon_tex(k);
  if (!tex) return NULL;
  g_npc_icon_tex_gc[k] = g_il2cpp.gchandle_new(tex, 0);
  return tex;
}

static void nd_reset_mini_npc_pool(void) {
  for (int i = 0; i < g_mini_pool_count; i++) {
    if (g_mini_pool[i].go_gc && g_il2cpp.gchandle_get_target) {
      void *go = g_il2cpp.gchandle_get_target(g_mini_pool[i].go_gc);
      if (nd_unity_obj_alive(go)) {
        if (g_fn_go_set_active2) g_fn_go_set_active2(go, 0u, NULL);
        if (g_fn_obj_destroy)    g_fn_obj_destroy(go, NULL);
      }
    }
    if (g_il2cpp.gchandle_free) {
      if (g_mini_pool[i].go_gc) g_il2cpp.gchandle_free(g_mini_pool[i].go_gc);
      if (g_mini_pool[i].ri_gc) g_il2cpp.gchandle_free(g_mini_pool[i].ri_gc);
      if (g_mini_pool[i].rt_gc) g_il2cpp.gchandle_free(g_mini_pool[i].rt_gc);
    }
    memset(&g_mini_pool[i], 0, sizeof(g_mini_pool[i]));
  }
  for (int i = 0; i < g_boss_pool_count; i++) {
    if (g_boss_pool[i].go_gc && g_il2cpp.gchandle_get_target) {
      void *go = g_il2cpp.gchandle_get_target(g_boss_pool[i].go_gc);
      if (nd_unity_obj_alive(go)) {
        if (g_fn_go_set_active2) g_fn_go_set_active2(go, 0u, NULL);
        if (g_fn_obj_destroy)    g_fn_obj_destroy(go, NULL);
      }
    }
    if (g_il2cpp.gchandle_free) {
      if (g_boss_pool[i].go_gc)   g_il2cpp.gchandle_free(g_boss_pool[i].go_gc);
      if (g_boss_pool[i].comp_gc) g_il2cpp.gchandle_free(g_boss_pool[i].comp_gc);
      if (g_boss_pool[i].rt_gc)   g_il2cpp.gchandle_free(g_boss_pool[i].rt_gc);
    }
    memset(&g_boss_pool[i], 0, sizeof(g_boss_pool[i]));
  }
  g_boss_pool_count     = 0;
  g_mini_pool_count     = 0;
  g_boss_last_rt_native = NULL;
  g_boss_last_scan_ms   = 0;
  g_boss_cache_count    = 0;
  g_boss_log_done       = 0;
}

#if 0 /* Custom NPC minimap circle slot allocator removed (clean TPL-style minimap). */
static MiniNpcSlot *nd_get_mini_npc_slot(int idx, void *mini_rt) {
  if (idx < 0 || idx >= MINI_NPC_POOL_MAX) return NULL;
  if (idx < g_mini_pool_count) {
    MiniNpcSlot *s = &g_mini_pool[idx];
    void *go = (s->go_gc && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(s->go_gc) : NULL;
    void *ri = (s->ri_gc && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(s->ri_gc) : NULL;
    void *rt = (s->rt_gc && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(s->rt_gc) : NULL;
    if (nd_unity_obj_alive(go) && nd_unity_obj_alive(ri) && nd_unity_obj_alive(rt))
      return s;
    if (nd_unity_obj_alive(go)) {
      if (g_fn_go_set_active2) g_fn_go_set_active2(go, 0u, NULL);
      if (g_fn_obj_destroy)    g_fn_obj_destroy(go, NULL);
    }
  }
  if (!g_go_cls || !g_rawimg_type_obj || !g_il2cpp.object_new || !g_fn_go_ctor_str ||
      !g_fn_go_add_comp || !g_fn_tf_set_parent || !g_fn_gr_get_rt ||
      !g_il2cpp.gchandle_new || !g_il2cpp.string_new)
    return NULL;

  void *go = g_il2cpp.object_new(g_go_cls);
  if (!go) return NULL;
  void *nm = g_il2cpp.string_new("NpcMiniPin");
  g_fn_go_ctor_str(go, nm, NULL);
  if (!nd_unity_obj_alive(go)) return NULL;
  if (g_fn_go_set_active2) g_fn_go_set_active2(go, 0u, NULL);

  void *ri = g_fn_go_add_comp(go, g_rawimg_type_obj, NULL);
  if (!nd_unity_obj_alive(ri)) {
    if (g_fn_obj_destroy) g_fn_obj_destroy(go, NULL);
    return NULL;
  }
  if (g_fn_gr_set_raycast) g_fn_gr_set_raycast(ri, 0u, NULL);
  void *rt = g_fn_gr_get_rt(ri, NULL);
  if (!nd_unity_obj_alive(rt)) {
    if (g_fn_obj_destroy) g_fn_obj_destroy(go, NULL);
    return NULL;
  }
  g_fn_tf_set_parent(rt, mini_rt, 0u, NULL);
  if (g_fn_tf_set_sib) g_fn_tf_set_sib(rt, 1, NULL);

  NdVec2 half = { 0.5f, 0.5f };
  if (g_fn_rt_set_amin)  g_fn_rt_set_amin(rt, half, NULL);
  if (g_fn_rt_set_amax)  g_fn_rt_set_amax(rt, half, NULL);
  if (g_fn_rt_set_pivot) g_fn_rt_set_pivot(rt, half, NULL);

  MiniNpcSlot *slot = &g_mini_pool[idx];
  if (idx < g_mini_pool_count && g_il2cpp.gchandle_free) {
    if (slot->go_gc) g_il2cpp.gchandle_free(slot->go_gc);
    if (slot->ri_gc) g_il2cpp.gchandle_free(slot->ri_gc);
    if (slot->rt_gc) g_il2cpp.gchandle_free(slot->rt_gc);
  }
  slot->go_gc      = g_il2cpp.gchandle_new(go, 0);
  slot->ri_gc      = g_il2cpp.gchandle_new(ri, 0);
  slot->rt_gc      = g_il2cpp.gchandle_new(rt, 0);
  slot->tex_idx    = -1;
  slot->tex_native = NULL;
  slot->last_sz    = 0.0f;
  slot->active     = 0;
  if (idx >= g_mini_pool_count) g_mini_pool_count = idx + 1;
  return slot;
}
#endif

static void *nd_get_boss_sprite(void) {
  if (g_boss_sprite_gc && g_il2cpp.gchandle_get_target) {
    void *sp = g_il2cpp.gchandle_get_target(g_boss_sprite_gc);
    if (nd_unity_obj_alive(sp)) return sp;
    if (g_il2cpp.gchandle_free) g_il2cpp.gchandle_free(g_boss_sprite_gc);
    g_boss_sprite_gc = NULL;
  }
  if (!g_orig_ui_cls || !g_fn_orig_ui_sprite5 || !g_img_type_obj ||
      !g_fn_img_set_sprite || !g_il2cpp.string_new || !g_il2cpp.gchandle_new)
    return NULL;
  if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(g_orig_ui_cls);
  void *name = g_il2cpp.string_new("MI_boss_map");
  if (!name) return NULL;
  void *sp = g_fn_orig_ui_sprite5(name, 0, 0, 32, 32, NULL);
  if (!nd_unity_obj_alive(sp)) return NULL;
  g_boss_sprite_gc = g_il2cpp.gchandle_new(sp, 0);
  return sp;
}

static MiniBossSlot *nd_get_mini_boss_slot(int idx, void *mini_rt, uint8_t want_sprite_img) {
  if (idx < 0 || idx >= MINI_BOSS_MAX) return NULL;
  if (idx < g_boss_pool_count) {
    MiniBossSlot *s = &g_boss_pool[idx];
    void *go   = (s->go_gc && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(s->go_gc) : NULL;
    void *comp = (s->comp_gc && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(s->comp_gc) : NULL;
    void *rt   = (s->rt_gc && g_il2cpp.gchandle_get_target) ? g_il2cpp.gchandle_get_target(s->rt_gc) : NULL;
    if (s->is_sprite_img == want_sprite_img &&
        nd_unity_obj_alive(go) && nd_unity_obj_alive(comp) && nd_unity_obj_alive(rt))
      return s;
    if (nd_unity_obj_alive(go)) {
      if (g_fn_go_set_active2) g_fn_go_set_active2(go, 0u, NULL);
      if (g_fn_obj_destroy)    g_fn_obj_destroy(go, NULL);
    }
  }
  void *comp_ty = want_sprite_img ? g_img_type_obj : g_rawimg_type_obj;
  if (!g_go_cls || !comp_ty || !g_il2cpp.object_new || !g_fn_go_ctor_str ||
      !g_fn_go_add_comp || !g_fn_tf_set_parent || !g_fn_gr_get_rt ||
      !g_il2cpp.gchandle_new || !g_il2cpp.string_new)
    return NULL;

  void *go = g_il2cpp.object_new(g_go_cls);
  if (!go) return NULL;
  void *nm = g_il2cpp.string_new("BossMiniPin");
  g_fn_go_ctor_str(go, nm, NULL);
  if (!nd_unity_obj_alive(go)) return NULL;
  if (g_fn_go_set_active2) g_fn_go_set_active2(go, 0u, NULL);

  void *comp = g_fn_go_add_comp(go, comp_ty, NULL);
  if (!nd_unity_obj_alive(comp)) {
    if (g_fn_obj_destroy) g_fn_obj_destroy(go, NULL);
    return NULL;
  }
  if (g_fn_gr_set_raycast) g_fn_gr_set_raycast(comp, 0u, NULL);
  void *rt = g_fn_gr_get_rt(comp, NULL);
  if (!nd_unity_obj_alive(rt)) {
    if (g_fn_obj_destroy) g_fn_obj_destroy(go, NULL);
    return NULL;
  }
  g_fn_tf_set_parent(rt, mini_rt, 0u, NULL);
  if (g_fn_tf_last_sib) g_fn_tf_last_sib(rt, NULL);
  else if (g_fn_tf_set_sib) g_fn_tf_set_sib(rt, 9999, NULL);

  NdVec2 half = { 0.5f, 0.5f };
  if (g_fn_rt_set_amin)  g_fn_rt_set_amin(rt, half, NULL);
  if (g_fn_rt_set_amax)  g_fn_rt_set_amax(rt, half, NULL);
  if (g_fn_rt_set_pivot) g_fn_rt_set_pivot(rt, half, NULL);

  MiniBossSlot *slot = &g_boss_pool[idx];
  if (idx < g_boss_pool_count && g_il2cpp.gchandle_free) {
    if (slot->go_gc)   g_il2cpp.gchandle_free(slot->go_gc);
    if (slot->comp_gc) g_il2cpp.gchandle_free(slot->comp_gc);
    if (slot->rt_gc)   g_il2cpp.gchandle_free(slot->rt_gc);
  }
  slot->go_gc         = g_il2cpp.gchandle_new(go, 0);
  slot->comp_gc       = g_il2cpp.gchandle_new(comp, 0);
  slot->rt_gc         = g_il2cpp.gchandle_new(rt, 0);
  slot->is_sprite_img = want_sprite_img;
  slot->bound_native  = NULL;
  slot->last_sz       = 0.0f;
  slot->active        = 0;
  if (idx >= g_boss_pool_count) g_boss_pool_count = idx + 1;
  return slot;
}

static int nd_mob_is_dead_fast(void *m) {
  if (!m) return 1;
  if (g_mob_off_state && *(const int32_t *)((const uint8_t *)m + g_mob_off_state) == 5)
    return 1;
  if (g_fn_mob_is_dead && g_fn_mob_is_dead(m, NULL) != 0)
    return 1;
  return 0;
}

static int nd_mobrec_is_real_boss(void *rec, void *sp, int32_t alive_cnt) {
  if (!rec || !g_mobrec_off_rank) return 0;
  int32_t rank = *(const int32_t *)((const uint8_t *)rec + g_mobrec_off_rank);
  if (rank < 2 || rank > 9) return 0;
  if (g_mobrec_off_hp) {
    int32_t hp = *(const int32_t *)((const uint8_t *)rec + g_mobrec_off_hp);
    /* Rank 2 includes shadow/mini-bosses (e.g. 4773..4779, hp < 700k);
     * only genuine named Field Bosses (hp >= 1M) and Rank 3+ World Bosses show skull pins. */
    if (rank == 2) {
      if (hp < 1000000) return 0;
    } else {
      if (hp < 50000) return 0;
    }
  }
  if (g_mobrec_off_level) {
    int32_t lv = *(const int32_t *)((const uint8_t *)rec + g_mobrec_off_level);
    if (lv < 10) return 0;
  }
  if (g_mobrec_off_atk) {
    int32_t atk = *(const int32_t *)((const uint8_t *)rec + g_mobrec_off_atk);
    if (atk <= 0) return 0;
  }
  if (sp) {
    if (alive_cnt > 4) return 0;
    int32_t eff_resp = 0;
    if (g_mgs_off_rmin)
      eff_resp = *(const int32_t *)((const uint8_t *)sp + g_mgs_off_rmin);
    if (eff_resp <= 0 && g_mobrec_off_rmin)
      eff_resp = *(const int32_t *)((const uint8_t *)rec + g_mobrec_off_rmin);
    if (eff_resp < 1200) return 0;
  }
  return 1;
}

static int nd_boss_cache_add(int *cnt, int32_t mid, float x, float z) {
  if (*cnt >= MINI_BOSS_MAX) return 0;
  for (int j = 0; j < *cnt; j++) {
    float dx = g_boss_cache[j].x - x;
    float dz = g_boss_cache[j].z - z;
    if (g_boss_cache[j].monsterId == mid && (dx * dx + dz * dz) < 2.25f)
      return 0;
  }
  g_boss_cache[*cnt].monsterId = mid;
  g_boss_cache[*cnt].x = x;
  g_boss_cache[*cnt].z = z;
  (*cnt)++;
  return 1;
}

static void nd_refresh_minimap_bosses(void *rt_native) {
  if (!g_fn_obj_find_by_type3 || !g_fn_comp_get_tf || !g_fn_tf_get_pos)
    return;
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  uint64_t now_ms = (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
  if (rt_native == g_boss_last_rt_native && (now_ms - g_boss_last_scan_ms) < 1000ULL)
    return;
  if (rt_native != g_boss_last_rt_native) g_boss_log_done = 0;
  g_boss_last_rt_native = rt_native;
  g_boss_last_scan_ms   = now_ms;

  int cnt = 0;
  int sp_boss_cnt = 0;
  int standalone_cnt = 0;

  /* 1. Primary scan via MobGroupSpawner (includes >250m culled field bosses whose MobAI.Start hasn't run yet) */
  if (g_mgs_type_obj && g_mgs_off_mid && g_mgs_off_alive && g_fn_mobdb_get && g_mobrec_off_rank) {
    void *spawners = g_fn_obj_find_by_type3(g_mgs_type_obj, 1 /* IncludeInactive */, 0 /* None */, NULL);
    if (spawners) {
      uint32_t slen = *(const uint32_t *)((const uint8_t *)spawners + 24);
      void **selems = (void **)((uint8_t *)spawners + 32);
      struct { int32_t mid; int32_t sp_cnt; int32_t tot_alive; } mid_stats[256];
      int n_mids = 0;
      for (uint32_t i = 0; i < slen; i++) {
        void *sp = selems[i];
        if (!nd_unity_obj_alive(sp)) continue;
        int32_t mid = *(const int32_t *)((const uint8_t *)sp + g_mgs_off_mid);
        int32_t alive_cnt = *(const int32_t *)((const uint8_t *)sp + g_mgs_off_alive);
        if (mid <= 0 || alive_cnt <= 0) continue;
        int found = -1;
        for (int j = 0; j < n_mids; j++) {
          if (mid_stats[j].mid == mid) { found = j; break; }
        }
        if (found >= 0) {
          mid_stats[found].sp_cnt++;
          mid_stats[found].tot_alive += alive_cnt;
        } else if (n_mids < 256) {
          mid_stats[n_mids].mid = mid;
          mid_stats[n_mids].sp_cnt = 1;
          mid_stats[n_mids].tot_alive = alive_cnt;
          n_mids++;
        }
      }
      for (uint32_t i = 0; i < slen && cnt < MINI_BOSS_MAX; i++) {
        void *sp = selems[i];
        if (!nd_unity_obj_alive(sp)) continue;
        int32_t mid = *(const int32_t *)((const uint8_t *)sp + g_mgs_off_mid);
        int32_t alive_cnt = *(const int32_t *)((const uint8_t *)sp + g_mgs_off_alive);
        if (mid <= 0 || alive_cnt <= 0) continue;

        int skip_cluster = 0;
        for (int j = 0; j < n_mids; j++) {
          if (mid_stats[j].mid == mid) {
            if (mid_stats[j].sp_cnt > 2 || mid_stats[j].tot_alive > 4)
              skip_cluster = 1;
            break;
          }
        }
        if (skip_cluster) continue;

        void *rec = g_fn_mobdb_get(mid, NULL);
        if (!nd_mobrec_is_real_boss(rec, sp, alive_cnt)) continue;

        void *members = g_mgs_off_members ? *(void **)((uint8_t *)sp + g_mgs_off_members) : NULL;
        void *m_arr_obj = members ? *(void **)((uint8_t *)members + 16) : NULL;
        int32_t m_cnt = (members && m_arr_obj) ? *(const int32_t *)((const uint8_t *)members + 24) : 0;
        uint32_t m_cap = m_arr_obj ? *(const uint32_t *)((const uint8_t *)m_arr_obj + 24) : 0;
        if (m_cnt < 0 || m_cnt > 128) m_cnt = 0;
        if ((uint32_t)m_cnt > m_cap) m_cnt = (int32_t)m_cap;
        void **m_arr = m_arr_obj ? (void **)((uint8_t *)m_arr_obj + 32) : NULL;

        void *hidden = g_mgs_off_hidden ? *(void **)((uint8_t *)sp + g_mgs_off_hidden) : NULL;
        int32_t h_cnt = hidden ? *(const int32_t *)((const uint8_t *)hidden + 32) : 0;
        if (m_cnt > 0 && h_cnt >= m_cnt) continue; /* All members currently dead & waiting for respawn */

        int has_started = 0;
        if (m_cnt > 0) {
          if (g_mob_off_spawner) {
            for (int32_t k = 0; k < m_cnt; k++) {
              void *m = m_arr[k];
              if (!nd_unity_obj_alive(m)) continue;
              if (*(void **)((uint8_t *)m + g_mob_off_spawner) == sp) {
                has_started = 1;
                break;
              }
            }
          }
          if (!has_started && g_fn_comp_get_go && g_fn_go_active_self) {
            void *sgo = g_fn_comp_get_go(sp, NULL);
            if (sgo && g_fn_go_active_self(sgo, NULL))
              has_started = 1;
          }
        }

        if (has_started) {
          for (int32_t k = 0; k < m_cnt && cnt < MINI_BOSS_MAX; k++) {
            void *m = m_arr[k];
            if (!nd_unity_obj_alive(m)) continue;
            if (nd_mob_is_dead_fast(m)) continue;
            if (g_fn_comp_get_go && g_fn_go_active_self) {
              void *mgo = g_fn_comp_get_go(m, NULL);
              if (!mgo || !g_fn_go_active_self(mgo, NULL)) continue;
            }
            void *tf = g_fn_comp_get_tf(m, NULL);
            if (!tf) continue;
            NdVec3 pos = g_fn_tf_get_pos(tf, NULL);
            if (nd_boss_cache_add(&cnt, mid, pos.x, pos.z)) sp_boss_cnt++;
          }
        } else if (m_cnt == 0) {
          /* Spawner was culled >250m before Start() ran -> boss is alive & waiting at its spawn point */
          void *points = g_mgs_off_points ? *(void **)((uint8_t *)sp + g_mgs_off_points) : NULL;
          int32_t plen = points ? *(const int32_t *)((const uint8_t *)points + 24) : 0;
          if (points && plen > 0) {
            int32_t npts = (alive_cnt < plen) ? alive_cnt : plen;
            if (npts > 8) npts = 8;
            for (int32_t p = 0; p < npts && cnt < MINI_BOSS_MAX; p++) {
              const float *xyz = (const float *)((const uint8_t *)points + 32 + (size_t)p * 12);
              if (nd_boss_cache_add(&cnt, mid, xyz[0], xyz[2])) sp_boss_cnt++;
            }
          } else {
            void *stf = g_fn_comp_get_tf(sp, NULL);
            if (stf) {
              NdVec3 pos = g_fn_tf_get_pos(stf, NULL);
              if (nd_boss_cache_add(&cnt, mid, pos.x, pos.z)) sp_boss_cnt++;
            }
          }
        }
      }
    }
  }

  /* 2. Secondary scan for non-spawner active bosses (e.g. dungeon / quest / standalone MobAI) */
  if (g_mobai_type_obj && g_mobrec_off_rank) {
    void *mobs = g_fn_obj_find_by_type3(g_mobai_type_obj, 1 /* Include culled */, 0 /* None */, NULL);
    if (mobs) {
      uint32_t mlen = *(const uint32_t *)((const uint8_t *)mobs + 24);
      void **melems = (void **)((uint8_t *)mobs + 32);
      for (uint32_t i = 0; i < mlen && cnt < MINI_BOSS_MAX; i++) {
        void *m = melems[i];
        if (!nd_unity_obj_alive(m)) continue;
        void *spawner = g_mob_off_spawner ? *(void **)((uint8_t *)m + g_mob_off_spawner) : NULL;
        if (spawner) continue; /* handled by MobGroupSpawner pass above */

        if (g_fn_comp_get_go && g_fn_go_active_hier) {
          void *mgo = g_fn_comp_get_go(m, NULL);
          if (!mgo || !g_fn_go_active_hier(mgo, NULL)) continue;
        } else {
          continue;
        }
        if (nd_mob_is_dead_fast(m)) continue;

        int32_t mid = g_mob_off_mid ? *(const int32_t *)((const uint8_t *)m + g_mob_off_mid) : 0;
        void *rec = g_mob_off_rec ? *(void **)((uint8_t *)m + g_mob_off_rec) : NULL;
        if (!rec && mid > 0 && g_fn_mobdb_get) rec = g_fn_mobdb_get(mid, NULL);
        if (!nd_mobrec_is_real_boss(rec, NULL, 1)) continue;

        void *tf = g_fn_comp_get_tf(m, NULL);
        if (!tf) continue;
        NdVec3 pos = g_fn_tf_get_pos(tf, NULL);
        if (nd_boss_cache_add(&cnt, mid, pos.x, pos.z)) standalone_cnt++;
      }
    }
  }
  g_boss_cache_count = cnt;

  g_boss_using_native = 0;
  void *zs = g_fn_zs_get_i ? g_fn_zs_get_i(NULL) : NULL;
  if (nd_unity_obj_alive(zs) && g_zs_cls && g_zs_fld_map_bosses && g_zs_fld_map_bosses_zone &&
      g_boss_mark_cls && g_il2cpp.array_new && g_il2cpp.field_static_set_value) {
    if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(g_zs_cls);
    int32_t zs_zone = g_zs_off_zone ? *(const int32_t *)((const uint8_t *)zs + g_zs_off_zone) : 0;
    void *arr = g_il2cpp.array_new(g_boss_mark_cls, (uintptr_t)cnt);
    if (arr) {
      NdBossMark *elems = (NdBossMark *)((uint8_t *)arr + 32);
      for (int i = 0; i < cnt; i++) {
        elems[i].monsterId = g_boss_cache[i].monsterId;
        float rx = g_boss_cache[i].x;
        float rz = g_boss_cache[i].z;
        if (rx > 32767.0f) rx = 32767.0f; else if (rx < -32768.0f) rx = -32768.0f;
        if (rz > 32767.0f) rz = 32767.0f; else if (rz < -32768.0f) rz = -32768.0f;
        elems[i].x = (int16_t)(rx >= 0.0f ? (rx + 0.5f) : (rx - 0.5f));
        elems[i].z = (int16_t)(rz >= 0.0f ? (rz + 0.5f) : (rz - 0.5f));
      }
      g_il2cpp.field_static_set_value(g_zs_fld_map_bosses, arr);
      g_il2cpp.field_static_set_value(g_zs_fld_map_bosses_zone, &zs_zone);
      g_boss_using_native = 1;
    }
  }
  if (!g_boss_log_done) {
    g_boss_log_done = 1;
    void *bsp = nd_get_boss_sprite();
    LOGI("il2cpp", "Minimap bosses synced: count=%d (sp=%d standalone=%d) native=%d zs=%p sprite=%p",
         cnt, sp_boss_cnt, standalone_cnt, g_boss_using_native, zs, bsp);
  }
}

static void hk_mh_update_qmarks(void *self, float u, float v, float w, float h, void *mi) {
  if (self && g_mh_off_mini_rt) {
    void *pre_rt = *(void **)((uint8_t *)self + g_mh_off_mini_rt);
    if (nd_unity_obj_alive(pre_rt))
      nd_refresh_minimap_bosses(*(void **)((uint8_t *)pre_rt + 0x10));
  }

  if (g_orig_mh_update_qmarks)
    g_orig_mh_update_qmarks(self, u, v, w, h, mi);

  if (!self || !g_fn_mh_mini_uv || !g_fn_ri_get_uvrect || !g_fn_comp_get_go ||
      !g_fn_comp_get_tf || !g_fn_tf_get_pos || !g_fn_rt_set_apos || !g_fn_rt_set_size ||
      !g_fn_ri_set_tex || !g_fn_go_set_active2 || !g_il2cpp.gchandle_get_target)
    return;

  void *mini_rt  = *(void **)((uint8_t *)self + g_mh_off_mini_rt);
  void *mini_raw = *(void **)((uint8_t *)self + g_mh_off_mini_raw);
  if (!nd_unity_obj_alive(mini_rt) || !nd_unity_obj_alive(mini_raw)) {
    if (g_mini_pool_count > 0) nd_reset_mini_npc_pool();
    return;
  }

  /* Custom colored NPC circle overlay removed to match TPL clean minimap (?/! quest marks + bosses). */
  if (g_mini_pool_count > 0) nd_reset_mini_npc_pool();
  (void)g_mh_off_npcs;

  NdRect uv = g_fn_ri_get_uvrect(mini_raw, NULL);
  if (uv.w <= 1e-5f || uv.h <= 1e-5f || w <= 1.0f || h <= 1.0f) return;

  uint8_t expanded = g_mh_off_mini_exp ? *(const uint8_t *)((const uint8_t *)self + g_mh_off_mini_exp) : 0u;
  int is_big = (expanded != 0u || w >= 260.0f) ? 1 : 0;

  /* Dedicated top-most boss pin pool using official mobile MI_boss_map sprite (or NPC_ICON_BOSS fallback) */
  int boss_used = 0;
  if (!g_boss_using_native && g_boss_cache_count > 0) {
    void *bsp = nd_get_boss_sprite();
    uint8_t use_sprite = nd_unity_obj_alive(bsp) ? 1u : 0u;
    void *basset = use_sprite ? bsp : nd_ensure_npc_icon_tex(NPC_ICON_BOSS);
    if (nd_unity_obj_alive(basset)) {
      void *basset_native = *(void **)((uint8_t *)basset + 0x10);
      for (int i = 0; i < g_boss_cache_count && boss_used < MINI_BOSS_MAX; i++) {
        NdVec3 bpos = { g_boss_cache[i].x, 0.0f, g_boss_cache[i].z };
        float nu = 0.0f, nv = 0.0f;
        if (!g_fn_mh_mini_uv(bpos, &nu, &nv, NULL)) continue;
        float nx = (nu - uv.x) / uv.w;
        float ny = (nv - uv.y) / uv.h;
        if (nx < 0.02f || nx > 0.98f || ny < 0.02f || ny > 0.98f) continue;

        MiniBossSlot *slot = nd_get_mini_boss_slot(boss_used, mini_rt, use_sprite);
        if (!slot) break;
        void *go   = g_il2cpp.gchandle_get_target(slot->go_gc);
        void *comp = g_il2cpp.gchandle_get_target(slot->comp_gc);
        void *rt   = g_il2cpp.gchandle_get_target(slot->rt_gc);
        if (!nd_unity_obj_alive(go) || !nd_unity_obj_alive(comp) || !nd_unity_obj_alive(rt)) continue;

        int need_bind = (slot->bound_native != basset_native);
        if (!need_bind) {
          if (use_sprite && g_fn_img_get_sprite) {
            void *cur_sp = g_fn_img_get_sprite(comp, NULL);
            if (!nd_unity_obj_alive(cur_sp) || *(void **)((uint8_t *)cur_sp + 0x10) != basset_native)
              need_bind = 1;
          } else if (!use_sprite && g_fn_ri_get_tex) {
            void *cur_tx = g_fn_ri_get_tex(comp, NULL);
            if (!nd_unity_obj_alive(cur_tx) || *(void **)((uint8_t *)cur_tx + 0x10) != basset_native)
              need_bind = 1;
          }
        }
        if (need_bind) {
          if (use_sprite && g_fn_img_set_sprite)
            g_fn_img_set_sprite(comp, basset, NULL);
          else if (!use_sprite)
            g_fn_ri_set_tex(comp, basset, NULL);
          slot->bound_native = basset_native;
        }
        float bsz = is_big ? 24.0f : 16.0f;
        if (slot->last_sz != bsz) {
          NdVec2 svec = { bsz, bsz };
          g_fn_rt_set_size(rt, svec, NULL);
          slot->last_sz = bsz;
        }
        NdVec2 pvec = { (nx - 0.5f) * w, (ny - 0.5f) * h };
        g_fn_rt_set_apos(rt, pvec, NULL);
        if (g_fn_tf_last_sib) g_fn_tf_last_sib(rt, NULL);
        if (slot->active != 1u) {
          g_fn_go_set_active2(go, 1u, NULL);
          slot->active = 1u;
        }
        boss_used++;
      }
    }
  }
  for (int i = boss_used; i < g_boss_pool_count; i++) {
    MiniBossSlot *slot = &g_boss_pool[i];
    if (slot->active != 0u) {
      void *go = slot->go_gc ? g_il2cpp.gchandle_get_target(slot->go_gc) : NULL;
      if (nd_unity_obj_alive(go))
        g_fn_go_set_active2(go, 0u, NULL);
      slot->active = 0u;
    }
  }
}

/* -- 3H. NPC Dialog Joy-Con Navigation (Left Stick / D-Pad + A Select + B Back) -- */
typedef uint8_t (*fn_u8_0)(void *mi);
typedef void    (*fn_rt_get_corners)(void *rt, void *v3_arr, void *mi);
typedef NdVec3  (*fn_tf_inv_pt)(void *tf, NdVec3 pos, void *mi);
typedef void    (*fn_evtrig_exec)(void *trig, int32_t ev_id, void *ev_data, void *mi);
typedef void   *(*fn_p_0)(void *mi);
typedef void    (*fn_ndw_wheel)(void *self, float d, void *mi);

static fn_v_pm           g_orig_ndw_late_update    = NULL;
static fn_u8_0           g_fn_ndw_is_open          = NULL;
static fn_v_p            g_fn_ndw_close_modal      = NULL;
static fn_v_p            g_fn_ndw_back_menu        = NULL;
static fn_v_p            g_fn_ndw_close            = NULL;
static fn_ndw_wheel      g_fn_ndw_on_wheel         = NULL;
static fn_v_p            g_fn_btn_press            = NULL;
static fn_u8_p           g_fn_sel_interactable     = NULL;
static fn_evtrig_exec    g_fn_evtrig_exec          = NULL;
static fn_p_p            g_fn_evtrig_get_triggers  = NULL;
static fn_p_0            g_fn_evsys_current        = NULL;
static fn_v_pp           g_fn_ped_ctor1            = NULL;
static fn_rt_get_corners g_fn_rt_world_corners     = NULL;
static fn_tf_inv_pt      g_fn_tf_inv_pt            = NULL;

static void *g_btn_type_obj     = NULL;
static void *g_evtrig_type_obj  = NULL;
static void *g_rt_type_obj      = NULL;
static void *g_v3_cls           = NULL;
static void *g_ped_cls          = NULL;
static size_t g_evt_entry_off_id = 16;

static size_t g_ndw_off_canvas   = 0;
static size_t g_ndw_off_modal    = 0;
static size_t g_ndw_sub_offs[14] = { 0 };

static void *g_nav_corners_gc  = NULL;
static void *g_nav_ped_gc      = NULL;
static void *g_nav_cur_go_gc   = NULL;
static void *g_nav_cur_rt_gc   = NULL;
static void *g_nav_cur_tex_gc  = NULL;
static void *g_nav_focus_go    = NULL;
static int   g_nav_prev_modal  = 0;
static int   g_nav_dir_x       = 0;
static int   g_nav_dir_y       = 0;
static float g_nav_next_rep_t  = 0.0f;

static int nd_npc_dialog_is_open(void) {
  return (g_fn_ndw_is_open && g_fn_ndw_is_open(NULL)) ? 1 : 0;
}

typedef struct {
  void   *go;
  void   *comp;
  uint8_t is_btn;
  int32_t trig_ev;
  float   cx, cy;
  float   lx, ly, lw, lh;
} NdNavTarget;

#define ND_NAV_MAX 96

static void *nd_nav_ensure_corners_arr(void) {
  void *arr = nd_gc_target(g_nav_corners_gc);
  if (arr) return arr;
  if (!g_v3_cls || !g_il2cpp.array_new) return NULL;
  arr = g_il2cpp.array_new(g_v3_cls, 4);
  if (arr) nd_gc_set(&g_nav_corners_gc, arr);
  return arr;
}

static void *nd_nav_ensure_ped(void) {
  void *ped = nd_gc_target(g_nav_ped_gc);
  if (ped) return ped;
  if (!g_ped_cls || !g_il2cpp.object_new || !g_fn_ped_ctor1 || !g_fn_evsys_current) return NULL;
  void *es = g_fn_evsys_current(NULL);
  if (!es) return NULL;
  ped = g_il2cpp.object_new(g_ped_cls);
  if (!ped) return NULL;
  g_fn_ped_ctor1(ped, es, NULL);
  nd_gc_set(&g_nav_ped_gc, ped);
  return ped;
}

static void *nd_nav_ensure_cursor_tex(void) {
  void *tex = nd_gc_target(g_nav_cur_tex_gc);
  if (tex && nd_unity_obj_alive(tex)) return tex;
  if (!g_tex2d_cls || !g_il2cpp.object_new || (!g_fn_tex_ctor4 && !g_fn_tex_ctor2) ||
      !g_fn_tex_set_pixel || (!g_fn_tex_apply2 && !g_fn_tex_apply0))
    return NULL;
  tex = g_il2cpp.object_new(g_tex2d_cls);
  if (!tex) return NULL;
  if (g_fn_tex_ctor4) g_fn_tex_ctor4(tex, 16, 16, 4, 0u, NULL);
  else                g_fn_tex_ctor2(tex, 16, 16, NULL);
  if (g_fn_obj_set_hideflags) g_fn_obj_set_hideflags(tex, 61, NULL);
  if (g_fn_tex_set_filter)    g_fn_tex_set_filter(tex, 0, NULL);
  if (g_fn_tex_set_wrap)      g_fn_tex_set_wrap(tex, 1, NULL);
  for (int y = 0; y < 16; y++) {
    for (int x = 0; x < 16; x++) {
      int edge = (x == 0 || x == 15 || y == 0 || y == 15);
      NdColor c = edge
          ? (NdColor){ 1.00f, 0.85f, 0.28f, 0.96f }
          : (NdColor){ 1.00f, 0.85f, 0.28f, 0.14f };
      g_fn_tex_set_pixel(tex, x, y, c, NULL);
    }
  }
  if (g_fn_tex_apply2) g_fn_tex_apply2(tex, 0u, 0u, NULL);
  else                 g_fn_tex_apply0(tex, NULL);
  nd_gc_set(&g_nav_cur_tex_gc, tex);
  return tex;
}

static void nd_nav_update_cursor(void *canvas_tf, const NdNavTarget *t) {
  void *go = nd_gc_target(g_nav_cur_go_gc);
  void *rt = nd_gc_target(g_nav_cur_rt_gc);
  if (!t || !canvas_tf) {
    if (go && nd_unity_obj_alive(go) && g_fn_go_set_active2)
      g_fn_go_set_active2(go, 0u, NULL);
    return;
  }
  if (!go || !nd_unity_obj_alive(go) || !rt || !nd_unity_obj_alive(rt)) {
    void *tex = nd_nav_ensure_cursor_tex();
    if (!tex || !g_go_cls || !g_rawimg_type_obj || !g_il2cpp.object_new ||
        !g_fn_go_ctor_str || !g_fn_go_add_comp || !g_fn_gr_get_rt || !g_fn_ri_set_tex)
      return;
    go = g_il2cpp.object_new(g_go_cls);
    if (!go) return;
    g_fn_go_ctor_str(go, g_il2cpp.string_new("NxNavCursor"), NULL);
    if (!nd_unity_obj_alive(go)) return;
    void *ri = g_fn_go_add_comp(go, g_rawimg_type_obj, NULL);
    if (!nd_unity_obj_alive(ri)) {
      if (g_fn_obj_destroy) g_fn_obj_destroy(go, NULL);
      return;
    }
    if (g_fn_gr_set_raycast) g_fn_gr_set_raycast(ri, 0u, NULL);
    g_fn_ri_set_tex(ri, tex, NULL);
    rt = g_fn_gr_get_rt(ri, NULL);
    if (!nd_unity_obj_alive(rt)) {
      if (g_fn_obj_destroy) g_fn_obj_destroy(go, NULL);
      return;
    }
    nd_gc_set(&g_nav_cur_go_gc, go);
    nd_gc_set(&g_nav_cur_rt_gc, rt);
  }
  if (g_fn_tf_set_parent) g_fn_tf_set_parent(rt, canvas_tf, 0u, NULL);
  NdVec2 half = { 0.5f, 0.5f };
  if (g_fn_rt_set_amin)  g_fn_rt_set_amin(rt, half, NULL);
  if (g_fn_rt_set_amax)  g_fn_rt_set_amax(rt, half, NULL);
  if (g_fn_rt_set_pivot) g_fn_rt_set_pivot(rt, half, NULL);
  if (g_fn_rt_set_apos)  g_fn_rt_set_apos(rt, (NdVec2){ t->lx, t->ly }, NULL);
  if (g_fn_rt_set_size)  g_fn_rt_set_size(rt, (NdVec2){ t->lw + 8.0f, t->lh + 8.0f }, NULL);
  if (g_fn_go_set_active2) g_fn_go_set_active2(go, 1u, NULL);
  if (g_fn_tf_last_sib)    g_fn_tf_last_sib(rt, NULL);
}

static int nd_nav_trigger_click_id(void *trig) {
  if (!trig || !g_fn_evtrig_get_triggers) return -1;
  void *list = g_fn_evtrig_get_triggers(trig, NULL);
  if (!list) return -1;
  void *items = *(void *const *)((const uint8_t *)list + 16);
  int32_t sz  = *(const int32_t *)((const uint8_t *)list + 24);
  if (!items || sz <= 0) return -1;
  uintptr_t cap = *(const uintptr_t *)((const uint8_t *)items + 24);
  if ((uintptr_t)sz < cap) cap = (uintptr_t)sz;
  void **elems = (void **)((uint8_t *)items + 32);
  int has_down = 0;
  for (uintptr_t i = 0; i < cap; i++) {
    void *e = elems[i];
    if (!e) continue;
    int32_t eid = *(const int32_t *)((const uint8_t *)e + g_evt_entry_off_id);
    if (eid == 4) return 4; /* PointerClick */
    if (eid == 2) has_down = 1; /* PointerDown */
  }
  return has_down ? 2 : -1;
}

static void nd_nav_scan_tf(void *tf, void *canvas_tf, void *corners_arr,
                           void *cursor_go, NdNavTarget *out, int *cnt) {
  if (!tf || !canvas_tf || !corners_arr || *cnt >= ND_NAV_MAX) return;
  if (!nd_unity_obj_alive(tf)) return;
  void *go = g_fn_comp_get_go ? g_fn_comp_get_go(tf, NULL) : NULL;
  if (!go || !nd_unity_obj_alive(go) || go == cursor_go) return;
  if (g_fn_go_active_hier && !g_fn_go_active_hier(go, NULL)) return;

  void *comp = NULL;
  uint8_t is_btn = 0;
  int32_t trig_ev = -1;
  void *btn = (g_btn_type_obj && g_fn_go_get_comp) ? g_fn_go_get_comp(go, g_btn_type_obj, NULL) : NULL;
  if (btn && nd_unity_obj_alive(btn)) {
    if ((!g_fn_beh_active_enabled || g_fn_beh_active_enabled(btn, NULL)) &&
        (!g_fn_sel_interactable || g_fn_sel_interactable(btn, NULL))) {
      comp = btn;
      is_btn = 1;
    }
  }
  if (!comp) {
    void *tr = (g_evtrig_type_obj && g_fn_go_get_comp) ? g_fn_go_get_comp(go, g_evtrig_type_obj, NULL) : NULL;
    if (tr && nd_unity_obj_alive(tr) &&
        (!g_fn_beh_active_enabled || g_fn_beh_active_enabled(tr, NULL))) {
      trig_ev = nd_nav_trigger_click_id(tr);
      if (trig_ev >= 0) comp = tr;
    }
  }
  if (comp && *cnt < ND_NAV_MAX && g_fn_rt_world_corners && g_fn_tf_inv_pt) {
    void *rt = (g_rt_type_obj && g_fn_go_get_comp) ? g_fn_go_get_comp(go, g_rt_type_obj, NULL) : NULL;
    if (rt && nd_unity_obj_alive(rt)) {
      g_fn_rt_world_corners(rt, corners_arr, NULL);
      const NdVec3 *wc = (const NdVec3 *)((const uint8_t *)corners_arr + 32);
      NdVec3 l0 = g_fn_tf_inv_pt(canvas_tf, wc[0], NULL);
      NdVec3 l2 = g_fn_tf_inv_pt(canvas_tf, wc[2], NULL);
      float lw = fabsf(l2.x - l0.x);
      float lh = fabsf(l2.y - l0.y);
      if (lw >= 8.0f && lh >= 8.0f && lw < 1400.0f && lh < 900.0f) {
        NdNavTarget *it = &out[*cnt];
        it->go = go;
        it->comp = comp;
        it->is_btn = is_btn;
        it->trig_ev = trig_ev;
        it->cx = (wc[0].x + wc[2].x) * 0.5f;
        it->cy = (wc[0].y + wc[2].y) * 0.5f;
        it->lx = (l0.x + l2.x) * 0.5f;
        it->ly = (l0.y + l2.y) * 0.5f;
        it->lw = lw;
        it->lh = lh;
        (*cnt)++;
      }
    }
  }

  if (g_fn_tf_child_count && g_fn_tf_get_child) {
    int32_t nc = g_fn_tf_child_count(tf, NULL);
    for (int32_t i = 0; i < nc && *cnt < ND_NAV_MAX; i++) {
      void *ch = g_fn_tf_get_child(tf, i, NULL);
      nd_nav_scan_tf(ch, canvas_tf, corners_arr, cursor_go, out, cnt);
    }
  }
}

static int nd_nav_pick_initial(const NdNavTarget *items, int n) {
  if (n <= 0) return -1;
  int best = 0;
  for (int i = 1; i < n; i++) {
    /* Top-most first (larger ly), then left-most (smaller lx) */
    if (items[i].ly > items[best].ly + 14.0f ||
        (fabsf(items[i].ly - items[best].ly) <= 14.0f && items[i].lx < items[best].lx))
      best = i;
  }
  return best;
}

static int nd_nav_step_dir(const NdNavTarget *items, int n, int cur, int dx, int dy) {
  if (n <= 1 || cur < 0 || cur >= n) return cur;
  const float fx = items[cur].lx, fy = items[cur].ly;
  int best = -1;
  float best_score = 1e9f;
  for (int i = 0; i < n; i++) {
    if (i == cur) continue;
    float vx = items[i].lx - fx;
    float vy = items[i].ly - fy;
    float along = vx * (float)dx + vy * (float)dy;
    if (along <= 4.0f) continue;
    float perp = fabsf(vx * (float)(-dy) + vy * (float)dx);
    float score = along + perp * 2.4f;
    if (score < best_score) {
      best_score = score;
      best = i;
    }
  }
  if (best >= 0) return best;
  /* Secondary cone for offset rows/columns */
  for (int i = 0; i < n; i++) {
    if (i == cur) continue;
    float vx = items[i].lx - fx;
    float vy = items[i].ly - fy;
    float along = vx * (float)dx + vy * (float)dy;
    if (along <= 1.0f) continue;
    float dist = sqrtf(vx * vx + vy * vy);
    if (dist < best_score) {
      best_score = dist;
      best = i;
    }
  }
  return (best >= 0) ? best : cur;
}

static void nd_nav_handle_npc_dialog(void *ndw) {
  if (!ndw || !g_ndw_off_canvas || !g_fn_comp_get_tf) return;
  void *canvas = *(void *const *)((const uint8_t *)ndw + g_ndw_off_canvas);
  if (!canvas || !nd_unity_obj_alive(canvas)) {
    nd_nav_update_cursor(NULL, NULL);
    return;
  }
  void *canvas_tf = g_fn_comp_get_tf(canvas, NULL);
  if (!canvas_tf) return;

  void *modal = g_ndw_off_modal ? *(void *const *)((const uint8_t *)ndw + g_ndw_off_modal) : NULL;
  int modal_open = (modal && nd_unity_obj_alive(modal) &&
                    (!g_fn_go_active_hier || g_fn_go_active_hier(modal, NULL))) ? 1 : 0;

  void *root_tf = modal_open ? g_fn_comp_get_tf(modal, NULL) : canvas_tf;
  void *corners_arr = nd_nav_ensure_corners_arr();
  if (!root_tf || !corners_arr) return;

  NdNavTarget items[ND_NAV_MAX];
  int n = 0;
  void *cursor_go = nd_gc_target(g_nav_cur_go_gc);
  nd_nav_scan_tf(root_tf, canvas_tf, corners_arr, cursor_go, items, &n);
  if (n <= 0) {
    g_nav_focus_go = NULL;
    nd_nav_update_cursor(canvas_tf, NULL);
    return;
  }

  int cur = -1;
  if (modal_open == g_nav_prev_modal && g_nav_focus_go) {
    for (int i = 0; i < n; i++) {
      if (items[i].go == g_nav_focus_go) { cur = i; break; }
    }
  }
  g_nav_prev_modal = modal_open;
  if (cur < 0) cur = nd_nav_pick_initial(items, n);

  /* Read Left Stick + D-Pad */
  float lx = 0.0f, ly = 0.0f;
  nd_input_left_stick(&lx, &ly);
  uint64_t held = nd_input_buttons_held();
  int dx = 0, dy = 0;
  if ((held & HidNpadButton_Left)  || lx < -0.45f) dx = -1;
  else if ((held & HidNpadButton_Right) || lx > 0.45f) dx = 1;
  if ((held & HidNpadButton_Up)    || ly > 0.45f) dy = 1;
  else if ((held & HidNpadButton_Down)  || ly < -0.45f) dy = -1;
  if (dx != 0 && dy != 0) {
    if (fabsf(lx) >= fabsf(ly)) dy = 0;
    else dx = 0;
  }

  float now = nd_time_now();
  if (dx != 0 || dy != 0) {
    int fire = 0;
    if (dx != g_nav_dir_x || dy != g_nav_dir_y) {
      fire = 1;
      g_nav_next_rep_t = now + 0.28f;
    } else if (now >= g_nav_next_rep_t) {
      fire = 1;
      g_nav_next_rep_t = now + 0.14f;
    }
    g_nav_dir_x = dx;
    g_nav_dir_y = dy;
    if (fire) {
      int nxt = nd_nav_step_dir(items, n, cur, dx, dy);
      if (nxt != cur) {
        cur = nxt;
        nd_play_ui_sfx_wav("Click01.wav");
      }
    }
  } else {
    g_nav_dir_x = 0;
    g_nav_dir_y = 0;
  }

  /* Right stick Y smoothly scrolls quest body or skills list */
  float rx = 0.0f, ry = 0.0f;
  nd_input_right_stick(&rx, &ry);
  (void)rx;
  if (fabsf(ry) > 0.35f && g_fn_ndw_on_wheel)
    g_fn_ndw_on_wheel(ndw, ry * 2.5f * nd_time_delta(), NULL);

  g_nav_focus_go = items[cur].go;
  nd_nav_update_cursor(canvas_tf, &items[cur]);

  uint64_t down = nd_input_consume_buttons_down(HidNpadButton_A | HidNpadButton_B);
  if (down & HidNpadButton_A) {
    const NdNavTarget *t = &items[cur];
    if (t->is_btn && g_fn_btn_press) {
      g_fn_btn_press(t->comp, NULL);
    } else if (!t->is_btn && g_fn_evtrig_exec) {
      void *ped = nd_nav_ensure_ped();
      g_fn_evtrig_exec(t->comp, t->trig_ev, ped, NULL);
    }
  } else if (down & HidNpadButton_B) {
    if (modal_open && g_fn_ndw_close_modal) {
      g_fn_ndw_close_modal(ndw, NULL);
    } else {
      int has_sub = 0;
      for (int s = 0; s < 14; s++) {
        if (!g_ndw_sub_offs[s]) continue;
        void *sub = *(void *const *)((const uint8_t *)ndw + g_ndw_sub_offs[s]);
        if (sub && nd_unity_obj_alive(sub)) { has_sub = 1; break; }
      }
      if (has_sub && g_fn_ndw_back_menu) g_fn_ndw_back_menu(ndw, NULL);
      else if (g_fn_ndw_close)          g_fn_ndw_close(ndw, NULL);
    }
  }
}

static void hk_ndw_late_update(void *self, void *mi) {
  if (g_orig_ndw_late_update)
    g_orig_ndw_late_update(self, mi);
  if (self && nd_npc_dialog_is_open()) {
    nd_nav_handle_npc_dialog(self);
  } else {
    g_nav_focus_go = NULL;
    g_nav_prev_modal = 0;
    nd_nav_update_cursor(NULL, NULL);
  }
}

/* ---- EnvSoundPoint Ambient Pacing ---- */
typedef void    (*fn_as_set_loop)(void *as, uint8_t loop, void *mi);
typedef void   *(*fn_as_get_clip)(void *as, void *mi);
typedef uint8_t (*fn_as_get_bool)(void *as, void *mi);
typedef float   (*fn_clip_get_len)(void *clip, void *mi);

static void          (*g_orig_env_sound_upd)(void *self, void *mi) = NULL;
static fn_as_set_loop  g_fn_as_set_loop     = NULL;
static fn_as_get_clip  g_fn_as_get_clip     = NULL;
static fn_as_get_bool  g_fn_as_get_playing  = NULL;
static fn_clip_get_len g_fn_clip_get_len    = NULL;
static size_t          g_esp_off_loop       = 0;
static size_t          g_esp_off_restart    = 0;
static size_t          g_esp_off_src        = 0;
static size_t          g_esp_off_playing    = 0;

static void hk_env_sound_update(void *self, void *mi) {
  if (nd_unity_obj_alive(self) && g_esp_off_src && g_esp_off_loop && g_esp_off_restart) {
    void *src = *(void **)((uint8_t *)self + g_esp_off_src);
    if (nd_unity_obj_alive(src) && g_fn_as_get_clip && g_fn_clip_get_len) {
      void *clip = g_fn_as_get_clip(src, NULL);
      if (nd_unity_obj_alive(clip)) {
        float len = g_fn_clip_get_len(clip, NULL);
        if (len > 0.05f && len < 12.0f) {
          *((uint8_t *)self + g_esp_off_loop) = 0;
          int32_t min_restart = (int32_t)(len + 16.0f + (float)(((uintptr_t)self >> 4) % 13u));
          int32_t cur_restart = *(int32_t *)((uint8_t *)self + g_esp_off_restart);
          if (cur_restart < min_restart)
            *(int32_t *)((uint8_t *)self + g_esp_off_restart) = min_restart;
          if (g_fn_as_set_loop && g_esp_off_playing && *((uint8_t *)self + g_esp_off_playing))
            g_fn_as_set_loop(src, 0, NULL);
        }
      }
    }
  }
  if (g_orig_env_sound_upd)
    g_orig_env_sound_upd(self, mi);
}

/* ---- View Distance + Matching Fog Optimization & LauLan RegenPoint Fix ---- */
typedef float   (*fn_cam_get_far)(void *self, void *mi);
typedef void    (*fn_cam_set_far)(void *self, float val, void *mi);
typedef uint8_t (*fn_pd_regen_point)(int32_t zone, int32_t areaId, void **out_scene, NdV2 *out_xz, void *mi);

static fn_cam_get_far    g_fn_cam_get_far     = NULL;
static fn_cam_set_far    g_fn_cam_set_far     = NULL;
static fn_v_pm           g_orig_zs_apply_far  = NULL;
static fn_v_pm           g_orig_env_drive_kf  = NULL;
static fn_v_pm           g_orig_env_apply     = NULL;
static size_t            g_env_off_fog_en     = 0;
static size_t            g_env_off_fog_start  = 0;
static size_t            g_env_off_fog_end    = 0;
static float             g_last_clamped_far   = -1.0f;
static fn_pd_regen_point g_orig_pd_regen_point = NULL;

static void *hk_scene_of_zone(int32_t zone, void *mi) {
  const char *ov = NULL;
  switch (zone) {
    case 14:
    case 67: ov = "TeDanHacKyLan_Play"; break;
    case 15:
    case 68: ov = "TeDanHuyetKyLan_Play"; break;
    case 21: ov = "BaVuongDong_Play"; break;
    case 66: ov = "BaVuongQuyet_Play"; break;
    case 71: ov = "ThanhDao_Play"; break;
    case 72: ov = "HaiNam_Play"; break;
    case 73: ov = "VoTanMaGiao_Play"; break;
    case 74: ov = "VoTanVoDang_Play"; break;
    default: break;
  }
  if (ov && g_il2cpp.string_new)
    return g_il2cpp.string_new(ov);
  return g_orig_scene_of_zone ? g_orig_scene_of_zone(zone, mi) : NULL;
}

typedef void *(*fn_ls_image_of)(void *scene_str, void *mi);
static fn_ls_image_of g_orig_ls_image_of = NULL;

static void *hk_ls_image_of(void *scene_str, void *mi) {
  if (scene_str && g_il2cpp.string_new) {
    char sc[96];
    sc[0] = '\0';
    il2cpp_str_to_utf8(scene_str, sc, sizeof(sc));
    const char *bg = NULL;
    if (strcmp(sc, "TeDanHacKyLan_Play") == 0)        bg = "us_LoadingBG_map_non_pk";
    else if (strcmp(sc, "TeDanHuyetKyLan_Play") == 0) bg = "us_LoadingBG_Map_WestTemple";
    else if (strcmp(sc, "HaiNam_Play") == 0)          bg = "";
    else if (strcmp(sc, "ThanhDao_Play") == 0)        bg = "";
    else if (strcmp(sc, "BaVuongQuyet_Play") == 0)    bg = "us_LoadingBG_map_Paewangdong";
    else if (strcmp(sc, "VoTanMaGiao_Play") == 0)     bg = "us_LoadingBG_map_magyo";
    else if (strcmp(sc, "VoTanVoDang_Play") == 0)     bg = "us_LoadingBG_map_moodang";
    if (bg) return g_il2cpp.string_new(bg);
  }
  return g_orig_ls_image_of ? g_orig_ls_image_of(scene_str, mi) : NULL;
}

typedef void *(*fn_json_fromjson_generic)(void *json_str, void *mi);
static fn_json_fromjson_generic g_orig_json_fromjson_generic = NULL;

typedef struct {
  void    *mi;
  int32_t  jlen;
  uint64_t hash;
  void    *gc;
} NdJsonCacheSlot;
static NdJsonCacheSlot g_json_cache[8];
static int             g_json_cache_n = 0;

static uint64_t nd_fnv1a_head(const char *s) {
  uint64_t h = 1469598103934665603ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= *p;
    h *= 1099511628211ULL;
  }
  return h ? h : 1ULL;
}

static void *hk_json_fromjson_boss_rules(void *json_str, void *mi) {
  int cacheable = 0;
  int32_t jlen = 0;
  uint64_t hh = 0;
  char head[96];
  head[0] = '\0';
  if (json_str) {
    jlen = *(const int32_t *)((const uint8_t *)json_str + 16);
    if (jlen >= 100000) {
      il2cpp_str_to_utf8(json_str, head, sizeof(head));
      if (strncmp(head, "{\"source\":", 10) == 0 ||
          strncmp(head, "{\n  \"source\":", 13) == 0) {
        cacheable = 1;
        hh = nd_fnv1a_head(head);
      }
    }
  }
  if (cacheable && g_il2cpp.gchandle_get_target) {
    for (int i = 0; i < g_json_cache_n; i++) {
      if (g_json_cache[i].mi == mi && g_json_cache[i].jlen == jlen &&
          g_json_cache[i].hash == hh && g_json_cache[i].gc) {
        void *cached = g_il2cpp.gchandle_get_target(g_json_cache[i].gc);
        if (cached) return cached;
      }
    }
  }
  void *res = g_orig_json_fromjson_generic ? g_orig_json_fromjson_generic(json_str, mi) : NULL;
  if (cacheable && res && g_il2cpp.gchandle_new && g_json_cache_n < 8) {
    int slot = g_json_cache_n++;
    g_json_cache[slot].mi   = mi;
    g_json_cache[slot].jlen = jlen;
    g_json_cache[slot].hash = hh;
    g_json_cache[slot].gc   = g_il2cpp.gchandle_new(res, 0);
    LOGI("mem", "JsonCache[%d] cached large JSON (mi=%p len=%d head=%.28s)", slot, mi, jlen, head);
  }
  return res;
}

typedef uint8_t (*fn_ic_load_image)(void *tex, void *byte_arr, void *mi);
static fn_ic_load_image g_fn_ic_load_image = NULL;
static void            *g_byte_cls         = NULL;
static size_t           g_ls_off_bg        = 0;
static void            *g_custom_loading_tex_gc[2] = { NULL, NULL };

static void nd_apply_custom_loading_bg(void *ls_this, const char *scene_name) {
  if (!ls_this || !scene_name || !g_ls_off_bg || !g_tex2d_cls || !g_fn_tex_ctor2 ||
      !g_byte_cls || !g_fn_ic_load_image || !g_fn_ri_set_tex ||
      !g_il2cpp.object_new || !g_il2cpp.array_new || !g_il2cpp.gchandle_new ||
      !g_il2cpp.gchandle_get_target)
    return;

  int slot = -1;
  const char *fname = NULL;
  if (strcmp(scene_name, "HaiNam_Play") == 0) {
    slot = 0; fname = "loading_hainam.jpg";
  } else if (strcmp(scene_name, "ThanhDao_Play") == 0) {
    slot = 1; fname = "loading_thanhdao.jpg";
  } else {
    return;
  }

  void *tex = NULL;
  if (g_custom_loading_tex_gc[slot]) {
    tex = g_il2cpp.gchandle_get_target(g_custom_loading_tex_gc[slot]);
  }
  if (!tex) {
    char path[512];
    snprintf(path, sizeof(path), "%s/assets/bin/Data/%s", cp_game_root(), fname);
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    if (fseek(fp, 0, SEEK_END) == 0) {
      long fsz = ftell(fp);
      if (fsz > 0 && fsz <= 4L * 1024L * 1024L && fseek(fp, 0, SEEK_SET) == 0) {
        size_t sz = (size_t)fsz;
        void *arr = g_il2cpp.array_new(g_byte_cls, (uintptr_t)sz);
        if (arr && fread((uint8_t *)arr + 32, 1, sz, fp) == sz) {
          void *t = g_il2cpp.object_new(g_tex2d_cls);
          if (t) {
            g_fn_tex_ctor2(t, 2, 2, NULL);
            if (g_fn_ic_load_image(t, arr, NULL)) {
              tex = t;
              g_custom_loading_tex_gc[slot] = g_il2cpp.gchandle_new(t, 0);
              LOGI("ui", "Loaded custom loading screen assets/bin/Data/%s (%zu B)", fname, sz);
            }
          }
        }
      }
    }
    fclose(fp);
  }
  if (!tex) return;

  void *bg = *(void **)((uint8_t *)ls_this + g_ls_off_bg);
  if (!nd_unity_obj_alive(bg)) return;
  if (g_il2cpp.object_get_class && g_il2cpp.class_get_name) {
    void *bcls = g_il2cpp.object_get_class(bg);
    const char *cname = bcls ? g_il2cpp.class_get_name(bcls) : NULL;
    if (cname && strcmp(cname, "RawImage") == 0) {
      g_fn_ri_set_tex(bg, tex, NULL);
    } else {
      LOGW("ui", "LoadingScreen._bg unexpected class '%s' for %s", cname ? cname : "?", fname);
    }
  }
}

typedef uint8_t  (*fn_br_guide)(void **out_title, void **out_text, void *mi);
typedef void    *(*fn_br_get_current)(void *mi);
typedef int32_t  (*fn_br_get_i32)(void *self, void *mi);
static fn_br_guide       g_orig_br_guide  = NULL;
static fn_br_get_current g_fn_br_current  = NULL;
static fn_br_get_i32     g_fn_br_stage    = NULL;
static fn_br_get_i32     g_fn_br_alive    = NULL;
static void             *g_br_guide_cur      = NULL;
static int32_t           g_br_guide_stage    = -1;
static int32_t           g_br_guide_alive    = -1;
static uint8_t           g_br_guide_ret      = 0;
static uint64_t          g_br_guide_ts_ms    = 0;
static int               g_br_guide_valid    = 0;
static void             *g_br_guide_title_gc = NULL;
static void             *g_br_guide_text_gc  = NULL;

static uint8_t hk_br_guide(void **out_title, void **out_text, void *mi) {
  void *cur = g_fn_br_current ? g_fn_br_current(NULL) : NULL;
  int32_t stg = (cur && g_fn_br_stage) ? g_fn_br_stage(cur, NULL) : -1;
  int32_t alv = (cur && g_fn_br_alive) ? g_fn_br_alive(cur, NULL) : -1;
  uint64_t now_ms = armTicksToNs(armGetSystemTick()) / 1000000ULL;
  if (cur && g_br_guide_valid && cur == g_br_guide_cur &&
      stg == g_br_guide_stage && alv == g_br_guide_alive &&
      (now_ms - g_br_guide_ts_ms) < 4000ULL &&
      g_il2cpp.gchandle_get_target) {
    void *t = g_br_guide_title_gc ? g_il2cpp.gchandle_get_target(g_br_guide_title_gc) : NULL;
    void *x = g_br_guide_text_gc  ? g_il2cpp.gchandle_get_target(g_br_guide_text_gc)  : NULL;
    if (!g_br_guide_ret || (t && x)) {
      if (out_title) *out_title = t;
      if (out_text)  *out_text  = x;
      return g_br_guide_ret;
    }
  }
  uint8_t ret = g_orig_br_guide ? g_orig_br_guide(out_title, out_text, mi) : 0;
  if (cur && g_il2cpp.gchandle_new) {
    if (g_br_guide_title_gc && g_il2cpp.gchandle_free) g_il2cpp.gchandle_free(g_br_guide_title_gc);
    if (g_br_guide_text_gc  && g_il2cpp.gchandle_free) g_il2cpp.gchandle_free(g_br_guide_text_gc);
    g_br_guide_title_gc = (out_title && *out_title) ? g_il2cpp.gchandle_new(*out_title, 0) : NULL;
    g_br_guide_text_gc  = (out_text  && *out_text)  ? g_il2cpp.gchandle_new(*out_text,  0) : NULL;
    g_br_guide_cur      = cur;
    g_br_guide_stage    = stg;
    g_br_guide_alive    = alv;
    g_br_guide_ret      = ret;
    g_br_guide_ts_ms    = now_ms;
    g_br_guide_valid    = 1;
  }
  return ret;
}

typedef void *(*fn_itemdb_load)(void *tsv_ta, void *mi);
typedef void  (*fn_ta_create)(void *self, void *text_str, void *mi);
static fn_itemdb_load g_orig_itemdb_load = NULL;
static void          *g_ta_cls = NULL;
static fn_ta_create   g_fn_ta_create = NULL;

static void *hk_itemdb_load(void *tsv_ta, void *mi) {
  void *use_ta = tsv_ta;
  if (g_ta_cls && g_fn_ta_create && g_il2cpp.object_new && g_il2cpp.string_new) {
    char path[512];
    snprintf(path, sizeof(path), "%s/assets/bin/Data/item_db_unity.tsv", cp_game_root());
    FILE *fp = fopen(path, "rb");
    if (fp) {
      if (fseek(fp, 0, SEEK_END) == 0) {
        long fsz = ftell(fp);
        if (fsz >= 100000L && fsz <= 16L * 1024L * 1024L && fseek(fp, 0, SEEK_SET) == 0) {
          size_t sz = (size_t)fsz;
          char *buf = (char *)malloc(sz + 1u);
          if (buf) {
            if (fread(buf, 1, sz, fp) == sz) {
              buf[sz] = '\0';
              void *str = g_il2cpp.string_new(buf);
              if (str) {
                void *ta = g_il2cpp.object_new(g_ta_cls);
                if (ta) {
                  g_fn_ta_create(ta, str, NULL);
                  if (*(void **)((uint8_t *)ta + 16) != NULL) {
                    use_ta = ta;
                    LOGI("itemdb", "ItemDatabase.Load overridden via TextAsset from item_db_unity.tsv (%zu B)", sz);
                  }
                }
              }
            }
            free(buf);
          }
        }
      }
      fclose(fp);
    }
  }
  return g_orig_itemdb_load ? g_orig_itemdb_load(use_ta, mi) : NULL;
}

typedef void *(*fn_patchres_load_text)(void *path_str, void *mi);
static fn_patchres_load_text g_orig_patchres_load_text = NULL;
static void                 *g_ox_npc_roles_gc         = NULL;
static struct {
  int32_t id;
  void   *gc;
} g_fxsim_cache[128];

static const char *nd_fxsim_id_from_key(const char *key) {
  if (!key) return NULL;
  const char *p = key;
  /* Match case-insensitive "FxSim/" prefix anywhere (e.g. "FxSim/75604") */
  if (!((p[0]=='F'||p[0]=='f') && (p[1]=='X'||p[1]=='x') &&
        (p[2]=='S'||p[2]=='s') && (p[3]=='I'||p[3]=='i') &&
        (p[4]=='M'||p[4]=='m') && p[5]=='/'))
    return NULL;
  const char *id = p + 6;
  size_t len = 0;
  while (id[len] != '\0') {
    if (id[len] < '0' || id[len] > '9' || len >= 15) return NULL;
    len++;
  }
  return (len > 0) ? id : NULL;
}

static void *nd_load_textasset_file(const char *path, void **gc_slot) {
  if (!path || !g_ta_cls || !g_fn_ta_create || !g_il2cpp.object_new || !g_il2cpp.string_new)
    return NULL;
  FILE *fp = fopen(path, "rb");
  if (!fp) return NULL;
  void *out_ta = NULL;
  if (fseek(fp, 0, SEEK_END) == 0) {
    long fsz = ftell(fp);
    if (fsz >= 16L && fsz <= 4L * 1024L * 1024L && fseek(fp, 0, SEEK_SET) == 0) {
      size_t sz = (size_t)fsz;
      char *buf = (char *)malloc(sz + 1u);
      if (buf) {
        if (fread(buf, 1, sz, fp) == sz) {
          buf[sz] = '\0';
          void *str = g_il2cpp.string_new(buf);
          if (str) {
            void *ta = g_il2cpp.object_new(g_ta_cls);
            if (ta) {
              g_fn_ta_create(ta, str, NULL);
              if (*(void **)((uint8_t *)ta + 16) != NULL) {
                if (g_fn_obj_set_hideflags) g_fn_obj_set_hideflags(ta, 61, NULL);
                if (gc_slot) nd_gc_set(gc_slot, ta);
                out_ta = ta;
              }
            }
          }
        }
        free(buf);
      }
    }
  }
  fclose(fp);
  return out_ta;
}

static void *hk_patchres_load_text(void *path_str, void *mi) {
  char key[192];
  key[0] = '\0';
  int can_override = (path_str && g_ta_cls && g_fn_ta_create && g_il2cpp.object_new && g_il2cpp.string_new);
  if (can_override) {
    il2cpp_str_to_utf8(path_str, key, sizeof(key));
    /* 1. Override/serve FxSim for +16..+25 weapon refine (75000..75999) and Awaken skills (9632..9660, 18112..18115) */
    const char *fxid = nd_fxsim_id_from_key(key);
    if (fxid) {
      int32_t id = (int32_t)strtol(fxid, NULL, 10);
      if ((id >= 75000 && id <= 75999) || (id >= 9632 && id <= 9660) || (id >= 18112 && id <= 18115) || id == 3146) {
        int empty = -1;
        for (int i = 0; i < 128; i++) {
          if (g_fxsim_cache[i].id == id) {
            void *cached = nd_gc_target(g_fxsim_cache[i].gc);
            if (cached && nd_unity_obj_alive(cached)) return cached;
            empty = i;
            break;
          }
          if (empty < 0 && g_fxsim_cache[i].id == 0) empty = i;
        }
        char path[512];
        snprintf(path, sizeof(path), "%s/assets/bin/Data/fxsim_awaken/%s.json", cp_game_root(), fxid);
        void **slot = (empty >= 0) ? &g_fxsim_cache[empty].gc : NULL;
        void *ta = nd_load_textasset_file(path, slot);
        if (ta) {
          if (empty >= 0) g_fxsim_cache[empty].id = id;
          LOGI("vfx", "PatchRes.LoadText(%s) served fxsim_awaken/%s.json", key, fxid);
          return ta;
        }
      }
    }
  }

  void *ret = g_orig_patchres_load_text ? g_orig_patchres_load_text(path_str, mi) : NULL;
  if (ret != NULL) return ret;
  if (!can_override) return NULL;

  /* 2. Existing ox_npc_roles.json override */
  if (strstr(key, "ox_npc_roles") == NULL)
    return NULL;
  void *cached = nd_gc_target(g_ox_npc_roles_gc);
  if (cached && nd_unity_obj_alive(cached))
    return cached;
  char path[512];
  snprintf(path, sizeof(path), "%s/assets/bin/Data/ox_npc_roles.json", cp_game_root());
  void *out_ta = nd_load_textasset_file(path, &g_ox_npc_roles_gc);
  if (out_ta)
    LOGI("npc", "PatchRes.LoadText(%s) served ox_npc_roles.json", key);
  return out_ta;
}

typedef void    (*fn_urp_set_scale)(void *self, float scale, void *mi);
typedef float   (*fn_urp_get_scale)(void *self, void *mi);
typedef float   (*fn_urp_get_f32)(void *self, void *mi);
typedef void    (*fn_urp_set_f32)(void *self, float v, void *mi);
typedef int32_t (*fn_urp_get_i32)(void *self, void *mi);
typedef void    (*fn_urp_set_i32)(void *self, int32_t v, void *mi);
typedef uint8_t (*fn_urp_get_u8)(void *self, void *mi);
typedef void    (*fn_urp_set_u8)(void *self, uint8_t v, void *mi);
typedef void   *(*fn_gs_get_rp)(void *mi);
typedef float   (*fn_gq_get_res_scale)(void *mi);
typedef void    (*fn_tg_apply_rs)(void *mi);

static fn_urp_set_scale    g_fn_urp_set_scale    = NULL;
static fn_urp_get_scale    g_fn_urp_get_scale    = NULL;
static fn_urp_get_f32      g_fn_urp_get_sdist    = NULL;
static fn_urp_set_f32      g_fn_urp_set_sdist    = NULL;
static fn_urp_get_i32      g_fn_urp_get_scasc    = NULL;
static fn_urp_set_i32      g_fn_urp_set_scasc    = NULL;
static fn_urp_get_u8       g_fn_urp_get_srpb     = NULL;
static fn_urp_set_u8       g_fn_urp_set_srpb     = NULL;
static fn_urp_get_i32      g_fn_urp_get_sres     = NULL;
static fn_urp_get_i32      g_fn_urp_get_addl     = NULL;
static fn_gs_get_rp        g_fn_gs_get_rp        = NULL;
static fn_gq_get_res_scale g_orig_gq_get_res_scale = NULL;
static fn_tg_apply_rs      g_orig_tg_apply_rs    = NULL;
static void               *g_urp_asset_cls       = NULL;
static float               g_last_clamped_rs     = -1.0f;
static float               g_last_clamped_sdist  = -1.0f;
static int                 g_last_clamped_scasc  = -1;
static int                 g_urp_baseline_logged = 0;

static float nd_get_render_scale_cap(void) {
  float cap = g_nd_debug_cfg.render_scale;
  if (cap <= 0.0f) return 0.0f;
  if (cap < 0.50f) cap = 0.50f;
  if (cap > 1.00f) cap = 1.00f;
  return cap;
}

static float hk_gq_get_res_scale(void *mi) {
  float s = g_orig_gq_get_res_scale ? g_orig_gq_get_res_scale(mi) : 1.0f;
  float cap = nd_get_render_scale_cap();
  if (cap > 0.0f && (s <= 0.0f || s > cap))
    return cap;
  return s;
}

static void nd_apply_urp_perf_caps(void) {
  if (!g_fn_gs_get_rp || !g_urp_asset_cls || !g_il2cpp.object_get_class)
    return;
  void *rp = g_fn_gs_get_rp(NULL);
  if (!nd_unity_obj_alive(rp)) return;
  if (g_il2cpp.object_get_class(rp) != g_urp_asset_cls) return;

  if (!g_urp_baseline_logged) {
    g_urp_baseline_logged = 1;
    float   b_rs    = g_fn_urp_get_scale ? g_fn_urp_get_scale(rp, NULL) : -1.0f;
    float   b_sdist = g_fn_urp_get_sdist ? g_fn_urp_get_sdist(rp, NULL) : -1.0f;
    int32_t b_scasc = g_fn_urp_get_scasc ? g_fn_urp_get_scasc(rp, NULL) : -1;
    int32_t b_sres  = g_fn_urp_get_sres  ? g_fn_urp_get_sres(rp, NULL)  : -1;
    int32_t b_addl  = g_fn_urp_get_addl  ? g_fn_urp_get_addl(rp, NULL)  : -1;
    int32_t b_srpb  = g_fn_urp_get_srpb  ? (int32_t)g_fn_urp_get_srpb(rp, NULL) : -1;
    LOGI("gfx", "URP asset baseline: scale=%.2f sdist=%.1f scasc=%d sres=%d addl=%d srpb=%d",
         b_rs, b_sdist, (int)b_scasc, (int)b_sres, (int)b_addl, (int)b_srpb);
  }

  float cap = nd_get_render_scale_cap();
  if (cap > 0.0f && g_fn_urp_get_scale && g_fn_urp_set_scale) {
    float cur = g_fn_urp_get_scale(rp, NULL);
    if (cur > cap + 0.005f) {
      g_fn_urp_set_scale(rp, cap, NULL);
      if (cur != g_last_clamped_rs) {
        g_last_clamped_rs = cur;
        LOGI("gfx", "Clamped active URP renderScale %.2f -> %.2f", cur, cap);
      }
    }
  }

  float sd_cap = g_nd_debug_cfg.shadow_distance;
  if (sd_cap > 0.0f && g_fn_urp_get_sdist && g_fn_urp_set_sdist) {
    float cur = g_fn_urp_get_sdist(rp, NULL);
    if (cur > sd_cap + 0.5f) {
      g_fn_urp_set_sdist(rp, sd_cap, NULL);
      if (cur != g_last_clamped_sdist) {
        g_last_clamped_sdist = cur;
        LOGI("gfx", "Clamped URP shadowDistance %.1fm -> %.1fm", cur, sd_cap);
      }
    }
  }

  int sc_cap = g_nd_debug_cfg.shadow_cascades;
  if (sc_cap > 0 && g_fn_urp_get_scasc && g_fn_urp_set_scasc) {
    if (sc_cap < 1) sc_cap = 1;
    if (sc_cap > 4) sc_cap = 4;
    int32_t cur = g_fn_urp_get_scasc(rp, NULL);
    if (cur > sc_cap) {
      g_fn_urp_set_scasc(rp, sc_cap, NULL);
      if ((int)cur != g_last_clamped_scasc) {
        g_last_clamped_scasc = (int)cur;
        LOGI("gfx", "Clamped URP shadowCascadeCount %d -> %d", (int)cur, sc_cap);
      }
    }
  }

  if (g_fn_urp_get_srpb && g_fn_urp_set_srpb && !g_fn_urp_get_srpb(rp, NULL)) {
    g_fn_urp_set_srpb(rp, 1, NULL);
    LOGI("gfx", "Enabled URP useSRPBatcher=1");
  }
}

static void hk_tg_apply_rs(void *mi) {
  if (g_orig_tg_apply_rs) g_orig_tg_apply_rs(mi);
  nd_apply_urp_perf_caps();
}

static void nd_apply_view_distance_cap(void) {
  nd_apply_urp_perf_caps();
  int vd = g_nd_debug_cfg.view_distance;
  if (vd <= 0 || !g_fn_cam_get_main || !g_fn_cam_get_far || !g_fn_cam_set_far)
    return;
  float cap = (float)vd;
  if (cap < 60.0f) cap = 60.0f;
  void *cam = g_fn_cam_get_main(NULL);
  if (!nd_unity_obj_alive(cam))
    return;
  float cur = g_fn_cam_get_far(cam, NULL);
  if (cur > cap + 0.5f) {
    g_fn_cam_set_far(cam, cap, NULL);
    if (cur != g_last_clamped_far) {
      g_last_clamped_far = cur;
      LOGI("gfx", "Clamped Camera.farClipPlane %.0fm -> %.0fm", cur, cap);
    }
  }
}

static void nd_clamp_env_fog(void *self) {
  int vd = g_nd_debug_cfg.view_distance;
  if (!nd_unity_obj_alive(self) || vd <= 0 ||
      !g_env_off_fog_en || !g_env_off_fog_start || !g_env_off_fog_end)
    return;
  float cap = (float)vd;
  if (cap < 60.0f) cap = 60.0f;
  float max_end   = cap * 0.96f;
  float max_start = cap * 0.45f;
  uint8_t *p_en  = (uint8_t *)self + g_env_off_fog_en;
  float   *p_st  = (float *)((uint8_t *)self + g_env_off_fog_start);
  float   *p_end = (float *)((uint8_t *)self + g_env_off_fog_end);
  if (*p_end > max_end || !*p_en || *p_end <= 1.0f) {
    *p_en = 1;
    if (*p_end > max_end || *p_end <= 1.0f)
      *p_end = max_end;
    if (*p_st > max_start || *p_st >= *p_end - 15.0f) {
      float ns = max_start;
      if (ns > *p_end - 15.0f) ns = *p_end - 15.0f;
      if (ns < 10.0f) ns = 10.0f;
      *p_st = ns;
    }
  }
}

static void hk_zs_apply_far(void *self, void *mi) {
  if (g_orig_zs_apply_far)
    g_orig_zs_apply_far(self, mi);
  nd_apply_view_distance_cap();
}

static void hk_env_drive_kf(void *self, void *mi) {
  if (g_orig_env_drive_kf)
    g_orig_env_drive_kf(self, mi);
  nd_clamp_env_fog(self);
}

static void hk_env_apply(void *self, void *mi) {
  nd_clamp_env_fog(self);
  if (g_orig_env_apply)
    g_orig_env_apply(self, mi);
  nd_apply_view_distance_cap();
}

static uint8_t hk_pd_regen_point(int32_t zone, int32_t areaId, void **out_scene, NdV2 *out_xz, void *mi) {
  if ((zone == 14 || zone == 67) && g_il2cpp.string_new) {
    NdV2 pos = { 149.7f, 100.0f };
    if (out_scene) *out_scene = g_il2cpp.string_new("TeDanHacKyLan_Play");
    if (out_xz)    *out_xz = pos;
    LOGI("warp", "PlayerDeath.RegenPoint pre-hook zone=%d area=%d -> TeDanHacKyLan_Play (149.7, 100.0)",
         zone, areaId);
    return 1;
  }
  if ((zone == 15 || zone == 68) && g_il2cpp.string_new) {
    NdV2 pos = { 149.7f, 100.0f };
    if (out_scene) *out_scene = g_il2cpp.string_new("TeDanHuyetKyLan_Play");
    if (out_xz)    *out_xz = pos;
    LOGI("warp", "PlayerDeath.RegenPoint pre-hook zone=%d area=%d -> TeDanHuyetKyLan_Play (149.7, 100.0)",
         zone, areaId);
    return 1;
  }
  uint8_t ok = g_orig_pd_regen_point ? g_orig_pd_regen_point(zone, areaId, out_scene, out_xz, mi) : 0;
  if (ok) return 1;
  if (zone == 22 && g_il2cpp.string_new) {
    NdV2 pos = { 81.9f, -391.8f }; /* default: Bac Luong Thon */
    switch (areaId) {
      case 11:  pos = (NdV2){   81.9f, -391.8f }; break; /* Bac Luong Thon */
      case 61:  pos = (NdV2){ -418.1f,   42.7f }; break; /* Bac Nguy Thon */
      case 69:  pos = (NdV2){ -205.7f, -357.7f }; break; /* Xich Sa Thon */
      case 70:  pos = (NdV2){ -107.7f,   13.3f }; break; /* Hac Sa Thon */
      case 965: pos = (NdV2){ -137.2f, -413.9f }; break; /* Cong Hoang Kim Thanh */
      default: break;
    }
    if (out_scene)
      *out_scene = g_il2cpp.string_new("LauLan_Play");
    if (out_xz)
      *out_xz = pos;
    LOGI("warp", "PlayerDeath.RegenPoint fallback zone=22 area=%d -> LauLan_Play (%.1f, %.1f)",
         areaId, pos.x, pos.y);
    return 1;
  } else if (zone == 18 && g_il2cpp.string_new) {
    NdV2 pos = { 353.3f, -406.4f }; /* default: Thao Duoc Thon */
    switch (areaId) {
      case 1:  pos = (NdV2){  435.5f, -430.0f }; break; /* Dong Nam Thao Duoc Thon */
      case 2:  pos = (NdV2){  481.9f, -431.7f }; break; /* Cong Dong Nam 1 */
      case 3:  pos = (NdV2){  465.7f, -428.0f }; break; /* Cong Dong Nam 2 */
      case 4:  pos = (NdV2){  353.3f, -406.4f }; break; /* Thao Duoc Thon */
      case 5:  pos = (NdV2){   72.1f, -274.9f }; break; /* Cong Nam Dang Dao Tien */
      case 6:  pos = (NdV2){   72.7f, -257.6f }; break; /* Cong Bac Dang Dao Tien */
      case 9:  pos = (NdV2){  353.3f, -406.4f }; break; /* Thao Duoc Thon safe zone */
      case 23: pos = (NdV2){  130.0f, -164.4f }; break; /* Dang Dao Tien Thon */
      case 61: pos = (NdV2){ -137.3f,  472.7f }; break; /* Tay Bac An Cu */
      case 73: pos = (NdV2){  294.2f,  410.7f }; break; /* Dong Bac An Cu */
      case 74: pos = (NdV2){  237.5f,  280.7f }; break;
      case 75: pos = (NdV2){  219.9f,  224.2f }; break;
      case 76: pos = (NdV2){  314.5f,  218.9f }; break;
      case 77: pos = (NdV2){  226.5f,  193.8f }; break;
      case 78: pos = (NdV2){   54.8f,  110.1f }; break; /* Con Lon Trai */
      case 79: pos = (NdV2){   53.4f,   90.7f }; break;
      case 80: pos = (NdV2){   49.6f,   86.3f }; break;
      case 86: pos = (NdV2){   53.1f,  110.1f }; break; /* Con Lon Trai regen */
      case 88: pos = (NdV2){  178.1f,  443.9f }; break; /* Dong Thien Phuc Dia */
      case 89: pos = (NdV2){ -142.1f,  474.8f }; break; /* Phien Thien Binh */
      default: break;
    }
    if (out_scene)
      *out_scene = g_il2cpp.string_new("ConLon_Play");
    if (out_xz)
      *out_xz = pos;
    LOGI("warp", "PlayerDeath.RegenPoint fallback zone=18 area=%d -> ConLon_Play (%.1f, %.1f)",
         areaId, pos.x, pos.y);
    return 1;
  } else if (g_il2cpp.string_new) {
    const char *sc_fb = NULL;
    NdV2 pos = { 0.0f, 0.0f };
    switch (zone) {
      case 21:
        sc_fb = "BaVuongDong_Play";
        switch (areaId) {
          case 75: pos = (NdV2){ -225.9f, -153.2f }; break; /* Ba Vuong Dong tang 3 */
          case 81: pos = (NdV2){  -13.8f,  171.0f }; break; /* Loi vao Ba Vuong Quyet */
          case 6:  pos = (NdV2){ -237.6f,  193.2f }; break; /* default safe area 6 */
          default: pos = (NdV2){ -225.9f, -153.2f }; break;
        }
        break;
      case 66: sc_fb = "BaVuongQuyet_Play";     pos = (NdV2){  173.8f,   27.8f }; break;
      case 14:
      case 67: sc_fb = "TeDanHacKyLan_Play";    pos = (NdV2){  149.7f,  100.0f }; break;
      case 15:
      case 68: sc_fb = "TeDanHuyetKyLan_Play";  pos = (NdV2){  149.7f,  100.0f }; break;
      case 71:
        sc_fb = "ThanhDao_Play";
        switch (areaId) {
          case 2:  pos = (NdV2){ -429.0f,  -98.0f }; break;
          case 3:  pos = (NdV2){ -427.0f, -397.0f }; break;
          case 4:  pos = (NdV2){ -281.0f, -187.0f }; break;
          default: pos = (NdV2){ -289.0f, -253.0f }; break;
        }
        break;
      case 72:
        sc_fb = "HaiNam_Play";
        switch (areaId) {
          case 2:  pos = (NdV2){ -203.0f,  173.3f }; break;
          case 3:  pos = (NdV2){ -215.5f, -143.0f }; break;
          case 4:  pos = (NdV2){  218.5f,  154.2f }; break;
          default: pos = (NdV2){  206.7f, -167.8f }; break;
        }
        break;
      case 73: sc_fb = "VoTanMaGiao_Play";      pos = (NdV2){  -67.1f,  -48.7f }; break;
      case 74: sc_fb = "VoTanVoDang_Play";      pos = (NdV2){   69.5f,  -46.2f }; break;
      default: break;
    }
    if (sc_fb) {
      if (out_scene) *out_scene = g_il2cpp.string_new(sc_fb);
      if (out_xz)    *out_xz = pos;
      LOGI("warp", "PlayerDeath.RegenPoint fallback zone=%d area=%d -> %s (%.1f, %.1f)",
           zone, areaId, sc_fb, pos.x, pos.y);
      return 1;
    }
  }
  LOGW("warp", "PlayerDeath.RegenPoint miss zone=%d area=%d", zone, areaId);
  return 0;
}

static int g_runtime_hooks_installed = 0;

static void *find_image_by_name(void *domain, const char *target_dll) {
  if (!domain || !g_il2cpp.domain_get_assemblies ||
      !g_il2cpp.assembly_get_image || !g_il2cpp.image_get_name)
    return NULL;

  size_t count = 0;
  void **assemblies = g_il2cpp.domain_get_assemblies(domain, &count);
  if (!assemblies) return NULL;

  for (size_t i = 0; i < count; i++) {
    void *img = g_il2cpp.assembly_get_image(assemblies[i]);
    if (!img) continue;
    const char *nm = g_il2cpp.image_get_name(img);
    if (nm && strcmp(nm, target_dll) == 0)
      return img;
  }
  return NULL;
}

typedef uint8_t (*fn_mp_in_app)(void *pack, void *mi);
typedef void    (*fn_mp_load_builtin)(void *mi);
typedef void *  (*fn_json_fromjson2)(void *json_str, void *type_obj, void *mi);
static fn_mp_in_app       g_orig_mp_in_app       = NULL;
static fn_mp_load_builtin g_orig_mp_load_builtin = NULL;
static fn_json_fromjson2  g_fn_json_fromjson2    = NULL;
static void              *g_mp_manifest_type_obj = NULL;
static void              *g_mp_fld_builtin       = NULL;
static size_t g_mp_off_name = 0;

static void hk_mappacks_load_builtin(void *mi) {
  if (g_orig_mp_load_builtin)
    g_orig_mp_load_builtin(mi);

  static int s_applied = 0;
  if (s_applied) return;
  s_applied = 1;

  if (g_fn_json_fromjson2 && g_mp_manifest_type_obj && g_mp_fld_builtin &&
      g_il2cpp.string_new && g_il2cpp.field_static_set_value) {
    char path[256];
    snprintf(path, sizeof(path), "%s/assets/packs/maps.json", cp_game_root());
    FILE *fp = fopen(path, "rb");
    if (fp) {
      fseek(fp, 0, SEEK_END);
      long sz = ftell(fp);
      fseek(fp, 0, SEEK_SET);
      if (sz > 0 && sz < 4L * 1024L * 1024L) {
        char *buf = (char *)malloc((size_t)sz + 1);
        if (buf) {
          size_t rd = fread(buf, 1, (size_t)sz, fp);
          buf[rd] = '\0';
          fclose(fp);
          fp = NULL;
          void *jstr = g_il2cpp.string_new(buf);
          free(buf);
          if (jstr) {
            void *res = g_fn_json_fromjson2(jstr, g_mp_manifest_type_obj, NULL);
            if (res) {
              /* Reference-type static field: pass obj_ptr directly (deref=0). */
              g_il2cpp.field_static_set_value(g_mp_fld_builtin, res);
              LOGI("il2cpp", "MapPacks._builtIn overridden from assets/packs/maps.json (%zu bytes)", rd);
            }
          }
        }
      }
      if (fp) fclose(fp);
    }
  }
}

static uint8_t hk_mappacks_in_app(void *pack, void *mi) {
  if (g_orig_mp_in_app && g_orig_mp_in_app(pack, mi)) return 1;
  if (!pack || g_mp_off_name == 0) return 0;
  void *ns = *(void **)((uint8_t *)pack + g_mp_off_name);
  if (!ns) return 0;
  char nm[96] = {0};
  il2cpp_str_to_utf8(ns, nm, sizeof(nm));
  if (!nm[0]) return 0;
  char path[256];
  snprintf(path, sizeof(path), "%s/assets/packs/%s.bundle", cp_game_root(), nm);
  struct stat st;
  if (stat(path, &st) == 0 && st.st_size > 0) {
    static int s_logged = 0;
    if (s_logged < 16) {
      s_logged++;
      LOGI("il2cpp", "MapPacks.InApp disk DLC pack found: %s (%lld bytes)", nm, (long long)st.st_size);
    }
    return 1;
  }
  return 0;
}

static size_t g_cs_off_is_mob   = 0;
static size_t g_cs_off_atk_pmin = 0x12c, g_cs_off_atk_pmax = 0x130;
static size_t g_cs_off_atk_cmin = 0x134, g_cs_off_atk_cmax = 0x138;
static size_t g_cs_off_def_p    = 0x13c, g_cs_off_def_c    = 0x140;
static size_t g_cs_off_hit_p    = 0x144, g_cs_off_hit_c    = 0x148;
static size_t g_cs_off_dod_p    = 0x14c, g_cs_off_dod_c    = 0x150;
static size_t g_cs_off_cri_p    = 0x154, g_cs_off_cri_c    = 0x158;
static size_t g_cs_off_max_hp   = 0x16c, g_cs_off_max_mp   = 0x170;

static void *(*g_fn_ss_for)(void *cb, void *mi) = NULL;
static void (*g_fn_sr_spawn_on)(void *self, void *target_tf, int32_t eid, float life, void *mi) = NULL;
static void *(*g_fn_skilldb_get)(void *key, void *mi) = NULL;
static uint8_t (*g_fn_sr_is_learned)(void *sb, void *mi) = NULL;
static void *(*g_orig_vd_pick_khinh)(void *mi) = NULL;
static size_t g_sb_off_skill_id = 0x50;

static void *hk_vd_pick_khinh(void *mi) {
  void *best = g_orig_vd_pick_khinh ? g_orig_vd_pick_khinh(mi) : NULL;
  if (g_fn_skilldb_get && g_fn_sr_is_learned && g_il2cpp.string_new) {
    int32_t best_id = best ? *(const int32_t *)((const uint8_t *)best + g_sb_off_skill_id) : 0;
    if (best_id != 9020) {
      const char *key = nd_is_player_female() ? "Female_9020" : "Male_9020";
      void *sb9020 = g_fn_skilldb_get(g_il2cpp.string_new(key), NULL);
      if (sb9020 && g_fn_sr_is_learned(sb9020, NULL))
        return sb9020;
    }
  }
  return best;
}

static void *nd_pet_get_player_ss(void) {
  if (!g_fn_ss_for) return NULL;
  void *cb = nd_get_local_player_combatant();
  if (!cb || (g_fn_obj_alive && !g_fn_obj_alive(cb, NULL))) return NULL;
  return g_fn_ss_for(cb, NULL);
}

static float nd_pet_get_player_atk_avg(void) {
  if (!g_fn_cb_get_stats) return 0.0f;
  void *cb = nd_get_local_player_combatant();
  if (!cb || (g_fn_obj_alive && !g_fn_obj_alive(cb, NULL))) return 0.0f;
  void *st = g_fn_cb_get_stats(cb, NULL);
  if (!st) return 0.0f;
  float mn = *(const float *)((const uint8_t *)st + g_cs_off_atk_pmin);
  float mx = *(const float *)((const uint8_t *)st + g_cs_off_atk_pmax);
  if (!isfinite(mn) || !isfinite(mx) || mx <= 0.0f) return 0.0f;
  return (mn + mx) * 0.5f;
}

static void nd_pet_spawn_hit_spark(void *target_tf, int32_t eid, float life) {
  if (!g_fn_sr_spawn_on || !target_tf || !g_vd_last_ctrl || g_vd_off_skills == 0) return;
  if (g_fn_obj_alive && !g_fn_obj_alive(target_tf, NULL)) return;
  if (g_fn_obj_alive && !g_fn_obj_alive(g_vd_last_ctrl, NULL)) return;
  void *skills = *(void **)((uint8_t *)g_vd_last_ctrl + g_vd_off_skills);
  if (!skills || (g_fn_obj_alive && !g_fn_obj_alive(skills, NULL))) return;
  g_fn_sr_spawn_on(skills, target_tf, eid, life, NULL);
}

static void nd_pet_play_click_sfx(void) {
  if (g_fn_gs_click) g_fn_gs_click(NULL);
}

static void nd_pet_play_reward_sfx(void) {
  if (g_fn_gs_money_reward) g_fn_gs_money_reward(NULL);
  else if (g_fn_gs_click) g_fn_gs_click(NULL);
}

static void *nd_pet_get_mobile_hud(void) {
  void *hud = g_mobile_hud_inst;
  if (hud && g_fn_obj_alive && !g_fn_obj_alive(hud, NULL)) {
    g_mobile_hud_inst = NULL;
    return NULL;
  }
  return hud;
}

static void *nd_pet_get_selected_target(void *vd_ctrl) {
  if (!vd_ctrl || g_vd_off_skills == 0 || g_sr_off_cur_target == 0) return NULL;
  void *skills = *(void **)((uint8_t *)vd_ctrl + g_vd_off_skills);
  if (!skills || (g_fn_obj_alive && !g_fn_obj_alive(skills, NULL))) return NULL;
  return *(void **)((uint8_t *)skills + g_sr_off_cur_target);
}

typedef void (*fn_cs_recompute)(void *self, void *cp, void *mi);
static fn_cs_recompute g_orig_cs_recompute = NULL;

static void hk_cs_recompute(void *self, void *cp, void *mi) {
  if (g_orig_cs_recompute) g_orig_cs_recompute(self, cp, mi);
  if (!self) return;
  if (g_cs_off_is_mob > 0 && *(const uint8_t *)((const uint8_t *)self + g_cs_off_is_mob) != 0)
    return;
  NdPetBonus b;
  nd_pet_get_total_bonus(&b);
  static int s_last_b_hp  = -1;
  static int s_last_b_atk = -1;
  int cur_b_atk = (int)b.atk_phys;
  int bonus_changed = (b.hp != s_last_b_hp || cur_b_atk != s_last_b_atk);
  if (b.hp == 0 && b.atk_phys <= 0.0f) {
    if (bonus_changed && s_last_b_hp >= 0) {
      uint8_t *p = (uint8_t *)self;
      LOGI("pet", "Stats recomputed (no pets): MaxHP=%d MaxMP=%d Atk=%.0f..%.0f Def=%.0f",
           *(int32_t *)(p + g_cs_off_max_hp), *(int32_t *)(p + g_cs_off_max_mp),
           *(float *)(p + g_cs_off_atk_pmin), *(float *)(p + g_cs_off_atk_pmax),
           *(float *)(p + g_cs_off_def_p));
    }
    s_last_b_hp  = b.hp;
    s_last_b_atk = cur_b_atk;
    return;
  }
  uint8_t *p = (uint8_t *)self;
  *(int32_t *)(p + g_cs_off_max_hp)   += b.hp;
  *(int32_t *)(p + g_cs_off_max_mp)   += b.mp;
  *(float   *)(p + g_cs_off_atk_pmin) += b.atk_phys;
  *(float   *)(p + g_cs_off_atk_pmax) += b.atk_phys;
  *(float   *)(p + g_cs_off_atk_cmin) += b.atk_chi;
  *(float   *)(p + g_cs_off_atk_cmax) += b.atk_chi;
  *(float   *)(p + g_cs_off_def_p)    += b.def_phys;
  *(float   *)(p + g_cs_off_def_c)    += b.def_chi;
  *(float   *)(p + g_cs_off_hit_p)    += b.hit;
  *(float   *)(p + g_cs_off_hit_c)    += b.hit;
  *(float   *)(p + g_cs_off_dod_p)    += b.dodge;
  *(float   *)(p + g_cs_off_dod_c)    += b.dodge;
  float *cp_p = (float *)(p + g_cs_off_cri_p);
  float *cp_c = (float *)(p + g_cs_off_cri_c);
  float cadd = (*cp_p > 1.5f || *cp_c > 1.5f) ? (b.crit * 100.0f) : b.crit;
  *cp_p += cadd;
  *cp_c += cadd;
  if (bonus_changed) {
    s_last_b_hp  = b.hp;
    s_last_b_atk = cur_b_atk;
    LOGI("pet", "Stats recomputed: +HP=%d +MP=%d +Atk=%.0f +Def=%.0f +Hit=%.0f +Crit=%.2f%% -> MaxHP=%d MaxMP=%d Atk=%.0f..%.0f Def=%.0f",
         b.hp, b.mp, b.atk_phys, b.def_phys, b.hit, (double)(b.crit * 100.0f),
         *(int32_t *)(p + g_cs_off_max_hp), *(int32_t *)(p + g_cs_off_max_mp),
         *(float *)(p + g_cs_off_atk_pmin), *(float *)(p + g_cs_off_atk_pmax),
         *(float *)(p + g_cs_off_def_p));
  }
}

static fn_v_pm g_orig_mh_build_menu = NULL;
static void hk_mh_build_menu(void *self, void *mi) {
  if (g_orig_mh_build_menu) g_orig_mh_build_menu(self, mi);
  if (!self || g_mh_off_root == 0) return;
  void *root = *(void **)((uint8_t *)self + g_mh_off_root);
  if (root) nd_pet_fix_menu_icons(root);
}

static void nd_pet_get_screen_wh(int32_t *w, int32_t *h) {
  if (w) *w = hk_get_width();
  if (h) *h = hk_get_height();
}

static void *nd_pet_get_gi_all(void) {
  if (!g_acs_img_cached) return NULL;
  void *gi_list = NULL;
  if (get_static_raw(g_acs_img_cached, "NineD.Items", "GroundItem", "All", &gi_list))
    return gi_list;
  return NULL;
}

static float nd_pet_time_now(void) {
  return nd_time_now();
}

static float nd_pet_time_delta(void) {
  return nd_time_delta();
}

static void nd_pet_wire_init(void *domain, void *core_img, void *ui_img, void *acs_img) {
  void *ab_img = find_image_by_name(domain, "UnityEngine.AssetBundleModule.dll");
  NdPetEnv pe;
  memset(&pe, 0, sizeof(pe));

  pe.object_new          = g_il2cpp.object_new;
  pe.string_new          = g_il2cpp.string_new;
  pe.runtime_invoke      = g_il2cpp.runtime_invoke;
  pe.array_new           = g_il2cpp.array_new;
  pe.gchandle_new        = g_il2cpp.gchandle_new;
  pe.gchandle_get_target = g_il2cpp.gchandle_get_target;
  pe.gchandle_free       = g_il2cpp.gchandle_free;
  pe.str_to_utf8         = il2cpp_str_to_utf8;

  pe.go_cls          = g_go_cls;
  pe.rawimg_type_obj = g_rawimg_type_obj;
  pe.img_type_obj    = g_img_type_obj;
  pe.tex2d_cls       = g_tex2d_cls;
  pe.vec3_cls        = g_v3_cls;
  pe.byte_cls        = g_byte_cls;

  if (g_go_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
    void *t = g_il2cpp.class_get_type(g_go_cls);
    if (t) pe.go_type_obj = g_il2cpp.type_get_object(t);
  }
  if (ui_img && g_il2cpp.class_from_name) {
    void *tcls = g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "Text");
    if (tcls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
      void *t = g_il2cpp.class_get_type(tcls);
      if (t) pe.text_type_obj = g_il2cpp.type_get_object(t);
    }
    if (tcls && g_il2cpp.class_get_method_from_name) {
      pe.m_text_set_text      = g_il2cpp.class_get_method_from_name(tcls, "set_text", 1);
      pe.m_text_get_text      = g_il2cpp.class_get_method_from_name(tcls, "get_text", 0);
      pe.m_text_set_fstyle    = g_il2cpp.class_get_method_from_name(tcls, "set_fontStyle", 1);
      pe.m_text_set_bestfit   = g_il2cpp.class_get_method_from_name(tcls, "set_resizeTextForBestFit", 1);
      pe.m_text_set_font      = g_il2cpp.class_get_method_from_name(tcls, "set_font", 1);
      pe.m_text_set_align     = g_il2cpp.class_get_method_from_name(tcls, "set_alignment", 1);
      pe.m_text_set_hoverflow = g_il2cpp.class_get_method_from_name(tcls, "set_horizontalOverflow", 1);
      pe.m_text_set_voverflow = g_il2cpp.class_get_method_from_name(tcls, "set_verticalOverflow", 1);
      pe.text_get_font        = (void *(*)(void *, void *))resolve_method_ptr(ui_img, "UnityEngine.UI", "Text", "get_font", 0);
      pe.text_get_fsize       = (int32_t (*)(void *, void *))resolve_method_ptr(ui_img, "UnityEngine.UI", "Text", "get_fontSize", 0);
      pe.text_get_fstyle      = (int32_t (*)(void *, void *))resolve_method_ptr(ui_img, "UnityEngine.UI", "Text", "get_fontStyle", 0);
      pe.text_get_align       = (int32_t (*)(void *, void *))resolve_method_ptr(ui_img, "UnityEngine.UI", "Text", "get_alignment", 0);
      pe.text_get_bestfit     = (uint8_t (*)(void *, void *))resolve_method_ptr(ui_img, "UnityEngine.UI", "Text", "get_resizeTextForBestFit", 0);
    }
    pe.graphic_get_col = (NdPetCol (*)(void *, void *))resolve_method_ptr(ui_img, "UnityEngine.UI", "Graphic", "get_color", 0);
    void *ocls = g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "Outline");
    if (ocls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
      void *t = g_il2cpp.class_get_type(ocls);
      if (t) pe.outline_type_obj = g_il2cpp.type_get_object(t);
    }
  }

  pe.go_ctor_str       = g_fn_go_ctor_str;
  pe.go_add_comp       = g_fn_go_add_comp;
  pe.go_get_comp       = g_fn_go_get_comp;
  pe.go_set_active     = g_fn_go_set_active2;
  pe.go_active_hier    = g_fn_go_active_hier;
  pe.go_get_tf         = (void *(*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "GameObject", "get_transform", 0);
  pe.comp_get_go       = g_fn_comp_get_go;
  pe.comp_get_tf       = g_fn_comp_get_tf;
  pe.obj_alive         = g_fn_obj_alive;
  pe.obj_destroy       = g_fn_obj_destroy;
  pe.obj_get_name      = (void *(*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "Object", "get_name", 0);
  pe.obj_set_hideflags = g_fn_obj_set_hideflags;
  pe.obj_clone_single  = (void *(*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "Object", "Internal_CloneSingle", 1);

  pe.tf_get_pos         = (NdPetV3 (*)(void *, void *))g_fn_tf_get_pos;
  pe.tf_set_pos         = (void (*)(void *, NdPetV3, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "set_position", 1);
  pe.tf_set_local_pos   = (void (*)(void *, NdPetV3, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "set_localPosition", 1);
  pe.tf_set_rot         = (void (*)(void *, NdPetQ, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "set_rotation", 1);
  pe.tf_set_local_rot   = (void (*)(void *, NdPetQ, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "set_localRotation", 1);
  pe.tf_set_local_scale = (void (*)(void *, NdPetV3, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "set_localScale", 1);
  g_fn_tf_set_lscale    = pe.tf_set_local_scale;
  pe.tf_find            = (void *(*)(void *, void *, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "Find", 1);
  pe.tf_set_parent      = g_fn_tf_set_parent;
  pe.tf_get_parent      = (void *(*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "get_parent", 0);
  pe.tf_last_sib        = g_fn_tf_last_sib;
  pe.tf_get_child_count = (int32_t (*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "get_childCount", 0);
  pe.tf_get_child       = (void *(*)(void *, int32_t, void *))resolve_method_ptr(core_img, "UnityEngine", "Transform", "GetChild", 1);

  pe.rt_set_amin      = (void (*)(void *, NdPetV2, void *))g_fn_rt_set_amin;
  pe.rt_set_amax      = (void (*)(void *, NdPetV2, void *))g_fn_rt_set_amax;
  pe.rt_set_pivot     = (void (*)(void *, NdPetV2, void *))g_fn_rt_set_pivot;
  pe.rt_set_apos      = (void (*)(void *, NdPetV2, void *))g_fn_rt_set_apos;
  pe.rt_set_size      = (void (*)(void *, NdPetV2, void *))g_fn_rt_set_size;
  pe.rt_get_amin      = (NdPetV2 (*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "get_anchorMin", 0);
  pe.rt_get_amax      = (NdPetV2 (*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "get_anchorMax", 0);
  pe.rt_get_pivot     = (NdPetV2 (*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "get_pivot", 0);
  pe.rt_get_apos      = (NdPetV2 (*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "get_anchoredPosition", 0);
  pe.rt_get_size      = (NdPetV2 (*)(void *, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "get_sizeDelta", 0);
  pe.rt_set_omin      = (void (*)(void *, NdPetV2, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_offsetMin", 1);
  pe.rt_set_omax      = (void (*)(void *, NdPetV2, void *))resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_offsetMax", 1);
  pe.rt_world_corners = g_fn_rt_world_corners;
  pe.gr_get_rt        = g_fn_gr_get_rt;
  pe.gr_set_raycast   = g_fn_gr_set_raycast;
  pe.m_graphic_set_col = g_m_graphic_set_col;

  pe.tex_ctor4        = g_fn_tex_ctor4;
  pe.tex_ctor2        = g_fn_tex_ctor2;
  pe.tex_set_pixel    = (void (*)(void *, int32_t, int32_t, NdPetCol, void *))g_fn_tex_set_pixel;
  pe.tex_apply2       = g_fn_tex_apply2;
  pe.tex_apply0       = g_fn_tex_apply0;
  pe.tex_set_filter   = g_fn_tex_set_filter;
  pe.tex_set_wrap     = g_fn_tex_set_wrap;
  pe.ri_set_tex       = g_fn_ri_set_tex;
  pe.img_set_sprite   = g_fn_img_set_sprite;
  pe.fn_ic_load_image = g_fn_ic_load_image;

  if (!pe.m_text_set_text) pe.m_text_set_text = g_m_text_set_text;
  pe.m_text_set_fsize    = g_m_text_set_fsize;
  pe.fn_origui_get_main  = (void *(*)(void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "get_Main", 0);
  pe.origui_make_canvas  = (void *(*)(void *, int32_t, void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "MakeCanvas", 2);
  pe.sprite_create3      = (void *(*)(void *, NdPetRect, NdPetV2, void *))resolve_method_ptr(core_img, "UnityEngine", "Sprite", "Create", 3);
  pe.origui_window_back  = (void (*)(void *, float, float, void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "WindowBack", 3);
  pe.origui_fill         = (void (*)(void *, uint32_t, float, float, float, float, void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Fill", 6);
  pe.origui_frame        = (void (*)(void *, uint32_t, float, float, float, float, void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Frame", 6);
  pe.origui_plate_btn    = (void *(*)(void *, void *, float, float, float, float, uint32_t, void *, uint8_t, void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "PlateBtn", 9);
  pe.origui_close_x      = (void *(*)(void *, float, float, void *, void *))resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "CloseX", 4);

  if (ab_img) {
    pe.ab_load_from_file = (void *(*)(void *, void *))resolve_method_ptr(ab_img, "UnityEngine", "AssetBundle", "LoadFromFile", 1);
    pe.ab_load_asset2    = (void *(*)(void *, void *, void *, void *))resolve_method_ptr(ab_img, "UnityEngine", "AssetBundle", "LoadAsset", 2);
    pe.ab_unload         = (void (*)(void *, uint8_t, void *))resolve_method_ptr(ab_img, "UnityEngine", "AssetBundle", "Unload", 1);
  }

  pe.fn_gi_ground_y = (float (*)(NdPetV3, void *))resolve_method_ptr(acs_img, "NineD.Items", "GroundItem", "GroundY", 1);
  pe.fn_gi_may_pick = g_fn_gi_may_pick;
  pe.fn_gi_use      = g_fn_gi_use;
  pe.fn_get_gi_all  = nd_pet_get_gi_all;
  if (acs_img && g_il2cpp.class_from_name && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
    void *gi_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "GroundItem");
    void *f_pk   = gi_cls ? g_il2cpp.class_get_field_from_name(gi_cls, "_picking") : NULL;
    if (f_pk) pe.gi_off_picking = g_il2cpp.field_get_offset(f_pk);

    void *cs_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "CharacterStats");
    if (cs_cls) {
      void *f;
      f = g_il2cpp.class_get_field_from_name(cs_cls, "isMonster");                 if (f) g_cs_off_is_mob   = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<AtkPhysMin>k__BackingField"); if (f) g_cs_off_atk_pmin = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<AtkPhysMax>k__BackingField"); if (f) g_cs_off_atk_pmax = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<AtkChiMin>k__BackingField");  if (f) g_cs_off_atk_cmin = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<AtkChiMax>k__BackingField");  if (f) g_cs_off_atk_cmax = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<DefPhys>k__BackingField");    if (f) g_cs_off_def_p    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<DefChi>k__BackingField");     if (f) g_cs_off_def_c    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<HitPhys>k__BackingField");    if (f) g_cs_off_hit_p    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<HitChi>k__BackingField");     if (f) g_cs_off_hit_c    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<DodgePhys>k__BackingField");  if (f) g_cs_off_dod_p    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<DodgeChi>k__BackingField");   if (f) g_cs_off_dod_c    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<CritPhys>k__BackingField");   if (f) g_cs_off_cri_p    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<CritChi>k__BackingField");    if (f) g_cs_off_cri_c    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<MaxHP>k__BackingField");      if (f) g_cs_off_max_hp   = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(cs_cls, "<MaxMP>k__BackingField");      if (f) g_cs_off_max_mp   = g_il2cpp.field_get_offset(f);
    }
  }

  pe.fn_get_player_cb       = nd_get_local_player_combatant;
  pe.fn_get_mobile_hud      = nd_pet_get_mobile_hud;
  pe.fn_get_selected_target = nd_pet_get_selected_target;
  pe.fn_mh_next_enemy       = g_fn_mh_next_enemy;
  pe.fn_mh_is_enemy         = g_fn_mh_is_enemy;
  pe.mobai_cls              = g_il2cpp.class_from_name(acs_img, "", "MobAI");
  pe.combatant_cls          = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "Combatant");
  pe.fn_mobai_apply_dmg     = (void (*)(void *, void *, void *, void *))resolve_method_ptr(acs_img, "", "MobAI", "ApplyDamage", 2);
  pe.fn_mobai_is_dead       = (uint8_t (*)(void *, void *))resolve_method_ptr(acs_img, "", "MobAI", "get_IsDead", 0);
  pe.fn_cb_apply_dmg        = g_orig_cb_apply_dmg
                                ? g_orig_cb_apply_dmg
                                : (fn_cb_apply_dmg)resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "ApplyDamage", 2);
  pe.fn_cb_is_dead          = (uint8_t (*)(void *, void *))resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "get_IsDead", 0);
  pe.fn_cb_is_mob           = g_fn_cb_is_mob;
  pe.fn_cb_clamp_pools      = (void (*)(void *, void *))resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "ClampPools", 0);

  pe.fn_get_player_items = nd_get_local_player_items;
  pe.fn_get_player_bag   = nd_get_local_player_bag;
  pe.fn_inv_count_of     = (int32_t (*)(void *, void *, int32_t, void *))resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "CountOf", 2);
  pe.fn_inv_remove3      = (int32_t (*)(void *, void *, int32_t, int32_t, void *))resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "Remove", 3);
  pe.fn_pi_get_purse     = g_fn_pi_get_purse;
  pe.fn_wallet_get_gold  = (int64_t (*)(void *, void *))resolve_method_ptr(acs_img, "NineD.Items", "Wallet", "get_Gold", 0);
  pe.fn_wallet_try_spend = (uint8_t (*)(void *, int64_t, void *))resolve_method_ptr(acs_img, "NineD.Items", "Wallet", "TrySpend", 1);
  pe.fn_pi_apply_stats   = g_fn_pi_apply_stats;

  pe.fn_gm_sys          = g_fn_gm_sys;
  pe.fn_play_click_sfx  = nd_pet_play_click_sfx;
  pe.fn_play_reward_sfx = nd_pet_play_reward_sfx;
  pe.fn_set_exp_boost   = nd_pet_set_exp_boost;
  pe.fn_set_drop_boost  = nd_pet_set_drop_boost;

  g_fn_ss_for           = (void *(*)(void *, void *))resolve_method_ptr(acs_img, "NineD.GameCore", "StateSystem", "For", 1);
  g_fn_sr_spawn_on      = (void (*)(void *, void *, int32_t, float, void *))resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "SpawnOn", 3);
  g_fn_skilldb_get      = (void *(*)(void *, void *))resolve_method_ptr(acs_img, "NineD.Skills", "SkillDb", "GetByKey", 1);
  g_fn_sr_is_learned    = (uint8_t (*)(void *, void *))resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "IsLearned", 1);
  pe.fn_get_player_ss   = nd_pet_get_player_ss;
  pe.fn_ss_apply_skill  = (void (*)(void *, int32_t, int32_t, void *, uint8_t, int32_t, void *))resolve_method_ptr(acs_img, "NineD.GameCore", "StateSystem", "ApplySkill", 5);
  pe.fn_ss_remove_state = (void (*)(void *, int32_t, void *))resolve_method_ptr(acs_img, "NineD.GameCore", "StateSystem", "RemoveState", 1);
  pe.fn_ss_has_spell    = (uint8_t (*)(void *, int32_t, void *))resolve_method_ptr(acs_img, "NineD.GameCore", "StateSystem", "HasSpell", 1);
  pe.fn_get_player_atk_avg = nd_pet_get_player_atk_avg;
  pe.fn_spawn_hit_spark    = nd_pet_spawn_hit_spark;

  pe.fn_time_now        = nd_pet_time_now;
  pe.fn_time_delta      = nd_pet_time_delta;
  pe.fn_get_screen_wh   = nd_pet_get_screen_wh;

  /* Hook VoDangPlayerController.PickKhinh so ZR prefers 9020 Vô Ảnh Hưởng Tiễn when learned */
  uintptr_t fn_pk = resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController", "PickKhinh", 0);
  if (fn_pk) {
    g_orig_vd_pick_khinh = (void *(*)(void *))hook_arm64_trampoline(fn_pk, (uintptr_t)hk_vd_pick_khinh);
    LOGI("il2cpp", "PickKhinh hook active=%d (get=%d learned=%d)",
         g_orig_vd_pick_khinh != NULL, g_fn_skilldb_get != NULL, g_fn_sr_is_learned != NULL);
  }
  LOGI("pet", "StateSystem/Combat hooks: For=%p Apply=%p RemoveState=%p Has=%p SpawnOn=%p",
       (void *)g_fn_ss_for, (void *)pe.fn_ss_apply_skill, (void *)pe.fn_ss_remove_state,
       (void *)pe.fn_ss_has_spell, (void *)g_fn_sr_spawn_on);

  /* Install live CharacterStats.Recompute & MobileHud.BuildMenu hooks */
  uintptr_t fn_cs_rec = resolve_method_ptr(acs_img, "NineD.GameCore", "CharacterStats", "Recompute", 1);
  if (fn_cs_rec) g_orig_cs_recompute = (fn_cs_recompute)hook_arm64_trampoline(fn_cs_rec, (uintptr_t)hk_cs_recompute);
  uintptr_t fn_bm = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "BuildMenu", 0);
  if (fn_bm) g_orig_mh_build_menu = (fn_v_pm)hook_arm64_trampoline(fn_bm, (uintptr_t)hk_mh_build_menu);
  LOGI("pet", "Hooks: cs_recompute=%p (isMob=%zu hp=%zu atk=%zu) build_menu=%p",
       (void *)g_orig_cs_recompute, g_cs_off_is_mob, g_cs_off_max_hp, g_cs_off_atk_pmin,
       (void *)g_orig_mh_build_menu);

  nd_pet_init(&pe);
}

void nd_il2cpp_try_install_runtime_hooks(void) {
  if (g_runtime_hooks_installed) return;
  nd_vidcal_verify_seal();
  if (!g_il2cpp.get_corlib || !g_il2cpp.get_corlib()) return;
  if (!g_il2cpp.domain_get || !g_il2cpp.class_from_name ||
      !g_il2cpp.class_get_method_from_name)
    return;

  void *domain = g_il2cpp.domain_get();
  if (!domain) return;

  void *core_img = find_image_by_name(domain, "UnityEngine.CoreModule.dll");
  if (!core_img) return;

  struct {
    const char *cls;
    const char *method;
    void       *fn;
  } targets[] = {
    { "Time",    "get_time",                 (void *)hk_get_time },
    { "Time",    "get_deltaTime",            (void *)hk_get_deltaTime },
    { "Time",    "get_unscaledTime",         (void *)hk_get_unscaledTime },
    { "Time",    "get_unscaledDeltaTime",    (void *)hk_get_unscaledDeltaTime },
    { "Time",    "get_smoothDeltaTime",      (void *)hk_get_smoothDeltaTime },
    { "Time",    "get_timeScale",            (void *)hk_get_timeScale },
    { "Time",    "get_frameCount",           (void *)hk_get_frameCount },
    { "Time",    "get_renderedFrameCount",   (void *)hk_get_renderedFrameCount },
    { "Time",    "get_realtimeSinceStartup", (void *)hk_get_realtimeSinceStartup },
    { "Screen",  "get_width",                (void *)hk_get_width },
    { "Screen",  "get_height",               (void *)hk_get_height },
    { "Display", "get_systemWidth",          (void *)hk_disp_w },
    { "Display", "get_systemHeight",         (void *)hk_disp_h },
    { "Display", "get_renderingWidth",       (void *)hk_disp_w },
    { "Display", "get_renderingHeight",      (void *)hk_disp_h },
  };

  int total = (int)(sizeof(targets) / sizeof(targets[0]));
  int hooked = 0;
  for (int i = 0; i < total; i++) {
    hooked += hook_by_name(core_img, "UnityEngine", targets[i].cls, targets[i].method, 0, targets[i].fn);
  }
  LOGI("il2cpp", "Hooked %d/%d Time/Screen/Display getters by name", hooked, total);

  int sys_bat = 0;
  sys_bat += hook_by_name(core_img, "UnityEngine", "SystemInfo", "get_batteryLevel", 0, (void *)hk_sysinfo_battery_level);
  sys_bat += hook_by_name(core_img, "UnityEngine", "SystemInfo", "GetBatteryLevel", 0, (void *)hk_sysinfo_battery_level);
  sys_bat += hook_by_name(core_img, "UnityEngine", "SystemInfo", "get_batteryStatus", 0, (void *)hk_sysinfo_battery_status);
  sys_bat += hook_by_name(core_img, "UnityEngine", "SystemInfo", "GetBatteryStatus", 0, (void *)hk_sysinfo_battery_status);
  LOGI("il2cpp", "Hooked %d/4 UnityEngine.SystemInfo battery methods", sys_bat);

  /* Switch multi-touch & Left Joy-Con axes via UnityEngine.Input */
  int in_hooked = 0;
  void *in_img = find_image_by_name(domain, "UnityEngine.InputLegacyModule.dll");
  if (in_img) {
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "get_mousePresent", 0, (void *)hk_ret_u8_0);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "get_mousePosition", 0, (void *)hk_input_get_mousePosition);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "get_mousePosition_Injected", 1, (void *)hk_input_mousePosition_Injected);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetMouseButton", 1, (void *)hk_ret_u8_0);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetMouseButtonDown", 1, (void *)hk_ret_u8_0);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetMouseButtonUp", 1, (void *)hk_ret_u8_0);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "get_touchSupported", 0, (void *)hk_ret_u8_1);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "get_touchCount", 0, (void *)hk_input_get_touchCount);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetTouch", 1, (void *)hk_input_GetTouch);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetTouch_Injected", 2, (void *)hk_input_GetTouch_Injected);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetAxisRaw", 1, (void *)hk_input_GetAxisRaw);
    in_hooked += hook_by_name(in_img, "UnityEngine", "Input", "GetAxis", 1, (void *)hk_input_GetAxis);
  }
  LOGI("il2cpp", "Hooked %d/12 UnityEngine.Input touch/axis/pointer methods", in_hooked);

  /* Switch native swkbd backing for UnityEngine.TouchScreenKeyboard */
  int tsk_hooked = 0;
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_isSupported", 0, (void *)hk_ret_u8_1);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_isInPlaceEditingAllowed", 0, (void *)hk_ret_u8_0);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "IsInPlaceEditingAllowed", 0, (void *)hk_ret_u8_0);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "TouchScreenKeyboard_InternalConstructorHelper", 3, (void *)hk_tsk_ctor_helper);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_text", 0, (void *)hk_tsk_get_text);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "set_text", 1, (void *)hk_tsk_set_text);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "set_hideInput", 1, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_active", 0, (void *)hk_ret_u8_0);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "set_active", 1, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_status", 0, (void *)hk_tsk_get_status);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "set_characterLimit", 1, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_canGetSelection", 0, (void *)hk_ret_u8_0);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_canSetSelection", 0, (void *)hk_ret_u8_0);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "Internal_Destroy", 1, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "Destroy", 0, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "Finalize", 0, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "get_selection", 0, (void *)hk_ret_u64_0);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "GetSelection", 2, (void *)hk_tsk_get_selection);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "set_selection", 1, (void *)hk_ret_void);
  tsk_hooked += hook_by_name(core_img, "UnityEngine", "TouchScreenKeyboard", "SetSelection", 2, (void *)hk_ret_void);
  LOGI("il2cpp", "Hooked %d/20 UnityEngine.TouchScreenKeyboard swkbd methods", tsk_hooked);

  /* Gate swkbd behind explicit InputField pointer click (no programmatic auto-open) */
  int if_hooked = 0;
  void *ui_img = find_image_by_name(domain, "UnityEngine.UI.dll");
  if (ui_img) {
    g_orig_if_activate   = (fn_v_pm)resolve_method_ptr(ui_img, "UnityEngine.UI", "InputField", "ActivateInputField", 0);
    g_orig_if_deactivate = (fn_v_pm)resolve_method_ptr(ui_img, "UnityEngine.UI", "InputField", "DeactivateInputField", 0);
    g_orig_sel_on_select = (fn_v_ppm)resolve_method_ptr(ui_img, "UnityEngine.UI", "Selectable", "OnSelect", 1);
    if (g_orig_if_activate && g_orig_sel_on_select) {
      int h_sel = hook_by_name(ui_img, "UnityEngine.UI", "InputField", "OnSelect", 1, (void *)hk_if_on_select);
      int h_clk = hook_by_name(ui_img, "UnityEngine.UI", "InputField", "OnPointerClick", 1, (void *)hk_if_on_pointer_click);
      if_hooked = h_sel + h_clk;
      if (h_sel && h_clk)
        g_if_hooks_active = 1;
    } else {
      LOGW("il2cpp", "InputField origins missing (act=%p sel=%p)",
           (void *)g_orig_if_activate, (void *)g_orig_sel_on_select);
    }
  }
  LOGI("il2cpp", "Hooked %d/2 UnityEngine.UI.InputField swkbd-gate methods (active=%d)",
       if_hooked, g_if_hooks_active);

  /* Direct PlayerPrefs -> sdmc:/switch/9dragons_nx/prefs.kv persistence */
  int pp_hooked = 0, pp_opt = 0;
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "TrySetInt", 2, (void *)hk_pp_TrySetInt);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "SetInt", 2, (void *)hk_pp_SetInt);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "GetInt", 2, (void *)hk_pp_GetInt_2);
  pp_opt    += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "GetInt", 1, (void *)hk_pp_GetInt_1);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "TrySetFloat", 2, (void *)hk_pp_TrySetFloat);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "SetFloat", 2, (void *)hk_pp_SetFloat);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "GetFloat", 2, (void *)hk_pp_GetFloat_2);
  pp_opt    += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "GetFloat", 1, (void *)hk_pp_GetFloat_1);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "TrySetSetString", 2, (void *)hk_pp_TrySetString);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "SetString", 2, (void *)hk_pp_SetString);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "GetString", 2, (void *)hk_pp_GetString_2);
  pp_opt    += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "GetString", 1, (void *)hk_pp_GetString_1);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "HasKey", 1, (void *)hk_pp_HasKey);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "DeleteKey", 1, (void *)hk_pp_DeleteKey);
  pp_hooked += hook_by_name(core_img, "UnityEngine", "PlayerPrefs", "Save", 0, (void *)hk_pp_Save);
  LOGI("il2cpp", "Hooked %d/12 core (+%d/3 optional) UnityEngine.PlayerPrefs persistence methods", pp_hooked, pp_opt);

  /* Game-specific offline backend, Patcher bypass, HUD joystick removal, camera stick & client-side EXP */
  int game_hooked = 0;
  void *acs_img = find_image_by_name(domain, "Assembly-CSharp.dll");
  if (acs_img) {
    g_acs_img_cached = acs_img;
    game_hooked += hook_by_name(acs_img, "NineD.Patch", "PatchUpdater", "get_PatchUrl", 0, (void *)hk_empty_str);
    {
      void *mp_cls = g_il2cpp.class_from_name(acs_img, "NineD.Patch", "MapPack");
      void *f_nm = (mp_cls && g_il2cpp.class_get_field_from_name)
                     ? g_il2cpp.class_get_field_from_name(mp_cls, "name") : NULL;
      if (f_nm && g_il2cpp.field_get_offset)
        g_mp_off_name = g_il2cpp.field_get_offset(f_nm);
      uintptr_t fn_in_app = resolve_method_ptr(acs_img, "NineD.Patch", "MapPacks", "InApp", 1);
      if (fn_in_app && g_mp_off_name > 0) {
        g_orig_mp_in_app = (fn_mp_in_app)hook_arm64_trampoline(fn_in_app, (uintptr_t)hk_mappacks_in_app);
        if (g_orig_mp_in_app) game_hooked++;
      }
      LOGI("il2cpp", "MapPacks.InApp disk-pack hook active=%d (off_name=%zu)",
           g_orig_mp_in_app != NULL, g_mp_off_name);

      void *json_img = find_image_by_name(domain, "UnityEngine.JSONSerializeModule.dll");
      void *mf_cls = g_il2cpp.class_from_name(acs_img, "NineD.Patch", "MapPackManifest");
      void *mpacks_cls = g_il2cpp.class_from_name(acs_img, "NineD.Patch", "MapPacks");
      g_mp_fld_builtin = (mpacks_cls && g_il2cpp.class_get_field_from_name)
                           ? g_il2cpp.class_get_field_from_name(mpacks_cls, "_builtIn") : NULL;
      if (json_img && mf_cls && g_mp_fld_builtin && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        g_fn_json_fromjson2 = (fn_json_fromjson2)resolve_method_ptr(json_img, "UnityEngine", "JsonUtility", "FromJson", 2);
        void *mf_ty = g_il2cpp.class_get_type(mf_cls);
        if (mf_ty) g_mp_manifest_type_obj = g_il2cpp.type_get_object(mf_ty);
        uintptr_t fn_lbi = resolve_method_ptr(acs_img, "NineD.Patch", "MapPacks", "LoadBuiltIn", 0);
        if (fn_lbi && g_fn_json_fromjson2 && g_mp_manifest_type_obj) {
          g_orig_mp_load_builtin = (fn_mp_load_builtin)hook_arm64_trampoline(fn_lbi, (uintptr_t)hk_mappacks_load_builtin);
          if (g_orig_mp_load_builtin) game_hooked++;
        }
      }
      LOGI("il2cpp", "MapPacks.LoadBuiltIn override hook active=%d (fromJson=%d, fld=%d)",
           g_orig_mp_load_builtin != NULL, g_fn_json_fromjson2 != NULL, g_mp_fld_builtin != NULL);
    }
    game_hooked += hook_by_name(acs_img, "NineD.Service", "GameBackend", "get_DefaultServerUrl", 0, (void *)hk_local_server_url);
    game_hooked += hook_by_name(acs_img, "NineD.Service", "GameBackend", "get_ServerUrl", 0, (void *)hk_local_server_url);
    game_hooked += hook_by_name(acs_img, "NineD.Service", "GameBackend", "get_ListUrl", 0, (void *)hk_local_server_url);
    game_hooked += hook_by_name(acs_img, "NineD.Service", "AuthClient", "get_Base", 0, (void *)hk_local_server_url);
    game_hooked += hook_by_name(acs_img, "NineD.Service", "EcoClient", "get_Active", 0, (void *)hk_ret_u8_0);
    /* Prevent online-only EcoClient / QuestSync state responses from wiping local
     * bag, gold, or quest progress offline (e.g. BloodPointHud.AfterExchange -> EcoClient.Resync). */
    {
      int eco_safe = 0;
      eco_safe += hook_by_name(acs_img, "NineD.Service", "EcoClient", "Resync", 0, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "EcoClient", "Apply", 3, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "EcoClient", "ApplyState", 2, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "EcoClient", "ApplyAnswer", 1, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "GameSaveService", "ApplyEcoState", 5, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "QuestSync", "ApplyAnswer", 2, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "QuestSync", "Reconcile", 0, (void *)hk_ret_void);
      eco_safe += hook_by_name(acs_img, "NineD.Service", "QuestSync", "OnPush", 2, (void *)hk_ret_void);
      game_hooked += eco_safe;
      LOGI("il2cpp", "Offline Eco/QuestSync anti-wipe hooks active (%d/8)", eco_safe);
    }
    {
      /* Keep EcoClient.get_Active == false globally for offline systems, while NOPing only
       * the TBZ guards in MobileHud.BuildSettingsButton (Events/Privilege/Arena HUD icons)
       * and GameWindows.<EventsLoad>.MoveNext (so Sự Kiện opens local HTTP events). */
      uintptr_t fn_bsb = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "BuildSettingsButton", 0);
      uintptr_t fn_eco = resolve_method_ptr(acs_img, "NineD.Service", "EcoClient", "get_Active", 0);
      if (!patch_eco_tbz_gate(fn_bsb, 0x1000, fn_eco, "MobileHud.BuildSettingsButton")) {
        LOGW("il2cpp", "MobileHud.BuildSettingsButton EcoClient TBZ guard not found (bsb=%p eco=%p)",
             (void *)fn_bsb, (void *)fn_eco);
      }

      int ev_patched = 0, st_patched = 0;
      if (fn_eco && g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name) {
        void *gw_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "GameWindows");
        void *iter = NULL;
        void *nc = NULL;
        while (gw_cls && (nc = g_il2cpp.class_get_nested_types(gw_cls, &iter)) != NULL) {
          const char *nc_name = g_il2cpp.class_get_name(nc);
          if (!nc_name) continue;
          if (strstr(nc_name, "EventsLoad") != NULL && !ev_patched) {
            void *mi = g_il2cpp.class_get_method_from_name(nc, "MoveNext", 0);
            uintptr_t fn_ev = mi ? *(uintptr_t *)mi : 0;
            if (fn_ev && g_il2cpp_base && g_il2cpp_size &&
                fn_ev >= g_il2cpp_base && fn_ev + 16 <= g_il2cpp_base + g_il2cpp_size) {
              if (patch_eco_tbz_gate(fn_ev, 0x400, fn_eco, "GameWindows.<EventsLoad>.MoveNext"))
                ev_patched = 1;
            }
          } else if (strstr(nc_name, "StallLoad") != NULL && !st_patched) {
            void *mi = g_il2cpp.class_get_method_from_name(nc, "MoveNext", 0);
            uintptr_t fn_sl = mi ? *(uintptr_t *)mi : 0;
            if (fn_sl && g_il2cpp_base && g_il2cpp_size &&
                fn_sl >= g_il2cpp_base && fn_sl + 16 <= g_il2cpp_base + g_il2cpp_size) {
              if (patch_eco_tbz_gate(fn_sl, 0x400, fn_eco, "GameWindows.<StallLoad>.MoveNext"))
                st_patched = 1;
            }
          }
        }
      }
      if (!ev_patched) {
        LOGW("il2cpp", "GameWindows.<EventsLoad>.MoveNext EcoClient TBZ guard not found");
      }
      if (!st_patched) {
        LOGW("il2cpp", "GameWindows.<StallLoad>.MoveNext EcoClient TBZ guard not found");
      }
    }
    game_hooked += hook_by_name(acs_img, "NineD.UI", "DeviceStatusBar", "QueryDevice", 0, (void *)hk_ret_void);

    patch_bag_capacity_125(acs_img);

    g_orig_dsb_build = (fn_dsb_build)resolve_method_ptr(acs_img, "NineD.UI", "DeviceStatusBar", "Build", 2);
    if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
      void *mh_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI", "MobileHud");
      void *f_root = mh_cls ? g_il2cpp.class_get_field_from_name(mh_cls, "_root") : NULL;
      if (f_root) {
        size_t o_root = g_il2cpp.field_get_offset(f_root);
        if (o_root > 0 && o_root < 1024) g_mh_off_root = o_root;
      }
    }
    game_hooked += hook_by_name(acs_img, "NineD.UI", "MobileHud", "BuildJoystick", 0, (void *)hk_hud_build_joystick);
    if (g_orig_dsb_build && g_mh_off_root > 0) {
      LOGI("il2cpp", "DeviceStatusBar restore ready (dsb=%p _root=%zu)", (void *)g_orig_dsb_build, g_mh_off_root);
    } else {
      LOGW("il2cpp", "DeviceStatusBar disabled (dsb=%p _root=%zu), MobileHud capture active", (void *)g_orig_dsb_build, g_mh_off_root);
    }
    {
      uintptr_t fn_hud_destroy = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "OnDestroy", 0);
      if (fn_hud_destroy) {
        g_orig_hud_on_destroy = (fn_v_pm)hook_arm64_trampoline(fn_hud_destroy, (uintptr_t)hk_hud_on_destroy);
        if (g_orig_hud_on_destroy) game_hooked++;
      }
    }

    g_fn_qnavi_rows    = (fn_qnavi_rows)resolve_method_ptr(acs_img, "NineD.UI9D", "QuestNavi", "Rows", 1);
    g_fn_scene_of_zone = (fn_scene_of_zone)resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "SceneOfZone", 1);
    g_fn_cur_zone_id   = (fn_cur_zone_id)resolve_method_ptr(acs_img, "NineD.Npc", "NpcRoles2Data", "get_ZoneId", 0);
    if (!g_fn_cur_zone_id)
      g_fn_cur_zone_id = (fn_cur_zone_id)resolve_method_ptr(acs_img, "NineD.Npc", "NpcFeatureData", "get_ZoneId", 0);
    g_fn_comp_get_go   = (fn_comp_get_go)resolve_method_ptr(core_img, "UnityEngine", "Component", "get_gameObject", 0);
    g_fn_go_find_tag   = (fn_go_find_tag)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "FindWithTag", 1);
    g_fn_zt_teleport   = (fn_zt_teleport)resolve_method_ptr(acs_img, "NineD.Interact", "ZoneTravel", "Teleport", 2);
    g_fn_zt_goscene    = (fn_zt_goscene)resolve_method_ptr(acs_img, "NineD.Interact", "ZoneTravel", "GoScene", 7);
    g_fn_res_unload_unused = (fn_res_unload_unused)resolve_method_ptr(core_img, "UnityEngine", "Resources", "UnloadUnusedAssets", 0);
    if (g_il2cpp.get_corlib) {
      void *cor_img = g_il2cpp.get_corlib();
      if (cor_img)
        g_fn_sys_gc_collect = (fn_sys_gc_collect)resolve_method_ptr(cor_img, "System", "GC", "Collect", 0);
    }
    if (g_fn_zt_goscene) {
      g_orig_zt_goscene = (fn_zt_goscene)hook_arm64_trampoline((uintptr_t)g_fn_zt_goscene, (uintptr_t)hk_zt_goscene);
      if (g_orig_zt_goscene) game_hooked++;
    }
    {
      uintptr_t fn_lzs = resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "LoadZoneScene", 2);
      if (fn_lzs) {
        g_orig_zs_load_scene = (fn_zs_load_scene)hook_arm64_trampoline(fn_lzs, (uintptr_t)hk_zs_load_scene);
        if (g_orig_zs_load_scene) game_hooked++;
      }
      g_fn_sm_get_active_scene     = (fn_sm_get_active_scene)resolve_method_ptr(core_img, "UnityEngine.SceneManagement", "SceneManager", "GetActiveScene", 0);
      g_fn_scene_is_valid          = (fn_scene_bool)resolve_method_ptr(core_img, "UnityEngine.SceneManagement", "Scene", "IsValid", 0);
      g_fn_scene_is_loaded         = (fn_scene_bool)resolve_method_ptr(core_img, "UnityEngine.SceneManagement", "Scene", "get_isLoaded", 0);
      g_fn_scene_get_roots         = (fn_scene_ptr)resolve_method_ptr(core_img, "UnityEngine.SceneManagement", "Scene", "GetRootGameObjects", 0);
      g_fn_obj_destroy_imm2        = (fn_obj_destroy_imm2)resolve_method_ptr(core_img, "UnityEngine", "Object", "DestroyImmediate", 2);
      g_fn_mappacks_release_except = (fn_mappacks_release_except)resolve_method_ptr(acs_img, "NineD.Patch", "MapPacks", "ReleaseExcept", 1);
      g_fn_skill_assets_clear      = (fn_skill_assets_clear)resolve_method_ptr(acs_img, "NineD.Skills", "SkillAssets", "ClearCache", 0);
      g_rt_assets_cls              = g_il2cpp.class_from_name(acs_img, "NineD", "RuntimeAssets");
      if (g_rt_assets_cls && g_il2cpp.class_get_field_from_name)
        g_rt_assets_fld_cache = g_il2cpp.class_get_field_from_name(g_rt_assets_cls, "_cache");
      if (g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name && g_il2cpp.class_get_method_from_name) {
        void *ls_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "LoadingScreen");
        void *iter = NULL, *nc = NULL;
        while (ls_cls && (nc = g_il2cpp.class_get_nested_types(ls_cls, &iter)) != NULL) {
          const char *nc_name = g_il2cpp.class_get_name(nc);
          if (nc_name && strstr(nc_name, "<Run>d__") != NULL) {
            void *mn_mi = g_il2cpp.class_get_method_from_name(nc, "MoveNext", 0);
            uintptr_t fn_ls_mn = mn_mi ? *(uintptr_t *)mn_mi : 0;
            if (fn_ls_mn && g_il2cpp_base && g_il2cpp_size &&
                fn_ls_mn >= g_il2cpp_base && fn_ls_mn + 16 <= g_il2cpp_base + g_il2cpp_size) {
              g_orig_ls_movenext = (fn_ls_movenext)hook_arm64_trampoline(fn_ls_mn, (uintptr_t)hk_ls_movenext);
              if (g_orig_ls_movenext) game_hooked++;
            }
            break;
          }
        }
      }
      LOGI("il2cpp", "Scene memory purge hooks: gc=%p unload=%p go_hook=%p lzs_hook=%p ls_mn=%p rel=%p sac=%p",
           (void *)g_fn_sys_gc_collect, (void *)g_fn_res_unload_unused,
           (void *)g_orig_zt_goscene, (void *)g_orig_zs_load_scene,
           (void *)g_orig_ls_movenext, (void *)g_fn_mappacks_release_except,
           (void *)g_fn_skill_assets_clear);
    }
    if (g_fn_qnavi_rows && g_fn_zt_teleport) {
      int h_qw = hook_by_name(acs_img, "NineD.Service", "ZoneSession", "QuestWarp", 2, (void *)hk_zone_quest_warp);
      game_hooked += h_qw;
      if (h_qw)
        LOGI("il2cpp", "Offline QuestWarp hook active (rows=%p tp=%p go=%p)",
             (void *)g_fn_qnavi_rows, (void *)g_fn_zt_teleport, (void *)g_fn_zt_goscene);
    } else {
      LOGW("il2cpp", "Offline QuestWarp skipped (rows=%p tp=%p)",
           (void *)g_fn_qnavi_rows, (void *)g_fn_zt_teleport);
    }

    patch_unlock_extra_accessory_slots(acs_img, core_img);

    /* Right Joy-Con camera rotation via VoDangPlayerController.HandleTouchLook trampoline */
    if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
      void *vd_cls = g_il2cpp.class_from_name(acs_img, "NineD.Player", "VoDangPlayerController");
      void *f_skills = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "skills") : NULL;
      void *f_khinh  = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "hudKhinhHeld") : NULL;
      if (f_skills) {
        size_t o_sk = g_il2cpp.field_get_offset(f_skills);
        if (o_sk > 0 && o_sk < 1024) g_vd_off_skills = o_sk;
      }
      if (f_khinh) {
        size_t o_kh = g_il2cpp.field_get_offset(f_khinh);
        if (o_kh > 0 && o_kh < 1024) g_vd_off_hud_khinh_held = o_kh;
      }

      g_fn_gw_bind         = (fn_v_p)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "Bind", 1);
      g_fn_gw_toggle_inv   = (fn_v_0)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "ToggleInventory", 0);
      g_fn_gw_toggle_char  = (fn_v_i32)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "ToggleCharacter", 1);
      g_fn_qb_page_step    = (fn_v_i32)resolve_method_ptr(acs_img, "NineD.UI", "QuickBar", "PageStep", 1);
      g_fn_sr_vankhi_press = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "VanKhiPress", 0);
      g_fn_mh_basic_attack  = (fn_v_p)resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "BasicAttackPress", 0);
      g_fn_mh_talk_press    = (fn_v_p)resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "TalkPress", 0);
      g_fn_mh_next_enemy    = (fn_p_pp)resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "NextEnemy", 1);
      g_fn_mh_is_enemy      = (fn_u8_pp)resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "IsEnemy", 1);
      g_fn_sr_get_sel_combo = (fn_p_p)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "get_SelectedCombo", 0);
      g_fn_sr_attack_combo  = (fn_u8_pp)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "AttackWithSelectedCombo", 1);
      g_fn_gs_target        = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "Target", 0);
      void *sr_cls_hk       = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "SkillRuntime");
      void *f_ct            = sr_cls_hk ? g_il2cpp.class_get_field_from_name(sr_cls_hk, "CurrentTarget") : NULL;
      if (f_ct) g_sr_off_cur_target = g_il2cpp.field_get_offset(f_ct);
      LOGI("input", "Switch A combo=(%d/%d/%d/%d/%zu)",
           g_fn_sr_get_sel_combo != NULL, g_fn_sr_attack_combo != NULL,
           g_fn_mh_is_enemy != NULL, g_fn_gs_target != NULL, g_sr_off_cur_target);
      g_fn_gi_may_pick     = (fn_u8_pp)resolve_method_ptr(acs_img, "NineD.Items", "GroundItem", "MayPick", 1);
      g_fn_gi_use          = (fn_v_pp)resolve_method_ptr(acs_img, "NineD.Items", "GroundItem", "Use", 1);
      g_fn_comp_get_tr     = (fn_p_p)resolve_method_ptr(core_img, "UnityEngine", "Component", "get_transform", 0);
      g_fn_tr_get_pos      = (fn_v3_p)resolve_method_ptr(core_img, "UnityEngine", "Transform", "get_position", 0);
      g_fn_go_active_self  = (fn_u8_p)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "get_activeSelf", 0);
      g_fn_obj_alive       = (fn_u8_p)resolve_method_ptr(core_img, "UnityEngine", "Object", "op_Implicit", 1);

      void *mh_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI", "MobileHud");
      void *f_trt  = mh_cls ? g_il2cpp.class_get_field_from_name(mh_cls, "_talkRt") : NULL;
      void *f_tnpc = mh_cls ? g_il2cpp.class_get_field_from_name(mh_cls, "_talkNpc") : NULL;
      if (f_trt)  g_mh_off_talk_rt  = g_il2cpp.field_get_offset(f_trt);
      if (f_tnpc) g_mh_off_talk_npc = g_il2cpp.field_get_offset(f_tnpc);

      void *gi_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "GroundItem");
      void *f_zd   = gi_cls ? g_il2cpp.class_get_field_from_name(gi_cls, "zoneDrop") : NULL;
      if (f_zd) g_gi_off_zone_drop = g_il2cpp.field_get_offset(f_zd);

      LOGI("input", "Switch hotkeys ready: inv=%p char=%p qb=%p vk=%p atk=%p talk=%p foe=%p pick=%p,%p tr=%p pos=%p talk_off=%zu/%zu zd=%zu",
           (void *)g_fn_gw_toggle_inv, (void *)g_fn_gw_toggle_char, (void *)g_fn_qb_page_step,
           (void *)g_fn_sr_vankhi_press, (void *)g_fn_mh_basic_attack,
           (void *)g_fn_mh_talk_press, (void *)g_fn_mh_next_enemy,
           (void *)g_fn_gi_may_pick, (void *)g_fn_gi_use,
           (void *)g_fn_comp_get_tr, (void *)g_fn_tr_get_pos,
           g_mh_off_talk_rt, g_mh_off_talk_npc, g_gi_off_zone_drop);

      void *f_pitch = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "camPitch") : NULL;
      void *f_yaw   = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "camYaw") : NULL;
      void *f_pmin  = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "pitchMin") : NULL;
      void *f_pmax  = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "pitchMax") : NULL;
      void *f_ext   = vd_cls ? g_il2cpp.class_get_field_from_name(vd_cls, "externalCamera") : NULL;
      if (f_pitch && f_yaw && f_pmin && f_pmax && f_ext) {
        size_t o_pitch = g_il2cpp.field_get_offset(f_pitch);
        size_t o_yaw   = g_il2cpp.field_get_offset(f_yaw);
        size_t o_pmin  = g_il2cpp.field_get_offset(f_pmin);
        size_t o_pmax  = g_il2cpp.field_get_offset(f_pmax);
        size_t o_ext   = g_il2cpp.field_get_offset(f_ext);
        if (o_pitch > 0 && o_pitch < 1024 && o_yaw > 0 && o_yaw < 1024 &&
            o_pmin  > 0 && o_pmin  < 1024 && o_pmax > 0 && o_pmax < 1024 &&
            o_ext   > 0 && o_ext   < 1024) {
          g_vd_off_cam_pitch = o_pitch;
          g_vd_off_cam_yaw   = o_yaw;
          g_vd_off_pitch_min = o_pmin;
          g_vd_off_pitch_max = o_pmax;
          g_vd_off_ext_cam   = o_ext;
          g_vd_cam_ready     = 1;

          uintptr_t fn_htl = resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController",
                                                "HandleTouchLook", 0);
          if (fn_htl) {
            g_orig_vd_handle_touch_look = (fn_v_pm)hook_arm64_trampoline(
                fn_htl, (uintptr_t)hk_vd_handle_touch_look);
            if (g_orig_vd_handle_touch_look) {
              game_hooked++;
              LOGI("il2cpp", "VoDangPlayerController.HandleTouchLook trampoline active "
                   "(pitch=%zu yaw=%zu min=%zu max=%zu ext=%zu)",
                   o_pitch, o_yaw, o_pmin, o_pmax, o_ext);
            } else {
              LOGW("il2cpp", "HandleTouchLook trampoline install failed @ %p", (void *)fn_htl);
            }
          } else {
            LOGW("il2cpp", "VoDangPlayerController.HandleTouchLook not found");
          }
        } else {
          LOGW("il2cpp", "VoDangPlayerController camera field offsets invalid (%zu/%zu/%zu/%zu/%zu)",
               o_pitch, o_yaw, o_pmin, o_pmax, o_ext);
        }
      } else {
        LOGW("il2cpp", "VoDangPlayerController camera fields missing (cls=%p)", vd_cls);
      }
    }

    if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_static_set_value) {
      void *prog_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "Progression");
      void *srv_exp_f = prog_cls ? g_il2cpp.class_get_field_from_name(prog_cls, "ServerOwnsExp") : NULL;
      if (srv_exp_f) {
        if (g_il2cpp.runtime_class_init) g_il2cpp.runtime_class_init(prog_cls);
        uint8_t val = 0;
        g_il2cpp.field_static_set_value(srv_exp_f, &val);
        LOGI("il2cpp", "Set NineD.GameCore.Progression.ServerOwnsExp = false");
      } else {
        LOGW("il2cpp", "Progression.ServerOwnsExp field not found");
      }
    }

    /* Offline Kỳ Trân Các (CashShopWindow) & Phúc Lợi (PrivilegeWindow / Cửu Long Thiên Hạ) */
    {
      g_fn_go_get_comp = (fn_go_get_comp_type)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "GetComponent", 1);
      void *pi_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "PlayerItems");
      if (pi_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        void *pi_ty = g_il2cpp.class_get_type(pi_cls);
        if (pi_ty) g_pi_type_obj = g_il2cpp.type_get_object(pi_ty);
      }
      g_fn_pi_init       = (fn_pi_init)resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "Init", 0);
      g_fn_pi_get_bag    = (fn_pi_get_bag)resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "get_Bag", 0);
      g_fn_pi_get_purse  = (fn_pi_get_purse)resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "get_Purse", 0);
      g_fn_pi_pickup_gold = (fn_pi_pickup_gold)resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "PickUpGold", 1);
      g_fn_wallet_add    = (fn_wallet_add)resolve_method_ptr(acs_img, "NineD.Items", "Wallet", "Add", 1);
      g_fn_inv_free      = (fn_inv_free_cells)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "FreeCells", 0);
      g_fn_inv_add5      = (fn_inv_add_5)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "Add", 5);
      g_fn_profile_female = (fn_u8_0)resolve_method_ptr(acs_img, "NineD.Interact", "PlayerProfile", "get_Female", 0);

      g_fn_cs_contents    = (fn_cs_contents)resolve_method_ptr(acs_img, "NineD.UI9D", "CashShopWindow", "Contents", 1);
      g_fn_cs_set_kimlong = (fn_cs_set_kimlong)resolve_method_ptr(acs_img, "NineD.UI9D", "CashShopWindow", "SetKimLong", 1);
      g_fn_cs_msg         = (fn_msg_str)resolve_method_ptr(acs_img, "NineD.UI9D", "CashShopWindow", "Msg", 1);
      g_fn_cs_refresh     = (fn_v_0)resolve_method_ptr(acs_img, "NineD.UI9D", "CashShopWindow", "RefreshIfOpen", 0);

      g_fn_aius_now       = (fn_i64_0)resolve_method_ptr(acs_img, "NineD.GameCore", "Aius", "get_NowUnix", 0);
      g_fn_aius_sec_left  = (fn_i32_0)resolve_method_ptr(acs_img, "NineD.GameCore", "Aius", "get_SecondsLeft", 0);
      g_fn_aius_set       = (fn_aius_set)resolve_method_ptr(acs_img, "NineD.GameCore", "Aius", "Set", 2);

      g_fn_priv_msg         = (fn_msg_str)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "Msg", 1);
      g_fn_priv_is_open     = (fn_u8_0)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "get_IsOpen", 0);
      g_fn_priv_load        = (fn_v_0)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "Load", 0);
      g_fn_priv_build       = (fn_v_0)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "Build", 0);
      g_fn_priv_demo        = (fn_v_0)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "Demo", 0);
      g_fn_priv_close       = (fn_v_0)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "Close", 0);
      g_fn_priv_json_parse  = (fn_priv_json_parse)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "JsonParse", 1);
      g_fn_priv_from_server = (fn_priv_from_server)resolve_method_ptr(acs_img, "NineD.UI9D", "PrivilegeWindow", "FromServer", 1);
      g_fn_roster_save_soon = (fn_v_0)resolve_method_ptr(acs_img, "NineD.FrontEnd", "RosterAutosave", "SaveSoon", 0);

      int shop_h = 0;
      if (g_fn_cs_contents && g_pi_type_obj && g_fn_inv_add5)
        shop_h += hook_by_name(acs_img, "NineD.UI9D", "CashShopWindow", "Buy", 1, (void *)hk_cashshop_buy);
      shop_h += hook_by_name(acs_img, "NineD.UI9D", "PrivilegeWindow", "Open", 2, (void *)hk_privilege_open);
      shop_h += hook_by_name(acs_img, "NineD.UI9D", "PrivilegeWindow", "Toggle", 0, (void *)hk_privilege_toggle);
      shop_h += hook_by_name(acs_img, "NineD.UI9D", "PrivilegeWindow", "Refresh", 0, (void *)hk_privilege_refresh);
      shop_h += hook_by_name(acs_img, "NineD.UI9D", "PrivilegeWindow", "BuyVnd", 3, (void *)hk_privilege_buy_vnd);
      shop_h += hook_by_name(acs_img, "NineD.UI9D", "PrivilegeWindow", "Post", 3, (void *)hk_privilege_post);
      LOGI("shop", "Offline CashShop/Privilege hooks active (%d/6, load=%p close=%p json=%p fromSrv=%p gold=%p add=%p)",
           shop_h, (void *)g_fn_priv_load, (void *)g_fn_priv_close, (void *)g_fn_priv_json_parse,
           (void *)g_fn_priv_from_server, (void *)g_fn_pi_pickup_gold, (void *)g_fn_inv_add5);

      uint8_t gz_broken = 1;
      if (set_static_raw(acs_img, "NineD.Service", "RemoteBackend", "_gzipBroken", &gz_broken))
        LOGI("il2cpp", "Set NineD.Service.RemoteBackend._gzipBroken = true");

      /* Offline ElixirDrink (restores sitting animation + CastGauge + success/fail outcome) */
      void *cb_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "Combatant");
      if (cb_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        void *cb_ty = g_il2cpp.class_get_type(cb_cls);
        if (cb_ty) g_cb_type_obj = g_il2cpp.type_get_object(cb_ty);
      }
      g_fn_elixir_use       = (fn_elixir_use)resolve_method_ptr(acs_img, "NineD.Items", "ElixirUse", "Use", 4);
      {
        void *eu_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "ElixirUse");
        g_m_elixir_use = (eu_cls && g_il2cpp.class_get_method_from_name)
                           ? g_il2cpp.class_get_method_from_name(eu_cls, "Use", 4) : NULL;
      }
      g_fn_elixir_on_result = (fn_elixir_on_result)resolve_method_ptr(acs_img, "NineD.Items", "ElixirDrink", "OnResult", 2);
      g_fn_orig_ui_eod      = (fn_str_i32)resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Eod", 1);
      uintptr_t fn_srv_prog = resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "get_ServerProgress", 0);
      uintptr_t fn_elix_beg = resolve_method_ptr(acs_img, "NineD.Items", "ElixirDrink", "Begin", 4);
      int elix_tbz = patch_eco_tbz_gate(fn_elix_beg, 0x200, fn_srv_prog, "ElixirDrink.Begin");
      if (elix_tbz && fn_elix_beg && g_fn_elixir_use && g_fn_elixir_on_result &&
          g_fn_orig_ui_eod && g_cb_type_obj && g_pi_type_obj) {
        g_orig_elixir_begin = (fn_elixir_begin)hook_arm64_trampoline(fn_elix_beg, (uintptr_t)hk_elixir_drink_begin);
        int eh = 0;
        eh += hook_by_name(acs_img, "NineD.Items", "ElixirUse", "E", 1, (void *)hk_elixir_use_e);
        eh += hook_by_name(acs_img, "NineD.Service", "ZoneSession", "UseElixir", 2, (void *)hk_zone_use_elixir);
        LOGI("il2cpp", "Offline ElixirDrink active (tbz=%d beg=%p hooks=%d/2)",
             elix_tbz, (void *)g_orig_elixir_begin, eh);
      } else {
        LOGW("il2cpp", "Offline ElixirDrink skipped (tbz=%d use=%p res=%p eod=%p)",
             elix_tbz, (void *)g_fn_elixir_use, (void *)g_fn_elixir_on_result, (void *)g_fn_orig_ui_eod);
      }

      /* Offline ItemCooldown (Bag/HUD potion & book cooldown countdown) */
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset && g_fn_pi_get_bag) {
        void *inv_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "Inventory");
        void *bi_cls  = g_il2cpp.class_from_name(acs_img, "NineD.Items", "BagItem");
        void *f_slots = inv_cls ? g_il2cpp.class_get_field_from_name(inv_cls, "Slots") : NULL;
        void *f_bcat  = bi_cls  ? g_il2cpp.class_get_field_from_name(bi_cls, "category") : NULL;
        void *f_bid   = bi_cls  ? g_il2cpp.class_get_field_from_name(bi_cls, "id") : NULL;
        if (f_slots) g_inv_off_slots = g_il2cpp.field_get_offset(f_slots);
        if (f_bcat)  g_bi_off_cat    = g_il2cpp.field_get_offset(f_bcat);
        if (f_bid)   g_bi_off_id     = g_il2cpp.field_get_offset(f_bid);
        g_fn_item_cd_used = (fn_item_cd_used)resolve_method_ptr(
            acs_img, "NineD.Items", "ItemCooldown", "Used", 2);
        if (g_inv_off_slots && g_bi_off_cat && g_bi_off_id && g_fn_item_cd_used) {
          uintptr_t fn_pu = resolve_method_ptr(acs_img, "NineD.Items", "PotionUse", "Use", 4);
          uintptr_t fn_bu = resolve_method_ptr(acs_img, "NineD.Items", "BookUse", "Use", 4);
          if (fn_pu) g_orig_potion_use = (fn_item_use_4)hook_arm64_trampoline(fn_pu, (uintptr_t)hk_potion_use);
          if (fn_bu) g_orig_book_use   = (fn_item_use_4)hook_arm64_trampoline(fn_bu, (uintptr_t)hk_book_use);
          LOGI("il2cpp", "Offline ItemCooldown hooks: pot=%p book=%p slots=%zu cat=%zu id=%zu",
               (void *)g_orig_potion_use, (void *)g_orig_book_use,
               g_inv_off_slots, g_bi_off_cat, g_bi_off_id);
        } else {
          LOGW("il2cpp", "Offline ItemCooldown skipped (slots=%zu cat=%zu id=%zu used=%p)",
               g_inv_off_slots, g_bi_off_cat, g_bi_off_id, (void *)g_fn_item_cd_used);
        }
      }

      /* Weapon refine VFX clamp (>20), WeaponSkill clamp (>17), and Offline Ky Lan Books (420..431) */
      {
        uintptr_t fn_rvfx = resolve_method_ptr(acs_img, "NineD.Items", "RefineData", "VfxId", 4);
        if (fn_rvfx)
          g_orig_refine_vfx_id = (fn_refine_vfx_id)hook_arm64_trampoline(fn_rvfx, (uintptr_t)hk_refine_vfx_id);

        uintptr_t fn_rdb = resolve_method_ptr(acs_img, "NineD.Items", "RefineData", "DamageBonus", 3);
        if (fn_rdb)
          g_orig_refine_dmg_bonus = (fn_refine_dmg_bonus)hook_arm64_trampoline(fn_rdb, (uintptr_t)hk_refine_dmg_bonus);

        uintptr_t fn_crg = resolve_method_ptr(acs_img, "NineD.Items", "ClothRefineFx", "Gids", 3);
        if (fn_crg)
          g_orig_cloth_refine_gids = (fn_cloth_refine_gids)hook_arm64_trampoline(fn_crg, (uintptr_t)hk_cloth_refine_gids);

        uintptr_t fn_wsl = resolve_method_ptr(acs_img, "NineD.Items", "WeaponSkill", "LevelAt", 2);
        if (fn_wsl)
          g_orig_ws_level_at = (fn_ws_level_at)hook_arm64_trampoline(fn_wsl, (uintptr_t)hk_weapon_skill_level_at);

        uintptr_t fn_wsr = resolve_method_ptr(acs_img, "NineD.Items", "WeaponSkill", "RankOf", 3);
        if (fn_wsr)
          g_orig_ws_rank_of = (fn_ws_rank_of)hook_arm64_trampoline(fn_wsr, (uintptr_t)hk_weapon_skill_rank_of);

        uintptr_t fn_dge = resolve_method_ptr(acs_img, "NineD.UI9D", "DressGalleryWindow", "get_Enabled", 0);
        int dg_ok = 0;
        if (fn_dge && hook_arm64_trampoline(fn_dge, (uintptr_t)hk_dress_gallery_enabled))
          dg_ok = 1;
        LOGI("il2cpp", "DressGallery offline enabled=%d", dg_ok);

        g_fn_book_knows      = (fn_book_knows)resolve_method_ptr(acs_img, "NineD.Items", "BookUse", "Knows", 1);
        g_fn_npc_grant_skill = (fn_npc_grant_skill)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "GrantSkill", 2);
        g_fn_item_use_snd    = (fn_item_use_snd)resolve_method_ptr(acs_img, "NineD.Items", "ItemUseSound", "Play", 2);
        if (!g_orig_book_use && g_fn_npc_grant_skill) {
          uintptr_t fn_buse = resolve_method_ptr(acs_img, "NineD.Items", "BookUse", "Use", 4);
          if (fn_buse) g_orig_book_use = (fn_item_use_4)hook_arm64_trampoline(fn_buse, (uintptr_t)hk_book_use);
        }

        LOGI("il2cpp", "Weapon/Book offline fixes: vfx20=%d ws17=%d wsRank=%d kylanBook=%d (knows=%d gsk=%d snd=%d)",
             g_orig_refine_vfx_id != NULL, g_orig_ws_level_at != NULL, g_orig_ws_rank_of != NULL,
             (g_orig_book_use != NULL && g_fn_npc_grant_skill != NULL),
             g_fn_book_knows != NULL, g_fn_npc_grant_skill != NULL, g_fn_item_use_snd != NULL);
      }

      /* Offline RandomSlot (Thanh Long Bảo Rương 1397 / Kim Long Bảo Hạp 1441 / Rương Rồng Vàng 1487)
       * + Offline RandomBox (Kỳ lân tượng 597 + kính 598 / 1099 + 1100) */
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset && g_il2cpp.class_get_nested_types) {
        void *cor_img = g_il2cpp.get_corlib ? g_il2cpp.get_corlib() : NULL;
        g_gw_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "GameWindows");
        void *rs_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "RandomSlot");
        void *rb_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "RandomBox");
        void *f = NULL;
        if (g_gw_cls) {
          g_f_gw_rsluck = g_il2cpp.class_get_field_from_name(g_gw_cls, "_rsLuck");
          g_f_gw_rsrng  = g_il2cpp.class_get_field_from_name(g_gw_cls, "_rsRng"); /* static */
          f = g_il2cpp.class_get_field_from_name(g_gw_cls, "_items");      if (f) g_gw_off_items   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_gw_cls, "_rsSid");      if (f) g_gw_off_rs_sid  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_gw_cls, "_rsSpinning"); if (f) g_gw_off_rs_spin = g_il2cpp.field_get_offset(f);
          if (g_il2cpp.class_get_method_from_name) {
            g_m_gw_rs_run   = g_il2cpp.class_get_method_from_name(g_gw_cls, "RandomSlotRun", 4);
            g_m_gw_rs_run10 = g_il2cpp.class_get_method_from_name(g_gw_cls, "RandomSlotRun10", 4);
          }
        }
        if (rs_cls && g_il2cpp.class_get_name) {
          if (g_il2cpp.class_get_method_from_name) {
            g_m_rs_spin = g_il2cpp.class_get_method_from_name(rs_cls, "Spin", 3);
            g_m_rs_give = g_il2cpp.class_get_method_from_name(rs_cls, "Give", 2);
          }
          void *iter = NULL, *nt = NULL;
          while ((nt = g_il2cpp.class_get_nested_types(rs_cls, &iter)) != NULL) {
            const char *nn = g_il2cpp.class_get_name(nt);
            if (!nn) continue;
            if (strcmp(nn, "State") == 0) {
              f = g_il2cpp.class_get_field_from_name(nt, "locks"); if (f) g_rs_st_off_locks = g_il2cpp.field_get_offset(f);
              f = g_il2cpp.class_get_field_from_name(nt, "reels"); if (f) g_rs_st_off_reels = g_il2cpp.field_get_offset(f);
            } else if (strcmp(nn, "Result") == 0) {
              f = g_il2cpp.class_get_field_from_name(nt, "code");   if (f) g_rs_res_off_code   = g_il2cpp.field_get_offset(f);
              f = g_il2cpp.class_get_field_from_name(nt, "item");   if (f) g_rs_res_off_item   = g_il2cpp.field_get_offset(f);
              f = g_il2cpp.class_get_field_from_name(nt, "notice"); if (f) g_rs_res_off_notice = g_il2cpp.field_get_offset(f);
            } else if (strcmp(nn, "Rank") == 0) {
              f = g_il2cpp.class_get_field_from_name(nt, "succ"); if (f) g_rs_rank_off_succ = g_il2cpp.field_get_offset(f);
            }
          }
        }
        if (rb_cls && g_il2cpp.class_get_method_from_name) {
          g_m_rb_open = g_il2cpp.class_get_method_from_name(rb_cls, "Open", 5);
        }
        g_fn_rb_key_slot = (fn_rb_key_slot)resolve_method_ptr(acs_img, "NineD.Items", "RandomBox", "KeySlot", 2);
        if (cor_img) {
          g_int32_cls = g_il2cpp.class_from_name(cor_img, "System", "Int32");
          g_sys_random_cls = g_il2cpp.class_from_name(cor_img, "System", "Random");
          if (g_sys_random_cls)
            g_m_sys_random_ctor = g_il2cpp.class_get_method_from_name(g_sys_random_cls, ".ctor", 0);
        }
        g_fn_rs_rank_of       = (fn_rs_rank_of)resolve_method_ptr(acs_img, "NineD.Items", "RandomSlot", "RankOf", 1);
        g_fn_rs_get_rank      = (fn_rs_get_rank)resolve_method_ptr(acs_img, "NineD.Items", "RandomSlot", "GetRank", 1);
        g_fn_rs_get_state     = (fn_rs_get_state)resolve_method_ptr(acs_img, "NineD.Items", "RandomSlot", "GetState", 1);
        g_fn_rs_locks         = (fn_rs_locks)resolve_method_ptr(acs_img, "NineD.Items", "RandomSlot", "Locks", 1);
        g_fn_rs_luck_range    = (fn_rs_luck_range)resolve_method_ptr(acs_img, "NineD.Items", "RandomSlot", "LuckRange", 1);
        g_fn_rs_luck_entry    = (fn_rs_luck_entry)resolve_method_ptr(acs_img, "NineD.Items", "RandomSlot", "LuckEntry", 2);
        g_fn_inv_count_free   = (fn_inv_count_free)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "CountFree", 0);
        g_fn_inv_count_of     = (fn_inv_count_of)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "CountOf", 2);
        g_fn_gw_draw_rs       = (fn_gw_v_p)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "DrawRandomSlot", 0);
        g_fn_gw_draw_inv      = (fn_gw_v_p)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "DrawInv", 0);
        g_fn_gw_slot_msg      = (fn_v_p)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "SlotMsg", 1);
        g_fn_gw_show_slot_rew = (fn_gw_v_pp)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "ShowSlotReward", 1);
        g_fn_gw_slot_luck     = (fn_gw_slot_luck)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "SlotLuck", 1);
        g_fn_ui_eod           = (fn_ui_eod)resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Eod", 1);
        g_fn_gs_click         = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "Click", 0);
        g_fn_gs_pickup        = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "Pickup", 0);
        if (core_img && g_il2cpp.class_get_methods && g_il2cpp.method_get_name &&
            g_il2cpp.method_get_param_count && g_il2cpp.method_get_param && g_il2cpp.type_get_name) {
          void *mb_cls = g_il2cpp.class_from_name(core_img, "UnityEngine", "MonoBehaviour");
          void *it = NULL, *m = NULL;
          while (mb_cls && (m = g_il2cpp.class_get_methods(mb_cls, &it)) != NULL) {
            const char *mn = g_il2cpp.method_get_name(m);
            if (!mn || strcmp(mn, "StartCoroutine") != 0 || (int)g_il2cpp.method_get_param_count(m) != 1) continue;
            void *p0 = g_il2cpp.method_get_param(m, 0);
            const char *t0 = p0 ? g_il2cpp.type_get_name(p0) : NULL;
            if (t0 && strstr(t0, "IEnumerator")) {
              g_m_start_coro = m;
              break;
            }
          }
        }

        int rs_h = 0, rb_h = 0;
        if (g_gw_cls && g_gw_off_items) {
          void *iter = NULL, *nt = NULL;
          while ((nt = g_il2cpp.class_get_nested_types(g_gw_cls, &iter)) != NULL &&
                 (!g_orig_rs_spin_yes || !g_orig_rb_open_yes)) {
            if (!g_orig_rs_spin_yes && g_m_rs_spin && g_m_rs_give && g_gw_off_rs_sid) {
              void *m = g_il2cpp.class_get_method_from_name(nt, "<RandomSlotSpin>b__0", 0);
              if (m) {
                uintptr_t fn = *(uintptr_t *)m;
                void *fc = g_il2cpp.class_get_field_from_name(nt, "<>4__this"); if (fc) g_rs_cl_off_gw   = g_il2cpp.field_get_offset(fc);
                fc       = g_il2cpp.class_get_field_from_name(nt, "st");        if (fc) g_rs_cl_off_st   = g_il2cpp.field_get_offset(fc);
                fc       = g_il2cpp.class_get_field_from_name(nt, "rank");      if (fc) g_rs_cl_off_rank = g_il2cpp.field_get_offset(fc);
                if (fn) {
                  g_orig_rs_spin_yes = (fn_rs_spin_yes_t)hook_arm64_trampoline(fn, (uintptr_t)hk_rs_spin_yes);
                  if (g_orig_rs_spin_yes) rs_h++;
                }
              }
            }
            if (!g_orig_rb_open_yes && g_m_rb_open && g_fn_rb_key_slot) {
              void *m = g_il2cpp.class_get_method_from_name(nt, "<TryRandomBox>b__0", 0);
              if (m) {
                uintptr_t fn = *(uintptr_t *)m;
                void *fc = g_il2cpp.class_get_field_from_name(nt, "<>4__this"); if (fc) g_rb_cl_off_gw   = g_il2cpp.field_get_offset(fc);
                fc       = g_il2cpp.class_get_field_from_name(nt, "slot");      if (fc) g_rb_cl_off_slot = g_il2cpp.field_get_offset(fc);
                if (fn) {
                  g_orig_rb_open_yes = (fn_rb_open_yes_t)hook_arm64_trampoline(fn, (uintptr_t)hk_rb_open_yes);
                  if (g_orig_rb_open_yes) rb_h++;
                }
              }
            }
          }
          if (g_m_rs_spin && g_m_rs_give && g_gw_off_rs_sid) {
            uintptr_t fn_s10 = resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "RandomSlotSpin10", 0);
            if (fn_s10) {
              g_orig_rs_spin10 = (fn_rs_spin10_t)hook_arm64_trampoline(fn_s10, (uintptr_t)hk_rs_spin10);
              if (g_orig_rs_spin10) rs_h++;
            }
            uintptr_t fn_lk = resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "RandomSlotLock", 1);
            if (fn_lk) {
              g_orig_rs_lock = (fn_rs_lock_t)hook_arm64_trampoline(fn_lk, (uintptr_t)hk_rs_lock);
              if (g_orig_rs_lock) rs_h++;
            }
            uintptr_t fn_lu = resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "RandomSlotLuck", 0);
            if (fn_lu) {
              g_orig_rs_luck = (fn_rs_luck_t)hook_arm64_trampoline(fn_lu, (uintptr_t)hk_rs_luck);
              if (g_orig_rs_luck) rs_h++;
            }
          }
        }
        LOGI("il2cpp", "Offline RandomSlot=%d/4 (staticRng=%d spinM=%d giveM=%d coroM=%d run=%d/%d) RandomBox=%d/1 (openM=%d key=%d cl=%zu/%zu)",
             rs_h, g_f_gw_rsrng != NULL, g_m_rs_spin != NULL, g_m_rs_give != NULL,
             g_m_start_coro != NULL, g_m_gw_rs_run != NULL, g_m_gw_rs_run10 != NULL,
             rb_h, g_m_rb_open != NULL, g_fn_rb_key_slot != NULL,
             g_rb_cl_off_gw, g_rb_cl_off_slot);
      }

      /* SkillIcon fallback (9000..9011 across all 6 UI classes) + QuickBar Skill Thành (1..12) badge */
      {
        uintptr_t fn_mh_si  = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "SkillIcon", 1);
        uintptr_t fn_gw_si  = resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "SkillIcon", 1);
        uintptr_t fn_hb_si  = resolve_method_ptr(acs_img, "NineD.UI", "HudBuffBar", "SkillIcon", 1);
        uintptr_t fn_hts_si = resolve_method_ptr(acs_img, "NineD.UI", "HudTargetStates", "SkillIcon", 1);
        uintptr_t fn_tw_si  = resolve_method_ptr(acs_img, "NineD.UI9D", "TrainingWindows", "SkillIcon", 1);
        uintptr_t fn_ndw_si = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "SkillIcon", 1);
        if (fn_mh_si)  g_orig_mh_skill_icon  = (fn_skill_icon_1)hook_arm64_trampoline(fn_mh_si,  (uintptr_t)hk_mh_skill_icon);
        if (fn_gw_si)  g_orig_gw_skill_icon  = (fn_skill_icon_1)hook_arm64_trampoline(fn_gw_si,  (uintptr_t)hk_gw_skill_icon);
        if (fn_hb_si)  g_orig_hb_skill_icon  = (fn_skill_icon_1)hook_arm64_trampoline(fn_hb_si,  (uintptr_t)hk_hb_skill_icon);
        if (fn_hts_si) g_orig_hts_skill_icon = (fn_skill_icon_1)hook_arm64_trampoline(fn_hts_si, (uintptr_t)hk_hts_skill_icon);
        if (fn_tw_si)  g_orig_tw_skill_icon  = (fn_skill_icon_1)hook_arm64_trampoline(fn_tw_si,  (uintptr_t)hk_tw_skill_icon);
        if (fn_ndw_si) g_orig_ndw_skill_icon = (fn_skill_icon_1)hook_arm64_trampoline(fn_ndw_si, (uintptr_t)hk_ndw_skill_icon);

        void *mh_cls_lv = g_il2cpp.class_from_name(acs_img, "NineD.UI", "MobileHud");
        void *sb_cls_lv = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "SkillBinding");
        void *sbtn_cls  = g_il2cpp.class_from_name(acs_img, "", "SkillBtn");
        if (!sbtn_cls && mh_cls_lv && g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name) {
          void *iter = NULL, *nt = NULL;
          while ((nt = g_il2cpp.class_get_nested_types(mh_cls_lv, &iter)) != NULL) {
            const char *nn = g_il2cpp.class_get_name(nt);
            if (nn && strcmp(nn, "SkillBtn") == 0) { sbtn_cls = nt; break; }
          }
        }
        if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
          void *f;
          if (mh_cls_lv) { f = g_il2cpp.class_get_field_from_name(mh_cls_lv, "_skillBtns"); if (f) g_mh_off_skill_btns = g_il2cpp.field_get_offset(f); }
          if (sbtn_cls)  {
            f = g_il2cpp.class_get_field_from_name(sbtn_cls, "cdText"); if (f) g_sbtn_off_cdtext = g_il2cpp.field_get_offset(f);
            f = g_il2cpp.class_get_field_from_name(sbtn_cls, "sb");     if (f) g_sbtn_off_sb     = g_il2cpp.field_get_offset(f);
          }
          if (sb_cls_lv) { f = g_il2cpp.class_get_field_from_name(sb_cls_lv, "skillId"); if (f) g_sb_off_skillid = g_il2cpp.field_get_offset(f); }
        }
        g_fn_skillexp_thanh = (fn_i32_i32_mi)resolve_method_ptr(acs_img, "NineD.Skills", "SkillExp", "Thanh", 1);
        g_fn_sr_ws_level    = (fn_i32_i32_mi)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "WeaponSkillLevel", 1);
        uintptr_t fn_slv = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "SkillLevelOf", 1);
        if (fn_slv) {
          g_orig_sr_skill_lv_of = (fn_sr_skill_lv_of)hook_arm64_trampoline(fn_slv, (uintptr_t)hk_sr_skill_level_of);
          LOGI("il2cpp", "SkillRuntime.SkillLevelOf weapon-max hook active (%p)", (void *)g_orig_sr_skill_lv_of);
        }
        if (mh_cls_lv && g_il2cpp.class_get_method_from_name)
          g_m_mh_count_text = g_il2cpp.class_get_method_from_name(mh_cls_lv, "CountText", 1);
        if (core_img && g_il2cpp.class_get_method_from_name) {
          void *tf_cls = g_il2cpp.class_from_name(core_img, "UnityEngine", "Transform");
          if (tf_cls) g_m_tf_get_parent = g_il2cpp.class_get_method_from_name(tf_cls, "get_parent", 0);
        }
        if (ui_img && g_il2cpp.class_get_method_from_name) {
          void *txt_cls = g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "Text");
          void *gr_cls  = g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "Graphic");
          if (txt_cls) {
            g_m_text_set_text  = g_il2cpp.class_get_method_from_name(txt_cls, "set_text", 1);
            g_m_text_set_fsize = g_il2cpp.class_get_method_from_name(txt_cls, "set_fontSize", 1);
          }
          if (gr_cls) g_m_graphic_set_col = g_il2cpp.class_get_method_from_name(gr_cls, "set_color", 1);
        }
        if (g_mh_off_skill_btns && g_sbtn_off_cdtext && g_sbtn_off_sb && g_sb_off_skillid &&
            g_fn_skillexp_thanh && g_m_mh_count_text && g_m_tf_get_parent && g_m_text_set_text) {
          uintptr_t fn_upd = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "Update", 0);
          uintptr_t fn_qbc = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "OnQuickBarChanged", 0);
          if (fn_upd) g_orig_mh_update_lv = (fn_v_pmi)hook_arm64_trampoline(fn_upd, (uintptr_t)hk_mh_update_lv);
          if (fn_qbc) g_orig_mh_qb_chg    = (fn_v_pmi)hook_arm64_trampoline(fn_qbc, (uintptr_t)hk_mh_qb_chg);
        }
        uintptr_t fn_iig = resolve_method_ptr(acs_img, "NineD.Items", "ItemIcons", "Get", 3);
        if (fn_iig) g_orig_item_icons_get = (fn_item_icons_get)hook_arm64_trampoline(fn_iig, (uintptr_t)hk_item_icons_get);
        LOGI("il2cpp", "ItemIcons.Get DarkSoul/Eclipse hook=%d", g_orig_item_icons_get != NULL);

        LOGI("il2cpp", "SkillIcon fb=(%d/%d/%d/%d/%d/%d) QuickBar Thanh badge: upd=%d qbc=%d off=(%zu/%zu/%zu/%zu) m=(%d/%d/%d/%d/%d)",
             g_orig_mh_skill_icon != NULL, g_orig_gw_skill_icon != NULL,
             g_orig_hb_skill_icon != NULL, g_orig_hts_skill_icon != NULL,
             g_orig_tw_skill_icon != NULL, g_orig_ndw_skill_icon != NULL,
             g_orig_mh_update_lv != NULL, g_orig_mh_qb_chg != NULL,
             g_mh_off_skill_btns, g_sbtn_off_cdtext, g_sbtn_off_sb, g_sb_off_skillid,
             g_fn_skillexp_thanh != NULL, g_m_mh_count_text != NULL,
             g_m_tf_get_parent != NULL, g_m_text_set_text != NULL, g_m_graphic_set_col != NULL);
      }

      /* Skill Bar Cooldown hooks (Inner Power, Khinh Công, Combo After-Delay sweep) */
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *sr_cls = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "SkillRuntime");
        void *sb_cls = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "SkillBinding");
        void *f_cdp  = sr_cls ? g_il2cpp.class_get_field_from_name(sr_cls, "_cdPending") : NULL;
        void *f_isc  = sr_cls ? g_il2cpp.class_get_field_from_name(sr_cls, "IsCasting") : NULL;
        void *f_st0  = sr_cls ? g_il2cpp.class_get_field_from_name(sr_cls, "_sweepT0") : NULL;
        void *f_slen = sr_cls ? g_il2cpp.class_get_field_from_name(sr_cls, "_sweepLen") : NULL;
        void *f_styp = sb_cls ? g_il2cpp.class_get_field_from_name(sb_cls, "stypeId") : NULL;
        if (f_cdp)  g_sr_off_cd_pending = g_il2cpp.field_get_offset(f_cdp);
        if (f_isc)  g_sr_off_is_casting = g_il2cpp.field_get_offset(f_isc);
        if (f_st0)  g_sr_off_sweep_t0   = g_il2cpp.field_get_offset(f_st0);
        if (f_slen) g_sr_off_sweep_len  = g_il2cpp.field_get_offset(f_slen);
        if (f_styp) g_sb_off_stype      = g_il2cpp.field_get_offset(f_styp);

        g_fn_sr_start_cd     = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "StartCooldown", 0);
        g_fn_vd_khinh_cd_rem = (fn_f_p)resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController", "get_KhinhCdRemaining", 0);

        int cd_h = 0;
        uintptr_t fn_ti = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "ToggleInnerPower", 2);
        if (fn_ti && g_sr_off_cd_pending && g_fn_sr_start_cd) {
          g_orig_sr_toggle_inner = (fn_sr_toggle_inner)hook_arm64_trampoline(fn_ti, (uintptr_t)hk_sr_toggle_inner);
          if (g_orig_sr_toggle_inner) cd_h++;
        }
        uintptr_t fn_cr = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "CooldownRemaining", 1);
        uintptr_t fn_ct = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "CooldownTotal", 1);
        if (fn_cr && g_sb_off_stype && g_fn_vd_khinh_cd_rem) {
          g_orig_sr_cd_rem = (fn_sr_cd_query)hook_arm64_trampoline(fn_cr, (uintptr_t)hk_sr_cd_rem);
          if (g_orig_sr_cd_rem) cd_h++;
        }
        if (fn_ct && g_sb_off_stype) {
          g_orig_sr_cd_tot = (fn_sr_cd_query)hook_arm64_trampoline(fn_ct, (uintptr_t)hk_sr_cd_tot);
          if (g_orig_sr_cd_tot) cd_h++;
        }
        uintptr_t fn_sk = resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController", "StopKhinhRun", 1);
        if (fn_sk && g_fn_vd_khinh_cd_rem) {
          g_orig_vd_stop_khinh = (fn_vd_stop_khinh)hook_arm64_trampoline(fn_sk, (uintptr_t)hk_vd_stop_khinh);
          if (g_orig_vd_stop_khinh) cd_h++;
        }
        uintptr_t fn_af = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "get_AfterDelayFill", 0);
        if (fn_af && g_sr_off_is_casting && g_sr_off_sweep_t0 && g_sr_off_sweep_len) {
          g_orig_sr_after_fill = (fn_f_p)hook_arm64_trampoline(fn_af, (uintptr_t)hk_sr_after_fill);
          if (g_orig_sr_after_fill) cd_h++;
        }
        LOGI("il2cpp", "SkillCooldown hooks (%d/5): inner=%p rem=%p tot=%p khinh=%p after=%p off=(%zu/%zu/%zu/%zu/%zu)",
             cd_h, (void *)g_orig_sr_toggle_inner, (void *)g_orig_sr_cd_rem,
             (void *)g_orig_sr_cd_tot, (void *)g_orig_vd_stop_khinh, (void *)g_orig_sr_after_fill,
             g_sr_off_cd_pending, g_sr_off_is_casting, g_sr_off_sweep_t0, g_sr_off_sweep_len, g_sb_off_stype);

        /* Vận Công <-> Khinh Công mutual exclusion hooks */
        g_fn_sr_vk_chan      = (fn_u8_p)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "get_VanKhiChanneling", 0);
        g_fn_sr_sitting      = (fn_u8_p)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "get_Sitting", 0);
        g_fn_sr_standup      = (fn_u8_p)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "get_StandingUp", 0);
        g_fn_sr_reject       = (fn_v_pp)resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "Reject", 1);
        g_fn_vd_khinh_active = (fn_u8_p)resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController", "get_KhinhActive", 0);

        int vk_kh_h = 0;
        uintptr_t fn_qk = resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController", "QuickSlotKhinh", 1);
        if (fn_qk) {
          g_orig_vd_quick_khinh = (fn_v_pp)hook_arm64_trampoline(fn_qk, (uintptr_t)hk_vd_quick_slot_khinh);
          if (g_orig_vd_quick_khinh) vk_kh_h++;
        }
        uintptr_t fn_uk = resolve_method_ptr(acs_img, "NineD.Player", "VoDangPlayerController", "UpdateKhinh", 0);
        if (fn_uk) {
          g_orig_vd_update_khinh = (fn_v_p)hook_arm64_trampoline(fn_uk, (uintptr_t)hk_vd_update_khinh);
          if (g_orig_vd_update_khinh) vk_kh_h++;
        }
        uintptr_t fn_vkp = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "VanKhiPress", 0);
        if (fn_vkp) {
          g_orig_sr_vankhi_press = (fn_v_p)hook_arm64_trampoline(fn_vkp, (uintptr_t)hk_sr_vankhi_press);
          if (g_orig_sr_vankhi_press) vk_kh_h++;
        }
        uintptr_t fn_sit = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "SitStart", 1);
        if (fn_sit) {
          g_orig_sr_sit_start = (fn_sr_sit_start)hook_arm64_trampoline(fn_sit, (uintptr_t)hk_sr_sit_start);
          if (g_orig_sr_sit_start) vk_kh_h++;
        }
        LOGI("il2cpp", "VanKhi/Khinh mutex hooks (%d/4): qk=%p uk=%p vkp=%p sit=%p",
             vk_kh_h, (void *)g_orig_vd_quick_khinh, (void *)g_orig_vd_update_khinh,
             (void *)g_orig_sr_vankhi_press, (void *)g_orig_sr_sit_start);
      }
    }

    /* Offline Fixes 2..6: BloodPointHud, Fury, HoaHauDan, ChangeTickets, RenameCard, TryPearl */
    {
      g_fn_cb_is_mob    = (fn_u8_p)resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "get_IsMob", 0);
      g_fn_cb_get_stats = (fn_p_p)resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "get_Stats", 0);
      g_fn_cb_get_hp    = (fn_cb_i32_p)resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "get_CurrentHP", 0);
      g_fn_inv_remove   = (fn_v_pii)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "RemoveAt", 2);
      g_fn_gm_sys       = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Interact", "GameMessages", "System", 1);
      g_fn_mbox_ok      = (fn_mbox_v_pp)resolve_method_ptr(acs_img, "NineD.UI9D", "MessageBox", "Ok", 2);
      g_fn_gw_msg       = (fn_v_p)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "Msg", 1);
      g_fn_gw_skill_name = (fn_str_i32)resolve_method_ptr(acs_img, "NineD.UI9D", "GameWindows", "SkillName", 1);
      if (!g_fn_orig_ui_eod)
        g_fn_orig_ui_eod = (fn_str_i32)resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Eod", 1);

      /* Fix 2: BloodPointHud */
      g_fn_bp_get_points = (fn_i32_0_s)resolve_method_ptr(acs_img, "NineD.UI9D", "BloodPointHud", "get_Points", 0);
      g_fn_bp_set_points = (fn_v_i32_s)resolve_method_ptr(acs_img, "NineD.UI9D", "BloodPointHud", "set_Points", 1);
      g_fn_bp_on_server  = (fn_v_u8_i16_u8)resolve_method_ptr(acs_img, "NineD.UI9D", "BloodPointHud", "OnServer", 3);
      g_fn_bp_set_full   = (fn_v_pu8)resolve_method_ptr(acs_img, "NineD.UI9D", "BloodPointHud", "SetFull", 1);
      g_fn_bp_pop        = (fn_v_pu8)resolve_method_ptr(acs_img, "NineD.UI9D", "BloodPointHud", "Pop", 1);
      g_fn_refine_is_pearl_va = resolve_method_ptr(acs_img, "NineD.Items", "RefineSystem", "IsPearl", 1);
      g_fn_refine_is_pearl    = (fn_u8_p)g_fn_refine_is_pearl_va;
      g_fn_refine_restore     = (fn_refine_restore)resolve_method_ptr(acs_img, "NineD.Items", "RefineSystem", "Restore", 3);

      int bp_patched = patch_blood_point_refresh(acs_img);
      uintptr_t fn_cap = resolve_method_ptr(acs_img, "NineD.Service", "GameSaveService", "Capture", 2);
      uintptr_t fn_agl = resolve_method_ptr(acs_img, "NineD.Service", "GameSaveService", "ApplyGlobal", 1);
      uintptr_t fn_npc = resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "NpcService", 5);
      if (fn_cap) g_orig_save_capture  = (fn_p_pp)hook_arm64_trampoline(fn_cap, (uintptr_t)hk_save_capture);
      if (fn_agl) g_orig_save_apply_gl = (fn_v_p)hook_arm64_trampoline(fn_agl, (uintptr_t)hk_save_apply_global);
      if (fn_npc) g_orig_zone_npc_svc  = (fn_u8_u8i32i32i32p)hook_arm64_trampoline(fn_npc, (uintptr_t)hk_zone_npc_service);

      /* Fix 3: Fury */
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *cs_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "CharacterStats");
        if (cs_cls) {
          void *f;
          f = g_il2cpp.class_get_field_from_name(cs_cls, "furyDmgPct");   if (f) g_cs_off_fury_dmg   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cs_cls, "furyRatePct");  if (f) g_cs_off_fury_rate  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cs_cls, "furyDefPct");   if (f) g_cs_off_fury_def   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cs_cls, "furyAvoidPct"); if (f) g_cs_off_fury_avoid = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cs_cls, "level");        if (f) g_cs_off_level      = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cs_cls, "classId");      if (f) g_cs_off_class_id   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cs_cls, "grade");        if (f) g_cs_off_grade      = g_il2cpp.field_get_offset(f);
        }
      }
      g_fn_fury_get_val  = (fn_f32_0_s)resolve_method_ptr(acs_img, "NineD.UI", "Fury", "get_Value", 0);
      g_fn_fury_get_mode = (fn_i32_0_s)resolve_method_ptr(acs_img, "NineD.UI", "Fury", "get_Mode", 0);
      g_fn_fury_apply    = (fn_v_i32_i32_i32)resolve_method_ptr(acs_img, "NineD.UI", "Fury", "Apply", 3);
      g_fn_gs_ui         = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "UI", 1);
      uintptr_t fn_ftick = resolve_method_ptr(acs_img, "NineD.UI", "Fury", "Tick", 1);
      uintptr_t fn_apdmg = resolve_method_ptr(acs_img, "NineD.GameCore", "Combatant", "ApplyDamage", 2);
      if (fn_ftick) g_orig_fury_tick    = (fn_v_f32)hook_arm64_trampoline(fn_ftick, (uintptr_t)hk_fury_tick);
      if (fn_apdmg) g_orig_cb_apply_dmg = (fn_cb_apply_dmg)hook_arm64_trampoline(fn_apdmg, (uintptr_t)hk_combatant_apply_damage);
      int fury_req = hook_by_name(acs_img, "NineD.UI", "Fury", "RequestBurst", 0, (void *)hk_fury_request_burst);

      /* Fix 4 & 5: HoaHauDan, ChangeTickets, RenameCard */
      g_fn_skill_exp_add     = (fn_skill_exp_add)resolve_method_ptr(acs_img, "NineD.Skills", "SkillExp", "Add", 5);
      uintptr_t fn_se_ac = resolve_method_ptr(acs_img, "NineD.Skills", "SkillExp", "AttackCount", 5);
      if (fn_se_ac) {
        hook_arm64(fn_se_ac, (uintptr_t)hk_se_attack_count);
        LOGI("il2cpp", "SkillExp.AttackCount direct level-gap bypass hook active (%p)", (void *)fn_se_ac);
      }
      {
        uintptr_t fn_vk_tick = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "VanKhiTick", 2);
        if (fn_vk_tick) {
          g_orig_vk_tick = (fn_v_ppp_mi)hook_arm64_trampoline(fn_vk_tick, (uintptr_t)hk_sr_vankhi_tick);
        }
        g_fn_tr_set_pos = core_img
            ? (fn_tr_set_pos)resolve_method_ptr(core_img, "UnityEngine", "Transform", "set_position", 1)
            : NULL;
        uintptr_t fn_spawn_fx = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "SpawnMotionFx", 2);
        if (fn_spawn_fx) {
          g_orig_spawn_fx = (fn_v_ppi32_mi)hook_arm64_trampoline(fn_spawn_fx, (uintptr_t)hk_sr_spawn_motion_fx);
        }
        void *anim_img_ds = find_image_by_name(domain, "UnityEngine.AnimationModule.dll");
        g_fn_anim_set_speed = anim_img_ds
            ? (fn_anim_set_speed)resolve_method_ptr(anim_img_ds, "UnityEngine", "Animator", "set_speed", 1)
            : NULL;
        uintptr_t fn_fpe = g_il2cpp_base ? (g_il2cpp_base + 0x20e8ab8u) : 0;
        if (fn_fpe && g_il2cpp_size && fn_fpe + 16 <= g_il2cpp_base + g_il2cpp_size) {
          g_orig_fire_phase_ev = (fn_sr_fire_phase_events)hook_arm64_trampoline(
              fn_fpe, (uintptr_t)hk_sr_fire_phase_events);
        }
        LOGI("il2cpp", "Skill hooks: vkTick=%p spawnFx=%p(setPos=%d) dsSpeed=%p(animSetSpd=%d)",
             (void *)g_orig_vk_tick, (void *)g_orig_spawn_fx, g_fn_tr_set_pos != NULL,
             (void *)g_orig_fire_phase_ev, g_fn_anim_set_speed != NULL);
      }
      g_fn_hhd_of            = (fn_i32_i32_s)resolve_method_ptr(acs_img, "NineD.Items", "HoaHauDan", "HoaHauOf", 1);
      g_fn_hhd_result        = (fn_hhd_res)resolve_method_ptr(acs_img, "NineD.Items", "HoaHauDan", "Result", 3);
      g_fn_ct_sect_name      = (fn_str_i32)resolve_method_ptr(acs_img, "NineD.Items", "ChangeTickets", "SectName", 1);
      g_fn_ct_result         = (fn_ct_res)resolve_method_ptr(acs_img, "NineD.Items", "ChangeTickets", "Result", 4);
      g_fn_prof_set_female   = (fn_v_u8_s)resolve_method_ptr(acs_img, "NineD.Interact", "PlayerProfile", "set_Female", 1);
      g_fn_prof_set_clan     = (fn_v_i32_s)resolve_method_ptr(acs_img, "NineD.Interact", "PlayerProfile", "set_Clan", 1);
      g_fn_prof_set_clanname = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Interact", "PlayerProfile", "set_ClanName", 1);
      g_fn_prof_set_charname = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Interact", "PlayerProfile", "set_CharName", 1);
      g_fn_gender_apply      = (fn_v_pu8_s)resolve_method_ptr(acs_img, "NineD.Player", "PlayerBodyGender", "Apply", 2);
      g_fn_cs_set_class      = (fn_v_pi)resolve_method_ptr(acs_img, "NineD.GameCore", "CharacterStats", "SetPlayerClass", 1);
      g_fn_pi_apply_stats    = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "ApplyStats", 0);
      g_fn_npc_forget_all    = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "ForgetAllSkills", 0);
      g_fn_rc_is             = (fn_rc_is)resolve_method_ptr(acs_img, "NineD.UI9D", "RenameCard", "Is", 2);
      g_fn_rc_esc            = (fn_p_p)resolve_method_ptr(acs_img, "NineD.UI9D", "RenameCard", "Esc", 1);

      uintptr_t fn_srv_prog_fix = resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "get_ServerProgress", 0);
      int sp_gates = 0;
      sp_gates += patch_bl_return_true(resolve_method_ptr(acs_img, "NineD.Items", "HoaHauDan", "Use", 4),
                                       fn_srv_prog_fix, 512, "HoaHauDan.Use");
      sp_gates += patch_bl_return_true(resolve_method_ptr(acs_img, "NineD.UI9D", "HoaHauDanWindow", "Draw", 0),
                                       fn_srv_prog_fix, 2600, "HoaHauDanWindow.Draw");
      sp_gates += patch_bl_return_true(resolve_method_ptr(acs_img, "NineD.Items", "ChangeTickets", "Use", 4),
                                       fn_srv_prog_fix, 512, "ChangeTickets.Use");
      sp_gates += patch_bl_return_true(resolve_method_ptr(acs_img, "NineD.UI9D", "RenameCard", "Use", 2),
                                       fn_srv_prog_fix, 512, "RenameCard.Use");
      int sp_hook = hook_by_name(acs_img, "NineD.Service", "ZoneSession", "SendProgress", 3,
                                 (void *)hk_zone_send_progress);

      int rc_hook = 0;
      if (g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name) {
        void *rc_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "RenameCard");
        void *iter = NULL;
        void *nc = NULL;
        while (rc_cls && (nc = g_il2cpp.class_get_nested_types(rc_cls, &iter)) != NULL) {
          const char *nc_name = g_il2cpp.class_get_name(nc);
          if (!nc_name || !strstr(nc_name, "<Send>d__")) continue;
          void *mn_mi = g_il2cpp.class_get_method_from_name(nc, "MoveNext", 0);
          uintptr_t fn_mn = mn_mi ? *(uintptr_t *)mn_mi : 0;
          if (fn_mn && g_il2cpp_base && g_il2cpp_size &&
              fn_mn >= g_il2cpp_base && fn_mn + 16 <= g_il2cpp_base + g_il2cpp_size) {
            hook_arm64(fn_mn, (uintptr_t)hk_rename_card_movenext);
            rc_hook = 1;
            break;
          }
        }
      }

      /* Fix 6: TryPearl */
      int pearl_hook = hook_by_name(acs_img, "NineD.UI9D", "GameWindows", "TryPearl", 2,
                                    (void *)hk_gw_try_pearl);

      LOGI("il2cpp", "Offline features active: bp(%d,%p,%p,%p) fury(%p,%p,%d) sp(gates=%d hook=%d) rc=%d pearl=%d",
           bp_patched, (void *)g_orig_save_capture, (void *)g_orig_save_apply_gl, (void *)g_orig_zone_npc_svc,
           (void *)g_orig_fury_tick, (void *)g_orig_cb_apply_dmg, fury_req,
           sp_gates, sp_hook, rc_hook, pearl_hook);
    }

    nd_apply_static_mod_rates(acs_img);

    if (g_nd_mod_rates.enable_gm_panel) {
      int gm_h = 0;
      gm_h += hook_by_name(acs_img, "NineD.Service", "GameBackend", "get_IsGm", 0, (void *)hk_ret_u8_1);
      gm_h += hook_by_name(acs_img, "NineD.UI", "GmPanel", "get_Visible", 0, (void *)hk_ret_u8_1);
      gm_h += hook_by_name(acs_img, "NineD.UI", "GmPanel", "get_ButtonShown", 0, (void *)hk_ret_u8_1);
      gm_h += hook_by_name(acs_img, "NineD.UI", "GmPanel", "get_Remote", 0, (void *)hk_ret_u8_0);
      LOGI("il2cpp", "Offline GmPanel unlocked (%d/4 hooks)", gm_h);
    }

    if (g_nd_mod_rates.boss_respawn_sec > 0 || g_nd_mod_rates.mob_respawn_pct != 100) {
      void *sp_cls = g_il2cpp.class_from_name(acs_img, "", "MobGroupSpawner");
      void *f_rmin = (sp_cls && g_il2cpp.class_get_field_from_name)
                       ? g_il2cpp.class_get_field_from_name(sp_cls, "respawnMinSec") : NULL;
      if (f_rmin && g_il2cpp.field_get_offset) {
        size_t o_rmin = g_il2cpp.field_get_offset(f_rmin);
        uintptr_t fn_rd = resolve_method_ptr(acs_img, "", "MobGroupSpawner", "RollDelaySec", 0);
        if (o_rmin > 0 && o_rmin < 1024 && fn_rd) {
          g_spawner_off_rmin = o_rmin;
          g_orig_spawner_roll_delay = (fn_spawner_roll)hook_arm64_trampoline(
              fn_rd, (uintptr_t)hk_spawner_roll_delay);
          if (g_orig_spawner_roll_delay)
            LOGI("il2cpp", "MobGroupSpawner.RollDelaySec hook active (boss=%ds mob=%d%%)",
                 g_nd_mod_rates.boss_respawn_sec, g_nd_mod_rates.mob_respawn_pct);
        }
      }
    }

    if (g_nd_mod_rates.boss_room_no_timeout || g_nd_mod_rates.boss_room_extra_sec > 0) {
      void *br_cls = g_il2cpp.class_from_name(acs_img, "NineD.Dungeon", "BossRoomRuntime");
      void *f_dl = (br_cls && g_il2cpp.class_get_field_from_name)
                     ? g_il2cpp.class_get_field_from_name(br_cls, "_deadline") : NULL;
      if (f_dl && g_il2cpp.field_get_offset) {
        size_t o_dl = g_il2cpp.field_get_offset(f_dl);
        if (o_dl > 0 && o_dl < 1024) {
          g_bossroom_off_deadline = o_dl;
          hook_by_name(acs_img, "NineD.Dungeon", "BossRoomRuntime", "get_SecondsLeft", 0,
                       (void *)hk_boss_room_seconds_left);
          LOGI("il2cpp", "BossRoomRuntime timer hook active (notimeout=%d extra=%ds)",
               g_nd_mod_rates.boss_room_no_timeout, g_nd_mod_rates.boss_room_extra_sec);
        }
      }
    }

    {
      g_fn_mobdb_get = (fn_mobdb_get)resolve_method_ptr(acs_img, "NineD.GameCore", "MobDatabase", "Get", 1);
      void *mr_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "MobRecord");
      void *f_rank = (mr_cls && g_il2cpp.class_get_field_from_name)
                       ? g_il2cpp.class_get_field_from_name(mr_cls, "rank") : NULL;
      if (f_rank && g_il2cpp.field_get_offset)
        g_mobrec_off_rank = g_il2cpp.field_get_offset(f_rank);
      uintptr_t fn_rm = resolve_method_ptr(acs_img, "NineD.Items", "LootRoller", "RollMob", 6);
      if (fn_rm) {
        g_orig_roll_mob = (fn_roll_mob)hook_arm64_trampoline(fn_rm, (uintptr_t)hk_roll_mob);
        if (g_orig_roll_mob)
          LOGI("il2cpp", "LootRoller.RollMob hook active (drop=%d%% gold=%d%% bossDrop=%d%% + pet soul drops)",
               g_nd_mod_rates.drop_rate_pct, g_nd_mod_rates.gold_drop_pct,
               g_nd_mod_rates.boss_drop_pct);
      }
    }

    if (g_nd_mod_rates.weapon_refine_rate_pct != 100 ||
        g_nd_mod_rates.refine_no_break || g_nd_mod_rates.refine_no_downgrade) {
      hook_by_name(acs_img, "NineD.Items", "RefineSystem", "WithBonus", 2, (void *)hk_refine_with_bonus);
      uintptr_t fn_cr = resolve_method_ptr(acs_img, "NineD.Items", "ClothRefine", "Roll", 4);
      if (fn_cr)
        g_orig_cloth_roll = (fn_cloth_roll)hook_arm64_trampoline(fn_cr, (uintptr_t)hk_cloth_roll);
    }

    if (g_nd_mod_rates.no_elixir_tox) {
      void *cs_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "CharacterStats");
      void *f_etox = (cs_cls && g_il2cpp.class_get_field_from_name)
                       ? g_il2cpp.class_get_field_from_name(cs_cls, "elixirTox") : NULL;
      if (f_etox && g_il2cpp.field_get_offset) {
        size_t o_etox = g_il2cpp.field_get_offset(f_etox);
        if (o_etox > 0 && o_etox < 512) g_cs_off_elixir_tox = o_etox;
      }
      int nh = 0;
      if (g_cs_off_elixir_tox > 0)
        nh += hook_by_name(acs_img, "NineD.Items", "ElixirUse", "Decay", 1, (void *)hk_elixir_decay_zero);
      nh += hook_by_name(acs_img, "NineD.Items", "ElixirUse", "ToxicityShown", 1, (void *)hk_ret_i32_0);
      LOGI("il2cpp", "No-elixir-tox active (hooks=%d/2 toxOff=%zu, Stage preserved)",
           nh, g_cs_off_elixir_tox);
    }

    {
      g_fn_state_move_pct = (fn_state_i32)resolve_method_ptr(
          acs_img, "NineD.GameCore", "StateSystem", "get_MoveSpeedTotalPct", 0);
      g_fn_state_is_mob = (fn_state_u8)resolve_method_ptr(
          acs_img, "NineD.GameCore", "StateSystem", "get_IsMob", 0);
      if (g_fn_state_move_pct)
        hook_by_name(acs_img, "NineD.GameCore", "StateSystem", "get_MoveSpeedFactor", 0,
                     (void *)hk_state_move_speed_factor);
    }

    {
      void *ls_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "LootSystem");
      void *f_ap = (ls_cls && g_il2cpp.class_get_field_from_name)
                     ? g_il2cpp.class_get_field_from_name(ls_cls, "autoPickup") : NULL;
      if (f_ap && g_il2cpp.field_get_offset) {
        size_t o_ap = g_il2cpp.field_get_offset(f_ap);
        if (o_ap > 0 && o_ap < 512) g_ls_off_auto = o_ap;
      }
      uintptr_t fn_hd = resolve_method_ptr(acs_img, "NineD.Items", "LootSystem", "HandleDeath", 2);
      if (fn_hd) {
        g_orig_ls_handle_death = (fn_ls_handle_death)hook_arm64_trampoline(
            fn_hd, (uintptr_t)hk_ls_handle_death);
        LOGI("il2cpp", "LootSystem.HandleDeath hook active (%p, autoPickup=%d)",
             (void *)g_orig_ls_handle_death, g_nd_mod_rates.auto_pickup);
      }
    }

    /* v1.0.1 Fixes: Combat Audio, Char Select VFX, Stance Transition & Offline NPC Shop */
    {
      void *audio_img = find_image_by_name(domain, "UnityEngine.AudioModule.dll");
      void *anim_img  = find_image_by_name(domain, "UnityEngine.AnimationModule.dll");

      /* 3A. Combat Audio */
      int audio_h = 0;
      void *ca_cls = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "CombatAudio");
      void *f_caf  = (ca_cls && g_il2cpp.class_get_field_from_name)
                       ? g_il2cpp.class_get_field_from_name(ca_cls, "female") : NULL;
      if (f_caf && g_il2cpp.field_get_offset)
        g_ca_off_female = g_il2cpp.field_get_offset(f_caf);
      g_fn_wm_set_of          = (fn_wm_set_of)resolve_method_ptr(acs_img, "NineD.Player", "WeaponMotion", "SetOf", 1);
      g_fn_sa_load_audio      = (fn_sa_load_audio)resolve_method_ptr(acs_img, "NineD.Skills", "SkillAssets", "LoadAudio", 1);
      g_fn_gs_eff_vol         = (fn_gs_f_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "get_EffectVolume", 0);
      g_fn_gs_host            = (fn_gs_host)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "Host", 0);
      g_fn_go_add_comp        = (fn_go_add_comp_type)resolve_method_ptr_param_substr(core_img, "UnityEngine", "GameObject", "AddComponent", 1, 0, "Type");
      g_fn_go_set_active      = (fn_as_set_bool)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "SetActive", 1);
      g_fn_beh_set_enabled    = (fn_as_set_bool)resolve_method_ptr(core_img, "UnityEngine", "Behaviour", "set_enabled", 1);
      g_fn_beh_active_enabled = (fn_beh_get_bool)resolve_method_ptr(core_img, "UnityEngine", "Behaviour", "get_isActiveAndEnabled", 0);
      g_fn_cam_get_main       = (fn_cam_get_main)resolve_method_ptr(core_img, "UnityEngine", "Camera", "get_main", 0);
      if (audio_img) {
        void *as_cls = g_il2cpp.class_from_name(audio_img, "UnityEngine", "AudioSource");
        if (as_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
          void *as_ty = g_il2cpp.class_get_type(as_cls);
          if (as_ty) g_as_type_obj = g_il2cpp.type_get_object(as_ty);
        }
        g_fn_as_play_oneshot    = (fn_as_play_oneshot)resolve_method_ptr(audio_img, "UnityEngine", "AudioSource", "PlayOneShot", 2);
        g_fn_as_set_play_awake  = (fn_as_set_bool)resolve_method_ptr(audio_img, "UnityEngine", "AudioSource", "set_playOnAwake", 1);
        g_fn_as_set_spatial     = (fn_as_set_f32)resolve_method_ptr(audio_img, "UnityEngine", "AudioSource", "set_spatialBlend", 1);
        g_fn_as_set_volume      = (fn_as_set_f32)resolve_method_ptr(audio_img, "UnityEngine", "AudioSource", "set_volume", 1);
      }

      uintptr_t fn_ca_dmg = resolve_method_ptr(acs_img, "NineD.Skills", "CombatAudio", "OnDamage", 3);
      if (fn_ca_dmg) {
        g_orig_ca_on_damage = (fn_ca_on_damage)hook_arm64_trampoline(fn_ca_dmg, (uintptr_t)hk_combat_audio_on_damage);
        if (g_orig_ca_on_damage) audio_h++;
      }
      uintptr_t fn_cp_ws = resolve_method_ptr(acs_img, "NineD.GameCore", "ClassPoints", "WeaponSound", 1);
      if (fn_cp_ws) {
        g_orig_cp_wpn_sound = (fn_cp_wpn_sound)hook_arm64_trampoline(fn_cp_ws, (uintptr_t)hk_cp_weapon_sound);
        if (g_orig_cp_wpn_sound) audio_h++;
      }
      uintptr_t fn_ca_pl = resolve_method_ptr(acs_img, "NineD.Skills", "CombatAudio", "Play", 3);
      if (fn_ca_pl) {
        g_orig_ca_play = (fn_ca_play)hook_arm64_trampoline(fn_ca_pl, (uintptr_t)hk_combat_audio_play);
        if (g_orig_ca_play) audio_h++;
      }

      void *sr_cls_aud = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "SkillRuntime");
      if (sr_cls_aud && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        f = g_il2cpp.class_get_field_from_name(sr_cls_aud, "<BasicTarget>k__BackingField");
        if (f) g_sr_off_basic_target = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(sr_cls_aud, "<BasicSwinging>k__BackingField");
        if (f) g_sr_off_basic_swing  = g_il2cpp.field_get_offset(f);
      }
      g_fn_ah_get_local   = (fn_ah_get_local)resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "get_Local", 0);
      g_fn_ah_get_running = (fn_ah_get_running)resolve_method_ptr(acs_img, "NineD.Player", "AutoHunt", "get_Running", 0);
      uintptr_t fn_sr_ps  = resolve_method_ptr(acs_img, "NineD.Skills", "SkillRuntime", "PlaySound", 1);
      if (fn_sr_ps) {
        g_orig_sr_play_sound = (fn_sr_play_sound)hook_arm64_trampoline(fn_sr_ps, (uintptr_t)hk_sr_play_sound);
        if (g_orig_sr_play_sound) audio_h++;
      }

      /* 3B. Char Select Full VFX */
      int vfx_h = 0;
      g_fn_go_get_tr_fe       = (fn_p_p)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "get_transform", 0);
      g_fn_cloth_refine_spawn = (fn_cloth_refine_spawn)resolve_method_ptr(acs_img, "NineD.Items", "ClothRefineFx", "Spawn", 5);
      g_fn_setbonus_aura      = (fn_setbonus_aura)resolve_method_ptr(acs_img, "NineD.Items", "SetBonus", "AuraEffect", 2);
      g_fn_charfx_spawnv4     = (fn_charfx_spawnv4)resolve_method_ptr(acs_img, "NineD.Skills", "CharacterFx", "SpawnV4", 4);
      g_eq_cls                = g_il2cpp.class_from_name(acs_img, "NineD.Items", "Equipment");
      g_bi_cls                = g_il2cpp.class_from_name(acs_img, "NineD.Items", "BagItem");
      g_fn_eq_ctor            = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Items", "Equipment", ".ctor", 0);
      g_fn_eq_place           = (fn_eq_place)resolve_method_ptr(acs_img, "NineD.Items", "Equipment", "Place", 2);
      g_fn_bi_ctor            = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Items", "BagItem", ".ctor", 0);

      void *cr_cls = g_il2cpp.class_from_name(acs_img, "NineD.FrontEnd", "CharacterRecord");
      void *fe_cls = g_il2cpp.class_from_name(acs_img, "NineD.FrontEnd", "FrontEndFlow");
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        if (cr_cls) {
          f = g_il2cpp.class_get_field_from_name(cr_cls, "name");         if (f) g_cr_off_name          = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cr_cls, "female");       if (f) g_cr_off_female        = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cr_cls, "weaponId");     if (f) g_cr_off_weapon_id     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(cr_cls, "weaponRefine"); if (f) g_cr_off_weapon_refine = g_il2cpp.field_get_offset(f);
        }
        if (fe_cls) {
          f = g_il2cpp.class_get_field_from_name(fe_cls, "_selModels");   if (f) g_fe_off_sel_models    = g_il2cpp.field_get_offset(f);
        }
        if (g_bi_cls) {
          f = g_il2cpp.class_get_field_from_name(g_bi_cls, "qty");        if (f) g_bi_off_qty_fe        = g_il2cpp.field_get_offset(f);
        }
      }
      uintptr_t fn_fe_bsm = resolve_method_ptr(acs_img, "NineD.FrontEnd", "FrontEndFlow", "BuildSlotModel", 2);
      if (fn_fe_bsm) {
        g_orig_fe_build_slot_model = (fn_fe_build_slot)hook_arm64_trampoline(fn_fe_bsm, (uintptr_t)hk_fe_build_slot_model);
        if (g_orig_fe_build_slot_model) vfx_h++;
      }

      /* 3C. Peace <-> Battle Stance Transition */
      int stance_h = 0;
      g_fn_pbm_clip      = (fn_pbm_clip)resolve_method_ptr(acs_img, "NineD.Player", "PlayerBattleMode", "Clip", 1);
      g_fn_pbm_play_then = (fn_pbm_play_then)resolve_method_ptr(acs_img, "NineD.Player", "PlayerBattleMode", "PlayThen", 4);
      g_fn_profile_clan  = (fn_i32_0)resolve_method_ptr(acs_img, "NineD.Interact", "PlayerProfile", "get_Clan", 0);
      g_fn_mb_start_coro = (fn_mb_start_coro)resolve_method_ptr_param_substr(
          core_img, "UnityEngine", "MonoBehaviour", "StartCoroutine", 1, 0, "IEnumerator");
      if (anim_img)
        g_fn_anim_crossfade_sf = (fn_anim_crossfade_sf)resolve_method_ptr_param_substr(
            anim_img, "UnityEngine", "Animator", "CrossFadeInFixedTime", 2, 0, "String");
      void *pbm_cls = g_il2cpp.class_from_name(acs_img, "NineD.Player", "PlayerBattleMode");
      void *sr_cls2 = g_il2cpp.class_from_name(acs_img, "NineD.Skills", "SkillRuntime");
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        if (pbm_cls) {
          f = g_il2cpp.class_get_field_from_name(pbm_cls, "_skills");        if (f) g_pbm_off_skills      = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(pbm_cls, "_drawCo");        if (f) g_pbm_off_draw_co     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(pbm_cls, "_appliedSet");    if (f) g_pbm_off_applied_set = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(pbm_cls, "_appliedGender"); if (f) g_pbm_off_applied_gen = g_il2cpp.field_get_offset(f);
        }
        if (sr_cls2) {
          f = g_il2cpp.class_get_field_from_name(sr_cls2, "animator");       if (f) g_sr_off_animator     = g_il2cpp.field_get_offset(f);
        }
      }
      uintptr_t fn_pbm_ac = resolve_method_ptr(acs_img, "NineD.Player", "PlayerBattleMode", "ApplyClips", 2);
      if (fn_pbm_ac) {
        g_orig_pbm_apply_clips = (fn_pbm_apply_clips)hook_arm64_trampoline(fn_pbm_ac, (uintptr_t)hk_pbm_apply_clips);
        if (g_orig_pbm_apply_clips) stance_h++;
      }

      /* 3D. Offline NPC Shop Buy & Sell + 3E. Offline Clan Donation */
      int npc_h = 0;
      g_fn_npc_svc_buy         = (fn_npc_svc_buy)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "Buy", 4);
      g_fn_npc_svc_sell        = (fn_npc_svc_sell)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "Sell", 3);
      g_fn_npc_svc_donate      = (fn_npc_svc_donate)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "Donate", 2);
      g_fn_npc_svc_donate_item = (fn_npc_svc_donate_item)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "DonateItem", 3);
      g_fn_npc_get_contrib     = (fn_npc_get_contrib)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "get_Contribution", 0);
      g_fn_ndw_msg         = (fn_msg_str)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "Msg", 1);
      g_fn_ndw_refresh     = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "Refresh", 0);
      g_fn_gs_error        = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "Error", 0);
      g_fn_gs_money_pay    = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "MoneyPay", 0);
      g_fn_gs_money_reward = (fn_v_0)resolve_method_ptr(acs_img, "NineD.Audio", "GameSounds", "MoneyQuestReward", 0);
      void *ndw_cls = g_il2cpp.class_from_name(acs_img, "NineD.Npc", "NpcDialogWindow");
      if (ndw_cls && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        f = g_il2cpp.class_get_field_from_name(ndw_cls, "_player");   if (f) g_ndw_off_player    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls, "_shopType"); if (f) g_ndw_off_shop_type = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls, "_donSlot");  if (f) g_ndw_off_don_slot  = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls, "_donCount"); if (f) g_ndw_off_don_count = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls, "_donGold");  if (f) g_ndw_off_don_gold  = g_il2cpp.field_get_offset(f);
      }
      if (g_fn_npc_svc_buy)
        npc_h += hook_by_name(acs_img, "NineD.Npc", "NpcDialogWindow", "DoBuy", 2, (void *)hk_npc_do_buy);
      if (g_fn_npc_svc_sell)
        npc_h += hook_by_name(acs_img, "NineD.Npc", "NpcDialogWindow", "DoSell", 2, (void *)hk_npc_do_sell);
      {
        uintptr_t fn_ot = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "OpenTrade", 3);
        if (fn_ot) {
          g_orig_npc_open_trade = (fn_npc_open_trade)hook_arm64_trampoline(fn_ot, (uintptr_t)hk_npc_open_trade);
          if (g_orig_npc_open_trade) npc_h++;
        }
      }
      if (ndw_cls && g_fn_npc_svc_donate && g_fn_npc_svc_donate_item &&
          g_il2cpp.class_get_nested_types && g_il2cpp.class_get_method_from_name) {
        void *iter = NULL, *nc = NULL;
        while ((nc = g_il2cpp.class_get_nested_types(ndw_cls, &iter)) != NULL) {
          void *mi_don = g_il2cpp.class_get_method_from_name(nc, "<DrawDonate>b__2", 0);
          if (!mi_don) continue;
          uintptr_t fn_don = *(uintptr_t *)mi_don;
          if (fn_don && g_il2cpp_base && g_il2cpp_size &&
              fn_don >= g_il2cpp_base && fn_don + 16 <= g_il2cpp_base + g_il2cpp_size) {
            if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
              void *ft = g_il2cpp.class_get_field_from_name(nc, "<>4__this");
              if (ft) g_dc36_off_this = g_il2cpp.field_get_offset(ft);
            }
            g_orig_npc_donate_submit = (fn_v_p)hook_arm64_trampoline(fn_don, (uintptr_t)hk_npc_donate_submit);
            if (g_orig_npc_donate_submit) npc_h++;
            break;
          }
        }
      }

      /* 3F. Skill Teach UX, Autosave & DrawSkillTeach Overlays */
      {
        int skill_h = 0;
        g_fn_realm_text     = (fn_str_i32)resolve_method_ptr(acs_img, "NineD.UI9D", "Realm", "Text", 1);
        g_fn_tf_child_count = (fn_tf_child_count)resolve_method_ptr(core_img, "UnityEngine", "Transform", "get_childCount", 0);
        g_fn_tf_get_child   = (fn_tf_get_child)resolve_method_ptr(core_img, "UnityEngine", "Transform", "GetChild", 1);

        void *oui_cls = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "OriginalUi");
        if (oui_cls && g_il2cpp.class_get_methods && g_il2cpp.method_get_name &&
            g_il2cpp.method_get_param_count) {
          void *it = NULL, *m = NULL;
          while ((m = g_il2cpp.class_get_methods(oui_cls, &it)) != NULL) {
            const char *mn = g_il2cpp.method_get_name(m);
            if (!mn || strcmp(mn, "Text") != 0) continue;
            if ((int)g_il2cpp.method_get_param_count(m) != 12) continue;
            uintptr_t fn = *(uintptr_t *)m;
            if (fn && g_il2cpp_base && g_il2cpp_size &&
                fn >= g_il2cpp_base && fn + 16 <= g_il2cpp_base + g_il2cpp_size) {
              g_fn_orig_ui_text12 = (fn_orig_ui_text12)fn;
              break;
            }
          }
        }

        const char *gd_ns[4] = { "NineD.GameCore", "NineD", "", "NineD.Skills" };
        for (int k = 0; k < 4 && !g_fn_gamedata_get_skill; k++) {
          void *gd_cls = g_il2cpp.class_from_name(acs_img, gd_ns[k], "GameData");
          if (gd_cls) {
            uintptr_t fn_gs = resolve_method_ptr(acs_img, gd_ns[k], "GameData", "GetSkill", 1);
            if (fn_gs) g_fn_gamedata_get_skill = (fn_gamedata_get_skill)fn_gs;
            void *sd_cls = g_il2cpp.class_from_name(acs_img, gd_ns[k], "SkillDef");
            if (sd_cls && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
              void *fu = g_il2cpp.class_get_field_from_name(sd_cls, "usage");
              if (fu) g_sd_off_usage = g_il2cpp.field_get_offset(fu);
            }
          }
        }

        if (ndw_cls && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
          void *f;
          f = g_il2cpp.class_get_field_from_name(ndw_cls, "_skill");     if (f) g_ndw_off_skill      = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(ndw_cls, "_skillList"); if (f) g_ndw_off_skill_list = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(ndw_cls, "_skills");    if (f) g_ndw_off_skills     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(ndw_cls, "_skillTop");  if (f) g_ndw_off_skill_top  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(ndw_cls, "_skillSel");  if (f) g_ndw_off_skill_sel  = g_il2cpp.field_get_offset(f);
        }

        uintptr_t fn_ls = resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "LearnSkill", 3);
        if (fn_ls) {
          g_orig_npc_learn_skill = (fn_npc_learn_skill)hook_arm64_trampoline(fn_ls, (uintptr_t)hk_npc_learn_skill);
          if (g_orig_npc_learn_skill) skill_h++;
        }
        uintptr_t fn_st = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "StatusText", 3);
        if (fn_st) {
          g_orig_ndw_status_text = (fn_ndw_status_text)hook_arm64_trampoline(fn_st, (uintptr_t)hk_ndw_status_text);
          if (g_orig_ndw_status_text) skill_h++;
        }
        uintptr_t fn_tr = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "TeachRefusal", 1);
        if (fn_tr) {
          g_orig_ndw_teach_refusal = (fn_ndw_teach_refusal)hook_arm64_trampoline(fn_tr, (uintptr_t)hk_ndw_teach_refusal);
          if (g_orig_ndw_teach_refusal) skill_h++;
        }
        uintptr_t fn_dst = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "DrawSkillTeach", 0);
        if (fn_dst) {
          g_orig_ndw_draw_skill_teach = (fn_v_p)hook_arm64_trampoline(fn_dst, (uintptr_t)hk_ndw_draw_skill_teach);
          if (g_orig_ndw_draw_skill_teach) skill_h++;
        }
        LOGI("il2cpp", "SkillTeach UI/UX hooks active (%d/4): txt12=%p realm=%p gsk=%p(u=%zu)",
             skill_h, (void *)g_fn_orig_ui_text12, (void *)g_fn_realm_text,
             (void *)g_fn_gamedata_get_skill, g_sd_off_usage);
      }

      LOGI("il2cpp", "v1.0.1 fixes active: audio(%d/4 fem=%zu 2d=%p addc=%p asTy=%p srPs=%p) char_vfx(%d/1 cloth=%p aura=%p) stance(%d/1 cf=%p) npc_shop(%d/3)",
           audio_h, g_ca_off_female, (void *)g_fn_as_play_oneshot,
           (void *)g_fn_go_add_comp, g_as_type_obj, (void *)g_orig_sr_play_sound,
           vfx_h, (void *)g_fn_cloth_refine_spawn, (void *)g_fn_setbonus_aura,
           stance_h, (void *)g_fn_anim_crossfade_sf, npc_h);

      /* v1.0.2 Fixes: BuffBar Y shift, Durability heal/rate, Strict Bag open, Minimap NPC icons */
      int v102_h = 0;

      /* 4. HudBuffBar.Build Y offset */
      uintptr_t fn_buff_build = resolve_method_ptr(acs_img, "NineD.UI", "HudBuffBar", "Build", 4);
      if (fn_buff_build) {
        g_orig_hud_buffbar_build = (fn_hud_buffbar_build)hook_arm64_trampoline(
            fn_buff_build, (uintptr_t)hk_hud_buffbar_build);
        if (g_orig_hud_buffbar_build) v102_h++;
      }

      /* 5. Durability heal legacy durMax==100 */
      void *bi_cls2 = g_il2cpp.class_from_name(acs_img, "NineD.Items", "BagItem");
      if (bi_cls2 && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        f = g_il2cpp.class_get_field_from_name(bi_cls2, "durCur"); if (f) g_bi_off_dur_cur = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(bi_cls2, "durMax"); if (f) g_bi_off_dur_max = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(bi_cls2, "qty");    if (f) g_bi_off_qty     = g_il2cpp.field_get_offset(f);
      }
      g_fn_er_get_item = (fn_er_get_item)resolve_method_ptr(acs_img, "NineD.Items", "EquipRules", "Get", 1);
      uintptr_t fn_er_ed = resolve_method_ptr(acs_img, "NineD.Items", "EquipRules", "EnsureDur", 1);
      if (fn_er_ed) {
        g_orig_er_ensure_dur = (fn_er_ensure_dur)hook_arm64_trampoline(fn_er_ed, (uintptr_t)hk_equip_ensure_dur);
        if (g_orig_er_ensure_dur) v102_h++;
      }

      /* 2. Strict bag open + full-bag notice */
      void *pi_cls2  = g_il2cpp.class_from_name(acs_img, "NineD.Items", "PlayerItems");
      void *eq_cls2  = g_il2cpp.class_from_name(acs_img, "NineD.Items", "Equipment");
      void *inv_cls2 = g_il2cpp.class_from_name(acs_img, "NineD.Items", "Inventory");
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        if (pi_cls2)  {
          f = g_il2cpp.class_get_field_from_name(pi_cls2, "<Bag>k__BackingField");  if (f) g_pi_off_bag  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(pi_cls2, "<Worn>k__BackingField"); if (f) g_pi_off_worn = g_il2cpp.field_get_offset(f);
        }
        if (eq_cls2)  { f = g_il2cpp.class_get_field_from_name(eq_cls2, "Slots"); if (f) g_eq_off_slots = g_il2cpp.field_get_offset(f); }
        if (inv_cls2) { f = g_il2cpp.class_get_field_from_name(inv_cls2, "IsOpen"); if (f) g_inv_off_isopen = g_il2cpp.field_get_offset(f); }
      }
      int bco_ok = 0, fe_ok = 0, fc_ok = 0;
      uintptr_t fn_bco = resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "BagCellOpen", 1);
      if (fn_bco) {
        hook_arm64(fn_bco, (uintptr_t)hk_pi_bag_cell_open);
        bco_ok = 1;
        v102_h++;
      }
      uintptr_t fn_fe = resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "FirstEmpty", 0);
      if (fn_fe) {
        hook_arm64(fn_fe, (uintptr_t)hk_inv_first_empty);
        fe_ok = 1;
        v102_h++;
      }
      uintptr_t fn_fc = resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "FreeCells", 0);
      if (fn_fc) {
        hook_arm64(fn_fc, (uintptr_t)hk_inv_free_cells);
        fc_ok = 1;
        v102_h++;
      }
      uintptr_t fn_pui = resolve_method_ptr(acs_img, "NineD.Items", "PlayerItems", "PickUpItem", 5);
      if (fn_pui) {
        g_orig_pi_pickup_item = (fn_pi_pickup_item)hook_arm64_trampoline(fn_pui, (uintptr_t)hk_pi_pickup_item);
        if (g_orig_pi_pickup_item) v102_h++;
      }

      /* 1. Minimap & Expanded Big Map NPC Icons */
      g_go_cls    = g_il2cpp.class_from_name(core_img, "UnityEngine", "GameObject");
      g_tex2d_cls = g_il2cpp.class_from_name(core_img, "UnityEngine", "Texture2D");
      if (ui_img && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        void *ri_cls = g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "RawImage");
        if (ri_cls) {
          void *ri_ty = g_il2cpp.class_get_type(ri_cls);
          if (ri_ty)
            g_rawimg_type_obj = g_il2cpp.type_get_object(ri_ty);
        }
        g_fn_ri_get_tex     = (fn_ri_get_tex)resolve_method_ptr(ui_img, "UnityEngine.UI", "RawImage", "get_texture", 0);
        g_fn_ri_set_tex     = (fn_ri_set_tex)resolve_method_ptr(ui_img, "UnityEngine.UI", "RawImage", "set_texture", 1);
        g_fn_ri_get_uvrect  = (fn_ri_get_uvrect)resolve_method_ptr(ui_img, "UnityEngine.UI", "RawImage", "get_uvRect", 0);
        g_fn_gr_set_raycast = (fn_gr_set_raycast)resolve_method_ptr(ui_img, "UnityEngine.UI", "Graphic", "set_raycastTarget", 1);
        g_fn_gr_get_rt      = (fn_gr_get_rt)resolve_method_ptr(ui_img, "UnityEngine.UI", "Graphic", "get_rectTransform", 0);
      }
      g_fn_go_ctor_str    = (fn_go_ctor_str)resolve_method_ptr_param_substr(core_img, "UnityEngine", "GameObject", ".ctor", 1, 0, "String");
      g_fn_go_set_active2 = (fn_go_set_active_bool)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "SetActive", 1);
      g_fn_go_active_hier = (fn_go_get_bool)resolve_method_ptr(core_img, "UnityEngine", "GameObject", "get_activeInHierarchy", 0);
      if (!g_fn_comp_get_go)
        g_fn_comp_get_go  = (fn_comp_get_go)resolve_method_ptr(core_img, "UnityEngine", "Component", "get_gameObject", 0);
      g_fn_comp_get_tf    = (fn_comp_get_obj)resolve_method_ptr(core_img, "UnityEngine", "Component", "get_transform", 0);
      g_fn_tf_get_pos     = (fn_tf_get_pos)resolve_method_ptr(core_img, "UnityEngine", "Transform", "get_position", 0);
      g_fn_tf_set_parent  = (fn_tf_set_parent)resolve_method_ptr(core_img, "UnityEngine", "Transform", "SetParent", 2);
      g_fn_tf_set_sib     = (fn_tf_set_sib)resolve_method_ptr(core_img, "UnityEngine", "Transform", "SetSiblingIndex", 1);
      g_fn_rt_set_amin    = (fn_rt_set_v2)resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_anchorMin", 1);
      g_fn_rt_set_amax    = (fn_rt_set_v2)resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_anchorMax", 1);
      g_fn_rt_set_pivot   = (fn_rt_set_v2)resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_pivot", 1);
      g_fn_rt_set_apos    = (fn_rt_set_v2)resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_anchoredPosition", 1);
      g_fn_rt_set_size    = (fn_rt_set_v2)resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "set_sizeDelta", 1);
      g_fn_tex_ctor2 = (fn_tex_ctor2)resolve_method_ptr(core_img, "UnityEngine", "Texture2D", ".ctor", 2);
      if (g_tex2d_cls && g_il2cpp.class_get_methods && g_il2cpp.method_get_name &&
          g_il2cpp.method_get_param_count && g_il2cpp.method_get_param && g_il2cpp.type_get_name) {
        void *it = NULL, *m = NULL;
        while ((m = g_il2cpp.class_get_methods(g_tex2d_cls, &it)) != NULL) {
          const char *mn = g_il2cpp.method_get_name(m);
          if (!mn || strcmp(mn, ".ctor") != 0 || (int)g_il2cpp.method_get_param_count(m) != 4) continue;
          void *p2 = g_il2cpp.method_get_param(m, 2);
          void *p3 = g_il2cpp.method_get_param(m, 3);
          const char *t2 = p2 ? g_il2cpp.type_get_name(p2) : NULL;
          const char *t3 = p3 ? g_il2cpp.type_get_name(p3) : NULL;
          if (t2 && t3 && strstr(t2, "TextureFormat") && strstr(t3, "Boolean")) {
            uintptr_t fn = *(uintptr_t *)m;
            if (fn && g_il2cpp_base && g_il2cpp_size &&
                fn >= g_il2cpp_base && fn + 16 <= g_il2cpp_base + g_il2cpp_size) {
              g_fn_tex_ctor4 = (fn_tex_ctor4)fn;
              break;
            }
          }
        }
      }
      g_fn_tex_set_pixel     = (fn_tex_set_pixel)resolve_method_ptr(core_img, "UnityEngine", "Texture2D", "SetPixel", 3);
      g_fn_tex_apply0        = (fn_tex_apply0)resolve_method_ptr(core_img, "UnityEngine", "Texture2D", "Apply", 0);
      g_fn_tex_apply2        = (fn_tex_apply2)resolve_method_ptr(core_img, "UnityEngine", "Texture2D", "Apply", 2);
      g_fn_tex_set_filter    = (fn_tex_set_filter)resolve_method_ptr(core_img, "UnityEngine", "Texture", "set_filterMode", 1);
      g_fn_tex_set_wrap      = (fn_tex_set_wrap)resolve_method_ptr(core_img, "UnityEngine", "Texture", "set_wrapMode", 1);
      g_fn_obj_dont_destroy  = (fn_obj_dont_destroy)resolve_method_ptr(core_img, "UnityEngine", "Object", "DontDestroyOnLoad", 1);
      g_fn_obj_set_hideflags = (fn_obj_set_hideflags)resolve_method_ptr(core_img, "UnityEngine", "Object", "set_hideFlags", 1);
      g_fn_obj_destroy       = (fn_obj_destroy)resolve_method_ptr(core_img, "UnityEngine", "Object", "Destroy", 1);

      g_npc_role_db_cls = g_il2cpp.class_from_name(acs_img, "NineD.Npc", "NpcRoleDatabase");
      g_fn_npc_db_get   = (fn_npc_db_get)resolve_method_ptr(acs_img, "NineD.Npc", "NpcRoleDatabase", "Get", 1);
      g_fn_mh_mini_uv   = (fn_mh_mini_uv)resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "MiniUV", 3);

      /* Live field-boss minimap sync bindings */
      g_fn_obj_find_by_type3 = (fn_obj_find_by_type3)resolve_method_ptr(core_img, "UnityEngine", "Object", "FindObjectsByType", 3);
      g_fn_mobdb_get         = (fn_mobdb_get)resolve_method_ptr(acs_img, "NineD.GameCore", "MobDatabase", "Get", 1);
      g_fn_mob_is_dead       = (fn_mob_is_dead)resolve_method_ptr(acs_img, "", "MobAI", "get_IsDead", 0);
      g_fn_zs_get_i          = (fn_zs_get_i)resolve_method_ptr(acs_img, "NineD.Service", "ZoneSession", "get_I", 0);
      g_orig_ui_cls          = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "OriginalUi");
      g_fn_orig_ui_sprite5   = (fn_origui_sprite5)resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Sprite", 5);
      if (ui_img) {
        void *img_cls = g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "Image");
        if (img_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
          void *it = g_il2cpp.class_get_type(img_cls);
          if (it) g_img_type_obj = g_il2cpp.type_get_object(it);
        }
        g_fn_img_set_sprite = (fn_img_set_sprite)resolve_method_ptr(ui_img, "UnityEngine.UI", "Image", "set_sprite", 1);
        g_fn_img_get_sprite = (fn_img_get_sprite)resolve_method_ptr(ui_img, "UnityEngine.UI", "Image", "get_sprite", 0);
      }
      g_zs_cls               = g_il2cpp.class_from_name(acs_img, "NineD.Service", "ZoneSession");
      g_boss_mark_cls        = g_il2cpp.class_from_name(acs_img, "NineD.Protocol", "BossMark");
      void *mobai_cls        = g_il2cpp.class_from_name(acs_img, "", "MobAI");
      void *mgs_cls          = g_il2cpp.class_from_name(acs_img, "", "MobGroupSpawner");
      void *mobrec_cls       = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "MobRecord");
      if (mobai_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        void *mt = g_il2cpp.class_get_type(mobai_cls);
        if (mt) g_mobai_type_obj = g_il2cpp.type_get_object(mt);
      }
      if (mgs_cls && g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        void *gt = g_il2cpp.class_get_type(mgs_cls);
        if (gt) g_mgs_type_obj = g_il2cpp.type_get_object(gt);
      }
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        if (g_zs_cls) {
          g_zs_fld_map_bosses      = g_il2cpp.class_get_field_from_name(g_zs_cls, "MapBosses");
          g_zs_fld_map_bosses_zone = g_il2cpp.class_get_field_from_name(g_zs_cls, "MapBossesZone");
          f = g_il2cpp.class_get_field_from_name(g_zs_cls, "_zone");
          if (f) g_zs_off_zone = g_il2cpp.field_get_offset(f);
        }
        if (mobai_cls) {
          f = g_il2cpp.class_get_field_from_name(mobai_cls, "monsterId"); if (f) g_mob_off_mid     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobai_cls, "hp");        if (f) g_mob_off_hp      = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobai_cls, "_rec");      if (f) g_mob_off_rec     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobai_cls, "_spawner");  if (f) g_mob_off_spawner = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobai_cls, "state");     if (f) g_mob_off_state   = g_il2cpp.field_get_offset(f);
        }
        if (mgs_cls) {
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "monsterId");   if (f) g_mgs_off_mid     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "aliveCount");  if (f) g_mgs_off_alive   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "points");      if (f) g_mgs_off_points  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "members");     if (f) g_mgs_off_members = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "prototype");   if (f) g_mgs_off_proto   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "_hidden");       if (f) g_mgs_off_hidden   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mgs_cls, "respawnMinSec"); if (f) g_mgs_off_rmin     = g_il2cpp.field_get_offset(f);
        }
        if (mobrec_cls) {
          f = g_il2cpp.class_get_field_from_name(mobrec_cls, "rank");          if (f) g_mobrec_off_rank  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobrec_cls, "respawnMinSec"); if (f) g_mobrec_off_rmin  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobrec_cls, "hp");            if (f) g_mobrec_off_hp    = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobrec_cls, "level");         if (f) g_mobrec_off_level = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mobrec_cls, "atkMax");        if (f) g_mobrec_off_atk   = g_il2cpp.field_get_offset(f);
        }
      }
      LOGI("il2cpp", "Minimap boss sync init: find3=%p mgs=%p mobai=%p img=%p spr=%p mgsOff=(%zu/%zu/%zu/%zu/%zu) mobSt=%zu rk=%zu",
           (void *)g_fn_obj_find_by_type3, g_mgs_type_obj, g_mobai_type_obj, g_img_type_obj,
           (void *)g_fn_orig_ui_sprite5, g_mgs_off_mid, g_mgs_off_alive, g_mgs_off_points,
           g_mgs_off_members, g_mgs_off_hidden, g_mob_off_state, g_mobrec_off_rank);

      void *mh_cls2 = g_il2cpp.class_from_name(acs_img, "NineD.UI", "MobileHud");
      void *ni_cls2 = g_il2cpp.class_from_name(acs_img, "NineD.Npc", "NpcInteractable");
      if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        if (mh_cls2) {
          f = g_il2cpp.class_get_field_from_name(mh_cls2, "_miniMapRt");    if (f) g_mh_off_mini_rt  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mh_cls2, "_miniRaw");      if (f) g_mh_off_mini_raw = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mh_cls2, "_npcs");         if (f) g_mh_off_npcs     = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(mh_cls2, "_miniExpanded"); if (f) g_mh_off_mini_exp = g_il2cpp.field_get_offset(f);
        }
        if (ni_cls2) {
          f = g_il2cpp.class_get_field_from_name(ni_cls2, "uid");         if (f) g_npc_off_uid   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(ni_cls2, "title");       if (f) g_npc_off_title = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(ni_cls2, "displayName"); if (f) g_npc_off_dname = g_il2cpp.field_get_offset(f);
        }
      }

      uintptr_t fn_qm = resolve_method_ptr(acs_img, "NineD.UI", "MobileHud", "UpdateMinimapQuestMarks", 4);
      if (fn_qm && g_fn_mh_mini_uv && g_fn_ri_get_uvrect && g_fn_go_ctor_str && g_rawimg_type_obj) {
        g_orig_mh_update_qmarks = (fn_mh_update_qmarks)hook_arm64_trampoline(fn_qm, (uintptr_t)hk_mh_update_qmarks);
        if (g_orig_mh_update_qmarks) v102_h++;
      }

      LOGI("il2cpp", "v1.0.2 fixes active (%d/7): buff=%p dur=%p bag=(%d,%d,%d,%p) map=%p uv=%p db=%p",
           v102_h, (void *)g_orig_hud_buffbar_build, (void *)g_orig_er_ensure_dur,
           bco_ok, fe_ok, fc_ok, (void *)g_orig_pi_pickup_item,
           (void *)g_orig_mh_update_qmarks, (void *)g_fn_mh_mini_uv, (void *)g_fn_npc_db_get);
    }

    /* 3G. Missing WeaponAttach/ClassPoints entries (452, 1654..1680) + NPC Heal/Repair SFX */
    {
      int wpn_h = 0, sfx_h = 0;
      if (g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name &&
          g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *wa_cls = g_il2cpp.class_from_name(acs_img, "NineD.Player", "WeaponAttach");
        void *it = NULL, *nc = NULL;
        while (wa_cls && (nc = g_il2cpp.class_get_nested_types(wa_cls, &it)) != NULL) {
          const char *nn = g_il2cpp.class_get_name(nc);
          if (nn && strcmp(nn, "Entry") == 0) { g_wa_entry_cls = nc; break; }
        }
        if (g_wa_entry_cls) {
          void *f;
          f = g_il2cpp.class_get_field_from_name(g_wa_entry_cls, "item_cat");   if (f) g_wa_off_cat  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_wa_entry_cls, "item_id");    if (f) g_wa_off_id   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_wa_entry_cls, "glb");        if (f) g_wa_off_glb  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_wa_entry_cls, "motion_set"); if (f) g_wa_off_mset = g_il2cpp.field_get_offset(f);
        }
        void *cp_cls = g_il2cpp.class_from_name(acs_img, "NineD.GameCore", "ClassPoints");
        it = NULL;
        while (cp_cls && (nc = g_il2cpp.class_get_nested_types(cp_cls, &it)) != NULL) {
          const char *nn = g_il2cpp.class_get_name(nc);
          if (nn && strcmp(nn, "Weapon") == 0) { g_cp_wpn_cls = nc; break; }
        }
        if (g_cp_wpn_cls) {
          void *f;
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "id");   if (f) g_cp_off_id   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "crit"); if (f) g_cp_off_crit = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "acc");  if (f) g_cp_off_acc  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "bal");  if (f) g_cp_off_bal  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "b1");   if (f) g_cp_off_b1   = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "snd");  if (f) g_cp_off_snd  = g_il2cpp.field_get_offset(f);
          f = g_il2cpp.class_get_field_from_name(g_cp_wpn_cls, "wt");   if (f) g_cp_off_wt   = g_il2cpp.field_get_offset(f);
        }
      }
      uintptr_t fn_wal = resolve_method_ptr(acs_img, "NineD.Player", "WeaponAttach", "Lookup", 1);
      if (fn_wal && g_wa_entry_cls) {
        g_orig_wa_lookup = (fn_wpn_lookup)hook_arm64_trampoline(fn_wal, (uintptr_t)hk_wa_lookup);
        if (g_orig_wa_lookup) wpn_h++;
      }
      uintptr_t fn_cpw = resolve_method_ptr(acs_img, "NineD.GameCore", "ClassPoints", "WeaponFields", 1);
      if (fn_cpw && g_cp_wpn_cls) {
        g_orig_cp_weapon_fields = (fn_wpn_lookup)hook_arm64_trampoline(fn_cpw, (uintptr_t)hk_cp_weapon_fields);
        if (g_orig_cp_weapon_fields) wpn_h++;
      }

      g_fn_npc_injury_a = (fn_i32_0)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "get_InjuryA", 0);
      g_fn_npc_injury_b = (fn_i32_0)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "get_InjuryB", 0);
      uintptr_t fn_cure = resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "CureInjuries", 0);
      if (fn_cure) {
        g_orig_npc_cure_injuries = (fn_v_0)hook_arm64_trampoline(fn_cure, (uintptr_t)hk_npc_cure_injuries);
        if (g_orig_npc_cure_injuries) sfx_h++;
      }
      uintptr_t fn_rep = resolve_method_ptr(acs_img, "NineD.Items", "EquipRules", "Repair", 1);
      if (fn_rep) {
        g_orig_er_repair = (fn_v_p)hook_arm64_trampoline(fn_rep, (uintptr_t)hk_equip_repair);
        if (g_orig_er_repair) sfx_h++;
      }
      LOGI("il2cpp", "v1.0.2+ fixes: weapon_fallback=%d/2 (wa=%p cp=%p) npc_sfx=%d/2",
           wpn_h, g_wa_entry_cls, g_cp_wpn_cls, sfx_h);
    }

    /* 3H. NPC Dialog Joy-Con Navigation */
    {
      if (g_il2cpp.class_get_type && g_il2cpp.type_get_object) {
        void *bcls = ui_img ? g_il2cpp.class_from_name(ui_img, "UnityEngine.UI", "Button") : NULL;
        void *ecls = ui_img ? g_il2cpp.class_from_name(ui_img, "UnityEngine.EventSystems", "EventTrigger") : NULL;
        void *rcls = g_il2cpp.class_from_name(core_img, "UnityEngine", "RectTransform");
        g_v3_cls   = g_il2cpp.class_from_name(core_img, "UnityEngine", "Vector3");
        g_ped_cls  = ui_img ? g_il2cpp.class_from_name(ui_img, "UnityEngine.EventSystems", "PointerEventData") : NULL;
        if (bcls) { void *t = g_il2cpp.class_get_type(bcls); if (t) g_btn_type_obj    = g_il2cpp.type_get_object(t); }
        if (ecls) { void *t = g_il2cpp.class_get_type(ecls); if (t) g_evtrig_type_obj = g_il2cpp.type_get_object(t); }
        if (rcls) { void *t = g_il2cpp.class_get_type(rcls); if (t) g_rt_type_obj     = g_il2cpp.type_get_object(t); }
        if (ecls && g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name &&
            g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
          void *it = NULL, *nc = NULL;
          while ((nc = g_il2cpp.class_get_nested_types(ecls, &it)) != NULL) {
            const char *nn = g_il2cpp.class_get_name(nc);
            if (nn && strcmp(nn, "Entry") == 0) {
              void *fe = g_il2cpp.class_get_field_from_name(nc, "eventID");
              if (fe) g_evt_entry_off_id = g_il2cpp.field_get_offset(fe);
              break;
            }
          }
        }
      }
      if (ui_img) {
        g_fn_btn_press           = (fn_v_p)resolve_method_ptr(ui_img, "UnityEngine.UI", "Button", "Press", 0);
        g_fn_sel_interactable    = (fn_u8_p)resolve_method_ptr(ui_img, "UnityEngine.UI", "Selectable", "IsInteractable", 0);
        g_fn_evtrig_exec         = (fn_evtrig_exec)resolve_method_ptr(ui_img, "UnityEngine.EventSystems", "EventTrigger", "Execute", 2);
        g_fn_evtrig_get_triggers = (fn_p_p)resolve_method_ptr(ui_img, "UnityEngine.EventSystems", "EventTrigger", "get_triggers", 0);
        g_fn_evsys_current       = (fn_p_0)resolve_method_ptr(ui_img, "UnityEngine.EventSystems", "EventSystem", "get_current", 0);
        g_fn_ped_ctor1           = (fn_v_pp)resolve_method_ptr(ui_img, "UnityEngine.EventSystems", "PointerEventData", ".ctor", 1);
      }
      g_fn_beh_active_enabled = (fn_u8_p)resolve_method_ptr(core_img, "UnityEngine", "Behaviour", "get_isActiveAndEnabled", 0);
      g_fn_rt_world_corners   = (fn_rt_get_corners)resolve_method_ptr(core_img, "UnityEngine", "RectTransform", "GetWorldCorners", 1);
      g_fn_tf_inv_pt          = (fn_tf_inv_pt)resolve_method_ptr(core_img, "UnityEngine", "Transform", "InverseTransformPoint", 1);
      g_fn_tf_last_sib        = (fn_v_p)resolve_method_ptr(core_img, "UnityEngine", "Transform", "SetAsLastSibling", 0);

      g_fn_ndw_is_open     = (fn_u8_0)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "get_IsOpen", 0);
      g_fn_ndw_close_modal = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "CloseModal", 0);
      g_fn_ndw_back_menu   = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "BackToMenu", 0);
      g_fn_ndw_close       = (fn_v_p)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "Close", 0);
      g_fn_ndw_on_wheel    = (fn_ndw_wheel)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "OnWheel", 1);

      void *ndw_c = g_il2cpp.class_from_name(acs_img, "NineD.Npc", "NpcDialogWindow");
      if (ndw_c && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        f = g_il2cpp.class_get_field_from_name(ndw_c, "_canvas"); if (f) g_ndw_off_canvas = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_c, "_modal");  if (f) g_ndw_off_modal  = g_il2cpp.field_get_offset(f);
        static const char *const k_sub_names[14] = {
          "_trade", "_skill", "_store", "_contract", "_repair", "_refine",
          "_combine", "_donate", "_gamble", "_icomb", "_manorWin", "_nbuff", "_ncoll", "_nres"
        };
        for (int s = 0; s < 14; s++) {
          f = g_il2cpp.class_get_field_from_name(ndw_c, k_sub_names[s]);
          if (f) g_ndw_sub_offs[s] = g_il2cpp.field_get_offset(f);
        }
      }
      uintptr_t fn_lu = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "LateUpdate", 0);
      if (fn_lu && g_ndw_off_canvas && g_fn_btn_press && g_fn_rt_world_corners && g_fn_tf_inv_pt) {
        g_orig_ndw_late_update = (fn_v_pm)hook_arm64_trampoline(fn_lu, (uintptr_t)hk_ndw_late_update);
      }
      LOGI("il2cpp", "NPC Dialog Joy-Con nav active=%d (lu=%p btn=%p trig=%p wc=%p)",
           g_orig_ndw_late_update != NULL, (void *)fn_lu,
           (void *)g_fn_btn_press, (void *)g_fn_evtrig_exec, (void *)g_fn_rt_world_corners);
    }

    /* 3I. Ambient Animal Sound Pacing */
    {
      int env_h = 0;
      void *aud_img = find_image_by_name(domain, "UnityEngine.AudioModule.dll");
      if (aud_img) {
        g_fn_as_set_loop    = (fn_as_set_loop)resolve_method_ptr(aud_img, "UnityEngine", "AudioSource", "set_loop", 1);
        g_fn_as_get_clip    = (fn_as_get_clip)resolve_method_ptr(aud_img, "UnityEngine", "AudioSource", "get_clip", 0);
        g_fn_as_get_playing = (fn_as_get_bool)resolve_method_ptr(aud_img, "UnityEngine", "AudioSource", "get_isPlaying", 0);
        g_fn_clip_get_len   = (fn_clip_get_len)resolve_method_ptr(aud_img, "UnityEngine", "AudioClip", "get_length", 0);
      }
      void *esp_cls = g_il2cpp.class_from_name(acs_img, "NineD.Env", "EnvSoundPoint");
      if (esp_cls && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        f = g_il2cpp.class_get_field_from_name(esp_cls, "loop");           if (f) g_esp_off_loop    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(esp_cls, "restartSeconds"); if (f) g_esp_off_restart = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(esp_cls, "_src");           if (f) g_esp_off_src     = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(esp_cls, "_playing");       if (f) g_esp_off_playing = g_il2cpp.field_get_offset(f);
      }
      uintptr_t fn_esu = resolve_method_ptr(acs_img, "NineD.Env", "EnvSoundPoint", "Update", 0);
      if (fn_esu && g_esp_off_src && g_esp_off_loop && g_esp_off_restart) {
        g_orig_env_sound_upd = (void (*)(void *, void *))hook_arm64_trampoline(fn_esu, (uintptr_t)hk_env_sound_update);
        if (g_orig_env_sound_upd) env_h = 1;
      }
      LOGI("il2cpp", "EnvSoundPoint hook=%d", env_h);
    }

    /* 3J. Far-Camera View Distance + Matching Fog Optimization */
    {
      if (core_img) {
        g_fn_cam_get_far = (fn_cam_get_far)resolve_method_ptr(core_img, "UnityEngine", "Camera", "get_farClipPlane", 0);
        g_fn_cam_set_far = (fn_cam_set_far)resolve_method_ptr(core_img, "UnityEngine", "Camera", "set_farClipPlane", 1);
      }
      void *ee_cls = g_il2cpp.class_from_name(acs_img, "NineD.Env", "EngineEnvironment");
      if (ee_cls && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
        void *f;
        f = g_il2cpp.class_get_field_from_name(ee_cls, "fogEnabled"); if (f) g_env_off_fog_en    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ee_cls, "fogStart");   if (f) g_env_off_fog_start = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ee_cls, "fogEnd");     if (f) g_env_off_fog_end   = g_il2cpp.field_get_offset(f);
      }
      uintptr_t fn_zaf = resolve_method_ptr(acs_img, "NineD.Env", "ZoneSettings", "ApplyFar", 0);
      uintptr_t fn_dkf = resolve_method_ptr(acs_img, "NineD.Env", "EngineEnvironment", "DriveFromKeyframes", 0);
      uintptr_t fn_eap = resolve_method_ptr(acs_img, "NineD.Env", "EngineEnvironment", "Apply", 0);
      if (fn_zaf) g_orig_zs_apply_far = (fn_v_pm)hook_arm64_trampoline(fn_zaf, (uintptr_t)hk_zs_apply_far);
      if (fn_dkf) g_orig_env_drive_kf = (fn_v_pm)hook_arm64_trampoline(fn_dkf, (uintptr_t)hk_env_drive_kf);
      if (fn_eap) g_orig_env_apply    = (fn_v_pm)hook_arm64_trampoline(fn_eap, (uintptr_t)hk_env_apply);
      LOGI("il2cpp", "View-distance cap=%dm hooks: applyFar=%d driveKf=%d envApply=%d",
           g_nd_debug_cfg.view_distance,
           g_orig_zs_apply_far != NULL,
           g_orig_env_drive_kf != NULL,
           g_orig_env_apply != NULL);
    }

    /* 3L. URP Perf Caps (RenderScale, PostFX, Shadows, SRP Batcher) */
    {
      void *urp_img = find_image_by_name(domain, "Unity.RenderPipelines.Universal.Runtime.dll");
      if (urp_img) {
        g_urp_asset_cls = g_il2cpp.class_from_name(urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset");
        g_fn_urp_get_scale = (fn_urp_get_scale)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "get_renderScale", 0);
        g_fn_urp_set_scale = (fn_urp_set_scale)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "set_renderScale", 1);
        g_fn_urp_get_sdist = (fn_urp_get_f32)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "get_shadowDistance", 0);
        g_fn_urp_set_sdist = (fn_urp_set_f32)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "set_shadowDistance", 1);
        g_fn_urp_get_scasc = (fn_urp_get_i32)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "get_shadowCascadeCount", 0);
        g_fn_urp_set_scasc = (fn_urp_set_i32)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "set_shadowCascadeCount", 1);
        g_fn_urp_get_srpb = (fn_urp_get_u8)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "get_useSRPBatcher", 0);
        g_fn_urp_set_srpb = (fn_urp_set_u8)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "set_useSRPBatcher", 1);
        g_fn_urp_get_sres = (fn_urp_get_i32)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "get_mainLightShadowmapResolution", 0);
        g_fn_urp_get_addl = (fn_urp_get_i32)resolve_method_ptr(
            urp_img, "UnityEngine.Rendering.Universal", "UniversalRenderPipelineAsset", "get_maxAdditionalLightsCount", 0);
      }
      if (core_img) {
        g_fn_gs_get_rp = (fn_gs_get_rp)resolve_method_ptr(
            core_img, "UnityEngine.Rendering", "GraphicsSettings", "get_currentRenderPipeline", 0);
      }
      if (acs_img) {
        uintptr_t fn_grs = resolve_method_ptr(acs_img, "NineD", "GraphicsQuality", "get_ResScale", 0);
        if (fn_grs && g_il2cpp_base && g_il2cpp_size &&
            fn_grs >= g_il2cpp_base && fn_grs + 16 <= g_il2cpp_base + g_il2cpp_size) {
          g_orig_gq_get_res_scale = (fn_gq_get_res_scale)hook_arm64_trampoline(fn_grs, (uintptr_t)hk_gq_get_res_scale);
        }
        uintptr_t fn_tg = resolve_method_ptr(acs_img, "NineD", "ThermalGovernor", "ApplyRenderScale", 0);
        if (fn_tg && g_il2cpp_base && g_il2cpp_size &&
            fn_tg >= g_il2cpp_base && fn_tg + 16 <= g_il2cpp_base + g_il2cpp_size) {
          g_orig_tg_apply_rs = (fn_tg_apply_rs)hook_arm64_trampoline(fn_tg, (uintptr_t)hk_tg_apply_rs);
        }
      }
      nd_apply_urp_perf_caps();
      LOGI("il2cpp", "URP perf cap: scale=%.2f post_fx=%d sdist=%.0f scasc=%d hooks=(res=%d apply=%d) rp=%d urpSet=%d",
           g_nd_debug_cfg.render_scale, g_nd_debug_cfg.post_fx,
           g_nd_debug_cfg.shadow_distance, g_nd_debug_cfg.shadow_cascades,
           g_orig_gq_get_res_scale != NULL, g_orig_tg_apply_rs != NULL,
           g_fn_gs_get_rp != NULL, g_fn_urp_set_scale != NULL);
    }

    /* 3K. SceneOfZone + PlayerDeath.RegenPoint + LoadingScreen.ImageOf + boss_room_rt FromJson cache */
    {
      if (g_fn_scene_of_zone) {
        g_orig_scene_of_zone = (fn_scene_of_zone)hook_arm64_trampoline((uintptr_t)g_fn_scene_of_zone, (uintptr_t)hk_scene_of_zone);
        if (g_orig_scene_of_zone) game_hooked++;
      }
      uintptr_t fn_rp = resolve_method_ptr(acs_img, "NineD.Player", "PlayerDeath", "RegenPoint", 4);
      if (fn_rp)
        g_orig_pd_regen_point = (fn_pd_regen_point)hook_arm64_trampoline(fn_rp, (uintptr_t)hk_pd_regen_point);
      uintptr_t fn_img = resolve_method_ptr(acs_img, "NineD.UI9D", "LoadingScreen", "ImageOf", 1);
      if (fn_img && g_il2cpp_base && g_il2cpp_size &&
          fn_img >= g_il2cpp_base && fn_img + 16 <= g_il2cpp_base + g_il2cpp_size) {
        g_orig_ls_image_of = (fn_ls_image_of)hook_arm64_trampoline(fn_img, (uintptr_t)hk_ls_image_of);
      }
      uintptr_t fn_fj = g_il2cpp_base ? (g_il2cpp_base + 0x2708ff0u) : 0;
      if (fn_fj && g_il2cpp_size && fn_fj + 16 <= g_il2cpp_base + g_il2cpp_size) {
        const uint32_t *w = (const uint32_t *)fn_fj;
        if (w[0] == 0xa9be57feu && w[1] == 0xa9014ff4u &&
            w[2] == 0xf9401c28u && w[3] == 0xaa0103f3u) {
          g_orig_json_fromjson_generic = (fn_json_fromjson_generic)hook_arm64_trampoline(
              fn_fj, (uintptr_t)hk_json_fromjson_boss_rules);
        }
      }
      if (core_img) {
        g_ta_cls = g_il2cpp.class_from_name(core_img, "UnityEngine", "TextAsset");
        g_fn_ta_create = (fn_ta_create)resolve_method_ptr(core_img, "UnityEngine", "TextAsset", "Internal_CreateInstance", 2);
      }
      if (g_il2cpp.get_corlib) {
        void *corlib = g_il2cpp.get_corlib();
        if (corlib) g_byte_cls = g_il2cpp.class_from_name(corlib, "System", "Byte");
      }
      {
        void *ic_img = find_image_by_name(domain, "UnityEngine.ImageConversionModule.dll");
        if (ic_img)
          g_fn_ic_load_image = (fn_ic_load_image)resolve_method_ptr(ic_img, "UnityEngine", "ImageConversion", "LoadImage", 2);
        void *ls_c = g_il2cpp.class_from_name(acs_img, "NineD.UI9D", "LoadingScreen");
        if (ls_c && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
          void *f_bg = g_il2cpp.class_get_field_from_name(ls_c, "_bg");
          if (f_bg) g_ls_off_bg = g_il2cpp.field_get_offset(f_bg);
        }
      }
      {
        g_fn_br_current = (fn_br_get_current)resolve_method_ptr(acs_img, "NineD.Dungeon", "BossRoomRuntime", "get_Current", 0);
        g_fn_br_stage   = (fn_br_get_i32)resolve_method_ptr(acs_img, "NineD.Dungeon", "BossRoomRuntime", "get_StageNow", 0);
        g_fn_br_alive   = (fn_br_get_i32)resolve_method_ptr(acs_img, "NineD.Dungeon", "BossRoomRuntime", "get_AliveCount", 0);
        uintptr_t fn_brg = resolve_method_ptr(acs_img, "NineD.Dungeon", "BossRoomRuntime", "Guide", 2);
        if (fn_brg && g_il2cpp_base && g_il2cpp_size &&
            fn_brg >= g_il2cpp_base && fn_brg + 16 <= g_il2cpp_base + g_il2cpp_size) {
          g_orig_br_guide = (fn_br_guide)hook_arm64_trampoline(fn_brg, (uintptr_t)hk_br_guide);
        }
      }
      uintptr_t fn_idb = resolve_method_ptr(acs_img, "NineD.ItemDB", "ItemDatabase", "Load", 1);
      if (fn_idb && g_ta_cls && g_fn_ta_create && g_il2cpp_base && g_il2cpp_size &&
          fn_idb >= g_il2cpp_base && fn_idb + 16 <= g_il2cpp_base + g_il2cpp_size) {
        g_orig_itemdb_load = (fn_itemdb_load)hook_arm64_trampoline(fn_idb, (uintptr_t)hk_itemdb_load);
      }
      uintptr_t fn_prlt = resolve_method_ptr(acs_img, "NineD.Patch", "PatchRes", "LoadText", 1);
      if (fn_prlt && g_ta_cls && g_fn_ta_create && g_il2cpp_base && g_il2cpp_size &&
          fn_prlt >= g_il2cpp_base && fn_prlt + 16 <= g_il2cpp_base + g_il2cpp_size) {
        const uint32_t *w = (const uint32_t *)fn_prlt;
        if (w[0] == 0xd10103ffu && w[1] == 0xa9015ffeu &&
            w[2] == 0xa90257f6u && w[3] == 0xa9034ff4u) {
          g_orig_patchres_load_text = (fn_patchres_load_text)hook_arm64_trampoline(
              fn_prlt, (uintptr_t)hk_patchres_load_text);
        }
      }
      LOGI("il2cpp", "SceneOfZone=%d RegenPoint=%d LoadingImg=%d CustomBg=%d JsonCache=%d BossGuideCache=%d ItemDB=%d PatchResLoadText=%d",
           g_orig_scene_of_zone != NULL, g_orig_pd_regen_point != NULL,
           g_orig_ls_image_of != NULL, (g_fn_ic_load_image != NULL && g_ls_off_bg != 0),
           g_orig_json_fromjson_generic != NULL, g_orig_br_guide != NULL,
           g_orig_itemdb_load != NULL, g_orig_patchres_load_text != NULL);
    }
  }
  LOGI("il2cpp", "Hooked %d/10 offline/backend/hud/camera/mob/warp Assembly-CSharp methods", game_hooked);

  /* 3J. BaVuongDong 3F->4F WarpDoor Dest Fix + Offline Blacksmith Refine (Weapon/Cloth/Seal) */
  {
    void *wd_cls = g_il2cpp.class_from_name(acs_img, "NineD.Interact", "WarpDoor");
    if (wd_cls && g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
      void *f;
      f = g_il2cpp.class_get_field_from_name(wd_cls, "insideDest");  if (f) g_wd_off_inside  = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(wd_cls, "outsideDest"); if (f) g_wd_off_outside = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(wd_cls, "insideYaw");   if (f) g_wd_off_iyaw    = g_il2cpp.field_get_offset(f);
      f = g_il2cpp.class_get_field_from_name(wd_cls, "outsideYaw");  if (f) g_wd_off_oyaw    = g_il2cpp.field_get_offset(f);
    }
    uintptr_t fn_wdu = resolve_method_ptr(acs_img, "NineD.Interact", "WarpDoor", "Use", 1);
    if (fn_wdu && g_wd_off_inside && g_wd_off_outside) {
      g_orig_warpdoor_use = (fn_warpdoor_use)hook_arm64_trampoline(fn_wdu, (uintptr_t)hk_warpdoor_use);
    }

    int rf_h = 0;
    void *ndw_cls_r = g_il2cpp.class_from_name(acs_img, "NineD.Npc", "NpcDialogWindow");
    g_fn_ndw_get_items    = (fn_p_p_mi)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "get_Items", 0);
    g_fn_ndw_draw_refine  = (fn_v_p_mi)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "DrawRefine", 0);
    g_fn_ndw_draw_inv     = (fn_v_p_mi)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "DrawInventory", 0);
    g_fn_ndw_fail         = (fn_ndw_fail)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "Fail", 1);
    g_fn_ndw_refine_gauge = (fn_ndw_refine_gauge)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "RefineGauge", 3);
    g_fn_ndw_cloth_gauge  = (fn_ndw_cloth_gauge)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "ClothGauge", 4);
    g_fn_ndw_fmte         = (fn_ndw_fmte)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "FmtE", 3);
    g_fn_ndw_seal_done    = (fn_ndw_seal_done)resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "SealDone", 3);
    g_fn_rs_refine        = (fn_rs_refine)resolve_method_ptr(acs_img, "NineD.Items", "RefineSystem", "Refine", 4);
    g_fn_cloth_roll_entry = (fn_cloth_roll)resolve_method_ptr(acs_img, "NineD.Items", "ClothRefine", "Roll", 4);
    g_fn_bi_is_empty      = (fn_bi_empty)resolve_method_ptr(acs_img, "NineD.Items", "BagItem", "get_IsEmpty", 0);
    g_fn_bi_clone         = (fn_bi_clone)resolve_method_ptr(acs_img, "NineD.Items", "BagItem", "Clone", 0);
    g_fn_inv_remove_at    = (fn_inv_remove_at)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "RemoveAt", 2);
    if (!g_fn_inv_add5)
      g_fn_inv_add5       = (fn_inv_add_5)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "Add", 5);
    g_fn_inv_touch        = (fn_inv_touch)resolve_method_ptr(acs_img, "NineD.Items", "Inventory", "Touch", 0);
    g_fn_wallet_try_spend = (fn_wallet_spend)resolve_method_ptr(acs_img, "NineD.Items", "Wallet", "TrySpend", 1);
    g_fn_svc_item_name1   = (fn_svc_item_name1)resolve_method_ptr(acs_img, "NineD.Npc", "NpcServices", "ItemName", 1);
    g_fn_sr_run           = (fn_sr_run)resolve_method_ptr(acs_img, "NineD.Service", "ServiceRunner", "Run", 1);
    g_fn_seal_slots       = (fn_seal_i32_1)resolve_method_ptr(acs_img, "NineD.Items", "SealOption", "Slots", 1);
    g_fn_seal_jade_tier   = (fn_seal_i32_1)resolve_method_ptr(acs_img, "NineD.Items", "SealOption", "JadeTier", 1);
    g_fn_seal_stone_kind  = (fn_seal_i32_1)resolve_method_ptr(acs_img, "NineD.Items", "SealOption", "StoneKind", 1);
    g_fn_seal_expand      = (fn_seal_expand)resolve_method_ptr(acs_img, "NineD.Items", "SealOption", "Expand", 4);
    g_fn_seal_roll        = (fn_seal_roll)resolve_method_ptr(acs_img, "NineD.Items", "SealOption", "Roll", 4);
    if (!g_fn_orig_ui_eod)
      g_fn_orig_ui_eod = (fn_str_i32)resolve_method_ptr(acs_img, "NineD.UI9D", "OriginalUi", "Eod", 1);

    if (g_il2cpp.get_corlib) {
      void *mscor = g_il2cpp.get_corlib();
      if (mscor) {
        g_rf_random_cls = g_il2cpp.class_from_name(mscor, "System", "Random");
        if (g_rf_random_cls && g_il2cpp.class_get_method_from_name)
          g_rf_random_ctor = g_il2cpp.class_get_method_from_name(g_rf_random_cls, ".ctor", 0);
      }
    }

    if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
      void *f;
      if (ndw_cls_r) {
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_rfWeapon"); if (f) g_ndw_off_rf_weapon = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_rfMat");    if (f) g_ndw_off_rf_mat    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_rfMode");   if (f) g_ndw_off_rf_mode   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_rfFrozen"); if (f) g_ndw_off_rf_frozen = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_crItem");   if (f) g_ndw_off_cr_item   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_crMat");    if (f) g_ndw_off_cr_mat    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_crProt");   if (f) g_ndw_off_cr_prot   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_crBusy");   if (f) g_ndw_off_cr_busy   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_crRng");    if (f) g_ndw_off_cr_rng    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_slItem");   if (f) g_ndw_off_sl_item   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_slMat");    if (f) g_ndw_off_sl_mat    = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_slSlot");   if (f) g_ndw_off_sl_slot   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(ndw_cls_r, "_slBusy");   if (f) g_ndw_off_sl_busy   = g_il2cpp.field_get_offset(f);
      }
      void *pi_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "PlayerItems");
      if (pi_cls) {
        f = g_il2cpp.class_get_field_from_name(pi_cls, "<Bag>k__BackingField");   if (f) g_rf_pi_off_bag   = g_il2cpp.field_get_offset(f);
        f = g_il2cpp.class_get_field_from_name(pi_cls, "<Purse>k__BackingField"); if (f) g_rf_pi_off_purse = g_il2cpp.field_get_offset(f);
      }
      void *inv_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "Inventory");
      if (inv_cls) {
        f = g_il2cpp.class_get_field_from_name(inv_cls, "Slots"); if (f) g_rf_inv_off_slots = g_il2cpp.field_get_offset(f);
      }
      void *wal_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "Wallet");
      if (wal_cls) {
        f = g_il2cpp.class_get_field_from_name(wal_cls, "<Gold>k__BackingField"); if (f) g_rf_wallet_off_gold = g_il2cpp.field_get_offset(f);
      }
      void *bi_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "BagItem");
      if (bi_cls) {
        f = g_il2cpp.class_get_field_from_name(bi_cls, "qty"); if (f) g_rf_bi_off_qty = g_il2cpp.field_get_offset(f);
      }
      g_cloth_refine_cls = g_il2cpp.class_from_name(acs_img, "NineD.Items", "ClothRefine");
      if (g_cloth_refine_cls) {
        g_cloth_lost_fld = g_il2cpp.class_get_field_from_name(g_cloth_refine_cls, "LostCloth");
        if (g_il2cpp.class_get_nested_types && g_il2cpp.class_get_name) {
          void *it = NULL, *nc = NULL;
          while ((nc = g_il2cpp.class_get_nested_types(g_cloth_refine_cls, &it)) != NULL) {
            const char *nn = g_il2cpp.class_get_name(nc);
            if (nn && strcmp(nn, "Row") == 0) {
              f = g_il2cpp.class_get_field_from_name(nc, "level"); if (f) g_crow_off_level = g_il2cpp.field_get_offset(f);
              f = g_il2cpp.class_get_field_from_name(nc, "succ");  if (f) g_crow_off_succ  = g_il2cpp.field_get_offset(f);
              f = g_il2cpp.class_get_field_from_name(nc, "price"); if (f) g_crow_off_price = g_il2cpp.field_get_offset(f);
              f = g_il2cpp.class_get_field_from_name(nc, "blood"); if (f) g_crow_off_blood = g_il2cpp.field_get_offset(f);
              break;
            }
          }
        }
      }
    }

    if (ndw_cls_r && g_fn_rs_refine && g_fn_ndw_get_items &&
        g_il2cpp.class_get_nested_types && g_il2cpp.class_get_method_from_name) {
      void *iter = NULL, *nc = NULL;
      while ((nc = g_il2cpp.class_get_nested_types(ndw_cls_r, &iter)) != NULL) {
        void *mi_b1 = g_il2cpp.class_get_method_from_name(nc, "<RefineOk>b__1", 0);
        if (!mi_b1) continue;
        uintptr_t fn_b1 = *(uintptr_t *)mi_b1;
        if (fn_b1 && g_il2cpp_base && g_il2cpp_size &&
            fn_b1 >= g_il2cpp_base && fn_b1 + 16 <= g_il2cpp_base + g_il2cpp_size) {
          if (g_il2cpp.class_get_field_from_name && g_il2cpp.field_get_offset) {
            void *ft = g_il2cpp.class_get_field_from_name(nc, "<>4__this");
            void *fw = g_il2cpp.class_get_field_from_name(nc, "w");
            if (ft) g_dc140_off_this = g_il2cpp.field_get_offset(ft);
            if (fw) g_dc140_off_w    = g_il2cpp.field_get_offset(fw);
          }
          if (g_dc140_off_this && g_dc140_off_w) {
            g_orig_ndw_rfok_b1 = (fn_rfok_b1)hook_arm64_trampoline(fn_b1, (uintptr_t)hk_ndw_rfok_b1);
            if (g_orig_ndw_rfok_b1) rf_h++;
          }
          break;
        }
      }
    }

    if (g_fn_cloth_roll_entry && g_rf_pi_off_bag && g_rf_pi_off_purse && g_rf_inv_off_slots && g_rf_wallet_off_gold && g_crow_off_level) {
      uintptr_t fn_cr = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "ClothRun", 2);
      if (fn_cr && g_il2cpp_base && g_il2cpp_size &&
          fn_cr >= g_il2cpp_base && fn_cr + 16 <= g_il2cpp_base + g_il2cpp_size) {
        g_orig_ndw_cloth_run = (fn_ndw_cloth_run)hook_arm64_trampoline(fn_cr, (uintptr_t)hk_ndw_cloth_run);
        if (g_orig_ndw_cloth_run) rf_h++;
      }
    }

    if (g_rf_pi_off_bag && g_rf_pi_off_purse && g_rf_inv_off_slots && g_rf_wallet_off_gold && g_fn_seal_expand && g_fn_seal_roll) {
      uintptr_t fn_sr = resolve_method_ptr(acs_img, "NineD.Npc", "NpcDialogWindow", "SealRun", 2);
      if (fn_sr && g_il2cpp_base && g_il2cpp_size &&
          fn_sr >= g_il2cpp_base && fn_sr + 16 <= g_il2cpp_base + g_il2cpp_size) {
        g_orig_ndw_seal_run = (fn_ndw_seal_run)hook_arm64_trampoline(fn_sr, (uintptr_t)hk_ndw_seal_run);
        if (g_orig_ndw_seal_run) rf_h++;
      }
    }

    LOGI("il2cpp", "3J hooks: WarpDoor=%d (in=%zu out=%zu) OfflineRefine=%d/3 (wpn=%d cloth=%d seal=%d dc=%zu/%zu pi=%zu/%zu inv=%zu wal=%zu crow=%zu/%zu/%zu/%zu)",
         g_orig_warpdoor_use != NULL, g_wd_off_inside, g_wd_off_outside, rf_h,
         g_orig_ndw_rfok_b1 != NULL, g_orig_ndw_cloth_run != NULL, g_orig_ndw_seal_run != NULL,
         g_dc140_off_this, g_dc140_off_w, g_rf_pi_off_bag, g_rf_pi_off_purse, g_rf_inv_off_slots, g_rf_wallet_off_gold,
         g_crow_off_level, g_crow_off_succ, g_crow_off_price, g_crow_off_blood);
  }

  nd_pet_wire_init(domain, core_img, ui_img, acs_img);

  g_runtime_hooks_installed = 1;
}

int nd_il2cpp_bind(so_module *il2cpp) {
  if (!il2cpp) return 0;

  struct {
    const char *name;
    uintptr_t  *slot;
  } table[] = {
    { "il2cpp_get_corlib",                  (uintptr_t *)&g_il2cpp.get_corlib },
    { "il2cpp_domain_get",                  (uintptr_t *)&g_il2cpp.domain_get },
    { "il2cpp_domain_get_assemblies",       (uintptr_t *)&g_il2cpp.domain_get_assemblies },
    { "il2cpp_assembly_get_image",          (uintptr_t *)&g_il2cpp.assembly_get_image },
    { "il2cpp_image_get_name",              (uintptr_t *)&g_il2cpp.image_get_name },
    { "il2cpp_class_from_name",             (uintptr_t *)&g_il2cpp.class_from_name },
    { "il2cpp_class_get_field_from_name",   (uintptr_t *)&g_il2cpp.class_get_field_from_name },
    { "il2cpp_field_get_offset",            (uintptr_t *)&g_il2cpp.field_get_offset },
    { "il2cpp_class_get_method_from_name",  (uintptr_t *)&g_il2cpp.class_get_method_from_name },
    { "il2cpp_field_static_get_value",      (uintptr_t *)&g_il2cpp.field_static_get_value },
    { "il2cpp_field_static_set_value",      (uintptr_t *)&g_il2cpp.field_static_set_value },
    { "il2cpp_string_new",                  (uintptr_t *)&g_il2cpp.string_new },
    { "il2cpp_runtime_invoke",              (uintptr_t *)&g_il2cpp.runtime_invoke },
    { "il2cpp_object_unbox",                (uintptr_t *)&g_il2cpp.object_unbox },
    { "il2cpp_runtime_class_init",          (uintptr_t *)&g_il2cpp.runtime_class_init },
    { "il2cpp_class_get_type",              (uintptr_t *)&g_il2cpp.class_get_type },
    { "il2cpp_type_get_object",             (uintptr_t *)&g_il2cpp.type_get_object },
    { "il2cpp_object_get_class",            (uintptr_t *)&g_il2cpp.object_get_class },
    { "il2cpp_class_get_nested_types",      (uintptr_t *)&g_il2cpp.class_get_nested_types },
    { "il2cpp_class_get_name",              (uintptr_t *)&g_il2cpp.class_get_name },
    { "il2cpp_array_new",                   (uintptr_t *)&g_il2cpp.array_new },
    { "il2cpp_gchandle_new",                (uintptr_t *)&g_il2cpp.gchandle_new },
    { "il2cpp_gchandle_get_target",         (uintptr_t *)&g_il2cpp.gchandle_get_target },
    { "il2cpp_gchandle_free",               (uintptr_t *)&g_il2cpp.gchandle_free },
    { "il2cpp_object_new",                  (uintptr_t *)&g_il2cpp.object_new },
    { "il2cpp_class_get_methods",           (uintptr_t *)&g_il2cpp.class_get_methods },
    { "il2cpp_method_get_param_count",      (uintptr_t *)&g_il2cpp.method_get_param_count },
    { "il2cpp_method_get_param",            (uintptr_t *)&g_il2cpp.method_get_param },
    { "il2cpp_method_get_name",             (uintptr_t *)&g_il2cpp.method_get_name },
    { "il2cpp_type_get_name",               (uintptr_t *)&g_il2cpp.type_get_name },
    { "il2cpp_field_get_flags",             (uintptr_t *)&g_il2cpp.field_get_flags },
    { "il2cpp_class_array_element_size",    (uintptr_t *)&g_il2cpp.class_array_element_size },
    { "il2cpp_class_value_size",            (uintptr_t *)&g_il2cpp.class_value_size },
    { "il2cpp_field_get_type",              (uintptr_t *)&g_il2cpp.field_get_type },
    { "il2cpp_class_from_type",             (uintptr_t *)&g_il2cpp.class_from_type },
    { "il2cpp_gc_wbarrier_set_field",       (uintptr_t *)&g_il2cpp.gc_wbarrier_set_field },
    { "il2cpp_gc_collect",                  (uintptr_t *)&g_il2cpp.gc_collect },
  };

  int bound = 0;
  int total = (int)(sizeof(table) / sizeof(table[0]));
  for (int i = 0; i < total; i++) {
    uintptr_t addr = so_try_find_addr_rx(il2cpp, table[i].name);
    *table[i].slot = addr;
    if (addr) {
      bound++;
    } else {
      LOGW("il2cpp", "Missing export: %s", table[i].name);
    }
  }

  g_bound_count = bound;
  LOGI("il2cpp", "Bound %d/%d core il2cpp_* exports", bound, total);
  return bound;
}

int nd_il2cpp_bound_count(void) {
  return g_bound_count;
}

void nd_il2cpp_apply_rates(const NdModRates *rates) {
  if (!rates || !g_il2cpp.domain_get) return;
  if (g_acs_img_cached) nd_apply_static_mod_rates(g_acs_img_cached);
  LOGI("il2cpp", "Rate preset applied (exp=%d%% skill=%d%% drop=%d%% refine=%d%% gm=%d)",
       rates->monster_exp_pct, rates->skill_exp_pct,
       rates->drop_rate_pct, rates->weapon_refine_rate_pct,
       rates->enable_gm_panel);
}
