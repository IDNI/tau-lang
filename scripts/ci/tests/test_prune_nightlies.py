#!/usr/bin/env python3
"""Tests of prune-nightlies.sh, which deletes the nightly drafts older than a
number of days, over a fake gh.

Run: python3 -I scripts/ci/tests/test_prune_nightlies.py
"""

import datetime as dt
import importlib.util
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1]
PRUNE = CI / "prune-nightlies.sh"
SPEC = importlib.util.spec_from_file_location("fake_gh", CI / "tests" / "fake_gh.py")
fake_gh = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(fake_gh)


def nightly(days_ago):
    day = dt.datetime.now(dt.timezone.utc).date() - dt.timedelta(days=days_ago)
    return f"nightly-{day.isoformat()}"


def release(release_id, tag, draft=True):
    # created_at is the date of a commit, which says nothing of the age
    return {"id": release_id, "tag_name": tag, "draft": draft,
            "created_at": "2026-01-01T00:00:00Z"}


class Prune(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.gh = fake_gh.FakeGh(self.tmp)

    def prune(self, releases, drafts, tags=()):
        """Runs the script over <releases>; <drafts> are the ids still drafts
        when read again, <tags> the tags that exist."""
        self.gh.answer("api --paginate repos/o/r/releases?per_page=100", json.dumps(releases))
        for r in releases:
            self.gh.answer(f"api repos/o/r/releases/{r['id']} *",
                           "true" if r["id"] in drafts else "false")
        for tag in tags:
            self.gh.answer(f"api repos/o/r/git/ref/tags/{tag} --silent")
        self.gh.answer("api -X DELETE repos/o/r/*")
        p = subprocess.run(["bash", str(PRUNE), "14"],
                           env=self.gh.env(REPO="o/r", GH_TOKEN="t"),
                           capture_output=True, text=True)
        self.assertEqual(p.returncode, 0, p.stderr)
        return [c for c in self.gh.calls() if c.startswith("api -X DELETE")]

    def test_only_old_nightly_drafts_go(self):
        deleted = self.prune([release(1, nightly(20)), release(2, nightly(3)),
                              release(3, "nightly-2025-10-21", draft=False),
                              release(4, "v0.9.0"), release(5, "nightly-2025-10-20-rc")],
                             drafts={1, 2, 4, 5})
        self.assertEqual(deleted, ["api -X DELETE repos/o/r/releases/1"])

    def test_a_draft_published_since_the_listing_stays(self):
        self.assertEqual(self.prune([release(1, nightly(20))], drafts=set()), [])

    def test_the_tag_of_a_draft_goes_with_it(self):
        tag = nightly(30)
        self.assertEqual(self.prune([release(1, tag)], drafts={1}, tags={tag}),
                         ["api -X DELETE repos/o/r/releases/1",
                          f"api -X DELETE repos/o/r/git/refs/tags/{tag}"])

    def test_the_tag_of_a_published_release_stays(self):
        tag = nightly(40)
        self.assertEqual(self.prune([release(1, tag), release(2, tag, draft=False)],
                                    drafts={1}, tags={tag}),
                         ["api -X DELETE repos/o/r/releases/1"])

    def test_nothing_to_delete(self):
        self.assertEqual(self.prune([], drafts=set()), [])


if __name__ == "__main__":
    unittest.main()
