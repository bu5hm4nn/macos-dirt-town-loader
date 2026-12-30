#!/bin/bash
# Optional standalone test, not a component of the Steam runtime.
set -euo pipefail
repo=$1
pin=658989e5a686c2983fc47bbf28c20a4733aef232
export GIT_NO_REPLACE_OBJECTS=1
if [[ $(git -C "$repo" rev-parse HEAD) != "$pin" || -n $(git -C "$repo" status --porcelain --untracked-files=normal) ]]; then
    echo "Expected a clean Luau 0.751 checkout at $repo ($pin)" >&2
    exit 1
fi
dir="$PWD/build/luau-0.751"
cmake -S "$repo" -B "$dir" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_SYSROOT="$(xcrun --sdk macosx --show-sdk-path)" -DLUAU_BUILD_TESTS=OFF -DLUAU_BUILD_CLI=ON -DLUAU_BUILD_WEB=OFF
cmake --build "$dir" --target Luau.VM Luau.Compiler --parallel 6
xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -Wall -Wextra -Werror -O2 -Wl,-export_dynamic \
    -Iinclude -I"$repo/VM/include" -I"$repo/Compiler/include" tests/luau-host.cpp tests/script-environments.cpp \
    "$dir"/libLuau.{VM,Compiler,Ast,Bytecode,Common}.a -o "$dir/luau-host"
cp tests/check.luau tests/machine-environment.luau "$dir/"
work=$(mktemp -d "$dir/environments.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
for sdk in veilednet community; do
    root="$work/plugin-$sdk"
    DTM_SDK="$sdk" bash tools/build-mod.sh sdk_check tests/luau-plugin.cpp tests/luau-plugin.toml "$root/mods"
    args=(--game "$dir/luau-host" --root "$root" --windows-manifest sdk_check)
    EXPECT_LUAU_OFF=1 ./build/dtm "${args[@]}"
    printf 'extended luau = false\n' > "$root/mod_configs/mod_loader.ini"
    EXPECT_LUAU_OFF=1 ./build/dtm "${args[@]}"
    printf 'extended luau = true\n' > "$root/mod_configs/mod_loader.ini"
    ./build/dtm "${args[@]}"
    for role in step render cab; do grep -q "^luau: format2 $role .* 100 %$" "$root/mods/modloader.log"; done
    echo "PASS: $sdk MLApi.luau, plugin registration, closure lifetime and sandbox errors"
done
