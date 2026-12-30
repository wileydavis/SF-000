#!/usr/bin/env bash
# Makes the card image a Mini-J starts from: Raspberry Pi OS Lite with Mini-J in it, nothing left to do in a terminal.
#   sudo ./make-image.sh raspios-lite.img FOLDER OUT.img        (on 64-bit Arm Linux: the release workflow does it)
set -euo pipefail
[ $# = 3 ] && [ "$(id -u)" = 0 ] && [ "$(uname -m)" = aarch64 ] || { sed -n 2,3p "$0"; exit 1; }
BASE=$1; FROM=$2; OUT=$3; R=$(mktemp -d); LOOP=
end() { set +e; for m in dev/pts dev proc sys boot/firmware ""; do mountpoint -q "$R/$m" && umount "$R/$m"; done; [ -n "$LOOP" ] && losetup -d "$LOOP"; rmdir "$R" 2>/dev/null; }
trap end EXIT
cp --sparse=always "$BASE" "$OUT"; truncate -s +1G "$OUT"
parted -s "$OUT" resizepart 2 100%
LOOP=$(losetup -Pf --show "$OUT"); udevadm settle || true
e2fsck -fy "${LOOP}p2" >/dev/null || [ $? -le 1 ]; resize2fs "${LOOP}p2"
mount "${LOOP}p2" "$R"; mount "${LOOP}p1" "$R/boot/firmware"
mount --bind /dev "$R/dev"; mount --bind /dev/pts "$R/dev/pts"; mount -t proc proc "$R/proc"; mount -t sysfs -o ro sys "$R/sys"
mv "$R/etc/resolv.conf" "$R/etc/resolv.conf.was" 2>/dev/null || true; cat /etc/resolv.conf > "$R/etc/resolv.conf"
printf '#!/bin/sh\nexit 101\n' > "$R/usr/sbin/policy-rc.d"; chmod 755 "$R/usr/sbin/policy-rc.d"          # (nothing is started in here)
in_() { chroot "$R" /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LC_ALL=C.UTF-8 DEBIAN_FRONTEND=noninteractive "$@"; }

# whoever it runs as: no password, so nobody signs in, at the unit or over the network
in_ useradd -m -s /usr/sbin/nologin minij
rm -rf "$R/root/minij"; cp -r "$FROM" "$R/root/minij"
in_ bash /root/minij/install.sh --image
rm -rf "$R/root/minij"
# nobody is asked anything on a screen that is not there
for u in userconfig ssh sshswitch cloud-init-local cloud-init-main cloud-init-network cloud-config cloud-final cloud-init; do in_ systemctl disable "$u" >/dev/null 2>&1 || true; done
in_ systemctl mask userconfig >/dev/null 2>&1 || true
[ -d "$R/etc/cloud" ] && touch "$R/etc/cloud/cloud-init.disabled"
echo minij > "$R/etc/hostname"; sed -i -E 's/^(127\.0\.1\.1[[:space:]]+).*/\1minij/' "$R/etc/hosts"; grep -q '^127\.0\.1\.1' "$R/etc/hosts" || echo '127.0.1.1 minij' >> "$R/etc/hosts"
: > "$R/etc/machine-id"; rm -f "$R/etc/mini-j/net.json" "$R/boot/firmware/Mini-J Wi-Fi.txt" "$R"/etc/ssh/ssh_host_*       # (each unit makes its own)

# what has to be so
in_ ldd /opt/mini-j/current/Mini-J | grep "not found" && { echo "something it needs is missing"; exit 1; }
for u in minij minij-net minij-update minij-speed NetworkManager avahi-daemon; do [ "$(in_ systemctl is-enabled $u)" = enabled ] || { echo "$u would not start"; exit 1; }; done
in_ /opt/mini-j/updater/minij-update self-test; in_ /opt/mini-j/current/updater/minij-net self-test
[ "$(stat -c %U "$R/opt/mini-j/current/")" = root ] && grep -q 'dtparam=uart0=on' "$R/boot/firmware/config.txt" && grep -q 'isolcpus=3' "$R/boot/firmware/cmdline.txt"
grep -q "^\[ethernet\]\|type=ethernet" "$R/etc/NetworkManager/system-connections/minij-lan.nmconnection"; in_ sh -c "command -v dnsmasq && command -v wpa_supplicant && command -v iw && command -v rfkill"
[ "$(wc -l < "$R/boot/firmware/cmdline.txt")" -le 1 ]
echo "cmdline: $(cat "$R/boot/firmware/cmdline.txt")"; in_ systemctl list-unit-files --state=enabled --no-legend | awk '{print $1}' | xargs

in_ apt-get clean; rm -rf "$R"/var/lib/apt/lists/* "$R"/var/log/*.log "$R/usr/sbin/policy-rc.d"; rm -f "$R/etc/resolv.conf"; mv "$R/etc/resolv.conf.was" "$R/etc/resolv.conf" 2>/dev/null || true
fstrim "$R" || true; sync; echo "Done: $OUT"
