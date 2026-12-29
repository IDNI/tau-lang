#!/usr/bin/env python3
# Two different spellings can name one specialization. Resolve each address
# through a pointer of the exact function type and compare its relocation.
import json, os, re, shlex, shutil, subprocess, sys

if len(sys.argv) != 2: sys.exit("usage: mark-test-pack-owners.py <build-dir>")
build = os.path.abspath(sys.argv[1])
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(root, "tests"))
from oracle_common.cpp import member_of, param_close, param_open, split_last
src = os.path.join(root, "src")
test_def = os.path.join(src, "test_pack_instances.def")
pack_def = os.path.join(src, "pack_instances.def")
readelf = shutil.which(os.environ.get("READELF", "readelf")) or sys.exit("readelf: not found")

def probe(i, sig, prefix):
	"""a pointer of the row's exact type, initialized with its address"""
	p = param_open(sig)
	q = param_close(sig, p) if p > 0 else -1
	if p < 0 or q < 0: return None
	ret, name = map(str.strip, split_last(sig[:p]))
	if not ret or "operator" in name: return None
	params, tail = sig[p + 1:q], sig[q + 1:].strip()
	# the test rows are namespace-scope functions, so only those of the
	# library list can match them: skip members (static or not)
	if "<" in member_of(name) or tail: return None
	for line in (f"using {prefix}_t{i} = {ret} (*)({params});",
			f"[[gnu::used]] {prefix}_t{i} {prefix}{i} = &{name};"):
		tu.append(line)
		probes[len(tu)] = (prefix, i)

test_lines = open(test_def).read().split("\n")
test_rows = {i: m[1] for i, line in enumerate(test_lines)
	if (m := re.match(r"TAU_TEST_PACK_(?:INST|LIB)\(\d+, (.*)\)$", line))}
variants = ("", "_CG", "_HOT", "_ONE", "_FULL", "_HOT_ONE")
pack_rows = {int(i): sig for i, sig in re.findall(
	r"^TAU_PACK_INST(?:" + "|".join(variants) + r")\((\d+), \d+, (.*)\)$", open(pack_def).read(), re.M)
	if not sig.startswith(("struct ", "class "))}

tu = ['#include "tau.h"', '#include "api.h"', '#include "tau_spec.h"',
	'#include "tau_pack.h"', '#include "table_step_provider.h"',
	"namespace idni::tau_lang {", "using test_node_t = tau_pack::node_t;",
	"#define TAU_TEST_PACK_INST(shard, ...) extern template __VA_ARGS__;",
	"#define TAU_TEST_PACK_LIB(shard, ...) extern template __VA_ARGS__;",
	'#include "test_pack_instances.def"']
probes = {}   # probe line in the unit -> (kind, row)
for i, sig in test_rows.items(): probe(i, sig, "tau_test_row_")
tu.append("} // namespace idni::tau_lang")
tu.extend(f"#define TAU_PACK_INST{v}(id, weight, ...) extern template __VA_ARGS__;" for v in variants)
tu += ["#define TAU_PACK_NODE idni::tau_lang::tau_pack::node_t", '#include "pack_instances.def"']
for i, sig in pack_rows.items(): probe(i, sig, "tau_pack_row_")

work = os.path.join(build, "generated", "test_pack_owners")
os.makedirs(work, exist_ok=True)
cpp, obj = os.path.join(work, "probe.cpp"), os.path.join(work, "probe.o")

# Match libTAU's include paths and definitions. The probe only takes addresses.
for e in json.load(open(os.path.join(build, "compile_commands.json"))):
	if "TAU_static.dir" in e["command"] and re.search(r"(^|/)instantiate_pack(?:_shard_.*)?\.cpp$", e["file"]):
		d = e["directory"]
		a = [x for x in shlex.split(e["command"]) if not re.match(r"-O\d|-flto|-ffat-lto|-fdiagnostics-color=always$", x)]
		break
else: sys.exit(f"{build}: no instantiation unit in compile_commands.json")
a[a.index("-o") + 1] = obj
a[-1] = cpp
# A precompiled header was made for another optimization level.
for flag in ("-include-pch", "-include"):
	while flag in a:
		i = a.index(flag)
		if flag == "-include" and a[i - 1] != "-Xclang": break
		del a[i - 1:i + 3]
a[1:1] = ["-O0", "-g0", "-w", "-ferror-limit=0", "-fno-color-diagnostics"]
# Dropping a probe must not shift later diagnostic line numbers.
dropped = {}
for attempt in range(4):
	open(cpp, "w").write("\n".join(tu) + "\n")
	r = subprocess.run(a, cwd=d, capture_output=True, text=True)
	if r.returncode == 0: break
	# An error in the list itself means the explicit instantiation is stale.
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
		if ln not in probes:
			sys.exit(f"probe failed outside a probe (line {ln}):\n" + r.stderr[-4000:])
		dropped[probes[ln]] = None
	for ln, row in probes.items():
		if row in dropped: tu[ln - 1] = ""
else:
	sys.exit("probe still fails after dropping rows:\n" + r.stderr[-4000:])

# each probe variable -> the symbol its initializer refers to
syms = {}
for l in subprocess.run([readelf, "-sW", obj], capture_output=True, text=True).stdout.splitlines():
	p = l.split()
	if len(p) >= 8 and p[3] == "OBJECT" and "_row_" in p[7]:
		syms[(p[6], int(p[1], 16))] = p[7]
sections = subprocess.run([readelf, "-SW", obj], capture_output=True, text=True).stdout
secidx = {name: i for i, name in re.findall(r"^\s*\[\s*(\d+)\]\s+(\S+)", sections, re.M)}
test_sym, pack_sym = {}, set()
cur = None
for line in subprocess.run([readelf, "-rW", obj], capture_output=True, text=True).stdout.splitlines():
	m = re.match(r"Relocation section '\.rela(\S+)'", line)
	if m: cur = secidx.get(m[1]); continue
	p = line.split()
	if not cur or len(p) < 5 or not re.fullmatch(r"[0-9a-f]+", p[0]): continue
	v = syms.get((cur, int(p[0], 16)), "")
	m = re.search(r"tau_(test|pack)_row_(\d+)", v)
	if not m: continue
	if m[1] == "test": test_sym[int(m[2])] = p[4]
	else: pack_sym.add(p[4])
owned = 0
for k in test_rows:
	t = test_sym.get(k)
	lib = t is not None and t in pack_sym
	test_lines[k] = re.sub(r"^TAU_TEST_PACK_(?:INST|LIB)\(",
		"TAU_TEST_PACK_LIB(" if lib else "TAU_TEST_PACK_INST(", test_lines[k])
	owned += lib
open(test_def, "w").write("\n".join(test_lines))
# the resolved symbols, for checking an object's owners
json.dump({"test_rows": test_sym,
	"pack_rows": sorted(pack_sym)}, open(os.path.join(work, "owners.json"), "w"), indent=0)
for kind, i in dropped:
	print(f"  not resolved, left as it is: {kind}{i}", file=sys.stderr)
print(f"{len(test_rows)} test pack rows, {len(test_sym)} resolved, "
	f"{owned} owned by pack_instances.def ({len(pack_sym)} function rows resolved "
	f"of {len(pack_rows)})",
	file=sys.stderr)
