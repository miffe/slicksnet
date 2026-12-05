# sdlnet – network version of the SDL3 port

Cloned from `src/sdl` at commit b307d77. Plan: deterministic lockstep with a frame authority (in-game host
or the Go master server); see the phases in the commit history.

## Phase 1: lockstep path + record/replay (done)
- `netgame.c/.h`: race setup block (settings from laps on, rule globals, `-wpns`/`-ejvb` flags, players:
  type, profile name/level/flags, colours, car, money, points, upgrades, grid slot; per-race RNG seed;
  little-endian, also the future network format), frames `{dt, packed controls per slot, events}`.
- Hooks: `play_race` → `net_race_sync(track)` after the shop (applies/records the setup, zeroes the special
  block tables the original carried over between races, sets the RNG state); `wait_frame` →
  `net_frame_begin(&s_dt)` (dt + controls of all human slots from the frame); end of each loop iteration
  → `net_frame_end(&s_race_over)` (events END_RACE / END_MATCH, hash); `race_init` resets the statics the
  original never reset (`s_fire_held`, `s_smoke_count`, `s_collided_with`, …) in lockstep races.
- In a lockstep race keyboard (`keyboard_to_controls`) and joysticks (`read_local_joystick`) write
  `g_net_local_ctl`; `g_player_controls` of human slots only comes from frames. Edge flags in
  `read_player_joystick` still follow `g_player_controls`.
- `rng_state_get/set` (main.c): the full 32-bit Borland LCG state.
- Test harness: `SLICKS_NETREC=file` (records local races through the lockstep path),
  `SLICKS_NETPLAY=file` (replays without menus/shop/key waits, exits), `SLICKS_NETHASH=file|-` (hash of the
  simulation state per frame, `race_state_hash` in race.c). Web: `SLICKS.html?file.REC=url&env.SLICKS_NETPLAY=REC&env.SLICKS_NETHASH=-`.
- **Verified**: a 1422-frame race recorded on Linux replays with identical per-frame hashes on Linux,
  Windows (MinGW/Wine), DOS (DJGPP/DOSBox-X) and the web (Emscripten/Chromium).
- Track lookup by name is case-insensitive (DJGPP lists 8.3 names in lower case).
