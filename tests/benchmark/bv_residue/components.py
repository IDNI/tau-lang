#!/usr/bin/env python3
"""Compare two builds with bv-residue-decision enabled in both. Run on Linux."""

import csv
import hashlib
import statistics
import sys
import time

from replay import run


def cases():
    for width in (24, 64, 127, 256, 384):
        typ = f":bv[{width}]"

        def c(n):
            return "{" + str(n) + "}" + typ

        def pair(a, b):
            return f"ex x{typ} ex y{typ} (({a}) && ({b}))"

        # 11 + 16 = 27. An odd product would require two odd factors.
        for rhs in (176, 177):
            yield f"product{rhs}-{width}", pair("x+y=" + c(27), "x*y=" + c(rhs)), rhs == 176, False, True
        if width not in (24, 64):
            continue
        yield f"weighted-{width}", pair(c(2) + "*x+" + c(3) + "*y=" + c(70), "y*x=" + c(176)), True, False, True
        yield f"squares-{width}", pair("x+y=" + c(27), "x*x+y*y=" + c(377)), True, False, True
        yield f"parity-{width}", pair("x*x+y*y=" + c(378), "x+y=" + c(27)), False, False, True
        yield f"independent-{width}", pair("x*x=" + c(9), "y*y=" + c(4)), True, False, True
        edges = ["x+y=" + c(27), "y+z=" + c(19), "x-z=" + c(9), "x*y=" + c(176)]
        source = f"ex x{typ} ex y{typ} ex z{typ} (" + " && ".join(f"({e})" for e in edges) + ")"
        yield f"cycle-{width}", source, False, False, True

        # Controls that keep the same dispatch in both builds.
        yield f"no-link-{width}", pair(c(2) + "*x+" + c(2) + "*y=" + c(54), "x*y=" + c(176)), True, False, False
        yield f"bare-{width}", f"ex x{typ} ex y{typ} (x*y={c(177)})", True, False, False
        yield f"linear-{width}", pair("x+y=" + c(27), "x-y=" + c(5)), True, True, True
        yield f"unary-{width}", f"ex x{typ} (x*x={c(9)})", True, True, True
        yield f"bitwise-{width}", pair("x+y=" + c(27), "(x & " + c(3) + ")=" + c(3)), True, False, False

    for width in (96, 160, 224, 256):
        typ = f":bv[{width}]"
        modulus = 1 << width

        def word(tag):
            digest = hashlib.sha256(f"tau-wide/{width}/{tag}".encode()).digest()
            return int.from_bytes(digest, "big") % modulus

        # Completing the square gives (x-u)^2 = k*d^2. For k=1 take
        # u+d and u-d. For k=5 the odd part would square to 5 mod 8.
        u = word("centre") | 1
        d = (word("delta") | 1) << (width // 4)
        for k in (1, 5):
            total, product = 2 * u % modulus, (u * u - k * d * d) % modulus
            source = f"ex x{typ} ex y{typ} ((x+y={{{total}}}{typ}) && (x*y={{{product}}}{typ}))"
            yield f"wide{k}-{width}", source, k == 1, False, True


def main(prior, candidate):
    out = csv.writer(sys.stdout)
    out.writerow(["case", "pair", "mode", "expected", "answer", "api_ns", "decisions", "process_ns", "source"])
    for name, source, sat, old_hit, new_hit in cases():
        expected = "sat" if sat else "unsat"
        trials = [("prior", prior, old_hit), ("candidate", candidate, new_hit)]
        samples = {"prior": [], "candidate": []}
        missing = 0
        for pair in range(8):
            for mode, binary, eligible in (trials if pair % 2 == 0 else reversed(trials)):
                start = time.perf_counter_ns()
                answer, ns, hits = run(binary, "on", source)
                elapsed = time.perf_counter_ns() - start
                out.writerow([name, pair, mode, expected, answer, ns, hits, elapsed, source])
                if mode == "prior" and answer == "unanswered" and not hits:
                    missing += 1
                    continue
                if answer != expected or (hits > 0) != eligible:
                    sys.exit(f"{name} {mode} failed with {answer}, {hits} decisions")
                samples[mode].append(ns / 1e6)
            if missing >= 2:
                break
        if missing:
            print(f"{name}  {missing} unanswered in prior build", file=sys.stderr)
            continue
        old, new = (statistics.median(samples[k]) for k in ("prior", "candidate"))
        print(f"{name}  {old:.3f} / {new:.3f} ms  {old/new:.2f}x", file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: components.py PRIOR_BINARY CANDIDATE_BINARY")
    main(*sys.argv[1:])
