#!/usr/bin/env python3
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Run every REPL case of a build twice, with and without the wff and bf nodes
(TAU_TREE_WRAPPERS=1 and =0), and list the cases whose outputs differ.

A case passing in both shapes can still print something else without the
wrappers; this lists every such difference for a reader to classify (an
operand order, or a defect).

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

# lines that differ between any two runs: timings and memory figures
VOLATILE = re.compile(r"(\d+(\.\d+)?\s*(ms|s|sec|seconds|kB|KB|MB|MiB)\b)"
                      r"|(\[bench [^\]]*\])|(tref count[^\n]*)")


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
    return VOLATILE.sub("#", out)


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
            return name, False
        with open(os.path.join(a.out, name + ".on"), "w") as f:
            f.write(on)
        with open(os.path.join(a.out, name + ".off"), "w") as f:
            f.write(off)
        return name, True

    differ = []
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for name, d in ex.map(one, cases):
            if d:
                differ.append(name)
    with open(os.path.join(a.out, "summary.txt"), "w") as f:
        f.write(f"{len(cases)} cases, {len(differ)} differ\n")
        for n in sorted(differ):
            f.write(n + "\n")
    print(f"{len(cases)} cases, {len(differ)} differ -> {a.out}/summary.txt")


if __name__ == "__main__":
    sys.exit(main())
