#!/usr/bin/env bash
# Packs a release from a finished tools/build_launcher.sh build.
#   tools/package.sh linux   VERSION OUT_DIR   -> WildArms3Recomp-VERSION-Linux-x86_64.AppImage  (needs $APPIMAGETOOL; $APPIMAGE_RUNTIME)
#   tools/package.sh windows VERSION OUT_DIR   -> WildArms3Recomp-VERSION-Windows-x64.zip
# BUILD: another build folder than engine/build/launcher-<platform>. APPDIR_ONLY=1: stops before the AppImage is made.
# Nothing of the game is in either: the player's own disc is translated on their PC (launcher/builder.cpp).
set -euo pipefail
platform="$1"; version="$2"; mkdir -p "$3"; out="$(cd "$3" && pwd)"
root="$(cd "$(dirname "$0")/.." && pwd)"; app="${BUILD:-$root/engine/build/launcher-$platform}/app"
stage="$out/stage-$platform"; rm -rf "$stage"; mkdir -p "$stage"

common() {  # $1 = the program's folder
    cp -rL "$app/builder" "$1/builder"; rm -rf "$1/builder/zig/doc"
    cp "$root/README.md" "$root/LICENSE" "$1/"; cp "$root/engine/NOTICE.txt" "$1/NOTICE.txt"; cp -r "$root/licenses" "$1/licenses"
    # never anything of the game in a package
    local bad; bad="$(find "$1" \( -iname 'SCUS*' -o -iname '*.iso' -o -iname '*.chd' -o -iname 'wa3_game*' -o -iname '*.ps2' -o -iname 'boot.elf' -o -iname '*.state' \) -print)"
    [ -z "$bad" ] || { echo "game files in the package: $bad" >&2; exit 1; }
}

case "$platform" in
windows)
    dir="$stage/WildArms3Recomp"; mkdir -p "$dir"
    cp "$app/WildArms3Recomp.exe" "$root/recomplauncher.json" "$dir/"
    common "$dir"
    zip="$out/WildArms3Recomp-$version-Windows-x64.zip"; rm -f "$zip"
    (cd "$stage" && zip -qr "$zip" WildArms3Recomp)
    echo "$zip" ;;
linux)
    dir="$stage/AppDir"; lib="$dir/usr/lib"; icons="$dir/usr/share/icons/hicolor/256x256/apps"; mkdir -p "$dir/usr/bin" "$lib" "$icons"
    cp "$app/WildArms3Recomp" "$dir/usr/bin/"; strip "$dir/usr/bin/WildArms3Recomp"
    cp "$root/recomplauncher.json" "$dir/"
    common "$dir/usr/bin"
    # SDL2, and the shader compiler with what it needs. The C and C++ libraries, the Vulkan loader and the drivers are the system's.
    sdl="$root/build/linux-deps/lib/libSDL2-2.0.so.0"
    [ -f "$sdl" ] || { echo "first tools/fetch_sdl2.sh and tools/build_launcher.sh linux" >&2; exit 1; }
    cp -L "$sdl" "$lib/"; strip "$lib/libSDL2-2.0.so.0"
    shaderc=""; for n in libshaderc_shared.so.1 libshaderc.so.1; do shaderc="${shaderc:-$(ldconfig -p | awk -v n="$n" '$1 == n && /x86-64/ {print $NF; exit}')}"; done
    [ -n "$shaderc" ] || { echo "no shaderc library on this system" >&2; exit 1; }
    cp -L "$shaderc" "$lib/"
    ldd "$shaderc" | awk '/=> \// {print $1, $3}' | while read -r name file; do
        case "$name" in libc.*|libm.*|libdl.*|libpthread.*|librt.*|libstdc++.*|libgcc_s.*) ;; *) cp -L "$file" "$lib/$name" ;; esac
    done
    cp "$root/launcher/icon.png" "$dir/wildarms3recomp.png"; cp "$root/launcher/icon.png" "$icons/wildarms3recomp.png"
    cat > "$dir/wildarms3recomp.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Wild Arms 3 Recompiled
Comment=Wild Arms 3, recompiled for PC from your own disc
Exec=WildArms3Recomp
Icon=wildarms3recomp
Categories=Game;
Terminal=false
EOF
    cat > "$dir/AppRun" <<'EOF'
#!/bin/sh
here="$(dirname "$(readlink -f "$0")")"
export LD_LIBRARY_PATH="$here/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$here/usr/bin/WildArms3Recomp" "$@"
EOF
    chmod +x "$dir/AppRun"
    [ -z "${APPDIR_ONLY:-}" ] || { echo "$dir"; exit 0; }
    image="$out/WildArms3Recomp-$version-Linux-x86_64.AppImage"; rm -f "$image"
    ARCH=x86_64 "${APPIMAGETOOL:-appimagetool}" ${APPIMAGE_RUNTIME:+--runtime-file "$APPIMAGE_RUNTIME"} --no-appstream "$dir" "$image" > /dev/null
    echo "$image" ;;
*) echo "usage: $0 linux|windows VERSION OUT_DIR" >&2; exit 1 ;;
esac
