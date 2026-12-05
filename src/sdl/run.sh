#!/bin/sh
# Run the SDL3 port with the original data files (copied to build/run).
#   ./run.sh [TARGET] [OPTIONS] [-- ARGS]
#   TARGET:  --host (default; build/host_release/SLICKS), --djgpp (DOSBox-X, build/djgpp_release/SLICKS.exe
#            + CWSDPMI), --mingw (Wine, build/mingw_release/SLICKS.exe), --og (original data/SLICKS.EXE in DOSBox-X)
#   --debug          use the *_debug build
#   --headless       no window/audio (SDL dummy drivers / DOSBox-X without window); prints stdout
#   --prepare-only   only set up build/run
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
DATA="$HERE/../../data"
RUN="$HERE/build/run"

T=host; B=release; HEADLESS=0; PREPARE=0
while [ $# -gt 0 ]; do
    case "$1" in
        --host) T=host ;; --djgpp) T=djgpp ;; --mingw) T=mingw ;; --og) T=og ;;
        --debug) B=debug ;;
        --headless) HEADLESS=1 ;;
        --prepare-only) PREPARE=1 ;;
        --) shift; break ;;
        *) break ;;
    esac
    shift
done

rm -rf "$RUN"
mkdir -p "$RUN"
for f in "$DATA"/*; do
    case "$(basename "$f")" in
        SLICKS.EXE|SETSOUND.EXE) ;;
        *) cp "$f" "$RUN/" ;;
    esac
done
# local extras (repo-root extra/, e.g. SLICKS.REK registration file) override the game data
for f in "$HERE/../../extra"/*; do
    [ -f "$f" ] && cp "$f" "$RUN/"
done

BIN="build/${T}_$B"
case $T in
    og)    cp "$DATA/SLICKS.EXE" "$DATA/SETSOUND.EXE" "$RUN/" ;;
    host)  [ -f "$BIN/SLICKS" ] || { echo "$BIN/SLICKS missing - run ./build.sh first" >&2; exit 1; }
           cp "$BIN/SLICKS" "$RUN/SLICKS" ;;
    mingw) [ -f "$BIN/SLICKS.exe" ] || { echo "$BIN/SLICKS.exe missing - run ./build.sh mingw first" >&2; exit 1; }
           cp "$BIN/SLICKS.exe" "$RUN/SLICKS.EXE" ;;
    djgpp) [ -f "$BIN/SLICKS.exe" ] || { echo "$BIN/SLICKS.exe missing - run ./build.sh djgpp first" >&2; exit 1; }
           cp "$BIN/SLICKS.exe" "$RUN/SLICKS.EXE"; cp "$BIN/CWSDPMI.EXE" "$RUN/" ;;
esac
[ "$PREPARE" = 1 ] && exit 0

cd "$RUN"
case $T in
    host|mingw)
        EXE=./SLICKS; [ $T = mingw ] && EXE="wine ./SLICKS.EXE"
        if [ "$HEADLESS" = 1 ]; then
            SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy exec $EXE "$@"
        else
            exec $EXE "$@"
        fi ;;
    og|djgpp)
        if [ "$HEADLESS" = 1 ]; then
            # WAYLAND_DISPLAY must be unset or DOSBox-X still tries to open a window
            env -u WAYLAND_DISPLAY SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
            dosbox-x -conf "$HERE/dosbox.conf" -nomenu -fastlaunch \
                -c "mount c \"$RUN\"" -c "c:" -c "SLICKS.EXE $* > OUT.TXT" -c "exit" >/dev/null 2>&1 || true
            tr -d '\r' < OUT.TXT
        else
            exec dosbox-x -conf "$HERE/dosbox.conf" -fastlaunch -c "mount c \"$RUN\"" -c "c:" -c "SLICKS.EXE $*"
        fi ;;
esac
