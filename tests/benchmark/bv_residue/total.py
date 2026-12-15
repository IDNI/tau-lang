#!/usr/bin/env python3
"""Totality of closed word relations, measured against the same prior as lift.py."""

import sys

import lift


def cases(w):
    t = f":bv[{w}]"

    def c(n):
        return "{" + str(n) + "}" + t

    def query(body, extra=""):
        return f"all x{t} ex y{t} " + extra + "(" + body + ")"

    # Every odd word has a multiplicative inverse. Zero does not.
    yield "unit", query(f"({c(2)}*x+{c(1)})*y={c(1)}"), True, False, True
    yield "inverse", query(f"x*y={c(1)}"), False, False, True
    # At x=1 the left side is even. At x=2 no square agrees modulo 4.
    yield "even", query(f"{c(2)}*x*y=x"), False, False, True
    yield "square", query("y*y=x"), False, False, True
    # Multiplication by three is bijective. Multiplication by four misses 1.
    yield "scaled", query(f"{c(6)}*y={c(2)}*x"), True, False, True
    yield "fee", query(f"{c(3)}*y=x*x"), True, False, True
    yield "quota", query(f"(x=y+z) && (y={c(3)}*z)", f"ex z{t} "), False, False, True
    if w <= 16:
        yield "split", query(f"(x=y+z) && (y={c(2)}*z)", f"ex z{t} "), True, False, True
    if w <= 24:
        # y=1 works even though the output derivative vanishes at x=0.
        yield "singular", query("x*y=x"), True, False, True


if __name__ == "__main__":
    if len(sys.argv) < 4 or any(int(w) < 8 or int(w) > 384 for w in sys.argv[3:]):
        sys.exit("usage: total.py PRIOR_BINARY CANDIDATE_BINARY WIDTH [WIDTH...]   (8..384)")
    lift.main(sys.argv[1], sys.argv[2], sys.argv[3:], examples=cases)
