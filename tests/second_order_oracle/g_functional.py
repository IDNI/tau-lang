"""(f) Function quantifiers (ex f, all f) against functional quantifiers
(the term operators fex, fall) and first-order quantifiers mixed in."""

from common import Terms, consts_of, decide, seeded

G = 'functional'
BASES = ['bv[1]', 'bv[2]', 'sbf']


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    def V(slug, text, comment, doc=None, verb='sat', section=None, timeout=60):
        c = R.verdict(G, slug, text, comment, doc=doc, verb=verb, timeout=timeout)
        if section:
            c.extra['section'] = section
        return c

    sec = 'fex and fall are the join and the meet over the bitstrings'
    for B in BASES:
        b = short(B)
        first = B == BASES[0]
        V('fex_is_join_%s' % b, 'all f:bf<%s>[1->1] ((fex x f(x)) = (f(0) | f(1)))' % B,
          'fex x f(x) = f(0) | f(1)', doc=True, verb='valid', section=sec if first else None)
        V('fall_is_meet_%s' % b, 'all f:bf<%s>[1->1] ((fall x f(x)) = (f(0) & f(1)))' % B,
          'fall x f(x) = f(0) & f(1)', doc=True, verb='valid')
        V('fex_fall_two_%s' % b,
          'all f:bf<%s>[2->1] ((fex x (fall y f(x,y))) = ((f(0,0) & f(0,1)) | (f(1,0) & f(1,1))))' % B,
          'fex x fall y f(x,y) over the four coefficients', doc=True, verb='valid')
        V('fex_fall_order_le_%s' % b,
          'all f:bf<%s>[2->1] ((fex x (fall y f(x,y))) <= (fall y (fex x f(x,y))))' % B,
          'fex x fall y <= fall y fex x always', doc=True, verb='valid')
        V('fex_fall_order_eq_%s' % b,
          'all f:bf<%s>[2->1] ((fex x (fall y f(x,y))) = (fall y (fex x f(x,y))))' % B,
          'the two orders differ for f(x,y) = x ^ y', doc=False, verb='valid')
        V('ex_value_vs_fex_%s' % b,
          'all f:bf<%s>[1->1] ((ex x (f(x) != 0)) <-> ((fex x f(x)) != 0))' % B,
          'ex x. f(x) != 0 iff the join of f is not 0', doc=True, verb='valid')
        V('all_value_vs_fall_%s' % b,
          'all f:bf<%s>[1->1] ((all x (f(x) != 0)) <-> ((fall x f(x)) != 0))' % B,
          'all x. f(x) != 0 iff the meet of f is not 0 (Boole: ex x. f(x) = 0 iff f(0) f(1) = 0)',
          doc=True, verb='valid')
        V('fall_wrong_for_all_%s' % b,
          'all f:bf<%s>[1->1] ((all x (f(x) = 0)) <-> ((fall x f(x)) = 0))' % B,
          'all x. f(x) = 0 is not fall x f(x) = 0 (f = id)', doc=False, verb='valid')
        V('fex_through_nested_%s' % b,
          'all f:bf<%s>[1->1] ((fex x f(f(x))) = (f(f(0)) | f(f(1))))' % B,
          'fex through a nested application', doc=True, verb='valid')
        V('fall_inside_ex_f_%s' % b,
          "ex f:bf<%s>[1->1] (((fall x (f(x) ^ x)) = 0) && ((fex x (f(x) & x')) != 0))" % B,
          'fall and fex under ex f: f(0) & f(1)\' = 0 and f(0) != 0; f = 1', doc=True)
        V('fall_inside_ex_f_false_%s' % b,
          "ex f:bf<%s>[1->1] (((fex x (f(x) ^ x)) = 0) && (f(0) != 0))" % B,
          'fex x (f(x) ^ x) = 0 forces f = id, so f(0) = 0', doc=False)
    # the order of fex and fall matters even with no function
    sec = 'the order of fex and fall'
    for B in BASES:
        b = short(B)
        V('fex_fall_xnor_%s' % b, "((fex x:%s (fall y:%s ((x ^ y)'))) != 0)" % (B, B),
          'fex x fall y (x <-> y) = 0', doc=False, section=sec if B == BASES[0] else None)
        V('fall_fex_xnor_%s' % b, "((fall y:%s (fex x:%s ((x ^ y)'))) != 0)" % (B, B),
          'fall y fex x (x <-> y) = 1', doc=True)

    # first-order quantifiers between function quantifiers
    sec = 'first-order quantifiers between function quantifiers'
    for B in BASES:
        b = short(B)
        c = consts_of(B)[0]
        V('element_before_function_%s' % b, 'all x ex f:bf<%s>[1->1] all y (f(y) = (x & y))' % B,
          'f(y) = x & y chosen after x', doc=True, verb='valid',
          section=sec if B == BASES[0] else None)
        V('element_after_function_%s' % b, 'ex f:bf<%s>[1->1] all x, y (f(y) = (x & y))' % B,
          'one f for every x fails', doc=False)
        V('element_between_%s' % b,
          "all x ex f:bf<%s>[1->1] ((f(x) = x') && (f(0) = 1))" % B,
          'f = complement for every x', doc=True, verb='valid')
        V('element_between_false_%s' % b,
          "all x ex f:bf<%s>[1->1] ((f(x) = %s) && (f(0) = 0) && (f(1) = 0))" % (B, c),
          'f = 0 cannot take the value c', doc=False, verb='valid')
        V('function_between_elements_%s' % b,
          "ex x all g:bf<%s>[1->1] ex y ((g(x) ^ g(y)) = (x ^ y))" % B,
          'x, then every g, then y: y = x', doc=True)
        V('function_between_elements_false_%s' % b,
          "all x ex g:bf<%s>[1->1] all y ((g(y) & x) != (g(x) & y))" % B,
          'y = x gives g(x) & x on both sides', doc=False, verb='valid')

    # random mixtures
    sec = 'random mixtures of function, first-order and functional quantifiers'
    rng = seeded('functional-random')
    shapes = [
        ('ex f:bf<{B}>[1->1] all y', ['f(x)', 'x', 'y', 'f(y)'], 'x'),
        ('all f:bf<{B}>[1->1] ex y', ['f(x)', 'x', 'y', 'f(x & y)'], 'x'),
        ('ex f:bf<{B}>[2->1] all y', ['f(x,y)', 'x', 'y', 'f(y,x)'], 'x'),
        ('all y ex f:bf<{B}>[1->1]', ['f(x)', 'x', 'y', 'f(y)'], 'x'),
    ]
    first = True
    for B in BASES:
        b = short(B)
        for si, (prefix, leaves, fq) in enumerate(shapes):
            n = {True: 0, False: 0}
            tries = 0
            while min(n.values()) < 1:
                tries += 1
                assert tries < 3000
                T = Terms(rng, leaves, consts_of(B), pconst=0.1)
                inner = T.term(2, need=[leaves[0]])
                outer = Terms(rng, ['u', 'y'] + [l for l in leaves if 'x' not in l], consts_of(B)).term(1)
                op = rng.choice(['fex', 'fall'])
                atom = '((%s %s %s) %s %s)' % (op, fq, inner, rng.choice(['=', '<=', '!=']),
                                               outer.replace('u', leaves[0].replace('x', 'y')))
                text = '%s %s' % (prefix.replace('{B}', B), atom)
                try:
                    r = decide(text)
                except Exception:
                    continue
                if n[r] >= 1:
                    continue
                n[r] += 1
                V('mixed_%s_%d_%s' % (b, si + 1, 't' if r else 'f'), text,
                  'random: %s over a functional quantifier' % prefix.replace('{B}', B),
                  section=sec if first else None)
                first = False
