// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A time t outside every temporal operator is too open: the C++ run of a
// formula refuses it as the REPL's run does, and reads no implicit always
// into it. An update given to the api that reads a stream at the current
// step without a future operator is warned about. These are the paths the
// REPL does not take: the C++ run of a formula and an update given to the
// api.

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef DEBUG // in release it is included with tau.h
#	include "interpreter.h"
#endif

#include <string>

using tau_api = api<node_t>;

namespace {

constexpr const char* warning_text = "no future temporal operator";

bool says(const report& rep, const char* text) {
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find(text) != std::string::npos)
			return true;
	return false;
}

bool warns(const report& rep) { return says(rep, warning_text); }

// The C++ run of @p spec for one step, writing o1 to a vector.
result<interpreter<node_t>> run_one_step(const char* spec) {
	io_context<node_t> ctx;
	ctx.add_output("o1", tau_type_id<node_t>(),
		std::make_shared<vector_output_stream>());
	return run<node_t>(spec_or_fail(spec), ctx, 1);
}

} // namespace

TEST_SUITE("Tau API - implicit always warning") {

	TEST_CASE("the C++ run of a time t outside a temporal operator is refused") {
		auto r = run_one_step("o1[t] = 0.");
		CHECK( !r.has_value() );
		CHECK( says(r.report(), "Specification is too open") );
	}

	TEST_CASE("the C++ run refuses a bare conjunct beside an always") {
		auto r = run_one_step("always o1[t] = 0 && o2[t] = 0.");
		CHECK( !r.has_value() );
		CHECK( says(r.report(), "Specification is too open") );
	}

	TEST_CASE("the C++ run takes an absolute step outside a temporal operator") {
		auto r = run_one_step("o1[0] = 0.");
		CHECK( r.has_value() );
		CHECK( !says(r.report(), "Specification is too open") );
	}

	TEST_CASE("the C++ run refuses a stream named with a reserved prefix") {
		io_context<node_t> ctx;
		ctx.add_output("o1", tau_type_id<node_t>(),
			std::make_shared<vector_output_stream>());
		auto r = run<node_t>(spec_or_fail(
			"always (o1[t] = 0 && w_x[t] = 0)."), ctx, 1);
		CHECK( !r.has_value() );
		CHECK( says(r.report(), "reserved internal prefix") );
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
