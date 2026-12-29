#!/bin/sh
set -eu
test -f /etc/ct07-buildroot
test "$(hostname)" = ct07-br
test -f /run/persistent
grep -q ' /run tmpfs ' /proc/mounts
grep -q '^0 ' /run/call
exec 8>/run/lock/ct07-hal
flock -n 8
if pidof camera-id camtrace seninf probe >/dev/null; then exit 4; fi
test "$(awk '/^MemAvailable:/{print $2}' /proc/meminfo)" -gt 49152
test "$(df -k /run | awk 'END{print $4}')" -gt 24576
nodes="camera-isp kd_camera_hw"
if [ "$kind" != dual ]; then nodes="$nodes ion"; fi
for n in $nodes; do test -c /dev/$n || { echo "Missing /dev/$n"; exit 5; }; done
cat /proc/version
umask 022
d=$(mktemp -d /run/ct07-hal.XXXXXX)
trap 'cd / && rm -rf "$d"' EXIT
cd "$d"
tar -xf -
grep -q '^0 ' /run/call
rc=0
if [ "$kind" = dual ]; then
    ./seninf dual </dev/null 8>&- || rc=$?
else
    ./launch "$kind" </dev/null 8>&- || rc=$?
fi
dmesg | grep -Ei 'ACKERR|sp0a09|Sensor found ID|ISP_MCLK|kd_camera_hw|CAMERA SENSOR' | tail -22
exit "$rc"
