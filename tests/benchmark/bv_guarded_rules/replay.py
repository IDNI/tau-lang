#!/usr/bin/env python3
"""Compare actual Tau SDK calls and a guarded plan. Linux, Python 3.9+."""
import csv
import hashlib
import json
import resource
import statistics
import subprocess
import sys
import time


def lit(value, width):
    return f"{{ #x{value:0{width//4}x} }}:bv[{width}]"


def account(n, width):
    # The shared specification includes the amount pass-through. The
    # single-account specification has just the decision, as in issue 211.
    limits = (1000, 10000, 100000)

    def key(k, j):
        return ((1 << (width - 1)) if width > 16 else 0) + 3*k + j + 1

    def output(k):
        return "o5" if n == 1 else f"o{1000+k}"

    clauses = [] if n == 1 else ["o1[t]:bv[24] = i1[t]:bv[24]"]
    for k in range(1, n+1):
        tests = [f"(i1[t]:bv[24] > {lit(limits[j], 24)} && "
                 f"!(i{18+j}[t]:bv[{width}] = {lit(key(k,j), width)}))"
                 for j in (2, 1, 0)]
        target = output(k) + "[t]:bv[24]"
        clauses.append(f"(({' || '.join(tests)}) ? ({target} = {lit(0,24)})"
                       f" : ({target} = {lit(1,24)}))")
    spec = "always (" + " && ".join(f"({c})" for c in clauses) + ")."
    events, answers = [], []
    for i in range(32):
        amount = (0, 1000, 1001, 10000, 10001, 100000, 100001, 16777215)[i % 8]
        k = (7*i + i//8) % n + 1
        values = [key(k, j) if j != i//8 else 0 for j in range(3)]
        row = [f"i1 {amount:024b}"] + [f"i{18+j} {v:0{width}b}" for j, v in enumerate(values)]
        events.append(" ".join(row))
        ans = {} if n == 1 else {"o1": amount}
        for a in range(1, n+1):
            ans[output(a)] = int(all(amount <= t or v == key(a, j)
                                     for j, (t, v) in enumerate(zip(limits, values))))
        answers.append(ans)
    return spec, events, answers


def cases():
    for n, width in [(1,16), (1,384), (4,16), (4,384), (16,16)]:
        s, rows, ans = account(n, width)
        yield f"spend-{n}-{width}", "step", s, rows, ans
    # The host supplies a per-account limit and expected signer as
    # separate inputs. Exercise the same program with changing rows.
    for width in (16, 384):
        s = (f"always ((i1[t]:bv[24] > i11[t]:bv[24] && !(i18[t]:bv[{width}] = "
             f"i28[t]:bv[{width}])) ? o5[t]:bv[24] = {{0}}:bv[24] : o5[t]:bv[24] = {{1}}:bv[24]).")
        events, ans = [], []
        for i in range(32):
            cap, key = 1000+i, (1 << (width-1)) + i
            amount, signer = cap + i % 3 - 1, key ^ (i % 2)
            events.append(f"i1 {amount:024b} i11 {cap:024b} i18 {signer:0{width}b} i28 {key:0{width}b}")
            ans.append({"o5": int(amount <= cap or signer == key)})
        yield f"parameter-{width}", "step", s, events, ans
    for lo in (5, 6):
        s = (f"always (((i1[t]:bv[3] >= {{{lo}}}:bv[3] && i1[t]:bv[3] < i2[t]:bv[3]) "
             "-> o1[t]:bv[3] = {0}:bv[3]) && (i2[t]:bv[3] < i3[t]:bv[3] -> o1[t]:bv[3] = {1}:bv[3])).")
        yield f"order-{lo}", "core", s, [], [0, 1] if lo == 5 else []
    # A quorum and a veto. Equal boundaries test strictness.
    for hi in (67, 68):
        s = (f"always ((i2[t]:bv[16] >= {{67}}:bv[16] -> o8[t]:bv[1] = {{1}}:bv[1]) && "
             f"(i2[t]:bv[16] < {{{hi}}}:bv[16] -> o8[t]:bv[1] = {{0}}:bv[1])).")
        yield f"vote-{hi}", "real", s, [], [int(hi == 67)]
        yield f"vote-core-{hi}", "core", s, [], [] if hi == 67 else [0, 1]
    tie = ["o3[t]:bv[3] = {0}:bv[3]", "i3[t]:bv[3] >= {4}:bv[3] -> o4[t]:bv[3] = {1}:bv[3]",
           "i3[t]:bv[3] <= {4}:bv[3] -> o4[t]:bv[3] = {0}:bv[3]",
           "i3[t]:bv[3] = {7}:bv[3] -> o4[t]:bv[3] = {0}:bv[3]", "o3[t]:bv[3] = {1}:bv[3]"]
    yield "tie", "core", "always (" + " && ".join(f"({c})" for c in tie) + ").", [], [1, 3]
    for width, n, at in [(16,8,0), (384,8,3), (16,16,14), (16,32,0)]:
        rules = [f"i{20+j}[t]:bv[{width}] = {{{j+1}}}:bv[{width}] -> o{100+j}[t]:bv[24] = {{1}}:bv[24]"
                 for j in range(n-2)]
        rules[at:at] = ["i1[t]:bv[24] > {1000}:bv[24] -> o5[t]:bv[24] = {1}:bv[24]",
                        f"!(i18[t]:bv[{width}] = {{3}}:bv[{width}]) -> o5[t]:bv[24] = {{0}}:bv[24]"]
        s = "always (" + " && ".join(f"({c})" for c in rules) + ")."
        yield f"approval-{width}-{n}", "core", s, [], [at, at+1]


def limit():
    resource.setrlimit(resource.RLIMIT_AS, (1536 << 20, 1536 << 20))


def one(binary, mode, op, s, events, only=None):
    args = [binary, mode, op] + ([only] if only else [])
    payload = "\n".join([s, *events]) + "\n"
    start = time.perf_counter_ns()
    p = subprocess.run(args, input=payload, capture_output=True, text=True,
                       preexec_fn=limit, timeout=12)
    wall = time.perf_counter_ns() - start
    if p.returncode:
        raise RuntimeError(f"exit {p.returncode} {p.stderr[-150:]}")
    lines = p.stdout.splitlines()
    k = next(i for i, line in enumerate(lines) if line.startswith("times "))
    parse, prep, run = map(int, lines[k].split()[1:])
    witness = next((x for x in lines if x.startswith("witness ")), "")
    if op != "step":
        answer = list(map(int, lines[k+1].split()[1:]))
    else:
        answer = [{key: int(value, 2 if mode == "plan" else 10)
                   for key, value in (item.split("=") for item in line.split())}
                  for line in lines[k+2:]]
    return [parse, prep, run, wall], answer, witness


def main(binary, names):
    writer = csv.writer(sys.stdout)
    writer.writerow(["case", "op", "pair", "mode", "events", "parse_ns", "prepare_ns",
                     "run_ns", "process_ns", "answer_sha256", "witness"])
    for name, op, s, events, expected in cases():
        if names and name not in names:
            continue
        results = []
        for i in range(6):
            pair = {}
            for mode in (("plan", "tau") if i % 2 else ("tau", "plan")):
                prefix = [name, op, i, mode, len(events)]
                try:
                    times, answer, witness = one(binary, mode, op, s, events)
                except (subprocess.TimeoutExpired, RuntimeError) as exc:
                    writer.writerow(prefix + ["", "", "", "", "incomplete", str(exc)])
                    continue
                if answer != expected:
                    raise SystemExit(f"Mismatch {name} {mode}: {answer} vs {expected}")
                digest = hashlib.sha256(json.dumps(answer, sort_keys=True).encode()).hexdigest()
                writer.writerow(prefix + times + [digest, witness])
                pair[mode] = times
            sys.stdout.flush()
            if len(pair) == 2:
                results.append(pair)
            if i + 1 - len(results) >= 2:
                break
        if len(results) != 6:
            print(name, "incomplete", file=sys.stderr)
            continue
        for stage, f in [("post-parse", lambda t: t[2] if events else t[1]),
                         ("cold", lambda t: sum(t[:3])), ("process", lambda t: t[3])]:
            a, b = [[f(pair[m]) for pair in results] for m in ("tau", "plan")]
            x, y = statistics.median(a), statistics.median(b)
            print(name, stage, x, y, round(x/y, 2), sum(i > j for i, j in zip(a, b)), file=sys.stderr)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
