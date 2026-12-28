// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The float core on numbers (floating_point/float_core.h, float/float_words.h) against
// tables computed on exact rationals (tests/numeric_oracle): every operand of
// float[3,2], float[3,3] and float[4,4] in the five rounding modes, and single
// cases at 16, 32, 64 and 128 bits.

#ifdef TAU_FLOAT_CORE_STANDALONE // the test alone, without the library
#	define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#	include "doctest.h"
#else
#	include "test_init.h"
#endif

#include <map>
#include <string>
#include <string_view>

#include "floating_point/float_core.h"
#include "boolean_algebras/bv/float/float_text.h"
#include "boolean_algebras/bv/float/float_words.h"
#include "float_core_tables.h"

namespace {

// (the names format and numbers are also the standard library's, which a test
// has in scope)
namespace fc = idni::tau_lang::float_core;
using fmt = fc::format;
using nums = fc::numbers;
using fc::rounding;
using core_t = fc::core<nums>;
using word = nums::word;

constexpr fmt small[] = { { 3, 2 }, { 3, 3 }, { 4, 4 } };
/// The first operands of one row of a two-operand operation.
constexpr unsigned block = 16;

/// The hash the tables hold: FNV-1a over the bytes of each result.
struct hash {
	std::uint64_t h = 0xcbf29ce484222325;
	void add(const word& w) {
		for (std::size_t i = 0; i < (w.n + 7) / 8; ++i)
			h = (h ^ ((w.limb[i / 4] >> (8 * (i % 4))) & 255))
				* 0x100000001b3;
	}
};

word binary(const core_t& c, std::string_view op, rounding m, const word& x,
	const word& y)
{
	if (op == "add") return c.add(m, x, y);
	if (op == "sub") return c.sub(m, x, y);
	if (op == "mul") return c.mul(m, x, y);
	if (op == "div") return c.div(m, x, y);
	if (op == "rem") return c.rem(x, y);
	REQUIRE( op == "classes" );
	const bool bits[] = { c.less(x, y), c.less_equal(x, y), c.equal(x, y),
		nums::ult(c.order_code(x), c.order_code(y)), c.is_nan(x),
		c.is_infinite(x), c.is_zero(x), c.is_normal(x), c.is_subnormal(x),
		c.is_finite(x) };
	word r(10);
	for (std::size_t i = 0; i < 10; ++i) if (bits[i]) r.set(i);
	return r;
}

/// The word of @p n bits written in hexadecimal.
word of_hex(std::size_t n, std::string_view s) {
	word r(n);
	for (std::size_t i = 0; i < s.size(); ++i) {
		const char c = s[s.size() - 1 - i];
		const int d = c <= '9' ? c - '0' : c - 'a' + 10;
		for (std::size_t b = 0; b < 4; ++b)
			if ((d >> b) & 1) r.set(4 * i + b);
	}
	return r;
}

std::uint64_t hash_of(const float_core_tables::row& r) {
	const fmt f{ static_cast<std::size_t>(r.e),
		static_cast<std::size_t>(r.p) };
	const core_t c(f);
	const auto m = static_cast<rounding>(r.mode);
	const std::size_t n = f.width();
	const unsigned size = 1u << n;
	const std::string_view op = r.op;
	auto x_of = [n](unsigned x) { return nums::number(n, x); };
	hash h;
	if (op == "fma") {
		for (unsigned y = 0; y < size; ++y)
			for (unsigned z = 0; z < size; ++z)
				h.add(c.fma(m, x_of(r.first), x_of(y), x_of(z)));
	} else if (op == "sqrt" || op == "integral" || op == "convert") {
		for (unsigned x = 0; x < size; ++x)
			h.add(op == "sqrt" ? c.sqrt(m, x_of(x))
				: op == "integral" ? c.round_to_integral(m, x_of(x))
				: c.convert(m, x_of(x), small[r.first]));
	} else if (op.starts_with("from_")) {
		for (unsigned i = 0; i < (1u << r.first); ++i)
			h.add(c.from_integer(m, nums::number(r.first, i),
				op == "from_signed"));
	} else if (op.starts_with("to_")) {
		for (unsigned x = 0; x < size; ++x) {
			const auto i = c.to_integer(x_of(x), r.first,
				op == "to_signed");
			h.add(nums::concat(nums::number(1,
				i.exact_range ? 0 : 1), i.value));
		}
	} else for (unsigned x = r.first; x < r.first + block; ++x)
		for (unsigned y = 0; y < size; ++y)
			h.add(binary(c, op, m, x_of(x), x_of(y)));
	return h.h;
}

} // namespace

TEST_SUITE("float core on numbers") {

	TEST_CASE("every operand of the small formats") {
		std::map<std::string, int> asked;
		for (const auto& r : float_core_tables::rows) {
			CAPTURE(std::string(r.op));
			CAPTURE(r.mode);
			CAPTURE(r.e);
			CAPTURE(r.p);
			CAPTURE(r.first);
			CHECK( hash_of(r) == r.hash );
			++asked[r.op];
		}
		// add sub mul div rem classes sqrt integral convert fma, and to and
		// from signed and unsigned integers
		CHECK( asked.size() == 14 );
	}

	TEST_CASE("single cases at 16, 32, 64 and 128 bits") {
		for (const auto& t : float_core_tables::cases) {
			const fmt f{ static_cast<std::size_t>(t.e),
				static_cast<std::size_t>(t.p) };
			const fmt to{ static_cast<std::size_t>(t.to_e),
				static_cast<std::size_t>(t.to_p) };
			const core_t c(f);
			const auto m = static_cast<rounding>(t.mode);
			const word x = of_hex(f.width(), t.x), y = of_hex(f.width(), t.y),
				z = of_hex(f.width(), t.z);
			const std::string_view op = t.op;
			const word got = op == "fma" ? c.fma(m, x, y, z)
				: op == "sqrt" ? c.sqrt(m, x)
				: op == "integral" ? c.round_to_integral(m, x)
				: op == "convert" ? c.convert(m, x, to)
				: binary(c, op, m, x, y);
			CAPTURE(std::string(t.op));
			CAPTURE(t.mode);
			CAPTURE(t.e);
			CAPTURE(std::string(t.x));
			CAPTURE(std::string(t.y));
			CHECK( nums::digits(got)
				== nums::digits(of_hex(to.width(), t.result)) );
		}
	}

	TEST_CASE("an exponent moves the point back over as many digits as are written") {
		const fmt f16{ 5, 11 };
		auto read = [&](const std::string& s) {
			const auto r = fc::read_float(s, f16);
			REQUIRE( r.value );
			return nums::digits(*r.value);
		};
		const std::string one = read("1.0");
		CHECK( read("0." + std::string(1000000, '0') + "1e1000001") == one );
		CHECK( read("0x0." + std::string(250000, '0') + "1p1000004")
			== one );
		// an exponent past every number of digits
		CHECK( read("1e-99999999999999999999") == read("0.0") );
		CHECK_FALSE( fc::read_float("1e99999999999999999999", f16).value );
	}

	TEST_CASE("a text that is no constant says why, and one that is gives its bits") {
		const fmt f16{ 5, 11 };
		auto says = [&](std::string_view s, std::string_view what) {
			const auto r = fc::read_float(s, f16);
			CAPTURE(std::string(s));
			CAPTURE(r.error);
			CHECK_FALSE( r.value );
			CHECK( r.error.find(what) != std::string::npos );
		};
		says("#b", "no bits are written");
		says("#x", "no bits are written");
		says("#b102", "not bits");
		says("#b-1", "not bits");
		says("#x3g", "not bits");
		says("#x10000", "has more bits than");
		says("", "holds no digit");
		says(".", "holds no digit");
		says("-", "holds no digit");
		says("0x.p1", "holds no digit");
		says("1.2.3", "is no floating-point constant");
		says("1a", "is no floating-point constant");
		says("--1", "is no floating-point constant");
		says("0x1.8", "needs an exponent");
		says("0x1.002p1", "is not exact in");
		says("65520", "is beyond");
		auto read = [&](std::string_view s) {
			const auto r = fc::read_float(s, f16);
			REQUIRE( r.value );
			return nums::digits(*r.value);
		};
		// 1.5 = 0 01111 1000000000
		for (std::string_view s : { "1.5", "1.50", "15e-1", ".15E1", "0x1.8p0",
			"0X.Cp+1", "0xcP-3", "#x3e00", "#x3E00", "#x000003e00",
			"#b11111000000000" })
		{
			CAPTURE(std::string(s));
			CHECK( read(s) == "0011111000000000" );
		}
	}

	TEST_CASE("the formats that are types") {
		CHECK( fc::is_format(3, 2) );
		CHECK( fc::is_format(3, 3) );
		CHECK( fc::is_format(5, 11) );
		CHECK( fc::is_format(8, 24) );
		CHECK( fc::is_format(11, 53) );
		CHECK( fc::is_format(15, 113) );
		CHECK_FALSE( fc::is_format(2, 2) );
		CHECK_FALSE( fc::is_format(2, 3) );
		CHECK_FALSE( fc::is_format(3, 4) );
		CHECK_FALSE( fc::is_format(3, 5) );
		CHECK_FALSE( fc::is_format(8, 1) );
		CHECK_FALSE( fc::is_format(16, 24) );
		CHECK_FALSE( fc::is_format(15, 114) );
	}
}
