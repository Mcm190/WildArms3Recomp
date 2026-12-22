#!/usr/bin/env bash
# Builds SDL2 from its release into build/linux-deps, for the AppImage. It opens X11, Wayland and the sound libraries only when they are
# there, so the program needs nothing but the C library from the player's system. Safe to run again.
set -euo pipefail
cd "$(dirname "$0")/.."
version=2.32.10; sha256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165; dl=build/dl; out="$PWD/build/linux-deps"
[ ! -f "$out/lib/libSDL2-2.0.so.0" ] || { echo "ok: build/linux-deps"; exit 0; }
mkdir -p "$dl"
[ -f "$dl/SDL2-$version.tar.gz" ] || { curl -fsSL --proto '=https' -o "$dl/SDL2.part" "https://github.com/libsdl-org/SDL/releases/download/release-$version/SDL2-$version.tar.gz" && mv "$dl/SDL2.part" "$dl/SDL2-$version.tar.gz"; }
echo "$sha256  $dl/SDL2-$version.tar.gz" | sha256sum -c --quiet
tar --no-same-owner -xzf "$dl/SDL2-$version.tar.gz" -C "$dl"
cmake -S "$dl/SDL2-$version" -B "$dl/sdl2-build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$out" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_STATIC=OFF -DSDL_TEST=OFF > "$dl/sdl2.log"
grep -E 'SDL_(X11|WAYLAND|PULSEAUDIO|PIPEWIRE|ALSA|LIBUDEV) ' "$dl/sdl2.log" || true
ninja -C "$dl/sdl2-build" install > /dev/null
rm -rf "$dl/sdl2-build" "$dl/SDL2-$version"
echo "ok: build/linux-deps"
