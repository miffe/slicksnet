# Package xlib: modules `xlib` (asm) and `cpu`

## Source / version matched

Downloaded from the x2ftp mirror (ftp.lanet.lv `.../x2ftp/msdos/programming/xlib/`): `xlib06.zip` (XLIB 06),
`xlib06p2.zip` (C++ port) and `xlib612.zip` (XLIB 6.1/6.11). Nothing from them was run.

The game uses an **XLIB 06-era library, customised by the game's author**:
- The mode tables (DS:1b44..1d27) and ModeTable (DS:1d28) are **identical to XLIB 06**, including the odd
  X256Y400 entry (count 8, 9 pairs).
- The parameter block (DS:1d44..1d94, 0x51 bytes, cleared by `x_set_mode`) is XLIB 06's **without** the
  768-byte `VsyncPaletteBuffer`. After it comes a `_SCREEN_SEG` word (0xA000), which XLIB 6.1 has, but
  only `clear_vram` and `x_set_mode` use it. Every other routine has `0A000h` hard-coded, as in XLIB 06.
- The code is XLIB 06 code with the game's argument order (bitmap/colour before page offset) and the
  additions listed below.

Every routine was written from the XLIB source and then checked against the original binary. I assembled
each module, disassembled it with wdis and diffed it with capstone against `ghidra/SLICKS_UNPACKED.EXE`.
**All 34 functions match instruction for instruction.** The only differences are DS offsets, which get
relocated at link time. The xmain data bytes match DS:1b44..1d9b, and the table pointers differ only by the
segment base.

## Files

| File | Segment | Functions |
|---|---|---|
| `xlib/xlib.inc` | – | equates, `WaitVsyncStart`/`WaitVsyncEnd` macros, `.model large` |
| `xlib/xlibvars.inc` | – | externs of the xmain variables the other modules use |
| `xlib/xmain.asm` | 25ee | all of 25ee, plus all XLIB data except the clip masks (also defines DS:22a0, DS:22c5) |
| `xlib/xrect.asm` | 2579 | rect fill/pattern (+clipped), x_cp_vid_rect, x_shift_rect; clip masks DS:1b3c |
| `xlib/xpbitmap.asm` | 25b9 | x_put_masked_pbm, x_put_pbm, x_flip_pbm, x_get_pbm |
| `xlib/xpbmbhnd.asm` | 25b0 | x_put_masked_pbm_behind (game addition) |
| `xlib/xpbmregn.asm` | 256c | x_put_pbm_region (game addition) |
| `xlib/xpoint.asm` | 25e8 | x_put_pix, x_get_pix |
| `xlib/xplanes.asm` | 25e1 | x_set_write_plane, x_put_pix_noplane, x_set_read_plane, x_get_pix_noplane (game addition) |
| `xlib/vgaretr.asm` | 2f7a | vga_wait_retrace_end (not XLIB) |
| `cpu.c` | 2566 | detect_cpu_type (Watcom `_asm`, 386 opcodes as `db`) |

`ASM_OBJS` in the makefile now lists the 8 asm objects. Everything assembles and compiles cleanly with
`./cc.sh`.

wasm quirks (for whoever touches these files):
- `@@` local labels are **not** scoped per proc in wasm, so I used unique `PREFIX_Label` names.
- `ERROR` can't be an equate: `.data` then fails with "Symbol 1 is not defined". It's called `X_ERROR`/`X_OK`.
- TASM `ARG`/`LOCAL` are replaced by `equ word ptr [bp+n]` (equates can be redefined per proc).
- Procs are `proc far` with explicit `retf`. Internal far calls use `push cs` + `call near ptr`, as in
  the original.

## Status per function: all done, all byte-verified

| Address | Function | Differences from stock XLIB 06 (kept as in the game) |
|---|---|---|
| 25ee:0000 | x_set_logical_width_internal | XLIB `SetLogicalScrWidth`, but far. RightClip = byte width − 1 (inclusive). Register args CX/BX; not C callable. |
| 25ee:0062 | x_clear_vram_vsync | XLIB `clear_vram`, but far/public; uses `_SCREEN_SEG`. |
| 25ee:0087 | x_set_mode | Adds mouse handling. After INT 10h it resets the mouse (INT 33h/0): `g_mouse_buttons` = buttons & AX. If there's a mouse, INT 33h/3: `g_x_mouse_x_scale` = 2 if the cursor x is > 240 (signed compare), else 1. At the end it sets the mouse range: INT 33h/8 (0..phys height) and /9 (0..phys width), whether or not a mouse exists. After setting the dot clock it waits for a vsync. Returns garbage (AX from INT 33h). |
| 25ee:0185 | x_select_default_plane | same |
| 25ee:01a1 | x_set_splitscreen | same, including the XLIB bugs: PhysicalStart* get the AC register value instead of 0; the `jns` uses flags from `dec dx`, so a negative line is never clamped. |
| 25ee:026c | x_page_flip | XLIB `x_set_start_addr` is gone. The original still contains its unreachable prologue (25ee:02bc..02da, 31 bytes, nothing refers to it), which I omitted. Otherwise same. |
| 25ee:035d/03d3/044c | x_hide/show/adjust_splitscreen | same (the line-compare code is a macro `SetLineCompare`) |
| 25ee:04ca/0532 | x_set_doublebuffer / x_set_triplebuffer | same (the "return" is DX from the MUL) |
| 25ee:05ae | x_set_cliprect | same |
| 25ee:05d7 | x_text_mode | Sets the mode in `g_x_text_video_mode` (DS:22a0, = 3) instead of `mov ax,3`. |
| 25ee:05e5 | x_wait_vsync | same |
| 2579:0004/0061 | x_rect_fill_clipped / x_rect_fill | Arguments are (…, color, page). The clipped version uses RightClip+1. |
| 2579:00e4/0148 | x_rect_pattern_clipped / x_rect_pattern | Arguments are (…, pattern far*, page). RightClip+1. |
| 2579:0218 | x_cp_vid_rect | Arguments are (sx0,sy0,sx1,sy1,dx,dy,src_w,dest_w,src_page,dest_page). |
| 2579:02dc | x_shift_rect | **Original bug reproduced:** it reads dest_left from `[bp+6]`, dest_top from `[bp+8]` and screen_offs from `[bp+10]`, i.e. the source's slots. This probably comes from an untyped TASM `ARG` list. Never called. |
| 256c:0000 | x_put_pbm_region | Game addition, based on x_put_pbm. Draws bitmap rows ry..ry+rh−1 and byte columns rx/4..rx/4+(rw+3)/4−1 at (x+rx/4*4, y+ry). It computes `ry*LogicalByteWidth` and throws the result away (kept). |
| 25b0:0006 | x_put_masked_pbm_behind | Game addition: a masked put that writes a pixel only if the current screen pixel is ≤ max_bg_color. **Suspected original bug, kept:** it writes the map-mask value (0x11<<n) to the GC Read Map register, and that register only uses bits 0–1. So it tests plane 1,2,0,0 instead of the write plane. |
| 25b9:0084 | x_put_masked_pbm | Arguments are (x,y,bitmap,page). |
| 25b9:00fa | x_put_pbm | Arguments are (x,y,bitmap,page). Has `nop`s in the loops, as in the game. |
| 25b9:0170 | x_flip_pbm | Arguments are (x,y,bitmap,mirror,page). mirror == 0 jumps into x_put_pbm. |
| 25b9:01ed | x_get_pbm | Arguments are (x,y,width,height,bitmap,page), and **width is in pixels**. It stores (w+3)/4 as the byte width and appends one byte (4−w%4)%4 after the planes, so the buffer must hold 2+4*W*H+1 bytes. |
| 25e1:* | x_set_write_plane, x_put_pix_noplane, x_set_read_plane, x_get_pix_noplane | Game addition: x_put_pix/x_get_pix split into a plane-select part and an access part. |
| 25e8:0002/0032 | x_put_pix / x_get_pix | x_put_pix arguments are (x,y,color,page). |
| 2f7a:0008 | vga_wait_retrace_end | Busy-waits while 3DAh bit 3 is set; preserves AX and DX. |
| 2566:000e | detect_cpu_type | Same algorithm and results: 0=8086, 1=186, 2=286, 3=386, 4=486+. The original left AH undefined (main only uses `(char)`); mine returns the value zero-extended. |

Not ported (dead code, not in modules.tsv): 25b9:0008..0083 sits between the end of 25b0's function and
x_put_masked_pbm. It is most likely XLIB's `x_flip_masked_pbm`, and nothing calls it. The same goes for
the stub at 25ee:02bc mentioned above.

## Signature changes (for other modules)

Argument count, order and meaning are unchanged everywhere. Return types now match what the code actually
returns:
- **Now `void`** (AX was left over from unrelated code): x_set_mode, x_select_default_plane,
  x_set_splitscreen, x_page_flip, x_hide/show_splitscreen, x_set_doublebuffer, x_set_triplebuffer,
  x_set_write_plane, x_set_read_plane, x_rect_fill(_clipped), x_rect_pattern(_clipped), x_cp_vid_rect,
  x_shift_rect. Note that the decompiled `uVar6 = x_page_flip(0,0); return uVar6 & 0xff00;` in
  1413:17d9 just passes on whatever was in AX, so that caller's return value is garbage (check that caller).
- `const byte *` for the bitmap and pattern inputs. `x_put_pbm_region` rh: `char` → `byte`.
  `x_cp_vid_rect` dest_width: `uint` → `int` (the code uses `sar`).
- Kept `byte` (not `int`) for `x_get_pix`/`x_get_pix_noplane`: the asm zero-extends.

## Globals

- All xlib-owned globals are defined in `xlib/xmain.asm`, in the original order and with the original
  values, under the names in globals.tsv.
- I also added the private, unnamed block members `SplitScrnOffs` (1d57), `MouseRefreshFlag` (1d83),
  `MouseVsyncHandler` (1d85), `VsyncPaletteStart`/`Count` (1d91/1d93). They're not public; they exist so
  the 0x51-byte block that `x_set_mode` clears has the right layout.
- **Renamed:** `g_22a0` → `g_x_text_video_mode` (byte, initial value 3) and `g_22c5` → `g_x_mouse_x_scale`
  (byte, initial value 1). No other module refers to either one. Nothing in the game reads
  `g_x_mouse_x_scale`.
- xmain.asm references `g_mouse_buttons` (DS:22c4), which joymouse owns: `extrn _g_mouse_buttons:byte`.
  joymouse must define it with C linkage (it's `char` there, which is fine).

## Requests / open questions

- joymouse: keep `g_mouse_buttons` a 1-byte global.
- C data references to these globals compile as `ss:`-relative (DGROUP), which assumes SS = DGROUP, the
  Watcom DOS large-model default. The asm defines them in `_DATA` (DGROUP).
