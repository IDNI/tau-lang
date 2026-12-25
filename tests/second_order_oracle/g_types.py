"""(e) Nested function types (bf<bf<B>>), arity and base inference, and the
type errors: two argument counts, a written arity that the applications
contradict, an element compared with a function, one function in two
algebras."""

from common import Terms, consts_of, decide, seeded

G = 'types'


def build(R):
    def V(slug, text, comment, doc=None, verb='sat', section=None, annotate=True, timeout=60):
        c = R.verdict(G, slug, text, comment, doc=doc, verb=verb, annotate=annotate,
                      timeout=timeout)
        if section:
            c.extra['section'] = section
        return c

    # ------------------------------------------------------------ nesting
    sec = 'functions of functions: bf<bf<B>[m->1]>[n->1] is the power algebra of a power algebra'
    V('nested_complement_bv1', "ex h:bf<bf<bv[1]>[1->1]>[1->1] all g:bf<bv[1]>[1->1] (h(g) = g')",
      'h = the complement function of bf<bv[1]>[1->1]', doc=True, section=sec)
    V('nested_identity_atomless', 'ex h:bf<bf<sbf>[1->1]>[1->1] all g:bf<sbf>[1->1] (h(g) = g)',
      'h = the identity', doc=True)
    V('nested_complement_atomless', "ex h:bf<bf<sbf>[1->1]>[1->1] all g:bf<sbf>[1->1] (h(g) = g')",
      'h = the complement', doc=True)
    V('nested_meet_constant_bv2',
      'ex h:bf<bf<bv[2]>[1->1]>[1->1] all g:bf<bv[2]>[1->1] (h(g) = (g & {1}:bv[2]))',
      'h(g) = g & {1}: a constant of bv[2] is a constant function, and a coefficient of h', doc=True)
    V('nested_zero_iff_bv1',
      'ex h:bf<bf<bv[1]>[1->1]>[1->1] all g:bf<bv[1]>[1->1] ((h(g) = 0) <-> (g = 0))',
      'h(g) = 0 iff g = 0 forces h = id', doc=True)
    V('nested_not_constant_bv1',
      'ex h:bf<bf<bv[1]>[1->1]>[1->1] all g:bf<bv[1]>[1->1] ((h(g) = h(0)) && (h(1) != h(0)))',
      'h constant on all g yet h(1) != h(0)', doc=False)
    V('nested_atomless_point',
      'all g:bf<sbf>[1->1] ex h:bf<bf<sbf>[1->1]>[1->1] ((h(g) = 0) && (h(1) = 1))',
      'h(1) = 1 makes h(g) >= g, so h(g) = 0 needs g = 0', doc=False, verb='valid')
    V('nested_two_args_bv1',
      'ex h:bf<bf<bv[1]>[1->1]>[2->1] all g:bf<bv[1]>[1->1], k:bf<bv[1]>[1->1] (h(g,k) = (g & k\'))',
      'h(g,k) = g & k\' with h binary over bf<bv[1]>[1->1]', doc=True)
    V('nested_inner_binary_bv1',
      "ex h:bf<bf<bv[1]>[2->1]>[1->1] all g:bf<bv[1]>[2->1] (h(g) = g')",
      'the inner type bf<bv[1]>[2->1] (16 elements)', doc=True)
    V('nested_three_levels_bv1',
      "ex k:bf<bf<bf<bv[1]>[1->1]>[1->1]>[1->1] all h:bf<bf<bv[1]>[1->1]>[1->1] (k(h) = h')",
      'three levels: bf<bf<bf<bv[1]>[1->1]>[1->1]>[1->1]', doc=True)
    V('nested_three_levels_false_bv1',
      "ex k:bf<bf<bf<bv[1]>[1->1]>[1->1]>[1->1] all h:bf<bf<bv[1]>[1->1]>[1->1] ((k(h) = h) && (k(0) = 1))",
      'k = id contradicts k(0) = 1', doc=False)
    # a function used as an argument of another and applied itself
    V('nested_and_applied_bv2',
      "all g:bf<bv[2]>[1->1] ex h:bf<bf<bv[2]>[1->1]>[1->1] all x:bv[2] ((h(g) = g') && ((g(x) & g(x)') = 0))",
      'g applied at x and given to h: two algebras, each atom in one', doc=True, verb='valid')
    V('nested_and_applied_link_bv1',
      "ex h:bf<bf<bv[1]>[1->1]>[1->1] all g:bf<bv[1]>[1->1] all x:bv[1] ((h(g) = g) && (g(x) != g(x)'))",
      'g(x) != g(x)\' holds over bv[1] for every value', doc=True)
    # random sentences with nested types
    rng = seeded('nested-random')
    n = {True: 0, False: 0}
    tries = 0
    while min(n.values()) < 5:
        tries += 1
        assert tries < 5000
        T = Terms(rng, ['h(g)', 'g', "h(g')", 'h(0)', 'h(1)'], ['{1}:bv[1]'], pconst=0.05)
        t1 = T.term(2, need=['h(g)'])
        t2 = T.term(2, need=['g'])
        q1 = rng.choice(['ex', 'all'])
        q2 = rng.choice(['ex', 'all'])
        rel = rng.choice(['=', '<=', '!='])
        text = '%s h:bf<bf<bv[1]>[1->1]>[1->1] %s g:bf<bv[1]>[1->1] (%s %s %s)' % (q1, q2, t1, rel, t2)
        r = decide(text)
        if n[r] >= 5:
            continue
        n[r] += 1
        V('nested_random_%d%s' % (n[r], 't' if r else 'f'), text,
          'random sentence over bf<bf<bv[1]>[1->1]>[1->1] and bf<bv[1]>[1->1]')
    n = {True: 0, False: 0}
    tries = 0
    while min(n.values()) < 3:
        tries += 1
        assert tries < 5000
        T = Terms(rng, ['h(g)', 'g', 'h(k)', 'k'], [], pconst=0)
        t1 = T.term(2, need=['h(g)'])
        t2 = T.term(2, need=['h(k)'])
        text = 'ex h:bf<bf<sbf>[1->1]>[1->1] all g:bf<sbf>[1->1], k:bf<sbf>[1->1] ((%s = 0) || (%s != 0))' % (t1, t2)
        r = decide(text)
        if n[r] >= 3:
            continue
        n[r] += 1
        V('nested_random_atomless_%d%s' % (n[r], 't' if r else 'f'), text,
          'random sentence over bf<bf<sbf>[1->1]>[1->1]')

    # ------------------------------------------------------------ inference
    sec = 'arity and algebra inferred from the use'
    cases = [
        ('arity_from_use', "ex f:bf<bv[2]> all x:bv[2] (f(x) = x')", True,
         'bf<bv[2]>: the arity 1 is read from f(x)'),
        ('arity_two_from_use', "ex f:bf<bv[2]> all x:bv[2], y:bv[2] (f(x,y) = (x & y'))", True,
         'bf<bv[2]>: the arity 2 is read from f(x,y)'),
        ('base_from_use', 'ex f:bf[1->1] all x:bv[2] (f(x) = (x & {1}:bv[2]))', True,
         'bf[1->1]: the algebra bv[2] is read from the arguments'),
        ('both_from_use', "ex f:bf all x:bv[2] (f(x) = x')", True,
         'bf: arity and algebra read from the use'),
        ('untyped_function', "ex f all x:bv[2] (f(x) = x')", True,
         'no annotation: f is a function because it is applied'),
        ('untyped_function_xor', 'ex f all x:bv[2] (f(x) = (x ^ {1}:bv[2]))', True,
         'no annotation; x ^ {1} is a Boolean function of x'),
        ('untyped_function_false', 'ex f all x:bv[2] ((f(x) = x) && (f(0) = 1))', False,
         'no annotation; f = id contradicts f(0) = 1'),
        ('base_from_constant', 'ex f (f({1}:bv[2]) = {2}:bv[2])', True,
         'the algebra of f is read from the constants'),
        ('base_from_other_atom', "ex f ((f(0) = 1) && (all x:bv[2] (f(x) != x)))", True,
         'the atom f(0) = 1 gets its algebra through f, from the other atom; f = complement'),
        ('element_typed_by_function', "ex f:bf<bv[2]>[1->1] all x (f(x) = x')", True,
         'x is typed by the function it is an argument of'),
        ('element_typed_by_function_atomless', "ex f:bf<sbf>[1->1] all x, y ((f(x) & f(y)) = (f(x & y)))", True,
         'x, y typed by f; f = id (also f = 0, 1)'),
        ('atomless_from_constant', 'ex f all x:sbf (f(x) = (x & {p}:sbf))', True,
         'the algebra sbf read from the argument'),
        ('arity_used_as_element', 'ex f:bf<bv[2]> ((f != 0) && (f(1) = 0) && (f(0) = 0))', False,
         'f compared as an element and applied: its arity 1 comes from the applications'),
        ('arity_used_as_element_true', 'ex f:bf<bv[2]> ((f != 0) && (f(1) = 0) && (f({1}:bv[2]) = 0))', True,
         'f != 0 with f(1) = f({1}) = 0: f(0) = {2}'),
        ('nested_arity_from_use', 'ex h:bf<bf<bv[1]>[1->1]> all g:bf<bv[1]>[1->1] (h(g) = g)', True,
         'bf<bf<bv[1]>[1->1]>: the outer arity read from h(g)'),
        ('two_functions_inferred', 'ex f ex g all x:bv[2], y:bv[2] ((f(x) & g(y)) = (x & y))', True,
         'f and g both inferred; f = g = id'),
        ('sbf_arity_written', "ex f:sbf[2] all x:sbf, y:sbf (f(x,y) = (x | y))", True,
         'sbf[2] applied to two arguments of sbf'),
    ]
    first = True
    for slug, text, d, comment in cases:
        V('infer_' + slug, text, comment, doc=d, annotate=False, section=sec if first else None)
        first = False
    V('infer_valid_form', "all f all x:bv[2] (f(x) <= (f(0) | f(1)))",
      'valid, f inferred: every value lies below the join of the minterm coefficients', doc=True,
      verb='valid', annotate=False)
    V('infer_valid_form_false', "all f all x:bv[2] ((f(0) & f(1)) = f(x))",
      'valid, f inferred: the meet of the coefficients is not every value', doc=False,
      verb='valid', annotate=False)

    # ------------------------------------------------------------ type errors
    sec = 'type errors: refused with a message, never a verdict'
    errs = [
        ('two_arities', 'sat ex f:bf<bv[2]> all x, y ((f(x) = 0) && (f(x,y) = 0))',
         'f is applied to one and to two arguments',
         'f is applied to 2 and to 1 arguments'),
        ('two_arities_untyped', 'sat ex f all x:bv[2], y:bv[2] ((f(x) = x) || (f(x,y) = y))',
         'no annotation: f is applied to one and to two arguments',
         'f is applied to 2 and to 1 arguments'),
        ('two_arities_valid', 'valid all f:bf<sbf> all x ((f(x) <= f(x,x)))',
         'valid: f(x) and f(x,x)',
         'f is applied to 2 and to 1 arguments'),
        ('two_arities_nested', 'sat ex f:bf<bv[1]> all x ((f(f(x)) = x) && (f(x,x) = 0))',
         'f(f(x)) and f(x,x)',
         'f is applied to 2 and to 1 arguments'),
        ('written_arity_contradicted', 'sat ex f:bf<bv[2]>[2->1] all x (f(x) = x)',
         'bf[2->1] applied to one argument',
         'f takes 2 argument.s., but is applied to 1'),
        ('written_arity_contradicted_more', 'sat ex f:bf<bv[2]>[1->1] all x, y (f(x,y) = x)',
         'bf[1->1] applied to two arguments',
         'f takes 1 argument.s., but is applied to 2'),
        ('sbf_arity_contradicted', 'sat ex f:sbf[2] all x:sbf (f(x) = x)',
         'sbf[2] applied to one argument',
         'f takes 2 argument.s., but is applied to 1'),
        ('arity_unknown', 'sat ex f:bf<bv[2]> (f = 0)', 'f is never applied and bf has no arity',
         'the number of arguments of f is not known'),
        ('arity_unknown_bare', "sat ex f:bf ((f != 0) && (f' != 0))", 'bf with no arity and no algebra, never applied',
         'the number of arguments of f is not known'),
        ('element_and_function', 'sat ex f:bf<bv[2]>[1->1] ex x:bv[2] (f = x)',
         'an element of bv[2] compared with a function',
         'x is an element, compared with a function'),
        ('element_and_function_order', 'sat ex f:bf<bv[2]>[1->1] ex x:bv[2] (x <= f)',
         'an element of bv[2] below a function',
         'x is an element, compared with a function'),
        ('function_in_two_algebras', 'sat ex f all x:bv[2], y:bv[1] ((f(x) = x) && (f(y) = y))',
         'one function applied in bv[2] and in bv[1]',
         'Incompatible type information in'),
        ('arguments_of_two_algebras', 'sat ex f:bf<bv[2]>[2->1] all x:bv[2], y:bv[1] (f(x,y) = x)',
         'one application with arguments of bv[2] and bv[1]',
         'Incompatible type information in'),
        ('wrong_algebra', 'sat ex f:bf<bv[2]>[1->1] all x:bv[1] (f(x) = x)',
         'f over bv[2] applied to an element of bv[1]',
         'Incompatible type information in'),
        ('element_applied', 'sat ex x:bv[2] (x(0) = 0)', 'an element of bv[2] is no function',
         'x is an element here of type bv.2., but it is applied to arguments'),
        ('nested_wrong_inner', 'sat ex h:bf<bf<bv[1]>[1->1]>[1->1] all g:bf<bv[2]>[1->1] (h(g) = g)',
         'h over bf<bv[1]>[1->1] applied to a function over bv[2]',
         'Incompatible type information in'),
        ('two_functions_compared_across', 'sat ex f:bf<bv[2]>[1->1] ex g:bf<bv[2]>[2->1] (f = g)',
         'functions of arities 1 and 2 compared',
         'functions of different types, bf.1->1. and bf.2->1.'),
    ]
    first = True
    for slug, cmd, comment, regex in errs:
        c = R.refuse(G, 'error_' + slug, cmd, comment,
                     'the meaning is a type error (one type and one arity per function variable, no mixed types)',
                     regex, check=cmd.split(' ', 1)[1])
        if first:
            c.extra['section'] = sec
            first = False
