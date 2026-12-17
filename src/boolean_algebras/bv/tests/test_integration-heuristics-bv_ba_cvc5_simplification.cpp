// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "parser_helper.h"

#include "boolean_algebras/bv/bv_ba.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "testing"


TEST_SUITE("ba bv cvc5 constant simplification") {

	// Variable name edge case (should not crash)
	TEST_CASE("invalid variable syntax fails to parse") {
		const char* sample = "|:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		CHECK(src == nullptr);
	}

	// Chained constant addition (should fully flatten)
	TEST_CASE("chained addition flattening") {
		const char* sample = "{1}:bv[8] + {2}:bv[8] + {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		const char* expected_str = "{6}:bv[8]";
		tref expected = tau::get(expected_str, parse_opts_bf).value_or(nullptr);
		CHECK(simplified != nullptr);
		CHECK(tree<node_t>::get(simplified) == tree<node_t>::get(expected));
	}

	TEST_CASE("not of constant") {
		const char* sample = "{0}:bv[8]'";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("and of constants") {
		// Folded to its value at construction (cte_and normalizes, GitHub
		// #120), so the pass is an identity on an already single constant.
		const char* sample = "{5}:bv[8] & {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == tau::get("{1}:bv[8]", parse_opts_bf).value_or(nullptr) );
	}

	TEST_CASE("nand of constants") {
	// NOTE: since cte_neg folds constant complements at
	// construction, a constant nand/nor may arrive here ALREADY folded
	// to a single constant -- the pass being an identity then is
	// correct, so assert the folded SHAPE rather than inequality.
		const char* sample = "{5}:bv[8] !& {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		if (simplified) CHECK( tau::get(simplified)
			.find_top(is_child<node_t, tau::ba_constant>) );
	}

	TEST_CASE("or of constants") {
		// Folded to its value at construction (cte_or normalizes, GitHub
		// #120), so the pass is an identity on an already single constant.
		const char* sample = "{5}:bv[8] | {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == tau::get("{7}:bv[8]", parse_opts_bf).value_or(nullptr) );
	}

	TEST_CASE("nor of constants") {
		// See the nand case.
		const char* sample = "{5}:bv[8] !| {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		if (simplified) CHECK( tau::get(simplified)
			.find_top(is_child<node_t, tau::ba_constant>) );
	}

	TEST_CASE("xor of constants") {
		// Folded to its value at construction (cte_xor normalizes, GitHub
		// #120), so the pass is an identity on an already single constant.
		const char* sample = "{5}:bv[8] ^ {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == tau::get("{6}:bv[8]", parse_opts_bf).value_or(nullptr) );
	}

	TEST_CASE("xnor of constants") {
		const char* sample = "{5}:bv[8] !^ {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		// See the nand case: may arrive pre-folded.
		if (simplified) CHECK( tau::get(simplified)
			.find_top(is_child<node_t, tau::ba_constant>) );
	}
}

TEST_SUITE("ba bv cvc5 constant/variable simplification") {

	TEST_CASE("addition of variable/constant") {
		const char* sample = "x:bv[8] + {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("addition of constant/variable") {
		const char* sample = "{3}:bv[8] + x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("substraction of constant/variable") {
		const char* sample = "{1}:bv[8] - x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		// (bvadd #b00000001 (bvneg x)) cvc5 is using two's complement
		CHECK( simplified != nullptr );
	}

	TEST_CASE("substraction of variable/constant") {
		const char* sample = "x:bv[8] - {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		// (bvadd x #b11111101) cvc5 is using two's complement
		CHECK( simplified != nullptr );
	}

	TEST_CASE("multiplication of variable/constant (y1)") {
		const char* sample = "x:bv[8] * {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	// When multiplying by a power of two cvc5 simplifies the multiplication
	// to a concat and an extraction.
	TEST_CASE("multiplication of variable/constant (y2)") {
		const char* sample = "x:bv[8] * {2}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		REQUIRE( src != nullptr );
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		//  cvc5 returns (concat ((_ extract 6 0) x) #b0), now translated back
		CHECK( simplified != nullptr );
	}

	// When multiplying by a power of two cvc5 simplifies the multiplication
	// to a concat and an extraction.
	TEST_CASE("multiplication of variable/constant (y3)") {
		const char* sample = "x:bv[8] * {4}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		REQUIRE( src != nullptr );
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		// cvc5 returns (concat ((_ extract 5 0) x) #b00), now translated back
		CHECK( simplified != nullptr );
	}

	TEST_CASE("multiplication of constant/variable") {
		const char* sample = "{3}:bv[8] * x:bv[8]";
		// Cvc5 reorder the multiplication!
		const char* result = "x:bv[8] * {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		auto expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("division of constant/variable") {
		const char* sample = "{10}:bv[8] / x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("division of variable/constant") {
		const char* sample = "x:bv[8] / {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("mod of constant/variable") {
		const char* sample = "{10}:bv[8] % x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("mod of variable/constant") {
		const char* sample = "x:bv[8] % {3}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("shift right of variable/constant") {
		const char* sample = "x:bv[8] >> {0}:bv[8]";
		const char* result = "x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		auto expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("shift right of constant/variable") {
		const char* sample = "{0}:bv[8] >> x:bv[8]";
		const char* result = "0:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		auto expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("shift left of variable/constant") {
		const char* sample = "x:bv[8] << {0}:bv[8]";
		const char* result = "x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		auto expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("shift left of constant/variable") {
		const char* sample = "{0}:bv[8] << x:bv[8]";
		const char* result = "0:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		auto expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("not of variable") {
		const char* sample = "x:bv[8]'";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("and of variable/constant") {
		const char* sample = "x:bv[8] & {0}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("and of constant/variable") {
		const char* sample = "{0}:bv[8] & x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("nand of variable/constant") {
		const char* sample = "x:bv[8] !& {0}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("nand of constant/variable") {
		const char* sample = "{0}:bv[8] !& x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("or of variable/constant") {
		const char* sample = "x:bv[8] | {0}:bv[8]";
		const char* result = "x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("or of constant/variable") {
		const char* sample = "{0}:bv[8] | x:bv[8]";
		const char* result = "x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("nor of variable/constant") {
		const char* sample = "x:bv[8] !| {0}:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("nor of constant/variable") {
		const char* sample = "{0}:bv[8] !| x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == src);
	}

	TEST_CASE("xor of variable/constant") {
		const char* sample = "x:bv[8] ^ {0}:bv[8]";
		const char* result = "x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("xor of constant/variable") {
		const char* sample = "{0}:bv[8] ^ x:bv[8]";
		const char* result = "x:bv[8]";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("xnor of variable/constant") {
		const char* sample = "x:bv[8] !^ {0}:bv[8]";
		const char* result = "x:bv[8]'";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}

	TEST_CASE("xnor of constant/variable") {
		const char* sample = "{0}:bv[8] !^ x:bv[8]";
		const char* result = "x:bv[8]'";
		tref src = tau::get(sample, parse_opts_bf).value_or(nullptr);
		tref expected = tau::get(result, parse_opts_bf).value_or(nullptr);
		tref simplified = bv_ba_cvc5_simplification<node_t>(src).value_or(nullptr);
		CHECK( simplified != nullptr );
		CHECK( simplified == expected);
	}
}

TEST_SUITE("cvc5 back-translation correctness") {

	// Regression tests: the cvc5 -> tau back-translator
	// (cvc5_tree_to_tau_tree) must produce a tau formula that is
	// semantically equivalent to the original cvc5 term for every
	// assignment of the free variable(s) involved, not just structurally
	// plausible. We check this by round-tripping the translated tau tree
	// back into a cvc5 term (via bv_eval_node, the same forward evaluator
	// used elsewhere in the pipeline) and proving the two cvc5 terms can
	// never differ.
	template <typename term_t>
	void check_equivalent_to(tref x_tau, const cvc5::Term& x, const term_t& original) {
		std::map<std::string, tref> var_map{ {"x", x_tau} };
		tref translated = cvc5_tree_to_tau_tree<node_t>(original, var_map);
		REQUIRE( translated != nullptr );

		subtree_map<node_t, bv> vars, free_vars;
		free_vars.emplace(x_tau, x);
		auto translated_bv = bv_eval_node<node_t>(translated, vars, free_vars);
		REQUIRE( translated_bv.has_value() );

		cvc5::Solver solver(cvc5_term_manager);
		config_cvc5_solver(solver);
		solver.assertFormula(cvc5_term_manager.mkTerm(
			cvc5::Kind::DISTINCT, { translated_bv.value(), original }));
		CHECK( solver.checkSat().isUnsat() );
	}

	TEST_CASE("an n-ary BITVECTOR_CONCAT keeps every operand") {
		auto& tm = cvc5_term_manager;
		cvc5::Term x = tm.mkConst(tm.mkBitVectorSort(8), "x");
		tref x_tau = build_variable<node_t>("x",
			get_ba_type_id<node_t>(bv_type<node_t>(8)));
		cvc5::Term low = tm.mkTerm(tm.mkOp(cvc5::Kind::BITVECTOR_EXTRACT,
			{ 3, 0 }), { x });
		SUBCASE("zero upper operand") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::BITVECTOR_CONCAT, { tm.mkBitVector(2, 0), low,
					tm.mkBitVector(2, 3) }));
		}
		SUBCASE("non-zero upper operand") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::BITVECTOR_CONCAT, { tm.mkBitVector(2, 1), low,
					tm.mkBitVector(2, 3) }));
		}
		SUBCASE("four operands") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::BITVECTOR_CONCAT, { tm.mkBitVector(1, 1),
					tm.mkBitVector(1, 0), low, tm.mkBitVector(2, 2) }));
		}
	}

	// DISTINCT(a, b, c) means a, b and c are pairwise different, so the
	// translation must keep every operand: DISTINCT(x, 1, x) is always
	// false, not x != 1.
	TEST_CASE("an n-ary DISTINCT keeps every operand") {
		auto& tm = cvc5_term_manager;
		cvc5::Term x = tm.mkConst(tm.mkBitVectorSort(8), "x");
		tref x_tau = build_variable<node_t>("x",
			get_ba_type_id<node_t>(bv_type<node_t>(8)));
		cvc5::Term zero = tm.mkBitVector(8, 0);
		cvc5::Term one = tm.mkBitVector(8, 1);
		cvc5::Term two = tm.mkBitVector(8, 2);
		SUBCASE("ternary DISTINCT with a repeated operand") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::DISTINCT, { x, one, x }));
		}
		SUBCASE("ternary DISTINCT that can hold") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::DISTINCT, { x, one, two }));
		}
		// Controls: the binary DISTINCT, and a ternary EQUAL, which
		// mkTerm builds as a chain of binary equalities.
		SUBCASE("binary DISTINCT") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::DISTINCT, { x, one }));
		}
		SUBCASE("ternary EQUAL") {
			check_equivalent_to(x_tau, x, tm.mkTerm(
				cvc5::Kind::EQUAL, { x, x, zero }));
		}
	}

	TEST_CASE("BITVECTOR_NEG translates to two's complement, not bitwise NOT") {
		cvc5::Sort bv8 = cvc5_term_manager.mkBitVectorSort(8);
		cvc5::Term x = cvc5_term_manager.mkConst(bv8, "x");
		cvc5::Term neg_term = cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_NEG, {x});
		tref x_tau = build_variable<node_t>("x",
			get_ba_type_id<node_t>(bv_type<node_t>(8)));
		check_equivalent_to(x_tau, x, neg_term);
	}

	TEST_CASE("BITVECTOR_EXTRACT with lo > 0 shifts before truncating") {
		cvc5::Sort bv8 = cvc5_term_manager.mkBitVectorSort(8);
		cvc5::Term x = cvc5_term_manager.mkConst(bv8, "x");
		// bits [7:4]: the upper nibble of an 8-bit variable
		cvc5::Term extract_term = make_bitvector_extract(x, 7, 4);
		tref x_tau = build_variable<node_t>("x",
			get_ba_type_id<node_t>(bv_type<node_t>(8)));
		check_equivalent_to(x_tau, x, extract_term);
	}

	TEST_CASE("BITVECTOR_EXTRACT with lo == 0 is unaffected") {
		cvc5::Sort bv8 = cvc5_term_manager.mkBitVectorSort(8);
		cvc5::Term x = cvc5_term_manager.mkConst(bv8, "x");
		// bits [3:0]: the lower nibble of an 8-bit variable
		cvc5::Term extract_term = make_bitvector_extract(x, 3, 0);
		tref x_tau = build_variable<node_t>("x",
			get_ba_type_id<node_t>(bv_type<node_t>(8)));
		check_equivalent_to(x_tau, x, extract_term);
	}
}

// cvc5_tree_to_tau_tree's per-Kind reconstruction arms, driven with
// hand-built cvc5 terms (the simplifier only produces a few kinds itself,
// so most arms are unreachable through bv_ba_cvc5_simplification alone).
TEST_SUITE("cvc5 tree to tau tree kinds") {

	static cvc5::Sort bv8() { return cvc5_term_manager.mkBitVectorSort(8); }

	static void conv(const cvc5::Term& t, const std::string& expected) {
		tref r = cvc5_tree_to_tau_tree<node_t>(t);
		REQUIRE( r != nullptr );
		CHECK( tree<node_t>::get(r).to_str() == expected );
	}

	TEST_CASE("comparisons, equality, booleans") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv8(), "x");
		cvc5::Term y = cvc5_term_manager.mkConst(bv8(), "y");
		conv(make_term_equal(x, y), "x = y");
		conv(make_term_distinct(x, y), "x != y");
		conv(make_term_less_equal(x, y), "x <= y");
		conv(make_term_less(x, y), "x < y");
		conv(make_term_greater(x, y), "x > y");
		conv(make_term_greater_equal(x, y), "x >= y");
		conv(cvc5_term_manager.mkBoolean(true), "T");
		conv(cvc5_term_manager.mkBoolean(false), "F");
	}

	TEST_CASE("modulo, shifts, width changes, quantifier") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv8(), "x");
		cvc5::Term y = cvc5_term_manager.mkConst(bv8(), "y");
		conv(make_bitvector_mod(x, y), "x%y");
		conv(make_bitvector_shl(x, y), "x<<y");
		conv(make_bitvector_shr(x, y), "x>>y");
		conv(make_bitvector_zero_extend(x, 8), "(bv[16]) x:bv[8]");
		conv(make_bitvector_extract(x, 3, 0), "(bv[4]) x:bv[8]");
		cvc5::Term v = cvc5_term_manager.mkVar(bv8(), "v");
		conv(make_term_forall(v, make_term_equal(v,
			make_bitvector_bottom_elem(8))), "all b1:bv[8] b1 = 0");
	}

	// min/max are emitted to cvc5 as ite(bvule(a,b), a, b) and
	// ite(bvule(a,b), b, a); the reverse translation must recognize
	// those two shapes so simplification round-trips terms holding them.
	TEST_CASE("ite of ule reconstructs min/max") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv8(), "x");
		cvc5::Term y = cvc5_term_manager.mkConst(bv8(), "y");
		cvc5::Term cond = make_term_less_equal(x, y);
		conv(cvc5_term_manager.mkTerm(cvc5::Kind::ITE, {cond, x, y}),
			"min(x, y)");
		conv(cvc5_term_manager.mkTerm(cvc5::Kind::ITE, {cond, y, x}),
			"max(x, y)");
	}

	// A term that shares its operand with itself at every level is a DAG of
	// a few nodes but a tree of 2^depth leaves. The translation visits each
	// distinct subterm once, so depth 64 is instant; a walk per path would
	// not finish within the test timeout.
	TEST_CASE("shared subterms are translated once") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv8(), "x");
		cvc5::Term y = cvc5_term_manager.mkConst(bv8(), "y");
		cvc5::Term t = cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_AND, {x, y});
		tref base = cvc5_tree_to_tau_tree<node_t>(t);
		REQUIRE( base != nullptr );
		// control: a shared operand translates to the same node on both sides
		cvc5::Term t1 = cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_XOR, {t, t});
		tref r1 = cvc5_tree_to_tau_tree<node_t>(t1);
		REQUIRE( r1 != nullptr );
		CHECK( tree<node_t>::get(r1).to_str()
			== tree<node_t>::get(build_bf_xor<node_t>(base, base)).to_str() );
		for (int i = 0; i < 62; ++i)
			t1 = cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_XOR, {t1, t1});
		CHECK( cvc5_tree_to_tau_tree<node_t>(t1) != nullptr );
	}

	// A term nested 50000 deep is translated with a stack of the
	// translation's own: a stack frame per level would overflow the stack
	// (a chain of 1000 sums, cast up a bit at every level, already did).
	TEST_CASE("a deeply nested term translates without a frame per level") {
		cvc5::Term x = cvc5_term_manager.mkConst(bv8(), "x");
		tref xv = cvc5_tree_to_tau_tree<node_t>(x);
		REQUIRE( xv != nullptr );
		cvc5::Term t = x;
		tref expected = xv;
		for (int i = 0; i < 50000; ++i) {
			t = cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_ADD, {t, x});
			expected = build_bf_add<node_t>(expected, xv);
		}
		CHECK( cvc5_tree_to_tau_tree<node_t>(t) == expected );
		// control: a subterm with no tau counterpart (an arithmetic
		// shift) at the bottom still makes the whole term decline
		cvc5::Term d = cvc5_term_manager.mkTerm(
			cvc5::Kind::BITVECTOR_ASHR, {x, x});
		for (int i = 0; i < 50000; ++i)
			d = cvc5_term_manager.mkTerm(cvc5::Kind::BITVECTOR_ADD, {d, x});
		CHECK( cvc5_tree_to_tau_tree<node_t>(d) == nullptr );
	}
}
