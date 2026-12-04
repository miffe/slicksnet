;-----------------------------------------------------------------------
; MODULE XPLANES   (Slicks 'N' Slide segment 25e1)
;
; Split pixel functions (game addition): select the plane once, then
; write/read many pixels of that plane. Derived from XLIB's XPOINT.ASM
; x_put_pix / x_get_pix.
;
; Based on XLIB - Mode X graphics library, written by Themie Gouthas
; (egg@dstos3.dsto.gov.au, teg@bart.dsto.gov.au). XLIB is public domain.
; Parts based on code originally published in DDJ Mag by M. Abrash.
;-----------------------------------------------------------------------

include xlib.inc
include xlibvars.inc

        .code

PX_X            equ word ptr [bp+6]
PX_XB           equ byte ptr [bp+6]
PX_Y            equ word ptr [bp+8]

;-----------------------------------------------------------------------
; 25e1:000a  Enable writes to the plane of pixel column x (x & 3).
;
;    void x_set_write_plane(unsigned char x);

        public  _x_set_write_plane
_x_set_write_plane proc far
        push bp
        mov  bp,sp
        mov  cl,PX_XB
        and  cl,011b              ;CL = pixel's plane
        mov  ax,0100h + MAP_MASK  ;AL = index in SC of Map Mask reg
        shl  ah,cl                ;set only the bit for the pixel's plane
        mov  dx,SC_INDEX
        out  dx,ax
        pop  bp
        retf
_x_set_write_plane endp

;-----------------------------------------------------------------------
; 25e1:001e  Write a pixel without selecting the plane (see
; x_set_write_plane).
;
;    void x_put_pix_noplane(unsigned x, int y, unsigned char color,
;                           unsigned page_offs);

PN_COLOR        equ byte ptr [bp+10]
PN_PGOFS        equ word ptr [bp+12]

        public  _x_put_pix_noplane
_x_put_pix_noplane proc far
        push bp
        mov  bp,sp
        mov  ax,[_g_x_logical_byte_width]
        mul  PX_Y                 ;offset of pixel's scan line in page
        mov  bx,PX_X
        shr  bx,2                 ;X/4 = offset of pixel in scan line
        add  bx,ax                ;offset of pixel in page
        add  bx,PN_PGOFS          ;offset of pixel in display memory
        mov  ax,SCREEN_SEG
        mov  es,ax
        mov  al,PN_COLOR
        mov  es:[bx],al           ;draw the pixel
        pop  bp
        retf
_x_put_pix_noplane endp

;-----------------------------------------------------------------------
; 25e1:003f  Select the read plane of pixel column x (x & 3).
;
;    void x_set_read_plane(unsigned char x);

        public  _x_set_read_plane
_x_set_read_plane proc far
        push bp
        mov  bp,sp
        mov  ah,PX_XB
        and  ah,011b              ;AH = pixel's plane
        mov  al,READ_MAP          ;AL = index in GC of the Read Map reg
        mov  dx,GC_INDEX
        out  dx,ax
        pop  bp
        retf
_x_set_read_plane endp

;-----------------------------------------------------------------------
; 25e1:0050  Read a pixel without selecting the plane (see
; x_set_read_plane).
;
;    unsigned char x_get_pix_noplane(unsigned x, int y, unsigned page_offs);

GN_PGOFS        equ word ptr [bp+10]

        public  _x_get_pix_noplane
_x_get_pix_noplane proc far
        push bp
        mov  bp,sp
        mov  ax,[_g_x_logical_byte_width]
        mul  PX_Y                 ;offset of pixel's scan line in page
        mov  bx,PX_X
        shr  bx,1
        shr  bx,1                 ;X/4 = offset of pixel in scan line
        add  bx,ax                ;offset of pixel in page
        add  bx,GN_PGOFS          ;offset of pixel in display memory
        mov  ax,SCREEN_SEG
        mov  es,ax
        mov  al,es:[bx]           ;read the pixel's color
        sub  ah,ah                ;convert it to an unsigned int
        pop  bp
        retf
_x_get_pix_noplane endp

        end
