"""Generate a two-direction 64-bit payout verifier with exact guard arithmetic."""
from pathlib import Path

B, N = 2**22, 3
K = 1000*N*(B-1) + 1997
MAX = 2**64-1
INITIAL = (997 * 2**53, 1997 * 2**53)
assert B**N > MAX and 2*B*K <= MAX


def num(n):
    return '{'+str(n)+'}:bv[64]'


def limb(x, i):
    if i:
        x = f'({x} / {num(B**i)})'
    return f'({x} % {num(B)})' if i < N-1 else x


def residual(x, y, a, q, upper):
    # Returns K + floor((R - upper*D)/B^(2*N-1)).
    z = num(K)
    for k in range(2*N-1):
        pairs = [(j, k-j) for j in range(N) if 0 <= k-j < N]

        def conv(s, t, fee):
            terms = [f'({limb(s, i)} * {limb(t, j)})' for i, j in pairs]
            return '('+num(fee)+' * ('+' + '.join(terms)+'))'
        plus = conv(a, f'({y} - {q})', 997)
        minus = conv(x, q, 1000)
        if k < N and upper:
            minus = (f'({minus} + ({num(997)} * {limb(a,k)})'
                     f' + ({num(1000)} * {limb(x,k)}))')
        z = f'((({num((B-1)*K)} + {z} + {plus}) - {minus}) / {num(B)})'
    return z


def generate():
    o, p = ('o1[t]:bv[64]', 'o2[t]:bv[64]')
    x, y = (s.replace('[t]', '[t-1]') for s in (o, p))
    d, a, q, m = (f'i{i}[t]:bv[64]' for i in range(1, 5))
    hold = f'({o} = {x} && {p} = {y})'

    def side(k, left, right, s, t, otherwise):
        guards = [f'{d} = {num(k)}', f'{a} > {num(0)}',
                  f'{a} <= {num(MAX)} - {s}', f'{q} > {num(0)}',
                  f'{q} >= {m}', f'{q} < {t}',
                  f'{residual(s,t,a,q,False)} >= {num(K)}',
                  f'{residual(s,t,a,q,True)} < {num(K)}']
        test = ' &&\n'.join(guards)
        return f'(({test}) ? ({left} = {s} + {a} && {right} = {t} - {q}) : {otherwise})'
    body = side(0, o, p, x, y, side(1, p, o, y, x, hold))
    return (f'o1[0]:bv[64] = {num(INITIAL[0])} && o2[0]:bv[64] = {num(INITIAL[1])}'
            f' &&\nalways {body}.\n')


if __name__ == '__main__':
    Path(__file__).with_name('wide.tau').write_text(generate())
