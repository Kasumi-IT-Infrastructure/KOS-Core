#!/bin/sh
# Called in BINARIES_DIR. The Environment occupies the first 8 sectors of vda1.
set -eu
python3 - <<'PY'
import struct
import zlib
from pathlib import Path
body = b"bootcount=0\0\0".ljust(4092, b"\0")
Path("bootstate.env").write_bytes(struct.pack("<I", zlib.crc32(body)) + body)
PY

# vda3 contains a separate SquashFS followed by its own kernel at +16 MiB.
root=$(mktemp -d "$BUILD_DIR/kos-recovery.XXXXXX")
trap 'rm -rf "$root"' EXIT
mkdir -p "$root/bin" "$root/lib" "$root/dev" "$root/proc"
cp "$TARGET_DIR/bin/busybox" "$root/bin/"
ln -s busybox "$root/bin/sh"
ln -s lib "$root/lib64"
for lib in ld-linux-x86-64.so.2 libc.so.6 libresolv.so.2; do
	cp -L "$TARGET_DIR/lib/$lib" "$root/lib/"
done
install -m 755 "$(dirname "$0")/recovery-init" "$root/init"
"$HOST_DIR/bin/mksquashfs" "$root" recovery.sq -noappend -all-root -no-progress -quiet
test "$(stat -c%s recovery.sq)" -le 16777216
test "$(stat -c%s bzImage)" -le 16777216
cp recovery.sq recovery.img
dd if=bzImage of=recovery.img bs=1M seek=16 conv=notrunc status=none
