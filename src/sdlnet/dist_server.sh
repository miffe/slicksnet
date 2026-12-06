#!/bin/sh
# Build everything the master server machine needs into one directory, ready to copy as a whole:
#   build/dist/server/slicks-server                 the server (site read from www/ next to it)
#   build/dist/server/www/                          the browser version (index.html, SLICKS.html/.js/
#                                                   .wasm/.data, favicon, screenshots)
#   build/dist/server/www/downloads/                slicksnet-win64.zip, slicksnet-dos.zip (fixed names,
#                                                   linked from index.html; dated copies stay in build/dist)
#
#   ./dist_server.sh [--no-build]      --no-build: reuse the existing builds and zips
# Copy it yourself, e.g.  rsync -rlt --delete build/dist/server/ host:/opt/slicks/
# (the files are read on each request; restart the server when slicks-server changed).
set -e
cd "$(dirname "$0")"
HERE=$(pwd)
OUT="$HERE/build/dist"
DIR="$OUT/server"
WWW="$DIR/www"

BUILD=1
for a in "$@"; do
    case "$a" in
        --no-build) BUILD=0 ;;
        *) sed -n '2,11p' "$0" >&2; exit 1 ;;
    esac
done

if [ $BUILD = 1 ]; then
    ./build.sh web >/dev/null
    rm -f "$OUT"/slicksnet-dos-*.zip "$OUT"/slicksnet-win64-*.zip
    ./dist.sh dos win
    server/build.sh >/dev/null
fi
latest() { ls -t "$OUT"/$1-*.zip 2>/dev/null | head -1; }
DOS=$(latest slicksnet-dos); WIN=$(latest slicksnet-win64)
[ -n "$DOS" ] && [ -n "$WIN" ] && [ -x server/slicks-server ] ||
    { echo "missing zips or server/slicks-server (run without --no-build)" >&2; exit 1; }

rm -rf "$DIR"
mkdir -p "$WWW/downloads"
cp -p server/slicks-server "$DIR/"
cp -p build/web_release/www/* "$WWW/"
cp -p "$DOS" "$WWW/downloads/slicksnet-dos.zip"
cp -p "$WIN" "$WWW/downloads/slicksnet-win64.zip"
# never publish the registration key (extra/ is not part of the web build or the zips)
if find "$DIR" -iname 'SLICKS.REK' | grep -q . || unzip -Z1 "$WWW/downloads/slicksnet-dos.zip" | grep -qi 'SLICKS.REK' ||
   unzip -Z1 "$WWW/downloads/slicksnet-win64.zip" | grep -qi 'SLICKS.REK'; then
    rm -rf "$DIR"
    echo "SLICKS.REK found - not writing $DIR" >&2; exit 1
fi
chmod -R u=rwX,go=rX "$DIR"         # readable (and the server executable) for any service user
echo "$DIR: $(find "$DIR" -type f | wc -l) files, $(du -sh "$DIR" | cut -f1)"
echo "  $("$DIR/slicks-server" -version)"
echo "  downloads: $(basename "$DOS"), $(basename "$WIN")"
