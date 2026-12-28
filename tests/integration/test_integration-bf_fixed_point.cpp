// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

bool test_bf_rr_fp(const char* rec, const char* sample,
	typename node_t::type nt)
{
	auto nso_rr = get_bf_nso_rr(rec, sample);
	if (!nso_rr.has_value()) return false;

	auto result = bf_normalizer_with_rec_relation<node_t>(nso_rr.value());
	if (!result.has_value()) return false;

	return tau::get(result.value()).child_is(nt);
}

bool test_bf_rr_fp_1(const char* rec, const char* sample) {
	return test_bf_rr_fp(rec, sample, tau::bf_t);
}

bool test_bf_rr_fp_0(const char* rec, const char* sample) {
	return test_bf_rr_fp(rec, sample, tau::bf_f);
}

// Whether the normalization of @p sample under the rules @p rec fails with a
// type error whose message holds @p why, and with no error of another code;
// a sample that does not parse fails the test.
match_result test_bf_rr_fp_fails_with(const char* rec, const char* sample,
	const char* why)
{
	auto nso_rr = get_bf_nso_rr(rec, sample);
	REQUIRE( nso_rr.has_value() );
	auto result = bf_normalizer_with_rec_relation<node_t>(nso_rr.value());
	if (result.has_value()) return { false, "normalized: "
		+ printed_or_null(result.value()) + "\nexpected the error: " + why };
	const std::string text = report_text_of(result);
	return { report_fails_only_with(result.report(), code::type_error)
			&& text.find(why) != std::string::npos,
		"report: " + text + "\nexpected a type error: " + why };
}

TEST_SUITE("Boolean function recurrence relation fixed point calculation") {

	TEST_CASE("loop fallback 1") {
		logging::trace();
		const char* rec=
			"g[n](x):tau := g[n-1](x)'."
			"g[0](x):tau := 1.";
		const char* sample = "g(x):tau fallback 1";
		CHECK( test_bf_rr_fp_1(rec, sample) );
		logging::info();
	}

	TEST_CASE("loop default fallback (0)") {
		const char* rec=
			"g[n](x):tau := g[n-1](x)'."
			"g[0](x):tau := 1.";
		const char* sample = "g(0):tau";
		CHECK( test_bf_rr_fp_0(rec, sample) );
	}

	TEST_CASE("loop fallback last") {
		const char* rec=
			"g[n](x):tau := g[n-1](x)'."
			"g[0](x):tau := 1.";
		const char* sample = "g(x):tau fallback last";
		CHECK( test_bf_rr_fp_0(rec, sample) );
	}

	TEST_CASE("loop fallback first") {
		const char* rec=
			"g[n](x):tau := g[n-1](x)'."
			"g[0](x):tau := 1.";
		const char* sample = "g(x):tau fallback first";
		CHECK( test_bf_rr_fp_1(rec, sample) );
	}

	TEST_CASE("referring itself") {
		const char* rec=
			"f[n](x):tau := f[n-1](x) & x."
			"f[0](x):tau := 1.";
		const char* sample = "f(x):tau";
		CHECK( test_bf_rr_fp(rec, sample, tau::variable) );
	}

	TEST_CASE("multiple") {
		const char* rec="f[0](x):tau := 1."
			"g[0](x):tau := 0."
			"f[n](x):tau := f[n-1](x) | g[n](x)."
			"g[n](x):tau := g[n-1](x)'.";
		const char* sample = "f(x):tau";
		CHECK( test_bf_rr_fp_1(rec, sample) );
	}

	// every round is the round before, so the fixed point is the call f[0](x),
	// which no rule defines
	TEST_CASE("no initial condition") {
		const char* rec =
			"f[n](x):tau := f[n-1](x) & 1.";
		const char* sample = "f(x):tau";
		CHECK( test_bf_rr_fp(rec, sample, tau::bf_ref) );
	}

	TEST_CASE("with initial conditions") {
		const char* rec=
			"f[0](x):tau := 0."
			"f[2](x):tau := 0."
			"f[4](x):tau := 0."
			"f[8](x):tau := 0."
			"f[n](x):tau := 1.";
		const char* sample = "f(x):tau";
		CHECK( test_bf_rr_fp_1(rec, sample) );
	}
}

TEST_SUITE("Boolean function recurrence relation well foundedness") {

	TEST_CASE("detect cycle direct") {
		const char* rec=
			"f[0](x):tau := 1."
			"f[n](x):tau := f[n](x).";
		const char* sample = "f(x):tau";
		CHECK( test_bf_rr_fp_fails_with(rec, sample,
			"the recurrence relation is cyclic") );
	}

	TEST_CASE("no rule") {
		const char* rec=
			"g[0](Y):tau := 1."
			"g[1](Y):tau := 1.";
		const char* sample = "g(Y):tau";
		CHECK( test_bf_rr_fp_fails_with(rec, sample, "the recurrence "
			"relation has no rules other than initial conditions") );
	}

	TEST_CASE("fallback type mismatch") {
		const char* rec =
			"g[n](Y):tau := 1.";
		const char* sample = "g(Y):tau fallback T";
		CHECK( test_bf_rr_fp_fails_with(rec, sample, "the fallback of the "
			"fixed point call does not have the type of the call") );
	}
}
