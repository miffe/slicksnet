/* cpu.c - CPU class detection (original segment 2566). */
#include "slicks.h"

/* 2566:000e  Classic flags-register CPU test. Returns the CPU class in the
 * low byte: 0 = 8086/8088, 1 = 80186/80188, 2 = 80286, 3 = 80386,
 * 4 = 80486 or later. main() refuses < 3 and warns < 4.
 *
 * SDL port: the code runs on whatever machine hosts SDL3 (always a 486 or later in practice;
 * the flags tricks don't work in a hosted/64-bit process), so the 80486-or-later code is
 * returned unconditionally. */
i16 detect_cpu_type(void)
{
    return 4;
}
