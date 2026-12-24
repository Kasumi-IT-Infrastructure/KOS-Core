#!/bin/sh
set -eu
mkdir -p "$1/data" "$1/usr/share/kos" "$1/etc/finit.d"
"$HOST_DIR/bin/dtc" -I dts -O dtb -o "$1/usr/share/kos/platform.dtb" "$(dirname "$0")/platform.dts"
test -x "$1/sbin/finit"
ln -sf finit "$1/sbin/init"
mkdir -p "$1/var"

# Buildroot creates /etc/os-release as a symlink to this file.
cat >"$1/usr/lib/os-release" <<'RELEASE'
NAME=KOS
PRETTY_NAME="Operating System for Kasumi IT Infrastructure"
ID=kos
VERSION=0.1.0
VERSION_ID=0.1.0
RELEASE
