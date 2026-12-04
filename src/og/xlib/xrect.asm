;-----------------------------------------------------------------------
; MODULE XRECT   (Slicks 'N' Slide segment 2579)
;
; Rectangle functions all MODE X 256 Color resolutions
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
; Slicks 'N' Slide variant (reconstructed from the game binary, based on
; XLIB 06 XRECT.ASM):
;  - argument order: the colour / pattern comes before the page offset
;  - RightClip is inclusive (the clipped versions use RightClip+1)
;  - SCREEN_SEG is the constant 0a000h
;  - x_shift_rect reproduces the original's argument mix-up (see below)
;-----------------------------------------------------------------------

include xlib.inc
include xlibvars.inc

        .data
; Plane masks for clipping left and right edges of rectangle. (DS:1b3c)
LeftClipPlaneMask       db      00fh,00eh,00ch,008h
RightClipPlaneMask      db      00fh,001h,003h,007h

        .code

;---------------------------------------------------------------------------
; 2579:0004  Mode X rectangle solid colour fill, clipped to the clip
; rectangle. Fills up to but not including the column at x1 and the row
; at y1.
;
; Based on code originally published in DDJ Mag by M. Abrash
;
;    void x_rect_fill_clipped(int x0, int y0, int x1, int y1,
;                             unsigned char color, unsigned page_offs);
;
; (AX = 1 when the rectangle is completely clipped, else undefined.)

RF_STARTX       equ word ptr [bp+6]
RF_STARTY       equ word ptr [bp+8]
RF_ENDX         equ word ptr [bp+10]
RF_ENDY         equ word ptr [bp+12]
RF_COLOR        equ byte ptr [bp+14]
RF_PAGEBASE     equ word ptr [bp+16]

        public  _x_rect_fill_clipped
_x_rect_fill_clipped proc far
        push bp              ;preserve caller's stack frame
        mov  bp,sp           ;point to local stack frame
        push si              ;preserve caller's register variables
        push di

        mov   dx,[_g_x_top_clip]      ; Compare u.l. Y coord with Top
        mov   cx,[_g_x_bottom_clip]
        mov   ax,RF_STARTY
        mov   bx,RF_ENDY
        cmp   dx,ax
        jle   RFC_CheckBottomClip
        cmp   dx,bx
        jg    RFC_NotVisible
        mov   RF_STARTY,dx

RFC_CheckBottomClip:
        cmp   cx,bx
        jg    RFC_CheckLeftClip
        cmp   cx,ax
        jl    RFC_NotVisible
        mov   RF_ENDY,cx

RFC_CheckLeftClip:
        mov   dx,[_g_x_left_clip]      ; Compare u.l. X coord with Left
        mov   cx,[_g_x_right_clip]
        inc   cx                       ; (RightClip is inclusive)
        mov   ax,RF_STARTX
        mov   bx,RF_ENDX
        shl   dx,2
        shl   cx,2
        cmp   dx,ax
        jle   RFC_CheckRightClip
        cmp   dx,bx
        jg    RFC_NotVisible
        mov   RF_STARTX,dx

RFC_CheckRightClip:
        cmp   cx,bx
        jg    RFClipDone
        cmp   cx,ax
        jl    RFC_NotVisible
        mov   RF_ENDX,cx
        jmp   RFClipDone

RFC_NotVisible:
        mov   ax,1
        pop   di                          ; restore registers
        pop   si
        pop   bp
        retf
_x_rect_fill_clipped endp


;---------------------------------------------------------------------------
; 2579:0061  Mode X rectangle solid colour fill routine (no clipping).
;
; Based on code originally published in DDJ Mag by M. Abrash
;
;    void x_rect_fill(int x0, int y0, int x1, int y1,
;                     unsigned char color, unsigned page_offs);

        public  _x_rect_fill
_x_rect_fill proc far
        push bp              ;preserve caller's stack frame
        mov  bp,sp           ;point to local stack frame
        push si              ;preserve caller's register variables
        push di

RFClipDone:
        cld
        mov  ax,[_g_x_logical_byte_width]
        mul  RF_STARTY           ;offset in page of top rectangle scan line
        mov  di,RF_STARTX
        sar  di,2                ;X/4 = offset of first rectangle pixel in scan
        add  di,ax               ;offset of first rectangle pixel in page
        add  di,RF_PAGEBASE      ;offset of first rectangle pixel in
                                 ; display memory
        mov  ax,SCREEN_SEG       ;point ES:DI to the first rectangle
        mov  es,ax               ; pixel's address
        mov  dx,SC_INDEX         ;set the Sequence Controller Index to
        mov  al,MAP_MASK         ; point to the Map Mask register
        out  dx,al
        inc  dx                  ;point DX to the SC Data register
        mov  si,RF_STARTX
        and  si,0003h                    ;look up left edge plane mask
        mov  bh,LeftClipPlaneMask[si]    ; to clip & put in BH
        mov  si,RF_ENDX
        and  si,0003h                    ;look up right edge plane
        mov  bl,RightClipPlaneMask[si]   ; mask to clip & put in BL

        mov  cx,RF_ENDX                  ;calculate # of addresses across rect
        mov  si,RF_STARTX
        cmp  cx,si
        jle  RF_FillDone                 ;skip if 0 or negative width
        dec  cx
        and  si,not 011b
        sub  cx,si
        sar  cx,2                 ;# of addresses across rectangle to fill - 1
        jnz  RF_MasksSet          ;there's more than one byte to draw
        and  bh,bl                ;there's only one byte, so combine the left
                                  ; and right edge clip masks
RF_MasksSet:
        mov  si,RF_ENDY
        sub  si,RF_STARTY           ;SI = height of rectangle
        jle  RF_FillDone            ;skip if 0 or negative height
        mov  ah,RF_COLOR            ;color with which to fill
        mov  bp,[_g_x_logical_byte_width] ;stack frame isn't needed any more
        sub  bp,cx                  ;distance from end of one scan line to start
        dec  bp                     ; of next
RF_FillRowsLoop:
        push cx                     ;remember width in addresses - 1
        mov  al,bh                  ;put left-edge clip mask in AL
        out  dx,al                  ;set the left-edge plane (clip) mask
        mov  al,ah                  ;put color in AL
        stosb                       ;draw the left edge
        dec  cx                     ;count off left edge byte
        js   RF_FillLoopBottom      ;that's the only byte
        jz   RF_DoRightEdge         ;there are only two bytes
        mov  al,00fh                ;middle addresses drawn 4 pixels at a pop
        out  dx,al                  ;set the middle pixel mask to no clip
        mov  al,ah                  ;put color in AL
        rep  stosb                  ;draw middle addresses four pixels apiece
RF_DoRightEdge:
        mov  al,bl                  ;put right-edge clip mask in AL
        out  dx,al                  ;set the right-edge plane (clip) mask
        mov  al,ah                  ;put color in AL
        stosb                       ;draw the right edge
RF_FillLoopBottom:
        add  di,bp                  ;point to start of the next scan line of
                                    ; the rectangle
        pop  cx                     ;retrieve width in addresses - 1
        dec  si                     ;count down scan lines
        jnz  RF_FillRowsLoop
RF_FillDone:
        pop  di                     ;restore caller's register variables
        pop  si
        pop  bp                     ;restore caller's stack frame
        retf
_x_rect_fill endp



;---------------------------------------------------------------------------
; 2579:00e4  Mode X rectangle 4x4 pattern fill routine, clipped.
;
;    void x_rect_pattern_clipped(int x0, int y0, int x1, int y1,
;                                unsigned char far *pattern, unsigned page_offs);

RP_STARTX       equ word ptr [bp+6]
RP_STARTY       equ word ptr [bp+8]
RP_ENDX         equ word ptr [bp+10]
RP_ENDY         equ word ptr [bp+12]
RP_PATTERN      equ dword ptr [bp+14]
RP_PAGEBASE     equ word ptr [bp+18]
RP_NEXTSCAN     equ word ptr [bp-2]         ; NextScanOffset
RP_ADDRWIDTH    equ word ptr [bp-4]         ; RectAddrWidth
RP_HEIGHT       equ word ptr [bp-6]         ; Height

        public  _x_rect_pattern_clipped
_x_rect_pattern_clipped proc far
        push bp                       ;preserve caller's stack frame
        mov  bp,sp                    ;point to local stack frame
        sub  sp,6                     ;allocate space for local vars
        push si                       ;preserve caller's register variables
        push di
        push ds

        mov   dx,[_g_x_top_clip]      ; Compare u.l. Y coord with Top
        mov   cx,[_g_x_bottom_clip]
        mov   ax,RP_STARTY
        mov   bx,RP_ENDY
        cmp   dx,ax
        jle   RPC_CheckBottomClip
        cmp   dx,bx
        jg    RPC_NotVisible
        mov   RP_STARTY,dx

RPC_CheckBottomClip:
        cmp   cx,bx
        jg    RPC_CheckLeftClip
        cmp   cx,ax
        jl    RPC_NotVisible
        mov   RP_ENDY,cx

RPC_CheckLeftClip:
        mov   dx,[_g_x_left_clip]      ; Compare u.l. X coord with Left
        mov   cx,[_g_x_right_clip]
        inc   cx                       ; (RightClip is inclusive)
        mov   ax,RP_STARTX
        mov   bx,RP_ENDX
        shl   dx,2
        shl   cx,2
        cmp   dx,ax
        jle   RPC_CheckRightClip
        cmp   dx,bx
        jg    RPC_NotVisible
        mov   RP_STARTX,dx

RPC_CheckRightClip:
        cmp   cx,bx
        jg    RPClipDone
        cmp   cx,ax
        jl    RPC_NotVisible
        mov   RP_ENDX,cx
        jmp   RPClipDone

RPC_NotVisible:
        mov   ax,1
        pop   ds
        pop   di                          ; restore registers
        pop   si
        mov   sp,bp
        pop   bp
        retf
_x_rect_pattern_clipped endp

;---------------------------------------------------------------------------
; 2579:0148  Mode X rectangle 4x4 pattern fill routine.
; Upper left corner of pattern is always aligned to a multiple-of-4
; row and column. Works on all VGAs. Uses approach of copying the
; pattern to off-screen display memory, then loading the latches with
; the pattern for each scan line and filling each scan line four
; pixels at a time. Fills up to but not including the column at EndX
; and the row at EndY. No clipping is performed.
;
; Based on code originally published in DDJ Mag by M. Abrash
;
;    void x_rect_pattern(int x0, int y0, int x1, int y1,
;                        unsigned char far *pattern, unsigned page_offs);

        public  _x_rect_pattern
_x_rect_pattern proc far
        push bp                       ;preserve caller's stack frame
        mov  bp,sp                    ;point to local stack frame
        sub  sp,6                     ;allocate space for local vars
        push si                       ;preserve caller's register variables
        push di
        push ds

RPClipDone:
        cld
        mov  ax,SCREEN_SEG            ;point ES to display memory
        mov  es,ax
                                      ;copy pattern to display memory buffer
        lds  si,RP_PATTERN            ;point to pattern to fill with
        mov  di,PATTERN_BUFFER        ;point ES:DI to pattern buffer
        mov  dx,SC_INDEX              ;point Sequence Controller Index to
        mov  al,MAP_MASK              ; Map Mask
        out  dx,al
        inc  dx                       ;point to SC Data register
        mov  cx,4                     ;4 pixel quadruplets in pattern
RP_DownloadPatternLoop:
        mov  al,1                     ;
        out  dx,al                    ;select plane 0 for writes
        movsb                         ;copy over next plane 0 pattern pixel
        dec  di                       ;stay at same address for next plane
        mov  al,2                     ;
        out  dx,al                    ;select plane 1 for writes
        movsb                         ;copy over next plane 1 pattern pixel
        dec  di                       ;stay at same address for next plane
        mov  al,4                     ;
        out  dx,al                    ;select plane 2 for writes
        movsb                         ;copy over next plane 2 pattern pixel
        dec  di                       ;stay at same address for next plane
        mov  al,8                     ;
        out  dx,al                    ;select plane 3 for writes
        movsb                         ;copy over next plane 3 pattern pixel
                                      ; and advance address
        loop RP_DownloadPatternLoop
        pop  ds

        mov  dx,GC_INDEX              ;set the bit mask to select all bits
        mov  ax,00000h+BIT_MASK       ; from the latches and none from
        out  dx,ax                    ; the CPU, so that we can write the
                                      ; latch contents directly to memory
        mov  ax,RP_STARTY             ;top rectangle scan line
        mov  si,ax
        and  si,011b                  ;top rect scan line modulo 4
        add  si,PATTERN_BUFFER        ;point to pattern scan line that
                                      ; maps to top line of rect to draw
        mov  dx,[_g_x_logical_byte_width]
        mul  dx                       ;offset in page of top rect scan line
        mov  di,RP_STARTX
        mov  bx,di
        sar  di,2             ;X/4 = offset of first rectangle pixel in scan
        add  di,ax                    ;offset of first rectangle pixel in page
        add  di,RP_PAGEBASE           ;offset of first rectangle pixel in
                                      ; display memory
        and  bx,0003h                 ;look up left edge plane mask
        mov  ah,LeftClipPlaneMask[bx] ; to clip
        mov  bx,RP_ENDX
        and  bx,0003h                  ;look up right edge plane
        mov  al,RightClipPlaneMask[bx] ; mask to clip
        mov  bx,ax                     ;put the masks in BX

        mov  cx,RP_ENDX                ;calculate # of addresses across rect
        mov  ax,RP_STARTX
        cmp  cx,ax
        jle  RP_FillDone               ;skip if 0 or negative width
        dec  cx
        and  ax,not 011b
        sub  cx,ax
        sar  cx,2                 ;# of addresses across rectangle to fill - 1
        jnz  RP_MasksSet          ;there's more than one pixel to draw
        and  bh,bl                ;there's only one pixel, so combine the left
                                  ; and right edge clip masks
RP_MasksSet:
        mov  ax,RP_ENDY
        sub  ax,RP_STARTY         ;AX = height of rectangle
        jle  RP_FillDone          ;skip if 0 or negative height
        mov  RP_HEIGHT,ax
        mov  ax,[_g_x_logical_byte_width]
        sub  ax,cx                ;distance from end of one scan line to start
        dec  ax                   ; of next
        mov  RP_NEXTSCAN,ax
        mov  RP_ADDRWIDTH,cx      ;remember width in addresses - 1
        mov  dx,SC_INDEX+1        ;point to Sequence Controller Data reg
                                  ; (SC Index still points to Map Mask)
RP_FillRowsLoop:
        mov  cx,RP_ADDRWIDTH      ;width across - 1
        mov  al,es:[si]           ;read display memory to latch this scan
                                  ; line's pattern
        inc  si                   ;point to the next pattern scan line, wrapping
        jnz  short RP_NoWrap      ; back to the start of the pattern if
        sub  si,4                 ; we've run off the end
RP_NoWrap:
        mov  al,bh                ;put left-edge clip mask in AL
        out  dx,al                ;set the left-edge plane (clip) mask
        stosb                     ;draw the left edge (pixels come from latches;
                                  ; value written by CPU doesn't matter)
        dec  cx                   ;count off left edge address
        js   RP_FillLoopBottom    ;that's the only address
        jz   RP_DoRightEdge       ;there are only two addresses
        mov  al,00fh              ;middle addresses drawn 4 pixels at a pop
        out  dx,al                ;set middle pixel mask to no clip
        rep  stosb                ;draw middle addresses four pixels apiece
RP_DoRightEdge:
        mov  al,bl                ;put right-edge clip mask in AL
        out  dx,al                ;set the right-edge plane (clip) mask
        stosb                     ;draw the right edge
RP_FillLoopBottom:
        add  di,RP_NEXTSCAN       ;point to the start of the next scan
                                  ; line of the rectangle
        dec  RP_HEIGHT            ;count down scan lines
        jnz  RP_FillRowsLoop
RP_FillDone:
        mov  dx,GC_INDEX+1        ;restore the bit mask to its default,
        mov  al,0ffh              ; which selects all bits from the CPU
        out  dx,al                ; and none from the latches (the GC
                                  ; Index still points to Bit Mask)

        pop  di                   ;restore caller's register variables
        pop  si
        mov  sp,bp                ;discard storage for local variables
        pop  bp                   ;restore caller's stack frame
        retf
_x_rect_pattern endp

;-----------------------------------------------------------------------
; 2579:0218  Mode X display memory to display memory copy
; routine. Left edge of source rectangle modulo 4 must equal left edge
; of destination rectangle modulo 4. Works on all VGAs. Uses approach
; of reading 4 pixels at a time from the source into the latches, then
; writing the latches to the destination. Copies up to but not
; including the column at SrcEndX and the row at SrcEndY. No
; clipping is performed. Results are not guaranteed if the source and
; destination overlap.
;
; Based on code originally published in DDJ Mag by M. Abrash
;
;    void x_cp_vid_rect(int src_x0, int src_y0, int src_x1, int src_y1,
;                       int dest_x, int dest_y, int src_width,
;                       int dest_width, unsigned src_page_offs,
;                       unsigned dest_page_offs);
; (widths are the bitmap widths in pixels)

CV_SRCX0        equ word ptr [bp+6]
CV_SRCY0        equ word ptr [bp+8]
CV_SRCX1        equ word ptr [bp+10]
CV_SRCY1        equ word ptr [bp+12]
CV_DESTX        equ word ptr [bp+14]
CV_DESTY        equ word ptr [bp+16]
CV_SRCW         equ word ptr [bp+18]
CV_DESTW        equ word ptr [bp+20]
CV_SRCPAGE      equ word ptr [bp+22]
CV_DESTPAGE     equ word ptr [bp+24]
CV_SRCNEXT      equ word ptr [bp-2]         ; SrcNextOffs
CV_DESTNEXT     equ word ptr [bp-4]         ; DestNextOffs
CV_ADDRW        equ word ptr [bp-6]         ; RectAddrW
CV_HEIGHT       equ word ptr [bp-8]         ; Height

        public  _x_cp_vid_rect
_x_cp_vid_rect proc far
        push    bp                  ;preserve caller's stack frame
        mov     bp,sp               ;point to local stack frame
        sub     sp,8                ;allocate space for local vars
        push    si                  ;preserve caller's register variables
        push    di
        push    ds

        cld
        mov     dx,GC_INDEX         ;set the bit mask to select all bits
        mov     ax,00000h+BIT_MASK  ; from the latches and none from
        out     dx,ax               ; the CPU, so that we can write the
                                    ; latch contents directly to memory
        mov     ax,SCREEN_SEG       ;point ES to display memory
        mov     es,ax
        mov     ax,CV_DESTW
        shr     ax,2                ;convert to width in addresses
        mul     CV_DESTY            ;top dest rect scan line
        mov     di,CV_DESTX
        sar     di,2                ;X/4 = offset of first dest rect pixel in
                                    ; scan line
        add     di,ax               ;offset of first dest rect pixel in page
        add     di,CV_DESTPAGE      ;offset of first dest rect pixel
                                    ; in display memory
        mov     ax,CV_SRCW
        sar     ax,2                ;convert to width in addresses
        mul     CV_SRCY0          ;top source rect scan line
        mov     si,CV_SRCX0
        mov     bx,si
        sar     si,2              ;X/4 = offset of first source rect pixel in
                                  ; scan line
        add     si,ax             ;offset of first source rect pixel in page
        add     si,CV_SRCPAGE     ;offset of first source rect
                                  ; pixel in display memory
        and     bx,0003h                  ;look up left edge plane mask
        mov     ah,LeftClipPlaneMask[bx]  ; to clip
        mov     bx,CV_SRCX1
        and     bx,0003h                  ;look up right edge plane
        mov     al,RightClipPlaneMask[bx] ; mask to clip
        mov     bx,ax                     ;put the masks in BX

        mov     cx,CV_SRCX1               ;calculate # of addresses across
        mov     ax,CV_SRCX0               ; rect
        cmp     cx,ax
        jle     CV_CopyDone               ;skip if 0 or negative width
        dec     cx
        and     ax,not 011b
        sub     cx,ax
        sar     cx,2             ;# of addresses across rectangle to copy - 1
        jnz     CV_MasksSet      ;there's more than one address to draw
        and     bh,bl            ;there's only one address, so combine the left
                                 ; and right edge clip masks
CV_MasksSet:
        mov     ax,CV_SRCY1
        sub     ax,CV_SRCY0        ;AX = height of rectangle
        jle     CV_CopyDone        ;skip if 0 or negative height
        mov     CV_HEIGHT,ax
        mov     ax,CV_DESTW
        sar     ax,2               ;convert to width in addresses
        sub     ax,cx              ;distance from end of one dest scan line
        dec     ax                 ; to start of next
        mov     CV_DESTNEXT,ax
        mov     ax,CV_SRCW
        sar     ax,2               ;convert to width in addresses
        sub     ax,cx              ;distance from end of one source scan line
        dec     ax                 ; to start of next
        mov     CV_SRCNEXT,ax
        mov     CV_ADDRW,cx        ;remember width in addresses - 1
        mov     dx,SC_INDEX+1      ;point to Sequence Controller Data reg
                                   ; (SC Index still points to Map Mask)
        mov     ax,es              ;DS=ES=screen segment for MOVS
        mov     ds,ax
CV_CopyRowsLoop:
        mov     cx,CV_ADDRW        ;width across - 1
        mov     al,bh              ;put left-edge clip mask in AL
        out     dx,al              ;set the left-edge plane (clip) mask
        movsb                      ;copy the left edge (pixels go through
                                   ; latches)
        dec     cx                 ;count off left edge address
        js      CV_CopyLoopBottom  ;that's the only address
        jz      CV_DoRightEdge     ;there are only two addresses
        mov     al,00fh            ;middle addresses are drawn 4 pix per go
        out     dx,al              ;set the middle pixel mask to no clip
        rep     movsb              ;draw the middle addresses four pix per go
                                   ; (pixels copied through latches)
CV_DoRightEdge:
        mov     al,bl   ;put right-edge clip mask in AL
        out     dx,al   ;set the right-edge plane (clip) mask
        movsb           ;draw the right edge (pixels copied through
                        ; latches)
CV_CopyLoopBottom:
        add     si,CV_SRCNEXT      ;point to the start of
        add     di,CV_DESTNEXT     ; next source & dest lines
        dec     CV_HEIGHT          ;count down scan lines
        jnz     CV_CopyRowsLoop
CV_CopyDone:
        mov     dx,GC_INDEX+1   ;restore the bit mask to its default,
        mov     al,0ffh         ; which selects all bits from the CPU
        out     dx,al           ; and none from the latches (the GC
                                ; Index still points to Bit Mask)
        pop     ds
        pop     di              ;restore caller's register variables
        pop     si
        mov     sp,bp           ;discard storage for local variables
        pop     bp              ;restore caller's stack frame
        retf
_x_cp_vid_rect  endp

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
; 2579:02dc  Copy a rectangular region of a VGA screen, with x
; coordinates rounded to the nearest byte -- source and destination may
; overlap.
;
;    void x_shift_rect(int SrcLeft, int SrcTop, int SrcRight,
;                      int SrcBottom, int DestLeft, int DestTop,
;                      unsigned ScreenOffs);
;
; ORIGINAL BUG, reproduced: XLIB declared the arguments with an untyped
; TASM "ARG SrcLeft,SrcTop,SrcRight,SrcBottom,DestLeft,DestTop,..." and
; the game's build ended up reading DestLeft from SrcLeft's slot, DestTop
; from SrcTop's slot and ScreenOffs from SrcRight's slot (see the
; disassembly). So in the game this routine copies a rectangle onto
; itself at offset SrcRight. The game never calls it.
;
; This function was written by Matthew MacKenzie
; matm@eng.umd.edu

SR_SRCLEFT      equ word ptr [bp+6]
SR_SRCTOP       equ word ptr [bp+8]
SR_SRCRIGHT     equ word ptr [bp+10]
SR_SRCBOTTOM    equ word ptr [bp+12]
SR_DESTLEFT     equ word ptr [bp+6]         ; (sic, see above)
SR_DESTTOP      equ word ptr [bp+8]         ; (sic)
SR_SCREENOFFS   equ word ptr [bp+10]        ; (sic)
SR_WIDTH        equ word ptr [bp-2]         ; width_temp

        public  _x_shift_rect
_x_shift_rect proc far
        push bp
        mov bp, sp
        sub sp, 2
        push si
        push di
        push ds

        ; find values for width & x motion
        mov si, SR_SRCLEFT  ; source x in bytes
        sar si, 2

        mov di, SR_DESTLEFT ; destination x in bytes
        sar di, 2

        mov bx, SR_SRCRIGHT ; right edge of source in bytes, rounded up
        add bx, 3
        sar bx, 2
        sub bx, si
        mov ax, bx          ; width - 1
        inc bx              ; we'll use this as an offset for moving up or down
        mov SR_WIDTH, bx

        cld                 ; by default, strings increment

        cmp si, di
        jge SR_MovingLeft

; we're moving our rectangle right, so we copy it from right to left
        add si, ax          ; source & destination will start on the right edge
        add di, ax
        neg bx
        std                 ; strings decrement

SR_MovingLeft:

; find values for height & y motion
        mov cx, [_g_x_logical_byte_width] ; bytes to move to advance one line
        mov ax, SR_SRCTOP
        mov dx, SR_DESTTOP  ; default destination y
        cmp ax, dx
        jge SR_MovingUp

; we're moving our rectangle down, so we copy it from bottom to top
        mov ax, SR_SRCBOTTOM ; source starts at bottom
        add dx, ax          ; add (height - 1) to destination y
        sub dx, SR_SRCTOP
        neg cx              ; advance up screen rather than down

SR_MovingUp:
        push dx             ; save destination y during multiply
        mul [_g_x_logical_byte_width]
        add si, ax          ; add y in bytes to source
        pop ax              ; restore destination y
        mul [_g_x_logical_byte_width]
        add di, ax          ; add y in bytes to destination

        sub cx, bx          ; final value for moving up or down

        add si, SR_SCREENOFFS ; source & destination are on the same screen
        add di, SR_SCREENOFFS

        mov dx, SC_INDEX    ; set map mask to all four planes
        mov ax, 00f02h
        out dx, ax

        mov dx, GC_INDEX    ; set bit mask to take data from latches
        mov ax, BIT_MASK    ;  rather than CPU
        out dx, ax

        mov ax, SCREEN_SEG  ; source and destination are VGA memory
        mov es, ax
        mov ds, ax

        mov ah, byte ptr SR_WIDTH ; width in bytes should fit in 8 bits

        mov bx, SR_SRCBOTTOM ; height - 1
        sub bx, SR_SRCTOP

        mov dx, cx          ; bytes to add to advance one line

        xor ch, ch          ; ready to rock

SR_LineLoop:
        mov cl, ah          ; load width in bytes
        rep movsb           ; move 4 pixels at a time using latches (YOW!)

        add si, dx          ; advance source by one line
        add di, dx          ; advance destination by one line

        dec bx              ; line counter
        jge SR_LineLoop     ; 0 still means one more to go

        mov dx, GC_INDEX + 1; set bit mask to take data from CPU (normal setting)
        mov al, 0ffh
        out dx, al

; kick
        pop ds
        pop di
        pop si
        mov sp, bp
        pop bp
        retf
_x_shift_rect endp

        end
