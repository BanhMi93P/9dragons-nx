/* nd_config.c -- runtime root resolution, debug.cfg, and mod_rates.json. */
#include "nd_config.h"
#include "debug_log.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>

Config    config;
Sd2Config sd2_config = { 1, 60, 14.0f, 0 };

NdDebugCfg g_nd_debug_cfg = {
  .verbose = 0,
  .nxlink = 0,
  .skip_boot_test = 0,
  .force_applet_ok = 0,
  .selftest_only = 0,
  .trace_io = 0,
  .hw_astc = 1,
  .view_distance = 150,
  .render_scale = 0.85f,
  .post_fx = -1,
  .shadow_distance = 35.0f,
  .shadow_cascades = 1,
};

NdModRates g_nd_mod_rates = {
  .monster_exp_pct = 100,
  .skill_exp_pct = 100,
  .drop_rate_pct = 100,
  .gold_drop_pct = 100,
  .weapon_refine_rate_pct = 100,
  .refine_no_break = 0,
  .refine_no_downgrade = 0,
  .enable_gm_panel = 0,
  .gm_max_damage = 0,
  .gm_no_cooldown = 0,
  .gm_god_mode = 0,
  .gm_lock_hp_mp = 0,
  .gm_clock_speed = 1.0f,
  .server_phase = 99,
  .level_cap = 300,
  .mob_respawn_pct = 100,
  .boss_respawn_sec = 0,
  .boss_drop_pct = 100,
  .boss_room_extra_sec = 0,
  .boss_room_no_timeout = 0,
  .title_no_cooldown = 0,
  .no_elixir_tox = 0,
  .auto_pickup = 0,
  .move_speed_pct = 100,
  .unlock_all_privilege = 0,
};

static char g_root[256] = GAME_HOME;
static char g_log_path[320] = LOG_NAME;
static int  g_root_resolved = 0;
static char g_root_reason[128] = "default GAME_HOME";

static void trim_ws(char *s) {
  if (!s) return;
  char *p = s;
  while (*p && isspace((unsigned char)*p)) p++;
  if (p != s) memmove(s, p, strlen(p) + 1);
  size_t n = strlen(s);
  while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

static int dir_exists(const char *p) {
  struct stat st;
  return (p && p[0] && stat(p, &st) == 0 && S_ISDIR(st.st_mode));
}

static void mkdir_p_one(const char *p) {
  if (p && p[0]) mkdir(p, 0777);
}

const char *cp_resolve_game_root(int argc, char **argv) {
  if (g_root_resolved) return g_root;

  snprintf(g_root, sizeof(g_root), "%s", GAME_HOME);
  snprintf(g_root_reason, sizeof(g_root_reason), "fallback GAME_HOME");

  if (argc > 0 && argv && argv[0] && argv[0][0]) {
    const char *last_slash = strrchr(argv[0], '/');
    if (last_slash && (size_t)(last_slash - argv[0]) < sizeof(g_root)) {
      char cand[256];
      size_t len = (size_t)(last_slash - argv[0]);
      memcpy(cand, argv[0], len);
      cand[len] = '\0';
      if (len > 0 && dir_exists(cand)) {
        snprintf(g_root, sizeof(g_root), "%s", cand);
        snprintf(g_root_reason, sizeof(g_root_reason), "argv[0] directory");
      }
    }
  }

  /* Ensure core directories exist on SD */
  mkdir_p_one(g_root);
  char sub[320];
  snprintf(sub, sizeof(sub), "%s/logs", g_root);
  mkdir_p_one(sub);
  snprintf(sub, sizeof(sub), "%s/saves", g_root);
  mkdir_p_one(sub);

  snprintf(config.install_root, sizeof(config.install_root), "%s", g_root);
  snprintf(config.package, sizeof(config.package), "%s", CS_PACKAGE);
  snprintf(g_log_path, sizeof(g_log_path), "%s/logs/latest.log", g_root);

  g_root_resolved = 1;
  return g_root;
}

const char *cp_game_root(void) {
  if (!g_root_resolved) return GAME_HOME;
  return g_root;
}

const char *cp_log_path(void) {
  return g_log_path;
}

void cp_root_report(int argc, char **argv) {
  const char *a0 = (argc > 0 && argv && argv[0]) ? argv[0] : "(null)";
  LOGI("config", "game_root=%s (%s), argv[0]=%s", g_root, g_root_reason, a0);
}

static void write_default_debug_cfg(const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return;
  fputs(
    "# 9dragons_nx debug configuration\n"
    "# Place next to 9dragons_nx.nro as debug.cfg\n"
    "\n"
    "# Verbose JNI / dlsym / IL2CPP traces (0 or 1)\n"
    "verbose=0\n"
    "\n"
    "# Mirror logs to nxlink stdout (0 or 1)\n"
    "nxlink=0\n"
    "\n"
    "# Skip Milestone 1 interactive pause if set to 1\n"
    "skip_boot_test=0\n"
    "\n"
    "# Bypass AppletType warning gate (0 or 1)\n"
    "force_applet_ok=0\n"
    "\n"
    "# Run Milestone 1 console self-test only instead of booting Unity (0 or 1)\n"
    "selftest_only=0\n"
    "\n"
    "# Log real SD open calls & missing paths for debugging (0 or 1)\n"
    "trace_io=0\n"
    "\n"
    "# Enable Tegra X1 GM20B hardware ASTC/ETC2 (0=software fallback, 1=hardware)\n"
    "hw_astc=1\n"
    "\n"
    "# Max camera view distance in meters (0=original uncapped, default=150)\n"
    "view_distance=150\n"
    "\n"
    "# Max URP 3D render scale cap (0.50..1.00, 0=unclamped in-game setting; default=0.85)\n"
    "render_scale=0.85\n"
    "\n"
    "# Override URP Post-Processing (-1=use in-game setting, 0=force off, 1=force on; default=-1)\n"
    "post_fx=-1\n"
    "\n"
    "# Max URP shadow distance in meters (0=original uncapped, default=35)\n"
    "shadow_distance=35\n"
    "\n"
    "# Max URP shadow cascade count (0=original uncapped, 1..4=cap, default=1)\n"
    "shadow_cascades=1\n"
    "\n"
    "# Legacy sd2-nx compatibility options\n"
    "log=1\n"
    "fps=60\n",
    f);
  fclose(f);
}

void nd_debug_cfg_load(const char *root) {
  char path[320];
  snprintf(path, sizeof(path), "%s/%s", root ? root : cp_game_root(), CONFIG_NAME);

  FILE *f = fopen(path, "r");
  if (!f) {
    write_default_debug_cfg(path);
    return;
  }

  char line[256];
  while (fgets(line, sizeof(line), f)) {
    char *hash = strchr(line, '#');
    if (hash) *hash = '\0';
    trim_ws(line);
    if (!line[0]) continue;
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = '\0';
    char *k = line;
    char *v = eq + 1;
    trim_ws(k);
    trim_ws(v);
    if (!strcmp(k, "verbose")) g_nd_debug_cfg.verbose = atoi(v) != 0;
    else if (!strcmp(k, "nxlink")) g_nd_debug_cfg.nxlink = atoi(v) != 0;
    else if (!strcmp(k, "skip_boot_test")) g_nd_debug_cfg.skip_boot_test = atoi(v) != 0;
    else if (!strcmp(k, "force_applet_ok")) g_nd_debug_cfg.force_applet_ok = atoi(v) != 0;
    else if (!strcmp(k, "selftest_only")) g_nd_debug_cfg.selftest_only = atoi(v) != 0;
    else if (!strcmp(k, "trace_io")) g_nd_debug_cfg.trace_io = atoi(v) != 0;
    else if (!strcmp(k, "hw_astc")) g_nd_debug_cfg.hw_astc = atoi(v) != 0;
    else if (!strcmp(k, "view_distance")) g_nd_debug_cfg.view_distance = atoi(v);
    else if (!strcmp(k, "render_scale")) g_nd_debug_cfg.render_scale = strtof(v, NULL);
    else if (!strcmp(k, "post_fx")) g_nd_debug_cfg.post_fx = atoi(v);
    else if (!strcmp(k, "shadow_distance")) g_nd_debug_cfg.shadow_distance = strtof(v, NULL);
    else if (!strcmp(k, "shadow_cascades")) g_nd_debug_cfg.shadow_cascades = atoi(v);
    else if (!strcmp(k, "log")) sd2_config.log = atoi(v) != 0;
    else if (!strcmp(k, "fps")) sd2_config.fps = atoi(v) > 0 ? atoi(v) : 60;
  }
  fclose(f);
}

void sd2_config_load(const char *root) {
  nd_debug_cfg_load(root);
}

static int json_get_int(const char *buf, const char *key, int defv) {
  char pat[96];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *p = strstr(buf, pat);
  if (!p) return defv;
  p = strchr(p + strlen(pat), ':');
  if (!p) return defv;
  p++;
  while (*p && (*p == ' ' || *p == '\t')) p++;
  if (!strncmp(p, "true", 4)) return 1;
  if (!strncmp(p, "false", 5)) return 0;
  return atoi(p);
}

static float json_get_float(const char *buf, const char *key, float defv) {
  char pat[96];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *p = strstr(buf, pat);
  if (!p) return defv;
  p = strchr(p + strlen(pat), ':');
  if (!p) return defv;
  p++;
  while (*p && (*p == ' ' || *p == '\t')) p++;
  return (float)atof(p);
}

int nd_mod_rates_save(const char *root) {
  char dir[320], path[352];
  const char *r = root ? root : cp_game_root();
  snprintf(dir, sizeof(dir), "%s/saves", r);
  mkdir_p_one(dir);
  snprintf(path, sizeof(path), "%s/mod_rates.json", dir);

  FILE *f = fopen(path, "w");
  if (!f) return -1;
  fprintf(f,
    "{\n"
    "  \"monster_exp_pct\": %d,\n"
    "  \"skill_exp_pct\": %d,\n"
    "  \"drop_rate_pct\": %d,\n"
    "  \"gold_drop_pct\": %d,\n"
    "  \"weapon_refine_rate_pct\": %d,\n"
    "  \"refine_no_break\": %s,\n"
    "  \"refine_no_downgrade\": %s,\n"
    "  \"enable_gm_panel\": %s,\n"
    "  \"gm_max_damage\": %s,\n"
    "  \"gm_no_cooldown\": %s,\n"
    "  \"gm_god_mode\": %s,\n"
    "  \"gm_lock_hp_mp\": %s,\n"
    "  \"gm_clock_speed\": %.2f,\n"
    "  \"server_phase\": %d,\n"
    "  \"level_cap\": %d,\n"
    "  \"mob_respawn_pct\": %d,\n"
    "  \"boss_respawn_sec\": %d,\n"
    "  \"boss_drop_pct\": %d,\n"
    "  \"boss_room_extra_sec\": %d,\n"
    "  \"boss_room_no_timeout\": %s,\n"
    "  \"title_no_cooldown\": %s,\n"
    "  \"no_elixir_tox\": %s,\n"
    "  \"auto_pickup\": %s,\n"
    "  \"move_speed_pct\": %d,\n"
    "  \"unlock_all_privilege\": %s\n"
    "}\n",
    g_nd_mod_rates.monster_exp_pct,
    g_nd_mod_rates.skill_exp_pct,
    g_nd_mod_rates.drop_rate_pct,
    g_nd_mod_rates.gold_drop_pct,
    g_nd_mod_rates.weapon_refine_rate_pct,
    g_nd_mod_rates.refine_no_break ? "true" : "false",
    g_nd_mod_rates.refine_no_downgrade ? "true" : "false",
    g_nd_mod_rates.enable_gm_panel ? "true" : "false",
    g_nd_mod_rates.gm_max_damage ? "true" : "false",
    g_nd_mod_rates.gm_no_cooldown ? "true" : "false",
    g_nd_mod_rates.gm_god_mode ? "true" : "false",
    g_nd_mod_rates.gm_lock_hp_mp ? "true" : "false",
    g_nd_mod_rates.gm_clock_speed,
    g_nd_mod_rates.server_phase,
    g_nd_mod_rates.level_cap,
    g_nd_mod_rates.mob_respawn_pct,
    g_nd_mod_rates.boss_respawn_sec,
    g_nd_mod_rates.boss_drop_pct,
    g_nd_mod_rates.boss_room_extra_sec,
    g_nd_mod_rates.boss_room_no_timeout ? "true" : "false",
    g_nd_mod_rates.title_no_cooldown ? "true" : "false",
    g_nd_mod_rates.no_elixir_tox ? "true" : "false",
    g_nd_mod_rates.auto_pickup ? "true" : "false",
    g_nd_mod_rates.move_speed_pct,
    g_nd_mod_rates.unlock_all_privilege ? "true" : "false");
  fclose(f);
  fsdevCommitDevice("sdmc");
  return 0;
}

void nd_mod_rates_load(const char *root) {
  char path[352];
  const char *r = root ? root : cp_game_root();
  snprintf(path, sizeof(path), "%s/saves/mod_rates.json", r);

  FILE *f = fopen(path, "r");
  if (!f) {
    nd_mod_rates_save(r);
    return;
  }
  char buf[4096];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = '\0';

  g_nd_mod_rates.monster_exp_pct        = json_get_int(buf, "monster_exp_pct", 100);
  g_nd_mod_rates.skill_exp_pct          = json_get_int(buf, "skill_exp_pct", 100);
  g_nd_mod_rates.drop_rate_pct          = json_get_int(buf, "drop_rate_pct", 100);
  g_nd_mod_rates.gold_drop_pct          = json_get_int(buf, "gold_drop_pct", 100);
  g_nd_mod_rates.weapon_refine_rate_pct = json_get_int(buf, "weapon_refine_rate_pct", 100);
  g_nd_mod_rates.refine_no_break        = json_get_int(buf, "refine_no_break", 0) != 0;
  g_nd_mod_rates.refine_no_downgrade    = json_get_int(buf, "refine_no_downgrade", 0) != 0;
  g_nd_mod_rates.enable_gm_panel        = json_get_int(buf, "enable_gm_panel", 0) != 0;
  g_nd_mod_rates.gm_max_damage          = json_get_int(buf, "gm_max_damage", 0) != 0;
  g_nd_mod_rates.gm_no_cooldown         = json_get_int(buf, "gm_no_cooldown", 0) != 0;
  g_nd_mod_rates.gm_god_mode            = json_get_int(buf, "gm_god_mode", 0) != 0;
  g_nd_mod_rates.gm_lock_hp_mp          = json_get_int(buf, "gm_lock_hp_mp", 0) != 0;
  g_nd_mod_rates.gm_clock_speed         = json_get_float(buf, "gm_clock_speed", 1.0f);
  if (g_nd_mod_rates.gm_clock_speed <= 0.0f) g_nd_mod_rates.gm_clock_speed = 1.0f;
  g_nd_mod_rates.server_phase           = json_get_int(buf, "server_phase", 99);
  g_nd_mod_rates.level_cap              = json_get_int(buf, "level_cap", 300);
  g_nd_mod_rates.mob_respawn_pct        = json_get_int(buf, "mob_respawn_pct", 100);
  if (g_nd_mod_rates.mob_respawn_pct < 10) g_nd_mod_rates.mob_respawn_pct = 10;
  g_nd_mod_rates.boss_respawn_sec       = json_get_int(buf, "boss_respawn_sec", 0);
  if (g_nd_mod_rates.boss_respawn_sec < 0) g_nd_mod_rates.boss_respawn_sec = 0;
  g_nd_mod_rates.boss_drop_pct          = json_get_int(buf, "boss_drop_pct", 100);
  if (g_nd_mod_rates.boss_drop_pct < 10) g_nd_mod_rates.boss_drop_pct = 10;
  g_nd_mod_rates.boss_room_extra_sec    = json_get_int(buf, "boss_room_extra_sec", 0);
  if (g_nd_mod_rates.boss_room_extra_sec < 0) g_nd_mod_rates.boss_room_extra_sec = 0;
  g_nd_mod_rates.boss_room_no_timeout   = json_get_int(buf, "boss_room_no_timeout", 0) != 0;
  g_nd_mod_rates.title_no_cooldown      = json_get_int(buf, "title_no_cooldown", 0) != 0;
  g_nd_mod_rates.no_elixir_tox          = json_get_int(buf, "no_elixir_tox", 0) != 0;
  g_nd_mod_rates.auto_pickup            = json_get_int(buf, "auto_pickup", 0) != 0;
  g_nd_mod_rates.move_speed_pct         = json_get_int(buf, "move_speed_pct", 100);
  if (g_nd_mod_rates.move_speed_pct < 50) g_nd_mod_rates.move_speed_pct = 50;
  g_nd_mod_rates.unlock_all_privilege   = json_get_int(buf, "unlock_all_privilege", 0) != 0;
}
