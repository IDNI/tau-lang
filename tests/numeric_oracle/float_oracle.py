"""The float oracle of the numeric suite: what terms and formulas over float[e,p] mean, on ieee_ref.

A term is a tree of tuples over one format, spelled by `text` and computed by `value` from the same tree:

  ('var', name)  ('bits', x)                       a variable; the constant of the pattern x
  ('neg', a) ('abs', a)                            the sign bit flipped, cleared
  ('min', a, b) ('max', a, b)                      by the total order
  ('copysign', a, b)
  (op, a, b)                                       op one of + - * /, rounded in the mode in force
  ('sqrt', a) ('fma', a, b, c) ('rem', a, b)
  ('rint', a) ('floor', a) ('ceil', a) ('trunc', a) ('round', a)

An atom compares two terms (=, != by the bits; <, <=, >, >= by the total order), or is one of the named
predicates: C's flt fle fgt fge feq, and the classes isnan isinf isfinite iszero isnormal issubnormal signbit.
"""

import decimal
from fractions import Fraction

from ieee_ref import RNA, RNE, RTN, RTP, RTZ

DIRECTIVE = {RNE: 'even', RNA: 'away', RTP: 'up', RTN: 'down', RTZ: 'zero'}
INTEGRAL = {'floor': RTN, 'ceil': RTP, 'trunc': RTZ, 'round': RNA}


def tname(f):
    return 'float[%d,%d]' % (f.e, f.p)


def literal(f, x):
    return '{#b%s}:%s' % (format(x, '0%db' % f.n), tname(f))


def value(f, mode, t, env):
    k = t[0]
    if k == 'var':
        return env[t[1]]
    if k == 'bits':
        return t[1]
    a = [value(f, mode, x, env) for x in t[1:]]
    if k == 'neg':
        return f.neg(a[0])
    if k == 'abs':
        return f.abs(a[0])
    if k == 'copysign':
        return f.copysign(a[0], a[1])
    if k == 'min':
        return a[0] if f.phi(a[0]) <= f.phi(a[1]) else a[1]
    if k == 'max':
        return a[0] if f.phi(a[0]) >= f.phi(a[1]) else a[1]
    if k == 'sqrt':
        return f.sqrt(mode, a[0])
    if k == 'fma':
        return f.fma(mode, *a)
    if k == 'rem':
        return f.rem(*a)
    if k == 'rint':
        return f.round_to_integral(mode, a[0])
    if k in INTEGRAL:
        return f.round_to_integral(INTEGRAL[k], a[0])
    return {'+': f.add, '-': f.sub, '*': f.mul, '/': f.div}[k](mode, a[0], a[1])


def text(f, t):
    k = t[0]
    if k == 'var':
        return t[1]
    if k == 'bits':
        return literal(f, t[1])
    if k in '+-*/':
        return '(%s %s %s)' % (text(f, t[1]), k, text(f, t[2]))
    return '%s(%s)' % (k, ', '.join(text(f, x) for x in t[1:]))


CLASS = {'isnan': 'is_nan', 'isinf': 'is_inf', 'isfinite': 'is_finite', 'iszero': 'is_zero',
         'isnormal': 'is_normal', 'issubnormal': 'is_subnormal', 'signbit': 'sign'}
CMP = {'flt': lambda f, x, y: f.ieee_lt(x, y), 'fle': lambda f, x, y: f.ieee_le(x, y),
       'fgt': lambda f, x, y: f.ieee_lt(y, x), 'fge': lambda f, x, y: f.ieee_le(y, x),
       'feq': lambda f, x, y: f.ieee_eq(x, y)}
REL = {'<': lambda x, y: x < y, '<=': lambda x, y: x <= y, '=': lambda x, y: x == y,
       '!=': lambda x, y: x != y, '>': lambda x, y: x > y, '>=': lambda x, y: x >= y}


def holds(f, mode, g, env):
    k = g[0]
    if k == '!':
        return not holds(f, mode, g[1], env)
    if k == '&&':
        return holds(f, mode, g[1], env) and holds(f, mode, g[2], env)
    if k == '||':
        return holds(f, mode, g[1], env) or holds(f, mode, g[2], env)
    if k == '->':
        return not holds(f, mode, g[1], env) or holds(f, mode, g[2], env)
    a = [value(f, mode, x, env) for x in g[1:]]
    if k in CLASS:
        return bool(getattr(f, CLASS[k])(a[0]))
    if k in CMP:
        return CMP[k](f, *a)
    # the order code is one to one, so equal codes are equal patterns
    return REL[k](f.phi(a[0]), f.phi(a[1]))


def ftext(f, g):
    k = g[0]
    if k == '!':
        return '!(%s)' % ftext(f, g[1])
    if k in ('&&', '||', '->'):
        return '(%s %s %s)' % (ftext(f, g[1]), k, ftext(f, g[2]))
    if k in REL:
        return '%s %s %s' % (text(f, g[1]), k, text(f, g[2]))
    return '%s(%s)' % (k, ', '.join(text(f, x) for x in g[1:]))


def closed(f, mode, prefix, g):
    """The truth of the closed formula: every pattern of every quantified variable is tried."""
    def go(i, env):
        if i == len(prefix):
            return holds(f, mode, g, env)
        q, n = prefix[i]
        it = (go(i + 1, {**env, n: v}) for v in range(f.size))
        return all(it) if q == 'all' else any(it)
    return go(0, {})


def shortest_decimal(f, x):
    """The shortest decimal that rounds (to nearest, ties to even) to the pattern x, as it is printed; None
    for a NaN other than the canonical one, which prints as its bits.

    The decimals that round to x are an interval around its value v. So if one of k digits is among them, the
    one next to v on its side is too: the last below v and the first above it are all there is to try. Both are
    needed: at a power of two the interval reaches half as far down as up, so the nearer of the two can lie
    outside and the other one inside. Where both round to x the nearer one is printed, and of two at the same
    distance the one with the even last digit."""
    if f.is_nan(x):
        return 'nan' if x == f.qnan else None
    if f.is_inf(x):
        return '-inf' if f.sign(x) else 'inf'
    if f.is_zero(x):
        return '-0.0' if f.sign(x) else '0.0'
    v = f.value(x)
    for k in range(1, 60):
        nearest, below, above = (decimal.Context(prec=k, rounding=way).divide(
            decimal.Decimal(v.numerator), decimal.Decimal(v.denominator))
            for way in (decimal.ROUND_HALF_EVEN, decimal.ROUND_FLOOR, decimal.ROUND_CEILING))
        d = next((d for d in (nearest, below, above) if f.round(Fraction(d), RNE) == x), None)
        if d is not None:
            sign, ds, ten = d.as_tuple()            # normalize() would round to 28 digits
            while len(ds) > 1 and ds[-1] == 0:
                ds, ten = ds[:-1], ten + 1
            d = decimal.Decimal((sign, ds, ten))
            if -6 < d.adjusted() < 16:
                s = format(d, 'f')
                return s if '.' in s else s + '.0'
            digits = ''.join(map(str, d.as_tuple().digits))
            return '%s%s%se%d' % ('-' if d < 0 else '', digits[0], '.' + digits[1:] if digits[1:] else '',
                                  d.adjusted())
    raise AssertionError(x)
