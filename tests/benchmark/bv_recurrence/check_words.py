# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Differential check across limb boundaries, including large odd inverses."""
import random
import subprocess
import sys

from replay import measure


def check(binary, w, rng):
    q = 1 << w
    def word():
        return rng.randrange(q)
    def fmt(v):
        return f"{{{v}}}:bv[{w}]"
    def stream(k):
        return f"{k}:bv[{w}]"
    # M = [[2,a],[b,c]], det = 2c-ab is odd. Both raw and solved
    # state matrices are invertible, hence no lag row can vanish.
    a, b, c = word() | 1, word() | 1, word()
    d, e, f, g = word(), word(), word(), word()
    x, y = word(), word()
    inv = pow(2*c-a*b, -1, q)
    X, Y, A, B, U = map(stream, ("o1[t]", "o2[t]", "o1[t-1]", "o2[t-1]", "i1[t]"))
    spec = (f"{stream('o2[0]')} = {fmt(y)} && always ("
            f"{fmt(2 % q)} * {X} + {Y} * {fmt(a)} = {A} - {fmt(d)} * {U} + {fmt(f)} && "
            f"{fmt(b)} * {X} + {fmt(c)} * {Y} = {B} + {U} * {fmt(e)} - {fmt(g)}) && "
            f"{stream('o1[0]')} = {fmt(x)}.")
    lines, expected = [spec], [(x, y)]
    for u in [0, 1, q-1] + [word() for _ in range(13)]:
        r, s = x-d*u+f, y+e*u-g
        x, y = ((c*r-a*s)*inv) % q, ((2*s-b*r)*inv) % q
        lines.append(f"i1 {u:0{w}b}")
        expected.append((x, y))
    status = measure(binary, "plan", lines, expected, w)[0]
    if status != "ok":
        raise ValueError((w, spec, status))


def boundary(binary, n):
    def v(i, t):
        return f"o{i}[{t}]:bv[8]"
    start = " && ".join(f"{v(i,'0')} = {{0}}:bv[8]" for i in range(1, n+1))
    step = " && ".join(f"{v(i,'t')} = {v(i,'t-1')} + i{i}[t]:bv[8]" for i in range(1, n+1))
    event = " ".join(f"i{i} 00000001" for i in range(1, n+1))
    p = subprocess.run([binary, "plan"], text=True, capture_output=True,
                       input=f"{start} && always ({step}).\n{event}\n", timeout=12)
    if n > 32:
        if p.returncode != 11:
            raise ValueError((n, p.returncode))
        return
    rows = [dict(a.split("=") for a in line.split()[1:]) for line in p.stdout.splitlines()
            if line.startswith("out ")]
    if p.returncode or rows != [{f"o{i}": f"{t:08b}" for i in range(1, n+1)} for t in (0, 1)]:
        raise ValueError((n, p.returncode, p.stderr[-200:]))


if __name__ == "__main__":
    rng = random.Random(6582411)
    widths = (1, 2, 4, 8, 24, 31, 32, 33, 63, 64, 65, 96, 127, 128, 129, 192,
              223, 255, 256, 257, 320, 383, 384)
    for width in widths:
        for _ in range(4):
            check(sys.argv[1], width, rng)
    for count in (32, 33):
        boundary(sys.argv[1], count)
    print(len(widths)*4, "coupled systems x 16 transitions and size boundaries passed")
