// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/push/push_block.h: §6's memo wrapper — the
// key canonicalisation and the strip — and the dispatcher that sends a
// formula to the class of step its shape belongs to. Spec: anti_prenex.md §6
// (PUSH_BLOCK, PUSH_BLOCK_UNCACHED), §1 (the ctx table, cache scope), §7
// (what the leaves do with a clause), invariants 3 and 8.
//
// Every case is ONE formula through one harness: parse `∃P.ψ`, normalise `ψ`
// the way phase 1 leaves it, without its SIMPLIFY, put it into §1's term
// representation and push the block into it. What is claimed of every
// result: no free variable ESCAPED, INVARIANT 4, and per case the result
// worked out by hand from the spec — the finished formula compared up to ∧/∨
// order (`matches_tree_mod_and_or`), equivalence by the solver
// (`bv_equivalent`) on bitvector content, or exactly the RE-WRAP; a resolved
// block leaves no binder.
//
// TYPES: §7's table has no row for an untyped block and `method`
// Debug-asserts on one, so every fixture carries typed variables — a parsed
// one through inference, a built one by spelling the type.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/push/push_block.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"
#include "test_anti_prenex_helpers.h"

#include <algorithm>
#include <string>
#include <utility>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using th = term_handle<node_t>;

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

/// A `tau`-typed `variable` node — a block member and an order key — and the
/// `bf` around it, which is what a term holds. §7's table has no row for an
/// untyped block, so a fixture that is built rather than parsed spells the
/// type itself.
tref tvar(const char* name) {
	return tau::build_variable(name, tau_type_id<node_t>());
}
tref tbf(const char* name) {
	return tau::build_bf_variable(name, tau_type_id<node_t>());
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

/// The `l = r` sides of an atom, through no negation.
std::pair<tref, tref> sides(tref atom) {
	const tau& t = tau::get(atom);
	REQUIRE(t.is(tau::wff));
	REQUIRE(t[0].has_child());
	return { tau::trim_right_sibling(t[0].first()),
		tau::trim_right_sibling(t[0].second()) };
}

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

/// A parsed `∃P.ψ` split the way `PUSH_BLOCK`'s callers hand it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and the body as phase 4 meets
/// it, put into §1's term representation.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed
	ap::block P;
	ap::ctx<node_t> c;
	tref clause = nullptr;       ///< `ψ`, normalised and prepared over `P`
};

/// @p vars caps how many binders of the chain become the BLOCK, the rest
/// staying part of the body: a nested binder is a UNIT to the push, and the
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

/// THE HARNESS: `∃P.ψ` pushed as a component's caller pushes it. In KEEP
/// MODE each chain is decided at its emission (§7 `DISCHARGE`).
tref pushed(fixture& f) {
	return ap::push_block<node_t>(f.clause, f.P, f.c);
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

/// `∃P.ψ` re-wrapped whole — what the push gives back for a formula no step
/// reaches (invariant 3). The formula is re-wrapped AS IT IS: the push
/// re-assembles nothing, so a member view taken and joined again would be a
/// different node wherever the prepared atoms sort differently from the plain
/// ones they were built from.
tref rewrapped(const fixture& f) {
	return ap::rewrap<node_t>(f.clause, f.P);
}

} // namespace

TEST_SUITE("anti_prenex/push") {

// --- the wrapper: key canonicalisation ------------------------------------------------

TEST_CASE("P1: a block variable the body does not mention leaves the block") {
	// `X ← X ∩ FV(φ)` (§6): `z` scopes nothing, so it is gone before the
	// key is built and no binder for it can come back. What is left is one
	// atom, which the leaf discharges: `∀_x x = 0` is `0 = 0`.
	fixture f = make("ex x ex z (x = 0).");
	REQUIRE(f.P.size() == 2);
	CHECK(ap::fv_intersect<node_t>(f.clause, f.P).size() == 1);
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("P2: a formula the block does not scope is the same node") {
	// `X ∩ FV(φ) = ∅`: nothing enters the key that `∃X` does not scope,
	// and the formula comes back untouched.
	fixture f = make("ex x (y z = 0).");
	CHECK(ap::push_block<node_t>(f.clause, f.P, f.c) == f.clause);
}

TEST_CASE("P3: a decided formula comes back as itself") {
	// `T` and `F` have no free variables, so they take the narrowing's
	// own exit and never reach the key.
	fixture f = make("ex x (x y = 0).");
	CHECK(ap::push_block<node_t>(_T<node_t>(), f.P, f.c) == _T<node_t>());
	CHECK(ap::push_block<node_t>(_F<node_t>(), f.P, f.c) == _F<node_t>());
}

TEST_CASE("P4: the strip hoists every X-free conjunct outside the block") {
	// `∃X(indep ∧ dep) = indep ∧ ∃X.dep` (§6): `w·z = 0` rides outside,
	// and what is pushed is `∃x. x·y = 0`, which the leaf discharges to
	// `T`. Nothing about the free variables entered the key.
	fixture f = make("ex x (x y = 0 && w z = 0).");
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got), "w z = 0"));
	// `w` and `z` are still free: the strip moves a conjunct, it does not
	// decide it.
	CHECK(holds(got, tau::bf_eq));
	CHECK(get_free_vars<node_t>(finished(got)).size() == 2);
}

TEST_CASE("P5: the key is the wrap node, and the entry is the result") {
	// A formula of its own: the table is GLOBAL, so a formula another case
	// pushed would already have an entry.
	fixture f = make("ex x (x m = 0 && !(x n = 0)).");
	const std::pair<tref, bool> key{ ap::rewrap<node_t>(f.clause, f.P),
		false };
	// The table is a cache: it does not exist in Debug, so the answer is
	// the same either way and only the entry is build-type specific.
	CHECK(ap::find<node_t, ap::table::push_memo>(key) == nullptr);
	const tref got = pushed(f);
	check_against_source(got, f);
	// `∀_x x·m = 0` is `T`, and `∃_x (x·m)′·x·n` is `m′·n`
	CHECK(matches_wff_mod_and_or(finished(got), "!(m' n = 0)"));
#ifdef TAU_CACHE
	const tref* hit = ap::find<node_t, ap::table::push_memo>(key);
	REQUIRE(hit != nullptr);
	CHECK(*hit == got);
#else
	CHECK(ap::find<node_t, ap::table::push_memo>(key) == nullptr);
#endif
}

TEST_CASE("P6: keep_functional is part of the key") {
	// The entry embeds what `DISCHARGE` emitted, and the flag switches
	// that (§1): the same formula under the two flags gives two results —
	// the piece holds `p` free in a reference, so a keeping callback keeps
	// its chain — and, where the table exists, two entries.
	fixture f = make("ex x ((q(p) x) = 0).");
	const std::pair<tref, bool> key{ ap::rewrap<node_t>(f.clause, f.P),
		false };
	const std::pair<tref, bool> kept{ key.first, true };
	auto kc = ap::ctx<node_t>::for_component(f.P, true);
	const ap::keep_functional_fn<node_t> keep_all = [](tref) { return true; };
	kc.kf = keep_all;
	const tref got = ap::push_block<node_t>(f.clause, f.P, f.c);
	const tref kept_got = ap::push_block<node_t>(f.clause, f.P, kc);
	CHECK(!same(kept_got, got));
#ifdef TAU_CACHE
	const tref* hit = ap::find<node_t, ap::table::push_memo>(key);
	const tref* kept_hit = ap::find<node_t, ap::table::push_memo>(kept);
	REQUIRE(hit != nullptr);
	REQUIRE(kept_hit != nullptr);
	CHECK(*hit == got);
	CHECK(*kept_hit == kept_got);
#else
	CHECK(ap::find<node_t, ap::table::push_memo>(key) == nullptr);
	CHECK(ap::find<node_t, ap::table::push_memo>(kept) == nullptr);
#endif
}

// --- the dispatcher: what goes to a leaf ----------------------------------------------

TEST_CASE("P7: an atom is a one-literal clause and resolves") {
	// `∀_x x·y = 0` is `0 = 0`.
	fixture f = make("ex x (x y = 0).");
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("P8: a negated atom is a one-literal clause and resolves") {
	// `¬(x·y = 0)` is what phase 1 leaves of `x·y ≠ 0` (invariant 4), and
	// `∃_x x·y ≠ 0` is `y ≠ 0`.
	fixture f = make("ex x (x y != 0).");
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got), "!(y = 0)"));
}

TEST_CASE("P9: a negative tree is taken by fast path 2a, one clause per leaf") {
	// An ∨-node all of whose leaves are negated equations is ONE conjunct
	// (§1), classified ahead of the disjunction arm. The fast paths are
	// tried above that classification, so 2a takes this one, one clause per
	// negated leaf, and reaches the answer the leaf reaches on the whole
	// tree (§6).
	fixture f = make("ex x (x y != 0 || x w != 0).");
	REQUIRE(ap::is_negative_tree<node_t>(f.clause));
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got), "!(y = 0) || !(w = 0)"));
}

TEST_CASE("P10: a binder unit is a one-unit clause, and freezes") {
	// The unit goes to the leaf (§7). The atomless method has no query to
	// swallow it into, so it freezes the unit, and what comes back is
	// exactly the re-wrap the dispatcher's last line would have built.
	fixture f = make("ex x (ex z (x z = 0)).", false, 1);
	REQUIRE(f.P.size() == 1);
	REQUIRE(is_child_quantifier<node_t>(f.clause));
	const tref got = pushed(f);
	check_against_source(got, f);
	CHECK(same(got, rewrapped(f)));
	CHECK(binder_count(got) == 2);
}

// --- the dispatcher: what goes to a junction's own step -------------------------------

TEST_CASE("P11: a plain clause is pushed home and resolves") {
	// The `∧` arm hands the clause to the conjunction push, whose scope
	// narrowing finds no disjunctive conjunct at all: `Xs = X`, the
	// degenerate case, and the whole clause goes to the leaf in one piece
	// (§6). `∃x(x·y = 0 ∧ x·w ≠ 0)` is `y′·w ≠ 0`, witnessed by
	// `x := y′·w`.
	fixture f = make("ex x (x y = 0 && x w != 0).");
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got), "!(w y' = 0)"));
}

TEST_CASE("P12: a clause holding a positive disjunctive conjunct is squeezed") {
	// `x` touches a disjunctive conjunct, so neither move of the scope
	// narrowing fires and the fast paths are asked on the whole clause.
	// Every leaf is positive and none is X-free, so 2b squeezes on TERMS
	// into `{x(y ∪ w), x(y ∪ z)}`, and each of those one-atom clauses
	// is discharged to `T` at `x := 0`.
	fixture f = make("ex x (x y = 0 && (x w = 0 || x z = 0)).");
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("P13: a clause whose only ∨-member is a negative tree is pushed home") {
	// The negative-tree arm reads the WHOLE formula, not a member of it,
	// so this is a conjunction for the dispatcher. Inside the conjunction
	// push a negative tree is no disjunctive conjunct either (§6): `x`
	// settles, `Xs = X`, and the clause goes to the leaf whole.
	// `∃x(x·y = 0 ∧ (x·w ≠ 0 ∨ x·z ≠ 0))` is `y′w ≠ 0 ∨ y′z ≠ 0`.
	fixture f = make("ex x (x y = 0 && (x w != 0 || x z != 0)).");
	REQUIRE(!ap::is_negative_tree<node_t>(f.clause));
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(matches_wff_mod_and_or(finished(got),
		"!(w y' = 0) || !(y' z = 0)"));
}

TEST_CASE("P14: a clause is stripped, and what is left is pushed home") {
	// The two halves of the wrapper in one formula: `w = 0` rides outside
	// the block, and the dependent clause — P11's, under a block of its
	// own now — settles and is discharged beside it.
	fixture f = make("ex x (x y = 0 && x w != 0 && w = 0).");
	trefs indep, dep;
	for (tref m : ap::members<node_t>(f.clause))
		(ap::fv_meets<node_t>(m, f.P) ? dep : indep).push_back(m);
	REQUIRE(indep.size() == 1);
	REQUIRE(dep.size() == 2);
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// `w = 0` stands beside the discharged half — the strip moves a
	// conjunct, it does not decide it, and the result join reads only the
	// members' top-level interaction (invariant 6), so the two are not
	// folded together although `w = 0` refutes `y′·w ≠ 0`.
	CHECK(ap::members<node_t>(got).size() == 2);
	CHECK(matches_wff_mod_and_or(finished(got), "w = 0 && !(w y' = 0)"));
}

TEST_CASE("P15: a disjunction of positives is taken by 2b, not by 2d") {
	// The fast paths are tried before the junction arms for anything but
	// a conjunction (§6): every leaf here is a positive equation and none
	// is X-free, so 2b squeezes the disjunction on TERMS into `{x·y,
	// x·w}`, and each one-atom clause discharges to `T` at `x := 0`.
	fixture f = make("ex x (x y = 0 || x w = 0).");
	REQUIRE(is_child<node_t>(f.clause, tau::wff_or));
	REQUIRE(ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("P16: a reference re-wraps") {
	// A reference is no atom and no junction: it is pushed as far as it
	// goes, which is nowhere (invariant 3).
	fixture f = make("ex x (q(x)).");
	const tref got = pushed(f);
	check_against_source(got, f);
	CHECK(same(got, rewrapped(f)));
	REQUIRE(binder_count(got) == 1);
	CHECK(same(ap::binder_var<node_t>(got), f.P[0]));
}

TEST_CASE("P17: an order atom is a literal, and comes back re-wrapped") {
	// An order atom is a literal, so it goes to the leaf; no method there
	// reads one, and the freeze gives back exactly the re-wrap the
	// dispatcher's last line would have built. Built by hand: on a `tau`
	// type the construction hooks rewrite `≤` into an equation, and only
	// the parser builds one with the hooks off.
	const ap::block P{ tvar("x") };
	auto c = ap::ctx<node_t>::for_component(P, false);
	const tref plain = order_atom(tbf("x"), tbf("b"));
	const tref clause = ap::prepare_terms<node_t>(plain);
	const tref source = ap::rewrap<node_t>(plain, P);
	REQUIRE(ap::is_literal<node_t>(clause));

	const tref got = ap::push_block<node_t>(clause, P, c);
	CHECK(no_escape(finished(got), source));
	CHECK(invariant_4(got));
	CHECK(same(got, ap::rewrap<node_t>(clause, P)));
}

// --- a narrowed block under the component's order -------------------------------------

TEST_CASE("P18: a sub-block is pushed under the component's full order") {
	// A step may push a block narrower than the component's, and the live
	// order stays the component's whatever the block is — the terms are
	// backed by it. Here `∃x` alone: `x·a = 0` is stripped from `y·b = 0`
	// and discharged, and `y` stays free.
	fixture f = make("ex x ex y (x a = 0 && y b = 0).");
	REQUIRE(f.P.size() == 2);
	const ap::block sub{ f.P[0] };
	const tref got = ap::push_block<node_t>(f.clause, sub, f.c);
	CHECK(invariant_4(got));
	CHECK(matches_tree_mod_and_or(finished(got), tau::build_bf_eq_0(
		tau::build_bf_and(tbf("b"), tau::get(tau::bf, f.P[1])))));
	CHECK(binder_count(got) == 0);
	CHECK(!ap::fv_meets<node_t>(got, sub));
	CHECK(ap::fv_meets<node_t>(got, ap::block{ f.P[1] }));
}

// --- keep mode ------------------------------------------------------------------------

TEST_CASE("P19: keep mode emits the chain, and a closed piece folds") {
	// `DISCHARGE` under `ctx.keep_functional` asks the callback on the
	// block's chain and keeps it SLID to the block's levels. Its piece holds
	// `y` free in a reference, so it stays a chain: the one-literal clause
	// comes back as `(∀_x x·q(y)) = 0`, where the plain run answers `T`.
	const ap::keep_functional_fn<node_t> keep_all = [](tref) { return true; };
	fixture plain = make("ex x ((q(y) x) = 0).");
	fixture kept = make("ex x ((q(y) x) = 0).", true);
	kept.c.kf = keep_all;
	const tref want = pushed(plain);
	const tref got = pushed(kept);
	CHECK(tau::get(want).equals_T());
	REQUIRE(is_child<node_t>(got, tau::bf_eq));
	const auto prefix = ap::strip_chain<node_t>(sides(got).first).first;
	REQUIRE(prefix.size() == 1);
	CHECK(prefix[0].second == tau_term_bdd<node_t>::all);
	CHECK(!same(got, want));
	check_against_source(got, kept);
	CHECK(binder_count(got) == 0);
	// On a pure term the piece is closed and folds: the kept run gives the
	// plain answer, with nothing kept.
	fixture pplain = make("ex x (x y = 0).");
	fixture pkept = make("ex x (x y = 0).", true);
	pkept.c.kf = keep_all;
	const tref pwant = pushed(pplain);
	const tref pgot = pushed(pkept);
	check_against_source(pgot, pkept);
	check_resolved(pgot, pkept);
	CHECK(!holds(pgot, tau::bf_fall));
	CHECK(!holds(pgot, tau::bf_fex));
	CHECK(same(pgot, pwant));
	CHECK(tau::get(pgot).equals_T());
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("P20: a negative tree of a bitvector block goes whole to the leaf") {
	// The one route to the dispatcher's negative-tree arm: fast path 2a is
	// refused for a type whose `∃` does not distribute over negatives, so
	// the tree is handed whole to the leaf. The router gives the pure tree
	// to the finite side, where a flat tree is tier 1 (§7): one condition
	// per literal, `∃_x x·y ≠ 0` and `∃_x x·w ≠ 0`, joined by `∨`.
	fixture f = make(
		"ex x (x:bv[2] & y:bv[2] != { 0 }:bv[2] || x:bv[2] & w:bv[2] != { 0 }:bv[2]).");
	REQUIRE(is_bv_type_family<node_t>(find_ba_type<node_t>(f.P[0])));
	REQUIRE(ap::is_negative_tree<node_t>(f.clause));
	REQUIRE(!ap::ex_distributes_over_negatives<node_t>(
		ap::types_of<node_t>(f.P)));
	CHECK(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const tref got = pushed(f);
	CHECK(bv_equivalent(got, f.quantified));
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(bv_equivalent(got, parse(
		"!(y:bv[2] = { 0 }:bv[2]) || !(w:bv[2] = { 0 }:bv[2]).")));
}

TEST_CASE("P21: a mixed negative tree is pushed per disjunct") {
	// A `tau` literal is of a type the bitvector sweep does not read, so
	// the tree is MIXED (§1) and 2d pushes it per disjunct: the leaf meets
	// `x` and constants alone, and each `tau` literal rides outside.
	fixture f = make("ex x ((x:bv[8] != { 1 }:bv[8] && a:tau != 0) "
		"|| (x:bv[8] != { 2 }:bv[8] && b:tau != 0)).");
	REQUIRE(ap::is_negative_tree<node_t>(f.clause));
	REQUIRE(ap::is_mixed_tree<node_t>(f.clause, f.P));
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const tref got = pushed(f);
	check_against_source(got, f);
	check_resolved(got, f);
	// `x := 0` avoids 1 and 2, so each disjunct leaves its `tau` literal
	CHECK(matches_wff_mod_and_or(finished(got), "!(a = 0) || !(b = 0)"));
	// A whole member free of `x`, beside a nested one: some `x` avoids 1
	// and 2, so the nested member's disjunct is `T`.
	fixture g = make("ex x ((x:bv[8] != { 1 }:bv[8] "
		"&& x:bv[8] != { 2 }:bv[8]) || a:tau != 0).");
	REQUIRE(ap::is_mixed_tree<node_t>(g.clause, g.P));
	REQUIRE(!ap::try_fast_paths<node_t>(g.clause, g.P, g.c).has_value());
	CHECK(tau::get(pushed(g)).equals_T());
}

TEST_CASE("P22: a tree whose X-free literals the sweep reads stays final") {
	// `y` and `z` are of the block's own algebra, so the tree is no mixed
	// one and goes whole to the leaf, exactly as the leaf answers it.
	fixture f = make("ex x ((x:bv[8] != { 1 }:bv[8] "
		"&& y:bv[8] != { 0 }:bv[8]) "
		"|| (x:bv[8] != { 2 }:bv[8] && z:bv[8] != { 0 }:bv[8])).");
	REQUIRE(ap::is_negative_tree<node_t>(f.clause));
	CHECK(!ap::is_mixed_tree<node_t>(f.clause, f.P));
	const tref got = pushed(f);
	check_against_source(got, f);
	CHECK(same(got, ap::eliminate_block<node_t>(f.clause, f.P, f.c)));
}

TEST_CASE("P24: a push that an attempt cannot pay for comes back re-wrapped, "
	"and no table keeps that") {
	// A shape no other case pushes.
	fixture f = make("ex x ((x:bv[3] & a:bv[3] = 0 || x:bv[3] | b:bv[3] = 1) "
		"&& (x:bv[3] & d:bv[3] = 0 || x:bv[3] | e:bv[3] = 1)).");
	const size_t cost = ap::attempt_push_cost
		* ap::formula_size<node_t>(f.clause);
	const size_t taints = ap::taint_count<node_t>();
	{
		const ap::attempt_scope<node_t> attempt(cost);
		CHECK(same(pushed(f), ap::rewrap<node_t>(f.clause, f.P)));
		CHECK(ap::attempt_ended());
	}
	{
		const ap::attempt_scope<node_t> attempt(100 * cost);
		check_resolved(pushed(f), f);
		CHECK(!ap::attempt_ended());
		CHECK(ap::within_attempt(100 * cost) <= 99 * cost);
	}
	CHECK(ap::taint_count<node_t>() == taints);
	const tref got = pushed(f);
	check_resolved(got, f);
	CHECK(bv_equivalent(got, f.quantified));
}

TEST_CASE("P23: a large formula over one bit is pushed as one equation") {
	// Eight disjunctions of a positive and a negated equation, each holding
	// `x`: 2⁸ cases to an expansion. The variables of each sort together, so
	// the diagram of the union stays small.
	std::string src = "ex x (";
	for (char i = 'a'; i < 'i'; ++i) {
		auto v = [i](char c) {
			return std::string{ i, c } + ":bv[1]"; };
		src += (i > 'a' ? " && (x:bv[1] & " : "(x:bv[1] & ") + v('0')
			+ " = " + v('1') + " || x:bv[1] != " + v('2') + " | "
			+ v('3') + ")";
	}
	fixture f = make((src + ").").c_str());
	const size_t saved = std::exchange(ap::bit_squeeze_min,
		ap::formula_size<node_t>(f.clause) - 1);
	const auto squeezed = ap::squeeze_bits<node_t>(f.clause, f.P, f.c);
	const tref got = pushed(f);
	ap::bit_squeeze_min = saved;
	REQUIRE(squeezed.has_value());
	CHECK(same(got, *squeezed));
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(is_child<node_t>(got, tau::bf_eq));
	CHECK(bv_equivalent(got, f.quantified));
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
