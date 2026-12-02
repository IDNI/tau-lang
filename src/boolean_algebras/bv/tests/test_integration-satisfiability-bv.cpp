// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_integration-satisfiability_helper.h"
#include "parser_helper.h"

#include "boolean_algebras/bv/heuristics/bv_widening.h"

// Modular bitvector arithmetic for the lifetime of the enclosing scope, for
// a spec that stores a wrapped value without a cast, while the library
// computes bitvector arithmetic without overflow by default (bv_widening).
// It sets the option, as `set bv-widening off` does, so the memos keyed on
// the options drop what the other setting decided.
struct modular_bv_scope {
	bool prev = bv_widening;
	modular_bv_scope() { idni::options().set("bv-widening", false); }
	~modular_bv_scope() { idni::options().set("bv-widening", prev); }
};


TEST_SUITE("Alignments bv[16]") {
	TEST_CASE("equal_lookback_one_st") {
		CHECK_FALSE(sat_or_fail("(always o1[t-1]:bv[16] = { 0 }) && (sometimes o1[t]:bv[16] = { 1 } && o1[t-1]:bv[16] = { 0 })."));
	}
	TEST_CASE("smaller_lookback_one_st") {
		CHECK(sat_or_fail("(always o1[t]:bv[16] = o1[t-1]:bv[16] && o1[t-1]:bv[16] = { 1 }) && (sometimes o2[t]:bv[16] = { 0 })."));
	}
	TEST_CASE("greater_lookback_one_st") {
		CHECK_FALSE(sat_or_fail("(always o1[t]:bv[16] = o1[t-1]:bv[16]) && (sometimes o1[t]:bv[16] != o1[t-2]:bv[16])."));
	}
	TEST_CASE("equal_lookback_two_st") {
		tref spec = spec_or_fail("(always o1[t]:bv[16] = { 0 }) && (sometimes o1[t]:bv[16] = { 0 }) && (sometimes o1[t]:bv[16] = { 1 }).");
		auto exec = transform_to_execution<node_t>(spec);
		REQUIRE(exec.has_value());
		CHECK(exec.value() == tau::_F());
	}
	TEST_CASE("simple_conditional_case") {
		tref spec = spec_or_fail("(always (i1[t]:bv[16] = { 1 } ? o1[t]:bv[16] = { 0 } : o1[t]:bv[16] = { 1 })).");
		auto exec = transform_to_execution<node_t>(spec);
		REQUIRE(exec.has_value());
		CHECK(exec.value() != tau::_F());
	}
	// The sum of two bv[16] inputs and its complement, stored in a bv[16]
	// output: realizable in modular arithmetic, where both wrap.
	TEST_CASE("simple_andreis_test_case") {
		modular_bv_scope modular;
		tref spec = spec_or_fail("always (((i1[t] + i2[t]) <= ((i1[t] + i2[t]) >> { 3 }:bv[16])) ? o1[t] = (i1[t] + i2[t]) : o1[t] = (i1[t] + i2[t])').");
		auto exec = transform_to_execution<node_t>(spec);
		REQUIRE(exec.has_value());
		CHECK(exec.value() != tau::_F());
	}
	// Computed exactly (the default), the sum is 17 bits wide and so is its
	// complement, 131071 - (i1 + i2): for i1 + i2 = 1 the else branch asks
	// o1 to hold 131070, so the spec is unrealizable. With the wrap written
	// as casts it is realizable again.
	TEST_CASE("simple_andreis_test_case: exact arithmetic needs the casts") {
		tref exact = spec_or_fail("always (((i1[t] + i2[t]) <= ((i1[t] + i2[t]) >> { 3 }:bv[16])) ? o1[t] = (i1[t] + i2[t]) : o1[t] = (i1[t] + i2[t])').");
		auto exact_exec = transform_to_execution<node_t>(exact);
		REQUIRE(exact_exec.has_value());
		CHECK(exact_exec.value() == tau::_F());
		tref cast = spec_or_fail("always (((i1[t] + i2[t]) <= ((i1[t] + i2[t]) >> { 3 }:bv[16])) ? o1[t] = (bv[16]) (i1[t] + i2[t]) : o1[t] = ((bv[16]) (i1[t] + i2[t]))').");
		auto cast_exec = transform_to_execution<node_t>(cast);
		REQUIRE(cast_exec.has_value());
		CHECK(cast_exec.value() != tau::_F());
	}
}

// The step at which a sometimes holds may depend on the inputs: no single
// step forces it, but every input sequence reaches it
TEST_SUITE("sometimes over inputs bv[1]") {
	TEST_CASE("reached at a step that depends on the inputs") {
		// i1[t] = 0 && i1[t-1] = 1 cannot hold at two steps in a row
		CHECK(sat_or_fail("sometimes (i1[t]:bv[1] = 1 || i1[t-1]:bv[1] = 0)."));
	}
	TEST_CASE("reached two steps late") {
		CHECK(sat_or_fail("sometimes (i1[t-1]:bv[1] = 1 || i1[t-2]:bv[1] = 0)."));
	}
	TEST_CASE("avoided by a constant input") {
		CHECK_FALSE(sat_or_fail("sometimes i1[t]:bv[1] != i1[t-1]:bv[1]."));
	}
}

TEST_SUITE("Alignments bv[4]") {
	TEST_CASE("greater_lookback_two_st_1") {
		CHECK_FALSE(sat_or_fail("(always o1[t]:bv[4] = { 1 } && o2[t]:bv[4] = { 1 }) && (sometimes o1[t-1]:bv[4] = { 1 }) && (sometimes o2[t-2]:bv[4] = { 0 })."));
	}
	TEST_CASE("greater_lookback_two_st_2") {
		CHECK_FALSE(sat_or_fail("(always o1[t]:bv[4] = { 1 } && o2[t]:bv[4] = { 1 }) && (sometimes o1[t-1]:bv[4] = { 0 }) && (sometimes o2[t-2]:bv[4] = { 1 })."));
	}
	TEST_CASE("smaller_lookback_two_st_1") {
		CHECK_FALSE(sat_or_fail("(always o1[t-2]:bv[4] = { 0 } && o2[t-2]:bv[4] = { 0 }) && (sometimes o1[t]:bv[4] = { 1 }) && (sometimes o1[t-1]:bv[4] = { 0 })."));
	}
	TEST_CASE("smaller_lookback_two_st_2") {
		CHECK_FALSE(sat_or_fail("(always o1[t-2]:bv[4] = { 0 } && o2[t-2]:bv[4] = { 0 }) && (sometimes o1[t]:bv[4] = { 0 }) && (sometimes o1[t-1]:bv[4] = { 1 })."));
	}
	TEST_CASE("mixed_lookback_two_st_1") {
		CHECK_FALSE(sat_or_fail("(always o1[t-2]:bv[4] = { 1 }) && (sometimes o1[t-3]:bv[4] = { 0 }) && (sometimes o1[t]:bv[4] = { 1 })."));
	}
	TEST_CASE("mixed_lookback_two_st_2") {
		CHECK_FALSE(sat_or_fail("(always o1[t-2]:bv[4] = { 1 }) && (sometimes o1[t-3]:bv[4] = { 1 }) && (sometimes o1[t]:bv[4] = { 0 })."));
	}
}

TEST_SUITE("cvc5_satisfiability") {

	TEST_CASE("all x ex y x + y = { #b1 }:bv[4]") {
		const std::string sample = "all x ex y x + y = { #b1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_sat<node_t>(formula) );
	}

	TEST_CASE("all x x + y = { #b1 }:bv[4]") {
		const std::string sample = "all x x + y = { #b1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		// y is implicitlly existentially quantified by cvc5
		CHECK( !is_bv_formula_sat<node_t>(formula) );
		CHECK( is_bv_formula_unsat<node_t>(formula) );
		CHECK( is_bv_formula_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x > { 0 }") {
		const std::string sample = "all x x > { 0 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( !is_bv_formula_sat<node_t>(formula) );
		CHECK( is_bv_formula_unsat<node_t>(formula) );
		CHECK( is_bv_formula_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x + { 1 } = { 1 }") {
		const std::string sample = "all x x + { 1 } = { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( !is_bv_formula_sat<node_t>(formula) );
		CHECK( is_bv_formula_unsat<node_t>(formula) );
		CHECK( is_bv_formula_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x + { 1 } < { 1 }") {
		const std::string sample = "all x x + { 1 } < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( !is_bv_formula_sat<node_t>(formula) );
		CHECK( is_bv_formula_unsat<node_t>(formula) );
		CHECK( is_bv_formula_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x + { 1 }:bv[4] < { 1 }:bv[4]") {
		const std::string sample = "all x x + { 1 }:bv[4] < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		// false with and without wrapping: x = 0 gives 1 < 1
		CHECK( !is_bv_formula_sat<node_t>(formula) );
		CHECK( is_bv_formula_unsat<node_t>(formula) );
		CHECK( is_bv_formula_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	// the sum wraps at the declared width: x = 15 gives 0 < 1
	TEST_CASE("ex x x + { 1 }:bv[4] < { 1 }:bv[4]") {
		const std::string sample = "ex x x + { 1 }:bv[4] < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_sat<node_t>(formula) );
		CHECK( !is_bv_formula_unsat<node_t>(formula) );
	}

	TEST_CASE("all x x + { 1 }:bv[4] > x") {
		const std::string sample = "all x x + { 1 }:bv[4] > x";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( !is_bv_formula_sat<node_t>(formula) );
		CHECK( is_bv_formula_unsat<node_t>(formula) );
	}
}

// min/max are converted for cvc5 as ite(bvule(a,b), ...); these check the
// conversion by validity/satisfiability of the defining properties.
TEST_SUITE("cvc5_satisfiability: min/max") {

	TEST_CASE("all x all y min(x, y:bv[4]) <= x") {
		const std::string sample = "all x all y min(x, y:bv[4]) <= x";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_valid<node_t>(formula) );
	}

	TEST_CASE("all x all y ( min(x, y:bv[4]) = x || min(x, y) = y )") {
		const std::string sample =
			"all x all y ( min(x, y:bv[4]) = x || min(x, y) = y )";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_valid<node_t>(formula) );
	}

	TEST_CASE("all x all y min(x, y:bv[4]) + max(x, y) = x + y") {
		const std::string sample =
			"all x all y min(x, y:bv[4]) + max(x, y) = x + y";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_valid<node_t>(formula) );
	}

	TEST_CASE("ex x min(x, { 3 }:bv[4]) = { 2 }:bv[4]") {
		const std::string sample = "ex x min(x, { 3 }:bv[4]) = { 2 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_sat<node_t>(formula) );
	}

	TEST_CASE("ex x max(x, { 3 }:bv[4]) < { 3 }:bv[4]") {
		const std::string sample = "ex x max(x, { 3 }:bv[4]) < { 3 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( is_bv_formula_unsat<node_t>(formula) );
	}
}

// BA-1: is_bv_formula_sat collapsed a definite "unsat" and a "cannot
// decide" (cvc5 unknown, or translation failure) into the same false
// return. bv_formula_sat_status exposes the distinction; is_bv_formula_sat
// must still behave exactly as before on top of it.
TEST_SUITE("bv_formula_sat_status (BA-1)") {

	TEST_CASE("sat formula") {
		const std::string sample = "ex x x = { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		auto status = bv_formula_sat_status<node_t>(formula).value();
		REQUIRE( status.has_value() );
		CHECK( status.value() == bv_sat_status::sat );
		CHECK( is_bv_formula_sat<node_t>(formula) );
	}

	TEST_CASE("unsat formula") {
		const std::string sample = "all x x + { 1 }:bv[4] < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		auto status = bv_formula_sat_status<node_t>(formula).value();
		REQUIRE( status.has_value() );
		CHECK( status.value() == bv_sat_status::unsat );
		CHECK( !is_bv_formula_sat<node_t>(formula) );
	}
}
