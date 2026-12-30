#!/usr/bin/env python3
"""Write tests/repl/regressions/tables_judged.txt.

    python3 tests/second_order_oracle/tables.py [seed]

Build a rule and its finite model together. The only other source is the
independent function oracle, for its chronological fold, evaluation at a
set argument and enumeration of pieces. No Tau, prompt files or subprocesses.

Bit k of a word is the value at key k, written most significant argument
first. A run starts with a specified word and uses total transitions. Thus
every finite play extends, and induction forces every row checked below.
For a partial start we keep exactly the positions fixed by the writes.
"""

import argparse
from collections import Counter
from itertools import product
from pathlib import Path
from random import Random

from judge import BIT, apply, game, supports


SEED = 20261230
BV = "bv[1]"

def set_entry(word, key, value):
    return (word & ~(1 << key)) | (value << key)


def fill_depth(size, offers):
    """Least worst-case number of steps to fill an empty word, or infinity.

    For each input, offers gives all simultaneous writes the controller can
    make after seeing it. Each strict successor has a larger integer value.
    A move back to the same word cannot reduce its rank. At an infinite
    rank the environment can choose an input keeping all replies outside
    the finite ranks, and continue doing so after each reply.
    """
    full = (1 << size) - 1
    rank = [float("inf")] * full + [0]
    for word in reversed(range(full)):
        rank[word] = 1 + max(min(rank[word | move] for move in choices)
                             for choices in offers)
    return rank[0]


class Tables:
    def __init__(self, width, rng):
        self.size = 1 << width
        self.keys = range(self.size)
        self.full = (1 << self.size) - 1
        self.bits = [format(k, f"0{width}b") for k in self.keys]
        self.args = [",".join(b) for b in self.bits]
        self.typ = f"bf<{BV}>[{width}->1]"
        self.x = [f"x{i}" for i in range(width)]
        self.xs = ",".join(self.x)
        self.every = " ".join(f"all {x}:{BV}" for x in self.x)
        self.params = [f"k{i}" for i in range(width)]
        self.head = ",".join(f"{k}:{BV}" for k in self.params)
        self.inputs = [f"key{i}" for i in range(width)]
        self.addr = [f"{i}[t]" for i in self.inputs]
        self.key = ",".join(self.addr)
        self.a = rng.choice(self.keys)
        self.axis = rng.randrange(width)
        self.b = self.a ^ (1 << (width - 1 - self.axis))
        self.decl = f"stock : {self.typ} := out console"
        self.rng = rng
        self.blocks = []
        self.counts = Counter()

    def ask(self, name, why, answer, prompt, *before, files=()):
        if isinstance(answer, bool):
            answer = "T" if answer else "F"
        checks = [answer] if isinstance(answer, str) else answer
        self.counts[answer if isinstance(answer, str) else "runs"] += 1
        lines = [*files, *("right " + c for c in checks),
                 *("> " + c for c in before), "> " + prompt]
        self.blocks.append(f"# {self.size} entries. {why}\n"
                           f"tables_judged_{name}_{self.size}\n\t" + "\n\t".join(lines))

    def run(self, name, why, spec, inputs, tables, outputs=None, before=(), base=BV):
        """Transpose steps to file inputs and to observable row histories.
        A pair (word, known) fixes exactly the bits in known.
        """
        files = [f"input {i} " + " ".join(map(str, data)) for i, data in inputs.items()]
        commands = [f'{i} : {base} := in file("{i}")' for i in inputs]
        checks = []
        for stream, words in tables.items():
            rows = [(w, self.full) if isinstance(w, int) else w for w in words]
            for k in self.keys:
                values = [str((w >> k) & 1) if known >> k & 1 else "x" for w, known in rows]
                if any(v != "x" for v in values):
                    checks.append(f"{stream}.b{self.bits[k]} " + " ".join(values))
        for stream, values in (outputs or {}).items():
            checks.append(stream + " " + " ".join(map(str, values)))
        n = len(next(iter(inputs.values())))
        self.ask("run_" + name, why, checks, f"run {n} steps {spec}",
                 *commands, *before, files=files)

    @staticmethod
    def match(left, right, op="&&"):
        if op == "&":
            parts = [f"({x} ^ {y})'" for x, y in zip(left, right)]
        else:
            parts = [f"{x} = {y}" for x, y in zip(left, right)]
        return "(" + f" {op} ".join(parts) + ")"

    def write_rule(self, now, old, addr, value, enable=None, rows=False):
        """At a selected key replace the bit. At all other keys copy it."""
        rules = []
        for xs in self.bits if rows else [self.x]:
            args = ",".join(xs)
            hit = self.match(xs, addr)
            if enable:
                hit = f"({hit} && {enable})"
            rules.append(f"(({hit} -> {now}({args}) = {value}) && "
                         f"(!{hit} -> {now}({args}) = {old}({args})))")
        if rows:
            return "(" + " && ".join(rules) + ")"
        return f"({self.every} {rules[0]})"

    def runs(self):
        a, b = self.a, self.b
        # First distinguish neighbors, overwrite a, and read without
        # writing. Visit the opposite corner and all remaining keys too.
        c = a ^ (self.size - 1)
        rest = [k for k in self.keys if k not in (a, b, c)]
        self.rng.shuffle(rest)
        visits = [a, a, b, a, c, b, a, c] + rest
        keys = {i: [self.bits[k][j] for k in visits] for j, i in enumerate(self.inputs)}
        data = [1, 1, 0, 0, 1, 1, 0, 0] + self.rng.choices(BIT, k=len(rest))
        put = [1, 1, 1, 0, 1, 0, 1, 0] + [1] * len(rest)
        bus = dict(keys, data=data, put=put)
        decl = self.decl
        now, old = "stock[t]", "stock[t-1]"
        mask = self.match(self.x, self.addr, "&")
        xs, every, key = self.xs, self.every, self.key
        read = f"(G (oRead[t]:{BV} = {now}({key})))"
        word = mark = 0
        history, marks, reads, found = [], [], [], []
        for t, k in enumerate(visits):
            if t:
                mark = set_entry(mark, k, put[t])
                if put[t]:
                    word = set_entry(word, k, data[t])
            history.append(word)
            marks.append(mark)
            reads.append((word >> k) & 1)
            found.append((mark >> k) & 1)

        # The same writes, using comparisons, listing the keys, and using
        # Boolean operations on terms. Each reads after the possible write.
        store = self.write_rule(now, old, self.addr, "data[t]", "put[t] = 1")
        rows = self.write_rule(now, old, self.addr, "data[t]", "put[t] = 1", rows=True)
        clear = " && ".join(f"stock[0]({args}) = 0" for args in self.args)
        why = "On put, replace just the addressed bit. Read after the write."
        for form, start, rule in (("all", "stock[0] = 0", store), ("rows", clear, rows)):
            self.run("store_" + form, why, f"{start} && (G ([t > 0] -> {rule})) && {read}",
                     bus, {"stock": history}, {"oRead": reads}, [decl])
        select = f"({mask} & put[t])"
        self.run("store_mask", why,
                 f"({every} o1[0]:{self.typ}({xs}) = 0) && (G ([t > 0] -> "
                 f"({every} o1[t]:{self.typ}({xs}) = (({select} & data[t]) | "
                 f"({select}' & o1[t-1]:{self.typ}({xs})))))) && "
                 f"(G (oRead[t]:{BV} = o1[t]:{self.typ}({key})))",
                 bus, {"o1": history}, {"oRead": reads})

        tag = self.write_rule("live[t]", "live[t-1]", self.addr, "put[t]")
        self.run("directory", "Deletion clears the mark alone. A stored zero still has a mark.",
                 f"stock[0] = 0 && live[0] = 0 && (G ([t > 0] -> ({store} && {tag}))) && "
                 f"(G (oFound[t]:{BV} = live[t]({key}) && oRead[t]:{BV} = "
                 f"({now}({key}) & live[t]({key}))))",
                 bus, {"stock": history, "live": marks},
                 {"oFound": found, "oRead": [v & m for v, m in zip(reads, found)]},
                 [decl, f"live : {self.typ} := out console"])

        known = 1 << b
        partial, visible = [], []
        for t, k in enumerate(visits):
            if t and put[t]:
                known |= 1 << k
            partial.append((history[t], known))
            visible.append(reads[t] if known >> k & 1 else "x")
        self.run("partial", f"Only key {self.bits[b]} starts known. Other keys stay open until written.",
                 f"stock[0]({self.args[b]}) = 0 && (G ([t > 0] -> {store})) && {read}",
                 bus, {"stock": partial}, {"oRead": visible}, [decl])

        banks = [0, self.full]
        for t, k in enumerate(visits[2:], 2):
            banks.append(set_entry(banks[-2], k, data[t]))
        rule = self.write_rule(now, "stock[t-2]", self.addr, "data[t]")
        self.run("banks", "The even bank starts empty and the odd bank full. Each write uses its own bank.",
                 f"stock[0] = 0 && stock[1] = 1 && (G ([t > 1] -> {rule}))",
                 dict(keys, data=data), {"stock": banks}, before=[decl])

        restore = [0, 0, 0, 0, 0, 1, 0, 1] + self.rng.choices(BIT, k=len(rest))
        snapshots = [0]
        for t, k in enumerate(visits[1:], 1):
            snapshots.append(snapshots[2] if restore[t] else snapshots[-1] ^ (1 << k))
        flip = f"({every} {now}({xs}) = ({old}({xs}) ^ {mask}))"
        self.run("restore", "Toggle one key unless restoring the entire snapshot from step 2.",
                 f"stock[0] = 0 && (G ([t > 0] -> ((([t > 2] && restore[t] = 1) -> "
                 f"{now} = stock[2]) && (([t <= 2] || restore[t] = 0) -> {flip}))))",
                 dict(keys, restore=restore), {"stock": snapshots}, before=[decl])

        j = self.axis
        initial = sum(1 << k for k in self.keys if k & (a ^ b))
        swapped = [initial]
        for pulse in put[1:]:
            swapped.append(swapped[-1] ^ (((1 << a) | (1 << b)) if pulse else 0))
        swap = {a: b, b: a}
        exchange = " && ".join(f"{now}({args}) = {old}({self.args[swap.get(k, k)]})"
                               for k, args in enumerate(self.args))
        self.run("swap", f"Keys {self.bits[a]} and {self.bits[b]} start unequal and trade values on each pulse.",
                 f"({every} stock[0]({xs}) = {self.x[j]}) && (G ([t > 0] -> "
                 f"((pulse[t] = 1 -> ({exchange})) && (pulse[t] = 0 -> {now} = {old}))))",
                 {"pulse": put}, {"stock": swapped}, before=[decl])

        # The first argument of the second lookup comes from another
        # table in one run and an output wire in the other.
        half = self.size // 2
        plane = sum(1 << k for k in self.keys if k.bit_count() & 1)
        pads = [plane ^ (self.full if d else 0) for d in data]
        indices = [(k // half) ^ p for k, p in zip(visits, put)]
        values = [(w >> ((i * half) | (k % half))) & 1
                  for w, i, k in zip(pads, indices, visits)]
        fill = f"({every} {now}({xs}) = ({' ^ '.join(self.x)} ^ data[t]))"
        for nested in (False, True):
            defs, tables, outputs = [decl], {"stock": pads}, {"oRead": values}
            if nested:
                defs.append(f"route : {self.typ} := out console")
                tables["route"] = [(self.full >> half) << (0 if p else half) for p in put]
                index = f"route[t]({key})"
                route = f"({every} route[t]({xs}) = ({self.x[0]} ^ side[t]))"
            else:
                index = f"oIndex[t]:{BV}"
                outputs["oIndex"] = indices
                route = f"{index} = ({self.addr[0]} ^ side[t])"
            args = ",".join([index, *self.addr[1:]])
            self.run("nested" if nested else "routed",
                     "Side flips the first key bit. The lookup gives parity of the resulting key xor data.",
                     f"G ({fill} && {route} && oRead[t]:{BV} = {now}({args}))",
                     dict(keys, data=data, side=put), tables, outputs, defs)

        left, right = [0], [0]
        for k, side in zip(visits[1:], data[1:]):
            left.append(set_entry(left[-1], k, 1 - side))
            right.append(set_entry(right[-1], k, side))
        move = self.write_rule(now, old, self.addr, "side[t]'")
        take = self.write_rule("other[t]", "other[t-1]", self.addr, "side[t]")
        self.run("transfer", "Assign the key to its new holder and clear it from the other ledger.",
                 f"stock[0] = 0 && other[0] = 0 && (G ([t > 0] -> ({move} && {take})))",
                 dict(keys, side=data), {"stock": left, "other": right},
                 before=[decl, f"other : {self.typ} := out console"])

        self.defined_runs(visits, keys, data)
        self.revisions(visits, keys)

        # For arbitrary set inputs this is a Boolean polynomial, hence a
        # legal next table. On 0/1 input all pieces see the same toggle.
        typ = self.typ.replace(BV, "sbf")
        toggles = [0]
        for k, p in zip(visits[1:], put[1:]):
            toggles.append(toggles[-1] ^ (p << k))
        self.run("set_toggle", "On these set inputs each piece toggles the same corner when enabled.",
                 f"o1[0]:{typ} = 0 && (G ([t > 0] -> "
                 f"({every.replace(BV, 'sbf')} o1[t]:{typ}({xs}) = "
                 f"(o1[t-1]:{typ}({xs}) ^ ({mask} & pulse[t])))))",
                 dict(keys, pulse=put), {"o1": toggles}, base="sbf")

    def defined_runs(self, visits, keys, data):
        # A definition takes a function by name. Give each stream value a
        # local name by equality, as for a term in the README.
        typ, xs = self.typ, self.xs
        params, head = self.params, self.head
        mask = self.match(self.x, params, "&")
        for action, start, op in (("insert", 0, "|"), ("erase", 1, "&")):
            select = mask if not start else mask + "'"
            definition = (f"{action}(f:{typ},g:{typ},{head}) := {self.every} "
                          f"g({xs}) = (f({xs}) {op} {select})")
            words = [self.full * start]
            for k in visits[1:]:
                words.append(set_entry(words[-1], k, 1 - start))
            self.run(action, f"The {action} definition sets just the selected entry to {1 - start}.",
                     f"o1[0]:{typ} = {start} && (G ([t > 0] -> (ex f:{typ} ex g:{typ} "
                     f"(f = o1[t-1]:{typ} && g = o1[t]:{typ} && {action}(f,g,{self.key})))))",
                     keys, {"o1": words}, before=[definition])

        # Seed a nonempty parity mask, so every table has both bit values.
        subset = self.rng.randrange(1, self.size)
        parity = " ^ ".join([k for k, bit in zip(params, self.bits[subset]) if bit == "1"] + ["d"])
        words = [sum((((k & subset).bit_count() ^ d) & 1) << k for k in self.keys) for d in data]
        read = [(w >> k) & 1 for w, k in zip(words, visits)]
        self.run("lookup", f"Fill each key with parity on mask {self.bits[subset]} xor data. Lookup reads that key.",
                 f"G (({self.every} o1[t]:{typ}({xs}) = label({xs},data[t])) && "
                 f"(ex f:{typ} (f = o1[t]:{typ} && oRead[t]:{BV} = lookup(f,{self.key}))))",
                 dict(keys, data=data), {"o1": words}, {"oRead": read},
                 [f"label({head},d:{BV}) := {parity}",
                  f"lookup(f:{typ},{head}) := f({','.join(params)})"])

    def revisions(self, visits, keys):
        # Each offer is total from every played word and forces every bit.
        # Retaining any compatible old equation gives the same bit.
        now = f"o1[t]:{self.typ}({self.xs})"
        old = f"o1[t-1]:{self.typ}({self.xs})"
        mask = self.match(self.x, self.addr, "&")
        for name, rhs, effect in (("single", mask, "replace the table by the current singleton"),
                                  ("delete", f"({old} & {mask}')", "remove the current key from the played table")):
            words = [0]
            for t, k in enumerate(visits[1:], 1):
                if t <= 2:
                    words.append(set_entry(words[-1], k, 1))
                elif name == "single":
                    words.append(1 << k)
                else:
                    words.append(set_entry(words[-1], k, 0))
            self.run("update_" + name, f"Insert at steps 1 and 2. From step 3 {effect}.",
                     f"o1[0]:{self.typ} = 0 && (G ([t > 0] -> ({self.every} {now} = ({old} | {mask})))) "
                     f"&& u[2] = {{ G ({self.every} {now} = {rhs}) }}:tau "
                     f"&& (G (([t < 2] || [t > 2]) -> u[t] = 0))",
                     keys, {"o1": words})

    def positions(self):
        typ = self.typ
        # A pair of words realizes any difference mask (choose one zero).
        # Each step of the implication is independent of every other step.
        for omit in (None, self.a):
            tested = [k for k in self.keys if k != omit]
            cover = sum(1 << k for k in tested)
            witness = next((w for w in range(1, self.full + 1) if not w & cover), None)
            why = ("Every possible bit of disagreement is tested." if witness is None else
                   f"The tables can disagree just at {self.bits[witness.bit_length()-1]}.")
            entries = " && ".join(f"stock[t]({self.args[k]}) = copy[t]({self.args[k]})"
                                  for k in tested)
            self.ask("compare_all" if omit is None else "compare_gap", why, witness is None,
                     f"valid G (({entries}) -> stock[t] = copy[t])",
                     self.decl, f"copy : {typ} := out console")

        # Whole-table copying factors into independent, identical bit games.
        # Combine their strategies in parallel. One losing bit spoils equality.
        for t in (1, 2):
            plays = product(product(BIT, BIT), repeat=3)
            wins = game("sat", (p[1][1] == p[t][0] for p in plays), 2, 2)
            self.ask("copy_now" if t == 1 else "copy_ahead",
                     f"Each row is a three-step bit game. At step 1 copy the input at step {t}.", wins,
                     f"sat o1[1]:{typ} = iMap[{t}]", f"iMap : {typ} := in console")

        # The late selector ranges over exactly two keys. Project the first
        # table to those two bits. Every projected choice has a completion.
        args = list(self.bits[self.a])
        args[self.axis] = f"i1[1]:{BV}"
        for source in (1, 2):
            plays = product(product(range(4), range(4)), repeat=2)
            wins = game("realizable", (
                (out >> (later & 1)) & 1 == (later >> (source - 1)) & 1
                for (_, out), (later, _) in plays), 4, 4)
            self.ask("late_key" if source == 1 else "late_data",
                     "Try all four initial bit pairs against every later selector and payload.", wins,
                     f"realizable o1[0]:{typ}({','.join(args)}) = i{source}[1]:{BV}")

        # Two interleaved copies. The even one starts with a single entry
        # and moves it by an involution. The odd one remains empty.
        delta = self.rng.randrange(1, self.size)
        perm = ",".join(x + ("'" if bit == "1" else "")
                        for x, bit in zip(self.x, self.bits[delta]))
        initial = self.match(self.x, self.bits[self.a], "&")
        spec = (f"({self.every} o1[0]:{typ}({self.xs}) = {initial}) && o1[1]:{typ} = 0 && "
                f"(G ([t > 1] -> ({self.every} o1[t]:{typ}({self.xs}) = o1[t-2]:{typ}({perm}))))")
        words = [1 << self.a, 0]
        for t in range(2, 7):
            old = words[t-2]
            words.append(sum(((old >> (k ^ delta)) & 1) << k for k in self.keys))
        for t in (4, 6):
            self.ask(f"two_back_at_{t}",
                     f"At step {t} the even bank's only mark is at {self.bits[words[t].bit_length()-1]}.",
                     words[t] == words[0], f"sat {spec} && o1[{t}]:{typ} = o1[0]:{typ}")

        # The written versions are related by a named edit, with no free
        # choices after version zero. Both edits use the same definition.
        edit = self.write_rule("g", "f", self.params, "v")
        definition = f"edit(f:{typ},g:{typ},{self.head},v:{BV}) := {edit}"
        a = self.args[self.a]
        for k in (self.a, self.b):
            word = set_entry(set_entry(0, self.a, 1), k, 0)
            self.ask("remove_same" if k == self.a else "remove_other",
                     f"Insert {self.bits[self.a]}, then delete {self.bits[k]}. The remaining mark count is {word.bit_count()}.",
                     bool(word & (1 << self.a)),
                     f"sat ex f:{typ} ex g:{typ} ex h:{typ} (f = stock[0] && g = stock[1] && "
                     f"h = stock[2] && f = 0 && edit(f,g,{a},1) && edit(g,h,{self.args[k]},0) "
                     f"&& stock[2]({a}) = 1)", self.decl, definition)

    def invariants(self):
        addr = [f"i{k+1}[t]:{BV}" for k in range(len(self.x))]
        side = f"iSide[t]:{BV}"
        rule = self.write_rule("stock[t]", "stock[t-1]", addr, side)
        state = f"stock[t]({self.args[self.a]}) = 1"
        # For G(p -> p W del), the first loss of a previously present
        # mark must be a deletion. Every candidate predecessor is reachable
        # in one write and every bad edge extends to an infinite play.
        for k in (self.a, self.b):
            drop = f"({self.match(self.bits[k], addr)} && {side} = 0)"
            bad = [(i, v) for i, v in product(self.keys, BIT)
                   if not (v if i == self.a else 1) and not (i == k and v == 0)]
            why = (f"Writing zero at {self.bits[self.a]} can clear the mark without deleting {self.bits[k]}."
                   if bad else f"The only falling edge writes zero at {self.bits[self.a]}.")
            self.ask("until_delete" if k == self.a else "until_other", why, not bad,
                     f"valid (stock[0] = 0 && (G ([t > 0] -> {rule}))) -> "
                     f"(G (({state}) -> (({state}) W {drop})))", self.decl)

        # A key sees its own sequence of assignments with possible stutters.
        # Every such sequence occurs. In the four-state projection every
        # reachable state has a simple path of length at most three.
        for release in (True, False):
            reachable = {(0, 0)}
            for _ in range(3):
                reachable |= {(1 - v if release else (left | (1 - v)), v)
                              for (left, _right), v in product(reachable, BIT)}
            left = self.write_rule("stock[t]", "stock[t-1]", addr,
                                   f"({side})'" if release else "1", None if release else f"{side} = 0")
            right = self.write_rule("other[t]", "other[t-1]", addr, side)
            states = ", ".join(f"{l}{r}" for l, r in sorted(reachable))
            self.ask("owners_move" if release else "owners_keep",
                     f"Assignments at one key reach exactly {states}. Other keys leave it alone.",
                     (1, 1) not in reachable,
                     f"valid (stock[0] = 0 && other[0] = 0 && (G ([t > 0] -> ({left} && {right})))) "
                     f"-> (G ({self.every} (stock[t]({self.xs}) & other[t]({self.xs})) = 0))",
                     self.decl, f"other : {self.typ} := out console")

    def goals(self):
        addr = [f"oKey{j}[t]:{BV}" for j in range(len(self.x))]
        high, low = self.size // 2, self.size // 2 - 1
        step = (f"stock[0] = 0 && (G ([t > 0] -> ({self.every} "
                f"(stock[t]({self.xs}) = 1 <-> (stock[t-1]({self.xs}) = 1 || {{}})))))")
        match = self.match(self.x, addr)
        depth = fill_depth(self.size, [[1 << k for k in self.keys]])
        for date in (self.size - 1, self.size):
            self.ask(f"deadline_{'early' if date < self.size else 'exact'}",
                     f"Adding one selected key per step first fills the word at step {depth}.",
                     depth <= date, f"sat {step.format(match)} && stock[{date}] = 1", self.decl)

        # The environment moves first. For each of its two signals list
        # every write mask still possible, including redundant writes.
        for op in ("^", "&"):
            first = f"({addr[0]} {op} iPage[t]:{BV})"
            target = self.match(self.x, [first, *addr[1:]])
            offers = []
            for page in (0, high):
                choices = []
                for k in self.keys:
                    bank = (k & high) ^ page if op == "^" else k & page
                    choices.append(1 << (bank | (k & low)))
                offers.append(choices)
            depth = fill_depth(self.size, offers)
            possible = depth < float("inf")
            why = (f"After either page signal all keys are available. Worst case is {depth} writes."
                   if possible else "A constant zero page signal keeps the upper half empty forever.")
            self.ask("fill_xor" if op == "^" else "fill_and", why, possible,
                     f"realizable {step.format(target)} && (F ({self.every} stock[t]({self.xs}) = 1))",
                     self.decl)

        # A second simultaneous write, when granted, hits the opposite half.
        mirror = self.match(self.x, [f"({addr[0]})'", *addr[1:]])
        for echo in (True, False):
            grant = f"iPair[t]:{BV} = " + (f"oAck[t]:{BV}" if echo else "1")
            target = f"({match} || ({mirror} && {grant}))"
            offers = [[(1 << k) | (int(i == ack) << (k ^ high))
                       for k, ack in product(self.keys, BIT if echo else [1])] for i in BIT]
            depth = fill_depth(self.size, offers)
            self.ask("pair_echo" if echo else "pair_veto",
                     f"The earliest guaranteed fill is at step {depth}. The deadline is {high}.",
                     depth > high, f"unrealizable {step.format(target)} && "
                     f"(F ([t <= {high}] && stock[t] = 1))", self.decl)

    def scopes(self):
        typ, a, b = self.typ, self.args[self.a], self.args[self.b]
        now, prev = f"o1[t]:{typ}", f"o1[t-1]:{typ}"
        # A trace fixes the selected row when input 2 arrives. The system
        # can repeat that word forever. All unmentioned rows can be zero.
        keep = f"(G ([t >= 2] -> {now}({a}) = i1[2]:{BV}))"
        for bound in (True, False):
            if bound:
                scope = f"(ex f:{typ} (G ([t >= 2] -> {now} = f)))"
                wins = game("realizable", (o == i and any(o == f for f in BIT)
                                          for i, o in product(BIT, BIT)), 2, 2)
                why = "Choose the recorded table per trace after reading input 2 and repeat it."
            else:
                scope = f"(G ([t >= 2] -> {now} = <:archive>:{typ}))"
                wins = any(game("realizable", (o == i and o == f for i, o in product(BIT, BIT)),
                                2, 2) for f in BIT)
                why = "A single archive chosen before all traces cannot store both possible inputs at one key."
            self.ask("archive_trace" if bound else "archive_constant", why, wins,
                     f"realizable {keep} && {scope}")

        # No restriction on any other row. Two rounds suffice. A change
        # witnesses failure of a fixed choice and a fresh copy works forever.
        for fixed in (True, False):
            scope = f"ex f:{typ} (G (f = {now}))" if fixed else f"G (ex f:{typ} (f = {now}))"
            leaves = []
            for play in product(product(BIT, BIT), repeat=2):
                matches = (any(all(f == o for _, o in play) for f in BIT) if fixed else
                           all(any(f == o for f in BIT) for _, o in play))
                leaves.append(matches and all(i == o for i, o in play))
            why = ("Inputs 0 then 1 require one row of the frozen table to differ from itself." if fixed
                   else "Copy the new input into the selected row and choose that table each step.")
            self.ask("frozen" if fixed else "fresh", why, game("sat", leaves, 2, 2),
                     f"sat (G ({now}({a}) = i1[t]:{BV})) && ({scope})")

        # Count on the two selected keys. Each of the four patterns of a
        # bound function on them can be extended to an entire function.
        cycle = []
        lo = hi = 0
        while (lo, hi) not in cycle:
            cycle.append((lo, hi))
            lo, hi = 1 - lo, hi ^ lo
        spec = (f"o1[0]:{typ} = 0 && (G ([t > 0] -> ({now}({a}) = {prev}({a})' && "
                f"{now}({b}) = ({prev}({b}) ^ {prev}({a})))))")
        same = f"({now}({a}) = f({a}) && {now}({b}) = f({b}))"
        pairs = list(product(BIT, BIT))
        for outside in (True, False):
            if outside:
                goal = f"all f:{typ} (F {same})"
                wins = all(any(row == f for row in cycle) for f in pairs)
            else:
                goal = f"F (all f:{typ} {same})"
                wins = any(all(row == f for f in pairs) for row in cycle)
            self.ask("visit_each" if outside else "visit_together",
                     f"The two entries cycle through {cycle}. Each pattern has its own date.",
                     wins, f"realizable {spec} && ({goal})")

    def cuts(self):
        # Fix all arguments but one. Only the two ends of this edge can
        # contribute on any piece. Each assignment to them extends by zero.
        typ = self.typ.replace(BV, "sbf")
        j = self.axis
        args = list(self.bits[self.a])
        calls = []
        for value in ("0", "1", "{p}:sbf", "{p'}:sbf"):
            args[j] = value
            calls.append(",".join(args))
        zero, one, p, q = (f"o1[0]:{typ}({args})" for args in calls)
        edge = list(supports(False))
        # Both ends nonempty. The zero test at p forces the ends into
        # opposite pieces. The test at p' leaves some space outside their union.
        for relation in ("=", "!="):
            count = sum(bool(f[0] and f[1] and not apply(f, cut, top=top)
                             and apply(f, top ^ cut, top=top) != top
                             and ((f[0] & f[1] == 0) == (relation == "=")))
                        for top, cut, f in edge)
            self.ask("cut_disjoint" if relation == "=" else "cut_overlap",
                     f"{count} of {len(edge)} membership patterns work. The two ends must lie on opposite sides of p.",
                     count > 0, f"sat {p} = 0 && {zero} != 0 && {one} != 0 && {q} != 1 "
                     f"&& ({zero} & {one}) {relation} 0")

        # The transition swaps the two ends and toggles exactly p. Every
        # pair is possible at step zero and the rule has a total successor.
        rev = list(self.x)
        rev[j] += "'"
        now, old = f"o1[t]:{typ}", f"o1[t-1]:{typ}"
        step = (f"({self.every.replace(BV, 'sbf')} {now}({self.xs}) = "
                f"({old}({','.join(rev)}) ^ {{p}}:sbf))")
        for swapped in (True, False):
            wrong = 0
            for top, cut, f in edge:
                after = (f[1] ^ cut, f[0] ^ cut)
                prior = apply(f, top ^ cut if swapped else cut, top=top)
                wrong += apply(after, cut, top=top) != (prior ^ cut)
            arg = calls[3 if swapped else 2]
            self.ask("cut_swapped" if swapped else "cut_straight",
                     f"Swap the ends and toggle p on every piece. {wrong} of {len(edge)} patterns violate the claim.",
                     wrong == 0, f"valid (G ([t > 0] -> {step})) -> (G ([t > 0] -> "
                     f"{now}({calls[2]}) = ({old}({arg}) ^ {{p}}:sbf)))")

    def missing(self):
        a, b = self.args[self.a], self.args[self.b]
        decl = self.decl
        atom = f"stock[t-1]({a}) = 1"
        choices = {x == y for x, y in product(BIT, BIT)}
        self.ask("two_missing", "The two written comparisons choose independently at step zero.",
                 "refused" if len(choices) > 1 else choices.pop(),
                 f"sat G ([t = 0] -> (({atom}) <-> ({atom})))", decl)
        self.ask("free_time", "A lookup at t needs a temporal operator, even beside a fixed read.",
                 "refused", f"sat stock[t]({a}) = stock[0]({b})", decl)

        # Both visits to F can reach just the comparison at date 1.
        # Use the same bit there, then check dependence on each trace
        # before any trace quantification.
        shared = (f"(G ([t <= 1] -> (stock[t]({a}) = 1 <-> "
                  f"(F ([t = 1] && stock[t-2]({b}) = 1)))))")
        for verb in ("valid", "sat"):
            by_trace = []
            for a0, a1 in product(BIT, BIT):
                values = set()
                for missing in BIT:
                    holds = all(x == missing for x in (a0, a1))
                    values.add((not holds or a0 == a1) if verb == "valid" else (holds and a0 != a1))
                by_trace.append(values)
            if any(len(values) > 1 for values in by_trace):
                right = "refused"
            else:
                quant = all if verb == "valid" else any
                right = quant(True in values for values in by_trace)
            join, cmp = ("->", "=") if verb == "valid" else ("&&", "!=")
            self.ask("revisit_" + verb, "Both visits use one comparison at step 1, forcing the two marks to agree.",
                     right, f"{verb} {shared} {join} stock[0]({a}) {cmp} stock[1]({a})", decl)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("seed", type=int, nargs="?", default=SEED)
    args = cli.parse_args()
    seed = args.seed
    random = Random(seed)
    blocks, counts = [], Counter()
    for width in range(1, 5):
        tables = Tables(width, random)
        tables.runs()
        tables.positions()
        tables.invariants()
        tables.goals()
        tables.scopes()
        tables.cuts()
        tables.missing()
        blocks.extend(tables.blocks)
        counts.update(tables.counts)
    header = (f"# Generated by tests/second_order_oracle/tables.py with seed {seed}.\n"
              f"# {len(blocks)} questions, {counts['T']} T, {counts['F']} F, "
              f"{counts['refused']} refusals, {counts['runs']} runs.\n"
              "# The final number of each name is the number of entries per table.")
    path = Path(__file__).resolve().parents[1] / "repl/regressions/tables_judged.txt"
    path.write_bytes(("\n\n".join([header, *blocks]) + "\n").encode())
