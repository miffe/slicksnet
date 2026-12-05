/*
 * palette.c - VGA palette handling (original segments 29d1, 29ee, 2a1b, 2a27, 2a9c):
 * fades, palette file loading, DAC access, nearest-colour search, tint/remap of screen
 * areas and the page-to-page screen copy.
 * Palettes are 256 RGB triplets of 6-bit values (768 bytes).
 */
#include "slicks.h"

#define PAL_SIZE            768
#define PAL_COLORS          256

#define VGA_DAC_READ_INDEX  0x3C7
#define VGA_DAC_WRITE_INDEX 0x3C8
#define VGA_DAC_DATA        0x3C9

/* A planar sprite (PbmHeader + 4 planes) may carry its palette right after the pixel data,
 * marked by these two bytes (see palette_fade). */
#define EMBEDDED_PAL_MARK0  0x70
#define EMBEDDED_PAL_MARK1  0x7E


/* globals owned by palette.c */
uchar *g_palette_partii;            /* DS:6289 */
uchar *g_palette_main;              /* DS:628d */
uchar *g_palette_6291;              /* DS:6291 */
uchar *g_palette_tune;              /* DS:6299 */
uchar g_palette_buf[PAL_SIZE];      /* DS:66dc */

/* DS:2051/2053/2055 (g_2051..g_2055): tint colour of the last build_tint_remap call;
 * only used there, so private now. */
static i16 s_tint_rgb[3];

/* port: stands in for the real-mode IVT at 0000:0000 that palette_fade(NULL) used as a palette
 * (+ room for the embedded-palette probe past a zero-sized "sprite") */
static uchar s_null_palette[PAL_SIZE + 8];

/* 29d1:000e  Fade the DAC from from_pct% to to_pct% brightness of 'palette' over
 * 'duration' hundredths of a second (synchronised to the timer tick counter).
 * 'palette' may also be a planar sprite with an embedded palette. Afterwards the palette
 * is copied to g_palette_buf and g_cur_palette points there. */
void palette_fade(i16 from_pct, i16 to_pct, i16 duration, uchar *palette)
{
    volatile u32 *ticks = &g_timer_ticks;
    uchar *mark;
    i16 from_level, to_level, level;
    i16 steps, step, elapsed;
    uint start_lo, start_hi;
    int i;

    /* The game calls this with a NULL palette (g_cur_palette before the first load, and
     * main's explicit NULL) to blank the screen. The original then read real-mode address
     * 0000:0000 (the interrupt vector table) as the "palette"; at level 0 every DAC value is 0
     * anyway, and the IVT bytes end up in g_palette_buf. SDL port: there is no IVT; a static
     * all-zero palette is used instead (a black screen, same visible effect at level 0). */
    if (palette == NULL)
        palette = s_null_palette;

    /* sprite with embedded palette? (16-bit size arithmetic as in the original) */
    mark = palette + (uint)((uint)palette[0] * 4 * (uint)palette[1]) + 4;
    if (mark[0] == EMBEDDED_PAL_MARK0 && mark[1] == EMBEDDED_PAL_MARK1)
        palette = mark + 2;
    g_cur_palette = palette;

    /* all products are 16-bit IMULs truncated to AX before the division (CWD/IDIV) */
    from_level = (i16)(from_pct << 6) / 100;
    to_level = (i16)(to_pct << 6) / 100;
    steps = (i16)(duration * g_timer_hz) / 100;

    for (step = 0; step <= steps; step++) {
        start_hi = (uint)(*ticks >> 16);
        start_lo = (uint)*ticks;

        if (steps > 0)
            level = (i16)(from_level * (i16)(steps - step) + to_level * step) / steps;
        else
            level = to_level;

        vga_wait_retrace_end();
        outp(VGA_DAC_WRITE_INDEX, 0);
        for (i = 0; i < PAL_SIZE; i++)
            outp(VGA_DAC_DATA, (uchar)((i16)((int)palette[i] * level) / 64));

        /* wait for the next tick; skip steps for ticks missed meanwhile, but always
         * show the final step */
        while ((uint)(*ticks >> 16) == start_hi && (uint)*ticks == start_lo)
            plat_idle();
        elapsed = (i16)((uint)*ticks - start_lo) - 1;
        if (elapsed > 0) {
            step += elapsed;
            if (step >= steps && step - elapsed < steps)
                step = steps - 1;
        }
    }

    if (g_cur_palette != (uchar *)g_palette_buf) {
        for (i = 0; i < PAL_SIZE; i++)
            g_palette_buf[i] = g_cur_palette[i];
    }
    g_cur_palette = g_palette_buf;
}

/* 29ee:000c  Load a 768-byte palette file (through the resource archive).
 * flags: PAL_SEQUENTIAL, PAL_ALLOC (new buffer stored in *dest), PAL_SET_DAC, or PAL_AUTO
 * (= PAL_SET_DAC if dest or *dest is NULL, else PAL_ALLOC).
 * Returns 0 = ok, 1 = file not found, 2 = out of memory. */
i16 palette_load(const char *filename, uchar **dest, uchar flags)
{
    uchar *buf = NULL;
    byte saved_seq;
    FILE *fp;
    uchar r, g;
    int i;

    if (dest != NULL)
        buf = *dest;
    if (flags & PAL_AUTO)
        flags = (buf == NULL) ? PAL_SET_DAC : PAL_ALLOC;

    saved_seq = g_res_sequential;
    g_res_sequential = flags & PAL_SEQUENTIAL;
    fp = res_fopen((char *)filename);
    g_res_sequential = saved_seq;
    if (fp == NULL)
        return 1;

    if (flags & PAL_ALLOC) {
        buf = (uchar *)malloc(PAL_SIZE);
        if (buf == NULL)
            return 2;       /* (the original leaks the open file here) */
        *dest = buf;        /* (not checked for dest == NULL in the original) */
    }

    if (buf != NULL) {
        for (i = 0; i < PAL_SIZE; i++)
            buf[i] = (uchar)fgetc(fp);
        if (flags & PAL_SET_DAC) {
            for (i = 0; i < PAL_SIZE; i += 3)
                vga_set_palette_entry((uchar)(i / 3), buf[i], buf[i + 1], buf[i + 2]);
        }
    } else if (flags & PAL_SET_DAC) {
        /* no buffer: stream the file straight into the DAC */
        for (i = 0; i < PAL_COLORS; i++) {
            r = (uchar)fgetc(fp);
            g = (uchar)fgetc(fp);
            vga_set_palette_entry((uchar)i, r, g, (uchar)fgetc(fp));
        }
    }

    g_res_saved_pos = ftell(fp);
    fclose(fp);
    return 0;
}

/* 29ee:01a2  Load a palette file into an existing buffer (flags & (PAL_SEQUENTIAL|PAL_SET_DAC)).
 * Returns like palette_load; 2 if buffer is NULL. */
i16 palette_load_into(const char *filename, uchar *buffer, uchar flags)
{
    uchar *dest;

    if (buffer == NULL)
        return 2;
    dest = buffer;
    return palette_load(filename, &dest, flags & (PAL_SEQUENTIAL | PAL_SET_DAC));
}

/* 2a1b:0001  Write one DAC entry. */
void vga_set_palette_entry(uchar index, uchar r, uchar g, uchar b)
{
    outp(VGA_DAC_WRITE_INDEX, index);
    outp(VGA_DAC_DATA, r);
    outp(VGA_DAC_DATA, g);
    outp(VGA_DAC_DATA, b);
}

/* 2a1b:001c  Read one DAC entry. */
void vga_get_palette_entry(uchar index, uchar *r, uchar *g, uchar *b)
{
    outp(VGA_DAC_READ_INDEX, index);
    *r = (uchar)inp(VGA_DAC_DATA);
    *g = (uchar)inp(VGA_DAC_DATA);
    *b = (uchar)inp(VGA_DAC_DATA);
}

/* 2a1b:0040  Index (1..255, colour 0 is never chosen) of the palette entry with the
 * smallest sum of absolute RGB differences; 1 if none is closer than 300. */
uchar palette_find_nearest(char r, char g, char b, uchar *palette)
{
    char target[3];
    uchar best = 1;
    int best_dist = 300;
    int dist, diff;
    int ofs, c;

    target[0] = r;
    target[1] = g;
    target[2] = b;
    for (ofs = 3; ofs < PAL_SIZE; ofs += 3) {
        dist = 0;
        for (c = 0; c < 3; c++) {
            diff = (int)palette[ofs + c] - (int)target[c];
            if (diff < 0)
                diff = -diff;
            dist += diff;
        }
        if (dist < best_dist) {
            best_dist = dist;
            best = (uchar)(ofs / 3);
        }
    }
    return best;
}

/* 2a27:0002  Build a 256-entry remap table that blends every palette colour with the tint
 * colour (r,g,b) by 'percent' and maps the result to the nearest palette colour. */
void build_tint_remap(uchar *palette, uchar *remap, i16 r, i16 g, i16 b, char percent)
{
    i16 tint[3];
    char mixed[3];
    int weight, inv_weight;
    int ofs = 0;
    uchar color;
    int c;

    s_tint_rgb[0] = r;
    s_tint_rgb[1] = g;
    s_tint_rgb[2] = b;
    memcpy(tint, s_tint_rgb, sizeof(tint));

    /* percent -> 0..128 weight, truncated to a signed byte like the original */
    weight = (char)(((int)percent << 5) / 25);
    inv_weight = 0x80 - weight;

    color = 0;
    do {
        for (c = 0; c < 3; c++) {
            /* palette bytes are read as signed chars (CBW) */
            /* 16-bit IMULs and ADD, then SAR 7 */
            mixed[c] = (char)((i16)(tint[c] * weight
                                    + (char)palette[ofs++] * inv_weight) >> 7);
        }
        remap[color] = palette_find_nearest(mixed[0], mixed[1], mixed[2], palette);
        color++;
    } while (color != 0);
}

/* 2a27:00c8  Replace every pixel of the screen rectangle (x1,y1)-(x2,y2) on the page at
 * VRAM offset 'page' by remap[pixel]. Works plane by plane. */
void remap_screen_rect(i16 x1, i16 y1, i16 x2, i16 y2, uchar *remap, uint page)
{
    u16 vram;
    int x, cols, skip, rows, n;

    for (x = x1; x < x1 + 4; x++) {
        x_set_read_plane((byte)x);
        x_set_write_plane((byte)x);
        vram = (u16)(page + x / 4 + y1 * g_x_logical_byte_width);
        cols = (x2 - x + 3) / 4;
        if (cols < 0)
            cols = 0;
        skip = g_x_logical_byte_width - cols;
        for (rows = y2 - y1; rows > 0; rows--) {
            for (n = cols; n > 0; n--) {
                vga_wr(vram, remap[vga_rd(vram)]);
                vram++;
            }
            vram += skip;
        }
    }
}

/* 2a27:0172  Tint a screen rectangle towards (r,g,b) by 'percent'. b == TINT_GREY means
 * g = b = r. If palette is NULL the current DAC contents are used. */
void tint_screen_rect(i16 x1, i16 y1, i16 x2, i16 y2, i16 r, i16 g, i16 b,
                      char percent, uchar *palette, uint page)
{
    uchar dac[PAL_SIZE];
    uchar remap[PAL_COLORS];
    int i;

    if (b == TINT_GREY) {
        b = r;
        g = r;
    }
    if (palette == NULL) {
        for (i = 0; i < PAL_COLORS; i++)
            vga_get_palette_entry((uchar)i, &dac[i * 3], &dac[i * 3 + 1], &dac[i * 3 + 2]);
        palette = dac;
    }
    build_tint_remap(palette, remap, r, g, b, percent);
    remap_screen_rect(x1, y1, x2, y2, remap, page);
}

/* 2a27:0218  Remap the screen pixels under the non-zero pixels of a planar sprite
 * (shadow effect). */
void remap_sprite_shadow(i16 x, i16 y, uchar *sprite, uchar *remap, uint page)
{
    PbmHeader *hdr = (PbmHeader *)sprite;
    uchar width = hdr->width_div4;
    uchar height = hdr->height;
    int skip = g_x_logical_byte_width - width;
    uchar *src = sprite + sizeof(PbmHeader);
    u16 vram;
    int plane_x, rows, n;

    for (plane_x = x; plane_x < x + 4; plane_x++) {
        x_set_read_plane((byte)plane_x);
        x_set_write_plane((byte)plane_x);
        vram = (u16)(page + plane_x / 4 + y * g_x_logical_byte_width);
        for (rows = height; rows > 0; rows--) {
            for (n = width; n > 0; n--) {
                if (*src != 0)
                    vga_wr(vram, remap[vga_rd(vram)]);
                src++;
                vram++;
            }
            vram += skip;
        }
    }
}

/* 2a9c:0001  Copy a whole page (VRAM offset src_page) to another page, one line at a time
 * through a temporary buffer. */
void copy_screen_page(uint src_page, uint dst_page)
{
    byte *line;
    int y;

    /* The original calls x_set_doublebuffer() without pushing an argument (so it gets a
     * stale stack word). All callers have double buffering active already, in which case
     * the call is a no-op; the argument here gives XLIB's default (half the height). */
    x_set_doublebuffer(g_x_logical_height);

    line = (byte *)malloc((i16)(g_x_logical_pixel_width + 10));
    if (line == NULL)
        return;
    for (y = 0; y < (int)g_x_logical_height; y++) {
        x_get_pbm(0, y, g_x_logical_pixel_width, 1, line, src_page);
        x_put_pbm(0, y, line, dst_page);
    }
    free(line);
}
