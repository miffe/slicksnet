/* xlib.h - XLIB Mode X library as used by Slicks 'N' Slide (SDL: xlib.c, a C version of the
 * original asm files in src/watcom/xlib).
 *
 * Based on XLIB (public domain) by Themie Gouthas et al.; the game's variant
 * passes bitmap/colour arguments BEFORE the page offset. All routines are
 * plain C here. See notes/xlib.md for the differences from stock XLIB.
 *
 * Coordinates: x in pixels unless noted; clip left/right are in BYTES
 * (4-pixel columns) and inclusive. Planar bitmap ("pbm") format:
 * byte width (in 4-pixel columns), byte height, then the 4 planes
 * (width*height bytes each); the first plane is the one of pixel column x&3.
 */
#ifndef XLIB_H
#define XLIB_H

/* x_set_mode modes (XLIB tweak table g_x_mode_tables) */
enum {
    X_MODE_320x200 = 0, X_MODE_320x240, X_MODE_360x200, X_MODE_360x240,
    X_MODE_376x282, X_MODE_320x400, X_MODE_320x480, X_MODE_360x400,
    X_MODE_360x480, X_MODE_360x360, X_MODE_376x308, X_MODE_376x564,
    X_MODE_256x200, X_MODE_256x240
};

/* globals defined in xlib.c (originally xlib/xmain.asm; DS offset in original).
 * Page offsets are u16 offsets into the 64 KB VGA window (vga_wr/vga_rd). */
extern byte *g_x_mode_tables[14]; /* DS:1d28 XLIB ModeTable: CRTC parameter tables per mode (near ptrs in the original) */
extern i16 g_x_curr_mode; /* DS:1d44 XLIB CurrXMode */
extern byte g_x_in_graphics; /* DS:1d46 XLIB InGraphics */
extern i16 g_x_phys_byte_width; /* DS:1d47 XLIB ScrnPhysicalByteWidth */
extern i16 g_x_phys_pixel_width; /* DS:1d49 XLIB ScrnPhysicalPixelWidth */
extern i16 g_x_phys_height; /* DS:1d4b XLIB ScrnPhysicalHeight */
extern byte g_x_error; /* DS:1d4d XLIB ErrorValue (0 ok, 1 error) */
extern byte g_x_split_active; /* DS:1d4e XLIB SplitScrnActive */
extern i16 g_x_doublebuffer_active; /* DS:1d4f XLIB DoubleBufferActive */
extern i16 g_x_triplebuffer_active; /* DS:1d51 XLIB TrippleBufferActive */
extern i16 g_x_split_scanline; /* DS:1d53 XLIB SplitScrnScanLine */
extern i16 g_x_split_visible_height; /* DS:1d55 XLIB SplitScrnVisibleHeight */
extern uint g_x_page0_offs; /* DS:1d59 XLIB Page0_Offs */
extern uint g_x_page1_offs; /* DS:1d5b XLIB Page1_Offs */
extern uint g_x_page2_offs; /* DS:1d5d XLIB Page2_Offs */
extern uint g_x_nonvisual_offs; /* DS:1d5f XLIB NonVisual_Offs (first byte after the pages) */
extern uint g_x_logical_byte_width; /* DS:1d61 XLIB ScrnLogicalByteWidth */
extern uint g_x_logical_pixel_width; /* DS:1d63 XLIB ScrnLogicalPixelWidth */
extern uint g_x_logical_height; /* DS:1d65 XLIB ScrnLogicalHeight */
extern i16 g_x_max_scroll_x; /* DS:1d67 XLIB MaxScrollX */
extern i16 g_x_max_scroll_y; /* DS:1d69 XLIB MaxScrollY */
extern i16 g_x_visible_page_idx; /* DS:1d6b XLIB VisiblePageIdx */
extern uint g_x_visible_page_offs; /* DS:1d6d XLIB VisiblePageOffs (front page) */
extern uint g_x_hidden_page_offs; /* DS:1d6f XLIB HiddenPageOffs (back page, sprites draw here) */
extern uint g_x_waiting_page_offs; /* DS:1d71 XLIB WaitingPageOffs (triple buffering) */
extern i16 g_x_top_clip; /* DS:1d73 XLIB TopClip */
extern i16 g_x_bottom_clip; /* DS:1d75 XLIB BottomClip */
extern i16 g_x_left_clip; /* DS:1d77 XLIB LeftClip (bytes) */
extern i16 g_x_right_clip; /* DS:1d79 XLIB RightClip (bytes, inclusive) */
extern i16 g_x_phys_start_byte_x; /* DS:1d7b XLIB PhysicalStartByteX */
extern i16 g_x_phys_start_pixel_x; /* DS:1d7d XLIB PhysicalStartPixelX */
extern i16 g_x_phys_start_y; /* DS:1d7f XLIB PhysicalStartY */
extern volatile i16 g_x_vsync_handler_active; /* DS:1d81 XLIB VsyncHandlerActive; if 1 page flips are queued in 1d89..1d8f */
extern volatile i16 g_x_vsync_flip_pending; /* DS:1d89 XLIB StartAddressFlag */
extern volatile uint g_x_vsync_start_lo; /* DS:1d8b XLIB WaitingStartLow: queued CRTC 0x0D out word */
extern volatile uint g_x_vsync_start_hi; /* DS:1d8d XLIB WaitingStartHigh: queued CRTC 0x0C out word */
extern volatile uint g_x_vsync_pel_pan; /* DS:1d8f XLIB WaitingPelPan: queued ATC 0x33 pel panning */
extern uint g_x_screen_seg; /* DS:1d95 XLIB 6.1 _SCREEN_SEG = 0xA000 */
extern byte g_x_pel_pan_table[4]; /* DS:1d97 XLIB PelPanMask: pel panning values for x&3 (0,2,4,6) */
extern byte g_x_double_scan; /* DS:1d9b XLIB DoubleScanFlag: mode < 4 (200/240-line modes) */
extern byte g_x_text_video_mode; /* DS:22a0 (was g_22a0) video mode restored by x_text_mode, 3 */
extern byte g_x_mouse_x_scale; /* DS:22c5 (was g_22c5) set by x_set_mode: 2 if the mouse x after reset is > 240, else 1 */

/* functions (original address) */

/* internal to x_set_mode; the original took CX = wanted logical width, BX = physical width */
void x_set_logical_width_internal(i16 width, i16 phys_width); /* 25ee:0000 */
void x_clear_vram_vsync(void); /* 25ee:0062 */
void x_set_mode(i16 mode, i16 width); /* 25ee:0087 */
void x_select_default_plane(byte plane); /* 25ee:0185 */
void x_set_splitscreen(i16 line); /* 25ee:01a1 */
void x_page_flip(uint x, i16 y); /* 25ee:026c */
void x_hide_splitscreen(void); /* 25ee:035d */
void x_show_splitscreen(void); /* 25ee:03d3 */
void x_adjust_splitscreen(i16 line); /* 25ee:044c */
void x_set_doublebuffer(uint page_height); /* 25ee:04ca */
void x_set_triplebuffer(uint page_height); /* 25ee:0532 */
void x_set_cliprect(i16 left, i16 top, i16 right, i16 bottom); /* 25ee:05ae (left/right in bytes) */
void x_text_mode(void); /* 25ee:05d7 */
void x_wait_vsync(void); /* 25ee:05e5 */

/* rectangles: x1/y1 exclusive */
void x_rect_fill_clipped(i16 x0, i16 y0, i16 x1, i16 y1, byte color, uint page_offs); /* 2579:0004 */
void x_rect_fill(i16 x0, i16 y0, i16 x1, i16 y1, byte color, uint page_offs); /* 2579:0061 */
void x_rect_pattern_clipped(i16 x0, i16 y0, i16 x1, i16 y1, const byte *pattern, uint page_offs); /* 2579:00e4 */
void x_rect_pattern(i16 x0, i16 y0, i16 x1, i16 y1, const byte *pattern, uint page_offs); /* 2579:0148 */
void x_cp_vid_rect(i16 src_x0, i16 src_y0, i16 src_x1, i16 src_y1, i16 dest_x, i16 dest_y, i16 src_width, i16 dest_width, uint src_page_offs, uint dest_page_offs); /* 2579:0218 */
/* original bug: really uses dest = src and screen_offs = src_right (see xrect.asm); unused */
void x_shift_rect(i16 src_left, i16 src_top, i16 src_right, i16 src_bottom, i16 dest_left, i16 dest_top, uint screen_offs); /* 2579:02dc */

/* planar bitmaps */
void x_put_pbm_region(uint x, i16 y, uint rx, i16 ry, i16 rw, byte rh, const byte *bitmap, uint page_offs); /* 256c:0000 */
void x_put_masked_pbm_behind(uint x, i16 y, const byte *bitmap, byte max_bg_color, uint page_offs); /* 25b0:0006 */
void x_put_masked_pbm(uint x, i16 y, const byte *bitmap, uint page_offs); /* 25b9:0084 */
void x_put_pbm(uint x, i16 y, const byte *bitmap, uint page_offs); /* 25b9:00fa */
void x_flip_pbm(uint x, i16 y, const byte *bitmap, i16 mirror, uint page_offs); /* 25b9:0170 */
/* width in PIXELS; writes header, planes and a trailing pad byte (see notes) */
void x_get_pbm(uint x, i16 y, i16 width, byte height, byte *bitmap, uint page_offs); /* 25b9:01ed */

/* pixels */
void x_set_write_plane(byte x); /* 25e1:000a */
void x_put_pix_noplane(uint x, i16 y, byte color, uint page_offs); /* 25e1:001e */
void x_set_read_plane(byte x); /* 25e1:003f */
byte x_get_pix_noplane(uint x, i16 y, uint page_offs); /* 25e1:0050 */
void x_put_pix(uint x, i16 y, byte color, uint page_offs); /* 25e8:0002 */
byte x_get_pix(uint x, i16 y, uint page_offs); /* 25e8:0032 */

/* not XLIB: wait until the vertical retrace (if any) has ended; preserves all registers */
void vga_wait_retrace_end(void); /* 2f7a:0008 */

#endif
