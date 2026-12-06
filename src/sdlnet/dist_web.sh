#!/bin/sh
# Build the web site directory that slicks-server serves (www/ next to its executable; read live, no
# restart needed):
#   build/dist/www/                  the browser version (index.html, SLICKS.html/.js/.wasm/.data, ...)
#   build/dist/www/downloads/        slicksnet-win64.zip and slicksnet-dos.zip (fixed names, linked from
#                                    index.html; the dated zips stay in build/dist)
#
#   ./dist_web.sh [--no-build] [--delete] [DEST]
#   DEST       rsync target, e.g. user@host:/opt/slicks/www/ (or SLICKS_WEB_DEST); without one the
#              directory is only built and the rsync command is printed
#   --delete   let rsync also remove files on the server that are not in build/dist/www
#   --no-build reuse the existing web build and zips
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
OUT="$HERE/build/dist"
WWW="$OUT/www"

BUILD=1; DELETE=""; DEST="${SLICKS_WEB_DEST:-}"
for a in "$@"; do
    case "$a" in
        --no-build) BUILD=0 ;;
        --delete) DELETE="--delete-after" ;;
        -*) sed -n '2,13p' "$0" >&2; exit 1 ;;
        *) DEST="$a" ;;
    esac
done

if [ $BUILD = 1 ]; then
    ./build.sh web >/dev/null
    rm -f "$OUT"/slicksnet-dos-*.zip "$OUT"/slicksnet-win64-*.zip
    ./dist.sh dos win
fi
latest() { ls -t "$OUT"/$1-*.zip 2>/dev/null | head -1; }
DOS=$(latest slicksnet-dos); WIN=$(latest slicksnet-win64)
[ -n "$DOS" ] && [ -n "$WIN" ] || { echo "no zips in $OUT (run without --no-build)" >&2; exit 1; }

rm -rf "$WWW"
mkdir -p "$WWW/downloads"
cp -p build/web_release/www/* "$WWW/"
cp -p "$DOS" "$WWW/downloads/slicksnet-dos.zip"
cp -p "$WIN" "$WWW/downloads/slicksnet-win64.zip"
# the site must not carry the registration key (extra/ is never part of the web build or the zips)
if find "$WWW" -iname 'SLICKS.REK' | grep -q . || unzip -Z1 "$WWW/downloads/slicksnet-dos.zip" | grep -qi 'SLICKS.REK' ||
   unzip -Z1 "$WWW/downloads/slicksnet-win64.zip" | grep -qi 'SLICKS.REK'; then
    echo "SLICKS.REK found in the site - not publishing" >&2; exit 1
fi
echo "$WWW: $(find "$WWW" -type f | wc -l) files, $(du -sh "$WWW" | cut -f1)"
echo "  downloads: $(basename "$DOS"), $(basename "$WIN")"

if [ -n "$DEST" ]; then
    rsync -rltv --chmod=D755,F644 $DELETE "$WWW/" "$DEST"
else
    echo "upload: rsync -rltv --chmod=D755,F644 [--delete-after] $WWW/ user@host:/path/to/www/"
fi
