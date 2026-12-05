# system package (SDL port)

Modules: kbd timer joymouse syslib startup cpu palette vesa screenshot font xms xmsimg mathutil resfile.
All compile clean (host, djgpp, mingw). Nothing run yet.

## Changes beyond mechanical
- **kbd / timer**: `dosx_isr_*` -> `plat_isr_*` (vector 9 / 8); handlers unchanged (EOI / port 61h acks are harmless).
  `g_bios_ticks` macro (kbd.h) points into `plat_bios_data`; it does not poll.
- **joymouse**: `joystick_read` no longer times port 201h or reads the BIOS LPT table. Mapping: game-port
  sticks 0/1 -> `plat_joy_read(0/1)`, LPT sticks 2+ -> `plat_joy_read(n)`. Analog sticks: dead-zone applied as
  before; a present stick is "calibrated" with a dummy centre (50, stored in `g_joy_center_x/y`, so config
  saving keeps working; a missing stick keeps centre 0 and reads 0/0/no buttons, like the timeout path).
  `g_joy_buttons[0]/[1]` keep the original packing (A in bits 0-1, B in bits 2-3 of [0]; B in bits 0-1 of [1]).
  LPT sticks are digital: SDL axis beyond +-50 -> +-100; button = bit 0. Mouse stays INT 33h via int86.
- **syslib**: `install_critical_error_handler` is a no-op (DOS INT 24h only). `gfx_reset_mode` clears with
  `vga_fill(0,0,0xffff)` (honours the map mask like the old memset on A000). `exe_get_image_size` unchanged (COFF
  probing is harmless; only used for "NAME.EXE/entry" archives).
- **startup**: `init_country_info` no longer calls INT 21h/3800h; it sets what DOS(Box) reports for country 1:
  `g_22bd`=0, `g_22bc`='/', `g_22be`=1. Nothing else needed removal (no nearptr/signal code here).
- **cpu**: `detect_cpu_type` returns 4 (486+) unconditionally.
- **palette**: `palette_fade(NULL)` uses a static zeroed 768(+8)-byte buffer instead of the real-mode IVT (screen
  goes to/starts black; g_palette_buf becomes zeros). Screen remap loops use `vga_rd`/`vga_wr` with u16 offsets.
- **vesa**: `vesa_init_mode` calls `plat_svga_set_mode` (failure returns 0x100) and synthesises the info buffer
  (granularity 64 at +4, size, resolution; 'V' check can't fail). Banking logic is unchanged: `vesa_next_bank` ->
  `plat_svga_set_bank`, pixels via `vga_wr` into the emulated window (slow-ish per pixel, only the start image).
- **xms**: handle 0 ("conventional memory, offset = pointer") can't hold 64-bit pointers. `xms_move` is now
  EMB->EMB only; added `xms_read(dst, handle, ofs, len)` / `xms_write(handle, ofs, src, len)` (exact lengths, no
  round-up to even; same error codes/bounds checks). `XMS_PTR_ADDR` removed. DPMI free-memory query removed
  (pool = 16 MB minus used). Callers outside xms/xmsimg: none.
- **xmsimg**: uses xms_read/xms_write; VGA<->store transfers go through `vga_rd` / `vga_write_block` in 256-byte
  chunks (`xms_store_from_vga`, `xms_load_to_vga`). Odd last column in `xms_put_image` written with `vga_wr`.
- **screenshot / font / mathutil / resfile**: no hardware changes needed (`inp(60h)` / `inp(300h)` are emulated).
  `font.c` `gus_io_delay` left as is (inp 0x300 returns 0xFF).

## plat_idle() insertions
- kbd.c `kbd_wait_key` (both loops), timer.c `delay_ms`, palette.c `palette_fade` tick wait, screenshot.c
  `take_screenshot` key-release wait (inp(60h) already polls; added for CPU time).
- `vga_wait_retrace_end()` (xlib, not mine) must poll via inp(3DAh) - already the case in plat.

## Requests / risks
- None for plat. `restore_bios_state`/`kbd_remove_handler` write BIOS flags in `plat_bios_data` (harmless).
- Untested: joystick button/axis behaviour with real SDL devices; SVGA start image speed on DOS.
