// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file exact_rational.h
 * @brief Exact fractions for qint, qlt and hsb.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__EXACT_RATIONAL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__EXACT_RATIONAL_H__

#include <algorithm>
#include <compare>
#include <cstddef>
#include <limits>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "boolean_algebras/big_int.h"

namespace idni::tau_lang::exact_rational {

/// @p s without its leading and trailing blanks.
inline std::string_view trim(std::string_view s) {
	constexpr std::string_view blanks = " \t\n\r";
	auto first = s.find_first_not_of(blanks);
	if (first == std::string_view::npos) return {};
	return s.substr(first, s.find_last_not_of(blanks) - first + 1);
}

// These spellings must take precedence over names in qlt.
inline int infinity_sign(std::string_view t) {
	if (t == "+inf" || t == "inf" || t == "+infinity" || t == "infinity")
		return 1;
	if (t == "-inf" || t == "-infinity") return -1;
	return 0;
}

/// Read a decimal with optional sign, fraction and exponent, such as
/// "12", "+3", "-1.5", ".5", "5.", "2e-3" or "1.25E+2". Return an unreduced
/// numerator and positive denominator, or nullopt for malformed text.
/// For a nonzero mantissa an exponent magnitude reaching `most` throws
/// std::bad_alloc. Expanding powers of ten can exhaust time or memory.
inline std::optional<std::pair<big_int, big_int>> parse_big_decimal(
	std::string_view t)
{
	size_t i = 0;
	bool negative = false;
	if (i < t.size() && (t[i] == '+' || t[i] == '-'))
		negative = t[i++] == '-';
	std::string digits;
	long long scale = 0; // digits after the point
	bool dot = false;
	for (; i < t.size(); ++i) {
		const char c = t[i];
		if (c == '.') {
			if (dot) return std::nullopt;
			dot = true;
		} else if (c >= '0' && c <= '9') {
			digits.push_back(c);
			if (dot) ++scale;
		} else break;
	}
	if (digits.empty()) return std::nullopt;
	// on a target of 32 bits the exponent has to fit the size of a number too
	constexpr long long most = std::min<long long>(
		std::numeric_limits<long long>::max() / 16,
		std::numeric_limits<std::ptrdiff_t>::max());
	long long exp = 0;
	if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
		++i;
		bool eneg = false;
		if (i < t.size() && (t[i] == '+' || t[i] == '-'))
			eneg = t[i++] == '-';
		if (i == t.size()) return std::nullopt;
		for (; i < t.size(); ++i) {
			if (t[i] < '0' || t[i] > '9') return std::nullopt;
			// Saturate the magnitude at the supported bound.
			exp = std::min(exp * 10 + (t[i] - '0'), most);
		}
		if (eneg) exp = -exp;
	}
	if (i != t.size()) return std::nullopt;
	big_int num = *big_int::from_string(digits), den = 1;
	if (num.is_zero()) return std::make_pair(std::move(num), std::move(den));
	if (exp == most || exp == -most) throw std::bad_alloc();
	if (negative) num = -num;
	const long long shift = exp - scale;
	if (shift > 0) num *= big_int::pow10(static_cast<size_t>(shift));
	else den = big_int::pow10(static_cast<size_t>(-shift));
	return std::make_pair(std::move(num), std::move(den));
}

enum class denominator { signed_value, positive };

/// A decimal or the quotient of two decimals, still unreduced.
inline std::optional<std::pair<big_int, big_int>> parse_big_number(
	std::string_view s, denominator sign = denominator::signed_value)
{
	auto slash = s.find('/');
	if (slash == std::string_view::npos) return parse_big_decimal(trim(s));
	auto den = trim(s.substr(slash + 1));
	// Reject the sign before expanding a possibly huge numerator.
	if (sign == denominator::positive && den.starts_with('-'))
		return std::nullopt;
	auto a = parse_big_decimal(trim(s.substr(0, slash)));
	if (!a) return std::nullopt;
	auto b = parse_big_decimal(den);
	if (!b || b->first.is_zero()) return std::nullopt;
	return std::make_pair(a->first * b->second, a->second * b->first);
}

/// Finite values are reduced with a positive denominator. The endpoint
/// types supply the sign of an infinity separately, zero for a finite value.
struct ratio {
	big_int p, q = 1;

	ratio() = default;
	explicit ratio(big_int n) : p(std::move(n)) {}
	ratio(big_int n, big_int d) : p(std::move(n)), q(std::move(d)) { reduce(); }

	void reduce() {
		if (q.sign() < 0) p = -p, q = -q;
		if (q == 1) return;
		if (p.is_zero() && !q.is_zero()) { q = 1; return; }
		if (auto g = gcd(p, q); g > 1) p /= g, q /= g;
	}

	bool operator==(const ratio&) const = default;
	std::strong_ordering compare(const ratio& b, int inf = 0,
		int other = 0) const
	{
		if (inf || other) return inf <=> other;
		if (q == b.q) return p <=> b.p;
		return p * b.q <=> b.p * q;
	}

	// Form a midpoint before reducing so there is only one gcd.
	ratio sum(const ratio& b, bool halve = false) const {
		if (q == b.q) return { p + b.p, halve ? 2 * q : q };
		return { p * b.q + b.p * q, halve ? 2 * q * b.q : q * b.q };
	}

	enum class notation { fraction, decimal, short_decimal };

	std::string text(notation form, int inf = 0) const {
		if (inf) return inf > 0 ? "+inf" : "-inf";
		if (q == 1) return p.to_string();
		auto fraction = [this] { return p.to_string() + "/" + q.to_string(); };
		if (form == notation::fraction) return fraction();

		std::size_t twos = 0, fives = 0;
		big_int d = q;
		while (!d.is_odd()) { d /= 2; ++twos; }
		while (d != 1) {
			auto [quot, rem] = divmod(d, 5);
			if (!rem.is_zero()) return fraction();
			d = std::move(quot);
			++fives;
		}
		// Supply the missing factors to make the denominator a power of ten.
		big_int scaled = abs(p);
		auto missing = twos > fives ? twos - fives : fives - twos;
		// The qint spelling uses an unsigned exponent and a bounded magnitude.
		if (form == notation::short_decimal)
			missing = static_cast<unsigned>(missing);
		if (missing) scaled *= big_int::pow(twos > fives ? 5 : 2, missing);
		if (form == notation::short_decimal) {
			static const big_int bound = big_int::pow(2, 123);
			if (scaled > bound) return fraction();
		}
		const auto places = std::max(twos, fives);
		auto digits = scaled.to_string();
		if (digits.size() <= places)
			digits.insert(0, places + 1 - digits.size(), '0');
		digits.insert(digits.end() - (std::ptrdiff_t) places, '.');
		if (p.sign() < 0) digits.insert(digits.begin(), '-');
		return digits;
	}
};

} // namespace idni::tau_lang::exact_rational

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__EXACT_RATIONAL_H__
