"""Stage only the RG DS SDIO firmware and signed regulatory database."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

SYSTEM_SHA = "0b693172efbb3bbf3ce25f77b79b649206156b647cf1d5340f2a073bdf45c5d3"
BASE = Path("usr/lib/kernel-overlays/base/lib/firmware")
FILES = {"rtw88/rtw8821c_fw.bin": 139472, "regulatory.db": 6380, "regulatory.db.p7s": 1085}


def stage_firmware(system, dest):
    with system.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != SYSTEM_SHA:
            raise ValueError("Unexpected reference SYSTEM")
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp) / "extracted"
        subprocess.run(["unsquashfs", "-no-xattrs", "-no-progress", "-processors", "2",
                        "-d", root, system, *(BASE / name for name in FILES)], check=True)
        for name, size in FILES.items():
            src = root / BASE / name
            if src.is_symlink() or src.stat().st_size != size:
                raise ValueError(f"Unexpected firmware {name}")
            (dest / name).parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(src, dest / name)


if __name__ == "__main__":
    target = Path(sys.argv[2])
    stage_firmware(Path(sys.argv[1]), target / "firmware")
