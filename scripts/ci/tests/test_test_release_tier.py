#!/usr/bin/env python3
"""Tests of test-release-tier.sh, which chooses what a Test Release run
builds, over a fake gh.

Run: python3 -I scripts/ci/tests/test_test_release_tier.py
"""

import importlib.util
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1]
TIER = CI / "test-release-tier.sh"
SPEC = importlib.util.spec_from_file_location("fake_gh", CI / "tests" / "fake_gh.py")
fake_gh = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fake_gh)

HEAD = "1" * 40
LISTING = "run list --repo o/r --workflow test-release.yml"


def run(run_id, title="Test Release: Fix a thing", event="push",
        status="completed", conclusion="success"):
    return {"databaseId": run_id, "headSha": HEAD, "displayTitle": title,
            "createdAt": f"2026-12-01T10:{run_id:02d}:00Z", "event": event,
            "status": status, "conclusion": conclusion}


class Tier(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.gh = fake_gh.FakeGh(self.tmp)

    def runs_of_the_head(self, *runs):
        self.gh.answer("api repos/o/r/commits/devel *", HEAD)
        self.gh.answer(f"{LISTING} --commit {HEAD} *", json.dumps(list(runs)))
        self.gh.answer(f"{LISTING} --limit 100 *", json.dumps(list(runs)))

    def tier(self, **env):
        out = self.tmp / "github-output"
        out.write_text("")
        base = {"REPO": "o/r", "GH_TOKEN": "t", "GITHUB_OUTPUT": str(out),
                "EVENT": "schedule"}
        base.update(env)
        p = subprocess.run(["bash", str(TIER)], env=self.gh.env(**base),
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)
        return out.read_text().strip(), p.stdout

    def test_a_push_builds_the_devel_tier(self):
        self.assertEqual(self.tier(EVENT="push")[0], "tier=devel")

    def manual(self, ref, tier="auto", **env):
        return self.tier(EVENT="workflow_dispatch", REF=f"refs/heads/{ref}", TIER=tier,
                         **env)[0]

    def test_a_manual_run_on_devel_or_main_builds_everything(self):
        self.assertEqual(self.manual("devel"), "tier=full")
        self.assertEqual(self.manual("main"), "tier=full")

    def test_a_manual_run_on_another_branch_builds_the_branch_tier(self):
        self.assertEqual(self.manual("feature/x"), "tier=branch")
        self.assertEqual(self.manual("feature/x", tier=""), "tier=branch")

    def test_the_tier_input_asks_for_either_tier_anywhere(self):
        self.assertEqual(self.manual("feature/x", tier="full"), "tier=full")
        self.assertEqual(self.manual("devel", tier="branch"), "tier=branch")

    def test_the_nightly_run_and_test_debug_build_everything(self):
        self.assertEqual(self.manual("feature/x", NIGHTLY="true"), "tier=full")
        self.assertEqual(self.manual("feature/x", tier="branch", BUILD_TYPE="debug"),
                         "tier=full")

    def test_the_nightly_run_tests_a_head_no_run_has_tested(self):
        self.runs_of_the_head()
        self.assertEqual(self.tier()[0], "tier=full")

    def test_the_nightly_run_skips_a_head_a_run_has_tested(self):
        self.runs_of_the_head(run(1))
        tier, out = self.tier()
        self.assertEqual(tier, "tier=skip")
        self.assertIn("Test Release run 1 tests the head of devel", out)

    def test_a_failed_run_has_tested_the_head(self):
        self.runs_of_the_head(run(1, event="workflow_dispatch", conclusion="failure"))
        self.assertEqual(self.tier()[0], "tier=skip")

    def test_a_cancelled_run_has_not_tested_the_head(self):
        self.runs_of_the_head(run(1, conclusion="cancelled"))
        self.assertEqual(self.tier()[0], "tier=full")

    def test_a_running_run_has_not_tested_the_head(self):
        self.runs_of_the_head(run(1, status="in_progress", conclusion=""))
        self.assertEqual(self.tier()[0], "tier=full")

    def test_a_queued_run_has_not_tested_the_head(self):
        self.runs_of_the_head(run(1, status="queued", conclusion=""))
        self.assertEqual(self.tier()[0], "tier=full")

    def test_a_finished_run_behind_a_running_one_has_tested_the_head(self):
        self.runs_of_the_head(run(2, status="in_progress", conclusion=""),
                              run(1, conclusion="failure"))
        tier, out = self.tier()
        self.assertEqual(tier, "tier=skip")
        self.assertIn("Test Release run 1 tests the head of devel", out)

    def test_a_scheduled_run_does_not_count(self):
        self.runs_of_the_head(run(1, title="Test Release: nightly", event="schedule"))
        self.assertEqual(self.tier()[0], "tier=full")

    def test_a_failed_lookup_runs(self):
        self.gh.answer("api repos/o/r/commits/devel *", '{"message":"Server Error"}', 1)
        tier, out = self.tier()
        self.assertEqual(tier, "tier=full")
        self.assertIn("::warning::cannot read the Test Release runs", out)

    def test_a_failed_run_listing_runs(self):
        self.gh.answer("api repos/o/r/commits/devel *", HEAD)
        self.assertEqual(self.tier()[0], "tier=full")


if __name__ == "__main__":
    unittest.main()
