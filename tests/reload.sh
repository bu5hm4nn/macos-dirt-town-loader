#!/bin/bash
set -euo pipefail
export RELOAD_IMAGES="$PWD/build/reload"
mkdir -p "$RELOAD_IMAGES"
work=$(mktemp -d "$PWD/build/hot reload.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
cxx=(xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -Iinclude)
"${cxx[@]}" -Wl,-export_dynamic tests/reload-host.cpp -o "$RELOAD_IMAGES/host"
plugin() {
    local name=$1 id=$2 n=$3; shift 3
    "${cxx[@]}" -dynamiclib -include dtm_windows_entry.hpp -DID=\"$id\" -DBUILD="$n" "$@" tests/reload-plugin.cpp -o "$RELOAD_IMAGES/$name.dylib"
}
plugin one hello 1
plugin two hello 2 -DDTM_COMMUNITY_SDK
plugin three hello 3
plugin reject hello 4
plugin peer peer 5
printf 'extern "C" int other(){return 1;}\n' | "${cxx[@]}" -dynamiclib -x c++ - -o "$RELOAD_IMAGES/missing.dylib"
uuid=$(xcrun dwarfdump --uuid "$RELOAD_IMAGES/host" | awk '{print $2}')
"${cxx[@]}" -dynamiclib -DTEST_UUID=\"$uuid\" tests/reload-adapter.cpp -o "$RELOAD_IMAGES/adapter.dylib"
for mode in default hot-only modder-only both hook lua old-lua; do
    export RELOAD_ROOT="$work/$mode"
    unset RELOAD_ENABLED RELOAD_ADAPTER PIN_HOOK PIN_LUA
    mkdir -p "$RELOAD_ROOT"/{mods/{hello,peer},mod_configs}
    for id in hello peer; do
        image=one; if [[ $id == peer ]]; then image=peer; fi
        cp "$RELOAD_IMAGES/$image.dylib" "$RELOAD_ROOT/mods/$id/$id.dylib"
        awk -v id="$id" '{gsub(/hello.dylib/,id".dylib"); print}' tests/hello/mod.toml > "$RELOAD_ROOT/mods/$id/mod.toml"
    done
    ini="$RELOAD_ROOT/mod_configs/mod_loader.ini"
    case $mode in
        both|hook|lua|old-lua) printf 'modder mode = true\nhot reload = true\n' > "$ini"; export RELOAD_ENABLED=1;;
        hot-only) echo 'hot reload = true' > "$ini";;
        modder-only) echo 'modder mode = true' > "$ini";;
    esac
    case $mode in
        hook|lua|old-lua)
            printf 'extended luau = true\n' >> "$ini"
            export RELOAD_ADAPTER="$RELOAD_IMAGES/adapter.dylib"
            if [[ $mode == hook ]]; then export PIN_HOOK=1; fi
            if [[ $mode == old-lua ]]; then export PIN_LUA=1; fi
            ./build/dtm --root "$RELOAD_ROOT" --game "$RELOAD_IMAGES/host" --adapter "$RELOAD_ADAPTER" hello;;
        *) ./build/dtm --root "$RELOAD_ROOT" --game "$RELOAD_IMAGES/host" hello peer;;
    esac
    log="$RELOAD_ROOT/mods/modloader.log"
    trap 'tail -60 "$log"' ERR
    grep -q '^hello: tick build=1 count=2$' "$log"
    if [[ $mode == hook || $mode == old-lua ]]; then
        grep -q '^hello: Restart to load the new hello' "$log"
        grep -q '^hello: tick build=1 count=3$' "$log"
        [[ $(grep -c 'cleanup build=' "$log") == 0 ]]
    elif [[ $mode == lua ]]; then
        grep -q '^hello: retired Luau functions' "$log"
        [[ $(grep -c 'detach build=' "$log") == 0 ]]
        grep -q '^hello: tick build=2 count=1$' "$log"
    elif [[ $mode == both ]]; then
        [[ $(grep -c '^hello: cleanup build=1$' "$log") == 1 ]]
        grep -q '^hello: attach build=2 greeting=persisted$' "$log"
        awk '/cleanup build=1/{c=NR} /detach build=1/{d=NR} /attach build=2/{a=NR} END{exit !(c && c<d && d<a)}' "$log"
        [[ $(grep -c '^hello: detach build=' "$log") == 3 ]]
        grep -q '^hello: replacement refused: missing MLModInit' "$log"
        grep -q '^hello: tick build=2 count=6$' "$log"
        grep -q '^hello: tick build=3 count=1$' "$log"
        grep -q '^hello: initialization rejected$' "$log"
        [[ $(grep -c '^hello: tick build=1 ' "$log") == 2 ]]
        [[ $(grep -c '^hello: frame build=1$' "$log") == 2 ]]
        [[ $(grep -c '^hello: tick build=3 ' "$log") == 2 ]]
        [[ $(grep -c '^hello: tick build=4 ' "$log") == 0 ]]
        grep -q '^peer: tick build=5 count=12$' "$log"
    else
        grep -q '^hello: tick build=1 count=3$' "$log"
        [[ ! -e "$RELOAD_ROOT/mods/.cache" ]]
    fi
    trap - ERR
    echo "PASS: reload $mode"
done
