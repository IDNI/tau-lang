"""Reads the subset of Tau's formula syntax that the independent second-order
suite writes, into the syntax trees of oracle.py, with types inferred the way
the suite intends them.

The subset is deliberately strict, so that the text Tau parses and the tree
the oracle decides cannot differ in grouping:
  * different binary operators are never mixed without parentheses
    (`a & b | c` and `p && q || r` are refused; chains of one operator are
    read as one associative chain);
  * `->` and `<->` take two operands, never a chain;
  * a quantifier's body is the rest of its parenthesized context, and a
    quantifier is never followed by a connective at its own level;
  * `fex`/`fall` likewise run to the closing parenthesis;
  * variables are one letter and digits (Tau reads `ab` as `a & b`).

Types: x:bv[m], x:sbf, x:sbf[n], f:bf<B>[k->1], f:bf<B>, f:bf[k->1], f:bf, f:sbf[k],
or no annotation. A function (FunT) takes one number of arguments over
the algebra of the atoms it is applied in. An applied sbf element replaces
as many letters as the call supplies. An applied word supplies itself.
"""

import re

import oracle as O
from oracle_common.syntax import Tokens, walk

KEYWORDS = {'ex', 'all', 'fex', 'fall', 'bv', 'bf', 'sbf', 'T', 'F'}


class ParseError(Exception):
    pass


class TypeError_(Exception):
    """A sentence the suite expects Tau to refuse as ill-typed."""


TOKEN_RE = re.compile(r"\s*(<->|->|<=|>=|!=|&&|\|\||[A-Za-z_][A-Za-z0-9_]*|\d+|[()\[\]{}<>,:'&|^!=])")


class Binder:
    def __init__(self, name, wtype, quant):
        self.name = name
        self.wtype = wtype        # written type (tuple) or None
        self.quant = quant
        self.arities = set()
        self.applied = False
        self.alg = None           # resolved element algebra (unapplied)
        self.base = None          # resolved base (applied)
        self.ftype = None         # resolved FunT
        self.uid = None


class Parser(Tokens):
    def __init__(self, text):
        super().__init__(text, TOKEN_RE, ParseError)
        self.starts = [e - len(t) for t, e in zip(self.toks, self.ends)]
        self.atoms = []           # (atom record) for inference
        self.binders = []
        self.scope = []
        self.uid = 0
        self.free = set()

    # -- types
    def parse_type(self):
        tok = self.take()
        if tok == 'bv':
            self.take('[')
            m = int(self.take())
            self.take(']')
            return ('bv', m)
        if tok == 'sbf':
            if self.peek() == '[':
                self.take('[')
                n = int(self.take())
                self.take(']')
                return ('sbfn', n)
            return ('sbf',)
        if tok == 'bf':
            k = None
            base = None
            if self.peek() == '<':
                self.take('<')
                base = self.parse_type()
                self.take('>')
            if self.peek() == '[':
                self.take('[')
                k = int(self.take())
                self.take('->')
                self.take('1')
                self.take(']')
            return ('bf', k, base)
        raise ParseError('unknown type %r' % tok)

    # -- formulas
    def lookup(self, name):
        for b in reversed(self.scope):
            if b.name == name:
                return b
        return None

    def check_name(self, tok):
        if not re.fullmatch(r'[a-z][0-9]*', tok):
            raise ParseError('variable %r: one letter and digits only' % tok)

    def parse_formula(self):
        """Top: a quantifier, or a connective chain."""
        if self.peek() in ('ex', 'all'):
            return self.parse_quant()
        left = self.parse_fprimary()
        op = self.peek()
        if op in ('&&', '||'):
            items = [left]
            while self.peek() == op:
                self.take()
                items.append(self.parse_fprimary())
            if self.peek() in ('&&', '||', '->', '<->'):
                raise ParseError('mixed connectives without parentheses')
            r = items[-1]
            for x in reversed(items[:-1]):
                r = (op, x, r)
            return r
        if op in ('->', '<->'):
            self.take()
            right = self.parse_fprimary()
            if self.peek() in ('&&', '||', '->', '<->'):
                raise ParseError('chain of -> or <->')
            return (op, left, right)
        return left

    def parse_quant(self):
        q = self.take()
        binders = []
        while True:
            name = self.take()
            self.check_name(name)
            name_end = self.ends[self.i - 1]
            wtype = None
            if self.peek() == ':':
                self.take()
                wtype = self.parse_type()
            b = Binder(name, wtype, q)
            b.tok_end, b.type_end = name_end, self.ends[self.i - 1]
            self.uid += 1
            b.uid = self.uid
            binders.append(b)
            if self.peek() != ',':
                break
            self.take()
        self.scope.extend(binders)
        self.binders.extend(binders)
        functional = q in ('fex', 'fall')
        body = self.parse_term() if functional else self.parse_fprimary()
        del self.scope[-len(binders):]
        if functional:
            self.take(')')
            for b in reversed(binders):
                body = ('FQ', q, b, body)
            return body
        if self.peek() not in (None, ')'):
            raise ParseError('a connective after a quantifier at its level: %r' % self.peek())
        return (q, tuple(binders), body)

    def parse_fprimary(self):
        tok = self.peek()
        if tok == '!':
            self.take()
            return ('!', self.parse_fprimary())
        if tok in ('ex', 'all'):
            return self.parse_quant()
        if tok in ('T', 'F') and self.peek(1) in (None, ')', '&&', '||', '->', '<->'):
            return (self.take(),)
        if tok == '(':
            # a parenthesized formula, or an atom starting with a term in parens
            save = self.i
            save_atoms = len(self.atoms)
            save_binders = len(self.binders)
            save_scope = list(self.scope)
            try:
                self.take('(')
                f = self.parse_formula()
                self.take(')')
                if self.peek() in ('=', '!=', '<=', '<', '>=', '>', '&', '|', '^', "'"):
                    raise ParseError('term')
                return f
            except ParseError:
                self.i = save
                del self.atoms[save_atoms:]
                del self.binders[save_binders:]
                self.scope = save_scope
        return self.parse_atom()

    def parse_atom(self):
        i0 = self.i
        a = self.parse_term()
        i1 = self.i
        op = self.take()
        if op not in O.REL:
            raise ParseError('expected a relation, got %r' % op)
        i2 = self.i
        b = self.parse_term()
        i3 = self.i
        rec = {'op': op, 'a': a, 'b': b, 'alg': None,
               'span': (self.starts[i0], self.ends[i1 - 1], self.starts[i2], self.ends[i3 - 1])}
        self.atoms.append(rec)
        return ('ATOM', rec)

    # -- terms
    def parse_term(self, letters=False):
        primary = self.parse_lprimary if letters else self.parse_tprimary

        def unary():
            t = primary()
            while self.peek() == "'":
                self.take()
                t = ("'", t)
            return t

        left = unary()
        op = self.peek()
        if op in ('&', '|', '^'):
            while self.peek() == op:
                self.take()
                left = (op, left, unary())
            if self.peek() in ('&', '|', '^'):
                raise ParseError('mixed operators in a constant' if letters else
                                 'mixed term operators without parentheses')
        return left

    def parse_tprimary(self):
        tok = self.take()
        if tok == '(':
            if self.peek() in ('fex', 'fall'):
                return self.parse_quant()
            t = self.parse_term()
            self.take(')')
            return t
        if tok == '{':
            # {number}:bv[m]  or  {letters}:sbf
            if re.fullmatch(r'\d+', self.peek() or ''):
                v = int(self.take())
                self.take('}')
                self.take(':')
                ty = self.parse_type()
                if ty[0] != 'bv':
                    raise ParseError('numeric constant of %r' % (ty,))
                return ('CONST', v, ty)
            lt = self.parse_term(letters=True)
            self.take('}')
            self.take(':')
            ty = self.parse_type()
            if ty != ('sbf',):
                raise ParseError('letter constant must be :sbf')
            return ('SCONST', lt)
        if tok in ('0', '1'):
            ty = None
            if self.peek() == ':':
                self.take(':')
                ty = self.parse_type()
            return ('ZO', tok, ty)
        if re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*', tok):
            if tok in KEYWORDS:
                raise ParseError('keyword %r in a term' % tok)
            self.check_name(tok)
            if self.peek() == '(':
                self.take('(')
                args = []
                if self.peek() != ')':
                    args.append(self.parse_term())
                    while self.peek() == ',':
                        self.take(',')
                        args.append(self.parse_term())
                self.take(')')
                b = self.lookup(tok)
                if b is None:
                    raise TypeError_('unbound function %s' % tok)
                if b.wtype and b.wtype[0] == 'bv' and args:
                    # Check all arguments at the word's width. The value
                    # at every tuple is the word bound by the quantifier.
                    b.base = alg_of_wtype(b.wtype)
                    return ('APP', b, tuple(args))
                b.applied = True
                b.arities.add(len(args))
                return ('APP', b, tuple(args))
            b = self.lookup(tok)
            if b is None:
                self.free.add(tok)
                return ('FREE', tok)
            return ('VAR', b)
        raise ParseError('unexpected %r' % tok)

    def parse_lprimary(self):
        tok = self.take()
        if tok == '(':
            t = self.parse_term(letters=True)
            self.take(')')
        elif tok in ('0', '1'):
            t = ('z',) if tok == '0' else ('o',)
        elif re.fullmatch(r'[a-z][0-9]*', tok):
            t = ('L', tok)
        else:
            raise ParseError('bad letter %r' % tok)
        return t


# --------------------------------------------------------------------------
# type inference (the suite's intended meaning)
# --------------------------------------------------------------------------


def alg_of_wtype(w):
    if w[0] == 'bv':
        return O.BV(w[1])
    if w[0] == 'sbf':
        return O.SBF()
    if w[0] == 'sbfn':
        return O.SBFn(w[1])
    if w[0] == 'bf':
        if w[1] is None or w[2] is None:
            return None
        return O.power(w[1], alg_of_wtype(w[2]))
    raise ValueError(w)


PENDING = object()


class Inference:
    def __init__(self, parser):
        self.p = parser

    def run(self):
        P = self.p
        for b in P.binders:
            if b.quant in ('fex', 'fall'):
                if b.wtype is not None:
                    b.alg = alg_of_wtype(b.wtype)
                continue
            if b.applied:
                if len(b.arities) > 1 and b.wtype != ('sbf',):
                    raise TypeError_('%s is applied to %s arguments' % (
                        b.name, ' and '.join(str(a) for a in sorted(b.arities))))
                k = max(b.arities)
                b.fk = k
                w = b.wtype
                if w is None:
                    continue
                if w[0] == 'bf':
                    if w[1] is not None and w[1] != k:
                        raise TypeError_('%s:bf[%d->1] applied to %d arguments' % (b.name, w[1], k))
                    if w[2] is not None:
                        b.base = alg_of_wtype(w[2])
                elif w[0] == 'sbfn':
                    if w[1] != k:
                        raise TypeError_('%s:sbf[%d] applied to %d arguments' % (b.name, w[1], k))
                elif w[0] == 'sbf':
                    # sbf of any number of letters, applied: x1..xk by index
                    b.base = O.SBF()
                else:
                    raise TypeError_('%s of type %s is applied' % (b.name, w[0]))
            elif b.wtype is not None:
                if b.wtype[:2] == ('bf', None):
                    raise TypeError_('the arity of %s is not known' % b.name)
                b.alg = alg_of_wtype(b.wtype)
        # propagate between atoms and binders until nothing changes
        changed = True
        rounds = 0
        while changed:
            rounds += 1
            if rounds > 50:
                raise TypeError_('inference does not settle')
            changed = False
            for rec in P.atoms:
                if rec['alg'] is None:
                    A = self.atom_alg(rec)
                    if A is not None:
                        rec['alg'] = A
                        changed = True
                if rec['alg'] is not None:
                    changed |= self.push_down(rec)
        for rec in P.atoms:
            if rec['alg'] is None:
                raise TypeError_('an atom has no type')
        for b in P.binders:
            if b.quant in ('fex', 'fall'):
                continue
            if b.applied:
                if b.base is None:
                    raise TypeError_('the base of %s is not known' % b.name)
                if b.wtype == ('sbf',) and b.base != O.SBF():
                    raise TypeError_('%s:sbf applied in %s' % (b.name, b.base.render()))
                b.ftype = self.function_type(b)
            elif b.alg is None:
                raise TypeError_('the type of %s is not known' % b.name)

    def function_type(self, b):
        return O.FunT(b.fk, b.base, simple=b.wtype is not None and b.wtype[0] == 'sbfn',
                      free_sbf=b.wtype == ('sbf',))

    def atom_alg(self, rec):
        out, consts = [], []
        for t in walk((rec['a'], rec['b'])):
            if not t:
                continue
            tag = t[0]
            if tag == 'VAR' and t[1].applied:
                b = t[1]
                if b.base is None or not hasattr(b, 'fk'):
                    consts.append(PENDING)
                else:
                    out.append(self.function_type(b).alg())
            elif tag in ('VAR', 'FQ'):
                b = t[1] if tag == 'VAR' else t[2]
                if b.alg is not None:
                    out.append(b.alg)
            elif tag == 'APP' and t[1].base is not None:
                out.append(t[1].base)
            elif tag == 'CONST':
                consts.append(O.BV(t[2][1]))
            elif tag == 'ZO' and t[2] is not None:
                consts.append(alg_of_wtype(t[2]))
            elif tag == 'SCONST':
                consts.append(O.SBF())
        if out:
            A = out[0]
            for B in out[1:]:
                if B != A:
                    raise TypeError_('an atom mixes %s and %s' % (A.render(), B.render()))
            for C in consts:
                if C is PENDING:
                    continue
                if O.bottom_of(A) != C and A != C:
                    raise TypeError_('constant of %s in an atom of %s' % (C.render(), A.render()))
            return A
        if PENDING in consts:
            return None
        if consts:
            C = consts[0]
            for D in consts[1:]:
                if D != C:
                    raise TypeError_('constants of two types')
            return C
        return None

    def push_down(self, rec):
        A = rec['alg']
        changed = False

        for t in walk((rec['a'], rec['b'])):
            if not t:
                continue
            tag = t[0]
            if tag == 'VAR' and t[1].applied:
                b = t[1]
                if b.base is None and isinstance(A, (O.Pow, O.PowA)):
                    b.base = A.base
                    changed = True
            elif tag in ('VAR', 'FQ'):
                # bf[k->1] used as an element also takes the atom's algebra.
                b = t[1] if tag == 'VAR' else t[2]
                if b.alg is None:
                    b.alg = A
                    changed = True
            elif tag == 'APP':
                b = t[1]
                if b.base is None:
                    b.base = A
                    changed = True
                elif b.base != A:
                    raise TypeError_('%s applied in atoms of two types' % b.name)
        return changed


# --------------------------------------------------------------------------
# conversion to the oracle's trees
# --------------------------------------------------------------------------


def to_oracle(f):
    tag = f[0]
    if tag == 'ATOM':
        rec = f[1]
        A = rec['alg']
        return (rec['op'], A, term_to_oracle(rec['a']), term_to_oracle(rec['b']))
    if tag in ('T', 'F'):
        return f
    if tag == '!':
        return ('!', to_oracle(f[1]))
    if tag in ('&&', '||', '->', '<->'):
        return (tag, to_oracle(f[1]), to_oracle(f[2]))
    if tag in ('ex', 'all'):
        bs = []
        for b in f[1]:
            ty = b.ftype if b.applied else b.alg
            bs.append((vname(b), ty))
        return (tag, tuple(bs), to_oracle(f[2]))
    raise ValueError(f)


def vname(b):
    return '%s#%d' % (b.name, b.uid)


def term_to_oracle(t):
    tag = t[0]
    if tag == 'VAR':
        return ('v', vname(t[1]))
    if tag == 'APP':
        if t[1].wtype and t[1].wtype[0] == 'bv':
            return ('v', vname(t[1]))
        args = tuple(term_to_oracle(a) for a in t[2])
        if t[1].wtype == ('sbf',):
            args += tuple(('s', ('L', 'x%d' % i))
                          for i in range(len(args) + 1, t[1].fk + 1))
        return ('ap', vname(t[1]), args)
    if tag == 'CONST':
        return ('c', t[1], O.BV(t[2][1]))
    if tag == 'ZO':
        return ('z',) if t[1] == '0' else ('o',)
    if tag == 'SCONST':
        return ('s', t[1])
    if tag == 'FQ':
        return (t[1], vname(t[2]), term_to_oracle(t[3]))
    if tag in ('&', '|', '^'):
        return (tag, term_to_oracle(t[1]), term_to_oracle(t[2]))
    if tag == "'":
        return ("'", term_to_oracle(t[1]))
    if tag == 'FREE':
        raise TypeError_('free variable %s' % t[1])
    raise ValueError(t)


class Sentence:
    """A parsed closed sentence: .tree (oracle), .binders, .free."""

    def __init__(self, text):
        self.text = text
        P = Parser(text)
        f = P.parse_formula()
        if P.peek() is not None:
            raise ParseError('trailing tokens from %r' % P.peek())
        self.parser = P
        self.raw = f
        self.free = sorted(P.free)
        Inference(P).run()
        self.tree = None if self.free else to_oracle(f)

    def decide(self):
        if self.free:
            raise TypeError_('free variables %s' % ', '.join(self.free))
        return O.decide(self.tree)

    def front_functions(self):
        """The function variables bound by the leading `ex` block(s), and the
        formula after them (as text): for the witness check of `solve`."""
        out = []
        f = self.raw
        while f[0] == 'ex' and all(b.applied for b in f[1]):
            out.extend(f[1])
            f = f[2]
        return out, self.text[out[-1].type_end:].strip() if out else self.text


parse = Sentence


def annotate(text):
    """The text with every element binder that has no type annotated with
    the type the suite infers for it (functions are left as written)."""
    s = Sentence(text)
    ins = []
    for b in s.parser.binders:
        if b.wtype is not None or b.applied:
            continue
        if b.alg is None:
            continue
        ins.append((b.tok_end, ':' + b.alg.render()))
    out = text
    for pos, t in sorted(ins, reverse=True):
        out = out[:pos] + t + out[pos:]
    return out


if __name__ == '__main__':
    import sys
    for line in sys.argv[1:]:
        s = parse(line)
        print(s.decide(), line)


def rewrite_orders(text):
    """The text with every order relation on bv[m], m >= 2, written in the
    Boolean order: a <= b as (a & (b)') = 0, a < b as that and a != b."""
    s = Sentence(text)
    edits = []
    for rec in s.parser.atoms:
        bot = O.bottom_of(rec['alg'])
        if rec['op'] not in O.ORDER or not (isinstance(bot, O.BV) and bot.m >= 2):
            continue
        a0, a1, b0, b1 = rec['span']
        a, b = text[a0:a1], text[b0:b1]
        if rec['op'] in ('>', '>='):
            a, b = b, a
        le = '(%s & (%s)\') = 0' % (_wrap(a), b)
        if rec['op'] in ('<=', '>='):
            new = le
        else:
            new = '((%s) && (%s != %s))' % (le, a, b)
        edits.append((a0, b1, new))
    out = text
    for s0, s1, new in sorted(edits, reverse=True):
        out = out[:s0] + new + out[s1:]
    return out


def _wrap(t):
    t = t.strip()
    if re.fullmatch(r'[a-z][0-9]*(\([^()]*\))?', t):
        return t
    return '(%s)' % t
