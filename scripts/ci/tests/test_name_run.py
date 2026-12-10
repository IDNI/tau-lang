#!/usr/bin/env python3
"""Tests of name-run.sh, which names a manual or scheduled run after its
commit, over a fake gh and a fake sleep.

Run: python3 -I scripts/ci/tests/test_name_run.py
"""

import importlib.util
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1]
NAME_RUN = CI / "name-run.sh"
SPEC = importlib.util.spec_from_file_location("fake_gh", CI / "tests" / "fake_gh.py")
fake_gh = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fake_gh)

HEAD = "1" * 40
OLD = "2" * 40


class NameRun(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.gh = fake_gh.FakeGh(self.tmp)
        self.gh.command("sleep", "#!/bin/sh\nexit 0\n")
        self.gh.answer("api repos/o/r/actions/workflows/test-release.yml *", "Test Release")
        # gh prints the body of a failed call on stdout
        self.gh.answer("api repos/o/r/commits/missing *", '{"message":"Not Found"}', 1)
        self.gh.answer("api repos/o/r/commits/devel *", HEAD)
        self.gh.answer("api repos/o/r/commits/old *", OLD)
        self.gh.answer(f"api repos/o/r/commits/{HEAD} *", "Fix the new thing")
        self.gh.answer(f"api repos/o/r/commits/{OLD} *", "Fix the old thing")
        self.gh.answer("workflow run *")
        self.gh.answer("run cancel *")

    def name_run(self, *args, **env):
        base = {"REPO": "o/r", "GH_TOKEN": "t", "RUN_ID": "9",
                "WORKFLOW": "Test Release",
                "WORKFLOW_REF": "o/r/.github/workflows/test-release.yml@refs/heads/devel",
                "EVENT": "workflow_dispatch", "TITLE": "", "LAUNCHER": ""}
        base.update(env)
        return subprocess.run(["bash", str(NAME_RUN), *args], env=self.gh.env(**base),
                              capture_output=True, text=True)

    def started(self):
        return [c for c in self.gh.calls() if c.startswith(("workflow run", "run cancel"))]

    def test_a_failed_lookup_starts_no_run(self):
        p = self.name_run("dispatch", "test-release.yml", "missing", "devel")
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(self.started(), [])

    def test_a_failed_lookup_neither_renames_nor_cancels_the_run(self):
        p = self.name_run("name", "missing", "devel")
        self.assertNotEqual(p.returncode, 0)
        self.assertEqual(self.started(), [])

    def test_the_head_of_the_branch_names_the_run(self):
        p = self.name_run("dispatch", "test-release.yml", "devel", "devel", "-f", "commit=")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(self.started(), [
            "workflow run test-release.yml --repo o/r --ref devel "
            "-f title=Test Release: Fix the new thing -f commit="])

    def test_another_commit_is_named_at_the_end(self):
        p = self.name_run("dispatch", "test-release.yml", "old", "devel")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(self.started(), [
            "workflow run test-release.yml --repo o/r --ref devel "
            f"-f title=Test Release: Fix the old thing on {OLD[:12]}"])

    def test_an_untitled_run_starts_again_with_a_title_and_cancels_itself(self):
        p = self.name_run("name", "old", "devel", "-f", "commit=old")
        self.assertEqual(p.returncode, 1)
        self.assertEqual(self.started(), [
            "workflow run test-release.yml --repo o/r --ref devel "
            f"-f title=Test Release: Fix the old thing on {OLD[:12]} "
            "-f launcher=9 -f commit=old",
            "run cancel 9 --repo o/r"])

    def test_a_titled_run_goes_on(self):
        p = self.name_run("name", "old", "devel", TITLE="Test Release: Fix the old thing")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(self.gh.calls(), [])


if __name__ == "__main__":
    unittest.main()
