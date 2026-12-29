// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"
#include "boolean_algebras/bv/float/float_words.h"

#include "numeric_oracle/bv_terms.h"
#include "overflow_mode.h"
#include "scoped_value.h"
#include "test_bv_sat_status.h"

#include <algorithm>
#include <optional>
#include <random>
#include <tuple>

namespace {

// cvc5 takes a sort width as a 32-bit value; the widths here stay a few bits
cvc5::Sort bv_sort(size_t w) {
	DBG(assert(w >= 1 && w <= 0xffffffffu);)
	return cvc5_term_manager.mkBitVectorSort(static_cast<uint32_t>(w));
}

// The terms that only these cases write by hand.
template <cvc5::Kind K>
cvc5::Term joined(const cvc5::Term& a, const cvc5::Term& b) {
	return cvc5_terms::make(K, { a, b });
}
constexpr auto make_term_or = joined<cvc5::Kind::OR>;
constexpr auto make_term_distinct = joined<cvc5::Kind::DISTINCT>;
constexpr auto make_term_less = joined<cvc5::Kind::BITVECTOR_ULT>;
constexpr auto make_term_less_equal = joined<cvc5::Kind::BITVECTOR_ULE>;
constexpr auto make_term_greater = joined<cvc5::Kind::BITVECTOR_UGT>;
constexpr auto make_term_greater_equal = joined<cvc5::Kind::BITVECTOR_UGE>;
constexpr auto make_bitvector_nand = joined<cvc5::Kind::BITVECTOR_NAND>;
constexpr auto make_bitvector_nor = joined<cvc5::Kind::BITVECTOR_NOR>;
constexpr auto make_bitvector_xnor = joined<cvc5::Kind::BITVECTOR_XNOR>;

template <cvc5::Kind K>
cvc5::Term quantified(const cvc5::Term& var, const cvc5::Term& body) {
	return bv_eval_detail::bind_word(cvc5_terms::current(), K, var, body);
}
constexpr auto make_term_forall = quantified<cvc5::Kind::FORALL>;
constexpr auto make_term_exists = quantified<cvc5::Kind::EXISTS>;

cvc5::Term make_bitvector_var(const cvc5::Sort& s, const std::string& name) {
	return cvc5_term_manager.mkVar(s, name);
}

cvc5::Term make_bitvector_min(const cvc5::Term& a, const cvc5::Term& b) {
	return cvc5_terms::make(cvc5::Kind::ITE, { make_term_less_equal(a, b), a, b });
}

cvc5::Term make_bitvector_max(const cvc5::Term& a, const cvc5::Term& b) {
	return cvc5_terms::make(cvc5::Kind::ITE, { make_term_less_equal(a, b), b, a });
}

// The same question for the bits: @p root of `words`, and the term of each cvc5 term.
struct words_of {
	word_terms words;
	std::unordered_map<cvc5::Term, word_term> of;
	word_term root{};

	explicit words_of(const cvc5::Term& f) {
		cvc5_post_order(cvc5_terms::current(), f,
			[&](const cvc5::Term& t) { return of.contains(t); },
			[&](const cvc5::Term& t) { return of.emplace(t, copy(t)).second; });
		root = of.at(f);
	}

private:
	word_term copy(const cvc5::Term& t) {
		using cvc5::Kind;
		const Kind k = t.getKind();
		const size_t width = cvc5_terms::width(t);
		std::vector<word_term> x;
		for (size_t i = 0; i < t.getNumChildren(); ++i) x.push_back(of.at(t[i]));
		switch (k) {
		case Kind::CONST_BOOLEAN: return words.truth(t.getBooleanValue());
		case Kind::CONST_BITVECTOR: return words.value(t);
		case Kind::CONSTANT: case Kind::VARIABLE: return words.open(k, width, "");
		case Kind::BITVECTOR_ZERO_EXTEND:
			return words.extend(x[0], width - words.width(x[0]));
		case Kind::BITVECTOR_EXTRACT: return words.extract(x[0],
			t.getOp()[0].getUInt32Value(), t.getOp()[1].getUInt32Value());
		default: return words.make(k, x);
		}
	}
};

std::optional<bool> on_bits(const cvc5::Term& f, size_t max_width, size_t max_nodes,
	auto... more)
{
	const words_of q(f);
	return cvc5_bitblast_sat(q.words, q.root, max_width, max_nodes, more...);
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

const char* bit_answer(std::optional<bool> b) {
	return !b ? "declined" : *b ? "sat" : "unsat";
}

void check_bits(const cvc5::Term& f, std::optional<bool> want, size_t nodes = size_t{1} << 20) {
	const auto got = on_bits(f, 16, nodes);
	INFO(f.toString() << " expected " << bit_answer(want) << " got " << bit_answer(got));
	CHECK(got == want);
}

} // namespace

TEST_SUITE("cvc5_bitblast_sat") {

	TEST_CASE("agrees with cvc5 on random quantified formulas") {
		formula_gen gen(20260928);
		size_t decided = 0, compared = 0;
		for (size_t i = 0; i < 400; ++i) {
			const cvc5::Term f = gen.formula(4);
			const auto bdd = on_bits(f, 16, size_t{1} << 20);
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
			const auto f = gen.formula(4);
			CAPTURE(i);
			CAPTURE(f.toString());
			const auto bits = on_bits(f, 16, size_t{1} << 20);
			if (!bits) {
				FAIL_CHECK("bitblaster declined");
				continue;
			}
			++decided;
			if (const auto ref = cvc5_sat(f)) {
				++compared;
				CHECK(*bits == *ref);
			}
		}
		CHECK( decided == 400 );
		CHECK( compared > 300 );
	}

	TEST_CASE("a rising chain of remainders longer than the values is unsatisfiable") {
		// 37 values of 8 bits are 3 modulo 7, the last 255: 37 steps up
		// from a free r0 fit, 38 do not
		check_bits(rising_remainder_chain(8, 37), true);
		check_bits(rising_remainder_chain(8, 38), false);
	}

	TEST_CASE("a falling chain longer than the values is unsatisfiable") {
		// 255 steps down from a free x0 fit in 8 bits, 256 do not
		CHECK( on_bits(falling_chain(8, 255), 16, size_t{1} << 20)
			== std::optional<bool>(true) );
		CHECK( on_bits(falling_chain(8, 256), 16, size_t{1} << 20)
			== std::optional<bool>(false) );
	}

	TEST_CASE("a table too small for every node built decides the same") {
		// the nodes of the terms already read are freed as the table
		// fills; 512 nodes decide what 2^20 do for most formulas
		formula_gen gen(20260928);
		size_t decided = 0;
		for (size_t i = 0; i < 400; ++i) {
			const cvc5::Term f = gen.formula(4);
			const auto small = on_bits(f, 16, 512);
			if (!small) continue;
			++decided;
			CAPTURE(f.toString());
			CHECK( small == on_bits(f, 16, size_t{1} << 20) );
		}
		CHECK( decided > 300 );
	}

	TEST_CASE("a falling chain fits in a table smaller than all it builds") {
		// the chain builds some 2^16 nodes, of which a few hundred are
		// read at any time
		CHECK( on_bits(falling_chain(8, 255), 16, size_t{1} << 13)
			== std::optional<bool>(true) );
		CHECK( on_bits(falling_chain(8, 256), 16, size_t{1} << 13)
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
		check_bits(sat, true);
		check_bits(unsat, false);
		for (size_t nodes = 1; nodes <= 64; ++nodes) {
			CAPTURE(nodes);
			const auto a = on_bits(sat, 16, nodes);
			CHECK( (!a || *a) );
			const auto b = on_bits(unsat, 16, nodes);
			CHECK( (!b || !*b) );
		}
	}

	TEST_CASE("declines what it has no circuit or room for") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv_sort(8), "dx");
		cvc5::Term y = cvc5_term_manager.mkConst(bv_sort(8), "dy");
		cvc5::Term z = cvc5_term_manager.mkConst(bv_sort(17), "dz");
		CHECK( !on_bits(make_term_equal(z, z), 16, 1024) );
		CHECK( !on_bits(make_term_equal(cvc5_term_manager.mkTerm(
			cvc5::Kind::BITVECTOR_SDIV, { x, y }), x), 16, 1024) );
		CHECK( !on_bits(make_term_equal(
			make_bitvector_mul(x, y), make_bitvector_value(8, 1)), 16, 64) );
		CHECK( on_bits(make_term_equal(
			make_bitvector_mul(x, y), make_bitvector_value(8, 1)), 16, 1 << 16)
			== std::optional<bool>(true) );
		// a product of two 16-bit values would not fit; a square does
		cvc5::Term u = cvc5_term_manager.mkConst(bv_sort(16), "du");
		cvc5::Term v = cvc5_term_manager.mkConst(bv_sort(16), "dv");
		CHECK( !on_bits(make_term_equal(
			make_bitvector_mul(u, v), make_bitvector_value(16, 2)), 16,
			size_t{1} << 20) );
		CHECK( on_bits(make_term_equal(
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
				check_bits(right, true);
				check_bits(wrong, false);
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
		check_bits(make_term_distinct(xy, sum), false, 1024);
		check_bits(make_term_equal(xy, sum), true, 1024);
	}

	TEST_CASE("a quotient past 10 bits declines unless its divisor is a constant") {
		cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(16), "qa");
		cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(16), "qb");
		const auto two = make_bitvector_value(16, 2);
		check_bits(make_term_equal(make_bitvector_div(a, b), two), std::nullopt);
		check_bits(make_term_equal(make_bitvector_mod(a, b), two), std::nullopt);
		// 65535 / 10 = 6553 and 65535 % 10 = 5.
		const auto ten = make_bitvector_value(16, 10);
		const auto quotient = make_term_equal(make_bitvector_div(a, ten),
			make_bitvector_value(16, 6553));
		for (uint64_t r : { 6u, 5u })
			check_bits(make_term_and(quotient, make_term_equal(make_bitvector_mod(a, ten),
				make_bitvector_value(16, r))), r == 5);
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
		CHECK( !on_bits(equals_two(product({ a, b })), 16, nodes) );
		CHECK( !on_bits(equals_two(product({ three, a, b })), 16,
			nodes) );
		CHECK( !on_bits(equals_two(product({ a, three, b })), 16,
			nodes) );
		// a square by a constant stays small
		CHECK( on_bits(equals_two(product({ three, a, a })), 16,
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
		CHECK( !on_bits(product_is(2), 16, nodes, never, &late,
			cvc5_bitblast_product_width, &outgrown) );
		CHECK( !late );
		CHECK( outgrown );
		// decided with it lifted: 1 * 2 is 2, and no product of two values
		// is odd unless both are
		CHECK( on_bits(product_is(2), 16, nodes, never, &late,
			SIZE_MAX, &outgrown) == std::optional<bool>(true) );
		CHECK( !outgrown );
		const cvc5::Term odd_of_even = make_term_and(
			make_term_equal(make_bitvector_and(a,
				make_bitvector_value(11, 1)), make_bitvector_value(11, 0)),
			product_is(3));
		CHECK( on_bits(odd_of_even, 16, nodes, never, &late,
			SIZE_MAX, &outgrown) == std::optional<bool>(false) );
		// a table too small for it is room too
		CHECK( !on_bits(product_is(2), 16, 64, never, &late,
			SIZE_MAX, &outgrown) );
		CHECK( outgrown );
	}

	TEST_CASE("what no room lifts is not declined for want of room") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv_sort(8), "ox");
		cvc5::Term y = cvc5_term_manager.mkConst(bv_sort(8), "oy");
		cvc5::Term z = cvc5_term_manager.mkConst(bv_sort(17), "oz");
		const auto never = data_bdd::clock::time_point::max();
		bool late = false;
		auto declined = [&](const cvc5::Term& f, size_t nodes,
			data_bdd::clock::time_point deadline, bool out_of_room)
		{
			CAPTURE(f.toString());
			bool outgrown = !out_of_room;
			const auto answer = on_bits(f, 16, nodes, deadline,
				&late, SIZE_MAX, &outgrown);
			INFO("expected decline, got " << bit_answer(answer));
			CHECK(!answer);
			CHECK(outgrown == out_of_room);
		};
		declined(make_term_equal(z, z), 1024, never, false);
		// an operator without a circuit (signed division): an unsigned
		// quotient has one now, and on a table too small for it that
		// decline is for want of room
		declined(make_term_equal(cvc5_term_manager.mkTerm(
			cvc5::Kind::BITVECTOR_SDIV, { x, y }), x), 1024, never, false);
		declined(make_term_equal(make_bitvector_div(x, y), x), 1024, never, true);
		// nor is a passed deadline
		const auto past = data_bdd::clock::now() - std::chrono::seconds(1);
		declined(falling_chain(8, 255), size_t{1} << 20, past, false);
		CHECK( late );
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
			const words_of on(question);
			bit_model bits;
			REQUIRE(bv_try_bits(on.words, on.root, 2, bv_bitblast_max_nodes,
				never, late, true, &bits) == true);
			CHECK_FALSE(late);
			CHECK(bits.values.at(on.of.at(x)) == expected);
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
		time_budget_handled budget;
		const auto never = std::chrono::steady_clock::time_point::max();
		bool late = true;
		const cvc5::Term x = make_bitvector_var(bv_sort(24), "ux");
		const cvc5::Term y = make_bitvector_var(bv_sort(24), "uy");
		// every 24-bit value has a negation, past bv-bitblast-max-width
		const words_of negation(make_term_forall(x, make_term_exists(y,
			make_term_equal(make_bitvector_add(x, y),
				make_bitvector_value(24, 0)))));
		CHECK( bv_decide_what_cvc5_left(negation.words, negation.root, never, late)
			== std::optional<bool>(true) );
		CHECK( !late );
		// control: not every 24-bit value is the double of one
		const words_of halves(make_term_forall(x, make_term_exists(y,
			make_term_equal(make_bitvector_add(y, y), x))));
		CHECK( bv_decide_what_cvc5_left(halves.words, halves.root, never, late)
			== std::optional<bool>(false) );
		CHECK( take_time_budget_exhausted().empty() );
		take_time_budget_report();
	}

	// cvc5 refutes `all x, y, z ex o` over these products at once, and on the
	// negation, which is the same question, its search does not end.
	TEST_CASE("a closed question cvc5 does not end on is decided by its negation") {
		time_budget_handled budget;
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
		auto verdict = [](const cvc5::Term& formula, cvc5_option_set options, size_t units) {
			cvc5_solver s;
			config_cvc5_solver(s, true, true, options);
			s.setOption("rlimit", std::to_string(units));
			s.assertFormula(formula);
			return bv_verdict_of(s, s.checkSat());
		};
		auto variables = [](size_t width, const std::string& prefix) {
			std::vector<cvc5::Term> vars;
			for (int i = 0; i < 4; ++i)
				vars.push_back(make_bitvector_var(bv_sort(width), prefix + std::to_string(i)));
			return vars;
		};
		auto v = variables(4, "v");
		// The quantified square equation is false.
		const auto closed = make_term_forall(v[0], make_term_exists(v[1],
			make_term_forall(v[2], make_term_exists(v[3], make_term_equal(
				make_bitvector_add(make_bitvector_mul(v[0], v[1]), v[2]),
				make_bitvector_mul(v[3], v[3]))))));
		for (size_t units = 1; units <= size_t{1} << 18; units *= 2) {
			CAPTURE(units);
			CAPTURE(closed.toString());
			CHECK(verdict(closed, cvc5_options, units) != bv_sat_status::sat);
		}
		// The alternating bitvector sentence is false even when the solver
		// reports sat under a resource bound.
		v = variables(2, "u");
		const auto nested = make_term_exists(v[0], make_term_forall(v[1],
			make_term_exists(v[2], make_term_forall(v[3], make_term_equal(
				make_bitvector_or(v[1], make_bitvector_xor(v[3], v[2])),
				make_bitvector_xor(make_bitvector_add(v[3], v[2]),
					make_bitvector_and(v[2], cvc5_term_manager.mkBitVector(2, 2))))))));
		for (size_t units = 0; units <= 1024; units += 4) {
			CAPTURE(units);
			CAPTURE(nested.toString());
			CHECK(verdict(nested, cvc5_option_set::nested_qe, units)
				== (units ? bv_sat_status::unknown : bv_sat_status::unsat));
		}
	}

	// No bound of tau's own ends that last attempt undecided: the product
	// of two 32-bit values, which no table of a fixed budget holds, runs
	// on the bits until the user's memory limit stops the command, which
	// then answers that limit instead of an unknown.
	TEST_CASE("what cvc5 leaves undecided stops only at a limit of the user") {
		time_budget_handled budget;
		const auto never = std::chrono::steady_clock::time_point::max();
		const cvc5::Term a = cvc5_term_manager.mkConst(bv_sort(32), "ua");
		const cvc5::Term b = cvc5_term_manager.mkConst(bv_sort(32), "ub");
		const words_of product(make_term_equal(make_bitvector_mul(a, b),
			make_bitvector_value(32, 6)));
		const scoped_value memory{ memory_limit_param, 64 };
		{
			limits_scope command;
			bool late = true;
			CHECK_THROWS_AS( bv_decide_what_cvc5_left(product.words,
				product.root, never, late), limit_reached );
			CHECK( limits_scope::reached() == limit_kind::memory );
		}
		// control: under the same limit a narrow product still decides
		{
			limits_scope command;
			const cvc5::Term c = cvc5_term_manager.mkConst(bv_sort(8),
				"uc");
			const cvc5::Term d = cvc5_term_manager.mkConst(bv_sort(8),
				"ud");
			const words_of narrow(make_term_equal(
				make_bitvector_mul(c, d), make_bitvector_value(8, 6)));
			bool late = true;
			std::optional<bool> v;
			CHECK_NOTHROW( v = bv_decide_what_cvc5_left(narrow.words,
				narrow.root, never, late) );
			CHECK( v == std::optional<bool>(true) );
			CHECK( !late );
			CHECK( limits_scope::reached() == limit_kind::none );
		}
		CHECK( take_time_budget_exhausted().empty() );
		take_time_budget_report();
	}

	TEST_CASE("a passed deadline declines, and says so") {
		bool late = false;
		const auto past = data_bdd::clock::now() - std::chrono::seconds(1);
		CHECK( !on_bits(falling_chain(8, 255), 16, size_t{1} << 20,
			past, &late) );
		CHECK( late );
		late = true;
		CHECK( on_bits(falling_chain(8, 255), 16, size_t{1} << 20,
			data_bdd::clock::now() + std::chrono::hours(1), &late)
			== std::optional<bool>(true) );
		CHECK( !late );
	}

	TEST_CASE("a deadline that passes while the extreme is read is heard") {
		const auto x = cvc5_term_manager.mkConst(bv_sort(4), "x");
		const words_of q(make_term_distinct(x, make_bitvector_value(4, 15)));
		using clock = data_bdd::clock;
		auto greatest = [&](clock::time_point deadline, clock::time_point wait,
			bool& late)
		{
			bit_model found;
			found.order = { q.of.at(x) };
			found.wanted = [&](size_t, const std::string&) {
				while (clock::now() < wait) {}
				return true;
			};
			const auto v = cvc5_bitblast_sat(q.words, q.root, 16, 1024, deadline,
				&late, cvc5_bitblast_product_width, nullptr, &found);
			return v ? found.values.at(q.of.at(x)) : std::string("none");
		};
		bool late = true;
		CHECK( greatest(clock::time_point::max(), clock::now(), late) == "1110" );
		CHECK( !late );
		const auto soon = clock::now() + std::chrono::milliseconds(200);
		CHECK( greatest(soon, soon, late) == "none" );
		CHECK( late );
	}
}

TEST_SUITE("functional quantifiers in cvc5 terms") {

	static cvc5::Term join_over(const cvc5::Term& var, const cvc5::Term& body) {
		return bv_eval_detail::over_all_values(cvc5_terms::current(),
			cvc5::Kind::EXISTS, var, body);
	}

	static cvc5::Term meet_over(const cvc5::Term& var, const cvc5::Term& body) {
		return bv_eval_detail::over_all_values(cvc5_terms::current(),
			cvc5::Kind::FORALL, var, body);
	}

	// fex x f and fall x f, as over_all_values builds them, are the OR and
	// the AND of f over the values of x: for random bodies over 4-bit values,
	// with the free constants x and y of the generator, no model tells them
	// apart, on the bits and in cvc5.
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
				make_term_distinct(join_over(v, body), any),
				make_term_distinct(meet_over(v, body), every) };
			for (const cvc5::Term& d : differ) {
				CAPTURE(d.toString());
				check_bits(d, false);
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
		const cvc5::Term even = join_over(x,
			make_bitvector_mul(x, make_bitvector_value(32, 2)));
		const cvc5::Term other = make_term_distinct(even,
			make_bitvector_value(32, 0xfffffffeu));
		check_bits(other, std::nullopt);
		CHECK( cvc5_sat(other) == std::optional<bool>(false) );
		const cvc5::Term zero_meet = make_term_equal(
			meet_over(x, make_bitvector_add(x,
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
		const auto f = parse_wff_or_fail("x:bv[8] = {23}:bv[8]");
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
		const auto f = parse_wff_or_fail("ex x:bv[8] x = {9}:bv[8]");
		auto decide = [&] { return bv_formula_sat_status<node_t>(f).value(); };
		REQUIRE(decide() == bv_sat_status::sat);
		{
			time_budget_handled probe;
			note_time_budget_exhausted("earlier");
			CHECK(decide() == bv_sat_status::unknown);
		}
		CHECK(decide() == bv_sat_status::sat);
	}

#ifdef TAU_CACHE
	// What a decision answers must not hang on the questions before it. So
	// another one takes its answer only where it would come to it alone.
	TEST_CASE("an answer serves each decision that would give it too") {
		const option_text_guard no_bits("bv-bitblast-max-nodes", "0");
		const option_text_guard no_matrix_bits("bv-bitblast-qf-max-nodes", "0");
		using enum closed_decision;
		auto solvers_for = [](tref f, closed_decision d) {
			const auto before = cvc5_solvers_created.load();
			CHECK( bv_formula_sat_status<node_t>(f, d).value()
				== bv_sat_status::sat );
			return cvc5_solvers_created.load() - before;
		};
		// one kind of binder: a matrix, which plain and linear take one way
		const tref matrix = parse_wff_or_fail("ex x:bv[8] x + x = {6}:bv[8]");
		CHECK( solvers_for(matrix, plain) > 0 );
		CHECK( solvers_for(matrix, linear) == 0 );
		CHECK( solvers_for(matrix, quick) > 0 );
		CHECK( solvers_for(matrix, quick) == 0 );
		tau::clear_caches();
		CHECK( solvers_for(matrix, quick) > 0 );
		CHECK( solvers_for(matrix, plain) == 0 );
		CHECK( solvers_for(matrix, linear) == 0 );
		// with its quantifiers a question has another way as linear
		const tref nested = parse_wff_or_fail(
			"all x:bv[4] ex y:bv[4] x + y = {3}:bv[4]");
		CHECK( solvers_for(nested, quick) > 0 );
		CHECK( solvers_for(nested, plain) == 0 );
		CHECK( solvers_for(nested, linear) > 0 );
		CHECK( solvers_for(nested, linear) == 0 );
		tau::clear_caches();
	}
#endif // TAU_CACHE

	TEST_CASE("a model search with no question time left starts no solver") {
		const auto f = parse_wff_or_fail("x:bv[8] = {23}:bv[8]");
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
		const auto& terms = cvc5_terms::current();
		// Two squares cost 288 gates once and 576 for both signs.
		CHECK( bv_quick_circuit(terms, { same }, false) );
		CHECK( !bv_quick_circuit(terms, { make_term_forall(x,
			make_term_exists(y, same)) }, true) );
		CHECK( bv_quick_circuit(terms, { falling_chain(16, 12) }, true) );

		// y = x answers every x.
		const tref f = parse_wff_or_fail("all x:bv[12] ex y:bv[12] (y * y = x * x)");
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
		time_budget_handled budget;
		struct question { bv_sat_status want; const char* text; };
		using enum bv_sat_status;
		const question cases[] = {
			{ sat, "all x:bv[4] all y:bv[4] x = ((x / y) * y) + (x % y)" },
			{ sat, "all x:bv[4] all y:bv[4] (y != {0}:bv[4] "
				"|| (x / y = {15}:bv[4] && x % y = x))" },
			{ unsat, "ex x:bv[4] ex y:bv[4] (y = {0}:bv[4] "
				"&& (x / y != {15}:bv[4] || x % y != x))" },
			{ sat, "all x:bv[4] all y:bv[4] (y = {0}:bv[4] || x % y < y)" },
			{ sat, "ex x:bv[4] ex y:bv[4] x % y > y" },
		};
		for (const auto& q : cases) {
			CAPTURE(q.text);
			const auto got = bv_status<node_t>(parse_wff_or_fail(q.text));
			INFO("expected " << (q.want == sat ? "sat" : "unsat") << " got "
				<< (!got ? "no status" : *got == sat ? "sat" : *got == unsat ? "unsat" : "unknown"));
			CHECK(got == q.want);
		}
		CHECK_FALSE(budget.ran_out());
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
			auto q = bv_eval_node<node_t>(f, vars, free_vars);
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
		auto q = bv_eval_node<node_t>(chain, vars, free_vars);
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

namespace {

namespace fc = idni::tau_lang::float_core;
using nums = fc::numbers;
using bv_oracle::mask;

std::string binary_digits(uint64_t v, size_t w) {
	std::string s;
	for (size_t i = w; i-- > 0; ) s += v >> i & 1 ? '1' : '0';
	return s;
}

bool names_x(tref t) { return tau::get(t).to_str().front() == 'x'; }

// A term or a formula over the free variables x and y, read for the bits and for cvc5.
struct read_twice {
	word_terms words;
	subtree_map<node_t, word_term> free_words;
	subtree_map<node_t, bv> bound, free_terms;
	word_term for_bits{};
	bv for_cvc5;

	explicit read_twice(tref t) {
		auto w = bv_read_words<node_t>(t, words, free_words);
		auto c = bv_eval_node<node_t>(t, bound, free_terms);
		REQUIRE( w.has_value() );
		REQUIRE( c.has_value() );
		for_bits = w.value();
		for_cvc5 = c.value();
		REQUIRE( words.width(for_bits) == cvc5_terms::width(for_cvc5) );
	}

	// Values of x and y where the bits differ from @p meaning; "" without any.
	std::string wrong_on_bits(size_t nx, size_t ny, auto meaning) {
		using cvc5::Kind;
		auto input = [&](bool is_x, size_t n) -> word_term {
			for (const auto& [var, t] : free_words)
				if (names_x(var) == is_x) return t;
			// the construction can drop a variable that has no bearing
			return words.open(Kind::CONSTANT, n, "");
		};
		const word_term x = input(true, nx), y = input(false, ny);
		const size_t w = words.width(for_bits);
		auto value = [&](uint64_t v) {
			return w ? words.number(w, v) : words.truth(v != 0); };
		word_term table = value(meaning(0, 0));
		for (uint64_t a = 0; a <= mask(nx); ++a) {
			const auto x_is_a = words.make(Kind::EQUAL, { x, words.number(nx, a) });
			for (uint64_t b = 0; b <= mask(ny); ++b) {
				const auto here = words.make(Kind::AND, { x_is_a,
					words.make(Kind::EQUAL, { y, words.number(ny, b) }) });
				table = words.make(Kind::ITE,
					{ here, value(meaning(a, b)), table });
			}
		}
		bit_model at;
		const auto differ = cvc5_bitblast_sat(words, words.make(
			w ? Kind::DISTINCT : Kind::XOR, { for_bits, table }), SIZE_MAX,
			size_t{1} << 20, data_bdd::clock::time_point::max(), nullptr,
			SIZE_MAX, nullptr, &at);
		if (!differ) return "declined";
		return *differ ? "x = " + at.values[x] + ", y = " + at.values[y] : "";
	}

	// The value of the term for cvc5, or its truth as one digit.
	std::string in_cvc5(uint64_t a, uint64_t b) const {
		std::vector<bv> from, to;
		for (const auto& [var, t] : free_terms) {
			from.push_back(t);
			to.push_back(make_bitvector_value(cvc5_terms::width(t),
				names_x(var) ? a : b));
		}
		const bv v = normalize_bv(for_cvc5.substitute(from, to));
		if (v.isBooleanValue()) return v.getBooleanValue() ? "1" : "0";
		return v.isBitVectorValue() ? v.getBitVectorValue(2) : v.toString();
	}
};

enum class kind_of_text { term, formula };
// cvc5 simplifies no quantifier away, and test_float_terms.cpp has its float terms.
enum class readers { both, bits_only };

// Checks @p text against @p meaning at every x of @p nx bits and y of @p ny: as it is
// written and as the construction hooks leave it.
void check_meaning(const std::string& text, size_t nx, size_t ny, auto meaning,
	kind_of_text kind = kind_of_text::term, readers by = readers::both)
{
	CAPTURE(text);
	for (bool hooks : { false, true }) {
		CAPTURE(hooks);
		read_twice r(kind == kind_of_text::formula
			? parse_wff_or_fail(text, hooks) : parse_bf_or_fail(text, hooks));
		CHECK( r.wrong_on_bits(nx, ny, meaning) == "" );
		if (by == readers::bits_only) continue;
		const size_t w = std::max(r.words.width(r.for_bits), size_t{ 1 });
		for (uint64_t a = 0; a <= mask(nx); ++a)
			for (uint64_t b = 0; b <= mask(ny); ++b) {
				const auto got = r.in_cvc5(a, b);
				const auto want = binary_digits(meaning(a, b), w);
				if (got == want) continue;
				INFO("in cvc5 at x = " << a << ", y = " << b);
				CHECK( got == want );
			}
	}
}

std::string typed(const char* name, const char* family, size_t n) {
	return std::string(name) + ":" + family + "[" + std::to_string(n) + "]";
}

int64_t signed_value(uint64_t v, size_t n) {
	return static_cast<int64_t>(v) - (v >> (n - 1) ? int64_t{ 1 } << n : 0);
}

struct written_order { const char* text; bool (*holds)(int64_t, int64_t); };
constexpr written_order relations[] = {
	{ "=", [](int64_t a, int64_t b) { return a == b; } },
	{ "!=", [](int64_t a, int64_t b) { return a != b; } },
	{ "<", [](int64_t a, int64_t b) { return a < b; } },
	{ "!<", [](int64_t a, int64_t b) { return a >= b; } },
	{ "<=", [](int64_t a, int64_t b) { return a <= b; } },
	{ "!<=", [](int64_t a, int64_t b) { return a > b; } },
	{ ">", [](int64_t a, int64_t b) { return a > b; } },
	{ "!>", [](int64_t a, int64_t b) { return a <= b; } },
	{ ">=", [](int64_t a, int64_t b) { return a >= b; } },
	{ "!>=", [](int64_t a, int64_t b) { return a < b; } },
};

} // namespace

// The expected values are worked out here on integers. A shift takes counts past the
// width, and x / 0 has every bit set while x % 0 is x.
TEST_SUITE("the bits and cvc5 read a tree by its meaning") {

	using bv_oracle::op;

	TEST_CASE("every operator of bv") {
		const op binary[] = { op::add, op::sub, op::mul, op::div, op::mod,
			op::shl, op::shr, op::band, op::bor, op::bxor, op::bnand,
			op::bnor, op::bxnor, op::min, op::max };
		for (size_t n = 1; n <= 3; ++n) {
			const bv_oracle::names names{ typed("x", "bv", n), typed("y", "bv", n) };
			auto check = [&](const bv_oracle::term& t) {
				check_meaning(bv_oracle::str(t, n, true, names), n, n,
					[&](uint64_t a, uint64_t b) {
						return bv_oracle::modular(t, a, b, n); });
			};
			const auto x = bv_oracle::leaf(op::x), y = bv_oracle::leaf(op::y);
			for (op o : binary) {
				check(bv_oracle::bin(o, x, y));
				check(bv_oracle::bin(o, x, x));
				check(bv_oracle::bin(o, y, bv_oracle::leaf(op::top)));
				check(bv_oracle::bin(o, bv_oracle::leaf(op::one), x));
				check(bv_oracle::bin(o, x, bv_oracle::leaf(op::zero)));
			}
			check(bv_oracle::un(op::neg, x));
			for (const char* shift : { " << ", " >> " })
				check_meaning("(" + names.x + ")" + shift + bv_oracle::cst(n, n), n, 1,
					[](uint64_t, uint64_t) { return uint64_t{ 0 }; });
		}
	}

	TEST_CASE("every order and its negation, of bv and of int") {
		for (const char* family : { "bv", "int" }) for (size_t n = 1; n <= 3; ++n)
			for (const auto& r : relations)
				check_meaning(typed("x", family, n) + " " + r.text + " "
					+ typed("y", family, n), n, n, [&](uint64_t a, uint64_t b) {
						return family[0] == 'i'
							? r.holds(signed_value(a, n), signed_value(b, n))
							: r.holds(static_cast<int64_t>(a),
								static_cast<int64_t>(b));
					}, kind_of_text::formula);
	}

	TEST_CASE("every operator of int") {
		struct item { const char* text; int64_t (*value)(int64_t, int64_t); };
		// Division truncates toward zero; by zero it is that of bvsdiv and bvsrem.
		const item items[] = {
			{ "(X) + (Y)", [](int64_t a, int64_t b) { return a + b; } },
			{ "(X) - (Y)", [](int64_t a, int64_t b) { return a - b; } },
			{ "(X) * (Y)", [](int64_t a, int64_t b) { return a * b; } },
			{ "(X) / (Y)", [](int64_t a, int64_t b) {
				return b ? a / b : a < 0 ? 1 : -1; } },
			{ "(X) % (Y)", [](int64_t a, int64_t b) { return b ? a % b : a; } },
			{ "min(X, Y)", [](int64_t a, int64_t b) { return std::min(a, b); } },
			{ "max(X, Y)", [](int64_t a, int64_t b) { return std::max(a, b); } },
		};
		for (size_t n = 2; n <= 3; ++n) {
			const auto x = typed("x", "int", n), y = typed("y", "int", n);
			for (const auto& i : items) {
				std::string text;
				for (char c : std::string(i.text))
					text += c == 'X' ? x : c == 'Y' ? y : std::string(1, c);
				check_meaning(text, n, n, [&](uint64_t a, uint64_t b) {
					return static_cast<uint64_t>(i.value(signed_value(a, n),
						signed_value(b, n))) & mask(n); });
			}
			// a count is an unsigned value
			const auto count = "((bv[" + std::to_string(n) + "]) ((" + y + ") & {"
				+ std::to_string(mask(n - 1)) + "}:int[" + std::to_string(n) + "]))";
			check_meaning("(" + x + ") >> " + count, n, n,
				[&](uint64_t a, uint64_t b) {
					return static_cast<uint64_t>(signed_value(a, n)
						>> (b & mask(n - 1))) & mask(n); });
			check_meaning("(" + x + ") << " + count, n, n,
				[&](uint64_t a, uint64_t b) {
					return (a << (b & mask(n - 1))) & mask(n); });
		}
	}

	TEST_CASE("operators of float") {
		const fc::format f{ 3, 2 };
		const fc::core<nums> core(f);
		const auto even = fc::rounding::even;
		const size_t n = f.width();
		auto check = [&](const char* text, auto value) {
			check_meaning(text, n, n, [&](uint64_t a, uint64_t b) -> uint64_t {
				return std::stoull(nums::digits(value(nums::number(n, a),
					nums::number(n, b))), nullptr, 2);
			}, kind_of_text::term, readers::bits_only);
		};
		check("(x:float[3,2]) + (y:float[3,2])",
			[&](auto a, auto b) { return core.add(even, a, b); });
		check("(x:float[3,2]) * (y:float[3,2])",
			[&](auto a, auto b) { return core.mul(even, a, b); });
		check("(x:float[3,2]) / (y:float[3,2])",
			[&](auto a, auto b) { return core.div(even, a, b); });
		check("sqrt(x:float[3,2])",
			[&](auto a, auto) { return core.sqrt(even, a); });
		// The total order of IEEE 754: -0.0 is below 0.0, and a NaN stands at the
		// end of its sign.
		auto place = [&](uint64_t v) {
			return v >> (n - 1) ? ~v & mask(n) : v | uint64_t{ 1 } << (n - 1); };
		check_meaning("x:float[3,2] < y:float[3,2]", n, n,
			[&](uint64_t a, uint64_t b) -> uint64_t {
				return place(a) < place(b); },
			kind_of_text::formula, readers::bits_only);
	}

	TEST_CASE("casts to every width, and equations between extended words") {
		for (size_t n = 1; n <= 3; ++n) for (size_t m = 1; m <= 6; ++m)
			check_meaning("(bv[" + std::to_string(m) + "]) (" + typed("x", "bv", n)
				+ ")", n, 1, [&](uint64_t a, uint64_t) { return a & mask(m); });
		const std::string x = "((bv[6]) (x:bv[3]))", y = "((bv[6]) (y:bv[3]))";
		auto check = [](const std::string& text, auto holds) {
			check_meaning(text, 3, 3, holds, kind_of_text::formula); };
		check("(" + x + " ^ " + y + ") = {4}:bv[6]",
			[](uint64_t a, uint64_t b) { return (a ^ b) == 4; });
		check("(" + x + " ^ " + y + ") != {12}:bv[6]",
			[](uint64_t, uint64_t) { return true; });
		check("(" + x + " >> {2}:bv[6]) = " + y,
			[](uint64_t a, uint64_t b) { return a >> 2 == b; });
		// the count has more digits than the word that is shifted
		check("(" + x + " >> {9}:bv[6]) = " + y,
			[](uint64_t, uint64_t b) { return b == 0; });
		check("(" + x + " + " + y + ") = {9}:bv[6]",
			[](uint64_t a, uint64_t b) { return a + b == 9; });
	}

	TEST_CASE("arithmetic that does not wrap") {
		const overflow_mode_scope exact(true);
		const bv_oracle::names names{ "x:bv[2]", "y:bv[2]" };
		const std::pair<op, size_t> wide[] = { { op::add, 3 }, { op::mul, 4 },
			{ op::min, 2 }, { op::max, 2 }, { op::band, 2 }, { op::bxor, 2 } };
		for (const auto& [o, w] : wide) for (uint64_t c = 0; c <= mask(w); ++c)
			check_meaning("(" + bv_oracle::str(bv_oracle::bin(o,
				bv_oracle::leaf(op::x), bv_oracle::leaf(op::y)), 2, true, names)
				+ ") = " + bv_oracle::cst(c, w), 2, 2,
				[&, o = o, w = w](uint64_t a, uint64_t b) {
					return bv_oracle::binary(o, a, b, w) == c;
				}, kind_of_text::formula);
	}

	TEST_CASE("connectives and quantifiers") {
		auto formula = [](const char* text, auto holds, readers by = readers::bits_only) {
			check_meaning(text, 3, 3, holds, kind_of_text::formula, by); };
		formula("!(x:bv[3] < y:bv[3] && !(x:bv[3] = {2}:bv[3])) "
			"|| (T && y:bv[3] = 1) || F", [](uint64_t a, uint64_t b) {
				return !(a < b && a != 2) || b == 7; }, readers::both);
		formula("all y:bv[3] x:bv[3] <= y",
			[](uint64_t a, uint64_t) { return a == 0; });
		formula("ex y:bv[3] y * y = x:bv[3]", [](uint64_t a, uint64_t) {
			return a == 0 || a == 1 || a == 4; });
		formula("all y:bv[3] ex z:bv[3] z + y = x:bv[3]",
			[](uint64_t, uint64_t) { return true; });
		formula("ex z:bv[3] all w:bv[3] (z <= w && x:bv[3] = z)",
			[](uint64_t a, uint64_t) { return a == 0; });
		// the inner x is another one
		formula("x:bv[3] = {2}:bv[3] && (ex x:bv[3] x = {5}:bv[3]) "
			"&& x:bv[3] < y:bv[3]", [](uint64_t a, uint64_t b) {
				return a == 2 && a < b; });
		check_meaning("fex z ((x:bv[3]) * (z:bv[3]))", 3, 1,
			[](uint64_t a, uint64_t) {
				uint64_t all = 0;
				for (uint64_t z = 0; z < 8; ++z) all |= a * z & 7;
				return all;
			}, kind_of_text::term, readers::bits_only);
		check_meaning("fall z ((x:bv[3]) | (z:bv[3]))", 3, 1,
			[](uint64_t a, uint64_t) { return a; },
			kind_of_text::term, readers::bits_only);
	}
}

namespace {

// A formula that holds, so that a question with it has alternating quantifiers.
const std::string alternation = "(all z:bv[2] ex w:bv[2] w + z = {0}:bv[2])";

using word_pair = std::pair<std::string, std::string>;

/// The bits of x and y in the extreme model of @p text that settles @p first first,
/// found with no more than @p most solvers.
word_pair extreme_of(const std::string& text, bool maximum, char first,
	size_t most = 0)
{
	const tref f = parse_wff_or_fail(text);
	const tref var = tau::get(f).find_top([&](tref t) {
		return is<node_t>(t, tau::variable)
			&& tau::get(t).to_str().front() == first; });
	REQUIRE( var != nullptr );
	// The construction of a constant can bring up the solver that simplifies.
	normalize_bv(make_bitvector_value(1, 1));
	const auto solvers = cvc5_solvers_created.load();
	const auto s = solve_bv_model<node_t>(f, maximum, { var }).value();
	CHECK( cvc5_solvers_created.load() - solvers <= most );
	REQUIRE( s.has_value() );
	word_pair r;
	for (const auto& [v, value] : *s)
		(names_x(v) ? r.first : r.second) = ba_descriptor<bv, node_t>::modular_bits(
			tau::get(value).get_ba_type(), value).value_or("no value");
	return r;
}

/// Checks the extremes of x * y = 4 in three bits (-4 as int), with @p more beside
/// it, against those of all its models.
void check_extremes_of_a_product(const std::string& more, size_t most = 0) {
	for (const char* family : { "bv", "int" })
		for (bool maximum : { false, true }) for (char first : { 'x', 'y' })
	{
		const std::string type = std::string(family) + "[3]";
		CAPTURE(type);
		CAPTURE(maximum);
		CAPTURE(first);
		auto number = [&](uint64_t v) {
			return family[0] == 'i' ? signed_value(v, 3) : static_cast<int64_t>(v); };
		std::optional<std::pair<int64_t, int64_t>> best;
		word_pair want;
		for (uint64_t a = 0; a < 8; ++a) for (uint64_t b = 0; b < 8; ++b) {
			if ((a * b & 7) != 4) continue;
			const auto at = first == 'x' ? std::pair{ number(a), number(b) }
				: std::pair{ number(b), number(a) };
			if (best && (maximum ? at <= *best : at >= *best)) continue;
			best = at;
			want = { binary_digits(a, 3), binary_digits(b, 3) };
		}
		const auto got = extreme_of("x:" + type + " * y:" + type
			+ (family[0] == 'i' ? " = {-4}:" : " = {4}:") + type + more,
			maximum, first, most);
		CHECK( got.first == want.first );
		CHECK( got.second == want.second );
	}
}

/// Of float[3,2], 1.5 is 00111, 2 is 01000 and -1 is 10110. Below zero the greater
/// bits are the lesser number.
void check_extremes_of_a_float(const std::string& more, size_t most = 0) {
	auto extreme = [&](const char* atom, bool maximum) {
		return extreme_of(atom + more, maximum, 'x', most).first; };
	CHECK( extreme("x:float[3,2] < {#b01000}:float[3,2]", true) == "00111" );
	CHECK( extreme("x:float[3,2] > {#b11000}:float[3,2]", false) == "10111" );
	CHECK( extreme("x:float[3,2] < {#b10110}:float[3,2]", true) == "10111" );
	CHECK( extreme("x:float[3,2] > {#b00111}:float[3,2]", false) == "01000" );
}

} // namespace

TEST_SUITE("what the bits decide alone") {

	TEST_CASE("a widened product retries on its own bits without a stale timeout") {
		// 1 * 6 = 6 and 6 ^ 2 = 4. Both readers compare at 11 bits.
		// A 19-bit extension would stop the scan before the product.
		const read_twice q(parse_wff_or_fail(
			"(((bv[19]) (x:bv[11] * y:bv[11])) ^ {2}:bv[19]) = {4}:bv[19]", false));
		REQUIRE( q.for_cvc5.getKind() == cvc5::Kind::EQUAL );
		CHECK( cvc5_terms::width(q.for_cvc5[0]) == 11 );
		const scoped_value first{ bv_bitblast_max_nodes, size_t{1} << 10 };
		const auto never = data_bdd::clock::time_point::max();
		// The first scan declines before it starts a clock. Only the largest
		// cap allows an 11-bit product. None is a timeout.
		constexpr size_t enough = size_t{1} << 22;
		for (size_t cap : { enough, size_t{1} << 12, size_t{0} }) {
			CAPTURE(cap);
			const scoped_value retry{ bv_bitblast_retry_max_nodes, cap };
			bool late = true;
			const auto answer = bv_try_bits(q.words, q.for_bits, 16,
				bv_bitblast_max_nodes, never, late, true);
			const auto want = cap == enough ? std::optional{true} : std::nullopt;
			CHECK( answer == want );
			CHECK_FALSE(late);
		}
	}

	// The numbers of the terms of a manager rise by one for each new term.
	TEST_CASE("a question that the bits decide makes no term of cvc5") {
		const auto sort = bv_sort(4);
		auto mark = [&] { return cvc5_term_manager.mkConst(sort, "mark").getId(); };
		for (const char* text : {
			"all x:bv[4] ex y:bv[4] x + y = {3}:bv[4]",
			"ex x:bv[4] all y:bv[4] (x / y) >= (x % y)" })
		{
			CAPTURE(text);
			const tref f = parse_wff_or_fail(text);
			tau::clear_caches();
			const auto solvers = cvc5_solvers_created.load();
			const auto first = mark(), second = mark();
			CHECK( bv_formula_sat_status<node_t>(f).value() == bv_sat_status::sat );
			CHECK( mark() - second == second - first );
			CHECK( cvc5_solvers_created.load() == solvers );
		}
	}

	TEST_CASE("the extreme of a product is that of all its models") {
		check_extremes_of_a_product(" && " + alternation);
		check_extremes_of_a_product("");
	}

	TEST_CASE("the extreme of a float follows its order") {
		check_extremes_of_a_float(" && " + alternation);
		check_extremes_of_a_float("");
	}

	TEST_CASE("the extreme of a variable that the formula leaves open") {
		const auto text = "(x:bv[3] < y:bv[3] || x:bv[3] >= {5}:bv[3])"
			" && y:bv[3] = {5}:bv[3] && " + alternation;
		const word_pair greatest{ "111", "101" }, least{ "000", "101" };
		CHECK( (extreme_of(text, true, 'x') == greatest) );
		CHECK( (extreme_of(text, false, 'x') == least) );
	}
}

TEST_SUITE("the extreme model that cvc5 finds") {

	// One solver gives the first model and one takes all the bits after it.
	TEST_CASE("one session finds the extremes of a product and of a float") {
		const option_text_guard no_bits("bv-bitblast-max-nodes", "0");
		check_extremes_of_a_product("", 2);
		check_extremes_of_a_float("", 2);
	}

	TEST_CASE("under a limit of the user the extremes are the same") {
		const option_text_guard no_bits("bv-bitblast-max-nodes", "0");
		const limits_scope command(limits_state::clock::now() + std::chrono::hours(1));
		check_extremes_of_a_product("", SIZE_MAX);
	}

	// 65521 is the greatest prime of 16 bits, so its divisors are 1 and itself.
	TEST_CASE("a wide product has its extreme from one session") {
		const auto text = "((bv[32]) x:bv[16]) * ((bv[32]) y:bv[16])"
			" = {65521}:bv[32]";
		const word_pair greatest{ "1111111111110001", "0000000000000001" },
			least{ "0000000000000001", "1111111111110001" };
		CHECK( (extreme_of(text, true, 'x', 2) == greatest) );
		CHECK( (extreme_of(text, false, 'x', 2) == least) );
	}
}
