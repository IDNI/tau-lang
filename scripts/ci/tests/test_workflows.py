#!/usr/bin/env python3
"""Checks of the workflows in .github/workflows that their schema cannot make.

The workflows are read as text, so the checks need no YAML module: a job is a
two-space key under `jobs:`, and its own keys sit four spaces in.

Run: python3 -I scripts/ci/tests/test_workflows.py
"""

import re
import unittest
from pathlib import Path

WORKFLOWS = Path(__file__).resolve().parents[3] / ".github" / "workflows"


def jobs_of(path: Path) -> dict:
    """{job id: the lines of its block} of a workflow."""
    jobs, job, inside = {}, None, False
    for line in path.read_text().splitlines():
        if line.startswith("jobs:"):
            inside = True
        elif inside and line and not line[0].isspace() and not line.startswith("#"):
            inside = False
        elif inside:
            m = re.match(r"  ([A-Za-z0-9_-]+):\s*$", line)
            if m:
                job = m.group(1)
                jobs[job] = []
            elif job:
                jobs[job].append(line)
    return jobs


def concurrency_of(lines: list):
    """{key: value} of the `concurrency:` block of a job, or None."""
    for i, line in enumerate(lines):
        if line == "    concurrency:":
            block = {}
            for sub in lines[i + 1:]:
                m = re.match(r"      ([a-z-]+): (.*)$", sub)
                if not m:
                    break
                block[m.group(1)] = m.group(2)
            return block
    return None


class TestReleaseConcurrency(unittest.TestCase):
    """A newer run cancels the test jobs of an older one, and waits for the
    jobs that build and publish store packages no other job builds."""

    path = WORKFLOWS / "test-release.yml"
    WAIT = {"linux-resolve", "linux-arm64-resolve", "macos-x86_64-store",
            "macos-arm64-store", "windows-msvc-store", "windows-arm64-msvc-store",
            "wasm-deps", "linux-gcc", "wasm-node"}
    CANCEL = {"linux", "linux-devel", "linux-asan", "linux-arm64", "macos-x86_64",
              "macos-arm64", "windows-msvc", "windows-arm64-msvc", "wasm-browser"}
    NONE = {"guard", "probe", "ide", "ci-scripts", "cache-cleanup"}

    def test_no_group_of_the_whole_run(self):
        self.assertIsNone(re.search(r"^concurrency:", self.path.read_text(), re.M))

    def test_every_job_has_its_kind(self):
        self.assertEqual(set(jobs_of(self.path)), self.WAIT | self.CANCEL | self.NONE)

    def test_groups(self):
        jobs = jobs_of(self.path)
        for job in sorted(self.WAIT | self.CANCEL):
            with self.subTest(job=job):
                block = concurrency_of(jobs[job])
                self.assertIsNotNone(block)
                self.assertTrue(block.get("group", "").startswith(
                    "${{ needs.guard.outputs.group }}-" + job))
                self.assertEqual(block.get("cancel-in-progress"),
                                 "false" if job in self.WAIT else "true")
        for job in sorted(self.NONE):
            with self.subTest(job=job):
                self.assertIsNone(concurrency_of(jobs[job]))

    def test_the_caller_of_test_release_sets_no_group(self):
        text = (WORKFLOWS / "test-debug.yml").read_text()
        self.assertIsNone(re.search(r"^concurrency:", text, re.M))


if __name__ == "__main__":
    unittest.main()
