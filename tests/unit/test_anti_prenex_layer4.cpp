// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// THE WHOLE PIPELINE, the phase-4 push included. Spec:
// anti_prenex.md §3 (ANTI_PRENEX's phase list), §4 (PROCESS_ALL_BLOCKS,
// COLLECT_RUN), §5 (PROCESS_BLOCK, PUSH_EX_BLOCK), §6 (PUSH_BLOCK's
// dispatcher), §1's `keep_functional` row, invariants 3 and 4.
//
// Every case is one whole spec through `anti_prenexing::anti_prenex`, parsed
// with `get_nso_rr` so that the types come from inference — §7's table has no
// row for an untyped block. What every case claims, through node identity
// and `are_nso_equivalent` and never through an output string:
//  1. the output is EQUIVALENT to the input (running the pipeline on its own
//     output is not claimed to give the same node back: what a run hands back
//     re-wrapped, phase 5's `SIMPLIFY` may fold further);
//  2. INVARIANT 4 — no `bf_neq`, no negated or mirrored order operator, and a
//     `¬` only directly over an atom;
//  3. binder ids are canonical (§3's phase 5 close);
//  4. no free variable ESCAPED, and nothing of §1's term representation left
//     the push: a component's close is total, so no `BDD_ID` survives.
// Then its own SHAPE claim: what the block driver does to that input, worked
// out from the spec and spelled in the case's comment.
//
// WHAT RESOLVES: §6's push steps are all wired into the dispatcher, so a
// block resolves wherever one of them reaches — a literal, a negative tree
// (§1: an ∨-node all of whose leaves are negated equations) or a binder unit
// at the leaf, the two fast paths, the push per disjunct, and the
// conjunction's ladder of scope narrowing, fast paths, consistency check, pin
// matches, licensed decomposition and expansion. What none of them decides
// re-wraps, after the strip of its X-free conjuncts: an undecided block comes
// back wrapped rather than answered (invariant 3). The cases here are the
// DRIVER's; the ladder's own routes are claimed in
// tests/unit/test_anti_prenex_layer5.cpp and
// tests/unit/test_anti_prenex_layer6.cpp.
//
// Some cases take their INPUT STRING, and nothing else, from
// tests/unit/test_antiprenexing.cpp; every expectation here is the spec's. A
// case naming `R`<n> shares its input with that case of the regression
// corpus, tests/unit/test_anti_prenex_regression.cpp.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "normalizer.h"
#include "anti_prenex/anti_prenex.h"

#include <algorithm>
#include <vector>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// Is there a node of this kind anywhere in `n`?
bool holds(tref n, size_t nt) {
	return tau::get(n).find_top([nt](tref m) {
		return tree<node_t>::get(m).is(nt); }) != nullptr;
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

/// INVARIANT 4 over a whole formula: no `bf_neq` and no negated or mirrored
/// order operator anywhere, and every `¬` sits directly over an ATOM.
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

/// THE CLAIMS EVERY CASE MAKES. @p equivalent is false where the checker is
/// out of reach — it does not decide a formula holding an unresolved
/// reference — and the case then rests on the structural claims alone.
tref anti_prenexed(tref phi, bool equivalent = true) {
	const tref got = ap::anti_prenex<node_t>(phi).value();
	if (equivalent) CHECK(are_nso_equivalent<node_t>(got, phi));
	CHECK(invariant_4(got));
	CHECK(ap::canonicalise_binder_ids<node_t>(got) == got);
	CHECK(no_escape(got, phi));
	CHECK(!holds(got, tau::BDD_ID));
	return got;
}

} // namespace

TEST_SUITE("anti_prenex/layer4") {

// --- 1. the three regression claims that switch on with the driver ----------------

TEST_CASE("M1: a ∀ over an unsatisfiable body is F") {
	// test_antiprenexing.cpp:423, the input of the corpus's R5. The run is
	// dualised into `∃x. x·y = 0`, where `x` only lowers the truth and
	// leaves at block entry with `x := 0`, giving `T`; the outbound
	// negation makes that `F`.
	const tref phi = parse("all x xy != 0.");
	const tref got = anti_prenexed(phi);
	CHECK(tau::get(got).equals_F());
	CHECK(!holds(got, tau::wff_all));
}

TEST_CASE("M2: an independent conjunct leaves the block's scope") {
	// test_antiprenexing.cpp:429, the input of the corpus's R6 with `x`
	// made binate. `w·z = 0` does not touch `x`, so the strip hoists it
	// outside the block (§6), and what is left is the single literal
	// `x·y ∪ x′·u = 0`, which the leaf discharges to `y·u = 0`.
	const tref phi = parse("ex x (xy | x'u = 0 && wz = 0).");
	const tref got = anti_prenexed(phi);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(!holds_var(got, "x"));
	CHECK(holds_var(got, "w"));
	CHECK(holds_var(got, "z"));
}

TEST_CASE("M3: the strip leaves a one-literal block behind") {
	// The corpus's R23 with `x` made binate. The same shape as M2 with the
	// independent conjunct written over one variable.
	const tref phi = parse("ex x (x a | x' b = 0 && w = 0).");
	const tref got = anti_prenexed(phi);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(!holds_var(got, "x"));
	CHECK(holds_var(got, "w"));
}

// --- 2. runs, nests and alternations ----------------------------------------------

TEST_CASE("M4: an alternating nest is answered innermost first") {
	// The corpus's R9, the claim the conjunction push makes true. The
	// inner matrix is a conjunction with no disjunctive member, so the
	// scope narrowing settles `b` whole and the leaf answers
	// `∃b(a·b = 0 ∧ b·c ≠ 0)` with `a′·c ≠ 0`; the ∀ run above it
	// dualises that one literal, `∃a(a′·c = 0)` is `T` at `a := 1`, and
	// the outbound negation answers `F`. No binder is left.
	const tref phi = parse("all a ex b (ab = 0 && bc != 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_F());
}

TEST_CASE("M5: nested same-kind runs are shared between phases 2 and 4") {
	// `x = w` is a pin, so phase 2's deep witness takes `x` before any
	// block is pushed; what phase 4 meets is `∃y. w·y = 0`, where `y` only
	// lowers the truth and leaves at block entry with `y := 0`: `T`.
	const tref phi = parse("ex x ex y (xy = 0 && x = w).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("M6: an alternation is eliminated innermost first") {
	// `∀b. a·b = 0` is `a = 0` — the run is dualised into `∃b. ¬(a·b = 0)`,
	// where `b` only raises the truth and leaves at block entry with
	// `b := 1`, giving `¬(a = 0)`, negated back. The ∃ run above it then
	// meets that literal, where `a := 0` leaves at block entry too: `T`.
	const tref phi = parse("ex a all b (a b = 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_T());
}

// --- 3. the dispatcher's arms, and what re-wraps ----------------------------------

TEST_CASE("M7: a ∀ matrix that is a negative tree is answered through its "
	"dual") {
	// The matrix is a negative tree, but the ∀ run is DUALISED before the
	// push, so what the push meets is the conjunction `x·y = 0 ∧
	// x·w = 0`, where `x` only lowers the truth and leaves at block entry
	// with `x := 0`: `T`. Negated back, the run is `F` — as it must be,
	// `x := 0` refuting both disequations.
	const tref phi = parse("all x (xy != 0 || xw != 0).");
	const tref got = anti_prenexed(phi);
	CHECK(!holds(got, tau::wff_all));
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_F());
}

TEST_CASE("M8: a disjunction of positives is squeezed to T") {
	// Not a negative tree — its leaves are positive — and the fast paths
	// are tried before the junction arms: every leaf is a positive
	// equation and none is X-free, so 2b squeezes on TERMS into
	// `{x·y, x′·w}` and the first one-atom clause discharges at `x := 0`.
	// `x` is binate, so it reaches the push.
	const tref phi = parse("ex x (xy = 0 || x'w = 0).");
	const tref got = anti_prenexed(phi);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("M9: the strip hoists the X-free conjunct and the rest resolves") {
	// `v = 0` does not touch `x`, so the strip hoists it outside the block
	// (§6); what is left is M8's disjunction, which 2b resolves to `T`,
	// and a `T` leaves the ∧-join. So the whole formula is `v = 0`.
	//
	// The X-free conjunct is written over a variable OF ITS OWN: one the
	// disjunction also mentions would pin that variable at phase 1 and
	// dissolve the disjunct before any block is pushed.
	const tref phi = parse("ex x (v = 0 && (xy = 0 || x'w = 0)).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(holds_var(got, "v"));
	CHECK(are_nso_equivalent<node_t>(got, parse("v = 0.")));
	CHECK(!holds(got, tau::wff_or));
}

TEST_CASE("M10: a block over a reference is frozen and re-wrapped") {
	// A reference is opaque to every step (§4) and its arguments are
	// terms, so nothing here reads into it and the block comes back
	// wrapped. STRUCTURAL: the equivalence checker does not decide a
	// formula holding an unresolved reference, so that claim is not made
	// here.
	const tref phi = parse("ex x (q(x)).");
	const tref got = anti_prenexed(phi, false);
	CHECK(binder_count(got) == 1);
	CHECK(holds(got, tau::wff_ref));
}

// --- 4. one answer per meaning, not per spelling ----------------------------------

TEST_CASE("M11: both spellings of a disequation give the same node") {
	// The corpus's R22 claim, made here through the whole pipeline:
	// phase 3's `NORMALIZE_OPERATORS` runs before the push, so the two
	// inputs reach phase 4 as one formula and leave it as one node.
	const tref a = anti_prenexed(parse("ex x (x a = 0 && x b != 0)."));
	const tref b = anti_prenexed(parse("ex x (x a = 0 && !(x b = 0))."));
	CHECK(same(a, b));
}

// --- 5. keep mode end to end ------------------------------------------------------

TEST_CASE("M12: a kept block leaves a functional quantifier, resolved later") {
	// `DISCHARGE` under `ctx.keep_functional` keeps the block's chain, SLID
	// to its levels, where the callback allows it. Its piece holds `y` and
	// `w` free in references, so it stays a chain:
	// `∃x. x·q(y) ∪ x′·q(w) = 0` comes back as the one atom
	// `(∀_x x·q(y) ∪ x′·q(w)) = 0`, with no formula binder left. `x` is
	// binate, so it does not leave at block entry.
	//
	// The claims are spelled out rather than taken from `anti_prenexed`:
	// what this case pins is the KEPT shape, under its own callback, and
	// the checker does not read a reference.
	const tref phi = parse("ex x ((q(y) x | q(w) x') = 0).");
	auto keep_all = [](tref) { return true; };
	const tref got = ap::anti_prenex<node_t>(phi, keep_all).value();
	CHECK(holds(got, tau::bf_fall));
	CHECK(binder_count(got) == 0);
	CHECK(invariant_4(got));
	CHECK(no_escape(got, phi));
	CHECK(!holds(got, tau::BDD_ID));
	// Handed back to the default callback, phase 1's
	// `RESOLVE_FUNCTIONAL_PLAIN` resolves the chain, and what is left is
	// the answer the plain run gives directly, `q(y)·q(w) = 0`, binder-free
	// and chain-free.
	const tref plain = ap::anti_prenex<node_t>(phi).value();
	CHECK(ap::anti_prenex<node_t>(got).value() == plain);
	CHECK(binder_count(plain) == 0);
	CHECK(!holds(plain, tau::bf_fall));
	// On a pure term the piece is closed and folds under the same callback:
	// `∃x. x·y ∪ x′·w = 0` comes back `y·w = 0`, which the checker reads.
	const tref pure = parse("ex x (xy | x'w = 0).");
	const tref pg = ap::anti_prenex<node_t>(pure, keep_all).value();
	CHECK(are_nso_equivalent<node_t>(pg, parse("yw = 0.")));
	CHECK(are_nso_equivalent<node_t>(pg, pure));
}

// --- 6. a run under a temporal operator -------------------------------------------

TEST_CASE("M13: a block inside a temporal operator is pushed too") {
	// The pass enters a temporal operator like any other formula node, so
	// the run below one is collected, and its `x`, which only lowers the
	// truth, leaves at block entry with `x := 0`.
	const tref phi = parse("always ex x (xy = 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
}

// --- 7. the seed corpus: single-block inputs of the old module's suite -------------

TEST_CASE("M14: a negative tree under a block is resolved leaf by leaf") {
	// test_antiprenexing.cpp:161 with `x` made binate. Phase 3 spells both
	// disequations as formula negations, so the matrix is an ∨-node all of
	// whose leaves are negated equations — a NEGATIVE TREE (§1), which the
	// dispatcher classifies ahead of the junctions. The fast paths are
	// tried above that classification, so 2a takes it, one clause per
	// negated leaf. RESOLVED.
	const tref phi = parse("ex x (xy != 0 || x'w != 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(!holds_var(got, "x"));
}

TEST_CASE("M15: a conjunction of negated equations is pushed home") {
	// test_antiprenexing.cpp:178 with `x` made binate. A negative tree is
	// an ∨-NODE (§1), so a conjunction of the same literals is not one: it
	// takes the `∧` arm, where neither member is disjunctive — the
	// narrowing settles `x` whole and the leaf answers the clause with
	// `y ≠ 0 ∧ w ≠ 0`, the algebra being atomless.
	const tref phi = parse("ex x (xy != 0 && x'w != 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(!holds_var(got, "x"));
	CHECK(are_nso_equivalent<node_t>(got, parse("!(y = 0) && !(w = 0).")));
}

TEST_CASE("M16: a mixed-sign clause is pushed home") {
	// test_antiprenexing.cpp:189. Both conjuncts mention `x` and neither
	// is disjunctive, so the strip hoists nothing, the narrowing settles
	// `x` whole and the clause goes to the leaf in one piece:
	// `∃x(x·y = 0 ∧ x·w ≠ 0)` is `y′·w ≠ 0`, witnessed by
	// `x := y′·w`.
	const tref phi = parse("ex x (xy = 0 && xw != 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(are_nso_equivalent<node_t>(got, parse("!(y'w = 0).")));
}

TEST_CASE("M17: a contradictory pin folds the whole formula to F") {
	// test_antiprenexing.cpp:276. `x = 0` pins `x` before phase 4 ever
	// sees a block, and the sibling becomes `1 = 0`; the binder is left
	// over a constant, which phase 5 drops.
	const tref phi = parse("ex x (x = 0 && x' = 0).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_F());
}

TEST_CASE("M18: the strip leaves a disjunctive clause, pushed per disjunct") {
	// test_antiprenexing.cpp:340. `z = 0` rides outside the block; what is
	// left is an ∨-node with a POSITIVE leaf, so it is no negative tree
	// and no fast path takes it — 2d pushes each disjunct on its own:
	// `∃x(x·y ≠ 0)` is `y ≠ 0` by 2a, and the conjunction beside it
	// settles `x` and goes to the leaf as `w′·k ≠ 0`.
	const tref phi = parse("ex x (z = 0 && (xy != 0 || (xw = 0 && xk != 0))).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(holds_var(got, "z"));
	CHECK(ap::members<node_t>(got).size() == 2);
	CHECK(are_nso_equivalent<node_t>(got,
		parse("z = 0 && (!(y = 0) || !(w'k = 0)).")));
}

TEST_CASE("M19: a pin eliminates its binder before the push") {
	// test_antiprenexing.cpp:404. Phase 2's deep witness substitutes
	// `x := w`, so no block reaches phase 4 at all.
	const tref phi = parse("ex x (xy = 0 && x = w).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(!holds_var(got, "x"));
	CHECK(holds_var(got, "w"));
}

TEST_CASE("M20: a two-variable clause of one component is pushed home") {
	// test_antiprenexing.cpp:899. `x·y = 0` mentions both variables, so
	// the partition gives ONE component of two; no member of the clause is
	// disjunctive, so the narrowing settles BOTH variables at once and the
	// leaf answers the whole clause. `x := 1, y := 0` satisfies it in any
	// atomless BA, so the answer is `T`.
	const tref phi = parse(
		"ex x ex y xy = 0 && yx = 0 && !(x|y = 0) && !(x = y).");
	const tref got = anti_prenexed(phi);
	CHECK(binder_count(got) == 0);
	CHECK(tau::get(got).equals_T());
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("M21: a ∀ over mixed negative trees is expanded, not swept whole") {
	// Dualised, the run is `∃x` over three trees `¬(x = k) ∨ ¬(s = 0)`,
	// each MIXED (§1): `s` is of `tau`, which the bitvector sweep does not
	// read. EXPAND distributes over them, so the leaf meets `x` and
	// constants alone; `x := 0` satisfies every tree, giving `T`, and
	// negated back the run is `F`.
	const tref phi = parse("all x ((x:bv[8] = { 1 }:bv[8] && a:tau = 0) "
		"|| (x:bv[8] = { 2 }:bv[8] && b:tau = 0) "
		"|| (x:bv[8] = { 3 }:bv[8] && c:tau = 0)).");
	const auto r = ap::anti_prenex<node_t>(phi);
	REQUIRE(!r.has_error());
	CHECK(tau::get(r.value()).equals_F());
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
