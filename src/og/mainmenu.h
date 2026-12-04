/* mainmenu.h - main menu, race results, loading progress (front package) */
#ifndef MAINMENU_H
#define MAINMENU_H

/* globals owned by mainmenu.c (DS offset in original) */
extern uchar g_05c4; /* DS:05c4 demo mode ("-D") */
extern int g_menu_glow; /* DS:1795 (was g_1795, an int) */
extern uchar g_1797; /* DS:1797 */
extern uchar g_1798; /* DS:1798 */
extern uchar g_1799; /* DS:1799 attract demo running */
extern int g_load_progress; /* DS:179a (was g_179a) */
extern Image16 *g_car_images16[16]; /* DS:4827 /carimage16 hicolor car pictures (load_car_images) */
extern uchar g_63f4; /* DS:63f4 */
extern int g_demo_saved_track; /* DS:63f5 (was g_63f5) */
extern GameSettings g_settings_backup; /* DS:63f7 */
extern int g_demo_saved_slots[4]; /* DS:6461 (was g_6461/g_6463) */
#define g_1795 g_menu_glow
#define g_179a g_load_progress
#define g_63f5 g_demo_saved_track
#define g_6461 g_demo_saved_slots[0]

/* Sample handle table DS:44e6 (byte[30], filled by load_samples 1413:06e0, owned by loadgfx).
 * REQUEST loadgfx: define it as `char g_sample_ids[30]`. Entry 0x1a (DS:4500) = menu click. */
extern char g_sample_ids[30];
#define SAMPLE_MENU_CLICK 0x1a

/* functions (original address) */
void mainmenu_init(void); /* 1fcc:2291 */
void mainmenu_draw(char selected); /* 1fcc:22e6 */
void load_car_images(void); /* 1fcc:263c */
void title_show_help(void); /* 1fcc:26b3 */
int mainmenu_loop(void); /* 1fcc:26e0 */
void show_race_results(int *points); /* 1fcc:29e7 */
void draw_time_value(int x, int y, uint value, FontHeader *font, char both_pages, char align); /* 1fcc:2f65 */
void draw_track_name_and_record(void); /* 1fcc:3027 */
void draw_loading_progress(int percent); /* 1fcc:3157 */
int wait_key_or_joystick(void); /* 1fcc:3743 */
/* not in the Ghidra function list: */
void play_menu_click(void); /* 1413:0372 */
int calc_profile_top10_scores(void); /* 1fcc:37a9 (no callers found) */

#endif
