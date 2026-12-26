#!/usr/bin/env python3
"""(r) Transformations bf<B>[n->k] and tuples by position. Each random sentence is
written twice: with transformations and tuples, and by hand with a function for each
value and an equation for each place. The oracle decides the second.

    python3 -I g_transformations.py [--count N] [--seed S] TAU [option ...]

asks TAU both texts of N sentences and compares its answers with the oracle's."""

import argparse
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import oracle as O  # noqa: E402
import tauparse as P  # noqa: E402
from common import consts_of, seeded  # noqa: E402

G = 'transformations'
TUPLE = 'X'     # the variable of the declared type P = {a:B, b:B}

# The functions of a sentence: name, number of arguments, number of values.
# Over bv[2] the oracle can count those of the first two.
SHAPES = [
    [('f', 1, 2)],
    [('f', 1, 3)],
    [('f', 2, 2)],
    [('f', 1, 2), ('g', 2, 1)],
    [('f', 2, 2), ('g', 1, 2)],
    [('f', 1, 2), ('g', 1, 2), ('h', 1, 1)],
]


ALGEBRAS = {'bv[1]': SHAPES, 'bv[2]': SHAPES[:2], 'sbf': SHAPES}


class TooLarge(Exception):
    pass


class Bounded(O.AtomlessEval):
    """Quantifier elimination that gives up on a disjunction of more than 100 clauses.
    A clause holds truth tables of up to 32 KB, and a change of quantifiers multiplies
    two disjunctions: without the bound a sentence of 16 symbols took 6 GB."""

    def _dedupe(self, cs):
        if len(cs) > 100:
            raise TooLarge
        return super()._dedupe(cs)


class Sentence:
    """A term is a pair: its text, and the list of its members written by hand."""

    def __init__(self, rng, B, funs):
        self.rng, self.B, self.funs = rng, B, funs
        self.elements = [(v, [v]) for v in rng.sample('xyz', rng.randint(1, 2))]
        self.point = (TUPLE, ['u1', 'u2'])
        self.consts = ['0', '1'] + consts_of(B)
        body, hand = self.formula(2)
        front = [('%s:bf<%s>[%d->%d]' % (f, B, n, k),
                  ['%s:bf<%s>[%d->1]' % (m, B, n) for m in self.members(f, k)])
                 for f, n, k in funs]
        front += [('%s:%s' % (v, B), ['%s:%s' % (v, B)]) for v, _ in self.elements]
        front += [(TUPLE + ':P', ['%s:%s' % (m, B) for m in self.point[1]])]
        rng.shuffle(front)
        self.text = 'type P = {a:%s, b:%s}. ' % (B, B)
        self.hand = ''
        for bound, by_hand in front:
            q = rng.choice(['ex', 'ex', 'all'])
            self.text += '%s %s ' % (q, bound)
            self.hand += ''.join('%s %s ' % (q, b) for b in by_hand)
        self.text += body
        self.hand += hand

    @staticmethod
    def members(f, k):
        return [f] if k == 1 else ['%s%d' % (f, i + 1) for i in range(k)]

    def apply(self, f, n, k, depth):
        parts = self.parts(n, depth - 1)
        args = ', '.join(t for t, _ in parts)
        if len(parts) > 1 and self.rng.random() < 0.3:
            args = '(%s)' % args
        hand = ','.join(m for _, ms in parts for m in ms)
        return '%s(%s)' % (f, args), ['%s(%s)' % (m, hand) for m in self.members(f, k)]

    def value(self, depth):
        """A term that is an element."""
        rng = self.rng
        one = [f for f in self.funs if f[2] == 1]
        r = rng.random()
        if depth > 0 and one and r < 0.4:
            return self.apply(*rng.choice(one), depth)
        if depth > 0 and r < 0.6:
            (a, [b]), (c, [d]), op = self.value(depth - 1), self.value(depth - 1), rng.choice('&|^')
            return '(%s %s %s)' % (a, op, c), ['(%s %s %s)' % (b, op, d)]
        if r < 0.7:
            c = rng.choice(self.consts)
            return c, [c]
        t, [m] = rng.choice(self.elements + [(TUPLE + '.a', self.point[1][:1]),
                                             (TUPLE + '.b', self.point[1][1:])])
        return (t + "'", [m + "'"]) if rng.random() < 0.3 else (t, [m])

    def tuple(self, w, depth):
        """A term with w > 1 members."""
        named = [f for f in self.funs if f[2] == w] if depth > 0 else []
        r = self.rng.random()
        if named and r < 0.6:
            return self.apply(*self.rng.choice(named), depth)
        if w == 2 and r < 0.75:
            return self.point
        first = self.rng.randint(1, w - 1)
        parts = self.parts(first, depth) + self.parts(w - first, depth)
        return '(%s)' % ', '.join(t for t, _ in parts), [m for _, ms in parts for m in ms]

    def parts(self, w, depth):
        """Terms with w members in all."""
        out = []
        while w:
            m = self.rng.randint(1, w)
            out.append(self.value(depth) if m == 1 else self.tuple(m, depth))
            w -= m
        return out

    def whole(self, n, k):
        """Functions of n arguments, not applied, with k values in all."""
        fits = [f for f in self.funs if f[1] == n and f[2] <= k]
        if not fits:
            return None
        f, _, m = self.rng.choice(fits)
        a = f, self.members(f, m)
        if m == k:
            return a
        b = self.whole(n, k - m)
        return b and ('(%s, %s)' % (a[0], b[0]), a[1] + b[1])

    def atom(self):
        rng = self.rng
        f, n, k = rng.choice([f for f in self.funs if f[2] > 1])
        if rng.random() < 0.15:
            a, b = (f, self.members(f, k)), self.whole(n, k)
        else:
            a, b = self.tuple(k, 2), self.tuple(k, 1)
        if not b or a == b or rng.random() < 0.15:
            c = rng.choice('01')
            b = c, [c] * len(a[1])
        op, join = ('=', ' && ') if rng.random() < 0.7 else ('!=', ' || ')
        return ('(%s %s %s)' % (a[0], op, b[0]),
                '(%s)' % join.join('(%s %s %s)' % (l, op, r) for l, r in zip(a[1], b[1])))

    def formula(self, depth):
        rng = self.rng
        if depth == 0 or rng.random() < 0.2:
            return self.atom()
        (a, b), (c, d) = self.formula(depth - 1), self.formula(depth - 1)
        op = rng.choice(['&&', '&&', '||', '->', '<->'])
        return '(%s %s %s)' % (a, op, c), '(%s %s %s)' % (b, op, d)

    def decide(self):
        """The oracle's answer, or None when it has too much to count or finds an
        equation of 0 and 1 alone, which has no type."""
        try:
            tree = P.parse(self.hand).tree
            if O.is_atomless(tree):
                return Bounded(tree).decide()
        except (P.TypeError_, TooLarge):
            return None
        return O.decide(tree) if O.cost(tree) <= 1000000 else None


def build(R):
    for B, shapes in ALGEBRAS.items():
        for funs in shapes:
            shape = '_'.join('%s%d%d' % f for f in funs)
            rng = seeded('transformations-%s-%s' % (B, shape))
            got = {}
            while len(got) < 2:
                s = Sentence(rng, B, funs)
                if all(re.search(r'\b%s\(' % f, s.text) for f, _, _ in funs):
                    got.setdefault(s.decide(), s)
                got.pop(None, None)  # not decided
            for r in (True, False):
                c = R.verdict(G, '%s_%s_%s' % (re.sub(r'\W', '', B), shape, 't' if r else 'f'),
                              got[r].text, 'the same by hand: ' + got[r].hand, expect=r,
                              how='the oracle for the text by hand')
                c.extra['by_hand'] = got[r].hand


def ask(tau, texts):
    """What Tau says to `sat` of each text: T, F, or its message."""
    out = subprocess.run(tau, input=''.join('sat %s\n' % t for t in texts) + 'q\n',
                         capture_output=True, text=True).stdout
    said = re.split(r'^(?:\[ %\d+ \] )?tau> ', out, flags=re.M)[1:]
    said += ['\nno answer'] * (len(texts) - len(said))
    verdict = [re.search(r'^%\d+: ([TF])$', s, re.M) for s in said]
    return [v[1] if v else s.partition('\n')[2].strip() for v, s in zip(verdict, said)]


def main():
    a = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--count', type=int, default=200)
    a.add_argument('--seed', default='1')
    a.add_argument('tau', nargs=argparse.REMAINDER)
    a = a.parse_args()
    rng, cases = seeded('transformations-' + a.seed), []
    while len(cases) < a.count:
        B = rng.choice(list(ALGEBRAS))
        s = Sentence(rng, B, rng.choice(ALGEBRAS[B]))
        if (r := s.decide()) is not None:
            cases.append((s, 'T' if r else 'F'))
    wrong = {'text': 0, 'hand': 0}
    for i in range(0, len(cases), 25):
        for which in wrong:
            texts = [getattr(s, which) for s, _ in cases[i:i + 25]]
            for t, said, (_, right) in zip(texts, ask(a.tau, texts), cases[i:i + 25]):
                if said != right:
                    wrong[which] += 1
                    print('right %s, said: %s\n    %s' % (right, said, t))
    print('%d sentences, %d of them true; wrong with transformations %d, by hand %d' % (
        len(cases), sum(r == 'T' for _, r in cases), wrong['text'], wrong['hand']))
    return 1 if any(wrong.values()) else 0


if __name__ == '__main__':
    sys.exit(main())
