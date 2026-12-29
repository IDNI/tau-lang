"""Print regression questions with answers computed from the value equations.

python3 tests/second_order_oracle/turned.py --seed 1229 --count 10

For unsigned rotations with right hand side x1, restrict to the n
one-hot tuples. A solution on those tuples extends by linearity. For
random examples use every corner, with one column for each f(corner).
The two cells a=0,1 may choose their columns independently.
"""

import argparse
import random


def solve(rows):
    """Bit zero is the right hand side. Return a solution or None."""
    basis = {}
    for row in rows:
        while row > 1:
            i = row.bit_length() - 1
            if i not in basis:
                basis[i] = row
                break
            row ^= basis[i]
        if row == 1:
            return None
    values = 1
    for i, row in sorted(basis.items()):
        if (row & values).bit_count() % 2:
            values |= 1 << i
    return values >> 1


def question(moves, base, rhs):
    names = [f'x{i + 1}' for i in range(len(moves[0]))]
    calls = []
    for move in moves:
        args = [names[i] + ("'" if flip else "") for i, flip in move]
        calls.append('f(' + ','.join(args) + ')')
    return (f'ex f:bf<{base}>[{len(names)}->1] all {",".join(names)}:{base} '
            f'({" ^ ".join(calls)}) = {rhs}')


def rotations():
    for n in (5, 13, 21):
        moves = [[((i + j) % n, False) for i in range(n)] for j in range(3)]
        rows = []
        for i in range(n):
            row = int(i == 0)
            for move in moves:
                for k, (slot, _) in enumerate(move):
                    if slot == i:
                        row ^= 2 << k
            rows.append(row)
        values = solve(rows)
        print('# On the one-hot tuples', end=' ')
        if values is None:
            print('the equations are inconsistent.')
        else:
            print('take the sum of letters', ', '.join(
                str(i + 1) for i in range(n) if (values >> i) & 1) + '.')
        print(f'turned_three_rotations_{n}')
        print('\tright', 'T' if values is not None else 'F')
        print('\t> sat', question(moves, 'sbf', 'x1'), end='\n\n')


def sample(rng, index):
    n = rng.randint(2, 6)
    identity = [(i, False) for i in range(n)]
    powers = [identity]
    while len(powers) == 1:
        turn = [(i, rng.getrandbits(1)) for i in rng.sample(range(n), n)]
        at = turn
        while at != identity:
            powers.append(at)
            at = [(at[i][0], at[i][1] ^ sign) for i, sign in turn]
    moves = rng.sample(powers, rng.randint(2, len(powers)))
    i, j = rng.sample(range(n), 2)
    rhs = [f'x{i + 1}', f'(x{i + 1} & x{j + 1})', '1', '0']
    forms = rng.sample(range(len(rhs)), 2)
    rows = [[], []]
    for x in range(1 << n):
        row = 0
        for move in moves:
            y = sum((((x >> k) & 1) ^ flip) << l for l, (k, flip) in enumerate(move))
            row ^= 2 << y
        bits = [(x >> i) & 1, (x >> i) & (x >> j) & 1, 1, 0]
        for a in range(2):
            rows[a].append(row | bits[forms[a]])
    ok = [solve(r) is not None for r in rows]
    base = rng.choice(['sbf', 'bv[1]', 'bv[2]'])
    slug = f'turned_random_{index}'
    print(f'# All {1 << n} corner equations with a=0 and a=1 give {ok}.')
    print(slug)
    if ok[0] == ok[1]:
        print('\tright', 'T' if ok[0] else 'F')
        print('\t> sat', question(moves, base, rhs[forms[0]]))
    else:
        text = question(moves, base, f"((a' & {rhs[forms[0]]}) | (a & {rhs[forms[1]]}))")
        print('\tright T')
        print(f'\t> valid all a:{base} (({text}) <-> a = {ok.index(True)})')
    print()


def masked(rng, index):
    """The product loses one factor after the last control is opened."""
    n = 1 + index % 2
    names = ['x', 'y'][:n]
    pin = rng.randrange(1 << n)
    bits = [(pin >> i) & 1 for i in range(n)]
    mask = ' & '.join(v if bit else v + "'" for v, bit in zip(names, bits))
    args = ','.join(names)
    fixed = ','.join(map(str, bits))
    op = rng.choice(['&', '|', '^'])
    j = rng.randrange(n)
    rows = []
    for x in range(1 << n):
        for z in range(2):
            term = (x >> j) & 1
            rhs = {'&': term & z, '|': term | z, '^': term ^ z}[op]
            row = (2 << (2 * x + 1 - z)) | rhs
            if x != pin:
                row ^= 2 << (2 * x + z)
            rows.append(row)
    base = rng.choice(['sbf', 'bv[2]'])
    print(f'# At {fixed} the product cancels the first value. Solve the corner rows.')
    print(f'closure_random_{index}')
    print('\tright', 'T' if solve(rows) is not None else 'F')
    print(f'\t> sat ex f:bf<{base}>[{n+1}->1] all {args},z:{base} '
          f"(f({args},z) ^ f({args},z') ^ (({mask}) & (f({args},z) & f({fixed},z)))) "
          f'= ({names[j]} {op} z)\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seed', type=int, default=1229)
    parser.add_argument('--count', type=int, default=10)
    parser.add_argument('--openings', action='store_true')
    args = parser.parse_args()
    if not args.openings:
        rotations()
    source = random.Random(args.seed)
    for index in range(args.count):
        (masked if args.openings else sample)(source, index)
