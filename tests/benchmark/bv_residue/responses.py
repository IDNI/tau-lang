#!/usr/bin/env python3
"""Compare polynomial responses against low-bit totality alone."""

import sys

import lift


def cases(w):
    t = f":bv[{w}]"

    def c(n):
        return "{" + str(n) + "}" + t

    def form(body, inputs="x", outputs="y"):
        return " ".join([f"all {v}{t}" for v in inputs] +
                        [f"ex {v}{t}" for v in outputs]) + " (" + body + ")"

    # No division by x. Responses are 1, x, 7*x+13 and x^2.
    yield "fixed", form("x*y=x"), True, False, True
    yield "copy", form("x*y=x*x"), True, False, True
    yield "rate", form(f"x*y={c(7)}*x*x+{c(13)}*x"), True, False, True
    yield "power", form("x*y=x*x*x"), True, False, True
    if w <= 128:
        # y=z+3, including the entire fibre x=0.
        yield "offset", form(f"x*y=x*z+{c(3)}*x", "xz"), True, False, True
    if w <= 64:
        yield "cube", form("x*y=x*x*x*x"), True, False, True
        # y=z and u=x-z. The equations must use the same value of y.
        yield "joint", form("(x*y=x*z) && (y+u=x)", "xz", "yu"), True, False, True
        # x=0 makes this impossible, but a failed cubic search alone
        # cannot prove that. The original solver still has to answer.
        yield "constant", form(f"x*y=x*x+{c(8)}"), False, False, False
    if w <= 24:
        yield "transfer", form("(x-z)*y=x*x-z*z", "xz"), True, False, True
        yield "split", form("(x*y+z*u=x*x+z*z) && (y+u=x+z)", "xz", "yu"), True, False, True
        # Nonlinear in y. The existing solver can choose y=0.
        yield "nonlinear", form("x*y=y*y"), True, False, False
    # The low-bit test still discharges this regular case.
    yield "regular", form(f"{c(3)}*y=x*x"), True, True, True


if __name__ == "__main__":
    if len(sys.argv) < 4 or any(int(w) < 8 or int(w) > 384 for w in sys.argv[3:]):
        sys.exit("usage: responses.py PRIOR_BINARY CANDIDATE_BINARY WIDTH [WIDTH...]   (8..384)")
    lift.main(sys.argv[1], sys.argv[2], sys.argv[3:], examples=cases)
