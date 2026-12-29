"""Check printed qelim answers outside Tau. Run with the path to tau.

The generator uses oracle.py's wrapping integer terms. The two binders range
over the whole type, as do the free names. Tau is asked only for qelim.
The reader accepts the numeric syntax of the answers, never a binder.
"""

import argparse
import itertools
import random
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import oracle as O
from oracle_common.syntax import Tokens

TOKEN = re.compile(r"\s*(\{\s*-?\d+\s*\}|(?:bv|int)(?:\[\d+\])?|min|max|abs|"
                   r"<<|>>|!?[<>]=?|!=|&&|\|\||[abTF01(),:'+*/%!&|^=\-])")
INVERSE = {'!<': '>=', '!>': '<=', '!<=': '>', '!>=': '<'}
# The Boolean operations on terms bind more tightly than arithmetic (tau.tgf).
LEVEL = {op: i for i, ops in enumerate([
    ['||'], ['&&'], [*O.REL, *INVERSE], ['<<', '>>'], ['+', '-'],
    ['*', '/', '%'], ['|'], ['^'], ['&']
], 1) for op in ops}


def read_answer(text, env):
    """Read the printed formula into oracle.py tuples. Infer omitted types
    from the other operands. A bare 1 denotes all the bits of its type."""
    tokens = Tokens(text, TOKEN)
    peek, take = tokens.peek, tokens.take
    default = env['a']

    def typename(word):
        if word in (O.INT, O.BV):
            return word, default[1]
        family, width = word[:-1].split('[')
        return family, int(width)

    def expr(level=1):
        tok = take()
        if tok == '(' and re.fullmatch(r'(bv|int)(\[\d+\])?', peek() or ''):
            ty = typename(take())
            take(')')
            a = ('cast', ty, expr(LEVEL['&'] + 1))
        elif tok == '(':
            a = expr()
            take(')')
        elif tok in ('!', '-'):
            a = ('!' if tok == '!' else 'neg', expr(3 if tok == '!' else LEVEL['&'] + 1))
        elif tok in ('min', 'max', 'abs'):
            take('(')
            a = (tok, expr())
            if tok in ('min', 'max'):
                take(',')
                a += (expr(),)
            take(')')
        elif tok in ('T', 'F'):
            zero = ('const', 0, default)
            a = ('=' if tok == 'T' else '!=', zero, zero)
        else:
            ty = None
            if peek() == ':':
                take()
                ty = typename(take())
            if tok in ('a', 'b'):
                if ty and ty != env[tok]:
                    raise ValueError(f'free name {tok} has changed type')
                a = ('var', tok)
            else:
                number = int(tok[1:-1]) if tok.startswith('{') else -int(tok)
                a = ('const', number, ty)
        while peek() == "'":
            take()
            a = ('not', a)
        while peek() is not None:
            op = peek()
            implicit = op in ('a', 'b', '(', 'min', 'max', 'abs', '0', '1') or op.startswith('{')
            if implicit:
                op = '&'
            if LEVEL.get(op, 0) < level:
                break
            if not implicit:
                take()
            a = (INVERSE.get(op, op), a, expr(LEVEL[op] + 1))
        return a

    def known(e):
        op = e[0]
        if op == 'var':
            return env[e[1]]
        if op == 'const':
            return e[2]
        if op == 'cast':
            return e[1]
        if op in ('<<', '>>'):
            return known(e[1])
        return next((t for child in e[1:] if (t := known(child))), None)

    def typed(e, ty=None):
        op = e[0]
        if op == 'var':
            return e
        if op == 'const':
            t = e[2] or ty or default
            return ('const', O.wrap(e[1], t), t)
        if op == 'cast':
            return ('cast', e[1], typed(e[2], known(e[2]) or default))
        if op in O.REL:
            ty = known(e) or default
        if op in ('<<', '>>'):
            word = ty or known(e[1]) or default
            return (op, typed(e[1], word), typed(e[2], (O.BV, word[1])))
        return (op, *(typed(c, ty) for c in e[1:]))

    tree = expr()
    if peek() is not None:
        raise ValueError('trailing token ' + peek())
    return typed(tree)


def question(rng, ty, depth, names, operation=None, variant=0):
    """Two levels of Boolean connectives with one or two numeric binders."""
    free = [('var', n) for n in names]
    bound = [('var', n) for n in 'xy'[:depth]]
    prefix = [(rng.choice(['ex', 'all']), v[1]) for v in bound]

    def atom(x, t):
        k = ('const', rng.choice(O.values(ty)), ty)
        u = rng.choice([x, ('+', x, k), ('-', x, k), ('-', k, x)])
        for _ in range(rng.randrange(3)):
            s = rng.choice(free + [k])
            u = (rng.choice(['min', 'max']), u, s)
        if rng.randrange(2):
            u, t = t, u
        f = (rng.choice(list(O.REL)), u, t)
        return ('!', f) if rng.randrange(3) == 0 else f

    def join(a, b):
        return (rng.choice(['&&', '||']), a, b)

    if operation is None:
        f = join(join(atom(bound[0], free[0]), atom(bound[-1], free[-1])),
                 join(atom(bound[-1], rng.choice(free + bound[:depth - 1])),
                      atom(bound[0], ('const', rng.choice(O.values(ty)), ty))))
    else:
        x, a, b = bound[-1], free[0], free[-1]
        factor = bound[0] if depth == 2 else a
        u, v = x, factor
        square = operation == 'square'
        if square:
            operation, v = '*', x
        elif variant == 3:
            u, v = factor, x
        elif variant == 4:
            u = (rng.choice(['+', '-']), x, b)
        if operation in ('<<', '>>') and ty[0] == O.INT:
            v = ('cast', (O.BV, ty[1]), v)
        rel = rng.choice(list(O.REL)) if variant else '='
        f = (rel, (operation, u, v), b)
        if variant == 1 and (square or operation == '*'):
            product = (operation, u, v)
            f = ('&&', ('<', product, b), ('>', x if square else product, a))
        elif variant == 3 and square:
            f = ('&&', f, ('=', ('&', (operation, u, v), a), ('const', 0, ty)))
        elif variant:
            other = atom(x, a) if variant != 2 else ('=', ('&', x, a), ('const', 0, ty))
            f = ('&&' if variant == 2 else rng.choice(['&&', '||']), f, other)
        if depth == 2:
            f = join(f, (rng.choice(list(O.REL)), bound[0], a))
    t = O.tname(ty)
    body = re.sub(r'\b[ab]\b', lambda m: m[0] + ':' + t, O.ftext(f))
    text = ' '.join(f'{q} {x}:{t}' for q, x in prefix) + ' ' + body
    return prefix, f, text


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('tau')
    args.add_argument('--seed', type=int, default=1229)
    args.add_argument('--count', type=int, default=12, help='cases per width and family')
    opts = args.parse_args()
    rng = random.Random(opts.seed)
    words = random.Random(opts.seed)
    operations = ('/', '%', '<<', '>>', 'square', '*')
    checked = questions = 0
    for family, width in itertools.product((O.BV, O.INT), range(1, 5)):
        ty = family, width
        for i in range(opts.count + len(operations) * (1 + opts.count)):
            if i < opts.count:
                names = 'ab' if i % 4 >= 2 else 'a'
                prefix, tree, text = question(rng, ty, i % 2 + 1, names)
            else:
                names = 'ab'
                j, op = divmod(i - opts.count, len(operations))
                depth = 2 if j and j % 2 == 0 else 1
                prefix, tree, text = question(words, ty, depth,
                                              names, operations[op], j % 5)
            env = dict.fromkeys(names + 'xy', ty)
            questions += 1
            process = subprocess.run([opts.tau, '--benchmarks', 'false', '--color', 'false',
                                      '-e', 'overflow on. qelim ' + text],
                                     text=True, capture_output=True, check=True)
            out = re.sub(r'\x1b\[[0-9;]*m', '', process.stdout + process.stderr)
            answers = re.findall(r'^%\d+:[ \t]*(.*)$', out, re.M)
            if len(answers) != 1 or 'kept a quantifier' in out or 'Error' in out:
                raise ValueError(f'{text}\n{out}')
            try:
                answer = read_answer(answers[0], env)
                for vs in itertools.product(O.values(ty), repeat=len(names)):
                    vals = dict(zip(names, vs))
                    wanted = O.closed(prefix, env, tree, False, vals)
                    if O.holds(answer, env, vals, False) != wanted:
                        raise AssertionError(f'{vals} should give {wanted}')
                    checked += 1
            except Exception:
                print(f'qelim {text}\nanswer {answers[0]}')
                raise
    print(f'{questions} questions, {checked} assignments checked (seed {opts.seed})')


if __name__ == '__main__':
    main()
