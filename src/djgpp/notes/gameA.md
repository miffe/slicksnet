# gameA (DJGPP): main, controls, loadgfx, track, top10, savegame

All six modules compile with `./build.sh check main controls loadgfx track top10 savegame` and give no
errors or warnings (-Wall). Nothing has been run yet. Read `src/watcom/notes/gameA.md` too: every
deviation and kept bug listed there still applies.

## Mechanical conversion
- Globals, parameters and returns that were `int` are now `i16`/`u16`, matching the headers.
- Locals that hold file words, coordinates, checksums or sums are `i16`.
- Only small loop counters stay `int`.
- `main` is `int main(int argc, char **argv)` (main.h changed to match).
- In track.c the race.c arrays (`g_2988`, `g_2a50`, `g_2ca8`) are used directly. The old
  `(int *)&g_2988` casts were removed because race.h now declares them as real `i16`/`char` arrays.
- `#pragma off/on (check_stack)` was removed from controls.c.
- No `__far`, `MK_FP`, `FP_*` or inline asm was left in these modules.

## Emulated 16-bit semantics
- **trace_line_collision:** the asm at 1413:2d8f and 1413:2e63 is `imul; cwd; idiv`, which
  truncates the product to 16 bits. The port uses `(i16)(i * dx) / ady` and
  `(i16)(i * dy) / adx`. Lines longer than about 180 px can overflow 16 bits, so this affects real
  behaviour.
- **load_track start grid:** `g_player_x/y = (long)(i16)(start * 100 + sign * dir * 6)`. The value
  is computed in 16 bits and then sign-extended, as the original's `(long)(int)` did.
  `g_player_heading = (i16)(start_dir * 120)`.
- **Trial-period check (main.c):** `year * 372` exceeds 16 bits. The existing `(uint)` casts
  (`uint` = `u16`) give the original's wrapped sums on both sides of the comparison.
- **TOP10 checksums:** `uint` sums are `u16`, so they wrap the same way. `(uint)fgetc()` of EOF
  is 0xFFFF in both versions. The read order (check byte only read after the word matched) is
  unchanged.
- **RNG:** `s_rand_seed` is a 32-bit `ulong`.
  - `bc_rand` computes `seed = seed * 0x015A4E35 + 1` and returns `(seed >> 16) & 0x7FFF`.
  - `bc_srand(u16)` truncates `time()` to 16 bits, and the high word becomes 0.
  - `rnd(n) = (i16)((long)rand * n / 0x8000)`.
  - This is exactly Borland's behaviour.
- **get_time_ms:** `(long)time(NULL) * 100` wraps at 32 bits, as the original did (`-fwrapv`).
- **load_slicks_dat:** `malloc((u16)(w * h + 4))` keeps the 16-bit size (special blocks are
  small).
- **draw_dither_rect:** the counter is `uint` (u16) and is compared as `(i16)x < x2`, as in the
  original.
- **Collision map index (`track_map_get`/`track_map_set`):** `x + y * 320` is computed in 32 bits.
  - For on-map points (max 63999) it equals the original's 16-bit offset.
  - For off-map coordinates the original wrapped inside the 64 KB segment, while the port indexes
    linearly. Example: x = -1, y = 0 reads the byte just before the buffer in both versions (a heap
    header).
  - I did not wrap the index with `(u16)`. That could read about 1.5 KB past the 0xFA04 block,
    which may be unmapped under DPMI.

## Behaviour changes needed for protected mode
- **top10_load with a missing file:** the original never checked `fopen`. `fseek`/`fgetc`/`fclose`
  on NULL was harmless in Borland's RTL: the read value is never 2, so the table is cleared.
  - In DJGPP a NULL `FILE*` faults, so `fp == NULL` now takes the "not format 2" path: clear the
    table and return 0.
  - `load_track` then calls `fatal_error(path)` as before.
- **SLICKS.REK name buffer:** the original read up to 60 name bytes into DS:05cf, a 60-byte
  buffer. In the port `g_registered` is a single `byte` (tuning.c), so the src/watcom port overran it.
  - The name is now read into a local `char[61]` buffer (zeroed, so a name without a NUL cannot
    run off the end).
  - After validation and uppercasing, `g_registered = name[0]`. Nothing else reads the name
    (checked with grep), so the behaviour is the same.
  - The src/watcom (Watcom) port still has this overrun: `src/watcom/main.c` writes up to 60 bytes into
    the 1-byte `g_registered`.
- **Coloured exit text:** the BIOS `con_putch_attr` emulation was removed. It used Watcom's
  `bc_textattr`, which no longer exists. The port now uses DJGPP conio, which honours `textattr`
  and keeps the BIOS cursor in sync:
  - each character is written with `putch`;
  - the line-ending `puts("")` became `cputs("\r\n")`, so all output of the box goes through conio
    and does not mix with buffered stdout.
  - Small difference: when the last lines scroll the screen, the new line is filled with the
    current `textattr` (0x0f) instead of the BIOS teletype attribute. Both have a black
    background.
- **g_text_screen** (DS:22a8) can no longer be a constant initialiser. It is set to `TEXT_MEM` in
  `main()` right after `game_startup()`. Only `show_text_screen` uses it.
- **load_track's "Unable to load track block" printf:** the unused extra `ftell(fp)` argument was
  dropped to fix a -Wformat warning. The output is identical.
- **keyboard_to_controls** runs inside the protected-mode INT 9 handler. It only touches globals
  and calls nothing.

## Requests / risks for other modules
- **race/ai owner:** `g_player_controls` (DS:4d27) is written by the keyboard ISR through
  `keyboard_to_controls`, but it is not `volatile`. Any loop that busy-polls it without calling a
  function could be optimised into a stale read; make it `volatile` if such a loop exists.
  `g_last_scancode` is already volatile.
- **tuning owner (optional):** `g_registered` could become the original `char[60]`. It is not
  needed now (see above).
- **Possibly out-of-bounds writes kept from the original** (these are flat array accesses in
  DJGPP):
  - `find_car_sprite_markers`: with more than two 0xff markers, `n >= 2` writes into the next
    player's entries of `g_car_marker_x` (and, for player 3, past the array; the original hit
    `g_car_marker_y` there).
  - `track_stamp_object_mask` indexes its tables with `(signed char)color` (colours ≥ 0x80 read
    in front of the table).
  - Both only matter with corrupt data.
- **Untested:** nothing has been run in DOSBox-X yet; this is compile-only.
