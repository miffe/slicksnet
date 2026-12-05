#!/bin/sh
# Play Slicks 'N' Slide.
#   ./play.sh              Open Watcom build (src/watcom, 16-bit real mode) in DOSBox-X, built first if needed
#   ./play.sh --djgpp      DJGPP build (src/djgpp, 32-bit protected mode + CWSDPMI) in DOSBox-X
#   ./play.sh --sdl        SDL3 build for this machine (src/sdl, native window)
#   ./play.sh --sdl-dos    SDL3 build for DOS (src/sdl, DJGPP + SDL3's DOS backend) in DOSBox-X
#   ./play.sh --sdl-win    SDL3 build for Windows (src/sdl, MinGW-w64) under Wine
#   ./play.sh --sdl-web    SDL3 build for the web (src/sdl, Emscripten): serves http://localhost:8000/
#   ./play.sh --sdlnet     network version of the SDL3 port (src/sdlnet); also --sdlnet-dos/-win/-web
#   ./play.sh --og         original data/SLICKS.EXE in DOSBox-X, for comparison
#   ./play.sh [...] -- ARGS   pass ARGS to SLICKS.EXE (e.g. ./play.sh -- -?)
set -e
cd "$(dirname "$0")"

TREE=watcom
MODE=""
BUILD=""
case "$1" in
    --og)      MODE="--og"; shift ;;
    --djgpp)   TREE=djgpp; shift ;;
    --sdl)     TREE=sdl; BUILD=host; MODE="--host"; shift ;;
    --sdl-dos) TREE=sdl; BUILD=djgpp; MODE="--djgpp"; shift ;;
    --sdl-win) TREE=sdl; BUILD=mingw; MODE="--mingw"; shift ;;
    --sdl-web) TREE=sdl; BUILD=web; MODE="--web"; shift ;;
    --sdlnet)     TREE=sdlnet; BUILD=host; MODE="--host"; shift ;;
    --sdlnet-dos) TREE=sdlnet; BUILD=djgpp; MODE="--djgpp"; shift ;;
    --sdlnet-win) TREE=sdlnet; BUILD=mingw; MODE="--mingw"; shift ;;
    --sdlnet-web) TREE=sdlnet; BUILD=web; MODE="--web"; shift ;;
esac
[ "$1" = "--" ] && shift

if [ "$MODE" != "--og" ]; then
    src/$TREE/build.sh $BUILD >/dev/null || { echo "build failed - run src/$TREE/build.sh $BUILD to see the errors" >&2; exit 1; }
fi
if [ "$TREE" = sdl ] || [ "$TREE" = sdlnet ]; then
    exec src/$TREE/run.sh $MODE -- "$@"
fi
exec src/$TREE/run.sh $MODE "$@"
