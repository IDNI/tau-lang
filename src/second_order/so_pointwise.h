// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_pointwise.h
 * @brief Formulas over B without free functions, asked over {0, 1}.
 *
 * An equation holds where it holds at every point of B, and an operation, an
 * application and a quantifier act at each point alone. So such a formula is
 * a combination of "p at every point", A[p], and "p at some point", S[p],
 * with p read over {0, 1}:
 *
 *   t = 0 is A[t = 0], and t != 0 is S[t != 0];
 *   ex V (A[p] && S[q1] && .. && S[qn]) is
 *       A[ex V p] && S[ex V (p && q1)] && .. && S[ex V (p && qn)],
 *
 * where each qi holds a variable of V. The second is right over an atomless B.
 * Over a finite one it is right where B has an atom for each qi and all but
 * one of the ex V (p && qi) have no free variable, no constant and no unread
 * term: these say the same at each atom, so each qi can take one of its own.
 * At a point the free elements and the constants of p have values 0 and 1, and
 * with these p is closed. So A[p] says that the minterms of the values with
 * which p fails are 0, and S[p] that not all of those with which it holds are.
 * A function with coefficients 0 and 1 is one for all points, so a formula
 * that binds one is refused. A term that is not read, a free function or a
 * constant that may be 0 can leave A[p] or S[p] without an answer.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_POINTWISE_H__
#define __IDNI__TAU__SECOND_ORDER__SO_POINTWISE_H__

#include "so_ops.h"

namespace idni::tau_lang::second_order {

struct pointwise {
	/// Does a formula with no free variable and no constant but 0 and 1 hold
	/// over {0, 1}? nullopt: not decided.
	using over_01 = std::function<std::optional<bool>(fid)>;

	pointwise(ir& g, over_01 holds) : g(g), op(g), holds(std::move(holds)) {}

	/// @p phi without its quantifiers: over its free elements, and T or F where
	/// it has none; nullopt where it is not such a combination, is too large as
	/// one, or @c holds does not decide.
	std::optional<fid> eliminate(fid phi) {
		if (g.zero() == g.one()) return std::nullopt; // B has no point
		const auto any = read(phi);
		if (!any) return std::nullopt;
		std::optional<std::vector<fid>> r(std::in_place);
		for (const clause& c : *any) {
			auto x = at(c.every, true);
			for (fid q : c.some) if (x && *x != g.F()) {
				const auto y = at(q, false);
				x = y ? std::optional(g.conj(*x, *y)) : y;
			}
			if (x && *x == g.T()) return x;
			if (!x) r.reset();
			else if (r) r->push_back(*x);
		}
		return r ? std::optional(g.disj(std::move(*r))) : std::nullopt;
	}

private:
	/// A[every], and S[q] for each q of some.
	struct clause {
		fid every;
		std::vector<fid> some{};
		bool operator==(const clause&) const = default;
	};
	/// Any one of these holds.
	using clauses = std::vector<clause>;
	static constexpr size_t most = 256; // clauses, and questions for one A[p] or S[p]

	ir& g;
	ops op;
	over_01 holds;
	std::unordered_map<fid, std::optional<clauses>, id_hash> done;
	std::map<std::pair<fid, bool>, std::optional<fid>> asked;
	std::unordered_map<fid, std::optional<bool>, id_hash> told;

	std::optional<clauses> read(fid phi) {
		if (auto it = done.find(phi); it != done.end()) return it->second;
		return done[phi] = read_node(phi);
	}
	std::optional<clauses> read_node(fid phi) {
		const fnode& n = g.f(phi);
		switch (n.k) {
		case fk::t: case fk::eq0: return clauses{ { phi } };
		case fk::f: return clauses{};
		case fk::ne0: return clauses{ { g.T(), { phi } } };
		case fk::conj: case fk::disj: {
			std::vector<clauses> parts;
			for (fid c : n.ch) {
				auto x = read(c);
				if (!x) return x;
				parts.push_back(std::move(*x));
			}
			if (n.k == fk::conj) return all_of(parts);
			clauses r;
			for (const clauses& x : parts) r.insert(r.end(), x.begin(), x.end());
			return merged(std::move(r));
		}
		case fk::ex: return ex(n.vars, read(n.ch[0]));
		case fk::all: return negated(read(g.neg(phi)));
		case fk::opaque: break;
		}
		return std::nullopt;
	}
	std::optional<clauses> ex(const vids& V, std::optional<clauses> r) {
		// coefficients of 0 and 1 are the same at all points, and those
		// without some letters are not free at each
		if (!r || std::ranges::any_of(V, [&](vid v) {
				return g.vars[v].bool_coeffs || g.vars[v].letters; }))
			return std::nullopt;
		const auto depends = [&](fid q) {
			return std::ranges::any_of(V, [&](vid v) { return g.mentions(q, v); }); };
		for (clause& c : *r) {
			const auto atoms = std::ranges::count_if(c.some, depends);
			const bool apart = !g.C.atomless() && atoms > 1;
			if (apart && std::cmp_greater(atoms, g.C.bits())) return std::nullopt;
			size_t differ = 0;
			for (fid& q : c.some) if (depends(q)) {
				q = g.ex(V, g.conj(c.every, q));
				if (apart && !same_at_all(q) && ++differ > 1) return std::nullopt;
			}
			c.every = g.ex(V, c.every);
		}
		return merged(std::move(*r));
	}
	/// Has @p q no part whose value can change from point to point?
	bool same_at_all(fid q) {
		bool same = g.fv(q).empty();
		g.visit(q, [&](fid x) {
			if (g.f(x).is_atom()) g.visit(g.f(x).a, [&](tid t) {
				const tk k = g.t(t).k;
				return same = same && k != tk::cst && k != tk::leaf;
			});
			return same;
		});
		return same;
	}
	/// What says all of these. The parts that are one clause are joined in one
	/// step, so that a long conjunction is not written again for each.
	std::optional<clauses> all_of(const std::vector<clauses>& parts) {
		std::vector<fid> every;
		std::set<fid> some;
		for (const clauses& x : parts) if (x.size() == 1) {
			every.push_back(x[0].every);
			some.insert(x[0].some.begin(), x[0].some.end());
		}
		clause one{ g.conj(std::move(every)), { some.begin(), some.end() } };
		auto r = merged(clauses{ std::move(one) });
		for (const clauses& x : parts) if (r && x.size() != 1) r = both(*r, x);
		return r;
	}
	std::optional<clauses> both(const clauses& a, const clauses& b) {
		clauses r;
		for (const clause& x : a) for (const clause& y : b) {
			clause c{ g.conj(x.every, y.every), x.some };
			for (fid q : y.some)
				if (std::ranges::find(x.some, q) == x.some.end()) c.some.push_back(q);
			r.push_back(std::move(c));
			if (r.size() > most) return std::nullopt;
		}
		return merged(std::move(r));
	}
	std::optional<clauses> negated(const std::optional<clauses>& a) {
		if (!a) return a;
		std::vector<clauses> parts;
		for (const clause& c : *a) {
			clauses no{ { g.T(), { g.neg(c.every) } } };
			for (fid q : c.some) no.push_back({ g.neg(q) });
			auto x = merged(std::move(no));
			if (!x) return x;
			parts.push_back(std::move(*x));
		}
		return all_of(parts);
	}
	/// Without what is false, and S[p] || S[q] as S[p || q]; nullopt if there
	/// are too many.
	std::optional<clauses> merged(clauses a) {
		clauses r;
		std::vector<fid> some;
		for (clause& c : a) {
			if (c.every == g.F() || std::ranges::find(c.some, g.F()) != c.some.end())
				continue;
			if (c.every == g.T() && c.some.size() == 1) some.push_back(c.some[0]);
			else if (std::ranges::find(r, c) == r.end()) {
				if (r.size() == most) return std::nullopt;
				r.push_back(std::move(c));
			}
		}
		if (!some.empty()) r.push_back({ g.T(), { g.disj(std::move(some)) } });
		if (r.size() > most) return std::nullopt;
		return r;
	}

	/// A[p], or S[p] where @p every is false, over the free elements of p: the
	/// points where p fails are none, or those where it holds are some.
	std::optional<fid> at(fid p, bool every) {
		const auto [it, fresh] = asked.try_emplace({ p, every });
		if (!fresh) return it->second;
		const varset& free = g.fv(p);
		const vids z(free.begin(), free.end());
		const auto points = at_values(p);
		if (!points || std::ranges::any_of(z, [&](vid v) { return g.is_fn(v); })
			|| most >> std::min<size_t>(z.size(), 63) < points->size())
			return std::nullopt;
		bool known = true;
		const tid where = g.table_at(each(z, [&](vid v) { return g.var(v); }),
			[&](const std::vector<bool>& bits) -> tid {
				substitution s;
				for (size_t i = 0; i < z.size(); ++i)
					s.vars[z[i]] = bits[i] ? g.one() : g.zero();
				cid part = g.C.zero();
				for (const auto& [m, there] : *points) {
					const auto q = known ? op.subst(there, s) : std::nullopt;
					const auto r = q ? at_a_point(*q) : std::nullopt;
					if (!r) {
						known = false;
						break;
					}
					if (*r == every) continue;
					if (z.empty()) return g.one(); // no more to ask
					part = g.C.join(part, m);
				}
				return g.cst(part);
			});
		if (!known) return std::nullopt;
		return it->second = every ? g.eq0(where) : g.ne0(where);
	}
	/// What @c holds says of @p p, which is asked once.
	std::optional<bool> at_a_point(fid p) {
		const auto [it, fresh] = told.try_emplace(p);
		if (fresh) it->second = holds(p);
		return it->second;
	}
	/// @p p with the values that its constants have together at some point, for
	/// all such values, each with the points at which they do. A zero test on a
	/// constant asks about it in B, so this comes before any other value.
	std::optional<std::vector<std::pair<cid, fid>>> at_values(fid p) {
		std::map<cid, size_t> constants; // each with its place among the values
		g.visit(p, [&](fid x) {
			if (g.f(x).is_atom()) g.visit(g.f(x).a, [&](tid t) {
				if (g.t(t).k == tk::cst) constants.try_emplace(g.t(t).a);
				return true;
			});
			return true;
		});
		std::vector<std::pair<cid, std::vector<bool>>> points{ { g.C.one(), {} } };
		size_t n = 0;
		for (auto& [c, place] : constants) {
			place = n++;
			decltype(points) next;
			for (const auto& [at, v] : points) for (bool b : { false, true }) {
				const cid m = g.C.meet(at, b ? c : g.C.complement(c));
				const auto z = g.C.is_zero(m);
				if (z && *z) continue;
				if (!z || next.size() == most) return std::nullopt;
				next.emplace_back(m, v);
				next.back().second.push_back(b);
			}
			points = std::move(next);
		}
		std::vector<std::pair<cid, fid>> r;
		for (const auto& [m, v] : points)
			r.emplace_back(m, g.over_terms(p, once<tid>([&](tid t, auto& self) -> tid {
				const tnode& n = g.t(t);
				return n.k != tk::cst ? g.over(t, self)
					: v[constants.at(n.a)] ? g.one() : g.zero();
			})));
		return r;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_POINTWISE_H__
