"""(s) Theorems on Boolean functions from the literature on Boolean equations,
over an atomless and a finite algebra, each with a false neighbour: a statement
that a slip in a coefficient or in the order of the quantifiers would give."""

G = 'theorems'

F1 = 'bf<{B}>[1->1]'
F2 = 'bf<{B}>[2->1]'
FF = 'bf<bf<{B}>[1->1]>[1->1]'

# name, theorem, what it says, neighbour, change in the variant
THEOREMS = [
    ('expansion', 'all f:' + F1 + ' all x f(x) = (f(1) & x) | (f(0) & x\')',
     'the expansion of Boole',
     'all f:' + F1 + ' all x f(x) = (f(0) & x) | (f(1) & x\')', 'Swap the endpoint values'),
    ('consistency', 'all f:' + F1 + ' ((ex x f(x) = 0) <-> (f(0) & f(1) = 0))',
     'f(x) = 0 has a solution when f(0) f(1) = 0',
     'all f:' + F1 + ' ((ex x f(x) = 0) <-> (f(0) = 0 || f(1) = 0))', 'Test only the endpoints separately'),
    ('range', 'all f:' + F1 + ' all y ((ex x f(x) = y) <-> (f(0) & f(1) <= y && y <= (f(0) | f(1))))',
     'the range of f is an interval',
     'all f:' + F1 + ' all y ((ex x f(x) = y) <-> (f(0) <= y && y <= f(1)))', 'Use f(0) and f(1) as ordered bounds'),
    ('least_value', 'all f:' + F1 + ' f(f(0)) = (f(0) & f(1))',
     'f takes its least value at f(0)',
     'all f:' + F1 + ' f(f(1)) = (f(0) & f(1))', 'Evaluate at f(1)'),
    ('greatest_value', 'all f:' + F1 + ' f(f(1)) = (f(0) | f(1))',
     'f takes its greatest value at f(1)',
     'all f:' + F1 + ' f(f(1)\') = (f(0) | f(1))', 'Evaluate at the complement of f(1)'),
    ('general_solution',
     'all f:' + F1 + ' all a (f(a) = 0 -> (all t f((t & f(t)\') | (a & f(t))) = 0))',
     'one solution a gives them all: t & f(t)\' | a & f(t) is a solution for every t (Loewenheim)',
     'all f:' + F1 + ' all a (f(a) = 0 -> (all t f((t & f(t)) | (a & f(t)\')) = 0))', 'Swap the two parts'),
    ('general_solution_reaches_all',
     'all f:' + F1 + ' all a all t ((f(a) = 0 && f(t) = 0) -> ((t & f(t)\') | (a & f(t))) = t)',
     'and each solution t is the value at itself',
     'all f:' + F1 + ' all a all t (f(a) = 0 -> ((t & f(t)\') | (a & f(t))) = t)', 'Drop the condition on t'),
    ('third_power', 'all f:' + F1 + ' all x f(f(f(x))) = f(x)',
     'a function of one argument is its own third power',
     'all f:' + F1 + ' all x f(f(x)) = f(x)', 'Use the second power'),
    ('fixed_point', 'all f:' + F1 + ' ((ex x f(x) = x) <-> f(0) <= f(1))',
     'f has a fixed point when f(0) <= f(1)',
     'all f:' + F1 + ' ((ex x f(x) = x) <-> f(1) <= f(0))', 'Reverse the inequality'),
    ('isotone', 'all f:' + F1 + ' ((all x all y (x <= y -> f(x) <= f(y))) <-> f(0) <= f(1))',
     'f keeps the order when it keeps it at 0 and 1',
     'all f:' + F1 + ' all x all y (x <= y -> f(x) <= f(y))', 'Drop the condition on the endpoints'),
    ('one_to_one', 'all f:' + F1 + ' ((all x all y (f(x) = f(y) -> x = y)) <-> f(1) = f(0)\')',
     'f is one to one when f(1) is the complement of f(0)',
     'all f:' + F1 + ' ((all x all y (f(x) = f(y) -> x = y)) <-> f(1) != f(0))', 'Require distinct endpoint values'),
    ('one_to_one_is_onto', 'all f:' + F1 + ' ((all x all y (f(x) = f(y) -> x = y)) <-> (all y ex x f(x) = y))',
     'one to one and onto are the same for a function of one argument',
     'all f:' + F1 + ' ((all x all y (f(x) = f(y) -> x = y)) <-> (ex x f(x) = 1))', 'Require only 1 in the range'),
    ('involution', 'all f:' + F1 + ' ((all x f(f(x)) = x) <-> f(1) = f(0)\')',
     'and then f is its own inverse',
     'all f:' + F1 + ' ((all x f(f(x)) = x) <-> f(1) = 1)', 'Fix 1'),
    ('ring_sum', 'all f:' + F1 + ' all x all y f(x ^ y) = (f(x) ^ f(y) ^ f(0))',
     'f is affine for the ring sum',
     'all f:' + F1 + ' all x all y f(x ^ y) = (f(x) ^ f(y))', 'Omit f(0)'),
    ('additive', 'all f:' + F1 + ' ((all x all y f(x ^ y) = (f(x) ^ f(y))) <-> f(0) = 0)',
     'the solutions of the equation of Cauchy for the ring sum',
     'all f:' + F1 + ' ((all x all y f(x ^ y) = (f(x) ^ f(y))) <-> (f(0) = 0 && f(1) = 1))', 'Also require f(1) = 1'),
    ('interpolation', 'all a, b, c, d:{B} ((ex f:' + F1 + ' (f(a) = c && f(b) = d)) <-> (c ^ d) <= (a ^ b))',
     'a function through two points: the values differ where the arguments do',
     'all a, b, c, d:{B} ((ex f:' + F1 + ' (f(a) = c && f(b) = d)) <-> a != b)', 'Require only distinct arguments'),
    ('verification', 'all f, g:' + F2 + ' ((all x all y f(x, y) = g(x, y)) <-> (f(0, 0) = g(0, 0) && '
     'f(0, 1) = g(0, 1) && f(1, 0) = g(1, 0) && f(1, 1) = g(1, 1)))',
     'an identity holds when it holds at 0 and 1',
     'all f, g:' + F2 + ' ((all x all y f(x, y) = g(x, y)) <-> (f(0, 0) = g(0, 0) && f(1, 1) = g(1, 1)))',
     'Check only the diagonal'),
    ('symmetric', 'all f:' + F2 + ' ((all x all y f(x, y) = f(y, x)) <-> f(0, 1) = f(1, 0))',
     'f is symmetric when it is at (0, 1)',
     'all f:' + F2 + ' ((all x all y f(x, y) = f(y, x)) <-> f(0, 0) = f(1, 1))', 'Compare the two diagonal values'),
    ('selection', 'all r:' + F2 + ' ((all x ex y r(x, y) = 0) <-> (ex f:' + F1 + ' all x r(x, f(x)) = 0))',
     'a solution y for every x is a function of x',
     'all r:' + F2 + ' ((all x ex y r(x, y) = 0) <-> (ex y all x r(x, y) = 0))', 'Choose y before x'),
    ('elimination', 'all r:' + F2 + ' ((ex x ex y r(x, y) = 0) <-> (r(0, 0) & r(0, 1) & r(1, 0) & r(1, 1) = 0))',
     'two unknowns: the product of all four values',
     'all r:' + F2 + ' ((ex x ex y r(x, y) = 0) <-> (r(0, 0) & r(1, 1) = 0))', 'Use only the diagonal product'),
    ('expansion_over_functions', 'all h:' + FF + ' all g:' + F1 + ' h(g) = (h(1) & g) | (h(0) & g\')',
     'the expansion of a function whose arguments are functions',
     'all h:' + FF + ' all g:' + F1 + ' h(g) = h(1)', 'Use only h(1)'),
]


def build(R):
    for B, short in (('sbf', 'sbf'), ('bv[2]', 'bv2')):
        first = True
        for name, text, says, other, variant in THEOREMS:
            for slug, body, comment, doc in ((name, text, says, True),
                    ('not_' + name, other, 'Invalid variant. ' + variant, False)):
                body = body.replace('{B}', B)
                c = R.verdict(G, '%s_%s' % (slug, short), body, comment, doc=doc, verb='valid')
                if first:
                    c.extra['section'] = 'over ' + B
                    first = False
