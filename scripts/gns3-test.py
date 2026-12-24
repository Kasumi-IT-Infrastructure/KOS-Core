#!/usr/bin/env python3
"""Exercise a freshly built KOS appliance on a disposable GNS3 3 controller."""
from contextlib import ExitStack
from getpass import getpass
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import time
import zipfile

import requests

IMAGES = Path(os.environ.get("IMAGES", "output/images")).resolve()
PORTS = ["WAN", "LAN1", "LAN2", "LAN3", "LAN4"]
HOST = "127.0.0.1"


def check(ok, message):
    if not ok:
        raise RuntimeError(message)


def unpack(home):
    bundle = IMAGES / "kos-0.1.0-gns3-x86_64.zip"
    store = home / "GNS3/images/QEMU"
    store.mkdir(parents=True)
    apps = home / "GNS3/appliances"
    apps.mkdir()
    with zipfile.ZipFile(bundle) as archive:
        manifest = next(name for name in archive.namelist() if name.endswith(".gns3a"))
        appliance = json.loads(archive.read(manifest))
        archive.extract(manifest, apps)
        files = appliance["versions"][0]["images"]
        for key, source in (("bios_image", "u-boot.rom"), ("hda_disk_image", "kos.qcow2")):
            check(archive.read(files[key]) == (IMAGES / source).read_bytes(), source)
            archive.extract(files[key], store)
        launcher = Path(archive.extract("qemu-system-x86_64", home / "bin"))
        launcher.chmod(0o755)
        launcher.with_name("qemu-img").symlink_to("/usr/bin/qemu-img")
    return appliance["appliance_id"], launcher, store / files["hda_disk_image"]


class Console:
    def __init__(self, stack, home, node):
        self.node = node
        self.log = stack.enter_context((home / (node["name"] + ".log")).open("wb"))
        self.sock = stack.enter_context(socket.create_connection((HOST, node["console"]), 5))
        self.buffer = b""

    def send(self, command):
        self.sock.sendall(command.encode() + b"\r")

    def expect(self, marker, timeout=30):
        deadline = time.monotonic() + timeout
        while marker not in self.buffer:
            self.sock.settimeout(max(0.1, deadline - time.monotonic()))
            chunk = self.sock.recv(16384)
            check(chunk and time.monotonic() < deadline, marker)
            self.log.write(chunk)
            self.log.flush()
            self.buffer += chunk.replace(b"\r", b"")
        data, _, self.buffer = self.buffer.partition(marker)
        return data

    def command(self, line):
        self.send(line + r" && printf '\nDONE%s\n' OK")
        return self.expect(b"\nDONEOK\n", 12).decode(errors="replace")

    def status(self, confirmed):
        data = self.command("kos-status")
        result = json.loads(next(s for s in data.splitlines() if s.startswith('{"jsonrpc"')))["result"]
        check(result["state"] == "ready" and result["bootConfirmed"] is confirmed, result)
        check(result["boot"]["dataMounted"] and result["boot"]["ports"] == {
            p.lower(): f"0000:00:{i+5:02x}.0" for i, p in enumerate(PORTS)}, result)

    def configure(self, host):
        self.expect(b"KOS observing attempt 1 for 120 seconds", 70)
        self.status(False)
        data = self.command("for d in /sys/class/net/*; do basename $d; "
                            "readlink -f $d/device; cat $d/address; done")
        base = int(self.node["properties"]["mac_address"].replace(":", ""), 16)
        for i, label in enumerate(PORTS):
            mac = (base + i).to_bytes(6, "big").hex(":")
            match = re.search(r"\n(\w+)\n/sys/devices/pci0000:00/0000:00:0" +
                              str(i + 5) + r"\.0/virtio\d+\n" + mac, data)
            check(match, (label, mac, data))
            dev = match[1]
            self.command(f"ip link set {dev} up && ip addr add 192.0.2.{4*i+host}/30 dev {dev}")
        self.command(f"echo {host} >/data/gns3-test && sync")
        print(self.node["name"], "verified all five MAC/PCI pairs", flush=True)


def exercise(api, project, template, home):
    nodes = [api("POST", project + "/templates/" + template,
                 dict(x=x, y=0, compute_id="local")) for x in (-200, 200)]
    for node in nodes:
        check([p["name"] for p in node["ports"]] == PORTS, node["ports"])
    for i in range(5):
        api("POST", project + "/links", {"nodes": [
            dict(node_id=n["node_id"], adapter_number=i, port_number=0) for n in nodes]})
    with ExitStack() as stack:
        consoles = []
        for n in nodes:
            api("POST", project + "/nodes/" + n["node_id"] + "/start", {})
            consoles.append(Console(stack, home, n))
        a, b = consoles
        a.configure(1)
        b.configure(2)
        for i, label in enumerate(PORTS):
            a.command(f"ping -c 1 -W 3 192.0.2.{4*i+2}")
            print(label, "ping passed", flush=True)
        for c in consoles:
            c.expect(b"KOS confirmed attempt 1: Boot Count 0", 155)
            c.status(True)
        a.send("reboot")
        a.expect(b"U-Boot 2025.01", 60)
        a.expect(b"KOS pending attempt 1")
        a.expect(b"KOS observing attempt 1 for 120 seconds", 60)
        a.status(False)
        for i, c in enumerate(consoles, 1):
            c.command(f'test "$(cat /data/gns3-test)" = {i}')
        b.status(True)


def run(home, server, port, password):
    appliance, launcher, disk = unpack(home)
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"),
               XDG_CACHE_HOME=str(home / ".cache"), XDG_DATA_HOME=str(home / ".local/share"))
    session = requests.Session()
    session.trust_env = False

    def api(method, path, body=None):
        response = session.request(method, f"http://{HOST}:{port}/v3" + path,
                                   json=body, timeout=60)
        check(response.ok, (path, response.status_code, response.text[:500]))
        if response.content:
            return response.json()

    with (home / "server.log").open("wb") as log:
        proc = subprocess.Popen([server, "--host", HOST, "--port", str(port), "--local"],
                                env=env, cwd=home, stdout=log, stderr=subprocess.STDOUT)
        try:
            for _ in range(150):
                check(proc.poll() is None, "gns3server exited")
                try:
                    auth = api("POST", "/access/users/authenticate",
                               dict(username="admin", password=password))
                    break
                except requests.ConnectionError:
                    time.sleep(0.2)
            else:
                raise TimeoutError("gns3server startup")
            session.headers["Authorization"] = "Bearer " + auth["access_token"]
            # Image discovery runs asynchronously after the API starts.
            for _ in range(60):
                if any(i["filename"] == disk.name for i in api("GET", "/images")):
                    break
                time.sleep(0.5)
            else:
                raise TimeoutError("GNS3 disk discovery")
            api("POST", f"/appliances/{appliance}/install?version=0.1.0")
            template = next(t for t in api("GET", "/templates") if t["name"] == "KOS")
            check(template["linked_clone"], "linked clones required")
            tid = template["template_id"]
            api("PUT", "/templates/" + tid, {"qemu_path": str(launcher)})
            project = "/projects/" + api("POST", "/projects", {"name": "KOS-test"})["project_id"]
            try:
                exercise(api, project, tid, home)
            finally:
                api("POST", project + "/close")
            check(disk.read_bytes() == (IMAGES / "kos.qcow2").read_bytes(), "base disk modified")
        finally:
            proc.terminate()
            proc.wait(timeout=30)


if __name__ == "__main__":
    Path("instances").mkdir(exist_ok=True)
    home = Path(tempfile.mkdtemp(dir="instances", prefix="gns3-")).resolve()
    print(home, flush=True)
    password = getpass("Fresh GNS3 test controller initial admin password: ")
    with socket.socket() as sock:
        sock.bind((HOST, 0))
        port = sock.getsockname()[1]
    run(home, os.environ.get("GNS3SERVER", "gns3server"), port, password)
    print("PASS GNS3 linked clones, five links, boot confirmation and U-Boot restart")
