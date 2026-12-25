"""(h) `solve` with free functions, those of the front block of a sentence
here.  For a satisfiable sentence the test substitutes the printed functions
back (check_witness.sh) and asks Tau whether the formula then holds; the form
of the printed value is not compared.  For an unsatisfiable one, `solve` must
say there is no solution."""

import g_cegar
import tauparse as P
import oracle as O
from common import seeded

G = 'solve'


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    def W(slug, text, comment, section=None, timeout=60):
        c = R.witness(G, slug, text, comment, timeout=timeout)
        if section:
            c.extra['section'] = section
        return c

    sec = 'solvable: the printed functions are substituted back'
    for B in ('bv[1]', 'bv[2]', 'bv[3]', 'sbf'):
        b = short(B)
        c = '{1}:%s' % B if B.startswith('bv') else '{p}:sbf'
        W('complement_%s' % b, 'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(1) = 0))' % B,
          'two coefficients given', section=sec if B == 'bv[1]' else None)
        W('interval_%s' % b, "ex f:bf<%s>[1->1] all x (((f(x) & x') = 0) && ((x & %s) <= f(x)))" % (B, c),
          'an interval of functions x & c <= f(x) <= x')
        W('binary_%s' % b, "ex f:bf<%s>[2->1] all x, y (f(x,y) = (x & y'))" % B,
          'a binary function fixed at every point')
        W('inner_existential_%s' % b, 'ex f:bf<%s>[1->1] all w ex x ((x = w) && (f(x) = w))' % B,
          'an argument chosen below a universal')
        W('two_functions_%s' % b, 'ex f:bf<%s>[1->1] ex g:bf<%s>[1->1] all x (((f(x) ^ g(x)) = x) && (f(0) = 1))' % (B, B),
          'two functions in one equation')
        W('nested_%s' % b, 'ex f:bf<%s>[1->1] ((f(0) = 1) && (f(f(0)) = 0))' % B,
          'nested application: f(1) = 0')
    W('point_data_bv2', 'ex f:bf<bv[2]>[1->1] ((f({1}:bv[2]) = {2}:bv[2]) && (f(0) = {2}:bv[2]))',
      'values at a point strictly between 0 and 1')
    W('point_data_bv3',
      'ex f:bf<bv[3]>[2->1] ((f({1}:bv[3], {2}:bv[3]) = {4}:bv[3]) && (f({6}:bv[3], {5}:bv[3]) = {3}:bv[3]))',
      'two points of a binary function over bv[3]')
    W('inequation_bv2', "ex f:bf<bv[2]>[1->1] all x ((f(x) != 0) && ((f(x) & (x & {1}:bv[2])) = 0))",
      'one equation and one inequation at the universal point')
    W('two_inequations_bv2', "ex f:bf<bv[2]>[1->1] all x ((f(x) != 0) && (f(x)' != 0))",
      'two inequations: a constant strictly between 0 and 1')
    W('sbf_simple', "ex f:sbf[1] all x:sbf (((f(x) & x) = 0) && ((f(x) | x) = 1))",
      'sbf[1]: the complement')
    W('sbf_two_args', "ex f:sbf[2] all x:sbf, y:sbf (f(x,y) = (x | y'))", 'sbf[2]')
    W('atomless_letter', 'ex f:bf<sbf>[1->1] all x (f(x) = (x & {p}:sbf))',
      'a coefficient that is a letter of sbf')
    W('atomless_between', "ex f:bf<sbf>[1->1] all x ((f(x) != 0) && (f(x)' != 0))",
      'over sbf: a value strictly between 0 and 1 at every point')
    W('chain_bv1', "ex a:bf<bv[1]>[1->1] all c:bf<bv[1]>[2->1] ex d:bf<bv[1]>[2->1] all p, s ((a(p) = p) && (d(p,s) = (a(p) & c(p,s)')))",
      'the front function of a chain of function quantifiers', timeout=120)

    # random hard sentences with a function-only front block
    sec = 'solvable random hard sentences (as in the cegar group)'
    first = True
    for name in ('two_universals', 'three_universals', 'henkin', 'nested_apps', 'all_ex_all'):
        shape = [s for s in g_cegar.SHAPES if s[0] == name][0]
        _, prefix, leaves, need = shape
        for B in ('bv[1]', 'bv[2]'):
            rng = seeded('solve-%s-%s' % (name, B))
            tries = 0
            while True:
                tries += 1
                assert tries < 4000, name
                mat = g_cegar.matrix(rng, leaves, need, B)
                if any(nd not in mat for nd in need):
                    continue
                text = '%s %s' % (prefix.replace('{B}', B), mat)
                try:
                    text = P.annotate(text)
                except P.TypeError_:
                    continue
                if not P.parse(text).decide():
                    continue
                ws = g_cegar.witness_share(text)
                if ws is None or ws[1] or ws[0] > 0.25:
                    continue
                break
            W('random_%s_%s' % (name, short(B)), text,
              'random %s over %s, few functions are solutions' % (name.replace('_', ' '), B),
              section=sec if first else None, timeout=120)
            first = False

    # no solution
    sec = 'no solution'
    nones = [
        ('clash_bv2', 'ex f:bf<bv[2]>[1->1] ((f(0) = 1) && (all x (f(x) = 0)))', 'f(0) = 1 against f = 0'),
        ('point_between_bv2', 'ex f:bf<bv[2]>[1->1] ((f(0) = 0) && (f({1}:bv[2]) = 1))',
         'f(0) = 0 and f(P) = 1 clash where P is 0'),
        ('nested_three_bv1', 'ex f:bf<bv[1]>[1->1] ((f(0) = 1) && (f(f(0)) = 1) && (f(f(f(0))) = 0))',
         'nested applications'),
        ('separated_bv2', 'ex f:bf<bv[2]>[1->1] all w ex x ((x = 0) && (f(x) = w))',
         'f(0) cannot follow w'),
        ('general_matrix_bv2',
         "ex f:bf<bv[2]>[1->1] all x (((x != 0) -> ((f(x) <= x) && (f(x) != 0))) && ((x != 1) || (f(x) != 1)))",
         'all x ex y holds, no Boolean function'),
        ('two_orders_sbf', "ex f:bf<sbf>[2->1] all v, a ((((v' & a) & f(a,v)) | ((v & a') & f(v,a)')) = 0)",
         'f(1,0) asked 0 and 1'),
        ('sbf_not_constant', 'ex f:sbf[1] all x:sbf (f(x) = {p}:sbf)', 'no simple function is the constant p'),
        ('two_functions_bv1', 'ex f:bf<bv[1]>[1->1] ex g:bf<bv[1]>[1->1] all x, y ((f(x) ^ g(y)) = (x & y))',
         'x & y is no sum of a function of x and one of y'),
    ]
    first = True
    for slug, text, comment in nones:
        c = R.witness(G, 'none_' + slug, text, comment)
        assert c.kind == 'none', slug
        if first:
            c.extra['section'] = sec
            first = False
