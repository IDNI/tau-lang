"""Measure long formulas with python3 tests/benchmark/long_formulas.py /path/to/tau.

Each row starts a fresh process. Run the earlier build with --save before
--baseline and the later one with --save after --compare before. Seed 0 gives
the fixed questions. Other seeds vary values, ordering and guards and add
unsatisfiable chains. With both directories, changes.md shows differences
in the recorded answer for each case. For guards this is the first
normalization, for pairs the second. The time families require identical
answers in both builds, even if a different spelling is shorter.
"""
import argparse
import random
import re
import subprocess
import tempfile
import time
from pathlib import Path


def cases(seed):
    rng = random.Random(seed)
    for n in (1, 10, 40, 80, 160, 240):
        keys = list(range(1, n + 1))
        values = {k: rng.randrange(65536) if seed else k + 1 for k in keys}
        if seed:
            rng.shuffle(keys)
        rules = " && ".join(
            f"(always (i1[t]:bv[16] = {{{k}}}:bv[16] -> "
            f"o1[t]:bv[16] = {{{values[k]}}}:bv[16]))" for k in keys)
        inputs = [min(7, n), n]
        yield f"rules-{n}", ['i1:bv[16] := in file("i1")',
                             "run 2 steps " + rules], inputs, [values[k] for k in inputs]
    for n in (10, 50, 100, 200, 400):
        variables = [f"x{i}" for i in range(1, n + 1)]
        prefix = "".join(f"ex {x} " for x in variables)
        if seed:
            rng.shuffle(variables)
        links = [f"{x} = {y}" for x, y in zip(variables, variables[1:])]
        if seed:
            rng.shuffle(links)
        # The chain is satisfiable. The version with unequal endpoints is unsatisfiable.
        question = "qelim " + prefix + "(" + " && ".join(links)
        yield f"chain-{n}", [question + ")"], [], ["T"]
        if seed:
            ends = f" && {variables[0]} != {variables[-1]})"
            yield f"chain-conflict-{n}", [question + ends], [], ["F"]
    for n in (1, 2, 4, 6, 8):
        pairs = [f"(z & a{i}:sbf) = b{i}:sbf" for i in range(1, n + 1)]
        if seed:
            rng.shuffle(pairs)
        # Project the equations onto the a and b coefficients.
        yield f"equations-{n}", ["qelim ex z:sbf (" + " && ".join(pairs) + ")"], [], None
    for i in range(12 if seed else 1):
        k = rng.randrange(1, 14) if seed else 3
        threshold = rng.randrange(k + 1, 16) if seed else 5
        guard = ["(o4s[t]:sbf != 0 -> i1[t-1]:bv[4] = " + f"{{{k}}}:bv[4])",
                 "o4s[t]:sbf != 0",
                 f"(i1[t-1]:bv[4] >= {{{threshold}}}:bv[4] || "
                 "i2[t]:bv[4] = i1[t]:bv[4])"]
        if seed:
            rng.shuffle(guard)
        yield f"guard-{i}", ["n always (" + " && ".join(guard) + ")", "n %1"], [], None
    for n in (6, 8, 9, 12, 16):
        names = [f"{letter}{i}" for i in range(n) for letter in "ab"]
        pairs = " & ".join(f"(a{i} | b{i})" for i in range(n))
        if seed:
            rng.shuffle(names)
        for order, atoms in (("forward", names), ("reverse", reversed(names))):
            yield f"pairs-{n}-{order}", ["n {" + " ".join(atoms) + "}:sbf",
                                         "n {" + pairs + "}:sbf"], [], None
    for n in (2, 4, 6, 8, 10):
        names = list(range(1, 2 * n + 5))
        if seed:
            rng.shuffle(names)
        zero = [f"o{k}[t]:sbf = 0" for k in names]
        goals = [f"(sometimes o{k}[t]:sbf != 0)" for k in names]
        # Both rules forbid both initial goals, regardless of the remaining n choices.
        rules = " || ".join(f"(always ({zero[0]} && {zero[1]} && {z}))"
                            for z in zero[2:4])
        tail = [f"({a} || {b})" for a, b in zip(goals[4::2], goals[5::2])]
        dead = [f"({rules})", f"({goals[0]} || {goals[1]})", *tail]
        yield f"time-cut-{n}", ["n " + " && ".join(dead)], [], ["F"]
        # Each of the 2**n products has a private trace. Set just the chosen
        # member of each pair to zero forever and the other to one forever.
        live = [f"((always {a}) || (always {b}))"
                for a, b in zip(zero[4::2], zero[5::2])]
        show = "n " + " && ".join(live)
        yield f"time-print-{n}", [show], [], None
        if n <= 6:
            # Ask an overlapping question with the opposite variable order.
            reverse = "n " + " && ".join(reversed(live))
            yield f"time-order-{n}", [show, reverse, show], [], None


def ask(tau, lines, inputs, timeout, rss):
    with tempfile.TemporaryDirectory() as work:
        Path(work, "i1").write_text("".join(f"{i}\n" for i in inputs))
        command = [tau, "--benchmarks", "false", "-X"]
        if rss:
            command = ["/usr/bin/time", "-f", "%M", "-o", "peak", *command]
        start = time.monotonic()
        result = subprocess.run(command, cwd=work,
                                text=True, input="\n".join([*lines, "q", ""]),
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=timeout, check=True)
        elapsed = time.monotonic() - start
        peak = Path(work, "peak").read_text().strip() + " KiB" if rss else ""
    text = re.sub(r"\x1b\[[0-9;]*m", "", result.stdout)
    if inputs:
        words = re.findall(r"^o1\[\d+\].*?:=\s*\{?\s*(\d+)", text, re.M)
        return elapsed, peak, list(map(int, words))
    return elapsed, peak, re.findall(r"^%\d+: (.*)$", text, re.M)


def record(args, name, lines, inputs, text, failed):
    question = "\n".join(lines) + "\n"
    if inputs:
        question = "file i1 = " + " ".join(map(str, inputs)) + "\n" + question
    if args.save:
        (args.save / name).write_text(text + "\n")
        (args.save / (name + ".in")).write_text(question)
    if not args.compare:
        return
    if (args.compare / (name + ".in")).read_text() != question:
        raise ValueError(f"{name} has a different input in the baseline")
    old = (args.compare / name).read_text().rstrip("\n")
    if old == text:
        return
    if name.startswith("time-"):
        failed.append(name + " changed its answer")
    print(f"  changed from {len(old)} chars")
    if len(old) < len(text):
        failed.append(name + " grew")
    if args.save:
        with (args.save / "changes.md").open("a") as out:
            print(f"\n## {name}\n\n```\n{question}```", file=out)
            for label, answer in (("Before", old), ("After", text)):
                print(f"\n{label} ({len(answer)} characters)\n\n```\n{answer}\n```", file=out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tau", type=Path)
    parser.add_argument("--seed", type=int, default=0)
    parser.add_argument("--save", type=Path)
    parser.add_argument("--compare", type=Path)
    parser.add_argument("--rss", action="store_true", help="use GNU time for peak memory")
    parser.add_argument("--baseline", action="store_true", help="allow known spelling faults")
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    if args.save:
        if args.compare and args.save.resolve() == args.compare.resolve():
            parser.error("Choose different directories for --save and --compare")
        args.save.mkdir(parents=True, exist_ok=True)
        if args.compare:
            (args.save / "changes.md").write_text("# Changed answers\n")
    histories = {}
    failed = []
    for name, lines, inputs, expected in cases(args.seed):
        if not re.search(args.only, name):
            continue
        elapsed, peak, answers = ask(args.tau.resolve(), lines, inputs, args.timeout, args.rss)
        if not answers:
            raise ValueError(f"{name} returned no answers")
        text = "\n".join(map(str, answers)) if inputs else answers[-1]
        if name.startswith("time-order-"):
            if len(answers) != 3 or answers[0] != answers[2]:
                failed.append(name + " changed with history")
            text = "\n".join(answers)
        elif name.startswith("guard-"):
            text = answers[0]
        print(f"{name}\t{elapsed:.4f}s\t{len(text)} chars\t{peak}", flush=True)
        record(args, name, lines, inputs, text, failed)
        if expected is not None and answers != expected:
            failed.append(name + " returned " + text[:300])
        if args.baseline:
            continue
        if name.startswith("pairs-"):
            group = name.rsplit("-", 1)[0]
            if histories.setdefault(group, text) != text or "..." in text:
                failed.append(name + " differs by history or was truncated")
        elif name.startswith("guard-"):
            if (len(answers) != 2 or answers[-1] != text or "||" in text
                    or "i2[t]" not in text or "o4s[t]" not in text):
                failed.append(name + " did not reach the expected normal form")
        elif name.startswith("equations-"):
            n = int(name.split("-")[1])
            if "ex " in text or f"b{n}" not in text or (n == 8 and len(text) > 512):
                failed.append(name + " did not return a short projection")
        elif name.startswith("time-print-"):
            n = int(name.split("-")[-1])
            if text.count("||") != 2**n - 1 or "..." in text:
                failed.append(name + " lost a product or was truncated")
    if failed:
        raise SystemExit("\n".join(failed))


if __name__ == "__main__":
    main()
