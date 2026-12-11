#ifndef ADMIN_DATA_H
#define ADMIN_DATA_H

#include "json_dom.h"
#include "gamedb.h"

#include <stdint.h>

#define MAX_EVENTS   64
#define MAX_MAILS    64
#define MAX_BACKUPS  16

typedef struct {
  int   monster_exp_pct;
  int   skill_exp_pct;
  int   drop_rate_pct;
  int   gold_drop_pct;
  int   weapon_refine_rate_pct;
  int   refine_no_break;
  int   refine_no_downgrade;
  int   enable_gm_panel;
  int   gm_max_damage;
  int   gm_no_cooldown;
  int   gm_god_mode;
  int   gm_lock_hp_mp;
  float gm_clock_speed;
  int   server_phase;
  int   level_cap;
  int   mob_respawn_pct;
  int   boss_respawn_sec;
  int   boss_drop_pct;
  int   boss_room_extra_sec;
  int   boss_room_no_timeout;
  int   title_no_cooldown;
  int   no_elixir_tox;
  int   auto_pickup;
  int   move_speed_pct;
  int   unlock_all_privilege;
} AdminModRates;

typedef struct {
  int64_t id;
  int     enabled;
  char    type[32];
  char    name[96];
  int     level;
  int64_t gold;
  char    itemCat[32];
  int     itemId;
  int     itemQty;
  char    coupon[32];
  char    phaseKey[48];
  int     claimed;
} AdminEvent;

typedef struct {
  int64_t id;
  int64_t toChar;
  int64_t fromChar;
  int64_t sentAt;
  int64_t readAt;
  char    fromName[64];
  char    subject[96];
  char    body[256];
  int64_t gold;
  char    itemCat[32];
  int     itemId;
  int     itemQty;
  int     claimed;
} AdminMail;

typedef struct {
  int verbose;
  int trace_io;
  int nxlink;
  int fps;
} AdminDebugCfg;

typedef struct {
  char name[64];
} AdminBackupEntry;

typedef struct {
  char root_dir[256];
  char saves_dir[320];

  JsonVal *characters_doc;
  JsonVal *meta_doc;
  JsonVal *account_doc;
  JsonVal *char_doc;
  JsonVal *fame_doc;
  JsonVal *title_doc;
  JsonVal *pk_doc;

  int     active_char_idx;
  int64_t active_char_id;
  int     char_loaded_from_disk; /* 1=char_id.json, 2=.tmp recovered, 0=starter fallback */
  char    char_load_note[128];
  int     lang; /* 0=Vietnamese, 1=English */

  AdminModRates rates;
  AdminEvent    events[MAX_EVENTS];
  int           event_count;
  AdminMail     mails[MAX_MAILS];
  int           mail_count;
  int64_t       mail_next_id;
  AdminDebugCfg debug_cfg;

  AdminBackupEntry backups[MAX_BACKUPS];
  int              backup_count;

  int dirty_char;
  int dirty_account;
  int dirty_rates;
  int dirty_events;
  int dirty_mail;
  int dirty_debug;
} AdminState;

extern AdminState g_admin;

void admin_init(int argc, char **argv);
void admin_reload_all(void);
void admin_free_all(void);
void admin_save_lang(void);
void admin_toggle_lang(void);

int  admin_select_character(int idx);
int  admin_create_character(const char *name, int female, int clan);
int  admin_clone_active_character(const char *new_name);
int  admin_delete_active_character(void);

int  admin_save_all(char *msg_out, size_t msg_cap);
int  admin_create_backup(char *name_out, size_t name_cap);
void admin_scan_backups(void);
int  admin_restore_backup(int idx);

int  admin_add_item(int target_list /* 0=bag, 1=worn, 2=storage */, const char *cat, int id, int qty, int refine);
int  admin_add_item_ex(int target_list, const char *cat, int id, int qty, int refine, int rec, int dur_max);
int  admin_add_set(int target_list /* 0=bag, 2=storage */, const DbSet *set);
int  admin_add_title(const DbTitle *t);
void admin_send_mail(int64_t to_char, const char *subject, const char *body,
                     int64_t gold, const char *cat, int item_id, int item_qty);
void admin_add_default_event(void);
int  admin_read_log_tail(char lines[][160], int max_lines);

#endif
