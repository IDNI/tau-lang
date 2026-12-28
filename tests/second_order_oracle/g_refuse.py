"""(i) Refusals: a free variable in sat or valid (function variables
included) is refused; input outside what is supported gets a clear message,
never a verdict. Beside them stand functions chosen for all time steps, which
the oracle does not read."""

G = 'refuse'


def build(R):
    def F(slug, cmd, comment, why, regex, check=None, section=None):
        c = R.refuse(G, slug, cmd, comment, why, regex, check=check)
        if section:
            c.extra['section'] = section
        return c

    sec = 'free variables in sat and valid (function variables included)'
    why = 'free variables are not allowed in sat/valid'
    element = 'is a free variable|are free variables'  # the others are free functions
    frees = [
        ('free_point_sat', 'sat ex f:bf<bv[2]>[1->1] ((f(a) = 0) && (f(1) = 1))',
         'the design example with a left free',
         element),
        ('free_point_valid', 'valid all f:bf<sbf>[1->1] (f(a) <= f(1))', 'a free under all f',
         element),
        ('free_point_atomless_sat', 'sat ex f:bf<sbf>[1->1] (f(a) = a)', 'a free over sbf',
         element),
        ('free_bound_value', 'sat ex f:bf<bv[2]>[1->1] all x:bv[2] (f(x) = (x & y))', 'y free beside a universal',
         element),
        ('free_in_fex', 'sat ex f:bf<bv[2]>[1->1] ((fex x:bv[2] (f(x) & y)) = 0)', 'y free inside fex',
         element),
        ('free_in_nested', 'sat all g:bf<bv[1]>[1->1] ex h:bf<bf<bv[1]>[1->1]>[1->1] (h(g) = k)',
         'k free in an atom of functions',
         'is compared with a function but is not bound by ex or all'),
        ('free_function_applied', 'sat ex x:bv[2] (f(x) = x)', 'f applied but bound nowhere',
         'unresolved function or predicate symbol'),
        ('free_function_valid', "valid all x:sbf (g(x) <= x')", 'g applied but bound nowhere',
         'unresolved function or predicate symbol'),
        ('free_function_inside', 'sat ex f:bf<bv[2]>[1->1] all x:bv[2] (f(x) = g(x))',
         'f bound, g free',
         'unresolved function or predicate symbol'),
        ('free_function_element', 'sat ex f:bf<bv[2]>[1->1] ((f = h) && (f(0) = 1))',
         'h free, compared with a function',
         'is compared with a function but is not bound by ex or all'),
        ('free_two', 'sat ex f:bf<bv[2]>[2->1] (f(a, b) = 1)', 'a and b free',
         element),
    ]
    first = True
    for slug, cmd, comment, regex in frees:
        F(slug, cmd, comment, why, regex, check=cmd.split(' ', 1)[1], section=sec if first else None)
        first = False

    sec = 'one function for all time steps'
    decided = [
        ('function_over_time', 'ex f:bf<sbf>[1->1] always (f(o1[t]) = 0)', True, 'One function with a zero at every step'),
        ('function_over_time_with_both_values',
         'ex f:bf<sbf>[1->1] always (f(o1[t]) = 0 && f(0) = 1 && f(1) = 1)', False,
         'Incompatible endpoint requirements'),
        ('function_over_time_sometimes',
         'ex f:bf<bv[2]>[1->1] sometimes (f(i1[t]) = i1[t])', True, 'An eventual fixed point'),
        ('function_over_time_against_an_input',
         'ex f:bf<bv[2]>[1->1] always (f(i1[t]) = i1[t] && f(0) != 0)', False,
         'No single function meets the constraint for all inputs'),
        ('function_over_time_realizable',
         'ex f:bf<bv[2]>[1->1] always (o1[t] = f(i1[t]))', True, 'One function determines every output'),
    ]
    for slug, text, expect, comment in decided:
        c = R.verdict(G, slug, text, comment, expect=expect, how='specification',
                      verb='realizable' if slug.endswith('realizable') else 'sat')
        c.extra['section'] = sec

    sec = 'not supported: a clear message, no verdict'
    unsupported = [
        ('stream_of_functions', 'i1:bf<bv[2]>[2->1] := in console.',
         'a stream whose values are functions',
         'the type bf<bv.2.>.2->1. is for the functions of ex and all'),
        ('function_to_definition', 'p(g) := g(0) = 1. sat ex f:bf<bv[2]>[1->1] p(f)',
         'a function given to a definition whose head types no function',
         'the function f stands where an element does'),
    ]
    first = True
    for slug, cmd, comment, regex in unsupported:
        F(slug, cmd, comment, 'not supported in this version: refused with a message', regex,
          section=sec if first else None)
        first = False
