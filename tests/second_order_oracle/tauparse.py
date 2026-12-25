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
or no annotation.  A variable that is applied is a function (FunT); one that
is not is an element of its algebra.  The arity of a function is the number
of its arguments (two different numbers are an error); its base algebra is
the algebra of the atoms it is applied in.
"""

import re

import oracle as O

KEYWORDS = {'ex', 'all', 'fex', 'fall', 'bv', 'bf', 'sbf', 'T', 'F'}


class ParseError(Exception):
    pass


class NumericOrder(Exception):
    """An order relation on bv[m], m >= 2: Tau reads it as unsigned
    comparison, which the oracle does not model."""


class TypeError_(Exception):
    """A sentence the suite expects Tau to refuse as ill-typed."""


TOKEN_RE = re.compile(r"\s*(<->|->|<=|>=|!=|&&|\|\||[A-Za-z_][A-Za-z0-9_]*|\d+|[()\[\]{}<>,:'&|^!=])")


def tokenize(s, positions=None):
    pos = 0
    out = []
    s = s.rstrip()
    while pos < len(s):
        m = TOKEN_RE.match(s, pos)
        if not m:
            raise ParseError('bad character at %d: %r' % (pos, s[pos:pos + 10]))
        out.append(m.group(1))
        if positions is not None:
            positions.append(m.end(1))
        pos = m.end()
    return out


class Binder:
    def __init__(self, name, wtype, quant):
        self.name = name
        self.wtype = wtype        # written type (tuple) or None
        self.quant = quant
        self.arities = set()
        self.applied = False
        self.elem_use = False
        self.alg = None           # resolved element algebra (unapplied)
        self.base = None          # resolved base (applied)
        self.ftype = None         # resolved FunT
        self.uid = None


class Parser:
    def __init__(self, text):
        self.ends = []
        self.toks = tokenize(text, self.ends)
        self.starts = [e - len(t) for t, e in zip(self.toks, self.ends)]
        self.i = 0
        self.atoms = []           # (atom record) for inference
        self.binders = []
        self.scope = []
        self.uid = 0
        self.free = set()

    # -- tokens
    def peek(self, k=0):
        j = self.i + k
        return self.toks[j] if j < len(self.toks) else None

    def take(self, t=None):
        tok = self.peek()
        if tok is None:
            raise ParseError('unexpected end')
        if t is not None and tok != t:
            raise ParseError('expected %r, got %r at token %d' % (t, tok, self.i))
        self.i += 1
        return tok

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
            name_end = self.ends[self.i]
            name = self.take()
            self.check_name(name)
            wtype = None
            if self.peek() == ':':
                self.take(':')
                wtype = self.parse_type()
            b = Binder(name, wtype, q)
            b.tok_end = name_end
            self.uid += 1
            b.uid = self.uid
            binders.append(b)
            if self.peek() == ',':
                self.take(',')
                continue
            break
        for b in binders:
            self.scope.append(b)
            self.binders.append(b)
        if self.peek() in ('ex', 'all'):
            body = self.parse_quant()
        elif self.peek() == '(':
            body = self.parse_fprimary()
        else:
            body = self.parse_fprimary()
        for _ in binders:
            self.scope.pop()
        nxt = self.peek()
        if nxt not in (None, ')'):
            raise ParseError('a connective after a quantifier at its level: %r' % nxt)
        return ('ex' if q == 'ex' else 'all', tuple(binders), body)

    def parse_fprimary(self):
        tok = self.peek()
        if tok == '!':
            self.take()
            return ('!', self.parse_fprimary())
        if tok in ('ex', 'all'):
            return self.parse_quant()
        if tok == 'T' and self.peek(1) in (None, ')', '&&', '||', '->', '<->'):
            self.take()
            return ('T',)
        if tok == 'F' and self.peek(1) in (None, ')', '&&', '||', '->', '<->'):
            self.take()
            return ('F',)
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
        if op not in ('=', '!=', '<=', '<', '>=', '>'):
            raise ParseError('expected a relation, got %r' % op)
        i2 = self.i
        b = self.parse_term()
        i3 = self.i
        rec = {'op': op, 'a': a, 'b': b, 'alg': None,
               'span': (self.starts[i0], self.ends[i1 - 1], self.starts[i2], self.ends[i3 - 1])}
        self.atoms.append(rec)
        return ('ATOM', rec)

    # -- terms
    def parse_term(self):
        left = self.parse_tunary()
        op = self.peek()
        if op in ('&', '|', '^'):
            items = [left]
            while self.peek() == op:
                self.take()
                items.append(self.parse_tunary())
            if self.peek() in ('&', '|', '^'):
                raise ParseError('mixed term operators without parentheses')
            r = items[0]
            for x in items[1:]:
                r = (op, r, x)
            return r
        return left

    def parse_tunary(self):
        t = self.parse_tprimary()
        while self.peek() == "'":
            self.take()
            t = ("'", t)
        return t

    def parse_tprimary(self):
        tok = self.take()
        if tok == '(':
            if self.peek() in ('fex', 'fall'):
                q = self.take()
                names = []
                while True:
                    name_end = self.ends[self.i]
                    name = self.take()
                    self.check_name(name)
                    wtype = None
                    if self.peek() == ':':
                        self.take(':')
                        wtype = self.parse_type()
                    b = Binder(name, wtype, q)
                    b.tok_end = name_end
                    self.uid += 1
                    b.uid = self.uid
                    names.append(b)
                    if self.peek() == ',':
                        self.take(',')
                        continue
                    break
                for b in names:
                    self.scope.append(b)
                    self.binders.append(b)
                body = self.parse_term()
                for _ in names:
                    self.scope.pop()
                self.take(')')
                r = body
                for b in reversed(names):
                    r = ('FQ', q, b, r)
                return r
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
            lt = self.parse_letters()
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
                b.applied = True
                b.arities.add(len(args))
                return ('APP', b, tuple(args))
            b = self.lookup(tok)
            if b is None:
                self.free.add(tok)
                return ('FREE', tok)
            b.elem_use = True
            return ('VAR', b)
        raise ParseError('unexpected %r' % tok)

    def parse_letters(self):
        left = self.parse_lunary()
        op = self.peek()
        if op in ('&', '|', '^'):
            items = [left]
            while self.peek() == op:
                self.take()
                items.append(self.parse_lunary())
            if self.peek() in ('&', '|', '^'):
                raise ParseError('mixed operators in a constant')
            r = items[0]
            for x in items[1:]:
                r = (op, r, x)
            return r
        return left

    def parse_lunary(self):
        tok = self.take()
        if tok == '(':
            t = self.parse_letters()
            self.take(')')
        elif tok in ('0', '1'):
            t = ('z',) if tok == '0' else ('o',)
        elif re.fullmatch(r'[a-z][0-9]*', tok):
            t = ('L', tok)
        else:
            raise ParseError('bad letter %r' % tok)
        while self.peek() == "'":
            self.take()
            t = ("'", t)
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


def bottom_of(A):
    while isinstance(A, (O.Pow, O.PowA)):
        A = A.base
    return A


PENDING = object()


class Inference:
    def __init__(self, parser, check_order=True):
        self.p = parser
        self.check_order = check_order

    def run(self):
        P = self.p
        for b in P.binders:
            if b.quant in ('fex', 'fall'):
                if b.wtype is not None:
                    b.alg = alg_of_wtype(b.wtype)
                continue
            if b.applied:
                if len(b.arities) > 1:
                    raise TypeError_('%s is applied to %s arguments' % (
                        b.name, ' and '.join(str(a) for a in sorted(b.arities))))
                k = next(iter(b.arities))
                w = b.wtype
                if w is None:
                    b.fk = k
                elif w[0] == 'bf':
                    if w[1] is not None and w[1] != k:
                        raise TypeError_('%s:bf[%d->1] applied to %d arguments' % (b.name, w[1], k))
                    b.fk = k
                    if w[2] is not None:
                        b.base = alg_of_wtype(w[2])
                elif w[0] == 'sbfn':
                    if w[1] != k:
                        raise TypeError_('%s:sbf[%d] applied to %d arguments' % (b.name, w[1], k))
                    b.fk = k
                elif w[0] == 'sbf':
                    # sbf of any number of letters, applied: x1..xk by index
                    b.fk = k
                    b.base = O.SBF()
                else:
                    raise TypeError_('%s of type %s is applied' % (b.name, w[0]))
            else:
                if b.wtype is not None:
                    if b.wtype[0] == 'bf':
                        if b.wtype[1] is None:
                            raise TypeError_('the arity of %s is not known' % b.name)
                        if b.wtype[2] is not None:
                            b.alg = alg_of_wtype(b.wtype)
                        else:
                            b.fk = b.wtype[1]
                    else:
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
            bot = bottom_of(rec['alg'])
            if False and self.check_order and rec['op'] in ('<', '<=', '>', '>=') \
                    and isinstance(bot, O.BV) and bot.m >= 2:
                # Tau compares bitvectors as unsigned numbers; the suite
                # writes the Boolean order of bv[m] as a & b' = 0 instead
                raise NumericOrder('%s on %s is a numeric comparison in Tau' % (
                    rec['op'], rec['alg'].render()))
        for b in P.binders:
            if b.quant in ('fex', 'fall'):
                continue
            if b.applied:
                if b.base is None:
                    raise TypeError_('the base of %s is not known' % b.name)
                simple = b.wtype is not None and b.wtype[0] == 'sbfn'
                if b.wtype == ('sbf',):
                    if b.base != O.SBF():
                        raise TypeError_('%s:sbf applied in %s' % (b.name, b.base.render()))
                    b.ftype = O.FunT(b.fk, b.base, hint='full', free_sbf=True)
                    continue
                hint = 'none'
                if b.wtype is not None and b.wtype[0] == 'bf':
                    hint = {(True, True): 'full', (False, True): 'base',
                            (True, False): 'arity', (False, False): 'bare'}[
                        (b.wtype[1] is not None, b.wtype[2] is not None)]
                if simple:
                    hint = 'full'
                b.ftype = O.FunT(b.fk, b.base, simple=simple, hint=hint)
            elif b.alg is None:
                raise TypeError_('the type of %s is not known' % b.name)

    def leaf_algs(self, t, out, consts):
        tag = t[0]
        if tag == 'VAR':
            b = t[1]
            if b.applied:
                if b.base is not None and hasattr(b, 'fk'):
                    out.append(self.fun_alg(b))
                else:
                    consts.append(PENDING)
            elif b.alg is not None:
                out.append(b.alg)
        elif tag == 'APP':
            b = t[1]
            if b.base is not None:
                out.append(b.base)
            for a in t[2]:
                self.leaf_algs(a, out, consts)
        elif tag == 'CONST':
            consts.append(O.BV(t[2][1]))
        elif tag == 'ZO':
            if t[2] is not None:
                consts.append(alg_of_wtype(t[2]))
        elif tag == 'SCONST':
            consts.append(O.SBF())
        elif tag == 'FQ':
            b = t[2]
            if b.alg is not None:
                out.append(b.alg)
            self.leaf_algs(t[3], out, consts)
        elif tag in ('&', '|', '^'):
            self.leaf_algs(t[1], out, consts)
            self.leaf_algs(t[2], out, consts)
        elif tag == "'":
            self.leaf_algs(t[1], out, consts)
        elif tag == 'FREE':
            pass

    def fun_alg(self, b):
        if b.wtype == ('sbf',):
            return O.SBF()
        if b.wtype is not None and b.wtype[0] == 'sbfn':
            if b.base.atomless:
                return O.PowA(b.fk, b.base)
            return O.SBFn(b.fk)
        return O.power(b.fk, b.base)

    def atom_alg(self, rec):
        out = []
        consts = []
        self.leaf_algs(rec['a'], out, consts)
        self.leaf_algs(rec['b'], out, consts)
        if out:
            A = out[0]
            for B in out[1:]:
                if B != A:
                    raise TypeError_('an atom mixes %s and %s' % (A.render(), B.render()))
            for C in consts:
                if C is PENDING:
                    continue
                if bottom_of(A) != C and A != C:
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

        def walk(t):
            nonlocal changed
            tag = t[0]
            if tag == 'VAR':
                b = t[1]
                if not b.applied and b.alg is None:
                    if hasattr(b, 'fk') and b.wtype is not None and b.wtype[0] == 'bf':
                        # bf[k->1] used as an element: its algebra is the atom's
                        b.alg = A
                    else:
                        b.alg = A
                    changed = True
                elif b.applied and b.base is None and isinstance(A, (O.Pow, O.PowA)):
                    b.base = A.base
                    changed = True
            elif tag == 'APP':
                b = t[1]
                if b.base is None:
                    b.base = A
                    changed = True
                elif b.base != A:
                    raise TypeError_('%s applied in atoms of two types' % b.name)
                for a in t[2]:
                    walk(a)
            elif tag == 'FQ':
                b = t[2]
                if b.alg is None:
                    b.alg = A
                    changed = True
                walk(t[3])
            elif tag in ('&', '|', '^'):
                walk(t[1])
                walk(t[2])
            elif tag == "'":
                walk(t[1])
        walk(rec['a'])
        walk(rec['b'])
        return changed


# --------------------------------------------------------------------------
# conversion to the oracle's trees
# --------------------------------------------------------------------------


def to_oracle(f):
    tag = f[0]
    if tag == 'ATOM':
        rec = f[1]
        A = rec['alg']
        return (rec['op'], A, term_to_oracle(rec['a'], A), term_to_oracle(rec['b'], A))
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


def term_to_oracle(t, A):
    tag = t[0]
    if tag == 'VAR':
        return ('v', vname(t[1]))
    if tag == 'APP':
        return ('ap', vname(t[1]), tuple(term_to_oracle(a, A) for a in t[2]))
    if tag == 'CONST':
        return ('c', t[1], O.BV(t[2][1]))
    if tag == 'ZO':
        return ('z',) if t[1] == '0' else ('o',)
    if tag == 'SCONST':
        return ('s', t[1])
    if tag == 'FQ':
        return ('fex' if t[1] == 'fex' else 'fall', vname(t[2]), term_to_oracle(t[3], A))
    if tag in ('&', '|', '^'):
        return (tag, term_to_oracle(t[1], A), term_to_oracle(t[2], A))
    if tag == "'":
        return ("'", term_to_oracle(t[1], A))
    if tag == 'FREE':
        raise TypeError_('free variable %s' % t[1])
    raise ValueError(t)


class Sentence:
    """A parsed closed sentence: .tree (oracle), .binders, .free."""

    def __init__(self, text, check_order=True):
        self.text = text
        P = Parser(text)
        f = P.parse_formula()
        if P.peek() is not None:
            raise ParseError('trailing tokens from %r' % P.peek())
        self.parser = P
        self.raw = f
        self.free = sorted(P.free)
        Inference(P, check_order).run()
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
        return out, f


def parse(text, check_order=True):
    return Sentence(text, check_order)


def annotate(text):
    """The text with every element binder that has no type annotated with
    the type the suite infers for it (functions are left as written)."""
    s = Sentence(text, check_order=False)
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
    s = Sentence(text, check_order=False)
    edits = []
    for rec in s.parser.atoms:
        bot = bottom_of(rec['alg'])
        if rec['op'] not in ('<', '<=', '>', '>=') or not (isinstance(bot, O.BV) and bot.m >= 2):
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
