#!/usr/bin/env python3
"""Cold and warm boot tests using a disposable RAW image."""
from pathlib import Path
import os
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib

run = Path(__file__).with_name("run.sh")
images = Path(os.environ.get("IMAGES", "output/images"))
Path("instances").mkdir(exist_ok=True)
work = Path(tempfile.mkdtemp(prefix="boot-", dir="instances"))
print(work, flush=True)
disk = work / "disk.raw"
shutil.copyfile(images / "kos.raw", disk)


def count():
    with disk.open("rb") as f:
        f.seek(1 << 20)
        crc, data = f.read(4), f.read(4092)
    if crc != struct.pack("<I", zlib.crc32(data)):
        raise ValueError("invalid environment CRC")
    key, value = data.split(b"\0", 1)[0].split(b"=")
    if key != b"bootcount":
        raise ValueError(key)
    return int(value)


def boot(name, until, timeout=40, mode="rom", warm=False):
    proc = subprocess.Popen([run, mode, disk], stdin=subprocess.PIPE if warm else subprocess.DEVNULL,
                            env=dict(os.environ, KEEP_RUNNING="1" if warm else "0"),
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    crashes = 0
    end = time.monotonic() + timeout
    data = bytearray()
    try:
        with (work / (name + ".log")).open("wb") as log:
            while until not in data:
                if time.monotonic() > end:
                    raise TimeoutError(name, until)
                if select.select([proc.stdout], [], [], 1)[0]:
                    buf = os.read(proc.stdout.fileno(), 8192)
                    if not buf:
                        raise RuntimeError(name, "early exit")
                    log.write(buf)
                    log.flush()
                    data.extend(buf)
                    if warm and data.count(b"KOS observing attempt ") > crashes:
                        time.sleep(1)
                        proc.stdin.write(b"kill -9 $(pidof kosd)\n")
                        proc.stdin.flush()
                        crashes += 1
    finally:
        proc.kill()
        proc.wait()
    return data


def check(ok, label):
    if not ok:
        raise RuntimeError(label)
    print("PASS", label, flush=True)


def boundary():
    check(count() == 0, "fresh")
    for n in range(1, 4):
        log = boot(f"attempt-{n}", b"Starting kernel")
        check(f"KOS pending attempt {n}".encode() in log and count() == n, f"pending {n}")
    with disk.open("r+b") as f:
        for mib in (36, 52, 108):
            f.seek(mib << 20)
            f.write(bytes(4096))
    log = boot("recovery", b"KOS recovery Linux active")
    check(b"KOS pending attempt" not in log and count() == 3, "independent recovery")
    with disk.open("r+b") as f:
        f.seek(1 << 20)
        f.write(bytes(4))
    log = boot("bad-crc", b"KOS recovery Linux active")
    check(b"bad CRC" in log and b"KOS pending attempt" not in log, "bad CRC recovery")


def confirmation():
    boot("cut", b"Starting kernel")
    check(count() == 1, "interrupted boot")
    boot("debug", b"KOS debug boot: no counter update", mode="debug")
    check(count() == 1, "debug preserved pending attempt")
    start = time.monotonic()
    log = boot("stable", b"KOS confirmed attempt 2: Boot Count 0", timeout=175)
    check(b"KOS observing attempt 2" in log and time.monotonic() - start >= 120
          and count() == 0, "stable confirmation persisted")
    boot("next", b"KOS pending attempt 1")
    check(count() == 1, "next boot restarted counting")


if __name__ == "__main__":
    if sys.argv[1:] == ["warm"]:
        log = boot("warm", b"KOS recovery Linux active", timeout=100, warm=True)
        check(log.count(b"KOS pending attempt ") == 3 and
              log.count(b"kosd issuing reboot") == 3 and
              log.count(b"reboot: Restarting system") == 3 and
              log.count(b"U-Boot 2025.01") == 4 and count() == 3,
              "three warm resets and automatic recovery")
    elif sys.argv[1:] == ["confirm"]:
        confirmation()
    elif not sys.argv[1:]:
        boundary()
    else:
        sys.exit("usage: boot-test.py [confirm|warm]")
