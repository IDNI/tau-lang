"""Write a seeded corpus for tests/repl/check_regressions.cmake."""
import argparse
import sys
from collections import Counter
from pathlib import Path
from random import Random

sys.path.insert(0, str(Path(__file__).resolve().parent))
from judge import Update, TAKEN, HISTORY, IMPOSSIBLE
from oracle_common.repl import Quota, write
from oracle_common.syntax import stream

SEED = 12292026
EACH = 2  # taken, and refused, in each family of the suite
FAMILIES = {
    'self': 'Self-equality is guaranteed only where the sample exists.',
    'zero': 'Meeting with zero cannot settle a comparison on a missing row.',
    'twice': 'The two occurrences beside the negation can disagree.',
    'before': 'A played bit guards a read just before the run began.',
    'clocks': 'The local clock starts at zero while run counts the played rows.',
    'iff': 'Each side of the equivalence has its own comparison.',
    'branches': 'The condition is written once even when both branches use it.',
    'quantifier': 'Try both bits with the same truth for the independent comparison.',
    'once': 'The once includes the played part of the run.',
    'historically': 'The history includes each step before the stream arrived.',
    'since': 'A right witness needs the left side only strictly after it.',
    'nested': 'The inner history ends at the witness of the outer once.',
    'goal': 'The goal can wait only until its clock expires.',
    'change': 'The first change can witness the goal after a missing comparison.',
    'fixed': 'Fixed negative positions count back from the new origin.',
    'ahead': 'The past witness reads one row ahead of its own date.',
    'call': 'Expand the predicate before looking for missing operands.',
    'meet': 'Both offers have the same past and constrain the same outputs.',
    'other_input': 'The first future input can also differ from the file.',
    'played_input': 'The copy in the running rule made the earlier input known.',
    'second': 'The first update introduced a stream with just one played bit.',
    'continuation': 'A played bit can rule out every continuation independently of the gap.',
    'revisit': 'Both chances at the goal revisit the same comparison at the same date.',
    'later': 'The next step constrains the trace on which the comparison would count.',
    'prediction': 'A program cannot promise the next input before seeing it.',
}


def draw(family, rng):
    """Build the actual offers and the history alongside the prompt that plays it."""
    n = rng.randint(2 if family in ('ahead', 'second') else 1, 3)
    b, v, q = (rng.randrange(2) for _ in range(3))
    k = rng.randint(1, 2)
    j = rng.randrange(n)
    out = 'o1[t]:bv[1]'
    new = stream('o9', -k) + ':bv[1]'
    p = f'{new} = {q}'
    self_eq = f'{new} = {new}'
    check = f'{out} = {v}'
    old = f'o1[t-1]:bv[1] = {v}'
    marker = f'G ({out} = {1-b})'
    rules = [f'{out} = {b}']
    past = [{'o1': b} for _ in range(n)]
    commands, files, definitions = [], [], []
    prompts = ['F'] * (n - 1)
    if family in ('other_input', 'played_input', 'prediction'):
        data = [rng.randrange(2) for _ in range(n + 2)]
        data[n] = 1 - q
        files.append('input i2 ' + ' '.join(map(str, data)))
        commands.append('i2:bv[1] := in file("i2")')
        rules.append('o2[t]:bv[1] = i2[t]:bv[1]')
        for i, row in enumerate(past):
            row['i2'] = row['o2'] = data[i]

    if family == 'self':
        guard = rng.choice((f'[t >= {v+k-1}]', f'[run >= {n+v+k-1}]'))
        clause = f'G ({guard} -> {self_eq})'
    elif family == 'zero':
        clause = f'G (({new} & 0) = 0 || {check} || [t > {q}])'
    elif family == 'twice':
        clause = f'G ([t = 0] -> ({p} || !({p}) || {old}))'
    elif family == 'before':
        missing = stream('o1', -n-1) + ':bv[1]'
        atom = rng.choice((f'{missing} = {q}', f'{missing} = o1[t-1]:bv[1]',
                           f'({missing} & o1[t-1]:bv[1]) = 0'))
        clause = f'G ([t = 0] -> ({old} || {atom}))'
    elif family == 'clocks':
        clause = f'G (([run < {n+v}] && [t < {k}]) -> {p})'
    elif family == 'iff':
        other = rng.choice((p, f'{new} = o1[t-1]:bv[1]'))
        clause = f'G ([t > 0] || (({p}) <-> ({other})) || {check})'
    elif family == 'branches':
        marker = ''
        clause = f'G (({p}) ? {out} = {1-b} : {check})'
    elif family == 'quantifier':
        if rng.randrange(2):
            body = f'ex x:bv[1] ((x = {v} && x = o1[t-1]:bv[1]) || {p})'
        else:
            body = f'all x:bv[1] (x != {v} || x = o1[t-1]:bv[1] || {p})'
        clause = f'G ([t = 0] -> ({body}))'
    elif family == 'once':
        clause = f'O (([run = {j}] && o9[t]:bv[1] = {q}) || ([t = 0] && {check}))'
    elif family == 'historically':
        clause = f'H ([run < {j}] || [t >= 0] || {check} || o9[t]:bv[1] = {q})'
    elif family == 'since':
        clause = f'(({check} || {p}) S [run = {n-v}])'
    elif family == 'nested':
        clause = f'O ([run = {j}] && H ({check} || o9[t]:bv[1] = {q}))'
    elif family == 'goal':
        clause = f'F ([t < {k+v}] && {self_eq})'
    elif family == 'change':
        rules.append(f'o3[t]:bv[1] = {q}')
        for row in past:
            row['o3'] = q
        clause = (f'G (o3[t]:bv[1] = {v}) && '
                  f'F (o3[t-{n}]:bv[1] != o3[t-{n+1}]:bv[1])')
    elif family == 'fixed':
        clause = f'(o1[-{j+1}]:bv[1] = {v} || o9[-{k}]:bv[1] = {q})'
    elif family == 'ahead':
        # The last played step sees the first output of the update.
        clause = (f'O (([run = {n-2}] && o9[t+1]:bv[1] = {q}) || '
                  f'([run = {n-1}] && o1[t+1]:bv[1] = {v}))')
    elif family == 'call':
        definitions.append('same(x:bv[1]) := ' + rng.choice(('x = x', '(x & 0) = 0')))
        clause = f'G ([t >= {k-1+v}] -> same({new}))'
    elif family == 'meet':
        clause = f'G ([t = 0] -> ({check} || {p}))'
    elif family == 'other_input':
        clause = f'G (([t = 0] && i2[t]:bv[1] = {q}) -> ({check} || {self_eq}))'
    elif family == 'played_input':
        clause = (f'G ([t = 0] -> (i2[t-{j+1}]:bv[1] = {v} || '
                  f'i2[t-{n+1}]:bv[1] = o1[t-1]:bv[1]))')
    elif family == 'second':
        first = f'G (o9[t]:bv[1] = {v})'
        prompts[-1] = first
        taken, rows = Update(first, past[:-1]).judge()
        if taken != TAKEN:
            raise ValueError(first)
        past[-1]['o9'] = rows[0]['o9']
        clause = f'G ([t > 0] || o9[t-1]:bv[1] = {q} || o9[t-2]:bv[1] = {v})'
    elif family == 'continuation':
        clause = f'G ([t = 0] -> {old}) && F ([t <= {k}] && {self_eq})'
    elif family == 'revisit':
        clause = f'F ([t < {1+v}] && (O ([run = {j}] && o9[t]:bv[1] = {q}) <-> [t = 0]))'
    elif family == 'later':
        clause = (f'G ([t = 1] -> o3[t-1]:bv[1] = {q}) && '
                  f'G ([t = 0] -> (o3[t]:bv[1] = {v} || {self_eq}))')
    elif family == 'prediction':
        clause = (f'G ([t = 0] -> ({old} || o3[t]:bv[1] = i2[t+1]:bv[1])) && '
                  f'G ({out} = {1-b} || o3[t-1]:bv[1] = {q})')
    else:
        raise ValueError(family)

    # README: "takes effect at the next step". Two rows after the offer.
    # In a meet the console asks i1 before i2, also at each idle step.
    commands.extend(definitions)
    commands.append('i1:tau := in console')
    sender = 'i1[t]'
    if family == 'meet':
        offers = [marker, clause]
        if q:
            offers.reverse()
        if k == 1:
            commands.append('i2:tau := in console')
            sender += ' & i2[t]'
            prompts *= 2
        else:
            offers = [' & '.join('{ ' + part + ' }:tau' for part in offers)]
    else:
        offers = [' && '.join(filter(None, (marker, clause)))]
    commands.append(f'run {n+2} steps G (u[t] = {sender} && ' + ' && '.join(rules) + ')')
    commands.extend(prompts + offers + ['F'] * (2 * len(offers)))
    return files, commands, past, offers, definitions


def question(sample):
    files, commands, past, offers, definitions = sample
    inputs = [{'i2': int(b)} for b in files[0].split()[-2:]] if files else []
    answer, rows = Update(offers, past, definitions).judge(2, inputs)
    # README: "the update is not in force, and nothing changed".
    # The running output is constant. Every taken offer here forces o1.
    if answer == TAKEN:
        checks = ['no no update was performed|the rule was not applied']
    else:
        rows = [past[-1]] * 2
        checks = ['text no update was performed']
        if answer == HISTORY:
            checks.append('text the update reads|a past operator of the update depends|the revision cannot read')
        elif answer == IMPOSSIBLE:
            checks.append('text no program|is unsat|reduces to F')
    # README: "The parts an update does not touch play on as if
    # there had been none". The copy is untouched. The second offer
    # mentions only already played o9 values at its one live step.
    if inputs:
        rows = [dict(row, o2=inp['i2']) for row, inp in zip(rows, inputs)]
    if 'o9' in past[-1]:
        rows = [dict(row, o9=past[-1]['o9']) for row in rows]
    for name in sorted(set().union(*(row.keys() for row in rows))):
        if name.startswith('o'):
            values = [str(row.get(name, 'x')) for row in past + rows]
            checks.append(name + ' ' + ' '.join(values))
    block = [*files, *('right ' + c for c in checks), *('> ' + line for line in commands)]
    return answer, '\n'.join('\t' + line for line in block)


def corpus(seed, each=EACH):
    rng = Random(seed)
    counts, seen = Counter(), set()
    blocks = [f'# Generated by tests/update_oracle/generate.py with seed {seed}.']
    for family, reason in FAMILIES.items():
        quota = Quota(each)
        for _ in quota.attempts(1000):
            sample = draw(family, rng)
            key = tuple(sample[0] + sample[1])
            if key in seen:
                continue
            seen.add(key)
            answer, block = question(sample)
            index = quota.take(answer == TAKEN)
            if index:
                counts[answer] += 1
                name = f'unplayed_{family}_{answer.replace(" ", "_")}_{index:02}'
                blocks.append(f'# {reason}\n{name}\n{block}')
    print('seed', seed, dict(counts))
    return '\n\n'.join(blocks) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seed', type=int, default=SEED)
    cli.add_argument('--each', type=int, default=EACH, help='taken, and refused, in each family')
    cli.add_argument('--output', type=Path, default=Path(__file__).resolve().parents[1] / 'repl/regressions/updates_unplayed.txt')
    cli.add_argument('--check', action='store_true', help='compare, write nothing')
    args = cli.parse_args()
    sys.exit(write(args.output, corpus(args.seed, args.each), args.check))
