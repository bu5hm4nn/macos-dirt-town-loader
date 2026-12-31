#!/bin/bash
# Build the pinned source host and two ImGui plugins. No downloads or game writes.
set -euo pipefail
repo=$1
revision=cef1545088307da676145b22593a00eaa743406b
export GIT_NO_REPLACE_OBJECTS=1
if [[ $(git -C "$repo" rev-parse --verify HEAD) != "$revision" ]]; then
    echo "Expected Follow Your Feet v0.13.0 ($revision) in $repo" >&2
    exit 1
fi
project=$PWD
mkdir -p build/source-host build/mods build/mod_configs
if [[ ! -e build/mod_configs/mod_loader.ini && ! -L build/mod_configs/mod_loader.ini ]]; then
    cp config/mod_loader.ini build/mod_configs/
fi
work=$(mktemp -d "$PWD/build/source-host/.compile.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
git -C "$repo" archive "$revision" src include third_party/imgui LICENSE | tar -xf - -C "$work"
(
    cd "$work"
    mkdir obj
    cxx=(xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -O2 -Wall -Wextra -Ithird_party/imgui -I"$project/include")
    for f in third_party/imgui/*.cpp; do
        "${cxx[@]}" -DNDEBUG -c "$f" -o "obj/${f##*/}.o"
    done
    # Exclude the development command watcher. Satisfy its two call sites with no-ops.
    printf '%s\n' '#include "loader.h"' 'void ml_devcmd_init(const char* root) { (void)root; }' \
        'void ml_devcmd_tick(uintptr_t site) { (void)site; }' > src/no_devcmd.c
    for f in src/*.c; do
        [[ $f != src/devcmd.c ]] || continue
        flags=(-arch arm64 -O2 -Wall -Wextra)
        # Only the bootstrap call uses the selection adapter. The upstream
        # builder and native code-mod discovery retain their own entry points.
        if [[ $f == src/loader.c ]]; then flags+=(-Dml_build_pack=dtm_build_pack); fi
        xcrun --sdk macosx clang "${flags[@]}" -c "$f" -o "obj/${f##*/}.o"
    done
    for f in src/*.cpp; do
        "${cxx[@]}" -DNDEBUG -fvisibility=hidden -c "$f" -o "obj/${f##*/}.o"
    done
    "${cxx[@]}" -c "$project/src/fyf/font_catalog.cpp" -o obj/font_catalog.o
    "${cxx[@]}" -I"$project/build/veilednet" -fobjc-arc -fvisibility=hidden -c "$project/src/fyf/overrides.mm" -o obj/overrides.o
    "${cxx[@]}" -dynamiclib -o libdtmodloader.dylib obj/*.o -lobjc -lz \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics -framework ImageIO
    codesign --force --sign - libdtmodloader.dylib
    codesign --verify --strict libdtmodloader.dylib

    # Use the same ImGui revision as the host. Export only the plugin entry.
    plugins=(-dynamiclib -Wl,-exported_symbol,_MLModInit)
    "${cxx[@]}" "${plugins[@]}" -include dtm_windows_entry.hpp \
        "$project/examples/telemetry/telemetry.cpp" obj/imgui*.o -o telemetry.dylib
    "${cxx[@]}" -Wl,-export_dynamic "$project/tests/telemetry.cpp" obj/font_catalog.o obj/imgui*.o -o test-telemetry
    ./test-telemetry "$work/telemetry.dylib"
    "${cxx[@]}" -Wl,-export_dynamic -DDTM_TEST_PANEL -DDTM_STATION_ORDERS -I"$project/build/veilednet" "$project/tests/placement.cpp" "$project/build/veilednet/catalog.o" obj/imgui*.o -o test-placement
    mkdir -p build
    ./test-placement

    rak="$project/upstream/mod-settings"
    dest="$work/Mod Settings test/mods/rak_modsettings"
    mkdir -p "$dest"
    cp "$rak/mod/mod.toml" "$dest/"
    cp "$rak/LICENSE" "$dest/LICENSE"
    cp "$rak/third_party/veil-sdk/LICENSE" "$dest/VEIL-SDK-LICENSE"
    cp third_party/imgui/LICENSE.txt "$dest/IMGUI-LICENSE.txt"
    "${cxx[@]}" -Wl,-export_dynamic "$project/tests/mod-settings.cpp" obj/imgui*.o -o test-mod-settings
    for sdk in community veilednet; do
        extra=(-std=c++20)
        if [[ $sdk == community ]]; then extra+=(-DDTM_COMMUNITY_SDK); fi
        "${cxx[@]}" "${extra[@]}" "${plugins[@]}" -include "$project/compat/mod-settings/frame.hpp" \
            -I"$project/compat/mod-settings" -I"$rak/third_party/veil-sdk" \
            "$rak/src/rak_modsettings.cpp" obj/imgui*.o -o "$dest/rak_modsettings.dylib"
        ./test-mod-settings "$dest/rak_modsettings.dylib" "$work/Mod Settings test"
    done
)
lib="$work/libdtmodloader.dylib"
digest=$(shasum -a 256 < "$lib" | awk '{print $1}')
# Compile the production bridge against the very same archived ImGui headers
# as the host. Include both veilednet render dispatch and the complete station UI.
bridge=build/macloader/mods/dtm_bridge/dtm_bridge.dylib
mkdir -p "$(dirname "$bridge")"
xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -O2 -dynamiclib \
    -Iinclude -Ibuild/veilednet -I"$work/third_party/imgui" -fvisibility=hidden -undefined dynamic_lookup \
    -DDTM_RENDER_BINDINGS -DDTM_SPAWNER -DDTM_STATION_ORDERS \
    -Wl,-exported_symbol,_ml_mod_start -Wl,-exported_symbol,_ml_mod_switched -Wl,-exported_symbol,_DTMAdapterQuery \
    src/fyf/bridge.cpp build/veilednet/{catalog,kit_light,render}.o -o "$work/dtm_bridge.dylib"
codesign --verify --strict "$work/dtm_bridge.dylib"
sh tests/check-host.sh "$lib" "$work/dtm_bridge.dylib" "$digest"
bash tests/check-runtime.sh "$work/dtm_bridge.dylib"
printf 'enum SourceHost { static let sha256 = "%s" }\n' "$digest" > "$work/SourceHost.swift"
cp src/Launch.swift "$work/main.swift"
xcrun --sdk macosx swiftc -target arm64-apple-macosx13.0 -O -D DTM_SOURCE_HOST \
    "$work/main.swift" "$work/SourceHost.swift" -import-objc-header platform/macos/manifest.h \
    build/veilednet/{manifest,packages,settings,keys}.o -lc++ -lz -o "$work/dtm-source"
cp "$work/LICENSE" build/source-host/LICENSE
cp "$work/third_party/imgui/LICENSE.txt" build/source-host/IMGUI-LICENSE.txt
mkdir -p build/mods/{telemetry,rak_modsettings}
cp "$work/Mod Settings test/mods/rak_modsettings/"* build/mods/rak_modsettings/
cp examples/telemetry/mod.toml build/mods/telemetry/
cp "$work/third_party/imgui/LICENSE.txt" build/mods/telemetry/IMGUI-LICENSE.txt
mv -f "$work/telemetry.dylib" build/mods/telemetry/telemetry.dylib
mv -f "$work/dtm_bridge.dylib" "$bridge"
mv -f "$lib" build/source-host/libdtmodloader.dylib
mv -f "$work/dtm-source" build/dtm-source
if [[ ! -e build/mod_configs/rak_modsettings.ini && ! -L build/mod_configs/rak_modsettings.ini ]]; then
    printf 'open settings = Ctrl+Shift+O\n' > build/mod_configs/rak_modsettings.ini
fi
printf 'Follow Your Feet %s\nSHA-256 %s\n' "$revision" "$digest"
