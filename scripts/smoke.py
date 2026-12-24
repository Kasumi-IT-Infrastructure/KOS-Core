#!/usr/bin/env python3
"""Boot a fresh, isolated disk twice and preserve both serial logs."""
from pathlib import Path
import json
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
            time.sleep(0.3)
            if mode == "rom" and b"U-Boot 2025.01" not in output:
                raise RuntimeError("no ROM banner")
            command("cat /etc/os-release /etc/issue")
            command("readlink /proc/1/exe; cat /proc/mounts /proc/swaps /proc/meminfo")
            command("ip -V; ethtool --version; tcpdump --version")
            command("for d in /sys/class/net/*/device; do readlink -f $d; done")
            command("cat /proc/sys/kernel/random/boot_id")
            command("printf '\\nCHECK%s\\n' END")
            expect(rb"\nCHECKEND\r?\n", 15)
            for pattern in [rb"KOS 0\.1\.0, entering runlevel",
                            rb"\nNAME=KOS\n", rb"\nVERSION=0\.1\.0\n",
                            rb'\nPRETTY_NAME="Operating System for Kasumi IT Infrastructure"\n',
                            rb"Welcome to KOS 0\.1\.0",
                            rb"\n/sbin/finit\r?\n", rb" / squashfs ro,", rb" /data ext4 rw,",
                            rb" /run tmpfs rw,", rb" /tmp tmpfs rw,", rb"iproute2",
                            rb"tcpdump version", rb"ethtool version"]:
                if not re.search(pattern, output):
                    raise RuntimeError(pattern)
            for slot in range(5):
                if f"/0000:02:0{slot}.0/virtio".encode() not in output:
                    raise RuntimeError(f"missing NIC in slot {slot}")
            supervised = os.environ.get("TEST_KOSD") == "1"
            if supervised:
                if mode == "rom":
                    expect(f"KOS observing attempt {attempt} for 120 seconds".encode(), 15)
                else:
                    expect(rb"KOS debug boot: no counter update", 15)
                command("sleep 1; initctl -b -p status kosd; test -e /run/finit/cond/service/kosd/ready && echo FINIT-READY")
                command("cat /proc/$(pidof kosd)/status | grep VmRSS")
                command("kos-status")
                command("kos-status '{'")
                command("""kos-status '{"jsonrpc":"2.0","id":2,"method":"other"}'""")
                command("""kos-status '{"jsonrpc":"2.0","id":3,"method":"status","priority":1}'""")
                command("""q='{"jsonrpc":"2.0","id":4,"method":"status"}'""")
                for size in (65535, 65536, 65537):
                    command(f"""kos-status "$(printf '%{size}s' "$q")" """)
                command("su -s /bin/sh nobody -c kos-status; echo DENIED=$?")
                command("printf '\\nRPC%s\\n' END")
                expect(rb"\nRPCEND\n", 20)
                replies = [json.loads(line) for line in output.splitlines()
                           if line.startswith(b'{"jsonrpc"')]
                status = replies[0]["result"]
                if (status["state"] != "ready" or status["bootConfirmed"] or
                        not status["boot"]["dataMounted"] or
                        status["boot"]["ports"] != {
                            name: f"0000:02:0{i}.0" for i, name in
                            enumerate(("wan", "lan1", "lan2", "lan3", "lan4"))} or
                        [r["error"]["code"] for r in replies[1:4]] != [-32700, -32601, -32001] or
                        len(replies) != 7 or
                        any(r.get("id") != 4 or "result" not in r for r in replies[4:6]) or
                        replies[6]["error"]["code"] != -32000 or
                        b"\nFINIT-READY\n" not in output or
                        b"DENIED=1" not in output):
                    raise RuntimeError("unexpected status or authorization result")
            if attempt == 1:
                command("echo persisted >/data/probe && touch /run/probe && sync && printf 'WRITE%s\\n' OK")
                expect(rb"\nWRITEOK\r?\n", 20)
            else:
                command('test "$(cat /data/probe)" = persisted && test ! -e /run/probe && printf "READ%s\\n" OK')
                expect(rb"\nREADOK\r?\n", 10)
            if supervised and attempt == 1:
                if os.environ.get("TEST_STALL") == "1":
                    # Remain healthy longer than the watchdog before blocking.
                    command("sleep 35; kos-status && echo HEALTHY-$((10+1))")
                    expect(rb"\nHEALTHY-11\n", 50)
                    command("kill -STOP $(pidof kosd)")
                    if mode == "rom":
                        expect(rb"KOS confirmation withheld", 10)
                    expect(rb"kosd watchdog timeout", 45)
                else:
                    command("kill -9 $(pidof kosd)")
                expect(rb"kosd issuing reboot", 20)
            else:
                command("reboot")
            expect(rb"reboot: Restarting system", 30)
            if proc.wait(timeout=30):
                raise RuntimeError("QEMU exit failure")
            log.write(proc.stdout.read())
            if supervised and attempt == 1 and output.count(b"kosd issuing reboot") != 1:
                raise RuntimeError("expected exactly one kosd reboot decision")
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


boot(1)
boot(2)
print("PASS", mode, fmt)
