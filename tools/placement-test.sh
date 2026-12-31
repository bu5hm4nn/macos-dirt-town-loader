#!/bin/bash
# The normal test runtime uses the exact production bridge. Only an explicit
# preview request builds a different binary, under a visibly distinct path.
set -euo pipefail
mode=${1:-orders}
case $mode in
    orders) base="$PWD/build/station-orders";;
    preview) base="$PWD/build/placement-test";;
    *) echo 'Expected orders or preview' >&2; exit 2;;
esac
bridge="$base/macloader/mods/dtm_bridge/dtm_bridge.dylib"
mkdir -p "$base"/{mods,mod_configs,source-host,macloader/mods/dtm_bridge}
cp build/dtm-source build/libdtm.dylib "$base/"
cp build/source-host/libdtmodloader.dylib "$base/source-host/"
cp -R build/mods/telemetry "$base/mods/"
if [[ ! -e "$base/mod_configs/mod_loader.ini" && ! -L "$base/mod_configs/mod_loader.ini" ]]; then
    cp config/mod_loader.ini "$base/mod_configs/"
fi
if [[ $mode == orders ]]; then
    cp build/macloader/mods/dtm_bridge/dtm_bridge.dylib "$bridge.tmp"
    bash tests/check-runtime.sh "$bridge.tmp"
else
    xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -O2 -dynamiclib \
        -Iinclude -Ibuild/veilednet -I"${FYF_REPO:-../follow-your-feet-macloader}/third_party/imgui" -fvisibility=hidden -DDTM_SPAWNER -undefined dynamic_lookup \
        -Wl,-exported_symbol,_ml_mod_start -Wl,-exported_symbol,_ml_mod_switched \
        -Wl,-exported_symbol,_DTMAdapterQuery src/fyf/bridge.cpp build/veilednet/catalog.o -o "$bridge.tmp"
fi
codesign --verify --strict "$bridge.tmp"
lib="$base/source-host/libdtmodloader.dylib"
sh tests/check-host.sh "$lib" "$bridge.tmp" "$(shasum -a 256 < "$lib" | awk '{print $1}')"
mv -f "$bridge.tmp" "$bridge"
"$base/dtm-source" --check --macloader "$lib" --root "$base" --windows-manifest telemetry
