#!/usr/bin/env bash
# Translates the game from the disc image and builds build/native (development build, Linux).
#   tools/build_game.sh ["path to.iso"]
# engine/scripts/port.sh is not used: it finds overlays by running the game and keeps at most 32 of them.
# Here every overlay comes from the disc (tools/wa3disc.py), so there is nothing to explore.
set -euo pipefail
top="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$top/engine"
iso="${1:-$top/Wild Arms 3 (USA).iso}"
game="$ROOT/games/wa3"; generated="$ROOT/generated/wa3"; native="$ROOT/build/native-wa3"; tools="$ROOT/build/tools"
py=(python3 -X utf8)
ninja_jobs="-j${PS2_JOBS:-$(nproc)}"

[ -x "$tools/eerecomp" ] || "$ROOT/scripts/setup.sh" --native-only
ninja -C "$tools" eerecomp vurecomp | tail -1

echo "== disc"
mkdir -p "$game/disc" "$game/vu0" "$game/vu1"
ln -sfn "$(readlink -f "$iso")" "$game/disc.iso"
for f in SYSTEM.CNF SCUS_972.03; do "${py[@]}" -I "$ROOT/scripts/disc.py" extract "$game/disc.iso" "$game/disc" "$f" > /dev/null; done
rm -rf "$game/overlays"
"${py[@]}" -I "$top/tools/wa3disc.py" overlays "$game/disc.iso" "$game"
rm -rf "$game/vu1_disc"
"${py[@]}" -I "$top/tools/wa3disc.py" vu1 "$game/disc.iso" "$game/vu1_disc"
elf="$game/disc/SCUS_972.03"

echo "== translate"
# entries/*.txt: entry points the overlays and the executable do not show by themselves (addresses only, no game code)
touch "$game/entries_found.txt"
cat "$game/overlay_entries.txt" "$top/config/entries.txt" "$game/entries_found.txt" | grep -v '^#' | sort -u > "$game/entries.txt"
# Into a fresh folder, then only changed files are copied, so an unchanged unit is not compiled again.
fresh="$generated.new"; rm -rf "$fresh"; mkdir -p "$fresh" "$generated"
"$tools/eerecomp" "$elf" --entries "$game/entries.txt" --overlays "$game/overlays" --probes "$top/config/probes.txt" --out "$fresh" | tail -4
"$tools/vurecomp" "$game/vu1_disc" "$fresh" --vu0-dir "$game/vu0" --elf "$elf" | tail -1
rsync -rc --delete "$fresh/" "$generated/"; rm -rf "$fresh"

echo "== compile"
. "$ROOT/scripts/configure.sh"; . "$ROOT/scripts/runtime.sh"; . "$ROOT/scripts/build_units.sh"; . "$ROOT/scripts/cxx.sh"
shared_runtime
shared_renderer
[ -n "$renderer_lib" ] || { echo "the PCSX2 renderer did not build" >&2; exit 1; }
renderer_arguments
check_configuration "$native" PS2_GENERATED
configure_folder "$native" PS2_GENERATED -DCMAKE_BUILD_TYPE=Release "${cxx_flags[@]}" -DPS2_GENERATED="$generated" \
  -DPS2_RUNTIME_LIB="$runtime_lib" -DPS2_REQUIRE_SDL2=ON "${renderer_args[@]}"
ps2_ninja "$native" ps2run
echo "built ${native#"$top"/}/ps2run"
