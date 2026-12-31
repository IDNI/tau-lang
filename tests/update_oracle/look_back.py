"""One to three updates over rules that look back by other numbers of steps.

The judge knows no formula of Tau. At each step it tries every value of every
output: the newest rule has to hold, and an older one goes on holding where some
value left meets it too.
"""
import argparse
import sys
from pathlib import Path
from random import Random

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from oracle_common.repl import write
from oracle_common.syntax import stream

BITS, DEEPEST = 4, 2
VALUES = range(1 << BITS)
SUITE = Path(__file__).resolve().parents[1] / 'repl/regressions/updates_look_back.txt'
# Known faults: Tau answers these questions of the seed 540 otherwise today.
OPEN = {(540, 7), (540, 26), (540, 33)}
OPERATORS = {'&': lambda a, b: a & b, '|': lambda a, b: a | b,
             '^': lambda a, b: a ^ b, '+': lambda a, b: (a + b) % len(VALUES)}


class Rule:
    """`G (when -> left = right)`: @p left is an output now, the other side reads."""
    def __init__(self, rng, out, outputs, update):
        def read(earliest):
            name = rng.choice(outputs + ['i2'] * 2)
            # Another output of the same step would tie the two together.
            return name, rng.randint(name != 'i2', DEEPEST) if earliest is None else earliest
        self.out = out
        self.reads = [read(None) for _ in range(rng.randint(1, 2))]
        self.op = rng.choice(list(OPERATORS))
        self.constant = rng.choice(VALUES)
        # At one step in two or so an update says nothing.
        self.when = (rng.randint(0, DEEPEST), rng.choice(VALUES)) if update and rng.randrange(2) else None
        deepest = max(k for _, k in self.reads)
        # Before the run there is nothing to read. An update reads what was played.
        self.start = 0 if update else deepest
        self.unequal = update and rng.randrange(4) == 0

    def text(self):
        def at(name, k):
            return f'{stream(name, -k)}:bv[{BITS}]'
        def number(n):
            return f'{{ {n} }}:bv[{BITS}]'
        term = at(*self.reads[0])
        for r in self.reads[1:]:
            term = f'({term} {self.op} {at(*r)})'
        body = f'{at(self.out, 0)} {"!=" if self.unequal else "="} {term} {self.op} {number(self.constant)}'
        if self.when:
            body = f'{at("i2", self.when[0])} & {number(1)} = {number(self.when[1] & 1)} -> {body}'
        if self.start:
            body = f'[t >= {self.start}] -> {body}'
        return f'G ({body})'

    def allows(self, value, rows, now):
        """@p rows holds the steps played and the inputs of step @p now."""
        if now < self.start:
            return True
        if self.when and rows[now - self.when[0]]['i2'] & 1 != self.when[1] & 1:
            return True
        term = rows[now - self.reads[0][1]][self.reads[0][0]]
        for name, k in self.reads[1:]:
            term = OPERATORS[self.op](term, rows[now - k][name])
        return (value == OPERATORS[self.op](term, self.constant)) != self.unequal


def play(rules, facts, offers, inputs):
    """The rows of the run, or None where a step leaves the program a choice."""
    rows, force = [], list(rules)
    for now, i2 in enumerate(inputs):
        rows.append({'i2': i2})
        for rule in rules:
            out, left = rule.out, list(VALUES)
            for r in reversed([r for r in force if r.out == out]):
                left = [v for v in left if r.allows(v, rows, now)] or left
            if (out, now) in facts:
                left = [facts[out, now]]
            if len(left) != 1:
                return None
            rows[now][out] = left[0]
        force += offers.get(now, [])
    return rows


def draw(rng):
    """The lines of one question, or None where its answer is not one run."""
    outputs = ['o1', 'o2'][:rng.randint(1, 2)]
    rules = [Rule(rng, out, outputs, False) for out in outputs]
    # A rule that looks back leaves the first steps open: they get a value.
    facts = {(r.out, k): rng.choice(VALUES) for r in rules for k in range(r.start)}
    steps = rng.randint(6, 8)
    offers = {now: [Rule(rng, out, outputs, True)
                    for out in sorted(rng.sample(outputs, rng.randint(1, len(outputs))))]
              for now in rng.sample(range(DEEPEST - 1, steps - 2), rng.randint(1, 3))}
    inputs = [rng.choice(VALUES) for _ in range(steps)]
    rows = play(rules, facts, offers, inputs)
    if rows is None:
        return None
    # Some offer has to change something, or the question asks nothing.
    if rows == play(rules, facts, {}, inputs):
        return None
    typed = f'bv[{BITS}]'
    spec = ['G (u[t] = i1[t])', f'G (o9[t]:{typed} = i2[t]:{typed})', *(r.text() for r in rules),
            *(f'{out}[{k}]:{typed} = {{ {v} }}:{typed}' for (out, k), v in facts.items())]
    return ['right no no update was performed|the rule was not applied',
            *(f'right {out} ' + ' '.join(str(row[out]) for row in rows) for out in outputs),
            'input i2 ' + ' '.join(map(str, inputs)),
            '> i1 : tau := in console', f'> i2 : {typed} := in file("i2")',
            f'> run {steps} steps ' + ' && '.join(spec),
            *('> ' + (' && '.join(r.text() for r in offers[now]) if now in offers else 'F')
              for now in range(steps))]


def corpus(seed, count):
    rng, blocks = Random(seed), ['# Generated by tests/update_oracle/look_back.py; do not edit by hand.']
    while len(blocks) <= count:
        if lines := draw(rng):
            lines = ['open'] * ((seed, len(blocks)) in OPEN) + lines
            blocks.append(f'update_look_back_{seed}_{len(blocks):03}\n' + '\n'.join('\t' + l for l in lines))
    return '\n\n'.join(blocks) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seed', type=int, default=540)
    cli.add_argument('--count', type=int, default=40)
    cli.add_argument('--output', type=Path, default=SUITE)
    cli.add_argument('--check', action='store_true', help='compare, write nothing')
    args = cli.parse_args()
    sys.exit(write(args.output, corpus(args.seed, args.count), args.check, 'the same'))
