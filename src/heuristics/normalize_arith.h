// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file normalize_arith.h
 * @brief NORMALIZE_ARITH: the one spelling of a term of an arithmetic type.
 *
 * An ARITHMETIC TYPE of width n is one whose values are the integers
 * 0 .. 2^n - 1 under arithmetic modulo 2^n (`pack_modular_width`). Its terms
 * are read as ARITHMETIC FORMS: monomials with coefficients modulo 2^n plus a
 * constant, every coefficient nonzero. A form is read through `+`, `-`, `*`,
 * `<<` by a constant and the complement `f'`, read as `-f - 1`; everything
 * else is an ATOM of the form: a variable, a Boolean term, an opaque operator
 * (`/ % >> min max`, `<<` by a non-constant, a reference, a functional
 * quantifier), a cast, an unreadable constant, and a sum that is a factor of
 * a product. Monomials and the atoms in a monomial follow the content order
 * (`subtree_less`).
 */

#ifndef __IDNI__TAU__NORMALIZE_ARITH_H__
#define __IDNI__TAU__NORMALIZE_ARITH_H__

#include <optional>
#include <span>
#include <vector>

#include "tau_tree.h"
#include "heuristics/modular_word.h"

namespace idni::tau_lang {

/// A product of atoms in content order; a repeated atom repeats.
using arith_monomial = std::vector<tref>;

/// A monomial of an arithmetic form with its coefficient.
struct arith_summand {
	arith_monomial m;
	modular_word c;
};

/// An arithmetic form: its summands in content order of their monomials,
/// each coefficient nonzero, and the constant, all of one width.
struct arith_form {
	std::vector<arith_summand> terms;
	modular_word constant;
	explicit arith_form(modular_word c) : constant(std::move(c)) {}
	/// The atoms, for a garbage-collected cache holding the form.
	void for_each_tref(auto&& f) const {
		for (const arith_summand& s : terms) for (tref a : s.m) f(a);
	}
};

/// A form summed into a sum, subtracted when `minus`.
struct arith_signed_form {
	const arith_form* f;
	bool minus;
};

/// @p f times @p k; a summand whose coefficient vanishes drops.
inline arith_form arith_form_scaled(const arith_form& f,
	const modular_word& k);

/// The sum of the nonempty @p parts, of one width: their summands gathered,
/// sorted once and merged, so a chain of k summands costs k log k.
template <NodeType node>
arith_form arith_form_sum(std::span<const arith_signed_form> parts);

/// Is @p nt, the operator under a `bf` node, one a form reads through: `+`,
/// `-`, `*`, the complement bridge `'` and `<<`? A product of two forms that
/// are no single monomial, and a `<<` by an amount that is no constant, are
/// atoms of the form nonetheless.
template <NodeType node>
bool is_arith_form_operator(size_t nt);

/// Is @p nt, the operator under a `bf` node, Boolean: `&`, `|`, `^` and
/// their negated forms? Its term is one atom of the form holding it.
template <NodeType node>
bool is_arith_boolean_operator(size_t nt);

/**
 * @brief The lone-term spelling of the form @p f of @p type, as
 * `normalize_arith` spells a form (below); its atoms are taken as they are.
 * Every node is built through the construction hooks.
 */
template <NodeType node>
tref arith_form_term(const arith_form& f, size_t type);

/// The operator and the operands of a lattice term `min(a, b)` or
/// `max(a, b)`, each operand without its right sibling, so that equal
/// operands are one node.
struct arith_lattice {
	bool is_min;
	tref a, b;
	/// Is @p s, without a right sibling, one of the operands?
	bool holds(tref s) const { return s == a || s == b; }
	/// Are the operands those of @p o, up to their order?
	bool same_operands(const arith_lattice& o) const {
		return (a == o.a && b == o.b) || (a == o.b && b == o.a);
	}
};

/// The lattice term @p t of @p type read as such; nullopt for any other
/// term.
template <NodeType node>
std::optional<arith_lattice> arith_lattice_of(tref t, size_t type);

/// The memo of a caller that keeps none: every call computes.
struct normalize_arith_no_memo {
	tref operator()(tref, const auto& compute) const { return compute(); }
};

/**
 * @brief The lone-term spelling of the term @p t of an arithmetic type.
 *
 * One bottom-up pass over @p t, each node once: a node's form is read from
 * its children's forms, a `+`/`-` chain's from all its summands' at once,
 * an atom's arguments are spelled as lone terms first
 * and a maximal Boolean term — one not below a Boolean operator — is then
 * keyed by @p simplify_boolean as a whole. LATTICE PAIRS rewrites a form
 * before it is spelled: while it holds, as monomials of one atom, both
 * `max(a, b)` and `min(a, b)`, operands up to their order, every
 * `k * max(a, b)` becomes `k * (AF(a) + AF(b) - min(a, b))`, which it is
 * under any wrap; a node's form for its parents stays as read. The form
 * is spelled
 * - `-m - 1`, `m` a single atom, as `m'`;
 * - otherwise the monomials with coefficient `c <= 2^(n-1)` added in content
 *   order, then those above subtracted as `(2^n - c) * m`, then the constant,
 *   added when `<= 2^(n-1)`, subtracted as `2^n - c` above, omitted when `0`;
 * - when no monomial is added, the constant leads as its value and every
 *   monomial is subtracted after it: in `bv[8]`, `-x` is `0 - x`;
 * - a form with no monomial as its constant;
 * - a monomial as `c * m1 * ... * mk`, the coefficient first, `1 *` omitted.
 * Every node is built through the construction hooks.
 *
 * A term of width 1, at the root or below a wider term, has no form: its `+`
 * and `-` become `^` and its `*` becomes `&`, which they are modulo 2, in one
 * pass over its nodes of that type, and the term, now Boolean, goes to
 * @p simplify_boolean whole; every other operator stays. A term of any other
 * type comes back as it is.
 *
 * @param t A `bf` term in the plain regime: no stored BDD below it.
 * @param simplify_boolean `tref(tref)`, the caller's Boolean term simplifier.
 * @param memo `tref(tref t, const auto& compute)`: the result for @p t, from
 * a cache or from `compute()`. It is keyed by the term alone, so one memo
 * serves one @p simplify_boolean.
 * @return The spelling of @p t, without a right sibling.
 */
template <NodeType node, typename SimplifyBoolean,
	typename Memo = normalize_arith_no_memo>
tref normalize_arith(tref t, const SimplifyBoolean& simplify_boolean,
	const Memo& memo = {});

/**
 * @brief AF(@p t), the arithmetic form `normalize_arith` spells: the same
 * pass, so its atoms are spelled and its Boolean atoms keyed by
 * @p simplify_boolean as in the spelling.
 *
 * @param t A `bf` term in the plain regime whose type has modular width at
 * least 2.
 */
template <NodeType node, typename SimplifyBoolean>
arith_form normalize_arith_form(tref t,
	const SimplifyBoolean& simplify_boolean);

/// What `normalize_arith_equation` makes of an equation.
struct arith_equation {
	/// The spelled sides; nullptr when the equation is decided.
	tref lhs = nullptr, rhs = nullptr;
	/// Whether the equation holds, when its spelling decides it.
	std::optional<bool> holds;
	/// The equation is the order literal `¬(lhs < rhs)`.
	bool order = false;
};

/**
 * @brief The spelling of the equation `l = r` of an arithmetic type of width
 * n at least 2.
 *
 * PIN: when one side is a lone variable `v` (a cast of one is not) that is
 * not free in the other side, `v` goes left and the other side gets the
 * lone-term spelling; of two lone variables the smaller in content order
 * goes left. Otherwise the form `p = AF(l) - AF(r)` with constant `c`:
 * - LATTICE EQUATIONS, on `p` up to its sign, `k` and `d` constants:
 *   `max(s, t) - min(s, t)` is `s = t`; `min(s, k) - d` is false for
 *   `d > k`, `s = d` for `d < k`, true for `d = k = 0`; `max(s, k) - d` is
 *   false for `d < k`, `s = d` for `d > k`, true for `d = k = 2^n - 1`;
 *   then `±(μ - AF(s))`, `μ` a monomial `min(s, t)` or `max(s, t)` and `s`
 *   either operand, is the order literal `¬(t < s)` for `min`, `¬(s < t)`
 *   for `max` (`order`);
 * - LATTICE PAIRS, as in `normalize_arith`;
 * - SIGN: the first monomial of `p` whose coefficient is not `2^(n-1)`
 *   decides: a coefficient above `2^(n-1)` makes `p` into `-p`;
 * - VALUATION: a `c` with fewer trailing zero bits than every coefficient
 *   decides the equation false; a form with no monomial decides by `c`;
 * - TWO SIDES: a monomial with coefficient `<= 2^(n-1)` goes left with it,
 *   one above goes right with `2^n - c`, the constant goes right as `-c`,
 *   each side spelled as a lone term, an empty side `0`.
 * In `bv[8]`, `i + 1 = o` is `o = i + 1`, `x - y = 3` is `x = y + 3` and
 * `2 * x = 1` is false.
 *
 * Of a type of any other width each side gets `normalize_arith` alone.
 *
 * @param l, r `bf` terms of one type in the plain regime.
 * @param simplify_boolean, memo As for `normalize_arith`; @p memo serves the
 * lone-term spellings.
 */
template <NodeType node, typename SimplifyBoolean,
	typename Memo = normalize_arith_no_memo>
arith_equation normalize_arith_equation(tref l, tref r,
	const SimplifyBoolean& simplify_boolean, const Memo& memo = {});

} // namespace idni::tau_lang

#include "normalize_arith.tmpl.h"

#endif // __IDNI__TAU__NORMALIZE_ARITH_H__
