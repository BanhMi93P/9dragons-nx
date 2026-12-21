#ifndef GAMEDB_H
#define GAMEDB_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
  char     category[20];
  char     sub_vi[48];
  char     name[96];
  char     nick[64];
  char     set_bonus[192];
  char     desc[256];
  char     opts[512];
  uint32_t color;   /* ABGR (COL_RGB) from item_extra col, or 0 */
  int      id;
  int      req_level;
  int      phys_min;
  int      phys_max;
  int      chi_min;
  int      chi_max;
  int      def_p;
  int      def_p_max;
  int      def_c;
  int      def_c_max;
  int      power;
  int      sockets;
  int      set_id;
  int      price_buy;
  int      price_sell;
  int      cash_price;
  int16_t  icon_idx;
  uint8_t  group;   /* 1..10 primary tab group (4=Dai, 7=Set virtual) */
  uint8_t  is_set;  /* 1 if belongs to a real resonance set */
  uint8_t  gender;  /* 0=none/chung, 1=Nam, 2=Nữ, 3=Nam/Nữ */
  uint8_t  clan;    /* 0=Mọi phái, 1..6=Cái Bang..Ma Giáo */
  uint8_t  is_new;  /* 1 if imported from 9D Thanh Phong */
} DbItem;

typedef struct {
  char category[16];
  int  id;
  int  rec;
  int  dur_max;
  char label[80];
} DbSetPiece;

typedef struct {
  int        id;
  char       name[128];
  uint32_t   color;
  int        req_level;
  uint8_t    gender;
  uint8_t    clan;
  int16_t    icon_idx;
  int        piece_count;
  DbSetPiece pieces[8];
  char       bonuses[512];
} DbSet;

typedef struct {
  int  id;
  int  slot_first;
  int  slot_count;
  int  clan;
  char name[96];
  char eff[192];
} DbTitle;

typedef struct {
  int     tier;
  int64_t fame_need;
  char    fame_vi[48];
  int64_t infamy_need;
  char    infamy_vi[48];
} DbFameTier;

typedef struct {
  char scene[48];
  char name[64];
  int  x;
  int  z;
} DbMap;

extern DbItem     *g_db_items;
extern int         g_db_item_count;
extern DbSet      *g_db_sets;
extern int         g_db_set_count;
extern DbTitle    *g_db_titles;
extern int         g_db_title_count;
extern DbFameTier  g_db_fame[16];
extern int         g_db_fame_count;
extern DbMap       g_db_maps[64];
extern int         g_db_map_count;

void db_load_all(void);
void db_free_all(void);

const DbItem  *db_find_item(const char *cat, int id);
const DbSet   *db_find_set(int set_id);
uint32_t       db_parse_hex_color(const char *hex, size_t n);
const uint16_t *db_get_icon(int icon_idx, int *out_w, int *out_h);
const uint16_t *db_get_preview(const char *cat, int id, int *out_w, int *out_h);
const uint16_t *db_get_set_preview(int set_id, int *out_w, int *out_h);
const DbTitle *db_find_title(int id);
const char    *db_fame_tier_name(int64_t val);
const char    *db_infamy_tier_name(int64_t val);
const char    *db_clan_name(int clan);
const char    *db_item_gender_name(uint8_t gender);
const char    *db_item_clan_name(uint8_t clan);
const char    *db_class_name(int clan, int class_id);
int            db_str_contains_fold(const char *haystack, const char *needle);

#endif
