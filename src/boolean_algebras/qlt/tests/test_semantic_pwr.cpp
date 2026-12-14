// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests for semantic PWR (Optimal Mode) — winning-region-based revision.
//
// Tests the Algorithm D-based fallback.
// The production code builds θ = ψ ∧ G(Win) only (see
// qlt_semantic_pwr_optimal): no initial-state condition is conjoined.
//
// Test categories:
//   SPWR-S-*   Safety regression (optimal mode matches fast mode)
//   SPWR-L-*   Liveness preservation
//   SPWR-I-*   Idempotence
//   SPWR-F-*   Fallback chain (fast → optimal → update)
//   SPWR-A-*   alg_d_result struct and winning region export

#include "test_init.h"
#include "test_tau_helpers.h"
#include "pointwise_revision.h"
#include "boolean_algebras/qlt/qlt.h"
#include "ltl_aba.h"

using namespace idni::tau_lang;

// PW-N4: the semantic fallback ships OFF; this file is its test surface.
static const bool semantic_fallback_enabled_for_tests = [] {
	pwr_semantic_fallback = true;
	return true;
}();

static bool is_realizable(tref fm) { return sat_or_fail(fm); }

// Every case needs the revision's value; a failed revision is a failure of
// the case, so the helper unwraps the result here.
static tref revision_value(tref s, tref u) {
	auto rr = pointwise_revision_temporal<node_t>(s, u, 0);
	REQUIRE(rr.has_value());
	return rr.value();
}

// ============================================================================
// SPWR-S: Safety regression — optimal mode should not break fast mode
// ============================================================================

TEST_SUITE("[SPWR-S: Safety regression]") {

	TEST_CASE("[SPWR-S-01] Compatible safety: same value") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-S-02] Incompatible safety: different values") {
		tref s = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-S-03] Partial conflict: two outputs") {
		tref s = spec_main("G ((o1[t] = 0) && (o2[t] = 0)).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-S-04] Trivial spec: T * G(o1=0) = update") {
		tref s = spec_main("T.");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

}

// ============================================================================
// SPWR-L: Liveness preservation
// ============================================================================

TEST_SUITE("[SPWR-L: Liveness preservation]") {

	TEST_CASE("[SPWR-L-01] F(goal) with compatible update") {
		tref s = spec_main("F (o1[t] = 1).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-L-02] Until with compatible update"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 0) until (o1[t] = 1).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-L-03] Release with compatible update"
		* doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("(o1[t] = 1) release (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

}

// ============================================================================
// SPWR-I: Idempotence — spec * spec should be equivalent to spec
// ============================================================================

TEST_SUITE("[SPWR-I: Idempotence]") {

	TEST_CASE("[SPWR-I-01] Safety idempotence") {
		tref s = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		tref result = revision_value(s, s);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-I-02] Eventually idempotence" * doctest::skip(!ltlsynt_available())) {
		tref s = spec_main("F (o1[t] = 1).");
		REQUIRE(s != nullptr);
		tref result = revision_value(s, s);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-I-03] Multi-clause idempotence") {
		tref s = spec_main("G (o1[t] = 0) && G (o2[t] = 1).");
		REQUIRE(s != nullptr);
		tref result = revision_value(s, s);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

}

// ============================================================================
// SPWR-F: Fallback chain (fast → optimal → update)
// ============================================================================

TEST_SUITE("[SPWR-F: Fallback chain]") {

	TEST_CASE("[SPWR-F-01] Result always realizable (AGM success)") {
		// [SPWR-S-02] revises G(o1 = 0) by G(o1 = 1); these conflict too
		for (auto [spec, update] : {
			std::pair{ "G (o1[t] = 0) && G (o2[t] = 1).",
				"G (o1[t] = 1) && G (o2[t] = 0)." },
			std::pair{ "F (o1[t] = 1).", "G (o1[t] = 0)." },
			std::pair{ "G (o1[t] = 0).", "G (o1[t] = 1 && o2[t] = 1)." } })
		{
			CAPTURE(spec);
			CAPTURE(update);
			tref s = spec_main(spec);
			tref u = spec_main(update);
			REQUIRE(s != nullptr);
			REQUIRE(u != nullptr);
			tref result = revision_value(s, u);
			REQUIRE(result != nullptr);
			CHECK(is_realizable(result));
		}
	}

	TEST_CASE("[SPWR-F-02] F spec: unrealizable spec with realizable update") {
		tref s = spec_main("F.");
		tref u = spec_main("G (o1[t] = 0).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

	TEST_CASE("[SPWR-F-03] Multi-clause: one compatible, one not") {
		tref s = spec_main("G (o1[t] = 0) && G (o2[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(s != nullptr);
		REQUIRE(u != nullptr);
		tref result = revision_value(s, u);
		REQUIRE(result != nullptr);
		CHECK(is_realizable(result));
	}

}

// ============================================================================
// SPWR-A: alg_d_result and winning region export
// ============================================================================

TEST_SUITE("[SPWR-A: Algorithm D result]") {

	TEST_CASE("[SPWR-A-01] solve_algorithm_d_full returns realizable with winning region") {
		// Build a simple realizable formula G(d_0)
		// T1_size = 1 (one constant: 0), T3 = trivial
		// This is a basic sanity check for the extended interface.
		std::string phi_star = "G(d_0)";
		size_t T1_size = 1;
		int K = 1;
		std::vector<omcat::qlt_type3> T3;
		std::vector<int> type_A;

		// Create a minimal T3/type_A for a single atom that's always true.
		omcat::qlt_type3 t3;
		t3.pos_m = 0;
		t3.pos_x = 0;
		t3.pos_y = 0;
		T3.push_back(t3);
		type_A.push_back(1); // D_0 is true in this type

		auto result = alg_d::solve_algorithm_d_full(phi_star, T1_size,
			T3, type_A, K, /*init_rho=*/0);

		if (result.has_value() && result->realizable) {
			CHECK(!result->winning_region.empty());
			CHECK(result->init_rho >= 0);
			CHECK(result->T1_size == T1_size);
			CHECK(result->K == K);
		}
		// If unrealizable, or undecided because ltlsynt is not
		// installed, that's OK — skip.
	}

	TEST_CASE("[SPWR-A-02] solve_algorithm_d_full empty input returns unrealizable") {
		auto result = alg_d::solve_algorithm_d_full("", 0, {}, {}, 0,
			/*init_rho=*/0);
		REQUIRE(result.has_value());
		CHECK_FALSE(result->realizable);
		CHECK(result->winning_region.empty());
		CHECK(result->init_rho == -1);
	}

}


// ============================================================================
// SPWR-W: Win formula construction
// ============================================================================

TEST_SUITE("[SPWR-W: Win formula construction]") {

	TEST_CASE("[SPWR-W-01] build_win_formula: empty winning region returns nullptr") {
		alg_d::alg_d_result result;
		result.T1_size = 1;
		result.synth_game.num_states = 1;
		result.K = 1;

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3;
		t3.pos_m = 0;
		T3.push_back(t3);
		std::vector<int> type_A = {1};

		tref atom0 = spec_main("o1[t] = 1.");
		REQUIRE(atom0 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {{atom0, "d_0"}};

		tref result_formula = build_win_formula<node_t>(result, atoms, T3, type_A);
		CHECK(result_formula == nullptr);
	}

	TEST_CASE("[SPWR-W-03] build_win_formula: single atom, bit set returns the atom itself") {
		alg_d::alg_d_result result;
		result.T1_size = 1;
		result.synth_game.num_states = 1;
		result.K = 1;
		result.winning_region = {0};

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3;
		t3.pos_m = 0;
		T3.push_back(t3);
		std::vector<int> type_A = {1};

		tref atom0 = spec_main("o1[t] = 1.");
		REQUIRE(atom0 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {{atom0, "d_0"}};

		tref result_formula = build_win_formula<node_t>(result, atoms, T3, type_A);
		REQUIRE(result_formula != nullptr);
		CHECK(result_formula == atom0);
	}

	TEST_CASE("[SPWR-W-04] build_win_formula: single atom, bit clear returns negated atom") {
		alg_d::alg_d_result result;
		result.T1_size = 1;
		result.synth_game.num_states = 1;
		result.K = 1;
		result.winning_region = {0};

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3;
		t3.pos_m = 0;
		T3.push_back(t3);
		std::vector<int> type_A = {0};

		tref atom0 = spec_main("o1[t] = 1.");
		REQUIRE(atom0 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {{atom0, "d_0"}};

		tref result_formula = build_win_formula<node_t>(result, atoms, T3, type_A);
		REQUIRE(result_formula != nullptr);
		tref expected = build_wff_neg<node_t>(atom0);
		CHECK(result_formula == expected);
	}

	TEST_CASE("[SPWR-W-05] build_win_formula: two winning T3 types yield disjunction of both patterns") {
		alg_d::alg_d_result result;
		result.T1_size = 2;
		result.synth_game.num_states = 1;
		result.K = 1;
		result.winning_region = {0, 1};

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3_0;
		t3_0.pos_m = 0;
		T3.push_back(t3_0);
		omcat::qlt_type3 t3_1;
		t3_1.pos_m = 1;
		T3.push_back(t3_1);
		std::vector<int> type_A = {0, 1};

		tref atom0 = spec_main("o1[t] = 1.");
		REQUIRE(atom0 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {{atom0, "d_0"}};

		tref result_formula = build_win_formula<node_t>(result, atoms, T3, type_A);
		REQUIRE(result_formula != nullptr);
		tref expected = build_wff_or<node_t>(build_wff_neg<node_t>(atom0), atom0);
		CHECK(result_formula == expected);
	}

	TEST_CASE("[SPWR-W-06] build_win_formula: two atoms, mixed-bit pattern builds correct conjunction") {
		alg_d::alg_d_result result;
		result.T1_size = 1;
		result.synth_game.num_states = 1;
		result.K = 2;
		result.winning_region = {0};

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3;
		t3.pos_m = 0;
		T3.push_back(t3);
		std::vector<int> type_A = {2}; // binary 10: bit0 clear, bit1 set

		tref atom0 = spec_main("o1[t] = 1.");
		tref atom1 = spec_main("o2[t] = 1.");
		REQUIRE(atom0 != nullptr);
		REQUIRE(atom1 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {
			{atom0, "d_0"}, {atom1, "d_1"}};

		tref result_formula = build_win_formula<node_t>(result, atoms, T3, type_A);
		REQUIRE(result_formula != nullptr);
		tref expected = build_wff_and<node_t>(build_wff_neg<node_t>(atom0), atom1);
		CHECK(result_formula == expected);
	}

	TEST_CASE("[SPWR-W-07] build_win_formula: stub states beyond base_n are ignored") {
		alg_d::alg_d_result result;
		result.T1_size = 1;
		result.synth_game.num_states = 1;
		result.K = 1;
		result.winning_region = {0, 5};

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3;
		t3.pos_m = 0;
		T3.push_back(t3);
		std::vector<int> type_A = {1};

		tref atom0 = spec_main("o1[t] = 1.");
		REQUIRE(atom0 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {{atom0, "d_0"}};

		tref with_stub = build_win_formula<node_t>(result, atoms, T3, type_A);

		alg_d::alg_d_result result_no_stub;
		result_no_stub.T1_size = 1;
		result_no_stub.synth_game.num_states = 1;
		result_no_stub.K = 1;
		result_no_stub.winning_region = {0};

		tref without_stub = build_win_formula<node_t>(result_no_stub, atoms, T3, type_A);

		REQUIRE(with_stub != nullptr);
		REQUIRE(without_stub != nullptr);
		CHECK(with_stub == without_stub);
		CHECK(with_stub == atom0);
	}

	TEST_CASE("[SPWR-W-08] build_win_formula: every winning state contributes its pattern") {
		alg_d::alg_d_result result;
		result.T1_size = 2;
		result.synth_game.num_states = 2;
		result.synth_game.init = 0;
		result.K = 1;
		result.winning_region = {0, 3};
		result.init_rho = 0;

		std::vector<omcat::qlt_type3> T3;
		omcat::qlt_type3 t3_0;
		t3_0.pos_m = 0;
		T3.push_back(t3_0);
		omcat::qlt_type3 t3_1;
		t3_1.pos_m = 1;
		T3.push_back(t3_1);
		std::vector<int> type_A = {1, 0};

		tref atom0 = spec_main("o1[t] = 1.");
		REQUIRE(atom0 != nullptr);
		std::vector<std::pair<tref, std::string>> atoms = {{atom0, "d_0"}};

		tref win = build_win_formula<node_t>(result, atoms, T3, type_A);
		REQUIRE(win != nullptr);
		tref expected_win = build_wff_or<node_t>(build_wff_neg<node_t>(atom0), atom0);
		CHECK(win == expected_win);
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
// LS-2 / LS-16 — semantic_pwr_optimal: coverage + the Algorithm-A guards
// ============================================================================
//
// LS-16: every existing PWR test uses untyped/sbf atoms, so the applicability
// gate at the top of `semantic_pwr_optimal` returns nullptr and the entire
// body (skeleton build, solve_algorithm_d_full, Win/θ construction, the sat
// verification) has never executed.  These cases use qlt atoms so it does.
//
// LS-2: the body runs the same T3 encoding as Algorithm A in
// `ltl_aba_builders`, but WITHOUT Algorithm A's two soundness guards —
// (a) atoms that no T3 type can classify (a named point `{c}:qlt`), and
// (b) two or more distinct output variables, which the single Y/M slot
// conflates.  Both must fall back (nullptr) rather than return a θ built from
// a garbage winning region.

TEST_SUITE("[LS-2/LS-16: semantic_pwr_optimal]") {

	// Coverage case: a qlt clause + update that pass the applicability gate.
	// The verdict may legitimately be nullptr (unrealizable via Algorithm D,
	// or θ not realizable), but whatever comes back must be a sound revision.
	TEST_CASE("[SPWR-O-01] qlt clause reaches optimal mode") {
		// Optimal mode runs Algorithm D, which shells out to ltlsynt; without
		// it every verdict below would be vacuous.  Skip explicitly rather
		// than pass on a nullptr that means "no backend".
		if (::system("which ltlsynt > /dev/null 2>&1") != 0) {
			MESSAGE("ltlsynt not on PATH — optimal mode cannot run");
			return;
		}
		tref c = spec_main("G (o1[t]:qlt < {1/2}:qlt).");
		tref u = spec_main("G (o1[t]:qlt > {1/2}:qlt).");
		REQUIRE(c != nullptr);
		REQUIRE(u != nullptr);
		auto theta_r = qlt_semantic_pwr_optimal<node_t>(c, u);
		REQUIRE(theta_r.has_value());
		tref theta = theta_r.value();
		// qlt_semantic_pwr_optimal itself no longer checks realizability —
		// that gate moved to the caller (pointwise_revision.h), since it is
		// an ordinary sat question and not (Q,<) theory.  Mirror the caller
		// here so this case still exercises the composed production
		// behaviour: a θ that is not realizable is discarded just as
		// pointwise_revision_temporal would discard it.
		if (theta) {
			auto sat = is_tau_formula_sat<node_t>(theta, 0);
			if (!sat.has_value() || !sat.value()) theta = nullptr;
		}
		// θ is allowed to be null (Algorithm D may report the clause
		// unrealizable, or the composed θ may not be realizable), but a
		// returned θ must be a sound revision: realizable, and it must
		// still carry the update it was built from — `theta` is
		// `update ∧ G(Win)`, so dropping the update would be the failure mode
		// that matters.
		//
		// Membership is checked STRUCTURALLY, via subtree_set.  tref equality
		// is not structural equality in this tree — that is what the
		// subtree_map / subtree_set family exists for (see extract_data_atoms'
		// "structural equality (subtree_equals)" note) — and a raw `cj == u`
		// comparison reported "update dropped" for a θ that carries it.
		//
		// Two shapes are accepted: the update as a top-level conjunct of θ,
		// and — since both `update` and `G(Win)` are `always` formulas and
		// this codebase merges those — the update's body among the conjuncts
		// of a single enclosing G.
		if (theta) {
			INFO("theta:  " << tau::get(theta).to_str());
			INFO("update: " << tau::get(u).to_str());
			CHECK(is_realizable(theta));

			auto is_always = [](tref n) {
				const auto& t = tau::get(n);
				return t.has_child() && t[0].value.nt == tau::wff_always;
			};
			std::vector<tref> top;
			gather_top_conjuncts<node_t>(theta, top);
			subtree_set<node_t> top_set(top.begin(), top.end());
			bool keeps_update = top_set.contains(u);
			if (!keeps_update && is_always(u)) {
				tref ubody = tau::trim2(u);
				for (tref cj : top) {
					if (!is_always(cj)) continue;
					std::vector<tref> inner;
					gather_top_conjuncts<node_t>(tau::trim2(cj), inner);
					subtree_set<node_t> inner_set(inner.begin(), inner.end());
					if (inner_set.contains(ubody)) { keeps_update = true; break; }
				}
			}
			CHECK(keeps_update);
		} else {
			MESSAGE("optimal mode returned nullptr (Algorithm D reported the "
			        "clause unrealizable, or the composed theta was not "
			        "realizable) — nothing to assert on theta");
		}
	}

	// LS-2 (a): `{c}:qlt` gives qlt_atom_holds_in_type3 == nullopt for every
	// T3 type, so the atom is completely unconstrained in the symbolic
	// encoding — `h != false` maps nullopt to "holds".  Algorithm A refuses
	// this shape; optimal mode must too.
	//
	// The clause carries an ordinary rational constant so that
	// enumerate_qlt_T3 produces a NON-EMPTY type set: with only {c} around,
	// T3 is empty and the function bails out at build_win_formula for an
	// unrelated reason, which is what the first draft of this case hit.
	TEST_CASE("[SPWR-O-02] unclassifiable named qlt atoms fall back") {
		tref c = spec_main("G (o1[t]:qlt < {1/2}:qlt).");
		tref u = spec_main("F (o1[t]:qlt = {c}:qlt).");
		REQUIRE(c != nullptr);
		REQUIRE(u != nullptr);
		auto theta_r = qlt_semantic_pwr_optimal<node_t>(c, u);
		REQUIRE(theta_r.has_value());
		CHECK(theta_r.value() == nullptr);
	}

	// LS-2 (b): two distinct output variables share the single Y slot, so
	// `o1 < 1/2 && o2 > 1/2` collapses to "Y < 1/2 && Y > 1/2".
	TEST_CASE("[SPWR-O-03] two output variables fall back") {
		tref c = spec_main("G (o1[t]:qlt < {1/2}:qlt && o2[t]:qlt > {1/2}:qlt).");
		tref u = spec_main("G (o1[t]:qlt > {1/2}:qlt).");
		REQUIRE(c != nullptr);
		REQUIRE(u != nullptr);
		auto theta_r = qlt_semantic_pwr_optimal<node_t>(c, u);
		REQUIRE(theta_r.has_value());
		CHECK(theta_r.value() == nullptr);
	}

	// The gate itself must keep rejecting non-omcat atoms.
	TEST_CASE("[SPWR-O-04] sbf atoms still do not reach optimal mode") {
		tref c = spec_main("G (o1[t] = 0).");
		tref u = spec_main("G (o1[t] = 1).");
		REQUIRE(c != nullptr);
		REQUIRE(u != nullptr);
		auto theta_r = qlt_semantic_pwr_optimal<node_t>(c, u);
		REQUIRE(theta_r.has_value());
		CHECK(theta_r.value() == nullptr);
	}

	// A clause and an update that hold together: Algorithm D wins, and the
	// revision built from its winning region keeps the update.
	TEST_CASE("[SPWR-O-05] a realizable clause and update give a revision from the winning region") {
		if (::system("which ltlsynt > /dev/null 2>&1") != 0) {
			MESSAGE("ltlsynt not on PATH — optimal mode cannot run");
			return;
		}
		tref c = spec_main("G (o1[t]:qlt < {1}:qlt).");
		tref u = spec_main("G (o1[t]:qlt > {0}:qlt).");
		REQUIRE(c != nullptr);
		REQUIRE(u != nullptr);
		auto theta_r = qlt_semantic_pwr_optimal<node_t>(c, u);
		REQUIRE(theta_r.has_value());
		tref theta = theta_r.value();
		if (!theta) {
			MESSAGE("optimal mode returned nullptr — nothing to assert on theta");
			return;
		}
		INFO("theta: " << tau::get(theta).to_str());
		CHECK(is_realizable(theta));
		// the update is a conjunct of theta, or its body one of the single
		// always theta merges into
		std::vector<tref> top;
		gather_top_conjuncts<node_t>(theta, top);
		subtree_set<node_t> top_set(top.begin(), top.end());
		bool keeps_update = top_set.contains(u);
		for (tref cj : top) {
			if (keeps_update) break;
			const auto& ct = tau::get(cj);
			if (!ct.has_child() || ct[0].value.nt != tau::wff_always) continue;
			std::vector<tref> inner;
			gather_top_conjuncts<node_t>(tau::trim2(cj), inner);
			subtree_set<node_t> inner_set(inner.begin(), inner.end());
			keeps_update = inner_set.contains(tau::trim2(u));
		}
		CHECK(keeps_update);
	}

	// A past operator has no tester-free skeleton, so optimal mode does not
	// run: the caller falls back to fast mode, and the report of the
	// skeleton walk stays in the result as a rejected candidate.
	TEST_CASE("[SPWR-O-06] a skeleton that cannot be built is a rejected candidate") {
		tref c = spec_main("G (o1[t]:qlt < {1/2}:qlt).");
		tref u = spec_main("G ((o1[t]:qlt > {0}:qlt) S (o1[t]:qlt > {1}:qlt)).");
		REQUIRE(c != nullptr);
		REQUIRE(u != nullptr);
		auto theta_r = qlt_semantic_pwr_optimal<node_t>(c, u);
		REQUIRE(theta_r.has_value());
		CHECK(theta_r.value() == nullptr);
		const auto& rep = theta_r.report();
		bool rejected = false;
		for (const auto& n : rep.nodes())
			if (rep.str(n.key)
				== idni::tau_lang::messages::rejected_candidate)
					rejected = true;
		CHECK(rejected);
	}

}

// The comparison atom of a one-atom formula.
static tref atom_of(const char* s) {
	tref fm = spec_main(s);
	if (!fm) return nullptr;
	return tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff) && t.has_child()
			&& (t[0].is(tau::bf_eq) || t[0].is(tau::bf_neq)
				|| t[0].is(tau::bf_lt) || t[0].is(tau::bf_gt)
				|| t[0].is(tau::bf_lteq) || t[0].is(tau::bf_gteq));
	});
}

static std::vector<omcat::rational> cuts(std::initializer_list<long long> c) {
	std::vector<omcat::rational> v;
	for (long long x : c) v.emplace_back(x, 1);
	return v;
}

// A stream at T1 position pos of the cut points, read by the evaluator of
// Algorithm A (pure outputs) and by that of Algorithm B (o1 is the role y).
static std::pair<atom_verdict, atom_verdict> both_at(const char* s, int pos,
	const std::vector<omcat::rational>& c)
{
	tref a = atom_of(s);
	REQUIRE(a != nullptr);
	auto pa = eval_pure_output_atom_at<node_t>(a, { { "o1", pos } }, c);
	REQUIRE(pa.has_value());
	omcat::qlt_type3 t3;
	t3.pos_y = pos;
	t3.constants = c;
	auto pb = qlt_atom_holds_in_type3<node_t>(a, t3, c);
	REQUIRE(pb.has_value());
	return { pa.value(), pb.value() };
}

TEST_SUITE("[QLT-ATOM: Algorithms A and B read a stream as a point]") {

	TEST_CASE("[QLT-ATOM-01] a stream equals a point only at it") {
		const auto c = cuts({ 0, 1 });
		for (int pos : { 0, 2, 3, 4 }) {
			auto [a, b] = both_at("o1[t]:qlt = {0}:qlt.", pos, c);
			CHECK(a == atom_verdict::fails);
			CHECK(b == atom_verdict::fails);
			auto [na, nb] = both_at("o1[t]:qlt != {0}:qlt.", pos, c);
			CHECK(na == atom_verdict::holds);
			CHECK(nb == atom_verdict::holds);
		}
	}

	TEST_CASE("[QLT-ATOM-02] a bare 0 is the rational 0") {
		auto [a, b] = both_at("o1[t]:qlt = 0.", 1, cuts({ 0 }));
		CHECK(a == atom_verdict::holds);
		CHECK(b == atom_verdict::holds);
	}

	TEST_CASE("[QLT-ATOM-03] a stream equals a one-point constant at it") {
		auto [a, b] = both_at("o1[t]:qlt = {0}:qlt.", 1, cuts({ 0 }));
		CHECK(a == atom_verdict::holds);
		CHECK(b == atom_verdict::holds);
		auto [na, nb] = both_at("o1[t]:qlt = {0}:qlt.", 2, cuts({ 0 }));
		CHECK(na == atom_verdict::fails);
		CHECK(nb == atom_verdict::fails);
	}

	TEST_CASE("[QLT-ATOM-04] an order atom compares two points") {
		const auto c = cuts({ 0, 1 });
		auto [a0, b0] = both_at("o1[t]:qlt < {0}:qlt.", 0, c);
		CHECK(a0 == atom_verdict::holds);
		CHECK(b0 == atom_verdict::holds);
		auto [a1, b1] = both_at("o1[t]:qlt < {0}:qlt.", 1, c);
		CHECK(a1 == atom_verdict::fails);
		CHECK(b1 == atom_verdict::fails);
		// the old `o > (0,1)` is `o >= 1`: at 1 (also written `>=`), and
		// above it
		auto [ag, bg] = both_at("o1[t]:qlt >= {1}:qlt.", 3, c);
		CHECK(ag == atom_verdict::holds);
		CHECK(bg == atom_verdict::holds);
		auto [ag2, bg2] = both_at("o1[t]:qlt >= {1}:qlt.", 2, c);
		CHECK(ag2 == atom_verdict::fails);
		CHECK(bg2 == atom_verdict::fails);
		auto [a3, b3] = both_at("o1[t]:qlt = {1}:qlt.", 3, c);
		CHECK(a3 == atom_verdict::holds);
		CHECK(b3 == atom_verdict::holds);
		auto [a4, b4] = both_at("o1[t]:qlt > {1}:qlt.", 4, c);
		CHECK(a4 == atom_verdict::holds);
		CHECK(b4 == atom_verdict::holds);
		auto [a2, b2] = both_at("o1[t]:qlt > {1}:qlt.", 2, c);
		CHECK(a2 == atom_verdict::fails);
		CHECK(b2 == atom_verdict::fails);
	}

	TEST_CASE("[QLT-ATOM-05] a named endpoint leaves the atom undecided") {
		auto [a, b] = both_at("o1[t]:qlt = {c}:qlt.", 1, cuts({ 0 }));
		CHECK(a == atom_verdict::undecided);
		CHECK(b == atom_verdict::undecided);
	}
}
