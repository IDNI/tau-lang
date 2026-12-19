#!/usr/bin/env python3
"""Measure one or more widths in two Linux builds, with the modular option on."""

import csv
import resource
import statistics
import subprocess
import sys
import time

from replay import limit


def cases(w):
    t = f":bv[{w}]"

    def c(n):
        return "{" + str(n) + "}" + t

    def form(names, body):
        return " ".join(f"ex {v}{t}" for v in names) + " (" + body + ")"

    # The witnesses are (1,173), (1,6), (3,4), (1,131), and (1,1,165).
    # Squares sum to 0, 1 or 2 modulo four, never 3.
    yield "product", form("xy", f"x*y={c(173)}"), True, False, True
    yield "squares", form("xy", f"x*x+y*y={c(37)}"), True, False, True
    yield "obstruction", form("xy", f"x*x+y*y={c(11)}"), False, False, True
    yield "quadratic", form("xy", f"x*x+x*y+y*y={c(37)}"), True, False, True
    yield "repeated", form("xy", f"x*x*y={c(131)}"), True, False, True
    yield "triple", form("xyz", f"x*y*z={c(165)}"), True, False, True
    # One assignment must solve both equations. Set x=1.
    yield "shared", form("xyz", f"(x*y={c(119)}) && (x*z={c(91)})"), True, False, True
    if w <= 64:
        yield "linked", form("xy", f"(x+y={c(27)}) && (x*y={c(176)})"), True, True, True
        yield "symmetric", form("xy", f"(x*x+y*y={c(37)}) && (x*y={c(6)})"), True, False, True
        yield "bitwise", form("x", f"(x & {c(7)})={c(3)}"), True, False, False
        # x=y=8 is a solution, but no pair of representatives reaches 64.
        yield "singular", form("xy", f"(x*x)*(y*y)={c(4096)}"), True, False, False


def extended_limit():
    resource.setrlimit(resource.RLIMIT_AS, (3 << 30, 3 << 30))


def main(old, new, widths, extended=False, examples=None):
    seconds, cap, outer = (60, extended_limit, 70) if extended else (15, limit, 21)
    out = csv.writer(sys.stdout)
    out.writerow(["width", "case", "pair", "mode", "expected", "answer", "api_ns",
                  "decisions", "process_ns", "source"])
    for w in map(int, widths):
        for name, src, sat, before, after in (examples or cases)(w):
            if extended and (w, name) not in ((320, "quadratic"), (384, "squares"), (384, "quadratic")):
                continue
            expected = "sat" if sat else "unsat"
            builds = [("prior", old, before), ("candidate", new, after)]
            times = {"prior": [], "candidate": []}
            for i in range(6):
                for mode, exe, hit in (builds if i % 2 == 0 else reversed(builds)):
                    start = time.perf_counter_ns()
                    p = subprocess.run([exe, "on", str(seconds)], input=src + "\n", text=True,
                                       stdout=subprocess.PIPE, timeout=outer, check=True, preexec_fn=cap)
                    elapsed = time.perf_counter_ns() - start
                    answer, ns, count = p.stdout.splitlines()[-1].split()
                    out.writerow([w, name, i, mode, expected, answer, ns, count, elapsed, src])
                    sys.stdout.flush()
                    if mode == "prior" and answer == "unanswered" and count == "0":
                        continue
                    if answer != expected or bool(int(count)) != hit:
                        sys.exit(f"{name} {w} {mode} failed with {answer}, {count} decisions")
                    times[mode].append(int(ns) / 1e6)
                if i + 1 - len(times["prior"]) == 2:
                    break
            if len(times["prior"]) != 6:
                print(w, name, "incomplete", file=sys.stderr)
                continue
            a, b = (statistics.median(times[m]) for m in ("prior", "candidate"))
            print(w, name, f"{a:.3f} / {b:.3f} ms  {a/b:.2f}x", file=sys.stderr)


if __name__ == "__main__":
    extended = sys.argv[-1] == "--extended"
    if extended:
        sys.argv.pop()
    if len(sys.argv) < 4:
        sys.exit("usage: lift.py PRIOR_BINARY CANDIDATE_BINARY WIDTH [WIDTH...] [--extended]")
    main(sys.argv[1], sys.argv[2], sys.argv[3:], extended)
