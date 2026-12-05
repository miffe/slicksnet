# Slicks 'N' Slide – reconstructed source and network multiplayer

**Play it in the browser, online against other players: <https://slicks.miffe.org/>**

*Slicks 'N' Slide* (Timo Kauppinen, 1993–1997) is a top-down DOS racing game. This repository contains
a reverse-engineered reconstruction of its source (shareware 1.30D, SPP edition), along with ports that run
it on modern systems and add network multiplayer.

## What's here

| Path | What |
|---|---|
| `src/watcom/` | C/asm source that builds with **Open Watcom v2** into a 16-bit DOS EXE behaving like the original |
| `src/djgpp/` | The same source as a 32-bit protected-mode DOS program (**DJGPP** + CWSDPMI) |
| `src/sdl/` | **SDL3** port on an emulated-hardware layer: Linux, Windows, DOS and the web (Emscripten) from one tree |
| `src/sdlnet/` | The SDL3 port with **network multiplayer** (deterministic lockstep) plus the Go master server (`src/sdlnet/server/`) that runs slicks.miffe.org |
| `data/` | The original shareware game files, unmodified |
| `ghidra/`, `re/` | Ghidra project of the unpacked EXE, plus the function, global and struct tables and the scripts used |
| `AGENTS.md` | Detailed notes on the binary, the tooling and each port |

## Network play

Every machine simulates the whole race and only player inputs travel over the network, so Linux, Windows,
DOS (Watt-32 + a packet driver) and browsers (WebRTC) can race each other. Games can be hosted in-game
(with LAN discovery) or on the master server. Details: `src/sdlnet/notes/net.md` and
`src/sdlnet/notes/protocol.md`.

## Building and running

```sh
./play.sh               # Open Watcom build in DOSBox-X
./play.sh --djgpp       # DJGPP build in DOSBox-X
./play.sh --sdl         # SDL3, native (also --sdl-dos, --sdl-win, --sdl-web)
./play.sh --sdlnet      # network version (also --sdlnet-dos, --sdlnet-win, --sdlnet-web)
./play.sh --og          # the original EXE in DOSBox-X
```

Each tree has its own `build.sh`. Toolchains: Open Watcom v2 (`/opt/watcom`), DJGPP (`i386-pc-msdosdjgpp-gcc`),
CMake + Ninja, MinGW-w64, Emscripten and Go for the server. DOSBox-X is used for the DOS builds.
Release zips for DOS and Windows: `src/sdlnet/dist.sh`.

## Copyright

The game itself (`data/`) is © Timo Kauppinen / Spectrum Pacific Publishing, distributed as shareware.
See `data/LICENSE.DOC` and `data/README.DOC`. This is an unofficial fan project.
