// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Support-component factoring of the Tau-BA constant/valid tests.
//
// sat over a conjunction whose conjuncts share no free variables factors
// exactly (models over disjoint supports compose); validity distributes over
// conjunction unconditionally. Enabling the factoring must therefore not
// change any answer. The cases below cover: a factorable satisfiable corpus,
// a corpus that is unsat INSIDE one component (the early-exit path), a
// coupled corpus (shared stream => components merge => the identity is not
// even needed), and a unit containing an embedded constant, which must take
// the conservative fallback (exercise of the guard, not just of the fast
// path -- a miss-only test would prove nothing about the gate).

#include "test_integration-satisfiability_helper.h"

using tau_api = api<node_t>;

namespace {

bool api_sat(const std::string& s) {
	auto f = tau_api::get_formula_or_term(s.c_str());
	REQUIRE(f.has_value());
	auto r = tau_api::sat(f.value());
	REQUIRE(r.has_value());
	return r.value();
}

// Three independent rules over disjoint streams: satisfiable.
const char* DISJOINT_SAT =
	"{ (o1[t] = 1 -> o2[t] = 1) && (o3[t] = 1 -> o4[t] = 1)"
	" && (o5[t] = 0) }:tau != 0";
// Unsat inside one component (o1 pinned to both values), others untouched.
const char* COMPONENT_UNSAT =
	"{ (o1[t] = 1) && (o1[t] = 0) && (o3[t] = 1 -> o4[t] = 1) }:tau != 0";
// Coupled: o1 appears in two conjuncts, the components merge.
const char* COUPLED_SAT =
	"{ (o1[t] = 1 -> o2[t] = 1) && (o1[t] = 1 -> o4[t] = 1) }:tau != 0";
// A unit embedding another BA constant: support is invisible, the factoring
// must fall back to the monolithic path.
const char* EMBEDDED_FALLBACK =
	"{ (o1[t]:tau = { o6[t] = 1 }) && (o3[t] = 1 -> o4[t] = 1) }:tau != 0";

// Units grouped by name through a map and a union-find: a later unit joins
// three groups at once (o1/o2, o3/o4 and o5/o6 meet in o2/o4/o6), and the
// merged group is unsat inside (o1 is pinned to both values), so a unit
// that landed in the wrong group changes the answer. o7 stays apart.
const char* MERGE_THREE_UNSAT =
	"{ (always o1[t] = 1) && (always o1[t] = o2[t])"
	" && (always o3[t] = o4[t]) && (always o5[t] = o6[t])"
	" && (always (o2[t] = o4[t] && o4[t] = o6[t]))"
	" && (always o3[t] = 0) && (always o7[t] = 1) }:tau != 0";
// The same merges with no clash: satisfiable.
const char* MERGE_THREE_SAT =
	"{ (always o1[t] = 1) && (always o1[t] = o2[t])"
	" && (always o3[t] = o4[t]) && (always o5[t] = o6[t])"
	" && (always (o2[t] = o4[t] && o4[t] = o6[t]))"
	" && (always o7[t] = 1) }:tau != 0";

} // namespace

TEST_SUITE("tau ba component factoring") {

	TEST_CASE("answers are unchanged with factoring enabled") {
		const bool found = ba_component_factoring;
		bool r1, r2, r3, r4;
		{
			// set through the options: the option's hook empties
			// the tree caches, and the guard puts back the text it
			// found
			option_text_guard off("ba-component-factoring", "false");
			r1 = api_sat(DISJOINT_SAT);
			r2 = api_sat(COMPONENT_UNSAT);
			r3 = api_sat(COUPLED_SAT);
			r4 = api_sat(EMBEDDED_FALLBACK);
		}
		CHECK(r1 == true);
		CHECK(r2 == false);
		{
			option_text_guard on("ba-component-factoring", "true");
			const size_t misses = tau_ba_predicate_misses;
			CHECK(api_sat(DISJOINT_SAT) == r1);
			CHECK(api_sat(COMPONENT_UNSAT) == r2);
			CHECK(api_sat(COUPLED_SAT) == r3);
			CHECK(api_sat(EMBEDDED_FALLBACK) == r4);
			// decided under this setting, not read from the memo of the
			// other one
			CHECK(tau_ba_predicate_misses > misses);
			// Warm component caches: repeat.
			CHECK(api_sat(DISJOINT_SAT) == r1);
		}
		// the setting the case found is back
		CHECK(ba_component_factoring == found);
	}

	// Both groups need a fixpoint search to decide satisfiability, which
	// finds the time budget spent: the decision fails, and is_zero must say
	// so rather than answer that the constant is zero. The direct fixpoint
	// route needs no such search, so it is off.
	TEST_CASE("a group decision that fails is an error, not unsat") {
		using tau_t = tau_ba<TAU_PACK_BASE_BAS>;
		tref fm = spec_or_fail("(always o1[t]:sbf = o1[t-2]:sbf)"
			" && (always o2[t]:sbf = o2[t-2]:sbf).");
		REQUIRE( fm != nullptr );
		for (bool on : { false, true }) {
			CAPTURE( on );
			option_text_guard factoring("ba-component-factoring",
				on ? "true" : "false");
			option_text_guard route("ltl-fixpoint-route", "false");
			time_budget_handled scope;
			note_time_budget_exhausted("test budget");
			auto zero = tau_t(fm).is_zero();
			CHECK( !zero.has_value() );
			// the validity is decided without the fixpoint search
			auto one = tau_t(fm).is_one();
			REQUIRE( one.has_value() );
			CHECK( !one.value() );
		}
	}

	// No run time is asserted: the grouping is cheap next to the group
	// decisions, so its cost cannot be bounded from a test. The grouping of
	// the units reaches the same answers as the monolithic decision,
	// merges included.
	TEST_CASE("grouping by name merges groups in any order") {
		bool u, v;
		{
			option_text_guard off("ba-component-factoring", "false");
			u = api_sat(MERGE_THREE_UNSAT);
			v = api_sat(MERGE_THREE_SAT);
		}
		CHECK(u == false);
		CHECK(v == true);
		option_text_guard on("ba-component-factoring", "true");
		CHECK(api_sat(MERGE_THREE_UNSAT) == u);
		CHECK(api_sat(MERGE_THREE_SAT) == v);
	}
}
