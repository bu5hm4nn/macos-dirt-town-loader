#!/bin/bash
# Build a separate, manually activated single-player placement diagnostic.
set -euo pipefail
base="$PWD/build/placement-test"
flags=(-DDTM_PLACEMENT_TEST)
if [[ ${1:-} == orders ]]; then
    base="$PWD/build/station-orders"
    flags+=(-DDTM_STATION_ORDERS)
fi
bridge="$base/macloader/mods/dtm_bridge/dtm_bridge.dylib"
mkdir -p "$base"/{mods,source-host,macloader/mods/dtm_bridge}
cp build/dtm-source build/libdtm.dylib "$base/"
cp build/source-host/libdtmodloader.dylib "$base/source-host/"
cp -R build/mods/telemetry "$base/mods/"
xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -O2 -dynamiclib \
    -Iinclude -Ibuild/veilednet -I"${FYF_REPO:-../follow-your-feet-macloader}/third_party/imgui" -fvisibility=hidden "${flags[@]}" -undefined dynamic_lookup \
    -Wl,-exported_symbol,_ml_mod_start -Wl,-exported_symbol,_ml_mod_switched \
    -Wl,-exported_symbol,_DTMAdapterQuery src/fyf/bridge.cpp build/veilednet/catalog.o -o "$bridge.tmp"
mv "$bridge.tmp" "$bridge"
codesign --verify --strict "$bridge"
lib="$base/source-host/libdtmodloader.dylib"
sh tests/check-host.sh "$lib" "$bridge" "$(shasum -a 256 < "$lib" | awk '{print $1}')"
"$base/dtm-source" --check --macloader "$lib" --root "$base" --windows-manifest telemetry
