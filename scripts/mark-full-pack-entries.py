#!/usr/bin/env python3
# mark-full-pack-entries.py <build-dir>
#
# The units of the fixture packs (tests/fixture_packs.h) instantiate every
# TAU_PACK_INST line of src/pack_instances.def over packs with fewer algebras
# than the default one. A function that needs an algebra such a pack lacks does
# not compile there. This script finds all of these lines and marks them
# TAU_PACK_INST_FULL, which the fixture units skip.
#
# The compiler instantiates a function once in a unit and reports its error
# once, under the first line that reaches it, or under no line when it is
# reached through another function: the script compiles each fixture unit
# (syntax only) without the lines that failed, and in halves where no line is
# named, until what is left compiles. A marked function is no longer declared
# extern for these packs, so a caller of it that is not marked instantiates it
# and fails in turn: the script starts again with the new marks, until there are
# none. Run it on a
# configured layered release build whose target TAU_test_pch is built, after
# scripts/gen-pack-instances.py, or when a fixture unit fails.
import concurrent.futures, json, os, re, shlex, subprocess, sys, tempfile

if len(sys.argv) != 2: sys.exit("usage: mark-full-pack-entries.py <build-dir>")
build = os.path.abspath(sys.argv[1])
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
pack_def = os.path.join(root, "src", "pack_instances.def")
rows = open(pack_def).read().split("\n")
id_of = {}
for n, l in enumerate(rows, 1):
	m = re.match(r"TAU_PACK_INST(?:_HOT)?\((\d+), ", l)
	if m: id_of[n] = m.group(1)

units = []
for e in json.load(open(os.path.join(build, "compile_commands.json"))):
	if re.search(r"/instantiate_fixture_\w+_\d+\.cpp$", e["file"]):
		a = shlex.split(e["command"])
		if "-o" in a: i = a.index("-o"); del a[i:i + 2]
		if a[-2] == "-c": a = a[:-2] + ["-fsyntax-only"] + a[-1:]
		units.append((e["directory"], a, e["file"]))
if not units: sys.exit(f"{build}: no unit of a fixture pack; is the build layered?")

line_of = {i: n for n, i in id_of.items()}

def compile_ids(unit, ids):
	"""whether the unit compiles with the entries ids alone, and the lines of
	the list its errors name"""
	d, a, f = unit
	src = "\n".join(l for l in open(f).read().split("\n")
		if not (m := re.match(r"#define TAU_PACK_IS_(\d+) ", l)) or m.group(1) in ids)
	with tempfile.TemporaryDirectory() as t:
		cpp = os.path.join(t, os.path.basename(f))
		open(cpp, "w").write(src)
		r = subprocess.run(a[:-1] + ["-ferror-limit=0", "-fno-color-diagnostics",
			"-fno-caret-diagnostics", "-ftemplate-backtrace-limit=0", cpp],
			cwd=d, capture_output=True, text=True)
	return r.returncode == 0, {int(n) for n in re.findall(
		r"pack_instances\.def:(\d+):\d+: ", r.stderr)}, r.stderr

def bad_ids(unit):
	"""the ids of the unit that do not compile. An error names the line of the
	list only when the line reaches it directly; the others are found by halves."""
	ids = [i for i in re.findall(r"#define TAU_PACK_IS_(\d+) ", open(unit[2]).read())
		if i in line_of and rows[line_of[i] - 1].startswith(("TAU_PACK_INST(", "TAU_PACK_INST_HOT("))]
	name = os.path.basename(unit[2])
	if compile_ids(unit, set(ids))[0]:
		print(f"{name}: compiles, {len(ids)} entries", file=sys.stderr, flush=True)
		return set()
	ok, _, err = compile_ids(unit, set())
	if not ok: raise SystemExit(f"{unit[2]} fails without any entry:\n" + err[-4000:])
	bad, todo = set(), [ids]
	while todo:
		part = [i for i in todo.pop() if i not in bad]
		if not part: continue
		ok, lines, _ = compile_ids(unit, set(part))
		if ok: continue
		named = {id_of[n] for n in lines if n in id_of} & set(part)
		if named: bad |= named; todo.append(part)
		elif len(part) == 1: bad |= set(part)
		else: todo += [part[:len(part) // 2], part[len(part) // 2:]]
	print(f"{name}: {len(bad)} of {len(ids)} entries fail", file=sys.stderr, flush=True)
	return bad

total = 0
while True:
	# the declarations of the fixture packs follow the marks
	subprocess.run(["ninja", "TAU_test_pch"], cwd=build, check=True, stdout=sys.stderr)
	with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as ex:
		marked = {line_of[i] for b in ex.map(bad_ids, units) for i in b}
	for n in sorted(marked):
		rows[n - 1] = re.sub(r"^TAU_PACK_INST(?:_HOT)?\(", "TAU_PACK_INST_FULL(", rows[n - 1])
		print("  " + rows[n - 1][:150], file=sys.stderr, flush=True)
	if not marked: break
	open(pack_def, "w").write("\n".join(rows)); total += len(marked)
print(f"{total} lines marked TAU_PACK_INST_FULL; every fixture unit compiles", file=sys.stderr)
