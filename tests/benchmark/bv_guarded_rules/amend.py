#!/usr/bin/env python3
"""One new fee in a previously loaded schedule. Linux, Python 3.9+."""
import csv
import statistics
import subprocess
import sys
import time

from replay import limit


def main(binary, extended=False):
    out = csv.writer(sys.stdout)
    out.writerow(["tiers", "pair", "mode", "load_ns", "edit_ns", "process_ns", "result"])
    for n in ((256, 512) if extended else (32, 128, 256, 512)):
        results = {k: [] for k in ("text", "compose", "modules")}
        for pair in range(6):
            for k in (reversed(results) if pair % 2 else results):
                if pair - len(results[k]) >= 2:
                    continue
                start = time.perf_counter_ns()
                try:
                    p = subprocess.run([binary, k, str(n)], preexec_fn=limit, timeout=90 if extended else 12,
                                       text=True, capture_output=True, check=True)
                except subprocess.TimeoutExpired:
                    out.writerow([n, pair, k, "", "", "", "timeout"])
                    sys.stdout.flush()
                    continue
                elapsed = time.perf_counter_ns() - start
                times = dict(line.split() for line in p.stdout.splitlines()
                             if line.startswith(("load ", "edit ")))
                load, edit = int(times["load"]), int(times["edit"])
                out.writerow([n, pair, k, load, edit, elapsed, "checked"])
                sys.stdout.flush()
                results[k].append((load, edit, load + edit, elapsed))
        for k, rows in results.items():
            if len(rows) < 6:
                print(n, k, "incomplete", file=sys.stderr)
                continue
            print(n, k, "load/edit/sum/process ms",
                  *(round(statistics.median(column) / 1e6, 4) for column in zip(*rows)),
                  file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--extended"):
        sys.exit("Usage: amend.py BINARY [--extended]")
    main(sys.argv[1], len(sys.argv) == 3)
