#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
export GRID_JOBS="${GRID_JOBS:-6}"
if [[ "$(uname)" == Darwin ]] && { pgrep -x 'SF-000' >/dev/null || pgrep -x 'SF-000 Grid' >/dev/null; }; then
    echo "Quit SF-000 and Grid before building and checking R6."
    exit 1
fi
/bin/bash ./build.sh
APP="$PWD/build-grid/SF000_artefacts/Release/SF-000 Grid.app"
if [[ "$(uname)" == Darwin ]]; then
    "$APP/Contents/MacOS/SF-000 Grid" --gridcheck
    open -R "$APP"
    echo "Build and offline Grid check complete. The new app is selected in Finder."
    echo "Grid R6 follows the SF-000 library. No copy needed."
fi
