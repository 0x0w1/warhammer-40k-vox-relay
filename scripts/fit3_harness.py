#!/usr/bin/env python3
"""Local Fit3 development and release checks. Only 'ship' can upload."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import shutil

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from fit3_audit import package_name  # noqa: E402
from fit3_evidence import digest, evidence, references, require  # noqa: E402
from qa_fit3_release import STOCK_SHA, TK, EMU, check  # noqa: E402

BASE = ROOT / "build/fit3"
TAG = r"v[0-9]+\.[0-9]+\.[0-9]+"


def command(*args, cwd=ROOT, **opts):
    return subprocess.run(args, cwd=cwd, check=True, text=True, **opts)


def output(*args, cwd=ROOT):
    return command(*args, cwd=cwd, stdout=subprocess.PIPE).stdout.strip()


def version(root=ROOT):
    tags = re.findall(
        r"VOX RELAY FW  (" + TAG + r')"', (root / "fit3/fw/home.c").read_text()
    )
    require(len(tags) == 1, "expected exactly one RITES version")
    return tags[0]


def ids():
    return re.findall(
        r"^(?:SIGNAL|STOCK)_WINDOW\(0x([0-9a-f]+),",
        (ROOT / "fit3/fw/signal.def").read_text(),
        re.M,
    )


def check_stock(stock):
    require(digest(stock) == STOCK_SHA, "expected stock SM-R390 AZA3")
    require(EMU.is_file(), f"missing emulator: {EMU}")
    references()


def build(stock, out):
    check_stock(stock)
    command("bash", "-n", "scripts/release_fit3_fw.sh")
    if not (ROOT / "build/fonts/JetBrainsMono.ttf").exists():
        command("scripts/fetch_fit3_fonts.sh")
    command("python3", "-I", "scripts/gen_fit3_fonts.py", "--check")
    # Make the build target explicit even in a shell used for diagnostics.
    pkg = out / "candidate.bin"
    log = out / "build.log"
    with log.open("w") as stream:
        command(
            "make",
            "fit3-fw",
            f"STOCK={stock}",
            f"FW_OUT={pkg}",
            "FW_ARGS=--languages en,ko --no-bluetooth-patches",
            stdout=stream,
            stderr=subprocess.STDOUT,
        )
    lines = log.read_text().splitlines()
    for prefix in ("loader:", "/nand/system on the watch:"):
        line = next((item for item in lines if item.startswith(prefix)), None)
        require(line, f"missing {prefix} in {log}")
        print(line, flush=True)
    require(
        10 << 20 <= pkg.stat().st_size <= 12000000,
        "production package size out of range",
    )
    return pkg


def local(args):
    BASE.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix=args.action + "-", dir=BASE))
    print("Run", out, flush=True)
    if args.action == "focus":
        wins = args.wins.lower().split()
        require(
            wins and set(wins) <= set(ids()),
            "WINS must contain signal.def window IDs, e.g. '96 0c'",
        )
    if args.tag:
        require(args.tag == version(), "candidate version does not match RITES")
    pkg = build(args.stock, out)
    if args.action == "focus":
        command(
            EMU,
            "-I",
            "scripts/emu_fit3_system.py",
            pkg,
            out / "screens",
            env=dict(os.environ, WINS=" ".join(wins), THEMES="0 stock"),
        )
        print("Partial only, not eligible for release:", out / "screens")
        return
    q = check(args.stock, pkg)
    require(
        digest(pkg) == json.loads((q / "results.json").read_text())["sha256"],
        "package changed",
    )
    print("Review", q / "review.html")
    print("REVIEW=" + str(q))


REQUIRED_CHECKS = set(
    """
unit views watch apps29 apps77 apps28 utilities43 utilities78 utilities8 system0 system1 system2 system3
entry0 entry1 entry2 entry3 updates0 updates1 windows helmets rites utilities signal
compare message_text package_changed
""".split()
)


def reviewed(q, sha):
    report = json.loads((q / "results.json").read_text())
    require(
        report["sha256"] == sha and report["stock_sha256"] == STOCK_SHA,
        "wrong candidate or stock hash",
    )
    require(report["contract"] == references(), "reference manifest changed")
    require(
        not report["failed"]
        and REQUIRED_CHECKS <= report["checks"].keys()
        and all(v == 0 for v in report["checks"].values()),
        "failed QA",
    )
    require(report["coverage"] == evidence(q, ids(), sha), "review evidence changed")


def reuse_metadata(keep, package):
    # Drive disallows two different files under one release name. Retrying
    # a byte-identical tagged build must not invent a new timestamp.
    path = package.with_suffix(".build-info.json")
    info = json.loads(path.read_text())
    del info["built_at"]
    for old in sorted(
        keep.glob("*/package/" + path.name), key=lambda f: f.stat().st_mtime_ns
    ):
        earlier = json.loads(old.read_text())
        del earlier["built_at"]
        if earlier == info:
            shutil.copyfile(old, path)
            return


def ship(tag, q, stock):
    """Use a clean checkout, never stash unrelated design or attachment files."""
    check_stock(stock)
    sha = json.loads((q / "results.json").read_text())["sha256"]
    reviewed(q, sha)
    commit = output("git", "rev-parse", f"refs/tags/{tag}^{{commit}}")
    remote = output(
        "git",
        "ls-remote",
        "origin",
        "refs/heads/main",
        f"refs/tags/{tag}",
        f"refs/tags/{tag}^{{}}",
    )
    refs = {line.split()[1]: line.split()[0] for line in remote.splitlines()}
    require(
        refs.get(f"refs/tags/{tag}^{{}}", refs.get(f"refs/tags/{tag}"))
        == commit
        == refs.get("refs/heads/main"),
        "remote tag or main mismatch",
    )
    with tempfile.TemporaryDirectory(prefix="vox-release-") as temp:
        tree = Path(temp) / "source"
        command("git", "worktree", "add", "--detach", tree, commit)
        try:
            require(version(tree) == tag, "wrong RITES version in tag")
            require(
                (tree / "scripts/fit3_harness.py").exists(),
                "this older tag has no harness; use audit",
            )

            if (ROOT / "build/fonts").is_dir():
                shutil.copytree(ROOT / "build/fonts", tree / "build/fonts")
            make = ["make", "fit3-fw-release", f"STOCK={stock}"]
            command(*make, "REL_ARGS=--build-only", cwd=tree)
            folder = tree / "build/fit3/release"
            pkg = folder / f"{package_name(tag)}.bin"
            require(digest(pkg) == sha, "tag rebuilt a different binary")
            # Retain the exact candidate for recovery, including build timestamp.
            keep = ROOT / "build/fit3/ship" / tag
            keep.mkdir(parents=True, exist_ok=True)
            reuse_metadata(keep, pkg)
            dest = Path(tempfile.mkdtemp(dir=keep))
            shutil.copytree(folder, dest / "package")
            print("Saved release candidate", dest, flush=True)
            try:
                command(*make, "REL_ARGS=--upload-existing", f"REVIEW={q}", cwd=tree)
            finally:
                if (tree / "build/fit3/qa").is_dir():
                    shutil.copytree(tree / "build/fit3/qa", dest / "qa")
        finally:
            command("git", "worktree", "remove", tree)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["check", "focus", "review", "audit", "ship"])
    parser.add_argument(
        "--stock", type=Path, default=Path.home() / "src/fit3-stock/stock-aza3.bin"
    )
    parser.add_argument("--wins", default="96 0c")
    parser.add_argument("--tag")
    parser.add_argument("--review", type=Path)
    parser.add_argument("--package", type=Path)
    args = parser.parse_args()
    os.environ.update(LC_ALL="C", FIT3_TOOLKIT=str(TK))
    for key in (
        "MAKEFLAGS",
        "MFLAGS",
        "MAKEOVERRIDES",
        "GNUMAKEFLAGS",
        "PYTHONOPTIMIZE",
        "WINS",
        "THEMES",
        "PULSE_FRAME",
        "BAT_FRAME",
        "SYNC_BUFFERS",
        "DW_EMU_NO_FX",
        "CLOCK12",
    ):
        os.environ.pop(key, None)
    args.stock = args.stock.expanduser().resolve()
    if args.action in ("check", "focus"):
        return local(args)
    require(args.tag and re.fullmatch(TAG, args.tag), "TAG=vX.Y.Z required")
    if args.action == "audit":
        from fit3_audit import audit

        return audit(args.tag)
    require(
        args.review and args.review.is_dir(),
        "REVIEW must be a completed full QA directory",
    )
    if args.action == "review":
        require(args.tag == version(), "tag does not match RITES")
        require(args.package, "missing package")
        from fit3_audit import verify_metadata

        pkg = args.package
        sha = digest(pkg)
        require(pkg.name == f"{package_name(args.tag)}.bin", "wrong package name")
        verify_metadata(
            args.tag,
            output("git", "rev-parse", "HEAD"),
            sha,
            pkg.stat().st_size,
            json.loads(pkg.with_suffix(".build-info.json").read_text()),
            pkg.with_suffix(".bin.sha256").read_text(),
        )
        reviewed(args.review, sha)
    else:
        ship(args.tag, args.review.resolve(), args.stock)


if __name__ == "__main__":
    try:
        main()
    except (
        ValueError,
        KeyError,
        TypeError,
        OSError,
        subprocess.CalledProcessError,
    ) as exc:
        sys.exit("Fit3 blocked: " + str(exc))
