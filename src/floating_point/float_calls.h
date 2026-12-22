// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_calls.h
 * @brief The floating-point operations of the language: their names, how a
 * node of the tree says which one it is, and their values.
 *
 * A call holds everything its value depends on beside its operands: the
 * operation, the rounding mode in force where it was written, the formats and
 * the width of an integer. A tree that holds one means the same wherever it
 * is used. Constants and the solver evaluate a call by one function,
 * @ref evaluate, over the words of each.
 */

#ifndef __IDNI__TAU__FLOATING_POINT__FLOAT_CALLS_H__
#define __IDNI__TAU__FLOATING_POINT__FLOAT_CALLS_H__

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "floating_point/float_core.h"

namespace idni::tau_lang::float_core {

/// The operations. The value 0 is none, the data of a node of another kind.
enum class operation : std::uint8_t {
	none,
	// the arithmetic, and the order's min and max
	add, sub, mul, div, min, max,
	rem, fma, sqrt, rint, floor, ceil, trunc, round,
	// conversions: from an integer, between formats, to an integer
	from_unsigned, from_signed, convert, to_unsigned, to_signed,
	// on the sign bit
	neg, abs, copysign,
	// tests, which are formulas
	feq, flt, fle, fgt, fge,
	isnan, isinf, isfinite, iszero, isnormal, issubnormal, signbit,
	// whether to_unsigned or to_signed gives the number, not a nearest one
	fits_unsigned, fits_signed
};

/// A name the language gives to an operation, and the number of operands.
struct named_operation {
	std::string_view name;
	operation op;
	std::size_t operands;
	bool is_test;
};

/// The operations written as calls. `min`, `max`, `neg` and `abs` are those
/// of every number, not named here.
inline constexpr std::array<named_operation, 21> named_operations{ {
	{ "rem", operation::rem, 2, false },
	{ "fma", operation::fma, 3, false },
	{ "sqrt", operation::sqrt, 1, false },
	{ "rint", operation::rint, 1, false },
	{ "floor", operation::floor, 1, false },
	{ "ceil", operation::ceil, 1, false },
	{ "trunc", operation::trunc, 1, false },
	{ "round", operation::round, 1, false },
	{ "copysign", operation::copysign, 2, false },
	{ "feq", operation::feq, 2, true },
	{ "flt", operation::flt, 2, true },
	{ "fle", operation::fle, 2, true },
	{ "fgt", operation::fgt, 2, true },
	{ "fge", operation::fge, 2, true },
	{ "isnan", operation::isnan, 1, true },
	{ "isinf", operation::isinf, 1, true },
	{ "isfinite", operation::isfinite, 1, true },
	{ "iszero", operation::iszero, 1, true },
	{ "isnormal", operation::isnormal, 1, true },
	{ "issubnormal", operation::issubnormal, 1, true },
	{ "signbit", operation::signbit, 1, true },
} };

/// The operation written @p name with @p operands operands, if there is one.
constexpr const named_operation* find_operation(std::string_view name,
	std::size_t operands)
{
	for (const auto& o : named_operations)
		if (o.name == name && o.operands == operands) return &o;
	return nullptr;
}

/// The entry of the operation @p op, if it is written as a call.
constexpr const named_operation* find_operation(operation op) {
	for (const auto& o : named_operations) if (o.op == op) return &o;
	return nullptr;
}

/// A name of the operation @p op for a message: the one it is written with,
/// or a word for what the operators and casts of the language say.
constexpr std::string_view operation_name(operation op) {
	if (const auto* o = find_operation(op)) return o->name;
	switch (op) {
	case operation::add: return "add";
	case operation::sub: return "sub";
	case operation::mul: return "mul";
	case operation::div: return "div";
	case operation::min: return "min";
	case operation::max: return "max";
	case operation::from_unsigned: return "from_unsigned";
	case operation::from_signed: return "from_signed";
	case operation::convert: return "convert";
	case operation::to_unsigned: return "to_unsigned";
	case operation::to_signed: return "to_signed";
	case operation::fits_unsigned: return "fits_unsigned";
	case operation::fits_signed: return "fits_signed";
	default: return "none";
	}
}

/// A call without its operands. As written, before its operands have a type,
/// it holds the operation alone: @ref is_typed is false.
struct call {
	operation op = operation::none;
	rounding mode = rounding::even;
	/// The format of the operands; of the result for a conversion from an
	/// integer.
	format of{ 0, 0 };
	/// The format of the result of `convert`.
	format to{ 0, 0 };
	/// The width of the integer a conversion to one gives.
	std::size_t width = 0;

	bool is_typed() const { return of.e != 0; }

	/// The width of the value.
	std::size_t result_width() const {
		return op == operation::convert ? to.width()
			: op == operation::to_unsigned || op == operation::to_signed
				? width : of.width();
	}

	/// The call as a number below 2^38, for the data of a node.
	std::uint64_t pack() const {
		const std::uint64_t last = op == operation::convert
			? std::uint64_t(to.e) << 7 | to.p : width;
		return std::uint64_t(op) | std::uint64_t(mode) << 6
			| std::uint64_t(of.e) << 9 | std::uint64_t(of.p) << 13
			| last << 20;
	}
	static call unpack(std::uint64_t d) {
		call c;
		c.op = static_cast<operation>(d & 63);
		c.mode = static_cast<rounding>(d >> 6 & 7);
		c.of = { static_cast<std::size_t>(d >> 9 & 15),
			static_cast<std::size_t>(d >> 13 & 127) };
		const std::size_t last = static_cast<std::size_t>(d >> 20 & 0xffff);
		if (c.op == operation::convert) c.to = { last >> 7, last & 127 };
		else c.width = last;
		return c;
	}
};

/// Whether the value of @p op depends on the rounding mode in force.
constexpr bool rounds(operation op) {
	switch (op) {
	case operation::add: case operation::sub: case operation::mul:
	case operation::div: case operation::fma: case operation::sqrt:
	case operation::rint: case operation::from_unsigned:
	case operation::from_signed: case operation::convert: return true;
	default: return false;
	}
}

/// The value of the typed call @p c, a term and no test, of the operands
/// @p x, over the words @p O.
template <typename O>
typename O::word evaluate(const call& c,
	const std::vector<typename O::word>& x)
{
	const core<O> k(c.of);
	switch (c.op) {
	case operation::add: return k.add(c.mode, x[0], x[1]);
	case operation::sub: return k.sub(c.mode, x[0], x[1]);
	case operation::mul: return k.mul(c.mode, x[0], x[1]);
	case operation::div: return k.div(c.mode, x[0], x[1]);
	case operation::min: return O::pick(O::ult(k.order_code(x[1]),
		k.order_code(x[0])), x[1], x[0]);
	case operation::max: return O::pick(O::ult(k.order_code(x[0]),
		k.order_code(x[1])), x[1], x[0]);
	case operation::rem: return k.rem(x[0], x[1]);
	case operation::fma: return k.fma(c.mode, x[0], x[1], x[2]);
	case operation::sqrt: return k.sqrt(c.mode, x[0]);
	case operation::rint: return k.round_to_integral(c.mode, x[0]);
	case operation::floor:
		return k.round_to_integral(rounding::down, x[0]);
	case operation::ceil: return k.round_to_integral(rounding::up, x[0]);
	case operation::trunc: return k.round_to_integral(rounding::zero, x[0]);
	case operation::round: return k.round_to_integral(rounding::away, x[0]);
	case operation::from_unsigned:
		return k.from_integer(c.mode, x[0], false);
	case operation::from_signed: return k.from_integer(c.mode, x[0], true);
	case operation::convert: return k.convert(c.mode, x[0], c.to);
	case operation::to_unsigned:
		return k.to_integer(x[0], c.width, false).value;
	case operation::to_signed:
		return k.to_integer(x[0], c.width, true).value;
	case operation::neg: return k.neg(x[0]);
	case operation::abs: return k.abs(x[0]);
	case operation::copysign: return k.copysign(x[0], x[1]);
	default: return k.nan(); // a test has no value of this kind
	}
}

/// Whether the test @p c, typed, holds of the operands @p x.
template <typename O>
typename O::bit holds(const call& c, const std::vector<typename O::word>& x) {
	const core<O> k(c.of);
	switch (c.op) {
	case operation::feq: return k.equal(x[0], x[1]);
	case operation::flt: return k.less(x[0], x[1]);
	case operation::fle: return k.less_equal(x[0], x[1]);
	case operation::fgt: return k.less(x[1], x[0]);
	case operation::fge: return k.less_equal(x[1], x[0]);
	case operation::isnan: return k.is_nan(x[0]);
	case operation::isinf: return k.is_infinite(x[0]);
	case operation::isfinite: return k.is_finite(x[0]);
	case operation::iszero: return k.is_zero(x[0]);
	case operation::isnormal: return k.is_normal(x[0]);
	case operation::issubnormal: return k.is_subnormal(x[0]);
	case operation::signbit: return k.sign(x[0]);
	case operation::fits_unsigned:
		return k.to_integer(x[0], c.width, false).exact_range;
	case operation::fits_signed:
		return k.to_integer(x[0], c.width, true).exact_range;
	default: return O::truth(false);
	}
}

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__FLOATING_POINT__FLOAT_CALLS_H__
