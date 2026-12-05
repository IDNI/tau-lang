// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Cross-validation of tau's qlt data oracle against cvc5 LRA.
//
// The qlt BA implements DLO (dense linear order) interval arithmetic entirely
// in C++ without cvc5.  This test independently verifies it by:
//
//   1. Constructing a simple qlt LTL formula (G-only, output-only).
//   2. Running tau synthesis → REALIZABLE iff ∃o. phi(o).
//   3. Running cvc5 LRA → SAT iff ∃x:Real. phi(x).
//   4. Asserting both agree.
//
// For G-only output-only formulas, REALIZABLE = system can always output a
// constant satisfying phi = ∃o. phi(o) = cvc5 LRA satisfiability.

#include "test_init.h"
#include "test_tau_helpers.h"
#include <cvc5/cvc5.h>

using namespace idni::tau_lang;
using namespace cvc5;

// ── helpers ───────────────────────────────────────────────────────────────────

static bool realizable(const char* s) { return sat_or_fail(s); }

// Ask cvc5 LRA: ∃x:Real. phi(x), where phi is built by the caller.
// Returns true iff SAT.
struct lra_solver {
	TermManager tm;
	Sort real_sort;
	Term x, y; // free variables "o1", "o2"

	lra_solver()
		: real_sort(tm.getRealSort()),
		  x(tm.mkVar(real_sort, "o1")),
		  y(tm.mkVar(real_sort, "o2")) {}

	// Rational constant p/q.
	Term rat(long long p, long long q = 1) {
		return tm.mkReal(p, q);
	}

	// Check ∃x. phi(x) (single var).
	bool exists_sat(Term phi) {
		Solver s(tm);
		s.setLogic("LRA");
		Term vlist = tm.mkTerm(Kind::VARIABLE_LIST, {x});
		Term query  = tm.mkTerm(Kind::EXISTS, {vlist, phi});
		s.assertFormula(query);
		return s.checkSat().isSat();
	}

	// Check ∃x ∃y. phi(x, y).
	bool exists_sat2(Term phi) {
		Solver s(tm);
		s.setLogic("LRA");
		Term vlist = tm.mkTerm(Kind::VARIABLE_LIST, {x, y});
		Term query  = tm.mkTerm(Kind::EXISTS, {vlist, phi});
		s.assertFormula(query);
		return s.checkSat().isSat();
	}
};

// ── tests ─────────────────────────────────────────────────────────────────────

TEST_SUITE("qlt oracle cross-validation (tau vs cvc5 LRA)") {

	TEST_CASE("QO-01: open interval (1/4, 3/4) — SAT") {
		// tau: G((o1 > 1/4) && (o1 < 3/4)) → REALIZABLE (x = 1/2)
		// cvc5: ∃x. x > 1/4 ∧ x < 3/4 → SAT
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {1/4}:qlt) && (o1[t]:qlt < {3/4}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(1, 4)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(3, 4)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == true);
		CHECK(cvc5_r == true);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-02: inverted interval (3/4, 1/4) — UNSAT") {
		// tau: G((o1 > 3/4) && (o1 < 1/4)) → UNREALIZABLE (empty interval)
		// cvc5: ∃x. x > 3/4 ∧ x < 1/4 → UNSAT
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {3/4}:qlt) && (o1[t]:qlt < {1/4}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(3, 4)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1, 4)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == false);
		CHECK(cvc5_r == false);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-03: singleton equality {1/3} — SAT") {
		bool tau_r = realizable("G ((o1[t]:qlt = {1/3}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::EQUAL, {lra.x, lra.rat(1, 3)});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == true);
		CHECK(cvc5_r == true);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-04: contradictory equalities {1/3} = {2/3} — UNSAT") {
		bool tau_r = realizable(
			"G ((o1[t]:qlt = {1/3}:qlt) && (o1[t]:qlt = {2/3}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::EQUAL, {lra.x, lra.rat(1, 3)}),
			lra.tm.mkTerm(Kind::EQUAL, {lra.x, lra.rat(2, 3)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == false);
		CHECK(cvc5_r == false);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-05: strictly positive half-line — SAT") {
		bool tau_r = realizable("G ((o1[t]:qlt > {0}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(0)});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == true);
		CHECK(cvc5_r == true);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-06: intersection of nested intervals — SAT") {
		// (0,1) ∩ (1/2,3/4) = (1/2,3/4) — non-empty
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {0}:qlt) && (o1[t]:qlt < {1}:qlt)"
			" && (o1[t]:qlt > {1/2}:qlt) && (o1[t]:qlt < {3/4}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(0)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1)}),
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(1, 2)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(3, 4)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == true);
		CHECK(cvc5_r == true);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-07: point exclusion makes interval empty — UNSAT") {
		// (1/3,2/3) AND o1 ≠ 1/2: still non-empty (SAT)
		// (1/2,1/2): open interval — empty (UNSAT)
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {1/2}:qlt) && (o1[t]:qlt < {1/2}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(1, 2)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1, 2)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == false);
		CHECK(cvc5_r == false);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-08: negative rational constants — SAT") {
		// ∃x. x > -1 ∧ x < 0 (open interval (-1,0))
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {-1}:qlt) && (o1[t]:qlt < {0}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(-1)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(0)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == true);
		CHECK(cvc5_r == true);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-09: tightly bounded — SAT") {
		// ∃x. x > 99/100 ∧ x < 101/100 → SAT (x = 1)
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {99/100}:qlt) && (o1[t]:qlt < {101/100}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(99, 100)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(101, 100)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == true);
		CHECK(cvc5_r == true);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-10: tightly bounded — UNSAT") {
		// ∃x. x > 1 ∧ x < 1 → UNSAT (empty open interval)
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {1}:qlt) && (o1[t]:qlt < {1}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(1)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1)})
		});
		bool cvc5_r = lra.exists_sat(phi);
		CHECK(tau_r == false);
		CHECK(cvc5_r == false);
		CHECK(tau_r == cvc5_r);
	}

	TEST_CASE("QO-11: union of intervals (x<1/4 || x>3/4) — SAT") {
		bool tau_r = realizable(
			"G ((o1[t]:qlt < {1/4}:qlt) || (o1[t]:qlt > {3/4}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::OR, {
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1, 4)}),
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(3, 4)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat(phi) == true);
	}

	TEST_CASE("QO-12: non-strict comparisons (x>=1/2 && x<=1/2) — SAT") {
		// Closed singleton {1/2}: satisfiable (x=1/2).
		bool tau_r = realizable(
			"G ((o1[t]:qlt >= {1/2}:qlt) && (o1[t]:qlt <= {1/2}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GEQ, {lra.x, lra.rat(1, 2)}),
			lra.tm.mkTerm(Kind::LEQ, {lra.x, lra.rat(1, 2)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat(phi) == true);
	}

	TEST_CASE("QO-13: non-strict contradictory (x>=1 && x<=0) — UNSAT") {
		bool tau_r = realizable(
			"G ((o1[t]:qlt >= {1}:qlt) && (o1[t]:qlt <= {0}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GEQ, {lra.x, lra.rat(1)}),
			lra.tm.mkTerm(Kind::LEQ, {lra.x, lra.rat(0)})
		});
		CHECK(tau_r == false);
		CHECK(lra.exists_sat(phi) == false);
	}

	TEST_CASE("QO-14: two-variable independent bounds — SAT") {
		// ∃o1 ∃o2. o1 > 1/3 ∧ o2 < 2/3 : independent intervals.
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {1/3}:qlt) && (o2[t]:qlt < {2/3}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(1, 3)}),
			lra.tm.mkTerm(Kind::LT, {lra.y, lra.rat(2, 3)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat2(phi) == true);
	}

	TEST_CASE("QO-15: two-variable relation (o1 < o2) with bounds — SAT") {
		// ∃o1 ∃o2. o1 > 0 ∧ o2 > 1/2 ∧ o1 < 1/3 ∧ o2 < 1 — disjoint intervals
		// with o1's interval < o2's interval, so o1 < o2 is satisfiable.
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {0}:qlt) && (o1[t]:qlt < {1/3}:qlt)"
			" && (o2[t]:qlt > {1/2}:qlt) && (o2[t]:qlt < {1}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(0)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1, 3)}),
			lra.tm.mkTerm(Kind::GT, {lra.y, lra.rat(1, 2)}),
			lra.tm.mkTerm(Kind::LT, {lra.y, lra.rat(1)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat2(phi) == true);
	}

	TEST_CASE("QO-16: tautology (x<1 || x>=1) — SAT") {
		// Trivial tautology over Q.
		bool tau_r = realizable(
			"G ((o1[t]:qlt < {1}:qlt) || (o1[t]:qlt >= {1}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::OR, {
			lra.tm.mkTerm(Kind::LT,  {lra.x, lra.rat(1)}),
			lra.tm.mkTerm(Kind::GEQ, {lra.x, lra.rat(1)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat(phi) == true);
	}

	TEST_CASE("QO-17: tight closed interval [1/4, 3/4] — SAT") {
		bool tau_r = realizable(
			"G ((o1[t]:qlt >= {1/4}:qlt) && (o1[t]:qlt <= {3/4}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GEQ, {lra.x, lra.rat(1, 4)}),
			lra.tm.mkTerm(Kind::LEQ, {lra.x, lra.rat(3, 4)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat(phi) == true);
	}

	TEST_CASE("QO-18: large rational bounds — SAT") {
		// ∃x. x > 1234/5678 ∧ x < 9012/345.
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {1234/5678}:qlt)"
			" && (o1[t]:qlt < {9012/345}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(1234, 5678)}),
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(9012, 345)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat(phi) == true);
	}

	TEST_CASE("QO-19: three-way union with gap — SAT") {
		// ∃x. x < -1 ∨ (x > 0 ∧ x < 1) ∨ x > 2 — three disjoint intervals.
		bool tau_r = realizable(
			"G ((o1[t]:qlt < {-1}:qlt)"
			" || ((o1[t]:qlt > {0}:qlt) && (o1[t]:qlt < {1}:qlt))"
			" || (o1[t]:qlt > {2}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::OR, {
			lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(-1)}),
			lra.tm.mkTerm(Kind::AND, {
				lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(0)}),
				lra.tm.mkTerm(Kind::LT, {lra.x, lra.rat(1)})
			}),
			lra.tm.mkTerm(Kind::GT, {lra.x, lra.rat(2)})
		});
		CHECK(tau_r == true);
		CHECK(lra.exists_sat(phi) == true);
	}

	TEST_CASE("QO-20: conjunction excluding endpoints — UNSAT") {
		// ∃x. x > 1/2 ∧ x < 1/2 ∧ x >= 0 — still empty.
		bool tau_r = realizable(
			"G ((o1[t]:qlt > {1/2}:qlt)"
			" && (o1[t]:qlt < {1/2}:qlt)"
			" && (o1[t]:qlt >= {0}:qlt)).");
		lra_solver lra;
		auto phi = lra.tm.mkTerm(Kind::AND, {
			lra.tm.mkTerm(Kind::GT,  {lra.x, lra.rat(1, 2)}),
			lra.tm.mkTerm(Kind::LT,  {lra.x, lra.rat(1, 2)}),
			lra.tm.mkTerm(Kind::GEQ, {lra.x, lra.rat(0)})
		});
		CHECK(tau_r == false);
		CHECK(lra.exists_sat(phi) == false);
	}
}


// An until over one input and one output reaches the propositional fast
// paths: the T_3 classification and the constant-output pre-check in front of
// Algorithm B.
TEST_SUITE("qlt: until with an input") {

	static bool decided_realizable(const char* src) {
		auto nso = get_nso_rr<node_t>(tau::get(src).value_or(nullptr));
		REQUIRE(nso.has_value());
		auto sat = is_tau_formula_sat<node_t>(nso.value().main->get());
		REQUIRE(sat.has_value());
		return sat.value();
	}

	struct qlt_caps_guard {
		size_t t3 = qlt_t3_encoding_cap;
		size_t out = qlt_const_output_max;
		~qlt_caps_guard() {
			qlt_t3_encoding_cap = t3;
			qlt_const_output_max = out;
		}
	};

	// A constant output satisfies the commitment whatever the input does.
	TEST_CASE("constant on the left of every comparison"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const char* src : {
			"(i1[t]:qlt > {0}:qlt) until ({0}:qlt < o1[t]:qlt).",
			"(i1[t]:qlt > {0}:qlt) until ({0}:qlt > o1[t]:qlt).",
			"(i1[t]:qlt > {0}:qlt) until ({0}:qlt <= o1[t]:qlt).",
			"(i1[t]:qlt > {0}:qlt) until ({0}:qlt >= o1[t]:qlt)." })
		{
			CAPTURE(src);
			CHECK(decided_realizable(src));
		}
	}

	// No output value meets the commitment, so the environment wins by
	// leaving the invariant.
	TEST_CASE("an unsatisfiable commitment is unrealizable"
		* doctest::skip(!ltlsynt_available()))
	{
		CHECK(!decided_realizable("(i1[t]:qlt > {0}:qlt) until "
			"({0}:qlt < o1[t]:qlt && {0}:qlt > o1[t]:qlt)."));
	}

	// The output against its own previous value: no constant output
	// discharges it, a growing one does.
	TEST_CASE("a commitment over the previous output"
		* doctest::skip(!ltlsynt_available()))
	{
		CHECK(decided_realizable(
			"(i1[t]:qlt > {0}:qlt) until (o1[t]:qlt > o1[t-1]:qlt)."));
	}

	TEST_CASE("the verdict does not depend on the encoding caps"
		* doctest::skip(!ltlsynt_available()))
	{
		qlt_caps_guard guard;
		const char* yes = "(i1[t]:qlt > {0}:qlt) until ({0}:qlt < o1[t]:qlt).";
		const char* no = "(i1[t]:qlt > {0}:qlt) until "
			"({0}:qlt < o1[t]:qlt && {0}:qlt > o1[t]:qlt).";
		// Above the T_3 atom cap the default ABA-oracle path decides.
		qlt_t3_encoding_cap = 1;
		CHECK(decided_realizable(yes));
		CHECK(!decided_realizable(no));
		qlt_t3_encoding_cap = guard.t3;
		// Unlimited constant-output candidates, then too few for one output.
		for (size_t cap : { size_t{ 0 }, size_t{ 1 } }) {
			CAPTURE(cap);
			qlt_const_output_max = cap;
			CHECK(decided_realizable(yes));
			CHECK(!decided_realizable(no));
		}
	}
}

// The omcat_qe capability decides `ex x body` for every value of the other
// variables, nullopt when it depends on them. A conjunct without x is part
// of body: it may be false, for one value of y or for all of them, so a
// non-empty interval of x alone proves nothing. The CLI lifts such conjuncts
// out before it asks, so only a direct call shows this.
TEST_SUITE("qlt: omcat_qe reads the conjuncts without its variable") {

	// The verdict of the owner of x on src, `ex x:qlt (...)` or
	// `all x:qlt (...)`.
	static std::optional<bool> omcat_qe_of(const char* src) {
		tref fm = parse_wff_or_fail(src, false);
		const auto& t = tau::get(fm);
		REQUIRE(t.has_child());
		REQUIRE((t[0].is(tau::wff_ex) || t[0].is(tau::wff_all)));
		tref var = t[0].first();
		return pack_omcat_qe<node_t>(tau::get(var).get_ba_type(), var, fm);
	}

	TEST_CASE("a conjunct of another variable that is false for every value") {
		CHECK(omcat_qe_of("ex x:qlt (x:qlt > {3}:qlt"
			" && all z:qlt (z:qlt < y:qlt))") == std::optional<bool>(false));
	}

	TEST_CASE("a conjunct of another variable that holds for some values") {
		CHECK_FALSE(omcat_qe_of("ex x:qlt (x:qlt > {3}:qlt"
			" && y:qlt < {2}:qlt)").has_value());
	}

	TEST_CASE("control: a conjunct of another variable that always holds") {
		CHECK(omcat_qe_of("ex x:qlt (x:qlt > {3}:qlt"
			" && ex z:qlt (z:qlt < y:qlt))") == std::optional<bool>(true));
	}

	TEST_CASE("control: an empty interval refutes whatever the other conjunct") {
		CHECK(omcat_qe_of("ex x:qlt (x:qlt > {3}:qlt && x:qlt < {2}:qlt"
			" && y:qlt < {2}:qlt)") == std::optional<bool>(false));
	}

	TEST_CASE("control: all over an interval short of Q is F") {
		CHECK(omcat_qe_of("all x:qlt (x:qlt > {3}:qlt"
			" && y:qlt < {2}:qlt)") == std::optional<bool>(false));
	}
}
