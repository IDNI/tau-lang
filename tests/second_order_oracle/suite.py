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

from dataclasses import dataclass, field
import re
import time

import oracle as O
import tauparse as P
from oracle_common.repl import CRASH, quote, repl_test

COST_LIMIT = 4000000


@dataclass
class Case:
    name: str
    kind: str
    cmd: str
    comment: str
    expect: bool = None
    how: str = None
    timeout: int = 60
    section: str = None
    extra: dict = field(default_factory=dict)


class Registry:
    def __init__(self, group):
        self.group = group
        self.section = None
        self.cases = []
        self.names = set()
        self.stats = {}

    def _add(self, slug, kind, cmd, comment, **options):
        name = 'so_indep_%s-%s' % (self.group, slug)
        if name in self.names:
            raise ValueError('duplicate case name %s' % name)
        self.names.add(name)
        case = Case(name, kind, cmd, comment, section=self.section, **options)
        self.cases.append(case)
        return case

    def verdict(self, slug, text, comment, doc=None, verb='sat', timeout=60,
                how=None, expect=None, annotate=True, literal=False, specified=False):
        """The oracle decides a closed sentence unless the caller supplies
        an independent answer in `expect` and its source in `how`.
        When `doc` is given, the answer must agree with it."""
        if specified:
            expect, how = doc, 'specification'
        if expect is None:
            if annotate:
                text = P.annotate(text)
            if not literal:
                # <= and < on bv[m] are unsigned comparisons in Tau; a case
                # that means the Boolean order gets it written out
                text = P.rewrite_orders(text)
        try:
            s = P.parse(text)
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
        return self._add(slug, 'verdict', '%s %s' % (verb, text), comment, expect=expect,
                         how=how, timeout=timeout, extra=extra)

    def refuse(self, slug, cmd, comment, why, regex, check=None, timeout=60):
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
        return self._add(slug, 'refuse', cmd, comment, how=why, timeout=timeout,
                         extra={'regex': regex})

    def same(self, slug, sides, written, comment, doc, timeout=60):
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
        return self._add(slug, 'same', 'n (%s) <-> (%s)' % written, comment, expect=expect,
                         timeout=timeout, how='answer by quantifier elimination over the atomless sbf')

    def gone(self, slug, text, comment, timeout=60):
        return self._add(slug, 'gone', 'qelim ' + text, comment, timeout=timeout,
                         how='no quantifier is left')

    def witness(self, slug, text, comment, timeout=60):
        """`solve` of the phi in `ex f.. phi`, whose front block binds functions
        only: they are free in phi, and `solve` gives their values."""
        text = P.rewrite_orders(P.annotate(text))
        s = P.parse(text)
        expect = s.decide()
        funs, body = s.front_functions()
        assert funs, slug
        how = describe(s)
        # Keep each type exactly as written, even for nested function types.
        types = [(b.name, text[b.tok_end + 1:b.type_end]) for b in funs]
        assert all(t for _, t in types), text
        cmd = 'solve ' + free_text(body, types)
        spec = ' '.join('%s:%d:%s' % (b.name, b.ftype.k, b.ftype.base.render()) for b in funs)
        # the body with the functions free must parse and hold for SOME f
        return self._add(slug, 'witness' if expect else 'none', cmd, comment, expect=expect,
                         how=how, timeout=timeout, extra={'spec': spec, 'body': body})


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
    algs = dict.fromkeys(a.render() for a in O.algebras_of(tree))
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


def emit_case(c):
    lines = []
    comment = c.comment.rstrip('.')
    if c.how:
        comment += '; answer by ' + c.how if c.kind in ('verdict', 'none', 'witness') \
            else '; ' + c.how
    lines.append('# ' + comment)
    opts = f' NO_TRACE TIMEOUT {c.timeout}'
    if c.kind == 'verdict':
        regex = ': T' if c.expect else ': F'
        # the self-check of a T plays it, and what no run takes has its verdict alone
        if c.extra.get('no_run'):
            opts += ' ENV TAU_LTL_SELF_CHECK_STEPS=0'
    elif c.kind == 'none':
        regex = 'no solution'
    elif c.kind == 'same' and c.expect:
        regex = r'%1: T[\r\n]'
    elif c.kind in ('same', 'gone'):
        regex = '%1: '
        bad = r'%1: [TF][\r\n]|' if c.kind == 'same' else ''
        opts += f'\n\tFAIL_REGEX "{bad}(ex|all|fex|fall) b|Error|{CRASH}"'
    elif c.kind == 'refuse':
        regex = c.extra['regex']
        opts += f'\n\tFAIL_REGEX "%[0-9]+: [TF]|: [TF][\\r\\n]|Syntax Error|{CRASH}"'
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
        return '\n'.join(lines)
    else:
        raise ValueError(c.kind)
    lines.append(repl_test(c.name, quote(c.cmd), regex, opts))
    return '\n'.join(lines)


def write_group(title, cases):
    source = ('specification' if any(c.how == 'specification' for c in cases)
              else 'proof named in the comment')
    out = [HEADER.format(title=title, source=source)]
    if any(c.kind == 'witness' for c in cases):
        out.append(WITNESS_PREAMBLE)
    section = None
    for c in cases:
        if c.section and c.section != section:
            section = c.section
            out.append('\n# --- %s\n' % section)
        out.append('')
        out.append(emit_case(c))
    return '\n'.join(out).rstrip() + '\n'
