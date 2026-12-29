// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file big_int.h
 * @brief A signed integer of any size and the limb arithmetic it shares
 * with fixed-width words.
 *
 * A value that fits a long long (all but its least value) is held in one,
 * without allocation, and its arithmetic is the machine's while the result
 * fits. A larger value is held as its magnitude in base-2^32 limbs, least
 * significant first, and a sign. Each value has one representation, so
 * equality compares the members. Multiplication is schoolbook and division
 * is Knuth's algorithm D: the values qlt meets are a few limbs long. A value
 * can have any size, so the loops of these, and of the reading and the printing,
 * ask the limits of the command as they go.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BIG_INT_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BIG_INT_H__

#include <algorithm>
#include <bit>
#include <cassert>
#include <charconv>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "global_limits.h"
#include "utility/hashing.h"

namespace idni::tau_lang {

// Fixed-width operands have equal lengths. Their results wrap at that
// length, and folding a word never polls the command limits.
template <bool fixed>
struct limb_arithmetic {
	using limb = std::uint32_t;
	using wide = std::uint64_t;
	using limbs = std::vector<limb>;
	using view = std::span<const limb>;

	// Called before a loop over @p n limbs: check_limits once in 2^16 of them.
	static void work(std::size_t n) {
		static thread_local std::size_t done = 0;
		if ((done += n) < (std::size_t{1} << 16)) return;
		done = 0;
		check_limits();
	}
	static limbs mag_of(wide u, std::size_t n) {
		limbs m(n);
		if (n) m[0] = (limb) u;
		if (n > 1) m[1] = (limb) (u >> 32);
		return m;
	}
	static limbs mag_of(wide u) { return mag_of(u, u >> 32 ? 2u : (u != 0)); }
	static view significant(view a) {
		while (!a.empty() && !a.back()) a = a.first(a.size() - 1);
		return a;
	}
	static int cmp_mag(view a, view b) {
		if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
		for (std::size_t i = a.size(); i-- > 0;)
			if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
		return 0;
	}
	static limb at(view a, std::size_t i) {
		return fixed || i < a.size() ? a[i] : 0;
	}
	static limbs add_mag(view a, view b) {
		if (!fixed && a.size() < b.size()) std::swap(a, b);
		limbs r(a.size() + (fixed ? 0u : 1u));
		wide c = 0;
		for (std::size_t i = 0; i < a.size(); ++i) {
			c += (wide) a[i] + at(b, i);
			r[i] = (limb) c;
			c >>= 32;
		}
		if constexpr (!fixed) r[a.size()] = (limb) c;
		return r;
	}
	// The final borrow is discarded for words. Otherwise a >= b.
	static limbs sub_mag(view a, view b) {
		limbs r(a.size());
		wide borrow = 0;
		for (std::size_t i = 0; i < a.size(); ++i) {
			const wide d = (wide) a[i] - at(b, i) - borrow;
			r[i] = (limb) d;
			borrow = (d >> 32) & 1;
		}
		return r;
	}
	static limbs mul_mag(view a, view b) {
		if (a.empty() || b.empty()) return {};
		limbs r(fixed ? a.size() : a.size() + b.size());
		for (std::size_t i = 0; i < a.size(); ++i) {
			const std::size_t n = fixed ? a.size() - i : b.size();
			if constexpr (!fixed) work(n);
			wide c = 0;
			for (std::size_t j = 0; j < n; ++j) {
				c += (wide) a[i] * b[j] + r[i + j];
				r[i + j] = (limb) c;
				c >>= 32;
			}
			if constexpr (!fixed) r[i + n] = (limb) c;
		}
		return r;
	}
	// Writing the quotient from the top allows q to be a itself.
	static wide divide_small(view a, limb b, limbs& q) {
		wide r = 0;
		for (std::size_t i = a.size(); i-- > 0;) {
			const wide cur = (r << 32) | a[i];
			q[i] = (limb) (cur / b);
			r = cur % b;
		}
		return r;
	}
	// The quotient and remainder of a / b, for b nonzero: Knuth's
	// algorithm D (The Art of Computer Programming, vol. 2, 4.3.1), as
	// written in Hacker's Delight (divmnu) for 32-bit limbs.
	static std::pair<limbs, limbs> divmod_mag(view a, view b) {
		assert(!b.empty() && b.back());
		if (cmp_mag(a, b) < 0) return { limbs{}, limbs(a.begin(), a.end()) };
		if (b.size() == 1) {
			limbs q(a.size());
			const wide r = divide_small(a, b[0], q);
			return { std::move(q), mag_of(r) };
		}
		const std::size_t n = b.size(), m = a.size() - n;
		const wide base = (wide) 1 << 32;
		// shift both left until the divisor's top limb has its high bit
		const int s = std::countl_zero(b.back());
		auto hi = [s](limb x, limb lower) -> limb {
			return s ? (limb) ((x << s) | (lower >> (32 - s))) : x;
		};
		limbs v(n), u(a.size() + 1);
		for (std::size_t i = n - 1; i > 0; --i) v[i] = hi(b[i], b[i - 1]);
		v[0] = (limb) (b[0] << s);
		u[a.size()] = s ? (limb) (a.back() >> (32 - s)) : 0;
		for (std::size_t i = a.size() - 1; i > 0; --i)
			u[i] = hi(a[i], a[i - 1]);
		u[0] = (limb) (a[0] << s);
		limbs q(m + 1);
		for (std::size_t j = m + 1; j-- > 0;) {
			if constexpr (!fixed) work(n);
			const wide num = ((wide) u[j + n] << 32) | u[j + n - 1];
			wide qhat = num / v[n - 1], rhat = num % v[n - 1];
			while (qhat >= base
				|| qhat * v[n - 2] > ((rhat << 32) | u[j + n - 2]))
			{
				--qhat, rhat += v[n - 1];
				if (rhat >= base) break;
			}
			// u[j .. j+n] -= qhat * v
			std::int64_t k = 0, t = 0;
			for (std::size_t i = 0; i < n; ++i) {
				const wide p = qhat * v[i];
				t = (std::int64_t) u[i + j] - k
					- (std::int64_t) (p & 0xFFFFFFFFu);
				u[i + j] = (limb) t;
				k = (std::int64_t) (p >> 32) - (t >> 32);
			}
			t = (std::int64_t) u[j + n] - k;
			u[j + n] = (limb) t;
			if (t < 0) { // one too many: add v back
				--qhat;
				wide c = 0;
				for (std::size_t i = 0; i < n; ++i) {
					c += (wide) u[i + j] + v[i];
					u[i + j] = (limb) c;
					c >>= 32;
				}
				u[j + n] = (limb) (u[j + n] + c);
			}
			q[j] = (limb) qhat;
		}
		limbs r(n);
		for (std::size_t i = 0; i < n; ++i)
			r[i] = s ? (limb) ((u[i] >> s) | ((wide) u[i + 1] << (32 - s)))
				: u[i];
		return { std::move(q), std::move(r) };
	}
};

class big_int : private limb_arithmetic<false> {
	static constexpr long long ll_max = std::numeric_limits<long long>::max();
	static constexpr long long ll_min = std::numeric_limits<long long>::min();

	// The value when mag_ is empty (then neg_ is false); 0 otherwise.
	long long small_ = 0;
	// The sign and the magnitude of a value no long long other than the
	// least one holds: mag_ has at least two limbs, the last one nonzero.
	bool neg_ = false;
	limbs mag_;

public:
	big_int() = default;

	/// Any integer, exactly.
	template <std::integral T>
	big_int(T v) {
		if constexpr (std::is_signed_v<T>) {
			if ((long long) v == ll_min) neg_ = true, mag_ = mag_of((wide) ll_min);
			else small_ = (long long) v;
		} else {
			const wide u = (wide) v;
			if (u <= (wide) ll_max) small_ = (long long) u;
			else mag_ = mag_of(u);
		}
	}

	/// A decimal integer with an optional sign ("12", "-7", "+3"); nullopt
	/// for any other text.
	static std::optional<big_int> from_string(std::string_view s) {
		const bool neg = s.starts_with('-');
		if (neg || s.starts_with('+')) s.remove_prefix(1);
		auto v = from_digits(s);
		if (v && neg) v->negate();
		return v;
	}

	/// A non-empty string of digits in @p base (2, 10 or 16, with letters of
	/// either case), without a sign; nullopt for any other text.
	static std::optional<big_int> from_digits(std::string_view s,
		int base = 10)
	{
		if (s.empty()) return std::nullopt;
		limbs m;
		// in base 2 and 16 the last 32 or 8 digits are the lowest limb, and so on
		if (base != 10) {
			for (const std::size_t each = base == 2 ? 32 : 8; !s.empty();) {
				const auto low = s.substr(s.size() - std::min(each, s.size()));
				wide chunk = 0;
				if (const char* end = low.data() + low.size(); std::from_chars(
					low.data(), end, chunk, base).ptr != end) return std::nullopt;
				work(1);
				m.push_back((limb) chunk);
				s.remove_suffix(low.size());
			}
			return make(false, std::move(m));
		}
		while (!s.empty()) {
			wide chunk = 0, scale = 1;
			std::size_t n = 0; // as many digits as one limb holds
			for (; n < s.size() && scale * (wide) base
				<= std::numeric_limits<limb>::max(); ++n)
					scale *= (wide) base;
			const char* end = s.data() + n;
			if (std::from_chars(s.data(), end, chunk, base).ptr != end)
				return std::nullopt;
			s.remove_prefix(n);
			work(m.size());
			mul_add_small(m, scale, chunk);
		}
		return make(false, std::move(m));
	}

	/// The decimal digits, with a '-' when negative.
	std::string to_string() const {
		if (mag_.empty()) return std::to_string(small_);
		limbs m = mag_;
		std::string s;
		while (!m.empty()) {
			work(m.size());
			wide r = divide_small(m, 1000000000u, m);
			trim(m);
			// nine digits for each chunk but the most significant one
			for (int k = 0; k < 9; ++k) {
				s.push_back((char) ('0' + r % 10));
				r /= 10;
				if (m.empty() && r == 0) break;
			}
		}
		if (neg_) s.push_back('-');
		std::reverse(s.begin(), s.end());
		return s;
	}

	/// The number of significant bits of the magnitude, zero for 0.
	std::size_t bit_width() const {
		if (mag_.empty()) return (std::size_t) std::bit_width(
			(wide) (small_ < 0 ? -small_ : small_));
		return 32 * (mag_.size() - 1)
			+ (std::size_t) std::bit_width(mag_.back());
	}

	/// The magnitude in 32-bit limbs, least significant first.
	limbs magnitude() const {
		if (!mag_.empty()) return mag_;
		// small_ is not the least long long, so -small_ fits
		return mag_of(small_ < 0 ? (wide) -small_ : (wide) small_);
	}
	static big_int from_limbs(limbs m) { return make(false, std::move(m)); }

	/// Whether the value fits a long long.
	bool fits_long_long() const {
		return mag_.empty() || (neg_ && mag_.size() == 2 && mag_[0] == 0
			&& mag_[1] == 0x80000000u);
	}
	/// The value as a long long; it must fit (fits_long_long).
	long long to_long_long() const { return mag_.empty() ? small_ : ll_min; }

	/// -1, 0 or 1.
	int sign() const {
		if (mag_.empty()) return (small_ > 0) - (small_ < 0);
		return neg_ ? -1 : 1;
	}
	bool is_zero() const { return mag_.empty() && small_ == 0; }
	bool is_odd() const {
		return mag_.empty() ? (small_ & 1) != 0 : (mag_[0] & 1u) != 0;
	}

	/// A close double: each limb is added with a rounding, so it is not
	/// always the nearest one; +-inf beyond the range of double.
	double to_double() const { return leading_double(0); }

	/// Approximate a / b, for nonzero b. Divide before restoring the
	/// exponent so two large operands cannot produce infinity / infinity.
	friend double approximate_ratio(const big_int& a, const big_int& b) {
		assert(!b.is_zero());
		if (a.is_zero()) return 0.0;
		// Three leading limbs retain at least 65 significant bits.
		auto skip = [](const big_int& v) {
			return v.mag_.size() > 3 ? v.mag_.size() - 3 : 0;
		};
		const auto x = skip(a), y = skip(b);
		const double q = a.leading_double(x) / b.leading_double(y);
		// 2^-96 <= |q| <= 2^96. Beyond 40 limbs the result must
		// overflow or round to zero. Bound the difference before
		// converting to int, even when both operands are very long.
		const auto gap = x > y ? x - y : y - x;
		const int bits = 32 * static_cast<int>(std::min<std::size_t>(gap, 40));
		return std::ldexp(q, x > y ? bits : -bits);
	}

	/// A content hash, the same on every platform: of the sign, the number
	/// of limbs and the limbs of the magnitude.
	std::uint64_t hash() const {
		std::uint64_t seed = negative() ? 1 : 0;
		const limbs m = magnitude();
		idni::hash_combine(seed, (std::uint64_t) m.size());
		for (limb l : m) idni::hash_combine(seed, (std::uint64_t) l);
		return seed;
	}

	friend big_int operator-(const big_int& a) {
		big_int r = a;
		r.negate();
		return r;
	}
	friend big_int abs(const big_int& a) { return a.sign() < 0 ? -a : a; }

	friend big_int operator+(const big_int& a, const big_int& b) {
		if (a.mag_.empty() && b.mag_.empty() && in_half(a.small_)
			&& in_half(b.small_)) return big_int(a.small_ + b.small_);
		return add_signed(a.negative(), a.magnitude(), b.negative(),
			b.magnitude());
	}
	friend big_int operator-(const big_int& a, const big_int& b) {
		if (a.mag_.empty() && b.mag_.empty() && in_half(a.small_)
			&& in_half(b.small_)) return big_int(a.small_ - b.small_);
		return add_signed(a.negative(), a.magnitude(), !b.negative(),
			b.magnitude());
	}
	friend big_int operator*(const big_int& a, const big_int& b) {
		constexpr long long h = 1ll << 31;
		if (a.mag_.empty() && b.mag_.empty() && a.small_ > -h
			&& a.small_ < h && b.small_ > -h && b.small_ < h)
				return big_int(a.small_ * b.small_);
		return make(a.negative() != b.negative(),
			mul_mag(a.magnitude(), b.magnitude()));
	}
	/// The quotient rounded toward zero, as for the built-in integers.
	friend big_int operator/(const big_int& a, const big_int& b) {
		return divmod(a, b).first;
	}
	/// The remainder with the sign of @p a, as for the built-in integers.
	friend big_int operator%(const big_int& a, const big_int& b) {
		return divmod(a, b).second;
	}
	/// a / b and a % b at once; @p b must not be 0.
	friend std::pair<big_int, big_int> divmod(const big_int& a,
		const big_int& b)
	{
		// a precondition: no caller divides by 0 (the readers refuse a
		// zero denominator)
		assert(!b.is_zero());
		// neither is the least long long, so a / b does not overflow
		if (a.mag_.empty() && b.mag_.empty())
			return { big_int(a.small_ / b.small_),
				big_int(a.small_ % b.small_) };
		auto [q, r] = divmod_mag(a.magnitude(), b.magnitude());
		return { make(a.negative() != b.negative(), std::move(q)),
			make(a.negative(), std::move(r)) };
	}
	big_int& operator+=(const big_int& o) { return *this = *this + o; }
	big_int& operator-=(const big_int& o) { return *this = *this - o; }
	big_int& operator*=(const big_int& o) { return *this = *this * o; }
	big_int& operator/=(const big_int& o) { return *this = *this / o; }
	big_int& operator%=(const big_int& o) { return *this = *this % o; }

	/// The greatest common divisor of |a| and |b|; 0 when both are 0.
	friend big_int gcd(big_int a, big_int b) {
		if (a.negative()) a.negate();
		if (b.negative()) b.negate();
		while (!b.is_zero()) {
			if (a.mag_.empty() && b.mag_.empty()) {
				wide x = (wide) a.small_, y = (wide) b.small_;
				while (y) { const wide t = x % y; x = y; y = t; }
				return big_int(x);
			}
			big_int t = a % b;
			a = std::move(b), b = std::move(t);
		}
		return a;
	}

	/// 10 to the power @p k.
	static big_int pow10(std::size_t k) { return pow(10, k); }

	/// @p base to the power @p e.
	static big_int pow(big_int base, std::size_t e) {
		if (base == 2) { // one bit
			limbs m(e / 32 + 1);
			m.back() = (limb) 1 << e % 32;
			return make(false, std::move(m));
		}
		big_int r = 1;
		for (; e; e >>= 1) {
			if (e & 1) r *= base;
			if (e > 1) base *= base;
		}
		return r;
	}

	friend bool operator==(const big_int& a, const big_int& b) {
		return a.small_ == b.small_ && a.neg_ == b.neg_ && a.mag_ == b.mag_;
	}
	friend std::strong_ordering operator<=>(const big_int& a,
		const big_int& b)
	{
		if (a.mag_.empty() && b.mag_.empty()) return a.small_ <=> b.small_;
		const bool an = a.negative(), bn = b.negative();
		if (an != bn) return an ? std::strong_ordering::less
			: std::strong_ordering::greater;
		// Every stored magnitude exceeds every small magnitude.
		int c = a.mag_.empty() ? -1 : b.mag_.empty() ? 1
			: cmp_mag(a.mag_, b.mag_);
		if (an) c = -c;
		return c <=> 0;
	}

	friend std::ostream& operator<<(std::ostream& os, const big_int& a) {
		return os << a.to_string();
	}

private:
	double leading_double(std::size_t skip) const {
		if (mag_.empty()) return (double) small_;
		double r = 0.0;
		for (std::size_t i = mag_.size(); i-- > skip;)
			r = r * 4294967296.0 + (double) mag_[i];
		return neg_ ? -r : r;
	}

	// |v| < 2^62, so a sum or difference of two such fits a long long
	static bool in_half(long long v) {
		constexpr long long h = 1ll << 62;
		return v > -h && v < h;
	}
	bool negative() const { return mag_.empty() ? small_ < 0 : neg_; }
	// The least long long lives in mag_, so either sign fits in place.
	void negate() {
		if (mag_.empty()) small_ = -small_;
		else neg_ = !neg_;
	}
	static void trim(limbs& m) {
		m.resize(significant(m).size());
	}
	// The value of sign @p neg and magnitude @p m, in its one representation.
	static big_int make(bool neg, limbs m) {
		trim(m);
		big_int r;
		if (m.size() <= 2) {
			const wide u = m.empty() ? 0 : m[0]
				| (m.size() == 2 ? (wide) m[1] << 32 : 0);
			if (u <= (wide) ll_max) {
				r.small_ = neg ? -(long long) u : (long long) u;
				return r;
			}
		}
		r.neg_ = neg, r.mag_ = std::move(m);
		return r;
	}
	static big_int add_signed(bool an, const limbs& am, bool bn,
		const limbs& bm)
	{
		if (an == bn) return make(an, add_mag(am, bm));
		const int c = cmp_mag(am, bm);
		if (c == 0) return big_int();
		return c > 0 ? make(an, sub_mag(am, bm)) : make(bn, sub_mag(bm, am));
	}
	// m = m * mul + add, for mul and add below 2^32
	static void mul_add_small(limbs& m, wide mul, wide add) {
		wide c = add;
		for (limb& x : m) {
			c += (wide) x * mul;
			x = (limb) c;
			c >>= 32;
		}
		if (c) m.push_back((limb) c);
	}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BIG_INT_H__
