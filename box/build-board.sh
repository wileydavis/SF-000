#!/usr/bin/env bash
# Builds the control board's firmware: box/board/build/minij_board.uf2 (the first time, over USB-C) and .bin (what the Pi sends it).
# Needs cmake and arm-none-eabi-gcc (Mac: brew install cmake; brew install --cask gcc-arm-embedded).
set -euo pipefail
cd "$(dirname "$0")"
export PICO_SDK_PATH="${PICO_SDK_PATH:-$PWD/.pico-sdk}"
if [ ! -f "$PICO_SDK_PATH/pico_sdk_init.cmake" ]; then
  git clone --depth 1 -b 2.1.1 https://github.com/raspberrypi/pico-sdk "$PICO_SDK_PATH"
  git -C "$PICO_SDK_PATH" submodule update --init --depth 1 lib/tinyusb
fi
cmake -S board -B board/build -G "Unix Makefiles"
cmake --build board/build -j 4
mkdir -p firmware
cp board/build/minij_board.uf2 board/build/minij_board.bin firmware/
ls -l firmware
