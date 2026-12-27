#!/bin/bash
# Print, never apply, Steam launch options for a source build or release ZIP.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd -P)
if [[ -x "$here/dtm-source" ]]; then root=$here; else root=$(cd "$here/../build" && pwd -P); fi
case "$root" in *[\"\$\`%]*|*$'\n'*|*\\*) echo 'Move the loader to a simple folder name without shell metacharacters.' >&2; exit 2;; esac
if [[ $# == 0 ]]; then set -- machine_info rak_modsettings; fi
for mod in "$@"; do
    [[ $mod =~ ^[a-zA-Z0-9][a-zA-Z0-9_-]*$ ]] || { echo "Invalid mod ID: $mod" >&2; exit 2; }
done
host="$root/source-host/libdtmodloader.dylib"
"$root/dtm-source" --check --macloader "$host" --root "$root" --windows-manifest "$@" >&2
printf '"%s/dtm-source" --macloader "%s" --root "%s" --windows-manifest' "$root" "$host" "$root"
printf ' %s' "$@"
printf ' --steam-command %%command%%\n'
