"""Helpers shared by the case groups: random terms in the strict syntax, and
deciding a text with the oracle."""

import random

import tauparse as P
from oracle_common.syntax import walk


BASES = ('bv[1]', 'bv[2]', 'sbf')
WIDE_BASES = ('bv[1]', 'bv[2]', 'bv[3]', 'sbf')


def decide(text, literal=False):
    text = P.annotate(text)
    return P.parse(text if literal else P.rewrite_orders(text)).decide()


def short(B):
    return B.replace('[', '').replace(']', '')


def consts_of(B):
    """Proper constants of the base B (as text), and its 0 and 1."""
    if B.startswith('bv['):
        m = int(B[3:-1])
        top = (1 << m) - 1
        if m == 1:
            return ['{1}:bv[1]']
        return ['{%d}:%s' % (v, B) for v in range(1, top)]
    if B == 'sbf':
        return ['{p}:sbf', '{q}:sbf', "{p & q'}:sbf", "{p | q}:sbf"]
    raise ValueError(B)


class Terms:
    """Random terms over given leaves, fully parenthesized.  A term never
    combines a subterm with itself or with its complement, and term(depth,
    need) depends, as a Boolean function of the leaves (constants counted as
    letters), on every leaf in `need` and is not constant."""

    def __init__(self, rng, leaves, consts=(), pconst=0.15, pneg=0.2):
        self.rng = rng
        self.leaves = list(leaves)
        self.consts = list(consts)
        self.pconst = pconst
        self.pneg = pneg

    def leaf(self):
        r = self.rng.random()
        if self.consts and r < self.pconst:
            t = ('L', self.rng.choice(self.consts))
        else:
            t = ('L', self.rng.choice(self.leaves))
        if self.rng.random() < self.pneg:
            t = ("'", t)
        return t

    def _ast(self, depth):
        if depth == 0 or self.rng.random() < 0.25:
            return self.leaf()
        op = self.rng.choice(['&', '|', '^', '&', '|'])
        a = self._ast(depth - 1)
        for _ in range(20):
            b = self._ast(depth - 1)
            if b != a and b != ("'", a) and a != ("'", b):
                break
        else:
            return a
        t = (op, a, b)
        if self.rng.random() < self.pneg:
            t = ("'", t)
        return t

    def term(self, depth, need=()):
        for _ in range(500):
            ast = self._ast(depth)
            if ast[0] == 'L' and depth > 0 and need:
                continue
            tt = truth(ast)
            if tt is None:
                continue
            table, names = tt
            if all(v == table[0] for v in table):
                continue
            if all(depends(table, names, leaf) for leaf in need):
                return render(ast)
        raise RuntimeError('no term depends on %s' % (need,))


def render(ast):
    if ast[0] == 'L':
        return ast[1]
    if ast[0] == "'":
        inner = ast[1]
        s = render(inner)
        if inner[0] == 'L' and (s[0] == '{' or ':' in s.split('(')[0]):
            return "(%s)'" % s
        return s + "'"
    return '(%s %s %s)' % (render(ast[1]), ast[0], render(ast[2]))


def truth(ast):
    names = list(dict.fromkeys(t[1] for t in walk(ast) if t[0] == 'L'))
    if len(names) > 12:
        return None
    n = len(names)

    def ev(a, env):
        if a[0] == 'L':
            v = a[1]
            if v == '0':
                return 0
            if v == '1':
                return 1
            return env[v]
        if a[0] == "'":
            return 1 - ev(a[1], env)
        x, y = ev(a[1], env), ev(a[2], env)
        return {'&': x & y, '|': x | y, '^': x ^ y}[a[0]]
    table = []
    for bits in range(1 << n):
        env = {nm: (bits >> i) & 1 for i, nm in enumerate(names)}
        table.append(ev(ast, env))
    return table, names


def depends(table, names, leaf):
    if leaf not in names:
        return False
    i = names.index(leaf)
    return any(v != table[bits ^ (1 << i)] for bits, v in enumerate(table))


def eq0(t):
    return '(%s = 0)' % t


def neq0(t):
    return '(%s != 0)' % t


def seeded(name):
    return random.Random('so-indep-' + name)
