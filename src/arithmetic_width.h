// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>

namespace idni::tau_lang {

enum class arithmetic_op {
	c_none, c_add, c_sub, c_mul, c_div, c_mod, c_shl, c_shr, c_max
};

template<class Tau>
constexpr arithmetic_op arithmetic_of(size_t nt) {
	switch (nt) {
		case Tau::bf_add: return arithmetic_op::c_add;
		case Tau::bf_sub: return arithmetic_op::c_sub;
		case Tau::bf_mul: return arithmetic_op::c_mul;
		case Tau::bf_div: return arithmetic_op::c_div;
		case Tau::bf_mod: return arithmetic_op::c_mod;
		case Tau::bf_shl: return arithmetic_op::c_shl;
		case Tau::bf_shr: return arithmetic_op::c_shr;
		case Tau::bf_min: case Tau::bf_max: return arithmetic_op::c_max;
		default: return arithmetic_op::c_none;
	}
}

struct word_type {
	size_t width;
	bool is_signed;
};

struct arithmetic_width {
	word_type result;
	size_t work; // A quotient or remainder may need wider operands.
};

namespace off_detail {

constexpr size_t sat_add(size_t a, size_t b) {
	constexpr size_t cap = std::numeric_limits<size_t>::max();
	return a > cap - b ? cap : a + b;
}

} // namespace off_detail

// The integer width table of "Typed widths" in the README. The printer
// asks the same question about the operands it proposes to write. A zero
// without a width contributes neither a carry nor a sign bit.
constexpr arithmetic_width exact_width(arithmetic_op op, word_type a,
		word_type b, size_t count = 0) {
	const bool mixed = a.width && b.width && a.is_signed != b.is_signed;
	const bool sign = op == arithmetic_op::c_sub
		|| (a.is_signed && (a.width || !b.width))
		|| (b.is_signed && (b.width || !a.width));
	const size_t x = a.width + (mixed && !a.is_signed);
	const size_t y = b.width + (mixed && !b.is_signed);
	const size_t widest = std::max(x, y);
	size_t w = 0;
	switch (op) {
		case arithmetic_op::c_add: w = widest + (x && y); break;
		case arithmetic_op::c_sub:
			w = widest + (widest && (y || !a.is_signed));
			break;
		case arithmetic_op::c_mul: w = off_detail::sat_add(x, y); break;
		case arithmetic_op::c_div: w = x + (x && sign); break;
		case arithmetic_op::c_mod: w = y; break;
		case arithmetic_op::c_shl: w = off_detail::sat_add(x, count); break;
		case arithmetic_op::c_shr: w = x; break;
		case arithmetic_op::c_max: w = widest; break;
		case arithmetic_op::c_none: break;
	}
	return { { w, sign }, std::max(w, widest) };
}

} // namespace idni::tau_lang
