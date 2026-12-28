"""(m) A quantified element in an argument of a function that nobody defined.

A name with the type of a function is a Boolean function of its arguments, given by
its values at 0 and 1: g(t) = g(1) t | g(0) t'. So `ex b g(b) = a` says of a that it
lies between the meet and the join of g(0) and g(1). A shape below is the question
(left) and what it says without the element (right), both written with G, which
writes a call; the oracle decides `all g, h all a, c (left <-> right)`, with g and
h bound as functions, and Tau is asked `n (left) <-> (right)` with both free."""

G = 'calls'


def shapes(g, h):
    """slug, comment, question, answer, an answer that is wrong"""
    eq = lambda x, y, a='a': "((%s & %s' & %s') | (%s' & %s & %s)) = 0" % (a, x, y, a, x, y)
    ga = eq(g('0'), g('1'))
    return [
        ('value', 'some value of g is a', 'ex b %s = a' % g('b'), ga,
         "((a & %s') | (a' & %s)) = 0" % (g('0'), g('0'))),
        ('all_zero', 'g is 0 everywhere', 'all b %s = 0' % g('b'),
         '(%s | %s) = 0' % (g('0'), g('1')), '(%s & %s) = 0' % (g('0'), g('1'))),
        ('not_zero', 'g is not 0 somewhere', 'ex b %s != 0' % g('b'),
         '(%s | %s) != 0' % (g('0'), g('1')), '(%s & %s) != 0' % (g('0'), g('1'))),
        ('two_arguments', 'one argument quantified, one free, and b beside the call',
         'ex b (%s = 0 && b != 0)' % g('b, c'),
         "(%s & %s) = 0 && %s' != 0" % (g('0, c'), g('1, c'), g('1, c')),
         '(%s & %s) = 0' % (g('0, c'), g('1, c'))),
        ('both_arguments', 'two quantified elements in two arguments',
         'all b ex d %s = a' % g('b, d'),
         '(((%s ^ a) & (%s ^ a)) | ((%s ^ a) & (%s ^ a))) = 0' % (
             g('0, 0'), g('0, 1'), g('1, 0'), g('1, 1')),
         '(((%s ^ a) & (%s ^ a)) | ((%s ^ a) & (%s ^ a))) = 0' % (
             g('0, 0'), g('1, 0'), g('0, 1'), g('1, 1'))),
        ('join', 'the argument is a join with a free element', 'ex b %s = a' % g('b | c'),
         eq(g('c'), g('1')), ga),
        ('meet', 'the argument is a meet with a free element', 'all b %s = 0' % g('b & c'),
         '(%s | %s) = 0' % (g('0'), g('c')), '%s = 0' % g('c')),
        ('two_functions', 'one element in the calls of two functions',
         'ex b (%s = a && %s = 0)' % (g('b'), h('b')),
         '(((%s ^ a) | %s) & ((%s ^ a) | %s)) = 0' % (g('0'), h('0'), g('1'), h('1')),
         ga + ' && (%s & %s) = 0' % (h('0'), h('1'))),
        ('value_at_zero', 'g takes its value at 0', 'ex b %s = %s' % (g('b'), g('0')), 'T',
         '%s = %s' % (g('1'), g('0'))),
        ('nested', 'a call in the argument of a call', 'ex b %s = a' % g(g('b')),
         eq(g(g('0')), g(g('1'))), eq(g('0'), g(g('0')))),
        ('nested_two', 'a call in the argument of another function',
         'all b %s = 0' % h('%s | c' % g('b')),
         '(%s | %s) = 0' % (h('%s | c' % g('0')), h('%s | c' % g('1'))),
         '(%s | %s) = 0' % (h('c'), h('1'))),
        ('beside_itself', 'the element on both sides', 'ex b %s = (b & c)' % g('b'),
         '((%s ^ c) & %s) = 0' % (g('1'), g('0')), '%s = 0' % g('0')),
        ('fex', 'the join of the values', '(fex b %s) = a' % g('b'),
         '(%s | %s) = a' % (g('0'), g('1')), '(%s & %s) = a' % (g('0'), g('1'))),
        ('fall', 'the meet of the values', '(fall b %s) = a' % g('b'),
         '(%s & %s) = a' % (g('0'), g('1')), '(%s | %s) = a' % (g('0'), g('1'))),
        ('fex_inside', 'a term quantifier around a call over two elements',
         'ex b (fex d %s) = a' % g("b & d'"), eq(g('0'), '(%s | %s)' % (g('0'), g('1'))), ga),
    ]


def writings(g):
    """Eleven texts that say what `ex b g(b) = a` says."""
    return [
        ('as_it_is', 'ex b %s = a' % g('b')),
        ('sides_exchanged', 'ex b a = %s' % g('b')),
        ('difference', 'ex b (%s ^ a) = 0' % g('b')),
        ('complement', "ex b %s = a" % g("b'")),
        ('moved', 'ex b %s = a' % g('b ^ c')),
        ('absorbed', 'ex b %s = a' % g('b | (b & c)')),
        ('two_elements', 'ex b ex d %s = a' % g('b | d')),
        ('named', 'ex b ex d (d = b && %s = a)' % g('d')),
        ('named_value', 'ex b ex d (d = %s && d = a)' % g('b')),
        ('negated', '!(all b %s != a)' % g('b')),
        ('written_out', "ex b ((%s & b) | (%s & b')) = a" % (g('1'), g('0'))),
    ]


def writings_of_two(g):
    """Eleven texts that say what `ex b ex d g(b, d) = a` says."""
    return [
        ('as_it_is', 'ex b ex d %s = a' % g('b, d')),
        ('quantifiers_exchanged', 'ex d ex b %s = a' % g('b, d')),
        ('sides_exchanged', 'ex b ex d a = %s' % g('b, d')),
        ('difference', 'ex b ex d (%s ^ a) = 0' % g('b, d')),
        ('complement', 'ex b ex d %s = a' % g("b', d")),
        ('moved', 'ex b ex d %s = a' % g('b ^ c, d')),
        ('moved_by_the_other', 'ex b ex d %s = a' % g('b ^ d, d')),
        ('absorbed', 'ex b ex d %s = a' % g('b | (b & c), d')),
        ('elements_exchanged', 'ex b ex d %s = a' % g('d, b')),
        ('negated', '!(all b all d %s != a)' % g('b, d')),
        ('written_out', "ex b ex d ((((%s & d) | (%s & d')) & b) | (((%s & d) | (%s & d')) & b')) = a"
            % (g('1, 1'), g('1, 0'), g('0, 1'), g('0, 0'))),
    ]


def call(name, typ=None):
    """The call of `name` over the text of its arguments. With `typ` the name has the
    type of its functions, without it tauparse and the oracle bind it."""
    def write(args):
        depth, k = 0, 1
        for c in args:
            depth += (c == '(') - (c == ')')
            k += c == ',' and not depth
        return '%s%s(%s)' % (name, ':bf<%s>[%d->1]' % (typ, k) if typ else '', args)
    return write


def text(formula, typ):
    """The formula with the type written at its quantifiers."""
    for v in 'bd':
        for q in ('ex', 'all', 'fex', 'fall'):
            formula = formula.replace('%s %s ' % (q, v), '%s %s:%s ' % (q, v, typ))
    return formula


def build(R):
    asked = shapes(call('g'), call('h'))
    for typ in ('sbf', 'tau'):
        put = shapes(call('g', typ), call('h', typ))
        sec = 'over %s: the question, its answer, and one that is wrong' % typ
        for (slug, comment, l, r, w), (_, _, tl, tr, tw) in zip(asked, put):
            c = R.gone(G, '%s_%s' % (slug, typ), text(tl, typ), comment)
            c.extra['section'] = sec
            R.same(G, '%s_%s_answer' % (slug, typ), (l, r), (text(tl, typ), text(tr, typ)),
                   comment, doc=True)
            R.same(G, '%s_%s_wrong' % (slug, typ), (l, w), (text(tl, typ), text(tw, typ)),
                   comment + ', wrongly answered', doc=False)
        sec = 'over %s: one question written in many ways' % typ
        for name, family in (('writing', writings), ('writing_of_two', writings_of_two)):
            free, typed = family(call('g')), family(call('g', typ))
            last = free[-1][1], text(typed[-1][1], typ)
            for (slug, l), (_, tl) in zip(free, typed):
                c = R.same(G, '%s_%s_%s' % (name, slug, typ), (l, last[0]), (text(tl, typ), last[1]),
                           'some value of g is a, against the call written out', doc=True)
                c.extra['section'] = sec
