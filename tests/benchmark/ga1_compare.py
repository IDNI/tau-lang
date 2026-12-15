"""Compare the same replay program against two GA1 header revisions."""
import csv
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
source = root / "tests/benchmark/ga1_replay.cpp"
original = "9a4a834ccb0ad3aa67e1e4c3e5e2e120593c4a41"


def run(source, original):
    with tempfile.TemporaryDirectory() as tmp:
        old = Path(tmp) / "src/ga1"
        old.mkdir(parents=True)
        for name in ("wire.h", "plan.h", "worker.h"):
            (old / name).write_bytes(subprocess.check_output(
                ["git", "show", f"{original}:src/ga1/{name}"], cwd=root))
        programs = {}
        for label, headers in (("before", old.parent), ("after", root / "src")):
            programs[label] = Path(tmp) / label
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++23", "-O3",
                            "-DNDEBUG", "-I", headers, source, "-o", programs[label]], check=True)
        if subprocess.check_output([programs["before"]]) != subprocess.check_output([programs["after"]]):
            raise SystemExit("Different worker responses")
        ratios = {}
        print("width,operation,pair,first,before_ns,after_ns,work", flush=True)
        for i in range(8):
            results = {}
            for label in (reversed(programs) if i % 2 else programs):
                rows = subprocess.check_output([programs[label], "--time"], text=True)
                results[label] = {(w, op): (int(t), work)
                                  for w, op, t, work in csv.reader(rows.splitlines())}
            if results["before"].keys() != results["after"].keys():
                raise SystemExit("Different cases")
            for key, (before, units) in results["before"].items():
                after, check = results["after"][key]
                if units != check:
                    raise SystemExit("Different work counts")
                ratios.setdefault(key, []).append(after / before)
                print(*key, i, next(iter(results)), before, after, units, sep=",", flush=True)
        for key, values in ratios.items():
            print(*key, "median after/before", round(statistics.median(values), 4),
                  "wins", sum(x < 1 for x in values), file=sys.stderr)


if __name__ == "__main__":
    if sys.argv[1:] == ["--restore"]:
        run(root / "tests/benchmark/ga1_restore.cpp", "9bd0c4b072901842205682eeea32c0eb7b00acc5")
    elif len(sys.argv) == 1:
        run(source, original)
    else:
        raise SystemExit("usage: ga1_compare.py [--restore]")
