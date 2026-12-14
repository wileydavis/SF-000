#!/usr/bin/env bash
# SF-000 — one-line build: ./build.sh        (then: open "build/SF000_artefacts/Release/SF-000.app")
#   ./build.sh test    build, then run the offline audio and timing checks
#   ./build.sh perf    build, then measure the engine's and the screen's load on this machine
set -euo pipefail
cd "$(dirname "$0")"

JUCE_TAG="8.0.4"

if [ "$(uname)" = "Darwin" ] && ! xcode-select -p >/dev/null 2>&1; then
  echo "Xcode command line tools missing: run  xcode-select --install"; exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  if command -v brew >/dev/null 2>&1; then
    echo "Installing CMake via Homebrew..."; brew install cmake
  else
    echo "CMake missing and Homebrew not found. Install Homebrew (https://brew.sh) then re-run."; exit 1
  fi
fi
if [ ! -f JUCE/CMakeLists.txt ]; then
  echo "Cloning JUCE $JUCE_TAG..."
  git clone --depth 1 --branch "$JUCE_TAG" https://github.com/juce-framework/JUCE.git JUCE
fi

# The JUCE that is built is the one named here, with SF-000's patch on it. (Changing JUCE_TAG alone used to change nothing: an
# existing checkout was left as it was. Now a checkout at another tag is moved to this one.)
JUCE_PATCH="$PWD/patches/juce-8.0.4-coreaudio-buffer-length.patch"
JUCE_HAVE="$(git -C JUCE describe --tags --exact-match 2>/dev/null || git -C JUCE rev-parse --short HEAD)"
if [ "$JUCE_HAVE" != "$JUCE_TAG" ]; then
  echo "The JUCE checkout is $JUCE_HAVE, not $JUCE_TAG: fetching $JUCE_TAG..."
  git -C JUCE checkout -q -- .
  git -C JUCE fetch -q --depth 1 origin "refs/tags/$JUCE_TAG:refs/tags/$JUCE_TAG"
  git -C JUCE checkout -q "$JUCE_TAG"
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

if [ "$(uname)" = "Darwin" ]; then
  cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
  JOBS="$(sysctl -n hw.ncpu)"
  APP="build/SF000_artefacts/Release/SF-000.app"
  BIN="$APP/Contents/MacOS/SF-000"
else
  cmake -B build -DCMAKE_BUILD_TYPE=Release
  JOBS="$(nproc)"
  APP="build/SF000_artefacts/Release/SF-000"
  BIN="$APP"
fi
cmake --build build --config Release -j "$JOBS"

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
