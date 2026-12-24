# KOS x86_64 development target

Use an unprivileged x86_64 Linux account with the Buildroot host prerequisites,
Git, Python 3, qemu-img and qemu-system-x86_64. Work in a path without spaces.
Buildroot 2025.02.21 LTS is the source tree. Only the KOS board and defconfig
are shipped. Shared architecture and package machinery remains upstream.
The release archive from https://buildroot.org/downloads/buildroot-2025.02.21.tar.xz
has SHA-256 `858c945fd98894e68c0ee92ed70fe3f083eff32776da25c42605394993ac0a07`.

## Build and inspect

```sh
make kos_x86_64_defconfig
make -j8 toolchain
output/host/bin/x86_64-buildroot-linux-gnu-gcc -print-sysroot
board/qemu/x86_64/check-sysroot.sh
make -j8
(cd output/images && sha256sum -c SHA256SUMS)
```

Use a fresh output directory for toolchain changes. For an independent build,
pass the same `O="$PWD/output-alt"` to each make invocation and set
`IMAGES=output-alt/images` for the launchers. Downloads share `dl/`.
Keep the compiler and sysroot together under output/host. After image finalization the staging symlink
points at the sysroot. Never copy that tree into the target.

## Boot and test

Run from the repository root. The serial port gives an unauthenticated root
shell on this lab image. Keep the console private. The five NICs use separate
isolated hubs without host uplinks. PCI slots 05 through 09 correspond to
WAN, LAN1, LAN2, LAN3 and LAN4. The HAL description is /usr/share/kos/platform.dtb.
The launcher copies a pristine disk on first use and reuses the copy afterwards.
Choose a new path after rebuilding. Use `reboot` to exit QEMU. Set `ACCEL=kvm`
if available. TCG is the default.

```sh
board/qemu/x86_64/run.sh rom instances/router.qcow2
board/qemu/x86_64/run.sh debug instances/debug.raw
python3 board/qemu/x86_64/smoke.py rom raw
python3 board/qemu/x86_64/smoke.py rom qcow2
python3 board/qemu/x86_64/smoke.py debug raw
```

Each smoke run preserves its instance and two serial logs under instances/.
ROM mode uses Q35 U-Boot to read 0x8000 sectors from LBA 0x12000 on VirtIO
disk 0 and boot the x86_64 bzImage. Debug mode bypasses firmware selection.
Both use 256 MiB RAM, two vCPUs and ttyS0 at 115200. Keep the raw kernel
partition and ROM command synchronized.

## Provisional storage in MiB

| GPT region | Start | Capacity | Initial contents |
|---|---:|---:|---|
| bootstate | 1 | 2 | Reserved for Environment |
| factory | 3 | 1 | Reserved, no credentials |
| recovery | 4 | 32 | Estimate only, no rescue image |
| kernel | 36 | 16 | bzImage |
| rootfs | 52 | 56 | Read-only SquashFS |
| data | 108 | 8 | Journaled ext4 |

The first and last MiB cover GPT and alignment. The 117 MiB disk leaves
11 MiB for external firmware and headroom. The build rejects disk plus
ROM above 128 MiB and warns on SquashFS above 48 MiB. QCOW2 allocation
does not change the accounting. The data volume is a measurement fixture.
No automatic formatting occurs in the guest.

## Scope

The initial image uses upstream Finit 4.17 without local patches.
It exercises a single main boot path. Boot counting, confirmed startup,
independent recovery, factory provisioning, supervision deadlines, the Finit
heartbeat extension, network policy and GNS3 validation remain separate work.
