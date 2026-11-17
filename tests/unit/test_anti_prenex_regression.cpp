// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The REGRESSION CORPUS of the anti-prenexing module: inputs taken from the
// suites of `src/antiprenexing/` that encode behaviour `anti_prenex.md` wants.
// Spec: §3 (the pipeline), §4, invariant 4.
//
// Every case runs ONLY `anti_prenexing::anti_prenex` (anti_prenex.h) and
// names, in one line, the suite and case its input comes from; the spec is
// the reference, that suite only the source of the input. Cases that pin
// another module's own entry points, knobs or intermediate steps are not
// carried over — the spec's push steps are tested where they are defined —
// and an output STRING the source expects is replaced by the semantic claim
// it stands for: which variables are gone, which binder survives, and the
// result worked out by hand from the spec, compared up to ∧/∨ order
// (`matches_wff_mod_and_or`).
//
// TWO TIERS PER CASE.
//  ACTIVE, checked on every build: no free variable ESCAPED
//  (`FV(out) ⊆ FV(in)`); INVARIANT 4 (no `bf_neq`, no negated or mirrored
//  order operator, a `¬` only directly over an atom). Running the pipeline on
//  its own output is not claimed to give the same node back: what a run hands
//  back re-wrapped, phase 5's `SIMPLIFY` may fold further, and a second run
//  then pushes further.
//  DORMANT, written and guarded: "the quantifier is actually eliminated" and
//  the shapes that depend on it. Each carries `resolved_from_layer(N)`
//  against the `built_layer` constant below, so an assertion switches on with
//  the machinery it needs: 4 the block driver, 5 the cheap push steps, 7 the
//  finite router.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/anti_prenex.h"

#include <utility>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

/// The layer this module is built to. The dormant tier is keyed on it.
/// Raising it switches on the assertions that layer makes true.
constexpr int built_layer = 7;

/// A DORMANT claim's guard: true once the layer that makes it true is built.
bool resolved_from_layer(int n) { return n <= built_layer; }

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// Is there a node of this kind anywhere in `n`?
bool holds(tref n, size_t nt) {
	bool found = false;
	auto check = [&found, nt](tref m) {
		if (tau::get(m).is(nt)) return found = true, false;
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return found;
}

/// Every formula binder of `n`, nested ones included.
size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

bool holds_var(tref n, const char* name) {
	for (tref v : get_free_vars<node_t>(n))
		if (tau::get(v).to_str() == name) return true;
	return false;
}

/// NO FREE VARIABLE ESCAPED: `FV(out) ⊆ FV(in)`. A block variable that left
/// its scope would show up here as a new free variable.
bool no_escape(tref out, tref in) {
	const trefs& before = get_free_vars<node_t>(in);
	for (tref v : get_free_vars<node_t>(out))
		if (!std::binary_search(before.begin(), before.end(), v,
			tau::subtree_less)) return false;
	return true;
}

/// INVARIANT 4 over a whole formula.
bool invariant_4(tref n) {
	bool clean = true;
	auto check = [&clean](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::bf_neq) || t.is(tau::bf_nlt) || t.is(tau::bf_nlteq)
			|| t.is(tau::bf_gt) || t.is(tau::bf_gteq)
			|| t.is(tau::bf_ngt) || t.is(tau::bf_ngteq))
				return clean = false;
		if (t.child_is(tau::wff_neg)
			&& !is_atomic_fm<node_t>(
				tau::trim_right_sibling(t[0].first())))
				return clean = false;
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return clean;
}

/// THE ACTIVE TIER, for every kept case.
tref anti_prenexed(tref in) {
	tref got = ap::anti_prenex<node_t>(in).value();
	CHECK(no_escape(got, in));
	CHECK(invariant_4(got));
	return got;
}

} // namespace

TEST_SUITE("anti_prenex/regression") {

// --- AntiPrenexBlock0Arg: the one-argument pipeline on pure BA ---------------------

TEST_CASE("R1: a formula without a quantifier leaves phase 1 as simplified") {
	// AntiPrenexBlock0Arg / "quantifier-free formula is returned
	// unchanged": neither equation is a pin and neither sum is constant, so
	// phase 1 keeps both atoms, up to ∧ order.
	tref fm = parse("xy = 0 && wz = 0.");
	CHECK(matches_wff_mod_and_or(anti_prenexed(fm), "xy = 0 && wz = 0"));
}

TEST_CASE("R2: a pin eliminates its binder and lands in the sibling") {
	// AntiPrenexBlock0Arg / "subs_elim: ex x (xy=0 && x=w) → wy=0": the
	// witness step, which is phase 2 (§3 TRY_WITNESS_DEEP). The claim: `x`
	// is gone and `w` has taken its place.
	tref got = anti_prenexed(parse("ex x (xy = 0 && x = w)."));
	CHECK(!holds(got, tau::wff_ex));
	CHECK(!holds_var(got, "x"));
	CHECK(holds_var(got, "w"));
	CHECK(matches_wff_mod_and_or(got, "w y = 0"));
}

TEST_CASE("R3: a lone pin leaves T") {
	// AntiPrenexBlock0Arg / "subs_elim: ex x (x=w) → T": the body IS the
	// pin, so what is left is the empty join (§3, the one-member spine).
	tref got = anti_prenexed(parse("ex x (x = w)."));
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("R4: excluded middle under a ∀ binder folds to T") {
	// AntiPrenexBlock0Arg / "all-block dualization: all x (x=0 || x!=0)":
	// phase 1 spells the disequation as a formula negation and the result
	// join's complement rule decides the disjunction (§3).
	tref got = anti_prenexed(parse("all x (x = 0 || x != 0)."));
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("R5: a ∀ over an unsatisfiable body is F") {
	// AntiPrenexBlock0Arg / "all-block dualization: all x (xy!=0) → F":
	// `x := 0` refutes it, which the block driver decides.
	tref got = anti_prenexed(parse("all x xy != 0."));
	if (resolved_from_layer(4)) {
		CHECK(tau::get(got).equals_F());
		CHECK(!holds(got, tau::wff_all));
	}
}

TEST_CASE("R6: an independent conjunct leaves the block's scope") {
	// AntiPrenexBlock0Arg / "ex block conjunction decomposition": `wz = 0`
	// does not touch `x`, so it rides outside, and `∃x.(xy = 0)` is T
	// (`x := 0`). Scope narrowing and the block's own elimination are
	// §6/§7.
	tref got = anti_prenexed(parse("ex x (xy = 0 && wz = 0)."));
	if (resolved_from_layer(4)) {
		CHECK(!holds(got, tau::wff_ex));
		CHECK(!holds_var(got, "x"));
		CHECK(holds_var(got, "w"));
		CHECK(holds_var(got, "z"));
		CHECK(matches_wff_mod_and_or(got, "w z = 0"));
	}
}

TEST_CASE("R7: a pin under a disjunction still witnesses") {
	// AntiPrenexBlock0Arg / "trivial_skolem wiring: ex x (x=w || z=0)":
	// `x := w` witnesses the left disjunct whatever `z` is, so the whole
	// formula is T. The descent reaches the atom through the other
	// connective and rewrites it as a one-member spine (§3).
	tref got = anti_prenexed(parse("ex x (x = w || z = 0)."));
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("R8: a mixed block — one variable pins, the other needs the push") {
	// AntiPrenexBlock0Arg / "trivial_skolem wiring: mixed block falls back
	// safely": phase 2's deep witness takes `x` through the disjunction (§3),
	// and in what is left, `∃y(y·z = 0 ∨ y·w = 0)`, `y` only lowers the
	// truth and leaves at block entry with `y := 0`: T.
	tref got = anti_prenexed(
		parse("ex x ex y ((x = c || z = 0) && (yz = 0 || yw = 0))."));
	CHECK(!holds_var(got, "x"));
	if (resolved_from_layer(5)) {
		CHECK(!holds(got, tau::wff_ex));
		CHECK(!holds_var(got, "y"));
		CHECK(tau::get(got).equals_T());
	}
}

TEST_CASE("R9: every block of an alternating nest is processed") {
	// AntiPrenexBlock0Arg / "nested alternation: every block is
	// processed": the inner ∃ block and the enclosing ∀ block both. The
	// inner clause is a CONJUNCTION, which needs the settle move of the
	// conjunction push. It leaves `a′·c ≠ 0`, which `a := 1` refutes.
	tref got = anti_prenexed(parse("all a ex b (ab = 0 && bc != 0)."));
	if (resolved_from_layer(5)) {
		CHECK(binder_count(got) == 0);
		CHECK(tau::get(got).equals_F());
	}
}

TEST_CASE("R10: a binder over a constant scope is dropped") {
	// AntiPrenexBlock0Arg / "no quantifier survives a constant scope":
	// `∃x.((x ∪ y)·x′·y′ ≠ 0)` is F for every `y`, so the `∀y` above it
	// ends up over a constant — which `FOLD_DEGENERATE_BINDERS` drops (§3,
	// phase 5). ACTIVE, not dormant: the term is identically `0`, so
	// SIMPLIFY folds the atom and both binders sit over a constant — no
	// block has to be pushed for this one.
	tref got = anti_prenexed(parse("all y ex x ((x|y)x'y' != 0)."));
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_F());
}

// --- Gamma4Guard: nothing escapes its scope ---------------------------------------

TEST_CASE("R11: no block variable escapes its scope") {
	// Gamma4Guard / "no block variable escapes its scope": an atom still
	// mentioning another block variable must not be lifted out of the
	// binders. That claim IS the active tier — `FV(out) ⊆ FV(in)` — so
	// these five inputs are kept for exactly it. Phase 1 folds each atom's
	// term — to `y′`, `x`, `x`, `x ∪ z` and `x·y` — and `x·y ≠ 0` then needs
	// `x ≠ 0`.
	const std::pair<const char*, const char*> rows[] = {
		// `x := 1`, `y := 1`
		{ "ex x ex y (((x|y')(x'|y') = 0 || w = 0) && x y != 0).", "T" },
		{ "ex x ex y ((y|y')x = 0 && x y != 0).", "F" },
		{ "ex x ex y (((y|y')x = 0 || w = 0) && x y != 0).", "w = 0" },
		{ "ex x ex y ((y|y')(x|z) = 0 && x y != 0).", "F" },
		{ "ex x ex y ex z ((z|z')(x y) = 0 && x y != 0).", "F" } };
	for (const auto& [s, want] : rows) {
		CAPTURE(s);
		CHECK(matches_wff_mod_and_or(anti_prenexed(parse(s)), want));
	}
}

// --- PureBaBvEliminability: the two halves of the bitvector rule ------------------

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("R12: a pure-BA scope over bitvector variables is eliminated") {
	// PureBaBvEliminability / "pure-BA bv scope is eliminated in Tau":
	// `∃x.(x ∪ y = 0)` is `y = 0` in ANY BA, so the bitvector type is no
	// reason to keep the binder. The pin of `x ∪ y = 0` on `x` is WEAK and
	// phase 2 takes strict pins alone; at phase 4 `x` only lowers the truth
	// and leaves at block entry with `x := 0`, which leaves `y = 0`.
	tref got = anti_prenexed(
		parse("ex x (x:bv[2] | y:bv[2] = { 0 }:bv[2])."));
	if (resolved_from_layer(4)) {
		CHECK(!holds(got, tau::wff_ex));
		CHECK(!holds_var(got, "x"));
	}
}

TEST_CASE("R13: an atomic-BA counterexample is never answered T") {
	// PureBaBvEliminability / "atomic-BA counterexample: a bv[1] negated
	// pair is not distributed": `∃x.(x ≠ 0 ∧ x ≠ 1)` is UNSAT over a
	// two-element BA, so anything that distributes the negated pair would
	// wrongly answer T. A soundness claim, checked on every build; the
	// finite method's tier-2 query decides it `F` (§7).
	tref got = anti_prenexed(
		parse("ex x (x:bv[1] != { 0 }:bv[1] && x:bv[1] != { 1 }:bv[1])."));
	CHECK_FALSE(tau::get(got).equals_T());
	if (resolved_from_layer(7)) CHECK(tau::get(got).equals_F());
}
#endif // TAU_PACK_HAS_BA_BV

// --- references freeze only their own component ----------------------------------

TEST_CASE("R14: a block over only reference-entangled variables survives") {
	// FrozenBlockNormalization / "a block over only ref-entangled
	// variables survives verbatim": `q(y)` is opaque (§4), so nothing can
	// witness `y` and the binder stays.
	tref got = anti_prenexed(parse("ex y (q(y) && y != 0)."));
	CHECK(binder_count(got) == 1);
	CHECK(holds(got, tau::wff_ref));
}

TEST_CASE("R15: an eliminable variable over a frozen scope still eliminates") {
	// FrozenBlockNormalization / "an eliminable variable over a frozen
	// scope still eliminates": `z = 0` pins `z`, while `q(y)` freezes only
	// `y`'s component — the reference is not a reason to keep `z`.
	tref got = anti_prenexed(parse("ex z ex y (q(y) && z = 0)."));
	CHECK(binder_count(got) == 1);       // only `y`'s binder survives
	CHECK(!holds_var(got, "z"));
	CHECK(holds(got, tau::wff_ref));
}

TEST_CASE("R16: the same, with the eliminable variable under a disjunction") {
	// FrozenBlockNormalization / "…, disjunctive form": every branch of
	// `z = 0 ∨ z = 1` pins `z`, which is §3's CASE PIN, while `q(y)` again
	// freezes only `y`.
	tref got = anti_prenexed(parse("ex z ex y ((z = 0 || z = 1) && q(y))."));
	CHECK(binder_count(got) == 1);
	CHECK(!holds_var(got, "z"));
	CHECK(holds(got, tau::wff_ref));
}

TEST_CASE("R17: a frozen binder survives alone, under canonical ids") {
	// CanonicalQuantifierIds / "a frozen binder survives alone, under
	// canonical ids": `x` pins, `y` is held by the reference `f(y)`.
	// Exactly one binder survives and the reference is intact.
	tref got = anti_prenexed(parse("ex x, y (x = 0 && y w = 0 && f(y))."));
	CHECK(!holds_var(got, "x"));
	CHECK(binder_count(got) == 1);
	CHECK(holds(got, tau::wff_ref));
}

// --- the unique-zero shape -------------------------------------------------------

TEST_CASE("R18: the unique-zero shape keeps the pivot's negation") {
	// Gamma1NegatedBranch / "the unique-zero fold keeps the pivot's
	// negation": `∃q.(q ≠ 0 ∧ (a·q = 0 ∨ q = 0))` ≡ `a′ ≠ 0` — T at a = 0,
	// F at a = 1. A result that drops the `q ≠ 0` constraint along with
	// the atom it lives in answers T at a = 1 too. Phase 1's path sweep
	// folds `q = 0` under `¬(q = 0)`, and `∃_q (a·q)′·q` is `a′`.
	tref got = anti_prenexed(
		parse("ex q (!(q = 0) && (a q = 0 || q = 0))."));
	CHECK(matches_wff_mod_and_or(got, "!(a' = 0)"));
}

TEST_CASE("R19: the five-conjunct interpreter shape stays sound") {
	// Gamma1NegatedBranch / "the five-conjunct interpreter shape stays
	// sound": a shape from the issue #70 step system, reduced by delta
	// debugging. R18's answer, whatever `s` is: under `¬(q = 0)` the third
	// and fourth conjuncts are `T`, and `a·q = 0` implies the fifth.
	tref got = anti_prenexed(parse(
		"ex q (!(q = 0) && (a q = 0 || q = 0) && "
		"(!(q = a) || !(s' = 0) || a q = q || !(q = 0)) && "
		"(!(a' = 0) || !(s' = 0) || a q = a || a = q || !(q = 0)) && "
		"(!(a q = q) || !(s' = 0) || q = a || a q = 0 || q = 0))."));
	CHECK(matches_wff_mod_and_or(got, "!(a' = 0)"));
}

// --- leaf_clause: a disequation is never silently dropped -------------------------

TEST_CASE("R20: a disequation is not dropped, single variable") {
	// leaf_clause / "a disequation is not silently dropped, single
	// variable": `∃x.(x·a = 0 ∧ ¬(x·b = 0))` is not a tautology; an answer
	// of T would mean the disequation was folded into the positive
	// squeeze. A soundness claim, checked on every build.
	tref got = anti_prenexed(parse("ex x (x a = 0 && !(x b = 0))."));
	CHECK_FALSE(tau::get(got).equals_T());
	CHECK(matches_wff_mod_and_or(got, "!(a' b = 0)"));
}

TEST_CASE("R21: a disequation is not dropped, two-variable block") {
	// leaf_clause / "a disequation is not silently dropped, block": the
	// same claim reached through a block.
	tref got = anti_prenexed(
		parse("ex x, y (x y a = 0 && !(x y b = 0))."));
	CHECK_FALSE(tau::get(got).equals_T());
	CHECK(matches_wff_mod_and_or(got, "!(a' b = 0)"));
}

TEST_CASE("R22: both spellings of a disequation give the same answer") {
	// leaf_clause / "the bf_neq spelling gives the same answer as
	// !(= 0)": phase 1's `NORMALIZE_OPERATORS` is what makes the two
	// spellings one node (§3, invariant 4).
	tref a = anti_prenexed(parse("ex x (x a = 0 && x b != 0)."));
	tref b = anti_prenexed(parse("ex x (x a = 0 && !(x b = 0))."));
	CHECK(same(a, b));
	CHECK(matches_wff_mod_and_or(a, "!(a' b = 0)"));
}

TEST_CASE("R23: an independent conjunct is lifted out of the binder") {
	// leaf_clause / "an independent conjunct is lifted out of the
	// binder": `w = 0` does not touch `x`, and the block that is left is
	// fully eliminable. Scope narrowing is §6.
	tref got = anti_prenexed(parse("ex x (x a = 0 && w = 0)."));
	CHECK(holds_var(got, "w"));
	if (resolved_from_layer(4)) {
		CHECK(!holds(got, tau::wff_ex));
		CHECK(!holds_var(got, "x"));
		CHECK(matches_wff_mod_and_or(got, "w = 0"));
	}
}

// --- GUARD_SPLIT: a negated conditional through the outbound negation ------------

TEST_CASE("R24: a nested conditional under a ∀ keeps its guards") {
	// No source suite: §3 GUARD_SPLIT. The ∀ block negates its body on the
	// way in and its result on the way out, so a nested conditional whose
	// three-conjunct guards are free of `x` meets NEG twice. Both times
	// GUARD_SPLIT keeps each guard beside its branch, 2a takes the negated
	// branches, and `∀x. x·p = 0` is `p = 0`.
	CHECK(matches_wff_mod_and_or(anti_prenexed(parse(
		"all x ((a = 0 && b = 0 && c = 0) ? (x y = 0) : "
		"((d = 0 && e = 0 && f = 0) ? (x z = 0) : (x w = 0)))."
		)), "(a = 0 && b = 0 && c = 0 && y = 0) "
		"|| ((!(a = 0) || !(b = 0) || !(c = 0)) "
		"&& ((d = 0 && e = 0 && f = 0 && z = 0) "
		"|| ((!(d = 0) || !(e = 0) || !(f = 0)) && w = 0)))"));
	CHECK(matches_wff_mod_and_or(anti_prenexed(parse(
		"all x ((a = 0 && b = 0 && c = 0) ? "
		"((d = 0 && e = 0 && f = 0) ? (x y = 0) : (x z = 0)) : (x w = 0))."
		)), "((!(a = 0) || !(b = 0) || !(c = 0)) && w = 0) "
		"|| (a = 0 && b = 0 && c = 0 "
		"&& ((d = 0 && e = 0 && f = 0 && y = 0) "
		"|| ((!(d = 0) || !(e = 0) || !(f = 0)) && z = 0)))"));
}

} // TEST_SUITE
