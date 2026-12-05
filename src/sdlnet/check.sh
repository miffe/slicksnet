#!/bin/sh
# Compile-only check of modules for all three targets (no ninja, safe to run in parallel):
#   ./check.sh xlib sound ...        host gcc, i386-pc-msdosdjgpp-gcc and x86_64-w64-mingw32-gcc
#   CHECK_TARGETS="host" ./check.sh xlib
# Uses the system SDL3 headers for the host, the downloaded SDL3 headers (build/_sdl3-src) otherwise.
cd "$(dirname "$0")"
FLAGS="-std=gnu99 -fsyntax-only -fwrapv -fno-strict-aliasing -Wall -Wno-unused-but-set-variable -Wno-pointer-sign -O2 -I."
SDLINC="-Ibuild/_sdl3-src/include"
rc=0
for t in ${CHECK_TARGETS:-host djgpp mingw}; do
    case $t in
        host)  CC=gcc; INC="$(pkg-config --cflags sdl3 2>/dev/null)" ;;
        djgpp) CC=i386-pc-msdosdjgpp-gcc; INC="$SDLINC -Ibuild/_watt32-src/inc -march=i386" ;;
        mingw) CC=x86_64-w64-mingw32-gcc; INC="$SDLINC" ;;
    esac
    for m in "$@"; do
        out=$($CC $FLAGS $INC -c "${m%.c}.c" 2>&1) || rc=1
        [ -n "$out" ] && printf '== %s %s\n%s\n' "$t" "$m" "$out"
    done
done
exit $rc
