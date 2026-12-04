#!/bin/sh
# Play Slicks 'N' Slide in DOSBox-X.
#   ./play.sh              rebuilt game (src/og, built first if needed)
#   ./play.sh --og         original og/SLICKS.EXE, for comparison
#   ./play.sh -- ARGS      pass ARGS to SLICKS.EXE (e.g. ./play.sh -- -?)
set -e
cd "$(dirname "$0")"

OG=""
if [ "$1" = "--og" ]; then OG="--og"; shift; fi
[ "$1" = "--" ] && shift

if [ -z "$OG" ]; then
    src/og/build.sh >/dev/null || { echo "build failed - run src/og/build.sh to see the errors" >&2; exit 1; }
fi
exec src/og/run.sh $OG "$@"
