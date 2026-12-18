#!/usr/bin/env python3
"""Tests of the run_with_timeout of scripts/resolve_timeout on a PATH with
neither timeout nor gtimeout, as on a macOS runner without coreutils.

Run: python3 -I scripts/ci/tests/test_resolve_timeout.py
"""

import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

RESOLVE = Path(__file__).resolve().parents[2] / "resolve_timeout"
BASH = shutil.which("bash")


class FallbackTest(unittest.TestCase):
    def setUp(self):
        # Only the tools the cases and the fallback run: no timeout, no
        # gtimeout.
        self.bin = tempfile.mkdtemp()
        for tool in ("sleep", "sh", "cat", "pgrep"):
            os.symlink(shutil.which(tool), os.path.join(self.bin, tool))

    def tearDown(self):
        shutil.rmtree(self.bin)

    def run_bash(self, script, stdin=None, limit=20):
        start = time.monotonic()
        r = subprocess.run(
            [BASH, "-c", f'set -u; source "{RESOLVE}"; {script}'],
            env={"PATH": self.bin}, input=stdin, capture_output=True,
            text=True, timeout=limit)
        return r, time.monotonic() - start

    def test_no_timeout_tool_is_found(self):
        r, _ = self.run_bash('echo "[${TIMEOUT_BIN}]"')
        self.assertEqual(r.stdout, "[]\n")

    def test_a_command_past_its_limit_ends_with_124(self):
        r, secs = self.run_bash("run_with_timeout 1 sleep 30; echo rc=$?")
        self.assertEqual(r.stdout, "rc=124\n")
        self.assertLess(secs, 10)

    def test_a_command_inside_its_limit_keeps_its_status(self):
        r, secs = self.run_bash("run_with_timeout 30 sh -c 'exit 3'; echo rc=$?")
        self.assertEqual(r.stdout, "rc=3\n")
        self.assertLess(secs, 10)

    def test_a_captured_output_ends_with_the_command(self):
        r, secs = self.run_bash(
            'out="$(run_with_timeout 30 sh -c "echo out; echo err >&2" 2>&1)"; '
            'echo "rc=$? [${out}]"')
        self.assertEqual(r.stdout, "rc=0 [out\nerr]\n")
        self.assertLess(secs, 10)

    def test_a_captured_command_past_its_limit_ends_with_124(self):
        r, secs = self.run_bash(
            'out="$(run_with_timeout 1 sh -c "echo started; sleep 30")"; '
            'echo "rc=$? [${out}]"')
        self.assertEqual(r.stdout, "rc=124 [started]\n")
        self.assertLess(secs, 10)

    def test_a_process_the_command_started_ends_with_it(self):
        r, secs = self.run_bash(
            'out="$(run_with_timeout 1 sh -c "sleep 30; echo late")"; '
            'echo "rc=$? [${out}]"')
        self.assertEqual(r.stdout, "rc=124 []\n")
        self.assertLess(secs, 10)

    def test_the_command_reads_the_callers_input(self):
        r, _ = self.run_bash("run_with_timeout 30 cat", stdin="line\n")
        self.assertEqual(r.stdout, "line\n")

    def test_an_assignment_before_the_call_reaches_the_command(self):
        r, _ = self.run_bash(
            "VALUE=seen run_with_timeout 30 sh -c 'echo ${VALUE}'")
        self.assertEqual(r.stdout, "seen\n")


if __name__ == "__main__":
    unittest.main()
