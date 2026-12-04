#!/bin/sh
# Play Slicks 'N' Slide in DOSBox-X.
#   ./play.sh              Open Watcom build (src/og, 16-bit real mode), built first if needed
#   ./play.sh --djgpp      DJGPP build (src/djgpp, 32-bit protected mode + CWSDPMI), built first
#   ./play.sh --og         original data/SLICKS.EXE, for comparison
#   ./play.sh [...] -- ARGS   pass ARGS to SLICKS.EXE (e.g. ./play.sh -- -?)
set -e
cd "$(dirname "$0")"

TREE=og
MODE=""
case "$1" in
    --og)    MODE="--og"; shift ;;
    --djgpp) TREE=djgpp; shift ;;
esac
[ "$1" = "--" ] && shift

if [ -z "$MODE" ]; then
    src/$TREE/build.sh >/dev/null || { echo "build failed - run src/$TREE/build.sh to see the errors" >&2; exit 1; }
fi
exec src/$TREE/run.sh $MODE "$@"
