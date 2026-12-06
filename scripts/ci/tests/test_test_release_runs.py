#!/usr/bin/env python3
"""Tests of test-release-runs.sh, which finds the Test Release runs that test
a commit, over a fake gh.

Run: python3 -I scripts/ci/tests/test_test_release_runs.py
"""

import importlib.util
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1]
RUNS = CI / "test-release-runs.sh"
SPEC = importlib.util.spec_from_file_location("fake_gh", CI / "tests" / "fake_gh.py")
fake_gh = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fake_gh)

HEAD = "1" * 40
OTHER = "2" * 40
REBASED = "3" * 40
SUFFIX_LIKE = "0123456789ab" + "0" * 28


def run(run_id, head, title, event, minute):
    return {"databaseId": run_id, "headSha": head, "displayTitle": title,
            "createdAt": f"2026-12-01T10:{minute:02d}:00Z", "event": event,
            "status": "completed", "conclusion": "success"}


TABLE = [
    run(1, HEAD, "Test Release: Fix a thing", "push", 1),
    # a manual run on the branch whose head is HEAD, testing OTHER
    run(2, HEAD, "Test Release: An older thing on 222222222222", "workflow_dispatch", 2),
    run(3, HEAD, "Test Release: Fix a thing", "workflow_dispatch", 3),
    run(4, HEAD, "Test Release: naming the run", "workflow_dispatch", 4),
    run(5, HEAD, "Test Release: nightly", "schedule", 5),
    # a push whose commit message happens to end like a suffix
    run(6, REBASED, "Test Release: Rebase on 0123456789ab", "push", 6),
]


class Runs(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.gh = fake_gh.FakeGh(self.tmp)
        listing = "run list --repo o/r --workflow test-release.yml"
        for sha in (HEAD, REBASED):
            headed = [r for r in TABLE if r["headSha"] == sha]
            self.gh.answer(f"{listing} --commit {sha} *", json.dumps(headed))
        self.gh.answer(f"{listing} --commit *", "[]")
        self.gh.answer(f"{listing} --limit 100 *", json.dumps(TABLE))

    def runs_of(self, sha):
        p = subprocess.run(["bash", str(RUNS), sha],
                           env=self.gh.env(REPO="o/r", GH_TOKEN="t"),
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)
        return [r["databaseId"] for r in json.loads(p.stdout)]

    def test_a_manual_run_naming_another_commit_does_not_test_its_head(self):
        self.assertEqual(self.runs_of(HEAD), [3, 1])

    def test_a_manual_run_tests_the_commit_its_title_names(self):
        self.assertEqual(self.runs_of(OTHER), [2])

    def test_a_push_run_tests_its_head_whatever_its_title(self):
        self.assertEqual(self.runs_of(REBASED), [6])
        self.assertEqual(self.runs_of(SUFFIX_LIKE), [])

    def test_only_a_full_sha_is_taken(self):
        p = subprocess.run(["bash", str(RUNS), "1111111"],
                           env=self.gh.env(REPO="o/r", GH_TOKEN="t"),
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)
        self.assertEqual(self.gh.calls(), [])


if __name__ == "__main__":
    unittest.main()
