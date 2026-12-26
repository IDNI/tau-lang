// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file qlt_ba_hooks_ext.tmpl.h
 * @brief qlt's comparison hooks, reached by core through ba_wff_hooks.
 *
 * The canonical order of names is only for sorting. An atom whose truth
 * depends on the value of a name stays for elimination and solving.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_BA_HOOKS_EXT_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_BA_HOOKS_EXT_TMPL_H__

#include "boolean_algebras/ba_descriptor.h"

namespace idni::tau_lang {

/// The positive comparison a negated one `bf_n<op>` stands for (`!<` is
/// `>=`); any other @p op as is.
template<NodeType node>
static size_t qlt_positive_op(size_t op) {
	using tau = tree<node>;
	if (op == tau::bf_nlt)   return tau::bf_gteq;
	if (op == tau::bf_ngt)   return tau::bf_lteq;
	if (op == tau::bf_ngteq) return tau::bf_lt;
	if (op == tau::bf_nlteq) return tau::bf_gt;
	return op;
}

/// The point of a constant, including a named point. The type check
/// replaces a bare 0 or 1 by the corresponding rational. A typed 0 or 1
/// built inside the engine reads the same way.
template<NodeType node>
std::optional<qlt_rational> qlt_constant_side(const tree<node>& c) {
	using tau = tree<node>;
	if (c.is(tau::bf_f)) return qlt_rational(0, 1);
	if (c.is(tau::bf_t)) return qlt_rational(1, 1);
	if (!c.is_ba_constant()) return std::nullopt;
	auto v = c.get_ba_constant_shared();
	if (auto q = std::get_if<qlt>(v.get())) return q->value();
	return std::nullopt;
}

/// A bound for the numeric solver must have a known position.
template<NodeType node>
std::optional<qlt_rational> qlt_rational_of(const tree<node>& c) {
	auto p = qlt_constant_side<node>(c);
	if (p && p->is_sym()) return std::nullopt;
	return p;
}

/// A name compares only to itself until the model gives it a value.
template<NodeType node>
static std::optional<int> qlt_singleton_cmp(
	const tree<node>& c1, const tree<node>& c2)
{
	auto a = qlt_constant_side<node>(c1), b = qlt_constant_side<node>(c2);
	if (!a || !b) return std::nullopt;
	const auto cmp = qlt_sem_cmp(*a, *b);
	if (cmp == std::partial_ordering::unordered) return std::nullopt;
	return cmp < 0 ? -1 : cmp > 0 ? 1 : 0;
}

/// The same comparison in the hooks and under an assignment of points.
template<NodeType node>
static std::optional<bool> qlt_comparison(size_t op, const qlt_rational& a,
	const qlt_rational& b)
{
	using tau = tree<node>;
	const auto cmp = qlt_sem_cmp(a, b);
	if (cmp == std::partial_ordering::unordered) return std::nullopt;
	op = qlt_positive_op<node>(op);
	if (op == tau::bf_eq) return cmp == 0;
	if (op == tau::bf_neq) return cmp != 0;
	if (op == tau::bf_lt) return cmp < 0;
	if (op == tau::bf_lteq) return cmp <= 0;
	if (op == tau::bf_gt) return cmp > 0;
	if (op == tau::bf_gteq) return cmp >= 0;
	return std::nullopt;
}

template <typename... PackBAs>
struct ba_wff_hooks<qlt, node<PackBAs...>> {
	using node_t = node<PackBAs...>;
	using tau = tree<node_t>;

	// ch[0] holds the comparison. Each operand is wrapped in a bf.
	static tref eval(const tref* ch, tref r) {
		const auto& c = tau::get(ch[0]);
		const auto& lhs = c[0][0];
		const auto& rhs = c[1][0];
		const size_t tl = lhs.get_ba_type(), tr = rhs.get_ba_type();
		if (tl && tr && tl != tr) return nullptr;
		auto a = qlt_constant_side<node_t>(lhs);
		auto b = qlt_constant_side<node_t>(rhs);
		if (!a || !b) return nullptr;
		auto v = qlt_comparison<node_t>(c.value.get_nt(), *a, *b);
		if (!v) return nullptr;
		return tau::get(*v ? tau::_T() : tau::_F(), r);
	}

	static tref wff_lt(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_nlt(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_lteq(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_nlteq(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_gt(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_ngt(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_gteq(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_ngteq(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_eq(const tref* ch, tref r) { return eval(ch, r); }
	static tref wff_neq(const tref* ch, tref r) { return eval(ch, r); }
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__QLT__QLT_BA_HOOKS_EXT_TMPL_H__
