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
# Mirror the native GNS3 3 Q35 bridges and adapter numbering.
nics=(-device i82801b11-bridge,id=dmi_pci_bridge1,bus=pcie.0,addr=1
      -device pci-bridge,id=pci-bridge1,bus=dmi_pci_bridge1,chassis_nr=1,addr=1,shpc=off)
for slot in {0..4}; do
	nics+=(-netdev "hubport,id=n$slot,hubid=$slot"
	       -device "virtio-net-pci,bus=pci-bridge1,addr=$slot,netdev=n$slot,romfile=")
done
reset=(-no-reboot)
if [[ ${KEEP_RUNNING:-0} == 1 ]]; then reset=(); fi
cpu=max
if [[ ${ACCEL:-tcg} == kvm ]]; then cpu=host; fi
exec qemu-system-x86_64 -machine q35 -accel "${ACCEL:-tcg}" -cpu "$cpu" -smp 2 -m 256 \
	-nodefaults -display none -monitor none -serial stdio "${reset[@]}" \
	-drive "if=none,id=os,cache=directsync,format=$format,file=$disk" \
	-device virtio-blk-pci,drive=os,bus=pcie.0,addr=2 \
	-device virtio-rng-pci,bus=pcie.0,addr=3 "${nics[@]}" "${boot[@]}"
