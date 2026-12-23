// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/push/fast_paths.h: §6's sign census, the two
// whole-formula fast paths 2a and 2b, the distribution to the atoms, and §3's
// SQUEEZE_POSITIVES behind 2b. Spec: anti_prenex.md §6 (SIGN_CENSUS,
// TRY_FAST_PATHS, DISTRIBUTE_TO_ATOMS), §3 (SQUEEZE_POSITIVES, the result
// joins), §1 (the PURE (¬)equation), §7 (EX_DISTRIBUTES_OVER_NEGATIVES),
// invariants 1, 6, 7 and 8.
//
// The harness is the push suite's: parse `∃P.ψ`, normalise `ψ` the way phases
// 1 and 3 leave it, put it into §1's term representation and hand the block to
// the step under test. What is claimed of a result: no free variable ESCAPED,
// INVARIANT 4, where a fast path fires the block RESOLVED, and the result
// worked out by hand from the spec — the finished formula compared up to ∧/∨
// order (`matches_wff_mod_and_or`), or by the solver (`bv_equivalent`) on
// bitvector content.
//
// A CENSUS case states its COUNTS, which is how the walk's pruning and its
// early abort are read: a count that did NOT happen is the claim. A shape
// whose leaf order must be known is built by hand, since the joins emit a
// parsed formula's members in content order.
//
// TYPES: §7's table has no row for an untyped block, so every built fixture
// spells the type of its variables.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/push/fast_paths.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"
#include "test_anti_prenex_helpers.h"

#include <string>
#include <algorithm>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using tb = tau_term_bdd<node_t>;
using th = term_handle<node_t>;

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

/// A `tau`-typed `variable` node — a block member and an order key — and the
/// `bf` around it, which is what a term holds.
tref tvar(const char* name) {
	return tau::build_variable(name, tau_type_id<node_t>());
}
tref tbf(const char* name) {
	return tau::build_bf_variable(name, tau_type_id<node_t>());
}

/// The `bf` term around a `variable` node — how a block member is written
/// into a term. A variable a binder bound carries that binder's id, so it is
/// not the node a name alone builds.
tref as_bf(tref var) { return tau::get(tau::bf, var); }

/// `a·b = 0` and `¬(a·b = 0)` over two named `tau` variables: the two leaf
/// shapes the census classifies, built where the ORDER of the leaves matters.
tref eq2(const char* a, const char* b) {
	return build_bf_eq_0<node_t>(tau::build_bf_and(tbf(a), tbf(b)));
}
tref neq2(const char* a, const char* b) {
	return build_wff_neg<node_t>(eq2(a, b));
}

/// A real order atom `l ≤ r`. On a non-bitvector type the construction hooks
/// rewrite `≤` into the equation `l·r′ = 0`, so one does not survive
/// construction; the parser builds with the hooks disabled, and this helper
/// reproduces that shape the same way.
tref order_atom(tref l, tref r) {
	use_hooks_guard<node_t> g(false);
	return tau::build_bf_lteq(l, r);
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// Every formula binder of `n`, nested ones included.
size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

/// The formula with every stored BDD spelled out (§3 `FINISH_TERMS`), which
/// is what a result is compared in.
tref finished(tref n) { return th::convert_to_tau_terms(n); }

/// Semantic equality of two terms: equal ROBDDs (leaves opaque), both
/// finished first.
bool same_function(tref a, tref b) {
	return tb::build_bdd(th::convert_to_tau_terms(a))
		== tb::build_bdd(th::convert_to_tau_terms(b));
}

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

/// A parsed `∃P.ψ` split the way the push's callers hand it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and the body as phase 4 meets
/// it, put into §1's term representation.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed
	ap::block P;
	ap::ctx<node_t> c;
	tref clause = nullptr;       ///< `ψ`, normalised and prepared over `P`
};

/// @p vars caps how many binders of the chain become the BLOCK, the rest
/// staying part of the body: a nested binder is a UNIT to the census, and the
/// only way to write one is to leave it in the body.
fixture make(const char* src, bool keep = false, size_t vars = 0) {
	fixture f;
	f.quantified = parse(src);
	tref n = f.quantified;
	while (is_child_quantifier<node_t>(n)
		&& (vars == 0 || f.P.size() < vars))
	{
		f.P.push_back(tau::trim_right_sibling(
			ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!f.P.empty());
	f.c = ap::ctx<node_t>::for_component(f.P, keep);
	f.clause = ap::prepare_terms<node_t>(normalised(n));
	return f;
}

#ifdef TAU_PACK_HAS_BA_BV
/// The bitvector oracle: `a` and `b` agree on every assignment of their free
/// variables, asked as the unsatisfiability of their exclusive-or.
bool bv_equivalent(tref a, tref b) {
	const tref A = finished(a), B = finished(b);
	const tref differ = tau::build_wff_or(
		tau::build_wff_and(A, tau::build_wff_neg(B)),
		tau::build_wff_and(tau::build_wff_neg(A), B));
	return bv_formula_sat_status<node_t>(differ).value_or(std::nullopt)
		== bv_sat_status::unsat;
}
#endif // TAU_PACK_HAS_BA_BV

/// What every result of a fast path claims: no free variable escaped,
/// invariant 4.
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

} // namespace

TEST_SUITE("anti_prenex/fast_paths") {

// --- SIGN_CENSUS ------------------------------------------------------------------

TEST_CASE("S1: one count per X-touching leaf") {
	// `p = 1` is what 2a tolerates here — one top-level positive — so the
	// walk runs to the end and the counts are the whole formula's.
	fixture f = make("ex x (x a = 0 && (x y != 0 || (x w != 0 && x z != 0))).");
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 1);
	CHECK(k.pos == 1);
	CHECK(k.neg == 3);
	CHECK(k.other == 0);
	CHECK(k.free == 0);
}

TEST_CASE("S2: a maximal X-free subtree is counted once and not descended") {
	// `w = 0 ∧ v = 0` is a constant under `∃x`: one count, and the two
	// equations inside it are never classified.
	fixture f = make("ex x (x a = 0 && (x y != 0 || (w = 0 && v = 0))).");
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 1);
	CHECK(k.free == 1);
	CHECK(k.pos == 1);
	CHECK(k.neg == 1);
	CHECK(k.other == 0);
}

TEST_CASE("S3: a leaf reached twice is classified once") {
	const ap::block P{ tvar("x") };
	const tref l = neq2("x", "y");
	// The same literal stands in two places: hash-consing makes the two
	// occurrences ONE node, and the walk classifies it once (§10).
	const tref phi = build_wff_or<node_t>(l,
		build_wff_and<node_t>(l, neq2("x", "w")));
	REQUIRE(ap::members<node_t>(phi).size() == 2);
	const ap::census k = ap::sign_census<node_t>(phi, P, 0);
	CHECK(k.neg == 2);
	CHECK(k.pos == 0);
	CHECK(k.other == 0);
	CHECK(k.free == 0);
}

TEST_CASE("S4: an order atom is `other`, and the walk stops on it") {
	const ap::block P{ tvar("x") };
	// Built by hand, the order atom FIRST: the positive behind it is what
	// the abort leaves unclassified.
	const tref phi = build_wff_or<node_t>(
		order_atom(tbf("x"), tbf("b")), eq2("x", "c"));
	const ap::census k = ap::sign_census<node_t>(phi, P, 0);
	CHECK(k.other == 1);
	CHECK(k.pos == 0);
}

TEST_CASE("S5: a binder unit is `other`, and its body is never entered") {
	// The unit holds two positives; neither is counted, and neither is the
	// positive standing behind the unit.
	fixture f = make("ex x ex y (x y = 0 && x c = 0).", false, 1);
	REQUIRE(is_child_quantifier<node_t>(f.clause));
	const tref positive = build_bf_eq_0<node_t>(
		tau::build_bf_and(as_bf(f.P[0]), tbf("d")));
	const tref phi = build_wff_or<node_t>(f.clause, positive);
	const ap::census k = ap::sign_census<node_t>(phi, f.P, 0);
	CHECK(k.other == 1);
	CHECK(k.pos == 0);
}

TEST_CASE("S6: a reference is `other`, and the walk stops on it") {
	fixture f = make("ex x (q(x)).");
	REQUIRE(is_child<node_t>(f.clause, tau::wff_ref));
	const tref positive = build_bf_eq_0<node_t>(
		tau::build_bf_and(as_bf(f.P[0]), tbf("d")));
	const tref phi = build_wff_or<node_t>(f.clause, positive);
	const ap::census k = ap::sign_census<node_t>(phi, f.P, 0);
	CHECK(k.other == 1);
	CHECK(k.pos == 0);
}

TEST_CASE("S7: a positive past the tolerance, beside a negative, stops the walk") {
	const ap::block P{ tvar("x") };
	// The negative first, then two positives.
	const tref phi = build_wff_and<node_t>(neq2("x", "y"),
		build_wff_and<node_t>(eq2("x", "a"), eq2("x", "b")));
	// `p = 0`: the first positive refutes 2a (it is no top-level literal
	// of a caller's `P`) and 2b (the negative), and the second positive is
	// never classified.
	const ap::census k0 = ap::sign_census<node_t>(phi, P, 0);
	CHECK(k0.neg == 1);
	CHECK(k0.pos == 1);
	// `p = 1` tolerates one, so the walk goes on to the second.
	const ap::census k1 = ap::sign_census<node_t>(phi, P, 1);
	CHECK(k1.neg == 1);
	CHECK(k1.pos == 2);
}

// --- 2a ---------------------------------------------------------------------------

TEST_CASE("A1: 2a distributes the block to every negated leaf") {
	// `∃x(x·a = 0 ∧ (x·y ≠ 0 ∨ (x·w ≠ 0 ∧ x·z ≠ 0)))`: the top-level
	// positive rides into every leaf's clause, the `∀_x x·a = 0` half is
	// emitted once at the top — here it is `0 = 0`, which the and-join
	// drops — and the ∧/∨ skeleton comes back with one condition per
	// negated leaf.
	fixture f = make("ex x (x a = 0 && (x y != 0 || (x w != 0 && x z != 0))).");
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	check_against_source(*got, f);
	check_resolved(*got, f);
	REQUIRE(is_child<node_t>(*got, tau::wff_or));
	const trefs ms = ap::members<node_t>(*got);
	REQUIRE(ms.size() == 2);
	size_t literals = 0, pairs = 0;
	for (tref m : ms) {
		if (ap::is_negated_equation<node_t>(m)) ++literals;
		else if (is_child<node_t>(m, tau::wff_and)
			&& ap::members<node_t>(m).size() == 2) ++pairs;
	}
	CHECK(literals == 1);
	CHECK(pairs == 1);
	// each leaf's clause `x·a = 0 ∧ x·g ≠ 0` leaves `a′·g ≠ 0`
	CHECK(matches_wff_mod_and_or(finished(*got),
		"!(a' y = 0) || (!(a' w = 0) && !(a' z = 0))"));
}

TEST_CASE("A2: 2a on a bare negative tree takes the empty positive set") {
	// No conjunction, so `P` is empty and `⋀P` is `T`: every leaf's clause
	// is the leaf alone.
	fixture f = make("ex x (x y != 0 || x w != 0).");
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	check_against_source(*got, f);
	check_resolved(*got, f);
	CHECK(matches_wff_mod_and_or(finished(*got), "!(y = 0) || !(w = 0)"));
}

TEST_CASE("A3: an inner positive refutes 2a") {
	// `x·y = 0` is one positive more than the top-level literals, so it is
	// no conjunct of every DNF clause and the leaf-wise transform does not
	// hold; 2b is refuted by the negative.
	fixture f = make("ex x (x a = 0 && (x y = 0 || x w != 0)).");
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 1);
	CHECK(k.pos == 2);
	CHECK(k.neg == 1);
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("A4: 2a asks the type table, and a bitvector block refuses two "
	"negatives in one clause") {
	// `∃` does not distribute over a conjunction of negatives outside the
	// atomless types (invariant 1), and the question is asked before
	// anything is eliminated.
	fixture f = make("ex x (x:bv[8] & a:bv[8] != { 0 }:bv[8] "
		"&& x:bv[8]' & w:bv[8] != { 0 }:bv[8]).");
	REQUIRE(!ap::ex_distributes_over_negatives<node_t>(
		ap::types_of<node_t>(f.P)));
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 0);
	REQUIRE(k.neg == 2);
	REQUIRE(k.pos == 0);
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
}

TEST_CASE("A4b: 2a takes a bitvector block where each clause holds one "
	"negative") {
	// Four negatives, one per DNF clause beside the shared `x·c = 0`: there
	// is no conjunction of negatives to distribute over.
	fixture f = make("ex x (x:bv[8] & c:bv[8] = { 0 }:bv[8] "
		"&& (x:bv[8] & a:bv[8] != { 0 }:bv[8] "
		"|| x:bv[8]' & w:bv[8] != { 0 }:bv[8] "
		"|| (d:bv[8] = { 0 }:bv[8] && (x:bv[8]' & u:bv[8] != { 0 }:bv[8] "
		"|| x:bv[8] & v:bv[8] != { 0 }:bv[8])))).");
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	CHECK(bv_equivalent(*got, f.quantified));
	CHECK(no_escape(finished(*got), f.quantified));
	CHECK(invariant_4(*got));
	check_resolved(*got, f);
}

TEST_CASE("A5: an equation not pure relative to the block counts as other") {
	// `x + 1 = 0` holds a block variable under arithmetic, so it is not PURE
	// RELATIVE TO X (§1): the census counts it in `other`, which refutes
	// both fast paths.
	fixture f = make("ex x (x:bv[8] + { 1 }:bv[8] = { 0 }:bv[8] "
		"&& x:bv[8] & y:bv[8] != { 0 }:bv[8]).");
	const trefs ms = ap::members<node_t>(f.clause);
	REQUIRE(ms.size() == 2);
	for (tref m : ms) CHECK(!(is_child<node_t>(m, tau::bf_eq)
		&& ap::is_pure_equation<node_t>(m)));
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 0);
	CHECK(k.pos == 0);
	CHECK(k.neg == 1);
	CHECK(k.other == 1);
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
}
#endif // TAU_PACK_HAS_BA_BV

// --- 2b ---------------------------------------------------------------------------

TEST_CASE("B1: 2b squeezes a positive skeleton on terms") {
	// Four DNF clauses, so four terms and four one-atom clauses.
	fixture f = make("ex x ((x a = 0 || x b = 0) && (x c = 0 || x d = 0)).");
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 0);
	REQUIRE(k.pos == 4);
	REQUIRE(k.neg == 0);
	REQUIRE(k.free == 0);
	REQUIRE(k.other == 0);
	CHECK(ap::squeeze_positives<node_t>(f.clause).size() == 4);
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	check_against_source(*got, f);
	check_resolved(*got, f);
	// every atom is `∀_x x·(g ∪ h) = 0`, i.e. `0 = 0`
	CHECK(tau::get(*got).equals_T());
}

TEST_CASE("B2: a negative or an X-free leaf refutes 2b") {
	fixture f = make("ex x ((x a = 0 || x b = 0) && x c != 0).");
	CHECK(ap::sign_census<node_t>(f.clause, f.P, 0).neg == 1);
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	// The term-level squeeze has no way to carry a formula-level X-free
	// part through the cross product, so one refutes the path.
	fixture g = make("ex x ((x a = 0 || b = 0) && (x c = 0 || x d = 0)).");
	CHECK(ap::sign_census<node_t>(g.clause, g.P, 0).free == 1);
	CHECK(!ap::try_fast_paths<node_t>(g.clause, g.P, g.c).has_value());
}

TEST_CASE("B3: an atom that discharges to T decides the join") {
	// `∃x.(x·a = 0)` is `∀x x·a = 0`, which is `0 = 0`: the first atom of
	// the list decides the ∨-join (invariant 7). That the rest of the list
	// is not eliminated is not observable from the outside; the result is.
	fixture f = make("ex x (x a = 0 || x b = 0).");
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
}

// --- DISTRIBUTE_TO_ATOMS ------------------------------------------------------------

TEST_CASE("D1: an X-free subtree comes back verbatim") {
	fixture f = make("ex x (x a != 0 || (b = 0 && c = 0)).");
	const trefs ms = ap::members<node_t>(f.clause);
	REQUIRE(ms.size() == 2);
	tref neutral = nullptr;
	for (tref m : ms) if (!ap::fv_meets<node_t>(m, f.P)) neutral = m;
	REQUIRE(neutral != nullptr);
	const tref got = ap::distribute_to_atoms<node_t>(f.clause, f.P, f.c,
		trefs{});
	bool kept = false;
	for (tref m : ap::members<node_t>(got)) kept = kept || same(m, neutral);
	CHECK(kept);
	CHECK(binder_count(got) == 0);
	check_against_source(got, f);
	CHECK(matches_wff_mod_and_or(finished(got),
		"!(a = 0) || (b = 0 && c = 0)"));
}

TEST_CASE("D2: a literal that decided folds through the skeleton") {
	// The leaf `x·a = 0` eliminates to `T`, and the ∨-join above it
	// decides the whole skeleton.
	fixture f = make("ex x (x a = 0 || (x y != 0 && x z != 0)).");
	const tref got = ap::distribute_to_atoms<node_t>(f.clause, f.P, f.c,
		trefs{});
	CHECK(tau::get(got).equals_T());
}

// --- SQUEEZE_POSITIVES --------------------------------------------------------------

TEST_CASE("Q1: a conjunction squeezes to the union, a disjunction to the list") {
	// `(a = 0 ∨ b = 0) ∧ c = 0` is `a ∪ c = 0 ∨ b ∪ c = 0`.
	fixture f = make("ex a ex b ex c ((a = 0 || b = 0) && c = 0).");
	const std::vector<trefs> ts = ap::squeeze_positives<node_t>(f.clause);
	REQUIRE(ts.size() == 2);
	REQUIRE(ts[0].size() == 1);
	REQUIRE(ts[1].size() == 1);
	REQUIRE(f.P.size() == 3);
	const tref ac = build_bf_or<node_t>(as_bf(f.P[0]), as_bf(f.P[2]));
	const tref bc = build_bf_or<node_t>(as_bf(f.P[1]), as_bf(f.P[2]));
	CHECK((same_function(ts[0][0], ac) || same_function(ts[0][0], bc)));
	CHECK((same_function(ts[1][0], ac) || same_function(ts[1][0], bc)));
	CHECK(!same_function(ts[0][0], ts[1][0]));
}

TEST_CASE("Q2: a single equation squeezes to its own term") {
	fixture f = make("ex a (a c = 0).");
	const std::vector<trefs> ts = ap::squeeze_positives<node_t>(f.clause);
	REQUIRE(ts.size() == 1);
	REQUIRE(ts[0].size() == 1);
	CHECK(same_function(ts[0][0],
		ap::term_of<node_t>(f.clause)));
}

TEST_CASE("Q3: the list is as long as the skeleton has DNF clauses") {
	// Three binary disjunctions: 2³ clauses, the honest cost of 2b
	// (invariant 8).
	fixture f = make("ex a ex b ex c ex d ex e ex g "
		"((a = 0 || b = 0) && (c = 0 || d = 0) && (e = 0 || g = 0)).");
	CHECK(ap::squeeze_positives<node_t>(f.clause).size() == 8);
}

// --- PROJECT_POSITIVES --------------------------------------------------------------

TEST_CASE("P1: a chain keeps the choices of its open variable alone") {
	// Five conjuncts of two disjuncts: 2⁵ products. Every variable but the
	// free `z` leaves with the last conjunct holding it.
	fixture f = make("ex a ex b ex c ex d ex e ("
		"(a z = 0 || a' = 0) && (a b = 0 || a' b' = 0) "
		"&& (b c = 0 || b' c' = 0) && (c d = 0 || c' d' = 0) "
		"&& (d e = 0 || d' e' z = 0)).");
	REQUIRE(f.P.size() == 5);
	CHECK(ap::squeeze_positives<node_t>(f.clause).size() == 32);
	const auto es = ap::project_positives<node_t>(f.clause, f.P, f.c);
	REQUIRE(es.has_value());
	CHECK(es->size() <= 2);
	for (const trefs& E : *es) for (tref t : E)
		CHECK(!ap::fv_meets<node_t>(t, f.P));
}

TEST_CASE("P2: a disjunct another one lies below is implied and goes") {
	// `a = 0` holds wherever `a ∪ b = 0` does; over the pairs it leaves
	// `a ∪ c` alone.
	fixture f = make("ex a ex b ex c "
		"((a = 0 || (a | b) = 0) && (c | (a b)) = 0).");
	CHECK(ap::squeeze_positives<node_t>(f.clause).size() == 2);
	const auto es = ap::project_positives<node_t>(f.clause, f.P, f.c);
	REQUIRE(es.has_value());
	CHECK(es->size() == 1);
}

TEST_CASE("P3: a union with no zero is dropped, and none left is F") {
	// `a = 0 ∧ a = 1` in every pair.
	fixture f = make("ex a ex b ((a = 0 || (a | b) = 0) "
		"&& (a' = 0 || (a' | b) = 0)).");
	const auto es = ap::project_positives<node_t>(f.clause, f.P, f.c);
	REQUIRE(es.has_value());
	CHECK(es->empty());
}

TEST_CASE("P6: a product nested below a disjunction is pruned as it is built") {
	// `Q`, four clauses over three variables, stands below a disjunction in
	// each of four conjuncts: 82⁴ products, of which few are not implied.
	const std::string Q = "((d = 0 || (d ^ e) = 0 || g = 0) "
		"&& (d' = 0 || (d ^ e) = 0 || g = 0) "
		"&& (d' = 0 || g' = 0 || (d ^ e) = 0) "
		"&& (g' = 0 || d = 0 || (d ^ e) = 0))";
	fixture f = make(("ex a ex b ex d ex e ex g ((a = 0 && b' = 0) || ("
		"(a = 0 || " + Q + ") && (a' = 0 || " + Q + ") "
		"&& (b' = 0 || " + Q + ") && (b = 0 || a = 0 || " + Q
		+ "))).").c_str());
	REQUIRE(f.P.size() == 5);
	const auto es = ap::project_positives<node_t>(f.clause, f.P, f.c);
	REQUIRE(es.has_value());
	CHECK(es->size() <= 8);
	CHECK(tau::get(ap::push_block<node_t>(f.clause, f.P, f.c)).equals_T());
}

TEST_CASE("P7: a list no pruning keeps short is left to the ladder") {
	// Nine pairs of independent equations below a disjunction: 2⁹ unions,
	// none implied by another. The witness, a = p, is no constant.
	std::string quantified = "ex z ex w ", pairs;
	for (size_t i = 0; i < 9; ++i) {
		const std::string n = std::to_string(i);
		quantified += "ex a" + n + " ex b" + n + " ";
		pairs += (i ? " && ((" : "((") + ("a" + n + " ^ p" + n)
			+ ") = 0 || (b" + n + " ^ q" + n + ") = 0)";
	}
	fixture f = make((quantified + "(((z ^ r) = 0 || (" + pairs
		+ ")) && ((z ^ w s) = 0 || (z ^ w' s') = 0)).").c_str());
	CHECK(!ap::project_positives<node_t>(f.clause, f.P, f.c).has_value());
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	CHECK(tau::get(ap::push_block<node_t>(f.clause, f.P, f.c)).equals_T());
}

TEST_CASE("P8: a constant witness is found before anything is multiplied") {
	auto witness = [](const char* sample) {
		fixture f = make(sample);
		const bool found = ap::fast_paths_detail::has_constant_witness<
			node_t>(f.clause, f.P);
		// Never claimed where the block is not T.
		CHECK((!found || tau::get(ap::push_block<node_t>(
			f.clause, f.P, f.c)).equals_T()));
		return found;
	};
	// x = 0, x = 1, and one variable each way.
	CHECK(witness("ex x ((x a = 0 || x' b = 0) && (x c = 0 || x' d = 0))."));
	CHECK(witness("ex x ((x' a = 0 || x = 0) && (x' c = 0 || (x a) = 0))."));
	CHECK(witness("ex x ex y ((x a = 0 || y = 0) && y' b = 0)."));
	CHECK(witness("ex x ex y ((x ^ y') = 0 && (x a = 0 || y b = 0))."));
	// A witness that is no constant, and no witness.
	CHECK(!witness("ex x ((x ^ a) = 0 || (x ^ b) = 0)."));
	CHECK(!witness("ex x (x a = 0 && x' b = 0)."));
	CHECK(!witness("ex x ex y ((x | y) = 0 && (x' = 0 || y' = 0))."));
	// Eighteen conjuncts, 2¹⁸ unions.
	std::string many;
	for (size_t i = 0; i < 18; ++i) {
		const std::string n = std::to_string(i);
		many += (i ? " && (x a" : "(x a") + n + " = 0 || x' b" + n
			+ " = 0)";
	}
	CHECK(witness(("ex x (" + many + ").").c_str()));
	// Ten variables, past the eight that see every choice.
	std::string ten = "ex x0 ", all = "x0 = 0";
	for (size_t i = 1; i < 10; ++i) {
		const std::string n = std::to_string(i);
		ten += "ex x" + n + " ";
		all += " && (x" + n + " a" + n + ") = 0";
	}
	CHECK(witness((ten + "(" + all + ").").c_str()));
}

TEST_CASE("P9: the sampled choices tell apart only what is not implied") {
	// Implied: x a ≤ x a | x' b, x a b ≤ x a, and every union itself.
	fixture f = make("ex x ((x a) = 0 && ((x a) | (x' b)) = 0 "
		"&& (x a b) = 0 && (x ^ a) = 0).");
	using unions = ap::fast_paths_detail::live_unions<node_t>;
	using bdd = tau_term_bdd<node_t>;
	unions u{ f.P, f.c, true, {}, {} };
	std::vector<unions::disjunct> h;
	for (tref m : ap::members<node_t>(f.clause)) h.push_back({
		bdd::build_bdd(ap::term_of<node_t>(m, ap::regime::backed)) });
	REQUIRE(h.size() == 4);
	size_t told = 0;
	for (const auto& a : h) for (const auto& b : h) {
		const bool implied = bdd::bdd_and(a[0], bdd::bdd_not(b[0]))
			== bdd::F;
		CHECK(!(implied && u.told_apart(a, b)));
		told += !implied && u.told_apart(a, b);
	}
	CHECK(told > 0);
}

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("P5: 2b declines a type of points, which has no union") {
	// `w = x ∨ w = y` over an order: `w + x` is no element of it.
	fixture f = make("ex w (w:qlt = x:qlt || w:qlt = y:qlt).");
	REQUIRE(ap::sign_census<node_t>(f.clause, f.P, 0).pos == 2);
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	CHECK(tau::get(ap::push_block<node_t>(f.clause, f.P, f.c)).equals_T());
	// 2a is `∃` over `∨` alone here, any type.
	fixture g = make("ex w (!(w:qlt = x:qlt) || !(w:qlt = y:qlt)).");
	CHECK(tau::get(ap::push_block<node_t>(g.clause, g.P, g.c)).equals_T());
}
#endif // TAU_PACK_HAS_BA_QLT

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("P10: a closed block over one bit is one term") {
	using ap::fast_paths_detail::one_bit_truth;
	auto truth = [](const char* sample) {
		fixture f = make(sample);
		const auto t = one_bit_truth<node_t>(f.clause, f.P, f.c);
		if (t) {
			const tref r = ap::push_block<node_t>(f.clause, f.P, f.c);
			CHECK((*t ? tau::get(r).equals_T() : tau::get(r).equals_F()));
		}
		return t;
	};
	// x = y ∨ x = z ∨ y = z holds of some bits, and its three opposites of
	// none, though any two of them do.
	CHECK(truth("ex x ex y ex z ((x:bv[1] ^ y:bv[1]) = 0 "
		"&& ((x:bv[1] ^ z:bv[1]) = 0 || (y:bv[1] ^ z:bv[1]') = 0)).")
			== std::optional<bool>(true));
	CHECK(truth("ex x ex y ex z ((x:bv[1] ^ y:bv[1]') = 0 "
		"&& (x:bv[1] ^ z:bv[1]') = 0 && (y:bv[1] ^ z:bv[1]') = 0).")
			== std::optional<bool>(false));
	CHECK(truth("ex x ex y (((x:bv[1] = 0 && y:bv[1] = 0) "
		"|| (x:bv[1]' = 0 && y:bv[1]' = 0)) && (x:bv[1] ^ y:bv[1]') = 0).")
			== std::optional<bool>(false));
	// A parameter, more than one bit, and an algebra with more elements:
	// x = 0 ∨ x' = 0 is no x x' = 0 there.
	CHECK(!truth("ex x ((x:bv[1] = 0 || a:bv[1] = 0) && x:bv[1]' = 0)."));
	CHECK(!truth("ex x ((x:bv[2] = { 0 }:bv[2] || x:bv[2]' = { 0 }:bv[2]) "
		"&& (x:bv[2] ^ { 1 }:bv[2]) = { 0 }:bv[2])."));
	CHECK(!truth("ex x ((x:sbf = 0 || x:sbf' = 0) && x:sbf = 0)."));
}

TEST_CASE("P4: the projected disjuncts are the block") {
	fixture f = make("ex x ex y ex w ("
		"(x:bv[2] & a:bv[2] = { 0 }:bv[2] || x:bv[2]' & y:bv[2] = { 0 }:bv[2]) "
		"&& (y:bv[2] ^ b:bv[2] = { 0 }:bv[2] "
			"|| y:bv[2] | w:bv[2] = { 3 }:bv[2]) "
		"&& (w:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"|| w:bv[2]' | x:bv[2] = { 3 }:bv[2])).");
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	CHECK(bv_equivalent(*got, f.quantified));
	check_resolved(*got, f);
}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_BV
/// `(x ∪ a = 0 ∨ x ∪ b = 0) ∧ y ∪ c = 0`, `x` over bv[2] and `y` over
/// bv[4]: `∃x∃y` of it is `(a = 0 ∨ b = 0) ∧ c = 0`.
const char* const two_widths = "ex x ex y ((x:bv[2] | a:bv[2] = { 0 }:bv[2] "
	"|| x:bv[2] | b:bv[2] = { 0 }:bv[2]) "
	"&& y:bv[4] | c:bv[4] = { 0 }:bv[4]).";

TEST_CASE("Q4: terms of two value types never unite") {
	// Two DNF clauses, each one union per type: `x ∪ a` or `x ∪ b` over
	// bv[2], and `y ∪ c` over bv[4].
	fixture f = make(two_widths);
	const std::vector<trefs> ts = ap::squeeze_positives<node_t>(f.clause);
	REQUIRE(ts.size() == 2);
	for (const trefs& E : ts) {
		REQUIRE(E.size() == 2);
		const size_t two = find_ba_type<node_t>(E[0])
			== bv_type_id<node_t>(2) ? 0 : 1;
		CHECK(find_ba_type<node_t>(E[two]) == bv_type_id<node_t>(2));
		CHECK(find_ba_type<node_t>(E[1 - two]) == bv_type_id<node_t>(4));
		CHECK(get_free_vars<node_t>(E[two]).size() == 2);
		CHECK(get_free_vars<node_t>(E[1 - two]).size() == 2);
	}
}

TEST_CASE("B4: 2b over two value types eliminates one atom per type") {
	fixture f = make(two_widths);
	auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
	REQUIRE(got.has_value());
	CHECK(bv_equivalent(*got, f.quantified));
	CHECK(bv_equivalent(*got, parse("(a:bv[2] = { 0 }:bv[2] "
		"|| b:bv[2] = { 0 }:bv[2]) && c:bv[4] = { 0 }:bv[4].")));
	CHECK(no_escape(finished(*got), f.quantified));
	CHECK(invariant_4(*got));
	check_resolved(*got, f);
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
