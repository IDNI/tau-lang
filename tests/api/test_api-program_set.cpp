// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The program-set entry points of the api: program_set_compile and
// program_set_realizable, each for an expression and for a term of type tau
// (read with the construction hooks off, which otherwise fold two tau
// constants into one).

#include "test_init.h"
#include "test_tau_helpers.h"

using namespace idni::tau_lang;
using tau_api = api<node_t>;

namespace {

using expr = program_set_expr<node_t>;

expr set_of(const char* spec) { return expr::literal(spec_or_fail(spec)); }

tref term_of(const char* text) {
	use_hooks_guard<node_t> hooks_off(false);
	auto t = tau::get(text, parse_bf());
	REQUIRE( t.has_value() );
	REQUIRE( t.value() );
	return t.value();
}

} // namespace

TEST_SUITE("Tau API - program sets") {

	TEST_CASE("program_set_compile gives the compiled specification") {
		auto c = tau_api::program_set_compile(expr::intersection(
			set_of("always o1[t]:sbf = 1."),
			expr::complement(set_of("always o1[t]:sbf = 0."))));
		REQUIRE( c.has_value() );
		CHECK( c.value().input_free );
		auto t = tau_api::program_set_compile(term_of(
			"{ always o1[t]:sbf = i1[t]:sbf }:tau"));
		REQUIRE( t.has_value() );
		CHECK_FALSE( t.value().input_free );
	}

	TEST_CASE("program_set_compile refuses a term that is no tau expression") {
		auto c = tau_api::program_set_compile(term_of("x & y"));
		CHECK_FALSE( c.has_value() );
		CHECK( c.report().has_error() );
	}

	TEST_CASE("program_set_realizable answers whether a program is in the set") {
		auto some = tau_api::program_set_realizable(
			set_of("always o1[t]:sbf = 1."));
		REQUIRE( some.has_value() );
		CHECK( some.value() );
		auto none = tau_api::program_set_realizable(expr::intersection(
			set_of("always o1[t]:sbf = 1."),
			expr::complement(set_of("always o1[t]:sbf = 1."))));
		REQUIRE( none.has_value() );
		CHECK_FALSE( none.value() );
	}

	// The program of a term with an input is decided by a game, which
	// ltlsynt plays.
	TEST_CASE("program_set_realizable reads a term of type tau"
		* doctest::skip(!ltlsynt_available())) {
		auto copy = tau_api::program_set_realizable(term_of(
			"{ always o1[t]:sbf = i1[t]:sbf }:tau'"));
		REQUIRE( copy.has_value() );
		CHECK( copy.value() );
		auto empty = tau_api::program_set_realizable(term_of(
			"{ always o1[t]:sbf = i1[t]:sbf }:tau"
			" & { always o1[t]:sbf = i1[t]:sbf }:tau'"));
		REQUIRE( empty.has_value() );
		CHECK_FALSE( empty.value() );
	}
}
