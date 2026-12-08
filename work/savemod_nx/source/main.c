#include "admin_data.h"
#include "gamedb.h"
#include "gfx.h"
#include "ui_tabs.h"

#include <stdlib.h>
#include <switch.h>

int main(int argc, char **argv) {
  romfsInit();
  gfx_init();
  db_load_all();
  admin_init(argc, argv);
  ui_init();

  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);

  hidInitializeTouchScreen();
  int   was_touching = 0;
  int   down_x = 0, down_y = 0, last_x = 0, last_y = 0;
  int   is_dragging = 0, on_sb = 0;
  float acc_px = 0.0f, vel_px = 0.0f;

  while (appletMainLoop()) {
    padUpdate(&pad);
    u64 kdown = padGetButtonsDown(&pad);
    u64 kheld = padGetButtons(&pad);

    if ((kdown & HidNpadButton_Minus) && g_ui.modal == MODAL_NONE)
      break;

    HidTouchScreenState ts = {0};
    int tap = 0, sb_held = 0, tx = last_x, ty = last_y, scroll_rows = 0;
    const float px_per_row = 30.0f;

    if (kdown != 0) {
      vel_px = 0.0f;
      acc_px = 0.0f;
    }

    if (hidGetTouchScreenStates(&ts, 1) > 0 && ts.count > 0) {
      tx = (int)ts.touches[0].x;
      ty = (int)ts.touches[0].y;
      if (!was_touching) {
        down_x = last_x = tx;
        down_y = last_y = ty;
        is_dragging = 0;
        acc_px = 0.0f;
        vel_px = 0.0f;
        on_sb = ui_touch_on_scrollbar(tx, ty);
      } else {
        int dy = ty - last_y;
        last_x = tx;
        last_y = ty;
        if (!on_sb) {
          if (!is_dragging && (abs(tx - down_x) > 12 || abs(ty - down_y) > 12)) {
            is_dragging = 1;
            acc_px = (float)(ty - down_y);
          }
          if (is_dragging) {
            vel_px = vel_px * 0.50f + (float)dy * 0.50f;
            float boost = (abs(dy) >= 24) ? 1.85f : ((abs(dy) >= 12) ? 1.35f : 1.0f);
            acc_px += (float)dy * boost;
            scroll_rows = -(int)(acc_px / px_per_row);
            acc_px += (float)scroll_rows * px_per_row;
          }
        }
      }
      if (on_sb) sb_held = 1;
      was_touching = 1;
    } else {
      if (was_touching) {
        if (!is_dragging && !on_sb) {
          tap = 1;
          tx = last_x;
          ty = last_y;
        } else if (is_dragging && !on_sb) {
          if (vel_px > 12.0f || vel_px < -12.0f) vel_px *= 1.55f;
          if (vel_px > 260.0f) vel_px = 260.0f;
          if (vel_px < -260.0f) vel_px = -260.0f;
        }
      }
      was_touching = 0;
      is_dragging = 0;
      on_sb = 0;

      if (vel_px > 1.5f || vel_px < -1.5f) {
        acc_px += vel_px;
        scroll_rows = -(int)(acc_px / 26.0f);
        acc_px += (float)scroll_rows * 26.0f;
        vel_px *= 0.91f;
      } else {
        vel_px = 0.0f;
        acc_px = 0.0f;
      }
    }

    ui_handle_input(kdown, kheld, tap, sb_held, tx, ty, scroll_rows);
    ui_render();
  }

  admin_free_all();
  db_free_all();
  gfx_exit();
  romfsExit();
  return 0;
}
