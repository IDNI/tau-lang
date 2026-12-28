// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_own.h
 * @brief Functions that are applied to variables of their own need few arguments.
 *
 * Fix f_1..f_n before quantifying their private tuples X. Each function
 * takes k arguments, either a bitstring from C or k distinct variables
 * bound together and used only as a whole tuple in the chosen positions.
 * For joint values and explicitly named rows, retain m arguments with
 * 2^m >= |C| + 2^n. This also applies to coefficients restricted to 0 and 1.
 *
 * With r additional arguments S, use the expansion of f(X, S) into
 * S^e & f(X, e) over bitstrings e (Asor, Theories and Applications of
 * Boolean Algebras, Thm. 1.2). Count all 2^r cofactor functions together.
 * The tuple restriction applies in S too. Replace unused arguments by 0.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_OWN_H__
#define __IDNI__TAU__SECOND_ORDER__SO_OWN_H__

#include <bit>
#include <limits>

#include "so_ops.h"

namespace idni::tau_lang::second_order {

struct own_variables {
	own_variables(ir& g, ops& op) : g(g), op(op) {}
	ir& g;
	ops& op;

	/// Fix all private positions at zero. For all v restrict the solution
	/// to v = 0, and extend one for that slice by ignoring the positions.
	/// For ex v use the slice at the chosen v instead. Its coefficients
	/// can be arbitrary elements, even when the old ones were bits.
	std::optional<fid> slice(const vidset& F, fid body, const vids& vars, bool all) {
		if (op.hidden_in_leaf(body, F)) return std::nullopt;
		for (tid a : op.apps_of(body, F)) calls[g.t(a).a].push_back(a);
		if (calls.empty()) return std::nullopt;
		// A repeated binder can give identical argument nodes different
		// meanings. Leave such names to the ordinary separation of scopes.
		const vidset bound = op.bound_in(body);
		if (op.meets(bound, F)) return std::nullopt;
		read_edges(body);
		std::map<vid, std::vector<tid>> common;
		for (const auto& [f, as] : calls) {
			if (!all && (g.vars[f].bool_coeffs || g.vars[f].letters)) continue;
			auto& slots = common[f] = g.t(as.front()).ch;
			for (tid a : as) for (size_t i = 0; i < slots.size(); ++i)
				if (slots[i] != g.t(a).ch[i]) slots[i] = g.zero();
		}
		substitution s;
		for (vid v : vars) {
			if (g.is_fn(v) || g.is_op(v) || bound.contains(v) || outside.contains(v)
				|| !stands.contains(v) || op.hidden_in_leaf(body, { v })) continue;
			const auto fixed = [&](const auto& edge) {
				const auto [a, i] = edge;
				auto it = common.find(g.t(a).a);
				return it != common.end() && it->second[i] == g.var(v);
			};
			if (std::ranges::all_of(stands.at(v), fixed)) s.vars[v] = g.zero();
		}
		return s.empty() ? std::nullopt : op.subst(body, s);
	}

	/// phi with fewer arguments for some functions of F, or nullopt.
	std::optional<fid> run(const vidset& F, fid phi) {
		for (tid a : op.apps_of(phi, F)) calls[g.t(a).a].push_back(a);
		if (std::ranges::none_of(calls, [&](const auto& c) {
			size_t n = 0;
			for (size_t i = 0; i < g.vars[c.first].arity; ++i)
				n += std::ranges::all_of(c.second, [&](tid a) {
					const tid x = g.t(a).ch[i];
					return constant(x) || g.t(x).k == tk::var; });
			return n > 1; })) return std::nullopt;
		calls.clear();
		binders_apart names(g, op);
		phi = names.run(phi);
		outside = names.shared;
		// a function that is bound inside can be chosen after the variables
		const vidset inside = op.bound_in(phi);
		for (tid a : op.apps_of(phi, F))
			if (!inside.contains(g.t(a).a)) calls[g.t(a).a].push_back(a);
		read_variables(phi);
		for (const auto& [f, as] : calls) read_places(f, as);
		for (const auto& [X, us] : tuples) if (!tried.contains(*us.begin()))
			if (auto r = with_fewer(phi, *us.begin(), X.size())) return r;
		return std::nullopt;
	}

private:
	using row = std::vector<tid>;
	using use = std::pair<vid, std::vector<size_t>>; ///< a function and some of its places
	std::map<vid, std::vector<tid>> calls;
	/// a number for the quantifier of each variable and the applications it stands in
	std::map<vid, uint32_t> kind;
	/// where a variable is an argument: the application and the place
	std::map<vid, std::vector<std::pair<tid, size_t>>> stands;
	vidset outside;                        ///< variables that stand elsewhere too
	std::map<row, std::set<use>> tuples;   ///< the tuples X, with the places they fill
	std::map<use, std::set<row>> named;    ///< the bitstrings at places that X fills too
	std::set<use> tried;

	bool constant(tid c) const { return c == g.zero() || c == g.one(); }
	row at(tid a, const std::vector<size_t>& places) const {
		row r;
		for (size_t i : places) r.push_back(g.t(a).ch[i]);
		return r;
	}

	// A use is an edge, not a subtree. A variable below a nested
	// application counts at the inner call, and may also occur outside.
	void read_edges(fid phi) {
		g.visit(phi, [&](fid x) {
			for (vid v : g.f(x).vars) if (!g.is_fn(v)) kind[v] = x.v;
			if (!g.f(x).is_atom()) return true;
			if (const tnode& n = g.t(g.f(x).a); n.k == tk::var) outside.insert(n.a);
			g.visit(g.f(x).a, [&](tid t) {
				const tnode& n = g.t(t);
				const bool call = n.k == tk::app && calls.contains(n.a);
				for (size_t i = 0; i < n.ch.size(); ++i) {
					const tnode& c = g.t(n.ch[i]);
					if (c.k != tk::var) continue;
					if (call) stands[c.a].push_back({ t, i });
					else outside.insert(c.a);
				}
				return true;
			});
			return true;
		});
	}
	void read_variables(fid phi) {
		read_edges(phi);
		std::map<std::pair<uint32_t, std::set<tid>>, uint32_t> kinds;
		for (auto& [v, k] : kind) {
			std::set<tid> in;
			for (const auto& s : stands[v]) in.insert(s.first);
			k = kinds.try_emplace({ k, std::move(in) },
				static_cast<uint32_t>(kinds.size() + 1)).first->second;
		}
	}
	/// The places of f that each application fills with a bitstring or with variables
	/// of one quantifier that stand in the same applications.
	void read_places(vid f, const std::vector<tid>& as) {
		std::map<std::vector<uint32_t>, std::vector<size_t>> alike;
		for (size_t i = 0; i < g.vars[f].arity; ++i) {
			std::vector<uint32_t> by;
			for (tid a : as) {
				const tid c = g.t(a).ch[i];
				if (constant(c)) by.push_back(0);
				else if (g.t(c).k == tk::var && kind.contains(g.t(c).a))
					by.push_back(kind[g.t(c).a]);
				else break;
			}
			if (by.size() == as.size()) alike[by].push_back(i);
		}
		for (const auto& [_, places] : alike) for (tid a : as) {
			const row t = at(a, places);
			if (constant(t[0])) named[{ f, places }].insert(t);
			else tuples[t].insert({ f, places });
		}
	}
	/// Do the variables of X differ, and does each stand in applications to all of X only?
	bool own(fid phi, const row& X) {
		const std::set<use>& us = tuples[X];
		return std::set<tid>(X.begin(), X.end()).size() == X.size()
			&& std::ranges::all_of(X, [&](tid c) {
				const vid v = g.t(c).a;
				return !outside.contains(v) && !op.hidden_in_leaf(phi, { v })
					&& std::ranges::all_of(stands[v], [&](const auto& s) {
						return std::ranges::any_of(us, [&](const use& u) {
							return u.first == g.t(s.first).a && at(s.first, u.second) == X
								&& std::ranges::find(u.second, s.second) != u.second.end();
						}); });
			});
	}
	/// The number of arguments of u.f at other places, but for one that is the same
	/// constant everywhere.
	size_t others(const use& u) {
		const auto& [f, places] = u;
		const std::vector<tid>& as = calls[f];
		size_t r = 0;
		for (size_t i = 0; i < g.vars[f].arity; ++i) {
			const tid c = g.t(as[0]).ch[i];
			r += std::ranges::find(places, i) == places.end()
				&& !(constant(c) && std::ranges::all_of(as, [&](tid a) {
					return g.t(a).ch[i] == c; }));
		}
		return r;
	}
	static size_t high(size_t x, size_t bits) {
		return bits < std::numeric_limits<size_t>::digits ? x >> bits : 0;
	}
	/// phi with fewer of the k arguments that u says, and that the functions have which
	/// share tuples with that one, directly or not.
	std::optional<fid> with_fewer(fid phi, const use& u, size_t k) {
		std::set<use> with{ u };
		bool all_own = true;
		for (size_t before = 0; before != with.size(); ) {
			before = with.size();
			for (const auto& [X, us] : tuples)
				if (std::ranges::any_of(us, [&](const use& w) { return with.contains(w); }))
				{
					all_own = all_own && own(phi, X);
					with.insert(us.begin(), us.end());
				}
		}
		tried.insert(with.begin(), with.end());
		if (!all_own) return std::nullopt;
		// the functions f(X, e), and the bitstrings in the place of X
		size_t n = 0;
		std::map<vid, const std::vector<size_t>*> places;
		std::map<row, size_t> C;
		for (const use& w : with) {
			const size_t r = others(w);
			// A saving requires n + 2^r < k. Test before shifting.
			if (r >= static_cast<size_t>(std::bit_width(k - n - 1))
				|| !places.emplace(w.first, &w.second).second) return std::nullopt;
			n += size_t(1) << r;
			for (const row& c : named[w]) C.try_emplace(c, C.size());
		}
		// In blocks of 2^n rows we need one for the patterns and ceil(|C| / 2^n)
		// for the named rows. Only the block count has to fit in a word.
		const size_t blocks = C.empty() ? 0 : 1 + high(C.size() - 1, n);
		const size_t extra = static_cast<size_t>(std::bit_width(blocks));
		if (extra >= k - n) return std::nullopt;
		const size_t m = n + extra;
		return g.over_terms(phi, once<tid>([&](tid x, auto& self) -> tid {
			const tnode& a = g.t(x);
			const auto p = a.k == tk::app ? places.find(a.a) : places.end();
			if (p == places.end()) return g.over(x, self);
			const auto c = C.find(at(x, *p->second));
			row to = each(a.ch, self);
			for (size_t j = 0; j < k; ++j)
				if (j >= m) to[(*p->second)[j]] = g.zero();
				else if (c != C.end())
					to[(*p->second)[j]] = high(c->second, j) & 1 ? g.one() : g.zero();
			return g.app(p->first, to);
		}));
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_OWN_H__
