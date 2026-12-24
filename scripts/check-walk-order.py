#!/usr/bin/env python3
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Checks that nothing new in src can make an answer depend on the run it is in.

Usage: python3 -I scripts/check-walk-order.py TREE [--list]
Read-only, standard library only, no compiler. Exit 1 on any difference.

The same program and inputs give the same answer in every run
(docs/design/same_answer.md). This lists the places of src where that can
break, and compares them with tests/lint/walk_order.txt, which gives the
reason why each one there is harmless:
  ADDR     a walk over a set or map ordered or hashed by an address, or a sort
           of a list of nodes without a comparator
  HASH     a walk over an unordered container with another key: its order is
           the one of the standard library
  COUNTER  a number of the process or the thread that is counted up
  CLOCK    a reading of the time
  RANDOM   a source of random numbers, a process or a thread id
  STDHASH  std::hash of a string, which differs between standard libraries
A new place fails: walk in an order the program gives (subtree_set, a vector
in the order of the formula, a sort), or add its row with the reason. A row
whose place is gone fails too: delete it.

It reads the text alone. A name is looked up in the file and in those of the
same stem, a function everywhere, so it lists some walks over vectors too, and
it does not see a walk by an algorithm that takes the container whole.
CLOCK, RANDOM and STDHASH have one row for a file.
--list prints the places, each as a row with an empty reason.
"""

import collections
import os
import re
import sys

BASELINE = "tests/lint/walk_order.txt"

SOURCES = [
    ("CLOCK", re.compile(r"\b(?:\w+_)?clock::now\s*\(")),
    ("RANDOM", re.compile(
        r"\brandom_device\b|\bmt19937\w*\s+\w|\bs?rand\s*\(|\bgetpid\s*\("
        r"|\bthis_thread::get_id\b")),
    ("STDHASH", re.compile(r"\bstd::hash\s*<\s*std::string(?:_view)?\s*>")),
]

# a number that lives as long as the process or the thread, and its counting up
GLOBAL = re.compile(
    r"^[ \t]*(?:(?:static|inline|thread_local|constinit)\s+)+"
    r"(?:std::atomic\s*<\s*)?"
    r"(?:std::)?(?:size_t|u?int(?:_t|(?:8|16|32|64)_t)?|unsigned|long)\s*>?"
    r"\s+(\w+)\s*(?:=[^;]*|\{[^;]*\}\s*)?;", re.M)
COUNTED = re.compile(
    r"\+\+\s*(?:\w+(?:::|\.|->))*(\w+)|(\w+)\s*(?:\+\+|\+=)"
    r"|(\w+)\.fetch_add\b")

# kinds with one row for a file, however many places it has
OF_FILE = {"CLOCK", "RANDOM", "STDHASH"}

CONTAINER = re.compile(
    r"\b(?:std::|ankerl::unordered_dense::)?"
    r"((?:unordered_)?(?:multi)?(?:set|map)|subtree_unordered_(?:set|map)"
    r"|subtree_pair_unordered_map)\s*<")
ADDRESS = re.compile(
    r"\b(?:tref|htref|trefs|const\s+void|sp|bintree)\b|\*")


# after a digit or a letter a `'` separates thousands or starts no character
NO_CODE = re.compile(
    r"//[^\n]*|/\*.*?\*/"
    r"|\bu?8?R\"(?P<end>[^\s()\\]{0,16})\(.*?\)(?P=end)\""
    r"|\"(?:\\.|[^\"\\\n])*\"|(?<!\w)'(?:\\.|[^'\\\n])+'", re.S)


def stripped(s):
    """The text with comments, strings and characters blanked, its lines kept."""
    return NO_CODE.sub(
        lambda m: re.sub(r"[^\n]", " ", m.group()), s)


def closing(s, i):
    """Where the `<` at i closes; -1 where it is no template bracket."""
    depth = 0
    while i < len(s):
        c = s[i]
        if c == "<":
            depth += 1
        elif c == ">" and s[i - 1] != "-":
            depth -= 1
            if not depth:
                return i
        elif c in ";{":
            return -1
        i += 1
    return -1


def arguments(t):
    out, depth, cur = [], 0, ""
    for c in t:
        if c in "<([":
            depth += 1
        elif c in ">)]":
            depth -= 1
        if c == "," and not depth:
            out.append(cur.strip())
            cur = ""
        else:
            cur += c
    out.append(cur.strip())
    return out


def order_of(name, args):
    """What the order of a container follows; None when it is the content."""
    if name.startswith("subtree_"):
        return "HASH"
    own_order = len(args) > (1 if name.endswith("set") else 2)
    if ADDRESS.search(args[0]):
        if not own_order:
            return "ADDR"
        return "HASH" if name.startswith("unordered") else None
    return "HASH" if name.startswith("unordered") else None


def stem(f):
    return re.sub(r"\.tmpl(\.\w+)?\.h$|\.(h|cpp)$", "", f)


class Names:
    """The names declared with a container that has no order of its own."""

    DECLARED = re.compile(
        r"\s*(?:const\b)?\s*[&*]*\s*(?:const\b)?\s*"
        r"(\w+(?:::\w+|<[\w, .]*>::\w+)*)\s*([;={(,)\[:]|$)")
    BY_CALL = re.compile(
        r"\bauto\s*[&*]*\s*(\w+)\s*=\s*[\w:.<>\->]*?(\w+)\s*(?:<[\w, .]*>)?\s*\(")

    def __init__(self, text):
        self.by_stem = collections.defaultdict(dict)
        self.at = collections.defaultdict(set)
        self.functions, self.members, alias = {}, {}, {}
        for _ in range(2):  # a file may use an alias of a later one
            for f, s in text.items():
                for m in CONTAINER.finditer(s):
                    j = closing(s, m.end() - 1)
                    if j < 0:
                        continue
                    kind = order_of(m.group(1), arguments(s[m.end():j]))
                    if not kind:
                        continue
                    a = re.search(r"using\s+(\w+)\s*=\s*(?:typename\s+)?$",
                                  s[max(0, m.start() - 80):m.start()])
                    if a:
                        alias[a.group(1)] = kind
                    else:
                        self._declare(f, s, j + 1, kind)
            of_alias = re.compile(r"\b(" + "|".join(map(re.escape, alias))
                                  + r")\b(?:<[\w, .]*>)?(?!\s*=)")
            for f, s in text.items():
                for m in of_alias.finditer(s) if alias else ():
                    self._declare(f, s, m.end(), alias[m.group(1)])
                for m in self.BY_CALL.finditer(s):
                    if m.group(2) in self.functions:
                        self.by_stem[stem(f)][m.group(1)] = \
                            self.functions[m.group(2)]

    def _declare(self, f, s, end, kind):
        m = self.DECLARED.match(s, end)
        if not m:
            return
        name = m.group(1).split("::")[-1]
        self.by_stem[stem(f)][name] = kind
        self.at[f].add(m.end(1) - len(name))
        if m.group(2) == "(":
            self.functions[name] = kind
        elif name.endswith("_"):
            self.members[name] = kind

    def kind(self, f, s, name, before):
        """The kind of the container `name` is at the place `before`.

        The last declaration of the name above that place decides, where it
        spells its type; else any declaration of the name does.
        """
        kind = (self.by_stem[stem(f)].get(name) or self.members.get(name)
                or self.functions.get(name))
        if not kind:
            return None
        last = None
        for m in re.finditer(
                r"(\w+|>)(?:\s*[&*]+\s*|\s+)(?:const\s+)?(" + name
                + r")\s*[;={(,)\[:]", s[:before]):
            if m.group(1) not in ("return", "else", "case", "in", "co_return"):
                last = m
        if (last and last.group(1) not in ("auto", "const")
                and last.start(2) not in self.at[f]):
            return None
        return kind


NODES = (r"\b(?:trefs|std::vector\s*<(?:[^;{}()<>]|<[^;{}()<>]*>)*"
         r"\bh?trefs?\b(?:[^;{}()<>]|<[^;{}()<>]*>)*>)\s*&{0,2}\s*")
SORT = re.compile(
    r"\b(?:stable_)?sort\s*\(\s*(?:(?:\w+(?:\.|->))*(\w+)\s*(?:\.|->)\s*begin"
    r"\s*\(\s*\)\s*,[^,;()]*\(\s*\)|(?:\w+(?:\.|->))*(\w+))\s*"
    r"(?:,\s*(?:std::(?:ranges::)?)?less\s*<[\w\s]*>\s*(?:\{\s*\}|\(\s*\)))?\s*\)")


def sorts(s):
    """The lines that sort a list of nodes by their addresses."""
    for m in SORT.finditer(s):
        name = re.escape(m.group(1) or m.group(2))
        above = [d for d in re.finditer(
            r"(?:" + NODES + r"|(?:\b\w+|>)\s*[&*]*\s+)(" + name
            + r")\s*[;={(,)\[:]", s[:m.start()])
            if not re.match(r"(?:return|co_return|else|case|in)\b", d.group())]
        if above and re.match(NODES + name, above[-1].group()):
            yield s.count("\n", 0, m.start())


def walks(f, s, names):
    """(line, kind) of every walk of the file over such a container."""
    hits = {}
    for m in re.finditer(r"\bfor\s*\(", s):
        depth, i = 0, m.end() - 1
        while i < len(s):
            depth += (s[i] == "(") - (s[i] == ")")
            if not depth:
                break
            i += 1
        head = s[m.end():i]
        c = re.search(r"[^:]:(?!:)", head)
        if not c or ";" in head[:c.start()]:
            continue
        for w in reversed(re.findall(r"\w+", head[c.end():])):
            kind = names.kind(f, s, w, m.start())
            if kind:
                hits[s.count("\n", 0, m.start())] = kind
                break
    for m in re.finditer(
            r"(\w+)\s*(?:\(\s*\))?\s*(?:\.|->)\s*c?begin\s*\(", s):
        kind = names.kind(f, s, m.group(1), m.start())
        if kind:
            hits.setdefault(s.count("\n", 0, m.start()), kind)
    for ln in sorts(s):
        hits.setdefault(ln, "ADDR")
    return hits.items()


def places(root):
    """Every place as (kind, file, code), with the lines it stands at."""
    text, lines = {}, {}
    for d, _, fs in os.walk(os.path.join(root, "src")):
        if os.sep + "tests" in d[len(root):]:
            continue
        for name in fs:
            if name.endswith((".h", ".cpp")) and "doctest" not in name:
                p = os.path.join(d, name)
                with open(p, encoding="utf-8", errors="replace") as h:
                    raw = h.read()
                f = os.path.relpath(p, root).replace(os.sep, "/")
                text[f], lines[f] = stripped(raw), raw.split("\n")
    names = Names(text)
    counted = {name for s in text.values() for m in COUNTED.finditer(s)
               for name in m.groups() if name}
    found = collections.defaultdict(list)
    for f, s in sorted(text.items()):
        hits = list(walks(f, s, names))
        hits += [(s.count("\n", 0, m.start(1)), "COUNTER")
                 for m in GLOBAL.finditer(s) if m.group(1) in counted]
        for kind, pattern in SOURCES:
            hits += [(ln, kind) for ln in sorted(
                {s.count("\n", 0, m.start()) for m in pattern.finditer(s)})]
        for ln, kind in sorted(hits):
            code = "-" if kind in OF_FILE else " ".join(
                lines[f][ln].split())
            found[kind, f, code].append(ln + 1)
    return found


def rows(path):
    out, errors = {}, []
    with open(path, encoding="utf-8") as h:
        for n, line in enumerate(h, 1):
            line = line.rstrip("\n")
            if not line or line.startswith("#"):
                continue
            part = line.split("\t")
            if len(part) != 5 or not part[1].isdigit() or not part[4].strip():
                errors.append(f"{BASELINE}:{n}: a row is kind, number of "
                              "places, file, code and reason, apart by tabs")
                continue
            key = part[0], part[2], part[3]
            if key in out:
                errors.append(f"{BASELINE}:{n}: the row of line {out[key][1]} "
                              "again")
            out[key] = int(part[1]), n
    return out, errors


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    args = [a for a in sys.argv[1:] if a != "--list"]
    if len(args) != 1:
        sys.exit(__doc__)
    found = places(args[0])
    if "--list" in sys.argv:
        for (kind, f, code), at in found.items():
            print(kind, 1 if code == "-" else len(at), f, code, "",
                  sep="\t")
        return 0
    known, errors = rows(os.path.join(args[0], BASELINE))
    for key, at in found.items():
        kind, f, code = key
        have = known.get(key, (0, 0))[0]
        if have and code == "-":
            continue
        if len(at) > have:
            errors.append(f"{f}:{at[-1]}: {kind} not in {BASELINE}: {code}")
        elif len(at) < have:
            errors.append(f"{BASELINE}:{known[key][1]}: {have} places, "
                          f"found {len(at)}: {f}: {code}")
    for (kind, f, code), (_, n) in known.items():
        if (kind, f, code) not in found:
            errors.append(f"{BASELINE}:{n}: no such place: {f}: {code}")
    for e in errors:
        print("ERROR:", e)
    print(f"check-walk-order: {sum(map(len, found.values()))} places, "
          f"{len(errors)} error(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
