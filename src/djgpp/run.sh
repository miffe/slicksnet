#!/bin/sh
# Run the game in DOSBox-X with the original data files.
#   ./run.sh                 run build/release/SLICKS.exe
#   ./run.sh --og            run the original data/SLICKS.EXE instead (for comparison)
#   ./run.sh --headless      run without a window, capture stdout to build/run/OUT.TXT, then exit
#   extra arguments after the options are passed to SLICKS.EXE
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
OG="$HERE/../../data"
RUN="$HERE/build/run"

USE_OG=0
HEADLESS=0
PREPARE=0
while [ $# -gt 0 ]; do
    case "$1" in
        --og) USE_OG=1; shift ;;
        --headless) HEADLESS=1; shift ;;
        --prepare-only) PREPARE=1; shift ;;
        *) break ;;
    esac
done
ARGS="$*"

rm -rf "$RUN"
mkdir -p "$RUN"
# game data (everything but the original executables)
for f in "$OG"/*; do
    case "$(basename "$f")" in
        SLICKS.EXE|SETSOUND.EXE) ;;
        *) cp "$f" "$RUN/" ;;
    esac
done
# local extras (repo-root extra/, e.g. SLICKS.REK registration file) override the game data
for f in "$HERE/../../extra"/*; do
    [ -f "$f" ] && cp "$f" "$RUN/"
done

if [ "$USE_OG" = 1 ]; then
    cp "$OG/SLICKS.EXE" "$OG/SETSOUND.EXE" "$RUN/"
else
    [ -f build/release/SLICKS.exe ] || { echo "build/release/SLICKS.exe missing - run ./build.sh first" >&2; exit 1; }
    cp build/release/SLICKS.exe "$RUN/SLICKS.EXE"
    cp build/release/CWSDPMI.EXE "$RUN/"
fi

[ "$PREPARE" = 1 ] && exit 0

if [ "$HEADLESS" = 1 ]; then
    # headless: WAYLAND_DISPLAY must be unset or DOSBox-X still tries to open a window
    env -u WAYLAND_DISPLAY SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
    dosbox-x -conf "$HERE/dosbox.conf" -nomenu -set "mixer nosound=true" -set "midi mididevice=none" -fastlaunch \
        -c "mount c \"$RUN\"" -c "c:" -c "SLICKS.EXE $ARGS > OUT.TXT" -c "exit" >/dev/null 2>&1 || true
    tr -d '\r' < "$RUN/OUT.TXT"
else
    dosbox-x -conf "$HERE/dosbox.conf" -fastlaunch \
        -c "mount c \"$RUN\"" -c "c:" -c "SLICKS.EXE $ARGS"
fi
