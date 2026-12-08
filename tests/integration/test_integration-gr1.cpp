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

// A shape of a safety body and guarantee bodies, each spec-parsed as the
// body of `always`; the window is read at the deepest lookback.
static gr1_shape<node_t> shape_of(const char* safety,
	std::vector<const char*> guarantees, std::vector<const char*> assumptions = {})
{
	auto body = [](const char* b) {
		if (std::string(b) == "T") return tau::_T();
		return spec_always_body(("always (" + std::string(b) + ").").c_str());
	};
	gr1_shape<node_t> s;
	s.safety = body(safety);
	for (auto g : guarantees) s.guarantees.push_back(body(g));
	for (auto a : assumptions) s.assumptions.push_back(body(a));
	s.clauses.push_back({ s.safety, 0 });
	s.initial = tau::_T();
	subtree_set<node_t> seen;
	auto collect = [&](tref f) {
		for (tref v : io_vars_of(f)) if (seen.insert(v).second)
			s.io_vars.push_back(v);
	};
	collect(s.safety);
	for (tref g : s.guarantees) collect(g);
	for (tref a : s.assumptions) collect(a);
	return s;
}

// Whether @p a and @p b hold in the same windows.
static bool same_region(tref a, tref b) {
	auto ab = is_nso_impl<node_t>(a, b), ba = is_nso_impl<node_t>(b, a);
	REQUIRE( ab.has_value() );
	REQUIRE( ba.has_value() );
	return ab.value() && ba.value();
}

static gr1_solution<node_t> solved(const gr1_shape<node_t>& s, int_t tp) {
	std::set<std::pair<std::string, int_t>> initials;
	auto r = solve_gr1<node_t>(s, initials, tp);
	REQUIRE( r.has_value() );
	return r.value();
}

TEST_SUITE("gr1 solve_gr1") {

	TEST_CASE("an output that can always meet its guarantee") {
		auto sol = solved(shape_of("T", { "o1[t]:sbf = 1" }), 1);
		CHECK( tau::get(sol.stages.win).equals_T() );
		REQUIRE( sol.stages.y.size() == 1 );
		CHECK( sol.stages.y[0].size() >= 2 );
	}

	TEST_CASE("a guarantee only the environment can meet") {
		auto sol = solved(shape_of("T", { "i1[t]:sbf = 1" }), 1);
		CHECK( tau::get(sol.stages.win).equals_F() );
	}

	TEST_CASE("a grant needs a request the environment never has to send") {
		auto sol = solved(shape_of("o1[t]:sbf = 1 -> i1[t-1]:sbf = 1",
			{ "o1[t]:sbf = 1" }), 1);
		CHECK( tau::get(sol.stages.win).equals_F() );
	}

	TEST_CASE("two guarantees that alternate") {
		auto s = shape_of("!(o1[t]:sbf = 1 && o2[t]:sbf = 1)",
			{ "o1[t]:sbf = 1", "o2[t]:sbf = 1" });
		auto sol = solved(s, 1);
		// every window the safety allows is winning
		auto safety = fm_at_time_point<node_t>(s.safety, s.io_vars, 1);
		REQUIRE( safety.has_value() );
		CHECK( same_region(sol.stages.win, safety.value()) );
		CHECK( sol.stages.y.size() == 2 );
	}

	TEST_CASE("the cap gives up") {
		struct restore {
			size_t saved = max_fixpoint_steps;
			~restore() { max_fixpoint_steps = saved; }
		} keep;
		max_fixpoint_steps = 1;
		auto s = shape_of("o2[t]:sbf = o1[t-1]:sbf && o3[t]:sbf = o2[t-1]:sbf "
			"&& o4[t]:sbf = o3[t-1]:sbf", { "o4[t]:sbf = 1" });
		std::set<std::pair<std::string, int_t>> initials;
		auto r = solve_gr1<node_t>(s, initials, 3);
		REQUIRE( !r.has_value() );
		std::ostringstream why;
		r.report().print(idni::diagnostics::sinks{
			.error = &why, .warning = &why, .info = {} },
			term::colors(false));
		CHECK( why.str().find("max-fixpoint-steps") != std::string::npos );
	}
}

static gr1_shape<node_t> recognized(const char* spec) {
	auto r = recognize_gr1<node_t>(spec_or_fail(spec));
	REQUIRE( r.has_value() );
	REQUIRE( r.value().has_value() );
	return *r.value();
}

static bool refused(const char* spec) {
	auto r = recognize_gr1<node_t>(spec_or_fail(spec));
	REQUIRE( r.has_value() );
	return !r.value().has_value();
}

static bool reads_stream_at(tref f, const std::string& name, int_t step) {
	for (tref v : io_vars_of(f))
		if (get_var_name<node_t>(v) == name && is_io_initial<node_t>(v)
			&& get_io_time_point<node_t>(v) == step) return true;
	return false;
}

static bool reads_stream(tref f, const std::string& name) {
	for (tref v : io_vars_of(f))
		if (get_var_name<node_t>(v) == name) return true;
	return false;
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_SUITE("gr1 recognize_gr1") {

	TEST_CASE("G F of an output") {
		auto s = recognized("G (F (o1[t]:bv[1] = 1)).");
		CHECK( s.guarantees.size() == 1 );
		CHECK( s.monitors.empty() );
		REQUIRE( s.clauses.size() == 1 );
		CHECK( tau::get(s.clauses[0].body).equals_T() );
	}

	TEST_CASE("F becomes a seen monitor pinned at step 0") {
		auto s = recognized("(G (o2[t]:bv[1] = 1)) && (F (o1[t]:bv[1] = 1)).");
		REQUIRE( s.monitors.size() == 1 );
		CHECK( get_var_name<node_t>(s.monitors[0]) == "_gf0" );
		REQUIRE( s.guarantees.size() == 1 );
		CHECK( reads_stream(s.guarantees[0], "_gf0") );
		CHECK( reads_stream_at(s.initial, "_gf0", 0) );
		REQUIRE( s.clauses.size() == 2 );
		CHECK( s.clauses[1].start == 1 );
	}

	TEST_CASE("a response becomes a pending monitor") {
		auto s = recognized("G (i1[t]:bv[1] = 1 -> F (o1[t]:bv[1] = 1)).");
		REQUIRE( s.monitors.size() == 1 );
		CHECK( get_var_name<node_t>(s.monitors[0]) == "_gp0" );
		REQUIRE( s.guarantees.size() == 1 );
		CHECK( reads_stream(s.guarantees[0], "_gp0") );
	}

	TEST_CASE("the user's always part keeps its own start") {
		auto s = recognized("(G (o1[t]:bv[1] = i1[t]:bv[1])) "
			"&& (F (o2[t]:bv[1] = 1)).");
		REQUIRE( s.clauses.size() == 2 );
		CHECK( s.clauses[0].start == 0 );
		CHECK( s.clauses[1].start == 1 );
	}

	TEST_CASE("refused shapes") {
		CHECK( refused("F (G (o1[t]:bv[1] = 1))." ) );
		CHECK( refused("(o1[t]:bv[1] = 1) U (i1[t]:bv[1] = 1).") );
		CHECK( refused("(G (F (i1[t]:bv[1] = 1))) -> (G (F (o1[t]:bv[1] = 1)))."));
	}
}

TEST_SUITE("gr1 run_regions") {

	// The always part reads no past, so it holds at step 0, where the
	// environment can set i1[0] = 1 against o1[0] = 0. A monitor clause
	// (start 1) must not move that start.
	TEST_CASE("decide_gr1: the always part holds from its own start") {
		struct restore { ~restore() { gr1_route_param = "off"; } } keep;
		gr1_route_param = "native";
		tref fm = spec_or_fail("(G (o1[t]:bv[1] = i1[t]:bv[1] && o1[0]:bv[1] = 0)) "
			"&& (G (F (o2[t]:bv[1] = 1))).");
		auto v = decide_gr1<node_t>(fm, 0, false);
		REQUIRE( v.has_value() );
		REQUIRE( v.value().has_value() );
		CHECK( !*v.value() );
	}

	TEST_CASE("decide_gr1: off and unrecognized shapes give nullopt") {
		tref fm = spec_or_fail("G (F (o1[t]:bv[1] = 1)).");
		auto off = decide_gr1<node_t>(fm, 0, false);
		REQUIRE( off.has_value() );
		CHECK( !off.value().has_value() );
		struct restore { ~restore() { gr1_route_param = "off"; } } keep;
		gr1_route_param = "native";
		auto u = decide_gr1<node_t>(spec_or_fail("F (G (o1[t]:bv[1] = 1))."), 0, false);
		REQUIRE( u.has_value() );
		CHECK( !u.value().has_value() );
	}
}
#endif // TAU_PACK_HAS_BA_BV
