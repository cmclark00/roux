# Optional emulator adapters

## Gamma DraStic

For automated setup, use [build-rgds gamma](../../../docs/RG-DS.md#one-command-build).
The remaining instructions cover manual preparation. The standard cookbook
has no dependency on Android. For a local Gamma image, supply the Linux
r27d NDK via `ANDROID_NDK_HOME`, a checkout of RetroAchievements/rcheevos
containing `1376722fa59c223a7e7e79edc978e1c5fb6f74aa` and these local inputs.

- `src/FakeJNI.cpp` and `src/FakeJNI.h` from GammaOSNextDistribution-14
  revision `f0e49ef952a528e636d578052953308240e1de3a`. See `drastic/gamma-notices`.
- `core/libdrastic_arm64.so` and `core/libdrastic_cpu.so` for the matching
  version. Both checksums are verified.
- Pristine `data/game_database.xml`, `data/config/LC_default.dat` and
  `data/system/{drastic_bios_arm7,drastic_bios_arm9,nds_firmware_modified}.bin`.
- Matching Android 8 ARM64 `sysroot/system/bin/linker64` and
  `sysroot/system/lib64`. Only the libraries referenced by the adapter
  and core are staged.

Run from the root of Roux. The NDK builds the JNI adapter outside the VM.
Roux builds the matching Linux SDL host with its package sysroot.

```sh
device/rg-ds/adapters/drastic/prepare.sh "$wk" "$INPUTS" "$RCHEEVOS"
./roux image --cookbook rgds-gamma RG-DS
./roux verify --cookbook rgds-gamma RG-DS
```

After changes to the inputs, rerun preparation and rebuild `gamma-rgds`.
The board smoke test exercises menu settings, scaling and notification
selection with isolated saves. It does not contact RetroAchievements.

## Gamma melonDS-Nano 1.0.5

**Known launch failure.** On the RG DS the logo appears briefly and the
launcher returns to mustardOS. The reason is unknown. The next evidence
needed is the exit status and the last lines of `MUOS/log/melonDS-Nano.txt`.
Remove personal information before sharing logs.

This is an experimental compatibility layer for the unmodified executable
from [Gamma's modules release](https://github.com/TheGammaSqueeze/GammaOSNext/releases/tag/modules).
The sources here implement a callback audio adapter, Vulkan loader, logging
and emergency exit. The program uses Android 12 Bionic, Linux DRM and
experimental PanVK on the Mali-G52. The microphone is unavailable.
The cooker deliberately has no Nano 1.0.5 catalogue entry or install step.

For development only, use an isolated Linux build directory with LLVM 21,
a Meson and Ninja Python environment in `env`, extracted libdrm 2.4.134,
Mesa 26.2.4 as `mesa.tar.xz` and the arm64 redroid 12 runtime layer under
`android12/` named by the digest in the build script. Set `ADAPTER` to
the absolute path of this branch's `melonds-nano` folder and `MODULE` to
the local module. Both scripts use `ANDROID_NDK_HOME`.

```sh
"$ADAPTER/build-runtime.sh"
"$ADAPTER/pack.sh" "$OUT" "$MODULE"
```

The package check reaches the program's usage output. Only the handheld
can verify the graphics, audio and controls. Keep the resulting archive and
matching launcher together and local.
