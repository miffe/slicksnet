# Package xlib (SDL3)

Port of `src/djgpp/xlib.c/.h`; behaviour notes of `src/djgpp/notes/xlib.md` (and og) still apply. `./check.sh xlib`: clean on host, djgpp, mingw. Untested at runtime (depends on plat_vga.c).

## Changes
- No VRAM pointer: every access is `vga_wr/vga_rd` (u16 offsets, wrap kept). Port sequences unchanged (`outp/outpw/inp`).
- `vga_write_block` used for the plain row copy in `x_put_pbm` / `x_flip_pbm(mirror=0)` (`x_put_pbm_unflipped`; write mode 0 semantic, identical to the byte loop). `vga_fill` (2 x 32 KB) for the full-screen clears (`clear_screen_seg`, replacing the `memset` on A000). Other loops (masked, latch copies, pattern, get_pbm, region) stay per byte through `vga_wr/vga_rd` (latch/masked semantics, or wrap of the source offset). Hot paths could use `VGA_PLANE()` (interleaved `vga_mem`) directly if profiling asks for it.
- Mouse: `x_set_mode` still calls INT 33h AX=0/3/8/9 via `int86`. Emulated: 0, 3, 8; **AX=9 (horizontal range) is not in the plat.h list (it lists 7/8 = horizontal/vertical)** – the original code sends 8 with DX=height ("vertical") and 9 with DX=width ("horizontal") as in real INT 33h (7 = horizontal, 8 = vertical). Call 9 returns carry set, registers unchanged, harmless; request: plat could accept AX=9 as no-op or map it as needed.
- `x_set_mode`/`x_text_mode`: BIOS mode via `int86(0x10)` (AX=0x13 / g_x_text_video_mode), then unchain/CRTC tweaks via ports as before.
- `OVERFLOW` macro renamed `CRTC_OVERFLOW` (clashes with mingw math.h).
- `__dpmi_regs`/`dosx_int`/`REAL_PTR`/`VGA_MEM` removed.

## plat_idle insertions
- `xlib.c: x_set_start_addr_entry`: wait on `g_x_vsync_flip_pending` (dead path, nothing sets the handler flag).
- All other wait loops poll `inp(0x3DA)` (`wait_vsync_start/end`, `x_set_start_addr_entry`, `vga_wait_retrace_end`, line compare) – no change needed.

## Requests
- plat: INT 33h AX=9 (see above) – optional.
