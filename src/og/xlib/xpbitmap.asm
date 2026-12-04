;-----------------------------------------------------------------------
; MODULE XPBITMAP   (Slicks 'N' Slide segment 25b9)
;
; Planar Bitmap functions - System Ram <-> Video Ram
;
; C callable (large model, cdecl far).
;
;
; ****** XLIB - Mode X graphics library                ****************
; ******                                               ****************
; ****** Written By Themie Gouthas                     ****************
;
; egg@dstos3.dsto.gov.au
; teg@bart.dsto.gov.au
;
; XLIB is public domain.
;
;  Planar bitmaps as used by these functions have the following structure:
;
;  BYTE 0                 The bitmap width in bytes (4 pixel groups) range 1..255
;  BYTE 1                 The bitmap height in rows range 1..255
;  BYTE 2..n1             The plane 0 pixels width*height bytes
;  BYTE n1..n2            The plane 1 pixels width*height bytes
;  BYTE n2..n3            The plane 2 pixels width*height bytes
;  BYTE n3..n4            The plane 3 pixels width*height bytes
;
; Slicks 'N' Slide variant (reconstructed from the game binary, based on
; XLIB 06 XPBITMAP.ASM):
;  - argument order (x, y, bitmap, [extra,] page_offs): the page offset
;    is the last argument
;  - x_flip_masked_pbm is not present; x_flip_pbm's unflipped case jumps
;    into x_put_pbm
;  - x_get_pbm takes the width in PIXELS: it stores (width+3)/4 as the
;    byte width and appends one byte (4 - width%4) % 4 (unused pixels in
;    the last column) after the plane data
;  - nop's in some loops as in the game (harmless, kept for fidelity)
;-----------------------------------------------------------------------

include xlib.inc
include xlibvars.inc

        .code

; Common argument / local layout of the put routines
PB_X            equ word ptr [bp+6]
PB_Y            equ word ptr [bp+8]
PB_BITMAP       equ dword ptr [bp+10]
PB_PLANE        equ byte ptr [bp-2]          ; Plane counter
PB_BMHEIGHT     equ byte ptr [bp-4]          ; BMHeight
PB_LINEINC      equ word ptr [bp-6]          ; LineInc

;----------------------------------------------------------------------
; 25b9:0084  x_put_masked_pbm - mask write a planar bitmap from system
; ram to video ram. All zero source bitmap bytes indicate destination
; byte to be left unchanged.
;
;    void x_put_masked_pbm(unsigned x, int y, unsigned char far *bitmap,
;                          unsigned page_offs);
;
; LIMITATIONS: No clipping is supported
;              Only supports bitmaps with widths which are a multiple of
;              4 pixels
;
; Written by Themie Gouthas
;----------------------------------------------------------------------
PM_SCRNOFFS     equ word ptr [bp+14]

        public  _x_put_masked_pbm
_x_put_masked_pbm  proc far
        push  bp
        mov   bp,sp
        sub   sp,6                        ; Create space for local variables
        push  si
        push  di
        push  ds
        cld
        mov   ax,SCREEN_SEG
        mov   es,ax
        mov   ax,PB_Y                     ; Calculate dest screen row
        mov   bx,[_g_x_logical_byte_width] ;  by mult. dest Y coord by Screen
        mul   bx                          ;  width then adding screen offset
        mov   di,PM_SCRNOFFS              ;  store result in DI
        add   di,ax
        mov   cx,PB_X                     ; Load X coord into CX and make a
        mov   dx,cx                       ;  copy in DX
        shr   dx,2                        ; Find starting byte in dest row
        add   di,dx                       ;  add to DI giving screen offset of
                                          ;  first pixel's byte
        lds   si,PB_BITMAP                ; DS:SI -> Bitmap data
        lodsw                             ; Al = B.M. width (bytes) AH = B.M.
                                          ;  height
        mov   PB_BMHEIGHT,ah              ; Save source bitmap dimensions
        xor   ah,ah                       ; LineInc = bytes to the begin.
        sub   bx,ax                       ;  of bitmaps next row on screen
        mov   PB_LINEINC,bx
        mov   bh,al                       ; Use bh as column loop count
        and   cx,0003h                    ; mask X coord giving plane of 1st
                                          ; bitmap pixel(zero CH coincidentally)
        mov   ah,11h                      ; Init. mask for VGA plane selection
        shl   ah,cl                       ; Shift for starting pixel plane
        mov   dx,SC_INDEX                 ; Prepare VGA for cpu to video writes
        mov   al,MAP_MASK
        out   dx,al
        inc   dx
        mov   PB_PLANE,4                  ; Set plane counter to 4
PM_PlaneLoop:
        push  di                          ; Save bitmap's start dest. offset
        mov   bl,PB_BMHEIGHT              ; Reset row counter (BL)
        mov   al,ah
        out   dx,al                       ; set vga write plane
PM_RowLoop:
        mov   cl,bh                       ; Reset Column counter cl
PM_ColLoop:
        lodsb                             ; Get next source bitmap byte
        or    al,al                       ; If not zero then write to dest.
        jz    PM_NoPixel                  ; otherwise skip to next byte
        mov   es:[di],al
PM_NoPixel:
        inc   di
        loop  PM_ColLoop                  ; loop if more columns left
        add   di,PB_LINEINC               ; Move to next row
        dec   bl                          ; decrement row counter
        jnz   PM_RowLoop                  ; Jump if more rows left
        pop   di                          ; Restore bitmaps start dest byte
        rol   ah,1                        ; Shift mask for next plane
        adc   di,0                        ; If wrapped increment dest address
        dec   PB_PLANE                    ; Decrement plane counter
        jnz   PM_PlaneLoop                ; Jump if more planes left

        pop   ds                          ; restore data segment
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp                       ; dealloc local variables
        pop   bp
        retf
_x_put_masked_pbm  endp


;----------------------------------------------------------------------
; 25b9:00fa  x_put_pbm - Write a planar bitmap from system ram to video ram
;
;    void x_put_pbm(unsigned x, int y, unsigned char far *bitmap,
;                   unsigned page_offs);
;
; LIMITATIONS: No clipping is supported
;              Only supports bitmaps with widths which are a multiple of
;              4 pixels
;
; Written by Themie Gouthas
;----------------------------------------------------------------------
PP_SCRNOFFS     equ word ptr [bp+14]

        public  _x_put_pbm
_x_put_pbm  proc far
        push  bp
        mov   bp,sp
        sub   sp,6                        ; Create space for local variables
        push  si
        push  di
        push  ds
        cld
        mov   ax,SCREEN_SEG
        mov   es,ax
        mov   ax,PB_Y                     ; Calculate dest screen row
        mov   bx,[_g_x_logical_byte_width] ;  by mult. dest Y coord by Screen
        mul   bx                          ;  width then adding screen offset
        mov   di,PP_SCRNOFFS              ;  store result in DI
        add   di,ax
        mov   cx,PB_X                     ; Load X coord into CX and make a
        mov   dx,cx                       ;  copy in DX
        shr   dx,2                        ; Find starting byte in dest row
        add   di,dx                       ;  add to DI giving screen offset of
                                          ;  first pixel's byte
        lds   si,PB_BITMAP                ; DS:SI -> Bitmap data
        lodsw                             ; Al = B.M. width (bytes) AH = B.M.
                                          ;  height
UnFlipped:
        mov   PB_BMHEIGHT,ah              ; Save source bitmap dimensions
        xor   ah,ah                       ; LineInc = bytes to the begin.
        sub   bx,ax                       ;  of bitmaps next row on screen
        mov   PB_LINEINC,bx
        mov   bh,al
        and   cx,0003h                    ; mask X coord giving plane of 1st
                                          ; bitmap pixel(zero CH coincidentally)
        mov   ah,11h                      ; Init. mask for VGA plane selection
        shl   ah,cl                       ; Shift for starting pixel plane
        mov   dx,SC_INDEX                 ; Prepare VGA for cpu to video writes
        mov   al,MAP_MASK
        out   dx,al
        inc   dx
        mov   PB_PLANE,4                  ; Set plane counter to 4
PP_PlaneLoop:
        nop
        push  di
        mov   bl,PB_BMHEIGHT
        mov   al,ah
        out   dx,al
PP_RowLoop:
        nop
        mov   cl,bh
        shr   cl,1
        rep   movsw                       ; Copy a complete row for curr plane
        adc   cl,0
        rep   movsb
        add   di,PB_LINEINC               ; Move to next row
        dec   bl                          ; decrement row counter
        jnz   PP_RowLoop                  ; Jump if more rows left
        pop   di                          ; Restore bitmaps start dest byte
        rol   ah,1                        ; Shift mask for next plane
        adc   di,0                        ; If wrapped increment dest address
        dec   PB_PLANE                    ; Decrement plane counter
        jnz   PP_PlaneLoop                ; Jump if more planes left

        pop   ds                          ; restore data segment
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp                       ; dealloc local variables
        pop   bp
        retf
_x_put_pbm  endp

;----------------------------------------------------------------------
; 25b9:0170  x_flip_pbm - Write a planar bitmap from system ram to video
; ram. If "mirror" is set then the bitmap is flipped from left to right
; as it is drawn.
;
;    void x_flip_pbm(unsigned x, int y, unsigned char far *bitmap,
;                    int mirror, unsigned page_offs);
;
; LIMITATIONS: No clipping is supported
;              Only supports bitmaps with widths which are a multiple of
;              4 pixels
;
; NOTES: The flipped put function is slower than the standard put function
;        (the flipped column step "dec di / sub di,2" is XLIB's own code)
;
; Written by Themie Gouthas
;----------------------------------------------------------------------
PF_ORIENT       equ word ptr [bp+14]
PF_SCRNOFFS     equ word ptr [bp+16]

        public  _x_flip_pbm
_x_flip_pbm  proc far
        push  bp
        mov   bp,sp
        sub   sp,6                        ; Create space for local variables
        push  si
        push  di
        push  ds
        cld
        mov   ax,SCREEN_SEG
        mov   es,ax
        mov   ax,PB_Y                     ; Calculate dest screen row
        mov   bx,[_g_x_logical_byte_width] ;  by mult. dest Y coord by Screen
        mul   bx                          ;  width then adding screen offset
        mov   di,PF_SCRNOFFS              ;  store result in DI
        add   di,ax
        mov   cx,PB_X                     ; Load X coord into CX and make a
        mov   dx,cx                       ;  copy in DX
        shr   dx,2                        ; Find starting byte in dest row
        add   di,dx                       ;  add to DI giving screen offset of
                                          ;  first pixel's byte
        lds   si,PB_BITMAP                ; DS:SI -> Bitmap data
        lodsw                             ; Al = B.M. width (bytes) AH = B.M.
                                          ;  height
        cmp   PF_ORIENT,0
        jz    UnFlipped                   ; (same frame layout as x_put_pbm)

        mov   PB_BMHEIGHT,ah              ; Save source bitmap dimensions
        xor   ah,ah                       ; LineInc = bytes to the begin.
        add   bx,ax                       ;  of bitmaps next row on screen
        mov   PB_LINEINC,bx
        mov   bh,al                       ; Use bh as column loop count
        and   cx,0003h                    ; mask X coord giving plane of 1st
                                          ; bitmap pixel(zero CH coincidentally)
        mov   ah,11h                      ; Init. mask for VGA plane selection
        shl   ah,cl                       ; Shift for starting pixel plane
        mov   dx,SC_INDEX                 ; Prepare VGA for cpu to video writes
        mov   al,MAP_MASK
        out   dx,al
        inc   dx
        mov   PB_PLANE,4                  ; Set plane counter to 4
PF_PlaneLoop:
        nop
        push  di                          ; Save bitmap's start dest. offset
        mov   bl,PB_BMHEIGHT              ; Reset row counter (BL)
        mov   al,ah
        out   dx,al                       ; set vga write plane
PF_RowLoop:
        nop
        mov   cl,bh                       ; Reset Column counter cl
PF_ColLoop:
        lodsb
        mov   es:[di],al
        dec   di
        sub   di,2
        loop  PF_ColLoop                  ; loop if more columns left
        add   di,PB_LINEINC               ; Move to next row
        dec   bl                          ; decrement row counter
        jnz   PF_RowLoop                  ; Jump if more rows left
        pop   di                          ; Restore bitmaps start dest byte
        ror   ah,1                        ; Shift mask for next plane
        sbb   di,0                        ; If wrapped increment dest address
        dec   PB_PLANE                    ; Decrement plane counter
        jnz   PF_PlaneLoop                ; Jump if more planes left

        pop   ds                          ; restore data segment
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp                       ; dealloc local variables
        pop   bp
        retf
_x_flip_pbm  endp


;----------------------------------------------------------------------
; 25b9:01ed  x_get_pbm - Read a planar bitmap to system ram from video ram
;
;    void x_get_pbm(unsigned x, int y, int width_pixels,
;                   unsigned char height, unsigned char far *bitmap,
;                   unsigned page_offs);
;
; Stores: width_bytes = (width_pixels+3)/4, height, the 4 planes, then
; one byte = number of unused pixels in the last column.
;
; LIMITATIONS: No clipping is supported
;
; Written by Themie Gouthas (pixel width / pad byte: game addition)
;----------------------------------------------------------------------
GP_X            equ word ptr [bp+6]
GP_Y            equ word ptr [bp+8]
GP_WIDTH        equ word ptr [bp+10]
GP_HEIGHT       equ byte ptr [bp+12]
GP_BITMAP       equ dword ptr [bp+14]
GP_SCRNOFFS     equ word ptr [bp+18]
GP_PLANE        equ byte ptr [bp-2]
GP_PAD          equ byte ptr [bp-4]
GP_LINEINC      equ word ptr [bp-6]

        public  _x_get_pbm
_x_get_pbm  proc far
        push  bp
        mov   bp,sp
        sub   sp,6                        ; Create space for local variables
        push  si
        push  di
        push  ds
        cld

        mov   ax,GP_WIDTH                 ; unused pixels in the last column
        and   ax,3
        mov   bl,4
        sub   bl,al
        and   bl,3
        mov   GP_PAD,bl
        mov   ax,GP_WIDTH                 ; width in bytes, rounded up
        add   ax,3
        shr   ax,2
        mov   GP_WIDTH,ax

        mov   ax,GP_Y                     ; Calculate screen row
        mov   bx,[_g_x_logical_byte_width] ;  by mult. Y coord by Screen
        mul   bx                          ;  width then adding screen offset
        mov   si,GP_SCRNOFFS              ;  store result in SI
        add   si,ax
        mov   cx,GP_X                     ; Load X coord into CX and make a
        mov   dx,cx                       ;  copy in DX
        shr   dx,2                        ; Find starting byte in screen row
        add   si,dx                       ;  add to SI giving screen offset of
                                          ;  first pixel's byte
        mov   ax,SCREEN_SEG
        mov   ds,ax
        les   di,GP_BITMAP                ; ES:DI -> Bitmap data
        mov   ax,GP_WIDTH
        mov   ah,GP_HEIGHT
        stosw                             ; Al = B.M. width (bytes) AH = B.M.
                                          ;  height
        xor   ah,ah                       ; LineInc = bytes to the begin.
        sub   bx,ax                       ;  of bitmaps next row on screen
        mov   GP_LINEINC,bx
        mov   bh,al
        and   cx,0003h                    ; mask X coord giving plane of 1st
                                          ; bitmap pixel(zero CH coincidentally)
        mov   ah,11h                      ; Init. mask for VGA plane selection
        shl   ah,cl                       ; Shift for starting pixel plane
        mov   dx,GC_INDEX                 ; Prepare VGA for cpu to video reads
        mov   al,READ_MAP
        out   dx,al
        inc   dx
        mov   GP_PLANE,4                  ; Set plane counter to 4
        mov   al,cl
GP_PlaneLoop:
        nop
        push  si
        mov   bl,GP_HEIGHT
        out   dx,al
GP_RowLoop:
        nop
        mov   cl,bh
        shr   cl,1
        rep   movsw                       ; Copy a complete row for curr plane
        adc   cl,0
        rep   movsb
        add   si,GP_LINEINC               ; Move to next row
        dec   bl                          ; decrement row counter
        jnz   GP_RowLoop                  ; Jump if more rows left
        pop   si                          ; Restore bitmaps start dest byte

        inc   al                          ; Select next plane to read from
        and   al,3                        ;

        rol   ah,1                        ; Shift mask for next plane
        adc   si,0                        ; If wrapped increment dest address
        dec   GP_PLANE                    ; Decrement plane counter
        jnz   GP_PlaneLoop                ; Jump if more planes left

        mov   al,GP_PAD                   ; append the pad byte
        stosb

        pop   ds                          ; restore data segment
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp                       ; dealloc local variables
        pop   bp
        retf
_x_get_pbm  endp

        end
