/* cpu.c - CPU class detection (original segment 2566). */
#include "slicks.h"

/* 2566:000e  Classic flags-register CPU test. Returns the CPU class in the
 * low byte: 0 = 8086/8088, 1 = 80186/80188, 2 = 80286, 3 = 80386,
 * 4 = 80486 or later. main() refuses < 3 and warns < 4.
 * The original left AH undefined (main only looks at the low byte); here
 * the result is zero-extended. The 386 part is emitted as raw bytes
 * because the project compiles for the 286 (-2). */
int detect_cpu_type(void)
{
    unsigned char cpu = 0;  /* set by the asm block */

    _asm {
        push    bx
        pushf
        xor     ax, ax              ; try to clear FLAGS bits 12-15
        push    ax
        popf
        pushf
        pop     ax
        and     ax, 0f000h
        cmp     ax, 0f000h          ; 8086/186: bits 12-15 stay set
        je      is_8086
        push    sp                  ; 8086/186 push the decremented SP
        pop     bx
        cmp     bx, sp
        jne     is_186
        mov     ax, 0f000h          ; try to set FLAGS bits 12-15
        push    ax
        popf
        pushf
        pop     ax
        and     ax, 0f000h          ; 286 real mode: they stay clear
        jz      is_286
        db      66h, 9ch                        ; pushfd
        db      66h, 0b8h, 00h, 00h, 04h, 00h   ; mov  eax,40000h (AC flag)
        db      66h, 50h                        ; push eax
        db      66h, 9dh                        ; popfd
        db      66h, 9ch                        ; pushfd
        db      66h, 58h                        ; pop  eax
        db      66h, 25h, 00h, 00h, 04h, 00h    ; and  eax,40000h
        jnz     is_486                          ; 386 can't set AC
        mov     al, 3
        jmp     restore32
    is_486:
        mov     al, 4
    restore32:
        db      66h, 9dh                        ; popfd
        jmp     done
    is_286:
        mov     al, 2
        jmp     done
    is_186:
        mov     al, 1
        jmp     done
    is_8086:
        mov     al, 0
    done:
        popf
        pop     bx
        mov     cpu, al
    }
    return cpu;
}
