#!/usr/bin/env bash
# The C and C++ libraries a Windows .dll is linked with, made by zig and kept in OUT_DIR with their order in libs.txt. The Windows package
# carries them, so the player's PC need not make them, and the compiler and linker run without zig's cache, which Wine and Proton lack
# a file lock for.   tools/make_winlibs.sh OUT_DIR
set -euo pipefail
zig="$(cd "$(dirname "$0")/.." && pwd)/build/zig/zig"; mkdir -p "$1"; out="$(cd "$1" && pwd)"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT; cd "$tmp"
export ZIG_LOCAL_CACHE_DIR="$tmp/cache" ZIG_GLOBAL_CACHE_DIR="$tmp/cache"
printf '#include <vector>\nextern "C" __declspec(dllexport) int f() { return (int)std::vector<int>(3).size(); }\n' > part.cpp
ZIG_VERBOSE_LINK=1 "$zig" c++ -target x86_64-windows-gnu -mcpu=x86_64_v3 -O2 -shared -s -o part.dll part.cpp 2> link.txt
rm -f "$out"/*
grep -a '^lld-link .*-DLL' link.txt | tail -1 | tr ' ' '\n' | grep -E '\.(lib|obj)$' | grep -vE '/part\.obj$|IMPLIB' | while read -r f; do cp "$f" "$out/"; basename "$f"; done > "$out/libs.txt"
grep -q '^dllcrt2.obj$' "$out/libs.txt" && grep -q '^c++.lib$' "$out/libs.txt" || { echo "zig's linker call looks different now:" >&2; cat link.txt >&2; exit 1; }
