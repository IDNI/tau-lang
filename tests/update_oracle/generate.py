"""Write a seeded corpus for tests/repl/check_regressions.cmake."""
import argparse
import sys
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
from random import Random

sys.path.insert(0, str(Path(__file__).resolve().parent))
from judge import Update, SeesPlayed, TAKEN, HISTORY, UNREAD, IMPOSSIBLE
from oracle_common.repl import Quota, write
from oracle_common.syntax import stream

SEED = 12292026
UNREAD_SEED = 29122026
QUESTIONS_SEED = 653701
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
    'once': 'The once begins at step 0 of the update, so no played step is its witness.',
    'historically': 'The history begins at step 0 of the update, where its guard holds.',
    'since': 'A witness at a played step is none for a since that begins at step 0 of the update.',
    'nested': 'The outer once has no witness from step 0 of the update on.',
    'goal': 'The goal can wait only until its clock expires.',
    'change': 'The first change can witness the goal after a missing comparison.',
    'fixed': 'Fixed negative positions count back from the new origin.',
    'ahead': 'Both witnesses are played steps, and the once does not see them.',
    'call': 'Expand the predicate before looking for missing operands.',
    'meet': 'Both offers have the same past and constrain the same outputs.',
    'other_input': 'The first future input can also differ from the file.',
    'played_input': 'The copy in the running rule made the earlier input known.',
    'second': 'The first update introduced a stream with just one played bit.',
    'continuation': 'A played bit can rule out every continuation independently of the gap.',
    'revisit': 'The once is false at every step, so only a step after the first meets the goal.',
    'later': 'The next step constrains the trace on which the comparison would count.',
    'prediction': 'A program cannot promise the next input before seeing it.',
}

HISTORIES = {
    'two_tests': 'The two guards cover both values of one unread sample. Their demands must agree.',
    'fixed': 'At the first step the fixed and shifted reads ask about the same bit.',
    'dates': 'Different unread dates vary independently, even in one input file.',
    'some_steps': 'A known bit can settle the disjunction before the unknown one matters.',
    'star': 'Only the starred comparison skips the unread bit. Inequality is false there.',
    'clock': 'The later start skips the unread row but still copies the played one.',
    'once': 'The once does not see the row before the update. The lookback reads it.',
    'once_now': 'The once begins with the first new input, so the unread row does not matter.',
    'ahead': 'One next output answers the inputs from step 0 of the update on.',
    'historically': 'The history begins with the first new input, so the unread row does not matter.',
    'since': 'The since has no witness before step 0 of the update.',
    'goal': 'Two dates allow both outputs, one date requires a common answer.',
    'quantifier': 'The bound bit is fixed by the input in each history. The output must work in both.',
    'new': 'Unless the two input tests cover both bits, a never-played comparison can decide.',
    'clock_new': 'Starting one step later shields the new stream and the unread input together.',
    'dropped': 'Two tests of a discarded output still refer to one value.',
    'boundary': 'Only a retained step can supply the old output, even when it was constant.',
    'discarded_input': 'The file row was read and then dropped. Both reads still see one bit.',
    'second': 'The second offer reads the value forced by the first, even after the old rule resumes.',
    'together': 'Two tests of the unread input can cover both a discarded and a never-played row.',
}


# What a past operator sees decides these. They are chosen by the answers it would give if it
# saw the played steps too, half of them taken, and answered by the rule.
OWN_START = ('once', 'historically', 'since', 'nested', 'ahead', 'revisit', 'once_now')


@dataclass
class Sample:
    files: list
    commands: list
    past: list
    offers: list
    definitions: tuple = ()
    keep: int = 32
    resumes: dict = field(default_factory=dict)
    copy: bool = False


def play_first(text, prompts, past):
    # README: "A rule that looks back reads the values the run played".
    # The first offer is carried by the penultimate row. Record just the
    # output it forces in the row that will carry the second offer.
    prompts[-1] = text
    status, rows = Update(text, past[:-1]).judge()
    if status != TAKEN or len(rows[0]) != 1:
        raise ValueError(text)
    past[-1].update(rows[0])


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
        play_first(f'G (o9[t]:bv[1] = {v})', prompts, past)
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

    # README: an update takes effect at the next step. Two rows after the offer.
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
    resumes = {'o9': past[-1]['o9']} if 'o9' in past[-1] else {}
    return Sample(files, commands, past, offers, tuple(definitions), resumes=resumes, copy=bool(files))


def draw_history(family, rng, probes):
    """Draw a played prefix, its observation schedule and an offer together."""
    two = ('dates', 'some_steps', 'clock', 'dropped', 'boundary', 'discarded_input', 'second', 'together')
    n = rng.randint(2 if family in two else 1, 3)
    b, q, v, w = (rng.randrange(2) for _ in range(4))
    k = rng.randint(1, 2)
    data = [rng.randrange(2) for _ in range(n + 2)]
    if family in ('ahead', 'once_now', 'since', 'historically', 'clock_new'):
        data[n] = q if family == 'historically' else 1 - q
    past = [{'o1': b} for _ in range(n)]
    rules = [f'o1[t]:bv[1] = {b}']
    prompts = ['F'] * (n - 1)
    commands, files, resumes = [], [], {}
    keep = 32
    if family in ('dropped', 'boundary', 'discarded_input', 'together'):
        keep = rng.randrange(1, n) if family == 'dropped' else 1
        if family == 'boundary' and w:
            keep = rng.choice((0, 2))
        commands.append(f'set revision-history-steps {keep}')

    # In the suite the run need never read the file again. In the
    # separate draw its copy is live from the first new step on.
    copy = probes and family not in ('dropped', 'boundary')
    if family not in ('dropped', 'boundary'):
        # README, Streams: "A step that does not read the stream
        # leaves its row unread". No file bit fills a hole in the past.
        files.append('input i2 ' + ' '.join(map(str, data)))
        commands.append('i2:bv[1] := in file("i2")')
        for row in past:
            row['i2'] = None
        guards = [f'[t >= {n}]'] if copy else []
        if family in ('some_steps', 'clock', 'discarded_input'):
            j = n - (1 if family == 'clock' else 2)
            past[j]['i2'] = past[j]['o2'] = data[j]
            guards.append(f'[t = {j}]')
        if guards:
            rules.append('((' + ' || '.join(guards) + ') -> o2[t]:bv[1] = i2[t]:bv[1])')

    last = 'i2[t-1]:bv[1]'
    bit = f'{last} = {q}'
    send = f'o3[t]:bv[1] = {v}'
    join = rng.choice(('||', '<->'))
    first = f'[run = {n}]' if probes else '[t = 0]'
    if family == 'two_tests':
        body = f'({bit} -> {send}) && ({last} != {q} -> o3[t]:bv[1] = {w})'
    elif family == 'fixed':
        body = f'{first} -> ({send} <-> ({bit} || i2[-1]:bv[1] = {w}))'
    elif family == 'dates':
        body = f'{first} -> ({send} <-> (i2[t-2]:bv[1] = {q} <-> i2[-{k}]:bv[1] = {q}))'
    elif family == 'some_steps':
        body = f'{first} -> ({send} <-> (i2[t-2]:bv[1] = {q} || {last} = {w}))'
    elif family == 'star':
        op = rng.choice(('=', '!='))
        body = f'{send} <-> (i2[t-1*]:bv[1] {op} {w} || {bit})'
    elif family == 'clock':
        start = rng.choice((f'[t >= {w}]', f'[run >= {n+w}]'))
        body = f'{start} -> ({send} <-> i2[t-2]:bv[1] = {q})'
    elif family == 'once':
        once = f'O ([run = {n-1}] && i2[t]:bv[1] = {w})'
        body = f'{first} -> ({send} <-> ({once} || {bit}))'
    elif family in ('once_now', 'ahead'):
        read = stream('o3', int(family == 'ahead'))
        body = f'{read}:bv[1] = {v} {join} O (i2[t]:bv[1] = {q})'
    elif family == 'historically':
        body = f'{send} {join} H (i2[t]:bv[1] = {q})'
    elif family == 'since':
        body = f'{send} {join} ([t >= 0] S (i2[t]:bv[1] = {q}))'
    elif family == 'goal':
        body = f'[t < {k}] && ({send} <-> i2[-1]:bv[1] = {q})'
    elif family == 'quantifier':
        body = f'ex x:bv[1] (x = {last} && (x = {q} {join} {send}))'
    elif family in ('new', 'together'):
        gap = f'o9[t-1]:bv[1] = {v}'
        if family == 'together':
            gap = f'(o1[-2]:bv[1] = {b} && {gap})'
        body = f'{first} -> ({bit} || {last} = {w} || {gap})'
    elif family == 'clock_new':
        body = f'[t >= {w}] -> ({bit} || o9[t-1]:bv[1] = {v})'
    elif family == 'dropped':
        old = f'o1[-{n}]:bv[1]'
        body = f'{first} -> ({send} <-> ({old} = {q} || {old} = {w}))'
    elif family == 'boundary':
        body = f'{first} -> ({send} <-> o1[t-2]:bv[1] = {q})'
    elif family == 'discarded_input':
        body = f'{first} -> ({send} <-> (i2[t-2]:bv[1] = {q} || i2[-2]:bv[1] = {w}))'
    elif family == 'second':
        # README, An update about some steps: "plays 0 once, and then
        # 1 again." The next update sees the actual play in between.
        rules.append(f'o7[t]:bv[1] = {b}')
        for row in past:
            row['o7'] = b
        play_first(f'o7[0]:bv[1] = {1-b}', prompts, past)
        resumes['o7'] = b
        body = f'{first} -> ({send} <-> (o7[t-1]:bv[1] = {w} || {bit}))'
    else:
        raise ValueError(family)

    op = 'F' if family == 'goal' else 'G'
    offer = f'G (o1[t]:bv[1] = {1-b}) && {op} ({body})'
    commands.append('i1:tau := in console')
    commands.append(f'run {n+2} steps G (u[t] = i1[t] && ' + ' && '.join(rules) + ')')
    commands.extend(prompts + [offer, 'F', 'F'])
    return Sample(files, commands, past, [offer], keep=keep, resumes=resumes, copy=copy)


def question(sample, judge=Update):
    files, past = sample.files, sample.past
    inputs = [{'i2': int(b)} for b in files[0].split()[-2:]] if files else []
    update = judge(sample.offers, past, sample.definitions, keep=sample.keep)
    answer, rows = update.judge(2, inputs)
    # README: "the update is not in force, and nothing changed".
    # The running output is constant. Every taken offer here forces o1.
    if answer == TAKEN:
        checks = ['no no update was performed|the rule was not applied']
    else:
        # A copy gated to one old date does not persist after refusal.
        rows = [{k: v for k, v in past[-1].items() if k != 'o2'}] * 2
        checks = ['text no update was performed']
        if answer == UNREAD:
            name, = {name for _, name in update.unread}
            checks.append('text ' + name)
        elif answer == HISTORY and not update.dropped:
            checks.append('text the update reads|a past operator of the update depends|the revision cannot read')
        elif answer == IMPOSSIBLE:
            checks.append('text no program|is unsat|reduces to F')
    # README: "The parts an update does not touch play on as if
    # there had been none". Preserve the independent copy and any rule
    # that resumes after a forced step.
    if sample.copy:
        rows = [dict(row, o2=inp['i2']) for row, inp in zip(rows, inputs)]
    rows = [row | sample.resumes for row in rows]
    for name in sorted(set().union(*(row.keys() for row in past + rows))):
        if name.startswith('o'):
            values = [str(row.get(name, 'x')) for row in past + rows]
            checks.append(name + ' ' + ' '.join(values))
    block = [*files, *('right ' + c for c in checks), *('> ' + line for line in sample.commands)]
    return answer, '\n'.join('\t' + line for line in block)


# Questions whose right answer the program does not give yet.
OPEN = {
    'unplayed_once_from_step_0_01',
    'unplayed_once_from_step_0_03',
    'unplayed_historically_from_step_0_01',
    'unplayed_historically_from_step_0_04',
    'unplayed_since_from_step_0_01',
    'unplayed_since_from_step_0_04',
    'unplayed_nested_from_step_0_01',
    'unplayed_nested_from_step_0_02',
    'unplayed_nested_from_step_0_03',
    'unplayed_nested_from_step_0_04',
    'unplayed_ahead_from_step_0_01',
    'unplayed_ahead_from_step_0_02',
    'unplayed_ahead_from_step_0_03',
    'unplayed_ahead_from_step_0_04',
    'unplayed_revisit_from_step_0_01',
    'unplayed_revisit_from_step_0_02',
    'unread_once_from_step_0_01',
    'unread_once_from_step_0_02',
    'unread_once_now_from_step_0_01',
    'unread_once_now_from_step_0_04',
    'unread_ahead_from_step_0_01',
    'unread_ahead_from_step_0_02',
    'unread_historically_from_step_0_02',
    'unread_historically_from_step_0_03',
    'unread_since_from_step_0_02',
    'unread_since_from_step_0_04',
}


def corpus(seed, each=EACH, unread=False, probes=False):
    rng = Random(seed)
    counts, seen = Counter(), set()
    blocks = ['# Generated by tests/update_oracle/generate.py; do not edit by hand.']
    families = HISTORIES if unread else FAMILIES
    prefix = 'probe' if probes else 'unread' if unread else 'unplayed'
    for family, reason in families.items():
        quota = Quota(each)
        for _ in quota.attempts(1000):
            sample = draw_history(family, rng, probes) if unread else draw(family, rng)
            key = tuple(sample.files + sample.commands)
            if key in seen:
                continue
            seen.add(key)
            answer, block = question(sample)
            chosen = question(sample, SeesPlayed)[0] if family in OWN_START else answer
            index = quota.take(chosen == TAKEN)
            if index:
                counts[answer] += 1
                name = f'{prefix}_{family}_{answer.replace(" ", "_")}_{index:02}'
                if family in OWN_START:
                    name = f'{prefix}_{family}_from_step_0_{sum(quota.count.values()):02}'
                mark = '\topen\n' if name in OPEN else ''
                blocks.append(f'# {reason}\n{name}\n{mark}{block}')
    print('seed', seed, dict(counts))
    return '\n\n'.join(blocks) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--unread', action='store_true', help='only unread and dropped histories')
    cli.add_argument('--questions', action='store_true', help='larger draw outside the suite')
    cli.add_argument('--seed', type=int)
    cli.add_argument('--each', type=int, help='taken, and refused, in each family')
    cli.add_argument('--output', type=Path)
    cli.add_argument('--check', action='store_true', help='compare, write nothing')
    args = cli.parse_args()
    here = Path(__file__).resolve().parent
    suites = here.parent / 'repl/regressions'
    draws = [(False, SEED, EACH, suites / 'updates_unplayed.txt'),
             (True, UNREAD_SEED, EACH, suites / 'updates_unread.txt')]
    if args.questions:
        draws = [(True, QUESTIONS_SEED, 7, here / 'questions.txt')]
    elif args.unread:
        draws = draws[1:]
    elif any(x is not None for x in (args.output, args.seed, args.each)):
        draws = draws[:1]
    failed = 0
    for unread, seed, each, path in draws:
        body = corpus(seed if args.seed is None else args.seed,
                      each if args.each is None else args.each, unread, args.questions)
        failed |= write(args.output or path, body, args.check)
    sys.exit(failed)
