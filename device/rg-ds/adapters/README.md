# Emulator adapter review

This branch adds two separate source trees on top of the RG DS hardware
branch. Neither build runs automatically. Keep locally supplied components
and outputs outside the repository. The base cookbook uses its existing
DraStic installation.

## DraStic

The SDL host and Android JNI adapter share a protocol. Rebuild them together.
The source here covers the dual-panel host, input, audio, scaling, menus and
RetroAchievements integration. The adapter uses Gamma's FakeJNI sources
from GammaOSNextDistribution-14 revision
`f0e49ef952a528e636d578052953308240e1de3a`. The upstream license and notices
are in `drastic/gamma-notices`. No DraStic binary is supplied.

Set `ANDROID_NDK_HOME` to the Linux r27d NDK. Provide the RG DS SDK from the
[board guide](../../../docs/RG-DS.md), the folder containing FakeJNI.cpp
and FakeJNI.h, and a checkout of RetroAchievements/rcheevos containing
`1376722fa59c223a7e7e79edc978e1c5fb6f74aa`. Run from this folder.

```sh
drastic/build.sh "$SDK" "$JNI" "$RCHEEVOS" "$OUT"
drastic/test.sh "$SDK" "$ROOTFS" "$OUT" "$HOMEBREW"
```

The test uses QEMU, the local runtime and a local DS ROM. It isolates saves
and account state. It checks simulated menu changes, scaling and notification
settings. It cannot verify a live achievement unlock.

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
