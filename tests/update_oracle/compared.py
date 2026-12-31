"""Generate compared_judged.txt. No Tau, build tree or previous verdicts.

    python3 -B tests/update_oracle/compared.py [--seed N] [--check]

To take an offer: all the guards on the past are fixed from local zero on.
The only other tests are of one output at zero, at one, or at every date.
Three letters suffice even for infinite words. Keep the first two, then
preserve whether the word is constant. Every triple extends by repeating its
last letter.

A program's projection is a NONEMPTY SET of these triples. All 255 sets
occur: select a triple by three fresh input bits at zero. Thus members of
a column must have ALL their triples in it. Complement this set of programs,
never the set of triples. Keep the same program number across every past.

To compare two values: see `pasts` and `compared`.
"""
import argparse
from collections import Counter
from functools import lru_cache, partial
from itertools import product
import operator
from pathlib import Path
from random import Random
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from oracle_common.repl import write
from temporal_oracle.finite_traces import parts
from update_oracle.judge import Update
from update_oracle.sets import BITS, CONSOLE, FILE, I, O, literal

OUT = Path(__file__).resolve().parents[1] / 'repl/regressions/compared_judged.txt'
SEED = 30122026
# Questions whose right answer the program does not give yet, by the end of their name.
OPEN = (
    'except_step_1_h_direct',
    'except_step_1_h_mirror',
    'subset_step_1_s_unread_direct',
    'subset_step_1_s_complement_mirror',
    'equal_step_1_o_direct',
    'equal_step_1_o_mirror',
    'subset_always_1_o_unread_direct',
    'subset_always_1_o_complement_mirror',
    'subset_step_2_o_unread_direct',
    'subset_step_2_o_complement_mirror',
    'subset_always_2_h_unread_direct',
    'subset_always_2_h_complement_mirror',
    'equal_always_2_s_direct',
    'equal_always_2_s_mirror',
    'subset_step_3_h_unread_direct',
    'subset_step_3_h_complement_mirror',
    'equal_step_3_s_direct',
    'equal_step_3_s_mirror',
    'union_always_3_h_direct',
    'union_always_3_h_mirror',
    'xor_always_3_o_direct',
    'xor_always_3_o_mirror',
    'subset_always_3_s_unread_direct',
    'subset_always_3_s_complement_mirror',
    'missing_step_meet_2_direct',
    'missing_step_meet_2_mirror',
    'missing_step_equal_4_direct',
    'missing_step_equal_4_mirror',
    'missing_always_meet_2_direct',
    'missing_always_meet_2_mirror',
    'missing_always_equal_4_direct',
    'missing_always_equal_4_mirror',
    'quoted_step_subset_3_mirror',
    'quoted_step_equal_4_direct',
    'quoted_step_equal_4_mirror',
    'quoted_always_subset_3_mirror',
    'quoted_always_equal_4_direct',
    'quoted_always_equal_4_mirror',
    'dropped_apart_direct',
    'dropped_apart_mirror',
    'dropped_apart_before_the_run_direct',
    'dropped_apart_before_the_run_mirror',
    'unread_apart_direct',
    'unread_apart_mirror',
)
WORDS = tuple(product(BITS, repeat=3))
PROGRAMS = frozenset(range(1, 1 << len(WORDS)))
# A word mask determines all programs realizing that column.
MEMBERS = [frozenset(p for p in PROGRAMS if p & mask == p) for mask in range(1 << len(WORDS))]
RELATION = ('<=', '=', '!=')
COMBINE = {'|': operator.or_, '&': operator.and_, '^': operator.xor, "'": operator.sub}
NAMES = {'|': 'union', '&': 'meet', '^': 'xor', "'": 'except',
         '<=': 'subset', '=': 'equal', '!=': 'different'}
OUTBIT = 'o1[t]:bv[1]'
OTHER = 'i3:tau := in console'


def members(col, rows):
    """Run the independent update judge's clock on each representative."""
    mask = 0
    for i, word in enumerate(WORDS):
        if member(col, rows, tuple(dict(o1=b, i2=0, o2=0, o9=0) for b in word)):
            mask |= 1 << i
    return MEMBERS[mask]


def columns(texts, past, definitions, dropped):
    """Enumerate both values together on every completion of this run."""
    cols = [Update(text, past, definitions) for text in texts]
    unread = [(t, name) for t, row in cols[0].past.items() for name, v in row.items() if v is None]
    for history in Update.completions(cols[0].past, unread):
        yield [tuple(members(col, rows) for col in cols)
               for rows in Update.completions(history, dropped)]


def pasts(cols):
    """Every past that a comparison of these values asks.

    README, Comparing updates. What a run has played is not asked. Past operators begin at
    step 0. Each sample that a value reads before it is one unknown bit, the same in all of
    them. The clock `run` can have counted any number of steps, and does so in `cols`.
    """
    before = sorted({(t + g[2][1] if g[2][0] == 't' else g[2][1], g[1])
                     for col in cols for g in parts(col.f) if g[0] == 'io' for t in range(3)})
    before = [key for key in before if key[0] < 0]
    # Beyond the last number that `run` is compared with, its count no longer matters.
    last = max([-1] + [g[2] for col in cols for g in parts(col.f) if g[0] == 'run'])
    for n in range(last + 2):
        for col in cols:
            col.past = dict.fromkeys(range(-n, 0))
        for bits in product(BITS, repeat=len(before)):
            trace = {t: {} for t in range(-4, 0)}
            for (t, name), bit in zip(before, bits):
                trace[t][name] = bit
            yield trace


def member(col, past, word):
    """Whether the word belongs to the value after this past. The guards speak of three
    dates at most, so words of three letters decide here too."""
    trace = past | {t: dict(row) for t, row in enumerate(word)}
    flags = col.blank
    for t in range(len(word)):
        keys = {id(f): col.comparison(f, trace, t) for f in col.atoms}
        # Nothing is missing: each sample before step 0 has a value.
        assert all(k is None for k in keys.values())
        flags = col.tick(flags, trace, t, keys, {})
    return flags[0]


def some_program(streams, meets, breaks):
    """Is there a program all of whose words are in `meets` and that has, for each
    test of `breaks`, a word that passes it? Different tests may take different inputs."""
    inputs = [dict(zip(streams[0], bits)) for bits in product(BITS, repeat=len(streams[0]))]
    outputs = [dict(zip(streams[1], bits)) for bits in product(BITS, repeat=len(streams[1]))]

    def go(word, owed):
        if len(word) == 3:
            return meets(word) and all(breaks[i](word) for i in owed)
        # Each word still owed is found behind one of the inputs of this step.
        for where in product(range(len(inputs)), repeat=len(owed)):
            if all(any(go(word + (tuple(sorted((given | out).items())),),
                          tuple(o for o, w in zip(owed, where) if w == i)) for out in outputs)
                   for i, given in enumerate(inputs)):
                return True
        return False
    return go((), tuple(range(len(breaks))))


@lru_cache(1)
def compared(texts, definitions, op):
    """The answer of `op` on two values after each past: a relation, or, for
    an operation, whether the result has a program."""
    return tuple(answers(texts, definitions, op))


def answers(texts, definitions, op):
    cols = [Update(text, [{}], definitions) for text in texts]
    names = sorted({*cols[0].names, *cols[1].names, 'o1'})
    streams = [n for n in names if n[0] == 'i'], [n for n in names if n[0] == 'o']
    for past in pasts(cols):
        in_a, in_z = (lru_cache(None)(partial(member, col, past)) for col in cols)
        out_a, out_z = (lambda w: not in_a(w)), (lambda w: not in_z(w))
        only_a = lambda: some_program(streams, in_a, [out_z])
        only_z = lambda: some_program(streams, in_z, [out_a])
        yield {
            '<=': lambda: not only_a(),
            '>=': lambda: not only_z(),
            '=': lambda: not only_a() and not only_z(),
            '!=': lambda: only_a() or only_z(),
            # The complement of the first value within the second, and the other way round.
            "'<=": lambda: not some_program(streams, lambda w: True, [out_a, out_z]),
            "'>=": lambda: not some_program(streams, lambda w: in_a(w) and in_z(w), []),
            '|': lambda: some_program(streams, in_a, []) or some_program(streams, in_z, []),
            '&': lambda: some_program(streams, lambda w: in_a(w) and in_z(w), []),
            '^': lambda: only_a() or only_z(),
            "'": only_a,
        }[op]()


def guards(n, p, temporal, moving, flip):
    """Two descriptions of the same subset of the 2**n input histories."""
    connective = ' || ' if temporal == 'O' else ' && '
    fixed = connective.join(f'i2[{"t" if moving else ""}-{k}]:bv[1] = {p ^ (n-k == flip)}'
                             for k in range(n, 0, -1))
    test = f'lit({I})'
    if flip is not None:
        # A nonconstant word distinguishes independent dates from one
        # guessed bit reused for the entire input stream.
        test = f'([run != {flip}] <-> {test})'
    scan = {
        'O': f'O ([run < {n}] && {test})',
        'H': f'H ([run >= {n}] || {test})',
        'S': f'([run >= {n}] || {test}) S ([run = 0] && {test})',
    }[temporal]
    return f'({fixed})', f'({scan})', (f'lit(x:bv[1]) := x = {p}',)


def rule(body, date):
    return f'G ({body})' if date is None else f'G ([t = {date}] -> ({body}))'


def draws(rng):
    # All clocks, definitions and file rows are part of the question.
    # A and B arrive together, after n unread rows. No file value tells
    # the judge which of the 2**n candidate histories to use.
    for n, forever in product((1, 2, 3), BITS):
        past = [dict(i2=None) for _ in range(n)]
        span = 'always' if forever else 'step'
        for i, op in enumerate((*COMBINE, *RELATION)):
            p, b = rng.randrange(2), rng.randrange(2)
            date = None if forever else i % 2
            temporal = 'OHS'[(i + n + forever) % 3]
            flip = rng.randrange(n) if n > 1 and (i + forever) % 2 else None
            c, d, defs = guards(n, p, temporal, date == 0, flip)
            q, opposite = f'{OUTBIT} = {b}', f'{OUTBIT} = {1-b}'
            label = f'{NAMES[op]}_{span}_{n}_{temporal.lower()}'
            if op in COMBINE:
                # Swap which bit is asked on the other half of the
                # histories. For xor the two sets can really overlap.
                r = (q, opposite)[(i + n + forever) % 2]
                left, right = {
                    '|': (f'{c} && {q}', f'!{d} && {r}'),
                    '&': (f'{c} -> {q}', f'!{d} -> {r}'),
                    '^': (f'{c} || {q}', f'{d} && {r}'),
                    "'": (f'{c} -> {q}', f'!{d} && {r}'),
                }[op]
                yield label, op, date, b, past, defs, (rule(left, date), rule(right, date)), 'unread'
                continue
            if op == '<=':
                # The complement includes a program with both replies
                # on different inputs. The column opposite A excludes it.
                a = rule(f'({q}) <-> {c}', date)
                for kind, right in (('unread', f'{d} -> {q}'),
                                    ('complement', f'({opposite}) <-> {d}')):
                    yield label + '_' + kind, op, date, b, past, defs, (a, rule(right, date)), kind
            else:
                if (n + forever) % 2:
                    left = f'({q}) <-> {c}'
                    right = f'({q if op == "=" else opposite}) <-> {d}'
                else:
                    # The sets agree for some assignments and differ
                    # for others. Neither comparison is universal.
                    left, right = f'{c} -> {q}', f'{d} -> {opposite}'
                yield label, op, date, b, past, defs, (rule(left, date), rule(right, date)), 'unread'

    # For dropped and quoted keep just the n unread dates. The preceding
    # row supplies the expired output or the start of the quotation.
    for kind, forever in product(('dropped', 'missing', 'quoted'), BITS):
        date = None if forever else 0
        b, p = rng.randrange(2), rng.randrange(2)
        q, opposite = f'{OUTBIT} = {b}', f'{OUTBIT} = {1-b}'
        label = kind + ('_always' if forever else '_step')
        for j, op in enumerate(('&', '&', '<=', '=', '!=')):
            n = 1 + (j + forever) % 3
            c = '(' + ' && '.join(f'i2[-{k}]:bv[1] = {p}' for k in range(1, n+1)) + ')'
            past = [{}] + [dict(i2=None) for _ in range(n)]
            if kind in ('dropped', 'quoted'):
                for t, row in enumerate(past):
                    row['o2'] = b if t == 0 else 1-b
            defs = ()
            if kind == 'quoted':
                test = f'{O} = {b ^ int(j == 0)}'
                pred = (f'O ([run = 0] && {test})', f'H ([run > 0] || {test})',
                        f'([run > 0]) S ([run = 0] && {test})')[j % 3]
                # The session definition expands inside the standing quote.
                defs = (f'recall() := {pred}',)
                z = 'recall()'
            elif kind == 'dropped':
                z = f'o2[-{n+1}]:bv[1] = {b}'
                if j in (0, 3):
                    z = f'({z} || o2[-{n+1}]:bv[1] != {b})'
            else:
                z = f'O ([run = 0] && o9[t]:bv[1] = {b})'
                if j in (1, 3):
                    z = f'({z} || O ([run = 0] && o9[t]:bv[1] != {b}))'
            if op == '<=':
                guard = z if kind == 'quoted' else f'({z}) || {c}'
                left, right = f'{c} -> {q}', f'({guard}) -> {q}'
            elif op == '=':
                if kind == 'quoted':
                    left, right = f'({c} || !({c})) && {q}', f'({z}) -> {q}'
                else:
                    left, right = f'({c}) <-> ({q})', f'(({z}) && {c}) <-> ({q})'
            elif op == '!=':
                left = f'{c} -> {q}'
                right = f'({z}) -> {opposite if kind == "quoted" else q}'
            elif kind == 'quoted':
                left, right = f'{c} -> {q}', f'({z}) -> {opposite}'
            else:
                # At a missing output, the two opposite comparisons
                # need not cover one another. A forced q can mask the gap.
                left = f'{c} -> {q}'
                right = f'{c} -> (({z}) || {q if kind == "missing" and j == 0 else opposite})'
            texts = (rule(left, date), rule(right, date))
            yield f'{label}_{NAMES[op]}_{j+1}', op, date, b, past, defs, texts, kind

    # Both sides ask for the same reply, one where the sample is p and the
    # other where it is not. The other one asks by a past operator, which
    # begins after the sample.
    for (i, kind), before in product(enumerate(('dropped', 'unread', 'missing')), BITS):
        b, p = rng.randrange(2), rng.randrange(2)
        date = None if (i + before) % 2 else 0
        q, defs = f'{OUTBIT} = {b}', ()
        if kind == 'dropped':
            past = [dict(o2=b), dict(o2=1-b)]
            c, d = f'o2[-2]:bv[1] = {p}', f'O ([run = 0] && {O} = {p})'
        else:
            past = [dict(i2=None) for _ in range(2)]
            c, d, defs = guards(2, p, 'SH'[before], date == 0, rng.randrange(2))
        left, right = f'{c} && {q}', f'!({d}) && {q}'
        if kind == 'missing':
            left = f'O ([run = 0] && o9[t]:bv[1] = {b}) && {left}'
        if before:
            right = f'O ([run = 0] && o1[t-1]:bv[1] = {p}) && {right}'
        label = f'{kind}_apart' + ('_before_the_run' if before else '')
        yield label, '&', date, b, past, defs, (rule(left, date), rule(right, date)), kind


def judge_offer(groups, op, kind, n, date, old):
    """Apply the set operation before asking for a single common program."""
    b = 1 - old
    sets = [[COMBINE[op](a, z) for a, z in group] for group in groups]
    common = PROGRAMS.intersection(*(s for group in sets for s in group))
    if not any(s for group in sets for s in group):
        proof = f'No program is left at any of {sum(map(len, sets))} pasts of the run, so no rule changes.'
        return None, proof, ['no Updated specification', 'o1 ' + ' '.join([str(old)] * (n + 2))]
    depends = any(any(s != group[0] for s in group) for group in sets)
    # Keep refusals attributable to the unread input or the history
    # gap alone.
    assert not (depends and common)
    taken = bool(common) and not depends
    counts = ', '.join(str(len(s)) for group in sets for s in group)
    proof = f'The pasts allow {counts} program classes respectively. {len(common)} of 255 fit all.'
    checks = []
    if not taken:
        checks = ['text no update was performed']
        if depends:
            proof += ' The offer depends on unavailable history.'
            checks.append('text o9' if kind == 'missing' else 'text o2')
        else:
            # The input must be named by the refusal. Its presence
            # in an echo of the offered formula would prove nothing.
            checks.append(r'text (value=|[Ww]arning[^\n]*|[Ii]nput +|no update was performed[^\n]*)i2|'
                          r'i2[^\n]*(no update was performed|did not read|unread)')
            proof += ' Refuse and name i2.'
    out = [old] * n
    words = [w for i, w in enumerate(WORDS) if any(s >> i & 1 for s in common)]
    for t in range(2):
        possible = {w[t] for w in words}
        # At a free date the running rule holds without any trade-off.
        out.append(possible.pop() if len(possible) == 1 else old)
    if taken:
        assert tuple(out[-2:]) in {w[:2] for w in words}
        if b in out[-2:]:
            checks.append('no no update was performed|the rule was not applied')
            proof += ' The offer forces the changed bit.'
        else:
            proof += ' The running rule meets the offer.'
    checks.append('o1 ' + ' '.join(map(str, out)))
    return taken, proof, checks


def twins(draw, rng):
    label, op, date, b, past, definitions, texts, kind = draw
    n, old = len(past), 1-b
    past = [dict(row, o1=old) for row in past]
    dropped = [(-n, 'o2')] if kind == 'dropped' else []
    # Only the judge expands this zero-argument call. The actual question
    # keeps the definition and the quotation in the running specification.
    quoted = kind == 'quoted'
    bodies = texts
    if quoted:
        bodies = (texts[0], texts[1].replace('recall()', '(' + definitions[0].split(' := ')[1] + ')'))
    known = () if quoted else definitions
    compare = op in RELATION
    steps = n if compare else n + 2
    data = 'input i2 ' + ' '.join(str(rng.randrange(2)) for _ in range(steps))
    setup = [*definitions, FILE, CONSOLE]
    if not quoted:
        setup.append(OTHER)
    running = [f'{OUTBIT} = {old}']
    if kind in ('quoted', 'dropped'):
        setup.insert(0, f'set revision-history-steps {n-1}')
        running.append(f'([t = 0] ? {O} = {b} : {O} = {1-b})')
    first = 'u[t]' if compare and date is None else 'i1[t]'
    sources = [first, literal(texts[1]) if quoted else 'i3[t]']
    offered = [texts[0]] if quoted else texts
    idle = ['F'] * len(offered)
    fact = {
        'unread': 'The fixed or shifted reads name unread rows of i2. The past operator begins after them.',
        'complement': 'A program can miss both uniform replies on different paths.',
        'missing': 'The past operator reads o9 where `run` is 0.' if compare
            else 'The past operator begins later than the step at which it asks for o9.',
        'dropped': 'What the run played on o2 and discarded is not asked.' if compare
            else 'All reads of the discarded o2 share one bit.',
        'quoted': 'The quotation reads o2 where `run` is 0.' if compare
            else f'The past operator of recall() begins later than the step with o2[0] = {b}.',
    }[kind]
    if kind == 'complement':
        sources[0] += "'"
    if kind == 'unread' and op in ('=', '!=') and n > 1:
        # Join equals meet iff the operands coincide. Symmetric
        # difference with a common third set is an involution.
        a, z = sources
        if n == 2:
            sources = [f'({a} | {z})', f'({a} & {z})']
        else:
            extra = rule(f'{OUTBIT} = {b}', date)
            sources = [f'({s} ^ {literal(extra)})' for s in sources]
    if not compare:
        left = compared(tuple(bodies), known, op)
        groups = list(columns(bodies, past, known, dropped))
        taken, proof, checks = judge_offer(groups, op, kind, n, date, old)
        proof += f' The value has a program after {sum(left)} of {len(left)} pasts, so it is ' + (
            'not 0.' if any(left) else '0.')
        if op == "'":
            sources[1] += "'"

    for mirror in BITS:
        a, z = reversed(sources) if mirror else sources
        if compare:
            question = '>=' if mirror and op == '<=' else op
            found = compared(tuple(bodies), known, "'" + question if kind == 'complement' else question)
            # `!=` is the negation of `=`, so one past that tells them apart is enough
            truth = any(found) if op == '!=' else all(found)
            proof = (f'{sum(found)} of {len(found)} pasts satisfy {op}. '
                     + ('One is enough.' if op == '!=' else 'All must.'))
            send = 'i1[t]'
            test = f'{a} {op} {z}'
            checks = []
            result = 'T' if truth else 'F'
        else:
            symbol = '&' if op == "'" else op
            send = f'{a} {symbol} {z}'
            # u is 0 only if the value has no program after any past. Taking the
            # update asks one program of all pasts that the run leaves open.
            test = 'u[t] = 0'
            truth = not any(left)
            assert not (truth and taken)
            result = 'taken' if taken else 'refused'
        flag = f'(({test}) <-> o3[t]:bv[1] = 1)'
        spec = ' && '.join([*running, f'u[t] = {send}', flag])
        prompts = [*setup, f'run {steps} steps G ({spec})', *(idle * (n-1)),
                   *offered, *(idle * (steps-n))]
        signal = 'o3 ' + ' '.join(['x'] * (n-1) + [str(int(truth))])
        side = f'{label}_{"mirror" if mirror else "direct"}'
        name = 'compared_judged_' + side
        lines = [*(['open'] if side in OPEN else []), data, *('right ' + x for x in [signal, *checks]), *('> ' + s for s in prompts)]
        comment = f'# {fact} {proof}'
        yield name, result, tuple(prompts), comment + '\n' + name + '\n\t' + '\n\t'.join(lines)


def corpus(seed):
    rng = Random(seed)
    blocks, seen, names, counts = [], set(), set(), Counter()
    for draw in draws(rng):
        for name, result, prompts, block in twins(draw, rng):
            assert prompts not in seen and name not in names, name
            seen.add(prompts)
            names.add(name)
            counts[result] += 1
            blocks.append(block)
    assert counts == {'T': 32, 'F': 52, 'taken': 42, 'refused': 42}, counts
    header = (f'# Generated by python3 -B tests/update_oracle/compared.py --seed {seed}\n'
              f"# {len(blocks)} questions. Comparisons on o3 give {counts['T']} T and {counts['F']} F. "
              f"Offers give {counts['taken']} taken and {counts['refused']} refused.\n"
              '# For offers o3 reports u[t] = 0 and o1 tests the next two steps.')
    print(header)
    return '\n\n'.join([header, *blocks]) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seed', type=int, default=SEED)
    cli.add_argument('--check', action='store_true')
    args = cli.parse_args()
    sys.exit(write(OUT, corpus(args.seed), args.check))
