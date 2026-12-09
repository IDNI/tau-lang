#!/usr/bin/env python3
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Fold the accessors of the tree shape layer that are identities.

The handle of a formula or a term is its operator, so these read the node
itself: `tau::op(x)` and `tree<node>::op(x)` -> `x`, `.op()` -> `.get()`,
`.op_tree()` -> nothing, `.op_nt()` -> `.get_type()`, `.op_is(` -> `.is(`,
`op_is<` -> `is<`, `| tt::op` -> nothing, `_T_trimmed()` / `_F_trimmed()` /
`_0_trimmed(` / `_1_trimmed(` -> `_T()` / `_F()` / `_0(` / `_1(`.

`as_wff`, `as_bf` (they drop the right sibling, and `as_bf` folds a 0 or 1
constant), `get_bare`, `finish_wff`, `finish_bf` and the traverser steps
`op_of`, `wff_child`, `bf_child` are no identities and stay. A call's
argument may span lines: `tau::op(...)` is matched by balanced parentheses.
Idempotent.

usage: scripts/tree-shape-collapse.py file...
"""
import re
import sys

OP_CALL = re.compile(r"\b(?:tau|tree<node>|tree<node_t>)::op\(")
SIMPLE = [
    (re.compile(r"\.op_tree\(\)"), ""),
    (re.compile(r"\.op_nt\(\)"), ".get_type()"),
    (re.compile(r"\.op\(\)"), ".get()"),
    (re.compile(r"\.op_is\("), ".is("),
    (re.compile(r"\bop_is<"), "is<"),
    (re.compile(r"\s*\|\s*tt::op\b(?!_)"), ""),
    (re.compile(r"\b_T_trimmed\(\)"), "_T()"),
    (re.compile(r"\b_F_trimmed\(\)"), "_F()"),
    (re.compile(r"\b_0_trimmed\("), "_0("),
    (re.compile(r"\b_1_trimmed\("), "_1("),
]


def unwrap_op_calls(s):
    """`tau::op(x)` -> `x`, where x is the balanced argument."""
    out = []
    i = 0
    while True:
        m = OP_CALL.search(s, i)
        if not m:
            out.append(s[i:])
            return "".join(out)
        start = m.end()
        depth = 1
        j = start
        while depth:
            c = s[j]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
            elif c in "\"'":
                q = c
                j += 1
                while s[j] != q:
                    j += 2 if s[j] == "\\" else 1
            j += 1
        arg = s[start:j - 1]
        out.append(s[i:m.start()])
        out.append(unwrap_op_calls(arg))
        i = j


# where the `_trimmed` constants are declared and defined: they stay there
DEFINES_TRIMMED = ("tau_tree_builders.h", "tau_tree_builders.tmpl.h")


def collapse(s, path=""):
    s = unwrap_op_calls(s)
    for rx, rep in SIMPLE:
        if "_trimmed" in rx.pattern and path.endswith(DEFINES_TRIMMED):
            continue
        s = rx.sub(rep, s)
    return s


def main():
    changed = 0
    for path in sys.argv[1:]:
        s = open(path).read()
        t = collapse(s, path)
        if t != s:
            open(path, "w").write(t)
            changed += 1
            print(path)
    print(f"{changed} files changed", file=sys.stderr)


if __name__ == "__main__":
    main()
