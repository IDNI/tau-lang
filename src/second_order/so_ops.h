// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_ops.h
 * @brief Operations on the IR of so_ir.h: substitution, the applications a
 * node holds, what is asked of a block of quantifiers, and the ZERO TEST.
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
#include <numeric>
#include <span>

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
					else r = g.disj({ g.conj(p, h), g.conj(g.neg(p), l) });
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

	/// The walk that puts @p s into terms; @p hidden is set where a substituted
	/// variable sits in a term that is not read, and what comes out is void then.
	auto replacing(const substitution& s, bool& hidden) {
		return once<tid>([this, &s, &hidden](tid t, auto& self) -> tid {
			if (hidden) return t;
			const tnode& n = g.t(t);
			if (n.k == tk::var) {
				auto it = s.vars.find(n.a);
				return it == s.vars.end() ? t : it->second;
			}
			if (n.k == tk::leaf) {
				hidden = holds_one(g.leaf_fv[n.a], s);
				return t;
			}
			if (n.k == tk::app)
				if (auto it = s.apps.find(t); it != s.apps.end()) return it->second;
			return g.over(t, self, hidden);
		});
	}
	/// t with the substitution applied, simultaneously: an application is
	/// looked up in `s.apps` as t holds it, and one that is not there has its
	/// arguments rewritten. `nullopt` when a substituted variable sits in a leaf.
	std::optional<tid> subst(tid t, const substitution& s) {
		bool hidden = false;
		const tid r = replacing(s, hidden)(t);
		return hidden ? std::nullopt : std::optional<tid>(r);
	}
	/// φ with the substitution applied to every term. No variable is bound inside
	/// its own scope (so_ir.h), so nothing is captured as long as no term is put
	/// below a second binder of one of its variables. A binder of a substituted
	/// variable shadows it in its scope.
	std::optional<fid> subst(fid f, const substitution& s) {
		bool hidden = false;
		const fid r = subst(f, s, hidden);
		return hidden ? std::nullopt : std::optional<fid>(r);
	}
	/// The same for a term that is known to have no substituted variable in a leaf.
	tid replaced(tid t, const substitution& s) { return subst(t, s).value_or(t); }
	tid subst_var(tid t, vid v, tid by) {
		substitution s; s.vars[v] = by;
		return replaced(t, s);
	}

	// --- applications ------------------------------------------------------------

	/// The distinct applications in the term or the formula @p x, innermost first
	/// (an application inside an argument comes before the application holding it).
	template <typename Id>
	std::vector<tid> apps(Id x) const {
		std::vector<tid> out;
		std::unordered_set<uint32_t> terms, formulas;
		auto in_term = [&](auto& self, tid t) -> void {
			if (!terms.insert(t).second) return;
			for (tid c : g.parts(t)) self(self, c);
			if (g.t(t).k == tk::app) out.push_back(t);
		};
		auto in_formula = [&](auto& self, fid f) -> void {
			if (!formulas.insert(f.v).second) return;
			if (g.f(f).is_atom()) in_term(in_term, g.f(f).a);
			for (fid c : g.parts(f)) self(self, c);
		};
		if constexpr (std::is_same_v<Id, fid>) in_formula(in_formula, x);
		else in_term(in_term, x);
		return out;
	}
	/// Those of the functions or operators @p F.
	template <typename Id>
	std::vector<tid> apps_of(Id x, const vidset& F) const {
		std::vector<tid> out = apps(x);
		std::erase_if(out, [&](tid a) { return !F.contains(g.t(a).a); });
		return out;
	}
	/// Does a term or an atom that is not read, somewhere in @p x, hold a variable of V?
	template <typename Id, typename Vars = vidset>
	bool hidden_in_leaf(Id x, const Vars& V) {
		if (!meets(g.unread, V)) return false;
		bool found = false;
		auto in_term = [&](tid t) {
			const tnode& n = g.t(t);
			found = found || (n.k == tk::leaf && meets(g.leaf_fv[n.a], V));
			return !found && meets(g.fv_t(t), V);
		};
		if constexpr (std::is_same_v<Id, tid>) g.visit(x, in_term);
		else g.visit(x, [&](fid f) {
			const fnode& n = g.f(f);
			if (n.is_atom()) g.visit(n.a, in_term);
			else if (n.k == fk::opaque) found = found || meets(g.opaque_fv[n.a], V);
			return !found;
		});
		return found;
	}
	/// Is one of the variables @p b in @p a?
	template <typename Vars>
	static bool meets(const varset& a, const Vars& b) {
		return std::ranges::any_of(b, [&](vid v) { return a.contains(v); });
	}

	// --- a block of quantifiers ----------------------------------------------------

	// What is asked of `ex F phi` is the same for functions and for operators F.

	/// The formulas that @p k joins in phi, or phi alone.
	std::vector<fid> members(fid phi, fk k) const {
		return g.f(phi).k == k ? g.f(phi).ch : std::vector<fid>{ phi };
	}
	/// The variables that a quantifier of phi binds.
	vidset bound_in(fid phi) const {
		vidset out;
		g.visit(phi, [&](fid x) {
			out.insert(g.f(x).vars.begin(), g.f(x).vars.end());
			return true;
		});
		return out;
	}
	/// The variables in the arguments of the applications of F in phi.
	vidset argument_vars(fid phi, const vidset& F) {
		vidset out;
		for (tid a : apps_of(phi, F)) for (tid c : g.t(a).ch) {
			const varset& s = g.fv_t(c);
			out.insert(s.begin(), s.end());
		}
		return out;
	}
	/// The formulas @p ms in groups that share no variable of V. One without any is
	/// a group of its own.
	std::vector<std::vector<fid>> grouped(const std::vector<fid>& ms, const vidset& V) {
		std::vector<size_t> root(ms.size());
		std::iota(root.begin(), root.end(), size_t(0));
		auto find = [&](size_t i) {
			while (root[i] != i) i = root[i] = root[root[i]];
			return i;
		};
		std::map<vid, size_t> first;
		for (size_t i = 0; i < ms.size(); ++i)
			for (vid v : g.fv(ms[i])) if (V.contains(v)) {
				const auto [it, fresh] = first.try_emplace(v, i);
				if (!fresh) root[find(i)] = find(it->second);
			}
		std::map<size_t, std::vector<fid>> by;
		for (size_t i = 0; i < ms.size(); ++i) by[find(i)].push_back(ms[i]);
		std::vector<std::vector<fid>> out;
		for (auto& [_, m] : by) out.push_back(std::move(m));
		return out;
	}

	/// The variables of one quantifier go in together, or each as far as it can.
	enum class scopes { shared, own };
	/// phi with every quantifier over as little as it can be without copying a member:
	/// `ex` goes over ||, `all` over &&, and a member that holds none of the
	/// variables stands outside. @p own finds smaller scopes, @p shared writes
	/// fewer formulas.
	fid narrowed(fid phi, scopes s) {
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (!n.binds()) return g.over(x, self);
			vids vs = n.vars;
			if (s == scopes::own) std::ranges::reverse(vs);
			return narrow(n.k, vs, self(n.ch[0]), s);
		})(phi);
	}

	// --- the zero test -----------------------------------------------------------

	/// Does @p t hold a term that is not read?
	bool holds_leaf(tid t) {
		bool found = false;
		g.visit(t, [&](tid x) {
			found = found || g.t(x).k == tk::leaf;
			return !found;
		});
		return found;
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
			all.push_back(g.disj({ g.eq0(g.conj(more, g.cst(*h))),
				g.ne0(g.conj(less, g.cst(*a))) }));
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

	/// `ex vs phi` or `all vs phi`, by @p k, as far inside as it goes: all vs in one
	/// scope, or each in its own and the first one innermost.
	fid narrow(fk k, const vids& vs, fid phi, scopes s) {
		vids in;
		for (vid v : vs) if (g.mentions(phi, v)) in.push_back(v);
		if (in.empty()) return phi;
		const fnode& n = g.f(phi);
		if (n.joins()) return narrow_members(k, in, n, s);
		if (n.k == k && s == scopes::own) // ex y stays outside ex x
			return g.quant(k, n.vars, narrow(k, in, n.ch[0], s));
		return g.quant(k, in, phi);
	}
	/// The scopes over the members of a junction, as a tree of places: 0 is the junction,
	/// the next ones are its members, and then come the scopes of some of them.
	struct scope_tree {
		struct place { size_t up = 0, parts = 0, last = 0, seen = 0, first = 0; vids vars{}; };
		std::vector<place> ps;
		/// The parts of each place stand together, from its `first` one on, and in the
		/// order of the last variables that went into them. The numbers of the nodes
		/// order the text, and so this order does.
		std::vector<size_t> order;

		explicit scope_tree(size_t members) : ps(members + 1) { ps[0].parts = members; }
		void upwards(size_t p, auto&& fn) { while (fn(ps[p]), p) p = ps[p].up; }
		/// The variables @p vs go in at @p p, as the @p turn th ones.
		void enter(size_t p, std::span<const vid> vs, size_t turn) {
			ps[p].vars.insert(ps[p].vars.end(), vs.begin(), vs.end());
			upwards(p, [&](place& q) { q.last = turn; });
		}
		/// The least scope with the members @p ms, two or more.
		size_t around(const std::vector<size_t>& ms) {
			for (size_t m : ms) upwards(m, [](place& q) { ++q.seen; });
			size_t p = ms[0];
			while (ps[p].seen < ms.size()) p = ps[p].up;
			std::vector<size_t> held; // the parts of p with one of ms
			for (size_t m : ms) for (size_t q = m; ps[q].seen; q = ps[q].up) {
				if (q != p && ps[q].up == p) held.push_back(q);
				ps[q].seen = 0;
			}
			if (p && held.size() == ps[p].parts) return p;
			for (size_t q : held) ps[q].up = ps.size();
			ps[p].parts -= held.size() - 1;
			ps.push_back({ p, held.size() });
			return ps.size() - 1;
		}
		void put_in_order() {
			for (size_t p = 1; p < ps.size(); ++p) order.push_back(p);
			std::ranges::sort(order, {}, [&](size_t p) {
				return std::tuple(ps[p].up, ps[p].last, p); });
			for (size_t i = order.size(); i-- > 0; ) ps[ps[order[i]].up].first = i;
		}
	};
	/// The places of the members @p ms that hold a variable: for each of @p vs, or for
	/// all together.
	std::vector<std::vector<size_t>> holders(const std::vector<fid>& ms, const vids& vs,
		scopes s)
	{
		std::vector<std::pair<vid, size_t>> group;
		for (vid v : vs) group.emplace_back(v, s == scopes::own ? group.size() : 0);
		std::ranges::sort(group);
		std::vector<std::vector<size_t>> r(s == scopes::own ? vs.size() : 1);
		for (size_t m = 0; m < ms.size(); ++m) for (vid v : g.fv(ms[m])) {
			const auto it = std::ranges::lower_bound(group, v, {},
				&std::pair<vid, size_t>::first);
			if (it == group.end() || it->first != v) continue;
			if (auto& in = r[it->second]; in.empty() || in.back() != m + 1)
				in.push_back(m + 1);
		}
		return r;
	}
	/// `narrow` for the junction @p n. `ex` goes to every member of a ||. In a && the
	/// scope of a variable is the least one with all members that hold it: a member, or
	/// a scope of some of them. Each formula is written once, when all scopes are known.
	fid narrow_members(fk k, const vids& vs, const fnode& n, scopes s) {
		const bool each = n.k == (k == fk::ex ? fk::disj : fk::conj);
		const auto with = holders(n.ch, vs, s);
		scope_tree tree(n.ch.size());
		for (size_t i = 0; i < with.size(); ++i) {
			const std::span<const vid> in = s == scopes::own
				? std::span(vs).subspan(i, 1) : std::span(vs);
			if (each || with[i].size() == 1)
				for (size_t m : with[i]) tree.enter(m, in, i + 1);
			else tree.enter(tree.around(with[i]), in, i + 1);
		}
		tree.put_in_order();
		auto write = [&](auto& self, size_t p) -> fid {
			const vids& in = tree.ps[p].vars;
			if (p && p <= n.ch.size()) return narrow(k, in, n.ch[p - 1], s);
			std::vector<fid> made;
			for (size_t i = tree.ps[p].first; i < tree.order.size()
				&& tree.ps[tree.order[i]].up == p; ++i)
				made.push_back(self(self, tree.order[i]));
			const fid j = g.junction(n.k, std::move(made));
			return g.f(j).k == n.k ? g.quant(k, in, j) : narrow(k, in, j, s);
		};
		return write(write, 0);
	}

	static bool holds_one(const varset& fv, const substitution& s) {
		return std::ranges::any_of(fv, [&](vid v) { return s.vars.contains(v); });
	}
	fid subst(fid f, const substitution& s, bool& hidden) {
		auto terms = replacing(s, hidden);
		return once<fid>([&](fid x, auto& self) -> fid {
			if (hidden) return x;
			const fnode& n = g.f(x);
			if (n.is_atom()) {
				const tid a = terms(n.a);
				return hidden ? x : g.atom(n.k, a);
			}
			if (n.k == fk::opaque) hidden = holds_one(g.opaque_fv[n.a], s);
			if (!std::ranges::any_of(n.vars, [&](vid v) { return s.vars.contains(v); }))
				return g.over(x, self, hidden);
			substitution inner = s;
			for (vid v : n.vars) inner.vars.erase(v);
			const fid body = subst(n.ch[0], inner, hidden);
			return hidden ? x : g.quant(n.k, n.vars, body);
		})(f);
	}
};

/// A formula with a variable of its own for every quantifier. Equal formulas are
/// one node, so one binder can stand below two others, and `ex x q(x, y)` needs an
/// x for each of the two y: a rule that takes `ex x` out of its place once per
/// node is right only after this step. Where all variables around it are the same
/// one x serves every occurrence, and it stays one node: `lifted` renames what it
/// takes out, since that node may stand below an `all` as well.
struct binders_apart {
	binders_apart(ir& g, ops& op) : g(g), op(op) {}
	ir& g;
	ops& op;
	/// The variables that have two binders, or are free as well, and keep their
	/// name: functions, and what a term that is not read holds.
	vidset shared{};

	fid run(fid phi) {
		const varset& free = g.fv(phi);
		used = { free.begin(), free.end() };
		memo.clear();
		shared.clear();
		return rec(phi, {});
	}
	/// @p phi, made by `run`, with the quantifiers `ex v` that no `all` encloses
	/// taken to the front, for the elements v in @p V, each under a new name. Where
	/// v stands in a term that is not read it keeps its name, and leaves only if
	/// this is the one place that binds the name.
	fid lifted(fid phi, const vidset& V, vids& front) {
		vidset elsewhere = shared;
		if (op.meets(g.unread, V)) g.visit(phi, [&](fid x) {
			if (g.f(x).k == fk::all) elsewhere.merge(op.bound_in(x));
			return g.f(x).k != fk::all;
		});
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			// what stands below an `all` stays
			if (n.k != fk::ex) return n.joins() ? g.over(x, self) : x;
			const fid body = self(n.ch[0]);
			vids stay;
			substitution s;
			for (vid v : n.vars) {
				const bool moves = V.contains(v) && !g.is_fn(v) && !g.is_op(v),
					kept = moves && op.hidden_in_leaf(body, { v });
				if (!moves || (kept && elsewhere.contains(v))) stay.push_back(v);
				else {
					front.push_back(kept ? v : g.again(v));
					if (!kept) s.vars[v] = g.var(front.back());
				}
			}
			return g.ex(stay, s.empty() ? body : *op.subst(body, s));
		})(phi);
	}

private:
	/// What a variable is called now, and a number for each time that a binder is
	/// passed.
	struct binding { vid now; size_t number; };
	using scope = std::map<vid, binding>;
	std::set<vid> used{};
	size_t passed = 0;
	std::map<std::pair<fid, std::vector<size_t>>, fid> memo{};

	auto renaming(const scope& s) {
		return once<tid>([this, &s](tid t, auto& self) -> tid {
			const tnode& n = g.t(t);
			if (n.k != tk::var && n.k != tk::app) return g.over(t, self);
			auto it = s.find(n.a);
			const vid v = it == s.end() ? n.a : it->second.now;
			return n.k == tk::var ? g.var(v) : g.app(v, each(n.ch, self));
		});
	}
	fid rec(fid phi, const scope& s) {
		const fnode& n = g.f(phi);
		std::vector<size_t> around;
		for (vid v : g.fv(phi)) if (auto it = s.find(v); it != s.end())
			around.push_back(it->second.number);
		auto key = std::make_pair(phi, std::move(around));
		if (auto it = memo.find(key); it != memo.end()) return it->second;
		fid out;
		if (n.is_atom()) out = g.atom(n.k, renaming(s)(n.a));
		else if (n.binds()) {
			scope inner = s;
			std::vector<vid> vs;
			for (vid v : n.vars) {
				vid w = v;
				if (!used.insert(v).second) {
					if (g.vars[v].fn || op.hidden_in_leaf(n.ch[0], { v }))
						shared.insert(v);
					else w = g.again(v);
				}
				vs.push_back(w);
				inner[v] = { w, ++passed };
			}
			out = g.quant(n.k, vs, rec(n.ch[0], inner));
		} else out = g.over(phi, [&](fid c) { return rec(c, s); });
		memo.emplace(std::move(key), out);
		return out;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_OPS_H__
