#!/usr/bin/env bash
# Cross-compiles the Windows build on Linux: engine/build/win-wa3/ps2run.exe, one file without DLLs.
# First: tools/build_game.sh (translates the game) and engine/scripts/fetch_win_cross.sh (llvm-mingw, SDL2).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../engine" && pwd)"
[ -d "$ROOT/generated/wa3" ] || { echo "run tools/build_game.sh first" >&2; exit 1; }
[ -d "$ROOT/third_party/llvm-mingw" ] || { echo "run engine/scripts/fetch_win_cross.sh first" >&2; exit 1; }
cmake -S "$ROOT" -B "$ROOT/build/win-wa3" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/win-x86_64-mingw.cmake" -DCMAKE_BUILD_TYPE=Release \
  -DPS2_GENERATED="$ROOT/generated/wa3" -DPS2_WIN_STATIC=ON -DPS2_REQUIRE_SDL2=ON -DPS2_GS_PCSX2=ON > /dev/null
ninja -C "$ROOT/build/win-wa3" "-j${PS2_JOBS:-$(nproc)}" ps2run
