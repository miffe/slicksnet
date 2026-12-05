#!/bin/sh
# Run the game on a virtual X display (Xvfb) and take screenshots, optionally sending keys.
#   ./shot.sh [--host|--djgpp|--mingw|--og|--web] OUTDIR "STEP" ...   (--web: Chromium + local HTTP server)
# Each STEP is "WAIT_SECONDS[:xdotool-keys]", e.g. "8" or "3:Return" or "2:Down Down Return".
# A key "+Up" presses and holds Up, "-Up" releases it (e.g. "4:+Up" drives for 4 s, then "1:-Up").
# A screenshot OUTDIR/NN.png is taken after every step. Example:
#   ./shot.sh build/shots 10 "2:Return" 5
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
T=--host
case "$1" in --host|--djgpp|--mingw|--og|--web) T=$1; shift ;; esac
OUT=$1; shift
mkdir -p "$OUT"
RUN="$HERE/build/run"
"$HERE/run.sh" $T --prepare-only

DISP=:$(( 90 + $$ % 9 ))
Xvfb $DISP -screen 0 1024x768x24 >/dev/null 2>&1 &
XPID=$!
sleep 1
cd "$RUN"
PKT=rem
[ -f NE2000.COM ] && PKT="NE2000.COM 0x60 3 0x300"
case $T in
    --host)  env -u WAYLAND_DISPLAY DISPLAY=$DISP SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy SLICKS_NOAUDIO=1 ./SLICKS >/dev/null 2>&1 & ;;
    --mingw) env -u WAYLAND_DISPLAY DISPLAY=$DISP SDL_AUDIO_DRIVER=dummy SLICKS_NOAUDIO=1 wine ./SLICKS.EXE >/dev/null 2>&1 & ;;
    --web)   PORT=$(( 8100 + $$ % 100 ))
             PORT=$PORT "$HERE/run.sh" --web >/dev/null 2>&1 &
             SPID=$!
             sleep 1
             PROFILE=$(mktemp -d)
             env -u WAYLAND_DISPLAY DISPLAY=$DISP chromium --user-data-dir="$PROFILE" --no-first-run \
                 --no-default-browser-check --mute-audio --autoplay-policy=no-user-gesture-required \
                 --window-position=0,0 --window-size=1024,768 --app="http://localhost:$PORT/SLICKS.html" \
                 >/dev/null 2>&1 & ;;
    *)       env -u WAYLAND_DISPLAY DISPLAY=$DISP SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
                 dosbox-x -conf "$HERE/dosbox.conf" -nomenu -set "mixer nosound=true" -set "midi mididevice=none" -fastlaunch \
                 -c "mount c \"$RUN\"" -c "c:" -c "$PKT" -c "SLICKS.EXE" >/dev/null 2>&1 & ;;
esac
GPID=$!
cd "$HERE"
trap 'kill $GPID $XPID ${SPID:-} 2>/dev/null || true; [ -n "${PROFILE:-}" ] && rm -rf "$PROFILE"' EXIT

n=0
for step in "$@"; do
    w=${step%%:*}
    keys=""
    case "$step" in *:*) keys=${step#*:} ;; esac
    if [ -n "$keys" ]; then
        WID=$(DISPLAY=$DISP xdotool search --onlyvisible --name . 2>/dev/null | tail -1)
        [ -n "$WID" ] && DISPLAY=$DISP xdotool windowactivate --sync "$WID" >/dev/null 2>&1 || true
        for k in $keys; do
            case "$k" in
                +*) DISPLAY=$DISP xdotool keydown "${k#+}" ;;
                -*) DISPLAY=$DISP xdotool keyup "${k#-}" ;;
                *)  DISPLAY=$DISP xdotool key --delay 80 "$k"; sleep 0.3 ;;
            esac
        done
    fi
    sleep "$w"
    n=$((n + 1))
    DISPLAY=$DISP import -window root "$OUT/$(printf %02d $n).png"
done
