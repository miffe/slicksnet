/* ui.h - dialog widgets: text input, list select, message popup, busy icon. */
#ifndef UI_H
#define UI_H

/* text_input_line / text_input_dialog flags */
#define TI_FONT_ONLY    0x001   /* reject characters the font has no glyph for */
#define TI_UPPER        0x002   /* force upper case */
#define TI_LOWER        0x004   /* force lower case */
#define TI_NO_SPACE     0x008   /* reject spaces */
#define TI_FONT_CASE    0x020   /* switch case of letters the font lacks */
#define TI_PASSWORD     0x080   /* echo '*' */
#define TI_NO_SAVE      0x100   /* text_input_dialog: don't save/restore the background */
#define TI_KEEP_TEXT    0x200   /* edit the existing buffer contents */

/* list_select_dialog flags */
#define LS_CANCEL_KEEP  0x01    /* Esc returns the initial selection instead of -1 */
#define LS_NO_RESTORE   0x40    /* leave the list box on screen */

/* message_popup flags */
#define MP_NO_WAIT      0x01    /* just draw, don't wait for a key / restore */
#define MP_SHADOW       0x04    /* text with shadow (FONT_SHADOW) */

/* globals owned by ui.c (DS offset in original) */
extern signed char g_2050; /* DS:2050 tint percentage for dialog shading (0x42) */
extern uchar *g_cur_palette; /* DS:66d8 current palette pointer (usually -> g_palette_buf) */

/* functions (original address) */
int text_input_dialog(int x, int y, const char *prompt, char *buffer, signed char maxlen, FontHeader *font, uint flags); /* 2a62:0005 */
int draw_menu_items(char *items, int x, int y, FontHeader *font, signed char selected, byte sel_color); /* 2ec3:0009 */
int list_select_dialog(int x1, int y1, int x2, int y2, char *menu, char *list, signed char stride, int count, int sel, FontHeader *font, int flags); /* 2ec3:0142 */
byte message_popup(const char *text, int cx, int cy, FontHeader *font, byte flags); /* 3000:0002 */
void show_busy_icon(char show); /* 30af:0000 */
int text_input_line(int x, int y, char *buf, signed char maxlen, FontHeader *font, uint flags); /* 30bc:000a */

#endif
