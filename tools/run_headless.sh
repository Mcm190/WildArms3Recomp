#!/usr/bin/env bash
# Runs the development build without a window and without live translation: code that was not translated ahead of time stops the run.
#   tools/run_headless.sh <frames> [ps2run options, e.g. --press 600:start --frame-every 300]
# Pictures, log.txt and misses.txt (missing entry points) go to captures/, or to $OUT.
set -uo pipefail
top="$(cd "$(dirname "$0")/.." && pwd)"; game="$top/engine/games/wa3"
frames="$1"; shift
out="${OUT:-$top/captures}"  # a folder of its own lets several runs go at once
mkdir -p "$out"; rm -f "$out"/frame_*.ppm "$out/misses.txt" "$out/log.txt"
export PS2_EE_LIVE=0 PS2_VU_LIVE="${PS2_VU_LIVE:-0}" PS2_GS="${PS2_GS:-pcsx2}" PS2_VU0_RECORD="$game/vu0" PS2_VU_RECORD="$game/vu1"
"$top/engine/build/native-wa3/ps2run" "$game/disc/SCUS_972.03" --disc "$game/disc.iso" --game-dir "$game" --memcard "${CARD:-$out/test.ps2}" \
  --misses "$out/misses.txt" --frames "$frames" --frames-dir "$out" "$@" > "$out/log.txt" 2>&1
code=$?
grep -aE 'halted|miss|not translated|crash' "$out/log.txt" | head -5
[ ! -s "$out/misses.txt" ] || { echo "missing code:"; cat "$out/misses.txt"; }
exit $code
