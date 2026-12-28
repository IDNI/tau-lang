"""Text of C++ types and demangled pack signatures. No compiler or build state."""

# C++ spelling -> plugin guard suffix. The library leaves bv spelled cvc5::Term.
GUARD = {name: name.removesuffix("_ba").upper()
         for name in ("sbf_ba", "bv", "qint", "qlt", "nlang_ba", "hsb", "str_ba")}
PLUGIN = {g.lower(): g for g in GUARD.values()}
PROBE = "_ZN4idni8tau_lang1fITkNS0_8NodeTypeENS0_4nodeIJNS0_4BoolEEEEEEvPKl"

# Demanglers differ on the parameter list of bdd_options and on > > vs >>.
SBF = (r"std::shared_ptr<idni::tau_lang::bdd_handle<idni::tau_lang::Bool, "
    r"idni::tau_lang::bdd_options(?:<\(unsigned char\)\d+>)?"
    r"\{\(unsigned char\)18, \(unsigned char\)(?:12|32)\}> ?>")

def demangled(text):
    """Some demanglers also spell the default zero member fixed_ids."""
    return text.replace("(unsigned char)32, false}", "(unsigned char)32}").splitlines()


def depth_split(s, sep, opens="<(", closes=">)"):
    """Top-level fields, preserving spaces and empty fields."""
    out, start, depth = [], 0, 0
    for i, ch in enumerate(s):
        if ch in opens:
            depth += 1
        elif ch in closes:
            depth -= 1
        elif ch == sep and not depth:
            out.append(s[start:i])
            start = i + 1
    return out + [s[start:]]


def split_args(s):
    """Source arguments also nest brackets. For text free of -> and shifts."""
    return [a.strip() for a in depth_split(s, ",", "<([", ">)]")]


def param_open(s):
    """First parameter list outside a template argument."""
    depth = 0
    for i, ch in enumerate(s):
        if ch == "<":
            depth += 1
        elif ch == ">":
            depth -= 1
        elif ch == "(" and not depth:
            return i
    return -1


def param_close(s, start):
    depth = 0
    for i in range(start, len(s)):
        if s[i] == "(":
            depth += 1
        elif s[i] == ")":
            depth -= 1
            if not depth:
                return i
    return -1


def params_at(s, pair="()"):
    """Match the final parameter or template list, even after nested lists."""
    depth = 0
    for i in range(len(s) - 1, -1, -1):
        if s[i] == pair[1]: depth += 1
        elif s[i] == pair[0]: depth -= 1
        if not depth: return i
    return -1


def split_last(s, sep=" ", opens="<(", closes=">)"):
    """Split a return type from a name, or a qualifier from its member."""
    depth = 0
    for i in range(len(s) - 1, -1, -1):
        if s[i] in closes:
            depth += 1
        elif s[i] in opens:
            depth -= 1
        elif not depth and s.startswith(sep, i):
            return s[:i], s[i + len(sep):]
    return "", s


def member_of(qn):
    """The class of a member a::b<x>::f, empty when it has none."""
    return split_last(qn, "::", "<", ">")[0]
