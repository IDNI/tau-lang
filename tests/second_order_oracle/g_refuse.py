"""(i) Refusals: a free variable in sat or valid (function variables
included) is refused; input outside what is supported gets a clear message,
never a verdict."""

G = 'refuse'


def build(R):
    def F(slug, cmd, comment, why, check=None, section=None):
        c = R.refuse(G, slug, cmd, comment, why, check=check)
        if section:
            c.extra['section'] = section
        return c

    sec = 'free variables in sat and valid (function variables included)'
    why = 'free variables are not allowed in sat/valid'
    frees = [
        ('free_point_sat', 'sat ex f:bf[1]<bv[2]> ((f(a) = 0) && (f(1) = 1))',
         'the design example with a left free'),
        ('free_point_valid', 'valid all f:bf[1]<sbf> (f(a) <= f(1))', 'a free under all f'),
        ('free_point_atomless_sat', 'sat ex f:bf[1]<sbf> (f(a) = a)', 'a free over sbf'),
        ('free_bound_value', 'sat ex f:bf[1]<bv[2]> all x:bv[2] (f(x) = (x & y))', 'y free beside a universal'),
        ('free_in_fex', 'sat ex f:bf[1]<bv[2]> ((fex x:bv[2] (f(x) & y)) = 0)', 'y free inside fex'),
        ('free_in_nested', 'sat all g:bf[1]<bv[1]> ex h:bf[1]<bf[1]<bv[1]>> (h(g) = k)',
         'k free in an atom of functions'),
        ('free_function_applied', 'sat ex x:bv[2] (f(x) = x)', 'f applied but bound nowhere'),
        ('free_function_valid', "valid all x:sbf (g(x) <= x')", 'g applied but bound nowhere'),
        ('free_function_inside', 'sat ex f:bf[1]<bv[2]> all x:bv[2] (f(x) = g(x))',
         'f bound, g free'),
        ('free_function_element', 'sat ex f:bf[1]<bv[2]> ((f = h) && (f(0) = 1))',
         'h free, compared with a function'),
        ('free_two', 'sat ex f:bf[2]<bv[2]> (f(a, b) = 1)', 'a and b free'),
    ]
    first = True
    for slug, cmd, comment in frees:
        c = F(slug, cmd, comment, why, check=cmd.split(' ', 1)[1], section=sec if first else None)
        if slug in ('free_point_sat', 'free_point_valid', 'free_point_atomless_sat', 'free_bound_value',
                    'free_in_fex', 'free_two'):  # a free element; the others are free functions
            c.extra['regex'] = 'is a free variable|are free variables'
        first = False

    sec = 'not supported: a clear message, no verdict'
    unsupported = [
        ('function_over_time', 'sat ex f:bf[1]<sbf> always (f(o1[t]) = 0)',
         'one function for all time steps: a function quantifier over a temporal operator'),
        ('function_over_time_sometimes', 'sat ex f:bf[1]<bv[2]> sometimes (f(i1[t]) = i1[t])',
         'one function for all time steps, under sometimes'),
        ('function_over_time_realizable', 'realizable ex f:bf[1]<bv[2]> always (o1[t] = f(i1[t]))',
         'a function fixed before the run, chosen once: who chooses the table is not settled'),
        ('stream_of_functions', 'i1:bf[2]<bv[2]> := in console. sat ex x:bv[2] (x = 0)',
         'a stream whose values are functions'),
        ('function_to_definition', 'p(g) := g(0) = 1. sat ex f:bf[1]<bv[2]> p(f)',
         'a function given to a definition'),
    ]
    first = True
    for slug, cmd, comment in unsupported:
        F(slug, cmd, comment, 'not supported in this version: refused with a message',
          section=sec if first else None)
        first = False
