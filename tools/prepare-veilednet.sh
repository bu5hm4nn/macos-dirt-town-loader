#!/bin/bash
# Offline by default. Optionally compare the pin with an independent checkout.
set -euo pipefail
cd "$(dirname "$0")/.."
export GIT_NO_REPLACE_OBJECTS=1
rev=$(<upstream/veilednet.rev)
base=upstream/DirtTownModLoader
[[ $rev =~ ^[0-9a-f]{40}$ ]] || exit 2
if [[ $# == 1 ]]; then
    [[ $(git -C "$1" rev-parse HEAD) == "$rev" ]] || { echo 'Wrong veilednet checkout' >&2; exit 1; }
fi
while read -r hash path; do
    [[ $hash =~ ^[0-9a-f]{40}$ && $path != /* && $path != *..* ]] || exit 2
    [[ $(git hash-object --no-filters "$base/$path") == "$hash" ]] || { echo "Modified upstream file: $path" >&2; exit 1; }
    if [[ $# == 1 ]]; then
        [[ $(git -C "$1" rev-parse "$rev:$path") == "$hash" ]] || { echo "Upstream pin mismatch: $path" >&2; exit 1; }
    fi
done < upstream/veilednet.blobs
cmp "$base/sdk/modloader.h" upstream/modloader.h
cmp "$base/LICENSE" upstream/LICENSE
if [[ $# == 1 ]]; then
    for path in sdk/paper.h sdk/imconfig_game.h examples/code_mod/src/hello.cpp examples/code_mod/mod/mod.toml; do
        git -C "$1" show "$rev:$path" | cmp - "upstream/${path##*/}"
    done
fi
# Mixed translation units: select whole portable definitions, without rewriting
# tokens or line-number patches. Fail closed if either boundary moves or repeats.
out=build/veilednet
mkdir -p "$out"
work=$(mktemp -d "$out/.prepare.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
section() {
    LC_ALL=C awk -v begin="$2" -v end="$3" '
        index($0,begin)==1 {starts++; active=1; print "#line " NR " \"" FILENAME "\""}
        index($0,end)==1 {stops++; active=0}
        active {print; lines++}
        END {if (starts!=1 || stops!=1 || active || lines<2) exit 1}
    ' "$base/src/$1" || { echo "Review source boundaries in $1: $2" >&2; exit 1; }
}
{
    section mod_config.cpp 'std::string Trim(' 'const FileDef* Def('
    section mod_config.cpp '// ---- keys' '// ---- the files'
    section mod_config.cpp 'std::string Name(const Hotkey&' 'std::string Get(const char*'
} > "$work/hotkeys.inc"
section kit_spawner.cpp 'const uint64_t kTabType[]' 'int g_tab =' > "$work/spawner-tabs.inc"
{
    section ml_api.cpp 'const char* const kNames[' 'bool g_wanted['
    section ml_api.cpp 'bool g_avail[' 'std::set<HMODULE> g_hookOwners'
    section ml_api.cpp 'Sub g_subs[' '// ---- keys and settings'
    section ml_api.cpp 'int ApiSubscribe(' 'int ApiKeyHeld('
    section ml_api.cpp 'int Copy(' 'int ApiKeyName('
    section ml_api.cpp 'void Frame(' 'int Cards('
    section ml_api.cpp 'bool DropModule(' 'const char* TakeToast('
} > "$work/events.inc"
for f in hotkeys.inc spawner-tabs.inc events.inc; do
    if ! cmp -s "$work/$f" "$out/$f"; then mv "$work/$f" "$out/$f"; fi
done
printf 'Verified veilednet %s (unaltered upstream source)\n' "$rev"
