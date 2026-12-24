"""Preserve the v8 catalogue and add an external Nintendo DS launcher."""
import json
import sys
from pathlib import Path

target = Path(sys.argv[1]) / "opt/muos/share/info/manifest/core/Nintendo/Nintendo DS.json"
ds = json.loads(target.read_text())
assert ds["default"] == "gamma-rgds" and "melonds" in ds["libretro"]
ds["external"]["dsperate"] = dict(name="DSperate", core="ext-dsperate",
                                  launcher="dsperate.sh", stage_overlay=0)
target.write_text(json.dumps(ds, indent=2, ensure_ascii=False) + "\n")
