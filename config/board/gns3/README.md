# KOS 0.1.0 for GNS3

Use an isolated x86_64 Linux compute with Python 3, /usr/bin/qemu-system-x86_64
and /usr/bin/qemu-img. The serial root shell has no password.

Extract this archive in a new directory and run `sha256sum -c SHA256SUMS`.
Install the supplied launcher in a dedicated directory on the compute.

```sh
bin="$HOME/.local/lib/kos-gns3"
install -Dm755 qemu-system-x86_64 "$bin/qemu-system-x86_64"
ln -s /usr/bin/qemu-img "$bin/qemu-img"
```

Import the .gns3a file with its QCOW2 disk and U-Boot ROM. Select the KOS
launcher as the template QEMU binary. Keep linked clones enabled.

GNS3 3.0.6 accepts an absolute launcher path in the template's `qemu_path`
field. Set it before creating nodes. If the GUI does not list the launcher,
use the authenticated controller API. Send a PUT to
`/v3/templates/{template_id}` with the following JSON, using your compute path.

```json
{"qemu_path": "/absolute/path/to/kos-gns3/qemu-system-x86_64"}
```

The launcher preserves GNS3 MAC addresses and network connections, removes
the GNS3 PCI bridges, and assigns the same Q35 slots as the standalone VM.
Keep the `-kos-q35-v1` option. It prevents accidental startup with a stock
QEMU binary and an incompatible PCI layout. Leave the kernel, initrd and
kernel command line empty. U-Boot loads the normal disk boot path.

| Adapter | Port | PCI address |
|---|---|---|
| 0 | WAN | 0000:00:05.0 |
| 1 | LAN1 | 0000:00:06.0 |
| 2 | LAN2 | 0000:00:07.0 |
| 3 | LAN3 | 0000:00:08.0 |
| 4 | LAN4 | 0000:00:09.0 |

Start a node with 2 vCPUs and 256 MiB RAM. Open its Telnet console and
run `kos-status`. A new guest reports ready, DEGRADED and unconfigured.
Allow 120 seconds of healthy local IPC for boot confirmation. Keep the
original disk and ROM in the image store while any linked clones exist.
