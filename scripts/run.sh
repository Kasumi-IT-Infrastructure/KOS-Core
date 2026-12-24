#!/bin/bash
set -eu
images=${IMAGES:-output/images}
mode=${1:?usage: run.sh rom|debug instances/name.raw|instances/name.qcow2}
disk=${2:?provide a private instance path}
case $disk in
	*.raw) format=raw ;;
	*.qcow2) format=qcow2 ;;
	*) exit 2 ;;
esac
test ! "$disk" -ef "$images/kos.$format" || exit 2
if [[ ! -e $disk ]]; then
	mkdir -p "$(dirname "$disk")"
	cp --reflink=auto --sparse=always "$images/kos.$format" "$disk"
fi
case $mode in
	rom) boot=(-bios "$images/u-boot.rom") ;;
	debug) boot=(-kernel "$images/bzImage" -append 'console=ttyS0,115200 root=/dev/vda5 rootfstype=squashfs ro rootwait init=/sbin/finit') ;;
	*) exit 2 ;;
esac
nics=()
for slot in {5..9}; do
	nics+=(-netdev "hubport,id=n$slot,hubid=$slot"
	       -device "virtio-net-pci,bus=pcie.0,addr=$slot,netdev=n$slot,romfile=")
done
reset=(-no-reboot)
if [[ ${KEEP_RUNNING:-0} == 1 ]]; then reset=(); fi
cpu=max
if [[ ${ACCEL:-tcg} == kvm ]]; then cpu=host; fi
exec qemu-system-x86_64 -machine q35 -accel "${ACCEL:-tcg}" -cpu "$cpu" -smp 2 -m 256 \
	-nodefaults -display none -monitor none -serial stdio "${reset[@]}" \
	-drive "if=none,id=os,cache=directsync,format=$format,file=$disk" \
	-device virtio-blk-pci,drive=os,bus=pcie.0,addr=4 \
	-device virtio-rng-pci,bus=pcie.0,addr=3 "${nics[@]}" "${boot[@]}"
