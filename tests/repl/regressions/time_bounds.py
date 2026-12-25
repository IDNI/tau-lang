"""Check printed time bounds by enumerating steps, including one past every cut."""

import operator
import random
import re
import subprocess
import sys


REL = {"<": operator.lt, "<=": operator.le, ">": operator.gt,
       ">=": operator.ge, "=": operator.eq, "!=": operator.ne}
ATOM = re.compile(r"\[(t|run|\d+)\s*([<>!]?=|[<>])\s*(t|run|\d+)\]")


def answers(commands):
    result = subprocess.run([sys.argv[1], "--benchmarks", "false", "-X"],
                            input="\n".join([*commands, "q", ""]), text=True,
                            capture_output=True, check=True)
    out = re.sub(r"\033\[[0-9;]*[A-Za-z]", "", result.stdout)
    lines = re.findall(r"^%\d+: (.*)$", out, re.M)
    if len(lines) != len(commands):
        raise AssertionError((commands, out, result.stderr))
    return lines


def steps(clock, atom, domain):
    match = ATOM.fullmatch(atom)
    if not match:
        raise AssertionError(("unexpected time constraint", atom))
    a, op, b = match.groups()
    if a == clock and b.isdecimal():
        return {s for s in domain if REL[op](s, int(b))}
    if b == clock and a.isdecimal():
        return {s for s in domain if REL[op](int(a), s)}
    raise AssertionError((clock, atom))


def check(clock, join, atoms, answer):
    # Beyond the largest numeral both texts are constant. The past of
    # an update can ask about a step before its own step zero as well.
    last = max(map(int, re.findall(r"\d+", " ".join([*atoms, answer]))))
    domain = set(range(-1 if clock == "t" else 0, last + 2))
    both = join == " && "

    def evaluate(parts):
        sets = [steps(clock, atom, domain) for atom in parts]
        return domain.intersection(*sets) if both else set().union(*sets)

    expected = evaluate(atoms)
    if answer in ("T", "F"):
        actual = domain if answer == "T" else set()
    else:
        if not expected or expected == domain:
            raise AssertionError((join.join(atoms), answer, "expected a constant"))
        parts = answer.replace("(", "").replace(")", "").split(join)
        actual = evaluate(parts)
        for i in range(len(parts)):
            if evaluate(parts[:i] + parts[i + 1:]) == actual:
                raise AssertionError((join.join(atoms), answer, "redundant", parts[i]))
    if actual != expected:
        raise AssertionError((join.join(atoms), answer, expected, actual))


def family():
    rng = random.Random(1225)
    for clock in ("t", "run"):
        for join in (" && ", " || "):
            # A point in a meet, a missing point in a union. If printed
            # as two bounds they use the same connective as their peers.
            point = "=" if join == " && " else "!="
            for _ in range(40):
                atoms = []
                for _ in range(rng.randint(3, 8)):
                    a, b = clock, rng.randint(0 if clock == "t" else 1, 12)
                    if rng.randrange(2):
                        a, b = b, a
                    op = rng.choice(("<", "<=", ">", ">=", point))
                    atoms.append(f"[{a} {op} {b}]")
                yield clock, join, atoms


cases = list(family())
commands = ["nnf " + join.join(atoms) for _, join, atoms in cases]
for case, answer in zip(cases, answers(commands)):
    check(*case, answer)

# A temporal body is opaque to some normal forms. Its two bounds are
# separated by a stream test, and only the larger exception should survive.
for form in ("n", "nnf", "cnf", "dnf", "mnf", "pnf", "qelim"):
    for body in ("[t < 2] || o1[t]:bv[1] = 0 || [t < 3]",
                 "[t >= 1] -> o1[t+2]:bv[1] = {0}:bv[1]"):
        question = f"{form} always ({body})"
        first, again = answers([question, f"{form} %1"])
        if first != again or ATOM.findall(first) != [("t", "<", "3")]:
            raise AssertionError((question, first, again))
