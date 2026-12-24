# KOS

Operating System for Kasumi IT Infrastructure · 0.1.0 development target

KOS boots a fixed x86_64 QEMU router with five VirtIO NICs, a read-only
SquashFS root, journaled data, U-Boot boot counting and Finit supervision.
The serial root shell has no password. Use only in an isolated lab.

## Quick start

For launch and validation commands, place KOS-Test-Kit next to KOS-Core.
Building Core alone requires no test checkout. Test reports and reviewed
evidence live in the kit under `output/<version>-<UTC timestamp>/`.
The original x86_64 review is in `0.1.0-20261224T091338Z/report.md`.
The 0.1.0 tag remains on hold pending regression review, clean build
evidence and dependency review.


From the repository root on x86_64 Linux, run the following commands.
The first build selects `kos_x86_64_defconfig` when no configuration exists.

```sh
make -j8
../KOS-Test-Kit/scripts/run.sh rom instances/router.qcow2
```

Use `kos-status` in the guest. The initial development state is DEGRADED
and unconfigured. Wait for 120 seconds of stable local IPC before rebooting
to avoid spending a pending attempt. Run `reboot` to exit the default launcher.

## Instance identity

Use the pristine RAW or QCOW2 image for each new virtual router. Copying an
initialized disk also copies its serial number and private host key. Protect
disk copies, snapshots and backups accordingly. Old development disks with a
blank factory partition need a fresh instance. Preserve the old disk for
manual migration. A blank partition never authorizes provisioning.

Early `kos-init` accepts a versioned unprovisioned JSON record on the 1 MiB
factory partition (`/dev/vda2`). With writable data it samples 128 bits from
Linux `getrandom` and stores a lowercase hex `serialNumber`. The two 4 KiB
slots hold canonical JSON with zero padding. Setup writes, syncs and reads
back the second slot before publishing the first. A seed with a complete
staged record resumes the same serial. A malformed record, conflicting
copies or an I/O failure leaves Boot Count pending and stops setup without
reinitializing the device. These copies detect inconsistent writes, with
no guarantee against malicious changes. The DTB Platform ID stays unchanged.

OpenSSH key utilities generate and check an Ed25519 host key under
`/data/ssh/ssh_host_ed25519_key`. The directory and key are root-owned
with modes 0700 and 0600. A synced pending key can be reused after interruption.
Replacing user data preserves factory identity and generates a new host key.
If the persistent key is unsafe or cannot be loaded, setup preserves it and
uses a temporary key under `/run/kos/ssh/`. Offline Safe Mode leaves both
partitions untouched and defers first provisioning. No SSH server runs.

Read `boot.serialNumber`, `boot.provisioning` and `boot.hostKey` in
`kos-status`. A normal first boot reports `complete` and `persistent`.
A temporary fallback reports `temporary`. Offline data reports `deferred`
and a temporary host key, with a null serial on a pristine disk.
These fields describe device identity only. `credentialsReady` stays false
until administrator credentials exist. Startup configuration and account
provisioning remain separate work.

## kosd license inventory

The [MIT license](src/kosd/LICENSE) covers the contents of `src/kosd`,
including kos-init and kos-status. Other packages retain their own licenses.
Run `make legal-info` after building. Check the kosd row in
`output/legal-info/manifest.csv` and the matching LICENSE under
`output/legal-info/licenses/kosd-0.1.0-dev/`. Keep the matching Buildroot
sources separately. The package inventory alone does not establish release
readiness.

## Data faults and Safe Mode

On the fixed x86_64 board, early `kos-init` owns the data mount. It waits
up to eight seconds for `/dev/vda6` within the 20-second setup deadline,
checks the device number, then protects the partition with `BLKROSET`.
The ext4 probe uses a read-only mount with journal replay disabled. After
a successful probe, setup unmounts the probe, releases its protection and
mounts ext4 normally with nosuid, nodev and noexec. The independent Boot
State partition stays writable throughout.

| Observation | Action on this boot |
|---|---|
| Device appears and mounts read-write | Report `dataState=mounted`, a null `dataFault` and the development mode `unconfigured`. |
| ext4 reports a checksum or metadata error, or EINVAL with invalid ext4 magic on this preformatted partition | Leave the partition offline and read-only. Report `dataState=corrupt` and `ext4-bad-checksum`, `ext4-corrupt-metadata` or `ext4-invalid-magic`. Start `safe-config` immediately. |
| Discovery times out, a read fails, or the mount error is ambiguous | Fail setup and leave the attempt pending. Finit reboots without starting kosd. |

The probe checks whether ext4 can mount the volume. There is no
automatic formatting, repair or reset. In 0.1.0 Safe Mode uses only the
isolated serial console. Before readiness kosd disables IPv4 and IPv6
forwarding and brings down external links. The damaged volume is never
used for provisioning or startup. Network repair services and per-device
admin credentials remain outside this development profile.

The confirmation task checks the same daemon, boot context, mode and
live storage state every second for 120 seconds and immediately before
clearing the counter. Safe Mode also requires forwarding off and all
non-loopback links down. The local serial path requires no connected
terminal. Loss of readiness, responsive IPC or isolation vetoes this
attempt. Confirmation leaves the fault visible in `kos-status` and does
not change the degraded health or the selected mode.

## Repository layout

| Path | Purpose |
|---|---|
| [Makefile](Makefile) | Passes the output directory, shared download cache and BR2_EXTERNAL to Buildroot |
| [config/](config/) | KOS external tree with external.desc, Config.in and external.mk |
| [config/configs/](config/configs/) | Supported Buildroot defconfigs |
| [config/board/qemu/x86_64/](config/board/qemu/x86_64/) | Board description, kernel and loader settings, overlay, patches and image hooks |
| [config/board/gns3/](config/board/gns3/) | Appliance packaging and import instructions |
| [config/package/](config/package/) | Finit and kosd package definitions |
| [src/kosd/](src/kosd/) | kos-init, kosd, kos-status and their service definition |
| [buildroot_src/](buildroot_src/) | Vendored Buildroot LTS and its [original README](buildroot_src/Buildroot_README) |

Keep new KOS code under `src/`. Add its package recipe under
`config/package/<name>/` and source the package Config.in from
[config/Config.in](config/Config.in). [config/external.mk](config/external.mk)
includes package makefiles automatically. Enable the package in the relevant
defconfig. Use `$(BR2_EXTERNAL_KOS_PATH)` for paths relative to `config/`.
Keep board-specific changes and upstream patch series in the external tree.

## Host requirements

Use an unprivileged x86_64 Linux account with the Buildroot host prerequisites,
Git, Python 3, qemu-img and qemu-system-x86_64. Work in a path without spaces.
The vendored Buildroot 2025.02.21 LTS tree omits the upstream board profiles
and defconfigs. KOS supplies both profiles for one virtual board via BR2_EXTERNAL.
The release archive from https://buildroot.org/downloads/buildroot-2025.02.21.tar.xz
has SHA-256 `858c945fd98894e68c0ee92ed70fe3f083eff32776da25c42605394993ac0a07`.

## Build and inspect

```sh
make list-defconfigs
make defconfig
make -j8 toolchain
output/host/bin/x86_64-buildroot-linux-gnu-gcc -print-sysroot
../KOS-Test-Kit/scripts/check-sysroot.sh
make -j8
(cd output/images && sha256sum -c SHA256SUMS)
```

The root Makefile forwards Buildroot targets such as `menuconfig`,
`kosd-rebuild` and `clean`. Run `make defconfig` only when you want to reset
the active configuration to the KOS profile. Use `make kosd-rebuild && make -j8`
to rebuild local daemon sources and regenerate the images.

Use a fresh output directory for toolchain changes. For an independent build,
pass the same `O="$PWD/output-alt"` to each make invocation and set
`IMAGES=output-alt/images` for the launchers. Set `HOST_DIR=output-alt/host`
for the deadline test and pass `output-alt` to ../KOS-Test-Kit/scripts/check-sysroot.sh.
Downloads share `dl/`. Keep VM copies, console logs and outputs under the
ignored `instances/`, `logs/` and `output/` or `output-*/` directories.
Keep the compiler and sysroot together under output/host. After image finalization the staging symlink
points at the sysroot. Never copy that tree into the target.

## GNS3 appliance

```sh
make kos_gns3_x86_defconfig
make -j8
```

The GNS3 defconfig is a symlink to the QEMU defconfig. Both use the same
kernel, platform DTB, root filesystem, disk layout and U-Boot build. The
GNS3 profile appends a packaging hook after the QEMU image hook. Run
`make kos_x86_64_defconfig` to return to the standalone profile.

To distribute an existing QEMU build byte for byte, run `make gns3-package`
in that build tree with the same `O=` setting. A new full image build can
change partition and filesystem identifiers. Packaging checks the compiled
port map and SHA-256 manifest, then stores the original QCOW2 and ROM under
content-specific names in `output/images/kos-0.1.0-gns3-x86_64.zip`.

Extract the ZIP and import the .gns3a with its QCOW2 disk and U-Boot
ROM. Use the standard x86_64 QEMU binary. GNS3 Server 3.0.6 supplies
two PCI bridges and the standalone QEMU command mirrors that topology.
Both profiles use the same fixed DTB and boot the same disk via U-Boot.
See the [import instructions and port map](config/board/gns3/README.md).

When upgrading from the earlier flat PCI layout, rebuild the images once.
Create fresh nodes and use new instance paths. Older disks still expect
devices on bus 00. Keep any existing linked clones with their original
backing files. GNS3 2.2 uses a different topology and is unsupported.

### Integration test

Run this on an isolated x86_64 Linux host with KVM, uBridge, Python requests
and GNS3 Server 3.0.6. Provide the initial admin password of a fresh test
controller when prompted. The test creates a private home and a loopback
controller, imports the packaged appliance through the v3 API and closes
the project on exit. The kit retains node logs and discards disposable clones.

```sh
GNS3SERVER=/absolute/path/to/gns3server python3 ../KOS-Test-Kit/scripts/gns3-test.py
```

To test the desktop import path, run the command below in a Python
environment with requests, gns3-gui 3.0.6 and PyQt6. These dependencies
belong only to the test client. The test uses the desktop registry to
discover both files, uploads them to an empty controller, and posts the
template produced by the desktop converter. It exercises the import logic
without driving the graphical wizard.

```sh
GNS3SERVER=/absolute/path/to/gns3server python3 ../KOS-Test-Kit/scripts/gns3-test.py --desktop
```

The KOS 0.1.0 lab run used GNS3 Server 3.0.6 and QEMU 10.1.0 with KVM.
Both the server installer and the desktop 3.0.6 import code passed the
two-node test. The v6 appliance passed schema validation. Its disk and
ROM matched the standalone images byte for byte. Both clones reported the expected
MAC and PCI mapping for every adapter. ICMP passed over all five independent
links using temporary guest addresses. Both guests confirmed attempt 1
after the 120-second window. Rebooting the first guest showed U-Boot
2025.01 and pending attempt 1 again. The second stayed confirmed. Each
guest retained its own data marker and the base disk remained unchanged.
GNS3 selected the system QEMU binary automatically. Standalone KVM
boots passed with RAW and QCOW2, as did TCG with QCOW2. Three consecutive
warm crash resets reached recovery on KVM. With the old flat PCI layout,
kos-init rejected the mismatch and Finit rebooted before confirmation.
Other GNS3 versions remain unverified.

## Boot and test

Run from the repository root. The serial port gives an unauthenticated root
shell on this lab image. Keep the console private. The five NICs use separate
isolated hubs without host uplinks. PCI addresses 02:00.0 through 02:04.0 map to
WAN, LAN1, LAN2, LAN3 and LAN4. The HAL description is /usr/share/kos/platform.dtb.
The launcher copies a pristine disk on first use and reuses the copy afterwards.
Choose a new path after rebuilding. Use `reboot` to exit QEMU. Set `ACCEL=kvm`
if available. TCG is the default.

```sh
../KOS-Test-Kit/scripts/run.sh rom instances/router.qcow2
../KOS-Test-Kit/scripts/run.sh debug instances/debug.raw
python3 ../KOS-Test-Kit/scripts/smoke.py rom raw
python3 ../KOS-Test-Kit/scripts/smoke.py rom qcow2
python3 ../KOS-Test-Kit/scripts/smoke.py debug raw
```

Each smoke run retains both serial logs in the kit and discards the test disk.
ROM mode uses Q35 U-Boot to read 0x8000 sectors from LBA 0x12000 on VirtIO
disk 0 and boot the x86_64 bzImage. Debug mode bypasses firmware selection.
Both use 256 MiB RAM, two vCPUs and ttyS0 at 115200. Keep the raw kernel
partition and ROM command synchronized.

## Provisional storage in MiB

| GPT region | Start | Capacity | Initial contents |
|---|---:|---:|---|
| bootstate | 1 | 2 | 4 KiB CRC-protected Environment |
| factory | 3 | 1 | Factory JSON and staged identity |
| recovery | 4 | 32 | Diagnostic SquashFS and kernel copy |
| kernel | 36 | 16 | bzImage |
| rootfs | 52 | 56 | Read-only SquashFS |
| data | 108 | 8 | Journaled ext4 |

The first and last MiB cover GPT and alignment. The 117 MiB disk leaves
11 MiB for external firmware and headroom. The build rejects disk plus
ROM above 128 MiB and warns on SquashFS above 48 MiB. QCOW2 allocation
does not change the accounting. The data volume is a measurement fixture.
No automatic formatting occurs in the guest.

## External tree verification

Revision `a5af2d85` was built with an empty output tree and a shared
download cache on AlmaLinux 10.2. GCC 13.4.0 and glibc 2.41 passed the
sysroot probe. All eight manifest entries verified. QEMU reported the
same disk contents in RAW and QCOW2. The tests below passed.

| Test | Observation |
|---|---|
| KVM ROM, RAW and QCOW2 | Two boots each with Finit, kosd status, persistence and crash handling |
| TCG direct kernel | Serial access and status worked without spending a ROM attempt |
| No-input confirmation | A cut left 1, debug preserved it, ROM attempt 2 cleared to 0 after 120 seconds and the next boot recorded 1 |
| Finit deadlines | Each of the three isolated startup stalls caused a reboot |
| Recovery | Three warm crashes reached recovery, as did cold failures and a bad counter CRC |

The tested pristine RAW SHA-256 was
`a45d7792b1ebefaf00f36409835fd662f01b64120f5da633a7244d111d8a7f1c`.
Use the newly generated `output/images/SHA256SUMS` to check your own build.

## Historical build evidence

The next two stages describe earlier revisions. Current builds include the
[Finit extensions](#finit-417-local-patch-series) and [boot confirmation](#stage-4-confirmation).
The commands below use the current repository layout.

### Stage 1 scope

The initial image uses upstream Finit 4.17 without local patches.
It exercises a single main boot path. Boot counting, confirmed startup,
independent recovery, factory provisioning, supervision deadlines, the Finit
heartbeat extension, network policy and GNS3 validation remain separate work.

### Stage 1 evidence, 2026-12-24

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

### Stage 2 supervised daemon

Use revision `58ef2063` in a separate clean tree with its original KOS.md
to build the pre-daemon fixture. The main defconfig now includes kosd. After edits in `src/kosd/`
run `make kosd-rebuild && make -j8`. Check with a new instance per run.

```sh
TEST_KOSD=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom raw
TEST_KOSD=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom qcow2
TEST_KOSD=1 python3 ../KOS-Test-Kit/scripts/smoke.py debug raw
ACCEL=kvm TEST_KOSD=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom raw
ACCEL=kvm TEST_KOSD=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom qcow2
```

Finit runs kos-init during bootstrap. It checks the platform DTB and PCI
device IDs, observes the fstab mount and publishes /run/kos/boot-context.json.
The status module starts a root-only Unix SOCK_SEQPACKET listener at
/run/kos/status.sock with eight client slots. Each packet carries one
JSON-RPC 2.0 object. Run `kos-status` in the guest or pass a single JSON
request as its argument. Only status is implemented. No client can set
priority. The libuEv main loop sends READY=1 after IPC starts. Check
`initctl -b -p status kosd` and /run/finit/cond/service/kosd/ready separately.

One early KVM trial rebooted unexpectedly on the second start. Finit 4.17
binds the notification socket in the parent after fork. A possible race
motivated a bounded timer retry for transient delivery errors. The exact
original errno was not captured. The following observations apply to
`ba04ad08` on 2026-12-24.

- All five commands passed. The KVM QCOW2 command passed three consecutive
  times, giving seven two-boot runs in total. Serial logs and disks stay
  in the directory printed by each invocation.
- Finit exposed readiness. The status reply contained all five port bindings,
  dataMounted true, unconfigured mode, DEGRADED health, pending provisioning
  and bootConfirmed false. Unprivileged access failed. Malformed JSON,
  unknown method and supplied priority produced -32700, -32601 and -32001.
  The padded 65535 and 65536 byte queries succeeded. A 65537 byte query
  returned -32000.
- SIGKILL after readiness produced “kosd issuing reboot” followed by the
  kernel restart message. With -no-reboot the harness then launched QEMU
  again on the same disk. The second boot recovered the persistent marker,
  lost the volatile one and served status before an orderly reboot.
- TCG ROM RAW sampled kosd RSS of 1692 and 1872 KiB. Second boot MemAvailable
  was 200516 KiB and SwapTotal was zero. SquashFS was 4640768 bytes. RAW
  and QCOW2 compared equal with qemu-img. Disk plus external ROM was 118 MiB.

This is partial KOS-003/004/005/053 evidence. The serial tests do not cover
detached operation. The unpatched supervisor accepts readiness but does not
enforce the proposed per-service heartbeat or startup deadlines. No boot
confirmation runs. The first implementation lacks complete HAL validation,
identity provisioning, authentication sessions, transaction processing,
worker scheduling and full RPC concurrency. No independent recovery,
GNS3 import, peak RAM measurement or release qualification is claimed.

Stage 2 SHA-256 values

```
9c8613418a6c51b46b54c2c5203d95153f122abd7c75e6e01360c253d67000ee  bzImage
3ee4b76efd6a46d879ca295c5ed3f0bc56ca8e2fdf3c4cb34ec3cfb5f24bda05  rootfs.squashfs
2fb941bb928f5101bd0d73af6b7a34304b954165d6b4c67ccfd378d5ff5d5682  u-boot.rom
46c864ed4722d80369993b491faf4977fad21ae7c82756c06c24d85046458459  data.ext4
357787a5c1798127010df9a4b7ba6ec6de59e5c939b657e58a05edf1c8ba768c  kos.raw
1be03b6c0e88eb3d1ebf0b53fbd920ee2807435657f72d71b5a50ff4a7e07852  kos.qcow2
```

## Finit 4.17 local patch series

Buildroot 2025.02.21 applies config/board/qemu/x86_64/patches/finit/4.17 in numeric
order to the release archive pinned by `config/package/finit/finit.hash`. These local
changes have not been submitted upstream. Rebuild Finit and its clients after
any svc.h change. Run `make finit-dirclean kosd-dirclean && make -j8`.

1. 0001 adds start_timeout in seconds (0 disables, maximum 86400) for
   run/task exit and notify:systemd readiness. It uses a monotonic timer
   independent of stop escalation. A task with oncrash:reboot requests a
   reboot on unsuccessful exit. KOS starts the setup task in the operating
   runlevel and gates kosd explicitly on task/kos-init/success. This avoids
   relying on the aggregate bootstrap wait. Setup gets 20 s and kosd 60 s.

On QEMU KVM, `ACCEL=kvm ../KOS-Test-Kit/scripts/deadline-test.sh` replaced setup
and then the daemon with sleepers in temporary disk copies. Both 2 s
deadlines fired once and each guest rebooted. Setup timeout prevented daemon
launch. The supervised ROM RAW smoke test also passed.

2. 0002 adds watchdog:SECONDS for notify:systemd services. PID 1 checks
   SCM_CREDENTIALS against the current child, rejects truncated datagrams
   and arms a monotonic timer only on READY=1. Subsequent WATCHDOG=1
   notifications renew it. A stopped service is disarmed. WATCHDOG_PID and
   WATCHDOG_USEC describe the instance. The compatibility helper reads them.
   KOS sends from the libuEv main loop at most every 5 s with a 30 s limit.

Run `ACCEL=kvm TEST_KOSD=1 TEST_STALL=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom raw`.
On the stage fixture, status still responded at 35 s. SIGSTOP then induced
one kosd watchdog timeout, a Finit reboot request and kernel restart.
A second boot served status. The QCOW2 SIGKILL case and both startup
timeouts passed as well. This does not cover PID 1 or kernel hangs.

## Boot Count and diagnostic recovery

U-Boot 2025.01 imports only bootcount from a 4096-byte checksummed binary
Environment at the start of vda1 (LBA 2048). No production secret or boot
command belongs here. The ROM explicitly advances 0, 1 or 2, exports that
variable, writes eight sectors and compares a full readback before setting
kos.attempt and loading Linux. This works without upgrade_available.
Standalone QEMU uses directsync. GNS3 manages the drive backend and the
appliance sets the VirtIO block write cache off. Debug boot never increments.
A single copy may tear on power failure. A failed read, bad CRC, invalid
counter, failed write or failed verification selects recovery without reset.

The recovery region contains a separate minimal read-only SquashFS at
4 MiB and its own kernel copy at 20 MiB. It prints a diagnostic and waits.
It has no unauthenticated repair shell, installer or forced Safe Mode command.
The main kernel, root and data are unnecessary. This is a bootable diagnostic
fixture, not a complete KOS-044 repair environment.

`ACCEL=kvm python3 ../KOS-Test-Kit/scripts/boot-test.py` passed. Three power cuts at
kernel entry left 1, 2 and 3 with valid CRCs. After damaging the main kernel,
root and data on that copy, the fourth selection reached the diagnostic
Linux banner and left 3 intact. A bad CRC also reached recovery. Rebuild
the ROM with `make uboot-dirclean && make -j8` after changing its patch.

## Stage 4 confirmation

Finit starts an asynchronous second invocation, kos-init --confirm-boot,
on service/kosd/ready. It has a separate 165 s start limit. For a ROM boot
it checks the ready condition and a JSON-RPC status reply from the same
root-owned daemon every second for 120 s. A missed probe or gap above 3 s
permanently vetoes this invocation. On IPC loss it allows the 30 s watchdog
to act first, then fails if supervision has not already removed the task.

Use the [storage and mode checks](#data-faults-and-safe-mode) in addition
to the IPC probe. Confirmation acknowledges a usable development boot.
Device identity is separate from administrator setup. Direct kernel launches skip confirmation.
Only a matching, checksummed pending count can be replaced. The final
probe and time guard precede a synchronous write, fsync, buffer flush
and full readback before publishing /run/kos/confirmed. kos-status then
reports bootConfirmed true. No automatic repair of bad Boot State occurs.
An intentional reboot before the window ends still spends the attempt.
A torn write can require diagnostics. Power-cut atomicity is unproven.

Run the following on fresh copies. Logs stay in the printed instance paths.

```sh
ACCEL=kvm python3 ../KOS-Test-Kit/scripts/boot-test.py confirm
ACCEL=kvm ../KOS-Test-Kit/scripts/deadline-test.sh
ACCEL=kvm TEST_KOSD=1 TEST_STALL=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom raw
ACCEL=kvm TEST_KOSD=1 python3 ../KOS-Test-Kit/scripts/smoke.py rom qcow2
```

KVM results on the pre-branding RAW disk (SHA-256
b8aff64dc416eedf81a1dab3ab276432d5188bff5612741567285871bcb4130f)
showed a cold cut at 1, a debug boot preserving 1, a no-input ROM boot at 2,
a verified zero after the full window and a subsequent ROM start at 1.
The three timeout injections preserved 1. SIGSTOP after 35 healthy seconds
vetoed confirmation and produced a watchdog reboot. SIGKILL on QCOW2
triggered a crash reboot. Both next boots reported pending attempt 2.

## KOS 0.1.0 development identity

The QEMU Finit heading is KOS 0.1.0. /etc/issue welcomes the serial user
to KOS 0.1.0. /etc/os-release points to /usr/lib/os-release with NAME=KOS,
ID=kos, VERSION and VERSION_ID set to 0.1.0 and PRETTY_NAME set to
“Operating System for Kasumi IT Infrastructure”. The serial smoke test
reads the files in the guest and checks the Finit runlevel banner.
The identity describes the development target, not a release approval.

Use a new instance path when changing disk layout or ROM generations.
Older disks lack the counter and recovery payload. A failed import selects
recovery without initializing state. Never reuse a pre-counter disk directly.

## End-to-end reset checks

The launcher defaults to -no-reboot for scripted cold boots. Set KEEP_RUNNING=1
to allow in-place resets. Use a disposable disk. The following test keeps
one QEMU process running, waits for each observation window and kills kosd
through the guest console. It checks all four ROM banners and the final
on-disk count.

```sh
ACCEL=kvm python3 ../KOS-Test-Kit/scripts/boot-test.py warm
```

QEMU 10.1.0, Q35, 256 MiB, two vCPUs, five isolated VirtIO NICs, 2026-12-24.
The branded build passed the warm test. Serial order was pending 1, crash
reboot, pending 2, crash reboot, pending 3, crash reboot, diagnostic Linux.
There was no fourth main boot. Cold recovery with damaged main partitions,
bad CRC handling and all three injected task/service deadlines also passed.
The RAW stall run withheld confirmation, expired the watchdog and rebooted
once. The QCOW2 exit run rebooted on SIGKILL. Both next attempts were 2.
TCG debug boot reported the development identity and skipped confirmation.
qemu-img compare found identical disk content. Logs remain local to the
test host. The following hashes identify the tested pristine build.

```
7dfc4ab840563b4832a36ad8def87d4e427fa1b8b9918e6354be1ceb24a8793e  bootstate.env
3feb90a57387bb07578c5630c1082be3a6794df1d12dd55a6a3ff99b53cfaa92  recovery.img
9c8613418a6c51b46b54c2c5203d95153f122abd7c75e6e01360c253d67000ee  bzImage
5aaee9753e601724930482b63da0dd972040de7325cc31f467036a0c378c9792  rootfs.squashfs
7a9aa0fe5af36ba4e239780929b408cad127860a1566ca1f2bc622265955b1d3  u-boot.rom
241e650836e56e317a4c19d79e9269d1d159819f30df548416023c4df4e91240  data.ext4
b75ca36ea9d27708f4a7983bf837655ae76637a8688ec6eb1859553a2882b9fd  kos.raw
3cc32c327eede37f9c748c8e0cb17a48c2f933b387857ad558d69f1a6827e7de  kos.qcow2
```

The branded KVM no-input confirmation run also passed. After an interrupted
first attempt the debug path preserved 1. ROM attempt 2 remained responsive
for the full window, cleared the verified Environment to 0 and the next
power-on recorded 1. TCG passed the same sequence before branding.
