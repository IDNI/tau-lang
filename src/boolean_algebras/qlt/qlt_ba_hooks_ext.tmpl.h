// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_ba_hooks_ext.tmpl.h
 * @brief qlt's comparison hooks, reached by core through ba_wff_hooks.
 *
 * qlt is a dense linear order, so a comparison of two ground constants decides
 * outright (every point of one side below every point of the other); anything
 * else stays an atom for the QE and solver path, which core does by passing
 * the node through unchanged. A qlt value is one rational, and the typed 0
 * and 1 are the rationals 0 and 1 (the type check turns a bare 0 or 1 into
 * `{0}:qlt` and `{1}:qlt`; a typed 0 or 1 built inside reads the same).
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_BA_HOOKS_EXT_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_BA_HOOKS_EXT_TMPL_H__

#include "boolean_algebras/ba_descriptor.h"

namespace idni::tau_lang {

/**
 * @brief The rational of a qlt constant, or of the typed 0 (`bf_f`) or 1
 * (`bf_t`), which are the rationals 0 and 1; nullopt for anything else, a
 * named point included.
 */
template<NodeType node>
static std::optional<qlt_rational> qlt_rational_of(const tree<node>& c) {
	using tau = tree<node>;
	if (c.is(tau::bf_f)) return qlt_rational(0, 1);
	if (c.is(tau::bf_t)) return qlt_rational(1, 1);
	if (!c.is_ba_constant()) return std::nullopt;
	auto v = c.get_ba_constant();
	if (!std::holds_alternative<qlt>(v)) return std::nullopt;
	return qlt_point_of(std::get<qlt>(v));
}

/**
 * @brief Compare two qlt constants: -1/0/+1, or nullopt if either side is
 * not a known rational (see qlt_rational_of), except that a named point is
 * equal to itself.
 */
template<NodeType node>
static std::optional<int> qlt_singleton_cmp(
	const tree<node>& c1, const tree<node>& c2)
{
	auto x1 = qlt_rational_of<node>(c1);
	auto x2 = qlt_rational_of<node>(c2);
	if (!x1 || !x2) {
		// a named point is equal to itself, whatever its value
		if (c1.is_ba_constant() && c2.is_ba_constant()
			&& c1.get_ba_constant() == c2.get_ba_constant())
		{
			auto v = c1.get_ba_constant();
			if (std::holds_alternative<qlt>(v)) {
				const auto& ps = std::get<qlt>(v).pieces;
				if (ps.size() == 1 && ps[0].lo == ps[0].hi
					&& ps[0].lo.bound == qlt_bound::CLOSED)
					return 0;
			}
		}
		return {};
	}
	if (*x1 < *x2) return -1;
	if (*x1 > *x2) return +1;
	return 0;
}

/**
 * @brief One side of an order comparison: the typed 0 (`end` -1, below every
 * point), the typed 1 (`end` 1, above every point), or a set of points
 * (`end` 0), a variable being the set holding its point.
 */
struct qlt_order_side {
	/// -1 for the typed 0, 1 for the typed 1, 0 for a set of points.
	int end = 0;
	/// The points when `end` is 0; unused otherwise.
	qlt points;
};

/**
 * @brief `a < b` (@p strict) or `a <= b` between two sides: every point of
 * @p a is below (at most) every point of @p b, so an empty side makes it
 * true. nullopt when a side is inexact, when the pieces of a side have no
 * known order (qlt_pieces_unordered: its outermost pieces need not hold its
 * least and greatest points), when an end needed is a named endpoint or when
 * the two ends do not compare.
 */
inline std::optional<bool> qlt_order_holds(const qlt_order_side& a,
	const qlt_order_side& b, bool strict)
{
	if (a.end == -1 || b.end == 1)
		return !(strict && a.end == b.end);
	if (a.end == 1) return b.end == 0 && b.points.is_empty();
	if (b.end == -1) return a.points.is_empty();
	if (a.points.is_empty() || b.points.is_empty()) return true;
	if (a.points.inexact || b.points.inexact
		|| qlt_pieces_unordered(a.points)
		|| qlt_pieces_unordered(b.points)) return std::nullopt;
	const qlt_endpoint& hi = a.points.pieces.back().hi;
	const qlt_endpoint& lo = b.points.pieces.front().lo;
	if (hi.val.is_sym() || lo.val.is_sym()) return std::nullopt;
	const auto c = qlt_sem_cmp(hi.val, lo.val);
	if (c == std::partial_ordering::less) return true;
	if (c == std::partial_ordering::greater) return false;
	if (c != std::partial_ordering::equivalent) return std::nullopt;
	return !strict || hi.bound == qlt_bound::OPEN
		|| lo.bound == qlt_bound::OPEN;
}

/**
 * @brief The side a constant, or the typed 0 or 1 (the rationals 0 and 1),
 * gives a comparison; nullopt for anything else or an inexact constant.
 */
template<NodeType node>
static std::optional<qlt_order_side> qlt_constant_side(const tree<node>& c) {
	using tau = tree<node>;
	if (c.is(tau::bf_f) || c.is(tau::bf_t)) {
		const qlt_rational v(c.is(tau::bf_t) ? 1 : 0, 1);
		return qlt_order_side{ 0, qlt{ { { { v, qlt_bound::CLOSED },
			{ v, qlt_bound::CLOSED } } } } };
	}
	if (!c.is_ba_constant()) return std::nullopt;
	auto v = c.get_ba_constant();
	if (!std::holds_alternative<qlt>(v)) return std::nullopt;
	const qlt& q = std::get<qlt>(v);
	if (q.inexact) return std::nullopt;
	return qlt_order_side{ 0, q };
}

// Defined in qlt_qe.tmpl.h, which the descriptor includes after this file.
/// The truth of comparison @p op between ground @p lhs and @p rhs over named
/// endpoints when it holds wherever the names lie; nullopt otherwise.
template<NodeType node>
static std::optional<bool> qlt_named_ground_truth(size_t op, tref lhs,
	tref rhs);

/**
 * @brief qlt's comparison hooks. Each `wff_*` member takes the children @p ch
 * of the comparison node @p r and returns its T/F replacement, or nullptr to
 * decline and leave the atom to the generic path.
 */
template <typename... PackBAs>
struct ba_wff_hooks<qlt, node<PackBAs...>> {
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;

	// ch[0] is the bf_<op> node; [i][0] is the i-th raw operand, matching
	// what core's own arg1/arg2 helpers read. arg1_hook returns the left
	// operand, arg2_hook the right one.
	static const tree<node_t>& arg1_hook(const tref* ch) {
		return tau::get(ch[0])[0][0];
	}
	static const tree<node_t>& arg2_hook(const tref* ch) {
		return tau::get(ch[0])[1][0];
	}

	/**
	 * @brief Wrap a decided comparison as T/F, or decline it.
	 *
	 * Declines when the operands carry different non-zero types, which is
	 * what core's _T/_F do by passing the node through instead.
	 */
	static tref decide(const tref* ch, tref r, bool value) {
		const size_t tl = arg1_hook(ch).get_ba_type();
		const size_t tr = arg2_hook(ch).get_ba_type();
		if (tl != tr && tl && tr) return nullptr;
		return tau::get(value ? tau::_T() : tau::_F(), r);
	}

	/**
	 * @brief A comparison of terms without variables that hold named
	 * endpoints, decided when it has the same truth wherever the names lie.
	 */
	static tref named(const tref* ch, tref r) {
		const auto& c = tau::get(ch[0]);
		auto h = qlt_named_ground_truth<node_t>(
			static_cast<size_t>(c.value.nt), c.first(), c.second());
		if (!h) return nullptr;
		return decide(ch, r, *h);
	}

	// `lhs < rhs` (strict) or `lhs <= rhs`, with the sides swapped for
	// > and >= and the verdict negated for the n-forms. Tries `named` first;
	// nullptr when a side is not a constant or an end, or the order of the
	// two sides is undetermined.
	static tref eval(const tref* ch, tref r, bool swap, bool strict,
		bool negate)
	{
		if (tref d = named(ch, r)) return d;
		auto a = qlt_constant_side<node_t>(arg1_hook(ch));
		auto b = qlt_constant_side<node_t>(arg2_hook(ch));
		if (!a || !b) return nullptr;
		auto h = swap ? qlt_order_holds(*b, *a, strict)
			: qlt_order_holds(*a, *b, strict);
		if (!h) return nullptr;
		return decide(ch, r, *h != negate);
	}

	/// Decides `a < b`; see eval.
	static tref wff_lt(const tref* ch, tref r) {
		return eval(ch, r, false, true, false);
	}
	/// Decides `a !< b`; see eval.
	static tref wff_nlt(const tref* ch, tref r) {
		return eval(ch, r, false, true, true);
	}
	/// Decides `a <= b`; see eval.
	static tref wff_lteq(const tref* ch, tref r) {
		return eval(ch, r, false, false, false);
	}
	/// Decides `a !<= b`; see eval.
	static tref wff_nlteq(const tref* ch, tref r) {
		return eval(ch, r, false, false, true);
	}
	/// Decides `a > b`; see eval.
	static tref wff_gt(const tref* ch, tref r) {
		return eval(ch, r, true, true, false);
	}
	/// Decides `a !> b`; see eval.
	static tref wff_ngt(const tref* ch, tref r) {
		return eval(ch, r, true, true, true);
	}
	/// Decides `a >= b`; see eval.
	static tref wff_gteq(const tref* ch, tref r) {
		return eval(ch, r, true, false, false);
	}
	/// Decides `a !>= b`; see eval.
	static tref wff_ngteq(const tref* ch, tref r) {
		return eval(ch, r, true, false, true);
	}

	/**
	 * @brief `a = b` (@p is_eq) or `a != b` between two constants: decided
	 * for two known rationals, and over named points when it holds
	 * wherever the names lie; nullptr otherwise. A variable against the
	 * typed 0 or 1 stays: they are rationals.
	 */
	static tref eq(const tref* ch, tref r, bool is_eq) {
		if (tref d = named(ch, r)) return d;
		auto a = qlt_rational_of<node_t>(arg1_hook(ch));
		auto b = qlt_rational_of<node_t>(arg2_hook(ch));
		if (!a || !b) return nullptr;
		return decide(ch, r, (*a == *b) == is_eq);
	}
	/// Decides `a = b`; see eq.
	static tref wff_eq(const tref* ch, tref r) { return eq(ch, r, true); }
	/// Decides `a != b`; see eq.
	static tref wff_neq(const tref* ch, tref r) { return eq(ch, r, false); }
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_BA_HOOKS_EXT_TMPL_H__
