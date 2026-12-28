"""The case registry of the independent second-order suite and its writer.

A case is a Tau command with the expected outcome:
  verdict  a closed sentence decided by the oracle on the command or its
           component form, or checked against a supplied result.
  same     `n (left) <-> (right)` where functions and elements are free: T when the
           two are the same for each of their values, as the oracle decides, else
           neither T nor F;
  gone     `qelim` of a formula that has to come back without a quantifier;
  refuse   a command Tau must refuse with an error and no verdict;
  witness  `solve` with free functions: the printed ones are substituted back by
           check_witness.sh, which asks Tau whether the formula then holds;
  none     `solve` of a sentence with no solution.
Every case carries a one-line comment: what it checks, and how the expected
answer was obtained.
"""

import re
import time

import oracle as O
import tauparse as P

COST_LIMIT = 4000000

CRASH = 'Assertion|Segmentation|terminate called|Aborted|UNKNOWN'


class Case:
    def __init__(self, group, slug, kind, cmd, comment, expect=None, how=None,
                 timeout=60, extra=None):
        self.group = group
        self.slug = slug
        self.kind = kind
        self.cmd = cmd
        self.comment = comment
        self.expect = expect
        self.how = how
        self.timeout = timeout
        self.extra = extra or {}


class Registry:
    def __init__(self):
        self.cases = []
        self.names = set()
        self.stats = {}

    def _add(self, case):
        name = 'so_indep_%s-%s' % (case.group, case.slug)
        if name in self.names:
            raise ValueError('duplicate case name %s' % name)
        self.names.add(name)
        case.name = name
        self.cases.append(case)
        return case

    def verdict(self, group, slug, text, comment, doc=None, verb='sat',
                timeout=60, how=None, expect=None, annotate=True, literal_order=False):
        """The oracle decides a closed sentence unless the caller supplies
        an independent answer in `expect` and its source in `how`.
        When `doc` is given, the answer must agree with it."""
        if expect is None:
            if annotate:
                text = P.annotate(text)
            if not literal_order:
                # <= and < on bv[m] are unsigned comparisons in Tau; a case
                # that means the Boolean order gets it written out
                text = P.rewrite_orders(text)
        try:
            s = P.parse(text, check_order=expect is None)
            if s.free:
                raise ValueError('%s: free variables %s' % (slug, s.free))
        except P.ParseError:
            # A supplied answer can cover streams and temporal operators.
            if expect is None:
                raise
        extra = {}
        if expect is None:
            k = O.cost(s.tree)
            if k > COST_LIMIT:
                raise ValueError('%s: enumeration too large (%d atoms)' % (slug, k))
            t0 = time.time()
            expect = s.decide()
            dt = time.time() - t0
            extra['oracle_text'] = text
            how = how or describe(s)
            self.stats[slug] = dt
        else:
            assert how, 'a supplied answer needs a source'
        if doc is not None and doc != expect:
            raise AssertionError('%s: oracle says %s, the source says %s: %s'
                                 % (slug, expect, doc, text))
        return self._add(Case(group, slug, 'verdict', '%s %s' % (verb, text),
                              comment, expect=expect, how=how, timeout=timeout, extra=extra))

    def refuse(self, group, slug, cmd, comment, why, regex, check=None, timeout=60):
        """`regex` is the text Tau prints; a refusal never contains the word Error.
        `check` is the sentence the oracle side must also reject (as
        ill-typed or open), so the case is not refused by mistake."""
        if check is not None:
            try:
                s = P.parse(check)
                if not s.free:
                    raise AssertionError('%s: the oracle accepts %r' % (slug, check))
            except P.TypeError_:
                pass
        return self._add(Case(group, slug, 'refuse', cmd, comment, how=why,
                              timeout=timeout, extra={'regex': regex}))

    def same(self, group, slug, sides, written, comment, doc, timeout=60):
        """`n (left) <-> (right)` of the two `written` texts. The oracle decides
        the `sides`, which have no types, over sbf, with the functions g and h
        and the elements a and c bound in front of them. Every atomless algebra
        gives the same answer."""
        left, right = sides
        arity = 2 if re.search(r'\bg\([^()]*,', left + right) else 1
        front = '%%s g:bf<sbf>[%d->1] %%s h:bf<sbf>[1->1] %%s a:sbf %%s c:sbf ' % arity
        body = '((%s) <-> (%s))' % sides
        ask = lambda q: P.parse(P.annotate(front % (q, q, q, q) + body)).decide()
        expect = ask('all')
        if expect != doc:
            raise AssertionError('%s: the oracle says %s: %s' % (slug, expect, body))
        if not expect and not ask('ex'):
            raise AssertionError('%s: never the same: %s' % (slug, body))
        return self._add(Case(group, slug, 'same', 'n (%s) <-> (%s)' % written, comment,
                              expect=expect, timeout=timeout,
                              how='answer by quantifier elimination over the atomless sbf'))

    def gone(self, group, slug, text, comment, timeout=60):
        return self._add(Case(group, slug, 'gone', 'qelim ' + text, comment, timeout=timeout,
                              how='no quantifier is left'))

    def witness(self, group, slug, text, comment, timeout=60):
        """`solve` of the phi in `ex f.. phi`, whose front block binds functions
        only: they are free in phi, and `solve` gives their values."""
        text = P.rewrite_orders(P.annotate(text))
        s = P.parse(text)
        expect = s.decide()
        funs, rest = s.front_functions()
        assert funs, slug
        how = describe(s)
        # the formula after the front block, as text
        body, types = matrix_text(text, len(funs))
        cmd = 'solve ' + free_text(body, types)
        if not expect:
            return self._add(Case(group, slug, 'none', cmd, comment,
                                  expect=False, how=how, timeout=timeout))
        spec = []
        for b in funs:
            ft = b.ftype
            spec.append('%s:%d:%s' % (b.name, ft.k, ft.base.render()))
        # the body with the functions free must parse and hold for SOME f
        return self._add(Case(group, slug, 'witness', cmd, comment,
                              expect=True, how=how, timeout=timeout,
                              extra={'spec': ' '.join(spec), 'body': body}))


def matrix_text(text, nfun):
    """The text after its leading `ex f:T` binders (one function each), and the
    list of their functions, each with its type as written."""
    toks = text.strip()
    types = []
    for _ in range(nfun):
        assert toks.startswith('ex '), toks
        toks = toks[3:].lstrip()
        # name
        i = 0
        while toks[i].isalnum():
            i += 1
        name, toks = toks[:i], toks[i:]
        ftype = ''
        if toks.startswith(':'):
            # skip the type: balanced < > and [ ]
            j = 1
            depth = 0
            while j < len(toks):
                c = toks[j]
                if c in '<[':
                    depth += 1
                elif c == ']' or (c == '>' and toks[j - 1] != '-'):
                    depth -= 1
                elif c == ' ' and depth == 0:
                    break
                j += 1
            ftype, toks = toks[1:j], toks[j:]
        assert ftype, text
        types.append((name, ftype))
        toks = toks.lstrip()
    return toks, types


def free_text(body, types):
    """`body` with the type of each function of `types`, which nothing binds in
    it: at the first application of one of one argument, `f:bf<sbf>[1->1](0)`, and
    in an equation of its own, `f:bf<sbf>[2->1] = f`, for more arguments and for
    sbf[n], where the type cannot stand before the parenthesis."""
    front = []
    for name, ftype in types:
        call = re.search(r'(?<![A-Za-z0-9])%s\(' % re.escape(name), body)
        if ftype.startswith('bf') and ftype.endswith('[1->1]') and call:
            at = call.end() - 1
            body = '%s:%s%s' % (body[:at], ftype, body[at:])
        else:
            front.append('(%s:%s = %s)' % (name, ftype, name))
    return ' && '.join(front + ['(%s)' % body]) if front else body


def describe(s):
    tree = s.tree
    if O.is_atomless(tree):
        return 'quantifier elimination over the atomless sbf (oracle.AtomlessEval)'
    algs = []
    for a in O.algebras_of(tree):
        r = a.render()
        if r not in algs:
            algs.append(r)
    return 'enumeration of every element and function over %s' % ', '.join(algs)


# --------------------------------------------------------------------------
# writing the cmake files
# --------------------------------------------------------------------------

HEADER = """#
# {title}
#
# Generated by tests/second_order_oracle/gen_suite.py; do not edit by hand.
# Each expected answer comes from tests/second_order_oracle/oracle.py (an
# enumeration of every element and every Boolean function over small finite
# algebras, or quantifier elimination over the atomless sbf), or from the
# {source}; never from Tau. The comment above each case
# says what it checks and how its answer was obtained.
#

include(add_repl_test)
"""

WITNESS_PREAMBLE = """
set(_so_indep_witness "${CMAKE_SOURCE_DIR}/tests/second_order_oracle/check_witness.sh")
"""


def cmake_quote(s):
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('$', '\\$')


def emit_case(c):
    lines = []
    comment = c.comment.rstrip('.')
    if c.how:
        comment += '; answer by ' + c.how if c.kind in ('verdict', 'none', 'witness') \
            else '; ' + c.how
    lines.append('# ' + comment)
    short = c.name[len('so_indep_'):]
    if c.kind == 'verdict':
        lines.append('add_repl_test(%s' % c.name)
        lines.append('\t"%s"' % cmake_quote(c.cmd))
        # the self-check of a T plays it, and what no run takes has its verdict alone
        lines.append('\t": %s" NO_TRACE TIMEOUT %d%s)' % ('T' if c.expect else 'F', c.timeout,
            ' ENV TAU_LTL_SELF_CHECK_STEPS=0' if c.extra.get('no_run') else ''))
    elif c.kind == 'none':
        lines.append('add_repl_test(%s' % c.name)
        lines.append('\t"%s"' % cmake_quote(c.cmd))
        lines.append('\t"no solution" NO_TRACE TIMEOUT %d)' % c.timeout)
    elif c.kind == 'same' and c.expect:
        lines.append('add_repl_test(%s' % c.name)
        lines.append('\t"%s"' % cmake_quote(c.cmd))
        lines.append('\t"%%1: T[\\r\\n]" NO_TRACE TIMEOUT %d)' % c.timeout)
    elif c.kind in ('same', 'gone'):
        lines.append('add_repl_test(%s' % c.name)
        lines.append('\t"%s"' % cmake_quote(c.cmd))
        lines.append('\t"%%1: " NO_TRACE TIMEOUT %d' % c.timeout)
        lines.append('\tFAIL_REGEX "%s(ex|all|fex|fall) b|Error|%s")' % (
            '%1: [TF][\\r\\n]|' if c.kind == 'same' else '', CRASH))
    elif c.kind == 'refuse':
        lines.append('add_repl_test(%s' % c.name)
        lines.append('\t"%s"' % cmake_quote(c.cmd))
        lines.append('\t"%s" NO_TRACE TIMEOUT %d' % (c.extra['regex'], c.timeout))
        lines.append('\tFAIL_REGEX "%%[0-9]+: [TF]|: [TF][\\r\\n]|Syntax Error|%s")' % CRASH)
    elif c.kind == 'witness':
        for part in (c.cmd, c.extra['body'], c.extra['spec']):
            assert not any(ch in part for ch in '"$\\`'), part
        lines.append('if(NOT CMAKE_HOST_WIN32)')
        lines.append('\tadd_raw_repl_test(%s' % c.name)
        lines.append('\t\t"bash ${_so_indep_witness} \\"${TAU_RUN}\\" \\"%s\\" \\"%s\\" \\"%s\\""'
                     % (c.cmd[len('solve '):], c.extra['body'], c.extra['spec']))
        lines.append('\t\t"witness checked" FAIL_REGEX "WITNESS CHECK FAILED|%s" TIMEOUT %d)'
                     % (CRASH, c.timeout))
        lines.append('endif()')
    else:
        raise ValueError(c.kind)
    return '\n'.join(lines)


def write_group(path, title, cases):
    source = ('specification' if any(c.how == 'specification' for c in cases)
              else 'proof named in the comment')
    out = [HEADER.format(title=title, source=source)]
    if any(c.kind == 'witness' for c in cases):
        out.append(WITNESS_PREAMBLE)
    section = None
    for c in cases:
        if c.extra.get('section') and c.extra['section'] != section:
            section = c.extra['section']
            out.append('\n# --- %s\n' % section)
        out.append('')
        out.append(emit_case(c))
    with open(path, 'w') as fh:
        fh.write('\n'.join(out).rstrip() + '\n')
