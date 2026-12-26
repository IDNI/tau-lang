// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_inner.h
 * @brief Functions of functions over an atomless algebra: the arguments that all
 * of them have alike are left out.
 *
 * The functions A = bf[k]<B> are a Boolean algebra themselves. The linker writes
 * F(g) = h, with F:bf[m]<A>, as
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

#include "so_ops.h"

namespace idni::tau_lang::second_order {

struct inner_functions {
	inner_functions(ir& g, ops& op) : g(g), op(op) {}
	ir& g;
	ops& op;

	/// phi over A, or nullopt where it has not the form. Where no bound function is
	/// applied to a value of a function and z stays, the rules over B do as well.
	std::optional<fid> read(fid phi) {
		if (!g.C.atomless()) return std::nullopt;
		for (vid v : op.bound_in(phi)) if (g.is_fn(v)) functions.insert(v);
		// a name that is free too is one of two functions
		if (functions.empty() || op.meets(g.fv(phi), functions)
			|| op.hidden_in_leaf(phi, functions)
			|| std::ranges::any_of(functions, [this](vid f) {
				return g.vars[f].bool_coeffs || g.vars[f].letters; }))
					return std::nullopt;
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
		if (misfit || (!nested && op.meets(g.fv(r), places))) return std::nullopt;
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
