#!/usr/bin/env python3
"""Replay ordered approvals and fee tiers. Optionally supply the previous plan binary."""
import csv
import statistics
import subprocess
import sys

from replay import one


def approvals(n, veto, width=24, reverse=False):
    def var(i):
        return f"i{i}[t]:bv[{width}]"

    edges = [f"{var(i)} < {var(i+1)}" for i in range(1, n)]
    if reverse:
        edges.reverse()
    guard = " && ".join([f"{var(1)} >= {{1}}:bv[{width}]", *edges])
    spec = (f"always ((({guard}) -> o1[t]:bv[1] = {{1}}:bv[1]) && "
            f"({var(n)} <= {{{veto}}}:bv[{width}] -> o1[t]:bv[1] = {{0}}:bv[1])).")

    def valid(row):
        heights = [int(row[f"i{i}"], 2) for i in range(1, n+1)]
        return (len(row) == n and all(len(x) == width for x in row.values())
                and 1 <= heights[0] and heights[-1] <= veto
                and all(x < y for x, y in zip(heights, heights[1:])))

    return spec, [], [0, 1] if n <= veto else [], valid


def signers(n):
    guard = " && ".join(f"i{i}[t]:bv[24] != {{0}}:bv[24]" for i in range(1, n+1))
    spec = f"always ((({guard}) -> o1[t]:bv[1] = {{1}}:bv[1]) && o1[t]:bv[1] = {{0}}:bv[1])."

    def valid(row):
        return len(row) == n and all(len(row[f"i{i}"]) == 24
                                     and int(row[f"i{i}"], 2) for i in range(1, n+1))

    return spec, [], [0, 1], valid


def fees(n):
    # Reverse source order. Leave the last amount of each group unconstrained.
    terms = [f"((i1[t]:bv[24] >= {{{4*i}}}:bv[24] && i1[t]:bv[24] < {{{4*i+3}}}:bv[24])"
             f" -> o1[t]:bv[24] = {{{i+1}}}:bv[24])" for i in reversed(range(n))]
    amounts = [(i*37) % (4*n) for i in range(512)]
    return ("always (" + " && ".join(terms) + ").",
            [f"i1 {v:024b}" for v in amounts],
            [{} if v % 4 == 3 else {"o1": v//4 + 1} for v in amounts], None)


def cycle(strict):
    def var(i):
        return f"i{i}[t]:bv[24]"

    ops = ["<="] * 12
    if strict:
        ops[7] = "<"
    edges = [f"{var(i+1)} {op} {var((i+1)%12+1)}" for i, op in enumerate(ops)]
    text = (f"always ((({' && '.join(edges)}) -> o1[t]:bv[1] = {{1}}:bv[1]) && "
            f"({var(1)} != {{0}}:bv[24] -> o1[t]:bv[1] = {{0}}:bv[1])).")

    def valid(row):
        return (not strict and set(row) == {f"i{i+1}" for i in range(12)}
                and len(set(row.values())) == 1 and len(row["i1"]) == 24 and int(row["i1"], 2) > 0)

    return text, [], [] if strict else [0, 1], valid


def join(hi):
    guard = ("i1[t]:bv[24] >= {8}:bv[24] && i2[t]:bv[24] >= {5}:bv[24]"
             " && i1[t]:bv[24] < i3[t]:bv[24] && i2[t]:bv[24] <= i3[t]:bv[24]"
             " && i3[t]:bv[24] != {9}:bv[24]")
    text = (f"always ((({guard}) -> o1[t]:bv[1] = {{1}}:bv[1]) && "
            f"(i3[t]:bv[24] <= {{{hi}}}:bv[24] -> o1[t]:bv[1] = {{0}}:bv[1])).")

    def valid(row):
        a, b, c = (int(row[k], 2) for k in ("i1", "i2", "i3"))
        return (len(row) == 3 and all(len(x) == 24 for x in row.values())
                and 8 <= a < c <= hi and 5 <= b <= c and c != 9)

    return text, [], [0, 1] if hi >= 10 else [], valid


def cases():
    for strict in [False, True]:
        yield f"cycle-{int(strict)}", cycle(strict)
    for hi in [9, 10]:
        yield f"join-{hi}", join(hi)
    for n in (4, 5, 32, 64):
        for h in (n-1, n):
            yield f"approval-{n}-{h}", approvals(n, h, reverse=n == 64)
    yield "wide-8", approvals(8, 8, 384, True)
    for n in (13, 14):
        yield f"signers-{n}", signers(n)
    for n in (8, 32, 128, 256, 512):
        yield f"fees-{n}", fees(n)


def main(binary, previous=None):
    out = csv.writer(sys.stdout)
    out.writerow(["case", "pair", "arm", "events", "parse_ns", "prepare_ns", "run_ns",
                  "process_ns", "result"])
    for name, (text, events, expected, valid) in cases():
        # Generic step fills unconstrained outputs. Use the same forced-output API for fees.
        refs = ([] if events else [("tau", binary, "tau")])
        if previous:
            refs.append(("previous", previous, "plan"))
        arms = [*refs, ("candidate", binary, "plan")]
        data = {k: [] for k, _, _ in arms}
        for i in range(6):
            for k, path, mode in (reversed(arms) if i % 2 else arms):
                if i - len(data[k]) >= 2:
                    continue
                try:
                    times, reply, witness = one(path, mode, "step" if events else "core", text, events)
                except (subprocess.TimeoutExpired, RuntimeError) as exc:
                    out.writerow([name, i, k, len(events), "", "", "", "", str(exc)])
                    continue
                if reply != expected:
                    raise ValueError((name, k, reply, expected))
                if mode == "plan" and valid:
                    row = dict(item.split("=") for item in witness.split()[1:])
                    if bool(witness) != bool(reply) or (reply and not valid(row)):
                        raise ValueError((name, k, witness))
                data[k].append(times)
                out.writerow([name, i, k, len(events), *times, "checked"])
            sys.stdout.flush()
        for k, _, _ in refs:
            if len(data[k]) != 6 or len(data["candidate"]) != 6:
                print(name, k, "incomplete", file=sys.stderr)
                continue
            for stage, f in [("prepare", lambda t: t[1]), ("cold", lambda t: sum(t[:3])),
                             ("process", lambda t: t[3]), ("steps", lambda t: t[2])]:
                if stage == "steps" and not events:
                    continue
                a, b = [[f(t) for t in data[m]] for m in (k, "candidate")]
                x, y = statistics.median(a), statistics.median(b)
                print(name, k, stage, x, y, round(x/y, 2),
                      round(min(u/v for u, v in zip(a, b)), 2), file=sys.stderr)


if __name__ == "__main__":
    main(*sys.argv[1:])
