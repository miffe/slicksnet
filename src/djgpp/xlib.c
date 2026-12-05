/* xlib.c - XLIB Mode X library as used by Slicks 'N' Slide, DJGPP C version.
 *
 * C reimplementation of the asm files in src/watcom/xlib (the game's customised XLIB 06:
 * segments 25ee xmain, 2579 xrect, 25b9 xpbitmap, 25b0 xpbmbhnd, 256c xpbmregn,
 * 25e1 xplanes, 25e8 xpoint, and the non-XLIB helper 2f7a vgaretr).
 *
 * Based on XLIB (public domain) by Themie Gouthas et al.; rectangle code after
 * M. Abrash (DDJ); x_shift_rect by Matthew MacKenzie; triple buffering by
 * Tore Jahn Bastiansen. See notes/xlib.md (src/watcom and src/djgpp).
 *
 * 16-bit semantics kept on purpose:
 *  - all video memory offsets are u16 and wrap at 64 KB like DI/SI did
 *    (every VRAM access goes through vram[(u16)offs]);
 *  - products like y * ScrnLogicalByteWidth keep only the low 16 bits (MUL -> AX);
 *  - signed/unsigned compares and SAR/SHR follow the asm instruction by instruction;
 *  - row counters are bytes (height 0 = 256 rows), LOOP column counters are
 *    16-bit (width 0 = 65536 columns) where the asm used LOOP.
 * Every VGA port write sequence is the same as in the asm.
 */
#include "slicks.h"

/* VGA registers (xlib.inc) */
#define AC_INDEX        0x3c0   /* Attribute controller index register */
#define MISC_OUTPUT     0x3c2   /* Miscellaneous Output register */
#define SC_INDEX        0x3c4   /* Sequence Controller Index */
#define GC_INDEX        0x3ce   /* Graphics controller Index */
#define CRTC_INDEX      0x3d4   /* CRT Controller Index */
#define INPUT_STATUS_0  0x3da   /* Input status 0 register */

#define MAP_MASK        0x02    /* index in SC of Map Mask register */
#define READ_MAP        0x04    /* index in GC of the Read Map register */
#define BIT_MASK        0x08    /* index in GC of Bit Mask register */

#define OVERFLOW        0x07    /* CRTC overflow register index */
#define MAX_SCAN_LINE   0x09    /* CRTC maximum scan line register index */
#define ADDR_HIGH       0x0c    /* Index of Start Address High reg in CRTC */
#define ADDR_LOW        0x0d    /*                       Low */
#define CRTC_OFFSET     0x13    /* CRTC offset register index */
#define LINE_COMPARE    0x18    /* CRTC line compare reg. index (bits 0-7 of split screen scan line) */

#define AC_MODE_CONTROL 0x10    /* Index of Mode Control register in AC */
#define PEL_PANNING     0x13    /* Pel panning register index in AC */

#define PATTERN_BUFFER  0xfffc  /* offset in screen memory of pattern buffer */

#define X_TRUE          1
#define X_FALSE         0
#define X_OK            0
#define X_ERROR         1

#define LAST_X_MODE     13

/* The game hard-codes segment 0A000h everywhere except clear_vram / x_set_mode */
#define VRAM()          ((volatile byte *)VGA_MEM)

/* ---- data (original DS offsets) ---------------------------------------------------------- */

#define W(v) (byte)((v) & 0xff), (byte)(((v) >> 8) & 0xff)

/* Mode X CRTC register tweaks for various resolutions (DS:1b44). Layout as in the asm:
 * dot clock byte, CRTC pair count byte, count index/data words, width word, height word. */
static byte X256Y200[] = {
    0xe3, 8,
    W(0x5f00), W(0x3f01), W(0x4202), W(0x9f03), W(0x4c04), W(0x0005), W(0x0014), W(0xe317),
    W(256), W(200)
};
static byte X256Y240[] = {
    0xe3, 16,
    W(0x5f00), W(0x3f01), W(0x4202), W(0x9f03), W(0x4c04), W(0x0005), W(0x0d06), W(0x3e07),
    W(0x4109), W(0xea10), W(0xac11), W(0xdf12), W(0x0014), W(0xe715), W(0x0616), W(0xe317),
    W(256), W(240)
};
static byte X320Y200[] = {
    0x00, 2,                                    /* (dot clock 0e3h commented out in XLIB) */
    W(0x0014), W(0xe317),
    W(320), W(200)
};
static byte X320Y240[] = {
    0xe3, 10,
    W(0x0d06), W(0x3e07), W(0x4109), W(0xea10), W(0xac11), W(0xdf12), W(0x0014), W(0xe715),
    W(0x0616), W(0xe317),
    W(320), W(240)
};
static byte X360Y200[] = {
    0xe7, 8,
    W(0x6b00), W(0x5901), W(0x5a02), W(0x8e03), W(0x5e04), W(0x8a05), W(0x0014), W(0xe317),
    W(360), W(200)
};
static byte X360Y240[] = {
    0xe7, 17,
    W(0x6b00), W(0x5901), W(0x5a02), W(0x8e03), W(0x5e04), W(0x8a05), W(0x0d06), W(0x3e07),
    W(0x4109), W(0xea10), W(0xac11), W(0xdf12), W(0x2d13), W(0x0014), W(0xe715), W(0x0616),
    W(0xe317),
    W(360), W(240)
};
static byte X376Y282[] = {
    0xe7, 18,
    W(0x6e00), W(0x5d01), W(0x5e02), W(0x9103), W(0x6204), W(0x8f05), W(0x6206), W(0xf007),
    W(0x6109), W(0x310f), W(0x3710), W(0x8911), W(0x3312), W(0x2f13), W(0x0014), W(0x3c15),
    W(0x5c16), W(0xe317),
    W(376), W(282)
};
/* NOTE (original XLIB bug, kept): the register count says 8 but 9 pairs follow, so
 * x_set_mode would read 0e317h as the width. Not in g_x_mode_tables (unused). */
static byte X256Y400[] __attribute__((unused)) = {
    0xe3, 8,
    W(0x5f00), W(0x3f01), W(0x4202), W(0x9f03), W(0x4c04), W(0x0005), W(0x4009), W(0x0014),
    W(0xe317),
    W(256), W(400)
};
static byte X256Y480[] __attribute__((unused)) = {
    0xe3, 16,
    W(0x5f00), W(0x3f01), W(0x4202), W(0x9f03), W(0x4c04), W(0x0005), W(0x0d06), W(0x3e07),
    W(0x4009), W(0xea10), W(0xac11), W(0xdf12), W(0x0014), W(0xe715), W(0x0616), W(0xe317),
    W(256), W(480)
};
static byte X320Y400[] = {
    0xe3, 3,
    W(0x4009), W(0x0014), W(0xe317),
    W(320), W(400)
};
static byte X320Y480[] = {
    0xe3, 10,
    W(0x0d06), W(0x3e07), W(0x4009), W(0xea10), W(0xac11), W(0xdf12), W(0x0014), W(0xe715),
    W(0x0616), W(0xe317),
    W(320), W(480)
};
static byte X360Y400[] = {
    0xe7, 9,
    W(0x6b00), W(0x5901), W(0x5a02), W(0x8e03), W(0x5e04), W(0x8a05), W(0x4009), W(0x0014),
    W(0xe317),
    W(360), W(400)
};
static byte X360Y480[] = {
    0xe7, 17,
    W(0x6b00), W(0x5901), W(0x5a02), W(0x8e03), W(0x5e04), W(0x8a05), W(0x0d06), W(0x3e07),
    W(0x4009), W(0xea10), W(0xac11), W(0xdf12), W(0x2d13), W(0x0014), W(0xe715), W(0x0616),
    W(0xe317),
    W(360), W(480)
};
static byte X360Y360[] = {
    0xe7, 15,
    W(0x6b00), W(0x5901), W(0x5a02), W(0x8e03), W(0x5e04), W(0x8a05), W(0x4009), W(0x8810),
    W(0x8511), W(0x6712), W(0x2d13), W(0x0014), W(0x6d15), W(0xba16), W(0xe317),
    W(360), W(360)
};
static byte X376Y308[] = {
    0xe7, 18,
    W(0x6e00), W(0x5d01), W(0x5e02), W(0x9103), W(0x6204), W(0x8f05), W(0x6206), W(0x0f07),
    W(0x4009), W(0x310f), W(0x3710), W(0x8911), W(0x3312), W(0x2f13), W(0x0014), W(0x3c15),
    W(0x5c16), W(0xe317),
    W(376), W(308)
};
static byte X376Y564[] = {
    0xe7, 18,
    W(0x6e00), W(0x5d01), W(0x5e02), W(0x9103), W(0x6204), W(0x8f05), W(0x6206), W(0xf007),
    W(0x6009), W(0x310f), W(0x3710), W(0x8911), W(0x3312), W(0x2f13), W(0x0014), W(0x3c15),
    W(0x5c16), W(0xe317),
    W(376), W(564)
};

/* DS:1d28 Mode X tweak table (ModeTable) */
byte *g_x_mode_tables[14] = {
    X320Y200,   /* 0 */
    X320Y240,   /* 1 */
    X360Y200,   /* 2 */
    X360Y240,   /* 3 */
    X376Y282,   /* 4 */
    X320Y400,   /* 5 */
    X320Y480,   /* 6 */
    X360Y400,   /* 7 */
    X360Y480,   /* 8 */
    X360Y360,   /* 9 */
    X376Y308,   /* 10 */
    X376Y564,   /* 11 */
    X256Y200,   /* 12 */
    X256Y240    /* 13 */
};

/* Parameter block (DS:1d44..1d94), cleared by x_set_mode (see x_clear_params) */
i16  g_x_curr_mode;             /* DS:1d44 CurrXMode */
byte g_x_in_graphics;           /* DS:1d46 InGraphics */
i16  g_x_phys_byte_width;       /* DS:1d47 ScrnPhysicalByteWidth */
i16  g_x_phys_pixel_width;      /* DS:1d49 ScrnPhysicalPixelWidth */
i16  g_x_phys_height;           /* DS:1d4b ScrnPhysicalHeight */
byte g_x_error;                 /* DS:1d4d ErrorValue */
byte g_x_split_active;          /* DS:1d4e SplitScrnActive */
i16  g_x_doublebuffer_active;   /* DS:1d4f DoubleBufferActive */
i16  g_x_triplebuffer_active;   /* DS:1d51 TrippleBufferActive */
i16  g_x_split_scanline;        /* DS:1d53 SplitScrnScanLine */
i16  g_x_split_visible_height;  /* DS:1d55 SplitScrnVisibleHeight */
static u16 x_split_scrn_offs;   /* DS:1d57 SplitScrnOffs (always 0) */
uint g_x_page0_offs;            /* DS:1d59 Page0_Offs */
uint g_x_page1_offs;            /* DS:1d5b Page1_Offs */
uint g_x_page2_offs;            /* DS:1d5d Page2_Offs */
uint g_x_nonvisual_offs;        /* DS:1d5f NonVisual_Offs */
uint g_x_logical_byte_width;    /* DS:1d61 ScrnLogicalByteWidth */
uint g_x_logical_pixel_width;   /* DS:1d63 ScrnLogicalPixelWidth */
uint g_x_logical_height;        /* DS:1d65 ScrnLogicalHeight */
i16  g_x_max_scroll_x;          /* DS:1d67 MaxScrollX */
i16  g_x_max_scroll_y;          /* DS:1d69 MaxScrollY */
i16  g_x_visible_page_idx;      /* DS:1d6b VisiblePageIdx */
uint g_x_visible_page_offs;     /* DS:1d6d VisiblePageOffs  \ PageAddrTable */
uint g_x_hidden_page_offs;      /* DS:1d6f HiddenPageOffs    | */
uint g_x_waiting_page_offs;     /* DS:1d71 WaitingPageOffs  / */
i16  g_x_top_clip;              /* DS:1d73 TopClip */
i16  g_x_bottom_clip;           /* DS:1d75 BottomClip */
i16  g_x_left_clip;             /* DS:1d77 LeftClip (bytes) */
i16  g_x_right_clip;            /* DS:1d79 RightClip (bytes, inclusive) */
i16  g_x_phys_start_byte_x;     /* DS:1d7b PhysicalStartByteX */
i16  g_x_phys_start_pixel_x;    /* DS:1d7d PhysicalStartPixelX */
i16  g_x_phys_start_y;          /* DS:1d7f PhysicalStartY */
volatile i16 g_x_vsync_handler_active;  /* DS:1d81 VsyncHandlerActive */
static u16 x_mouse_refresh_flag;        /* DS:1d83 MouseRefreshFlag */
static u32 x_mouse_vsync_handler;       /* DS:1d85 MouseVsyncHandler (far ptr) */
volatile i16 g_x_vsync_flip_pending;    /* DS:1d89 StartAddressFlag */
volatile uint g_x_vsync_start_lo;       /* DS:1d8b WaitingStartLow */
volatile uint g_x_vsync_start_hi;       /* DS:1d8d WaitingStartHigh */
volatile uint g_x_vsync_pel_pan;        /* DS:1d8f WaitingPelPan */
static u16 x_vsync_palette_start;       /* DS:1d91 VsyncPaletteStart */
static u16 x_vsync_palette_count;       /* DS:1d93 VsyncPaletteCount */

uint g_x_screen_seg = 0xa000;           /* DS:1d95 _SCREEN_SEG */
/* Pelpan values for 0,1,2,3 pixel panning to the left, respectively */
byte g_x_pel_pan_table[4] = { 0x00, 0x02, 0x04, 0x06 };    /* DS:1d97 PelPanMask */
byte g_x_double_scan;                   /* DS:1d9b DoubleScanFlag */

/* Not XLIB: game variables only used here */
byte g_x_text_video_mode = 3;           /* DS:22a0 video mode restored by x_text_mode */
byte g_x_mouse_x_scale = 1;             /* DS:22c5 2 if the reset mouse x is > 240 */

/* Plane masks for clipping left and right edges of rectangle (DS:1b3c, xrect) */
static const byte LeftClipPlaneMask[4]  = { 0x0f, 0x0e, 0x0c, 0x08 };
static const byte RightClipPlaneMask[4] = { 0x0f, 0x01, 0x03, 0x07 };

/* ---- helpers ------------------------------------------------------------------------------ */

/* wait for the vertical retrace leading edge (WaitVsyncStart macro) */
static inline void wait_vsync_start(void)
{
    while (inportb(INPUT_STATUS_0) & 0x08)
        ;
    while (!(inportb(INPUT_STATUS_0) & 0x08))
        ;
}

/* wait for the vertical retrace trailing edge (WaitVsyncEnd macro) */
static inline void wait_vsync_end(void)
{
    while (!(inportb(INPUT_STATUS_0) & 0x08))
        ;
    while (inportb(INPUT_STATUS_0) & 0x08)
        ;
}

/* 8-bit ROL/ROR of the plane mask; returns the carry (the bit rotated out) */
static inline int rol8(byte *m)
{
    int c = *m >> 7;
    *m = (byte)((*m << 1) | c);
    return c;
}
static inline int ror8(byte *m)
{
    int c = *m & 1;
    *m = (byte)((*m >> 1) | (c << 7));
    return c;
}

/* REP STOSW on the whole 64 KB of the screen segment with all planes enabled */
static void clear_screen_seg(void)
{
    memset(REAL_PTR(g_x_screen_seg, 0), 0, 0x10000);
}

/* x_set_mode's "rep stosb" over the 51h-byte parameter block PARAMS (DS:1d44..1d94) */
static void x_clear_params(void)
{
    g_x_curr_mode = 0;
    g_x_in_graphics = 0;
    g_x_phys_byte_width = 0;
    g_x_phys_pixel_width = 0;
    g_x_phys_height = 0;
    g_x_error = 0;
    g_x_split_active = 0;
    g_x_doublebuffer_active = 0;
    g_x_triplebuffer_active = 0;
    g_x_split_scanline = 0;
    g_x_split_visible_height = 0;
    x_split_scrn_offs = 0;
    g_x_page0_offs = 0;
    g_x_page1_offs = 0;
    g_x_page2_offs = 0;
    g_x_nonvisual_offs = 0;
    g_x_logical_byte_width = 0;
    g_x_logical_pixel_width = 0;
    g_x_logical_height = 0;
    g_x_max_scroll_x = 0;
    g_x_max_scroll_y = 0;
    g_x_visible_page_idx = 0;
    g_x_visible_page_offs = 0;
    g_x_hidden_page_offs = 0;
    g_x_waiting_page_offs = 0;
    g_x_top_clip = 0;
    g_x_bottom_clip = 0;
    g_x_left_clip = 0;
    g_x_right_clip = 0;
    g_x_phys_start_byte_x = 0;
    g_x_phys_start_pixel_x = 0;
    g_x_phys_start_y = 0;
    g_x_vsync_handler_active = 0;
    x_mouse_refresh_flag = 0;
    x_mouse_vsync_handler = 0;
    g_x_vsync_flip_pending = 0;
    g_x_vsync_start_lo = 0;
    g_x_vsync_start_hi = 0;
    g_x_vsync_pel_pan = 0;
    x_vsync_palette_start = 0;
    x_vsync_palette_count = 0;
}

/* INT 33h with register arguments; returns the output registers */
static void mouse_int(__dpmi_regs *r)
{
    dosx_int(0x33, r);
}

/* ======================================================================================== */
/* xmain (segment 25ee)                                                                      */
/* ======================================================================================== */

/* 25ee:0000  SetLogicalScrWidth. The original took CX = required logical width and
 * BX = physical pixel width in registers. */
void x_set_logical_width_internal(i16 width, i16 phys_width)
{
    u16 ax, bw;

    outportb(CRTC_INDEX, CRTC_OFFSET);
    ax = (u16)width;
    if (width < g_x_phys_pixel_width)       /* jge: signed */
        ax = (u16)phys_width;               /* no - set logical width = physical */
    ax >>= 3;
    outportb(CRTC_INDEX + 1, (byte)ax);

    /* The EXACT logical pixel width may not have been possible since it should be
     * divisible by 8. Round down to the closest possible width. */
    ax <<= 1;
    bw = ax;
    g_x_logical_byte_width = ax;
    g_x_right_clip = (i16)(ax - 1);                         /* inclusive */
    g_x_max_scroll_x = (i16)((u16)(ax - g_x_phys_byte_width) << 2);
    g_x_logical_pixel_width = (u16)(bw << 2);

    /* calculate no. non split screen rows in video ram */
    ax = (u16)(0xffffu / bw);
    g_x_logical_height = ax;
    g_x_bottom_clip = (i16)ax;
    g_x_max_scroll_y = (i16)(ax - g_x_phys_height);

    /* calculate initial NonVisual */
    g_x_nonvisual_offs = (u16)(g_x_logical_byte_width * (u16)g_x_phys_height);
    g_x_top_clip = 0;
    g_x_left_clip = 0;
}

/* 25ee:0062  clear_vram: clear all video ram (all planes) after the end of a vertical
 * retrace. (0FFFFh words with 16-bit DI wrap = the whole 64 KB.) */
void x_clear_vram_vsync(void)
{
    outportw(SC_INDEX, 0x0f02);         /* enable writes to all four planes */
    wait_vsync_end();
    clear_screen_seg();
}

/* 25ee:0087  Mode X graphics mode set with a virtual screen logical width.
 * Also resets the mouse driver (game addition, see notes). */
void x_set_mode(i16 mode, i16 width)
{
    __dpmi_regs r;
    const byte *p;
    u16 n;

    x_clear_params();
    if (mode > LAST_X_MODE) {           /* signed (jle) */
        g_x_in_graphics = X_FALSE;
        return;                         /* (AX = -1) */
    }
    g_x_curr_mode = mode;
    g_x_in_graphics = X_TRUE;
    g_x_double_scan = (mode <= 3) ? X_TRUE : X_FALSE;

    x_clear_vram_vsync();

    memset(&r, 0, sizeof r);            /* let the BIOS set standard 256-color mode */
    r.x.ax = 0x13;
    dosx_int(0x10, &r);

    memset(&r, 0, sizeof r);            /* reset mouse driver */
    r.x.ax = 0;
    mouse_int(&r);
    r.x.ax &= r.x.bx;                   /* AX = -1 if installed, BX = buttons */
    g_mouse_buttons = (char)r.h.al;
    if (r.x.ax != 0) {
        memset(&r, 0, sizeof r);        /* get cursor position */
        r.x.ax = 3;
        mouse_int(&r);
        g_x_mouse_x_scale = ((i16)r.x.cx <= 0xf0) ? 1 : 2;
    }

    outportw(SC_INDEX, 0x0604);         /* disable chain4 mode */
    outportw(SC_INDEX, 0x0100);         /* synchronous reset while setting Misc Output */

    p = g_x_mode_tables[mode];
    if (*p != 0) {
        outportb(MISC_OUTPUT, *p);      /* select the dot clock and Horiz scanning rate */
        wait_vsync_start();             /* (game addition) */
    }
    p++;
    outportw(SC_INDEX, 0x0300);         /* undo reset (restart sequencer) */

    /* reprogram the CRT Controller: remove write protect on various CRTC registers */
    outportb(CRTC_INDEX, 0x11);
    outportb(CRTC_INDEX + 1, inportb(CRTC_INDEX + 1) & 0x7f);
    n = *p++;
    do {                                /* LOOP with CX = count (0 = 65536) */
        outportw(CRTC_INDEX, (u16)(p[0] | (p[1] << 8)));
        p += 2;
    } while (--n);

    outportw(SC_INDEX, 0x0f02);         /* enable writes to all four planes */
    clear_screen_seg();                 /* 8000h words */

    /* Set physical screen dimensions */
    g_x_phys_pixel_width = (i16)(p[0] | (p[1] << 8));
    g_x_split_scanline = g_x_phys_pixel_width;      /* (sic, XLIB) */
    g_x_phys_byte_width = (i16)((u16)g_x_phys_pixel_width >> 2);
    g_x_phys_height = (i16)(p[2] | (p[3] << 8));

    /* Mode X is set, now set the required logical page width. */
    x_set_logical_width_internal(width, g_x_phys_pixel_width);

    memset(&r, 0, sizeof r);            /* mouse vertical range 0..height */
    r.x.ax = 8;
    r.x.cx = 0;
    r.x.dx = (u16)g_x_phys_height;
    mouse_int(&r);
    memset(&r, 0, sizeof r);            /* mouse horizontal range 0..width */
    r.x.ax = 9;
    r.x.cx = 0;
    r.x.dx = (u16)g_x_phys_pixel_width;
    mouse_int(&r);
}

/* 25ee:0185  Enable read/write access to a plane using general memory access methods */
void x_select_default_plane(byte plane)
{
    plane &= 3;
    outportw(SC_INDEX, (u16)(((1 << plane) << 8) | MAP_MASK));     /* write plane */
    outportw(GC_INDEX, (u16)((plane << 8) | READ_MAP));            /* read plane */
}

/* CRTC start address + pel panning (StartAddrEntry, shared tail of x_page_flip and
 * x_set_splitscreen). addr = start address, pan_x = x & 3 selects the pel pan value. */
static void x_set_start_addr_entry(u16 addr, u16 pan_x)
{
    u16 bx = (u16)(((addr & 0xff) << 8) | ADDR_LOW);
    u16 cx = (u16)((addr & 0xff00) | ADDR_HIGH);
    u16 si = (u16)((g_x_pel_pan_table[pan_x & 3] << 8) | (PEL_PANNING + 0x20));

    if (g_x_vsync_handler_active == X_TRUE) {
        while (g_x_vsync_flip_pending != 0)
            ;
        disable();
        g_x_vsync_start_lo = bx;
        g_x_vsync_start_hi = cx;
        g_x_vsync_pel_pan = si;
        g_x_vsync_flip_pending = 1;
        enable();
    } else {
        while (inportb(INPUT_STATUS_0) & 0x01)  /* wait for display enable */
            ;
        disable();
        outportw(CRTC_INDEX, bx);           /* start address low */
        outportw(CRTC_INDEX, cx);           /* start address high */
        enable();
        /* Now wait for vertical sync, so the other page will be invisible when
         * we start drawing to it. */
        while (!(inportb(INPUT_STATUS_0) & 0x08))
            ;
        disable();
        outportb(AC_INDEX, (byte)si);       /* pel pan reg (bit 5 prevents blanking) */
        outportb(AC_INDEX, (byte)(si >> 8));
        enable();
    }
    g_x_error = X_OK;
}

/* Split screen start scan line (already doubled for double scanned modes) at the start
 * of a vertical retrace (SetLineCompare macro). */
static void x_set_line_compare(u16 line)
{
    byte v;

    wait_vsync_start();
    disable();
    outportw(CRTC_INDEX, (u16)(((line & 0xff) << 8) | LINE_COMPARE));  /* bits 7-0 */
    outportb(CRTC_INDEX, OVERFLOW);         /* bit 4 of overflow = bit 8 of the line */
    v = inportb(CRTC_INDEX + 1);
    outportb(CRTC_INDEX + 1, (byte)((v & ~0x10) | (((line >> 8) & 1) << 4)));
    outportb(CRTC_INDEX, MAX_SCAN_LINE);    /* bit 6 of max scan line = bit 9 */
    v = inportb(CRTC_INDEX + 1);
    outportb(CRTC_INDEX + 1, (byte)((v & ~0x40) | (((line >> 8) & 2) << 5)));
    enable();
}

/* 25ee:01a1  Set Mode X split screen starting row. The split screen starts at
 * A000:0000; Page0_Offs is moved after it. */
void x_set_splitscreen(i16 line)
{
    u16 ax, bw, lh;
    byte ac;

    if (g_x_doublebuffer_active != 0 || g_x_split_active != 0) {
        g_x_error = X_ERROR;
        return;
    }
    /* split screen pel panning suppression */
    inportb(INPUT_STATUS_0);                /* reset the AC index/data toggle */
    outportb(AC_INDEX, AC_MODE_CONTROL + 0x20);
    ac = inportb(AC_INDEX + 1) | 0x20;
    outportb(AC_INDEX, ac);

    /* NOTE (original XLIB bug, kept): AX holds the AC mode control value here, not 0.
     * Its high byte was the caller's AH; here it is 0. */
    g_x_phys_start_byte_x = ac;
    g_x_phys_start_pixel_x = ac;
    g_x_phys_start_y = ac;
    g_x_split_active = X_TRUE;
    /* (the "negative line -> 0" check never triggers: its flags come from "dec dx") */
    ax = (u16)line;
    g_x_split_scanline = (i16)ax;
    if (g_x_double_scan)
        ax = (u16)((ax << 1) - 1);
    x_set_line_compare(ax);

    g_x_split_visible_height = (i16)(g_x_phys_height - g_x_split_scanline);
    bw = g_x_logical_byte_width;
    ax = (u16)((u16)g_x_split_visible_height * bw);
    g_x_page0_offs = ax;
    g_x_page1_offs = ax;
    g_x_page2_offs = ax;

    /* calculate no. non split screen rows in video ram */
    lh = (u16)((u16)(0xffffu - ax) / bw);
    g_x_logical_height = lh;
    if ((i16)lh > g_x_bottom_clip)          /* adjust clip rectangle if necessary */
        g_x_bottom_clip = (i16)lh;
    g_x_max_scroll_y = (i16)(lh - g_x_split_scanline);

    x_set_start_addr_entry(ax, 0);          /* top left corner of the virtual screen */
}

/* 25ee:026c  Page flip: swap visible/hidden pages (rotate with triple buffering) and set
 * the start address / pel panning for (x,y) in the new visible page. Without double/triple
 * buffering it sets the start address in page 0 (former x_set_start_addr). */
void x_page_flip(uint x, i16 y)
{
    u16 ax = (u16)(g_x_logical_byte_width * (u16)y);
    u16 t;

    if (g_x_doublebuffer_active == X_TRUE) {
        t = g_x_visible_page_offs;
        g_x_visible_page_offs = g_x_hidden_page_offs;
        g_x_hidden_page_offs = t;
        g_x_visible_page_idx ^= 1;
    } else if (g_x_triplebuffer_active != X_TRUE) {
        ax += g_x_page0_offs;
        goto add_column;
    } else {
        t = g_x_visible_page_offs;
        g_x_visible_page_offs = g_x_hidden_page_offs;
        g_x_hidden_page_offs = g_x_waiting_page_offs;
        g_x_waiting_page_offs = t;
        t = (u16)(g_x_visible_page_idx + 1);
        if (t == 3)
            t = 0;
        g_x_visible_page_idx = (i16)t;
    }
    g_x_phys_start_pixel_x = (i16)x;
    g_x_phys_start_y = y;
    ax += g_x_visible_page_offs;
add_column:
    g_x_phys_start_byte_x = (i16)(x >> 2);
    ax += (u16)(x >> 2);
    x_set_start_addr_entry(ax, x);
}

/* 25ee:035d  Hide the split screen (start line = last physical line). Modes > 4 refused. */
void x_hide_splitscreen(void)
{
    u16 bx;

    if (g_x_split_active != X_TRUE || g_x_curr_mode > 4) {
        g_x_error = X_ERROR;
        return;
    }
    bx = (u16)g_x_phys_height;
    g_x_max_scroll_y = (i16)(g_x_logical_height - bx);
    g_x_split_visible_height = 0;
    if (g_x_double_scan)
        bx = (u16)((bx << 1) - 1);
    x_set_line_compare(bx);
    g_x_error = X_OK;
}

/* 25ee:03d3  Restore the split screen start line set by x_set_splitscreen */
void x_show_splitscreen(void)
{
    u16 bx;

    if (g_x_split_active != X_TRUE || g_x_curr_mode > 4) {
        g_x_error = X_ERROR;
        return;
    }
    bx = (u16)g_x_split_scanline;
    g_x_max_scroll_y = (i16)(g_x_logical_height - bx);
    g_x_split_visible_height = (i16)(g_x_phys_height - bx);
    if (g_x_double_scan)
        bx = (u16)((bx << 1) - 1);
    x_set_line_compare(bx);
    g_x_error = X_OK;
}

/* 25ee:044c  Move the split screen start line (between the initial line and the bottom) */
void x_adjust_splitscreen(i16 line)
{
    u16 bx;

    if (g_x_split_active != X_TRUE || g_x_curr_mode > 4) {
        g_x_error = X_ERROR;
        return;
    }
    bx = (u16)line;
    if ((i16)(bx - (u16)g_x_split_scanline) >= 0) {     /* js: sign of the difference */
        g_x_max_scroll_y = (i16)(g_x_logical_height - bx);
        g_x_split_visible_height = (i16)(g_x_phys_height - bx);
        if (g_x_double_scan)
            bx = (u16)((bx << 1) - 1);
        x_set_line_compare(bx);
    }
    g_x_error = X_OK;
}

/* common tail of x_set_doublebuffer / x_set_triplebuffer. max = maximum page height. */
static u16 x_set_multibuffer_height(u16 max, uint page_height)
{
    u16 ax = max;

    if ((i16)(ax - page_height) >= 0)       /* js: sign of the difference */
        ax = page_height;
    g_x_logical_height = ax;
    if ((i16)ax > g_x_bottom_clip)          /* adjust clip rectangle if necessary */
        g_x_bottom_clip = (i16)ax;
    return ax;
}

/* 25ee:04ca  Enable double buffering on the non split screen area.
 * (XLIB "returned" DX of the multiply; callers ignore it.) */
void x_set_doublebuffer(uint page_height)
{
    u16 h, size;

    if (g_x_doublebuffer_active != 0) {
        g_x_error = X_ERROR;
        return;
    }
    g_x_visible_page_idx = 0;
    h = x_set_multibuffer_height((u16)(g_x_logical_height >> 1), page_height);
    size = (u16)(h * g_x_logical_byte_width);
    g_x_visible_page_offs = g_x_page0_offs;
    g_x_page1_offs = (u16)(size + g_x_page0_offs);
    g_x_hidden_page_offs = g_x_page1_offs;
    g_x_nonvisual_offs = (u16)(g_x_page1_offs + size);
    g_x_doublebuffer_active = X_TRUE;
    g_x_max_scroll_y = (i16)(h - g_x_phys_height + g_x_split_visible_height);
    g_x_error = X_OK;
}

/* 25ee:0532  Enable triple buffering on the non split screen area */
void x_set_triplebuffer(uint page_height)
{
    u16 h, size;

    if (g_x_doublebuffer_active != 0 || g_x_triplebuffer_active != 0) {
        g_x_error = X_ERROR;
        return;
    }
    g_x_visible_page_idx = 0;
    /* idiv of DX:AX = 0:ScrnLogicalHeight by 3 = unsigned division */
    h = x_set_multibuffer_height((u16)(g_x_logical_height / 3), page_height);
    size = (u16)(h * g_x_logical_byte_width);
    g_x_visible_page_offs = g_x_page0_offs;
    g_x_page1_offs = (u16)(size + g_x_page0_offs);
    g_x_hidden_page_offs = g_x_page1_offs;
    g_x_page2_offs = (u16)(g_x_page1_offs + size);
    g_x_waiting_page_offs = g_x_page2_offs;
    g_x_nonvisual_offs = (u16)(g_x_page2_offs + size);
    g_x_triplebuffer_active = X_TRUE;
    g_x_max_scroll_y = (i16)(h - g_x_phys_height + g_x_split_visible_height);
    g_x_error = X_OK;
}

/* 25ee:05ae  Set the clipping rectangle (left/right in bytes) */
void x_set_cliprect(i16 left, i16 top, i16 right, i16 bottom)
{
    i16 t;

    if ((i16)(right - left) < 0) {          /* jns: sign of the difference */
        t = left; left = right; right = t;
    }
    g_x_left_clip = left;
    g_x_right_clip = right;
    if ((i16)(bottom - top) < 0) {
        t = top; top = bottom; bottom = t;
    }
    g_x_top_clip = top;
    g_x_bottom_clip = bottom;
}

/* 25ee:05d7  Return to text mode (the mode saved in g_x_text_video_mode) */
void x_text_mode(void)
{
    __dpmi_regs r;

    x_clear_vram_vsync();
    memset(&r, 0, sizeof r);
    r.x.ax = g_x_text_video_mode;
    dosx_int(0x10, &r);
}

/* 25ee:05e5  Wait for the leading edge of the vertical retrace */
void x_wait_vsync(void)
{
    wait_vsync_start();
}

/* ======================================================================================== */
/* xrect (segment 2579)                                                                      */
/* ======================================================================================== */

/* Clip test shared by the clipped rectangle routines. Compares against the ORIGINAL
 * start coordinates even after one of them was clipped, as the asm does.
 * Returns 0 if the rectangle is completely clipped. */
static int x_clip_rect(i16 *x0, i16 *y0, i16 *x1, i16 *y1)
{
    i16 sx = *x0, sy = *y0, ex = *x1, ey = *y1;
    i16 lo, hi;

    lo = g_x_top_clip;
    hi = g_x_bottom_clip;
    if (lo > sy) {
        if (lo > ey)
            return 0;
        *y0 = lo;
    }
    if (hi <= ey) {
        if (hi < sy)
            return 0;
        *y1 = hi;
    }
    lo = (i16)((u16)g_x_left_clip << 2);
    hi = (i16)((u16)(g_x_right_clip + 1) << 2);    /* (RightClip is inclusive) */
    if (lo > sx) {
        if (lo > ex)
            return 0;
        *x0 = lo;
    }
    if (hi <= ex) {
        if (hi < sx)
            return 0;
        *x1 = hi;
    }
    return 1;
}

/* Width computation of the Abrash rectangle routines: returns 0 for zero/negative width,
 * else 1 with *addrs = # of addresses across - 1 and the edge masks combined if needed. */
static int x_rect_masks(i16 x0, i16 x1, i16 *addrs, byte *lmask, byte *rmask)
{
    i16 cx;

    *lmask = LeftClipPlaneMask[x0 & 3];
    *rmask = RightClipPlaneMask[x1 & 3];
    if (x1 <= x0)
        return 0;
    cx = (i16)((i16)((i16)(x1 - 1) - (i16)(x0 & ~3)) >> 2);
    if (cx == 0)
        *lmask &= *rmask;                   /* only one address: combine the masks */
    *addrs = cx;
    return 1;
}

/* 2579:0004  Solid rectangle fill, clipped to the clip rectangle (x1/y1 exclusive) */
void x_rect_fill_clipped(i16 x0, i16 y0, i16 x1, i16 y1, byte color, uint page_offs)
{
    if (!x_clip_rect(&x0, &y0, &x1, &y1))
        return;                             /* (AX = 1) */
    x_rect_fill(x0, y0, x1, y1, color, page_offs);
}

/* 2579:0061  Solid rectangle fill (no clipping). Fills up to but not including the
 * column at x1 and the row at y1. */
void x_rect_fill(i16 x0, i16 y0, i16 x1, i16 y1, byte color, uint page_offs)
{
    volatile byte *vram = VRAM();
    u16 di, next, rows, n;
    i16 addrs;
    byte lmask, rmask;

    di = (u16)(g_x_logical_byte_width * (u16)y0);
    di = (u16)(di + (u16)(x0 >> 2) + page_offs);
    outportb(SC_INDEX, MAP_MASK);
    if (!x_rect_masks(x0, x1, &addrs, &lmask, &rmask))
        return;
    if (y1 <= y0)
        return;                             /* skip if 0 or negative height */
    rows = (u16)(y1 - y0);
    next = (u16)(g_x_logical_byte_width - (u16)addrs - 1);
    do {
        outportb(SC_INDEX + 1, lmask);      /* left edge */
        vram[di++] = color;
        n = (u16)(addrs - 1);
        if ((i16)n >= 0) {
            if (n != 0) {
                outportb(SC_INDEX + 1, 0x0f);   /* middle: 4 pixels at a time */
                do
                    vram[di++] = color;
                while (--n);
            }
            outportb(SC_INDEX + 1, rmask);  /* right edge */
            vram[di++] = color;
        }
        di += next;
    } while (--rows);
}

/* 2579:00e4  4x4 pattern rectangle fill, clipped */
void x_rect_pattern_clipped(i16 x0, i16 y0, i16 x1, i16 y1, const byte *pattern, uint page_offs)
{
    if (!x_clip_rect(&x0, &y0, &x1, &y1))
        return;                             /* (AX = 1) */
    x_rect_pattern(x0, y0, x1, y1, pattern, page_offs);
}

/* 2579:0148  4x4 pattern rectangle fill. The pattern is copied to off-screen memory at
 * PATTERN_BUFFER and drawn through the latches (bit mask 0). No clipping. */
void x_rect_pattern(i16 x0, i16 y0, i16 x1, i16 y1, const byte *pattern, uint page_offs)
{
    volatile byte *vram = VRAM();
    u16 di, si, next, rows, n;
    i16 addrs;
    int i;
    byte lmask, rmask, latch;

    /* copy pattern to display memory buffer */
    outportb(SC_INDEX, MAP_MASK);
    for (i = 0; i < 4; i++) {
        outportb(SC_INDEX + 1, 1);
        vram[PATTERN_BUFFER + i] = *pattern++;
        outportb(SC_INDEX + 1, 2);
        vram[PATTERN_BUFFER + i] = *pattern++;
        outportb(SC_INDEX + 1, 4);
        vram[PATTERN_BUFFER + i] = *pattern++;
        outportb(SC_INDEX + 1, 8);
        vram[PATTERN_BUFFER + i] = *pattern++;
    }
    outportw(GC_INDEX, 0x0000 + BIT_MASK);  /* all bits from the latches */

    si = (u16)(PATTERN_BUFFER + (y0 & 3));
    di = (u16)(g_x_logical_byte_width * (u16)y0);
    di = (u16)(di + (u16)(x0 >> 2) + page_offs);
    if (x_rect_masks(x0, x1, &addrs, &lmask, &rmask) && y1 > y0) {
        rows = (u16)(y1 - y0);
        next = (u16)(g_x_logical_byte_width - (u16)addrs - 1);
        do {
            latch = vram[si];               /* load this scan line's pattern */
            (void)latch;
            si++;
            if (si == 0)                    /* wrap back to the start of the pattern */
                si -= 4;
            outportb(SC_INDEX + 1, lmask);  /* left edge (value written doesn't matter) */
            vram[di++] = lmask;
            n = (u16)(addrs - 1);
            if ((i16)n >= 0) {
                if (n != 0) {
                    outportb(SC_INDEX + 1, 0x0f);
                    do
                        vram[di++] = 0x0f;
                    while (--n);
                }
                outportb(SC_INDEX + 1, rmask);
                vram[di++] = rmask;
            }
            di += next;
        } while (--rows);
    }
    outportb(GC_INDEX + 1, 0xff);           /* restore the bit mask (GC index = Bit Mask) */
}

/* 2579:0218  Video memory to video memory rectangle copy through the latches. Left edge
 * of source and destination must be equal modulo 4. Widths are in pixels. The SC index
 * must already point to the Map Mask (as in the original). */
void x_cp_vid_rect(i16 src_x0, i16 src_y0, i16 src_x1, i16 src_y1, i16 dest_x, i16 dest_y,
                   i16 src_width, i16 dest_width, uint src_page_offs, uint dest_page_offs)
{
    volatile byte *vram = VRAM();
    u16 di, si, srcnext, destnext, rows, n;
    i16 addrs;
    byte lmask, rmask;

    outportw(GC_INDEX, 0x0000 + BIT_MASK);  /* all bits from the latches */
    di = (u16)((u16)((u16)dest_width >> 2) * (u16)dest_y);     /* shr */
    di = (u16)(di + (u16)(dest_x >> 2) + dest_page_offs);
    si = (u16)((u16)(src_width >> 2) * (u16)src_y0);           /* sar */
    si = (u16)(si + (u16)(src_x0 >> 2) + src_page_offs);
    if (x_rect_masks(src_x0, src_x1, &addrs, &lmask, &rmask) && src_y1 > src_y0) {
        rows = (u16)(src_y1 - src_y0);
        destnext = (u16)((u16)(dest_width >> 2) - (u16)addrs - 1);
        srcnext = (u16)((u16)(src_width >> 2) - (u16)addrs - 1);
        do {
            outportb(SC_INDEX + 1, lmask);
            vram[di++] = vram[si++];        /* pixels go through the latches */
            n = (u16)(addrs - 1);
            if ((i16)n >= 0) {
                if (n != 0) {
                    outportb(SC_INDEX + 1, 0x0f);
                    do
                        vram[di++] = vram[si++];
                    while (--n);
                }
                outportb(SC_INDEX + 1, rmask);
                vram[di++] = vram[si++];
            }
            si += srcnext;
            di += destnext;
        } while (--rows);
    }
    outportb(GC_INDEX + 1, 0xff);           /* restore the bit mask */
}

/* 2579:02dc  Copy a rectangle with x rounded to bytes; source and destination may overlap.
 * ORIGINAL BUG, reproduced: the game's build reads DestLeft from SrcLeft's slot, DestTop
 * from SrcTop's slot and ScreenOffs from SrcRight's slot, so it copies the rectangle onto
 * itself at offset src_right. Never called by the game. */
void x_shift_rect(i16 src_left, i16 src_top, i16 src_right, i16 src_bottom,
                  i16 dest_left, i16 dest_top, uint screen_offs)
{
    volatile byte *vram = VRAM();
    u16 si, di, bx, ax, cx, dx;
    i16 width, lines, dir = 1;
    byte w;

    (void)dest_left; (void)dest_top; (void)screen_offs;
    dest_left = src_left;                   /* (sic, see above) */
    dest_top = src_top;
    screen_offs = (u16)src_right;

    /* find values for width & x motion */
    si = (u16)(src_left >> 2);
    di = (u16)(dest_left >> 2);
    bx = (u16)((i16)(src_right + 3) >> 2);
    bx = (u16)(bx - si);
    ax = bx;                                /* width - 1 */
    bx++;
    width = (i16)bx;
    if ((i16)si < (i16)di) {                /* moving right: copy from right to left */
        si += ax;
        di += ax;
        bx = (u16)-bx;
        dir = -1;
    }
    /* find values for height & y motion */
    cx = g_x_logical_byte_width;
    ax = (u16)src_top;
    dx = (u16)dest_top;
    if ((i16)ax < (i16)dx) {                /* moving down: copy from bottom to top */
        ax = (u16)src_bottom;
        dx = (u16)(dx + ax - (u16)src_top);
        cx = (u16)-cx;
    }
    si += (u16)(ax * g_x_logical_byte_width);
    di += (u16)(dx * g_x_logical_byte_width);
    cx -= bx;
    si += screen_offs;
    di += screen_offs;

    outportw(SC_INDEX, 0x0f02);             /* map mask: all four planes */
    outportw(GC_INDEX, BIT_MASK);           /* bit mask: data from the latches */

    w = (byte)width;                        /* width in bytes should fit in 8 bits */
    lines = (i16)(src_bottom - src_top);    /* height - 1 */
    do {
        byte c;
        for (c = w; c != 0; c--) {          /* rep movsb, 4 pixels at a time */
            vram[di] = vram[si];
            si += (u16)dir;
            di += (u16)dir;
        }
        si += cx;
        di += cx;
    } while (--lines >= 0);                 /* 0 still means one more to go */

    outportb(GC_INDEX + 1, 0xff);           /* bit mask: data from the CPU */
}

/* ======================================================================================== */
/* planar bitmaps (segments 256c, 25b0, 25b9)                                                */
/* ======================================================================================== */

/* x_put_pbm body from the label UnFlipped (also used by x_flip_pbm with mirror == 0).
 * bm points after the 2-byte header. */
static void x_put_pbm_unflipped(volatile byte *vram, u16 di, uint x, byte w, byte h,
                                const byte *bm)
{
    u16 lineinc = (u16)(g_x_logical_byte_width - w);
    byte mask = (byte)(0x11 << (x & 3));
    int plane;

    outportb(SC_INDEX, MAP_MASK);
    for (plane = 4; plane != 0; plane--) {
        u16 d = di;
        byte rows = h;
        outportb(SC_INDEX + 1, mask);
        do {
            byte c;
            for (c = w; c != 0; c--)        /* rep movsw / rep movsb */
                vram[d++] = *bm++;
            d += lineinc;
        } while (--rows);
        di += (u16)rol8(&mask);             /* if wrapped increment dest address */
    }
}

/* 25b9:0084  Masked put of a planar bitmap: zero bytes leave the screen unchanged */
void x_put_masked_pbm(uint x, i16 y, const byte *bitmap, uint page_offs)
{
    volatile byte *vram = VRAM();
    u16 di = (u16)(page_offs + (u16)(g_x_logical_byte_width * (u16)y) + (x >> 2));
    byte w = bitmap[0], h = bitmap[1];
    const byte *bm = bitmap + 2;
    u16 lineinc = (u16)(g_x_logical_byte_width - w);
    byte mask = (byte)(0x11 << (x & 3));
    int plane;

    outportb(SC_INDEX, MAP_MASK);
    for (plane = 4; plane != 0; plane--) {
        u16 d = di;
        byte rows = h;
        outportb(SC_INDEX + 1, mask);
        do {
            u16 c = w;                      /* LOOP: CX (width 0 = 65536) */
            do {
                byte v = *bm++;
                if (v != 0)
                    vram[d] = v;
                d++;
            } while (--c);
            d += lineinc;
        } while (--rows);
        di += (u16)rol8(&mask);
    }
}

/* 25b9:00fa  Put a planar bitmap (no clipping) */
void x_put_pbm(uint x, i16 y, const byte *bitmap, uint page_offs)
{
    u16 di = (u16)(page_offs + (u16)(g_x_logical_byte_width * (u16)y) + (x >> 2));

    x_put_pbm_unflipped(VRAM(), di, x, bitmap[0], bitmap[1], bitmap + 2);
}

/* 25b9:0170  Put a planar bitmap, mirrored left to right if mirror != 0.
 * The flipped column step (-3 per byte) is XLIB's own code, kept. */
void x_flip_pbm(uint x, i16 y, const byte *bitmap, i16 mirror, uint page_offs)
{
    volatile byte *vram = VRAM();
    u16 di = (u16)(page_offs + (u16)(g_x_logical_byte_width * (u16)y) + (x >> 2));
    byte w = bitmap[0], h = bitmap[1];
    const byte *bm = bitmap + 2;
    u16 lineinc;
    byte mask;
    int plane;

    if (mirror == 0) {
        x_put_pbm_unflipped(vram, di, x, w, h, bm);
        return;
    }
    lineinc = (u16)(g_x_logical_byte_width + w);
    mask = (byte)(0x11 << (x & 3));
    outportb(SC_INDEX, MAP_MASK);
    for (plane = 4; plane != 0; plane--) {
        u16 d = di;
        byte rows = h;
        outportb(SC_INDEX + 1, mask);
        do {
            u16 c = w;                      /* LOOP: CX (width 0 = 65536) */
            do {
                vram[d] = *bm++;
                d -= 3;                     /* dec di / sub di,2 */
            } while (--c);
            d += lineinc;
        } while (--rows);
        di -= (u16)ror8(&mask);             /* sbb di,0 */
    }
}

/* 25b9:01ed  Read a planar bitmap from video ram. width is in PIXELS: stores
 * (width+3)/4 as the byte width and appends one byte (4 - width%4) % 4 after the planes. */
void x_get_pbm(uint x, i16 y, i16 width, byte height, byte *bitmap, uint page_offs)
{
    volatile byte *vram = VRAM();
    byte pad = (byte)((4 - (width & 3)) & 3);
    u16 wb = (u16)((u16)(width + 3) >> 2);
    byte w = (byte)wb;
    u16 si = (u16)(page_offs + (u16)(g_x_logical_byte_width * (u16)y) + (x >> 2));
    u16 lineinc;
    byte mask = (byte)(0x11 << (x & 3));
    byte plane_no = (byte)(x & 3);
    int plane;

    *bitmap++ = w;
    *bitmap++ = height;
    lineinc = (u16)(g_x_logical_byte_width - w);
    outportb(GC_INDEX, READ_MAP);
    for (plane = 4; plane != 0; plane--) {
        u16 s = si;
        byte rows = height;
        outportb(GC_INDEX + 1, plane_no);
        do {
            byte c;
            for (c = w; c != 0; c--)
                *bitmap++ = vram[s++];
            s += lineinc;
        } while (--rows);
        plane_no = (byte)((plane_no + 1) & 3);  /* next plane to read from */
        si += (u16)rol8(&mask);
    }
    *bitmap = pad;                          /* append the pad byte */
}

/* 25b0:0006  Masked put that only overwrites background pixels: a non zero bitmap pixel is
 * written only if the screen pixel there is <= max_bg_color (unsigned).
 * Suspected original bug, kept: the plane MASK (11h<<n) is written to the GC Read Map
 * register, which only uses bits 0-1, so the read plane is mask & 3. */
void x_put_masked_pbm_behind(uint x, i16 y, const byte *bitmap, byte max_bg_color, uint page_offs)
{
    volatile byte *vram = VRAM();
    u16 di = (u16)(page_offs + (u16)(g_x_logical_byte_width * (u16)y) + (x >> 2));
    byte w = bitmap[0], h = bitmap[1];
    const byte *bm = bitmap + 2;
    u16 lineinc = (u16)(g_x_logical_byte_width - w);
    byte mask = (byte)(0x11 << (x & 3));
    int plane;

    outportb(GC_INDEX, READ_MAP);
    outportb(SC_INDEX, MAP_MASK);
    for (plane = 4; plane != 0; plane--) {
        u16 d = di;
        byte rows = h;
        outportb(SC_INDEX + 1, mask);       /* write plane */
        outportb(GC_INDEX + 1, mask);       /* read "plane" (sic) */
        do {
            u16 c = w;                      /* LOOP: CX (width 0 = 65536) */
            do {
                byte v = *bm++;
                if (v != 0 && vram[d] <= max_bg_color)
                    vram[d] = v;
                d++;
            } while (--c);
            d += lineinc;
        } while (--rows);
        di += (u16)rol8(&mask);
    }
}

/* 256c:0000  Put a region of a planar bitmap: bitmap rows ry..ry+rh-1 and byte columns
 * rx/4..rx/4+(rw+3)/4-1, drawn at (x + rx/4*4, y + ry). Game addition.
 * The source offset is a 16-bit offset (SI) relative to the bitmap, as in the original. */
void x_put_pbm_region(uint x, i16 y, uint rx, i16 ry, i16 rw, byte rh, const byte *bitmap,
                      uint page_offs)
{
    volatile byte *vram = VRAM();
    u16 rxb = (u16)(rx >> 2);
    u16 rwb = (u16)((u16)(rw + 3) >> 2);
    u16 di, si, lineinc, srcinc, skiptop, skipbottom;
    byte w, h, cols, mask;
    int plane;

    /* (the original also computes ry * ScrnLogicalByteWidth and discards it) */
    di = (u16)((u16)(y + ry) * g_x_logical_byte_width);
    di = (u16)(page_offs + di + (x >> 2) + rxb);
    w = bitmap[0];
    h = bitmap[1];
    si = 2;
    skiptop = (u16)(w * (u16)ry);                   /* rows to skip at the top */
    skipbottom = (u16)((byte)(h - rh) * w);         /* rows to skip at the bottom */
    lineinc = (u16)(g_x_logical_byte_width - rwb);  /* screen line increment */
    srcinc = (u16)(w - rwb - rxb);                  /* source tail of each row */
    cols = (byte)rwb;
    mask = (byte)(0x11 << (x & 3));
    outportb(SC_INDEX, MAP_MASK);
    si += skiptop;
    for (plane = 4; plane != 0; plane--) {
        u16 d = di;
        byte rows = rh;
        outportb(SC_INDEX + 1, mask);
        do {
            byte c;
            si += rxb;                      /* skip columns left of the region */
            for (c = cols; c != 0; c--)
                vram[d++] = bitmap[si++];
            d += lineinc;
            si += srcinc;
        } while (--rows);
        si += skipbottom;                   /* on to the next plane's region */
        di += (u16)rol8(&mask);
    }
}

/* ======================================================================================== */
/* pixels (segments 25e1, 25e8)                                                              */
/* ======================================================================================== */

static inline u16 x_pix_offs(uint x, i16 y, uint page_offs)
{
    return (u16)((u16)(g_x_logical_byte_width * (u16)y) + (x >> 2) + page_offs);
}

/* 25e1:000a  Select the write plane of pixel column x */
void x_set_write_plane(byte x)
{
    outportw(SC_INDEX, (u16)(((1 << (x & 3)) << 8) | MAP_MASK));
}

/* 25e1:001e  Write a pixel without selecting the plane */
void x_put_pix_noplane(uint x, i16 y, byte color, uint page_offs)
{
    VRAM()[x_pix_offs(x, y, page_offs)] = color;
}

/* 25e1:003f  Select the read plane of pixel column x */
void x_set_read_plane(byte x)
{
    outportw(GC_INDEX, (u16)(((x & 3) << 8) | READ_MAP));
}

/* 25e1:0050  Read a pixel without selecting the plane */
byte x_get_pix_noplane(uint x, i16 y, uint page_offs)
{
    return VRAM()[x_pix_offs(x, y, page_offs)];
}

/* 25e8:0002  Draw a pixel */
void x_put_pix(uint x, i16 y, byte color, uint page_offs)
{
    u16 offs = x_pix_offs(x, y, page_offs);

    outportw(SC_INDEX, (u16)(((1 << (x & 3)) << 8) | MAP_MASK));
    VRAM()[offs] = color;
}

/* 25e8:0032  Read a pixel */
byte x_get_pix(uint x, i16 y, uint page_offs)
{
    u16 offs = x_pix_offs(x, y, page_offs);

    outportw(GC_INDEX, (u16)(((x & 3) << 8) | READ_MAP));
    return VRAM()[offs];
}

/* ======================================================================================== */
/* vgaretr (segment 2f7a, not XLIB)                                                          */
/* ======================================================================================== */

/* 2f7a:0008  Wait while the vertical retrace is active (returns at its trailing edge, or at
 * once if no retrace is in progress). */
void vga_wait_retrace_end(void)
{
    while ((inportb(INPUT_STATUS_0) & 0x08) == 0x08)
        ;
}
