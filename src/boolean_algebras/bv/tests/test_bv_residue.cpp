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
		auto product = eq(tm.mkTerm(Kind::BITVECTOR_MULT, {x, y}), c(1));
		CHECK(decide(tm.mkTerm(Kind::AND, {no, product}), Time::max()) == false);
		CHECK_FALSE(decide(eq(tm.mkTerm(Kind::BITVECTOR_UDIV, {x, c(0)}), c(1)), Time::max()).has_value());
		CHECK_FALSE(decide(tm.mkTerm(Kind::AND, std::vector<Term>(129, a)), Time::max()).has_value());
	}
	TEST_CASE("affine links and mixed products match every two-bit assignment") {
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(2);
		auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y");
		auto c = [&](unsigned k) { return tm.mkBitVector(2, k); };
		auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a, b}); };
		auto sum = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a, b}); };
		auto eq = [&](Term a, Term b) { return tm.mkTerm(Kind::EQUAL, {a, b}); };
		for (unsigned a = 1; a < 4; ++a) for (unsigned b = 1; b < 4; ++b)
		for (unsigned v = 0; v < 4; ++v) for (unsigned w = 0; w < 4; ++w) {
			auto row = eq(sum(mul(c(a), x), mul(c(b), y)), c(v));
			auto product = eq(mul(x, y), c(w));
			bool exists = false;
			for (unsigned i = 0; i < 4; ++i)
				for (unsigned j = 0; j < 4; ++j)
					exists |= (a*i + b*j) % 4 == v && i*j % 4 == w;
			for (bool reverse : {false, true}) {
				auto q = reverse ? tm.mkTerm(Kind::AND, {product, row})
					: tm.mkTerm(Kind::AND, {row, product});
				auto result = decide(q, Time::max());
				REQUIRE(result.has_value());
				CHECK(*result == exists);
			}
		}
	}

	TEST_CASE("links keep cycle equations and independent components keep distinct roots") {
		for (unsigned width : {4u, 24u, 127u, 384u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(width);
			auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y"), z = tm.mkConst(s, "z");
			auto c = [&](unsigned k) { return tm.mkBitVector(width, k); };
			auto eq = [&](Term a, unsigned b) { return tm.mkTerm(Kind::EQUAL, {a, c(b)}); };
			auto sum = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a, b}); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a, b}); };
			auto check = [&](const std::vector<Term>& rows) {
				return decide(tm.mkTerm(Kind::AND, rows), Time::max());
			};
			// x=3, y=2 and z=1. The first two rows force x-z=2.
			auto xy = eq(sum(x,y), 5), yz = eq(sum(y,z), 3);
			auto xz = tm.mkTerm(Kind::BITVECTOR_SUB, {x,z});
			auto product = eq(mul(x,y), 6);
			CHECK(check({xy, yz, product, eq(xz, 2)}) == true);
			CHECK(check({xy, yz, product, eq(xz, 3)}) == false);
			CHECK(check({xy, yz, eq(mul(mul(x,y),mul(z,z)), 6)}) == true);
			CHECK(check({eq(mul(x,x), 9), eq(mul(y,y), 4)}) == true);
			CHECK(check({eq(mul(x,x), 5), eq(mul(y,y), 4)}) == false);
			CHECK(check({eq(mul(x,x), 5), eq(mul(y,z), 4)}) == false);
			// After y = -2*x the other row has no unit pivot.
			CHECK(check({eq(sum(mul(c(2),x),y), 0), eq(sum(y,mul(c(2),z)), 0),
				eq(mul(x,z), 0)}) == true);
			// Products in opposite orders have the same monomial key.
			auto diff = tm.mkTerm(Kind::BITVECTOR_SUB, {mul(x,y), mul(y,x)});
			CHECK(decide(eq(diff, 0), Time::max()) == true);
			CHECK(decide(eq(diff, 1), Time::max()) == false);
			// Two links can both require a nonunit scale. The residual
			// row is still checked against the original product.
			CHECK(check({eq(sum(mul(c(2),x),y), 8), eq(sum(y,z), 3), product}) == true);
		}
	}

	TEST_CASE("singular cells, independent corrections and dyadic normalization") {
		for (unsigned width : {13u, 24u, 64u, 129u, 384u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(width);
			auto x = tm.mkConst(s, "x"), y = tm.mkConst(s, "y"), z = tm.mkConst(s, "z");
			auto c = [&](unsigned k) { return tm.mkBitVector(width, k); };
			auto eq = [&](Term a, unsigned k) { return tm.mkTerm(Kind::EQUAL, {a, c(k)}); };
			auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a,b}); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
			auto both = [&](Term a, Term b) { return tm.mkTerm(Kind::AND, {a,b}); };
			auto xy = mul(x,y), xx = mul(x,x), yy = mul(y,y);
			auto sum = add(xx,yy);
			// The first witness needs more than three bits.
			CHECK(decide(eq(sum, 325), Time::max()) == true);
			CHECK(decide(eq(sum, 11), Time::max()) == false);
			CHECK(decide(eq(mul(c(8),xy), 104), Time::max()) == true);
			CHECK(decide(eq(mul(c(8),xy), 105), Time::max()) == false);
			CHECK(decide(both(eq(xy,119), eq(mul(x,z),91)), Time::max()) == true);
			// Same parity row, incompatible higher bits. Independent
			// lifts of the two equations would give a false positive.
			CHECK_FALSE(decide(both(eq(xy,1),eq(xy,9)), Time::max()).has_value());
			// A surviving singular cell is not a contradiction. x=y=8 works.
			CHECK_FALSE(decide(eq(mul(xx,yy),4096), Time::max()).has_value());
			// At r=0, x^2 + 8x + 64 has a gradient divisible by 8.
			// Dividing by 64 leaves t^2 + t + 1 for x=8t, always odd.
			auto bad = add(add(xx,mul(c(8),x)),mul(c(128),y));
			auto q = tm.mkTerm(Kind::EQUAL, {add(bad,c(64)),c(0)});
			CHECK_FALSE(decide(q, Time::max()).has_value());
			CHECK_FALSE(decide(eq(xy,119), Time::min()).has_value());
			idni::tau_lang::bv_residue::Trial trial(Time::max());
			REQUIRE(trial.read(eq(xy,119)));
			trial.products = trial.max_products;
			CHECK_FALSE(trial.sat().has_value());
		}
	}

	TEST_CASE("totality requires an output for every input") {
		using idni::tau_lang::bv_residue::total;
		for (unsigned w : {5u, 24u, 64u, 129u, 384u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(w);
			auto x = tm.mkVar(s, "x"), y = tm.mkVar(s, "y"), z = tm.mkVar(s, "z");
			auto c = [&](unsigned n) { return tm.mkBitVector(w, n); };
			auto eq = [&](Term a, Term b) { return tm.mkTerm(Kind::EQUAL, {a,b}); };
			auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD, {a,b}); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT, {a,b}); };
			auto bind = [&](Kind k, Term v, Term q) {
				return tm.mkTerm(k, {tm.mkTerm(Kind::VARIABLE_LIST, {v}),q});
			};
			auto prefix = [&](Term body) { return bind(Kind::FORALL,x,bind(Kind::EXISTS,y,body)); };
			auto check = [&](Term body) { return total(prefix(body), Time::max()); };
			auto unit = eq(mul(add(mul(c(2),x),c(1)),y),c(1));
			CHECK(check(unit) == true);
			CHECK(check(eq(mul(x,y),c(1))) == false);
			CHECK(check(eq(mul(y,y),x)) == false);
			CHECK(check(eq(mul(c(6),y),mul(c(2),x))) == true);
			CHECK(check(eq(x,c(0))) == false);
			CHECK(check(eq(y,c(0))) == true);
			auto split = [&](unsigned n) {
				return bind(Kind::EXISTS,z,tm.mkTerm(Kind::AND, {
					eq(x,add(y,z)),eq(y,mul(c(n),z))}));
			};
			CHECK(check(split(2)) == true);
			CHECK(check(split(3)) == false);
			// A condition on x alone cannot be repaired by choosing y.
			if (w > 5) CHECK(check(eq(mul(c(8),x),c(0))) == false);
			// A singular low cell can still have one response valid
			// everywhere. Here the responses range from 1 to x^3.
			auto xy = mul(x,y), xx = mul(x,x);
			for (auto rhs : {x, xx, mul(xx,x), mul(xx,xx)})
				CHECK(check(eq(xy,rhs)) == true);
			auto together = [&](Term a, Term b) { return tm.mkTerm(Kind::AND, {a,b}); };
			// Distinct rows cannot choose y independently.
			CHECK(check(together(eq(xy,x),eq(xy,xx))) != true);
			CHECK(check(together(eq(xy,x),eq(xy,x))) == true);
			// The output occurs quadratically. y=0 works but is outside
			// this sufficient rule. No impossibility may be inferred.
			if (w > 6) CHECK_FALSE(check(eq(xy,mul(y,y))).has_value());
			auto diff = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_SUB, {a,b}); };
			auto changed = eq(mul(diff(x,z),y),diff(xx,mul(z,z)));
			auto universal = [&](Term q) { return bind(Kind::FORALL,x,bind(Kind::FORALL,z,
				bind(Kind::EXISTS,y,q))); };
			CHECK(total(universal(changed), Time::max()) == true);
			auto joint = bind(Kind::EXISTS,z,together(eq(xy,xx),eq(add(y,z),c(13))));
			CHECK(check(joint) == true);
			if (w > 6) {
				// These right sides agree as functions but differ formally.
				// The shared zero response works on every input.
				auto high = tm.mkBitVector(w,"1"+std::string(w-1,'0'),2);
				auto zero = mul(high,diff(xx,x));
				auto q = together(eq(xy,c(0)),eq(xy,zero));
				CHECK(check(q) == true);
				// There is no response at x=0. Matching just the leading
				// coefficient would wrongly ignore the constant term.
				CHECK(check(eq(xy,add(xx,c(8)))) != true);
			}
			CHECK_FALSE(total(prefix(unit), Time::min()).has_value());
			CHECK_FALSE(total(bind(Kind::EXISTS,y,unit), Time::max()).has_value());
			CHECK_FALSE(total(bind(Kind::FORALL,x,bind(Kind::EXISTS,x,eq(x,x))),
				Time::max()).has_value());
			CHECK_FALSE(check(eq(tm.mkConst(s,"free"),x)).has_value());
			CHECK_FALSE(check(eq(z,x)).has_value());
			CHECK_FALSE(check(bind(Kind::FORALL,z,eq(z,y))).has_value());
			CHECK_FALSE(check(eq(tm.mkTerm(Kind::BITVECTOR_AND,{x,y}),x)).has_value());
		}
	}

	TEST_CASE("integer-valued responses and shared divisibility constraints") {
		using idni::tau_lang::bv_residue::total;
		for (unsigned w : {4u, 8u, 24u, 64u, 129u, 384u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(w);
			auto x = tm.mkVar(s,"x"), u = tm.mkVar(s,"u");
			auto y = tm.mkVar(s,"y"), z = tm.mkVar(s,"z");
			auto c = [&](unsigned n) { return tm.mkBitVector(w,n); };
			auto eq = [&](Term a, Term b) { return tm.mkTerm(Kind::EQUAL,{a,b}); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT,{a,b}); };
			auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD,{a,b}); };
			auto sub = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_SUB,{a,b}); };
			auto both = [&](Term a, Term b) { return tm.mkTerm(Kind::AND,{a,b}); };
			auto check = [&](Term body) {
				auto xs = tm.mkTerm(Kind::VARIABLE_LIST,{x,u});
				auto ys = tm.mkTerm(Kind::VARIABLE_LIST,{y,z});
				auto q = tm.mkTerm(Kind::FORALL,{xs,tm.mkTerm(Kind::EXISTS,{ys,body})});
				return total(q,Time::max());
			};
			auto t = mul(x,sub(x,c(1))), twice = mul(c(2),y);
			auto high = tm.mkBitVector(w,"1"+std::string(w-1,'0'),2);
			CHECK(check(eq(twice,t)) == true);
			CHECK(check(eq(twice,add(t,c(1)))) == false);
			CHECK(check(eq(mul(c(4),y),t)) == false);
			CHECK(check(eq(mul(c(8),y),mul(t,mul(sub(x,c(2)),sub(x,c(3)))))) == true);
			CHECK(check(eq(twice,mul(u,t))) == true);
			CHECK(check(eq(twice,mul(x,u))) == false);
			CHECK(check(both(eq(twice,t),eq(add(y,z),x))) == true);
			CHECK(check(both(eq(twice,t),eq(twice,add(t,high)))) == false);
			CHECK(check(both(eq(twice,t),eq(mul(c(4),y),mul(c(2),t)))) == true);
			CHECK(check(eq(mul(x,twice),mul(x,t))) == true);
			auto mixed = add(twice,mul(c(4),mul(x,z)));
			CHECK(check(both(eq(mixed,t),eq(mul(c(4),z),mul(c(4),x)))) == true);
			CHECK(check(both(eq(mixed,t),eq(mixed,add(t,high)))) == false);
			// Degree four is necessary in the constant case at wide widths.
			CHECK(check(eq(y,mul(t,t))) == true);
			// No output column can repair an input-only obstruction.
			CHECK(check(eq(mul(high,t),c(0))) == true);
			CHECK(check(eq(mul(high,u),c(0))) == false);
		}
	}

	TEST_CASE("Newton admission, exhaustion and a total relation outside the cubic bound") {
		using idni::tau_lang::bv_residue::Trial;
		using idni::tau_lang::bv_residue::total;
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(32);
		auto x = tm.mkVar(s,"x"), y = tm.mkVar(s,"y");
		auto c = [&](unsigned n) { return tm.mkBitVector(32,n); };
		auto eq = [&](Term a, Term b) { return tm.mkTerm(Kind::EQUAL,{a,b}); };
		auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT,{a,b}); };
		auto add = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_ADD,{a,b}); };
		auto t = tm.mkTerm(Kind::BITVECTOR_SUB,{mul(x,x),x});
		auto twice = mul(c(2),y);
		Trial trial(Time::max());
		trial.symbols.emplace(x,0);
		trial.symbols.emplace(y,1);
		REQUIRE(trial.read(eq(twice,t)));
		trial.transforms = Trial::max_transforms - 3;
		CHECK(trial.fixed_image_response(1) == true);
		CHECK(trial.transforms == Trial::max_transforms);
		trial.transforms = Trial::max_transforms - 2;
		CHECK_FALSE(trial.fixed_image_response(1).has_value());
		CHECK_FALSE(trial.polynomial_response(1, Trial::Basis::binomial));
		trial.transforms = 0;
		trial.deadline = Time::min();
		CHECK_FALSE(trial.fixed_image_response(1).has_value());

		// Distinct square-free indices need one column each.
		Trial grid(Time::max());
		REQUIRE(grid.accept_width(x));
		for (uint8_t i = 0; i < 16; ++i) grid.symbols.emplace(tm.mkVar(s),i);
		grid.symbols.emplace(y,16);
		grid.eq.resize(1);
		auto& row = grid.eq[0];
		row[{16}] = 1;
		for (uint8_t i = 0; i < 16; ++i)
			for (uint8_t j = i + 1; j < 16; ++j) row[{i,j}] = 1;
		for (uint8_t i = 0; i < 8; ++i) row[{i}] = 1;
		CHECK(grid.fixed_image_response(16) == true);
		row[{8}] = 1;
		CHECK_FALSE(grid.fixed_image_response(16).has_value());

		// The varying odd unit preserves the image even though no cubic works.
		auto unit = add(c(1),mul(c(2),x));
		auto body = eq(mul(twice,unit),t);
		auto xs = tm.mkTerm(Kind::VARIABLE_LIST,{x});
		auto ys = tm.mkTerm(Kind::VARIABLE_LIST,{y});
		auto q = tm.mkTerm(Kind::FORALL,{xs,tm.mkTerm(Kind::EXISTS,{ys,body})});
		Trial moving(Time::max());
		moving.symbols = trial.symbols;
		REQUIRE(moving.read(body));
		CHECK_FALSE(moving.polynomial_response(1, Trial::Basis::binomial));
		CHECK(moving.fixed_image_response(1) == true);
		CHECK(total(q,Time::max()) == true);
		// An even perturbation need not belong to twice the image.
		// At x = 3 the left side is a multiple of eight, the right side six.
		Trial unsafe(Time::max());
		unsafe.symbols = trial.symbols;
		auto bad = eq(mul(twice,add(c(1),x)),t);
		REQUIRE(unsafe.read(bad));
		CHECK_FALSE(unsafe.fixed_image_response(1).has_value());
		CHECK(total(tm.mkTerm(Kind::FORALL,{xs,tm.mkTerm(Kind::EXISTS,{ys,bad})}),
			Time::max()) != true);
	}

	TEST_CASE("polynomial response bounds cannot produce a negative verdict") {
		using idni::tau_lang::bv_residue::Trial;
		using idni::tau_lang::bv_residue::total;
		cvc5::TermManager tm;
		auto s = tm.mkBitVectorSort(32);
		auto x = tm.mkVar(s,"x"), y = tm.mkVar(s,"y");
		auto xy = tm.mkTerm(Kind::BITVECTOR_MULT,{x,y});
		auto row = tm.mkTerm(Kind::EQUAL,{xy,x});
		auto query = [&](const std::vector<Term>& inputs, Term body) {
			auto in = tm.mkTerm(Kind::VARIABLE_LIST,inputs);
			auto out = tm.mkTerm(Kind::VARIABLE_LIST,{y});
			return tm.mkTerm(Kind::FORALL,{in,tm.mkTerm(Kind::EXISTS,{out,body})});
		};
		// Six inputs need 84 coefficients for one cubic response.
		std::vector<Term> xs{x};
		for (int i = 1; i < 6; ++i)
			xs.push_back(tm.mkVar(s,"x" + std::to_string(i)));
		CHECK_FALSE(total(query(xs,row), Time::max()).has_value());
		// 33 independent row positions each emit four coefficient rows.
		std::vector<Term> rows(33,row);
		CHECK_FALSE(total(query({x},tm.mkTerm(Kind::AND,rows)), Time::max()).has_value());
		Trial trial(Time::max());
		trial.symbols.emplace(x,0);
		trial.symbols.emplace(y,1);
		REQUIRE(trial.read(row));
		trial.products = Trial::max_products;
		CHECK_FALSE(trial.polynomial_response(1));
	}

	TEST_CASE("universal then existential quadratics agree with explicit quantification") {
		using idni::tau_lang::bv_residue::total;
		for (unsigned w : {2u, 4u, 5u, 6u}) {
			cvc5::TermManager tm;
			auto s = tm.mkBitVectorSort(w);
			auto x = tm.mkVar(s,"x"), y = tm.mkVar(s,"y");
			auto c = [&](unsigned n) { return tm.mkBitVector(w,n); };
			auto mul = [&](Term a, Term b) { return tm.mkTerm(Kind::BITVECTOR_MULT,{a,b}); };
			std::array<Term,6> basis{c(1), x, y, mul(x,x), mul(x,y), mul(y,y)};
			auto xs = tm.mkTerm(Kind::VARIABLE_LIST,{x});
			auto ys = tm.mkTerm(Kind::VARIABLE_LIST,{y});
			const unsigned m = 1u << w, radix = w == 2 ? 4 : 3;
			unsigned yes = 0, no = 0;
			for (unsigned key = 0; key < (w == 2 ? 4096u : 729u); ++key) {
				std::array<unsigned,6> a{};
				auto p = c(0);
				unsigned k = key;
				for (unsigned j = 0; j < a.size(); ++j) {
					a[j] = k % radix;
					k /= radix;
					p = tm.mkTerm(Kind::BITVECTOR_ADD,{p,mul(c(a[j]),basis[j])});
				}
				bool expected = true;
				for (unsigned i = 0; i < m && expected; ++i) {
					bool found = false;
					for (unsigned j = 0; j < m && !found; ++j)
						found = (a[0]+a[1]*i+a[2]*j+a[3]*i*i+a[4]*i*j+a[5]*j*j)%m == 0;
					expected &= found;
				}
				auto eq = tm.mkTerm(Kind::EQUAL,{p,c(0)});
				auto q = tm.mkTerm(Kind::FORALL,{xs,tm.mkTerm(Kind::EXISTS,{ys,eq})});
				auto answer = total(q, Time::max());
				if (w == 2) REQUIRE(answer.has_value());
				if (!answer) continue;
				CHECK(*answer == expected);
				if (*answer) ++yes;
				else ++no;
			}
			CHECK(yes > 0);
			CHECK(no > 0);
		}
	}
}
} // namespace
