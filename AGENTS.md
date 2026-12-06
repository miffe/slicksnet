# Slicks 'N' Slide – reverse-engineering notes for agents

This folder contains the DOS game **Slicks 'N' Slide / SPP edition 1.30D** (Timo Kauppinen, 1993–1997) and
a Ghidra project (`ghidra/sns.gpr` / `ghidra/sns.rep`) analysing it. Read this before touching the project.

## Files

| Path | What |
|---|---|
| `data/` | **Original game files, untouched** (the full game as distributed). Treat as read-only reference. |
| `data/SLICKS.EXE` | Original game EXE, **PKLITE 1.12 packed**. Don't analyse this one. |
| `data/SETSOUND.EXE` | Sound setup tool, Borland C++, not packed. Imported into Ghidra but not analysed. |
| `data/SLICKS.000` | Resource archive (`MF\x1a` header, 19-byte dir entries; see `ResArchive*` structs). |
| `data/SLICKS.DAT` | Track objects / masks (loaded into XMS by `load_slicks_dat`). |
| `data/*.SS` | Track files (see `TrackFileHeader`). `SLICKS.CFG`, `SLICKS.PLR`, `BLASTER.CFG`: config / profiles / sound config. `*.DOC`: game docs (README, license, ordering). |
| `ghidra/sns.gpr`, `ghidra/sns.rep/` | Ghidra 12.2 project. Programs: `/SLICKS_UNPACKED.EXE` (fully worked), `/SLICKS.EXE` (packed, useless), `/SETSOUND.EXE`. |
| `ghidra/SLICKS_UNPACKED.EXE` | `data/SLICKS.EXE` unpacked with `deark -m pklite` (77,739 → 145,542 bytes of code, 2,279 relocs). The import source for the Ghidra program. **This is the binary to analyse** (also for raw disassembly). |
| `re/functions.md` | Table of all 519 functions: entry, confidence, prototype, description. **Grep this first.** |
| `re/globals.md` | ~500 named/typed globals (address, name, type, comment). |
| `re/structs.md` | 27 structures with field layouts. |
| `re/data/names/*.json` | Function names, signatures, comments, confidence – A–H = pass 1, P = port feedback (create/delete/changes). |
| `re/data/structs/*.json` | Structs, globals, struct params/returns – A–E = pass 2, P = port feedback. |
| `re/data/switches.txt` | Computed jumps (switch tables) resolved by FixSwitch.java. |
| `re/export/` | Generated (gitignored): per-function decompiled C + asm, protos.tsv, dsrefs.tsv (ExportPort.java). |
| `re/port/` | Port bookkeeping: modules.tsv (function→source module), globals.tsv (owner module), PORT_INSTRUCTIONS.md. |
| `re/data/ds_strings.txt` | All strings in the data segment, by DS offset. |
| `re/data/subagent_instructions_*.md` | The instructions given to subagents in each pass (reusable templates). |
| `re/scripts/` | Ghidra headless scripts used (see "Tooling"). |

## Binary facts

- 16-bit real-mode MZ EXE, **Borland C++ (1991 RTL)**, **large memory model**: far code (`retf`, `call seg:off`),
  far data pointers (4 bytes: offset + segment), **single data segment DS = `3108`** (not huge model).
- Ghidra language `x86:LE:16:Real Mode:default`. `int` = 2 bytes, `long` = 4, near ptr = 2, far ptr = 4.
  Ghidra prints far pointers as `T *` – they are still 4 bytes.
- Borland default packing is byte-aligned (no padding).
- Graphics: VGA **Mode X** (planar 320x200) via an XLIB-derived library; VESA SVGA only for start/order screens.
- Sound: Gravis UltraSound, Sound Blaster, AdLib. Memory: XMS for images/track data.
- Strings are referenced by plain DS offsets, so Ghidra misses most string refs: look up `re/data/ds_strings.txt`.

## Segment map

| Segment | Contents |
|---|---|
| `1000` | Borland C0 startup (`entry`) + Borland RTL (stdio, conio, heap, long math helpers, printf engine). Linked roughly alphabetically by module. |
| `1413` | Main game: `main` (1413:aee6), `play_race` (9f82), `race_main_loop` (5502, doesn't decompile), `intermission_menu` (969d), track/top10 loading, collision map, AI, weapons. |
| `1fcc` | Menus/front-end: track playlist, player profiles, tuning shop, config (SLICKS.CFG/PLR), cmdline, language. |
| `2566` | CPU detection. |
| `256c`–`25ee` | Mode X graphics (XLIB names: `x_set_mode`, `x_put_pbm`, `x_page_flip`, ...). Bitmap/colour args come before `page_offs` (differs from stock XLIB). |
| `264d` | VESA setup. `265a` resource archive (`res_fopen`, `res_init_archive`). `26a3` math (isqrt, atan2, angles in 0.1°). |
| `2703` | BIOS-date checksum (BLASTER.CFG check). `2709` BMP screenshots. `2728` bitmap fonts. |
| `2793` | Sound driver (GUS/SB/AdLib). `2aee` music = a looped WAV sample. |
| `2963`–`2afd` | Sprites load/transform, palette/DAC/fades, timer (INT 8), help viewer (`2afd`). |
| `2c45`–`2ca2` | BE word I/O, PCX decoding, 16-bit hicolor images. `2d1d` sprite engine. |
| `2e14` keyboard (INT 9), `2e39`/`2e5d` joystick/mouse, `2f7c` XMS driver, `2f8e`/`2ea1`/`2ff2` XMS image store, `3000` popup, `3060` `fatal_error`, `3063` SVGA start image, `309b` language file, `30af` busy indicator, `30bc` text input. |

## Key data (more in `re/globals.md`)

- `g_player_state` `PlayerState[4]` @ DS:2896 (stride 0x36). Plus many **parallel per-player arrays** (type DS:4427,
  car DS:4423, **cash DS:4457**, **championship points DS:6209**, position, velocity, speed, heading, upgrades
  `int[4][13]` DS:6320, controls `PlayerControls[4]` DS:4d27, key bindings DS:4d3b).
- Profiles: 100-entry parallel arrays (names `char[21]` DS:2f0b, count DS:2f09, stats DS:386b, ...).
- `g_settings` `GameSettings` @ DS:144c (13 `GameOption`s), backup @ DS:63f7; rule ints DS:2882..2892.
- `g_sprites` `Sprite far *` @ DS:2226 (64-byte entries), images DS:6dce.
- Video pages DS:1d6d (visible) / DS:1d6f (hidden/back). Last scancode DS:22a2 (bit 7 = release).
- `g_top10` `Top10Entry[11]` @ DS:4656. Collision maps: far ptrs DS:4504 (height*8 | surface) and DS:4508.
- Registered-version flag/name DS:05cf (from SLICKS.REK).

## Ghidra pitfalls (important)

1. **`__cdecl16far` has no DX:AX return** in Ghidra's stock x86-16 cspec. Functions returning `long`/far pointers
   get a fake `__return_storage_ptr__` param that shifts all real params and garbles callers.
   Fix = custom storage (return in DX:AX, params at stack offset 4,6,... for far / 2,4,... for near).
   `re/scripts/FixReturns.java` does this for every affected function – **re-run it after changing any
   signature to a 4-byte return type**. Already applied to 39 functions.
2. Built-in types like `IntegerDataType.dataType` report the *default* 4-byte size until bound to the program:
   always `dt.clone(program.getDataTypeManager())` before using `getLength()`.
3. `Function.getParameters()` includes auto params (`__return_storage_ptr__`); filter `isAutoParameter()`.
4. Register-passed RTL helpers (`__LXMUL__`, `__LDIV__`, shifts, `__SCOPY__`, ...) have `[]` params; args are in
   AX/DX/CX/BX – see their comments.
5. Only one process can open the project. If the Ghidra GUI has it open (`sns.lock` exists), headless runs fail –
   close the GUI first. Headless calls always take `-noanalysis` (analysis was already done).
6. Computed jumps: Ghidra often misses Borland switch tables (`JMP word ptr CS:[BX+tbl]`) or resolves them with the
   wrong segment, leaving bogus references into other segments and junk `undefined2` auto-data in the middle of
   code. Symptoms: missing case bodies, functions swallowing foreign code, undisassembled gaps. Fix with
   `FixSwitch.java` (drops old refs, adds the real targets + decompiler override) and `RepairFlow.java`.
7. 7 functions don't decompile (e.g. `sb_init`, `kbd_get_key`, `list_select_dialog`, `text_input_line` – mostly code
   building far pointers into the BIOS data area 0040:xxxx, which the 16-bit decompiler maps out of range).
   Disassemble them instead (capstone works on `ghidra/SLICKS_UNPACKED.EXE`; file offset = header size
   (`e_cparhdr*16`) + (seg-0x1000)*16 + off).

## Tooling / workflow

Headless Ghidra: `/opt/ghidra/support/analyzeHeadless`. Scripts in `re/scripts/` (Java GhidraScripts):

```sh
ROOT="/home/miffe/ai/Slicks n Slide"; P="$ROOT/ghidra"; R="$ROOT/re/scripts"
H=/opt/ghidra/support/analyzeHeadless
# (project location = $P, project name = sns; -process takes the program name inside the project)
# export every function (header + decompiled C) to a dir, read-only:
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -readOnly -scriptPath "$R" -postScript ExportFuncs.java /some/outdir
# apply function names/signatures/comments (JSON format: see re/data/names/*.json):
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -scriptPath "$R" -postScript ApplyNames.java file1.json ...
# create structs, type globals, retype params/returns (format: re/data/structs/*.json), then fix 4-byte returns:
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -scriptPath "$R" -postScript ApplyStructs.java a.json ... -postScript FixReturns.java
# dump /Slicks structs and data types at given addresses:
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -readOnly -scriptPath "$R" -postScript DumpTypes.java 3108:2896
# full re-apply of all analysis data (names, switches, flow repair, structs, DX:AX returns) – test on a copy first:
re/scripts/apply_port_feedback.sh [PROJECT_DIR]
# regenerate re/export/ then the md tables:
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -readOnly -scriptPath "$R" -postScript ExportPort.java "$ROOT/re/export"
python3 -I re/scripts/gen_tables.py
# update a program's stored import path (if files are moved again):
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -scriptPath "$R" -postScript SetExePath.java "$P/SLICKS_UNPACKED.EXE"
```

`check_structs.py` validates struct JSONs for overlapping globals / bad types (run from a dir containing
`structs/?.json`). Type syntax used everywhere: base types (`int uint long char byte ...`), struct names,
`T *` near, `T far *` far, arrays `T[n]` / `T[a][b]`.

What worked well: export decompiled C to files once, let parallel subagents analyse read-only (split by segment
for naming, by domain for structs), have them write JSON, validate/merge, then apply in one headless run.
Always test apply scripts on a copy of `ghidra/sns.gpr`+`ghidra/sns.rep` first and keep a backup.

## Source reconstruction (`src/watcom/`)

Goal: C/asm source that builds with **Open Watcom v2** (`/opt/watcom`) into a DOS EXE that behaves like the
original and runs with the original data files. Not byte-identical.

- `./play.sh` (repo root) builds and starts the rebuilt game in DOSBox-X; `./play.sh --og` runs the original.
- `./build.sh` (wraps `wmake`; sets `WATCOM`, `PATH`, `INCLUDE=$WATCOM/h` – the DOS headers, not `lh/`).
  Default = optimised build → `build/SLICKS.EXE`. `./build.sh DEBUG=1` → unoptimised + debug info in
  `build/dbg/` (too big for the game's own 350 KB free-memory check). `check`, `clean` targets.
  `./cc.sh file.c ...` compiles single files with the project flags.
- `./run.sh` copies the game files from `data/` + `build/SLICKS.EXE` into `build/run/` and starts DOSBox-X (`dosbox.conf`:
  486, XMS, SB16 A220 I7 D1). `--og` runs the original EXE instead; `--headless` runs without a window and prints
  the program's stdout (redirected to `OUT.TXT`; only flushed if the program exits).
- **Headless DOSBox-X: `WAYLAND_DISPLAY` must be unset** (`env -u WAYLAND_DISPLAY ...`), otherwise it still tries
  to open a window. The scripts do this.
- `./shot.sh [--og] OUTDIR STEP...` runs the game on a virtual X display (Xvfb) and takes a screenshot after each
  step; a step is `SECONDS` or `SECONDS:xdotool-keys` (e.g. `./shot.sh build/s 40 "2:Return" 10 "2:Escape" 8`).
  Use it to compare rebuilt vs. original screens (`magick` to trim/stitch). The title nag needs ~40 s before
  a key is accepted. Tracks/AI purchases are random (seeded from the clock), so they differ between runs.
- Flags: `-ml` (large model), `-zp1` (byte packing), `-j` (signed char, like Borland), `-ecc` (cdecl default, like Borland, so asm interoperates;
  Watcom CRT headers pin their own convention, verified to link and run), `-2`, `-ox` (or `-od -d2` with DEBUG=1).
- Add every new module to `C_OBJS` / `ASM_OBJS` in `makefile`; asm is searched in `xlib/` then `.`.
- Conventions agreed with the user:
  - **No Borland CRT port** (segment 1000 is dropped). Use the Watcom C library; Borland-only calls go through a
    small `bcompat.h`/`.c` (gotoxy, clrscr, findfirst/ffblk, getvect/setvect, harderr, farcoreleft, random…).
  - **XLIB** (segments 256c–25ee) may use the original XLIB source, adapted to the game's parameter order.
  - **No central data file**: string literals are inlined at the use site (only strings mutated at runtime or
    referenced mid-string become named arrays); other globals/tables live in the module that owns them, with
    `extern`s in that module's header. Shared structs/enums go in `slicks.h`.
  - Keep shareware/registered behaviour faithful to the original unless told otherwise.
- Module status / per-module notes (deviations, kept original bugs, signature changes): `src/watcom/notes/*.md`.
- Layout-dependent bugs: the original sometimes overran buffers into harmless neighbours; with Watcom's
  different data layout these can clobber other globals (e.g. the busy-icon buffer overrunning
  `g_cur_palette`). If something looks corrupted, check the map file (`build/slicks.map`) for the neighbours.

## DJGPP port (`src/djgpp/`)

The same source ported to **DJGPP** (i386-pc-msdosdjgpp-gcc 14, 32-bit protected mode, CWSDPMI), same modules
and function names. Porting rules: `re/port/DJGPP_INSTRUCTIONS.md`; per-package notes: `src/djgpp/notes/*.md`.

- Build: CMake + Ninja with presets (`cmake/toolchain-djgpp.cmake`, `CMakePresets.json`: `djgpp_release`,
  `djgpp_debug`). `./build.sh` (release → `build/release/SLICKS.exe` + `CWSDPMI.EXE` copied next to it),
  `./build.sh debug`, `./build.sh check MODULE...` (compile-only targets `check_<module>`), `./build.sh clean`.
  Flags: `-march=i386 -fwrapv -fno-strict-aliasing -Wall`.
- Run: `./play.sh --djgpp` (repo root), or `src/djgpp/run.sh` / `shot.sh` (same as the og versions;
  CWSDPMI is copied into the run dir). CWSDPMI r7 binaries in `thirdparty/csdpmi7b` (redistributable unmodified).
- `dosx.h`/`dosx.c` replaces bcompat: `REAL_PTR(seg,off)` / `VGA_MEM` / `BIOS_TICKS` (near pointers into
  conventional memory), `dosx_int()` + transfer buffer for real-mode calls with buffers, `dosx_dos_alloc()`
  (DMA/conventional buffers), `dosx_isr_install()` (protected-mode ISRs; all memory locked at startup).
  Startup flags: NEARPTR, NONMOVE_SBRK, LOCK_MEMORY, NO_LFN; Ctrl-C signal disabled.
- **16-bit semantics**: `types.h` has `i16`/`u16` (= the original int/unsigned; `uint`/`word` are 16-bit);
  every former `int` is `i16`, and intermediates that wrapped at 16 bits in the original are cast back
  explicitly (documented in the notes).
- XMS is emulated with ordinary memory (same API/error codes); XLIB is plain C (`xlib.c`); VESA banking via
  INT 10h 4F05 instead of the far window function.
- **NULL accesses the original got away with** (reads/writes of the real-mode IVT at 0000:0000) fault under
  DPMI – e.g. `palette_fade(NULL)` and `sprite_load_multi` – fix them where they show up, keeping behaviour.
  Crash triage: the page-fault screen lists EIPs; map them with
  `i386-pc-msdosdjgpp-nm -n build/release/SLICKS.exe` (last symbol ≤ EIP).

## SDL3 port (`src/sdl/`)

The DJGPP source on **SDL3**, one source tree for four targets: DOS (DJGPP + SDL3's DOS backend), the Linux
host, 64-bit Windows (x86_64-w64-mingw32-gcc) and the web (Emscripten, ASYNCIFY, data preloaded to MEMFS;
the deployable site is `src/sdl/build/web_release/www/`). Rules: `re/port/SDL_INSTRUCTIONS.md`; notes: `src/sdl/notes/*.md`
(start with `integration.md`).

- **Emulated PC hardware**: `plat.h` is the contract. The game code keeps its port I/O (`outp/inp` → VGA
  registers/DAC/3DAh retrace, PIT, PIC, keyboard), interrupt handlers (`plat_isr_install`, vectors 8/9 only,
  run synchronously inside `plat_poll()`), `int86` (INT 10h/16h/33h subset), BIOS data area, text screen +
  Borland conio, findfirst/fopen (case-insensitive, `\`). VGA memory is planar and only reachable through
  `vga_wr/vga_rd/vga_fill/vga_write_block/VGA_PLANE`. Sound = the game's own SB mixer feeding an SDL stream.
- **Every busy-wait loop on interrupt-updated state must call `plat_idle()`** (nothing changes otherwise).
- 16-bit int = `i16/u16`, the original long = `i32/u32` (never `long`: 64-bit on Linux).
- Build: CMake presets `host_*`, `djgpp_*`, `mingw_*`, `web_*` (release/debug); `src/sdl/build.sh [host|djgpp|mingw|web] [debug]`,
  `./check.sh MOD...` (compile-only on all three compilers, ninja-free). `USE_PLATFORM_SDL` (ON on Linux, OFF
  otherwise): OFF downloads SDL3 (pinned commit on SDL main – the DOS backend isn't in a release yet,
  `SLICKS_SDL_GIT_TAG`) into `src/sdl/build/_sdl3-src` and links it statically.
- Run: `./play.sh --sdl` / `--sdl-dos` (DOSBox-X) / `--sdl-win` (Wine) / `--sdl-web` (local HTTP server);
  `src/sdl/run.sh`, `shot.sh` take `--host/--djgpp/--mingw/--web/--og`. `SLICKS_DEBUG=1` → `SLICKS.LOG`.
- DOS video: INDEX8 window surface in the picture's own mode (the surface needs an explicitly created
  palette); `SLICKS_NO_INDEX8=1` → renderer path. VGA memory is interleaved (`vga_mem`, `VGA_PLANE(p,a)`)
  so presenting Mode X is a row copy. `SLICKS_EXIT_AFTER=secs`, `-DSLICKS_PROFILE=ON` (gprof) for profiling.
- Headless DOSBox-X runs: kill Xvfb first (DOSBox-X then exits cleanly and flushes files); `kill -9` loses
  the program's file output, and SIGTERM is ignored.

## SDL3 network port (`src/sdlnet/`)

Clone of `src/sdl` with **network multiplayer**; same build/run scripts and presets
(`src/sdlnet/build.sh [host|djgpp|mingw|web]`, own `build/`). `src/sdl` stays the plain, faithful SDL port.
Notes: `src/sdlnet/notes/net.md` (design, phases, verification), `notes/protocol.md` (the wire protocol,
shared with the Go server).

- **Deterministic lockstep**: every machine simulates the whole race; only inputs travel. A frame authority
  (the in-game host's `netauth.c`, or the Go master server) makes frames `{dt, controls, events}`; it paces
  the slowest machine and dt = timer ticks elapsed in real time. Race setup (settings, players, cars,
  upgrades, grid, RNG seed) comes from the match owner after the shop. Hash of the simulation state every
  35 frames → DESYNC on mismatch. Any change to race code must keep the simulation identical on all
  platforms (no floats, no uninitialised state; check with the record/replay hashes).
- Game side: `netgame.c` (lockstep path, online match flow, record/replay), `netclient.c`, `netauth.c`,
  `netproto.c` (wire format, reliable channel, relay), `netui.c` (NETWORK menu, lobby), `plat_net.c`
  (UDP: sockets / Winsock / **Watt-32** on DOS / **WebRTC** data channels on the web via `web/net.js`).
- DOS: Watt-32 is fetched and built by CMake (errno tables in `thirdparty/watt32/`), DOSBox-X gets an NE2000
  on slirp (host = 10.0.2.2), `run.sh --djgpp` loads the Crynwr packet driver (`tools/fetch_pktdrv.sh`).
- **Go master server** `src/sdlnet/server/` (lobby, server-hosted games, STUN, NAT introduction + relay,
  WebRTC bridge, serves the site directory `www/` next to the executable): one binary, `server/build.sh`; HTTP behind nginx +
  one UDP port (27651). Default master address in the game: `slicks.miffe.org` (NET.CFG / `SLICKS_MASTER=host:port`).
- Video: release builds start fullscreen (desktop resolution, letterboxed, `SDL_SCALEMODE_PIXELART`),
  debug builds and `SLICKS_WINDOWED=1` in a 960x720 window; F11 / Alt+Enter toggle. Fullscreen on a
  bare Xvfb needs a window manager (e.g. `openbox`); screenshots of the root window work either way.
- Gamepads: up to 4 modern pads as player devices (controller dialog shows pad/button graphics),
  pads and joysticks navigate all menus (synthetic keys from `plat.c`). `SLICKS_TEST_PADS` /
  `SLICKS_TEST_PAD_SCRIPT` = scripted SDL virtual pads for tests. Notes: `src/sdlnet/notes/gamepad.md`.
- Testing: `SLICKS_NETREC/NETPLAY/NETHASH` (record, replay, per-frame hashes), `SLICKS_NETAUTO=host:N|join|
  join:ADDR|server-create:N|inet-join`, `SLICKS_FORCE_RELAY`, `tools/net2test.sh [host|djgpp|mingw]`
  (two machines; `SCENARIO=match|leave`, `A_AUTO/B_AUTO/MASTER`), `tools/netwebtest.sh` (browser player),
  `tools/nettest.c` (protocol), `cd server && go test ./...`.
- Release zips: `src/sdlnet/dist.sh [dos] [win] [--rek]` → `build/dist/slicksnet-{dos,win64}-DATE-COMMIT.zip`
  (game data + exe; DOS adds CWSDPMI, WATTCP.CFG; `NETWORK.TXT` explains the setup; `--rek` adds `extra/`).
- Web site: `src/sdlnet/dist_web.sh [--delete] [user@host:/path/]` → `build/dist/www/` (web build, landing
  page with download links + GitHub link, `downloads/slicksnet-{win64,dos}.zip`), rsynced to the
  server's `www/` (next to slicks-server, served live; nginx just proxies, see `server/README.md`).

## History

1. Unpacked `data/SLICKS.EXE` (PKLITE) → `ghidra/SLICKS_UNPACKED.EXE`, imported + auto-analysed.
2. Pass 1: all 484 functions named, conventions/params/returns set, plate comments with description + confidence
   (292 high / 170 medium / 22 low).
3. Pass 2: 27 structs (204 fields), 333 globals typed/named, 36 params + 5 returns retyped, 39 DX:AX return fixes.
   Raw `DAT_3108_*` refs in decompiled code dropped from 2659 to 515.
4. Reorganised: original game files → `og/` (later renamed to `data/`), Ghidra project + unpacked EXE → `ghidra/`, analysis data → `re/`.
5. Open Watcom build skeleton in `src/watcom/` (makefile, build/run scripts, DOSBox-X config), verified end to end
   with a smoke-test `main.c` running headless in DOSBox-X.
6. Full port by 9 parallel subagents (xlib, sound, gfx, engine, system, ui, front, gameA, gameB) plus
   coordinator integration (bcompat heap, startup.c for Borland #pragma startup/exit, signed char).
   Links cleanly; runs through intro, title, main menu, tuning shop and into a race in DOSBox-X, visually
   matching the original.
7. Port feedback into Ghidra (re/data/names/P.json, structs/P.json, switches.txt): 38 functions created
   (interrupt handlers, #pragma startup/exit routines, menus hidden in unanalysed 1fcc code, …), 3 bogus ones
   deleted, ~100 signatures/comments corrected, ~170 globals renamed/retyped, 20 more switch tables resolved,
   flow repaired. 519 functions; FUN_/DAT_3108 references in decompiled code 593 → 312.
8. DJGPP port (src/djgpp) by 9 subagents + dosx layer + CMake. Runs intro, title, menus, tuning shop and races
   in DOSBox-X like the original (after fixing two NULL-page accesses inherited from the original).

9. SDL3 port (src/sdl) by 6 subagents (plat core, plat video, xlib, sound, system, front) on an emulated-
   hardware platform layer; builds for DOS/Linux/Windows; runs menus, shop and races on all three.
10. Network multiplayer (src/sdlnet): lockstep races between Linux, Windows, DOS (Watt-32) and browsers
   (WebRTC), in-game hosts (LAN discovery) and the Go master server (src/sdlnet/server).

## Open items / ideas

- Locals are not typed with structs yet (many pointer locals still show raw offsets).
- Low-confidence names worth revisiting: `frag_1fcc_0340` (fragment, not a real function), `2f8e:0417`
  (bogus 1-byte function), `x_shift_rect` (params copied from XLIB), `2f7c:008a`, `unk_*` fields,
  `rule_12`, `g_ai_630c`, `g_profile_code` (DS:403b, maybe a password).
- Remaining unnamed globals (`DAT_3108_*`), save-game (.SSS) and track-block formats, keyboard key-state table.
- `SETSOUND.EXE` untouched.
