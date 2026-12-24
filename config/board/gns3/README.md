# KOS 0.1.0 for GNS3

Use GNS3 Server 3.0.6 with its standard x86_64 QEMU compute. The serial
root shell has no password. Keep the lab isolated.

1. Extract the ZIP. Keep the three appliance files together. Optionally
   verify the archive contents with `sha256sum -c SHA256SUMS`.
2. Import the .gns3a file into GNS3. Select the included QCOW2 disk and
   U-Boot ROM if prompted. Keep the default x86_64 QEMU binary and the
   template settings, including linked clones, 2 vCPUs and 256 MiB RAM.
3. Create a node and open its Telnet console. U-Boot loads the kernel
   from the disk. Run `kos-status` to check the five ports. A new guest
   reports ready, DEGRADED and unconfigured. Allow 120 seconds of healthy
   local IPC for boot confirmation.

| Adapter | Port | PCI address |
|---|---|---|
| 0 | WAN | 0000:02:00.0 |
| 1 | LAN1 | 0000:02:01.0 |
| 2 | LAN2 | 0000:02:02.0 |
| 3 | LAN3 | 0000:02:03.0 |
| 4 | LAN4 | 0000:02:04.0 |

The fixed port map uses the GNS3 3.0.6 PCI bridges. Other layouts,
including the flat GNS3 2.2 layout, are unsupported. For an older KOS
template that used a custom QEMU launcher, import this bundle as a fresh
template and create new nodes. Existing disks contain the earlier PCI map.
Keep the original disk and ROM for each template while its clones exist.
