// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_core.h
 * @brief IEEE 754 binary floating point, for every format, written once.
 *
 * `float[e,p]` is a value of e + p bits: a sign bit, e bits of biased exponent
 * and p - 1 bits of fraction. The operations below compute the exact result
 * and round it once, in one of the five modes of the standard. A result that
 * is not a number is always the same pattern: sign 0, exponent all ones,
 * fraction 10...0. There are no flags.
 *
 * Each operation is a circuit over fixed-width words: which steps are done
 * does not depend on the values, only the format. So one source gives the
 * value of an operation on constants and the term or the bits of an operation
 * on variables, and the two cannot disagree. The words are those of @p O:
 *
 * - `O::word`, a bit vector, and `O::bit`, a truth value;
 * - `width(a)`, `number(n, k)` (k at the width n), `power(n, i)` (2^i);
 * - `add`, `sub`, `mul`, `udiv`, `urem` modulo 2^n, operands of one width, a
 *   divisor never 0;
 * - `band`, `bor`, `bxor`, `bnot`; `shl(a, k)`, `lshr(a, k)`, k a word of the
 *   width of a, a shift past the width giving 0;
 * - `ult(a, b)`, `ule(a, b)`, `eq(a, b)`, unsigned, giving a bit;
 * - `extract(a, hi, lo)`, `concat(high, low)`, `zext(a, n)` to n bits;
 * - `both(x, y)`, `either(x, y)`, `differ(x, y)`, `no(x)` over bits, `truth(b)`;
 * - `pick(c, a, b)`, a where c holds, over words and over bits.
 *
 * Reference: IEEE 754-2019; the encoding is that of its section 3.4, and the
 * two formats of a conversion need not be of one width.
 *
 * Why the operations are written once and here: docs/design/numbers.md.
 */

#ifndef __IDNI__TAU__FLOATING_POINT__FLOAT_CORE_H__
#define __IDNI__TAU__FLOATING_POINT__FLOAT_CORE_H__

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace idni::tau_lang::float_core {

/// How a result that is no value of the format is rounded.
enum class rounding : std::uint8_t {
	even, ///< to nearest, ties to the even last digit; the default
	away, ///< to nearest, ties away from zero
	up,   ///< toward plus infinity
	down, ///< toward minus infinity
	zero  ///< toward zero
};

/// A format: e exponent bits and the precision p, the leading bit counted.
struct format {
	std::size_t e, p;
	/// The bits of a value.
	std::size_t width() const { return e + p; }
	/// The stored bits of the fraction.
	std::size_t fraction() const { return p - 1; }
	/// The largest exponent of a finite value.
	std::uint64_t bias() const { return (std::uint64_t{ 1 } << (e - 1)) - 1; }
	friend bool operator==(const format&, const format&) = default;
};

/**
 * @brief Whether `float[e,p]` is a type: 3 <= e <= 15 and 2 <= p <= 113, and p
 * at most the largest exponent. Outside it an integer below 2^p, or a square
 * root, need not be a normal number.
 */
inline bool is_format(std::uint64_t e, std::uint64_t p) {
	return e >= 3 && e <= 15 && p >= 2 && p <= 113
		&& p <= (std::uint64_t{ 1 } << (e - 1)) - 1;
}

/// The format the short name @p name stands for: f16, f32, f64 or f128.
inline std::optional<format> named_format(std::string_view name) {
	if (name == "f16") return format{ 5, 11 };
	if (name == "f32") return format{ 8, 24 };
	if (name == "f64") return format{ 11, 53 };
	if (name == "f128") return format{ 15, 113 };
	return std::nullopt;
}

/// How the type of the format @p f is written: its short name when it has one.
inline std::string type_name(const format& f) {
	for (const char* name : { "f16", "f32", "f64", "f128" })
		if (named_format(name) == f) return name;
	return "float[" + std::to_string(f.e) + "," + std::to_string(f.p) + "]";
}

/// The format of a type written @p name, a short name or `float[e,p]`, as
/// type_name writes it; nullopt for any other text.
inline std::optional<format> read_type_name(std::string_view name) {
	if (const auto f = named_format(name)) return f;
	if (!name.starts_with("float[") || !name.ends_with("]"))
		return std::nullopt;
	name = name.substr(6, name.size() - 7);
	std::uint64_t n[2] = { 0, 0 };
	std::size_t i = 0, digits = 0;
	for (char c : name) {
		if (c == ',' && i == 0 && digits) { i = 1, digits = 0; continue; }
		if (c < '0' || c > '9' || ++digits > 3) return std::nullopt;
		n[i] = 10 * n[i] + static_cast<std::uint64_t>(c - '0');
	}
	if (i != 1 || !digits || !is_format(n[0], n[1])) return std::nullopt;
	return format{ static_cast<std::size_t>(n[0]),
		static_cast<std::size_t>(n[1]) };
}

/// The bits needed to count up to @p n.
constexpr std::size_t count_bits(std::size_t n) {
	std::size_t b = 0;
	for (; n; n >>= 1) ++b;
	return b;
}

/// The operations over the words of @p O, for the format given.
template <typename O>
struct core {
	using word = typename O::word;
	using bit = typename O::bit;
	using num = std::size_t;

	format f;

	explicit core(format f_) : f(f_) {}

	// ---- the encoding --------------------------------------------------

	num n() const { return f.width(); }
	/// All ones in the bits @p lo to @p hi - 1, at the width @p w.
	static word ones(num w, num hi, num lo) {
		return hi >= w ? O::shl(O::bnot(O::number(w, 0)), O::number(w, lo))
			: O::sub(O::power(w, hi), O::power(w, lo));
	}
	word sign_mask() const { return O::power(n(), n() - 1); }
	/// Plus infinity: the exponent all ones.
	word infinity() const { return ones(n(), n() - 1, f.fraction()); }
	/// The one pattern an operation gives when its result is no number.
	word nan() const {
		return O::bor(infinity(), O::power(n(), f.fraction() - 1)); }
	word zero() const { return O::number(n(), 0); }
	/// The largest finite value.
	word largest() const { return O::sub(infinity(), O::number(n(), 1)); }

	bit sign(const word& x) const { return at(x, n() - 1); }
	word magnitude(const word& x) const {
		return O::band(x, O::bnot(sign_mask())); }
	/// The bit @p i of @p x.
	static bit at(const word& x, num i) {
		return O::eq(O::extract(x, i, i), O::number(1, 1)); }

	bit is_nan(const word& x) const {
		return O::ult(infinity(), magnitude(x)); }
	bit is_infinite(const word& x) const {
		return O::eq(magnitude(x), infinity()); }
	bit is_finite(const word& x) const {
		return O::ult(magnitude(x), infinity()); }
	bit is_zero(const word& x) const { return O::eq(magnitude(x), zero()); }
	bit is_subnormal(const word& x) const {
		return O::both(O::no(is_zero(x)), O::ult(magnitude(x),
			O::power(n(), f.fraction()))); }
	bit is_normal(const word& x) const {
		return O::both(O::ule(O::power(n(), f.fraction()), magnitude(x)),
			is_finite(x)); }

	word neg(const word& x) const { return O::bxor(x, sign_mask()); }
	word abs(const word& x) const { return magnitude(x); }
	word copysign(const word& x, const word& y) const {
		return O::bor(magnitude(x), O::band(y, sign_mask())); }

	/// @p magnitude with the sign @p s.
	word with_sign(const bit& s, const word& m) const {
		return O::pick(s, O::bor(m, sign_mask()), m); }

	// ---- comparisons ---------------------------------------------------

	/// The word whose unsigned order is the total order of the patterns:
	/// the NaNs with the sign first, then -inf ... -0, +0 ... +inf, NaNs.
	word order_code(const word& x) const {
		return O::pick(sign(x), O::bnot(x), O::bxor(x, sign_mask())); }
	/// C's `==`: the two zeros equal, false on a NaN.
	bit equal(const word& x, const word& y) const {
		return O::both(comparable(x, y), O::either(O::eq(x, y),
			O::both(is_zero(x), is_zero(y)))); }
	/// C's `<`.
	bit less(const word& x, const word& y) const {
		return O::both(comparable(x, y), O::both(
			O::no(O::both(is_zero(x), is_zero(y))),
			O::ult(order_code(x), order_code(y)))); }
	/// C's `<=`.
	bit less_equal(const word& x, const word& y) const {
		return O::either(less(x, y), equal(x, y)); }
	bit comparable(const word& x, const word& y) const {
		return O::no(O::either(is_nan(x), is_nan(y))); }

	// ---- unpacked values -----------------------------------------------

	/// The width of the exponents computed with, in two's complement: it
	/// holds the sum of two exponents of subnormal numbers and the shifts of
	/// every operation, with room.
	num ew() const { return std::max<num>(f.e, count_bits(f.p)) + 4 + extra; }

	/// A finite value other than 0: (-1)^sign * sig * 2^(exp - (w - 1)), w the
	/// width of sig, whose top bit is set.
	struct number {
		bit sign;
		word exp, sig;
	};

	/// -1 at the width @p w, and @p k negated.
	static word minus(num w, std::uint64_t k) {
		return O::sub(O::number(w, 0), O::number(w, k)); }
	/// Whether @p a is negative.
	static bit negative(const word& a) { return at(a, O::width(a) - 1); }
	/// Whether a < b, both in two's complement.
	static bit less_signed(const word& a, const word& b) {
		const word top = O::power(O::width(a), O::width(a) - 1);
		return O::ult(O::bxor(a, top), O::bxor(b, top)); }

	/**
	 * @brief @p sig shifted left until its top bit is set, and by how much, at
	 * the width of the exponents. For 0 the amount is the width less one.
	 */
	std::pair<word, word> normalized(word sig) const {
		const num w = O::width(sig);
		word by = O::number(ew(), 0);
		for (num step = num{ 1 } << (count_bits(w) - 1); step; step >>= 1) {
			if (step >= w) continue;
			// the top step bits are 0
			const bit clear = O::eq(O::extract(sig, w - 1, w - step),
				O::number(step, 0));
			sig = O::pick(clear, O::shl(sig, O::number(w, step)), sig);
			by = O::pick(clear, O::add(by, O::number(ew(), step)), by);
		}
		return { sig, by };
	}

	/// The finite value @p x, read as a number: only for a value that is not
	/// 0; the parts of any other mean nothing.
	number unpack(const word& x) const {
		const word biased = O::extract(x, n() - 2, f.fraction());
		const bit sub = O::eq(biased, O::number(f.e, 0));
		const word fraction = O::extract(x, f.fraction() - 1, 0);
		const word sig = O::concat(O::pick(sub, O::number(1, 0),
			O::number(1, 1)), fraction);
		auto [s, by] = normalized(sig);
		// a subnormal number has the exponent of the least normal one
		const word exp = O::sub(O::pick(sub, O::number(ew(), 1),
			O::zext(biased, ew())), O::number(ew(), f.bias()));
		return { sign(x), O::sub(exp, by), s };
	}

	/// @p a shifted right by @p by (a word of any width), the bits shifted
	/// out kept as one: the last bit is set when any of them, or it, was.
	static word shift_sticky(const word& a, const word& by) {
		const num w = O::width(a), bw = std::max(w, O::width(by));
		const word full = O::zext(by, bw);
		// past the width every bit is out
		const bit out = O::ule(O::number(bw, w), full);
		const word k = O::pick(out, O::number(w, w - 1),
			low(full, w));
		const word r = O::pick(out, O::number(w, 0), O::lshr(a, k));
		const word back = O::shl(r, k);
		const bit lost = O::pick(out, O::no(O::eq(a, O::number(w, 0))),
			O::no(O::eq(back, a)));
		return O::pick(lost, O::bor(r, O::number(w, 1)), r);
	}
	/// The @p w low bits of @p a.
	static word low(const word& a, num w) {
		return w >= O::width(a) ? O::zext(a, w) : O::extract(a, w - 1, 0); }

	/// Whether a number of the sign @p s, whose digits after the last kept
	/// one are the bit @p half and then something else than 0 (@p rest), is
	/// rounded away from 0; @p odd is the last digit kept.
	static bit rounds_up(rounding mode, const bit& s, const bit& odd,
		const bit& half, const bit& rest)
	{
		switch (mode) {
		case rounding::even: return O::both(half, O::either(rest, odd));
		case rounding::away: return half;
		case rounding::up: return O::both(O::no(s), O::either(half, rest));
		case rounding::down: return O::both(s, O::either(half, rest));
		default: return O::truth(false);
		}
	}

	/**
	 * @brief The number @p v rounded to the format: v.sig has at least p + 2
	 * bits, the last of which stands for every digit after it.
	 */
	word pack(rounding mode, const number& v) const {
		const num w = O::width(v.sig), F = f.fraction();
		const word least = minus(ew(), f.bias() - 1);
		// below the least normal exponent the digits move right
		const bit low_exp = less_signed(v.exp, least);
		const word sig = O::pick(low_exp, shift_sticky(v.sig,
			O::pick(low_exp, O::sub(least, v.exp), O::number(ew(), 0))),
			v.sig);
		const word exp = O::pick(low_exp, least, v.exp);
		const word kept = O::extract(sig, w - 1, w - f.p);
		const bit half = at(sig, w - f.p - 1);
		const bit rest = O::no(O::eq(O::extract(sig, w - f.p - 2, 0),
			O::number(w - f.p - 1, 0)));
		const bit up = rounds_up(mode, v.sign, at(kept, 0), half, rest);
		// Exponent and fraction as one number: the leading digit, when it
		// is set, adds one to the exponent written, which is the biased one
		// less one; so does a carry out of the fraction, and the value past
		// the largest is infinity.
		const word biased = O::add(exp, O::number(ew(), f.bias() - 1));
		const num W = std::max(ew() + F, n()) + 1;
		word m = O::add(O::shl(O::zext(biased, W), O::number(W, F)),
			O::zext(kept, W));
		m = O::pick(up, O::add(m, O::number(W, 1)), m);
		const bit over = O::ule(O::zext(infinity(), W), m);
		// a number past the largest is infinity, or the largest where the
		// mode rounds toward 0
		bit to_inf = O::truth(true);
		if (mode == rounding::zero) to_inf = O::truth(false);
		if (mode == rounding::up) to_inf = O::no(v.sign);
		if (mode == rounding::down) to_inf = v.sign;
		return with_sign(v.sign, O::pick(over,
			O::pick(to_inf, infinity(), largest()), O::extract(m, n() - 1, 0)));
	}

	// ---- arithmetic ----------------------------------------------------

	/// The sign of a sum that is exactly 0, of two operands not both zeros
	/// of one sign.
	static bit zero_sum_sign(rounding mode) {
		return O::truth(mode == rounding::down); }

	/// a + b rounded, for two numbers of significands of one width; @p exact
	/// receives whether the sum is 0.
	word add_numbers(rounding mode, const number& a, const number& b,
		bit& is_zero_sum) const
	{
		const num k = O::width(a.sig);
		// the larger magnitude first
		const bit swap = O::either(less_signed(a.exp, b.exp),
			O::both(O::eq(a.exp, b.exp), O::ult(a.sig, b.sig)));
		const word he = O::pick(swap, b.exp, a.exp);
		const word le = O::pick(swap, a.exp, b.exp);
		const bit hs = O::pick(swap, b.sign, a.sign);
		// Two digits more than the format keeps, besides the sticky one:
		// digits are lost only when the exponents differ by more than one,
		// and then the leading digit of the difference moves by at most one.
		const num w = 2 * k + 4;
		const word hi = O::shl(O::zext(O::pick(swap, b.sig, a.sig), w),
			O::number(w, k + 3));
		const word lo = shift_sticky(O::shl(O::zext(O::pick(swap, a.sig,
			b.sig), w), O::number(w, k + 3)), O::sub(he, le));
		const word total = O::pick(O::differ(a.sign, b.sign), O::sub(hi, lo),
			O::add(hi, lo));
		is_zero_sum = O::eq(total, O::number(w, 0));
		auto [sig, by] = normalized(total);
		// the top bit of total has the weight 2^(he + 1)
		return pack(mode, { hs, O::sub(O::add(he, O::number(ew(), 1)), by),
			sig });
	}

	word add(rounding mode, const word& x, const word& y) const {
		bit none = O::truth(false);
		const word sum = add_numbers(mode, unpack(x), unpack(y), none);
		const bit zx = is_zero(x), zy = is_zero(y);
		const bit opposite = O::differ(sign(x), sign(y));
		const word no_sum = with_sign(zero_sum_sign(mode), zero());
		word r = O::pick(none, no_sum, sum);
		r = O::pick(zx, O::pick(O::both(zy, opposite), no_sum, y),
			O::pick(zy, x, r));
		const bit ix = is_infinite(x), iy = is_infinite(y);
		r = O::pick(ix, x, O::pick(iy, y, r));
		return O::pick(O::either(O::either(is_nan(x), is_nan(y)),
			O::both(O::both(ix, iy), opposite)), nan(), r);
	}
	word sub(rounding mode, const word& x, const word& y) const {
		return add(mode, x, neg(y)); }

	/// The product of two numbers, exact: twice the digits.
	number product(const number& a, const number& b) const {
		const num w = 2 * O::width(a.sig);
		const word m = O::mul(O::zext(a.sig, w), O::zext(b.sig, w));
		const bit top = at(m, w - 1);
		return { O::differ(a.sign, b.sign), O::add(O::add(a.exp, b.exp),
				O::pick(top, O::number(ew(), 1), O::number(ew(), 0))),
			O::pick(top, m, O::shl(m, O::number(w, 1))) };
	}

	word mul(rounding mode, const word& x, const word& y) const {
		number v = product(unpack(x), unpack(y));
		// two digits past the precision are needed
		if (O::width(v.sig) < f.p + 2) v.sig = O::concat(v.sig,
			O::number(f.p + 2 - O::width(v.sig), 0));
		const bit s = O::differ(sign(x), sign(y));
		const bit zeros = O::either(is_zero(x), is_zero(y));
		const bit infs = O::either(is_infinite(x), is_infinite(y));
		word r = O::pick(zeros, with_sign(s, zero()), pack(mode, v));
		r = O::pick(infs, with_sign(s, infinity()), r);
		return O::pick(O::either(O::either(is_nan(x), is_nan(y)),
			O::both(zeros, infs)), nan(), r);
	}

	word div(rounding mode, const word& x, const word& y) const {
		const number a = unpack(x), b = unpack(y);
		// the quotient of the significands is between 1/2 and 2: p + 2
		// digits after its first two, the last one standing for the rest
		const num w = 2 * f.p + 3;
		const word d = O::zext(b.sig, w);
		const word up = O::shl(O::zext(a.sig, w), O::number(w, f.p + 2));
		const word q = O::udiv(up, d);
		const bit rest = O::no(O::eq(O::urem(up, d), O::number(w, 0)));
		// at most p + 3 digits, the first of the weight 2^(ea - eb)
		word sig = O::extract(q, f.p + 2, 0);
		sig = O::concat(sig, O::pick(rest, O::number(1, 1), O::number(1, 0)));
		auto [m, by] = normalized(sig);
		const bit s = O::differ(a.sign, b.sign);
		word r = pack(mode, { s, O::sub(O::sub(a.exp, b.exp), by), m });
		const bit zx = is_zero(x), zy = is_zero(y);
		const bit ix = is_infinite(x), iy = is_infinite(y);
		r = O::pick(O::either(zx, iy), with_sign(s, zero()), r);
		r = O::pick(O::either(ix, zy), with_sign(s, infinity()), r);
		return O::pick(O::either(O::either(is_nan(x), is_nan(y)),
			O::either(O::both(zx, zy), O::both(ix, iy))), nan(), r);
	}

	/// x * y + z with one rounding.
	word fma(rounding mode, const word& x, const word& y, const word& z) const {
		number c = unpack(z);
		const number ab = product(unpack(x), unpack(y));
		c.sig = O::concat(c.sig, O::number(f.p, 0));
		bit none = O::truth(false);
		const word sum = add_numbers(mode, ab, c, none);
		const bit s = O::differ(sign(x), sign(y));
		const bit zeros = O::either(is_zero(x), is_zero(y));
		const bit infs = O::either(is_infinite(x), is_infinite(y));
		const bit zz = is_zero(z), iz = is_infinite(z);
		const bit opposite = O::differ(s, sign(z));
		const word no_sum = with_sign(zero_sum_sign(mode), zero());
		word exact = product(unpack(x), unpack(y)).sig;
		word alone = pack(mode, { ab.sign, ab.exp, O::width(exact) < f.p + 2
			? O::concat(exact, O::number(f.p + 2 - O::width(exact), 0))
			: exact });
		word r = O::pick(none, no_sum, sum);
		r = O::pick(zz, alone, r);
		r = O::pick(zeros, O::pick(O::both(zz, opposite), no_sum, z), r);
		r = O::pick(infs, with_sign(s, infinity()), O::pick(iz, z, r));
		const bit wrong = O::either(O::both(zeros, infs),
			O::both(O::both(infs, iz), opposite));
		return O::pick(O::either(wrong, O::either(is_nan(z),
			O::either(is_nan(x), is_nan(y)))), nan(), r);
	}

	word sqrt(rounding mode, const word& x) const {
		const number a = unpack(x);
		// a = m * 2^(2h) with m in [1, 4): p + 2 digits of the root, found
		// from the first down, and one for the rest
		const bit odd = at(a.exp, 0);
		const word half = O::extract(O::sub(a.exp, O::pick(odd,
			O::number(ew(), 1), O::number(ew(), 0))), ew() - 1, 1);
		// halved, the sign kept
		const word h = O::concat(O::extract(a.exp, ew() - 1, ew() - 1), half);
		const num digits = f.p + 2, w = 2 * digits + 2;
		// the radicand with 2 (digits - 1) digits after the point
		word m = O::shl(O::zext(a.sig, w), O::number(w,
			2 * (digits - 1) - (f.p - 1)));
		m = O::pick(odd, O::shl(m, O::number(w, 1)), m);
		word root = O::number(w, 0);
		for (num i = digits; i-- > 0; ) {
			// (root + 2^i)^2 = root^2 + 2^i (2 root + 2^i): m is what is
			// left of the radicand
			const word t = O::shl(O::add(O::shl(root, O::number(w, 1)),
				O::power(w, i)), O::number(w, i));
			const bit fits = O::ule(t, m);
			m = O::pick(fits, O::sub(m, t), m);
			root = O::pick(fits, O::bor(root, O::power(w, i)), root);
		}
		const bit rest = O::no(O::eq(m, O::number(w, 0)));
		const word sig = O::concat(O::extract(root, digits - 1, 0),
			O::pick(rest, O::number(1, 1), O::number(1, 0)));
		word r = pack(mode, { O::truth(false), h, sig });
		r = O::pick(O::both(is_infinite(x), O::no(sign(x))), x, r);
		return O::pick(is_zero(x), x, O::pick(O::either(is_nan(x), sign(x)),
			nan(), r));
	}

	/// The integer nearest @p x in @p mode, as a value of the format; of the
	/// sign of @p x when it is 0.
	word round_to_integral(rounding mode, const word& x) const {
		const number a = unpack(x);
		// from 2^(p - 1) on every value is an integer
		const bit whole = less_signed(O::number(ew(), f.p - 2), a.exp);
		// the integer digits, one after the point and one for the rest
		const num w = f.p + 2;
		const word sig = O::concat(a.sig, O::number(2, 0));
		const word by = O::sub(O::number(ew(), f.p - 1), a.exp);
		const word fixed = shift_sticky(sig, O::pick(whole,
			O::number(ew(), 0), by));
		word i = O::extract(fixed, w - 1, 2);
		const bit up = rounds_up(mode, a.sign, at(i, 0), at(fixed, 1),
			at(fixed, 0));
		i = O::zext(i, f.p + 2);
		i = O::pick(up, O::add(i, O::number(f.p + 2, 1)), i);
		auto [m, lead] = normalized(i);
		const word r = pack(mode, { a.sign, O::sub(O::number(ew(), f.p + 1),
			lead), m });
		return O::pick(is_nan(x), nan(), O::pick(O::either(O::either(
			O::no(is_finite(x)), is_zero(x)), whole), x,
			O::pick(O::eq(i, O::number(f.p + 2, 0)),
				with_sign(a.sign, zero()), r)));
	}

	/// The IEEE remainder: x - y * k, k the integer nearest x / y, the even
	/// one of two; exact.
	word rem(const word& x, const word& y) const {
		const number a = unpack(x), b = unpack(y);
		const num w = f.p + 2;
		// |x| modulo 2 |y|, in units of the last digit of the smaller of the
		// two: 2^d modulo 2 b by squaring, a digit of d at a time
		const bit shorter = less_signed(a.exp, b.exp);
		const word d = O::sub(a.exp, b.exp);
		const word unit = O::zext(b.sig, w);
		const word twice = O::shl(unit, O::number(w, 1));
		const num ww = 2 * w;
		const word m = O::zext(twice, ww);
		word power = O::urem(O::number(ww, 1), m);
		for (num i = ew() - 1; i-- > 0; ) {
			power = O::urem(O::mul(power, power), m);
			power = O::pick(at(d, i), O::urem(O::shl(power,
				O::number(ww, 1)), m), power);
		}
		const word far_off = O::extract(O::urem(O::mul(power,
			O::zext(a.sig, ww)), m), w - 1, 0);
		// one exponent below that of y, x is less than y: the unit is
		// halved, and x itself is what is left
		const bit next = O::eq(d, minus(ew(), 1));
		const word left = O::pick(shorter, O::zext(a.sig, w), far_off);
		const word Y = O::pick(shorter, twice, unit);
		// left = q Y + r with q 0 or 1: the parity of the quotient
		const bit q = O::ule(Y, left);
		const word r = O::pick(q, O::sub(left, Y), left);
		const word r2 = O::shl(r, O::number(w, 1));
		const bit over = O::either(O::ult(Y, r2), O::both(O::eq(Y, r2), q));
		const word size = O::pick(over, O::sub(Y, r), r);
		const bit s = O::differ(a.sign, over);
		auto [sig, lead] = normalized(size);
		const word base = O::pick(shorter, a.exp, b.exp);
		word res = pack(rounding::even, { s, O::sub(O::add(base,
			O::number(ew(), 2)), lead), sig });
		res = O::pick(O::eq(size, O::number(w, 0)),
			with_sign(a.sign, zero()), res);
		// far below y, x is its own remainder
		res = O::pick(O::both(shorter, O::no(next)), x, res);
		res = O::pick(O::either(is_infinite(y), is_zero(x)), x, res);
		return O::pick(O::either(O::either(is_nan(x), is_nan(y)),
			O::either(is_infinite(x), is_zero(y))), nan(), res);
	}

	// ---- conversions ---------------------------------------------------

	/// The value of this format of the integer @p i, read as signed when
	/// @p is_signed.
	word from_integer(rounding mode, const word& i, bool is_signed) const {
		const num w = O::width(i);
		const bit s = is_signed ? negative(i) : O::truth(false);
		word m = O::pick(s, O::sub(O::number(w, 0), i), i);
		// a core whose exponents hold the width of the integer
		const num k = std::max(w, f.p + 2);
		m = O::shl(O::zext(m, k), O::number(k, k - w));
		core wide(*this);
		wide.extra = count_bits(w) + 1 > ew() - 2
			? count_bits(w) + 3 - ew() : 0;
		auto [sig, by] = wide.normalized(m);
		const word r = wide.pack(mode, { s, O::sub(O::number(wide.ew(),
			w - 1), by), sig });
		return O::pick(O::eq(i, O::number(w, 0)), zero(), r);
	}

	/// The value @p x of this format in the format @p to.
	word convert(rounding mode, const word& x, format to) const {
		const core target(to);
		number v = unpack(x);
		// the exponents of the wider of the two
		core wide(to);
		if (ew() > wide.ew()) wide.extra = ew() - wide.ew();
		const num W = wide.ew();
		v.exp = O::pick(negative(v.exp), O::bor(O::zext(v.exp, W),
			W > ew() ? ones(W, W, ew()) : O::number(W, 0)),
			O::zext(v.exp, W));
		if (O::width(v.sig) < to.p + 2) v.sig = O::concat(v.sig,
			O::number(to.p + 2 - O::width(v.sig), 0));
		word r = wide.pack(mode, v);
		r = O::pick(is_zero(x), target.with_sign(sign(x), target.zero()), r);
		r = O::pick(is_infinite(x), target.with_sign(sign(x),
			target.infinity()), r);
		return O::pick(is_nan(x), target.nan(), r);
	}

	/// An integer of @p w bits and whether it is the value converted.
	struct integer {
		word value;
		bit exact_range;
	};

	/**
	 * @brief @p x with its fraction dropped, as an integer of @p w bits,
	 * signed when @p is_signed.
	 *
	 * `exact_range` is false when the integer is out of the range of the type,
	 * or @p x is infinite or no number; the value is then the end of the range
	 * on its side, and 0 for a NaN.
	 */
	integer to_integer(const word& x, num w, bool is_signed) const {
		const number a = unpack(x);
		// the integer at a width that holds the significand and the target,
		// when the exponent is below that of the target's range
		const num k = std::max(w, f.p) + 1;
		const num bits = std::max(ew(), count_bits(k) + 2);
		const word exp = O::pick(negative(a.exp), O::bor(O::zext(a.exp, bits),
			bits > ew() ? ones(bits, bits, ew()) : O::number(bits, 0)),
			O::zext(a.exp, bits));
		const bit small = negative(exp); // below 1: the integer is 0
		const bit large = O::both(O::no(small), less_signed(
			O::number(bits, w), exp));   // 2^(w + 1) or more
		const word e = O::pick(O::either(small, large), O::number(bits, 0),
			exp);
		// sig * 2^(e - (p - 1)), the fraction dropped
		const word placed = O::shl(O::concat(O::number(k, 0), a.sig),
			low_or_wide(e, k + f.p));
		word m = O::extract(placed, k + f.p - 1, f.p - 1);
		const num mw = O::width(m); // k + 1
		m = O::pick(O::either(small, is_zero(x)), O::number(mw, 0), m);
		// the ends of the range, as magnitudes
		const word top = is_signed ? O::sub(O::power(mw, w - 1),
			O::number(mw, 1)) : O::sub(O::power(mw, w), O::number(mw, 1));
		const word bottom = is_signed ? O::power(mw, w - 1)
			: O::number(mw, 0);
		const word end = O::pick(a.sign, bottom, top);
		const bit out = O::either(O::either(large, is_infinite(x)),
			O::ult(end, m));
		m = O::pick(out, end, m);
		word v = O::pick(a.sign, O::sub(O::number(mw, 0), m), m);
		v = O::extract(v, w - 1, 0);
		return { O::pick(is_nan(x), O::number(w, 0), v),
			O::no(O::either(out, is_nan(x))) };
	}

	/// More bits for the exponents than the format needs, for a conversion
	/// from a wider one.
	num extra = 0;

private:
	/// @p a at the width @p w; its value fits.
	static word low_or_wide(const word& a, num w) { return low(a, w); }
};

} // namespace idni::tau_lang::float_core

#endif // __IDNI__TAU__FLOATING_POINT__FLOAT_CORE_H__
