# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

"""Check the emitted equations against a direct, signed policy calculation."""

import copy
import itertools
import json
import math
from pathlib import Path
import re
import unittest

from controller import generate, unique

SAMPLE = json.loads(Path(__file__).with_name("policy.json").read_text(encoding="utf-8"),
                    object_pairs_hook=unique)
MASK = (1 << 256) - 1
VALUE = r"(?:[io][1-9]\d*\[t(?:-1)?\]|\{ (?:[01]|#x[0-9A-F]{64}) \})"
OUT = r"o[1-9]\d*\[t\]"
SELECT = re.compile(rf"\(\(({VALUE}) ([=<]) ({VALUE})\) \? \(({OUT}) = ({VALUE})\) : "
                    rf"\(\4 = ({VALUE})\)\)")
BINARY = re.compile(rf"\(({OUT}) = \(({VALUE}) ([+*/%&|-]) ({VALUE})\)\)")
COPY = re.compile(rf"\(({OUT}) = ({VALUE})\)")


def decode(policy):
    text, count = generate(policy)
    text = text.replace(":bv[256]", "")
    prefix = "((o1[0] = i1[0]) && (o2[0] = i2[0])) && (always "
    if not text.startswith(prefix) or not text.endswith(").\n"):
        raise ValueError("bad frame structure")
    rows = []

    def consume(pos, token):
        if not text.startswith(token, pos):
            raise ValueError(f"expected {token} at {pos}")
        return pos + len(token)

    def tree(pos, size):
        if size == 1:
            for pattern in (SELECT, BINARY, COPY):
                match = pattern.match(text, pos)
                if match:
                    rows.append(match.groups())
                    return match.end()
            raise ValueError(f"bad clause at {pos}")
        left = 1 << ((size - 1).bit_length() - 1)
        pos = tree(consume(pos, "("), left)
        pos = tree(consume(pos, " && "), size - left)
        return consume(pos, ")")

    if tree(len(prefix), count) != len(text) - 3:
        raise ValueError("bad equation count")
    return rows


def execute(rows, current, previous, xyz, error, approved, enabled):
    env = {"o1[t-1]": current, "o2[t-1]": previous}
    env.update({f"i{i}[t]": x for i, x in enumerate((*xyz, error, approved, enabled), 3)})

    def read(arg):
        if arg.startswith("{ "):
            return int(arg[2:-2].replace("#x", "0x"), 0)
        return env[arg]

    for row in rows:
        if len(row) == 6:
            a, op, b, out, yes, no = row
            condition = read(a) == read(b) if op == "=" else read(a) < read(b)
            value = read(yes if condition else no)
        elif len(row) == 4:
            out, a, op, b = row
            x, y = read(a), read(b)
            value = {"+": x + y, "-": x - y, "*": x * y, "&": x & y, "|": x | y,
                     "/": x // y if y else MASK, "%": x % y if y else x}[op]
        else:
            out, a = row
            value = read(a)
        if out in env:
            raise ValueError("duplicate assignment")
        env[out] = value & MASK
    return [env[f"o{i}[t]"] for i in range(1, 16)]


def reference(policy, current, previous, xyz, error, approved, enabled):
    if enabled != 1 or approved not in (0, 1) or max(current, previous, *xyz, error) >= 65536:
        return [current, previous] + [0] * 13
    bins = [sum(x > cut for cut in cuts) for x, cuts in zip(xyz, policy["cuts"])]
    sizes = [len(cuts) + 1 for cuts in policy["cuts"]]

    def score(point):
        result = [0] * 4
        for layer in policy["layers"]:
            axes = layer["axes"]
            j = sum(point[a] * math.prod(sizes[b] for b in axes[k + 1:])
                    for k, a in enumerate(axes))
            for action, value in enumerate(layer["rows"][j]):
                result[action] += value
        return result

    offset = max(0, -min(min(score(x)) for x in itertools.product(*(range(n) for n in sizes))))
    scores = score(bins)
    action = scores.index(max(scores))
    kp, ki = policy["kp"], policy["ki"]
    change = ((error - previous) * kp[0] // kp[1]
              + (error - 32768) * ki[0] // ki[1])
    candidate = min(policy["ceiling"], max(0, current + change))
    memory = error
    if abs(error - 32768) <= policy["deadband"]:
        candidate, memory = current, previous
    frozen = int((candidate, memory) == (current, previous))
    commit = int(approved and abs(candidate - current) <= policy["max_change"]
                 and candidate <= policy["ceiling"])
    state = [candidate, memory] if commit else [current, previous]
    return [*state, 1, *bins, *(v + offset for v in scores), action,
            candidate, frozen, commit, offset]


class ControllerTests(unittest.TestCase):
    def test_checked_in_source(self):
        source, count = generate(SAMPLE)
        self.assertEqual(count, 111)
        self.assertEqual(Path(__file__).with_name("controller.tau").read_text(encoding="utf-8"), source)

    def compare(self, policy, cases):
        rows = decode(policy)
        for args in cases:
            with self.subTest(inputs=args):
                self.assertEqual(execute(rows, *args), reference(policy, *args))

    def test_bins_scores_ties_and_multiple_pages(self):
        for scale in (1, 0, 2000):
            policy = copy.deepcopy(SAMPLE)
            for layer in policy["layers"]:
                for row in layer["rows"]:
                    row[:] = [scale * value for value in row]
            if scale == 2000:
                policy["layers"][0]["rows"][0][0] += 1
            grid = itertools.product((0, 10, 11, 25, 26, 65535), (40, 41), (100, 101))
            self.compare(policy, ((500, 32768, xyz, 32780, 1, 1) for xyz in grid))

    def test_signed_rounding_clamping_and_rejected_updates(self):
        cases = itertools.product((0, 500, 1000, 65535), (0, 32768, 65535),
                                  ((1, 41, 30),), (0, 32765, 32766, 32768, 32770, 32771, 65535),
                                  (0, 1), (1,))
        self.compare(SAMPLE, cases)
        self.compare(SAMPLE, [(100, 32768, (0, 0, 0), 32768, 1, 0),
                              (100, 32768, (0, 0, 0), 33000, 2, 1),
                              (100, 32768, (0, MASK, 0), 32768, 1, 1),
                              (100, 32768, (0, 0, 0), MASK, 1, 1)])

    def test_malformed_policy(self):
        for changes in ({"extra": 1}, {"kp": [1, 3]}, {"ki": [True, 1]},
                        {"cuts": [[10, 10], [], []]}, {"layers": []},
                        {"layers": [{"axes": [1, 1], "rows": []}]},
                        {"max_change": -1}, {"ceiling": 65536}):
            with self.assertRaises(ValueError):
                generate({**SAMPLE, **changes})
        policy = copy.deepcopy(SAMPLE)
        policy["layers"][0]["rows"].pop()
        with self.assertRaises(ValueError):
            generate(policy)
        with self.assertRaises(ValueError):
            json.loads('{"kp": 1, "kp": 2}', object_pairs_hook=unique)


if __name__ == "__main__":
    unittest.main()
