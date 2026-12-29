#!/usr/bin/env python3
# See scripts/README.md for the input build and the ownership check.
import argparse, collections, glob, json, os, re, shlex, shutil, subprocess, sys, zlib

ap = argparse.ArgumentParser()
ap.add_argument("build")
# 1 KB: a function that large is not inlined anyway, so declaring it extern
# costs no speed, and the functions above it hold 95 % of the code
ap.add_argument("--min-bytes", type=int, default=1024)
ap.add_argument("--suites", action="store_true",
	help="also list the functions over a node that two suites or more emit: the"
		" build's suites are compiled")
ap.add_argument("--not-whole", nargs="*", default=[],
	help="class templates that cannot be instantiated as a whole")
ap.add_argument("--static-too", action="store_true",
	help="also list templates the objects hold with internal linkage: for objects"
		" older than the removal of their static")
ap.add_argument("--cxxfilt", default=os.environ.get("CXXFILT", "llvm-cxxfilt"))
ap.add_argument("--nm", default=os.environ.get("NM", "nm"))
ap.add_argument("--out", default=None)
a = ap.parse_args()
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(root, "tests"))
from oracle_common.cpp import (GUARD, PROBE, SBF, demangled, depth_split, member_of,
    param_close, param_open, params_at, split_last)
src = os.path.join(root, "src")
out_path = a.out or os.path.join(src, "pack_instances.def")

objdir = os.path.join(a.build, "src", "CMakeFiles", "TAU_static.dir")
LIB = [os.path.join(objdir, "instantiate_pack.cpp.o")]
CG = [os.path.join(objdir, "program_main.cpp.o")]
LAYERED = not os.path.exists(LIB[0])
if LAYERED:
	# the shards hold the same closure: a function without a line is in each
	# shard that uses it
	LIB = sorted(glob.glob(os.path.join(objdir, "**", "instantiate_pack_shard_*.cpp.o"),
		recursive=True))
	CG = []
for o in LIB + CG:
	if not os.path.exists(o): sys.exit(f"{o}: missing; build it first")
if not LIB: sys.exit(f"{objdir}: no instantiation unit; build TAU_static first")

pack_h = os.path.join(a.build, "generated", "include", "tau_pack.h")
if not os.path.exists(pack_h): sys.exit(f"{pack_h}: missing")
m = re.search(r"#define TAU_PACK_FULL_BAS (.*)", open(pack_h).read())
FULL_BAS = m.group(1).strip()

if not shutil.which(a.cxxfilt): sys.exit(f"{a.cxxfilt}: not found (set --cxxfilt)")
got = subprocess.run([a.cxxfilt], input=PROBE, capture_output=True, text=True).stdout
if "idni::tau_lang::f<" not in got:
	sys.exit(f"{a.cxxfilt} cannot demangle constrained templates; use llvm-cxxfilt 17+")

def weak_symbols(objs):
	"""mangled name -> size of each weak (out-of-line template) function"""
	d = {}
	for obj in objs:
		res = subprocess.run([a.nm, "-S", "--defined-only", obj],
			capture_output=True, text=True, check=True).stdout
		for l in res.splitlines():
			p = l.split()
			if len(p) == 4 and (p[2] in "W" or p[2] == "t" and a.static_too):
				d[p[3]] = max(d.get(p[3], 0), int(p[1], 16))
	return d

# the header directories the instantiation unit compiled with: src, the
# generated pack and parser headers, and the parser library's own
cc = os.path.join(a.build, "compile_commands.json")
inc_dirs = [src]
if os.path.exists(cc):
	for e in json.load(open(cc)):
		if re.search(r"/instantiate_pack(_shard_0)?\.cpp$", e["file"]):
			args = shlex.split(e["command"])
			for i, x in enumerate(args):
				if x in ("-I", "-isystem"): inc_dirs.append(args[i + 1])
				elif x.startswith("-I") and len(x) > 2: inc_dirs.append(x[2:])
			break
inc_dirs = [d for d in dict.fromkeys(inc_dirs) if os.path.isdir(d)
	and "/boost/" not in d and "/cvc5/" not in d]
# Qualified lookup cannot see hidden friends. Index column-zero declarations
# while the header is in hand, retaining the first spelling of a class key.
declared, class_keys = set(), {}
for d in inc_dirs:
	for dp, _, files in os.walk(d):
		for h in files:
			if not h.endswith(".h") or h in ("tau.h", "undefs.h"): continue
			text = open(os.path.join(dp, h), errors="replace").read()
			for key, name in re.findall(r"^(struct|class)\s+(\w+)", text, re.M):
				class_keys.setdefault(name, key)
			for line in re.findall(r"^[A-Za-z_][^\n;{}]*(?:\s*\()?", text, re.M):
				declared.update(re.findall(r"(?:^|[ *&>])(\w+)\s*\(", line))

# Small members called throughout the engine must stay inline.
HOT_CLASSES = ("tree", "get_hook")

# Class templates over a node that no hand-written list names are listed too
# when they have this much code, most of it in members that are listed-size
# functions themselves (a class of small members stays inline where it is
# used, like the hot ones). The tree and traverser classes of the parser library
# stay out for the same reason.
CLASS_MIN_BYTES = 8 << 10
CLASS_BIG_SHARE = 0.8
# classes with a member that does not compile for every node: an explicit
# instantiation would compile all members, used or not
NOT_WHOLE = set(a.not_whole)

lib = weak_symbols(LIB)
if a.suites:
	# what the suites instantiate over the fixture packs and the library does not
	count, size = collections.Counter(), {}
	for o in glob.glob(os.path.join(a.build, "tests", "**", "*.cpp.o"), recursive=True):
		if "/TAU_test_" in o: continue
		for sym, z in weak_symbols([o]).items():
			if "4nodeI" in sym: count[sym] += 1; size[sym] = max(z, size.get(sym, 0))
	extra = {sym: size[sym] for sym, k in count.items() if k > 1 and sym not in lib}
	print(f"{len(extra)} functions of two suites or more", file=sys.stderr)
	lib.update(extra)
cg = {k: v for k, v in weak_symbols(CG).items() if k not in lib}
# A shard alone cannot distinguish codegen from core, or tell whether a
# fixture pack can instantiate a function.
old = re.findall(r"^TAU_PACK_INST(\w*)\(\d+, (\d+), (.*)\)$",
	open(os.path.join(src, "pack_instances.def")).read(), re.M)
known_full = {t for kind, _, t in old if kind == "_FULL"}
known_cg = {t for kind, _, t in old if kind == "_CG" and LAYERED}
names = list(lib) + list(cg)
dem = demangled(subprocess.run([a.cxxfilt], input="\n".join(names), capture_output=True,
	text=True, check=True).stdout)
assert len(dem) == len(names)

STR = ("std::__cxx11::basic_string<char, std::char_traits<char>, "
	"std::allocator<char>>")
LOCAL = ("'lambda", "'unnamed", "'block", "(anonymous namespace)", "{lambda",
	"{unnamed", "$_", "::{", ")::", "typeinfo for", "vtable for", "thunk to",
	"guard variable", "decltype(", "TLS ", "...")

def split_name(qn):
	"""(qualifier, name) of a template-id such as a::b<x>::f<y>"""
	i = params_at(qn, "<>")
	return split_last(qn[:i] if i >= 0 else qn, "::", "<", ">")


# the pack node as the demangler spells it, after the sbf replacement: the
# argument of a pack_core.def function, which takes the pack node only
pack_node = None
for d in dem:
	mm = re.search(r"idni::tau_lang::is_ltl_aba_realizable<(.*)>\(", d)
	if mm:
		pack_node = re.sub(SBF, "idni::tau_lang::sbf_ba", mm.group(1))
		break
if not pack_node: sys.exit("no is_ltl_aba_realizable<...> in instantiate_pack.cpp.o")
PACK = "idni::tau_lang::tau_pack::node_t"

def spell(d):
	s = re.sub(SBF, "idni::tau_lang::sbf_ba", d).replace(STR, "std::string")
	s = s.replace("[abi:cxx11]", "")
	return s.replace(pack_node, PACK)

# the node arguments the hand-written lists name, spelled as above
inst = open(os.path.join(src, "instantiate_pack.cpp")).read()
nodes = {}
algebra = {"bv": "cvc5::Term", "Bool": "idni::tau_lang::Bool", "sbf_ba": "idni::tau_lang::sbf_ba"}
for alias, ty in re.findall(r"using (\w+_node_t) = ([^;]+);", inst):
	if ty == "tau_pack::node_t":
		nodes[alias] = PACK
		continue
	m = re.fullmatch(r"node<(.+)>", ty)
	args = m[1].split(", ") if m else []
	if not args or not all(x in algebra for x in args):
		sys.exit(f"instantiate_pack.cpp: unknown node alias {alias} = {ty}")
	nodes[alias] = "idni::tau_lang::node<" + ", ".join(map(algebra.get, args)) + ">"
classes = []
for c, arg in re.findall(r"^template struct (\w+)\s*<(.+)>;", inst, re.M):
	m = re.fullmatch(r"(\w+)<(\w+)>", arg.strip())
	classes.append((c, f"idni::tau_lang::{m[1]}<{nodes[m[2]]}>" if m else nodes[arg.strip()]))
forced_fn = {(fn, nodes[node]) for fn, node in re.findall(
	r"^template [^;]*?\b(\w+)\s*<(\w+_node_t)>\s*\(", inst, re.M)}
classes += [(c, PACK) for c in ("table_step_provider", "interpreter", "io_context")]
core = re.sub(r"//.*", "", open(os.path.join(src, "pack_core.def")).read())
classes.extend((c, PACK) for c in re.findall(r"TAU_PACK_CLASS\((\w+)\)", core))
forced_fn.update((fn, PACK) for fn in re.findall(r"TAU_PACK_FN\([^,]+,\s*(\w+)\s*,", core))
if "TAU_PACK_TAU_BA()" in core:
	base = re.match(r"idni::tau_lang::node<idni::tau_lang::tau_ba<(.*?)>, ", pack_node)
	classes.append(("tau_ba", base[1]))
classes = list(dict.fromkeys(classes))
class_prefix = {f"idni::tau_lang::{c}<{arg}>::": (c, arg) for c, arg in classes}

weight = collections.Counter()   # class -> bytes of its members
auto = {}                        # class not on a hand-written list, spelled ->
                                 # [bytes, bytes in members of min_bytes, core]
core_class = set()               # classes the core unit instantiates
rows = {}                        # signature -> [weight, cg, symbol count, forced]
local = []                       # (spelling, size) of lambdas and local types
skipped = collections.Counter(); skipped_bytes = collections.Counter()
for n, d in zip(names, dem):
	size = lib.get(n, cg.get(n))
	is_cg = n not in lib
	s = spell(d)
	p = param_open(s)
	head = s[:p] if p > 0 else s
	toks = depth_split(head, " ")
	qn = toks[-1]
	if len(toks) < 2:
		owner = next((v for k, v in class_prefix.items() if qn.startswith(k)), None)
		if owner:
			weight[owner] += size
			if not is_cg: core_class.add(owner)
			continue
		cls = member_of(qn)
		if p > 0 and cls.startswith("idni::tau_lang::") and cls.endswith(">") and not any(x in s for x in LOCAL):
			c = auto.setdefault(cls, [0, 0, False])
			c[0] += size; c[1] += size if size >= a.min_bytes else 0
			c[2] = c[2] or not is_cg
	why = None
	if p < 0: why = "no parameter list"
	elif any(x in s for x in LOCAL): why = "local entity"
	elif re.search(r"\boperator\b", qn): why = "operator"
	elif "{" in s: why = "value argument the source cannot spell"
	elif "const(&)(" in s: why = "reference to a const function type"
	elif len(toks) < 2: why = "member of a class template (no return type)"
	elif not qn.startswith("idni::"): why = "outside idni::"
	elif not qn.endswith(">"): why = "not a template-id"
	else:
		q = param_close(s, p)
		tail = s[q + 1:].strip()
		if q < 0 or tail not in ("", "const"): why = "qualifiers"
	qual, fname = split_name(qn) if not why else ("", None)
	# a namespace-scope function (its qualifier names no class template) must
	# be declared at namespace scope; a hidden friend is not found by name
	if fname and "<" not in qual and fname not in declared:
		why = "no namespace-scope declaration"
	forced = False
	if not why:
		targ = qn[params_at(qn, "<>") + 1:-1]
		forced = "<" not in qual and any(fname == f
			and (targ == node or targ.startswith(node + ",")) for f, node in forced_fn)
		if size < a.min_bytes and not forced: why = f"smaller than {a.min_bytes} bytes"
	if why:
		skipped[why] += 1; skipped_bytes[why] += size
		if why == "local entity": local.append((s, size))
		continue
	# The two symbol maps are disjoint and lib comes first. The first
	# occurrence fixes codegen ownership, and every further symbol is distinct.
	r = rows.setdefault(s, [0, is_cg, 0, forced])
	r[0] += size; r[2] += 1

# two templates whose specializations demangle alike would make the line
# ambiguous; drop them (a forced one stays, as the hand-written list names it)
for s in [s for s, r in rows.items() if r[2] > 1 and not r[3]]:
	skipped["ambiguous spelling"] += 1; skipped_bytes["ambiguous spelling"] += rows[s][0]
	del rows[s]

# every function a hand-written list names must be on the list
for f, node in forced_fn:
	if not any(r[3] and re.search(rf"::{f}<", s) for s, r in rows.items()):
		sys.exit(f"{f}<{node}>: named by a hand-written list but not found")
for c, arg in classes:
	if weight[(c, arg)] == 0: sys.exit(f"{c}<{arg}>: no members found")

# a lambda or a local type is compiled with the function that encloses it, so
# its code counts toward that function's weight: the spelling of a local entity
# names its enclosing function, `f<...>(...)::'lambda'...`
by_name = {}
for s in rows:
	p = param_open(s)
	qn = depth_split(s[:p], " ")[-1]
	by_name[s[p - len(qn):]] = s
attributed = 0
for s, size in local:
	for mm in re.finditer(r"\)::", s):
		i = mm.start() + 1
		j = next((j for j in (m2.start() for m2 in re.finditer("idni::", s[:i]))
			if s[j:i] in by_name), None)
		if j is not None:
			rows[by_name[s[j:i]]][0] += size; attributed += size
			break
	else:
		# in a member of a class: to the class
		for k, v in class_prefix.items():
			if k in s: weight[v] += size; attributed += size; break
		else:
			for k, c in auto.items():
				if k + "::" in s:
					c[0] += size; c[1] += size; attributed += size
					break

# the classes the loop above found: at namespace scope, spelled as the source
# can, with their code in large members
entries = []   # weight, codegen only, signature
for cls, (size, big, core) in auto.items():
	if size < CLASS_MIN_BYTES or big < CLASS_BIG_SHARE * size: continue
	if "{" in cls or ("node<" not in cls and PACK not in cls): continue
	qual, name = split_name(cls)
	if "<" not in qual and name in class_keys and name not in NOT_WHOLE:
		entries.append((size, not core, f"{class_keys[name]} {cls}"))
n_auto = len(entries)
for (c, arg) in classes:
	# a class is codegen only when the core unit had none of its members
	entries.append((weight[(c, arg)], (c, arg) not in core_class,
		f"struct idni::tau_lang::{c}<{arg}>"))
entries.extend((r[0], r[1], s) for s, r in rows.items())

def list_order(text):
	"""(pack, name): the entries of one pack together, and in it those of one
	namespace and class, so that a shard, a contiguous part of the list, compiles
	the small functions and containers they share once. It also keeps a line in
	its place when the sizes change."""
	t = text.split(" ", 1)[1] if text.startswith(("struct ", "class ")) else None
	if t is None:
		head = text[:param_open(text)]
		t = depth_split(head, " ")[-1]
	node = "" if PACK in text or "TAU_PACK_NODE" in text else next(iter(
		re.findall(r"idni::tau_lang::node<[^<>]*(?:<[^<>]*>[^<>]*)*>", text)), "~")
	return node, re.sub(r"<.*?>+", "", t), text
if LAYERED:
	# The current list shapes the symbols emitted in a layered build.
	# Keep rows without new weights until the compiler checks them.
	have = {t.replace(PACK, "TAU_PACK_NODE") for _, _, t in entries}
	for _, w, t in old:
		if t.replace(PACK, "TAU_PACK_NODE") not in have:
			entries.append((int(w), t in known_cg, t.replace("TAU_PACK_NODE", PACK)))
entries.sort(key=lambda e: list_order(e[2]))

lines = [
	"// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md",
	"",
	"// Generated by scripts/gen-pack-instances.py: the template instantiations a",
	"// layered build (-DTAU_PACK_SHARDS=N) compiles once, in N translation units",
	"// (src/instantiate_pack_shard.h), and every other translation unit declares",
	"// extern (src/pack_extern.h). A line that no longer compiles can be deleted;",
	"// regenerate the list from a release build of the default pack.",
	"//",
	"// TAU_PACK_INST(id, weight, signature): declared by the core headers, over the",
	"// node TAU_PACK_NODE alone, so that a fixture pack of the tests can use it.",
	"// TAU_PACK_INST_ONE(id, weight, signature): names a node of its own.",
	"// TAU_PACK_INST_FULL(id, weight, signature): needs an algebra that a fixture",
	"// pack may lack (scripts/mark-full-pack-entries.py finds them); the generator",
	"// keeps the mark.",
	"// TAU_PACK_INST_CG(id, weight, signature): reached only through",
	"// table_step_provider.h.",
	"// TAU_PACK_INST_HOT(id, weight, signature): a class whose small members the",
	"// engine inlines, declared extern nowhere; TAU_PACK_INST_HOT_ONE likewise, over",
	"// a node of its own.",
	"// The weight is the bytes of code the entry made in the monolithic object. The",
	"// entries stand by pack and name; a shard is a contiguous part of the list. The",
	"// id is a checksum of the signature; any unique number will do.",
	"//",
	f"// TAU_PACK_INSTANCES_PACK {FULL_BAS}",
	"",
	"#if defined(__linux__) && defined(__LP64__)",
	""]
specific = "|".join(name for name in GUARD if name != "bv")
pack_type = re.compile(r"\bnode<|tau_ba<|cvc5::|\b(?:" + specific + r"|Bool)\b")
ids = {}
for w, is_cg, text in entries:
	# from the text, not the position, so that a new line changes no other line
	i = zlib.crc32(text.encode())
	if ids.setdefault(i, text) != text: sys.exit(f"two entries with the id {i}")
	hot = re.match(r"struct idni::tau_lang::(\w+)<", text)
	# an entry over the pack's node alone fits any pack: its node is written
	# TAU_PACK_NODE, so that a fixture pack can reuse the list
	rest = text.replace(PACK, "")
	any_pack = PACK in text and not pack_type.search(rest)
	if any_pack: text = text.replace(PACK, "TAU_PACK_NODE")
	kind = ("_CG" if is_cg or text in known_cg else "_FULL" if text in known_full
		else "" if any_pack else "_ONE")
	if hot and hot.group(1) in HOT_CLASSES and not is_cg:
		kind = "_HOT" + kind
	lines.append(f"TAU_PACK_INST{kind}({i}, {w}, {text})")
lines += ["", "#endif // __linux__ && __LP64__", ""]
open(out_path, "w").write("\n".join(lines))

tot = sum(e[0] for e in entries)
print(f"{len(entries)} entries ({len(classes)} classes of the hand-written lists, "
	f"{n_auto} others, "
	f"{sum(1 for e in entries if e[1])} codegen), {tot >> 10} KB of code; "
	f"largest {max(entries)[0] >> 10} KB ({max(entries)[2][:60]}); "
	f"{attributed >> 10} KB of lambdas counted with their functions", file=sys.stderr)
for why, k in skipped.most_common():
	print(f"  skipped {k:5d} symbols, {skipped_bytes[why] >> 10:6d} KB: {why}", file=sys.stderr)

# the test pack must not instantiate what this list makes libTAU instantiate
subprocess.run([sys.executable, os.path.join(root, "scripts", "mark-test-pack-owners.py"),
	a.build], check=True)
