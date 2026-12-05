/*
 * joymouse.c - joysticks (segment 2e39) and mouse (2e5d).
 * Sticks 0/1: analog game-port joysticks A/B (originally port 201h, timed axis read,
 * self-calibrating centre). Sticks 2+: digital joysticks on a parallel port (one select line per
 * stick). SDL port: all of them are SDL joysticks (plat_joy_read, same index).
 * The mouse functions are present in the original but never called.
 */
#include "slicks.h"

#define JOY_RANGE           100     /* axis values are -100..100 */
#define JOY_DIGITAL_THRESHOLD 50    /* port: LPT sticks are digital; SDL axis beyond this = pressed */
#define JOY_DUMMY_CENTER    50      /* port: "calibrated" marker stored in g_joy_center_x/y */

byte g_joystick_device[4];          /* DS:0584 input device per player (used by config) */
byte g_lpt_joy_port = 1;            /* DS:2252 LPT number (1..3) of the parallel joystick */
i16 g_joy_center_x[2];              /* DS:2253 centre calibration, 0 = not calibrated */
i16 g_joy_dead_zone[2] = { 5, 5 };  /* DS:2257 */
byte g_mouse_cursor_shown;          /* DS:2284 */
i16 g_mouse_cursor_w;               /* DS:2289 */
i16 g_mouse_cursor_h;               /* DS:228b (only the low byte is written) */
char g_mouse_buttons = -2;          /* DS:22c4 -2 = not yet detected */
i16 g_joy_center_y[2];              /* DS:6f5e */
char g_joy_x[6];                    /* DS:6f62 */
char g_joy_y[6];                    /* DS:6f68 */
byte g_joy_buttons[6];              /* DS:6f6e */
i16 g_mouse_bg_x;                   /* DS:6f76 */
i16 g_mouse_bg_y;                   /* DS:6f78 */
byte *g_mouse_bg;                   /* DS:6f7a */
byte *g_mouse_cursor_img;           /* DS:6f7e */

/* Port-only: axis value of an SDL joystick (-100..100) with the game's dead zone applied. */
static i16 joy_dead_zone(i16 pos, i16 dead_zone)
{
    if (-dead_zone < pos && pos < dead_zone)
        pos = 0;
    return pos;
}

/* Port-only: button bits of SDL joystick 'index' (0 if absent). */
static int joy_buttons(int index)
{
    int x, y, b;

    return plat_joy_read(index, &x, &y, &b) ? b : 0;
}

/* 2e39:0004 - read joystick 'stick' into g_joy_x/g_joy_y/g_joy_buttons[stick].
 *
 * SDL port: the hardware is replaced by plat_joy_read(): game-port sticks 0/1 -> SDL joysticks
 * 0/1, parallel-port sticks 2+ -> SDL joysticks 2+ (same index). The port-timing loop, the LPT
 * port access and the calibration timing are gone: an SDL stick is "calibrated" (centre != 0, a
 * dummy value) as soon as it is present, and reports 0/0/no buttons with centre 0 when it is
 * missing (what the original's timeout path did). Dead zone semantics are kept for the analog
 * sticks; the digital LPT sticks snap to +-100 beyond JOY_DIGITAL_THRESHOLD. */
void joystick_read(char stick)
{
    i16 n = stick;      /* index (sign-extended like the original) */
    int x, y, b;

    if (n >= 2) {
        /* digital joystick on the parallel port */
        if (!plat_joy_read(n, &x, &y, &b)) {
            x = 0;
            y = 0;
            b = 0;
        }
        g_joy_buttons[n] = (b & 1) ? 1 : 0;
        if (x >= JOY_DIGITAL_THRESHOLD)
            g_joy_x[n] = JOY_RANGE;
        else if (x <= -JOY_DIGITAL_THRESHOLD)
            g_joy_x[n] = -JOY_RANGE;
        else
            g_joy_x[n] = 0;
        if (y <= -JOY_DIGITAL_THRESHOLD)
            g_joy_y[n] = -JOY_RANGE;
        else if (y >= JOY_DIGITAL_THRESHOLD)
            g_joy_y[n] = JOY_RANGE;
        else
            g_joy_y[n] = 0;
    } else {
        /* analog game port */
        int present = plat_joy_read(n, &x, &y, &b);

        if (!present) {
            x = y = b = 0;
            g_joy_center_x[n] = 0;
        }

        /* buttons: both sticks' buttons are always stored in [0]/[1] ([0] = A in bits 0-1,
         * B in bits 2-3; [1] = B in bits 0-1), as read from the game port status byte */
        {
            int ba = (n == 0) ? b : joy_buttons(0);
            int bb = (n == 1) ? b : joy_buttons(1);

            g_joy_buttons[0] = (byte)((ba & 3) | ((bb & 3) << 2));
            g_joy_buttons[1] = (byte)(bb & 3);
        }

        /* first successful read = centre position (dummy value: SDL has no timing) */
        if (g_joy_center_x[n] <= 0 && present) {
            g_joy_center_x[n] = JOY_DUMMY_CENTER;
            g_joy_center_y[n] = JOY_DUMMY_CENTER;
        }
        if (g_joy_center_x[n] <= 0) {
            g_joy_x[n] = 0;
            g_joy_y[n] = 0;
            g_joy_buttons[n] = 0;
        } else {
            g_joy_x[n] = (char)joy_dead_zone((i16)x, g_joy_dead_zone[n]);
            g_joy_y[n] = (char)joy_dead_zone((i16)y, g_joy_dead_zone[n]);
        }
    }
}

/* 2e39:0244 - INT 33h reset: number of mouse buttons, 0 if no driver. */
i16 mouse_detect(void)
{
    union REGS r;

    r.x.ax = 0;
    int86(0x33, &r, &r);
    return r.x.ax & r.x.bx;
}

/* 2e5d:000e - mouse position and buttons (INT 33h fn 3). Unused in the original. */
void mouse_get_state(i16 *x, i16 *y, i16 *left, i16 *right, i16 *middle)
{
    union REGS r;

    r.x.ax = 3;
    int86(0x33, &r, &r);
    *x = r.x.cx;
    *y = r.x.dx;
    *left = r.x.bx & 1;
    *right = (r.x.bx >> 1) & 1;
    *middle = (r.x.bx >> 2) & 1;
}

/* 2e5d:0049 - raw INT 33h call with AX = func, other registers as left by the caller
 * (port: the other registers are 0). Unused in the original. */
void mouse_int33(i16 func)
{
    union REGS r;

    memset(&r, 0, sizeof(r));
    r.x.ax = (u16)func;
    int86(0x33, &r, &r);
}

/* 2e5d:0053 - set the mouse cursor image (planar PBM): restore the background under the old
 * cursor, size the background buffer for the new one, detect the mouse on first use.
 * Unused in the original. */
void mouse_set_cursor(byte *img)
{
    u16 row_bytes;

    if (g_mouse_cursor_shown)
        x_put_pbm(g_mouse_bg_x, g_mouse_bg_y, g_mouse_bg, g_x_visible_page_offs);
    g_mouse_cursor_shown = 0;

    /* width = 4*width_div4 minus the padding count stored after the 4 planes */
    row_bytes = (u16)(img[0] * 4);
    g_mouse_cursor_w = (i16)(row_bytes - img[(u16)(row_bytes * img[1] + 2)]);
    *(byte *)&g_mouse_cursor_h = img[1];
    g_mouse_cursor_img = img;

    if (g_mouse_bg != NULL) {
        free(g_mouse_bg);
        g_mouse_bg = NULL;
    }
    g_mouse_bg = malloc((u16)(img[0] * 4 * (byte)g_mouse_cursor_h + 4));   /* 16-bit size */
    if (g_mouse_buttons == -2)
        g_mouse_buttons = (char)mouse_detect();
    if (g_mouse_bg == NULL)
        fatal_error("OoM [mouse]");
}
