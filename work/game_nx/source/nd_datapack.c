/* nd_datapack.c -- Single-file packed reader for assets/bin/data_pack.bin. */
#define _GNU_SOURCE
#include "nd_datapack.h"
#include "config.h"
#include "nd_config.h"
#include "debug_log.h"
#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <switch.h>

#define DPK_MAGIC         "NDPK0001"
#define DPK_HT_SIZE       32768u
#define DPK_BLK_SHIFT     18u
#define DPK_BLK_SIZE      (1u << DPK_BLK_SHIFT) /* 256 KB block (8x fewer FS IPCs) */
#define DPK_BLK_MASK      ((uint64_t)(DPK_BLK_SIZE - 1u))
#define DPK_SETS          64u
#define DPK_WAYS          6u
#define DPK_BLK_SLOTS     (DPK_SETS * DPK_WAYS) /* 384 x 256 KB = 96 MB max (lazy, freed post-scene) */
#define DPK_DIRECT_THRESH (1024u * 1024u)       /* >=1 MB bypasses block cache */

#pragma pack(push, 1)
typedef struct {
  char     magic[8];
  uint32_t count;
  uint32_t name_pool_size;
} DpkHeader;

typedef struct {
  uint64_t offset;
  uint64_t size;
  uint32_t name_off;
  uint32_t name_len;
} DpkEntry;
#pragma pack(pop)

typedef struct {
  int      used;
  uint32_t ent_idx;
  uint64_t pos;
} DpkVfd;

typedef struct {
  uint64_t hash;
  int32_t  ent_idx;
  uint8_t  used;
} DpkHtSlot;

typedef struct {
  uint64_t blk_idx;
  uint64_t last_use;
  size_t   len;
  uint8_t *buf;
  int      valid;
} DpkBlkSlot;

static int        g_dpk_fd = -1;
static int        g_dpk_state = 0; /* 0 = uninit, 1 = mounted, -1 = absent/err */
static int        g_override_item_icons = 0; /* 1 if loose ItemIcons.asset exists on SD */
static int        g_override_move_village = 0; /* 1 if loose Move_Village TextAsset exists on SD */
static int        g_override_boss_room_rt = 0; /* 1 if loose boss_room_rt TextAsset exists on SD */
static int        g_override_equip_slot_rt = 0; /* 1 if loose equip_slot_rt TextAsset exists on SD */
static int        g_override_equip_rt = 0; /* 1 if loose equip_rt TextAsset exists on SD */
static int        g_override_nonpk_roles = 0; /* 1 if loose non_pk_npc_roles exists on SD */
static int        g_override_nonpk_shop  = 0; /* 1 if loose non_pk_npc_shop exists on SD */
static int        g_override_nonpk_texts = 0; /* 1 if loose non_pk_npc_texts exists on SD */
static int        g_override_gyodo_roles = 0; /* 1 if loose gyodo_npc_roles exists on SD */
static int        g_override_gyodo_shop  = 0; /* 1 if loose gyodo_npc_shop exists on SD */
static int        g_override_gyodo_texts = 0; /* 1 if loose gyodo_npc_texts exists on SD */
static int        g_override_ox_shop     = 0; /* 1 if loose ox_npc_shop exists on SD */
static int        g_override_ox_texts    = 0; /* 1 if loose ox_npc_texts exists on SD */
static int        g_override_ws_table    = 0; /* 24f86939fc8e833429609a886e79c822 weapon_skill */
static int        g_override_common_sk   = 0; /* 282bd68b59cae774da0604f9fa52e6ff common_skills.tsv */
static int        g_override_sk_rt_v2    = 0; /* 499fc8d2de1f2154cb11ff6ae93d3969 skill_runtime_v2 */
static int        g_override_sk_data     = 0; /* c066d690b27a6eb4b9a7f46cec732baa skill_data.tsv */
static int        g_override_sk_tip      = 0; /* c21d28e07005dc8489445e8d1d6c9c81 skill_tip.tsv */
static int        g_override_sk_tip_st   = 0; /* 63b6d2ca491403944826d23fb79f9fdf skill_tip_steps.tsv */
static int        g_override_sk_target   = 0; /* d97719951bfc7244788ebf565eddd336 skill_target.tsv */
static int        g_override_sk_aoe      = 0; /* e4de347f0e4d6ad4a949e3fbaa4467a0 skill_aoe_rt.tsv */
static int        g_override_sk_weapon   = 0; /* 0a11d6fe06373744fb5eb9b37402b25f skill_weapon */
static int        g_override_states_all  = 0; /* b4b1cdaa9abeadf438406ad1242661a6 states_all */
static int        g_override_skill_exp   = 0; /* 08f3f9f79854b4e4fa6b17527166f0f9 skill_exp */
static int        g_override_skill_exp_cb = 0; /* c84033247ed90dc42b165f5a9f81472c skill_exp_caibang */
static int        g_override_skill_exp_bc = 0; /* ce9e1bedf53248747a8018a926143742 skill_exp_bicung */
static int        g_override_skill_exp_tl = 0; /* 0c4904677712b2b43b5870293f5386de skill_exp_thieulam */
static int        g_override_skill_lrn   = 0; /* 98243c2995165b549a749f4b32333f13 skill_learn_rt */
static int        g_override_set_rt      = 0; /* da7ace46e8c2f8d469a6d6bd27dc4ce6 set_rt */
static int        g_override_gb_roles    = 0; /* 1d1b8f71777ea314f93f4f35307c0552 gaebang_npc_roles */
static int        g_override_bg_roles    = 0; /* c3be8dd0718f7804f872a5dd7c1694f5 beegoong_npc_roles */
static int        g_override_sr_roles    = 0; /* 6835be56d6381684a8dbde9001b9ab0a sorim_npc_roles */
static int        g_override_nk_roles    = 0; /* 07a8da0f83441dd4ea6d2e88ccd62497 noklim_npc_roles */
static int        g_override_vd_roles    = 0; /* 2906c040d38e6d24895b11c5fb775b24 vodang_npc_roles */
static int        g_override_mg_roles    = 0; /* ec26da945ef83c7459bd22406a478eb8 magyo_npc_roles */
static int        g_override_gb_shop     = 0; /* 5ac7dd0da05584a40bca23082a472e86 gaebang_npc_shop */
static int        g_override_bg_shop     = 0; /* 7c993d4e108fabe4b95c4c15ee3805d3 beegoong_npc_shop */
static int        g_override_sr_shop     = 0; /* 225ce74be831b7d4cbe7cc690c778e78 sorim_npc_shop */
static int        g_override_nk_shop     = 0; /* a135a5ebd854bd1418b86e6a9f154538 noklim_npc_shop */
static int        g_override_vd_shop     = 0; /* 6aae59afdd4081a44afa11de50bfee26 vodang_npc_shop */
static int        g_override_mg_shop     = 0; /* 7c6a3a701214aad46b2fa3d73b361fe0 magyo_npc_shop */
static int        g_override_refine_bp   = 0; /* 465388cf03dd1a243b4aca2141f8a815 refine_blade_points */
static int        g_override_refine_icon_col = 0; /* 88984088a11a8b44f8392e77feb67eb3 refine_icon_colour */
static int        g_override_item_vis    = 0; /* 8380fff4a1afdc24098db7b906603a38 item_visual_rt */
static int        g_override_item_models = 0; /* 5b79ec29e7ce1b84db87babe70b17a12 item_models */
static int        g_override_item_extra  = 0; /* ad534b2c11a33604d8d120f70bc022a5 item_extra */
static int        g_override_khinh_speed = 0; /* da2611121b7eccc4b90df574510a47bb khinh_speed */
static int        g_override_weapon_combat = 0; /* 73f32383ba07e10409c301aa71edc690 weapon_combat */
static int        g_override_fxsim_3146 = 0; /* 8842cd2087adf8048921e172e4f2f4a1 FxSim/3146 */
static uint64_t   g_dpk_file_size = 0;
static uint32_t   g_count = 0;
static DpkEntry  *g_entries = NULL;
static char      *g_names = NULL;
static uint32_t   g_names_size = 0;
static DpkHtSlot  g_ht[DPK_HT_SIZE];
static DpkVfd     g_vfds[ND_DPK_MAX_OPEN];
static DpkBlkSlot g_blks[DPK_BLK_SLOTS];
static uint64_t   g_blk_clock = 0;
static Mutex      g_dpk_lock;

static volatile uint64_t g_dpk_opens = 0;
static volatile uint64_t g_dpk_hits = 0;
static volatile uint64_t g_dpk_fills = 0;
static volatile uint64_t g_dpk_sd_bytes = 0;

static uint64_t dpk_fnv1a(const char *s) {
  uint64_t h = 1469598103934665603ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= *p;
    h *= 1099511628211ULL;
  }
  return h ? h : 1ULL;
}

static int normalize_bin_data_rel(const char *path, char *out, size_t cap) {
  if (!path || !path[0]) return 0;
  const char *p = path;
  const char *root = config.install_root[0] ? config.install_root : cp_game_root();
  size_t rlen = strlen(root);
  if (rlen > 0 && strncmp(p, root, rlen) == 0 && p[rlen] == '/') {
    p += rlen + 1;
  } else {
    const char *colon = strchr(p, ':');
    if (colon && colon[1] == '/') {
      const char *in = colon + 1;
      const char *rc = strchr(root, ':');
      const char *rsub = rc ? rc + 1 : root;
      size_t rslen = strlen(rsub);
      if (rslen > 0 && strncmp(in, rsub, rslen) == 0 && in[rslen] == '/') {
        p = in + rslen + 1;
      }
    }
  }
  while (p[0] == '.' && p[1] == '/') p += 2;
  while (p[0] == '/') p++;
  if (strncmp(p, "assets/", 7) == 0) p += 7;
  if (strncmp(p, "bin/Data/", 9) != 0) return 0;

  size_t j = 0;
  for (size_t i = 0; p[i] && j + 1 < cap; i++) {
    if (p[i] == '/' && j > 0 && out[j - 1] == '/') continue;
    out[j++] = p[i];
  }
  while (j > 1 && out[j - 1] == '/') j--;
  out[j] = '\0';

  if (strcmp(out, "bin/Data/boot.config") == 0) return 0;
  if (g_override_item_icons && strcmp(out, "bin/Data/735853279d2c8904dbd81bf05f3af7ac") == 0) return 0;
  if (g_override_move_village && strcmp(out, "bin/Data/1268c22e39b53354eba28070940a9bd9") == 0) return 0;
  if (g_override_boss_room_rt && strcmp(out, "bin/Data/bdc933f098b4ba342a093e97ed4ca325") == 0) return 0;
  if (g_override_equip_slot_rt && strcmp(out, "bin/Data/2dee7bb94fa47a240a23f3897cb3308d") == 0) return 0;
  if (g_override_equip_rt && strcmp(out, "bin/Data/458aabecb6193e1469ae90a7f092bf6a") == 0) return 0;
  if (g_override_nonpk_roles && strcmp(out, "bin/Data/cd9d4adb225decb4a8a5d1620e794392") == 0) return 0;
  if (g_override_nonpk_shop  && strcmp(out, "bin/Data/be0abfd0fd0b9044c9f3028961996bd7") == 0) return 0;
  if (g_override_nonpk_texts && strcmp(out, "bin/Data/11f2525857902cb4f88b89743071fd01") == 0) return 0;
  if (g_override_gyodo_roles && strcmp(out, "bin/Data/b47aeaa152c79db479faf06f9a810a7e") == 0) return 0;
  if (g_override_gyodo_shop  && strcmp(out, "bin/Data/79cfcc3cfc3a0c443be2cf54ae26dda3") == 0) return 0;
  if (g_override_gyodo_texts && strcmp(out, "bin/Data/0bea6ea225ec7c64899608edd885e911") == 0) return 0;
  if (g_override_ox_shop     && strcmp(out, "bin/Data/bc898108ca23494499817c3eafda048d") == 0) return 0;
  if (g_override_ox_texts    && strcmp(out, "bin/Data/804d531ee94c39d43a8087c9f2380bab") == 0) return 0;
  if (g_override_ws_table    && strcmp(out, "bin/Data/24f86939fc8e833429609a886e79c822") == 0) return 0;
  if (g_override_common_sk   && strcmp(out, "bin/Data/282bd68b59cae774da0604f9fa52e6ff") == 0) return 0;
  if (g_override_sk_rt_v2    && strcmp(out, "bin/Data/499fc8d2de1f2154cb11ff6ae93d3969") == 0) return 0;
  if (g_override_sk_data     && strcmp(out, "bin/Data/c066d690b27a6eb4b9a7f46cec732baa") == 0) return 0;
  if (g_override_sk_tip      && strcmp(out, "bin/Data/c21d28e07005dc8489445e8d1d6c9c81") == 0) return 0;
  if (g_override_sk_tip_st   && strcmp(out, "bin/Data/63b6d2ca491403944826d23fb79f9fdf") == 0) return 0;
  if (g_override_sk_target   && strcmp(out, "bin/Data/d97719951bfc7244788ebf565eddd336") == 0) return 0;
  if (g_override_sk_aoe      && strcmp(out, "bin/Data/e4de347f0e4d6ad4a949e3fbaa4467a0") == 0) return 0;
  if (g_override_sk_weapon   && strcmp(out, "bin/Data/0a11d6fe06373744fb5eb9b37402b25f") == 0) return 0;
  if (g_override_states_all  && strcmp(out, "bin/Data/b4b1cdaa9abeadf438406ad1242661a6") == 0) return 0;
  if (g_override_skill_exp   && strcmp(out, "bin/Data/08f3f9f79854b4e4fa6b17527166f0f9") == 0) return 0;
  if (g_override_skill_exp_cb && strcmp(out, "bin/Data/c84033247ed90dc42b165f5a9f81472c") == 0) return 0;
  if (g_override_skill_exp_bc && strcmp(out, "bin/Data/ce9e1bedf53248747a8018a926143742") == 0) return 0;
  if (g_override_skill_exp_tl && strcmp(out, "bin/Data/0c4904677712b2b43b5870293f5386de") == 0) return 0;
  if (g_override_skill_lrn   && strcmp(out, "bin/Data/98243c2995165b549a749f4b32333f13") == 0) return 0;
  if (g_override_set_rt      && strcmp(out, "bin/Data/da7ace46e8c2f8d469a6d6bd27dc4ce6") == 0) return 0;
  if (g_override_gb_roles    && strcmp(out, "bin/Data/1d1b8f71777ea314f93f4f35307c0552") == 0) return 0;
  if (g_override_bg_roles    && strcmp(out, "bin/Data/c3be8dd0718f7804f872a5dd7c1694f5") == 0) return 0;
  if (g_override_sr_roles    && strcmp(out, "bin/Data/6835be56d6381684a8dbde9001b9ab0a") == 0) return 0;
  if (g_override_nk_roles    && strcmp(out, "bin/Data/07a8da0f83441dd4ea6d2e88ccd62497") == 0) return 0;
  if (g_override_vd_roles    && strcmp(out, "bin/Data/2906c040d38e6d24895b11c5fb775b24") == 0) return 0;
  if (g_override_mg_roles    && strcmp(out, "bin/Data/ec26da945ef83c7459bd22406a478eb8") == 0) return 0;
  if (g_override_gb_shop     && strcmp(out, "bin/Data/5ac7dd0da05584a40bca23082a472e86") == 0) return 0;
  if (g_override_bg_shop     && strcmp(out, "bin/Data/7c993d4e108fabe4b95c4c15ee3805d3") == 0) return 0;
  if (g_override_sr_shop     && strcmp(out, "bin/Data/225ce74be831b7d4cbe7cc690c778e78") == 0) return 0;
  if (g_override_nk_shop     && strcmp(out, "bin/Data/a135a5ebd854bd1418b86e6a9f154538") == 0) return 0;
  if (g_override_vd_shop     && strcmp(out, "bin/Data/6aae59afdd4081a44afa11de50bfee26") == 0) return 0;
  if (g_override_mg_shop     && strcmp(out, "bin/Data/7c6a3a701214aad46b2fa3d73b361fe0") == 0) return 0;
  if (g_override_refine_bp   && strcmp(out, "bin/Data/465388cf03dd1a243b4aca2141f8a815") == 0) return 0;
  if (g_override_refine_icon_col && strcmp(out, "bin/Data/88984088a11a8b44f8392e77feb67eb3") == 0) return 0;
  if (g_override_item_vis    && strcmp(out, "bin/Data/8380fff4a1afdc24098db7b906603a38") == 0) return 0;
  if (g_override_item_models && strcmp(out, "bin/Data/5b79ec29e7ce1b84db87babe70b17a12") == 0) return 0;
  if (g_override_item_extra  && strcmp(out, "bin/Data/ad534b2c11a33604d8d120f70bc022a5") == 0) return 0;
  if (g_override_khinh_speed && strcmp(out, "bin/Data/da2611121b7eccc4b90df574510a47bb") == 0) return 0;
  if (g_override_weapon_combat && strcmp(out, "bin/Data/73f32383ba07e10409c301aa71edc690") == 0) return 0;
  if (g_override_fxsim_3146 && strcmp(out, "bin/Data/8842cd2087adf8048921e172e4f2f4a1") == 0) return 0;
  return 1;
}

static int find_ent_rel(const char *rel) {
  if (g_dpk_state != 1 || !rel) return -1;
  uint64_t h = dpk_fnv1a(rel);
  uint32_t idx = (uint32_t)(h & (DPK_HT_SIZE - 1u));
  for (uint32_t probe = 0; probe < DPK_HT_SIZE; probe++) {
    const DpkHtSlot *sl = &g_ht[idx];
    if (!sl->used) return -1;
    if (sl->hash == h) {
      const DpkEntry *e = &g_entries[sl->ent_idx];
      if (e->name_off < g_names_size && strcmp(g_names + e->name_off, rel) == 0) {
        return sl->ent_idx;
      }
    }
    idx = (idx + 1u) & (DPK_HT_SIZE - 1u);
  }
  return -1;
}

static int read_exact(int fd, void *dst, size_t n) {
  size_t got = 0;
  while (got < n) {
    ssize_t r = read(fd, (char *)dst + got, n - got);
    if (r <= 0) return -1;
    got += (size_t)r;
  }
  return 0;
}

int nd_dpk_init(const char *game_root) {
  if (g_dpk_state != 0) return g_dpk_state == 1;
  const char *root = (game_root && game_root[0]) ? game_root : cp_game_root();
  char path[512];
  static const struct { const char *id; int *flag; } ovs[] = {
    { "735853279d2c8904dbd81bf05f3af7ac", &g_override_item_icons },
    { "1268c22e39b53354eba28070940a9bd9", &g_override_move_village },
    { "bdc933f098b4ba342a093e97ed4ca325", &g_override_boss_room_rt },
    { "2dee7bb94fa47a240a23f3897cb3308d", &g_override_equip_slot_rt },
    { "458aabecb6193e1469ae90a7f092bf6a", &g_override_equip_rt },
    { "cd9d4adb225decb4a8a5d1620e794392", &g_override_nonpk_roles },
    { "be0abfd0fd0b9044c9f3028961996bd7", &g_override_nonpk_shop },
    { "11f2525857902cb4f88b89743071fd01", &g_override_nonpk_texts },
    { "b47aeaa152c79db479faf06f9a810a7e", &g_override_gyodo_roles },
    { "79cfcc3cfc3a0c443be2cf54ae26dda3", &g_override_gyodo_shop },
    { "0bea6ea225ec7c64899608edd885e911", &g_override_gyodo_texts },
    { "bc898108ca23494499817c3eafda048d", &g_override_ox_shop },
    { "804d531ee94c39d43a8087c9f2380bab", &g_override_ox_texts },
    { "24f86939fc8e833429609a886e79c822", &g_override_ws_table },
    { "282bd68b59cae774da0604f9fa52e6ff", &g_override_common_sk },
    { "499fc8d2de1f2154cb11ff6ae93d3969", &g_override_sk_rt_v2 },
    { "c066d690b27a6eb4b9a7f46cec732baa", &g_override_sk_data },
    { "c21d28e07005dc8489445e8d1d6c9c81", &g_override_sk_tip },
    { "63b6d2ca491403944826d23fb79f9fdf", &g_override_sk_tip_st },
    { "d97719951bfc7244788ebf565eddd336", &g_override_sk_target },
    { "e4de347f0e4d6ad4a949e3fbaa4467a0", &g_override_sk_aoe },
    { "0a11d6fe06373744fb5eb9b37402b25f", &g_override_sk_weapon },
    { "b4b1cdaa9abeadf438406ad1242661a6", &g_override_states_all },
    { "08f3f9f79854b4e4fa6b17527166f0f9", &g_override_skill_exp },
    { "c84033247ed90dc42b165f5a9f81472c", &g_override_skill_exp_cb },
    { "ce9e1bedf53248747a8018a926143742", &g_override_skill_exp_bc },
    { "0c4904677712b2b43b5870293f5386de", &g_override_skill_exp_tl },
    { "98243c2995165b549a749f4b32333f13", &g_override_skill_lrn },
    { "da7ace46e8c2f8d469a6d6bd27dc4ce6", &g_override_set_rt },
    { "1d1b8f71777ea314f93f4f35307c0552", &g_override_gb_roles },
    { "c3be8dd0718f7804f872a5dd7c1694f5", &g_override_bg_roles },
    { "6835be56d6381684a8dbde9001b9ab0a", &g_override_sr_roles },
    { "07a8da0f83441dd4ea6d2e88ccd62497", &g_override_nk_roles },
    { "2906c040d38e6d24895b11c5fb775b24", &g_override_vd_roles },
    { "ec26da945ef83c7459bd22406a478eb8", &g_override_mg_roles },
    { "5ac7dd0da05584a40bca23082a472e86", &g_override_gb_shop },
    { "7c993d4e108fabe4b95c4c15ee3805d3", &g_override_bg_shop },
    { "225ce74be831b7d4cbe7cc690c778e78", &g_override_sr_shop },
    { "a135a5ebd854bd1418b86e6a9f154538", &g_override_nk_shop },
    { "6aae59afdd4081a44afa11de50bfee26", &g_override_vd_shop },
    { "7c6a3a701214aad46b2fa3d73b361fe0", &g_override_mg_shop },
    { "465388cf03dd1a243b4aca2141f8a815", &g_override_refine_bp },
    { "88984088a11a8b44f8392e77feb67eb3", &g_override_refine_icon_col },
    { "8380fff4a1afdc24098db7b906603a38", &g_override_item_vis },
    { "5b79ec29e7ce1b84db87babe70b17a12", &g_override_item_models },
    { "ad534b2c11a33604d8d120f70bc022a5", &g_override_item_extra },
    { "da2611121b7eccc4b90df574510a47bb", &g_override_khinh_speed },
    { "73f32383ba07e10409c301aa71edc690", &g_override_weapon_combat },
    { "8842cd2087adf8048921e172e4f2f4a1", &g_override_fxsim_3146 },
  };
  for (size_t i = 0; i < sizeof(ovs) / sizeof(ovs[0]); i++) {
    snprintf(path, sizeof(path), "%s/assets/bin/Data/%s", root, ovs[i].id);
    if (access(path, R_OK) == 0) {
      *ovs[i].flag = 1;
      LOGI("dpk", "loose override enabled for assets/bin/Data/%s", ovs[i].id);
    }
  }
  snprintf(path, sizeof(path), "%s/assets/bin/data_pack.bin", root);

  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    g_dpk_state = -1;
    LOGI("dpk", "not present, using loose assets/bin/Data/");
    return 0;
  }

  off_t fsz = lseek(fd, 0, SEEK_END);
  if (fsz <= (off_t)sizeof(DpkHeader) || lseek(fd, 0, SEEK_SET) != 0) {
    close(fd);
    g_dpk_state = -1;
    LOGW("dpk", "invalid size for %s", path);
    return 0;
  }
  g_dpk_file_size = (uint64_t)fsz;

  DpkHeader hdr;
  if (read_exact(fd, &hdr, sizeof(hdr)) < 0 ||
      memcmp(hdr.magic, DPK_MAGIC, 8) != 0 ||
      hdr.count == 0 || hdr.count > 100000 ||
      hdr.name_pool_size == 0 || hdr.name_pool_size > (32u << 20)) {
    close(fd);
    g_dpk_state = -1;
    LOGW("dpk", "bad header in %s", path);
    return 0;
  }

  DpkEntry *ents = malloc((size_t)hdr.count * sizeof(DpkEntry));
  char *names = malloc((size_t)hdr.name_pool_size + 1u);
  if (!ents || !names) {
    free(ents);
    free(names);
    close(fd);
    g_dpk_state = -1;
    return 0;
  }

  if (read_exact(fd, ents, (size_t)hdr.count * sizeof(DpkEntry)) < 0 ||
      read_exact(fd, names, hdr.name_pool_size) < 0) {
    free(ents);
    free(names);
    close(fd);
    g_dpk_state = -1;
    return 0;
  }
  names[hdr.name_pool_size] = '\0';

  memset(g_ht, 0, sizeof(g_ht));
  for (uint32_t i = 0; i < hdr.count; i++) {
    if (ents[i].name_off >= hdr.name_pool_size) continue;
    const char *nm = names + ents[i].name_off;
    uint64_t h = dpk_fnv1a(nm);
    uint32_t idx = (uint32_t)(h & (DPK_HT_SIZE - 1u));
    while (g_ht[idx].used) idx = (idx + 1u) & (DPK_HT_SIZE - 1u);
    g_ht[idx].hash = h;
    g_ht[idx].ent_idx = (int32_t)i;
    g_ht[idx].used = 1;
  }

  g_dpk_fd = fd;
  g_count = hdr.count;
  g_entries = ents;
  g_names = names;
  g_names_size = hdr.name_pool_size;
  g_dpk_state = 1;

  LOGI("dpk", "mounted assets/bin/data_pack.bin (%u files, %.1f MB, cache 256x256KB=64MB)",
       (unsigned)g_count, (double)g_dpk_file_size / (1024.0 * 1024.0));
  return 1;
}

int nd_dpk_ready(void) {
  return g_dpk_state == 1;
}

int nd_dpk_lookup(const char *path, uint64_t *size_out) {
  if (g_dpk_state != 1) return 0;
  char rel[512];
  if (!normalize_bin_data_rel(path, rel, sizeof(rel))) return 0;
  int idx = find_ent_rel(rel);
  if (idx < 0) return 0;
  if (size_out) *size_out = g_entries[idx].size;
  return 1;
}

static ssize_t dpk_pread_ent(uint32_t ent_idx, void *buf, size_t n, uint64_t off) {
  if (g_dpk_state != 1 || ent_idx >= g_count) { errno = EBADF; return -1; }
  const DpkEntry *e = &g_entries[ent_idx];
  if (off >= e->size || n == 0) return 0;
  uint64_t avail = e->size - off;
  size_t want = (avail < (uint64_t)n) ? (size_t)avail : n;
  uint64_t abs_pos = e->offset + off;
  size_t done = 0;

  mutexLock(&g_dpk_lock);
  /* Large reads bypass the 32 KB small-block cache to avoid filling all ways. */
  if (want >= DPK_DIRECT_THRESH) {
    size_t to_read = want;
    if (abs_pos < g_dpk_file_size) {
      uint64_t file_avail = g_dpk_file_size - abs_pos;
      if ((uint64_t)to_read > file_avail) to_read = (size_t)file_avail;
    } else {
      to_read = 0;
    }
    size_t got = 0;
    if (to_read > 0 && lseek(g_dpk_fd, (off_t)abs_pos, SEEK_SET) >= 0) {
      while (got < to_read) {
        ssize_t r = read(g_dpk_fd, (uint8_t *)buf + got, to_read - got);
        if (r <= 0) break;
        got += (size_t)r;
      }
    }
    if (got > 0) {
      g_dpk_fills++;
      g_dpk_sd_bytes += got;
    }
    mutexUnlock(&g_dpk_lock);
    return (ssize_t)got;
  }

  while (done < want) {
    uint64_t blk = abs_pos >> DPK_BLK_SHIFT;
    size_t in_blk = (size_t)(abs_pos & DPK_BLK_MASK);
    uint32_t set_base = (uint32_t)(blk & (DPK_SETS - 1u)) * DPK_WAYS;
    DpkBlkSlot *hit = NULL;
    for (uint32_t w = 0; w < DPK_WAYS; w++) {
      DpkBlkSlot *sl = &g_blks[set_base + w];
      if (sl->valid && sl->blk_idx == blk) {
        hit = sl;
        break;
      }
    }
    if (hit) {
      g_dpk_hits++;
    } else {
      DpkBlkSlot *vic = NULL;
      for (uint32_t w = 0; w < DPK_WAYS; w++) {
        DpkBlkSlot *sl = &g_blks[set_base + w];
        if (!sl->valid) { vic = sl; break; }
      }
      if (!vic) {
        vic = &g_blks[set_base];
        for (uint32_t w = 1; w < DPK_WAYS; w++) {
          if (g_blks[set_base + w].last_use < vic->last_use) vic = &g_blks[set_base + w];
        }
      }
      if (!vic->buf) vic->buf = malloc(DPK_BLK_SIZE);
      if (!vic->buf) {
        mutexUnlock(&g_dpk_lock);
        errno = ENOMEM;
        return done ? (ssize_t)done : -1;
      }
      uint64_t blk_off = blk << DPK_BLK_SHIFT;
      size_t to_read = DPK_BLK_SIZE;
      if (blk_off + to_read > g_dpk_file_size) {
        to_read = (blk_off < g_dpk_file_size) ? (size_t)(g_dpk_file_size - blk_off) : 0;
      }
      size_t got = 0;
      if (lseek(g_dpk_fd, (off_t)blk_off, SEEK_SET) >= 0) {
        while (got < to_read) {
          ssize_t r = read(g_dpk_fd, vic->buf + got, to_read - got);
          if (r <= 0) break;
          got += (size_t)r;
        }
      }
      if (got == 0) break;
      vic->blk_idx = blk;
      vic->len = got;
      vic->valid = 1;
      g_dpk_fills++;
      g_dpk_sd_bytes += got;
      hit = vic;
    }
    hit->last_use = ++g_blk_clock;
    if (in_blk >= hit->len) break;
    size_t can = hit->len - in_blk;
    if (can > want - done) can = want - done;
    memcpy((uint8_t *)buf + done, hit->buf + in_blk, can);
    done += can;
    abs_pos += can;
  }
  mutexUnlock(&g_dpk_lock);
  return (ssize_t)done;
}

static int alloc_vfd_locked(uint32_t ent_idx, uint64_t pos) {
  for (int i = 0; i < ND_DPK_MAX_OPEN; i++) {
    if (!g_vfds[i].used) {
      g_vfds[i].used = 1;
      g_vfds[i].ent_idx = ent_idx;
      g_vfds[i].pos = pos;
      g_dpk_opens++;
      return ND_DPK_FD_BASE + i;
    }
  }
  return -1;
}

int nd_dpk_open(const char *path) {
  if (g_dpk_state != 1) return -1;
  char rel[512];
  if (!normalize_bin_data_rel(path, rel, sizeof(rel))) return -1;
  int idx = find_ent_rel(rel);
  if (idx < 0) return -1;

  mutexLock(&g_dpk_lock);
  int fd = alloc_vfd_locked((uint32_t)idx, 0);
  mutexUnlock(&g_dpk_lock);
  return fd;
}

typedef struct {
  uint32_t ent_idx;
  uint64_t pos;
} DpkCookie;

static ssize_t dpk_ck_read(void *c, char *buf, size_t n) {
  DpkCookie *k = (DpkCookie *)c;
  ssize_t r = dpk_pread_ent(k->ent_idx, buf, n, k->pos);
  if (r > 0) k->pos += (uint64_t)r;
  return r;
}

static int dpk_ck_seek(void *c, off_t *off, int whence) {
  DpkCookie *k = (DpkCookie *)c;
  uint64_t sz = g_entries[k->ent_idx].size;
  int64_t np = (whence == SEEK_SET) ? *off : (whence == SEEK_CUR) ? (int64_t)k->pos + *off : (int64_t)sz + *off;
  if (np < 0) return -1;
  k->pos = (uint64_t)np;
  *off = (off_t)np;
  return 0;
}

static int dpk_ck_close(void *c) {
  free(c);
  return 0;
}

FILE *nd_dpk_fopen(const char *path) {
  if (g_dpk_state != 1) return NULL;
  char rel[512];
  if (!normalize_bin_data_rel(path, rel, sizeof(rel))) return NULL;
  int idx = find_ent_rel(rel);
  if (idx < 0) return NULL;
  DpkCookie *k = calloc(1, sizeof(*k));
  if (!k) return NULL;
  k->ent_idx = (uint32_t)idx;
  k->pos = 0;
  mutexLock(&g_dpk_lock);
  g_dpk_opens++;
  mutexUnlock(&g_dpk_lock);
  cookie_io_functions_t fns = { dpk_ck_read, NULL, dpk_ck_seek, dpk_ck_close };
  FILE *fp = fopencookie(k, "r", fns);
  if (!fp) { free(k); return NULL; }
  uint64_t esz = g_entries[idx].size;
  size_t vbsz = 4096u;
  if (esz >= 128u * 1024u) vbsz = 128u * 1024u;
  else if (esz > 4096u)    vbsz = (size_t)((esz + 4095u) & ~4095ull);
  setvbuf(fp, NULL, _IOFBF, vbsz);
  return fp;
}

int nd_dpk_is_fd(int fd) {
  int slot = fd - ND_DPK_FD_BASE;
  return (slot >= 0 && slot < ND_DPK_MAX_OPEN && g_vfds[slot].used);
}

ssize_t nd_dpk_read(int fd, void *buf, size_t n) {
  int slot = fd - ND_DPK_FD_BASE;
  if (slot < 0 || slot >= ND_DPK_MAX_OPEN || !g_vfds[slot].used) { errno = EBADF; return -1; }
  uint32_t ent_idx = g_vfds[slot].ent_idx;
  uint64_t pos = g_vfds[slot].pos;
  ssize_t r = dpk_pread_ent(ent_idx, buf, n, pos);
  if (r > 0) g_vfds[slot].pos = pos + (uint64_t)r;
  return r;
}

ssize_t nd_dpk_pread(int fd, void *buf, size_t n, off_t off) {
  int slot = fd - ND_DPK_FD_BASE;
  if (slot < 0 || slot >= ND_DPK_MAX_OPEN || !g_vfds[slot].used) { errno = EBADF; return -1; }
  if (off < 0) { errno = EINVAL; return -1; }
  return dpk_pread_ent(g_vfds[slot].ent_idx, buf, n, (uint64_t)off);
}

ssize_t nd_dpk_pread_by_rel(const char *rel_after_assets, void *buf, size_t n, uint64_t off) {
  if (g_dpk_state != 1 || !rel_after_assets) return -1;
  char rel[512];
  if (!normalize_bin_data_rel(rel_after_assets, rel, sizeof(rel))) return -1;
  int idx = find_ent_rel(rel);
  if (idx < 0) return -1;
  return dpk_pread_ent((uint32_t)idx, buf, n, off);
}

off_t nd_dpk_lseek(int fd, off_t off, int whence) {
  int slot = fd - ND_DPK_FD_BASE;
  if (slot < 0 || slot >= ND_DPK_MAX_OPEN || !g_vfds[slot].used) { errno = EBADF; return -1; }
  uint64_t sz = g_entries[g_vfds[slot].ent_idx].size;
  int64_t np = (whence == SEEK_SET) ? off :
               (whence == SEEK_CUR) ? (int64_t)g_vfds[slot].pos + off :
               (int64_t)sz + off;
  if (np < 0) { errno = EINVAL; return -1; }
  g_vfds[slot].pos = (uint64_t)np;
  return (off_t)np;
}

int64_t nd_dpk_fstat_size(int fd) {
  int slot = fd - ND_DPK_FD_BASE;
  if (slot < 0 || slot >= ND_DPK_MAX_OPEN || !g_vfds[slot].used) return -1;
  return (int64_t)g_entries[g_vfds[slot].ent_idx].size;
}

int nd_dpk_dup(int fd) {
  int slot = fd - ND_DPK_FD_BASE;
  if (slot < 0 || slot >= ND_DPK_MAX_OPEN || !g_vfds[slot].used) { errno = EBADF; return -1; }
  mutexLock(&g_dpk_lock);
  int nfd = alloc_vfd_locked(g_vfds[slot].ent_idx, g_vfds[slot].pos);
  mutexUnlock(&g_dpk_lock);
  if (nfd < 0) errno = EMFILE;
  return nfd;
}

int nd_dpk_close(int fd) {
  int slot = fd - ND_DPK_FD_BASE;
  if (slot < 0 || slot >= ND_DPK_MAX_OPEN || !g_vfds[slot].used) { errno = EBADF; return -1; }
  mutexLock(&g_dpk_lock);
  g_vfds[slot].used = 0;
  mutexUnlock(&g_dpk_lock);
  return 0;
}

void nd_dpk_get_stats(uint64_t *opens, uint64_t *cache_hits,
                      uint64_t *cache_fills, uint64_t *sd_bytes) {
  if (opens)       *opens       = g_dpk_opens;
  if (cache_hits)  *cache_hits  = g_dpk_hits;
  if (cache_fills) *cache_fills = g_dpk_fills;
  if (sd_bytes)    *sd_bytes    = g_dpk_sd_bytes;
}

size_t nd_dpk_purge_cache(void) {
  size_t freed = 0;
  mutexLock(&g_dpk_lock);
  for (uint32_t i = 0; i < DPK_BLK_SLOTS; i++) {
    if (g_blks[i].buf) {
      free(g_blks[i].buf);
      g_blks[i].buf = NULL;
      freed += DPK_BLK_SIZE;
    }
    g_blks[i].valid = 0;
    g_blks[i].len = 0;
  }
  mutexUnlock(&g_dpk_lock);
  return freed;
}
