#!/usr/bin/env bash
# Runs the development build without a window and without live translation: code that was not translated ahead of time stops the run.
#   tools/run_headless.sh <frames> [ps2run options, e.g. --press 600:start --frame-every 300]
# Pictures go to captures/, the log to local/headless.log, missing entry points to local/misses.txt.
set -uo pipefail
top="$(cd "$(dirname "$0")/.." && pwd)"; game="$top/engine/games/wa3"
frames="$1"; shift
mkdir -p "$top/local" "$top/captures"; rm -f "$top/local/misses.txt" "$top"/captures/*
export PS2_EE_LIVE=0 PS2_VU_LIVE="${PS2_VU_LIVE:-0}" PS2_GS="${PS2_GS:-pcsx2}" PS2_VU0_RECORD="$game/vu0" PS2_VU_RECORD="$game/vu1"
"$top/engine/build/native-wa3/ps2run" "$game/disc/SCUS_972.03" --disc "$game/disc.iso" --game-dir "$game" --memcard "${CARD:-$top/local/test.ps2}" \
  --misses "$top/local/misses.txt" --frames "$frames" --frames-dir "$top/captures" "$@" > "$top/local/headless.log" 2>&1
code=$?
grep -aE 'halted|miss|not translated|crash' "$top/local/headless.log" | head -5
[ ! -s "$top/local/misses.txt" ] || { echo "missing code:"; cat "$top/local/misses.txt"; }
exit $code
