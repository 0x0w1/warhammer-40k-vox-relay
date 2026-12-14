#!/usr/bin/env python3
"""Pair each Signal proposal with its native-size capture, without filling missing data."""

import argparse
from pathlib import Path
from zipfile import ZipFile
from PIL import Image, ImageDraw, ImageFont
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from review_fit3_utilities import foreground, layout_score

ROOT = Path(__file__).resolve().parents[1]
# Exercise is the active workout, not the daily steps summary (32).
# 92 shows the incoming call, 93 opens the response list in this fixture.
GROUPS = {
    "system": [
        ("Quick panel", "48"),
        ("Charging", "2d"),
        ("Battery low", "2e"),
        ("Bluetooth", "98"),
    ],
    "timing": [
        ("Alarm edit", "96"),
        ("Alarm ring", "91"),
        ("Timer input", "29-0-editor"),
        ("Timer end", "1f"),
        ("Lap history", "77-0-history"),
    ],
    "health": [
        ("Heart rate", "14"),
        ("Stress", "13"),
        ("Sleep", "21"),
        ("Workout", "0c"),
    ],
    "alerts": [
        ("Incoming call", "92"),
        ("Notification", "19"),
        ("Power", "89"),
        ("PIN", "43"),
    ],
}


def compare(src):
    font = ImageFont.truetype(str(ROOT / "build/fonts/JetBrainsMono.ttf"), 15)
    results = ["screen,header,upper,middle,lower,actions,review"]
    failed = []
    with ZipFile(src / "comparison.zip", "w") as z:
        for group, entries in GROUPS.items():
            source = "alerts-reply" if group == "alerts" else group
            design = Image.open(ROOT / f"fit3/fw/media/signal-{source}.png").convert(
                "RGB"
            )
            assert design.size == (18 + 274 * len(entries), 438)
            board = Image.new("RGB", (1120, 456 * ((len(entries) + 1) // 2)), "#181f27")
            pen = ImageDraw.Draw(board)
            for j, (title, win) in enumerate(entries):
                x = 18 + j * 274
                left = design.crop((x, 18, x + 256, 420))
                path = src / (win + ".png" if "-" in win else win + "-0.png")
                with Image.open(path) as im:
                    right = im.convert("RGB")
                assert right.size == left.size == (256, 402)
                # Inspect five bands separately so the rails or shared dark
                # background cannot conceal missing text or missing controls.
                a, b = foreground(left), foreground(right)
                edges = (0, 55, 135, 242, 330, 402)
                scores = [
                    layout_score(a[u:v, 8:248], b[u:v, 8:248])
                    for u, v in zip(edges, edges[1:])
                ]
                status = "inspect" if min(scores) >= 0.9 else "blocked"
                if status == "blocked":
                    failed.append(title)
                results.append(",".join([title, *(f"{n:.3f}" for n in scores), status]))
                x, y = 16 + (j % 2) * 560, 38 + (j // 2) * 456
                if j == 4:
                    x += 280
                for n, (pic, caption) in enumerate([(left, "DESIGN"), (right, "EMU")]):
                    pos = x + 268 * n
                    pen.text(
                        (pos, y - 29),
                        title + "  /  " + caption,
                        font=font,
                        fill=["#bec8d2", "#86b7ff"][n],
                    )
                    board.paste(pic, (pos, y))
                    assert (
                        board.crop((pos, y, pos + 256, y + 402)).tobytes()
                        == pic.tobytes()
                    )
                z.write(path, "emulator/" + path.name)
            board.save(src / f"{group}.png")
            z.write(src / f"{group}.png", f"{group}.png")
        report = src / "layout.csv"
        report.write_text("\n".join(results) + "\n")
        z.write(report, report.name)
    if failed:
        raise SystemExit("Blocked pending layout review: " + ", ".join(failed))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src", type=Path)
    compare(parser.parse_args().src)
