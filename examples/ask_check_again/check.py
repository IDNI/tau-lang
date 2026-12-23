#!/usr/bin/env python3
"""Asks Tau whether agent.tau can be run at all and whether each statement of
properties.txt is true of it, and compares with the answers written there.

  python3 check.py [TAU [NAME...]]     TAU: the command, `tau` by default
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def read(name):
    """The lines of a file without their comments; a `#` in a constant is none."""
    with open(os.path.join(HERE, name)) as f:
        return [re.sub(r'("[^"]*"|\{\s*#[^{}]*\})|#.*',
                       lambda m: m[1] or '', line).strip() for line in f]


def agent():
    """The declarations of agent.tau and its statements as one formula."""
    lines = [l for l in read('agent.tau') if l]
    streams = [l for l in lines if ':=' in l]
    text = ' '.join(l for l in lines if ':=' not in l)
    # a statement ends at a dot before a blank that no quotes hold
    statements = re.findall(r'(?:"[^"]*"|[^".]|\.(?!\s|$))+', text)
    return streams, ' && '.join(
        '(%s)' % s.strip() for s in statements if s.strip())


def main():
    tau = sys.argv[1] if len(sys.argv) > 1 else 'tau'
    streams, spec = agent()
    asked = [('real', 'T', 'realizable ' + spec)]
    for line in filter(None, read('properties.txt')):
        name, answer, formula = line.split(None, 2)
        asked.append((name, answer, 'valid (%s) -> (%s)' % (spec, formula)))
    wrong = 0
    for name, answer, command in asked:
        if sys.argv[2:] and name not in sys.argv[2:]:
            continue
        run = subprocess.run([tau, '-e', '. '.join(streams + [command])],
                             capture_output=True, text=True)
        verdict = re.findall(r'^%\d+: ([TF])$', run.stdout, re.M)
        got = verdict[-1] if verdict else 'no answer: ' + run.stdout.strip()
        wrong += got != answer
        print('%-8s %s%s' % (name, got, '' if got == answer
                             else '   but it is ' + answer), flush=True)
    sys.exit(1 if wrong else 0)


if __name__ == '__main__':
    main()
