#!/bin/bash
# Reject a minimal or preview-only bridge in a source build or release archive.
set -euo pipefail
bridge=$1
strings=$(strings -a "$bridge")
for marker in 'DTM: integrated F10 + render runtime' 'Confirm order' 'Confirm return' 'DTM: placement submitted' 'DTM: render service registration' 'DTM: draw_item service registration'; do
    if ! grep -Fq "$marker" <<<"$strings"; then
        echo "Missing runtime component: $marker" >&2
        exit 1
    fi
done
if grep -Fq 'DTM: F10 preview;' <<<"$strings"; then
    echo 'Refusing to package a preview bridge' >&2; exit 1
fi
printf 'PASS: integrated runtime contains orders, returns, placement and native render services\n'
