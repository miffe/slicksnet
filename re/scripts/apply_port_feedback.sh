#!/bin/sh
# Apply analysis results to a Ghidra project (default: ghidra/sns), in the required order:
#   1. ApplyNames   re/data/names/P.json      create/delete/rename functions, signatures, comments
#   2. FixSwitch    re/data/switches.txt      resolve computed jumps, alternating with RepairFlow
#      RepairFlow                              (disassembles code Ghidra left undefined, clears junk
#                                             auto-data blocking it); repeated because some jumps only
#                                             become part of a function after other fixes
#   3. ApplyStructs re/data/structs/[A-E].json + P.json   structs, globals, struct params/returns
#   4. FixReturns                              DX:AX returns for long/far-pointer functions
# usage: re/scripts/apply_port_feedback.sh [PROJECT_DIR]   (PROJECT_DIR contains sns.gpr)
# Test on a copy first:  cp -a ghidra/sns.gpr ghidra/sns.rep /tmp/x/ && re/scripts/apply_port_feedback.sh /tmp/x
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
P="${1:-$ROOT/ghidra}"
R="$ROOT/re/scripts"
D="$ROOT/re/data"
H=/opt/ghidra/support/analyzeHeadless
[ -e "$P/sns.lock" ] && { echo "project is open in Ghidra (sns.lock) - close it first" >&2; exit 1; }

SW=$(grep -v '^#' "$D/switches.txt" | tr '\n' ' ')
$H "$P" sns -process SLICKS_UNPACKED.EXE -noanalysis -scriptPath "$R" \
    -postScript ApplyNames.java "$D/names/P.json" \
    -postScript FixSwitch.java $SW \
    -postScript RepairFlow.java \
    -postScript FixSwitch.java $SW \
    -postScript RepairFlow.java \
    -postScript FixSwitch.java $SW \
    -postScript ApplyStructs.java "$D"/structs/A.json "$D"/structs/B.json "$D"/structs/C.json \
                                  "$D"/structs/D.json "$D"/structs/E.json "$D"/structs/P.json \
    -postScript FixReturns.java 2>&1 \
  | grep -E 'WARN |DONE|CREATED|DELETED|NOTE|FIXSWITCH|REPAIRFLOW|ERROR|Exception' | grep -v Loopback | sed 's/.*java> //'
