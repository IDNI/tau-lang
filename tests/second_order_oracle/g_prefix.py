"""(b) The classification by prefix (one function f of arity k at n points,
each point a whole k-tuple of quantified variables):
    easy:  only existentials; one universal; existentials then one
           universal; existentials then two universals (2-SAT on the
           coefficients);
    hard:  every prefix with a universal followed by an existential, or
           three universals.
Each prefix gets a true and a false instance over several algebras; the
matrices are random, the answers enumerated."""

from common import Terms, consts_of, decide, seeded, short


EASY = ['E', 'EE', 'EEE', 'A', 'EA', 'EEA', 'AA', 'EAA']
HARD = ['AE', 'AAA', 'EAE', 'AEA', 'AEE', 'AAE']

POINT_NAMES = ['a', 'b', 'c', 'd']


def point_vars(i, k):
    p = POINT_NAMES[i]
    if k == 1:
        return [p]
    return ['%s%d' % (p, l + 1) for l in range(k)]


def app(i, k):
    return 'f(%s)' % ','.join(point_vars(i, k))


def matrix_bv1(rng, n, k):
    """A random CNF over bits: literals on the values f(point) and on the
    coordinates of the points (equal to 0/1, or to each other)."""
    clauses = []
    for _ in range(rng.randint(2, 4)):
        lits = []
        for _ in range(rng.randint(2, 3)):
            r = rng.random()
            if r < 0.45:
                a = app(rng.randrange(n), k)
                lits.append('(%s = %s)' % (a, rng.choice(['0', '1'])))
            elif r < 0.7 and n > 1:
                i, j = rng.sample(range(n), 2)
                op = rng.choice(['=', '!='])
                lits.append('(%s %s %s)' % (app(i, k), op, app(j, k)))
            elif r < 0.85 and n > 1:
                i, j = rng.sample(range(n), 2)
                l = rng.randrange(k)
                op = rng.choice(['=', '!='])
                lits.append('(%s %s %s)' % (point_vars(i, k)[l], op, point_vars(j, k)[l]))
            else:
                v = rng.choice(point_vars(rng.randrange(n), k))
                lits.append('(%s = %s)' % (v, rng.choice(['0', '1'])))
        lits = list(dict.fromkeys(lits))
        clauses.append('(%s)' % ' || '.join(lits) if len(lits) > 1 else lits[0])
    return '(%s)' % ' && '.join(clauses)


def matrix_general(rng, n, k, B):
    """A conjunction of equations and inequations of random terms."""
    leaves = []
    for i in range(n):
        leaves.append(app(i, k))
        leaves.extend(point_vars(i, k))
    T = Terms(rng, leaves, consts_of(B), pconst=0.2)
    parts = []
    m = rng.randint(1, 3)
    for j in range(m):
        need = [app(rng.randrange(n), k)]
        t = T.term(2, need=need)
        parts.append('(%s %s 0)' % (t, '=' if j == 0 or rng.random() < 0.6 else '!='))
    # every point's application occurs somewhere
    text = ' && '.join(parts)
    for i in range(n):
        if app(i, k) not in text:
            t = T.term(1, need=[app(i, k)])
            parts.append('(%s = 0)' % t)
            text = ' && '.join(parts)
    if len(parts) == 1:
        return parts[0]
    return '(%s)' % ' && '.join(parts)


def sentence(prefix, k, B, mat):
    out = 'ex f:bf<%s>[%d->1]' % (B, k)
    for i, q in enumerate(prefix):
        vs = point_vars(i, k)
        out += ' %s %s' % ('ex' if q == 'E' else 'all', ', '.join('%s:%s' % (v, B) for v in vs))
    return '%s %s' % (out, mat)


def build(R):
    plans = [(prefix, B, k, 'prefix-%s-%s-%d' % (prefix, B, k), f'of arity {k} over {B}, random matrix')
             for prefix in EASY + HARD for B, k in [('bv[1]', 1), ('bv[1]', 2), ('bv[2]', 1)]]
    # Arity 3 for the two-universal row (2-SAT on 8 coefficients) and the hard rows.
    plans += [(p, 'bv[1]', 3, 'prefix3-' + p, 'of arity 3 over bv[1]') for p in ('EA', 'AA', 'AE', 'AAA')]
    # The atomless algebra, arity 1, small matrices.
    plans += [(p, 'sbf', 1, 'prefix-sbf-' + p, 'unary over the atomless sbf') for p in ('EA', 'AA', 'AE', 'EAE')]
    for prefix, B, k, seed, note in plans:
        rng, n, got = seeded(seed), len(prefix), {}
        for _ in range(2999):
            mat = matrix_bv1(rng, n, k) if B == 'bv[1]' else matrix_general(rng, n, k, B)
            if any(app(i, k) not in mat for i in range(n)):
                continue
            text = sentence(prefix, k, B, mat)
            got.setdefault(decide(text), text)
            if len(got) == 2:
                break
        else:
            raise AssertionError((prefix, B, k))
        cls = 'easy' if prefix in EASY else 'hard'
        if B == 'bv[1]' and k == 1:
            R.section = {EASY[0]: 'easy prefixes', HARD[0]: 'hard prefixes (a universal before an existential, or three universals)'}.get(prefix)
        for r in (True, False):
            R.verdict('%s_%s_%s_k%d_%s' % (cls, prefix.lower(), short(B), k, 't' if r else 'f'), got[r],
                      f'prefix {prefix} after ex f ({cls} class), f {note}',
                      timeout=120 if cls == 'hard' or k == 3 or B == 'sbf' else 60)
