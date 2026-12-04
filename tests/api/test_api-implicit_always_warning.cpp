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

#include <iostream>
#include <sstream>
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

// What @p f writes to std::cerr, where the warnings of an update go.
template <typename F>
std::string cerr_of(F&& f) {
	std::ostringstream captured;
	auto* old = std::cerr.rdbuf(captured.rdbuf());
	f();
	std::cerr.rdbuf(old);
	return captured.str();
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
		result<bool> u;
		std::string err = cerr_of([&] {
			u = tau_api::update(i.value(), "o2[t] = 1");
		});
		REQUIRE( u.has_value() );
		const size_t first = err.find(warning_text);
		CHECK( first != std::string::npos );
		CHECK( err.find(warning_text, first + 1) == std::string::npos );
	}

	TEST_CASE("an always update does not warn") {
		auto i = tau_api::get_interpreter("always o1[t] = 0.");
		REQUIRE( i.has_value() );
		result<bool> u;
		std::string err = cerr_of([&] {
			u = tau_api::update(i.value(), "always o2[t] = 1");
		});
		REQUIRE( u.has_value() );
		CHECK( err.find(warning_text) == std::string::npos );
		CHECK( !warns(u.report()) );
	}
}
