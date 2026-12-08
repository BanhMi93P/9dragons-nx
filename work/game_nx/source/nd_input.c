/* nd_input.c -- Switch multi-touch & Joy-Con L/R analog stick input for 9Dragons NX.
 *
 * Drives UnityEngine.Input touch + axis hooks and camera stick input:
 *   - Multi-touch capacitive screen (up to 4 fingers) -> UnityEngine.Touch API
 *   - Left Joy-Con analog stick -> Horizontal / Vertical axes (character movement)
 *   - Right Joy-Con analog stick -> camera yaw / pitch
 *   - Gameplay buttons (+ Bag, - Character, StickL/StickR QuickBar, ZR Khinh, ZL VanKhi, A Attack)
 */
#include "nd_input.h"
#include "config.h"
#include "debug_log.h"

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <switch.h>

_Static_assert(sizeof(NdUnityTouch) == 68, "NdUnityTouch ABI mismatch");

extern float nd_time_delta(void);

#define ND_MAX_TOUCHES     4
#define ND_STICK_DEADZONE  0.15f

typedef struct {
  int          active;
  int          seen;
  uint32_t     switch_id;
  NdUnityTouch t;
} NdTouchSlot;

static PadState            g_nd_pad;
static HidTouchScreenState g_nd_touch;
static int                 g_inited = 0;

/* Multi-touch state & contiguous frame snapshot */
static NdTouchSlot  g_slots[ND_MAX_TOUCHES];
static NdUnityTouch g_touch_snap[ND_MAX_TOUCHES];
static int          g_touch_snap_count = 0;
static int          g_suppress_touch_until_release = 0;

/* Normalized [-1..1] Joy-Con analog sticks (with radial deadzone) */
static float g_lstick_x = 0.0f;
static float g_lstick_y = 0.0f;
static float g_rstick_x = 0.0f;
static float g_rstick_y = 0.0f;

/* Latched Switch controller buttons (cleared cleanly on swkbd / applet focus loss) */
static uint64_t g_btn_down = 0;
static uint64_t g_btn_held = 0;
static int      g_suppress_buttons_until_release = 0;

/* Last primary touch coordinate in Unity bottom-left screen space */
static float g_mouse_x = 640.0f;
static float g_mouse_y = 360.0f;

static int g_touch_logs  = 0;
static int g_lstick_logged = 0;
static int g_rstick_logged = 0;

static void apply_radial_deadzone(int32_t raw_x, int32_t raw_y, float dz,
                                  float *ox, float *oy) {
  float fx = (float)raw_x / 32767.0f;
  float fy = (float)raw_y / 32767.0f;
  if (fx >  1.0f) fx =  1.0f;
  if (fx < -1.0f) fx = -1.0f;
  if (fy >  1.0f) fy =  1.0f;
  if (fy < -1.0f) fy = -1.0f;

  float mag = sqrtf(fx * fx + fy * fy);
  if (mag <= dz || mag < 1e-6f) {
    *ox = 0.0f;
    *oy = 0.0f;
    return;
  }

  float norm = (mag - dz) / (1.0f - dz);
  if (norm > 1.0f) norm = 1.0f;
  float scale = norm / mag;
  *ox = fx * scale;
  *oy = fy * scale;
}

void nd_input_init(void) {
  if (g_inited) return;
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&g_nd_pad);
  hidInitializeTouchScreen();

  memset(g_slots, 0, sizeof(g_slots));
  memset(g_touch_snap, 0, sizeof(g_touch_snap));
  g_touch_snap_count = 0;

  float sw = (screen_width  > 0) ? (float)screen_width  : (float)CP_FORCE_SCREEN_W;
  float sh = (screen_height > 0) ? (float)screen_height : (float)CP_FORCE_SCREEN_H;
  g_mouse_x = sw * 0.5f;
  g_mouse_y = sh * 0.5f;
  g_inited  = 1;
  LOGI("input", "Switch multi-touch + L/R Joy-Con sticks initialized (%.0fx%.0f)", sw, sh);
}

void nd_input_tick(void) {
  if (!g_inited) nd_input_init();

  const float sw = (screen_width  > 0) ? (float)screen_width  : (float)CP_FORCE_SCREEN_W;
  const float sh = (screen_height > 0) ? (float)screen_height : (float)CP_FORCE_SCREEN_H;
  float dt = nd_time_delta();
  if (dt <= 0.0f) dt = 1.0f / 60.0f;

  padUpdate(&g_nd_pad);
  uint64_t kheld = padGetButtons(&g_nd_pad);
  uint64_t kdown = padGetButtonsDown(&g_nd_pad);
  if (g_suppress_buttons_until_release) {
    if (kheld == 0)
      g_suppress_buttons_until_release = 0;
    kheld = 0;
    kdown = 0;
  }
  g_btn_held = kheld;
  g_btn_down = kdown;

  HidAnalogStickState l = padGetStickPos(&g_nd_pad, 0);
  HidAnalogStickState r = padGetStickPos(&g_nd_pad, 1);
  apply_radial_deadzone(l.x, l.y, ND_STICK_DEADZONE, &g_lstick_x, &g_lstick_y);
  apply_radial_deadzone(r.x, r.y, ND_STICK_DEADZONE, &g_rstick_x, &g_rstick_y);

  if (!g_lstick_logged && (g_lstick_x != 0.0f || g_lstick_y != 0.0f)) {
    g_lstick_logged = 1;
    LOGI("input", "Left Joy-Con stick active (%.2f, %.2f)", g_lstick_x, g_lstick_y);
  }
  if (!g_rstick_logged && (g_rstick_x != 0.0f || g_rstick_y != 0.0f)) {
    g_rstick_logged = 1;
    LOGI("input", "Right Joy-Con stick active (%.2f, %.2f)", g_rstick_x, g_rstick_y);
  }

  int raw_count = 0;
  if (hidGetTouchScreenStates(&g_nd_touch, 1) > 0 && g_nd_touch.count > 0) {
    raw_count = (int)g_nd_touch.count;
    if (raw_count > ND_MAX_TOUCHES) raw_count = ND_MAX_TOUCHES;
  }

  if (g_suppress_touch_until_release) {
    if (raw_count == 0)
      g_suppress_touch_until_release = 0;
    else
      raw_count = 0;
  }

  /* Evict slots that finished on the previous frame */
  for (int s = 0; s < ND_MAX_TOUCHES; s++) {
    if (g_slots[s].active && (g_slots[s].t.phase == 3 || g_slots[s].t.phase == 4)) {
      g_slots[s].active = 0;
    }
    g_slots[s].seen = 0;
  }

  for (int i = 0; i < raw_count; i++) {
    const HidTouchState *hw = &g_nd_touch.touches[i];
    float ux = (float)hw->x * (sw / 1280.0f);
    float uy = sh - ((float)hw->y * (sh / 720.0f));
    if (ux < 0.0f) ux = 0.0f;
    if (ux > sw - 1.0f) ux = sw - 1.0f;
    if (uy < 0.0f) uy = 0.0f;
    if (uy > sh - 1.0f) uy = sh - 1.0f;

    if (i == 0) {
      g_mouse_x = ux;
      g_mouse_y = uy;
    }

    int slot = -1;
    int free_slot = -1;
    for (int s = 0; s < ND_MAX_TOUCHES; s++) {
      if (g_slots[s].active) {
        if (g_slots[s].switch_id == hw->finger_id) {
          slot = s;
          break;
        }
      } else if (free_slot < 0) {
        free_slot = s;
      }
    }

    if (slot >= 0) {
      NdTouchSlot *st = &g_slots[slot];
      float dx = ux - st->t.pos_x;
      float dy = uy - st->t.pos_y;
      st->t.pos_x     = ux;
      st->t.pos_y     = uy;
      st->t.delta_x   = dx;
      st->t.delta_y   = dy;
      st->t.deltaTime = dt;
      st->t.phase     = (fabsf(dx) > 0.25f || fabsf(dy) > 0.25f) ? 1 : 2;
      st->seen        = 1;
    } else if (free_slot >= 0) {
      NdTouchSlot *st = &g_slots[free_slot];
      memset(st, 0, sizeof(*st));
      st->active          = 1;
      st->seen            = 1;
      st->switch_id       = hw->finger_id;
      st->t.fingerId      = (int32_t)hw->finger_id;
      st->t.pos_x         = ux;
      st->t.pos_y         = uy;
      st->t.raw_x         = ux;
      st->t.raw_y         = uy;
      st->t.deltaTime     = dt;
      st->t.tapCount      = 1;
      st->t.phase         = 0; /* Began */
      st->t.type          = 0; /* Direct */
      st->t.pressure      = 1.0f;
      st->t.maxPressure   = 1.0f;
      st->t.radius        = 20.0f;
      st->t.altitudeAngle = 1.5707963f;

      if (g_touch_logs < 10) {
        g_touch_logs++;
        LOGI("input", "touch began #%d id=%u raw=(%u,%u) -> unity=(%.1f,%.1f)",
             g_touch_logs, hw->finger_id, hw->x, hw->y, ux, uy);
      }
    }
  }

  /* Emit 1-frame Ended event for any released finger, and build compact snapshot */
  g_touch_snap_count = 0;
  for (int s = 0; s < ND_MAX_TOUCHES; s++) {
    if (!g_slots[s].active) continue;
    if (!g_slots[s].seen) {
      g_slots[s].t.phase     = 3; /* Ended */
      g_slots[s].t.delta_x   = 0.0f;
      g_slots[s].t.delta_y   = 0.0f;
      g_slots[s].t.deltaTime = dt;
    }
    g_touch_snap[g_touch_snap_count++] = g_slots[s].t;
  }
}

int nd_input_touch_count(void) {
  return g_touch_snap_count;
}

int nd_input_get_touch(int index, NdUnityTouch *out) {
  if (!out) return 0;
  if (index < 0 || index >= g_touch_snap_count) {
    memset(out, 0, sizeof(*out));
    return 0;
  }
  *out = g_touch_snap[index];
  return 1;
}

void nd_input_left_stick(float *x, float *y) {
  if (x) *x = g_lstick_x;
  if (y) *y = g_lstick_y;
}

void nd_input_right_stick(float *x, float *y) {
  if (x) *x = g_rstick_x;
  if (y) *y = g_rstick_y;
}

uint64_t nd_input_buttons_down(void) { return g_btn_down; }
uint64_t nd_input_buttons_held(void) { return g_btn_held; }
uint64_t nd_input_consume_buttons_down(uint64_t mask) {
  uint64_t hit = g_btn_down & mask;
  g_btn_down &= ~mask;
  return hit;
}

void nd_input_mouse_pos(float *x, float *y) {
  if (x) *x = g_mouse_x;
  if (y) *y = g_mouse_y;
}

int nd_input_mouse_down(void) { return 0; }
int nd_input_mouse_down_edge(void) { return 0; }
int nd_input_mouse_up_edge(void) { return 0; }

void nd_input_reset_after_applet(void) {
  memset(g_slots, 0, sizeof(g_slots));
  memset(g_touch_snap, 0, sizeof(g_touch_snap));
  g_touch_snap_count = 0;
  g_lstick_x = 0.0f;
  g_lstick_y = 0.0f;
  g_rstick_x = 0.0f;
  g_rstick_y = 0.0f;
  g_btn_down = 0;
  g_btn_held = 0;
  g_suppress_buttons_until_release = 1;
  g_suppress_touch_until_release = 1;
}
