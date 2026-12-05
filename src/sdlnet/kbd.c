/*
 * kbd.c - keyboard (segment 2e14): own INT 9 handler that records the last scancode
 * (bit 7 = key release) and a 128-bit key-down table, calls an optional hook (main's
 * keyboard_to_controls) for every scancode, and either acknowledges the keyboard itself or
 * chains to the BIOS handler (help/UI flag g_22a1).
 *
 * DJGPP port: the handler is a protected-mode handler (plat_isr_install, IRET wrapper, no
 * automatic chaining). When g_22a1 != 0 it calls the previous protected-mode handler, which
 * (being the DPMI host's default) reflects the IRQ to the real-mode BIOS INT 9: that reads
 * port 60h again, fills the BIOS keyboard buffer and sends the EOI - like the original's
 * "pushf; call far old" chain.
 */
#include "slicks.h"

#define KBD_DATA_PORT       0x60
#define KBD_CTRL_PORT       0x61    /* bit 7 = keyboard acknowledge */
#define PIC1_CMD            0x20
#define PIC_EOI             0x20
#define SC_EXTENDED         0xe0    /* prefix of extended (grey) keys */
#define SC_LSHIFT           0x2a    /* fake shift sent after E0 by some keyboards */
#define SC_RELEASE          0x80
#define KEY_NONE            0x80    /* g_last_scancode value when no key is down */
#define BIOS_SHIFT_FLAGS    ((volatile uchar *)BIOS_PTR(0x0017))
#define BIOS_SHIFT_KEEP     0xb0    /* keep insert/num lock/scroll lock, clear the rest */

PlatIsr g_old_int9;                                 /* DS:223a (.installed = 0: not hooked) */
u32 g_kbd_repeat_ticks;                           /* DS:2244 BIOS tick of the last repeat */
uchar g_kbd_repeating;                              /* DS:2248 key already reported once */
volatile i16 g_last_scancode = KEY_NONE;            /* DS:22a2 */

static uchar g_kbd_prev_scancode;                   /* DS:2249 previous raw byte (E0 prefix) */
static volatile u16 g_kbd_event_count;              /* DS:2242 scancodes received (unused) */
static uchar g_key_state[16];                       /* 3107:0000 key-down bits, 1 per scancode */

static void kbd_remove_handler(void);

/* 2e14:0103 - INT 9 handler. */
static void kbd_isr(void)
{
    uchar raw;
    uchar key;
    uchar bit;
    int index;

    if (g_22a1 >= 0) {
        raw = inp(KBD_DATA_PORT);
        key = 0;
        /* ignore the fake shift (E0 2A / E0 AA) of extended keys */
        if (g_kbd_prev_scancode != SC_EXTENDED || (raw & 0x7f) != SC_LSHIFT) {
            g_last_scancode = raw;
            key = raw & 0x7f;
        }
        index = key >> 3;
        bit = 1 << (key & 7);
        /* the low byte of the last scancode decides: 1..7f = pressed */
        if ((signed char)g_last_scancode > 0)
            g_key_state[index] |= bit;
        else
            g_key_state[index] &= ~bit;
        g_kbd_event_count++;
        g_kbd_prev_scancode = raw;
        /* hook DS:223e, set by main to keyboard_to_controls */
        if (g_controls_callback != NULL)
            g_controls_callback();
    }
    if (g_22a1 == 0) {
        uchar ctrl = inp(KBD_CTRL_PORT) | 0x80;    /* acknowledge the keyboard */

        outp(KBD_CTRL_PORT, ctrl);
        outp(KBD_CTRL_PORT, ctrl & 0x7f);
        outp(PIC1_CMD, PIC_EOI);
    } else {
        plat_isr_call_old(&g_old_int9);            /* BIOS handles the key too (and EOIs) */
    }
}

#define KBD_REPEAT_DELAY_TICKS 6     /* sdlnet: ~330 ms before a held menu key repeats */

/* 2e14:000c - auto-repeating key poll for menus: returns the scancode of the key held down
 * (0 if none, or a release code); after the first report the same key is reported again
 * only every repeat_ticks BIOS ticks. */
char kbd_get_key(uchar repeat_ticks)
{
    if (g_last_scancode >= KEY_NONE) {
        g_kbd_repeat_ticks = BIOS_TICKS;
        g_kbd_repeating = 0;
        return 0;
    }
    if (g_kbd_repeating) {
        /* sdlnet: the first repeat only after KBD_REPEAT_DELAY_TICKS (the original repeated after
         * 2 ticks, so a normal tap - which the platform holds for at least 100-150 ms - often
         * counted twice) */
        if ((i32)(g_kbd_repeat_ticks + (g_kbd_repeating == 1 ? KBD_REPEAT_DELAY_TICKS : repeat_ticks)) >=
            (i32)BIOS_TICKS)
            return 0;
        g_kbd_repeat_ticks = BIOS_TICKS;
        g_kbd_repeating = 2;
    } else {
        g_kbd_repeating = 1;
    }
    return (char)g_last_scancode;
}

/* 2e14:0086 - wait for a key press and return its scancode (consumed: last scancode is set
 * back to none). First waits until no key is held. timeout in ms (0 = forever); returns 0
 * on timeout. Without the INT 9 handler: BIOS INT 16h, returning the byte-swapped BIOS key
 * (scancode in the low byte, ASCII in the high byte). */
i16 kbd_wait_key(i16 timeout)
{
    u32 start;
    i16 timeout_ticks;
    i16 key;

    if (!g_old_int9.installed) {
        union REGS r;

        r.h.ah = 0x00;
        int86(0x16, &r, &r);
        return (i16)((r.x.ax >> 8) | (r.x.ax << 8));
    }

    start = *g_bios_ticks;
    while (g_last_scancode < KEY_NONE)
        plat_idle();
    timeout_ticks = timeout / 5;    /* sic: ms/5, not ms/55 */
    while (g_last_scancode > 0x7f) {
        if (timeout != 0 && (i32)timeout_ticks <= (i32)(*g_bios_ticks - start))
            return 0;
        plat_idle();
    }
    key = g_last_scancode;
    g_last_scancode = KEY_NONE;
    return key;
}

/* 2e14:01e3 - exit routine (#pragma exit, priority 100, in the original): restore INT 9
 * and clear the BIOS shift/ctrl/alt/caps state. */
static void kbd_remove_handler(void)
{
    if (g_old_int9.installed)
        plat_isr_restore(&g_old_int9);
    *BIOS_SHIFT_FLAGS &= BIOS_SHIFT_KEEP;
}

/* 2e14:0215 - install the INT 9 handler and clear the key table. */
void kbd_install_handler(void)
{
    signed char i;

    /* port: the original ran kbd_remove_handler as a Borland #pragma exit routine */
    atexit(kbd_remove_handler);

    /* no automatic chaining: kbd_isr acknowledges or calls the old handler itself */
    plat_isr_install(9, kbd_isr, 0, &g_old_int9);
    for (i = 0; i < 16; i++)
        g_key_state[i] = 0;
    g_last_scancode = KEY_NONE;
}
