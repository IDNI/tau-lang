// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file bv_codegen.tmpl.h
 * @brief The witness bv contributes to a generated program, and the text of
 * its constants there.
 *
 * Included from bv_descriptor.tmpl.h and nowhere else.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_CODEGEN_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_CODEGEN_TMPL_H__

#include <optional>
#include <string>

#include "boolean_algebras/bv/bv_ba.h"

namespace idni::tau_lang {

// A single edge "var = constant" is the hello_world/always_one class: the
// constant is the witness, extracted directly rather than solved for. The
// constant may be the algebra's 0 or 1 of a `width`-bit type. nullopt when
// the first conjunct of @p conj is not a bf_eq whose one side is @p var
// itself and whose other side is a constant.
template <NodeType node>
static std::optional<bv> bv_single_equality_constant(tref var, tref conj,
	size_t width)
{
	using tau = tree<node>;
	const auto& t = tau::get(conj);
	if (!t.has_child() || t[0].value.nt != tau::bf_eq) return std::nullopt;
	tref lhs = t[0].first(), rhs = t[0].second();
	bool var_in_lhs = contains<node>(lhs, var);
	bool var_in_rhs = contains<node>(rhs, var);
	if (var_in_lhs == var_in_rhs) return std::nullopt;
	tref var_side = var_in_lhs ? lhs : rhs;
	tref const_side = var_in_lhs ? rhs : lhs;
	// The constant of `var + c = d` is no witness of var: a side holding
	// var under an operator is solved for.
	if (tau::trim(var_side) != var) return std::nullopt;
	if (tau::get(const_side).equals_0())
		return make_bitvector_value(width, std::string(width, '0'), 2);
	if (tau::get(const_side).equals_1())
		return make_bitvector_value(width, std::string(width, '1'), 2);
	tref cst = tau::trim(const_side);
	if (!tau::get(cst).is_ba_constant()) return std::nullopt;
	return std::get<bv>(tau::get(cst).get_ba_constant());
}

// The codegen_witness capability: a constant satisfying the conjunction of
// equality atoms on var. Richer
// conjunctions fall back to bv's own cvc5-backed solve; the ABA oracle has
// already proved the edge feasible, so a solver failure here is an
// inconsistency between the oracle and the translation to cvc5, not a
// legitimate "no witness" answer -- both are reported the same way (nullopt)
// since the emitter's caller already turns either into a build-time error.
// nullopt too when the width of @p var's type is unknown.
template <NodeType node>
static std::optional<tref> bv_codegen_witness(tref var, tref conj) {
	using tau = tree<node>;
	// nullopt is not lost: cpp_codegen turns it into an unsupported_operation
	// error naming the output. A var reaching here is typed by inference.
	auto type_tree_r = tau::get(var).get_ba_type_tree();
	if (!type_tree_r.has_value()) return std::nullopt;
	auto width_r = get_bv_size<node>(type_tree_r.value());
	if (!width_r.has_value()) return std::nullopt;
	auto constant = [&](const bv& value) {
		return tau::get_ba_constant(typename node::constant(value),
			tau::get(var).get_ba_type());
	};
	if (auto value = bv_single_equality_constant<node>(var, conj,
		width_r.value()); value) return constant(*value);
	// The descriptor's solve widens the atoms first when bv-widening is
	// on, as the oracle that proved the edge feasible did. It fails only
	// on a widening cap or an internal inconsistency of its translation;
	// the caller still reports the declined witness as an error.
	auto sol_r = ba_descriptor<bv, node>::solve(conj);
	if (!sol_r.has_value() || !sol_r.value()) return std::nullopt;
	auto& sol = sol_r.value();
	auto it = sol->find(tau::get(tau::bf, var));
	if (it == sol->end()) return std::nullopt;
	tref cst = tau::trim(it->second);
	if (!tau::get(cst).is_ba_constant()) return std::nullopt;
	return constant(std::get<bv>(tau::get(cst).get_ba_constant()));
}

// The codegen_constant_text capability: the bits of @p value as a decimal
// number, whichever family of bv its type belongs to.
inline std::string bv_codegen_constant_text(const bv& value) {
	return value.getBitVectorValue(10);
}

// The codegen_constant capability: the value bv_codegen_constant_text wrote,
// at the width of @p type_tree; nullopt when @p text is no number or the type
// has no width.
template <NodeType node>
static std::optional<bv> bv_codegen_constant(tref type_tree,
	const std::string& text)
{
	auto width = get_bv_size<node>(type_tree);
	if (!width.has_value() || text.empty()
		|| text.find_first_not_of("0123456789") != std::string::npos)
			return std::nullopt;
	return make_bitvector_value(width.value(), text, 10);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__BV_CODEGEN_TMPL_H__
