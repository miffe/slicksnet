#!/bin/sh
# Build release zips of the network SDL3 port, ready to unzip and run:
#   build/dist/slicksnet-dos-VERSION.zip    DOS (DJGPP): SLICKS.EXE + CWSDPMI + Watt-32 config + game data
#   build/dist/slicksnet-win64-VERSION.zip  64-bit Windows (MinGW, SDL3 linked statically) + game data
#
#   ./dist.sh [dos] [win] [--rek]     (no target = both)
#   --rek   also include the local extras in ../../extra (SLICKS.REK registration file) - personal,
#           don't give such a zip away
# VERSION = date + git commit (+ "-dirty" with uncommitted changes).
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
DATA="$HERE/../../data"
OUT="$HERE/build/dist"

TARGETS=""; REK=0
for a in "$@"; do
    case "$a" in
        dos|win) TARGETS="$TARGETS $a" ;;
        --rek) REK=1 ;;
        *) echo "usage: $0 [dos] [win] [--rek]" >&2; exit 1 ;;
    esac
done
[ -n "$TARGETS" ] || TARGETS="dos win"

VER=$(date +%Y%m%d)-$(git rev-parse --short HEAD)
[ -z "$(git status --porcelain -- . 2>/dev/null)" ] || VER="$VER-dirty"
mkdir -p "$OUT"

# text file with DOS line endings
crlf() { sed 's/$/\r/' > "$1"; }

# game data: everything from data/ except the original executables and the Win 3.x PIF
copy_data() {
    for f in "$DATA"/*; do
        case "$(basename "$f")" in
            SLICKS.EXE|SETSOUND.EXE|SLICKS.PIF) ;;
            *) cp "$f" "$1/" ;;
        esac
    done
    if [ $REK = 1 ]; then
        for f in "$HERE/../../extra"/*; do [ -f "$f" ] && cp "$f" "$1/"; done
    fi
    return 0
}

make_zip() {    # $1 = staging dir, $2 = zip name
    rm -f "$OUT/$2"
    (cd "$1" && zip -q -X -9 -r "$OUT/$2" .)
    echo "$OUT/$2: $(unzip -Z1 "$OUT/$2" | wc -l) files, $(du -h "$OUT/$2" | cut -f1)"
}

for t in $TARGETS; do
    S="$OUT/stage-$t"
    rm -rf "$S"; mkdir -p "$S"
    case $t in
    dos)
        ./build.sh djgpp >/dev/null
        B=build/djgpp_release
        copy_data "$S"
        cp "$B/SLICKS.exe" "$S/SLICKS.EXE"
        cp thirdparty/csdpmi7b/bin/CWSDPMI.EXE "$S/"
        cp thirdparty/csdpmi7b/bin/cwsdpmi.doc "$S/CWSDPMI.DOC"
        grep -v '^#' WATTCP.CFG | crlf "$S/WATTCP.CFG"
        crlf "$S/NETWORK.TXT" <<'EOF'
Slicks 'N' Slide - network version for DOS
==========================================

Needs a 386 or better and a DPMI host: CWSDPMI.EXE (included) is used
automatically when no other one is running. Start the game with SLICKS.EXE.

Network play (main menu -> NETWORK) uses the Watt-32 TCP/IP stack, which
needs a packet driver for your network card, loaded before the game, e.g.
for an NE2000 card (also DOSBox-X: [ne2000] ne2000=true backend=slirp):

    NE2000 0x60 3 0x300
    SLICKS

Packet drivers come with the network card or from the Crynwr collection.
WATTCP.CFG gets the address by DHCP; set my_ip / netmask / gateway /
nameserver there for a fixed address. Without a packet driver the game runs
normally, only the network menu reports the error.

Internet games use the master server slicks.miffe.org (NETWORK -> MASTER
SERVER changes it; it's saved in NET.CFG). Hosting a game for players on
the Internet needs UDP port 27651 forwarded to this machine.

CWSDPMI is (C) Charles W Sandmann, redistributed unmodified; its source is
available from http://www.delorie.com/djgpp/ (see CWSDPMI.DOC).
EOF
        make_zip "$S" "slicksnet-dos-$VER.zip" ;;
    win)
        ./build.sh mingw >/dev/null
        B=build/mingw_release
        copy_data "$S"
        cp "$B/SLICKS.exe" "$S/SLICKS.EXE"
        crlf "$S/NETWORK.TXT" <<'EOF'
Slicks 'N' Slide - network version for Windows (64-bit, Windows 10 or later)
===========================================================================

Start SLICKS.EXE. Keep it in this folder with the game files.

Network play: main menu -> NETWORK. Games on the local network are found
automatically; Internet games use the master server slicks.miffe.org
(NETWORK -> MASTER SERVER changes it; it's saved in NET.CFG). Allow the
game through the Windows firewall when asked. Hosting a game for players on
the Internet needs UDP port 27651 forwarded to this computer.
EOF
        make_zip "$S" "slicksnet-win64-$VER.zip" ;;
    esac
    rm -rf "$S"
done
