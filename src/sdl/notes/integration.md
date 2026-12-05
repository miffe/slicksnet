# SDL3 port – coordinator / integration notes

Package notes: `plat_core.md`, `plat_vga.md`, `xlib.md`, `sound.md`, `system.md`, `front.md`.
Porting rules given to the agents: `re/port/SDL_INSTRUCTIONS.md`.

## Mechanical conversion (before the packages)
- Copied from `src/djgpp`; `dosx.*` removed, replaced by `plat.h` (contract) + `plat*.c`.
- `long`/`unsigned long`/`ulong`/`dword` → `i32`/`u32` everywhere (Linux x86_64 has a 64-bit long; MinGW and
  DJGPP a 32-bit one). `bool` → `byte` (SDL's stdbool). `uint` is a macro (glibc/MinGW typedef `uint`),
  so system headers must come before `types.h` (slicks.h does that). Size checks of the structs that hold
  pointers (Sprite, VbeModeInfo) only apply with 32-bit pointers.
- The real `main` is in `plat_main.c` (SDL_main.h: nearptr on DOS, WinMain on Windows); the game's is
  `game_main`.

## Fixes during integration
- **Keyboard: minimum key-down time** (plat.c, plat_poll): the game polls the *held* key
  (`g_last_scancode`, `kbd_get_key`) instead of reading a queue. A make and break code arriving in the same
  poll (xdotool, very fast taps) were delivered back to back and the key was never seen. A break code is
  now held back until its make code has been visible for 150 ms (a menu loop iteration can take more than 60 ms, so shorter taps could be missed entirely).
- **DOS video** (plat_vga.c):
  - The INDEX8 window-surface path was black: SDL3 gives the INDEX8 window surface no palette, and the
    DOS backend then keeps its own all-black one. `present_dos` now creates the palette
    (`SDL_CreateSurfacePalette`) and drops the window surface after a mode switch. INDEX8 is the default
    again (exact mode per picture: 320x200 = mode 13h, 640x400 text, 640x480 SVGA, 320x240 → 640x480 2x);
    `SLICKS_NO_INDEX8=1` forces the renderer path.
  - Renderer path on DOS: the window is resized to the picture size (SDL picks the closest mode) and the
    logical presentation follows it, so there is no software scaling to 640x480.
  - **Video memory is stored interleaved** (`vga_mem[a*4+p]` = plane p, address a; was `vga_planes[4][]`).
    A Mode X / chain-4 row is then contiguous: composing a frame is a row `memcpy` instead of a per-pixel
    plane merge (8.7 ms → 1.0 ms per 320x200 frame at 30000 cycles), latches are one 32-bit load and
    masked planar writes one 32-bit read-modify-write.
  - Graphics frames are only composed/presented when something changed (`s_dirty`: VGA memory writes,
    register/DAC writes, a different latched start address/split/panning).
  - On DOS the frame is composed straight into the window surface when it fits 1:1.
  - Result in DOSBox-X at 30000 cycles: present 10–14 ms → 2.3 ms per frame; demo race 1.47 timer ticks
    per frame (~62 fps; the host build, capped by the emulated 70 Hz retrace, does 1.3). The startup time
    is the original's own waits (kbd_wait_key(1000)/(500) = ~11 s / ~5.5 s because of its ms/5 tick bug),
    same as on the host.
- `plat_log` writes `SLICKS.LOG` (when `SLICKS_DEBUG` is set) – stderr isn't visible under DOS or in the
  Windows GUI build.
- Debug aids: `SLICKS_EXIT_AFTER=seconds` (clean exit, e.g. for gprof); CMake `-DSLICKS_PROFILE=ON` (-pg on
  everything but plat_main.c: DJGPP's _mcount clobbers %ecx, which main() needs after its stack
  realignment). Under DOS the profile is GMON.OUT; DOSBox-X only writes files when it exits cleanly (kill
  Xvfb, not DOSBox-X).

## Tested
- Host (Linux, system SDL 3.4): intro, SVGA logo, title, menu, tuning shop, race (start lights wait for a
  key as in the original, split-screen HUD, driving), exit pictures incl. the SVGA order screen. Same
  screen sequence as the original EXE in DOSBox-X for the same key script.
- Windows (MinGW, static SDL): starts and reaches the title under Wine.
- DOS (DJGPP + SDL DOS backend): title, menu, shop, race in DOSBox-X.
- Not tested: audio output on any target (only dummy audio drivers in the headless tests), joysticks,
  mouse, real DOS hardware.

## Web (Emscripten)
- Preset `web_release`/`web_debug` (`cmake/toolchain-emscripten.cmake` wraps Emscripten's own toolchain
  file, found next to `emcc`); `./build.sh web` → `build/web_release/www/`: exactly the files for a web server (index.html, title.webp, race.webp, favicon.ico, SLICKS.{html,js,wasm,data}), nothing else. SDL3 is
  downloaded like for DOS/Windows. `./run.sh --web` / `./play.sh --sdl-web` serve it on localhost:8000.
- The game stays one blocking program: `-sASYNCIFY`; `plat_idle()` sleeps through SDL_DelayNS (→
  emscripten_sleep) and `plat_poll()` yields at least every 10 ms (tight `inp(0x3DA)` loops).
- Game data (data/ minus the original EXEs, plus extra/) is preloaded into MEMFS at `/`
  (`--preload-file`). Writes (SLICKS.CFG/PLR, TOP10 in the .SS files, save games) live in memory only and
  are lost on reload – no IDBFS persistence yet.
- `-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=$Browser`: SDL's software framebuffer (used without WebGL) needs it.
- Landing page `web/index.html` (+ `title.webp`, `race.webp` screenshots from the host build, the game's
  SLICKS.ICO as favicon.ico) is copied next to SLICKS.html; its Play button opens the game.
  `./run.sh --web` serves it at http://localhost:8000/.
- Custom game page `web/shell.html` (black, canvas fills the window). Audio starts after the first user gesture
  (browser autoplay policy; SDL resumes its AudioContext).
- Tested in Chromium (Xvfb, no WebGL → software renderer): logo, title, menu, shop, race.
  `./shot.sh --web` drives it.
