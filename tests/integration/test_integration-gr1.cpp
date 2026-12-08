// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The GR(1) engine: its backward step, fixpoints, shapes and verdicts.

#include "test_integration-satisfiability_helper.h"

// The backward step of @p x, an always body, read at step 1.
static tref pre(tref x, pre_mode m) {
	std::set<std::pair<std::string, int_t>> initials;
	const trefs vars = io_vars_of(x);
	auto at = fm_at_time_point<node_t>(x, vars, 1);
	REQUIRE( at.has_value() );
	auto r = controllable_pre<node_t>(at.value(), vars, initials, 1, m);
	REQUIRE( r.has_value() );
	return r.value();
}

TEST_SUITE("gr1 controllable_pre") {

	TEST_CASE("controllable_pre: who can force what") {
		tref copy = spec_always_body("always o1[t] = i1[t].");
		tref out1 = spec_always_body("always o1[t] = 1.");
		tref in1  = spec_always_body("always i1[t] = 1.");
		CHECK( tau::get(pre(copy, pre_mode::system)).equals_T() );
		CHECK( tau::get(pre(out1, pre_mode::system)).equals_T() );
		CHECK( tau::get(pre(out1, pre_mode::environment)).equals_F() );
		CHECK( tau::get(pre(out1, pre_mode::single_player)).equals_T() );
		CHECK( tau::get(pre(in1, pre_mode::system)).equals_F() );
		CHECK( tau::get(pre(in1, pre_mode::environment)).equals_T() );
		CHECK( tau::get(pre(copy, pre_mode::environment)).equals_F() );
	}
}

TEST_SUITE("gr1 options") {

	TEST_CASE("the _g monitors are reserved streams") {
		CHECK( is_reserved_stream_name("_gh") );
		CHECK( is_reserved_stream_name("_gp0") );
		CHECK( !is_reserved_stream_name("_g") );
		CHECK( !is_reserved_stream_name("o1") );
	}
}
