#!/bin/bash
# The test launcher redirects all content transactions to a synthetic profile.
set -euo pipefail
export COPYFILE_DISABLE=1
work=$(mktemp -d "$PWD/build/package fixtures.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
mods="$work/mods"; profile="$work/profiles/123"
mkdir -p "$mods" "$profile"/{mods,sites,saves} "$work/input/mods/nested/override/lang"
echo unchanged > "$profile/saves/fixture.save"
fixture=("$PWD/build/fyf-tests/dtm" --root "$work" --game "$PWD/build/fyf-game")
check=("${fixture[@]}" --check --macloader "$PWD/build/fyf-tests/host.dylib" --windows-manifest)
content=("${fixture[@]}" --install-content 123)
refuse() {
    local rc=0
    "$@" >"$work/refusal" 2>&1 || rc=$?
    [[ $rc == 2 ]] || { echo "Expected rejection: $* ($rc)"; exit 1; }
}
cd "$work/input"
printf '[[site_edit]]\nfile="props.toml"\nappend="hello"\n' > mod.toml
zip -q0 "$mods/root.zip" mod.toml
"${check[@]}" root | grep 'edits=1'
for ((i=0;i<200;i++)); do echo 'compressible example'; done > mods/nested/override/lang/example.txt
zip -qr "$mods/bundle.zip" mods
"${check[@]}" nested | grep 'overrides=1'
"${check[@]}" nested | grep 'overrides=1'
mkdir -p "$mods/nested/override"
echo folder > "$mods/nested/override/first"
echo folder > "$mods/nested/override/second"
"${check[@]}" nested | grep 'overrides=2'
mkdir -p sites/quarry
echo 'test site' > sites/quarry/quarry.toml
echo 'companion' > sites/quarry/extra.txt
zip -qr "$mods/site.zip" sites
"${content[@]}" site --check
[[ ! -e "$profile/sites/quarry" ]]
"${content[@]}" site
cmp sites/quarry/extra.txt "$profile/sites/quarry/extra.txt"
"${content[@]}" site | grep 'Unchanged'
echo changed > "$profile/sites/quarry/extra.txt"
refuse "${content[@]}" site
grep -qx changed "$profile/sites/quarry/extra.txt"
wrapper="$mods/vehicles"; machine="$wrapper/official/truck"
mkdir -p "$machine"; echo 'format = 2' > "$machine/mod.toml"
echo example > "$machine/vehicle.toml"
echo 'enabled = false' > "$wrapper/mod.toml"
refuse "${content[@]}" vehicles
echo 'enabled = true' > "$wrapper/mod.toml"
refuse "${check[@]}" vehicles
"${content[@]}" vehicles
echo updated > "$machine/vehicle.toml"
"${content[@]}" vehicles
cmp "$machine/vehicle.toml" "$profile/mods/truck/vehicle.toml"
echo 'format = 1' > "$machine/mod.toml"
refuse "${content[@]}" vehicles
echo 'format = 2' > "$machine/mod.toml"
touch "$machine/workshop.toml"; refuse "${content[@]}" vehicles
mkdir -p "$mods/manual/sites/existing" "$profile/sites/existing"
touch "$mods/manual/sites/existing/existing.toml" "$profile/sites/existing/manual.txt"
refuse "${content[@]}" manual
[[ -f "$profile/sites/existing/manual.txt" ]]
grep -qx unchanged "$profile/saves/fixture.save"
mkdir -p "$work/mod_configs" "$mods/tester/override" "$mods/other/override"
for id in tester other; do
    echo 'game = "different"' > "$mods/$id/mod.toml"
    echo data > "$mods/$id/override/test.toml"
done
ini="$work/mod_configs/mod_loader.ini"
echo 'test mod = tester' > "$ini"
refuse "${check[@]}" tester
echo 'modder mode = true' >> "$ini"
"${check[@]}" tester | grep 'overrides=1'
refuse "${check[@]}" other
echo 'requires = ["missing"]' >> "$mods/tester/mod.toml"
refuse "${check[@]}" tester
echo 'PASS: developer test mod changes only the named manifest game pin'
touch risky.dylib; zip -q "$mods/risky.zip" risky.dylib mod.toml
refuse "${check[@]}" risky
ln -s mod.toml link; zip -qy "$mods/symlink.zip" link mod.toml
refuse "${check[@]}" symlink
mv "$mods/symlink.zip" "$mods/_symlink.zip"
cp "$mods/root.zip" "$mods/corrupt.zip"
printf X | dd of="$mods/corrupt.zip" bs=1 seek=70 conv=notrunc 2>/dev/null
refuse "${check[@]}" corrupt
echo 'PASS: selected ZIP roots, Deflate, stored CRC, folder precedence, site and official staging, user-file preservation'
