/*
 * plat_con.c - Borland conio and BIOS teletype output on the emulated 80x25 text screen
 * (plat_text_mem), plus the BIOS keyboard reads (getch/kbhit) built on the INT 16h emulation.
 *
 * Decisions: '\n' always acts as CR+LF (both for conio putch and the teletype used by printf/puts;
 * the game only uses "\r\n" with conio anyway). stdout writes are mirrored to the real stdout so
 * logs and headless runs see them.
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#define PLAT_IMPL
#include "plat.h"
#include "plat_int.h"

#define COLS 80
#define ROWS 25

int g_con_cursor_x, g_con_cursor_y;                 /* 0-based */
int g_con_cursor_start = 6, g_con_cursor_end = 7;   /* mode 3 default shape */

static int s_attr = 7;          /* conio text attribute */
static int s_dirty;             /* anything written since the last text-mode set */
static int s_pending_scan = -1; /* second half of an extended getch() key */

/* ---- cursor / state ------------------------------------------------------------------------------ */

static void sync_bda_cursor(void)
{
    plat_bios_data[0x50] = (u8)g_con_cursor_x;      /* page 0 cursor column/row */
    plat_bios_data[0x51] = (u8)g_con_cursor_y;
}

void con_set_cursor(int x, int y)
{
    if (x < 0) x = 0;
    if (x >= COLS) x = COLS - 1;
    if (y < 0) y = 0;
    if (y >= ROWS) y = ROWS - 1;
    g_con_cursor_x = x;
    g_con_cursor_y = y;
    sync_bda_cursor();
}

/* called after every text-mode set: cursor home, default attribute, default cursor shape */
void con_reset(void)
{
    s_attr = 7;
    s_dirty = 0;
    s_pending_scan = -1;
    g_con_cursor_start = 6;
    g_con_cursor_end = 7;
    con_set_cursor(0, 0);
}

int con_dirty(void)
{
    return s_dirty;
}

/* ---- screen primitives --------------------------------------------------------------------------- */

static void scroll_up(int fill_attr)
{
    int i;

    memmove(plat_text_mem, plat_text_mem + COLS, (ROWS - 1) * COLS * sizeof(u16));
    for (i = 0; i < COLS; i++)
        plat_text_mem[(ROWS - 1) * COLS + i] = (u16)(' ' | (fill_attr << 8));
}

static void newline(int fill_attr)
{
    g_con_cursor_x = 0;
    if (++g_con_cursor_y >= ROWS) {
        g_con_cursor_y = ROWS - 1;
        scroll_up(fill_attr);
    }
}

/* Write one character at the cursor. attr < 0: BIOS teletype, keep the attribute of the cell
 * (7 if the cell is empty); otherwise use attr (conio). Handles CR LF BS BEL and scrolling. */
static void put_cell_char(int c, int attr)
{
    u16 *cell;
    int fill = attr < 0 ? 7 : attr;

    s_dirty = 1;
    switch (c) {
    case '\r':
        g_con_cursor_x = 0;
        break;
    case '\n':
        newline(fill);
        break;
    case '\b':
        if (g_con_cursor_x > 0)
            g_con_cursor_x--;
        break;
    case '\a':
        break;
    default:
        cell = &plat_text_mem[g_con_cursor_y * COLS + g_con_cursor_x];
        if (attr < 0) {
            attr = *cell >> 8;
            if (attr == 0)
                attr = 7;
        }
        *cell = (u16)((c & 0xff) | (attr << 8));
        if (++g_con_cursor_x >= COLS)
            newline(fill);
        break;
    }
    sync_bda_cursor();
}

/* ---- Borland conio -------------------------------------------------------------------------------- */

void plat_gotoxy(int x, int y)
{
    con_set_cursor(x - 1, y - 1);
}

int plat_wherex(void)
{
    return g_con_cursor_x + 1;
}

int plat_wherey(void)
{
    return g_con_cursor_y + 1;
}

void plat_clrscr(void)
{
    int i;

    for (i = 0; i < COLS * ROWS; i++)
        plat_text_mem[i] = (u16)(' ' | (s_attr << 8));
    s_dirty = 1;
    con_set_cursor(0, 0);
}

void plat_textattr(int attr)
{
    s_attr = attr & 0xff;
}

void plat_textcolor(int color)
{
    s_attr = (s_attr & 0x70) | (color & 0x8f);
}

void plat_textbackground(int color)
{
    s_attr = (s_attr & 0x8f) | ((color & 7) << 4);
}

int plat_putch(int c)
{
    put_cell_char(c & 0xff, s_attr);
    return c & 0xff;
}

int plat_cputs(const char *s)
{
    const char *p;

    for (p = s; *p; p++)
        put_cell_char((u8)*p, s_attr);
    return p > s ? (u8)p[-1] : 0;
}

int plat_cprintf(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    plat_cputs(buf);
    return n;
}

/* ---- keyboard (BIOS buffer) ---------------------------------------------------------------------- */

int plat_kbhit(void)
{
    return s_pending_scan >= 0 || plat_bios_kbhit();
}

/* ASCII, or 0 followed by the scancode on the next call (extended keys), like Borland getch() */
int plat_getch(void)
{
    u16 k;
    int r;

    if (s_pending_scan >= 0) {
        r = s_pending_scan;
        s_pending_scan = -1;
        return r;
    }
    k = plat_bios_getkey();
    if ((k & 0xff) == 0) {
        s_pending_scan = k >> 8;
        return 0;
    }
    return k & 0xff;
}

/* ---- stdout: BIOS teletype + real stdout ------------------------------------------------------------ */

static void tty_write(const char *s, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        put_cell_char((u8)s[i], -1);
    fwrite(s, 1, n, stdout);
    fflush(stdout);
}

int plat_printf(const char *fmt, ...)
{
    char small[512], *buf = small;
    va_list ap, ap2;
    int n;

    va_start(ap, fmt);
    va_copy(ap2, ap);
    n = vsnprintf(small, sizeof small, fmt, ap);
    va_end(ap);
    if (n >= (int)sizeof small) {
        buf = malloc((size_t)n + 1);
        if (buf)
            vsnprintf(buf, (size_t)n + 1, fmt, ap2);
        else
            n = (int)sizeof small - 1, buf = small;
    }
    va_end(ap2);
    if (n > 0)
        tty_write(buf, (size_t)n);
    if (buf != small)
        free(buf);
    return n;
}

int plat_puts(const char *s)
{
    tty_write(s, strlen(s));
    tty_write("\n", 1);
    return 1;
}

int plat_putchar(int c)
{
    char ch = (char)c;

    tty_write(&ch, 1);
    return c & 0xff;
}
