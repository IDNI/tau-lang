#!/usr/bin/env python3
# To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
"""Splits the headers of src so that a change inside a function compiles one unit.

Every unit of a build includes nearly every header, and most of the text of these
headers is bodies of function templates over the node type or the pack. This
script writes

  OUT/src/...           the same headers, where such a function is declared only
  OUT/units/*.cpp       these bodies, each in one unit that also instantiates it

cmake/tau-split.cmake compiles the engine, the CLI and the suites against
OUT/src. A file is written only when its text changes, comments and line breaks
aside, so a change of a body leaves every file but its own unit as it is.

What is taken out is decided by the text alone; no list has to be kept:

* a function template whose only parameter is the node (`template <NodeType node>`)
  or the pack (`template <typename... BAs>`), a member of a class template
  defined outside the class included, with a body of LIMIT characters or more;
* not one that is `inline`, `constexpr` or has an `auto` parameter or result, and
  no member of the classes in HOT, which every engine function calls;
* a helper that no other header, source or test names is not even declared in
  OUT/src: it stands in the units that use it.

The functions are instantiated for the configured pack. The packs inside it (KINDS)
need only some of them, and which ones a build shows: with --finish LIBRARY the
script reads what the archived library refers to and does not hold, compiles that
once over the headers with all bodies, adds it to the library, and leaves the names,
with those of the functions these call in turn, in OUT/inner_found.txt for the units
of the next build. The file --inner names may hold them beforehand, one `name kind`
a line; a build says when it lacks some, and `split-headers.py --add FILE` adds
those of FILE.
"""
import argparse, hashlib, json, multiprocessing.pool, os, pickle, re, shlex, shutil, subprocess, sys, time

LIMIT = 400          # characters of a body, spacing aside
UNIT = 60000         # characters of bodies in one unit, about
HOT = {'tree', 'get_hook'}
ADL = {'hash_value', 'swap', 'begin', 'end', 'to_string'}   # called without being named here
KINDS = {'Bool': '::idni::tau_lang::node<::idni::tau_lang::Bool>',
	'bv_sbf': '::idni::tau_lang::node<::idni::tau_lang::bv, ::idni::tau_lang::sbf_ba>',
	'bv_Bool': '::idni::tau_lang::node<::idni::tau_lang::bv, ::idni::tau_lang::Bool>',
	'sbf_Bool': '::idni::tau_lang::node<::idni::tau_lang::sbf_ba, ::idni::tau_lang::Bool>'}
NODE = '::idni::tau_lang::tau_pack::node_t'

TOKEN = re.compile(r'''(?P<c>//[^\n]*|/\*.*?\*/)|(?P<p>^[ \t]*\#(?:[^\n\\]|\\.)*)'''
	r'''|(?P<s>\bR"(?P<d>[^(\s]*)\(.*?\)(?P=d)"|"(?:[^"\\]|\\.)*"|(?<![0-9a-fA-F])'(?:[^'\\]|\\.)*')'''
	r'''|(?P<x>[{};])|(?P<w>[^{};"'/#\n]+|.|\n)''', re.S | re.M)
TEMPLATE = re.compile(r'template<(?:NodeType (?P<node>\w+)|typename\.\.\. ?(?P<pack>\w+))>(?!template)(?P<req>requires \w+<\w+(?:\.\.\.)?>)?')

def norm(x):
	return re.sub(r'\s*([^\w\s])\s*', r'\1', re.sub(r'\s+', ' ', x)).strip()

def name_at(h):
	"(start, end) of the name before the parameters in the normalized head h without its template line, or None"
	d = 0
	for i, ch in enumerate(h):
		if ch == '<': d += 1
		elif ch == '>' and h[i - 1] != '-': d -= 1
		elif ch == '(' and d <= 0:
			m = re.search(r'operator[^\w\s(]+$|~?\w+$', h[:i])
			return (m.start(), i) if m else None
	return None

class Function:
	__slots__ = ('head', 'body', 'plain', 'name', 'cls', 'kind', 'par', 'static', 'words', 'scope', 'order')

def parse(path):
	"the events of one header: ('p', line), ('open', line), ('close',), ('t', text), ('f', Function)"
	s = open(path, errors='replace').read()
	t = []
	for m in TOKEN.finditer(s):
		k = 's' if m['s'] else m.lastgroup
		t.append((' ' if k == 'c' else k, ' ' if k == 'c' else m[0]))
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
		if x: ev.append(('t', x))
	n, k, start = len(t), 0, 0
	while k < n:
		kind, x = t[k]
		if kind == 'p':
			text(start, k)
			ev.append(('p', re.sub(r'\s*(//[^"\n]*|/\*.*?\*/)\s*$', '', x.strip(), flags=re.S))); k += 1; start = k; continue
		if kind == 'x' and x == ';': text(start, k + 1); k += 1; start = k; continue
		if kind == 'x' and x == '}':
			text(start, k); ev.append(('close',)); scope.pop() if scope else None; k += 1; start = k; continue
		if kind == 'x':
			h = ''.join(y for _, y in t[start:k]); hs = norm(h)
			m = re.search(r'(?:^|\W)(namespace(?: [\w:]+)?|extern"C")$', hs)
			if m:
				o = m[1].replace('extern"C"', 'extern "C"'); before = raw(start, k); ev.append(('open', o, before)); scope.append(o); k += 1; start = k; continue
			e = close(k)
			if hs.count('(') > hs.count(')'): k = e; continue
			fun = ')' in hs and not re.search(r'(^|\W)(struct|class|enum|union)\W[^()]*$', hs) and not hs.endswith('=')
			if fun and re.search(r'\)(noexcept|const|override|->[^:]+)*:(?!:).*[\w>]$', hs): k = e; continue
			if fun:
				f = make(hs, raw(start, k), raw(k, e), list(scope)) if hs.startswith('template<') else None
				if f: ev.append(('f', f))
				else: text(start, e)
				k = e; start = k; continue
			k = e; continue
		k += 1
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
	f.static = bool(re.search(r'\bstatic\b', before)); f.words = frozenset(re.findall(r'[A-Za-z_]\w+', head + ' ' + body)); f.scope = scope; f.order = 0
	return f

def without_defaults(h):
	"the head without default arguments, attributes, `static` and its template line"
	p, d = None, 0
	for i, ch in enumerate(h):
		if ch == '<': d += 1
		elif ch == '>' and h[i - 1] != '-': d -= 1
		elif ch == '(' and d <= 0: p = i; break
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
	d = 0
	for i, ch in enumerate(h):
		if ch == '<': d += 1
		elif ch == '>' and h[i - 1] != '-': d -= 1
		elif ch == '(' and d <= 0: break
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
	"the functions the files of inner instances name, each with its kinds"
	r = {}
	for q in paths:
		if q and os.path.exists(q):
			for l in open(q):
				if l.strip() and not l.startswith('#'): n, k = l.split(); r.setdefault(n, set()).add(k)
	return r

LISTED = re.compile(r'\b(\w+)<idni::tau_lang::node<([^<>]*)>>(?:::(~?\w+|operator[^\w\s(]+))?\(')
LISTED_KINDS = {'idni::tau_lang::Bool': 'Bool', 'cvc5::Term,idni::tau_lang::sbf_ba': 'bv_sbf', 'cvc5::Term,idni::tau_lang::Bool': 'bv_Bool',
	'idni::tau_lang::sbf_ba,idni::tau_lang::Bool': 'sbf_Bool'}

def listed_inner(line):
	"(name, kind) of the function a line of pack_instances.def lists for a pack of KINDS, or None"
	m = LISTED.search(line) if line.startswith('TAU_PACK_INST') else None
	k = LISTED_KINDS.get(m[2].replace(' ', '')) if m else None
	return (m[1] + ('::' + m[3] if m[3] else ''), k) if k else None

def parameters(h, name):
	"how many parameters the function `name` has in the head or list line h"
	h = norm(h); m = re.search(r'\b' + re.escape(name) + r'\b', h); d, at = 0, None
	while m:   # the name's own parameter list: after its template arguments, if any
		at = m.end(); d = 0
		if h[at:at + 1] == '<':
			for z in range(at, len(h)):
				d += (h[z] == '<') - (h[z] == '>' and h[z - 1] != '-')
				if d == 0: at = z + 1; break
		if h[at:at + 1] == '(': break
		m = re.compile(r'\b' + re.escape(name) + r'\b').search(h, m.end())
	if not m: return None
	n, d = 1, 0
	for z in range(at, len(h)):
		d += (h[z] in '(<[{') - (h[z] in ')]}' or h[z] == '>' and h[z - 1] != '-')
		if h[z] == ',' and d == 1: n += 1
		if d == 0: return 0 if h[at + 1:z] in ('', 'void') else n

def add_inner(path, found):
	"writes found into the file path, whose comment lines stay"
	old = open(path).read().split('\n') if os.path.exists(path) else []
	have = {tuple(l.split()) for l in old if l.strip() and not l.startswith('#')}
	write(path, '\n'.join([l for l in old if l.startswith('#')] + [f'{n} {k}' for n, k in sorted(have | found)]) + '\n')

def say_lacking(a, needed):
	"one line when the lists of the sources lack functions that this build had to find and needs"
	inner = {(n, k) for n, x in read_inner(a.inner).items() for k in x} | set(map(listed_inner, open(a.src + '/pack_instances.def')))
	lacks = {(n, k) for n, x in read_inner(a.out + '/inner_found.txt').items() for k in x} & needed - inner; f = a.out + '/inner_lacks.txt'
	if not lacks: return
	write(f, ''); add_inner(f, lacks)
	print(f'split-headers: src/{os.path.basename(a.inner)} lacks {len(lacks)} functions, so every fresh build compiles the whole engine once more for them; '
		f'to add them: python3 scripts/split-headers.py --add {os.path.relpath(f, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))}', flush=True)

def listed(h):
	"the function an instance line `result name<arguments>(parameters)` names, or '' for a class"
	h = norm(h)
	if re.match(r'(struct|class) ', h): return ''
	d, at = 0, len(h)
	for i, ch in enumerate(h):
		d += (ch == '<') - (ch == '>' and h[i - 1] != '-')
		if ch == '(' and d == 0: at = i; break
	q = h[:at]; e = 0
	if q.endswith('>'):
		for z in range(len(q) - 1, -1, -1):
			e += (q[z] == '>') - (q[z] == '<')
			if e == 0: q = q[:z]; break
	m = re.search(r'\w+$', q)
	return m[0] if m else ''

OWN_PACK = re.compile(r'^\s*#\s*define\s+bas_pack\s+(?!TAU_PACK_FULL_BAS\b)|"fixture_packs\.h"|\b(?!tau_ba\b|repl_evaluator\b)\w+\s*<\s*TAU_PACK_BASE_BAS\s*>', re.M)   # test_helpers.h makes node<bas_pack> of it
OWN_NODE = re.compile(r'\bnode<\s*(?!bas_pack\b|PackBAs\b|BAs\b)[\w:]')

def own_pack_tests(src, tests):
	"the suites that instantiate the engine for a pack of their own: they include the headers of src as they are"
	text = {}
	for r in (src, *tests):
		for d, _, l in os.walk(r):
			if r == src and '/tests' not in d: continue
			for x in l:
				if x.endswith(('.h', '.cpp')): text[x] = open(os.path.join(d, x), errors='replace').read()
	def own(x, seen):
		if x in seen or x not in text: return False
		seen.add(x)
		code = re.sub(r'//[^\n]*', '', text[x])
		if OWN_PACK.search(code) or OWN_NODE.search(code): return True
		return any(own(os.path.basename(i), seen) for i in re.findall(r'#include "([^"]+)"', text[x]))
	return sorted(x[:-4] for x in text if x.startswith('test_') and x.endswith('.cpp') and own(x, set()))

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

def finish(a, src, out, found, made, shared, includable, moved, files, headers, context, insts, kind):
	"""compiles the functions of found over whole headers, one object for each kind, into the archive; the units of the
	next build hold them. What they call in turn comes with them, since no body is missing there, and is noted too."""
	whole = out + '/whole'; headers(whole + '/src', True)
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
	print(f'split-headers: {len(found)} functions for inner packs have no unit yet; compiling them now', flush=True)
	add_inner(a.out + '/inner_found.txt', found); units = []   # noted first: a build that is interrupted here has them in their units the next time
	for k in sorted({k for _, k in found}):
		names = {n: {k} for n, x in found if x == k}; at = {}
		for p, i in moved:
			if kind(files[p][i][1]) in names: at.setdefault(p, set()).add(i)
		o = ['// Written by scripts/split-headers.py: instances for the inner pack ' + k + ' that no unit holds yet', '#include "pack_pch.h"']
		o += [f'#include "{q}"' for q in dict.fromkeys(includable(p) for p in files if p in at and p not in shared)]
		for p in files:
			if p in at: o += context(p, at[p], insts(names))
		units.append(f'{whole}/split_found_{k}'); write(units[-1] + '.cpp', '\n'.join(o) + '\n')
	# the build does not count these compiles among its jobs, and each takes up to 4 GB: as many at once as the free memory holds
	with multiprocessing.pool.ThreadPool(max(1, min(len(units), os.cpu_count() or 1, free_memory() // (4 << 30)))) as pool:
		exits = pool.map(lambda u: subprocess.run([*r, '-c', u + '.cpp', '-o', u + '.o'], cwd=c['directory']).returncode, units)
	for u, e in zip(units, exits):
		if e: sys.exit(f'split-headers: {u}.cpp does not compile (exit {e}); without a message above it was ended, as for lack of memory: start the build again')
	objects = [u + '.o' for u in units]
	subprocess.run([a.ar, 'rs', a.finish, *objects], check=True, stderr=subprocess.DEVNULL)
	names = {kind(files[p][i][1]) for p, i in moved}
	called = {x for x in inner_functions(objects, a.nm)[1] - made if x[0] in names}; add_inner(a.out + '/inner_found.txt', called)
	used, made = inner_functions([a.finish], a.nm); left = used - made
	if left: sys.exit('split-headers: still not defined: ' + ', '.join(f'{n} {k}' for n, k in sorted(left)[:20]))
	say_lacking(a, used | found | called)

def main():
	if sys.argv[1:2] == ['--add']:   # FILE...: their functions into the list of the sources
		if gone := [q for q in sys.argv[2:] if not os.path.exists(q)]: sys.exit('split-headers: no such file: ' + ', '.join(gone))
		return add_inner(os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/src/pack_inner_instances.txt',
			{(n, k) for n, x in read_inner(*sys.argv[2:]).items() for k in x})
	ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
	ap.add_argument('--src', required=True); ap.add_argument('--out', required=True); ap.add_argument('--tests', nargs='*', default=[])
	ap.add_argument('--inner', required=True); ap.add_argument('--pack', required=True, help='the algebras of the pack inside tau_ba, as C++ text')
	ap.add_argument('--pack-header', help='the generated tau_pack.h, which names the headers of the algebras')
	ap.add_argument('--units', type=int, default=40); ap.add_argument('--rest', type=int, default=8)
	ap.add_argument('--finish', help='an archive of the units: adds the instances it refers to and does not hold'); ap.add_argument('--nm', default='nm'); ap.add_argument('--ar', default='ar'); ap.add_argument('--commands', help='compile_commands.json, for --finish')
	ap.add_argument('--core', default='', help='the headers tau.h consists of, with commas, for --finish')
	a = ap.parse_args(); t0 = time.time(); found = set()
	if a.finish:
		used, made = inner_functions([a.finish], a.nm); found = used - made
		if not found: return say_lacking(a, used)
	src, out = os.path.abspath(a.src), os.path.abspath(a.out)
	def walk(r, ends): return sorted(os.path.join(d, x) for d, _, l in os.walk(r) for x in l if x.endswith(ends))
	# doctest.h is put there by the configure step of the suites
	heads = [p for p in walk(src, '.h') if '/tests/' not in p and p != src + '/doctest.h']; other = walk(src, '.cpp') + [p for t in a.tests for p in walk(t, ('.cpp', '.h'))]
	todo = [(p, out + '/cache') for p in heads]
	with multiprocessing.Pool(min(8, os.cpu_count() or 1)) as pool: got = pool.map(load, todo, chunksize=2) if len(todo) > 40 and not os.path.exists(out + '/cache') else None
	got = got or [load(x) for x in todo]
	files = {os.path.relpath(p, src): g[0] for p, g in zip(heads, got)}; read = sum(g[1] for g in got)
	order, shared, includable = include_order(files, a.pack_header); files = {p: files[p] for p in order}
	inner = read_inner(a.inner, a.out + '/inner_found.txt')
	for n, k in filter(None, map(listed_inner, open(src + '/pack_instances.def'))): inner.setdefault(n, set()).add(k)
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
	for p, sc in outer.items():
		for e in files[p]:
			if e[0] == 'f': e[1].scope = sc + list(e[1].scope)
	# what is compiled in a unit of its own
	F = [(p, f) for p, ev in files.items() for f in (e[1] for e in ev if e[0] == 'f')]
	seen = {}
	for p, f in F: seen.setdefault((tuple(f.scope), f.cls, re.sub(r'\bstatic ', '', f.plain)), set()).add(p)
	def moved(p, f, limit=LIMIT):
		if f.cls in HOT or len(re.sub(r'\s+', '', f.body)) < limit: return False
		if len(seen[(tuple(f.scope), f.cls, re.sub(r'\bstatic ', '', f.plain))]) > 1: return False
		return f.kind == 'node' or f.cls == 'tau_ba' or 'tau_ba<' + f.par + '...>' in f.plain or any('tau_ba_detail' in s for s in f.scope)
	mv = {id(f) for p, f in F if moved(p, f)}
	listed_names = {listed(m[1]) for m in re.finditer(r'^TAU_PACK_INST[A-Z_]*\(\d+, \d+, (.*)\)\s*(?://.*)?$', open(src + '/pack_instances.def').read(), re.M)}
	# helpers that no shared text names: words are counted by the items that hold them, and a private helper takes its own with it
	word = re.compile(r'[A-Za-z_]\w+'); count = {}; own = {}; items = {}
	def item(ws, name=None, ref=None):
		for w in ws: count[w] = count.get(w, 0) + 1
		if name: own.setdefault(name, []).append(ws); items.setdefault(name, []).append(ref)
	for q in other: item(set(word.findall(open(q, errors='replace').read())))
	for p, ev in files.items():
		for i, e in enumerate(ev):
			if e[0] == 't':
				n = declaration(e[1]); item(set(word.findall(e[1])), n, (p, i))
			elif e[0] == 'p': item(set(word.findall(e[1])))
			elif e[0] == 'f':
				f = e[1]; ws = set(word.findall(f.head)) if id(f) in mv else f.words
				if f.cls: item(set() if id(f) in mv else ws)
				else: item(ws, f.name, (p, i))
	private = set(); again = True
	while again:
		again = False
		for n in own:
			if n in private or not n.isidentifier() or n in ADL or count.get(n, 0) > sum(n in ws for ws in own[n]): continue
			if not any(files[p][i][0] == 'f' for p, i in items[n]): continue
			private.add(n); again = True
			for ws in own[n]:
				for w in ws: count[w] -= 1
	# a listed helper is declared extern to who reads the headers of src: a unit has to hold it as a function of its own,
	# however short it is, and not only the callers it is inlined into
	mv |= {id(f) for p, f in F if not f.cls and f.name in private and f.name in listed_names and moved(p, f, 0)}
	free = {n for p, f in F if id(f) in mv and not f.cls for n in [f.name]}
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
					n = declaration(e[1])
					if whole or n not in private: o.append(unstatic(e[1], n) if n else e[1])
				else:
					f = e[1]
					if not whole and not f.cls and f.name in private: continue
					if whole or id(f) not in mv: o.append(unstatic(f.head, f.name if id(f) in mv else None) + ' ' + f.body)
					elif not f.cls: o.append(unstatic(f.head, f.name) + ';')
			x = '\n'.join(o) + '\n'
			if p == 'undefs.h': x = '#ifndef TAU_SPLIT_UNIT\n' + x + '#endif\n'   # a unit's bodies still use these macros
			if p == 'pack_pch.h': x = '#define TAU_SPLIT_UNIT\n' + x
			n_wrote += write(f'{to}/{p}', x)
		return n_wrote
	def context(p, chosen, emit):
		"the preprocessor lines and namespaces of header p around emit(i, event) of the chosen events"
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
			elif i in chosen: o += emit(i, e)
		return [x + ' {' for x in outer.get(p, ())] + o + ['}'] * len(outer.get(p, ()))
	where = {id(e[1]): (p, i) for p, ev in files.items() for i, e in enumerate(ev) if e[0] == 'f'}
	kind = lambda f: (f.cls + '::' if f.cls else '') + (f.name + '()' if f.name == 'operator' else f.name)   # as inner_function writes it
	def insts(kinds):
		"the explicit instantiations of a moved function for the inner kinds, and for the pack itself where it is asked for"
		def put(i, e):
			f = e[1]; own_kinds = beside_kinds.get(id(f)) if kinds is inner else None
			ks = [instance(f, KINDS[k]) for k in sorted(kinds.get(kind(f), ()) if own_kinds is None else own_kinds - {''})] if f.kind == 'node' else []
			if kinds is not inner or own_kinds is not None and '' not in own_kinds: return ks
			return [instance(f, a.pack if f.kind == 'pack' else NODE)] + ks
		return put
	beside_kinds = {}   # filled below, before the units are written
	if a.finish: return finish(a, src, out, found, made, shared, includable, [(p, i) for p, i in where.values() if id(files[p][i][1]) in mv], files, headers, context, insts, kind)
	wrote = headers(out + '/src', False)
	if not os.path.exists(out + '/inner_found.txt'): write(out + '/inner_found.txt', '# Written by scripts/split-headers.py --finish\n')
	for q in walk(src, '.cpp'):   # a source finds the headers beside it first, so it is copied beside the written ones
		if '/tests/' not in q: wrote += write(f'{out}/src/{os.path.relpath(q, src)}', f'#line 1 "{q}"\n' + open(q, errors='replace').read())
	# instances of the list that are not moved: classes, and templates with other parameters
	gone = {f.name for p, f in F if id(f) in mv} | private; rest = []; keep = []
	for l in open(src + '/pack_instances.def').read().split('\n'):
		m = re.match(r'TAU_PACK_INST([A-Z_]*)\((\d+), (\d+), (.*)\)\s*(//.*)?$', l)
		if not m: keep.append(l); continue
		if listed(m[4]) in gone: continue
		rest.append((m[2], int(m[3]))); keep.append(l)
	wrote += write(f'{out}/src/pack_instances.def', '\n'.join(keep))
	keep = []
	for l in open(src + '/test_pack_instances.def').read().split('\n'):
		m = re.match(r'TAU_TEST_PACK_\w+\(\d+, (.*)\)\s*(//.*)?$', l)
		if not m or listed(m[1]) not in gone: keep.append(l)
	wrote += write(f'{out}/src/test_pack_instances.def', '\n'.join(keep))
	wrote += write(f'{out}/tests.cmake', '# Written by scripts/split-headers.py\nset(TAU_SPLIT_OWN_PACK_TESTS ' + ' '.join(own_pack_tests(src, a.tests)) + ')\n')
	# a listed name can have a version that stays in the headers. Its line is gone with that of the other, so a unit
	# instantiates it too: for the packs of the lines that name as many parameters
	lines = {}
	for m in re.finditer(r'^(TAU_PACK_INST[A-Z_]*\(\d+, \d+, (.*)\))\s*(?://.*)?$', open(src + '/pack_instances.def').read(), re.M):
		n = listed(m[2])
		if n: lines.setdefault(n, set()).add(((listed_inner(m[1]) or ('', ''))[1], parameters(m[2], n)))
	beside = {}; before = None
	for p, f in F:
		if id(f) in mv: before = (p, f)
		elif f.name in lines and f.name in gone and f.cls not in HOT and (f.cls or f.name not in private) and (f.kind == 'node' or f.cls == 'tau_ba' or 'tau_ba<' + f.par + '...>' in f.plain):
			ks = {k for k, n in lines[f.name] if n == parameters(f.plain, f.name)}
			if ks: beside.setdefault(id(before[1]) if before else None, []).append((p, f)); beside_kinds[id(f)] = ks
	# units: who was in a unit stays there; a new function joins the one before it
	q = out + '/plan.json'; old = json.load(open(q)) if os.path.exists(q) else {}; old = old if old.get('n') == [a.units, a.rest] else {}
	key = lambda p, f: f'{p}|{f.cls}|{f.plain[:300]}'; plan, last = {}, 0; M = [(p, f) for p, f in F if id(f) in mv]
	def weight(f): return len(f.body) * (1 + len(inner.get(kind(f), ())))
	if old:
		for p, f in M: last = plan[key(p, f)] = old['plan'].get(key(p, f), last)
	else:
		T, s = sum(weight(f) for p, f in M), 0
		for p, f in M: plan[key(p, f)] = min(a.units - 1, (2 * s + weight(f)) * a.units // (2 * T)); s += weight(f)
	decls = {}; small = {}
	for n in private:
		for p, i in items[n]:
			e = files[p][i]
			if e[0] == 't': decls.setdefault(n, []).append((p, i, unstatic(e[1], n)))
			elif id(e[1]) in mv: decls.setdefault(n, []).append((p, i, unstatic(e[1].head, n) + ';'))
			else: small.setdefault(n, []).append((p, i))
	for u in range(a.units):
		mine = [(p, f) for p, f in M if plan[key(p, f)] == u]; ws = set().union(*(f.words for p, f in mine)) if mine else set(); need, new = set(), {w for w in ws if w in private}
		while new:
			n = new.pop(); need.add(n)
			for p, i in small.get(n, ()): new |= {w for w in files[p][i][1].words if w in private and w not in need}
			for p, i, x in decls.get(n, ()): new |= {w for w in word.findall(x) if w in private and w not in need}
		o = ['// Written by scripts/split-headers.py: bodies of ' + ', '.join(sorted({p for p, f in mine})) + '.', '#include "pack_pch.h"']
		first, here, sm, at = {}, {}, {}, {}   # by header: declarations for all, declarations of a name several headers define, helpers, bodies
		for n in need:
			d = here if len({p for p, i in items[n] if files[p][i][0] == 'f'}) > 1 else first
			for p, i, x in decls.get(n, ()): d.setdefault(p, {})[i] = [x]
			for p, i in small.get(n, ()): d.setdefault(p, {})[i] = [unstatic(files[p][i][1].head, n) + ';']; sm.setdefault(p, set()).add(i)
		for p, f in mine: at.setdefault(p, set()).add(where[id(f)][1])
		o += [f'#include "{q}"' for q in dict.fromkeys(includable(p) for p in files if p not in shared and (p in first or p in here or p in at))]
		for p in files:
			if p in first: o += context(p, first[p], lambda i, e: first[p][i])
		for p in files:
			if p in here: o += context(p, here[p], lambda i, e: here[p][i])
			if p in sm: o += context(p, sm[p], lambda i, e: [without_static_defaults(e[1].head) + ' ' + e[1].body])
			if p in at: o.append(f'// {p}'); o += context(p, at[p], lambda i, e: [re.sub(r'\bstatic\s+', '', template_line(e[1].head)[0] + without_defaults(template_line(e[1].head)[1]), count=1) + ' ' + e[1].body])
		for p, f in [b for _, g in mine for b in beside.get(id(g), ())] + (beside.get(None, []) if u == 0 else []): at.setdefault(p, set()).add(where[id(f)][1])
		for p in files:
			if p in at: o += context(p, at[p], insts(inner))
		wrote += write(f'{out}/units/split_{u:02d}.cpp', '\n'.join(o) + '\n')
	ro = old.get('rest', {}); T, s = sum(w for _, w in rest) or 1, 0; rp, last = {}, 0
	for i, w in rest: last = rp[i] = ro.get(i, last) if ro else min(a.rest - 1, (2 * s + w) * a.rest // (2 * T)); s += w
	for u in range(a.rest):
		wrote += write(f'{out}/units/split_rest_{u}.cpp', ''.join(f'#define TAU_PACK_IS_{i} ~, 1\n' for i, _ in rest if rp[i] == u) + '#include "instantiate_pack_shard.h"\n')
	write(q, json.dumps({'n': [a.units, a.rest], 'plan': plan, 'rest': rp}))
	for d in ('src', 'units'):   # what no header or source of src stands behind any more
		for g, _, l in os.walk(f'{out}/{d}'):
			for x in l:
				if os.path.join(g, x) not in WRITTEN: os.remove(os.path.join(g, x))
	print(f'split-headers: {len(files)} headers, {read} read; {len(M)} functions in {a.units} units, {len(private)} private helpers, {len(rest)} other instances; {wrote} files written, {time.time() - t0:.1f} s')

def without_static_defaults(h):
	t, r = template_line(h); return t + without_defaults(r)

if __name__ == '__main__': main()
