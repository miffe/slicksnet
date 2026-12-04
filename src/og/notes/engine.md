# Package "engine": sprite.c, xms.c, xmsimg.c

All three compile cleanly with `./cc.sh` (no warnings). Ported from the disassembly (decompiled C
used only as a guide).

## Status

| Function | Addr | Status |
|---|---|---|
| sprite_set | 2d1d:0002 | done |
| sprite_init_screen | 2d1d:00d3 | done |
| sprite_register_image | 2d1d:00fa | done |
| sprite_alloc_table | 2d1d:0151 | done |
| sprite_create | 2d1d:018f | done |
| sprite_create_pixel | 2d1d:037e | done |
| sprite_add_frame | 2d1d:03d0 | done |
| sprite_create_anim | 2d1d:05a1 | done |
| sprite_add_frame_index | 2d1d:05ff | done |
| sprite_free | 2d1d:0641 | done |
| sprite_free_all | 2d1d:06e0 | done |
| sprite_draw | 2d1d:06ff | done |
| sprites_update_and_draw | 2d1d:091e | done (move/animate part split into static `sprites_move`) |
| **xms_init** | 2f7c:0006 | done – **new**, see below |
| xms_query_free / xms_alloc / xms_realloc / xms_free / xms_move_raw / xms_move | 2f7c | done (inline asm driver calls, register usage as in the original) |
| xms_store_converted_image, xms_copy_image_converted | 2ea1 | done |
| xms_store_reserve, xms_image_get_size, xms_save_screen_rect, xms_put_image, xms_free_slots_from, xms_load_image_file, xms_get_image | 2f8e | done |
| input_query_2f8e_0417 | 2f8e:0417 | **dropped** – not a function, see below |
| xms_draw_image | 2ff2:000a | done |

## XMS driver detection: `xms_init` (2f7c:0006) – action needed in `main`
The detection code was not in the function list. It sits at 2f7c:0006 (bytes 2f7c:0000-0005 are the
tail of the previous segment) and is registered in Borland's startup table (`_INIT_` record
`01 59 0006:2f7c` = far routine, priority 0x59), i.e. it ran **before `main`** via `#pragma startup`.
It does INT 2Fh AX=4300h; if AL==80h sets `g_xms_present=1`, gets the entry with AX=4310h into
`g_xms_driver` (ES:BX), then calls XMS function 00h and stores AL/BL/DL into DS:6f82/6f83/22c7
(never read anywhere; kept as statics in xms.c).
Open Watcom has no `#pragma startup`, so it is exported as `void xms_init(void)`.
**Request (gameA/main):** call `xms_init()` as the very first statement of `main()`.

## `input_query_2f8e_0417` is a Ghidra near-call wrap bug
2f8e:0417 is in the middle of `xms_free_slots_from`. The only "caller", `tuning_part_price`
1fcc:2ece, does `PUSH CS; CALL near` with a 16-bit displacement; Ghidra didn't wrap the target at
64K. Real target = (0x2fcf7 - 0x1fcc0) mod 0x10000 = **1fcc:0037 = `car_free_weapon_capacity(player,
part)`** (args pushed are `(char player, char part)`, result used as AL).
**Request (front/tuning):** in `tuning_part_price` call `car_free_weapon_capacity` instead.
The same wrap bug produced `JMP 0x2000:0000 ; frag_1fcc_0340` inside xms_draw_image (2ff2:001d) –
it really is `JMP 2ff2:00e0` (the function epilogue). `frag_1fcc_0340` may be a similar artifact.
Removed from xmsimg.h.

## Signature changes (other modules call these)
- `xms_image_get_size(int slot, int *w, int *h)`: w/h are **far** pointers (code uses `LES BX`), was
  `int __near *`. Caller: load_slicks_dat.
- `xms_draw_image` now returns `int` (1 = invalid slot, else 0; was `void`; AL in the original).
  Caller load_track ignores it.
- `xms_put_image(..., uint page)` / `xms_draw_image(..., uint page)`: page offset is `uint` (was int).
- `xms_get_image` / `xms_free_slots_from` keep `int` return (original returns only AL: 0/1/2).
- `g_xms_driver` is now typed `XmsDriver` (`void (__far *)(void)`, typedef in xms.h) instead of
  `void *`. Only xms.c uses it.
- New: `void xms_init(void)`.

## Watcom `char` is unsigned (project-wide issue!)
Open Watcom's plain `char` is **unsigned** unless `-j` is given; Borland's is signed. The makefile and
cc.sh have no `-j`. types.h uses `char` for many signed fields (e.g. `Sprite.active` is negative for
dying sprites, `PlayerState.spin_dir` = ±1, …). My modules use explicit `signed char` casts so they
are correct either way, but **I recommend adding `-j` to CFLAGS in makefile and cc.sh** – otherwise
every package has to remember this.

## Faithfully preserved quirks / suspected original bugs
- `help_show` calls `xms_free(slot)` with an XMS **image slot number** as handle (XMS function 0Ah
  frees an EMB handle). xms_free itself is a correct XMS 0Ah wrapper; it stores AL (not BL) into
  `g_xms_error`.
- `xms_move_raw` without XMS returns whatever AL held in the original; the port returns 0 (only
  reachable through xms_move, which already returns 0 without XMS).
- `xms_move` rounds odd lengths up, so row copies in xms_save_screen_rect/xms_put_image touch one
  extra byte; xms_put_image handles odd widths by copying the last column via a 2-byte temp.
- Real-mode addresses for XMS moves are built as 32-bit `seg:off` and `+2` is added as a 32-bit value
  (carry goes into the segment) – kept (`XMS_REAL_ADDR(p) + 2`).
- `xms_copy_image_converted` reads from `data_offset - 2` (2 bytes of the previous image) and then
  overwrites them with w,h. No upper bound check on `slot`.
- `xms_load_image_file` leaks the loaded image if `xms_store_reserve` fails.
- `xms_store_reserve` allocates a new EMB whenever `g_xms_slot_count == 0` (even if one exists).
- `xms_free_slots_from` has no callers; kept.
- `sprite_create`: if a background buffer malloc fails the sprite is set inactive but its id is still
  returned (and `g_sprite_count` stays incremented). `sprite_set` runs before `nframes` is set, so a
  fresh slot uses the stale/uninitialised `nframes` (frame clamp may give frame -1 → frames[-1]); the
  image pointer is fixed up right after for image sprites.
- bg buffer size is `w*4*h+3` in sprite_create but `w*h*4+4` in sprite_add_frame.
- `sprite_add_frame` on a pixel sprite (bg_size 0) would `free()` the fake pointers 0000:0100.
  On malloc failure it frees one buffer but leaves both pointers set.
- Pixel sprites store their saved pixel in `bg_save[page]` as far pointer `0000:00pp`
  (`0000:0100` = nothing saved); kept via `MK_FP(0, value)`.
- Sprite lifetime ends only on page 1 (on page 0 lifetime is reset to 1).
- `sprites_update_and_draw` loops layers with a signed char; a layer of 127 would loop forever
  (as in the original).

## Globals
All owned globals defined with original initial values (`g_sprite_capacity=200`, `g_sprite_count=1`,
`g_sprite_page=1`, `g_xms_max_slots=1000`, …). `g_sprite_remap_palette` (DS:2014) is defined in
sprite.c as listed in globals.tsv although only spriteio.c uses it.
Private statics in xms.c: DS:22c7, DS:6f82, DS:6f83 (XMS version info).

## Requests for other modules
- main (gameA): call `xms_init()` first thing in `main()`.
- tuning (front): replace `input_query_2f8e_0417()` with `car_free_weapon_capacity(player, part)`.
- makefile/cc.sh owner: consider `-j` (signed char).
