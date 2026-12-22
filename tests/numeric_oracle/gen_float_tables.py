#!/usr/bin/env python3
"""Writes src/boolean_algebras/bv/tests/float_core_tables.h: what every operation of the float core must
give, computed by ieee_ref.py on exact rationals.

    python3 -I gen_float_tables.py [--check]

For the small formats every operand is tried: a row of the table is the operation, the rounding mode and
the first of a block of BLOCK first operands (of two-operand operations; for the others it is what `rows`
says), and holds one hash of the results for every other operand in order (FNV-1a over the bytes of each
result, least first). For the wide formats the table holds single cases, drawn close to the
powers of two, the ends of the range and the subnormal numbers. Seeded: the output is the same on every run.
"""

import multiprocessing
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from ieee_ref import MODES, Fmt  # noqa: E402

OUT = os.path.join(HERE, '..', '..', 'src', 'boolean_algebras', 'bv', 'tests', 'float_core_tables.h')
BINARY = ('add', 'sub', 'mul', 'div')
SMALL = [Fmt(3, 2), Fmt(3, 3), Fmt(4, 4)]
BLOCK = 16
WIDE = [Fmt(5, 11), Fmt(8, 24), Fmt(11, 53), Fmt(15, 113)]


def fnv(values, width):
    h = 0xcbf29ce484222325
    size = (width + 7) // 8
    for v in values:
        for i in range(size):
            h = ((h ^ (v >> (8 * i) & 255)) * 0x100000001b3) & 0xffffffffffffffff
    return h


def classes(f, x, y):
    """The comparisons of x with y and the class of x, one bit each."""
    bits = (f.ieee_lt(x, y), f.ieee_le(x, y), f.ieee_eq(x, y), f.total_lt(x, y), f.is_nan(x), f.is_inf(x),
            f.is_zero(x), f.is_normal(x), f.is_subnormal(x), f.is_finite(x))
    return sum(1 << i for i, b in enumerate(bits) if b)


def to_integer(f, x, w, signed):
    """The integer of w bits, and bit w set when it is not the value (out of range, infinite, a NaN)."""
    lo, hi = (-(1 << (w - 1)), (1 << (w - 1)) - 1) if signed else (0, (1 << w) - 1)
    v = f.to_int('RTZ', x)
    exact = v is not None and lo <= v <= hi
    if v is None:
        v = 0 if f.is_nan(x) else lo if f.sign(x) else hi
    return min(max(v, lo), hi) % (1 << w) | (0 if exact else 1 << w)


def edge(r, f):
    """A pattern of f, mostly one where rounding is hard."""
    k = r.random()
    if k < .25:
        return r.choice([0, f.nzero, f.pinf, f.ninf, f.qnan, f.maxfin, f.maxfin | f.sign_mask, 1,
                         f.sign_mask | 1, 1 << f.f, (1 << f.f) - 1, f.from_int('RNE', 1)])
    if k < .5:
        exp, frac = r.randrange(1 << f.e), r.choice([0, 1, f.frac_mask, f.frac_mask - 1, 1 << (f.f - 1)])
    else:
        exp = min(max(f.bias + r.randint(-f.p - 2, f.p + 2), 0), (1 << f.e) - 1)
        frac = r.randrange(1 << f.f)
    return r.randrange(2) << (f.n - 1) | exp << f.f | frac


def pair_rows(task):
    """The rows of one two-operand operation, for one format and one mode."""
    op, m, i = task
    f = SMALL[i]
    g = {'rem': f.rem, 'classes': lambda x, y: classes(f, x, y)}.get(op) \
        or (lambda x, y: getattr(f, op)(MODES[m], x, y))
    return [(op, m, f, at, fnv((g(x, y) for x in range(at, at + BLOCK) for y in range(f.size)),
                               10 if op == 'classes' else f.n)) for at in range(0, f.size, BLOCK)]


def rows():
    tasks = [(op, m, i) for i in range(len(SMALL)) for op in BINARY for m in range(len(MODES))]
    tasks += [(op, 0, i) for i in range(len(SMALL)) for op in ('rem', 'classes')]
    # largest first, so that the processes end together
    order = sorted(range(len(tasks)), key=lambda k: -SMALL[tasks[k][2]].size)
    with multiprocessing.Pool(3) as pool:
        done = dict(zip(order, pool.map(pair_rows, [tasks[k] for k in order], 1)))
    for k in range(len(tasks)):
        yield from done[k]
    for f in SMALL:
        every = range(f.size)
        for m, mode in enumerate(MODES):
            yield 'sqrt', m, f, 0, fnv((f.sqrt(mode, x) for x in every), f.n)
            yield 'integral', m, f, 0, fnv((f.round_to_integral(mode, x) for x in every), f.n)
            for i, g in enumerate(SMALL):
                yield 'convert', m, f, i, fnv((g.convert(mode, x, f) for x in every), g.n)
            for w in range(1, 9):
                yield 'from_unsigned', m, f, w, fnv((f.from_int(mode, i) for i in range(1 << w)), f.n)
                yield 'from_signed', m, f, w, fnv(
                    (f.from_int(mode, i - (1 << w) if i >> (w - 1) else i) for i in range(1 << w)), f.n)
        for w in range(1, 9):
            yield 'to_unsigned', 0, f, w, fnv((to_integer(f, x, w, False) for x in every), w + 1)
            yield 'to_signed', 0, f, w, fnv((to_integer(f, x, w, True) for x in every), w + 1)
    f = SMALL[0]
    for m, mode in enumerate(MODES):
        for x in range(f.size):
            yield 'fma', m, f, x, fnv((f.fma(mode, x, y, z) for y in range(f.size) for z in range(f.size)), f.n)


def cases():
    r = random.Random(754)
    for f in WIDE:
        for op in BINARY + ('fma', 'sqrt', 'integral', 'rem', 'convert'):
            for _ in range(8 if op == 'rem' and f.e == 15 else 40):
                x, y, z, m = edge(r, f), edge(r, f), edge(r, f), r.randrange(5)
                mode, to = MODES[m], f
                if op in BINARY:
                    v = getattr(f, op)(mode, x, y)
                elif op == 'fma':
                    v = f.fma(mode, x, y, z)
                elif op == 'sqrt':
                    v = f.sqrt(mode, x)
                elif op == 'integral':
                    v = f.round_to_integral(mode, x)
                elif op == 'rem':
                    v = f.rem(x, y)
                else:
                    to = r.choice([g for g in WIDE if g is not f])
                    v = to.convert(mode, x, f)
                yield op, m, f, x, y, z, to, v


HEADER = '''// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Generated by tests/numeric_oracle/gen_float_tables.py from the exact
// reference tests/numeric_oracle/ieee_ref.py; do not edit by hand. The
// generator says what a row and a case hold.

#ifndef __IDNI__TAU__FLOAT_CORE_TABLES_H__
#define __IDNI__TAU__FLOAT_CORE_TABLES_H__

#include <cstdint>

namespace float_core_tables {

struct row {
	const char* op;
	int mode;
	int e, p;
	unsigned first;
	std::uint64_t hash;
};

inline constexpr row rows[] = {
'''


def main(argv):
    out = [HEADER]
    n = 0
    for op, m, f, x, h in rows():
        out.append('\t{"%s",%d,%d,%d,%d,0x%xu},\n' % (op, m, f.e, f.p, x, h))
        n += 1
    out.append('''};

// the patterns in hexadecimal
struct single {
	const char* op;
	int mode;
	int e, p;
	const char *x, *y, *z;
	int to_e, to_p;
	const char* result;
};

inline constexpr single cases[] = {
''')
    k = 0
    for op, m, f, x, y, z, to, v in cases():
        out.append('\t{"%s",%d,%d,%d,"%x","%x","%x",%d,%d,"%x"},\n' % (op, m, f.e, f.p, x, y, z, to.e, to.p, v))
        k += 1
    out.append('''};

} // namespace float_core_tables

#endif // __IDNI__TAU__FLOAT_CORE_TABLES_H__
''')
    text = ''.join(out)
    print('%d rows, %d cases, %d bytes' % (n, k, len(text)))
    if '--check' in argv:
        same = os.path.exists(OUT) and open(OUT).read() == text
        print('same' if same else 'DIFFERS: %s' % OUT)
        return 0 if same else 1
    with open(OUT, 'w') as fh:
        fh.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
