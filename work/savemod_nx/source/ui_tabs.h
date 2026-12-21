#ifndef UI_TABS_H
#define UI_TABS_H

#include <stdint.h>

typedef enum {
  TAB_CHAR = 0,
  TAB_TITLES,
  TAB_ITEMS,
  TAB_SERVER,
  TAB_ADMIN,
  TAB_EVENTS,
  TAB_SYSTEM,
  TAB_COUNT
} AdminTab;

typedef enum {
  MODAL_NONE = 0,
  MODAL_CHAR_SWITCH,
  MODAL_MAP_PICK,
  MODAL_ITEM_PICKER,
  MODAL_TITLE_PICKER,
  MODAL_ITEM_EDIT,
  MODAL_EVENT_EDIT,
  MODAL_MAIL_COMPOSE,
  MODAL_LOG_VIEW,
  MODAL_CONFIRM
} ModalKind;

typedef enum {
  PICK_FOR_BAG = 0,
  PICK_FOR_WORN = 1,
  PICK_FOR_STORAGE = 2,
  PICK_FOR_MAIL = 3,
  PICK_FOR_EVENT = 4
} ItemPickDest;

typedef struct {
  AdminTab tab;
  int      sel[TAB_COUNT];
  int      scroll[TAB_COUNT];
  int      item_subtab;     /* 0=bag, 1=worn, 2=storage */
  int      title_subtab;    /* 0=fame/infamy/pk, 1=owned titles */
  int      admin_subtab;    /* 0=gm toggles, 1=admin mails */

  ModalKind modal;
  int       m_sel;
  int       m_scroll;
  int       m_cat_idx;
  int       m_clan_filter;   /* 0=All, 1..6=Clans, 7=Any Clan (clan==0) */
  int       m_gender_filter; /* 0=All, 1=Male, 2=Female, 3=Unisex/Chung */
  char      m_search[64];
  ItemPickDest item_dest;
  int       m_added_cnt;
  int       edit_idx;

  /* Mail draft */
  int64_t   mail_to;
  char      mail_subj[96];
  char      mail_body[256];
  int64_t   mail_gold;
  char      mail_cat[32];
  int       mail_item_id;
  int       mail_item_qty;

  /* Confirmation modal */
  int       confirm_action; /* 1=delete char, 2=restore backup */
  int       confirm_arg;
  char      confirm_text[128];

  /* Toast message */
  char      toast[160];
  int       toast_frames;
  uint32_t  toast_col;

  /* Log viewer buffer */
  char      log_lines[28][160];
  int       log_count;
} UiState;

extern UiState g_ui;

void ui_init(void);
void ui_toast(uint32_t col, const char *fmt, ...);
int  ui_touch_on_scrollbar(int tx, int ty);
void ui_handle_input(uint64_t kdown, uint64_t kheld,
                     int touch_tap, int sb_held, int tx, int ty,
                     int touch_scroll_rows);
void ui_render(void);

#endif
