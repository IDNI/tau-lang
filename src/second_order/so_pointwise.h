// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_pointwise.h
 * @brief Closed sentences over B, asked over {0, 1}.
 *
 * An equation holds where it holds at every point of B, and an operation, an
 * application and a quantifier act at each point alone. So a closed sentence
 * is a combination of "p at every point", A[p], and "p at some point", S[p],
 * with p read over {0, 1}:
 *
 *   t = 0 is A[t = 0], and t != 0 is S[t != 0];
 *   ex V (A[p] && S[q1] && .. && S[qn]) is
 *       A[ex V p] && S[ex V (p && q1)] && .. && S[ex V (p && qn)],
 *
 * where each qi holds a variable of V. The second is right over an atomless B.
 * Over a finite one it is right where B has an atom for each qi and all but
 * one of the ex V (p && qi) have no free variable, no constant and no unread
 * term: these say the same at each atom, so each qi can take one of its own. A
 * closed p says the same at all points at which the constants of p have the
 * same values, and these are the points of a minterm of the constants that is
 * not 0. A function with coefficients 0 and 1 is one for all points, so a
 * sentence that binds one is refused. A term that is not read or a constant
 * that may be 0 can leave A[p] or S[p] without an answer.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_POINTWISE_H__
#define __IDNI__TAU__SECOND_ORDER__SO_POINTWISE_H__

#include "so_ir.h"

namespace idni::tau_lang::second_order {

struct pointwise {
	/// The values of the constants at a point.
	using point_values = std::map<cid, bool>;
	/// Does a closed formula hold over {0, 1}? nullopt: not decided.
	using over_01 = std::function<std::optional<bool>(fid, const point_values&)>;

	pointwise(ir& g, over_01 holds) : g(g), holds(std::move(holds)) {}

	/// The truth of the closed sentence @p phi; nullopt where it is not such a
	/// combination, is too large as one, or @c holds does not decide.
	std::optional<bool> decide(fid phi) {
		const auto any = read(phi);
		if (!any) return std::nullopt;
		std::optional<bool> r = false;
		for (const clause& c : *any) {
			auto x = at(c.every, true);
			for (fid q : c.some) if (x && *x) x = at(q, false);
			if (x && *x) return true;
			if (!x) r = std::nullopt;
		}
		return r;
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
	static constexpr size_t most = 256; // clauses, and minterms of constants

	ir& g;
	over_01 holds;
	std::unordered_map<fid, std::optional<clauses>, id_hash> done;
	std::map<std::pair<fid, bool>, std::optional<bool>> asked;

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
			std::optional<clauses> r = n.k == fk::conj ? clauses{ { g.T() } } : clauses{};
			for (fid c : n.ch) {
				auto x = read(c);
				if (!x) return x;
				if (n.k == fk::conj) r = both(*r, *x);
				else r->insert(r->end(), x->begin(), x->end());
				if (!r || r->size() > most) return std::nullopt;
			}
			return merged(std::move(*r));
		}
		case fk::ex: return ex(n.vars, read(n.ch[0]));
		case fk::all: return negated(read(g.neg(phi)));
		case fk::opaque: break;
		}
		return std::nullopt;
	}
	std::optional<clauses> ex(const vids& V, std::optional<clauses> r) {
		// coefficients of 0 and 1 are the same at all points
		if (!r || std::ranges::any_of(V, [&](vid v) { return g.vars[v].bool_coeffs; }))
			return std::nullopt;
		const auto depends = [&](fid q) {
			return std::ranges::any_of(V, [&](vid v) { return g.mentions(q, v); }); };
		for (clause& c : *r) {
			size_t atoms = 0, differ = 0;
			for (fid& q : c.some) if (depends(q)) {
				q = g.ex(V, g.conj(c.every, q));
				++atoms;
				differ += !same_at_all(q);
			}
			if (!g.C.atomless() && atoms > 1 && (differ > 1 || atoms > g.C.bits()))
				return std::nullopt;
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
	std::optional<clauses> both(const clauses& a, const clauses& b) {
		clauses r;
		for (const clause& x : a) for (const clause& y : b) {
			clause c{ g.conj(x.every, y.every), x.some };
			for (fid q : y.some)
				if (std::ranges::find(c.some, q) == c.some.end()) c.some.push_back(q);
			r.push_back(std::move(c));
			if (r.size() > most) return std::nullopt;
		}
		return merged(std::move(r));
	}
	std::optional<clauses> negated(const std::optional<clauses>& a) {
		if (!a) return a;
		std::optional<clauses> r = clauses{ { g.T() } };
		for (const clause& c : *a) {
			clauses no{ { g.T(), { g.neg(c.every) } } };
			for (fid q : c.some) no.push_back({ g.neg(q) });
			if (r) r = both(*r, merged(std::move(no)));
		}
		return r;
	}
	/// Without what is false, and S[p] || S[q] as S[p || q].
	clauses merged(clauses a) {
		clauses r;
		std::vector<fid> some;
		for (clause& c : a) {
			if (c.every == g.F() || std::ranges::find(c.some, g.F()) != c.some.end())
				continue;
			if (c.every == g.T() && c.some.size() == 1) some.push_back(c.some[0]);
			else if (std::ranges::find(r, c) == r.end()) r.push_back(std::move(c));
		}
		if (!some.empty()) r.push_back({ g.T(), { g.disj(std::move(some)) } });
		return r;
	}

	/// A[p], or S[p] where @p every is false, for a closed p.
	std::optional<bool> at(fid p, bool every) {
		const auto [it, fresh] = asked.try_emplace({ p, every });
		if (!fresh) return it->second;
		const auto points = values(p);
		if (!points) return std::nullopt;
		for (const auto& v : *points) {
			const auto r = holds(p, v);
			if (!r) return r;
			if (*r != every) return it->second = r;
		}
		return it->second = every;
	}
	/// The values that the constants of @p p have together at some point.
	std::optional<std::vector<point_values>> values(fid p) {
		std::set<cid> constants;
		g.visit(p, [&](fid x) {
			if (g.f(x).is_atom()) g.visit(g.f(x).a, [&](tid t) {
				if (g.t(t).k == tk::cst) constants.insert(g.t(t).a);
				return true;
			});
			return true;
		});
		std::vector<cid> minterms{ g.C.one() };
		std::vector<point_values> r(1);
		for (cid c : constants) {
			std::vector<cid> ms;
			std::vector<point_values> next;
			for (size_t i = 0; i < r.size(); ++i) for (bool b : { false, true }) {
				const cid m = g.C.meet(minterms[i], b ? c : g.C.complement(c));
				const auto z = g.C.is_zero(m);
				if (!z || next.size() == most) return std::nullopt;
				if (*z) continue;
				ms.push_back(m);
				next.push_back(r[i]);
				next.back()[c] = b;
			}
			minterms = std::move(ms);
			r = std::move(next);
		}
		return r;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_POINTWISE_H__
