// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md
#include "test_init.h"
#include "boolean_algebras/bv/bv_identity.h"

namespace {
using cvc5::Kind;
using cvc5::Term;
using idni::tau_lang::bv_identity::Clock;
using idni::tau_lang::bv_identity::decide;

TEST_SUITE("Polynomial disequalities") {
	TEST_CASE("all two-bit bivariate quadratics agree with direct evaluation") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(2);
		auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
		auto c = [&](unsigned n) { return tm.mkBitVector(2, n); };
		auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
		std::array<Term,6> basis{c(1), x, y, mul(x,x), mul(x,y), mul(y,y)};
		for (unsigned key = 0; key < 4096; ++key) {
			std::array<unsigned,6> a{};
			auto p = c(0);
			for (unsigned j = 0; j < a.size(); ++j) {
				a[j] = (key >> (2*j)) & 3;
				p = tm.mkTerm(Kind::BITVECTOR_ADD, {p,mul(c(a[j]),basis[j])});
			}
			bool different = false;
			for (unsigned u = 0; u < 4; ++u)
				for (unsigned v = 0; v < 4; ++v)
					different |= (a[0]+a[1]*u+a[2]*v+a[3]*u*u+a[4]*u*v+a[5]*v*v)%4 != 0;
			auto q = tm.mkTerm(Kind::DISTINCT, {p,c(0)});
			auto result = decide(q, Clock::time_point::max());
			REQUIRE(result.has_value());
			CHECK(*result == different);
		}
	}

	TEST_CASE("factorial divisibility, mixed products and both disequality encodings") {
		for (unsigned w : {1u, 2u, 3u, 8u, 17u, 32u, 63u, 64u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(w);
			auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y"), z = tm.mkConst(s, "z");
			auto c = [&](uint64_t n) { return tm.mkBitVector(w, n); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
			auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a,b}); };
			auto sub = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_SUB, {a,b}); };
			auto check = [&](Term a, Term b, bool expected) {
				auto eq = tm.mkTerm(Kind::EQUAL, {a,b});
				auto neg = tm.mkTerm(Kind::NOT, {eq});
				auto ne = tm.mkTerm(Kind::DISTINCT, {a,b});
				CHECK(decide(ne, Clock::time_point::max()) == expected);
				CHECK(decide(neg, Clock::time_point::max()) == expected);
				CHECK_FALSE(decide(eq, Clock::time_point::max()).has_value());
				CHECK_FALSE(decide(neg, Clock::time_point::min()).has_value());
			};
			auto f = mul(x,sub(x,c(1)));
			check(f,c(0),w > 1);
			check(mul(f,c(uint64_t(1) << (w-1))),c(0),false);
			auto g = mul(y,sub(y,c(1)));
			check(mul(f,g),c(0),w > 2);
			check(mul(mul(f,g),z),c(0),w > 2);
			check(mul(sub(x,z),add(y,z)),sub(add(mul(x,y),mul(sub(x,y),z)),mul(z,z)),false);
			check(mul(x,tm.mkTerm(Kind::BITVECTOR_NEG, {y})),sub(c(0),mul(x,y)),false);
			check(mul(x,y),mul(x,z),true);
		}
	}

	TEST_CASE("the slot and depth limits count repeated occurrences") {
		using trial = idni::tau_lang::bv_identity::Trial;
		cvc5::TermManager tm;
		auto x = tm.mkConst(tm.mkBitVectorSort(16), "x");
		auto check = [&](const Term& t) {
			auto q = tm.mkTerm(Kind::DISTINCT, {t, tm.mkBitVector(16, 0)});
			return decide(q, Clock::time_point::max());
		};
		// n operands, n-1 additions and the right-hand zero use 2n slots.
		std::vector<Term> terms(trial::slots / 2, x);
		CHECK(check(tm.mkTerm(Kind::BITVECTOR_ADD, terms)) == true);
		terms.push_back(x);
		CHECK_FALSE(check(tm.mkTerm(Kind::BITVECTOR_ADD, terms)).has_value());

		// Visit the same negation first near the root, then at the depth limit.
		auto shared = tm.mkTerm(Kind::BITVECTOR_NEG, {x});
		auto deep = shared;
		for (unsigned i = 1; i < trial::max_depth; ++i)
			deep = tm.mkTerm(Kind::BITVECTOR_NEG, {deep});
		CHECK_FALSE(check(tm.mkTerm(Kind::BITVECTOR_ADD, {shared, deep})).has_value());
	}

	TEST_CASE("decline out-of-scope operations, variables and resource limits") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(16);
		auto x = tm.mkConst(s, "x");
		auto decline = [&](Term t) {
			auto q = tm.mkTerm(Kind::DISTINCT, {t,tm.mkBitVector(t.getSort().getBitVectorSize(),0)});
			CHECK_FALSE(decide(q, Clock::time_point::max()).has_value());
		};
		decline(tm.mkConst(tm.mkBitVectorSort(65),"wide"));
		decline(tm.mkVar(s,"bound"));
		decline(tm.mkTerm(Kind::BITVECTOR_AND, {x,x}));
		decline(tm.mkTerm(Kind::BITVECTOR_UDIV, {x,x}));
		std::vector<Term> xs;
		for (int i = 0; i < 9; ++i) xs.push_back(tm.mkConst(s, "x" + std::to_string(i)));
		decline(tm.mkTerm(Kind::BITVECTOR_ADD,xs));
		xs.pop_back();
		auto p = tm.mkTerm(Kind::BITVECTOR_MULT,xs);
		decline(tm.mkTerm(Kind::BITVECTOR_MULT,{p,p}));
	}
}
} // namespace
