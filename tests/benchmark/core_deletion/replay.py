#!/usr/bin/env python3
"""Run one fresh Tau process per core query, alternating the two settings."""
import csv
import resource
import statistics
import subprocess
import sys
import time


def cases(n, stress=False):
    # Each filler has its own output and can be satisfied independently.
    flags = [f"o{100+i}[t]:sbf = {i % 2}" for i in range(n - 2)]

    def insert(items, left, right, pos):
        rows = items.copy()
        rows.insert(pos[0], left)
        rows.insert(pos[1], right)
        return "always (" + " && ".join(f"({row})" for row in rows) + ")."

    if not stress:
        positions = [("early", (0, 1)), ("split", (n//3, 2*n//3)), ("late", (n-2, n-1))]
        for name, pos in positions:
            yield "flags-" + name, "sat", insert(flags, "o5[t]:sbf = 1", "o5[t]:sbf = 0", pos), 2
    for width in ((8,) if stress else (8, 16)):
        # Spending approvals disagree only on some inputs. Satisfiable
        # traces exist, but the output cannot meet both rules for all inputs.
        keys = [f"(i{20+i}[t]:bv[{width}] = {{{i+1}}}:bv[{width}] -> "
                f"o{100+i}[t]:bv[24] = {{1}}:bv[24])" for i in range(n-2)]
        approve = "i1[t]:bv[24] > {1000}:bv[24] -> o5[t]:bv[24] = {1}:bv[24]"
        veto = f"!(i18[t]:bv[{width}] = {{3}}:bv[{width}]) -> o5[t]:bv[24] = {{0}}:bv[24]"
        if stress:
            yield "approval-early", "real", insert(keys, approve, veto, (0, 1)), 2
            yield "approval-split", "real", insert(keys, approve, veto, (n//3, 2*n//3)), 2
        else:
            yield f"approval-{width}", "real", insert(keys, approve, veto, (n-2, n-1)), 2
    if stress:
        # Every excluded value is needed, as is the upper bound.
        extra = [f"x:bv[24] != {{{i}}}:bv[24]" for i in range(n-1)]
        extra.append(f"x:bv[24] < {{{n-1}}}:bv[24]")
        yield "dense", "sat", " && ".join(extra) + ".", n
        return
    # Hypothetical activation rules disagree when the thresholds overlap.
    allow = "i2[t]:bv[16] >= {67}:bv[16] -> o8[t]:bv[1] = {1}:bv[1]"
    veto = "i2[t]:bv[16] < {70}:bv[16] -> o8[t]:bv[1] = {0}:bv[1]"
    yield "vote", "real", insert(flags, allow, veto, (0, n-1)), 2
    yield "consistent", "sat", insert(flags, "o5[t]:sbf = 1", "o6[t]:sbf = 0", (0, n-1)), 0


def controls(stress=False):
    if stress:
        yield "undecided-whole", "sat", "(fex x (x + y:bv[4])) = 0.", -1
        return
    yield "warm-up", "sat", ("(always (o2[t-1]:sbf = 0 && o3[t]:sbf = 1 && o1[t]:sbf = 1))"
                            " && (o3[1]:sbf = 0) && (o1[0]:sbf = 0)."), 2
    yield "last-conflict", "sat", "always (o1[t]:sbf = 0 && o1[t]:sbf = 1 && o2[t]:sbf = 1 && o2[t]:sbf = 0).", 2
    yield "duplicate", "sat", "always (o1[t]:sbf = 0 && o1[t]:sbf = 0 && o1[t]:sbf = 1).", 2
    yield "invalid", "sat", "not a spec ((", -1
    yield "undecided", "sat", "a & b = 1 && a | b = 0 && (fex x (x * y:bv[4])) = 0.", 2


def limit():
    resource.setrlimit(resource.RLIMIT_AS, (1536 << 20, 1536 << 20))


def probe(binary, mode, kind, text):
    start = time.perf_counter_ns()
    p = subprocess.run([binary, mode, kind], input=text + "\n", text=True,
                       timeout=8, capture_output=True, check=True, preexec_fn=limit)
    wall = time.perf_counter_ns() - start
    lines = p.stdout.splitlines()
    where = next(i for i, line in enumerate(lines) if line.startswith("core "))
    _, ns, checks, volume, warnings, status = lines[where].split()
    result = lines[where+1:] if status == "ok" else None
    return int(ns), wall, int(checks), int(volume), int(warnings), result


def main(binary, sizes, stress):
    w = csv.writer(sys.stdout)
    w.writerow(["case", "kind", "pair", "mode", "api_ns", "process_ns", "checks",
                "clause_visits", "warnings", "result", "source"])
    corpus = list(controls(stress))
    for n in sizes:
        corpus.extend((f"{name}-{n}", k, s, expected) for name, k, s, expected in cases(n, stress))
    for name, kind, text, expected in corpus:
        times = {"on": [], "off": []}
        misses = 0
        for pair in range(6):
            answers = {}
            for mode in (("off", "on") if pair % 2 == 0 else ("on", "off")):
                try:
                    data = probe(binary, mode, kind, text)
                except subprocess.TimeoutExpired:
                    w.writerow([name, kind, pair, mode, "", "", "", "", "", "timeout", text])
                    continue
                w.writerow([name, kind, pair, mode, *data, text])
                if (len(data[-1]) if data[-1] is not None else -1) != expected:
                    sys.exit(f"unexpected verdict in {name} {mode}: {data}")
                if name == "undecided" and not data[-2]:
                    sys.exit(f"missing subset warning in {mode}")
                answers[mode] = data
            sys.stdout.flush()
            if len(answers) < 2:
                misses += 1
                if misses == 2:
                    break
                continue
            if answers["on"][-1] != answers["off"][-1]:
                sys.exit(f"core disagreement in {name}: {answers}")
            for mode in answers:
                times[mode].append(answers[mode][0] / 1e6)
        a, b = times["off"], times["on"]
        if len(a) == 6:
            print(name, statistics.median(a), statistics.median(b),
                  sum(y < x for x, y in zip(a, b)), file=sys.stderr)
        else:
            print(name, "incomplete", len(a), file=sys.stderr)


if __name__ == "__main__":
    stress = "--stress" in sys.argv[2:]
    sizes = [int(x) for x in sys.argv[2:] if x != "--stress"] or [8, 16, 32]
    if any(n < 4 or n > 256 for n in sizes):
        sys.exit("expected sizes from 4 through 256")
    main(sys.argv[1], sizes, stress)
