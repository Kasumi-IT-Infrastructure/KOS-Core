#!/bin/bash
# Inject stalls into disposable copies only. Never edit a live instance.
set -euo pipefail
b=$(dirname "$0")
images=${IMAGES:-output/images}
tools=${HOST_DIR:-output/host}/bin
mkdir -p instances
dir=$(mktemp -d instances/timeout.XXXXXX)
echo "$dir"
"$tools/unsquashfs" -no-progress -d "$dir/root" "$images/rootfs.squashfs" >/dev/null
conf=$dir/root/etc/finit.d/kosd.conf
cp "$conf" "$dir/original"
for phase in early daemon confirm; do
	case $phase in
	early) sed 's@start_timeout:20@start_timeout:2 name:kos-init@;s@/usr/sbin/kos-init @/bin/sleep 30 @' "$dir/original" >"$conf" ;;
	daemon) sed 's@start_timeout:60@start_timeout:2 name:kosd@;s@/usr/sbin/kosd @/bin/sleep 30 @' "$dir/original" >"$conf" ;;
	confirm) sed 's@start_timeout:165@start_timeout:2@;s@/usr/sbin/kos-init --confirm-boot@/bin/sleep 30@' "$dir/original" >"$conf" ;;
	esac
	"$tools/mksquashfs" "$dir/root" "$dir/$phase.sq" -all-root -noappend -no-progress -quiet
	cp --sparse=always "$images/kos.raw" "$dir/$phase.raw"
	dd if="$dir/$phase.sq" of="$dir/$phase.raw" bs=1M seek=52 conv=notrunc status=none
	timeout 50 "$b/run.sh" rom "$dir/$phase.raw" </dev/null >"$dir/$phase.log" 2>&1
	test "$(grep -ac 'startup timeout' "$dir/$phase.log")" = 1
	grep -aq 'reboot: Restarting system' "$dir/$phase.log"
	if [[ $phase == early ]] && grep -aq 'Starting kosd' "$dir/$phase.log"; then exit 1; fi
	test "$(dd if="$dir/$phase.raw" bs=1 skip=1048580 count=11 status=none)" = bootcount=1
	echo "PASS $phase"
done
