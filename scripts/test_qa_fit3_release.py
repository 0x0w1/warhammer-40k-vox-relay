#!/usr/bin/env python3
"""Regression tests for release decisions. No watch, package or Drive access."""

import io
import json
import os
from contextlib import redirect_stdout
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import qa_fit3_release as qa


class Gates(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.stock = self.root / "stock"
        self.pkg = self.root / "candidate"
        self.stock.write_bytes(b"reference")
        self.pkg.write_bytes(b"v1")
        signal = self.root / "fit3/fw/signal.def"
        signal.parent.mkdir(parents=True)
        signal.write_bytes((qa.ROOT / "fit3/fw/signal.def").read_bytes())

    def run_case(self, error=None, review=False, swap=False):
        def fake(args, *, cwd, env, stdout, stderr, timeout):
            name = Path(stdout.name).stem
            if error == "timeout" and name == "watch":
                raise subprocess.TimeoutExpired(args, timeout)
            self.assertNotIn("SYNC_BUFFERS", env)
            self.assertNotIn("PYTHONOPTIMIZE", env)
            if name == "system0":
                self.assertEqual(env["THEMES"], "0 1 2 3 4 5 stock")
                if review:
                    stdout.write("REVIEW: missing notification\n")
            if name == "compare" and swap:
                self.pkg.write_bytes(b"v2")
            return subprocess.CompletedProcess(args, int(error == name))

        with patch.object(qa, "references", return_value="pinned"), patch.object(
            qa,
            "evidence",
            return_value={},
            side_effect=ValueError("missing frames") if error == "evidence" else None,
        ), patch.object(qa, "ROOT", self.root), patch.object(
            qa, "STOCK_SHA", qa.digest(self.stock)
        ), patch.object(subprocess, "run", side_effect=fake), patch.dict(
            os.environ, {"SYNC_BUFFERS": "1", "THEMES": "0", "PYTHONOPTIMIZE": "1"}
        ), redirect_stdout(io.StringIO()):
            qa.check(self.stock, self.pkg)

    def test_failed_checks_block(self):
        for failure in (
            "evidence",
            "watch",
            "views",
            "apps29",
            "entry0",
            "windows",
            "signal",
            "compare",
            "updates0",
            "utilities",
        ):
            with self.subTest(failure=failure), self.assertRaisesRegex(
                SystemExit, "Release blocked.*" + failure
            ):
                self.run_case(error=failure)

    def test_timeout_records_failure(self):
        with self.assertRaisesRegex(SystemExit, "watch"):
            self.run_case(error="timeout")
        file = next(self.root.glob("build/fit3/qa/*/results.json"))
        self.assertEqual(json.loads(file.read_text())["checks"]["watch"], 124)

    def test_hidden_message_error_blocks(self):
        with self.assertRaisesRegex(SystemExit, "message_text"):
            self.run_case(review=True)

    def test_digest_change_blocks(self):
        with self.assertRaisesRegex(SystemExit, "package_changed"):
            self.run_case(swap=True)

    def test_fresh_results_each_attempt(self):
        self.run_case()
        self.run_case()
        paths = list(self.root.glob("build/fit3/qa/*/results.json"))
        self.assertEqual(len(paths), 2)
        for path in paths:
            report = json.loads(path.read_text())
            self.assertEqual(report["sha256"], qa.digest(self.pkg))
            self.assertFalse(report["failed"])


if __name__ == "__main__":
    unittest.main()
