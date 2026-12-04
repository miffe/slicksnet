/*
 * font.c - bitmap fonts (original segment 2728).
 *
 * In-memory font layout (see FontHeader in types.h):
 *   +0  FontHeader (6 bytes)
 *   +6  palette   byte[ncolors]   pixel value p (1..) is drawn in colour palette[p-1]
 *   ... char map  byte[nglyphs]   character code of each glyph
 *   ... widths    byte[nglyphs]   pixel width of each glyph
 *   ... bitmaps   per glyph: height rows of ((width+3)&~3) bytes, 0 = transparent
 */
#include "slicks.h"

#define FONT_MAGIC          0xC3
#define FONT_SHADOW_COLORS  10      /* palette entries recoloured for the shadow pass */
#define FONT_MAX_CHARS      1000    /* font_print stops after this many characters */
#define FONT_CHAR_TAB1      0xCF    /* characters that advance to the next tab stop */
#define FONT_CHAR_TAB2      0x08

#define FONT_BYTES(f)       ((byte *)(f))
#define FONT_PALETTE_OFS    6
#define FONT_CHARMAP_OFS(f) ((uint)(f)->ncolors + FONT_PALETTE_OFS)
#define FONT_WIDTHS_OFS(f)  ((uint)(f)->nglyphs + (uint)(f)->ncolors + FONT_PALETTE_OFS)
#define GLYPH_STRIDE(w)     ((((int)(w) + 3) >> 2) * 4)   /* row length, padded to 4 */

FontHeader *g_font_main;            /* DS:061f */
FontHeader *g_font_2;               /* DS:0623 */
FontHeader *g_font_3;               /* DS:0627 */
i16  g_font_tab_width = 10;         /* DS:1e40 */
i16  g_font_shadow_color = 0;       /* DS:1e42 */
char g_font_shadow_dx = 1;         /* DS:1e44 */
char g_font_shadow_dy = 0;         /* DS:1e45 */
i16  g_font_extra_spacing = 1;      /* DS:1e46 (only the low byte is used, signed) */

/* 2728:0009  Load a font file (via the resource archive) into a malloc'd block.
 * flags bit 0: open sequentially (g_res_sequential). Returns NULL on failure. */
FontHeader *font_load(const char *filename, byte flags)
{
    byte header[6];
    byte saved_seq;
    FILE *fp;
    byte *font;
    int pos;            /* write position in the font block */
    int i, n;
    int width_ofs;
    int stride, row, col;

    pos = 0;
    saved_seq = g_res_sequential;
    g_res_sequential = flags & 1;
    fp = res_fopen((char *)filename);
    g_res_sequential = saved_seq;

    if (fp == NULL || fgetc(fp) != FONT_MAGIC)
        goto fail;
    for (i = 0; i < 3; i++)
        fgetc(fp);
    for (i = 0; i < 6; i++)
        header[pos++] = (byte)fgetc(fp);

    /* size estimate of the original: nglyphs*(space_width+5)*height + ncolors + 100,
     * computed in 16 bits (wraps at 64 KB like the original's malloc(unsigned)) */
    font = (byte *)malloc((u16)((uint)header[0] * (header[1] + 5) * (uint)header[2]
                                + (uint)header[5] + 100));
    if (font == NULL)
        goto fail;

    for (i = 0; i < 6; i++)
        font[i] = header[i];

    /* palette, char map and widths */
    n = (int)font[0] * 2 + (int)font[5];
    for (i = 0; i < n; i++)
        font[pos++] = (byte)fgetc(fp);

    /* glyph bitmaps, each row padded to a multiple of 4 bytes */
    width_ofs = (int)font[0] + (int)font[5] + FONT_PALETTE_OFS;
    for (i = 0; i < (int)font[0]; i++, width_ofs++) {
        stride = GLYPH_STRIDE(font[width_ofs]);
        for (col = 0; col < stride * (int)font[2]; col++)
            font[pos + col] = 0;
        for (row = 0; row < (int)font[2]; row++) {
            for (col = 0; col < (int)font[width_ofs]; col++)
                font[pos + col] = (byte)fgetc(fp);
            pos += stride;
        }
    }

    /* remembered as the "last loaded font" (used for message popups by savegame) */
    g_last_font = (FontHeader *)font;
    g_res_saved_pos = ftell(fp);
    fclose(fp);
    return (FontHeader *)font;

fail:
    /* the original calls fclose() even when res_fopen returned NULL (Borland's fclose
     * rejects NULL); Watcom's would crash, so it is guarded here */
    if (fp != NULL)
        fclose(fp);
    return NULL;
}

/* 2728:0210  Set font palette entry 'index' to 'color'; index < 0 sets the shadow colour.
 * Returns the previous value (font palette byte / low byte of the shadow colour).
 * (2728:0221 font_set_color_body is just the middle of this function, not a real entry.) */
byte font_set_color(char color, FontHeader *font, char index)
{
    byte *entry = FONT_BYTES(font) + (int)index + FONT_PALETTE_OFS;
    byte old = *entry;      /* read before the range check, like the original */

    if (index < 0) {
        old = (byte)g_font_shadow_color;
        g_font_shadow_color = (i16)color;
    } else if ((char)font->ncolors > index) {
        *entry = (byte)color;
    }
    return old;
}

/* 2728:0254  Index of character ch in the font's character map, or -1. */
i16 font_find_glyph(byte ch, FontHeader *font)
{
    byte *charmap = FONT_BYTES(font) + FONT_CHARMAP_OFS(font);
    int count = font->nglyphs;
    int i;

    for (i = 0; i < count; i++) {
        if (charmap[i] == ch)
            return i;
    }
    return -1;
}

/* 2728:0293  Draw one glyph column by column (one plane select per column). */
void font_draw_glyph(i16 x, i16 y, FontHeader *font, uint page_offs, i16 glyph)
{
    byte *data = FONT_BYTES(font);
    uint widths_ofs = FONT_WIDTHS_OFS(font);
    int bitmap_ofs = (int)font->nglyphs * 2 + (int)font->ncolors + FONT_PALETTE_OFS;
    int height = font->height;
    int width, stride;
    int col, row, col_ofs;
    byte pix;

    for (col = 0; col < glyph; col++)
        bitmap_ofs += GLYPH_STRIDE(data[widths_ofs + col]) * height;

    width = data[widths_ofs + glyph];
    stride = GLYPH_STRIDE(width);
    col_ofs = bitmap_ofs;
    for (col = 0; col < width; col++, col_ofs++) {
        x_set_write_plane((byte)(x + col));
        for (row = 0; row < (int)font->height; row++) {
            pix = data[col_ofs + row * stride];
            if (pix != 0)
                x_put_pix_noplane(x + col, y + row, data[pix + 5], page_offs);
        }
    }
}

/* 2728:039b  Draw one character (optionally with a shadow first). Returns the glyph index
 * or -1 if the character is not in the font. */
i16 font_draw_char(i16 x, i16 y, byte ch, FontHeader *font, char shadow, uint page_offs)
{
    byte saved[FONT_SHADOW_COLORS];
    byte *palette = FONT_BYTES(font) + FONT_PALETTE_OFS;
    i16 glyph;
    int i;

    glyph = font_find_glyph(ch, font);
    if (glyph < 0)
        return glyph;

    if (shadow) {
        for (i = 0; i < FONT_SHADOW_COLORS; i++) {
            saved[i] = palette[i];
            font_set_color((char)g_font_shadow_color, font, (char)i);
        }
        font_draw_glyph(x + g_font_shadow_dx, y + g_font_shadow_dy, font, page_offs, glyph);
        for (i = 0; i < FONT_SHADOW_COLORS; i++)
            palette[i] = saved[i];
    }
    font_draw_glyph(x, y, font, page_offs, glyph);
    return glyph;
}

/* 2728:046d  Pixel width of str up to CR/LF/NUL. x is the starting column used for tab
 * stops. Note: glyph 0 is treated like a missing character (original "<= 0" test), and x
 * advances by the running total instead of the character width (original behaviour). */
i16 font_text_width(const char *str, FontHeader *font, i16 x)
{
    byte *data = FONT_BYTES(font);
    i16 width = 0;          /* 16-bit like the original: x += width can wrap */
    int i, glyph;
    byte c;

    for (i = 0; ; i++) {
        c = (byte)str[i];
        if (c == '\r' || c == '\n' || c == '\0')
            break;
        glyph = font_find_glyph(c, font);
        if (glyph > 0) {
            width += (int)data[FONT_WIDTHS_OFS(font) + glyph] + (int)font->char_spacing
                     + (char)g_font_extra_spacing - 1;
        } else if (c == FONT_CHAR_TAB1 || c == FONT_CHAR_TAB2) {
            width += g_font_tab_width - x % g_font_tab_width;
        } else {
            width += font->space_width;
        }
        x += width;
    }
    return width;
}

/* 2728:0523  Print a string. flags & 3: 1 = centred on x, 2 = right-aligned at x;
 * flags & 4 = shadow. CR/LF start a new line at the original x. Returns the width drawn
 * (end x of the last line minus x). */
i16 font_print(i16 x, i16 y, const char *str, FontHeader *font, byte flags, uint page_offs)
{
    i16 start_x = x;
    char shadow = (char)(flags & 4);
    char one[2];
    int i;

    switch (flags & 3) {
    case 1: x -= font_text_width(str, font, 0) / 2; break;
    case 2: x -= font_text_width(str, font, 0); break;
    }

    for (i = 0; str[i] != '\0' && i != FONT_MAX_CHARS; i++) {
        if (str[i] == '\r' || str[i] == '\n') {
            y += (char)font->height + 1;
            x = start_x;
        } else {
            font_draw_char(x, y, (byte)str[i], font, shadow, page_offs);
            one[0] = str[i];
            one[1] = '\0';
            x += font_text_width(one, font, x - start_x);
        }
    }
    return x - start_x;
}

/* 2728:0613  Print a signed decimal integer with font_print. */
void font_print_int(i16 x, i16 y, i16 value, FontHeader *font, byte flags, uint page_offs)
{
    char buf[10];
    int negative;
    int i;

    memset(buf, 0, sizeof(buf));
    negative = 0;
    if (value < 0) {
        negative = 1;
        buf[0] = '-';
        buf[1] = '\0';
        value = -value;
    }
    /* insert digits at the front (after the sign), shifting the rest right */
    do {
        for (i = 8; i > 0; i--)
            buf[i] = buf[i - 1];
        buf[negative] = (char)(value % 10 + '0');
        value /= 10;
    } while (value != 0);

    font_print(x, y, buf, font, flags, page_offs);
}

/* 2728:06b0  Short I/O delay: 7 reads of port 300h (used by the GUS reset). */
byte gus_io_delay(void)
{
    inp(0x300);
    inp(0x300);
    inp(0x300);
    inp(0x300);
    inp(0x300);
    inp(0x300);
    return (byte)inp(0x300);
}
