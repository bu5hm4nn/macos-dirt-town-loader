#!/bin/bash
# Single-translation-unit SDK starter. Writes only the named package in OUT.
set -euo pipefail
sdk=$(cd "$(dirname "$0")/.." && pwd -P)
if [[ $# != 4 || ! $1 =~ ^[a-zA-Z0-9][a-zA-Z0-9_-]*$ ]]; then
    echo 'Usage: bash tools/build-mod.sh ID DllMain.cpp mod.toml OUTPUT_MODS_DIR' >&2; exit 2
fi
id=$1; source=$2; manifest=$3; out=$4/$id
[[ -f "$source" && -f "$manifest" && ! -L "$out" ]] || { echo 'Check source, manifest and output paths.' >&2; exit 2; }
mkdir -p "$out"
work=$(mktemp -d "$out/.compile.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
flags=(-arch arm64 -std=c++17 -Wall -Wextra -O2 -dynamiclib -I"$sdk/include" -include dtm_windows_entry.hpp)
case ${DTM_SDK:-veilednet} in
    community) flags+=(-DDTM_COMMUNITY_SDK);;
    veilednet) ;;
    *) echo 'DTM_SDK must be veilednet or community' >&2; exit 2;;
esac
xcrun --sdk macosx clang++ "${flags[@]}" "$source" -o "$work/$id.dylib"
codesign --verify --strict "$work/$id.dylib"
cp "$manifest" "$work/mod.toml"
mv -f "$work/$id.dylib" "$work/mod.toml" "$out/"
printf 'Built %s (copy any required assets separately)\n' "$out"
