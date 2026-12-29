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
 * in every Boolean algebra. With several inequations the
 * same, one by one, holds in atomless algebras and fails in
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

#include "so_horn_clauses.h"

namespace idni::tau_lang::second_order {

struct horn_eliminator {
	horn_eliminator(ir& g, ops& op, bool clauses = true)
		: g(g), op(op), clauses(clauses) {}
	ir& g;
	ops& op;
	bool clauses;
	size_t clause_blocks = 0;
	size_t max_nodes = 100000; ///< of one diagram
	size_t eliminated = 0;     ///< variables that left
	size_t refused = 0;        ///< variables met by several inequations

	/// @p phi with the quantified variables eliminated for which the step
	/// above is exact. The variables of @p keep stay, and so do function
	/// variables and those in arguments of applications or in leaves.
	fid run(fid phi, const std::set<vid>& keep = {}) {
		kept = &keep;
		if (g.C.bits() == 1) {
			phi = bit_equation(g, phi);
			if (clauses && keep.empty() && g.f(phi).binds())
				if (auto r = horn_matrix(g).run({}, phi)) {
					++clause_blocks;
					return *r;
				}
		}
		return once<fid>([&](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (n.k == fk::ex) return some(n.vars, self(n.ch[0]));
			if (n.k == fk::all) return g.neg(some(n.vars, g.neg(self(n.ch[0]))));
			const fid r = g.over(x, self);
			return n.joins() && g.C.bits() == 1 ? bit_equation(g, r) : r;
		})(phi);
	}

private:
	const std::set<vid>* kept = nullptr;

	/// Equation and inequation as one literal, or neither.
	struct literal { bool eq; tid t; };
	std::optional<literal> as_literal(fid m) {
		const fnode& n = g.f(m);
		if (n.is_atom()) return literal{ n.k == fk::eq0, n.a };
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

	/// ex V b, with the variables gone that can go.
	fid some(std::vector<vid> V, fid b) {
		const fnode& n = g.f(b);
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
		for (fid m : op.members_view(b, fk::conj))
			if (auto l = as_literal(m)) ls.push_back(*l);
			else others.push_back(m);
		vidset can;
		for (vid v : V) if (!g.is_fn(v) && !kept->contains(v)) can.insert(v);
		for (fid m : others) for (vid v : g.fv(m)) can.erase(v);
		for (const literal& l : ls) g.visit(l.t, [&](tid a) {
			const auto& t = g.t(a);
			if (t.k == tk::app) {
				for (tid c : t.ch) for (vid v : g.fv_t(c)) can.erase(v);
			} else if (t.k == tk::leaf) {
				for (vid v : g.leaf_fv[t.a]) can.erase(v);
			} else return true;
			return false;
		});
		while (!can.empty() && step(can, ls)) {}
		refused += can.size();
		for (const literal& l : ls) others.push_back(
			g.atom(l.eq ? fk::eq0 : fk::ne0, l.t));
		return g.ex(V, g.conj(std::move(others)));
	}
	/// Disjoint components can be eliminated together. Only eliminating
	/// one variable of a failed component can change the partition.
	bool step(vidset& can, std::vector<literal>& ls) {
		union_find_by_less<vid> groups;
		std::vector<std::optional<vid>> group(ls.size());
		for (size_t i = 0; i < ls.size(); ++i)
			group[i] = ops::connect(groups, g.fv_t(ls[i].t),
				[&](vid v) { return can.contains(v); });
		struct component { vidset vars; std::vector<literal> rows; };
		std::map<vid, component> parts;
		for (vid v : can) parts[groups.root(v)].vars.insert(v);
		for (size_t i = 0; i < ls.size(); ++i) if (group[i]) {
			group[i] = groups.root(*group[i]);
			parts.at(*group[i]).rows.push_back(ls[i]);
		}
		for (auto& [v, p] : parts) if (eliminate(p.vars, p.rows))
			for (vid x : p.vars) can.erase(x);

		// Keep surviving literals in place. Append results in order of
		// the least variable of each component.
		size_t j = 0;
		for (size_t i = 0; i < ls.size(); ++i)
			if (!group[i] || can.contains(*group[i])) ls[j++] = ls[i];
		ls.resize(j);
		for (auto& [v, p] : parts) if (!can.contains(v))
			ls.insert(ls.end(), p.rows.begin(), p.rows.end());
		for (vid v : can) if (parts.at(groups.root(v)).vars.size() > 1
			&& eliminate({ v }, ls)) {
			can.erase(v);
			return true;
		}
		return false;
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
