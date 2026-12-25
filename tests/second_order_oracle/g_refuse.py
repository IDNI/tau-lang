"""(i) Refusals: a free variable in sat or valid (function variables
included) is refused; input outside what is supported gets a clear message,
never a verdict."""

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

    sec = 'not supported: a clear message, no verdict'
    unsupported = [
        ('function_over_time', 'sat ex f:bf<sbf>[1->1] always (f(o1[t]) = 0)',
         'one function for all time steps: a function quantifier over a temporal operator',
         'one function for all time steps is not supported yet'),
        ('function_over_time_sometimes', 'sat ex f:bf<bv[2]>[1->1] sometimes (f(i1[t]) = i1[t])',
         'one function for all time steps, under sometimes',
         'one function for all time steps is not supported yet'),
        ('function_over_time_realizable', 'realizable ex f:bf<bv[2]>[1->1] always (o1[t] = f(i1[t]))',
         'a function fixed before the run, chosen once: who chooses the table is not settled',
         'one function for all time steps is not supported yet'),
        ('stream_of_functions', 'i1:bf<bv[2]>[2->1] := in console.',
         'a stream whose values are functions',
         'the type bf<bv.2.>.2->1. is for the functions of ex and all'),
        ('function_to_definition', 'p(g) := g(0) = 1. sat ex f:bf<bv[2]>[1->1] p(f)',
         'a function given to a definition',
         'the function f stands where an element does'),
    ]
    first = True
    for slug, cmd, comment, regex in unsupported:
        F(slug, cmd, comment, 'not supported in this version: refused with a message', regex,
          section=sec if first else None)
        first = False
