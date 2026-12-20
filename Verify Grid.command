#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if pgrep -x 'SF-000' >/dev/null || pgrep -x 'SF-000 Grid' >/dev/null; then
    echo "Quit both instruments before running the offline checks."
    exit 1
fi
BIN="$PWD/build-grid/SF000_artefacts/Release/SF-000 Grid.app/Contents/MacOS/SF-000 Grid"
if [[ ! -x "$BIN" ]]; then
    echo "Run Build Grid.command first."
    exit 1
fi
/usr/bin/python3 tests/test-grid-copy.py
"$BIN" --gridcheck
"$BIN" --cfgcheck
"$BIN" --miditest
for section in rig banks motion ties; do
    SF000_UI_ONLY="$section" "$BIN" --uitest
done
for section in t q 1 3 9 k h s x c m f j u N X E; do
    SF000_TEST_NEW="$section" "$BIN" --test
done
/usr/bin/python3 tests/check-grid-render.py
/usr/bin/python3 tests/check-forge-attack.py
echo "Offline checks completed. Rehearse on real equipment before using it live."
