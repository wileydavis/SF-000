#!/usr/bin/env bash
# SF-000 Grid — one-line build: ./build.sh        (then: open "build-grid/SF000_artefacts/Release/SF-000 Grid.app")
#   ./build.sh test    build, then run the offline audio and timing checks
#   ./build.sh perf    build, then measure the engine's and the screen's load on this machine
set -euo pipefail
cd "$(dirname "$0")"

JUCE_TAG="8.0.4"

if [ "$(uname)" = "Darwin" ] && ! xcode-select -p >/dev/null 2>&1; then
  echo "Xcode command line tools missing: run  xcode-select --install"; exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  echo "This build needs CMake 3.22 or later. With Homebrew, run brew install cmake. Then run the build again."
  exit 1
fi
if [ ! -f JUCE/CMakeLists.txt ]; then
  echo "Cloning JUCE $JUCE_TAG..."
  git clone --depth 1 --branch "$JUCE_TAG" https://github.com/juce-framework/JUCE.git JUCE
fi

# Refuse a different JUCE checkout. Never replace or reset an existing dependency.
JUCE_PATCH="$PWD/patches/juce-8.0.4-coreaudio-buffer-length.patch"
JUCE_HAVE="$(git -C JUCE describe --tags --exact-match 2>/dev/null || git -C JUCE rev-parse --short HEAD)"
if [ "$JUCE_HAVE" != "$JUCE_TAG" ]; then
  echo "Use a fresh Grid Studio source folder. The JUCE checkout in this folder differs from $JUCE_TAG."
  exit 1
fi
# upstream f6df3e3 (and ff99341 before it), "CoreAudio: Respect buffer size passed to audio callback": 8.0.4 took every native
# callback to be as long as the reported buffer and copied that many frames whatever it was handed. In JUCE from 8.0.9.
if git -C JUCE apply --reverse --check "$JUCE_PATCH" >/dev/null 2>&1; then
  :
elif git -C JUCE apply --check "$JUCE_PATCH" >/dev/null 2>&1; then
  git -C JUCE apply "$JUCE_PATCH"
  echo "JUCE $JUCE_TAG: the CoreAudio buffer-length fix applied (patches/)."
else
  echo "JUCE $JUCE_TAG: the CoreAudio buffer-length fix in patches/ does not apply to this checkout, and is not already on it."
  echo "Move the JUCE folder away and run ./build.sh again: it clones a clean $JUCE_TAG and patches it."
  exit 1
fi
echo "JUCE: $(git -C JUCE describe --tags --always) ($(git -C JUCE rev-parse --short HEAD)), CoreAudio fix f6df3e3: $(grep -c sf000CoreAudioFix JUCE/modules/juce_audio_devices/native/juce_CoreAudio_mac.cpp) mark(s) in the file that is compiled"

# SF000_MINI=1 builds Mini-J instead (Build Mini-J.command), in a folder of its own: the same source, the other instrument.
if [ -n "${SF000_MINI:-}" ]; then DIR="build-mini"; NAME="Mini-J"; MINI="ON"; else DIR="build-grid"; NAME="SF-000 Grid"; MINI="OFF"; fi
if [ "$(uname)" = "Darwin" ]; then
  cmake -B "$DIR" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 -DSF000_MINI="$MINI"
  JOBS="$(sysctl -n hw.ncpu)"
  APP="$DIR/SF000_artefacts/Release/$NAME.app"
  BIN="$APP/Contents/MacOS/$NAME"
else
  cmake -B "$DIR" -DCMAKE_BUILD_TYPE=Release -DSF000_MINI="$MINI"
  JOBS="$(nproc)"
  APP="$DIR/SF000_artefacts/Release/$NAME"
  BIN="$APP"
fi
cmake --build "$DIR" --config Release -j "${GRID_JOBS:-$JOBS}"

if [ "$(uname)" = "Darwin" ]; then
  # macOS keeps its own picture of an app's icon and looks again only when the app itself looks
  # changed: a new Icon.icns inside it does not count. So the app is touched and LaunchServices told.
  # (If the Dock still shows the old one:  killall Dock Finder )
  touch "$APP"
  LSREG="/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"
  if [ -x "$LSREG" ]; then "$LSREG" -f "$APP" >/dev/null 2>&1 || true; fi
fi

echo
echo "Built: $APP"
if [ "${1:-}" = "test" ]; then
  "$BIN" --test
elif [ "${1:-}" = "perf" ]; then
  "$BIN" --perf
elif [ "$(uname)" = "Darwin" ]; then
  echo "Run:   open \"$APP\""
fi
