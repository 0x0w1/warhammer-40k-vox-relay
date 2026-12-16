"""Independent completeness checks for the Fit3 release suite. Never write references."""

import csv
import hashlib
import json
import math
import re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONTRACT = json.loads((ROOT / "scripts/fit3_contract.json").read_text())
APPS = {
    28: "MEDIA",
    34: "FIND PHONE",
    74: "WEATHER",
    29: "TIMER",
    77: "STOPWATCH",
    **{i: str(i) for i in (43, 140, 78, 71, 8, 54, 144)},
}
THEMES = ("0", "1", "2", "3", "4", "5", "stock")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def references(root=ROOT):
    refs = CONTRACT["references"]
    require(
        len(refs) == 11 and len(CONTRACT["minimum_layout"]) == 35,
        "incomplete Fit3 contract",
    )
    for name, expected in refs.items():
        path = root / "fit3/fw/media" / name
        require(digest(path) == expected, f"approved design changed: {path}")
    return digest(ROOT / "scripts/fit3_contract.json")


def check_layout(path):
    with path.open() as stream:
        rows = list(csv.DictReader(stream))
    minimum = CONTRACT["minimum_layout"]
    require(
        Counter(r["screen"] for r in rows) == Counter(minimum.keys()),
        "missing or duplicate design comparison",
    )
    for row in rows:
        title = row["screen"]
        score = float(row["layout_min"])
        require(
            math.isfinite(score) and minimum[title] <= score <= 1,
            f"layout {title}: {score}",
        )
    return len(rows)


def matrix(log, names, themes=THEMES):
    lines = Counter(log.splitlines())
    for name in names:
        for theme in themes:
            key = f"PASS {name} {theme}"
            require(lines[key] == 1, f"missing or duplicate execution: {key}")


def frames(path, count):
    rows = path.read_text().splitlines()
    require(
        len(rows) == count and all(re.fullmatch(r"[0-9a-f]{8} 0", s) for s in rows),
        f"incomplete or blank frames: {path}",
    )
    return len(rows)


def transitions(log):
    lines = Counter(log.splitlines())
    for theme in THEMES[:6]:
        for win in APPS:
            for y in ((21, 58, 210) if win == 29 else (21,)):
                key = f"PASS swipe LCD {win} {theme} {y}"
                require(lines[key] == 1, f"missing or duplicate swipe: {key}")
    matrix(log, ["reset back route", "VOX CAM controls and session loss"], THEMES[:6])


def evidence(q, ids, sha):
    def logs(prefix):
        return "\n".join(
            p.read_text() for p in sorted((q / "logs").glob(prefix + "*.txt"))
        )

    for name in ("missing-text-regions.txt", "unverified-system-captures.txt"):
        require(not (q / name).read_text().strip(), name)
    require(sha in (q / "review.html").read_text(), "review is for a different binary")
    watch = logs("watch")
    passes = [s for s in watch.splitlines() if s.startswith("PASS ")]
    require(
        len(passes) >= 114 and f"{len(passes)} of {len(passes)} checks passed" in watch,
        "incomplete watch suite",
    )
    for case in (
        "synced history is excluded from daily steps",
        "missing HR, stress and battery stay unavailable",
        "live HR, valid zero stress and five-digit daily steps",
        "late or repeated popup cannot cover a message already in VOX",
        "stock face retains the stock phone popup",
        "physical short press clears VOX and plays all eight reset frames for the selected helmet",
    ):
        require("PASS " + case in passes, "watch regression missing: " + case)
    matrix(logs("apps") + logs("utilities"), APPS.values())
    transitions(logs("apps") + logs("utilities"))
    require(logs("apps").count("PASS timer pointer transitions") == 6,
            "missing timer transition checks")
    require(logs("apps").count("PASS weather horizontal scroll, hour 1 through 12 and back")==6,
            "missing weather scroll checks")
    require(logs("utilities").count("PASS health steps, graph, pulse, stress and distance") == 6,
            "missing health detail navigation")
    require(logs("utilities").count("PASS calendar agenda, paging, year boundary and today") == 6,
            "missing calendar navigation checks")
    for win in APPS:
        with (q / f"trace/{win}.csv").open() as stream:
            rows = list(csv.DictReader(stream))
        require(
            len(rows) == 12
            and all(
                row["step"] == str(i)
                and row["header_visible"] == "1"
                and row["body_flat"] == "0"
                for i, row in enumerate(rows, 1)
            ),
            f"incomplete app entry: {win}",
        )
    system = logs("system")
    matrix(system, [hex(int(w, 16)) for w in ids])
    for case, count in {
        "alarm save": 7,
        "alarm drag, snap, independent columns and no duplicate tap": 6,
        "walking, rejected pause, pause, resume and pause again": 6,
        "call route": 6,
        "RESTART": 3,
        "SNOOZE": 3,
        "quick routes, 10 brightness steps, drag and sync": 6,
        "native health detail 13": 6,
        "native health detail 14": 6,
        "native health detail 32": 6,
        "measurement preparation 0x13": 6,
        "measurement preparation 0x14": 6,
    }.items():
        require(
            system.count("PASS " + case) == count, "missing control checks: " + case
        )
    samples = sum(
        frames(
            q / f"system/{w}-{t}.frames",
            17 if w in {"1f", "20", "91", "92", "9f"} else 12,
        )
        for w in ids
        for t in range(6)
    )
    for half in range(2):
        matrix(logs(f"updates{half}"), ["0x2d", "0x2e", "0x14"], THEMES[:6])
        for w in ("2d", "2e", "14"):
            for t in range(6):
                frames(q / f"updates{half}/{w}-{t}.frames", 12)
    return dict(
        swipe_traces=(len(APPS)+2)*6,
        layouts=check_layout(q / "pixels.csv"),
        watch=len(passes),
        app_entries=len(APPS) * 12,
        system_windows=len(ids),
        system_frames=samples,
        themes=6,
        stock=True,
        device="unverified",
        review_sha256=digest(q / "review.html"),
    )
