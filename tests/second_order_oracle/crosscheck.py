#!/usr/bin/env python3
"""Cross-check finite cases decided by the oracle within the limits below.

oracle.FiniteEval reads a function as its 2^k minterm coefficients and
applies it by the minterm formula, and evaluates fex/fall by Boole's
expansion.  Here instead:
  * the Boolean functions of k arguments over B are built as lookup tables
    (one value per argument tuple of B^k): the closure of the projections and
    the constants of B under pointwise &, | and complement (that is the
    definition: the functions given by terms);
  * an application is a table lookup; comparisons of functions are
    comparisons of tables;
  * fex/fall are the join/meet over EVERY element of the algebra.
It shares only the parser with the oracle.

    python3 -I crosscheck.py [max functions per type [cost budget]]

The defaults are 256 functions per type and a cost budget of 3000000.
"""

import itertools
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import oracle as O  # noqa: E402  (types only)
import suite  # noqa: E402
import tauparse as P  # noqa: E402


class Carrier:
    """An algebra as an explicit list of elements with pointwise operations."""

    def __init__(self, elems, meet, join, comp, zero, top):
        self.elems = elems
        self.meet, self.join, self.comp = meet, join, comp
        self.zero, self.top = zero, top
        self.index = {e: i for i, e in enumerate(elems)}


CACHE = {}


def carrier(A, limit):
    key = A.key()
    if key in CACHE:
        return CACHE[key]
    if isinstance(A, O.BV) or isinstance(A, O.SBFn):
        top = A.top
        C = Carrier(list(range(top + 1)), lambda a, b: a & b, lambda a, b: a | b,
                    lambda a: top ^ a, 0, top)
    elif isinstance(A, O.Pow):
        B = carrier(A.base, limit)
        k = A.k
        pts = list(itertools.product(B.elems, repeat=k))
        if len(pts) > 64:
            raise OverflowError('table too long')
        gens = set()
        for l in range(k):
            gens.add(tuple(p[l] for p in pts))
        for c in B.elems:
            gens.add(tuple(c for _ in pts))
        elems = set(gens)
        frontier = list(elems)
        while frontier:
            new = []
            cur = list(elems)
            for a in frontier:
                na = tuple(B.comp(x) for x in a)
                if na not in elems:
                    elems.add(na)
                    new.append(na)
                for b in cur:
                    for c in (tuple(B.meet(x, y) for x, y in zip(a, b)),
                              tuple(B.join(x, y) for x, y in zip(a, b))):
                        if c not in elems:
                            elems.add(c)
                            new.append(c)
                if len(elems) > limit:
                    raise OverflowError('too many functions')
            frontier = new
        elems = sorted(elems)
        zero = tuple(B.zero for _ in pts)
        top = tuple(B.top for _ in pts)
        C = Carrier(elems, lambda a, b: tuple(B.meet(x, y) for x, y in zip(a, b)),
                    lambda a, b: tuple(B.join(x, y) for x, y in zip(a, b)),
                    lambda a: tuple(B.comp(x) for x in a), zero, top)
        C.points = {p: i for i, p in enumerate(pts)}
        C.base = B
    else:
        raise OverflowError('not finite')
    CACHE[key] = C
    return C


class TableEval:
    def __init__(self, limit):
        self.limit = limit

    def const(self, A, val, ct):
        if A == ct:
            return val
        C = carrier(A, self.limit)
        b = self.const(A.base, val, ct)
        return tuple(b for _ in C.points)

    def term(self, t, A, env, tenv):
        C = carrier(A, self.limit)
        tag = t[0]
        if tag == 'v':
            return env[t[1]]
        if tag == 'z':
            return C.zero
        if tag == 'o':
            return C.top
        if tag == 'c':
            return self.const(A, t[1], t[2])
        if tag in ('&', '|', '^'):
            a = self.term(t[1], A, env, tenv)
            b = self.term(t[2], A, env, tenv)
            if tag == '&':
                return C.meet(a, b)
            if tag == '|':
                return C.join(a, b)
            return C.join(C.meet(a, C.comp(b)), C.meet(C.comp(a), b))
        if tag == "'":
            return C.comp(self.term(t[1], A, env, tenv))
        if tag == 'ap':
            ft = tenv[t[1]]
            if ft.simple:
                raise OverflowError('simple function over a finite base')
            F = carrier(O.Pow(ft.k, ft.base), self.limit)
            args = tuple(self.term(a, A, env, tenv) for a in t[2])
            return env[t[1]][F.points[args]]
        if tag in ('fex', 'fall'):
            x = t[1]
            acc = C.zero if tag == 'fex' else C.top
            for e in C.elems:
                v = self.term(t[2], A, dict(env, **{x: e}), dict(tenv, **{x: A}))
                acc = C.join(acc, v) if tag == 'fex' else C.meet(acc, v)
            return acc
        raise ValueError(t)

    def form(self, p, env, tenv):
        tag = p[0]
        if tag in O.REL:
            A = p[1]
            C = carrier(A, self.limit)
            a = self.term(p[2], A, env, tenv)
            b = self.term(p[3], A, env, tenv)
            if tag in O.ORDER and O.bv_bottom(A):
                return self.numeric(tag, A, a, b)
            le = C.meet(a, C.comp(b)) == C.zero
            ge = C.meet(b, C.comp(a)) == C.zero
            return {'=': a == b, '!=': a != b, '<=': le, '<': le and a != b,
                    '>=': ge, '>': ge and a != b}[tag]
        if tag == 'T':
            return True
        if tag == 'F':
            return False
        if tag == '!':
            return not self.form(p[1], env, tenv)
        if tag == '&&':
            return self.form(p[1], env, tenv) and self.form(p[2], env, tenv)
        if tag == '||':
            return self.form(p[1], env, tenv) or self.form(p[2], env, tenv)
        if tag == '->':
            return (not self.form(p[1], env, tenv)) or self.form(p[2], env, tenv)
        if tag == '<->':
            return self.form(p[1], env, tenv) == self.form(p[2], env, tenv)
        if tag in ('ex', 'all'):
            return self.quant(tag, list(p[1]), p[2], env, tenv)
        raise ValueError(p)

    def numeric(self, op, A, a, b):
        """Unsigned comparison of bitvectors; between functions at every
        entry of their tables (every argument tuple)."""
        if op in ('>=', '>'):
            op = {'>=': '<=', '>': '<'}[op]
            a, b = b, a
        if isinstance(A, O.BV):
            return a <= b if op == '<=' else a < b
        return all(self.numeric(op, A.base, x, y) for x, y in zip(a, b))

    def quant(self, tag, binders, body, env, tenv):
        if not binders:
            return self.form(body, env, tenv)
        (name, ty), rest = binders[0], binders[1:]
        if isinstance(ty, O.FunT):
            if ty.simple:
                raise OverflowError('simple function over a finite base')
            dom = carrier(O.Pow(ty.k, ty.base), self.limit).elems
        else:
            dom = carrier(ty, self.limit).elems
        tenv2 = dict(tenv)
        tenv2[name] = ty
        it = (self.quant(tag, rest, body, dict(env, **{name: v}), tenv2) for v in dom)
        return any(it) if tag == 'ex' else all(it)


def main(argv):
    limit = int(argv[0]) if argv else 256
    budget = int(argv[1]) if len(argv) > 1 else 3000000
    import gen_suite
    checked = skipped = 0
    bad = []
    for gname, mod, _ in gen_suite.GROUPS:
        R = suite.Registry()
        __import__(mod).build(R)
        for c in R.cases:
            text = c.extra.get('oracle_text')
            if text is None:
                continue
            s = P.parse(text)
            if O.is_atomless(s.tree) or O.cost(s.tree) > budget:
                skipped += 1
                continue
            try:
                r = TableEval(limit).form(s.tree, {}, {})
            except OverflowError:
                skipped += 1
                continue
            checked += 1
            if r != c.expect:
                bad.append(c.name)
                print('MISMATCH', c.name, c.expect, r, text)
        print('%-16s checked so far %d, skipped %d' % (gname, checked, skipped), flush=True)
    print('checked %d finite cases against lookup tables, skipped %d, mismatches %d'
          % (checked, skipped, len(bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
