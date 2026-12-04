/*
 * dosx.c - DJGPP support layer, see dosx.h.
 */
#include <crt0.h>
#include <sys/exceptn.h>
#include "dosx.h"

/* Near pointers (REAL_PTR/VGA_MEM), a non-moving heap (so __djgpp_conventional_base stays
 * valid), all memory locked (interrupt handlers may touch any code/data, like in real mode) and
 * no long file names (the original only knew 8.3 upper-case names, e.g. in track/profile lists). */
int _crt0_startup_flags = _CRT0_FLAG_NEARPTR | _CRT0_FLAG_NONMOVE_SBRK | _CRT0_FLAG_LOCK_MEMORY
                        | _CRT0_FLAG_NO_LFN;

/* Ctrl-C / Ctrl-Break: DJGPP turns them into SIGINT, which would exit without running the exit
 * routines (fast timer, keyboard and SB handlers still installed). The original (Borland) only
 * reacted to Ctrl-C at DOS calls while the BIOS keyboard handler was active; the game's own
 * INT 9 handler swallows it during play. Disable the DJGPP signal so the game decides. */
static void __attribute__((constructor)) dosx_init(void)
{
    __djgpp_set_ctrl_c(0);
}

int dosx_int(int intno, __dpmi_regs *r)
{
    r->x.ss = r->x.sp = 0;          /* let the DPMI host provide a real-mode stack */
    __dpmi_simulate_real_mode_interrupt(intno, r);
    return r->x.flags & 1;
}

void dosx_tb_put(const void *src, uint32_t n)
{
    dosmemput(src, n, __tb);
}

void dosx_tb_get(void *dst, uint32_t n)
{
    dosmemget(__tb, n, dst);
}

int dosx_dos_alloc(uint32_t bytes, DosBlock *blk)
{
    int sel;
    int seg = __dpmi_allocate_dos_memory((int)((bytes + 15) >> 4), &sel);
    if (seg == -1) {
        blk->ptr = NULL;
        blk->seg = 0;
        blk->sel = 0;
        return -1;
    }
    blk->seg = (uint16_t)seg;
    blk->sel = sel;
    blk->ptr = REAL_PTR(seg, 0);
    return 0;
}

void dosx_dos_free(DosBlock *blk)
{
    if (blk->sel)
        __dpmi_free_dos_memory(blk->sel);
    blk->ptr = NULL;
    blk->seg = 0;
    blk->sel = 0;
}

int dosx_isr_install(int vec, void (*fn)(void), int chain, DosxIsr *save)
{
    _go32_dpmi_seginfo h;

    memset(save, 0, sizeof(*save));
    save->vec = vec;
    _go32_dpmi_get_protected_mode_interrupt_vector(vec, &save->old);
    h.pm_selector = _go32_my_cs();
    h.pm_offset = (unsigned long)fn;
    if (chain) {
        if (_go32_dpmi_chain_protected_mode_interrupt_vector(vec, &h) != 0)
            return -1;
        save->wrapper = h;      /* the chain wrapper is freed by restoring the old vector */
    } else {
        if (_go32_dpmi_allocate_iret_wrapper(&h) != 0)
            return -1;
        if (_go32_dpmi_set_protected_mode_interrupt_vector(vec, &h) != 0) {
            _go32_dpmi_free_iret_wrapper(&h);
            return -1;
        }
        save->wrapper = h;
    }
    save->installed = chain ? 2 : 1;
    return 0;
}

void dosx_isr_restore(DosxIsr *save)
{
    if (!save->installed)
        return;
    _go32_dpmi_set_protected_mode_interrupt_vector(save->vec, &save->old);
    if (save->installed == 1)
        _go32_dpmi_free_iret_wrapper(&save->wrapper);
    save->installed = 0;
}

void dosx_isr_call_old(DosxIsr *save)
{
    /* far call to the old protected-mode handler with an interrupt frame (pushf + lcall) */
    static struct { uint32_t off; uint16_t sel; } __attribute__((packed)) target;
    target.off = save->old.pm_offset;
    target.sel = save->old.pm_selector;
    __asm__ __volatile__("pushfl\n\tlcall *%0" : : "m"(target) : "memory", "cc");
}

unsigned long farcoreleft(void)
{
    unsigned long free_bytes = _go32_dpmi_remaining_physical_memory();
    return free_bytes > 600UL * 1024 ? 600UL * 1024 : free_bytes;
}

int bc_getw(FILE *fp)
{
    int lo = fgetc(fp);
    int hi;
    if (lo == EOF)
        return EOF;
    hi = fgetc(fp);
    if (hi == EOF)
        return EOF;
    return (short)(lo | (hi << 8));
}
