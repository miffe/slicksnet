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
 * C has no #pragma startup/exit, so main() calls game_startup() first.
 */
#include "slicks.h"

/* DS:227c: default mouse cursor, a planar bitmap of one 4-pixel column x 1 line */
static byte default_mouse_cursor[8] = { 1, 1, 0xFF, 0, 0, 0, 0, 0 };

/* 2f77:0001 - DOS country information (INT 21h AX=3800h): date order, date separator and
 * country code, used by the TOP10 date display and the order information.
 * SDL port: there is no DOS; the values DOS (DOSBox) reports for the default country 1 (USA) are
 * set: date order 0, separator '/', country code 1 (so the Finnish order info stays off). */
void init_country_info(void)
{
    g_22bd = 0;
    g_22bc = '/';
    g_22be = 1;
}

/* 2e9f:0003 - exit: clear the BIOS keyboard toggle flags and go back to the startup video
 * mode (g_x_text_video_mode, text mode 3) if the current mode differs. */
void restore_bios_state(void)
{
    uchar *kbflags = (uchar *)BIOS_PTR(0x17);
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

static void exit_snd_shutdown(void) { snd_shutdown(); }
static void exit_xms_image_store(void) { xms_image_store_exit(); }
static void exit_restore_bios_state(void) { restore_bios_state(); }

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
