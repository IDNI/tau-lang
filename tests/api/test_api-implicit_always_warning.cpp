// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A time t outside every temporal operator is too open: the C++ run of a
// formula refuses it as the REPL's run does, and reads no implicit always
// into it. An update given to the api is a specification too, and one that
// reads a stream at the current step outside every temporal operator is
// refused the same way. These are the paths the REPL does not take: the C++
// run of a formula and an update given to the api.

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

// The C++ run of @p fm for one step, writing o1 to a vector.
result<interpreter<node_t>> run_one_step(tref fm) {
	io_context<node_t> ctx;
	ctx.add_output("o1", tau_type_id<node_t>(),
		std::make_shared<vector_output_stream>());
	return run<node_t>(fm, ctx, 1);
}

// The C++ run of @p spec, parsed as a specification, for one step.
result<interpreter<node_t>> run_one_step(const char* spec) {
	return run_one_step(spec_or_fail(spec));
}

} // namespace

TEST_SUITE("Tau API - implicit always warning") {

	TEST_CASE("the C++ run checks registered bodies before the first step") {
		// Substituting 0 would hide the free y in both bodies.
		struct { const char* text; const char* closed; const char* open; } cases[] = {
			{ "f(0) = 0", "f(x) := x", "f(x) := x & y" },
			{ "always (o1[t] = 0 && p(0))", "p(x) := x = 0", "p(x) := x & y = 0" }
		};
		for (const auto& [text, closed, open] : cases) {
			CAPTURE( text );
			tau_api::reset_definitions();
			REQUIRE( tau_api::get_definition(closed).has_value() );
			auto fm = tau_api::get_formula(text);
			REQUIRE( fm.has_value() );
			CHECK( run_one_step(fm.value()).has_value() );

			REQUIRE( tau_api::get_definition(open).has_value() );
			auto again = tau_api::get_formula(text);
			REQUIRE( again.has_value() );
			io_context<node_t> ctx;
			auto out = std::make_shared<vector_output_stream>();
			ctx.add_output("o1", tau_type_id<node_t>(), out);
			auto r = run<node_t>(again.value(), ctx, 1);
			CHECK_FALSE( r.has_value() );
			CHECK( says(r.report(), "y is a free variable") );
			CHECK( out->get_values().empty() );
		}
		tau_api::reset_definitions();
	}

	TEST_CASE("the C++ run of a time t outside a temporal operator is refused") {
		auto r = run_one_step("o1[t] = 0.");
		CHECK( !r.has_value() );
		CHECK( says(r.report(), "Specification is too open") );
	}

	// get_formula gives the formula back as written, and run refuses it.
	TEST_CASE("the C++ run refuses a bare conjunct beside an always") {
		auto fm = tau_api::get_formula("always o3[t] = 0 && o4[t] = 0");
		REQUIRE( fm.has_value() );
		auto r = run_one_step(fm.value());
		CHECK( !r.has_value() );
		CHECK( says(r.report(), "Specification is too open") );
	}

	// Parsed as a specification, the bare conjunct gets no always written
	// around it either: the parse refuses it as unscoped, or the run as too
	// open; never is it run as an always.
	TEST_CASE("a specification with a bare conjunct beside an always is "
		"refused")
	{
		auto spec = tau_api::get_spec("always o3[t] = 0 && o4[t] = 0.");
		if (spec.has_value()) {
			auto r = run_one_step(spec.value());
			CHECK( !r.has_value() );
			CHECK( says(r.report(), "Specification is too open") );
		}
	}

	// No implicit always: a past formula is read at step 0 only, and the run
	// warns about it before it plays it, suggesting always.
	TEST_CASE("the C++ run of a past formula warns that it reads step 0") {
		auto r = run_one_step("(o1[t] = 0) S (o1[t] = 0).");
		CHECK( warns(r.report()) );
		CHECK( says(r.report(), "at step 0 only") );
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
			"always (o1[t] = 0 && o__ltl_s1[t] = 0)."), ctx, 1);
		CHECK( !r.has_value() );
		CHECK( says(r.report(), "reserved internal prefix") );
	}

	TEST_CASE("the C++ run of an always formula does not warn") {
		auto r = run_one_step("always o1[t] = 0.");
		REQUIRE( r.has_value() );
		CHECK( !warns(r.report()) );
	}

	TEST_CASE("an update with a time t outside a temporal operator is "
		"refused")
	{
		auto i = tau_api::get_interpreter("always o1[t] = 0.");
		REQUIRE( i.has_value() );
		const size_t revision = tau_api::spec_revision(i.value());
		const std::string spec = tau_api::current_spec(i.value());
		auto u = tau_api::update(i.value(), "o2[t] = 1");
		CHECK( !u.has_value() );
		CHECK( says(u.report(), "Specification is too open") );
		CHECK( !warns(u.report()) );
		auto e = tau_api::can_extend(i.value(), "o2[t] = 1");
		CHECK( !e.has_value() );
		CHECK( says(e.report(), "Specification is too open") );
		CHECK( tau_api::spec_revision(i.value()) == revision );
		CHECK( tau_api::current_spec(i.value()) == spec );
	}

	TEST_CASE("an always update does not warn") {
		auto i = tau_api::get_interpreter("always o1[t] = 0.");
		REQUIRE( i.has_value() );
		auto u = tau_api::update(i.value(), "always o2[t] = 1");
		REQUIRE( u.has_value() );
		CHECK( !warns(u.report()) );
	}
}
