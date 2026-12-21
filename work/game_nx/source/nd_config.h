/* nd_config.h -- 9Dragons NX runtime configuration & admin mod rates. */
#ifndef ND_CONFIG_H
#define ND_CONFIG_H

#include "config.h"
#include "sd2_config.h"
#include "sd2_root.h"

typedef struct {
  int verbose;
  int nxlink;
  int skip_boot_test;
  int force_applet_ok;
  int selftest_only;
  int trace_io;
  int hw_astc;
  int view_distance;
  float render_scale;
  int post_fx;
  float shadow_distance;
  int shadow_cascades;
} NdDebugCfg;

typedef struct {
  int   monster_exp_pct;        /* 100 = 1x, 500 = 5x */
  int   skill_exp_pct;          /* 100 = 1x */
  int   drop_rate_pct;          /* 100 = 1x */
  int   gold_drop_pct;          /* 100 = 1x */
  int   weapon_refine_rate_pct; /* 100 = normal, 1000 = 10x / guaranteed */
  int   refine_no_break;        /* 1 = prevent item destruction */
  int   refine_no_downgrade;    /* 1 = prevent refine level drop */
  int   enable_gm_panel;        /* 1 = reveal IngameUI_GM */
  int   gm_max_damage;
  int   gm_no_cooldown;
  int   gm_god_mode;
  int   gm_lock_hp_mp;
  float gm_clock_speed;         /* 1.0 = normal */
  int   server_phase;           /* 1..99 live gate phase */
  int   level_cap;              /* 12..300 server level cap */
  int   mob_respawn_pct;        /* 100 = normal, 20 = 5x faster */
  int   boss_respawn_sec;       /* 0 = normal, >0 = fixed seconds */
  int   boss_drop_pct;          /* 100 = normal bonus */
  int   boss_room_extra_sec;    /* extra seconds in BossRoomRuntime */
  int   boss_room_no_timeout;   /* 1 = freeze BossRoom timer */
  int   title_no_cooldown;      /* 1 = TitleBook.GmNoCooldown */
  int   no_elixir_tox;          /* 1 = ignore elixir toxicity stage */
  int   auto_pickup;            /* 1 = LootSystem.autoPickup = true */
  int   move_speed_pct;         /* 100 = normal, 150 = 1.5x */
  int   unlock_all_privilege;   /* 1 = privilege pass/pack unlocked */
} NdModRates;

extern NdDebugCfg g_nd_debug_cfg;
extern NdModRates g_nd_mod_rates;

/* Load <root>/debug.cfg (creates commented default if missing). */
void nd_debug_cfg_load(const char *root);

/* Load <root>/saves/mod_rates.json (creates default if missing). */
void nd_mod_rates_load(const char *root);
int  nd_mod_rates_save(const char *root);

#endif /* ND_CONFIG_H */
