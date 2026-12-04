/* profiles.h - player profiles (front package) */
#ifndef PROFILES_H
#define PROFILES_H

/* g_profile_flags bits */
#define PROFILE_COMPUTER    0x01    /* driven by the AI */
#define PROFILE_SHARED      0x02    /* may be used in several slots at once */
#define PROFILE_BUILTIN     0x04    /* built-in profile (cannot be modified/removed) */

/* globals owned by profiles.c (DS offset in original) */
extern byte g_profile_colors[100][6]; /* DS:0159 two RGB (6-bit) car colours per profile, saved in SLICKS.PLR */
extern i16 g_profile_count; /* DS:2f09 includes the 3 built-in profiles */
extern char g_profile_names[100][21]; /* DS:2f0b */
extern byte g_profile_flags[100]; /* DS:373f PROFILE_* bits */
extern byte g_profile_level[100]; /* DS:37a3 10..100 (default 100); >100 excludes TOP10 entry */
extern byte g_profile_car[100]; /* DS:3807 preferred car (== car count: random, car count+1: random every track) */
extern ProfileStats g_profile_stats[100]; /* DS:386b */
extern i16 g_car_count; /* DS:4512 number of car types (set by load_car_images) */
#define g_4512 g_car_count  /* old generated name (was declared uchar; it is an i16) */

/* functions (original address) */
void profile_copy(i16 dst, i16 src); /* 1fcc:13d5 */
i16 profile_find_next(i16 index, signed char dir); /* 1fcc:1499 */
void profiles_init_defaults(void); /* 1fcc:2f0d */
void load_profiles(void); /* 1fcc:393c */
void setup_race_players(char no_computer, signed char car_mode); /* 1fcc:3ac0 */
/* not in the Ghidra function list (found in unanalysed code): */
void slot_assign_profile(char slot, i16 profile); /* 1fcc:0db7 */
char profile_edit_dialog(i16 profile, char is_new); /* 1fcc:0e12 */
i16 select_profile_dialog(i16 sel, i16 x, i16 y); /* 1fcc:1399 */
char players_menu(void); /* 1fcc:14ed */

#endif
