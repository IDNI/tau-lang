// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/push/junctions.h: §6's push over a
// disjunction (2d) and the conjunction's ladder — scope narrowing, the fast
// paths, the consistency check, the witness step, the case witness, the
// shared disjunct and the floor. Spec: anti_prenex.md §6
// (PUSH_OVER_DISJUNCTION, PUSH_OVER_CONJUNCTION, INCIDENCE), §3 (TRY_WITNESS,
// TRY_CASE_WITNESS, the result joins), §7 (ELIMINATE_BLOCK), invariants 1, 3,
// 6, 7 and 8.
//
// The harness is the push suite's: parse `∃P.ψ`, normalise `ψ` the way phases
// 1 and 3 leave it, put it into §1's term representation and hand the block
// to the step under test, which is called DIRECTLY on the prepared clause.
// What is claimed of a result: no free variable ESCAPED, INVARIANT 4, and per
// case the block RESOLVED and the result worked out by hand from the spec —
// the finished formula compared up to ∧/∨ order (`matches_wff_mod_and_or`),
// or equivalence by the solver (`bv_equivalent`) on bitvector content. A
// bound variable is spelled as the parser names it, `b1` the innermost.
//
// EVERY RE-ENTRY of these steps goes through `push_block`, the hub
// (`push/push_block.h`), whose `∨` and `∧` arms are these two steps: a
// junction a step hands back is pushed on under the narrowed block, and only
// what the whole ladder leaves comes back wrapped (invariant 3). The shapes
// below are the ladder's, not one step's.
//
// TYPES: §7's table has no row for an untyped block, so every fixture carries
// typed variables, read off the parsed block through inference.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/push/push_block.h"
#include "anti_prenex/push/junctions.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"
#include "test_anti_prenex_helpers.h"

#include <algorithm>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using th = term_handle<node_t>;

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

/// The formula with every stored BDD spelled out (§3 `FINISH_TERMS`), which
/// is what a result is compared in.
tref finished(tref n) { return th::convert_to_tau_terms(n); }

/// NO FREE VARIABLE ESCAPED: `FV(out) ⊆ FV(in)`.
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

#ifdef TAU_PACK_HAS_BA_BV
/// THE BITVECTOR ORACLE: `a` and `b` agree on every assignment of their free
/// variables, asked of the solver as the unsatisfiability of their
/// exclusive-or.
bool bv_equivalent(tref a, tref b) {
	const tref A = finished(a), B = finished(b);
	const tref differ = tau::build_wff_or(
		tau::build_wff_and(A, tau::build_wff_neg(B)),
		tau::build_wff_and(tau::build_wff_neg(A), B));
	return bv_formula_sat_status<node_t>(differ).value_or(std::nullopt)
		== bv_sat_status::unsat;
}
#endif // TAU_PACK_HAS_BA_BV

/// `case_max` for the scope of one case, restored on the way out. A `ctx`
/// copies the knob at setup, so a fixture made under the guard carries it.
struct case_max_guard {
	const size_t saved = ap::case_max;
	explicit case_max_guard(size_t v) { ap::case_max = v; }
	~case_max_guard() { ap::case_max = saved; }
};

/// A parsed `∃P.ψ` split the way the push's callers hand it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and the body as phase 4 meets
/// it, put into §1's term representation.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed
	ap::block P;
	ap::ctx<node_t> c;
	tref clause = nullptr;       ///< `ψ`, normalised and prepared over `P`
};

fixture make(const char* src, bool keep = false) {
	fixture f;
	f.quantified = parse(src);
	tref n = f.quantified;
	while (is_child_quantifier<node_t>(n)) {
		f.P.push_back(tau::trim_right_sibling(
			ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!f.P.empty());
	f.c = ap::ctx<node_t>::for_component(f.P, keep);
	f.clause = ap::prepare_terms<node_t>(normalised(n));
	return f;
}

/// In KEEP MODE what the step gave back, spelled (§3 `FINISH_TERMS`), so a
/// chain decided at its emission (§7 `DISCHARGE`) and kept in a leaf shows in
/// the tree. @p emitted takes the result BEFORE the spelling.
tref closed(fixture& f, tref r, tref* emitted) {
	if (emitted) *emitted = r;
	if (!f.c.keep_functional) return r;
	return finished(r);
}

/// 2d on the prepared clause.
tref pushed_or(fixture& f, tref* emitted = nullptr) {
	return closed(f, ap::push_over_disjunction<node_t>(f.clause, f.P, f.c),
		emitted);
}

/// The conjunction's ladder on the prepared clause.
tref pushed_and(fixture& f, tref* emitted = nullptr) {
	return closed(f, ap::push_over_conjunction<node_t>(f.clause, f.P, f.c),
		emitted);
}

/// What every pushed block claims: no free variable escaped, invariant 4.
void check_against_source(tref got, const fixture& f) {
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// THE BLOCK IS RESOLVED: no binder came back and no block variable is free
/// in the result.
void check_resolved(tref got, const fixture& f) {
	CHECK(binder_count(got) == 0);
	CHECK(!ap::fv_meets<node_t>(got, f.P));
}

/// `∃P.ψ` re-wrapped whole, AS IT IS — the shape of a block left undecided
/// (invariant 3), which a resolved one is not.
tref rewrapped(const fixture& f) {
	return ap::rewrap<node_t>(f.clause, f.P);
}

/// The conjuncts of `f.clause` that hold the block variable @p v.
trefs conjuncts_of(const fixture& f, tref v) {
	trefs out;
	for (tref m : ap::members<node_t>(f.clause))
		if (ap::fv_meets<node_t>(m, ap::block{ v })) out.push_back(m);
	return out;
}

} // namespace

TEST_SUITE("anti_prenex/junctions") {

// --- 2d -------------------------------------------------------------------------

TEST_CASE("J1: a disjunct that resolves to T decides the join") {
	// `∃x.(x·y = 0)` is `∀_x x·y = 0`, which is `0 = 0`: the first
	// disjunct pushed decides the ∨-join, and the rest are not pushed at
	// all (invariant 7). That laziness is not observable from the outside;
	// the result is.
	fixture f = make("ex x (x y = 0 || x w = 0).");
	REQUIRE(is_child<node_t>(f.clause, tau::wff_or));
	const tref got = pushed_or(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("J2: each disjunct is pushed under the block on its own") {
	// `∃X` is distributed over the disjunction and each disjunct pushed
	// with the block narrowed to itself, which is 2d. `∃x(x·y ≠ 0)` is
	// `y ≠ 0`, by 2a; the conjunction beside it re-enters `push_block`,
	// whose `∧` arm settles `x` and hands the clause to the leaf, giving
	// `a′·b ≠ 0`. Two literals, no binder.
	fixture f = make("ex x (x y != 0 || (x a = 0 && x b != 0)).");
	REQUIRE(is_child<node_t>(f.clause, tau::wff_or));
	REQUIRE(ap::members<node_t>(f.clause).size() == 2);
	const tref got = pushed_or(f);
	check_against_source(got, f);
	check_resolved(got, f);
	REQUIRE(is_child<node_t>(got, tau::wff_or));
	const trefs ms = ap::members<node_t>(got);
	REQUIRE(ms.size() == 2);
	size_t literals = 0;
	for (tref m : ms) if (ap::is_negated_equation<node_t>(m)) ++literals;
	CHECK(literals == 2);
	CHECK(matches_wff_mod_and_or(finished(got), "!(y = 0) || !(a' b = 0)"));
}

// --- scope narrowing: the split ---------------------------------------------------

TEST_CASE("N1: the split pushes each part under its own variables") {
	// `∃x∃y(x·a = 0 ∧ y·b = 0)` is `∃x(x·a = 0) ∧ ∃y(y·b = 0)`: no block
	// variable holds the two conjuncts together, and each part is one
	// atom that discharges to `T`.
	fixture f = make("ex x ex y (x a = 0 && y b = 0).");
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).parts.size() == 2);
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("N2: a part is pushed under its own variables, and an F part "
	"decides the join") {
	// The four `x` conjuncts are one part and `y·b = 0` another. Each is
	// pushed under ITS OWN variables: the `y` part discharges to `T` and
	// drops out of the ∧-join, and the `x` part — a conjunction that
	// settles `x` whole, `y` not being in its block at all — has its
	// positives squeeze to `1`, so §7 answers `F` for it. An `F` conjunct
	// decides its clause at once (invariant 7).
	fixture f = make("ex x ex y (x a = 0 && x' a = 0 && x a' = 0 "
		"&& x' a' = 0 && y b = 0).");
	REQUIRE(f.P.size() == 2);
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).parts.size() == 2);
	const ap::block x{ f.P[0] };
	const tref part = ap::simplified_and_join<node_t>(
		conjuncts_of(f, f.P[0]));
	REQUIRE(tau::get(ap::eliminate_block<node_t>(part, x, f.c)).equals_F());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_F());
}

// --- scope narrowing: the settle move ---------------------------------------------

TEST_CASE("N3: a settled variable leaves through its own sub-block") {
	// `x` touches no disjunctive conjunct, so its scope is final:
	// `∃x∃y(x·y = 0 ∧ D) = ∃y(∃x(x·y = 0) ∧ D)`. The sub-block
	// discharges to `T`, which leaves the ∧-join, and what remains is
	// pushed on under `y` alone: a disjunction of positives, which 2b
	// squeezes on terms and the leaves discharge to `T` at `y := 0`.
	fixture f = make("ex x ex y (x y = 0 && (y a = 0 || y b = 0)).");
	REQUIRE(f.P.size() == 2);
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(ap::members<node_t>(f.clause), f.P);
	REQUIRE(inc.parts.size() == 1);
	REQUIRE(inc.settled.size() == 1);
	REQUIRE(same(inc.settled[0], f.P[0]));
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("N4: a clause whose ∨-nodes settle nothing is pushed home") {
	// `Xs = X`, the degenerate case: the whole conjunction is one clause
	// for §7, which resolves it — so the answer is not the re-wrap.
	fixture f = make("ex x (x y = 0 && x w != 0).");
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(ap::members<node_t>(f.clause), f.P);
	REQUIRE(inc.settled.size() == f.P.size());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(!same(got, rewrapped(f)));
	CHECK(matches_wff_mod_and_or(finished(got), "!(w y' = 0)"));
}

TEST_CASE("N5: in keep mode the settled sub-block is decided at its emission") {
	using quants = tau_term_bdd<node_t>::quants;
	// The callback keeps every chain and records the prefixes it is asked
	// about. A push the tables answer asks no callback, hence the flushes.
	std::vector<quants> asked;
	const ap::keep_functional_fn<node_t> keep_all = [&asked](tref n) {
		quants q = ap::strip_chain<node_t>(n).first;
		if (!q.empty()) asked.push_back(std::move(q));
		return true;
	};
	auto binds = [](const quants& q, tref v) {
		return std::ranges::any_of(q, [v](const auto& yk) {
			return tau::subtree_equals(yk.first, v); });
	};
	// `∃x(x·y = 0)`, settled out of `ex x ex y …`: the inner `y` sits BELOW
	// x's levels, still pending, so `DISCHARGE` quantifies the sub-block at
	// once without asking the callback, and the answer is the plain mode's.
	ap::flush_solver_dependent<node_t>();
	fixture plain = make("ex x ex y (x y = 0 && (y a = 0 || y b = 0)).");
	fixture kept = make("ex x ex y (x y = 0 && (y a = 0 || y b = 0)).",
		true);
	kept.c.kf = keep_all;
	const tref want = pushed_and(plain);
	const tref got = pushed_and(kept);
	CHECK(std::ranges::none_of(asked,
		[&](const quants& q) { return binds(q, kept.P[0]); }));
	check_against_source(got, kept);
	CHECK(!holds(got, tau::bf_fall));
	CHECK(!holds(got, tau::bf_fex));
	CHECK(same(got, want));
	CHECK(tau::get(got).equals_T());
	// The other nesting puts the settled `x` innermost, and its piece holds
	// `y` free in a reference, so the callback keeps the chain: the atom
	// `(∀_x x·q(y)) = 0` rides on as a conjunct of the smaller block, where
	// `y` hides in its leaf (§1 leaf hazard) and the chain stays.
	ap::flush_solver_dependent<node_t>();
	asked.clear();
	fixture rplain = make(
		"ex y ex x ((q(y) x) = 0 && (y a = 0 || y b = 0)).");
	fixture rkept = make(
		"ex y ex x ((q(y) x) = 0 && (y a = 0 || y b = 0)).", true);
	rkept.c.kf = keep_all;
	const tref rwant = pushed_and(rplain);
	tref emitted = nullptr;
	const tref rgot = pushed_and(rkept, &emitted);
	CHECK(std::ranges::any_of(asked,
		[&](const quants& q) { return binds(q, rkept.P[1]); }));
	CHECK(holds(finished(emitted), tau::bf_fall));
	CHECK(holds(rgot, tau::bf_fall));
	CHECK(!holds(rgot, tau::bf_fex));
	CHECK(!same(rgot, rwant));
	CHECK(invariant_4(rgot));
	CHECK(no_escape(finished(rgot), rkept.quantified));
}

// --- the fast paths through the conjunction ---------------------------------------

TEST_CASE("F1: a narrowed clause that settles nothing goes to the fast paths") {
	// Every variable of the block touches a disjunctive conjunct, so
	// neither move of the narrowing fires and 2b takes the clause: the
	// positive skeleton is squeezed on TERMS into four one-atom clauses.
	fixture f = make("ex x ((x a = 0 || x b = 0) && (x c = 0 || x d = 0)).");
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(ap::members<node_t>(f.clause), f.P);
	REQUIRE(inc.parts.size() == 1);
	REQUIRE(inc.settled.empty());
	REQUIRE(ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// the clause `x·(a ∪ c) = 0` is `T` at `x := 0`
	CHECK(tau::get(got).equals_T());
}

// --- the consistency check --------------------------------------------------------

TEST_CASE("F2: an X-free member inside a disjunct keeps the variable "
	"unsettled, and 2a takes the clause") {
	// `(¬(xy = 0) ∨ c = 0)` is no negative tree — `c = 0` is a positive leaf
	// — so `x` is flagged and the settle move does not fire; the census then
	// counts the one top-level positive, one negated leaf and one X-free
	// leaf, which is 2a's shape: the positive rides into the negated leaf's
	// clause, `c = 0` rides along untouched.
	fixture f = make("ex x (x a = 0 && (x y != 0 || c = 0)).");
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(ap::members<node_t>(f.clause), f.P);
	REQUIRE(inc.parts.size() == 1);
	REQUIRE(inc.settled.empty());
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 1);
	CHECK(k.pos == 1);
	CHECK(k.neg == 1);
	CHECK(k.free == 1);
	CHECK(k.other == 0);
	REQUIRE(ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got), "!(a' y = 0) || c = 0"));
}

TEST_CASE("C1: positives with no common zero in the block decide F") {
	// The four positives squeeze to `1`, so `∃x.⋀P` is `F` — joint over
	// every positive and the whole block, which no leaf sees on its own.
	// Neither fast path takes the clause: 2a is refuted by the positives
	// inside the disjunction (`pos > |P|`) and 2b by the negative.
	fixture f = make("ex x (x a = 0 && x' a = 0 && x a' = 0 && x' a' = 0 "
		"&& x e != 0 && (x c = 0 || x d = 0)).");
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(ap::members<node_t>(f.clause), f.P);
	REQUIRE(inc.parts.size() == 1);
	REQUIRE(inc.settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const tref got = pushed_and(f);
	CHECK(tau::get(got).equals_F());
	check_against_source(got, f);
}

// --- the witness step -------------------------------------------------------------

TEST_CASE("W1: a pin at spine level substitutes its variable away") {
	// `x = a` pins `x` strictly, so `∃x∃y.ψ` is `∃y.ψ[x ← a]`: the
	// remaining conjunction re-enters `push_block` under `y` alone, where
	// no cheaper step takes it and the floor expands `a·y = 0 ∨ y·w = 0`
	// into two clauses of literals, each settled and resolved by the leaf.
	// The step is called on a prepared body, so phase 2's deep pass never
	// ran over this pin.
	fixture f = make("ex x ex y (x = a && (x y = 0 || y w = 0) "
		"&& y b != 0).");
	REQUIRE(f.P.size() == 2);
	// Nothing above the witness step takes the clause: both variables sit
	// in the disjunction, 2a is refuted by the positives inside it and 2b
	// by the negative, and the one positive conjunct is consistent.
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	REQUIRE(ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// the cases `a·y = 0` and `y·w = 0` beside `¬(y·b = 0)`
	CHECK(matches_wff_mod_and_or(finished(got),
		"!(a' b = 0) || !(b w' = 0)"));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("W2: a unit the witness step closes is decided") {
	// W1's shape over bv[3], with a unit holding `x`: the pin `x = 1`
	// closes it, and `z = 1` lies between 1 and 1, so the unit is `T` and
	// the block is resolved.
	fixture f = make("ex x ex y (x:bv[3] = { 1 }:bv[3] "
		"&& (x:bv[3] & y:bv[3] = { 0 }:bv[3] "
		"|| y:bv[3] & w:bv[3] = { 0 }:bv[3]) "
		"&& !(y:bv[3] & b:bv[3] = { 0 }:bv[3]) "
		"&& ex z (z:bv[3] <= { 1 }:bv[3] && x:bv[3] <= z:bv[3])).");
	REQUIRE(f.P.size() == 2);
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	REQUIRE(ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	const tref got = pushed_and(f);
	CHECK(bv_equivalent(got, f.quantified));
	check_resolved(got, f);
}
#endif // TAU_PACK_HAS_BA_BV

// --- the case witness -------------------------------------------------------------

TEST_CASE("K1: a guarded assignment is witnessed branch by branch") {
	// `∃x.(D ∧ R) = ⋁ᵢ (dᵢ ∧ R)[x ← tᵢ]` (§3): each branch pins `x`, so
	// each copy is binder-free and the block is gone. The pin becomes its
	// branch's residual, which is `T` for a strict one.
	fixture f = make("ex x (((c = 0 && x = a) || (c' = 0 && x = b)) "
		"&& x y != 0).");
	// The pins sit under the disjunction, where no step above the case
	// witness sees them: `x·y ≠ 0` pins nothing on its own, and it wants
	// `x = 1` where a pin can want `0`, so there is no common choice.
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	REQUIRE(!ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	auto cw = ap::try_case_witness<node_t>(f.P[0], f.clause, f.c);
	REQUIRE(cw.has_value());
	REQUIRE(cw->branches.size() == 2);
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got),
		"(c = 0 && !(a y = 0)) || (c' = 0 && !(b y = 0))"));
}

TEST_CASE("K2: a branch that decides T leaves the later copies unbuilt") {
	// `x = 0` is the smallest branch, and the rest is `T` at `x = 0`: the
	// ∨-join is decided before the second branch is substituted at all.
	// What that laziness saves is not observable; the result is. The rest's
	// `x′·w = 0` wants `x = 1` against the pin: no common choice.
	fixture f = make("ex x ((x = 0 || (c' = 0 && x = b)) "
		"&& (x y = 0 || x' w = 0)).");
	REQUIRE(ap::try_case_witness<node_t>(f.P[0], f.clause,
		f.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("K3: `ctx.case_max` refuses a wider case pin, and the floor "
	"expands") {
	// The knob is read off the component's ctx, which copies it at setup,
	// so the fixture is made under the guard. With no case pin left, and no
	// atom in both signs for the decomposition's census (`c = 0` and
	// `c′ = 0` are different atoms in an atomless type), the floor expands
	// the disjunction: each case holds its branch's pin as a plain conjunct,
	// so `x` settles and the leaf resolves it.
	case_max_guard cap(1);
	fixture f = make("ex x (((c = 0 && x = a) || (c' = 0 && x = b)) "
		"&& x y != 0).");
	REQUIRE(f.c.case_max == 1);
	CHECK(!ap::try_case_witness<node_t>(f.P[0], f.clause,
		f.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// K1's answer, each case witnessed by the leaf
	CHECK(matches_wff_mod_and_or(finished(got),
		"(c = 0 && !(a y = 0)) || (c' = 0 && !(b y = 0))"));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("K5: a unit a branch's pin closes is decided in that branch") {
	// K1's shape over bv[3], with a unit holding `x`: `x = 1` makes it
	// `T` and `x = 2` makes it `F`, so the first branch keeps its guard
	// and the second is gone.
	fixture f = make("ex x (((c:bv[3] = { 0 }:bv[3] && x:bv[3] = "
		"{ 1 }:bv[3]) || (c:bv[3]' = { 0 }:bv[3] && x:bv[3] = "
		"{ 2 }:bv[3])) && x:bv[3] & y:bv[3] = { 0 }:bv[3] "
		"&& ex z (z:bv[3] <= { 1 }:bv[3] && x:bv[3] <= z:bv[3])).");
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	REQUIRE(!ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	auto cw = ap::try_case_witness<node_t>(f.P[0], f.clause, f.c);
	REQUIRE(cw.has_value());
	REQUIRE(cw->branches.size() == 2);
	const tref got = pushed_and(f);
	CHECK(bv_equivalent(got, f.quantified));
	check_resolved(got, f);
	CHECK(bv_equivalent(got, parse("c:bv[3] = { 0 }:bv[3] "
		"&& { 1 }:bv[3] & y:bv[3] = { 0 }:bv[3].")));
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("K4: each case-witness branch reads the clock first") {
	// K1's clause under a limit of zero: no step above the case witness
	// takes it, and its first branch is past the limit (§3), so the input
	// comes back re-wrapped and the call is marked expired.
	fixture f = make("ex x (((c = 0 && x = a) || (c' = 0 && x = b)) "
		"&& x y != 0).");
	const ap::call_scope limit(
		std::chrono::steady_clock::duration::zero());
	const size_t before = ap::taint_count<node_t>();
	CHECK(same(pushed_and(f), rewrapped(f)));
	CHECK(ap::time_limit_expired());
	CHECK(ap::taint_count<node_t>() > before);
}

// --- the inward move ----------------------------------------------------------------

TEST_CASE("M1: a variable in one disjunction of several leaves inside it") {
	// `x` is in the first disjunction alone, where its two negatives
	// compete for it, `y` in all three.
	fixture f = make("ex x ex y (((x a != 0 && x' b != 0) || x y = 0) "
		"&& (y c = 0 || y' d != 0) && (y e != 0 || y' g = 0)).");
	REQUIRE(f.P.size() == 2);
	const trefs cs = ap::members<node_t>(f.clause);
	const auto r = ap::junctions_detail::narrow_to_one_disjunction<node_t>(
		cs, f.P, f.c);
	REQUIRE(r.has_value());
	check_against_source(*r, f);
	check_resolved(*r, f);
}

TEST_CASE("M2: nothing to narrow in one disjunction, or with x in two") {
	fixture one = make("ex x ((x a = 0 || x' b != 0) && x c != 0).");
	CHECK(!ap::junctions_detail::narrow_to_one_disjunction<node_t>(
		ap::members<node_t>(one.clause), one.P, one.c).has_value());
	fixture two = make("ex x ((x a = 0 || x' b != 0) "
		"&& (x c != 0 || x' d = 0)).");
	CHECK(!ap::junctions_detail::narrow_to_one_disjunction<node_t>(
		ap::members<node_t>(two.clause), two.P, two.c).has_value());
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("M3: an open finite case comes back whole, and the move is not made") {
	// `∃x(x·a ≠ 0 ∧ x′·a ≠ 0)` asks for two atoms below `a`: the binder
	// stays, so `x` is left where it was.
	fixture f = make("ex x ex y ((!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & a:bv[2] = { 0 }:bv[2]) "
		"|| x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"&& !(x:bv[2] & d:bv[2] = { 0 }:bv[2])) "
		"&& (y:bv[2] & b:bv[2] = { 0 }:bv[2] "
		"|| !(y:bv[2]' & c:bv[2] = { 0 }:bv[2])) "
		"&& (y:bv[2]' & d:bv[2] = { 0 }:bv[2] "
		"|| !(y:bv[2] & b:bv[2] = { 0 }:bv[2]))).");
	REQUIRE(f.P.size() == 2);
	CHECK(!ap::junctions_detail::narrow_to_one_disjunction<node_t>(
		ap::members<node_t>(f.clause), f.P, f.c).has_value());
	CHECK(bv_equivalent(pushed_and(f), f.quantified));
}
#endif // TAU_PACK_HAS_BA_BV

// --- the shared disjunct ----------------------------------------------------------

TEST_CASE("S1: a disjunct meeting the block that two ∨-conjuncts share is "
	"factored out") {
	// The direct call factors `(x·y = 0 ∨ x·z = 0) ∧ (x·y = 0 ∨ x·w = 0)`
	// into `x·y = 0 ∨ (x·z = 0 ∧ x·w = 0)`. The ladder takes this
	// all-positive clause with 2b first, so `pushed_and` checks 2b's result.
	fixture f = make("ex x ((x y = 0 || x z = 0) && (x y = 0 || x w = 0)).");
	const trefs cs = ap::members<node_t>(f.clause);
	REQUIRE(cs.size() == 2);
	tref d = nullptr;
	for (tref m : ap::members<node_t>(cs[0]))
		if (ap::is_member<node_t>(cs[1], m)) d = m;
	REQUIRE(d != nullptr);
	const std::optional<tref> factored =
		ap::junctions_detail::factor_shared_disjunct<node_t>(cs, f.P);
	REQUIRE(factored.has_value());
	REQUIRE(is_child<node_t>(*factored, tau::wff_or));
	const trefs ms = ap::members<node_t>(*factored);
	REQUIRE(ms.size() == 2);
	CHECK(ap::is_member<node_t>(*factored, d));
	for (tref m : ms)
		if (!same(m, d)) CHECK(ap::members<node_t>(m).size() == 2);
	CHECK(matches_wff_mod_and_or(finished(*factored),
		"b1 y = 0 || (b1 z = 0 && b1 w = 0)"));
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// 2b's squeeze holds `x·(y ∪ z) = 0`, `T` at `x := 0`
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("S2: a shared disjunct free of the block is never the one factored") {
	fixture f = make("ex x ((a = 0 || x z = 0) && (a = 0 || x w = 0)).");
	CHECK(!ap::junctions_detail::factor_shared_disjunct<node_t>(
		ap::members<node_t>(f.clause), f.P).has_value());
	// Shared by fewer conjuncts, the disjunct meeting the block is the one
	// factored out: `(a = 0 ∨ x·v = 0) ∧ (x·y = 0 ∨ …)`, where factoring
	// `a = 0` would have left a disjunction.
	fixture g = make("ex x ((a = 0 || x y = 0 || x z = 0) "
		"&& (a = 0 || x y = 0 || x w = 0) && (a = 0 || x v = 0)).");
	const std::optional<tref> factored =
		ap::junctions_detail::factor_shared_disjunct<node_t>(
			ap::members<node_t>(g.clause), g.P);
	REQUIRE(factored.has_value());
	CHECK(matches_wff_mod_and_or(finished(*factored),
		"(a = 0 || b1 v = 0) "
		"&& (b1 y = 0 || ((a = 0 || b1 z = 0) && (a = 0 || b1 w = 0)))"));
	CHECK(is_child<node_t>(*factored, tau::wff_and));
	CHECK(ap::members<node_t>(*factored).size() == 2);
}

TEST_CASE("S3: a tie in count and size goes to the content-first disjunct, "
	"in every conjunct order") {
	// `x·y = 0` and `x·z = 0` are each shared by two ∨-conjuncts, and either
	// one reaches its count first depending on the order of the conjuncts.
	fixture f = make("ex x ((x y = 0 || a = 0) && (x y = 0 || x z = 0 || "
		"b = 0) && (x z = 0 || c = 0)).");
	trefs cs = ap::members<node_t>(f.clause);
	REQUIRE(cs.size() == 3);
	trefs shared;
	for (tref c : cs)
		if (ap::members<node_t>(c).size() == 3)
			for (tref m : ap::members<node_t>(c))
				if (ap::fv_meets<node_t>(m, f.P)) shared.push_back(m);
	REQUIRE(shared.size() == 2);
	const tref first = tau::subtree_less(shared[0], shared[1])
		? shared[0] : shared[1];
	// The factored ∨-conjunct: `d` beside the conjunction of the residues.
	auto factored_disjunct = [](tref r) -> tref {
		for (tref c : ap::members<node_t>(r)) {
			if (!is_child<node_t>(c, tau::wff_or)) continue;
			const trefs ms = ap::members<node_t>(c);
			if (ms.size() == 2 && is_child<node_t>(ms[1], tau::wff_and))
				return ms[0];
			if (ms.size() == 2 && is_child<node_t>(ms[0], tau::wff_and))
				return ms[1];
		}
		return nullptr;
	};
	std::sort(cs.begin(), cs.end());
	do {
		const std::optional<tref> factored =
			ap::junctions_detail::factor_shared_disjunct<node_t>(cs, f.P);
		REQUIRE(factored.has_value());
		const tref d = factored_disjunct(*factored);
		REQUIRE(d != nullptr);
		CHECK(same(d, first));
	} while (std::next_permutation(cs.begin(), cs.end()));
}

TEST_CASE("S4: the ladder factors a shared disjunct once 2a and 2b decline") {
	// The negative refutes 2b and the positives in the disjunctions refute
	// 2a; no pin and no case pin, so step 6 takes the clause, and the
	// factored disjunction is pushed on, where nothing is shared any more.
	fixture f = make("ex x ((x y = 0 || x z = 0) && (x y = 0 || x w = 0) "
		"&& x v != 0).");
	REQUIRE(ap::incidence<node_t>(ap::members<node_t>(f.clause),
		f.P).settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	REQUIRE(!ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	REQUIRE(!ap::try_case_witness<node_t>(f.P[0], f.clause,
		f.c).has_value());
	REQUIRE(ap::junctions_detail::factor_shared_disjunct<node_t>(
		ap::members<node_t>(f.clause), f.P).has_value());
	fixture g = make("ex x ((x y = 0 || x z = 0) && (x y = 0 || x w = 0) "
		"&& x v != 0).");
	REQUIRE(!ap::try_decompose<node_t>(g.clause, g.P, g.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// `x·y = 0 ∨ (x·z = 0 ∧ x·w = 0)` beside `x·v ≠ 0` gives `y′·v ≠ 0`
	// and `(z ∪ w)′·v ≠ 0`
	CHECK(matches_wff_mod_and_or(finished(got),
		"!(y' v = 0) || !(z' w' v = 0)"));
	CHECK(ap::members<node_t>(finished(got)).size() == 2);
	// the floor alone expands the unfactored clause into three cases
	CHECK(ap::members<node_t>(finished(
		ap::expand<node_t>(g.clause, g.P, g.c))).size() == 3);
}

// --- the floor: the expansion -----------------------------------------------------

TEST_CASE("R1: a conjunction no cheaper step takes is expanded") {
	// `x` sits in a disjunction, so nothing settles; 2a is refuted by the
	// positives in it and 2b by the negative; the positives are
	// consistent; neither disjunct pins `x`, so there is no pin and no
	// case pin; no atom is both-signed, so the decomposition declines. The
	// floor expands the disjunction into two cases, neither dead nor `T`:
	// `x·y = 0 ∧ x·z ≠ 0`, then `x·w = 0 ∧ x·z ≠ 0`; the cases may overlap
	// (§6), and each is a clause of literals that settles and resolves at
	// the leaf.
	fixture f = make("ex x ((x y = 0 || x w = 0) && x z != 0).");
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(ap::members<node_t>(f.clause), f.P);
	REQUIRE(inc.settled.empty());
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	REQUIRE(!ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	REQUIRE(!ap::try_case_witness<node_t>(f.P[0], f.clause,
		f.c).has_value());
	const tref got = pushed_and(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// the cases give `y′·z ≠ 0` and `w′·z ≠ 0`
	CHECK(matches_wff_mod_and_or(finished(got),
		"!(y' z = 0) || !(w' z = 0)"));
}

} // TEST_SUITE
