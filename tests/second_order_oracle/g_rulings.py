"""(k) Cases for the later rulings:
  * a variable of type sbf (any number of letters) applied to k arguments:
    the arguments replace x1..xk by index, every other letter stays; two
    argument counts for one variable are a type error; with free variables
    in its scope, or streams read at more than one step, it is refused with
    a message that suggests sbf[n] or bf<sbf>[n->1];
  * letters other than x1, x2, ... in a written function value are not
    arguments: they stay in the result;
  * an algebra that cannot be inferred is a user error, never a default;
  * <= and < between values or functions over bv[m] compare as unsigned
    numbers, between functions at every argument (f < g: f(x) < g(x) at
    every x); the Boolean order is written f & g' = 0."""

from common import Terms, consts_of, decide, seeded

G = 'rulings'


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    def V(slug, text, comment, doc=None, verb='sat', section=None, literal=False,
          proof=None, annotate=True):
        if proof:
            c = R.verdict(G, slug, text, comment, verb=verb, expect=doc, how='proof: ' + proof)
        else:
            c = R.verdict(G, slug, text, comment, doc=doc, verb=verb, literal_order=literal,
                          annotate=annotate)
        if section:
            c.extra['section'] = section
        return c

    # ------------------------------------------------------------ applied sbf
    sec = 'sbf applied to k arguments: x1..xk replaced by index, the other letters stay'
    V('sbf_applied_cannot_hold_x1', 'ex f:sbf (f(0) = {x1}:sbf)',
      'f(0) is f with x1 := 0, which has no x1', doc=False, section=sec)
    V('bf_applied_coefficient_x1', 'ex f:bf<sbf>[1->1] (f(0) = {x1}:sbf)',
      'over bf<sbf>[1->1] a coefficient is any element, x1 included', doc=True)
    V('sbf1_applied_x1', 'ex f:sbf[1] (f(0) = {x1}:sbf)',
      'over sbf[1] a coefficient is 0 or 1', doc=False)
    V('sbf_applied_other_letter', 'ex f:sbf ((f(0) | f(1)) = {x2}:sbf)',
      'f = x2: the letter x2 stays when f is applied to one argument', doc=True)
    V('sbf1_applied_other_letter', 'ex f:sbf[1] ((f(0) | f(1)) = {x2}:sbf)',
      'sbf[1] has no x2', doc=False)
    V('bf_applied_other_letter', 'ex f:bf<sbf>[1->1] ((f(0) | f(1)) = {x2}:sbf)',
      'bf<sbf>[1->1]: constant x2', doc=True)
    V('sbf_applied_identity', 'ex f:sbf all x:sbf (f(x) = x)', 'f = x1', doc=True)
    V('sbf_applied_cannot_meet_x1', 'ex f:sbf all x:sbf (f(x) = (x & {x1}:sbf))',
      'f(x) = x & x1 at x = 1 asks a coefficient equal to x1', doc=False)
    V('bf_applied_meets_x1', 'ex f:bf<sbf>[1->1] all x:sbf (f(x) = (x & {x1}:sbf))',
      'over bf<sbf>[1->1] the coefficient at 1 may be the letter x1', doc=True)
    V('sbf_applied_keeps_x2', 'all f:sbf ((f = {x1 & x2}:sbf) -> (f(1) = {x2}:sbf))',
      'x1 & x2 applied to 1 is x2', doc=True, verb='valid')
    V('sbf_applied_keeps_x2_false', 'all f:sbf ((f = {x1 & x2}:sbf) -> (f(1) = 1))',
      'x2 is not dropped', doc=False, verb='valid')
    V('sbf_applied_keeps_p', 'all f:sbf ((f = {x1 & p}:sbf) -> (f({q}:sbf) = {q & p}:sbf))',
      'x1 & p applied to q is q & p', doc=True, verb='valid')
    V('sbf_applied_two_args', "ex f:sbf all x:sbf, y:sbf (f(x,y) = (x & y'))",
      'two arguments: f = x1 & x2\'', doc=True)
    V('sbf_applied_two_args_unique',
      "ex f:sbf ((all x:sbf, y:sbf (f(x,y) = (x & y'))) && (f != {x1 & x2'}:sbf))",
      'the values at all points fix f as an element', doc=False)
    V('sbf_applied_every_element', 'all a:sbf ex f:sbf (f(0) = a)',
      'f(0) has no x1, so a = x1 is never reached', doc=False, verb='valid')
    V('bf_applied_every_element', 'all a:sbf ex f:bf<sbf>[1->1] (f(0) = a)',
      'over bf<sbf>[1->1] every element is a value', doc=True, verb='valid')
    V('sbf_applied_as_element', 'ex f:sbf ((f(1) = 0) && (f != 0))', "f = x1'", doc=True)
    V('sbf_applied_as_element_zero', 'ex f:sbf ((f(1) = 0) && (f(0) = 0) && (f != 0))',
      'both coefficients on x1 are 0, so f = 0', doc=False)
    V('sbf_applied_constant', 'all f:sbf ((f(0) = f(1)) -> (all x:sbf (f(x) = f(0))))',
      'equal coefficients on x1: f does not depend on x1', doc=True, verb='valid')
    V('sbf_applied_two_variables',
      'ex f:sbf ex g:sbf all x:sbf ((f(x) = g(x, x)) && (g(x, 0) = x) && (f(1) != 1))',
      'one variable applied to one argument, one to two: f(x) = g(x,x) = g(1,1) & x, g(1,1) = 0 works',
      doc=True)
    V('sbf_applied_two_variables_false',
      'ex f:sbf ex g:sbf ((all x:sbf ((f(x) = g(x, x)) && (g(x, 0) = x))) && (g(1,1) = 0) && (f != 0))',
      'f(x) = g(1,1) & x = 0 for every x makes f = 0', doc=False)
    V('sbf_applied_two_variables_true',
      "ex f:sbf ex g:sbf all x:sbf ((f(x) = g(x, x')) && (g(x, 0) = x))",
      'g = x1 & x2\' | x1, f = g(x, x\') = x', doc=True)
    V('sbf_applied_nested', 'ex f:sbf all x:sbf ((f(f(x)) = x) && (f(0) = 1))',
      'f = x1\' is an involution with f(0) = 1', doc=True)
    V('sbf_applied_nested_letter', 'ex f:sbf ((f(f(0)) = {x2}:sbf) && (f(0) = 0))',
      'f(f(0)) = f(0) = 0 here', doc=False)
    errs = [
        ('sbf_two_counts', 'sat ex f:sbf all x:sbf ((f(x) = x) && (f(x, x) = x))',
         'one sbf variable applied to one and to two arguments'),
        ('sbf_two_counts_valid', 'valid all f:sbf (f(0) <= f(0, 1))',
         'one sbf variable applied to one and to two arguments'),
    ]
    for slug, cmd, comment in errs:
        R.refuse(G, 'error_' + slug, cmd, comment,
                 'the meaning is a type error (one arity per function variable)',
                 check=cmd.split(' ', 1)[1],
                 regex='f is applied to 2 and to 1 arguments')
    # Such a formula was refused once. It has a meaning like any other, and
    # `sat` answers it where each step is decided by itself: the values of the
    # streams at that step are bound there, as by `ex`. No answer is wrong for
    # being given, so what is asked for is the answer.
    V('sbf_applied_stream', 'always (ex f:sbf ((f(o1[t]:sbf) = 1) && (f(0) = 0)))',
      'sbf applied to a stream', doc=True,
      proof='o1[t] = 1 and f = {x1} at every step').extra['no_run'] = True
    V('sbf_applied_stream_letter',
      'always (ex f:sbf ((f(0) = o1[t]:sbf) && (o1[t]:sbf = {x1}:sbf)))',
      'sbf applied, its value a stream', doc=False,
      proof='f(0) has no letter x1, whatever f is')
    R.refuse(G, 'sbf_applied_stream_back',
             'sat always (ex f:sbf ((f(o1[t]:sbf) = o1[t-1]:sbf) && (f(0) = 0)))',
             'sbf applied beside a read of an earlier step',
             'step 0 reads o1[-1] and is refused by that read',
             regex='the read o1\\\\[t-1\\\\]:sbf at step 0 is a read before step 0')
    V('sbf_applied_stream_back_from_step_1',
      'always ([t > 0] -> (ex f:sbf ((f(o1[t]:sbf) = o1[t-1]:sbf) && (f(0) = 0))))',
      'the same from step 1 on', doc=True, proof='o1 = 0')
    V('sbf_applied_stream_back_from_step_1_lost',
      '(o1[0]:sbf = 1) && always ([t > 0] -> '
      '(ex f:sbf ((f(o1[t]:sbf) = o1[t-1]:sbf) && (f(0) = 0) && o1[t]:sbf = 0)))',
      'the same with fixed outputs', doc=False, proof='o1[0] = 1 = f(o1[1]) = f(0) = 0')
    R.gone(G, 'sbf_applied_free_variable', 'ex f:sbf ((f(a:sbf) = 0) && (f(1) = 1))',
           'sbf applied with a free variable in its scope')
    V('sbf_applied_free_variable_is_zero',
      'all a:sbf ((ex f:sbf (f(a) = 0 && f(1) = 1)) <-> a = 0)',
      'f(1) = 1 gives f(a) = f(0) & a\' | a, which can be 0 for a = 0 only', doc=True, verb='valid')
    V('bf_applied_stream', 'always (ex f:bf<sbf>[1->1] ((f(o1[t]:sbf) = 1) && (f(0) = 0)))',
      'the same with bf<sbf>[1->1] is accepted, a function chosen at each step', doc=True,
      proof='o1[t] = 1 and f = x1 at every step')

    # ------------------------------------------------------------ letters of a written value
    sec = 'letters other than x1, x2, ... of a written function value stay in the result'
    V('letter_stays', 'all f:bf<sbf>[1->1] ((f = {x1 & p}:sbf) -> (f({q}:sbf) = {q & p}:sbf))',
      'p is no argument: (x1 & p) at q is q & p', doc=True, verb='valid', section=sec)
    V('letter_stays_at_0', 'ex f:bf<sbf>[1->1] ((f = {x1 | p}:sbf) && (f(0) = 0))',
      'x1 | p at 0 is p, not 0', doc=False)
    V('letter_stays_at_0_true', 'ex f:bf<sbf>[1->1] ((f = {x1 | p}:sbf) && (f(0) = {p}:sbf))',
      'x1 | p at 0 is p', doc=True)
    V('letter_beyond_arity', 'all f:bf<sbf>[2->1] ((f = {x1 & x3}:sbf) -> (f(1,1) = {x3}:sbf))',
      'x3 is no argument of a binary function: it stays', doc=True, verb='valid')
    V('letter_beyond_arity_false', 'all f:bf<sbf>[2->1] ((f = {x1 & x3}:sbf) -> (f(1,1) = 1))',
      'x3 is not read as 1', doc=False, verb='valid')
    V('letter_not_simple', 'ex f:sbf[1] ((f = {x1 & p}:sbf) && (all x:sbf (f(x) = (x & {p}:sbf))))',
      'x1 & p has the coefficient p, which is not 0 or 1', doc=False)
    V('letter_and_points', "ex f:bf<sbf>[1->1] ((all x:sbf (f(x) = (x & {p}:sbf))) && (f = {x1 & p}:sbf))",
      'the value at every point and the written value agree', doc=True)
    V('letter_order_irrelevant', "all f:bf<sbf>[2->1] ((f = {p & x2 & x1'}:sbf) -> (f(0,1) = {p}:sbf))",
      'x2 and x1 by index, p kept', doc=True, verb='valid')

    # ------------------------------------------------------------ undeterminable algebra
    sec = 'an algebra that cannot be inferred is a user error, never a default'
    unknown = [
        ('base_unknown_point', 'sat ex f:bf[1->1] (f(0) = 1)', 'bf[1->1] applied only to 0 and compared with 1'),
        ('base_unknown_untyped', 'sat ex f (f(0) = f(1))', 'no type anywhere'),
        ('base_unknown_universal', 'sat ex f:bf[2->1] all x, y (f(x,y) = f(y,x))',
         'bf[2->1] with untyped arguments'),
        ('base_unknown_two', 'sat ex f:bf ex g:bf ((f(0) = g(1)) && (f(1) = g(0)))',
         'two functions, nothing typed'),
        ('base_unknown_valid', 'valid all f ((f(0) & f(1)) <= f(1))', 'valid, nothing typed'),
        ('base_unknown_complement', "sat ex f all x (f(x) = x')", 'arguments untyped'),
    ]
    first = True
    for slug, cmd, comment in unknown:
        c = R.refuse(G, 'error_' + slug, cmd, comment,
                     'an undeterminable type is a user error', check=cmd.split(' ', 1)[1],
                     regex='the algebra of the function . is not known')
        if first:
            c.extra['section'] = sec
            first = False

    # ------------------------------------------------------------ numeric order of bv
    sec = '<= and < on bv[m]: unsigned numbers, between functions at every argument'
    V('number_le_bv2', 'ex x:bv[2] ex y:bv[2] ((x = {1}:bv[2]) && (y = {2}:bv[2]) && (x <= y))',
      '1 <= 2 as numbers', doc=True, literal=True, section=sec)
    V('boolean_le_bv2', "ex x:bv[2] ex y:bv[2] ((x = {1}:bv[2]) && (y = {2}:bv[2]) && ((x & y') = 0))",
      '01 is not below 10 in the Boolean order', doc=False)
    V('function_le_constants_bv2',
      'ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] ((f = {1}:bv[2]) && (g = {2}:bv[2]) && (f <= g))',
      'constant functions 1 and 2: 1 <= 2 at every argument', doc=True, literal=True)
    V('function_boolean_le_constants_bv2',
      "ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] ((f = {1}:bv[2]) && (g = {2}:bv[2]) && ((f & g') = 0))",
      'the same functions are not ordered in the Boolean order', doc=False)
    V('function_le_is_pointwise_bv2',
      'all f:bf<bv[2]>[1->1], g:bf<bv[2]>[1->1] ((f <= g) <-> (all x:bv[2] (f(x) <= g(x))))',
      'f <= g iff f(x) <= g(x) at every argument', doc=True, verb='valid', literal=True)
    V('function_le_not_by_coefficients_bv2',
      'all f:bf<bv[2]>[1->1], g:bf<bv[2]>[1->1] (((f(0) <= g(0)) && (f(1) <= g(1))) -> (f <= g))',
      'numbers at 0 and 1 do not decide: f = {1} & x\', g = {2} & x\' differ at x = {2}',
      doc=False, verb='valid', literal=True)
    V('function_boolean_le_by_coefficients_bv2',
      "all f:bf<bv[2]>[1->1], g:bf<bv[2]>[1->1] ((((f(0) & g(0)') = 0) && ((f(1) & g(1)') = 0)) -> ((f & g') = 0))",
      'the Boolean order is decided by the minterm coefficients', doc=True, verb='valid')
    V('function_lt_pointwise_bv2', "ex g:bf<bv[2]>[1->1] ((all x:bv[2] (g(x) = x)) && (0 < g))",
      'f < g needs f(x) < g(x) at every x; the identity is 0 at 0', doc=False, literal=True)
    V('function_le_and_ne_bv2', "ex g:bf<bv[2]>[1->1] ((all x:bv[2] (g(x) = x)) && (0 <= g) && (0 != g))",
      '0 <= id and 0 != id', doc=True, literal=True)
    base = 'ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] ((f = 0) && (g(0) = 0) && (g(1) = 1) && %s)'
    V('strict_example_le_bv2', base % '(f <= g)',
      'f = 0, g = id: f <= g holds at every argument', doc=True, literal=True)
    V('strict_example_lt_bv2', base % '(f < g)',
      'f = 0, g = id: f < g is strict at EVERY argument, and g(0) = 0', doc=False, literal=True)
    V('strict_example_le_ne_bv2', base % '(f <= g) && (f != g)',
      'f = 0, g = id: "f <= g and f != g" holds, so it is not what f < g means', doc=True,
      literal=True)
    V('strict_example_valid_bv2',
      'all f:bf<bv[2]>[1->1], g:bf<bv[2]>[1->1] ((f < g) <-> (all x:bv[2] (f(x) < g(x))))',
      'f < g iff f(x) < g(x) at every argument', doc=True, verb='valid', literal=True)
    V('strict_not_le_and_ne_bv2',
      'all f:bf<bv[2]>[1->1], g:bf<bv[2]>[1->1] ((f < g) <-> ((f <= g) && (f != g)))',
      'the two readings of f < g differ', doc=False, verb='valid', literal=True)
    V('function_lt_pointwise_bv1', "ex g:bf<bv[1]>[1->1] ((all x:bv[1] (g(x) = x)) && (0 < g))",
      'also over bv[1]: the identity is 0 at 0', doc=False, literal=True)
    V('function_lt_constants_bv2', 'ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[1->1] (f < g)',
      'f = 0, g = {1}: 0 < 1 everywhere', doc=True, literal=True)
    V('function_ge_bv2', 'all f:bf<bv[2]>[1->1] (1 >= f)', 'the top is a number above every value',
      doc=True, verb='valid', literal=True)
    V('numeric_increasing_bv2',
      'ex f:bf<bv[2]>[1->1] ((all x:bv[2], y:bv[2] ((x <= y) -> (f(x) <= f(y)))) && (f(0) != f(1)))',
      'an increasing Boolean function of numbers: the identity', doc=True, literal=True)
    V('numeric_decreasing_bv2',
      'ex f:bf<bv[2]>[1->1] ((all x:bv[2], y:bv[2] ((x <= y) -> (f(y) <= f(x)))) && (f(0) != f(1)))',
      'a decreasing one: the complement (3 - x)', doc=True, literal=True)
    V('numeric_increasing_strict_bv2',
      'ex f:bf<bv[2]>[1->1] all x:bv[2], y:bv[2] ((x < y) -> (f(x) < f(y)))',
      'strictly increasing: the identity', doc=True, literal=True)
    V('numeric_below_identity_bv2',
      'ex f:bf<bv[2]>[1->1] all x:bv[2] ((f(x) <= x) && (f(x) != 0))', 'f(0) <= 0 forces f(0) = 0',
      doc=False, literal=True)
    V('numeric_above_identity_bv3', 'ex f:bf<bv[3]>[1->1] all x:bv[3] ((x <= f(x)) && (f(x) != 1))',
      'f(7) >= 7 forces f(7) = 7, the top', doc=False, literal=True)
    V('numeric_between_bv3', 'ex f:bf<bv[3]>[1->1] all x:bv[3] (((x & {3}:bv[3]) <= f(x)) && (f(x) <= (x | {4}:bv[3])))',
      'x & 3 <= f(x) <= x | 4 as numbers: f = id', doc=True, literal=True)
    # the design example over bv[2] with the order as Tau reads it
    for B in ('bv[2]',):
        V('above_pointwise_%s' % short(B),
          'all f:bf<%s>[2->1] ex g:bf<%s>[2->1] all x:%s, y:%s (f(x,y) <= g(x,y))' % (B, B, B, B),
          'all f ex g all x y f(x,y) <= g(x,y), unsigned order', doc=True, verb='valid', literal=True)
        V('above_elements_%s' % short(B), 'all f:bf<%s>[2->1] ex g:bf<%s>[2->1] (f <= g)' % (B, B),
          'all f ex g f <= g, unsigned order between functions', doc=True, verb='valid', literal=True)
    rng = seeded('numeric-random')
    n = {True: 0, False: 0}
    tries = 0
    while min(n.values()) < 4:
        tries += 1
        assert tries < 5000
        T = Terms(rng, ['x', 'f(x)', 'y', 'f(y)'], consts_of('bv[2]'), pconst=0.2)
        a = T.term(2, need=['f(x)'])
        b = T.term(1)
        op = rng.choice(['<=', '<', '>=', '>'])
        text = 'ex f:bf<bv[2]>[1->1] all x:bv[2] ex y:bv[2] (%s %s %s)' % (a, op, b)
        r = decide_literal(text)
        if n[r] >= 4:
            continue
        n[r] += 1
        V('numeric_random_%d%s' % (n[r], 't' if r else 'f'), text,
          'random, unsigned order of bv[2] under ex f all x ex y', literal=True)


def decide_literal(text):
    import tauparse as P
    return P.parse(P.annotate(text)).decide()
