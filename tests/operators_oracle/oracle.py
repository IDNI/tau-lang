#!/usr/bin/env python3
"""Decides sentences with operators between Boolean algebras from their meaning.

    oracle.py "valid all h:hemi<bv[2],sbf> all x (h(x) <= h(1))"

It shares no code with Tau. What it rests on:
  bv[N]     N atoms; its elements are tried one by one, and an operator on it is tried through its values at the
            atoms, since every element is the union of the atoms below it (docs/design/operators.md).
  sbf       atomless. A tuple of elements is known, for every formula, by which cells of its Venn diagram are not
            empty; a new element leaves each cell in, out, or splits it.
  an operator on sbf   exists with given values at finitely many arguments when it exists on the algebra that they
            generate, which is finite. There a point c of the values sees a set R of cells of the arguments:
            hemi: c is in h(t) iff t meets R;  hom: R is one cell;  xhemi: c is in h(t) iff t has an odd number
            of the cells in R. Each c has its own R, so c by c some R is looked for.
            h(x) >= x for all x: c is in R; h(x) >= g(x) for all x: the R of h holds the R of g.
  bf<B>[k->1]  the tables of 2^k elements of B, one for each point of 0 and 1 (the first argument is the lowest bit), with
            f(a1, .., ak) the union over the points p of f(p) and the product of a_i or a_i' as p has 1 or 0 there.
            sbf[k] are the tables of 0 and 1. An operator from tables is one on the algebra of all the 2^k places at
            once, and one into tables is one for each place.
  gh        s(f) at p is f(g1(p), .., gk(p));  lh: h(f) at p is the union over the points a of K(a, p) & f(a).

An operator on sbf with a quantifier of the other kind in its scope raises Unsupported: such sentences are
undecidable in general. A specification G(..) is read as "for each input an output", so it may read i[t], o[t] only.
"""
import itertools, re, sys


class Unsupported(Exception):
    pass


# --- reading ----------------------------------------------------------------------------------------------------
SORT = r'(?:sbf\[\d+\]|sbf|bv\[\d+\]|bf<(?:sbf|bv\[\d+\])>\[\d+->1\])'
TOKEN = re.compile(rf"""\s*(\{{[^}}]*\}}:(?:lh<{SORT},{SORT}>|{SORT}) | <:[A-Za-z]\w*> | <-> | -> | && | \|\| | != | <= | >= | :=
    | :(?:hemi|hom|xhemi|gh|lh)(?:<{SORT},{SORT}>)? | :{SORT} | [A-Za-z]\w* | \[t\] | \d+ | [()!=<>&|^',.] )""", re.X)


def sort_of(text):
    """'sbf', N for bv[N], ('fn', k, base) for bf<base>[k->1], with the base 'bits' for sbf[k]."""
    if text == 'sbf': return 'sbf'
    if text.startswith('sbf['): return ('fn', int(text[4:-1]), 'bits')
    if text.startswith('bf<'):
        base, k = re.fullmatch(r'bf<(.*)>\[(\d+)->1\]', text).groups()
        return ('fn', int(k), sort_of(base))
    return int(text[3:-1])


def is_function(s): return isinstance(s, tuple) and s[0] == 'fn'
def is_operator(s): return isinstance(s, tuple) and s[0] != 'fn'


class Reader:
    """Formulas: ('eq0', t) ('=', s, t) ('<=' ..) ('<' ..) ('not', f) ('and', f, g) ('or', f, g) ('ex', v, sort, f)
    ('all', ..) ('T',) ('F',). Terms: 0, 1, ('v', name) ('c', sort, value) ("'", t) ('&', s, t) ('|' ..) ('^' ..)
    ('app', h, t) ('step', pairs, t) ('call', f, args) of a function, ('gh', gs, t) ('lh', K, D, C, t), and ('k', t) for a
    constant with letters x1, x2, .., which may stand for a function. An operator has the sort (kind, domain, range)."""

    def __init__(self, text, defs):
        self.k, i = [], 0
        text = text.strip()
        while i < len(text):
            m = TOKEN.match(text, i)
            if not m: raise SyntaxError(text[i:i + 30])
            self.k.append(m.group(1)); i = m.end()
        self.i, self.defs, self.n = 0, defs, 0
        self.scope = []                 # (written name, name, sort)
        self.sorts, self.letters = {}, set()
        self.constants, self.streams = {}, {}

    def at(self, n=0): return self.k[self.i + n] if self.i + n < len(self.k) else ''

    def take(self, want=None):
        t = self.at()
        if want and t != want: raise SyntaxError(f'{want} expected: {self.k[self.i:self.i + 8]}')
        self.i += 1
        return t

    def chain(self, signs, part, make):
        f = part()
        while self.at() in signs: s = self.take(); f = make(s, f, part())
        return f

    def formula(self):
        def implies():
            f = disj()
            if self.at() == '->': self.take(); return ('or', ('not', f), implies())
            return f
        conj = lambda: self.chain(('&&',), self.unit, lambda s, f, g: ('and', f, g))
        disj = lambda: self.chain(('||',), conj, lambda s, f, g: ('or', f, g))
        return self.chain(('<->',), implies, lambda s, f, g:
                          ('or', ('and', f, g), ('and', ('not', f), ('not', g))))

    def unit(self):
        t = self.at()
        if t == '!': self.take(); return ('not', self.unit())
        if t in ('T', 'F') and self.at(1) != '(': self.take(); return (t,)
        if t in ('ex', 'all'): return self.quantifier()
        if t == '(' and self.holds_formula():
            self.take(); f = self.formula(); self.take(')')
            return f
        a = self.term(); r = self.take(); b = self.term()
        return {'=': ('=', a, b), '!=': ('not', ('=', a, b)), '<=': ('<=', a, b), '>=': ('<=', b, a),
                '<': ('<', a, b), '>': ('<', b, a)}[r]

    def quantifier(self):
        q, names = self.take(), []
        while True:
            name, s = self.take(), None
            if self.at().startswith(':'): s = self.sort(self.take()[1:])
            self.n += 1
            v = f'{name}#{self.n}'
            names.append(v); self.scope.append((name, v)); self.sorts[v] = s
            if self.at() != ',': break
            self.take()
        f = self.unit()
        del self.scope[-len(names):]
        for v in reversed(names): f = (q, v, f)
        return f

    def sort(self, s):
        m = re.fullmatch(rf'(hemi|hom|xhemi|gh|lh)(?:<({SORT}),({SORT})>)?', s)
        if not m: return sort_of(s)
        return (m.group(1), m.group(2) and sort_of(m.group(2)), m.group(3) and sort_of(m.group(3)))

    def holds_formula(self):
        d, step = 0, None                              # the depth at which the pairs of a hemi(..) stand
        if self.tuple_ends(): return False
        for before, t in zip(self.k[self.i - 1:] if self.i else [''] + self.k, self.k[self.i:]):
            d += (t == '(') - (t == ')')
            if d == 0: return False
            if step is None and t == '(' and before == 'hemi': step = d
            if step is not None and d < step: step = None
            if step is None and t in ('=', '!=', '<=', '>=', '<', '>', '&&', '||', '->', '<->', 'ex', 'all'): return True

    def tuple_ends(self):
        """After the parenthesis that opens here, where the tuple (g1, .., gk):gh ends, or 0."""
        d = 0
        for j in range(self.i, len(self.k)):
            d += (self.k[j] == '(') - (self.k[j] == ')')
            if d == 0: return j if self.k[j] == ')' and self.k[j + 1:j + 2] == [':gh'] else 0
        return 0

    def term(self):
        both = lambda s, a, b: (s, a, b)
        return self.chain(('|',), lambda: self.chain(('^',), lambda: self.chain(('&',), self.factor, both), both), both)

    def factor(self):
        t = self.take()
        if t == '(':
            self.i -= 1; tuple_ends = self.tuple_ends(); self.i += 1
            if tuple_ends:
                gs = self.arguments(); self.take(':gh')
                x = ('gh', gs, self.argument())
                if all(y[0] == 'k' for y in (*gs, x[2]) if isinstance(y, tuple)) and isinstance(x[2], tuple):
                    x = ('k', put_letters(x[2][1], [y[1] if isinstance(y, tuple) else y for y in gs]))
            else: x = self.term(); self.take(')')
        elif ':lh<' in t:
            text, D, C = re.fullmatch(rf'(.*):lh<({SORT}),({SORT})>', t).groups()
            x = ('lh', self.constant(text + ':sbf'), sort_of(D), sort_of(C), self.argument())
        elif t in ('0', '1'): x = int(t)
        elif t[0] == '{': x = self.constant(t)
        elif t == 'hemi' and self.at() == '(':
            x = ('step', self.pairs(), self.argument())
        elif t in self.defs:
            param, body = self.defs[t]
            arg = self.argument()
            r = Reader(body, {k: d for k, d in self.defs.items() if k != t})
            r.scope = [(param, 'param')]
            x = put(r.term(), 'param', arg); self.letters |= r.letters
        else:
            v = self.name(t)
            if self.at() == '(' and is_function(self.sorts.get(v)): self.take(); x = ('call', v, self.arguments())
            elif self.at() == '(': x = ('app', v, self.argument())
            else: x = ('v', v)
        while self.at() == "'": self.take(); x = ("'", x)
        return x

    def name(self, t):
        for written, v in reversed(self.scope):
            if written == t: v = v; break
        else:
            v = t
            (self.streams if self.at() == '[t]' else self.constants).setdefault(t)
            if self.at() == '[t]': self.take()
            elif not t.startswith('<:'): raise SyntaxError('free variable ' + t)
        if self.at().startswith(':') and self.at() != ':=': self.sorts[v] = self.sort(self.take()[1:])
        return v

    def argument(self): self.take('('); x = self.term(); self.take(')'); return x

    def arguments(self):
        out = [self.term()]
        while self.take() == ',': out.append(self.term())
        return tuple(out)

    def pairs(self):
        self.take('('); out = []
        while True:
            p = self.term(); self.take('->'); out.append((p, self.term()))
            if self.take() == ')': return out

    def constant(self, t):
        text, s = re.fullmatch(r'\{\s*(.*?)\s*\}:(.*)', t).groups()
        if s != 'sbf': return ('c', sort_of(s), int(text[2:], 2) if text.startswith('#b') else int(text))
        r = Reader(' & '.join(text.split()) if re.fullmatch(r"[a-z\d' ]*", text) else text, {})
        for l in set(re.findall(r'[a-z]\w*', text)): r.scope.append((l, 'letter ' + l)); self.letters.add('letter ' + l)
        x = r.term()
        return ('k', x) if re.search(r'\bx\d+\b', text) else x


def put(t, v, x):
    """The term t with x for the variable v."""
    if t == ('v', v): return x
    if isinstance(t, (tuple, list)): return type(t)(put(c, v, x) for c in t)
    return t


def put_letters(t, xs):
    """The term t with xs for its letters x1, x2, .., all at once."""
    if isinstance(t, tuple) and t[0] == 'v':
        m = re.fullmatch(r'letter x(\d+)', t[1])
        return xs[int(m.group(1)) - 1] if m and int(m.group(1)) <= len(xs) else t
    return tuple(put_letters(c, xs) for c in t) if isinstance(t, tuple) else t


def last_letter(t):
    return max([int(x[1][8:]) for x in walk(t) if x[0] == 'v' and re.fullmatch(r'letter x\d+', x[1])], default=0)


# --- sorts --------------------------------------------------------------------------------------------------------
def infer(f, sorts):
    """Sorts of the variables and of both sides of atoms, by what stands together; sbf where nothing says it."""
    link = {}
    def find(x):
        while link.setdefault(x, x) != x: x = link[x]
        return x
    known = {}
    def same(a, b):
        a, b = find(a), find(b)
        if a == b: return
        if a in known and b in known and known[a] != known[b]: raise TypeError('two algebras in one term')
        link[a] = b
        if a in known: known[b] = known.pop(a)
    def says(x, s):
        x = find(x)
        if known.setdefault(x, s) != s: raise TypeError('two algebras in one term')
    fresh = itertools.count()
    def term(t):
        x = ('t', next(fresh))
        if t in (0, 1): pass
        elif t[0] == 'v': same(x, t[1])
        elif t[0] == 'c': says(x, t[1])
        elif t[0] == 'app': same((t[1], 'domain'), term(t[2])); same(x, (t[1], 'range'))
        elif t[0] == 'k': pass
        elif t[0] == 'call':
            _, k, base = sorts[t[1]]
            if len(t[2]) != k: raise TypeError('the number of arguments')
            args = [term(a) for a in t[2]]
            inner = [known.get(find(a)) for a in args]
            for s in inner:
                if is_function(s): says(x, s); break
            else: says(x, 'sbf' if base == 'bits' else base)
            for a in args: same(x, a)
        elif t[0] == 'gh':
            a, gs = term(t[2]), [term(g) for g in t[1]]
            s = known.get(find(a))
            if not is_function(s) or s[1] != len(gs): raise Unsupported('a tuple applied to a function of other arity')
            m = max(known[find(y)][1] if is_function(known.get(find(y))) else last_letter(g) for y, g in zip(gs, t[1]))
            says(x, ('fn', m, s[2]))
            for y in gs: same(x, y)
        elif t[0] == 'lh': says(term(t[4]), t[2]); says(x, t[3])
        elif t[0] == 'step':
            a = term(t[2])
            for p, y in t[1]: same(a, term(p)); same(x, term(y))
        else:
            for c in t[1:]: same(x, term(c))
        at[id(t)] = x; keep.append(t)
        return x
    at, keep = {}, []
    atoms = {}
    def formula(f):
        if f[0] in ('=', '<=', '<'):
            x = term(f[1]); same(x, term(f[2])); atoms[id(f)] = x
        elif f[0] in ('ex', 'all'): formula(f[2])
        else:
            for c in f[1:]: formula(c)
    for v, s in sorts.items():
        if is_operator(s):
            for part, a in (('domain', s[1]), ('range', s[2])):
                if a: says((v, part), a)
        elif s: says(v, s)
    formula(f)
    sort = lambda x: known.get(find(x), 'sbf')
    out = {}
    applied = {t[1] for t in keep if isinstance(t, tuple) and t[0] == 'app'}
    for v in applied:
        for part in ('domain', 'range'):
            if find((v, part)) not in known: raise TypeError('an algebra of ' + v + ' is not known')
    for v, s in sorts.items():
        out[v] = (s[0], sort((v, 'domain')), sort((v, 'range'))) if is_operator(s) else sort(v)
    def mark(f):                       # atoms carry their sort
        if f[0] in ('=', '<=', '<'): return (f[0], full(f[1]), full(f[2]), sort(atoms[id(f)]))
        if f[0] in ('ex', 'all'): return (f[0], f[1], mark(f[2]))
        return (f[0], *map(mark, f[1:]))
    def full(t):                       # and so does the test of a step
        if t in (0, 1) or t[0] in 'vc': return t
        if t[0] == 'app': return ('app', t[1], full(t[2]))
        if t[0] == 'k': return t
        if t[0] == 'call': return ('call', t[1], tuple(map(full, t[2])))
        if t[0] == 'gh': return ('gh', tuple(map(full, t[1])), full(t[2]), sort(at[id(t[2])]))
        if t[0] == 'lh': return ('lh', t[1], t[2], t[3], full(t[4]))
        if t[0] == 'step':
            s = sort(at[id(t[2])]); a, u = full(t[2]), 0
            if is_function(s): raise Unsupported('blocks that are functions')
            for p, y in t[1]: u = ('|', u, ('if', ('=', ('&', full(p), a), 0, s), full(y)))
            return u
        return (t[0], *map(full, t[1:]))
    return mark(f), out


# --- functions as tables ----------------------------------------------------------------------------------------------
def points(s): return list(itertools.product((0, 1), repeat=s[1])) if is_function(s) else [()]
def base_of(s): return s if not is_function(s) else 1 if s[2] == 'bits' else s[2]


class Tables:
    """A sentence with functions as one about the elements in their tables. The place p of f is the name f/p."""

    def __init__(self, sorts):
        self.old, self.sorts = sorts, {}
        for v, s in sorts.items():
            if is_function(s):
                for p in points(s): self.sorts[self.name(v, p)] = base_of(s)
            elif is_operator(s) and s[0] == 'gh':
                for i in range(s[1][1]):
                    for p in points(s[2]): self.sorts[self.name(f'{v}/{i}', p)] = base_of(s[2])
            elif is_operator(s) and s[0] == 'lh':
                for a in points(s[1]):
                    for p in points(s[2]): self.sorts[self.name(v, a + p)] = base_of(s[2])
            elif is_operator(s) and (is_function(s[1]) or is_function(s[2])):
                domain = ('places', len(points(s[1])), base_of(s[1]))
                for p in points(s[2]): self.sorts[self.name(v, p)] = (s[0], domain, base_of(s[2]))
            else: self.sorts[v] = s

    @staticmethod
    def name(v, p): return f"{v}/{''.join(map(str, p))}"

    def names(self, v):
        return [v] if v in self.sorts else [w for w in self.sorts if w.startswith(v + '/')]

    def formula(self, f):
        if f[0] in ('ex', 'all'):
            g = self.formula(f[2])
            for v in reversed(self.names(f[1])): g = (f[0], v, g)
            return g
        if f[0] in ('=', '<=', '<'):
            s = f[3]
            if not is_function(s): return (f[0], self.at(f[1], s, ()), self.at(f[2], s, ()), s)
            if f[0] == '<' or (f[0] == '<=' and base_of(s) not in ('sbf', 1)): raise Unsupported('an order of functions')
            out = None
            for p in points(s):
                g = (f[0], self.at(f[1], s, p), self.at(f[2], s, p), base_of(s))
                out = ('and', out, g) if out else g
            return out
        return (f[0], *map(self.formula, f[1:]))

    def at(self, t, s, p):
        """The term t of the sort s at the place p, () for an element."""
        if t in (0, 1): return t
        k = t[0]
        if k == 'v': return ('v', self.name(t[1], p)) if is_function(s) else t
        if k == 'c':
            if is_function(s): raise TypeError('an element for a function')
            return t
        if k == 'k':
            y = put_letters(t[1], p) if is_function(s) else t[1]
            return zero_or_one(y) if is_function(s) and base_of(s) == 1 else y
        if k == 'if': return ('if', self.formula(t[1]), self.at(t[2], s, p))
        if k == 'call':
            f = self.old[t[1]]
            args = [self.at(a, s, p) for a in t[2]]
            bits = f[2] == 'bits' and base_of(s) == 'sbf'      # an element of sbf from places that are 0 or 1
            return union(self.minterm(self.place(t[1], q, bits), args, q) for q in points(f))
        if k == 'gh':
            gs = [self.at(g, s, p) for g in t[1]]
            return union(self.minterm(self.at(t[2], t[3], q), gs, q) for q in points(t[3]))
        if k == 'lh':
            return union(('&', zero_or_one(put_letters(t[1][1], a + p)), self.at(t[4], t[2], a)) for a in points(t[2]))
        if k == 'app':
            kind, D, C = self.old[t[1]]
            if kind == 'gh':
                gs = [('v', self.name(f'{t[1]}/{i}', p)) for i in range(D[1])]
                return union(self.minterm(self.at(t[2], D, q), gs, q) for q in points(D))
            if kind == 'lh':
                return union(('&', ('v', self.name(t[1], a + p)), self.at(t[2], D, a)) for a in points(D))
            if t[1] in self.sorts: return ('app', t[1], self.at(t[2], D, ()))
            return ('app', self.name(t[1], p), ('places', *(self.at(t[2], D, a) for a in points(D))))
        return (k, *(self.at(c, s, p) for c in t[1:]))

    def place(self, f, q, bits):
        v = ('v', self.name(f, q))
        return ('if', ('=', v, 0, 1), 1) if bits else v

    @staticmethod
    def minterm(value, args, q):
        for a, b in zip(args, q): value = ('&', value, a if b else ("'", a))
        return value


def union(ts):
    out = 0
    for t in ts: out = ('|', out, t)
    return out


def zero_or_one(t):
    if t in (0, 1): return t
    if t[0] == "'": return 1 - zero_or_one(t[1])
    if t[0] == 'v': raise TypeError('a letter that is no argument')
    a, b = zero_or_one(t[1]), zero_or_one(t[2])
    return a & b if t[0] == '&' else a | b if t[0] == '|' else a ^ b


# --- deciding -----------------------------------------------------------------------------------------------------
def nnf(f, no=False):
    k = f[0]
    if k == 'not': return nnf(f[1], not no)
    if k in 'TF': return ('F' if (k == 'T') == no else 'T',)
    if k in ('and', 'or'): return ({'and': 'or', 'or': 'and'}[k] if no else k, nnf(f[1], no), nnf(f[2], no))
    if k in ('ex', 'all'): return ({'ex': 'all', 'all': 'ex'}[k] if no else k, f[1], nnf(f[2], no))
    return ('not', f) if no else f


def walk(x):
    if isinstance(x, (tuple, list)):
        yield x
        for c in x: yield from walk(c)


def uses(f, v): return any(x[:2] in (('v', v), ('app', v)) for x in walk(f) if len(x) > 1)


def atoms_of(domain):
    """The number of atoms of the algebra an operator is on, or None."""
    if isinstance(domain, tuple): return None if domain[2] == 'sbf' else domain[1] * domain[2]
    return None if domain == 'sbf' else domain


def places(t): return t[1:] if isinstance(t, tuple) and t[0] == 'places' else (t,)


def axiom(f):
    """(g, h) when f says that g(x) <= h(x) for all x, (None, h) when it says x <= h(x); else None."""
    if f[0] != 'all' or f[2][0] not in ('=', '<=') or f[2][3] != 'sbf': return None
    x, (k, a, b, _) = ('v', f[1]), f[2]
    if k == '=':
        if b != 0 or not isinstance(a, tuple) or a[0] != '&': return None
        a, b = a[1:] if isinstance(a[2], tuple) and a[2][0] == "'" else a[:0:-1]
        if not isinstance(b, tuple) or b[0] != "'": return None
        b = b[1]
    of = lambda t: t[1] if isinstance(t, tuple) and t[0] == 'app' and t[2] == x else None
    return (of(a), of(b)) if of(b) and (a == x or of(a)) else None


class Decider:
    def __init__(self, sorts): self.sorts, self.fresh, self.memo = sorts, itertools.count(), {}

    # A state: the values of the names over bv[N], a dict; the names over sbf; the cells that are not empty, each a
    # tuple of 0 and 1, one for each such name.
    def holds(self, f, env, names, cells):
        k = f[0]
        if k in 'TF': return k == 'T'
        if k == 'and': return self.holds(f[1], env, names, cells) and self.holds(f[2], env, names, cells)
        if k == 'or': return self.holds(f[1], env, names, cells) or self.holds(f[2], env, names, cells)
        if k == 'all': return not self.holds(nnf(f, True), env, names, cells)
        if k == 'ex': return self.exists(f, env, names, cells)
        if k == 'not': return not self.holds(f[1], env, names, cells)
        if k == 'values': return self.has_values(f[1], f[2], env, names, cells)
        return self.atom(f, env, names, cells)

    def has_values(self, h, values, env, names, cells):
        """Is there an operator h on sbf with these values, a tuple of (argument, name of the value)?"""
        kind, _, r = self.sorts[h]
        seen = {tuple(self.point(a, d, env, names, cells, None) for a, _ in values) for d in cells}
        if r == 'sbf': points = [[c[names.index(v)] for _, v in values] for c in cells]
        else: points = [[env[v] >> i & 1 for _, v in values] for i in range(r)]
        return all(column(kind, seen, p) for p in points)

    def atom(self, f, env, names, cells, truth=None):
        k, a, b, s = f
        if s != 'sbf':
            x, y = (self.number(t, s, env, names, cells, truth) for t in (a, b))
            return x == y if k == '=' else x <= y if k == '<=' else x < y
        va, vb = ([self.point(t, c, env, names, cells, truth) for c in cells] for t in (a, b))
        below = all(x <= y for x, y in zip(va, vb))
        return va == vb if k == '=' else below and (k == '<=' or va != vb)

    def is_zero(self, test, env, names, cells, truth):
        if truth is not None and test[3] == 'sbf': return truth[test]
        return self.atom(test, env, names, cells, truth)

    def number(self, t, n, env, names, cells, truth):
        """The value of a term over bv[n], as a set of atoms."""
        go = lambda x: self.number(x, n, env, names, cells, truth)
        if t in (0, 1): return t * (2 ** n - 1)
        if t[0] == 'v': return env[t[1]]
        if t[0] == 'c': return t[2]
        if t[0] == "'": return 2 ** n - 1 - go(t[1])
        if t[0] == 'if': return 0 if self.is_zero(t[1], env, names, cells, truth) else go(t[2])
        if t[0] == 'app': return self.columns(t, env, names, cells, truth, go, lambda x, y: x | y, lambda x, y: x ^ y)
        a, b = go(t[1]), go(t[2])
        return a & b if t[0] == '&' else a | b if t[0] == '|' else a ^ b

    def point(self, t, cell, env, names, cells, truth):
        """Is the cell in the value of a term over sbf?"""
        go = lambda x: self.point(x, cell, env, names, cells, truth)
        if t in (0, 1): return t
        if t[0] == 'v': return cell[names.index(t[1])]
        if t[0] == "'": return 1 - go(t[1])
        if t[0] == 'if': return 0 if self.is_zero(t[1], env, names, cells, truth) else go(t[2])
        if t[0] == 'app': return self.columns(t, env, names, cells, truth, go, lambda x, y: x | y, lambda x, y: x ^ y)
        a, b = go(t[1]), go(t[2])
        return a & b if t[0] == '&' else a | b if t[0] == '|' else a ^ b

    def columns(self, t, env, names, cells, truth, go, union, ring_sum):
        """An operator on bv[N] at t: from its values h.0 .. h.N-1 at the atoms."""
        kind, n, _ = self.sorts[t[1]]
        if atoms_of(n) is None: raise Unsupported('a quantifier of the other kind')
        parts = places(t[2]); width = atoms_of(n) // len(parts)
        x = sum(self.number(a, width, env, names, cells, truth) << i * width for i, a in enumerate(parts))
        out = 0
        for i in range(atoms_of(n)):
            if x >> i & 1: out = (ring_sum if kind == 'xhemi' else union)(out, go(('v', f'{t[1]}.{i}')))
        return out

    def exists(self, f, env, names, cells):
        _, v, body = f
        s = self.sorts[v]
        if isinstance(s, tuple) and atoms_of(s[1]) is not None:
            kind, n, r = s[0], atoms_of(s[1]), s[2]    # its values at the atoms
            cs = [f'{v}.{i}' for i in range(n)]
            for c in cs: self.sorts[c] = r
            if kind == 'hom':
                u = 0
                for i, c in enumerate(cs):
                    for d in cs[:i]: body = ('and', ('=', ('&', ('v', c), ('v', d)), 0, r), body)
                    u = ('|', u, ('v', c))
                body = ('and', ('=', u, 1, r), body)
            for c in reversed(cs): body = ('ex', c, body)
            return self.holds(body, env, names, cells)
        if s != 'sbf' and not isinstance(s, tuple):
            return any(self.holds(body, {**env, v: x}, names, cells) for x in range(2 ** s))
        try: return self.block(f, env, names, cells)
        except Unsupported:
            if isinstance(s, tuple): raise
        key = (f, tuple(sorted(env.items())), names, cells)
        if key not in self.memo:
            self.memo[key] = any(self.holds(body, env, names + (v,), new) for new in split(cells))
        return self.memo[key]

    def block(self, f, env, names, cells):
        """ex x .. ex h .. of a formula without other quantifiers: which cells there may be, for each choice of the
        atoms that hold."""
        xs, hs, bits = [], [], []
        def pull(f):
            if f[0] == 'ex':
                s = self.sorts[f[1]]
                if isinstance(s, tuple):
                    if atoms_of(s[1]) is not None:
                        cs = [f'{f[1]}.{i}' for i in range(atoms_of(s[1]))]
                        g = f[2]
                        for c in cs: self.sorts[c] = s[2]
                        if s[0] == 'hom':
                            u = 0
                            for i, c in enumerate(cs):
                                for d in cs[:i]: g = ('and', ('=', ('&', ('v', c), ('v', d)), 0, s[2]), g)
                                u = ('|', u, ('v', c))
                            g = ('and', ('=', u, 1, s[2]), g)
                        (xs if s[2] == 'sbf' else bits).extend(cs)
                        return pull(g)
                    hs.append(f[1])
                else: (xs if s == 'sbf' else bits).append(f[1])
                return pull(f[2])
            if f[0] == 'all':
                # it stands without a negation, so that nothing has to be shown when it is not used
                a = axiom(f)
                if a and all(h is None or (h in hs and self.sorts[h] == ('hemi', 'sbf', 'sbf')) for h in a):
                    return ('below', *a)
                raise Unsupported('a quantifier of the other kind')
            if f[0] in ('and', 'or'): return (f[0], pull(f[1]), pull(f[2]))
            return f
        g = pull(f)
        values = {}                                    # (h, argument) -> the name of the value
        def named(x):
            if isinstance(x, list): return [named(c) for c in x]
            if not isinstance(x, tuple): return x
            x = tuple(named(c) for c in x)
            if x and x[0] == 'app' and x[1] in hs:
                if x[1:] not in values:
                    v = f'value {next(self.fresh)}'
                    self.sorts[v] = self.sorts[x[1]][2]
                    (xs if self.sorts[v] == 'sbf' else bits).append(v); values[x[1:]] = v
                return ('v', values[x[1:]])
            return x
        g = named(g)
        if any(x[0] == 'app' and atoms_of(self.sorts[x[1]][1]) is None for x in walk(g) if x): raise Unsupported('an outer operator')
        given = [(h, a, v) for (h, a), v in values.items()]
        tests = []                                     # the atoms over sbf, those in terms first
        for x in walk((g, [a for _, a, _ in given])):
            if x and x[0] in ('=', '<=', '<') and len(x) == 4 and x[3] == 'sbf' and x not in tests: tests.append(x)
            if x and x[0] == 'below' and x not in tests: tests.append(x)
        if len(xs) + len(names) > 9 or len(tests) > 12: raise Unsupported('too large')
        all_names = names + tuple(xs)
        every = [c + d for c in cells for d in itertools.product((0, 1), repeat=len(xs))]
        for numbers in itertools.product(*(range(2 ** self.sorts[b]) for b in bits)):
            e = {**env, **dict(zip(bits, numbers))}
            for holds in itertools.product((True, False), repeat=len(tests)):
                truth = dict(zip(tests, holds))
                if self.formula_with(g, e, all_names, truth) and self.room(cells, len(names), every, e, all_names, truth, given):
                    return True
        return False

    def formula_with(self, f, env, names, truth):
        if f[0] in 'TF': return f[0] == 'T'
        if f[0] == 'and': return self.formula_with(f[1], env, names, truth) and self.formula_with(f[2], env, names, truth)
        if f[0] == 'or': return self.formula_with(f[1], env, names, truth) or self.formula_with(f[2], env, names, truth)
        if f[0] == 'not': return not self.formula_with(f[1], env, names, truth)
        return truth[f] if f in truth else self.atom(f, env, names, (), truth)

    def room(self, outer, n, every, env, names, truth, given):
        """The most cells with these atoms true: every outer cell must keep one, every false atom needs one."""
        at = lambda t, c: self.point(t, c, env, names, (), truth)
        below = [x[1:] for x, holds in truth.items() if x[0] == 'below' and holds]
        atoms = {x: holds for x, holds in truth.items() if x[0] != 'below'}
        def allowed(c):
            for (k, a, b, _), holds in atoms.items():
                x, y = at(a, c), at(b, c)
                if holds and (x > y or (k == '=' and x != y)): return False
            return True
        cells = [c for c in every if allowed(c)]
        seen = {d: [[at(x, d) for x in places(a)] for _, a, _ in given] for d in cells}
        rows = lambda h: [i for i, g in enumerate(given) if g[0] == h]
        # the points of the domain, by the arguments of h that hold them: a cell in each place
        sees = lambda h, d: set(zip(*(seen[d][i] for i in rows(h))))
        atomless = {g[0] for g in given if self.sorts[g[2]] == 'sbf'}
        while True:
            patterns = {h: set().union(*(sees(h, d) for d in cells)) for h in atomless}
            value = lambda c, v: c[names.index(v)]
            keep = [c for c in cells if all(column(self.sorts[h][0], patterns[h],
                    [value(c, given[i][2]) for i in rows(h)]) for h in atomless)
                    and (not below or self.ordered(c, cells, seen, given, rows, below, names))]
            if len(keep) == len(cells): break
            cells = keep
        if {c[:n] for c in cells} != set(outer): return False
        for h in {g[0] for g in given if self.sorts[g[2]] != 'sbf'}:
            ii = [i for i, g in enumerate(given) if g[0] == h]
            patterns = set().union(*(sees(h, d) for d in cells))
            for p in range(self.sorts[h][2]):
                if not column(self.sorts[h][0], patterns, [env[given[i][2]] >> p & 1 for i in ii]): return False
        for (k, a, b, _), holds in atoms.items():
            diff = any(at(a, c) != at(b, c) for c in cells)
            if k == '=' and not holds and not diff: return False
            if k == '<=' and not holds and not any(at(a, c) > at(b, c) for c in cells): return False
            if k == '<':
                over = any(at(a, c) > at(b, c) for c in cells)
                if holds and not diff: return False
                # a < b fails when a is not below b, or is b: the second is the choice of cells where they agree
                if not holds and not over: raise Unsupported('a negated <')
        return bool(cells)


    def ordered(self, c, cells, seen, given, rows, below, names):
        """Are there hemis with the values at the point c and with the inclusions `below`? The largest sets R of cells
        that the values allow, cut down to the inclusions, serve when any do."""
        hs = {h for pair in below for h in pair if h}
        R = {h: {d for d in cells if all(c[names.index(given[i][2])] or not seen[d][i][0] for i in rows(h))} for h in hs}
        for _ in hs:
            for g, h in below:
                if g: R[g] &= R[h]
        return all(c in R[h] for g, h in below if g is None) and all(
            any(seen[d][i][0] for d in R[h]) for h in hs for i in rows(h) if c[names.index(given[i][2])])


def split(cells):
    cells = sorted(cells)
    for how in itertools.product(((0,), (1,), (0, 1)), repeat=len(cells)):
        yield frozenset(c + (b,) for c, h in zip(cells, how) for b in h)


def column(kind, cells, want):
    """Is there a set R of cells, each given by the arguments that hold it, such that a point which sees R is in the
    values `want` and in no others?"""
    n = len(want)
    if kind == 'hom': return tuple(want) in cells
    if kind == 'hemi':
        inside = [d for d in cells if all(want[i] or not d[i] for i in range(n))]
        return all(any(d[i] for d in inside) for i in range(n) if want[i])
    span, target = [], sum(b << i for i, b in enumerate(want))     # odd meetings: a sum of rows over GF(2)
    for d in cells:
        x = sum(b << i for i, b in enumerate(d))
        for b in span: x = min(x, x ^ b)
        if x: span.append(x); span.sort(reverse=True)
    for b in span: target = min(target, target ^ b)
    return target == 0


def by_values(f, ops, sorts):
    """The constant operators `ops` on sbf by their values at arguments without variables: f of new constants that are
    the values of some operator."""
    values, inner = {h: {} for h in ops}, {x[1] for x in walk(f) if x and x[0] in ('ex', 'all') and x[1] not in ops
                                           and not x[1].startswith('<:')}
    if not ops: raise Unsupported('a quantifier of the other kind')
    def named(x):
        if not isinstance(x, tuple): return x
        if x[0] == 'ex' and x[1] in ops: return named(x[2])
        x = tuple(named(c) for c in x)
        if x and x[0] == 'app' and x[1] in values:
            if any(uses(x[2], v) for v in inner): raise Unsupported('a variable in the argument of a constant operator')
            v = values[x[1]].setdefault(x[2], f'value {x[1]} {len(values[x[1]])}')
            sorts[v] = sorts[x[1]][2]
            return ('v', v)
        return x
    f = named(f)
    front = []                                         # the constants that are elements stay outside
    while f[0] == 'ex' and f[1].startswith('<:'): front.append(f[1]); f = f[2]
    for h in ops: f = ('and', ('values', h, tuple(values[h].items())), f)
    for h in ops:
        for v in values[h].values(): f = ('ex', v, f)
    for v in reversed(front): f = ('ex', v, f)
    return f


# --- commands ------------------------------------------------------------------------------------------------------
def decide(command):
    """T or F for `sat F`, `valid F`, `realizable G(F) && G(F')`, after definitions `J(x) := t.`"""
    *defs, last = [x for x in re.split(r'\.\s+', command.strip())]
    known = {}
    for d in defs:
        name, param, body = re.fullmatch(r'(\w+)\((\w+)(?::[^)]*)?\)\s*:=\s*(.*)', d.strip()).groups()
        known[name] = (param, body)
    cmd, text = last.strip().split(' ', 1)
    temporal = text.lstrip().startswith(('G', 'always'))
    text = re.sub(r'\b(always|G)\s*(?=\()', '', text)
    if re.search(r'\bF\s*\(|\bsometimes\b|\[t[-+]|\[\d+\]', re.sub(r'(bv|sbf)\[', '', text)): raise Unsupported('time')
    r = Reader(text, known)
    f = r.formula()
    if r.i != len(r.k): raise SyntaxError(f'rest: {r.k[r.i:]}')
    if r.streams and not temporal: raise Unsupported('a stream outside G')
    for s in (r.constants, r.streams):
        for v in s: r.sorts.setdefault(v, None)
    letters = tuple(sorted(r.letters))
    r.sorts.update({l: 'sbf' for l in letters})
    f, sorts = infer(f, r.sorts)
    if any(is_operator(sorts[v]) and any(map(is_function, sorts[v][1:])) for v in r.constants):
        raise Unsupported('a constant operator on functions')
    tables = Tables(sorts)
    f, sorts = tables.formula(f), tables.sorts
    ops = [v for v in r.constants if isinstance(sorts[v], tuple)]
    outer, inner = [v for v in r.constants if v not in ops], []
    if cmd == 'valid': f = nnf(f, True)
    if r.streams:
        inputs = [v for v in r.streams if v[0] == 'i']
        if cmd == 'valid': raise Unsupported('valid of a specification')
        if any(sorts[h][1] == 'sbf' for h in ops) and any(x[0] == 'app' and x[1] in ops and any(uses(x, s) for s in r.streams)
                                                          for x in walk(f)): raise Unsupported('a constant operator on a stream')
        for v in r.streams:
            if v not in inputs: f = ('ex', v, f)
        for v in inputs: f = ('all', v, f)
    for v in ops + outer: f = ('ex', v, f)
    start = {}, letters, frozenset(itertools.product((0, 1), repeat=len(letters)))
    try: ans = Decider(sorts).holds(nnf(f), *start)
    except Unsupported:
        f = by_values(f, [h for h in ops if sorts[h][1] == 'sbf'], sorts)
        ans = Decider(sorts).holds(nnf(f), *start)
    return 'T' if ans != (cmd == 'valid') else 'F'


if __name__ == '__main__': print(decide(' '.join(sys.argv[1:])))
