#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native-size layout proposals for the consolidated release. No sensor data."""

import math
from pathlib import Path
from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "fit3/fw/media"
BG = "#020708"
FG = "#f7f3e9"
M = "#a2b0c0"
A = "#76a4ff"
D = "#223954"
P = "#101c2a"
RED = "#ff7776"
OK = "#60dbc0"


@lru_cache(None)
def font(n):
    return ImageFont.truetype(str(ROOT / "build/fonts/JetBrainsMono.ttf"), n)


def txt(x, y, s, n=16, c=FG, a="mm"):
    d.text((x, y), s, font=font(n), anchor=a, fill=c)


def rect(x, y, w, h, c=P, r=0):
    d.rounded_rectangle((x, y, x + w - 1, y + h - 1), radius=r, fill=c)


def ring(x, y, r, c=A, w=2, a=0, b=360):
    d.arc((x - r, y - r, x + r, y + r), a, b, fill=c, width=w)


def line(pts, c=A, w=2):
    d.line(pts, fill=c, width=w, joint="curve")


def dot(x, y, r, c=A):
    d.ellipse((x - r, y - r, x + r, y + r), fill=c)


def button(y, s, c=A, x=15, w=226):
    rect(x, y, w, 48, c, 8)
    txt(x + w // 2, y + 24, s, 17, BG if c != P else FG)


def face(name, ink=A):
    global d, pic
    pic = Image.new("RGB", (256, 402), BG)
    d = ImageDraw.Draw(pic)
    for x in [17, 217]:
        rect(x, 5, 22, 2, ink)
        rect(x, 395, 22, 2, ink)
    for x in [3, 251]:
        rect(x, 53, 2, 22, ink)
        rect(x, 78, 2, 13, D)
        rect(x, 325, 2, 24, D)
    txt(128, 31, name, 17, ink)
    rect(15, 54, 226, 1, D)
    rect(15, 53, 28, 2, ink)
    rect(213, 53, 28, 2, ink)
    return pic


def ticks(y, r=78):
    for a in range(0, 360, 6):
        t = math.radians(a)

        def pt(v):
            return (128 + round(math.cos(t) * v), y + round(math.sin(t) * v))

        line([pt(r), pt(r - (8 if a % 30 == 0 else 3))], A if a % 30 == 0 else D, 2)


def group(name, rows, cols):
    sheet = Image.new(
        "RGB", (18 + 274 * cols, 18 + 420 * math.ceil(len(rows) / cols)), "#181f27"
    )
    for j, panel in enumerate(rows):
        sheet.paste(panel, (18 + 274 * (j % cols), 18 + 420 * (j // cols)))
    sheet.save(OUT / f"signal-{name}.png")


def link(x, y, c):
    line(
        [
            (x - 11, y + 10),
            (x + 7, y - 6),
            (x, y - 14),
            (x, y + 14),
            (x + 7, y + 6),
            (x - 11, y - 10),
        ],
        c,
        3,
    )


def cog(x, y, c):
    ring(x, y, 11, c, 3)
    dot(x, y, 3, c)
    for i in range(8):
        a = i * math.pi / 4
        line(
            [
                (x + round(r * math.cos(a)), y + round(r * math.sin(a)))
                for r in (11, 15)
            ],
            c,
            4,
        )


def moon(x, y, c):
    dot(x, y, 13, c)
    dot(x + 5, y - 5, 12, P)


def power(x, y, c):
    ring(x, y, 14, c, 3, -60, 240)
    line([(x, y - 17), (x, y)], c, 3)


def phone(x, y, c):
    line(
        [
            (x - 11, y - 12),
            (x - 12, y - 4),
            (x - 8, y + 4),
            (x, y + 11),
            (x + 11, y + 12),
        ],
        c,
        5,
    )
    line([(x - 12, y - 12), (x - 6, y - 6)], c, 6)
    line([(x + 5, y + 6), (x + 11, y + 12)], c, 6)


def sun(x, y, c):
    ring(x, y, 7, c, 2)
    for i in range(8):
        a = i * math.pi / 4
        line(
            [
                (x + round(r * math.cos(a)), y + round(r * math.sin(a)))
                for r in (10, 15)
            ],
            c,
            2,
        )


def bell(x, y, c):
    ring(x, y - 3, 10, c, 2, 180, 360)
    line(
        [
            (x - 10, y - 3),
            (x - 10, y + 4),
            (x - 13, y + 8),
            (x + 13, y + 8),
            (x + 10, y + 4),
            (x + 10, y - 3),
        ],
        c,
        2,
    )
    dot(x, y + 12, 2, c)


def check(x, y, c):
    line([(x - 9, y), (x - 3, y + 6), (x + 10, y - 7)], c, 3)


def clock(x, y, c):
    ring(x, y, 13, c)
    line([(x, y - 9), (x, y), (x + 6, y + 4)], c, 2)


def toggle(x, y, on):
    rect(x, y - 11, 41, 22, A if on else D, 11)
    dot(x + (30 if on else 11), y, 8, BG if on else M)


def pulse_wave():
    line(
        [
            (40, 284),
            (82, 284),
            (92, 271),
            (101, 294),
            (111, 252),
            (125, 304),
            (137, 284),
            (159, 284),
            (167, 276),
            (176, 284),
            (216, 284),
        ],
        A,
        3,
    )

def reply(x, y, c):
    d.rounded_rectangle((x-13,y-10,x+13,y+8),radius=4,outline=c,width=3)
    line([(x-6,y+7),(x-8,y+13),(x+2,y+7)],c,2)
    for dx in (-6,0,6):
        dot(x+dx,y-1,1,c)


def call_revision():
    # Preserve the approved source sheet. Only the unsupported answer action changes.
    ref = Image.open(OUT / "signal-alerts.png").convert("RGB")
    frame = face("INCOMING CALL")
    ticks(147,70)
    phone(128,147,FG)
    txt(128,254,"Alex Kim",25)
    txt(128,284,"Mobile",14,M)
    for x, color, icon in ((60,RED,phone),(196,OK,reply)):
        dot(x,346,30,color)
        icon(x,346,BG)
    ref.paste(frame,(18,18))
    ref.save(OUT / "signal-alerts-reply.png")


def draw():
    panels = [face("QUICK PANEL")]
    txt(17, 81, "21:15", 23, FG, "lm")
    txt(239, 81, "68%", 17, FG, "rm")
    for i, icon in enumerate((cog, power, bell, moon, sun, clock)):
        x = 49 + i % 3 * 79
        y = 148 + i // 3 * 81
        rect(x - 34, y - 34, 68, 68, P, 11)
        icon(x, y, A if i != 2 else FG)
    rect(16, 289, 224, 54, P, 9)
    sun(43, 316, A)
    rect(72, 313, 147, 6, D, 3)
    rect(72, 313, 106, 6, A, 3)
    dot(178, 316, 7, FG)
    link(91, 369, A)
    txt(139, 369, "LINKED", 13, M)
    for pct, c in [(68, A), (9, RED)]:
        panels.append(face("CHARGING" if pct > 10 else "LOW BATTERY", c))
        txt(128, 89, "21:15", 19, M)
        rect(106, 129, 44, 6, c, 2)
        rect(76, 137, 104, 102, c, 8)
        rect(80, 141, 96, 94, BG, 6)
        for j in range(7):
            rect(87, 218 - j * 12, 82, 8, c if pct > j * 100 / 7 else D)
        for j in range(10):
            for x in [4, 248]:
                rect(x, 288 - 19 * j, 4, 14, c if pct > 10 * j else D)
        txt(128, 282, f"{pct}%", 44)
        if pct > 10:
            txt(128, 347, "Charging", 17, c)
        else:
            txt(128, 347, "Connect charger", 17, c)
        rect(49, 395, 158, 3, D)
        rect(49, 395, int(pct * 1.58), 3, c)
    panels.append(face("BLUETOOTH"))
    ticks(155)
    ring(128, 155, 47, D)
    link(128, 155, A)
    line([(106, 132), (151, 177)], RED, 3)
    txt(128, 267, "Disconnected", 22)
    txt(128, 295, "from phone", 16, M)
    button(334, "OK")
    group("system", panels, 4)
    panels = [face("SET ALARM")]
    for i, (h, m) in enumerate([("05", "29"), ("06", "30"), ("07", "31")]):
        y = 112 + 60 * i
        if i == 1:
            rect(21, y - 29, 214, 57, P, 8)
        txt(79, y, h, 38 if i == 1 else 26, FG if i == 1 else M)
        txt(177, y, m, 38 if i == 1 else 26, FG if i == 1 else M)
    txt(128, 172, ":", 33, A)
    for j, s in enumerate("MTWTFSS"):
        x = 29 + j * 33
        dot(x, 289, 14, A if j < 5 else P)
        txt(x, 289, s, 15, BG if j < 5 else M)
    button(334, "SAVE")
    panels.append(face("ALARM"))
    ticks(151, 76)
    bell(128, 151, A)
    txt(128, 267, "06:30", 44)
    button(333, "STOP", P, 13, 103)
    button(333, "SNOOZE", A, 124, 119)
    panels.append(face("SET TIMER"))
    for j, s in enumerate(["HRS", "MIN", "SEC"]):
        x = 57 + j * 71
        txt(x, 106, s, 14, A)
        rect(x - 31, 168, 62, 58, P, 7)
        for i in range(3):
            txt(
                x,
                144 + i * 55,
                f"{([0,10,0][j]+i-1)%60:02}",
                34 if i == 1 else 21,
                FG if i == 1 else M,
            )
    button(333, "START")
    panels.append(face("TIMER"))
    ticks(182, 98)
    ring(128, 182, 78, A, 4)
    txt(128, 181, "00:00", 36)
    txt(128, 224, "TIME UP", 13, M)
    button(333, "STOP", P, 13, 103)
    button(333, "RESTART", A, 124, 119)
    panels.append(face("LAP HISTORY"))
    txt(128, 103, "03:42.58", 34)
    for j, t in enumerate(["01:12.18", "01:14.26", "01:16.14"]):
        y = 171 + 53 * j
        rect(15, y - 27, 226, 1, D)
        txt(16, y, "LAP 0" + str(3 - j), 15, A, "lm")
        txt(239, y, t, 19, FG, "rm")
    button(333, "BACK", P)
    group("timing", panels, 5)
    panels = [face("HEART RATE")]
    ticks(166, 88)
    txt(128, 159, "72", 54)
    txt(128, 204, "bpm", 17, M)
    pulse_wave()
    button(334, "MEASURE")
    panels.append(face("STRESS"))
    for j, c in enumerate([A, OK, "#fac75b", RED]):
        ring(128, 193, 99, c, 10, 150 + 60 * j, 206 + 60 * j)
    txt(128, 180, "38", 46)
    txt(128, 220, "Average", 17, M)
    dot(80, 111, 5, FG)
    button(273, "MEASURE")
    button(331, "BREATHE", P)
    panels.append(face("SLEEP"))
    rect(88, 79, 80, 50, P, 24)
    moon(128, 104, A)
    txt(128, 174, "7h 28m", 37)
    txt(128, 214, "23:12 - 06:40", 15, M)
    for j, v in enumerate(
        [2, 3, 1, 2, 1, 3, 3, 2, 1, 0, 2, 2, 1, 2, 1, 1, 3, 2, 2, 1, 0, 1]
    ):
        rect(19 + 10 * j, 249 + v * 22, 9, 20, [FG, OK, A, "#6163c2"][v], 2)
    txt(128, 367, "Sleep stages", 14, M)
    panels.append(face("WALKING"))
    txt(128, 116, "32:14", 46)
    txt(128, 164, "DURATION", 13, A)
    for i, (name, n) in enumerate(
        [("Distance", "2.48 km"), ("Heart rate", "108 bpm"), ("Steps", "3,306")]
    ):
        y = 211 + i * 42
        rect(14, y - 22, 228, 1, D)
        txt(16, y, name, 15, M, "lm")
        txt(240, y, n, 18, FG, "rm")
    button(334, "PAUSE")
    group("health", panels, 4)
    panels = [face("INCOMING CALL")]
    ticks(147, 70)
    phone(128, 147, FG)
    txt(128, 254, "Alex Kim", 25)
    txt(128, 284, "Mobile", 14, M)
    for x, c in [(60, 346), (196, 346)]:
        dot(x, 346, 30, RED if x == 60 else OK)
        phone(x, 346, BG)
    panels.append(face("NOTIFICATION"))
    rect(16, 85, 43, 43, "#f8d760", 10)
    txt(38, 106, "K", 23, BG)
    txt(74, 96, "KakaoTalk", 18, FG, "lm")
    txt(74, 121, "21:15", 14, M, "lm")
    rect(16, 150, 224, 1, D)
    txt(17, 189, "Alex Kim", 20, A, "lm")
    for j, m in enumerate(["See you at the", "station at 8."]):
        txt(17, 232 + j * 27, m, 19, FG, "lm")
    button(334, "OPEN", P)
    panels.append(face("POWER"))
    for y, icon, n, c in [
        (132, power, "Turn off", FG),
        (286, phone, "Emergency call", RED),
    ]:
        dot(128, y, 43, P)
        icon(128, y, c)
        txt(128, y + 64, n, 17, c)
    panels.append(face("ENTER PIN"))
    for j, s in enumerate("123456789 0 "):
        if s != " ":
            x = 46 + (j % 3) * 82
            y = 108 + j // 3 * 80
            rect(x - 37, y - 35, 74, 70, P, 8)
            txt(x, y, s, 22)
    group("alerts", panels, 4)


if __name__ == "__main__":
    import sys
    if "--call-revision" in sys.argv:
        call_revision()
    else:
        draw()


def quick_masks():
    for i, icon in enumerate((cog, power, bell, moon, sun, clock, link)):
        face("")
        icon(128, 180, A)
        area = pic.crop((108, 160, 148, 200))
        yield f"Q{i}", area.convert("L").point(lambda v: 255 if v > 64 else 0, "1")


def alert_masks():
    """Static dial strokes only. Time, captions and controls are live widgets."""
    for name, y, radius in (("BELL", 151, 76), ("END", 182, 98)):
        face("")
        ticks(y, radius)
        if name == "BELL":
            bell(128, y, A)
        else:
            ring(128, y, 78, A, 4)
        r = radius + 2
        area = pic.crop((128-r, y-r, 129+r, y+r))
        for part, color in (("MAJOR", A), ("MINOR", D)):
            target = bytes.fromhex(color[1:])
            mask = Image.new("1", area.size)
            mask.putdata([bytes(rgb) == target for rgb in area.getdata()])
            yield name + part, mask


    face("")
    ticks(147,70)
    for name,color in (("CALLMAJOR",A),("CALLMINOR",D)):
        area=pic.crop((56,75,201,220))
        mask=Image.new("1",area.size)
        mask.putdata([bytes(rgb)==bytes.fromhex(color[1:]) for rgb in area.getdata()])
        yield name,mask
    for name,icon in (("HANDSET",phone),("REPLY",reply)):
        face("")
        icon(128,180,A)
        yield name,pic.crop((108,160,148,200)).convert("L").point(lambda v:255 if v>64 else 0,"1")


def signal_masks():
    """Only decorative strokes, never sample values or interactive controls."""
    face("BLUETOOTH")
    ticks(155)
    ring(128, 155, 47, D)
    link(128, 155, A)
    line([(106, 132), (151, 177)], RED, 3)
    for name, color in (("LINK", A), ("LINKRING", D), ("CUT", RED)):
        area = pic.crop((48, 75, 209, 236))
        target = bytes.fromhex(color[1:])
        mask = Image.new("1", area.size)
        mask.putdata([bytes(rgb) == target for rgb in area.getdata()])
        yield name, mask
    face("HEART RATE")
    ticks(166, 88)
    for name, color in (("PULSE", A), ("MINOR", D)):
        area = pic.crop((38, 76, 219, 257))
        target = bytes.fromhex(color[1:])
        mask = Image.new("1", area.size)
        mask.putdata([bytes(rgb) == target for rgb in area.getdata()])
        yield name, mask
    pulse_wave()
    area = pic.crop((38, 247, 219, 310))
    yield "TRACE", area.convert("L").point(lambda v: 255 if v>64 else 0, "1")

    for j in range(4):
        face("STRESS")
        ring(128, 193, 99, A, 10, 150 + 60*j, 206 + 60*j)
        area = pic.crop((27, 92, 230, 245))
        yield f"ZONE{j}", area.convert("L").point(lambda v: 255 if v > 64 else 0, "1")
    for name, icon in (("OFF",power),("HELP",phone)):
        face("POWER")
        icon(128,132,A)
        area=pic.crop((108,112,149,153))
        yield name,area.convert("L").point(lambda v: 255 if v>64 else 0,"1")
