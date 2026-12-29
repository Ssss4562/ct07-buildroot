#!/bin/bash
# RAM boot only, from installed v3 or an already active fastboot on 1-4.
set -euo pipefail
cd "$(dirname "$0")"
p=$HOME/pmos-ct07
(cd dist; sha256sum -c SHA256SUMS)
sudo -n true
dev=/sys/bus/usb/devices/1-4
if [[ ${1:-} != --fastboot ]];then
 test "$(cat "$dev/product")" = 'MT65xx Android Phone'
 "$p/live/phone" 'test -f /etc/ct07-root && test "$(uname -r)" = 3.18.140 && grep -q "^/dev/mmcblk0p22 / " /proc/mounts && cat >/run/to-fastboot && chmod 700 /run/to-fastboot' <"$p/mainline/out/reboot-bootloader"
 if "$p/live/phone" 'pidof Xorg >/dev/null';then
   "$p/live/xfce/console"
   "$p/live/phone" 'kill $(pidof Xorg); sleep 3'
 fi
 timeout 10 "$p/live/phone" 'sync && mount -o remount,ro / && grep -q "^/dev/mmcblk0p22 / ext4 ro," /proc/mounts && exec /run/to-fastboot bootloader' || { rc=$?; [[ $rc = 124 || $rc = 255 ]] || exit "$rc"; }
fi
fb=(sudo -n /usr/bin/fastboot)
for n in {1..75};do
 mapfile -t ids < <("${fb[@]}" devices | awk '$2=="fastboot"{print $1}')
 if [ "${#ids[@]}" -gt 1 ];then echo 'Multiple fastboot devices';exit 1;fi
 if [ "${#ids[@]}" -eq 1 ];then
  if [ -e "$dev/serial" ];then
   test "$(cat "$dev/serial")" = "${ids[0]}" || exit 1
  else
   "${fb[@]}" devices -l | grep -q 'usb:1-4 ' || exit 1
  fi
  timeout 55 "${fb[@]}" -s "${ids[0]}" boot dist/ct07-buildroot-live.img
  sleep 3
  exec ./wait-usb
 fi
 sleep 1
done
echo 'No fastboot on 1-4' >&2
exit 1
