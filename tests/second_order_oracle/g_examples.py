"""(c) The examples given in the design discussion of the feature, in several
algebras and spellings."""

G = 'examples'
ALL = ['bv[1]', 'bv[2]', 'bv[3]', 'sbf']


def short(B):
    return B.replace('[', '').replace(']', '')


def build(R):
    def V(slug, text, comment, doc=None, verb='sat', section=None, annotate=True, proof=None):
        if proof:
            c = R.verdict(G, slug, text, comment, verb=verb, expect=doc, how='proof: ' + proof)
        else:
            c = R.verdict(G, slug, text, comment, doc=doc, verb=verb, annotate=annotate)
        if section:
            c.extra['section'] = section
        return c

    # ex f. f(a) = 0 && f(1) = 1 holds iff a = 0
    sec = 'ex f. f(a) = 0 && f(1) = 1 holds iff a = 0 (a function is fixed by its minterm coefficients)'
    for B in ALL:
        V('point_zero_iff_%s' % short(B),
          'all a:%s ((ex f:bf<%s>[1->1] ((f(a) = 0) && (f(1) = 1))) <-> (a = 0))' % (B, B),
          'f(a) = 0 beside f(1) = 1 is solvable exactly when a = 0', doc=True, verb='valid',
          section=sec if B == ALL[0] else None)
    V('point_zero_at_0_bv2', 'ex f:bf<bv[2]>[1->1] ((f(0) = 0) && (f(1) = 1))',
      'a = 0: the identity', doc=True)
    V('point_zero_at_1_bv2', 'ex f:bf<bv[2]>[1->1] ((f({1}:bv[2]) = 0) && (f(1) = 1))',
      'a = {1}: f({1}) >= f(1) & {1} = {1}, not 0', doc=False)
    V('point_zero_at_p_sbf', 'ex f:bf<sbf>[1->1] ((f({p}:sbf) = 0) && (f(1) = 1))',
      'a = p: f(p) >= p & f(1) = p, not 0', doc=False)
    V('point_zero_two_args_bv2',
      'all a:bv[2], b:bv[2] ((ex f:bf<bv[2]>[2->1] ((f(a,b) = 0) && (f(1,1) = 1))) <-> ((a & b) = 0))',
      'two arguments: f(a,b) = 0 beside f(1,1) = 1 iff a & b = 0 (the exponent of (a,b) at (1,1))',
      doc=True, verb='valid')

    # all f ex g all x y f(x,y) <= g(x,y) is all f ex g f <= g
    sec = 'all f ex g all x y f(x,y) <= g(x,y) is first order: all f ex g f <= g'
    for B in ALL:
        b = short(B)
        # over bv[2] and bv[3] Tau reads <= and < as unsigned comparison; these
        # sentences have the same answer under that order and under the
        # Boolean one (1 is the top of both), so they are kept as written
        # with the answer by proof
        big = B in ('bv[2]', 'bv[3]')
        x = ':%s' % B if big else ''
        V('above_pointwise_%s' % b,
          'all f:bf<%s>[2->1] ex g:bf<%s>[2->1] all x%s, y%s (f(x,y) <= g(x,y))' % (B, B, x, x),
          'the example, pointwise', doc=True, verb='valid', section=sec if B == ALL[0] else None,
          proof='g = 1 is above every f at every point, in either order of bv' if big else None)
        V('above_as_elements_%s' % b, 'all f:bf<%s>[2->1] ex g:bf<%s>[2->1] (f <= g)' % (B, B),
          'the example, folded into elements of bf<B>[2->1]', doc=True, verb='valid',
          proof='g = 1, the top in either order' if big else None)
        V('above_strict_pointwise_%s' % b,
          'all f:bf<%s>[2->1] ex g:bf<%s>[2->1] all x%s, y%s (f(x,y) < g(x,y))' % (B, B, x, x),
          'strict at every point fails for f = 1', doc=False, verb='valid',
          proof='for f = 1 nothing is strictly above 1 in either order' if big else None)
        V('above_strict_elements_%s' % b, 'all f:bf<%s>[2->1] ex g:bf<%s>[2->1] (f < g)' % (B, B),
          'strictly above fails for f = 1', doc=False, verb='valid',
          proof='nothing is strictly above the top f = 1 in either order' if big else None)
        V('above_uniform_%s' % b,
          'ex g:bf<%s>[2->1] all f:bf<%s>[2->1] all x%s, y%s (f(x,y) <= g(x,y))' % (B, B, x, x),
          'one g above all f: g = 1', doc=True, proof='g = 1, the top in either order' if big else None)
    V('above_equivalence_bv2',
      '(all f:bf<bv[2]>[2->1] ex g:bf<bv[2]>[2->1] all x:bv[2], y:bv[2] (f(x,y) <= g(x,y))) <-> (all f:bf<bv[2]>[2->1] ex g:bf<bv[2]>[2->1] (f <= g))',
      'the two readings agree', doc=True, verb='valid',
      proof='both sides hold with g = 1, the top in either order of bv')
    V('above_inferred_types_bv2',
      'all f ex g all x:bv[2], y:bv[2] (f(x,y) <= g(x,y))',
      'the example with the types of f and g inferred from the arguments', doc=True, verb='valid',
      proof='g = 1, the top in either order of bv')
    V('above_written_arity_bv2',
      'all f:bf[2->1] ex g:bf[2->1] all x:bv[2], y:bv[2] (f(x,y) <= g(x,y))',
      'the example with bf[2->1], the algebra inferred', doc=True, verb='valid',
      proof='g = 1, the top in either order of bv')
    V('above_inferred_types_bv1',
      'all f ex g all x:bv[1], y:bv[1] (f(x,y) <= g(x,y))',
      'the example with the types of f and g inferred, over bv[1]', doc=True, verb='valid',
      annotate=False)
    for B in ('bv[2]', 'bv[3]'):
        V('above_boolean_order_%s' % short(B),
          "all f:bf<%s>[1->1] ex g:bf<%s>[1->1] all x ((f(x) & g(x)') = 0)" % (B, B),
          'the example in the Boolean order of %s written out (f(x) & g(x)\' = 0)' % B, doc=True,
          verb='valid')
        V('above_boolean_order_strict_%s' % short(B),
          "all f:bf<%s>[1->1] ex g:bf<%s>[1->1] all x (((f(x) & g(x)') = 0) && (f(x) != g(x)))" % (B, B),
          'strictly above at every point, in the Boolean order: fails for f = 1', doc=False,
          verb='valid')
    V('above_written_base_sbf',
      'all f:bf<sbf> ex g:bf<sbf> all x, y (f(x,y) <= g(x,y))',
      'the example with bf<sbf>, the arity inferred', doc=True, verb='valid', annotate=False)
    V('above_complement_bv3',
      'all f:bf<bv[3]>[2->1] ex g:bf<bv[3]>[2->1] all x:bv[3], y:bv[3] (((f(x,y) & g(x,y)) = 0) && ((f(x,y) | g(x,y)) = 1))',
      'pointwise complement: folds to f & g = 0, f | g = 1', doc=True, verb='valid',
      proof="g = f', the pointwise complement, is a Boolean function")

    # first order quantifiers turn into functional ones
    sec = 'first order quantifiers turn into functional ones: ex x. f(x) = 0 iff fall x f(x) = 0'
    for B in ALL:
        b = short(B)
        V('ex_is_fall_%s' % b,
          'all f:bf<%s>[1->1] ((ex x (f(x) = 0)) <-> ((fall x f(x)) = 0))' % B,
          'ex x. f(x) = 0 iff the meet of f over x is 0', doc=True, verb='valid',
          section=sec if B == ALL[0] else None)
        V('all_is_fex_%s' % b,
          'all f:bf<%s>[1->1] ((all x (f(x) = 0)) <-> ((fex x f(x)) = 0))' % B,
          'all x. f(x) = 0 iff the join of f over x is 0', doc=True, verb='valid')
        V('ex_is_fall_two_args_%s' % b,
          'all f:bf<%s>[2->1] ((ex x, y (f(x,y) = 0)) <-> ((fall x (fall y f(x,y))) = 0))' % B,
          'two variables: ex x, y. f(x,y) = 0 iff fall x fall y f(x,y) = 0', doc=True, verb='valid')
    V('ex_is_not_fex_bv2',
      'all f:bf<bv[2]>[1->1] ((ex x (f(x) = 0)) <-> ((fex x f(x)) = 0))',
      'the wrong functional quantifier: f = id has a zero, its join is 1', doc=False, verb='valid')

    # the cases named as easy in the discussion
    sec = 'cases named as easy: 2-colouring, monotone (Ackermann), 2-CNF, adjoint'
    V('two_colouring_sbf',
      'ex f:bf<sbf>[1->1] ex g:bf<sbf>[1->1] (((f(0) = 0) || (g(0) = 0)) && ((f(0) = {p}:sbf) || (g(0) = {p}:sbf)) && ((f(0) = {q}:sbf) || (g(0) = {q}:sbf)))',
      '2-colouring: three values at one point need three colours, two functions fail', doc=False,
      section=sec)
    V('two_colouring_sbf_true',
      'ex f:bf<sbf>[1->1] ex g:bf<sbf>[1->1] (((f(0) = 0) || (g(0) = 0)) && ((f(1) = {p}:sbf) || (g(1) = {p}:sbf)) && ((f(0) = {q}:sbf) || (g(0) = {q}:sbf)))',
      '2-colouring: the conflict graph is one edge', doc=True)
    for B in ('bv[2]', 'sbf'):
        c = '{1}:bv[2]' if B == 'bv[2]' else '{p}:sbf'
        V('ackermann_%s' % short(B),
          'ex f:bf<%s>[1->1] ((all x ((x & %s) <= f(x))) && (f(1) <= %s))' % (B, c, c),
          'monotone (Ackermann): f(1) only bounded above, take the least f(x) = x & c', doc=True)
        V('ackermann_false_%s' % short(B),
          "ex f:bf<%s>[1->1] ((all x ((x & %s) <= f(x))) && (f(1) <= (%s)'))" % (B, c, c),
          'monotone (Ackermann): the least f has f(1) = c, not below c\'', doc=False)
        V('two_cnf_%s' % short(B),
          'ex f:bf<%s>[1->1] all x, y (((x & y) = 0) -> ((f(x) & f(y)) = 0))' % B,
          '2-CNF: f of disjoint arguments disjoint; f = 0 (also f = id)', doc=True)
        V('two_cnf_false_%s' % short(B),
          'ex f:bf<%s>[1->1] ((f(0) != 0) && (all x, y (((x & y) = 0) -> ((f(x) & f(y)) = 0))))' % B,
          '2-CNF: x = y = 0 makes f(0) & f(0) = 0', doc=False)
        V('adjoint_%s' % short(B),
          'ex f:bf<%s>[1->1] all x ((f(x & %s) = (x & %s)) && (f(x | %s) = (x | %s)))' % (B, c, c, c, c),
          'adjoint: f composed with x & c and x | c; f = id', doc=True)
        V('adjoint_false_%s' % short(B),
          "ex f:bf<%s>[1->1] all x ((f(x & %s) = x) && (f(x | %s) = x'))" % (B, c, c),
          'adjoint: at x = c both maps give c, and x != x\'', doc=False)

    # letters x1, x2, ... of a written value are its arguments, by index
    sec = 'the letters x1, x2, ... of a written value are its arguments, by index'
    V('letters_by_index',
      "all f:bf<sbf>[2->1] ((f = {x1 & x2'}:sbf) -> (all x, y (f(x,y) = (x & y'))))",
      'x1 is the first argument, x2 the second', doc=True, verb='valid', section=sec)
    V('letters_not_by_appearance',
      "all f:bf<sbf>[2->1] ((f = {x2 & x1'}:sbf) -> (f(1,0) = 0))",
      'x2 written first is still the second argument: at (1,0) x2 & x1\' is 0', doc=True,
      verb='valid')
    V('letters_not_by_appearance_false',
      "all f:bf<sbf>[2->1] ((f = {x2 & x1'}:sbf) -> (f(1,0) = 1))",
      'reading the letters in order of appearance would give 1 here', doc=False, verb='valid')
    V('letters_third_place',
      'all f:bf<sbf>[3->1] ((f = {x3}:sbf) -> ((f(0,0,1) = 1) && (f(1,1,0) = 0)))',
      'x3 is the third argument even when x2 is not written', doc=True, verb='valid')
    V('letters_sbf2',
      "all f:sbf[2] all x:sbf, y:sbf ((f = {x1 | x2'}:sbf) -> (f(x,y) = (x | y')))",
      'sbf[2]: the same by index', doc=True, verb='valid')
    V('letters_exist',
      "ex f:bf<sbf>[2->1] ((f = {x1 ^ x2}:sbf) && (f(1,1) = 0) && (f(1,0) = 1))",
      'a written value as the witness of ex', doc=True)
    V('letters_wrong_value',
      "ex f:bf<sbf>[2->1] ((f = {x1 ^ x2}:sbf) && (f(1,1) = 1))",
      'x1 ^ x2 is 0 at (1,1)', doc=False)
