// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file hsb_rational.h
 * @brief Exact arbitrary-precision integers and rationals for the hsb
 * coefficients and biases.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_RATIONAL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_RATIONAL_H__

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <compare>
#include <concepts>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "utility/hashing.h"
#include "boolean_algebras/big_int.h"
#include "boolean_algebras/exact_rational.h"

namespace idni::tau_lang {

/// The integer of the hsb coefficients and biases: Tau's integer of any
/// size (big_int.h), which qlt's rationals use too.
using hsb_bigint = big_int;

// =============================================================================
/**
 * @brief Exact rational number p/q with arbitrary-precision p and q.
 *
 * Always reduced, with a positive denominator, so equal values share one
 * representation. There is no infinity and no NaN.
 */
// =============================================================================
class hsb_rational {
public:
	/// @brief Zero.
	hsb_rational() = default;

	/// @brief The integer @p v.
	template <std::integral I>
	hsb_rational(I v) : num_(v) {}

	/// @brief The integer @p v.
	hsb_rational(hsb_bigint v) : num_(std::move(v)) {}

	/// @brief @p n / @p d reduced; nullopt when @p d is zero.
	static std::optional<hsb_rational> fraction(hsb_bigint n, hsb_bigint d) {
		if (d.is_zero()) return std::nullopt;
		hsb_rational r;
		r.num_ = std::move(n);
		r.den_ = std::move(d);
		r.reduce();
		return r;
	}

	/// @brief The exact value of a finite double; nullopt for NaN or ±inf.
	static std::optional<hsb_rational> from_double(double v) {
		if (!std::isfinite(v)) return std::nullopt;
		int exp = 0;
		double frac = std::frexp(v, &exp); // v = frac * 2^exp, |frac| in [0.5, 1)
		// 53 bits make the mantissa an integer.
		auto mant = static_cast<std::int64_t>(std::ldexp(frac, 53));
		exp -= 53;
		hsb_bigint n(mant), d(1);
		hsb_bigint two_pow = pow2(static_cast<size_t>(exp < 0 ? -exp : exp));
		if (exp >= 0) n = n * two_pow; else d = two_pow;
		return fraction(std::move(n), std::move(d));
	}

	/**
	 * @brief Reads `[-]digits`, `[-]digits.digits` or `[-]digits/digits`.
	 * @return The exact value; nullopt for any other text or a zero
	 * denominator.
	 */
	static std::optional<hsb_rational> parse(std::string_view s) {
		bool neg = !s.empty() && s.front() == '-';
		if (neg) s.remove_prefix(1);
		std::optional<hsb_rational> r;
		if (auto slash = s.find('/'); slash != std::string_view::npos) {
			auto p = hsb_bigint::from_digits(s.substr(0, slash));
			auto q = hsb_bigint::from_digits(s.substr(slash + 1));
			if (!p || !q) return std::nullopt;
			r = fraction(std::move(*p), std::move(*q));
		} else if (auto dot = s.find('.'); dot != std::string_view::npos) {
			auto ip = s.substr(0, dot), fp = s.substr(dot + 1);
			auto i = hsb_bigint::from_digits(ip);
			auto f = hsb_bigint::from_digits(fp);
			if (!i || !f) return std::nullopt;
			auto scale = hsb_bigint::pow10(fp.size());
			r = fraction(*i * scale + *f, scale);
		} else if (auto i = hsb_bigint::from_digits(s)) {
			r = hsb_rational(std::move(*i));
		}
		if (r && neg) *r = -*r;
		return r;
	}

	/// @brief The numerator, of the sign of the value.
	const hsb_bigint& num() const noexcept { return num_; }
	/// @brief The denominator, always positive.
	const hsb_bigint& den() const noexcept { return den_; }

	/// @brief -1, 0 or +1.
	int sign() const noexcept { return num_.sign(); }
	/// @brief True iff the value is zero.
	bool is_zero() const noexcept { return num_.is_zero(); }
	/// @brief True iff the denominator is 1.
	bool is_integer() const noexcept { return den_ == hsb_bigint(1); }

	/// @brief The absolute value.
	hsb_rational abs() const { hsb_rational r = *this; if (r.num_.sign() < 0) r.num_ = -r.num_; return r; }

	/// @brief The negated value.
	hsb_rational operator-() const { hsb_rational r = *this; r.num_ = -r.num_; return r; }

	/// @brief The sum.
	friend hsb_rational operator+(const hsb_rational& a, const hsb_rational& b) {
		return make(a.num_ * b.den_ + b.num_ * a.den_, a.den_ * b.den_);
	}
	/// @brief The difference.
	friend hsb_rational operator-(const hsb_rational& a, const hsb_rational& b) {
		return make(a.num_ * b.den_ - b.num_ * a.den_, a.den_ * b.den_);
	}
	/// @brief The product.
	friend hsb_rational operator*(const hsb_rational& a, const hsb_rational& b) {
		return make(a.num_ * b.num_, a.den_ * b.den_);
	}
	/// @brief The quotient. @pre @p b is not zero.
	friend hsb_rational operator/(const hsb_rational& a, const hsb_rational& b) {
		assert(!b.is_zero());
		return make(a.num_ * b.den_, a.den_ * b.num_);
	}
	/// @brief Adds @p o in place.
	hsb_rational& operator+=(const hsb_rational& o) { return *this = *this + o; }
	/// @brief Subtracts @p o in place.
	hsb_rational& operator-=(const hsb_rational& o) { return *this = *this - o; }

	/// @brief Equal values.
	friend bool operator==(const hsb_rational&, const hsb_rational&) = default;

	/// @brief Numeric order.
	friend std::strong_ordering operator<=>(const hsb_rational& a,
		const hsb_rational& b)
	{
		if (a.den_ == b.den_) return a.num_ <=> b.num_;
		return a.num_ * b.den_ <=> b.num_ * a.den_;
	}

	/**
	 * @brief The exact text that hsb_rational::parse reads back: an integer
	 * as `n`, a value with a terminating decimal expansion as `n.ddd`, and
	 * any other as `p/q`; negative values carry a leading '-'.
	 */
	std::string to_string() const {
		if (is_integer()) return num_.to_string();
		// The expansion terminates iff the denominator is 2^a * 5^b.
		size_t twos = 0, fives = 0;
		hsb_bigint d = den_;
		while (!d.is_odd()) { d = divmod(d, 2).first; ++twos; }
		while (true) {
			auto [q, r] = divmod(d, 5);
			if (!r.is_zero()) break;
			d = std::move(q);
			++fives;
		}
		if (d != hsb_bigint(1)) return num_.to_string() + "/" + den_.to_string();
		size_t k = std::max(twos, fives);
		// num / den = num * (10^k / den) / 10^k.
		hsb_bigint scaled = (num_.sign() < 0 ? -num_ : num_)
			* divmod(hsb_bigint::pow10(k), den_).first;
		return exact_rational::place_decimal_point(scaled.to_string(), k,
			num_.sign() < 0);
	}

	/// @brief The text `p/q` (or `p` for an integer) for an SMT solver.
	std::string to_fraction_string() const {
		if (is_integer()) return num_.to_string();
		return num_.to_string() + "/" + den_.to_string();
	}

	/// @brief An approximation, for display and tests only.
	explicit operator double() const {
		return num_.to_double() / den_.to_double();
	}

	/// @brief Platform-independent content hash.
	std::uint64_t hash() const {
		std::uint64_t seed = num_.hash();
		idni::hash_combine(seed, den_.hash());
		return seed;
	}

private:
	hsb_bigint num_;
	hsb_bigint den_{1};

	static hsb_bigint pow2(size_t k) {
		hsb_bigint r(1), two(2);
		for (; k > 0; --k) r = r * two;
		return r;
	}

	static hsb_rational make(hsb_bigint n, hsb_bigint d) {
		hsb_rational r;
		r.num_ = std::move(n);
		r.den_ = std::move(d);
		r.reduce();
		return r;
	}

	void reduce() {
		if (den_.sign() < 0) { num_ = -num_; den_ = -den_; }
		if (num_.is_zero()) { den_ = 1; return; }
		auto g = gcd(num_, den_);
		if (g != hsb_bigint(1)) {
			num_ = divmod(num_, g).first;
			den_ = divmod(den_, g).first;
		}
	}
};

/// @brief Writes hsb_rational::to_string().
inline std::ostream& operator<<(std::ostream& os, const hsb_rational& r) {
	return os << r.to_string();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_RATIONAL_H__
