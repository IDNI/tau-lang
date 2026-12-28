#!/usr/bin/env python3
"""The answers of examples/ask_check_again without Tau.

  python3 play_example.py        exit code 0 when all of them are confirmed

agent.tau is read as text and played by the few rules below. Each statement of
it is `condition -> equations`, and at every step one condition holds, so its
equations give the outputs. Strings that the program does not name are
interchangeable, and a step reads at most three of them (the task kept, the task
and the reply that arrive), so with the four named strings and three more every
kind of step is met. The search goes over all states that can be reached: a
statement of properties.txt that holds at each of their steps holds in every
infinite run, and one that fails has a run that breaks it.
"""
import contextlib
import io
import itertools
import os
import re
import sys

EXAMPLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..',
                       'examples', 'ask_check_again')
sys.path.insert(0, EXAMPLE)
sys.dont_write_bytecode = True
sys.path.insert(1, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from oracle_common.syntax import chain
import check  # noqa: E402  reads the files
import host   # noqa: E402  the loop, the model and the checker

TOKEN = re.compile(r'''\s*(?:
    \{\s*"(?P<str>(?:[^"]|"")*)"\s*\}:str | \{\s*(?P<num>\d+)\s*\}:bv\[2\]
  | (?P<at>[a-z]+\[(?:t(?:-\d+)?|\d+)\]) | \[t\s*>\s*(?P<after>\d+)\]
  | (?P<bit>[01])\b | (?P<always>always)\b
  | (?P<op><->|->|&&|\|\||!=|=|\+|\(|\)|\.))''', re.X)
LEVELS = tuple({op: op} for op in ('<->', '->', '||', '&&'))
INPUTS = ('task', 'arrives', 'reply', 'passed')
OUTPUTS = ('send', 'about', 'instead', 'shown', 'answer', 'kept', 'tries')
STRINGS = ('', 'ask', 'again', 'sorry', 'one', 'two', 'three')


def parse(text):
    """The statements of the text, each (whether it says always, its formula as
    nested tuples)."""
    tokens, pos = [], 0
    while text[pos:].strip():
        m = TOKEN.match(text, pos)
        assert m, text[pos:]
        tokens.append((m.lastgroup, m[m.lastgroup]))
        pos = m.end()

    def op(*names):
        if tokens and tokens[0][0] == 'op' and tokens[0][1] in names:
            return tokens.pop(0)[1]

    def term():
        kind, text = tokens.pop(0)
        if kind == 'at':
            name, at = text[:-1].split('[')
            t = ('at', name, 't' if at[0] == 't' else '0',
                 int(at[2:] or 0) if at[0] == 't' else int(at))
        else:
            assert kind in ('str', 'num', 'bit'), text
            t = ('is', text.replace('""', '"') if kind == 'str' else int(text))
        return ('+', t, term()) if op('+') else t

    def formula():
        return chain(lambda: tokens[0][1] if tokens and tokens[0][0] == 'op' else None,
                     lambda: tokens.pop(0), primary, LEVELS, right=True)

    def primary():
        if op('('):
            a = formula()
            assert op(')')
            return a
        if tokens[0][0] == 'after':
            return ('after', int(tokens.pop(0)[1]))
        a = term()
        return (op('=', '!='), a, term())

    out = []
    while tokens:
        always = tokens[0][0] == 'always'
        if always:
            tokens.pop(0)
        out.append((always, formula()))
        op('.')
    return out


def source(f):
    """A term or a formula as a Python expression over a run, a list of steps,
    and the number t of a step. What follows a guard [t > n] may read n steps
    back: `and` and `or` ask their right side only when it counts."""
    kind = f[0]
    if kind == 'at':
        return 'run[%s%d][%r]' % ('t - ' if f[2] == 't' else '', f[3], f[1])
    if kind == 'is':
        return repr(f[1])
    if kind == 'after':
        return '(t > %d)' % f[1]
    return {'&&': '(%s and %s)', '||': '(%s or %s)', '->': '(not %s or %s)',
            '=': '(%s == %s)', '<->': '(%s == %s)', '!=': '(%s != %s)',
            '+': '((%s + %s) %% 4)'}[kind] % (source(f[1]), source(f[2]))


def function(f):
    return eval('lambda run, t: ' + source(f))


def equations(f):
    if f[0] == '&&':
        return equations(f[1]) + equations(f[2])
    assert f[0] == '=' and f[1][0] == 'at' and f[1][2:] in (('t', 0), ('0', 0))
    return [(f[1][1], function(f[2]))]


def rule(always, f):
    """A statement of agent.tau: whether it says always, its condition and the
    term of each output."""
    assert f[0] == '->'
    terms = dict(equations(f[2]))
    assert sorted(terms) == sorted(OUTPUTS), terms
    return always, function(f[1]), terms


def respond(rules, run):
    """Puts the outputs into the last step of the run."""
    t = len(run) - 1
    now = [terms for always, holds, terms in rules
           if (always or t == 0) and holds(run, t)]
    assert len(now) == 1, now
    for name, term in now[0].items():
        run[t][name] = term(run, t)


def broken(rules, statements):
    """The names of the statements that fail at some step of some run. A state is
    what the next step reads: the task kept, the prompts sent, and for the
    statements that look further back the arrivals before."""
    inputs = [dict(zip(INPUTS, v)) for v in
              itertools.product(STRINGS, (0, 1), STRINGS, (0, 1))]
    seen, todo, out = set(), [()], set()
    while todo:
        past = todo.pop()
        for given in inputs:
            # four steps stand for any number: no guard reads beyond [t > 2]
            run = [dict(s) for s in past[-3:]] + [dict(given)]
            respond(rules, run)
            out |= {name for name, f in statements.items()
                    if name not in out and not f(run, len(run) - 1)}
            state = (len(run), run[-1]['kept'], run[-1]['tries'],
                     tuple(s['arrives'] for s in run[-3:]))
            if state not in seen:
                seen.add(state)
                todo.append(run)
    return out


class Reference:
    """The program in the place of host.Program."""

    def __init__(self, command):
        self.rules, self.run = RULES, []

    def step(self, t, inputs, outputs):
        self.run.append({
            name: host.text_of(v) if name in ('task', 'reply') else int(v)
            for name, v in inputs.items()})
        respond(self.rules, self.run)
        return {name: host.literal(v) if isinstance(v, str) else str(v)
                for name, v in self.run[t].items() if name in outputs}

    def end(self):
        pass


RULES = [rule(*s) for s in
         parse(' '.join(l for l in check.read('agent.tau') if ':=' not in l))]


def main():
    wrong, answers, statements = 0, {}, {}
    for line in filter(None, check.read('properties.txt')):
        name, answers[name], formula = line.split(None, 2)
        [(always, f)] = parse(formula)
        assert always
        statements[name] = function(f)
    failing = broken(RULES, statements)
    for name, answer in answers.items():
        got = 'F' if name in failing else 'T'
        wrong += got != answer
        print('%-8s %s' % (name, got if got == answer
                           else '%s, but %s is written' % (got, answer)))
    shown = io.StringIO()
    host.Program, sys.argv = Reference, ['host.py', 'reference']
    with contextlib.redirect_stdout(shown):
        host.main()
    with open(os.path.join(EXAMPLE, 'expected.txt')) as f:
        same = shown.getvalue() == f.read()
    wrong += not same
    print('the run  %s' % ('as expected' if same else shown.getvalue()))
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    main()
