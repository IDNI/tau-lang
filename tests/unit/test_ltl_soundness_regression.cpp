// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Realizability of simultaneous comparisons and of reads at successive steps.

#include "test_init.h"
#include "test_tau_helpers.h"

using namespace idni::tau_lang;

// Unwraps is_ltl_aba_realizable. A spec that does not parse and an
// undecided verdict fail the test rather than reading as unrealizable.
static bool realizable(const char* s) { return realizable_or_fail(s); }

TEST_SUITE("LTL soundness regression (three simultaneous comparisons)") {

	TEST_CASE("three qlt atoms in F, each individually feasible" * doctest::skip(!ltlsynt_available())) {
		CHECK(realizable(
			"F ((o1[t]:qlt > {0}:qlt)"
			" && (o1[t]:qlt < {1}:qlt)"
			" && (o1[t]:qlt > {1/2}:qlt))."
		));
	}

	TEST_CASE("three sbf atoms in G, all mutually consistent") {
		CHECK(realizable(
			"G ((o1[t]:sbf = {X & Y}:sbf)"
			" && (o2[t]:sbf = {X | Y}:sbf)"
			" && (o3[t]:sbf = {X & Y & Z}:sbf))."
		));
	}

	TEST_CASE("three bv atoms, independent variables") {
		CHECK(realizable(
			"G ((o1[t]:bv[8] = {#b10110101}:bv[8])"
			" && (o2[t]:bv[8] = {#b11110000}:bv[8])"
			" && (o3[t]:bv[8] = {#b00001111}:bv[8]))."
		));
	}

	// Ensure that formulas that SHOULD be UNREAL remain UNREAL.
	TEST_CASE("triple over single qlt output, UNSAT") {
		CHECK_FALSE(realizable(
			"G ((o1[t]:qlt = {1/4}:qlt)"
			" && (o1[t]:qlt = {1/2}:qlt)"
			" && (o1[t]:qlt = {3/4}:qlt))."
		));
	}

	// Mixed-output-lookback triple: must not be falsely forbidden
	// (pure-output-lookback safety-pipeline anomaly).
	TEST_CASE("triple with output lookback, REAL (not spuriously blocked)" * doctest::skip(!ltlsynt_available())) {
		CHECK(realizable(
			"F ( (o1[t] = 0) && (o1[t-1] = 1) && (o1[t-2] = 0) )."
		));
	}
}


// The verdict of is_ltl_aba_realizable, nullopt when undecided.
static std::optional<bool> verdict(const char* s) {
	auto nso = get_nso_rr<node_t>(tau::get(s).value_or(nullptr));
	REQUIRE(nso.has_value());
	tref fm = nso.value().main->get();
	REQUIRE(fm);
	auto r = is_ltl_aba_realizable<node_t>(fm, 0, false);
	if (!r.has_value()) return std::nullopt;
	return r.value();
}

TEST_SUITE("LTL soundness regression (input after output)") {

	// Choosing o1 = 0 covers i1 = 0 and 3 a step later. The other
	// two disjuncts cover 1 and 2.
	TEST_CASE("an input compared with an earlier output is not unrealizable") {
		CHECK(verdict(
			"F ((i1[t]:bv[2] = o1[t-1]:bv[2])"
			" || (i1[t]:bv[2] = o1[t-1]:bv[2]')"
			" || (i1[t]:bv[2] = {1}:bv[2])"
			" || (i1[t]:bv[2] = {2}:bv[2]))."
		) != std::optional<bool>(false));
	}

	// Without the constants the environment picks an i1 outside both atoms.
	TEST_CASE("the same atoms without the constants stay unrealizable") {
		CHECK(verdict(
			"F ((i1[t]:bv[2] = o1[t-1]:bv[2])"
			" || (i1[t]:bv[2] = o1[t-1]:bv[2]'))."
		) == std::optional<bool>(false));
	}
}


TEST_SUITE("LTL soundness regression (globally false atoms of the skeleton)") {

	// Phase 3 of the consistency constraints reads G(!pj) from the
	// skeleton text. Only a conjunct of the whole skeleton makes pj
	// globally false.
	TEST_CASE("a conjunct of the skeleton is read") {
		CHECK(skeleton_has_conjunct("G(!p1)", "G(!p1)"));
		CHECK(skeleton_has_conjunct("(F(p0) & G(!p1))", "G(!p1)"));
		CHECK(skeleton_has_conjunct("((F(p0) & G(!p1)) & G(p2)) && G(p3)",
			"G(!p1)"));
	}

	// The rigid clause of a constant comparison and a user disjunction or
	// implication hold G(!pj) as one branch only.
	TEST_CASE("a branch of a disjunction or an implication is not read") {
		CHECK_FALSE(skeleton_has_conjunct("G(p1) & (G(p0) | G(!p0))",
			"G(!p0)"));
		CHECK_FALSE(skeleton_has_conjunct("((G(!p0) & F(p1)) | F(p2))",
			"G(!p0)"));
		CHECK_FALSE(skeleton_has_conjunct("(G(!p0) -> F(p1))", "G(!p0)"));
		CHECK_FALSE(skeleton_has_conjunct("F(p1) & G(!p10)", "G(!p1)"));
	}
}
