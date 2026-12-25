#!/usr/bin/env python3
"""Writes the REPL cases of the type str whose answers oracle.py gives:
tests/repl/commands/test_repl-string_independent_*.cmake.

  python3 gen_suite.py OUTDIR [--seed N]

Five parts: laws of equality and near misses, written by hand (each with the
answer its author expects, which oracle.py must confirm); random sentences and
formulas over unknown constants, decided; random programs, decided as games;
random programs whose outputs the inputs determine, run on texts that look like
syntax; random programs that leave their outputs a choice, run, with the string
that the rule of docs/design/strings.md ("Which string a program gives") takes.
The answers of the first four parts are computed twice, the second time with one
more string, which must not change them.
"""
import argparse
import functools
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import oracle as O   # noqa: E402

EMPTY, ZERO, A, B = (('c', b) for b in (b'', b'\0', b'a', b'say "}" # x'))


def v(name):
    return ('v', name)


def u(name):
    return ('u', name)


def s(name, k=0):
    return ('s', name, k)


def eq(a, b):
    return ('=', a, b)


def ne(a, b):
    return ('!=', a, b)


def fold(op, fs):
    f = fs[0]
    for g in fs[1:]:
        f = (op, f, g)
    return f


def conj(*fs):
    return fold('and', fs)


def disj(*fs):
    return fold('or', fs)


def ex(names, f):
    for x in reversed(names.split()):
        f = ('ex', x, f)
    return f


def every(names, f):
    for x in reversed(names.split()):
        f = ('all', x, f)
    return f


def apart(*ts):
    return conj(*[ne(a, b) for i, a in enumerate(ts) for b in ts[i + 1:]])


x, y, z, w = map(v, 'xyzw')
c, d = u('c'), u('d')

# (command, formula, answer)
LAWS = [
    ('valid', every('x', eq(x, x)), True),
    ('sat', ex('x', ne(x, x)), False),
    ('valid', every('x y', ('->', eq(x, y), eq(y, x))), True),
    ('valid', every('x y z', ('->', conj(eq(x, y), eq(y, z)), eq(x, z))), True),
    ('valid', every('x y z', ('->', conj(ne(x, y), ne(y, z)), ne(x, z))), False),
    # as many different strings as one likes
    ('sat', ex('x y', ne(x, y)), True),
    ('sat', ex('x y z w', apart(x, y, z, w)), True),
    ('sat', ex('x y z w', apart(x, y, z, w, EMPTY, ZERO, A, B)), True),
    ('sat', every('x y z', ex('w', apart(w, x))), True),
    ('sat', every('x y z', ex('w', conj(ne(w, x), ne(w, y), ne(w, z)))), True),
    ('sat', ex('x', every('y', eq(x, y))), False),
    ('sat', ex('x y', every('z', disj(eq(z, x), eq(z, y)))), False),
    ('sat', every('x', disj(eq(x, EMPTY), eq(x, ZERO))), False),
    ('sat', ex('x', conj(ne(x, EMPTY), ne(x, ZERO))), True),
    ('sat', ex('x', conj(ne(x, EMPTY), ne(x, ZERO), ne(x, A), ne(x, B))), True),
    # literals
    ('valid', eq(A, A), True),
    ('sat', eq(A, B), False),
    ('sat', eq(EMPTY, ZERO), False),
    ('sat', ex('x', conj(eq(x, A), eq(x, B))), False),
    ('sat', ex('x', conj(eq(x, A), ne(x, B))), True),
    ('sat', ex('x', disj(eq(x, A), eq(x, B))), True),
    ('valid', every('x', ('->', eq(x, A), ne(x, B))), True),
    ('valid', every('x', ('->', ne(x, A), eq(x, B))), False),
    ('valid', every('x', disj(ne(x, A), ne(x, B))), True),
    # unknown constants: some value for sat, every value for valid
    ('sat', eq(c, A), True),
    ('valid', eq(c, A), False),
    ('sat', conj(eq(c, A), eq(c, B)), False),
    ('sat', conj(eq(c, d), eq(c, A), ne(d, A)), False),
    ('valid', ex('x', ne(x, c)), True),
    ('valid', ex('x', conj(ne(x, c), ne(x, d), ne(x, A))), True),
    ('valid', ex('x', conj(eq(x, c), ne(x, d))), False),
    ('valid', ('<->', ex('x', conj(eq(x, c), ne(x, d))), ne(c, d)), True),
    ('valid', ('<->', every('x', ('->', eq(x, c), eq(x, d))), eq(c, d)), True),
    ('valid', ('<->', every('x', disj(ne(x, c), ne(x, d))), eq(c, d)), False),
    ('valid', ('<->', every('x', disj(ne(x, c), ne(x, d))), ne(c, d)), True),
]

i1, o1, o2 = s('i1'), s('o1'), s('o2')
i1p, o1p = s('i1', 1), s('o1', 1)

# (inputs, outputs, always, goal, kind, answer)
PROGRAMS = [
    (['i1'], ['o1'], eq(o1, i1), None, None, True),
    (['i1'], ['o1'], ne(o1, i1), None, None, True),
    (['i1'], ['o1'], conj(ne(o1, i1), ne(o1, EMPTY), ne(o1, A)), None, None, True),
    (['i1'], ['o1'], conj(eq(o1, i1), ne(o1, EMPTY)), None, None, False),
    ([], ['o1'], ne(o1, o1p), None, None, True),
    ([], ['o1', 'o2'], conj(ne(o1, o2), ne(o1, o1p)), None, None, True),
    # an answer before the question
    (['i1'], ['o1'], eq(o1p, i1), None, None, False),
    (['i1'], ['o1'], ne(o1p, i1), None, None, False),
    (['i1'], ['o1'], eq(o1, i1p), None, None, True),
    # two names are enough beside one string and too few beside two
    (['i1'], ['o1'], conj(disj(eq(o1, A), eq(o1, B)), ne(o1, i1)),
     None, None, True),
    (['i1'], ['o1'], conj(disj(eq(o1, A), eq(o1, B)), ne(o1, i1), ne(o1, o1p)),
     None, None, False),
    (['i1'], ['o1'], conj(disj(eq(o1, EMPTY), eq(o1, ZERO), eq(o1, A)),
                          ne(o1, i1), ne(o1, o1p)), None, None, True),
    # a constant is chosen before the inputs
    (['i1'], ['o1'], ne(i1, c), None, None, False),
    (['i1'], ['o1'], conj(eq(o1, c), ne(c, A)), None, None, True),
    (['i1'], ['o1'], conj(eq(o1, i1), ne(o1, c)), None, None, False),
    (['i1'], ['o1'], ('->', eq(i1, A), eq(o1, B)), None, None, True),
    # eventually, and again and again
    (['i1'], ['o1'], True, eq(i1, A), 'F', False),
    (['i1'], ['o1'], True, eq(o1, i1), 'F', True),
    (['i1'], ['o1'], ne(o1, i1), eq(o1, A), 'F', False),
    ([], ['o1'], ne(o1, o1p), eq(o1, A), 'GF', True),
    (['i1'], ['o1'], ('->', eq(i1, A), ne(o1, A)), eq(o1, A), 'GF', False),
    (['i1'], ['o1'], ('->', eq(i1, A), ne(o1, A)), ne(o1, A), 'GF', True),
    # a quantifier inside a step
    (['i1'], ['o1'], ex('x', conj(ne(x, o1), eq(x, i1))), None, None, True),
    (['i1'], ['o1'], every('x', disj(ne(x, o1), eq(x, i1))), None, None, True),
    (['i1'], ['o1'], every('x', disj(eq(x, o1), eq(x, i1))), None, None, False),
]


def answer_law(cmd, f):
    how = 'ex' if cmd == 'sat' else 'all'
    a = O.decide(f, how)
    assert a == O.decide(f, how, 1), O.show(f)
    return a


def answer_program(p):
    a = O.realizable(*p)
    assert a == O.realizable(*p, more=1), p
    return a


def random_formula(rng, leaves, depth, binders, bound=()):
    k = rng.random()
    if depth and binders and k < 0.4:
        name = 'xyzw'[len(bound)]
        body = random_formula(rng, leaves, depth - 1, binders - 1,
                              bound + (name,))
        return (rng.choice(('ex', 'all')), name, body)
    if depth and k < 0.9:
        op = rng.choice(('and', 'and', 'or', 'or', '->', '<->', 'xor', 'not'))
        if op == 'not':
            return ('not', random_formula(rng, leaves, depth - 1, binders, bound))
        return (op, random_formula(rng, leaves, depth - 1, binders, bound),
                random_formula(rng, leaves, depth - 1, binders, bound))
    here = list(leaves) + [v(n) for n in bound] * 3
    a = rng.choice(here)
    b = rng.choice([t for t in here if t != a])
    return (rng.choice(('=', '!=')), a, b)


def balanced(make, count):
    """`count` different cases, as many with the answer T as with F."""
    want = {True: count - count // 2, False: count // 2}
    seen, out = set(), []
    while any(want.values()):
        case, answer = make()
        if want[answer] and str(case) not in seen:
            seen.add(str(case))
            want[answer] -= 1
            out.append((case, answer))
    return out


def random_laws(rng, count):
    def make():
        while True:
            leaves = rng.sample([EMPTY, ZERO, A, B, c, d], rng.randint(2, 4))
            f = random_formula(rng, leaves, rng.randint(2, 5), 3)
            if 1 <= O.rank(f) <= 3:
                break
        cmd = rng.choice(('sat', 'valid'))
        return (cmd, f), answer_law(cmd, f)
    return balanced(make, count)


def random_programs(rng, count):
    def make():
        ins, outs = rng.choice(((['i1'], ['o1']), (['i1'], ['o1']),
                                ([], ['o1']), (['i1'], ['o1', 'o2'])))
        back = 0 if len(ins + outs) > 2 else rng.choice((0, 1, 1))
        reads = [s(n, k) for n in ins + outs for k in range(back + 1)]
        while True:
            leaves = reads * 2 + rng.sample([EMPTY, ZERO, A, B, c],
                                            rng.randint(1, 2))
            f = random_formula(rng, leaves, rng.randint(2, 3), rng.randint(0, 1))
            goal, kind = None, rng.choice((None, None, None, 'F', 'GF'))
            if kind:
                goal = random_formula(rng, leaves, 1, 0)
            read = set(O.terms(f)) & set(reads)
            if any(t[1] in outs and t[2] == 0 for t in read):
                break
        case = (ins, outs, f, goal, kind)
        return case, answer_program(case)
    return balanced(make, count)


def show_program(p):
    ins, outs, always, goal, kind = p
    whole = always if goal is None else ('and', always, goal)
    k = max(t[2] for t in O.terms(whole) if t[0] == 's')
    guard = '[t > %d]' % (k - 1) if k else None
    parts = []
    if always is not True:
        f = O.show(always)
        parts.append('(always (%s))' % ('%s -> (%s)' % (guard, f) if k else f))
    if goal is not None:
        f = O.show(goal)
        f = '%s && (%s)' % (guard, f) if k else f
        parts.append('(F (%s))' % f if kind == 'F' else '(G (F (%s)))' % f)
    return ' && '.join(parts)


# What an input of a run may say. The last ones look like the end of a constant,
# a comment, a line of the run or an answer of Tau.
WORDS = [b'', b'\0', b'a', b'p', b'qq', b'say "}" # x', b'a}b', b'o1[1] := "p"',
         b'%1: T', b"it's", b'0', b' p']


def choice(rng, out, tests, values, depth):
    """A formula that gives `out` one of `values`, as the tests on the way to it
    come out."""
    if not depth:
        return eq(out, rng.choice(values))
    test = eq(*rng.choice(tests))
    a, b = (choice(rng, out, tests, values, depth - 1) for _ in range(2))
    if a == b:
        return choice(rng, out, tests, values, depth)
    if rng.random() < 0.5:
        return ('and', ('->', test, a), ('->', ('not', test), b))
    return ('or', ('and', test, a), ('and', ('not', test), b))


def step(outs, f, env, more=0):
    """The only values of `outs` that satisfy f where env gives the rest."""
    dom = set(O.literals(f)) | set(env.values())
    dom = sorted(dom) + O.fresh(dom, len(outs) + more)
    found = []
    for vs in O.itertools.product(dom, repeat=len(outs)):
        if O.holds(f, {**env, **{s(o): x for o, x in zip(outs, vs)}}, dom):
            found.append(vs)
    assert len(found) == 1, (O.show(f), env, found)
    return found[0]


def every_input_matters(ins, outs, f, past):
    """Whether, after the step `past` gives, each input can change an output."""
    dom = set(O.literals(f)) | set(past.values())
    dom = sorted(dom) + O.fresh(dom, len(ins) + 1)
    given = {vs: step(outs, f, {**past, **{s(i): x for i, x in zip(ins, vs)}})
             for vs in O.itertools.product(dom, repeat=len(ins))}
    return all(any(given[vs] != given[vs[:k] + (x,) + vs[k + 1:]]
                   for vs in given for x in dom) for k in range(len(ins)))


def random_run(rng, steps=4):
    """A program, the lines of its inputs and its outputs. Input k passes to
    output k at step 0. After it an output takes a literal, an input of the step
    or a string of the step before, as equalities between these say. A run asks
    for an input only at a step where it can change something, so only programs
    are taken that ask for each input at each step."""
    n = rng.choice((1, 1, 2))
    ins, outs = (['%s%d' % (c, i + 1) for i in range(n)] for c in 'io')
    while True:
        lits = rng.sample([EMPTY, ZERO, A, B], 2)
        known = [s(i) for i in ins] + [s(x, 1) for x in ins + outs] + lits
        parts = []
        for o in outs:
            tests = [(a, b) for a in known for b in known
                     if a != b and a[0] == 's']
            parts.append(choice(rng, s(o), tests, known, rng.choice((1, 2, 2))))
            known = known + [s(o)]
        later = conj(*parts)
        read = set(O.terms(later))
        if not all(s(i) in read for i in ins):
            continue
        rows = [[rng.choice(WORDS + [x[1] for x in lits] * 3) for _ in ins]
                for _ in range(steps)]
        for j in range(1, steps):       # equalities between steps, too
            if rng.random() < 0.4:
                rows[j][rng.randrange(n)] = rng.choice(rows[j - 1])
        given = [tuple(rows[0])]
        for before, row in zip(rows, rows[1:]):
            past = {s(x, 1): y for x, y in
                    zip(ins + outs, tuple(before) + given[-1])}
            if not every_input_matters(ins, outs, later, past):
                break
            env = {**past, **{s(i): x for i, x in zip(ins, row)}}
            given.append(step(outs, later, env))
            assert given[-1] == step(outs, later, env, 1)
        if len(given) < steps:
            continue
        # a run that tells something: a copy that is no input of its step
        if any(set(g) - set(r) for g, r in zip(given, rows)):
            return ins, outs, show_run(outs, later), rows, given


def show_run(outs, later):
    first = conj(*(eq(s(o), s('i' + o[1:])) for o in outs))
    return 'always (([t = 0] -> (%s)) && ([t > 0] -> (%s)))' % (
        O.show(first), O.show(later))


NEVER = ('c', b'never')      # named by the goal, given by no input


def by_name(x):
    return len(x), x


def least_outside(used):
    """The first string not in `used`, a shorter one first, then by its bytes."""
    for n in O.itertools.count():
        for b in O.itertools.product(range(256), repeat=n):
            if bytes(b) not in used:
                return bytes(b)


def expression(f):
    """f without quantifiers as a Python expression over the dict e that gives
    the streams their values: what O.holds says, many times faster."""
    if f[0] in ('=', '!='):
        a, b = (repr(x[1]) if x[0] == 'c' else 'e[%r]' % (x,) for x in f[1:])
        return '(%s%s%s)' % (a, '==' if f[0] == '=' else '!=', b)
    a = [expression(x) for x in f[1:]]
    return {'and': '(%s and %s)', 'or': '(%s or %s)',
            '->': '(not %s or %s)'}[f[0]] % tuple(a)


@functools.lru_cache(None)
def compiled(f):
    return eval('lambda e: ' + expression(f))


def possible(outs, f, env):
    """The values of `outs` that satisfy f where env gives the rest."""
    dom = set(O.literals(f)) | set(env.values())
    dom = sorted(dom) + O.fresh(dom, len(outs) + 1)
    test = compiled(f)
    return {vs for vs in O.itertools.product(dom, repeat=len(outs))
            if test({**env, **{s(o): x for o, x in zip(outs, vs)}})}


def conjuncts(f):
    return conjuncts(f[1]) + conjuncts(f[2]) if f[0] == 'and' else [f]


def rules(formulas, outs):
    """For each output the conjuncts that name it, or name an output that a
    conjunct ties to it."""
    parts = [(f, {x[1] for x in O.terms(f) if x[0] == 's'} & set(outs))
             for g in formulas for f in conjuncts(g)]
    tie = {x: {x} for x in outs}
    for _, named in parts:
        both = set().union(*(tie[x] for x in named))
        tie.update((x, both) for x in both)
    return {x: [f for f, named in parts if named & tie[x]] for x in outs}


def beside(formulas):
    """For each stream those the comparisons tie it to, the strings that they
    name beside one of these, and whether the value before is read."""
    read = {x for f in formulas for x in O.terms(f) if x[0] == 's'}
    names = {x[1] for x in read}
    tie = {x: {x} for x in names}
    named = {x: set() for x in names}
    for f in formulas:
        for g in O.subformulas(f):
            if g[0] not in ('=', '!='):
                continue
            for a, b in ((g[1], g[2]), (g[2], g[1])):
                if a[0] == 's' and b[0] == 'c':
                    named[a[1]].add(b[1])
                elif a[0] == b[0] == 's':
                    both = tie[a[1]] | tie[b[1]]
                    for x in both:
                        tie[x] = both
    return (tie, {x: set().union(*(named[y] for y in tie[x])) for x in names},
            {x: s(x, 1) in read for x in names})


def chosen(outs, f, now, before, around):
    """The outputs of a step by the rule: `f` is what the step demands, `now`
    and `before` give the inputs of the step and the values before it, and
    `around` what the rules of each output say (beside). With each output,
    which kind of string it got."""
    env = {**{s(x): y for x, y in now.items()},
           **{s(x, 1): y for x, y in before.items()}}
    got, kinds = {}, []
    for o in sorted(outs, key=by_name):
        rest = [x for x in outs if x not in got]
        env_o = {**env, **{s(x): y for x, y in got.items()}}
        tie, named, reach = around[o]
        there = (sorted(named[o], key=by_name)
                 + [now[x] for x in sorted(now, key=by_name) if x in tie[o]]
                 + [before[x] for x in sorted(before, key=by_name)
                    if x in tie[o] and reach[x]])
        # a window has the last value of every stream, or none of any
        held = (set().union(there, *named.values())
                | {now[x] for x in now if x in tie}
                | {before[x] for x in before if x in tie and any(reach.values())})

        def allowed(x):
            return bool(possible([y for y in rest if y != o], f,
                                 {**env_o, s(o): x}))
        # one more than there are outputs before it: among so many strings that
        # do not stand beside it one is no other output's
        tries = [x for x in (b'', b'\0') if x not in there]
        while len(tries) <= len(got):
            tries.append(least_outside(held | {b'', b'\0'} | set(tries)))
        new = [x for x in tries if allowed(x)]
        copies = [x for x in there + [got[x] for x in sorted(got, key=by_name)
                                      if x in tie[o]] if allowed(x)]
        got[o] = (new + copies)[0]
        kinds.append('new' if new and new[0] in (b'', b'\0') else
                     'third' if new else
                     'choice' if len(set(copies)) > 1 else 'copy')
    env.update((s(x), y) for x, y in got.items())
    assert O.holds(f, env, list(env.values()))
    return got, kinds


def open_part(rng, out, known, depth=1):
    """A condition on `out` that some string meets whatever `known` is."""
    streams = [x for x in known if x[0] == 's']
    kind = rng.random() * (1 if depth else 0.75)
    if kind < 0.45:
        return disj(*(eq(out, x) for x in rng.sample(
            known, min(len(known), rng.choice((2, 2, 3))))))
    if kind < 0.75:
        return conj(*(ne(out, x) for x in rng.sample(
            known, min(len(known), rng.choice((1, 2, 3))))))
    a, b = rng.choice(streams), rng.choice(known)
    if a == b:
        return open_part(rng, out, known, depth)
    return conj(('->', eq(a, b), open_part(rng, out, known, 0)),
                ('->', ne(a, b), open_part(rng, out, known, 0)))


def random_choice(rng, goal, steps=4):
    """A program that leaves its outputs a choice at every step but can always
    go on, since each output has a condition of its own over the ones given
    before it, in an order that need not be that of the names. With `goal` a
    game decides it: the goal is met by a stream of another type, whatever the
    strings are. As in random_run each input can matter at each step."""
    n, m = rng.choice(((1, 1), (2, 1), (2, 1), (2, 2), (1, 2)))
    ins, outs = ['i%d' % (k + 1) for k in range(n)], ['o%d' % (k + 1)
                                                      for k in range(m)]
    while True:
        lits = rng.sample([EMPTY, ZERO, A, B], rng.choice((0, 1, 1, 2)))
        first, later = [], []
        for parts, past in ((first, []), (later, [s(x, 1) for x in ins + outs])):
            known = [s(i) for i in ins] + past + lits
            for o in rng.sample(outs, m):
                parts.append(open_part(rng, s(o), known))
                known = known + [s(o)]
        first, later = conj(*first), conj(*later)
        around = {o: beside(fs) for o, fs in rules(
            [first, later] + [ne(s('o1'), NEVER)] * goal, outs).items()}
        rows = [[rng.choice(WORDS + [x[1] for x in lits] * 3) for _ in ins]
                for _ in range(steps)]
        given, kinds, before = [], [], {}
        for t, row in enumerate(rows):
            f = later if t else first
            past = {s(x, 1): y for x, y in before.items()}
            if not asked(ins, outs, f, past):
                break
            now = dict(zip(ins, row))
            got, kind = chosen(outs, f, now, before, around)
            given.append(tuple(got[o] for o in outs))
            kinds += kind
            before = {**now, **got}
        if len(given) < steps or goal and 'third' in kinds:
            continue
        if kinds.count('choice') >= 2 or 'third' in kinds:
            return ins, outs, show_choice(first, later, goal), rows, given


def asked(ins, outs, f, past):
    """Whether, after the step `past` gives, each input can change what the
    outputs may be."""
    dom = set(O.literals(f)) | set(past.values())
    dom = sorted(dom) + O.fresh(dom, len(ins))
    given = {vs: possible(outs, f, {**past, **{s(i): x for i, x in zip(ins, vs)}})
             for vs in O.itertools.product(dom, repeat=len(ins))}

    def differ(a, b):
        # a string that is new in one of the two sets is no difference
        both = a ^ b
        return any(set(vs) <= set(dom) for vs in both)
    return all(any(differ(given[vs], given[vs[:k] + (x,) + vs[k + 1:]])
                   for vs in given for x in dom) for k in range(len(ins)))


def show_choice(first, later, goal):
    text = 'always (([t = 0] -> (%s)) && ([t > 0] -> (%s)))' % (
        O.show(first), O.show(later))
    return text if not goal else (
        '(%s) && (always sometimes (%s || o9[t]:sbf = 1:sbf))'
        % (text, O.show(ne(s('o1'), NEVER))))


HEADER = '''#
# The independent suite of the type str, part %s.
#
# Generated by tests/string_oracle/gen_suite.py; do not edit by hand. Every
# expected answer comes from tests/string_oracle/oracle.py, which shares no
# code with Tau: it enumerates the values of the variables, and solves the
# game of a program, over a finite set with as many strings as a formula of
# that size can tell apart.
#

include(add_repl_test)
'''


def quoted(text):
    """text inside a CMake string that bash reads inside double quotes."""
    assert not set(text) & set('$`\\;'), text
    return text.replace('"', '\\\\\\"')


def emit(path, part, cases):
    with open(path, 'w', newline='\n') as out:
        out.write(HEADER % part)
        for n, (cmd, text, answer) in enumerate(cases, 1):
            yes, no = ('T', 'F') if answer else ('F', 'T')
            out.write('\nadd_repl_test(string_independent-%s-%03d\n'
                      '\t"%s %s"\n\t"%%1: %s[\\r\\n]" FAIL_REGEX '
                      '"%%1: %s[\\r\\n]|UNKNOWN|Error" NO_TRACE REQUIRES str)\n'
                      % (part, n, cmd, quoted(text), yes, no))
    print('%s: %d cases' % (path, len(cases)))


def pattern(text):
    """text as a regular expression of CMake inside a CMake string."""
    out = ''
    for c in text:
        out += '\\\\' + c if c in '[]' else '[%s]' % c if c in '.*+?$|(){}' else c
    return out.replace('"', '\\"')


def emit_runs(path, part, runs):
    with open(path, 'w', newline='\n') as out:
        out.write(HEADER % part)
        # where a choice needs no input the run does not ask for it, and the
        # lines left over are refused as commands
        fail = 'UNKNOWN|' + ('Assertion|Aborted' if part == 'choices' else 'Error')
        for n, (ins, outs, text, rows, given) in enumerate(runs, 1):
            lines = ['disable benchmarks', 'run %d steps %s.'
                     % (len(rows), text)]
            lines += [O.show_literal(x) for row in rows for x in row] + ['q']
            assert not set(''.join(lines)) & set('$`\\;')
            # the outputs of a step stand on lines that follow each other
            want = '.*'.join(
                '[\\r\\n]' + '[\\r\\n]+'.join(
                    pattern('%s[%d] := %s' % (o, t, O.show_literal(x)))
                    for o, x in zip(outs, g)) + '[\\r\\n]'
                for t, g in enumerate(given))
            out.write('\nadd_multiline_repl_test(string_independent-%s-%03d\n'
                      '\t"%s"\n\tSTDIN "%s\\\\n"\n'
                      '\tFAIL_REGEX "%s" REQUIRES str)\n'
                      % (part, n, want, '\\\\n'.join(lines).replace('"', '\\"'),
                         fail))
    print('%s: %d cases' % (path, len(runs)))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('outdir')
    ap.add_argument('--seed', type=int, default=1)
    args = ap.parse_args()
    for cmd, f, a in LAWS:
        assert answer_law(cmd, f) == a, (cmd, O.show(f), a)
    for *p, a in PROGRAMS:
        assert answer_program(p) == a, (show_program(p), a)
    rng = random.Random(args.seed)
    name = os.path.join(args.outdir, 'test_repl-string_independent_%s.cmake')
    emit(name % 'laws', 'laws', [(m, O.show(f), a) for m, f, a in LAWS])
    emit(name % 'random', 'random',
         [(m, O.show(f), a) for (m, f), a in random_laws(rng, 60)])
    emit(name % 'programs', 'programs',
         [('realizable', show_program(p), a) for *p, a in PROGRAMS]
         + [('realizable', show_program(p), a)
            for p, a in random_programs(rng, 60)])
    emit_runs(name % 'runs', 'runs', [random_run(rng) for _ in range(40)])
    emit_runs(name % 'choices', 'choices',
              [random_choice(rng, k % 2 == 1) for k in range(60)])


if __name__ == '__main__':
    main()
