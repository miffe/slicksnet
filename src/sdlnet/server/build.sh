#!/bin/sh
# Build the self-contained server binary: web build of the game + data checksums embedded.
#   ./build.sh            -> server/slicks-server
#   ./build.sh --no-web   reuse an existing ../build/web_release/www instead of rebuilding it
set -e
cd "$(dirname "$0")"
ROOT=$(cd ../../.. && pwd)
WWW=../build/web_release/www
EMB=internal/web/embed

[ "$1" = --no-web ] || ../build.sh web

rm -rf "$EMB/www" "$EMB/data.txt"
mkdir -p "$EMB/www"
cp -r "$WWW"/. "$EMB/www/"

# CRC32 (IEEE, same as the game's net_crc32) of the data files the server validates against.
python3 -I - "$ROOT/data" > "$EMB/data.txt" <<'PY'
import sys, zlib, glob, os
d = sys.argv[1]
crc = lambda p: zlib.crc32(open(p, 'rb').read()) & 0xffffffff
print("CRC000 %08x" % crc(os.path.join(d, "SLICKS.000")))
print("CRCDAT %08x" % crc(os.path.join(d, "SLICKS.DAT")))
for p in sorted(glob.glob(os.path.join(d, "*.SS"))):
    # without the TOP 10 part (bytes 0x08..0x16a), like the game's net_track_crc32
    t = bytearray(open(p, 'rb').read()); t[0x08:0x16b] = bytes(len(t[0x08:0x16b]))
    print("TRACK %s %08x" % (os.path.splitext(os.path.basename(p))[0].upper(), zlib.crc32(t) & 0xffffffff))
PY

# version = git commit (+ -dirty) and build date; shown by -version and in the startup log
VERSION="$(git describe --always --dirty 2>/dev/null || echo unknown) $(date -u +%Y-%m-%dT%H:%MZ)"
go build -trimpath -ldflags "-s -w -X 'main.version=$VERSION'" -o slicks-server ./cmd/slicks-server
ls -l slicks-server
