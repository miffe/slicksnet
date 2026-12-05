#!/bin/sh
# Play Slicks 'N' Slide.
#   ./play.sh              Open Watcom build (src/og, 16-bit real mode) in DOSBox-X, built first if needed
#   ./play.sh --djgpp      DJGPP build (src/djgpp, 32-bit protected mode + CWSDPMI) in DOSBox-X
#   ./play.sh --sdl        SDL3 build for this machine (src/sdl, native window)
#   ./play.sh --sdl-dos    SDL3 build for DOS (src/sdl, DJGPP + SDL3's DOS backend) in DOSBox-X
#   ./play.sh --sdl-win    SDL3 build for Windows (src/sdl, MinGW-w64) under Wine
#   ./play.sh --sdl-web    SDL3 build for the web (src/sdl, Emscripten): serves http://localhost:8000/SLICKS.html
#   ./play.sh --og         original data/SLICKS.EXE in DOSBox-X, for comparison
#   ./play.sh [...] -- ARGS   pass ARGS to SLICKS.EXE (e.g. ./play.sh -- -?)
set -e
cd "$(dirname "$0")"

TREE=og
MODE=""
BUILD=""
case "$1" in
    --og)      MODE="--og"; shift ;;
    --djgpp)   TREE=djgpp; shift ;;
    --sdl)     TREE=sdl; BUILD=host; MODE="--host"; shift ;;
    --sdl-dos) TREE=sdl; BUILD=djgpp; MODE="--djgpp"; shift ;;
    --sdl-win) TREE=sdl; BUILD=mingw; MODE="--mingw"; shift ;;
    --sdl-web) TREE=sdl; BUILD=web; MODE="--web"; shift ;;
esac
[ "$1" = "--" ] && shift

if [ "$MODE" != "--og" ]; then
    src/$TREE/build.sh $BUILD >/dev/null || { echo "build failed - run src/$TREE/build.sh $BUILD to see the errors" >&2; exit 1; }
fi
if [ "$TREE" = sdl ]; then
    exec src/sdl/run.sh $MODE -- "$@"
fi
exec src/$TREE/run.sh $MODE "$@"
