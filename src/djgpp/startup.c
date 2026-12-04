/*
 * startup.c - replacement for the Borland startup/exit tables (_INIT_/_EXIT_).
 *
 * The original registered these routines with "#pragma startup/exit" (table at DS:27a0..2806).
 * Borland ran startup routines before main() in ascending priority, and exit routines after
 * atexit() handlers in descending priority:
 *
 *   startup  65  2f77:0001  init_country_info
 *            89  2f7c:0006  xms_init                (xms.c)
 *            90  2793:1bf4  snd_load_blaster_cfg    (sound.c)
 *           100  2793:14c2  sb_init                 (sound.c)
 *           100  2e5d:012e  default mouse cursor    (here)
 *           150  2793:1d07  empty routine (just RETF)
 *   exit    100  2793:1293  snd_shutdown            (sound.c)
 *           100  2e14:01e3  keyboard handler removal (kbd.c registers it itself on install)
 *           100  2f8e:0004  XMS image store release  (here)
 *            80  2a80:00fa  timer restore           (timer.c registers it itself on change)
 *            65  2e9f:0003  restore_bios_state      (here)
 *
 * Watcom has no #pragma startup/exit, so main() calls game_startup() first.
 */
#include "slicks.h"

/* DS:227c: default mouse cursor, a planar bitmap of one 4-pixel column x 1 line */
static byte default_mouse_cursor[8] = { 1, 1, 0xFF, 0, 0, 0, 0, 0 };

/* 2f77:0001 - DOS country information (INT 21h AX=3800h): date order, date separator and
 * country code, used by the TOP10 date display and the order information. */
void init_country_info(void)
{
    uchar info[0x34];
    union REGS r;
    struct SREGS s;

    segread(&s);
    r.x.ax = 0x3800;
    s.ds = FP_SEG((void __far *)info);
    r.x.dx = FP_OFF((void __far *)info);
    intdosx(&r, &r, &s);
    if (r.x.cflag)          /* the original tested ZF after INT 21h; failure leaves defaults */
        return;
    g_22bd = info[0x00];    /* date format: 0 = USA (m-d-y), 1 = Europe (d-m-y), 2 = Japan */
    g_22bc = info[0x0B];    /* date separator */
    g_22be = r.x.bx;        /* country code (358 = Finland enables the Finnish order info) */
    if (g_22bd > 1)
        g_22bd = 0;
}

/* 2e9f:0003 - exit: clear the BIOS keyboard toggle flags and go back to the startup video
 * mode (g_x_text_video_mode, text mode 3) if the current mode differs. */
void restore_bios_state(void)
{
    uchar __far *kbflags = (uchar __far *)MK_FP(0x40, 0x17);
    union REGS r;

    *kbflags &= 0xF0;
    r.h.ah = 0x0F;
    int86(0x10, &r, &r);
    if (r.h.al != g_x_text_video_mode) {
        r.x.ax = g_x_text_video_mode;
        int86(0x10, &r, &r);
    }
}

/* 2f8e:0004 - exit: release the XMS block of the image store if any slot was used. */
static void xms_image_store_exit(void)
{
    if (g_xms_slot_count != 0)
        xms_free(g_xms_store_handle);
}

/* atexit() calls its handlers with the Watcom register convention; wrap the cdecl routines. */
static void __watcall exit_snd_shutdown(void) { snd_shutdown(); }
static void __watcall exit_xms_image_store(void) { xms_image_store_exit(); }
static void __watcall exit_restore_bios_state(void) { restore_bios_state(); }

void game_startup(void)
{
    init_country_info();                        /* 65 */
    xms_init();                                 /* 89 */
    snd_load_blaster_cfg();                     /* 90 */
    sb_init();                                  /* 100 */
    mouse_set_cursor(default_mouse_cursor);     /* 100 (2e5d:012e) */

    /* atexit() runs handlers last-registered-first: register in reverse of the exit order */
    atexit(exit_restore_bios_state);            /* 65, runs last */
    atexit(exit_xms_image_store);               /* 100 */
    atexit(exit_snd_shutdown);                  /* 100, runs first */
}
