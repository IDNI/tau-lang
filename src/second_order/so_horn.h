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
 * AROUND A CYCLE. A variable in the argument of a call has no place in a
 * diagram. In y = f(x) && z = g(x, y) && x = z each is defined by the others, and
 * without x no cycle is left, so all of them are functions of x. With Boole's
 * expansion x = x' s | x t, where s and t are the last definition at x = 0 and
 * x = 1, and this has a solution iff s t' = 0, in every Boolean algebra.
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
	/// variables and those in arguments of applications or in leaves, but for
	/// those that a cycle of definitions gives (`around`). @p sought: functions
	/// may be looked for around @p phi, also where no variable is kept.
	fid run(fid phi, const vidset& keep, bool sought = true) {
		kept = &keep;
		guarded = sought;
		if (sought) open = g.fv(phi);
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
	/// The same where every function is given.
	fid run(fid phi) { return run(phi, {}, false); }

private:
	const std::set<vid>* kept = nullptr;
	bool guarded = false; ///< functions may be looked for around the formula
	vidset open;          ///< its free variables, when `guarded`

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
		for (vid v : V) if (!g.is_fn(v)) can.insert(v);
		for (fid m : others) for (vid v : g.fv(m)) can.erase(v);
		apart(can, ls, [&](const vidset& X, auto& rows) { return around(X, rows); });
		for (vid v : *kept) can.erase(v);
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
		for (vid v : apart(can, ls, [&](const vidset& X, auto& rows) {
			return eliminate(X, rows); }))
				if (eliminate({ v }, ls)) {
					can.erase(v);
					return true;
				}
		return false;
	}
	/// Hands the variables of each component to @p gone with the literals that hold
	/// them, which it replaces when they can leave. Gives those left in a component
	/// of more than one.
	vidset apart(vidset& can, std::vector<literal>& ls, auto&& gone) {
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
		vidset left;
		for (auto& [v, p] : parts)
			if (gone(p.vars, p.rows)) for (vid x : p.vars) can.erase(x);
			else if (p.vars.size() > 1) left.insert(p.vars.begin(), p.vars.end());

		// Keep surviving literals in place. Append results in order of
		// the least variable of each component.
		size_t j = 0;
		for (size_t i = 0; i < ls.size(); ++i)
			if (!group[i] || can.contains(*group[i])) ls[j++] = ls[i];
		ls.resize(j);
		for (auto& [v, p] : parts) if (!can.contains(v))
			ls.insert(ls.end(), p.rows.begin(), p.rows.end());
		return left;
	}
	/// ex X over literals of which some define each variable of X by the others, and
	/// one variable c lies on every cycle of the definitions. The others are
	/// functions of c, each read over the last variable that all it is made of
	/// depends on, so that a call is read at two tuples whatever the way to it.
	bool around(const vidset& X, std::vector<literal>& rows) {
		// `inside`: the variables of each call that holds one of X are kept
		bool called = false, inside = true;
		for (const literal& l : rows) {
			if (op.hidden_in_leaf(l.t, X)) return false;
			for (tid a : op.apps(l.t)) {
				const auto& args = g.t(a).ch;
				// an operator is not given by its values at 0 and 1
				if (!g.is_fn(g.t(a).a)) return false;
				if (std::ranges::none_of(args, [&](tid x) {
					return ops::meets(g.fv_t(x), X); })) continue;
				called = true;
				inside = inside && std::ranges::all_of(args, [&](tid x) {
					return std::ranges::includes(*kept, g.fv_t(x)); });
			}
		}
		if (!called) return false;
		// A definition must not bring a variable bound further out into the
		// arguments of a function that is looked for. In a call that is not
		// `inside`, the function can be one of a block further out, over the
		// variables that are free here.
		if (guarded) for (const literal& l : rows)
			for (vid v : g.fv_t(l.t))
				if (!X.contains(v) && !(open.contains(v) && (inside || g.is_fn(v))))
					return false;

		// t is 0, or 1 when not `zero`: then v is `is`, or its complement
		struct side { vid v; tid is; bool same; };
		struct equation { tid t; bool zero; std::vector<side> sides{}; };
		std::vector<equation> eqs;
		std::set<std::pair<tid, bool>> seen;
		auto read = [&](auto& self, tid t, bool zero) -> void {
			if (!seen.insert({ t, zero }).second) return;
			const tnode& n = g.t(t);
			if (n.k == tk::neg) return self(self, n.ch[0], !zero);
			if (n.k == (zero ? tk::disj : tk::conj)) {
				for (tid c : n.ch) self(self, c, zero);
				return;
			}
			equation e{ t, zero };
			if (n.k == tk::xr) for (size_t i : { 0u, 1u }) {
				const bool inv = g.t(n.ch[i]).k == tk::neg;
				const tnode& x = g.t(inv ? g.t(n.ch[i]).ch[0] : n.ch[i]);
				if (x.k == tk::var && X.contains(x.a))
					e.sides.push_back({ x.a, n.ch[1 - i], zero != inv });
			}
			eqs.push_back(std::move(e));
		};
		std::vector<literal> rest;
		for (const literal& l : rows)
			if (l.eq || g.C.bits() == 1) read(read, l.t, l.eq);
			else rest.push_back(l);
		// x = y defines the one that nothing else does
		std::map<vid, side> given;
		auto undefined = [&](const side& s) { return !given.contains(s.v); };
		for (size_t before = eqs.size() + 1; eqs.size() < before; ) {
			before = eqs.size();
			std::vector<equation> later;
			for (equation& e : eqs)
				if (std::ranges::count_if(e.sides, undefined) != 1) later.push_back(std::move(e));
				else {
					const side s = *std::ranges::find_if(e.sides, undefined);
					given.emplace(s.v, s);
				}
			eqs = std::move(later);
		}
		if (given.size() < X.size()) return false;

		auto names = [&](tid t) {
			vids out;
			for (vid v : g.fv_t(t)) if (X.contains(v)) out.push_back(v);
			return out;
		};
		// X with each after those of its definition, but for @p first; nothing
		// when a cycle is left
		auto ordered = [&](std::optional<vid> first) {
			vids out;
			std::map<vid, bool> done;
			if (first) out.push_back(*first), done.emplace(*first, true);
			auto go = [&](auto& self, vid v) -> bool {
				const auto [it, fresh] = done.try_emplace(v, false);
				if (!fresh) return it->second;
				for (vid u : names(given.at(v).is)) if (!self(self, u)) return false;
				out.push_back(v);
				return it->second = true;
			};
			for (vid v : X) if (!go(go, v)) return vids{};
			return out;
		};
		if (!ordered({}).empty()) return false;
		vids order;
		for (vid c : X) if (order = ordered(c); !order.empty()) break;
		if (order.empty()) return false;

		// what stands at a place is `lo` where the one at the place `over` is 0,
		// and `hi` where it is 1; c stands at the first place
		struct reading { size_t over; tid lo, hi; };
		std::vector<reading> at{ { 0, g.zero(), g.one() } };
		std::map<vid, size_t> place{ { order[0], 0 } };
		auto choice = [&](tid p, tid lo, tid hi) {
			return lo == hi ? lo : g.disj({ g.conj(g.neg(p), lo), g.conj(p, hi) });
		};
		auto value = [&](size_t i, size_t d, tid bit) {
			std::vector<size_t> way;
			for (; i != d; i = at[i].over) way.push_back(i);
			tid t = bit;
			for (size_t j = way.size(); j-- > 0; )
				t = choice(t, at[way[j]].lo, at[way[j]].hi);
			return t;
		};
		auto put = [&](tid t) {
			const vids xs = names(t);
			size_t over = xs.empty() ? 0 : place.at(xs[0]);
			for (vid x : xs) for (size_t j = place.at(x); j != over; ) {
				size_t& last = j > over ? j : over;
				last = at[last].over;
			}
			auto half = [&](tid bit) {
				substitution s;
				for (vid x : xs) s.vars[x] = value(place.at(x), over, bit);
				return op.replaced(t, s);
			};
			const tid lo = half(g.zero()), hi = half(g.one());
			at.push_back({ over, lo, hi });
			return at.size() - 1;
		};
		auto definition = [&](vid v) { return g.lit(given.at(v).is, given.at(v).same); };
		for (size_t i = 1; i < order.size(); ++i) {
			const size_t here = put(definition(order[i]));
			place[order[i]] = here;
		}
		for (const equation& e : eqs) rest.push_back({ true, g.lit(e.t, e.zero) });
		const tid c = g.var(order[0]);
		const size_t back = put(definition(order[0]));
		const tid low = value(back, 0, g.zero()), high = value(back, 0, g.one());
		std::vector<literal> one{ { true, choice(c, low, g.neg(high)) } };
		for (const literal& l : rest) {
			const size_t i = put(l.t);
			const tid lo = value(i, 0, g.zero()), hi = value(i, 0, g.one());
			one.push_back({ l.eq, choice(c, lo, hi) });
		}
		// Read from the last place back, the diagram of a value holds those of
		// the values it is made of.
		std::vector<tid> halves;
		for (size_t i = at.size(); i-- > 0; )
			halves.push_back(at[i].lo), halves.push_back(at[i].hi);
		if (!eliminate({ order[0] }, one, points(g.zero(), halves))) return false;
		rows = std::move(one);
		eliminated += X.size() - 1;
		return true;
	}
	/// ex X over the literals that hold a variable of X, when it is exact. The
	/// diagram decides the points @p first before the others.
	bool eliminate(const std::set<vid>& X, std::vector<literal>& ls,
		const std::vector<tid>& first = {})
	{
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
		std::vector<tid> order = first;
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
