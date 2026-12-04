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


def steps_of(path: Path) -> list:
    """The text of every step of a workflow, from its `- ` line to the next."""
    steps = []
    for lines in jobs_of(path).values():
        step = None
        for line in lines:
            if line.startswith("      - "):
                step = [line]
                steps.append(step)
            elif step is not None and line.strip() and not line.startswith("       "):
                step = None
            elif step is not None:
                step.append(line)
    return ["\n".join(step) for step in steps]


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
    CANCEL = {"linux", "linux-devel", "linux-external-ba", "linux-asan",
              "linux-arm64", "macos-x86_64", "macos-arm64", "windows-msvc",
              "windows-arm64-msvc", "wasm-browser"}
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


class StoreCacheMisses(unittest.TestCase):
    """A macOS test job can wait hours for a runner, and the store cache its
    environment job saved can be evicted meanwhile. The job then resolves the
    store from the registry, as configure resolves any missing package,
    instead of failing."""

    path = WORKFLOWS / "test-release.yml"

    def test_no_macos_test_job_fails_on_a_store_cache_miss(self):
        jobs = jobs_of(self.path)
        tests = [job for job in jobs
                 if job.startswith("macos-") and not job.endswith("-store")]
        self.assertGreaterEqual(len(tests), 2)
        for job in tests:
            with self.subTest(job=job):
                lines = jobs[job]
                def first(text):
                    return next((i for i, line in enumerate(lines)
                                 if text in line), -1)
                self.assertGreaterEqual(first("~/.tau/store"), 0)
                self.assertEqual([line.strip() for line in lines
                                  if re.search(r"fail-on-cache-miss:\s*true", line)], [])
                # a miss is said, and configure can read the registry
                self.assertGreaterEqual(first("cache-hit != 'true'"), 0)
                self.assertGreaterEqual(first("GITHUB_STEP_SUMMARY"), 0)
                self.assertGreaterEqual(first("oras login"), 0)
                self.assertLess(first("oras login"), first("./dev preset"))


class RegistryLogins(unittest.TestCase):
    """The registry token reaches oras through stdin: on the command line,
    any process of the runner could read it while oras runs."""

    def test_every_oras_login_reads_the_token_from_stdin(self):
        logins = [(path.name, line.strip()) for path in sorted(WORKFLOWS.glob("*.yml"))
                  for line in path.read_text().splitlines() if "oras login" in line]
        self.assertGreater(len(logins), 0)
        for name, line in logins:
            with self.subTest(workflow=name, line=line):
                self.assertIn("--password-stdin", line)
                self.assertNotRegex(line, r"\s(-p|--password)[\s=]")
                self.assertNotIn("${{", line)


class ThirdPartyActions(unittest.TestCase):
    """An action from outside GitHub's own actions/ runs at a fixed commit:
    its tag can move to new code, and the jobs that run it hold write
    tokens."""

    def test_every_third_party_action_is_pinned_to_a_commit(self):
        uses = [(path.name, m.group(1)) for path in sorted(WORKFLOWS.glob("*.yml"))
                for m in re.finditer(r"^\s*(?:- )?uses: (\S+)", path.read_text(), re.M)]
        self.assertGreater(len(uses), 0)
        for name, action in uses:
            if action.startswith(("actions/", "./")):
                continue
            with self.subTest(workflow=name, action=action):
                self.assertRegex(action, r"^[\w.-]+/[\w./-]+@[0-9a-f]{40}$")


class Releases(unittest.TestCase):
    """A draft release has no tag, and publishing it creates the tag at its
    target: the commit that built the packages, not the head of main then."""

    def test_every_release_pins_its_tag_to_the_built_commit(self):
        steps = [(path.name, step) for path in sorted(WORKFLOWS.glob("*.yml"))
                 for step in steps_of(path)
                 if re.search(r"uses: softprops/action-gh-release@", step)]
        self.assertGreaterEqual(len(steps), 2)
        for name, step in steps:
            with self.subTest(workflow=name):
                self.assertRegex(step, r'(?m)^ +target_commitish: "\$\{\{ github\.sha \}\}"$')


if __name__ == "__main__":
    unittest.main()
