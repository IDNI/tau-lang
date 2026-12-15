#!/usr/bin/env python3
"""Alternate one API call per process with the identity option off and on."""

import csv
import resource
import statistics
import subprocess
import sys
import time


def cases():
    def formula(w, names, expr, q="all"):
        return " ".join(f"{q} {v}:bv[{w}]" for v in names) + " (" + expr + ")"

    # Each identity follows by expansion in the word ring.
    for w in (9, 10, 64):
        yield f"square-{w}", formula(w, "xy", f"(x+y)*(x+y)=x*x+{{2}}:bv[{w}]*x*y+y*y"), True, True
    for w in (8, 9):
        yield f"difference-{w}", formula(w, "xy", "(x+y)*(x-y)=x*x-y*y"), True, True
    for w in (16, 17, 64):
        one, two = f"{{1}}:bv[{w}]", f"{{2}}:bv[{w}]"
        yield f"increment-{w}", formula(w, "x", f"(x+{one})*(x+{one})=x*x+{two}*x+{one}"), True, True
    yield "exchange-6", formula(6, "xyz", "(x+y)*(x+z)=x*x+x*z+y*x+y*z"), True, True
    yield "transfer-6", formula(6, "xyz", "(x-z)*(y+z)=x*y+(x-y)*z-z*z"), True, True
    # Consecutive integers have even product. x=2 separates x*x and x.
    yield "even-32", formula(32, "xy", "{2147483648}:bv[32]*(x*x*y+x*y)={0}:bv[32]"), True, True
    yield "unequal-32", formula(32, "x", "x*x=x"), False, True
    yield "witness-32", formula(32, "x", "x*x!=x", "ex"), True, True
    yield "different-32", formula(32, "xy", "x*x*y!=x*y*x", "ex"), False, True
    yield "bitwise-32", formula(32, "x", "(x & {3}:bv[32])={3}:bv[32]"), False, False
    yield "affine-32", formula(32, "x", "x+x={2}:bv[32]", "ex"), True, False


def limit():
    cap = 1536 << 20
    resource.setrlimit(resource.RLIMIT_AS, (cap, cap))


def main(binary, selected):
    out = csv.writer(sys.stdout)
    out.writerow(["case", "pair", "mode", "expected", "answer", "api_ns", "decisions", "process_ns", "source"])
    if set(selected) - {k for k, *_ in cases()}:
        sys.exit("unknown case")
    for name, src, sat, eligible in cases():
        if selected and name not in selected:
            continue
        expected = "sat" if sat else "unsat"
        times = {"off": [], "on": []}
        for pair in range(6):
            for mode in (("off", "on") if pair % 2 == 0 else ("on", "off")):
                start = time.perf_counter_ns()
                p = subprocess.run([binary, mode], input=src + "\n", text=True, stdout=subprocess.PIPE,
                                   timeout=21, check=True, preexec_fn=limit)
                elapsed = time.perf_counter_ns() - start
                answer, ns, hits = p.stdout.splitlines()[-1].split()
                out.writerow([name, pair, mode, expected, answer, ns, hits, elapsed, src])
                sys.stdout.flush()
                if answer == "unanswered" and mode == "off" and hits == "0":
                    continue
                if answer != expected or (int(hits) > 0) != (mode == "on" and eligible):
                    sys.exit(f"{name} {mode} failed with {answer}, {hits} decisions")
                times[mode].append(int(ns) / 1e6)
            if pair + 1 - len(times["off"]) == 2:
                break
        if len(times["off"]) != 6:
            print(name, "incomplete", file=sys.stderr)
            continue
        a, b = (statistics.median(times[m]) for m in ("off", "on"))
        print(name, f"{a:.3f} / {b:.3f} ms  {a/b:.2f}x", file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: replay.py BINARY [CASE...]")
    main(sys.argv[1], sys.argv[2:])
