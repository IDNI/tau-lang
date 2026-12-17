// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The definite answers of bv_formula_sat_status, for the bv tests. Each is
// true only on its own definite answer: cvc5 giving up (unknown), a
// translation that declines the formula and an error fail every one of
// them, the "not valid" one included, so no check passes on an undecided
// question.

#ifndef __IDNI__TAU__TEST_BV_SAT_STATUS_H__
#define __IDNI__TAU__TEST_BV_SAT_STATUS_H__

#include <optional>

#include "boolean_algebras/bv/bv_ba.h"

namespace idni::tau_lang {

// The status of @p form; nullopt on a declined translation or an error.
template <NodeType node>
std::optional<bv_sat_status> bv_status(tref form) {
	return bv_formula_sat_status<node>(form).value_or(std::nullopt);
}

// @p form is definitely satisfiable.
template <NodeType node>
bool bv_sat(tref form) {
	return bv_status<node>(form) == bv_sat_status::sat;
}

// @p form is definitely unsatisfiable.
template <NodeType node>
bool bv_unsat(tref form) {
	return bv_status<node>(form) == bv_sat_status::unsat;
}

// @p form is definitely valid: its negation is definitely unsatisfiable.
template <NodeType node>
bool bv_valid(tref form) {
	return bv_unsat<node>(tree<node>::build_wff_neg(form));
}

// @p form is definitely not valid: its negation is definitely satisfiable.
template <NodeType node>
bool bv_invalid(tref form) {
	return bv_sat<node>(tree<node>::build_wff_neg(form));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TEST_BV_SAT_STATUS_H__
