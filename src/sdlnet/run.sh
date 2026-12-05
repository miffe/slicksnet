#!/bin/sh
# Run the SDL3 port with the original data files (copied to build/run).
#   ./run.sh [TARGET] [OPTIONS] [-- ARGS]
#   TARGET:  --host (default; build/host_release/SLICKS), --djgpp (DOSBox-X, build/djgpp_release/SLICKS.exe
#            + CWSDPMI), --mingw (Wine, build/mingw_release/SLICKS.exe), --og (original data/SLICKS.EXE in DOSBox-X),
#            --web (serves build/web_release/www on http://localhost:$PORT/, default port 8000;
#            the game data is inside SLICKS.data, build/run is not used)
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
        --host) T=host ;; --djgpp) T=djgpp ;; --mingw) T=mingw ;; --og) T=og ;; --web) T=web ;;
        --debug) B=debug ;;
        --headless) HEADLESS=1 ;;
        --prepare-only) PREPARE=1 ;;
        --) shift; break ;;
        *) break ;;
    esac
    shift
done

if [ $T = web ]; then
    W="build/web_$B/www"
    [ -f "$W/SLICKS.html" ] || { echo "$W/SLICKS.html missing - run ./build.sh web first" >&2; exit 1; }
    [ "$PREPARE" = 1 ] && exit 0
    PORT=${PORT:-8000}
    echo "Slicks 'N' Slide: http://localhost:$PORT/  (Ctrl+C stops the server)"
    exec python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$W"
fi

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
           cp "$BIN/SLICKS.exe" "$RUN/SLICKS.EXE"; cp "$BIN/CWSDPMI.EXE" "$RUN/"
           # networking: packet driver (loaded before the game), Watt-32 config, UDP test tool
           tools/fetch_pktdrv.sh >/dev/null
           cp build/_pktdrv/NE2000.COM WATTCP.CFG "$RUN/"
           [ -f "$BIN/UDPTEST.exe" ] && cp "$BIN/UDPTEST.exe" "$RUN/UDPTEST.EXE" ;;
esac
[ "$PREPARE" = 1 ] && exit 0

cd "$RUN"
PKT=rem
[ -f NE2000.COM ] && PKT="NE2000.COM 0x60 3 0x300"
case $T in
    host|mingw)
        EXE=./SLICKS; [ $T = mingw ] && EXE="wine ./SLICKS.EXE"
        if [ "$HEADLESS" = 1 ]; then
            # Wine drops SDL_* variables: SLICKS_NOAUDIO is the game's own switch
            SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy SLICKS_NOAUDIO=1 \
                exec $EXE "$@"
        else
            exec $EXE "$@"
        fi ;;
    og|djgpp)
        if [ "$HEADLESS" = 1 ]; then
            # WAYLAND_DISPLAY must be unset or DOSBox-X still tries to open a window
            env -u WAYLAND_DISPLAY SDL_VIDEODRIVER=dummy SDL_VIDEO_DRIVER=dummy SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
            dosbox-x -conf "$HERE/dosbox.conf" -nomenu -set "mixer nosound=true" -set "midi mididevice=none" -fastlaunch \
                -c "mount c \"$RUN\"" -c "c:" -c "$PKT > NUL" -c "SLICKS.EXE $* > OUT.TXT" -c "exit" >/dev/null 2>&1 || true
            tr -d '\r' < OUT.TXT
        else
            exec dosbox-x -conf "$HERE/dosbox.conf" -fastlaunch -c "mount c \"$RUN\"" -c "c:" -c "$PKT" -c "SLICKS.EXE $*"
        fi ;;
esac
