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

The functions are instantiated for the configured pack. For the packs inside it
(KINDS) the build needs only some of them: --inner names the file that holds
these, one `name kind` a line, written by --missing from the undefined symbols
of a build.
"""
import argparse, hashlib, json, multiprocessing, os, pickle, re, sys, time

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
	return 'template ' + (put(h) if f.cls else put(h[:i].rstrip()) + f'<{arg}>' + put(h[i:])) + ';'

def write(path, text):
	if os.path.exists(path):
		with open(path) as q:
			if q.read() == text: return 0
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with open(path + '.new', 'w') as q: q.write(text)
	os.replace(path + '.new', path); return 1

def load(a):
	path, cache = a; st = os.stat(path); key = hashlib.sha1(f'{path} {st.st_mtime_ns} {st.st_size}'.encode()).hexdigest(); q = f'{cache}/{key}'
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

SYMBOLS = {'Bool': 'idni::tau_lang::node<idni::tau_lang::Bool>',
	'bv_sbf': 'idni::tau_lang::node<cvc5::Term, idni::tau_lang::sbf_ba>',
	'bv_Bool': 'idni::tau_lang::node<cvc5::Term, idni::tau_lang::Bool>',
	'sbf_Bool': 'idni::tau_lang::node<idni::tau_lang::sbf_ba, idni::tau_lang::Bool>'}

def missing(objects, inner, nm):
	"adds the functions for the packs of KINDS that objects need and none of them defines to the file inner"
	import subprocess
	def names(*f):
		r = subprocess.run([nm, '-C', '-j', *f, *objects], capture_output=True, text=True).stdout
		return {l.strip().replace('> >', '>>').replace('> >', '>>') for l in r.split('\n') if 'idni::' in l}
	left = names('--undefined-only') - names('--defined-only'); add, other = set(), set()
	for l in left:
		for k, t in SYMBOLS.items():
			q = re.escape(t); m = re.search(rf'(\w+)<{q}>::(~?\w+|operator\W+)\(', l) or re.search(rf'(\w+)<{q}>\(', l)
			if m: add.add(('::'.join(m.groups()), k)); break
		else: other.add(l)
	head = [l for l in open(inner).read().split('\n') if l.startswith('#')] if os.path.exists(inner) else []
	have = {tuple(l.split()) for l in open(inner) if l.strip() and not l.startswith('#')} if os.path.exists(inner) else set()
	write(inner, '\n'.join(head + [f'{n} {k}' for n, k in sorted(have | add)]) + '\n')
	print(f'{len(left)} undefined symbols of the engine: {len(add - have)} functions added to {os.path.basename(inner)}, {len(add & have)} there already, {len(other)} of another kind')
	for l in sorted(other)[:40]: print('  ', l[:260])
	for n, k in sorted(add & have)[:20]: print('   in the file, but not defined:', n, k)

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

OWN_HELPERS = ('test_Bool_helpers.h', 'test_bool_only_helpers.h', 'test_sbf_only_helpers.h', 'fixture_packs.h')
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
		if x in seen or x not in text: return x in OWN_HELPERS
		seen.add(x)
		if x in OWN_HELPERS or OWN_NODE.search(re.sub(r'//[^\n]*', '', text[x])): return True
		return any(own(os.path.basename(i), seen) for i in re.findall(r'#include "([^"]+)"', text[x]))
	return sorted(x[:-4] for x in text if x.startswith('test_') and x.endswith('.cpp') and own(x, set()))

def main():
	if '--missing' in sys.argv[1:2]:   # --missing INNER NM OBJECT...
		return missing(sys.argv[4:], sys.argv[2], sys.argv[3])
	ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
	ap.add_argument('--src', required=True); ap.add_argument('--out', required=True); ap.add_argument('--tests', nargs='*', default=[])
	ap.add_argument('--inner', required=True); ap.add_argument('--pack', required=True, help='the algebras of the pack inside tau_ba, as C++ text')
	ap.add_argument('--units', type=int, default=40); ap.add_argument('--rest', type=int, default=8); a = ap.parse_args(); t0 = time.time()
	src, out = os.path.abspath(a.src), os.path.abspath(a.out)
	def walk(r, ends): return sorted(os.path.join(d, x) for d, _, l in os.walk(r) for x in l if x.endswith(ends))
	heads = [p for p in walk(src, '.h') if '/tests/' not in p]; other = walk(src, '.cpp') + [p for t in a.tests for p in walk(t, ('.cpp', '.h'))]
	todo = [(p, out + '/cache') for p in heads]
	with multiprocessing.Pool(min(8, os.cpu_count() or 1)) as pool: got = pool.map(load, todo, chunksize=2) if len(todo) > 40 and not os.path.exists(out + '/cache') else None
	got = got or [load(x) for x in todo]
	files = {os.path.relpath(p, src): g[0] for p, g in zip(heads, got)}; read = sum(g[1] for g in got)
	inner = {}
	if os.path.exists(a.inner):
		for l in open(a.inner):
			if l.strip() and not l.startswith('#'): n, k = l.split(); inner.setdefault(n, set()).add(k)
	# what is compiled in a unit of its own
	F = [(p, f) for p, ev in files.items() for f in (e[1] for e in ev if e[0] == 'f')]
	seen = {}
	for p, f in F: seen.setdefault((tuple(f.scope), f.cls, re.sub(r'\bstatic ', '', f.plain)), set()).add(p)
	def moved(p, f):
		if f.cls in HOT or len(re.sub(r'\s+', '', f.body)) < LIMIT: return False
		if len(seen[(tuple(f.scope), f.cls, re.sub(r'\bstatic ', '', f.plain))]) > 1: return False
		return f.kind == 'node' or f.cls == 'tau_ba' or 'tau_ba<' + f.par + '...>' in f.plain or any('tau_ba_detail' in s for s in f.scope)
	mv = {id(f) for p, f in F if moved(p, f)}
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
	free = {n for p, f in F if id(f) in mv and not f.cls for n in [f.name]}
	def unstatic(x, n): return re.sub(r'\bstatic\s+', '', x, count=1) if n in free else x
	# the shared headers
	wrote = 0
	for p, ev in files.items():
		o = []
		for e in ev:
			if e[0] == 'p': o.append(re.sub(r'"((?:\.\./)+[^"]*)"', lambda m: m[0] if os.path.normpath(os.path.join(os.path.dirname(p), m[1]))[:2] != '..' else '"' + os.path.normpath(os.path.join(src, os.path.dirname(p), m[1])) + '"', e[1]))
			elif e[0] == 'open': o.append(e[2] + ' {')
			elif e[0] == 'close': o.append('}')
			elif e[0] == 't':
				n = declaration(e[1])
				if n not in private: o.append(unstatic(e[1], n) if n else e[1])
			else:
				f = e[1]
				if not f.cls and f.name in private: continue
				if id(f) not in mv: o.append(unstatic(f.head, None) + ' ' + f.body)
				elif not f.cls: o.append(unstatic(f.head, f.name) + ';')
		x = '\n'.join(o) + '\n'
		if p == 'undefs.h': x = '#ifndef TAU_SPLIT_UNIT\n' + x + '#endif\n'   # a unit's bodies still use these macros
		if p == 'pack_pch.h': x = '#define TAU_SPLIT_UNIT\n' + x
		wrote += write(f'{out}/src/{p}', x)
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
	# units: who was in a unit stays there; a new function joins the one before it
	q = out + '/plan.json'; old = json.load(open(q)) if os.path.exists(q) else {}; old = old if old.get('n') == [a.units, a.rest] else {}
	key = lambda p, f: f'{p}|{f.cls}|{f.plain[:300]}'; plan, last = {}, 0; M = [(p, f) for p, f in F if id(f) in mv]
	def weight(f): return len(f.body) * (1 + len(inner.get((f.cls + '::' if f.cls else '') + f.name, ())))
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
	def context(p, chosen, emit):
		"the preprocessor lines and namespaces of header p around emit(i, event) of the chosen events"
		ev = files[p]; pp = [i for i, e in enumerate(ev) if e[0] == 'p']; guard = set()
		if len(pp) > 2 and ev[pp[0]][1].startswith('#ifndef') and ev[pp[1]][1].split()[:2] == ['#define', ev[pp[0]][1].split()[1]]: guard = {pp[0], pp[1], pp[-1]}
		o = []
		for i, e in enumerate(ev):
			if e[0] == 'p' and i not in guard and not re.match(r'#\s*(include|pragma)', e[1]): o.append(e[1])
			elif e[0] == 'open': o.append(e[2] + ' {')
			elif e[0] == 'close':
				if o and o[-1].endswith(' {') and 'namespace' in o[-1] and '(' not in o[-1]: o.pop()
				else: o.append('}')
			elif i in chosen: o += emit(i, e)
		return o
	where = {id(e[1]): (p, i) for p, ev in files.items() for i, e in enumerate(ev) if e[0] == 'f'}
	kind = lambda f: (f.cls + '::' if f.cls else '') + f.name
	for u in range(a.units):
		mine = [(p, f) for p, f in M if plan[key(p, f)] == u]; ws = set().union(*(f.words for p, f in mine)) if mine else set(); need, new = set(), {w for w in ws if w in private}
		while new:
			n = new.pop(); need.add(n)
			for p, i in small.get(n, ()): new |= {w for w in files[p][i][1].words if w in private and w not in need}
			for p, i, x in decls.get(n, ()): new |= {w for w in word.findall(x) if w in private and w not in need}
		o = ['// Written by scripts/split-headers.py: bodies of ' + ', '.join(sorted({p for p, f in mine})) + '.', '#include "pack_pch.h"']
		byfile = {}
		for n in need:
			for p, i, x in decls.get(n, ()): byfile.setdefault(p, {})[i] = [x]
			for p, i in small.get(n, ()): byfile.setdefault(p, {})[i] = [unstatic(without_all(files[p][i][1].head), n) + ';']
		for p in files:
			if p in byfile: o += context(p, byfile[p], lambda i, e: byfile[p][i])
		sm = {}
		for n in need:
			for p, i in small.get(n, ()): sm.setdefault(p, set()).add(i)
		for p in files:
			if p in sm: o += context(p, sm[p], lambda i, e: [without_static_defaults(e[1].head) + ' ' + e[1].body])
		at = {}
		for p, f in mine: at.setdefault(p, set()).add(where[id(f)][1])
		for p in files:
			if p in at: o.append(f'// {p}'); o += context(p, at[p], lambda i, e: [re.sub(r'\bstatic\s+', '', template_line(e[1].head)[0] + without_defaults(template_line(e[1].head)[1]), count=1) + ' ' + e[1].body])
		def insts(i, e):
			f = e[1]
			if f.kind == 'pack': return [instance(f, a.pack)]
			return [instance(f, NODE)] + [instance(f, KINDS[k]) for k in sorted(inner.get(kind(f), ()))]
		for p in files:
			if p in at: o += context(p, at[p], insts)
		wrote += write(f'{out}/units/split_{u:02d}.cpp', '\n'.join(o) + '\n')
	ro = old.get('rest', {}); T, s = sum(w for _, w in rest) or 1, 0; rp, last = {}, 0
	for i, w in rest: last = rp[i] = ro.get(i, last) if ro else min(a.rest - 1, (2 * s + w) * a.rest // (2 * T)); s += w
	for u in range(a.rest):
		wrote += write(f'{out}/units/split_rest_{u}.cpp', ''.join(f'#define TAU_PACK_IS_{i} ~, 1\n' for i, _ in rest if rp[i] == u) + '#include "instantiate_pack_shard.h"\n')
	write(q, json.dumps({'n': [a.units, a.rest], 'plan': plan, 'rest': rp}))
	print(f'split-headers: {len(files)} headers, {read} read; {len(M)} functions in {a.units} units, {len(private)} private helpers, {len(rest)} other instances; {wrote} files written, {time.time() - t0:.1f} s')

def without_all(h):
	return without_defaults_keep(h)
def without_defaults_keep(h):
	t, r = template_line(h); return t + r
def without_static_defaults(h):
	t, r = template_line(h); return t + without_defaults(r)

if __name__ == '__main__': main()
