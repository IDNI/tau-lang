"""Tuple trees and Tau spelling. Each reader chooses its grammar and node tags."""

BOOLOP = {'and': '&&', 'or': '||', 'imp': '->', 'iff': '<->', 'xor': '^^'}
SPELL = {
    'G': ['always', 'G', '[]'], 'F': ['sometimes', 'F', '<>'],
    'U': ['until', 'U'], 'R': ['release', 'R'], 'W': ['weak_until', 'W'],
    'S': ['since', 'S'], 'Tr': ['trigger', 'T'], 'O': ['once', 'O'],
    'H': ['historically', 'H'],
}
WORDS = {s: op for op in ('G', 'F', 'O', 'H') for s in SPELL[op]}
BWORDS = {s: op for op in ('U', 'R', 'W', 'S', 'Tr') for s in SPELL[op]}
TERM_LEVELS = ({'|': '|'}, {'^': '^'}, {'&': '&'})


def stream(name, offset):
    return f'{name}[t{offset:+d}]' if offset else f'{name}[t]'


def walk(x, children=None, *, post=False):
    """Visit each occurrence. By default descend into all tuples and lists,
    including argument and binder lists whose first entry is itself a node."""
    if children is None and not isinstance(x, (tuple, list)):
        return
    if not post:
        yield x
    for child in (x if children is None else children(x)):
        yield from walk(child, children, post=post)
    if post:
        yield x


def fold(op, items):
    tree = items[0]
    for item in items[1:]:
        tree = (op, tree, item)
    return tree


class Tokens:
    """A token cursor. The reader's regex includes leading space outside group 1."""
    def __init__(self, text, pattern, error=ValueError, *, end=None, skip=None):
        self.toks, self.ends = [], []
        self.i, self.error, self.end = 0, error, end
        text = text.rstrip()
        pos = 0
        while pos < len(text):
            m = pattern.match(text, pos)
            if not m:
                raise error('bad character at %d: %r' % (pos, text[pos:pos + 10]))
            if m[1] != skip:
                self.toks.append(m[1])
                self.ends.append(m.end(1))
            pos = m.end()

    def peek(self, offset=0):
        i = self.i + offset
        return self.toks[i] if i < len(self.toks) else self.end

    def take(self, want=None):
        tok = self.peek()
        if tok is None:
            raise self.error('unexpected end')
        if want is not None and tok != want:
            raise self.error('expected %r, got %r at token %d' % (want, tok, self.i))
        self.i += 1
        return tok


def chain(peek, take, primary, levels, *, right=False):
    """Infix levels, loosest first. Each maps tokens to tags."""
    if not levels:
        return primary()
    ops, rest = levels[0], levels[1:]
    left = chain(peek, take, primary, rest, right=right)
    while (op := peek()) in ops:
        take()
        if right:
            return (ops[op], left, chain(peek, take, primary, levels, right=True))
        left = (ops[op], left, chain(peek, take, primary, rest))
    return left
