;-----------------------------------------------------------------------
;
; XLIB - Include file
;
; Global equates and macros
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
;  26-9-92 :       Pel panning code added
;  23-10-92:       Added clip rectangle code
;
; Slicks 'N' Slide reconstruction (Open Watcom wasm, MASM syntax):
;  - large model, cdecl far procs (args start at [bp+6]), leading
;    underscore names. TASM ARG/LOCAL replaced by explicit [bp+n]
;    equates, @@ local labels kept (wasm supports them).
;  - the game's XLIB variant is described in notes/xlib.md.
;-----------------------------------------------------------------------

        .model large
        .286

AC_INDEX        equ  03c0h   ;Attribute controller index register
MISC_OUTPUT     equ  03c2h   ;Miscellaneous Output register
SC_INDEX        equ  03c4h   ;Sequence Controller Index
GC_INDEX        equ  03ceh   ;Graphics controller Index
CRTC_INDEX      equ  03d4h   ;CRT Controller Index
INPUT_STATUS_0  equ  03dah   ;Input status 0 register

SCREEN_SEG      equ  0a000h  ;segment of display memory in mode X

MAP_MASK        equ  02h     ;index in SC of Map Mask register
READ_MAP        equ  04h     ;index in GC of the Read Map register
BIT_MASK        equ  08h     ;index in GC of Bit Mask register

OVERFLOW        equ  07h     ;CRTC overflow register index
MAX_SCAN_LINE   equ  09h     ;CRTC maximum scan line register index
ADDR_HIGH       equ  0ch     ;Index of Start Address High reg in CRTC
ADDR_LOW        equ  0dh     ;                       Low
CRTC_OFFSET     equ  13h     ;CRTC offset register index
LINE_COMPARE    equ  18h     ;CRTC line compare reg. index (bits 0-7 of
                             ; split screen scan line)

AC_MODE_CONTROL equ  10h     ;Index of Mode Control register in AC
PEL_PANNING     equ  13h     ;Pel panning register index in AC

PATTERN_BUFFER  equ  0fffch  ;offset in screen memory of pattern buffer

TRUE            equ  1
FALSE           equ  0

X_OK            equ  0
X_ERROR         equ  1   ; (ERROR is reserved in wasm)

;-----------------------------------------------------------------------
; Macro to wait for the vertical retrace leading edge

WaitVsyncStart  macro
        local WaitNotVsync,WaitVsync
        mov     dx,INPUT_STATUS_0
WaitNotVsync:
        in      al,dx
        test    al,08h
        jnz     WaitNotVsync
WaitVsync:
        in      al,dx
        test    al,08h
        jz      WaitVsync
        endm

;-----------------------------------------------------------------------
; Macro to wait for the vertical retrace trailing edge

WaitVsyncEnd    macro
        local WaitNotVsync,WaitVsync
        mov     dx,INPUT_STATUS_0
WaitVsync:
        in      al,dx
        test    al,08h
        jz      WaitVsync
WaitNotVsync:
        in      al,dx
        test    al,08h
        jnz     WaitNotVsync
        endm
