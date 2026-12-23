#!/usr/bin/env python3
"""The verdict of a Tau question over finite traces, by the definition alone.

A shifted read is a bounded quantifier over the steps that exist, around the
atomic comparison: phi(x[t-1]) is `ex s (s = t-1 && phi(x[s]))`, false where the
step does not exist, and phi(x[t-1*]) is `all s (s = t-1 -> phi(x[s]))`, true
there; the same for every shift, back or ahead, and for fixed steps. `!=`, `>=`
and `<=` of an ordered type and every `!`-form are negations and expanded first.
Several shifted reads in one atom: the strong ones outermost. Every statement is
asked from step 0 on. The system ends the trace.

`sat` asks for a program, as `realizable` does; `valid` speaks of traces, the
inputs read as outputs (README "Satisfiability"). So every strategy up to N steps
is tried when a formula reads an input, and every trace otherwise and for `valid`,
over bv[n], and over sbf with the values 0 and 1 only. Floating-point values that
are only compared are the points of an order: the constants of the formula, and as
many below, between and above them as it has reads. A history entry `%N` and a call of a definition
are the formula written in their place.
Nothing here shares code with Tau.

  finite_traces.py ask 'sat G(o1[t]:bv[1] = 1)'   the verdict and the steps tried
  finite_traces.py tests BUILD/.../CTestTestfile.cmake
      the REPL tests over finite traces of a build, each question it can read
      answered and compared with what the test accepts; exit code 1 when one
      differs. A fixed step before step 0 inside a constant (`i1[-1]`), a value
      the program chooses, reads here as a step that does not exist.
"""
import itertools, re, sys, functools, time
sys.setrecursionlimit(10000)

class Unread(Exception): pass

TOKEN = re.compile(r"""\s*(?:
 (?P<con>\[\s*(?:t\s*(?:<=|>=|!=|=|<|>)\s*\d+|\d+\s*(?:<=|>=|!=|=|<|>)\s*t)\s*\])
|(?P<io>(?:[io]\w*|this|u)\s*\[\s*(?:t\s*(?:[-+]\s*\d+\s*)?|-?\d+\s*)\*?\s*\])
|(?P<uc><:\w+>)
|(?P<num>\d+)
|(?P<op><->|\|\||&&|\^\^|->|<-|!<=|!>=|!<|!>|!=|<=|>=|=|<|>|!|\(|\)|\{|\}|\||&|\^|'|\+|-|\*|\?|:|;|,|\.)
|(?P<word>[A-Za-z_]\w*)
)""", re.X)
TYPE = re.compile(r":\s*(bv\s*\[\s*(\d+)\s*\]|sbf|tau|qlt|qint|hsb|int|nlang)")
PRE = {'G': 'G', 'always': 'G', 'F': 'F', 'sometimes': 'F', 'O': 'O', 'once': 'O', 'H': 'H', 'historically': 'H'}
BIN = {'U': 'U', 'until': 'U', 'R': 'R', 'release': 'R', 'W': 'W', 'weak_until': 'W', 'S': 'S', 'since': 'S', 'T': 'T', 'trigger': 'T'}
REL = {'=', '!=', '<', '>', '<=', '>=', '!<', '!>', '!<=', '!>='}

class Parser:
    def __init__(self, s, types=None):
        self.s, self.i, self.types = s, 0, {} if types is None else types
    def peek(self):
        m = TOKEN.match(self.s, self.i)
        if not m:
            if self.s[self.i:].strip() in ('', '.'): return (None, None, len(self.s))
            raise Unread('at ' + self.s[self.i:self.i+20])
        return (m.lastgroup, m.group(m.lastgroup), m.end())
    def take(self, want=None):
        k, v, e = self.peek()
        if want is not None and v != want: raise Unread(f'{want} at {self.s[self.i:self.i+20]}')
        self.i = e
        return k, v
    def typed(self):
        m = TYPE.match(self.s, self.i)
        if not m: return None
        self.i = m.end()
        return ('bv', int(m[2])) if m[2] else (m[1], 1)
    # formulas, the loosest first: -> <- <-> || ^^ && binary-temporal prefix
    def formula(self): return self.right(['->', '<-', '<->', '||', '^^', '&&'], 0)
    def right(self, ops, n):
        if n == len(ops): return self.temporal()
        a = self.right(ops, n + 1)
        if self.peek()[1] == ops[n]:
            self.take()
            return (ops[n], a, self.right(ops, n))
        return a
    def temporal(self):
        a = self.prefix()
        k, v, _ = self.peek()
        if k == 'word' and v in BIN:
            self.take()
            return (BIN[v], a, self.temporal())
        return a
    def prefix(self):
        k, v, e = self.peek()
        if v == '!': self.take(); return ('!', self.prefix())
        if k == 'con':
            self.take()
            m = re.match(r'\[\s*(?:t\s*(\W+?)\s*(\d+)|(\d+)\s*(\W+?)\s*t)\s*\]', v)
            flip = {'<': '>', '>': '<', '<=': '>=', '>=': '<='}
            return ('con', m[1], int(m[2])) if m[1] else ('con', flip.get(m[4], m[4]), int(m[3]))
        if k == 'word' and v in PRE:
            self.take(); return (PRE[v], self.prefix())
        if k == 'word' and v == 'T': self.take(); return ('T1',)
        if v == '(':
            at = self.i
            try:                      # a parenthesized formula, unless a term
                self.take()
                x = self.formula()
                self.take(')')
                if self.peek()[1] in REL or self.peek()[1] in ('&', '|', "'", '^', '+', '-', '*'): raise Unread('term')
                return x
            except Unread:
                self.i = at
        return self.atom()
    def atom(self):
        a = self.term()
        k, op, _ = self.peek()
        if a[0] == 'spec' and k is None: return a[1]  # `realizable { A }:tau` asks A
        if op not in REL: raise Unread('no relation at ' + self.s[self.i:self.i+20])
        self.take()
        b = self.term()
        if op == '<=' and self.peek()[1] == '<=':
            self.take()
            c = self.term()
            return ('&&', self.rel('<=', a, b), self.rel('<=', b, c))
        return self.rel(op, a, b)
    def rel(self, op, a, b): return ('cmp', op, a, b)
    def term(self): return self.tor()
    def tor(self):
        a = self.txor()
        while self.peek()[1] == '|': self.take(); a = ('|', a, self.txor())
        return a
    def txor(self):
        a = self.tand()
        while self.peek()[1] == '^': self.take(); a = ('^', a, self.tand())
        return a
    def tand(self):
        a = self.tsum()
        while True:
            k, v, _ = self.peek()
            if v == '&': self.take(); a = ('&', a, self.tsum())
            else: return a
    def tsum(self):
        a = self.tmul()
        while self.peek()[1] in ('+', '-'): v = self.take()[1]; a = (v, a, self.tmul())
        return a
    def tmul(self):
        a = self.tneg()
        while self.peek()[1] == '*': self.take(); a = ('*', a, self.tneg())
        return a
    def tneg(self):
        a = self.tatom()
        while self.peek()[1] == "'": self.take(); a = ("'", a)
        return a
    def tatom(self):
        k, v, _ = self.peek()
        if v == '(':
            self.take(); x = self.term(); self.take(')'); return x
        if k == 'io':
            self.take()
            m = re.match(r'(\w+)\s*\[\s*(?:(t)\s*(?:([-+])\s*(\d+))?|(-?\d+))\s*(\*?)\s*\]', v)
            ty = self.typed()
            if ty:
                if self.types.setdefault(m[1], ty) != ty: raise Unread('two types')
            at = ('t', int((m[3] or '+') + (m[4] or '0'))) if m[2] else ('k', int(m[5]))
            return ('io', m[1], at, bool(m[6]))
        if k == 'uc':
            self.take(); ty = self.typed()
            if ty: self.types.setdefault(v, ty)
            return ('uc', v)
        if k == 'num':
            self.take(); ty = self.typed()
            if v not in '01': raise Unread('numeral')
            return ('all', v == '1', ty)
        if v == '{':
            d, j = 0, self.s.index('{', self.i)
            while True:
                c = self.s[j]
                d += (c == '{') - (c == '}')
                j += 1
                if d == 0: break
            inner = self.s[self.s.index('{', self.i) + 1:j - 1]
            self.i = j
            ty = self.typed()
            if re.fullmatch(r'\s*(#b[01]+|#x[0-9a-fA-F]+|\d+)\s*', inner):
                x = inner.strip()
                return ('val', int(x[2:], 2) if x[:2] == '#b' else int(x[2:], 16) if x[:2] == '#x' else int(x), ty)
            if ty != ('tau', 1): raise Unread('constant ' + inner)
            p = Parser(inner.rstrip().rstrip('.'), {})
            f = p.formula()
            if p.peek()[0] or p.s[p.i:].strip(' .'): raise Unread('constant rest')
            return ('spec', f, p.types)
        raise Unread('term at ' + self.s[self.i:self.i+20])

def parts(f):
    # a constant of type tau is one part: its streams are its own
    yield f
    for x in f[1:] if f[0] != 'spec' else ():
        if isinstance(x, tuple) and x and isinstance(x[0], str): yield from parts(x)

def is_spec(t): return any(x[0] == 'spec' for x in parts(t))

class Judge:
    """@p f on traces: a trace is a list of steps, a step a dict name -> value."""
    def __init__(self, f, types, consts=None):
        self.f, self.consts = f, dict(consts or {})
        self.types = dict(types)
        self.names = sorted({x[1] for x in parts(f) if x[0] == 'io' and isinstance(x[1], str)})
        for x in parts(f):
            if x[0] == 'cmp': self.infer(x)
        for n in self.names + sorted({x[1] for x in parts(f) if x[0] == 'uc'}):
            self.types.setdefault(n, ('sbf', 1))  # any Boolean type: 0 and 1 are read
            if self.types[n][0] not in ('bv', 'sbf'): raise Unread('type ' + self.types[n][0])
    def infer(self, x):
        here = [y for t in x[2:] for y in parts(t) if y[0] in ('io', 'uc')]
        known = {self.types[y[1]] for y in here if y[1] in self.types}
        known |= {y[2] for t in x[2:] for y in parts(t) if y[0] in ('all', 'val') and y[2]}
        if len(known) == 1:
            for y in here: self.types.setdefault(y[1], *known)
    def width(self, t):
        for y in parts(t):
            if y[0] in ('io', 'uc'): return self.types[y[1]]
            if y[0] in ('all', 'val') and y[2]: return y[2]
        return None
    def term(self, t, tr, i, w):
        k = t[0]
        if k == 'io':
            s = i + t[2][1] if t[2][0] == 't' else t[2][1]
            return tr[s][t[1]]
        if k == 'uc': return self.consts[t[1]]
        full = (1 << w[1]) - 1
        if k == 'all': return full if t[1] else 0
        if k == 'val': return t[1] & full
        a = self.term(t[1], tr, i, w)
        if k == "'": return ~a & full
        b = self.term(t[2], tr, i, w)
        return {'&': a & b, '|': a | b, '^': a ^ b, '+': a + b, '-': a - b, '*': a * b}[k] & full
    def zero_of(self, x):
        """`spec = 0` and `spec != 0` of constants of type tau without inputs:
        without inputs a program is one trace, so the operations are those of
        its formula."""
        op, a, b = x[1:]
        if op not in ('=', '!='): raise Unread('order of tau')
        if a[0] == 'all': a, b = b, a
        types = {}
        def formula(t):
            if t[0] == 'spec':
                for n, ty in t[2].items():
                    if types.setdefault(n, ty) != ty: raise Unread('two types')
                return t[1]
            if t[0] == 'all': return ('T1',) if t[1] else ('!', ('T1',))
            if t[0] == "'": return ('!', formula(t[1]))
            if t[0] in '&|^': return ({'&': '&&', '|': '||', '^': '^^'}[t[0]], formula(t[1]), formula(t[2]))
            raise Unread('term of tau')
        f = ('^^', formula(a), formula(b))
        for n in {y[1] for y in parts(f) if y[0] == 'uc'}:
            if n in self.types and types.setdefault(n, self.types[n]) != self.types[n]: raise Unread('two types')
        j = Judge(f, types, self.consts)
        if any(n[0] == 'i' for n in j.names): raise Unread('a constant with inputs')
        key = (f, tuple(sorted((n, self.consts[n]) for n in {y[1] for y in parts(f) if y[0] == 'uc'})))
        if key not in ZERO: ZERO[key] = j.some_trace(BOUND) is None
        return ZERO[key] == (op == '=')
    def atom(self, x, tr, i):
        op, a, b = x[1:]
        if is_spec(a) or is_spec(b): return self.zero_of(x)
        w = self.width(a) or self.width(b)
        if w is None: raise Unread('untyped comparison')
        neg = op[0] == '!'
        op = {'!=': '=', '!<': '<', '!>': '>', '!<=': '<=', '!>=': '>='}.get(op, op)
        if w[0] == 'bv':
            if op == '>=': op, neg = '<', not neg
            elif op == '<=': op, neg = '>', not neg
        strong = weak = False
        for t in (a, b):
            for y in parts(t):
                if y[0] == 'io':
                    s = i + y[2][1] if y[2][0] == 't' else y[2][1]
                    if not 0 <= s < len(tr):
                        if y[3]: weak = True
                        else: strong = True
        if strong or weak: v = not strong
        else:
            p, q = self.term(a, tr, i, w), self.term(b, tr, i, w)
            if w[0] == 'bv': v = {'=': p == q, '<': p < q, '>': p > q}[op]
            else: v = {'=': p == q, '<=': p & ~q == 0, '>=': q & ~p == 0,
                '<': p & ~q == 0 and p != q, '>': q & ~p == 0 and p != q}[op]
        return v != neg
    def holds(self, tr):
        n, memo = len(tr), {}
        def at(f, i):
            k = f[0]
            if k == 'con': return {'=': i == f[2], '!=': i != f[2], '<': i < f[2], '>': i > f[2], '<=': i <= f[2], '>=': i >= f[2]}[f[1]]
            if k == 'T1': return True
            key = (id(f), i)
            if key in memo: return memo[key]
            if k == 'cmp': v = self.atom(f, tr, i)
            elif k == '!': v = not at(f[1], i)
            elif k == '&&': v = at(f[1], i) and at(f[2], i)
            elif k == '||': v = at(f[1], i) or at(f[2], i)
            elif k == '^^': v = at(f[1], i) != at(f[2], i)
            elif k == '->': v = not at(f[1], i) or at(f[2], i)
            elif k == '<-': v = at(f[1], i) or not at(f[2], i)
            elif k == '<->': v = at(f[1], i) == at(f[2], i)
            elif k == 'G': v = all(at(f[1], j) for j in range(i, n))
            elif k == 'F': v = any(at(f[1], j) for j in range(i, n))
            elif k == 'H': v = all(at(f[1], j) for j in range(i + 1))
            elif k == 'O': v = any(at(f[1], j) for j in range(i + 1))
            elif k in 'UW':
                v = k == 'W'
                for j in range(i, n):
                    if at(f[2], j): v = True; break
                    if not at(f[1], j): v = False; break
            elif k == 'R':
                v = True
                for j in range(i, n):
                    if not at(f[2], j): v = False; break
                    if at(f[1], j): break
            elif k == 'S':
                v = False
                for j in range(i, -1, -1):
                    if at(f[2], j): v = True; break
                    if not at(f[1], j): break
            elif k == 'T':
                v = True
                for j in range(i, -1, -1):
                    if not at(f[2], j): v = False; break
                    if at(f[1], j): break
            else: raise Unread('operator ' + k)
            memo[key] = v
            return v
        return at(self.f, 0)
    def steps(self, names):
        return [dict(zip(names, v)) for v in itertools.product(*(range(1 << self.types[n][1]) for n in names))]
    def bits(self, names): return sum(self.types[n][1] for n in names)
    def some_trace(self, N):
        """The shortest trace of at most N steps that meets f."""
        S = self.steps(self.names)
        for n in range(1, N + 1):
            if self.bits(self.names) * n > 16: raise Unread('too many traces')
            for tr in itertools.product(S, repeat=n):
                if self.holds(tr): return tr
        return None
    def wins(self, N):
        I, O = [n for n in self.names if n[0] == 'i'], [n for n in self.names if n[0] != 'i']
        if self.bits(self.names) * N > 14: raise Unread('too many strategies')
        SI, SO = self.steps(I), self.steps(O)
        def win(tr):
            if tr and self.holds(tr): return True
            if len(tr) == N: return False
            return all(any(win(tr + [{**i, **o}]) for o in SO) for i in SI)
        return win([])

BOUND, ZERO = 4, {}

FLOAT = r':\s*(?:f16|f32|f64|f128|float\s*\[\s*\d+\s*,\s*\d+\s*\])'
def as_order(q):
    """@p q with its floating-point values as points of an order, bv[n]: with r
    reads in it, r points below, between and above the constants, enough for a
    chain of all of them. `flt(x, y)` is the atomic `x < y` on numbers, and
    `signbit(x)` is `x < 0.0`: only -0.0 and what is below it has the sign."""
    if not re.search(FLOAT, q): return q
    if re.search(r'\b(?!flt|signbit)[a-z]\w*\s*\(\s*[io]\d', q): raise Unread('float operation')
    con = r'\{\s*(-?\d+(?:\.\d+)?)\s*\}\s*' + FLOAT
    values = {float(x) for x in re.findall(con, q)}
    if any(str(x) == '-0.0' for x in map(float, re.findall(con, q))): raise Unread('-0.0')
    if re.search(r'[-+*/%]', re.sub(con + r'|\[[^\]]*\]|->|<->|<-', ' ', q)): raise Unread('float arithmetic')
    read = r'([io]\w*\s*\[[^\]]*\])'
    for a, b in re.findall(rf'{read}(?:\s*{FLOAT})?\s*[<>=!]+\s*{read}', q):
        # `x[t-1] < x[t]` can need a new value at every step
        if a.split('[')[1] != b.split('[')[1]: raise Unread('a chain over the steps')
    if 'signbit' in q: values.add(0.0)
    r = max(1, len(set(re.findall(r'\b[io]\w*\s*\[[^\]]*\](?=\s*' + FLOAT + ')', q))))
    rank = {x: (r + 1) * i + r for i, x in enumerate(sorted(values))}
    ty = f':bv[{max(1, ((r + 1) * len(rank) + r - 1).bit_length())}]'
    q = re.sub(con, lambda m: '{%d}%s' % (rank[float(m[1])], ty), q)
    q = re.sub(FLOAT, ty, q)
    q = re.sub(r'\bflt\s*\(([^(),]*),([^(),]*)\)', r'(\1 < \2)', q)
    return re.sub(r'\bsignbit\s*\(([^(),]*)\)', lambda m: f'({m[1]} < {{{rank[0.0]}}}{ty})', q)

def written_out(q):
    """The last command of @p q over finite traces, with the history entries it
    names and the definitions it calls written in their place."""
    *before, q = [x.strip() for x in re.split(r'\.\s+(?=\S)', q.strip().rstrip('.'))]
    entries, defs, last = [], {}, 'finite'
    for x in before:
        if m := re.fullmatch(r'set ltl-semantics (\w+)', x): last = m[1]
        elif m := re.fullmatch(r'(\w+)\(([^()]*)\)\s*:=\s*(.*)', x, re.S):
            defs[m[1]] = [y.split(':')[0].strip() for y in m[2].split(',')], m[3]
        elif re.match(r'(sat|unsat|valid|(un)?realizable|n|normalize|set|get|run|solve|explicit|rounding|overflow)\b', x):
            raise Unread('a command before')
        else: entries.append(x)
    if last != 'finite': raise Unread('infinite traces')
    if re.search(r'%(?!\d)', q): raise Unread('history')
    q = re.sub(r'%(\d+)', lambda m: f'({entries[int(m[1]) - 1]})', q)
    def call(m):
        names, body = defs[m[1]]
        args = [x.strip() for x in m[2].split(',')]
        if len(args) != len(names): raise Unread('arguments')
        put = {}
        for n, a in zip(names, args):
            if put.setdefault(n, a) != a: raise Unread('no match')
        body = re.sub(r'\b(\w+)\b(?!\s*\[)', lambda v: put.get(v[1], v[1]), body)
        return f'({body})'
    for _ in range(len(defs) + 1):
        for n in defs: q = re.sub(rf'\b({n})\(([^()]*)\)', call, q)
    return q

def verdict(q, bound=None):
    """(verdict, the steps tried); Unread when the question is outside."""
    global BOUND
    q = as_order(written_out(q))
    m = re.match(r'\s*(sat|unsat|valid|realizable|unrealizable)\s+(.*?)\s*\.?\s*$', q, re.S)
    if not m: raise Unread('command')
    p = Parser(m[2])
    f = p.formula()
    if p.peek()[0]: raise Unread('rest ' + p.s[p.i:p.i+20])
    if m[1] == 'valid': f = ('!', f)
    far = max([1] + [abs(x[2][1]) + 1 for x in parts(f) if x[0] == 'io'] + [x[2] + 1 for x in parts(f) if x[0] == 'con']
        + [y[2][1] + 1 for x in parts(f) if x[0] == 'spec' for y in parts(x[1]) if y[0] == 'io'])
    j = Judge(f, p.types)
    N = bound or far + 2
    game = m[1] != 'valid' and any(n[0] == 'i' for n in j.names)
    limit = 14 if game else 16
    N = min(N, max(1, limit // max(1, j.bits(j.names))))
    if N < far: raise Unread(f'needs {far} steps')
    BOUND = N
    uc = sorted({x[1] for x in parts(f) if x[0] == 'uc'} | {y[1] for x in parts(f) if x[0] == 'spec' for y in parts(x[1]) if y[0] == 'uc'})
    for x in parts(f):
        if x[0] == 'spec':
            for n, ty in x[2].items():
                if n[0] == '<': j.types.setdefault(n, ty)
    won = False
    for vals in itertools.product(*(range(1 << j.types[n][1]) for n in uc)):
        k = Judge(f, j.types, dict(zip(uc, vals)))
        if (k.wins(N) if game else k.some_trace(N) is not None): won = True; break
    return ('T' if won == (m[1] in ('sat', 'realizable')) else 'F'), N

def tests(path):
    """The tests over finite traces of a generated test file: name, the
    question of a one-question test (else None), and what the test accepts."""
    s = open(path).read()
    blocks = re.split(r'\n(?=add_test\()', s)
    for b in blocks:
        m = re.match(r'add_test\(\[(=*)\[(.*?)\]\1\]', b)
        if not m: continue
        env = (re.search(r'ENVIRONMENT "(.*?)"', b, re.S) or [0, ''])[1]
        com = b[:b.index('set_tests_properties')] if 'set_tests_properties' in b else b
        off = 'FIXPOINT_ROUTE=off' in env
        if not ('SEMANTICS=finite' in env or re.search(r'ltl-semantics[ =]finite', com)): continue
        q = re.search(r'-e \\"(.*?)\\"', com, re.S)
        q = q[1].replace("\\\\", "\\") if q else None
        if q: q = re.sub(r'^\s*set ltl-semantics finite\s*\.\s*', '', q)
        want = (re.search(r'PASS_REGULAR_EXPRESSION "(.*?)(?<!\\)"', b, re.S) or [0, ''])[1]
        yield m[2], q, want.replace('\\\\', '\\'), off, com

def accepts(want):
    got = set()
    for v in 'TF':
        try:
            if any(re.search(w, f'[ %1 ]\n%1: {v}\n[ %1 ] tau> ') for w in want.split(';')): got.add(v)
        except re.error: pass
    return ''.join(sorted(got))

if __name__ == '__main__':
    if sys.argv[1] == 'ask':
        print(*verdict(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else None))
    elif sys.argv[1] == 'tests':
        from collections import Counter
        n, seen = Counter(), {}
        back = re.compile(r'\[\s*t\s*-\s*\d|\[\s*-\d')
        for name, q, want, off, com in tests(sys.argv[2]):
            n['finite tests'] += 1
            lb = bool(back.search(com))
            n['with a read back'] += lb
            w = accepts(want)
            if q not in seen:
                try: seen[q] = verdict(q) if q else ('-', 'no single question')
                except Unread as e: seen[q] = ('-', str(e))
            v, why = seen[q]
            kind = 'unread' if v == '-' else 'no verdict asked' if len(w) != 1 else 'agrees' if v == w else 'DIFFERS'
            n[kind + (', read back' if lb else '')] += 1
            if kind == 'DIFFERS' or (lb and kind != 'agrees'):
                print(f'{kind}\t{name}\ttest {w or "-"} judge {v} ({why})\t{q or com[-300:]}')
        print(dict(n))
        sys.exit(1 if any(k.startswith('DIFFERS') for k in n) else 0)
