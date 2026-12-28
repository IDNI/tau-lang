#!/usr/bin/env python3
"""Writes the independent second-order REPL suite:
tests/repl/commands/test_repl-second_order_independent_<group>.cmake.

    python3 -I gen_suite.py [--check] [group ...]

The oracle decides the command text or its component form. Cases outside
its language or enumeration budget carry independent expected results.
--check regenerates in memory and compares with the files on disk.
The random cases use fixed seeds.

Checks of the oracle itself: `python3 -I oracle.py` (its self-checks) and
`python3 -I crosscheck.py` (finite cases within its budget decided again with functions
as lookup tables built from terms, applications as lookups, fex/fall as
joins/meets over all elements).
"""

from collections import Counter
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE)]
from oracle_common import repl  # noqa: E402

import suite  # noqa: E402

GROUPS = [
    ('ladder', 'g_ladder', 'Second order, independent suite (a): the ladder of easy cases, each rung inside and just outside its side condition'),
    ('prefix', 'g_prefix', 'Second order, independent suite (b): the classification by prefix, one function at whole-tuple points'),
    ('examples', 'g_examples', 'Second order, independent suite (c): examples of function quantification'),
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


def render(name, module, title):
    start = time.time()
    registry = suite.Registry(name)
    __import__(module).build(registry)
    cases = registry.cases
    kinds = Counter(c.kind if c.kind != 'verdict' else ('T' if c.expect else 'F') for c in cases)
    slow = sorted(registry.stats.items(), key=lambda kv: -kv[1])[:3]
    print('%-10s %4d cases %s  %.1fs  slowest %s' % (
        name, len(cases), dict(kinds), time.time() - start,
        ', '.join('%s %.1fs' % kv for kv in slow)))
    return suite.write_group(title, cases), len(cases)


if __name__ == '__main__':
    sys.exit(repl.groups('second_order', __doc__, GROUPS, render, 'cases'))
