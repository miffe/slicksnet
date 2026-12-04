/*
 * kbd.c - keyboard (segment 2e14): own INT 9 handler that records the last scancode
 * (bit 7 = key release) and a 128-bit key-down table, calls an optional hook (main's
 * keyboard_to_controls) for every scancode, and either acknowledges the keyboard itself or
 * chains to the BIOS handler (help/UI flag g_22a1).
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
#define BIOS_SHIFT_FLAGS    MK_FP(0x0040, 0x0017)
#define BIOS_SHIFT_KEEP     0xb0    /* keep insert/num lock/scroll lock, clear the rest */

isr_t g_old_int9;                                   /* DS:223a */
ulong g_kbd_repeat_ticks;                           /* DS:2244 BIOS tick of the last repeat */
uchar g_kbd_repeating;                              /* DS:2248 key already reported once */
volatile int g_last_scancode = KEY_NONE;            /* DS:22a2 */
volatile ulong __far *g_bios_ticks = MK_FP(0x0040, 0x006c);   /* DS:22a4 */

static uchar g_kbd_prev_scancode;                   /* DS:2249 previous raw byte (E0 prefix) */
static volatile uint g_kbd_event_count;             /* DS:2242 scancodes received (unused) */
static uchar __far g_key_state[16];                 /* 3107:0000 key-down bits, 1 per scancode */

static void __watcall kbd_remove_handler(void);

#pragma off (check_stack)
/* 2e14:0103 - INT 9 handler. */
static void __interrupt __far kbd_isr(void)
{
    uchar raw;
    uchar key;
    uchar bit;
    int index;

    if ((signed char)g_22a1 >= 0) {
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
        /* far hook pointer DS:223e (offset g_223e, segment g_2240), set by main */
        if ((g_223e | g_2240) != 0)
            ((void (__far *)(void))MK_FP(g_2240, g_223e))();
    }
    if (g_22a1 == 0) {
        uchar ctrl = inp(KBD_CTRL_PORT) | 0x80;    /* acknowledge the keyboard */

        outp(KBD_CTRL_PORT, ctrl);
        outp(KBD_CTRL_PORT, ctrl & 0x7f);
        outp(PIC1_CMD, PIC_EOI);
    } else {
        _chain_intr(g_old_int9);                   /* BIOS handles the key too */
    }
}
#pragma pop (check_stack)

/* 2e14:000c - auto-repeating key poll for menus: returns the scancode of the key held down
 * (0 if none, or a release code); after the first report the same key is reported again
 * only every repeat_ticks BIOS ticks. */
char kbd_get_key(uchar repeat_ticks)
{
    volatile ulong __far *ticks = MK_FP(0x0040, 0x006c);

    if (g_last_scancode >= KEY_NONE) {
        g_kbd_repeat_ticks = *ticks;
        g_kbd_repeating = 0;
        return 0;
    }
    if (g_kbd_repeating) {
        if ((long)(g_kbd_repeat_ticks + repeat_ticks) >= (long)*ticks)
            return 0;
        g_kbd_repeat_ticks = *ticks;
    } else {
        g_kbd_repeating = 1;
    }
    return (char)g_last_scancode;
}

/* 2e14:0086 - wait for a key press and return its scancode (consumed: last scancode is set
 * back to none). First waits until no key is held. timeout in ms (0 = forever); returns 0
 * on timeout. Without the INT 9 handler: BIOS INT 16h, returning the byte-swapped BIOS key
 * (scancode in the low byte, ASCII in the high byte). */
int kbd_wait_key(int timeout)
{
    ulong start;
    int timeout_ticks;
    int key;

    if (g_old_int9 == NULL) {
        union REGS r;

        r.h.ah = 0x00;
        int86(0x16, &r, &r);
        return (int)((r.x.ax >> 8) | (r.x.ax << 8));
    }

    start = *g_bios_ticks;
    while (g_last_scancode < KEY_NONE)
        ;
    timeout_ticks = timeout / 5;    /* sic: ms/5, not ms/55 */
    while (g_last_scancode > 0x7f) {
        if (timeout != 0 && (long)timeout_ticks <= (long)(*g_bios_ticks - start))
            return 0;
    }
    key = g_last_scancode;
    g_last_scancode = KEY_NONE;
    return key;
}

/* 2e14:01e3 - exit routine (#pragma exit, priority 100, in the original): restore INT 9
 * and clear the BIOS shift/ctrl/alt/caps state. */
static void __watcall kbd_remove_handler(void)
{
    uchar __far *shift_flags = BIOS_SHIFT_FLAGS;

    if (g_old_int9 != NULL)
        _dos_setvect(9, g_old_int9);
    *shift_flags &= BIOS_SHIFT_KEEP;
}

/* 2e14:0215 - install the INT 9 handler and clear the key table. */
void kbd_install_handler(void)
{
    signed char i;

    /* port: the original ran kbd_remove_handler as a Borland #pragma exit routine */
    atexit(kbd_remove_handler);

    g_old_int9 = _dos_getvect(9);
    _dos_setvect(9, kbd_isr);
    for (i = 0; i < 16; i++)
        g_key_state[i] = 0;
    g_last_scancode = KEY_NONE;
}
