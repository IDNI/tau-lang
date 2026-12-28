#!/usr/bin/env python3
"""Textual stale-entry checker for the Tau explicit-instantiation "pack".

Usage: python3 -I scripts/check-pack-lists.py TREE [--warn-only]
Read-only, standard library only, no compiler.  Exit 1 on any ERROR.

Checks (file:line reported):
 A. hand-written mirror: `extern template` statements of
    src/extern_template_test_pack.h vs `template` statements of
    src/instantiate_pack.cpp, both directions, per #if guard context;
    pack_core.def consumers define all of its macros.
 B. src/pack_instances.def and src/test_pack_instances.def (generated):
    - ids unique/contiguous, shards inside the shard files that exist
    - duplicate signatures (double explicit instantiation)
    - _LIB row of the test list without a row in pack_instances.def
      (and _INST row that pack_instances.def also owns: two owners)
    - entry names a template that is not declared in src (gone/renamed)
    - entry's parameters match no declaration of that template: their count,
      or a type that the declaration spells without a template parameter
      (signature drift: the extern declaration would match nothing)
 C. src/test_pack_entries.def (hand-written, for all but 64-bit Linux): the
    shards, duplicate signatures, missing templates and parameter counts as
    in B, and both headers that expand the generated list include this one
"""
import re, sys, os, glob, collections

errors, warns = [], []
def err(f, l, m): errors.append((f, l, m))
def warn(f, l, m): warns.append((f, l, m))

def read(p):
    with open(p, encoding="utf-8", errors="replace") as fh:
        return fh.read()

def strip_comments(s):
    """Blank comments and string literals, keeping newlines (line numbers)."""
    # a quote after a digit separates thousands
    return re.sub(r"""//[^\n]*|/\*.*?(?:\*/|\Z)|"(?:\\.|[^"\\])*"|(?<![0-9A-Za-z])'(?:\\.|[^'\\])*'""",
        lambda m: {"/": "\n" * m[0].count("\n"), '"': '""', "'": "' '"}[m[0][0]], s, flags=re.S)

def norm(sig):
    s = re.sub(r"\s+", " ", sig).strip()
    s = s.replace("test_node_t", "tau_pack::node_t")
    s = s.replace("TAU_PACK_NODE", "idni::tau_lang::tau_pack::node_t")
    s = re.sub(r"\b(idni::)?tau_lang::", "", s)
    s = re.sub(r"\bidni::", "", s)
    s = re.sub(r"\bstruct ", "", s)
    s = re.sub(r"\btref\b", "long const*", s)
    s = re.sub(r"\bterm_handle<", "tau_term_bdd_handle<", s)   # alias used in the test list
    s = re.sub(r"\bbv\b", "cvc5::Term", s)                    # bv == cvc5::Term in this pack
    s = re.sub(r"\bint_t\b", "long", s)
    s = re.sub(r"\bint64_t\b", "long", s)
    s = re.sub(r"\bsize_t\b", "unsigned long", s)
    s = re.sub(r"\bconst\s+(\w[\w:]*)\s*&", r"\1 const&", s)
    s = re.sub(r"\s*([<>,()*&])\s*", r"\1", s)
    s = s.replace(">>", ">").replace(">>", ">")
    s = re.sub(r"\bstd::allocator<[^<>]*>", "A", s)   # allocator args differ in spelling
    return s

def plain(s):
    """A type without `const`, without its namespace here and without the
    arguments that a container has by default."""
    s = re.sub(r"\b(?:const|struct)\b|\b(?:idni|tau_lang)::", " ", s)
    while m := re.search(r",\s*std::(?:allocator|less|char_traits|hash|equal_to)<", s):
        i, d = m.end(), 1
        while d: d += {"<": 1, ">": -1}.get(s[i], 0); i += 1
        s = s[:m.start()] + s[i:]
    s = re.sub(r"\s*([<>,&*])\s*", r"\1", s.strip())
    for a, b in (("std::basic_string_view<char>", "std::string_view"),
            ("std::__cxx11::basic_stringstream<char>", "std::stringstream"),
            ("tref", "long*"), ("int64_t", "long"), ("size_t", "unsigned long"),
            ("int_t", "int")):
        s = re.sub(r"(?<![\w:])" + a + (r"\b" if a[-1].isalnum() else ""), b, s)
    return s

# ---------------------------------------------------------------- def rows
def split_args(s):
    """Split on top-level commas ((), <>, []); `>` of `->`/`>>`-free text only."""
    out, d, cur = [], 0, []
    for ch in s:
        if ch in "(<[": d += 1
        elif ch in ")>]": d -= 1
        if ch == "," and d == 0:
            out.append("".join(cur)); cur = []
        else:
            cur.append(ch)
    out.append("".join(cur))
    return [a.strip() for a in out]

def def_rows(path, rx):
    """Rows `MACRO(args...)` (may span lines).  Yields (line, macro, [args])."""
    txt = strip_comments(read(path))
    rows = []
    for m in re.finditer(r"^[ \t]*(" + rx + r")\s*\(", txt, re.M):
        i, d = m.end(), 1
        while i < len(txt) and d:
            d += {"(": 1, ")": -1}.get(txt[i], 0); i += 1
        body = txt[m.end():i - 1]
        rows.append((txt.count("\n", 0, m.start()) + 1, m.group(1), split_args(body)))
    return rows

def params_at(s):
    """Where the parameter list of the function signature `s` opens."""
    d, i = 0, len(s) - 1
    while i >= 0:
        d += {")": 1, "(": -1}.get(s[i], 0)
        if d == 0: break
        i -= 1
    return i

def sig_parts(sig):
    """-> (kind, name, nparams or None) of an instantiation signature."""
    s = re.sub(r"\s+", " ", sig).strip()
    if s.startswith(("struct ", "class ")):
        m = re.match(r"(?:struct|class) ([\w:]+)<", s)
        q = m.group(1) if m else ""
        return "class", (q.split("::")[-1] if m else None), q
    # function: last top-level (...) is the parameter list
    if not s.endswith(")"): return "other", None, ""
    i = params_at(s)
    params = s[i + 1:-1].strip()
    head = s[:i].rstrip()
    n = 0 if params in ("", "void") else len(split_args(params))
    if not head.endswith(">"): return "fn", None, (n, "")
    d, j = 0, len(head) - 1
    while j >= 0:
        d += {">": 1, "<": -1}.get(head[j], 0)
        if d == 0: break
        j -= 1
    m = re.search(r"([\w~]+)\s*$", head[:j])
    # qualifier = last depth-0 token of the head: `ns::Class<..>::name`
    d, k = 0, len(pre := head[:j]) - 1
    while k >= 0:
        ch = pre[k]
        d += {">": 1, "<": -1}.get(ch, 0)
        if d == 0 and ch == " ": break
        k -= 1
    return "fn", (m.group(1) if m else None), (n, pre[k + 1:])

# ---------------------------------------------------------- source index
class Index:
    """name -> list of (file, line, min_params, max_params, params, free) of
    declarations that follow a `template` header, `free` for one that starts its
    line and so is no member; also class/struct template names and aliases."""
    def __init__(self, root):
        self.fn = collections.defaultdict(list)
        self.cls = set()
        # those of the parser library, which is no part of this tree
        self.alias = {"trefs": "std::vector<tref>", "htref": "std::shared_ptr<htree>",
            "htrefs": "std::vector<htref>"}
        files = []
        for d in ("src", "src/boolean_algebras", "src/parser"):
            for e in ("*.h", "*.hpp", "*.cpp"):
                files += glob.glob(os.path.join(root, d, e))
        files += glob.glob(os.path.join(root, "src", "**", "*.h"), recursive=True)
        seen = set()
        for f in sorted(files):
            if f in seen: continue
            seen.add(f)
            b = os.path.basename(f)
            # doctest.h is put into src by the configure step of the suites
            if b == "doctest.h" or b.startswith(
                    ("instantiate_", "extern_template_", "pack_extern")):
                continue
            self._scan(f, root)

    def _scan(self, f, root):
        t = strip_comments(read(f))
        for m in re.finditer(r"\b(?:struct|class)\s+(\w+)\b[^;{(]*[{:]", t):
            self.cls.add(m.group(1))
        self.alias.update(re.findall(r"^using (\w+) = ([^;]+);", t, re.M))
        for m in re.finditer(r"\b(\w+)\s*(?:<[^;(){}]*>)?\s*\(", t):
            name = m.group(1)
            # needs a `template` header within the preceding ~600 chars with no `;`/`}` between
            before = t[:m.start()].rstrip()
            if before and (before[-1] in ".(=,!|+-" or (before.endswith("::") and not before.endswith(">::")) or before.endswith(("->", "return", "template", "new", "co_return"))):
                continue            # call site, not a declaration
            pre = t[max(0, m.start() - 600):m.start()]
            k = pre.rfind("template")
            if k < 0 or re.search(r"[;}]", pre[k:].split(">", 1)[-1] if False else pre[k:]) and \
                    not re.search(r"template\s*<[^;{}]*>\s*[^;{}]*$", pre[k:]):
                continue
            i, d = m.end(), 1
            while i < len(t) and d:
                d += {"(": 1, ")": -1}.get(t[i], 0); i += 1
            params = t[m.end():i - 1].strip()
            ps = []
            if params in ("", "void"):
                lo = hi = 0
            else:
                ps = split_args(params)
                hi = len(ps)
                # an instantiation names a parameter with a default too
                lo = sum(1 for p in ps if "..." not in p)
                if any(p.startswith("...") or p.endswith("...") or "..." in p for p in ps):
                    hi = 99
            k = m.start() - len(pre) + k
            self.fn[name].append((os.path.relpath(f, root), t.count("\n", 0, m.start()) + 1,
                lo, hi, ps, (k == 0 or t[k - 1] == "\n") and not before.endswith("::")))

    @staticmethod
    def written(param):
        """The type of a declared parameter as it is written, without the name."""
        return re.sub(r"(?<=[\s&*>])\w+$", "", param.split("=")[0].strip())

    def unaliased(self, param):
        """The same with the aliases of src written out."""
        s = self.written(param)
        while (t := re.sub(r"(?<!:)\b\w+\b(?!:)", lambda m: self.alias.get(m[0], m[0]), s)) != s: s = t
        return s

    def names_kept(self, param, given):
        """Does the type `given` of a list name every class of src that the
        declared parameter names, or the parameter's own words? `node` is left
        out, the template parameter of nearly every declaration, and so is a
        name behind `::`, which may be an alias of its namespace."""
        words = lambda s: set(re.findall(r"(?<!:)\b[A-Za-z_]\w*", s)) - {"const", "node", "tree", "std"}
        has = set(re.findall(r"\w+", given))
        own = words(self.written(param))
        return words(self.unaliased(param)) & self.cls <= has or bool(own) and own <= has

    def spelled(self, param):
        """The type of a declared parameter as `plain` gives it; None where it
        names more than built-in types and those of the standard library."""
        s = plain(self.unaliased(param))
        known = r"(?:std::\w+|htree|long|unsigned|int|bool|char|double|[<>,&*])+"
        return s if s and re.fullmatch(known, s) else None

# ---------------------------------------------------------------- A
GUARD_RX = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$")

def stmts(path, extern):
    """Explicit instantiation statements with their #if context.
    extern=True: `extern template ...;`  False: `template struct|ret ...;`"""
    raw = read(path).split("\n")
    # join continuation lines of directives so macro bodies are skipped
    stack, out, buf, bstart, ctx = [], [], [], 0, None
    cont = False
    text_lines = []
    for ln, line in enumerate(raw, 1):
        was_cont = cont
        cont = line.rstrip().endswith("\\")
        m = GUARD_RX.match(line)
        if m and not was_cont:
            k, rest = m.group(1), re.sub(r"//.*|/\*.*", "", m.group(2)).strip()
            if k in ("if", "ifdef", "ifndef"): stack.append((k + " " + rest))
            elif k in ("elif", "else"):
                if stack: stack[-1] = "!" + stack[-1].split(None, 1)[-1] + ("; " + rest if rest else "")
            elif stack: stack.pop()
            text_lines.append((ln, "", tuple(stack))); continue
        if was_cont or line.lstrip().startswith("#"):
            text_lines.append((ln, "", tuple(stack))); continue
        text_lines.append((ln, line, tuple(stack)))
    src = strip_comments("\n".join(l for _, l, _ in text_lines))
    ctxs = [(c) for _, _, c in text_lines]
    pos = 0
    rx = re.compile(r"(?<![\w:])" + (r"extern\s+template\s+" if extern else r"template\s+(?!<)(?!extern)") + r"[^;]*;")
    for m in rx.finditer(src):
        ln = src.count("\n", 0, m.start())
        if not extern and re.match(r"template\s+(?:<)", m.group(0)): continue
        out.append((ln + 1, re.sub(r"^(extern\s+)?template\s+", "", m.group(0)).rstrip(";"), ctxs[ln]))
    return out

def check_mirror(root):
    ext = os.path.join(root, "src/extern_template_test_pack.h")
    ins = os.path.join(root, "src/instantiate_pack.cpp")
    if not (os.path.exists(ext) and os.path.exists(ins)):
        warn("src", 0, "extern_template_test_pack.h or instantiate_pack.cpp missing; check A skipped"); return
    E = stmts(ext, True); I = stmts(ins, False)
    def key(r):
        # drop the namespace/TAU_USE_DOCTEST contexts that only one side has
        g = tuple(x for x in r[2] if "TAU_PACK_HAS" in x)
        return (norm(r[1]), g)
    E = [r for r in E if not re.match(r"(struct )?idni::(?!tau_lang)|idni::char_class", r[1])]
    ek = {key(r): r for r in E}; ik = {key(r): r for r in I}
    for k, r in ek.items():
        if k not in ik:
            err("src/extern_template_test_pack.h", r[0],
                "extern template with no matching instantiation in instantiate_pack.cpp (link error): " + r[1][:90])
    for k, r in ik.items():
        if k not in ek:
            err("src/instantiate_pack.cpp", r[0],
                "instantiation with no extern declaration in extern_template_test_pack.h (tests re-instantiate it): " + r[1][:90])
    # shared pack_core.def consumers define every macro it uses
    core = os.path.join(root, "src/pack_core.def")
    if os.path.exists(core):
        used = set(re.findall(r"^\s*(TAU_PACK_\w+)\s*\(", strip_comments(read(core)), re.M))
        for f in ("src/extern_template_test_pack.h", "src/instantiate_pack.cpp", "src/program_main.cpp"):
            p = os.path.join(root, f)
            if not os.path.exists(p): continue
            t = read(p)
            if "pack_core.def" not in t:
                warn(f, 0, "does not include pack_core.def"); continue
            for u in sorted(used):
                if not re.search(r"#\s*define\s+" + u + r"\b", t):
                    err(f, 0, "includes pack_core.def but does not define " + u)

# ---------------------------------------------------------------- B
def check_lists(root, idx):
    lib = os.path.join(root, "src/pack_instances.def")
    tst = os.path.join(root, "src/test_pack_instances.def")
    shards = {int(m.group(1)) for f in glob.glob(os.path.join(root, "src/instantiate_test_pack_*.cpp"))
              for m in [re.search(r"_(\d+)\.cpp$", f)] if m}
    libsig = {}
    if os.path.exists(lib):
        rows = def_rows(lib, r"TAU_PACK_INST_(?:HOT_ONE|HOT|CG|ONE|FULL)|TAU_PACK_INST")
        ids = []
        seen = {}
        for ln, mac, a in rows:
            if len(a) < 3: err("src/pack_instances.def", ln, "malformed row"); continue
            try: ids.append((int(a[0]), ln))
            except ValueError: err("src/pack_instances.def", ln, "non-numeric id " + a[0]); continue
            sig = ",".join(a[2:])
            n = norm(sig)
            if n in seen: err("src/pack_instances.def", ln, "duplicate of line %d (two explicit instantiations): %s" % (seen[n], sig[:70]))
            seen[n] = ln; libsig[n] = ln
            check_entry(idx, "src/pack_instances.def", ln, sig)
        dup = [i for i, c in collections.Counter(i for i, _ in ids).items() if c > 1]
        if dup: err("src/pack_instances.def", 0, "duplicate ids (shard ownership ambiguous): %s" % dup[:5])
    if os.path.exists(tst):
        seen = {}
        for ln, mac, a in def_rows(tst, r"TAU_TEST_PACK_INST|TAU_TEST_PACK_LIB"):
            try: sh = int(a[0])
            except ValueError: err("src/test_pack_instances.def", ln, "non-numeric shard"); continue
            sig = ",".join(a[1:]); n = norm(sig)
            if shards and sh not in shards:
                err("src/test_pack_instances.def", ln, "shard %d has no src/instantiate_test_pack_%d.cpp" % (sh, sh))
            if n in seen: err("src/test_pack_instances.def", ln, "duplicate of line %d: %s" % (seen[n], sig[:70]))
            seen[n] = ln
            in_lib = n in libsig
            if mac == "TAU_TEST_PACK_LIB" and not in_lib:
                err("src/test_pack_instances.def", ln, "_LIB row has no row in pack_instances.def (layered build: no owner => link error): " + sig[:80])
            if mac == "TAU_TEST_PACK_INST" and in_lib:
                err("src/test_pack_instances.def", ln, "_INST row also owned by pack_instances.def line %d (duplicate definition when layered): %s" % (libsig[n], sig[:70]))
            check_entry(idx, "src/test_pack_instances.def", ln, sig)

def check_entries(root, idx):
    f = "src/test_pack_entries.def"
    if not os.path.exists(os.path.join(root, f)): err(f, 0, "missing"); return
    seen = {}
    for ln, _, a in def_rows(os.path.join(root, f), r"TAU_TEST_PACK_INST|TAU_TEST_PACK_LIB"):
        sig = ",".join(a[1:]); n = norm(sig)
        if not os.path.exists(os.path.join(root, "src/instantiate_test_pack_%s.cpp" % a[0])):
            err(f, ln, "shard %s has no src/instantiate_test_pack_%s.cpp" % (a[0], a[0]))
        if n in seen: err(f, ln, "duplicate of line %d: %s" % (seen[n], sig[:70]))
        seen[n] = ln
        check_entry(idx, f, ln, sig)
    for h in ("src/extern_template_test_pack.h", "src/instantiate_test_pack.h"):
        if '#include "test_pack_entries.def"' not in read(os.path.join(root, h)):
            err(h, 0, "does not include test_pack_entries.def (declared without a definition, or the reverse)")

def check_entry(idx, f, ln, sig):
    kind, name, n = sig_parts(sig)
    if kind == "class": qual = n; n = None
    elif kind == "fn" and isinstance(n, tuple): n, qual = n
    else: qual = ""
    if name is not None and qual.startswith("idni::") and not qual.startswith("idni::tau_lang::"):
        return          # parser/utility library (idni::...), not part of this tree
    if name is not None and re.search(r">::\s*[\w~]+\s*$", qual + name) or (qual and ">::" in qual):
        member = True
    else:
        member = False
    if name is None:
        warn(f, ln, "cannot parse signature: " + sig[:70]); return
    if kind == "class":
        if name not in idx.cls and name not in ("tree",):
            err(f, ln, "class template '%s' not declared in src (removed/renamed?)" % name)
        return
    decls = idx.fn.get(name)
    if not decls and member:
        mc = re.findall(r"([\w]+)<[^;]*?>::\s*$", (qual or ""))
        cls = re.search(r"(\w+)<", qual or "")
        if not cls or cls.group(1) not in idx.cls or cls.group(1) == "tree":
            return          # member of a class defined outside this tree (parser library)
    if not decls:
        err(f, ln, "function template '%s' not declared in src (removed/renamed?)" % name); return
    if member: return
    free = [d for d in decls if d[5]]
    if not free:
        err(f, ln, "function template '%s' is declared in a class only (removed/renamed?)" % name); return
    if not any(d[2] <= n <= d[3] for d in free):
        err(f, ln, "'%s' has %d params here but declarations take %s: signature drift? (%s:%d)" % (
            name, n, "/".join(sorted({"%d-%d" % d[2:4] if d[2] != d[3] else str(d[2]) for d in free})),
            free[0][0], free[0][1]))
        return
    given = [plain(p) for p in split_args(sig[params_at(sig) + 1:-1])]
    def fits(d):
        return d[2] <= n <= d[3] and all(
            idx.spelled(p) in (None, g) and idx.names_kept(p, g)
            for p, g in zip(d[4], given))
    if not any(map(fits, free)):
        err(f, ln, "'%s' takes other types than its declarations: signature drift? (%s:%d)" % (
            name, free[0][0], free[0][1]))

def main():
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    if len(a) != 1: print(__doc__); return 2
    root = a[0]
    idx = Index(root)
    check_mirror(root); check_lists(root, idx); check_entries(root, idx)
    for f, l, m in errors: print("ERROR %s:%s: %s" % (f, l, m))
    for f, l, m in warns: print("WARN  %s:%s: %s" % (f, l, m))
    print("check_pack: %d error(s), %d warning(s)" % (len(errors), len(warns)))
    return 1 if errors and "--warn-only" not in sys.argv else 0

if __name__ == "__main__":
    sys.exit(main())
