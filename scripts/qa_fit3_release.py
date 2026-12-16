#!/usr/bin/env python3
"""Run independent checks against one candidate. Never reuse old screenshots."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import sys
import time
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from fit3_evidence import digest, references, evidence  # noqa: E402

TK = Path(os.environ.get("FIT3_TOOLKIT") or "~/src/fit3-toolkit").expanduser().resolve()
EMU = TK / "local/venv/bin/python"
STOCK_SHA = "25e692badec82afe111c517c19c5dbdb1d28c8558c2b027143c43f5c8d05998a"


def check(stock, pkg):
    if digest(stock) != STOCK_SHA:
        raise SystemExit("Missing or unexpected AZA3 stock package")
    contract = references(ROOT)
    fingerprint = digest(pkg)
    parent = ROOT / "build/fit3/qa"
    parent.mkdir(parents=True, exist_ok=True)
    q = Path(tempfile.mkdtemp(prefix=fingerprint[:12] + "-", dir=parent))
    (q / "logs").mkdir()
    print("QA", q, flush=True)
    env = dict(os.environ, FIT3_TOOLKIT=str(TK), LC_ALL="C", PYTHONUNBUFFERED="1")
    for key in (
        "WINS",
        "THEMES",
        "PULSE_FRAME",
        "BAT_FRAME",
        "SYNC_BUFFERS",
        "DW_EMU_NO_FX",
        "CLOCK12",
        "PYTHONOPTIMIZE",
    ):
        env.pop(key, None)
    results = {}
    durations = {}

    def run(name, args, **params):
        start = time.monotonic()
        with (q / "logs" / (name + ".txt")).open("w") as log:
            try:
                code = subprocess.run(
                    args,
                    cwd=ROOT,
                    env=dict(env, **params),
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    timeout=1800,
                ).returncode
            except (OSError, subprocess.TimeoutExpired) as exc:
                print(exc, file=log)
                code = 124
        durations[name] = round(time.monotonic() - start, 2)
        print(name, code, flush=True)
        return name, code

    def emulator(script, *args):
        return [EMU, "-I", ROOT / "scripts" / (script + ".py"), *args]

    jobs = []

    def add(name, args, **params):
        jobs.append((name, args, params))

    add("unit", ["make", "fit3-fw-test"])
    add("views", emulator("emu_fit3_views", pkg))
    add(
        "watch", ["make", "fit3-fw-emu", f"STOCK={stock}", f"EMU_ARGS={q/'face'} {pkg}"]
    )
    for app, groups, folder in (
        ("apps", ["29", "77", "28 34 74"], "apps"),
        ("utilities", ["43 140 71", "78", "8 54 144"], "extra"),
    ):
        for wins in groups:
            add(
                app + wins.split()[0],
                emulator("emu_fit3_" + app, pkg, q / folder),
                WINS=wins,
            )
    ids = re.findall(
        r"^(?:SIGNAL|STOCK)_WINDOW\(0x([0-9a-f]+),",
        (ROOT / "fit3/fw/signal.def").read_text(),
        re.M,
    )
    if len(set(ids)) != 35 or len(ids) != 35:
        raise SystemExit("Unexpected system screen table")
    for i in range(4):
        add(
            f"system{i}",
            emulator("emu_fit3_system", pkg, q / "system"),
            WINS=" ".join(ids[i::4]),
            THEMES="0 1 2 3 4 5 stock",
        )
    for i, wins in enumerate(["29 77", "28 34 74", "43 140 78 71", "8 54 144"]):
        add(f"entry{i}", emulator("trace_fit3_entry", pkg, q / "trace", *wins.split()))
    for half in ("0", "1"):
        add(
            "updates" + half,
            emulator("emu_fit3_system", pkg, q / ("updates" + half)),
            WINS="2d 2e 14",
            THEMES="0 1 2 3 4 5",
            CLOCK12=half,
            BAT_FRAME="1",
            PULSE_FRAME="1",
        )
    with ThreadPoolExecutor(max_workers=min(10, os.cpu_count() or 2)) as pool:
        runs = [pool.submit(run, name, args, **params) for name, args, params in jobs]
        for future in runs:
            name, code = future.result()
            results[name] = code
    for capture in ("77-0-history.png", "29-0-editor.png"):
        src = q / "apps" / capture
        if src.is_file() and (q / "system").is_dir():
            shutil.copyfile(src, q / "system" / capture)
    for name, args in (
        ("windows", emulator("review_fit3_signal", stock, pkg, q / "system")),
        (
            "helmets",
            ["python3", "-I", "scripts/review_fit3_helmets.py", pkg, q / "face", q],
        ),
        (
            "rites",
            [
                "python3",
                "-I",
                "scripts/review_fit3_apps.py",
                q / "face",
                q / "apps",
                q / "rites.png",
            ],
        ),
        (
            "utilities",
            [
                "python3",
                "-I",
                "scripts/review_fit3_utilities.py",
                q / "extra",
                q,
                "--themes",
            ],
        ),
        ("signal", ["python3", "-I", "scripts/compare_fit3_signal.py", q / "system"]),
        ("compare", ["python3", "-I", "scripts/report_fit3_review.py", q, pkg]),
    ):
        results[name] = run(name, args)[1]
    results["message_text"] = int(
        any("REVIEW:" in path.read_text() for path in (q / "logs").glob("system*.txt"))
    )
    results["package_changed"] = int(digest(pkg) != fingerprint)
    coverage = {}
    try:
        if references(ROOT) != contract or digest(stock) != STOCK_SHA:
            raise ValueError("QA inputs changed")
        coverage = evidence(q, ids, fingerprint)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        (q / "logs/evidence.txt").write_text(str(exc) + "\n")
        print("Incomplete evidence:", exc, flush=True)
        results["evidence"] = 1
    failed = [key for key, value in results.items() if value]
    (q / "results.json").write_text(
        json.dumps(
            dict(
                sha256=fingerprint,
                stock_sha256=STOCK_SHA,
                contract=contract,
                checks=results,
                failed=failed,
                coverage=coverage,
                seconds=durations,
            ),
            indent=2,
        )
        + "\n"
    )
    if failed:
        raise SystemExit("Release blocked: " + ", ".join(failed) + ". See " + str(q))
    print("Passed", fingerprint)
    return q


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path)
    parser.add_argument("package", type=Path)
    args = parser.parse_args()
    check(args.stock.resolve(), args.package.resolve())
