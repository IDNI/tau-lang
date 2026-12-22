#!/usr/bin/env python3
"""Specifications for the independent temporal suite: a random generator in
Tau syntax and hand-written groups, with the expected answers computed by
game_oracle.py, and the writer of the REPL cases
(tests/repl/commands/test_repl-temporal_independent*.cmake).

  python3 gen_specs.py emit OUTDIR [--seed N]    write the cmake files
  python3 gen_specs.py list GROUP                print a group's formulas

Every formula is over bv[1] streams: inputs i1, i2 and outputs o1, o2, o3.
"""
import os
import random
import signal
import zlib
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game_oracle as G   # noqa: E402

INS = ['i1', 'i2']
OUTS = ['o1', 'o2', 'o3']


# ---------------------------------------------------------------------------
# random pieces

def r_stream(rng, ins=INS, outs=OUTS, pin=0.45):
    if ins and (not outs or rng.random() < pin):
        return rng.choice(ins)
    return rng.choice(outs)


def r_atom(rng, offs=(0,), ins=INS, outs=OUTS, tc=0.0, tcmax=3):
    """A comparison of a stream read with a constant or another read."""
    if tc and rng.random() < tc:
        op = rng.choice(['=', '!=', '<', '>', '<=', '>='])
        return ('tc', op, rng.randint(0, tcmax))
    x = r_stream(rng, ins, outs)
    a = ('rd', x, rng.choice(offs))
    op = rng.choice(['=', '=', '!='])
    if rng.random() < 0.6:
        b = ('c', rng.randint(0, 1))
    else:
        for _ in range(10):
            y = r_stream(rng, ins, outs)
            b = ('rd', y, rng.choice(offs))
            if b != a:
                break
        else:
            b = ('c', 1)
    if rng.random() < 0.5:
        a, b = b, a
    if a[0] == 'c' and b[0] == 'c':
        b = ('rd', x, 0)
    return ('cmp', op, a, b)


def r_bool(rng, leaf, depth):
    """A Boolean combination of leaves."""
    if depth <= 0 or rng.random() < 0.4:
        return leaf()
    k = rng.choice(['and', 'or', 'imp', 'not', 'and', 'or', 'iff', 'xor'])
    if k == 'not':
        return ('not', r_bool(rng, leaf, depth - 1))
    return (k, r_bool(rng, leaf, depth - 1), r_bool(rng, leaf, depth - 1))


def r_past(rng, depth, atom):
    """A past formula over atoms (no future operator inside)."""
    if depth <= 0 or rng.random() < 0.3:
        return atom()
    k = rng.choice(['S', 'Tr', 'O', 'H', 'and', 'or', 'not', 'S', 'O', 'H'])
    if k in ('O', 'H', 'not'):
        return (k, r_past(rng, depth - 1, atom))
    return (k, r_past(rng, depth - 1, atom), r_past(rng, depth - 1, atom))


def r_ltl(rng, depth, atom, ops=('G', 'F', 'U', 'R', 'W', 'S', 'Tr', 'O', 'H'),
          past_depth=1):
    """A temporal formula: future operators over future/past/Boolean
    operands; past operators only over past formulas."""
    if depth <= 0 or rng.random() < 0.25:
        if rng.random() < 0.15 and any(o in ops for o in G.PAST):
            return r_past(rng, past_depth, atom)
        return atom()
    k = rng.choice(list(ops) + ['and', 'or', 'not', 'imp'])
    if k in G.PAST:
        sub = lambda: r_past(rng, past_depth - 1, atom)
        if k in ('O', 'H'):
            return (k, sub())
        return (k, sub(), sub())
    if k in ('G', 'F', 'not'):
        return (k, r_ltl(rng, depth - 1, atom, ops, past_depth))
    return (k, r_ltl(rng, depth - 1, atom, ops, past_depth),
            r_ltl(rng, depth - 1, atom, ops, past_depth))


def fixed_atom(rng, ins=INS, outs=OUTS, kmax=2):
    x = r_stream(rng, ins, outs)
    k = rng.randint(0, kmax)
    if rng.random() < 0.7:
        return ('cmp', rng.choice(['=', '!=']), ('fx', x, k), ('c', rng.randint(0, 1)))
    y, j = r_stream(rng, ins, outs), rng.randint(0, kmax)
    if (y, j) == (x, k):
        return ('cmp', '=', ('fx', x, k), ('c', 1))
    return ('cmp', '=', ('fx', x, k), ('fx', y, j))


def conj(fs):
    out = fs[0]
    for f in fs[1:]:
        out = ('and', out, f)
    return out


def r_spec_general(rng):
    """Random specification with any operator: a Boolean combination of
    temporal statements, with step-0 fixed reads now and then. No read
    back (a read back beside until, release, weak until, since or trigger
    is a separate question)."""
    nouts = rng.choice([1, 1, 2, 2, 3])
    nins = rng.choice([0, 1, 1, 2])
    ins, outs = INS[:nins], OUTS[:nouts]
    offs = rng.choice([(0,), (0,), (0, 1)])
    atom = lambda: r_atom(rng, offs, ins, outs, tc=0.08)
    patom = lambda: r_atom(rng, (0,), ins, outs)
    parts = []
    for _ in range(rng.choice([1, 2, 2, 3])):
        parts.append(r_ltl(rng, rng.choice([1, 2, 2, 3]), atom, past_depth=1))
    if rng.random() < 0.2:
        parts.append(fixed_atom(rng, ins, outs))
    f = parts[0]
    for p in parts[1:]:
        f = (rng.choice(['and', 'and', 'or', 'imp']), f, p)
    # keep every relative read under a temporal operator
    if G.free_t(f):
        f = ('G', f)
    _ = patom
    return f


# ---------------------------------------------------------------------------
# structured groups

def r_gr1(rng):
    """(env init && G env safety && GF env goals) -> (sys init && G sys
    safety && GF sys goals), each part optional; safety over the current
    step and the next one."""
    nins, nouts = rng.choice([(1, 1), (1, 2), (2, 1), (2, 2)])
    ins, outs = INS[:nins], OUTS[:nouts]
    cur = lambda: r_atom(rng, (0,), ins, outs)
    def nxt_env():
        # the next input from the current step
        a = ('cmp', rng.choice(['=', '!=']), ('rd', rng.choice(ins), 1),
             rng.choice([('c', 0), ('c', 1), ('rd', r_stream(rng, ins, outs), 0)]))
        return ('imp', r_bool(rng, cur, 1), a) if rng.random() < 0.7 else a
    def nxt_sys():
        a = ('cmp', rng.choice(['=', '!=']), ('rd', rng.choice(outs), 1),
             rng.choice([('c', 0), ('c', 1), ('rd', r_stream(rng, ins, outs), rng.choice([0, 1]))]))
        return ('imp', r_bool(rng, cur, 1), a) if rng.random() < 0.6 else a
    A, Gs = [], []
    if rng.random() < 0.3:
        A.append(('cmp', '=', ('fx', rng.choice(ins), 0), ('c', rng.randint(0, 1))))
    if rng.random() < 0.5:
        A.append(('G', nxt_env()))
    for _ in range(rng.choice([0, 1, 1, 2])):
        A.append(('G', ('F', r_bool(rng, cur, 1))))
    if rng.random() < 0.4:
        Gs.append(('cmp', '=', ('fx', rng.choice(outs), 0), ('c', rng.randint(0, 1))))
    for _ in range(rng.choice([0, 1, 1, 2])):
        Gs.append(('G', rng.choice([nxt_sys, lambda: r_bool(rng, cur, 2)])()))
    for _ in range(rng.choice([1, 1, 2])):
        Gs.append(('G', ('F', r_bool(rng, cur, 1))))
    g = conj(Gs)
    return ('imp', conj(A), g) if A else g


def r_gf(rng):
    """Conjunctions of G, F, GF and FG statements over Boolean bodies."""
    nins, nouts = rng.choice([(0, 1), (1, 1), (1, 2), (2, 1), (2, 2), (0, 2)])
    ins, outs = INS[:nins], OUTS[:nouts]
    offs = rng.choice([(0,), (0,), (0, 1)])
    atom = lambda: r_atom(rng, offs, ins, outs, tc=0.05)
    parts = []
    for _ in range(rng.choice([2, 2, 3, 3, 4])):
        kind = rng.choice(['G', 'F', 'GF', 'FG'])
        b = r_bool(rng, atom, rng.choice([0, 1, 2]))
        if kind == 'G':
            parts.append(('G', b))
        elif kind == 'F':
            parts.append(('F', b))
        elif kind == 'GF':
            parts.append(('G', ('F', b)))
        else:
            parts.append(('F', ('G', b)))
    return conj(parts)


def r_pastbody(rng):
    """Past operators inside the bodies of G, F and GF."""
    nins, nouts = rng.choice([(1, 1), (1, 2), (2, 1), (2, 2), (0, 2)])
    ins, outs = INS[:nins], OUTS[:nouts]
    atom = lambda: r_atom(rng, (0,), ins, outs)
    parts = []
    for _ in range(rng.choice([1, 2, 2, 3])):
        p = r_past(rng, rng.choice([1, 2, 2]), atom)
        body = r_bool(rng, lambda: rng.choice([p, atom()]), rng.choice([1, 2]))
        kind = rng.choice(['G', 'G', 'F', 'GF', 'Giff'])
        if kind == 'Giff':
            body = ('iff', ('cmp', '=', ('rd', rng.choice(outs), 0), ('c', 1)), p)
            parts.append(('G', body))
        elif kind == 'GF':
            parts.append(('G', ('F', body)))
        else:
            parts.append((kind, body))
    return conj(parts)


def r_lookback(rng):
    """G, F, GF, FG statements and fixed steps with guarded reads back and
    reads ahead; fixed steps inside the bodies too."""
    nins, nouts = rng.choice([(0, 1), (1, 1), (1, 2), (0, 2), (2, 1)])
    ins, outs = INS[:nins], OUTS[:nouts]
    parts = []
    for _ in range(rng.choice([1, 2, 2, 3])):
        kind = rng.choice(['G', 'G', 'F', 'GF', 'FG'])
        k = rng.choice([1, 1, 2])
        def atom():
            r = rng.random()
            if r < 0.4:
                x = r_stream(rng, ins, outs)
                y = r_stream(rng, ins, outs)
                a = ('cmp', rng.choice(['=', '!=']), ('rd', x, 0), ('rd', y, -rng.randint(1, k)))
                return a
            if r < 0.55:
                return ('cmp', '=', ('rd', r_stream(rng, ins, outs), rng.choice([0, 1])),
                        ('fx', r_stream(rng, ins, outs), rng.randint(0, 2)))
            return r_atom(rng, (0, 1), ins, outs)
        body = r_bool(rng, atom, rng.choice([0, 1, 1, 2]))
        back = [d for d in G.offsets(body) if d < 0]
        if back:
            kk = -min(back)
            if kind in ('G', 'FG') or rng.random() < 0.5:
                body = ('imp', ('tc', '>', kk - 1), body) if kind in ('G', 'FG') \
                    else ('and', ('tc', '>=', kk), body)
            else:
                body = ('and', ('tc', '>=', kk), body)
        if kind == 'GF':
            parts.append(('G', ('F', body)))
        elif kind == 'FG':
            parts.append(('F', ('G', body)))
        else:
            parts.append((kind, body))
    for _ in range(rng.choice([0, 1, 1, 2])):
        parts.append(fixed_atom(rng, ins, outs))
    rng.shuffle(parts)
    return conj(parts)


def r_step0(rng):
    """Parts with no future operator (read at step 0 only) beside always
    and sometimes parts."""
    nins, nouts = rng.choice([(0, 1), (1, 1), (1, 2), (0, 2), (2, 1)])
    ins, outs = INS[:nins], OUTS[:nouts]
    atom = lambda: r_atom(rng, (0,), ins, outs)
    s0 = r_past(rng, rng.choice([1, 2]), atom)
    while s0[0] not in G.PAST:
        s0 = r_past(rng, 2, atom)
    others = []
    for _ in range(rng.choice([1, 1, 2])):
        kind = rng.choice(['G', 'F', 'GF', 'Gpast'])
        b = r_bool(rng, atom, rng.choice([0, 1]))
        if kind == 'Gpast':
            others.append(('G', r_bool(rng, lambda: rng.choice([atom(), r_past(rng, 1, atom)]), 1)))
        elif kind == 'GF':
            others.append(('G', ('F', b)))
        else:
            others.append((kind, b))
    op = rng.choice(['and', 'and', 'or', 'imp', 'iff'])
    rest = conj(others)
    f = (op, s0, rest) if rng.random() < 0.5 else (op, rest, s0)
    if rng.random() < 0.2:
        f = ('and', f, fixed_atom(rng, ins, outs, kmax=1))
    return f


LAWS = [
    # laws of the operators (valid) and near misses (not valid), over
    # random bodies A and B
    lambda A, B: ('imp', ('G', A), ('F', A)),
    lambda A, B: ('imp', ('G', A), ('G', ('F', A))),
    lambda A, B: ('imp', ('F', ('G', A)), ('G', ('F', A))),
    lambda A, B: ('imp', ('U', A, B), ('F', B)),
    lambda A, B: ('iff', ('W', A, B), ('or', ('U', A, B), ('G', A))),
    lambda A, B: ('iff', ('R', A, B), ('not', ('U', ('not', A), ('not', B)))),
    lambda A, B: ('iff', ('G', A), ('not', ('F', ('not', A)))),
    lambda A, B: ('G', ('imp', ('S', A, B), ('O', B))),
    lambda A, B: ('G', ('imp', ('H', A), A)),
    lambda A, B: ('G', ('iff', ('Tr', A, B), ('not', ('S', ('not', A), ('not', B))))),
    lambda A, B: ('G', ('iff', ('O', A), ('S', ('or', A, ('not', A)), A))),
    lambda A, B: ('iff', ('U', A, B), ('or', B, ('and', A, ('U', A, B)))),
    lambda A, B: ('imp', ('and', ('G', ('F', A)), ('G', ('imp', A, ('F', B)))), ('G', ('F', B))),
    lambda A, B: ('imp', ('and', ('F', A), ('G', B)), ('F', ('and', A, B))),
    # near misses
    lambda A, B: ('imp', ('G', ('F', A)), ('F', ('G', A))),
    lambda A, B: ('imp', ('and', ('F', A), ('F', B)), ('F', ('and', A, B))),
    lambda A, B: ('imp', ('U', A, B), ('G', A)),
    lambda A, B: ('imp', ('F', A), ('F', ('G', A))),
    lambda A, B: ('G', ('imp', ('O', A), ('H', A))),
    lambda A, B: ('iff', ('S', A, B), ('G', ('S', A, B))),
]


def r_laws(rng):
    nins, nouts = rng.choice([(0, 1), (1, 1), (1, 2), (2, 1), (0, 2)])
    ins, outs = INS[:nins], OUTS[:nouts]
    atom = lambda: r_atom(rng, (0,), ins, outs)
    A = r_bool(rng, atom, rng.choice([0, 1]))
    B = r_bool(rng, atom, rng.choice([0, 1]))
    return rng.choice(LAWS)(A, B)


P = G.parse


def hand_groups():
    """Hand-written cases: (group, formula text, note)."""
    H = []

    def add(group, text, note=''):
        H.append((group, text, note))
    # GR(1) shapes
    add('gr1', '(always (sometimes (i1[t] = 1))) -> (always (sometimes (o1[t] = 1)))')
    add('gr1', '(always (sometimes (i1[t] = 1))) -> (always (sometimes (o1[t] = i1[t] && o1[t] = 1)))')
    add('gr1', 'always (sometimes (o1[t] = i1[t] && o1[t] = 1))', 'no assumption: unrealizable')
    add('gr1', '((always (sometimes (i1[t] = 1))) && (always (sometimes (i2[t] = 1)))) -> ((always (sometimes (o1[t] = 1 && i1[t] = 1))) && (always (sometimes (o2[t] = 1 && i2[t] = 1))) && (always (o1[t] = 0 || o2[t] = 0)))')
    add('gr1', '(always (i1[t] = 1 -> i1[t+1] = 0)) -> (always (o1[t] = i1[t]) && always (sometimes (o1[t] = 0)))')
    add('gr1', 'always (o1[t] = 0 || o1[t+1] = 0) && always (sometimes (o1[t] = 1))')
    add('gr1', 'always (o1[t+1] = i1[t]) && always (sometimes (o1[t] = 1))', 'goal on a copied input: unrealizable')
    add('gr1', '(always (sometimes (i1[t] = 1))) -> (always (o1[t+1] = i1[t]) && always (sometimes (o1[t] = 1)))')
    add('gr1', '(i1[0] = 0 && always (i1[t] = 1 -> i1[t+1] = 1)) -> (o1[0] = 0 && always (o1[t+1] = 1 <-> i1[t] = 1) && always (sometimes (o1[t] = i1[t])))')
    add('gr1', '(always (sometimes (i1[t] = 0))) -> (always (i1[t] = 1 -> o1[t] = 1) && always (sometimes (o1[t] = 0)))')
    add('gr1', '(always (sometimes (i1[t] = 0))) -> (always (i1[t] = 1 -> o1[t] = 1) && always (sometimes (o1[t] = 0 && o2[t] = 1)) && always (o2[t] = 1 -> o1[t] = 1))', 'o1 = 0 and o1 = 1 at once: unrealizable')
    add('gr1', 'always (o1[t] != o1[t+1]) && always (sometimes (o1[t] = 1 && i1[t] = 1))', 'environment can dodge')
    add('gr1', '(always (sometimes (i1[t] = 1))) -> (always (o1[t] != o1[t+1]) && always (sometimes (o1[t] = 1 && i1[t] = 1)))', 'alternation hits a recurring input')
    add('gr1', '(always (i1[t] != i1[t+1])) -> (always (sometimes (o1[t] = 1 && i1[t] = 1)) && always (sometimes (o1[t] = 1 && i1[t] = 0)))')
    # G/F/GF/FG
    add('gfconj', '(always (sometimes (o1[t] = 0))) && (always (sometimes (o1[t] = 1)))')
    add('gfconj', '(sometimes (always (o1[t] = 1))) && (always (sometimes (o1[t] = 0)))')
    add('gfconj', '(sometimes (always (o1[t] = i1[t]))) && (always (sometimes (o1[t] = 1)))', 'input may stay 0')
    add('gfconj', '(always (sometimes (o1[t] = i1[t]))) && (always (sometimes (o1[t] != i1[t])))')
    add('gfconj', '(sometimes (o1[t] = 1)) && (always (o1[t] = 1 -> o1[t+1] = 1)) && (always (sometimes (o1[t] = 0)))')
    add('gfconj', '(sometimes (always (o1[t] = 1))) && (sometimes (always (o2[t] = 1))) && (always (o1[t] = 0 || o2[t] = 0))')
    add('gfconj', '(always (sometimes (o1[t] = 1 && o2[t] = 1))) && (always (o1[t] = 1 -> o2[t+1] = 0))')
    add('gfconj', '(sometimes (i1[t] = 1)) -> (sometimes (o1[t] = 1))')
    add('gfconj', '(always (sometimes (i1[t] = 1))) && (always (o1[t] = 1))', 'a recurring input is a demand on the environment')
    add('gfconj', '(sometimes (always (i1[t] = 0))) || (always (sometimes (o1[t] = i1[t] && o1[t] = 1)))')
    add('gfconj', '(always (o1[t] = 1 -> sometimes (o2[t] = 1))) && (always (o2[t] = 1 -> o1[t] = 0)) && (always (sometimes (o1[t] = 1)))')
    # past operators inside bodies
    add('past', 'always ((o1[t] = 1) <-> ((i1[t] = 1) since (i2[t] = 1)))')
    add('past', 'always (o1[t] = 1 -> once (i1[t] = 1)) && always (sometimes (o1[t] = 1))', 'grants only after a request; input can stay 0')
    add('past', '(always (sometimes (i1[t] = 1))) -> (always (o1[t] = 1 -> once (i1[t] = 1)) && always (sometimes (o1[t] = 1)))')
    add('past', 'always ((o1[t] = 1) <-> historically (i1[t] = 1))')
    add('past', 'always (historically (o1[t] = 0) || sometimes (o2[t] = 1))')
    add('past', 'sometimes (historically (o1[t] = 1) && o2[t] = 1) && always (o2[t] = 1 -> o1[t] = 0)', 'H at a step needs o1 = 1 up to it')
    add('past', 'sometimes ((o1[t] = 1) since (o2[t] = 1)) && always (o2[t] = 0)')
    add('past', 'always ((o1[t] = 1) trigger (o2[t] = 1)) && sometimes (o2[t] = 0)')
    add('past', 'always ((o1[t] = 1) trigger (i1[t] = 1))', 'at step 0 trigger asks i1[0] = 1')
    add('past', 'always (o1[t] = 1 <-> once (once (i1[t] = 1) && i2[t] = 1))')
    add('past', 'always (once (o1[t] = 1)) && always (o1[t] = 0 || i1[t] = 1)', 'once at step 0 asks o1[0] = 1, which needs i1[0] = 1')
    add('past', 'always (sometimes (o1[t] = 1 && historically (i1[t] = 0)))', 'the environment ends the history')
    add('past', 'always (sometimes (o1[t] = 1 && once (i1[t] = 1)))')
    add('past', '(always (sometimes (i1[t] = 1))) -> always (sometimes (o1[t] = 1 && ((o1[t] = 0) since (i1[t] = 1))))')
    # reads back (guarded) and fixed steps
    add('lookback', 'always ([t > 0] -> o1[t] = o1[t-1]) && sometimes (o1[t] = 1) && o1[0] = 0')
    add('lookback', 'always ([t > 0] -> o1[t] = o1[t-1]) && sometimes (o1[t] = 1) && o1[2] = 1')
    add('lookback', 'always ([t > 0] -> o1[t] = i1[t-1])')
    add('lookback', 'always ([t > 0] -> o1[t] = i1[t-1]) && o1[0] = 1')
    add('lookback', 'always ([t > 1] -> o1[t] = i1[t-2]) && always (sometimes (o1[t] = 1))', 'copied input recurs only if it does')
    add('lookback', 'always ([t > 0] -> o1[t] != o1[t-1]) && always (sometimes (o1[t] = 1)) && o1[0] = 1')
    add('lookback', 'always ([t > 0] -> o1[t] != o1[t-1]) && o1[0] = 1 && o1[3] = 1', 'alternation: o1[3] = 0')
    add('lookback', 'always (o1[t] = o2[2]) && o2[2] = 1 && sometimes (o1[t] = 0)')
    add('lookback', 'always (o1[t] = i1[1])', 'o1[0] must predict i1[1]')
    add('lookback', 'always ([t > 0] -> o1[t] = i1[1])', 'o1[1] reads i1[1] at its own step')
    add('lookback', 'always ([t > 1] -> o1[t] = i1[1])')
    add('lookback', 'sometimes ([t >= 2] && o1[t-2] = 1 && o1[t] = 0) && always (o1[t] = 1 -> o1[t+1] = 1)')
    add('lookback', 'always (sometimes ([t >= 1] && o1[t-1] = 1 && o1[t] = 0)) && always (sometimes (o1[t] = 1))')
    add('lookback', 'sometimes (always ([t > 0] -> o1[t] = o1[t-1])) && always (sometimes (o1[t] != i1[t]))', 'a constant o1 cannot differ from i1 infinitely often')
    add('lookback', 'always (o1[t+1] = i1[t]) && o1[0] = 0')
    add('lookback', 'always (o1[t+1] = i1[t]) && o1[1] = 0', 'o1[1] copies i1[0]')
    add('lookback', 'always (o1[t+2] = o1[t]) && o1[0] = 1 && o1[1] = 0 && sometimes (o1[t] = o1[t+1])')
    add('lookback', 'i1[0] = 1 -> o1[0] = 1')
    add('lookback', 'i1[1] = 1 -> o1[0] = 1', 'o1[0] = 1 meets it whatever i1[1] is')
    add('lookback', 'i1[0] = 1 -> o1[1] = 1')
    add('lookback', 'always ([t = 2] -> o1[t] = 1) && always ([t != 2] -> o1[t] = 0) && sometimes (o1[t] = 1 && o1[t+1] = 0)')
    add('lookback', '(always ([t > 0] -> o1[t] = o1[t-1])) && (always (o2[t] = 0)) && o2[0] = 1',
        'a guarded read back does not move the start of the statements beside it')
    add('lookback', '(always (o1[t+1] = 1)) && (always (sometimes (o2[t-2] = 0))) && o1[2] = 0',
        'always sometimes over a read back: no step before 0 matters')
    add('lookback', '(always ([t > 0] -> o1[t] = o1[t-1])) <-> !(sometimes ([t > 0] && o1[t] != o1[t-1]))')
    add('lookback', '(always (o1[t] = 0)) && o1[0] = 1 && (always ((o2[t+1] = 1) since (o3[t] = 1)))',
        'a read ahead does not move the start')
    add('lookback', 'sometimes (always ([t >= 2] -> o1[t] = i1[t-2]))')
    add('lookback', 'always ([t > 0] -> o1[t] = o1[t-1]) && always (sometimes (o1[t] = i1[t]))')
    add('lookback', 'always ([t > 0] -> (o1[t] = 1 <-> (o1[t-1] = 1 || i1[t] = 1))) && o1[0] = 0 && always (sometimes (o1[t] = 0))')
    add('lookback', 'always ([t > 1] -> o1[t] = o1[t-2]) && o1[0] = 0 && o1[1] = 1 && always (sometimes (o1[t] = i1[t]))')
    add('gfconj', '(always (!(i1[t] = 1 && i2[t] = 1))) -> ((always (i1[t] = 1 -> o1[t] = 1)) && (always (i2[t] = 1 -> o1[t] = 0)))',
        'the arbiter of the README')
    add('gfconj', '(always (i1[t] = 1 -> o1[t] = 1)) && (always (i2[t] = 1 -> o1[t] = 0))',
        'without its assumption')
    add('gfconj', '(always (sometimes (i1[t] = 1))) -> (always (i1[t] = 1 -> sometimes (o1[t] = 1)))')
    add('gfconj', 'always (i1[t] = 1 -> sometimes (o1[t] = 1 && i1[t] = 0))', 'the environment can keep i1 at 1')
    add('step0', 'once (o1[t] = 1) && always ([t > 0] -> o2[t] = o2[t-1]) && always (o1[t] = 0 || [t = 1])',
        'the once part is asked at step 0, not at the step the read back starts')
    add('step0', '(o1[t] = 1) until ([t = 0])', 'satisfiable as written')
    add('step0', 'always ((o1[t] = 1) until ([t = 0]))', 'unsatisfiable inside always')
    add('step0', '((o1[t] = 1) until (o2[t] = 1)) && always (o2[t] = 0 || [t = 3])')
    # step-0 parts beside always parts (no implicit always)
    S1 = '(o1[t] = 1) since (o2[t] = 1)'
    add('step0', '(%s) <-> always (%s)' % (S1, S1), 'valid F: the left side is read at step 0 only', )
    add('step0', '(always (%s)) <-> always (%s)' % (S1, S1))
    add('step0', '(%s) && always ([t > 0] -> o2[t] = 0) && always ([t > 0] -> o1[t] = 0)' % S1)
    add('step0', 'historically (o1[t] = 0) && sometimes (o1[t] = 1)', 'H at step 0 only: o1[0] = 0')
    add('step0', 'historically (o1[t] = 0) && always (sometimes (o1[t] = 1))')
    add('step0', 'once (o1[t] = 1) && always (o1[t+1] = 0)', 'O at step 0: o1[0] = 1')
    add('step0', 'once (i1[t] = 1) || always (o1[t] = 1)')
    add('step0', 'once (i1[t] = 1) && always (o1[t] = 1)', 'O at step 0 is i1[0] = 1, a demand on the environment')
    add('step0', '((i1[t] = 1) since (o1[t] = 1)) && always (sometimes (o1[t] = 0))')
    add('step0', '((o1[t] = 1) trigger (i1[t] = 1)) -> always (o1[t] = 1)')
    add('step0', 'historically (o1[t] = i1[t]) && always (o1[t+1] != o1[t])')
    add('step0', '(historically (o1[t] = 1)) <-> (o1[0] = 1)')
    add('step0', '(once (o1[t] = 1)) <-> (o1[0] = 1)')
    add('step0', '(historically (o1[t] = 1)) <-> always (o1[t] = 1)')
    add('step0', '((o1[t] = 0) since (i1[t] = 1)) && (o1[0] = 1)', 'at step 0, S is i1[0] = 1')
    # the Spot wrong-verdict shape and the crash shape
    add('shapes', '(sometimes (o1[t] = 1)) && (i1[0] = 1 || o1[0] = 1) && (i1[0] = 0 || o1[0] = 0)',
        'an ltlsynt release answers UNREALIZABLE for Fp & (i | p) & (!i | !p), which is realizable')
    add('shapes', '(sometimes (o1[t] = 1)) && (i1[0] = 1 || o1[0] = 1) && (i1[0] != 1 || o1[0] != 1)')
    add('shapes', '(sometimes (o1[t] = 1)) && (o1[0] != i1[0])')
    add('shapes', '(always (sometimes (o1[t] = 1))) && (i1[0] = 1 || o1[0] = 1) && (i1[0] = 0 || o1[0] = 0)')
    add('shapes', '(sometimes (o1[t] = 1)) && (once (i1[t] = 1) || once (o1[t] = 1)) && (once (i1[t] = 0) || once (o1[t] = 0))',
        'the same shape with the step-0 parts written with once')
    add('shapes', '(always (i1[t] = 1 && o1[t] = 1)) -> ((always (o1[t] = 1)) && (always (i1[t] = 1)))')
    add('shapes', '(always (i1[t] = 1 && o1[t] = 1)) -> ((always (o1[t] = 1)) && (always (i2[t] = 1)))')
    add('shapes', '(always (i1[t] = 1 && i2[t] = 1)) -> ((always (i1[t] = 1)) && (always (i2[t] = 1)))')
    add('shapes', '(always (i1[t] = 1 && o1[t] = 1)) -> (always (o1[t] = 1))')
    return H


# a read before step 0 whose value decides the truth on some trace
# (game_oracle.choice_matters holds for each): refused, naming the read
REFUSALS_MISSING = [
    ('realizable', 'always (o1[t] = o1[t-1])'),
    ('sat', '!(always (o1[t] = o1[t-1]))'),
    ('valid', '(always (o1[t-1] = 0)) -> o2[0] = 1'),
    ('sat', 'always (o1[t] = i1[t-1])'),
    ('realizable', 'sometimes (o1[t-1] = 1) && always (o1[t] = 0)'),
]

REFUSALS = [
    # a time t outside every temporal operator: refused, never decided
    ('realizable', '(o1[t] = 1) && (always (o1[t] = i1[t]))'),
    ('sat', '(o1[t] = i1[t]) && (sometimes (o1[t] = 1))'),
    ('valid', 'o1[t] = i1[t]'),
    ('sat', '[t > 2] && (always (o1[t] = 1))'),
    ('realizable', '([t = 0] -> o1[t] = 1) && (always (sometimes (o1[t] = 0)))'),
    ('realizable', '(o1[t+1] = 1) || (always (o1[t] = 0))'),
    ('valid', '(always (o1[t] = 1)) -> o1[t] = 1'),
    ('sat', '(i1[t] = 1) -> (always (o1[t] = 1))'),
    ('unsat', '(o1[t] = 0) && (o1[t] = 1)'),
    ('realizable', '((o1[t] = 1) since (i1[t] = 1)) && (o1[t] = 0)'),
    ('sat', '(always (o1[t] = 0)) && !(o2[t] = 1)'),
    ('valid', '((once (o1[t] = 1)) || [t > 0])'),
]


# ---------------------------------------------------------------------------
# expected answers

def needs_ltlsynt(f, cmd):
    """Whether a case may go through ltlsynt (marked REQUIRES ltlsynt, as
    the other temporal cases are): everything but always-only safety over
    bodies without temporal operators."""
    def safety(g):
        k = g[0]
        if k in ('and',):
            return safety(g[1]) and safety(g[2])
        if k == 'G':
            return not any(h[0] in G.FUTURE or h[0] in G.PAST for h in G.subformulas(g[1]))
        return not any(h[0] in G.FUTURE or h[0] in G.PAST for h in G.subformulas(g))
    return not (cmd in ('realizable', 'sat', 'unrealizable', 'unsat') and safety(f))


def answers(f, cmds=('realizable', 'sat', 'valid')):
    """The expected answer of each command, or raise Refused/Undecided."""
    if G.choice_matters(f):
        raise G.Refused('a read before step 0 decides the truth on some trace')
    out = {}
    real = G.realizability(f, check=True)
    for c in cmds:
        if c in ('realizable', 'sat'):
            out[c] = real
        elif c in ('unrealizable', 'unsat'):
            out[c] = not real
        elif c == 'valid':
            out[c] = G.validity(f)
    return out


# ---------------------------------------------------------------------------
# writing the cmake cases

HEADER = """#
# The independent temporal suite, part {part}: {title}.
#
# Generated by tests/temporal_oracle/gen_specs.py; do not edit by hand. Every
# expected answer comes from tests/temporal_oracle/game_oracle.py, an
# explicit-state game solver written apart from Tau, Spot and ltlsynt: a
# parity game over Safra trees solved by Zielonka's algorithm, certified
# against a tableau automaton and compared with bounded synthesis. It reads
# a specification by the time rules: every statement from step 0, an update
# at t taking effect at t+1, no implicit always (a part with no future
# operator speaks of step 0 only), a free t outside every temporal operator
# refused. sat is decided as realizability (inputs first at each step, then
# outputs), valid over all traces. Streams are bv[1].
#
"""


def esc(s):
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('$', '\\$')


def verdict_case(name, cmd, text, expect, group, note, ltl, warn=False):
    tf = 'T' if expect else 'F'
    other = 'F' if expect else 'T'
    req = 'REQUIRES ltlsynt bv' if ltl else 'REQUIRES bv'
    pas = '%%1: %s[\\r\\n]' % tf
    if warn:
        pas = 'no future temporal operator[^\\n]*\\n.*' + pas
    lines = []
    c = '# %s: %s is %s (game_oracle.py)' % (group, cmd, tf)
    if note:
        c += '; ' + note
    lines.append(c)
    lines.append('add_repl_test(%s' % name)
    lines.append('\t"%s %s"' % (cmd, esc(text)))
    lines.append('\t"%s" FAIL_REGEX "%%1: %s[\\r\\n]|UNKNOWN|Error" NO_TRACE %s)'
                 % (pas, other, req))
    return '\n'.join(lines)


OPEN = 'too open[.] Time t occurs outside a temporal operator'


def refusal_case(name, cmd, text):
    lines = ['# refusals: a time t outside every temporal operator is refused '
             '(game_oracle.py refuses it too)',
             'add_repl_test(%s' % name,
             '\t"%s %s"' % (cmd, esc(text)),
             '\t"%s" FAIL_REGEX "%%[0-9]+: [TF]|o[0-9]\\\\[0\\\\] *:=" NO_TRACE REQUIRES bv)' % OPEN]
    return '\n'.join(lines)


def missing_case(name, cmd, text):
    lines = ['# refusals: a read before step 0 decides the truth on some trace, '
             'so the specification is refused, naming the read (game_oracle.py '
             'finds two values of the missing sample that give two truths)',
             'add_repl_test(%s' % name,
             '\t"%s %s"' % (cmd, esc(text)),
             '\t"is a read before step 0" FAIL_REGEX "%[0-9]+: [TF]|UNKNOWN" NO_TRACE REQUIRES bv)']
    return '\n'.join(lines)


def run_case(name, text, steps, inputs, forced, group, ins):
    """forced: list over steps of {output: bit}."""
    seq = []
    bad = []
    for n, fo in enumerate(forced):
        for x in sorted(fo):
            bad.append('%s\\\\[%d\\\\] := %d' % (x, n, 1 - fo[x]))
        if fo:
            x = sorted(fo)[0]
            seq.append('%s\\\\[%d\\\\] := %d' % (x, n, fo[x]))
    stdin = 'run %d steps %s.\\\\n' % (steps, esc(text))
    for step in inputs:
        for x in ins:
            stdin += '%d\\\\n' % step[x]
    stdin += 'q\\\\nq\\\\n'
    desc = ', '.join('%s[%d] = %d' % (x, n, fo[x]) for n, fo in enumerate(forced) for x in sorted(fo))
    inp = ('the inputs (%s) ' % ' '.join(ins) + ' '.join(''.join(str(s[x]) for x in ins)
                                                     for s in inputs)) if ins else 'no inputs'
    lines = ['# run (%s): every winning strategy gives %s on %s '
             '(game_oracle.py)%s' % (group, desc, inp,
                                     '; o8, o9 copy the inputs, so that every step reads every input'
                                     if ins else ''),
             'add_multiline_repl_test(%s' % name,
             '\t"%s"' % '.*'.join(seq),
             '\tSTDIN "%s"' % stdin,
             '\tFAIL_REGEX "%s|unsat|no strategy|not executable|UNKNOWN|Error"' % '|'.join(bad),
             '\tREQUIRES ltlsynt bv)']
    return '\n'.join(lines)


# ---------------------------------------------------------------------------
# the suite

GROUPS = [
    # name, title, random generator, random specifications
    ('gr1', 'GR(1) shapes: assumptions and guarantees of initial, safety '
     'and recurrence statements', r_gr1, 30),
    ('gfconj', 'conjunctions of always, sometimes, always sometimes and '
     'sometimes always statements', r_gf, 35),
    ('past', 'past operators (since, trigger, once, historically) inside '
     'the bodies of always and sometimes', r_pastbody, 35),
    ('lookback', 'guarded reads back, reads ahead and fixed steps',
     r_lookback, 30),
    ('step0', 'parts with no future operator, read at step 0 only, beside '
     'always and sometimes parts', r_step0, 25),
    ('laws', 'laws of the operators and near misses, over random bodies',
     r_laws, 30),
    ('shapes', 'the Spot wrong-verdict shape and the crash shape', None, 0),
    ('random', 'random specifications with every operator', r_spec_general, 90),
]


def spell_fn(rng):
    return lambda op: rng.choice(G.SPELL[op])


class _Timeout(Exception):
    pass


def _alarm(signum, frame):
    raise _Timeout()


def solve_case(f, timeout=0):
    """The answers, or None when the oracle refuses, cannot decide, or
    takes longer than timeout seconds (a random candidate is then left
    out)."""
    if timeout:
        signal.signal(signal.SIGALRM, _alarm)
        signal.alarm(timeout)
    try:
        ans = answers(f, ('realizable', 'valid'))
    except (G.Refused, G.Undecided, _Timeout):
        return None
    finally:
        if timeout:
            signal.alarm(0)
    return ans


def build(seed=1, log=print):
    rng = random.Random(seed)
    hand = hand_groups()
    files = {}
    stats = {}
    run_pool = []
    for gname, title, gen, nrand in GROUPS:
        cases = []
        nspec = 0
        cnt = {'realizable': [0, 0], 'valid': [0, 0], 'sat': [0, 0]}
        specs = []
        for g, text, note in hand:
            if g != gname:
                continue
            f = G.parse(text)
            ans = solve_case(f)
            if ans is None:
                log('hand case left out (refused or undecided): %s' % text)
                continue
            specs.append((f, note, True, ans))
        made = 0
        tries = 0
        seen = set(s[0] for s in specs)
        while made < nrand and tries < nrand * 40:
            tries += 1
            f = gen(rng)
            if f in seen or G.size(f) > 40 or len(G.fixed_reads(f)) > 2:
                continue
            ans = solve_case(f, timeout=60)
            if ans is None:
                continue
            r = ans['realizable']
            # keep the verdicts balanced
            tot = cnt['realizable'][0] + cnt['realizable'][1]
            if tot >= 6 and cnt['realizable'][int(r)] > 0.6 * tot:
                continue
            seen.add(f)
            specs.append((f, '', False, ans))
            cnt['realizable'][int(r)] += 1
            made += 1
        cnt = {'realizable': [0, 0], 'valid': [0, 0], 'sat': [0, 0]}
        for f, note, is_hand, ans in specs:
            nspec += 1
            srng = random.Random(seed * 7919 + nspec + zlib.crc32(gname.encode()) % 1000)
            text = G.to_tau(f, spell_fn(srng))
            base = 'temporal_independent-%s-%03d' % (gname, nspec)
            cmds = ['realizable']
            if is_hand or srng.random() < 0.35:
                cmds.append('sat')
            if is_hand or ans['valid'] or gname == 'laws' or srng.random() < 0.45:
                cmds.append('valid')
            if srng.random() < 0.08:
                cmds.append('unrealizable')
            warn = (gname == 'step0' and is_hand and bool(G.step0_parts(f)))
            for c in cmds:
                if c in ('realizable', 'sat'):
                    exp = ans['realizable']
                elif c == 'unrealizable':
                    exp = not ans['realizable']
                else:
                    exp = ans['valid']
                cnt.setdefault(c, [0, 0])[int(exp)] += 1
                cases.append(verdict_case('%s_%s' % (base, c), c, text, exp,
                                          gname, note, needs_ltlsynt(f, c),
                                          warn=warn and c == 'realizable'))
            if ans['realizable']:
                run_pool.append((gname, f))
        files[gname] = (title, cases)
        stats[gname] = (nspec, len(cases), cnt)
        log('%-9s %3d specifications, %4d cases %s' % (gname, nspec, len(cases), cnt))
    # refusals
    cases = []
    for j, (c, text) in enumerate(REFUSALS):
        f = G.parse(text)
        try:
            G.Spec(f)
            raise AssertionError('the oracle accepts %s' % text)
        except G.Refused:
            pass
        cases.append(refusal_case('temporal_independent-refusal-%03d_%s' % (j + 1, c), c,
                                  G.to_tau(f)))
    for j, (c, text) in enumerate(REFUSALS_MISSING):
        f = G.parse(text)
        if not G.choice_matters(f):
            raise AssertionError('no read before step 0 matters in %s' % text)
        cases.append(missing_case('temporal_independent-refusal-%03d_%s'
                                  % (len(REFUSALS) + j + 1, c), c, G.to_tau(f)))
    files['refusal'] = ('refusals: a time t outside every temporal operator, '
                        'a read before step 0 that decides the truth', cases)
    stats['refusal'] = (len(cases), len(cases), {})
    log('%-9s %3d cases' % ('refusal', len(cases)))
    # run: the outputs every winning strategy gives
    cases = []
    rrng = random.Random(seed * 31 + 7)
    rrng.shuffle(run_pool)
    used = 0
    for gname, f in run_pool:
        if used >= 40:
            break
        spec = G.Spec(f)
        rel = {t[1] for g in G.subformulas(f) for t in G.terms(g) if t[0] == 'rd'}
        if any(x not in rel for x in spec.ins):
            continue
        # A run reads an input at a step only when its value can matter
        # then: each input gets an output that copies it (o8, o9), so every
        # step reads every input, in name order, and the copies show it.
        echo = ['o%d' % (8 + j) for j in range(len(spec.ins))]
        if any(e in spec.outs for e in echo):
            continue
        fr = f
        for x, e in zip(spec.ins, echo):
            fr = ('and', fr, ('G', ('cmp', '=', ('rd', e, 0), ('rd', x, 0))))
        steps = rrng.choice([4, 5, 6])
        inputs = [{x: rrng.randint(0, 1) for x in spec.ins} for _ in range(steps)]
        try:
            forced = G.forced_outputs(fr, inputs)
        except (G.Refused, G.Undecided, ValueError):
            continue
        if any(fo is None for fo in forced):
            raise AssertionError('no winning move on a realizable spec')
        forced = [{x: v for x, v in fo.items() if x in rel or x in echo} for fo in forced]
        own = [{x: v for x, v in fo.items() if x not in echo} for fo in forced]
        nf = sum(len(fo) for fo in own)
        if nf < 2 or not any(own[n] for n in range(1, steps)):
            continue
        used += 1
        srng = random.Random(seed * 101 + used)
        text = G.to_tau(fr, spell_fn(srng))
        cases.append(run_case('temporal_independent-run-%03d' % used, text, steps,
                              inputs, forced, gname, spec.ins))
    files['run'] = ('run: the outputs that every winning strategy gives', cases)
    stats['run'] = (used, len(cases), {})
    log('%-9s %3d cases' % ('run', len(cases)))
    return files, stats


def emit(outdir, seed=1):
    files, stats = build(seed)
    names = []
    for part, (title, cases) in files.items():
        fn = 'test_repl-temporal_independent_%s.cmake' % part
        names.append(fn)
        with open(os.path.join(outdir, fn), 'w') as fh:
            fh.write(HEADER.format(part=part, title=title))
            fh.write('\ninclude(add_repl_test)\n\n')
            fh.write('\n\n'.join(cases))
            fh.write('\n')
    return names, stats


if __name__ == '__main__':
    if len(sys.argv) >= 3 and sys.argv[1] == 'emit':
        seed = 1
        if '--seed' in sys.argv:
            seed = int(sys.argv[sys.argv.index('--seed') + 1])
        names, stats = emit(sys.argv[2], seed)
        for n in names:
            print(n)
    elif len(sys.argv) >= 3 and sys.argv[1] == 'list':
        for g, text, note in hand_groups():
            if g == sys.argv[2]:
                f = G.parse(text)
                try:
                    a = answers(f, ('realizable', 'valid'))
                except (G.Refused, G.Undecided) as e:
                    a = repr(e)
                print(a, '|', text, '|', note)
    else:
        raise SystemExit(__doc__)
