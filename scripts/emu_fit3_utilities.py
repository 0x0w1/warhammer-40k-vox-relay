#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute AZA3 constructors, loader, native event handlers and LVGL from a built package."""

from pathlib import Path
import sys, os, struct, tempfile
from datetime import datetime, timezone
from functools import partial
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emu_fit3_apps import extract_image, check_swipe, pointer, Screen, children, A, Lang, Rig, fwd

APPS = {
    43: "WORLD CLOCK",
    140: "CALCULATOR",
    78: "CALENDAR",
    71: "CAMERA",
    8: "HEALTH",
    54: "SETTINGS",
    144: "ALARM",
}


def exercise(image, lang, out, win, theme, stock=False):
    s = Screen(str(image), str(image.parent))
    s.seed_txt()
    e = s.e

    def memset(em):
        if em.arg(2):
            assert em.arg(2) < 1000000
            e.write(em.arg(0), bytes([em.arg(1) & 255]) * em.arg(2))
        return em.arg(0)

    def memcpy(em):
        e.write(em.arg(0), e.read(em.arg(1), em.arg(2)))
        return em.arg(0)

    e.hook(0x2C2BC330, lambda em: e.alloc(em.arg(1) * em.arg(2), 0))
    e.hook(0x2C2AE4DC, lambda em: e.alloc(em.arg(1)))
    e.hook(0x2C2BD8F8, memset)
    for addr in (0x2C2980, 0x2C2BE678):
        e.hook(addr, memcpy)
    e.hook(
        0x2C2138CC,
        lambda em: e.put_cstr(
            lang.string(em.arg(0)) if em.arg(0) < len(lang.idt) else "?"
        ),
    )
    for addr in (
        0x2C141054,
        0x2C0CB598,
        0x2C0EA3C8,
        0x2C0FF4F8,
        0x2C0CB698,
        0x2C140E74,
        0x2C1098C0,
        0x2C0EAEEC,
        0x2C1413E4,
        0x2C0E477C,
        0x2C0CF7CC,
        0x2C0CF7D8,
        0x2C0E4358,
        0x2C0D3E64,
        0x2C0E89C4,
        0x2C0E8354,
        0x2C0C4424,
        0x2C224D78,
        0x2C0C95BC,
        0x2C0C85D8,
        0x2C0C9904,
        0x2C0C9920,
        0x2C0C9F00,
        0x2C2974F8,
        0x2C224D3C,
        0x2C224F2C,
        0x2C0E4484,
        0x2C142584,
        0x2C119B68,
        0x2C0CF3D0,
    ):
        e.stub(addr)
    e.w32(0x200F730C, 0x2C2974F9)
    e.stub(0x2C0FF574, 1)
    e.stub(0x2C0E6EF4, int(win == 71))
    e.stub(0x2C0CB900, 540)
    e.stub(0x2C0CF38C, 72)
    e.write(0x20108A3C, struct.pack("<IhB", 1234, 540, 38))
    now = int(datetime(2026, 12, 14, 21, 15, tzinfo=timezone.utc).timestamp())

    def clock(ptr, value):
        date = datetime.fromtimestamp(value, timezone.utc)
        e.write(
            ptr,
            struct.pack(
                "<9I",
                0,
                date.second,
                date.minute,
                date.hour,
                date.day,
                date.month,
                date.year,
                date.isoweekday() % 7,
                0,
            ),
        )
        return 0

    e.hook(0x2C0CB8F4, lambda em: clock(em.arg(0), now))
    e.hook(0x2C0CBBBC, lambda em: clock(em.arg(1), em.arg(0)))
    e.stub(0x2C0CBA4C, now)

    def calendar(em):
        day = em.arg(4) // 86400
        delta = day - now // 86400
        events = [(14, "Team sync")] if delta in (-11, -5, 0, 4, 9) else []
        if not delta:
            events.append((17, "Weekly planning"))
        e.write(em.arg(3), bytes([len(events)]))
        index = em.arg(2)
        if not em.arg(1) or index >= len(events):
            return 0
        hour, title = events[index]
        start = day * 86400 + hour * 3600 + 1800
        e.w32(em.arg(0) + 472, start)
        e.w32(em.arg(0) + 476, start + 3600)
        e.write(em.arg(0) + 16, title.encode() + bytes(1))
        return 1

    e.hook(0x2C0C4550, calendar)
    alarms = [
        bytearray([i + 1, h, m, mask, on]) + bytearray(23)
        for i, (h, m, mask, on) in enumerate(
            [(6, 30, 62, 1), (8, 0, 65, 1), (21, 30, 0, 0)]
        )
    ]

    def alarm_read(em):
        e.write(em.arg(3), bytes([len(alarms)]))
        if em.arg(2) >= len(alarms):
            return 0
        e.write(em.arg(0), bytes(alarms[em.arg(2)]))
        return 1

    e.hook(0x2C15609E, alarm_read)
    e.hook(0x2C15609A, lambda em: e.write(em.arg(0), bytes(alarms[em.arg(1) - 1])) or 1)
    e.hook(0x2C0C03F2, lambda em: alarms[em.arg(0) - 1].__setitem__(4, em.arg(1)) or 1)
    e.stub(0x2C156080, len(alarms))
    e.stub(0x2C14072C, 0)

    def city(em):
        name, h = [(b"SEOUL", 21), (b"LONDON", 12), (b"NEW YORK", 7)][em.arg(0)]
        e.write(em.arg(1) + 52, name + b"\0")
        e.write(em.arg(1) + 156, struct.pack("<IIi", h, 15, (h - 21) * 60))
        return 1

    e.hook(0x2C1EA408, city)
    e.uc.mem_map(0x3CE65000, 8192)
    base = 0x3CE65FD0
    counts = [
        0,
        0,
        0,
        0,
        0,
        24,
        145,
        526,
        1290,
        480,
        213,
        112,
        842,
        590,
        167,
        324,
        513,
        859,
        1143,
        430,
        360,
        228,
    ]
    counts[-1] += 8246 - sum(counts)
    if win == 8:
        rec = e.alloc(48)

        def step(h, v):
            e.write(
                rec,
                struct.pack("<IhH", now // 86400 * 86400 + h * 3600, 0, v) + bytes(40),
            )
            e.call(0x2C0C9F40, rec)

        for h, v in enumerate(counts):
            if v:
                step(h, v)
        assert list(struct.unpack("<24H", e.read(base + 100, 48))) == counts + [0, 0]
        e.w32(base + 628, sum(counts))
    half = int(os.getenv("CLOCK12", "0"))
    save = struct.pack("<I4BI", 0x33465744, theme, half, 0, 0, 0)
    store = SimpleNamespace(e=e, files={"/user/dw_face.sav": save}, writes=[])
    for addr, fn in [
        (0x2C0C575C, Rig._fopen),
        (0x2C142DCC, Rig._fread),
        (0x2C142C24, Rig._fclose),
    ]:
        e.hook(addr, partial(fn, store))
    if stock:
        e.w32(0x200FB4E4 + 16 * 48 + 20, 0xD3A70001)
    create = e.u32(0x2C3B4200 + win * 48 + 28)
    root = e.call((create | 0x20000000) & ~1, 0, 0, 0, 0, max_insns=30000000)
    e.w32(0x200FB4E4 + win * 48 + 16, root)

    def labels():
        return [
            e.cstr(e.call(A["label_get_text"], o))
            .encode("latin1")
            .decode("utf8", "replace")
            for o in children(e, children(e, root)[-1])
            if e.u32(o) == A["label_class"]
        ]

    def tap(key):
        header = children(e, root)[-1]
        panel = children(e, header)[3] if win in (54, 144) and key >= 20 else header
        obj = next(
            x for x in children(e, panel) if e.u32(x + 16) == key and e.u32(x + 36) & 2
        )
        e.call(A["event_send"], obj, 4, 0, max_insns=30000000)
        s.settle(4)

    def check_text(*expected):
        assert set(expected) <= set(labels()), (win, expected, labels())

    sent = []
    e.hook(0x2C225DDC, lambda em: sent.append(em.arg(1)) or 0)
    e.hook(0x2C15AF0C, lambda em: sent.append(("edit", em.arg(0))) or 0)
    if not stock:
        if win == 43:
            e.stub(0x2C14072C, 3)
            s.tick += 60000
        if win == 71:
            e.call(0x2C203E34, 1)
        s.show(root)
        if win == 78:
            s.settle(85)
        if win == 140:
            for k in (32, 33, 25, 27, 33, 28, 39):
                tap(k)

        e.call(0x2C2782A8, root)
        s.settle(6)
        bounds = struct.unpack("<4i", e.read(children(e, root)[-1] + 20, 16))
        assert bounds == (0, 0, 255, 401), (win, bounds)
        s.png(str(out / f"{win}-{theme}.png"), 1)
        check_text(APPS[win], "09:15" if half else "21:15")
        check_swipe(s,root,win,theme)
        if win == 43:
            check_text(
                "SEOUL",
                "LONDON",
                "NEW YORK",
                "UTC+9",
                "UTC+0",
                "UTC-5",
                "07:15",
                "12:15",
            )
        if win == 8:
            check_text("8,246", "82%", "72 bpm", "38", "6.18 km")
            touch = pointer(s)
            for x, y in [(55, 103), (134, 189), (185, 267), (61, 317), (188, 367)]:
                touch(x, y)
                touch(x, y, 0)
                s.settle(2)
            assert sent == [0x32, 0x32, 0x14, 0x13, 0x32], sent
            print("PASS health steps, graph, pulse, stress and distance", flush=True)
            if theme == 0:
                step(21, 155)
                assert e.u16(base + 100 + 42) == counts[-1] + 155
                e.w32(base + 628, 8401)
                s.tick += 5000
                s.settle(4)
                check_text("8,401", "84%", "6.30 km")
                e.w32(base + 628, 0)
                s.tick += 5000
                s.settle(4)
                check_text("0", "0%", "0 STEPS")
                e.w32(base + 628, 59090)
                e.write(base + 100, bytes(48))
                s.tick += 5000
                s.settle(4)
                check_text("59,090", "NO HOURLY DATA")
        if win == 140:
            check_text("128 × 24", "3,072")
            tap(20)
            check_text("0")
            # A chained operator shows the running result, not the last operand.
            for k in (32, 35, 33, 35, 34, 39):
                tap(k)
            check_text("3 + 3", "6")
        if win == 78:
            check_text("DEC 2026", "Team sync", "14:30")
            tap(13)  # event caption
            check_text("< CALENDAR", "14 DEC 2026", "Team sync", "14:30 - 15:30", "1 / 2")
            s.png(str(out / f"agenda-{theme}.png"), 1)
            tap(4)
            check_text("Weekly planning", "17:30 - 18:30", "2 / 2")
            tap(3)
            check_text("Team sync", "1 / 2")
            tap(11)
            check_text("15 DEC 2026", "NO EVENTS", "MONTH")
            assert "Team sync" not in labels()
            s.png(str(out / f"empty-{theme}.png"), 1)
            tap(1)
            check_text("CALENDAR", "DEC 2026", "NO EVENTS")
            tap(51)
            tap(51)  # selected day
            check_text("31 DEC 2026")
            tap(11)
            check_text("01 JAN 2027")
            tap(10)
            check_text("31 DEC 2026")
            tap(12)
            check_text("DEC 2026", "NO EVENTS")
            tap(12)
            check_text("DEC 2026", "Team sync")
            assert not sent, sent
            print("PASS calendar agenda, paging, year boundary and today", flush=True)
            tap(11)
            check_text("JAN 2027", "NO EVENTS")
            tap(10)
            tap(34)
            check_text("DEC 2026", "Team sync")
            # Found event days are drawn at once after a day tap, without
            # waiting for the one-day-per-tick scan again.
            s.settle(85)
            tap(35)
            dots = [o for o in children(e, children(e, root)[-1])
                    if struct.unpack("<4i", e.read(o + 20, 16))[2:] == tuple(v + 4 for v in struct.unpack("<4i", e.read(o + 20, 16))[:2])]
            assert len(dots) == 5, len(dots)
        if win == 54:
            for k in range(55, 66):
                tap(k)
            assert sent == list(range(55, 66)), sent
        if win == 144:

            def alarm_labels():
                rows = children(e, children(e, root)[-1])[3]
                return [
                    e.cstr(e.call(A["label_get_text"], o))
                    for o in children(e, rows)
                    if e.u32(o) == A["label_class"]
                ]

            assert {
                "06:30",
                "08:00",
                "09:30" if half else "21:30",
                "WEEKDAYS",
                "WEEKENDS",
                "ONCE",
            } <= set(alarm_labels())
            tap(50)
            assert alarms[0][4] == 0
            tap(1)
            assert ("edit", 0) in sent
            # With no alarms the notice is drawn above the opaque list box.
            e.call(0x2C27B164, root, max_insns=30000000)
            alarms.clear()
            e.stub(0x2C156080, 0)
            root = e.call((create | 0x20000000) & ~1, 0, 0, 0, 0, max_insns=30000000)
            e.w32(0x200FB4E4 + win * 48 + 16, root)
            s.show(root)
            e.call(0x2C2782A8, root)
            s.settle(6)
            check_text("NO LOCAL ALARMS")
            paper = struct.unpack_from("<H", s.fb, 2 * (180 * 256 + 4))[0]
            assert any(struct.unpack_from("<H", s.fb, 2 * (y * 256 + x))[0] != paper
                       for y in range(172, 189) for x in range(40, 216)), "NO LOCAL ALARMS is hidden"
        if win == 71:
            tap(20)
            assert e.u8(0x200FADC5) == 1
            tap(20)
            assert e.u8(0x200FADC5) == 0
            tap(22)
            check_text("CAMERA","OPEN VOX CAM")
            s.png(str(out/f"hint-{theme}.png"),1)
            assert not sent
            tap(21)
            assert any("119b68" in a for a, _ in e.stub_log)
        if win not in (71, 78):
            panel=children(e,root)[-1]
            e.call(A["event_send"],children(e,panel)[0],4,0)
            assert not e.u32(panel+36)&1 and APPS[win] in labels()

    else:
        assert APPS[win] not in labels()
    e.call(0x2C27B164, root, max_insns=30000000)
    print("PASS", win, theme if not stock else "stock", flush=True)


def main(pkg, out):
    package = fwd.Package.load(pkg)
    lang = Lang(package.raw("/nand/system/font/language_en_rUS.res"))
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        image = Path(folder) / "main.bin"
        extract_image(package, image)
        windows = (
            [int(x) for x in os.environ["WINS"].split()]
            if "WINS" in os.environ
            else APPS
        )
        for theme in map(int, os.getenv("THEMES", "0 1 2 3 4 5").split()):
            for win in windows:
                exercise(image, lang, out, win, theme)
        for win in windows:
            exercise(image, lang, out, win, 0, True)


if __name__ == "__main__":
    main(*sys.argv[1:])
