/* font.h - bitmap fonts (original segment 2728). */
#ifndef FONT_H
#define FONT_H

/* font_print flags */
#define FONT_CENTER     1
#define FONT_RIGHT      2
#define FONT_SHADOW     4

/* globals owned by font.c (DS offset in original) */
extern FontHeader *g_font_main; /* DS:061f font 1 (load_fonts) */
extern FontHeader *g_font_2; /* DS:0623 */
extern FontHeader *g_font_3; /* DS:0627 */
extern int g_font_tab_width; /* DS:1e40 tab stop width (10) */
extern int g_font_shadow_color; /* DS:1e42 */
extern signed char g_font_shadow_dx; /* DS:1e44 */
extern signed char g_font_shadow_dy; /* DS:1e45 */
extern int g_font_extra_spacing; /* DS:1e46 (low byte used, signed) */

/* functions (original address) */
FontHeader * font_load(const char * filename, byte flags); /* 2728:0009 */
byte font_set_color(signed char color, FontHeader * font, signed char index); /* 2728:0210 (2728:0221 folded in) */
int font_find_glyph(byte ch, FontHeader * font); /* 2728:0254 */
void font_draw_glyph(int x, int y, FontHeader * font, uint page_offs, int glyph); /* 2728:0293 */
int font_draw_char(int x, int y, byte ch, FontHeader * font, char shadow, uint page_offs); /* 2728:039b */
int font_text_width(const char * str, FontHeader * font, int x); /* 2728:046d */
int font_print(int x, int y, const char * str, FontHeader * font, byte flags, uint page_offs); /* 2728:0523 */
void font_print_int(int x, int y, int value, FontHeader * font, byte flags, uint page_offs); /* 2728:0613 */
byte gus_io_delay(void); /* 2728:06b0 */

#endif
