#!/bin/bash
# Fetch the pinned zig the game code builder ships with (MIT; its LLVM parts Apache-2.0 with LLVM exception):
#   tools/fetch_zig.sh linux    -> build/zig/          (also the cross compiler for the Windows build)
#   tools/fetch_zig.sh windows  -> build/zig-windows/  (shipped in the Windows package's builder/)
# Each download is checked against its sha256 before use. Safe to re-run.
set -euo pipefail
cd "$(dirname "$0")/.."
DL=build/dl
mkdir -p "$DL"
fetch() {  # url sha256 file
    [ -f "$DL/$3" ] || { curl -fsSL --proto '=https' -o "$DL/$3.part" "$1" && mv "$DL/$3.part" "$DL/$3"; }
    echo "$2  $DL/$3" | sha256sum -c --quiet
}
case "${1:-linux}" in
linux)
    Z=zig-x86_64-linux-0.17.0
    fetch "https://ziglang.org/download/0.17.0/$Z.tar.xz" 1cbe9df9f27e6b78d14ccbca43b6703a404ef79ef1c463de901d7f088d4e2026 "$Z.tar.xz"
    if [ ! -x build/zig/zig ]; then
        rm -rf "$DL/$Z" && tar --no-same-owner -xJf "$DL/$Z.tar.xz" -C "$DL" && rm -rf build/zig && mv "$DL/$Z" build/zig
    fi
    echo "ok: build/zig" ;;
windows)
    Z=zig-x86_64-windows-0.17.0
    fetch "https://ziglang.org/download/0.17.0/$Z.zip" b5663f69581dcf391293fbf16c06cb80d81d806545ce618b4d0bab7f0eb8c428 "$Z.zip"
    if [ ! -f build/zig-windows/zig.exe ]; then
        rm -rf "$DL/$Z" && unzip -q "$DL/$Z.zip" -d "$DL" && rm -rf build/zig-windows && mv "$DL/$Z" build/zig-windows
    fi
    echo "ok: build/zig-windows" ;;
*) echo "usage: $0 linux|windows" >&2; exit 1 ;;
esac
