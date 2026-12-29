// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_horn_clauses.h
 * @brief Horn clauses in an equation. The rule is at
 * eliminator::horn_clauses in so_eliminate.h.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_HORN_CLAUSES_H__
#define __IDNI__TAU__SECOND_ORDER__SO_HORN_CLAUSES_H__

#include "so_ops.h"

namespace idni::tau_lang::second_order {

/// Over one atom every literal is an equation. Join them where no
/// quantifier stands between.
inline fid bit_equation(ir& g, fid phi) {
	return once<fid>([&](fid x, auto& self) -> fid {
		const fnode& n = g.f(x);
		if (n.k == fk::ne0) return g.eq0(g.neg(n.a));
		if (!n.joins()) return g.over(x, self);
		const bool all = n.k == fk::conj;
		tid t = all ? g.zero() : g.one();
		std::vector<fid> rest;
		bool any = false;
		for (fid c : n.ch) {
			const fid d = self(c);
			if (g.f(d).k != fk::eq0) { rest.push_back(d); continue; }
			t = all ? g.disj(t, g.f(d).a) : g.conj(t, g.f(d).a);
			any = true;
		}
		if (any) rest.push_back(g.eq0(t));
		return g.junction(n.k, std::move(rest));
	})(phi);
}

/// One reading of a prefix and its matrix, shared by elimination and solve. The
/// calls of a function hold variables bound by `all` alone. There can be several
/// of them, as f(x, y) and f(y, z), when all repeat a variable at the same places:
/// f(x, x) beside f(x, y) also reads f(0, 0), which is no neighbour of (1, 1).
struct horn_matrix {
	explicit horn_matrix(ir& g) : g(g) {}
	ir& g;

	/// ex F phi. Each existential element is a function of the preceding
	/// universal elements. The matrix must be an equation over B.
	std::optional<fid> run(const vidset& F, fid phi, ops* split = nullptr) {
		const bool bits = g.C.bits() == 1;
		for (vid f : F) {
			if (!g.is_fn(f) || g.vars[f].bool_coeffs || g.vars[f].letters) return {};
			values.try_emplace(f);
		}
		const fnode& outer = g.f(phi);
		partial = split && outer.k == fk::all && !g.f(outer.ch[0]).binds();
		while (g.f(phi).binds()) {
			const fnode& n = g.f(phi);
			for (vid v : n.vars) {
				if (g.is_fn(v) || g.is_op(v) || universal.contains(v)
					|| values.contains(v)) return {};
				if (n.k == fk::all) universal.emplace(v, universal.size() + 1);
				else values[v].before = universal.size();
			}
			phi = n.ch[0];
		}
		if (universal.empty() && values.empty()) return {};
		if (bits && g.f(phi).joins()) phi = bit_equation(g, phi);
		const fnode& m = g.f(phi);
		auto equation = [&](fid x) {
			const fnode& a = g.f(x);
			if (a.k == fk::eq0) return read(a.a);
			if (bits && a.k == fk::ne0) return read(g.neg(a.a));
			if (!partial || m.k != fk::conj) return false;
			others.push_back(x);
			forms = 0;
			return true;
		};
		if (m.k == fk::conj) {
			for (fid x : m.ch) if (!equation(x)) return {};
		} else if (!equation(phi)) return {};

		fid rest = g.T();
		if (!forms) {
			if (!partial || !independent(*split, F, outer.vars, rest)) return {};
		} else if (!(forms & direct)) {
			for (auto& p : clauses) std::swap(p.pos, p.neg);
			for (auto& [_, y] : values) y.dual = true;
		}
		cells.push_back({ g.zero() });
		cells.push_back({ g.one() });
		for (auto& [v, y] : values) {
			if (g.is_fn(v) && y.calls.empty()) continue;
			y.corner = cell(g.zero());
			const std::vector<size_t> common(universal.size() + 1, y.corner);
			if (!g.is_fn(v)) {
				auto& at = rows[g.var(v)] = common;
				for (size_t i = 1; i <= y.before; ++i) at[i] = cell(g.zero());
			}
			for (tid a : y.calls) {
				auto& at = rows.at(a) = common;
				const auto js = places(a);
				for (size_t i = 0; i < js.size(); ++i) {
					if (js[i] == y.zeros.size()) y.zeros.push_back(cell(g.zero()));
					at[universal.at(g.t(g.t(a).ch[i]).a)] = y.zeros[js[i]];
				}
			}
		}
		for (size_t i = 0; i <= universal.size(); ++i) ground(i);
		return g.conj(rest, propagate());
	}

	/// The value at the common corner followed by the values at the
	/// neighbours, in argument order. Repeated arguments share a cell.
	std::vector<tid> samples(vid f) const {
		const auto& y = values.at(f);
		if (y.calls.empty()) return {};
		auto at = [&](size_t i) { return g.lit(cells[i].value, !y.dual); };
		std::vector<tid> out{ at(y.corner) };
		for (size_t j : places(y.calls.front())) out.push_back(at(y.zeros[j]));
		return out;
	}
	bool dual(vid f) const { return values.at(f).dual; }

private:
	// Point 0 is the common corner. At point i only universal i changes.
	std::map<vid, size_t> universal;
	// A function has a cell for the corner and one for each neighbour, which
	// all its calls share: at point i a call reads the neighbour that differs
	// at the place where it holds universal i.
	struct choice {
		std::vector<tid> calls{};
		bool dual = false;
		size_t before = 0, corner = 0;
		std::vector<size_t> zeros{};
	};
	std::map<vid, choice> values;
	// The cell of each call and each element at every point.
	std::unordered_map<tid, std::vector<size_t>> rows;

	/// The arguments of a call by number, in the order they are first met. Calls
	/// that repeat a variable at the same places have the same numbers.
	std::vector<size_t> places(tid call) const {
		std::unordered_map<tid, size_t> met;
		std::vector<size_t> out;
		for (tid x : g.t(call).ch)
			out.push_back(met.try_emplace(x, met.size()).first->second);
		return out;
	}

	// Read the *failure* of H as a join of products. For Horn, each
	// product has at most one complemented factor (the head). For the
	// dual it has at most one uncomplemented factor. A product keeps
	// both readings until the whole matrix has chosen one.
	struct product { tid guard, pos, neg; };
	std::vector<product> clauses;
	static constexpr unsigned direct = 1, reverse = 2;
	unsigned forms = direct | reverse;
	bool partial = false;
	std::vector<tid> roots;
	std::vector<fid> others;
	std::unordered_set<tid> seen;
	std::unordered_map<tid, std::optional<product>> factors;

	unsigned readings(const std::optional<product>& p) const {
		if (!p) return 0;
		return (g.t(p->neg).k != tk::conj ? direct : 0u)
			| (g.t(p->pos).k != tk::conj ? reverse : 0u);
	}
	bool read(tid t) {
		if (!seen.insert(t).second) return true;
		const bool inv = g.t(t).k == tk::neg;
		const tnode& n = g.t(inv ? g.neg(t) : t);
		if (n.k == (inv ? tk::conj : tk::disj))
			return read(g.lit(n.ch[0], !inv)) && read(g.lit(n.ch[1], !inv));
		if (partial) roots.push_back(t);
		const auto c = cube(t);
		forms &= readings(c);
		if (forms) clauses.push_back(*c);
		return partial || forms;
	}
	/// All distributes over a conjunction even inside one equation.
	/// Only separate parts that share no function. Reuse the products
	/// already read, choosing the polarity separately in each part.
	bool independent(ops& op, const vidset& F, const vids& X, fid& rest) {
		if (roots.empty() || roots.size() + others.size() < 2) return false;
		for (tid t : roots) others.push_back(g.eq0(t));
		clauses.clear();
		std::vector<fid> left;
		for (const auto& part : op.grouped(others, F)) {
			unsigned allowed = direct | reverse;
			for (fid x : part) {
				const fnode& a = g.f(x);
				allowed &= a.k == fk::eq0 ? readings(factors.at(a.a)) : 0u;
				if (!allowed) break;
			}
			if (!allowed) {
				left.insert(left.end(), part.begin(), part.end());
				continue;
			}
			for (fid x : part) {
				product p = *factors.at(g.f(x).a);
				if (!(allowed & direct)) {
					std::swap(p.pos, p.neg);
					for (vid v : g.fv(x)) if (F.contains(v)) values.at(v).dual = true;
				}
				clauses.push_back(p);
			}
		}
		if (clauses.empty()) return false;
		rest = g.all(X, g.conj(std::move(left)));
		return true;
	}
	bool bound(vid v) const { return universal.contains(v) || values.contains(v); }
	std::optional<product> cube(tid t) {
		// Remember failures too: a rejected subterm can occur in many clauses.
		auto [it, fresh] = factors.try_emplace(t);
		auto& result = it->second;
		if (!fresh) return result;
		const bool inv = g.t(t).k == tk::neg;
		const tid a = inv ? g.neg(t) : t;
		const tnode& n = g.t(a);
		product p{ g.one(), g.one(), g.one() };
		if (n.k == (inv ? tk::disj : tk::conj)) {
			const auto l = cube(g.lit(n.ch[0], !inv));
			if (!l) return {};
			const auto r = cube(g.lit(n.ch[1], !inv));
			if (!r) return {};
			p = { g.conj(l->guard, r->guard), g.conj(l->pos, r->pos),
				g.conj(l->neg, r->neg) };
		} else if (n.k == tk::app && values.contains(n.a)) {
			if (!g.is_fn(n.a)) return {};
			for (tid x : n.ch) if (g.t(x).k != tk::var
				|| !universal.contains(g.t(x).a)) return {};
			auto& calls = values.at(n.a).calls;
			if (!calls.empty() && places(calls.front()) != places(a)) return {};
			if (rows.try_emplace(a).second) calls.push_back(a);
			(inv ? p.neg : p.pos) = a;
		} else if (n.k == tk::var && bound(n.a)) {
			if (g.is_fn(n.a)) return {};
			(inv ? p.neg : p.pos) = a;
		} else {
			// In particular a free function applied to a bound variable
			// and an opaque leaf hiding one are not parameters.
			for (vid v : g.fv_t(a)) if (bound(v)) return {};
			p.guard = t;
		}
		return result = p;
	}

	// A rule a & b -> h is on the lists of both a and b. A longer
	// premise uses one such rule per meet, shared as in the term DAG.
	struct edge { size_t other, head; };
	struct entry { tid value; std::vector<edge> uses{}; };
	// Deriving 0 records a conflict. A 0 premise never gets an edge.
	std::vector<entry> cells;
	size_t cell(tid value) {
		cells.push_back({ value });
		return cells.size() - 1;
	}
	void imply(size_t a, size_t b, size_t h) {
		if (!a || !b || h == 1 || h == a || h == b) return;
		cells[a].uses.push_back({ b, h });
		if (a != b) cells[b].uses.push_back({ a, h });
	}
	void ground(size_t i) {
		std::unordered_map<tid, size_t> memo;
		auto premise = [&](auto& self, tid t) -> size_t {
			if (t == g.one()) return 1;
			const tnode& n = g.t(t);
			if (n.k != tk::conj) {
				if (auto u = universal.find(n.a); u != universal.end())
					return u->second != i;
				return rows.at(t)[i];
			}
			if (auto it = memo.find(t); it != memo.end()) return it->second;
			const size_t a = self(self, n.ch[0]), b = self(self, n.ch[1]);
			size_t h = a == 1 ? b : a;
			if (!a || !b) h = 0;
			else if (a != 1 && b != 1 && a != b) {
				h = cell(g.zero());
				imply(a, b, h);
			}
			return memo[t] = h;
		};
		for (const auto& c : clauses) {
			const size_t h = c.neg == g.one() ? 0 : premise(premise, c.neg);
			if (h == 1 || c.guard == g.zero()) continue;
			const size_t a = premise(premise, c.pos);
			if (a) imply(a, c.guard == g.one() ? 1 : cell(c.guard), h);
		}
	}

	/// Over bits each cell fires once. With parameters a cell can grow
	/// again. Let N be the number of cells. After N waves the least
	/// closure is reached at every 0/1 value of the parameters.
	fid propagate() {
		std::vector<size_t> todo, next;
		std::vector<bool> queued(cells.size());
		ops::dd terms(g);
		for (size_t i = 1; i < cells.size(); ++i)
			if (cells[i].value != g.zero()) todo.push_back(i);
		for (size_t k = 0; k < cells.size() && !todo.empty(); ++k) {
			for (size_t a : todo) for (auto [b, h] : cells[a].uses) {
				tid& v = cells[h].value;
				if (v == g.one()) continue;
				const tid u = g.disj(v, g.conj(cells[a].value, cells[b].value));
				if (v == u) continue;
				// A cycle can keep spelling p as p | (p & q). Stop
				// propagating equal terms when their diagrams fit.
				if (v != g.zero() && u != g.one()) {
					const auto old = terms.build(v);
					if (old && terms.build(u) == old) continue;
				}
				v = u;
				if (!h && v == g.one()) return g.F();
				if (!queued[h]) next.push_back(h);
				queued[h] = true;
			}
			todo.swap(next);
			next.clear();
			for (size_t h : todo) queued[h] = false;
		}
		return g.eq0(cells[0].value);
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_HORN_CLAUSES_H__
