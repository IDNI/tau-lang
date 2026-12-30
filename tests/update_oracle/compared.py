"""Generate compared_judged.txt. No Tau, build tree or previous verdicts.

    python3 -B tests/update_oracle/compared.py [--seed N] [--check]

All the guards on the past are fixed from local zero on. The only other
tests are of one output at zero, at one, or at every date. Three letters
suffice even for infinite words. Keep the first two, then preserve whether
the word is constant. Every triple extends by repeating its last letter.

A program's projection is a NONEMPTY SET of these triples. All 255 sets
occur: select a triple by three fresh input bits at zero. Thus members of
a column must have ALL their triples in it. Complement this set of programs,
never the set of triples. Keep the same program number across every past.
"""
import argparse
from collections import Counter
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
WORDS = tuple(product(BITS, repeat=3))
PROGRAMS = frozenset(range(1, 1 << len(WORDS)))
# A word mask determines all programs realizing that column.
MEMBERS = [frozenset(p for p in PROGRAMS if p & mask == p) for mask in range(1 << len(WORDS))]
RELATION = {'<=': operator.le, '=': operator.eq, '!=': operator.ne}
COMBINE = {'|': operator.or_, '&': operator.and_, '^': operator.xor, "'": operator.sub}
NAMES = {'|': 'union', '&': 'meet', '^': 'xor', "'": 'except',
         '<=': 'subset', '=': 'equal', '!=': 'different'}
OUTBIT = 'o1[t]:bv[1]'
OTHER = 'i3:tau := in console'


def members(col, rows, choices):
    """Run the independent update judge's clock on each representative."""
    mask = 0
    for i, word in enumerate(WORDS):
        trace = rows | {t: dict(o1=b, i2=0, o2=0, o9=0) for t, b in enumerate(word)}
        flags = col.blank
        for t in range(col.warm, len(word)):
            keys = {id(f): col.comparison(f, trace, t) for f in col.atoms}
            # Only run date zero matters inside the O over o9. The
            # comparison at each other date is behind a false guard.
            # Every comparison active at a future date must be defined.
            if t >= 0:
                assert all(k is None for k in keys.values())
            free = choices if t == -len(rows) else {}
            flags = col.tick(flags, trace, t, keys, {k: free.get(k, False) for k in keys.values()})
        if flags[0]:
            mask |= 1 << i
    return MEMBERS[mask]


def columns(texts, past, definitions, dropped, compared):
    """Enumerate both values together on every completion of this run."""
    cols = [Update(text, past, definitions) for text in texts]
    unread = [(t, name) for t, row in cols[0].past.items() for name, v in row.items() if v is None]
    # The only never-played comparisons are inside O at run date 0. They
    # read o9, or the o1 of the date before the run.
    # In an update each occurrence gets its own choice, even with identical
    # text. Between values that are compared, equal text has one truth and
    # `!=` the opposite one (README, Comparing updates).
    missing = [f for col in cols for f in col.atoms
               if any(g[:2] == ('io', 'o9') or g[:3] == ('io', 'o1', ('t', -1)) for g in parts(f))]
    gaps = {id(f): (repr(f[2:]), f[1] == '!=') if compared else (id(f), False) for f in missing}
    truths = list(dict.fromkeys(key for key, _ in gaps.values()))
    for history in Update.completions(cols[0].past, unread):
        variants = []
        for rows in Update.completions(history, dropped):
            for bits in product(BITS, repeat=len(truths)):
                truth = dict(zip(truths, bits))
                choices = {f: truth[key] ^ negated for f, (key, negated) in gaps.items()}
                variants.append(tuple(members(col, rows, choices) for col in cols))
        yield variants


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
    # other where it is not. Only a sample that they share keeps them apart.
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
        # Two samples read apart would leave a program.
        assert any(COMBINE[op](a, z) for g in groups for a, _ in g for h in groups for _, z in h)
        proof = f'No program is left at any of {sum(map(len, sets))} pasts, so u is 0 and no rule changes.'
        return None, proof, ['no Updated specification', 'o1 ' + ' '.join([str(old)] * (n + 2))]
    depends = any(any(s != group[0] for s in group) for group in sets)
    # Keep refusals attributable to the unread input or the history
    # gap alone.
    assert not (depends and common)
    if kind == 'unread':
        # Solving each history separately would always accept here.
        assert len(sets) == 1 << n and all(group[0] for group in sets)
    taken = bool(common) and not depends
    counts = ', '.join(str(len(s)) for group in sets for s in group)
    proof = f'The pasts allow {counts} program classes respectively. {len(common)} of 255 fit all.'
    if taken:
        checks = ['no no update was performed|the rule was not applied']
        proof += ' The offer forces the changed bit.'
    else:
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
        # Every accepted offer fixes one date or all of them. At a
        # free date the running rule holds without any trade-off.
        if taken:
            assert possible == ({b} if date in (None, t) else set(BITS))
        out.append(possible.pop() if len(possible) == 1 else old)
    if taken:
        assert tuple(out[-2:]) in {w[:2] for w in words}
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
    groups = list(columns(bodies, past, () if quoted else definitions, dropped, op in RELATION))
    rows = [pair for group in groups for pair in group]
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
        'unread': 'The fixed or shifted dates and the past operator share i2.',
        'complement': 'A program can miss both uniform replies on different paths.',
        'missing': 'A comparison at the absent o9 has one truth wherever it stands.' if compare
            else 'Each comparison at the absent o9 has its own truth.',
        'dropped': 'All reads of the discarded o2 share one bit.',
        'quoted': f'The quotation remembers o2[0] = {b} through recall().',
    }[kind]
    if kind == 'complement':
        # A fresh input can choose between the two constant words.
        both = 1 | (1 << (len(WORDS)-1))
        assert all(both not in a | z and not a & z for a, z in rows)
        sources[0] += "'"
        rows = [(PROGRAMS - a, z) for a, z in rows]
    if kind == 'unread' and op in ('=', '!=') and n > 1:
        # Join equals meet iff the operands coincide. Symmetric
        # difference with a common third set is an involution.
        a, z = sources
        if n == 2:
            sources = [f'({a} | {z})', f'({a} & {z})']
            rows = [(x | y, x & y) for x, y in rows]
        else:
            extra = rule(f'{OUTBIT} = {b}', date)
            mask = members(Update(extra, past), {}, {})
            sources = [f'({s} ^ {literal(extra)})' for s in sources]
            rows = [(x ^ mask, y ^ mask) for x, y in rows]
    if not compare:
        taken, proof, checks = judge_offer(groups, op, kind, n, date, old)
        if op == "'":
            sources[1] += "'"

    for mirror in BITS:
        a, z = reversed(sources) if mirror else sources
        if compare:
            answers = [RELATION[op](y, x) if mirror else RELATION[op](x, y) for x, y in rows]
            # `!=` is the negation of `=`, so one past that tells them apart is enough
            truth = any(answers) if op == '!=' else all(answers)
            proof = (f'{sum(answers)} of {len(answers)} pasts satisfy {op}. '
                     + ('One is enough.' if op == '!=' else 'All must.'))
            send = 'i1[t]'
            test = f'{a} {op} {z}'
            checks = []
            result = 'T' if truth else 'F'
        else:
            symbol = '&' if op == "'" else op
            send = f'{a} {symbol} {z}'
            # Comparing u with 0 asks each past for a program (judge_offer). Only
            # taking the update asks one program of all.
            test = 'u[t] = 0'
            truth = taken is None
            result = 'empty' if truth else 'taken' if taken else 'refused'
        flag = f'(({test}) <-> o3[t]:bv[1] = 1)'
        spec = ' && '.join([*running, f'u[t] = {send}', flag])
        prompts = [*setup, f'run {steps} steps G ({spec})', *(idle * (n-1)),
                   *offered, *(idle * (steps-n))]
        signal = 'o3 ' + ' '.join(['x'] * (n-1) + [str(int(truth))])
        lines = [data, *('right ' + x for x in [signal, *checks]), *('> ' + s for s in prompts)]
        name = f'compared_judged_{label}_{"mirror" if mirror else "direct"}'
        comment = f'# {fact} {proof} This is a choice of this implementation.'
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
    assert counts == {'T': 60, 'F': 24, 'taken': 36, 'refused': 36, 'empty': 12}, counts
    header = (f'# Generated by python3 -B tests/update_oracle/compared.py --seed {seed}\n'
              f"# {len(blocks)} questions. Comparisons on o3 give {counts['T']} T and {counts['F']} F. "
              f"Offers give {counts['taken']} taken, {counts['refused']} refused and {counts['empty']} empty.\n"
              '# For offers o3 reports u[t] = 0 and o1 tests the next two steps.')
    print(header)
    return '\n\n'.join([header, *blocks]) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seed', type=int, default=SEED)
    cli.add_argument('--check', action='store_true')
    args = cli.parse_args()
    sys.exit(write(OUT, corpus(args.seed), args.check))
