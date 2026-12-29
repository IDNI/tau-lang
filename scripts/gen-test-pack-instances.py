#!/usr/bin/env python3
# See scripts/README.md for the input build and the ownership check.
import argparse, collections, glob, itertools, os, re, shutil, subprocess, sys

ap = argparse.ArgumentParser()
ap.add_argument("build")
ap.add_argument("--min-tus", type=int, default=8)
ap.add_argument("--shards", type=int, default=8)
ap.add_argument("--cxxfilt", default=os.environ.get("CXXFILT", "llvm-cxxfilt"))
a = ap.parse_args()
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(root, "tests"))
from oracle_common.cpp import GUARD, PLUGIN, PROBE, SBF, demangled, depth_split, param_open

if not shutil.which(a.cxxfilt): sys.exit(f"{a.cxxfilt}: not found (set --cxxfilt)")
got = subprocess.run([a.cxxfilt], input=PROBE, capture_output=True, text=True).stdout
if "idni::tau_lang::f<" not in got:
	sys.exit(f"{a.cxxfilt} cannot demangle constrained templates; use llvm-cxxfilt 17+")

pack_h = glob.glob(f"{a.build}/generated/include/tau_pack.h")
if not pack_h: sys.exit(f"{a.build}: no generated/include/tau_pack.h")
m = re.search(r"#define TAU_PACK_FULL_BAS (.*)", open(pack_h[0]).read())
PACK_NODE = f"node<{m.group(1).strip()}>"

size = collections.Counter(); tus = collections.Counter()
objs = glob.glob(f"{a.build}/tests/**/*.o", recursive=True)
if not objs: sys.exit(f"{a.build}: no test objects")
for o in objs:
	out = subprocess.run(["nm", "-S", "--defined-only", o],
		capture_output=True, text=True).stdout
	for l in out.splitlines():
		p = l.split()
		if len(p) != 4 or p[2] not in "Ww": continue
		try: size[p[3]] += int(p[1], 16)
		except ValueError: continue
		tus[p[3]] += 1
names = [n for n in size if tus[n] >= a.min_tus]
dem = demangled(subprocess.run([a.cxxfilt], input="\n".join(names),
	capture_output=True, text=True).stdout)

REPL = [(SBF, "sbf_ba"), (r"cvc5::Term", "bv"), (r"\[abi:cxx11\]", ""),
	(r"std::__cxx11::basic_string<char, std::char_traits<char>, "
	 r"std::allocator<char> ?>", "std::string"),
	(r"idni::tau_lang::", "")]
TYPE_NAME = re.compile(r"\b(?:" + "|".join(GUARD) + r")\b")
# a local entity, an inline member or a name the source cannot spell, as
# binutils' c++filt and as llvm-cxxfilt write it
LOCAL = ("{lambda", "(anonymous namespace)", "{unnamed", "::{", "_GLOBAL",
	"guard variable", "typeinfo", "vtable", "clone ", "operator", "TLS ",
	"'lambda", "'unnamed", "thread-local ", " (.",
	# `f(...)::x`: a static or a type defined inside a function
	")::")

# declared in cpp_codegen.h, which extern_template_test_pack.h does not include:
# only the codegen suites read it, and every other suite would parse it too
UNREACHABLE = {"build_program_desc", "playable_table_solution"}

# One scan supplies both guard lookups. A core declaration or a second
# plugin cancels the guard: the first plugin does not own the name alone.
functions, classes = {}, {}
for d, _, files in os.walk(os.path.join(root, "src")):
	parts = os.path.relpath(d, os.path.join(root, "src")).split(os.sep)
	plugin = PLUGIN.get(parts[1]) if len(parts) > 1 and parts[0] == "boolean_algebras" else None
	for h in files:
		if not h.endswith(".h") or h in ("tau.h", "undefs.h"): continue
		text = open(os.path.join(d, h), errors="replace").read()
		for c in re.findall(r"^(?:struct|class) (\w+)", text, re.M):
			if classes.setdefault(c, plugin) != plugin: classes[c] = None
		for line in re.findall(r"^[A-Za-z].*", text, re.M):
			for fn in re.findall(r"[ *&](\w+) *\(", line):
				if functions.setdefault(fn, plugin) != plugin: functions[fn] = None

rows = collections.Counter()
for n, d in zip(names, dem):
	if "idni::tau_lang::node<" not in d or any(x in d for x in LOCAL): continue
	s = d
	for x, y in REPL: s = re.sub(x, y, s)
	s = s.replace(PACK_NODE, "test_node_t")
	if "{" in s or "long long" in s: continue
	# llvm-cxxfilt leaves a template parameter unresolved: `tree<node<T...>>`
	if re.search(r"(?<![\w:])T(?![\w:])", s): continue
	# a const function type, `tref  const(&)(tref)`, names no declarable parameter
	if re.search(r"\bconst\s*\([&*]\)\(", s): continue
	# the LP64 spellings of the tree's aliases, so a line reads as its source does
	s = re.sub(r"\bunsigned long\b", "size_t", s)
	s = s.replace("long const*", "tref")
	s = re.sub(r"\blong\b", "int64_t", s)
	p = param_open(s)
	toks = depth_split(s[:p], " ")
	if len(toks) < 2: continue  # constructor, destructor
	qn = toks[-1]
	if re.match(r"(std|__gnu_cxx|boost|cvc5|doctest)::", qn): continue
	if "detail::" in qn: continue  # implementation helpers stay with their caller
	fn = re.sub(r"<.*", "", qn).split("::")[-1]
	if fn in UNREACHABLE: continue
	# a template outside idni::tau_lang cannot be instantiated from inside it
	if qn.startswith(("idni::", "::")): continue
	g = {GUARD[w] for w in TYPE_NAME.findall(s)}
	if functions.get(fn): g.add(functions[fn])
	# A member can also depend on an enclosing class of one algebra.
	for owner in depth_split(qn, ":")[:-1]:
		c = owner.split("<", 1)[0]
		if classes.get(c): g.add(classes[c])
	rows[tuple(sorted(g)), s] += size[n]

# balance the shards by the code each line produces
load = [0] * a.shards
shard = {}
for k, sz in rows.most_common():
	i = load.index(min(load)); load[i] += sz; shard[k] = i

out = [
	"// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md",
	"",
	"// Generated by scripts/gen-test-pack-instances.py, rows libTAU also lists",
	"// marked TAU_TEST_PACK_LIB by scripts/mark-test-pack-owners.py: the function",
	"// template instantiations the test TUs would otherwise each compile. Do not",
	"// edit. Each line is TAU_TEST_PACK_INST or _LIB(shard, signature...), expanded",
	"// by extern_template_test_pack.h and src/instantiate_test_pack_<shard>.cpp;",
	"// a layered build skips the _LIB lines there (libTAU owns them).",
	"// The signatures come from demangled LP64 Linux symbols, where long is",
	"// int64_t and unsigned long is size_t; elsewhere src/test_pack_entries.def",
	"// takes the place of this list.",
	"",
	"#if defined(__linux__) && defined(__LP64__)",
	""]
for g, group in itertools.groupby(sorted(rows), key=lambda k: k[0]):
	if g: out.append("#if " + " && ".join(f"defined(TAU_PACK_HAS_BA_{x})" for x in g))
	for k in group:
		out.append(f"TAU_TEST_PACK_INST({shard[k]}, {k[1]})")
	if g: out.append("#endif")
	out.append("")
out.append("#endif // __linux__ && __LP64__")
out.append("")
open(f"{root}/src/test_pack_instances.def", "w").write("\n".join(out))
print(f"{len(rows)} instantiations, {sum(rows.values()) >> 10} KB "
	f"of test object code, shards {[x >> 10 for x in load]} KB", file=sys.stderr)
