#include "admin_data.h"
#include "lang.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

AdminState g_admin;

static int dir_exists(const char *p) {
  struct stat st;
  return p && p[0] && stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static int file_exists(const char *p) {
  struct stat st;
  return p && p[0] && stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static void ensure_dir(const char *p) {
  if (p && p[0]) mkdir(p, 0777);
}

static void init_default_rates(AdminModRates *r) {
  memset(r, 0, sizeof(*r));
  r->monster_exp_pct = 100;
  r->skill_exp_pct = 100;
  r->drop_rate_pct = 100;
  r->gold_drop_pct = 100;
  r->weapon_refine_rate_pct = 100;
  r->gm_clock_speed = 1.0f;
  r->server_phase = 99;
  r->level_cap = 300;
  r->mob_respawn_pct = 100;
  r->boss_respawn_sec = 0;
  r->boss_drop_pct = 100;
  r->move_speed_pct = 100;
}

static void load_rates(void) {
  init_default_rates(&g_admin.rates);
  char path[384];
  snprintf(path, sizeof(path), "%s/mod_rates.json", g_admin.saves_dir);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (!buf) return;
  JsonVal *v = json_parse(buf, len);
  free(buf);
  if (!v || v->type != J_OBJECT) { json_free(v); return; }

  AdminModRates *r = &g_admin.rates;
  r->monster_exp_pct        = (int)json_obj_get_i64(v, "monster_exp_pct", 100);
  r->skill_exp_pct          = (int)json_obj_get_i64(v, "skill_exp_pct", 100);
  r->drop_rate_pct          = (int)json_obj_get_i64(v, "drop_rate_pct", 100);
  r->gold_drop_pct          = (int)json_obj_get_i64(v, "gold_drop_pct", 100);
  r->weapon_refine_rate_pct = (int)json_obj_get_i64(v, "weapon_refine_rate_pct", 100);
  r->refine_no_break        = json_obj_get_bool(v, "refine_no_break", 0);
  r->refine_no_downgrade    = json_obj_get_bool(v, "refine_no_downgrade", 0);
  r->enable_gm_panel        = json_obj_get_bool(v, "enable_gm_panel", 0);
  r->gm_max_damage          = json_obj_get_bool(v, "gm_max_damage", 0);
  r->gm_no_cooldown         = json_obj_get_bool(v, "gm_no_cooldown", 0);
  r->gm_god_mode            = json_obj_get_bool(v, "gm_god_mode", 0);
  r->gm_lock_hp_mp          = json_obj_get_bool(v, "gm_lock_hp_mp", 0);
  r->gm_clock_speed         = (float)json_obj_get_f64(v, "gm_clock_speed", 1.0);
  if (r->gm_clock_speed <= 0.05f) r->gm_clock_speed = 1.0f;
  r->server_phase           = (int)json_obj_get_i64(v, "server_phase", 99);
  r->level_cap              = (int)json_obj_get_i64(v, "level_cap", 300);
  r->mob_respawn_pct        = (int)json_obj_get_i64(v, "mob_respawn_pct", 100);
  r->boss_respawn_sec       = (int)json_obj_get_i64(v, "boss_respawn_sec", 0);
  r->boss_drop_pct          = (int)json_obj_get_i64(v, "boss_drop_pct", 100);
  r->boss_room_extra_sec    = (int)json_obj_get_i64(v, "boss_room_extra_sec", 0);
  r->boss_room_no_timeout   = json_obj_get_bool(v, "boss_room_no_timeout", 0);
  r->title_no_cooldown      = json_obj_get_bool(v, "title_no_cooldown", 0);
  r->no_elixir_tox          = json_obj_get_bool(v, "no_elixir_tox", 0);
  r->auto_pickup            = json_obj_get_bool(v, "auto_pickup", 0);
  r->move_speed_pct         = (int)json_obj_get_i64(v, "move_speed_pct", 100);
  r->unlock_all_privilege   = json_obj_get_bool(v, "unlock_all_privilege", 0);
  json_free(v);
}

static int save_rates(void) {
  ensure_dir(g_admin.saves_dir);
  JsonVal *o = json_new_object();
  const AdminModRates *r = &g_admin.rates;
  json_obj_set_i64(o, "monster_exp_pct", r->monster_exp_pct);
  json_obj_set_i64(o, "skill_exp_pct", r->skill_exp_pct);
  json_obj_set_i64(o, "drop_rate_pct", r->drop_rate_pct);
  json_obj_set_i64(o, "gold_drop_pct", r->gold_drop_pct);
  json_obj_set_i64(o, "weapon_refine_rate_pct", r->weapon_refine_rate_pct);
  json_obj_set_bool(o, "refine_no_break", r->refine_no_break);
  json_obj_set_bool(o, "refine_no_downgrade", r->refine_no_downgrade);
  json_obj_set_bool(o, "enable_gm_panel", r->enable_gm_panel);
  json_obj_set_bool(o, "gm_max_damage", r->gm_max_damage);
  json_obj_set_bool(o, "gm_no_cooldown", r->gm_no_cooldown);
  json_obj_set_bool(o, "gm_god_mode", r->gm_god_mode);
  json_obj_set_bool(o, "gm_lock_hp_mp", r->gm_lock_hp_mp);
  json_obj_set_f64(o, "gm_clock_speed", r->gm_clock_speed);
  json_obj_set_i64(o, "server_phase", r->server_phase);
  json_obj_set_i64(o, "level_cap", r->level_cap);
  json_obj_set_i64(o, "mob_respawn_pct", r->mob_respawn_pct);
  json_obj_set_i64(o, "boss_respawn_sec", r->boss_respawn_sec);
  json_obj_set_i64(o, "boss_drop_pct", r->boss_drop_pct);
  json_obj_set_i64(o, "boss_room_extra_sec", r->boss_room_extra_sec);
  json_obj_set_bool(o, "boss_room_no_timeout", r->boss_room_no_timeout);
  json_obj_set_bool(o, "title_no_cooldown", r->title_no_cooldown);
  json_obj_set_bool(o, "no_elixir_tox", r->no_elixir_tox);
  json_obj_set_bool(o, "auto_pickup", r->auto_pickup);
  json_obj_set_i64(o, "move_speed_pct", r->move_speed_pct);
  json_obj_set_bool(o, "unlock_all_privilege", r->unlock_all_privilege);
  size_t len = 0;
  char *txt = json_serialize(o, 1, &len);
  json_free(o);
  char path[384];
  snprintf(path, sizeof(path), "%s/mod_rates.json", g_admin.saves_dir);
  int rc = nd_write_atomic_file(path, txt, len);
  free(txt);
  return rc;
}

static void seed_default_events(void) {
  static const struct {
    int64_t id; int en; const char *tp; const char *nm; int lv; int64_t g;
    const char *cat; int iid; int qty; const char *cp; const char *pk;
  } defs[] = {
    { 1001, 1, "milestone", "Quà Tân Thủ Giang Hồ",       1,    500000, "Elixir",  1, 5, "",         "ev_newbie" },
    { 1002, 1, "milestone", "Phúc Lợi Khai Mở Server",     12,  2000000, "Socket",  1, 3, "",         "ev_open" },
    { 1003, 1, "milestone", "Mốc Cấp 36 - Huyết Long",     36,  5000000, "Potion",  1, 10,"",         "ev_lv36" },
    { 1004, 1, "milestone", "Mốc Cấp 72 - Cao Thủ",        72, 15000000, "Elixir",  5, 5, "",         "ev_lv72" },
    { 1005, 1, "milestone", "Mốc Cấp 108 - Nhất Tông",    108, 50000000, "Elixir", 10, 5, "",         "ev_lv108" },
    { 1006, 1, "boss",      "Săn Boss Thế Giới Cuối Tuần",  1, 10000000, "Box",     1, 2, "",         "ev_world_boss" },
    { 1007, 1, "festival",  "Lễ Hội Trung Thu Võ Lâm",      1,  3000000, "Clothes", 1, 1, "",         "ev_festival" },
    { 1008, 1, "refine",    "Tuần Lễ Cường Hóa Vũ Khí",     1,  5000000, "Resource",1, 10,"",         "ev_refine" },
    { 1009, 1, "coupon",    "Giftcode Bánh Mì Admin",       1, 20000000, "Elixir",  1, 10,"BANHMI01", "ev_coupon_banhmi" },
    { 1010, 0, "pk",        "Đại Hội Tỷ Võ Giang Hồ",      50, 30000000, "Weapon",  1, 1, "",         "ev_pk_war" },
  };
  g_admin.event_count = (int)(sizeof(defs) / sizeof(defs[0]));
  for (int i = 0; i < g_admin.event_count; i++) {
    AdminEvent *e = &g_admin.events[i];
    memset(e, 0, sizeof(*e));
    e->id = defs[i].id; e->enabled = defs[i].en; e->level = defs[i].lv;
    e->gold = defs[i].g; e->itemId = defs[i].iid; e->itemQty = defs[i].qty;
    snprintf(e->type, sizeof(e->type), "%s", defs[i].tp);
    snprintf(e->name, sizeof(e->name), "%s", defs[i].nm);
    snprintf(e->itemCat, sizeof(e->itemCat), "%s", defs[i].cat);
    snprintf(e->coupon, sizeof(e->coupon), "%s", defs[i].cp);
    snprintf(e->phaseKey, sizeof(e->phaseKey), "%s", defs[i].pk);
  }
}

static void load_events(void) {
  g_admin.event_count = 0;
  char path[384];
  snprintf(path, sizeof(path), "%s/admin_events.json", g_admin.saves_dir);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (!buf) { seed_default_events(); return; }
  JsonVal *doc = json_parse(buf, len);
  free(buf);
  JsonVal *arr = doc ? json_obj_get(doc, "events") : NULL;
  if (!arr || arr->type != J_ARRAY) { json_free(doc); seed_default_events(); return; }
  for (size_t i = 0; i < arr->len && g_admin.event_count < MAX_EVENTS; i++) {
    JsonVal *o = arr->items[i];
    if (!o || o->type != J_OBJECT) continue;
    AdminEvent *e = &g_admin.events[g_admin.event_count++];
    memset(e, 0, sizeof(*e));
    e->id = json_obj_get_i64(o, "id", 1001 + (int64_t)i);
    e->enabled = json_obj_get_bool(o, "enabled", 1);
    e->level = (int)json_obj_get_i64(o, "level", 1);
    e->gold = json_obj_get_i64(o, "gold", 0);
    e->itemId = (int)json_obj_get_i64(o, "itemId", 0);
    e->itemQty = (int)json_obj_get_i64(o, "itemQty", 0);
    e->claimed = json_obj_get_bool(o, "claimed", 0);
    snprintf(e->type, sizeof(e->type), "%s", json_obj_get_str(o, "type", "milestone"));
    snprintf(e->name, sizeof(e->name), "%s", json_obj_get_str(o, "name", "Sự Kiện"));
    snprintf(e->itemCat, sizeof(e->itemCat), "%s", json_obj_get_str(o, "itemCat", "Elixir"));
    snprintf(e->coupon, sizeof(e->coupon), "%s", json_obj_get_str(o, "coupon", ""));
    snprintf(e->phaseKey, sizeof(e->phaseKey), "%s", json_obj_get_str(o, "phaseKey", ""));
  }
  json_free(doc);
}

static int save_events(void) {
  ensure_dir(g_admin.saves_dir);
  JsonVal *doc = json_new_object();
  JsonVal *arr = json_new_array();
  for (int i = 0; i < g_admin.event_count; i++) {
    const AdminEvent *e = &g_admin.events[i];
    JsonVal *o = json_new_object();
    json_obj_set_i64(o, "id", e->id);
    json_obj_set_bool(o, "enabled", e->enabled);
    json_obj_set_str(o, "type", e->type);
    json_obj_set_str(o, "name", e->name);
    json_obj_set_i64(o, "level", e->level);
    json_obj_set_i64(o, "gold", e->gold);
    json_obj_set_str(o, "itemCat", e->itemCat);
    json_obj_set_i64(o, "itemId", e->itemId);
    json_obj_set_i64(o, "itemQty", e->itemQty);
    json_obj_set_str(o, "coupon", e->coupon);
    json_obj_set_str(o, "phaseKey", e->phaseKey);
    json_obj_set_bool(o, "claimed", e->claimed);
    json_arr_push(arr, o);
  }
  json_obj_set(doc, "events", arr);
  size_t len = 0;
  char *txt = json_serialize(doc, 1, &len);
  json_free(doc);
  char path[384];
  snprintf(path, sizeof(path), "%s/admin_events.json", g_admin.saves_dir);
  int rc = nd_write_atomic_file(path, txt, len);
  free(txt);
  return rc;
}

static void load_mails(void) {
  g_admin.mail_count = 0;
  g_admin.mail_next_id = 1;
  char path[384];
  snprintf(path, sizeof(path), "%s/admin_mail.json", g_admin.saves_dir);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (!buf) return;
  JsonVal *doc = json_parse(buf, len);
  free(buf);
  if (!doc || doc->type != J_OBJECT) { json_free(doc); return; }
  g_admin.mail_next_id = json_obj_get_i64(doc, "nextId", 1);
  JsonVal *arr = json_obj_get(doc, "mails");
  if (arr && arr->type == J_ARRAY) {
    for (size_t i = 0; i < arr->len && g_admin.mail_count < MAX_MAILS; i++) {
      JsonVal *o = arr->items[i];
      if (!o || o->type != J_OBJECT) continue;
      AdminMail *m = &g_admin.mails[g_admin.mail_count++];
      memset(m, 0, sizeof(*m));
      m->id = json_obj_get_i64(o, "id", 1);
      m->toChar = json_obj_get_i64(o, "toChar", 0);
      m->fromChar = json_obj_get_i64(o, "fromChar", 0);
      m->sentAt = json_obj_get_i64(o, "sentAt", 0);
      m->readAt = json_obj_get_i64(o, "readAt", 0);
      snprintf(m->fromName, sizeof(m->fromName), "%s", json_obj_get_str(o, "fromName", "Admin Bánh Mì"));
      snprintf(m->subject, sizeof(m->subject), "%s", json_obj_get_str(o, "subject", ""));
      snprintf(m->body, sizeof(m->body), "%s", json_obj_get_str(o, "body", ""));
      m->gold = json_obj_get_i64(o, "gold", 0);
      snprintf(m->itemCat, sizeof(m->itemCat), "%s", json_obj_get_str(o, "itemCat", ""));
      m->itemId = (int)json_obj_get_i64(o, "itemId", 0);
      m->itemQty = (int)json_obj_get_i64(o, "itemQty", 0);
      m->claimed = json_obj_get_bool(o, "claimed", 0);
    }
  }
  json_free(doc);
}

static int save_mails(void) {
  ensure_dir(g_admin.saves_dir);
  JsonVal *doc = json_new_object();
  json_obj_set_i64(doc, "nextId", g_admin.mail_next_id);
  JsonVal *arr = json_new_array();
  for (int i = 0; i < g_admin.mail_count; i++) {
    const AdminMail *m = &g_admin.mails[i];
    JsonVal *o = json_new_object();
    json_obj_set_i64(o, "id", m->id);
    json_obj_set_i64(o, "toChar", m->toChar);
    json_obj_set_i64(o, "fromChar", m->fromChar);
    json_obj_set_i64(o, "sentAt", m->sentAt);
    json_obj_set_i64(o, "readAt", m->readAt);
    json_obj_set_str(o, "fromName", m->fromName);
    json_obj_set_str(o, "subject", m->subject);
    json_obj_set_str(o, "body", m->body);
    json_obj_set_i64(o, "gold", m->gold);
    json_obj_set_str(o, "itemCat", m->itemCat);
    json_obj_set_i64(o, "itemId", m->itemId);
    json_obj_set_i64(o, "itemQty", m->itemQty);
    json_obj_set_bool(o, "claimed", m->claimed);
    json_arr_push(arr, o);
  }
  json_obj_set(doc, "mails", arr);
  size_t len = 0;
  char *txt = json_serialize(doc, 1, &len);
  json_free(doc);
  char path[384];
  snprintf(path, sizeof(path), "%s/admin_mail.json", g_admin.saves_dir);
  int rc = nd_write_atomic_file(path, txt, len);
  free(txt);
  return rc;
}

static void load_debug_cfg(void) {
  g_admin.debug_cfg.verbose = 0;
  g_admin.debug_cfg.trace_io = 0;
  g_admin.debug_cfg.nxlink = 0;
  g_admin.debug_cfg.fps = 60;
  char path[384];
  snprintf(path, sizeof(path), "%s/debug.cfg", g_admin.root_dir);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (!buf) return;
  const char *p = buf, *end = buf + len;
  while (p < end) {
    const char *eol = memchr(p, '\n', (size_t)(end - p));
    size_t l = eol ? (size_t)(eol - p) : (size_t)(end - p);
    char line[128];
    if (l >= sizeof(line)) l = sizeof(line) - 1;
    memcpy(line, p, l);
    line[l] = '\0';
    if (line[0] != '#') {
      char *eq = strchr(line, '=');
      if (eq) {
        *eq = '\0';
        int val = atoi(eq + 1);
        if (strstr(line, "verbose")) g_admin.debug_cfg.verbose = val != 0;
        else if (strstr(line, "trace_io")) g_admin.debug_cfg.trace_io = val != 0;
        else if (strstr(line, "nxlink")) g_admin.debug_cfg.nxlink = val != 0;
        else if (strstr(line, "fps") && val > 0) g_admin.debug_cfg.fps = val;
      }
    }
    p = eol ? eol + 1 : end;
  }
  free(buf);
}

static int save_debug_cfg(void) {
  char path[384], txt[512];
  snprintf(path, sizeof(path), "%s/debug.cfg", g_admin.root_dir);
  snprintf(txt, sizeof(txt),
           "# 9dragons_nx debug configuration (edited by 9d_admin v0.1)\n"
           "verbose=%d\n"
           "nxlink=%d\n"
           "skip_boot_test=1\n"
           "force_applet_ok=0\n"
           "selftest_only=0\n"
           "trace_io=%d\n"
           "log=1\n"
           "fps=%d\n",
           g_admin.debug_cfg.verbose,
           g_admin.debug_cfg.nxlink,
           g_admin.debug_cfg.trace_io,
           g_admin.debug_cfg.fps);
  return nd_write_atomic_file(path, txt, strlen(txt));
}

static void parse_nested_books(void) {
  json_free(g_admin.fame_doc); g_admin.fame_doc = NULL;
  json_free(g_admin.title_doc); g_admin.title_doc = NULL;
  json_free(g_admin.pk_doc); g_admin.pk_doc = NULL;

  if (g_admin.char_doc) {
    const char *fs = json_obj_get_str(g_admin.char_doc, "fameBook", "");
    if (fs[0]) g_admin.fame_doc = json_parse(fs, strlen(fs));
    const char *ts = json_obj_get_str(g_admin.char_doc, "titleBook", "");
    if (ts[0]) g_admin.title_doc = json_parse(ts, strlen(ts));
    const char *ps = json_obj_get_str(g_admin.char_doc, "pkRecord", "");
    if (ps[0]) g_admin.pk_doc = json_parse(ps, strlen(ps));
  }
  if (!g_admin.fame_doc || g_admin.fame_doc->type != J_OBJECT) {
    json_free(g_admin.fame_doc);
    g_admin.fame_doc = json_new_object();
    json_obj_set_i64(g_admin.fame_doc, "fame", 0);
    json_obj_set_i64(g_admin.fame_doc, "infamy", 0);
    json_obj_set_i64(g_admin.fame_doc, "kills", 0);
  }
  if (!g_admin.title_doc || g_admin.title_doc->type != J_OBJECT) {
    json_free(g_admin.title_doc);
    g_admin.title_doc = json_new_object();
    JsonVal *slots = json_new_array();
    JsonVal *exp = json_new_array();
    for (int i = 0; i < 100; i++) {
      json_arr_push(slots, json_new_int(0));
      json_arr_push(exp, json_new_int(0));
    }
    json_obj_set(g_admin.title_doc, "slot", slots);
    json_obj_set(g_admin.title_doc, "expiry", exp);
    json_obj_set_i64(g_admin.title_doc, "applied", -1);
    json_obj_set_i64(g_admin.title_doc, "cooldown", 0);
    json_obj_set_i64(g_admin.title_doc, "display", -1);
    json_obj_set_i64(g_admin.title_doc, "displayCooldown", 0);
  }
  if (!g_admin.pk_doc || g_admin.pk_doc->type != J_OBJECT) {
    json_free(g_admin.pk_doc);
    g_admin.pk_doc = json_new_object();
    json_obj_set_i64(g_admin.pk_doc, "wins", 0);
    json_obj_set_i64(g_admin.pk_doc, "losses", 0);
  }
}

static void sync_nested_books_back(void) {
  if (!g_admin.char_doc) return;
  if (g_admin.fame_doc) {
    char *s = json_serialize(g_admin.fame_doc, 0, NULL);
    json_obj_set_str(g_admin.char_doc, "fameBook", s);
    free(s);
  }
  if (g_admin.title_doc) {
    char *s = json_serialize(g_admin.title_doc, 0, NULL);
    json_obj_set_str(g_admin.char_doc, "titleBook", s);
    free(s);
  }
  if (g_admin.pk_doc) {
    char *s = json_serialize(g_admin.pk_doc, 0, NULL);
    json_obj_set_str(g_admin.char_doc, "pkRecord", s);
    free(s);
  }
}

static JsonVal *make_int_array(int count, int64_t fill_val) {
  JsonVal *a = json_new_array();
  for (int i = 0; i < count; i++) json_arr_push(a, json_new_int(fill_val));
  return a;
}

static JsonVal *build_starter_char_doc(int64_t cid, const char *name, int female, int clan) {
  JsonVal *o = json_new_object();
  json_obj_set_i64(o, "version", 2);
  json_obj_set_i64(o, "savedAtUnix", (int64_t)time(NULL));
  json_obj_set_str(o, "name", name);
  json_obj_set_bool(o, "female", female);
  json_obj_set_i64(o, "face", 0);
  json_obj_set_i64(o, "hair", 0);
  json_obj_set_i64(o, "outfit", 0);
  json_obj_set_i64(o, "clan", clan);
  json_obj_set_str(o, "clanName", db_clan_name(clan));
  json_obj_set_i64(o, "classId", 0);
  json_obj_set_i64(o, "grade", 1);
  json_obj_set_i64(o, "level", 1);
  json_obj_set_i64(o, "exp", 0);
  json_obj_set_i64(o, "freePoints", 5);
  json_obj_set_i64(o, "masteryPoints", 0);
  json_obj_set_i64(o, "allocStr", 8);
  json_obj_set_i64(o, "allocDex", 8);
  json_obj_set_i64(o, "allocInt", 8);
  json_obj_set_i64(o, "allocZen", 8);
  json_obj_set_i64(o, "allocCon", 8);
  json_obj_set_i64(o, "hp", 200);
  json_obj_set_i64(o, "mp", 120);
  json_obj_set_i64(o, "externalInjury", 0);
  json_obj_set_i64(o, "internalInjury", 0);
  json_obj_set(o, "elixirBonus", make_int_array(50, 0));
  json_obj_set(o, "elixirMaxGrade", make_int_array(5, 0));
  json_obj_set_i64(o, "wornLayout", 2);
  json_obj_set_i64(o, "elixirTox", 0);
  json_obj_set_str(o, "scene", "TruongTruc_Play");
  json_obj_set_f64(o, "x", 165.0);
  json_obj_set_f64(o, "y", 10.0);
  json_obj_set_f64(o, "z", 145.0);
  json_obj_set_f64(o, "rotY", 0.0);
  json_obj_set_str(o, "respawnScene", "TruongTruc_Play");
  json_obj_set_str(o, "respawnName", "Thôn Thường Trúc");
  json_obj_set_f64(o, "respawnX", 165.0);
  json_obj_set_f64(o, "respawnZ", 145.0);
  json_obj_set_i64(o, "gold", 10000);
  json_obj_set_i64(o, "bagCapacity", 125);
  json_obj_set(o, "bag", json_new_array());
  json_obj_set(o, "worn", json_new_array());
  json_obj_set_i64(o, "contribution", 0);
  json_obj_set_i64(o, "bloodPoint", 0);
  json_obj_set_i64(o, "masterPoints", 0);
  json_obj_set_i64(o, "luck", 0);
  json_obj_set_str(o, "fameBook", "{\"fame\":0,\"infamy\":0,\"kills\":0}");
  json_obj_set_str(o, "pkRecord", "{\"wins\":0,\"losses\":0}");
  {
    JsonVal *dr = json_new_object();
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
    json_obj_set(o, "dress", dr);
  }
  (void)cid;
  return o;
}

int admin_select_character(int idx) {
  json_free(g_admin.char_doc); g_admin.char_doc = NULL;
  g_admin.active_char_idx = -1;
  g_admin.active_char_id = 0;
  g_admin.char_loaded_from_disk = 0;
  g_admin.char_load_note[0] = '\0';

  JsonVal *arr = g_admin.characters_doc ? json_obj_get(g_admin.characters_doc, "characters") : NULL;
  if (!arr || arr->type != J_ARRAY || idx < 0 || (size_t)idx >= arr->len) {
    snprintf(g_admin.char_load_note, sizeof(g_admin.char_load_note),
             "Chưa tìm thấy danh sách nhân vật (%s/characters.json)", g_admin.saves_dir);
    parse_nested_books();
    return -1;
  }
  JsonVal *cs = arr->items[idx];
  int64_t cid = json_obj_get_i64(cs, "id", 0);
  g_admin.active_char_idx = idx;
  g_admin.active_char_id = cid;

  char path[384], tpath[400];
  snprintf(path, sizeof(path), "%s/char_%lld.json", g_admin.saves_dir, (long long)cid);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (buf) {
    g_admin.char_doc = json_parse(buf, len);
    free(buf);
    if (g_admin.char_doc && g_admin.char_doc->type == J_OBJECT)
      g_admin.char_loaded_from_disk = 1;
  }
  if (!g_admin.char_doc || g_admin.char_doc->type != J_OBJECT) {
    json_free(g_admin.char_doc); g_admin.char_doc = NULL;
    snprintf(tpath, sizeof(tpath), "%s.tmp", path);
    size_t tlen = 0;
    char *tbuf = nd_read_file(tpath, &tlen);
    if (tbuf) {
      g_admin.char_doc = json_parse(tbuf, tlen);
      free(tbuf);
      if (g_admin.char_doc && g_admin.char_doc->type == J_OBJECT) {
        g_admin.char_loaded_from_disk = 2;
        len = tlen;
      }
    }
  }
  if (!g_admin.char_doc || g_admin.char_doc->type != J_OBJECT) {
    json_free(g_admin.char_doc);
    g_admin.char_doc = build_starter_char_doc(
        cid,
        json_obj_get_str(cs, "name", "HiepKhach"),
        json_obj_get_bool(cs, "female", 0),
        (int)strtol(json_obj_get_str(cs, "clan", "0"), NULL, 10));
    g_admin.char_loaded_from_disk = 0;
    snprintf(g_admin.char_load_note, sizeof(g_admin.char_load_note),
             TR("Chưa có char_%lld.json hợp lệ trong %s (đang dùng mẫu)",
                "No valid char_%lld.json in %s (using template)"),
             (long long)cid, g_admin.saves_dir);
  } else {
    JsonVal *bg = json_obj_get(g_admin.char_doc, "bag");
    JsonVal *wn = json_obj_get(g_admin.char_doc, "worn");
    int bc = (bg && bg->type == J_ARRAY) ? (int)bg->len : 0;
    int wc = (wn && wn->type == J_ARRAY) ? (int)wn->len : 0;
    snprintf(g_admin.char_load_note, sizeof(g_admin.char_load_note),
             TR("Đã đọc %s/char_%lld.json%s (%zu B | Túi:%d Mặc:%d)",
                "Loaded %s/char_%lld.json%s (%zu B | Bag:%d Worn:%d)"),
             g_admin.saves_dir, (long long)cid,
             (g_admin.char_loaded_from_disk == 2) ? ".tmp" : "",
             len, bc, wc);
  }
  parse_nested_books();
  g_admin.dirty_char = 0;
  return 0;
}

void admin_scan_backups(void) {
  g_admin.backup_count = 0;
  char bdir[384];
  snprintf(bdir, sizeof(bdir), "%s/backups", g_admin.saves_dir);
  DIR *d = opendir(bdir);
  if (!d) return;
  struct dirent *ent;
  while ((ent = readdir(d)) != NULL && g_admin.backup_count < MAX_BACKUPS) {
    if (ent->d_name[0] == '.') continue;
    char full[512];
    snprintf(full, sizeof(full), "%s/%s", bdir, ent->d_name);
    if (dir_exists(full)) {
      snprintf(g_admin.backups[g_admin.backup_count++].name, 64, "%s", ent->d_name);
    }
  }
  closedir(d);
  /* Sort newest first lexicographically */
  for (int i = 0; i < g_admin.backup_count; i++) {
    for (int j = i + 1; j < g_admin.backup_count; j++) {
      if (strcmp(g_admin.backups[j].name, g_admin.backups[i].name) > 0) {
        AdminBackupEntry tmp = g_admin.backups[i];
        g_admin.backups[i] = g_admin.backups[j];
        g_admin.backups[j] = tmp;
      }
    }
  }
}

void admin_reload_all(void) {
  json_free(g_admin.characters_doc); g_admin.characters_doc = NULL;
  json_free(g_admin.meta_doc);       g_admin.meta_doc = NULL;
  json_free(g_admin.account_doc);    g_admin.account_doc = NULL;
  json_free(g_admin.char_doc);       g_admin.char_doc = NULL;

  char path[384];
  size_t len = 0;
  char *buf = NULL;

  snprintf(path, sizeof(path), "%s/meta.json", g_admin.saves_dir);
  if ((buf = nd_read_file(path, &len)) != NULL) { g_admin.meta_doc = json_parse(buf, len); free(buf); }
  if (!g_admin.meta_doc || g_admin.meta_doc->type != J_OBJECT) {
    json_free(g_admin.meta_doc);
    g_admin.meta_doc = json_new_object();
    json_obj_set_i64(g_admin.meta_doc, "nextId", 1);
    json_obj_set_i64(g_admin.meta_doc, "accountRevision", 1);
    json_obj_set_str(g_admin.meta_doc, "account", "offline");
  }

  snprintf(path, sizeof(path), "%s/characters.json", g_admin.saves_dir);
  if ((buf = nd_read_file(path, &len)) != NULL) { g_admin.characters_doc = json_parse(buf, len); free(buf); }
  if (!g_admin.characters_doc || g_admin.characters_doc->type != J_OBJECT) {
    json_free(g_admin.characters_doc);
    g_admin.characters_doc = json_new_object();
    json_obj_set(g_admin.characters_doc, "characters", json_new_array());
  }

  snprintf(path, sizeof(path), "%s/account.json", g_admin.saves_dir);
  if ((buf = nd_read_file(path, &len)) != NULL) { g_admin.account_doc = json_parse(buf, len); free(buf); }
  if (!g_admin.account_doc || g_admin.account_doc->type != J_OBJECT) {
    json_free(g_admin.account_doc);
    g_admin.account_doc = json_new_object();
    json_obj_set_i64(g_admin.account_doc, "version", 1);
    json_obj_set_i64(g_admin.account_doc, "storageSlots", 60);
    json_obj_set_i64(g_admin.account_doc, "storageGold", 0);
    json_obj_set_i64(g_admin.account_doc, "kimLong", 0);
    json_obj_set(g_admin.account_doc, "storage", json_new_array());
  }

  load_rates();
  load_events();
  load_mails();
  load_debug_cfg();
  admin_scan_backups();
  int best_idx = 0;
  JsonVal *carr = g_admin.characters_doc ? json_obj_get(g_admin.characters_doc, "characters") : NULL;
  if (carr && carr->type == J_ARRAY && carr->len > 1) {
    int64_t best_ts = -1;
    for (size_t i = 0; i < carr->len; i++) {
      int64_t ts = json_obj_get_i64(carr->items[i], "updatedAt", 0);
      if (ts > best_ts) { best_ts = ts; best_idx = (int)i; }
    }
  }
  admin_select_character(best_idx);

  g_admin.dirty_char = g_admin.dirty_account = g_admin.dirty_rates = 0;
  g_admin.dirty_events = g_admin.dirty_mail = g_admin.dirty_debug = 0;
}

static void load_lang(void) {
  g_admin.lang = 0;
  char path[384];
  snprintf(path, sizeof(path), "%s/admin_lang.cfg", g_admin.root_dir);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (!buf) return;
  if (strstr(buf, "en") || strstr(buf, "=1")) g_admin.lang = 1;
  free(buf);
}

void admin_save_lang(void) {
  char path[384];
  snprintf(path, sizeof(path), "%s/admin_lang.cfg", g_admin.root_dir);
  const char *txt = g_admin.lang ? "lang=en\n" : "lang=vi\n";
  nd_write_atomic_file(path, txt, strlen(txt));
}

void admin_toggle_lang(void) {
  g_admin.lang = !g_admin.lang;
  admin_save_lang();
}

void admin_init(int argc, char **argv) {
  memset(&g_admin, 0, sizeof(g_admin));
  snprintf(g_admin.root_dir, sizeof(g_admin.root_dir), "sdmc:/switch/9dragons_nx");
  if (argc > 0 && argv && argv[0]) {
    const char *sl = strrchr(argv[0], '/');
    if (sl && (size_t)(sl - argv[0]) < sizeof(g_admin.root_dir)) {
      char cand[256];
      size_t n = (size_t)(sl - argv[0]);
      memcpy(cand, argv[0], n);
      cand[n] = '\0';
      char probe_s[320], probe_n[320];
      snprintf(probe_s, sizeof(probe_s), "%s/saves", cand);
      snprintf(probe_n, sizeof(probe_n), "%s/9dragons_nx.nro", cand);
      if (dir_exists(probe_s) || file_exists(probe_n))
        snprintf(g_admin.root_dir, sizeof(g_admin.root_dir), "%s", cand);
    }
  }
  snprintf(g_admin.saves_dir, sizeof(g_admin.saves_dir), "%s/saves", g_admin.root_dir);
  ensure_dir(g_admin.root_dir);
  ensure_dir(g_admin.saves_dir);
  load_lang();
  admin_reload_all();
}

void admin_free_all(void) {
  json_free(g_admin.characters_doc);
  json_free(g_admin.meta_doc);
  json_free(g_admin.account_doc);
  json_free(g_admin.char_doc);
  json_free(g_admin.fame_doc);
  json_free(g_admin.title_doc);
  json_free(g_admin.pk_doc);
  memset(&g_admin, 0, sizeof(g_admin));
}

int admin_create_backup(char *name_out, size_t name_cap) {
  char broot[384], bdir[448];
  snprintf(broot, sizeof(broot), "%s/backups", g_admin.saves_dir);
  ensure_dir(broot);

  time_t t = time(NULL);
  struct tm *tmv = localtime(&t);
  char stamp[48];
  if (tmv)
    snprintf(stamp, sizeof(stamp), "bk_%04d%02d%02d_%02d%02d%02d",
             tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday,
             tmv->tm_hour, tmv->tm_min, tmv->tm_sec);
  else
    snprintf(stamp, sizeof(stamp), "bk_%lld", (long long)t);

  snprintf(bdir, sizeof(bdir), "%s/%s", broot, stamp);
  ensure_dir(bdir);

  DIR *d = opendir(g_admin.saves_dir);
  if (d) {
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
      size_t nl = strlen(ent->d_name);
      if (nl > 5 && strcmp(ent->d_name + nl - 5, ".json") == 0) {
        char sp[512], dp[512];
        snprintf(sp, sizeof(sp), "%s/%s", g_admin.saves_dir, ent->d_name);
        snprintf(dp, sizeof(dp), "%s/%s", bdir, ent->d_name);
        size_t fl = 0;
        char *buf = nd_read_file(sp, &fl);
        if (buf) {
          nd_write_atomic_file(dp, buf, fl);
          free(buf);
        }
      }
    }
    closedir(d);
  }
  if (name_out && name_cap) snprintf(name_out, name_cap, "%s", stamp);
  admin_scan_backups();
  return 0;
}

int admin_restore_backup(int idx) {
  if (idx < 0 || idx >= g_admin.backup_count) return -1;
  char bdir[448];
  snprintf(bdir, sizeof(bdir), "%s/backups/%s", g_admin.saves_dir, g_admin.backups[idx].name);
  DIR *d = opendir(bdir);
  if (!d) return -1;
  struct dirent *ent;
  while ((ent = readdir(d)) != NULL) {
    size_t nl = strlen(ent->d_name);
    if (nl > 5 && strcmp(ent->d_name + nl - 5, ".json") == 0) {
      char sp[512], dp[512];
      snprintf(sp, sizeof(sp), "%s/%s", bdir, ent->d_name);
      snprintf(dp, sizeof(dp), "%s/%s", g_admin.saves_dir, ent->d_name);
      size_t fl = 0;
      char *buf = nd_read_file(sp, &fl);
      if (buf) {
        nd_write_atomic_file(dp, buf, fl);
        free(buf);
      }
    }
  }
  closedir(d);
  admin_reload_all();
  return 0;
}

int admin_save_all(char *msg_out, size_t msg_cap) {
  int any = g_admin.dirty_char || g_admin.dirty_account || g_admin.dirty_rates ||
            g_admin.dirty_events || g_admin.dirty_mail || g_admin.dirty_debug;
  if (!any) {
    if (msg_out && msg_cap) snprintf(msg_out, msg_cap, "%s",
                                     TR("Không có thay đổi nào — giữ nguyên toàn bộ save.",
                                        "No pending changes — saves left untouched."));
    return 0;
  }

  ensure_dir(g_admin.saves_dir);
  admin_create_backup(NULL, 0);

  if (g_admin.dirty_char && g_admin.char_doc && g_admin.active_char_id > 0) {
    sync_nested_books_back();
    json_obj_set_i64(g_admin.char_doc, "savedAtUnix", (int64_t)time(NULL));
    char cpath[384];
    snprintf(cpath, sizeof(cpath), "%s/char_%lld.json", g_admin.saves_dir, (long long)g_admin.active_char_id);
    size_t len = 0;
    char *txt = json_serialize(g_admin.char_doc, 1, &len);
    nd_write_atomic_file(cpath, txt, len);
    free(txt);
    g_admin.char_loaded_from_disk = 1;

    /* Sync summary back into characters.json */
    JsonVal *arr = json_obj_get(g_admin.characters_doc, "characters");
    JsonVal *cs = json_arr_get(arr, (size_t)g_admin.active_char_idx);
    if (cs && cs->type == J_OBJECT) {
      json_obj_set_str(cs, "name", json_obj_get_str(g_admin.char_doc, "name", "HiepKhach"));
      json_obj_set_bool(cs, "female", json_obj_get_bool(g_admin.char_doc, "female", 0));
      json_obj_set_i64(cs, "face", json_obj_get_i64(g_admin.char_doc, "face", 0));
      json_obj_set_i64(cs, "hair", json_obj_get_i64(g_admin.char_doc, "hair", 0));
      json_obj_set_i64(cs, "outfit", json_obj_get_i64(g_admin.char_doc, "outfit", 0));
      json_obj_set_i64(cs, "level", json_obj_get_i64(g_admin.char_doc, "level", 1));
      char cb[16];
      snprintf(cb, sizeof(cb), "%lld", (long long)json_obj_get_i64(g_admin.char_doc, "clan", 0));
      json_obj_set_str(cs, "clan", cb);
      json_obj_set_str(cs, "scene", json_obj_get_str(g_admin.char_doc, "scene", "TruongTruc_Play"));
      json_obj_set_i64(cs, "revision", json_obj_get_i64(cs, "revision", 1) + 1);
      json_obj_set_i64(cs, "updatedAt", (int64_t)time(NULL));
    }
  }

  if (g_admin.dirty_char && g_admin.characters_doc) {
    char p[384];
    snprintf(p, sizeof(p), "%s/characters.json", g_admin.saves_dir);
    size_t len = 0;
    char *txt = json_serialize(g_admin.characters_doc, 1, &len);
    nd_write_atomic_file(p, txt, len);
    free(txt);
  }
  if (g_admin.dirty_char && g_admin.meta_doc) {
    char p[384];
    snprintf(p, sizeof(p), "%s/meta.json", g_admin.saves_dir);
    size_t len = 0;
    char *txt = json_serialize(g_admin.meta_doc, 1, &len);
    nd_write_atomic_file(p, txt, len);
    free(txt);
  }
  if (g_admin.dirty_account && g_admin.account_doc) {
    json_obj_set_i64(g_admin.account_doc, "savedAtUnix", (int64_t)time(NULL));
    char p[384];
    snprintf(p, sizeof(p), "%s/account.json", g_admin.saves_dir);
    size_t len = 0;
    char *txt = json_serialize(g_admin.account_doc, 1, &len);
    nd_write_atomic_file(p, txt, len);
    free(txt);
  }
  if (g_admin.dirty_rates)  save_rates();
  if (g_admin.dirty_events) save_events();
  if (g_admin.dirty_mail)   save_mails();
  if (g_admin.dirty_debug)  save_debug_cfg();

  g_admin.dirty_char = g_admin.dirty_account = g_admin.dirty_rates = 0;
  g_admin.dirty_events = g_admin.dirty_mail = g_admin.dirty_debug = 0;
  if (msg_out && msg_cap) snprintf(msg_out, msg_cap, "%s",
                                   TR("Đã sao lưu & lưu toàn bộ thay đổi lên SD!",
                                      "Backed up & saved all changes to SD card!"));
  return 0;
}

int admin_create_character(const char *name, int female, int clan) {
  if (!name || !name[0] || !g_admin.characters_doc || !g_admin.meta_doc) return -1;
  JsonVal *arr = json_obj_get(g_admin.characters_doc, "characters");
  if (!arr || arr->type != J_ARRAY || arr->len >= 16) return -1;
  int64_t cid = json_obj_get_i64(g_admin.meta_doc, "nextId", 1);
  json_obj_set_i64(g_admin.meta_doc, "nextId", cid + 1);

  int64_t now = (int64_t)time(NULL);
  JsonVal *cs = json_new_object();
  char cb[16];
  snprintf(cb, sizeof(cb), "%d", clan);
  json_obj_set_i64(cs, "id", cid);
  json_obj_set_str(cs, "name", name);
  json_obj_set_bool(cs, "female", female);
  json_obj_set_i64(cs, "face", 0);
  json_obj_set_i64(cs, "hair", 0);
  json_obj_set_i64(cs, "outfit", 0);
  json_obj_set_i64(cs, "level", 1);
  json_obj_set_str(cs, "clan", cb);
  json_obj_set_str(cs, "scene", "TruongTruc_Play");
  json_obj_set_i64(cs, "revision", 1);
  json_obj_set_i64(cs, "createdAt", now);
  json_obj_set_i64(cs, "updatedAt", now);
  json_obj_set_i64(cs, "deletePendingUntil", 0);
  json_obj_set_bool(cs, "pickLook", 0);
  json_arr_push(arr, cs);

  JsonVal *doc = build_starter_char_doc(cid, name, female, clan);
  char cpath[384];
  snprintf(cpath, sizeof(cpath), "%s/char_%lld.json", g_admin.saves_dir, (long long)cid);
  size_t len = 0;
  char *txt = json_serialize(doc, 1, &len);
  nd_write_atomic_file(cpath, txt, len);
  free(txt);
  json_free(doc);

  admin_select_character((int)arr->len - 1);
  g_admin.dirty_char = 1;
  return 0;
}

int admin_clone_active_character(const char *new_name) {
  if (!g_admin.char_doc || !new_name || !new_name[0]) return -1;
  JsonVal *arr = json_obj_get(g_admin.characters_doc, "characters");
  if (!arr || arr->type != J_ARRAY || arr->len >= 16) return -1;
  int64_t cid = json_obj_get_i64(g_admin.meta_doc, "nextId", 1);
  json_obj_set_i64(g_admin.meta_doc, "nextId", cid + 1);

  sync_nested_books_back();
  JsonVal *clone_doc = json_clone(g_admin.char_doc);
  json_obj_set_str(clone_doc, "name", new_name);
  char cpath[384];
  snprintf(cpath, sizeof(cpath), "%s/char_%lld.json", g_admin.saves_dir, (long long)cid);
  size_t len = 0;
  char *txt = json_serialize(clone_doc, 1, &len);
  nd_write_atomic_file(cpath, txt, len);
  free(txt);
  json_free(clone_doc);

  JsonVal *src_cs = json_arr_get(arr, (size_t)g_admin.active_char_idx);
  JsonVal *cs = src_cs ? json_clone(src_cs) : json_new_object();
  json_obj_set_i64(cs, "id", cid);
  json_obj_set_str(cs, "name", new_name);
  json_arr_push(arr, cs);

  admin_select_character((int)arr->len - 1);
  g_admin.dirty_char = 1;
  return 0;
}

int admin_delete_active_character(void) {
  JsonVal *arr = json_obj_get(g_admin.characters_doc, "characters");
  if (!arr || arr->type != J_ARRAY || g_admin.active_char_idx < 0 ||
      (size_t)g_admin.active_char_idx >= arr->len) return -1;
  char cpath[384];
  snprintf(cpath, sizeof(cpath), "%s/char_%lld.json", g_admin.saves_dir, (long long)g_admin.active_char_id);
  remove(cpath);
  json_arr_remove(arr, (size_t)g_admin.active_char_idx);
  admin_select_character(0);
  g_admin.dirty_char = 1;
  return 0;
}

int admin_add_item_ex(int target_list, const char *cat, int id, int qty, int refine, int rec, int dur_max) {
  JsonVal *root = (target_list == 2) ? g_admin.account_doc : g_admin.char_doc;
  const char *key = (target_list == 2) ? "storage" : (target_list == 1 ? "worn" : "bag");
  if (!root || !cat || strcasecmp(cat, "CashShop") == 0) return -1;
  JsonVal *arr = json_obj_get(root, key);
  if (!arr || arr->type != J_ARRAY) {
    arr = json_new_array();
    json_obj_set(root, key, arr);
  }

  int used[256] = {0};
  for (size_t i = 0; i < arr->len; i++) {
    int s = (int)json_obj_get_i64(arr->items[i], "slot", -1);
    if (s >= 0 && s < 256) used[s] = 1;
  }
  int free_slot = -1;
  if (target_list == 0) {
    int page_open[5] = { 1, 0, 0, 0, 0 };
    JsonVal *worn = json_obj_get(root, "worn");
    if (worn && worn->type == J_ARRAY) {
      for (size_t i = 0; i < worn->len; i++) {
        JsonVal *wi = worn->items[i];
        int ws = (int)json_obj_get_i64(wi, "slot", -1);
        int64_t wq = json_obj_get_i64(wi, "qty", 0);
        const char *wc = json_obj_get_str(wi, "category", "");
        if (wq < 1 || !wc || !wc[0]) continue;
        if (ws == 23) page_open[1] = 1;
        else if (ws == 24) page_open[2] = 1;
        else if (ws == 21) page_open[3] = 1;
        else if (ws == 22) page_open[4] = 1;
      }
    }
    for (int s = 0; s < 125; s++) {
      if (page_open[s / 25] && !used[s]) {
        free_slot = s;
        break;
      }
    }
    if (free_slot < 0) return -2;
  } else {
    for (int s = 0; s < 255; s++) {
      if (!used[s]) {
        free_slot = s;
        break;
      }
    }
    if (free_slot < 0) return -2;
  }

  JsonVal *it = json_new_object();
  json_obj_set_i64(it, "slot", free_slot);
  json_obj_set_str(it, "category", cat);
  json_obj_set_i64(it, "id", id);
  json_obj_set_i64(it, "qty", qty < 1 ? 1 : qty);
  json_obj_set_i64(it, "rec", rec > 0 ? rec : 0);
  json_obj_set_i64(it, "refine", refine);
  json_obj_set_i64(it, "extreme", 0);
  json_obj_set_i64(it, "holes", 0);
  json_obj_set_i64(it, "reduction", 0);
  json_obj_set_i64(it, "strCur", 0);
  json_obj_set_i64(it, "strMax", 0);
  json_obj_set_i64(it, "longle", 0);
  json_obj_set_i64(it, "durCur", dur_max > 0 ? dur_max : 0);
  json_obj_set_i64(it, "durMax", dur_max > 0 ? dur_max : 0);
  json_obj_set(it, "gems", json_new_array());
  json_obj_set(it, "gemRec", json_new_array());
  json_obj_set(it, "optState", json_new_array());
  json_obj_set(it, "optValue", json_new_array());
  json_obj_set(it, "optGrade", json_new_array());
  json_obj_set(it, "optLevel", json_new_array());
  json_obj_set_i64(it, "optRefine", 0);
  json_obj_set_i64(it, "optLock", 0);
  json_obj_set_i64(it, "restoreFlag", 0);
  json_obj_set_i64(it, "optKindP1", 0);
  json_obj_set_i64(it, "expireUtc", 0);
  json_obj_set_i64(it, "expireAt", 0);
  json_obj_set_i64(it, "uid", 0);
  json_obj_set_i64(it, "cbranch", 0);
  json_obj_set_i64(it, "sealSlots", 0);
  json_obj_set_i64(it, "bound", 0);
  json_obj_set_i64(it, "cuuThan", 0);
  json_arr_push(arr, it);

  if (target_list == 2) g_admin.dirty_account = 1;
  else g_admin.dirty_char = 1;
  return 0;
}

int admin_add_item(int target_list, const char *cat, int id, int qty, int refine) {
  return admin_add_item_ex(target_list, cat, id, qty, refine, 0, 0);
}

int admin_add_set(int target_list, const DbSet *set) {
  if (!set || set->piece_count <= 0) return -1;
  JsonVal *root = (target_list == 2) ? g_admin.account_doc : g_admin.char_doc;
  const char *key = (target_list == 2) ? "storage" : "bag";
  if (!root) return -1;

  JsonVal *arr = json_obj_get(root, key);
  int used[256] = {0};
  if (arr && arr->type == J_ARRAY) {
    for (size_t i = 0; i < arr->len; i++) {
      int s = (int)json_obj_get_i64(arr->items[i], "slot", -1);
      if (s >= 0 && s < 256) used[s] = 1;
    }
  }

  int free_cnt = 0;
  if (target_list == 0) {
    int page_open[5] = { 1, 0, 0, 0, 0 };
    JsonVal *worn = json_obj_get(root, "worn");
    if (worn && worn->type == J_ARRAY) {
      for (size_t i = 0; i < worn->len; i++) {
        JsonVal *wi = worn->items[i];
        int ws = (int)json_obj_get_i64(wi, "slot", -1);
        int64_t wq = json_obj_get_i64(wi, "qty", 0);
        const char *wc = json_obj_get_str(wi, "category", "");
        if (wq < 1 || !wc || !wc[0]) continue;
        if (ws == 23) page_open[1] = 1;
        else if (ws == 24) page_open[2] = 1;
        else if (ws == 21) page_open[3] = 1;
        else if (ws == 22) page_open[4] = 1;
      }
    }
    for (int s = 0; s < 125; s++) {
      if (page_open[s / 25] && !used[s]) free_cnt++;
    }
  } else {
    for (int s = 0; s < 255; s++) {
      if (!used[s]) free_cnt++;
    }
  }
  if (free_cnt < set->piece_count) return -2;

  for (int i = 0; i < set->piece_count; i++) {
    const DbSetPiece *pc = &set->pieces[i];
    int rc = admin_add_item_ex(target_list, pc->category, pc->id, 1, 0, pc->rec, pc->dur_max);
    if (rc < 0) return rc;
  }
  return 0;
}

int admin_add_title(const DbTitle *t) {
  if (!t || !g_admin.title_doc) return -1;
  JsonVal *slots = json_obj_get(g_admin.title_doc, "slot");
  JsonVal *exp   = json_obj_get(g_admin.title_doc, "expiry");
  if (!slots || slots->type != J_ARRAY) {
    slots = json_new_array();
    json_obj_set(g_admin.title_doc, "slot", slots);
  }
  if (!exp || exp->type != J_ARRAY) {
    exp = json_new_array();
    json_obj_set(g_admin.title_doc, "expiry", exp);
  }
  int need_len = t->slot_first + (t->slot_count > 0 ? t->slot_count : 1);
  if (need_len < 100) need_len = 100;
  while ((int)slots->len < need_len) json_arr_push(slots, json_new_int(0));
  while ((int)exp->len < need_len)   json_arr_push(exp, json_new_int(0));

  for (size_t i = 0; i < slots->len; i++) {
    if (slots->items[i]->type == J_INT && slots->items[i]->ival == t->id)
      return (int)i;
  }
  int target = -1;
  int lo = t->slot_first >= 0 ? t->slot_first : 0;
  int hi = lo + (t->slot_count > 0 ? t->slot_count : 1);
  for (int i = lo; i < hi && i < (int)slots->len; i++) {
    if (slots->items[i]->ival <= 0) { target = i; break; }
  }
  if (target < 0) {
    for (int i = 0; i < (int)slots->len; i++) {
      if (slots->items[i]->ival <= 0) { target = i; break; }
    }
  }
  if (target < 0) target = lo;
  slots->items[target]->ival = t->id;
  exp->items[target]->ival = 0;
  g_admin.dirty_char = 1;
  return target;
}

void admin_send_mail(int64_t to_char, const char *subject, const char *body,
                     int64_t gold, const char *cat, int item_id, int item_qty) {
  if (g_admin.mail_count >= MAX_MAILS) return;
  AdminMail *m = &g_admin.mails[g_admin.mail_count++];
  memset(m, 0, sizeof(*m));
  m->id = g_admin.mail_next_id++;
  m->toChar = to_char;
  m->fromChar = 0;
  m->sentAt = (int64_t)time(NULL);
  snprintf(m->fromName, sizeof(m->fromName), "Admin Bánh Mì");
  snprintf(m->subject, sizeof(m->subject), "%s", (subject && subject[0]) ? subject : TR("Quà từ Admin", "Admin Gift"));
  snprintf(m->body, sizeof(m->body), "%s", (body && body[0]) ? body : TR("Chúc đại hiệp hành tẩu giang hồ vui vẻ!", "Safe travels across the Land!"));
  m->gold = gold;
  if (cat && cat[0] && item_id > 0 && item_qty > 0) {
    snprintf(m->itemCat, sizeof(m->itemCat), "%s", cat);
    m->itemId = item_id;
    m->itemQty = item_qty;
  }
  g_admin.dirty_mail = 1;
}

void admin_add_default_event(void) {
  if (g_admin.event_count >= MAX_EVENTS) return;
  int64_t max_id = 1000;
  for (int i = 0; i < g_admin.event_count; i++)
    if (g_admin.events[i].id > max_id) max_id = g_admin.events[i].id;
  AdminEvent *e = &g_admin.events[g_admin.event_count++];
  memset(e, 0, sizeof(*e));
  e->id = max_id + 1;
  e->enabled = 1;
  e->level = 1;
  e->gold = 1000000;
  snprintf(e->type, sizeof(e->type), "milestone");
  snprintf(e->name, sizeof(e->name), "%s #%lld", TR("Sự Kiện Mới", "New Event"), (long long)(e->id - 1000));
  snprintf(e->itemCat, sizeof(e->itemCat), "Elixir");
  e->itemId = 1;
  e->itemQty = 5;
  snprintf(e->phaseKey, sizeof(e->phaseKey), "ev_custom_%lld", (long long)e->id);
  g_admin.dirty_events = 1;
}

int admin_read_log_tail(char lines[][160], int max_lines) {
  char path[384];
  snprintf(path, sizeof(path), "%s/logs/latest.log", g_admin.root_dir);
  size_t len = 0;
  char *buf = nd_read_file(path, &len);
  if (!buf) return 0;

  int total = 0;
  const char **starts = calloc(4096, sizeof(const char *));
  size_t *lens = calloc(4096, sizeof(size_t));
  if (starts && lens) {
    const char *p = buf, *end = buf + len;
    while (p < end) {
      const char *eol = memchr(p, '\n', (size_t)(end - p));
      size_t l = eol ? (size_t)(eol - p) : (size_t)(end - p);
      if (l > 0 && p[l - 1] == '\r') l--;
      if (total < 4096) {
        starts[total] = p;
        lens[total] = l;
        total++;
      } else {
        memmove(starts, starts + 1, 4095 * sizeof(const char *));
        memmove(lens, lens + 1, 4095 * sizeof(size_t));
        starts[4095] = p;
        lens[4095] = l;
      }
      p = eol ? eol + 1 : end;
    }
    int start_idx = total > max_lines ? total - max_lines : 0;
    int out = 0;
    for (int i = start_idx; i < total && out < max_lines; i++) {
      size_t n = lens[i] >= 159 ? 159 : lens[i];
      memcpy(lines[out], starts[i], n);
      lines[out][n] = '\0';
      out++;
    }
    free(starts);
    free(lens);
    free(buf);
    return out;
  }
  free(starts);
  free(lens);
  free(buf);
  return 0;
}
