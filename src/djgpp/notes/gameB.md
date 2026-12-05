# Package gameB (DJGPP): race.c, ai.c, weapons.c, hud.c

Ported from `src/watcom/` (see `src/watcom/notes/gameB.md` for the reconstruction notes, kept-on-purpose
original bugs and signature changes – all still apply unchanged). `./build.sh check race ai weapons hud`
compiles with zero warnings.

## Mechanical conversion
- Every `int` (globals, locals, params, returns, struct fields, casts) → `i16`; `uint` is already
  16-bit. `(int)longexpr` casts → `(i16)`, so long→16-bit truncation is the same as before.
  Small loop counters were converted too (harmless, keeps one rule).
- `#pragma disable_message(400)` → `#pragma GCC diagnostic ignored "-Wchar-subscripts"` (char indices
  are intended; plain char is signed in DJGPP as with `-j`).
- No far pointers, inline asm, MK_FP or real-mode calls in these modules.

## 16-bit semantics emulated explicitly
Stores into `i16` variables/fields already truncate like the original (incl. `+=`/`-=` on headings,
jump_timer, timers). Intermediates that the 16-bit code computed in `int` and then *divided, compared
or widened* are cast back with `(i16)(...)`:
- race.c `update_cars`: spin `(i16)(spin_dir * dt * damage[2]) / 70` – **really overflows** (up to
  ±44955) in the original.
- race.c `handle_controls`: steering `turn` chain (3 multiplications each wrapped before `/`),
  engine power cap `(long)(i16)(max_power * 100)`, reverse power `(long)(i16)(-max_power * 33)`.
- race.c `apply_surface`: all 14 `car_stat * k / d` surface grip/power scalings (byte stats up to 255
  × up to 200 can exceed 32767 → wraps to negative like the original).
- race.c `collide_cars`: `(i16)(mass * 100) / mass`, `(long)(i16)(radius * 50)`.
- race.c `projectile_impact`: `(i16)(push * vx) / mass`.
- race.c `emit_wheel_effects`: wheelspin threshold `(i16)(stat * (10 - dmg/100) * 10) / 10`.
- race.c `update_special_blocks`: block velocity decay `(i16)(v * 10) / 11`.
- weapons.c `player_wall_hit_snap`: `(long)(i16)(cell * 100 + 50)`.
- hud.c ammo bar `(i16)(ammo * 20) / max_level`; `(i16)g_0580` comparisons (u16 → signed as before).
- wait_frame's `s_dt = (i16)(uint)ticks - (i16)(uint)last` keeps the 16-bit difference via the i16 store.

## Data-layout-dependent reads made explicit (original read neighbouring DS bytes)
- `g_dir_dx`/`g_dir_dy` are now one table `g_dir_table[34]` (race.c) with macros in race.h
  (`g_dir_dx` = table, `g_dir_dy` = table+16). Direction 16 (heading exactly 0x4b00, which
  apply_surface's spin plate leaves un-normalised until the next frame; read by
  ai_target_in_line_of_fire and fire_weapon) reads `g_dir_dx[16]` = `g_dir_dy[0]` as in the original;
  `g_dir_dy[16]` is DS:0682 (`g_joy_poll_timer[0]` low byte, a runtime value) – assumed 0.
- ai.c `ai_target_in_line_of_fire` with weapon -1 (no ammo at all): original read DS:00ee (high byte
  of g_weapon_lifetime[7] = 0) → now explicitly `range = 0`.
- Already handled in the Watcom port and kept: `excluded_jump_timer` (g_player_state[4] → g_2988[5]),
  `ds_byte_0141` (stale-index read in check_laps).
- Not emulated (too rare / other modules' layout): heading far out of range after a huge
  spin-plate increment (negative direction index), `g_car_marker_x[p][k][16]` crossing into the next
  row/array (loadgfx; flat within the 3-D array anyway).

## DPMI-specific
- race.c F3 debug plot of `g_sb_dma_buf[0]`: guarded with `!= NULL` (original read 0000:xxxx without a
  SB buffer; a NULL read faults under DPMI). The local `extern` was removed: sound.h now declares
  `g_sb_dma_buf`. If the sound package changes its type (e.g. to a DosBlock), only this one line
  needs adapting; the plot must use the near pointer of the first DMA half.

## Header changes (own modules)
- race.h: `g_dir_dx`/`g_dir_dy` externs replaced by `g_dir_table[34]` + two macros (users unchanged).

## Requests
- none.

## Untested
- Compile-only so far; no in-game run of the DJGPP build yet.
