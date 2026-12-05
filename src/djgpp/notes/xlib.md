# Package xlib (DJGPP): modules `xlib` and `cpu`

`./build.sh check xlib cpu` compiles with zero errors and zero warnings (-Wall). **Untested at runtime**
(compile-only so far; it needs the rest of the game to link).

The behaviour notes of the Watcom port (`src/watcom/notes/xlib.md`) still apply: the argument order, the
game additions and all the kept original bugs are the same. That includes the x_shift_rect argument
mix-up, the x_put_masked_pbm_behind Read Map value, the x_get_pbm pixel width and pad byte, the
x_set_splitscreen PhysicalStart* values and the missing negative-line clamp, the "−3 per column" step in
x_flip_pbm, and the wasted multiply in x_put_pbm_region.

## xlib.c: C rewrite of src/watcom/xlib/*.asm

Each of the 34 asm routines is now one C function, translated instruction by instruction from the
byte-verified asm. It uses `VGA_MEM` and `outportb`/`outportw`/`inportb`. There is no inline asm. The
port I/O sequences (indices, values, order, word vs. byte writes, cli/sti → `disable()`/`enable()`) are
the same as in the asm.

16-bit semantics emulated on purpose:
- **VRAM offsets are `u16`** and every access is `vram[(u16)offs]`, so DI/SI wrap at 64 KB just as they
  did. The pattern-buffer pointer cycles through 0xFFFC..0xFFFF via the wrap, as in the original.
- Products with `ScrnLogicalByteWidth` keep only the low 16 bits (MUL → AX). Divisions are 16-bit
  unsigned, as in the asm. The `idiv` in x_set_triplebuffer divides 0:height, so it's effectively unsigned.
- Signed vs. unsigned compares and SAR vs. SHR follow the asm (for example, x_cp_vid_rect uses `shr` for
  dest_width·y but `sar` everywhere else). `js`/`jns` on a subtraction are written as
  `(i16)(a - b) < 0`: the sign of the 16-bit difference, not a true compare. That affects
  x_adjust_splitscreen, x_set_double/triplebuffer and x_set_cliprect.
- The clipped rect routines compare the bottom/right clip against the **original** start coordinate,
  as the asm does.
- Counters: row counters are bytes (height 0 = 256 rows). Where the asm used `LOOP` with CH = 0
  (masked/flipped/behind columns, the CRTC table loop), the counter is a 16-bit do-while (0 = 65536).
  Where it used `rep movs` with the count in CL (x_put_pbm, x_get_pbm, region), 0 copies nothing.
- The plane mask is rotated with an 8-bit ROL/ROR and the carry is added to/subtracted from the start
  offset (`adc di,0` / `sbb di,0`).
- x_put_pbm_region's source offset is a 16-bit SI relative to the bitmap start, so a "negative" row
  tail (region wider than the bitmap) wraps the same way.
- Latch operations (pattern fill, x_cp_vid_rect, x_shift_rect) go through a `volatile byte *`, so the
  VRAM read that loads the latches is never optimised away.
- `rep stosw` over the screen segment (clear_vram: 0FFFFh words with wrap; x_set_mode: 8000h words) is
  a 64 KB `memset` with all planes enabled, which gives the same result.

Structure: x_page_flip and x_set_splitscreen share the `StartAddrEntry` tail as the static
`x_set_start_addr_entry()`. The `SetLineCompare` macro is `x_set_line_compare()`. The common code of the
clipped rect routines is `x_clip_rect()`, and the width/mask setup is `x_rect_masks()`. x_flip_pbm's jump
into x_put_pbm (`UnFlipped`) is the shared `x_put_pbm_unflipped()`.

## DPMI-specific

- INT 10h (mode 13h, text mode) and INT 33h (mouse reset/position/range) use `dosx_int()` with
  `__dpmi_regs`. These are register-only calls.
- x_set_mode keeps the mouse logic: `g_mouse_buttons = (AX & BX)` low byte. If that AND is nonzero,
  it calls INT 33h/3 and sets `g_x_mouse_x_scale = 1` if CX ≤ 240 (signed), else 2. It then sets the
  mouse ranges (INT 33h/8 and 9) whether or not a mouse exists.
- `g_x_screen_seg` (0xA000) is used through `REAL_PTR(seg, 0)` for the two full clears, as in the
  original. Everything else uses `VGA_MEM`.

## Header changes (xlib.h)

- `x_set_logical_width_internal(i16 width, i16 phys_width)`: the register interface (CX/BX) became C
  parameters. Only x_set_mode calls it.
- `g_x_mode_tables` is `byte *[14]` (it was a table of near pointers). The tables are the original bytes
  (DS:1b44..1d27), one static array per mode. X256Y400 and X256Y480 are kept but unreferenced, as in
  the original, including the X256Y400 count bug.
- `g_x_vsync_handler_active`, `g_x_vsync_flip_pending`, `g_x_vsync_start_lo/hi`, `g_x_vsync_pel_pan`
  are now `volatile` because the page-flip path busy-waits on `flip_pending`, which an ISR would clear.
  No other module uses them, and nothing ever sets the handler flag, so that path is dead in the game.
- The private parameter-block members (SplitScrnOffs, MouseRefreshFlag, MouseVsyncHandler,
  VsyncPaletteStart/Count) are `static` in xlib.c and are cleared by x_set_mode with the rest of the
  block.
- No types changed otherwise. The header already had i16/u16 (`uint` = 16-bit). Page offsets are `uint`
  (u16) VRAM offsets.

## Deviations that can't be reproduced (all unreachable in the game)

- x_set_splitscreen: the high byte of PhysicalStart* was the caller's AH (garbage). Here it is 0, and
  the low byte is the AC mode-control value, as before.
- x_set_mode with a **negative** mode: the original passed the signed `> 13` check and read a garbage
  near pointer from before ModeTable. Here that would read outside `g_x_mode_tables`. The game only uses
  mode 0.
- Return values that were left over in AX (x_set_mode = −1 on error, clipped rects = 1, the
  double/triple-buffer DX) were already `void` in the Watcom port.
- A 16-bit `movsw` straddling offset 0xFFFF would have faulted in real mode. Here everything is byte-wise
  with wrap.

## cpu.c

`detect_cpu_type()` returns `i16` (matching cpu.h) and uses GCC inline asm in 32-bit code. It toggles
EFLAGS.AC (bit 18): if it doesn't stick, the result is 3 (386); otherwise 4 (486+). EFLAGS is restored
afterwards. The 8086/186/286 branches are dropped: a DPMI program is always on a 386 or later, and in
protected mode FLAGS bits 12–15 are IOPL/NT, so the original tests wouldn't be meaningful. The result
values and main()'s use are unchanged.

## Requests

- joymouse: `g_mouse_buttons` stays a 1-byte `char` global (xlib writes it).
- main.c (not mine): it calls `detect_cpu_type()` and casts the result to `(signed char)`. That still
  works with the `i16` return.
