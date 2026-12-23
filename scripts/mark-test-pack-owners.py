#!/usr/bin/env python3
# mark-test-pack-owners.py <build-dir>
#
# In a layered build (-DTAU_PACK_SHARDS=N) libTAU's shards own every entry of
# src/pack_instances.def. Many rows of src/test_pack_instances.def name the
# same specializations, so TAU_test_pack would issue a second explicit
# instantiation definition for them: one definition too many (ill-formed, no
# diagnostic required; weak symbols hide it) and compile time the layered
# build is meant to save. This script marks those rows TAU_TEST_PACK_LIB, which
# src/instantiate_test_pack.h skips in a layered build and expands like
# TAU_TEST_PACK_INST otherwise, so the unlayered build is unchanged.
#
# Rows are matched on the specialization itself, not on its spelling: one
# translation unit takes the address of every row of both lists through a
# pointer of the row's exact function type, the compiler resolves each to its
# mangled symbol, and two rows match when their symbols are the same. Run it
# on any configured release build of the default pack (scripts/
# gen-pack-instances.py runs it after writing pack_instances.def); after
# scripts/gen-test-pack-instances.py rewrites the test list, run it again.
#
# Run it also when a build stops at a line of either list, as after a merge that
# changed the parameters of a listed function: it deletes the lines that no
# longer compile and names them.
import json, os, re, shlex, shutil, subprocess, sys

if len(sys.argv) != 2: sys.exit("usage: mark-test-pack-owners.py <build-dir>")
build = os.path.abspath(sys.argv[1])
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = os.path.join(root, "src")
test_def = os.path.join(src, "test_pack_instances.def")
pack_def = os.path.join(src, "pack_instances.def")
readelf = shutil.which(os.environ.get("READELF", "readelf")) or sys.exit("readelf: not found")

def param_open(s):
	d = 0
	for i, ch in enumerate(s):
		if ch == "<": d += 1
		elif ch == ">": d -= 1
		elif ch == "(" and d == 0: return i
	return -1

def param_close(s, i):
	d = 0
	for j in range(i, len(s)):
		if s[j] == "(": d += 1
		elif s[j] == ")":
			d -= 1
			if d == 0: return j
	return -1

def split_last(head):
	"""(return type, qualified name) of `ret name<args>`"""
	d = 0
	for i in range(len(head) - 1, -1, -1):
		ch = head[i]
		if ch in ">)": d += 1
		elif ch in "<(": d -= 1
		elif ch == " " and d == 0: return head[:i].strip(), head[i + 1:].strip()
	return "", head.strip()

def qualifier(qn):
	"""the class part of a qualified name, `a::b<x>` of `a::b<x>::f<y>`"""
	d = 0
	for i in range(len(qn) - 1, 0, -1):
		if qn[i] == ">": d += 1
		elif qn[i] == "<": d -= 1
		elif qn[i] == ":" and qn[i - 1] == ":" and d == 0: return qn[:i - 1]
	return ""

def probe(i, sig, prefix):
	"""a pointer of the row's exact type, initialized with its address"""
	p = param_open(sig)
	q = param_close(sig, p) if p > 0 else -1
	if p < 0 or q < 0: return None
	ret, name = split_last(sig[:p])
	if not ret or "operator" in name: return None
	params, tail = sig[p + 1:q], sig[q + 1:].strip()
	# the test rows are namespace-scope functions, so only those of the
	# library list can match them: skip members (static or not)
	if "<" in qualifier(name) or tail: return None
	return (f"using {prefix}_t{i} = {ret} (*)({params});\n"
		f"[[gnu::used]] {prefix}_t{i} {prefix}{i} = &{name};\n")

test_lines = open(test_def).read().split("\n")
test_rows = {}   # line index -> signature
for k, l in enumerate(test_lines):
	m = re.match(r"TAU_TEST_PACK_(?:INST|LIB)\((\d+), (.*)\)$", l)
	if m: test_rows[k] = m.group(2)
pack_rows = {int(m.group(1)): m.group(2) for m in re.finditer(
	r"^TAU_PACK_INST(?:_CG|_FULL|_HOT_ONE|_HOT|_ONE)?\((\d+), \d+, (.*)\)$", open(pack_def).read(), re.M)}

tu = ['#include "tau.h"', '#include "api.h"', '#include "tau_spec.h"',
	'#include "tau_pack.h"', '#include "table_step_provider.h"',
	"namespace idni::tau_lang {", "using test_node_t = tau_pack::node_t;",
	"#define TAU_TEST_PACK_INST(shard, ...) extern template __VA_ARGS__;",
	"#define TAU_TEST_PACK_LIB(shard, ...) extern template __VA_ARGS__;",
	'#include "test_pack_instances.def"']
probes = {}   # probe line in the unit -> (kind, row)
def add(kind, i, s):
	p = probe(i, s, kind)
	if p:
		for line in p.rstrip("\n").split("\n"):
			probes[len(tu) + 1] = (kind, i)   # the unit's line numbers
			tu.append(line)
for k, s in test_rows.items(): add("tau_test_row_", k, s)
tu += ["} // namespace idni::tau_lang",
	"#define TAU_PACK_INST(id, weight, ...) extern template __VA_ARGS__;",
	"#define TAU_PACK_INST_CG(id, weight, ...) extern template __VA_ARGS__;",
	"#define TAU_PACK_INST_HOT(id, weight, ...) extern template __VA_ARGS__;",
	"#define TAU_PACK_INST_ONE(id, weight, ...) extern template __VA_ARGS__;",
	"#define TAU_PACK_INST_FULL(id, weight, ...) extern template __VA_ARGS__;",
	"#define TAU_PACK_INST_HOT_ONE(id, weight, ...) extern template __VA_ARGS__;",
	"#define TAU_PACK_NODE idni::tau_lang::tau_pack::node_t",
	'#include "pack_instances.def"']
for i, s in pack_rows.items():
	if not s.startswith(("struct ", "class ")): add("tau_pack_row_", i, s)
work = os.path.join(build, "generated", "test_pack_owners")
os.makedirs(work, exist_ok=True)
cpp, obj = os.path.join(work, "probe.cpp"), os.path.join(work, "probe.o")

# compile it like an instantiation unit of libTAU, at -O0: nothing is
# instantiated, every row is only declared extern and referenced
cmd = None
for e in json.load(open(os.path.join(build, "compile_commands.json"))):
	f = os.path.basename(e["file"])
	if "TAU_static.dir" in e["command"] and (f == "instantiate_pack.cpp"
			or f.startswith("instantiate_pack_shard_")):
		cmd = (e["directory"], shlex.split(e["command"])); break
if not cmd: sys.exit(f"{build}: no instantiation unit in compile_commands.json")
d, a = cmd
a = [x for x in a if not re.match(r"-O\d|-flto|-ffat-lto", x)]
a[a.index("-o") + 1] = obj
a[-1] = cpp
a = [x for x in a if x != "-fdiagnostics-color=always"]
# the unit parses its own headers: a precompiled one was made for the build's
# optimization level
while "-include-pch" in a:
	i = a.index("-include-pch")
	del a[i - 1:i + 3]
while "-include" in a and a[a.index("-include") - 1] == "-Xclang":
	i = a.index("-include")
	del a[i - 1:i + 3]
a[1:1] = ["-O0", "-g0", "-w", "-ferror-limit=0", "-fno-color-diagnostics"]
# a row the compiler cannot resolve (a spelling it rejects) is left as it is;
# its probe is dropped and the unit compiled again
dropped = []
for attempt in range(4):
	open(cpp, "w").write("\n".join(tu) + "\n")
	r = subprocess.run(a, cwd=d, capture_output=True, text=True)
	if r.returncode == 0: break
	# a line of either list that names nothing any more (its function was renamed
	# or removed, or its parameters changed) goes: the function, if it is still
	# there, is then compiled where it is used
	stale = {f: {int(m.group(1)) for m in re.finditer(
		re.escape(os.path.basename(f)) + r":(\d+):\d+: error", r.stderr)}
		for f in (pack_def, test_def)}
	if any(stale.values()):
		if sum(map(len, stale.values())) > 40:
			sys.exit("more than 40 entries fail to compile; is a header broken?\n"
				+ r.stderr[-4000:])
		for f, lines in stale.items():
			rows = open(f).read().split("\n")
			for n in sorted(lines, reverse=True):
				if not re.match(r"TAU_(?:TEST_)?PACK_", rows[n - 1]):
					sys.exit(f"{f}:{n}: not an entry:\n" + r.stderr[-4000:])
				print(f"  deleted, it no longer compiles: {os.path.basename(f)}:"
					f"{n}: {rows[n - 1][:150]}", file=sys.stderr)
				del rows[n - 1]
			if lines: open(f, "w").write("\n".join(rows))
		os.execv(sys.executable, [sys.executable] + sys.argv)
	bad = {int(m.group(1)) for m in re.finditer(r"probe\.cpp:(\d+):\d+: error", r.stderr)}
	if not bad: sys.exit("probe failed to compile:\n" + r.stderr[-4000:])
	for ln in bad:
		if ln in probes:
			row = probes[ln]
			if row not in dropped: dropped.append(row)
			for l2, r2 in probes.items():
				if r2 == row: tu[l2 - 1] = ""
		else:
			sys.exit(f"probe failed outside a probe (line {ln}):\n" + r.stderr[-4000:])
else:
	sys.exit("probe still fails after dropping rows:\n" + r.stderr[-4000:])

# each probe variable -> the symbol its initializer refers to
syms, sec = {}, {}
for l in subprocess.run([readelf, "-sW", obj], capture_output=True, text=True).stdout.splitlines():
	p = l.split()
	if len(p) >= 8 and p[3] == "OBJECT" and "_row_" in p[7]:
		syms[(p[6], int(p[1], 16))] = p[7]
target = {}
cur = None
secidx = {}
for l in subprocess.run([readelf, "-SW", obj], capture_output=True, text=True).stdout.splitlines():
	m = re.match(r"\s*\[\s*(\d+)\]\s+(\S+)", l)
	if m: secidx[m.group(2)] = m.group(1)
for l in subprocess.run([readelf, "-rW", obj], capture_output=True, text=True).stdout.splitlines():
	m = re.match(r"Relocation section '\.rela(\S+)'", l)
	if m: cur = secidx.get(m.group(1)); continue
	p = l.split()
	if cur and len(p) >= 5 and re.fullmatch(r"[0-9a-f]+", p[0]):
		v = syms.get((cur, int(p[0], 16)))
		if v: target[v] = p[4]
def mangled_row(v):
	m = re.search(r"(tau_(?:test|pack)_row_)(\d+)", v)
	return (m.group(1), int(m.group(2))) if m else None
test_sym, pack_sym = {}, set()
for v, t in target.items():
	kind, i = mangled_row(v)
	if kind == "tau_test_row_": test_sym[i] = t
	else: pack_sym.add(t)
owned = 0
for k in test_rows:
	t = test_sym.get(k)
	lib = t is not None and t in pack_sym
	test_lines[k] = re.sub(r"^TAU_TEST_PACK_(?:INST|LIB)\(",
		"TAU_TEST_PACK_LIB(" if lib else "TAU_TEST_PACK_INST(", test_lines[k])
	owned += lib
open(test_def, "w").write("\n".join(test_lines))
# the resolved symbols, for checking an object's owners
json.dump({"test_rows": {str(k): v for k, v in test_sym.items()},
	"pack_rows": sorted(pack_sym)}, open(os.path.join(work, "owners.json"), "w"), indent=0)
for kind, i in dropped:
	print(f"  not resolved, left as it is: {kind}{i}", file=sys.stderr)
print(f"{len(test_rows)} test pack rows, {len(test_sym)} resolved, "
	f"{owned} owned by pack_instances.def ({len(pack_sym)} function rows resolved "
	f"of {sum(1 for s in pack_rows.values() if not s.startswith(('struct ', 'class ')))})",
	file=sys.stderr)
