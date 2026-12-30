#!/usr/bin/env bash
# (to be set up without this, or without a terminal at all: the card image. docs/UPDATES.md)
# From your Mac: copies this folder to the Pi and puts Mini-J in.    ./put-on-pi.sh you@minij.local   (--builder: the maker's own)
set -euo pipefail
cd "$(dirname "$0")"
[ $# -ge 1 ] && [ $# -le 2 ] || { echo "Say which Pi:  ./put-on-pi.sh you@minij.local"; exit 1; }
ssh "$1" 'mkdir -p mini-j'
scp -r Mini-J VERSION.json minij_board.bin *.service install.sh report.py play diagnose headphones updater *.sf000 "$1:mini-j/"
ssh -t "$1" "cd mini-j && chmod +x install.sh Mini-J report.py play diagnose headphones updater/minij-* && ./install.sh ${2:-}"
