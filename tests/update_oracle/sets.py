"""Write tests/repl/regressions/sets_judged.txt:

    python3 -B tests/update_oracle/sets.py [--seed N]

Only the other independent Python oracles are imported. There is no Tau,
build tree, previous corpus, reference verdict or external solver as input.

Columns a,b,c are specifications. Each nonempty Venn cell is a bit string
telling which columns ONE program realizes. For instance 100 witnesses a
failure of a <= b | c. Complement flips membership AFTER all inputs have
been considered. There are two ways to obtain the cells below.

* Generate bounded questions with upper guards on G (or a timeless
  operand), deadlines on F and on the right of strong U. Past operators see
  only the prefix up to their date. On infinite traces the last guarded date plus the furthest forward read decides them.
* For unbounded goals try each proposed cell by a parity game and searches
  for infinite paths in its winning region. See infinite_cells.

A program can read inputs absent from the question (README, Values of type
tau). Fixing all such input sequences gives a strategy on visible inputs.
The original membership vector is the intersection of those vectors.
Conversely any finite nonempty family can be selected by unused input bits
at step zero. This argument works only WITHIN one choice of constants and
one past. The choice itself can then range over all possibilities.

The algebra is atomless even where the prefix has only one possible table.
A fresh output splits any nonempty cell. Use the independent atomless
decider with exactly the inhabited cells as its starting partition.
"""
import argparse
from itertools import product
from pathlib import Path
from random import Random
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from operators_oracle import oracle as algebra
from oracle_common.repl import Quota, write
from oracle_common.syntax import SPELL, fold
from temporal_oracle import game_oracle as game
from temporal_oracle.finite_traces import Parser, Judge, parts
from update_oracle.judge import Update, HISTORY, IMPOSSIBLE, TAKEN

SEED = 30122026
BITS = (0, 1)
VERBS = ('sat', 'valid', 'n', 'realizable', 'unrealizable')
I, O, C = 'i2[t]:bv[1]', 'o2[t]:bv[1]', '<:c>:bv[1]'
CONSOLE = 'i1:tau := in console'
FILE = 'i2:bv[1] := in file("i2")'


class Prefix(Judge):
    # Judge.atom treats out-of-range dates as finite-trace boundaries.
    # Here every read must be present in the shared dictionary, even -1.
    def atom(self, f, trace, t):
        _, op, left, right = f
        if op not in ('=', '!='):
            raise ValueError(f)
        rows = self.past | trace
        return (self.term(left, rows, t, ('bv', 1)) ==
                self.term(right, rows, t, ('bv', 1))) == (op == '=')


# While a question is chosen, no step comes before a value. Its answer is then worked out with
# every past, so what a comparison asks decides the answers of the file and never its questions.
choosing = False


def drawn(make, rng):
    """The answer from step 0 alone and the row of the question that @p make draws, or None."""
    global choosing
    state, choosing = rng.getstate(), True
    first = make(rng)
    choosing = False
    if first is None:
        return None
    rng.setstate(state)
    return first[1], make(rng)


def dated(f, n):
    """The formula @p f of date n written for date 0: its clock and its fixed reads move."""
    if not isinstance(f, tuple):
        return f
    if f[0] == 'con':
        return ('con', f[1], f[2] + n)
    if f[0] == 'io' and f[2][0] != 't':
        return ('io', f[1], (f[2][0], f[2][1] + n), *f[3:])
    return tuple(dated(g, n) for g in f)


def bounded_cells(texts, past=None, asked=False):
    """Sets of possible membership masks at each node of the input tree.

    Without @p past the values are compared: they begin after any past, the empty one
    included, and a past operator sees it. No past of more than three steps leaves an
    operator here in a state that a shorter one does not, and two are enough where the
    operator reads ahead. A specification that is itself @p asked starts at step 0.
    """
    formulas, types = [], {}
    for text in texts:
        p = Parser(text.replace('[]', 'G').replace('<>', 'F'), types)
        formula = p.formula()
        if p.peek()[0]:
            raise ValueError(text)
        formulas.append(formula)
    operators = [f for f in parts(fold('&&', formulas)) if f[0] in ('O', 'H', 'S')]
    ahead = any(g[0] in 'GFURW' or g[0] == 'io' and g[2][0] == 't' and g[2][1] > 0
                for f in operators for g in parts(f))
    longest = 0 if past is not None or asked or choosing or not operators else 2 if ahead else 3
    cells = set()
    for n in range(longest + 1):
        cells |= cells_after(n, formulas, types, past, ahead)
    return frozenset(cells)


def cells_after(n, formulas, types, past, ahead):
    """The cells of @p formulas asked at date n, after n steps that the outputs and the
    inputs filled in any way. Of two pasts with which every operator stands the same and
    that end alike one is enough, unless an operator reads @p ahead."""
    if n:
        formulas = [('F', ('&&', ('con', '=', n), dated(f, n))) for f in formulas]
    columns = [Prefix(f, types) for f in formulas]
    nodes = list(parts(fold('&&', formulas)))
    constants = sorted({f[1] for f in nodes if f[0] == 'uc'})
    reads = [(f[1], *f[2]) for f in nodes if f[0] == 'io']
    # Live calls here use only direct reads of already played samples.
    # Update handles gaps and past operators over the played prefix.
    names = sorted({name for name, _, _ in reads})
    old = sorted({(name, j) for name, kind, i in reads
                  for j in (range(i, 0) if kind == 't' else [i]) if j < 0}
                 | {(name, j) for name in names for j in range(n)})
    history = {} if past is None else dict(enumerate(past, -len(past)))
    if past is not None:
        old = []
    end = max(f[2] + (f[1] != '<') for f in nodes if f[0] == 'con')
    horizon = max([end] + [i + (end if k == 't' else 1) for _, k, i in reads])
    inputs, outputs = (columns[0].steps([n for n in names if n.startswith(d)])
                       for d in ('i', 'o'))
    full = (1 << len(columns)) - 1
    rows, met = {}, set()
    memory = [Prefix(('F', ('&&', ('con', '=', n - 1), f)), types)
              for f in nodes if n and not ahead and f[0] in ('O', 'H', 'S')]
    reach = n + min([0, *(i for _, kind, i in reads if kind == 't')])

    def tables(t):
        if t == horizon:
            return {sum(1 << i for i, col in enumerate(columns) if col.holds(rows))}
        choices = {full}
        for inp in inputs:
            branch = set()
            for out in outputs:
                rows[t] = inp | out
                branch.update(tables(t + 1))
            choices = {a & b for a in choices for b in branch}
        return choices

    cells = set()
    for bits in product(BITS, repeat=len(constants) + len(old)):
        for col in columns + memory:
            col.consts = dict(zip(constants, bits))
            col.past = history
        rows.clear()
        for (name, j), bit in zip(old, bits[len(constants):]):
            (rows if j >= 0 else history).setdefault(j, {})[name] = bit
        if memory:
            fixed = {(name, i) for name, kind, i in reads if kind != 't'}
            state = (bits[:len(constants)], *(f.holds(rows) for f in memory),
                     *(bit for key, bit in zip(old, bits[len(constants):])
                       if key[1] >= reach or key in fixed))
            if state in met:
                continue
            met.add(state)
        # Intersections of any nonempty subfamily, never the empty meet.
        available = set()
        for mask in tables(n):
            available.update({mask} | {mask & other for other in available})
        cells.update(tuple(mask >> i & 1 for i in range(len(columns))) for mask in available)
    return cells


def can_break(pg, positive, negative):
    """A path staying winnable must itself satisfy positive, even for GF."""
    joint = game.Spec(('and', positive, ('not', negative)), pg.spec.ins, pg.spec.outs)
    nba = game.gpvw(joint.future)

    def edges(node):
        if node is None:
            for q in nba.init:
                yield 0, joint.initial(), q
            return
        v, window, q = node
        for inp, u in enumerate(pg.succs[v]):
            for out, w in pg.sys_moves(u):
                nxt, letter = joint.step(window, joint.letter_bits(inp, out))
                for r in ((q,) if letter is None else nba.succ(q, letter)):
                    yield w, nxt, r

    nodes, _, adj = game.explore_limited(None, edges, 8192)
    return game.has_accepting_cycle(range(1, len(nodes)), dict(enumerate(adj)),
                                    lambda i: nodes[i][2] in nba.acc)


def infinite_cells(texts):
    """Decides each proposed cell by a parity game, and each excluded column by a search for an accepting path (see the module docstring).
    """
    formulas = [game.parse(s) for s in texts]
    names = sorted(set().union(*(game.streams(f) for f in formulas)))
    ins = [s for s in names if game.is_input(s)]
    outs = [s for s in names if s not in ins]
    cells = set()
    for row in product(BITS, repeat=len(texts)):
        positive = fold('and', [f for f, b in zip(formulas, row) if b] or [('T',)])
        spec = game.Spec(positive, ins, outs)
        pg = game.ParityGame(spec, game.gastin_oddoux(spec.future), limit=8192)
        if pg.realizable and all(b or can_break(pg, positive, f) for f, b in zip(formulas, row)):
            cells.add(row)
    return frozenset(cells)


def holds(pattern, cells):
    # The independent operators oracle calls its atomless sort sbf. All
    # coefficients already have their exact joint membership partition.
    names = tuple('abc'[:len(next(iter(cells)))])
    reader = algebra.Reader(pattern.replace(':tau', ':sbf'), {})
    reader.scope = [(n, n) for n in names]
    reader.sorts.update(dict.fromkeys(names, 'sbf'))
    f, sorts = algebra.infer(reader.formula(), reader.sorts)
    if reader.peek():
        raise ValueError(pattern)
    return algebra.Decider(sorts).holds(algebra.nnf(f), {}, names, cells)


def substitute(pattern, values):
    return re.sub(r'\b[abc]\b', lambda m: values[ord(m[0]) - ord('a')], pattern)


def describe(pattern, *partitions):
    columns = 'abc'[:len(next(iter(partitions[0])))]
    masks = ' / '.join(', '.join(''.join(map(str, row)) for row in sorted(cells))
                       for cells in partitions)
    return f'For {pattern} the possible memberships in {columns} are {masks}.'


def verdict(verb, text, truth, why, *definitions):
    answer = truth != (verb == 'unrealizable')
    return why, ('T' if answer else 'F'), (*definitions, verb + ' ' + text), ()


def literal(text):
    return '{ ' + text + ' }:tau'


# Each formula below is closed. In particular two tests for nonemptiness
# need not have the same witness, whereas a single meet needs one program.
PAIR = (
    "a = b", "a != b", "a <= b", "b < a", "a' <= b", "a = b'",
    "a & b = 0", "a | b = 1", "a ^ b != 0", "a & b' != 0",
    "(a != 0 && b != 0) <-> a & b != 0", "(a | b)' != 0",
    "a' & b' = 0", "a & b < b", "a | b' < 1", "0 < a & b",
)
TRIPLE = (
    "a <= (b | c)", "a & b' & c' != 0", "(a ^ b) <= c", "(a | b)' < c",
    "a & (b | c) = 0", "a | (b & c) = 1", "(a & b)' = c", "a & b < c",
    "a & b' = a & c", "(a ^ b) & c' != 0", "a' & b' & c' != 0",
)
QUANT = (
    "ex x:tau (x != 0 && x < (a & b))",
    "all x:tau (x <= a -> x & b = 0)",
    "ex x:tau (a < x && x < b)",
    "ex x:tau (x & a = 0 && x | b = 1)",
    "all x:tau (x & a != 0 -> x & b != 0)",
    "ex x:tau (x & a != 0 && x' & a != 0 && x <= b)",
    "ex x:tau (x | a = b && x & a != 0)",
    "all x:tau ex y:tau (y & a = x & b)",
    "all x:tau (x = 0 || ex y:tau (y < x && y & a != 0 && y <= b))",
    "ex x:tau all y:tau (x & y = a & y || b <= y)",
)
SEMANTIC = (("a & b'", "(a) &&& -(b)"), ("a | b'", "(a) ||| -(b)"),
            ("(a | b)'", "-((a) ||| (b))"), ("a' & b'", "-(a) &&& -(b)"),
            ("a & b", "(a) &&& (b)"), ("a | b", "(a) ||| (b)"))


def window(rng, atom, guard=None):
    """Every future obligation here expires at date zero or one."""
    g, f = rng.choice(SPELL['G']), rng.choice(SPELL['F'])
    date = rng.choice(('[t < 2]', '[t = 0]', '[t = 1]', '[t <= 1]'))
    if guard is None:
        guard = f'{I} = {rng.randrange(2)}'
    return rng.choice((
        f'{g} ({date} -> ({atom}))', f'{f} ({date} && ({atom}))',
        f'{g} (({date} && ({guard})) -> ({atom}))',
        f'({guard}) {rng.choice(SPELL["U"])} ({date} && ({atom}))',
        f'{f} ({date} && {rng.choice(SPELL["O"])} ({atom}))',
        f'{g} ({date} -> (({atom}) {rng.choice(SPELL["S"])} ({guard})))',
    ))


def draw_sets(rng, family):
    p, q = (rng.randrange(2) for _ in BITS)
    eq = rng.choice(('=', '!='))
    atom = rng.choice((f'{O} = {p}', f'{O} {eq} {I}', f'{I} = {q}',
                       f'({I} = {q} -> {O} = {p})', f'({O} & {I}) = {p}'))
    a, b = window(rng, atom), window(rng, f'{O} = {q}')
    texts, pattern = [a, b], rng.choice(PAIR)
    definitions, prefix, note = (), '', ''
    verb = rng.choice(VERBS)
    if family == 'joint':
        other = rng.choice((f'o3[t]:bv[1] = {O}', f'{O} = i3[t]:bv[1]',
                            f'o3[t]:bv[1] = i3[t]:bv[1]', f'{I} != o3[t]:bv[1]'))
        texts = [a, window(rng, other), window(rng, f'{O} {eq} {I}', other)]
        pattern = rng.choice(TRIPLE)
    elif family == 'branch':
        if rng.randrange(2):
            texts = [a, b, f'({a}) || ({b})']
            pattern = rng.choice(('a | b = c', "c & (a | b)' != 0", 'a | b < c'))
        else:
            texts = [a, f'!({a})']
            pattern = rng.choice(("a' = b", "a | b = 1", "b < a'", "a' & b' != 0"))
    elif family == 'predict':
        # The second letter is unknown to the program choosing the first.
        x, y = rng.choice((('i2', 'o2'), ('o2', 'i2'), ('o2', 'o2')))
        prediction = f'{y}[t]:bv[1] {eq} {x}[t+1]:bv[1]'
        texts = [f'G ([t = 0] -> ({prediction}))',
                 f'F ([t = 1] && {x}[t]:bv[1] {eq} {y}[t-1]:bv[1])']
        if rng.randrange(2):
            texts[1] = window(rng, prediction, atom)
    elif family == 'past':
        s, lag = rng.choice(('i2', 'o2')), rng.choice((1, 2))
        fixed, moving = f'{s}[-{lag}]:bv[1]', f'{s}[t-{lag}]:bv[1]'
        texts = [f'G ([t = 0] -> {O} = {moving})',
                 window(rng, f'{O} {eq} {fixed}', f'{fixed} = {q}')]
        if rng.randrange(2):
            texts.append(f'F ([t = 0] && {fixed} = {p})')
            pattern = rng.choice(TRIPLE)
        note = 'One past supplies both spellings. '
    elif family in ('symbol', 'nested'):
        texts = [window(rng, f'{O} {eq} {C}', f'{I} = {p}'),
                 window(rng, f'{O} = {q}', f'{C} = {p}')]
        if family == 'symbol':
            texts[1] = f'({texts[1]}) && G ({C} = {p})'
            if rng.randrange(2):
                prefix = f'{C} = {q} && '
                verb = rng.choice(('sat', 'realizable', 'unrealizable'))
            note = 'One choice of c per depth precedes every input. '
    elif family == 'quantify':
        pattern = rng.choice(QUANT)
        note = 'A quantified set may split each inhabited cell. '
        if rng.randrange(2):
            texts = [window(rng, f'{O} = i2[t-1]:bv[1]', f'{C} = {p}'),
                     window(rng, f'{O} {eq} i2[-1]:bv[1]', f'{I} = {q}')]
    elif family == 'calls':
        # The local test shadows the session test in exactly one value.
        definitions = (f'lit(x:bv[1]) := x = {p}', "excepted(x:tau,y:tau) := x & y'")
        texts = [window(rng, f'{O} = {1-p}'), window(rng, f'{O} = {p}')]
        pattern = rng.choice(("a & b' = 0", "a & b' != 0", "a & b' < a", "b & a' != 0"))
    elif family == 'forever':
        goal = rng.choice((f'{I} = {q}', f'{O} = {p}', f'{O} {eq} {I}'))
        guard = f'{O} != {q}'
        g, f, u = (rng.choice(SPELL[op]) for op in 'GFU')
        # game.parse reads = and !=. No bitwise operators in this family.
        left = rng.choice((f'({guard}) {u} ({goal})', f'{f} ({goal})', f'{g} ({guard})'))
        texts = [rng.choice((f'({left}) {u} ({I} = {p})',
                             f'{g} ({f} ({goal}))', f'({left}) {u} ({O} = {p})')),
                 rng.choice((f'{g} ({O} {eq} {I})', f'{f} ({guard})',
                             f'{g} ({f} ({I} = {q}))', left))]
        note = 'Infinite plays, including every goal on a witnessing path. '
    elif family not in ('pair', 'semantic'):
        raise ValueError(family)

    cells = (infinite_cells if family == 'forever' else bounded_cells)(texts)
    values = list(map(literal, texts))
    if family == 'semantic':
        term, spelling = rng.choice(SEMANTIC)
        body = substitute(spelling, texts)
        verb = rng.choice(('realizable', 'unrealizable', 'valid'))
        pattern = term + (' = 1' if verb == 'valid' else ' != 0')
        if rng.randrange(2):
            body = literal(body) + (' = 1' if verb == 'valid' else ' != 0')
        else:
            cells = bounded_cells(texts, asked=True)
    elif family == 'nested':
        # One writer can repeat a at every date. Its test against b is
        # closed at depth two, regardless of the bit chosen at depth one.
        relation = rng.choice(('=', '!=', '<=', '<'))
        pattern = f'a {relation} b'
        inner = f'G (o3[t]:tau = {values[0]} && o3[t]:tau {relation} {values[1]} && {C} = {p})'
        body = f'{literal(inner)} != 0'
        if rng.randrange(2):
            prefix, verb = f'{C} = {1-p} && ', 'sat'
        note = 'Repeat a on o3. The inner c is independent of the writer. '
    elif family == 'calls':
        values = [literal(f'lit(x:bv[1]) := x = {1-p}. ' + texts[0].replace(f'{O} = {1-p}', f'lit({O})')),
                  literal(texts[1].replace(f'{O} = {p}', f'lit({O})'))]
        body = substitute(pattern.replace("a & b'", 'excepted(a,b)').replace("b & a'", 'excepted(b,a)'), values)
        note = 'Expand lit in its nearest scope and excepted as intersection with complement. '
    else:
        printed = pattern
        if rng.randrange(2):
            printed = re.sub(r"([abc])'", r"(-\1)", printed)
        body = substitute(printed, values)
    if prefix:
        body = f'{prefix}({body})'
    return verdict(verb, body, holds(pattern, cells), note + describe(pattern, cells), *definitions)


def draw_missing(rng):
    # No run clock or past operators here. One empty history row has no
    # entries, so even -1 names no sample. Update.depends varies the
    # written comparisons, holding every input and output on the trace fixed.
    k = rng.choice((1, 2))
    op = rng.choice(('=', '!='))
    atom = f'o2[t-{k}]:bv[1] {op} {rng.choice((I, O, "0", "1"))}'
    guard = f'[t < {rng.choice((k, k-1))}]'
    flag = f'{O} = {rng.randrange(2)}'
    text = rng.choice((
        f'G ({guard} || ({atom}) || !({atom}))',
        f'F (!{guard} && ({atom})) && G ({flag})',
        f'G ({guard} || ({atom}) || ({flag})) && G ({flag})',
        f'G (({atom}) ? ({flag}) : ({flag}))',
        f'G (({atom}) <-> ({atom}))',
        f'F ([t = {k-1}] && ({atom})) || F ({flag})',
        f'G (!{guard} -> ({atom})) && F (!{guard} && !({atom}))',
    ))
    # A missing read outside a value and a freely chosen past inside
    # it can refer to the very same stream. A closed comparison can
    # make the whole question independent even when the first part isn't.
    inner = window(rng, atom)
    cmp = rng.choice(('= 0', '!= 0', '= 1', '< 1'))
    cells = bounded_cells([inner])
    value = holds('a ' + cmp, cells)
    join = rng.choice(('&&', '||'))
    question = f'({text}) {join} ({literal(inner)} {cmp})'
    verb = rng.choice(('sat', 'realizable', 'unrealizable'))
    why = describe('a ' + cmp, cells) + ' '
    if value == (join == '||'):
        return verdict(verb, question, value, why + 'This fixes the whole formula on every trace.')
    status, _ = Update(text, [{}]).judge(0)
    if status == HISTORY:
        return (why + 'Two readings of missing comparisons disagree on the same trace.',
                'refused', (verb + ' ' + question,), ())
    return verdict(verb, question, status == TAKEN, why + 'All readings agree on each trace. ' +
                   ('The program wins.' if status == TAKEN else 'No program wins.'))


def offer(rng, n):
    """The same update language for an explicit past and for a live offer."""
    k = rng.randint(1, n)
    name = rng.choice(('i2', 'o2'))
    fixed, moving = f'{name}[-{k}]:bv[1]', f'{name}[t-{k}]:bv[1]'
    b, d = (rng.randrange(2) for _ in BITS)
    eq = rng.choice(('=', '!='))
    point = f'[run = {n-k}]'
    clock = f'[run >= {n + d}]'
    seen = rng.choice((f'O ({point} && {name}[t]:bv[1] = {b})',
                       f'H (!{point} || {name}[t]:bv[1] = {b})',
                       f'({O} = {b}) S {point}'))
    rule = f'G ({O} {eq} {rng.choice((fixed, moving, I, str(d)))})'
    return rng.choice((
        f'{rule} && G ([t = 0] -> {moving} = {b})',
        f'{rule} && F ([t < {d+1}] && {O} = {b})',
        f'{rule} && G ({clock})',
        f'{rule} && F ([t = 0] && ({seen}))',
        f'{rule} && G (({seen}) <-> ({O} = {d}))',
        f'{rule} && G ([t = 0] -> ({fixed} {eq} {moving}))',
        f'G (({seen}) -> {O} = {b}) && G ({O} != {b})',
        f'G (([t = 0] && {clock}) -> {O} = i2[t+1]:bv[1])',
        f'F ([t < 2] && {O} != {moving}) && G ({O} = {d})',
        f'G ([t = 0] -> ({I} = {fixed} || {moving} = {d}))',
        f'G ([run < {n+d}] -> {I} = {b}) && {rule}',
    ))


def draw_after(rng, live):
    n = rng.randint(1, 3)
    bits = [rng.randrange(2) for _ in range(n)]
    past = [dict(i2=b, o2=b if live else rng.randrange(2)) for b in bits]
    text = offer(rng, n)
    status, _ = Update(text, past).judge(0)
    if status not in (TAKEN, IMPOSSIBLE):
        raise ValueError('incomplete history for ' + text)
    why = f'Local zero is run step {n}. With those rows fixed the continuation has ' + (
        'a winning strategy.' if status == TAKEN else 'no winning strategy.')
    if not live:
        facts = ' && '.join(f'{name}[{j}]:bv[1] = {bit}'
                            for j, row in enumerate(past) for name, bit in row.items())
        return verdict(rng.choice(('realizable', 'unrealizable')), f'{text} after {facts}',
                       status == TAKEN, why)
    # The whole offer is read at the last move. Earlier F rows are the
    # no-update prompt reply. No question about retention is needed.
    source = rng.choice(('u[t]', 'i1[t]'))
    test = rng.choice(('=', '!='))
    # A comparison asks every past, whatever the run has played.
    empty = not Update(text, past).nonempty()
    if not re.search(r'\brun\b|\b[OHS]\b', text):
        assert empty == (not any(row[0] for row in bounded_cells([text])))
    why = 'The offer has ' + ('no program after any past.' if empty else 'a program after some past.')
    signal = int(empty == (test == '='))
    spec = f'G ({O} = {I} && u[t] = i1[t] && (({source} {test} 0) <-> o1[t]:bv[1] = 1))'
    return (f'i2 is read and o2 copies it. {why}',
            'o1 ' + ' '.join(map(str, [int(test == '=')] * (n-1) + [signal])),
            (CONSOLE, FILE, f'run {n} steps {spec}', *(['F'] * (n-1)), text),
            ('input i2 ' + ' '.join(map(str, bits)),))


def draw_stream(rng):
    # One value travels through o3. A bit output observes its denotation.
    # No rendering of a tau value (or default output choice) is presumed.
    guard = window(rng, f'{O} = {rng.randrange(2)}')
    operation = rng.choice(("&", "|", "^"))
    a, feed = rng.choice((("a", "i1[t]"), ("a'", "i1[t]'"), ("a'", "(-i1[t])")))
    test = rng.choice(('= 0', '!= 0', '= 1', '< 1', '<= b', '< b', '!= b'))
    inputs = [window(rng, f'{O} {rng.choice(("=", "!="))} {rhs}')
              for rhs in (I, str(rng.randrange(2)), C)]
    delayed = rng.randrange(2)
    data = f'o3[t]:tau = {feed} {operation} {literal(guard)}'
    observed = substitute(test, ('', literal(guard)))
    bit = f'(o1[t]:bv[1] = 1 <-> o3[t{"-1" if delayed else ""}]:tau {observed})'
    if delayed:
        bit = f'([t > 0] -> {bit})'
    results, partitions = ['x'] * delayed, []
    pattern = f'({a} {operation} b) {test}'
    for value in inputs[:len(inputs)-delayed]:
        cells = bounded_cells([value, guard])
        partitions.append(cells)
        results.append(str(int(holds(pattern, cells))))
    if choosing and len(set(results[delayed:])) == 1:
        return None
    why = describe(pattern, *partitions) + ' Read each result ' + (
        'one row later.' if delayed else 'at the same step.')
    return why, 'o1 ' + ' '.join(results), (CONSOLE, f'run 3 steps G ({data} && {bit})', *inputs), ()


def draw_carried(rng):
    # Play opposite bits while a value goes through o3 to u. Only the
    # time of the offer supplies its origin. At the third step either
    # the update determines o1, or the unchanged rule still determines it.
    first, old = (rng.randrange(2) for _ in BITS)
    past = [dict(i2=b, o2=b, o1=old) for b in (first, 1-first)]
    lag = rng.choice((1, 2))
    name = rng.choice(('o2', 'i2'))
    rhs = rng.choice((f'{name}[-{lag}]:bv[1]', f'{name}[t-{lag}]:bv[1]'))
    body = f'G (o1[t]:bv[1] {rng.choice(("=", "!="))} {rhs})'
    extra = rng.choice(('', 'G ([run >= 2])', f'F ([t = 0] && {rhs} = {old})',
                        f'G ([t > 0] || {name}[t-3]:bv[1] = {first})',
                        f'G ([run >= 2] || {name}[t-3]:bv[1] = {first})'))
    if extra:
        body += ' && ' + extra
    status, rows = Update(body, past).judge()
    if status == TAKEN and rows[0]['o1'] == old:
        return None
    answer = rows[0]['o1'] if status == TAKEN else old
    spec = (f'G (o1[t]:bv[1] = {old} && {O} = {I} && o3[t]:tau = i1[t] && '
            '([t = 1] ? u[t] = o3[t-1]:tau : u[t] = 0))')
    why = ('The offer at step 1 reads steps 1 and 0 as -1 and -2. ' +
           {HISTORY: 'Its truth depends on the missing comparison, so the rule stays.',
            TAKEN: 'Every winning move changes o1.',
            IMPOSSIBLE: 'There is no winning move, so the rule stays.'}[status])
    return why, f'o1 {old} {old} {answer}', (CONSOLE, FILE, 'run 3 steps ' + spec, body, 'F', 'F'), (
        f'input i2 {first} {1-first} {first}',)


def draw_move(rng):
    # Even a complement of a proper nonzero set may be compared with
    # another proposal. The comparison asks every past. Only sets whose
    # comparison hangs on the past are drawn.
    bit, v = (rng.randrange(2) for _ in BITS)
    read = rng.choice(('i2[-1]', 'i2[t-1]', 'o2[-1]', 'o2[t-1]'))
    a = f'G ([t = 0] -> {O} = {read}:bv[1])'
    b = rng.choice((f'G ([t = 0] -> {O} = {v})',
                    f'F ([t < 2] && {O} = {v})',
                    f'G (([t < 2] && {I} = {v}) -> {O} = {bit})'))
    op = rng.choice(("a & b'", "a' | b", "a' & b'", "(a | b)'", "a ^ b", "a'"))
    test = rng.choice(('= 0', '= 1', '!= 0', '<= b', '= b', '< b'))
    formula = f'({op}) {test}'
    if len({holds(formula, bounded_cells([a, b], [dict(i2=x, o2=x)])) for x in BITS}) == 1:
        return None
    cells = bounded_cells([a, b])
    result = int(holds(formula, cells))
    values = (literal(a), literal(b))
    rule = (f'G ({O} = {I} && u[t] = {substitute(op, values)} && '
            f'((u[t] {substitute(test, values)}) <-> o1[t]:bv[1] = 1))')
    why = 'After some past. ' + describe(formula, cells)
    return why, f'o1 {result}', (FILE, 'run 1 steps ' + rule,), (f'input i2 {bit}',)


def draw_this(rng):
    # A test on this is total for every value of the input this. It
    # restricts only o1. Thus it cannot prevent either choice on an
    # unconstrained date of o2, including in the running specification.
    j, b, d = rng.randrange(2), rng.randrange(2), rng.randrange(2)
    pin = f'o2[{j}]:bv[1] = {b}'
    target = f'G ([t = {j}] -> {O} = {d})'
    pattern = rng.choice(('a <= b', 'a & b != 0', "a & b' = 0"))
    formula = substitute(pattern, ('this[t]:tau', literal(target)))
    # Only the projection onto o2 matters for these three questions.
    # Every trace respecting the pin extends by computing the flag.
    expected = [holds(pattern, bounded_cells([constraint, target])) for constraint in (
        f'G ([t = {j}] -> {O} = {b})', f'G ([t = {j}] -> {O} = {O})')]
    if expected[0] == expected[1]:
        return None
    spec = f'{pin} && G (({formula}) <-> o1[t]:bv[1] = 1)'
    answer = ['1' if expected[int(t > j)] else '0' for t in range(3)]
    why = f'Only the pin constrains o2 in this through step {j}. Once played, that pin disappears.'
    return why, 'o1 ' + ' '.join(answer), ('run 3 steps ' + spec,), ()


def draw_chain(rng):
    # Every accepted update itself repeats the channel and determines
    # every o2 until the next offer. No priority between old rules is used.
    start = rng.randrange(2)
    rows = [dict(o2=start)]
    count = rng.choice((2, 3))
    spec = f'G (u[t] = i1[t] && {O} = {start})'
    replies = []
    for n in range(1, count + 1):
        k, b = rng.randint(1, n), rng.randrange(2)
        point = f'[run = {n-k}]'
        pick = rng.choice((
            f'G ({O} != o2[t-{k}]:bv[1])',
            f'G ({O} = o2[-{k}]:bv[1])',
            f'G (({O} = {b}) <-> O ({point} && {O} = 1))',
            f'G (({O} = {b}) <-> H (!{point} || {O} = 0))',
            f'G (({O} = {b}) <-> [run = {n}])',
            f'G (([t = 0] && {O} != o2[-{k}]:bv[1]) || ([t > 0] && {O} = {b}))',
        ))
        status, forced = Update(pick, rows).judge(1 if n < count else 2)
        if status != TAKEN or any('o2' not in row for row in forced):
            return None
        rows.extend(forced)
        replies.append(f'G (u[t] = i1[t]) && {pick}')
    values = [row['o2'] for row in rows]
    if sum(x != y for x, y in zip(values, values[1:])) < 2:
        return None
    why = f'Each of {count} offers wins and fixes the next bit. Replay that bit before solving the next game.'
    return why, 'o2 ' + ' '.join(map(str, values)), (
        CONSOLE, f'run {len(rows)} steps {spec}', *replies, 'F', 'F'), ()


def draw_combine(rng, mode):
    bit, wanted, old = (rng.randrange(2) for _ in range(3))
    past = [dict(i2=bit, o2=bit, o1=old)]
    read = rng.choice(('i2[-1]:bv[1]', 'i2[t-1]:bv[1]', 'o2[-1]:bv[1]'))
    # A moving read is used at local zero only. The test on the past is
    # either true on every continuation or false on every continuation.
    pred = f'G ([t = 0] -> {read} = {wanted})'
    target = f'G (o1[t]:bv[1] = {1-old})'
    actual = Update(pred, past).judge(0)[0] == TAKEN
    setup, replies = [FILE], []
    if mode == 'guard':
        setup.insert(0, CONSOLE)
        proposal = f'{target} && G ({O} = i2[-1]:bv[1])'
        check = literal(f'G ({O} = {wanted})')
        send = f'((i1[t] <= {check}) ? u[t] = i1[t] : u[t] = 0)'
        replies = [proposal, 'F']
        status, rows = Update(proposal, past).judge()
        # The bit before the start decides the tested stream, and the
        # guard asks every past. So it fails after one of them.
        answer = old
        why = f'The guard asks for {wanted} on o2. The offer repeats the bit before its start, which can be {1-wanted}.'
    else:
        if mode == 'union':
            first = f'({target}) && ({pred})'
            second = f'G (o1[t]:bv[1] = {old}) && !({pred})'
            value = literal(first) + ' | ' + literal(second)
            # Exactly one disjunct admits any continuation.
            chosen = first if actual else second
        elif mode == 'meet':
            value = literal(target) + ' & ' + literal(pred)
            chosen = [target, pred]
        else:
            opposite = rng.choice((literal(pred) + "'", '(-' + literal(pred) + ')'))
            value = f'{literal(target)} & {opposite}'
            # A pure history test denotes zero or one, so only here is
            # negating the whole trace test equivalent to complement.
            chosen = [target, f'!({pred})']
        status, rows = Update(chosen, past).judge()
        answer = rows[0]['o1'] if status == TAKEN else old
        send = f'([t = 0] ? u[t] = {value} : u[t] = 0)'
        why = f'The history test is {int(actual)} on every continuation. ' + (
            'The proposal fixes the next bit.' if status == TAKEN else 'No program remains, so the bit stays.')
    spec = f'G (o1[t]:bv[1] = {old} && {O} = {I} && {send})'
    return ('' + why, f'o1 {old} {answer}', (*setup, 'run 2 steps ' + spec, *replies),
            (f'input i2 {bit} {1-bit}',))


def goal(rng, kind):
    p = rng.randrange(2)
    a, b = f'{O} = {p}', f'{O} != {p}'
    g, f, u = (rng.choice(SPELL[op]) for op in 'GFU')
    if kind == 'recur':
        # The recurring goal selects one of the two constant streams.
        return f'{g} ([t > 0] -> {O} = o2[t-1]:bv[1]) && {g} ({f} ({a}))'
    if kind == 'reach':
        return f'{f} ([t = 1] && {a}) && {g} ([t > 0] -> {O} != o2[t-1]:bv[1])'
    if kind == 'left':
        return f'(({a}) {u} ([t = 1] && {b})) {u} ([t = 2] && {a})'
    return f'({a}) {u} ([t = 2] && {b})'


def draw_goals(rng):
    first, second = (goal(rng, rng.choice(('reach', 'recur', 'until', 'left'))) for _ in BITS)
    # Both games start at their own zero. Their only lookbacks are
    # protected by local t > 0. The first two outputs are forced before
    # the update is applied, regardless of which old goals then survive.
    a = game.forced_outputs(game.parse(first), [{}, {}], limit=8192)
    b = game.forced_outputs(game.parse(second), [{}, {}, {}], limit=8192)
    if any('o2' not in row for row in a + b):
        return None
    spec = f'({first}) && G ([t = 1] ? u[t] = {literal(second)} : u[t] = 0)'
    answer = 'o2 ' + ' '.join(str(row['o2']) for row in a + b)
    why = 'All winning moves agree through run step 1 in the first game and for three steps from local zero in the second.'
    return why, answer, ('run 5 steps ' + spec,), ()


def later():
    """Seventeen questions of updates.txt and lasting_rule.txt, offered with a sufficient
    prefix. The reason of each is written by hand. Give every stream visited in the past a value.

    Each body has a program after the past that the proof names, so it is not 0 and o1
    reports that. All witnesses can also write o6 = 1, so the guard never forwards the
    proposal and o1 observes the comparison alone. The second question of each pair
    offers the body with this demand, and o6 shows that the run has taken it.
    """
    gate = '((i1[t] <= { always o6[t]:bv[1] = 0 }:tau) ? u[t] = i1[t] : u[t] = 0)'

    def ask(name, body, proof, pins=(), n=2, compare=False, copy=False):
        test = literal(body) if compare else '0'
        probe = f'((i1[t] = {test}) ? o1[t]:bv[1] = 1 : o1[t]:bv[1] = 0)'
        spec = ' && '.join((probe, gate, *pins))
        replies = ['F'] * (n-1) + [body]
        setup, extras = [CONSOLE], ()
        if copy:
            setup.append(FILE)
            extras = ('input i2 ' + ' '.join(['0'] * n),)
        if compare:
            replies.append('F')
        # F equals 0 and no other value here. The body equals itself and is not 0.
        answer = 'o1 ' + ' '.join(['0'] * (n - 1) + ['1', '0'] if compare else ['1'] * (n - 1) + ['0'])
        why = f'It is compared after every past. One of {n} steps leaves it a program: ' + proof
        return name, (why, answer, (*setup, f'run {len(replies)} steps always ({spec})', *replies), extras)

    def take(name, body, proof, pins=(), n=2, compare=False, copy=False):
        spec = ' && '.join(('u[t] = i1[t]', 'o6[t]:bv[1] = 0', *pins))
        replies = ['F'] * (n-1) + [f'({body}) && always o6[t]:bv[1] = 1', 'F']
        setup, extras = [CONSOLE], ()
        if copy:
            setup.append(FILE)
            extras = ('input i2 ' + ' '.join(['0'] * (n + 1)),)
        why = f'First eligible start at run step {n}. ' + proof + ' The run takes it.'
        return name + '_taken', (why, 'o6 ' + '0 ' * n + '1',
                                 (*setup, f'run {n + 1} steps always ({spec})', *replies), extras)

    for form in ask, take:
        yield from starts(form)


def starts(ask):
    yield ask('update_that_asks_for_an_input_early_in_the_run_is_not_empty',
              'always ([run < 3] -> i2[t]:bv[1] = 1)',
              'The antecedent is false at every date from here on.', n=3)
    yield ask('update_equals_a_rule_that_only_a_later_step_of_the_run_meets',
              'always ([run >= 3])',
              'F equals this empty set at starts 1 and 2. At 3 and 4 every program meets it.',
              n=3, compare=True)
    yield ask('update_equals_a_rule_that_the_second_step_of_the_run_breaks',
              'always (![run = 2])',
              'Starts 1 and 2 reach the forbidden date. Starts 3 and 4 never do.',
              n=3, compare=True)
    yield ask('update_with_an_eventuality_that_only_the_input_decides_after_the_run',
              '(always (o2[t]:bv[1] = 0 && ([run >= 3]))) && '
              '((O (o2[t]:bv[1] = 1 && (sometimes (i2[t]:bv[1] = 1)))) <-> (sometimes (i2[t]:bv[1] = 1)))',
              'Write o2 = 0. Each played o2 was 1 and i2 was 0, so both sides ask for the same future input event.',
              ('o2[t]:bv[1] = 1', 'o5[t]:bv[1] = i2[t]:bv[1]'), n=3, copy=True)

    clock = '(G [run >= 2]) && '
    for width, suffix in ((1, ''), (4, '_and_sixteen_onces'), (1, '_that_starts_once')):
        w = f'bv[{width}]'
        goal3 = '(F (o3[t]:bv[1] = 1))'
        right = f'(all x:{w} O (o2[t]:{w} != x && {goal3}))'
        pins = [f'([t = 0] ? o2[t]:{w} = 0 : o2[t]:{w} = 1)', 'o3[t]:bv[1] = 0']
        if suffix == '_that_starts_once':
            right = f'((o4[t]:bv[1] = 1) && {right})'
            pins.append('o4[t]:bv[1] = 0')
        yield ask('update_with_one_goal_on_both_sides_of_a_since' + suffix,
                  clock + f'({goal3} S {right})',
                  'The played bottom and top cannot both equal x. Set o3 to 1 now'
                  + (' and o4 to 1 now' if len(pins) == 3 else '')
                  + '. The right operand already holds.', pins)

    yield ask('once_with_a_future_for_each_word_after_two_steps',
              clock + 'O (o2[t]:bv[1] = 1 && (all x:bv[4] F (o3[t]:bv[4] != x)))',
              'At the last played 1 on o2, o3 was zero. Write a nonzero word now. Every x differs from at least one.',
              ('o2[t]:bv[1] = 1', 'o3[t]:bv[4] = 0'))

    for width in (1, 4):
        w = f'bv[{width}]'
        every = f'(all x:{w} F (o3[t]:{w} = x))'
        since = f'((G (o4[t]:bv[1] = 1)) S {every})'
        yield ask('since_with_an_always_on_the_left' + ('_sixteen_goals' if width == 4 else ''),
                  clock + since,
                  f'Cycle through all {1 << width} words on o3. The right operand holds at local zero.',
                  (f'o3[t]:{w} = 0', 'o4[t]:bv[1] = 0'))
        if width == 1:
            yield ask('since_with_an_always_on_the_left_that_only_the_run_can_start',
                      clock + '(G (o3[t]:bv[1] = 0)) && ' + since,
                      'At the last played 1 on o3 both bits are still in its future including that date.'
                      ' Write o3 = 0 and o4 = 1 thereafter.',
                      ('o3[t]:bv[1] = 1', 'o4[t]:bv[1] = 1'))
        yield ask('once_beside_sixteen_recurring_goals' if width == 4 else 'once_beside_a_recurring_goal_for_each_word',
                  clock + f'O (o2[t]:bv[1] = 1 && G {every})',
                  f'Set o2 to 1 now and cycle forever through all {1 << width} words on o3.',
                  ('o2[t]:bv[1] = 0', f'o3[t]:{w} = 0'))

    until = '(o11[t]:bv[1] = 1)'
    for j in range(10, 2, -1):
        until = f'((o{j}[t]:bv[1] = 1) U {until})'
    yield ask('once_over_8_nested_untils_after_two_steps',
              clock + f'O (o2[t]:bv[1] = 1 && {until})',
              'Write o2 = o11 = 1 at local zero. All eight right operands hold immediately.',
              [f'o{j}[t]:bv[1] = 0' for j in range(2, 12)])
    zero = clock + 'G (o4[t]:bv[1] = 0) && '
    until = '((o3[t]:bv[1] = 1) U ((o5[t]:bv[1] = 1) U (o4[t]:bv[1] = 1)))'
    pins = ('o2[t]:bv[1] = 1', 'o3[t]:bv[1] = 0', 'o4[t]:bv[1] = 1', 'o5[t]:bv[1] = 0')
    yield ask('once_over_nested_untils_that_only_the_run_met',
              zero + f'O (o2[t]:bv[1] = 1 && {until})',
              'The last played o4 settles both untils immediately with o2 also 1. Now write o4 = 0.', pins)
    yield ask('history_of_nested_untils_beside_a_condition_that_holds',
              zero + f'H (o2[t]:bv[1] = 1 || {until})',
              'Keep o2 at 1 and set o4 to 0. Every date of the history satisfies the left disjunct.', pins)
    yield ask('once_over_nested_releases_that_only_the_run_met',
              zero + 'O ((o3[t]:bv[1] = 1) R ((o5[t]:bv[1] = 1) R (o4[t]:bv[1] = 1)))',
              'Both releases finish on the last played date since all three bits were 1. Now write o4 = 0.',
              [f'o{j}[t]:bv[1] = 1' for j in (3, 4, 5)])


def corpus(seed):
    rng = Random(seed)
    blocks = ["""# Generated by tests/update_oracle/sets.py; do not edit by hand.
# A membership word lists the bits for a,b,c in the comment's expression.
# A 1 means one program meets that column on ALL inputs. Each listed word
# occurs, and no other word does. The command unrealizable reverses truth."""]
    seen = set()

    def add(name, row):
        why, answer, commands, extras = row
        key = commands, extras
        if key in seen:
            return False
        seen.add(key)
        lines = ['# ' + why, 'sets_judged_' + name, '\tright ' + answer]
        lines.extend('\t' + line for line in extras)
        lines.extend('\t> ' + line for line in commands)
        blocks.append('\n'.join(lines))
        return True

    for family in ('pair', 'joint', 'branch', 'predict', 'past', 'symbol',
                   'nested', 'quantify', 'calls', 'semantic', 'forever', 'after'):
        quota = Quota(16)
        for _ in quota.attempts(1000):
            first, row = drawn(lambda r: draw_after(r, False) if family == 'after'
                               else draw_sets(r, family), rng)
            if row[2:] in seen:
                continue
            if quota.take(first == 'T'):
                add(f'{family}_{sum(quota.count.values()):02}', row)

    for family, count, make in (
        ('missing', 28, draw_missing), ('stream', 16, draw_stream), ('this', 12, draw_this),
        ('played', 24, lambda r: draw_after(r, True)), ('chain', 16, draw_chain),
        ('guard', 8, lambda r: draw_combine(r, 'guard')),
        ('union', 8, lambda r: draw_combine(r, 'union')),
        ('meet', 8, lambda r: draw_combine(r, 'meet')),
        ('complement', 8, lambda r: draw_combine(r, 'complement')),
        ('goals', 16, draw_goals),
        ('carried', 16, draw_carried), ('move', 16, draw_move),
    ):
        taken = 0
        for _ in range(1000):
            row = drawn(make, rng)
            if row and add(f'{family}_{taken+1:02}', row[1]):
                taken += 1
                if taken == count:
                    break
        else:
            raise ValueError(f'not enough distinct {family} questions')

    for name, row in later():
        add('late_' + name, row)
    return '\n\n'.join(blocks) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seed', type=int, default=SEED)
    args = cli.parse_args()
    sys.exit(write(Path(__file__).resolve().parents[1] / 'repl/regressions/sets_judged.txt', corpus(args.seed)))
