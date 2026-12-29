"""One-bit updates on infinite runs. No calls to Tau or to an LTL tool.

    python3 tests/update_oracle/judge.py 'G (o1[t]:bv[1] = o9[t-1]:bv[1])' o1=01

A column ends at the step offering the update. A missing column or a leading
dot means the stream did not exist. Supply all played values. This interface
has no encoding for a known but unread input or for discarded history.
"""
import argparse
from itertools import product
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from oracle_common.syntax import fold
from temporal_oracle.finite_traces import Parser, Judge, Unread, parts
from temporal_oracle.game_oracle import (is_input, tc_holds, explore_limited,
                                         has_accepting_cycle, zielonka, Undecided)

TAKEN, HISTORY, IMPOSSIBLE = 'taken', 'history', 'no program'
PAST = ('O', 'H', 'S')
FUTURE = ('G', 'F')
BOOL = ('&&', '||', '!', '->', '<->', '?:')
LIMIT = 4096


class Reader(Parser):
    """Reuse the independent finite-trace reader's syntax, never its time rules."""
    bound = False

    def prefix(self):
        clock = re.match(r'\s*\[\s*run\s*(<=|>=|!=|=|<|>)\s*(\d+)\s*\]', self.s[self.i:])
        if clock:
            self.i += clock.end()
            return ('run', clock[1], int(clock[2]))
        if self.peek()[1] in ('ex', 'all'):
            quant = self.take()[1]
            self.take('x')
            if self.bound or self.typed() != ('bv', 1):
                raise Unread('only x:bv[1]')
            self.bound = True
            try:
                body = super().formula()
            finally:
                self.bound = False
            if any(g[0] in PAST + FUTURE for g in parts(body)):
                raise Unread('quantifier around time')
            return ('quant', quant, body)
        return super().prefix()

    def tatom(self):
        if self.bound and self.peek()[1] == 'x':
            self.take()
            self.types['x'] = ('bv', 1)
            return ('uc', 'x')  # Judge.term looks up the current binding
        return super().tatom()

    def formula(self):
        guard = super().formula()
        if self.peek()[1] != '?':
            return guard
        self.take()
        yes = self.formula()
        self.take(':')
        return ('?:', guard, yes, self.formula())


def statements(f):
    """Boolean combinations of G, F and questions at the initial step."""
    if f[0] in BOOL:
        return (f[0], *(statements(c) for c in f[1:]))
    body = f[1] if f[0] in FUTURE else f
    if any(g[0] in FUTURE for g in parts(body)):
        raise Unread('nested future operator')
    # README: "its time t must stand under a temporal operator".
    if f[0] not in FUTURE + PAST and any(g[0] in ('t', 'con', 'run') for g in parts(f)):
        raise Unread('free time')
    # README: "There is no implicit always."
    return f if f[0] in FUTURE else ('initial', f)


class Update(Judge):
    def __init__(self, text, past, definitions=()):
        # README: "Tau writes out a call before checking an argument that reads back."
        # One-argument predicates applied to a stream read, with no recursive calls.
        offers = [text] if isinstance(text, str) else list(text)
        types, formulas = {}, []
        # README. Read either a meet on u, a meet of
        # braced values, or a top-level intersection of specifications.
        for item in offers:
            meet = re.fullmatch(r'\{\s*(.*?)\s*\}:tau\s*&\s*\{\s*(.*?)\s*\}:tau', item)
            operands = meet.groups() if meet else item.split('&&&')
            for offer in operands:
                for definition in definitions:
                    name, body = definition.split('(x:bv[1]) := ')
                    pattern = rf'\b{re.escape(name)}\((\w+\[[^]]+\]:bv\[1\])\)'
                    offer = re.sub(pattern, lambda m: '(' + re.sub(r'\bx\b', m[1], body) + ')', offer)
                reader = Reader(offer, types)
                formulas.append(reader.formula())
                if reader.peek()[0]:
                    raise Unread('trailing text ' + offer[reader.i:])
        # README: "{ A }:tau & { B }:tau is the update A && B".
        super().__init__(statements(fold('&&', formulas)), types)
        if not past or any(bit not in (0, 1) for row in past for bit in row.values()):
            raise Unread('supply a nonempty played run of bits')
        if any(ty != ('bv', 1) for ty in self.types.values()):
            raise Unread('only bv[1]')
        nodes = list(parts(self.f))
        if any(f[0] in ('U', 'R', 'W', 'Tr', '^^', '<-', 'spec', '+', '-', '*')
               or (f[0] == 'uc' and f[1] != 'x')
               or (f[0] == 'val' and f[1] not in (0, 1)) for f in nodes):
            raise Unread('outside the one-bit update fragment')
        self.atoms = [f for f in nodes if f[0] == 'cmp']
        if any(f[1] not in ('=', '!=') for f in self.atoms):
            raise Unread('only equality and inequality')
        reads = [f for f in nodes if f[0] == 'io']
        offsets = [0] + [f[2][1] for f in reads if f[2][0] == 't']
        fixed = [f[2][1] for f in reads if f[2][0] == 'k']
        if max(fixed, default=0) > 0:
            raise Unread('fixed future step')
        self.keep_zero = 0 in fixed
        self.delay = max(offsets)
        self.window = self.delay - min(offsets)
        # Once the earliest relative read is in the update and the last
        # clock threshold is past, the exact date can no longer matter.
        clocks = [g[2] for g in nodes if g[0] in ('con', 'run')]
        self.cap = self.delay + max(1, -min(offsets) + int(self.keep_zero),
                                    1 + max(clocks, default=0))
        if self.cap > 16 or len(self.names) > 4 or len(past) > 8:
            raise Undecided('outside the small trace budget')
        # README: "its step 0", "run counts from the start of the run",
        # "o1[-1] is the value of the step that wrote the update."
        self.past = dict(enumerate(past, -len(past)))
        self.warm = -len(past) if any(g[0] in PAST for g in nodes) else 0
        # One slot per occurrence. Slot zero is the whole prefix's answer.
        regs = [g for g in nodes if g[0] in PAST + FUTURE + ('initial',)]
        self.slot = {id(g): i for i, g in enumerate(regs, 1)}
        self.blank = (False, *(g[0] in ('H', 'G') for g in regs))
        self.inputs = self.steps([n for n in self.names if is_input(n)])
        self.outputs = self.steps([n for n in self.names if not is_input(n)])

    def comparison(self, f, trace, t):
        """A missing comparison gets a key before either term is evaluated."""
        missing = []
        for read in parts(f):
            if read[0] == 'io':
                _, name, (base, offset), star = read
                step = (t if base == 't' else 0) + offset
                if name not in trace.get(step, {}):
                    missing.append(star)
        # README: "each comparison is true or false there on its
        # own, as it is written." Even x=x and x&0=0. The parser constructs
        # a distinct tuple for each occurrence, kept alive by self.f.
        if False in missing:
            return id(f)
        # README: only weak reads missing.
        if missing:
            return f[1] == '='
        return None

    def tick(self, previous, trace, t, keys, choices):
        """Read one formula step, including every arm of a conditional."""
        now = list(previous)

        def at(f):
            op = f[0]
            if op == 'cmp':
                key = keys[id(f)]
                if isinstance(key, bool):
                    return key
                if key is not None:
                    return choices[key]
                a, b = (self.term(x, trace, t, ('bv', 1)) for x in f[2:])
                return (a == b) == (f[1] == '=')
            if op in ('run', 'con'):
                return tc_holds(f[1], t + (len(self.past) if op == 'run' else 0), f[2])
            if op == 'quant':
                answers = []
                for bit in (0, 1):
                    self.consts['x'] = bit
                    answers.append(at(f[2]))
                del self.consts['x']
                return (any if f[1] == 'ex' else all)(answers)
            if op == 'T1':
                return True
            args = [at(child) for child in f[1:]]
            a = args[0]
            if op == '!': return not a
            if op == '&&': return a and args[1]
            if op == '||': return a or args[1]
            if op == '->': return not a or args[1]
            if op == '<->': return a == args[1]
            if op == '?:': return args[1] if a else args[2]
            # README: "A past operator in an update ...
            # reads the steps the run played before it". Fold each step
            # once. Revisiting it through an outer operator reuses its bit.
            i = self.slot[id(f)]
            old = previous[i]
            if op == 'O': now[i] = old or a
            elif op == 'H': now[i] = old and a
            elif op == 'S': now[i] = args[1] or (a and old)
            elif op == 'initial' and t == 0: now[i] = a
            elif op == 'G' and t >= 0: now[i] = old and a
            elif op == 'F' and t >= 0: now[i] = old or a
            return now[i]

        now[0] = at(self.f)
        return tuple(now)

    def advance(self, state, row):
        """Extend both readings of one trace, or just its all-false reading."""
        n, tail, zero, base, other = state
        if n == 0 and self.keep_zero:
            zero = row
        rows = tail + (row,)
        tail = rows[-self.window:] if self.window else ()
        head = (min(n + 1, self.cap), tail, zero)
        # README: "o1[t+1] ... the next output". Wait for that row,
        # without giving its input to the player choosing today's output.
        if n < self.delay:
            yield (*head, base, other)
            return
        trace = self.past.copy()
        if zero is not None:
            trace[0] = dict(zero)
        for j, bits in enumerate(rows, n + 1 - len(rows)):
            trace[j] = dict(bits)
        last = n - self.delay
        alternatives = {other}
        for t in range(self.warm if last == 0 else last, last + 1):
            keys = {id(f): self.comparison(f, trace, t) for f in self.atoms}
            free = list(dict.fromkeys(k for k in keys.values() if k is not None and type(k) is not bool))
            if len(free) > 6:
                raise Undecided('too many independent choices at one step')
            base = self.tick(base, trace, t, keys, dict.fromkeys(free, False))
            if other is not None:
                # README: "at each step ... one truth value of its own,
                # the same wherever a temporal operator visits that step."
                alternatives = {self.tick(prev, trace, t, keys, dict(zip(free, bits)))
                                for prev in alternatives for bits in product((False, True), repeat=len(free))}
        for flags in sorted(alternatives):
            yield (*head, base, flags)

    def depends(self):
        # README: "no choice of these values changes its truth on any
        # trace". Two choices disagree iff one disagrees with all-false.
        # Both readings see the SAME inputs and outputs, even losing ones.
        def moves(state):
            for inp, out in product(self.inputs, self.outputs):
                yield from self.advance(state, tuple((inp | out).items()))

        initial = (0, (), None, self.blank, self.blank)
        nodes, _, edges = explore_limited(initial, moves, LIMIT)
        # G can only fall, F only rise, and initial freezes at zero. Thus
        # every cycle already gives the final truth for its infinite loop.
        return has_accepting_cycle(range(len(nodes)), dict(enumerate(edges)),
                                   lambda i: nodes[i][3][0] != nodes[i][4][0])

    def judge(self, steps=1, inputs=()):
        """Status and forced outputs, optionally for a supplied input prefix."""
        if self.depends():
            return HISTORY, []
        # README: "One program must be able to meet it ... for
        # every future input sequence." "At each step the environment
        # chooses the inputs first." Each row consumes two turns.
        def turns(vertex):
            state, given = vertex
            if given is None:
                for i in range(len(self.inputs)):
                    yield state, i
            else:
                for out in self.outputs:
                    row = self.inputs[given] | out
                    following, = self.advance(state, tuple(row.items()))
                    yield following, None

        start = ((0, (), None, self.blank, None), None)
        nodes, _, edges = explore_limited(start, turns, LIMIT)
        pred = [[] for _ in nodes]
        for i, targets in enumerate(edges):
            for j in targets:
                pred[j].append(i)
        player = [int(given is None) for _, given in nodes]
        priority = [int(not state[3][0]) for state, _ in nodes]
        won, _, _ = zielonka(len(nodes), edges, pred, player, priority)
        if 0 not in won:
            return IMPOSSIBLE, []
        forced, reachable = [], {0}
        # A finite prefix of winning moves extends by switching to a
        # winning strategy at its end. Only here may we use the file.
        for t in range(steps):
            given = inputs[t] if t < len(inputs) else {}
            plays = [(out, w) for v in reachable
                     for inp, u in zip(self.inputs, edges[v]) if given.items() <= inp.items()
                     for out, w in zip(self.outputs, edges[u]) if w in won]
            if not plays:
                raise Unread('supply only input bits read by the update')
            common = set.intersection(*(set(out.items()) for out, _ in plays))
            forced.append(dict(sorted(common)))
            reachable = {w for _, w in plays}
        return TAKEN, forced


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('text')
    cli.add_argument('columns', nargs='+', help='e.g. o1=010 o9=..1')
    cli.add_argument('--meet', action='append', default=[])
    cli.add_argument('--define', action='append', default=[])
    cli.add_argument('--steps', type=int, default=1)
    args = cli.parse_args()
    columns = dict(s.split('=') for s in args.columns)
    if len({len(s) for s in columns.values()}) != 1 or any(
            not re.fullmatch(r'\.*[01]*', s) for s in columns.values()):
        cli.error('columns must have equal length and only leading gaps')
    run = [{n: int(s[i]) for n, s in columns.items() if s[i] != '.'}
           for i in range(len(next(iter(columns.values()))))]
    try:
        status, forced = Update([args.text] + args.meet, run, args.define).judge(args.steps)
        print(status, forced)
    except (Unread, Undecided) as error:
        cli.error(str(error))
