// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file natural_bits.h
 * @brief Written natural numbers, and the digit argument's move of shift
 * amounts.
 *
 * An exact shift `u << k` by a written amount `k` is `k` bits wider than
 * `u`, and `k` can be past `size_t`. The digit argument (shift_digits in
 * ba_types_inference_off.tmpl.h, under `overflow off`, and widen_atom in
 * boolean_algebras/bv/heuristics/bv_widening.tmpl.h, under widening) moves
 * such amounts down when that keeps the truth of the atom; it compares the
 * amounts as the numbers they are, whatever their size.
 */

#ifndef __IDNI__TAU__NATURAL_BITS_H__
#define __IDNI__TAU__NATURAL_BITS_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "arithmetic_width.h"
#include "boolean_algebras/big_int.h"

namespace idni::tau_lang::natural_bits {

/// The digits and base of a written number. Decimal unless prefixed by #x,
/// 0x, #b or 0b in either case.
inline std::pair<std::string_view, int> numeral_digits(std::string_view v) {
	while (!v.empty() && v.front() == ' ') v.remove_prefix(1);
	while (!v.empty() && v.back() == ' ') v.remove_suffix(1);
	if (v.size() > 2 && (v[0] == '#' || v[0] == '0')) {
		const char p = static_cast<char>(v[1] | 0x20); // either case
		if (p == 'x') return { v.substr(2), 16 };
		if (p == 'b') return { v.substr(2), 2 };
	}
	return { v, 10 };
}

/// The value of a written natural number, nullopt for other text.
inline std::optional<big_int> numeral(std::string_view s) {
	const auto [v, base] = numeral_digits(s);
	return big_int::from_digits(v, base);
}

/// The natural number @p k as a width or a shift count: past size_t it is
/// past the widest type, whatever it is.
inline size_t saturated(const big_int& k) {
	if (k > std::numeric_limits<size_t>::max())
		return std::numeric_limits<size_t>::max();
	const auto limbs = k.magnitude();
	uint64_t v = 0;
	for (size_t i = limbs.size(); i-- > 0;) v = v << 32 | limbs[i];
	return static_cast<size_t>(v);
}

using level_map = std::map<big_int, size_t>;

/// Only levels that move have an entry. No move if a new level would
/// still be past size_t.
inline level_map moved_levels(const std::set<big_int>& levels,
	size_t gap_kept)
{
	level_map moved;
	big_int old_below;
	size_t new_below = 0;
	for (const big_int& k : levels) {
		const big_int gap = k - old_below;
		const size_t step = std::min(saturated(gap), gap_kept);
		if (step > std::numeric_limits<size_t>::max() - new_below)
			return {};
		const size_t to = new_below + step;
		// Once a gap shrinks, every higher level moves with it.
		if (!moved.empty() || gap > gap_kept) moved.emplace(k, to);
		old_below = k;
		new_below = to;
	}
	return moved;
}

// A single shifted factor gives a summand its level. Otherwise the whole
// summand is the coefficient at level zero. Gaps of w + n + 2 bits separate
// digits even with carries from n summands of w bits. Closing larger gaps
// to that size keeps the digits and their order.
template<class Tau, class Reader>
level_map shift_levels(const Tau& atom, size_t nsides, size_t widest, Reader& read) {
	using ref = decltype(atom.get());
	using off_detail::sat_add;
	std::set<big_int> levels;
	size_t most = 1;
	// Keep the order in which the caller reads types and reports errors.
	auto parts = [&](ref root, size_t nt, auto visit) {
		std::vector<ref> todo{ root };
		while (!todo.empty()) {
			ref t = todo.back();
			todo.pop_back();
			const auto& b = Tau::get(t);
			if (!read.accept(b, nt)) return false;
			const auto& op = b.first_tree();
			if (op.is(Tau::bf_parenthesis) || (op.is(nt) && !read.fixed(op))) {
				const size_t n = op.children_size();
				for (size_t i = 0; i < n; ++i)
					todo.push_back(op.child(read.source_order ? n - 1 - i : i));
			} else if (!visit(t, op)) return false;
		}
		return true;
	};
	auto coefficient = [&](ref t) {
		std::vector<ref> factors;
		size_t shifts = 0;
		ref operand = nullptr;
		big_int level;
		auto factor = [&](ref f, const Tau& op) {
			if (op.is(Tau::bf_shl) && !read.fixed(op)) {
				std::optional<big_int> k;
				if (!read.level(op, k)) return false;
				if (k) {
					++shifts;
					operand = op.first();
					level = std::move(*k);
					return true;
				}
			}
			factors.push_back(f);
			return true;
		};
		if (!parts(t, Tau::bf_mul, factor)) return false;
		if (shifts == 1) {
			levels.insert(std::move(level));
			factors.push_back(operand);
		} else factors = { t };
		size_t bound = 0;
		for (ref f : factors) {
			auto w = read.width(f);
			if (!w) return false;
			bound = sat_add(bound, *w);
		}
		widest = std::max(widest, bound);
		return true;
	};
	for (size_t i = 0; i < nsides; ++i) {
		size_t count = 0;
		auto summand = [&](ref t, const Tau& op) {
			if (read.zero(op)) return true;
			++count;
			return coefficient(t);
		};
		if (!parts(atom.child(i), Tau::bf_add, summand)) return {};
		most = std::max(most, count);
	}
	return moved_levels(levels, sat_add(sat_add(widest, most), 2));
}

} // namespace idni::tau_lang::natural_bits

#endif // __IDNI__TAU__NATURAL_BITS_H__
