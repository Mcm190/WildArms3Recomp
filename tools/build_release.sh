#!/usr/bin/env bash
# Builds a release package from this folder's sources, as GitHub does:
#   tools/build_release.sh linux|windows VERSION OUT_DIR
# With --container (needs podman) it does so in a clean Ubuntu 24.04, from the last commit, so the AppImage also runs on systems older
# than this one.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$1" = --container ]; then
  shift; platform="$1"; mkdir -p "$3" build/dl; out="$(cd "$3" && pwd)"; work="$PWD/build/container-$platform"
  # the last commit; what an earlier run built stays (delete the folder with "podman unshare rm -rf" to start from nothing)
  if [ -d "$work/.git" ]; then git -C "$work" fetch -q --depth 1 origin HEAD && git -C "$work" reset -q --hard FETCH_HEAD; else git clone -q --depth 1 "file://$PWD" "$work"; fi
  exec podman run --rm --security-opt label=disable -v "$work:/src" -v "$PWD/build/dl:/src/build/dl" -v "$out:/out" -w /src docker.io/library/ubuntu:24.04 \
    bash -c "export DEBIAN_FRONTEND=noninteractive; tools/ubuntu_packages.sh $platform > /src/packages.log 2>&1 && git config --global --add safe.directory /src && tools/build_release.sh $platform $2 /out"
fi
platform="$1"; version="$2"; out="$3"; base="$(cat VERSION)"; dl=build/dl; mkdir -p "$dl"
[[ "$version" == "$base"* ]] || { echo "VERSION says $base, not $version" >&2; exit 1; }
export WA3_VERSION_SUFFIX="${version#"$base"}"
fetch() {  # file url sha256
  [ -f "$dl/$1" ] || { curl -fsSL --proto '=https' -o "$dl/$1.part" "$2" && mv "$dl/$1.part" "$dl/$1"; }
  echo "$3  $dl/$1" | sha256sum -c --quiet
}
if [ "$platform" = linux ]; then
  fetch appimagetool https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
  fetch runtime-x86_64 https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
  chmod +x "$dl/appimagetool"
  export APPIMAGE_EXTRACT_AND_RUN=1 APPIMAGETOOL="$PWD/$dl/appimagetool" APPIMAGE_RUNTIME="$PWD/$dl/runtime-x86_64"
  tools/fetch_sdl2.sh
  [ -f engine/third_party/wgpu-native/lib/libwgpu_native.a ] || engine/scripts/fetch_wgpu.sh
else
  sh engine/scripts/fetch_win_cross.sh
fi
tools/build_launcher.sh "$platform"
tools/package.sh "$platform" "$version" "$out"
rm -rf "$out/stage-$platform"
