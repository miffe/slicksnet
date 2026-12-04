/* cpu.c - CPU class detection (original segment 2566). */
#include "slicks.h"

/* 2566:000e  Classic flags-register CPU test. Returns the CPU class in the
 * low byte: 0 = 8086/8088, 1 = 80186/80188, 2 = 80286, 3 = 80386,
 * 4 = 80486 or later. main() refuses < 3 and warns < 4.
 *
 * DJGPP runs in 32-bit protected mode, so the CPU is at least a 386 and the
 * 8086/186/286 tests of the original (FLAGS bits 12-15, PUSH SP) can't apply
 * (in protected mode IOPL/NT live in those bits). Only the last test is kept:
 * a 386 can't toggle the EFLAGS AC bit (bit 18), a 486+ can.
 * The original left AH undefined (main only looks at the low byte); here
 * the result is zero-extended. */
i16 detect_cpu_type(void)
{
    unsigned long before, after;

    __asm__ __volatile__(
        "pushfl\n\t"
        "popl   %0\n\t"             /* original EFLAGS */
        "movl   %0, %1\n\t"
        "xorl   $0x40000, %1\n\t"   /* toggle AC */
        "pushl  %1\n\t"
        "popfl\n\t"
        "pushfl\n\t"
        "popl   %1\n\t"
        "pushl  %0\n\t"             /* restore EFLAGS */
        "popfl"
        : "=&r"(before), "=&r"(after)
        :
        : "cc");
    return ((before ^ after) & 0x40000) ? 4 : 3;
}
