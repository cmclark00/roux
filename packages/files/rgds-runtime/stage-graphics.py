"""Build the RG DS GLVND, GBM and Panfrost overlay for Roux's vendor recipe."""
import argparse
from stage_wifi import stage_firmware
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def stage(roux, system):
    # These SONAMEs are supplied by the Roux toolchain and its base set.
    base = set("""ld-linux-aarch64.so.1 libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0
                  librt.so.1 libgcc_s.so.1 libstdc++.so.6 libdrm.so.2 libexpat.so.1
                  libz.so.1 libzstd.so.1 libffi.so.8""".split())
    roots = ["libgbm.so.1", "libEGL.so.1", "libGLESv2.so.2", "libEGL_mesa.so.0",
             "gbm/dri_gbm.so", "dri/panfrost_dri.so", "dri/rockchip_dri.so"]
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        src = work / "extracted"
        target = work / "overlay"
        stage_firmware(system, target / "lib/firmware")
        subprocess.run(["unsquashfs", "-no-xattrs", "-no-progress", "-processors", "2",
                        "-d", src, system, "usr/lib/lib*.so*", "usr/lib/gbm", "usr/lib/dri/libdril_dri.so",
                        "usr/lib/dri/panfrost_dri.so", "usr/lib/dri/rockchip_dri.so",
                        "usr/share/glvnd/egl_vendor.d/50_mesa.json"], check=True)
        lib = src / "usr/lib"
        pending = roots.copy()
        copied = set()
        while pending:
            name = pending.pop()
            if name in copied or name in base:
                continue
            original = lib / name
            dest = target / "usr/lib" / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(original, dest, follow_symlinks=False)
            copied.add(name)
            if original.is_symlink():
                pending.append(str((original.parent / original.readlink()).relative_to(lib)))
                continue
            dynamic = subprocess.check_output(["readelf", "-d", original], text=True)
            pending.extend(re.findall(r"\(NEEDED\).*?\[(.*?)\]", dynamic))
        # Roux SDL opens this exact name when it initialises KMSDRM.
        (target / "usr/lib/libgbm.so").symlink_to("libgbm.so.1")
        shutil.copytree(src / "usr/share", target / "usr/share")
        vendor = roux / "packages/files/vendor/rgds"
        vendor.mkdir(parents=True, exist_ok=True)
        archive = vendor / "overlay.tar.xz"
        subprocess.run(["tar", "--owner=0", "--group=0", "--sort=name", "--mtime=@0", "-cJf", archive.with_name("overlay.tar.xz.tmp"),
                        "-C", target, "."], check=True)
        archive.with_name("overlay.tar.xz.tmp").replace(archive)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("roux", type=Path)
    parser.add_argument("system", type=Path)
    args = parser.parse_args()
    stage(args.roux.resolve(), args.system.resolve())
