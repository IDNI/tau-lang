#!/usr/bin/env python3
"""A reference for the type str, by enumeration, written apart from Tau.

The type is equality over infinitely many strings. Nothing in a formula tells
two strings apart that it does not name, so a sentence with c literals and
quantifier rank q has the truth it has over the c literals and q further
strings (the back-and-forth game of equality: each of q moves meets a string
named or chosen before, or one more that is new). A free variable and an
unknown constant count as a quantifier. A game over n streams read at the last
k + 1 steps chooses among the values its window holds, so n (k + 1) further
strings do for it, and one more for each unknown constant and each quantifier
inside another.

Formulas are tuples:

  terms     ('v', name)  a variable      ('u', name)  an unknown constant
            ('c', bytes) a literal       ('s', name, k)  stream name[t - k]
  formulas  True, False, ('=', a, b), ('!=', a, b), ('not', f),
            ('and'|'or'|'->'|'<->'|'xor', f, g), ('ex'|'all', name, f)
"""
import itertools

OPS = {
    'and': lambda a, b: a and b, 'or': lambda a, b: a or b,
    '->': lambda a, b: not a or b, '<->': lambda a, b: a == b,
    'xor': lambda a, b: a != b,
}


def subformulas(f):
    yield f
    if isinstance(f, tuple):
        if f[0] == 'not':
            yield from subformulas(f[1])
        elif f[0] in OPS:
            yield from subformulas(f[1])
            yield from subformulas(f[2])
        elif f[0] in ('ex', 'all'):
            yield from subformulas(f[2])


def terms(f):
    for g in subformulas(f):
        if isinstance(g, tuple) and g[0] in ('=', '!='):
            yield g[1]
            yield g[2]


def literals(f):
    return sorted({t[1] for t in terms(f) if t[0] == 'c'})


def unknowns(f):
    return sorted({t[1] for t in terms(f) if t[0] == 'u'})


def rank(f):
    if isinstance(f, bool) or f[0] in ('=', '!='):
        return 0
    if f[0] == 'not':
        return rank(f[1])
    if f[0] in OPS:
        return max(rank(f[1]), rank(f[2]))
    return 1 + rank(f[2])


def free(f, bound=frozenset()):
    if isinstance(f, bool):
        return set()
    if f[0] in ('=', '!='):
        return {t[1] for t in f[1:] if t[0] == 'v' and t[1] not in bound}
    if f[0] == 'not':
        return free(f[1], bound)
    if f[0] in OPS:
        return free(f[1], bound) | free(f[2], bound)
    return free(f[2], bound | {f[1]})


def fresh(used, n):
    """n strings that `used` does not have."""
    out = []
    for i in itertools.count():
        s = b'new%d' % i
        if len(out) == n:
            return out
        if s not in used:
            out.append(s)


def holds(f, env, dom):
    """The truth of f over the strings dom; env gives the value of each free
    variable ('v', x), unknown constant ('u', c) and stream ('s', o, k)."""
    if isinstance(f, bool):
        return f
    op = f[0]
    if op in ('=', '!='):
        a, b = (t[1] if t[0] == 'c' else env[t] for t in f[1:])
        return (a == b) == (op == '=')
    if op == 'not':
        return not holds(f[1], env, dom)
    if op in OPS:
        return OPS[op](holds(f[1], env, dom), holds(f[2], env, dom))
    test = any if op == 'ex' else all
    x = ('v', f[1])
    return test(holds(f[2], {**env, x: d}, dom) for d in dom)


def decide(f, closed_by, more=0):
    """Whether f holds for some (closed_by 'ex') or for every ('all') value of
    its free variables and unknown constants. `more` further strings must not
    change the answer."""
    names = [('v', x) for x in sorted(free(f))]
    names += [('u', c) for c in unknowns(f)]
    lits = literals(f)
    dom = lits + fresh(lits, max(1, len(names) + rank(f) + more))
    values = itertools.product(dom, repeat=len(names))
    test = any if closed_by == 'ex' else all
    return test(holds(f, dict(zip(names, v)), dom) for v in values)


def realizable(inputs, outputs, always, goal=None, kind=None, more=0):
    """Whether a program gives outputs, at each step after the inputs of the
    step, such that every step from step k on satisfies `always`, k the deepest
    step back read, and `goal` holds at some step from k on (kind 'F') or at
    infinitely many (kind 'GF'). An unknown constant is the program's choice,
    made once. Nothing is asked of the steps before k; their inputs come from
    outside like all others.

    Solved as a game on the windows of the last k steps: the greatest set X of
    positions from which the program can stay in X and meet the goal again,
    the inner least set Y the positions that reach the goal within X.
    """
    whole = ('and', always, goal) if goal is not None else always
    streams = list(inputs) + list(outputs)
    k = max((t[2] for t in terms(whole) if t[0] == 's'), default=0)
    unknown = unknowns(whole)
    lits = literals(whole)
    dom = lits + fresh(lits, len(streams) * (k + 1) + len(unknown)
                       + rank(whole) + more)
    n_in, n = len(inputs), len(streams)

    def won(consts):
        seen = {}

        def step(window, now):
            key = (window, now)
            if key not in seen:
                env = dict(consts)
                for j, w in enumerate((now,) + window):
                    for s, v in zip(streams, w):
                        env[('s', s, j)] = v
                ok = holds(always, env, dom)
                seen[key] = (ok, ok and goal is not None
                             and holds(goal, env, dom))
            return seen[key]

        rows = list(itertools.product(dom, repeat=n))
        # the values inside a window up to a renaming of the unnamed strings
        fixed = set(lits) | set(consts.values())

        def canon(window):
            names, spare = {}, [d for d in dom if d not in fixed]
            out = []
            for w in window:
                row = []
                for v in w:
                    if v in fixed:
                        row.append(v)
                    else:
                        if v not in names:
                            names[v] = spare[len(names)]
                        row.append(names[v])
                out.append(tuple(row))
            return tuple(out)

        windows = {canon(w) for w in itertools.product(rows, repeat=k)}
        positions = {(w, met) for w in windows for met in (False, True)}

        def good(window, met, x, y):
            """Every input has an output into y, or into x on meeting the
            goal; `met` remembers a goal of kind F."""
            for ins in itertools.product(dom, repeat=n_in):
                for outs in itertools.product(dom, repeat=n - n_in):
                    now = ins + outs
                    ok, hit = step(window, now)
                    if not ok:
                        continue
                    nxt = canon(((now,) + window)[:k])
                    if goal is None:
                        done, to = True, (nxt, False)
                    elif kind == 'F':
                        done = met or hit
                        to = (nxt, done)
                    else:
                        done, to = hit, (nxt, False)
                    if to in (x if done else y):
                        break
                else:
                    return False
            return True

        x = positions
        while True:
            y = set()
            while True:
                z = {p for p in positions if p in x
                     and good(p[0], p[1], x, y)}
                if z == y:
                    break
                y = z
            if y == x:
                break
            x = y

        def start(window):
            if len(window) == k:
                return (canon(window), False) in x
            return all(any(start((ins + outs,) + window)
                           for outs in itertools.product(dom, repeat=n - n_in))
                       for ins in itertools.product(dom, repeat=n_in))

        return start(())

    return any(won({('u', c): v for c, v in zip(unknown, vs)})
               for vs in itertools.product(dom, repeat=len(unknown)))


def show_literal(b):
    """The literal of the bytes b as Tau prints it: the text when b is UTF-8
    without control characters, a quote doubled, else the bytes in hex."""
    try:
        s = b.decode('utf-8')
        if not any(ord(c) < 32 or 127 <= ord(c) < 160 for c in s):
            return '"' + s.replace('"', '""') + '"'
    except UnicodeDecodeError:
        pass
    return '#x' + b.hex()


def show_term(t):
    if t[0] == 'c':
        return '{ ' + show_literal(t[1]) + ' }:str'
    if t[0] == 'u':
        return '<:' + t[1] + '>:str'
    if t[0] == 's':
        return t[1] + ('[t]' if t[2] == 0 else '[t-%d]' % t[2]) + ':str'
    return t[1] + ':str'


NAMES = {'and': '&&', 'or': '||', '->': '->', '<->': '<->', 'xor': '^^'}


def show(f):
    """f in the syntax of Tau, fully parenthesized."""
    if isinstance(f, bool):
        return 'T' if f else 'F'
    if f[0] in ('=', '!='):
        return '%s %s %s' % (show_term(f[1]), f[0], show_term(f[2]))
    if f[0] == 'not':
        return '!(' + show(f[1]) + ')'
    if f[0] in OPS:
        return '(%s) %s (%s)' % (show(f[1]), NAMES[f[0]], show(f[2]))
    return '%s %s:str (%s)' % (f[0], f[1], show(f[2]))
