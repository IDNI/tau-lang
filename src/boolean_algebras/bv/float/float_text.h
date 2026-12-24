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

/// The binary digits of @p a > 0, the most significant first.
inline std::string binary(big_int a) {
	// limbs of 32 digits at a time
	const big_int limb = big_int::pow(2, 32);
	std::string reversed;
	while (!a.is_zero()) {
		auto low = static_cast<std::uint64_t>((a % limb).to_long_long());
		a = a / limb;
		for (int i = 0; i < 32 && (low || !a.is_zero()); ++i, low >>= 1)
			reversed.push_back(low & 1 ? '1' : '0');
	}
	return std::string(reversed.rbegin(), reversed.rend());
}

/// 2^k.
inline big_int two_to(std::size_t k) {
	return big_int::pow(2, static_cast<unsigned>(k)); }

/// The value num / den > 0 rounded to nearest, ties to even, in the format
/// @p f, with the sign @p s; exact receives whether nothing was rounded.
inline numbers::word rounded(const format& f, bool s, const big_int& num,
	const big_int& den, bool& exact)
{
	// exponents far past those of the format need not be held exactly: the
	// core works with a few bits more than the format's own
	const core<numbers> c(f);
	const auto nb = static_cast<long long>(binary(num).size());
	const auto db = static_cast<long long>(binary(den).size());
	long long exp = nb - db; // 2^(exp - 1) < num / den < 2^(exp + 1)
	const auto bias = static_cast<long long>(f.bias());
	const auto reach = bias + static_cast<long long>(f.p) + 4;
	exact = false;
	if (exp > reach) return c.with_sign(s, c.infinity());
	if (exp < -reach) return c.with_sign(s, c.zero());
	// w digits of the quotient after the first, and one for the rest
	const long long w = static_cast<long long>(f.p) + 3;
	const long long shift = w - exp;
	const big_int n = shift > 0 ? num * two_to(static_cast<std::size_t>(shift))
		: num;
	const big_int d = shift < 0 ? den * two_to(static_cast<std::size_t>(-shift))
		: den;
	const std::string q = binary(n / d);
	const bool rest = !(n % d).is_zero();
	exp = static_cast<long long>(q.size()) - 1 - shift;
	core<numbers>::number v{ s, numbers::word(), numbers::of_digits(
		q + (rest ? "1" : "0")) };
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
		const bool hex = s[1] == 'x';
		std::string digits;
		for (char ch : s.substr(2)) {
			const int d = is_digit(ch) ? ch - '0'
				: ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
				: ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : 16;
			if (d >= (hex ? 16 : 2)) return wrong("not bits: `"
				+ std::string(s) + "`");
			for (int b = hex ? 3 : 0; b >= 0; --b)
				digits.push_back((d >> b) & 1 ? '1' : '0');
		}
		const auto first = digits.find('1');
		const std::string significant = first == std::string::npos
			? std::string() : digits.substr(first);
		if (digits.empty()) return wrong("no bits are written");
		if (significant.size() > f.width()) return wrong("`"
			+ std::string(s) + "` has more bits than " + type);
		return { numbers::of_digits(std::string(f.width()
			- significant.size(), '0') + significant), {} };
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
	big_int num = 0;
	bool point = false, some = false;
	for (char ch : mantissa) {
		if (ch == '.' && !point) { point = true; continue; }
		const int d = is_digit(ch) ? ch - '0'
			: hex && ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
			: hex && ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1;
		if (d < 0) return wrong("`" + std::string(s) + "` is no "
			"floating-point constant: write a decimal, inf, nan, a "
			"hexadecimal float such as 0x1.8p1, or the bits");
		num = num * big_int(hex ? 16 : 10) + big_int(d), some = true;
		if (point) scale -= hex ? 4 : 1;
	}
	if (!some) return wrong("`" + std::string(s) + "` holds no digit");
	if (hex && e == std::string_view::npos) return wrong("the hexadecimal "
		"float `" + std::string(s) + "` needs an exponent, as in 0x1.8p1; "
		"bits are written #x...");
	if (num.is_zero()) return { c.with_sign(neg, c.zero()), {} };
	// a scale past every format is cut, which keeps the value past it
	const long long most = 40000 + 4 * static_cast<long long>(mantissa.size());
	scale = std::max(-most, std::min(most, scale));
	const big_int base = hex ? 2 : 10;
	const big_int factor = big_int::pow(base,
		static_cast<unsigned>(scale < 0 ? -scale : scale));
	bool exact = false;
	const auto v = scale < 0 ? rounded(f, neg, num, factor, exact)
		: rounded(f, neg, num * factor, big_int(1), exact);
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
	// |x| = num / den exactly
	const std::string bits = numbers::digits(x);
	std::size_t biased = 0;
	for (std::size_t i = 1; i <= f.e; ++i)
		biased = 2 * biased + (bits[i] == '1');
	big_int num = biased ? 1 : 0;
	for (std::size_t i = f.e + 1; i < bits.size(); ++i)
		num = num * big_int(2) + big_int(bits[i] == '1' ? 1 : 0);
	const long long exp = static_cast<long long>(biased ? biased : 1)
		- static_cast<long long>(f.bias())
		- static_cast<long long>(f.fraction());
	big_int den = 1;
	(exp < 0 ? den : num) *= two_to(static_cast<std::size_t>(
		exp < 0 ? -exp : exp));
	// ten = floor(log10 |x|)
	long long ten = static_cast<long long>(num.to_string().size())
		- static_cast<long long>(den.to_string().size());
	auto power10 = [](long long k) {
		return big_int::pow10(static_cast<std::size_t>(k)); };
	if ((ten < 0 ? num * power10(-ten) : num)
		< (ten > 0 ? den * power10(ten) : den)) --ten;
	const numbers::word positive = c.magnitude(x);
	for (long long k = 1; ; ++k) {
		// The decimals that read back as |x| are an interval around it, so if one of
		// k digits is among them, the last one below |x| or the first above it is.
		// Both are asked, the nearer one first, of two as near the even one: at a
		// power of two the interval reaches half as far down as up, and the nearer
		// one can lie outside it while the other lies inside.
		const long long shift = k - 1 - ten;
		const big_int n = shift > 0 ? num * power10(shift) : num;
		const big_int d = shift < 0 ? den * power10(-shift) : den;
		const big_int below = n / d, above = below + big_int(1);
		const big_int twice = (n % d) * big_int(2);
		const bool up = d < twice || (d == twice && below.is_odd());
		auto reads_back = [&](const big_int& q) {
			bool exact = false;
			return (shift > 0 ? rounded(f, false, q, power10(shift), exact)
				: rounded(f, false, q * power10(-shift), big_int(1), exact))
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
