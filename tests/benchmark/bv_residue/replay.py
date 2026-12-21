#!/usr/bin/env python3
"""Replay both BV settings on Linux. Write raw CSV to stdout and medians to stderr."""

import csv
import hashlib
import resource
import statistics
import subprocess
import sys


def cases():
    for width in (24, 64, 127, 256, 384):
        typ = f":bv[{width}]"
        modulus = 1 << width

        def c(n):
            return "{" + str(n % modulus) + "}" + typ

        def single(name, expr, sat, eligible=True):
            return name + str(width), sat, eligible, f"ex x{typ} ({expr})"

        seed = hashlib.sha512(f"root/a/{width}".encode()).digest()
        a = (int.from_bytes(seed, "little") % modulus) | 1
        # Plant an odd witness. An odd square is always 1 modulo 8.
        yield single("squareYes", f"x*x={c(a*a)}", True)
        yield single("squareNo", f"x*x={c(8*(a//8)+5)}", False)
        if width not in (24, 64, 384):
            continue
        yield single("quarticYes", f"(x*x*x*x)+({c(2)}*x*x)={c(a**4+2*a*a)}", True)
        # The left side is even. In the pair, the square forces x odd,
        # whereas the cube would have to be even.
        yield single("cubeNo", f"({c(8)}*x*x*x)+(x*x)+x={c(a)}", False)
        yield single("pairNo", f"((x*x={c(a*a)}) && (x*x*x={c(a**3+1)}))", False)
        yield single("fallback", f"(x & {c(3)})={c(1)}", True, False)

        # Adding the rows gives 4x = 4a or 4x = 4a + 1.
        for tag, rhs, sat in (("odd", a, False), ("even", a + 1, True)):
            delta = 4 * a + (0 if sat else 1) - rhs
            source = (f"ex x{typ} ex y{typ} (({c(3)}*x+y={c(rhs)}) "
                      f"&& (x-y={c(delta)}))")
            yield f"coupled{tag}{width}", sat, True, source

    # Both triangles fix 2a, once to zero and once to rhs.
    for rhs in (2, 0):
        prefix = " ".join(f"ex {v}:bv[64]" for v in "abcde")
        edges = ("ab", "bc", "ca", "ad", "de", "ea")
        rows = [f"({u}+{v}={{{rhs if i == 5 else 0}}}:bv[64])"
                for i, (u, v) in enumerate(edges)]
        yield f"graph{rhs}", rhs == 0, True, prefix + " (" + " && ".join(rows) + ")"


def limit():
    cap = 1536 << 20
    resource.setrlimit(resource.RLIMIT_AS, (cap, cap))


def run(binary, mode, source):
    result = subprocess.run([binary, mode], input=source + "\n", text=True,
                            stdout=subprocess.PIPE, preexec_fn=limit,
                            timeout=6, check=True)
    answer, ns, hits = result.stdout.splitlines()[-1].split()
    return answer, int(ns), int(hits)


def main(binary):
    out = csv.writer(sys.stdout)
    out.writerow(["case", "pair", "mode", "expected", "answer", "api_ns", "decisions", "source"])
    for name, sat, eligible, source in cases():
        expected = "sat" if sat else "unsat"
        samples = {"on": [], "off": []}
        missing = 0
        for pair in range(8):
            order = ("on", "off") if pair % 2 else ("off", "on")
            for mode in order:
                answer, ns, hits = run(binary, mode, source)
                out.writerow([name, pair, mode, expected, answer, ns, hits, source])
                if answer == "unanswered" and mode == "off" and hits == 0:
                    missing += 1
                    continue
                if answer != expected or (hits > 0) != (eligible and mode == "on"):
                    sys.exit(f"{name} {mode} failed with {answer}, {hits} decisions")
                samples[mode].append(ns / 1e6)
            if missing >= 2:
                break
        if missing:
            print(f"{name}  {missing} unanswered off, on {samples['on']} ms", file=sys.stderr)
            continue
        off, on = samples["off"], samples["on"]
        wins = sum(y < x for x, y in zip(off, on))
        print(f"{name}  {statistics.median(off):.3f} / {statistics.median(on):.3f} ms"
              f"  {wins}/8 faster", file=sys.stderr)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: replay.py PATH_TO_BV_RESIDUE_REPLAY")
    main(sys.argv[1])
