/* hud.h - in-race HUD and pause dialogs (original segment 1413). */
#ifndef HUD_H
#define HUD_H

/* popup_list_select results (besides the selected index) */
#define POPUP_CONTINUE      1       /* Esc / CONTINUE */
#define POPUP_QUIT_RACE     (-1)    /* F9 / item 4 */
#define POPUP_QUIT_GAME     (-2)    /* F10 / item 5 */

/* globals owned by hud.c (DS offset in original) */
extern char g_0737; /* DS:0737 cached HUD ammo bar colour (0 = colours not looked up yet) */
extern byte *g_hud_bg_image[4]; /* DS:4433 saved HUD panel background per player */
extern byte *g_hud_bar_image[4]; /* DS:4443 saved weapon icon background per player */
extern char g_447a; /* DS:447a HUD colour for finishing position */
extern char g_447b; /* DS:447b HUD colour for lap counter */
extern char g_62c1; /* DS:62c1 HUD bar background colour */
extern char g_62c2; /* DS:62c2 HUD damage bar colour */
extern char g_62c3; /* DS:62c3 HUD fuel bar colour */

/* functions (original address) */
void draw_player_hud_bars(char player); /* 1413:3b1a */
void draw_player_hud(char player); /* 1413:3e7e */
void dialog_adjust_value_0580(void); /* 1413:4095 */
i16 popup_list_select(char selected, char count); /* 1413:4491 */

#endif
