"""One-bit updates on infinite runs. No calls to Tau or to an LTL tool.

    python3 tests/update_oracle/judge.py 'G (o1[t]:bv[1] = i2[t-1]:bv[1])' o1=01 'i2=1?'

A column ends at the step offering the update. A missing column or a leading
dot means the stream did not exist. A question mark is an unread input.
Supply the bits actually played. --keep discards older values, 0 keeps all.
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

TAKEN, HISTORY, UNREAD, IMPOSSIBLE = 'taken', 'history', 'unread', 'no program'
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
    def __init__(self, text, past, definitions=(), *, keep=32):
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
        # README: `{ A }:tau & { B }:tau` is the update `A && B`.
        super().__init__(statements(fold('&&', formulas)), types)
        if keep < 0 or not past or any(bit not in (0, 1) and not (bit is None and is_input(name))
                                       for row in past for name, bit in row.items()):
            raise Unread('supply a nonempty run of bits, None for unread inputs, keep >= 0')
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
        # A previous row needs only the columns still reachable by a
        # shifted read. For instance, a delayed copy stores no old copies.
        self.lags = {name: 0 for name in self.names}
        for _, name, (base, offset), _ in reads:
            if base == 't':
                self.lags[name] = max(self.lags[name], self.delay - offset)
        self.window = max(self.lags.values(), default=0)
        # Once the earliest relative read is in the update and the last
        # clock threshold is past, the exact date can no longer matter.
        clocks = [g[2] for g in nodes if g[0] in ('con', 'run')]
        self.cap = self.delay + max(1, -min(offsets) + int(self.keep_zero),
                                    1 + max(clocks, default=0))
        if self.cap > 16 or len(self.names) > 4 or len(past) > 64:
            raise Undecided('outside the small trace budget')
        # README: "its step 0", "run counts from the start of the run",
        # "o1[-1] is the value of the step that wrote the update."
        self.past = dict(enumerate(past, -len(past)))
        self.warm = -len(past) if any(g[0] in PAST for g in nodes) else 0
        # README: a run keeps the values of its last `revision-history-steps`
        # steps, with 0 of every step. A key absent
        # from a row never existed. A present key names ONE sample, even
        # when several comparisons, offsets or past operators ask for it.
        self.hidden = {(t, name) for t, row in self.past.items() for name, bit in row.items()
                       if bit is None or (keep and t < -keep)}
        needed = set()
        for _, name, (base, offset), star in reads:
            if not star:
                dates = range(self.warm + offset, 0) if base == 't' else (offset,)
                needed.update((t, name) for t in dates if t < 0)
        self.gaps = any(name not in self.past.get(t, {}) for t, name in needed)
        hidden = sorted(self.hidden & needed)
        if len(hidden) > 8:
            raise Undecided('too many unknown samples')
        self.unread = [key for key in hidden if self.past[key[0]][key[1]] is None]
        self.dropped = [key for key in hidden if key not in self.unread]
        for t, name in self.dropped:
            self.past[t] = dict(self.past[t], **{name: 0})
        # One slot per occurrence. Slot zero is the whole prefix's answer.
        regs = [g for g in nodes if g[0] in PAST + FUTURE + ('initial',)]
        self.slot = {id(g): i for i, g in enumerate(regs, 1)}
        self.blank = (False, *(g[0] in ('H', 'G') for g in regs))
        self.inputs = self.steps([n for n in self.names if is_input(n)])
        self.outputs = self.steps([n for n in self.names if not is_input(n)])

    @staticmethod
    def completions(past, samples):
        """One bit per (date, stream) for the entire infinite continuation."""
        for bits in product((0, 1), repeat=len(samples)):
            trace = past.copy()
            for (t, name), bit in zip(samples, bits):
                trace[t] = dict(trace[t], **{name: bit})
            yield trace

    def comparison(self, f, trace, t):
        """A missing comparison gets a key before either term is evaluated."""
        missing = []
        for read in parts(f):
            if read[0] == 'io':
                _, name, (base, offset), star = read
                step = (t if base == 't' else 0) + offset
                if name not in trace.get(step, {}) or (star and (step, name) in self.hidden):
                    missing.append(star)
        # README: each written comparison is true or false there on its
        # own. Even x=x and x&0=0. The parser constructs
        # a distinct tuple for each occurrence, kept alive by self.f.
        if False in missing:
            return id(f)
        # README: a star makes the comparison true there, and `!=`, its
        # negation, false. Guessing a bit never makes it available.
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
            # README: a past operator in an update reads the steps the
            # run played before it. Fold each step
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

    def advance(self, state, row, past, other_past=None):
        """Extend both readings of one trace, or just its all-false reading."""
        n, tail, zero, base, other = state
        if n == 0 and self.keep_zero:
            zero = row
        rows = tail + (row,)
        # README: "o1[t+1] ... the next output". Wait for that row,
        # without giving its input to the player choosing today's output.
        # Replaying the past can still use every column of these rows.
        if n < self.delay:
            yield (n + 1, rows, zero, base, other)
            return
        tail = tuple(tuple((name, bit) for name, bit in bits if self.lags[name] >= age)
                     for age, bits in enumerate(reversed(rows), 1) if age <= self.window)[::-1]
        head = (min(n + 1, self.cap), tail, zero)
        trace = past.copy()
        for j, bits in enumerate(rows, n + 1 - len(rows)):
            trace[j] = dict(bits)
        if zero is not None:
            trace[0] = dict(zero)
        if other is not None:
            # Both completions have the same gaps and the same future.
            alternate = trace | other_past
        last = n - self.delay
        alternatives = {other}
        for t in range(self.warm if last == 0 else last, last + 1):
            keys = {id(f): self.comparison(f, trace, t) for f in self.atoms}
            free = list(dict.fromkeys(k for k in keys.values() if k is not None and type(k) is not bool))
            if len(free) > 6:
                raise Undecided('too many independent choices at one step')
            base = self.tick(base, trace, t, keys, dict.fromkeys(free, False))
            if other is not None:
                # README: at each step one truth value of its own, the
                # same wherever a temporal operator visits that step.
                alternatives = {self.tick(prev, alternate, t, keys, dict(zip(free, bits)))
                                for prev in alternatives for bits in product((False, True), repeat=len(free))}
        for flags in sorted(alternatives):
            yield (*head, base, flags)

    def nonempty(self):
        """Whether the value has a program after some past, as a comparison asks.

        README, Comparing updates: a value that is compared can begin after any past,
        the empty one included. The clock `run` and the past operators see that past,
        and each sample before it is one unknown bit. A past longer than the clocks
        and the lookbacks of the value tells it nothing new.
        """
        reads = [(name, base, offset) for _, name, (base, offset), _ in
                 (f for f in parts(self.f) if f[0] == 'io')]
        looks_back = any(f[0] in PAST for f in parts(self.f))
        clocks = [f[2] for f in parts(self.f) if f[0] == 'run']
        longest = max([0, *(c + 1 for c in clocks), *([2] * looks_back)]) + max(
            [0, *(-offset for _, _, offset in reads)]) * (looks_back and bool(clocks))
        for n in range(longest + 1):
            self.past, self.warm = dict.fromkeys(range(-n, 0), {}), -n if looks_back else 0
            before = sorted({(date, name) for name, base, offset in reads
                             for t in (range(self.warm, self.window + 1) if base == 't' else (0,))
                             for date in (t + offset,) if date < 0})
            rows = {t: {} for t in range(min((t for t, _ in before), default=0), 0)}
            seen = set()
            for past in self.completions(rows, before):
                if not self.delay:
                    # Nothing but the operators' memory and the samples in reach is left of a past.
                    flags = self.blank
                    for t in range(self.warm, 0):
                        keys = {id(f): self.comparison(f, past, t) for f in self.atoms}
                        flags = self.tick(flags, past, t, keys, {})
                    key = flags, tuple(past[t][name] for t, name in before
                                       if any(t >= offset for s, _, offset in reads if s == name))
                    if key in seen:
                        continue
                    seen.add(key)
                if self.game([past], 0, ())[0] == TAKEN:
                    return True
        return False

    def depends(self, past, alternate):
        # README: refused where a choice of these values changes its truth
        # on some trace. Two choices disagree iff one disagrees with all-false.
        # Both readings see the SAME inputs and outputs, even losing ones.
        def moves(state):
            for inp, out in product(self.inputs, self.outputs):
                yield from self.advance(state, tuple((inp | out).items()), past, alternate)

        initial = (0, (), None, self.blank, self.blank)
        nodes, _, edges = explore_limited(initial, moves, LIMIT)
        # Every cycle gives the final truth of its infinite loop.
        return has_accepting_cycle(range(len(nodes)), dict(enumerate(edges)),
                                   lambda i: nodes[i][3][0] != nodes[i][4][0])

    def judge(self, steps=1, inputs=()):
        """Status and forced outputs, optionally for a supplied input prefix."""
        histories = list(self.completions(self.past, self.unread))
        # README: "An update is refused if it depends on an older step."
        # Hold the unread inputs fixed and compare with all-zero discarded
        # bits and all-false missing comparisons on the very same trace.
        if self.gaps or self.dropped:
            for past in histories:
                for alternate in self.completions(past, self.dropped):
                    if self.depends(past, alternate):
                        return HISTORY, []
        result = self.game(histories, steps, inputs)
        if result[0] == IMPOSSIBLE and self.unread:
            # Distinguish a requirement impossible even with full knowledge
            # from a refusal caused by the need for one common answer.
            if any(self.game([past], 0, ())[0] == TAKEN for past in histories):
                return UNREAD, []
        return result

    def game(self, histories, steps, inputs):
        # README: one program must be able to meet the update for every
        # future input sequence. At each step the environment chooses the
        # inputs first, so each row consumes two turns. An input at a step
        # that did not read it can have had any value, and a rule that looks
        # back at it is asked for each of them.
        # Choose ONE output and advance every possible past with it. Keep
        # each past's own goal and operator bits until the whole formula
        # is evaluated. Different pasts may meet a goal on different dates.
        def turns(vertex):
            states, given = vertex
            if given is None:
                for i in range(len(self.inputs)):
                    yield states, i
            else:
                for out in self.outputs:
                    row = tuple((self.inputs[given] | out).items())
                    following = []
                    for state, past in zip(states, histories):
                        successor, = self.advance(state, row, past)
                        following.append(successor)
                    yield tuple(following), None

        start = (((0, (), None, self.blank, None),) * len(histories), None)
        nodes, _, edges = explore_limited(start, turns, LIMIT)
        pred = [[] for _ in nodes]
        for i, targets in enumerate(edges):
            for j in targets:
                pred[j].append(i)
        player = [int(given is None) for _, given in nodes]
        priority = [int(not all(state[3][0] for state in states)) for states, _ in nodes]
        won, _, _ = zielonka(len(nodes), edges, pred, player, priority)
        if 0 not in won:
            return IMPOSSIBLE, []
        forced, reachable = [], {0}
        # A finite prefix of winning moves extends to a winning play. Only here may the supplied input prefix be used.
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
    cli.add_argument('columns', nargs='+', help='e.g. o1=010 o9=..1 i2=?0?')
    cli.add_argument('--keep', type=int, default=32)
    cli.add_argument('--meet', action='append', default=[])
    cli.add_argument('--define', action='append', default=[])
    cli.add_argument('--steps', type=int, default=1)
    args = cli.parse_args()
    columns = dict(s.split('=') for s in args.columns)
    if len({len(s) for s in columns.values()}) != 1 or any(
            not re.fullmatch(r'\.*[01?]*', s) for s in columns.values()):
        cli.error('columns must have equal length and only leading gaps')
    run = [{n: None if s[i] == '?' else int(s[i]) for n, s in columns.items() if s[i] != '.'}
           for i in range(len(next(iter(columns.values()))))]
    try:
        update = Update([args.text] + args.meet, run, args.define, keep=args.keep)
        status, forced = update.judge(args.steps)
        print(status, sorted({name for _, name in update.unread}) if status == UNREAD else forced)
    except (Unread, Undecided) as error:
        cli.error(str(error))
