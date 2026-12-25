"""Reference evaluator for closed sentences with quantifiers over Boolean functions.

It is the oracle of the independent second-order REPL suite: every expected
verdict of that suite is computed here, by enumeration over small finite
Boolean algebras or by quantifier elimination over the free atomless algebra,
never by Tau itself.

Meaning (the one the suite tests):
  * A function variable of type bf<B>[k->1] ranges over the k-ary Boolean
    functions over B: f(x) = U_{e in 2^k} f(e) x^e, with its 2^k minterm
    coefficients f(e) in B (x^e = meet of x_l where e_l = 1 and x_l' where
    e_l = 0). It is never an arbitrary map B^k -> B.
  * sbf[k] is the finite algebra of the simple Boolean functions of k
    arguments (coefficients 0 or 1, 2^(2^k) elements); applied to elements of
    B it gives elements of B.
  * bf<B>[k->1] is itself a Boolean algebra, the power B^(2^k) under the
    coefficient-wise operations, so bf<bf<B>[1->1]>[1->1] nests.
  * A function compared with a function, or with a constant, is compared
    coefficient-wise (equivalently at every argument). A constant of B used
    where a function is expected is the constant function.
  * fex x t = t[x:=0] | t[x:=1] and fall x t = t[x:=0] & t[x:=1] (the join and
    the meet of t over all values of x, since t is a Boolean function of x).

Finite algebras: bv[m] (2^m elements, m atoms), sbf[n] (2^(2^n) elements,
2^n atoms), bf<B>[k->1] over a finite B.  Elements are Python ints read as bit
masks over the atoms; the operations are bitwise.  Quantifiers are evaluated
by enumerating every element (every function).

The atomless algebra sbf (free on its letters p, q, ...) and functions over it
(bf<sbf>[k->1], nested bf<bf<sbf>[1->1]>[1->1], and sbf[k] applied to elements of sbf)
are decided by quantifier elimination, see `AtomlessEval`.

No third-party module is used.
"""

import itertools

# --------------------------------------------------------------------------
# algebras and types
# --------------------------------------------------------------------------


class Alg:
    """A finite Boolean algebra 2^N; elements are ints in [0, 2^N)."""
    atomless = False

    def __init__(self, N):
        self.N = N
        self.top = (1 << N) - 1

    def elements(self):
        return range(1 << self.N)

    def size(self):
        return 1 << self.N

    def const(self, val, ct):
        """The value in this algebra of the constant `val` of algebra `ct`:
        itself, or the constant function when this is a function algebra."""
        if self == ct:
            return val
        raise TypeError("constant of %s in %s" % (ct.render(), self.render()))

    def __eq__(self, o):
        return isinstance(o, Alg) and self.key() == o.key()

    def __hash__(self):
        return hash(self.key())


class BV(Alg):
    """bv[m]: m bits, the bits are the atoms; {v}:bv[m] is the number v."""

    def __init__(self, m):
        Alg.__init__(self, m)
        self.m = m

    def key(self):
        return ('bv', self.m)

    def render(self):
        return 'bv[%d]' % self.m

    def render_const(self, v):
        return '{%d}:bv[%d]' % (v, self.m)


class SBFn(Alg):
    """sbf[n]: the simple Boolean functions of n letters x1..xn.  Element =
    truth table, bit e is the value at the bitstring e (x_{l+1} = bit l)."""

    def __init__(self, n):
        Alg.__init__(self, 1 << n)
        self.n = n

    def key(self):
        return ('sbfn', self.n)

    def render(self):
        return 'sbf[%d]' % self.n


class Pow(Alg):
    """bf<B>[k->1]: the k-ary Boolean functions over the finite algebra B, i.e. the
    power algebra B^(2^k).  Coefficient e sits at bits [e*N_B, (e+1)*N_B)."""

    def __init__(self, k, base):
        assert not base.atomless
        Alg.__init__(self, base.N << k)
        self.k = k
        self.base = base

    def key(self):
        return ('pow', self.k, self.base.key())

    def render(self):
        return 'bf<%s>[%d->1]' % (self.base.render(), self.k)

    def coef(self, v, e):
        return (v >> (e * self.base.N)) & self.base.top

    def make(self, coefs):
        v = 0
        for e, c in enumerate(coefs):
            v |= c << (e * self.base.N)
        return v

    def const(self, val, ct):
        if self == ct:
            return val
        b = self.base.const(val, ct)
        return self.make([b] * (1 << self.k))


class SBF:
    """sbf: the free atomless Boolean algebra over the letters p, q, r, ..."""
    atomless = True

    def key(self):
        return ('sbf',)

    def render(self):
        return 'sbf'

    def __eq__(self, o):
        return isinstance(o, SBF)

    def __hash__(self):
        return hash(self.key())


class PowA:
    """bf<B>[k->1] over an atomless B (sbf, or again a PowA): atomless."""
    atomless = True

    def __init__(self, k, base):
        assert base.atomless
        self.k = k
        self.base = base

    def key(self):
        return ('powa', self.k, self.base.key())

    def render(self):
        return 'bf<%s>[%d->1]' % (self.base.render(), self.k)

    def __eq__(self, o):
        return isinstance(o, PowA) and self.key() == o.key()

    def __hash__(self):
        return hash(self.key())


def power(k, base):
    return PowA(k, base) if base.atomless else Pow(k, base)


class FunT:
    """The type of a function variable: k arguments of algebra `base`.
    simple=True is sbf[k] (coefficients 0 or 1).  `hint` says how the binder
    is written: 'full' bf<B>[k->1] (or sbf[k]), 'base' bf<B>, 'arity' bf[k->1],
    'bare' bf, 'none' (no annotation)."""

    def __init__(self, k, base, simple=False, hint='full', free_sbf=False):
        self.k = k
        self.base = base
        self.simple = simple
        self.hint = hint
        # free_sbf: a variable of type sbf (any number of letters) that is
        # applied to k arguments: it ranges over all of sbf, and X(a1..ak) is
        # X with x1..xk replaced by a1..ak; its other letters stay
        self.free_sbf = free_sbf

    def alg(self):
        """The Boolean algebra the function is an element of."""
        if self.simple:
            if self.base.atomless:
                return PowA(self.k, self.base)  # a subalgebra of it
            return SBFn(self.k)
        return power(self.k, self.base)

    def render(self):
        if self.free_sbf:
            return 'sbf'
        if self.simple:
            return 'sbf[%d]' % self.k
        if self.hint == 'full':
            return 'bf<%s>[%d->1]' % (self.base.render(), self.k)
        if self.hint == 'base':
            return 'bf<%s>' % self.base.render()
        if self.hint == 'arity':
            return 'bf[%d->1]' % self.k
        if self.hint == 'bare':
            return 'bf'
        return None

    def domain(self):
        """Every value, as an element of alg() (finite base only)."""
        if self.simple:
            return range(1 << (1 << self.k))
        return Pow(self.k, self.base).elements()


def apply_fun(ft, fval, args):
    """The value f(args) in ft.base, for f = fval of type ft (finite)."""
    base = ft.base
    bt = base.top
    r = 0
    if ft.simple:
        for e in range(1 << ft.k):
            if not (fval >> e) & 1:
                continue
            m = bt
            for l in range(ft.k):
                m &= args[l] if (e >> l) & 1 else bt ^ args[l]
            r |= m
        return r
    nb = base.N
    for e in range(1 << ft.k):
        m = (fval >> (e * nb)) & bt
        if not m:
            continue
        for l in range(ft.k):
            m &= args[l] if (e >> l) & 1 else bt ^ args[l]
        r |= m
    return r


def simple_as_element(ft, fval):
    """An sbf[k] value as an element of the algebra its atoms are compared in."""
    return fval


# --------------------------------------------------------------------------
# syntax
#
# Terms:   ('v', name)           variable (element, or function as element)
#          ('z',) ('o',)         0 and 1 of the atom's algebra
#          ('c', val, alg)       constant val of the finite algebra alg
#          ('s', lterm)          constant of sbf written with letters
#          ('&', a, b) ('|', a, b) ('^', a, b) ("'", a)
#          ('ap', fname, (args, ...))
#          ('fex', name, t) ('fall', name, t)   functional quantifiers
# Letter terms (inside ('s', ...)): ('L', 'p'), ('z',), ('o',), and the ops.
# Formulas: ('=', alg, a, b) and '!=', '<=', '<', '>=', '>' likewise
#          ('&&', p, q) ('||', p, q) ('!', p) ('->', p, q) ('<->', p, q)
#          ('T',) ('F',)
#          ('ex', ((name, type), ...), body) ('all', ...)
#   a type is an algebra (element variable) or a FunT (function variable).
# --------------------------------------------------------------------------

REL = ('=', '!=', '<=', '<', '>=', '>')


def rel_holds(op, a, b, top):
    if op == '=':
        return a == b
    if op == '!=':
        return a != b
    if op == '<=':
        return a & (top ^ b) == 0
    if op == '<':
        return a & (top ^ b) == 0 and a != b
    if op == '>=':
        return b & (top ^ a) == 0
    if op == '>':
        return b & (top ^ a) == 0 and a != b
    raise ValueError(op)


ORDER = ('<=', '<', '>=', '>')


def bv_bottom(A):
    while isinstance(A, Pow):
        A = A.base
    return isinstance(A, BV)


def numeric_rel(op, A, a, b):
    """An order relation where the values are bitvectors: unsigned numbers
    (Tau's order of bv[m]); between functions, pointwise at every argument
    tuple of the base (f <= g iff f(x) <= g(x) for every x; f < g iff
    f(x) < g(x) for every x)."""
    if op in ('>=', '>'):
        op = {'>=': '<=', '>': '<'}[op]
        a, b = b, a
    if isinstance(A, BV):
        return a <= b if op == '<=' else a < b
    ft = FunT(A.k, A.base)
    for x in itertools.product(A.base.elements(), repeat=A.k):
        if not numeric_rel(op, A.base, apply_fun(ft, a, list(x)), apply_fun(ft, b, list(x))):
            return False
    return True


class FiniteEval:
    """Decides a closed sentence whose algebras are all finite."""

    def __init__(self):
        self.calls = 0

    def term(self, t, A, env, tenv):
        tag = t[0]
        if tag == 'v':
            return env[t[1]]
        if tag == 'z':
            return 0
        if tag == 'o':
            return A.top
        if tag == 'c':
            return A.const(t[1], t[2])
        if tag == '&':
            return self.term(t[1], A, env, tenv) & self.term(t[2], A, env, tenv)
        if tag == '|':
            return self.term(t[1], A, env, tenv) | self.term(t[2], A, env, tenv)
        if tag == '^':
            return self.term(t[1], A, env, tenv) ^ self.term(t[2], A, env, tenv)
        if tag == "'":
            return A.top ^ self.term(t[1], A, env, tenv)
        if tag == 'ap':
            ft = tenv[t[1]]
            assert ft.base == A, (t, A.render(), ft.base.render())
            args = [self.term(a, A, env, tenv) for a in t[2]]
            assert len(args) == ft.k
            return apply_fun(ft, env[t[1]], args)
        if tag in ('fex', 'fall'):
            x = t[1]
            v0 = self.term(t[2], A, dict(env, **{x: 0}), dict(tenv, **{x: A}))
            v1 = self.term(t[2], A, dict(env, **{x: A.top}), dict(tenv, **{x: A}))
            return v0 | v1 if tag == 'fex' else v0 & v1
        raise ValueError(t)

    def form(self, p, env, tenv):
        self.calls += 1
        tag = p[0]
        if tag in REL:
            A = p[1]
            a = self.term(p[2], A, env, tenv)
            b = self.term(p[3], A, env, tenv)
            if tag in ORDER and bv_bottom(A):
                return numeric_rel(tag, A, a, b)
            return rel_holds(tag, a, b, A.top)
        if tag == 'T':
            return True
        if tag == 'F':
            return False
        if tag == '!':
            return not self.form(p[1], env, tenv)
        if tag == '&&':
            return self.form(p[1], env, tenv) and self.form(p[2], env, tenv)
        if tag == '||':
            return self.form(p[1], env, tenv) or self.form(p[2], env, tenv)
        if tag == '->':
            return (not self.form(p[1], env, tenv)) or self.form(p[2], env, tenv)
        if tag == '<->':
            return self.form(p[1], env, tenv) == self.form(p[2], env, tenv)
        if tag in ('ex', 'all'):
            return self.quant(tag, list(p[1]), p[2], env, tenv)
        raise ValueError(p)

    def quant(self, tag, binders, body, env, tenv):
        if not binders:
            return self.form(body, env, tenv)
        (name, ty), rest = binders[0], binders[1:]
        tenv2 = dict(tenv)
        tenv2[name] = ty
        dom = ty.domain() if isinstance(ty, FunT) else ty.elements()
        it = (self.quant(tag, rest, body, dict(env, **{name: v}), tenv2) for v in dom)
        return any(it) if tag == 'ex' else all(it)

    def decide(self, p):
        return self.form(p, {}, {})


# --------------------------------------------------------------------------
# the atomless algebra sbf: quantifier elimination
#
# Facts used (classical; Boole, and the splitting property of an atomless
# algebra):
#  (1) for a Boolean function g of x:  g(x) = g(0) x' | g(1) x, so
#      g(x) = 0 has a solution iff g(0) g(1) = 0, and the solutions are the
#      interval [g(0), g(1)'];
#  (2) in an ATOMLESS algebra
#        ex x. f(x) = 0 && g_1(x) != 0 && ... && g_r(x) != 0
#      iff f(0) f(1) = 0 && for each j: g_j(0) f(0)' | g_j(1) f(1)' != 0.
#  (3) the letters of sbf are free generators: a term in the letters alone is
#      0 iff it is 0 as a Boolean function of them.
# A function quantifier over bf<sbf>[k->1] is the block of its 2^k coefficients
# (elements of sbf); one over sbf[k] is the finite choice of its 2^(2^k)
# 0/1-coefficient vectors.  Terms are truth tables over all symbols (letters,
# element variables, coefficients); formulas are kept in negation normal form
# with literals "t = 0" and "t != 0"; each quantifier is eliminated by (2) on
# a disjunctive normal form.
# --------------------------------------------------------------------------


class AtomlessEval:
    def __init__(self, sentence):
        self.letters = []
        self.nsym = 0
        # K > 0: some variable of type sbf is applied to at most K arguments;
        # every element of sbf is then held as its 2^K cofactors on the
        # letters x1..xK (sbf = the free algebra on the other letters, to the
        # power 2^(2^K)), and an application acts cofactor by cofactor
        self.K = self._max_free_sbf(sentence)
        self._collect_letters(sentence)
        self.symcount = len(self.letters) + self._count_vars(sentence)
        assert self.symcount <= 22, 'too many symbols for truth tables'
        self.S = self.symcount
        self.W = 1 << self.S                       # truth table width
        self.T = (1 << self.W) - 1                 # the all-ones table
        self.masks = [self._mask(i) for i in range(self.S)]
        self.letter_index = {}
        for i, l in enumerate(self.letters):
            self.letter_index[l] = i
        self.next_sym = len(self.letters)
        self.sentence = sentence

    # -- symbols
    def _mask(self, i):
        # truth table of symbol i: bit p set iff bit i of p is set
        blk = 1 << i
        unit = ((1 << blk) - 1) << blk               # block of 2*blk bits
        width = 2 * blk
        m = unit
        while width < self.W:
            m |= m << width
            width *= 2
        return m & ((1 << self.W) - 1)

    def _max_free_sbf(self, p):
        K = 0
        stack = [p]
        while stack:
            q = stack.pop()
            if isinstance(q, tuple) and q:
                if q[0] in ('ex', 'all') and isinstance(q[1], tuple):
                    for b in q[1]:
                        if isinstance(b, tuple) and len(b) == 2 and isinstance(b[1], FunT) \
                                and b[1].free_sbf:
                            K = max(K, b[1].k)
                for y in q:
                    if isinstance(y, tuple):
                        stack.append(y)
        return K

    def _collect_letters(self, x):
        if isinstance(x, tuple):
            if len(x) == 2 and x[0] == 'L' and isinstance(x[1], str):
                name = x[1]
                coord = self.K and _is_arg_letter(name) and int(name[1:]) <= self.K
                if name not in self.letters and not coord:
                    self.letters.append(name)
                return
            for y in x:
                self._collect_letters(y)

    def _count_vars(self, p):
        tag = p[0]
        if tag in ('ex', 'all'):
            n = 0
            for name, ty in p[1]:
                n += self._symbols_of_type(ty)
            return n + self._count_vars(p[2])
        if tag in ('&&', '||', '->', '<->'):
            return self._count_vars(p[1]) + self._count_vars(p[2])
        if tag == '!':
            return self._count_vars(p[1])
        if tag in REL:
            return self._count_fq(p[2]) + self._count_fq(p[3])
        return 0

    def _count_fq(self, t):
        # functional quantifiers inside terms are evaluated by Boole, no symbol
        return 0

    def _symbols_of_type(self, ty):
        if isinstance(ty, FunT):
            if ty.simple:
                return 0
            if ty.free_sbf:
                return self._symbols_of_alg(SBF())
            return (1 << ty.k) * self._symbols_of_alg(ty.base)
        return self._symbols_of_alg(ty)

    def _symbols_of_alg(self, A):
        if isinstance(A, SBF):
            return 1 << self.K
        if isinstance(A, PowA):
            return (1 << A.k) * self._symbols_of_alg(A.base)
        raise TypeError('finite algebra inside an atomless sentence')

    def fresh(self):
        i = self.next_sym
        self.next_sym += 1
        return i

    def cof(self, t, i, b):
        m = self.masks[i]
        s = 1 << i
        if b:
            h = t & m
            return h | (h >> s)
        h = t & (self.T ^ m)
        return h | (h << s)

    # -- values: an sbf element is a table; a PowA element a tuple of values
    def new_value(self, A, syms):
        if isinstance(A, SBF) and self.K:
            out = []
            for _ in range(1 << self.K):
                i = self.fresh()
                syms.append(i)
                out.append(self.masks[i])
            return tuple(out)
        if isinstance(A, SBF):
            i = self.fresh()
            syms.append(i)
            return self.masks[i]
        return tuple(self.new_value(A.base, syms) for _ in range(1 << A.k))

    def zero(self, A):
        if isinstance(A, SBF):
            return tuple(0 for _ in range(1 << self.K)) if self.K else 0
        return tuple(self.zero(A.base) for _ in range(1 << A.k))

    def one(self, A):
        if isinstance(A, SBF):
            return tuple(self.T for _ in range(1 << self.K)) if self.K else self.T
        return tuple(self.one(A.base) for _ in range(1 << A.k))

    def op(self, f, a, b=None):
        if isinstance(a, tuple):
            if b is None:
                return tuple(self.op(f, x) for x in a)
            return tuple(self.op(f, x, y) for x, y in zip(a, b))
        if b is None:
            return f(a)
        return f(a, b)

    def flat(self, v):
        if isinstance(v, tuple):
            out = []
            for x in v:
                out.extend(self.flat(x))
            return out
        return [v]

    def letter_term(self, lt, argbits):
        tag = lt[0]
        if tag == 'L':
            name = lt[1]
            if _is_arg_letter(name) and argbits is not None and int(name[1:]) <= len(argbits):
                return self.T if argbits[int(name[1:]) - 1] else 0
            # any other letter is a letter of sbf (it stays in the result)
            return self.masks[self.letter_index[name]]
        if tag == 'z':
            return 0
        if tag == 'o':
            return self.T
        if tag == "'":
            return self.T ^ self.letter_term(lt[1], argbits)
        a = self.letter_term(lt[1], argbits)
        b = self.letter_term(lt[2], argbits)
        if tag == '&':
            return a & b
        if tag == '|':
            return a | b
        if tag == '^':
            return a ^ b
        raise ValueError(lt)

    def sbf_const(self, lt, A):
        if isinstance(A, SBF) and self.K:
            return tuple(self.letter_term(lt, [(e >> l) & 1 for l in range(self.K)])
                         for e in range(1 << self.K))
        if isinstance(A, SBF):
            return self.letter_term(lt, None)
        if self.K:
            raise ValueError('functions over sbf beside an applied sbf variable')
        if isinstance(A, PowA) and isinstance(A.base, SBF):
            return tuple(self.letter_term(lt, [(e >> l) & 1 for l in range(A.k)])
                         for e in range(1 << A.k))
        raise ValueError('sbf constant in %s' % A.render())

    def apply(self, ft, fval, args):
        if ft.free_sbf:
            # cofactor e of X(a1..ak): the cofactors of X at (c, e above k),
            # c over 2^k, met with the minterm of the cofactors a_l[e]
            K, k = self.K, ft.k
            hi = ((1 << K) - 1) ^ ((1 << k) - 1)
            out = []
            for e in range(1 << K):
                acc = 0
                for c in range(1 << k):
                    m = fval[c | (e & hi)]
                    for l in range(k):
                        a = args[l][e]
                        m &= a if (c >> l) & 1 else self.T ^ a
                    acc |= m
                out.append(acc)
            return tuple(out)
        A = ft.base
        r = self.zero(A)
        for e in range(1 << ft.k):
            c = fval[e]
            m = c
            for l in range(ft.k):
                lit = args[l] if (e >> l) & 1 else self.op(lambda x: self.T ^ x, args[l])
                m = self.op(lambda x, y: x & y, m, lit)
            r = self.op(lambda x, y: x | y, r, m)
        return r

    def term(self, t, A, env, tenv):
        tag = t[0]
        if tag == 'v':
            return env[t[1]]
        if tag == 'z':
            return self.zero(A)
        if tag == 'o':
            return self.one(A)
        if tag == 's':
            return self.sbf_const(t[1], A)
        if tag == 'c':
            raise ValueError('finite constant in an atomless sentence')
        if tag in ('&', '|', '^'):
            a = self.term(t[1], A, env, tenv)
            b = self.term(t[2], A, env, tenv)
            f = {'&': lambda x, y: x & y, '|': lambda x, y: x | y,
                 '^': lambda x, y: x ^ y}[tag]
            return self.op(f, a, b)
        if tag == "'":
            return self.op(lambda x: self.T ^ x, self.term(t[1], A, env, tenv))
        if tag == 'ap':
            ft = tenv[t[1]]
            args = [self.term(a, A, env, tenv) for a in t[2]]
            return self.apply(ft, env[t[1]], args)
        if tag in ('fex', 'fall'):
            x = t[1]
            v0 = self.term(t[2], A, dict(env, **{x: self.zero(A)}), dict(tenv, **{x: A}))
            v1 = self.term(t[2], A, dict(env, **{x: self.one(A)}), dict(tenv, **{x: A}))
            f = (lambda a, b: a | b) if tag == 'fex' else (lambda a, b: a & b)
            return self.op(f, v0, v1)
        raise ValueError(t)

    # formulas in NNF: True, False, ('Z', t), ('N', t), ('A', [..]), ('O', [..])
    def lit(self, kind, t):
        if t == 0:
            return kind == 'Z'
        if t == self.T:
            return kind == 'N'
        return (kind, t)

    def conj(self, xs):
        out = []
        for x in xs:
            if x is False:
                return False
            if x is True:
                continue
            out.append(x)
        if not out:
            return True
        if len(out) == 1:
            return out[0]
        return ('A', out)

    def disj(self, xs):
        out = []
        for x in xs:
            if x is True:
                return True
            if x is False:
                continue
            out.append(x)
        if not out:
            return False
        if len(out) == 1:
            return out[0]
        return ('O', out)

    def neg(self, p):
        if p is True:
            return False
        if p is False:
            return True
        tag = p[0]
        if tag == 'Z':
            return ('N', p[1])
        if tag == 'N':
            return ('Z', p[1])
        if tag == 'A':
            return self.disj([self.neg(x) for x in p[1]])
        if tag == 'O':
            return self.conj([self.neg(x) for x in p[1]])
        raise ValueError(p)

    def atom(self, op, A, a, b):
        T = self.T
        if op in ('>=', '>'):
            op = {'>=': '<=', '>': '<'}[op]
            a, b = b, a
        diff = 0
        for x, y in zip(self.flat(a), self.flat(b)):
            diff |= x ^ y
        le = 0
        for x, y in zip(self.flat(a), self.flat(b)):
            le |= x & (T ^ y)
        if op == '=':
            return self.lit('Z', diff)
        if op == '!=':
            return self.lit('N', diff)
        if op == '<=':
            return self.lit('Z', le)
        if op == '<':
            return self.conj([self.lit('Z', le), self.lit('N', diff)])
        raise ValueError(op)

    def form(self, p, env, tenv):
        tag = p[0]
        if tag in REL:
            A = p[1]
            return self.atom(tag, A, self.term(p[2], A, env, tenv),
                             self.term(p[3], A, env, tenv))
        if tag == 'T':
            return True
        if tag == 'F':
            return False
        if tag == '!':
            return self.neg(self.form(p[1], env, tenv))
        if tag == '&&':
            return self.conj([self.form(p[1], env, tenv), self.form(p[2], env, tenv)])
        if tag == '||':
            return self.disj([self.form(p[1], env, tenv), self.form(p[2], env, tenv)])
        if tag == '->':
            return self.disj([self.neg(self.form(p[1], env, tenv)),
                              self.form(p[2], env, tenv)])
        if tag == '<->':
            a = self.form(p[1], env, tenv)
            b = self.form(p[2], env, tenv)
            return self.disj([self.conj([a, b]), self.conj([self.neg(a), self.neg(b)])])
        if tag in ('ex', 'all'):
            return self.quant(tag, list(p[1]), p[2], env, tenv)
        raise ValueError(p)

    def quant(self, tag, binders, body, env, tenv):
        if not binders:
            return self.form(body, env, tenv)
        (name, ty), rest = binders[0], binders[1:]
        tenv2 = dict(tenv)
        tenv2[name] = ty
        if isinstance(ty, FunT) and ty.simple:
            # finitely many values: 0/1 coefficient vectors
            parts = []
            A = ty.base
            for bits in range(1 << (1 << ty.k)):
                val = tuple(self.one(A) if (bits >> e) & 1 else self.zero(A)
                            for e in range(1 << ty.k))
                parts.append(self.quant(tag, rest, body, dict(env, **{name: val}), tenv2))
            return self.disj(parts) if tag == 'ex' else self.conj(parts)
        syms = []
        if isinstance(ty, FunT) and ty.free_sbf:
            val = self.new_value(SBF(), syms)
        elif isinstance(ty, FunT):
            val = tuple(self.new_value(ty.base, syms) for _ in range(1 << ty.k))
        else:
            val = self.new_value(ty, syms)
        r = self.quant(tag, rest, body, dict(env, **{name: val}), tenv2)
        for i in reversed(syms):
            r = self.eliminate(tag, i, r)
        # the symbols are gone from r: free them for the next branch (stack)
        self.next_sym -= len(syms)
        assert self.next_sym == syms[0] if syms else True
        return r

    def dnf(self, p):
        """List of (z, frozenset(ns)): z = 0 and every n != 0."""
        if p is True:
            return [(0, frozenset())]
        if p is False:
            return []
        tag = p[0]
        if tag == 'Z':
            return [(p[1], frozenset())]
        if tag == 'N':
            return [(0, frozenset([p[1]]))]
        if tag == 'O':
            out = []
            for x in p[1]:
                out.extend(self.dnf(x))
            return self._dedupe(out)
        if tag == 'A':
            acc = [(0, frozenset())]
            for x in p[1]:
                d = self.dnf(x)
                nxt = []
                for z1, n1 in acc:
                    for z2, n2 in d:
                        z = z1 | z2
                        if z == self.T:
                            continue
                        nxt.append((z, n1 | n2))
                acc = self._dedupe(nxt)
                if not acc:
                    return []
            return acc
        raise ValueError(p)

    def _dedupe(self, cs):
        seen = set()
        out = []
        for c in cs:
            if c not in seen:
                seen.add(c)
                out.append(c)
        return out

    def eliminate(self, tag, i, p):
        if tag == 'all':
            return self.neg(self.eliminate('ex', i, self.neg(p)))
        res = []
        for z, ns in self.dnf(p):
            z0, z1 = self.cof(z, i, 0), self.cof(z, i, 1)
            parts = [self.lit('Z', z0 & z1)]
            nz0, nz1 = self.T ^ z0, self.T ^ z1
            for n in ns:
                n0, n1 = self.cof(n, i, 0), self.cof(n, i, 1)
                parts.append(self.lit('N', (n0 & nz0) | (n1 & nz1)))
            res.append(self.conj(parts))
        return self.disj(res)

    def decide(self):
        r = self.form(self.sentence, {}, {})
        return self._closed_value(r)

    def _closed_value(self, r):
        if r is True or r is False:
            return r
        tag = r[0]
        if tag == 'Z':
            return r[1] == 0
        if tag == 'N':
            return r[1] != 0
        if tag == 'A':
            return all(self._closed_value(x) for x in r[1])
        if tag == 'O':
            return any(self._closed_value(x) for x in r[1])
        raise ValueError(r)


def _is_arg_letter(name):
    return len(name) >= 2 and name[0] == 'x' and name[1:].isdigit()


# --------------------------------------------------------------------------
# entry point
# --------------------------------------------------------------------------


def algebras_of(p, acc=None):
    if acc is None:
        acc = []
    if isinstance(p, tuple):
        if p and p[0] in REL:
            acc.append(p[1])
        if p and p[0] in ('ex', 'all'):
            for _, ty in p[1]:
                acc.append(ty.base if isinstance(ty, FunT) else ty)
        for x in p:
            if isinstance(x, tuple):
                algebras_of(x, acc)
    return acc


def is_atomless(p):
    algs = algebras_of(p)
    flags = set(a.atomless for a in algs)
    if len(flags) > 1:
        raise ValueError('a sentence mixes finite and atomless algebras')
    return flags == {True}


def cost(p):
    """An upper bound on the number of atoms the finite enumeration
    evaluates (0 for an atomless sentence)."""
    if is_atomless(p):
        return 0

    def c(q):
        tag = q[0]
        if tag in REL or tag in ('T', 'F'):
            return 1
        if tag == '!':
            return c(q[1])
        if tag in ('&&', '||', '->', '<->'):
            return c(q[1]) + c(q[2])
        if tag in ('ex', 'all'):
            n = 1
            for _, ty in q[1]:
                n *= (len(ty.domain()) if isinstance(ty, FunT) else ty.size())
            return n * c(q[2])
        raise ValueError(q)
    return c(p)


def decide(p):
    """Truth value of the closed sentence p."""
    if is_atomless(p):
        return AtomlessEval(p).decide()
    return FiniteEval().decide(p)


# --------------------------------------------------------------------------
# self-checks of the oracle itself (run: python3 oracle.py)
# --------------------------------------------------------------------------


def _check_application():
    """A map g: B^k -> B is a Boolean function iff x^y <= g(x)^g(y) for all
    x, y (x^y = meet over l of (x_l <-> y_l)).  So the functions the
    coefficient formula produces must be exactly the maps with that property,
    found here by enumerating ALL maps."""
    n = 0
    for m, k in ((1, 1), (1, 2), (2, 1)):
        B = BV(m)
        pts = list(itertools.product(B.elements(), repeat=k))
        ft = FunT(k, B)
        produced = set()
        for f in ft.domain():
            produced.add(tuple(apply_fun(ft, f, list(x)) for x in pts))
        assert len(produced) == Pow(k, B).size()
        good = set()
        for g in itertools.product(B.elements(), repeat=len(pts)):
            ok = True
            for i, x in enumerate(pts):
                for j, y in enumerate(pts):
                    eq = B.top
                    for a, b in zip(x, y):
                        eq &= B.top ^ (a ^ b)
                    gg = B.top ^ (g[i] ^ g[j])
                    if eq & (B.top ^ gg):
                        ok = False
                        break
                if not ok:
                    break
            if ok:
                good.add(g)
            n += 1
        assert produced == good, (m, k)
    return n


def _check_functional_quantifiers():
    """fex/fall by Boole equal the join/meet over all elements."""
    n = 0
    B = BV(2)
    ft = FunT(1, B)
    for f in ft.domain():
        for c in B.elements():
            vals = [apply_fun(ft, f, [x]) & c | (B.top ^ x) for x in B.elements()]
            j = 0
            mt = B.top
            for v in vals:
                j |= v
                mt &= v
            t = ('|', ('&', ('ap', 'f', (('v', 'x'),)), ('c', c, B)), ("'", ('v', 'x')))
            ev = FiniteEval()
            env = {'f': f}
            tenv = {'f': ft}
            assert ev.term(('fex', 'x', t), B, env, tenv) == j
            assert ev.term(('fall', 'x', t), B, env, tenv) == mt
            n += 1
    return n


def _game_atomless(p):
    """Second decision procedure for atomless sentences without functions or
    letters: the game on nonzero minterms (an atomless algebra lets each
    nonzero cell split into s0, s1 or both).  Exponential; tiny inputs only."""
    binders = []
    q = p
    while q[0] in ('ex', 'all'):
        for name, ty in q[1]:
            assert isinstance(ty, SBF)
            binders.append((q[0], name))
        q = q[2]
    names = [b[1] for b in binders]

    def tv(t, cell):
        tag = t[0]
        if tag == 'v':
            return cell[names.index(t[1])]
        if tag == 'z':
            return 0
        if tag == 'o':
            return 1
        if tag == "'":
            return 1 - tv(t[1], cell)
        a, b = tv(t[1], cell), tv(t[2], cell)
        return {'&': a & b, '|': a | b, '^': a ^ b}[tag]

    def holds(f, S):
        tag = f[0]
        if tag in REL:
            a = [tv(f[2], c) for c in S]
            b = [tv(f[3], c) for c in S]
            if tag == '=':
                return a == b
            if tag == '!=':
                return a != b
            if tag == '<=':
                return all(x <= y for x, y in zip(a, b))
            if tag == '<':
                return all(x <= y for x, y in zip(a, b)) and a != b
        if tag == '&&':
            return holds(f[1], S) and holds(f[2], S)
        if tag == '||':
            return holds(f[1], S) or holds(f[2], S)
        if tag == '!':
            return not holds(f[1], S)
        raise ValueError(f)

    def play(j, S):
        if j == len(binders):
            return holds(q, S)
        q_, _ = binders[j]
        opts = []
        for choice in itertools.product((0, 1, 2), repeat=len(S)):
            T2 = []
            for c, ch in zip(S, choice):
                if ch in (0, 2):
                    T2.append(c + (0,))
                if ch in (1, 2):
                    T2.append(c + (1,))
            opts.append(T2)
        it = (play(j + 1, T2) for T2 in opts)
        return any(it) if q_ == 'ex' else all(it)

    return play(0, [()])


def _rand_term(rng, vs, depth):
    if depth == 0 or rng.random() < 0.3:
        r = rng.random()
        if r < 0.1:
            return ('z',)
        if r < 0.2:
            return ('o',)
        return ('v', rng.choice(vs))
    op = rng.choice(['&', '|', '^', "'"])
    if op == "'":
        return ("'", _rand_term(rng, vs, depth - 1))
    return (op, _rand_term(rng, vs, depth - 1), _rand_term(rng, vs, depth - 1))


def _check_atomless_against_game(rounds=300, seed=7):
    import random
    rng = random.Random(seed)
    A = SBF()
    n = 0
    tally = [0, 0]
    for _ in range(rounds):
        nv = rng.randint(1, 3)
        vs = ['a', 'b', 'c'][:nv]
        atoms = []
        for _ in range(rng.randint(1, 3)):
            atoms.append((rng.choice(['=', '!=', '<=', '<']), A,
                          _rand_term(rng, vs, 2), _rand_term(rng, vs, 2)))
        body = atoms[0]
        for a in atoms[1:]:
            body = (rng.choice(['&&', '||']), body, a)
        p = body
        for v in reversed(vs):
            p = (rng.choice(['ex', 'all']), ((v, A),), p)
        r1 = AtomlessEval(p).decide()
        r2 = _game_atomless(p)
        assert r1 == r2, p
        tally[r1] += 1
        n += 1
    assert min(tally) > rounds // 10
    return n


def _check_one_equation_cells(rounds=200, seed=11):
    """A sentence whose matrix is ONE equation holds over sbf iff the same
    sentence over {0,1}, with each letter replaced by a bit, holds for every
    assignment of the letters.
    Checks the atomless evaluator with functions against the finite one."""
    import random
    rng = random.Random(seed)
    n = 0
    tally = [0, 0]
    for _ in range(rounds):
        k = rng.randint(1, 2)
        nx = rng.randint(1, 2)
        xs = ['a', 'b'][:nx]
        letters = ['p', 'q'][:rng.randint(0, 2)]

        def rt(depth, A, finite_bits):
            if depth == 0 or rng.random() < 0.3:
                r = rng.random()
                if r < 0.15 and letters:
                    return ('L', rng.choice(letters))
                if r < 0.25:
                    return ('o',)
                return ('v', rng.choice(xs))
            r = rng.random()
            if r < 0.25:
                return ('ap', 'f', tuple(rt(depth - 1, A, finite_bits) for _ in range(k)))
            op = rng.choice(['&', '|', '^', "'"])
            if op == "'":
                return ("'", rt(depth - 1, A, finite_bits))
            return (op, rt(depth - 1, A, finite_bits), rt(depth - 1, A, finite_bits))
        t = rt(3, None, None)

        def to_atomless(t):
            if t[0] == 'L':
                return ('s', t)
            if t[0] in ('v', 'z', 'o'):
                return t
            if t[0] == 'ap':
                return ('ap', 'f', tuple(to_atomless(a) for a in t[2]))
            return (t[0],) + tuple(to_atomless(a) for a in t[1:])

        def to_finite(t, bits, B):
            if t[0] == 'L':
                return ('o',) if bits[letters.index(t[1])] else ('z',)
            if t[0] in ('v', 'z', 'o'):
                return t
            if t[0] == 'ap':
                return ('ap', 'f', tuple(to_finite(a, bits, B) for a in t[2]))
            return (t[0],) + tuple(to_finite(a, bits, B) for a in t[1:])
        qs = [rng.choice(['ex', 'all']) for _ in xs]
        fq = rng.choice(['ex', 'all'])
        fpos = rng.randint(0, len(xs))

        def build(A, mat):
            binders = [(q, ((x, A),)) for q, x in zip(qs, xs)]
            binders.insert(fpos, (fq, (('f', FunT(k, A)),)))
            p = mat
            for q, b in reversed(binders):
                p = (q, b, p)
            return p
        SA = SBF()
        pa = build(SA, ('=', SA, to_atomless(t), ('z',)))
        ra = AtomlessEval(pa).decide()
        B1 = BV(1)
        rf = True
        for bits in itertools.product((0, 1), repeat=len(letters)):
            pf = build(B1, ('=', B1, to_finite(t, bits, B1), ('z',)))
            if not FiniteEval().decide(pf):
                rf = False
                break
        assert ra == rf, pa
        tally[ra] += 1
        n += 1
    assert min(tally) > rounds // 10, tally
    return n


def _check_atomless_existential_against_finite(rounds=200, seed=5):
    """An existential sentence (no universal anywhere, functions included)
    over sbf with no letters holds iff it holds over a finite algebra with
    enough atoms: checked with
    bv[3] against the atomless evaluator, for sentences with at most three
    inequations."""
    import random
    rng = random.Random(seed)
    n = 0
    tally = [0, 0]
    for _ in range(rounds):
        k = 1
        vs = ['a', 'b']

        def rt(depth):
            if depth == 0 or rng.random() < 0.3:
                r = rng.random()
                if r < 0.15:
                    return ('o',)
                return ('v', rng.choice(vs))
            if rng.random() < 0.3:
                return ('ap', 'f', (rt(depth - 1),))
            op = rng.choice(['&', '|', '^', "'"])
            if op == "'":
                return ("'", rt(depth - 1))
            return (op, rt(depth - 1), rt(depth - 1))
        atoms = [(rng.choice(['=', '!=']), rt(2), rt(2)) for _ in range(rng.randint(1, 4))]
        if sum(1 for a in atoms if a[0] == '!=') > 3:
            continue

        def build(A):
            body = None
            for op, a, b in atoms:
                at = (op, A, a, b)
                body = at if body is None else ('&&', body, at)
            return ('ex', (('f', FunT(k, A)), ('a', A), ('b', A)), body)
        ra = AtomlessEval(build(SBF())).decide()
        rf = FiniteEval().decide(build(BV(3)))
        assert ra == rf, atoms
        tally[ra] += 1
        n += 1
    assert min(tally) > rounds // 10, tally
    return n


def _check_applied_sbf(rounds=300, seed=13):
    """X:sbf applied to one argument: X ranges over all of sbf and X(a) is X
    with x1 replaced by a, its other letters kept.  Checked against brute
    force over the free algebra on the letters x1, p, r (elements are truth
    tables of 8 bits, X(a) is computed by substituting in the table).  For
    an existential sentence with at most two inequations that finite algebra
    is exact."""
    import random
    rng = random.Random(seed)
    n = 0
    tally = [0, 0]
    consts = [('z',), ('o',), ('L', 'p'), ('L', 'x1'), ("'", ('L', 'p')),
              ('&', ('L', 'x1'), ('L', 'p')), ('|', ('L', 'x1'), ("'", ('L', 'p')))]

    def rt(depth):
        if depth == 0 or rng.random() < 0.3:
            r = rng.random()
            if r < 0.35:
                return ('ap', 'X', (('s', rng.choice(consts)),))
            if r < 0.5:
                return ('v', 'X')
            if r < 0.6:
                return ('ap', 'X', (('ap', 'X', (('s', rng.choice(consts)),)),))
            return ('s', rng.choice(consts))
        op = rng.choice(['&', '|', '^', "'"])
        if op == "'":
            return ("'", rt(depth - 1))
        return (op, rt(depth - 1), rt(depth - 1))

    def lt_table(lt):
        tag = lt[0]
        if tag == 'L':
            bit = {'x1': 0, 'p': 1, 'r': 2}[lt[1]]
            return sum(1 << i for i in range(8) if (i >> bit) & 1)
        if tag == 'z':
            return 0
        if tag == 'o':
            return 255
        if tag == "'":
            return 255 ^ lt_table(lt[1])
        a, b = lt_table(lt[1]), lt_table(lt[2])
        return {'&': a & b, '|': a | b, '^': a ^ b}[tag]

    def subst(X, a):
        out = 0
        for i in range(8):
            j = (i & ~1) | ((a >> i) & 1)
            if (X >> j) & 1:
                out |= 1 << i
        return out

    def ev(t, X):
        tag = t[0]
        if tag == 'v':
            return X
        if tag == 's':
            return lt_table(t[1])
        if tag == 'ap':
            return subst(X, ev(t[2][0], X))
        if tag == "'":
            return 255 ^ ev(t[1], X)
        a, b = ev(t[1], X), ev(t[2], X)
        return {'&': a & b, '|': a | b, '^': a ^ b}[tag]
    S = SBF()
    while n < rounds:
        atoms = []
        nneq = 0
        for _ in range(rng.randint(1, 3)):
            op = rng.choice(['=', '!=', '='])
            if op == '!=':
                nneq += 1
            atoms.append((op, rt(2), rt(1)))
        if nneq > 2 or not any('X' in repr(a) for a in atoms):
            continue
        body = None
        for op, a, b in atoms:
            at = (op, S, a, b)
            body = at if body is None else ('&&', body, at)
        p = ('ex', (('X', FunT(1, S, free_sbf=True)),), body)
        r1 = AtomlessEval(p).decide()
        r2 = any(all((ev(a, X) == ev(b, X)) == (op == '=') for op, a, b in atoms)
                 for X in range(256))
        assert r1 == r2, atoms
        tally[r1] += 1
        n += 1
    assert min(tally) > rounds // 10, tally
    return n


def _check_numeric_order():
    """f <= g between functions over bv[2] is f(x) <= g(x) as unsigned
    numbers at every x of bv[2]; checked against a direct loop."""
    B = BV(2)
    A = Pow(1, B)
    ft = FunT(1, B)
    n = 0
    differ = 0
    for f in A.elements():
        for g in A.elements():
            le = all(apply_fun(ft, f, [x]) <= apply_fun(ft, g, [x]) for x in B.elements())
            lt = all(apply_fun(ft, f, [x]) < apply_fun(ft, g, [x]) for x in B.elements())
            assert numeric_rel('<=', A, f, g) == le and numeric_rel('<', A, f, g) == lt
            assert numeric_rel('>=', A, g, f) == le
            differ += le != rel_holds('<=', f, g, A.top)
            n += 1
    assert differ > 0
    return n


def self_check():
    out = []
    out.append(('application = the Boolean maps (all maps enumerated)', _check_application()))
    out.append(('fex/fall by Boole = join/meet over all elements', _check_functional_quantifiers()))
    out.append(('atomless elimination = game on nonzero minterms', _check_atomless_against_game()))
    out.append(('one equation: atomless = every cell of the letters', _check_one_equation_cells()))
    out.append(('existential: atomless = bv[3]', _check_atomless_existential_against_finite()))
    out.append(('applied sbf = substitution in a free algebra', _check_applied_sbf()))
    out.append(('numeric order of bv = unsigned, pointwise', _check_numeric_order()))
    return out


if __name__ == '__main__':
    for name, n in self_check():
        print('%-55s %6d cases  OK' % (name, n))
    print('ALL OK')
