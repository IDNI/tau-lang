#!/usr/bin/env python3
"""Tests of benchmark-report.sh, which compares the records of a run, stores
them on the benchmarks-data branch and pushes it, over a local bare origin.

Run: python3 -I scripts/ci/tests/test_benchmark_report.py
"""

import importlib.util
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1]
REPORT = CI / "benchmark-report.sh"
SPEC = importlib.util.spec_from_file_location(
    "compare_store", CI / "tests" / "test_benchmark_compare_store.py")
compare_store = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(compare_store)

# Stands in for benchmark-compare.py: the record of the series "crash" makes
# it raise, the series "slow" ends at failure level, and every other series
# goes to the real script.
FAKE_COMPARE = """\
import json, runpy, sys
args = sys.argv[1:]
current = args[args.index("--current") + 1]
if current.endswith("crash.json"):
    raise RuntimeError("a comparison that crashes")
if current.endswith("slow.json"):
    for key, text in (("--summary", "slow summary\\n"), ("--comment", "slow comment\\n"),
                      ("--flags", json.dumps({"level": "fail", "flags": {"t": {"level": "fail"}}}))):
        open(args[args.index(key) + 1], "w").write(text)
    sys.exit(2)
sys.argv[0] = REAL
runpy.run_path(REAL, run_name="__main__")
"""

# Refuses the first push, as when the report of another run pushed first.
REFUSE_ONCE = """\
#!/bin/sh
if [ ! -f "$GIT_DIR/refused" ]; then
    touch "$GIT_DIR/refused"
    echo "another report pushed first" >&2
    exit 1
fi
"""


class Report(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.env = dict(os.environ, GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1",
                        GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t",
                        GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@t")
        self.origin = self.tmp / "origin.git"
        self.clone = self.tmp / "clone"
        self.git("init", "-q", "--bare", "-b", "main", str(self.origin))
        self.git("init", "-q", "-b", "main", str(self.clone))
        self.git("-C", str(self.clone), "remote", "add", "origin", str(self.origin))
        self.records = self.clone / "records"
        self.records.mkdir()
        # a fake sleep, so a second attempt does not wait
        self.bin = self.tmp / "bin"
        self.bin.mkdir()
        (self.bin / "sleep").write_text("#!/bin/sh\nexit 0\n")
        (self.bin / "sleep").chmod(0o755)
        self.env["PATH"] = f"{self.bin}{os.pathsep}{self.env['PATH']}"

    def git(self, *args, cwd=None):
        return subprocess.run(["git", *args], cwd=cwd, env=self.env, check=True,
                              capture_output=True, text=True).stdout

    def add_record(self, series, sha):
        rec = compare_store.record(sha, 1)
        rec["series"] = series
        (self.records / f"{series}.json").write_text(json.dumps(rec))

    def report(self, script=REPORT):
        out = self.tmp / "github-output"
        summary = self.tmp / "step-summary"
        out.write_text("")
        summary.write_text("")
        env = dict(self.env, GITHUB_OUTPUT=str(out), GITHUB_STEP_SUMMARY=str(summary),
                   DASHBOARD_URL="https://example/dash", BRANCH="devel", SHA="a" * 40,
                   GITHUB_RUN_ID="7")
        p = subprocess.run(["bash", str(script), "records", "benchmarks-data"], cwd=self.clone,
                           env=env, capture_output=True, text=True)
        outputs = dict(line.split("=", 1) for line in out.read_text().splitlines())
        return p, outputs, summary.read_text()

    def stored(self, series):
        """The shas in the index of <series> on origin's benchmarks-data."""
        text = self.git("--git-dir", str(self.origin), "show",
                        f"benchmarks-data:data/{series}/index.json")
        return [e["sha"] for e in json.loads(text)["records"]]

    def fake_ci(self):
        """A copy of the report script beside the real store and a fake compare."""
        ci = self.tmp / "ci"
        ci.mkdir()
        for name in ("benchmark-report.sh", "benchmark-store.py"):
            shutil.copy(CI / name, ci / name)
        (ci / "benchmark-compare.py").write_text(
            f"REAL = {str(CI / 'benchmark-compare.py')!r}\n" + FAKE_COMPARE)
        return ci / "benchmark-report.sh"

    def test_the_first_report_creates_the_branch(self):
        self.add_record("s", "a" * 40)
        p, outputs, summary = self.report()
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(outputs, {"level": "0", "comment": "no", "crashed": ""})
        self.assertEqual(self.stored("s"), ["a" * 40])
        self.assertIn("README.md", self.git("--git-dir", str(self.origin), "ls-tree",
                                            "--name-only", "benchmarks-data"))
        self.assertTrue(summary)

    def test_a_refused_push_starts_again_from_the_tip_of_origin(self):
        self.add_record("s", "b" * 40)
        self.assertEqual(self.report()[0].returncode, 0)
        hook = self.origin / "hooks" / "pre-receive"
        hook.write_text(REFUSE_ONCE)
        hook.chmod(0o755)
        (self.records / "s.json").unlink()
        self.add_record("s", "a" * 40)
        p, outputs, _ = self.report()
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertIn("comparing again over its new tip", p.stdout)
        self.assertEqual(sorted(self.stored("s")), ["a" * 40, "b" * 40])

    def test_a_comparison_that_crashes_stores_nothing_of_its_series(self):
        self.add_record("crash", "a" * 40)
        self.add_record("good", "a" * 40)
        p, outputs, summary = self.report(self.fake_ci())
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(outputs["crashed"], "crash")
        self.assertEqual(outputs["level"], "0")
        self.assertIn("::error::benchmark-compare.py exited 1 on the crash record", p.stdout)
        self.assertEqual(self.stored("good"), ["a" * 40])
        with self.assertRaises(subprocess.CalledProcessError):
            self.stored("crash")

    def test_a_comparison_at_failure_level_is_stored_with_its_flags(self):
        self.add_record("slow", "a" * 40)
        p, outputs, summary = self.report(self.fake_ci())
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(outputs, {"level": "2", "comment": "yes", "crashed": ""})
        self.assertIn("slow summary", summary)
        self.assertEqual((self.clone / "comment.md").read_text(), "slow comment\n")
        index = json.loads(self.git("--git-dir", str(self.origin), "show",
                                    "benchmarks-data:data/slow/index.json"))
        self.assertEqual(index["records"][0]["level"], "fail")


if __name__ == "__main__":
    unittest.main()
