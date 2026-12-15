// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#include "test_init.h"
#include "boolean_algebras/bv/bv_residue.h"

namespace {
using cvc5::Kind;
using cvc5::Term;
using idni::tau_lang::bv_residue::decide;
using idni::tau_lang::bv_residue::Time;

TEST_SUITE("Modular equation decision") {
	TEST_CASE("all two-bit systems of two affine equations, including nonunit pivots") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(2);
		auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
		auto c = [&](unsigned n) { return tm.mkBitVector(2, n); };
		std::vector<Term> rows;
		for (unsigned i = 0; i < 64; ++i) {
			auto ax = tm.mkTerm(Kind::BITVECTOR_MULT, {c(i & 3), x});
			auto by = tm.mkTerm(Kind::BITVECTOR_MULT, {c((i >> 2) & 3), y});
			rows.push_back(tm.mkTerm(Kind::EQUAL, {tm.mkTerm(Kind::BITVECTOR_ADD, {ax, by}), c(i >> 4)}));
		}
		for (unsigned i = 0; i < 64; ++i)
			for (unsigned j = 0; j < 64; ++j) {
				bool exists = false;
				for (unsigned u = 0; u < 4; ++u)
					for (unsigned v = 0; v < 4; ++v) {
						auto holds = [&](unsigned k) { return (((k & 3) * u + ((k >> 2) & 3) * v) & 3) == (k >> 4); };
						if (holds(i) && holds(j)) exists = true;
					}
				auto got = decide(tm.mkTerm(Kind::AND, {rows[i], rows[j]}), Time::max());
				REQUIRE(got.has_value());
				CHECK(*got == exists);
			}
	}
	TEST_CASE("quartic equations, including zero polynomials and even leading coefficients") {
		cvc5::TermManager tm;
		auto x = tm.mkConst(tm.mkBitVectorSort(2), "x");
		auto c = [&](unsigned n) { return tm.mkBitVector(2, n); };
		for (unsigned i = 0; i < 1024; ++i) {
			auto t = c(i & 3);
			for (int j = 2; j <= 8; j += 2)
				t = tm.mkTerm(Kind::BITVECTOR_ADD, {tm.mkTerm(Kind::BITVECTOR_MULT, {t, x}), c((i >> j) & 3)});
			bool exists = false;
			for (unsigned u = 0; u < 4; ++u) {
				unsigned v = i & 3;
				for (int j = 2; j <= 8; j += 2) v = (v * u + ((i >> j) & 3)) & 3;
				if (v == 0) exists = true;
			}
			auto got = decide(tm.mkTerm(Kind::EQUAL, {t, c(0)}), Time::max());
			REQUIRE(got.has_value());
			CHECK(*got == exists);
		}
	}
	TEST_CASE("a singular pivot and a shared root at the high end of a 384-bit word") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(384);
		auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
		auto bit = [&](size_t i) { return tm.mkBitVector(384, "1" + std::string(i, '0'), 2); };
		auto eq = [&](Term a, Term b) { return tm.mkTerm(Kind::EQUAL, {a, b}); };
		auto both = [&](Term a, Term b) { return decide(tm.mkTerm(Kind::AND, {a, b}), Time::max()); };
		auto sum = tm.mkTerm(Kind::BITVECTOR_ADD, {x, y});
		auto twice = tm.mkTerm(Kind::BITVECTOR_MULT, {bit(1), sum});
		auto row = eq(twice, bit(383));
		CHECK(both(row, eq(sum, bit(382))) == true);
		CHECK(both(row, eq(sum, bit(383))) == false);
		auto square = tm.mkTerm(Kind::BITVECTOR_MULT, {x, x});
		auto zero = eq(square, tm.mkBitVector(384, 0));
		CHECK(both(zero, eq(x, bit(192))) == true);
		CHECK(both(zero, eq(x, bit(191))) == false);
	}
	TEST_CASE("large widths, common roots and incomplete admission") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(384);
		auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
		auto c = [&](unsigned n) { return tm.mkBitVector(384, n); };
		auto eq = [&](Term a, Term b) { return tm.mkTerm(Kind::EQUAL, {a, b}); };
		auto square = tm.mkTerm(Kind::BITVECTOR_MULT, {x, x});
		auto a = eq(square, c(9)), b = eq(x, c(2));
		auto no = eq(square, c(5));
		CHECK(decide(a, Time::max()) == true);
		CHECK(decide(no, Time::max()) == false);
		CHECK(decide(tm.mkTerm(Kind::AND, {a, b}), Time::max()) == false);
		CHECK_FALSE(decide(a, Time::min()).has_value());
		auto wide = tm.mkConst(tm.mkBitVectorSort(385), "w");
		CHECK_FALSE(decide(eq(wide, wide), Time::max()).has_value());
		auto narrow = tm.mkConst(tm.mkBitVectorSort(8), "x");
		CHECK_FALSE(decide(tm.mkTerm(Kind::AND, {no, eq(narrow, narrow)}), Time::max()).has_value());
		auto unsupported = eq(tm.mkTerm(Kind::BITVECTOR_MULT, {x, y}), c(1));
		CHECK_FALSE(decide(tm.mkTerm(Kind::AND, {no, unsupported}), Time::max()).has_value());
		CHECK_FALSE(decide(eq(tm.mkTerm(Kind::BITVECTOR_UDIV, {x, c(0)}), c(1)), Time::max()).has_value());
		CHECK_FALSE(decide(tm.mkTerm(Kind::AND, std::vector<Term>(129, a)), Time::max()).has_value());
	}
}
} // namespace
