// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_integration-satisfiability_helper.h"
#include "parser_helper.h"
#include "test_bv_sat_status.h"


TEST_SUITE("quantified bitvector continuations") {
	TEST_CASE("a retained witness does not let an output see the next input") {
		// A bare wff parse leaves streams unclassified. Supply the
		// direction tags a run has after specification parsing.
		const size_t type = bv_type_id<node_t>(2);
		const tref x = tau::build_bf_variable("x", type);
		const tref output = build_out_var_at_n<node_t>("o1", 0, type);
		REQUIRE( tau::get(output).is_output_variable() );
		for (bool later : { false, true }) {
			const tref input = build_in_var_at_n<node_t>("i1",
				later ? 1 : 0, type);
			REQUIRE( tau::get(input).is_input_variable() );
			const tref step = tau::build_wff_ex(tau::trim(x),
				tau::build_wff_and(tau::build_bf_eq(x, output),
					tau::build_bf_eq(x, input)), false);
			REQUIRE( tau::get(step).find_top(is_quantifier<node_t>) );
			REQUIRE( get_free_vars<node_t>(step).size() == 2 );
			auto sat = is_run_satisfiable_by_steps<node_t>({ step });
			REQUIRE( sat.has_value() );
			CHECK( sat.value() == !later );
		}
	}
	TEST_CASE("a fixpoint implication checks all assignments of its state") {
		tref a = parse_wff_or_fail(
			"ex x:bv[2] (x = o1[0]:bv[2] && x < { 2 }:bv[2])");
		tref b = parse_wff_or_fail("o1[0]:bv[2] = { 0 }:bv[2]");
		result<bool> r;
		bool undecided = false;
		CHECK_FALSE( fixpoint_implies<node_t>(r, a, b, &undecided) );
		CHECK( fixpoint_implies<node_t>(r, b, a, &undecided) );
		CHECK_FALSE( undecided );
		CHECK_FALSE( r.has_error() );
	}
}

TEST_SUITE("Alignments bv[16]") {
	TEST_CASE("equal_lookback_one_st") {
		CHECK_FALSE(sat_or_fail("(always o1[t-1]:bv[16] = { 0 }) && (sometimes ([t > 0] && o1[t]:bv[16] = { 1 } && o1[t-1]:bv[16] = { 0 }))."));
	}
	TEST_CASE("smaller_lookback_one_st") {
		CHECK(sat_or_fail("(always (o1[t]:bv[16] = o1[t-1]:bv[16] && o1[t-1]:bv[16] = { 1 })) && (sometimes o2[t]:bv[16] = { 0 })."));
	}
	TEST_CASE("greater_lookback_one_st") {
		CHECK_FALSE(sat_or_fail("(always o1[t]:bv[16] = o1[t-1]:bv[16]) && (sometimes ([t > 1] && o1[t]:bv[16] != o1[t-2]:bv[16]))."));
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
	TEST_CASE("simple_andreis_test_case") {
		tref spec = spec_or_fail("always (((i1[t] + i2[t]) <= ((i1[t] + i2[t]) >> { 3 }:bv[16])) ? o1[t] = (i1[t] + i2[t]) : o1[t] = (i1[t] + i2[t])').");
		auto exec = transform_to_execution<node_t>(spec);
		REQUIRE(exec.has_value());
		CHECK(exec.value() != tau::_F());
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
		CHECK_FALSE(sat_or_fail("(always (o1[t]:bv[4] = { 1 } && o2[t]:bv[4] = { 1 })) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 1 })) && (sometimes ([t > 1] && o2[t-2]:bv[4] = { 0 }))."));
	}
	TEST_CASE("greater_lookback_two_st_2") {
		CHECK_FALSE(sat_or_fail("(always (o1[t]:bv[4] = { 1 } && o2[t]:bv[4] = { 1 })) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 0 })) && (sometimes ([t > 1] && o2[t-2]:bv[4] = { 1 }))."));
	}
	TEST_CASE("smaller_lookback_two_st_1") {
		CHECK_FALSE(sat_or_fail("(always (o1[t-2]:bv[4] = { 0 } && o2[t-2]:bv[4] = { 0 })) && (sometimes o1[t]:bv[4] = { 1 }) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 0 }))."));
	}
	TEST_CASE("smaller_lookback_two_st_2") {
		CHECK_FALSE(sat_or_fail("(always (o1[t-2]:bv[4] = { 0 } && o2[t-2]:bv[4] = { 0 })) && (sometimes o1[t]:bv[4] = { 0 }) && (sometimes ([t > 0] && o1[t-1]:bv[4] = { 1 }))."));
	}
	TEST_CASE("mixed_lookback_two_st_1") {
		CHECK_FALSE(sat_or_fail("(always o1[t-2]:bv[4] = { 1 }) && (sometimes ([t > 2] && o1[t-3]:bv[4] = { 0 })) && (sometimes o1[t]:bv[4] = { 1 })."));
	}
	TEST_CASE("mixed_lookback_two_st_2") {
		CHECK_FALSE(sat_or_fail("(always o1[t-2]:bv[4] = { 1 }) && (sometimes ([t > 2] && o1[t-3]:bv[4] = { 1 })) && (sometimes o1[t]:bv[4] = { 0 })."));
	}
}

TEST_SUITE("cvc5_satisfiability") {

	TEST_CASE("all x ex y x + y = { #b1 }:bv[4]") {
		const std::string sample = "all x ex y x + y = { #b1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_sat<node_t>(formula) );
	}

	TEST_CASE("all x x + y = { #b1 }:bv[4]") {
		const std::string sample = "all x x + y = { #b1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		// y is implicitlly existentially quantified by cvc5
		CHECK( bv_unsat<node_t>(formula) );
		CHECK( bv_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x > { 0 }") {
		const std::string sample = "all x x > { 0 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_unsat<node_t>(formula) );
		CHECK( bv_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x + { 1 } = { 1 }") {
		const std::string sample = "all x x + { 1 } = { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_unsat<node_t>(formula) );
		CHECK( bv_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x + { 1 } < { 1 }") {
		const std::string sample = "all x x + { 1 } < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_unsat<node_t>(formula) );
		CHECK( bv_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	TEST_CASE("all x x + { 1 }:bv[4] < { 1 }:bv[4]") {
		const std::string sample = "all x x + { 1 }:bv[4] < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		// false with and without wrapping: x = 0 gives 1 < 1
		CHECK( bv_unsat<node_t>(formula) );
		CHECK( bv_valid<node_t>(build_wff_neg<node_t>(formula)) );
	}

	// the sum wraps at the declared width: x = 15 gives 0 < 1
	TEST_CASE("ex x x + { 1 }:bv[4] < { 1 }:bv[4]") {
		const std::string sample = "ex x x + { 1 }:bv[4] < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_sat<node_t>(formula) );
	}

	TEST_CASE("all x x + { 1 }:bv[4] > x") {
		const std::string sample = "all x x + { 1 }:bv[4] > x";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_unsat<node_t>(formula) );
	}
}

// min/max are converted for cvc5 as ite(bvule(a,b), ...); these check the
// conversion by validity/satisfiability of the defining properties.
TEST_SUITE("cvc5_satisfiability: min/max") {

	TEST_CASE("all x all y min(x, y:bv[4]) <= x") {
		const std::string sample = "all x all y min(x, y:bv[4]) <= x";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_valid<node_t>(formula) );
	}

	TEST_CASE("all x all y ( min(x, y:bv[4]) = x || min(x, y) = y )") {
		const std::string sample =
			"all x all y ( min(x, y:bv[4]) = x || min(x, y) = y )";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_valid<node_t>(formula) );
	}

	TEST_CASE("all x all y min(x, y:bv[4]) + max(x, y) = x + y") {
		const std::string sample =
			"all x all y min(x, y:bv[4]) + max(x, y) = x + y";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_valid<node_t>(formula) );
	}

	TEST_CASE("ex x min(x, { 3 }:bv[4]) = { 2 }:bv[4]") {
		const std::string sample = "ex x min(x, { 3 }:bv[4]) = { 2 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_sat<node_t>(formula) );
	}

	TEST_CASE("ex x max(x, { 3 }:bv[4]) < { 3 }:bv[4]") {
		const std::string sample = "ex x max(x, { 3 }:bv[4]) < { 3 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		CHECK( bv_unsat<node_t>(formula) );
	}
}

// BA-1: bv_formula_sat_status tells a definite "unsat" from a "cannot
// decide" (cvc5 unknown, or translation failure).
TEST_SUITE("bv_formula_sat_status (BA-1)") {

	TEST_CASE("sat formula") {
		const std::string sample = "ex x x = { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		auto status = bv_formula_sat_status<node_t>(formula).value();
		REQUIRE( status.has_value() );
		CHECK( status.value() == bv_sat_status::sat );
	}

	TEST_CASE("unsat formula") {
		const std::string sample = "all x x + { 1 }:bv[4] < { 1 }:bv[4]";
		auto formula = tau::get(sample, parse_opts_wff).value_or(nullptr);
		auto status = bv_formula_sat_status<node_t>(formula).value();
		REQUIRE( status.has_value() );
		CHECK( status.value() == bv_sat_status::unsat );
	}
}
