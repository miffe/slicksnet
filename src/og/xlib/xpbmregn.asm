;-----------------------------------------------------------------------
; MODULE XPBMREGN   (Slicks 'N' Slide segment 256c)
;
; x_put_pbm_region: game-specific variant of XLIB's x_put_pbm
; (XPBITMAP.ASM) that draws a sub rectangle of a planar bitmap.
;
; Based on XLIB - Mode X graphics library, written by Themie Gouthas
; (egg@dstos3.dsto.gov.au, teg@bart.dsto.gov.au). XLIB is public domain.
;-----------------------------------------------------------------------

include xlib.inc
include xlibvars.inc

        .code

;----------------------------------------------------------------------
; 256c:0000  Put the region (rx,ry,rw,rh) of a planar bitmap, at the
; same place it would have if the whole bitmap were drawn at (x,y):
; destination = (x + rx/4*4, y + ry). rx is rounded down and rw rounded
; up to multiples of 4 pixels; rh is in rows. No clipping.
;
;    void x_put_pbm_region(unsigned x, int y, unsigned rx, int ry,
;                          int rw, unsigned char rh,
;                          unsigned char far *bitmap, unsigned page_offs);
;
; Bitmap format as x_put_pbm (width in bytes, height, 4 planes).
;----------------------------------------------------------------------
PR_X            equ word ptr [bp+6]
PR_Y            equ word ptr [bp+8]
PR_RX           equ word ptr [bp+10]
PR_RY           equ word ptr [bp+12]
PR_RW           equ word ptr [bp+14]
PR_RH           equ byte ptr [bp+16]
PR_BITMAP       equ dword ptr [bp+18]
PR_SCRNOFFS     equ word ptr [bp+22]
PR_RXBYTES      equ word ptr [bp-4]     ; rx/4: region start column (bytes)
PR_RWBYTES      equ word ptr [bp-6]     ; (rw+3)/4: region width (bytes)
PR_SKIPTOP      equ word ptr [bp-8]     ; ry*bmwidth: skipped rows per plane
PR_SKIPBOTTOM   equ word ptr [bp-10]    ; (bmheight-rh)*bmwidth
PR_PLANE        equ byte ptr [bp-12]    ; plane counter
PR_SRCINC       equ word ptr [bp-14]    ; bmwidth-rw-rx: source row tail
PR_ROWS         equ byte ptr [bp-16]    ; rh
PR_LINEINC      equ word ptr [bp-18]    ; screen width - rw (bytes)

        public  _x_put_pbm_region
_x_put_pbm_region proc far
        push  bp
        mov   bp,sp
        sub   sp,18                       ; Create space for local variables
        push  si
        push  di
        push  ds
        cld
        mov   ax,SCREEN_SEG
        mov   es,ax
        mov   ax,PR_RX                    ; region start column in bytes
        shr   ax,2
        mov   PR_RXBYTES,ax
        mov   ax,PR_RY                    ; (result unused, as in the game)
        mov   bx,[_g_x_logical_byte_width]
        mul   bx
        mov   ax,PR_RW                    ; region width in bytes, rounded up
        add   ax,3
        shr   ax,2
        mov   PR_RWBYTES,ax
        mov   ax,PR_Y                     ; dest row = y + ry
        add   ax,PR_RY
        mul   bx
        mov   di,PR_SCRNOFFS
        add   di,ax
        mov   cx,PR_X                     ; + x/4 + rx/4
        mov   dx,cx
        shr   dx,2
        add   di,dx
        add   di,PR_RXBYTES
        lds   si,PR_BITMAP                ; DS:SI -> Bitmap data
        lodsw                             ; AL = width (bytes), AH = height
        push  ax
        push  bx
        mov   bx,PR_RY                    ; rows to skip at the top
        xor   ah,ah
        mul   bx
        mov   PR_SKIPTOP,ax
        pop   bx
        pop   ax
        push  ax
        push  bx
        mov   bl,al                       ; rows to skip at the bottom
        xor   bh,bh                       ;  = (height - rh) * width
        mov   al,ah
        xor   ah,ah
        sub   al,PR_RH
        mul   bx
        mov   PR_SKIPBOTTOM,ax
        pop   bx
        pop   ax
        mov   ah,PR_RH
        mov   PR_ROWS,ah
        xor   ah,ah
        sub   bx,PR_RWBYTES               ; screen line increment
        mov   PR_LINEINC,bx
        sub   ax,PR_RWBYTES               ; source tail of each row
        sub   ax,PR_RXBYTES
        mov   PR_SRCINC,ax
        mov   bx,PR_RWBYTES
        mov   bh,bl                       ; BH = columns per row
        and   cx,0003h                    ; mask X coord giving plane of 1st
                                          ; bitmap pixel(zero CH coincidentally)
        mov   ah,11h                      ; Init. mask for VGA plane selection
        shl   ah,cl                       ; Shift for starting pixel plane
        mov   dx,SC_INDEX                 ; Prepare VGA for cpu to video writes
        mov   al,MAP_MASK
        out   dx,al
        inc   dx
        mov   PR_PLANE,4                  ; Set plane counter to 4
        add   si,PR_SKIPTOP
PR_PlaneLoop:
        push  di
        mov   bl,PR_ROWS
        mov   al,ah
        out   dx,al
PR_RowLoop:
        nop
        add   si,PR_RXBYTES               ; skip columns left of the region
        mov   cl,bh
        shr   cl,1
        rep   movsw                       ; Copy a region row for curr plane
        adc   cl,0
        rep   movsb
        add   di,PR_LINEINC               ; Move to next row
        add   si,PR_SRCINC
        dec   bl                          ; decrement row counter
        jnz   PR_RowLoop                  ; Jump if more rows left
        pop   di                          ; Restore bitmaps start dest byte
        add   si,PR_SKIPBOTTOM            ; on to the next plane's region
        rol   ah,1                        ; Shift mask for next plane
        adc   di,0                        ; If wrapped increment dest address
        dec   PR_PLANE                    ; Decrement plane counter
        jnz   PR_PlaneLoop                ; Jump if more planes left

        pop   ds                          ; restore data segment
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp                       ; dealloc local variables
        pop   bp
        retf
_x_put_pbm_region endp

        end
