/* tuning.h - tuning shop, parts, car stats (front package) */
#ifndef TUNING_H
#define TUNING_H

/* g_part_flags bits */
#define PART_TUNING         0x01
#define PART_WEAPON         0x02
#define PART_NEEDS_DAMAGE   0x04
#define PART_NEEDS_FUEL     0x08
#define PART_REGISTERED     0x10    /* registered version only */

/* globals owned by tuning.c (DS offset in original) */
extern char g_weapon_size[8]; /* DS:00c7 (was g_00c7) capacity units used by each weapon */
#define g_00c7 g_weapon_size[0]
extern byte g_registered; /* DS:05cf */
extern char g_part_names[13][15]; /* DS:15e7 ENGINE..TIME BOMB */
extern byte g_part_flags[13]; /* DS:16aa PART_* */
extern byte g_part_capacity[13]; /* DS:16b7 units bought per purchase */
extern i16 g_part_price[13]; /* DS:16c4 */
extern char g_part_max_level[13]; /* DS:16de */
extern i16 g_car_phys_4db9[4]; /* DS:4db9 per-player physics coefficient set by init_player_offsets */
extern i16 g_car_phys_4dc1[4]; /* DS:4dc1 */
extern i16 g_car_phys_4dc9[4]; /* DS:4dc9 (velocity damping >>15) */
extern i16 g_car_phys_4dd1[4]; /* DS:4dd1 */
extern i16 g_car_phys_4dd9[4]; /* DS:4dd9 */
extern i16 g_car_phys_4de1[4]; /* DS:4de1 (engine power damping >>15) */
extern i16 g_car_phys_4de9[4]; /* DS:4de9 */
extern i16 g_car_phys_4df1[4]; /* DS:4df1 */
extern i16 g_car_phys_4df9[4]; /* DS:4df9 */
extern i16 g_car_phys_4e01[4]; /* DS:4e01 */
extern i16 g_player_upgrades[4][13]; /* DS:6320 tuning levels (parts 0-4) and weapon ammo (parts 5-12) */

/* functions (original address) */
i16 car_free_weapon_capacity(char player, char part); /* 1fcc:0037 */
byte player_has_upgrade_over4(char player); /* 1fcc:2d99 */
i16 tuning_part_price(char player, char part); /* 1fcc:2dc7 */
void init_player_offsets(char player); /* 1fcc:30d8 */
char tuning_nth_available_part(char n); /* 1fcc:41b3 */
void ai_buy_upgrades(void); /* 1fcc:41ec */
char tuning_draw_columns(char sel_col, char sel_row, char only_player, char only_row, char rows, char hl_color, char bar_color); /* 1fcc:42c3 */
char tuning_next_human(char cur, char dir); /* 1fcc:460e */
char tuning_shop(void); /* 1fcc:4655 */
void calc_player_car_stats(char player); /* 1fcc:58dc */

#endif
