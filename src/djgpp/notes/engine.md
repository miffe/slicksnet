# Package "engine" (DJGPP): sprite.c, xms.c, xmsimg.c

`./build.sh check sprite xms xmsimg`: compiles, no warnings. Not run-tested yet (needs xlib etc.).
For the history of the 16-bit port (quirks kept from the original, Ghidra findings) see
`src/watcom/notes/engine.md`; everything listed there is still preserved unless stated below.

## xms.c – XMS emulated with ordinary memory
There is no point calling the real-mode XMS driver from protected mode, so the EMBs are plain
heap blocks (`calloc`/`realloc`). The API, return values and `g_xms_error` codes are unchanged.

- `xms_init()` (still called by `game_startup`, the #pragma startup priority 0x59 slot) just sets
  `g_xms_present = 1`. The XMS version/HMA statics (DS:22c7/6f82/6f83, never read) and
  `g_xms_driver` (DS:6f84) were removed – nothing else referenced them.
- **Handles**: up to 32 (HIMEM default), values `0x4C10 + 10*i` – HIMEM-like, never 0 and never
  a small number. This matters: `help_show` calls `xms_free(<image slot number>)` (original bug);
  with real HIMEM that failed with A2h, and with these handle values it still does, instead of
  freeing the image store block.
- **Handle 0 in moves** = conventional memory: the original passed a real-mode `seg:off`, the port
  passes the **flat 32-bit pointer** (`XMS_PTR_ADDR(p)` in xms.h = `(ulong)(uintptr_t)p`).
  VGA memory is `XMS_PTR_ADDR(VGA_MEM + (u16)ofs)` (xmsimg's `XMS_VGA_ADDR`). The original's
  "`seg:off + 2` carries into the segment" quirk is moot with flat pointers.
- `xms_move_raw` (0Bh): odd length → fail A7h (real XMS behaviour; xms_move always rounds up, so
  unreachable); invalid handle → A3h/A5h; offset past the block → A4h/A6h; offset+length past the
  block → A7h; copy with `memmove` (overlap allowed). Like the original, xms_move_raw does not
  report success in `g_xms_error`, only the failure codes it sets.
- `xms_query_free` (08h): `min(16384 KB − allocated, largest free DPMI block)` KB (the DPMI
  limit is ignored if the host reports 0xFFFFFFFF). Passes main's 500 KB check; the printed
  "xms %d" shows ≤16384. `xms_alloc` fails with A0h beyond that, A1h when out of handles.
- `xms_realloc` (0Fh) keeps contents, zero-fills growth; `xms_free` (0Ah) returns AL 1/0 and
  stores AL in g_xms_error as the original did.
- Block sizes are KB*1024 like real EMBs; size 0 allocations are allowed (1-byte malloc).

## xmsimg.c
Works unchanged on top of the emulation; changes:
- `XMS_REAL_ADDR(p)` → flat pointer; `MK_FP(0xA000,0)` → `VGA_MEM`; `farmalloc` → `malloc`.
- 16-bit arithmetic kept explicitly: directory offsets `(long)(i16)((slot-1)*8)` and
  `(i16)(count*8)` (sign-extended int like the original); VGA offsets are `u16` and computed as
  `(u16)(x/4 + (u16)(y*byte_width) + page)` (wrap at 64 KB like the 16-bit offset); the odd
  column write `vram[(u16)(vga_ofs + cols)]`; `data_offset += (u16)(...)` for the int products in
  xms_put_image; `size_kb = (u16)(capacity>>10) + 2` in xms_store_reserve.
- All `int` → `i16`, `uint` stays (now u16) per header signatures.
- xms_move rounds odd lengths up, so a row copy may read one byte past a heap/VGA source –
  harmless in flat memory (malloc granularity ≥ 8). All copies *into* heap buffers have even
  lengths (4wh+2, 4wh+4, 8, 4), so nothing is written past a buffer.

## sprite.c
- Pixel sprites' "saved pixel in the pointer" trick: `0000:00pp` far pointer → flat pointer value
  `0xpp`, nothing saved = `(byte *)0x100` (`PIXEL_PTR`, `SAVED_PIXEL`, `HAS_SAVED_PIXEL`).
  The original's `sprite_add_frame` on a pixel sprite would `free()` these fake pointers; under
  DJGPP that would crash (page fault). Nothing in the game does it (only image sprites get extra
  frames: race.c, weapons.c), so the original code path is kept unchanged.
- 16-bit semantics: x_fp/y_fp/vx/ax… are `i16` fields, so `x << 6`, `+= vx` wrap on assignment as
  before; `>> 6` is an arithmetic shift on the promoted i16 (= SAR). bg buffer sizes
  `(i16)(w*4*h+3)` / `(i16)(w*h*4+4)` and `malloc((u16)size)` like Borland's 16-bit size_t;
  depth-map index `(u16)(x + y*320)`; cull tests `(i16)(x + w) < -10` / `(i16)(y + h) < -10`.
- Plain `char` is signed in DJGPP as in Borland; the `SPR_*` signed-char views stay for clarity.

## Requests
None. (main/startup already calls `xms_init()` via `game_startup`.)

## Untested / risky
- Run-time behaviour not yet verified (needs the full build). Worth checking: track loading
  (load_slicks_dat: ~1000 slots), the help screen save/restore, the pause/config popup
  (xms_save_screen_rect + xms_free_slots_from) and the "Memory status" line.
