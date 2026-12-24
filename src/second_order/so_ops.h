// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_ops.h
 * @brief Operations on the IR of so_ir.h: substitution, the applications a
 * node holds, and the ZERO TEST.
 *
 * THE ZERO TEST. A term t over B is identically 0 iff every one of its
 * minterm coefficients is 0 (Boole's expansion t(x) = U_a t(a) x^a holds in
 * every Boolean algebra, and x^a is 1 at x = a). The coefficients are read
 * off a decision diagram whose decision points are the term's variables,
 * applications and opaque leaves, each taken as an independent element
 * (so a yes is a yes for every value of them, applications included), and
 * whose leaves are closed constants combined by the constants interface.
 * The answer is `nullopt` when a leaf constant cannot be decided, and the
 * method then never relies on the term being 0.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_OPS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_OPS_H__

#include <functional>

#include "so_ir.h"

namespace idni::tau_lang::second_order {

/// A simultaneous substitution of terms for element variables and for
/// whole application nodes. A variable that occurs inside an opaque leaf
/// cannot be substituted: `subst` then reports failure.
struct substitution {
	std::map<vid, tid> vars;
	std::map<tid, tid> apps;
	bool empty() const { return vars.empty() && apps.empty(); }
};

struct ops {
	explicit ops(ir& g) : g(g) {}
	ir& g;

	/// A decision diagram: decision points are the variables, applications and
	/// leaves of a term, in first-met order or as placed; leaves are closed
	/// constants. A function of the points in B is its leaves, so it is
	/// canonical in the points, and quantifying a variable that no other point
	/// holds is an operation on its two branches.
	struct dd {
		explicit dd(ir& g) : g(g) {}
		ir& g;
		struct dnode { int level; uint32_t lo, hi; cid c; };
		std::vector<dnode> nodes;
		std::map<std::tuple<int, uint32_t, uint32_t, cid>, uint32_t> uniq;
		std::map<tid, int> level_of;
		std::map<std::tuple<int, uint32_t, uint32_t>, uint32_t> apply_memo;
		std::map<tid, std::optional<uint32_t>> build_memo;
		size_t cap = 200000;

		uint32_t leaf(cid c) { return mk(-1, 0, 0, c); }
		uint32_t mk(int level, uint32_t lo, uint32_t hi, cid c) {
			if (level >= 0 && lo == hi) return lo;
			auto key = std::make_tuple(level, lo, hi, level < 0 ? c : 0);
			if (auto it = uniq.find(key); it != uniq.end()) return it->second;
			nodes.push_back({ level, lo, hi, level < 0 ? c : 0 });
			const uint32_t id = static_cast<uint32_t>(nodes.size() - 1);
			uniq.emplace(key, id);
			return id;
		}
		uint32_t point(tid p) {
			auto [it, fresh] = level_of.try_emplace(p, static_cast<int>(level_of.size()));
			return mk(it->second, leaf(g.C.zero()), leaf(g.C.one()), 0);
		}
		// op: 0 meet, 1 join, 2 ring sum, 3 complement (b unused)
		std::optional<uint32_t> apply(int op, uint32_t a, uint32_t b) {
			if (nodes.size() > cap) return std::nullopt;
			auto key = std::make_tuple(op, a, op == 3 ? 0u : b);
			if (auto it = apply_memo.find(key); it != apply_memo.end()) return it->second;
			const dnode x = nodes[a];
			const dnode y = op == 3 ? x : nodes[b];
			uint32_t r;
			if (x.level < 0 && (op == 3 || y.level < 0)) {
				cid c = op == 0 ? g.C.meet(x.c, y.c) : op == 1 ? g.C.join(x.c, y.c)
					: op == 2 ? g.C.ring_sum(x.c, y.c) : g.C.complement(x.c);
				r = leaf(c);
			} else {
				int lv;
				if (op == 3) lv = x.level;
				else if (x.level < 0) lv = y.level;
				else if (y.level < 0) lv = x.level;
				else lv = std::min(x.level, y.level);
				auto cofs = [&](const dnode& n, uint32_t id) {
					return n.level == lv ? std::make_pair(n.lo, n.hi) : std::make_pair(id, id);
				};
				auto [xl, xh] = cofs(x, a);
				auto [yl, yh] = op == 3 ? std::make_pair(0u, 0u) : cofs(y, b);
				auto l = apply(op, xl, yl);
				auto h = l ? apply(op, xh, yh) : std::nullopt;
				if (!l || !h) return std::nullopt;
				r = mk(lv, *l, *h, 0);
			}
			apply_memo.emplace(key, r);
			return r;
		}
		std::optional<uint32_t> build(tid t) {
			if (auto it = build_memo.find(t); it != build_memo.end()) return it->second;
			const tnode n = g.t(t);
			std::optional<uint32_t> r;
			switch (n.k) {
			case tk::zero: r = leaf(g.C.zero()); break;
			case tk::one: r = leaf(g.C.one()); break;
			case tk::cst: r = leaf(n.a); break;
			case tk::var: case tk::leaf: case tk::app: r = point(t); break;
			case tk::neg: {
				auto a = build(n.ch[0]);
				if (a) r = apply(3, *a, 0);
				break;
			}
			default: {
				auto a = build(n.ch[0]);
				auto b = a ? build(n.ch[1]) : std::nullopt;
				if (a && b) r = apply(n.k == tk::conj ? 0 : n.k == tk::disj ? 1 : 2, *a, *b);
			}
			}
			build_memo[t] = r;
			return r;
		}
		/// Puts the points @p ps in this order, before any other.
		void place(const std::vector<tid>& ps) {
			for (tid p : ps) level_of.try_emplace(p, static_cast<int>(level_of.size()));
		}
		/// The meet (@p op 0) or the join (1) of the two branches at @p p.
		std::optional<uint32_t> quantify(int op, uint32_t root, tid p) {
			auto it = level_of.find(p);
			if (it == level_of.end()) return root;
			const int lv = it->second;
			std::map<uint32_t, std::optional<uint32_t>> memo;
			std::function<std::optional<uint32_t>(uint32_t)> rec =
				[&](uint32_t x) -> std::optional<uint32_t>
			{
				const dnode n = nodes[x];
				if (n.level < 0 || n.level > lv) return x;
				if (auto m = memo.find(x); m != memo.end()) return m->second;
				std::optional<uint32_t> r;
				if (n.level == lv) r = apply(op, n.lo, n.hi);
				else {
					auto l = rec(n.lo);
					auto h = l ? rec(n.hi) : std::nullopt;
					if (h) r = mk(n.level, *l, *h, 0);
				}
				return memo[x] = r;
			};
			return rec(root);
		}
		/// The term of a diagram.
		tid term(uint32_t root) {
			std::vector<tid> at(level_of.size());
			for (auto [p, l] : level_of) at[static_cast<size_t>(l)] = p;
			std::map<uint32_t, tid> memo;
			std::function<tid(uint32_t)> rec = [&](uint32_t x) -> tid {
				if (auto m = memo.find(x); m != memo.end()) return m->second;
				const dnode n = nodes[x];
				tid r;
				if (n.level < 0) r = g.cst(n.c);
				else {
					const tid p = at[static_cast<size_t>(n.level)];
					const tid l = rec(n.lo), h = rec(n.hi);
					if (l == g.zero()) r = g.conj(p, h);
					else if (h == g.zero()) r = g.conj(g.neg(p), l);
					else if (l == g.one()) r = g.disj(g.neg(p), h);
					else if (h == g.one()) r = g.disj(p, l);
					else if (h == g.neg(l)) r = g.xr(p, l);
					else r = g.disj(g.conj(p, h), g.conj(g.neg(p), l));
				}
				return memo[x] = r;
			};
			return rec(root);
		}
		std::optional<bool> all_leaves_zero(uint32_t root) {
			std::set<uint32_t> seen;
			std::vector<uint32_t> st{ root };
			bool undecided = false;
			while (!st.empty()) {
				uint32_t x = st.back(); st.pop_back();
				if (!seen.insert(x).second) continue;
				const dnode& n = nodes[x];
				if (n.level < 0) {
					auto z = g.C.is_zero(n.c);
					if (!z) undecided = true;
					else if (!*z) return false;
				} else { st.push_back(n.lo); st.push_back(n.hi); }
			}
			if (undecided) return std::nullopt;
			return true;
		}
	};

	// --- substitution ----------------------------------------------------------

	/// t with the substitution applied, simultaneously: an application is
	/// looked up in `s.apps` as t holds it, and one that is not there has its
	/// arguments rewritten. `nullopt` when a substituted variable sits in a leaf.
	std::optional<tid> subst(tid t, const substitution& s) {
		std::map<tid, std::optional<tid>> memo;
		return subst_rec(t, s, memo);
	}
	/// φ with the substitution applied to every term. Binders are unique
	/// (so_ir.h), so nothing is captured; a binder of a substituted variable
	/// shadows it in its scope.
	std::optional<fid> subst(fid f, const substitution& s) {
		std::map<fid, std::optional<fid>> memo;
		std::map<tid, std::optional<tid>> tmemo;
		return subst_f(f, s, memo, tmemo);
	}
	tid subst_var(tid t, vid v, tid by) {
		substitution s; s.vars[v] = by;
		auto r = subst(t, s);
		return r ? *r : t;
	}

	// --- applications ------------------------------------------------------------

	/// The distinct applications in t, innermost first (an application
	/// inside an argument comes before the application holding it).
	void apps_t(tid t, std::vector<tid>& out, std::set<tid>& seen) {
		if (!seen.insert(t).second) return;
		const tnode n = g.t(t);
		for (tid c : n.ch) apps_t(c, out, seen);
		if (n.k == tk::app) out.push_back(t);
	}
	void apps_f(fid f, std::vector<tid>& out, std::set<tid>& tseen, std::set<fid>& fseen) {
		if (!fseen.insert(f).second) return;
		const fnode n = g.f(f);
		switch (n.k) {
		case fk::eq0: case fk::ne0: apps_t(n.a, out, tseen); break;
		case fk::conj: case fk::disj: case fk::ex: case fk::all:
			for (fid c : n.ch) apps_f(c, out, tseen, fseen);
			break;
		default: break;
		}
	}
	std::vector<tid> apps(fid f) {
		std::vector<tid> out; std::set<tid> ts; std::set<fid> fs;
		apps_f(f, out, ts, fs);
		return out;
	}
	std::vector<tid> apps_of(fid f, const std::set<vid>& F) {
		std::vector<tid> out;
		for (tid a : apps(f)) if (F.contains(g.t(a).a)) out.push_back(a);
		return out;
	}
	/// Does some leaf or opaque atom of φ hold one of the variables in V?
	bool hidden_in_leaf(fid f, const std::set<vid>& V) {
		std::set<fid> fs; std::set<tid> ts;
		return hidden_f(f, V, fs, ts);
	}
	bool hidden_in_leaf_t(tid t, const std::set<vid>& V) {
		std::set<tid> ts;
		return hidden_t(t, V, ts);
	}

	// --- the zero test -----------------------------------------------------------

	/// Does @p t hold a term that is not read?
	bool holds_leaf(tid t) {
		std::set<tid> seen;
		std::vector<tid> todo{ t };
		while (!todo.empty()) {
			const tid x = todo.back();
			todo.pop_back();
			if (!seen.insert(x).second) continue;
			const tnode& n = g.t(x);
			if (n.k == tk::leaf) return true;
			todo.insert(todo.end(), n.ch.begin(), n.ch.end());
		}
		return false;
	}

	/// x <= y as unsigned numbers, over B = 2^m whose constants are read bit by
	/// bit: wherever x has a 1 and y a 0, y has a 1 and x a 0 at a higher bit.
	/// The bits are taken out by constants, so this is a condition like any
	/// other, exact for every x and y. The order of the algebra, x & y' = 0, is
	/// a different one for m > 1.
	std::optional<fid> numeric_below(tid x, tid y) {
		const unsigned m = g.C.bits();
		if (!m) return std::nullopt;
		const tid more = g.conj(x, g.neg(y)), less = g.conj(y, g.neg(x));
		std::vector<fid> all;
		for (unsigned j = 0; j < m; ++j) {
			std::vector<bool> here(m), above(m);
			here[j] = true;
			for (unsigned i = j + 1; i < m; ++i) above[i] = true;
			const auto h = g.C.from_bits(here), a = g.C.from_bits(above);
			if (!h || !a) return std::nullopt;
			all.push_back(g.disj(g.eq0(g.conj(more, g.cst(*h))),
				g.ne0(g.conj(less, g.cst(*a)))));
		}
		return g.conj(all);
	}

	/// Is t identically 0, for every value of its variables, applications
	/// and leaves? `nullopt`: undecided (a constant the backend cannot judge,
	/// or past the size cap).
	std::optional<bool> is_zero(tid t) {
		if (t == g.zero()) return true;
		if (t == g.one()) return false;
		if (auto it = zero_memo.find(t); it != zero_memo.end()) return it->second;
		dd d(g);
		auto r = d.build(t);
		std::optional<bool> ans;
		if (r) ans = d.all_leaves_zero(*r);
		zero_memo[t] = ans;
		return ans;
	}
	/// t ≢ 0 for certain (a nonzero coefficient was found).
	bool surely_nonzero(tid t) { auto z = is_zero(t); return z && !*z; }
	bool surely_zero(tid t) { auto z = is_zero(t); return z && *z; }

	/// Are the two argument tuples LINKED, t^s ≢ 0? Undecided counts as
	/// linked, which every user of the answer reads as the safe side.
	bool linked(const std::vector<tid>& t, const std::vector<tid>& s) {
		return !surely_zero(g.exponent(t, s));
	}

	/// The monotonicity of t in the decision point p (a variable term, an
	/// application or a leaf): +1 monotone (t[p:=0] <= t[p:=1]), -1 antitone,
	/// 0 binate or undecided, 2 independent of p.
	int polarity(tid t, tid p) {
		substitution s0, s1;
		if (!point_subst(p, g.zero(), s0) || !point_subst(p, g.one(), s1)) return 0;
		auto a = subst(t, s0), b = subst(t, s1);
		if (!a || !b) return 0;
		if (*a == *b) return 2;
		const bool up = surely_zero(g.conj(*a, g.neg(*b)));
		const bool down = surely_zero(g.conj(*b, g.neg(*a)));
		if (up && down) return 2;
		if (up) return 1;
		if (down) return -1;
		return 0;
	}

	/// t with each application that is in no argument of another one as an
	/// element of its own, by the application. What one of them does to t is
	/// then read apart from what it does inside the argument of another one,
	/// where an operator can move it anywhere: in P' & g(P) the first P is an
	/// element, and g(P) is another one.
	struct opened { tid t; std::map<tid, tid> element; };
	std::optional<opened> open_applications(tid t, const std::vector<tid>& outer) {
		opened o{ t, {} };
		substitution s;
		for (tid a : outer) {
			const vid x = g.fresh("p", g.vars[g.t(a).a].sort);
			o.element[a] = s.apps[a] = g.var(x);
		}
		auto r = subst(t, s);
		if (!r) return std::nullopt;
		o.t = *r;
		return o;
	}

private:
	std::unordered_map<tid, std::optional<bool>> zero_memo;

	bool point_subst(tid p, tid by, substitution& s) {
		const tnode& n = g.t(p);
		if (n.k == tk::var) { s.vars[n.a] = by; return true; }
		if (n.k == tk::app) { s.apps[p] = by; return true; }
		return false;
	}

	std::optional<tid> subst_rec(tid t, const substitution& s,
		std::map<tid, std::optional<tid>>& memo)
	{
		if (auto it = memo.find(t); it != memo.end()) return it->second;
		const tnode n = g.t(t);
		std::optional<tid> r;
		switch (n.k) {
		case tk::zero: case tk::one: case tk::cst: r = t; break;
		case tk::var: {
			auto it = s.vars.find(n.a);
			r = it == s.vars.end() ? t : it->second;
			break;
		}
		case tk::leaf: {
			bool hit = false;
			for (vid v : g.leaf_fv[n.a]) if (s.vars.contains(v)) hit = true;
			if (!hit) r = t;
			break;
		}
		case tk::neg: {
			auto a = subst_rec(n.ch[0], s, memo);
			if (a) r = g.neg(*a);
			break;
		}
		case tk::conj: case tk::disj: case tk::xr: {
			auto a = subst_rec(n.ch[0], s, memo);
			auto b = a ? subst_rec(n.ch[1], s, memo) : std::nullopt;
			if (a && b) r = n.k == tk::conj ? g.conj(*a, *b)
				: n.k == tk::disj ? g.disj(*a, *b) : g.xr(*a, *b);
			break;
		}
		case tk::app: {
			if (auto it = s.apps.find(t); it != s.apps.end()) { r = it->second; break; }
			std::vector<tid> args;
			bool ok = true;
			for (tid c : n.ch) {
				auto a = subst_rec(c, s, memo);
				if (!a) { ok = false; break; }
				args.push_back(*a);
			}
			if (!ok) break;
			r = g.app(n.a, std::move(args));
			break;
		}
		}
		memo[t] = r;
		return r;
	}

	std::optional<fid> subst_f(fid f, const substitution& s,
		std::map<fid, std::optional<fid>>& memo,
		std::map<tid, std::optional<tid>>& tmemo)
	{
		if (auto it = memo.find(f); it != memo.end()) return it->second;
		const fnode n = g.f(f);
		std::optional<fid> r;
		switch (n.k) {
		case fk::t: case fk::f: r = f; break;
		case fk::eq0: case fk::ne0: {
			auto a = subst_rec(n.a, s, tmemo);
			if (a) r = n.k == fk::eq0 ? g.eq0(*a) : g.ne0(*a);
			break;
		}
		case fk::opaque: {
			bool hit = false;
			for (vid v : g.opaque_fv[n.a]) if (s.vars.contains(v)) hit = true;
			if (!hit) r = f;
			break;
		}
		case fk::conj: case fk::disj: {
			std::vector<fid> m;
			bool ok = true;
			for (fid c : n.ch) {
				auto a = subst_f(c, s, memo, tmemo);
				if (!a) { ok = false; break; }
				m.push_back(*a);
			}
			if (ok) r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::ex: case fk::all: {
			bool shadow = false;
			for (vid v : n.vars) if (s.vars.contains(v)) shadow = true;
			std::optional<fid> b;
			if (shadow) {
				substitution s2 = s;
				for (vid v : n.vars) s2.vars.erase(v);
				std::map<fid, std::optional<fid>> m2;
				std::map<tid, std::optional<tid>> t2;
				b = subst_f(n.ch[0], s2, m2, t2);
			} else b = subst_f(n.ch[0], s, memo, tmemo);
			if (b) r = n.k == fk::ex ? g.ex(n.vars, *b) : g.all(n.vars, *b);
			break;
		}
		}
		memo[f] = r;
		return r;
	}

	bool hidden_t(tid t, const std::set<vid>& V, std::set<tid>& seen) {
		if (!seen.insert(t).second) return false;
		const tnode& n = g.t(t);
		if (n.k == tk::leaf) {
			for (vid v : g.leaf_fv[n.a]) if (V.contains(v)) return true;
			return false;
		}
		for (tid c : n.ch) if (hidden_t(c, V, seen)) return true;
		return false;
	}
	bool hidden_f(fid f, const std::set<vid>& V, std::set<fid>& fs, std::set<tid>& ts) {
		if (!fs.insert(f).second) return false;
		const fnode n = g.f(f);
		switch (n.k) {
		case fk::eq0: case fk::ne0: return hidden_t(n.a, V, ts);
		case fk::opaque:
			for (vid v : g.opaque_fv[n.a]) if (V.contains(v)) return true;
			return false;
		case fk::conj: case fk::disj: case fk::ex: case fk::all:
			for (fid c : n.ch) if (hidden_f(c, V, fs, ts)) return true;
			return false;
		default: return false;
		}
	}
};

/// A formula with a variable of its own for every quantifier. Equal formulas are
/// one node, so one binder can stand below two others, and `ex x q(x, y)` needs an
/// x for each of the two y: a rule that takes `ex x` out of its place once per
/// node is right only after this step. Where all variables around it are the same
/// one x serves every occurrence, and it stays one node.
struct binders_apart {
	binders_apart(ir& g, ops& op) : g(g), op(op) {}
	ir& g;
	ops& op;
	/// The variables that have two binders, or are free as well, and keep their
	/// name: functions, and what a term that is not read holds.
	std::set<vid> shared{};
	/// A new variable and the one it stands for.
	std::vector<std::pair<vid, vid>> renamed{};

	fid run(fid phi) {
		const varset& free = g.fv(phi);
		used = { free.begin(), free.end() };
		memo.clear();
		shared.clear();
		renamed.clear();
		return rec(phi, {});
	}

private:
	/// What a variable is called now, and a number for each time that a binder is
	/// passed.
	struct binding { vid now; size_t number; };
	using scope = std::map<vid, binding>;
	std::set<vid> used{};
	size_t passed = 0;
	std::map<std::pair<fid, std::vector<size_t>>, fid> memo{};

	fid rec(fid phi, const scope& s) {
		const fnode n = g.f(phi);
		std::vector<size_t> around;
		for (vid v : g.fv(phi)) if (auto it = s.find(v); it != s.end())
			around.push_back(it->second.number);
		auto key = std::make_pair(phi, std::move(around));
		if (auto it = memo.find(key); it != memo.end()) return it->second;
		fid out = phi;
		switch (n.k) {
		case fk::eq0: case fk::ne0: {
			std::map<tid, tid> terms;
			const tid t = term(n.a, s, terms);
			out = n.k == fk::eq0 ? g.eq0(t) : g.ne0(t);
			break;
		}
		case fk::conj: case fk::disj: {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(rec(c, s));
			out = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			break;
		}
		case fk::ex: case fk::all: {
			scope inner = s;
			std::vector<vid> vs;
			for (vid v : n.vars) {
				vid w = v;
				if (!used.insert(v).second) {
					if (g.vars[v].fn || op.hidden_in_leaf(n.ch[0], { v }))
						shared.insert(v);
					else renamed.push_back({ w = g.again(v), v });
				}
				vs.push_back(w);
				inner[v] = { w, ++passed };
			}
			const fid body = rec(n.ch[0], inner);
			out = n.k == fk::ex ? g.ex(vs, body) : g.all(vs, body);
			break;
		}
		default: break;
		}
		memo.emplace(std::move(key), out);
		return out;
	}
	tid term(tid t, const scope& s, std::map<tid, tid>& done) {
		if (auto it = done.find(t); it != done.end()) return it->second;
		const tnode n = g.t(t);
		auto now = [&](vid v) {
			auto it = s.find(v);
			return it == s.end() ? v : it->second.now;
		};
		std::vector<tid> ch;
		for (tid c : n.ch) ch.push_back(term(c, s, done));
		tid out = t;
		switch (n.k) {
		case tk::var: out = g.var(now(n.a)); break;
		case tk::app: out = g.app(now(n.a), std::move(ch)); break;
		case tk::neg: out = g.neg(ch[0]); break;
		case tk::conj: out = g.conj(ch[0], ch[1]); break;
		case tk::disj: out = g.disj(ch[0], ch[1]); break;
		case tk::xr: out = g.xr(ch[0], ch[1]); break;
		default: break;
		}
		done.emplace(t, out);
		return out;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_OPS_H__
