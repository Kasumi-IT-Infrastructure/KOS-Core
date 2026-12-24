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

## Stage 1 evidence, 2026-12-24

AlmaLinux 10.2 x86_64, QEMU 10.1.0 TCG, GCC 13.4.0, glibc 2.41,
Linux 6.12.27, U-Boot 2025.01 and Finit 4.17. No kosd dependency.

The first RAW build (SHA-256 ea73ce06d9c4080e725c785d50ac82fdd22e9427308c88cb3a35cb71ea09895c)
entered Linux but Finit could not create /var/run/finit. Adding a bounded
tmpfs for /var allowed its tmpfiles rules to prepare volatile state.
Check /proc/1/exe because the process name is init. Wait for runlevel 2
before matching the shell prompt. Interactive initctl terminal queries
interfered with piped input and were removed from the probe.

All three smoke commands above passed on the corrected build. ROM read
32768 sectors at LBA 73728. Serial input and output worked, PID 1 resolved
to /sbin/finit and five VirtIO PCI paths were present on both boots.
/dev/root was read-only SquashFS and /dev/vda6 was writable ext4 with ordered
data mode. The marker survived reboot only on /data. iproute2 6.14.0,
ethtool 6.14 and tcpdump 4.99.5 reported versions. A second ROM RAW boot
reported 221004 KiB MemTotal, 199888 KiB MemAvailable and zero swap.
This sample does not measure peak RAM. Kernel 5596160 bytes, SquashFS
4583424 bytes, ROM 1048576 bytes, 10 MiB unallocated budget after ROM.

Corrected build SHA-256 values (fresh ext4 and GPT identities vary by build)

```
9c8613418a6c51b46b54c2c5203d95153f122abd7c75e6e01360c253d67000ee  bzImage
345072c40bf1470d5ba256ac52ce0f89051c0366819be86353da426cf3a9c3a1  rootfs.squashfs
2fb941bb928f5101bd0d73af6b7a34304b954165d6b4c67ccfd378d5ff5d5682  u-boot.rom
c052639aeb29477792716d88230495c2125e261562fa2d16918ec7b4fd27aacc  data.ext4
937debab55e406a0a722a8a4c950ddf8488060be041de1a5956af9cd2f3f9268  kos.raw
e81f4d1ac9afc0611b0430f16048eae78896b68749f637e52417671f723289e0  kos.qcow2
```
