#!/bin/sh
# Two-machine network test: a Linux host (SLICKS_NETAUTO=host:2) and a client on CLIENT = host | djgpp |
# mingw, each on its own virtual X display. Both leave the shop (Esc), drive (Caps Lock) and steer;
# screenshots OUTDIR/A*.png / B*.png, frame hashes OUTDIR/hashA.txt / hashB.txt (compared at the end).
# Silent (no audio). Needs the host build and the client's build.
#   tools/net2test.sh [CLIENT] [OUTDIR]
# Environment: A_AUTO / B_AUTO override SLICKS_NETAUTO of the host side / the client
# (default host:2 / join), MASTER=host:port sets SLICKS_MASTER for both (B_MASTER for the client,
# e.g. 10.0.2.2:port from inside DOSBox-X).
# RACED=1 rewrites both machines' TOP 10 parts differently (must still match), B_TAMPER=1 changes every track of the client outside the TOP 10 part (the match must be refused).
set -e
cd "$(dirname "$0")/.."
G=$(pwd)
CL=${1:-host}
OUT=$(mkdir -p "${2:-build/net2test}" && cd "${2:-build/net2test}" && pwd)
rm -rf "$OUT"/*
WAIT=${WAIT:-24}                     # seconds until both are in the shop
[ "$CL" = djgpp ] && WAIT=${WAIT_DOS:-45}

./run.sh --host --prepare-only
cp -r build/run "$OUT/runA"
case $CL in
    host)  cp -r build/run "$OUT/runB" ;;
    djgpp) ./run.sh --djgpp --prepare-only; cp -r build/run "$OUT/runB" ;;
    mingw) ./run.sh --mingw --prepare-only; cp -r build/run "$OUT/runB" ;;
esac
# RACED=1: rewrite the TOP 10 part of both machines' tracks like a race does (valid checksums, random
# names and race count) -> the tracks must still match
if [ "${RACED:-0}" = 1 ]; then
    python3 -I - "$OUT"/runA/*.SS "$OUT"/runB/*.SS <<'PY'
import sys, random
for p in sys.argv[1:]:
    d = bytearray(open(p, 'rb').read())
    if d[5] != 2:
        continue
    table = 0
    for i in range(11):
        o = 8 + 32 * i
        d[o:o + 19] = bytes(random.choice(b'ABCDEFGHIJ ') for _ in range(19))
        s = sum((b ^ 0x7B) + 3 for b in d[o:o + 29]) & 0xffff
        d[o + 29:o + 31] = s.to_bytes(2, 'big'); d[o + 31] = (s + 0x66) & 0xff
        table = (table + ((s | 0x24) ^ 100)) & 0xffff
    d[0x168:0x16a] = random.randrange(65536).to_bytes(2, 'big'); d[0x16a] = table & 0xff
    open(p, 'wb').write(d)
PY
fi
# B_TAMPER=1: change a byte after the TOP 10 part of B's tracks -> the match must be refused
if [ "${B_TAMPER:-0}" = 1 ]; then
    for f in "$OUT/runB"/*.SS; do printf '\377' | dd of="$f" bs=1 seek=400 conv=notrunc status=none; done
fi

Xvfb :91 -screen 0 1024x768x24 >/dev/null 2>&1 & XA=$!
Xvfb :92 -screen 0 1024x768x24 >/dev/null 2>&1 & XB=$!
sleep 1
(cd "$OUT/runA" && env -u WAYLAND_DISPLAY DISPLAY=:91 SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy SLICKS_NOAUDIO=1 \
    SLICKS_DEBUG=1 SLICKS_NETAUTO=${A_AUTO:-host:2} SLICKS_MASTER=${MASTER:-} SLICKS_NETHASH="$OUT/hashA.txt" ./SLICKS > "$OUT/outA.txt" 2>&1) & PA=$!
sleep 3
cd "$OUT/runB"
case $CL in
    host)  env -u WAYLAND_DISPLAY DISPLAY=:92 SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy SLICKS_NOAUDIO=1 SLICKS_DEBUG=1 \
               SLICKS_NETAUTO=${B_AUTO:-join} SLICKS_MASTER=${B_MASTER:-${MASTER:-}} ${FORCE_RELAY:+SLICKS_FORCE_RELAY=1} SLICKS_NETHASH="$OUT/hashB.txt" ./SLICKS > "$OUT/outB.txt" 2>&1 & ;;
    mingw) env -u WAYLAND_DISPLAY DISPLAY=:92 WINEDEBUG=-all SLICKS_NOAUDIO=1 SLICKS_DEBUG=1 SLICKS_NETAUTO=${B_AUTO:-join} SLICKS_MASTER=${B_MASTER:-${MASTER:-}} \
               SLICKS_NETHASH=HASH.TXT wine ./SLICKS.EXE > "$OUT/outB.txt" 2>&1 & ;;
    djgpp) env -u WAYLAND_DISPLAY DISPLAY=:92 SDL_AUDIODRIVER=dummy SDL_AUDIO_DRIVER=dummy dosbox-x -conf "$G/dosbox.conf" -nomenu \
               -set "mixer nosound=true" -set "midi mididevice=none" -fastlaunch -c "mount c \"$OUT/runB\"" -c "c:" \
               -c "NE2000.COM 0x60 3 0x300 > NUL" -c "set SLICKS_DEBUG=1" -c "set SLICKS_NETAUTO=${B_AUTO:-join:10.0.2.2}" -c "set SLICKS_MASTER=${B_MASTER:-}" \
               -c "set SLICKS_NETHASH=HASH.TXT" -c "set SLICKS_EXIT_AFTER=$((WAIT + 25))" -c "SLICKS.EXE > OUT.TXT" >/dev/null 2>&1 & ;;
esac
PB=$!
cd "$G"
ka() { DISPLAY=:91 xdotool "$@"; }
kb() { DISPLAY=:92 xdotool "$@"; }
shot() { DISPLAY=:91 import -window root "$OUT/A$1.png"; DISPLAY=:92 import -window root "$OUT/B$1.png"; }
sleep "$WAIT"; shot 1
ka key Escape; kb key Escape; sleep 8; shot 2
ka keydown Caps_Lock; kb keydown Caps_Lock; sleep 4; shot 3
kb keydown z; sleep 1; kb keyup z; ka keydown x; sleep 1; ka keyup x; sleep 4; shot 4
ka keyup Caps_Lock; kb keyup Caps_Lock; sleep 1
case "${SCENARIO:-}" in
    match)  # the owner ends the race (F9) -> results -> intermission: next race -> shop of race 2
        ka key F9; sleep 4; shot 5
        ka key Return; kb key Return; sleep 4; shot 6       # TOP10 / results screens
        ka key Return; sleep 8; shot 7                      # owner: next race
        ka key Escape; kb key Escape; sleep 10; shot 8      # shop of race 2 -> race 2
        ka keydown Caps_Lock; kb keydown Caps_Lock; sleep 5; shot 9
        ka keyup Caps_Lock; kb keyup Caps_Lock ;;
    leave)  # the client leaves during the race: a computer drives its car on
        kb key Escape; sleep 1; kb key y; sleep 6; shot 5
        sleep 4; shot 6 ;;
esac
kill $PA 2>/dev/null || true
[ "$CL" = djgpp ] && sleep 8          # the DOS game exits by itself (files are only written on close)
kill $XB; sleep 3; kill -9 $PB 2>/dev/null || true
[ "$CL" = mingw ] && wineserver -k 2>/dev/null || true
kill $XA 2>/dev/null || true
[ -f "$OUT/runB/HASH.TXT" ] && tr -d '\r' < "$OUT/runB/HASH.TXT" > "$OUT/hashB.txt"
nA=$(wc -l < "$OUT/hashA.txt" 2>/dev/null || echo 0); nB=$(wc -l < "$OUT/hashB.txt" 2>/dev/null || echo 0)
n=$nA; [ "$nB" -lt "$n" ] && n=$nB
echo "frames: host $nA, client $nB"
head -n "$n" "$OUT/hashA.txt" > "$OUT/.a" 2>/dev/null || true
head -n "$n" "$OUT/hashB.txt" > "$OUT/.b" 2>/dev/null || true
if [ "$n" -gt 0 ] && cmp -s "$OUT/.a" "$OUT/.b"; then
    echo "OK: the first $n frame hashes are identical"
else
    echo "MISMATCH or no frames"; exit 1
fi
