// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"

#include <random>

namespace {

// cvc5 takes a sort width as a 32-bit value; the widths here stay a few bits
cvc5::Sort bv_sort(size_t w) {
	DBG(assert(w >= 1 && w <= 0xffffffffu);)
	return cvc5_term_manager.mkBitVectorSort(static_cast<uint32_t>(w));
}

// cvc5's verdict on a Boolean term, as bv_formula_sat_status configures it
std::optional<bool> cvc5_sat(const cvc5::Term& f) {
	cvc5::Solver solver(cvc5_term_manager);
	config_cvc5_solver(solver, true, true);
	solver.assertFormula(f);
	auto r = solver.checkSat();
	if (r.isUnknown()) return std::nullopt;
	return r.isSat();
}

// Random formulas over 4-bit values: every operator the builders make,
// comparisons, Boolean connectives and quantifiers of both kinds.
struct formula_gen {
	static constexpr size_t W = 4;
	std::mt19937 rng;
	std::vector<cvc5::Term> scope;
	size_t fresh = 0;
	// quotients and remainders too; without, the sequence of a seed stays
	bool divide = false;

	explicit formula_gen(unsigned seed, bool divide = false)
		: rng(seed), divide(divide)
	{
		scope.push_back(cvc5_term_manager.mkConst(bv_sort(W), "x"));
		scope.push_back(cvc5_term_manager.mkConst(bv_sort(W), "y"));
	}
	size_t pick(size_t n) { return rng() % n; }

	cvc5::Term term(size_t depth) {
		if (depth == 0 || pick(3) == 0) {
			if (pick(3) == 0) return make_bitvector_value(W, pick(1u << W));
			return scope[pick(scope.size())];
		}
		const cvc5::Term a = term(depth - 1), b = term(depth - 1);
		switch (pick(divide ? size_t{17} : size_t{15})) {
		case 15: return make_bitvector_div(a, b);
		case 16: return make_bitvector_mod(a, b);
		case 0: return make_bitvector_add(a, b);
		case 1: return make_bitvector_sub(a, b);
		case 2: return make_bitvector_mul(a, b);
		case 3: return make_bitvector_and(a, b);
		case 4: return make_bitvector_or(a, b);
		case 5: return make_bitvector_xor(a, b);
		case 6: return make_bitvector_nand(a, b);
		case 7: return make_bitvector_nor(a, b);
		case 8: return make_bitvector_xnor(a, b);
		case 9: return make_bitvector_shl(a, b);
		case 10: return make_bitvector_shr(a, b);
		case 11: return make_bitvector_min(a, b);
		case 12: return make_bitvector_max(a, b);
		case 13: return make_bitvector_not(a);
		default: return make_bitvector_extract(
			make_bitvector_zero_extend(a, 3), W - 1, 0);
		}
	}

	cvc5::Term formula(size_t depth) {
		if (depth == 0 || pick(4) == 0) {
			const cvc5::Term a = term(2), b = term(2);
			switch (pick(6)) {
			case 0: return make_term_equal(a, b);
			case 1: return make_term_distinct(a, b);
			case 2: return make_term_less(a, b);
			case 3: return make_term_less_equal(a, b);
			case 4: return make_term_greater(a, b);
			default: return make_term_greater_equal(a, b);
			}
		}
		switch (pick(5)) {
		case 0: return make_term_not(formula(depth - 1));
		case 1: return make_term_and(formula(depth - 1), formula(depth - 1));
		case 2: return make_term_or(formula(depth - 1), formula(depth - 1));
		default: {
			cvc5::Term v = make_bitvector_var(bv_sort(W),
				"q" + std::to_string(fresh++));
			scope.push_back(v);
			const cvc5::Term body = formula(depth - 1);
			scope.pop_back();
			return pick(2) ? make_term_forall(v, body)
				: make_term_exists(v, body);
		}
		}
	}
};

// ex x1 ... ex xn (x1 < x0 && x2 < x1 && ... && xn < x(n-1)), x0 free
cvc5::Term falling_chain(size_t w, size_t n) {
	std::vector<cvc5::Term> xs{ cvc5_term_manager.mkConst(bv_sort(w), "x0") };
	for (size_t i = 1; i <= n; ++i)
		xs.push_back(make_bitvector_var(bv_sort(w), "x" + std::to_string(i)));
	cvc5::Term body = make_term_less(xs[n], xs[n - 1]);
	for (size_t i = n - 1; i >= 1; --i)
		body = make_term_exists(xs[i + 1],
			make_term_and(make_term_less(xs[i], xs[i - 1]), body));
	return make_term_exists(xs[1], body);
}

// ex x1 ... ex xn (x1 % 7 = 3 && x1 > x0 && ... && xn % 7 = 3 && xn > x(n-1)),
// x0 free: a stream held 3 modulo 7 that rises every step
cvc5::Term rising_remainder_chain(size_t w, size_t n) {
	std::vector<cvc5::Term> xs{ cvc5_term_manager.mkConst(bv_sort(w), "r0") };
	for (size_t i = 1; i <= n; ++i)
		xs.push_back(make_bitvector_var(bv_sort(w), "r" + std::to_string(i)));
	auto step = [&](size_t i) {
		return make_term_and(make_term_equal(
			make_bitvector_mod(xs[i], make_bitvector_value(w, 7)),
			make_bitvector_value(w, 3)), make_term_greater(xs[i], xs[i - 1]));
	};
	cvc5::Term body = step(n);
	for (size_t i = n - 1; i >= 1; --i)
		body = make_term_exists(xs[i + 1], make_term_and(step(i), body));
	return make_term_exists(xs[1], body);
}

} // namespace

TEST_SUITE("cvc5_bitblast_sat") {

	TEST_CASE("agrees with cvc5 on random quantified formulas") {
		formula_gen gen(20260928);
		size_t decided = 0, compared = 0;
		for (size_t i = 0; i < 400; ++i) {
			const cvc5::Term f = gen.formula(4);
			const auto bdd = cvc5_bitblast_sat(f, 16, size_t{1} << 20);
			if (!bdd) continue;
			++decided;
			const auto ref = cvc5_sat(f);
			if (!ref) continue;
			++compared;
			CAPTURE(f.toString());
			CHECK( *bdd == *ref );
		}
		CHECK( decided == 400 );
		CHECK( compared > 300 );
	}

	TEST_CASE("agrees with cvc5 on random formulas with quotients and remainders") {
		formula_gen gen(20261210, true);
		size_t decided = 0, compared = 0;
		for (size_t i = 0; i < 400; ++i) {
			const cvc5::Term f = gen.formula(4);
			const auto bdd = cvc5_bitblast_sat(f, 16, size_t{1} << 20);
			if (!bdd) continue;
			++decided;
			const auto ref = cvc5_sat(f);
			if (!ref) continue;
			++compared;
			CAPTURE(f.toString());
			CHECK( *bdd == *ref );
		}
		CHECK( decided == 400 );
		CHECK( compared > 300 );
	}

	TEST_CASE("a rising chain of remainders longer than the values is unsatisfiable") {
		// 37 values of 8 bits are 3 modulo 7, the last 255: 37 steps up
		// from a free r0 fit, 38 do not
		CHECK( cvc5_bitblast_sat(rising_remainder_chain(8, 37), 16,
			size_t{1} << 20) == std::optional<bool>(true) );
		CHECK( cvc5_bitblast_sat(rising_remainder_chain(8, 38), 16,
			size_t{1} << 20) == std::optional<bool>(false) );
	}

	TEST_CASE("a falling chain longer than the values is unsatisfiable") {
		// 255 steps down from a free x0 fit in 8 bits, 256 do not
		CHECK( cvc5_bitblast_sat(falling_chain(8, 255), 16, size_t{1} << 20)
			== std::optional<bool>(true) );
		CHECK( cvc5_bitblast_sat(falling_chain(8, 256), 16, size_t{1} << 20)
			== std::optional<bool>(false) );
	}

	TEST_CASE("a table too small for every node built decides the same") {
		// the nodes of the terms already read are freed as the table
		// fills; 512 nodes decide what 2^20 do for most formulas
		formula_gen gen(20260928);
		size_t decided = 0;
		for (size_t i = 0; i < 400; ++i) {
			const cvc5::Term f = gen.formula(4);
			const auto small = cvc5_bitblast_sat(f, 16, 512);
			if (!small) continue;
			++decided;
			CAPTURE(f.toString());
			CHECK( small == cvc5_bitblast_sat(f, 16, size_t{1} << 20) );
		}
		CHECK( decided > 300 );
	}

	TEST_CASE("a falling chain fits in a table smaller than all it builds") {
		// the chain builds some 2^16 nodes, of which a few hundred are
		// read at any time
		CHECK( cvc5_bitblast_sat(falling_chain(8, 255), 16, size_t{1} << 13)
			== std::optional<bool>(true) );
		CHECK( cvc5_bitblast_sat(falling_chain(8, 256), 16, size_t{1} << 13)
			== std::optional<bool>(false) );
	}

	TEST_CASE("a table that fills while making a variable's bits never answers wrongly") {
		// mk() returns F once the table is full, so a variable made then
		// has bits of F: whatever a budget does, the attempt must decline
		// or give the answer a table of any size gives
		const cvc5::Term x = make_bitvector_var(bv_sort(3), "bx");
		const cvc5::Term y = make_bitvector_var(bv_sort(3), "by");
		const cvc5::Term four = make_bitvector_value(3, 4);
		const cvc5::Term sat = make_term_exists(x, make_term_exists(y,
			make_term_and(make_term_less_equal(y, four),
				make_term_greater_equal(x, four))));
		// control: the same shape that no values satisfy
		const cvc5::Term unsat = make_term_exists(x, make_term_exists(y,
			make_term_and(make_term_less(y, x), make_term_less(x, y))));
		CHECK( cvc5_bitblast_sat(sat, 16, size_t{1} << 20)
			== std::optional<bool>(true) );
		CHECK( cvc5_bitblast_sat(unsat, 16, size_t{1} << 20)
			== std::optional<bool>(false) );
		for (size_t nodes = 1; nodes <= 64; ++nodes) {
			CAPTURE(nodes);
			const auto a = cvc5_bitblast_sat(sat, 16, nodes);
			CHECK( (!a || *a) );
			const auto b = cvc5_bitblast_sat(unsat, 16, nodes);
			CHECK( (!b || !*b) );
		}
	}

	TEST_CASE("declines what it has no circuit or room for") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv_sort(8), "dx");
		cvc5::Term y = cvc5_term_manager.mkConst(bv_sort(8), "dy");
		cvc5::Term z = cvc5_term_manager.mkConst(bv_sort(17), "dz");
		CHECK( !cvc5_bitblast_sat(make_term_equal(z, z), 16, 1024) );
		CHECK( !cvc5_bitblast_sat(make_term_equal(cvc5_term_manager.mkTerm(
			cvc5::Kind::BITVECTOR_SDIV, { x, y }), x), 16, 1024) );
		CHECK( !cvc5_bitblast_sat(make_term_equal(
			make_bitvector_mul(x, y), make_bitvector_value(8, 1)), 16, 64) );
		CHECK( cvc5_bitblast_sat(make_term_equal(
			make_bitvector_mul(x, y), make_bitvector_value(8, 1)), 16, 1 << 16)
			== std::optional<bool>(true) );
		// a product of two 16-bit values would not fit; a square does
		cvc5::Term u = cvc5_term_manager.mkConst(bv_sort(16), "du");
		cvc5::Term v = cvc5_term_manager.mkConst(bv_sort(16), "dv");
		CHECK( !cvc5_bitblast_sat(make_term_equal(
			make_bitvector_mul(u, v), make_bitvector_value(16, 2)), 16,
			size_t{1} << 20) );
		CHECK( cvc5_bitblast_sat(make_term_equal(
			make_bitvector_mul(u, u), make_bitvector_value(16, 2)), 16,
			size_t{1} << 20) == std::optional<bool>(false) );
	}

	TEST_CASE("quotient and remainder on the bits are those of every 4-bit pair, by 0 too") {
		// x and y are free, so the circuit is built over their bits and
		// not folded; the values are those of SMT-LIB's bvudiv and
		// bvurem, which cvc5 and the bitvector algebra use: x / 0 has
		// every bit set and x % 0 is x
		constexpr uint64_t W = 4, ones = (uint64_t{1} << W) - 1;
		const cvc5::Term x = cvc5_term_manager.mkConst(bv_sort(W), "ux");
		const cvc5::Term y = cvc5_term_manager.mkConst(bv_sort(W), "uy");
		const cvc5::Term q = make_bitvector_div(x, y);
		const cvc5::Term r = make_bitvector_mod(x, y);
		for (uint64_t a = 0; a <= ones; ++a) {
			for (uint64_t b = 0; b <= ones; ++b) {
				CAPTURE(a);
				CAPTURE(b);
				const uint64_t qv = b ? a / b : ones;
				const uint64_t rv = b ? a % b : a;
				const cvc5::Term at = make_term_and(
					make_term_equal(x, make_bitvector_value(W, a)),
					make_term_equal(y, make_bitvector_value(W, b)));
				const cvc5::Term right = make_term_and(at, make_term_and(
					make_term_equal(q, make_bitvector_value(W, qv)),
					make_term_equal(r, make_bitvector_value(W, rv))));
				const cvc5::Term wrong = make_term_and(at, make_term_or(
					make_term_distinct(q, make_bitvector_value(W, qv)),
					make_term_distinct(r, make_bitvector_value(W, rv))));
				CHECK( cvc5_bitblast_sat(right, 16, size_t{1} << 20)
					== std::optional<bool>(true) );
				CHECK( cvc5_bitblast_sat(wrong, 16, size_t{1} << 20)
					== std::optional<bool>(false) );
				// cvc5 agrees where it is asked, the divisor 0 most of all
				if (b == 0 || b == a) {
					CHECK( cvc5_sat(right) == std::optional<bool>(true) );
					CHECK( cvc5_sat(wrong) == std::optional<bool>(false) );
				}
			}
		}
	}

	TEST_CASE("a concatenation has the bits of its first operand on top") {
		auto& tm = cvc5_term_manager;
		const cvc5::Term x = tm.mkConst(bv_sort(3), "x");
		const cvc5::Term y = tm.mkConst(bv_sort(2), "y");
		const cvc5::Term xy = tm.mkTerm(cvc5::Kind::BITVECTOR_CONCAT,
			{ x, y });
		// xy is 4 x + y, computed at 5 bits
		const cvc5::Term sum = make_bitvector_add(
			make_bitvector_shl(make_bitvector_zero_extend(x, 2),
				make_bitvector_value(5, uint64_t{ 2 })),
			make_bitvector_zero_extend(y, 3));
		CHECK( cvc5_bitblast_sat(make_term_distinct(xy, sum), 16, 1024)
			== std::optional<bool>(false) );
		CHECK( cvc5_bitblast_sat(make_term_equal(xy, sum), 16, 1024)
			== std::optional<bool>(true) );
	}

	TEST_CASE("a quotient past 10 bits declines unless its divisor is a constant") {
		cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(16), "qa");
		cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(16), "qb");
		CHECK( !cvc5_bitblast_sat(make_term_equal(make_bitvector_div(a, b),
			make_bitvector_value(16, 2)), 16, size_t{1} << 20) );
		CHECK( !cvc5_bitblast_sat(make_term_equal(make_bitvector_mod(a, b),
			make_bitvector_value(16, 2)), 16, size_t{1} << 20) );
		// 65535 / 10 = 6553 and 65535 % 10 = 5
		CHECK( cvc5_bitblast_sat(make_term_and(make_term_equal(
			make_bitvector_div(a, make_bitvector_value(16, 10)),
			make_bitvector_value(16, 6553)), make_term_equal(
			make_bitvector_mod(a, make_bitvector_value(16, 10)),
			make_bitvector_value(16, 6))), 16, size_t{1} << 20)
			== std::optional<bool>(false) );
		CHECK( cvc5_bitblast_sat(make_term_and(make_term_equal(
			make_bitvector_div(a, make_bitvector_value(16, 10)),
			make_bitvector_value(16, 6553)), make_term_equal(
			make_bitvector_mod(a, make_bitvector_value(16, 10)),
			make_bitvector_value(16, 5))), 16, size_t{1} << 20)
			== std::optional<bool>(true) );
	}

	TEST_CASE("a product of two values past 10 bits declines whatever its first factor") {
		cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(11), "pa");
		cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(11), "pb");
		cvc5::Term three = make_bitvector_value(11, 3);
		auto product = [](std::vector<cvc5::Term> factors) {
			return cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_MULT,
				factors);
		};
		auto equals_two = [](const cvc5::Term& p) {
			return make_term_equal(p, make_bitvector_value(11, 2));
		};
		const size_t nodes = size_t{1} << 21;
		CHECK( !cvc5_bitblast_sat(equals_two(product({ a, b })), 16, nodes) );
		CHECK( !cvc5_bitblast_sat(equals_two(product({ three, a, b })), 16,
			nodes) );
		CHECK( !cvc5_bitblast_sat(equals_two(product({ a, three, b })), 16,
			nodes) );
		// a square by a constant stays small
		CHECK( cvc5_bitblast_sat(equals_two(product({ three, a, a })), 16,
			nodes).has_value() );
	}

	TEST_CASE("a lifted product width takes a product of two values past 10 bits") {
		cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(11), "la");
		cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(11), "lb");
		auto product_is = [&](uint64_t n) {
			return make_term_equal(make_bitvector_mul(a, b),
				make_bitvector_value(11, n));
		};
		const size_t nodes = size_t{1} << 21;
		const auto never = data_bdd::clock::time_point::max();
		bool late = false, outgrown = false;
		// declined at the default width, for want of room
		CHECK( !cvc5_bitblast_sat(product_is(2), 16, nodes, never, &late,
			cvc5_bitblast_product_width, &outgrown) );
		CHECK( !late );
		CHECK( outgrown );
		// decided with it lifted: 1 * 2 is 2, and no product of two values
		// is odd unless both are
		CHECK( cvc5_bitblast_sat(product_is(2), 16, nodes, never, &late,
			SIZE_MAX, &outgrown) == std::optional<bool>(true) );
		CHECK( !outgrown );
		const cvc5::Term odd_of_even = make_term_and(
			make_term_equal(make_bitvector_and(a,
				make_bitvector_value(11, 1)), make_bitvector_value(11, 0)),
			product_is(3));
		CHECK( cvc5_bitblast_sat(odd_of_even, 16, nodes, never, &late,
			SIZE_MAX, &outgrown) == std::optional<bool>(false) );
		// a table too small for it is room too
		CHECK( !cvc5_bitblast_sat(product_is(2), 16, 64, never, &late,
			SIZE_MAX, &outgrown) );
		CHECK( outgrown );
	}

	TEST_CASE("what no room lifts is not declined for want of room") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv_sort(8), "ox");
		cvc5::Term y = cvc5_term_manager.mkConst(bv_sort(8), "oy");
		cvc5::Term z = cvc5_term_manager.mkConst(bv_sort(17), "oz");
		const auto never = data_bdd::clock::time_point::max();
		bool late = false, outgrown = true;
		CHECK( !cvc5_bitblast_sat(make_term_equal(z, z), 16, 1024, never,
			&late, SIZE_MAX, &outgrown) );
		CHECK( !outgrown );
		// an operator without a circuit (signed division): an unsigned
		// quotient has one now, and on a table too small for it that
		// decline is for want of room
		outgrown = true;
		CHECK( !cvc5_bitblast_sat(make_term_equal(cvc5_term_manager.mkTerm(
			cvc5::Kind::BITVECTOR_SDIV, { x, y }), x), 16, 1024, never,
			&late, SIZE_MAX, &outgrown) );
		CHECK( !outgrown );
		outgrown = false;
		CHECK( !cvc5_bitblast_sat(make_term_equal(
			make_bitvector_div(x, y), x), 16, 1024, never, &late, SIZE_MAX,
			&outgrown) );
		CHECK( outgrown );
		// nor is a passed deadline
		outgrown = true;
		const auto past = data_bdd::clock::now() - std::chrono::seconds(1);
		CHECK( !cvc5_bitblast_sat(falling_chain(8, 255), 16, size_t{1} << 20,
			past, &late, SIZE_MAX, &outgrown) );
		CHECK( late );
		CHECK( !outgrown );
	}

	TEST_CASE("the growing tables decide what the first one could not hold") {
		cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(11), "ga");
		cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(11), "gb");
		const cvc5::Term q = make_term_equal(make_bitvector_mul(a, b),
			make_bitvector_value(11, 6));
		const size_t saved_nodes = bv_bitblast_max_nodes;
		const size_t saved_retry = bv_bitblast_retry_max_nodes;
		const auto never = std::chrono::steady_clock::time_point::max();
		bool late = true;
		bv_bitblast_max_nodes = size_t{1} << 10;
		CHECK( bv_decide_on_growing_bits(q, 16, never, late)
			== std::optional<bool>(true) );
		CHECK( !late );
		// past the bound of the tables without a memory limit, declined
		bv_bitblast_retry_max_nodes = size_t{1} << 12;
		CHECK( !bv_decide_on_growing_bits(q, 16, never, late) );
		bv_bitblast_retry_max_nodes = 0;
		CHECK( !bv_decide_on_growing_bits(q, 16, never, late) );
		bv_bitblast_max_nodes = saved_nodes;
		bv_bitblast_retry_max_nodes = saved_retry;
	}

	TEST_CASE("remaining memory cannot send a bit model to another solver") {
		const option_text_guard first("bv-bitblast-max-nodes", "1");
		const auto never = data_bdd::clock::time_point::max();
		const auto x = cvc5_term_manager.mkConst(bv_sort(2), "free_x");
		const auto i = make_bitvector_var(bv_sort(2), "i");
		const auto y = make_bitvector_var(bv_sort(2), "y");
		// All three nonzero x work. The path tries bit 0 low first,
		// so it must then take bit 1 high.
		const auto q = make_term_and(make_term_distinct(x,
			make_bitvector_value(2, 0)), make_term_forall(i,
				make_term_exists(y, make_term_equal(y, make_bitvector_xor(i, x)))));
		auto model = [&](const cvc5::Term& question, const char* expected) {
			bool late = false;
			std::unordered_map<cvc5::Term, std::string> bits;
			REQUIRE(bv_try_bits(question, 2, bv_bitblast_max_nodes, never,
				late, true, &bits) == true);
			CHECK_FALSE(late);
			CHECK(bits.at(x) == expected);
		};
		model(q, "10");
		const limits_scope command(never);
		// Fix the measured growth at zero, independent of the allocator.
		// Half of 1024 bytes at 256 bytes per node admits only the leaves.
		limits().process_start = limits().accounted_start = UINT64_MAX;
		limits().memory = 1024;
		model(q, "10");
		model(q, "10");
		model(make_term_equal(x, make_bitvector_value(2, 1)), "01");
		model(q, "10");
		CHECK(limits_scope::reached() == limit_kind::none);
	}

	// cvc5's unknown is no answer of the question: the bits decide it at
	// any width, or it stays unknown, never an error of a probe.
	TEST_CASE("what cvc5 leaves undecided is decided on the bits") {
		take_time_budget_exhausted();
		take_time_budget_report();
		const auto never = std::chrono::steady_clock::time_point::max();
		bool late = true;
		const cvc5::Term x = make_bitvector_var(bv_sort(24), "ux");
		const cvc5::Term y = make_bitvector_var(bv_sort(24), "uy");
		// every 24-bit value has a negation, past bv-bitblast-max-width
		const cvc5::Term negation = make_term_forall(x, make_term_exists(y,
			make_term_equal(make_bitvector_add(x, y),
				make_bitvector_value(24, 0))));
		CHECK( bv_decide_what_cvc5_left(negation, never, late)
			== std::optional<bool>(true) );
		CHECK( !late );
		// control: not every 24-bit value is the double of one
		const cvc5::Term halves = make_term_forall(x, make_term_exists(y,
			make_term_equal(make_bitvector_add(y, y), x)));
		CHECK( bv_decide_what_cvc5_left(halves, never, late)
			== std::optional<bool>(false) );
		CHECK( take_time_budget_exhausted().empty() );
		take_time_budget_report();
	}

	// cvc5 refutes `all x, y, z ex o` over these products at once, and on the
	// negation, which is the same question, its search does not end.
	TEST_CASE("a closed question cvc5 does not end on is decided by its negation") {
		take_time_budget_exhausted();
		take_time_budget_report();
		using clock = std::chrono::steady_clock;
		auto question = [](bool own) {
			std::vector<cvc5::Term> v;
			for (const char* name : { "nx", "ny", "nz" })
				v.push_back(make_bitvector_var(bv_sort(8), name));
			const cvc5::Term o = make_bitvector_var(bv_sort(8), "no");
			auto above = [&](size_t i) {
				return make_term_not(make_term_less(
					make_bitvector_mul(o, v[i]),
					v[own ? i : (i + 1) % v.size()]));
			};
			cvc5::Term q = make_term_exists(o, make_term_and(above(0),
				make_term_and(above(1), above(2))));
			for (const cvc5::Term& x : v) q = make_term_forall(x, q);
			return q;
		};
		auto decide = [&](const cvc5::Term& q, clock::time_point deadline) {
			auto ask = [&](const cvc5::Term& asked, bool gate, size_t units)
				-> std::optional<bv_sat_status> {
				cvc5_solver solver;
				config_cvc5_solver(solver, true, gate);
				solver.setOption("rlimit", std::to_string(units));
				solver.assertFormula(asked);
				bool cut = false;
				auto v = bv_check_sat(solver, deadline, cut);
				if (cut) return std::nullopt;
				return v;
			};
			return bv_check_sat_or_negation(q, true, ask);
		};
		const auto never = clock::time_point::max();
		using status = std::optional<bv_sat_status>;
		// x = 0 and y = 1 leave no factor
		CHECK( decide(make_term_not(question(false)), never)
			== status(bv_sat_status::sat) );
		CHECK( decide(question(false), never)
			== status(bv_sat_status::unsat) );
		// the factor 1 always does
		CHECK( decide(make_term_not(question(true)), never)
			== status(bv_sat_status::unsat) );
		CHECK( decide(question(true), never)
			== status(bv_sat_status::sat) );
		CHECK( take_time_budget_exhausted().empty() );
		// Only the user's deadline ends the question and records a cutoff.
		CHECK( decide(make_term_not(question(false)),
			clock::now() - std::chrono::seconds(1)) == status(bv_sat_status::unknown) );
		CHECK( !take_time_budget_exhausted().empty() );
		take_time_budget_report();
	}

	TEST_CASE("a turn that its allowance cut short leaves the question to the next") {
		const auto x = make_bitvector_var(bv_sort(4), "x");
		const auto q = make_term_forall(x, make_term_less(x, x));
		std::vector<size_t> work;
		auto ask = [&](const cvc5::Term&, bool, size_t units) {
			work.push_back(units);
			return std::optional{ bv_sat_status::unknown };
		};
		CHECK_FALSE(bv_check_sat_or_negation(q, false, ask).has_value());
		CHECK((work == std::vector<size_t>{ bv_question_units,
			bv_question_units, bv_negation_units }));
		work.clear();
		CHECK_FALSE(bv_check_sat_or_negation(q, false, ask, true).has_value());
		CHECK((work == std::vector<size_t>{ bv_quick_units, bv_quick_units }));
		work.clear();
		auto cut = [&](const cvc5::Term&, bool, size_t units) {
			work.push_back(units);
			return std::optional<bv_sat_status>{};
		};
		CHECK(bv_check_sat_or_negation(q, false, cut) == bv_sat_status::unknown);
		CHECK(work.size() == 1);
		// An answer within the allowance ends the turns, and one of the
		// negation is the other answer of the question.
		for (auto [own, negated, is] : {
			std::tuple{ bv_sat_status::sat, bv_sat_status::unknown, bv_sat_status::sat },
			std::tuple{ bv_sat_status::unknown, bv_sat_status::sat, bv_sat_status::unsat },
			std::tuple{ bv_sat_status::unknown, bv_sat_status::unsat, bv_sat_status::sat } })
		{
			auto one = [&](const cvc5::Term& t, bool, size_t) {
				return std::optional{ t == make_term_not(q) ? negated : own };
			};
			CHECK(bv_check_sat_or_negation(q, false, one, true) == is);
		}
	}

	// Whatever the allowance is, no turn says sat of a question that has no model.
	// cvc5 itself can say it of a search that was cut short.
	TEST_CASE("a sat counts only when the search ended within its allowance") {
		const auto w = bv_sort(4);
		std::vector<cvc5::Term> v;
		for (int i = 0; i < 4; ++i)
			v.push_back(make_bitvector_var(w, "v" + std::to_string(i)));
		// all v0 ex v1 all v2 ex v3 (v0 * v1 + v2 = v3 * v3): false, since
		// v2 can always leave the squares
		const auto closed = make_term_forall(v[0], make_term_exists(v[1],
			make_term_forall(v[2], make_term_exists(v[3], make_term_equal(
				make_bitvector_add(make_bitvector_mul(v[0], v[1]), v[2]),
				make_bitvector_mul(v[3], v[3]))))));
		for (size_t units = 1; units <= size_t{1} << 18; units *= 2) {
			cvc5_solver s;
			config_cvc5_solver(s, true, true, cvc5_options);
			s.setOption("rlimit", std::to_string(units));
			s.assertFormula(closed);
			CHECK(bv_verdict_of(s, s.checkSat()) != bv_sat_status::sat);
		}
		// ex v0 all v1 ex v2 all v3 (v1 | (v3 ^ v2) = (v3 + v2) ^ (v2 & 2)):
		// false, since at v1 = 1 the lowest bit on the left is 1, and the one on
		// the right changes with v3.
		// Under nested elimination cvc5 says sat at some allowances near 600
		// and has used less than 100 units then.
		const auto two = bv_sort(2);
		v.clear();
		for (int i = 0; i < 4; ++i)
			v.push_back(make_bitvector_var(two, "u" + std::to_string(i)));
		const auto nested = make_term_exists(v[0], make_term_forall(v[1],
			make_term_exists(v[2], make_term_forall(v[3], make_term_equal(
				make_bitvector_or(v[1], make_bitvector_xor(v[3], v[2])),
				make_bitvector_xor(make_bitvector_add(v[3], v[2]),
					make_bitvector_and(v[2], cvc5_term_manager.mkBitVector(2, 2))))))));
		for (size_t units = 0; units <= 1024; units += 4) {
			cvc5_solver s;
			config_cvc5_solver(s, true, true, cvc5_option_set::nested_qe);
			s.setOption("rlimit", std::to_string(units));
			s.assertFormula(nested);
			CHECK(bv_verdict_of(s, s.checkSat())
				== (units ? bv_sat_status::unknown : bv_sat_status::unsat));
		}
	}

	// No bound of tau's own ends that last attempt undecided: the product
	// of two 32-bit values, which no table of a fixed budget holds, runs
	// on the bits until the user's memory limit stops the command, which
	// then answers that limit instead of an unknown.
	TEST_CASE("what cvc5 leaves undecided stops only at a limit of the user") {
		take_time_budget_exhausted();
		take_time_budget_report();
		const auto never = std::chrono::steady_clock::time_point::max();
		const cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(32), "ua");
		const cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(32), "ub");
		const cvc5::Term product = make_term_equal(make_bitvector_mul(a, b),
			make_bitvector_value(32, 6));
		const size_t saved_limit = memory_limit_param;
		memory_limit_param = 64;
		{
			limits_scope command;
			bool late = true;
			CHECK_THROWS_AS( bv_decide_what_cvc5_left(product, never,
				late), limit_reached );
			CHECK( limits_scope::reached() == limit_kind::memory );
		}
		memory_limit_param = saved_limit;
		// control: under the same limit a narrow product still decides
		memory_limit_param = 64;
		{
			limits_scope command;
			const cvc5::Term c = cvc5_term_manager.mkConst(bv_sort(8),
				"uc");
			const cvc5::Term d = cvc5_term_manager.mkConst(bv_sort(8),
				"ud");
			bool late = true;
			std::optional<bool> v;
			CHECK_NOTHROW( v = bv_decide_what_cvc5_left(make_term_equal(
				make_bitvector_mul(c, d), make_bitvector_value(8, 6)),
				never, late) );
			CHECK( v == std::optional<bool>(true) );
			CHECK( !late );
			CHECK( limits_scope::reached() == limit_kind::none );
		}
		memory_limit_param = saved_limit;
		CHECK( take_time_budget_exhausted().empty() );
		take_time_budget_report();
	}

	TEST_CASE("a passed deadline declines, and says so") {
		bool late = false;
		const auto past = data_bdd::clock::now() - std::chrono::seconds(1);
		CHECK( !cvc5_bitblast_sat(falling_chain(8, 255), 16, size_t{1} << 20,
			past, &late) );
		CHECK( late );
		late = true;
		CHECK( cvc5_bitblast_sat(falling_chain(8, 255), 16, size_t{1} << 20,
			data_bdd::clock::now() + std::chrono::hours(1), &late)
			== std::optional<bool>(true) );
		CHECK( !late );
	}
}

TEST_SUITE("functional quantifiers in cvc5 terms") {

	// fex x f and fall x f, as make_bitvector_join_over and
	// make_bitvector_meet_over build them, are the OR and the AND of f over
	// the values of x: for random bodies over 4-bit values, with the free
	// constants x and y of the generator, no model tells them apart, on the
	// bits and in cvc5.
	TEST_CASE("join and meet are the OR and the AND over every value") {
		constexpr size_t W = formula_gen::W;
		formula_gen gen(20261208);
		size_t compared = 0;
		for (size_t i = 0; i < 60; ++i) {
			const cvc5::Term v = make_bitvector_var(bv_sort(W),
				"j" + std::to_string(i));
			gen.scope.push_back(v);
			const cvc5::Term body = gen.term(3);
			gen.scope.pop_back();
			cvc5::Term any = body.substitute(v, make_bitvector_value(W, 0));
			cvc5::Term every = any;
			for (uint64_t u = 1; u < (uint64_t{1} << W); ++u) {
				const cvc5::Term at = body.substitute(v,
					make_bitvector_value(W, u));
				any = make_bitvector_or(any, at);
				every = make_bitvector_and(every, at);
			}
			const std::vector<cvc5::Term> differ{
				make_term_distinct(make_bitvector_join_over(v, body), any),
				make_term_distinct(make_bitvector_meet_over(v, body), every) };
			for (const cvc5::Term& d : differ) {
				CAPTURE(d.toString());
				CHECK( cvc5_bitblast_sat(d, 16, size_t{1} << 20)
					== std::optional<bool>(false) );
				if (const auto ref = cvc5_sat(d)) {
					++compared;
					CHECK( !*ref );
				}
			}
		}
		CHECK( compared > 60 );
	}

	// Past the width the bits take, cvc5 decides alone: the join of the
	// even 32-bit values has every bit but the lowest.
	TEST_CASE("cvc5 decides a join wider than the bits take") {
		const cvc5::Term x = make_bitvector_var(bv_sort(32), "wx");
		const cvc5::Term even = make_bitvector_join_over(x,
			make_bitvector_mul(x, make_bitvector_value(32, 2)));
		const cvc5::Term other = make_term_distinct(even,
			make_bitvector_value(32, 0xfffffffeu));
		CHECK( !cvc5_bitblast_sat(other, 16, size_t{1} << 20) );
		CHECK( cvc5_sat(other) == std::optional<bool>(false) );
		const cvc5::Term zero_meet = make_term_equal(
			make_bitvector_meet_over(x, make_bitvector_add(x,
				make_bitvector_value(32, 1))),
			make_bitvector_value(32, 0));
		CHECK( cvc5_sat(zero_meet) == std::optional<bool>(true) );
	}
}

TEST_SUITE("bounded bitvector decision") {

	using tau = tree<node_t>;
	tau::get_options wff_opts{ .parse = { .start = tau::wff } };

	// A question timeout can be handled by the caller. A command deadline
	// stops even a probe, whether it needs a solver or has a cached answer.
	TEST_CASE("an expired command stops the next question before its cache or solver") {
		using clock = std::chrono::steady_clock;
		tref f = tau::get("x:bv[8] = {23}:bv[8]", wff_opts).value_or(nullptr);
		REQUIRE(f);
		REQUIRE(bv_formula_sat_status<node_t>(f).value() == bv_sat_status::sat);
		const auto created = cvc5_solvers_created.load();
		{
			limits_scope command(clock::now() - std::chrono::seconds(1));
			time_budget_handled probe;
			CHECK_THROWS_AS(bv_formula_sat_status<node_t>(f), limit_reached);
			CHECK_THROWS_AS(solve_bv<node_t>(f), limit_reached);
			CHECK(limits_scope::reached() == limit_kind::time);
			CHECK_FALSE(probe.ran_out());
			CHECK(cvc5_solvers_created.load() == created);
		}
		CHECK(bv_formula_sat_status<node_t>(f).value() == bv_sat_status::sat);
	}

	TEST_CASE("a spent budget stops even a cached decision until its scope ends") {
		tref f = tau::get("ex x:bv[8] x = {9}:bv[8]", wff_opts).value_or(nullptr);
		REQUIRE(f);
		auto decide = [&] { return bv_formula_sat_status<node_t>(f).value(); };
		REQUIRE(decide() == bv_sat_status::sat);
		{
			time_budget_handled probe;
			note_time_budget_exhausted("earlier");
			CHECK(decide() == bv_sat_status::unknown);
		}
		CHECK(decide() == bv_sat_status::sat);
	}

	TEST_CASE("a model search with no question time left starts no solver") {
		tref f = tau::get("x:bv[8] = {23}:bv[8]", wff_opts).value_or(nullptr);
		REQUIRE(f);
		const auto created = cvc5_solvers_created.load();
		time_budget_handled spent(std::chrono::seconds(0));
		CHECK_FALSE(solve_bv<node_t>(f).value().has_value());
		CHECK(spent.ran_out());
		CHECK_FALSE(spent.own_bound());
		CHECK(cvc5_solvers_created.load() == created);
	}

	TEST_CASE("one command spends a bitvector question's allowance once") {
		const size_t timeout = bv_solve_timeout;
		const size_t nodes = bv_bitblast_max_nodes;
		bv_solve_timeout = 1;
		bv_bitblast_max_nodes = 0;
		take_time_budget_exhausted();
		auto wff = [](const std::string& src) {
			return tau::get(src, wff_opts).value_or(nullptr);
		};
		tref hard = wff("all x:bv[16] ex y:bv[16] "
			"all z:bv[16] ex u:bv[16] (y * x != z * u && z - u < z + y "
			"&& x * z != y * u + {3}:bv[16])");
		REQUIRE( hard );
		// The caller handles each missing answer separately. Count actual
		// solver starts so a fast second try cannot pass as a saved one.
		auto ask = [&](size_t seconds, bool fresh) {
			bv_solve_timeout = seconds;
			time_budget_handled probe;
			const auto before = cvc5_solvers_created.load();
			CHECK(bv_formula_sat_status<node_t>(hard).value()
				== bv_sat_status::unknown);
			CHECK((cvc5_solvers_created.load() > before) == fresh);
			CHECK(probe.own_bound());
			CHECK(time_budget_exhausted() == "bitvector time limit reached "
				"(bv-solve-timeout, " + std::to_string(seconds) + " s)");
			CHECK(time_budget_report().nodes().empty());
		};
		{
			limits_scope command;
			{
				// A shorter turn spends none of the user's allowance.
				time_budget_handled turn(std::chrono::seconds(0));
				CHECK(bv_formula_sat_status<node_t>(hard).value()
					== bv_sat_status::unknown);
				CHECK(turn.ran_out());
				CHECK_FALSE(turn.own_bound());
			}
			ask(1, true);
			{
				limits_scope nested;
				ask(1, false);
			}
			// A caller that discards a failed probe can clear the ordinary
			// verdicts without giving the command more question time.
			tau::clear_caches();
			ask(1, false);
			ask(2, true);
			ask(1, false);
			// Even a saved timeout yields to a limit of the command.
			time_budget_handled probe;
			limits().deadline = limits_state::clock::now();
			CHECK_THROWS_AS(bv_formula_sat_status<node_t>(hard), limit_reached);
			CHECK(limits_scope::reached() == limit_kind::time);
			CHECK_FALSE(probe.ran_out());
		}
		{
			limits_scope next;
			ask(1, true);
			time_budget_handled probe;
			limits().memory = 1;
			limits().process_start = limits().accounted_start = 0;
			limits().next_measure = {};
			CHECK_THROWS_AS(bv_formula_sat_status<node_t>(hard), limit_reached);
			CHECK(limits_scope::reached() == limit_kind::memory);
			CHECK_FALSE(probe.ran_out());
		}
		// once a budget ran out, the unit of work asks nothing more
		note_time_budget_exhausted("earlier");
		tref easy = wff("ex x:bv[8] x = {3}:bv[8]");
		REQUIRE( easy );
		CHECK( bv_formula_sat_status<node_t>(easy).value() == bv_sat_status::unknown );
		take_time_budget_exhausted();
		tau::clear_caches();
		bv_solve_timeout = timeout;
		bv_bitblast_max_nodes = nodes;
	}

	TEST_CASE("a quantified question is answered within its budget") {
		const size_t nodes = bv_bitblast_max_nodes;
		bv_bitblast_max_nodes = 0;
		take_time_budget_exhausted();
		tref f = tau::get("all x:bv[8] ex y:bv[8] x * y = x",
			wff_opts).value_or(nullptr);
		REQUIRE( f );
		CHECK( bv_formula_sat_status<node_t>(f).value() == bv_sat_status::sat );
		CHECK( take_time_budget_exhausted().empty() );
		bv_bitblast_max_nodes = nodes;
	}

	TEST_CASE("solving a question past its budget gives no solution") {
		const size_t timeout = bv_solve_timeout;
		bv_solve_timeout = 1;
		take_time_budget_exhausted();
		tref hard = tau::get("all x:bv[16] ex y:bv[16] "
			"all z:bv[16] ex u:bv[16] (y * x != z * u && z - u < z + y "
			"&& x * z != y * u + {3}:bv[16])", wff_opts).value_or(nullptr);
		REQUIRE( hard );
		const auto start = std::chrono::steady_clock::now();
		CHECK( !solve_bv<node_t>(hard).value().has_value() );
		CHECK( std::chrono::steady_clock::now() - start
			< std::chrono::seconds(30) );
		CHECK( take_time_budget_exhausted().find("bv-solve-timeout, 1 s")
			!= std::string::npos );
		// once a budget ran out, nothing more is solved
		note_time_budget_exhausted("earlier");
		tref easy = tau::get("x:bv[8] = {3}:bv[8]", wff_opts)
			.value_or(nullptr);
		REQUIRE( easy );
		CHECK( !solve_bv<node_t>(easy).value().has_value() );
		take_time_budget_exhausted();
		CHECK( solve_bv<node_t>(easy).value().has_value() );
		bv_solve_timeout = timeout;
	}

	TEST_CASE("the quick decision counts both signs of a closed question") {
		const auto x = make_bitvector_var(bv_sort(12), "x");
		const auto y = make_bitvector_var(bv_sort(12), "y");
		const auto same = make_term_equal(make_bitvector_mul(x, x),
			make_bitvector_mul(y, y));
		// Two squares cost 288 gates once and 576 for both signs.
		CHECK( bv_quick_circuit({ same }, false) );
		CHECK( !bv_quick_circuit({ make_term_forall(x,
			make_term_exists(y, same)) }, true) );
		CHECK( bv_quick_circuit({ falling_chain(16, 12) }, true) );

		// y = x answers every x.
		const tref f = tau::get("all x:bv[12] ex y:bv[12] (y * y = x * x)",
			wff_opts).value_or(nullptr);
		REQUIRE( f );
		CHECK( bv_formula_sat_status<node_t>(f, closed_decision::quick).value()
			== bv_sat_status::unknown );
		CHECK( bv_formula_sat_status<node_t>(f).value() == bv_sat_status::sat );
	}

	TEST_CASE("a bounded question decided sat is solved for its model") {
		take_time_budget_exhausted();
		tref f = tau::get("ex y:bv[8] z:bv[8] * y = {6}:bv[8]",
			wff_opts).value_or(nullptr);
		REQUIRE( f );
		auto s = solve_bv<node_t>(f).value();
		REQUIRE( s.has_value() );
		CHECK( s->size() == 1 );
		CHECK( take_time_budget_exhausted().empty() );
	}

	// A quantified question with a quotient and a remainder by a value
	// goes to the bits; their answers are those of the bitvector algebra,
	// by 0 too: x = (x / y) * y + x % y for every x and y, x / 0 has every
	// bit set and x % 0 is x.
	TEST_CASE("quantified quotients and remainders are those of the algebra") {
		take_time_budget_exhausted();
		auto status = [&](const std::string& src) {
			tref f = tau::get(src, wff_opts).value_or(nullptr);
			REQUIRE( f );
			return bv_formula_sat_status<node_t>(f).value();
		};
		CHECK( status("all x:bv[4] all y:bv[4] "
			"x = ((x / y) * y) + (x % y)") == bv_sat_status::sat );
		CHECK( status("all x:bv[4] all y:bv[4] (y != {0}:bv[4] "
			"|| (x / y = {15}:bv[4] && x % y = x))")
			== bv_sat_status::sat );
		CHECK( status("ex x:bv[4] ex y:bv[4] (y = {0}:bv[4] "
			"&& (x / y != {15}:bv[4] || x % y != x))")
			== bv_sat_status::unsat );
		CHECK( status("all x:bv[4] all y:bv[4] (y = {0}:bv[4] "
			"|| x % y < y)") == bv_sat_status::sat );
		CHECK( status("ex x:bv[4] ex y:bv[4] x % y > y")
			== bv_sat_status::sat );
		CHECK( take_time_budget_exhausted().empty() );
		tau::clear_caches();
	}

	TEST_CASE("the two clocks judge whether a check was cut off") {
		using namespace std::chrono_literals;
		// the tolerance at a turn of 1 s is 11 ms
		CHECK( !bv_check_cut_off(50ms, 52ms, 100ms) );
		CHECK( !bv_check_cut_off(20ms, 31ms, 1s) );
		CHECK( !bv_check_cut_off(1s, 1060ms, 60s) );
		// the steady clock reached the turn
		CHECK( bv_check_cut_off(100ms, 95ms, 100ms) );
		// the system clock reached the turn
		CHECK( bv_check_cut_off(95ms, 100ms, 100ms) );
		// the clocks disagree: the system clock moved during the check
		CHECK( bv_check_cut_off(20ms, 31ms + 1ns, 1s) );
		CHECK( bv_check_cut_off(31ms + 1ns, 20ms, 1s) );
		CHECK( bv_check_cut_off(20ms, -3600s, 1s) );
	}

	TEST_CASE("any check with a spent deadline is unknown and noted") {
		const auto spent = std::chrono::steady_clock::now()
			- std::chrono::seconds(1);
		for (const char* src : {
			"x:bv[8] = {3}:bv[8]",
			"ex x:bv[8] x = {3}:bv[8]",
			"all x:bv[8] ex y:bv[8] x + y = {3}:bv[8]" })
		{
			CAPTURE(src);
			tref f = tau::get(src, wff_opts).value_or(nullptr);
			REQUIRE( f );
			subtree_map<node_t, bv> vars, free_vars;
			auto q = bv_eval_node<node_t>(tau::traverser(f), vars,
				free_vars);
			REQUIRE( q.has_value() );
			take_time_budget_exhausted();
			take_time_budget_report();
			auto decide = [&q](std::chrono::steady_clock::time_point at,
				bool& ran_out)
			{
				cvc5::Solver solver(cvc5_term_manager);
				config_cvc5_solver(solver, true, false);
				solver.assertFormula(q.value());
				return bv_check_sat(solver, at, ran_out);
			};
			bool ran_out = false;
			CHECK( decide(spent, ran_out) == bv_sat_status::unknown );
			CHECK( ran_out );
			CHECK( take_time_budget_exhausted() == bv_solve_timeout_message() );
			take_time_budget_report();
			ran_out = false;
			CHECK( decide(std::chrono::steady_clock::time_point::max(),
				ran_out) == bv_sat_status::sat );
			CHECK( !ran_out );
			CHECK( take_time_budget_exhausted().empty() );
		}
	}

	TEST_CASE("a cut-off check says whether bv-solve-timeout was its bound") {
		using namespace std::chrono;
		const size_t timeout = bv_solve_timeout;
		const size_t nodes = bv_bitblast_max_nodes;
		bv_bitblast_max_nodes = 0;
		take_time_budget_exhausted();
		tref hard = tau::get("all x:bv[16] ex y:bv[16] "
			"all z:bv[16] ex u:bv[16] (y * x != z * u && z - u < z + y "
			"&& x * z != y * u + {3}:bv[16])", wff_opts).value_or(nullptr);
		REQUIRE( hard );
		{
			// bv-solve-timeout ends first; cvc5 does not decide it in a second
			time_budget_handled far_off(hours(1));
			bv_solve_timeout = 1;
			bool own = false;
			bv_question_deadline(&own);
			CHECK( own );
			CHECK( bv_formula_sat_status<node_t>(hard).value()
				== bv_sat_status::unknown );
			CHECK( far_off.ran_out() );
			CHECK( far_off.own_bound() );
		}
		{
			// the shared deadline ends first, spent: cvc5 is not asked
			time_budget_handled spent(nanoseconds::zero());
			bv_solve_timeout = 60;
			bool own = true;
			bv_question_deadline(&own);
			CHECK( !own );
			CHECK( bv_formula_sat_status<node_t>(hard).value()
				== bv_sat_status::unknown );
			CHECK( spent.ran_out() );
			CHECK( !spent.own_bound() );
		}
		{
			// the scope's cap of one question equals bv-solve-timeout
			time_budget_handled tied(hours(1), seconds(1));
			bv_solve_timeout = 1;
			bool own = false;
			bv_question_deadline(&own);
			CHECK( own );
			CHECK( bv_formula_sat_status<node_t>(hard).value()
				== bv_sat_status::unknown );
			CHECK( tied.ran_out() );
			CHECK( tied.own_bound() );
		}
		CHECK( time_budget_exhausted().empty() );
		bv_solve_timeout = timeout;
		bv_bitblast_max_nodes = nodes;
	}

	TEST_CASE("the quantifier-free decision ends by the shared deadline") {
		const bool decision = bv_quantifier_free_decision;
		bv_quantifier_free_decision = true;
		tref f = tau::get("ex x:bv[8] x = {9}:bv[8]", wff_opts)
			.value_or(nullptr);
		REQUIRE( f );
		{
			time_budget_handled spent(std::chrono::nanoseconds::zero());
			CHECK( bv_formula_sat_status<node_t>(f).value()
				== bv_sat_status::unknown );
			CHECK( spent.ran_out() );
		}
		tau::clear_caches();
		CHECK( bv_formula_sat_status<node_t>(f).value()
			== bv_sat_status::sat );
		bv_quantifier_free_decision = decision;
	}

	// With cvc5's resource limit and nested elimination a cut search called
	// this unsatisfiable chain sat; under the time limit it never may.
	TEST_CASE("the 4-level bv[16] chain is never sat under a time limit") {
		tref chain = tau::get("all x:bv[16] ex y:bv[16] all z:bv[16] "
			"ex w:bv[16] ((x:bv[16] < y:bv[16] && y:bv[16] < z:bv[16]) "
			"|| (z:bv[16] < w:bv[16] && w:bv[16] < x:bv[16]))",
			wff_opts).value_or(nullptr);
		REQUIRE( chain );
		subtree_map<node_t, bv> vars, free_vars;
		auto q = bv_eval_node<node_t>(tau::traverser(chain), vars,
			free_vars);
		REQUIRE( q.has_value() );
		take_time_budget_exhausted();
		take_time_budget_report();
		for (int ms : { 1, 5, 20, 50, 100, 500 }) {
			CAPTURE(ms);
			cvc5::Solver solver(cvc5_term_manager);
			config_cvc5_solver(solver, true, true,
				cvc5_option_set::nested_qe);
			solver.assertFormula(q.value());
			bool ran_out = false;
			const auto status = bv_check_sat(solver,
				std::chrono::steady_clock::now()
					+ std::chrono::milliseconds(ms), ran_out);
			CHECK( status != bv_sat_status::sat );
			CHECK( ran_out == !take_time_budget_exhausted().empty() );
			take_time_budget_report();
		}
	}
}
