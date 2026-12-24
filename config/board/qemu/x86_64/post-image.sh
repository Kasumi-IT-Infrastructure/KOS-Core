#!/bin/sh
set -eu
board=$(realpath "$(dirname "$0")")
cd "$BINARIES_DIR"
"$board/boot-images.sh"
"$HOST_DIR/sbin/mkfs.ext4" -q -F -L data -O has_journal data.ext4 8M
"$HOST_DIR/sbin/tune2fs" -l data.ext4 | grep '^Filesystem features:.*has_journal'
genimage --config "$board/genimage.cfg" --rootpath "$TARGET_DIR" \
	--inputpath . --outputpath . --tmppath "$BUILD_DIR/genimage-kos"
"$board/budget.sh" "$(stat -c%s rootfs.squashfs)" "$(stat -c%s kos.raw)" "$(stat -c%s u-boot.rom)"
qemu-img convert -f raw -O qcow2 kos.raw kos.qcow2
sha256sum bootstate.env recovery.img bzImage rootfs.squashfs u-boot.rom data.ext4 kos.raw kos.qcow2 >SHA256SUMS
