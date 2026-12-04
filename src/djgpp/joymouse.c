/*
 * joymouse.c - joysticks (segment 2e39) and mouse (2e5d).
 * Sticks 0/1: analog game-port joysticks A/B (port 201h, timed axis read, self-calibrating
 * centre). Sticks 2+: digital joysticks on a parallel port (one select line per stick).
 * The mouse functions are present in the original but never called.
 */
#include "slicks.h"

#define GAMEPORT            0x201
#define GAMEPORT_TIMEOUT    15000u  /* polling loops before giving up */
#define JOY_RANGE           100     /* axis values are -100..100 */
#define BIOS_LPT_TABLE      0x406   /* 0000:0408 = LPT1 base (index 1) */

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

/* Axis position relative to the calibrated centre, -100..100 with dead zone. */
static i16 joy_scale_axis(i16 value, i16 center, i16 dead_zone)
{
    i16 pos = (i16)((100L * (long)(i16)(value - center)) / (long)center);

    if (pos < -JOY_RANGE)
        pos = -JOY_RANGE;
    if (pos > JOY_RANGE)
        pos = JOY_RANGE;
    if (-dead_zone < pos && pos < dead_zone)
        pos = 0;
    return pos;
}

/* 2e39:0004 - read joystick 'stick' into g_joy_x/g_joy_y/g_joy_buttons[stick]. */
void joystick_read(char stick)
{
    i16 n = stick;      /* index (sign-extended like the original) */

    if (n >= 2) {
        /* digital joystick on the parallel port */
        i16 lpt = (signed char)g_lpt_joy_port;
        u16 port;
        u16 status;

        /* sic: the select pattern is written to I/O port <LPT number> (1..3, the DMA
         * controller), not to the LPT data port */
        outp(lpt, (uchar)~(1 << (n - 2)));
        port = *(volatile u16 *)REAL_PTR(0, BIOS_LPT_TABLE + lpt * 2);
        inp(port);
        status = (inp(port + 1) & 0xf8) ^ 0x78;

        g_joy_buttons[n] = (status & 0x08) ? 1 : 0;
        if (status & 0x10)
            g_joy_x[n] = JOY_RANGE;
        else if (status & 0x20)
            g_joy_x[n] = -JOY_RANGE;
        else
            g_joy_x[n] = 0;
        if (status & 0x40)
            g_joy_y[n] = -JOY_RANGE;
        else if (status & 0x80)
            g_joy_y[n] = JOY_RANGE;
        else
            g_joy_y[n] = 0;
    } else {
        /* analog game port: fire the one-shots, time how long each axis bit stays set */
        u16 count = 0;
        char pending = 2;
        uchar x_mask = 1, y_mask = 2;
        i16 x_time = 0, y_time = 0;
        uchar status;

        if (n != 0) {
            x_mask <<= 2;
            y_mask <<= 2;
        }
        outp(GAMEPORT, 0xff);
        do {
            status = inp(GAMEPORT);
            if (!(x_mask & status) && x_time == 0) {
                x_time = count;
                pending--;
            }
            if (!(y_mask & status) && y_time == 0) {
                y_time = count;
                pending--;
            }
            count++;
            if (count > GAMEPORT_TIMEOUT) {
                pending = 0;
                x_time = 0;
                g_joy_center_x[n] = 0;
            }
        } while (pending > 0);

        /* buttons are active low; both sticks' buttons are always stored in [0]/[1] */
        g_joy_buttons[0] = (byte)(0x0f ^ ((int)(signed char)status >> 4));
        g_joy_buttons[1] = (byte)(0x03 ^ ((int)(signed char)status >> 6));

        /* first successful read = centre position */
        if (g_joy_center_x[n] <= 0 && x_time != 0) {
            g_joy_center_x[n] = x_time;
            g_joy_center_y[n] = y_time;
        }
        if (g_joy_center_x[n] <= 0) {
            g_joy_x[n] = 0;
            g_joy_y[n] = 0;
            g_joy_buttons[n] = 0;
        } else {
            g_joy_x[n] = (char)joy_scale_axis(x_time, g_joy_center_x[n],
                                                  g_joy_dead_zone[n]);
            g_joy_y[n] = (char)joy_scale_axis(y_time, g_joy_center_y[n],
                                                  g_joy_dead_zone[n]);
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
 * (port: the other registers are 0 - a protected-mode caller's registers cannot be passed
 * through to the real-mode driver). Unused in the original. */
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
