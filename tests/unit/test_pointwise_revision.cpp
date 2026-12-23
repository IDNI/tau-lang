// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests for the semantic pointwise revision algorithm.
//
// Tests the generalized algorithm from pwr-ltl.tex that handles
// nested-temporal LTL(ABA), not just the safety fragment.
//
// The algorithm's core property: at atomic leaves, it uses the semantic
// per-step formula ((exists o. alpha /\ beta) -> alpha) /\ beta.
//
// Test categories:
//   PWR-S-*   Safety fragment (backward compatibility)
//   PWR-T-*   Temporal operators (Until, Release, etc.)
//   PWR-V-*   Vacuity
//   PWR-I-*   Idempotence
//   PWR-M-*   Multi-clause
//   PWR-E-*   Edge cases
//   PWR-P-*   AGM properties
//   PWR-D-*   DeepSeek nontrivial
//   PWR-AD-*  and_distribute below conjunction roots
//   PWR-TC-*  time constraints of rules, step by step

#include <algorithm>
#include <limits>
#include <vector>

#include "test_init.h"
#include "test_tau_helpers.h"
#include "pointwise_revision.h"
#include "revision_rules.h"

using namespace idni::tau_lang;

// Every case needs the revision's value; a failed revision is a failure of
// the case, so the helper unwraps the result here.
static tref revision_value(tref s, tref u) {
	auto rr = pointwise_revision_temporal<node_t>(s, u, 0);
	REQUIRE(rr.has_value());
	return rr.value();
}

// Check if a formula is realizable (REAL oracle).
static bool is_realizable(tref fm) {
	if (!fm) return false;
	auto r = is_tau_formula_sat<node_t>(fm);
	REQUIRE(r.has_value());
	return r.value();
}

// PW-RT2: entailment oracle under synthesis semantics -- `a` entails `b`
// iff no strategy realizing `a` can violate `b`, i.e. a ∧ ¬b is
// unrealizable (the environment can only pick inputs, so a violation of
// `b` must be forced on every input sequence).
static bool entails(tref a, tref b) {
	if (!a || !b) return false;
	auto r = is_tau_formula_sat<node_t>(
		tau::build_wff_and(a, tau::build_wff_neg(b)));
	REQUIRE(r.has_value());
	return !r.value();
}

// ============================================================================
// PWR-S: Safety fragment (backward compatibility)
// ============================================================================

TEST_SUITE("[PWR-S: Safety fragment]") {

	TEST_CASE("[PWR-S-01] Compatible safety: same value") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-02] Incompatible safety: different values") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		// Update must be satisfiable in result (AGM success)
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-03] Partial: two outputs, one conflicts") {
		// o1 conflicts, but o2 should be preserved
		tref s = spec_main("G ((o1[t] = 0) && (o2[t] = 0)).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-04] T spec: T * G(o1=0) = update") {
		tref s = spec_main("T.");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-05] T update: G(o1=0) * T = spec unchanged") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("T.");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-06] Safety with negation") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (!(o1[t] = 0)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-07] Safety: spec conjunction with update") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-08] Safety: G(T) * G(o1=0) = conjunction") {
		tref s = spec_main("G T.");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-09] Safety with input variable") {
		tref s = spec_main("G (o1[t] = i1[t]).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-S-10] Safety: multiple outputs, no conflict") {
		tref s = spec_main("G ((o1[t] = 0) && (o2[t] = 1)).");
		tref u = spec_main("G ((o1[t] = 0) && (o2[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}

// ============================================================================
// PWR-T: Temporal operators (Until, Release, etc.)
// ============================================================================

TEST_SUITE("[PWR-T: Temporal operators]") {

	TEST_CASE("[PWR-T-01] Until: compatible invariants" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o1[t] = 1).");
		tref u = spec_main("(o1[t] = 0) until (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-02] Until: incompatible invariants" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o2[t] = 0).");
		tref u = spec_main("(o1[t] = 1) until (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-03] Release: same operator" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) release (o2[t] = 0).");
		tref u = spec_main("(o1[t] = 1) release (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-04] F operator: spec and update" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0).");
		tref u = spec_main("F (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-05] G wrapping F: nested temporal" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (F (o1[t] = 0)).");
		tref u = spec_main("G (F (o1[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-06] Until vs Release: operator mismatch" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o2[t] = 0).");
		tref u = spec_main("(o1[t] = 0) release (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-07] Until: different commitments" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o1[t] = 1).");
		tref u = spec_main("(o1[t] = 0) until (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-08] F with conjunction" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F ((o1[t] = 0) && (o2[t] = 0)).");
		tref u = spec_main("F (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-09] Safety and liveness mix: G && F" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 0) && F (o1[t] = 1).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-T-10] W operator" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) weak_until (o1[t] = 1).");
		tref u = spec_main("(o1[t] = 0) weak_until (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}

// ============================================================================
// PWR-V: Vacuity
// ============================================================================

TEST_SUITE("[PWR-V: Vacuity]") {

	TEST_CASE("[PWR-V-01] Unrealizable spec: return update") {
		// Spec requires contradictory values on same output
		tref s = spec_main("G ((o1[t] = 0) && (o1[t] = 1)).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
		CHECK(entails(u, result));
	}

	TEST_CASE("[PWR-V-02] Unrealizable update: return update anyway") {
		// Update is unrealizable (contradictory)
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G ((o1[t] = 0) && (o1[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		// Update o1=0 && o1=1 is contradictory — revision inherits unrealizability
		CHECK_FALSE(is_realizable(result));
	}

	TEST_CASE("[PWR-V-03] Spec is F: always realizable" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (0 = 1).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-V-04] Both unrealizable") {
		tref s = spec_main("G ((o1[t] = 0) && (o1[t] = 1)).");
		tref u = spec_main("G ((o2[t] = 0) && (o2[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		// Both spec and update are contradictory — result is unrealizable
		CHECK_FALSE(is_realizable(result));
	}
}

// ============================================================================
// PWR-I: Idempotence
// ============================================================================

TEST_SUITE("[PWR-I: Idempotence]") {

	TEST_CASE("[PWR-I-01] Safety idempotence: spec = update") {
		const char* formula = "G (o1[t] = 0).";
		tref s = spec_main(formula);
		tref u = spec_main(formula);
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-I-02] Until idempotence" * doctest::skip(!ltlsynt_available())) {
		const char* formula = "(o1[t] = 0) until (o1[t] = 1).";
		tref s = spec_main(formula);
		tref u = spec_main(formula);
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-I-03] Release idempotence" * doctest::skip(!ltlsynt_available())) {
		const char* formula = "(o1[t] = 1) release (o1[t] = 0).";
		tref s = spec_main(formula);
		tref u = spec_main(formula);
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-I-04] Multi-clause idempotence" * doctest::skip(!ltlsynt_available())) {
		const char* formula = "G (o1[t] = 0) && F (o2[t] = 0).";
		tref s = spec_main(formula);
		tref u = spec_main(formula);
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-I-05] T idempotence") {
		const char* formula = "T.";
		tref s = spec_main(formula);
		tref u = spec_main(formula);
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}

// ============================================================================
// PWR-M: Multi-clause
// ============================================================================

TEST_SUITE("[PWR-M: Multi-clause]") {

	TEST_CASE("[PWR-M-01] Multi-clause update: pick best clause") {
		tref s = spec_main("G (o1[t] = 0).");
		// Use explicit parentheses: in Tau, G extends through || so
		// "G A || G B" parses as G(A || G B), not (G A) || (G B).
		tref u = spec_main("(G (o1[t] = 0)) || (G (o1[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-M-02] Multi-clause spec") {
		// Use explicit parentheses: in Tau, G extends through || so
		// "G A || G B" parses as G(A || G B), not (G A) || (G B).
		tref s = spec_main("(G (o1[t] = 0)) || (G (o1[t] = 1)).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-M-03] Safety and liveness clauses" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 0) && F (o2[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-M-04] Two F clauses" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0) && F (o2[t] = 0).");
		tref u = spec_main("F (o1[t] = 1) && F (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}

// ============================================================================
// PWR-E: Edge cases
// ============================================================================

TEST_SUITE("[PWR-E: Edge cases]") {

	TEST_CASE("[PWR-E-01] Both T") {
		tref s = spec_main("T.");
		tref u = spec_main("T.");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-E-02] Deeply nested: G(F(G(o1=0)))" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (F (G (o1[t] = 0))).");
		tref u = spec_main("G (F (G (o1[t] = 1))).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-E-03] Single atom spec" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0).");
		tref u = spec_main("F (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-E-04] Negation in update") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (!(o1[t] = 0)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
	}

	TEST_CASE("[PWR-E-05] Input-only spec" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (i1[t] = 0).");
		tref u = spec_main("F (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-E-06] Until with immediate discharge" * doctest::skip(!ltlsynt_available())) {
		// o1=1 U o1=1 can discharge immediately
		tref s = spec_main("(o1[t] = 1) until (o1[t] = 1).");
		tref u = spec_main("(o1[t] = 0) until (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-E-07] G(F) liveness combination" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (F (o1[t] = 1)).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}

// ============================================================================
// PWR-P: AGM properties
// ============================================================================

TEST_SUITE("[PWR-P: AGM properties]") {

	TEST_CASE("[PWR-P-01] Success: result implies update") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
	}

	TEST_CASE("[PWR-P-02] Consistency: result is realizable when update is" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (F (o1[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		REQUIRE(is_realizable(u));
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-P-03] Vacuity: compatible spec+update preserved") {
		// Both can be satisfied simultaneously
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, s));
		CHECK(entails(result, u));
	}

	TEST_CASE("[PWR-P-04] Idempotence: spec*spec = spec") {
		const char* formula = "G (o1[t] = 0).";
		tref s = spec_main(formula);
		tref u = spec_main(formula);
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, s));
		CHECK(entails(s, result));
	}
}

// ============================================================================
// PWR-D: DeepSeek nontrivial tests
// ============================================================================

TEST_SUITE("[PWR-D: DeepSeek nontrivial]") {

	TEST_CASE("[PWR-D-01] Until with shared commitment, conflicting invariants" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o2[t] = 1).");
		tref u = spec_main("(o1[t] = 1) until (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-02] Release with shared invariant" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) release (o2[t] = 0).");
		tref u = spec_main("(o1[t] = 1) release (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
	}

	TEST_CASE("[PWR-D-03] Cross-clause with F and G" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 0) && F (o2[t] = 1).");
		tref u = spec_main("G (o1[t] = 1) && F (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-04] Until chains" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until ((o1[t] = 1) until (o1[t] = 0)).");
		tref u = spec_main("(o1[t] = 1) until (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-05] Disjunctive update selection") {
		tref s = spec_main("G (o1[t] = 1).");
		// Use explicit parentheses: in Tau, G extends through ||.
		tref u = spec_main("(G (o1[t] = 0)) || (G (o1[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
	}

	TEST_CASE("[PWR-D-06] Two outputs, two temporal operators" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0) && G (o2[t] = 0).");
		tref u = spec_main("F (o1[t] = 1) && G (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-07] Release vs Until mismatch" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) release (o2[t] = 0).");
		tref u = spec_main("(o1[t] = 0) until (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-08] G(o1=0) * F(o1=1): safety vs liveness" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("F (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-09] Input-dependent with temporal" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = i1[t]).");
		tref u = spec_main("F (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-10] Nested G F with conflicting outputs" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (F (o1[t] = 0)).");
		tref u = spec_main("G (F (o1[t] = 1)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
	}

	TEST_CASE("[PWR-D-11] Multiple outputs Until" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until ((o1[t] = 1) && (o2[t] = 0)).");
		tref u = spec_main("(o1[t] = 0) until (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-12] W (weak until) operator" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) weak_until (o1[t] = 1).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-13] Contradictory spec: both values at once") {
		tref s = spec_main("G ((o1[t] = 0) && (o1[t] = 1)).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-14] F and G on different outputs" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0).");
		tref u = spec_main("G (o2[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-15] Revision preserves compatible G clause") {
		tref s = spec_main("G (o1[t] = 0) && G (o2[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	// An update that pins one fixed step frees the invariant at that step
	// alone: o1 stays 1 from step 1 on, and o2 stays 0. The two always
	// clauses are one body, given up whole at the pinned step.
	TEST_CASE("[PWR-D-15b] G clause kept away from the step a literal pins"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 1) && G (o2[t] = 0).");
		tref u = spec_main("o1[0] = 0.");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
		CHECK(entails(result, u));
		tref later = spec_main("G ([t = 1] -> o1[t] = 1).");
		REQUIRE(later != nullptr);
		CHECK(entails(result, later));
		tref other = spec_main("G ([t > 0] -> o2[t] = 0).");
		REQUIRE(other != nullptr);
		CHECK(entails(result, other));
	}

	// The same pins written as an always statement or by a time constraint,
	// and a pin whose value the input decides: the invariant holds at every
	// step where it holds with the update.
	TEST_CASE("[PWR-D-15d] G clause kept away from the steps an always "
		"update names" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 1) && G (o2[t] = 0).");
		REQUIRE(s != nullptr);
		struct { const char* update; const char* kept; } cases[] = {
			{ "G (o1[0] = 0).", "G ([t > 0] -> o1[t] = 1 && o2[t] = 0)." },
			{ "G ([t = 0] -> o1[t] = 0).",
				"G ([t > 0] -> o1[t] = 1 && o2[t] = 0)." },
			{ "G ([t > 1] -> o1[t] = 0).",
				"G ([t < 2] -> o1[t] = 1 && o2[t] = 0)." },
			{ "G ([t = 1] || [t = 3] -> o1[t] = 0).",
				"G ([t != 1] && [t != 3] -> o1[t] = 1 && o2[t] = 0)." },
			{ "G (o1[0] = i1[0]).",
				"G ([t > 0] || i1[0] = 1 -> o1[t] = 1 && o2[t] = 0)." },
		};
		for (const auto& c : cases) {
			CAPTURE(std::string(c.update));
			tref u = spec_main(c.update);
			tref kept = spec_main(c.kept);
			REQUIRE(u != nullptr);
			REQUIRE(kept != nullptr);
			tref result = revision_value(s, u);
			REQUIRE(result != nullptr);
			CAPTURE(tau::get(result).to_str());
			CHECK(is_realizable(result));
			CHECK(entails(result, u));
			CHECK(entails(result, kept));
		}
	}

	// Control: a compatible literal leaves the spec as it is.
	TEST_CASE("[PWR-D-15c] G clause kept whole beside a compatible literal"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 1) && G (o2[t] = 0).");
		tref u = spec_main("o1[0] = 1.");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(entails(result, spec_main("G (o1[t] = 1).")));
		CHECK(entails(result, spec_main("G (o2[t] = 0).")));
	}

	TEST_CASE("[PWR-D-16] U then F interleaving" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o1[t] = 1).");
		tref u = spec_main("F (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-17] Three outputs safety") {
		tref s = spec_main("G ((o1[t] = 0) && (o2[t] = 0) && (o3[t] = 0)).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-18] Nested Until" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until ((o2[t] = 0) until (o1[t] = 1)).");
		tref u = spec_main("(o1[t] = 0) until (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-19] G with disjunction inside") {
		tref s = spec_main("G ((o1[t] = 0) || (o1[t] = 1)).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-D-20] F(o1=0 && o2=1) with conflicting G update" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F ((o1[t] = 0) && (o2[t] = 1)).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}


// PW-N2: revise() had no case for a NON-TEMPORAL formula that is not an
// atom leaf (a Boolean combination of atoms): such a spec side against an
// atom update fell through to the operator-mismatch case and was dropped
// wholesale, so an obligation the update did not touch was forgotten.
TEST_SUITE("[PWR-C: boolean-structured clauses]") {

	// spec: for i1 = 1 emit o1 = 1, for i1 = 0 emit o2 = 1.
	// update: o1 = 0 -- conflicts only at i1 = 1.
	// Pointwise revision must keep the i1 = 0 branch's obligation o2 = 1.
	TEST_CASE("[PWR-C-01] disjunctive spec keeps its untouched obligation") {
		tref s = spec_main("G((i1[t] = 1 && o1[t] = 1) || (i1[t] = 0 && o2[t] = 1)).");
		tref u = spec_main("G(o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref r = revision_value(s, u);
		REQUIRE(r != nullptr);
		CHECK(is_realizable(r));
		// AGM success: the update holds
		CHECK(entails(r, u));
		// the obligation at the cooperating input survives
		tref obligation = spec_main("G(i1[t] = 0 -> o2[t] = 1).");
		REQUIRE(obligation != nullptr);
		CHECK(entails(r, obligation));
	}

	// Two conflicting updates in sequence: the first revision's retained
	// obligation must survive the second revision too (no amnesia).
	TEST_CASE("[PWR-C-02] sequential revisions keep earlier obligations") {
		tref s = spec_main("G((i1[t] = 1 && o1[t] = 1) || (i1[t] = 0 && o2[t] = 1)).");
		tref u1 = spec_main("G(o1[t] = 0).");
		tref u2 = spec_main("G(i1[t] = 1 -> o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u1 != nullptr);
		REQUIRE(u2 != nullptr);
		tref r1 = revision_value(s, u1);
		REQUIRE(r1 != nullptr);
		tref r2 = revision_value(r1, u2);
		REQUIRE(r2 != nullptr);
		CHECK(is_realizable(r2));
		CHECK(entails(r2, u2));
		tref obligation = spec_main("G(i1[t] = 0 -> o2[t] = 1).");
		REQUIRE(obligation != nullptr);
		CHECK(entails(r2, obligation));
		// and the first update is still honoured where u2 allows it
		tref kept = spec_main("G(i1[t] = 0 -> o1[t] = 0).");
		REQUIRE(kept != nullptr);
		CHECK(entails(r2, kept));
	}

	// Case 3 generalised: a non-temporal Boolean spec side against a
	// binary temporal update is lifted like an atom, not dropped.
	TEST_CASE("[PWR-C-03] boolean spec vs until update is revised, not dropped"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G((i1[t] = 1 && o1[t] = 1) || (i1[t] = 0 && o2[t] = 1)).");
		tref u = spec_main("(o1[t] = 0) weak_until (i1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref r = revision_value(s, u);
		REQUIRE(r != nullptr);
		CHECK(is_realizable(r));
		CHECK(entails(r, u));
	}
}

// LS-17: revise() Cases 4/5, S/T past-operator specs, and binary-lhs
// and_distribute shapes had zero coverage.
TEST_SUITE("[PWR-LS17: uncovered cases]") {

	TEST_CASE("[PWR-LS17-01] Case 4: G spec vs R update"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("(o1[t] = 1) release (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-LS17-02] Case 5: F spec vs U update"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0).");
		tref u = spec_main("(o1[t] = 1) until (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-LS17-03] F spec vs sometimes update revises "
			"(LS-3: same eventually operator)" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 0).");
		tref u = spec_main("sometimes (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-LS17-04] S past-operator spec survives revision" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 1) since (o1[t] = 0).");
		tref u = spec_main("G (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[PWR-LS17-05] binary-lhs conjunction distributes: "
			"(a && b) U c" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("((o1[t] = 1) && (o2[t] = 1)) until (o3[t] = 1).");
		tref u = spec_main("G (o4[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}
}

// ============================================================================
// PWR-R6: per-revision satisfiability memo (+ the cross-revision TAU_CACHE
// result cache inside is_tau_formula_sat).
//
// Every is_tau_formula_sat query with U/R/W/S/T content is one ltlsynt
// subprocess (call_ltlsynt has no cache), and one revision repeats identical
// hash-consed (formula, start_time) queries: Step 1's spec ∧ update, Step 2's
// clause ∧ update on a single-clause spec and revise()'s early-exit
// conjunction are the same tref. The memo answers repeats once per revision
// in every build; under TAU_CACHE (Release) the global result cache also
// answers repeats across revisions.
//
// Counted from the library: call_ltlsynt records one info_count per process
// it starts, and the report-returning revision entry hands that report back.
// ============================================================================

#include <cstdio>
#include <cstdlib>

namespace {

// Total of the "ltlsynt_calls" counters a revision's report carries: one
// info_count node per non-memoised is_tau_formula_sat query.
int count_ltlsynt_calls(const report& rep) {
	int n = 0;
	for (const auto& node : rep.nodes())
		if (node.tag == code::info_count
			&& rep.str(node.key) == "ltlsynt_calls")
			n += (int)node.value;
	return n;
}

} // namespace

TEST_SUITE("[PWR-R6: satisfiability memoisation]") {

	TEST_CASE("[PWR-R6-01] one U-revision spawns each distinct query "
			"once; a repeated revision spawns none under "
			"TAU_CACHE" * doctest::skip(!ltlsynt_available())) {
		// s ∧ u is UNSAT at every discharge combination (invariants
		// o1=0 vs o1=1 conflict, commitments force o1 both ways), so
		// the revision runs the full recursion instead of returning
		// at the Step 1 vacuity check.
		// The direct fixpoint route would ask no ltlsynt.
		struct pipeline_scope {
			bool saved = ltl_fixpoint_route_param;
			pipeline_scope() { ltl_fixpoint_route_param = false; }
			~pipeline_scope() { ltl_fixpoint_route_param = saved; }
		} pipeline;
		tref s = spec_main("(o1[t] = 0) until ((o1[t] = 0) && (o2[t] = 1)).");
		tref u = spec_main("(o1[t] = 1) until ((o1[t] = 1) && (o2[t] = 0)).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);

		auto rr1 = pointwise_revision_temporal<node_t>(s, u, 0);
		REQUIRE(rr1.has_value());
		tref r1 = rr1.value();
		const int n1 = count_ltlsynt_calls(rr1.report());

		auto rr2 = pointwise_revision_temporal<node_t>(s, u, 0);
		REQUIRE(rr2.has_value());
		tref r2 = rr2.value();
		const int n2 = count_ltlsynt_calls(rr2.report());

		REQUIRE(r1 != nullptr);
		CHECK(r2 == r1);

		// The revision makes 6 temporal queries of which 2 are
		// hash-consed repeats (Step 2's clause ∧ update and the
		// outer revise() early exit); the memo answers those, so at
		// most 4 queries run, each with one synthesis and at most one
		// data game.
		CHECK(n1 >= 1);
		CHECK(n1 <= 8);
#ifdef TAU_CACHE
		// Cross-revision result cache: the identical revision answers
		// every query from the cache — zero subprocesses.
		CHECK(n2 == 0);
#else
		// No global cache in this build: the repeat costs at most the
		// same, less when call_ltlsynt_game's string-keyed cache, which
		// TAU_CACHE does not govern, answers the data games' queries.
		CHECK(n2 >= 1);
		CHECK(n2 <= n1);
#endif // TAU_CACHE
	}
}

// The always part of the update clause the revision is for starts at the
// clause's deepest lookback, and a revision that holds a nested temporal
// operator asks its checks from there, as the factored path does: on the
// safety route (an always clause with the update, no until in it) and in the
// game alike. The spec and the update below read no lookback themselves, so
// only the warm-up the revision is given moves the start of the always
// clause; an update that reads back starts it later without any warm-up.
TEST_SUITE("[PWR-W: always warm-up of the update clause]") {

	static tref warm_revision(tref s, tref u, const int_t warm_up) {
		auto rr = pointwise_revision_temporal<node_t>(s, u, 0, warm_up);
		REQUIRE(rr.has_value());
		REQUIRE(rr.value() != nullptr);
		return rr.value();
	}

	// Whether @p clause is one of the top-level conjuncts of @p fm. A
	// conjunct with a right sibling in @p fm is another node than the clause
	// built alone, so the conjuncts are compared as subtrees.
	static bool has_top_conjunct(tref fm, tref clause) {
		std::vector<tref> conjs;
		gather_top_conjuncts<node_t>(fm, conjs);
		return std::ranges::any_of(conjs, [clause](tref c) {
			return tau::subtree_equals(c, clause); });
	}

	// The update's fixed read o1[0] lies before the step the always part
	// is played from, so the always clause does not conflict with it and
	// the whole spec is kept. The checks that hold the until clause go to
	// the game: one that started the always clause at step 0 there would
	// refute every conjunction of both clauses with the update, and the
	// fallback would drop the until.
	TEST_CASE("[PWR-W-01] a fixed read below the warm-up keeps the whole "
			"spec" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(always o1[t] = 1) "
			"&& ((o2[t] = 0) until (o2[t] = 1)).");
		tref u = spec_main("o1[0] = 0.");
		tref a = spec_main("always o1[t] = 1.");
		tref c = spec_main("(o2[t] = 0) until (o2[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		REQUIRE(a != nullptr);
		REQUIRE(c != nullptr);
		tref res = warm_revision(s, u, 2);
		CHECK(has_top_conjunct(res, a));
		CHECK(has_top_conjunct(res, c));
	}

	// Control: without a warm-up the same read at step 0 conflicts with
	// the always clause, so no result holds it next to the update.
	TEST_CASE("[PWR-W-02] without a warm-up the same read conflicts and "
			"is revised" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(always o1[t] = 1) "
			"&& ((o2[t] = 0) until (o2[t] = 1)).");
		tref u = spec_main("o1[0] = 0.");
		tref a = spec_main("always o1[t] = 1.");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		REQUIRE(a != nullptr);
		tref res = warm_revision(s, u, 0);
		CHECK(res != build_wff_and<node_t>(s, u));
		CHECK_FALSE(has_top_conjunct(res, a));
		CHECK(is_realizable(res));
	}

	// The game route of is_tau_formula_sat asks the always statements from
	// the warm-up, as the safety route does; without one the fixed read
	// conflicts at step 0.
	TEST_CASE("[PWR-W-03] the game asks the always clause from the warm-up"
			* doctest::skip(!ltlsynt_available())) {
		tref fm = spec_main("(always o1[t] = 1) && o1[0] = 0 "
			"&& ((o2[t] = 0) until (o2[t] = 1)).");
		REQUIRE(fm != nullptr);
		auto warm = is_tau_formula_sat<node_t>(fm, 0, false, 2);
		REQUIRE(warm.has_value());
		CHECK(warm.value());
		auto cold = is_tau_formula_sat<node_t>(fm, 0, false, 0);
		REQUIRE(cold.has_value());
		CHECK_FALSE(cold.value());
	}
}

// Builds the atoms `x0 = 0`, ..., `x<n-1> = 0` and their conjunction nested
// to the left (`left_deep`: `((a && b) && c)`)
// or to the right.  Every conjunct adds one wff_and level.
static tref conjunction_of_atoms(size_t n, bool left_deep, std::vector<tref>& atoms) {
	for (size_t i = 0; i < n; ++i)
		atoms.push_back(tau::build_bf_eq_0(build_bf_variable<node_t>(
			("x" + std::to_string(i)).c_str(), tau_type_id<node_t>())));
	tref fm = left_deep ? atoms.front() : atoms.back();
	for (size_t i = 1; i < n; ++i)
		fm = left_deep ? tau::build_wff_and(fm, atoms[i])
			: tau::build_wff_and(atoms[n - 1 - i], fm);
	return fm;
}

// Whether @p conjs are the trees of @p atoms, one by one in order. A
// conjunct that has a right sibling inside the conjunction is another node
// than the atom built alone (the sibling is part of a node), so each pair is
// compared as a subtree and not as a tref.
static bool same_conjuncts(const std::vector<tref>& conjs,
	const std::vector<tref>& atoms)
{
	return std::ranges::equal(conjs, atoms, [](tref a, tref b) {
		return tau::subtree_equals(a, b); });
}

// revise() and its role helpers called directly: through
// pointwise_revision_temporal a recursion step is reached only when every
// check above it fails, so the cases below pin each step on its own.
TEST_SUITE("[PWR-RC: revise cases and role helpers]") {

	static tref revise_value(tref phi, tref psi, tref psi_f) {
		auto rr = revise<node_t>(phi, psi, psi_f, 0);
		REQUIRE(rr.has_value());
		REQUIRE(rr.value() != nullptr);
		return rr.value();
	}

	TEST_CASE("[PWR-RC-01] roles of every binary operator round-trip") {
		struct { const char* src; temporal_op op; bool inv_is_lhs; } cases[] = {
			{ "(o1[t] = 0) until (o2[t] = 0).",      temporal_op::U, true },
			{ "(o1[t] = 0) weak_until (o2[t] = 0).", temporal_op::W, true },
			{ "(o1[t] = 0) since (o2[t] = 0).",      temporal_op::S, true },
			{ "(o1[t] = 0) release (o2[t] = 0).",    temporal_op::R, false },
			{ "(o1[t] = 0) trigger (o2[t] = 0).",    temporal_op::T, false },
		};
		for (const auto& c : cases) {
			CAPTURE(c.src);
			tref fm = spec_main(c.src);
			REQUIRE(fm != nullptr);
			REQUIRE(get_temporal_op<node_t>(fm) == c.op);
			tref lhs = tau::get(fm)[0].first();
			tref rhs = tau::get(fm)[0].child(1);
			auto [inv, commit] = decompose_roles<node_t>(fm);
			CHECK(inv == (c.inv_is_lhs ? lhs : rhs));
			CHECK(commit == (c.inv_is_lhs ? rhs : lhs));
			CHECK(tau::subtree_equals(
				rebuild_from_roles<node_t>(c.op, inv, commit), fm));
		}
	}

	TEST_CASE("[PWR-RC-02] unary operators have no roles") {
		tref g = spec_main("G (o1[t] = 0).");
		tref a = tau::get(g)[0].first();
		auto [inv, commit] = decompose_roles<node_t>(g);
		CHECK(inv == nullptr);
		CHECK(commit == nullptr);
		CHECK(rebuild_from_roles<node_t>(temporal_op::ALWAYS, a, a)
			== nullptr);
	}

	TEST_CASE("[PWR-RC-03] a conjunctive invariant of R and T distributes") {
		for (const char* src : {
			"(o3[t] = 1) release ((o1[t] = 1) && (o2[t] = 1)).",
			"(o3[t] = 1) trigger ((o1[t] = 1) && (o2[t] = 1))." })
		{
			CAPTURE(src);
			tref fm = spec_main(src);
			REQUIRE(fm != nullptr);
			temporal_op op = get_temporal_op<node_t>(fm);
			std::vector<tref> conjs;
			gather_top_conjuncts<node_t>(and_distribute<node_t>(fm), conjs);
			REQUIRE(conjs.size() == 2);
			for (tref c : conjs) {
				CHECK(get_temporal_op<node_t>(c) == op);
				// The commitment o3 = 1 stays on the left of each copy.
				CHECK(tau::subtree_equals(tau::get(c)[0].first(),
					tau::get(fm)[0].first()));
			}
		}
	}

	TEST_CASE("[PWR-RC-03b] a very long conjunction is flattened without recursion") {
		// 200000 nested wff_and nodes overflow the call stack of a
		// recursive collector.
		constexpr size_t n = 200000;
		for (bool left_deep : { true, false }) {
			CAPTURE(left_deep);
			std::vector<tref> atoms;
			tref fm = conjunction_of_atoms(n, left_deep, atoms);
			std::vector<tref> conjs;
			gather_top_conjuncts<node_t>(fm, conjs);
			// All conjuncts, in left-to-right order.
			REQUIRE(conjs.size() == n);
			CHECK(same_conjuncts(conjs, atoms));
		}
	}

	TEST_CASE("[PWR-RC-03c] a short conjunction keeps its conjuncts in order") {
		std::vector<tref> atoms;
		std::vector<tref> conjs;
		tref fm = conjunction_of_atoms(3, true, atoms);
		gather_top_conjuncts<node_t>(fm, conjs);
		CHECK(same_conjuncts(conjs, atoms));
		// A non-conjunction is its own single conjunct.
		conjs.clear();
		gather_top_conjuncts<node_t>(atoms[0], conjs);
		CHECK(conjs == std::vector<tref>{ atoms[0] });
	}

	TEST_CASE("[PWR-RC-04] G vs G revises under the operator") {
		tref phi = spec_main("G (o1[t] = 0).");
		tref psi = spec_main("G (o1[t] = 1).");
		tref res = revise_value(phi, psi, psi);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::ALWAYS);
		CHECK(is_realizable(res));
		CHECK(entails(res, psi));
	}

	TEST_CASE("[PWR-RC-05] F vs F revises under the operator"
		* doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("F (o1[t] = 0 && o2[t] = 0).");
		tref psi = spec_main("F (o1[t] = 1).");
		tref psi_f = spec_main("(F (o1[t] = 1)) && (G (o2[t] = 1)).");
		tref res = revise_value(phi, psi, psi_f);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::SOMETIMES);
		CHECK(is_realizable(res));
	}

	TEST_CASE("[PWR-RC-06] a step formula is lifted against an until"
		* doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("o1[t] = 0 && o2[t] = 0.");
		tref psi = spec_main("(o1[t] = 1) until (o2[t] = 1).");
		tref res = revise_value(phi, psi, psi);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::U);
		CHECK(is_realizable(res));
	}

	TEST_CASE("[PWR-RC-07] an until spec meets a step update"
		* doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("(o1[t] = 1) until (o2[t] = 1).");
		tref psi = spec_main("o1[t] = 0 && o2[t] = 0.");
		tref res = revise_value(phi, psi, psi);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::U);
		CHECK(is_realizable(res));
	}

	TEST_CASE("[PWR-RC-08] R and T specs keep their operator against G"
		* doctest::skip(!ltlsynt_available()))
	{
		struct { const char* src; temporal_op op; } cases[] = {
			{ "(o1[t] = 0) release (o2[t] = 0).", temporal_op::R },
			{ "(o1[t] = 0) trigger (o2[t] = 0).", temporal_op::T },
		};
		tref psi = spec_main("G (o2[t] = 1).");
		for (const auto& c : cases) {
			CAPTURE(c.src);
			tref res = revise_value(spec_main(c.src), psi, psi);
			CHECK(get_temporal_op<node_t>(res) == c.op);
			// The kept candidate is realizable together with the update.
			CHECK(is_realizable(build_wff_and<node_t>(res, psi)));
		}
	}

	TEST_CASE("[PWR-RC-09] conflicting W, T and S pairs revise in place"
		* doctest::skip(!ltlsynt_available()))
	{
		struct { const char* phi; const char* psi; temporal_op op; } cases[] = {
			{ "(o1[t] = 0) weak_until (o1[t] = 0 && o2[t] = 1).",
			  "(o1[t] = 1) weak_until (o1[t] = 1 && o2[t] = 0).",
			  temporal_op::W },
			{ "(o1[t] = 0) trigger (o2[t] = 0).",
			  "(o1[t] = 1) trigger (o2[t] = 1).", temporal_op::T },
			{ "(o1[t] = 0) since (o2[t] = 0).",
			  "(o1[t] = 1) since (o2[t] = 1).", temporal_op::S },
		};
		for (const auto& c : cases) {
			CAPTURE(c.phi);
			tref psi = spec_main(c.psi);
			tref res = revise_value(spec_main(c.phi), psi, psi);
			CHECK(get_temporal_op<node_t>(res) == c.op);
			CHECK(is_realizable(res));
		}
	}

	TEST_CASE("[PWR-RC-10] pwr-semantic has no effect"
		* doctest::skip(!ltlsynt_available()))
	{
		struct fallback_guard {
			bool saved = pwr_semantic_fallback;
			~fallback_guard() { pwr_semantic_fallback = saved; }
		} guard;
		tref s = spec_main("(o1[t] = 0) until (o2[t] = 0).");
		tref u = spec_main("(o1[t] = 1) release (o2[t] = 1).");
		pwr_semantic_fallback = false;
		tref off = revision_value(s, u);
		pwr_semantic_fallback = true;
		tref res = revision_value(s, u);
		REQUIRE(off != nullptr);
		REQUIRE(res != nullptr);
		CHECK(tau::subtree_equals(res, off));
		CHECK(is_realizable(res));
		CHECK(entails(res, u));
	}

	// A G spec against a conflicting R update revises the R invariant and
	// keeps the update's commitment.
	TEST_CASE("[PWR-RC-11] a G spec revises the invariant of an R update"
		* doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("G (o2[t] = 0).");
		tref psi = spec_main("(o1[t] = 1) release (o2[t] = 1).");
		REQUIRE(phi != nullptr);
		REQUIRE(psi != nullptr);
		tref res = revise_value(phi, psi, psi);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::R);
		CHECK(is_realizable(res));
		CHECK(entails(res, psi));
	}

	// An R spec against a G update falls back to G of the revised
	// invariant when the full update refuses the R candidate.
	TEST_CASE("[PWR-RC-12] an R spec refused by the full update becomes G"
		* doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("(o1[t] = 0) release (o2[t] = 0).");
		tref psi = spec_main("G (o2[t] = 1).");
		tref psi_f = spec_main("(G (o2[t] = 1)) && (G (o2[t] = 0)).");
		REQUIRE(phi != nullptr);
		REQUIRE(psi != nullptr);
		REQUIRE(psi_f != nullptr);
		tref res = revise_value(phi, psi, psi_f);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::ALWAYS);
		CHECK(entails(res, psi));
	}

	// A sometimes spec against a conflicting U update revises the U
	// commitment and keeps the update's invariant.
	TEST_CASE("[PWR-RC-13] a sometimes spec revises the commitment of a U "
		"update" * doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("F (o2[t] = 0).");
		tref psi = spec_main("(o1[t] = 1) until (o2[t] = 1).");
		tref psi_f = spec_main(
			"((o1[t] = 1) until (o2[t] = 1)) && (G (o2[t] = 1)).");
		REQUIRE(phi != nullptr);
		REQUIRE(psi != nullptr);
		REQUIRE(psi_f != nullptr);
		tref res = revise_value(phi, psi, psi_f);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::U);
		CHECK(is_realizable(build_wff_and<node_t>(res, psi_f)));
	}

	// A U spec against a conflicting sometimes update revises its own
	// commitment and keeps its invariant.
	TEST_CASE("[PWR-RC-14] a U spec keeps its invariant against a "
		"sometimes update" * doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("(o1[t] = 0) until (o2[t] = 1).");
		tref psi = spec_main("sometimes (o2[t] = 0).");
		tref psi_f = spec_main("(sometimes (o2[t] = 0)) && (G (o2[t] = 0)).");
		REQUIRE(phi != nullptr);
		REQUIRE(psi != nullptr);
		REQUIRE(psi_f != nullptr);
		tref res = revise_value(phi, psi, psi_f);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::U);
		CHECK(is_realizable(build_wff_and<node_t>(res, psi_f)));
		CHECK(entails(res, psi));
	}

	// The full update refuses the U candidate (o1 is never 0 and the
	// revised commitment cannot hold at step 0): it stays a sometimes.
	TEST_CASE("[PWR-RC-15] a U spec refused by the full update becomes "
		"sometimes" * doctest::skip(!ltlsynt_available()))
	{
		tref phi = spec_main("(o1[t] = 0) until (o3[t] = 1).");
		tref psi = spec_main("sometimes (o2[t] = 0).");
		tref psi_f = spec_main("(sometimes (o2[t] = 0)) && (G (o1[t] = 1)) "
			"&& (G (o3[t] = 0)) && (o2[0] = 1).");
		REQUIRE(phi != nullptr);
		REQUIRE(psi != nullptr);
		REQUIRE(psi_f != nullptr);
		tref res = revise_value(phi, psi, psi_f);
		CHECK(get_temporal_op<node_t>(res) == temporal_op::SOMETIMES);
	}
}

// ============================================================================
// LS-1 — and_distribute must recurse below a conjunction root
// ============================================================================
//
// `and_distribute` inspects only the ROOT operator, so a top-level `wff_and`
// makes `get_temporal_op` return NONE and the whole formula comes back
// unchanged.  `pointwise_revision_temporal` calls it once on the entire spec
// BEFORE `gather_top_conjuncts`, and the interpreter feeds it exactly the
// shape `G(∧ inners) ∧ (∧ rest)` produced by `unsqueeze_always` whenever any
// non-always clause exists.  Result: whole G-blocks get revised or dropped
// wholesale instead of per conjunct.

TEST_SUITE("[LS-1: and_distribute below conjunction roots]") {

	static size_t clause_count(tref fm) {
		std::vector<tref> conjs;
		gather_top_conjuncts<node_t>(fm, conjs);
		return conjs.size();
	}

	// NOTE on the parentheses: `G X && Y` parses as `G (X && Y)` — the
	// temporal quantifier scopes over the rest of the conjunction.  Without
	// the explicit parens around each clause the root is an `always`, which
	// and_distribute already handles, and the case tests nothing.
	TEST_CASE("[PWR-AD-01] (G(a && b)) && (F c) splits the G block") {
		tref fm = spec_main("(G (o1[t] = 0 && o2[t] = 0)) && (F (o3[t] = 1)).");
		REQUIRE(fm != nullptr);
		REQUIRE(clause_count(fm) == 2);       // G-block + F, undistributed
		tref d = and_distribute<node_t>(fm);
		REQUIRE(d != nullptr);
		CHECK(clause_count(d) == 3);          // G(a), G(b), F(c)
	}

	TEST_CASE("[PWR-AD-02] a pure G root still distributes (regression)") {
		tref fm = spec_main("G (o1[t] = 0 && o2[t] = 0).");
		REQUIRE(fm != nullptr);
		tref d = and_distribute<node_t>(fm);
		REQUIRE(d != nullptr);
		CHECK(clause_count(d) == 2);
	}

	TEST_CASE("[PWR-AD-03] nested conjunction roots distribute too") {
		tref fm = spec_main("((G (o1[t] = 0 && o2[t] = 0)) && (G (o3[t] = 0))) "
		               "&& (F (o4[t] = 1)).");
		REQUIRE(fm != nullptr);
		REQUIRE(clause_count(fm) == 3);
		tref d = and_distribute<node_t>(fm);
		REQUIRE(d != nullptr);
		CHECK(clause_count(d) == 4);
	}

	TEST_CASE("[PWR-AD-04] a formula with nothing to distribute is unchanged") {
		tref fm = spec_main("(G (o1[t] = 0)) && (F (o2[t] = 1)).");
		REQUIRE(fm != nullptr);
		CHECK(and_distribute<node_t>(fm) == fm);
	}

}

// ============================================================================
// What an update costs: the steps at which rules give way (revision_rules.h)
// ============================================================================

TEST_SUITE("[rules that give way to an update]") {

	using names = std::set<std::string>;

	static tref body(const char* spec) {
		tref fm = spec_main(spec);
		REQUIRE( fm != nullptr );
		REQUIRE( tau::get(fm).child_is(tau::wff_always) );
		return tau::trim2(fm);
	}

	static rules_given_way cost(const trefs& bodies, const char* update,
		int_t start = 3)
	{
		auto g = rules_given_way_to<node_t>(bodies, body(update), start);
		REQUIRE( g.has_value() );
		return g.value();
	}

	static bool same(tref a, const char* b) {
		tref fm = body(b);
		auto ab = is_nso_impl<node_t>(a, fm), ba = is_nso_impl<node_t>(fm, a);
		REQUIRE( ab.has_value() );
		REQUIRE( ba.has_value() );
		return ab.value() && ba.value();
	}

	TEST_CASE("an output the update does not name goes with its part") {
		const trefs running{ body("always (o1[t]:sbf = i2[t]:sbf && "
			"([t > 0] -> o2[t]:sbf = (o2[t-1]:sbf | o1[t]:sbf))).") };
		auto g = cost(running, "always (i3[t]:sbf = 1 -> o1[t]:sbf = 0).");
		CHECK( g.rules == names{ "o1", "o2" } );
		CHECK( g.free == names{ "o2" } );
		REQUIRE( g.where != nullptr );
		CHECK( same(g.where, "always (i3[t]:sbf = 1 && i2[t]:sbf != 0).") );
	}

	TEST_CASE("nothing gives way to an update that holds with the rules") {
		const trefs running{ body("always o1[t]:sbf = 0.") };
		CHECK( cost(running, "always (i3[t]:sbf = 1 -> o1[t]:sbf != 1).")
			.rules.empty() );
	}

	TEST_CASE("the step a rule was settled at is no condition") {
		const trefs running{ body("always (o1[0]:sbf = 1 && "
			"([t > 0] -> o1[t]:sbf = o1[t-1]:sbf)).") };
		auto g = cost(running, "always o1[t]:sbf = 0.");
		CHECK( g.free.empty() );
		REQUIRE( g.where != nullptr );
		CHECK( same(g.where, "always o1[t-1]:sbf != 0.") );
	}

	// The part plays its first alternative that solves: the second gives way
	// only where the first has no solution.
	TEST_CASE("the alternative a step would play gives way") {
		const trefs running{ body("always (i2[t]:sbf = 0 && o1[t]:sbf = 0)."),
			body("always o1[t]:sbf = 1.") };
		auto g = cost(running, "always o1[t]:sbf = 0.");
		REQUIRE( g.where != nullptr );
		CHECK( same(g.where, "always i2[t]:sbf != 0.") );
	}

	TEST_CASE("the text") {
		CHECK( without_types("i2[t]:bv[3] = { 3 }:bv[3] && [t > 4] && "
			"o3[t-1]:sbf' = 0") == "i2[t] = { 3 } && [t > 4] && o3[t-1] = 1" );
		CHECK( without_types("a : b") == "a : b" );
		CHECK( list_of_names({ "o3", "o1", "o2" }) == "o1, o2 and o3" );
		CHECK( list_of_names({ "o3", "u", "o1" }) == "u, o1 and o3" );
		CHECK( given_way_text({ nullptr, { "o1", "u" }, { "u" } }, "", true)
			== "The new rule takes the place of the old rules of u and "
				"o1: u is left without a rule. The run takes no update "
				"any more." );
		CHECK( given_way_text({}, "", false).empty() );
		CHECK( given_way_text({ nullptr, { "o1" }, {} }, "i2[t] = 1", false)
			== "Where i2[t] = 1, the old rule of o1 gives way to the "
				"new one." );
		CHECK( given_way_text({ nullptr, { "o1", "o2" }, { "o2" } }, "", true)
			== "The new rule takes the place of the old rules of o1 and "
				"o2: o2 is left without a rule." );
	}
}

// ============================================================================
// Revision rule by rule (revise_rule_by_rule)
// ============================================================================

TEST_SUITE("[revision rule by rule]") {

	static tref body(const char* spec) {
		tref fm = spec_main(spec);
		REQUIRE( fm != nullptr );
		REQUIRE( tau::get(fm).child_is(tau::wff_always) );
		return tau::trim2(fm);
	}

	static bool same(tref a, const char* b) {
		tref fm = body(b);
		auto ab = is_nso_impl<node_t>(a, fm), ba = is_nso_impl<node_t>(fm, a);
		REQUIRE( ab.has_value() );
		REQUIRE( ba.has_value() );
		return ab.value() && ba.value();
	}

	static rule_revision revised(const char* running, const char* update) {
		// the rules as written are the running body here
		auto r = revise_rule_by_rule<node_t>(body(running), body(update), 3,
			body(running));
		REQUIRE( r.has_value() );
		return std::move(r.value());
	}

	// The outputs of @p spec, in the order of their rules for @p update.
	static std::string order(const char* spec,
		const std::set<std::string>& named = {},
		const char* update = nullptr)
	{
		auto rules = rules_of_outputs<node_t>(body(spec),
			update ? body(update) : tau::_T(), named);
		REQUIRE( rules.has_value() );
		std::string names;
		for (const auto& rule : rules.value())
			names += get_var_name<node_t>(rule.out) + " ";
		return names;
	}

	TEST_CASE("each output comes after those its rule reads") {
		CHECK( order("always (o1[t]:sbf = i1[t]:sbf && "
			"o2[t]:sbf = (o1[t]:sbf | o2[t-1]:sbf)).") == "o1 o2 " );
		CHECK( order("always (o2[t]:sbf = i1[t]:sbf && "
			"o1[t]:sbf = (o2[t]:sbf & i2[t]:sbf)).") == "o2 o1 " );
		// o1 is free: the update speaks of it, so o2 follows it
		CHECK( order("always o1[t]:sbf = o2[t]:sbf.", { "o1" }) == "o1 o2 " );
		CHECK( order("always o1[t]:sbf = o2[t]:sbf.", { "o2" }) == "o2 o1 " );
	}

	// The update defines the one by the other: the one it defines comes after
	// the one it reads, whatever their names are.
	TEST_CASE("an output the update defines comes after those it reads") {
		const char* apart =
			"always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = i2[t]:sbf).";
		const char* first = "always o1[t]:sbf = (i1[t]:sbf | o2[t]:sbf').";
		CHECK( order(apart, { "o1", "o2" }, first) == "o2 o1 " );
		CHECK( order(apart, { "o1", "o2" },
			"always o2[t]:sbf = (i2[t]:sbf | o1[t]:sbf').") == "o1 o2 " );
		auto r = revised(apart, first);
		REQUIRE( r.body != nullptr );
		CHECK( same(r.body, "always (o1[t]:sbf = (i1[t]:sbf | o2[t]:sbf') && "
			"o2[t]:sbf = i2[t]:sbf).") );
		// the rule of o2 reads o1: no order fits the update
		CHECK( revised("always (o1[t]:sbf = i1[t]:sbf && "
			"o2[t]:sbf = (o1[t]:sbf | i2[t]:sbf)).", first).body == nullptr );
	}

	TEST_CASE("what defines no output has no rules") {
		// no o2 above o1 = 1, no o1 below o2 = 0
		CHECK( order("always o1[t]:sbf < o2[t]:sbf.") == "" );
		CHECK( order("always (o1[t]:sbf = 0 && i1[t]:sbf = 0).") == "" );
	}

	TEST_CASE("the rule of the output the update speaks of gives way") {
		auto r = revised("always (o1[t]:sbf = i1[t]:sbf && "
			"o2[t]:sbf = (o1[t]:sbf | o2[t-1]:sbf)).",
			"always (i2[t]:sbf = 1 -> o1[t]:sbf = 0).");
		REQUIRE( r.body != nullptr );
		CHECK( !r.whole_first );
		CHECK( same(r.body, "always ((i2[t]:sbf = 1 -> o1[t]:sbf = 0) && "
			"(i2[t]:sbf = 1 && i1[t]:sbf != 0 || o1[t]:sbf = i1[t]:sbf) && "
			"o2[t]:sbf = (o1[t]:sbf | o2[t-1]:sbf)).") );
		REQUIRE( r.given.size() == 1 );
		CHECK( r.given[0].rules == std::set<std::string>{ "o1" } );
		CHECK( same(r.given[0].where,
			"always (i2[t]:sbf = 1 && i1[t]:sbf != 0).") );
	}

	// The author of the second defined o2 without o1: what the update makes
	// of o1 does not reach it. Both specifications have the same programs.
	TEST_CASE("the way a rule is written decides what follows") {
		const char* update = "always o1[t]:sbf = 1.";
		auto by_name = revised("always (o1[t]:sbf = i1[t]:sbf && "
			"o2[t]:sbf = o1[t]:sbf).", update);
		auto by_value = revised("always (o1[t]:sbf = i1[t]:sbf && "
			"o2[t]:sbf = i1[t]:sbf).", update);
		REQUIRE( by_name.body != nullptr );
		REQUIRE( by_value.body != nullptr );
		CHECK( same(by_name.body,
			"always (o1[t]:sbf = 1 && o2[t]:sbf = 1).") );
		CHECK( same(by_value.body,
			"always (o1[t]:sbf = 1 && o2[t]:sbf = i1[t]:sbf).") );
	}

	// The normal form of a specification can define an output by another one
	// than its author did, or drop that it does.
	TEST_CASE("which output is defined from which is read as written") {
		tref played = body("always (o1[t]:sbf = o2[t]:sbf && "
			"o2[t]:sbf = i1[t]:sbf).");
		tref update = body("always o2[t]:sbf = 1.");
		auto r = revise_rule_by_rule<node_t>(played, update, 3,
			body("always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = i1[t]:sbf)."));
		REQUIRE( r.has_value() );
		REQUIRE( r.value().body != nullptr );
		CHECK( same(r.value().body,
			"always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = 1).") );
		// rules that say something else are not used, nor is a part
		// without any
		auto other = revise_rule_by_rule<node_t>(played, update, 3,
			body("always (o1[t]:sbf = i1[t]:sbf && o2[t]:sbf = 0)."));
		REQUIRE( other.has_value() );
		CHECK( other.value().body == nullptr );
		auto unknown = revise_rule_by_rule<node_t>(played, update, 3,
			nullptr);
		REQUIRE( unknown.has_value() );
		CHECK( unknown.value().body == nullptr );
	}

	TEST_CASE("nothing gives way where all can hold") {
		auto r = revised("always (o1[t]:sbf != 0 && o2[t]:sbf = o1[t]:sbf).",
			"always o3[t]:sbf = o2[t]:sbf.");
		REQUIRE( r.body != nullptr );
		CHECK( r.given.empty() );
		CHECK( same(r.body, "always (o1[t]:sbf != 0 && "
			"o2[t]:sbf = o1[t]:sbf && o3[t]:sbf = o2[t]:sbf).") );
	}

	// o1 has several values, and one of them leaves no conflict.
	TEST_CASE("a free choice before the conflict is tried with the whole") {
		auto r = revised("always (o1[t]:sbf != 0 && o2[t]:sbf = o1[t]:sbf).",
			"always o2[t]:sbf = 1.");
		REQUIRE( r.body != nullptr );
		CHECK( r.whole_first );
	}

	TEST_CASE("what is revised as a whole") {
		// an update that binds an output through a later one
		CHECK( revised("always (o1[t]:sbf = i1[t]:sbf && "
			"o2[t]:sbf = o1[t]:sbf).", "always o1[t]:sbf & o2[t]:sbf = 1.")
				.body == nullptr );
		CHECK( revised("always o1[t]:sbf < o2[t]:sbf.",
			"always o1[t]:sbf = 0.").body == nullptr );
	}

	// what the update says of step 7 is asked at step 7
	TEST_CASE("a fixed step to come has its own rules") {
		auto r = revised("always o1[t]:sbf = i1[t]:sbf.",
			"always (o1[7]:sbf = 1 && o1[t]:sbf != 0).");
		REQUIRE( r.body != nullptr );
		CHECK( same(body_in_stretch<node_t>(r.body, 7, 3),
			"always o1[t]:sbf = 1.") );
		for (int_t at : { 3, 6, 8 }) {
			CAPTURE(at);
			CHECK( same(body_in_stretch<node_t>(r.body, at, 3),
				"always (o1[t]:sbf != 0 && "
				"(i1[t]:sbf = 0 || o1[t]:sbf = i1[t]:sbf)).") );
		}
	}

	TEST_CASE("each stretch of a time constraint has its own rules") {
		auto r = revised("always (([t < 5] -> o1[t]:sbf = 0) && "
			"([t >= 5] -> o1[t]:sbf = i1[t]:sbf) && o2[t]:sbf = o1[t]:sbf).",
			"always o1[t]:sbf = 1.");
		REQUIRE( r.body != nullptr );
		for (int_t at : { 3, 4, 5, 6 }) {
			CAPTURE(at);
			CHECK( same(body_in_stretch<node_t>(r.body, at, 3),
				"always (o1[t]:sbf = 1 && o2[t]:sbf = 1).") );
		}
	}
}

// ============================================================================
// PWR-TC: the stretches of steps over which time constraints keep their values
// ============================================================================

TEST_SUITE("[PWR-TC: Time constraints]") {

	static constexpr int_t no_end = std::numeric_limits<int_t>::max();

	static bool says_nothing(const pwr_stretch& s) {
		return tau::get(s.rules->get()).equals_T();
	}

	TEST_CASE("[PWR-TC-01] a rule without one says the same at every step") {
		tref fm = spec_main("o1[t] = 0.");
		REQUIRE(fm != nullptr);
		auto s = pwr_stretches<node_t>(fm, 3);
		REQUIRE(s.size() == 1);
		CHECK(s[0].rules->get() == fm);
		CHECK(s[0].from == 3);
		CHECK(s[0].to == no_end);
	}

	TEST_CASE("[PWR-TC-02] one that ends") {
		tref fm = spec_main("[t < 6] -> o1[t] = 0.");
		REQUIRE(fm != nullptr);
		auto s = pwr_stretches<node_t>(fm, 2);
		REQUIRE(s.size() == 2);
		CHECK(!says_nothing(s[0]));
		CHECK(s[0].from == 2);
		CHECK(s[0].to == 5);
		CHECK(says_nothing(s[1]));
		CHECK(s[1].from == 6);
		CHECK(s[1].to == no_end);
	}

	TEST_CASE("[PWR-TC-03] one that is over before the first step that matters") {
		tref fm = spec_main("[t < 6] -> o1[t] = 0.");
		REQUIRE(fm != nullptr);
		auto s = pwr_stretches<node_t>(fm, 6);
		REQUIRE(s.size() == 1);
		CHECK(says_nothing(s[0]));
	}

	TEST_CASE("[PWR-TC-04] one for a single step, written with the number first") {
		tref fm = spec_main("[4 = t] -> o1[t] = 0.");
		REQUIRE(fm != nullptr);
		auto s = pwr_stretches<node_t>(fm, 1);
		REQUIRE(s.size() == 3);
		CHECK(says_nothing(s[0]));
		CHECK(s[1].from == 4);
		CHECK(s[1].to == 4);
		CHECK(!says_nothing(s[1]));
		CHECK(says_nothing(s[2]));
	}

}
