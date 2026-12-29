#!/usr/bin/env python3
# A fixture without an algebra may fail on several callers of one function.
# Rebuild the PCH after marking them: their own callers may now fail too.
import concurrent.futures, json, os, re, shlex, subprocess, sys, tempfile

if len(sys.argv) != 2: sys.exit("usage: mark-full-pack-entries.py <build-dir>")
build = os.path.abspath(sys.argv[1])
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
pack_def = os.path.join(root, "src", "pack_instances.def")
rows = open(pack_def).read().split("\n")
id_of = {n: m[1] for n, line in enumerate(rows, 1)
	if (m := re.match(r"TAU_PACK_INST(?:_HOT)?\((\d+), ", line))}

units = []
for e in json.load(open(os.path.join(build, "compile_commands.json"))):
	if re.search(r"/instantiate_fixture_\w+_\d+\.cpp$", e["file"]):
		a = shlex.split(e["command"])
		if "-o" in a: i = a.index("-o"); del a[i:i + 2]
		if a[-2] == "-c": a = a[:-2] + ["-fsyntax-only"] + a[-1:]
		units.append((e["directory"], a, e["file"]))
if not units: sys.exit(f"{build}: no unit of a fixture pack; is the build layered?")

def compile_ids(unit, lines, ids):
	"""Keep the context of the failing unit while isolating its entries."""
	d, a, f = unit
	src = "\n".join(line for i, line in lines if i is None or i in ids)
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
	# Ninja may have repartitioned the fixture since the previous round.
	source = [(m[1] if (m := re.match(r"#define TAU_PACK_IS_(\d+) ", line)) else None, line)
		for line in open(unit[2]).read().split("\n")]
	ids = [i for i, _ in source if i in line_of]
	name = os.path.basename(unit[2])
	bad, todo = set(), [ids]
	while todo:
		part = todo.pop()
		ok, lines, error = compile_ids(unit, source, set(part))
		if ok: continue
		if not part: raise SystemExit(f"{unit[2]} fails without any entry:\n" + error[-4000:])
		named = {id_of[n] for n in lines if n in id_of} & set(part)
		if named:
			bad.update(named)
			if len(named) < len(part): todo.append([i for i in part if i not in named])
		elif len(part) == 1: bad.add(part[0])
		else: todo += [part[:len(part) // 2], part[len(part) // 2:]]
		# Check the empty unit before blaming any row. Keep the diagnostics
		# of the full unit so we never have to compile it twice.
		if part is ids: todo.append([])
	msg = f"{len(bad)} of {len(ids)} entries fail" if bad else f"compiles, {len(ids)} entries"
	print(f"{name}: {msg}", file=sys.stderr, flush=True)
	return bad

total = 0
while True:
	line_of = {i: n for n, i in id_of.items()}
	# the declarations of the fixture packs follow the marks
	subprocess.run(["ninja", "TAU_test_pch"], cwd=build, check=True, stdout=sys.stderr)
	with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as ex:
		marked = {line_of[i] for b in ex.map(bad_ids, units) for i in b}
	for n in sorted(marked):
		del id_of[n]
		rows[n - 1] = re.sub(r"^TAU_PACK_INST(?:_HOT)?\(", "TAU_PACK_INST_FULL(", rows[n - 1])
		print("  " + rows[n - 1][:150], file=sys.stderr, flush=True)
	if not marked: break
	open(pack_def, "w").write("\n".join(rows)); total += len(marked)
print(f"{total} lines marked TAU_PACK_INST_FULL; every fixture unit compiles", file=sys.stderr)
