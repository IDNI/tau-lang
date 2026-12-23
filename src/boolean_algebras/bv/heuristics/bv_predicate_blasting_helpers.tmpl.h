// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_PREDICATE_BLASTING_HELPERS_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_PREDICATE_BLASTING_HELPERS_TMPL_H__

#include <bit>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "bv_predicate_blasting"


namespace idni::tau_lang {

/**
 * @brief @p t as a typed bitvector constant: itself when it is one, the
 * all-ones or zero constant of its type when the hooks spell it `1` or `0`
 * (bf_t, bf_f), else nullptr.
 *
 * The hooks write the all-ones value of a bv type as bf_t, so a test of
 * is_ba_constant alone takes `x / {7}:bv[3]` for a division by a variable.
 */
template <NodeType node>
static tref as_bv_constant(tref t) {
	using tau = tree<node>;
	const tref tt = tau::trim(t);
	const auto& n = tau::get(tt);
	if (n.is_ba_constant())
		return is_bv_constant<node>(tt) ? t : nullptr;
	if (!n.is(tau::bf_t) && !n.is(tau::bf_f)) return nullptr;
	const size_t type_id = tau::get(t).get_ba_type();
	if (!is_bv_type_family<node>(type_id)) return nullptr;
	auto width = get_bv_width<node>(get_ba_type_tree<node>(type_id));
	if (!width.has_value())
		return note_pending_failure(std::move(width)), nullptr;
	// with the hooks on the constant would fold back to bf_t; with them
	// off the bf node takes no type from its child, so it is typed here
	use_hooks_guard<node> raw(false);
	typename node::constant value = { n.is(tau::bf_t)
		? make_bitvector_top_elem(width.value())
		: make_bitvector_bottom_elem(width.value()) };
	return tau::get_typed(tau::bf,
		tau::get_ba_constant(value, type_id), type_id);
}


/**
 * @brief Creates a rewriter rule from a head and body term.
 * @tparam node Node type
 * @param head The head of the rule
 * @param body The body of the rule
 * @return The constructed rewriter rule
 */
template<NodeType node>
inline static rewriter::rule make_rule(tref head, tref body) {
	using tau = tree<node>;

	return rewriter::rule(tau::geth(head), tau::geth(body));
}

/**
 * @brief Creates a recurrence relation (rr) from rules and a main formula.
 * @tparam node Node type
 * @param rules The rules, each defining one recurrence relation
 * @param main The main formula, usually a call of a rule's head
 * @return The constructed recurrence relation
 */
template<NodeType node>
static rr<node> make_rr(const rewriter::rules& rules, tref main) {
	using tau = tree<node>;

	return rr<node>{rules, tau::geth(main)};
}

/**
 * @brief Rewrites @p call with the single rule @p rule.
 * @tparam node Node type
 * @param rule The rule defining the recurrence @p call names
 * @param call A call of the rule's head
 * @return The rewritten term, or the report of the failed rewrite
 */
template<NodeType node>
static result<tref> apply_rule(const rewriter::rule& rule, tref call) {
	return expand_calls<node>(make_rr<node>({ rule }, call));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_PREDICATE_BLASTING_HELPERS_TMPL_H__
