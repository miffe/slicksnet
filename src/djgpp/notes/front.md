# DJGPP port – package "front": tracklist, profiles, mainmenu, config, tuning

Ported from `src/watcom` (see `src/watcom/notes/front.md` for the reconstruction notes: undiscovered
functions, kept/fixed original bugs, file formats). `./build.sh check tracklist profiles mainmenu
config tuning` compiles with **no errors and no warnings**. Nothing was run yet (other packages are
not finished), so everything below is **untested at runtime**.

## Mechanical conversion
- Every `int` in the five `.c` files is now `i16`. This covers globals, parameters, returns, locals,
  `(int)` casts and the `(int *)` word views of `ProfileStats`. The headers already used `i16`.
- Array subscript casts stay `(int)`, and so do `(int)sizeof` loop bounds. They are only there to
  silence `-Wchar-subscripts` and signedness warnings, and have no 16-bit meaning.
- `uint` is `u16` (types.h).
- `tracklist.h`: I removed the `g_4648` / `g_464a` compatibility macros. They expanded to
  `FP_OFF/FP_SEG(g_track_names)`, and nothing uses them. `g_464c` is kept.

## 16-bit semantics emulated explicitly
- **File formats are unchanged.** SLICKS.CFG, SLICKS.PLR and SLICKS.TRK are written through
  `fputc` and `fwrite_word_be(i16)` only, so every int is still 2 bytes (BE).
  - The profile stats are read and written as 9 `i16` words through `(i16 *)&g_profile_stats[i]`.
    `profile_copy` copies 10 `i16`s.
  - `profile_copy` keeps `strcpy`, not a fixed-size copy. The bytes after the NUL are written to
    SLICKS.PLR verbatim, so a different copy would change the file contents. GCC's `-Wrestrict`
    false positive is silenced locally with a pragma.
- **`g_05c6`** (u16, the RANDOM n track count): the original compared it as a *signed* int. The
  comparisons now use `(i16)g_05c6`. A plain `(int)` cast would have made it 0..65535.
- **`load_config`**: `g_config_date = (i16)(day + month*31 + year*372)`. `year*372` is more than
  16 bits, and the original wrapped it. Assigning to an `i16` already truncates; the cast makes
  that explicit.
- **SLICKS.TRK**:
  - The byte-skip loop bounds `ntracks*8` and `ntracks*8+21` are cast to `(i16)`, as in the
    16-bit loop compare.
  - The list-name buffer size is `malloc((u16)(count*21))`, because Borland's `size_t` was
    16 bits. The playlist size in `scan_tracks` is `(u16)(count*2+4)`; `count` is at most 10000,
    so this cast never changes the value.
- **Money and prices**:
  - `ai_buy_upgrades` keeps `cheapest` and `price` as `u16`, so the unsigned 16-bit compares
    against `(uint)g_player_money` are unchanged.
  - `g_player_money -= price` and `+= price/20` wrap at 16 bits because the target is `i16`.
  - In `tuning_draw_columns`, `price` is `i16` and `price *= capacity` wraps as in the original.
  - `tuning_part_price` computes in `long` and returns `(i16)price`. The cap is 32000, as in the
    original.
- **`init_player_offsets`**: `(int)0x8000` became `(i16)0x8000`, which is -32768 as in the
  original. All results are stored into `i16`, which reproduces the 16-bit wrap.
- **`parse_int`** returns `(i16)atol(s)`. `-s44100` therefore wraps to a negative int, and
  `snd_init(uint)` gets 44100 back, as in the original.
- **`calc_player_car_stats`**: the stat table is `i16[]`, and the results go into
  `g_car_perf` (`i16`). The values are small, so nothing overflows.

## DPMI and runtime changes
- `color_dialog` (profiles.c): the `MK_FP(0x40,0x6c)` tick pointer is replaced by `BIOS_TICKS`
  (dosx.h).
- `wait_key_or_joystick` (mainmenu.c): Borland `sleep(100)` (seconds), which was `bc_sleep` in
  the Watcom port, is now POSIX `sleep(100)` from `<unistd.h>`. It is still in seconds and still
  only runs in `-D` demo mode, so the behaviour is the same.
- Joystick port polling (`outp`/`inp` 0x201) uses the dosx.h macros. Real port I/O works under
  CWSDPMI.
- `read_current_date` uses DJGPP's Borland-compatible `getdate` / `struct date`.
- `select_language_menu` uses DJGPP conio: `textattr`, `wherey`, `gotoxy`, `putch`, `cputs`,
  `getch` and `clrscr`. `puts` goes through stdio, so I added a `fflush(stdout)` after it.
  That way the text is out before `wherey()` and the direct conio output.

## Requests / notes for other packages
- None of the shared signatures changed compared with the Watcom port, apart from the `int`→`i16`
  already done in the headers. `keys_config_dialog(i16, i16)` (for hud) and `g_lang_strings` are
  declared in config.h.
- The `GameOption.min` layout question from `src/watcom/notes/front.md` still applies. The code
  reads the high byte through `OPTION_MIN()`, which is endian-identical on x86.

## Risky / untested
- Everything above is compile-checked only.
- The menus depend on the xlib, ui, sound and engine packages for runtime verification.
