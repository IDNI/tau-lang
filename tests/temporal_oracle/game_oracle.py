#!/usr/bin/env python3
"""An explicit-state oracle for the temporal decisions of Tau over bv[1]
streams: sat, valid, realizable and the outputs a run is forced to give.

It reads a specification the way the time rules read it:

  * time starts at step 0, and the whole specification is asked at step 0;
  * no implicit always: a part with no future temporal operator speaks of
    step 0 only (a past operator at the root is asked at step 0);
  * a time t outside every temporal operator (future or past) is refused;
  * x[t+d] reads the stream at the current step plus d, x[k] at step k;
  * a read before step 0 is a missing sample: each comparison that reads
    one gets a truth value of its own, and a specification is decided only
    when no choice of these values changes its truth on any trace;
  * realizable (and sat, which Tau decides as realizability) is the Mealy
    game: at each step the environment gives every input first, then the
    system gives every output, and the system wins a play that satisfies
    the specification; valid holds when every trace satisfies it.

Nothing here comes from Spot, ltlsynt or Tau. A verdict is computed by two
independent constructions, which the caller compares:

  A. LTL -> Buchi automaton by the tableau that is built on the fly;
     realizability by bounded synthesis (the automaton of the
     negation read as a universal co-Buchi automaton with a visit bound k,
     a safety game), for the system and, dually, for the environment, with
     a growing k until one side wins.
  B. LTL -> very weak alternating automaton -> generalized Buchi automaton
     (Gastin and Oddoux); degeneralized; determinized to a parity automaton
     (Safra trees with Piterman's compact names); the parity game is solved
     by Zielonka's algorithm, which also gives winning strategies.

A strategy that B finds is checked against the automaton of A (no play the
strategy allows may satisfy the negation), and every automaton is checked on
random ultimately periodic traces against `holds`, a direct evaluation of the
semantics. Satisfiability and validity of traces come from automaton
emptiness (both constructions) with a witness trace that `holds` confirms.

Formulas are tuples:
  ('rd', x, d)  read x[t+d]          ('fx', x, k)  read x[k]
  ('c', v)      constant 0 or 1      ('cmp', op, a, b)  a op b, op '=' '!='
  ('tc', op, c) time constraint [t op c]
  ('T',) ('F',) ('not', a) ('and', a, b) ('or', a, b) ('imp', a, b)
  ('iff', a, b) ('xor', a, b)
  ('G', a) ('F', a) ('U', a, b) ('R', a, b) ('W', a, b)       future
  ('S', a, b) ('Tr', a, b) ('O', a) ('H', a)                   past
Streams whose name starts with 'i' are inputs, the others outputs.
"""
import itertools
import sys
from functools import lru_cache

sys.setrecursionlimit(100000)

FUTURE = ('G', 'F', 'U', 'R', 'W')
PAST = ('S', 'Tr', 'O', 'H')
BINARY = ('and', 'or', 'imp', 'iff', 'xor', 'U', 'R', 'W', 'S', 'Tr')
UNARY = ('not', 'G', 'F', 'O', 'H')
TCOPS = ('=', '!=', '<', '<=', '>', '>=')


class Refused(Exception):
    """The specification is refused (a free t, a read before step 0 whose
    choice matters)."""


class Undecided(Exception):
    """The oracle could not decide (a resource bound); the case is dropped."""


# ---------------------------------------------------------------------------
# syntax

def is_input(x):
    return x.startswith('i')


def is_const(f):
    """T or F (the constant F is ('F',), the operator ('F', a))."""
    return f[0] == 'T' or (f[0] == 'F' and len(f) == 1)


def kids(f):
    k = f[0]
    if k in BINARY:
        return (f[1], f[2])
    if k in UNARY and len(f) == 2:
        return (f[1],)
    return ()


def subformulas(f):
    yield f
    for c in kids(f):
        yield from subformulas(c)


def terms(f):
    if f[0] == 'cmp':
        return (f[2], f[3])
    return ()


def streams(f):
    s = set()
    for g in subformulas(f):
        for t in terms(g):
            if t[0] in ('rd', 'fx'):
                s.add(t[1])
    return s


def has_future(f):
    return any(g[0] in FUTURE and not is_const(g) for g in subformulas(f))


def reads_t(f):
    """Whether f reads the step: a relative read or a time constraint."""
    if f[0] == 'tc':
        return True
    return any(t[0] == 'rd' for t in terms(f))


def free_t(f):
    """Whether a relative read or a time constraint stands outside every
    temporal operator (the spec is then too open)."""
    k = f[0]
    if (k in FUTURE and not is_const(f)) or k in PAST:
        return False
    if k in ('cmp', 'tc'):
        return reads_t(f)
    return any(free_t(c) for c in kids(f))


def step0_parts(f):
    """The parts of the Boolean structure above the temporal operators that
    have a past operator but no future one: read at step 0 only (Tau warns
    about them)."""
    k = f[0]
    if k in ('and', 'or', 'imp', 'iff', 'xor', 'not'):
        out = []
        for c in kids(f):
            out += step0_parts(c)
        return out
    if k in PAST and not has_future(f):
        return [f]
    return []


def offsets(f):
    ds = [t[2] for g in subformulas(f) for t in terms(g) if t[0] == 'rd']
    return ds


def fixed_reads(f):
    return sorted({(t[1], t[2]) for g in subformulas(f) for t in terms(g)
                   if t[0] == 'fx'})


def tc_consts(f):
    return [g[2] for g in subformulas(f) if g[0] == 'tc']


def size(f):
    return sum(1 for _ in subformulas(f))


# ---------------------------------------------------------------------------
# printing in Tau syntax

SPELL = {
    'G': ['always', 'G', '[]'], 'F': ['sometimes', 'F', '<>'],
    'U': ['until', 'U'], 'R': ['release', 'R'], 'W': ['weak_until', 'W'],
    'S': ['since', 'S'], 'Tr': ['trigger', 'T'], 'O': ['once', 'O'],
    'H': ['historically', 'H'],
}
BOOLOP = {'and': '&&', 'or': '||', 'imp': '->', 'iff': '<->', 'xor': '^^'}


def term_str(t, typed=True):
    ty = ':bv[1]' if typed else ''
    if t[0] == 'c':
        return str(t[1])
    if t[0] == 'fx':
        return '%s[%d]%s' % (t[1], t[2], ty)
    d = t[2]
    idx = 't' if d == 0 else ('t+%d' % d if d > 0 else 't-%d' % -d)
    return '%s[%s]%s' % (t[1], idx, ty)


def to_tau(f, spell=None, typed=True):
    """Tau text of f, every operand in parentheses. spell(op) picks the
    spelling of a temporal operator (default: the word)."""
    if spell is None:
        spell = lambda op: SPELL[op][0]

    def p(g):
        return '(' + go(g) + ')'

    def go(g):
        k = g[0]
        if k == 'cmp':
            return '%s %s %s' % (term_str(g[2], typed), g[1], term_str(g[3], typed))
        if k == 'tc':
            return '[t %s %d]' % (g[1], g[2])
        if k == 'T':
            return 'T'
        if k == 'F' and len(g) == 1:
            return 'F'
        if k == 'not':
            return '!' + p(g[1])
        if k in BOOLOP:
            return '%s %s %s' % (p(g[1]), BOOLOP[k], p(g[2]))
        if k in ('G', 'F', 'O', 'H'):
            return '%s %s' % (spell(k), p(g[1]))
        if k in ('U', 'R', 'W', 'S', 'Tr'):
            return '%s %s %s' % (p(g[1]), spell(k), p(g[2]))
        raise ValueError(g)
    return go(f)


# ---------------------------------------------------------------------------
# parsing a subset of Tau syntax (for hand-written cases)

def tokenize(s):
    toks, i = [], 0
    multi = ['<->', '->', '<-', '&&', '||', '^^', '!=', '<=', '>=', '<>', '[]']
    while i < len(s):
        c = s[i]
        if c.isspace():
            i += 1
            continue
        if c == ':' and s.startswith(':bv[1]', i):
            i += 6
            continue
        for m in multi:
            if s.startswith(m, i):
                toks.append(m)
                i += len(m)
                break
        else:
            if c.isalpha() or c == '_':
                j = i
                while j < len(s) and (s[j].isalnum() or s[j] == '_'):
                    j += 1
                toks.append(s[i:j])
                i = j
            elif c.isdigit():
                j = i
                while j < len(s) and s[j].isdigit():
                    j += 1
                toks.append(s[i:j])
                i = j
            elif c in '()[]=!<>+-':
                toks.append(c)
                i += 1
            else:
                raise ValueError('bad character %r in %r' % (c, s))
    return toks


WORDS = {'always': 'G', 'G': 'G', '[]': 'G', 'sometimes': 'F', 'F': 'F',
         '<>': 'F', 'once': 'O', 'O': 'O', 'historically': 'H', 'H': 'H'}
BWORDS = {'until': 'U', 'U': 'U', 'release': 'R', 'R': 'R',
          'weak_until': 'W', 'W': 'W', 'since': 'S', 'S': 'S',
          'trigger': 'Tr', 'T': 'Tr'}


def parse(s):
    toks = tokenize(s)
    pos = [0]

    def peek(o=0):
        return toks[pos[0] + o] if pos[0] + o < len(toks) else None

    def eat(t=None):
        x = peek()
        if t is not None and x != t:
            raise ValueError('expected %r at %r in %r' % (t, x, s))
        pos[0] += 1
        return x

    def term():
        x = eat()
        if x in ('0', '1'):
            return ('c', int(x))
        if not (x[0].isalpha()):
            raise ValueError('term expected, got %r' % x)
        eat('[')
        if peek() == 't':
            eat()
            d = 0
            if peek() in ('+', '-'):
                sg = 1 if eat() == '+' else -1
                d = sg * int(eat())
            eat(']')
            return ('rd', x, d)
        k = int(eat())
        eat(']')
        return ('fx', x, k)

    def atom():
        if peek() == '[' and peek(1) == 't':
            eat('[')
            eat('t')
            op = eat()
            if op not in TCOPS:
                raise ValueError(op)
            c = int(eat())
            eat(']')
            return ('tc', op, c)
        a = term()
        op = eat()
        if op not in ('=', '!='):
            raise ValueError('comparison expected, got %r' % op)
        b = term()
        return ('cmp', op, a, b)

    def unary():
        x = peek()
        if x == '!':
            eat()
            return ('not', unary())
        if x in WORDS and peek(1) is not None and peek(1) != '[':
            eat()
            return (WORDS[x], unary())
        if x == '[]':
            eat()
            return ('G', unary())
        if x == '(':
            eat()
            f = imp()
            eat(')')
            return f
        return atom()

    def temporal():
        a = unary()
        if peek() in BWORDS:
            op = BWORDS[eat()]
            b = temporal()
            return (op, a, b)
        return a

    def conj():
        a = temporal()
        while peek() == '&&':
            eat()
            a = ('and', a, temporal())
        return a

    def xor():
        a = conj()
        while peek() == '^^':
            eat()
            a = ('xor', a, conj())
        return a

    def disj():
        a = xor()
        while peek() == '||':
            eat()
            a = ('or', a, xor())
        return a

    def iff():
        a = disj()
        while peek() == '<->':
            eat()
            a = ('iff', a, disj())
        return a

    def imp():
        a = iff()
        if peek() == '->':
            eat()
            return ('imp', a, imp())
        if peek() == '<-':
            eat()
            return ('imp', imp(), a)
        return a

    f = imp()
    if pos[0] != len(toks):
        raise ValueError('trailing %r in %r' % (toks[pos[0]:], s))
    return f


# ---------------------------------------------------------------------------
# negation normal form; leaves are comparisons and time constraints, each
# taken positively (a negated comparison flips its operator)

TCNEG = {'=': '!=', '!=': '=', '<': '>=', '>=': '<', '>': '<=', '<=': '>'}


def tc_holds(op, t, c):
    return {'=': t == c, '!=': t != c, '<': t < c, '<=': t <= c,
            '>': t > c, '>=': t >= c}[op]


def nnf(f, neg=False):
    k = f[0]
    if k == 'cmp':
        op = f[1]
        if neg:
            op = '!=' if op == '=' else '='
        return ('cmp', op, f[2], f[3])
    if k == 'tc':
        return ('tc', TCNEG[f[1]] if neg else f[1], f[2])
    if k == 'T':
        return ('F',) if neg else ('T',)
    if k == 'F' and len(f) == 1:
        return ('T',) if neg else ('F',)
    if k == 'not':
        return nnf(f[1], not neg)
    if k == 'and':
        return ('or' if neg else 'and', nnf(f[1], neg), nnf(f[2], neg))
    if k == 'or':
        return ('and' if neg else 'or', nnf(f[1], neg), nnf(f[2], neg))
    if k == 'imp':
        return nnf(('or', ('not', f[1]), f[2]), neg)
    if k == 'iff':
        a, b = f[1], f[2]
        g = ('or', ('and', a, b), ('and', ('not', a), ('not', b)))
        return nnf(g, neg)
    if k == 'xor':
        return nnf(('iff', f[1], f[2]), not neg)
    if k == 'G':
        return ('F' if neg else 'G', nnf(f[1], neg))
    if k == 'F':
        return ('G' if neg else 'F', nnf(f[1], neg))
    if k == 'U':
        return ('R' if neg else 'U', nnf(f[1], neg), nnf(f[2], neg))
    if k == 'R':
        return ('U' if neg else 'R', nnf(f[1], neg), nnf(f[2], neg))
    if k == 'W':
        if neg:   # !(a W b) = !b U (!a && !b)
            return ('U', nnf(f[2], True), ('and', nnf(f[1], True), nnf(f[2], True)))
        return ('W', nnf(f[1]), nnf(f[2]))
    if k == 'S':
        return ('Tr' if neg else 'S', nnf(f[1], neg), nnf(f[2], neg))
    if k == 'Tr':
        return ('S' if neg else 'Tr', nnf(f[1], neg), nnf(f[2], neg))
    if k == 'O':
        return ('H' if neg else 'O', nnf(f[1], neg))
    if k == 'H':
        return ('O' if neg else 'H', nnf(f[1], neg))
    raise ValueError(f)


def simp(f):
    """Fold constants (comparisons of two constants, T and F)."""
    k = f[0]
    if k == 'cmp':
        a, b = f[2], f[3]
        if a[0] == 'c' and b[0] == 'c':
            eq = a[1] == b[1]
            return ('T',) if eq == (f[1] == '=') else ('F',)
        return f
    if k in ('tc', 'T') or (k == 'F' and len(f) == 1):
        return f
    c = [simp(x) for x in kids(f)]
    T, F = ('T',), ('F',)
    if k == 'not':
        return F if c[0] == T else T if c[0] == F else ('not', c[0])
    if k == 'and':
        if F in c:
            return F
        if c[0] == T:
            return c[1]
        if c[1] == T:
            return c[0]
        return ('and', c[0], c[1])
    if k == 'or':
        if T in c:
            return T
        if c[0] == F:
            return c[1]
        if c[1] == F:
            return c[0]
        return ('or', c[0], c[1])
    if k in ('G', 'F', 'O', 'H'):
        if c[0] in (T, F):
            return c[0]
        return (k, c[0])
    if k in ('U', 'R', 'W', 'S', 'Tr'):
        a, b = c
        if k == 'U':
            if b in (T, F):
                return b
            if a == F:
                return b
        if k == 'R':
            if b in (T, F):
                return b
            if a == T:
                return b
        if k == 'W':
            if b == T or a == T:
                return T
            if a == F:
                return b
        if k == 'S':
            if a == F:
                return b
        if k == 'Tr':
            if a == T:
                return b
        return (k, a, b)
    return (k,) + tuple(c)


def subst_fixed(f, nu):
    """Replace each fixed read by its value in nu."""
    if f[0] == 'cmp':
        def t(x):
            return ('c', nu[(x[1], x[2])]) if x[0] == 'fx' else x
        return ('cmp', f[1], t(f[2]), t(f[3]))
    if f[0] in ('tc', 'T') or (f[0] == 'F' and len(f) == 1):
        return f
    return (f[0],) + tuple(subst_fixed(c, nu) for c in kids(f))


def eliminate_fixed(f):
    """f with its fixed reads x[k] replaced: the disjunction over the values
    nu of the fixed reads of (f with nu) && (each x is nu(x, k) at step k).
    The check of a value is sometimes([t = k] && x[t] = v), a formula of
    the same kind as the others."""
    fx = fixed_reads(f)
    if not fx:
        return f
    out = None
    for vals in itertools.product((0, 1), repeat=len(fx)):
        nu = dict(zip(fx, vals))
        g = subst_fixed(f, nu)
        for (x, k), v in nu.items():
            g = ('and', g, ('F', ('and', ('tc', '=', k),
                                  ('cmp', '=', ('rd', x, 0), ('c', v)))))
        out = g if out is None else ('or', out, g)
    return out


# ---------------------------------------------------------------------------
# the specification as the oracle reads it

class Spec:
    """A specification over bv[1] streams, ready for the constructions.

    The future part is a formula over propositions: each comparison and
    time constraint outside the past operators, and each maximal past
    subformula, is one proposition, which the arena evaluates at each step
    from a window of the trace and the values of the past subformulas one
    step back (their testers). `miss` is the truth value a comparison that
    reads before step 0 takes (False: the weakest reading of the NNF,
    True: the strongest).
    """

    def __init__(self, f, ins=None, outs=None, miss=False):
        if free_t(f):
            raise Refused('time t outside every temporal operator')
        self.orig = f
        names = streams(f)
        self.ins = sorted(ins if ins is not None else [x for x in names if is_input(x)])
        self.outs = sorted(outs if outs is not None else [x for x in names if not is_input(x)])
        self.miss = miss
        g = simp(nnf(eliminate_fixed(f)))
        self.nnf = g
        self.props = []      # leaves, in order
        self.pindex = {}
        self.future = self._abstract(g)
        ds = offsets(g)
        self.D = max([0] + [d for d in ds if d > 0])     # furthest forward read
        self.K = max([0] + [-d for d in ds if d < 0])    # deepest read back
        cs = tc_consts(g)
        self.C = (max(cs) + 1) if cs else 0              # clock saturation
        # the past nodes, children first, for the testers
        self.pastnodes = []
        seen = set()
        for p in self.props:
            for n in self._postorder(p):
                if n[0] in PAST and n not in seen:
                    seen.add(n)
                    self.pastnodes.append(n)
        self.pastpos = {n: i for i, n in enumerate(self.pastnodes)}
        for n in self.pastnodes:
            if any(has_future(c) for c in kids(n)):
                raise Undecided('a future operator inside a past one')
        # what the window keeps: per stream, the ages (steps before the
        # current real step) a read needs
        self.streams = self.ins + self.outs
        self.sbit = {x: i for i, x in enumerate(self.streams)}
        need = {}
        for gg in subformulas(g):
            for t in terms(gg):
                if t[0] == 'rd':
                    age = self.D - t[2]
                    need[t[1]] = max(need.get(t[1], 0), age)
        self.depth = need    # stream -> oldest age read (0 = current step)
        self.hist_layout = [(x, a) for x in self.streams
                            for a in range(1, need.get(x, 0) + 1)]
        self.hpos = {xa: i for i, xa in enumerate(self.hist_layout)}

    def _postorder(self, f):
        for c in kids(f):
            yield from self._postorder(c)
        yield f

    def _abstract(self, f):
        k = f[0]
        if k in ('cmp', 'tc') or k in PAST:
            if f not in self.pindex:
                self.pindex[f] = len(self.props)
                self.props.append(f)
            return ('p', self.pindex[f])
        if k == 'T' or (k == 'F' and len(f) == 1):
            return f
        return (k,) + tuple(self._abstract(c) for c in kids(f))

    # -- the arena ---------------------------------------------------------
    # state: (hist, n, flags): hist the kept stream values (None before
    # step 0), n the real step saturated at D + C, flags the values of the
    # past nodes at the previous formula step (None before step 0)

    def initial(self):
        return (tuple(None for _ in self.hist_layout), 0, None)

    def letter_bits(self, inp, out):
        """inp, out: ints over self.ins / self.outs."""
        return inp | (out << len(self.ins))

    def step(self, state, letter):
        """One real step with the given letter (int over all streams).
        Returns (new state, derived letter or None before the formula's
        step 0)."""
        hist, n, flags = state

        def val(x, age):
            if age == 0:
                return (letter >> self.sbit[x]) & 1
            return hist[self.hpos[(x, age)]]
        # new history: shift ages by one
        nh = []
        for (x, a) in self.hist_layout:
            nh.append(val(x, a - 1))
        nh = tuple(nh)
        cap = self.D + self.C
        if n < self.D:
            return (nh, min(n + 1, cap), flags), None
        p = n - self.D       # the formula step
        newflags = [None] * len(self.pastnodes)

        def ev(f):
            k = f[0]
            if k == 'T':
                return True
            if k == 'F' and len(f) == 1:
                return False
            if k == 'tc':
                return tc_holds(f[1], p, f[2])
            if k == 'cmp':
                vs = []
                for t in (f[2], f[3]):
                    if t[0] == 'c':
                        vs.append(t[1])
                    else:
                        vs.append(val(t[1], self.D - t[2]))
                if None in vs:
                    return self.miss
                return (vs[0] == vs[1]) == (f[1] == '=')
            if k == 'and':
                return ev(f[1]) and ev(f[2])
            if k == 'or':
                return ev(f[1]) or ev(f[2])
            if k in PAST:
                i = self.pastpos[f]
                if newflags[i] is not None:
                    return newflags[i]
                prev = None if flags is None else flags[i]
                if k == 'S':
                    a, b = ev(f[1]), ev(f[2])
                    v = b or (a and (prev if prev is not None else False))
                elif k == 'Tr':
                    a, b = ev(f[1]), ev(f[2])
                    v = b and (a or (prev if prev is not None else True))
                elif k == 'O':
                    v = ev(f[1]) or (prev if prev is not None else False)
                else:
                    v = ev(f[1]) and (prev if prev is not None else True)
                newflags[i] = v
                return v
            raise ValueError(f)
        sigma = 0
        for i, pr in enumerate(self.props):
            if ev(pr):
                sigma |= 1 << i
        # every past node gets its value, also one no proposition reached
        # through a short circuit
        for nd in self.pastnodes:
            ev(nd)
        return (nh, min(n + 1, cap), tuple(newflags)), sigma

    def letters(self):
        ni, no = len(self.ins), len(self.outs)
        return [(a, b) for a in range(1 << ni) for b in range(1 << no)]


def future_neg(f):
    """The future formula of the negation, over the same propositions:
    used where the propositions are kept and only the top is negated."""
    k = f[0]
    if k == 'p':
        return ('np', f[1])
    if k == 'np':
        return ('p', f[1])
    if k == 'T':
        return ('F',)
    if k == 'F' and len(f) == 1:
        return ('T',)
    dual = {'and': 'or', 'or': 'and', 'G': 'F', 'F': 'G', 'U': 'R', 'R': 'U'}
    if k in ('and', 'or', 'U', 'R'):
        return (dual[k], future_neg(f[1]), future_neg(f[2]))
    if k in ('G', 'F'):
        return (dual[k], future_neg(f[1]))
    if k == 'W':
        a, b = future_neg(f[1]), future_neg(f[2])
        return ('U', b, ('and', a, b))
    raise ValueError(f)


def core(f):
    """Rewrite the future formula into T, F, p, np, and, or, U, R."""
    k = f[0]
    if k in ('p', 'np', 'T') or (k == 'F' and len(f) == 1):
        return f
    if k in ('and', 'or', 'U', 'R'):
        return (k, core(f[1]), core(f[2]))
    if k == 'G':
        return ('R', ('F',), core(f[1]))
    if k == 'F':
        return ('U', ('T',), core(f[1]))
    if k == 'W':
        a, b = core(f[1]), core(f[2])
        return ('R', b, ('or', a, b))
    raise ValueError(f)


def lit_holds(f, sigma):
    if f[0] == 'p':
        return bool((sigma >> f[1]) & 1)
    if f[0] == 'np':
        return not ((sigma >> f[1]) & 1)
    if f[0] == 'T':
        return True
    return False


# ---------------------------------------------------------------------------
# A: the tableau that is built on the fly -> Buchi automaton

class NBA:
    """A Buchi automaton over the derived letters: init a set of states,
    trans(q) a list of (lits, q2) where lits is a frozenset of literals
    ('p', i) / ('np', i) that the letter must meet, acc a set of states."""

    def __init__(self, init, edges, acc):
        self.init = init
        self.edges = edges          # q -> list of (lits, q2)
        self.acc = acc
        self._cache = {}

    def succ(self, q, sigma):
        key = (q, sigma)
        r = self._cache.get(key)
        if r is None:
            r = frozenset(q2 for lits, q2 in self.edges.get(q, ())
                          if all(lit_holds(l, sigma) for l in lits))
            self._cache[key] = r
        return r


def gpvw(f):
    """Generalized Buchi automaton of the core formula f, degeneralized."""
    f = core(f)
    nodes = []     # each: dict(incoming=set, old=frozenset, next=frozenset)
    INIT = 'init'

    def expand(incoming, new, old, nxt):
        stack = [(set(incoming), list(new), set(old), set(nxt))]
        while stack:
            inc, new, old, nxt = stack.pop()
            if not new:
                fo, fn = frozenset(old), frozenset(nxt)
                for nd in nodes:
                    if nd['old'] == fo and nd['next'] == fn:
                        nd['incoming'] |= inc
                        break
                else:
                    nd = {'incoming': set(inc), 'old': fo, 'next': fn,
                          'id': len(nodes)}
                    nodes.append(nd)
                    stack.append(({nd['id']}, list(fn), set(), set()))
                continue
            eta = new.pop()
            if eta in old:
                stack.append((inc, new, old, nxt))
                continue
            k = eta[0]
            if k == 'F' and len(eta) == 1:
                continue
            if k in ('p', 'np', 'T'):
                if k != 'T':
                    neg = ('np', eta[1]) if k == 'p' else ('p', eta[1])
                    if neg in old:
                        continue
                stack.append((inc, new, old | {eta}, nxt))
                continue
            if k == 'and':
                stack.append((inc, new + [x for x in (eta[1], eta[2]) if x not in old],
                              old | {eta}, nxt))
                continue
            if k == 'or':
                a, b = eta[1], eta[2]
                stack.append((inc, new + ([a] if a not in old else []), old | {eta}, nxt))
                stack.append((inc, new + ([b] if b not in old else []), old | {eta}, nxt))
                continue
            if k == 'U':
                a, b = eta[1], eta[2]
                stack.append((inc, new + ([a] if a not in old else []), old | {eta}, nxt | {eta}))
                stack.append((inc, new + ([b] if b not in old else []), old | {eta}, nxt))
                continue
            if k == 'R':
                a, b = eta[1], eta[2]
                stack.append((inc, new + ([b] if b not in old else []), old | {eta}, nxt | {eta}))
                stack.append((inc, new + [x for x in (a, b) if x not in old], old | {eta}, nxt))
                continue
            raise ValueError(eta)

    expand({INIT}, [f], set(), set())
    untils = sorted({g for nd in nodes for g in nd['old'] if g[0] == 'U'}, key=repr)
    fsets = []
    for u in untils:
        fsets.append({nd['id'] for nd in nodes if u not in nd['old'] or u[2] in nd['old']})
    lits = {nd['id']: frozenset(g for g in nd['old'] if g[0] in ('p', 'np')) for nd in nodes}
    # degeneralize: states (node, j); initial state 'init'
    kacc = len(fsets)
    edges = {}
    init = ('init',)

    # successors of node m: nodes n with m in n.incoming
    succ_nodes = {}
    for nd in nodes:
        for m in nd['incoming']:
            succ_nodes.setdefault(m, []).append(nd['id'])
    edges[init] = [(lits[n], (n, 0)) for n in succ_nodes.get(INIT, [])]
    todo = [q for _, q in edges[init]]
    seen = set(todo)
    while todo:
        q = todo.pop()
        n, j = q
        if kacc and n in fsets[j]:
            j2 = (j + 1) % kacc
        else:
            j2 = j
        out = []
        for n2 in succ_nodes.get(n, []):
            q2 = (n2, j2)
            out.append((lits[n2], q2))
            if q2 not in seen:
                seen.add(q2)
                todo.append(q2)
        edges[q] = out
    if kacc:
        acc = {q for q in seen if q[1] == 0 and q[0] in fsets[0]}
    else:
        acc = set(seen)
    return NBA(frozenset([init]), edges, acc)


# ---------------------------------------------------------------------------
# B: very weak alternating automaton -> generalized Buchi (Gastin, Oddoux)
# letters sets are cubes (mask, val) over the propositions

TOP = (0, 0)


def cube_and(c1, c2):
    if c1 is None or c2 is None:
        return None
    m1, v1 = c1
    m2, v2 = c2
    if (v1 ^ v2) & m1 & m2:
        return None
    return (m1 | m2, v1 | v2)


def cube_implies(c1, c2):
    """Every letter of c1 is in c2."""
    m1, v1 = c1
    m2, v2 = c2
    return (m2 & ~m1) == 0 and (v1 & m2) == v2


def cube_has(c, sigma):
    return (sigma & c[0]) == c[1]


def gastin_oddoux(f):
    f = core(f)

    def prod(A, B):
        out = []
        for e1, y1 in A:
            for e2, y2 in B:
                e = cube_and(e1, e2)
                if e is not None:
                    out.append((e, y1 | y2))
        return out

    @lru_cache(maxsize=None)
    def delta(g):
        k = g[0]
        if k == 'T':
            return ((TOP, frozenset()),)
        if k == 'F' and len(g) == 1:
            return ()
        if k == 'p':
            return (((1 << g[1], 1 << g[1]), frozenset()),)
        if k == 'np':
            return (((1 << g[1], 0), frozenset()),)
        if k == 'and':
            return tuple(prod(Delta(g[1]), Delta(g[2])))
        if k == 'or':
            return tuple(Delta(g[1]) + Delta(g[2]))
        if k == 'U':
            return tuple(Delta(g[2]) + prod(Delta(g[1]), [(TOP, frozenset([g]))]))
        if k == 'R':
            return tuple(prod(Delta(g[2]), Delta(g[1]) + [(TOP, frozenset([g]))]))
        raise ValueError(g)

    def Delta(g):
        return list(delta(g))

    def bar(g):
        if g[0] == 'and':
            return [a | b for a in bar(g[1]) for b in bar(g[2])]
        if g[0] == 'or':
            return bar(g[1]) + bar(g[2])
        if g[0] == 'T':
            return [frozenset()]
        if g[0] == 'F' and len(g) == 1:
            return []
        return [frozenset([g])]

    untils = sorted({g for g in core_subformulas(f) if g[0] == 'U'}, key=repr)
    kacc = len(untils)

    def trans(S):
        """Transitions of the GBA state S: list of (cube, S2, accset)."""
        opts = [(TOP, frozenset())]
        for g in sorted(S, key=repr):
            opts = prod(opts, delta(g))
            if not opts:
                return []
        out = []
        for e, S2 in opts:
            accs = 0
            for i, u in enumerate(untils):
                if u not in S2:
                    accs |= 1 << i
                    continue
                for e2, Y in delta(u):
                    if u not in Y and cube_implies(e, e2) and Y <= S2:
                        accs |= 1 << i
                        break
            out.append((e, S2, accs))
        return out

    # degeneralize to a state-based NBA: (S, j, fin)
    init_states = [(S, 0, False) for S in bar(f)]
    edges = {}
    todo = list(init_states)
    seen = set(todo)
    while todo:
        q = todo.pop()
        S, j, _ = q
        out = []
        for e, S2, accs in trans(S):
            if kacc == 0:
                j2, fin = 0, True
            else:
                j2 = j
                while j2 < kacc and (accs >> j2) & 1:
                    j2 += 1
                fin = j2 == kacc
                if fin:
                    j2 = 0
            q2 = (S2, j2, fin)
            out.append((e, q2))
            if q2 not in seen:
                seen.add(q2)
                todo.append(q2)
        edges[q] = out
    acc = {q for q in seen if q[2]}
    return CubeNBA(frozenset(init_states), edges, acc)


def core_subformulas(f):
    yield f
    if f[0] in ('and', 'or', 'U', 'R'):
        yield from core_subformulas(f[1])
        yield from core_subformulas(f[2])


class CubeNBA(NBA):
    def succ(self, q, sigma):
        key = (q, sigma)
        r = self._cache.get(key)
        if r is None:
            r = frozenset(q2 for c, q2 in self.edges.get(q, ()) if cube_has(c, sigma))
            self._cache[key] = r
        return r


# ---------------------------------------------------------------------------
# B: determinization (Safra trees, Piterman's compact names) -> parity

class Safra:
    """Deterministic parity automaton of a state-based NBA. A state is a
    tuple of (name, parent, label) in name order, names 1..m; () is the
    empty tree (a rejecting sink). Priorities: min-parity, even accepts."""

    def __init__(self, nba):
        self.nba = nba
        self.n = max(1, len(nba.edges) + len(nba.init))
        self.init = ((1, 0, frozenset(nba.init)),) if nba.init else ()
        self._cache = {}

    def step(self, tree, sigma):
        key = (tree, sigma)
        r = self._cache.get(key)
        if r is not None:
            return r
        r = self._step(tree, sigma)
        self._cache[key] = r
        return r

    def _step(self, tree, sigma):
        worst = 2 * self.n + 1
        if not tree:
            return (), 1     # the sink: odd, most important
        nba = self.nba
        label = {nm: set(l) for nm, _, l in tree}
        parent = {nm: p for nm, p, _ in tree}
        order = [nm for nm, _, _ in tree]
        nxt = max(order) + 1
        # 1. a new youngest child holding the accepting states of each node
        for nm in list(order):
            a = label[nm] & nba.acc
            if a:
                label[nxt] = set(a)
                parent[nxt] = nm
                order.append(nxt)
                nxt += 1
        # 2. move every label along the letter
        for nm in order:
            s = set()
            for q in label[nm]:
                s |= nba.succ(q, sigma)
            label[nm] = s
        # 3. horizontal merge: a state stays only in the oldest node
        children = {nm: [] for nm in order}
        for nm in order:
            if parent[nm]:
                children[parent[nm]].append(nm)

        def remove_from_subtree(nm, states):
            label[nm] -= states
            for c in children[nm]:
                remove_from_subtree(c, states)

        def hmerge(nm):
            seen = set()
            for c in sorted(children[nm]):
                remove_from_subtree(c, seen)
                seen |= label[c]
            for c in children[nm]:
                hmerge(c)
        root = order[0]
        hmerge(root)
        removed = set()
        # 4. remove the nodes with empty labels
        alive = [nm for nm in order if label[nm]]
        for nm in order:
            if not label[nm]:
                removed.add(nm)
        if root in removed:
            return (), min(2 * root - 1, worst)
        alive_set = set(alive)
        # a node whose parent was removed was removed too (its label is a
        # subset of its parent's)
        children = {nm: [c for c in children[nm] if c in alive_set] for nm in alive}
        # 5. vertical merge: a node whose children cover its label
        green = set()

        def vmerge(nm):
            if not children[nm]:
                return
            u = set()
            for c in children[nm]:
                u |= label[c]
            if u == label[nm]:
                green.add(nm)
                stack = list(children[nm])
                while stack:
                    c = stack.pop()
                    removed.add(c)
                    stack += children[c]
                children[nm] = []
                return
            for c in children[nm]:
                vmerge(c)
        vmerge(root)
        alive = [nm for nm in alive if nm not in removed]
        e = min(removed) if removed else None
        g = min(green) if green else None
        cands = [worst]
        if e is not None:
            cands.append(2 * e - 1)
        if g is not None:
            cands.append(2 * g)
        prio = min(cands)
        # 6. compact names: keep the order
        ren = {nm: i + 1 for i, nm in enumerate(sorted(alive))}
        tree2 = tuple(sorted((ren[nm], ren.get(parent[nm], 0), frozenset(label[nm]))
                             for nm in alive))
        return tree2, prio


# ---------------------------------------------------------------------------
# games

def attractor(n, succs, preds, mover, player, target, alive=None):
    """Vertices from which `player` forces reaching target (a set of
    indices), within the subgame `alive` (a set, or None for all)."""
    attr = set(target)
    count = {}
    queue = list(target)
    while queue:
        v = queue.pop()
        for u in preds[v]:
            if u in attr or (alive is not None and u not in alive):
                continue
            if mover[u] == player:
                attr.add(u)
                queue.append(u)
            else:
                c = count.get(u)
                if c is None:
                    c = sum(1 for w in succs[u] if alive is None or w in alive)
                c -= 1
                count[u] = c
                if c == 0:
                    attr.add(u)
                    queue.append(u)
    return attr


def bounded_synthesis(spec, nba_neg, nba_pos, kmax=6, limit=400000):
    """A: realizability by bounded synthesis. Returns (verdict, k)."""
    ni, no = len(spec.ins), len(spec.outs)

    def counting_game(nba, kb, sys_protagonist):
        # vertices: ('e', arena, f) env to move; ('s', arena, f, inp)
        # f: tuple of (state, count) sorted; 'BAD' a sink
        q0 = tuple(sorted((q, 1 if q in nba.acc else 0) for q in nba.init))
        init = ('e', spec.initial(), q0, False)

        def upd(f, sigma):
            best = {}
            for q, c in f:
                for q2 in nba.succ(q, sigma):
                    c2 = c + (1 if q2 in nba.acc else 0)
                    if c2 > best.get(q2, -1):
                        best[q2] = c2
            if any(c > kb for c in best.values()):
                return None
            return tuple(sorted(best.items(), key=repr))

        def moves(v):
            if v == 'BAD':
                return ['BAD']
            if v[0] == 'e':
                return [('s', v[1], v[2], i) for i in range(1 << ni)]
            _, a, f, i = v
            out = []
            for o in range(1 << no):
                a2, sigma = spec.step(a, spec.letter_bits(i, o))
                if sigma is None:
                    f2 = f
                else:
                    f2 = upd(f, sigma)
                out.append('BAD' if f2 is None else ('e', a2, f2, False))
            return out
        verts, idx, succs = explore_limited(init, moves, limit)
        n = len(verts)
        preds = [[] for _ in range(n)]
        for v, ss in enumerate(succs):
            for w in ss:
                preds[w].append(v)
        mover = [0 if (verts[v] != 'BAD' and verts[v][0] == 's') else 1 for v in range(n)]
        bad = {idx['BAD']} if 'BAD' in idx else set()
        # the player who wants to reach BAD: the environment when the system
        # is the protagonist (mover 1 = env vertices), else the system
        if sys_protagonist:
            att = attractor(n, succs, preds, mover, 1, bad)
        else:
            att = attractor(n, succs, preds, mover, 0, bad)
        return 0 not in att

    for kb in range(kmax + 1):
        if counting_game(nba_neg, kb, True):
            return True, kb
        if counting_game(nba_pos, kb, False):
            return False, kb
    raise Undecided('bounded synthesis: no side wins up to k=%d' % kmax)


def explore_limited(initial, moves, limit):
    idx = {initial: 0}
    verts = [initial]
    succs = []
    i = 0
    while i < len(verts):
        if len(verts) > limit:
            raise Undecided('game larger than %d vertices' % limit)
        v = verts[i]
        ss = []
        for w in moves(v):
            j = idx.get(w)
            if j is None:
                j = len(verts)
                idx[w] = j
                verts.append(w)
            ss.append(j)
        succs.append(ss)
        i += 1
    return verts, idx, succs


def zielonka(n, succs, preds, mover, prio):
    """Max-parity game, player 0 wins when the highest priority seen
    infinitely often is even. mover[v] in {0, 1}. Returns (W0, W1, strat),
    strat[v] the successor the winner of v plays at v (for vertices the
    winner owns)."""
    sys.setrecursionlimit(1000000)

    def attr_strat(player, target, alive):
        attr = set(target)
        st = {}
        count = {}
        queue = list(target)
        while queue:
            v = queue.pop()
            for u in preds[v]:
                if u in attr or u not in alive:
                    continue
                if mover[u] == player:
                    attr.add(u)
                    st[u] = v
                    queue.append(u)
                else:
                    c = count.get(u)
                    if c is None:
                        c = sum(1 for w in succs[u] if w in alive)
                    c -= 1
                    count[u] = c
                    if c == 0:
                        attr.add(u)
                        queue.append(u)
        return attr, st

    def solve(alive):
        if not alive:
            return set(), set(), {}
        d = max(prio[v] for v in alive)
        i = d % 2
        U = {v for v in alive if prio[v] == d}
        A, sA = attr_strat(i, U, alive)
        W = [None, None]
        sub = solve(alive - A)
        Wp = [sub[0], sub[1]]
        sp = sub[2]
        if not Wp[1 - i]:
            W[i] = set(alive)
            W[1 - i] = set()
            st = dict(sp)
            st.update(sA)
            for v in U:
                if mover[v] == i and v not in st:
                    for w in succs[v]:
                        if w in alive:
                            st[v] = w
                            break
            return W[0], W[1], st
        B, sB = attr_strat(1 - i, Wp[1 - i], alive)
        sub2 = solve(alive - B)
        W[i] = sub2[i]
        W[1 - i] = sub2[1 - i] | B
        st = dict(sub2[2])
        # the strategy of 1-i in B: sp on W'_{1-i}, sB on the rest of B
        for v in Wp[1 - i]:
            if v in sp:
                st[v] = sp[v]
        for v, w in sB.items():
            if v not in Wp[1 - i]:
                st[v] = w
        return W[0], W[1], st
    return solve(set(range(n)))


class ParityGame:
    """B: the game of spec against the parity automaton of an NBA."""

    def __init__(self, spec, nba, limit=300000):
        self.spec = spec
        self.dpa = Safra(nba)
        ni, no = len(spec.ins), len(spec.outs)
        self.ni, self.no = ni, no
        worst = 2 * self.dpa.n + 2
        # env vertex: ('e', arena, tree, prio); sys vertex: ('s', arena, tree, inp)
        init = ('e', spec.initial(), self.dpa.init, 0)
        edge_letter = {}

        def moves(v):
            if v[0] == 'e':
                return [('s', v[1], v[2], i) for i in range(1 << ni)]
            _, a, t, i = v
            out = []
            for o in range(1 << no):
                a2, sigma = spec.step(a, spec.letter_bits(i, o))
                if sigma is None:
                    t2, p = t, 0
                else:
                    t2, pm = self.dpa.step(t, sigma)
                    p = worst - pm      # min-parity -> max-parity, parity kept
                out.append(('e', a2, t2, p))
            return out
        self.verts, self.idx, self.succs = explore_limited(init, moves, limit)
        n = len(self.verts)
        self.preds = [[] for _ in range(n)]
        for v, ss in enumerate(self.succs):
            for w in ss:
                self.preds[w].append(v)
        self.mover = [1 if self.verts[v][0] == 'e' else 0 for v in range(n)]
        self.prio = [self.verts[v][3] if self.verts[v][0] == 'e' else 0 for v in range(n)]
        self.W0, self.W1, self.strat = zielonka(n, self.succs, self.preds,
                                                self.mover, self.prio)
        self.realizable = 0 in self.W0

    def sys_moves(self, v):
        """The outputs (with targets) that keep the system winning at the
        system vertex v."""
        out = []
        for o, w in enumerate(self.succs[v]):
            if w in self.W0:
                out.append((o, w))
        return out


def check_strategy(pg, nba, for_system):
    """Certificate: the strategy of the winner of pg, played against every
    move of the other player, allows no play that the NBA (of the negation
    of the spec when for_system, of the spec otherwise) accepts. Returns
    True when the certificate holds."""
    spec = pg.spec
    st = pg.strat
    # product vertices: (game vertex, nba state)
    start = []
    for q in nba.init:
        start.append((0, q))
    seen = set(start)
    order = list(start)
    adj = {}
    i = 0
    while i < len(order):
        v, q = order[i]
        i += 1
        out = []
        gv = pg.verts[v]
        if gv[0] == 'e':
            if for_system:
                nxt = list(pg.succs[v])
            else:
                nxt = [st[v]]
            for w in nxt:
                out.append((w, q))
        else:
            _, a, t, inp = gv
            if for_system:
                os_ = [pg.succs[v].index(st[v])]
            else:
                os_ = range(len(pg.succs[v]))
            for o in os_:
                w = pg.succs[v][o]
                a2, sigma = spec.step(a, spec.letter_bits(inp, o))
                if sigma is None:
                    out.append((w, q))
                else:
                    for q2 in nba.succ(q, sigma):
                        out.append((w, q2))
        adj[(v, q)] = out
        for x in out:
            if x not in seen:
                seen.add(x)
                order.append(x)
    # an accepting cycle: an accepting nba state on a cycle of the product
    return not has_accepting_cycle(order, adj, lambda x: x[1] in nba.acc)


def has_accepting_cycle(nodes, adj, is_acc):
    """Tarjan's SCCs, iteratively; True when some nontrivial SCC holds an
    accepting node."""
    index = {}
    low = {}
    onstack = set()
    stack = []
    counter = [0]
    for root in nodes:
        if root in index:
            continue
        work = [(root, 0)]
        index[root] = low[root] = counter[0]
        counter[0] += 1
        stack.append(root)
        onstack.add(root)
        while work:
            v, pi = work[-1]
            succ = adj.get(v, [])
            if pi < len(succ):
                work[-1] = (v, pi + 1)
                w = succ[pi]
                if w not in index:
                    index[w] = low[w] = counter[0]
                    counter[0] += 1
                    stack.append(w)
                    onstack.add(w)
                    work.append((w, 0))
                elif w in onstack:
                    low[v] = min(low[v], index[w])
            else:
                work.pop()
                if work:
                    u = work[-1][0]
                    low[u] = min(low[u], low[v])
                if low[v] == index[v]:
                    comp = []
                    while True:
                        w = stack.pop()
                        onstack.discard(w)
                        comp.append(w)
                        if w == v:
                            break
                    nontrivial = len(comp) > 1 or v in adj.get(v, [])
                    if nontrivial and any(is_acc(x) for x in comp):
                        return True
    return False


def find_accepting_lasso(spec, nba, limit=400000):
    """A trace (every stream free) whose derived word the NBA accepts:
    (prefix letters, loop letters), or None when the language is empty."""
    ni, no = len(spec.ins), len(spec.outs)
    letters = [spec.letter_bits(a, b) for a, b in spec.letters()]
    start = [(spec.initial(), q) for q in nba.init]
    parent = {s: None for s in start}
    order = list(start)
    adj = {}
    i = 0
    while i < len(order):
        if len(order) > limit:
            raise Undecided('emptiness check larger than %d' % limit)
        v = order[i]
        i += 1
        a, q = v
        out = []
        for l in letters:
            a2, sigma = spec.step(a, l)
            q2s = [q] if sigma is None else nba.succ(q, sigma)
            for q2 in q2s:
                w = (a2, q2)
                out.append((l, w))
                if w not in parent:
                    parent[w] = (v, l)
                    order.append(w)
        adj[v] = out
    # find an accepting node on a cycle, then a path to it and the cycle
    for v in order:
        if v[1] not in nba.acc:
            continue
        # BFS from v back to v
        prev = {}
        dq = [v]
        found = False
        j = 0
        while j < len(dq) and not found:
            u = dq[j]
            j += 1
            for l, w in adj[u]:
                if w == v:
                    prev[('end',)] = (u, l)
                    found = True
                    break
                if w not in prev:
                    prev[w] = (u, l)
                    dq.append(w)
        if not found:
            continue
        loop = []
        u, l = prev[('end',)]
        loop.append(l)
        while u != v:
            u, l = prev[u]
            loop.append(l)
        loop.reverse()
        pre = []
        u = v
        while parent[u] is not None:
            u, l = parent[u]
            pre.append(l)
        pre.reverse()
        return pre, loop
    return None


# ---------------------------------------------------------------------------
# the direct semantics on an ultimately periodic trace

def holds(f, prefix, loop, ins, outs, miss=None):
    """The truth of f at step 0 on the trace prefix loop^omega (lists of
    letters, each an int over ins + outs, inputs in the low bits). Missing
    samples: miss=None evaluates three-valued (None when the value depends
    on them), else every comparison that reads one is miss. Evaluated by
    the definitions, on positions up to where every subformula has become
    periodic."""
    names = sorted(ins) + sorted(outs)
    bit = {x: i for i, x in enumerate(names)}
    P, L = len(prefix), len(loop)
    assert L > 0

    def letter(n):
        return prefix[n] if n < P else loop[(n - P) % L]

    def sval(x, n):
        return (letter(n) >> bit[x]) & 1

    ds = offsets(f)
    D = max([0] + [d for d in ds if d > 0])
    K = max([0] + [-d for d in ds if d < 0])
    cs = tc_consts(f) + [k for _, k in fixed_reads(f)]
    C = max(cs) + 1 if cs else 0
    pdepth = past_depth(f)
    T0 = P + K + D + C + (pdepth + 1) * L
    M = T0 + L             # positions 0..M-1, successor of M-1 is T0
    N = T0 + 2 * L         # past values are checked to repeat up to here

    def nxt(n):
        return n + 1 if n + 1 < M else T0

    memo = {}

    def AND(a, b):
        if a is False or b is False:
            return False
        if a is None or b is None:
            return None
        return True

    def OR(a, b):
        if a is True or b is True:
            return True
        if a is None or b is None:
            return None
        return False

    def NOT(a):
        return None if a is None else (not a)

    def ev(g, n):
        key = (g, n)
        if key in memo:
            return memo[key]
        r = _ev(g, n)
        memo[key] = r
        return r

    def _ev(g, n):
        k = g[0]
        if k == 'T':
            return True
        if k == 'F' and len(g) == 1:
            return False
        if k == 'tc':
            return tc_holds(g[1], n, g[2])
        if k == 'cmp':
            vs = []
            for t in (g[2], g[3]):
                if t[0] == 'c':
                    vs.append(t[1])
                elif t[0] == 'fx':
                    vs.append(sval(t[1], t[2]))
                else:
                    m = n + t[2]
                    vs.append(None if m < 0 else sval(t[1], m))
            if None in vs:
                return miss
            return (vs[0] == vs[1]) == (g[1] == '=')
        if k == 'not':
            return NOT(ev(g[1], n))
        if k == 'and':
            return AND(ev(g[1], n), ev(g[2], n))
        if k == 'or':
            return OR(ev(g[1], n), ev(g[2], n))
        if k == 'imp':
            return OR(NOT(ev(g[1], n)), ev(g[2], n))
        if k == 'iff':
            a, b = ev(g[1], n), ev(g[2], n)
            return None if a is None or b is None else a == b
        if k == 'xor':
            a, b = ev(g[1], n), ev(g[2], n)
            return None if a is None or b is None else a != b
        if k in PAST:
            # by the definitions, over the steps 0..n
            if k == 'O':
                r = False
                for m in range(n + 1):
                    r = OR(r, ev(g[1], m))
                return r
            if k == 'H':
                r = True
                for m in range(n + 1):
                    r = AND(r, ev(g[1], m))
                return r
            if k == 'S':
                # exists m <= n: b(m) and a(j) for m < j <= n
                r = False
                for m in range(n + 1):
                    c = ev(g[2], m)
                    for j in range(m + 1, n + 1):
                        c = AND(c, ev(g[1], j))
                    r = OR(r, c)
                return r
            if k == 'Tr':
                # for all m <= n: b(m) or a(j) for some m < j <= n
                r = True
                for m in range(n + 1):
                    c = ev(g[2], m)
                    for j in range(m + 1, n + 1):
                        c = OR(c, ev(g[1], j))
                    r = AND(r, c)
                return r
        # future operators: positions from n on, following nxt; the walk
        # visits every position reachable once (at most M steps)
        seq = []
        m = n
        visited = set()
        while m not in visited:
            visited.add(m)
            seq.append(m)
            m = nxt(m)
        # seq then repeats from position m (inside the loop part)
        cyc = seq[seq.index(m):]
        if k == 'G':
            r = True
            for m in seq:
                r = AND(r, ev(g[1], m))
            return r
        if k == 'F':
            r = False
            for m in seq:
                r = OR(r, ev(g[1], m))
            return r
        if k in ('U', 'W', 'R'):
            # a U b: some j with b(j) and a before it; on the lasso a
            # witness repeats, so the walk seq (then the cycle once more)
            # covers every case
            walk = seq + cyc
            if k == 'R':
                # a R b = !( !a U !b )
                r = False
                pre = True
                for m in walk:
                    c = AND(pre, NOT(ev(g[2], m)))
                    r = OR(r, c)
                    pre = AND(pre, NOT(ev(g[1], m)))
                return NOT(r)
            r = False
            pre = True
            for m in walk:
                r = OR(r, AND(pre, ev(g[2], m)))
                pre = AND(pre, ev(g[1], m))
            if k == 'W':
                # or a at every step
                allA = True
                for m in seq:
                    allA = AND(allA, ev(g[1], m))
                r = OR(r, allA)
            return r
        raise ValueError(g)

    # the past and the atoms must be periodic from T0: the loop is long
    # enough when their values at T0..T0+L-1 equal those one period later
    for g in subformulas(f):
        if g[0] in PAST or g[0] in ('cmp', 'tc'):
            for j in range(L):
                assert ev(g, T0 + j) == ev(g, T0 + L + j), ('not periodic', g)
    return ev(f, 0)


def past_depth(f):
    k = f[0]
    d = max([0] + [past_depth(c) for c in kids(f)])
    return d + (1 if k in PAST else 0)


# ---------------------------------------------------------------------------
# acceptance of a trace by the constructions (for the cross-checks)

def derived_word(spec, prefix, loop):
    """The derived letters of the trace as an ultimately periodic word
    (pre, cyc), by running the arena."""
    L = len(loop)
    P = len(prefix)
    letters = []
    a = spec.initial()
    states = {}
    n = 0
    out = []
    while True:
        l = prefix[n] if n < P else loop[(n - P) % L]
        phase = None if n < P else (n - P) % L
        if phase is not None:
            key = (a, phase)
            if key in states:
                start = states[key]
                return out[:start], out[start:]
            states[key] = len(out)
        a, sigma = spec.step(a, l)
        if sigma is not None:
            out.append(sigma)
        else:
            # keep positions aligned: before the formula's step 0 nothing is
            # emitted; record the state index anyway
            pass
        n += 1
        if n > 100000:
            raise RuntimeError('derived word does not repeat')


def nba_accepts(nba, pre, cyc):
    """Whether the NBA accepts pre cyc^omega."""
    if not cyc:
        raise ValueError('empty loop')
    P, L = len(pre), len(cyc)

    def letter(i):
        return pre[i] if i < P else cyc[(i - P) % L]
    # product nodes (q, position) with positions 0..P+L-1, next of last = P
    start = [(q, 0) for q in nba.init]
    adj = {}
    order = list(start)
    seen = set(start)
    i = 0
    while i < len(order):
        q, pos = order[i]
        i += 1
        npos = pos + 1 if pos + 1 < P + L else P
        out = [(q2, npos) for q2 in nba.succ(q, letter(pos))]
        adj[(q, pos)] = out
        for x in out:
            if x not in seen:
                seen.add(x)
                order.append(x)
    return has_accepting_cycle(order, adj, lambda x: x[0] in nba.acc)


def dpa_accepts(dpa, pre, cyc):
    P, L = len(pre), len(cyc)
    t = dpa.init
    for s in pre:
        t, _ = dpa.step(t, s)
    seen = {}
    prios = []
    i = 0
    while True:
        key = (t, i % L)
        if key in seen:
            loopp = prios[seen[key]:]
            return min(loopp) % 2 == 0
        seen[key] = len(prios)
        t, p = dpa.step(t, cyc[i % L])
        prios.append(p)
        i += 1


# ---------------------------------------------------------------------------
# verdicts

def realizability(f, check=True, kmax=6, limit=300000, want_game=False):
    """The realizability verdict of f (True / False), by construction B,
    certified against the automata of A, and compared with A's bounded
    synthesis when check. Raises Refused or Undecided."""
    res = {}
    verdicts = []
    misses = (False, True) if any(d < 0 for d in offsets(f)) else (False,)
    for miss in misses:
        spec = Spec(f, miss=miss)
        fut = spec.future
        nb_pos_go = gastin_oddoux(fut)
        pg = ParityGame(spec, nb_pos_go, limit=limit)
        verdicts.append(pg.realizable)
        if miss is False:
            res['game'] = pg
            res['spec'] = spec
    if len(set(verdicts)) > 1:
        raise Refused('a read before step 0 decides the verdict')
    v = verdicts[0]
    if check:
        spec, pg = res['spec'], res['game']
        fut = spec.future
        nba_neg = gpvw(future_neg(fut))
        nba_pos = gpvw(fut)
        cert = check_strategy(pg, nba_neg if v else nba_pos, for_system=v)
        res['cert'] = cert
        if not cert:
            raise AssertionError('strategy certificate fails for %s' % to_tau(f))
        try:
            bv, kb = bounded_synthesis(spec, nba_neg, nba_pos, kmax=kmax, limit=limit)
            res['bounded'] = (bv, kb)
            if bv != v:
                raise AssertionError('A and B disagree on %s: A %s B %s' % (to_tau(f), bv, v))
        except Undecided:
            res['bounded'] = None
    res['verdict'] = v
    return res if want_game else v


def choice_matters(f, limit=300000):
    """Whether the truth of f on some trace depends on the values of the
    comparisons that read before step 0: f read with every missing
    comparison true, and its negation read likewise, hold together on some
    trace."""
    if not any(d < 0 for d in offsets(nnf(f))):
        return False
    g = ('and', f, ('not', f))
    # nnf of g pushes the negation to the comparisons of the right side,
    # each of which is then read with missing = True as well
    spec = Spec(g, miss=True)
    nba = gpvw(spec.future)
    return find_accepting_lasso(spec, nba, limit=limit) is not None


def trace_sat(f, limit=300000, ins=None, outs=None):
    """Whether some trace satisfies f (all streams free): automaton
    emptiness by both constructions, the witness checked by holds."""
    spec = Spec(f, ins=ins, outs=outs)
    nba1 = gpvw(spec.future)
    w1 = find_accepting_lasso(spec, nba1, limit=limit)
    nba2 = gastin_oddoux(spec.future)
    w2 = find_accepting_lasso(spec, nba2, limit=limit)
    if (w1 is None) != (w2 is None):
        raise AssertionError('trace_sat: constructions disagree on %s' % to_tau(f))
    for w in (w1, w2):
        if w is not None:
            pre, loop = w
            if not loop:
                raise AssertionError('empty loop')
            r = holds(f, pre, loop, spec.ins, spec.outs, miss=None)
            if r is not True:
                raise AssertionError('witness does not satisfy %s: %r' % (to_tau(f), w))
    return w1 is not None, w1


def validity(f, limit=300000):
    """Whether every trace satisfies f."""
    sat_neg, w = trace_sat(('not', f), limit=limit,
                           ins=sorted(x for x in streams(f) if is_input(x)),
                           outs=sorted(x for x in streams(f) if not is_input(x)))
    return not sat_neg


# ---------------------------------------------------------------------------
# run: the outputs every winning strategy gives

def forced_outputs(f, inputs, limit=300000):
    """inputs: list over steps of dicts input -> bit. Returns a list over
    steps of dicts output -> bit, holding the outputs that every play of a
    winning strategy on these inputs gives (None at a step means the
    system has no winning move there, which cannot happen when f is
    realizable)."""
    res = realizability(f, check=False, limit=limit, want_game=True)
    if not res['verdict']:
        raise ValueError('unrealizable')
    pg = res['game']
    spec = res['spec']
    cur = {0}
    out = []
    for step_in in inputs:
        inp = 0
        for j, x in enumerate(spec.ins):
            inp |= step_in.get(x, 0) << j
        possible = {x: set() for x in spec.outs}
        nxt = set()
        for v in cur:
            sv = pg.succs[v][inp]
            assert pg.verts[sv][3] == inp
            for o, w in pg.sys_moves(sv):
                for j, x in enumerate(spec.outs):
                    possible[x].add((o >> j) & 1)
                nxt.add(w)
        if not nxt:
            out.append(None)
            break
        out.append({x: next(iter(s)) for x, s in possible.items() if len(s) == 1})
        cur = nxt
    return out
