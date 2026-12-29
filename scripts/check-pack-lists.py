#!/usr/bin/env python3
"""Check the extern declarations, shards, owners and signatures without a compiler.
Usage: python3 -I scripts/check-pack-lists.py TREE [--warn-only]
"""
import re, sys, os, glob, collections

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tests"))
from oracle_common.cpp import split_args, param_close, params_at, split_last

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

def def_rows(path, rx):
    """Keep row numbers even when a macro call spans lines."""
    txt = strip_comments(read(path))
    line, start = 1, 0
    for m in re.finditer(r"^[ \t]*(" + rx + r")\s*\(", txt, re.M):
        body = txt[m.end():param_close(txt, m.end() - 1)]
        line += txt.count("\n", start, m.start())
        start = m.start()
        yield line, m[1], split_args(body)

def sig_parts(sig):
    """Name, qualifier and parameters. Classes have no parameter list."""
    s = re.sub(r"\s+", " ", sig).strip()
    if s.startswith(("struct ", "class ")):
        m = re.match(r"(?:struct|class) ([\w:]+)<", s)
        if m: return m[1].split("::")[-1], m[1], None
    elif s.endswith(")"):
        i = params_at(s)
        head, params = s[:i].rstrip(), s[i + 1:-1].strip()
        if head.endswith(">"):
            prefix = head[:params_at(head, "<>")]
            m = re.search(r"([\w~]+)\s*$", prefix)
            if m:
                _, qual = split_last(prefix, " ", "<", ">")
                return m[1], qual, [] if params in ("", "void") else split_args(params)
    return None, "", None

class Index:
    """Keep signatures of free templates. A member still reserves its name."""
    def __init__(self, root):
        self.fn = collections.defaultdict(list)
        self.cls = set()
        # those of the parser library, which is no part of this tree
        self.alias = {"trefs": "std::vector<tref>", "htref": "std::shared_ptr<htree>",
            "htrefs": "std::vector<htref>"}
        files = glob.glob(os.path.join(root, "src", "**", "*.h"), recursive=True)
        for d in ("src", "src/boolean_algebras", "src/parser"):
            for e in ("*.hpp", "*.cpp"):
                files.extend(glob.glob(os.path.join(root, d, e)))
        for f in sorted(files):
            b = os.path.basename(f)
            if b == "doctest.h" or b.startswith(("instantiate_", "extern_template_", "pack_extern")):
                continue
            self._scan(f, root)

    def _scan(self, f, root):
        t = strip_comments(read(f))
        self.cls.update(re.findall(r"\b(?:struct|class)\s+(\w+)\b[^;{(]*[{:]", t))
        self.alias.update(re.findall(r"^using (\w+) = ([^;]+);", t, re.M))
        line, start = 1, 0
        for m in re.finditer(r"\b(\w+)\s*(?:<[^;(){}]*>)?\s*\(", t):
            # Reject calls. A template header must still be in the same statement.
            pre = t[max(0, m.start() - 600):m.start()]
            k = pre.rfind("template")
            if k < 0 or ";" in pre[k:] or "}" in pre[k:]: continue
            before = pre.rstrip()
            if before[-1] in ".(=,!|+-" or before.endswith(("->", "return", "template", "new")): continue
            if before.endswith("::") and not before.endswith(">::"): continue
            decls = self.fn[m[1]]
            k += m.start() - len(pre)
            if (k and t[k - 1] != "\n") or before.endswith("::"): continue
            params = t[m.end():param_close(t, m.end() - 1)].strip()
            ps = [] if params in ("", "void") else split_args(params)
            # Even a parameter with a default appears in the explicit instantiation.
            lo = sum("..." not in p for p in ps)
            line += t.count("\n", start, m.start())
            start = m.start()
            decls.append((os.path.relpath(f, root), line, lo, lo if lo == len(ps) else 99, ps))

    def matches(self, param, given):
        """Check concrete types exactly and dependent types by the class names they retain."""
        written = re.sub(r"(?<=[\s&*>])\w+$", "", param.split("=")[0].strip())
        expanded = written
        while True:
            t = re.sub(r"(?<!:)\b\w+\b(?!:)", lambda m: self.alias.get(m[0], m[0]), expanded)
            if t == expanded: break
            expanded = t
        s = plain(expanded)
        if re.fullmatch(r"(?:std::\w+|htree|long|unsigned|int|bool|char|double|[<>,&*])+", s) and s != given:
            return False
        # A name after :: can be a namespace alias. The caller may use the alias itself.
        words = lambda text: set(re.findall(r"(?<!:)\b[A-Za-z_]\w*", text)) - {"const", "node", "tree", "std"}
        has = set(re.findall(r"\w+", given))
        own = words(written)
        return words(expanded) & self.cls <= has or bool(own) and own <= has

GUARD_RX = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$")

def stmts(text, extern):
    """Explicit instantiations with their #if context."""
    raw = text.split("\n")
    # join continuation lines of directives so macro bodies are skipped
    stack, ctxs = [], []
    cont = False
    text_lines = []
    for line in raw:
        was_cont = cont
        cont = line.rstrip().endswith("\\")
        m = GUARD_RX.match(line)
        if m and not was_cont:
            k, rest = m.group(1), re.sub(r"//.*|/\*.*", "", m.group(2)).strip()
            if k in ("if", "ifdef", "ifndef"): stack.append((k + " " + rest))
            elif k in ("elif", "else"):
                if stack: stack[-1] = "!" + stack[-1].split(None, 1)[-1] + ("; " + rest if rest else "")
            elif stack: stack.pop()
        text_lines.append("" if was_cont or line.lstrip().startswith("#") else line)
        ctxs.append(tuple(stack))
    src = strip_comments("\n".join(text_lines))
    rx = re.compile(r"(?<![\w:])" + (r"extern\s+template\s+" if extern else r"template\s+(?!<)(?!extern)") + r"[^;]*;")
    for m in rx.finditer(src):
        ln = src.count("\n", 0, m.start())
        sig = re.sub(r"^(extern\s+)?template\s+", "", m[0]).rstrip(";")
        if not extern and sig.startswith("<"): continue
        if extern and re.match(r"(struct )?idni::(?!tau_lang)|idni::char_class", sig): continue
        # Only the algebra guards apply to both sides of the mirror.
        yield (norm(sig), tuple(x for x in ctxs[ln] if "TAU_PACK_HAS" in x)), (ln + 1, sig)

def check_mirror(root, consumers):
    ext, ins = "src/extern_template_test_pack.h", "src/instantiate_pack.cpp"
    if ext not in consumers or ins not in consumers:
        warn("src", 0, "extern_template_test_pack.h or instantiate_pack.cpp missing; check A skipped"); return
    ek, ik = dict(stmts(consumers[ext], True)), dict(stmts(consumers[ins], False))
    for k, r in ek.items():
        if k not in ik:
            err(ext, r[0],
                "extern template with no matching instantiation in instantiate_pack.cpp (link error): " + r[1][:90])
    for k, r in ik.items():
        if k not in ek:
            err(ins, r[0],
                "instantiation with no extern declaration in extern_template_test_pack.h (tests re-instantiate it): " + r[1][:90])
    # shared pack_core.def consumers define every macro it uses
    core = os.path.join(root, "src/pack_core.def")
    if os.path.exists(core):
        used = set(re.findall(r"^\s*(TAU_PACK_\w+)\s*\(", strip_comments(read(core)), re.M))
        for f, t in consumers.items():
            if "pack_core.def" not in t:
                warn(f, 0, "does not include pack_core.def"); continue
            for u in sorted(used):
                if not re.search(r"#\s*define\s+" + u + r"\b", t):
                    err(f, 0, "includes pack_core.def but does not define " + u)

def check_lists(root, idx, consumers):
    lib = "src/pack_instances.def"
    generated = "src/test_pack_instances.def"
    shards = {os.path.basename(f) for f in glob.glob(os.path.join(root, "src/instantiate_test_pack_*.cpp"))}
    libsig, ids = {}, collections.Counter()
    for f in (lib, generated, "src/test_pack_entries.def"):
        path = os.path.join(root, f)
        if not os.path.exists(path):
            if f not in (lib, generated): err(f, 0, "missing")
            continue
        seen = libsig if f == lib else {}
        pattern = r"TAU_PACK_INST(?:_HOT_ONE|_HOT|_CG|_ONE|_FULL)?" if f == lib else r"TAU_TEST_PACK_(?:INST|LIB)"
        for ln, mac, a in def_rows(path, pattern):
            if f == lib:
                if len(a) < 3: err(f, ln, "malformed row"); continue
                try: ids[int(a[0])] += 1
                except ValueError: err(f, ln, "non-numeric id " + a[0]); continue
            else:
                sh = a[0]
                if f == generated:
                    try: sh = int(sh)
                    except ValueError: err(f, ln, "non-numeric shard"); continue
                if f"instantiate_test_pack_{sh}.cpp" not in shards:
                    err(f, ln, f"shard {sh} has no src/instantiate_test_pack_{sh}.cpp")
            sig = ",".join(a[2:] if f == lib else a[1:])
            n = norm(sig)
            if n in seen:
                why = " (two explicit instantiations)" if f == lib else ""
                err(f, ln, f"duplicate of line {seen[n]}{why}: {sig[:70]}")
            seen[n] = ln
            if f == generated:
                if mac == "TAU_TEST_PACK_LIB" and n not in libsig:
                    err(f, ln, "_LIB row has no row in pack_instances.def (layered build: no owner => link error): " + sig[:80])
                if mac == "TAU_TEST_PACK_INST" and n in libsig:
                    err(f, ln, "_INST row also owned by pack_instances.def line %d (duplicate definition when layered): %s" % (libsig[n], sig[:70]))
            check_entry(idx, f, ln, sig)
        if f == lib:
            dup = [i for i, count in ids.items() if count > 1]
            if dup: err(f, 0, "duplicate ids (shard ownership ambiguous): %s" % dup[:5])
    for h in ("src/extern_template_test_pack.h", "src/instantiate_test_pack.h"):
        if '#include "test_pack_entries.def"' not in consumers.get(h, ""):
            err(h, 0, "does not include test_pack_entries.def (declared without a definition, or the reverse)")

def check_entry(idx, f, ln, sig):
    name, qual, params = sig_parts(sig)
    if name is not None and qual.startswith("idni::") and not qual.startswith("idni::tau_lang::"):
        return          # parser/utility library (idni::...), not part of this tree
    member = ">::" in qual
    if name is None:
        warn(f, ln, "cannot parse signature: " + sig[:70]); return
    if params is None:
        if name not in idx.cls and name not in ("tree",):
            err(f, ln, "class template '%s' not declared in src (removed/renamed?)" % name)
        return
    free = idx.fn.get(name)
    if free is None and member:
        cls = re.search(r"(\w+)<", qual or "")
        if not cls or cls.group(1) not in idx.cls or cls.group(1) == "tree":
            return          # member of a class defined outside this tree (parser library)
    if free is None:
        err(f, ln, "function template '%s' not declared in src (removed/renamed?)" % name); return
    if member: return
    if not free:
        err(f, ln, "function template '%s' is declared in a class only (removed/renamed?)" % name); return
    n = len(params)
    if not any(d[2] <= n <= d[3] for d in free):
        err(f, ln, "'%s' has %d params here but declarations take %s: signature drift? (%s:%d)" % (
            name, n, "/".join(sorted({"%d-%d" % d[2:4] if d[2] != d[3] else str(d[2]) for d in free})),
            free[0][0], free[0][1]))
        return
    given = [plain(p) for p in params]
    def fits(d):
        return d[2] <= n <= d[3] and all(
            idx.matches(p, g)
            for p, g in zip(d[4], given))
    if not any(map(fits, free)):
        err(f, ln, "'%s' takes other types than its declarations: signature drift? (%s:%d)" % (
            name, free[0][0], free[0][1]))

def main():
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    if len(a) != 1: print(__doc__); return 2
    root = a[0]
    idx = Index(root)
    consumers = {f: read(os.path.join(root, f)) for f in (
        "src/extern_template_test_pack.h", "src/instantiate_pack.cpp", "src/program_main.cpp")
        if os.path.exists(os.path.join(root, f))}
    check_mirror(root, consumers)
    test = "src/instantiate_test_pack.h"
    if os.path.exists(os.path.join(root, test)): consumers[test] = read(os.path.join(root, test))
    check_lists(root, idx, consumers)
    for f, l, m in errors: print("ERROR %s:%s: %s" % (f, l, m))
    for f, l, m in warns: print("WARN  %s:%s: %s" % (f, l, m))
    print("check_pack: %d error(s), %d warning(s)" % (len(errors), len(warns)))
    return 1 if errors and "--warn-only" not in sys.argv else 0

if __name__ == "__main__":
    sys.exit(main())
