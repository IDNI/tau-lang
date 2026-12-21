# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Replay a fixed readout through the full recurrence and its observer."""
import argparse
import csv
import random
import subprocess
import sys
import time
from statistics import median

from replay import example, limit


def pool(n, w, count):
    # Age buckets rotate. Each tick records the sum before the new deposit.
    q = 1 << w
    rng = random.Random(4079*n+w)
    word = f":bv[{w}]"
    def name(i, t):
        return f"o{i}[{t}]{word}"
    init = " && ".join(f"{name(i,'0')} = {{0}}{word}" for i in range(1,n+1))
    total = " + ".join(name(i,"t-1") for i in range(1,n+1))
    eq = [f"{name(1,'t')} = {total}", f"{name(2,'t')} = {name(n,'t-1')} + i1[t]{word}"]
    eq += [f"{name(i,'t')} = {name(i-1,'t-1')}" for i in range(3,n+1)]
    lines = [init + " && always (" + " && ".join(eq) + ")."]
    state = (0,)*n
    expected = [0]
    for i in range(count):
        u = (q-1, 0, 1)[i] if i < 3 else rng.randrange(q)
        state = (sum(state)%q, (state[-1]+u)%q, *state[1:-1])
        lines.append(f"i1 {u:0{w}b}")
        expected.append(state[0])
    return lines, expected


def job(name, kind, w, count):
    if name.startswith("pool"):
        return pool(int(name[4:]), w, count)
    lines, states = example(name, w, count)
    read = {"first": lambda x: x[0], "last": lambda x: x[-1],
            "total": sum, "pair": lambda x: x[0]+x[1],
            "parity": lambda x: (x[0]+x[1]) << (w-1)}[kind]
    return lines, [read(x) % (1 << w) for x in states]


def measure(binary, mode, kind, src, want):
    start = time.perf_counter_ns()
    try:
        proc = subprocess.run([binary,mode,kind], input=src, text=True, capture_output=True,
                              preexec_fn=limit, timeout=60)
    except subprocess.TimeoutExpired:
        return ("timeout", 0, 0, 0, 0, 0)
    wall = time.perf_counter_ns()-start
    if proc.returncode:
        print(mode, proc.returncode, proc.stderr[-400:], file=sys.stderr)
        return (f"exit{proc.returncode}", 0, 0, 0, 0, wall)
    lines = proc.stdout.splitlines()
    common, setup, run, bits = map(int, next(s for s in lines if s.startswith("times ")).split()[1:])
    actual = [s[4:] for s in lines if s.startswith("out ")]
    if actual != want:
        raise ValueError((mode, kind, len(actual), len(want),
                          next((i for i,(a,b) in enumerate(zip(actual,want)) if a!=b),None)))
    return "ok", bits, common, setup, run, wall


def main():
    p = argparse.ArgumentParser()
    p.add_argument("binary")
    p.add_argument("--pairs", type=int, default=6)
    p.add_argument("--sustained", action="store_true", help="only the longer pool stream")
    args = p.parse_args()
    if args.pairs < 1:
        p.error("--pairs must be positive")
    cases = [("fee",kind,24,16384) for kind in ("pair","parity","total")]
    cases += [("shift","last",8,16384),("transfer","first",384,4096)]
    cases += [(f"pool{n}","first",24,count)
              for n,count in ((16,16384),(32,16384),(32,128),(32,1))]
    if args.sustained:
        cases = [("pool32","first",24,131072)]
    out = csv.writer(sys.stdout,lineterminator="\n")
    out.writerow(["case","read","width","ticks","pair","mode","status","bits",
                  "parse_plan_ns","setup_ns","run_ns","wall_ns"])
    for name,kind,w,count in cases:
        lines,expected = job(name,kind,w,count)
        want = [f"{v:0{w}b}" for v in expected]
        src = "\n".join(lines)+"\n"
        ratios = []
        for i in range(args.pairs):
            rows = {}
            modes = ("full","observe")
            for mode in (modes if i%2==0 else modes[::-1]):
                r = rows[mode] = measure(args.binary,mode,kind,src,want)
                out.writerow([name,kind,w,count,i,mode,*r])
                sys.stdout.flush()
            a,b = rows["full"],rows["observe"]
            if a[0] != "ok" or b[0] != "ok":
                break
            ratios.append((a[4]/b[4],sum(a[3:5])/sum(b[3:5]),
                           sum(a[2:5])/sum(b[2:5]),a[5]/b[5]))
        if len(ratios)==args.pairs:
            print(name,kind,w,count,a[1],b[1],
                  *(round(median(s),3) for s in zip(*ratios)),file=sys.stderr,flush=True)


if __name__ == "__main__":
    main()
