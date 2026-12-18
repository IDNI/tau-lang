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
	TEST_CASE("an outer factor shrinks the grid before a large child is built") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(64);
		auto c = [&](uint64_t n) { return tm.mkBitVector(64, n); };
		auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
		auto sub = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_SUB, {a,b}); };
		auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a,b}); };
		auto check = [&](Term a, Term b) {
			return decide(tm.mkTerm(Kind::DISTINCT, {a,b}), Clock::time_point::max());
		};
		std::vector<Term> xs;
		for (unsigned i = 0; i < 8; ++i) xs.push_back(tm.mkConst(s, "x" + std::to_string(i)));
		auto p = tm.mkTerm(Kind::BITVECTOR_ADD, xs);
		auto square = mul(p,p);
		auto f = sub(mul(square,square),p);
		auto high = c(uint64_t(1) << 63);
		auto half = c(uint64_t(1) << 62);
		CHECK(check(mul(high,f),c(0)) == false);
		CHECK(check(mul(f,high),c(0)) == false);
		CHECK(check(mul(mul(c(2),f),half),c(0)) == false);
		CHECK(check(mul(high,add(f,xs[0])),c(0)) == true);
		CHECK(check(add(xs[0],mul(f,high)),xs[0]) == false);
		CHECK(check(mul(f,c(0)),c(0)) == false);
		CHECK(check(mul(mul(f,high),c(2)),c(0)) == false);
		CHECK(check(mul(f,sub(xs[0],xs[0])),c(0)) == false);
		CHECK(check(mul(f,half),c(0)) == true);
		CHECK_FALSE(check(mul(c(0),tm.mkTerm(Kind::BITVECTOR_AND,xs)),c(0)).has_value());
	}

	TEST_CASE("full-width evaluation, additive lower bound and wrapping literals") {
		cvc5::TermManager tm;
		for (unsigned w = 1; w <= 64; ++w) {
			auto x = tm.mkConst(tm.mkBitVectorSort(w), "x");
			auto c = [&](uint64_t n) { return tm.mkBitVector(w, n); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
			auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a,b}); };
			auto test = [&](Term a, bool different) {
				auto q = tm.mkTerm(Kind::DISTINCT, {a,c(0)});
				CHECK(decide(q, Clock::time_point::max()) == different);
			};
			auto high = c(uint64_t(1) << (w - 1));
			auto neg = tm.mkTerm(Kind::BITVECTOR_NEG, {high});
			test(mul(high,x), true);
			test(mul(add(high,high),x), false);
			test(mul(neg,add(mul(x,x),x)), false);
			if (w > 1) {
				auto half = c(uint64_t(1) << (w - 2));
				// x=2 refutes x^2-x modulo 4 despite agreement at 0 and 1.
				auto f = tm.mkTerm(Kind::BITVECTOR_SUB, {mul(x,x),x});
				test(mul(add(half,high),f), true);
				test(mul(add(half,half),f), false);
				test(mul(c(~uint64_t(0) >> (64-w)),f), true);
			}
		}
	}
	TEST_CASE("combine coefficients only for the same word term") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(32);
		auto c = [&](uint64_t n) { return tm.mkBitVector(32,n); };
		auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
		auto sub = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_SUB, {a,b}); };
		auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a,b}); };
		auto check = [&](Term a, Term b) {
			return decide(tm.mkTerm(Kind::DISTINCT, {a,b}), Clock::time_point::max());
		};
		auto x = tm.mkConst(s, "x"), other = tm.mkConst(s, "x");
		REQUIRE(x != other);
		CHECK(check(sub(mul(c(3),x),mul(c(3),other)),c(0)) == true);
		std::vector<Term> xs{x};
		for (unsigned i = 1; i < 7; ++i) xs.push_back(tm.mkConst(s, "x" + std::to_string(i)));
		auto p = tm.mkTerm(Kind::BITVECTOR_ADD, xs);
		auto q = mul(p,p);
		auto f = mul(q,q);
		const uint64_t high = uint64_t(1) << 31;
		auto a = sub(mul(c(high+1),f),f);
		CHECK(check(a,mul(c(high),p)) == false);
		CHECK(check(a,c(0)) == true);
		CHECK(check(add(mul(f,c(high-1)),f),mul(p,c(high))) == false);
		CHECK(check(add(mul(f,c(high)),mul(c(high),f)),c(0)) == false);
		// Three operands must not be mistaken for a binary scalar product.
		auto full = tm.mkTerm(Kind::BITVECTOR_MULT, {c(3),x,other});
		CHECK(check(sub(full,mul(c(3),x)),c(0)) == true);
	}

	TEST_CASE("project correlated forms without discarding a nonunit direction") {
		cvc5::TermManager tm;
		constexpr unsigned width = 16;
		// The linear term of a fourth power contributes two more factors.
		constexpr unsigned shift = width - 2;
		auto s = tm.mkBitVectorSort(width);
		auto c = [&](uint64_t n) { return tm.mkBitVector(width, n); };
		auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a, b}); };
		auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a, b}); };
		auto fourth = [&](Term a) { auto b = mul(a, a); return mul(b, b); };
		auto check = [&](Term a, Term b) {
			return decide(tm.mkTerm(Kind::DISTINCT, {a, b}), Clock::time_point::max());
		};
		std::vector<Term> xs;
		for (unsigned i = 0; i < idni::tau_lang::bv_identity::Trial::variables; ++i)
			xs.push_back(tm.mkConst(s, "v" + std::to_string(i)));
		auto p = add(add(xs[0], xs[1]), xs[2]);
		auto sum = [&](unsigned last) {
			Term value = c(0);
			for (size_t i = 3; i < xs.size(); ++i) {
				auto factor = c(uint64_t(1) << (i + 1 == xs.size() ? last : shift));
				value = add(value, fourth(add(p, mul(factor, xs[i]))));
			}
			return value;
		};
		auto expected = mul(c(xs.size() - 3), fourth(p));
		CHECK(check(sum(shift), expected) == false);
		CHECK(check(sum(shift - 1), expected) == true);
		// Only the second variable survives modulo two.
		auto odd = add(mul(c(2), xs[0]), xs[1]);
		CHECK(check(mul(c(uint64_t(1) << (width - 1)), odd), c(0)) == true);
		// Even columns can still matter at full width.
		auto shifted = add(p, mul(c(2), xs.back()));
		CHECK(check(mul(shifted, shifted), mul(p, p)) == true);
	}

	TEST_CASE("a projected product can vanish with a nonzero leading coefficient") {
		for (unsigned w : {63u, 64u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(w);
			auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
			auto check = [&](unsigned n, bool repeat_zero, Term rhs) {
				std::vector<Term> factors;
				for (unsigned i = 0; i < n; ++i) {
					if (!i || (repeat_zero && i % 16 == 0)) factors.push_back(x);
					else factors.push_back(tm.mkTerm(Kind::BITVECTOR_SUB,
						{x, tm.mkBitVector(w, i)}));
				}
				auto p = tm.mkTerm(Kind::BITVECTOR_MULT, factors);
				auto lhs = tm.mkTerm(Kind::BITVECTOR_ADD, {y, p});
				auto q = tm.mkTerm(Kind::DISTINCT, {lhs, rhs});
				return decide(q, Clock::time_point::max());
			};
			// 64! has 63 factors of two. At width 64 the first mismatch is x=64.
			CHECK(check(64, false, y) == (w == 64));
			if (w != 64) continue;
			// Replacing roots divisible by 16 with zero saves slots. For 16 | x
			// the first four powers of two contribute 33+17+9+5 = 64 factors.
			// Otherwise the valuations are unchanged. 65! has 63 twos and 66! has 64.
			CHECK(check(65, true, y) == true);
			CHECK(check(66, true, y) == false);
			CHECK_FALSE(check(67, true, y).has_value());
			// With y still present, testing only x would accept a false identity.
			CHECK_FALSE(check(66, true, tm.mkBitVector(w, 0)).has_value());
		}
	}

	TEST_CASE("one axis fits through the last program slot") {
		using trial = idni::tau_lang::bv_identity::Trial;
		cvc5::TermManager tm;
		auto x = tm.mkConst(tm.mkBitVectorSort(64), "x");
		auto power = [&](size_t n) {
			return tm.mkTerm(Kind::BITVECTOR_MULT, std::vector<Term>(n, x));
		};
		auto check = [&](Term a, Term b) {
			return decide(tm.mkTerm(Kind::DISTINCT, {a, b}), Clock::time_point::max());
		};
		auto neg = tm.mkTerm(Kind::BITVECTOR_NEG, {power(32)});
		CHECK(check(power(64), tm.mkTerm(Kind::BITVECTOR_MULT, {neg, neg})) == false);
		// n loads, n-1 multiplications and the right hand zero fill the
		// program. The value at x = 1 already refutes the identity.
		auto zero = tm.mkBitVector(64, 0);
		CHECK(check(power(trial::slots / 2), zero) == true);
		CHECK_FALSE(check(power(trial::slots / 2 + 1), zero).has_value());

		// x(x+y)^9 needs 66 projected points or 65 support points.
		// Pad to a full program so the multi-axis allowance fits only 64.
		auto y = tm.mkConst(x.getSort(), "y");
		std::vector<Term> factors(9, tm.mkTerm(Kind::BITVECTOR_ADD, {x, y}));
		factors.push_back(x);
		auto p = tm.mkTerm(Kind::BITVECTOR_MULT, factors);
		// Nine additions with two loads each, one x, nine products and zero.
		constexpr size_t used = 9 * 3 + 1 + 9 + 1;
		std::vector<Term> sum{p};
		sum.resize(1 + (trial::slots - used) / 2, zero);
		CHECK_FALSE(check(tm.mkTerm(Kind::BITVECTOR_ADD, sum), zero).has_value());
	}
}
} // namespace
