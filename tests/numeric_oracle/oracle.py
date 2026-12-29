"""The integer oracle of the numeric suite: what `bv[n]` and `int[n]` terms mean, on Python integers.

A term is a tree of tuples; `text` spells it in Tau's syntax and `value` computes it from that same
tree, so the text of a case and its expected answer cannot drift apart. Python integers are exact
and unbounded: nothing is modular unless `wrap` is called.

  ('var', name)                      a variable, its type in the environment of types
  ('const', v, T)                    the number v at the type T = (family, width)
  ('bits', v, T)                     the same value spelled as its bits, `{#b...}`
  ('neg', a) ('abs', a)
  (op, a, b)                         op one of + - * / % min max & | ^
  ('not', a)                         the Boolean complement a'
  ('<<', a, k) ('>>', a, k)          k a written number or an unsigned term under overflow on
  ('cast', T, a)

The two arithmetic modes:
  overflow on   operands of one type, the result wraps at that type; a zero divisor has the value of
                SMT-LIB's operators (bvudiv, bvurem, bvsdiv, bvsrem);
  overflow off  every term is an exact integer whose type is wide enough for it (`type_off`, the
                width table); a zero divisor gives no value (None), and an atom that holds such a term
                is false.
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from oracle_common.syntax import walk

BV, INT = 'bv', 'int'


def rng(t):
    """The least and the greatest value of the type t."""
    fam, w = t
    return (0, (1 << w) - 1) if fam == BV else (-(1 << (w - 1)), (1 << (w - 1)) - 1)


def values(t):
    lo, hi = rng(t)
    return range(lo, hi + 1)


def wrap(v, t):
    """The value of the type t congruent to v modulo 2^width: a cast, and the wrap of `overflow on`."""
    fam, w = t
    v &= (1 << w) - 1
    return v - (1 << w) if fam == INT and v >> (w - 1) else v


def tdiv(a, b):
    """The quotient rounded toward zero."""
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def tname(t):
    return '%s[%d]' % t


def lit(v, t):
    return '{%d}:%s' % (v, tname(t))


def bits(v, t):
    return '{#b%s}:%s' % (format(v & ((1 << t[1]) - 1), '0%db' % t[1]), tname(t))


class TypeErr(Exception):
    """The term has no type: Tau must refuse it."""


def type_of(e, env, off):
    """The type of the term e under `overflow off` (off) or `overflow on`."""
    k = e[0]
    if k == 'var':
        return env[e[1]]
    if k in ('const', 'bits'):
        return e[2]
    if k == 'cast':
        type_of(e[2], env, off)
        return e[1]
    if k == 'not':
        return type_of(e[1], env, off)
    if k in ('neg', 'abs'):
        t = type_of(e[1], env, off)
        if k == 'abs' and t[0] == BV:
            raise TypeErr('abs of an unsigned value')
        return (INT, t[1] + 1) if off else t
    if k in ('<<', '>>'):
        t = type_of(e[1], env, off)
        if isinstance(e[2], tuple):
            by = type_of(e[2], env, off)
            if off or by[0] != BV or (t[0] == BV and t != by):
                raise TypeErr('bad shift amount')
        return (t[0], t[1] + e[2]) if off and k == '<<' else t
    a, b = type_of(e[1], env, off), type_of(e[2], env, off)
    if k in ('&', '|', '^'):
        if a != b:
            raise TypeErr('a Boolean operator over two types')
        return a
    if not off:
        if a != b:
            raise TypeErr('operands of two types')
        return a
    if a[0] != b[0]:                      # the unsigned operand is taken one bit wider, as signed
        if k in ('min', 'max'):
            raise TypeErr('an order over two families')
        a, b = [(INT, t[1] + 1) if t[0] == BV else t for t in (a, b)]
    fam, m, n = a[0], a[1], b[1]
    top = max(m, n)
    if k == '+':
        return (fam, top + 1)
    if k == '-':
        return (INT, top + 1)
    if k == '*':
        return (fam, m + n)
    if k == '/':
        return (fam, m + 1 if fam == INT else m)
    if k == '%':
        return (fam, n)
    return (fam, top)                     # min, max


def value(e, env, vals, off):
    """The number the term e denotes, or None when it has no value (a zero divisor, `overflow off`)."""
    k = e[0]
    if k == 'var':
        return vals[e[1]]
    if k in ('const', 'bits'):
        return e[1]
    if k == 'cast':
        v = value(e[2], env, vals, off)
        return None if v is None else wrap(v, e[1])
    t = type_of(e, env, off)
    if k in ('neg', 'abs', 'not', '<<', '>>'):
        v = value(e[1], env, vals, off)
        if v is None:
            return None
        if k == 'neg':
            r = -v
        elif k == 'abs':
            r = abs(v)
        elif k == 'not':
            r = ~v
            return wrap(r, t)             # a complement of the bits of its type, in both modes
        else:
            by = value(e[2], env, vals, off) if isinstance(e[2], tuple) else e[2]
            if not off:
                by = min(by, t[1])
            r = v << by if k == '<<' else v >> by
        return r if off else wrap(r, t)
    x, y = value(e[1], env, vals, off), value(e[2], env, vals, off)
    if x is None or y is None:
        return None
    if k in ('&', '|', '^'):
        return wrap({'&': x & y, '|': x | y, '^': x ^ y}[k], t)
    if k in ('/', '%') and y == 0:
        if off:
            return None
        if k == '%':
            return x
        if t[0] == BV:
            return (1 << t[1]) - 1
        return wrap(-1 if x >= 0 else 1, t)
    if k == '+':
        r = x + y
    elif k == '-':
        r = x - y
    elif k == '*':
        r = x * y
    elif k == '/':
        r = tdiv(x, y)
    elif k == '%':
        r = x - y * tdiv(x, y)
    elif k == 'min':
        r = min(x, y)
    elif k == 'max':
        r = max(x, y)
    else:
        raise ValueError(k)
    if off:
        lo, hi = rng(t)
        assert lo <= r <= hi, (e, r, t)   # the width table is wide enough
        return r
    return wrap(r, t)


def text(e, literal=bits):
    """The term in Tau's syntax, fully parenthesized. A float carries only its bits."""
    k = e[0]
    if k == 'var':
        return e[1]
    if k == 'const':
        return lit(*e[1:])
    if k == 'bits':
        return literal(*e[1:])
    if k == 'cast':
        return '(%s) (%s)' % (tname(e[1]), text(e[2], literal))
    if k == 'not':
        return "(%s)'" % text(e[1], literal)
    if k in ('<<', '>>'):
        if isinstance(e[2], tuple):
            return '(%s %s %s)' % (text(e[1], literal), k, text(e[2], literal))
        return '(%s %s {%d})' % (text(e[1], literal), k, e[2])
    args = [text(x, literal) for x in e[1:]]
    if k == 'neg':
        return '(-%s)' % args[0]
    if k in ('+', '-', '*', '/', '%', '&', '|', '^'):
        return '(%s %s %s)' % (args[0], k, args[1])
    return '%s(%s)' % (k, ', '.join(args))


REL = {'<': lambda x, y: x < y, '<=': lambda x, y: x <= y, '=': lambda x, y: x == y,
       '!=': lambda x, y: x != y, '>': lambda x, y: x > y, '>=': lambda x, y: x >= y}


def holds(f, env, vals, off):
    """Whether the formula f holds: an atom (rel, a, b), or one of ! && || -> over formulas."""
    k = f[0]
    if k == '!':
        return not holds(f[1], env, vals, off)
    if k == '&&':
        return holds(f[1], env, vals, off) and holds(f[2], env, vals, off)
    if k == '||':
        return holds(f[1], env, vals, off) or holds(f[2], env, vals, off)
    if k == '->':
        return not holds(f[1], env, vals, off) or holds(f[2], env, vals, off)
    a, b = type_of(f[1], env, off), type_of(f[2], env, off)
    if a != b:
        raise TypeErr('the sides have types %s and %s' % (tname(a), tname(b)))
    x, y = value(f[1], env, vals, off), value(f[2], env, vals, off)
    if x is None or y is None:
        return False
    return REL[k](x, y)


def ftext(f, literal=bits):
    k = f[0]
    if k == '!':
        return '!(%s)' % ftext(f[1], literal)
    if k in ('&&', '||', '->'):
        return '(%s %s %s)' % (ftext(f[1], literal), k, ftext(f[2], literal))
    args = [text(x, literal) for x in f[1:]]
    if k in REL:
        return '%s %s %s' % (args[0], k, args[1])
    return '%s(%s)' % (k, ', '.join(args))


def names(e):
    """The variables of a term or a formula, in the order they are met."""
    return list(dict.fromkeys(t[1] for t in walk(e) if t and t[0] == 'var'))


def closed(prefix, env, f, off, free=None):
    """Try every quantified value, with any free names fixed by the caller."""
    def go(i, vals):
        if i == len(prefix):
            return holds(f, env, vals, off)
        q, n = prefix[i]
        it = (go(i + 1, {**vals, n: v}) for v in values(env[n]))
        return all(it) if q == 'all' else any(it)
    return go(0, free or {})


def game(env, step, first, inputs, outputs, off):
    """Whether a controller exists for `first` at step 0 and `step` at every later one.

    The controller sees the inputs of a step before it writes the outputs of that step; `step` may
    read the outputs of the step before under the names of `outputs` with a trailing `_`. The
    winning positions are the greatest set P of output tuples such that from every tuple of P,
    every input has an answer in P: found by removing tuples until nothing changes."""
    import itertools

    def assignments(ns):
        return [dict(zip(ns, c)) for c in itertools.product(*(values(env[n]) for n in ns))]
    ins, outs = assignments(inputs), assignments(outputs)
    env = {**env, **{o + '_': env[o] for o in outputs}}
    win = list(range(len(outs)))
    table = {}
    for p in win:
        prev = {o + '_': outs[p][o] for o in outputs}
        table[p] = [[q for q in win if holds(step, env, {**prev, **i, **outs[q]}, off)] for i in ins]
    alive = set(win)
    while True:
        keep = {p for p in alive if all(any(q in alive for q in row) for row in table[p])}
        if keep == alive:
            break
        alive = keep
    return all(any(q in alive and holds(first, env, {**i, **outs[q]}, off) for q in win) for i in ins)


def selfcheck(n=4):
    """The facts of two's complement the suite rests on, on every pair of values up to n bits."""
    for w in range(1, n + 1):
        t, u = (INT, w), (BV, w)
        env = {'x': t, 'y': t}
        for x in values(t):
            assert wrap(wrap(x, u), t) == x
            for y in values(t):
                vals = {'x': x, 'y': y}
                for off in (False, True):
                    for op in ('+', '-', '*', '/', '%', 'min', 'max', '&', '|', '^'):
                        value((op, ('var', 'x'), ('var', 'y')), env, vals, off)
                assert (x < y) == (wrap(x + (1 << (w - 1)), u) < wrap(y + (1 << (w - 1)), u))
    assert value(('/', ('const', -7, (INT, 4)), ('const', 2, (INT, 4))), {}, {}, False) == -3
    assert value(('%', ('const', -7, (INT, 4)), ('const', 2, (INT, 4))), {}, {}, False) == -1
    assert value(('>>', ('const', -7, (INT, 4)), 1), {}, {}, False) == -4
    # one input and one output: `o >= i` can be kept, `o > i` cannot
    env = {'i': (INT, 3), 'o': (INT, 3)}
    ge, gt = ('>=', ('var', 'o'), ('var', 'i')), ('>', ('var', 'o'), ('var', 'i'))
    assert game(env, ge, ge, ['i'], ['o'], False) and not game(env, gt, gt, ['i'], ['o'], False)
    print('oracle: ok')


if __name__ == '__main__':
    selfcheck()
