;-----------------------------------------------------------------------
; MODULE VGARETR   (Slicks 'N' Slide segment 2f7a)
;
; Small VGA helper from the game (not part of XLIB).
;-----------------------------------------------------------------------

include xlib.inc

        .code

;-----------------------------------------------------------------------
; 2f7a:0008  Wait while the vertical retrace is active (returns at its
; trailing edge, or at once if no retrace is in progress). Preserves
; all registers.
;
;    void vga_wait_retrace_end(void);

        public  _vga_wait_retrace_end
_vga_wait_retrace_end proc far
        push ax
        push dx
        mov  dx,INPUT_STATUS_0
VR_Wait:
        in   al,dx
        and  al,08h
        cmp  al,08h
        jz   VR_Wait
        pop  dx
        pop  ax
        retf
_vga_wait_retrace_end endp

        end
