#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if pgrep -x 'SF-000' >/dev/null || pgrep -x 'SF-000 Grid' >/dev/null; then
    echo "Quit both instruments so nothing changes during the copy."
    exit 1
fi
exec /usr/bin/python3 copy-test-set.py "$@"
