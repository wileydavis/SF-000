#!/usr/bin/env bash
# Makes a Raspberry Pi 5 (Raspberry Pi OS Lite, 64-bit, Trixie) into a Mini-J: run on the Pi, in the folder this file is in.
#   ./install.sh          put it in, and start it with the Pi from now on      ./install.sh off    stop it starting by itself
#   ./install.sh --builder    the same, for the maker's own units: they take test builds, by themselves
#   (./install.sh --image     as root, inside a card image that is being made: box/pi/make-image.sh)
set -euo pipefail
cd "$(dirname "$0")"
if [ "${1:-}" = "off" ]; then sudo systemctl disable --now minij; echo "Mini-J no longer starts with the Pi."; exit 0; fi
IMAGE=0; BUILDER=0; for a in "$@"; do case "$a" in --image) IMAGE=1;; --builder) BUILDER=1;; *) echo "Not known: $a"; exit 1;; esac; done
[ "$(uname -m)" = "aarch64" ] || { echo "This needs the 64-bit Raspberry Pi OS."; exit 1; }
for f in Mini-J VERSION.json minij_board.bin minij.service minij-net.service minij-update.service play diagnose headphones updater/minij-update updater/minij-net updater/sources.json; do [ -f "$f" ] || { echo "$f is missing from this folder."; exit 1; }; done
WHO="$(id -un)"; if [ "$IMAGE" = 1 ]; then WHO=minij; HOME=/home/minij; fi
[ "$WHO" != "root" ] || { echo "Run it as your own user, not as root: it asks for what it needs."; exit 1; }

echo "1/4  What it needs from the system"
sudo apt-get update -qq
sudo apt-get install -y -qq --no-install-recommends libasound2t64 libfreetype6 libfontconfig1 libgl1 python3 openssl network-manager dnsmasq-base wpasupplicant iw rfkill avahi-daemon libnss-mdns
if ldd ./Mini-J | grep -E "not found"; then echo "This Raspberry Pi OS is too old for this build: use the current one (Trixie, 64-bit)."; exit 1; fi

# Bluetooth headphones: the system's own, and what lets a program play to them. (Without it everything else still works.)
if sudo apt-get install -y -qq --no-install-recommends bluez bluez-alsa-utils alsa-utils rfkill; then
  sudo usermod -aG audio "$WHO"; if getent group bluetooth >/dev/null; then sudo usermod -aG bluetooth "$WHO"; fi
  sudo systemctl disable --now bluealsa-aplay >/dev/null 2>&1 || true      # (it would play what a phone sends to the Pi)
  # (sound out only, and less of it a second than usual: a third less to get across on an aerial the Wi-Fi uses too)
  sudo mkdir -p /etc/systemd/system/bluealsa.service.d
  printf '[Service]\nExecStart=\nExecStart=/usr/bin/bluealsa -S -p a2dp-source --sbc-quality=medium\n' | sudo tee /etc/systemd/system/bluealsa.service.d/minij.conf >/dev/null
  sudo systemctl daemon-reload
  sudo systemctl enable --now bluetooth bluealsa >/dev/null 2>&1 || true
  sudo systemctl restart bluealsa || { sudo rm -f /etc/systemd/system/bluealsa.service.d/minij.conf; sudo systemctl daemon-reload; sudo systemctl restart bluealsa || true; }
  sudo rfkill unblock bluetooth || true
else echo "     (Bluetooth could not be put in: no headphones that way, everything else is as it should be)"; fi

echo "2/4  The program"
sudo systemctl stop minij 2>/dev/null || true
sudo systemctl stop minij-update 2>/dev/null || true
O=/opt/mini-j; B="$(python3 -c 'import json; print(int(json.load(open("VERSION.json"))["build"]))')"
HAD="$(readlink $O/current 2>/dev/null || true)"; HAD="${HAD##*/}"
sudo install -d $O/versions $O/updater $O/board /etc/mini-j /var/lib/mini-j/update
sudo rm -rf $O/versions/.put; sudo install -d $O/versions/.put/updater/keys
sudo install -m 755 Mini-J report.py play diagnose headphones $O/versions/.put/
sudo install -m 644 VERSION.json minij_board.bin minij.service minij-net.service $O/versions/.put/
sudo install -m 755 updater/minij-update updater/minij-net $O/versions/.put/updater/
sudo install -m 644 updater/sources.json $O/versions/.put/updater/
ls updater/keys/*.pem >/dev/null 2>&1 && sudo install -m 644 updater/keys/*.pem $O/versions/.put/updater/keys/
sync; sudo rm -rf "$O/versions/$B"; sudo mv $O/versions/.put "$O/versions/$B"
point() { sudo ln -sfn "versions/$2" "$O/.$1-new"; sudo mv -T "$O/.$1-new" "$O/$1"; }
point current "$B"; if [ -n "$HAD" ] && [ "$HAD" != "$B" ] && [ -d "$O/versions/$HAD" ]; then point previous "$HAD"; fi
sudo rm -f /var/lib/mini-j/update/pending.json
# (where they were before there were versions: what is typed, or written somewhere, still works)
for f in play diagnose headphones report.py; do sudo ln -sfn "current/$f" "$O/$f"; done; sudo rm -f $O/Mini-J $O/minij_board.bin
sudo install -m 644 minij_board.bin $O/board/
sudo install -m 755 updater/minij-update $O/updater/; sudo rm -rf $O/updater/keys; sudo cp -r "$O/versions/$B/updater/keys" $O/updater/keys
sudo python3 - "$WHO" "$HOME" "$BUILDER" updater/sources.json <<'P'
import json, os, sys
p = "/etc/mini-j/update.json"
try: c = json.load(open(p))
except (OSError, ValueError): c = {"channel": "stable", "auto": False}
c.update(user=sys.argv[1], home=sys.argv[2], sources=json.load(open(sys.argv[4])))
if sys.argv[3] == "1": c.update(channel="test", auto=True)
json.dump(c, open(p + ".new", "w"), indent=1); os.replace(p + ".new", p)
P
for u in minij minij-net minij-update; do sed "s|@USER@|$WHO|; s|@HOME@|$HOME|" $u.service | sudo tee /etc/systemd/system/$u.service >/dev/null; done
# its own Wi-Fi: whatever address a phone asks for there is Mini-J's page
sudo install -d /etc/NetworkManager/dnsmasq-shared.d; echo 'address=/#/10.42.0.1' | sudo tee /etc/NetworkManager/dnsmasq-shared.d/minij.conf >/dev/null
sudo systemctl disable --now dnsmasq >/dev/null 2>&1 || true
# (a Pi that is on a network has been set up already: the first-time pages are for one that is not)
if [ "$IMAGE" = 0 ] && [ ! -e /etc/mini-j/net.json ] && ip route | grep -q '^default'; then echo '{"done": true}' | sudo tee /etc/mini-j/net.json >/dev/null; sudo chmod 600 /etc/mini-j/net.json; fi
# the processor at its full speed always: a set is not the time to be waiting for it
printf '[Unit]\nDescription=Processor at full speed\n[Service]\nType=oneshot\nExecStart=/bin/sh -c "echo performance | tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor"\n[Install]\nWantedBy=multi-user.target\n' | sudo tee /etc/systemd/system/minij-speed.service >/dev/null

# USB sticks: mounted by themselves, to be read only, so one can be pulled out at any time
echo 'ACTION=="add", SUBSYSTEM=="block", ENV{ID_BUS}=="usb", ENV{ID_FS_USAGE}=="filesystem", RUN+="/usr/bin/systemd-mount --no-block --collect -o ro /dev/%k /media/minij/%k"' | sudo tee /etc/udev/rules.d/90-minij-stick.rules >/dev/null
sudo install -d /media/minij; sudo rm -rf /media/minij/from-here-*      # (what an earlier "play" left behind: taken in again at every start)
[ "$IMAGE" = 1 ] || sudo udevadm control --reload

# the LAN port: with a router it is an ordinary one; with a cable straight to another Mini-J the two give themselves addresses
LAN() { sudo nmcli "$@" connection add type ethernet con-name minij-lan ifname eth0 connection.autoconnect-priority 100 connection.autoconnect-retries 0 \
    ipv4.method auto ipv4.link-local enabled ipv4.may-fail yes ipv4.dhcp-timeout infinity ipv6.method auto ipv6.may-fail yes; }
F=/etc/NetworkManager/system-connections/minij-lan.nmconnection
if [ "$IMAGE" = 1 ]; then LAN --offline > "$F"; chmod 600 "$F"
elif command -v nmcli >/dev/null && ! nmcli -t -f NAME connection show | grep -qx minij-lan; then LAN >/dev/null || echo "     (the LAN port could not be set up for playing together)"; fi

echo "3/4  The wire to the control board (header pins 8 and 10)"
CFG=/boot/firmware/config.txt; CMD=/boot/firmware/cmdline.txt
AGAIN=0
if ! grep -q '^# Mini-J' "$CFG"; then
  sudo cp "$CFG" "$CFG.before-minij"
  printf '\n[all]\n# Mini-J: the control board is on the header'"'"'s serial port (/dev/ttyAMA0)\ndtparam=uart0=on\n' | sudo tee -a "$CFG" >/dev/null
  AGAIN=1
fi
if grep -qE 'console=(ttyAMA0|serial0)[^ ]* ' "$CMD"; then
  sudo cp "$CMD" "$CMD.before-minij"
  sudo sed -i -E 's/console=(ttyAMA0|serial0)[^ ]* //g' "$CMD"
  AGAIN=1
fi
# one of the four cores is kept for the sound: nothing else is put on it, nor the network's and the USB's interruptions
if ! grep -q 'isolcpus=' "$CMD"; then
  [ -f "$CMD.before-minij" ] || sudo cp "$CMD" "$CMD.before-minij"
  sudo sed -i -E '1 s/[[:space:]]*$/ isolcpus=3 irqaffinity=0-2/' "$CMD"
  AGAIN=1
fi
sudo systemctl mask --now serial-getty@ttyAMA0.service >/dev/null 2>&1 || true

echo "4/4  Starting it with the Pi"
sudo systemctl daemon-reload
if [ "$IMAGE" = 1 ]; then sudo systemctl enable minij-speed minij minij-net minij-update NetworkManager avahi-daemon; echo "Done: in the image."; exit 0; fi
sudo systemctl enable minij-speed minij minij-net minij-update >/dev/null 2>&1; sudo systemctl start minij-speed minij; sudo systemctl restart minij-net minij-update
if [ "$AGAIN" = 1 ]; then echo; echo "Done. Restart the Pi once:  sudo reboot"; else echo; echo "Done. It is running."; fi
echo "Start or stop the music without the control board:  /opt/mini-j/play      Its next module:  /opt/mini-j/play next"
echo "How it is doing:  /opt/mini-j/report.py"
