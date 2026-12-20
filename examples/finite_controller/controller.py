# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

"""Compile a small feedback policy and additive score tables into Tau."""

import itertools
import json
import math
import sys

BITS, VISIBLE = 256, 15
LIMIT, ZERO = 65536, 32768
TYPE = f":bv[{BITS}]"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def integer(x, lo, hi):
    return type(x) is int and lo <= x <= hi


def unique(pairs):
    obj = {}
    for k, v in pairs:
        require(k not in obj, f"duplicate key {k}")
        obj[k] = v
    return obj


def cells(policy):
    keys = {"cuts", "layers", "kp", "ki", "deadband", "ceiling", "max_change"}
    require(type(policy) is dict and set(policy) == keys, "unexpected policy fields")
    cuts, layers = policy["cuts"], policy["layers"]
    require(type(cuts) is list and len(cuts) == 3, "expected three axes")
    for axis in cuts:
        require(type(axis) is list and len(axis) <= 31
                and all(integer(v, 0, LIMIT - 2) for v in axis)
                and axis == sorted(set(axis)), "invalid thresholds")
    shape = [len(axis) + 1 for axis in cuts]
    require(math.prod(shape) <= 4096, "too many cells")
    require(type(layers) is list and 1 <= len(layers) <= 32, "invalid layer count")
    for layer in layers:
        require(type(layer) is dict and set(layer) == {"axes", "rows"}, "invalid layer")
        axes, rows = layer["axes"], layer["rows"]
        require(type(axes) is list and 1 <= len(axes) <= 3
                and all(integer(a, 0, 2) for a in axes)
                and len(set(axes)) == len(axes), "invalid layer axes")
        require(type(rows) is list and len(rows) == math.prod(shape[a] for a in axes),
                "missing or extra rows")
        for row in rows:
            require(type(row) is list and len(row) == 4
                    and all(integer(v, -1_000_000, 1_000_000) for v in row),
                    "expected four signed scores")

    scores = []
    for point in itertools.product(*(range(n) for n in shape)):
        total = [0] * 4
        for layer in layers:
            index = 0
            for a in layer["axes"]:
                index = index * shape[a] + point[a]
            total = [x + y for x, y in zip(total, layer["rows"][index])]
        scores.append(total)
    return shape, scores


def pack(scores):
    # Use one reversible translation for all scores. Ties go to the first action.
    offset = -min(0, min(map(min, scores)))
    shifted = [[v + offset for v in row] for row in scores]
    scale = math.gcd(*(v for row in shifted for v in row)) or 1
    widths = [max(1, (max(col) // scale).bit_length()) for col in zip(*shifted)]
    bits = 2 + sum(widths)
    lanes = BITS // bits
    require(lanes > 0, "record does not fit")
    pages = []
    for j, row in enumerate(shifted):
        record = row.index(max(row))
        shift = 2
        for v, width in zip(row, widths):
            record |= (v // scale) << shift
            shift += width
        if j % lanes == 0:
            pages.append(0)
        pages[-1] |= record << (bits * (j % lanes))
    return pages, lanes, bits, widths, scale, offset


def atom(v):
    if isinstance(v, str):
        return v
    require(integer(v, 0, (1 << BITS) - 1), "literal outside bitvector range")
    digits = str(v) if v in (0, 1) else f"#x{v:064X}"
    return "{ " + digits + " }" + TYPE


class Equations:
    def __init__(self):
        self.rows = []

    def emit(self, op, a, b, yes=None, no=None):
        dst = f"o{VISIBLE + 1 + len(self.rows)}[t]{TYPE}"
        expr = f"({atom(a)} {op} {atom(b)})"
        if yes is None:
            self.rows.append(f"({dst} = {expr})")
        else:
            self.rows.append(f"({expr} ? ({dst} = {atom(yes)}) : ({dst} = {atom(no)}))")
        return dst

    def pick(self, index, rows):
        value = rows[-1]
        for j in reversed(range(len(rows) - 1)):
            if rows[j] != value:
                value = self.emit("=", index, j, rows[j], value)
        return value

    def table(self, cuts, shape, scores, observations):
        op = self.emit
        bins = []
        for axis, x in zip(cuts, observations):
            count = 0
            for cut in axis:
                count = op("+", count, op("<", cut, x, 1, 0))
            bins.append(count)
        index = bins[0]
        for size, digit in zip(shape[1:], bins[1:]):
            index = op("+", op("*", index, size), digit)
        pages, lanes, bits, widths, scale, offset = pack(scores)
        page = self.pick(op("/", index, lanes), pages)
        shifts = [1 << (bits * i) for i in range(min(lanes, len(scores)))]
        divisor = self.pick(op("%", index, lanes), shifts)
        record = op("/", page, divisor)
        action = op("&", record, 3)
        values = []
        shift = 2
        for width in widths:
            field = op("&", op("/", record, 1 << shift), (1 << width) - 1)
            values.append(op("*", field, scale))
            shift += width
        return [*bins, *values, action], offset

    def control(self, policy, current, previous, error, approved):
        op = self.emit

        def gain(name, value, bias):
            pair = policy[name]
            require(type(pair) is list and len(pair) == 2
                    and integer(pair[0], 1, 1024) and integer(pair[1], 1, 4096)
                    and bias % pair[1] == 0, f"invalid gain {name}")
            num, den = pair
            return op("/", op("*", value, num), den), num * bias // den

        band, ceiling, step = (policy[k] for k in ("deadband", "ceiling", "max_change"))
        require(integer(band, 0, ZERO - 1) and integer(ceiling, 0, LIMIT - 1)
                and integer(step, 0, LIMIT - 1), "invalid control bounds")
        delta = op("-", op("+", error, LIMIT), previous)
        p, bp = gain("kp", delta, LIMIT)
        i, bi = gain("ki", error, ZERO)
        bias = bp + bi
        raw = op("+", current, op("+", p, i))
        lower = op("<", raw, bias, bias, raw)
        clipped = op("<", bias + ceiling, lower, bias + ceiling, lower)
        hold = op("&", op("<", error, ZERO - band, 0, 1), op("<", ZERO + band, error, 0, 1))
        candidate = op("=", hold, 1, current, op("-", clipped, bias))
        memory = op("=", hold, 1, previous, error)
        frozen = op("&", op("=", candidate, current, 1, 0), op("=", memory, previous, 1, 0))
        within = op("&", op("<", op("+", current, step), candidate, 0, 1),
                    op("<", op("+", candidate, step), current, 0, 1))
        allowed = op("&", within, op("<", ceiling, candidate, 0, 1))
        return candidate, memory, frozen, op("&", approved, allowed)


def conjunction(rows):
    while len(rows) > 1:
        rows = [f"({rows[i]} && {rows[i + 1]})" if i + 1 < len(rows) else rows[i]
                for i in range(0, len(rows), 2)]
    return rows[0]


def transition(eq, policy, current, previous, observations, error, approved, enabled):
    shape, scores = cells(policy)
    op = eq.emit
    valid = op("=", enabled, 1, 1, 0)
    for value in (current, previous, *observations, error):
        valid = op("&", valid, op("<", value, LIMIT, 1, 0))
    valid = op("&", valid, op("<", approved, 2, 1, 0))
    table, offset = eq.table(policy["cuts"], shape, scores, observations)
    proposal, memory, frozen, allowed = eq.control(policy, current, previous, error, approved)
    commit = op("&", valid, allowed)
    state = [op("=", commit, 1, proposal, current), op("=", commit, 1, memory, previous)]
    report = [*table, proposal, frozen, commit, offset]
    return [*state, valid, *(op("=", valid, 1, value, 0) for value in report)]


def generate(policy):
    eq = Equations()
    inputs = [f"i{i}[t]{TYPE}" for i in range(3, 9)]
    outputs = transition(eq, policy, "o1[t-1]" + TYPE, "o2[t-1]" + TYPE,
                         inputs[:3], *inputs[3:])
    require(len(outputs) == VISIBLE, "unexpected output count")
    for i, value in enumerate(outputs, 1):
        eq.rows.append(f"(o{i}[t]{TYPE} = {atom(value)})")
    seed = conjunction([f"(o{i}[0]{TYPE} = i{i}[0]{TYPE})" for i in (1, 2)])
    return f"{seed} && (always {conjunction(eq.rows)}).\n", len(eq.rows)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: python3 controller.py policy.json")
    with open(sys.argv[1], encoding="utf-8") as source:
        text, count = generate(json.load(source, object_pairs_hook=unique))
    print(f"bits={BITS} states=2 inputs=8 outputs={count} visible={VISIBLE}", file=sys.stderr)
    sys.stdout.write(text)
