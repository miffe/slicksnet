# Package `ui` (DJGPP) – modules help, ui, lang

`./build.sh check help ui lang`: compiles with zero errors and zero warnings (-Wall).
The behaviour notes of the Watcom port (`src/watcom/notes/ui.md`) still apply unchanged – markup
parsing, the help key handling, dialogs and all kept original quirks are untouched.

## Mechanical conversion

- All `int` locals, parameters, returns and globals → `i16` (matching the headers, which were
  already converted). This also covers the help window globals `g_help_win_*` and
  `g_help_sel_link`, which are passed as `i16 *` to `help_parse_number` / `help_find_topic`.
- Exception: the three locals holding `fgetc()` results (`help_load_page`,
  `help_index_add_entry`, `help_build_index`) stay `int`; values are 0..255 or EOF, so there is no
  difference.
- No `__far`/`MK_FP` left. ui.c's own `BIOS_TICKS` macro (`MK_FP(0x40,0x6C)` pointer) was removed;
  it uses dosx.h's `BIOS_TICKS` (a volatile lvalue), so `*BIOS_TICKS` → `BIOS_TICKS`.

## 16-bit semantics emulated

- Buffer sizes passed to `malloc` that were computed in 16-bit ints are cast to `u16` (text input
  box, list box background `bg_size * 2`, side menu background, popup background, line editor
  field background, help topic buffer `max_topic_size + 10`). With the shipped call sites none of
  them come close to 64 KB, so this only documents the original arithmetic.
- `list_select_dialog`: the scrollbar products `inner_h * rows` and `(y2 - y1 - 10) * top` are cast
  to `i16` before the division, as the 16-bit code wrapped them (only matters for lists of several
  hundred entries).
- `help_index_add_entry`: the largest topic size is stored as `(i16)size`, as before.

## DPMI-specific

- `text_input_line` keeps `_bios_keybrd(_KEYBRD_READY)` (DJGPP `<bios.h>`) and the INT 21h AH=07h
  read via `intdos()` – both register-only calls, which DJGPP reflects to real mode correctly.
- `help_show` uses conio `getch()`/`kbhit()` (DJGPP libc, BIOS based) while `g_22a1 = -1`. This
  relies on the kbd module's protected-mode INT 9 handler passing keys on to the BIOS when
  `g_22a1 < 0` (as the original did); same for `text_input_line` with `g_22a1 = 1`.

## Requests / risks

- kbd package: the BIOS keyboard buffer must still be filled (old INT 9 chained) when
  `g_22a1 != 0`, otherwise help and text input will hang waiting for keys.
- Untested at runtime (compile-only check).
