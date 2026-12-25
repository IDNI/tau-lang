"""(l) Closure under the Boolean operations: formulas that are accepted one
by one, sharing the function symbol f, combined by &&, || and !, and bound
by ex f or all f, must be accepted too (never refused) and get the oracle's
answer.  The parts come from different rungs, so a combination usually
leaves every easy case."""

G = 'closure'

PARTS = [
    ("all x ((f(x) & x') = 0)", 'f below the identity'),
    ("(f(0) = 1)", 'a value at a point'),
    ("all x, y (((x & y') = 0) -> ((f(x) & f(y)') = 0))", 'f monotone'),
    ("all w ex x ((x = w) && (f(x) = w))", 'an argument chosen below a universal'),
    ("((f != 0) && (f' != 0))", 'f as an element'),
    ("all x ((f(x) != 0) && (f(x)' != 0))", 'two inequations at every point'),
    ("ex x ((f(x) ^ x) = 0)", 'a fixed point'),
    ("((fex x f(x)) = 1)", 'a join over the bitstrings'),
    ("all x ((f(f(x)) ^ x) = 0)", 'f an involution'),
]
PAIRS = [(0, 1), (1, 2), (2, 3), (3, 4), (4, 5), (5, 6), (6, 7), (7, 8), (8, 0), (1, 5), (2, 6), (3, 8)]


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    first = True
    for B in ('bv[1]', 'bv[2]', 'sbf'):
        T = 'bf<%s>[1->1]' % B
        for i, j in PAIRS:
            a, ca = PARTS[i]
            b, cb = PARTS[j]
            # a quantifier owns everything after it: each part in parentheses
            a, b = '(%s)' % a, '(%s)' % b
            combos = [
                ('and', 'ex f:%s (%s && %s)' % (T, a, b), '%s and %s' % (ca, cb)),
                ('or', 'ex f:%s (%s || %s)' % (T, a, b), '%s or %s' % (ca, cb)),
                ('not', 'ex f:%s (!%s)' % (T, a), 'not: %s' % ca),
                ('implies', 'all f:%s (%s -> %s)' % (T, a, b), 'for all f: %s implies %s' % (ca, cb)),
            ]
            for name, text, comment in combos:
                if name == 'not' and (i, j) != [p for p in PAIRS if p[0] == i][0]:
                    continue
                c = R.verdict(G, '%s_%d_%d_%s' % (short(B), i, j, name), text,
                              'combination accepted: ' + comment,
                              verb='valid' if name == 'implies' else 'sat')
                if first:
                    c.extra['section'] = 'Boolean combinations of accepted formulas sharing f'
                    first = False
