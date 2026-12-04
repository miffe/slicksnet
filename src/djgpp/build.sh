#!/bin/sh
# Build the DJGPP port with CMake + Ninja.
#   ./build.sh            release build -> build/release/SLICKS.exe (+ CWSDPMI.EXE)
#   ./build.sh debug      debug build   -> build/debug/SLICKS.exe
#   ./build.sh check M..  compile only the given modules (e.g. ./build.sh check sound music)
#   ./build.sh clean
set -e
cd "$(dirname "$0")"
case "$1" in
    clean) rm -rf build; exit 0 ;;
    debug) P=djgpp_debug; shift ;;
    check) shift; P=djgpp_release
           [ -f build/release/build.ninja ] || cmake --preset $P >/dev/null
           T=""; for m in "$@"; do T="$T check_${m%.c}"; done
           exec cmake --build --preset $P --target $T ;;
    *) P=djgpp_release ;;
esac
[ -f "build/${P#djgpp_}/build.ninja" ] || cmake --preset $P >/dev/null
exec cmake --build --preset $P "$@"
