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

#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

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

/// The number @p v.
inline natural of_size(size_t v) {
	natural reversed;
	for (; v; v >>= 1) reversed.push_back((v & 1) ? '1' : '0');
	return natural(reversed.rbegin(), reversed.rend());
}

/// `2^w - 1`.
inline natural all_ones(size_t w) { return natural(w, '1'); }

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

/**
 * @brief The value of a written natural number, of any size: decimal,
 * `#x...`/`0x...` or `#b...`/`0b...`, in either case, between spaces.
 *
 * It reads the spellings `off_detail::numeral` (ba_types_inference_off
 * .tmpl.h) reads, which stops at `size_t`.
 *
 * @param s The text.
 * @return The number; nullopt for any other text.
 */
inline std::optional<natural> of_numeral(const std::string& s) {
	std::string_view v = s;
	while (!v.empty() && v.front() == ' ') v.remove_prefix(1);
	while (!v.empty() && v.back() == ' ') v.remove_suffix(1);
	int base = 10;
	if (v.size() > 2 && (v[0] == '#' || v[0] == '0')) {
		const char p = static_cast<char>(v[1] | 0x20); // either case
		if (p == 'x') base = 16, v.remove_prefix(2);
		else if (p == 'b') base = 2, v.remove_prefix(2);
	}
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
	for (char c : v) if (c < '0' || c > '9') return std::nullopt;
	// halve the decimal digits until nothing is left, collecting the
	// remainders, the least significant bit first
	std::string digits(v);
	while (!digits.empty()) {
		std::string half;
		int rem = 0;
		for (char c : digits) {
			const int cur = rem * 10 + (c - '0');
			rem = cur % 2;
			if (!half.empty() || cur / 2 != 0)
				half.push_back(static_cast<char>('0' + cur / 2));
		}
		bits.push_back(static_cast<char>('0' + rem));
		digits = std::move(half);
	}
	return trimmed(natural(bits.rbegin(), bits.rend()));
}

/**
 * @brief The digit argument's move of the levels of an atom's shifts.
 *
 * The levels are the amounts of the shifts `u << k` at the top of the sums
 * of an atom's sides, every other summand being at level 0. With every
 * coefficient `u` and every summand at level 0 below `2^w`, and at most `n`
 * summands on a side, levels `G = w + n + 2` or more apart split each side
 * into the digits of a mixed radix, which the comparisons of the atom
 * compare from the top: moving each gap of `G` or more down to `G` keeps
 * each digit and their order.
 *
 * @param levels The levels, in their order.
 * @param gap_kept `G`.
 * @return The new level of each level that moves; empty when none moves or
 * a new level would pass `size_t`.
 */
inline std::map<natural, size_t, order> moved_levels(
	const std::set<natural, order>& levels, size_t gap_kept)
{
	std::map<natural, size_t, order> moved;
	const natural kept = of_size(gap_kept);
	natural old_below;
	size_t new_below = 0;
	for (const natural& k : levels) {
		const natural gap = minus(k, old_below);
		const size_t step = less(gap, kept) ? *to_size(gap) : gap_kept;
		if (step > std::numeric_limits<size_t>::max() - new_below)
			return {};
		const size_t to = new_below + step;
		if (of_size(to) != k) moved.emplace(k, to);
		old_below = k;
		new_below = to;
	}
	return moved;
}

} // namespace idni::tau_lang::natural_bits

#endif // __IDNI__TAU__NATURAL_BITS_H__
