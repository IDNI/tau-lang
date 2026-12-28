// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file natural_bits.h
 * @brief Natural numbers of any size, as binary digits, and the digit
 * argument's move of shift amounts.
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
#include <charconv>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "arithmetic_width.h"
#include "boolean_algebras/big_int.h"

namespace idni::tau_lang::natural_bits {

/// A natural number: its binary digits, the most significant first, with
/// no leading `0`. The empty string is 0.
using natural = std::string;

/// @p bits without its leading zeros.
inline natural trimmed(std::string_view bits) {
	size_t i = 0;
	while (i < bits.size() && bits[i] == '0') ++i;
	return natural(bits.substr(i));
}

/// The number @p v, without padding.
inline natural of_size(size_t v) {
	if (!v) return {};
	char bits[std::numeric_limits<size_t>::digits];
	return natural(bits, std::to_chars(bits, bits + sizeof bits, v, 2).ptr);
}

/// A typed top is 2^w - 1. A machine word needs only its low bits.
template<class N = natural>
inline N all_ones(size_t w) {
	if constexpr (std::is_same_v<N, size_t>)
		return w >= std::numeric_limits<size_t>::digits
			? std::numeric_limits<size_t>::max() : (size_t{1} << w) - 1;
	else return natural(w, '1');
}

/// Whether @p a is less than @p b.
inline bool less(const natural& a, const natural& b) {
	return a.size() != b.size() ? a.size() < b.size() : a < b;
}

/// The numeric order, for sets and maps of numbers.
struct order {
	bool operator()(const natural& a, const natural& b) const {
		return less(a, b);
	}
};

/// `a - b`, for `b <= a`.
inline natural minus(const natural& a, const natural& b) {
	std::string r(a.size(), '0');
	int borrow = 0;
	for (size_t i = 0; i < a.size(); ++i) {
		const size_t ia = a.size() - 1 - i;
		int d = (a[ia] - '0') - borrow;
		if (i < b.size()) d -= b[b.size() - 1 - i] - '0';
		borrow = d < 0 ? 1 : 0;
		r[ia] = static_cast<char>('0' + (d < 0 ? d + 2 : d));
	}
	return trimmed(r);
}

/// The value of @p a, or nullopt when `size_t` cannot hold it.
inline std::optional<size_t> to_size(const natural& a) {
	if (a.size() > static_cast<size_t>(std::numeric_limits<size_t>::digits))
		return std::nullopt;
	size_t v = 0;
	for (char c : a) v = (v << 1) | (c == '1' ? 1 : 0);
	return v;
}

/// The digits and base of a written number, for the bounded and unbounded
/// readers. Decimal unless prefixed by #x, 0x, #b or 0b in either case.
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

/// For widths and shift counts every number past size_t is already
/// past the widest type. Invalid digits still have to be refused.
inline std::optional<size_t> bounded_digits(std::string_view v, int base) {
	if (v.empty()) return std::nullopt;
	size_t k = 0;
	const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), k, base);
	if (p != v.data() + v.size()) return std::nullopt;
	if (ec == std::errc::result_out_of_range) return std::numeric_limits<size_t>::max();
	if (ec != std::errc{}) return std::nullopt;
	return k;
}

/// The value of a written natural number of any size, nullopt for other text.
inline std::optional<natural> of_numeral(const std::string& s) {
	const auto [v, base] = numeral_digits(s);
	if (v.empty()) return std::nullopt;
	std::string bits;
	if (base == 2) {
		for (char c : v) if (c != '0' && c != '1') return std::nullopt;
		return trimmed(v);
	}
	if (base == 16) {
		for (char c : v) {
			int d;
			if (c >= '0' && c <= '9') d = c - '0';
			else if ((c | 0x20) >= 'a' && (c | 0x20) <= 'f')
				d = (c | 0x20) - 'a' + 10;
			else return std::nullopt;
			for (int b = 3; b >= 0; --b)
				bits.push_back(((d >> b) & 1) ? '1' : '0');
		}
		return trimmed(bits);
	}
	// Most printed numbers fit a word. At saturation the level needs
	// all the digits, including those above the machine word.
	const auto k = bounded_digits(v, 10);
	if (!k) return std::nullopt;
	if (*k < std::numeric_limits<size_t>::max()) return of_size(*k);
	const auto value = big_int::from_digits(v);
	if (!value) return std::nullopt;
	const auto limbs = value->magnitude();
	bits.assign(value->bit_width(), '0');
	for (size_t i = 0; i < bits.size(); ++i)
		if ((limbs[i / 32] >> (i % 32)) & 1) bits[bits.size() - 1 - i] = '1';
	return bits;
}

using level_map = std::map<natural, size_t, order>;

/// Only levels that move have an entry. No move if a new level would
/// still be past size_t.
inline level_map moved_levels(const std::set<natural, order>& levels,
	size_t gap_kept)
{
	level_map moved;
	const natural kept = of_size(gap_kept);
	natural old_below;
	size_t new_below = 0;
	for (const natural& k : levels) {
		const natural gap = minus(k, old_below);
		const size_t step = less(gap, kept) ? *to_size(gap) : gap_kept;
		if (step > std::numeric_limits<size_t>::max() - new_below)
			return {};
		const size_t to = new_below + step;
		// Once a gap shrinks, every higher level moves with it.
		if (!moved.empty() || less(kept, gap)) moved.emplace(k, to);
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
	std::set<natural, order> levels;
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
		natural level;
		auto factor = [&](ref f, const Tau& op) {
			if (op.is(Tau::bf_shl) && !read.fixed(op)) {
				std::optional<natural> k;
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
