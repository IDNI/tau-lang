#!/usr/bin/env python3
"""A referee for the steps of the normalization: questions whose right answers
are worked out here from the meaning, by going through all choices, and never
from what Tau prints.

  python3 design_referee.py emit [FILE]   write the questions (default:
                                          tests/repl/regressions/design_family.txt)
  python3 design_referee.py check         the referees against each other

The questions are written in the form of tests/repl/regressions and are asked
of any program with

  cmake -DTAU=<tau> -DCORPUS=tests/repl/regressions/design_family.txt \
        -P tests/repl/check_regressions.cmake

Families:

  basic      realizable  o1[0] = c && always ([t > 0] -> phi)
                         && always sometimes ([t > 0] && psi)
                         && sometimes always ([t > 0] -> !chi)
             with phi, psi, chi conditions on o1[t-1], i1[t] and o1[t] over
             bv[1]: the basic form of the fixed points with a goal and a
             forbidden event. Referee 1 below tries every positional strategy
             of the controller (games with a parity condition are won by such
             strategies) and looks at the cycles the environment can force.
             Referee 2 is game_oracle.py, which shares nothing with referee 1.
             Both must agree, and so must the fixed points with exits, the
             nested form and the parity form of basic_form_fixed_points.py,
             on the game of windows the text describes. Named in the
             comments: where W, T, U without exits answer F although the
             specification is realizable, and where the nested form with phi
             left out inside W answers T although it is not.
  nested     two and three nested temporal operators over one input and one
             output bit: realizable and valid by game_oracle.py.
  elements   one equation and inequations over bv[1], bv[2], bv[3] (one, two
             and three atoms), as closed questions and with a parameter; the
             right answer is the search over every value. Where the rule of an
             atomless algebra (one test for each inequation) or a fixed
             grouping of the inequations would answer otherwise, the question
             says so: those guard the special ways for elements.
  functions  Boolean functions over the same algebras, f(x) = f(1) & x |
             f(0) & x' (two arguments: four corners); the right answer is the
             search over every choice of the coefficients.

With a parameter, a question is asked twice: the general decision of
`(ex x phi) <-> cond`, and the text that `qelim` prints, asked with each value
put in for the parameter (a quantifier written around `%1` does not bind a name
of `%1`). cond is the set of the parameter's values for which the search finds a
solution, written out value by value.

Default arithmetic is `overflow on`: words wrap modulo 2^k.
"""
import itertools
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE]


# ---------------------------------------------------------------------------
# the basic form: a game on the last output

# A condition reads p = o1[t-1], i = i1[t], o = o1[t] (each 0 or 1). It is
# (text, function). The texts are read by Tau and by game_oracle.py alike.
P, I, O = 'o1[t-1]:bv[1] = 1', 'i1[t]:bv[1] = 1', 'o1[t]:bv[1] = 1'

PHI = [
    ('T', lambda p, i, o: True),
    (f'({O} <-> ({P} || {I}))', lambda p, i, o: o == (p | i)),
    (f'({O} <-> {I})', lambda p, i, o: o == i),
    (f'({O} <-> (!({I})))', lambda p, i, o: o != i),
    (f'({O} <-> {P})', lambda p, i, o: o == p),
    (f'({O} <-> (!({P})))', lambda p, i, o: o != p),
    (f'({P} -> {O})', lambda p, i, o: (not p) or o),
    (f'({I} -> {O})', lambda p, i, o: (not i) or o),
    (f'({O} -> {I})', lambda p, i, o: (not o) or i),
    (f'(({P} && {I}) -> (!({O})))', lambda p, i, o: not (p and i and o)),
    (f'({O} <-> ({P} && {I}))', lambda p, i, o: o == (p & i)),
]
PSI = [
    ('T', lambda p, i, o: True),
    (O, lambda p, i, o: o == 1),
    (f'(!({O}))', lambda p, i, o: o == 0),
    (f'({O} <-> {I})', lambda p, i, o: o == i),
    (f'(!({O} <-> {P}))', lambda p, i, o: o != p),
    (f'({I} && {O})', lambda p, i, o: i == 1 and o == 1),
    (f'((!({I})) && {O})', lambda p, i, o: i == 0 and o == 1),
]
CHI = [
    (None, lambda p, i, o: False),
    (f'((!({P})) && {O})', lambda p, i, o: p == 0 and o == 1),
    (f'(!({O} <-> {P}))', lambda p, i, o: o != p),
    (O, lambda p, i, o: o == 1),
    (f'({I} && (!({O})))', lambda p, i, o: i == 1 and o == 0),
    (f'(!({O} <-> {I}))', lambda p, i, o: o != i),
]


def basic_text(c, phi, psi, chi):
    parts = [f'o1[0]:bv[1] = {c}']
    if phi[0] != 'T':
        parts.append(f'(always ([t > 0] -> {phi[0]}))')
    if psi[0] != 'T':
        parts.append(f'(always (sometimes ([t > 0] && {psi[0]})))')
    if chi[0] is not None:
        parts.append(f'(sometimes (always ([t > 0] -> (!({chi[0]})))))')
    return ' && '.join(parts)


def referee_basic(c, phi, psi, chi):
    """Referee 1. Positions are the last output p; the environment gives i,
    the controller o, and the step is the edge (p, i, o). The controller wins
    from c with a positional strategy s(p, i) exactly when, on the graph that
    s leaves, every edge reachable from c meets phi, no cycle reachable from c
    holds a chi edge, and no cycle reachable from c is made of edges without
    psi. Parity conditions (here: psi infinitely often, chi finitely often)
    are won by positional strategies on this graph of edges."""
    f, g, h = phi[1], psi[1], chi[1]
    for s in itertools.product((0, 1), repeat=4):
        move = lambda p, i: s[2 * p + i]
        edges = [(p, i, move(p, i)) for p in (0, 1) for i in (0, 1)]
        reach, todo = {c}, [c]
        while todo:
            p = todo.pop()
            for i in (0, 1):
                q = move(p, i)
                if q not in reach:
                    reach.add(q)
                    todo.append(q)
        live = [e for e in edges if e[0] in reach]
        if not all(f(*e) for e in live):
            continue

        def cycle_through(e, allowed):
            # is there a path from e's target back to e's source with allowed edges
            seen, todo = {e[2]}, [e[2]]
            while todo:
                p = todo.pop()
                if p == e[0]:
                    return True
                for d in live:
                    if d[0] == p and allowed(d) and d[2] not in seen:
                        seen.add(d[2])
                        todo.append(d[2])
            return False
        if any(h(*e) and cycle_through(e, lambda d: True) for e in live):
            continue
        quiet = lambda d: not g(*d)
        if any(quiet(e) and cycle_through(e, quiet) for e in live):
            continue
        return True
    return False


def window_game(c, phi, psi, chi):
    """The game of basic_form_fixed_points.py that the text describes: states
    are the windows (p, i, o), numbered 4p + 2i + o, and 8, the start before
    step 0, where nothing is asked; from any state the environment gives i,
    the controller o, and the next state is the window (last output, i, o)."""
    last = lambda s: c if s == 8 else s & 1
    delta = [[[4 * last(s) + 2 * i + o for o in (0, 1)] for i in (0, 1)] for s in range(9)]
    win = lambda s: (s >> 2, (s >> 1) & 1, s & 1)
    sets = [frozenset(s for s in range(8) if cond[1](*win(s))) for cond in (phi, psi, chi)]
    return (9, 2, 2, delta), sets[0] | {8}, sets[1], sets[2]


def fixed_points_basic(c, phi, psi, chi):
    """The start's verdict by each computation of basic_form_fixed_points.py:
    without exits (sufficient, not necessary), with exits, the nested form,
    the parity form, and the nested form with phi left out inside W."""
    import basic_form_fixed_points as M
    g = window_game(c, phi, psi, chi)
    return {'without_exits': 8 in M.paper(*g)[0],
            'exits': 8 in M.exits(*g)[0],
            'nested': 8 in M.nested(*g),
            'parity': 8 in M.parity(*g),
            'phi_outside': 8 in M.nested_phi_outside_only(*g)}


def basic_family(oracle=True, log=None):
    rows = []
    for c in (0, 1):
        for phi in PHI:
            for psi in PSI:
                for chi in CHI:
                    v = fixed_points_basic(c, phi, psi, chi)
                    rows.append((c, phi, psi, chi, referee_basic(c, phi, psi, chi), v))
    for r in rows:
        exact = {r[5][k] for k in ('exits', 'nested', 'parity')}
        if exact != {r[4]} or (r[5]['without_exits'] and not r[4]):
            raise AssertionError('the fixed points disagree with referee 1 on '
                                 + basic_text(*r[:4]))
    rng = random.Random(1229)
    gap = [r for r in rows if r[4] and not r[5]['without_exits']]
    unsound = [r for r in rows if r[5]['phi_outside'] and not r[4]]
    yes = [r for r in rows if r[4] and r[5]['without_exits']]
    no = [r for r in rows if not r[4] and not r[5]['phi_outside']]
    rng.shuffle(yes)
    rng.shuffle(no)
    rng.shuffle(unsound)
    pick = gap + unsound[:8] + yes[:14] + no[:10]
    if oracle:
        import game_oracle as G
        for r in pick:
            v = G.realizability(G.parse(basic_text(*r[:4])))
            if v != r[4]:
                raise AssertionError('referees disagree on ' + basic_text(*r[:4]))
    if log:
        log(f'basic: {len(rows)} games; exits, nested and parity agree with referee 1 on all; '
            f'without exits misses {len(gap)} wins; phi left out inside W claims '
            f'{len(unsound)} wins that are none; {len(pick)} asked')
    return pick


def basic_questions(oracle=True, log=None):
    out = []
    for n, (c, phi, psi, chi, right, paper) in enumerate(basic_family(oracle, log), 1):
        why = ['The basic form over one input and one output bit, look-back 1.']
        if right:
            why.append('A positional strategy of the controller wins from o1[0] = %d '
                       '(referee 1 tried all 16), and game_oracle.py agrees.' % c)
        else:
            why.append('No positional strategy wins from o1[0] = %d (referee 1 tried all '
                       '16; parity games need no more), and game_oracle.py agrees.' % c)
        if right and not paper['without_exits']:
            why.append('The three fixed points W, T, U without exits answer F here: '
                       'the point after which the forbidden event stops is timed by the inputs.')
        if paper['phi_outside'] and not right:
            why.append('The nested fixed point with phi left out inside W answers T here: '
                       'a route built from it claims a win that is none.')
        out.append(('basic_form_%02d' % n, why, ['right ' + 'TF'[not right]],
                    ['realizable ' + basic_text(c, phi, psi, chi)]))
    return out


# ---------------------------------------------------------------------------
# nested temporal operators

def nested_texts():
    """Each temporal operator and each negation brackets its operand and is
    bracketed itself: in Tau's grammar the operand of always, sometimes and
    ! may be a conjunction, so `always A && B` could be read either way."""
    i, o = '(i1[t]:bv[1] = 1)', '(o1[t]:bv[1] = 1)'
    p = '(o1[t-1]:bv[1] = 1)'
    G = lambda x: f'(always {x})'
    F = lambda x: f'(sometimes {x})'
    N = lambda x: f'(!{x})'
    imp = lambda a, b: f'({a} -> {b})'
    iff = lambda a, b: f'({a} <-> {b})'
    conj = lambda a, b: f'({a} && {b})'
    two = [
        G(F(iff(o, i))),
        F(G(iff(o, i))),
        F(G(imp('([t > 0])', iff(o, p)))),
        G(imp(i, F(o))),
        G(imp(i, G(o))),
        G(imp(o, F(N(o)))),
        F(conj(i, G(o))),
        imp(G(F(i)), G(F(o))),
        imp(F(G(i)), G(F(conj(o, i)))),
        G(imp(F(i), o)),
        G(imp(F(o), N(i))),
        conj(F(G(o)), G(F(N(o)))),
    ]
    three = [
        G(imp(i, F(G(o)))),
        G(F(G(iff(o, i)))),
        F(G(F(conj(o, i)))),
        G(F(conj(o, F(N(o))))),
        G(imp(i, F(conj(o, G(imp(i, o)))))),
        G(imp(conj(i, G(F(i))), F(o))),
        F(G(imp(i, F(N(o))))),
        imp(G(F(i)), G(F(conj(o, F(i))))),
        G(imp(o, F(G(N(o))))),
        F(conj(o, G(F(conj(N(o), i))))),
        G(imp(F(G(i)), o)),
        G(imp(F(G(i)), F(o))),
    ]
    # formulas that hold on every trace, so that valid is not F throughout
    two += [
        imp(F(G(i)), G(F(i))),
        G(imp(G(i), F(i))),
        conj(imp(G(o), F(o)), G(imp(i, F(i)))),
    ]
    three += [
        imp(G(F(G(i))), F(G(i))),
        imp(G(i), F(G(F(i)))),
        iff(F(G(F(o))), G(F(o))),
    ]
    return [(2, t) for t in two] + [(3, t) for t in three]


def nested_questions(log=None):
    import game_oracle as G
    out = []
    for n, (depth, text) in enumerate(nested_texts(), 1):
        f = G.parse(text)
        for cmd, right in (('realizable', G.realizability(f)), ('valid', G.validity(f))):
            why = [f'{depth} nested temporal operators over one input and one output bit.',
                   f'{cmd} is {"TF"[not right]} by game_oracle.py (two constructions that must agree).']
            out.append((f'nested_{depth}_{n:02d}_{cmd}', why, ['right ' + 'TF'[not right]],
                        [f'{cmd} {text}']))
    if log:
        log(f'nested: {len(out)} questions')
    return out


# ---------------------------------------------------------------------------
# elements over bv[k]

def bvc(v, k):
    return '{%d}:bv[%d]' % (v, k)


def lin(c1, c0, k, x='x'):
    """The term c1 & x | c0 & x' and its text; the parts that are 0 left out."""
    full = (1 << k) - 1
    parts = []
    for c, lit in ((c1, x), (c0, x + "'")):
        if c == full:
            parts.append(lit)
        elif c:
            parts.append(f'({lit} & {bvc(c, k)})')
    if not parts:
        return '0'
    return parts[0] if len(parts) == 1 else '(' + ' | '.join(parts) + ')'


def system_text(f, gs, k):
    atoms = []
    if f is not None:
        atoms.append(f'{lin(*f, k)} = 0')
    atoms += [f'{lin(*g, k)} != 0' for g in gs]
    return ' && '.join(atoms)


def holds_at(x, f, gs, k):
    full = (1 << k) - 1
    val = lambda c: (c[0] & x) | (c[1] & ~x & full)
    return (f is None or val(f) == 0) and all(val(g) != 0 for g in gs)


def system_rules(f, gs, k):
    """What a rule of an atomless algebra (one test for each inequation) and
    the grouping into single inequations (each its own atom) answer."""
    full = (1 << k) - 1
    a, b = f if f is not None else (0, 0)          # f1 = a, f0 = b
    if a & b:
        return False, False
    regions = [(c & ~a & full) | (d & ~b & full) for c, d in gs]
    atomless = all(r != 0 for r in regions)
    singles = False
    for atoms in itertools.permutations(range(k), len(gs)) if len(gs) <= k else ():
        if all(regions[j] >> atoms[j] & 1 for j in range(len(gs))):
            singles = True
            break
    return atomless, singles


def missing_one(values, k):
    """A condition that differs from the values with a solution in one value:
    the first left out, or 0 put in where there is none."""
    rest = values[1:] if values else [0]
    return ' || '.join(f'a = {bvc(v, k)}' for v in rest) if rest else 'F'


def missing_why(values):
    return (f'Without a = {values[0]} the condition misses a value with a solution.' if values
            else 'With a = 0 the condition names a value without a solution.')


def element_questions(log=None):
    rng = random.Random(4229)
    out = []
    flagged = {'atomless': 0, 'singles': 0}
    for k in (1, 2, 3):
        full = (1 << k) - 1
        n_closed = {1: 8, 2: 14, 3: 14}[k]
        made = 0
        tries = 0
        seen = set()
        while made < n_closed and tries < 20000:
            tries += 1
            m = rng.choice([1, 2, 2, 3, 3, 4]) if k > 1 else rng.choice([1, 2])
            f = (rng.randrange(1 << k), rng.randrange(1 << k)) if rng.random() < 0.8 else None
            gs = [(rng.randrange(1 << k), rng.randrange(1 << k)) for _ in range(m)]
            key = (f, tuple(gs))
            if key in seen or any(g == (0, 0) for g in gs):
                continue
            right = any(holds_at(x, f, gs, k) for x in range(1 << k))
            atomless, singles = system_rules(f, gs, k)
            # the first questions of each algebra are those where the rule of
            # an atomless algebra answers wrongly, then those where a fixed
            # grouping does, then plain ones of either answer
            if made < 4 and atomless == right:
                continue
            if 4 <= made < 8 and (singles == right or len(gs) < 2) and tries < 10000:
                continue
            seen.add(key)
            made += 1
            text = system_text(f, gs, k)
            why = [f'Over bv[{k}] ({k} atom{"s" if k > 1 else ""}): the search over all '
                   f'{1 << k} values of x.']
            wit = [x for x in range(1 << k) if holds_at(x, f, gs, k)]
            why.append(f'x = {wit[0]} is a solution.' if wit else 'No value of x is a solution.')
            if atomless != right:
                flagged['atomless'] += 1
                why.append('The rule of an atomless algebra (one test for each inequation) '
                           f'answers {"TF"[not atomless]}: wrong here.')
            if singles != right and len(gs) > 1:
                flagged['singles'] += 1
                why.append('Giving each inequation an atom of its own (a grouping fixed '
                           f'beforehand) answers {"TF"[not singles]}: wrong here.')
            out.append((f'elements_bv{k}_{made:02d}', why, ['right ' + 'TF'[not right]],
                        [f'sat ex x:bv[{k}] ({text})']))
        # with a parameter a in place of one constant of an inequation
        n_param = {1: 3, 2: 5, 3: 4}[k]
        j = 0
        while j < n_param:
            m = rng.choice([1, 2, 3]) if k > 1 else 1
            f = (rng.randrange(1 << k), rng.randrange(1 << k))
            gs = [(rng.randrange(1, 1 << k), rng.randrange(1 << k)) for _ in range(m)]
            # the first inequation reads x & a: its x-coefficient is the parameter
            def phi_text(a_text):
                g0 = gs[0]
                first = f'((x & {a_text}) | (x\' & {bvc(g0[1], k)})) != 0'
                rest = system_text(f, gs[1:], k)
                return first + ' && ' + rest
            values = [a for a in range(1 << k)
                      if any(holds_at(x, f, [(a, gs[0][1])] + gs[1:], k) for x in range(1 << k))]
            if k > 1 and len(values) in (0, 1 << k):
                # a condition that is F or T for every a says little: draw again
                continue
            if not values:
                cond = 'F'
            elif len(values) == 1 << k:
                cond = 'T'
            else:
                cond = ' || '.join(f'a = {bvc(v, k)}' for v in values)
            name = f'elements_bv{k}_parameter_{j + 1}'
            why = [f'Over bv[{k}], for each of the {1 << k} values of a the search over all '
                   f'values of x: a solution exists exactly for a in {values}.']
            body = phi_text(f'a:bv[{k}]')
            out.append((name + '_general', why, ['right T'],
                        [f'valid all a:bv[{k}] ((ex x:bv[{k}] ({phi_text("a")})) <-> ({cond}))']))
            out.append((name + '_wrong_by_one_value', why + [missing_why(values)],
                ['right F'],
                [f'valid all a:bv[{k}] ((ex x:bv[{k}] ({phi_text("a")})) <-> '
                 f'({missing_one(values, k)}))']))
            out.append((name + '_qelim', why + ['The text that qelim prints says the same at '
                                                'each value (the special way against the search).'],
                        *printed_text(f'qelim ex x:bv[{k}] ({body})', values, k)))
            j += 1
    if log:
        log(f'elements: {len(out)} questions; atomless rule wrong in {flagged["atomless"]}, '
            f'fixed grouping wrong in {flagged["singles"]}')
    return out


# ---------------------------------------------------------------------------
# Boolean functions over bv[k]

def printed_text(command, values, k):
    """The right answers and the commands that hold the text printed by command,
    a formula with the one free name a, against the values of a in values."""
    if len(values) in (0, 1 << k):  # the text need not hold the name any more
        return ['right T'], [command, f'valid all a:bv[{k}] ((%1) <-> ({"T" if values else "F"}))']
    truth = ['T' if a in values else 'F' for a in range(1 << k)]
    # the answers in order: an answer that was there before keeps its number
    rights = [f'right {truth[-1]}', 'right text '
              + '[^>]*'.join(r'tau> [^>]*tau> \n+%[0-9]+: ' + t for t in truth)]
    typed = [command]
    for a in range(1 << k):
        typed += [f's %1 [a/{bvc(a, k)}]', 'n %']
    return rights, typed


def apply1(c, x, k):
    full = (1 << k) - 1
    f1, f0 = c
    return (f1 & x) | (f0 & ~x & full)


def function_atoms(k, rng):
    """Atoms on one function f:bf<bv[k]>[1->1]: (text, test on (f1, f0))."""
    full = (1 << k) - 1
    a, b, d = (rng.randrange(1 << k) for _ in range(3))
    kind = rng.choice(['value', 'value', 'not', 'meet', 'twice', 'all_mask', 'all_neg',
                       'all_plus'])
    if kind == 'value':
        return (f'f({bvc(a, k)}) = {bvc(b, k)}', lambda c: apply1(c, a, k) == b)
    if kind == 'not':
        return (f'f({bvc(a, k)}) != {bvc(b, k)}', lambda c: apply1(c, a, k) != b)
    if kind == 'meet':
        return (f'(f({bvc(a, k)}) & f({bvc(b, k)})) = 0',
                lambda c: apply1(c, a, k) & apply1(c, b, k) == 0)
    if kind == 'twice':
        return (f'f(f({bvc(a, k)})) = {bvc(b, k)}',
                lambda c: apply1(c, apply1(c, a, k), k) == b)
    if kind == 'all_mask':
        return (f'(all x:bv[{k}] (f(x) & {bvc(a, k)}) = (x & {bvc(b, k)}))',
                lambda c: all(apply1(c, x, k) & a == x & b for x in range(1 << k)))
    if kind == 'all_neg':
        return (f'(all x:bv[{k}] (f(x) & {bvc(d, k)}) = (f(x\') & {bvc(d, k)}))',
                lambda c: all(apply1(c, x, k) & d == apply1(c, ~x & full, k) & d
                              for x in range(1 << k)))
    # the argument is no Boolean polynomial in x: the opening needs its guard
    return (f'(all x:bv[{k}] f(x + {bvc(a, k)}) = x + {bvc(a, k)})',
            lambda c: all(apply1(c, (x + a) & full, k) == (x + a) & full for x in range(1 << k)))


def function_questions(log=None):
    rng = random.Random(5229)
    out = []
    for k in (1, 2, 3):
        coeffs = list(itertools.product(range(1 << k), repeat=2))
        want = {1: 6, 2: 10, 3: 10}[k]
        made = {True: 0, False: 0}
        tries = 0
        while sum(made.values()) < want and tries < 5000:
            tries += 1
            atoms = [function_atoms(k, rng) for _ in range(rng.choice([1, 2, 2, 3]))]
            sols = [c for c in coeffs if all(t(c) for _, t in atoms)]
            right = bool(sols)
            if made[right] >= want // 2:
                continue
            made[right] += 1
            n = sum(made.values())
            text = ' && '.join(a for a, _ in atoms)
            why = [f'f:bf<bv[{k}]>[1->1] is f(1) & x | f(0) & x\': the search over all '
                   f'{len(coeffs)} pairs (f(1), f(0)).']
            why.append('f(1) = %d, f(0) = %d is a solution.' % sols[0] if sols
                       else 'No pair is a solution.')
            out.append((f'functions_bv{k}_{n:02d}', why, ['right ' + 'TF'[not right]],
                        [f'sat ex f:bf<bv[{k}]>[1->1] ({text})']))
    # with a parameter a: the decision of (ex f phi) <-> cond and the text of
    # qelim, both held against the search for each value of a
    for k in (1, 2, 3):
        coeffs = list(itertools.product(range(1 << k), repeat=2))
        made = 0
        while made < 2:
            b, c, d = (rng.randrange(1 << k) for _ in range(3))
            shape = rng.choice(['twice', 'meet'])
            if shape == 'twice':
                text = (lambda at: f'f({at}) = {bvc(b, k)} && f(f({bvc(c, k)})) != {at}')
                test = (lambda cf, a: apply1(cf, a, k) == b and apply1(cf, apply1(cf, c, k), k) != a)
            else:
                text = (lambda at: f'(f({at}) & f({bvc(c, k)})) = 0 && f({at}) != 0 && '
                                   f'f({bvc(d, k)}) != {bvc(b, k)}')
                test = (lambda cf, a: apply1(cf, a, k) & apply1(cf, c, k) == 0
                        and apply1(cf, a, k) != 0 and apply1(cf, d, k) != b)
            values = [a for a in range(1 << k) if any(test(cf, a) for cf in coeffs)]
            if len(values) in (0, 1 << k):
                continue
            made += 1
            cond = ' || '.join(f'a = {bvc(v, k)}' for v in values)
            why = [f'f:bf<bv[{k}]>[1->1], a:bv[{k}]: for each value of a the search over all '
                   f'{len(coeffs)} pairs (f(1), f(0)); a function exists exactly for a in {values}.']
            name = f'functions_bv{k}_parameter_{made}'
            out.append((name + '_general', why, ['right T'],
                        [f'valid all a:bv[{k}] ((ex f:bf<bv[{k}]>[1->1] ({text("a")})) <-> ({cond}))']))
            out.append((name + '_wrong_by_one_value', why + [missing_why(values)],
                ['right F'],
                [f'valid all a:bv[{k}] ((ex f:bf<bv[{k}]>[1->1] ({text("a")})) <-> '
                 f'({missing_one(values, k)}))']))
            out.append((name + '_qelim', why + ['The text that qelim prints says the same at each value.'],
                        *printed_text(f'qelim ex f:bf<bv[{k}]>[1->1] ({text(f"a:bv[{k}]")})', values, k)))
    # two arguments over bv[2]: four corners, 4^4 choices
    k = 2
    full = 3
    corners = list(itertools.product(range(4), repeat=4))   # c11, c10, c01, c00

    def apply2(c, x, y):
        c11, c10, c01, c00 = c
        nx, ny = ~x & full, ~y & full
        return (c11 & x & y) | (c10 & x & ny) | (c01 & nx & y) | (c00 & nx & ny)
    two = [
        ('(all x:bv[2] f(x, x) = x) && (all x:bv[2] all y:bv[2] f(x, y) = f(y, x)) && '
         'f({1}:bv[2], {2}:bv[2]) = {3}:bv[2]',
         lambda c: all(apply2(c, x, x) == x for x in range(4))
         and all(apply2(c, x, y) == apply2(c, y, x) for x in range(4) for y in range(4))
         and apply2(c, 1, 2) == 3),
        ('(all x:bv[2] f(x, x) = x) && (all x:bv[2] all y:bv[2] f(x, y) = f(y, x)) && '
         'f({1}:bv[2], {2}:bv[2]) = {2}:bv[2]',
         lambda c: all(apply2(c, x, x) == x for x in range(4))
         and all(apply2(c, x, y) == apply2(c, y, x) for x in range(4) for y in range(4))
         and apply2(c, 1, 2) == 2),
        ('(all x:bv[2] all y:bv[2] f(x, y) = f(y, x)\') && f(0, 0) = {1}:bv[2]',
         lambda c: all(apply2(c, x, y) == ~apply2(c, y, x) & full
                       for x in range(4) for y in range(4)) and apply2(c, 0, 0) == 1),
        ('(all x:bv[2] all y:bv[2] (f(x, y) & {1}:bv[2]) = (x & y & {1}:bv[2])) && '
         'f({2}:bv[2], {2}:bv[2]) = 0',
         lambda c: all(apply2(c, x, y) & 1 == x & y & 1 for x in range(4) for y in range(4))
         and apply2(c, 2, 2) == 0),
    ]
    for j, (text, test) in enumerate(two, 1):
        sols = [c for c in corners if test(c)]
        why = ['f:bf<bv[2]>[2->1] is fixed by its four corner coefficients: the search over '
               'all 256 choices.',
               'Corners (f(1,1), f(1,0), f(0,1), f(0,0)) = %s solve it.' % (sols[0],) if sols
               else 'No choice solves it.']
        out.append((f'functions_two_arguments_{j}', why, ['right ' + 'TF'[not sols]],
                    [f'sat ex f:bf<bv[2]>[2->1] ({text})']))
    if log:
        log(f'functions: {len(out)} questions')
    return out


# ---------------------------------------------------------------------------

HEAD = """\
# Questions for the steps of the normalization, with right answers worked out
# from the meaning by tests/temporal_oracle/design_referee.py (written by it; do
# not edit by hand). Each is asked by
#   cmake -DTAU=<tau> -DCORPUS=<this file> -P tests/repl/check_regressions.cmake
# and the comment above a question says how its answer was found.
"""


def render(questions):
    lines = [HEAD]
    for name, why, rights, typed in questions:
        lines.append('')
        lines += ['# ' + w for w in why]
        lines.append(name)
        lines += ['\t' + r for r in rights]
        lines += ['\t> ' + t for t in typed]
    return '\n'.join(lines) + '\n'


def all_questions(log=None, oracle=True):
    qs = basic_questions(oracle, log)
    if oracle:
        qs += nested_questions(log)
    qs += element_questions(log) + function_questions(log)
    names = [q[0] for q in qs]
    if len(set(names)) != len(names):
        raise AssertionError('two questions with one name')
    return qs


def main(argv):
    log = lambda s: print(s, file=sys.stderr)
    if len(argv) >= 2 and argv[1] == 'emit':
        path = argv[2] if len(argv) > 2 else os.path.join(
            HERE, '..', 'repl', 'regressions', 'design_family.txt')
        text = render(all_questions(log))
        with open(path, 'w') as fh:
            fh.write(text)
        log('written ' + path)
        return 0
    if len(argv) >= 2 and argv[1] == 'check':
        all_questions(log)
        log('the referees agree')
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
