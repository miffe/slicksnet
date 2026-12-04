/* palette.h - VGA palette load/fade/DAC, nearest colour, tint/remap, page copy. */
#ifndef PALETTE_H
#define PALETTE_H

/* palette_load flags */
#define PAL_SEQUENTIAL  0x01    /* continue reading the archive sequentially */
#define PAL_ALLOC       0x02    /* farmalloc a new 768-byte buffer and store it in *dest */
#define PAL_SET_DAC     0x04    /* program the VGA DAC with the loaded palette */
#define PAL_AUTO        0x80    /* PAL_SET_DAC if *dest is NULL, else PAL_ALLOC */

/* tint_screen_rect: b == TINT_GREY means g = b = r */
#define TINT_GREY       ((int)0xACB7)

/* globals owned by palette.c (DS offset in original) */
extern uchar *g_palette_partii; /* DS:6289 /PartII palette */
extern uchar *g_palette_main; /* DS:628d main game palette (load_fonts) */
extern uchar *g_palette_6291; /* DS:6291 palette used by show_race_results */
extern uchar *g_palette_tune; /* DS:6299 palette used by tuning_shop */
extern uchar g_palette_buf[768]; /* DS:66dc current RGB palette buffer (256*3, 6-bit) */

/* functions (original address) */
void palette_fade(int from_pct, int to_pct, int duration, uchar * palette); /* 29d1:000e */
int palette_load(const char * filename, uchar * * dest, uchar flags); /* 29ee:000c */
int palette_load_into(const char * filename, uchar * buffer, uchar flags); /* 29ee:01a2 */
void vga_set_palette_entry(uchar index, uchar r, uchar g, uchar b); /* 2a1b:0001 */
void vga_get_palette_entry(uchar index, uchar * r, uchar * g, uchar * b); /* 2a1b:001c */
uchar palette_find_nearest(signed char r, signed char g, signed char b, uchar * palette); /* 2a1b:0040 */
void build_tint_remap(uchar * palette, uchar * remap, int r, int g, int b, signed char percent); /* 2a27:0002 */
void remap_screen_rect(int x1, int y1, int x2, int y2, uchar * remap, uint page); /* 2a27:00c8 */
void tint_screen_rect(int x1, int y1, int x2, int y2, int r, int g, int b, signed char percent, uchar * palette, uint page); /* 2a27:0172 */
void remap_sprite_shadow(int x, int y, uchar * sprite, uchar * remap, uint page); /* 2a27:0218 */
void copy_screen_page(uint src_page, uint dst_page); /* 2a9c:0001 */

#endif
