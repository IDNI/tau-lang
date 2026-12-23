#!/usr/bin/env python3
# gen-pack-instances.py <build-dir> [--min-bytes N] [--cxxfilt PATH]
#
# Writes src/pack_instances.def, the list a layered build (-DTAU_PACK_SHARDS=N,
# cmake/tau-pack-shards.cmake) instantiates once, spread over N translation
# units, and that every other translation unit declares extern
# (src/pack_extern.h): the main executable, the test pack and the test
# suites. Read it from a release build of the default pack on x86_64 Linux
# with clang, of which TAU_static is built. In a layered build the shards
# together hold the whole template closure; in one that is not layered
# (TAU_PACK_SHARDS=0) the two instantiation units do:
#
#   src/instantiate_pack.cpp  -> entries every core header declares
#   src/program_main.cpp      -> entries only the codegen headers
#                                (table_step_provider.h) reach
#
# Each line is TAU_PACK_INST(id, weight, signature), or TAU_PACK_INST_CG(...)
# for a codegen entry, TAU_PACK_INST_HOT(...) for a class of small members,
# TAU_PACK_INST_ONE(...) for an entry that fits one node only and
# TAU_PACK_INST_FULL(...) for one that a fixture pack cannot instantiate.
# A signature is the demangled symbol, fully qualified, so the lines expand at
# global scope. The weight is the bytes of code the entry made in the monolithic
# object. The entries of one pack stand together, sorted by name: cmake cuts the
# list into contiguous shards of equal weight, so that each compiles the small
# functions its entries share once.
#
# Entries:
# - the class templates the hand-written lists instantiate (pack_core.def,
#   the engine classes and fixtures of instantiate_pack.cpp) and the classes a
#   generated program runs (PROGRAM_CLASSES),
#   weighted by the code of their members;
# - every function template specialization over a tau node that one of the two
#   objects emits out of line (a weak symbol), unless it names a local entity
#   (a lambda, an unnamed type, an anonymous namespace), is an operator, has no
#   namespace-scope declaration (a hidden friend, which qualified lookup does
#   not find), is a template outside idni::, or its body is smaller than
#   --min-bytes (it then stays inline wherever it is used). The functions of
#   the hand-written lists are kept whatever their size, since the test suites
#   declare them extern. A lambda's code counts
#   toward the weight of the function that encloses it.
#
# Then it runs scripts/mark-test-pack-owners.py on the same build, which marks
# the rows of src/test_pack_instances.def that name a specialization of this
# list, so that a layered build has one owner for each (libTAU).
#
# The demangler must read the constrained template parameters of C++20
# (`TkNS0_8NodeType...`): llvm-cxxfilt 17 or newer does, binutils' c++filt
# 2.42 does not.
import argparse, collections, glob, os, re, shutil, subprocess, sys, zlib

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
probe = "_ZN4idni8tau_lang1fITkNS0_8NodeTypeENS0_4nodeIJNS0_4BoolEEEEEEvPKl"
got = subprocess.run([a.cxxfilt], input=probe, capture_output=True, text=True).stdout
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
import json, shlex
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
headers = []
for d in inc_dirs:
	for dp, _, fs in os.walk(d):
		headers += [os.path.join(dp, f) for f in fs if f.endswith(".h")
			and f not in ("tau.h", "undefs.h")]
header_text = "\n".join(open(h, errors="replace").read() for h in headers)
declared_cache = {}
def declared_at_namespace_scope(fn):
	"""a line that starts in column 0 and declares fn: a namespace-scope
	function, not a hidden friend, which qualified lookup cannot see"""
	if fn not in declared_cache:
		declared_cache[fn] = re.search(
			rf"^(?:[A-Za-z_][^\n;{{}}]*[ *&>])?{re.escape(fn)}\s*\(", header_text,
			re.M) is not None
	return declared_cache[fn]

# the classes whose members are small and called from every engine function;
# src/pack_extern.h does not declare them extern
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
old_list = open(os.path.join(src, "pack_instances.def")).read()
known_full = set(re.findall(r"^TAU_PACK_INST_FULL\(\d+, \d+, (.*)\)$", old_list, re.M))
# the shards do not tell the codegen entries apart: the ones known stay so
known_cg = set(re.findall(r"^TAU_PACK_INST_CG\(\d+, \d+, (.*)\)$",
	old_list, re.M)) if LAYERED else set()
names = list(lib) + list(cg)
dem = subprocess.run([a.cxxfilt], input="\n".join(names), capture_output=True,
	text=True, check=True).stdout.splitlines()
assert len(dem) == len(names)
# A demangler that spells the default options' zero member (fixed_ids) too
# gives them the spelling SBF holds.
dem = [d.replace("(unsigned char)32, false}", "(unsigned char)32}") for d in dem]

# the default options are spelled with or without their parameter list
# (`bdd_options<(unsigned char)7>{...}`), as gen-test-pack-instances.py reads
# them
SBF = (r"std::shared_ptr<idni::tau_lang::bdd_handle<idni::tau_lang::Bool, "
	r"idni::tau_lang::bdd_options(?:<\(unsigned char\)\d+>)?"
	r"\{\(unsigned char\)18, \(unsigned char\)(?:12|32)\}> ?>")
STR = ("std::__cxx11::basic_string<char, std::char_traits<char>, "
	"std::allocator<char>>")
LOCAL = ("'lambda", "'unnamed", "'block", "(anonymous namespace)", "{lambda",
	"{unnamed", "$_", "::{", ")::", "typeinfo for", "vtable for", "thunk to",
	"guard variable", "decltype(", "TLS ", "...")

def depth_split(s, sep):
	out, d, cur = [], 0, ""
	for ch in s:
		if ch in "<(": d += 1
		if ch in ">)": d -= 1
		if ch == sep and d == 0: out.append(cur); cur = ""
		else: cur += ch
	out.append(cur)
	return out

def param_open(s):
	"""index of the '(' that opens the parameter list"""
	d = 0
	for i, ch in enumerate(s):
		if ch == "<": d += 1
		elif ch == ">": d -= 1
		elif ch == "(" and d == 0: return i
	return -1

def split_name(qn):
	"""(qualifier, name) of a template-id such as a::b<x>::f<y>"""
	d = 0
	base = qn
	for i in range(len(qn) - 1, -1, -1):
		if qn[i] == ">": d += 1
		elif qn[i] == "<":
			d -= 1
			if d == 0: base = qn[:i]; break
	d = 0
	for i in range(len(base) - 1, 0, -1):
		if base[i] == ">": d += 1
		elif base[i] == "<": d -= 1
		elif base[i] == ":" and base[i - 1] == ":" and d == 0:
			return base[:i - 1], base[i + 1:]
	return "", base

def member_of(qn):
	"""the class of a member a::b<x>::f, "" when it has none"""
	d = 0
	for i in range(len(qn) - 1, 0, -1):
		if qn[i] == ">": d += 1
		elif qn[i] == "<": d -= 1
		elif qn[i] == ":" and qn[i - 1] == ":" and d == 0: return qn[:i - 1]
	return ""

def param_close(s, i):
	d = 0
	for j in range(i, len(s)):
		if s[j] == "(": d += 1
		elif s[j] == ")":
			d -= 1
			if d == 0: return j
	return -1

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
FIX = {
	"test_node_t": PACK, "artifact_node_t": PACK,
	"bool_node_t": "idni::tau_lang::node<idni::tau_lang::Bool>",
	"bv_bool_node_t": "idni::tau_lang::node<cvc5::Term, idni::tau_lang::Bool>",
	"bv_sbf_node_t": "idni::tau_lang::node<cvc5::Term, idni::tau_lang::sbf_ba>",
	"sbf_bool_node_t": "idni::tau_lang::node<idni::tau_lang::sbf_ba, idni::tau_lang::Bool>",
}
inst = open(os.path.join(src, "instantiate_pack.cpp")).read()
aliases = dict(re.findall(r"using (\w+_node_t) = ([^;]+);", inst))
for k, v in aliases.items():
	if k not in FIX: sys.exit(f"instantiate_pack.cpp: unknown node alias {k} = {v}")
classes = []   # (class name, argument spelled)
for c, arg in re.findall(r"^template struct (\w+)\s*<(.+)>;", inst, re.M):
	arg = arg.strip()
	mm = re.fullmatch(r"(\w+)<(\w+)>", arg)
	if mm: arg = f"idni::tau_lang::{mm.group(1)}<{FIX[mm.group(2)]}>"
	else: arg = FIX[arg]
	classes.append((c, arg))
forced_fn = set()    # (function name, node spelled)
for fn, node in re.findall(r"^template [^;]*?\b(\w+)\s*<(\w+_node_t)>\s*\(", inst, re.M):
	forced_fn.add((fn, FIX[node]))
PROGRAM_CLASSES = ("table_step_provider", "interpreter", "io_context")
classes += [(c, PACK) for c in PROGRAM_CLASSES]
for f in ("pack_core.def",):
	t = open(os.path.join(src, f)).read()
	t = re.sub(r"//.*", "", t)
	for c in re.findall(r"TAU_PACK_CLASS\((\w+)\)", t):
		classes.append((c, PACK))
	for fn in re.findall(r"TAU_PACK_FN\([^,]+,\s*(\w+)\s*,", t):
		forced_fn.add((fn, PACK))
	if "TAU_PACK_TAU_BA()" in t:
		tb = re.match(r"idni::tau_lang::node<(idni::tau_lang::tau_ba<.*?>), ", pack_node)
		classes.append(("tau_ba", tb.group(1)[len("idni::tau_lang::tau_ba<"):-1]))
classes = list(dict.fromkeys(classes))
class_prefix = {f"idni::tau_lang::{c}<{arg}>::": (c, arg) for c, arg in classes}
# tau_ba's argument list is the base pack; its prefix as the members spell it

weight = collections.Counter()   # class -> bytes of its members
auto = {}                        # class not on a hand-written list, spelled ->
                                 # [bytes, bytes in members of min_bytes, core]
core_class = set()               # classes the core unit instantiates
rows = {}                        # signature -> [weight, cg, mangled set, forced]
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
	owner = next((v for k, v in class_prefix.items() if qn.startswith(k)), None)
	if owner and len(toks) < 2:
		weight[owner] += size     # a member of a listed class
		if not is_cg: core_class.add(owner)
		continue
	if len(toks) < 2 and p > 0 and not any(x in s for x in LOCAL):
		cls = member_of(qn)
		if cls.startswith("idni::tau_lang::") and cls.endswith(">"):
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
	if fname and "<" not in qual and not declared_at_namespace_scope(fname):
		why = "no namespace-scope declaration"
	forced = False
	if not why:
		targ = qn[len(qual) + 2 + len(fname) + 1:-1] if qual else qn[len(fname) + 1:-1]
		forced = "<" not in qual and any(fname == f
			and (targ == node or targ.startswith(node + ",")) for f, node in forced_fn)
		if size < a.min_bytes and not forced: why = f"smaller than {a.min_bytes} bytes"
	if why:
		skipped[why] += 1; skipped_bytes[why] += size
		if why == "local entity": local.append((s, size))
		continue
	r = rows.setdefault(s, [0, is_cg, set(), forced])
	r[0] += size; r[1] = r[1] and is_cg; r[2].add(n); r[3] = r[3] or forced

# two templates whose specializations demangle alike would make the line
# ambiguous; drop them (a forced one stays, as the hand-written list names it)
for s in [s for s, r in rows.items() if len(r[2]) > 1 and not r[3]]:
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
def listed_class(cls, c):
	qual, name = split_name(cls)
	return ("<" not in qual and "{" not in cls and name not in NOT_WHOLE
		and "node<" in cls + " node<" * (PACK in cls)
		and c[0] >= CLASS_MIN_BYTES and c[1] >= CLASS_BIG_SHARE * c[0]
		and class_key(name))
def class_key(name):
	"""struct or class, as the source declares it at namespace scope"""
	mm = re.search(rf"^(struct|class)\s+{re.escape(name)}\b", header_text, re.M)
	return mm and mm.group(1)
auto = {k: v for k, v in auto.items() if listed_class(k, v)}

entries = []   # (weight, cg, text)
for cls, c in auto.items():
	entries.append((c[0], not c[2], f"{class_key(split_name(cls)[1])} {cls}"))
for (c, arg) in classes:
	# a class is codegen only when the core unit had none of its members
	entries.append((weight[(c, arg)], (c, arg) not in core_class,
		f"struct idni::tau_lang::{c}<{arg}>"))
for s, r in rows.items():
	entries.append((r[0], r[1], s))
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
	# An entry of the list as it is shapes the objects it is read from: a class
	# instantiated as a whole shows all its small members, too. So every entry
	# stays, with its new weight where the objects tell it, and only entries
	# for new functions are added; mark-test-pack-owners.py below deletes those
	# that no longer compile.
	have = {t.replace(PACK, "TAU_PACK_NODE") for _, _, t in entries}
	for w, t in re.findall(r"^TAU_PACK_INST\w*\(\d+, (\d+), (.*)\)$", old_list, re.M):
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
	"#if defined(__linux__) && defined(__LP64__) && defined(__clang__)",
	""]
ids = {}
for w, is_cg, text in entries:
	# from the text, not the position, so that a new line changes no other line
	i = zlib.crc32(text.encode())
	if ids.setdefault(i, text) != text: sys.exit(f"two entries with the id {i}")
	hot = re.match(r"struct idni::tau_lang::(\w+)<", text)
	# an entry over the pack's node alone fits any pack: its node is written
	# TAU_PACK_NODE, so that a fixture pack can reuse the list
	rest = text.replace(PACK, "")
	any_pack = PACK in text and not re.search(
		r"\bnode<|tau_ba<|cvc5::|\b(?:sbf_ba|qint|qlt|nlang_ba|hsb|str_ba|Bool)\b", rest)
	if any_pack: text = text.replace(PACK, "TAU_PACK_NODE")
	kind = ("_CG" if is_cg or text in known_cg else "_FULL" if text in known_full
		else "" if any_pack else "_ONE")
	if hot and hot.group(1) in HOT_CLASSES and not is_cg:
		kind = "_HOT" + kind
	lines.append(f"TAU_PACK_INST{kind}({i}, {w}, {text})")
lines += ["", "#endif // __linux__ && __LP64__ && __clang__", ""]
open(out_path, "w").write("\n".join(lines))

tot = sum(e[0] for e in entries)
print(f"{len(entries)} entries ({len(classes)} classes of the hand-written lists, "
	f"{len(auto)} others, "
	f"{sum(1 for e in entries if e[1])} codegen), {tot >> 10} KB of code; "
	f"largest {max(entries)[0] >> 10} KB ({max(entries)[2][:60]}); "
	f"{attributed >> 10} KB of lambdas counted with their functions", file=sys.stderr)
for why, k in skipped.most_common():
	print(f"  skipped {k:5d} symbols, {skipped_bytes[why] >> 10:6d} KB: {why}", file=sys.stderr)

# the test pack must not instantiate what this list makes libTAU instantiate
subprocess.run([sys.executable, os.path.join(root, "scripts", "mark-test-pack-owners.py"),
	a.build], check=True)
