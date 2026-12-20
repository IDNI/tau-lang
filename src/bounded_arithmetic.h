// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOUNDED_ARITHMETIC_H__
#define __IDNI__TAU__BOUNDED_ARITHMETIC_H__

#include "tau_tree.h"
#include "tau_memory_budget.h"
#include "boolean_algebras/ba_pack_traits.h"

namespace idni::tau_lang {

enum class quotient_rounding { down, up };

namespace bounded_arithmetic_detail {

// The common carrier must hold the product without wrapping. Construct
// the exclusive input bound in the carrier, even if it exceeds size_t.
template <NodeType node>
result<tref> bound(size_t bits, std::initializer_list<tref> ports) {
	using tau = tree<node>;
	result<tref> r;
	size_t type = 0;
	for (tref arg : ports) {
		if (!arg || !tau::get(arg).is(tau::bf)
				|| !tau::get(arg).is_input_variable())
			return r.with_assert_check_error(code::invalid_argument,
				"Expected a typed input stream");
		if (!type) type = tau::get(arg).get_ba_type();
		// Only the canonical current-input check depends solely on arg.
		// Keep the common type and width checks local to this call.
		if (!type || tau::get(arg).get_ba_type() != type
				|| !cached<node, bool>(arg, [arg] {
					tref name = get_var_name_node<node>(tau::trim(arg));
					return name && tau::get(name).is(tau::var_name)
						&& tau::subtree_equals(arg, tau::build_in_var_at_t(
							name, tau::get(arg).get_ba_type()));
				}))
			return r.with_assert_check_error(code::invalid_argument,
				"Expected current inputs of one type");
	}
	if (!bits || bits > pack_modular_width<node>(type) / 2)
		return r.with_assert_check_error(code::invalid_argument,
			"Expected a modular carrier at least twice the operand width");
	tref one = pack_value_constant<node>(type, 1);
	tref shift = pack_value_constant<node>(type, bits);
	if (!one || !shift)
		return r.with_assert_check_error(code::invalid_argument,
			"Cannot construct the operand bound");
	return r.with_assert_check_value(tau::build_bf_shl(one, shift));
}

} // namespace bounded_arithmetic_detail

/// Return a formula checking a and b fit bits and product is their full product.
template <NodeType node>
result<tref> build_bounded_product(size_t bits, tref a, tref b, tref product) {
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(tref limit, bounded_arithmetic_detail::bound<node>(
			bits, { a, b, product }));
		return r.with_assert_check_value(tau::build_wff_and(
			tau::build_wff_and(tau::build_bf_lt(a, limit),
				tau::build_bf_lt(b, limit)),
			tau::build_bf_eq(tau::build_bf_mul(a, b), product)));
	});
}

/// Bind a positive difference to its two source inputs before division.
template <NodeType node>
result<tref> build_bounded_difference(size_t bits, tref before, tref amount,
	tref difference)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(tref limit, bounded_arithmetic_detail::bound<node>(
			bits, { before, amount, difference }));
		tref guard = tau::build_wff_and(tau::build_bf_lt(before, limit),
			tau::build_bf_lt(amount, before));
		return r.with_assert_check_value(tau::build_wff_and(guard,
			tau::build_bf_eq(tau::build_bf_sub(before, amount), difference)));
	});
}

/// Check the rounded quotient of a*b by d without a residual input.
template <NodeType node>
result<tref> build_bounded_quotient(size_t bits, tref a, tref b, tref d,
	tref q, quotient_rounding mode)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(tref limit, bounded_arithmetic_detail::bound<node>(
			bits, { a, b, d, q }));
		tref lhs = tau::build_bf_mul(a, b), rhs = tau::build_bf_mul(q, d);
		if (mode == quotient_rounding::up) std::swap(lhs, rhs);
		else if (mode != quotient_rounding::down)
			return r.with_assert_check_error(code::invalid_argument,
				"Unknown rounding mode");
		// For B = 2^bits, a wrapped difference is at least
		// B^2 - (B-1)^2 = 2B-1, so it cannot be below d.
		tref valid = tau::build_bf_lt(tau::build_bf_sub(lhs, rhs), d);
		for (tref term : { a, b, d, q })
			valid = tau::build_wff_and(valid, tau::build_bf_lt(term, limit));
		return r.with_assert_check_value(valid);
	});
}

/// Check a supplied quotient of a*b by d with a remainder (down) or
/// distance to the next multiple (up). Every input must fit bits.
template <NodeType node>
result<tref> build_bounded_division(size_t bits, tref a, tref b, tref d,
	tref q, tref residual, quotient_rounding mode)
{
	using tau = tree<node>;
	return with_budget<node>([&] {
		result<tref> r;
		TAU_TRY(tref limit, bounded_arithmetic_detail::bound<node>(
			bits, { a, b, d, q, residual }));
		tref lhs = tau::build_bf_mul(a, b), rhs = tau::build_bf_mul(q, d);
		switch (mode) {
			case quotient_rounding::down:
				rhs = tau::build_bf_add(rhs, residual);
				break;
			case quotient_rounding::up:
				lhs = tau::build_bf_add(lhs, residual);
				break;
			default:
				return r.with_assert_check_error(code::invalid_argument,
					"Unknown rounding mode");
		}
		// residual < d also excludes zero. For B = 2^bits either
		// sum is at most (B-1)^2 + (B-2), strictly below B^2.
		tref valid = tau::build_bf_lt(residual, d);
		for (tref term : { a, b, d, q })
			valid = tau::build_wff_and(valid, tau::build_bf_lt(term, limit));
		return r.with_assert_check_value(tau::build_wff_and(valid,
			tau::build_bf_eq(lhs, rhs)));
	});
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOUNDED_ARITHMETIC_H__
