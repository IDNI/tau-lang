#!/usr/bin/env python3
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Splits the headers of src so that a change inside a function compiles one unit.

See scripts/README.md for the lists, private helpers, --finish and --add.
"""
from collections import Counter, defaultdict
import argparse, hashlib, json, multiprocessing.pool, os, pickle, re, shlex, shutil, subprocess, sys, time

LIMIT = 400          # characters of a body, spacing aside
HOT = {'tree', 'get_hook'}
ADL = {'hash_value', 'swap', 'begin', 'end', 'to_string'}   # called without being named here
# C++ types in the units, and their spelling in the demangled library list.
KINDS = {'Bool': ('Bool',), 'bv_sbf': ('bv', 'sbf_ba'),
	'bv_Bool': ('bv', 'Bool'), 'sbf_Bool': ('sbf_ba', 'Bool')}
LISTED_KINDS = {','.join('cvc5::Term' if x == 'bv' else 'idni::tau_lang::' + x for x in args): k
	for k, args in KINDS.items()}
TYPES = {k: '::idni::tau_lang::node<' + ', '.join('::idni::tau_lang::' + x for x in args) + '>'
	for k, args in KINDS.items()}
NODE = '::idni::tau_lang::tau_pack::node_t'

WORD = re.compile(r'[A-Za-z_]\w+')
TOKEN = re.compile(r'''(?P<c>//[^\n]*|/\*.*?\*/)|(?P<p>^[ \t]*\#(?:[^\n\\]|\\.)*)'''
	r'''|(?P<s>\bR"(?P<d>[^(\s]*)\(.*?\)(?P=d)"|"(?:[^"\\]|\\.)*"|(?<![0-9a-fA-F])'(?:[^'\\]|\\.)*')'''
	r'''|(?P<x>[{};])|(?P<w>[^{};"'/#\n]+|.|\n)''', re.S | re.M)
TEMPLATE = re.compile(r'template<(?:NodeType (?P<node>\w+)|typename\.\.\. ?(?P<pack>\w+))>(?!template)(?P<req>requires \w+<\w+(?:\.\.\.)?>)?')

def norm(x):
	return re.sub(r'\s*([^\w\s])\s*', r'\1', re.sub(r'\s+', ' ', x)).strip()

def parameters_at(h):
	"Opening parenthesis outside a template argument, including in an operator head."
	d = 0
	for i, ch in enumerate(h):
		if ch == '<': d += 1
		elif ch == '>' and h[i - 1] != '-': d -= 1
		elif ch == '(' and d <= 0: return i

def name_at(h):
	i = parameters_at(h)
	if i is not None:
		m = re.search(r'operator[^\w\s(]+$|~?\w+$', h[:i])
		if m: return m.span()

class Function:
	__slots__ = ('head', 'body', 'plain', 'name', 'cls', 'kind', 'par', 'words', 'scope', 'qualified')

def parse(path):
	"the events of one header: ('p', line), ('open', line), ('close',), ('t', text, declared name), ('f', Function)"
	s = open(path, errors='replace').read()
	t = [(' ', ' ') if m['c'] else (m.lastgroup, m[0]) for m in TOKEN.finditer(s)]
	ev, strings, scope = [], [], []
	def raw(a, b):
		o = []
		for k, x in t[a:b]:
			if k == 's': strings.append(x); o.append(f'\x01{len(strings) - 1}\x01')
			else: o.append(x)
		x = re.sub(r'[ \t]+', ' ', ''.join(o)); x = re.sub(r' ?\n\s*', '\n', x).strip()
		return re.sub('\x01(\\d+)\x01', lambda m: strings[int(m[1])], x)
	def close(k):
		d = 0
		for i in range(k, len(t)):
			if t[i][0] == 'x' and t[i][1] in '{}':
				d += 1 if t[i][1] == '{' else -1
				if d == 0: return i + 1
		raise ValueError(f'{path}: a brace is not closed')
	def text(a, b):
		x = raw(a, b)
		if x: ev.append(('t', x, declaration(x)))
	n, k, start = len(t), 0, 0
	while k < n:
		kind, x = t[k]
		if kind == 'p':
			text(start, k)
			ev.append(('p', re.sub(r'\s*(//[^"\n]*|/\*.*?\*/)\s*$', '', x.strip(), flags=re.S)))
		elif kind != 'x':
			k += 1
			continue
		elif x == ';': text(start, k + 1)
		elif x == '}':
			text(start, k)
			ev.append(('close',))
			if scope: scope.pop()
		else:
			hs = norm(''.join(y for _, y in t[start:k]))
			m = re.search(r'(?:^|\W)(namespace(?: [\w:]+)?|extern"C")$', hs)
			if not m:
				end = close(k)
				# A braced initializer is still part of the surrounding declaration.
				if (')' not in hs or hs.count('(') > hs.count(')') or hs.endswith('=')
					or re.search(r'(^|\W)(struct|class|enum|union)\W[^()]*$', hs)
					or re.search(r'\)(noexcept|const|override|->[^:]+)*:(?!:).*[\w>]$', hs)):
					k = end
					continue
				f = make(hs, raw(start, k), raw(k, end), list(scope)) if hs.startswith('template<') else None
				if f: ev.append(('f', f))
				else: text(start, end)
				k = start = end
				continue
			scope.append(m[1].replace('extern"C"', 'extern "C"'))
			ev.append(('open', scope[-1], raw(start, k)))
		k = start = k + 1
	text(start, n)
	return ev

def make(hs, head, body, scope):
	m = TEMPLATE.match(hs)
	if not m: return None
	h = hs[m.end():]; before = h.split('(')[0]
	if re.search(r'\b(inline|constexpr|consteval|friend)\b', before): return None
	if re.search(r'\bauto\b', re.sub(r'=\[.*', '', h)) or 'operator""' in h: return None
	at = name_at(h)
	if not at or any(not x.startswith('namespace ') for x in scope): return None
	c = re.search(r'(\w+)<(\w+)(?:\.\.\.)?>::$', h[:at[0]])
	if not c and h[:at[0]].endswith('::'): return None
	f = Function(); f.head, f.body, f.plain, f.name = head, body, hs, h[at[0]:at[1]]
	f.cls = c[1] if c else ''; f.kind = 'node' if m['node'] else 'pack'; f.par = m['node'] or m['pack']
	f.words = frozenset(WORD.findall(head + ' ' + body))
	f.scope = scope
	# Match inner_function's spelling of members and the call operator.
	f.qualified = (f.cls + '::' if f.cls else '') + ('operator()' if f.name == 'operator' else f.name)
	return f

def without_defaults(h):
	p = parameters_at(h)
	o, d, skip = [], 0, False
	for i in range(p, len(h)):
		ch = h[i]
		if ch in '([{<': d += 1
		if ch in ')]}' or ch == '>' and h[i - 1] not in '-=': d -= 1
		if d == 0: return h[:p] + ''.join(o) + h[i:]
		if d == 1 and ch == '=' and h[i + 1] != '=' and h[i - 1] not in '=!<>': skip = True
		if d == 1 and ch == ',': skip = False
		if not skip: o.append(ch)
	return h

def template_line(h):
	"(template line with its requires, rest) of a head"
	m = re.match(r'\s*template\s*<[^<>]*>\s*(requires\s+\w+\s*<[^<>]*>\s*)?', h)
	return h[:m.end()], h[m.end():]

def instance(f, arg):
	"the explicit instantiation of f for arg, the text of the type or types that take the place of its parameter"
	_, h = template_line(f.head); h = re.sub(r'\[\[.*?\]\]\s*', '', without_defaults(h)); h = re.sub(r'\bstatic\s+', '', h)
	def put(x): return re.sub(rf'\b{f.par}\b', lambda _: arg, x) if f.kind == 'node' else re.sub(rf'\b{f.par}\s*\.\.\.', lambda _: arg, x)
	i = parameters_at(h)
	if f.name.lstrip('~') == f.cls:   # a constructor: without its initializers
		e = 0
		for z in range(i, len(h)):
			e += (h[z] == '(') - (h[z] == ')')
			if e == 0: h = h[:z + 1]; break
	return 'template ' + (put(h) if f.cls else put(h[:i].rstrip()) + f'<{arg}>' + put(h[i:])) + ';'

WRITTEN = set()

def write(path, text):
	WRITTEN.add(path)
	if os.path.exists(path):
		with open(path) as q:
			if q.read() == text: return 0
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with open(path + '.new', 'w') as q: q.write(text)
	os.replace(path + '.new', path); return 1

with open(__file__, 'rb') as _q: READER = hashlib.sha1(_q.read()).hexdigest()   # a header read by another version of this script is read again

def load(a):
	path, cache = a; st = os.stat(path); key = hashlib.sha1(f'{READER} {path} {st.st_mtime_ns} {st.st_size}'.encode()).hexdigest(); q = f'{cache}/{key}'
	if os.path.exists(q):
		with open(q, 'rb') as g: return pickle.load(g), 0
	ev = parse(path); os.makedirs(cache, exist_ok=True)
	with open(q + f'.{os.getpid()}', 'wb') as g: pickle.dump(ev, g)
	os.replace(q + f'.{os.getpid()}', q); return ev, 1

def declaration(x):
	"the name a text of the form `template <NodeType node> result name(...);` declares, or None"
	if '{' in x or not x.startswith('template'): return None
	hs = norm(x); m = TEMPLATE.match(hs)
	if not m or not hs.endswith(';'): return None
	at = name_at(hs[m.end():])
	if not at or hs[m.end():][:at[0]].endswith('::') or re.search(r'\bfriend\b', hs): return None
	return hs[m.end():][at[0]:at[1]]

# The packs of KINDS as a symbol spells them: in idni::tau_lang, where S0_ stands for that namespace.
_BOOL, _BV, _SBF = 'NS0_4BoolE', 'N4cvc54TermE', r'St10shared_ptrINS0_10bdd_handleINS0_4BoolEXtlNS0_11bdd_optionsI[A-Za-z0-9]*?ELh\d+EEEEEE'
SYMBOLS = {'Bool': _BOOL, 'bv_sbf': _BV + _SBF, 'bv_Bool': _BV + _BOOL, 'sbf_Bool': _SBF + rf'(?:{_BOOL}|S[0-9A-Z]*_)'}

OPERATORS = dict(x.split(':') for x in 'eq:== ne:!= lt:< gt:> le:<= ge:>= an:& or:| eo:^ co:~ nt:! cl:() ix:[] aS:= pl:+ mi:- ls:<< rs:>>'.split())

def inner_function(symbol):
	"""(name, kind) of a function for a pack of KINDS, `class::name` for a member, or None. The symbol is read as it
	is: the demanglers of the systems tau builds on do not all know a constraint on a template parameter."""
	m = re.match(r'_ZNK?4idni8tau_lang', symbol); name = None
	if not m: return None
	at = m.end()
	def word(at):
		n = re.compile(r'\d+').match(symbol, at)
		return (symbol[n.end():n.end() + int(n[0])], n.end() + int(n[0])) if n else (None, at)
	while True:
		w, to = word(at)
		if w is None: break
		name, at = w, to
	m = re.compile(r'I(?:TkNS0_8NodeTypeE)?NS0_4nodeIJ').match(symbol, at)
	if not name or not m: return None
	for k, args in SYMBOLS.items():
		e = re.compile(args + 'EEE').match(symbol, m.end())
		if not e or symbol[e.end():e.end() + 1] != 'E': continue   # a further parameter: such a function is not moved
		w, to = word(e.end() + 1); c = symbol[to:to + 2]
		if not w and re.match(r'[CD]\d', c): w = '~' * (c[0] == 'D') + name
		elif not w and c in OPERATORS: w = 'operator' + OPERATORS[c]
		return (name + '::' + w if w else name), k

def inner_functions(objects, nm):
	"the functions for the packs of KINDS, as (name, kind): those that some of the objects refers to and does not define, and those that one defines"
	def symbols(f):
		for n in nm.split(','):   # an llvm-nm older than the compiler refuses objects for link time optimization, and another nm sees no name in them
			r = subprocess.run([n, f, *objects], capture_output=True, text=True) if shutil.which(n) else None
			if r and not r.returncode and '4idni' in r.stdout: return {l.split()[-1] for l in r.stdout.split('\n') if '4idni' in l}
		sys.exit(f'split-headers: none of {nm} reads the names in {objects[0]}; -DCMAKE_NM=PROGRAM names one of the version of the compiler')
	return tuple({f for f in map(inner_function, symbols(q)) if f} for q in ('--undefined-only', '--defined-only'))

def read_inner(*paths):
	pairs = set()
	for path in paths:
		if not path or not os.path.exists(path): continue
		for line in open(path):
			if line.strip() and not line.startswith('#'):
				n, k = line.split()
				pairs.add((n, k))
	return pairs

LISTED = re.compile(r'\b(\w+)<idni::tau_lang::node<([^<>]*)>>(?:::(~?\w+|operator[^\w\s(]+))?\(')
PACK_ROW = re.compile(r'TAU_PACK_INST[A-Z_]*\((\d+), (\d+), (.*)\)\s*(?://.*)?$')
TEST_ROW = re.compile(r'TAU_TEST_PACK_\w+\(\d+, (.*)\)\s*(?://.*)?$')

def listed_inner(line):
	"(name, kind) of the function a line of pack_instances.def lists for a pack of KINDS, or None"
	m = LISTED.search(line) if line.startswith('TAU_PACK_INST') else None
	k = LISTED_KINDS.get(m[2].replace(' ', '')) if m else None
	return (m[1] + ('::' + m[3] if m[3] else ''), k) if k else None

def parameters(h):
	"Count parameters of a template head or its explicit instantiation."
	at = parameters_at(h)
	if at is None: return None
	n, d = 1, 0
	for z in range(at, len(h)):
		d += (h[z] in '(<[{') - (h[z] in ')]}' or h[z] == '>' and h[z - 1] != '-')
		if h[z] == ',' and d == 1: n += 1
		if d == 0: return 0 if h[at + 1:z].strip() in ('', 'void') else n

def add_inner(path, found):
	"writes found into the file path, whose comment lines stay"
	old = open(path).read().split('\n') if os.path.exists(path) else []
	have = {tuple(l.split()) for l in old if l.strip() and not l.startswith('#')}
	write(path, '\n'.join([l for l in old if l.startswith('#')] + [f'{n} {k}' for n, k in sorted(have | found)]) + '\n')

def say_lacking(a, needed, inner):
	"Report just what this archive needs beyond the two source lists."
	lacks = read_inner(a.out + '/inner_found.txt') & needed - inner
	f = a.out + '/inner_lacks.txt'
	if not lacks: return
	write(f, ''); add_inner(f, lacks)
	print(f'split-headers: src/{os.path.basename(a.inner)} lacks {len(lacks)} functions. A fresh split build compiles them with the full headers. '
		f'To add them run python3 scripts/split-headers.py --add {os.path.relpath(f, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))}', flush=True)

def listed(h):
	"the function an instance line `result name<arguments>(parameters)` names, or '' for a class"
	if re.match(r'\s*(struct|class)\s', h): return ''
	q = h[:parameters_at(h)].rstrip()
	e = 0
	if q.endswith('>'):
		for z in range(len(q) - 1, -1, -1):
			e += (q[z] == '>') - (q[z] == '<')
			if e == 0: q = q[:z].rstrip(); break
	m = re.search(r'\w+$', q)
	return m[0] if m else ''

OWN_PACK = re.compile(r'^\s*#\s*define\s+bas_pack\s+(?!TAU_PACK_FULL_BAS\b)|"fixture_packs\.h"|\b(?!tau_ba\b|repl_evaluator\b)\w+\s*<\s*TAU_PACK_BASE_BAS\s*>', re.M)   # test_helpers.h makes node<bas_pack> of it
OWN_NODE = re.compile(r'\bnode<\s*(?!bas_pack\b|PackBAs\b|BAs\b)[\w:]')

def reachable(names, edges):
	"Includes and calls can both be cyclic."
	seen, pending = set(), set(names)
	while pending:
		n = pending.pop()
		seen.add(n)
		pending.update(edges[n] - seen)
	return seen

def own_pack_tests(src, tests, count, out):
	"Count external uses and follow suite includes while each file is in hand."
	own, includes, wrote = set(), {}, 0
	for r in (src, *tests):
		for d, _, names in os.walk(r):
			suite = r != src or '/tests' in d
			for name in names:
				if not (name.endswith('.cpp') or suite and name.endswith('.h')): continue
				path = os.path.join(d, name)
				text = open(path, errors='replace').read()
				if r != src or name.endswith('.cpp'): count.update(set(WORD.findall(text)))
				if out and r == src and name.endswith('.cpp') and '/tests/' not in path:
					wrote += write(f'{out}/src/{os.path.relpath(path, src)}', f'#line 1 "{path}"\n' + text)
				if not suite: continue
				code = re.sub(r'//[^\n]*', '', text)
				if OWN_PACK.search(code) or OWN_NODE.search(code): own.add(name)
				else: own.discard(name)
				includes[name] = re.findall(r'#include "([^"]+)"', text)
	users = defaultdict(set)
	for name, headers in includes.items():
		for h in headers: users[os.path.basename(h)].add(name)
	own = reachable(own, users)
	return sorted(x[:-4] for x in own if x.startswith('test_') and x.endswith('.cpp')), wrote

def included(p, line, files):
	"the header of src that the #include line in header p names, or None"
	m = re.match(r'#\s*include\s*"([^"]+)"', line)
	for q in (os.path.normpath(os.path.join(os.path.dirname(p), m[1])), os.path.normpath(m[1])) if m else ():
		if q in files: return q

def include_order(files, pack_header):
	"""the headers in the order a compiler reads them: a header after those it includes at its top and before those it
	includes further down, the set of those the precompiled header
	holds, and the header to include for the text of a given one. So a body sees no helper of a later header,
	as in src: two helpers may share a name."""
	order, seen, by = [], set(), {}
	def visit(p, parent=None):
		if p in seen: return
		seen.add(p); by[p] = parent; later = []; content = False
		for e in files[p]:
			if e[0] in 'tf' or e[0] == 'open': content = True
			elif e[0] == 'p':
				q = included(p, e[1], files)
				if q and content: later.append(q)
				elif q: visit(q, p)
		order.append(p)
		for q in later: visit(q, p)
	pack = re.findall(r'^#include "([^"]+)"', open(pack_header).read(), re.M) if pack_header and os.path.exists(pack_header) else []
	for p in ('api.h', 'tau_spec.h', 'table_step_provider.h', 'pack_extern.h', *pack):
		if p in files: visit(p)
	shared = set(order)
	for p in sorted(files): visit(p)
	def includable(p):   # a .tmpl.h, or a part without an include guard, comes with the header that includes it
		while by[p] and (p.endswith('.tmpl.h') or not any(e[0] == 'p' and re.match(r'#\s*(ifndef|pragma once)', e[1]) for e in files[p][:2])): p = by[p]
		return p
	return order, shared, includable

def free_memory():
	"the bytes a new process can use, 0 where the system does not tell"
	try: return next(int(l.split()[1]) << 10 for l in open('/proc/meminfo') if l.startswith('MemAvailable'))
	except (OSError, StopIteration): return 0

def partition(rows, count, previous):
	"Keep known positions and put new entries with their predecessor. Balance only a fresh plan."
	total = sum(w for _, w in rows) or 1
	plan, start, unit = {}, 0, 0
	for key, weight in rows:
		if previous is None: unit = min(count - 1, (2 * start + weight) * count // (2 * total))
		else: unit = previous.get(key, unit)
		plan[key] = unit
		start += weight
	return plan

def finish(a, src, out, found, made, listed_pairs, names, units):
	"""compiles the functions of found over whole headers, one object for each kind, into the archive; the units of the
	next build hold them. What they call in turn comes with them, since no body is missing there, and is noted too."""
	whole = out + '/whole'
	for q in os.listdir(src):
		if q.endswith('.def'):   # without the lines for inner packs: a function they declare extern would not come with its caller
			write(f'{whole}/src/{q}', '\n'.join(l for l in open(f'{src}/{q}').read().split('\n') if not any(f'node<{x}>' in l.replace(', ', ',') for x in LISTED_KINDS)) + '\n')
	core = [os.path.relpath(h, src) if h.startswith(src + '/') else h for h in a.core.split(',') if h]
	write(whole + '/include/tau.h', open(src + '/tau.h.in').read().replace('@TAU_HEADER_CONTENT@', '\n'.join(f'#include "{h}"' for h in core)))
	c = next(c for c in json.load(open(a.commands)) if c['file'].endswith('/units/split_rest_0.cpp')); w = shlex.split(c['command']); r = []; i = 0
	while i < len(w):   # the same command without the precompiled header, over the whole headers
		if w[i] == '-Xclang' and w[i + 1] in ('-include-pch', '-include'): i += 4; continue
		if w[i] in ('-c', '-o', '-include', '-MF', '-MT'): i += 2; continue
		if w[i] not in (c['file'], '-MD'): r.append(w[i].replace(out + '/include', whole + '/include').replace(out + '/src', whole + '/src'))
		i += 1
	# the build does not count these compiles among its jobs, and each takes up to 4 GB: as many at once as the free memory holds
	with multiprocessing.pool.ThreadPool(max(1, min(len(units), os.cpu_count() or 1, free_memory() // (4 << 30)))) as pool:
		exits = pool.map(lambda u: subprocess.run([*r, '-c', u + '.cpp', '-o', u + '.o'], cwd=c['directory']).returncode, units)
	for u, e in zip(units, exits):
		if e: sys.exit(f'split-headers: {u}.cpp does not compile (exit {e}); without a message above it was ended, as for lack of memory: start the build again')
	objects = [u + '.o' for u in units]
	subprocess.run([a.ar, 'rs', a.finish, *objects], check=True, stderr=subprocess.DEVNULL)
	called = {x for x in inner_functions(objects, a.nm)[1] - made if x[0] in names}; add_inner(a.out + '/inner_found.txt', called)
	used, made = inner_functions([a.finish], a.nm); left = used - made
	if left: sys.exit('split-headers: still not defined: ' + ', '.join(f'{n} {k}' for n, k in sorted(left)[:20]))
	say_lacking(a, used | found | called, listed_pairs)

def main():
	if sys.argv[1:2] == ['--add']:   # FILE...: their functions into the list of the sources
		if gone := [q for q in sys.argv[2:] if not os.path.exists(q)]: sys.exit('split-headers: no such file: ' + ', '.join(gone))
		return add_inner(os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/src/pack_inner_instances.txt',
			read_inner(*sys.argv[2:]))
	ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
	ap.add_argument('--src', required=True); ap.add_argument('--out', required=True); ap.add_argument('--tests', nargs='*', default=[])
	ap.add_argument('--inner', required=True); ap.add_argument('--pack', required=True, help='the algebras of the pack inside tau_ba, as C++ text')
	ap.add_argument('--pack-header', help='the generated tau_pack.h, which names the headers of the algebras')
	ap.add_argument('--units', type=int, default=40); ap.add_argument('--rest', type=int, default=8)
	ap.add_argument('--finish', help='an archive of the units: adds the instances it refers to and does not hold'); ap.add_argument('--nm', default='nm'); ap.add_argument('--ar', default='ar'); ap.add_argument('--commands', help='compile_commands.json, for --finish')
	ap.add_argument('--core', default='', help='the headers tau.h consists of, with commas, for --finish')
	a = ap.parse_args(); t0 = time.time()
	src, out = os.path.abspath(a.src), os.path.abspath(a.out)
	pack = open(src + '/pack_instances.def').read().split('\n')
	listed_pairs = read_inner(a.inner)
	if a.finish:
		used, made = inner_functions([a.finish], a.nm); found = used - made
		if not found:
			listed_pairs.update(filter(None, map(listed_inner, pack)))
			return say_lacking(a, used, listed_pairs)

	# Preserve the original lines for the filtered list. A retained overload
	# needs the kinds of its own arity, not every kind listed for that name.
	inner, overloads, rows = defaultdict(set), defaultdict(set), {}
	for i, line in enumerate(pack):
		pair = listed_inner(line)
		if pair: listed_pairs.add(pair)
		m = PACK_ROW.match(line)
		if not m: continue
		name = listed(m[3])
		rows[i] = name, m[1], int(m[2])
		if name: overloads[name, parameters(m[3])].add(pair[1] if pair else '')
	for n, k in listed_pairs | read_inner(out + '/inner_found.txt'): inner[n].add(k)

	# doctest.h is put there by the configure step of the suites
	heads = sorted(os.path.join(d, x) for d, _, names in os.walk(src) for x in names
		if x.endswith('.h') and '/tests/' not in d + '/' and (d != src or x != 'doctest.h'))
	todo = [(p, out + '/cache') for p in heads]
	if len(todo) > 40 and not os.path.exists(out + '/cache'):
		with multiprocessing.Pool(min(8, os.cpu_count() or 1)) as pool: got = pool.map(load, todo, chunksize=2)
	else: got = list(map(load, todo))
	files = {os.path.relpath(p, src): g[0] for p, g in zip(heads, got)}; read = sum(g[1] for g in got)
	order, shared, includable = include_order(files, a.pack_header); files = {p: files[p] for p in order}
	# a header included inside a namespace of another one stands in that namespace
	outer = {}
	for p, ev in files.items():
		sc = []
		for e in ev:
			if e[0] == 'open': sc.append(e[1])
			elif e[0] == 'close' and sc: sc.pop()
			elif e[0] == 'p' and sc:
				q = included(p, e[1], files)
				if q: outer[q] = list(sc)
	where = {e[1]: (p, i) for p, ev in files.items() for i, e in enumerate(ev) if e[0] == 'f'}
	groups = defaultdict(list)
	pack_functions, eligible = set(), set()
	for f, (p, i) in where.items():
		if p in outer: f.scope = outer[p] + f.scope
		if f.cls in HOT: continue
		if f.kind == 'node' or f.cls == 'tau_ba' or 'tau_ba<' + f.par + '...>' in f.plain: pack_functions.add(f)
		groups[tuple(f.scope), f.cls, re.sub(r'\bstatic ', '', f.plain)].append(f)
	for group in groups.values():
		if len({where[f][0] for f in group}) == 1:
			eligible.update(f for f in group if f in pack_functions or any('tau_ba_detail' in s for s in f.scope))
	del groups
	moved = {f for f in eligible if len(re.sub(r'\s+', '', f.body)) >= LIMIT}

	# A private helper takes its own helpers with it. Count uses outside
	# the name's own declarations and definitions, including external callers.
	count, items = Counter(), defaultdict(list)
	suites, wrote = own_pack_tests(src, a.tests, count, None if a.finish else out)
	for p, ev in files.items():
		for i, e in enumerate(ev):
			if e[0] == 'f':
				f = e[1]
				if f.cls and f in moved: continue
				name = None if f.cls else f.name
				words = set(WORD.findall(f.head)) if f in moved else f.words
			elif e[0] in ('t', 'p'):
				name = e[2] if e[0] == 't' else None
				words = set(WORD.findall(e[1]))
			else: continue
			if name:
				items[name].append((p, i, words))
				if name in words: count[name] -= 1
			count.update(words)
	private = set()
	pending = {n for n in items if n.isidentifier() and n not in ADL
		and any(files[p][i][0] == 'f' for p, i, _ in items[n])}
	while ready := {n for n in pending if not count[n]}:
		private.update(ready); pending -= ready
		for n in ready:
			for _, _, words in items[n]: count.subtract(words)
	# Even a short private helper needs its own definition when other units
	# see an extern declaration for it.
	listed_names = {n for n, _ in overloads}
	moved.update(f for f in eligible if not f.cls and f.name in private and f.name in listed_names)
	free = {f.name for f in moved if not f.cls}
	def unstatic(x, n): return re.sub(r'\bstatic\s+', '', x, count=1) if n in free else x
	def headers(to, whole):
		"writes the headers to the folder to: the shared ones, or whole ones, in which nothing is missing"
		n_wrote = 0
		for p, ev in files.items():
			o = []
			for e in ev:
				if e[0] == 'p': o.append(re.sub(r'"((?:\.\./)+[^"]*)"', lambda m: m[0] if os.path.normpath(os.path.join(os.path.dirname(p), m[1]))[:2] != '..' else '"' + os.path.normpath(os.path.join(src, os.path.dirname(p), m[1])) + '"', e[1]))
				elif e[0] == 'open': o.append(e[2] + ' {')
				elif e[0] == 'close': o.append('}')
				elif e[0] == 't':
					n = e[2]
					if whole or n not in private: o.append(unstatic(e[1], n) if n else e[1])
				else:
					f = e[1]
					if not whole and not f.cls and f.name in private: continue
					if whole or f not in moved: o.append(unstatic(f.head, f.name if f in moved else None) + ' ' + f.body)
					elif not f.cls: o.append(unstatic(f.head, f.name) + ';')
			x = '\n'.join(o) + '\n'
			if p == 'undefs.h': x = '#ifndef TAU_SPLIT_UNIT\n' + x + '#endif\n'   # a unit's bodies still use these macros
			if p == 'pack_pch.h': x = '#define TAU_SPLIT_UNIT\n' + x
			n_wrote += write(f'{to}/{p}', x)
		return n_wrote
	def context(p, chosen, emit=None):
		"Keep directives and namespaces around the selected declarations, bodies or instances."
		ev = files[p]; pp = [i for i, e in enumerate(ev) if e[0] == 'p']; guard, opened = set(), []
		for i, k in zip(pp, pp[1:] + [None]):   # an include guard, wherever it stands: #ifndef X, #define X and its #endif
			w = ev[i][1].lstrip('#').split()
			if w[0] in ('if', 'ifdef', 'ifndef'):
				g = w[0] == 'ifndef' and k is not None and ev[k][1].lstrip('#').split() == ['define', w[1]]
				opened.append(g)
				if g: guard |= {i, k}
			elif w[0] == 'endif' and opened and opened.pop(): guard.add(i)
		o = []
		for i, e in enumerate(ev):
			if e[0] == 'p' and i not in guard and not re.match(r'#\s*(include|pragma)', e[1]): o.append(e[1])
			elif e[0] == 'open': o.append(e[2] + ' {')
			elif e[0] == 'close':
				if o and o[-1].endswith(' {') and 'namespace' in o[-1] and '(' not in o[-1]: o.pop()
				else: o.append('}')
			elif i in chosen: o += emit(e[1]) if emit else chosen[i]
		return [x + ' {' for x in outer.get(p, ())] + o + ['}'] * len(outer.get(p, ()))
	def definition(f):
		t, r = template_line(f.head)
		h = t + without_defaults(r)
		if f in moved: h = re.sub(r'\bstatic\s+', '', h, count=1)
		return [h + ' ' + f.body]

	def includes(paths):
		extra = dict.fromkeys(includable(p) for p in files if p in paths and p not in shared)
		return ['#include "pack_pch.h"'] + [f'#include "{q}"' for q in extra]

	beside, beside_kinds = defaultdict(list), {}
	def instances(at, only=None):
		def put(f):
			if only is not None: return [instance(f, TYPES[only])] if f.kind == 'node' else []
			ks = beside_kinds.get(f)
			lines = []
			if ks is None or '' in ks: lines.append(instance(f, a.pack if f.kind == 'pack' else NODE))
			if f.kind == 'node':
				for k in sorted(inner.get(f.qualified, ()) if ks is None else ks - {''}):
					lines.append(instance(f, TYPES[k]))
			return lines
		return [line for p in files if p in at for line in context(p, at[p], put)]

	if a.finish:
		whole = out + '/whole'
		headers(whole + '/src', True)
		print(f'split-headers: {len(found)} functions for inner packs have no unit yet; compiling them now', flush=True)
		# Save before compiling, so an interrupted build can use the regular units on restart.
		add_inner(out + '/inner_found.txt', found)
		units = []
		for k in sorted({k for _, k in found}):
			at = defaultdict(set)
			for f in moved:
				if (f.qualified, k) in found:
					p, i = where[f]; at[p].add(i)
			o = ['// Written by scripts/split-headers.py: instances for the inner pack ' + k + ' that no unit holds yet']
			units.append(f'{whole}/split_found_{k}')
			write(units[-1] + '.cpp', '\n'.join(o + includes(at) + instances(at, k)) + '\n')
		return finish(a, src, out, found, made, listed_pairs, {f.qualified for f in moved}, units)

	wrote += headers(out + '/src', False)
	if not os.path.exists(out + '/inner_found.txt'): write(out + '/inner_found.txt', '# Written by scripts/split-headers.py --finish\n')
	gone = {f.name for f in moved} | private
	rest = [(key, w) for name, key, w in rows.values() if name not in gone]
	keep = [line for i, line in enumerate(pack) if i not in rows or rows[i][0] not in gone]
	wrote += write(out + '/src/pack_instances.def', '\n'.join(keep))
	keep = [line for line in open(src + '/test_pack_instances.def').read().split('\n')
		if not (m := TEST_ROW.match(line)) or listed(m[1]) not in gone]
	wrote += write(out + '/src/test_pack_instances.def', '\n'.join(keep))
	wrote += write(out + '/tests.cmake', '# Written by scripts/split-headers.py\nset(TAU_SPLIT_OWN_PACK_TESTS ' + ' '.join(suites) + ')\n')

	# The filtered lists lose all overloads of a moved name. Put the ones
	# still in the header beside the preceding body.
	before, keys = None, {}
	for f, (p, i) in where.items():
		if f in moved:
			keys[f] = f'{p}|{f.cls}|{f.plain[:300]}'
			before = f
		elif f.name in listed_names and f.name in gone and f in pack_functions and (f.cls or f.name not in private):
			ks = overloads.get((f.name, parameters(f.plain)))
			if ks: beside[before].append((p, i)); beside_kinds[f] = ks

	q = out + '/plan.json'
	old = json.load(open(q)) if os.path.exists(q) else {}
	if old.get('n') != [a.units, a.rest]: old = {}
	weights = [(key, len(f.body) * (1 + len(inner.get(f.qualified, ())))) for f, key in keys.items()]
	plan = partition(weights, a.units, old.get('plan'))
	rp = partition(rest, a.rest, old.get('rest') or None)
	units = defaultdict(list)
	for f, key in keys.items(): units[plan[key]].append(f)
	# Resolve private dependencies once. Only a small helper brings its body.
	deps, decls, local = defaultdict(set), defaultdict(list), set()
	for n in private:
		if len({p for p, i, _ in items[n] if files[p][i][0] == 'f'}) > 1: local.add(n)
		for p, i, words in items[n]:
			e = files[p][i]
			small = e[0] == 'f' and e[1] not in moved
			head = e[1] if e[0] == 't' else e[1].head + ';'
			decls[n].append((p, i, unstatic(head, n), small))
			deps[n].update(private.intersection(words if small else WORD.findall(head)))

	for u in range(a.units):
		mine = units[u]
		need = reachable((w for f in mine for w in f.words if w in private), deps)
		first, here = defaultdict(dict), defaultdict(dict)
		sm, at = defaultdict(set), defaultdict(set)
		for n in need:
			# Helpers sharing a name in different headers must be declared in header order.
			d = here if n in local else first
			for p, i, head, small in decls[n]:
				d[p][i] = [head]
				if small: sm[p].add(i)
		for f in mine:
			p, i = where[f]; at[p].add(i)
		o = ['// Written by scripts/split-headers.py: bodies of ' + ', '.join(sorted(at)) + '.']
		o += includes(first.keys() | here.keys() | at.keys())
		for p in files:
			if p in first: o += context(p, first[p])
		for p in files:
			if p in here: o += context(p, here[p])
			if p in sm: o += context(p, sm[p], definition)
			if p in at: o.append(f'// {p}'); o += context(p, at[p], definition)
		for f in ([None] if u == 0 else []) + mine:
			for p, i in beside.get(f, ()): at[p].add(i)
		o += instances(at)
		wrote += write(f'{out}/units/split_{u:02d}.cpp', '\n'.join(o) + '\n')
	for u in range(a.rest):
		wrote += write(f'{out}/units/split_rest_{u}.cpp', ''.join(f'#define TAU_PACK_IS_{i} ~, 1\n' for i, _ in rest if rp[i] == u) + '#include "instantiate_pack_shard.h"\n')
	write(q, json.dumps({'n': [a.units, a.rest], 'plan': plan, 'rest': rp}))
	for d in ('src', 'units'):   # what no header or source of src stands behind any more
		for g, _, l in os.walk(f'{out}/{d}'):
			for x in l:
				if os.path.join(g, x) not in WRITTEN: os.remove(os.path.join(g, x))
	print(f'split-headers: {len(files)} headers, {read} read; {len(moved)} functions in {a.units} units, {len(private)} private helpers, {len(rest)} other instances; {wrote} files written, {time.time() - t0:.1f} s')

if __name__ == '__main__': main()
