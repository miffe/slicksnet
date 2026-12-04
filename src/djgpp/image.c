/*
 * image.c - image helpers (original segments 2c45, 2c4a, 2ca2, 2cdf, 2cec):
 * big-endian word I/O, PCX decoding, 16-bit "hicolor" images, depth-masked sprite drawing
 * and the shaded panel used by the menus.
 *
 * 16-bit pixel format (Image16 data, 2 bytes per pixel):
 *   byte 0: bit 7 = transparent, bits 5-6 = green bits 4-3, bits 0-4 = red (5 bits)
 *   byte 1: bits 5-7 = green bits 2-0, bits 0-4 = blue (5 bits)
 */
#include "slicks.h"

#define PCX_SIGNATURE       0x0A
#define PCX_BITS_PER_PIXEL  8
#define PCX_RUN_MARK        0xC0    /* bytes >= this are run counts (low 6 bits) */
#define PCX_PALETTE_MARK    0x0C
#define PCX_MAX_IMAGE       65000L  /* bytes */
#define PCX_EXTRA_ALLOC     800     /* header + palette marker + 768-byte palette */

#define IMG16_MAGIC0        't'
#define IMG16_MAGIC1        0xB1
#define IMG16_MAGIC2        0x1A
#define IMG16_FMT_16BIT     0xB1    /* plain 16-bit image */
#define IMG16_FMT_PLANAR    0xB2    /* converted in place into a planar sprite at +2 */
#define IMG16_FMT_CACHE     0xB3    /* 16-bit image, convert on first draw */
#define IMG16_TRANSPARENT   0x80

#define EMBEDDED_PAL_MARK0  0x70    /* see palette_fade */
#define EMBEDDED_PAL_MARK1  0x7E

#define ZBUF_WIDTH          320

/* 2c45:0002  Read a big-endian 16-bit word. */
i16 fread_word_be(FILE *fp)
{
    int hi = fgetc(fp) << 8;
    return (i16)(hi + (fgetc(fp) & 0xFF));
}

/* 2c45:002e  Write a big-endian 16-bit word. */
void fwrite_word_be(i16 value, FILE *fp)
{
    fputc(value >> 8, fp);
    fputc(value, fp);
}

/* 2c4a:00de  Decode a PCX file whose first 3 header bytes have been read.
 * nplanes 1: 8-bit image -> planar sprite; nplanes 3: 24-bit image -> Image16 (format B1).
 * The 256-colour palette is appended after the image (marker 70 7E + 768 bytes, 6-bit).
 * Closes the file. All errors are fatal. */
byte *pcx_decode_body(FILE *fp, char nplanes)
{
    byte *plane[4];
    byte *img;
    byte *dst16 = NULL;
    byte *pal;
    i16 xmin, ymin;
    int lo;
    uint width, height;
    uint x, y;
    long bytes_per_pixel;
    char p, k, count;
    int c, v;
    int r5, g_hi, i;
    byte g_lo;

    if (fgetc(fp) != PCX_BITS_PER_PIXEL)
        fatal_error("PCX [!8bit]");
    lo = fgetc(fp);
    xmin = lo + (fgetc(fp) << 8);
    lo = fgetc(fp);
    ymin = lo + (fgetc(fp) << 8);
    lo = fgetc(fp);
    width = (uint)(lo + (fgetc(fp) << 8) - xmin + 1);
    lo = fgetc(fp);
    height = (uint)(lo + (fgetc(fp) << 8) - ymin + 1);

    fseek(fp, 0x35L, SEEK_CUR);         /* -> number of planes (offset 65) */
    if ((char)fgetc(fp) != nplanes)
        fatal_error("PCX [not right type]");
    fseek(fp, 0x3EL, SEEK_CUR);         /* -> image data (offset 128) */

    bytes_per_pixel = (nplanes == 1) ? 1L : 2L;
    /* width*height is a 16-bit product (wraps), the size check is done in long; the
     * allocation size is a 16-bit unsigned again (can wrap past 64 KB with the extra) */
    if ((long)(uint)(width * height) * bytes_per_pixel > PCX_MAX_IMAGE)
        fatal_error("loadPCX [too large image]");
    img = (byte *)malloc((uint)((uint)((long)(uint)(width * height) * bytes_per_pixel)
                                + PCX_EXTRA_ALLOC));
    if (img == NULL)
        fatal_error("OoM [PCX]");

    if (nplanes == 1) {
        img[0] = (byte)(width >> 2);
        img[1] = (byte)height;
    } else {
        img[0] = 0;
        img[1] = IMG16_FMT_16BIT;
        img[2] = (byte)width;
        img[3] = (byte)(width >> 8);
        img[4] = (byte)height;
        img[5] = (byte)(height >> 8);
    }

    for (y = 0; y < height; y++) {
        for (p = 0; p < nplanes; p++) {
            if (nplanes == 1) {
                for (c = 0; c < 4; c++)
                    plane[c] = img + (uint)(((uint)(y * width) >> 2)
                                            + (int)img[0] * (int)img[1] * c + 2);
            } else {
                dst16 = img + (uint)(y * width * 2 + 6);
            }
            x = 0;
            while (x < width) {
                count = 1;
                v = fgetc(fp);
                if (v >= PCX_RUN_MARK) {
                    count = (char)(v & 0x3F);
                    v = fgetc(fp);
                }
                for (k = 0; k < count; k++) {
                    r5 = v >> 3;                        /* also blue for plane 2 */
                    g_hi = (v & 0xC0) >> 1;
                    g_lo = (byte)((v & 0x38) << 2);
                    if (nplanes == 1) {
                        *plane[x & 3]++ = (byte)v;
                    } else {
                        switch (p) {
                        case 0: dst16[0] = (byte)r5; break;                       /* red */
                        case 1: dst16[0] += (byte)g_hi; dst16[1] = g_lo; break;   /* green */
                        case 2: dst16[1] += (byte)r5; break;                      /* blue */
                        }
                        dst16 += 2;
                    }
                    x++;
                }
            }
        }
    }

    /* planar trailer: padding columns (for 16-bit images this rewrites the width low byte) */
    img[(uint)((int)img[0] * 4 * (int)img[1] + 2)] = (byte)((byte)width - (byte)(img[0] << 2));

    if (fgetc(fp) != PCX_PALETTE_MARK)
        fatal_error("PCX: palette error");
    /* (for 16-bit images img[0] is 0, so this overwrites the height and the first pixels –
     * original behaviour) */
    pal = img + (uint)((int)img[0] * 4 * (int)img[1] + 4);
    pal[0] = EMBEDDED_PAL_MARK0;
    pal[1] = EMBEDDED_PAL_MARK1;
    pal += 2;
    for (i = 0; i < 768; i++)
        pal[i] = (byte)(fgetc(fp) / 4);

    fclose(fp);
    /* The original calls ftell() after fclose(); Borland's ftell then fails and returns
     * -1L ("no saved position"). Calling ftell on a closed stream is unsafe here. */
    g_res_saved_pos = -1L;
    return img;
}

/* 2c4a:051a  Load an 8-bit PCX file as a planar sprite (with embedded palette).
 * NULL if the file cannot be opened. */
byte *pcx_load_sprite(const char *filename)
{
    FILE *fp = res_fopen((char *)filename);

    if (fp == NULL)
        return NULL;
    if (fgetc(fp) != PCX_SIGNATURE)
        fatal_error("PCX [not PCX]");
    fgetc(fp);      /* version */
    fgetc(fp);      /* encoding */
    return pcx_decode_body(fp, 1);
}

/* 2ca2:0009  Load a 16-bit image: raw 't' B1 1A format (BE width/height, 2 bytes per pixel)
 * or a 24-bit PCX. flags bit 0: sequential archive read; bit 1: format B3 (cache the
 * palette-converted sprite on first draw). Errors are fatal. */
Image16 *load_image16(const char *filename, byte flags)
{
    Image16 *img = NULL;
    byte *data;
    byte saved_seq;
    FILE *fp;
    byte b0, b1, b2;
    i16 width, height;
    uint size, i;

    saved_seq = g_res_sequential;
    g_res_sequential = flags & 1;
    fp = res_fopen((char *)filename);
    g_res_sequential = saved_seq;
    /* the original reads from the NULL stream if the file is missing (garbage, then most
     * likely the "unknown file" error); report that error directly instead */
    if (fp == NULL)
        fatal_error("Load16 [unknown file]");

    b0 = (byte)fgetc(fp);
    b1 = (byte)fgetc(fp);
    b2 = (byte)fgetc(fp);
    if (b0 == IMG16_MAGIC0 && b1 == IMG16_MAGIC1 && b2 == IMG16_MAGIC2) {
        if (fgetc(fp) != 0)
            fatal_error("Load16 [FileMode?]");
        width = fread_word_be(fp);
        height = fread_word_be(fp);
        size = (uint)(width * height * 2 + 6);
        img = (Image16 *)malloc(size);
        if (img == NULL)
            fatal_error("OoM [16bmp]");
        data = (byte *)img;
        data[0] = 0;
        data[1] = (byte)((flags & 2) + IMG16_FMT_16BIT);
        data[2] = (byte)width;
        data[3] = (byte)(width >> 8);
        data[4] = (byte)height;
        data[5] = (byte)(height >> 8);
        for (i = 6; i < size; i++)
            data[i] = (byte)fgetc(fp);
        g_res_saved_pos = ftell(fp);
        fclose(fp);
    } else if (b0 == PCX_SIGNATURE && b1 == 5 && b2 == 1) {
        img = (Image16 *)pcx_decode_body(fp, 3);
    } else {
        fatal_error("Load16 [unknown file]");
    }
    return img;
}

/* 2ca2:01ae  Draw a 16-bit image, mapping every pixel to the nearest colour of
 * g_cur_palette. Format B3 images are converted in place into a planar sprite at +2
 * (format B2) while drawing; B2 images are then drawn with x_put_masked_pbm.
 * Only the low bytes of width/height are used. */
void put_image16(i16 x, i16 y, Image16 *img, uint page)
{
    byte *data = (byte *)img;
    byte *pix = data + sizeof(Image16);
    byte *spr = NULL;
    i16 width, height;
    i16 sx, sy;
    byte cache;
    uint size;
    byte color, b0, b1;

    if (img->zero != 0)
        fatal_error("put16] format");

    if (img->format == IMG16_FMT_16BIT || img->format == IMG16_FMT_CACHE) {
        width = data[2];
        height = data[4];
        cache = (byte)(img->format + 0x4F);     /* 0 for B1, nonzero for B3 */
        size = (uint)((width + 3) * height + 4);
        if (cache) {
            spr = (byte *)malloc(size);
            if (spr == NULL) {
                cache = 0;
            } else {
                img->format = IMG16_FMT_PLANAR;
                spr[0] = (byte)((width + 3) / 4);
                spr[1] = (byte)height;
            }
        }

        for (sy = 0; sy < height; sy++) {
            for (sx = 0; sx < width; sx++) {
                color = 0;
                b0 = pix[0];
                if (!(b0 & IMG16_TRANSPARENT)) {
                    b1 = pix[1];
                    color = palette_find_nearest(
                        (char)((b0 & 0x1F) << 1),
                        (char)(((b0 & 0x60) >> 1) + ((b1 & 0xE0) >> 4)),
                        (char)((b1 & 0x1F) << 1),
                        g_cur_palette);
                    x_put_pix(x + sx, y + sy, color, page);
                }
                if (cache)
                    sprite_set_pixel(sx, sy, color, spr);
                pix += 2;
            }
        }

        if (cache) {
            for (sx = width; sx < (int)spr[0] * 4; sx++) {
                for (sy = 0; sy < height; sy++)
                    sprite_set_pixel(sx, sy, 0, spr);
            }
            spr[(uint)((int)spr[0] * 4 * (int)spr[1] + 2)] = (byte)((4 - (width & 3)) & 3);
            memcpy(data + 2, spr, size);
            free(spr);
        }
    } else if (img->format == IMG16_FMT_PLANAR) {
        x_put_masked_pbm(x, y, data + 2, page);
    } else {
        fatal_error("put16] Format");
    }
}

/* 2cdf:0006  Draw a planar sprite pixel by pixel, only where the depth map value is
 * <= depth. zbuf is a planar sprite (direct == 0) or a linear 320-wide byte map. */
void draw_sprite_zmasked(i16 x, i16 y, byte *sprite, byte depth, byte *zbuf, char direct,
                         uint page)
{
    uint src = sizeof(PbmHeader);
    int plane, row, col;
    i16 px, py;
    byte color;

    for (plane = 0; plane < 4; plane++, x++) {
        x_set_write_plane((byte)x);
        py = y;
        for (row = 0; row < (int)sprite[1]; row++, py++) {
            px = x;
            for (col = 0; col < (int)sprite[0]; col++, px += 4) {
                color = sprite[src++];
                if (color == 0)
                    continue;
                if (!direct) {
                    if ((int)sprite_get_pixel(px, py, zbuf) > (int)depth)
                        continue;
                } else {
                    if (zbuf[(uint)(px + py * ZBUF_WIDTH)] > depth)   /* 16-bit offset */
                        continue;
                }
                x_put_pix_noplane(px, py, color, page);
            }
        }
    }
}

/* 2cec:0003  Draw a shaded, rounded panel in colour (r,g,b) with horizontal lines:
 * lighter rim at the top, darker at the bottom. */
void draw_bevel_panel(i16 x, i16 y, i16 w, i16 h, char r, char g,
                      char b, uint page)
{
    byte light, mid, dark, rim;
    i16 edge, inner, half_h;
    i16 i, ly;
    char pass;

    light = palette_find_nearest((char)(r + 15), (char)(g + 15),
                                 (char)(b + 15), g_cur_palette);
    mid = palette_find_nearest(r, g, b, g_cur_palette);
    dark = palette_find_nearest((char)(r - 20), (char)(g - 20),
                                (char)(b - 20), g_cur_palette);

    edge = w / 5;
    if (edge > 25)
        edge = 25;
    half_h = h / 2;
    inner = w / 2 + 1;

    for (i = 0; i <= half_h; i++) {
        /* pass -1: top line in the light colour, pass 0: bottom line in the dark colour */
        rim = light;
        ly = y + i;
        for (pass = -1; pass <= 0; pass++) {
            x_rect_fill_clipped(x + inner, ly, x + w - inner, ly + 1, mid, page);
            x_rect_fill_clipped(x + edge, ly, x + inner, ly + 1, rim, page);
            x_rect_fill_clipped(x + w - inner, ly, x + w - edge, ly + 1, rim, page);
            rim = dark;
            ly = y + h - i;
        }
        inner = edge ? edge : 1;
        edge >>= 1;
    }
}
