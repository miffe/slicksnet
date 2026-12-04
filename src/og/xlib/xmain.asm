;-----------------------------------------------------------------------
; MODULE XMAIN   (Slicks 'N' Slide segment 25ee)
;
; Initialization, panning and split screen functions for all MODE X 256
; Color resolutions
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
; MODIFICATIONS:
;  26-9-92:          Pel panning code added
;  Dates forgotten:  Numerous ;^)
;  05-10-93:         Timer synchronized vsync handling extensions
;                      and tripple buffering - Tore Jahn Bastiansen
;                      (toreba@ifi.uio.no) for the
;
; Slicks 'N' Slide variant (reconstructed from the game binary, based on
; XLIB 06 / 6.1 XMAIN.ASM):
;  - no VsyncPaletteBuffer after the parameter block; _SCREEN_SEG word
;    variable (XLIB 6.1) used by clear_vram / x_set_mode only
;  - RightClip defaults to ScrnLogicalByteWidth-1 (inclusive)
;  - x_set_mode resets the mouse driver and sets its range (INT 33h)
;  - clear_vram is far and public (x_clear_vram_vsync)
;  - x_text_mode restores the video mode in g_x_text_video_mode
;  - x_set_start_addr removed; its body remains as x_page_flip's tail
;  - variables renamed to the project's g_x_* names (old XLIB name in
;    the comment)
;-----------------------------------------------------------------------

include xlib.inc

        .data

        public  _g_x_mode_tables
        public  _g_x_curr_mode, _g_x_in_graphics, _g_x_phys_byte_width
        public  _g_x_phys_pixel_width, _g_x_phys_height, _g_x_error
        public  _g_x_split_active, _g_x_doublebuffer_active
        public  _g_x_triplebuffer_active, _g_x_split_scanline
        public  _g_x_split_visible_height, _g_x_page0_offs, _g_x_page1_offs
        public  _g_x_page2_offs, _g_x_nonvisual_offs
        public  _g_x_logical_byte_width, _g_x_logical_pixel_width
        public  _g_x_logical_height, _g_x_max_scroll_x, _g_x_max_scroll_y
        public  _g_x_visible_page_idx, _g_x_visible_page_offs
        public  _g_x_hidden_page_offs, _g_x_waiting_page_offs
        public  _g_x_top_clip, _g_x_bottom_clip, _g_x_left_clip
        public  _g_x_right_clip, _g_x_phys_start_byte_x
        public  _g_x_phys_start_pixel_x, _g_x_phys_start_y
        public  _g_x_vsync_handler_active, _g_x_vsync_flip_pending
        public  _g_x_vsync_start_lo, _g_x_vsync_start_hi, _g_x_vsync_pel_pan
        public  _g_x_screen_seg, _g_x_pel_pan_table, _g_x_double_scan
        public  _g_x_text_video_mode, _g_x_mouse_x_scale

        extrn   _g_mouse_buttons:byte           ; joymouse (DS:22c4)

; Mode X CRTC register tweaks for various resolutions (DS:1b44)

X256Y200 label word
        db      0e3h    ; dot clock
        db      8       ; Number of CRTC Registers to update
        dw      05f00h  ; horz total
        dw      03f01h  ; horz displayed
        dw      04202h  ; start horz blanking
        dw      09f03h  ; end horz blanking
        dw      04c04h  ; start h sync
        dw      00005h  ; end h sync
        dw      00014h  ; turn off dword mode
        dw      0e317h  ; turn on byte mode
        dw      256
        dw      200

X256Y240 label word
        db      0e3h    ; dot clock
        db      16      ; Number of CRTC Registers to update
        dw      05f00h  ; horz total
        dw      03f01h  ; horz displayed
        dw      04202h  ; start horz blanking
        dw      09f03h  ; end horz blanking
        dw      04c04h  ; start h sync
        dw      00005h  ; end h sync
        dw      00d06h  ; vertical total
        dw      03e07h  ; overflow (bit 8 of vertical counts)
        dw      04109h  ; cell height (2 to double-scan)
        dw      0ea10h  ; v sync start
        dw      0ac11h  ; v sync end and protect cr0-cr7
        dw      0df12h  ; vertical displayed
        dw      00014h  ; turn off dword mode
        dw      0e715h  ; v blank start
        dw      00616h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      256
        dw      240

X320Y200 label  word
        db      00      ; 0e3h    ; dot clock
        db      02      ; Number of CRTC Registers to update
        dw      00014h  ; turn off dword mode
        dw      0e317h  ; turn on byte mode
        dw      320     ; width
        dw      200     ; height

X320Y240 label  word
        db      0e3h    ; dot clock
        db      10      ; Number of CRTC Registers to update
        dw      00d06h  ; vertical total
        dw      03e07h  ; overflow (bit 8 of vertical counts)
        dw      04109h  ; cell height (2 to double-scan)
        dw      0ea10h  ; v sync start
        dw      0ac11h  ; v sync end and protect cr0-cr7
        dw      0df12h  ; vertical displayed
        dw      00014h  ; turn off dword mode
        dw      0e715h  ; v blank start
        dw      00616h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      320     ; width
        dw      240     ; height

X360Y200 label  word
        db      0e7h    ; dot clock
        db      08      ; Number of CRTC Registers to update
        dw      06b00h  ; horz total
        dw      05901h  ; horz displayed
        dw      05a02h  ; start horz blanking
        dw      08e03h  ; end horz blanking
        dw      05e04h  ; start h sync
        dw      08a05h  ; end h sync
        dw      00014h  ; turn off dword mode
        dw      0e317h  ; turn on byte mode
        dw      360     ; width
        dw      200     ; height

X360Y240  label word
        db      0e7h    ; dot clock
        db      17      ; Number of CRTC Registers to update
        dw      06b00h  ; horz total
        dw      05901h  ; horz displayed
        dw      05a02h  ; start horz blanking
        dw      08e03h  ; end horz blanking
        dw      05e04h  ; start h sync
        dw      08a05h  ; end h sync
        dw      00d06h  ; vertical total
        dw      03e07h  ; overflow (bit 8 of vertical counts)
        dw      04109h  ; cell height (2 to double-scan)
        dw      0ea10h  ; v sync start
        dw      0ac11h  ; v sync end and protect cr0-cr7
        dw      0df12h  ; vertical displayed
        dw      02d13h  ; offset;
        dw      00014h  ; turn off dword mode
        dw      0e715h  ; v blank start
        dw      00616h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      360
        dw      240

X376Y282 label word
        db      0e7h
        db      18
        dw      06e00h  ; horz total
        dw      05d01h  ; horz displayed
        dw      05e02h  ; start horz blanking
        dw      09103h  ; end horz blanking
        dw      06204h  ; start h sync
        dw      08f05h  ; end h sync
        dw      06206h  ; vertical total
        dw      0f007h  ; overflow
        dw      06109h  ; cell height
        dw      0310fh  ;
        dw      03710h  ; v sync start
        dw      08911h  ; v sync end and protect cr0-cr7
        dw      03312h  ; vertical displayed
        dw      02f13h  ; offset
        dw      00014h  ; turn off dword mode
        dw      03c15h  ; v blank start
        dw      05c16h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      376
        dw      282

; NOTE (original XLIB bug, kept): the register count says 8 but 9 pairs
; follow, so x_set_mode would read 0e317h as the width. Mode unused.
X256Y400 label word
        db      0e3h    ; dot clock
        db      8       ; Number of CRTC Registers to update
        dw      05f00h  ; horz total
        dw      03f01h  ; horz displayed
        dw      04202h  ; start horz blanking
        dw      09f03h  ; end horz blanking
        dw      04c04h  ; start h sync
        dw      00005h  ; end h sync
        dw      04009h  ; cell height
        dw      00014h  ; turn off dword mode
        dw      0e317h  ; turn on byte mode
        dw      256
        dw      400

X256Y480 label word
        db      0e3h    ; dot clock
        db      16      ; Number of CRTC Registers to update
        dw      05f00h  ; horz total
        dw      03f01h  ; horz displayed
        dw      04202h  ; start horz blanking
        dw      09f03h  ; end horz blanking
        dw      04c04h  ; start h sync
        dw      00005h  ; end h sync
        dw      00d06h  ; vertical total
        dw      03e07h  ; overflow (bit 8 of vertical counts)
        dw      04009h  ; cell height (2 to double-scan)
        dw      0ea10h  ; v sync start
        dw      0ac11h  ; v sync end and protect cr0-cr7
        dw      0df12h  ; vertical displayed
        dw      00014h  ; turn off dword mode
        dw      0e715h  ; v blank start
        dw      00616h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      256
        dw      480

X320Y400 label  word
        db      0e3h    ; dot clock
        db      03      ; Number of CRTC Registers to update
        dw      04009h  ; cell height
        dw      00014h  ; turn off dword mode
        dw      0e317h  ; turn on byte mode
        dw      320     ; width
        dw      400     ; height

X320Y480 label  word
        db      0e3h    ; dotclock
        db      10      ; Number of CRTC Registers to update
        dw      00d06h  ; vertical total
        dw      03e07h  ; overflow (bit 8 of vertical counts)
        dw      04009h  ; cell height (2 to double-scan)
        dw      0ea10h  ; v sync start
        dw      0ac11h  ; v sync end and protect cr0-cr7
        dw      0df12h  ; vertical displayed
        dw      00014h  ; turn off dword mode
        dw      0e715h  ; v blank start
        dw      00616h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      320     ; width
        dw      480     ; height

X360Y400 label  word
        db      0e7h    ; dot clock
        db      09      ; Number of CRTC Registers to update
        dw      06b00h  ; horz total
        dw      05901h  ; horz displayed
        dw      05a02h  ; start horz blanking
        dw      08e03h  ; end horz blanking
        dw      05e04h  ; start h sync
        dw      08a05h  ; end h sync
        dw      04009h  ; cell height
        dw      00014h  ; turn off dword mode
        dw      0e317h  ; turn on byte mode
        dw      360     ; width
        dw      400     ; height

X360Y480  label word
        db      0e7h
        db      17
        dw      06b00h  ; horz total
        dw      05901h  ; horz displayed
        dw      05a02h  ; start horz blanking
        dw      08e03h  ; end horz blanking
        dw      05e04h  ; start h sync
        dw      08a05h  ; end h sync
        dw      00d06h  ; vertical total
        dw      03e07h  ; overflow
        dw      04009h  ; cell height
        dw      0ea10h  ; v sync start
        dw      0ac11h  ; v sync end and protect cr0-cr7
        dw      0df12h  ; vertical displayed
        dw      02d13h  ; offset
        dw      00014h  ; turn off dword mode
        dw      0e715h  ; v blank start
        dw      00616h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      360
        dw      480

X360Y360  label word
        db      0e7h
        db      15
        dw      06b00h  ; horz total
        dw      05901h  ; horz displayed
        dw      05a02h  ; start horz blanking
        dw      08e03h  ; end horz blanking
        dw      05e04h  ; start h sync
        dw      08a05h  ; end h sync
        dw      04009h  ; cell height
        dw      08810h  ; v sync start
        dw      08511h  ; v sync end and protect cr0-cr7
        dw      06712h  ; vertical displayed
        dw      02d13h  ; offset
        dw      00014h  ; turn off dword mode
        dw      06d15h  ; v blank start
        dw      0ba16h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      360
        dw      360

X376Y308 label word
        db      0e7h
        db      18
        dw      06e00h  ; horz total
        dw      05d01h  ; horz displayed
        dw      05e02h  ; start horz blanking
        dw      09103h  ; end horz blanking
        dw      06204h  ; start h sync
        dw      08f05h  ; end h sync
        dw      06206h  ; vertical total
        dw      00f07h  ; overflow
        dw      04009h  ;
        dw      0310fh  ;
        dw      03710h  ; v sync start
        dw      08911h  ; v sync end and protect cr0-cr7
        dw      03312h  ; vertical displayed
        dw      02f13h  ; offset
        dw      00014h  ; turn off dword mode
        dw      03c15h  ; v blank start
        dw      05c16h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      376
        dw      308

X376Y564 label word
        db      0e7h
        db      18
        dw      06e00h  ; horz total
        dw      05d01h  ; horz displayed
        dw      05e02h  ; start horz blanking
        dw      09103h  ; end horz blanking
        dw      06204h  ; start h sync
        dw      08f05h  ; end h sync
        dw      06206h  ; vertical total
        dw      0f007h  ; overflow
        dw      06009h  ;
        dw      0310fh  ;
        dw      03710h  ; v sync start
        dw      08911h  ; v sync end and protect cr0-cr7
        dw      03312h  ; vertical displayed
        dw      02f13h  ; offset
        dw      00014h  ; turn off dword mode
        dw      03c15h  ; v blank start
        dw      05c16h  ; v blank end
        dw      0e317h  ; turn on byte mode
        dw      376
        dw      564

LAST_X_MODE     equ    13
_g_x_mode_tables label word     ; Mode X tweak table (DS:1d28, ModeTable)
        dw      offset X320Y200 ; 0
        dw      offset X320Y240 ; 1
        dw      offset X360Y200 ; 2
        dw      offset X360Y240 ; 3
        dw      offset X376Y282 ; 4
        dw      offset X320Y400 ; 5
        dw      offset X320Y480 ; 6
        dw      offset X360Y400 ; 7
        dw      offset X360Y480 ; 8
        dw      offset X360Y360 ; 9
        dw      offset X376Y308 ; 10
        dw      offset X376Y564 ; 11
        dw      offset X256Y200 ; 12
        dw      offset X256Y240 ; 13


; Parameter block (DS:1d44..1d94), cleared by x_set_mode

PARAMS label byte

_g_x_curr_mode            dw 0  ; CurrXMode: current graphics mode index
_g_x_in_graphics          db 0  ; InGraphics: flag indicating graphics activity
_g_x_phys_byte_width      dw 0  ; ScrnPhysicalByteWidth
_g_x_phys_pixel_width     dw 0  ; ScrnPhysicalPixelWidth
_g_x_phys_height          dw 0  ; ScrnPhysicalHeight
_g_x_error                db 0  ; ErrorValue: set after function calls

_g_x_split_active         db 0  ; SplitScrnActive
_g_x_doublebuffer_active  dw 0  ; DoubleBufferActive
_g_x_triplebuffer_active  dw 0  ; TrippleBufferActive

_g_x_split_scanline       dw 0  ; SplitScrnScanLine: split screen's start line
_g_x_split_visible_height dw 0  ; SplitScrnVisibleHeight

SplitScrnOffs             dw 0  ; Offset in video ram of Split Screen
                                ; (always 0)
_g_x_page0_offs           dw 0  ; Page0_Offs: offset of main virtual screen
                                ; (= first byte after the split screen)
_g_x_page1_offs           dw 0  ; Page1_Offs: second virtual screen
_g_x_page2_offs           dw 0  ; Page2_Offs: third virtual screen

_g_x_nonvisual_offs       dw 0  ; NonVisual_Offs: first byte of non visible ram
_g_x_logical_byte_width   dw 0  ; ScrnLogicalByteWidth
_g_x_logical_pixel_width  dw 0  ; ScrnLogicalPixelWidth
_g_x_logical_height       dw 0  ; ScrnLogicalHeight

_g_x_max_scroll_x         dw 0  ; MaxScrollX
_g_x_max_scroll_y         dw 0  ; MaxScrollY

_g_x_visible_page_idx     dw 0  ; VisiblePageIdx

_g_x_visible_page_offs    dw 0  ; VisiblePageOffs  \ PageAddrTable
_g_x_hidden_page_offs     dw 0  ; HiddenPageOffs    |
_g_x_waiting_page_offs    dw 0  ; WaitingPageOffs  /

_g_x_top_clip             dw 0  ; TopClip      Clipping Rectangle
_g_x_bottom_clip          dw 0  ; BottomClip
_g_x_left_clip            dw 0  ; LeftClip     Left/Right in bytes
_g_x_right_clip           dw 0  ; RightClip
_g_x_phys_start_byte_x    dw 0  ; PhysicalStartByteX
_g_x_phys_start_pixel_x   dw 0  ; PhysicalStartPixelX
_g_x_phys_start_y         dw 0  ; PhysicalStartY

_g_x_vsync_handler_active dw 0  ; VsyncHandlerActive
MouseRefreshFlag          dw 0
MouseVsyncHandler         dd 0
_g_x_vsync_flip_pending   dw 0  ; StartAddressFlag
_g_x_vsync_start_lo       dw 0  ; WaitingStartLow
_g_x_vsync_start_hi       dw 0  ; WaitingStartHigh
_g_x_vsync_pel_pan        dw 0  ; WaitingPelPan
VsyncPaletteStart         dw 0
VsyncPaletteCount         dw 0

PARAM_COUNT equ ($-PARAMS)      ; 51h

_g_x_screen_seg           dw 0a000h     ; _SCREEN_SEG

; Pelpan values for 0,1,2,3 pixel panning to the left, respectively
_g_x_pel_pan_table        db 000h,002h,004h,006h        ; PelPanMask

_g_x_double_scan          db 0  ; DoubleScanFlag: double scanned mode

; Not XLIB: game variables at DS:22a0 / DS:22c5 only used here.
_g_x_text_video_mode      db 3  ; video mode restored by x_text_mode
_g_x_mouse_x_scale        db 1  ; set by x_set_mode: 2 if the mouse driver
                                ; centres the cursor at x > 240 after a
                                ; reset in mode 13h (640-wide coords)

        .code

;-------------------------------------------------------------------------
; 25ee:0000  Local Logical Screen Width setting function (SetLogicalScrWidth)
; Far, register interface (not C callable):
;   cx = Required Logical Width, bx = physical pixel width
;
; WARNING: no registers are preserved

        public  _x_set_logical_width_internal
_x_set_logical_width_internal proc far
        mov   dx,CRTC_INDEX
        mov   al,CRTC_OFFSET
        out   dx,al
        inc   dx

        mov   ax,cx
        cmp   ax,[_g_x_phys_pixel_width]  ; Is logical width >= physical width
        jge   L_x_set_logical_width_internal_ValidLogicalWidth         ; yes - continue
        mov   ax,bx                       ; no - set logical width = physical

L_x_set_logical_width_internal_ValidLogicalWidth:
        shr   ax,3
        out   dx,al

        ; The EXACT logical pixel width may not have been possible since
        ; it should be divisible by 8. Round down to the closest possible
        ; width and update the status variables

        shl   ax,1
        mov   bx,ax
        mov   [_g_x_logical_byte_width],ax ; Store the byte width of virtual
        sub   ax,1                         ; screen
        mov   [_g_x_right_clip],ax        ; Set default Right clip column
        add   ax,1                        ;  (inclusive)
        sub   ax,[_g_x_phys_byte_width]   ; Calculate and store Max X position
        shl   ax,2                        ; of physical screen in virtual
        mov   [_g_x_max_scroll_x],ax      ; screen in pixels
        mov   ax,bx                       ; set ax to byte width of virt scrn
        shl   ax,2                        ; convert to pixels
        mov   [_g_x_logical_pixel_width],ax ; store virt scrn pixel width
        mov   cx,ax                       ; save ax (return value)

        ; calculate no. non split screen rows in video ram

        mov   ax,0ffffh                ; cx = Maximum video ram offset
        sub   dx,dx                    ; DX:AX is divide operand,  set DX = 0
        div   bx                       ; divide ax by ScrnLogicalByteWidth
        mov   [_g_x_logical_height],ax ; Save Screen Logical Height
        mov   [_g_x_bottom_clip],ax    ; Set default bottom clip row
        sub   ax,[_g_x_phys_height]    ; Update the maximum Y position of
        mov   [_g_x_max_scroll_y],ax   ; Physical screen in logical screen
        mov   ax,cx                    ; restore ax (return value)

        ; calculate initial NonVisual
        mov   ax,[_g_x_logical_byte_width]
        mul   [_g_x_phys_height]
        mov   [_g_x_nonvisual_offs],ax
        sub   ax,ax
        mov   [_g_x_top_clip],ax
        mov   [_g_x_left_clip],ax
        retf
_x_set_logical_width_internal endp

;-------------------------------------------------------------------------
; 25ee:0062  Clear all video ram (all planes) after the end of a vertical
; retrace (clear_vram).
;
;    void x_clear_vram_vsync(void);

        public  _x_clear_vram_vsync
_x_clear_vram_vsync proc far
        push  di
        mov   dx,SC_INDEX
        mov   ax,0f02h
        out   dx,ax               ; enable writes to all four planes
        mov   ax,[_g_x_screen_seg]  ; now clear all display memory, 8 pixels
        mov   es,ax               ; at a time
        sub   di,di               ; point ES:DI to display memory

        WaitVsyncEnd

        sub   ax,ax               ; clear to zero-value pixels
        mov   cx,0FFFFh           ; # of words in display memory
        rep   stosw               ; clear all of display memory
        pop   di
        retf
_x_clear_vram_vsync endp


;-----------------------------------------------------------------------
; 25ee:0087  Mode X graphics mode set with a virtual screen
;   logical screen width.
;
;    void x_set_mode(int mode, int WidthInPixels);
;
; (XLIB returned the virtual width; here AX is left over from the last
;  INT 33h call, so the result is meaningless.)
;
; Also resets the mouse driver: g_mouse_buttons = button count (0 if no
; driver), g_x_mouse_x_scale = 2 if the reset cursor x is > 240, and sets
; the mouse range to the physical screen.
;
; Written by Themie Gouthas,
; parts adapted from M. Abrash code.
;------------------------------------------------------------------------
SM_MODE         equ word ptr [bp+6]
SM_WIDTH        equ word ptr [bp+8]

        public  _x_set_mode
_x_set_mode proc far
        push  bp      ;preserve caller's stack frame
        mov   bp,sp

        push  si      ;preserve C register vars
        push  di      ; (don't count on BIOS preserving anything)

        cld
        mov   ax,ds
        mov   es,ax
        mov   di,offset PARAMS
        xor   ax,ax
        mov   cx,PARAM_COUNT
        rep   stosb

        mov   cx,SM_MODE
        cmp   cx,LAST_X_MODE        ; have we selected a valid mode
        jle   L_x_set_mode_ValidMode           ; Yes !

        mov   [_g_x_in_graphics],FALSE ; No return -1
        mov   ax,-1
        pop   di
        pop   si
        pop   bp
        retf

L_x_set_mode_ValidMode:

        mov   [_g_x_curr_mode],cx
        mov   [_g_x_in_graphics],TRUE

        xor   al,al
        cmp   cx,3
        jg    L_x_set_mode_SetDoubleScanFlag
        mov   al,TRUE
L_x_set_mode_SetDoubleScanFlag:
        mov   [_g_x_double_scan],al
        push  cx                    ; some bios's dont preserve cx

        push  cs
        call  near ptr _x_clear_vram_vsync

        mov   ax,13h                ; let the BIOS set standard 256-color
        int   10h                   ;  mode (320x200 linear)

        push  bx
        push  ax
        mov   ax,0                  ; reset mouse driver
        int   33h
        and   ax,bx                 ; AX = -1 if installed, BX = buttons
        mov   [_g_mouse_buttons],al
        jz    L_x_set_mode_NoMouse
        mov   ax,3                  ; get cursor position
        int   33h
        mov   al,1
        cmp   cx,0f0h
        jle   L_x_set_mode_MouseScaleSet
        mov   al,2
L_x_set_mode_MouseScaleSet:
        mov   [_g_x_mouse_x_scale],al
L_x_set_mode_NoMouse:
        pop   ax
        pop   bx
        pop   cx

        mov   dx,SC_INDEX
        mov   ax,0604h
        out   dx,ax                 ; disable chain4 mode
        mov   ax,0100h
        out   dx,ax                 ; synchronous reset while setting Misc
                                    ;  Output for safety, even though clock
                                    ;  unchanged

        mov   bx,offset _g_x_mode_tables
        shl   cx,1
        add   bx,cx
        mov   si, word ptr [bx]
        lodsb

        or    al,al
        jz    L_x_set_mode_DontSetDot
        mov   dx,MISC_OUTPUT
        out   dx,al               ; select the dot clock and Horiz
                                  ;  scanning rate
        WaitVsyncStart            ; (game addition)
L_x_set_mode_DontSetDot:
        mov   dx,SC_INDEX
        mov   ax,0300h
        out   dx,ax               ; undo reset (restart sequencer)


        mov   dx,CRTC_INDEX       ; reprogram the CRT Controller
        mov   al,11h              ; VSync End reg contains register write
        out   dx,al               ; protect bit
        inc   dx                  ; CRT Controller Data register
        in    al,dx               ; get current VSync End register setting
        and   al,07fh             ; remove write protect on various
        out   dx,al               ; CRTC registers
        dec   dx                  ; CRT Controller Index
        cld
        xor   cx,cx
        lodsb
        mov   cl,al

L_x_set_mode_SetCRTParmsLoop:
        lodsw                     ; get the next CRT Index/Data pair
        out   dx,ax               ; set the next CRT Index/Data pair
        loop  L_x_set_mode_SetCRTParmsLoop

        mov   dx,SC_INDEX
        mov   ax,0f02h
        out   dx,ax               ; enable writes to all four planes
        mov   ax,[_g_x_screen_seg]  ; now clear all display memory, 8 pixels
        mov   es,ax               ; at a time
        sub   di,di               ; point ES:DI to display memory
        sub   ax,ax               ; clear to zero-value pixels
        mov   cx,8000h            ; # of words in display memory
        rep   stosw               ; clear all of display memory

        ;  Set pysical screen dimensions

        lodsw                               ; Load scrn pixel width
        mov   [_g_x_phys_pixel_width],ax    ;  from tweak table and store
        mov   [_g_x_split_scanline],ax      ; No splitscrn ==
                                            ; splitscrn=PhysicalscrnHeight
        mov   bx,ax                         ; Copy width for later use
        shr   ax,2                          ; Convert to byte width
        mov   [_g_x_phys_byte_width],ax     ; Store for later use
        lodsw                               ; Load Screen Phys. Height
        mov   [_g_x_phys_height],ax         ; Store for later use


        ;  Mode X is set, now set the required logical page width.

        mov   cx,SM_WIDTH

        push  cs
        call  near ptr _x_set_logical_width_internal

        mov   cx,0                  ; mouse vertical range 0..height
        mov   ax,[_g_x_phys_height]
        mov   dx,ax
        mov   ax,8
        int   33h
        mov   cx,0                  ; mouse horizontal range 0..width
        mov   ax,[_g_x_phys_pixel_width]
        mov   dx,ax
        mov   ax,9
        int   33h

        pop   di      ;restore C register vars
        pop   si
        pop   bp      ;restore caller's stack frame
        retf
_x_set_mode endp

;----------------------------------------------------------------------
; 25ee:0185  Mode X (256 color mode) set default access video plane
;
;    void x_select_default_plane(unsigned char plane);
;
; Enables Read/Write access to a plane using general memory access
; methods
;
; Written by Themie Gouthas
;----------------------------------------------------------------------
SDP_PLANE       equ byte ptr [bp+6]

        public  _x_select_default_plane
_x_select_default_plane proc far
        push bp
        mov  bp,sp       ; set up stack frame
        mov  cl,SDP_PLANE

        ; SELECT WRITE PLANE
        and  cl,011b              ;CL = plane
        mov  ax,0100h + MAP_MASK  ;AL = index in SC of Map Mask reg
        shl  ah,cl                ;set only the bit for the required
                                  ; plane to 1
        mov  dx,SC_INDEX          ;set the Map Mask to enable only the
        out  dx,ax                ; pixel's plane

        ; SELECT READ PLANE
        mov  ah,cl                ;AH = plane
        mov  al,READ_MAP          ;AL = index in GC of the Read Map reg
        mov  dx,GC_INDEX          ;set the Read Map to read the pixel's
        out  dx,ax                ; plane

        pop  bp
        retf
_x_select_default_plane endp


;----------------------------------------------------------------------
; 25ee:01a1  Mode X (256 color mode) Set Mode X split screen starting row
; The split screen resides on the bottom half of the screen and has a
; starting address of A000:0000
;
;    void x_set_splitscreen(int line);
;
; Updates Page0_Offs to reflect the existence of the split screen region
; ie _MainScrnOffset is set to the offset of the first pixel beyond the split
; screen region
;
; Written by Themie Gouthas
;----------------------------------------------------------------------
SS_LINE         equ word ptr [bp+6]

        public  _x_set_splitscreen
_x_set_splitscreen proc far
        push bp
        mov  bp,sp       ; set up stack frame
        push si

        xor  si,si       ; si=0 -> x virtual page start coord

        cmp  [_g_x_doublebuffer_active],0
        jne   L_x_set_splitscreen_error

        cmp  [_g_x_split_active],0
        je   L_x_set_splitscreen_NotPreviouslyCalled

L_x_set_splitscreen_error:
        mov  [_g_x_error],X_ERROR
        pop  si
        pop  bp          ; Return if previously called
        retf

L_x_set_splitscreen_NotPreviouslyCalled:

        ; Turn on split screen pal pen suppression, so the split screen
        ; wo'nt be subject to pel panning as is the non split screen portion.

        mov  dx,INPUT_STATUS_0
        in   al,dx                  ; Reset the AC Index/Data toggle to
                                    ;  index state
        mov  al,AC_MODE_CONTROL+20h ; Bit 5 set to prevent screen blanking
        mov  dx,AC_INDEX            ; Point AC to Index/Data register
        out  dx,al
        inc  dx                     ; Point to AC Data reg (for reads only)
        in   al,dx                  ; Get the current AC Mode Control reg
        or   al,20h                 ; Enable split scrn Pel panning suppress.
        dec  dx                     ; Point to AC Index/Data reg (for writes only)
        out  dx,al                  ; Write the new AC Mode Control setting
                                    ;  with split screen pel panning
                                    ;  suppression turned on

        ; NOTE (original XLIB bug, kept): AX holds the AC mode control
        ; value here, not 0.
        mov  [_g_x_phys_start_byte_x],ax  ; Set the Phisical screen start
        mov  [_g_x_phys_start_pixel_x],ax ; offset within virtual screen
        mov  [_g_x_phys_start_y],ax
        mov  [_g_x_split_active],TRUE
        mov  ax,SS_LINE
        jns  L_x_set_splitscreen_NotNeg    ; Check that Split Scrn start scan line is +ve
                         ; (always taken: flags are from "dec dx")
        mov  ax,0        ; Since -ve set to 0

L_x_set_splitscreen_NotNeg:
        mov  [_g_x_split_scanline],ax   ; save the scanline

        or    [_g_x_double_scan],0
        jz    L_x_set_splitscreen_NotDoubleScanned
        shl   ax,1
        dec   ax
L_x_set_splitscreen_NotDoubleScanned:
                              ; Mode X 200 and 240 line modes are actually
                              ; 400 and 480 lines that are double scanned
                              ; so for start scanline multiply required ModeX
                              ; scan line by 2 if its a double scanned mode

        mov  bx,ax            ; save the scanline

        WaitVsyncStart        ; wait for vertical retrace

        cli                   ; Dont allow register setting to be interrupted
        mov  dx,CRTC_INDEX
        mov  ah,bl
        mov  al,LINE_COMPARE
        out  dx,ax            ; Bits 7-0 of the split screen scan line

        mov  ah,bh
        and  ah,1
        shl  ah,4
        mov  al,OVERFLOW     ; Bit 4 of overflow register = Bit 8 of split
        out  dx,al           ; screen scan line,
        inc  dx              ; So using readability of VGA registers
        in   al,dx           ; Read the OVERFLOW register, and set the
        and  al, not 10h     ; bit corresponding to Bit 8 (above)
        or   al,ah
        out  dx,al

        dec  dx
        mov  ah,bh
        and  ah,2
        ror  ah,3
        mov  al,MAX_SCAN_LINE  ; Bit 6 of max scan line register =
        out  dx,al             ; Bit 9 of split screen scan line
        inc  dx                ; As we did before, update the apropriate
        in   al,dx             ; bit without disturbing the rest
        and  al, not 40h
        or   al,ah
        out  dx,al
        sti                    ; Registers are set, so interrupts are safe

        mov  ax,[_g_x_phys_height]        ; Determine where the first byte
        sub  ax,[_g_x_split_scanline]     ; of the non split screen video ram
        mov  [_g_x_split_visible_height],ax ; starts and store it for reference

        mov  bx,[_g_x_logical_byte_width]
        mul  bx
        mov  [_g_x_page0_offs],ax
        mov  [_g_x_page1_offs],ax
        mov  [_g_x_page2_offs],ax

        ; calculate no. non split screen rows in video ram
        mov  cx,0ffffh             ; cx = Maximum video ram offset
        sub  cx,ax                 ; cx = cx - _Page0_Offs
        xchg cx,ax                 ; swap cx and ax
        sub  dx,dx                 ; DX:AX is divide operand,  set DX = 0
        div  bx                    ; divide ax (prev cx) by
                                   ; ScrnLogicalByteWidth

        mov  [_g_x_logical_height],ax    ; Save Screen Logical Height
        cmp   ax,[_g_x_bottom_clip]
        jle   L_x_set_splitscreen_BottomClipOK             ; Adjust Clip Rectangle if necessary
        mov   [_g_x_bottom_clip],ax
L_x_set_splitscreen_BottomClipOK:
        sub  ax,[_g_x_split_scanline]    ; Update the maximum Y position of
        mov  [_g_x_max_scroll_y],ax      ; Physical screen in logical screen

        xchg cx,ax                       ; restore original ax (MainScrnOfs)
        mov  bh,al                       ; Set the visible screen start address
        mov  ch,ah                       ; to the top left corner of the virtual
        jmp  StartAddrEntry              ; screen
_x_set_splitscreen      endp


;-----------------------------------------------------------------------
; 25ee:026c  Mode X (256 color mode) Page flip primer
; No clipping is performed.
;
;    void x_page_flip(unsigned int x, unsigned int y);
;
; Swaps visible and hidden page offsets (rotates them when triple
; buffering) and then sets the CRTC start address and pel panning for
; (x,y) in the new visible page. Without double/triple buffering it
; just sets the start address in page 0 (former x_set_start_addr).
; If a vsync handler is active the new start address is queued instead.
;
; Written by Themie Gouthas,
; Parts addapted from M. Abrash code published in DDJ Mag.
;------------------------------------------------------------------------
PF_X            equ word ptr [bp+6]
PF_Y            equ word ptr [bp+8]

        public  _x_page_flip
_x_page_flip proc far
        push  bp                  ;preserve caller's stack frame
        mov   bp,sp               ;point to local stack frame
        push  si

        mov  si,PF_X
        mov  ax,[_g_x_logical_byte_width]   ; Calculate Offset increment
        mov  cx,PF_Y
        mul  cx                             ; for Y
        cmp  [_g_x_doublebuffer_active],TRUE ; Do we have double buffering ?
        je   L_x_page_flip_DoubleBuffer
        cmp  [_g_x_triplebuffer_active],TRUE
        jne  PageFlipEntry1

; TrippleBuffer
        mov  bx,[_g_x_hidden_page_offs]
        xchg bx,[_g_x_visible_page_offs]
        xchg bx,[_g_x_waiting_page_offs]
        mov  [_g_x_hidden_page_offs],bx
        mov  bx,[_g_x_visible_page_idx]
        inc  bx
        cmp  bx,3
        jne  L_x_page_flip_IdxOk
        xor  bx,bx
L_x_page_flip_IdxOk:
        mov  [_g_x_visible_page_idx],bx
        jmp  PageFlipEntry2
L_x_page_flip_DoubleBuffer:
        mov  bx,[_g_x_hidden_page_offs]
        xchg bx,[_g_x_visible_page_offs]    ; Swap the Page Offsete
        xchg [_g_x_hidden_page_offs],bx
        xor  [_g_x_visible_page_idx],01h    ; Set the Visible page index
        jmp  PageFlipEntry2

PageFlipEntry1:
        add  ax,[_g_x_page0_offs]           ; no - add page 0 offset
        jmp  short L_x_page_flip_AddColumn

PageFlipEntry2:

        mov  [_g_x_phys_start_pixel_x],si
        mov  [_g_x_phys_start_y],cx

        add  ax,[_g_x_visible_page_offs]    ; Add visible page offset

L_x_page_flip_AddColumn:
        mov  cx,si
        shr  cx,2
        mov  [_g_x_phys_start_byte_x],cx
        add  ax,cx                          ; add the column offset for X
        mov  bh,al                          ; setup CRTC start addr regs and
                                            ; values in word registers for
        mov  ch,ah                          ; fast word outs

StartAddrEntry:
        mov  bl,ADDR_LOW
        mov  cl,ADDR_HIGH
        and  si,0003h             ; select pel pan register value for the
        mov  ah,_g_x_pel_pan_table[si]  ; required x coordinate
        mov  al,PEL_PANNING+20h
        mov  si,ax

        cmp  [_g_x_vsync_handler_active],TRUE
        jne   L_x_page_flip_NoVsyncHandler
L_x_page_flip_WaitLast:
        cmp   [_g_x_vsync_flip_pending],0
        jne   L_x_page_flip_WaitLast
        cli
        mov  [_g_x_vsync_start_lo],bx
        mov  [_g_x_vsync_start_hi],cx
        mov  [_g_x_vsync_pel_pan],si
        mov  [_g_x_vsync_flip_pending],1
        sti
        jmp  short L_x_page_flip_Return

L_x_page_flip_NoVsyncHandler:
        mov  dx,INPUT_STATUS_0    ;Wait for trailing edge of Vsync pulse
L_x_page_flip_WaitDE:
        in   al,dx
        test al,01h
        jnz  L_x_page_flip_WaitDE            ;display enable is active low (0 = active)

        mov  dx,CRTC_INDEX
        mov  ax,bx
        cli
        out  dx,ax               ;start address low
        mov  ax,cx
        out  dx,ax               ;start address high
        sti

; Now wait for vertical sync, so the other page will be invisible when
; we start drawing to it.
        mov  dx,INPUT_STATUS_0    ;Wait for trailing edge of Vsync pulse
L_x_page_flip_WaitVS:
        in   al,dx
        test al,08h
        jz L_x_page_flip_WaitVS           ;display enable is active low (0 = active)


        mov  dx,AC_INDEX
        mov  ax,si                ; Point the attribute controller to pel pan
        cli
        out  dx,al                ; reg. Bit 5 also set to prevent blanking
        mov  al,ah
        out  dx,al                ; load new Pel Pan setting.
        sti

L_x_page_flip_Return:
        mov  [_g_x_error],X_OK
        pop  si
        pop  bp
        retf
_x_page_flip endp


;-----------------------------------------------------------------------
; Set the split screen start scan line in BX (already doubled for double
; scanned modes) at the start of a vertical retrace. Expanded inline in
; the three functions below, as in XLIB.

SetLineCompare  macro
        WaitVsyncStart               ; wait for vertical retrace

        cli                 ; Dont allow register setting to be interrupted
        mov  dx,CRTC_INDEX
        mov  ah,bl
        mov  al,LINE_COMPARE
        out  dx,ax          ; Bits 7-0 of the split screen scan line

        mov  ah,bh
        and  ah,1
        shl  ah,4
        mov  al,OVERFLOW  ; Bit 4 of overflow register = Bit 8 of split
        out  dx,al        ; screen scan line,
        inc  dx           ; So using readability of VGA registers
        in   al,dx        ; Read the OVERFLOW register, and set the
        and  al, not 10h  ; bit corresponding to Bit 8 (above)
        or   al,ah
        out  dx,al

        dec  dx
        mov  ah,bh
        and  ah,2
        ror  ah,3
        mov  al,MAX_SCAN_LINE  ; Bit 6 of max scan line register =
        out  dx,al             ; Bit 9 of split screen scan line
        inc  dx                ; As we did before, update the apropriate
        in   al,dx             ; bit without disturbing the rest
        and  al, not 40h
        or   al,ah
        out  dx,al
        sti                  ; Registers are set, so interrupts are safe
        endm

;-----------------------------------------------------------------------
; 25ee:035d  Mode X (256 color mode) Mode X split screen hide
;
;    void x_hide_splitscreen(void);
;
; Hides an existing split screen by setting its starting scan line to
; the last physical screen scan line
;
; WARNING: Only to be used if SplitScrnLine has been previously called
; WARNING: DO NOT USE with mode 5-11 (320x400-376x564). The memory for
;          the initial split screen is reserved and the size limitations
;          of these modes means any change in the split screen scan line
;          will encroach on the split screen ram
;
; Written by Themie Gouthas
;------------------------------------------------------------------------

        public  _x_hide_splitscreen
_x_hide_splitscreen proc far
        push bp
        mov  bp,sp

        cmp  [_g_x_split_active],TRUE
        je   L_x_hide_splitscreen_SplitScreenEnabled

L_x_hide_splitscreen_error:
        mov  [_g_x_error],X_ERROR
        pop  bp
        retf

L_x_hide_splitscreen_SplitScreenEnabled:
        cmp  [_g_x_curr_mode],4      ; Do nothing for Modes > 2
        jg   L_x_hide_splitscreen_error
        mov  bx,[_g_x_phys_height]

        mov  ax,[_g_x_logical_height]
        sub  ax,bx
        mov  [_g_x_max_scroll_y],ax
        xor  ax,ax
        mov  [_g_x_split_visible_height],ax

        or    [_g_x_double_scan],0
        jz    L_x_hide_splitscreen_NotDoubleScanned
        shl   bx,1
        dec   bx
L_x_hide_splitscreen_NotDoubleScanned:

        SetLineCompare

        mov  [_g_x_error],X_OK
        pop  bp
        retf
_x_hide_splitscreen endp

;-----------------------------------------------------------------------
; 25ee:03d3  Mode X (256 color mode) Mode X split screen show
;
;    void x_show_splitscreen(void);
;
; Restores split screen start scan line to the initial split screen
; starting scan line as set by SplitScrnLine.
;
; WARNING: Only to be used if SplitScrnLine has been previously called
; WARNING: DO NOT USE with mode 5-11 (320x400-376x564). The memory for
;          the initial split screen is reserved and the size limitations
;          of these modes means any change in the split screen scan line
;          will encroach on the split screen ram
;          Update: Now disabled for these modes
;
; Written by Themie Gouthas
;------------------------------------------------------------------------

        public  _x_show_splitscreen
_x_show_splitscreen proc far
        push bp
        mov  bp,sp

        cmp  [_g_x_split_active],TRUE
        je   L_x_show_splitscreen_SplitScreenEnabled

L_x_show_splitscreen_error:
        mov  [_g_x_error],X_ERROR
        pop  bp
        retf

L_x_show_splitscreen_SplitScreenEnabled:
        cmp  [_g_x_curr_mode],4      ; Do nothing for Modes > 2
        jg   L_x_show_splitscreen_error

        mov  bx,[_g_x_split_scanline]
        mov  ax,[_g_x_logical_height] ; Update Max Scroll Y
        sub  ax,bx
        mov  [_g_x_max_scroll_y],ax

        mov  ax,[_g_x_phys_height]
        sub  ax,bx
        mov  [_g_x_split_visible_height],ax

        or    [_g_x_double_scan],0
        jz    L_x_show_splitscreen_NotDoubleScanned
        shl   bx,1
        dec   bx
L_x_show_splitscreen_NotDoubleScanned:

        SetLineCompare

        mov  [_g_x_error],0
        pop  bp
        retf
_x_show_splitscreen endp


;-----------------------------------------------------------------------
; 25ee:044c  Mode X (256 color mode) Modify Mode X split screen starting
; scan line
;
;    void x_adjust_splitscreen(int ScanLine);
;
; Sets the split screen start scan line to a new scan line. Valid scan lines
; are between the initial split screen starting scan line and the last
; physical screen scan line.
;
; WARNING: Only to be used if SplitScrnLine has been previously called
; WARNING: DO NOT USE with mode 5-11 (320x400-376x564). The memory for
;          the initial split screen is reserved and the size limitations
;          of these modes means any change in the split screen scan line
;          will encroach on the split screen ram
;          Update: Now disabled for these modes
;
; Written by Themie Gouthas
;------------------------------------------------------------------------
AS_LINE         equ word ptr [bp+6]

        public  _x_adjust_splitscreen
_x_adjust_splitscreen proc far
        push bp
        mov  bp,sp

        cmp  [_g_x_split_active],TRUE
        je   L_x_adjust_splitscreen_SplitScreenEnabled

L_x_adjust_splitscreen_error:
        mov  [_g_x_error],X_ERROR
        pop  bp
        retf

L_x_adjust_splitscreen_SplitScreenEnabled:
        cmp  [_g_x_curr_mode],4       ; Do nothing for Modes > 2
        jg   L_x_adjust_splitscreen_error
        mov  bx,AS_LINE               ; Is the required starting scan line
        cmp  bx,[_g_x_split_scanline] ; valid ?
        js   L_x_adjust_splitscreen_Done                   ; No - Then do nothing

L_x_adjust_splitscreen_ValidScanLine:

        mov  ax,[_g_x_logical_height] ; Update Max Scroll Y
        sub  ax,bx
        mov  [_g_x_max_scroll_y],ax

        mov  ax,[_g_x_phys_height]
        sub  ax,bx
        mov  [_g_x_split_visible_height],ax

        or    [_g_x_double_scan],0
        jz    L_x_adjust_splitscreen_NotDoubleScanned
        shl   bx,1
        dec   bx
L_x_adjust_splitscreen_NotDoubleScanned:

        SetLineCompare

L_x_adjust_splitscreen_Done:
        mov  [_g_x_error],X_OK
        pop   bp
        retf
_x_adjust_splitscreen endp



;-----------------------------------------------------------------------
; 25ee:04ca  Mode X (256 color mode) Enable DoubleBuffering on non split
; screen area
;
;    void x_set_doublebuffer(unsigned int PageHeight);
;
; Params: PageHeight is the height of the virtual screen to double buffer
;         (XLIB meant to return the height but returns DX = high word of
;          the multiply; callers ignore it.)
;
; Sets up two double buffering virtual pages
; GLOBAL variables set:
;
;      Page1_Offs              Offset of second virtual page
;      NonVisual_Offs          Offset of first non visible video ram byte
;      DoubleBufferActive      Flag
;      PageAddrTable           Table of Double buffering pages start offsets
;      ScrnLogicalHeight       Logical height of the double buffering pages
;
;
; Written by Themie Gouthas
;------------------------------------------------------------------------
DB_HEIGHT       equ word ptr [bp+6]

        public  _x_set_doublebuffer
_x_set_doublebuffer proc far
           push  bp
           mov   bp,sp

           cmp   [_g_x_doublebuffer_active],0
           je    L_x_set_doublebuffer_OkToContinue
           mov   [_g_x_error],X_ERROR
           pop   bp
           retf

L_x_set_doublebuffer_OkToContinue:
           mov   [_g_x_visible_page_idx],0 ; Set visible Page to 0
           mov   ax,[_g_x_logical_height] ; Set Maximum D.B. Page height to
           shr   ax,1                    ;   _ScrnLogicalHeight / 2

           mov   bx,DB_HEIGHT            ; Is the require D.B. Page Height
           cmp   ax,bx                   ;  > the Maximum  D.B. Page Height ?

           js    L_x_set_doublebuffer_InvalidHeight         ; no  - jump
           mov   ax,bx                   ; yes - Set the D.B. Page height to
                                         ;       to the maximum allowed.

L_x_set_doublebuffer_InvalidHeight:
           mov   [_g_x_logical_height],ax   ; Update logical screen height to
                                        ;  reflect the height of a D.B. page
           cmp   ax,[_g_x_bottom_clip]
           jle   L_x_set_doublebuffer_BottomClipOK             ; Adjust Clip Rectangle if necessary
           mov   [_g_x_bottom_clip],ax
L_x_set_doublebuffer_BottomClipOK:
           push  ax
           mul   [_g_x_logical_byte_width]  ; Calculate the offset of the second
           mov   cx,ax                      ;  D.B. Page in video ram
           mov   bx,[_g_x_page0_offs]
           mov   [_g_x_visible_page_offs],bx

           add   ax,bx
           mov   [_g_x_page1_offs],ax       ; Save it
           mov   [_g_x_hidden_page_offs],ax

           add   ax,cx                      ; Calculate the offset of first byte
           mov   [_g_x_nonvisual_offs],ax   ;  beyond the D.B. pages and save it
           mov   [_g_x_doublebuffer_active],TRUE ; Set flag indicating D.B'ing mode on

           pop   ax
           sub   ax,[_g_x_phys_height]
           add   ax,[_g_x_split_visible_height]
           mov   [_g_x_max_scroll_y],ax

           mov   ax,dx                      ; return the D.B. pages' height
           mov   [_g_x_error],X_OK
           pop   bp
           retf
_x_set_doublebuffer endp


;-----------------------------------------------------------------------
; 25ee:0532  Mode X (256 color mode) Enable TrippleBuffering on non split
; screen area
;
;    void x_set_triplebuffer(unsigned int PageHeight);
;
; Params: PageHeight is the height of the virtual screen to tripple buffer
;
; Sets up three tripple buffering virtual pages
; GLOBAL variables set:
;
;      Page1_Offs              Offset of second virtual page
;      Page2_Offs              Offset of third virtual page
;      NonVisual_Offs          Offset of first non visible video ram byte
;      TrippleBufferActive     Flag
;      PageAddrTable           Table of Double buffering pages start offsets
;      ScrnLogicalHeight       Logical height of the double buffering pages
;
;
; Almost written by Tore Bastiansen (cut & paste from _x_set_doublebuffer)
;------------------------------------------------------------------------
TB_HEIGHT       equ word ptr [bp+6]

        public  _x_set_triplebuffer
_x_set_triplebuffer proc far
           push  bp
           mov   bp,sp

           cmp   [_g_x_doublebuffer_active],0
           jne   L_x_set_triplebuffer_Error
           cmp   [_g_x_triplebuffer_active],0
           je    L_x_set_triplebuffer_OkToContinue
L_x_set_triplebuffer_Error:
           mov   [_g_x_error],X_ERROR
           pop   bp
           retf

L_x_set_triplebuffer_OkToContinue:
           mov   [_g_x_visible_page_idx],0 ; Set visible Page to 0
           mov   ax,[_g_x_logical_height] ; Set Maximum T.B. Page height to
           mov   bx,3
           xor   dx,dx
           idiv  bx                      ;   _ScrnLogicalHeight / 3

           mov   bx,TB_HEIGHT            ; Is the require T.B. Page Height
           cmp   ax,bx                   ;  > the Maximum  T.B. Page Height ?

           js    L_x_set_triplebuffer_InvalidHeight         ; no  - jump
           mov   ax,bx                   ; yes - Set the T.B. Page height to
                                         ;       to the maximum allowed.

L_x_set_triplebuffer_InvalidHeight:
           mov   [_g_x_logical_height],ax   ; Update logical screen height to
                                        ;  reflect the height of a T.B. page
           cmp   ax,[_g_x_bottom_clip]
           jle   L_x_set_triplebuffer_BottomClipOK             ; Adjust Clip Rectangle if necessary
           mov   [_g_x_bottom_clip],ax
L_x_set_triplebuffer_BottomClipOK:
           push  ax
           mul   [_g_x_logical_byte_width]  ; Calculate the offset of the second
           mov   cx,ax                      ;  D.B. Page in video ram
           mov   bx,[_g_x_page0_offs]
           mov   [_g_x_visible_page_offs],bx

           add   ax,bx
           mov   [_g_x_page1_offs],ax       ; Save it
           mov   [_g_x_hidden_page_offs],ax

           add   ax,cx
           mov   [_g_x_page2_offs],ax       ; Save the other it ?
           mov   [_g_x_waiting_page_offs],ax

           add   ax,cx                      ; Calculate the offset of first byte
           mov   [_g_x_nonvisual_offs],ax   ;  beyond the D.B. pages and save it
           mov   [_g_x_triplebuffer_active],TRUE ; Set flag indicating T.B'ing mode on

           pop   ax
           sub   ax,[_g_x_phys_height]
           add   ax,[_g_x_split_visible_height]
           mov   [_g_x_max_scroll_y],ax

           mov   ax,dx                      ; return the D.B. pages' height
           mov   [_g_x_error],X_OK
           pop   bp
           retf
_x_set_triplebuffer endp


;-----------------------------------------------------------------------
; 25ee:05ae  Set Clipping rectangle
;
;    void x_set_cliprect(int left, int top, int right, int bottom);
;
; NOTE clipping is byte oriented. "left" and "right" are in bytes not pixels.
;    Only selected functions perform any clipping at all.
;
; Written by Themie Gouthas
;------------------------------------------------------------------------
CR_LEFT         equ word ptr [bp+6]
CR_TOP          equ word ptr [bp+8]
CR_RIGHT        equ word ptr [bp+10]
CR_BOTTOM       equ word ptr [bp+12]

        public  _x_set_cliprect
_x_set_cliprect proc far
        push  bp
        mov   bp,sp
        mov   ax,CR_LEFT
        mov   bx,CR_RIGHT
        cmp   bx,ax
        jns   L_x_set_cliprect_CorrectXOrder
        xchg  bx,ax
L_x_set_cliprect_CorrectXOrder:
        mov   [_g_x_left_clip],ax
        mov   [_g_x_right_clip],bx
        mov   ax,CR_TOP
        mov   bx,CR_BOTTOM
        cmp   bx,ax
        jns   L_x_set_cliprect_CorrectYOrder
        xchg  bx,ax
L_x_set_cliprect_CorrectYOrder:
        mov   [_g_x_top_clip],ax
        mov   [_g_x_bottom_clip],bx
        pop   bp
        retf
_x_set_cliprect endp


;----------------------------------------------------------------------
; 25ee:05d7  Return to text mode (the mode saved in g_x_text_video_mode)
;
;    void x_text_mode(void);

        public  _x_text_mode
_x_text_mode proc far
        push  bp
        push  cs
        call  near ptr _x_clear_vram_vsync
        sub   ax,ax
        mov   al,[_g_x_text_video_mode] ; Restore Text Mode
        int   10h
        pop   bp
        retf
_x_text_mode endp

;-----------------------------------------------------------------------
; 25ee:05e5  Wait for Vertical sync (leading edge of the retrace)
;
;    void x_wait_vsync(void);

        public  _x_wait_vsync
_x_wait_vsync proc far
        push  bp
        WaitVsyncStart
        pop   bp
        retf
_x_wait_vsync endp

        end
