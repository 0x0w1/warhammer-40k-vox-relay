#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare unscaled 256x402 firmware captures with the approved six-panel sheet."""
from pathlib import Path
import argparse

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
NAMES = ("RITES", "MEDIA", "FIND PHONE", "WEATHER", "TIMER", "STOPWATCH")


def compare(faces, apps, output):
    approved = Image.open(ROOT / "fit3/fw/media/rites-approved.png").convert("RGB")
    assert approved.size == (840, 876)
    paths = [faces / "menu-0.png"] + [apps / f"{win}-0-active.png" for win in (28, 34, 74, 29, 77)]
    report = Image.new("RGB", (1120, 1368), "#181e25")
    pen = ImageDraw.Draw(report)
    font = ImageFont.truetype(str(ROOT / "build/fonts/JetBrainsMono.ttf"), 15)
    failures = []
    for i, path in enumerate(paths):
        x, y = 18 + 274*(i % 3), 18 + 420*(i // 3)
        design = approved.crop((x, y, x+256, y+402))
        capture = Image.open(path).convert("RGB")
        assert capture.size == design.size
        x, y = 16 + 560*(i % 2), 38 + 456*(i // 2)
        for j, (image, label) in enumerate([(design, "DESIGN"), (capture, "FIRMWARE")]):
            left = x + j*268
            pen.text((left, y-28), f"{NAMES[i]}  /  {label}", fill="#a2afbf" if not j else "#9dbfff", font=font)
            report.paste(image, (left, y))
            # A comparison sheet must never alter or rescale captured pixels.
            assert report.crop((left, y, left+256, y+402)).tobytes() == image.tobytes()
        # Check placement of foreground features per horizontal band, not the
        # percentage of equal pixels (mostly empty background on this display).
        def foreground(image):
            return np.asarray(image).max(axis=2) >= 105
        def coverage(source, target):
            from PIL import ImageFilter
            nearby = np.asarray(Image.fromarray(target).convert("L").filter(ImageFilter.MaxFilter(7))) > 0
            return float(nearby[source].mean()) if source.any() else 1
        a,b = foreground(design),foreground(capture)
        bands = [(0,45),(45,150),(150,260),(260,334),(334,402)]
        scores = [min(coverage(a[u:v],b[u:v]),coverage(b[u:v],a[u:v])) for u,v in bands]
        print(NAMES[i], ' '.join(f'{n:.2f}' for n in scores))
        if min(scores)<0.90:
            failures.append(NAMES[i])
    report.save(output)
    if failures:
        raise SystemExit("Layout review required: "+", ".join(failures))



def review_weather(apps, output):
    """Check actual rendered pixels, including every forecast column."""
    shots = [Image.open(apps / f"74-0-weather-{i}.png").convert("RGB") for i in range(8)]
    sheet = Image.new("RGB", (840,876), "#181e25")
    large, small = [], []
    for i, shot in enumerate(shots):
        assert shot.size == (256,402)
        if i < 6:
            sheet.paste(shot,(18+274*(i%3),18+420*(i//3)))
        large.append(shot.crop((17,119,98,200)).tobytes())
        small.append(shot.crop((25,315,55,345)).tobytes())
    for icons in (large,small):
        assert len(set(icons)) == 8 and all(any(v > 105 for v in icon) for icon in icons)
    for i,shot in enumerate(shots[:6]):
        for j in range(4):
            x=25+58*j
            assert shot.crop((x,315,x+30,345)).tobytes()==small[(i+j)%6],(i,j)
    sheet.save(output)
    print("WEATHER 6 distinct conditions, 2 night variants, 24 forecast cells passed")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("faces","apps","output"):
        parser.add_argument(arg,type=Path)
    args=parser.parse_args()
    compare(**vars(args))
    review_weather(args.apps, args.output.with_name("weather-review.png"))
