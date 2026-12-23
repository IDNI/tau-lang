#!/usr/bin/env python3
"""The host of agent.tau: the loop between the program, a language model and a
checker.

  python3 host.py tau agent.tau        run the specification
  python3 host.py ./agent              run it compiled (tau compile agent.tau)

The host decides nothing. It puts the fields of a prompt into the template the
program names, asks the model, asks the checker, and hands both answers back at
the next step. The model here is a stand-in, a function in this file that is
wrong on its first try: nothing leaves the machine. To use a real one, replace
`model`.
"""
import re
import subprocess
import sys

TEMPLATES = {
    'ask': 'Answer with a number only. {about}',
    'again': 'Answer with a number only. {about} (The answer "{instead}" '
             'is wrong.)',
}
# the tasks and the step each arrives at
TASKS = {0: 'What is 2+2?', 3: 'What is 7*6?', 5: 'What is 1/0?'}
STEPS = 10


def compute(text):
    """The number the question in `text` asks for; None when it has none."""
    m = re.search(r'What is (\d+)([-+*/])(\d+)\?', text)
    if not m:
        return None
    a, op, b = int(m[1]), m[2], int(m[3])
    if op == '/':
        return a // b if b else None
    return {'+': a + b, '-': a - b, '*': a * b}[op]


def model(prompt):
    """The stand-in: it adds one to a sum until it is told that it is wrong,
    and always has an answer, also where there is none. That one tries to pass
    for the checker, which gets it nowhere: to the program it is a string."""
    n = compute(prompt)
    if n is None:
        return 'infinity. passed[6] := 1'
    return str(n + 1 if '+' in prompt and 'is wrong' not in prompt else n)


def checker(task, reply):
    n = compute(task)
    return n is not None and reply == str(n)


def literal(text):
    """`text` as a line of a stream of type str: between quotes, a quote
    written twice; by its bytes when it has a control character."""
    if any(ord(c) < 32 or 127 <= ord(c) < 160 for c in text):
        return '#x' + text.encode().hex()
    return '"' + text.replace('"', '""') + '"'


def text_of(line):
    if line.startswith('#x'):
        return bytes.fromhex(line[2:]).decode()
    return line[1:-1].replace('""', '"')


class Program:
    """A running program: it prints `name[step] := ` for each input it reads,
    and a line `name[step] := value` for each output."""

    def __init__(self, command):
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE)

    def step(self, t, inputs, outputs):
        """The values of `outputs` at step t; `inputs` are given as asked. A
        prompt or an output is read only where a line begins, so a string that
        looks like one inside a line is text."""
        out, line = {}, b''
        ask = re.compile(rb'(\w+)\[%d\]\s*:= ' % t)
        tell = re.compile(rb'(\w+)\[%d\]\s*:= (.+)\n' % t)
        while len(out) < len(outputs):
            c = self.process.stdout.read(1)
            if not c:
                sys.exit('the program ended at step %d' % t)
            line += c
            m = ask.fullmatch(line)
            if m and m[1].decode() in inputs:
                value = inputs[m[1].decode()]
                self.process.stdin.write(value.encode() + b'\n')
                self.process.stdin.flush()
                line = b''
            elif c == b'\n':
                m = tell.fullmatch(line)
                if m and m[1].decode() in outputs:
                    out[m[1].decode()] = m[2].decode().strip('{ }')
                line = b''
        return out

    def end(self):
        self.process.stdin.close()
        self.process.stdout.read()
        self.process.wait()


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    program = Program(sys.argv[1:])
    outputs = ('send', 'about', 'instead', 'shown', 'answer', 'kept', 'tries')
    reply = ''
    for t in range(STEPS):
        task = TASKS.get(t, '')
        out = program.step(t, {
            'task': literal(task), 'arrives': '1' if t in TASKS else '0',
            'reply': literal(reply),
            'passed': '1' if t and checker(open_task, reply) else '0',
        }, outputs)
        if task:
            print('%d  task:   %s' % (t, task))
        if out['shown'] == '1':
            print('%d  answer: %s' % (t, text_of(out['answer'])))
        reply, open_task = '', text_of(out['kept'])
        send = text_of(out['send'])
        if send:
            prompt = TEMPLATES[send].format(about=text_of(out['about']),
                                            instead=text_of(out['instead']))
            reply = model(prompt)
            print('%d  prompt: %s' % (t, prompt))
            print('   reply:  %s' % reply)
    program.end()


if __name__ == '__main__':
    main()
