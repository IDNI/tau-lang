"""Write the independent suites. The callers supply every answer and reason."""

import argparse
from pathlib import Path
from tempfile import TemporaryDirectory

COMMANDS = Path(__file__).resolve().parents[1] / 'repl' / 'commands'
CRASH = 'Assertion|Segmentation|terminate called|Aborted|UNKNOWN'


def filename(suite, group=''):
    suffix = '_' + group if group else ''
    return f'test_repl-{suite}_independent{suffix}.cmake'


def write(path, body, check=False, same=''):
    """Return a process status. Checking never creates, replaces or deletes a file."""
    path = Path(path)
    data = body.encode('utf-8')
    if not check:
        # Publish a complete file in one rename without borrowing a .new name.
        with TemporaryDirectory(dir=path.parent) as tmp:
            out = Path(tmp) / path.name
            out.write_bytes(data)
            out.replace(path)
    elif not path.exists() or path.read_bytes() != data:
        print('DIFFERS:', path)
        return 1
    elif same:
        print(same)
    return 0


def groups(suite, description, entries, render, unit):
    """Render selected (name, builder, title) entries in declaration order."""
    parser = argparse.ArgumentParser(description=description, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check', action='store_true', help='compare with the files, write nothing')
    parser.add_argument('group', nargs='*', help='only these groups')
    args = parser.parse_args()
    unknown = set(args.group) - {name for name, _, _ in entries}
    if unknown:
        raise SystemExit('no such group: ' + ', '.join(sorted(unknown)))
    failed = total = 0
    for name, build, title in entries:
        if args.group and name not in args.group:
            continue
        body, count = render(name, build, title)
        failed |= write(COMMANDS / filename(suite, name), body, args.check)
        total += count
    print('total', total, unit)
    return failed


def begin_at(rng, seed, words):
    """Put `rng` where the numbers of `seed` stand after `words` numbers of 32 bits. A family
    of draws that begins at a place of its own moves none of those after it."""
    rng.seed(seed)
    if words:
        rng.getrandbits(32 * words)


class Quota:
    """Count rows in draw order, stopping when both verdicts have enough."""
    def __init__(self, each, negatives=None):
        self.target = {True: each, False: each if negatives is None else negatives}
        self.count = {True: 0, False: 0}

    def attempts(self, limit=None):
        n = 0
        while self.count != self.target:
            if n == limit:
                raise AssertionError(f'not enough cases after {n} attempts: {self.count}')
            n += 1
            yield n

    def take(self, answer):
        """One-based number for this verdict, or zero when already full."""
        if self.count[answer] == self.target[answer]:
            return 0
        self.count[answer] += 1
        return self.count[answer]


def balanced(make, count, limit=None):
    """Select rows by their supplied verdict. By default take distinct cases
    split evenly, otherwise allow repeats up to the per-verdict quota."""
    quota = Quota((count + 1) // 2, count // 2) if limit is None else Quota(limit)
    seen, out = set(), []
    while len(out) < count:
        row = make()
        if row is None:
            continue
        if limit is None:
            key = str(row[0])
            if key in seen:
                continue
            seen.add(key)
        if quota.take(row[1]):
            out.append(row)
    return out


def quote(s):
    """Inside a double-quoted CMake argument."""
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('$', '\\$')


def rx(text):
    """Literal output as a CMake regex, before the CMake string is quoted."""
    return ''.join('\\' + c if c in '[]^\\' else '[%s]' % c if c in '.*+?$|(){}' else c
                   for c in text)


def repl_test(name, command, regex, options):
    """A command and a match, already escaped for their respective readers."""
    return f'add_repl_test({name}\n\t"{command}"\n\t"{regex}"{options})'


def multiline_test(name, regex, stdin, options):
    """Like repl_test, with each suite's own escaping of stdin line endings."""
    return f'add_multiline_repl_test({name}\n\t"{regex}"\n\tSTDIN "{stdin}"{options})'


def verdict_case(name, command, answer, requires, before=''):
    """One history entry, requiring its verdict and excluding the opposite."""
    yes, no = ('T', 'F') if answer else ('F', 'T')
    return repl_test(name, command, before + f'%1: {yes}[\\r\\n]',
                     f' FAIL_REGEX "%1: {no}[\\r\\n]|UNKNOWN|Error" NO_TRACE REQUIRES {requires}')
