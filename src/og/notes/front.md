# Package "front": tracklist.c, profiles.c, mainmenu.c, config.c, tuning.c

All five modules compile with `./cc.sh` with **no errors and no warnings** (built with `-j`, so plain
`char` is signed). I ported from my own disassembly (capstone, near calls resolved with 16-bit
wrap-around) because Ghidra's export is missing switch-case bodies (e.g. `mainmenu_loop`,
`parse_command_line`, `tuning_shop`) and **seven whole functions in segment 1fcc** that were never
added to the function list.

## Status per function

All functions in modules.tsv are **done**, except `frag_1fcc_0340`, which was **dropped** (see below).

| Module | Functions |
|---|---|
| tracklist | tracklist_find/add/remove/toggle/select_all/shuffle, scan_tracks, sort_track_names, tracklist_file_read/write, tracklist_menu, **track_info_screen 1fcc:00d4 (new)**, **track_select_menu 1fcc:0510 (new)** |
| profiles | profile_copy, profile_find_next, profiles_init_defaults, load_profiles, setup_race_players, **slot_assign_profile 1fcc:0db7**, **profile_edit_dialog 1fcc:0e12**, **select_profile_dialog 1fcc:1399**, **players_menu 1fcc:14ed** (all new) |
| mainmenu | mainmenu_init/draw/loop, load_car_images, title_show_help, show_race_results, draw_time_value, draw_track_name_and_record, draw_loading_progress, wait_key_or_joystick, **play_menu_click 1413:0372 (new)**, **calc_profile_top10_scores 1fcc:37a9 (new, no callers)** |
| config | copy_settings_block, save_config, load_config, load_language, apply_game_mode_rules, init_default_settings, select_language_menu, read_current_date, parse_command_line, parse_int, **options_menu 1fcc:1cb6 (new)**, **keys_config_dialog 1fcc:52eb (new)** |
| tuning | car_free_weapon_capacity, player_has_upgrade_over4, tuning_part_price, init_player_offsets, tuning_nth_available_part, ai_buy_upgrades, tuning_draw_columns, tuning_next_human, tuning_shop, calc_player_car_stats |

### Undiscovered functions (not in modules.tsv)
Segment 1fcc had big unanalysed gaps (00d4-0340, 0510-13d5, 14ed-2291, 52eb-58dc, 37a9-393c). They
are only reachable through `PUSH CS; CALL near` from switch-case bodies Ghidra never decoded.
- `1fcc:00d4 track_info_screen(track, animate)`: TOP10, name, author and preview, plus pixel
  "shimmer" until a key is pressed.
- `1fcc:0510 track_select_menu()`: track menu (main menu item TRACKS).
- `1fcc:0db7 slot_assign_profile(slot, profile)`: swaps a non-shared profile out of other slots.
- `1fcc:0e12 profile_edit_dialog(profile, is_new)`: profile editor.
- `1fcc:1399 select_profile_dialog(sel, x, y)`: profile list popup.
- `1fcc:14ed players_menu()`: main menu item PLAYERS.
- `1fcc:1cb6 options_menu()`: main menu item OPTIONS. Ghidra had decoded it mid-instruction.
- `1fcc:37a9 calc_profile_top10_scores()`: I found no callers (no far call, near call or
  pointer). It is ported anyway and declared in mainmenu.h.
- `1fcc:52eb keys_config_dialog(x, y)`: controller setup. It is also called far from
  1413:46aa (in-race popup menu). **I named it `keys_config_dialog` to match the extern in
  hud.c.**

Small helpers in other segments whose **only callers are in my code** are ported as `static`
helpers or into my modules:
- 1413:0372 `play_menu_click` → mainmenu.c, exported.
- 1413:0a4e `read_track_author` → tracklist.c, static.
- 1413:0885 `joystick_recenter` → config.c, static.
- 1413:0e35 `clear_all_top10s` → config.c, static.
- 1413:4239 `key_name_index` → config.c, static.
- 2c4a:000b `show_pcx` → profiles.c, static.
- 3018:0005 `color_dialog` (RGB picker) → profiles.c, static.
- 3053:0008 `show_image` → tracklist.c, static. Only the path taken by the single call site is
  ported: palette argument NULL, so the unknown routine 2a0b:0008 is not needed.

### frag_1fcc_0340 – dropped
This is not code of mine. Ghidra did not wrap a near `JMP` in `xms_draw_image` (2ff2:001d) at
64K. The real target is 2ff2:00e0, the function's own epilogue; the engine package already
fixed that. The bytes at 1fcc:0340 are the middle of `track_info_screen` (1fcc:00d4). None of my
functions call it. The `input_query_2f8e_0417` call in `tuning_part_price` is
`car_free_weapon_capacity` (1fcc:0037), which is what I call.

## Signature changes (functions other modules call)
- `setup_race_players(char no_computer, signed char car_mode)` and
  `profile_find_next(int, signed char)`: these are only type changes, since car_mode < 0 matters.
  With `-j` they behave the same as plain `char`.
- `draw_time_value(int x, int y, uint value, FontHeader *font, char both_pages, char align)`:
  - The 5th parameter means "also print on the hidden page".
  - The 6th is the font_print alignment, shifted left by 2.
  - The value is clamped as unsigned to 17999.
  - The parameter order is unchanged, and the existing callers in top10.c and hud.c are
    compatible.
- `show_race_results(int *points)`: no change.
- `tracklist_menu` and `tracklist_file_write` now return `char`. The originals returned AL;
  `tracklist_file_write` returns 0 on success and 1 if SLICKS.TRK can't be created.
- `scan_tracks(char *pattern)`: the parameter is only renamed.

## Renamed / retyped shared globals
Compatibility `#define`s for the old names are in my headers.
- `g_4512` (uchar) → **`int g_car_count`**. The original reads and writes it as a word.
  `#define g_4512 g_car_count` is in profiles.h.
- `g_4648`/`g_464a` → **`char *g_track_names`**: one far pointer, the file list.
  `g_464c` → **`int g_track_count`**. tracklist.h defines `g_464c` and also `g_4648`/`g_464a`
  as `FP_OFF`/`FP_SEG` rvalues.
- mainmenu globals:
  - `g_1795` → `int g_menu_glow`.
  - `g_179a` → `int g_load_progress`.
  - `g_63f5` → `int g_demo_saved_track`.
  - `g_6461`/`g_6463` → `int g_demo_saved_slots[4]`.
  - Macros for the old names are in mainmenu.h.
- `g_00c7` → `char g_weapon_size[8]` in tuning.h.
- **New shared globals:**
  - `byte g_profile_colors[100][6]` (DS:0159, profiles.h): saved in SLICKS.PLR, copied to
    `g_player_colors`.
  - `char *g_lang_strings[15]` (DS:449a, config.h): the language strings. hud.c already uses this
    name; nobody else defines it.
- New private statics:
  - track menu cursor/top (DS:16eb/16ed).
  - track author (DS:4520).
  - option names (DS:14b6), game mode names (DS:15ab).
  - key scancode/name tables (DS:03bf/0404), default keys (DS:064b).
  - car weapon capacities (DS:0132), weapon refill prices (DS:010f).
  - performance tables (DS:17cf/17d6).

## File formats
These follow the original reader/writer exactly.
- **SLICKS.CFG:**
  - Bytes: 0x0e, BIOS-date checksum byte, g_0583.
  - BE words: config date, g_0580, g_05c6.
  - 20 key-binding bytes.
  - 13 BE option values.
  - 4 × (BE slot profile + joystick device byte).
  - g_05ce.
  - 2 × (dead zone byte + BE centre x + BE centre y).
  - 60 bytes of track dir.
- **SLICKS.PLR:**
  - 0x97, then a BE count of the non-built-in profiles.
  - Per profile:
    - 21-byte name.
    - 9 BE stat words.
    - 0.
    - Level.
    - 9 code bytes + 0x28.
    - Car.
    - Flags.
    - 6 colour bytes.
- **SLICKS.TRK:**
  - Header "SSTrk\x1a", then a BE list count.
  - Per list: BE track count, 21-byte name, 8 bytes per track.
  - It is rewritten through DEL_THIS.$$$.

## Deviations (original bugs not reproduced) and things to know
- `fclose(NULL)`, `fgetc(NULL)`: the original called them when a file was missing. This
  affects:
  - SLICKS.CFG and SLICKS.PLR loading/saving.
  - DEL_THIS.$$$.
  - the track author read.
  - the TOP10 scan.
  These calls are guarded now. The visible behaviour is the same.
- `tracklist_file_read(index, NULL)`: the original stored 0L through the NULL pointer, which
  clears the INT 0 vector at 0000:0000. This is now guarded.
- players_menu, A/C keys (cycle car): the original also did this when the cursor was on
  ADD/MODIFY/DELETE/EXIT. It then read `g_slot_profile[4..7]`, i.e. bytes after the array. It is
  now limited to the 4 slots.
- options_menu, ENTER/LEFT/RIGHT on CONTROLLERS, CLEAR TOP10s or EXIT: the original also ran
  the generic value-adjust code for options 13/14. That code works on the memory after
  `g_settings`, which is the option-name table. LEFT/RIGHT on CONTROLLERS overwrote the start of
  the "SOUNDS" label. This is skipped now.
- `tuning_draw_columns`: the return value is uninitialised in the original when no column
  matches; it is now 0.
- `color_dialog`: the original initially compared the BIOS tick against an uninitialised local;
  it is now 0.
- **GameOption layout:** the menu code reads the minimum as the *high byte* of `GameOption.min`
  (`cbw` of byte +3). The data has min words like 0x0101 (laps) and 0x0001 (most others). I kept
  types.h as is: g_settings is initialised with the exact original bytes, and the menu uses
  `OPTION_MIN()` (config.c). types.h should probably become
  `{int value; byte unk; signed char min; int max; byte step; byte type;}`. **Request (types.h
  owner).**
- `wait_key_or_joystick` in demo mode (`-D`): it calls Borland `sleep(100)`, which waits
  **seconds**, not ms (1000:22ba is Borland's gettime-based sleep). This is kept via `bc_sleep`.
- `mainmenu_loop`:
  - The idle timeout (2 s) produces the pseudo key 0x58 (attract demo).
  - It returns 0 to race (after `setup_race_players(0,1)`), 1 after loading a game, and -1 to
    quit.
- `tracklist_menu`: the loop sets `done` at the start of each pass, so it handles exactly one
  action per call (as in the original).

## Requests for other modules
- **main (gameA):** `parse_command_line -d<n>` sets `g_show_xms_usage` (DS:05c5) and
  `g_video_mode` (DS:0094). main.h says DS:05c5 is "never set", but `-d` does set it.
- **types.h owner:** the GameOption layout question above.
- **hud (gameB):** `keys_config_dialog(int x, int y)` is now defined in config.c (declared in
  config.h). hud.c's local extern matches.
- **loadgfx:** I use `g_44e6[0x1a]` (DS:4500) as the menu click sample.
- Other undiscovered functions I ran into that are **not** mine: 1413:0ef8 (gameA; reads key
  bindings) and 2a0b:0008 (palette routine called by 3053:0008 when given a palette).
