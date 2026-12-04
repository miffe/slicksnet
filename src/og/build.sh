#!/bin/sh
# Build with Open Watcom v2. Arguments are passed to wmake, e.g.:
#   ./build.sh            optimised build -> build/SLICKS.EXE
#   ./build.sh DEBUG=1    unoptimised build with debug info -> build/dbg/SLICKS.EXE
#   ./build.sh check      compile all modules, no link
#   ./build.sh clean
set -e
cd "$(dirname "$0")"

WATCOM=${WATCOM:-/opt/watcom}
export WATCOM
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h"          # DOS headers (not the Linux ones in lh/)
export EDPATH="$WATCOM/eddat"

exec wmake -h -e "$@"
