#!/usr/bin/env python3
"""Package the exact QEMU disk and firmware after the shared image hook."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
VERSION = "0.1.0"
NAME = f"kos-{VERSION}-gns3-x86_64"
PORTS = ["WAN", "LAN1", "LAN2", "LAN3", "LAN4"]


def check_ports(output):
    dtb = output / "target/usr/share/kos/platform.dtb"
    tool = output / "host/bin/fdtget"
    for slot, port in enumerate(PORTS):
        node = "/kos/ports/port-" + port.lower()
        props = subprocess.check_output(
            [tool, dtb, node, "label", node, "kos,pci-location"], text=True)
        if props.splitlines() != [port.lower(), f"0000:02:{slot:02x}.0"]:
            sys.exit(f"Unexpected platform mapping for {port}")


def appliance(images, files):
    return {
        "appliance_id": "92ca7b21-7956-42ea-a9f2-d0b643397532",
        "name": "KOS", "category": "router", "product_name": "KOS",
        "vendor_name": "Kasumi IT Infrastructure",
        "vendor_url": "https://github.com/Kasumi-IT-Infrastructure",
        "description": "Operating System for Kasumi IT Infrastructure",
        "registry_version": 6, "status": "experimental",
        "maintainer": "KOS", "maintainer_email": "",
        "usage": "Use the default x86_64 QEMU on GNS3 3.0.6. Isolated lab only. Unauthenticated serial root shell.",
        "first_port_name": "WAN", "port_name_format": "LAN{0}",
        "linked_clone": True,
        "qemu": {
            "arch": "x86_64", "ram": 256, "cpus": 2, "kvm": "allow",
            "hda_disk_interface": "virtio", "boot_priority": "c",
            "console_type": "telnet", "adapter_type": "virtio-net-pci",
            "adapters": len(PORTS), "process_priority": "normal",
            "custom_adapters": [{"adapter_number": i, "port_name": p, "adapter_type": "virtio-net-pci"}
                                for i, p in enumerate(PORTS)],
            "options": ("-machine q35 -nodefaults -cpu max "
                        "-global virtio-net-pci.romfile= -global virtio-blk-pci.write-cache=off "
                        "-device virtio-rng-pci,bus=pcie.0,addr=3"),
        },
        "images": images,
        "versions": [{"name": VERSION, "images": files}],
    }


def package(directory):
    check_ports(directory.parent)
    sums = {}
    for line in (directory / "SHA256SUMS").read_text().splitlines():
        digest, filename = line.split()
        sums[filename] = digest
    images, files, payload = [], {}, {}
    for key, filename in (("hda_disk_image", "kos.qcow2"), ("bios_image", "u-boot.rom")):
        data = (directory / filename).read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if digest != sums.get(filename):
            sys.exit(f"SHA256 mismatch for {filename}")
        path = Path(filename)
        name = f"{path.stem}-{VERSION}-{digest[:12]}{path.suffix}"
        files[key] = name
        payload[name] = data
        images.append(dict(filename=name, version=VERSION, filesize=len(data),
                           md5sum=hashlib.md5(data, usedforsecurity=False).hexdigest()))

    payload[NAME + ".gns3a"] = (json.dumps(appliance(images, files), indent=2) + "\n").encode()
    payload["README.md"] = (HERE / "README.md").read_bytes()
    payload["SHA256SUMS"] = "".join(
        f"{hashlib.sha256(data).hexdigest()}  {name}\n"
        for name, data in payload.items()).encode()
    archive = directory / (NAME + ".zip")
    tmp = archive.with_suffix(".zip.tmp")
    with zipfile.ZipFile(tmp, "w") as bundle:
        for name, data in payload.items():
            entry = zipfile.ZipInfo(name)
            entry.external_attr = 0o100644 << 16
            bundle.writestr(entry, data)
    tmp.replace(archive)
    print(archive)


if __name__ == "__main__":
    package(Path(sys.argv[1]).resolve())
