// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "ltl_aba_limits.h"

#include <string>

using namespace idni::tau_lang;

TEST_SUITE("ltl_verdict_unknown") {

	TEST_CASE("no flag leaves the unrealizable verdict decided") {
		ltl_verdict_scope scope;
		CHECK_FALSE( ltl_verdict_unknown_cause().has_value() );
	}

	TEST_CASE("an undecided check names the check and no option") {
		ltl_verdict_scope scope;
		ltl_verdict_undecided = true;
		auto cause = ltl_verdict_unknown_cause();
		REQUIRE( cause.has_value() );
		CHECK( ltl_verdict_unknown_message(*cause)
			== "UNKNOWN: unrealizable only because a feasibility check "
			"gave no answer; realizability could not be decided" );
	}

	TEST_CASE("the outermost scope clears the flag") {
		{
			ltl_verdict_scope scope;
			ltl_verdict_undecided = true;
		}
		CHECK_FALSE( ltl_verdict_unknown_cause().has_value() );
	}

	TEST_CASE("a nested scope passes the flag on to the enclosing one") {
		ltl_verdict_scope outer;
		{
			ltl_verdict_scope inner;
			ltl_verdict_undecided = true;
		}
		CHECK( ltl_verdict_unknown_cause().has_value() );
	}
}
