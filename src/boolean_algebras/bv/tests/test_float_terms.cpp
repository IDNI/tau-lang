// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The float core over solver terms (float/float_terms.h) and over the bits of a
// BDD (float_circuits.h) against the same core on numbers, which
// test_float_core.cpp checks against exact tables: every operand of
// float[3,2], and drawn ones up to 64 bits. A term over constants is
// simplified to its value, so no search is involved.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <type_traits>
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
	INFO("float[" << f.e << "," << f.p << "] mode " << static_cast<int>(m)
		<< " x=" << nums::digits(x) << " y=" << nums::digits(y) << " z=" << nums::digits(z));
	auto same = [](const char* op, const auto& w, const cvc5::Term& t) {
		CAPTURE(op);
		if constexpr (std::is_same_v<decltype(w), const bool&>) {
			CHECK( std::string(w ? "1" : "0") == value_of(t) );
		} else CHECK( nums::digits(w) == value_of(t) );
	};
	same("add", a.add(m, x, y), b.add(m, tx, ty));
	same("mul", a.mul(m, x, y), b.mul(m, tx, ty));
	same("div", a.div(m, x, y), b.div(m, tx, ty));
	same("sqrt", a.sqrt(m, x), b.sqrt(m, tx));
	same("round_to_integral", a.round_to_integral(m, x), b.round_to_integral(m, tx));
	same("less", a.less(x, y), b.less(tx, ty));
	same("equal", a.equal(x, y), b.equal(tx, ty));
	same("is_nan", a.is_nan(x), b.is_nan(tx));
	same("order_code", a.order_code(x), b.order_code(tx));
	if (!every) return;
	same("fma", a.fma(m, x, y, z), b.fma(m, tx, ty, tz));
	same("rem", a.rem(x, y), b.rem(tx, ty));
	const fmt to = f.e == 8 ? fmt{ 5, 11 } : fmt{ 8, 24 };
	same("convert", a.convert(m, x, to), b.convert(m, tx, to));
	const auto i = a.to_integer(x, 9, true);
	const auto j = b.to_integer(tx, 9, true);
	same("integer", i.value, j.value);
	same("exact range", i.exact_range, j.exact_range);
	same("from_integer", a.from_integer(m, x, true), b.from_integer(m, tx, true));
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
					const auto raw = draw();
					const auto e = f.bias() + draw() % 5 - 2;
					const auto exponent = ((uint64_t{ 1 } << f.e) - 1) << f.fraction();
					return nums::number(f.width(), (raw & ~exponent) | (e << f.fraction()));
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

// The open operands are interleaved high bit first. The remaining
// operands are constants in the circuit and in the numerical evaluation.
void check_circuit(const fc::call& c, size_t open, const std::vector<uint64_t>& fixed,
	size_t nodes, size_t count, auto input)
{
	const auto n = c.of.width();
	INFO(std::string(fc::operation_name(c.op)) << " #" << static_cast<int>(c.op)
		<< " mode " << static_cast<int>(c.mode) << " width " << n);
	INFO("fixed operands " << (fixed.empty() ? "" : std::to_string(fixed[0]))
		<< " " << (fixed.size() > 1 ? std::to_string(fixed[1]) : ""));
	data_bdd bdd(nodes);
	std::vector<bits> xs;
	std::vector<nums::word> x(open);
	for (size_t i = 0; i < open; ++i) xs.push_back(variables(bdd, c.of, i, open));
	for (auto v : fixed) {
		xs.push_back(fc::circuit_words::number(n, v));
		x.push_back(nums::number(n, v));
	}
	const auto r = fc::circuit(bdd, c, xs, SIZE_MAX);
	REQUIRE( r.has_value() );
	size_t wrong = 0;
	for (size_t k = 0; k < count; ++k) {
		for (size_t i = 0; i < open; ++i) x[i] = nums::number(n, input(k, i));
		CHECK( x[0].n == n );
		std::string got;
		for (size_t b = r->size(); b-- > 0; ) {
			auto at = (*r)[b];
			while (at > data_bdd::T) {
				const auto& d = bdd.nodes[at];
				at = x[d.var % open].get(n - 1 - d.var / open) ? d.hi : d.lo;
			}
			got += at == data_bdd::T ? '1' : '0';
		}
		const auto want = nums::digits(fc::evaluate<nums>(c, x));
		if (got == want) continue;
		++wrong;
		INFO("x=" << nums::digits(x[0]) << " y=" << (x.size() > 1 ? nums::digits(x[1]) : "")
			<< " z=" << (x.size() > 2 ? nums::digits(x[2]) : ""));
		CHECK( got == want );
	}
	CHECK( wrong == 0 );
}

} // namespace

TEST_SUITE("float core over the bits of a BDD") {

	TEST_CASE("an operation of variables, at every operand of float[3,2]") {
		size_t k = 0;
		for (const rounding m : all_modes) for (const auto& c : calls_of({ 3, 2 }, m)) {
			// one mode is enough where none is read, and for three operands
			// the last one takes a value at a time
			if (m != rounding::even && !fc::rounds(c.op)) continue;
			const size_t n = operands_of(c.op), open = std::min<size_t>(n, 2);
			// k advances also for calls without a third operand.
			for (uint64_t z = 0; z < (n == 3 ? 32u : 1u); z += 1 + k++ % 5) {
				std::vector<uint64_t> fixed;
				if (n == 3) fixed.push_back(z);
				check_circuit(c, open, fixed, 1 << 20, open == 2 ? 1024 : 32,
					[](size_t v, size_t i) { return (v >> (5 * i)) & 31; });
			}
		}
	}

	TEST_CASE("an operation of a variable and a number of f16") {
		std::mt19937_64 draw(754);
		for (const auto& c : calls_of({ 5, 11 }, rounding::even)) {
			std::vector<uint64_t> fixed(operands_of(c.op) - 1);
			for (auto& v : fixed) v = draw() & 0xffff;
			check_circuit(c, 1, fixed, 1 << 22, 200,
				[&](size_t, size_t) { return draw() & 0xffff; });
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
