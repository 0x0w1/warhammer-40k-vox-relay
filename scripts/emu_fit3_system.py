#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Execute AZA3 constructors, loader, native event handlers and LVGL from a built package."""

from pathlib import Path
import sys, os, struct, tempfile
from datetime import datetime, timezone
from functools import partial
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parent))
from emu_fit3_apps import extract_image, pointer, children, Screen, INK, Lang, Rig, fwd
import re


def exercise(image, lang, out, win, theme, stock=False, via_health=False):
    s = Screen(str(image), str(image.parent))
    s.seed_txt()
    e = s.e
    native_settings = 0x37 <= win <= 0x41
    if native_settings or via_health:
        # Probe only registers the display. AZA3 lv_disp_drv_register
        # (0x2c289384) leaves its RGB565 backdrop white. Settings roots
        # are transparent and use white labels. Supply a dark display
        # underneath both runs, without modifying any window or widget.
        assert e.read(s.p.disp + 42, 2) == b"\xff\xff"
        e.write(s.p.disp + 42, bytes(2))
    # Probe registers two full direct-mode buffers with a dummy LCD driver.
    # Optionally reproduce a driver's copy-forward for partial invalidation.
    # Keep the unmodified flush mode as the default for comparison.
    if os.getenv("SYNC_BUFFERS") == "1":

        def flush(em):
            desc = e.u32(em.arg(0) + 0x18)
            active = em.arg(2)
            result = s._flush(em)
            if s.last_area == (0, 0, 255, 401):
                for dest in (e.u32(desc), e.u32(desc + 4)):
                    if dest and dest != active:
                        e.write(dest, bytes(s.fb))
            return result

        e.hook(s.flush_addr, flush)

    def memset(em):
        if em.arg(2):
            assert em.arg(2) < 1000000
            e.write(em.arg(0), bytes([em.arg(1) & 255]) * em.arg(2))
        return em.arg(0)

    def memcpy(em):
        if em.arg(2):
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

    if win == 0x91:
        now = int(datetime(2026, 12, 14, 6, 30, tzinfo=timezone.utc).timestamp())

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

    half = int(os.getenv("CLOCK12", "0"))
    save = struct.pack("<I4BI", 0x33465744, theme, half, 0, 0, 0)
    store = SimpleNamespace(e=e, files={"/user/dw_face.sav": save}, writes=[])
    for addr, fn in [
        (0x2C0C575C, Rig._fopen),
        (0x2C142DCC, Rig._fread),
        (0x2C142C24, Rig._fclose),
    ]:
        e.hook(addr, partial(fn, store))
    if stock and not via_health:
        e.w32(0x200FB4E4 + 16 * 48 + 20, 0xD3A70001)
    e.uc.mem_map(0x3CE65000, 8192)
    e.uc.mem_map(0x3CEAD000, 0xC000)
    # ASCII byte offsets in the English long-label wrapping fixtures.
    e.hook(0x200006C0, lambda em: em.arg(1))
    e.hook(0x20000680, lambda em: min(len(em.cstr(em.arg(0))), em.arg(1)))
    e.w32(0x200F7368, 0x2C2974F9)
    if win == 9:
        e.stub(0x2C224D78, 8)

    e.hook(
        0x20000740, lambda em: 0 if not em.arg(1) or not em.u32(em.arg(1)) else prev(em)
    )

    def prev(em):
        pos = em.u32(em.arg(1)) - 1
        em.w32(em.arg(1), pos)
        return em.u8(em.arg(0) + pos)

    for ad in [
        0x200F7318,
        0x200F755C,
        0x200F7460,
        0x200FA93C,
        0x200F7314,
        0x200F74EC,
        0x200F73F0,
        0x200F7334,
        0x200FA9FC,
        0x200FA8FC,
        0x200FAA1C,
        0x200F7364,
    ]:
        e.w32(ad, 0x2C2974F9)
    for ad in [
        0x2C0EB4A0,
        0x2C0C76A8,
        0x2C0CE354,
        0x2C0EB2C8,
        0x2C0CB8A8,
        0x2C0ED22C,
        0x2C0EAF24,
        0x2C0EB2B4,
        0x2C0FAF20,
    ]:
        e.stub(ad)
    e.stub(0x2C2974FC, 0xFFFFFFFF)
    e.w32(0x200F73B8, 0x2C2974FD)
    e.w32(0x2010A188, 1)
    e.stub(0x2C0E6EF4, 1)

    def store_read(em):
        if em.arg(0) == 0x30:
            e.write(em.arg(1) + 20, struct.pack("<f", 68.0))
        return 0

    e.hook(0x2C0EAEEC, store_read)
    # No persistent workout widget pool is installed in the emulator.
    if win == 9:
        e.stub(0x2C19226C)

    def notice(em):
        buf = em.arg(0)
        e.write(buf, bytes(1384))
        if win == 0x91:
            e.w32(buf + 280, 77)
            e.write(buf + 288, bytes([1, 5]))  # alarm ID and snooze interval
        elif win == 0x1F:
            e.w32(buf + 280, 77)
            e.w32(buf + 288, 600)
        elif win == 0x20:
            e.w32(buf + 280, 77)
            e.write(buf + 288, struct.pack("<Q", 600000))
            e.write(buf + 304, b"\x01")
            e.write(buf + 328, struct.pack("<Q", 276000))
        else:
            e.write(buf + 280, b"Alex\0")
        return 1

    if win in (0x1F, 0x92, 0x93, 0x91, 0x9F, 0x20):
        e.hook(0x2C0ED22C, notice)
    # AZA3 detail takes a group ID, while the icon popup takes a pointer
    # to it. A null argument requests immediate closure of both windows.
    # Supply one type-35 text record via the inbox services, never via UI labels.
    arg = 0
    # Theme 3 replays the popup and the call with Hangul: the VOX glyph file draws it.
    korean = theme == 3 and not stock and win in (0x19, 0x92)
    note_title, note_body, note_app = ("김민지", "도착했어 ok 지금 역 앞에서 기다리고 있어", "카카오톡") if korean else ("Alex Kim", "See you at the station at 8.", "KakaoTalk")
    opened = []
    fs_open = s._fs_open
    e.hook(0x2C28C544, lambda em: opened.append(e.cstr(em.arg(1))) or fs_open(em))
    if win in (0x18, 0x19):
        record = bytearray(0x568)
        record[0] = 35
        struct.pack_into("<I", record, 0x118, 777)
        struct.pack_into("<I", record, 0x124, 123)
        for offset, data in (
            (0x1B8, note_title.encode()),
            (0x25A, note_body.encode()),
            (0x47C, note_app.encode()),
        ):
            record[offset : offset + len(data)] = data

        def receive(em):
            if em.arg(4):
                e.write(em.arg(4), b"\x01")
            if em.arg(3):
                return 0
            e.write(em.arg(0), record)
            return 1

        def newest(em):
            e.write(em.arg(0), record)
            return 1

        e.hook(0x2C0ED1F8, receive)
        e.hook(0x2C0ED22C, newest)
        e.stub(0x2C0EB470)
        e.uc.mem_map(0x3CF1C000, 8192)
        arg = 777
        if win == 0x19:
            arg = e.alloc(4)
            e.w32(arg, 777)
    if win in (0x0C, 0x0E):
        # Type 4 is the stock walking entry (resource 2583). Native and
        # custom controls read the same session snapshot, not daily steps.
        e.stub(0x2C0F66FC, 4)
        e.stub(0x2C185972, 4)
        state = [1]
        e.hook(0x2C18597A, lambda em: state[0])
        sample = [1934, 2480, 108, 3306] if win == 0x0C else [900, 1050, 0, 0]
        e.stub(0x2C185976, 2)
        if win == 0x0E:
            e.stub(0x2C185972, 1)
            e.stub(0x2C184C30, 1)
            # Suppress only AZA3's 42,004-byte training history buffer.
            # The screen module must still use Screen's normal heap.
            e.hook(0x2C0EB00C, lambda em: 0 if em.arg(0) == 42004 else s._malloc(em))

        def walk(em):
            e.write(em.arg(0), bytes(348))
            sec, metres, bpm, steps = sample
            e.write(em.arg(0) + 220, struct.pack("<IIIB", sec, 0, metres, bpm))
            e.w32(em.arg(0) + 260, steps)
            return 1

        e.hook(0x2C1859D0, walk)
    if win == 0x21 and theme != 5:
        # Native sleep chart buffers and a synchronized local sleep record.
        e.uc.mem_map(0x3cedd000,0x40000)
        stages=[2,3,1,2,1,3,3,2,1,0,2,2,1,2,1,1,3,2,2,1,0,1]
        def rest(em):
            data=bytearray(em.arg(2))
            if em.arg(0)==542:
                data[6]=1
                struct.pack_into("<II",data,48,now-111780,now-84900)
                data[68]=1
                struct.pack_into('<I',data,72,448)
                data[76]=82
                data[90]=len(stages)
                for i,level in enumerate(stages):
                    struct.pack_into("<HII",data,91+i*10,40001+level,now-111780+i*26880//22,now-111780+(i+1)*26880//22)
            e.write(em.arg(1),bytes(data))
            return 1
        e.hook(0x2c0cb8a8,rest)
    if win == 0x1E:
        # AZA3 preset manager reads the second half of the 48-byte store.
        presets = struct.pack("<12I", *([0] * 6 + [30, 60, 120, 300, 600, 0]))
        e.hook(0x2C0E79A8, lambda em: e.write(em.arg(0), presets) or 1)
    if win == 0x48:
        # The quick-panel service supplies a shortcut order and 30..255 brightness.
        # Run the stock Display quantizer. Only stub settings I/O and phone sync.
        levels, synced = [192], []
        e.hook(0x2C0E4570, lambda em: levels[-1])
        e.stub(0x2C0E4150, 0)
        e.hook(0x2C0E4520, lambda em: levels.append(em.arg(0)) or 0)
        e.hook(0x2C1B2240, lambda em: synced.append(em.arg(0)) or 0)
        e.hook(
            0x2C0E80CA,
            lambda em: e.write(em.arg(0), bytes([6, 1, 2, 3, 4, 5, 6]) + bytes(17))
            or 1,
        )
    if win == 0x92:

        def call_record(em):
            notice(em)
            e.w32(em.arg(0) + 280, 77)
            e.write(em.arg(0) + 432, ("엄마" if korean else "Alex Kim").encode() + b"\0")
            return 1

        e.hook(0x2C0ED22C, call_record)
    if win == 0x96:
        # Existing alarm in the native edit buffer. Sunday is bit zero.
        if theme in (2,3):
            e.stub(0x2C0E8C8C,1)
        e.write(0x20114B24 + 17, bytes([23, 59, 0x3E]) if theme==2 else bytes([6, 30, 0x3E]))
    if via_health:
        # Exercise an actual summary tap, intercepting only WM dispatch.
        # Both sides start with the same summary and input timing.
        open_health = e.u32(0x2C3B421C + 8 * 48)
        summary = e.call((open_health | 0x20000000) & ~1, 0, 0, 0, 0, max_insns=30000000)
        e.w32(0x200FB4E4 + 8 * 48 + 16, summary)
        s.show(summary)
        routes = []
        e.hook(0x2C225DDC, lambda em: routes.append(em.arg(1)) or 0)
        touch = pointer(s)
        y = {0x13:317, 0x14:267, 0x32:103}[win]
        touch(108,y)
        touch(108,y,0)
        assert routes == [win], routes
    create = e.u32(0x2C3B421C + win * 48)
    if via_health and stock:
        e.w32(0x200FB4E4 + 16 * 48 + 20, 0xD3A70001)
    root = e.call((create | 0x20000000) & ~1, arg, 0, 0, 0, max_insns=19000000)
    e.w32(0x200FB4E4 + 48 * win + 16, root)
    e.call(0x2C2782A8, root)

    e.call(0x2C275B16, root)
    # AZA3 alert animation darkens the edges at 720 ms. Sample the lit phase.
    import zlib

    pulse_frame = int(os.getenv("PULSE_FRAME", "0"))
    frames = []
    settings_frames = []
    for frame in range(17 if win in (0x1F, 0x20, 0x91, 0x92, 0x9F) else 12):
        if (
            frame == int(os.getenv("BAT_FRAME", "0"))
            and not stock
            and win in (0x2D, 0x2E)
        ):
            # Feed the same native percent label used by the charging service.
            # Neither the overlay nor its gauges are written by the harness.
            src = children(e, root)[2 if win == 0x2D else 1]
            overlay = children(e, root)[-1]
            value = children(e, overlay)[2]
            buf = e.alloc(8)
            pct = (
                (68, 100, 0, 9, 50, 99)[theme]
                if win == 0x2D
                else (9, 0, 1, 3, 5, 10)[theme]
            )
            msg = f"{pct}%"
            e.write(buf, msg.encode() + b"\0")
            e.call(0x2C28E98C, src, buf)
        if win == 0x14 and not stock and not via_health and frame == pulse_frame:
            parent = children(e, root)[0]
            e.call(0x2C28E98C, children(e, parent)[1], e.put_cstr("72"))
        s.settle(1)
        if native_settings or via_health:
            settings_frames.append(bytes(s.fb))
        body = b"".join(s.fb[y * 512 + 32 : y * 512 + 480] for y in range(58, 390))
        frames.append((zlib.crc32(body), body == body[:2] * (len(body) // 2)))
    if via_health:
        assert len(settings_frames) == 12 and not any(blank for _,blank in frames), frames
        if not stock:
            s.png(str(out / f"from-health-{win:02x}-{theme}.png"),1)
        return settings_frames
    if not stock:
        (out / f"{win:02x}-{theme}.frames").write_text(
            "".join(f"{crc:08x} {int(blank)}\n" for crc, blank in frames)
        )
        if win in (0x2D, 0x2E, 0x14, 0x43, 0x98):
            assert not any(blank for _, blank in frames), (win, frames)
            if win not in (0x2D, 0x2E) and not (win == 0x14 and pulse_frame):
                assert len(set(frames)) == 1, (win, frames)
    assert root
    ink = 0xFBAE if win == 0x2E else INK[theme]

    def pixel(x, y):
        return struct.unpack_from("<H", s.fb, (y * 256 + x) * 2)[0]

    if not stock:
        s.png(str(out / f"{win:02x}-{theme}.png"), 1)
    if win in (0x0C, 0x0E, 0x1E, 0x20, 0x18, 0x19, 0x32):

        def labels(parent):
            for child in children(e, parent):
                if e.u32(child) == 0x2C388A94:
                    yield e.cstr(e.call(0x2C28DF00, child)).encode("latin1").decode("utf-8", "replace")
                else:
                    yield from labels(child)

        content = list(labels(root))
        expected = {
            0x0C: {"32:14", "2.48", "Steps", "km", "108", "3306"},
            0x0E: {"Distance", "km", "Save"},
            0x32: {"Steps", "Distance", "km", "Calories"},
            0x1E: {"30", "secs", "1", "2", "5", "10", "mins"},
            0x20: {"00:00", "10m "},
        }
        assert expected.get(win, {note_title}) <= set(content), (win, content)
    if win in (0x18, 0x19):
        if not stock:
            assert note_body in content, content
            if win == 0x19:
                assert {note_app, note_app[0], "OPEN", "NOTIFICATION"} <= set(content), content
                assert any(p.endswith("dw_hg.bin") for p in opened) == korean, opened
                # The passive preview must leave OPEN to the stock popup.
                parent = children(e, root)[0]
                assert e.u32(parent + 36) & 2
                overlay = children(e, parent)[-1]
                assert not e.u32(overlay + 36) & 2
                assert not any(e.u32(c + 36) & 2 for c in children(e, overlay))
                routes = []
                e.stub(0x2C0E7538, 0)  # unlocked
                e.hook(
                    0x2C225DDC, lambda em: routes.append((em.arg(1), em.arg(2))) or 0
                )
                e.call(0x2C27D8FC, parent, 7, 0)
                assert routes == [(0x18, 777)], routes
                print("PASS OPEN -> detail for the same group", flush=True)
        elif win == 0x18:
            assert any(v.startswith("See you at the station at 8.") for v in content)
    assert (pixel(17, 5) == ink) == (not stock and not native_settings), (win, theme, stock, pixel(17, 5))
    if not stock:
        if win == 0x2D:
            assert (pixel(4, 288) == ink) == (pct > 0) and (pixel(4, 117) == ink) == (
                pct > 90
            )
        if win in (0x2D, 0x2E):
            assert e.cstr(e.call(0x2C28DF00, value)) == msg, (win, pct)
            clock_label = children(e, overlay)[1]
            assert e.cstr(e.call(0x2C28DF00, clock_label)) == (
                "09:15" if half else "21:15"
            )
            assert (
                sum(pixel(115, 218 - 12 * j) == ink for j in range(7))
                == (pct * 7 + 99) // 100
            ), (win, pct, [hex(pixel(115, 218 - 12 * j)) for j in range(7)])
            assert (
                sum(pixel(4, 288 - 19 * j) == ink for j in range(10)) == (pct + 9) // 10
            ), (win, pct, [hex(pixel(4, 288 - 19 * j)) for j in range(10)])
        if win == 0x89:
            for i, cy in enumerate((132, 286)):
                target = children(e, root)[2 * i]
                assert e.u32(target + 36) & 2, "native power button inactive"
                x, y, r, b = struct.unpack("<4i", e.read(target + 20, 16))
                assert (x, y, r, b) == (85, cy - 43, 170, cy + 42), (x, y, r, b)
        if win == 0x13:
            parent = children(e, children(e, children(e, root)[0])[0])[0]
            button = children(e, parent)[3]
            assert e.u32(button + 36) & 2 and pixel(24, 290) == ink
            breath = children(e, parent)[-1]
            assert e.u32(breath + 36) & 2
            score = children(e, parent)[-2]

            def label_text(obj):
                return e.cstr(e.call(0x2C28DF00, obj))

            assert label_text(score) == "38"
            for stamp, reading, expected in [
                (0, 0, "--"),
                (1234, 0, "0"),
                (1234, 100, "100"),
                (1234, 38, "38"),
            ]:
                e.write(0x20108A3C, struct.pack("<IhB", stamp, 540, reading))
                s.settle(10)
                assert label_text(score) == expected and pixel(24, 290) == ink
            e.call(0x2C27D8FC, breath, 4, 0)
            s.settle(3)
            pos = struct.unpack("<4i", e.read(parent + 20, 16))
            assert pos[1] <= -300, ("Breathe did not reveal native controls", pos)
        if win == 0x14:
            assert pixel(48, 284) == ink and pixel(25, 358) == ink
            source = children(e, parent)[1]
            display = children(e, parent)[-1]
            for reading in ("72", "108", "--", "72"):
                e.call(0x2C28E98C, source, e.put_cstr(reading))
                for step in range(3):
                    s.settle(1)
                    assert (
                        pixel(48, 284) == ink
                        and pixel(25, 358) == ink
                        and pixel(17, 5) == ink
                    ), (reading, step)
                assert e.cstr(e.call(0x2C28DF00, display)) == reading
            assert e.u32(children(e, parent)[3] + 36) & 2
        if win in (0x13, 0x14):
            if win == 0x13:
                e.call(0x2C27BE64, root, 0, 0)
                s.settle(4)
            touch = pointer(s)
            y = 295 if win == 0x13 else 355
            touch(110, y)
            touch(110, y, 0)
            s.settle(3)
            def measure_labels(node):
                for child in children(e, node):
                    if e.u32(child) == 0x2C388A94:
                        yield e.cstr(e.call(0x2C28DF00, child))
                    else:
                        yield from measure_labels(child)
            status = list(measure_labels(root))
            assert "Preparing..." in status, status
            print("PASS measurement preparation", hex(win), flush=True)
        if win == 0x43:
            for j, key in enumerate(children(e, root)[3:13]):
                x, y, r, b = struct.unpack("<4i", e.read(key + 20, 16))
                assert (x, y, r - x + 1, b - y + 1) == (
                    9 + 82 * (1 if j == 9 else j % 3),
                    73 + 80 * (j // 3),
                    74,
                    70,
                )
                assert e.cstr(e.call(0x2C28DF00, children(e, key)[0])) == str(
                    (j + 1) % 10
                )
        if win == 0x98:
            assert pixel(25, 358) == ink and pixel(128, 155) == 0xFBAE
        if win == 0x48:
            assert pixel(114, 398) == ink
            panel = children(e, root)[-1]
            body = children(e, panel)
            assert e.cstr(e.call(0x2C28DF00, body[2])) == "68%"
            assert e.cstr(e.call(0x2C28DF00, body[-1])) == "LINKED"
            assert pixel(177, 316) == 0xFFFF or pixel(177, 316) > 0xDF00
            routes = []
            e.hook(0x2C225DDC, lambda em: routes.append((em.arg(1), em.arg(2))) or 0)
            for key in body[3:9]:
                assert e.u32(key + 36) & 2
                e.call(0x2C27D8FC, key, 4, 0)
            assert routes == [
                (54, 0),
                (137, 0),
                (56, 0),
                (55, 0),
                (58, 1),
                (144, 0),
            ], routes
            routes.clear()
            touch = pointer(s)
            touch(145, 316)
            touch(145, 316, 0)
            assert levels == [192, 130] and synced == [5], (levels, synced)
            for x, expected in [(145,130),(180,205),(245,255),(100,80),(38,30)]:
                touch(x,316)
                assert levels[-1] == expected, levels
            touch(38,316,0)
            assert synced == [5, 1] and not routes, (synced, routes)
            touch(40, 316)
            touch(40, 316, 0)
            assert synced == [5, 1] and not routes
            for step in range(10):
                x = 72 + round(step * 147 / 9)
                touch(x, 316)
                touch(x, 316)
                s.settle(2)
                assert levels[-1] == 30 + 25 * step
                marker = children(e, body[9])[-1]
                assert e.u32(marker + 20) == 65 + step * 147 // 9
            touch(219, 316, 0)
            assert levels[-10:] == list(range(30, 256, 25)), levels
            assert synced == [5, 1, 10] and not routes
            assert not e.u32(panel + 36) & 1
            levels.append(30)
            s.settle(10)
            assert e.u32(marker + 20) == 65
            levels.append(255)
            e.stub(0x2C0E6EF4, 0)
            s.settle(10)
            assert e.cstr(e.call(0x2C28DF00, body[-1])) == "OFFLINE"
            assert pixel(219, 316) > 0xDF00
            e.call(0x2C27D8FC, body[0], 4, 0)
            assert not e.u32(panel + 36) & 1
            print(
                "PASS quick routes, 10 brightness steps, drag and sync, disconnect and protected panel", flush=True
            )
    if win in (0x1F, 0x91) and not stock:
        panel = children(e, root)[-1]
        keys = children(e, panel)[-2:]
        actions = []

        def trace(addr):
            def record(em):
                actions.append((addr, em.arg(0)))
                return 0

            return record

        for addr in (
            0x2C0EBB00,
            0x2C225DDC,
            0x2C142524,
            0x2C15674C,
            0x2C1736DE,
            0x2C1739E0,
            0x2C1767B0,
        ):
            e.hook(addr, trace(addr))
        e.stub(0x2C0E7538, 0)
        index = theme % 2
        key = keys[index]
        assert e.u32(key + 36) & 2
        caption = e.cstr(e.call(0x2C28DF00, children(e, key)[0]))
        assert caption == (
            "STOP" if not index else "SNOOZE" if win == 0x91 else "RESTART"
        )
        e.call(0x2C27D8FC, key, 4, 0)
        assert (0x2C0EBB00, 77) in actions and (0x2C225DDC, 3) in actions, actions
        assert ((0x2C1736DE, 600) in actions) == (win == 0x1F and index == 1), actions
        assert any(addr == 0x2C15674C for addr, _ in actions) == (
            win == 0x91 and index == 1
        ), actions
        print("PASS", caption, flush=True)
    if win == 0x21 and not stock and theme != 5:
        overlay = children(e, root)[-1]
        lines = [e.cstr(e.call(0x2C28DF00, c)) for c in children(e, overlay)
                 if e.u32(c) == 0x2C388A94]
        assert {"SLEEP", "7h 28m", "23:12 - 06:40", "Sleep stages"} <= set(lines), lines
        for i, level in enumerate(stages):
            assert pixel(23 + i*10, 259 + level*22) == [0xf77c, 0x66d8, ink, 0x6318][level], (i, level, hex(pixel(23+i*10,259+level*22)))
        e.call(0x2C27D8FC, overlay, 4, 0)
        assert e.u32(overlay + 36) & 1
    if win == 0x0C and not stock:
        panel = children(e,root)[-1]
        button = children(e,panel)[-1]
        assert e.u32(button+36)&2
        def visible():
            return set(labels(panel))
        assert {"32:14","2.48 km","108 bpm","3,306","PAUSE"} <= visible(), visible()
        # Execute AZA3 pause and resume, replacing hardware callbacks and
        # the asynchronous transport only. A failed pause must not change UI.
        events = []
        e.stub(0x2C0EA8A8,4)
        e.stub(0x2C0EAA04,2)
        e.hook(0x2C0EAB60,lambda em:state[0])
        e.hook(0x2C0EAB20,lambda em:state.__setitem__(0,em.arg(0)) or 0)
        for addr in (0x2C0F7D48,0x2C0CE33C,0x2C0F7C7C,0x2C0F45FC,0x2C0F81A0,
                     0x2C0EAB94,0x2C0FC4C8,0x2C0CE528,0x2C0CEC10):
            e.stub(addr)
        for offset in (16,20):
            addr=0x2C297400+offset
            e.w32(0x200F73FC+offset,addr|1)
            e.hook(addr,lambda em,k=offset:events.append((k,em.arg(0))) or int(len(events)>1))
        def tap():
            e.call(0x2C27D8FC,button,4,0)
            s.tick+=1000
            s.settle(3)
        tap()
        assert state[0]==1 and "PAUSE" in visible()
        sample[:]=[3601,3010,0,4021]
        tap()
        assert state[0]==2 and {"01:00:01","3.01 km","--","4,021","RESUME"} <= visible(),visible()
        tap()
        assert state[0]==3 and "PAUSE" in visible()
        tap()
        assert events==[(16,4),(16,4),(20,4),(16,4)],events
        heading=children(e,panel)[0]
        e.call(0x2C27D8FC,heading,4,0)
        assert not e.u32(panel+36)&1
        e.call(0x2C27D8FC,heading,5,0)
        assert e.u32(panel+36)&1, "workout end inaccessible"
        print("PASS walking, rejected pause, pause, resume and pause again",flush=True)
    if win == 0x96:
        # Exercise both stages of AZA3 editing. Intercept only persistence.
        writes = []
        e.hook(0x2C156096, lambda em: writes.append(e.read(em.arg(0), 4)) or 1)
        expected = [6, 30, 0x3E]
        if stock:
            for action in ("Next", "Save"):
                key = children(e, root)[-1]
                assert e.cstr(e.call(0x2C28DF00, children(e, key)[0])) == action
                assert e.u32(key + 36) & 2 and not writes
                e.call(0x2C27D8FC, key, 7, 0)
                s.settle(5)
        else:
            panel = children(e, root)[-1]
            heading=children(e,panel)[0]
            e.call(0x2C27D8FC,heading,4,0)
            assert not e.u32(panel+36)&1
            digits = children(e,panel)[3:9]
            wheels = children(e,panel)[9:11]
            buttons = children(e,panel)[11:]
            assert len(wheels)==2 and len(buttons)==8
            touch=pointer(s)
            def move(col,y,down=1):
                assert e.u32(wheels[col]+36)&0x2002 == 0x2002 and not writes
                touch(79+98*col,y,down)
                s.settle(1)
            def press(i):
                if i<6:
                    for down in (1,0):
                        move(i//3,112+60*(i%3),down)
                else:
                    key=buttons[i-6]
                    assert e.u32(key + 36) & 2 and not writes
                    e.call(0x2C27D8FC,key,4,0,max_insns=19000000)
                    s.settle(3)
            def values():
                return [int(e.cstr(e.call(0x2C28DF00,digits[i]))) for i in (1,4)]
            initial=values()
            for dy in (-60,60):
                for i in range(5):
                    touch(79,172+i*dy//4)
                touch(79,172+dy,0)
                assert values()==[(initial[0]+int(dy<0))%24,initial[1]],values()
            for col,n in enumerate((24,60)):
                mid=digits[1+3*col]
                y=e.u32(mid+24)
                for distance,steps in ((-22,0),(-99,2),(99,-2)):
                    move(col,172)
                    move(col,172+distance)
                    assert e.u32(mid+24)==y+distance+60*steps
                    # A full redraw must not erase stale fragments of moving digits.
                    frame=bytes(s.fb)
                    s.png(str(out / f"wheel-{theme}-{col}-{distance}.png"),1)
                    e.call(0x2C2782A8,root)
                    s.settle(1)
                    assert bytes(s.fb)==frame,(theme,col,distance,"wheel residue")
                    move(col,172+distance,0)
                    expected_values=initial.copy()
                    expected_values[col]=(initial[col]+max(steps,0))%n
                    assert values()==expected_values and e.u32(mid+24)==y,values()
            print("PASS alarm drag, snap, independent columns and no duplicate tap",flush=True)
            if theme==2:
                press(2)
                press(5)
                for i in range(6,11):
                    press(i)
                expected = [0,0,0]
            elif theme==5:
                for col,dy in enumerate((-65,61)):
                    move(col,172)
                    move(col,172+dy)
                    move(col,172+dy,0)
                press(12)
                expected = [7, 29, 0x3F]
            elif theme==3:
                for _ in range(7):
                    press(2)
                expected = [13,30,0x3E]
            elif theme:
                press(2)
                press(3)
                press(12)
                expected = [7, 29, 0x3F]
            press(13)
        assert len(writes) == 1 and writes[0][1:] == bytes(expected), writes
        print("PASS alarm save",expected,flush=True)
    if win == 0x92 and not stock:
        incoming = children(e,root)[-1]
        keys = children(e,incoming)[-2:]
        assert e.cstr(e.call(0x2C28DF00,children(e,incoming)[4])).encode("latin1").decode() == ("엄마" if korean else "Alex Kim")
        assert any(p.endswith("dw_hg.bin") for p in opened) == korean, opened
        clicks = []
        e.hook(0x2C10F2F0,lambda em:clicks.append("reject") or 0)
        e.hook(0x2C0EBB00,lambda em:clicks.append(("dismiss",em.arg(0))) or 0)
        e.hook(0x2C225DDC,lambda em:clicks.append((em.arg(0),em.arg(1))) or 0)
        assert all(e.u32(k+36)&2 for k in keys)
        e.call(0x2C27D8FC,keys[theme%2],4,0)
        if theme%2:
            assert clicks == [(2,147)], clicks
        else:
            assert clicks == ["reject",("dismiss",77),(3,0xffffffff)],clicks
        print("PASS call route",clicks,flush=True)
    print("PASS", hex(win), "stock" if stock else theme, flush=True)
    return settings_frames


def main(pkg, out):
    package = fwd.Package.load(pkg)
    lang = Lang(package.raw("/nand/system/font/language_en_rUS.res"))
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        image = Path(folder) / "main.bin"
        extract_image(package, image)
        entries = Path(__file__).resolve().parents[1] / "fit3/fw/signal.def"
        ids = re.findall(r"^(?:SIGNAL|STOCK)_WINDOW\(0x([0-9a-f]+),", entries.read_text(), re.M)
        for w in os.getenv("WINS", " ".join(ids)).split():
            assert w in ids
            if w in ("13", "14", "32"):
                for t in os.getenv("THEMES", "0 stock").split():
                    if t == "stock":
                        continue
                    args = image, lang, out, int(w,16), int(t)
                    actual = exercise(*args, via_health=True)
                    assert actual == exercise(*args, stock=True, via_health=True), (w, t)
                    print("PASS native health detail", w, t, flush=True)
            reference = None
            for label in os.getenv("THEMES", "0 stock").split():
                frames = exercise(
                    image,
                    lang,
                    out,
                    int(w, 16),
                    0 if label == "stock" else int(label),
                    label == "stock",
                )
                # Compare the entire framebuffer, including edge decorations,
                # across all themes and stock, starting at the first refresh.
                if frames:
                    if reference is None:
                        reference = frames
                    assert frames == reference, (w, label, "settings overlay")


if __name__ == "__main__":
    main(*sys.argv[1:])
