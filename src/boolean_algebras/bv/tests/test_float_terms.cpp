// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The float core over solver terms (float/float_terms.h) and over the bits of a
// BDD (float_circuits.h) against the same core on numbers, which
// test_float_core.cpp checks against exact tables: every operand of
// float[3,2], and drawn ones up to 64 bits. A term over constants is
// simplified to its value, so no search is involved.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <random>
#include <string>
#include <vector>

#include "boolean_algebras/bv/bv_ba.h"
#include "boolean_algebras/bv/float/float_terms.h"
#include "boolean_algebras/bv/float/float_words.h"
#include "floating_point/float_circuits.h"

namespace {

// (the names format and numbers are also the standard library's, which a test
// has in scope)
namespace fc = idni::tau_lang::float_core;
using fmt = fc::format;
using nums = fc::numbers;
using fc::rounding;
using on_numbers = fc::core<nums>;
using on_terms = fc::core<fc::solver_terms>;

constexpr rounding all_modes[] = { rounding::even, rounding::away, rounding::up,
	rounding::down, rounding::zero };

cvc5::Term term_of(const nums::word& w) {
	return cvc5_term_manager.mkBitVector(static_cast<uint32_t>(w.n),
		nums::digits(w), 2);
}

/// The value of a term over constants, in binary digits or true or false.
std::string value_of(const cvc5::Term& t) {
	const cvc5::Term v = normalize_bv(t);
	if (v.isBooleanValue()) return v.getBooleanValue() ? "1" : "0";
	return v.isBitVectorValue() ? v.getBitVectorValue(2) : v.toString();
}

/// Every operation on x, y and z, by the two instances.
void compare(const fmt& f, rounding m, const nums::word& x,
	const nums::word& y, const nums::word& z, bool every)
{
	const on_numbers a(f);
	const on_terms b(f);
	const auto tx = term_of(x), ty = term_of(y), tz = term_of(z);
	CAPTURE(f.e);
	CAPTURE(f.p);
	CAPTURE(static_cast<int>(m));
	CAPTURE(nums::digits(x));
	CAPTURE(nums::digits(y));
	auto same = [](const nums::word& w, const cvc5::Term& t) {
		CHECK( nums::digits(w) == value_of(t) ); };
	auto same_bit = [](bool w, const cvc5::Term& t) {
		CHECK( std::string(w ? "1" : "0") == value_of(t) ); };
	same(a.add(m, x, y), b.add(m, tx, ty));
	same(a.mul(m, x, y), b.mul(m, tx, ty));
	same(a.div(m, x, y), b.div(m, tx, ty));
	same(a.sqrt(m, x), b.sqrt(m, tx));
	same(a.round_to_integral(m, x), b.round_to_integral(m, tx));
	same_bit(a.less(x, y), b.less(tx, ty));
	same_bit(a.equal(x, y), b.equal(tx, ty));
	same_bit(a.is_nan(x), b.is_nan(tx));
	same(a.order_code(x), b.order_code(tx));
	if (!every) return;
	same(a.fma(m, x, y, z), b.fma(m, tx, ty, tz));
	same(a.rem(x, y), b.rem(tx, ty));
	const fmt to = f.e == 8 ? fmt{ 5, 11 } : fmt{ 8, 24 };
	same(a.convert(m, x, to), b.convert(m, tx, to));
	const auto i = a.to_integer(x, 9, true);
	const auto j = b.to_integer(tx, 9, true);
	same(i.value, j.value);
	same_bit(i.exact_range, j.exact_range);
	same(a.from_integer(m, x, true), b.from_integer(m, tx, true));
}

} // namespace

TEST_SUITE("float core over solver terms") {

	TEST_CASE("every operand of float[3,2]") {
		const fmt f{ 3, 2 };
		for (std::uint64_t x = 0; x < 32; ++x)
			for (std::uint64_t y = 0; y < 32; ++y)
				compare(f, all_modes[(x + y) % 5], nums::number(5, x),
					nums::number(5, y), nums::number(5, x ^ y),
					(x + y) % 4 == 0);
	}

	TEST_CASE("drawn operands of wider formats") {
		std::mt19937_64 draw(754);
		for (const fmt f : { fmt{ 4, 4 }, fmt{ 5, 11 },
			fmt{ 8, 24 }, fmt{ 11, 53 } })
			for (int k = 0; k < 12; ++k) {
				// exponents near each other, so that the digits meet
				auto one = [&] {
					const auto n = f.width();
					auto w = nums::number(n, draw());
					const auto e = nums::number(n, f.bias()
						+ draw() % 5 - 2);
					w = nums::band(w, nums::bnot(nums::shl(
						nums::number(n, (1u << f.e) - 1),
						nums::number(n, f.fraction()))));
					return nums::bor(w, nums::shl(e,
						nums::number(n, f.fraction())));
				};
				compare(f, all_modes[k % 5], one(), one(), one(), k % 3 == 0);
			}
	}

	TEST_CASE("the solver proves a sum of variables commutes") {
		const fmt f{ 3, 3 };
		const on_terms c(f);
		auto& tm = cvc5_term_manager;
		const auto s = tm.mkBitVectorSort(static_cast<uint32_t>(f.width()));
		const auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
		cvc5::Solver solver(tm);
		solver.setLogic("QF_BV");
		solver.assertFormula(tm.mkTerm(cvc5::Kind::DISTINCT, {
			c.add(rounding::even, x, y), c.add(rounding::even, y, x) }));
		CHECK( solver.checkSat().isUnsat() );
	}
}

namespace {

using bits = bit_circuits::bits;
using fc::operation;

/// Every operation that is no test, for the format @p f.
std::vector<fc::call> calls_of(const fmt& f, rounding m) {
	std::vector<fc::call> r;
	for (int i = 1; i < static_cast<int>(operation::feq); ++i) {
		fc::call c;
		c.op = static_cast<operation>(i);
		c.mode = m;
		c.of = f;
		if (c.op == operation::convert) c.to = { 4, 4 };
		if (c.op == operation::to_unsigned || c.op == operation::to_signed)
			c.width = 6;
		r.push_back(c);
	}
	return r;
}

size_t operands_of(operation op) {
	switch (op) {
	case operation::add: case operation::sub: case operation::mul:
	case operation::div: case operation::min: case operation::max:
	case operation::rem: case operation::copysign: return 2;
	case operation::fma: return 3;
	default: return 1;
	}
}

/// The operand @p i of @p f, its bits those of @p i among the operands taken
/// in turn, the highest first.
bits variables(data_bdd& bdd, const fmt& f, size_t i, size_t operands) {
	const size_t n = f.width();
	bits r(n);
	for (size_t b = 0; b < n; ++b) r[b] = bdd.var(
		static_cast<uint32_t>((n - 1 - b) * operands + i));
	return r;
}

/// The digits the bits @p r are when operand i of @p f is @p x[i].
std::string value_at(const data_bdd& bdd, const bits& r, const fmt& f,
	const std::vector<nums::word>& x)
{
	std::string s;
	for (size_t b = r.size(); b-- > 0; ) {
		data_bdd::id at = r[b];
		while (at > data_bdd::T) {
			const auto& d = bdd.nodes[at];
			const std::string digits = nums::digits(x[d.var % x.size()]);
			at = digits[d.var / x.size()] == '1' ? d.hi : d.lo;
		}
		s += at == data_bdd::T ? '1' : '0';
	}
	CHECK( x[0].n == f.width() );
	return s;
}

} // namespace

TEST_SUITE("float core over the bits of a BDD") {

	TEST_CASE("an operation of variables, at every operand of float[3,2]") {
		const fmt f{ 3, 2 };
		size_t k = 0;
		for (const rounding m : all_modes) for (const auto& c : calls_of(f, m)) {
			// one mode is enough where none is read, and for three operands
			// the last one takes a value at a time
			if (m != rounding::even && !fc::rounds(c.op)) continue;
			const size_t n = operands_of(c.op), open = std::min<size_t>(n, 2);
			CAPTURE(static_cast<int>(c.op));
			CAPTURE(static_cast<int>(m));
			for (uint64_t z = 0; z < (n == 3 ? 32u : 1u); z += 1 + k++ % 5) {
				data_bdd bdd(1 << 20);
				std::vector<bits> xs;
				for (size_t i = 0; i < open; ++i)
					xs.push_back(variables(bdd, f, i, open));
				if (n == 3) xs.push_back(
					fc::circuit_words::number(f.width(), z));
				const auto r = fc::circuit(bdd, c, xs, SIZE_MAX);
				REQUIRE( r.has_value() );
				bool all = true;
				for (uint64_t v = 0; v < (open == 2 ? 1024u : 32u); ++v) {
					std::vector<nums::word> x{ nums::number(5, v & 31) };
					if (open == 2) x.push_back(nums::number(5, v >> 5));
					const std::string got = value_at(bdd, *r, f, x);
					if (n == 3) x.push_back(nums::number(5, z));
					const std::string want = nums::digits(
						fc::evaluate<nums>(c, x));
					if (got != want) CHECK( got == want );
					all = all && got == want;
				}
				CHECK( all );
			}
		}
	}

	TEST_CASE("an operation of a variable and a number of f16") {
		const fmt f{ 5, 11 };
		std::mt19937_64 draw(754);
		for (const auto& c : calls_of(f, rounding::even)) {
			const size_t n = operands_of(c.op);
			CAPTURE(static_cast<int>(c.op));
			data_bdd bdd(1 << 22);
			std::vector<bits> xs{ variables(bdd, f, 0, 1) };
			std::vector<nums::word> x{ nums::number(16, 0) };
			while (xs.size() < n) {
				const uint64_t v = draw() & 0xffff;
				xs.push_back(fc::circuit_words::number(16, v));
				x.push_back(nums::number(16, v));
			}
			const auto r = fc::circuit(bdd, c, xs, SIZE_MAX);
			REQUIRE( r.has_value() );
			for (int k = 0; k < 200; ++k) {
				x[0] = nums::number(16, draw() & 0xffff);
				CHECK( value_at(bdd, *r, f, { x[0] })
					== nums::digits(fc::evaluate<nums>(c, x)) );
			}
		}
	}

	TEST_CASE("a table with no room gives no bits") {
		const fmt f{ 5, 11 };
		data_bdd bdd(1 << 20);
		fc::call c;
		c.op = operation::mul;
		c.of = f;
		const std::vector<bits> xs{ variables(bdd, f, 0, 2),
			variables(bdd, f, 1, 2) };
		CHECK( !fc::circuit(bdd, c, xs, 5000).has_value() );
		CHECK( !bdd.full );
		data_bdd small(2000);
		const std::vector<bits> ys{ variables(small, f, 0, 2),
			variables(small, f, 1, 2) };
		CHECK( !fc::circuit(small, c, ys, SIZE_MAX).has_value() );
		CHECK( small.full );
	}
}
