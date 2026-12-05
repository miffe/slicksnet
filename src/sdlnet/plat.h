/*
 * plat.h - SDL3 platform layer of the Slicks 'N' Slide SDL port (replaces dosx.h of the DJGPP port).
 *
 * The game code keeps talking to "PC hardware"; this layer emulates exactly the pieces the game
 * uses, on top of SDL3, identically on every target (DOS via SDL3's DOS backend + DJGPP, Linux,
 * Windows/MinGW). No DJGPP-, Windows- or POSIX-specific code outside the plat*.c files.
 *
 *   I/O ports       outp/inp -> plat_outp/plat_inp: VGA (sequencer, graphics controller, CRTC,
 *                   attribute controller, DAC, input status 3DAh with a time-based 70 Hz retrace),
 *                   PIT channel 0 (sets the emulated IRQ0 rate), PIC (EOI ignored), keyboard 60h/61h.
 *   interrupts      plat_isr_install(): only vector 8 (timer IRQ0) and 9 (keyboard IRQ1) exist.
 *                   Handlers run synchronously inside plat_poll() on the main thread, never
 *                   asynchronously, so EVERY busy-wait loop must call plat_idle() (see below).
 *   BIOS            data area 0040:xxxx (tick counter 6Ch, shift flags 17h), INT 10h/16h/33h
 *                   subset via int86(), keyboard buffer filled by the emulated BIOS INT 9.
 *   VGA memory      planar 4 x 64 KB, accessed with vga_wr()/vga_rd() (full VGA write-mode 0/1,
 *                   map mask, bit mask, latches, read map; chain-4 in mode 13h) or VGA_PLANE().
 *   text mode       80x25 colour text screen plat_text_mem (B800:0000) + Borland conio on it;
 *                   printf/puts/putchar also go to it (and to stdout).
 *   SVGA            VESA-like linear 8-bit framebuffer (plat_svga_*).
 *   sound           an 8-bit unsigned mono output stream for the game's own (SB) software mixer,
 *                   plus the PC speaker (sound()/nosound()).
 */
#ifndef PLAT_H
#define PLAT_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include "types.h"

/* ---- 16-bit keywords from the Watcom/Borland code -------------------------------------------- */
#define __far
#define __near
#define __huge
#define far
#define near
#define huge
#define __watcall
#ifndef __cdecl
#define __cdecl
#endif

/* ---- lifecycle --------------------------------------------------------------------------------- */
/* SDL_Init, window, audio subsystem; changes to the game data directory if SLICKS.000 is not in the
 * current one but next to the executable. Called first thing by game_startup(). Registers its own
 * atexit cleanup (runs last, after the game's exit routines). */
void plat_init(int argc, char **argv);

/* Pump SDL events (keyboard -> emulated IRQ1, window close -> exit(0), Alt+Enter/F11 fullscreen),
 * run the emulated IRQ0 handler as often as its PIT rate says it was due since the last call, and
 * present the visible screen at the VGA refresh rate (~70 Hz). Cheap; safe to call very often.
 * Not re-entrant: a call from inside an emulated interrupt handler returns immediately. Also
 * called internally by plat_inp(), BIOS-tick reads via plat_bios_ticks(), conio input etc. */
void plat_poll(void);
/* plat_poll() + give up a little CPU time (sleeps at most ~1 ms, never past the next due IRQ0).
 * Put it in EVERY busy-wait loop that waits for an interrupt-updated variable (timer ticks,
 * g_last_scancode, BIOS ticks, sound state...): in the original, hardware interrupts changed them
 * behind the loop's back; here nothing changes unless the loop calls plat_idle(). */
void plat_idle(void);
/* a function called from every plat_poll() (network I/O); NULL removes it */
void plat_set_poll_hook(void (*fn)(void));
/* debug log to SLICKS.LOG (only with SLICKS_DEBUG set) */
void plat_log(const char *fmt, ...);
/* while on, reads of port 3DAh report the retrace at once (catching up without waiting for vsync) */
void plat_vga_set_fast(int on);

/* ---- emulated interrupts ------------------------------------------------------------------------ */
typedef struct PlatIsr {
    int vec;                    /* 8 or 9 */
    int installed;              /* nonzero while the handler is installed */
    void (*old)(void);          /* previous handler (NULL = the emulated BIOS handler) */
} PlatIsr;
/* Install fn for vector 8 (IRQ0 timer) or 9 (IRQ1 keyboard). chain != 0: the previous handler is
 * called after fn returns. Returns 0 on success, nonzero for any other vector. Handlers are plain
 * functions; EOIs (outp(0x20, 0x20)) are accepted and ignored. */
int  plat_isr_install(int vec, void (*fn)(void), int chain, PlatIsr *save);
void plat_isr_restore(PlatIsr *save);
/* Call the previous handler from inside a handler: for vector 8 the BIOS one increments the tick
 * counter 0040:006C; for vector 9 the BIOS one translates the scancode at port 60h into the BIOS
 * keyboard buffer / shift flags (0040:0017), like the real BIOS INT 9. */
void plat_isr_call_old(PlatIsr *save);

/* "cli"/"sti": defer emulated IRQs and lock out the audio callback (recursive). Every code path that
 * the original protected with cli/sti against the SB IRQ must use these. */
void plat_disable(void);
void plat_enable(void);

/* ---- I/O ports ---------------------------------------------------------------------------------- */
void plat_outp(u16 port, u8 value);
u8   plat_inp(u16 port);
/* word write = low byte to port, high byte to port+1 (VGA index/data pairs) */
void plat_outpw(u16 port, u16 value);
u16  plat_inpw(u16 port);

/* ---- BIOS --------------------------------------------------------------------------------------- */
extern u8 plat_bios_data[256];                  /* BIOS data area 0040:0000 */
#define BIOS_PTR(off)       ((void *)(plat_bios_data + (off)))
/* tick counter 0040:006C (18.2 Hz). plat_bios_ticks() polls first; use it (or BIOS_TICKS) in loops. */
u32 plat_bios_ticks(void);
#define BIOS_TICKS          plat_bios_ticks()
/* the BIOS date string at F000:FFF5 ("MM/DD/YY", 8 chars, not NUL-terminated); DOSBox's value */
const char *plat_bios_date(void);

/* int86() for the services the game uses:
 *   INT 10h AH=00 set mode (03h text, 13h 320x200x256; bit 7 = don't clear), AH=01 cursor shape,
 *           AH=02 set cursor position, AH=03 get cursor position, AH=0Fh get mode (AL, AH=80 cols)
 *   INT 16h AH=00/10h read key (waits, polling), AH=01/11h key available (ZF -> x.cflag... see
 *           plat.c: returns r.x.flags bit 6 ZF set when no key), AH=02 shift flags
 *   INT 33h AX=0 reset (AX=FFFFh, BX=buttons), 1/2 show/hide, 3 position+buttons, 4 set position,
 *           7/8 horizontal/vertical range
 * Anything else: registers unchanged, carry set. */
struct WORDREGS { u16 ax, bx, cx, dx, si, di, cflag, flags; };
struct BYTEREGS { u8 al, ah, bl, bh, cl, ch, dl, dh; };
union REGS { struct WORDREGS x; struct BYTEREGS h; };
int plat_int86(int intno, union REGS *in, union REGS *out);
/* convenience wrappers */
int  plat_bios_kbhit(void);                     /* INT 16h AH=01: key in the BIOS buffer? (polls) */
u16  plat_bios_getkey(void);                    /* INT 16h AH=00: wait + remove: scancode<<8 | ascii */

/* ---- VGA ---------------------------------------------------------------------------------------- */
/* BIOS mode set (also via int86 INT 10h AH=00): 0x03 = 80x25 text, 0x13 = 320x200x256 chain-4.
 * Mode X is set up from 13h by xlib through the sequencer/CRTC ports, as on real hardware; the
 * displayed size/start/split screen/panning are derived from the emulated CRTC/AC registers. */
void plat_set_video_mode(int mode);
int  plat_get_video_mode(void);                 /* 0x03, 0x13, or 0x100+ for an SVGA mode */

/* Planar video memory A000:0000, 4 planes x 64 KB, stored interleaved (byte a*4+p = plane p at
 * address a: Mode X rows are contiguous, which makes presenting a plain copy). Direct access
 * bypasses the VGA write logic. */
extern u8 vga_mem[4 * 65536];
#define VGA_PLANE(p, a)     (vga_mem[((u32)(u16)(a) << 2) | ((p) & 3)])
/* CPU write/read of A000:offs through the emulated VGA (planar: map mask, write modes 0/1, bit mask
 * and latches, read map select; chain-4: plane = offs & 3; SVGA modes: current bank window). */
void vga_wr(u16 offs, u8 value);
u8   vga_rd(u16 offs);
/* fast paths for the common cases (same semantics as a loop of vga_wr/vga_rd) */
void vga_fill(u16 offs, u8 value, u16 count);               /* rep stosb (count 0 = nothing) */
void vga_write_block(u16 offs, const u8 *src, u16 count);   /* rep movsb from memory */

/* 80x25 colour text screen B800:0000 (char | attr << 8), 16K cells like the real 32 KB window */
extern u16 plat_text_mem[0x4000];
#define TEXT_MEM            plat_text_mem

/* VESA SVGA: 8-bit linear framebuffer modes 0x101 (640x480), 0x103 (800x600), 0x105 (1024x768),
 * 0x107 (1280x1024). Returns 0 on success. The palette is the VGA DAC. */
int  plat_svga_set_mode(int vbe_mode);
u8  *plat_svga_fb(void);                        /* width*height bytes */
int  plat_svga_width(void);
int  plat_svga_height(void);
/* VESA window emulation for code that writes through A000 with bank switching: vga_wr/vga_rd
 * address plat_svga_fb() + bank * granularity + offs while an SVGA mode is set. */
void plat_svga_set_bank(int bank);              /* bank in units of the 64 KB granularity */
#define PLAT_SVGA_GRANULARITY_KB 64

/* ---- text console (Borland conio on plat_text_mem; 1-based coordinates) ------------------------- */
void plat_gotoxy(int x, int y);
int  plat_wherex(void);
int  plat_wherey(void);
void plat_clrscr(void);
void plat_textattr(int attr);
void plat_textcolor(int color);
void plat_textbackground(int color);
int  plat_putch(int c);                         /* honours textattr, handles \r \n \b \a */
int  plat_cputs(const char *s);
int  plat_cprintf(const char *fmt, ...);
int  plat_getch(void);                          /* BIOS buffer: ASCII, or 0 then scancode (waits) */
int  plat_kbhit(void);
/* stdout writes also go through the BIOS teletype onto the text screen (and to the real stdout) */
int plat_printf(const char *fmt, ...);
int plat_puts(const char *s);
int plat_putchar(int c);

/* ---- time --------------------------------------------------------------------------------------- */
u32  plat_ticks_ms(void);                       /* ms since plat_init */
void plat_delay(u32 ms);                        /* waits while polling (Borland delay()) */
struct date { int da_year; char da_day; char da_mon; };
struct time { unsigned char ti_min, ti_hour, ti_hund, ti_sec; };
void plat_getdate(struct date *d);
void plat_gettime(struct time *t);
typedef struct date date;
typedef struct time dostime;

/* ---- sound -------------------------------------------------------------------------------------- */
/* Open the game's output stream: signed 16-bit mono at rate Hz. fill(buf, n) must produce n
 * samples; it runs on the audio thread (desktop) or at SDL yield points (DOS) and is excluded by
 * plat_disable(). Returns 0 on success. */
int  plat_audio_open(u32 rate, void (*fill)(i16 *buf, u32 n));
void plat_audio_close(void);
void plat_audio_pause(int pause);
/* output volume 0..100 % as a float gain on the stream (applied after the 8-bit data is converted,
 * so lowering it doesn't lose resolution); kept across plat_audio_open/close */
void plat_audio_set_volume(int percent);
/* PC speaker square wave (Borland sound()/nosound()); 0 Hz = off */
void plat_speaker(u32 hz);

/* ---- input devices ------------------------------------------------------------------------------ */
/* SDL joysticks/gamepads in fixed slots 0..7: a device keeps its slot while connected, and a new
 * one takes the lowest free slot (a reconnected pad usually gets its old slot back).
 * x/y -100..100, buttons bit0 = A/fire, bit1 = B. Returns 0 if that slot is empty. */
int  plat_joy_read(int index, int *x, int *y, int *buttons);
int  plat_joy_count(void);                      /* highest used slot + 1 */
#define PLAT_JOY_NONE     0
#define PLAT_JOY_JOYSTICK 1                     /* plain joystick (no gamepad mapping) */
#define PLAT_JOY_GAMEPAD  2                     /* modern gamepad (SDL gamepad mapping) */
int  plat_joy_kind(int index);

/* full state of a gamepad slot (returns 0 if the slot holds no gamepad) */
#define PAD_A      0x0001                       /* south face button */
#define PAD_B      0x0002                       /* east */
#define PAD_X      0x0004                       /* west */
#define PAD_Y      0x0008                       /* north */
#define PAD_LB     0x0010
#define PAD_RB     0x0020
#define PAD_LT     0x0040                       /* trigger pulled past ~30 % */
#define PAD_RT     0x0080
#define PAD_START  0x0100
#define PAD_BACK   0x0200
#define PAD_UP     0x0400                       /* d-pad */
#define PAD_DOWN   0x0800
#define PAD_LEFT   0x1000
#define PAD_RIGHT  0x2000
typedef struct PlatPad {
    int lx, ly;                                 /* left stick -100..100 (dead zone applied) */
    unsigned buttons;                           /* PAD_* */
} PlatPad;
int  plat_pad_read(int index, PlatPad *pad);

/* Gamepads and joysticks as keyboard keys for the menus (synthetic key presses, so every menu of
 * the game works with them): d-pad/stick = arrows, A/button 1 = Enter, B/button 2 = Esc,
 * X = Space, Y = Backspace, Start = Enter, Back = Esc; directions repeat while held.
 * PAD_KEYS_RACE: only Start/Back (= Esc, the pause menu) - the pads drive the cars.
 * Returns the previous mode. A button held while the mode changes only counts after a release. */
#define PAD_KEYS_OFF  0
#define PAD_KEYS_MENU 1
#define PAD_KEYS_RACE 2
int  plat_pad_keys(int mode);
/* yes/no prompts: A sends Y instead of Enter while on */
void plat_pad_confirm(int on);
/* mouse in the INT 33h coordinate space (mode 13h/X: x 0..639, y 0..199), buttons bit0 L, bit1 R, bit2 M */
int  plat_mouse_present(void);
void plat_mouse_get(int *x, int *y, int *buttons);

/* ---- files -------------------------------------------------------------------------------------- */
/* fopen/remove/rename with DOS semantics: '\\' is a path separator and names are matched
 * case-insensitively (an existing file with different case is used; new files get the given name). */
FILE *plat_fopen(const char *name, const char *mode);
int   plat_remove(const char *name);
int   plat_rename(const char *from, const char *to);
/* Borland dir.h findfirst/findnext: '*'/'?' patterns (DOS semantics: "*.SS" etc.), case-insensitive,
 * attrib ignored (regular files only). Returns 0 on success, -1 when no (more) files. */
struct ffblk {
    char     ff_reserved[21];
    char     ff_attrib;
    u16      ff_ftime;
    u16      ff_fdate;
    i32      ff_fsize;
    char     ff_name[13];
    void    *ff_priv;                           /* port: search state */
};
int plat_findfirst(const char *pattern, struct ffblk *ff, int attrib);
int plat_findnext(struct ffblk *ff);
typedef struct ffblk ffblk;

/* ---- Borland runtime pieces --------------------------------------------------------------------- */
/* free conventional memory as the original measured it: always 600 KB (passes the game's checks) */
u32 farcoreleft(void);
/* Borland getw: little-endian 16-bit word */
int bc_getw(FILE *fp);
int plat_stricmp(const char *a, const char *b);
int plat_strnicmp(const char *a, const char *b, size_t n);
/* Borland random(n) = 0..n-1 and randomize() (seeded from the clock) */
int  plat_random(int n);
void plat_randomize(void);

/* ---- DOS/Borland names used by the game code -------------------------------------------------
 * Not defined in the platform implementation (plat*.c define PLAT_IMPL before including this),
 * where they would clash with the C library / SDL. */
#ifndef PLAT_IMPL
#define disable()   plat_disable()
#define enable()    plat_enable()
#define _disable()  plat_disable()
#define _enable()   plat_enable()
#define outp(p, v)          plat_outp((u16)(p), (u8)(v))
#define inp(p)              plat_inp((u16)(p))
#define outportb(p, v)      plat_outp((u16)(p), (u8)(v))
#define inportb(p)          plat_inp((u16)(p))
#define outpw(p, v)         plat_outpw((u16)(p), (u16)(v))
#define inpw(p)             plat_inpw((u16)(p))
#define outport(p, v)       plat_outpw((u16)(p), (u16)(v))
#define inport(p)           plat_inpw((u16)(p))
#define int86(n, i, o)      plat_int86((n), (i), (o))
#define gotoxy          plat_gotoxy
#define wherex          plat_wherex
#define wherey          plat_wherey
#define clrscr          plat_clrscr
#define textattr        plat_textattr
#define textcolor       plat_textcolor
#define textbackground  plat_textbackground
#define putch           plat_putch
#define cputs           plat_cputs
#define cprintf         plat_cprintf
#define getch           plat_getch
#define kbhit           plat_kbhit
#define printf          plat_printf
#define puts            plat_puts
#undef  putchar
#define putchar         plat_putchar
#define delay(ms)       plat_delay(ms)
#define getdate         plat_getdate
#define gettime         plat_gettime
#define sound(hz)       plat_speaker(hz)
#define nosound()       plat_speaker(0)
#define fopen           plat_fopen
#define remove          plat_remove
#define unlink          plat_remove
#define rename          plat_rename
#define findfirst       plat_findfirst
#define findnext        plat_findnext
#define farmalloc(n)        malloc(n)
#define farfree(p)          free(p)
#define farrealloc(p, n)    realloc((p), (n))
#define setmem(p, n, c)     memset((p), (c), (n))
#define getw(fp)            bc_getw(fp)
#define stricmp             plat_stricmp
#define strcmpi             plat_stricmp
#define strnicmp            plat_strnicmp
#define random(n)           plat_random(n)
#define randomize()         plat_randomize()
#endif

#endif
