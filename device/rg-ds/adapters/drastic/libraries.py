"""Copy the ELF dependency closure for the local DraStic adapter."""
from pathlib import Path
import re
import shutil
import subprocess
import sys


def stage(cache, bundle):
    runtime = bundle / "runtime"
    libs = cache / "sysroot/system/lib64"
    runtime.mkdir()
    shutil.copy2(cache / "sysroot/system/bin/linker64", runtime / "linker64")
    pending = [bundle / "probe", *sorted((bundle / "core").glob("*.so"))]
    copied = set()
    while pending:
        binary = pending.pop()
        dynamic = subprocess.check_output(["readelf", "-d", binary], text=True)
        for name in re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", dynamic):
            if name in copied:
                continue
            if Path(name).name != name:
                raise ValueError(f"unexpected dependency path {name}")
            copied.add(name)
            shutil.copy2(libs / name, runtime / name)
            pending.append(runtime / name)


if __name__ == "__main__":
    stage(Path(sys.argv[1]), Path(sys.argv[2]))
