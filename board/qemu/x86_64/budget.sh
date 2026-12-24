#!/bin/sh
set -eu
mib=1048576
if [ "$1" -gt $((48*mib)) ]; then
	echo "warning: SquashFS exceeds 48 MiB" >&2
fi
if [ $(($2+$3)) -gt $((128*mib)) ]; then
	echo "disk plus ROM exceeds 128 MiB" >&2
	exit 1
fi
