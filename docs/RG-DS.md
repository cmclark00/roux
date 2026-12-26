# Anbernic RG DS

This port targets the original RK3568 handheld with two 640×480 displays.
Roux builds a removable SD image from packages. No previous RG DS release,
installed card or assembled root filesystem is required.

| Cookbook | Nintendo DS default | Local emulator inputs |
| --- | --- | --- |
| `rgds-full` | DSperate | None |
| `rgds-gamma` | Gamma DraStic | See the [adapter guide](../device/rg-ds/adapters/) |

Both use the standard base, applications, emulator and libretro sets, with
a dedicated dual-panel frontend. Both retain DSperate and the libretro
melonDS cores. Gamma melonDS-Nano 1.0.5 returns to the menu on hardware
and is excluded. The repository contains no local firmware, ROMs or private
emulator libraries. Check redistribution rights before sharing images.

## One-command build

Use an x86-64 Linux host with Git, Bash, Python 3.11 or later, network access
and a filesystem that supports executable files, symlinks and hard links.
For WSL2, clone into the Linux filesystem. Choose a path without spaces.
Allow about 80 GiB free for downloads, compilation and the two image files.
Roux needs unprivileged user namespaces for its Debian build environment.
Run as a normal user. See [Roux setup](SETUP.md) if the VM cannot start.

```sh
git clone --depth 1 --branch rg-ds-native https://github.com/cmclark00/roux.git
cd roux
./build-rgds gamma --fresh --install-deps
```

On Debian and Ubuntu, `--install-deps` uses sudo to install host packages.
Omit it when the host is ready. Run `./build-rgds --check` to list missing
tools. On other distributions use the package list in [build-rgds](../build-rgds)
as a guide. Use `./build-rgds full --fresh` for DSperate without the Gamma
downloads. No earlier RG DS checkout, ROM, flashed card or build cache is
needed for either edition.

The command checks out the three companion revisions below, applies the
RG DS patches, builds static BusyBox and prepares board files from the
verified ROCKNIX release. The private Gamma edition also downloads the
pinned GammaOS files, Android NDK r27d, rcheevos and an Android 8 ARM64
runtime layer. It verifies the downloads and builds the adapter locally.
The kernel and DraStic libraries are prebuilt inputs. Keep Gamma images
private and check the terms of the inputs before distributing any image.

Roux builds and verifies the raw image. The wrapper tests the boot handoff
with QEMU, compresses the image and compares its decompressed bytes with
the original. Use the `.img.gz` and the corresponding `.sha256` under
`workspace/device/`. The script never writes a card.

- `--fresh` rejects existing build files without removing them. Start with
  another clone to repeat a clean test.
- To recover after an interrupted build, rerun `./build-rgds gamma` or
  `./build-rgds full` in the same directory. Logs are in `workspace/rgds-logs/`.
- Add `--prepare` to stop after preparing inputs and checking the boot kit.
- Set `ROUX_JOBS` and `ROUX_PARALLEL` to limit compiler and package concurrency.
  The wrapper keeps downloads, compiler cache and repositories in the clone's
  ignored workspace. It disables self-updates and companion updates.

## Manual build

Start with [Roux setup](SETUP.md) on Linux. Use a dedicated workspace and
companion checkouts. Set `ROUX_REPO_ROOT` to the parent of the three repos
below and `ROUX_REPO_UPDATE=no` in `config/local.conf`. Set
`ROUX_SELF_UPDATE=no` to keep the fork checked out. Keep the output and
toolchain on one Linux filesystem for the sysroot hard links.

| Repository | Revision |
| --- | --- |
| [internal](https://github.com/MustardOS/internal) | `0b6c2ac0df632a9172beb849a88789b221e25868` |
| [frontend](https://github.com/MustardOS/frontend) | `c715c8e5c1578d1a8fae3c0ee443963f73301e05` |
| [language](https://github.com/MustardOS/language) | `21aa844c1b9372e6b478c2e951607807fac4f169` |

Supply the uncompressed ROCKNIX RK3566 aarch64 Specific 20261101 image
and its SYSTEM SquashFS, plus a static AArch64 BusyBox 1.38.0 with mount,
switch_root, sh, grep, sed and core utilities. The hardware preparation
runs on the host before entering the Roux VM. Install Bash, Git, Python
3.11+, curl, unzip, a static-capable AArch64 cross compiler, cpio, file, gdisk, mtools,
xz, binutils and squashfs-tools. Set `RGDS_CC` to override
`aarch64-linux-gnu-gcc`.

Set `REPOS` to the configured repo parent. Set `STOCK`, `SYSTEM` and
`BUSYBOX` to absolute filenames. Run from the root of this fork. Adjust
`wk` if you changed `ROUX_WORKSPACE`. The companion helper checks the two
patched revisions and applies the changes in place. In a dedicated full
internal checkout it uses Git sparse checkout to omit the two stock DraStic
players and their launchers. This leaves one Nintendo DS system definition.
On x86-64 Linux the helper also caches the pinned clang-format binary
for the frontend. It can be run again.

```sh
wk=$PWD/workspace
device/rg-ds/companions.sh "$REPOS"
device/rg-ds/prepare.sh "$wk" "$STOCK" "$SYSTEM" "$BUSYBOX" "$REPOS/internal"
./roux check-devices
./roux image --cookbook rgds-full RG-DS
./roux verify --cookbook rgds-full RG-DS
```

The first build can take many hours. The normal build uses Roux's own
cross compiler and package sysroots. The hardware step verifies the loader,
kernel, device tree, SYSTEM, boot bitmap and audio script. It creates the
ignored boot kit and vendor archive, plus modules and ALSA settings in
`$wk/rgds`. If you change those inputs after a build, repeat preparation
and run `./roux -p rgds rebuild rgds-board vendor`. Rebuild the matching
package when changing external adapter inputs or companion source files.

For a clean build, start with a fresh clone and new companion checkouts.
Point the workspace, source downloads, output and compiler cache at empty
directories. Prepare the board and any local adapter inputs again. Confirm
that the first host build reports zero packages ready. After a failure,
repeat the image command in the same workspace to retain completed work
from that run.

The pinned vitaQuake2 source builds a single core for Quake II, Rogue,
Xatrix and Zaero. Both RG DS cookbooks use this core for the mission packs.

## Review and tests

- [Boot](../device/rg-ds/boot/) checks the model and removable storage,
  displays the mustardOS bitmap, sends normal kernel messages to serial and
  leaves fatal errors visible. The installer retains its first-run notice.
- [Companion patches](../device/rg-ds/patches/) cover the second panel,
  menu latency, input identity, backlights, module setup, shutdown and audio.
  The pinned frontend uses its own build script and SDL2.
- [Board files](../packages/files/rgds-board/) provide Panfrost, RTL8821CS
  firmware, RK817 audio routing and controller profiles. SDL Start is 9 and
  L3/R3 are 11/12. DraStic uses button labels and DSperate uses positions.
- [DSperate](../packages/recipes/custom/dsperate.roux) is pinned by commit
  and SHA-256. The startup patch initializes video before audio.
- [Installation](../lib/release/rootfs-tree.sh) restores the controls after
  flattening the device tree and uses a single installer ZIP.

For a smoke test, set `ROOTFS` to the assembled package tree and `ROM`
to your own DS homebrew file. Run as an unprivileged user with qemu-user.

```sh
device/rg-ds/tests/check.sh "$wk/output/aarch64" "$ROOTFS" "$ROM"
```

This checks the installed launchers, catalogue, controls and simulated
displays. Use the handheld to verify first installation, touch, panel
order, speaker and headphone output, brightness, Wi-Fi, battery reporting
and frame pacing. Test live achievements separately.

For a trusted locally built raw image, run a second check with
`sudo device/rg-ds/tests/image.sh "$IMAGE" rgds-full` (or `rgds-gamma`).
This requires util-linux, gdisk, mtools, e2fsprogs, unzip and loop mount
support. It compares the boot files with the prepared kit, checks the root
partition and mounts it read-only to inspect the installer and board files.
