// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_text.h
 * @brief Floating-point constants as text: read exactly and rounded once, and
 * printed as the shortest decimal that reads back.
 *
 * A decimal is rounded to nearest, ties to even, whatever the rounding mode
 * of the program is, so that a printed value reads back as itself everywhere.
 * All arithmetic is on integers (big_int), none on the machine's floats.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TEXT_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TEXT_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "boolean_algebras/big_int.h"
#include "floating_point/float_core.h"
#include "boolean_algebras/bv/float/float_words.h"

namespace idni::tau_lang::float_core {

/// A constant read: its bits, or why it is none.
struct read_constant {
	std::optional<numbers::word> value;
	std::string error;
};

namespace text_detail {

/// num / den, with den > 0.
struct fraction {
	big_int num, den = 1;
};

/// @p x times @p base to the power @p e.
inline fraction scaled(fraction x, int base, long long e) {
	(e < 0 ? x.den : x.num) *= big_int::pow(base,
		static_cast<std::size_t>(e < 0 ? -e : e));
	return x;
}

/// The value @p x > 0 rounded to nearest, ties to even, in the format @p f,
/// with the sign @p s; exact receives whether nothing was rounded.
inline numbers::word rounded(const format& f, bool s, const fraction& x,
	bool& exact)
{
	// exponents far past those of the format need not be held exactly: the
	// core works with a few bits more than the format's own
	const core<numbers> c(f);
	const auto nb = static_cast<long long>(x.num.bit_width());
	const auto db = static_cast<long long>(x.den.bit_width());
	long long exp = nb - db; // 2^(exp - 1) < x < 2^(exp + 1)
	const auto bias = static_cast<long long>(f.bias());
	const auto reach = bias + static_cast<long long>(f.p) + 4;
	exact = false;
	if (exp > reach) return c.with_sign(s, c.infinity());
	if (exp < -reach) return c.with_sign(s, c.zero());
	// w digits of the quotient after the first, and one for the rest
	const long long w = static_cast<long long>(f.p) + 3;
	const long long shift = w - exp;
	const fraction digits = scaled(x, 2, shift);
	const auto [q, rem] = divmod(digits.num, digits.den);
	const numbers::word sig(q.bit_width(), q.magnitude());
	exp = static_cast<long long>(sig.n) - 1 - shift;
	core<numbers>::number v{ s, numbers::word(),
		numbers::concat(sig, numbers::number(1, !rem.is_zero())) };
	v.exp = exp < 0 ? numbers::sub(numbers::number(c.ew(), 0),
			numbers::number(c.ew(), static_cast<std::uint64_t>(-exp)))
		: numbers::number(c.ew(), static_cast<std::uint64_t>(exp));
	const auto r = c.pack(rounding::even, v);
	// exact: cut toward 0 and away it is the same value
	exact = c.pack(rounding::up, v) == c.pack(rounding::down, v);
	return r;
}

inline bool is_digit(char c) { return c >= '0' && c <= '9'; }

/// The exponent written @p s, `[+-]digits`, held within 10^17: the digits written
/// before it move the value back by no more than their number, which is far less.
inline std::optional<long long> exponent(std::string_view s) {
	bool neg = false;
	if (!s.empty() && (s[0] == '-' || s[0] == '+'))
		neg = s[0] == '-', s.remove_prefix(1);
	if (s.empty()) return std::nullopt;
	long long v = 0;
	for (char c : s) {
		if (!is_digit(c)) return std::nullopt;
		v = std::min(10 * v + (c - '0'), 100'000'000'000'000'000LL);
	}
	return neg ? -v : v;
}

} // namespace text_detail

/**
 * @brief The constant of the format @p f spelled @p s, without spaces around:
 * a decimal (`1.5`, `-0.0`, `1e-3`, `3`), `inf`, `-inf`, `nan`, a hexadecimal
 * float (`0x1.8p1`), which must be exact, or the bits, `#b...` or `#x...`.
 */
inline read_constant read_float(std::string_view s, const format& f) {
	using namespace text_detail;
	const core<numbers> c(f);
	const std::string type = type_name(f);
	auto wrong = [&](std::string why) {
		return read_constant{ std::nullopt, std::move(why) }; };
	if (s.starts_with("#b") || s.starts_with("#x")) {
		if (s.size() == 2) return wrong("no bits are written");
		const auto bits = big_int::from_digits(s.substr(2),
			s[1] == 'x' ? 16 : 2);
		if (!bits) return wrong("not bits: `" + std::string(s) + "`");
		if (bits->bit_width() > f.width()) return wrong("`"
			+ std::string(s) + "` has more bits than " + type);
		return { numbers::word(f.width(), bits->magnitude()), {} };
	}
	bool neg = false;
	std::string_view t = s;
	if (!t.empty() && t[0] == '-') neg = true, t.remove_prefix(1);
	if (t == "inf") return { c.with_sign(neg, c.infinity()), {} };
	if (t == "nan" && !neg) return { c.nan(), {} };
	const bool hex = t.starts_with("0x") || t.starts_with("0X");
	if (hex) t.remove_prefix(2);
	// digits, a point, digits, an exponent
	const auto e = t.find_first_of(hex ? "pP" : "eE");
	const std::string_view mantissa = t.substr(0, e);
	long long scale = 0;
	if (e != std::string_view::npos) {
		const auto x = exponent(t.substr(e + 1));
		if (!x) return wrong("the exponent of `" + std::string(s)
			+ "` is no number");
		scale = *x;
	}
	std::string digits(mantissa);
	if (const auto point = digits.find('.'); point != std::string::npos) {
		digits.erase(point, 1);
		scale -= static_cast<long long>(digits.size() - point) * (hex ? 4 : 1);
	}
	if (digits.empty()) return wrong("`" + std::string(s) + "` holds no digit");
	const auto num = big_int::from_digits(digits, hex ? 16 : 10);
	if (!num) return wrong("`" + std::string(s) + "` is no "
		"floating-point constant: write a decimal, inf, nan, a "
		"hexadecimal float such as 0x1.8p1, or the bits");
	if (hex && e == std::string_view::npos) return wrong("the hexadecimal "
		"float `" + std::string(s) + "` needs an exponent, as in 0x1.8p1; "
		"bits are written #x...");
	if (num->is_zero()) return { c.with_sign(neg, c.zero()), {} };
	// a scale past every format is cut, which keeps the value past it
	const long long most = 40000 + 4 * static_cast<long long>(mantissa.size());
	scale = std::max(-most, std::min(most, scale));
	bool exact = false;
	const auto v = rounded(f, neg, scaled({ *num }, hex ? 2 : 10, scale),
		exact);
	if (hex && !exact) return wrong("`" + std::string(s) + "` is not exact in "
		+ type);
	if (c.is_infinite(v)) return wrong("`" + std::string(s) + "` is beyond "
		"the largest " + type + ": write " + (neg ? "{-inf}" : "{inf}"));
	return { v, {} };
}

/**
 * @brief How the value @p x of the format @p f prints: the shortest decimal
 * that read_float gives back as @p x, `inf`, `-inf`, `nan` for the one NaN the
 * operations give, and the bits, `#b...`, for any other NaN.
 */
inline std::string print_float(const numbers::word& x, const format& f) {
	using namespace text_detail;
	const core<numbers> c(f);
	if (c.is_nan(x)) return x == c.nan() ? "nan" : "#b" + numbers::digits(x);
	const std::string minus = c.sign(x) ? "-" : "";
	if (c.is_infinite(x)) return minus + "inf";
	if (c.is_zero(x)) return minus + "0.0";
	const auto biased = numbers::extract(x, f.width() - 2, f.fraction()).limb[0];
	// For a subnormal the bit above the fraction is already zero.
	numbers::word sig(f.p, x.limb);
	if (biased) sig.set(f.fraction());
	// |x| exactly
	const fraction value = scaled({ big_int::from_limbs(std::move(sig.limb)) },
		2, static_cast<long long>(biased ? biased : 1)
			- static_cast<long long>(f.bias())
			- static_cast<long long>(f.fraction()));
	// ten = floor(log10 |x|)
	long long ten = static_cast<long long>(value.num.to_string().size())
		- static_cast<long long>(value.den.to_string().size());
	const fraction lead = scaled(value, 10, -ten);
	if (lead.num < lead.den) --ten;
	const numbers::word positive = c.magnitude(x);
	for (long long k = 1; ; ++k) {
		// The decimals that read back as |x| are an interval around it, so if one of
		// k digits is among them, the last one below |x| or the first above it is.
		// Both are asked, the nearer one first, of two as near the even one: at a
		// power of two the interval reaches half as far down as up, and the nearer
		// one can lie outside it while the other lies inside.
		const long long shift = k - 1 - ten;
		const auto [n, d] = scaled(value, 10, shift);
		const auto [below, rem] = divmod(n, d);
		const big_int above = below + 1, twice = rem * 2;
		const bool up = d < twice || (d == twice && below.is_odd());
		auto reads_back = [&](const big_int& q) {
			bool exact = false;
			return rounded(f, false, scaled({ q }, 10, -shift), exact)
				== positive;
		};
		const big_int& nearer = up ? above : below;
		const big_int& other = up ? below : above;
		const bool is_nearer = reads_back(nearer);
		if (!is_nearer && !reads_back(other)) continue;
		const big_int& q = is_nearer ? nearer : other;
		std::string digits = q.to_string();
		// a carry may have given one digit more
		const long long at = ten + static_cast<long long>(digits.size()) - k;
		while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
		const auto size = static_cast<long long>(digits.size());
		if (at <= -6 || at >= 16) {
			std::string s = minus + digits.substr(0, 1);
			if (size > 1) s += "." + digits.substr(1);
			return s + "e" + std::to_string(at);
		}
		if (at < 0) return minus + "0."
			+ std::string(static_cast<std::size_t>(-at - 1), '0') + digits;
		if (size <= at + 1) return minus + digits
			+ std::string(static_cast<std::size_t>(at + 1 - size), '0') + ".0";
		return minus + digits.substr(0, static_cast<std::size_t>(at + 1))
			+ "." + digits.substr(static_cast<std::size_t>(at + 1));
	}
}

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__FLOAT__FLOAT_TEXT_H__
