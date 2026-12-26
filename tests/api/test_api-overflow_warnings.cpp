// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The overflow warnings of a realizability check (README, "Overflow
// warnings") through the api: the string `realizable` and `unrealizable` add
// them to their report, and `add_overflow_warnings` adds them to the report
// of a check made otherwise.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <string>

using tau_api = api<node_t>;

#ifdef TAU_PACK_HAS_BA_BV
namespace {

constexpr const char* divisor_warning = "overflow: the divisor is 0";

bool warns(const report& rep) {
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find(divisor_warning) != std::string::npos)
			return true;
	return false;
}

bool says_undecided(const report& rep) {
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find("could not be decided")
			!= std::string::npos) return true;
	return false;
}

// The warning of a question that passed bv-solve-timeout names the limit,
// as the error of a command that passes it does.
bool names_the_limit(const report& rep) {
	const std::string named = "could not be decided: "
		"bitvector time limit reached (bv-solve-timeout, 1 s)";
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find(named) != std::string::npos) return true;
	return false;
}

} // namespace

TEST_SUITE("Tau API - overflow warnings") {

	TEST_CASE("a division the inputs can make by 0 warns") {
		const std::string spec
			= "always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]";
		auto r = tau_api::realizable(spec);
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK( warns(r.report()) );
		auto u = tau_api::unrealizable(spec);
		REQUIRE( u.has_value() );
		CHECK_FALSE( u.value() );
		CHECK( warns(u.report()) );
	}

	// With its '.' the formula is a specification, checked as its main
	// formula.
	TEST_CASE("a specification warns as the formula it holds") {
		const std::string spec
			= "always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8].";
		auto r = tau_api::realizable(spec);
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK( warns(r.report()) );
		auto u = tau_api::unrealizable(spec);
		REQUIRE( u.has_value() );
		CHECK_FALSE( u.value() );
		CHECK( warns(u.report()) );
	}

	TEST_CASE("a guarded division does not warn") {
		auto r = tau_api::realizable("always ((i2[t]:bv[8] != {0}:bv[8] "
			"&& o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]) "
			"|| (i2[t]:bv[8] = {0}:bv[8] && o1[t]:bv[8] = {0}:bv[8]))");
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK_FALSE( warns(r.report()) );
	}

	// The guard stands inside the binder of the divisor.
	TEST_CASE("a divisor a quantifier binds does not warn") {
		auto r = tau_api::realizable("always (ex x x:bv[8] != {0}:bv[8] "
			"&& o1[t]:bv[8] = i1[t]:bv[8] / x)");
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK_FALSE( warns(r.report()) );
	}

	TEST_CASE("the literal 0 as divisor warns, another literal does not") {
		auto zero = tau_api::realizable(
			"always o1[t]:bv[8] = i1[t]:bv[8] / {0}:bv[8]");
		REQUIRE( zero.has_value() );
		CHECK( warns(zero.report()) );
		auto two = tau_api::realizable(
			"always o1[t]:bv[8] = i1[t]:bv[8] / {2}:bv[8]");
		REQUIRE( two.has_value() );
		CHECK_FALSE( warns(two.report()) );
	}

	TEST_CASE("add_overflow_warnings adds them to a check of a tree") {
		auto fm = tau_api::get_formula(
			"always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]");
		REQUIRE( fm.has_value() );
		auto r = tau_api::realizable(fm.value());
		REQUIRE( r.has_value() );
		CHECK_FALSE( warns(r.report()) );
		tau_api::add_overflow_warnings(fm.value(), r);
		CHECK( r.has_value() );
		CHECK( warns(r.report()) );
	}

	// All nine divisions in one atom have the same zero divisor.
	// Every quotient is 15, so their bitwise OR always has a solution.
	TEST_CASE("a shared zero divisor warns for every distinct operation") {
		std::string terms;
		for (int i = 1; i <= 9; ++i) {
			if (i > 1) terms += " | ";
			terms += "({" + std::to_string(i) + "}:bv[4] / o990[t]:bv[4])";
		}
		auto r = tau_api::realizable("always (o990[t]:bv[4] = 0 && "
			"o991[t]:bv[4] = (" + terms + "))");
		REQUIRE(r.has_value());
		CHECK(r.value());
		size_t warnings = 0;
		for (const auto& n : r.report().nodes())
			if (r.report().str(n.key).starts_with(divisor_warning)) ++warnings;
		CHECK(warnings == 9);
		CHECK_FALSE(says_undecided(r.report()));
	}

	TEST_CASE("the option overflow-warnings turns them off") {
		option_text_guard off("overflow-warnings", "off");
		auto r = tau_api::realizable(
			"always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]");
		REQUIRE( r.has_value() );
		CHECK_FALSE( warns(r.report()) );
	}

	// The warnings are optional: a question of theirs that passes
	// bv-solve-timeout drops its own warning and keeps the verdict, which
	// was decided before they were asked. Here the verdict is that of a
	// tautology; the question whether the divisor is 0 asks for the factors of
	// the prime 2^127 - 1 below 2^64, which no solver decides in a second.
	// Stream types last for the process and o1 is
	// a bv[8] of the cases above, so the streams are its own.
	TEST_CASE("a warning question that passes bv-solve-timeout keeps the verdict") {
		const std::string spec = "G (T || (o128a[t]:bv[128] = "
			"o128b[t]:bv[128] / (((o128b[t]:bv[128] * o128c[t]:bv[128]) "
			"^ {170141183460469231731687303715884105727}:bv[128]) "
			"| (o128b[t]:bv[128] >> {64}:bv[128]) "
			"| (o128c[t]:bv[128] >> {64}:bv[128]))))";
		option_text_guard timeout("bv-solve-timeout", "1");
		auto r = tau_api::realizable(spec);
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK( says_undecided(r.report()) );
		CHECK( names_the_limit(r.report()) );
		auto u = tau_api::unrealizable(spec);
		REQUIRE( u.has_value() );
		CHECK_FALSE( u.value() );
		CHECK( says_undecided(u.report()) );
		CHECK( names_the_limit(u.report()) );
	}

	// Control: with the same bound, a question that is decided in time
	// still gives its warning.
	TEST_CASE("a warning question decided within bv-solve-timeout still warns") {
		option_text_guard timeout("bv-solve-timeout", "1");
		auto r = tau_api::realizable(
			"always o1[t]:bv[8] = i1[t]:bv[8] / i2[t]:bv[8]");
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK( warns(r.report()) );
		CHECK_FALSE( says_undecided(r.report()) );
	}
	// add_overflow_warnings reads a spec's main formula with its definitions
	// applied (apply_all_defs): a division inside the spec's own definition
	// warns, as the REPL warns with the definition registered.
	TEST_CASE("a division inside a definition of the spec warns") {
		auto r = tau_api::realizable("quot(a:bv[8], b:bv[8]) := a / b. "
			"always o1[t]:bv[8] = quot(i1[t]:bv[8], i2[t]:bv[8]).");
		REQUIRE( r.has_value() );
		CHECK( r.value() );
		CHECK( warns(r.report()) );
	}
}
#endif // TAU_PACK_HAS_BA_BV
