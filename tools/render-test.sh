#!/bin/bash
# Prepare a disposable runtime. Do not modify the packaged bridge or Steam.
set -euo pipefail
base="$PWD/build/render-test"
bridge="$base/macloader/mods/dtm_bridge/dtm_bridge.dylib"
mkdir -p "$base"/{mods/render_check,source-host,macloader/mods/dtm_bridge}
cp build/dtm-source build/libdtm.dylib "$base/"
cp build/source-host/libdtmodloader.dylib "$base/source-host/"
cp -R build/mods/telemetry "$base/mods/"
flags=(-arch arm64 -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude)
cp build/macloader/mods/dtm_bridge/dtm_bridge.dylib "$bridge"
xcrun --sdk macosx clang++ "${flags[@]}" -dynamiclib tests/render-live.cpp -o "$base/mods/render_check/render_check.dylib"
cp tests/render-live.toml "$base/mods/render_check/mod.toml"
lib="$base/source-host/libdtmodloader.dylib"
sh tests/check-host.sh "$lib" "$bridge" "$(shasum -a 256 < "$lib" | awk '{print $1}')"
"$base/dtm-source" --check --macloader "$lib" --root "$base" --windows-manifest telemetry render_check
