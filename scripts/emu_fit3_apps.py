#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the five AZA3 app constructors in a built image. No BLE or RTOS."""
import os
from functools import partial
from pathlib import Path
import struct
import sys
import tempfile
from types import SimpleNamespace

tk = Path(os.getenv("FIT3_TOOLKIT") or "~/src/fit3-toolkit").expanduser()
sys.path[:0] = [str(tk / "src" / d) for d in ("firmware", "emu", "assets")]
import fwd
from lvlang import Lang
from screenshot import Screen, children
from probe_lvgl import A
from rig import Rig

APPS = {28: "MEDIA", 34: "FIND PHONE", 74: "WEATHER", 29: "TIMER", 77: "STOPWATCH"}
INK = [0x74ff, 0xfbae, 0xedea, 0x6ed9, 0xd5b0, 0xc5f5]


def pointer(s):
    """Feed coordinates through AZA3's input timer and LVGL hit testing."""
    if hasattr(s,"touch"): return s.touch
    e=s.e
    drv=0x2013187c
    e.call(0x2c2894c8,drv)
    e.w32(drv,1)
    e.w32(drv+4,0x2c26a2a5)
    state=[0,0,0]
    def read(em):
        e.write(em.arg(1),struct.pack("<ii16xB",*state))
        return 0
    e.hook(0x2c26a2a4,read)
    dev=e.call(0x2c2894e8,drv)
    assert dev
    e.hook(0x2c279240,lambda em:dev)
    e.hook(0x2c279336,lambda em:e.read(dev+0x78,1)[0]>>4)
    def touch(x,y,down=1):
        state[:]=[x,y,down]
        s.tick+=20
        e.call(0x2c28a46c,max_insns=30000000)
    s.device=dev
    s.touch=touch
    return touch


def check_swipe(s, root, win, theme, y=21):
    """Compare each LCD strip before the next refresh can hide a stray draw."""
    e=s.e
    touch=pointer(s)
    first=bytes(s.fb)
    count=s.flushes
    def flush(em):
        result=s._flush(em)
        assert bytes(s.fb)==first, (win,theme,y,s.last_area,"swipe changed LCD")
        return result
    e.hook(s.flush_addr,flush)
    try:
        for x,down in [(18,1),(59,1),(123,1),(205,1),(228,0)]:
            e.call(0x2c2782a8,root)
            touch(x,y,down)
            assert bytes(s.fb)==first, (win,theme,x,y)
        s.settle(3)
        assert s.flushes>count and bytes(s.fb)==first
    finally:
        e.hook(s.flush_addr,s._flush)
    print("PASS swipe LCD",win,theme,y,flush=True)


def exercise(image, lang, out, win, theme, stock=False):
    s = Screen(str(image), str(image.parent))
    s.seed_txt()
    e = s.e
    # Services unavailable outside the watch. Leave the app constructors,
    # LVGL, stock input callbacks and all the loader functions executable.
    for addr in (0x2c141054, 0x2c0cb598, 0x2c0ea3c8, 0x2c0ff4f8, 0x2c0cb698,
                 0x2c140e74, 0x2c1098c0, 0x2c0eaeec, 0x2c1413e4, 0x2c1736da,
                 0x2c173764, 0x2c0ff44c, 0x2c0ff15c, 0x2c0ff506, 0x2c0ff728,
                 0x2c0ff5ac, 0x2c1736de):
        e.hook(addr, lambda em: 0)

    def memset(em):
        if em.arg(2):
            e.write(em.arg(0), bytes([em.arg(1) & 255]) * em.arg(2))
        return em.arg(0)

    def memcpy(em):
        if em.arg(2):
            e.write(em.arg(0), bytes(e.read(em.arg(1), em.arg(2))))
        return em.arg(0)

    e.hook(0x2c2bd8f8, memset)
    e.hook(0x2c2980, memcpy)  # ROM copy used by the native preset formatter
    e.hook(0x2c2138cc, lambda em: e.put_cstr(lang.string(em.arg(0))))
    # Phone, timer store and local clock fixtures. No drawing or screen
    # creation is stubbed. Execute the stock buttons in the packaged image.
    active = False
    def rtc(em):
        if active:
            e.write(em.arg(0)+8,struct.pack("<II",15,21))
        return 0
    weather = bytearray(580)
    weather[29:34]=b"SEOUL"
    weather[248:254]=b"+00:00"
    weather[221]=2
    struct.pack_into("<Ihhh",weather,224,21*3600,8,12,4)
    weather[334]=4
    for j in range(4):
        struct.pack_into("<IBxh",weather,336+j*12,(22+j)*3600,2,(7,6,6,5)[j])
    def read_weather(em):
        if not active: return 0
        e.write(em.arg(0),bytes(weather))
        e.write(em.arg(3),b"\x01")
        return 1
    signals = []
    phases = []
    volume = []
    def service(addr):
        def trace(em):
            signals.append(addr)
            phases.append(em.arg(0))
            return 0
        return trace
    for addr in (0x2c10e9fc,0x2c10ea78,0x2c1410b2,0x2c14109c,0x2c1410ce,0x2c0ff4d4,
                 0x2c0ff560,0x2c173894,0x2c142584,0x2c224f2c,0x2c0e4484,0x2c224d3c):
        e.hook(addr,service(addr))
    e.hook(0x2c0e6f70,lambda em: 1)
    e.hook(0x2c1410e4,lambda em: volume.append((em.arg(0),em.arg(1))) or 0)
    e.hook(0x2c0cb8f4,rtc)
    e.hook(0x2c1098dc,read_weather)
    e.hook(0x2c109958,lambda em: 0)
    e.hook(0x2c16e670,lambda em: em.arg(0)) # fixture city uses UTC
    e.hook(0x2c0e6ef4,lambda em: int(active))
    def read_timer(em):
        record=bytearray(48)
        # Return the duration just started, including non-ten-minute recents.
        struct.pack_into("<4IB",record,0,1,e.u32(0x201151e8) or 600,0,276,1)
        e.write(em.arg(0),bytes(record))
        return 1
    e.hook(0x2c0ff506,read_timer)
    # Timers used before. AZA3 lists them (at most five) ahead of the presets.
    recents = []
    e.hook(0x2c173764, lambda em: len(recents))
    e.hook(0x2c1737cc, lambda em: recents[em.arg(0)])
    # AZA3 draws each preset as picture 1040, a 120 px round button that only
    # the watch has. Stand in a magenta disc (the picture id in the literal pool
    # of 0x2c175e54) so a stock picture showing through our cells is caught.
    disc = b"".join(struct.pack("<HB", 0xf81f, 255) if (x-59.5)**2+(y-59.5)**2 < 3600 else bytes(3)
                    for y in range(120) for x in range(120))
    pixels, picture = e.alloc(len(disc), 0), e.alloc(16, 0)
    e.write(pixels, disc)
    e.write(picture, struct.pack("<III", 5|120<<10|120<<21, len(disc), pixels))
    assert e.u32(0x2c1761b0) == 0x2c2f20b8
    e.w32(0x2c1761b0, picture)
    save = struct.pack("<I4BI", 0x33465744, theme, theme % 2, 0, 0, 0)
    store = SimpleNamespace(e=e, files={"/user/dw_face.sav": save}, writes=[])
    for addr, fn in [(0x2c0c575c, Rig._fopen), (0x2c142dcc, Rig._fread), (0x2c142c24, Rig._fclose)]:
        e.hook(addr, partial(fn, store))
    if stock:
        e.w32(0x200fb4e4 + 16*48 + 20, 0xd3a70001)
    create = e.u32(0x2c3b4200 + win*48 + 28)
    def open_app():
        root = e.call((create | 0x20000000) & ~1, 0, 0, 0, 0, max_insns=30000000)
        e.w32(0x200fb4e4 + win*48 + 16, root)
        e.call(0x2c278d2c, root)
        return root

    root = open_app()

    def labels():
        overlay = children(e,root)[-1]
        items=children(e,overlay)
        if win==74:
            items=items+children(e,items[-1])
        return {e.cstr(e.call(A["label_get_text"],x)).encode("latin1").decode("utf-8","replace")
                for x in items if e.u32(x)==A["label_class"]}

    def picker():
        overlay = children(e, root)[-1]
        assert struct.unpack("<4i", e.read(overlay+20,16)) == (0,0,255,401)
        grid = children(e,overlay)[-1]
        assert e.u32(grid+36) & 0x12 == 0x12
        return grid

    def cards():
        return [o for o in children(e,picker()) if e.u32(o)==0x2c32ae74 and e.u32(o+16)>256]

    def start_timer(obj, duration, seconds, touch=None):
        assert e.u32(obj+36)&2
        if touch:
            x,y,r,b=struct.unpack("<4i",e.read(obj+20,16))
            center=((x+r+1)//2,(y+b+1)//2)
            assert 0<=center[0]<256 and 0<=center[1]<402
            touch(*center)
            touch(*center,0)
            released = bytes(s.fb)
        else:
            e.call(A["event_send"], obj, 4, 0, max_insns=30000000)
        # Check before even one lv_timer_handler pass can repair a stock flash.
        assert {"REMAINING",duration,"/ "+duration,"CANCEL","PAUSE"} <= labels(), labels()
        assert e.u32(0x201151e8)==seconds
        for frame in range(12):
            s.settle(1)
            if not frame:
                first_frame = bytes(s.fb)
                if touch:
                    assert released == first_frame, "stock flash on START release"
                assert struct.pack("<H", INK[theme])*200 in first_frame[:256*44*2]
            assert bytes(s.fb)==first_frame, (theme,duration,frame,"start changed")

    def check_header(stage):
        e.call(0x2c2782a8,root)
        s.tick += 35
        e.call(0x2c28a46c,max_insns=120000000)
        header = children(e, root)[-1]
        items = children(e, header)
        assert len(items) >= 3, (win, stage, [(hex(o),hex(e.u32(o))) for o in children(e,root)])
        title, time = [e.cstr(e.call(A["label_get_text"], obj)) for obj in items[:2]]
        assert title == APPS[win] and time == (("09:15" if theme % 2 else "21:15") if active else ("12:00" if theme % 2 else "00:00")), (title, time)

        assert struct.pack("<H", INK[theme]) * 200 in s.fb[:256*44*2], (win, theme, stage)
        # The skin pins the stock root: no swipe or AZA3 scroll can carry it up.
        attr = e.u32(root + 8)
        assert not e.u32(root + 36) & 0x10 and (not attr or e.read(attr + 16, 8) == bytes(8)), (win, stage)
        if win == 77 and stage in ("first","open","reset"):
            assert {"READY","00:00",".00","START"} <= labels(),labels()
        if win == 29 and stage in ("first","open","reset"):
            presets = cards()
            assert len(presets) == 12
            for index, preset in enumerate(presets):
                x, y, right, bottom = struct.unpack("<4i", e.read(preset + 20, 16))
                assert (x, y, right-x+1, bottom-y+1) == (8+122*(index%2), 74+54*(index//2), 114, 48)
                assert bottom < 402
            assert 0xf81f not in struct.unpack("<%dH" % (len(s.fb)//2), s.fb), (theme, stage, "stock button picture shows")
        if stage=="active":
            expected = {
                28: {"Midnight Signal","Orbit Choir","01:48","03:45"},
                34: {"RINGING","STOP"},
                # Weather times follow the 12-hour setting (odd themes) like the header.
                74: {"SEOUL","08°","CLOUDY","07°","05°"} | ({"09:00","10:00","11:00","12:00","01:00"} if theme % 2 else
                                                            {"21:00","22:00","23:00","00:00","01:00"}),
                29: {"REMAINING","04:36","/ 10:00","CANCEL","PAUSE"},
                77: {"RUNNING","03:42",".58","LAP 03","01:12.18","01:14.26","01:16.14","LAP","PAUSE"}
            }[win]
            assert expected <= labels(), (win,expected-labels())
        if stage=="paused":
            assert {"PAUSED","RESUME"} <= labels()
        if stage=="resumed":
            assert "PAUSE" in labels()
        s.png(str(out / f"{win}-{theme}-{stage}.png"), 1)

    if not stock:
        if win in (29,77):
            # Do not wait 720 ms for settle() to mask first-frame regressions.
            for attempt in range(3 if theme==0 else 2 if win==29 else 1):
                if attempt:
                    e.call(0x2c27b164,root,max_insns=30000000)
                    e.w32(0x200fb4e4 + win*48 + 16,0)
                    root=open_app()
                assert APPS[win] in labels()
                e.call(0x2c275b16,root)
                check_header("first")
                first=bytes(s.fb)
                for frame in range(12):
                    s.settle(1)
                    assert first == bytes(s.fb), (win,theme,attempt,frame,"entry changed")
                check_header("open")
                assert first==bytes(s.fb),(win,theme,attempt,"unstable first frame")
                if win==29 and attempt==0:
                    # On a first entry AZA3 can fill or lay out its preset list
                    # after the skin. Reposition native items under the grid.
                    items = children(e, children(e, root)[1])[1:]
                    for index, item in enumerate(items):
                        e.call(A["set_pos"], item, 8+122*(index%2), 30+68*(index//2))
                        e.call(A["set_size"], item, 114, 60)
                    s.tick += 600
                    s.settle(4)
                    check_header("open")
                    assert bytes(s.fb)==first, "native relayout leaked into picker"
                    # Timers the user added extend the stock list. Every preset
                    # keeps the grid and the list scrolls past twelve.
                    plist = children(e, root)[1]
                    added = []
                    for text in ("45", "2"):
                        item = e.call(A["img_create"], plist)
                        e.w32(item+16,int(text)*60)
                        for line in (text, "mins"):
                            e.call(A["label_set_text"], e.call(A["label_create"], item), e.put_cstr(line))
                        added.append(item)
                    s.settle(4)
                    e.call(A["update_layout"], root, max_insns=30000000)
                    assert len(cards()) == 14
                    for index, item in enumerate(cards()[12:], 12):
                        x, y, right, bottom = struct.unpack("<4i", e.read(item + 20, 16))
                        assert (x, right-x+1, bottom-y+1) == (8+122*(index%2), 114, 48), (index, x, y, right, bottom)
                    assert e.u32(picker() + 36) & 0x10, "a long preset list must scroll"
                    for item in added:
                        e.call(0x2c27b164, item)
                    s.settle(4)
                    check_header("open")
                    first = bytes(s.fb)
                    # Open the picker again with recents. The first screen must
                    # be the same, pixel for pixel, without a forced redraw: no
                    # stock list behind it. The recents follow the presets.
                    for used in ([90], [90,1500,3661,20,7200]):
                        recents[:] = used
                        e.call(0x2c27b164,root,max_insns=30000000)
                        e.w32(0x200fb4e4 + win*48 + 16,0)
                        root=open_app()
                        s.show(root)
                        s.png(str(out / f"{win}-{theme}-recents{len(used)}.png"),1)
                        assert bytes(s.fb)==first,(theme,used,"recents overlap the presets")
                        old, plist = children(e, root)[1:3]
                        assert len(children(e, old)) == 1+len(used) and len(children(e,plist))==13
                        items = cards()
                        assert len(items) == 12 + len(used)
                        for index, item in enumerate(items):
                            x, y, right, bottom = struct.unpack("<4i", e.read(item + 20, 16))
                            top = 74+54*(index//2)+(30 if index>=12 else 0)
                            assert (x,y,right-x+1,bottom-y+1)==(8+122*(index%2),top,114,48)
                        for item, seconds in zip(items[12:], used):
                            text = children(e, item)
                            assert len(text) == 1
                            assert e.cstr(e.call(A["label_get_text"],text[0])) == "%02d:%02d:%02d" % (seconds//3600, seconds//60%60, seconds%60)
                            box, line = (struct.unpack("<4i", e.read(o + 20, 16)) for o in (item, text[0]))
                            assert box[0] < line[0] and line[2] < box[2] and box[1] < line[1] and line[3] < box[3], (box, line)
                    e.call(0x2c27be64, picker(), 400, 0)
                    s.settle(2)
                    s.png(str(out / f"{win}-{theme}-recents-scrolled.png"),1)
                    assert bytes(s.fb) != first, "recents must be reachable by scrolling"
                    # A recent starts its own duration through the stock callback.
                    start_timer(items[13],"25:00",1500)
                    recents.clear()
                    e.call(0x2c27b164,root,max_insns=30000000)
                    e.w32(0x200fb4e4 + win*48 + 16,0)
                    root=open_app()
                    s.show(root)
                    check_header("open")
                    first = bytes(s.fb)
                    # SET TIME forwards to the native three-wheel editor.
                    # Window 0x1e is the separate preset manager.
                    touch = pointer(s)
                    touch(177,58)
                    touch(177,58,0)
                    editor = bytes(s.fb)
                    widgets=children(e,root)
                    assert all(e.u32(w+36)&1 for w in widgets[7:-1])
                    start = children(e,widgets[-1])[0]
                    assert start != widgets[9] and e.u32(start+16) == 10
                    for _ in range(12):
                        s.settle(1)
                        assert bytes(s.fb)==editor, "stock flash on SET TIME release"
                    assert all(e.u32(w)==0x2c388b1c for w in widgets[1:4])
                    assert e.cstr(e.call(A["label_get_text"],widgets[0]))=="SET TIMER"
                    # AZA3 recentres its 11-option roller at index 5 on
                    # VALUE_CHANGED. Two five-minute steps should save 600 s.
                    saved=[]
                    e.hook(0x2c1738a8,lambda em:saved.append(em.arg(0)) or 0)
                    for seconds in (300,600):
                        e.call(0x2c28fee0,widgets[2],10,0)
                        e.call(A["event_send"],widgets[2],28,0,max_insns=30000000)
                        for _ in range(12):
                            s.settle(1)
                            # The selected row must stay visible on all three wheels.
                            for x in (32, 103, 174):
                                assert struct.unpack_from("<H",s.fb,2*(180*256+x))[0]==0x10e5
                            # Both bars must survive a wheel-only update.
                            assert struct.unpack_from("<H",s.fb,2*(54*256+22))[0]==INK[theme]
                            assert struct.unpack_from("<H",s.fb,2*(352*256+44))[0]==INK[theme]
                        assert saved[-1]==seconds,saved
                    s.png(str(out / f"{win}-{theme}-editor.png"),1)
                    start_timer(start,"10:00",600,touch)
                    print("PASS timer pointer transitions",theme,flush=True)
                    s.settle(4)
                    s.png(str(out / f"{win}-{theme}-started.png"),1)
                    assert struct.unpack_from("<H",s.fb,2*(54*256+22))[0]!=INK[theme], "editor rails on countdown"
                    cancel=next(o for o in children(e,children(e,root)[-1]) if e.u32(o+16)==2)
                    assert struct.unpack("<4i",e.read(cancel+20,16))==(12,334,117,382)
                    touch(60,358)
                    touch(60,358,0)
                    assert bytes(s.fb)==first, "stock frame on reset release"
                    e.stub(0x2c224f04,0)
                    e.stub(0x2c0eac08,0)
                    backs=[]
                    e.hook(0x2c225ddc,lambda em: backs.append((em.arg(0),em.arg(1),em.arg(3))) or 0)
                    check_swipe(s,root,win,theme,210)
                    check_swipe(s,root,win,theme,58)
                    # Also cover delivery by the watch gesture service even
                    # when LVGL treats our horizontal trace as a scroll.
                    if not backs:
                        e.hook(0x2c279336,lambda em:2)
                        e.call(A["event_send"],children(e,root)[-1],12,0)
                        e.hook(0x2c279336,lambda em:e.u8(s.device+0x78)>>4)
                    assert 1<=len(backs)<=2 and all(b==(3,0xffffffff,0x14) for b in backs),backs
                    for _ in range(12):
                        s.settle(1)
                        assert bytes(s.fb)==first,"uncovered picker during back"
                    print("PASS reset back route",theme,flush=True)
                    assert bytes(s.fb)==first, (theme,"editor or countdown leaked into picker")
                    print("PASS timer editor, 300/600 seconds, start",theme,flush=True)
        else:
            s.show(root)
            check_header("open")
        check_swipe(s,root,win,theme)
        active=True
        def is_picker(): return e.u32(children(e,root)[1])==0x2c32ae74
        def tap(key):
            overlay = children(e,root)[-1]
            obj=next(x for x in children(e,overlay) if e.u32(x+16)==key and e.u32(x+36)&2)
            e.call(A["event_send"],obj,4,0,max_insns=30000000)
            s.settle(4)
        if win==28:
            p=e.u32(0x2011624c)
            e.write(p+64,b"\x03")
            e.write(p+676,b"\x01")
            e.write(p+72,struct.pack("<QQ",225000,108000))
            e.write(p+88,b"Midnight Signal\0")
            e.write(p+152,b"Orbit Choir\0")
            e.w32(p+220,16)
            e.w32(p+228,10)
            s.settle()
        if win==34:
            tap(1)
            assert 0x2c10e9fc in signals, signals
        if win==74:
            s.tick+=60000
            s.settle(4)
        if win in (29, 77):
            if win == 29:
                # A complete new press is required after a consumed swipe.
                # Confirm the preset is still usable after re-entering.
                start_timer(cards()[6],"10:00",600,pointer(s))
            if win == 77:
                overlay = children(e,root)[-1]
                start = next(x for x in children(e,overlay) if e.u32(x+16)==10 and e.u32(x+36)&2)
                e.call(A["event_send"],start,4,0,max_insns=30000000)
                # AZA3 rebuilds its widgets in the tap. The skin is redrawn in
                # the same pass, so no frame shows the stock page.
                assert "RUNNING" in labels(), labels()
                e.call(A["update_layout"],root,max_insns=30000000)
                assert struct.unpack("<4i",e.read(children(e,root)[-1]+20,16)) == (0,0,255,401)
                s.settle(4)
            s.settle()
            assert e.u32(children(e, root)[2]) == (0x2c388d08 if win == 29 else 0x2c32ae74)
            assert len(children(e, root)) > 5
            if win==29:
                assert e.u32(0x201151e8) == 600, e.u32(0x201151e8)
                e.w32(0x201151ec,276)
            if win==77:
                e.write(0x20115258+12,struct.pack("<III",76140,150400,222580))
                e.write(0x20115258+248,b"\x03")
                e.w32(0x20115258,222580)
            s.settle()
        check_header("active")
        if win == 29 and theme == 0:
            # A root AZA3 scrolled before a rebuild is scrolled back to the top.
            e.call(0x2c27be64, root, 2, 0)
            dummy = e.call(A["obj_create"], root)
            s.settle(2)
            e.call(0x2c27b164, dummy)
            s.settle(2)
            check_header("active")
        if win==34:
            tap(1)
            assert 0x2c10ea78 in signals,signals
        if win==28:
            tap(7)
            tap(8)
            assert volume==[(1,9),(1,11)],volume
            for key in [3,1,4]: tap(key)
            assert all(x in signals for x in (0x2c1410b2,0x2c14109c,0x2c1410ce)),signals
            e.write(p+88,"한글 제목 테스트".encode()+b"\0")
            e.w32(p+80,109000)
            s.settle()
            assert {"한글 제목 테스트", "01:49"} <= labels(),labels()
        if win==28:
            def session(state):
                title=("VOX1 "+state).encode()+bytes(1)
                e.write(0x2010c638,title)
                e.write(p+88,title)
                s.settle(12)
                assert {"CAMERA",state} <= labels(), labels()
            session("REAR PHOTO 1X")
            s.png(str(out/f"remote-{theme}.png"),1)
            touch=pointer(s)
            for x,call in [(210,0x2c1410ce),(45,0x2c14109c),(128,0x2c1410b2)]:
                signals.clear()
                phases.clear()
                touch(x,337)
                touch(x,337,0)
                assert signals==[call,call] and phases==[2,1],(x,signals,phases)
            session("FRONT REC 1X")
            s.png(str(out/f"record-{theme}.png"),1)
            e.write(0x2010c638,b"Music\0")
            signals.clear()
            tap(4)
            s.settle(12)
            assert not signals and "OPEN VOX CAM" in labels(),(labels(),signals)
            print("PASS VOX CAM controls and session loss",theme,flush=True)
        if win==74 and theme==0:
            # Exercise both icon sizes through the same stock record refresh.
            cases = [(0,"CLEAR"), (1,"PARTLY CLOUDY"), (2,"CLOUDY"),
                     (4,"RAIN"), (13,"SNOW"), (20,"HAIL")]
            for i,(kind,desc) in enumerate(cases + cases[:2]):
                day = int(i < 6)
                weather[221],weather[264] = kind,day
                hour = 9 if day else 21
                struct.pack_into("<I",weather,224,hour*3600)
                for j in range(4):
                    start=336+12*j
                    struct.pack_into("<IB",weather,start,(hour+j+1)*3600,cases[(i+j)%6][0])
                    weather[start+8]=day
                s.tick+=60000
                s.settle(4)
                check_header(f"weather-{i}")
                assert desc in labels(), (kind,labels())
            print("PASS weather conditions and night variants")
        if win==74:
            def strip():
                return children(e,children(e,root)[-1])[-1]
            assert not e.u32(strip()+36)&0x10
            weather[334]=12
            for j in range(4,12):
                struct.pack_into("<IBxh",weather,336+j*12,(22+j)*3600,4,10+j)
            s.tick+=60000
            s.settle(4)
            rail=strip()
            assert e.u32(rail+36)&0x12==0x12
            assert e.read(e.u32(rail+8)+33,1)[0]&15==3
            hours=children(e,rail)[::3]
            assert len(hours)==12 and "21°" in labels()
            touch=pointer(s)
            for first,last in ((210,90),(90,210)):
                for x in range(first,last,(last-first)//6):
                    touch(x,330)
                for _ in range(8):
                    touch(last,330)
                touch(last,330,0)
                s.settle(20)
                pos=e.call(0x2c27b6a6,rail)
                assert pos==(116 if first>last else 0),pos
                check_header(f"drag-{first}")
            for x in (58,232,464,0):
                e.call(0x2c27be34,rail,x,0)
                s.settle(3)
                check_header("scroll")
                assert e.call(0x2c27b6a6,rail)==x, (x,e.call(0x2c27b6a6,rail),rail,strip(),s.tick)
                assert e.u32(hours[x//58]+20)==11
                assert e.u32(hours[x//58+3]+28)==242
            print("PASS weather horizontal scroll, hour 1 through 12 and back")
            tap(6)
            assert e.u32(children(e,root)[-1]+36)&1
        if win==29:
            e.w32(0x201151ec,275)
            s.settle()
            assert "04:35" in labels()
        if win==77:
            e.w32(0x20115258,224020)
            s.settle(2)
            assert {"03:44",".02"} <= labels()
        if win in (29,77):
            tap(1)
            check_header("paused")
            if win == 77:
                # A reset whose stock start control arrives a pass later keeps
                # the READY skin rather than showing the stock page meanwhile.
                e.write(0x20115258+8, b"\x00")
                s.settle(2)
                overlay = children(e, root)[-1]
                assert struct.unpack("<4i", e.read(overlay + 20, 16)) == (0, 0, 255, 401)
                assert {"READY", "START"} <= labels(), labels()
                e.write(0x20115258+8, b"\x02")
                s.settle(2)
                check_header("paused")
            tap(1)
            check_header("resumed")
            if win==77:
                tap(2)
                assert e.read(0x20115258+248,1)==b"\x04"
                tap(1)
                tap(2)
                assert e.u32(0x20115258)==0
            if win==29:
                tap(2)
                assert 0x2c0ff560 in signals and is_picker(), signals
            check_header("reset")
            if win==77:
                tap(10)
                assert "RUNNING" in labels(),labels()
                for ms in (76140,150400,222580):
                    e.w32(0x20115258,ms)
                    tap(2)
                assert "LAP 03" in labels()
                tap(9)
                assert {"LAP HISTORY","03:42.58","BACK"} <= labels(),labels()
                overlay=children(e,root)[-1]
                rows={e.cstr(e.call(A["label_get_text"],o)) for group in children(e,overlay)
                      for o in children(e,group) if e.u32(o)==A["label_class"]}
                assert {"LAP 03","LAP 02","LAP 01","01:12.18","01:14.26","01:16.14"} <= rows, rows
                s.png(str(out / f"{win}-{theme}-history.png"), 1)
                tap(9)
                assert {"RUNNING","LAP 03","PAUSE"} <= labels()
                tap(9)
                overlay=children(e,root)[-1]
                e.call(A["event_send"],children(e,overlay)[0],4,0)
                assert not e.u32(overlay+36)&1 and "LAP HISTORY" in labels()
                print("PASS lap history, back and protected title")
            else:
                start_timer(cards()[6],"10:00",600)
    else:
        for obj in children(e, root):
            labels = [e.cstr(e.call(A["label_get_text"], c)) for c in children(e, obj)
                      if e.u32(c) == A["label_class"]]
            assert APPS[win] not in labels, "custom header in stock mode"
    e.call(0x2c27b164, root, max_insns=30000000)
    print("PASS", APPS[win], "stock" if stock else theme, flush=True)


def check_routes(image):
    """Exercise real RITES row callbacks; capture only the WM dispatch."""
    s = Screen(str(image), str(image.parent))
    e = s.e
    s.seed_txt()
    e.hook(0x2c0c575c, lambda em: 0xfffffffe)
    e.hook(0x2c1423f8, lambda em: 0)
    sent = []
    e.hook(0x2c225ddc, lambda em: sent.append((em.arg(0),em.arg(1))) or 0)
    menu = e.call(0x2c210898,0,0,0,0,max_insns=30000000)
    e.w32(0x200fb4e4+7*48+16,menu)
    rows = children(e,children(e,menu)[2])
    def text(o):
        return e.cstr(e.call(A["label_get_text"],o))
    version, note = rows[-2:]
    assert all(e.u32(o)==A["label_class"] for o in (version, note))
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from fit3_harness import version as firmware_version
    expected_version = "VOX RELAY FW  " + firmware_version()
    assert text(version) == expected_version and not text(note)
    expected = dict(APPS)
    expected.update({144:"ALARM",8:"HEALTH",78:"CALENDAR",54:"SETTINGS",43:"WORLD CLOCK",
                     71:"CAMERA",140:"CALCULATOR"})
    for index,(win,title) in enumerate(expected.items()):
        row = rows[index]
        lab = children(e,row)[-1]
        assert e.cstr(e.call(A["label_get_text"],lab))==title
        e.call(0x2c210954,0,0,0,0)
        for _ in range(2):
            e.call(A["event_send"],row,7,0)
        assert len(sent)==index+1 and sent[-1]==(2,win), (title,sent)
    toggle = rows[-3]
    assert text(children(e,toggle)[-1]) == "MENU: RITES"
    e.call(A["event_send"],toggle,7,0)
    e.call(A["update_layout"],menu,max_insns=30000000)
    assert text(note) == "RESTART TO APPLY" and text(version) == expected_version
    assert e.u32(version+32) < e.u32(note+24)
    print("PASS firmware version stays above restart notice")
    # The initial dispatch test runs without storage. Subsequent settings
    # reload their files on each click, so exercise a writable store too.
    store = SimpleNamespace(e=e, files={}, writes=[])
    for addr, fn in ((0x2c0c575c, Rig._fopen), (0x2c142dcc, Rig._fread),
                     (0x2c142ee0, Rig._fwrite), (0x2c142c24, Rig._fclose)):
        e.hook(addr, partial(fn, store))
    # Check the remaining settings by label and position. A short tap must
    # not toggle them a second time before LVGL delivers CLICKED.
    def toggle_setting(row, before, after):
        label = children(e, row)[-1]
        assert text(label) == before, (before, text(label))
        e.call(A["event_send"], row, 4, 0)
        assert text(label) == before
        e.call(A["event_send"], row, 7, 0)
        assert text(label) == after, (after, text(label))
    toggle_setting(rows[-6], "SCREEN: AUTO", "SCREEN: ON")
    toggle_setting(rows[-6], "SCREEN: ON", "SCREEN: AUTO")
    toggle_setting(rows[-4], "FACE: VOX", "FACE: STOCK")
    toggle_setting(rows[-3], "MENU: RITES", "MENU: RITES")
    assert text(note) == "FACE: STOCK NEEDS RITES"
    toggle_setting(rows[-4], "FACE: STOCK", "FACE: VOX")
    assert len(sent) == len(expected)
    e.write(0x2010c620,bytes([3]))
    e.write(0x2010c638,b"VOX1 REAR PHOTO 1X\0")
    e.call(0x2c210954,0,0,0,0)
    e.call(A["event_send"],rows[list(expected).index(71)],7,0)
    assert len(sent)==len(expected)+1 and sent[-1]==(2,28),sent
    print("PASS RITES screen policy and safe return from stock face")
    e.call(0x2c27b164,menu)
    print("PASS 12 RITES routes with duplicate taps suppressed")


def extract_image(package, image):
    image.write_bytes(package.raw(fwd.MAIN))
    for name in ("dw_ui.bin", "dw_hg.bin", "dw_views.bin"):
        path = "/nand/system/image/" + name
        if path in package.index:
            (image.parent / name).write_bytes(package.raw(path))


def main(pkg, out):
    package = fwd.Package.load(pkg)
    lang = Lang(package.raw("/nand/system/font/language_en_rUS.res"))
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        image = Path(folder) / "main.bin"
        extract_image(package, image)
        check_routes(image)
        windows = [int(x) for x in os.environ["WINS"].split()] if "WINS" in os.environ else APPS
        for theme in map(int,os.getenv("THEMES","0 1 2 3 4 5").split()):
            for win in windows:
                exercise(image, lang, out, win, theme)
        for win in windows:
            exercise(image, lang, out, win, 0, True)


if __name__ == "__main__":
    main(*sys.argv[1:])
