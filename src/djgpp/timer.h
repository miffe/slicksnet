/* timer.h - PIT / INT 8 timer (segment 2a80). */
#ifndef TIMER_H
#define TIMER_H

/* globals owned by timer.c (DS offset in original) */
extern i16 g_timer_hz; /* DS:2066 current timer rate in % of 18.2 Hz; 0 = BIOS handler */
extern DosxIsr g_old_int8; /* DS:69dc previous INT 8 vector */
extern volatile ulong g_timer_ticks; /* DS:69e0 game timer ticks (incremented by INT 8) */
extern volatile ulong g_timer_ticks2; /* DS:69e4 PIT count accumulator for BIOS chaining */
extern long g_pit_divisor; /* DS:69e8 */

/* functions (original address) */
i16 bios_ticks_elapsed(i16 min_ticks); /* 2a80:000f (unused in the original) */
void delay_ms(uint ms); /* 2a80:00bd */
void timer_set_rate(i16 rate); /* 2a80:0103 rate in % of 18.2 Hz (>=100 = own handler) */

#endif
