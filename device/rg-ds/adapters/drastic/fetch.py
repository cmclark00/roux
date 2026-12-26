"""Stage pinned Gamma files and ARM64 Bionic runtime libraries for a private Gamma image."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tarfile
import tempfile
import time
from urllib.error import URLError
from urllib.request import Request, urlopen

REV = "f0e49ef952a528e636d578052953308240e1de3a"
BASE = f"https://raw.githubusercontent.com/TheGammaSqueeze/GammaOSNextDistribution-14/{REV}/"
LAYER = "191d7c97ceefca2900869f9fe14cead6315c91bc08e7b837a83dd2c230c055a5"
FILES = {
    "src/FakeJNI.cpp": "c13c3f23a7da69c1ad3f6a5e71edfc921adf7e627bf451774343ad5ff5e3df6f",
    "src/FakeJNI.h": "1eb1dde7feafa6d4a6db4d2af316b11da109dd8f4e6a794abc3b404dd839acad",
    "core/libdrastic_cpu.so": "ab2636e9c9a53d1d0d77a1fecf34267de7a78114b2587de467c1769236644399",
    "core/libdrastic_arm64.so": "3b27eee0c480df818e5adfde227f4b92ce57bc468562f7f7f079a121b8dcd902",
    "data/system/drastic_bios_arm7.bin": "6ad5072c3920fd6c8eba2c49d2dd058c296564a11d6013807124a919cf0d66e6",
    "data/system/drastic_bios_arm9.bin": "0a4e88c5dfd20ce669b8df45d009974f23fe7cb9b1f2148dbf30b6445eca9bc5",
    "data/system/nds_firmware_modified.bin": "ad99bc79baae880f856009523d5c73d2a9efa70031ac0d73aec6e4222c48afe2",
    "data/config/LC_default.dat": "785fba30ffc75a305f846f39f088c116f6874ced1f83a57b20df16209da4dad9",
    "data/game_database.xml": "73b3337de02666035cf88e5d2021341c460110cd61686b126fd0ae6ad0def658",
}


def matches(path, digest):
    if not path.is_file():
        return False
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest() == digest


def download(path, digest, request):
    if matches(path, digest):
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as temp:
        pending = Path(temp.name)
    try:
        with urlopen(request, timeout=120) as response, pending.open("wb") as out:
            shutil.copyfileobj(response, out)
        if not matches(pending, digest):
            raise ValueError(f"checksum mismatch for {path.name}")
        pending.replace(path)
    finally:
        pending.unlink(missing_ok=True)


def retry(operation):
    for attempt in range(4):
        try:
            return operation()
        except (URLError, TimeoutError, ConnectionError, ValueError):
            if attempt == 3:
                raise
            time.sleep(2 ** attempt)


def fetch(path, digest, request):
    print("Verifying", path.name, flush=True)
    retry(lambda: download(path, digest, request))


def prepare(cache):
    for name, digest in FILES.items():
        group, relative = name.split("/", 1)
        remote = {"src": "frameworks/base/cmds/gammaos-nano/",
                  "data": "gammaos/emulators/drastic-nano/",
                  "core": "gammaos/emulators/drastic-nano-lib/"}[group]
        fetch(cache / name, digest, BASE + remote + relative)

    layer = cache / "redroid8.tar.gz"
    if not matches(layer, LAYER):
        token_url = "https://auth.docker.io/token?service=registry.docker.io&scope=repository:redroid/redroid:pull"
        def get_token():
            with urlopen(token_url, timeout=30) as response:
                return json.load(response)["token"]

        token = retry(get_token)
        url = "https://registry-1.docker.io/v2/redroid/redroid/blobs/sha256:" + LAYER
        fetch(layer, LAYER, Request(url, headers={"Authorization": "Bearer " + token}))
    # Extract only regular ELF libraries and the interpreter from the verified layer.
    # No container service or system installation is required.
    with tarfile.open(layer, "r|gz") as archive:
        for member in archive:
            if not member.isfile() or ".." in Path(member.name).parts:
                continue
            path = Path(member.name)
            if path != Path("system/bin/linker64") and path.parent != Path("system/lib64"):
                continue
            out = cache / "sysroot" / path
            out.parent.mkdir(parents=True, exist_ok=True)
            with archive.extractfile(member) as source, out.open("wb") as dest:
                shutil.copyfileobj(source, dest)
            out.chmod(0o755)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    prepare(parser.parse_args().cache)
