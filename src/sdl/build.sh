#!/bin/sh
# Build the SDL3 port with CMake + Ninja.
#   ./build.sh [TARGET] [debug] [ARGS...]   TARGET = host (default), djgpp, mingw or web
#       host  -> build/host_release/SLICKS          (system SDL3, USE_PLATFORM_SDL=ON)
#       djgpp -> build/djgpp_release/SLICKS.exe     (+ CWSDPMI.EXE; SDL3 downloaded, static)
#       mingw -> build/mingw_release/SLICKS.exe     (SDL3 downloaded, static)
#       web   -> build/web_release/www/ (everything for a web server, nothing else; Emscripten, SDL3 downloaded)
#   ./build.sh [TARGET] check M...   compile only the given modules (e.g. ./build.sh check xlib plat)
#   ./build.sh clean                 remove all build directories (keeps the SDL download)
set -e
cd "$(dirname "$0")"
T=host
case "$1" in
    host|djgpp|mingw|web) T=$1; shift ;;
    clean) find build -mindepth 1 -maxdepth 1 ! -name _sdl3-src -exec rm -rf {} +; exit 0 ;;
esac
B=release
[ "$1" = debug ] && { B=debug; shift; }
P=${T}_$B
[ -f "build/$P/build.ninja" ] || cmake --preset $P >/dev/null
if [ "$1" = check ]; then
    shift; X=""; for m in "$@"; do X="$X check_${m%.c}"; done
    exec cmake --build --preset $P --target $X
fi
exec cmake --build --preset $P "$@"
