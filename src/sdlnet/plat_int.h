/*
 * plat_int.h - internal interface between the platform files (plat.c, plat_vga.c, plat_con.c).
 * Include order in plat*.c:  <SDL3/SDL.h>, system headers, then
 *     #define PLAT_IMPL
 *     #include "plat.h"
 *     #include "plat_int.h"
 */
#ifndef PLAT_INT_H
#define PLAT_INT_H

#include <SDL3/SDL.h>

/* ---- plat.c ---------------------------------------------------------------------------------------- */
extern SDL_Window *g_plat_window;           /* created by vga_init() */
extern int g_plat_debug;                    /* env SLICKS_DEBUG set: log unhandled ports etc. to stderr */
u64  plat_ticks_ns(void);                   /* ns since plat_init */
void plat_log(const char *fmt, ...);        /* stderr, only when g_plat_debug */

/* ---- plat_vga.c (VGA/SVGA/text emulation + presentation) ------------------------------------------- */
int  vga_init(void);                        /* create window/renderer; 0 = ok */
void vga_quit(void);
void vga_port_out(u16 port, u8 value);      /* ports 3C0h..3DFh */
u8   vga_port_in(u16 port);
/* called by plat_poll(): presents a frame when the emulated refresh (~70 Hz) says one is due */
void vga_poll(void);
void vga_present_now(void);                 /* force a present (e.g. while waiting at exit) */
void vga_toggle_fullscreen(void);
/* map a window pixel position to the current mode's pixel coordinates; 0 if outside */
int  vga_window_to_screen(float wx, float wy, int *x, int *y);
/* text-mode cursor, maintained by plat_con.c and drawn by plat_vga.c */
extern int g_con_cursor_x, g_con_cursor_y;  /* 0-based */
extern int g_con_cursor_start, g_con_cursor_end;   /* scanlines (INT 10h AH=01); start bit 5 = hidden */

/* ---- plat_con.c (text console) --------------------------------------------------------------------- */
void con_reset(void);                       /* text mode set: cursor home, attr 7 */
void con_set_cursor(int x, int y);          /* 0-based, INT 10h AH=02 */
/* has anything been written to the text screen since the last text-mode set? (exit handling) */
int  con_dirty(void);

#endif
