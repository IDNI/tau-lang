#!/usr/bin/env python3
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Run every REPL case of a build twice, with and without the wff and bf nodes
(TAU_TREE_WRAPPERS=1 and =0), and list the cases whose outputs differ.

A case passing in both shapes can still print something else without the
wrappers; this lists every such difference and sorts it: report-only (the
timed scopes and counters of a report), line order, operand order, or other,
which a reader classifies (a valid other witness, or a defect).

usage: scripts/tree-shape-replay.py <ctest preset> <out dir>
                                    [--regex RE] [--jobs N] [--timeout S]
"""
import argparse
import concurrent.futures
import json
import os
import re
import subprocess
import sys

# what differs between any two runs: timings, memory figures, temporary
# paths and the alignment of report columns
TIME = re.compile(r"\d+(\.\d+)?\s*(µs|us|ms|s|sec|seconds|kB|KB|MB|MiB|GB)\b"
                  r"|\(timeout=\d+\)")
TMP = re.compile(r"/tmp/[\w./-]+|tau-prefix\.\w+")
BLANKS = re.compile(r"[ \t]+")
# a line of a report: a timed scope or a counter
SCOPE = re.compile(r"^[A-Za-z_][\w ()'/.,-]*:( #| \d+( \(value=.*)?)?$")


def normalize(text):
    out = []
    for line in text.splitlines():
        if line.startswith("[bench"):
            continue
        line = TMP.sub("<tmp>", TIME.sub("#", line))
        out.append(BLANKS.sub(" ", line).strip())
    return "\n".join(out) + "\n"


def kind(on, off):
    a = [l for l in on.splitlines() if not SCOPE.match(l)]
    b = [l for l in off.splitlines() if not SCOPE.match(l)]
    if a == b:
        return "report-only"
    if sorted(a) == sorted(b):
        return "line order"

    def toks(line):
        return tuple(sorted(re.findall(r"[\w\[\]{}:.'#<>-]+|[^\s\w]", line)))
    if sorted(map(toks, a)) == sorted(map(toks, b)):
        return "operand order"
    return "other"


def tests(preset, regex):
    out = subprocess.run(["ctest", "--preset", preset, "--show-only=json-v1"],
                         capture_output=True, text=True, check=True).stdout
    for t in json.loads(out)["tests"]:
        if not re.search(regex, t["name"]):
            continue
        props = {p["name"]: p["value"] for p in t.get("properties", [])}
        yield t["name"], t["command"], props.get("ENVIRONMENT", []), \
            props.get("WORKING_DIRECTORY")


def run(cmd, env_list, wd, wrappers, timeout):
    env = dict(os.environ)
    for kv in env_list:
        k, _, v = kv.partition("=")
        env[k] = v
    env["TAU_TREE_WRAPPERS"] = wrappers
    try:
        p = subprocess.run(cmd, cwd=wd, env=env, capture_output=True,
                           text=True, timeout=timeout)
        out = p.stdout + p.stderr + f"\n[exit {p.returncode}]\n"
    except subprocess.TimeoutExpired:
        out = "[timeout]\n"
    return normalize(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("preset")
    ap.add_argument("out")
    ap.add_argument("--regex", default=r"^test_repl")
    ap.add_argument("--jobs", type=int, default=16)
    ap.add_argument("--timeout", type=int, default=300)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    cases = list(tests(a.preset, a.regex))

    def one(case):
        name, cmd, env, wd = case
        on = run(cmd, env, wd, "1", a.timeout)
        off = run(cmd, env, wd, "0", a.timeout)
        if on == off:
            return name, None
        with open(os.path.join(a.out, name + ".on"), "w") as f:
            f.write(on)
        with open(os.path.join(a.out, name + ".off"), "w") as f:
            f.write(off)
        return name, kind(on, off)

    differ = {}
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for name, k in ex.map(one, cases):
            if k:
                differ.setdefault(k, []).append(name)
    total = sum(len(v) for v in differ.values())
    with open(os.path.join(a.out, "summary.txt"), "w") as f:
        f.write(f"{len(cases)} cases, {total} differ\n")
        for k in sorted(differ):
            f.write(f"\n{k}: {len(differ[k])}\n")
            for n in sorted(differ[k]):
                f.write(n + "\n")
    counts = ", ".join(f"{k} {len(v)}" for k, v in sorted(differ.items()))
    print(f"{len(cases)} cases, {total} differ ({counts}) -> {a.out}/summary.txt")


if __name__ == "__main__":
    sys.exit(main())
