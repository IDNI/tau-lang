// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"

#include <bit>
#include <random>

#include "backends/bdds/boolean_expr.h"

using namespace idni::tau_lang;

namespace {

using expr = boolean_expr;
using kind = boolean_expr::kind;

expr a(uint32_t i) { return expr::literal(i, true); }
expr no(expr x) { return expr::complement(std::move(x)); }

// a ^ b, each operand written twice
expr differ(const expr& x, const expr& y) {
	return expr::join(expr::meet(x, no(y)), expr::meet(no(x), y));
}

bool eval(const expr& e, uint32_t assignment) {
	switch (e.op) {
	case kind::zero: return false;
	case kind::one: return true;
	case kind::atom: return assignment >> e.atom & 1;
	case kind::negation: return !eval(e.args[0], assignment);
	case kind::conjunction:
		return eval(e.args[0], assignment) && eval(e.args[1], assignment);
	case kind::disjunction:
		return eval(e.args[0], assignment) || eval(e.args[1], assignment);
	case kind::symmetric_difference:
		return eval(e.args[0], assignment) != eval(e.args[1], assignment);
	}
	return false;
}

data_bdd::id build(boolean_shortener& s, const expr& e) {
	switch (e.op) {
	case kind::zero: return data_bdd::F;
	case kind::one: return data_bdd::T;
	case kind::atom: return s.bdd.var(e.atom);
	case kind::negation: return s.bdd.neg(build(s, e.args[0]));
	case kind::conjunction:
		return s.bdd.conj(build(s, e.args[0]), build(s, e.args[1]));
	case kind::disjunction:
		return s.bdd.disj(build(s, e.args[0]), build(s, e.args[1]));
	case kind::symmetric_difference:
		return s.bdd.exor(build(s, e.args[0]), build(s, e.args[1]));
	}
	return data_bdd::F;
}

std::optional<expr> shorter(const expr& e) {
	boolean_shortener s;
	return s.shorter(build(s, e), e.occurrences());
}

expr random_expr(std::mt19937& rng, uint32_t atoms, unsigned depth) {
	if (!depth || rng() % 5 == 0) return a((uint32_t)(rng() % atoms));
	switch (rng() % 4) {
	case 0: return no(random_expr(rng, atoms, depth - 1));
	case 1: return expr::meet(random_expr(rng, atoms, depth - 1),
			random_expr(rng, atoms, depth - 1));
	case 2: return expr::join(random_expr(rng, atoms, depth - 1),
			random_expr(rng, atoms, depth - 1));
	default: return differ(random_expr(rng, atoms, depth - 1),
			random_expr(rng, atoms, depth - 1));
	}
}

} // namespace

TEST_SUITE("boolean_shortener") {
	TEST_CASE("an expression that writes each atom once stays") {
		CHECK(!shorter(a(0)));
		CHECK(!shorter(no(a(0))));
		CHECK(!shorter(no(expr::meet(a(0), a(1)))));
		CHECK(!shorter(expr::meet(a(0), expr::join(a(1), no(a(2))))));
	}

	TEST_CASE("a function of one atom is 0, 1, the atom or its complement") {
		// c & c' & c' | (c' | c) & c
		const expr c = a(0), v = expr::join(
			expr::meet(expr::meet(c, no(c)), no(c)),
			expr::meet(expr::join(no(c), c), c));
		auto s = shorter(v);
		REQUIRE(s.has_value());
		CHECK(s->op == kind::atom);
		s = shorter(no(v));
		REQUIRE(s.has_value());
		CHECK(s->op == kind::negation);
		CHECK(s->occurrences() == 1);
		s = shorter(expr::meet(v, no(v)));
		REQUIRE(s.has_value());
		CHECK(s->op == kind::zero);
		s = shorter(expr::join(v, no(v)));
		REQUIRE(s.has_value());
		CHECK(s->op == kind::one);
	}

	TEST_CASE("a part of a value: c & (c & s)' is c & s'") {
		auto s = shorter(expr::meet(a(0), no(expr::meet(a(0), a(1)))));
		REQUIRE(s.has_value());
		CHECK(s->op == kind::conjunction);
		CHECK(s->occurrences() == 2);
	}

	TEST_CASE("a shared atom is written once") {
		auto s = shorter(expr::join(expr::meet(a(0), a(1)),
			expr::meet(a(0), a(2))));
		REQUIRE(s.has_value());
		CHECK(s->occurrences() == 3);
	}

	TEST_CASE("the shorter expression is the same function") {
		std::mt19937 rng(7);
		size_t shortened = 0;
		for (size_t n = 0; n < 3000; ++n) {
			const uint32_t atoms = 1 + (uint32_t)(rng() % 6);
			const expr e = random_expr(rng, atoms, 5);
			const auto s = shorter(e);
			if (!s) continue;
			++shortened;
			CHECK(s->occurrences() < e.occurrences());
			bool same = true;
			for (uint32_t x = 0; x < (1u << atoms); ++x)
				same = same && eval(e, x) == eval(*s, x);
			CHECK(same);
			// and shortening it again finds nothing or less
			if (auto t = shorter(*s))
				CHECK(t->occurrences() < s->occurrences());
		}
		CHECK(shortened > 1000);
	}

	// A cover needs 8192 clauses, twice the bound. Each bit can
	// change the answer, so fourteen occurrences are necessary.
	TEST_CASE("a parity past the cover bound writes each atom once") {
		expr e = a(0);
		for (uint32_t i = 1; i < 14; ++i) e = differ(e, a(i));
		boolean_shortener s;
		const auto f = build(s, e);
		auto x = s.shorter(f, e.occurrences());
		REQUIRE(x.has_value());
		CHECK(x->occurrences() == 14);
		for (uint32_t bits = 0; bits < (1u << 14); ++bits)
			CHECK(eval(*x, bits) == bool(std::popcount(bits) & 1));
	}
}
