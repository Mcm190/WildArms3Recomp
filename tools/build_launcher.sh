#!/usr/bin/env bash
# Builds the program that is shipped, without game code (launcher/): engine/build/launcher-<platform>/app/WildArms3Recomp with builder/ beside it.
#   tools/build_launcher.sh linux|windows
# windows: cross-compiled; first engine/scripts/fetch_win_cross.sh (llvm-mingw, SDL2).
set -euo pipefail
top="$(cd "$(dirname "$0")/.." && pwd)"; ROOT="$top/engine"; platform="${1:-linux}"; dir="$ROOT/build/launcher-$platform"
"$top/tools/fetch_zig.sh" linux; [ "$platform" = linux ] || "$top/tools/fetch_zig.sh" "$platform"
args=(-DCMAKE_BUILD_TYPE=Release -DPS2_GAME_LIBRARY=ON -DPS2_REQUIRE_SDL2=ON -DPS2_GS_PCSX2=ON "-DWA3_VERSION_SUFFIX=${WA3_VERSION_SUFFIX:-}")
if [ "$platform" = windows ]; then
  args+=(-DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/win-x86_64-mingw.cmake" -DPS2_WIN_STATIC=ON -DWA3_ZIG="$top/build/zig-windows")
else
  . "$ROOT/scripts/cxx.sh"
  args+=("${cxx_flags[@]}" -DWA3_ZIG="$top/build/zig")
  if [ -d "$top/build/linux-deps" ]; then  # for the AppImage (tools/fetch_sdl2.sh)
    args+=(-DCMAKE_PREFIX_PATH="$top/build/linux-deps" -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON '-DCMAKE_INSTALL_RPATH=$ORIGIN/../lib')
  fi
fi
cmake -S "$ROOT" -B "$dir" -G Ninja "${args[@]}" > /dev/null
ninja -C "$dir" "-j${PS2_JOBS:-$(nproc)}" ps2run wa3_builder
[ "$platform" != windows ] || "$top/tools/make_winlibs.sh" "$dir/app/builder/winlibs"
