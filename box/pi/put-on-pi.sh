#!/usr/bin/env bash
# From your Mac: copies this folder to the Pi and puts Mini-J in.    ./put-on-pi.sh you@minij.local
set -euo pipefail
cd "$(dirname "$0")"
[ $# = 1 ] || { echo "Say which Pi:  ./put-on-pi.sh you@minij.local"; exit 1; }
ssh "$1" 'mkdir -p mini-j'
scp Mini-J minij_board.bin minij.service install.sh report.py play diagnose headphones *.sf000 "$1:mini-j/"
ssh -t "$1" 'cd mini-j && chmod +x install.sh Mini-J report.py play diagnose headphones && ./install.sh'
