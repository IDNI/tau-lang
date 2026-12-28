// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_RATIONAL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_RATIONAL_H__

#include <cassert>
#include <compare>
#include <concepts>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>

#include "utility/hashing.h"
#include "boolean_algebras/exact_rational.h"

namespace idni::tau_lang {

using hsb_bigint = big_int;

/// Exact, finite coefficients and biases of halfspaces.
class hsb_rational : private exact_rational::ratio {
	hsb_rational(ratio v) : ratio(std::move(v)) {}

public:
	hsb_rational() = default;
	template <std::integral I>
	hsb_rational(I v) : ratio(v) {}
	hsb_rational(hsb_bigint v) : ratio(std::move(v)) {}

	static std::optional<hsb_rational> fraction(hsb_bigint n, hsb_bigint d) {
		if (d.is_zero()) return std::nullopt;
		return hsb_rational(ratio(std::move(n), std::move(d)));
	}

	/// Only a leading minus and digits on both sides of a point or slash.
	static std::optional<hsb_rational> parse(std::string_view s) {
		const bool neg = s.starts_with('-');
		if (neg) s.remove_prefix(1);
		auto sep = s.find('/');
		if (sep == std::string_view::npos) sep = s.find('.');
		auto n = hsb_bigint::from_digits(s.substr(0, sep));
		if (!n) return std::nullopt;
		if (sep == std::string_view::npos)
			return hsb_rational(neg ? -*n : std::move(*n));
		const auto tail = s.substr(sep + 1);
		auto d = hsb_bigint::from_digits(tail);
		if (!d) return std::nullopt;
		if (s[sep] == '.') {
			auto scale = hsb_bigint::pow10(tail.size());
			*n = *n * scale + *d;
			*d = std::move(scale);
		}
		return fraction(neg ? -*n : std::move(*n), std::move(*d));
	}

	const hsb_bigint& num() const noexcept { return p; }
	const hsb_bigint& den() const noexcept { return q; }
	int sign() const noexcept { return p.sign(); }
	bool is_zero() const noexcept { return p.is_zero(); }
	bool is_integer() const noexcept { return q == 1; }

	hsb_rational abs() const { return sign() < 0 ? -*this : *this; }
	hsb_rational operator-() const {
		hsb_rational r = *this;
		r.p = -r.p;
		return r;
	}

	friend hsb_rational operator+(const hsb_rational& a, const hsb_rational& b) {
		return a.sum(b);
	}
	friend hsb_rational operator-(const hsb_rational& a, const hsb_rational& b) {
		return ratio(a.p * b.q - b.p * a.q, a.q * b.q);
	}
	friend hsb_rational operator*(const hsb_rational& a, const hsb_rational& b) {
		return ratio(a.p * b.p, a.q * b.q);
	}
	friend hsb_rational operator/(const hsb_rational& a, const hsb_rational& b) {
		assert(!b.is_zero());
		return ratio(a.p * b.q, a.q * b.p);
	}
	hsb_rational& operator+=(const hsb_rational& o) { return *this = *this + o; }
	hsb_rational& operator-=(const hsb_rational& o) { return *this = *this - o; }

	friend bool operator==(const hsb_rational&, const hsb_rational&) = default;
	friend std::strong_ordering operator<=>(const hsb_rational& a,
		const hsb_rational& b)
	{
		return a.compare(b);
	}

	std::string to_string() const { return text(notation::decimal); }
	/// SMT solvers take a fraction even when the decimal terminates.
	std::string to_fraction_string() const { return text(notation::fraction); }

	explicit operator double() const { return approximate_ratio(p, q); }

	std::uint64_t hash() const {
		std::uint64_t seed = p.hash();
		idni::hash_combine(seed, q.hash());
		return seed;
	}
};

inline std::ostream& operator<<(std::ostream& os, const hsb_rational& r) {
	return os << r.to_string();
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__HSB__HSB_RATIONAL_H__
