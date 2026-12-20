# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Check every emitted word (and monitor branch) before reporting a time. Linux."""
import argparse
import csv
import random
import subprocess
import sys
import time
from statistics import median

from replay import limit


def example(kind, n, w, ticks, reject=False):
    q = 1 << w
    rng = random.Random(127*n+w)
    tag = f":bv[{w}]"
    u = "i1[t]" + tag

    def o(i, t="t-1"):
        return f"o{i}[{t}]{tag}"

    def c(v):
        return f"{{{v}}}{tag}"

    guard = None
    if kind == "transfer":
        state = (3*q//4, q//2)
        rhs = [f"{o(1)} - {u}", f"{o(2)} + {u}"]
        guard = f"{u} <= {o(1)} && {u} <= {c(q-1)} - {o(2)}"
    else:
        state = (0,)*n
        rhs = [" + ".join(o(i+1) for i in range(n)), f"{o(n)} + {u}"]
        rhs.extend(o(i) for i in range(2,n))
        if kind == "cap":
            guard = f"{u} <= {c(q//2-1)} && {o(1)} != {c(q-1)}"
    init = " && ".join(f"{o(i,'0')} = {c(x)}" for i,x in enumerate(state,1))
    update = " && ".join(f"{o(i,'t')} = {x}" for i,x in enumerate(rhs,1))
    hold = " && ".join(f"{o(i,'t')} = {o(i)}" for i in range(1,n+1))
    plain = f"{init} && always ({update})."
    spec = f"{init} && always (({guard}) ? ({update}) : ({hold}))." if guard else plain

    def outputs():
        if kind in ("transfer","all"):
            return state
        x, y = state[0], sum(state[1:]) % q
        return x, y, (x+y) % q, 2*y % q

    events, expected, trace = [], [(False,outputs())], [state]
    for i in range(ticks):
        if kind == "transfer":
            x, y = state
            # Exercise both boundaries, zero, and a long mixed run.
            v = (q-1 if i % 4 == 0 else q//2 if i % 4 == 1
                 else rng.randrange(max(2, q//max(ticks,16))))
            if i == ticks-2:
                v = q-1-y
            if i == ticks-1:
                v = 1
            take = v <= x and y+v < q
            if take:
                state = x-v, y+v
        else:
            v = q-1 if reject else rng.randrange(q)
            take = not guard or (v < q//2 and state[0] != q-1)
            if take:
                state = (sum(state)%q, (state[-1]+v)%q, *state[1:-1])
        events.append(f"{v:0{w}b}")
        expected.append((take,outputs()))
        trace.append(state)
    return plain, spec, events, expected, trace


def measure(cmd, source, expected, w, tau):
    start = time.perf_counter_ns()
    try:
        r = subprocess.run(cmd, input=source, capture_output=True, text=True,
                           preexec_fn=limit, timeout=30 if tau else 60)
    except subprocess.TimeoutExpired:
        return ["timeout",0,0,0,0,0]
    wall = time.perf_counter_ns()-start
    if r.returncode:
        print(cmd,r.returncode,r.stderr[-300:],file=sys.stderr)
        return [f"exit{r.returncode}",0,0,0,0,wall]
    lines = r.stdout.splitlines()
    times = list(map(int,next(s for s in lines if s.startswith("times ")).split()[1:]))
    if tau:
        times.append(0)
    actual = [s for s in lines if s.startswith("out ")]
    if len(actual) != len(expected):
        raise ValueError((cmd,len(actual),len(expected)))
    for i,(line,e) in enumerate(zip(actual,expected)):
        if tau:
            row = dict(v.split("=") for v in line.split()[1:])
            want = {f"o{j}":str(x) for j,x in enumerate(e,1)}
            same = row == want and len(line.split()) == 1+len(want)
        else:
            want = f"out {int(e[0])}" + "".join(f" {x:0{w}b}" for x in e[1])
            same = line == want
        if not same:
            raise ValueError((cmd,i,line,want))
    return ["ok",*times,wall]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("binary")
    p.add_argument("--tau",help="path to bv_recurrence_replay for interpreter checks")
    p.add_argument("--trace",action="store_true",help="compare retained traces with copied and shared holds")
    p.add_argument("--long",action="store_true",help="2,048 transfers with --tau")
    p.add_argument("--pairs",type=int,default=6)
    args = p.parse_args()
    if args.pairs < 1:
        p.error("--pairs must be positive")
    cases = [("pool",4,24,16384),("pool",32,24,16384),("pool",32,24,1),
             ("cap",32,24,16384),("cap",32,24,16384,True),
             ("transfer",2,24,16384),("transfer",2,384,1024),("all",8,24,8192)]
    if args.trace and args.tau:
        p.error("--trace and --tau select different baselines")
    if args.tau:
        cases = [("transfer",2,4,16),("cap",4,4,16),("transfer",2,24,512)]
    if args.long:
        if not args.tau:
            p.error("--long requires --tau")
        cases = [("transfer",2,24,2048)]
    out = csv.writer(sys.stdout,lineterminator="\n")
    out.writerow(["kind","states","width","ticks","applied","pair","mode","status",
                  "parse_ns","setup_ns","run_ns","bits","wall_ns"])
    failed = False
    for case in cases:
        kind,n,w,ticks = case[:4]
        plain,spec,events,expected,trace = example(*case)
        modes = ["full","joint"]
        if kind in ("pool","all"):
            modes.append("scalar")
        if w <= 64:
            modes.append("words")
        if args.trace:
            modes = ["full","trace","full-share"]
        if args.tau:
            modes = ["tau","joint","words"]
        head = [kind,n,w,ticks,sum(t for t,_ in expected)]
        runs = []
        for i in range(args.pairs):
            rows = {}
            for mode in (modes if i%2 == 0 else modes[::-1]):
                tau = mode == "tau"
                cmd = [args.tau,"tau"] if tau else [args.binary,mode,kind,str(n),str(w)]
                src = [plain if mode in ("full","full-share") else spec]
                src.extend("i1 "+v if tau else v for v in events)
                row = rows[mode] = measure(cmd,"\n".join(src)+"\n",trace if tau else expected,w,tau)
                out.writerow([*head,i,mode,*row])
                sys.stdout.flush()
                failed |= row[0] != "ok"
            runs.append(rows)
        for mode in modes[1:]:
            a = modes[0]
            if not all(r[m][0] == "ok" for m in (mode,a) for r in runs):
                continue
            ratios = [median(f(r[a])/f(r[mode]) for r in runs)
                      for f in (lambda x:x[3],lambda x:sum(x[1:4]),lambda x:x[5])]
            print(head,f"{a}/{mode} run, parse+setup+run, wall",*(round(v,3) for v in ratios),
                  file=sys.stderr)
    if failed:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
