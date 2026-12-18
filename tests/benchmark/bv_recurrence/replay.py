# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Compare every emitted word with an independent Python integer model. Linux."""
import argparse
import csv
import random
import resource
import subprocess
import sys
import time
from statistics import median


def example(kind, w, n, constant=False):
    q = 1 << w
    rng = random.Random(7919 * w + n)
    arity = 1
    if kind == "increment":
        state = (3,)
        rhs = ["x + u"]
        def update(x, u):
            return (x + u,)
    elif kind == "transfer":
        state = (2, 5)
        rhs = ["x - u", "y + u"]
        def update(x, y, u):
            return x - u, y + u
    elif kind == "fee":
        state, arity = (2, 5, 0), 2
        rhs = ["x - u - v", "y + u", "z + v"]
        def update(x, y, z, u, v):
            return x - u - v, y + u, z + v
    elif kind == "coupled":
        state = (3, 6)
        rhs = ["x + Y", "{2} * X + y + u"]
        def update(x, y, u):
            a = -x - y - u
            return a, a - x
    elif kind == "shift":
        state = (0, 0, 0)
        rhs = ["x + u", "y + x", "z + y"]
        def update(x, y, z, u):
            return x + u, y + x, z + y
    else:
        raise ValueError(kind)
    words = {"u": "i1[t]", "v": "i2[t]"}
    for i, var in enumerate("xyz", 1):
        words[var] = f"o{i}[t-1]"
        words[var.upper()] = f"o{i}[t]"
    def fmt(t):
        return t if t in "+-*" else f"{words.get(t, t)}:bv[{w}]"
    init = " && ".join(f"o{i}[0]:bv[{w}] = {{{a}}}:bv[{w}]" for i, a in enumerate(state, 1))
    step = " && ".join(f"o{i}[t]:bv[{w}] = " + " ".join(map(fmt, r.split()))
                       for i, r in enumerate(rhs, 1))
    spec = f"{init} && always ({step})."
    lines = [spec]
    expected = [state]
    for tick in range(n):
        data = (3,) if constant else tuple(
            (q-1, 0, 1)[tick] if tick < 3 else rng.randrange(q) for _ in range(arity))
        state = tuple(a % q for a in update(*state, *data))
        lines.append(" ".join(f"i{i} {a:0{w}b}" for i, a in enumerate(data, 1)))
        expected.append(state)
    return lines, expected


def limit():
    resource.setrlimit(resource.RLIMIT_AS, (1536 << 20, 1536 << 20))


def measure(binary, mode, lines, expected, w, timeout=12):
    args = [binary, mode]
    if mode == "end":
        args.append(str(len(expected) - 1))
        lines = lines[:2]
        expected = [expected[0], expected[-1]]
    source = "\n".join(lines) + "\n"
    start = time.monotonic_ns()
    try:
        proc = subprocess.run(args, text=True, input=source, capture_output=True,
                              timeout=timeout, preexec_fn=limit)
    except subprocess.TimeoutExpired:
        return "timeout", 0, 0, 0, time.monotonic_ns() - start
    wall = time.monotonic_ns() - start
    if proc.returncode:
        print(mode, proc.returncode, proc.stderr[-400:], file=sys.stderr)
        return f"exit{proc.returncode}", 0, 0, 0, wall
    rows = proc.stdout.splitlines()
    timing, = [r for r in rows if r.startswith("times ")]
    parse, prepare, run = map(int, timing.split()[1:])
    actual = [r[3:].split() for r in rows if r == "out" or r.startswith("out ")]
    if len(actual) != len(expected):
        raise ValueError((mode, "row count", len(actual), len(expected)))
    for tick, (items, want) in enumerate(zip(actual, expected)):
        formatted = [f"o{i}={v}" if mode == "tau" else f"o{i}={v:0{w}b}"
                     for i, v in enumerate(want, 1)]
        if items != formatted:
            raise ValueError((mode, lines[0], tick, items, formatted))
    return "ok", parse, prepare, run, wall


def main():
    p = argparse.ArgumentParser()
    p.add_argument("binary")
    p.add_argument("--pairs", type=int, default=6)
    g = p.add_mutually_exclusive_group()
    g.add_argument("--endpoints", action="store_true")
    g.add_argument("--sustained", action="store_true")
    a = p.parse_args()
    cases = [("increment", w, 32) for w in (8, 24)]
    cases += [("transfer", w, 32) for w in (8, 24, 64, 384)]
    cases += [("fee", 24, 32), ("coupled", 4, 32), ("coupled", 24, 32),
              ("shift", 8, 32), ("transfer", 24, 1), ("transfer", 24, 128)]
    modes = ["tau", "plan"]
    if a.sustained:
        cases = [("transfer", 24, 16384)]
    if a.endpoints:
        cases = [("transfer", 24, n) for n in (1, 32, 65536)]
        modes = ["plan", "end"]
    output = csv.writer(sys.stdout, lineterminator="\n")
    output.writerow(["case", "width", "transitions", "pair", "mode", "status",
                     "parse_ns", "prepare_ns", "run_ns", "wall_ns"])
    for kind, w, n in cases:
        lines, expected = example(kind, w, n, a.endpoints)
        ratios = []
        failed = 0
        for i in range(a.pairs):
            results = {}
            for mode in modes[::1 if i % 2 == 0 else -1]:
                r = results[mode] = measure(a.binary, mode, lines, expected, w,
                                            120 if a.sustained else 12)
                output.writerow([kind, w, n, i, mode, *r])
                sys.stdout.flush()
            x, y = (results[m] for m in modes)
            if x[0] != "ok" or y[0] != "ok":
                failed += 1
                if failed >= 2:
                    break
                continue
            ratios.append([sum(x[1:4])/sum(y[1:4]), x[3]/y[3], x[4]/y[4]])
        print(kind, w, n, len(ratios), "complete pairs, median cold/run/wall",
              [round(median(v), 2) for v in zip(*ratios)], file=sys.stderr)
        if failed and not a.endpoints and n == 32:
            cases.append((kind, w, 1))


if __name__ == "__main__":
    main()
