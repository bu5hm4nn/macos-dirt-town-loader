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
    -Iinclude -I"$repo/VM/include" -I"$repo/Compiler/include" tests/luau-host.cpp \
    "$dir"/libLuau.{VM,Compiler,Ast,Bytecode,Common}.a -o "$dir/luau-host"
cp tests/check.luau "$dir/"
for sdk in veilednet community; do
    root="$dir/plugin-$sdk"
    DTM_SDK="$sdk" bash tools/build-mod.sh sdk_check tests/luau-plugin.cpp tests/luau-plugin.toml "$root/mods"
    ./build/dtm --game "$dir/luau-host" --root "$root" --windows-manifest sdk_check
    echo "PASS: $sdk MLApi.luau, plugin registration, closure lifetime and sandbox errors"
done
