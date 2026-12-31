#!/bin/bash
# Package from a clean Git snapshot, never the developer's active mods or INIs.
set -euo pipefail
repo=$1
out=$PWD/build/releases
mkdir -p "$out"
if [[ -n $(git status --porcelain --untracked-files=normal) ]]; then
    echo 'Commit changes before building a release archive' >&2; exit 1
fi
version=$(<VERSION)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+-rc\.[0-9]+$ ]] || { echo 'Expected an RC version' >&2; exit 1; }
grep -Fqx "## $version — macOS developer preview" CHANGELOG.md || { echo "Missing CHANGELOG.md entry for $version" >&2; exit 1; }
grep -Fq "runtime · v$version" docs/RELEASE.md || { echo 'Refresh the runtime guide version' >&2; exit 1; }
ref=$(git rev-parse HEAD)
work=$(mktemp -d "$out/.pack.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export COPYFILE_DISABLE=1
mkdir "$work/src"
git archive "$ref" | tar -xf - -C "$work/src"
make -C "$work/src" test
make -C "$work/src" macloader-source FYF_SOURCE="$repo"
cd "$work/src"
base="DirtTown-macOS-$version"
runtime="$work/$base-arm64"
sdk="$work/$base-SDK"
mkdir -p "$runtime"/{source-host,macloader/mods/dtm_bridge,mods,licenses,mod_configs}
cp build/dtm-source build/libdtm.dylib tools/steam-options.sh "$runtime/"
cp build/source-host/{LICENSE,IMGUI-LICENSE.txt,libdtmodloader.dylib} "$runtime/source-host/"
cp build/macloader/mods/dtm_bridge/dtm_bridge.dylib "$runtime/macloader/mods/dtm_bridge/"
bash tests/check-runtime.sh "$runtime/macloader/mods/dtm_bridge/dtm_bridge.dylib"
cp config/mod_loader.ini "$runtime/mod_configs/"
for mod in machine_info telemetry rak_modsettings; do
    cp -R "build/mods/$mod" "$runtime/mods/"
done
cp build/mod_configs/rak_modsettings.ini "$runtime/mod_configs/"
cp docs/RELEASE.md "$runtime/README.md"
cp upstream/LICENSE "$runtime/licenses/veilednet.txt"
cp upstream/community/LICENSE "$runtime/licenses/community.txt"
cp src/fyf/LICENSE "$runtime/licenses/follow-your-feet.txt"
mkdir -p "$sdk"/{upstream/community,examples,tools}
cp -R include "$sdk/"
cp upstream/{LICENSE,modloader.h,paper.h,imconfig_game.h} "$sdk/upstream/"
cp upstream/community/{LICENSE,modloader.h,paper.h,imconfig_game.h} "$sdk/upstream/community/"
cp -R examples/machine_info examples/route_preview "$sdk/examples/"
cp tools/build-mod.sh tools/build-windows-examples.cmd "$sdk/tools/"
cp docs/SDK.md "$sdk/README.md"
cp docs/GITHUB_ACTIONS.md .github/workflows/build-mac-mod.yml "$sdk/"
for folder in "$runtime" "$sdk"; do
    cp LICENSE VERSION CHANGELOG.md "$folder/"
    printf '%s\n' "$ref" > "$folder/COMMIT"
done
for image in "$runtime"/dtm-source "$runtime"/libdtm.dylib "$runtime"/source-host/*.dylib "$runtime"/macloader/mods/*/*.dylib "$runtime"/mods/*/*.dylib; do
    codesign --verify --strict "$image"
    xcrun lipo "$image" -verify_arch arm64
done
if strings -a "$runtime/source-host/libdtmodloader.dylib" | grep -E '/cmd.txt|DTMReadStep|DTMSteering' >/dev/null; then
    echo 'Unexpected development service in runtime' >&2; exit 1
fi
# Verify the SDK is self-contained and does not rely on the working tree.
(
    cd "$sdk"
    bash tools/build-mod.sh machine_info examples/machine_info/machine_info.cpp examples/machine_info/mod.toml "$work/test mods"
    DTM_SDK=community bash tools/build-mod.sh route_preview examples/route_preview/preview.cpp examples/route_preview/mod.toml "$work/test mods"
)
cd "$work"
for name in "$base-arm64" "$base-SDK"; do
    zip -qrX "$name.zip" "$name"
    unzip -tq "$name.zip"
    shasum -a 256 "$name.zip" > "$name.zip.sha256"
    mv "$name.zip" "$name.zip.sha256" "$out/"
    printf 'Candidate: %s/%s.zip\n' "$out" "$name"
done
