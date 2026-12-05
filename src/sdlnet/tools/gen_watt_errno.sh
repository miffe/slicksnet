#!/bin/sh
# Regenerate thirdparty/watt32/djgpp.err and syserr.c (Watt-32's errno tables for DJGPP's libc).
# A cross-build of Watt-32 can't create them: util/errnos.c must run on the target. This builds it with
# the DJGPP cross compiler and runs it in DOSBox-X (headless, silent). Needs the Watt-32 source:
#   tools/gen_watt_errno.sh build/_watt32-src
set -e
cd "$(dirname "$0")/.."
OUT="$PWD/thirdparty/watt32"
W=$(cd "$1" && pwd)
T=$(mktemp -d)
i386-pc-msdosdjgpp-gcc -s -I"$W/inc" -o "$T/DJ_ERR.EXE" "$W/util/errnos.c"
cp thirdparty/csdpmi7b/bin/CWSDPMI.EXE "$T/"
env -u WAYLAND_DISPLAY SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
    timeout 60 dosbox-x -nomenu -set "mixer nosound=true" -set "midi mididevice=none" -fastlaunch \
    -c "mount c \"$T\"" -c "c:" -c "DJ_ERR.EXE -e > ERR.H" -c "DJ_ERR.EXE -s > SYSERR.C" -c "exit" >/dev/null 2>&1
# -e: <sys/djgpp.err> (errno values), -s: syserr.c (sys_errlist)
tr -d '\r' < "$T/ERR.H" > "$OUT/djgpp.err"
tr -d '\r' < "$T/SYSERR.C" > "$OUT/syserr.c"
rm -rf "$T"
echo "updated $OUT/djgpp.err and syserr.c"
