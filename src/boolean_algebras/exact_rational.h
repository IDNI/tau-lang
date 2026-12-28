// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file exact_rational.h
 * @brief Exact rational endpoints for qint and qlt. Read decimals and
 * fractions and place the point in a terminating decimal for printing.
 * hsb also uses this formatting.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__EXACT_RATIONAL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__EXACT_RATIONAL_H__

#include <algorithm>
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

/// The two sides of the '/' of @p t, each trimmed; nullopt without a '/'.
inline std::optional<std::pair<std::string_view, std::string_view>>
split_fraction(std::string_view t)
{
	auto slash = t.find('/');
	if (slash == std::string_view::npos) return std::nullopt;
	return std::make_pair(trim(t.substr(0, slash)), trim(t.substr(slash + 1)));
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

/// Trim surrounding blanks and read a decimal (parse_big_decimal) or a
/// fraction a/b of two decimals. Return an unreduced numerator and nonzero
/// denominator, or nullopt for malformed text or a zero denominator.
inline std::optional<std::pair<big_int, big_int>> parse_big_number(
	std::string_view s)
{
	auto t = trim(s);
	auto sides = split_fraction(t);
	auto a = parse_big_decimal(sides ? sides->first : t);
	if (!a || !sides) return a;
	auto b = parse_big_decimal(sides->second);
	if (!b || b->first.is_zero()) return std::nullopt;
	return std::make_pair(a->first * b->second, a->second * b->first);
}

/// The terminating decimal whose digits, without the point, are @p digits
/// and which has @p places digits after the point; negative when @p negative.
inline std::string place_decimal_point(std::string digits, size_t places,
	bool negative)
{
	if (digits.size() <= places)
		digits.insert(0, places + 1 - digits.size(), '0');
	digits.insert(digits.end() - (std::ptrdiff_t) places, '.');
	return negative ? "-" + digits : digits;
}

} // namespace idni::tau_lang::exact_rational

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__EXACT_RATIONAL_H__
