#!/bin/bash
# Mini-J, the four-lane instrument, as an app of its own beside Jumbo-J: its own name, its own library
# (~/Library/Application Support/Mini-J), its own build folder. SF-000's library is never opened by it.
set -euo pipefail
cd "$(dirname "$0")"
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
export GRID_JOBS="${GRID_JOBS:-6}"
if [[ "$(uname)" == Darwin ]] && pgrep -x 'Mini-J' >/dev/null; then
    echo "Quit Mini-J before building it."
    exit 1
fi
SF000_MINI=1 /bin/bash ./build.sh
if [[ "$(uname)" == Darwin ]]; then
    APP="$PWD/build-mini/SF000_artefacts/Release/Mini-J.app"
    "$APP/Contents/MacOS/Mini-J" --minicheck
    REMOTE="$PWD/build-mini/MiniJRemote_artefacts/Release/Mini-J Remote.app"
    [[ -d "$REMOTE" ]] && open -R "$REMOTE"
    open -R "$APP"
    echo "Build and checks complete. Mini-J and Mini-J Remote are selected in Finder."
fi
