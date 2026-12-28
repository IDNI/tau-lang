// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_inner.h
 * @brief Common arguments of functions of functions.
 *
 * The functions A = bf<B>[k->1] form a Boolean algebra. The linker writes
 * F(g) = h, with F:bf<A>[m->1], as
 *
 *   all z F(g(z), z) = h(z),        F of m + k arguments, z of k.
 *
 * Over A this is F(g) = h again, for a function F of m arguments and elements g
 * and h: 2^k times fewer coefficients.
 *
 * THE FORM. In every atom with a bound function each of them has the tuple z at its
 * last k places, and z is bound right there, by `all` in front of t = 0 and by `ex`
 * in front of t != 0. Then t(z) is an element of A, and
 *
 *   all z t(z) = 0  iff  t = 0 in A,      ex z t(z) != 0  iff  t != 0 in A.
 *
 * No other variable over B may be bound around such an atom. The elements of B are
 * the constant functions among those of A, and the operations of A do not say which
 * these are: `all g ex x all z g(z) = x` is false, and over A it would be true.
 *
 * ASKED OVER B. Where B is atomless, so is A, and a formula over A is asked over B with
 * the same answer. Over a finite B it is not: over bv[1], "some g is neither 0 nor 1"
 * is true of functions and false of elements.
 *
 * z ITSELF is a free element of A, and h(z), with h free, is h applied to it. In the
 * answer z is bound again as it was, so no quantifier may stand over a term with z
 * there: `ex x` over A is no `ex x` below `all z`.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_INNER_H__
#define __IDNI__TAU__SECOND_ORDER__SO_INNER_H__

#include <bit>
#include "so_ops.h"

namespace idni::tau_lang::second_order {

struct inner_functions {
	inner_functions(ir& g, ops& op) : g(g), op(op) {}
	ir& g;
	ops& op;
	bool capped = false; ///< the result is already over the original algebra

	/// phi over A, or nullopt where it has not the form. Where no bound function is
	/// applied to a value of a function and z stays, the rules over B do as well.
	std::optional<fid> read(fid phi) {
		if (!g.C.atomless() && !g.C.bits()) return std::nullopt;
		for (vid v : op.bound_in(phi)) if (g.is_fn(v)) functions.insert(v);
		if (functions.empty()) return std::nullopt;
		const bool crisp = g.vars[*functions.begin()].bool_coeffs;
		capped = crisp || !g.C.atomless();
		// a name that is free too is one of two functions
		if (op.meets(g.fv(phi), functions)
			|| op.hidden_in_leaf(phi, functions)
			|| std::ranges::any_of(functions, [&](vid f) {
				return g.vars[f].bool_coeffs != crisp || g.vars[f].letters; }))
					return std::nullopt;
		// Even a single row of each head needs one position per head.
		if (capped && std::ranges::any_of(functions, [&](vid f) {
			return g.vars[f].arity <= functions.size(); })) return std::nullopt;
		const fid r = once<fid>([this](fid x, auto& self) -> fid {
			const fnode& n = g.f(x);
			if (misfit || !holds_function(x)) return x;
			if (!n.binds()) {
				misfit = n.is_atom();
				return g.over(x, self, misfit);
			}
			vids fs, zs;
			for (vid v : n.vars) (g.is_fn(v) ? fs : zs).push_back(v);
			fid body = n.ch[0];
			if (zs.empty()) body = self(body);
			else if (g.f(body).k == (n.k == fk::all ? fk::eq0 : fk::ne0))
				body = atom(body, zs);
			else misfit = true;
			// the arities are known when the body is read
			return misfit ? x : g.quant(n.k, each(fs, [this](vid f) {
				return shorter(f); }), body);
		})(op.narrowed(phi, ops::scopes::own));
		if (misfit) return std::nullopt;
		if (capped) return fewer(r);
		if (!nested && op.meets(g.fv(r), places)) return std::nullopt;
		return r;
	}
	/// The answer x over B, or nullopt where a quantifier is left over a term with z.
	std::optional<fid> back(fid x) {
		bool bound = false;
		const fid r = once<fid>([&](fid y, auto& self) -> fid {
			const fnode& n = g.f(y);
			if (bound || !op.meets(g.fv(y), places)) return y;
			bound = n.binds();
			return n.is_atom() ? g.quant(n.k == fk::eq0 ? fk::all : fk::ex, places, y)
				: g.over(y, self, bound);
		})(x);
		return bound ? std::nullopt : std::optional<fid>(r);
	}

private:
	vidset functions{};           ///< bound in the formula
	bool misfit = false;          ///< it has not the form, and what is made is void
	bool nested = false;          ///< one is applied to a value of a function
	vids places{};                ///< z, one tuple for all atoms
	std::map<vid, vid> without{}; ///< a function without its last arguments

	/// Keep the named projections and one more position per independent row.
	/// Zero tests cannot distinguish larger cells after the remaining splits.
	std::optional<fid> fewer(fid phi) {
		vids tail;
		for (vid v : places) if (g.mentions(phi, v)) tail.push_back(v);
		size_t spare = places.size() - tail.size();
		for (const auto& [_, f] : without) {
			const unsigned k = g.vars[f].arity;
			if (!spare || k >= static_cast<unsigned>(std::bit_width(spare - 1)))
				return std::nullopt;
			spare -= size_t(1) << k;
		}
		if (!spare || without.empty()) return std::nullopt;
		for (vid v : places) if (!g.mentions(phi, v) && tail.size() < places.size() - spare)
			tail.push_back(v);
		std::map<vid, vid> heads;
		for (const auto& [_, f] : without) {
			const vid h = heads[f] = g.again(f);
			g.vars[h].arity += static_cast<unsigned>(tail.size());
		}
		auto append = once<tid>([&](tid x, auto& self) -> tid {
			const tnode& n = g.t(x);
			if (n.k != tk::app || !heads.contains(n.a)) return g.over(x, self);
			auto args = each(n.ch, self);
			for (vid v : tail) args.push_back(g.var(v));
			return g.app(heads.at(n.a), std::move(args));
		});
		return once<fid>([&](fid x, auto& self) -> fid {
			const auto& n = g.f(x);
			if (n.binds()) return g.quant(n.k, each(n.vars, [&](vid v) {
				return heads.contains(v) ? heads.at(v) : v; }), self(n.ch[0]));
			if (!n.is_atom()) return g.over(x, self);
			return g.quant(n.k == fk::eq0 ? fk::all : fk::ex, tail,
				g.atom(n.k, append(n.a)));
		})(phi);
	}

	bool holds_function(fid x) {
		return op.meets(g.fv(x), functions)
			|| std::ranges::any_of(op.bound_in(x), [this](vid v) {
				return functions.contains(v); });
	}
	/// The atom x, which holds a bound function, without its variables @p z.
	fid atom(fid x, const vids& z) {
		const fnode& n = g.f(x);
		if (places.empty()) places = each(z, [this](vid v) { return g.again(v); });
		auto last = [&](tid a) {
			const std::span<const tid> at(g.t(a).ch);
			return at.last(std::min(z.size(), at.size()));
		};
		const std::vector<tid> applied = op.apps_of(n.a, functions);
		if (applied.empty()) { misfit = true; return x; }
		const auto at = last(applied[0]);
		misfit = z.size() != places.size() || op.hidden_in_leaf(n.a, z)
			|| !std::ranges::is_permutation(at,
				each(z, [this](vid v) { return g.var(v); }))
			|| !std::ranges::all_of(applied, [&](tid a) {
				return std::ranges::equal(last(a), at); });
		if (misfit) return x;
		substitution s;
		for (size_t i = 0; i < at.size(); ++i) s.vars[g.t(at[i]).a] = g.var(places[i]);
		const tid t = once<tid>([&](tid y, auto& self) -> tid {
			const tnode& m = g.t(y);
			if (m.k != tk::app || !functions.contains(m.a)) return g.over(y, self);
			const std::vector<tid> rest(m.ch.begin(), m.ch.end() - std::ssize(z));
			nested = nested || std::ranges::any_of(rest, [&](tid c) {
				return !op.apps(c).empty(); });
			// first: the variables are numbered in the order they are made
			const vid f = shorter(m.a);
			return g.app(f, each(rest, self));
		})(n.a);
		return g.atom(n.k, op.replaced(t, s));
	}
	vid shorter(vid f) {
		const auto [it, fresh] = without.try_emplace(f);
		if (fresh) {
			it->second = g.again(f);
			g.vars[it->second].arity -= static_cast<unsigned>(places.size());
		}
		return it->second;
	}
};

} // namespace idni::tau_lang::second_order

#endif // __IDNI__TAU__SECOND_ORDER__SO_INNER_H__
