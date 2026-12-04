# Package gfx – notes

Modules: `font`, `palette`, `spriteio`, `image`, `vesa`, `screenshot`. All six compile cleanly with
`./cc.sh` (with `-j`, so plain `char` is signed). Every function was ported from the disassembly;
the decompiled C was only used as a guide.

## Status per function

All functions are **done**. Exceptions and folded functions:

| Function | Status |
|---|---|
| font: font_load, font_set_color, font_find_glyph, font_draw_glyph, font_draw_char, font_text_width, font_print, font_print_int, gus_io_delay | done |
| `font_set_color_body` 2728:0221 | **dropped**. It is the middle of font_set_color, not a real function. Its "callers" in vesa were a Ghidra artifact: `CALLF [0x8]` is the CS-resident VBE window pointer, which Ghidra resolved through DS. |
| palette: palette_fade, palette_load, palette_load_into, vga_set/get_palette_entry, palette_find_nearest, build_tint_remap, remap_screen_rect, tint_screen_rect, remap_sprite_shadow, copy_screen_page | done |
| spriteio: sprite_load, sprite_load_alloc, sprite_load_multi, sprite_transform, draw_sprite_rotated_scaled, sprite_get_pixel, sprite_set_pixel | done |
| image: fread_word_be, fwrite_word_be, pcx_decode_body, pcx_load_sprite, load_image16, put_image16, draw_sprite_zmasked, draw_bevel_panel | done |
| vesa: vesa_next_bank, vesa_init_mode, pcx_show_svga | done. The bank state (originally in CS:0006..0016) is now normal statics. The VBE window function is called through `_asm` with BX=0/DX=position, saving ES/DI/DS/SI like the original. |
| screenshot: save_bmp_screenshot, take_screenshot | done |

## Deviations made for safety (behaviour otherwise kept)

- **font_load**: the original calls `fclose(NULL)` when `res_fopen` fails. Borland's RTL rejects
  NULL, but Watcom's would crash, so the call is now guarded.
- **pcx_decode_body / pcx_show_svga**: the original calls `ftell(fp)` *after* `fclose(fp)`. In
  Borland that fails and returns -1L. The port sets `g_res_saved_pos = -1L` directly.
- **load_image16**: the original doesn't check for a NULL stream and would read through it. The
  port raises the "Load16 [unknown file]" fatal error instead.
- **take_screenshot**: the original's `fclose(NULL)` is skipped.
- **copy_screen_page**: the original calls `x_set_doublebuffer()` *without pushing an argument*,
  so it gets a stale stack word. Every caller already has double buffering on, which makes the
  call a no-op. The port passes `g_x_logical_height`, which gives XLIB's default half-height
  behaviour if the call ever does take effect.

## Original quirks preserved on purpose

- `font_text_width`: glyph index 0 counts as "not in font" (the test is `> 0`). Also, `x`
  advances by the running total rather than the width of each character, which affects tab stops.
- `font_set_color` reads the old palette byte before the range check.
- `font_draw_char` restores all 10 palette bytes regardless of `ncolors`.
- `palette_load`: with PAL_AUTO and a non-NULL `*dest`, it allocates a new buffer. It doesn't
  check for `dest == NULL` before writing `*dest`, and it leaks the open file on OOM.
- `palette_find_nearest` never returns colour 0 and returns 1 if no colour is within distance 300.
- `build_tint_remap` reads palette bytes as signed.
- `sprite_load`: the busy icon stays on when an error return happens. Remap entries past the
  file's colour count are left uninitialised.
- `draw_sprite_rotated_scaled`: the unrotated case draws at (x+1, y+1).
- `pcx_decode_body`: for 24-bit (Image16) images, the trailer byte, the palette marker and the
  palette overwrite the header and the first pixels, because `img[0]` is 0.
- `pcx_show_svga`: the byte 0xC0 is treated as a literal pixel, and the file is left open on
  error returns.
- `put_image16` uses only the low bytes of width and height.

## Signature changes (functions other modules call)

- **Font functions** take/return `FontHeader *` instead of `byte *` (`font_load`,
  `font_set_color`, `font_find_glyph`, `font_draw_glyph`, `font_draw_char`, `font_text_width`,
  `font_print`, `font_print_int`). This matches the `g_font_*` globals. Strings are `const char *`.
- `palette_load_into(filename, buffer, flags)`: **added the 3rd `uchar flags` parameter**. The
  original reads it (`flags & 5`), so the old 2-parameter prototype was wrong.
- `sprite_load_alloc(filename, flags)`: **added the 2nd `uchar flags` parameter** (ORed with
  SPR_ALLOC). The old prototype was wrong.
- Page parameters are now `uint page` (VRAM offsets) instead of `int`: remap_screen_rect,
  tint_screen_rect, remap_sprite_shadow, copy_screen_page(src, dst),
  draw_sprite_rotated_scaled, put_image16, draw_sprite_zmasked, draw_bevel_panel.
- `vesa_init_mode(int, byte *info_buf)` (was `char *`).
- Return types are unchanged: 0/1/2-style codes still come back as `int`.
- New public `#define`s in the headers:
  - palette.h: `PAL_SEQUENTIAL`, `PAL_ALLOC`, `PAL_SET_DAC`, `PAL_AUTO`, `TINT_GREY`
  - spriteio.h: `SPR_SEQUENTIAL`, `SPR_ALLOC`, `SPR_LINEAR`
  - image.h: `IMG16_SEQUENTIAL`, `IMG16_CACHE`
  - font.h: `FONT_CENTER`, `FONT_RIGHT`, `FONT_SHADOW`

## Globals

- `g_2051/g_2053/g_2055` (palette): replaced by a private `static int s_tint_rgb[3]`. Only
  build_tint_remap used them, so they have been **removed from palette.h**.
- **DS:646a/646c (owned by savegame as two `uint`s)**: this is a far pointer to the *last font
  loaded by font_load*, which savegame passes to message_popup. font.c writes the two halves
  (`g_646a = FP_OFF`, `g_646c = FP_SEG`).
  **Request to savegame:** consider turning these into one `FontHeader *g_font_last` (font.c
  could own it); until then, rebuild the pointer with `MK_FP(g_646c, g_646a)`.
- `g_bmp_header` is defined with its constant initializer. The 0xFF terminator at DS:1e29 is not
  needed, because the loop writes `sizeof(BmpHeader)` bytes.
- "SCREEN00.BMP" (DS:1e2a) is copied into a local array in the original (`__SCOPY__`) and patched
  there, so it is now an inline literal initialising a local `char[13]`. No named global is needed.
- `g_font_shadow_dx/dy` are typed `char` (signed with `-j`).

## Requests / notes for other modules

- savegame: see DS:646a/646c above.
- xlib: x_set_doublebuffer is called by copy_screen_page with one argument.
- ui: `g_cur_palette` (`uchar *`) is used as is.
- resfile: `res_fopen(char *)` gets a cast from `const char *`. It would be nicer as `const char *`.
- syslib: `fatal_error(char *)` gets string literals. It could become `const char *`.
