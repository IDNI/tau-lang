// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The limb arithmetic of exact integers and floating-point words.

#include "test_init.h"
#include <bit>
#include <climits>
#include <cstdint>
#include <random>
#include <vector>
#include "boolean_algebras/big_int.h"
#include "boolean_algebras/bv/float/float_words.h"
#include "utility/hashing.h"

using namespace idni::tau_lang;

namespace {

big_int B(const char* s) { return *big_int::from_string(s); }

// Values of every size the representation distinguishes: long longs, the
// ends of long long, and values of two to nine limbs, of both signs.
std::vector<big_int> samples() {
	std::vector<big_int> v = { 0, 1, -1, 2, -2, 7, -7, 1000000000,
		LLONG_MAX, LLONG_MIN, LLONG_MAX - 1, LLONG_MIN + 1,
		(1ll << 31) - 1, 1ll << 31, -(1ll << 31), 1ll << 62, -(1ll << 62),
		B("9223372036854775808"), B("-9223372036854775809"),
		B("18446744073709551615"), B("18446744073709551616"),
		B("340282366920938463463374607431768211455"),
		B("-79228162514264337593543950336") };
	// a linear congruential sequence of 1 to 9 limbs
	std::uint64_t x = 0x2545F4914F6CDD1Dull;
	for (int k = 0; k < 40; ++k) {
		big_int r = 0;
		const int limbs = 1 + k % 9;
		for (int i = 0; i < limbs; ++i) {
			x = x * 6364136223846793005ull + 1442695040888963407ull;
			r = r * big_int(1ll << 32) + big_int((long long) (x >> 32));
		}
		v.push_back(k % 2 ? -r : r);
	}
	return v;
}

} // namespace

TEST_SUITE("big_int") {

	TEST_CASE("fixed-width arithmetic agrees with unsigned integers") {
		using W = float_core::numbers;
		std::mt19937_64 draw(754);
		for (unsigned n = 1; n <= 64; ++n) {
			const std::uint64_t mask = UINT64_MAX >> (64 - n);
			for (int k = 0; k < 64; ++k) {
				const std::uint64_t a = draw() & mask;
				const std::uint64_t b = k == 0 ? 0 : (draw() & mask);
				CAPTURE(n); CAPTURE(a); CAPTURE(b);
				auto word = [=](std::uint64_t v) {
					return W::number(n, v & mask);
				};
				const auto x = word(a), y = word(b);
				CHECK(W::add(x, y) == word(a + b));
				CHECK(W::sub(x, y) == word(a - b));
				CHECK(W::mul(x, y) == word(a * b));
				CHECK(W::ult(x, y) == (a < b));
				CHECK(W::udiv(x, y) == word(b ? a / b : mask));
				CHECK(W::urem(x, y) == word(b ? a % b : a));
				CHECK(big_int::from_limbs(x.limb) == big_int(a));
				const big_int neg = -big_int(a);
				CHECK(W::word(n, neg.magnitude()) == x);
				CHECK(neg.bit_width() == (std::size_t) std::bit_width(a));
			}
		}
	}

	TEST_CASE("padded words keep their width through division") {
		using W = float_core::numbers;
		// (2^64 + 1)^2 = 2^128 + 2^65 + 1.
		const W::word a(161, { 1, 0, 1 }), square(161, { 1, 0, 2, 0, 1 });
		const W::word zero(161);
		CHECK(W::mul(a, a) == square);
		CHECK(W::udiv(square, a) == a);
		CHECK(W::urem(square, a) == zero);
		CHECK(W::udiv(square, zero) == W::bnot(zero));
		CHECK(W::urem(square, zero) == square);
		CHECK(big_int::from_limbs(square.limb).bit_width() == 129);
	}

	TEST_CASE("reads and prints decimal integers") {
		CHECK(B("0").to_string() == "0");
		CHECK(B("-0").to_string() == "0");
		CHECK(B("+12").to_string() == "12");
		CHECK(B("000123").to_string() == "123");
		const char* big = "-123456789012345678901234567890123456789";
		CHECK(B(big).to_string() == big);
		CHECK(B("1000000000000000000000000000").to_string()
			== "1000000000000000000000000000");
		for (const char* bad : { "", "-", "+", "1x", "--1", "1.5", " 1" })
			CHECK_FALSE(big_int::from_string(bad).has_value());
	}

	TEST_CASE("holds every integer type exactly") {
		CHECK(big_int(LLONG_MIN).to_string() == "-9223372036854775808");
		CHECK(big_int(ULLONG_MAX).to_string() == "18446744073709551615");
		CHECK(big_int((unsigned) 7) == 7);
		CHECK(big_int(LLONG_MIN).fits_long_long());
		CHECK(big_int(LLONG_MIN).to_long_long() == LLONG_MIN);
		CHECK_FALSE(big_int(ULLONG_MAX).fits_long_long());
		CHECK_FALSE((big_int(LLONG_MIN) - 1).fits_long_long());
		CHECK((big_int(LLONG_MAX) + 1 - 1).to_long_long() == LLONG_MAX);
	}

	TEST_CASE("arithmetic past long long") {
		CHECK((big_int(LLONG_MAX) + 1).to_string() == "9223372036854775808");
		CHECK((big_int(LLONG_MIN) - 1).to_string() == "-9223372036854775809");
		CHECK((-big_int(LLONG_MIN)).to_string() == "9223372036854775808");
		CHECK((big_int(LLONG_MAX) * LLONG_MAX).to_string()
			== "85070591730234615847396907784232501249");
		CHECK(big_int::pow(2, 100).to_string()
			== "1267650600228229401496703205376");
		CHECK(big_int::pow(-3, 3) == -27);
		CHECK(big_int::pow(5, 0) == 1);
	}

	TEST_CASE("division rounds toward zero, as the built-in one") {
		for (long long a : { 7ll, -7ll, 6ll, -6ll, 0ll })
			for (long long b : { 2ll, -2ll, 3ll, -3ll }) {
				CAPTURE(a); CAPTURE(b);
				CHECK(big_int(a) / b == a / b);
				CHECK(big_int(a) % b == a % b);
			}
		const big_int n = B("-100000000000000000000000000001");
		CHECK((n / B("10000000000000000000")).to_string() == "-10000000000");
		CHECK((n % B("10000000000000000000")).to_string() == "-1");
	}

	TEST_CASE("gcd") {
		CHECK(gcd(big_int(0), big_int(0)) == 0);
		CHECK(gcd(big_int(-12), big_int(18)) == 6);
		CHECK(gcd(big_int(LLONG_MIN), big_int(0)).to_string()
			== "9223372036854775808");
		const big_int p = B("170141183460469231731687303715884105727");
		CHECK(gcd(p * 6, p * -4) == p * 2);
	}

	TEST_CASE("the operations agree with each other on values of every size") {
		const auto v = samples();
		for (const auto& a : v)
			for (const auto& b : v) {
				CAPTURE(a); CAPTURE(b);
				CHECK(a + b - b == a);
				CHECK(a - b + b == a);
				CHECK(a + b == b + a);
				CHECK(a * b == b * a);
				CHECK((a < b) + (a == b) + (b < a) == 1);
				CHECK((a < b) == ((a - b).sign() < 0));
				if (b.is_zero()) continue;
				const auto [q, r] = divmod(a, b);
				CHECK(q * b + r == a);
				CHECK(abs(r) < abs(b));
				CHECK((r.is_zero() || r.sign() == a.sign()));
				CHECK(a * b / b == a);
				const big_int g = gcd(a, b);
				CHECK(g > 0);
				CHECK((a % g).is_zero());
				CHECK((b % g).is_zero());
				CHECK(gcd(a / g, b / g) == 1);
				CHECK(*big_int::from_string(a.to_string()) == a);
			}
	}

	TEST_CASE("the hash is of the sign, the limb count and the limbs") {
		// as hsb's integer hashed before it became big_int
		auto limb_hash = [](bool neg, std::vector<std::uint64_t> limbs) {
			std::uint64_t seed = neg ? 1 : 0;
			idni::hash_combine(seed, (std::uint64_t) limbs.size());
			for (auto l : limbs) idni::hash_combine(seed, l);
			return seed;
		};
		CHECK(big_int(0).hash() == limb_hash(false, {}));
		CHECK(big_int(-5).hash() == limb_hash(true, { 5 }));
		CHECK(big_int(LLONG_MIN).hash() == limb_hash(true, { 0, 0x80000000u }));
		CHECK(B("18446744073709551616").hash() == limb_hash(false, { 0, 0, 1 }));
		CHECK((big_int(LLONG_MAX) + 1).hash()
			== (big_int(LLONG_MAX) + 2 - 1).hash());
	}

	TEST_CASE("the members hsb reads its literals and prints with") {
		CHECK(big_int::from_digits("0123")->to_string() == "123");
		for (const char* bad : { "", "-1", "+1", "1-" })
			CHECK_FALSE(big_int::from_digits(bad).has_value());
		CHECK(big_int::pow10(20).to_string() == "100000000000000000000");
		CHECK(big_int(-3).is_odd());
		CHECK_FALSE(big_int(LLONG_MIN).is_odd());
		CHECK((big_int(LLONG_MAX) + 2).is_odd());
		// -7 and 2^70 are doubles exactly, so the bits are compared: an ==
		// of doubles is an error under -Wfloat-equal
		auto bits = [](double d) { return std::bit_cast<std::uint64_t>(d); };
		CHECK(bits(big_int(-7).to_double()) == bits(-7.0));
		CHECK(bits(big_int::pow(2, 70).to_double())
			== bits(1180591620717411303424.0));
	}
}
