#!/bin/sh
# Native execution of a target ELF requires an x86_64 Linux build host.
set -eu
out=$(realpath "${1:-output}")
cc=$out/host/bin/x86_64-buildroot-linux-gnu-gcc
sysroot=$("$cc" -print-sysroot)
test "$sysroot" = "$out/host/x86_64-buildroot-linux-gnu/sysroot"
probe=$(mktemp "$out/sysroot-test.XXXXXX")
trap 'rm -f "$probe"' EXIT
"$cc" -x c - -o "$probe" <<'C'
#include <stdio.h>
#include <gnu/libc-version.h>
int main(void)
{
    printf("KOS sysroot OK (glibc %s)\n", gnu_get_libc_version());
    return 0;
}
C
"$sysroot/lib/ld-linux-x86-64.so.2" --library-path "$sysroot/lib:$sysroot/usr/lib" "$probe"
