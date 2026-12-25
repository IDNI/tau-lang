"""(j) Scaling families with generous but fixed time limits.  The answers
come from the proof named in each family (the instances are beyond
enumeration); the smallest sizes of each family are also decided by the
oracle, which must agree with the proof."""

import itertools
import random

from common import decide

G = 'scaling'


def limit(n_big):
    return 300 if n_big else 120


def xs(k, letter='x'):
    return ['%s%d' % (letter, i + 1) for i in range(k)]


def build(R):
    def S(slug, text, comment, expect, proof, timeout, oracle_check=False, section=None):
        if oracle_check:
            r = decide(text)
            assert r == expect, (slug, r, expect)
        c = R.verdict(G, slug, text, comment, expect=expect, how='proof: ' + proof,
                      timeout=timeout)
        if section:
            c.extra['section'] = section
        return c

    # 1. Skolem at the full tuple, arity k
    sec = 'f fixed at every point of k arguments (Skolem), and a clash'
    for k in (1, 2, 3, 4, 6, 8):
        v = xs(k)
        body = ' & '.join(v)
        text = 'ex f:bf<bv[2]>[%d->1] all %s (f(%s) = (%s))' % (
            k, ', '.join('%s:bv[2]' % x for x in v), ','.join(v), body)
        S('skolem_meet_k%d' % k, text, 'f(x1..xk) = x1 & .. & xk, arity %d' % k, True,
          'f = x1 & .. & xk is a Boolean function', timeout=limit(k >= 6), oracle_check=k <= 2,
          section=sec if k == 1 else None)
    for k in (2, 3, 4, 6, 8):
        v = xs(k)
        text = 'ex f:bf<bv[2]>[%d->1] all %s ((f(%s) = %s) && (f(%s) = %s))' % (
            k, ', '.join('%s:bv[2]' % x for x in v), ','.join(v), v[0], ','.join(v), v[-1])
        S('skolem_clash_k%d' % k, text, 'f(x1..xk) = x1 and = xk, arity %d' % k, False,
          'x1 = 1, xk = 0 gives 1 = 0', timeout=limit(k >= 6), oracle_check=k <= 2)

    # 2. monotone over two universal tuples (2-SAT on the 2^k coefficients)
    sec = 'monotone over two universal tuples: 2-SAT on 2^k coefficients'
    for k in (1, 2, 3, 4, 5):
        a, b = xs(k, 'x'), xs(k, 'y')
        below = ' | '.join('(%s & %s\')' % (p, q) for p, q in zip(a, b))
        zeros = ','.join(['0'] * k)
        ones = ','.join(['1'] * k)
        mono = 'all %s, %s ((((%s)) = 0) -> ((f(%s) & f(%s)\') = 0))' % (
            ', '.join('%s:bv[1]' % x for x in a), ', '.join('%s:bv[1]' % x for x in b),
            below, ','.join(a), ','.join(b))
        S('monotone_false_k%d' % k,
          'ex f:bf<bv[1]>[%d->1] ((%s) && (f(%s) = 1) && (f(%s) = 0))' % (k, mono, zeros, ones),
          'monotone f with f(0..0) = 1 and f(1..1) = 0, arity %d' % k, False,
          'monotone gives f(0..0) <= f(1..1)', timeout=limit(k >= 4), oracle_check=k <= 2,
          section=sec if k == 1 else None)
        S('monotone_true_k%d' % k,
          'ex f:bf<bv[1]>[%d->1] ((%s) && (f(%s) = 0) && (f(%s) = 1))' % (k, mono, zeros, ones),
          'monotone f with f(0..0) = 0 and f(1..1) = 1, arity %d' % k, True,
          'f = x1 is monotone', timeout=limit(k >= 4), oracle_check=k <= 2)

    # 3. 3-SAT as ex f all c ex v (the all-ex prefix is NP-hard)
    sec = 'a CNF as ex f all clause ex variable: true iff the CNF is satisfiable'
    rng = random.Random('so-indep-scaling-3sat')
    first = True
    for kv, kc in ((2, 2), (2, 3), (3, 3), (3, 4), (4, 5)):
        nv, nc = 1 << kv, 1 << kc
        width = 2 if nc < 8 else 3
        for want in (True, False):
            if want:
                # planted: every clause is true under a hidden assignment
                hidden = rng.randrange(1 << nv)
                cnf = []
                while len(cnf) < nc:
                    cl = [(v, rng.random() < 0.5) for v in rng.sample(range(nv), width)]
                    if any(((hidden >> v) & 1) == s for v, s in cl):
                        cnf.append(cl)
            else:
                # an unsatisfiable core on the first `width` variables, then
                # random clauses
                cnf = [[(v, bool((signs >> j) & 1)) for j, v in enumerate(range(width))]
                       for signs in range(1 << width)]
                while len(cnf) < nc:
                    cnf.append([(v, rng.random() < 0.5) for v in rng.sample(range(nv), width)])
                rng.shuffle(cnf)
            sat = any(all(any(((asg >> v) & 1) == s for v, s in cl) for cl in cnf)
                      for asg in range(1 << nv))
            assert sat == want
            text = encode_3sat(cnf, kv, kc)
            S('cnf_v%d_c%d_%s' % (nv, nc, 'sat' if sat else 'unsat'), text,
              '%d variables, %d clauses of %d literals, f the assignment' % (nv, nc, width), sat,
              'f is the assignment; all clause ex variable picks a true literal; the CNF is %s '
              '(all %d assignments tried)' % ('satisfiable' if sat else 'unsatisfiable', 1 << nv),
              timeout=limit(kv >= 3), oracle_check=(kv == 2 and kc == 2),
              section=sec if first else None)
            first = False

    # 4. interpolation through many points (coefficient form of the criterion)
    sec = 'data at many points of a function of k arguments: the coefficient form'
    rng = random.Random('so-indep-scaling-points')
    first = True
    for k, n in ((2, 4), (3, 6), (4, 8), (5, 12), (6, 16)):
        got = {True: 0, False: 0}
        tries = 0
        while min(got.values()) < 1:
            tries += 1
            assert tries < 100000
            pts = [tuple(rng.randrange(4) for _ in range(k)) for _ in range(n)]
            ys = [rng.randrange(4) for _ in range(n)]
            ok = interpolable(pts, ys, k, 2)
            if got[ok] >= 1:
                continue
            got[ok] += 1
            data = ' && '.join('(f(%s) = {%d}:bv[2])' % (','.join('{%d}:bv[2]' % c for c in p), y)
                               for p, y in zip(pts, ys))
            text = 'ex f:bf<bv[2]>[%d->1] (%s)' % (k, data)
            S('points_k%d_n%d_%s' % (k, n, 't' if ok else 'f'), text,
              '%d values of a function of %d arguments over bv[2]' % (n, k), ok,
              'f(a) must lie between U_a and V_a\' at every bitstring a, U_a = join of y_i t_i^a, '
              'V_a = join of y_i\' t_i^a; solvable iff U_a V_a = 0 for all a',
              timeout=limit(k >= 5), oracle_check=k <= 2, section=sec if first else None)
            first = False

    # 6. one counterexample suffices: f(0..0) != f(1..1), arity k
    sec = 'two points read through universal tuples: f(0..0) and f(1..1)'
    for k in (1, 2, 3, 4, 6):
        a, b = xs(k, 'x'), xs(k, 'y')
        guard = '(%s & %s)' % (' & '.join(x + "'" for x in a), ' & '.join(b))
        body = '((%s & ((f(%s) ^ f(%s))\')) = 0)' % (guard, ','.join(a), ','.join(b))
        allv = 'all %s, %s' % (', '.join('%s:bv[1]' % x for x in a), ', '.join('%s:bv[1]' % y for y in b))
        S('two_points_k%d' % k, 'ex f:bf<bv[1]>[%d->1] %s %s' % (k, allv, body),
          'only x = 0..0, y = 1..1 matter: f(0..0) != f(1..1), arity %d' % k, True,
          'f = x1', timeout=limit(k >= 4), oracle_check=k <= 2,
          section=sec if k == 1 else None)
        S('two_points_clash_k%d' % k,
          'ex f:bf<bv[1]>[%d->1] ((%s %s) && (f(%s) = f(%s)))' % (k, allv, body, ','.join(['0'] * k),
                                                             ','.join(['1'] * k)),
          'the same with f(0..0) = f(1..1)', False, 'the two requirements contradict',
          timeout=limit(k >= 4), oracle_check=k <= 2)

    # 5. a chain of functions at nested tuples (parity)
    sec = 'functions at nested tuples: f_i(x1..xi) = f_(i-1)(x1..x(i-1)) ^ xi'
    for n in (2, 3, 4, 5, 6):
        binders = ' '.join('ex f%d:bf<bv[1]>[%d->1]' % (i, i) for i in range(1, n + 1))
        v = xs(n)
        eqs = ['(f1(x1) = x1)']
        for i in range(2, n + 1):
            eqs.append('(f%d(%s) = (f%d(%s) ^ x%d))' % (i, ','.join(v[:i]), i - 1, ','.join(v[:i - 1]), i))
        allv = 'all %s' % ', '.join('%s:bv[1]' % x for x in v)
        S('parity_chain_n%d' % n, '%s %s (%s)' % (binders, allv, ' && '.join(eqs)),
          'a chain of %d functions, the last the parity of %d bits' % (n, n), True,
          'f_i = x1 ^ .. ^ xi', timeout=limit(n >= 5), oracle_check=n <= 2,
          section=sec if n == 2 else None)
        bad = eqs + ['(f%d(%s) = x1)' % (n, ','.join(v))]
        S('parity_chain_clash_n%d' % n, '%s %s (%s)' % (binders, allv, ' && '.join(bad)),
          'the same chain with f_n = x1 as well', False,
          'parity of x1..xn differs from x1 at x2 = 1, the rest 0', timeout=limit(n >= 5),
          oracle_check=n <= 2)


def encode_3sat(cnf, kv, kc):
    """ex f all c ex v: clause c holds a literal on v whose sign f(v) meets."""
    cs = xs(kc, 'c')
    vs = xs(kv, 'v')
    occ = []
    for ci, cl in enumerate(cnf):
        for v, s in cl:
            conds = ['(%s = %d)' % (cs[j], (ci >> j) & 1) for j in range(kc)]
            conds += ['(%s = %d)' % (vs[j], (v >> j) & 1) for j in range(kv)]
            conds.append('(f(%s) = %d)' % (','.join(vs), 1 if s else 0))
            occ.append('(%s)' % ' && '.join(conds))
    return 'ex f:bf<bv[1]>[%d->1] all %s ex %s (%s)' % (
        kv, ', '.join('%s:bv[1]' % c for c in cs), ', '.join('%s:bv[1]' % v for v in vs),
        ' || '.join(occ))


def interpolable(pts, ys, k, m):
    top = (1 << m) - 1
    for a in range(1 << k):
        U = V = 0
        for p, y in zip(pts, ys):
            e = top
            for l in range(k):
                e &= p[l] if (a >> l) & 1 else top ^ p[l]
            U |= y & e
            V |= (top ^ y) & e
        if U & V:
            return False
    return True
