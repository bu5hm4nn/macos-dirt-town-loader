#!/bin/bash
# Build only; never launches the game or changes the default runtime.
set -euo pipefail
repo=$1
base="$PWD/build/luau-test"
extra=(-DDTM_LUAU_PROBE)
help=''
if [[ ${2:-} == water-check || ${2:-} == pour-200 || ${2:-} == water-menu ]]; then
    base="$PWD/build/water-test"
    help='One dry-cell water round trip in Flower Hill slot 2.'
    extra+=(-DDTM_WATER_TRIAL)
    if [[ $2 == water-menu ]]; then
        base="$PWD/build/water-menu"
        help='Toggle water tools on foot in single player. Changes autosave.'
        extra+=(-DDTM_WATER_MENU -I"${FYF_REPO:-../follow-your-feet-macloader}/third_party/imgui")
    elif [[ $2 == pour-200 ]]; then
        base="$PWD/build/pour-200"
        help='Pour 200 litres once at your feet in Flower Hill slot 2. Autosaves.'
        extra+=(-DDTM_POUR_200)
    fi
    xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -Iinclude tests/water-check.cpp -o build/check-water
    ./build/check-water
fi
vm="$PWD/build/luau-0.751"
bridge="$base/macloader/mods/dtm_bridge/dtm_bridge.dylib"
mkdir -p "$base"/{mods,source-host,macloader/mods/dtm_bridge,mod_configs}
# This isolated diagnostic explicitly opts in. Never rewrite a user's INI.
if [[ ! -e "$base/mod_configs/mod_loader.ini" ]]; then
    (set -C; printf 'extended luau = true\n' > "$base/mod_configs/mod_loader.ini")
fi
cp build/dtm-source build/libdtm.dylib "$base/"
cp build/source-host/libdtmodloader.dylib "$base/source-host/"
cp -R build/mods/telemetry "$base/mods/"
mods=(telemetry)
if [[ -z $help ]]; then
    bash tools/build-mod.sh sdk_check tests/luau-plugin.cpp tests/luau-plugin.toml "$base/mods"
    mods+=(sdk_check)
fi
if [[ -n ${help:-} ]]; then
    printf '\n[[setting]]\nname = "water check"\ndefault = "Ctrl+Shift+Y"\nhelp = "%s"\n' "$help" >> "$base/mods/telemetry/mod.toml"
fi
cp "$repo/LICENSE.txt" "$base/LUAU-LICENSE.txt"
xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -O2 -dynamiclib \
    -Iinclude -Itests -I"$repo/VM/include" -I"$repo/Compiler/include" -fvisibility=hidden \
    "${extra[@]}" -undefined dynamic_lookup -Wl,-exported_symbol,_ml_mod_start \
    -Wl,-exported_symbol,_ml_mod_switched -Wl,-exported_symbol,_DTMAdapterQuery \
    src/fyf/bridge.cpp "$vm"/libLuau.{VM,Compiler,Ast,Bytecode,Common}.a -o "$bridge.tmp"
mv "$bridge.tmp" "$bridge"
codesign --verify --strict "$bridge"
lib="$base/source-host/libdtmodloader.dylib"
sh tests/check-host.sh "$lib" "$bridge" "$(shasum -a 256 < "$lib" | awk '{print $1}')"
"$base/dtm-source" --check --macloader "$lib" --root "$base" --windows-manifest "${mods[@]}"
