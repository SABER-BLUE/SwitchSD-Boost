# SPDX-License-Identifier: GPL-2.0-only
"""Check the archived R9 release against its source tree without a cross compiler."""
from pathlib import Path
from zipfile import ZipFile
import ast

source = Path("direct-r9")
release = Path("prebuilt/Direct-R9")
prefix = "SwitchSD-DDR166-Direct-R9-"
with ZipFile(release / (prefix + "Source.zip")) as archive:
    for name in archive.namelist():
        assert archive.read(name) == (source / name).read_bytes(), name
marker = ast.literal_eval((source / "emummc/source/emuMMC/diag_marker.inc").read_text()).encode()
drivers = []
overlays = []
for language in ("zh-CN", "en"):
    with ZipFile(release / (prefix + "Update-" + language + ".zip")) as archive:
        assert archive.testzip() is None
        assert archive.read("S166.DIA") == marker.ljust(511, b" ") + b"\n"
        drivers.append(archive.read("bootloader/sys/emummc.kipm"))
        overlays.append(archive.read("switch/.overlays/SwitchSD166.ovl"))
assert drivers[0] == drivers[1] and len(drivers[0]) == 393344
assert overlays[0] != overlays[1] and all(b"DDR166 1.0.3" in image for image in overlays)
print("PASS Direct R9 source archive, marker, driver and bilingual overlays")
