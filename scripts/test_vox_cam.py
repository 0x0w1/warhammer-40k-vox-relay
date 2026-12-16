#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run on a disposable Android emulator with emulated front and rear cameras."""
import hashlib
from pathlib import Path
import re
import shlex
import subprocess
import sys
import time

PACKAGE = "com.astartes.voxcam"
ALBUM = "/sdcard/DCIM/VOX CAM"


def run(serial, apk):
    if not re.fullmatch("emulator-[0-9]+", serial):
        raise ValueError("Specify a disposable emulator, never a phone")

    def adb(*args):
        return subprocess.check_output(["adb", "-s", serial, *args], timeout=60)

    def shell(*args):
        return adb("shell", shlex.join(args)).decode().strip()

    def files():
        return set(shell("sh", "-c", f"ls '{ALBUM}' 2>/dev/null || true").splitlines())

    def wait(test, label):
        until = time.monotonic()+18
        while not test():
            if time.monotonic() >= until:
                raise AssertionError(label)
            time.sleep(.25)
        print("PASS", label, flush=True)

    def state(label, key=None):
        if key:
            shell("cmd", "media_session", "dispatch", key)
        wait(lambda: "description=VOX1 "+label in shell("dumpsys", "media_session"), label)

    assert shell("getprop", "ro.kernel.qemu") == "1"
    adb("install", "-r", str(apk))
    print("APK", hashlib.sha256(apk.read_bytes()).hexdigest(), flush=True)
    shell("pm", "grant", PACKAGE, "android.permission.CAMERA")
    shell("am", "force-stop", PACKAGE)
    shell("am", "start", "-W", "-n", PACKAGE+"/.CameraActivity")
    wait(lambda: "Media button session is "+PACKAGE in shell("dumpsys", "media_session"),
         "Android selected VOX CAM")
    state("REAR PHOTO 1X")
    before = files()
    state("FRONT PHOTO 1X", "next")
    state("REAR PHOTO 1X", "next")
    state("FRONT PHOTO 1X", "next")
    shell("cmd", "media_session", "dispatch", "pause")
    wait(lambda: len(files()-before)==1, "one photo")
    state("FRONT PHOTO 1X")
    state("FRONT 3S 1X", "previous")
    state("FRONT IN ", "pause")
    state("FRONT 3S 1X", "pause")
    time.sleep(3.3)
    assert len(files()-before)==1, "cancel took a photo"
    state("FRONT IN ", "pause")
    wait(lambda: len(files()-before)==2, "delayed photo")
    state("FRONT 3S 1X")
    for mode in ("5S 1X", "10S 1X", "ZOOM 2X", "VIDEO 2X"):
        state("FRONT "+mode, "previous")
    time.sleep(2)
    state("FRONT REC 2X", "pause")
    time.sleep(2)
    state("FRONT PAUSED 2X", "previous")
    state("FRONT REC 2X", "previous")
    time.sleep(1)
    state("FRONT VIDEO 2X", "pause")
    new = files()-before
    assert sorted(Path(name).suffix for name in new)==[".jpg",".jpg",".mp4"],new
    for name in sorted(new):
        data = adb("exec-out", "cat", ALBUM+"/"+name)
        if name.endswith(".jpg"):
            assert data.startswith(b"\xff\xd8") and data.endswith(b"\xff\xd9")
        else:
            assert data[4:8]==b"ftyp" and b"moov" in data and b"mdat" in data
        print("PASS",name,len(data))
    shell("input","keyevent","HOME")
    wait(lambda: PACKAGE+"/VOX CAM" not in shell("dumpsys","media_session"), "session released")


if __name__ == "__main__":
    run(sys.argv[1], Path(sys.argv[2]))
