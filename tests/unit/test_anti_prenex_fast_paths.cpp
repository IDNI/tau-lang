// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/push/fast_paths.h: §6's sign census, the two
// whole-formula fast paths 2a and 2b, the distribution to the atoms, §3's
// SQUEEZE_POSITIVES behind 2b with its cap, and SQUEEZE_BITS beside them.
// Spec: anti_prenex.md §6 (SIGN_CENSUS, TRY_FAST_PATHS, DISTRIBUTE_TO_ATOMS,
// SQUEEZE_BITS), §3 (SQUEEZE_POSITIVES, SQUEEZES_WITHIN, the result joins), §1
// (the PURE (¬)equation, the SINGLE-ATOM TYPE, the leaf hazard), §7
// (EX_DISTRIBUTES_OVER_NEGATIVES), invariants 1, 6, 7 and 8.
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

#include <algorithm>
#include <chrono>
#include <limits>
#include <string>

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

/// The option `block_squeeze_cap` for the scope of one case, restored on the
/// way out.
struct squeeze_cap_guard {
	const size_t saved = block_squeeze_cap;
	explicit squeeze_cap_guard(size_t v) { block_squeeze_cap = v; }
	~squeeze_cap_guard() { block_squeeze_cap = saved; }
};

/// SQUEEZE_BITS' two knobs for the scope of one case, restored on the way
/// out: every size is taken unless given.
struct bit_squeeze_guard {
	const size_t min = ap::bit_squeeze_min;
	const size_t steps = ap::bit_squeeze_step_max;
	explicit bit_squeeze_guard(size_t m = 0,
		size_t s = ap::bit_squeeze_step_max)
	{
		ap::bit_squeeze_min = m;
		ap::bit_squeeze_step_max = s;
	}
	~bit_squeeze_guard() {
		ap::bit_squeeze_min = min;
		ap::bit_squeeze_step_max = steps;
	}
};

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
TEST_CASE("A4: 2a asks the type table, and a bitvector block refuses it") {
	// `∃` does not distribute over negatives outside the atomless types
	// (invariant 1), and the question is asked before anything is
	// eliminated.
	fixture f = make("ex x (x:bv[8] & a:bv[8] != { 0 }:bv[8] "
		"|| x:bv[8] & w:bv[8] != { 0 }:bv[8]).");
	REQUIRE(!ap::ex_distributes_over_negatives<node_t>(
		ap::types_of<node_t>(f.P)));
	const ap::census k = ap::sign_census<node_t>(f.clause, f.P, 0);
	REQUIRE(k.neg == 2);
	REQUIRE(k.pos == 0);
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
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

TEST_CASE("Q5: the cap reads the length of the list and builds none") {
	// 2³ clauses, and one more in a disjunction with a single equation.
	fixture f = make("ex a ex b ex c ex d ex e ex g "
		"((a = 0 || b = 0) && (c = 0 || d = 0) && (e = 0 || g = 0)).");
	CHECK(ap::squeezes_within<node_t>(f.clause, 8));
	CHECK(!ap::squeezes_within<node_t>(f.clause, 7));
	const tref more = build_wff_or<node_t>(f.clause, eq2("x", "y"));
	CHECK(ap::squeezes_within<node_t>(more, 9));
	CHECK(!ap::squeezes_within<node_t>(more, 8));
	// One equation is one clause, and 0 is no cap.
	CHECK(ap::squeezes_within<node_t>(eq2("x", "y"), 1));
	CHECK(ap::squeezes_within<node_t>(f.clause, 0));
	// 2⁷⁰ clauses, which no count holds.
	trefs many;
	for (size_t i = 0; i < 70; ++i) {
		const std::string n = std::to_string(i);
		many.push_back(build_wff_or<node_t>(eq2(("p" + n).c_str(), "x"),
			eq2(("q" + n).c_str(), "x")));
	}
	CHECK(!ap::squeezes_within<node_t>(tau::build_wff_and(many),
		std::numeric_limits<size_t>::max()));
}

TEST_CASE("B5: 2b declines a list longer than block_squeeze_cap") {
	// Four clauses.
	fixture f = make(
		"ex x ((x a = 0 || x b = 0) && (x' c = 0 || x' d = 0)).");
	{
		const squeeze_cap_guard cap(3);
		CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	}
	for (size_t enough : { size_t(4), size_t(0) }) {
		const squeeze_cap_guard cap(enough);
		const auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
		REQUIRE(got.has_value());
		check_against_source(*got, f);
		check_resolved(*got, f);
	}
}

TEST_CASE("B6: past the cap an end of the block decides a skeleton it satisfies") {
	// Four clauses each: the first holds at x = 0 alone, the second at
	// x = 1 alone, the third at x = y = 0 alone, the last at no end.
	const squeeze_cap_guard cap(3);
	for (const char* holds : {
		"ex x ((x a = 0 || x b = 0) && (x c = 0 || x' d = 0)).",
		"ex x ((x' a = 0 || x' b = 0) && (x' c = 0 || x d = 0)).",
		"ex x ex y ((x a = 0 || y b = 0) && (x c = 0 || y' d = 0))." })
	{
		CAPTURE(holds);
		fixture f = make(holds);
		CHECK(ap::holds_at_an_end<node_t>(f.clause, f.P));
		const auto got = ap::try_fast_paths<node_t>(f.clause, f.P, f.c);
		REQUIRE(got.has_value());
		CHECK(tau::get(*got).equals_T());
	}
	fixture f = make(
		"ex x ((x a = 0 || x b = 0) && (x' c = 0 || x' d = 0)).");
	CHECK(!ap::holds_at_an_end<node_t>(f.clause, f.P));
}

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

// --- SQUEEZE_BITS -----------------------------------------------------------------

TEST_CASE("E1: over a single-atom type the block leaves in one equation") {
	const bit_squeeze_guard all_sizes;
	const char* const formulas[] = {
		"ex x ((x:bv[1] = a:bv[1] || x:bv[1] != b:bv[1]) "
			"&& (x:bv[1] & c:bv[1] = 0 || a:bv[1] != d:bv[1])).",
		"ex x ex y ((x:bv[1] | y:bv[1]) & a:bv[1] = 1 "
			"&& (x:bv[1] & y:bv[1] = 0 || (y:bv[1] = b:bv[1] "
			"&& x:bv[1] != c:bv[1]))).",
		"ex x (x:bv[1] != a:bv[1] && x:bv[1] = b:bv[1]).",
		// x := a′ meets the first.
		"ex x (x:bv[1] != a:bv[1] || x:bv[1] = b:bv[1]).",
		// Of three values over one bit two are equal.
		"ex x (x:bv[1] != a:bv[1] && x:bv[1] != b:bv[1] "
			"&& a:bv[1] != b:bv[1])." };
	for (const char* src : formulas) {
		INFO(std::string(src));
		fixture f = make(src);
		const auto got = ap::squeeze_bits<node_t>(f.clause, f.P, f.c);
		REQUIRE(got.has_value());
		CHECK((is_child<node_t>(*got, tau::bf_eq)
			|| tau::get(*got).equals_T() || tau::get(*got).equals_F()));
		check_against_source(*got, f);
		check_resolved(*got, f);
		CHECK(bv_equivalent(*got, f.quantified));
	}
}

TEST_CASE("E2: what the bit squeeze leaves to the push") {
	const char* const one_bit = "ex x (x:bv[1] = a:bv[1] || x:bv[1] = b:bv[1]).";
	fixture f = make(one_bit);
	// No larger than `bit_squeeze_min`: the default, and the formula's size.
	CHECK(!ap::squeeze_bits<node_t>(f.clause, f.P, f.c).has_value());
	const size_t size = ap::formula_size<node_t>(f.clause);
	{
		const bit_squeeze_guard at(size);
		CHECK(!ap::squeeze_bits<node_t>(f.clause, f.P, f.c).has_value());
	}
	{
		const bit_squeeze_guard below(size - 1);
		CHECK(ap::squeeze_bits<node_t>(f.clause, f.P, f.c).has_value());
	}
	const bit_squeeze_guard all_sizes;
	// Keep mode, whose chain the squeeze would discharge.
	fixture kept = make(one_bit, true);
	CHECK(!ap::squeeze_bits<node_t>(kept.clause, kept.P, kept.c).has_value());
	// Two bits, where `¬(f = 0)` is no equation; an order atom; a binder in
	// the body.
	fixture wide = make("ex x (x:bv[2] = a:bv[2] || x:bv[2] = b:bv[2]).");
	CHECK(!ap::squeeze_bits<node_t>(wide.clause, wide.P, wide.c).has_value());
	fixture unit = make("ex x ex y (x:bv[1] = a:bv[1] || x:bv[1] = y:bv[1]).",
		false, 1);
	REQUIRE(binder_count(unit.clause) == 1);
	CHECK(!ap::squeeze_bits<node_t>(unit.clause, unit.P, unit.c).has_value());
	{
		// No step for the one join.
		const bit_squeeze_guard no_steps(0, 0);
		CHECK(!ap::squeeze_bits<node_t>(f.clause, f.P, f.c).has_value());
	}
	{
		// Past the time limit the check point declines.
		const ap::call_scope past(
			std::chrono::steady_clock::duration::zero());
		CHECK(!ap::squeeze_bits<node_t>(f.clause, f.P, f.c).has_value());
	}
	{
		// An attempt pays for the steps, none of which has been taken for a
		// formula no other case squeezes.
		fixture fresh = make("ex x ((x:bv[1] = p:bv[1] || x:bv[1] != q:bv[1]) "
			"&& (x:bv[1] = r:bv[1] || x:bv[1] != s:bv[1])).");
		auto squeezed = [&fresh] {
			return ap::squeeze_bits<node_t>(fresh.clause, fresh.P,
				fresh.c).has_value();
		};
		{
			const ap::attempt_scope<node_t> attempt(1);
			CHECK(!squeezed());
			CHECK(ap::attempt_ended());
		}
		const ap::attempt_scope<node_t> attempt(1000);
		CHECK(squeezed());
		CHECK(!ap::attempt_ended());
		CHECK(ap::within_attempt(1000) < 1000);
	}
	CHECK(ap::squeeze_bits<node_t>(f.clause, f.P, f.c).has_value());
}

TEST_CASE("E3: a leaf that hides a block variable refuses the bit squeeze") {
	// The subscript `a` comes before `x` in the order, so no slide takes the
	// chain `∀_a (a ∪ x)` past the `x` in its body: it stands as a leaf, and
	// `∀_x` over the term would pass by it.
	const bit_squeeze_guard all_sizes;
	const size_t bit = bv_type_id<node_t>(1);
	auto var = [bit](const char* n) { return tau::build_variable(n, bit); };
	auto bf = [bit](const char* n) { return tau::build_bf_variable(n, bit); };
	const tref chain = tb::build_functional_quantifiers(
		{ { var("a"), tb::all } }, tau::build_bf_or(bf("a"), bf("x")));
	REQUIRE(tau::get(chain).child_is(tau::bf_fall));
	const tref phi = build_wff_or<node_t>(build_bf_eq_0<node_t>(chain),
		build_bf_eq_0<node_t>(tau::build_bf_and(bf("z"), bf("b"))));
	REQUIRE(ap::is_pure_formula<node_t>(phi));
	auto squeezed = [&](const char* x) {
		const ap::block X{ var(x) };
		return ap::squeeze_bits<node_t>(phi, X,
			ap::ctx<node_t>::for_component(X, false)).has_value();
	};
	CHECK(!squeezed("x"));
	// The leaf is a constant to the block `{z}`.
	CHECK(squeezed("z"));
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
