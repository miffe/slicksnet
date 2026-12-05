#!/bin/sh
# Download the Crynwr NE2000 packet driver (GPL, from the FreeDOS 1.2 package repository) into
# build/_pktdrv/NE2000.COM - needed to run the DOS build's networking in DOSBox-X.
set -e
cd "$(dirname "$0")/.."
D=build/_pktdrv
[ -f $D/NE2000.COM ] && exit 0
mkdir -p $D
T=$(mktemp -d)
curl -sSL -m 60 -o "$T/crynwr.zip" \
    https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.2/repos/net/crynwr.zip
unzip -q -o -j "$T/crynwr.zip" DRIVERS/CRYNWR/NE2000.COM -d "$D"
rm -rf "$T"
echo "fetched $D/NE2000.COM"
