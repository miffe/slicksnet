;-----------------------------------------------------------------------
; MODULE XPBMBHND   (Slicks 'N' Slide segment 25b0)
;
; x_put_masked_pbm_behind: game-specific variant of XLIB's
; x_put_masked_pbm (XPBITMAP.ASM) that only draws "behind" the scenery.
;
; Based on XLIB - Mode X graphics library, written by Themie Gouthas
; (egg@dstos3.dsto.gov.au, teg@bart.dsto.gov.au). XLIB is public domain.
;-----------------------------------------------------------------------

include xlib.inc
include xlibvars.inc

        .code

;----------------------------------------------------------------------
; 25b0:0006  Masked planar bitmap put that only overwrites background
; pixels: a non zero bitmap pixel is written only if the screen pixel
; currently there is <= max_bg_color (unsigned). The read plane follows
; the write plane so the destination can be tested.
;
;    void x_put_masked_pbm_behind(unsigned x, int y,
;                                 unsigned char far *bitmap,
;                                 unsigned char max_bg_color,
;                                 unsigned page_offs);
;
; Bitmap format and limitations as x_put_masked_pbm.
;----------------------------------------------------------------------
MB_X            equ word ptr [bp+6]
MB_Y            equ word ptr [bp+8]
MB_BITMAP       equ dword ptr [bp+10]
MB_MAXBG        equ byte ptr [bp+14]
MB_SCRNOFFS     equ word ptr [bp+16]
MB_PLANE        equ byte ptr [bp-2]          ; plane counter
MB_BMHEIGHT     equ byte ptr [bp-4]          ; bitmap height
MB_BMWIDTH      equ byte ptr [bp-6]          ; bitmap width (bytes)
MB_GCDATA       equ word ptr [bp-8]          ; GC data port (3cfh)
MB_LINEINC      equ word ptr [bp-10]         ; LineInc

        public  _x_put_masked_pbm_behind
_x_put_masked_pbm_behind proc far
        push  bp
        mov   bp,sp
        sub   sp,10                       ; Create space for local variables
        push  si
        push  di
        push  ds
        cld
        mov   ax,SCREEN_SEG
        mov   es,ax
        mov   ax,MB_Y                     ; Calculate dest screen row
        mov   bx,[_g_x_logical_byte_width] ;  by mult. dest Y coord by Screen
        mul   bx                          ;  width then adding screen offset
        mov   di,MB_SCRNOFFS              ;  store result in DI
        add   di,ax
        mov   cx,MB_X                     ; Load X coord into CX and make a
        mov   dx,cx                       ;  copy in DX
        shr   dx,2                        ; Find starting byte in dest row
        add   di,dx                       ;  add to DI giving screen offset of
                                          ;  first pixel's byte
        lds   si,MB_BITMAP                ; DS:SI -> Bitmap data
        lodsw                             ; Al = B.M. width (bytes) AH = B.M.
                                          ;  height
        mov   MB_BMHEIGHT,ah              ; Save source bitmap dimensions
        xor   ah,ah                       ; LineInc = bytes to the begin.
        sub   bx,ax                       ;  of bitmaps next row on screen
        mov   MB_LINEINC,bx
        mov   MB_BMWIDTH,al
        and   cx,0003h                    ; mask X coord giving plane of 1st
                                          ; bitmap pixel(zero CH coincidentally)
        mov   ah,11h                      ; Init. mask for VGA plane selection
        shl   ah,cl                       ; Shift for starting pixel plane
        mov   dx,GC_INDEX                 ; select the GC Read Map register
        mov   al,READ_MAP
        out   dx,al
        inc   dx
        mov   MB_GCDATA,dx
        mov   dx,SC_INDEX                 ; Prepare VGA for cpu to video writes
        mov   al,MAP_MASK
        out   dx,al
        inc   dx
        mov   bh,MB_MAXBG                 ; BH = highest background colour
        mov   MB_PLANE,4                  ; Set plane counter to 4
MB_PlaneLoop:
        push  di                          ; Save bitmap's start dest. offset
        mov   bl,MB_BMHEIGHT              ; Reset row counter (BL)
        mov   al,ah
        out   dx,al                       ; set vga write plane
        push  dx
        mov   dx,MB_GCDATA                ; NOTE (original): writes the plane
        out   dx,al                       ; MASK (11h<<n) to Read Map, which
        pop   dx                          ; only uses bits 0-1 -> the read
                                          ; plane is mask&3, not the write
                                          ; plane (kept as in the game)
MB_RowLoop:
        mov   cl,MB_BMWIDTH               ; Reset Column counter cl
        nop
MB_ColLoop:
        lodsb                             ; Get next source bitmap byte
        or    al,al                       ; If not zero and the screen pixel
        jz    MB_NoPixel                  ; is <= max_bg_color then write it
        cmp   bh,es:[di]
        jc    MB_NoPixel
        mov   es:[di],al
        nop
MB_NoPixel:
        inc   di
        loop  MB_ColLoop                  ; loop if more columns left
        add   di,MB_LINEINC               ; Move to next row
        dec   bl                          ; decrement row counter
        jnz   MB_RowLoop                  ; Jump if more rows left
        pop   di                          ; Restore bitmaps start dest byte
        rol   ah,1                        ; Shift mask for next plane
        adc   di,0                        ; If wrapped increment dest address
        dec   MB_PLANE                    ; Decrement plane counter
        jnz   MB_PlaneLoop                ; Jump if more planes left

        pop   ds                          ; restore data segment
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp                       ; dealloc local variables
        pop   bp
        retf
_x_put_masked_pbm_behind endp

        end
