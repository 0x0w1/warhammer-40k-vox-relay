#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pair unscaled layout references with the packaged firmware's LVGL output."""

from pathlib import Path
import argparse
from zipfile import ZipFile
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
MEDIA = ROOT / "fit3/fw/media"
APPS = {
    43: "WORLD CLOCK",
    140: "CALCULATOR",
    78: "CALENDAR",
    71: "CAMERA",
    8: "HEALTH",
    54: "SETTINGS",
    144: "ALARM",
}
THEMES = ("assault", "vanguard", "heavy", "grey-knight", "steel-chaos", "skull")


def foreground(im):
    return np.asarray(im).max(axis=2) >= 105


def layout_score(a, b):
    def nearby(mask):
        return (
            np.asarray(
                Image.fromarray(mask).convert("L").filter(ImageFilter.MaxFilter(9))
            )
            > 0
        )

    def cover(source, target):
        return nearby(target)[source].mean() if source.any() else 1

    return min(cover(a, b), cover(b, a))


def main(src, dst, themes):
    dst.mkdir(exist_ok=True, parents=True)
    font = ImageFont.truetype(str(ROOT / "build/fonts/JetBrainsMono.ttf"), 15)
    for version, ids in (("017", [43, 140, 78, 71]), ("018", [8, 54, 144])):
        reference = Image.open(MEDIA / f"approved-{version}.png").convert("RGB")
        assert reference.size == (18 + 274 * len(ids), 438)
        sheet = Image.new("RGB", (1120, 912), "#181e25")
        pen = ImageDraw.Draw(sheet)
        for i, win in enumerate(ids):
            x = 18 + i * 274
            design = reference.crop((x, 18, x + 256, 420))
            screenshot = Image.open(src / f"{win}-0.png").convert("RGB")
            x, y = 16 + (i % 2) * 560, 38 + (i // 2) * 456
            if i == 2 and version == "018":
                x += 280
            for j, (item, name) in enumerate(
                ((design, "DESIGN"), (screenshot, "FIRMWARE"))
            ):
                left = x + j * 268
                assert item.size == (256, 402)
                pen.text(
                    (left, y - 28),
                    f"{APPS[win]}  /  {name}",
                    font=font,
                    fill="#9dbfff" if j else "#a2afbf",
                )
                sheet.paste(item, (left, y))
                assert (
                    sheet.crop((left, y, left + 256, y + 402)).tobytes()
                    == item.tobytes()
                )
            a, b = foreground(design), foreground(screenshot)
            bands = [(0, 44), (44, 135), (135, 242), (242, 334), (334, 402)]
            scores = [layout_score(a[l:r], b[l:r]) for l, r in bands]
            print(APPS[win], *(f"{score:.2f}" for score in scores))
            assert min(scores) > 0.80, APPS[win]
        sheet.save(dst / f"review-{version}.png")
    if themes:
        with ZipFile(src / "firmware-42.zip", "w") as z:
            for win, app in APPS.items():
                reference = foreground(Image.open(src / f"{win}-0.png"))
                unique = set()
                for k, theme in enumerate(THEMES):
                    path = src / f"{win}-{k}.png"
                    pic = Image.open(path).convert("RGB")
                    assert pic.size == (256, 402)
                    assert layout_score(reference, foreground(pic)) > 0.97, (win, theme)
                    ink = pic.getpixel((20, 41))
                    unique.add(ink)
                    if win == 43:
                        # Each RGB565 channel of the city divider should be
                        # 82/256 of the header colour, within quantisation.
                        divider = pic.getpixel((20, 156))
                        for c, d in zip(ink, divider):
                            assert abs(c * 82 / 256 - d) < 9, (theme, ink, divider)
                    z.write(path, theme + "/" + app.lower().replace(" ", "-") + ".png")
                assert len(unique) == 6, (win, unique)
        print("PASS 42 theme renders with distinct header colours")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src", type=Path)
    parser.add_argument("dst", type=Path, nargs="?", default=MEDIA)
    parser.add_argument("--themes", action="store_true")
    main(**vars(parser.parse_args()))
