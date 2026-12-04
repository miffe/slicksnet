/*
 * timer.c - PIT / INT 8 timer (segment 2a80).
 *
 * timer_set_rate(rate) speeds up the system timer to rate% of the BIOS 18.2 Hz
 * (PIT divisor = 65536*100/rate). The game's INT 8 handler counts ticks in g_timer_ticks
 * and accumulates the divisor in g_timer_ticks2 so the BIOS handler is still called at
 * 18.2 Hz (keeping the BIOS clock / tick counter 0040:006C correct).
 *
 * DJGPP port: protected-mode handler (dosx_isr_install with an IRET wrapper, no automatic
 * chaining); when a BIOS tick is due it calls the previous protected-mode handler (the DPMI
 * host reflects it to the real-mode BIOS INT 8, which updates 0040:006C, runs INT 1Ch and
 * sends the EOI), otherwise it sends the EOI itself - exactly the original's two paths.
 */
#include "slicks.h"

#define PIT_CTRL            0x43
#define PIT_CH0             0x40
#define PIT_CH0_MODE2_LOHI  0x34    /* channel 0, lobyte/hibyte, rate generator */
#define PIC1_CMD            0x20
#define PIC_EOI             0x20
#define BIOS_TICK_PERIOD    0x10000L    /* PIT counts per BIOS tick */
#define TIMER_MIN_RATE      100         /* below: BIOS rate with the BIOS handler */
#define BIOS_MS_PER_TICK    55

i16 g_timer_hz;                         /* DS:2066 current rate (%), 0 = BIOS handler */
DosxIsr g_old_int8;                     /* DS:69dc */
volatile ulong g_timer_ticks;           /* DS:69e0 */
volatile ulong g_timer_ticks2;          /* DS:69e4 PIT count accumulator */
long g_pit_divisor;                     /* DS:69e8 */

static ulong g_elapsed_mark;            /* DS:2068 last mark of bios_ticks_elapsed() */
static bool g_exit_registered;          /* port only: atexit() registration done */

static void timer_restore(void);

/* 2a80:0057 - INT 8 handler: count game ticks; chain to the BIOS handler whenever a full
 * 65536 PIT counts have elapsed, otherwise acknowledge the interrupt ourselves. */
static void timer_isr(void)
{
    g_timer_ticks++;
    g_timer_ticks2 += g_pit_divisor;
    if ((long)g_timer_ticks2 >= BIOS_TICK_PERIOD) {
        g_timer_ticks2 -= BIOS_TICK_PERIOD;
        dosx_isr_call_old(&g_old_int8);
    } else {
        outp(PIC1_CMD, PIC_EOI);
    }
}

/* 2a80:000f - BIOS ticks since the last successful call, if at least min_ticks have
 * passed (then the mark is reset); 0 otherwise. Unused in the original. */
i16 bios_ticks_elapsed(i16 min_ticks)
{
    long elapsed = (long)(*g_bios_ticks - g_elapsed_mark);

    if ((long)min_ticks > elapsed)
        return 0;
    g_elapsed_mark = *g_bios_ticks;
    return (i16)elapsed;
}

/* 2a80:00bd - busy-wait ms milliseconds in BIOS ticks (55 ms resolution). */
void delay_ms(uint ms)
{
    ulong end = *g_bios_ticks + ms / BIOS_MS_PER_TICK;

    while ((long)*g_bios_ticks < (long)end)
        ;
}

/* 2a80:00fa - exit routine (#pragma exit, priority 80, in the original): back to BIOS rate. */
static void timer_restore(void)
{
    timer_set_rate(0);
}

/* 2a80:0103 - set the timer rate in percent of 18.2 Hz; >= 100 installs the game's
 * INT 8 handler, < 100 restores the BIOS handler and rate. */
void timer_set_rate(i16 rate)
{
    long divisor = BIOS_TICK_PERIOD;

    if (!g_exit_registered) {
        /* port: the original ran timer_restore as a Borland #pragma exit routine */
        g_exit_registered = 1;
        atexit(timer_restore);
    }

    if (rate >= TIMER_MIN_RATE) {
        divisor = (BIOS_TICK_PERIOD * 100L) / (long)rate;
        g_timer_ticks = 0;
        g_timer_ticks2 = 0;
        /* the original saved the old vector only when g_timer_hz == 0 and then (re)set the
         * vector to timer_isr; re-setting it while installed was a no-op, so install once */
        if (g_timer_hz == 0)
            dosx_isr_install(8, timer_isr, 0, &g_old_int8);
        g_timer_hz = rate;
    }
    g_pit_divisor = divisor;

    disable();
    outp(PIT_CTRL, PIT_CH0_MODE2_LOHI);
    outp(PIT_CH0, (uchar)divisor);              /* 0x10000 -> 0 = 65536 */
    outp(PIT_CH0, (uchar)(divisor >> 8));
    if (rate < TIMER_MIN_RATE) {
        if (g_timer_hz != 0)
            dosx_isr_restore(&g_old_int8);
        g_timer_hz = 0;
    }
    enable();
}
