/*
 * dosx.h - DJGPP (32-bit DPMI) support layer for the Slicks 'N' Slide port.
 *
 * Replaces bcompat.h of the Open Watcom port. The 16-bit concepts of the original map to:
 *   far / near / huge pointers  -> plain 32-bit pointers (macros below expand to nothing)
 *   real-mode seg:off memory    -> REAL_PTR(seg, off): near pointer into conventional memory
 *                                  (requires near pointers, enabled at startup by _crt0_startup_flags)
 *   VGA memory A000:0000        -> VGA_MEM
 *   BIOS data area 0040:xxxx    -> BIOS_PTR(off)
 *   int86 with seg:off buffers  -> dosx_int() with __dpmi_regs + the transfer buffer (dosx_tb_*)
 *   interrupt handlers          -> dosx_isr_install()/dosx_isr_restore() (protected-mode handlers;
 *                                  all memory is locked at startup, so handlers need no locking)
 *   DMA / real-mode buffers     -> dosx_dos_alloc() (conventional memory, near pointer + segment)
 */
#ifndef DOSX_H
#define DOSX_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <pc.h>
#include <conio.h>
#include <dir.h>
#include <sys/nearptr.h>

/* ---- 16-bit keywords from the Watcom/Borland code ------------------------------------- */
#define __far
#define __near
#define __huge
#define far
#define near
#define huge
#define __watcall
#define __cdecl

/* ---- conventional memory ------------------------------------------------------------ */
/* linear address seg*16+off as a near pointer (valid while near pointers are enabled) */
#define REAL_PTR(seg, off) \
    ((void *)((uint32_t)__djgpp_conventional_base + ((uint32_t)(uint16_t)(seg) << 4) + (uint16_t)(off)))
#define LINEAR_PTR(lin)     ((void *)((uint32_t)__djgpp_conventional_base + (uint32_t)(lin)))
#define VGA_MEM             ((uint8_t *)REAL_PTR(0xA000, 0))
#define TEXT_MEM            ((uint16_t *)REAL_PTR(0xB800, 0))
#define BIOS_PTR(off)       REAL_PTR(0x40, (off))
#define BIOS_TICKS          (*(volatile uint32_t *)BIOS_PTR(0x6C))

/* ---- port I/O (Borland / Watcom names) ---------------------------------------------- */
#ifndef inp
#define inp(p)              inportb(p)
#endif
#ifndef outp
#define outp(p, v)          outportb((p), (v))
#endif
#define inpw(p)             inportw(p)
#define outpw(p, v)         outportw((p), (v))
#define inport(p)           inportw(p)
#define outport(p, v)       outportw((p), (v))

/* ---- CPU flags ----------------------------------------------------------------------- */
static inline unsigned dosx_save_flags_cli(void)
{
    unsigned f;
    __asm__ __volatile__("pushfl; popl %0; cli" : "=r"(f) : : "memory");
    return f;
}
static inline void dosx_restore_flags(unsigned f)
{
    __asm__ __volatile__("pushl %0; popfl" : : "r"(f) : "memory", "cc");
}

/* _disable()/_enable(): DJGPP dos.h (disable/enable) */

/* ---- real-mode interrupts ------------------------------------------------------------- */
/* Simulate a real-mode interrupt. Use the transfer buffer for seg:off parameters:
 *   dosx_tb_put(data, n); r.x.ds = dosx_tb_seg(); r.x.dx = dosx_tb_off(); dosx_int(0x21, &r);
 * Returns the carry flag (nonzero = error). */
int dosx_int(int intno, __dpmi_regs *r);
#define dosx_tb_seg()       ((uint16_t)(__tb >> 4))
#define dosx_tb_off()       ((uint16_t)(__tb & 15))
#define dosx_tb_size()      ((uint32_t)_go32_info_block.size_of_transfer_buffer)
void dosx_tb_put(const void *src, uint32_t n);
void dosx_tb_get(void *dst, uint32_t n);

/* ---- conventional (DOS) memory blocks ----------------------------------------------------- */
typedef struct {
    void    *ptr;       /* near pointer (REAL_PTR) */
    uint16_t seg;       /* real-mode segment (offset 0) */
    int      sel;       /* DPMI selector, for dosx_dos_free */
} DosBlock;
int  dosx_dos_alloc(uint32_t bytes, DosBlock *blk);   /* 0 = ok */
void dosx_dos_free(DosBlock *blk);

/* ---- protected-mode interrupt handlers --------------------------------------------------- */
/* handler is a plain C function "void fn(void)"; the wrapper does the IRET.
 * chain != 0: after fn returns, the previous handler is called (like _chain_intr at the end).
 * For hardware IRQs that are NOT chained, fn must send the EOI itself (as the original did). */
typedef struct {
    int vec;
    int installed;
    _go32_dpmi_seginfo old;
    _go32_dpmi_seginfo wrapper;
} DosxIsr;
int  dosx_isr_install(int vec, void (*fn)(void), int chain, DosxIsr *save);
void dosx_isr_restore(DosxIsr *save);
/* call the previous (saved) handler from inside a handler, like calling the old vector */
void dosx_isr_call_old(DosxIsr *save);

/* ---- Borland runtime pieces not in DJGPP's libc ------------------------------------------- */
#define farmalloc(n)        malloc(n)
#define farfree(p)          free(p)
#define farrealloc(p, n)    realloc((p), (n))
#define setmem(p, n, c)     memset((p), (c), (n))
/* Free "conventional" memory as the original measured it. Protected mode has no 640 KB limit,
 * so this reports the free DPMI memory capped at 600 KB, which passes the game's checks the
 * same way a well-configured real-mode machine did. */
unsigned long farcoreleft(void);
/* Borland getw: little-endian 16-bit word (DJGPP's own getw reads a 32-bit int) */
int bc_getw(FILE *fp);
#define getw(fp)            bc_getw(fp)
/* gotoxy/wherex/wherey/clrscr/textattr/cputs/putch/getch/kbhit: DJGPP conio (Borland compatible)
 * getdate/gettime/struct date/struct time: DJGPP dos.h (Borland compatible)
 * findfirst/findnext/struct ffblk: DJGPP dir.h (Borland compatible)
 * sound/nosound/delay: DJGPP dos.h / pc.h */
typedef struct date date;
typedef struct time dostime;
typedef struct ffblk ffblk;

#endif
