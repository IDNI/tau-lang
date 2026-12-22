// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_horn.h
 * @brief First-order elimination in ANY Boolean algebra, where at most one
 * inequation meets the variables that leave.
 *
 * For Boolean functions f and g of x,
 *
 *     ex x (f = 0 && g != 0)   iff   fall_x f = 0  &&  fex_x (f' g) != 0,
 *
 * in every Boolean algebra (thm:horn-verif). With several inequations the
 * same, one by one, holds in atomless algebras (thm:fund-aba) and fails in
 * finite ones: over one bit x != 0 && x' != 0 has no solution, while each half
 * has. Dually `all x` over a disjunction with at most one equation, so over a
 * Horn clause f = 0 -> g = 0. The condition is read at each step, for the
 * conjuncts that hold the variable, whatever stands around them:
 *
 *   - conjuncts without the variable go out of its scope, `ex` goes over ||;
 *   - equations join (a = 0 && b = 0 is a | b = 0), and so do inequations
 *     under || (a != 0 || b != 0 is a | b != 0), into one literal;
 *   - an inequation that follows from another one and the equations goes, so
 *     that a conjunction which only looks like more than one inequation is
 *     met too: with f' g1 <= g2, g2 != 0 follows from f = 0 && g1 != 0;
 *   - of two equations under ||, the stronger one goes.
 *
 * OVER ONE ATOM (one bit) a != 0 is a' = 0 and a = 0 || b = 0 is a & b = 0:
 * every formula is an equation under its quantifiers, and all of it is
 * eliminated.
 *
 * The terms are quantified on decision diagrams (so_ops.h); a diagram past its
 * size limit leaves the quantifier where it is.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_HORN_H__
#define __IDNI__TAU__SECOND_ORDER__SO_HORN_H__

#include "so_ops.h"

namespace idni::tau_lang::second_order {

struct horn_eliminator {
	horn_eliminator(ir& g, ops& op) : g(g), op(op) {}
	ir& g;
	ops& op;
	size_t max_nodes = 100000; ///< of one diagram
	size_t eliminated = 0;     ///< variables that left
	size_t refused = 0;        ///< variables met by several inequations

	/// @p phi with the quantified variables eliminated for which the step
	/// above is exact. The variables of @p keep stay, and so do function
	/// variables and those in arguments of applications or in leaves.
	fid run(fid phi, const std::set<vid>& keep = {}) {
		kept = &keep;
		memo.clear();
		if (g.C.bits() == 1) phi = one_bit(phi);
		return rec(phi);
	}
	/// Over one atom: phi with every literal an equation, joined where no
	/// quantifier stands between.
	fid one_bit(fid phi) {
		std::map<fid, fid> m;
		return one_bit_rec(phi, m);
	}

private:
	const std::set<vid>* kept = nullptr;
	std::map<fid, fid> memo;

	fid one_bit_rec(fid x, std::map<fid, fid>& m) {
		if (auto it = m.find(x); it != m.end()) return it->second;
		const fnode n = g.f(x);
		fid r = x;
		if (n.k == fk::ne0) r = g.eq0(g.neg(n.a));
		else if (n.k == fk::conj || n.k == fk::disj) {
			const bool all = n.k == fk::conj;
			tid t = all ? g.zero() : g.one();
			std::vector<fid> rest;
			bool any = false;
			for (fid c : n.ch) {
				const fid d = one_bit_rec(c, m);
				if (g.f(d).k != fk::eq0) { rest.push_back(d); continue; }
				t = all ? g.disj(t, g.f(d).a) : g.conj(t, g.f(d).a);
				any = true;
			}
			if (any) rest.push_back(g.eq0(t));
			r = all ? g.conj(std::move(rest)) : g.disj(std::move(rest));
		} else if (n.k == fk::ex) r = g.ex(n.vars, one_bit_rec(n.ch[0], m));
		else if (n.k == fk::all) r = g.all(n.vars, one_bit_rec(n.ch[0], m));
		m.emplace(x, r);
		return r;
	}

	fid rec(fid x) {
		if (auto it = memo.find(x); it != memo.end()) return it->second;
		const fnode n = g.f(x);
		fid r = x;
		if (n.k == fk::conj || n.k == fk::disj) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(rec(c));
			r = n.k == fk::conj ? g.conj(std::move(m)) : g.disj(std::move(m));
			if (g.C.bits() == 1) r = one_bit(r);
		} else if (n.k == fk::ex) r = some(n.vars, rec(n.ch[0]));
		else if (n.k == fk::all) r = g.neg(some(n.vars, g.neg(rec(n.ch[0]))));
		memo.emplace(x, r);
		return r;
	}

	/// Equation and inequation as one literal, or neither.
	struct literal { bool eq; tid t; };
	std::optional<literal> as_literal(fid m) {
		const fnode n = g.f(m);
		if (n.k == fk::eq0 || n.k == fk::ne0) return literal{ n.k == fk::eq0, n.a };
		if (n.k != fk::disj) return std::nullopt;
		if (std::ranges::all_of(n.ch, [&](fid c) { return g.f(c).k == fk::ne0; })) {
			tid t = g.zero();
			for (fid c : n.ch) t = g.disj(t, g.f(c).a);
			return literal{ false, t };
		}
		// equations under ||: one that is implied by all others stands alone
		if (std::ranges::all_of(n.ch, [&](fid c) { return g.f(c).k == fk::eq0; }))
			for (fid c : n.ch) {
				const tid t = g.f(c).a;
				if (std::ranges::all_of(n.ch, [&](fid d) {
					return op.surely_zero(g.conj(t, g.neg(g.f(d).a))); }))
						return literal{ true, t };
			}
		return std::nullopt;
	}
	bool buried(tid t, vid v) {
		std::vector<tid> as;
		std::set<tid> seen;
		op.apps_t(t, as, seen);
		for (tid a : as) for (tid c : std::vector<tid>(g.t(a).ch))
			if (g.mentions_t(c, v)) return true;
		return op.hidden_in_leaf_t(t, { v });
	}

	/// ex V b, with the variables gone that can go.
	fid some(std::vector<vid> V, fid b) {
		const fnode n = g.f(b);
		if (n.k == fk::disj && !as_literal(b)) {
			std::vector<fid> m;
			for (fid c : n.ch) m.push_back(some(V, c));
			return g.disj(std::move(m));
		}
		if (n.k == fk::ex) {
			V.insert(V.end(), n.vars.begin(), n.vars.end());
			return some(std::move(V), n.ch[0]);
		}
		std::vector<literal> ls;
		std::vector<fid> others;
		for (fid m : n.k == fk::conj ? n.ch : std::vector<fid>{ b })
			if (auto l = as_literal(m)) ls.push_back(*l);
			else others.push_back(m);
		std::set<vid> can;
		for (vid v : V) {
			if (g.is_fn(v) || kept->contains(v)) continue;
			if (std::ranges::any_of(others, [&](fid o) { return g.mentions(o, v); }))
				continue;
			if (std::ranges::any_of(ls, [&](const literal& l) {
				return buried(l.t, v); })) continue;
			can.insert(v);
		}
		for (bool again = true; again && !can.empty(); ) {
			again = false;
			for (const std::set<vid>& X : blocks(can, ls)) {
				if (!eliminate(X, ls)) continue;
				for (vid v : X) can.erase(v);
				again = true;
				break;
			}
		}
		refused += can.size();
		for (const literal& l : ls) others.push_back(l.eq ? g.eq0(l.t) : g.ne0(l.t));
		return g.ex(V, g.conj(std::move(others)));
	}
	/// The variables that literals join, and after them each one alone: a
	/// variable can go by itself where its group meets several inequations.
	std::vector<std::set<vid>> blocks(const std::set<vid>& can,
		const std::vector<literal>& ls)
	{
		std::vector<std::set<vid>> out;
		std::set<vid> left = can;
		while (!left.empty()) {
			std::set<vid> X{ *left.begin() };
			for (bool grew = true; grew; ) {
				grew = false;
				for (const literal& l : ls) {
					const varset& fv = g.fv_t(l.t);
					if (std::ranges::none_of(X, [&](vid v) { return fv.contains(v); }))
						continue;
					for (vid v : can) if (fv.contains(v)) grew |= X.insert(v).second;
				}
			}
			for (vid v : X) left.erase(v);
			out.push_back(std::move(X));
		}
		if (const size_t n = out.size(); n < can.size())
			for (vid v : can) out.push_back({ v });
		return out;
	}
	/// ex X over the literals that hold a variable of X, when it is exact.
	bool eliminate(const std::set<vid>& X, std::vector<literal>& ls) {
		tid f = g.zero();
		std::vector<tid> gs;
		std::vector<literal> rest;
		for (const literal& l : ls) {
			const varset& fv = g.fv_t(l.t);
			if (std::ranges::none_of(X, [&](vid v) { return fv.contains(v); }))
				rest.push_back(l);
			else if (l.eq) f = g.disj(f, l.t);
			else gs.push_back(l.t);
		}
		// what stays decides first, so that quantifying works on the bottom
		ops::dd d(g);
		d.cap = max_nodes;
		std::vector<tid> order;
		for (tid t : points(f, gs)) if (g.t(t).k != tk::var || !X.contains(g.t(t).a))
			order.push_back(t);
		for (vid v : X) order.push_back(g.var(v));
		d.place(order);
		auto F = d.build(f);
		auto no = F ? d.apply(3, *F, 0) : std::nullopt;
		if (!no) return false;
		std::vector<uint32_t> G;
		for (tid t : gs) {
			auto b = d.build(t);
			auto m = b ? d.apply(0, *no, *b) : std::nullopt;
			if (!m) return false;
			G.push_back(*m);
		}
		if (G.size() > 1 && !g.C.atomless()) {
			weakest_out(d, G);
			if (G.size() > 1) return false;
		}
		std::vector<literal> made;
		auto all = [&](int op, uint32_t r) -> std::optional<uint32_t> {
			for (vid v : X) {
				auto q = d.quantify(op, r, g.var(v));
				if (!q) return q;
				r = *q;
			}
			return r;
		};
		auto Q = all(0, *F);
		if (!Q) return false;
		made.push_back({ true, d.term(*Q) });
		for (uint32_t x : G) {
			auto q = all(1, x);
			if (!q) return false;
			made.push_back({ false, d.term(*q) });
		}
		rest.insert(rest.end(), made.begin(), made.end());
		ls = std::move(rest);
		eliminated += X.size();
		return true;
	}
	/// Drops the inequations (taken with the equations' complement) that lie
	/// above another one, which then implies them.
	void weakest_out(ops::dd& d, std::vector<uint32_t>& G) {
		for (size_t i = 0; i < G.size(); ) {
			bool above = false;
			for (size_t j = 0; j < G.size() && !above; ++j) {
				if (i == j) continue;
				auto no = d.apply(3, G[i], 0);
				auto x = no ? d.apply(0, G[j], *no) : std::nullopt;
				auto z = x ? d.all_leaves_zero(*x) : std::nullopt;
				above = z && *z;
			}
			if (above) G.erase(G.begin() + static_cast<std::ptrdiff_t>(i));
			else ++i;
		}
	}
	/// The decision points of the terms, in the order they are met.
	std::vector<tid> points(tid f, const std::vector<tid>& gs) {
		std::vector<tid> out, todo(gs.rbegin(), gs.rend());
		todo.push_back(f);
		std::set<tid> seen;
		while (!todo.empty()) {
			const tid t = todo.back();
			todo.pop_back();
			if (!seen.insert(t).second) continue;
			const tnode& n = g.t(t);
			if (n.k == tk::var || n.k == tk::leaf || n.k == tk::app) out.push_back(t);
			else todo.insert(todo.end(), n.ch.rbegin(), n.ch.rend());
		}
		return out;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_HORN_H__
