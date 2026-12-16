#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the AZA3 constructor table and assemble unscaled native captures."""

import argparse
import re
import struct
from pathlib import Path
from zipfile import ZipFile

from PIL import Image
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emu_fit3_apps import fwd

ROOT = Path(__file__).resolve().parents[1]
TABLE = 0x2C3B4200 - 0x2C080000
APPS = {28, 34, 74, 29, 77, 43, 140, 78, 71, 8, 54, 144}


# An edge decoration, one number or an invisible label in the widget tree
# cannot establish that the rest of the body was drawn. Check disjoint
# text areas of the service fixtures on the final RGB framebuffer too.
BODY_REGIONS = {
    # Stock settings must show both the heading and the first menu row.
    **{i: [(10, 16, 246, 54), (10, 68, 246, 142)] for i in range(0x37, 0x42)},
    0x0C: [(95, 150, 177, 190), (16, 225, 235, 302),
           (38, 84, 220, 145), (140, 197, 240, 225), (140, 239, 240, 267),
           (140, 281, 240, 309), (15, 334, 241, 382)],
    0x96: [(50, 148, 105, 198), (147, 148, 205, 198),
           (14, 274, 243, 305), (15, 334, 241, 382)],
    0x0E: [(26, 20, 225, 55), (34, 183, 204, 228), (70, 345, 188, 389)],
    0x18: [(72, 21, 240, 58), (8, 80, 247, 121)],
    0x19: [
        (74, 81, 240, 107),
        (15, 166, 236, 210),
        (15, 212, 235, 242),
        (15, 242, 235, 285),
        (73, 341, 198, 378),
    ],
    0x1E: [
        (x, y, x + 94, y + 77)
        for x, y in ((12, 46), (134, 46), (12, 150), (134, 150), (12, 254))
    ],
    0x20: [(80, 15, 174, 46), (90, 140, 174, 164), (90, 164, 174, 190)],
}


def review(stock, pkg, src):
    orig = fwd.Package.load(str(stock)).raw(fwd.MAIN)
    new = fwd.Package.load(str(pkg)).raw(fwd.MAIN)
    entries = (ROOT / "fit3/fw/signal.def").read_text()
    ids = {
        int(i, 16): name
        for i, name in re.findall(
            r"^(?:SIGNAL|STOCK)_WINDOW\(0x([0-9a-f]+),(\w+),", entries, re.M
        )
    }
    assert len(ids) == 35 and not set(ids) & APPS
    # Check the whole table against the stock package, independently of
    # which constructors the build script selected for replacement.
    settings_ids = set(range(0x37, 0x42))
    assert settings_ids <= ids.keys()
    patched = (set(ids) - settings_ids) | APPS
    for i in range(166):
        off = TABLE + i * 48
        a, b = (struct.unpack_from("<12I", buf, off) for buf in (orig, new))
        changed = [j for j in range(12) if a[j] != b[j]]
        assert changed == ([7] if i in patched else []), (i, changed)
    print(f"PASS 166 window records, {len(patched)} create callbacks changed, 11 stock settings")
    blank = []
    missing = []
    frames = ["window,theme,samples,distinct,flat_samples"]
    settings = Image.new("RGB", (1114, 1278), "#181f27")
    with ZipFile(src.parent / "system-captures.zip", "w") as z:
        for i, name in ids.items():
            for theme in range(6):
                path = src / f"{i:02x}-{theme}.png"
                samples = path.with_suffix(".frames").read_text().splitlines()
                assert len(samples) == (
                    17 if i in (0x1F, 0x20, 0x91, 0x92, 0x9F) else 12
                )
                flat = sum(int(row.split()[1]) for row in samples)
                frames.append(
                    f"{name},{theme},{len(samples)},{len(set(samples))},{flat}"
                )
                with Image.open(path) as im:
                    assert im.size == (256, 402)
                    # Exclude rails and theme marks. A flat interior proves the
                    # fixture cannot verify any content. Non-flat still needs review.
                    body = im.convert("RGB").crop((16, 16, 240, 386))
                    if flat or all(lo == hi for lo, hi in body.getextrema()):
                        blank.append(f"{name}/{theme}")
                    for box in BODY_REGIONS.get(i, ()):
                        rgb = im.crop(box).convert("RGB")
                        if sum(max(pixel) >= 105 for pixel in rgb.getdata()) < 32:
                            missing.append(f"{name}/{theme} {box}")
                    if theme == 0 and 0x37 <= i <= 0x41:
                        n = i - 0x37
                        settings.paste(
                            im,
                            (
                                18 + 274 * (n % 4) + (137 if n >= 8 else 0),
                                18 + 420 * (n // 4),
                            ),
                        )
                z.write(path, f"{name}/{theme}.png")
    settings.save(src.parent / "settings-capture.png")
    (src.parent / "entry-frames.csv").write_text("\n".join(frames) + "\n")
    print(
        "Captured 35 windows in six themes. Design comparison requires visual review."
    )
    report = src.parent / "unverified-system-captures.txt"
    report.write_text("".join(f"{item}\n" for item in blank))
    (src.parent / "missing-text-regions.txt").write_text(
        "".join(item + "\n" for item in missing)
    )
    if missing:
        raise SystemExit(f"INCOMPLETE: {len(missing)} missing text regions")
    if blank:
        raise SystemExit(
            f"INCOMPLETE: {len(blank)} captures with at least one flat body. See {report}"
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("stock", "pkg", "src"):
        parser.add_argument(name, type=Path)
    review(**vars(parser.parse_args()))
