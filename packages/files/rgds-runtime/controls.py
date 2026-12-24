"""Derive stock in-game defaults without changing the muOS menu mapping."""
import re
import shutil
import sys
from pathlib import Path


def update(directory: Path, launchers: Path) -> None:
    for style, name in (("retro", "gamma-rgds"), ("modern", "dsperate")):
        launcher = (launchers / f"ext-{name}.sh").read_text()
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


if __name__ == "__main__":
    root = Path(sys.argv[1])
    dest = root / "rgds-control"
    shutil.copytree(root / "device/rg-ds/control", dest)
    update(dest, Path(__file__).parent)
