"""Check release failures without Drive access or firmware uploads."""

import csv
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fit3_harness as h
import fit3_evidence as e
from fit3_audit import package_name, verify


class Harness(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.q = Path(tmp.name)

    def test_approved_sources(self):
        self.assertEqual(len(e.references()), 64)
        with patch.object(
            e, "digest", return_value="substituted"
        ), self.assertRaisesRegex(ValueError, "approved design"):
            e.references()

    def test_frame_gaps(self):
        path = self.q / "frames"
        for rows in ["abcdef12 0\n", "abcdef12 0\nabcdef12 1\n", "bad\n" * 2]:
            path.write_text(rows)
            with self.assertRaises(ValueError):
                e.frames(path, 2)

    def test_incomplete_stock_or_duplicate_theme(self):
        for log in ("PASS A 0", "PASS A 0\nPASS A 0\nPASS A stock"):
            with self.assertRaises(ValueError):
                e.matrix(log, ["A"], ["0", "stock"])

    def test_swipe_matrix(self):
        lines = [f"PASS swipe LCD {win} {theme} {y}" for theme in range(6)
                 for win in e.APPS for y in ((21,58,210) if win==29 else (21,))]
        lines += [f"PASS {case} {theme}" for theme in range(6)
                  for case in ("reset back route", "VOX CAM controls and session loss")]
        e.transitions("\n".join(lines))
        for key in ["PASS swipe LCD 29 4 210","PASS reset back route 3",lines[-1]]:
            for broken in (lines+[key], [line for line in lines if line!=key]):
                with self.assertRaises(ValueError):
                    e.transitions("\n".join(broken))

    def test_layout(self):
        path = self.q / "pixels.csv"
        titles = list(e.CONTRACT["minimum_layout"])
        for names, score in [
            (titles, "1"),
            (titles[:-1], "1"),
            (titles + [titles[0]], "1"),
            (titles, "nan"),
            (titles, "0.7"),
        ]:
            with path.open("w") as f:
                writer = csv.writer(f)
                writer.writerow(["screen", "layout_min"])
                writer.writerows((v, score) for v in names)
            if names == titles and score == "1":
                self.assertEqual(e.check_layout(path), 35)
            else:
                with self.assertRaises(ValueError):
                    e.check_layout(path)

    def test_different_or_failed_candidate(self):
        for sha, failed in [("wrong", []), ("a", ["apps29"])]:
            (self.q / "results.json").write_text(
                json.dumps(
                    dict(
                        sha256=sha,
                        stock_sha256=h.STOCK_SHA,
                        contract=e.references(),
                        failed=failed,
                        checks={"apps29": 1},
                    )
                )
            )
            with self.assertRaises(ValueError):
                h.reviewed(self.q, "a")

    def test_partial_run_cannot_upload(self):
        with patch.object(h, "command") as command, self.assertRaises(
            FileNotFoundError
        ):
            h.ship("v0.17.0", self.q, self.q / "stock")
        command.assert_not_called()
        with self.assertRaises(FileNotFoundError):
            h.reviewed(self.q, "sha")

    def test_retry_preserves_metadata_only_for_identical_release(self):
        old = self.q / "first/package/fw.build-info.json"
        old.parent.mkdir(parents=True)
        old.write_text(json.dumps(dict(built_at="first", sha256="123", commit="a")))
        fresh = self.q / old.name
        for commit, expected in (("b", "new"), ("a", "first")):
            fresh.write_text(
                json.dumps(dict(built_at="new", sha256="123", commit=commit))
            )
            h.reuse_metadata(self.q, self.q / "fw.bin")
            self.assertEqual(json.loads(fresh.read_text())["built_at"], expected)

    def test_tag_mismatch_stops_before_checkout(self):
        (self.q / "results.json").write_text('{"sha256":"abc"}')
        with patch.object(h, "check_stock"), patch.object(h, "reviewed"), patch.object(
            h,
            "output",
            side_effect=["abc", "other refs/heads/main\nabc refs/tags/v0.17.0"],
        ), patch.object(h, "command") as command, self.assertRaisesRegex(
            ValueError, "remote tag"
        ):
            h.ship("v0.17.0", self.q, self.q / "stock")
        command.assert_not_called()

    def test_ship_never_uploads_a_different_rebuild(self):
        (self.q / "results.json").write_text('{"sha256":"abc"}')
        with patch.object(h, "check_stock"), patch.object(h, "reviewed"), patch.object(
            h,
            "output",
            side_effect=["abc", "abc refs/heads/main\nabc refs/tags/v0.17.0"],
        ), patch.object(h, "version", return_value="v0.17.0"), patch.object(
            h, "command"
        ) as command, patch.object(h, "ROOT", self.q), patch.object(
            h, "digest", return_value="wrong"
        ), patch.object(Path, "exists", return_value=True), self.assertRaisesRegex(
            ValueError, "different binary"
        ):
            h.ship("v0.17.0", self.q, self.q / "stock")
        self.assertFalse(
            any(
                "REL_ARGS=--upload-existing" in call.args
                for call in command.call_args_list
            )
        )

    def test_ship_rebuilds_then_archives_both_package_and_qa(self):
        tag = "v0.17.0"
        (self.q / "results.json").write_text('{"sha256":"abc"}')
        steps = []

        def simulate(*args, cwd=None):
            if args[:3] == ("git", "worktree", "add"):
                scripts = args[-2] / "scripts"
                scripts.mkdir(parents=True)
                (scripts / "fit3_harness.py").touch()
            elif args[0] == "make":
                steps.append(args[3])
                if len(steps) == 1:
                    folder = cwd / "build/fit3/release"
                    folder.mkdir(parents=True)
                    pkg = folder / f"{package_name(tag)}.bin"
                    pkg.write_bytes(b"candidate")
                    pkg.with_suffix(".build-info.json").write_text('{"built_at":"now"}')
                else:
                    self.assertIn(f"REVIEW={self.q}", args)
                    qa = cwd / "build/fit3/qa"
                    qa.mkdir()
                    (qa / "report").touch()

        with patch.object(h, "check_stock"), patch.object(h, "reviewed"), patch.object(
            h,
            "output",
            side_effect=["abc", "abc refs/heads/main\nabc refs/tags/v0.17.0"],
        ), patch.object(h, "version", return_value=tag), patch.object(
            h, "command", side_effect=simulate
        ), patch.object(h, "ROOT", self.q), patch.object(
            h, "digest", return_value="abc"
        ):
            h.ship(tag, self.q, self.q / "stock")
        self.assertEqual(steps, ["REL_ARGS=--build-only", "REL_ARGS=--upload-existing"])
        (saved,) = (self.q / "build/fit3/ship" / tag).iterdir()
        self.assertTrue((saved / "qa/report").is_file())
        self.assertEqual(
            next((saved / "package").glob("*.bin")).read_bytes(), b"candidate"
        )

    def test_release_integrity(self):
        sha = "f" * 64
        self.assertEqual(package_name("v0.18.4"), "deathwatch-fw-v0.18.4")
        tag = "v0.18.5"
        name = "gallaxy-fit-3-vox-relay-v0.18.5.bin"
        meta = dict(
            version=tag,
            commit="abc",
            sha256=sha,
            size=11361451,
            variant="release",
            dirty=False,
            languages="en,ko",
            bluetooth_patches=False,
            stock_sha256=h.STOCK_SHA,
            firmware="R390XXU0AZA3",
            image_files="all",
        )
        files = {name: dict(id="bin", sha256Checksum=sha, size="11361451")}
        release = dict(
            tagName=tag,
            isDraft=False,
            isPrerelease=False,
            assets=[],
            body="SHA-256 " + sha,
        )

        def run(m=meta, r=release, c=sha + "  " + name):
            return verify(tag, "abc", r, files, m, c)

        self.assertEqual(run(), sha)
        for field, value in [
            ("dirty", True),
            ("size", 3),
            ("commit", "old"),
            ("languages", "ko"),
            ("bluetooth_patches", True),
            ("sha256", "x"),
        ]:
            with self.assertRaises(ValueError):
                run(dict(meta, **{field: value}))
        with self.assertRaises(ValueError):
            run(c="wrong")
        with self.assertRaises(ValueError):
            run(r=dict(release, body="no hash"))
        with self.assertRaises(ValueError):
            run(r=dict(release, body=sha + " drive.google.com/x"))


if __name__ == "__main__":
    unittest.main()
