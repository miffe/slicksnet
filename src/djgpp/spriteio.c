/*
 * spriteio.c - planar (Mode X) sprite loading and manipulation
 * (original segments 2971, 29e6, 2aa3, 2acb, 2af5).
 *
 * In-memory sprite ("PBM") layout: PbmHeader {width_div4, height}, then 4 planes of
 * width_div4*height bytes (pixel x is in plane x&3, column x>>2), then one trailing byte
 * = number of padding columns (pitch - real width).
 *
 * Sprite file formats:
 *   old:   byte b0 (bit0 = width bit 8, bits 1.. = mode, must be < 4), byte width lo,
 *          byte height
 *   new:   't','I',0x1A, byte mode, byte hi (bits 4-7 = width bits 8-11, bits 0-3 =
 *          height bits 8-11), byte width lo, byte height lo
 *   mode bit 0: RLE (escape byte, then {esc,count,value} runs / literal bytes, count 0 =
 *               literal escape byte); bit 1: palette follows (count-1, RGB triplets) used
 *               to remap the colours to g_sprite_remap_palette.
 *   pixel data is stored row by row (linear).
 */
#include "slicks.h"

#define SPR_MODE_RLE        0x01
#define SPR_MODE_PALETTE    0x02

#define PBM_DATA(s)     ((s) + sizeof(PbmHeader))

/* 2971:0000  Load a sprite file into *dest (allocated if *dest is NULL or flags&SPR_ALLOC).
 * Returns 0 on success, 1 if the file is missing or not a sprite. Out of memory is fatal. */
i16 sprite_load(const char *filename, void **dest, uchar flags)
{
    byte remap[256];
    byte *plane[4];
    byte *buf;
    byte *lin;
    FILE *fp;
    byte saved_seq, linear;
    byte b0, b1, b2, hi, mode, esc, value, count;
    i16 width, height, pitch;
    i16 col_left;           /* pixels left in the current row */
    byte col;               /* running pixel column (only the low 2 bits matter) */
    long remaining;
    uint n, i, ncolors;
    byte r, g;

    show_busy_icon(1);
    buf = NULL;
    linear = flags & SPR_LINEAR;

    saved_seq = g_res_sequential;
    g_res_sequential = flags & SPR_SEQUENTIAL;
    fp = res_fopen((char *)filename);
    g_res_sequential = saved_seq;
    if (fp == NULL)
        return 1;           /* (busy icon is left on, as in the original) */

    b0 = (byte)fgetc(fp);
    b1 = (byte)fgetc(fp);
    b2 = (byte)fgetc(fp);
    if (b0 == 't' && b1 == 'I' && b2 == 0x1A) {
        mode = (byte)fgetc(fp);
        hi = (byte)fgetc(fp);
        width = (fgetc(fp) & 0xFF) + ((hi & 0xF0) << 4);
        height = (fgetc(fp) & 0xFF) + ((hi & 0x0F) << 8);
    } else {
        if (b0 >= 4) {
            fclose(fp);
            return 1;
        }
        mode = (byte)(b0 >> 1);
        width = ((b0 & 1) << 8) + b1;
        height = b2;
    }
    pitch = (i16)(((uint)width + 3) >> 2 << 2);

    if (!(flags & SPR_ALLOC))
        buf = (byte *)*dest;
    if (buf == NULL) {
        buf = (byte *)malloc((uint)(pitch * height + 3));     /* 16-bit size, wraps */
        *dest = buf;
    }
    if (buf == NULL)
        fatal_error("Out of memory [load]");

    buf[0] = (byte)((uint)pitch >> 2);
    buf[1] = (byte)height;
    for (i = 0; i < 4; i++)
        plane[i] = PBM_DATA(buf) + (uint)((int)buf[0] * (int)buf[1] * (int)i);
    lin = PBM_DATA(buf);
    col = 0;
    col_left = width;

    if (mode & SPR_MODE_RLE) {
        esc = (byte)fgetc(fp);
        remaining = (long)(uint)(width * height);
        while (remaining > 0) {
            count = 1;
            value = (byte)fgetc(fp);
            if (value == esc) {
                count = (byte)fgetc(fp);
                if (count == 0)
                    count = 1;          /* literal escape byte */
                else
                    value = (byte)fgetc(fp);
            }
            remaining -= count;
            if (!linear) {
                for (; count > 0; count--) {
                    *plane[col & 3]++ = value;
                    col++;
                    if (--col_left <= 0) {
                        col_left = width;
                        while (col & 3) {       /* pad the row to the pitch */
                            *plane[col & 3]++ = 0;
                            col++;
                        }
                    }
                }
            } else {
                for (; count > 0; count--)
                    *lin++ = value;
            }
        }
    } else if (!linear) {
        for (n = (uint)(width * height); n != 0; n--) {
            *plane[col & 3]++ = (byte)fgetc(fp);
            col++;
            if (--col_left <= 0) {
                while (col & 3) {
                    *plane[col & 3]++ = 0;
                    col++;
                }
                col_left = width;
            }
        }
    } else {
        for (n = (uint)(width * height); n != 0; n--)
            *lin++ = (byte)fgetc(fp);
    }

    /* trailing byte: number of padding columns */
    buf[(uint)(pitch * height + 2)] = (byte)((byte)pitch - (byte)width);

    if ((mode & SPR_MODE_PALETTE) && g_sprite_remap_palette != NULL) {
        /* (entries beyond ncolors stay uninitialised, as in the original) */
        ncolors = (uint)(byte)fgetc(fp) + 1;
        for (i = 0; i < ncolors; i++) {
            r = (byte)fgetc(fp);
            g = (byte)fgetc(fp);
            remap[i] = palette_find_nearest((char)r, (char)g,
                                            (char)fgetc(fp), g_sprite_remap_palette);
        }
        lin = PBM_DATA(buf);
        for (n = (uint)(pitch * height); n != 0; n--) {
            *lin = remap[*lin];
            lin++;
        }
    }

    g_res_saved_pos = ftell(fp);
    fclose(fp);
    show_busy_icon(0);
    return 0;
}

/* 2971:04cc  Load a sprite into a newly allocated buffer; NULL on failure. */
void *sprite_load_alloc(const char *filename, uchar flags)
{
    void *sprite;

    if (sprite_load(filename, &sprite, (uchar)(flags | SPR_ALLOC)) != 0)
        return NULL;
    return sprite;
}

/* 29e6:000e  Load 'count' consecutive sprites: the first from 'filename', the following
 * ones from the next archive entries (empty name = sequential). If clear_first is set, the
 * first byte of every existing buffer is cleared first. Returns 0 = ok, 1 = error. */
i16 sprite_load_multi(const char *filename, void **dests, i16 count, uchar flags,
                      char clear_first)
{
    int i;

    if (clear_first) {
        /* The original wrote the zero byte through NULL pointers too (first load: the
         * destinations are still NULL), hitting the real-mode interrupt vector table at
         * 0000:0000 - harmless there, a page fault under DPMI. Skip NULL destinations. */
        for (i = 0; i < count; i++)
            if (dests[i] != NULL)
                *(byte *)dests[i] = 0;
    }
    if (sprite_load(filename, &dests[0], flags) != 0)
        return 1;
    for (i = 1; i < count; i++) {
        if (sprite_load("", &dests[i], flags) != 0)
            return 1;
    }
    return 0;
}

/* 2aa3:0005  Rotate a sprite into dst: mode&3 = 1: 90 degrees, 2: 180, 3: 270, 0: copy. */
void sprite_transform(uchar *src, uchar *dst, uchar mode)
{
    i16 pitch = (i16)src[0] * 4;
    i16 height = src[1];
    i16 size = (i16)(pitch * height);           /* 16-bit int: may be negative */
    i16 width = pitch - (i16)src[(uint)(size + 2)];   /* real pixel width */
    i16 new_div4 = (height + 3) / 4;            /* rotated: old height is the new width */
    i16 new_pad = new_div4 * 4 - height;
    i16 new_size = (i16)(new_div4 * 4 * width); /* rotated pixel count, 16-bit int */
    i16 x, y, dx, dy;

    switch (mode & 3) {
    case 1:     /* 90 degrees */
        if ((i16)(new_size + 2) > 0)            /* signed 16-bit test, as in the original */
            memset(dst, 0, (uint)(new_size + 2));
        dst[0] = (uchar)new_div4;
        dst[1] = (uchar)width;
        dst[(uint)(new_size + 2)] = (uchar)new_pad;
        dx = height;
        for (y = 0; y < height; y++) {
            dx--;
            for (x = 0; x < width; x++)
                sprite_set_pixel(dx, x, sprite_get_pixel(x, y, src), dst);
        }
        break;

    case 2:     /* 180 degrees */
        dst[0] = src[0];
        dst[1] = (uchar)height;
        dy = height;
        for (y = 0; y < height; y++) {
            dy--;
            dx = width;
            for (x = 0; x < width; x++) {
                dx--;
                sprite_set_pixel(dx, dy, sprite_get_pixel(x, y, src), dst);
            }
            for (x = width; x < (int)src[0] * 4; x++)
                sprite_set_pixel(x, dy, 0, dst);
        }
        size = (i16)((int)src[0] * 4 * (int)src[1]);
        dst[(uint)(size + 2)] = src[(uint)(size + 2)];
        break;

    case 3:     /* 270 degrees */
        if ((i16)(new_size + 3) > 0)
            memset(dst, 0, (uint)(new_size + 3));
        dst[0] = (uchar)new_div4;
        dst[1] = (uchar)width;
        dst[(uint)(new_size + 2)] = (uchar)new_pad;
        for (y = 0; y < height; y++) {
            dy = width;
            for (x = 0; x < width; x++) {
                dy--;
                sprite_set_pixel(y, dy, sprite_get_pixel(x, y, src), dst);
            }
        }
        break;

    default:
        memcpy(dst, src, (uint)(size + 3));
        break;
    }
}

/* 2acb:000c  Draw a sprite pixel by pixel (x_put_pix), rotated by rotation&3 * 90 degrees
 * and shrunk by sampling every step-th pixel. Colour 0 is transparent. Note that the
 * unrotated case starts at (x+1, y+1), as in the original. */
void draw_sprite_rotated_scaled(i16 x, i16 y, uchar *sprite, uchar rotation, uchar step,
                                uint page)
{
    i16 pitch = (i16)sprite[0] * 4;
    i16 height = sprite[1];
    i16 width = pitch - (i16)sprite[(uint)(pitch * height + 2)];
    i16 sx, sy, px, py;
    uchar color;

    if (step == 0)
        return;

    switch (rotation & 3) {
    case 1:
        px = x + height / (int)step;
        for (sy = 0; sy < height; sy += step) {
            px--;
            py = y;
            for (sx = 0; sx < width; sx += step) {
                color = sprite_get_pixel(sx, sy, sprite);
                if (color != 0)
                    x_put_pix(px, py, color, page);
                py++;
            }
        }
        break;

    case 2:
        py = y + height / (int)step;
        for (sy = 0; sy < height; sy += step) {
            py--;
            px = x + width / (int)step;
            for (sx = 0; sx < width; sx += step) {
                px--;
                color = sprite_get_pixel(sx, sy, sprite);
                if (color != 0)
                    x_put_pix(px, py, color, page);
            }
        }
        break;

    case 3:
        px = x;
        for (sy = 0; sy < height; sy += step) {
            py = y + width / (int)step;
            for (sx = 0; sx < width; sx += step) {
                py--;
                color = sprite_get_pixel(sx, sy, sprite);
                if (color != 0)
                    x_put_pix(px, py, color, page);
            }
            px++;
        }
        break;

    default:
        py = y;
        for (sy = 0; sy < height; sy += step) {
            py++;
            px = x;
            for (sx = 0; sx < width; sx += step) {
                px++;
                color = sprite_get_pixel(sx, sy, sprite);
                if (color != 0)
                    x_put_pix(px, py, color, page);
            }
        }
        break;
    }
}

/* Offset of pixel (x,y) in a planar sprite: 16-bit offset arithmetic like the original
 * (far pointer + int wraps at 64 KB). */
#define PBM_PIXEL_OFS(s, x, y) \
    ((uint)((int)(s)[0] * (int)(s)[1] * ((x) & 3) + ((x) >> 2) + (y) * (int)(s)[0] + 2))

/* 2af5:000b  Read pixel (x,y) of a planar sprite (no bounds check). */
uchar sprite_get_pixel(i16 x, i16 y, uchar *sprite)
{
    return sprite[PBM_PIXEL_OFS(sprite, x, y)];
}

/* 2af5:0048  Write pixel (x,y) of a planar sprite (no bounds check). */
void sprite_set_pixel(i16 x, i16 y, uchar color, uchar *sprite)
{
    sprite[PBM_PIXEL_OFS(sprite, x, y)] = color;
}
