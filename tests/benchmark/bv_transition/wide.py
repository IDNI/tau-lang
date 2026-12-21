"""Generate a two-direction 64-bit payout verifier with exact guard arithmetic."""
from pathlib import Path

MAX = 2**64 - 1
INITIAL = (997 * 2**53, 1997 * 2**53)
FEE, SCALE = 997, 1000
# Three equal digits must cover D, while both biased sides must fit.
N = 3
B = 1 << 25
K = SCALE * N * (B - 1)
PACK = B**2
OFFSET = FEE + SCALE
assert SCALE * MAX < B**N and 2*B*K <= MAX
assert (OFFSET+1)*PACK <= MAX
assert SCALE * (MAX*MAX // B**N) + 2*K <= MAX


def num(n):
    return '{'+str(n)+'}:bv[64]'


def payout(x, y, a, q):
    """Check the high bucket first, then compare the remainder with D."""
    v = f'({y} - {q})'

    def high(s):
        return f'({s} / {num(B)})'

    def digit(s, i):
        part = high(s) if i == 1 else s
        if i == 2:
            return f'({s} / {num(PACK)})'
        return f'({part} % {num(B)})'

    def column(s, t, fee, k):
        products = [f'({digit(s,i)} * {digit(t,k-i)})' for i in range(k+1)]
        total = products[0] if k == 0 else '(' + ' + '.join(products) + ')'
        return f'({num(fee)} * {total})'

    def tail(s, t, fee):
        # Merge degrees 3 and 4 without expanding the top two digits of t.
        return (f'({num(fee)} * (({digit(s,1)} * {digit(t,2)})'
                f' + ({digit(s,2)} * {high(t)})))')

    carry = num(K)
    digits = []
    for k in range(N):
        bias = num(B*K) if k == 0 else f'({num((B-1)*K)} + {carry})'
        pos, neg = column(a, v, FEE, k), column(x, q, SCALE, k)
        raw = f'(({bias} + {pos}) - {neg})'
        carry = high(raw)
        digits.append(f'({raw} % {num(B)})')

    bucket = (f"({carry} + {tail(a,v,FEE)})"
              f" = ({num(K)} + {tail(x,q,SCALE)})")

    # Compare in radix PACK. The low subtraction can borrow up to OFFSET
    # because the two fee-weighted pieces of D are not normalized.
    low = f'(({digits[1]} * {num(B)}) + {digits[0]})'

    def weighted(op):
        return (f'(({num(FEE)} * ({a} {op} {num(PACK)}))'
                f' + ({num(SCALE)} * ({x} {op} {num(PACK)})))')

    credit = f"((({num(OFFSET*PACK)} + {low}) - {weighted('%')}) / {num(PACK)})"
    upper = f"({digits[2]} + {credit}) < ({num(OFFSET)} + {weighted('/')})"
    return bucket, upper


def generate():
    o, p = ('o1[t]:bv[64]', 'o2[t]:bv[64]')
    x, y = (s.replace('[t]', '[t-1]') for s in (o, p))
    d, a, q, m = (f'i{i}[t]:bv[64]' for i in range(1, 5))
    hold = f'({o} = {x} && {p} = {y})'

    def side(k, left, right, s, t, otherwise):
        guards = [f'{d} = {num(k)}', f'{a} > {num(0)}',
                  f'{a} <= {num(MAX)} - {s}', f'{q} > {num(0)}',
                  f'{q} >= {m}', f'{q} < {t}',
                  *payout(s, t, a, q)]
        test = ' &&\n'.join(guards)
        return f'(({test}) ? ({left} = {s} + {a} && {right} = {t} - {q}) : {otherwise})'
    body = side(0, o, p, x, y, side(1, p, o, y, x, hold))
    return (f'o1[0]:bv[64] = {num(INITIAL[0])} && o2[0]:bv[64] = {num(INITIAL[1])}'
            f' &&\nalways {body}.\n')


if __name__ == '__main__':
    Path(__file__).with_name('wide.tau').write_text(generate())
