"""Builder only. Run with python3 tests/benchmark/long_formulas.py /path/to/tau.

Each row starts a fresh process. Keep the two output directories to compare
spellings and lengths, e.g. --save before and --save after. Seed 0 gives the
fixed questions. Other seeds permute the rules and choose new output words.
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
        # All zero is a witness. Unequal ends contradict transitivity.
        question = "qelim " + prefix + "(" + " && ".join(links)
        yield f"chain-{n}", [question + ")"], [], ["T"]
        if seed:
            ends = f" && {variables[0]} != {variables[-1]})"
            yield f"chain-conflict-{n}", [question + ends], [], ["F"]


def ask(tau, lines, inputs, timeout):
    with tempfile.TemporaryDirectory() as work:
        Path(work, "i1").write_text("".join(f"{i}\n" for i in inputs))
        start = time.monotonic()
        result = subprocess.run([tau, "--benchmarks", "false", "-X"], cwd=work,
                                text=True, input="\n".join([*lines, "q", ""]),
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                timeout=timeout, check=True)
        elapsed = time.monotonic() - start
    text = re.sub(r"\x1b\[[0-9;]*m", "", result.stdout)
    if inputs:
        words = re.findall(r"^o1\[\d+\].*?:=\s*\{?\s*(\d+)", text, re.M)
        return elapsed, list(map(int, words))
    return elapsed, re.findall(r"^%\d+: (.*)$", text, re.M)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tau", type=Path)
    parser.add_argument("--seed", type=int, default=0)
    parser.add_argument("--save", type=Path)
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    if args.save:
        args.save.mkdir(parents=True, exist_ok=True)
    for name, lines, inputs, expected in cases(args.seed):
        if not re.search(args.only, name):
            continue
        elapsed, answers = ask(args.tau.resolve(), lines, inputs, args.timeout)
        text = "\n".join(map(str, answers))
        print(f"{name}\t{elapsed:.4f}s\t{len(text)} chars", flush=True)
        if args.save:
            (args.save / name).write_text(text + "\n")
        if answers != expected:
            raise ValueError(f"{name} returned {text[:300]}")


if __name__ == "__main__":
    main()
