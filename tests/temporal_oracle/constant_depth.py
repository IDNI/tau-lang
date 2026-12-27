"""Write a seeded corpus for check_regressions.cmake to standard output.

A row is the truth table of one specification over three bits at step
zero. A witness has a fixed bit c and an output for each of the two
inputs. The outer bit is fixed separately in the question. No later
step occurs, so extending any witness by zero gives a whole program.
"""

from itertools import product
from random import Random
import sys


def witnesses(table):
    return {(c, f0, f1) for c, f0, f1 in product(range(2), repeat=3)
            if table[4*c + f0] and table[4*c + 2 + f1]}


def literal(table):
    rows = (f"(<:c>:bv[1] = {c} && i1[0]:bv[1] = {i} && o1[0]:bv[1] = {o})"
            for c, i, o in product(range(2), repeat=3) if table[4*c + 2*i + o])
    return "{ " + (" || ".join(rows) or "F") + " }:tau"


def corpus(seed, pairs):
    rng = Random(seed)
    for k in range(pairs):
        a, b = ([rng.randrange(2) for _ in range(8)] for _ in range(2))
        left, right = witnesses(a), witnesses(b)
        x, y = literal(a), literal(b)
        for label, query, answer in [
            ("alone", f"{x} != 0", bool(left)),
            ("both", f"{x} != 0 && {y} != 0", bool(left and right)),
            ("meet", f"({x} & {y}) != 0", bool(left & right)),
            ("union", f"({x} | {y}) = 0", not (left | right)),
        ]:
            for outer in range(2):
                print(f"depth_{k}_{label}_{outer}")
                print("\tright", "T" if answer else "F")
                print(f"\t> sat <:c>:bv[1] = {outer} && {query}\n")


if __name__ == "__main__":
    corpus(int(sys.argv[1]) if len(sys.argv) > 1 else 1227,
           int(sys.argv[2]) if len(sys.argv) > 2 else 16)
