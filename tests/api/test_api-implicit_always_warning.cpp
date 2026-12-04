// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A specification is read at step 0 by a coming change, as TLSF and LTL
// read it; until then a conjunct that is read as G (...) today and reads a
// stream at the current step is warned about (README, "implicitly assumed to
// be a `G`"). These are the paths the REPL does not take: the C++ run of a
// formula and an update given to the api.

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "interpreter.h"
#endif

#include <string>

using tau_api = api<node_t>;

namespace {

constexpr const char* warning_text = "no future temporal operator";

bool warns(const report& rep) {
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find(warning_text) != std::string::npos)
			return true;
	return false;
}

// The C++ run of @p spec for one step, writing o1 to a vector.
result<interpreter<node_t>> run_one_step(const char* spec) {
	io_context<node_t> ctx;
	ctx.add_output("o1", tau_type_id<node_t>(),
		std::make_shared<vector_output_stream>());
	return run<node_t>(spec_or_fail(spec), ctx, 1);
}

} // namespace

TEST_SUITE("Tau API - implicit always warning") {

	TEST_CASE("the C++ run of a formula without a future operator warns") {
		auto r = run_one_step("o1[t] = 0.");
		REQUIRE( r.has_value() );
		CHECK( warns(r.report()) );
	}

	TEST_CASE("the C++ run of an always formula does not warn") {
		auto r = run_one_step("always o1[t] = 0.");
		REQUIRE( r.has_value() );
		CHECK( !warns(r.report()) );
	}

	TEST_CASE("an update without a future operator warns once") {
		auto i = tau_api::get_interpreter("always o1[t] = 0.");
		REQUIRE( i.has_value() );
		auto u = tau_api::update(i.value(), "o2[t] = 1");
		REQUIRE( u.has_value() );
		size_t n = 0;
		for (const auto& node : u.report().nodes())
			if (u.report().str(node.key).find(warning_text)
				!= std::string::npos) ++n;
		CHECK( n == 1 );
	}

	TEST_CASE("an always update does not warn") {
		auto i = tau_api::get_interpreter("always o1[t] = 0.");
		REQUIRE( i.has_value() );
		auto u = tau_api::update(i.value(), "always o2[t] = 1");
		REQUIRE( u.has_value() );
		CHECK( !warns(u.report()) );
	}
}
