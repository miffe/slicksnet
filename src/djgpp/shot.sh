#!/bin/sh
# DJGPP port: run the game on a virtual X display (Xvfb) and take screenshots, optionally sending keys.
#   ./shot.sh [--og] OUTDIR "STEP" ...
# Each STEP is "WAIT_SECONDS[:xdotool-keys]", e.g. "8" or "3:Return" or "2:Down Down Return".
# A key "+Up" presses and holds Up, "-Up" releases it (e.g. "4:+Up" drives for 4 s, then "1:-Up").
# A screenshot OUTDIR/NN.png is taken after every step. Example:
#   ./shot.sh build/shots 10 "2:Return" 5
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
OGFLAG=""
if [ "$1" = "--og" ]; then OGFLAG="--og"; shift; fi
OUT=$1; shift
mkdir -p "$OUT"

# prepare build/run (run.sh copies data + exe); don't start DOSBox from it
RUN="$HERE/build/run"
"$HERE/run.sh" $OGFLAG --prepare-only

DISP=:$(( 90 + $$ % 9 ))
Xvfb $DISP -screen 0 1024x768x24 >/dev/null 2>&1 &
XPID=$!
sleep 1
env -u WAYLAND_DISPLAY DISPLAY=$DISP SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy \
    dosbox-x -conf "$HERE/dosbox.conf" -nomenu -set "mixer nosound=true" -set "midi mididevice=none" -fastlaunch \
    -c "mount c \"$RUN\"" -c "c:" -c "SLICKS.EXE" >/dev/null 2>&1 &
DPID=$!
trap 'kill $DPID $XPID 2>/dev/null || true' EXIT

n=0
for step in "$@"; do
    w=${step%%:*}
    keys=""
    case "$step" in *:*) keys=${step#*:} ;; esac
    if [ -n "$keys" ]; then
        DISPLAY=$DISP xdotool search --sync --onlyvisible --class dosbox windowactivate --sync >/dev/null 2>&1 || true
        for k in $keys; do
            case "$k" in
                +*) DISPLAY=$DISP xdotool keydown "${k#+}" ;;     # +Up = hold Up
                -*) DISPLAY=$DISP xdotool keyup "${k#-}" ;;       # -Up = release Up
                *)  DISPLAY=$DISP xdotool key --delay 80 "$k"; sleep 0.3 ;;
            esac
        done
    fi
    sleep "$w"
    n=$((n + 1))
    DISPLAY=$DISP import -window root "$OUT/$(printf %02d $n).png"
done
