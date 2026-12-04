/* joymouse.h - joysticks (segment 2e39) and mouse (2e5d). */
#ifndef JOYMOUSE_H
#define JOYMOUSE_H

/* globals owned by joymouse.c (DS offset in original) */
extern byte g_joystick_device[4]; /* DS:0584 */
extern byte g_lpt_joy_port; /* DS:2252 LPT number (1..3) for parallel-port joysticks */
extern int g_joy_center_x[2]; /* DS:2253 0 = not calibrated */
extern int g_joy_dead_zone[2]; /* DS:2257 */
extern byte g_mouse_cursor_shown; /* DS:2284 */
extern int g_mouse_cursor_w; /* DS:2289 */
extern int g_mouse_cursor_h; /* DS:228b */
extern char g_mouse_buttons; /* DS:22c4 -2 = not yet detected */
extern int g_joy_center_y[2]; /* DS:6f5e */
extern char g_joy_x[6]; /* DS:6f62 -100..100 per stick (0/1 game port, 2+ LPT) */
extern char g_joy_y[6]; /* DS:6f68 */
extern byte g_joy_buttons[6]; /* DS:6f6e */
extern int g_mouse_bg_x; /* DS:6f76 */
extern int g_mouse_bg_y; /* DS:6f78 */
extern byte *g_mouse_bg; /* DS:6f7a saved background under the cursor */
extern byte *g_mouse_cursor_img; /* DS:6f7e */

/* functions (original address) */
void joystick_read(char stick); /* 2e39:0004 */
int mouse_detect(void); /* 2e39:0244 */
void mouse_get_state(int *x, int *y, int *left, int *right, int *middle); /* 2e5d:000e (unused) */
void mouse_int33(int func); /* 2e5d:0049 (unused) */
void mouse_set_cursor(byte * img); /* 2e5d:0053 (unused) */

#endif
