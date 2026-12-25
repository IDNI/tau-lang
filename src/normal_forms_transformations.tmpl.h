// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NORMAL_FORMS_TRANSFORMATIONS_TMPL_H__
#define __IDNI__TAU__NORMAL_FORMS_TRANSFORMATIONS_TMPL_H__

#include "normal_forms_transformations.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normal_forms"

/** @internal @copydoc unequal_to_not_equal @endinternal */
template <NodeType node>
tref unequal_to_not_equal(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "unequal_to_not_equal/fm: " << LOG_FM(fm);
	auto neq_to_not_eq = [](tref n) {
		//$X != 0 ::= !($X = 0)
		if (is<node>(n, tau::bf_neq)) {
			return tau::trim(tau::build_wff_neg(
				tau::build_bf_eq(
					tau::get(n).first(),
					tau::get(n).second())));
		}
		return n;
	};
	tref result = pre_order<node>(fm)
				.apply_unique(neq_to_not_eq, while_is_formula<node>);
	LOG_TRACE << "unequal_to_not_equal/result: " << LOG_FM(result);
	return result;
}

/** @internal @copydoc order_atoms_to_literals @endinternal */
template <NodeType node>
tref order_atoms_to_literals(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "order_atoms_to_literals/fm: " << LOG_FM(fm);
	auto to_literal = [](tref n) {
		if (!tau::get(n).is(tau::wff)) return n;
		const tau& c = tau::get(n)[0];
		switch (c.value.nt) {
		case tau::bf_nlt: return tau::build_wff_neg(
			tau::build_bf_lt(c.first(), c.second()));
		case tau::bf_nlteq: return tau::build_wff_neg(
			tau::build_bf_lteq(c.first(), c.second()));
		case tau::bf_gt: return tau::build_bf_lt(c.second(), c.first());
		case tau::bf_gteq: return tau::build_bf_lteq(c.second(), c.first());
		case tau::bf_ngt: return tau::build_wff_neg(
			tau::build_bf_lt(c.second(), c.first()));
		case tau::bf_ngteq: return tau::build_wff_neg(
			tau::build_bf_lteq(c.second(), c.first()));
		default: return n;
		}
	};
	tref result = pre_order<node>(fm)
				.apply_unique(to_literal, while_is_formula<node>);
	LOG_TRACE << "order_atoms_to_literals/result: " << LOG_FM(result);
	return result;
}

// Convert X =(!=) Y to X + Y =(!=) 0
/** @internal @copydoc norm_equation @endinternal */
template<NodeType node>
tref norm_equation(tref eq) {
	using tau = tree<node>;
	tau e = tau::get(eq);
	// TODO (MEDIUM) check if the equation already equals/not equals 0, in which
	// case we don't need to transform it
	// Points of an order that is no Boolean algebra (qlt) have no xor.
	if ((e.child_is(tau::bf_eq) || e.child_is(tau::bf_neq))
		&& pack_type_is_non_aba_omcat<node>(
			tau::get(e[0].first()).get_ba_type())) return eq;
	if (e.child_is(tau::bf_eq)) {
		return tau::build_bf_eq_0(tau::build_bf_xor(e[0].first(), e[0].second()));
	} else if (e.child_is(tau::bf_neq)) {
		return tau::build_bf_neq_0(tau::build_bf_xor(e[0].first(), e[0].second()));
	} else return eq;
}


// Convert all occurrences of X =(!=) Y to X + Y =(!=) 0 in fm
/** @internal @copydoc norm_all_equations @endinternal */
template <NodeType node>
tref norm_all_equations (tref fm) {
	return pre_order<node>(fm).apply_unique(norm_equation<node>,
						while_is_formula<node>);
}


/**
 * @internal
 * @brief Normalizes a trimmed (unwrapped) equation or disequality to the form `(X XOR Y) (!)= 0`.
 *
 * Unlike `norm_equation`, the input is not wrapped in `wff`.
 * @tparam node Tree node type.
 * @param eq Trimmed equation node (`bf_eq` or `bf_neq`).
 * @return Normalized equation with XOR of operands compared to zero, trimmed
 * of its `wff` wrapper, or @p eq unchanged when it is neither.
 * @endinternal
 */
// Convert X =(!=) Y to X + Y =(!=) 0
template<NodeType node>
tref norm_trimmed_equation(tref eq) {
	using tau = tree<node>;
	tau e = tau::get(eq);
	// Points of an order that is no Boolean algebra (qlt) have no xor.
	if ((e.is(tau::bf_eq) || e.is(tau::bf_neq))
		&& pack_type_is_non_aba_omcat<node>(
			tau::get(e.first()).get_ba_type())) return eq;
	if (e.is(tau::bf_eq)) {
		return tau::trim(tau::build_bf_eq_0(tau::build_bf_xor(e.first(), e.second())));
	} else if (e.is(tau::bf_neq)) {
		return tau::trim(tau::build_bf_neq_0(tau::build_bf_xor(e.first(), e.second())));
	} else return eq;
}

// -----------------------------------------------------------------------------

/** @internal @copydoc apply_xor_def @endinternal */
template<NodeType node>
tref apply_xor_def(tref fm) {
	using tau = tree<node>;
	tau t = tau::get(fm);
	if (t.child_is(tau::bf_xor)) {
		return tau::build_bf_or(
			tau::build_bf_and(t[0].first(),
					tau::build_bf_neg(t[0].second())),
			tau::build_bf_and(tau::build_bf_neg(t[0].first()),
					t[0].second()));
	}
	return fm;
}


/** @internal @copydoc apply_xor_def_cnf @endinternal */
template<NodeType node>
tref apply_xor_def_cnf(tref fm) {
	using tau = tree<node>;
	tau t = tau::get(fm);
	if (t.child_is(tau::bf_xor)) {
		return tau::build_bf_and(
			tau::build_bf_or(t[0].first(), t[0].second()),
			tau::build_bf_or(tau::build_bf_neg(t[0].first()),
					tau::build_bf_neg(t[0].second())));
	}
	return fm;
}

/** @internal @copydoc apply_all_xor_def @endinternal */
template<NodeType node>
tref apply_all_xor_def(tref fm) {
	return pre_order<node>(fm).apply_unique(apply_xor_def<node>);
}

#endif // __IDNI__TAU__NORMAL_FORMS_TRANSFORMATIONS_TMPL_H__
