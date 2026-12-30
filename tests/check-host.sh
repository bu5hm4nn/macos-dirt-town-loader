#!/bin/sh
# Static verification only; never execute the file being inspected.
set -eu
host=$1
bridge=$2
if [ ! -f "$host" ]; then
    echo 'Pass HOST_DYLIB=/path/to/libdtmodloader.dylib from Follow Your Feet v0.13.0' >&2
    exit 2
fi
# The source-build recipe supplies its newly computed digest before compiling
# the paired launcher. Standalone checks default to the upstream release pin.
expected=${3:-33cf5ce776303909814a59c6a9c4202a6c1be3f36f5c4e99e994daa58a0337ed}
actual=$(shasum -a 256 < "$host" | awk '{print $1}')
if [ "$actual" != "$expected" ]; then
    echo 'Host library does not match the expected digest' >&2
    exit 1
fi
imports=$(xcrun nm -u "$bridge" | awk '$NF ~ /^(_ml_|__ZN5ImGui|__ZN10ImDrawList|_GImGui$)/ {print $NF}')
exports=$(xcrun nm -gU "$host" | awk '{print $NF}')
test -n "$imports"
count=0
for symbol in $imports; do
    if ! printf '%s\n' "$exports" | grep -Fxq "$symbol"; then
        echo "Missing host symbol: $symbol" >&2
        exit 1
    fi
    count=$((count+1))
done
printf 'PASS: v0.13.0 host digest and %d required host exports (static check only)\n' "$count"
