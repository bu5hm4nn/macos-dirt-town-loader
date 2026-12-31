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
    LC_ALL=C awk -v begin="$2" -v end="$3" -v original="$base/src/$1" '
        index($0,begin)==1 {starts++; active=1; print "#line " NR " \"" original "\""}
        index($0,end)==1 {stops++; active=0}
        active {print; lines++}
        END {if (starts!=1 || stops!=1 || active || lines<2) exit 1}
    ' "${4:-$base/src/$1}" || { echo "Review source boundaries in $1: $2" >&2; exit 1; }
}
patch -s -F 0 -o "$work/mod_dirs.cpp" "$base/src/mod_dirs.cpp" < platform/macos/patches/packages.patch
section mod_dirs.cpp 'bool Ends(' 'fs::path ZipPath(' "$work/mod_dirs.cpp" > "$work/packages.inc"
patch -s -F 0 -o "$work/manifest.cpp" "$base/src/manifest.cpp" < platform/macos/patches/manifest.patch
{
    section manifest.cpp 'std::string Lower(' 'bool ReadAll('
    section manifest.cpp 'struct TVal {' '// ================================================================== data.pack' "$work/manifest.cpp"
    section manifest.cpp 'bool Skipped(' 'const SpawnerReplacement* FindSpawnerReplacement(' "$work/manifest.cpp"
} > "$work/manifest.inc"
section manifest.cpp 'struct Edit {' 'std::map<fs::path, TDoc> manifests;' > "$work/edit.inc"
section manifest.cpp '        int ne = 0;' '        // machines from [[catalog]]' > "$work/read-edits.inc"
section manifest.cpp '    for (auto& e : edits) {' '    for (auto& rel : order) {' > "$work/apply-edits.inc"
section manifest.cpp '            std::vector<cfg::Setting> st;' '            if (!st.empty()) cfg::Declare(' > "$work/declare-settings.inc"
{
    section mod_config.cpp 'std::string Trim(' 'const FileDef* Def('
    section mod_config.cpp '// ---- keys' '// ---- the files'
    section mod_config.cpp 'bool Held(const Hotkey&' 'std::string Get(const char*'
} > "$work/hotkeys.inc"
# Select a single top-level definition through its unindented closing brace.
definition() {
    LC_ALL=C awk -v begin="$2" -v original="$base/src/$1" '
        index($0,begin)==1 {starts++; active=1; print "#line " NR " \"" original "\""}
        active {print; if ($0=="}") {stops++; active=0}}
        END {if (starts!=1 || stops!=1 || active) exit 1}
    ' "${3:-$base/src/$1}" || { echo "Review function boundary in $1: $2" >&2; exit 1; }
}
patch -s -F 0 -o "$work/mod_config.cpp" "$base/src/mod_config.cpp" < platform/macos/patches/settings.patch
{
    section mod_config.cpp 'struct Entry {' 'LogFn Log ='
    section mod_config.cpp 'const FileDef* Def(' '// ---- keys'
    section mod_config.cpp 'struct Cache {' '// a key' "$work/mod_config.cpp"
    definition mod_config.cpp 'bool AnyKey('
    definition mod_config.cpp 'void Declare('
    definition mod_config.cpp 'Hotkey Key('
    definition mod_config.cpp 'std::string Get('
    definition mod_config.cpp 'void ReadOptions(' "$work/mod_config.cpp"
} > "$work/settings.inc"
section kit_spawner.cpp 'const uint64_t kTabType[]' 'int g_tab =' > "$work/spawner-tabs.inc"
patch -s -F 0 -o "$work/kit_spawner.cpp" "$base/src/kit_spawner.cpp" < platform/macos/patches/spawner.patch
{
    section kit_spawner.cpp 'ImFont *fBlack,' 'int g_tab ='
    definition kit_spawner.cpp 'bool FoldBar('
    definition kit_spawner.cpp 'void Style('
} > "$work/spawner-style.inc"
definition kit_spawner.cpp 'void Sheet(' "$work/kit_spawner.cpp" > "$work/spawner-sheet.inc"
{
    section ml_api.cpp 'const char* const kNames[' 'bool g_wanted['
    section ml_api.cpp 'bool g_avail[' 'std::set<HMODULE> g_hookOwners'
    section ml_api.cpp 'Sub g_subs[' '// ---- keys and settings'
    section ml_api.cpp 'int ApiSubscribe(' 'int ApiKeyHeld('
    section ml_api.cpp 'int Copy(' 'int ApiKeyName('
    section ml_api.cpp 'void Frame(' 'int Cards('
    section ml_api.cpp 'bool DropModule(' 'const char* TakeToast('
} > "$work/events.inc"
for f in packages.inc edit.inc read-edits.inc apply-edits.inc hotkeys.inc settings.inc spawner-tabs.inc spawner-style.inc spawner-sheet.inc events.inc manifest.inc declare-settings.inc; do
    if ! cmp -s "$work/$f" "$out/$f"; then mv "$work/$f" "$out/$f"; fi
done
printf 'Verified veilednet %s (unaltered upstream source)\n' "$rev"
