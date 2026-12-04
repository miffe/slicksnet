;-----------------------------------------------------------------------
; MODULE XPOINT   (Slicks 'N' Slide segment 25e8)
;
; Point functions all MODE X 256 Color resolutions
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
; Slicks 'N' Slide variant: x_put_pix takes the colour before the page
; offset; SCREEN_SEG is the constant 0a000h.
;-----------------------------------------------------------------------

include xlib.inc
include xlibvars.inc

        .code

;-----------------------------------------------------------------------
; 25e8:0002  Mode X (256 color mode) write pixel routine.
; No clipping is performed.
;
; Based on code originally published in DDJ Mag by M. Abrash
;
;    void x_put_pix(unsigned x, int y, unsigned char color,
;                   unsigned page_offs);

PX_X            equ word ptr [bp+6]
PX_XB           equ byte ptr [bp+6]
PX_Y            equ word ptr [bp+8]
PX_COLOR        equ byte ptr [bp+10]
PX_PGOFS        equ word ptr [bp+12]

        public  _x_put_pix
_x_put_pix  proc far
        push bp                   ;preserve caller's stack frame
        mov  bp,sp                ;point to local stack frame

        mov  ax,[_g_x_logical_byte_width]
        mul  PX_Y                 ;offset of pixel's scan line in page
        mov  bx,PX_X
        shr  bx,2                 ;X/4 = offset of pixel in scan line
        add  bx,ax                ;offset of pixel in page
        add  bx,PX_PGOFS          ;offset of pixel in display memory
        mov  ax,SCREEN_SEG
        mov  es,ax                ;point ES:BX to the pixel's address

        mov  cl,PX_XB
        and  cl,011b              ;CL = pixel's plane
        mov  ax,0100h + MAP_MASK  ;AL = index in SC of Map Mask reg
        shl  ah,cl                ;set only the bit for the pixel's
                                  ; plane to 1
        mov  dx,SC_INDEX          ;set the Map Mask to enable only the
        out  dx,ax                ; pixel's plane

        mov  al,PX_COLOR
        mov  es:[bx],al           ;draw the pixel in the desired color

        pop   bp                  ;restore caller's stack frame
        retf
_x_put_pix   endp

;-------------------------------------------------------------------------
; 25e8:0032  Mode X read pixel routine. Works on all VGAs.
; No clipping is performed.
;
; Based on code originally published in DDJ Mag by M. Abrash
;
;    unsigned char x_get_pix(unsigned x, int y, unsigned page_offs);

GX_PGOFS        equ word ptr [bp+10]

        public  _x_get_pix
_x_get_pix   proc far
        push bp                   ;preserve caller's stack frame
        mov  bp,sp                ;point to local stack frame

        mov  ax,[_g_x_logical_byte_width]
        mul  PX_Y                 ;offset of pixel's scan line in page
        mov  bx,PX_X
        shr  bx,1
        shr  bx,1                 ;X/4 = offset of pixel in scan line
        add  bx,ax                ;offset of pixel in page
        add  bx,GX_PGOFS          ;offset of pixel in display memory
        mov  ax,SCREEN_SEG
        mov  es,ax                ;point ES:BX to the pixel's address

        mov  ah,PX_XB
        and  ah,011b              ;AH = pixel's plane
        mov  al,READ_MAP          ;AL = index in GC of the Read Map reg
        mov  dx,GC_INDEX          ;set the Read Map to read the pixel's
        out  dx,ax                ; plane

        mov  al,es:[bx]           ;read the pixel's color
        sub  ah,ah                ;convert it to an unsigned int

        pop  bp                   ;restore caller's stack frame
        retf
_x_get_pix   endp

        end
