#!/usr/bin/env python3
"""Boot a fresh, isolated disk twice and preserve both serial logs."""
from pathlib import Path
import os
import re
import select
import subprocess
import sys
import tempfile
import time

RUN = Path(__file__).with_name("run.sh")
if sys.argv[1:] not in ([m, f] for m in ("rom", "debug") for f in ("raw", "qcow2")):
    sys.exit("usage: smoke.py rom|debug raw|qcow2")
mode, fmt = sys.argv[1:]
Path("instances").mkdir(exist_ok=True)
directory = Path(tempfile.mkdtemp(prefix=mode + "-", dir="instances"))
print(directory, flush=True)
disk = directory / ("disk." + fmt)


def boot(attempt):
    with (directory / f"boot-{attempt}.log").open("wb") as log:
        proc = subprocess.Popen([RUN, mode, disk], stdin=subprocess.PIPE,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        output = bytearray()

        def expect(pattern, timeout=90):
            start = time.monotonic()
            while not re.search(pattern, output):
                if time.monotonic() - start > timeout:
                    raise TimeoutError(pattern)
                if select.select([proc.stdout], [], [], 1)[0]:
                    data = os.read(proc.stdout.fileno(), 8192)
                    if not data:
                        raise RuntimeError(f"serial closed before {pattern}")
                    log.write(data)
                    log.flush()
                    output.extend(data.replace(b"\r", b""))

        def command(line):
            proc.stdin.write((line + "\n").encode())
            proc.stdin.flush()

        try:
            expect(rb"entering runlevel 2")
            expect(rb"[#] $")
            if mode == "rom" and b"U-Boot 2025.01" not in output:
                raise RuntimeError("no ROM banner")
            command("readlink /proc/1/exe; cat /proc/mounts /proc/swaps /proc/meminfo")
            command("ip -V; ethtool --version; tcpdump --version")
            command("for d in /sys/class/net/*/device; do readlink -f $d; done")
            command("cat /proc/sys/kernel/random/boot_id")
            command("printf '\\nCHECK%s\\n' END")
            expect(rb"\nCHECKEND\r?\n", 15)
            for pattern in [rb"\n/sbin/finit\r?\n", rb" / squashfs ro,", rb" /data ext4 rw,",
                            rb" /run tmpfs rw,", rb" /tmp tmpfs rw,", rb"iproute2",
                            rb"tcpdump version", rb"ethtool version"]:
                if not re.search(pattern, output):
                    raise RuntimeError(pattern)
            for slot in range(5, 10):
                if f"/0000:00:0{slot}.0/virtio".encode() not in output:
                    raise RuntimeError(f"missing NIC in slot {slot}")
            if attempt == 1:
                command("echo persisted >/data/probe && touch /run/probe && sync && printf 'WRITE%s\\n' OK")
                expect(rb"\nWRITEOK\r?\n", 20)
            else:
                command('test "$(cat /data/probe)" = persisted && test ! -e /run/probe && printf "READ%s\\n" OK')
                expect(rb"\nREADOK\r?\n", 10)
            command("reboot")
            if proc.wait(timeout=30):
                raise RuntimeError("QEMU exit failure")
            log.write(proc.stdout.read())
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


boot(1)
boot(2)
print("PASS", mode, fmt)
