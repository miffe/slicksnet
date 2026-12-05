# Package gfx – DJGPP port notes

Modules: `font`, `palette`, `spriteio`, `image`, `vesa`, `screenshot`. All six compile cleanly with
`./build.sh check font palette spriteio image vesa screenshot` (no errors, no warnings).
The notes for the 16-bit Watcom port (`src/watcom/notes/gfx.md`) still apply: the deviations,
the preserved quirks and the signature changes there were carried over unchanged.

## Mechanical conversion

- All parameters, returns and globals that were `int` are now `i16`. That matches the headers,
  which were already converted. `uint` is the 16-bit `uint16_t`.
- `MK_FP(0xA000, off)` became `VGA_MEM + (uint)off`. The offset is kept as a 16-bit value
  (`remap_screen_rect`, `remap_sprite_shadow`, `pcx_show_svga`).
- `farmalloc`/`farfree` became `malloc`/`free`.
- Local loop counters stayed `int` where they never leave 16-bit range and nothing depends on
  wrapping.

## 16-bit semantics emulated explicitly

- **palette_fade**: the asm uses `IMUL` followed by `CWD`/`IDIV`, so every product is truncated to
  16 bits before the division:
  - `(i16)(from_pct << 6) / 100`
  - `steps = (i16)(duration * g_timer_hz) / 100`. This can really overflow, for example with a
    long duration at a high timer rate.
  - `level = (i16)(from*(steps-step) + to*step) / steps`
  - the DAC value `(i16)(pal*level) / 64`
  - The tick delta `elapsed` is `(i16)(u16 delta) - 1`.
  - The embedded-palette size check `(uint)(w*4*h)` was already 16-bit.
- **build_tint_remap**: `(i16)(tint*weight + pal*inv_weight) >> 7`, which matches the asm's
  16-bit `IMUL`/`ADD`/`SAR`.
- **font_load**: the malloc size `nglyphs*(space+5)*height + ncolors + 100` is truncated to `u16`.
  The original's `malloc(unsigned)` wrapped the same way.
- **font_text_width**: `width` and `x` are `i16`. `x` grows by the running total, so it can wrap
  on long strings, and that changes the tab-stop modulo exactly as in the original.
- **font_print_int**: `value` is `i16`, so `-(-32768)` stays -32768, as in the original.
- **Planar sprite offsets**: in the original, far pointer + int wrapped at 64 KB, so these
  offsets are cast to `(uint)`:
  - `PBM_PIXEL_OFS` (`sprite_get_pixel`/`sprite_set_pixel`)
  - the plane starts in `sprite_load` and `pcx_decode_body`
  - the trailer bytes `[w*4*h + 2]` everywhere
  - the PCX palette position
  - the `dst16` row pointer
  - the z-buffer index `px + py*320` in `draw_sprite_zmasked`
- **sprite_load**:
  - `pitch*height + 3` (malloc) and `width*height` (pixel counts) are 16-bit.
  - `width`, `height`, `pitch` and `col_left` are `i16`.
- **sprite_transform**:
  - `size = (i16)(pitch*height)` can be negative for big sprites, exactly as in the original.
  - Indexing uses `(uint)(size+2)`.
  - The `memset` guards `new_size + 2 > 0` and `new_size + 3 > 0` are **signed 16-bit** tests,
    so the clear is skipped for rotated images of 32 KB or more, as in the original.
  - The `memset`/`memcpy` lengths are `u16`.
- **pcx_decode_body**:
  - `width*height` is a `u16` product.
  - The size check is done in long.
  - The allocation size `(uint)(bytes) + 800` is 16-bit again. It wraps if the image has more
    than 64735 bytes, which is the original behaviour.
- **load_image16 / put_image16**: the sizes `w*h*2 + 6` and `(w+3)*h + 4` are `u16`.
- **fread_word_be** returns `(i16)(hi<<8 + lo)`.
- **vesa_init_mode** returns `(i16)(AX - 0x4F)`.

## DPMI-specific decisions

- **vesa_init_mode**:
  - VBE 4F00 (controller info) and 4F01 (mode info) are called through `dosx_int` with ES:DI
    pointing at the transfer buffer.
  - Before each call, the caller's 256-byte `info_buf` is copied into the transfer buffer (the
    original passed the buffer with whatever it contained, so no 'VBE2' request). Afterwards,
    256 bytes are copied back.
  - 4F02 (set mode) also goes through `dosx_int`.
- **Bank switching**:
  - The original far-called the real-mode VBE window function (mode info +0Ch, with BX=0 and
    DX=position) and kept the pointer at CS:0008.
  - That real-mode code cannot be called from protected mode, so `call_win_func` now issues
    **INT 10h AX=4F05, BX=0 (set window A), DX=position**. This is functionally the same VBE
    service, only slower, and it runs once per 64 KB.
  - The stored function pointer was dropped.
  - The rest of the bank state (CS:0006..0016) is ordinary statics, as in the Watcom port.
- **pcx_show_svga** writes the SVGA window through `VGA_MEM` (A000:0000), using a 16-bit offset
  within the bank.
- The `_asm` block for the window call was removed. No inline assembly is left in the package.

## Untested / risky

- None of this has been run yet, only compiled. Highest risk is the VESA path (start/order
  screens): the 4F05 bank switching and the transfer-buffer copy. Check it in DOSBox-X with
  640/800/1024-wide start images.
- `remap_screen_rect` and `remap_sprite_shadow` advance `vram` linearly. In real mode the offset
  wrapped within the A000 segment. This only matters for pages near the 64 KB end of VRAM, and
  the game doesn't use those.

## Requests for other modules

- None new. `g_last_font` (savegame.h) is used as a plain `FontHeader *`, so the old
  `g_646a/g_646c` request is resolved.
