# Package gameB: race.c, ai.c, weapons.c, hud.c

All four compile cleanly with `./cc.sh` (no warnings; `#pragma disable_message(400)` because
char subscripts are intended – chars are signed with `-j`, like the original's CBW indexing).
A trial link of all current objects shows a single unresolved symbol from this package:
`g_sb_dma_buf` (see requests). Ported from the disassembly; the decompiled C was only used as a guide.

## Status

| Function | Addr | Module | Status |
|---|---|---|---|
| reset_players_race_state | 1413:23c5 | race | done |
| apply_sign | 1413:27d6 | weapons | done – it is really a **long abs()** (see signature changes) |
| player_wall_hit_snap | 1413:2899 | weapons | done |
| find_player_near_point | 1413:2c8c | ai | done (original reads past g_player_state for exclude_player 4, reproduced) |
| draw_player_hud_bars | 1413:3b1a | hud | done |
| draw_player_hud | 1413:3e7e | hud | done |
| dialog_adjust_value_0580 | 1413:4095 | hud | done (game speed %, keys from CS:4211 value table) |
| ai_steer_to_target | 1413:4258 | ai | done |
| popup_list_select | 1413:4491 | hud | done (keys CS:473f, inner switch CS:4733) |
| **spawn_dirt_particles** | 1413:476b | race | **new** – real function missing from the Ghidra list (between popup_list_select's tables and 494c), called from race_main_loop |
| find_nearest_opponent | 1413:494c | ai | done |
| next_weapon_with_ammo | 1413:4a0a | weapons | done |
| ai_target_in_line_of_fire | 1413:4a5d | ai | done |
| damage_player | 1413:4bf6 | weapons | done |
| spawn_explosion_sprites | 1413:4ce4 | weapons | done |
| explosion_blast | 1413:4d9d | weapons | done (called by race_main_loop for time bombs) |
| ai_update_player | 1413:4eac | ai | done |
| race_main_loop | 1413:5502 | race | done, split into static phase helpers (race_init, wait_frame, update_start_lights, update_special_blocks, update_cars/handle_controls/fire_weapon/move_car, update_flicker, update_projectiles/projectile_impact, update_car_state/emit_wheel_effects/check_laps/collide_cars/apply_surface/car_aftermath, draw_cars, handle_keys). All four switches reconstructed (weapon create CS:968d, projectile expiry CS:967d, wheel surface CS:963d, physics surface CS:9605, key value table CS:95dd/95f1). |
| intermission_menu | 1413:969d | race | done (keys CS:9be8) |
| **change_cars_dialog** | 1413:9c0c | race | **new** – real function missing from the Ghidra list (code after intermission_menu's table), called by intermission_menu (CHANGE CARS / F2) |
| play_race | 1413:9f82 | race | done (top10/score part split into static `score_race`) |

## Signature changes (cross-module)
- `apply_sign`: was `int apply_sign(int value, int sign)`; really `long apply_sign(long value)` (labs on a
  long pushed as two words; returns DX:AX). Only gameB calls it.
- `race.h` new: `void change_cars_dialog(int x, int y, char force)`, `void spawn_dirt_particles(int x, int y, char color, char player, char long_life)`.
- `popup_list_select` returns the original AL value (1 continue, -1/-2 quit) as int.

## Globals: new / renamed / retyped / dropped
- ai.c: `g_2ea2` → `char`; `g_2ef4` → `int[10]`; `g_6069` → `int`; **new** `g_ai_spot_x[100]` (DS:606b) and
  `g_ai_spot_y[100]` (DS:6133) replace `g_606d`, `g_606f`, `g_6135` (they were elements of these arrays;
  track.c already uses the new names); `g_ai_pit` → `signed char[4]`; DS:62c4 fire counter is a static.
- race.c: `g_2806` → `uint[4]`; **new** `g_player_weapon[4]` (DS:280e), `g_player_fire[4]` (DS:2812),
  `g_dir_dx[16]`/`g_dir_dy[16]` (DS:0662/0672, const); `g_281e`, `g_2836` are now `byte *` far pointers
  (**dropped** `g_2820`, `g_2838` = their segment words; loadgfx takes `&g_281e`/`&g_2836`, works);
  `g_2986` → `int`, `g_2988`/`g_2a50` → `int[100]`, `g_2ca8` → `char[100]`, `g_4510`, `g_5d47` → `int`,
  `g_num_players` → `char`, `g_player_sound_channel`/`g_player_451c` → `char[4]`.
  **Dropped** `g_44e7`, `g_44ed`, `g_44ee`, `g_44ef`, `g_44ff`: they are elements of loadgfx's sample
  table `g_44e6[]` (accessed as `SAMPLE(1/7/8/9/25)`). **Dropped** `g_65e4`: it is sound.c's
  `g_sb_dma_buf[0]` (DS:65e4).
- Private statics in race.c: DS:2d70 block sprite ids, DS:4db1/61fb last position outside walls,
  DS:03b8 finishing points {0,3,2,1,0}, DS:0146/014b/0150 block tables, DS:0562/056c/0576 per-car engine
  sound tables (read-only copies of original data in other modules' ranges).
- weapons.c: read-only weapon tables DS:0097..0127 (`g_weapon_*`, declared in weapons.h), they lie in
  main/tuning globals.tsv ranges but only race/ai/weapons use them.
- hud.c: colour caches `g_0737`, `g_62c1..3`, `g_447a/b` → `char`.

## Requests for other modules
- **sound**: make `g_sb_dma_buf` (DS:65e4) non-static and declare it in sound.h – race_main_loop's F3 debug
  key plots `g_sb_dma_buf[0]` (race.c declares `extern char *g_sb_dma_buf[2];`). This is the only
  unresolved link symbol from gameB.
- `keys_config_dialog` (1fcc:52eb) is provided by config – used by popup_list_select item 2.

## Original bugs / quirks kept on purpose
- move_car: `trace_line_collision` gets the address of the physics sub-step loop counter as out_x/out_y,
  so a wall hit overwrites the counter with the hit y coordinate (usually ending the sub-steps).
- check_laps: the reset of 'reset' blocks when the first car starts its final stretch uses a stale local
  ([bp-0x3c], last block type / projectile slot / particle sprite id) as table index. Reproduced with
  `s_tmp` assigned wherever the original assigned [bp-0x3c]; out-of-table indices read the original DS
  bytes that follow (DS:0141..0158 copy, then g_profile_colors).
- find_player_near_point with exclude_player 4 (missiles after 100 ticks, expired mines) reads
  g_player_state[4].jump_timer = DS:2992 = `g_2988[5]`.
- g_race_laps is set to 0 when the first car finishes (others finish on their next line crossing).
- Car-wall crash debris uses divisor (signed char)0x82 = -126.
- Unreachable palette blink (locals re-initialised every frame) kept in update_flicker.
- ai_steer_to_target contains an impossible condition (speed > 700 && speed < 300), kept.
- AI pit/stuck logic, damage scaling etc. keep 16-bit int overflow behaviour (int arithmetic as original).
- s_smoke_count / s_collided_with were uninitialised stack locals in the original; here static (0).
- play_race: an empty track name / finished playlist still runs the scoring/top10/intermission part
  (unless g_03be demo mode), as in the original.

## Open questions
- `PlayerState.unk_26` is the jump target height (set on ramps 13/14), `unk_34/unk_35` are the AI
  displayed-sprite direction and its timer; `g_player_464e` = "may collide with walls".
- Names of the 0x4dxx car physics coefficients (tuning) and 0x48xx car stats (loadgfx) are still
  generic; surface numbers (3/4 sand, 5/6 grass, 7/8 water, 11/12 snow, 13 ramp, 14 bump, 18 spin,
  27 slow, 30 pit) inferred from effects.
