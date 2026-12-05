#!/bin/sh
# Browser player test: a local Go master server (server/slicks-server, serving build/web_release/www)
# on UDP :27700 / HTTP 127.0.0.1:8098; player A = the Linux build creating a game on the server
# (SLICKS_NETAUTO=server-create:2), player B = the web build in Chromium joining it from the list.
# Both leave the shop and drive; screenshots and frame hashes in OUTDIR. Silent.
#   tools/netwebtest.sh [OUTDIR]
set -e
cd "$(dirname "$0")/.."
G=$(pwd)
OUT=$(mkdir -p "${1:-build/netwebtest}" && cd "${1:-build/netwebtest}" && pwd)
rm -rf "$OUT"/*
./run.sh --host --prepare-only
cp -r build/run "$OUT/runA"

server/slicks-server -http 127.0.0.1:8098 -udp :27700 -www "$G/build/web_release/www" -v > "$OUT/server.log" 2>&1 & SV=$!
Xvfb :91 -screen 0 1024x768x24 >/dev/null 2>&1 & XA=$!
Xvfb :92 -screen 0 1024x768x24 >/dev/null 2>&1 & XB=$!
sleep 1
(cd "$OUT/runA" && env -u WAYLAND_DISPLAY DISPLAY=:91 SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy SLICKS_NOAUDIO=1 SLICKS_DEBUG=1 \
    SLICKS_NETAUTO=server-create:2 SLICKS_MASTER=127.0.0.1:27700 SLICKS_NETHASH="$OUT/hashA.txt" ./SLICKS > "$OUT/outA.txt" 2>&1) & PA=$!
sleep 3
PR=$(mktemp -d)
env -u WAYLAND_DISPLAY DISPLAY=:92 chromium --user-data-dir="$PR" --no-first-run --no-default-browser-check --mute-audio \
    --autoplay-policy=no-user-gesture-required --enable-logging=stderr --v=0 --window-size=1024,768 \
    --app="http://127.0.0.1:8098/SLICKS.html?env.SLICKS_NETAUTO=inet-join&env.SLICKS_NETHASH=-&env.SLICKS_DEBUG=1" \
    > "$OUT/chrome.log" 2>&1 & PB=$!
shot() { DISPLAY=:91 import -window root "$OUT/A$1.png"; DISPLAY=:92 import -window root "$OUT/B$1.png"; }
sleep ${WAIT:-30}; shot 1
DISPLAY=:91 xdotool key Escape; DISPLAY=:92 xdotool key Escape; sleep 10; shot 2
DISPLAY=:91 xdotool keydown Caps_Lock; DISPLAY=:92 xdotool keydown Caps_Lock; sleep 8; shot 3
DISPLAY=:91 xdotool keyup Caps_Lock; DISPLAY=:92 xdotool keyup Caps_Lock
kill $PA $PB 2>/dev/null || true
sleep 1
kill $XA $XB $SV 2>/dev/null || true
rm -rf "$PR"
grep -o 'CONSOLE:[0-9]*\] "[0-9]* [0-9]* [0-9a-f]*"' "$OUT/chrome.log" | sed 's/.*"\(.*\)"/\1/' > "$OUT/hashB.txt" || true
nA=$(wc -l < "$OUT/hashA.txt" 2>/dev/null || echo 0); nB=$(wc -l < "$OUT/hashB.txt")
n=$nA; [ "$nB" -lt "$n" ] && n=$nB
echo "frames: native $nA, browser $nB"
head -n "$n" "$OUT/hashA.txt" > "$OUT/.a" 2>/dev/null || true
head -n "$n" "$OUT/hashB.txt" > "$OUT/.b"
if [ "$n" -gt 0 ] && cmp -s "$OUT/.a" "$OUT/.b"; then
    echo "OK: the first $n frame hashes are identical"
else
    echo "MISMATCH or no frames"; exit 1
fi
