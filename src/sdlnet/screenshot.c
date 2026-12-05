/*
 * screenshot.c - BMP screenshots of the visible Mode X page (original segment 2709).
 */
#include "slicks.h"

#define SHOT_WIDTH      320
#define SHOT_HEIGHT     200
#define SHOT_MAX_FILES  99
#define KBD_DATA_PORT   0x60
#define KBD_EXTENDED    0xE0
#define KBD_RELEASE     0x80

/* DS:1df3  Constant BMP file + info header for a 320x200x8 image. In the original it is
 * followed by a 0xFF terminator (DS:1e29) that ends the byte-by-byte write loop. */
BmpHeader g_bmp_header = {
    { 'B', 'M' },
    0xFE36UL,           /* file size: 54 + 1024 + 64000 */
    0,
    0x436UL,            /* data offset */
    40,                 /* info header size */
    SHOT_WIDTH,
    SHOT_HEIGHT,
    1,                  /* planes */
    8,                  /* bits per pixel */
    0,                  /* no compression */
    64000UL,            /* image size */
    0, 0, 0, 0
};

/* 2709:0007  Write the visible page and the current DAC palette as an 8-bit BMP.
 * Returns 0 = ok, 1 = file could not be created. */
i16 save_bmp_screenshot(const char *filename)
{
    FILE *fp;
    const byte *hdr = (const byte *)&g_bmp_header;
    char r, g, b;
    int i, x, y;

    fp = fopen(filename, "w+b");
    if (fp == NULL)
        return 1;

    for (i = 0; i < (int)sizeof(BmpHeader); i++)
        fputc(hdr[i], fp);

    /* palette: B, G, R, 0 with 6-bit DAC values scaled to 8 bits */
    for (i = 0; i < 256; i++) {
        vga_get_palette_entry((uchar)i, (uchar *)&r, (uchar *)&g, (uchar *)&b);
        fputc(b << 2, fp);
        fputc(g << 2, fp);
        fputc(r << 2, fp);
        fputc(0, fp);
    }

    /* pixels, bottom-up */
    for (y = SHOT_HEIGHT - 1; y >= 0; y--) {
        for (x = 0; x < SHOT_WIDTH; x++)
            fputc(x_get_pix(x, y, g_x_visible_page_offs), fp);
    }
    fclose(fp);
    return 0;
}

/* Read the keyboard controller; an extended-key prefix counts as "pressed" (0). */
static int kbd_read_scancode(void)
{
    int code = inp(KBD_DATA_PORT);

    if (code == KBD_EXTENDED)
        code = 0;
    return code;
}

/* 2709:011f  Screenshot hotkey: if enabled (g_1df2), save to the first free
 * "<prefix>NN.BMP" (prefix = first 6 chars of name_prefix replacing "SCREEN", NN = 00..98),
 * then wait until the key is released. Returns 0 if a file was written, 1 otherwise. */
i16 take_screenshot(const char *name_prefix)
{
    char name[13] = "SCREEN00.BMP";     /* local copy of DS:1e2a, patched below */
    FILE *fp;
    int scancode;
    int i;

    for (i = 0; i < 6; i++)
        name[i] = name_prefix[i];

    i = 0;
    if (g_1df2) {
        scancode = kbd_read_scancode();
        for (; i < SHOT_MAX_FILES; i++) {
            name[6] = (char)(i / 10 + '0');
            name[7] = (char)(i % 10 + '0');
            fp = fopen(name, "r+b");
            if (fp == NULL) {
                /* (the original also calls fclose(NULL) here, harmless in Borland's RTL) */
                save_bmp_screenshot(name);
                i = 200;        /* ends the loop: 201 = "saved" */
            } else {
                fclose(fp);
            }
        }
        while (scancode < KBD_RELEASE) {
            scancode = kbd_read_scancode();
            plat_idle();
        }
    }
    return (i > 100) ? 0 : 1;
}
