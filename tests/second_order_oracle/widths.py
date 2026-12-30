"""Generate widths_judged.txt with Python integers and complete call tables.

    python3 -B tests/second_order_oracle/widths.py [--seed N] [--check]

All call arguments have explicit types. There is no search for a type that
would make a comparison true. First close each signature from the arguments
and body in its own mode, then check the head and the actual comparison.
"""
import argparse
from collections import Counter
from itertools import product
from pathlib import Path
from random import Random
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from numeric_oracle import oracle as num
from oracle_common.repl import write

OUT = Path(__file__).resolve().parents[1] / 'repl/regressions/widths_judged.txt'
SEED = 301226
REVERSE = {'=': '=', '!=': '!=', '<': '>', '<=': '>=', '>': '<', '>=': '<='}

# Argument widths in order. A single argument to + or * is used twice.
# The result of f replaces one variable in the caller's integer expression.
# The two mode changes are written between the definition and the question.
# No row supplies a verdict or the width inferred for a call.
CASES = (
    # name, operation, widths, annotations on f, context
    ('carry',         '+',   (2, 3), 'parameters', 'direct'),
    ('carry_on',      '+',   (3,),   'head',       'to_on'),
    ('two_sums',      '+',   (2,),   'inferred',   'add'),
    ('wrap_sum',      '+',   (3,),   'parameters', 'to_off'),
    ('product_on',    '*',   (2, 2), 'inferred',   'to_on'),
    ('low_product',   '*',   (2, 2), 'both',       'cast3'),
    ('square_in_max', '*',   (2,),   'parameters', 'max'),
    ('wrap_square',   '*',   (2,),   'inferred',   'to_off'),
    ('min_call',      'min', (3, 2), 'inferred',   'direct'),
    ('min_on',        'min', (2, 4), 'both',       'to_on'),
    ('signed_min',    'min', (2, 3), 'parameters', 'add'),
    ('wide_min',      'min', (3, 2), 'head',       'cast4'),
    ('max_call',      'max', (2, 3), 'inferred',   'to_on'),
    ('signed_max',    'max', (4, 2), 'both',       'direct'),
    ('max_in_sum',    'max', (3, 2), 'inferred',   'add'),
    ('low_max',       'max', (2, 4), 'parameters', 'cast2'),
    ('extend',        'bv4', (2,),   'inferred',   'direct'),
    ('trim_on',       'bv2', (4,),   'both',       'to_on'),
    ('trim_in_sum',   'bv2', (3,),   'parameters', 'add'),
    ('two_casts',     'bv2', (3,),   'head',       'cast4'),
    # Type checks. A small number fits on either side even when the
    # widths differ. A cast on the call cannot repair a false signature.
    ('sum_beside2',   '+',   (2,),   'inferred',   'side2'),
    ('sum_beside4',   '+',   (2,),   'parameters', 'side4'),
    ('product_side',  '*',   (2, 2), 'head',       'side3'),
    ('min_beside2',   'min', (2, 3), 'parameters', 'side2'),
    ('min_beside4',   'min', (3, 2), 'inferred',   'side4'),
    ('max_beside4',   'max', (2, 3), 'both',       'side4'),
    ('cast_beside3',  'bv2', (4,),   'inferred',   'side3'),
    ('sum_head',      '+',   (2,),   'both',       'head2'),
    ('max_head',      'max', (2, 3), 'both',       'head4'),
    ('product_arg',   '*',   (2,),   'parameters', 'arg3'),
)


def call_table(op, args, annotations, context, reverse):
    """Build f and its caller in dependency order. Enumerate even unused bits."""
    names = 'ab'[:len(args)]
    env = dict(zip(names, args))
    a, b = ('var', 'a'), ('var', names[-1])
    if op.startswith('bv'):
        body = ('cast', (num.BV, int(op[-1])), a)
    else:
        body = (op, b, a) if reverse else (op, a, b)
    exact = context != 'to_off'
    result = num.type_of(body, env, exact)
    head = (num.BV, int(context[-1])) if context.startswith('head') else result
    params = ', '.join(n + (':' + num.tname(t) if annotations in ('parameters', 'both') else '')
                       for n, t in env.items())
    suffix = ':' + num.tname(head) if annotations in ('head', 'both') else ''
    define = f'f({params}){suffix} := {num.text(body)}'
    commands = ['overflow off' if exact else 'overflow on', define]
    actual = ((num.BV, int(context[-1])),) if context.startswith('arg') else args
    issue = ''
    if head != result:
        issue = f'The head declares {num.tname(head)}.'
    if args != actual:
        issue = f'The parameter needs {num.tname(args[0])}, the call gives {num.tname(actual[0])}.'

    variables = ', '.join('xy'[:len(args)])
    call = f'f({variables})'
    inner = ('var', call)
    expr = inner
    if context == 'add':
        expr = ('+', inner, ('var', 'x'))
    elif context == 'max':
        expr = ('max', ('var', 'x'), inner)
    elif context.startswith(('cast', 'head')):
        expr = ('cast', (num.BV, int(context[-1])), inner)
    outer_env = {call: result, 'x': args[0]}
    caller_exact = context != 'to_on'
    outer = num.type_of(expr, outer_env, caller_exact)
    assert 2 <= result[1] <= 4 and 2 <= outer[1] <= 4
    use = num.text(expr)
    if context in ('add', 'max'):
        # The command alone gives both h and its callee any open types.
        commands.append(f'h({variables}) := {use}')
        use = f'h({variables})'
    if context in ('to_off', 'to_on'):
        commands.append('overflow off' if context == 'to_off' else 'overflow on')
    side = (num.BV, int(context[-1])) if context.startswith('side') else outer
    if outer != side:
        issue = f'The sides have different types {num.tname(outer)} and {num.tname(side)}.'
    results = {}
    for row in product(*map(num.values, args)):
        v = num.value(body, env, dict(zip(names, row)), exact)
        results[row] = num.value(expr, outer_env, {call: v, 'x': row[0]}, caller_exact)
    why = f'The body of f has type {num.tname(result)} under {commands[0]}.'
    if expr != inner:
        why += f' The enclosing term has type {num.tname(outer)}.'
    return commands, use, actual, side, results, issue, why


def corpus(seed):
    rng = Random(seed)
    blocks, seen, counts = [], set(), Counter()
    for i, (name, op, widths, annotations, context) in enumerate(CASES):
        family = num.INT if name.startswith('signed') else num.BV
        args = tuple((family, w) for w in widths)
        # A wrap or a narrowing must actually drop a bit. Probe a high
        # row in those tables, an extremum over all rows otherwise.
        narrow = op.startswith('bv') and int(op[-1]) < widths[0]
        pin = narrow or context in ('to_off', 'cast2', 'cast3')
        corner = tuple(max(num.values(t)) for t in args)
        if narrow:
            corner = (rng.randrange(1 << int(op[-1]), 1 << widths[0]),)
        if context == 'cast2':
            # The maximum changes if we narrow its operands first.
            corner = (3, rng.randrange(12, 15))
        low = op == 'min' and family == num.INT
        if pin:
            relation = '=' if i % 2 == 0 else '!='
            quant = rng.choice(('ex', 'all'))
        elif op == 'min' and not low:
            # The wider operand can exceed the maximum attainable minimum.
            relation, quant = ('<=', 'all') if i % 2 == 0 else ('>', 'ex')
        elif i % 2 == 0:
            relation, quant = rng.choice(('=', '<=' if low else '>=')), 'ex'
        else:
            relation, quant = rng.choice(('!=', '>' if low else '<')), 'all'
        small = rng.randrange(4)
        for mirror in (False, True):
            commands, use, actual, side, table, issue, why = call_table(
                op, args, annotations, context, mirror)
            k = table[corner] if pin else (min if low else max)(table.values())
            if issue:
                k = small
            literal = num.lit(k, side)
            rel = REVERSE[relation] if mirror else relation
            # Keep an invalid head and its call in one command. A second
            # command could fail just because the definition was absent.
            definitions = commands.pop() + '. ' if context.startswith('head') else ''
            atom = f'{literal} {rel} {use}' if mirror else f'{use} {rel} {literal}'
            binders = ' '.join(f'{quant} {n}:{num.tname(t)}' for n, t in zip('xy', actual))
            verb = 'sat' if quant == 'ex' else 'valid'
            if pin and not issue:
                guard = ' && '.join(f'{n} = {num.lit(v, t)}' for n, v, t in zip('xy', corner, args))
                connective = '&&' if quant == 'ex' else '->'
                atom = f'({guard}) {connective} ({atom})'
            commands.append(f'{verb} {definitions}{binders} ({atom})')
            if issue:
                right = 'refused'
                why += ' ' + issue
            else:
                passes = []
                for row, x in table.items():
                    if pin and row != corner:
                        passes.append(quant == 'all')
                    else:
                        passes.append(num.REL[rel](k, x) if mirror else num.REL[rel](x, k))
                right = 'T' if (any if quant == 'ex' else all)(passes) else 'F'
                if pin:
                    point = ', '.join(f'{n} = {v}' for n, v in zip('xy', corner))
                    why += f' At {point} the compared value is {table[corner]}.'
                else:
                    why += f' Range {min(table.values())} to {max(table.values())}.'
                why += f' {sum(passes)} of {len(table)} argument rows pass.'
            if mirror:
                assert table == original and right == first
            else:
                original, first = table, right
            assert tuple(commands) not in seen
            seen.add(tuple(commands))
            counts[right] += 1
            label = 'right' if mirror else 'left'
            lines = [f'# {why}', f'widths_judged_{name}_{label}', '\tright ' + right]
            blocks.append('\n'.join(lines + ['\t> ' + line for line in commands]))
    assert counts == {'T': 20, 'F': 20, 'refused': 20}, counts
    header = (f'# Generated by python3 -B tests/second_order_oracle/widths.py --seed {seed}\n'
              f"# {len(blocks)} questions, {counts['T']} T, {counts['F']} F, {counts['refused']} refusals.")
    print(header)
    return '\n\n'.join([header, *blocks]) + '\n'


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--seed', type=int, default=SEED)
    cli.add_argument('--check', action='store_true')
    args = cli.parse_args()
    sys.exit(write(OUT, corpus(args.seed), args.check))
