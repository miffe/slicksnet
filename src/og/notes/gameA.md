# gameA package notes (main, controls, loadgfx, track, top10, savegame)

All six modules compile with `./cc.sh` and give no errors or warnings: main.c, controls.c, loadgfx.c,
track.c, top10.c and savegame.c.

## Function status
Every function in modules.tsv for gameA is **done**. Nothing is partial or TODO.

- main: get_time_ms, show_text_screen, print_colored_text_line, print_exit_order_info,
  check_free_memory, main, rnd, randomize_seed.
- controls: read_player_joystick, keyboard_to_controls.
- loadgfx: build_player_color_gradients, load_fonts, load_game_graphics, load_samples,
  opl_silence_channels, load_slicks_dat, recolor_car_sprite, find_car_sprite_markers,
  build_car_shadow_sprite, sprite_transform_swapped, load_player_car.
- track: draw_track_object_preview, shuffle_start_positions, draw_track_preview, draw_dither_rect,
  smooth_track_edges, track_map_get, precompute_line_of_sight, track_map_set,
  track_stamp_object_mask (rewritten from the asm and its jump table at 1413:17c7), load_track,
  is_track_solid (rewritten from the asm and its CS table at 1413:2881), trace_line_collision.
- top10: top10_load, top10_save, draw_top10_list, top10_clear_and_save (1fcc:00a4).
- savegame: load_saved_game, save_game_file, savegame_file_dialog, menu_load_game, menu_save_game.

### main
- **RNG:** Borland's LCG is in `bc_rand`/`bc_srand`, which are static in main.c.
  - The seed starts at 1.
  - `rnd(n)` returns `(long)rand()*n/0x8000`.
  - `randomize_seed()` calls `srand((uint)time(NULL))`.
- **Startup:** `main()` calls `game_startup()` first (startup.h), as the coordinator asked.
- **Coloured exit text:** Borland's `putch` respected `textattr`. It is emulated by the static
  `con_putch_attr` (BIOS INT 10h AH=09, then advance the cursor, wrap and scroll). This could move to
  bcompat.
- **Exit order info:** `print_exit_order_info` is only reached when `g_country_code == 358` (Finland).
  init_country_info in startup.c sets DS:22be.

## Deviations from the original (on purpose)
- **argv[1] check:** main only tests `argv[1]` (for '$', '*' and '~H') when `argc > 1`. The original
  dereferenced `argv[1]` even when it was NULL.
- **fclose(NULL):** the original called `fclose(NULL)` when SLICKS.REK or a preview track was
  missing. That was harmless in Borland's RTL; the port guards it with `if (fp)`.
- **Uninitialised file name:** `menu_load_game` and `menu_save_game` clear their file-name buffer
  first. The original left it uninitialised, so cancelling the dialog tested garbage.
- **Undocumented flag:** the "SAVE AS" `text_input_dialog` uses flags 0x1b. Bit 0x10 has no TI_
  name in ui.h.

## Original bugs kept on purpose
- **File handle leak:** `load_track` returns 1 for tracks older than version 0x7d without closing
  the file.
- **load_track return value:** the asm sets `AL = 0` after `x_page_flip`, so the port returns 0.
  The decompiled `x_page_flip() & 0xff00` was an artifact.
- **Delete in the save dialog:** after deleting, `savegame_file_dialog` returns 0 with
  "NAME.SSS" in the buffer, so the caller appends ".SSS" again and the load/save fails.
- **"NO FILES TO LOAD..":** in this case it returns 0, which means "chosen", although no name was set.
- **Empty player slots:** `save_game_file` writes `g_profile_names[g_slot_profile[p]]` even for
  empty slots.
- **Marker index unchecked:** `find_car_sprite_markers` does not range-check the marker index for
  0xff pixels.
- **Shadow sprite out of bounds:** `build_car_shadow_sprite` writes three pixels at coordinate
  `size`, which is one past the end.
- **Dead check:** `smooth_track_edges` checks `y == 190`, which is never reached.
- **TOP10 checksum:** in `top10_load`, the check byte is only read when the checksum word matched.
- **SLICKS.DAT special images:** `load_slicks_dat` asks `xms_image_get_size` for slot
  `g_dat_object_count` instead of `base + count`.
- **Unused handle:** `load_samples` calls `res_fopen("=/samples")` only to position the archive.
  The handle is never closed.

## Shared globals: renamed, retyped or new (please update your users)
- **main.h**
  - `g_0094` → `g_video_mode`
  - `g_05c5` → `g_show_xms_usage`
  - `g_223e`/`g_2240` → one function pointer, `g_controls_callback`
  - `g_22a8` → `uint *g_text_screen` (B800:0000)
  - `g_22be` → `g_country_code`. main.h keeps `#define g_22be g_country_code`.
- **top10.h:** `g_22bc` (date separator, '.') and `g_22bd` (date order 0/1) keep their names.
- **loadgfx.h**
  - `g_013c`/`g_013d` → `char g_special_block_ids[5]` ('O','P','Q','R','Y').
  - New: `char g_special_block_offset[5]` at DS:0141 = {0,-2,0,-2,0}. race_main_loop and play_race
    read DS:0141 too, so race should use this global.
  - `g_44e6`/`g_44e8` → `char g_44e6[30]`, the sample handles. The old `g_44e8` is `g_44e6[2]`.
  - New sprite pointers that had no global before (race/hud/weapons should use these):
    - `g_sprites_062b[3]`, `g_sprite_0637`, `g_sprite_063b`, `g_sprites_063f[3]`
    - `g_sprite_2816`, `g_sprite_281a`, `g_sprite_2822`, `g_sprite_2832`
    - `g_sprites_283a[8]`, `g_sprites_285a[3]`, `g_sprites_2866[4]`, `g_sprites_2876[3]`
    - `g_sprite_4494`, `g_sprites_63c0[13]`
    - `g_palette_6295`
- **track.h:** these scalars became real arrays (names kept):
  - `g_2b18[100]`, `g_2be0[100]`, `g_2d0c[100]`, `g_2ea4[30]`, `g_2ec2[30]`, `g_2ee0[10]`
  - `g_4e0b`, `g_5063`, `g_52bb`, `g_5513`, `g_576b`, `g_59c3`: each `int[300]`
  - `g_5d49`, `g_5e11`, `g_5ed9`, `g_5fa1`: each `int[100]`
  - `g_4e09` is now `int`.
- **savegame.h:** `g_646a`/`g_646c` → `FontHeader *g_last_font` (DS:646a).
  - **Action for font.c:** it still writes `g_646a = FP_OFF(font); g_646c = FP_SEG(font);`. It
    must become `g_last_font = font;` or the build will not link.
- **controls.c:** `g_068a` (joystick poll interval, initial value 3) keeps its name.
  - New statics, private to controls.c:
    - DS:0682 poll timers
    - DS:629d previous fire state
    - DS:62a1/62b1 edge flags, which nothing else reads
- **Static copies of unnamed tables:** track.c keeps static copies of the 16-direction tables
  (DS:0662/0672) and the mask/edge tables (DS:068b, 06a9, 06cf).

## Prototype changes for functions other modules call
- `read_player_joystick(signed char player, signed char dt)`
- `draw_track_object_preview(int, int, uint, signed char variant)`
- `track_map_get(int x, int y, char layer)`: `layer` was called `surface`. 0 = ground layer,
  non-zero = upper (bridge) layer.
- `track_map_set(int x, int y, byte layer1, char layer0)`: the parameters were named
  `surface`/`height`.
- `is_track_solid(...)` now returns `bool` and takes `signed char player`.
- `trace_line_collision(...)` now returns `signed char` and takes `signed char scale` and
  `signed char player`.
- `recolor_car_sprite(signed char, byte *)`
- `find_car_sprite_markers(signed char, signed char, byte *sprite)`
- `load_player_car(signed char, char)`
- `print_colored_text_line(const char *)`
- `savegame_file_dialog(char *, const char *pattern, char)`

## Notes for other packages
- **race.c:** treat these as arrays:
  - `g_2988` and `g_2a50`: `int[100]`
  - `g_2ca8`: `char[100]`
  - `g_281e` and `g_2836`: far sprite pointers (loadgfx calls `sprite_load(..., (void **)&g_281e)`)
  - track.c accesses them through `(int *)&g_2988` style casts until race retypes them.
- **ai.c:** `g_2ef4[10]`, `g_ai_spot_x` and `g_ai_spot_y` (1-based) are filled by `load_track`.
  `g_2ea2` is filled by `precompute_line_of_sight`.
- **xlib:** none of my code uses an `x_*` return value.
