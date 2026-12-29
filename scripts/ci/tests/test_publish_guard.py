#!/usr/bin/env python3
"""Tests of publish-guard.sh, which decides whether a Test Release run
publishes the store packages it builds, over a fake gh.

Run: python3 -I scripts/ci/tests/test_publish_guard.py
"""

import importlib.util
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1]
GUARD = CI / "publish-guard.sh"
SPEC = importlib.util.spec_from_file_location("fake_gh", CI / "tests" / "fake_gh.py")
fake_gh = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fake_gh)

ON_DEVEL = "a" * 40
ON_BRANCH = "b" * 40
MAIN_HEAD = "c" * 40
ON_TKLIP = "d" * 40


class Guard(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.gh = fake_gh.FakeGh(self.tmp)
        self.gh.answer("api repos/o/r/collaborators/writer/permission*", "write")
        self.gh.answer("api repos/o/r/collaborators/reader/permission*", "read")
        self.gh.answer("api repos/o/r/commits/old-devel *", ON_DEVEL)
        self.gh.answer("api repos/o/r/commits/feature/x *", ON_BRANCH)
        self.gh.answer("api repos/o/r/commits/main *", MAIN_HEAD)
        self.gh.answer(f"api repos/o/r/compare/{ON_DEVEL}...devel*", "ahead")
        self.gh.answer(f"api repos/o/r/compare/{ON_BRANCH}...*", "diverged")
        self.gh.answer(f"api repos/o/r/compare/{MAIN_HEAD}...devel*", "diverged")
        self.gh.answer(f"api repos/o/r/compare/{MAIN_HEAD}...main*", "identical")
        self.gh.answer("api repos/o/r/commits/old-tklip *", ON_TKLIP)
        self.gh.answer(f"api repos/o/r/compare/{ON_TKLIP}...devel-tklip*", "ahead")
        self.gh.answer(f"api repos/o/r/compare/{ON_TKLIP}...*", "diverged")

    def guard(self, **env):
        out = self.tmp / "github-output"
        out.write_text("")
        base = {"REPO": "o/r", "GH_TOKEN": "t", "GITHUB_OUTPUT": str(out),
                "EVENT": "push", "REF": "refs/heads/devel", "ACTOR": "writer",
                "NIGHTLY": "", "COMMIT": ""}
        base.update(env)
        p = subprocess.run(["bash", str(GUARD)], env=self.gh.env(**base),
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)
        return out.read_text().strip(), p.stdout

    def test_a_writer_s_push_to_devel_publishes(self):
        self.assertEqual(self.guard()[0], "allowed=true")

    def test_a_reader_does_not_publish(self):
        self.assertEqual(self.guard(ACTOR="reader")[0], "allowed=false")

    def test_an_unreadable_permission_does_not_publish(self):
        allowed, out = self.guard(ACTOR="ghost")
        self.assertEqual(allowed, "allowed=false")
        self.assertIn("::warning::cannot read the permission of ghost", out)

    def test_another_branch_does_not_publish(self):
        self.assertEqual(self.guard(REF="refs/heads/feature/x")[0], "allowed=false")
        self.assertEqual(self.gh.calls(), [])

    def test_the_nightly_and_scheduled_runs_do_not_publish(self):
        self.assertEqual(self.guard(EVENT="workflow_dispatch", NIGHTLY="true")[0],
                         "allowed=false")
        self.assertEqual(self.guard(EVENT="schedule")[0], "allowed=false")

    def test_a_named_commit_that_devel_holds_publishes(self):
        allowed, out = self.guard(EVENT="workflow_dispatch", COMMIT="old-devel")
        self.assertEqual(allowed, "allowed=true")
        self.assertIn("devel holds it", out)

    def test_a_named_commit_that_main_holds_publishes(self):
        self.assertEqual(self.guard(EVENT="workflow_dispatch", REF="refs/heads/main",
                                    COMMIT="main")[0], "allowed=true")

    def test_a_named_commit_of_another_branch_does_not_publish(self):
        allowed, out = self.guard(EVENT="workflow_dispatch", COMMIT="feature/x")
        self.assertEqual(allowed, "allowed=false")
        self.assertIn("neither devel nor main holds it", out)
        self.assertFalse(any("permission" in c for c in self.gh.calls()))

    def test_a_writer_s_push_to_devel_tklip_publishes(self):
        self.assertEqual(self.guard(REF="refs/heads/devel-tklip")[0], "allowed=true")

    def test_a_named_commit_that_devel_tklip_holds_publishes(self):
        allowed, out = self.guard(EVENT="workflow_dispatch",
                                  REF="refs/heads/devel-tklip", COMMIT="old-tklip")
        self.assertEqual(allowed, "allowed=true")
        self.assertIn("devel-tklip holds it", out)

    def test_a_reader_s_push_to_devel_tklip_does_not_publish(self):
        self.assertEqual(self.guard(REF="refs/heads/devel-tklip", ACTOR="reader")[0],
                         "allowed=false")

    def test_a_longer_branch_name_does_not_publish(self):
        self.assertEqual(self.guard(REF="refs/heads/devel-tklip-x")[0], "allowed=false")
        self.assertEqual(self.gh.calls(), [])

    def test_a_named_commit_that_does_not_resolve_does_not_publish(self):
        allowed, out = self.guard(EVENT="workflow_dispatch", COMMIT="nothing")
        self.assertEqual(allowed, "allowed=false")
        self.assertIn("does not resolve", out)


if __name__ == "__main__":
    unittest.main()
