/* config.h - settings, SLICKS.CFG/PLR, language, command line, options menu (front package) */
#ifndef CONFIG_H
#define CONFIG_H

/* globals owned by config.c (DS offset in original) */
extern uchar g_012f; /* DS:012f set by -ejvb */
extern uint g_0130; /* DS:0130 set by -wpns */
extern i16 g_slot_profile[4]; /* DS:03b1 profile index assigned to each of the 4 player slots */
extern uint g_0580; /* DS:0580 */
extern uchar g_0583; /* DS:0583 */
extern char g_track_dir[60]; /* DS:0588 */
extern uint g_05c6; /* DS:05c6 */
extern uchar g_05ce; /* DS:05ce */
extern uchar g_065f; /* DS:065f config dirty flag (save_config) */
extern byte g_game_mode_rules[5]; /* DS:17a7 per preset game mode: bit0 tuning, bit1 weapons, bit3 damage */
extern i16 g_rule_weapons; /* DS:2882 */
extern i16 g_rule_tuning; /* DS:2884 0 = all tuning parts fixed at level 4 */
extern i16 g_rule_fuel; /* DS:2886 fuel amount factor (0 = fuel off) */
extern i16 g_rule_damage; /* DS:2888 damage percentage (0 = off) */
extern i16 g_rule_car_collisions; /* DS:288a */
extern i16 g_rule_start_money; /* DS:288c */
extern i16 g_rule_race_money; /* DS:288e */
extern i16 g_rule_2892; /* DS:2892 */
extern i16 g_config_date; /* DS:2894 date stamp saved in SLICKS.CFG (day+month*31+year*372), used for trial check */
extern char g_profile_code[100][9]; /* DS:403b 9-byte string per profile, stored +0x28 in SLICKS.PLR (password?) */
extern char *g_lang_strings[15]; /* DS:449a language text table (load_language), shared with hud/mainmenu */
extern i16 g_date_day; /* DS:4797 current date (read_current_date); 0 if year<1997 */
extern i16 g_date_month; /* DS:4799 */
extern i16 g_date_year; /* DS:479b */
extern PlayerControls g_key_bindings[4]; /* DS:4d3b scancodes per human player (indexed via DS:4453) */

/* functions (original address) */
void copy_settings_block(GameSettings *dst, GameSettings *src); /* 1fcc:26c5 */
void save_config(void); /* 1fcc:3212 */
void load_config(void); /* 1fcc:352f */
void load_language(char lang); /* 1fcc:3700 */
void apply_game_mode_rules(void); /* 1fcc:3c28 */
void init_default_settings(void); /* 1fcc:3cc3 */
char select_language_menu(void); /* 1fcc:3d14 */
void read_current_date(void); /* 1fcc:3ed6 */
void parse_command_line(i16 argc, char **argv); /* 1fcc:3f0b */
i16 parse_int(char *s); /* 1fcc:599b */
/* not in the Ghidra function list (found in unanalysed code): */
char options_menu(void); /* 1fcc:1cb6 */
void keys_config_dialog(i16 x, i16 y); /* 1fcc:52eb (also called by the in-race popup menu 1413:46aa) */

#endif
