;-----------------------------------------------------------------------
; XMAIN variables used by the other XLIB modules (defined in xmain.asm).
; Declared inside .data so they are addressed through DS = DGROUP.
; XLIB is public domain.
;-----------------------------------------------------------------------

        .data
        extrn   _g_x_logical_byte_width:word    ; ScrnLogicalByteWidth
        extrn   _g_x_top_clip:word              ; TopClip
        extrn   _g_x_bottom_clip:word           ; BottomClip
        extrn   _g_x_left_clip:word             ; LeftClip (bytes)
        extrn   _g_x_right_clip:word            ; RightClip (bytes, inclusive)
