/*
 * vesa.c - VESA SVGA mode setup with bank switching (original segment 264d) and the
 * full-screen SVGA PCX viewer used for the start image (segment 3063).
 *
 * The bank-switching state lived in the code segment of 264d in the original
 * (CS:0006..CS:0016); here it is ordinary static data.
 */
#include "slicks.h"

#define VBE_GET_INFO        0x4F00
#define VBE_GET_MODE_INFO   0x4F01
#define VBE_SET_MODE        0x4F02
#define VBE_WINDOW_CONTROL  0x4F05
#define VBE_OK              0x004F
#define VBE_INFO_SIZE       256     /* size of the caller's info buffer */

#define VBE_MODE_640x480    0x101
#define VBE_MODE_800x600    0x103
#define VBE_MODE_1024x768   0x107

#define PCX_SIGNATURE       0x0A
#define PCX_PALETTE_MARK    0x0C

static uint s_win_granularity;      /* CS:0006 window granularity in KB */
                                    /* CS:0008 VBE window function pointer: not used in
                                     * protected mode, see call_win_func */
static uint s_cur_bank;             /* CS:0010 current window position (granularity units) */
static byte s_gran_shift;           /* CS:0012 log2(granularity) */
static uint s_gran_mask;            /* CS:0013 granularity - 1 (unused) */
static uint s_bank_step;            /* CS:0015 64 KB in granularity units */

/* Set window A to 'position' (granularity units). The original far-called the real-mode
 * VBE window function (mode info +0Ch) with BX = 0, DX = position. That real-mode code
 * cannot be called directly from protected mode, so the equivalent VBE service
 * INT 10h AX=4F05 (BH = 0 set window, BL = 0 window A, DX = position) is used instead. */
static void call_win_func(uint position)
{
    __dpmi_regs r;

    memset(&r, 0, sizeof(r));
    r.x.ax = VBE_WINDOW_CONTROL;
    r.x.bx = 0;
    r.x.dx = position;
    dosx_int(0x10, &r);
}

/* 264d:0017  Move the VESA window to the next 64 KB bank. */
void vesa_next_bank(void)
{
    s_cur_bank += s_bank_step;
    call_win_func(s_cur_bank);
}

/* 264d:0037  Check for VESA, get the mode info into info_buf (256 bytes, also used for the
 * controller info), set the mode and prepare bank switching (bank 0 selected).
 * Returns 0 on success, 1 if the 'V' signature is missing, else the VBE status - 0x4F.
 * The VBE calls write into the DOS transfer buffer, which is copied to info_buf. */
i16 vesa_init_mode(i16 vesa_mode, byte *info_buf)
{
    __dpmi_regs r;
    VbeModeInfo *info = (VbeModeInfo *)info_buf;
    uint gran;
    byte bits;

    /* the original passes info_buf with whatever it contains (no 'VBE2' request) */
    dosx_tb_put(info_buf, VBE_INFO_SIZE);
    memset(&r, 0, sizeof(r));
    r.x.ax = VBE_GET_INFO;
    r.x.es = dosx_tb_seg();
    r.x.di = dosx_tb_off();
    dosx_int(0x10, &r);
    dosx_tb_get(info_buf, VBE_INFO_SIZE);
    if ((uint)(r.x.ax - VBE_OK) != 0)
        return (i16)(r.x.ax - VBE_OK);
    if (info_buf[0] != 'V')
        return 1;

    memset(&r, 0, sizeof(r));
    r.x.ax = VBE_GET_MODE_INFO;
    r.x.cx = (uint)vesa_mode;
    r.x.es = dosx_tb_seg();
    r.x.di = dosx_tb_off();
    dosx_int(0x10, &r);
    dosx_tb_get(info_buf, VBE_INFO_SIZE);
    if ((uint)(r.x.ax - VBE_OK) != 0)
        return (i16)(r.x.ax - VBE_OK);

    memset(&r, 0, sizeof(r));
    r.x.ax = VBE_SET_MODE;
    r.x.bx = (uint)vesa_mode;
    dosx_int(0x10, &r);                 /* result ignored, as in the original */

    s_win_granularity = info->win_granularity;
    gran = s_win_granularity;
    if (gran == 0)
        gran = 4;
    bits = 0;
    do {
        bits++;
        gran >>= 1;
    } while (gran != 0);
    s_gran_shift = (byte)(bits - 1);
    s_bank_step = 64u >> s_gran_shift;
    s_gran_mask = s_win_granularity - 1;
    s_cur_bank = 0;
    call_win_func(0);
    return 0;
}

/* Store one decoded pixel into the 64 KB window, switching banks on overflow. */
#define SVGA_PUT(value)                         \
    do {                                        \
        vram[(uint)ofs] = (value);  /* 16-bit */ \
        ofs++;                                  \
        written++;                              \
        if ((uint)(ofs >> 16) & 1) {            \
            vesa_next_bank();                   \
            ofs = 0;                            \
        }                                       \
    } while (0)

/* 3063:000c  Show an 8-bit PCX of width 640/800/1024 full screen in a VESA mode.
 * Returns 0 = ok, 1 = no file, 2 = not PCX, 3 = not 8 bit, 4 = palette error,
 * 5 = unsupported width, 6 = VESA mode not available. (The file is left open on errors,
 * as in the original.) */
i16 pcx_show_svga(const char *filename)
{
    byte info_buf[256];
    byte *vram = VGA_MEM;
    byte rgb[3];
    FILE *fp;
    i16 xmin, ymin;
    int lo;
    i16 width, height;
    int mode, i, c;
    ulong ofs;                  /* offset within the current bank (bit 16 = overflow) */
    long written, total;
    byte b, value;

    fp = res_fopen((char *)filename);
    if (fp == NULL)
        return 1;
    if (fgetc(fp) != PCX_SIGNATURE)
        return 2;
    fgetc(fp);                  /* version */
    fgetc(fp);                  /* encoding */
    if (fgetc(fp) != 8)
        return 3;
    lo = fgetc(fp);
    xmin = lo + (fgetc(fp) << 8);
    lo = fgetc(fp);
    ymin = lo + (fgetc(fp) << 8);
    lo = fgetc(fp);
    width = lo + (fgetc(fp) << 8) - xmin + 1;
    lo = fgetc(fp);
    height = lo + (fgetc(fp) << 8) - ymin + 1;
    fseek(fp, 0x35L, SEEK_CUR);
    fgetc(fp);                  /* number of planes (not checked) */
    fseek(fp, 0x3EL, SEEK_CUR);

    switch (width) {
    case 640:  mode = VBE_MODE_640x480;  break;
    case 800:  mode = VBE_MODE_800x600;  break;
    case 1024: mode = VBE_MODE_1024x768; break;
    default:   return 5;
    }
    if (vesa_init_mode(mode, info_buf) != 0)
        return 6;

    for (i = 0; i < 256; i++)
        vga_set_palette_entry((uchar)i, 0, 0, 0);

    ofs = 0;
    written = 0;
    total = (long)((ulong)(uint)width * (uint)height);
    while (total > written) {
        b = (byte)fgetc(fp);
        if (b <= 0xC0) {        /* (0xC0 itself is taken as a literal, original quirk) */
            SVGA_PUT(b);
        } else {
            value = (byte)fgetc(fp);
            for (b &= 0x3F; b != 0; b--)
                SVGA_PUT(value);
        }
    }

    if (fgetc(fp) != PCX_PALETTE_MARK)
        return 4;
    for (i = 0; i < 256; i++) {
        for (c = 0; c < 3; c++)
            rgb[c] = (byte)(fgetc(fp) / 4);
        vga_set_palette_entry((uchar)i, rgb[0], rgb[1], rgb[2]);
    }
    fclose(fp);
    /* original: ftell() after fclose(), which fails in Borland's RTL and yields -1L */
    g_res_saved_pos = -1L;
    return 0;
}
