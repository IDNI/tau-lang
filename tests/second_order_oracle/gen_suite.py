#!/usr/bin/env python3
"""Writes the independent second-order REPL suite:
tests/repl/commands/test_repl-second_order_independent_<group>.cmake.

    python3 -I gen_suite.py [--check] [group ...]

Every expected answer is computed here, by oracle.py, from the text of the
command Tau receives (or comes from the proof written in the case, for sizes
beyond enumeration). --check regenerates in memory and compares with the
files on disk (they must be identical). The random cases are seeded, so the
output is the same on every run.

Checks of the oracle itself: `python3 -I oracle.py` (its self-checks) and
`python3 -I crosscheck.py` (every finite case decided again with functions
as lookup tables built from terms, applications as lookups, fex/fall as
joins/meets over all elements).
"""

import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import suite  # noqa: E402

OUTDIR = os.path.join(HERE, '..', 'repl', 'commands')

GROUPS = [
    ('ladder', 'g_ladder', 'Second order, independent suite (a): the ladder of easy cases, each rung inside and just outside its side condition'),
    ('prefix', 'g_prefix', 'Second order, independent suite (b): the classification by prefix, one function at whole-tuple points'),
    ('examples', 'g_examples', 'Second order, independent suite (c): the examples of the design discussion'),
    ('counterexamples', 'g_counter', 'Second order, independent suite (d): counterexamples and false statements found by the theory work'),
    ('types', 'g_types', 'Second order, independent suite (e): nested function types, arity and algebra inference, type errors'),
    ('functional', 'g_functional', 'Second order, independent suite (f): function quantifiers against fex/fall, first-order quantifiers mixed in'),
    ('cegar', 'g_cegar', 'Second order, independent suite (g): hard random sentences for the counterexample-guided search'),
    ('solve', 'g_solve', 'Second order, independent suite (h): solve with function variables, the printed functions substituted back'),
    ('refuse', 'g_refuse', 'Second order, independent suite (i): refusals'),
    ('scaling', 'g_scaling', 'Second order, independent suite (j): scaling families with fixed time limits'),
    ('rulings', 'g_rulings', 'Second order, independent suite (k): applied sbf, letters of written values, undeterminable algebras, the unsigned order of bv'),
    ('calls', 'g_calls', 'Second order, independent suite (q): a quantified element in an argument of a function that nobody defined'),
    ('transformations', 'g_transformations', 'Second order, independent suite (r): transformations bf<B>[n->k] and tuples by position'),
    ('theorems', 'g_theorems', 'Second order, independent suite (s): theorems on Boolean functions, each with a false neighbour'),
    ('closure', 'g_closure', 'Second order, independent suite (l): Boolean combinations of accepted formulas sharing a function symbol'),
]


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument('--check', action='store_true', help='compare with the files, write nothing')
    args.add_argument('group', nargs='*', help='only these groups')
    args = args.parse_args()
    check, only = args.check, args.group
    if unknown := set(only) - {g[0] for g in GROUPS}:
        sys.exit('no such group: ' + ', '.join(sorted(unknown)))
    total = 0
    failed = False
    for gname, mod, title in GROUPS:
        if only and gname not in only:
            continue
        t0 = time.time()
        R = suite.Registry()
        __import__(mod).build(R)
        path = os.path.join(OUTDIR, 'test_repl-second_order_independent_%s.cmake' % gname)
        tmp = path + '.new'
        suite.write_group(tmp, title, R.cases)
        if check:
            same = os.path.exists(path) and open(path).read() == open(tmp).read()
            os.unlink(tmp)
            if not same:
                print('DIFFERS: %s' % path)
                failed = True
        else:
            os.replace(tmp, path)
        kinds = {}
        for c in R.cases:
            key = c.kind if c.kind != 'verdict' else ('T' if c.expect else 'F')
            kinds[key] = kinds.get(key, 0) + 1
        slow = sorted(R.stats.items(), key=lambda kv: -kv[1])[:3]
        print('%-10s %4d cases %s  %.1fs  slowest %s' % (
            gname, len(R.cases), kinds, time.time() - t0,
            ', '.join('%s %.1fs' % kv for kv in slow)))
        total += len(R.cases)
    print('total %d cases' % total)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
