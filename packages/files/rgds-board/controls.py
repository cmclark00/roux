"""Derive stock in-game defaults without changing the muOS menu mapping."""
import re
import subprocess
import sys
from pathlib import Path


def update(directory: Path, launchers: Path) -> None:
    for style, name in (("retro", "gamma-rgds"), ("modern", "dsperate")):
        launcher = (launchers / name / f"ext-{name}.sh").read_text()
        row = re.search(r"^SDL_GAMECONTROLLERCONFIG='([^']+)'$", launcher, re.M)
        if not row or "start:b9,guide:b10,leftstick:b11,rightstick:b12," not in row[1]:
            raise ValueError(f"Unexpected {name} controller layout")
        db = directory / "gamecontrollerdb" / f"{style}.txt"
        data, count = re.subn(r"^060000006d750000043500006f730000,muOS-Keys,.*$",
                              row[1], db.read_text(), flags=re.M)
        if count != 1:
            raise ValueError(f"Expected one built-in controller in {db}")
        db.write_text(data)

    auto = directory / "muOS-Keys.cfg"
    bindings = auto.read_text().rstrip() + "\n"
    device = directory / "retroarch.device.cfg"
    config = device.read_text()
    for stick, button in (("l3", 11), ("r3", 12)):
        key = f"input_{stick}_btn"
        if key not in bindings:
            bindings += f'{key} = "{button}"\n'
        config = config.replace(f'input_player1_{stick}_btn = "nul"',
                                f'input_player1_{stick}_btn = "{button}"')
    auto.write_text(bindings)
    device.write_text(config)

    # Only adjust the RG DS block. Keep USB, Bluetooth and keyboard profiles.
    ini = directory / "Default-InputAutoCfg.ini"
    text = ini.read_text()
    start = text.index("[muOS-Keys]")
    end = text.find("\n[", start)
    if end == -1:
        end = len(text)
    pad = text[start:end]
    if "Start = button(11)" in pad:
        pad = re.sub(r"button\((\d+)\)", lambda m: f"button({int(m[1]) - 2})", pad)
    if "Start = button(9)" not in pad or "button(-" in pad:
        raise ValueError("Unknown Mupen64Plus button order")
    ini.write_text(text[:start] + pad + text[end:])


REV = "0b6c2ac0df632a9172beb849a88789b221e25868"
BASE = REV + ":device/rg35xx-sp/control/"
NAMES = (
    "Default-InputAutoCfg.ini", "mupen64plus-device.cfg", "global.glslp",
    "muOS-Keys.cfg", "retroarch.device.cfg", "retroarch.resolution.cfg",
    "gamecontrollerdb/modern.txt", "gamecontrollerdb/retro.txt",
    "openbor/config4432.ini", "openbor/config6412.ini",
    "openbor/config7142.ini", "openbor/config7530.ini",
    "ppsspp/controls.ini", "ppsspp/ppsspp.ini",
    "ra-config/Beetle GBA.cfg", "ra-config/VBA Next.cfg", "ra-config/VBA-M.cfg",
    "ra-config/gpSP.cfg", "ra-config/mGBA.cfg",
)


def stage(internal, device):
    guid = b"060000006d750000043500006f730000"
    for name in NAMES:
        data = subprocess.check_output(["git", "-C", internal, "show", BASE + name])
        if name == "muOS-Keys.cfg":
            original = b'input_product_id = "1801"'
            if original not in data or b'input_vendor_id = "30061"' not in data:
                raise ValueError("Unexpected gamepad template")
            data = data.replace(original, f'input_product_id = "{0x3504}"'.encode())
        if name.startswith("gamecontrollerdb/"):
            source = b"060000006d750000090700006f730000"
            if data.count(source + b",muOS-Keys,") != 1:
                raise ValueError("Unexpected SDL template")
            data = data.replace(source, guid)
        path = device / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


if __name__ == "__main__":
    dest = Path(sys.argv[2])
    stage(Path(sys.argv[1]), dest)
    update(dest, Path(__file__).resolve().parents[1])
