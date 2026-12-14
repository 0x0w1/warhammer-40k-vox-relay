#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Trace the first 12 refreshes of each packaged RITES app without extra invalidation."""

import csv
from pathlib import Path
import sys
import tempfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import emu_fit3_apps as base
import emu_fit3_utilities as extra


def trace(pkg, destination, ids):
    package = base.fwd.Package.load(pkg)
    lang = base.Lang(package.raw("/nand/system/font/language_en_rUS.res"))
    destination.mkdir(parents=True, exist_ok=True)
    failures = []
    with tempfile.TemporaryDirectory() as folder:
        image = Path(folder) / "main.bin"
        image.write_bytes(package.raw(base.fwd.MAIN))
        for name in ("dw_ui.bin", "dw_hg.bin"):
            (image.parent / name).write_bytes(package.raw("/nand/system/image/" + name))
        for win in ids:
            module = base if win in base.APPS else extra
            frames = []

            class Entry(base.Screen):
                def settle(self, rounds=12):
                    for _ in range(rounds):
                        super().settle(1)
                        if len(frames) < 12:
                            frames.append(bytes(self.fb))

            original = module.Screen
            module.Screen = Entry
            try:
                module.exercise(image, lang, destination, win, 0)
            finally:
                module.Screen = original
            assert len(frames) == 12
            with (destination / f"{win}.csv").open("w") as file:
                writer = csv.writer(file)
                writer.writerow(
                    ["step", "crc32", "header_visible", "body_flat", "pixels_changed"]
                )
                for j, buf in enumerate(frames):
                    prev = frames[max(j - 1, 0)]
                    body = buf[45 * 512 : 392 * 512]
                    header = base.INK[0].to_bytes(2, "little") * 200 in buf[: 44 * 512]
                    flat = body == body[:2] * (len(body) // 2)
                    changes = sum(
                        a != b
                        for a, b in zip(
                            memoryview(buf).cast("H"), memoryview(prev).cast("H")
                        )
                    )
                    writer.writerow(
                        [j + 1, hex(zlib.crc32(buf)), int(header), int(flat), changes]
                    )
                    if not header or flat:
                        failures.append((win, j + 1))
    if failures:
        raise SystemExit(f"Entry frames need review {failures}")


if __name__ == "__main__":
    trace(
        sys.argv[1],
        Path(sys.argv[2]),
        list(map(int, sys.argv[3:])) or [*base.APPS, *extra.APPS],
    )
