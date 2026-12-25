#!/usr/bin/env python3
# gen-pack-instances.py <build-dir> [--min-bytes N] [--cxxfilt PATH]
#
# Writes src/pack_instances.def, the list a layered build (-DTAU_PACK_SHARDS=N,
# cmake/tau-pack-shards.cmake) instantiates once, spread over N translation
# units, and that every other translation unit declares extern
# (src/pack_extern.h): the main executable, the test pack and the test
# suites. Read it from a release build of the default pack on x86_64 Linux
# with clang that is NOT layered (TAU_PACK_SHARDS=0), so that its two
# instantiation units hold the whole template closure:
#
#   src/instantiate_pack.cpp           -> entries every core header declares
#   src/instantiate_artifact_pack.cpp  -> entries only the codegen headers
#                                         (table_step_provider.h) reach
#
# Each line is TAU_PACK_INST(id, weight, signature) or TAU_PACK_INST_CG(...).
# A signature is the demangled symbol, fully qualified, so the lines expand at
# global scope. The ids follow the weight (the bytes of code the entry made in
# the monolithic object), heaviest first, which is the order cmake's
# longest-processing-time partition reads them in.
#
# Entries:
# - the class templates the hand-written lists instantiate (pack_core.def,
#   artifact_pack.def, the engine classes and fixtures of instantiate_pack.cpp),
#   weighted by the code of their members;
# - every function template specialization over a tau node that one of the two
#   objects emits out of line (a weak symbol), unless it names a local entity
#   (a lambda, an unnamed type, an anonymous namespace), is an operator, has no
#   namespace-scope declaration (a hidden friend, which qualified lookup does
#   not find), is a template outside idni::, or its body is smaller than
#   --min-bytes (it then stays inline wherever it is used). The functions of
#   the hand-written lists are kept whatever their size, since the test suites
#   and `tau compile` artifacts declare them extern. A lambda's code counts
#   toward the weight of the function that encloses it.
#
# Then it runs scripts/mark-test-pack-owners.py on the same build, which marks
# the rows of src/test_pack_instances.def that name a specialization of this
# list, so that a layered build has one owner for each (libTAU).
#
# The demangler must read the constrained template parameters of C++20
# (`TkNS0_8NodeType...`): llvm-cxxfilt 17 or newer does, binutils' c++filt
# 2.42 does not.
import argparse, collections, os, re, shutil, subprocess, sys

ap = argparse.ArgumentParser()
ap.add_argument("build")
ap.add_argument("--min-bytes", type=int, default=128)
ap.add_argument("--cxxfilt", default=os.environ.get("CXXFILT", "llvm-cxxfilt"))
ap.add_argument("--nm", default=os.environ.get("NM", "nm"))
ap.add_argument("--out", default=None)
a = ap.parse_args()
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = os.path.join(root, "src")
out_path = a.out or os.path.join(src, "pack_instances.def")

def objpath(name):
	p = os.path.join(a.build, "src", "CMakeFiles", "TAU_static.dir", name)
	if not os.path.exists(p):
		sys.exit(f"{p}: missing; build {name} without -DTAU_PACK_SHARDS first")
	return p
LIB = objpath("instantiate_pack.cpp.o")
CG = objpath("instantiate_artifact_pack.cpp.o")

pack_h = os.path.join(a.build, "generated", "include", "tau_pack.h")
if not os.path.exists(pack_h): sys.exit(f"{pack_h}: missing")
m = re.search(r"#define TAU_PACK_FULL_BAS (.*)", open(pack_h).read())
FULL_BAS = m.group(1).strip()

if not shutil.which(a.cxxfilt): sys.exit(f"{a.cxxfilt}: not found (set --cxxfilt)")
probe = "_ZN4idni8tau_lang1fITkNS0_8NodeTypeENS0_4nodeIJNS0_4BoolEEEEEEvPKl"
got = subprocess.run([a.cxxfilt], input=probe, capture_output=True, text=True).stdout
if "idni::tau_lang::f<" not in got:
	sys.exit(f"{a.cxxfilt} cannot demangle constrained templates; use llvm-cxxfilt 17+")

def weak_symbols(obj):
	"""mangled name -> size of each weak (out-of-line template) function"""
	res = subprocess.run([a.nm, "-S", "--defined-only", obj],
		capture_output=True, text=True, check=True).stdout
	d = {}
	for l in res.splitlines():
		p = l.split()
		if len(p) == 4 and p[2] in "W":
			d[p[3]] = d.get(p[3], 0) + int(p[1], 16)
	return d

# the header directories the instantiation unit compiled with: src, the
# generated pack and parser headers, and the parser library's own
import json, shlex
cc = os.path.join(a.build, "compile_commands.json")
inc_dirs = [src]
if os.path.exists(cc):
	for e in json.load(open(cc)):
		if e["file"].endswith("/instantiate_pack.cpp"):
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

lib = weak_symbols(LIB)
cg = {k: v for k, v in weak_symbols(CG).items() if k not in lib}
names = list(lib) + list(cg)
dem = subprocess.run([a.cxxfilt], input="\n".join(names), capture_output=True,
	text=True, check=True).stdout.splitlines()
assert len(dem) == len(names)
# A demangler that spells the default options' zero member (fixed_ids) too
# gives them the spelling SBF holds.
dem = [d.replace("(unsigned char)32, false}", "(unsigned char)32}") for d in dem]

SBF = ("std::shared_ptr<idni::tau_lang::bdd_handle<idni::tau_lang::Bool, "
	"idni::tau_lang::bdd_options<(unsigned char)7>"
	"{(unsigned char)18, (unsigned char)32}>>")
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
		pack_node = mm.group(1).replace(SBF, "idni::tau_lang::sbf_ba")
		break
if not pack_node: sys.exit("no is_ltl_aba_realizable<...> in instantiate_pack.cpp.o")
PACK = "idni::tau_lang::tau_pack::node_t"

def spell(d):
	s = d.replace(SBF, "idni::tau_lang::sbf_ba").replace(STR, "std::string")
	s = s.replace("[abi:cxx11]", "")
	# a function taken by reference to const is a plain reference to it
	s = s.replace("  const(&)(", " (&)(")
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
for f in ("pack_core.def", "artifact_pack.def"):
	t = open(os.path.join(src, f)).read()
	t = re.sub(r"//.*", "", t)
	for c in re.findall(r"TAU_(?:ARTIFACT_)?PACK_CLASS\((\w+)\)", t):
		classes.append((c, PACK))
	for fn in re.findall(r"TAU_(?:ARTIFACT_)?PACK_FN\([^,]+,\s*(\w+)\s*,", t):
		forced_fn.add((fn, PACK))
	if "TAU_PACK_TAU_BA()" in t:
		tb = re.match(r"idni::tau_lang::node<(idni::tau_lang::tau_ba<.*?>), ", pack_node)
		classes.append(("tau_ba", tb.group(1)[len("idni::tau_lang::tau_ba<"):-1]))
classes = list(dict.fromkeys(classes))
class_prefix = {f"idni::tau_lang::{c}<{arg}>::": (c, arg) for c, arg in classes}
# tau_ba's argument list is the base pack; its prefix as the members spell it

weight = collections.Counter()   # class -> bytes of its members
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
	why = None
	if p < 0: why = "no parameter list"
	elif any(x in s for x in LOCAL): why = "local entity"
	elif re.search(r"\boperator\b", qn): why = "operator"
	elif "{" in s: why = "value argument the source cannot spell"
	elif re.search(r"[<, ]T[,>]", s): why = "template parameter the demangler left as T"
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

entries = []   # (weight, cg, text)
for (c, arg) in classes:
	# a class is codegen only when the core unit had none of its members
	entries.append((weight[(c, arg)], (c, arg) not in core_class,
		f"struct idni::tau_lang::{c}<{arg}>"))
for s, r in rows.items():
	entries.append((r[0], r[1], s))
entries.sort(key=lambda e: (-e[0], e[2]))

lines = [
	"// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md",
	"",
	"// Generated by scripts/gen-pack-instances.py: the template instantiations a",
	"// layered build (-DTAU_PACK_SHARDS=N) compiles once, in N translation units",
	"// (src/instantiate_pack_shard.h), and every other translation unit declares",
	"// extern (src/pack_extern.h). Do not edit; regenerate from a release build",
	"// of the default pack that is not layered.",
	"//",
	"// TAU_PACK_INST(id, weight, signature): declared by the core headers.",
	"// TAU_PACK_INST_CG(id, weight, signature): reached only through",
	"// table_step_provider.h. The weight is the bytes of code the entry made in",
	"// the monolithic object; the ids follow it, heaviest first.",
	"//",
	f"// TAU_PACK_INSTANCES_PACK {FULL_BAS}",
	"",
	"#if defined(__linux__) && defined(__LP64__) && defined(__clang__)",
	""]
for i, (w, is_cg, text) in enumerate(entries):
	lines.append(f"TAU_PACK_INST{'_CG' if is_cg else ''}({i}, {w}, {text})")
lines += ["", "#endif // __linux__ && __LP64__ && __clang__", ""]
open(out_path, "w").write("\n".join(lines))

tot = sum(e[0] for e in entries)
print(f"{len(entries)} entries ({len(classes)} classes, "
	f"{sum(1 for e in entries if e[1])} codegen), {tot >> 10} KB of code; "
	f"largest {entries[0][0] >> 10} KB ({entries[0][2][:60]}); "
	f"{attributed >> 10} KB of lambdas counted with their functions", file=sys.stderr)
for why, k in skipped.most_common():
	print(f"  skipped {k:5d} symbols, {skipped_bytes[why] >> 10:6d} KB: {why}", file=sys.stderr)

# the test pack must not instantiate what this list makes libTAU instantiate
subprocess.run([sys.executable, os.path.join(root, "scripts", "mark-test-pack-owners.py"),
	a.build], check=True)
