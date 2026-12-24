# Anbernic RG DS hardware review

This branch targets the original RK3568 handheld with two 640×480 displays.
Use the dedicated `rgds-full` cookbook. The device boots from a removable SD
card. Boot image construction operates on regular files and never flashes a
device.

**Build status.** This is an integration port. The cookbook imports a clean
pre-install system tree and cross SDK from the earlier RG DS build. It cannot
yet bootstrap that runtime from a stock Roux checkout. Replacing the import
with native recipes is the largest remaining build task. No ROMs, proprietary
cores, Android libraries, credentials, stock firmware or flash images are in
this change.

## What to review

- [Board and boot](../device/rg-ds/) uses the mainline Panfrost driver. The
  early init checks the model, MMC card type, root partition and board
  identity. It hands the mounted root to the normal mustardOS init. It reads
  the existing BOOT bitmap, sends normal Linux messages to serial and keeps
  fatal startup errors visible. The first installation retains the disclaimer.
- [Companion patches](../device/rg-ds/patches/) are for separate repositories.
  The frontend patch handles the second panel, menu latency, muinput and
  controller identity. The internal patch handles removable-card checks, both
  backlights, module setup, shutdown and the speaker path. Review these on
  the matching revisions below. The imported runtime already has the patches.
- [Runtime](../packages/files/rgds-runtime/) stages the RTL8821CS firmware,
  RK817 audio profile, controls and DS launchers. SDL enumerates gamepad
  buttons before volume keys. Start is 9 and L3/R3 are 11/12. DraStic uses
  labels and DSperate uses SDL button positions. The board menu map stays
  separate from the emulator database.
- [DSperate](../packages/files/dsperate/) uses a pinned archive of a local
  checkout. Its patch starts video before audio. It does not edit that checkout.
- [Image assembly](../lib/release/rootfs-tree.sh) keeps the installer data in
  one ZIP for this board. It restores the controller profiles after the
  device-tree step has flattened the device folder.
- Gamma DraStic is the DS default. Existing libretro melonDS entries remain.
  The experimental Gamma melonDS-Nano build returned to the menu on hardware
  after displaying the boot logo. It is excluded from this cookbook.

## Local inputs

Use Linux and a normal Roux setup as in [SETUP.md](SETUP.md). Keep the SDK,
toolchain and output on the same Linux filesystem. The Roux VM needs real
files or symlinks whose targets it mounts. In particular, avoid links to a
host-only build tree. The default paths below assume the standard workspace.

| Input | Matching version |
| --- | --- |
| Legacy full RG DS runtime and SDK | Roux `aa302dbf85203dbc488041c969e3a21634b01cfa` with RG DS v8 changes |
| [internal](https://github.com/MustardOS/internal) | `0b6c2ac0df632a9172beb849a88789b221e25868` |
| [frontend](https://github.com/MustardOS/frontend) | `c715c8e5c1578d1a8fae3c0ee443963f73301e05` |
| [DSperate](https://github.com/beebono/DSperate) | `6e87946d10732cd6d56b6399bdf4d53029086b42` |
| ROCKNIX | RK3566 aarch64 Specific, 20261101, uncompressed image and its SYSTEM filesystem |
| Early userspace | Static AArch64 BusyBox 1.38.0 with mount, switch_root, sh, grep, sed and core utilities |

The host needs Bash, Python 3.11+, a static-capable AArch64 cross compiler,
cpio, file, gdisk, mtools, xz and squashfs-tools. Set `RGDS_CC` to override
`aarch64-linux-gnu-gcc`. Use a disposable checkout. Use only a clean build
tree with no user data. The runtime includes separately licensed components.
Check redistribution rights before sharing any resulting binary image.

To check the companion patches in separate clean checkouts at those commits,
set `FRONTEND` and `INTERNAL` to their absolute paths and run from Roux.

```sh
git -C "$FRONTEND" apply --check "$PWD/device/rg-ds/patches/frontend.patch"
git -C "$INTERNAL" apply --check "$PWD/device/rg-ds/patches/internal.patch"
```

Set `LEGACY` to the legacy build's `output/aarch64` folder. The commands
below assume an empty workspace for this branch. Set `STOCK`, `SYSTEM` and
`BUSYBOX` to the three local files above.

```sh
wk=$PWD/workspace
kit=$wk/rgds
mkdir -p "$kit" "$wk/output/aarch64"
cp -a "$LEGACY/toolchain" "$wk/output/aarch64/"
ln -s ../output/aarch64/toolchain "$kit/toolchain"
cp -a "$LEGACY/platform/rgds/sysroot/gamma-rgds" "$kit/sysroot"
cp -a "$LEGACY/platform/rgds/rootfs/rgds-full" "$kit/runtime"
git clone https://github.com/beebono/DSperate.git "$kit/DSperate"
device/rg-ds/prepare.sh "$wk" "$STOCK" "$SYSTEM" "$BUSYBOX"
./roux check-devices
./roux image --cookbook rgds-full RG-DS
./roux verify --cookbook rgds-full RG-DS
```

Preparation verifies the loader, kernel, device tree, SYSTEM and stock audio
script. It regenerates the ignored base kit, boot package, modules, firmware
and sound profile. After replacing external inputs, explicitly rebuild the
`rgds-runtime` and `dsperate` packages with `./roux -p rgds rebuild PACKAGE`.
Roux cannot infer changes to every file outside the recipes.

## Testing

For a local ARM64 smoke test, set `ROOTFS` to the assembled tree, `ROM`
to an independently supplied DS homebrew ROM and run as a regular user
with qemu-user installed.

```sh
device/rg-ds/tests/check.sh "$kit" "$ROOTFS" "$ROM"
```

An optional fourth argument supplies a separate DSperate executable for
package testing. The tests exercise both SDL maps, verify the launcher and
catalogue, and require frames on two simulated panels. Use the handheld to
check screen order, touch, brightness, speaker and headphone routing, Wi-Fi,
battery reporting and actual frame pacing. Live achievements need a separate
test. A successful simulated launch covers none of those hardware checks.

## Rebuilding the graphics layer

The imported runtime already contains the matching Mesa libraries. For work
on replacing that dependency, run the following from Roux to prepare the
local Panfrost and GLVND overlay for the upstream vendor recipe.

```sh
python3 packages/files/rgds-runtime/stage-graphics.py . "$SYSTEM"
```

The generated vendor archive is ignored. The platform SDL2 patch gives
KMSDRM connectors stable DSI names, with DSI-2 on top and DSI-1 below.
