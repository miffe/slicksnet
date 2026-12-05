/* kbd.h - keyboard: INT 9 handler, key polling (segment 2e14). */
#ifndef KBD_H
#define KBD_H

/* globals owned by kbd.c (DS offset in original) */
extern PlatIsr g_old_int9; /* DS:223a previous INT 9 vector (.installed = 0: own handler not installed) */
extern u32 g_kbd_repeat_ticks; /* DS:2244 (was g_2244/g_2246) BIOS tick of last key repeat */
extern uchar g_kbd_repeating; /* DS:2248 (was g_2248) key already reported once */
extern volatile i16 g_last_scancode; /* DS:22a2 last raw scancode, bit 7 = release; 0x80 = none */
/* DS:22a4: far pointer to the BIOS tick counter 0040:006C. In the port the address depends on
 * the emulated BIOS data area (plat_bios_data), so it is a macro. */
#define g_bios_ticks ((volatile u32 *)BIOS_PTR(0x6c))  /* port: reads don't poll - loops on it need plat_idle() */

/* functions (original address) */
char kbd_get_key(uchar repeat_ticks); /* 2e14:000c */
i16 kbd_wait_key(i16 timeout); /* 2e14:0086 */
void kbd_install_handler(void); /* 2e14:0215 */

#endif
