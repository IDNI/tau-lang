"""(g) Hard cases for the counterexample-guided search: random sentences in
which a universal separates applications of one function whose arguments
can coincide, with several alternations, several functions, nested
applications and incomparable dependencies.  A true case is kept only if
few functions witness it (no constant function does), so it is not found
by trying 0, 1 and the identity."""

import oracle as O
import tauparse as P
from common import Terms, consts_of, seeded, short
from oracle_common.repl import Quota


SHAPES = [
    # name, prefix, leaves, must appear
    ('two_universals', 'ex f:bf<{B}>[1->1] all x, y', ['x', 'y', 'f(x)', 'f(y)'], ['f(x)', 'f(y)']),
    ('all_ex_all', 'ex f:bf<{B}>[1->1] all x ex y all z', ['x', 'y', 'z', 'f(x)', 'f(y)', 'f(z)'],
     ['f(x)', 'f(y)', 'f(z)']),
    ('three_universals', 'ex f:bf<{B}>[1->1] all x, y, z', ['x', 'y', 'z', 'f(x)', 'f(y)', 'f(z)'],
     ['f(x)', 'f(y)', 'f(z)']),
    ('all_ex', 'ex f:bf<{B}>[1->1] all x ex y', ['x', 'y', 'f(x)', 'f(y)', "f(x ^ y)"], ['f(x)', 'f(y)']),
    ('henkin', 'ex f:bf<{B}>[1->1] ex g:bf<{B}>[1->1] all x, y', ['x', 'y', 'f(x)', 'g(y)'],
     ['f(x)', 'g(y)']),
    ('nested_apps', 'ex f:bf<{B}>[1->1] all x', ['x', 'f(x)', 'f(f(x))', "f(x')"], ['f(x)', 'f(f(x))']),
    ('function_alternation', 'ex f:bf<{B}>[1->1] all g:bf<{B}>[1->1] ex h:bf<{B}>[1->1] all x',
     ['x', 'f(x)', 'g(x)', 'h(x)', 'f(g(x))'], ['f(x)', 'h(x)', 'f(g(x))']),
    ('all_f_ex_g', 'all f:bf<{B}>[1->1] ex g:bf<{B}>[1->1] all x ex y', ['x', 'y', 'f(x)', 'g(y)', 'g(x)'],
     ['f(x)', 'g(y)', 'g(x)']),
]
SHAPES2 = [
    ('binary_swap', 'ex f:bf<{B}>[2->1] all x, y ex z', ['x', 'y', 'z', 'f(x,y)', 'f(y,z)', 'f(z,x)'],
     ['f(x,y)', 'f(y,z)']),
    ('binary_three', 'ex f:bf<{B}>[2->1] all x, y, z', ['x', 'y', 'z', 'f(x,y)', 'f(y,z)', 'f(x,z)'],
     ['f(x,y)', 'f(y,z)', 'f(x,z)']),
]


def matrix(rng, leaves, need, B):
    T = Terms(rng, leaves, consts_of(B), pconst=0.1)
    atoms = []
    for i in range(rng.randint(2, 4)):
        t = T.term(2, need=[rng.choice(need)])
        r = rng.random()
        if r < 0.55:
            atoms.append('(%s = 0)' % t)
        elif r < 0.85:
            atoms.append('(%s != 0)' % t)
        else:
            atoms.append('(%s = %s)' % (t, T.term(1)))
    # a random Boolean shape: a conjunction of clauses
    clauses = []
    rest = list(atoms)
    while rest:
        k = rng.randint(1, min(2, len(rest)))
        cl, rest = rest[:k], rest[k:]
        clauses.append(cl[0] if k == 1 else '(%s)' % ' || '.join(cl))
    return '(%s)' % ' && '.join(clauses) if len(clauses) > 1 else clauses[0]


def witness_share(tree):
    """For a sentence starting with ex f: the fraction of the functions f
    that satisfy the rest, and whether a constant function does."""
    if tree[0] != 'ex':
        return None
    binders = list(tree[1])
    name, ft = binders[0]
    if not isinstance(ft, O.FunT):
        return None
    rest = (tree[0], tuple(binders[1:]), tree[2]) if len(binders) > 1 else tree[2]
    ev = O.FiniteEval()
    good = 0
    total = 0
    const_ok = False
    A = O.Pow(ft.k, ft.base)
    consts = set(A.const(c, ft.base) for c in ft.base.elements())
    for v in ft.domain():
        total += 1
        if ev.form(rest, {name: v}, {name: ft}):
            good += 1
            if v in consts:
                const_ok = True
    return good / total, const_ok


def candidates(rng, shape, B, attempts, budget=None, quota=None):
    """Keep hard sentences, requiring few witnesses for a true existential."""
    _, prefix, leaves, need = shape
    for _ in range(attempts):
        mat = matrix(rng, leaves, need, B)
        if any(nd not in mat for nd in need):
            continue
        try:
            text = P.annotate('%s %s' % (prefix.replace('{B}', B), mat))
        except P.TypeError_:
            continue                  # a bound variable left out of the matrix
        s = P.parse(text)
        if budget and O.cost(s.tree) > budget:
            continue
        r = s.decide()
        if quota and quota.count[r] == quota.target[r]:
            continue
        if r and prefix.startswith('ex'):
            ws = witness_share(s.tree)
            if ws is None or ws[1] or ws[0] > 0.25:
                continue
        yield text, r


def build(R):
    R.section = 'random hard sentences (answers by enumeration)'
    plans = [(sh, B) for sh in SHAPES for B in ('bv[1]', 'bv[2]')] + [(sh, 'bv[1]') for sh in SHAPES2]
    for shape, B in plans:
        name = shape[0]
        rng = seeded('cegar-%s-%s' % (name, B))
        quota = Quota(3)
        for text, r in candidates(rng, shape, B, 4000, 2000000, quota):
            number = quota.take(r)
            R.verdict('%s_%s_%d%s' % (name, short(B), number, 't' if r else 'f'), text,
                      'random %s over %s: a universal separates applications that can coincide'
                      % (name.replace('_', ' '), B), timeout=120)
            if quota.count == quota.target:
                break
        assert min(quota.count.values()) >= 1, (name, B, quota.count)
