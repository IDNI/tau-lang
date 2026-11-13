// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/push/expand.h: §6's FOLD_DECIDED and
// EXPAND, the floor of the conjunction's ladder, and FOLD_SMALL_UNITS at its
// re-wraps. Spec: anti_prenex.md §6 (FOLD_DECIDED, EXPAND, the small-unit
// fold), §1 (`prio`), §3 (the result joins), invariant 7.
//
// The harness is the junctions suite's: parse `∃P.ψ`, normalise `ψ` the way
// phases 1 and 3 leave it — no SIMPLIFY, so a shape phase 1 would fold still
// reaches the step — put it into §1's term representation and call the step
// DIRECTLY on the prepared clause. What is claimed of a result: EQUIVALENT to
// `∃P.ψ` (`are_nso_equivalent` on the finished formula), no free variable
// ESCAPED, INVARIANT 4, and per case the block RESOLVED or the binders left.
//
// FOLD_DECIDED fires only in a BA with constants beyond 0 and 1: over those
// two alone a constant residual forces a constant term, which SIMPLIFY_ATOM
// folds already. Its positive cases run over `sbf`, whose constants parse as
// `{A}:sbf` — which is why this suite is built over the `tau` pack of BAs,
// the one that carries `sbf`.
//
// EXPAND's surviving-binder exit belongs to the finite method (§7 type
// table), so its cases run over `bv` in a pack that carries it, and a `bv`
// result is checked by the solver on the exclusive-or with its source.
//
// A case naming `L`<n> shares its input with that case of
// tests/unit/test_anti_prenex_layer5.cpp.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "normalizer.h"
#include "anti_prenex/push/push_block.h"
#include "anti_prenex/push/expand.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"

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

/// Does `n` hold a BA constant once its terms are spelled out?
bool has_constant(tref n) {
	return holds(th::convert_to_tau_terms(n), tau::ba_constant);
}

/// A member of `n` content-equal to `m`?
bool has_member(tref n, tref m) {
	for (tref c : ap::members<node_t>(n)) if (same(c, m)) return true;
	return false;
}

/// The formula with every stored BDD spelled out, which is what the oracle
/// reads.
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

/// A parsed `∃P.ψ` split the way the push's callers hand it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and the body as phase 4 meets
/// it, put into §1's term representation.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed, the oracle's reference
	ap::block P;
	ap::ctx<node_t> c;
	tref clause = nullptr;       ///< `ψ`, normalised and prepared over `P`
};

/// `ψ` as PHASE 4 meets it: in NNF, with `f ≠ 0` spelled `¬(f = 0)` (phases 1
/// and 3, §3).
tref normalised(tref body) {
	return ap::normalize_operators<node_t>(
		ap::to_canonically_factored_nnf<node_t>(body));
}

fixture make(const char* src) {
	// The engine behind `sbf`'s constants is set up before one is parsed;
	// the call is idempotent.
	bdd_init<Bool>();
	fixture f;
	f.quantified = parse(src);
	tref n = f.quantified;
	while (is_child_quantifier<node_t>(n)) {
		f.P.push_back(tau::trim_right_sibling(
			ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!f.P.empty());
	f.c = ap::ctx<node_t>::for_component(f.P, false);
	f.clause = ap::prepare_terms<node_t>(normalised(n));
	return f;
}

/// A formula as phase 4 meets it, no block split off.
tref prepared(const char* src) {
	bdd_init<Bool>();
	return ap::prepare_terms<node_t>(normalised(parse(src)));
}

/// EXPAND on the prepared clause.
tref expanded(fixture& f) {
	return ap::expand<node_t>(f.clause, f.P, f.c);
}

/// FOLD_DECIDED on the prepared clause's conjunct list.
std::optional<trefs> folded(fixture& f) {
	return ap::fold_decided<node_t>(ap::members<node_t>(f.clause), f.P,
		f.c);
}

/// What every pushed block claims: equivalent to `∃P.ψ`, no free variable
/// escaped, invariant 4.
void check_against_source(tref got, const fixture& f) {
	CHECK(are_nso_equivalent<node_t>(finished(got), f.quantified));
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// THE BLOCK IS RESOLVED: no binder came back and no block variable is free
/// in the result.
void check_resolved(tref got, const fixture& f) {
	CHECK(binder_count(got) == 0);
	CHECK(!ap::fv_meets<node_t>(got, f.P));
}

/// The clause's disjunctive conjuncts, in member order.
trefs disjunctive(const fixture& f) {
	trefs out;
	for (tref m : ap::members<node_t>(f.clause))
		if (is_child<node_t>(m, tau::wff_or)) out.push_back(m);
	return out;
}

#ifdef TAU_PACK_HAS_BA_BV
/// THE BV ORACLE: `a` and `b` agree on every assignment of their free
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

/// A knob of options.h for the scope of one case, restored on the way out.
struct knob_guard {
	size_t& knob;
	const size_t saved;
	knob_guard(size_t& knob, size_t v) : knob(knob), saved(knob) {
		knob = v;
	}
	~knob_guard() { knob = saved; }
};

} // namespace


TEST_SUITE("anti_prenex/expand") {

// --- FOLD_DECIDED -------------------------------------------------------------------

TEST_CASE("FD1: an equation without a block variable, a unit and a reference "
	"are kept") {
	// `a = 0` holds no block variable, so there is nothing to probe; `x·y
	// = 0` is probed, and its cofactors' product `0·y` is no nonzero
	// constant; the unit and the reference are opaque. The list comes back
	// as it went in.
	fixture f = make("ex x (xy = 0 && a = 0 && q(x) "
		"&& (ex z (xz = 0 && zw != 0))).");
	const trefs C = ap::members<node_t>(f.clause);
	REQUIRE(C.size() == 4);
	REQUIRE(std::ranges::count_if(C, is_child_quantifier<node_t>) == 1);
	REQUIRE(std::ranges::count_if(C, [](tref m) {
		return is_child<node_t>(m, tau::wff_ref); }) == 1);
	REQUIRE(std::ranges::count_if(C, [&f](tref m) {
		return is_child<node_t>(m, tau::bf_eq)
			&& !ap::fv_meets<node_t>(m, f.P); }) == 1);
	const auto got = ap::fold_decided<node_t>(C, f.P, f.c);
	REQUIRE(got.has_value());
	REQUIRE(got->size() == C.size());
	for (size_t i = 0; i < C.size(); ++i) CHECK(same((*got)[i], C[i]));
}

TEST_CASE("FD2: a positive equation whose residual is a nonzero constant makes "
	"the list F") {
	// `f = x′·A ∪ x·B` has the cofactors `A` and `B` on `x`, and `f = 0`
	// forces `A·B = 0` whatever `x` is. `A·B` is a nonzero constant of
	// `sbf`, so the atom is `F`, and so is the list.
	fixture f = make("ex x (((x' & {A}:sbf) | (x & {B}:sbf)) = 0 "
		"&& x & y != 0).");
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	REQUIRE(ap::members<node_t>(f.clause).size() == 2);
	CHECK(!folded(f).has_value());
}

TEST_CASE("FD3: a negated equation proven F rides out as T") {
	fixture f = make("ex x (((x' & {A}:sbf) | (x & {B}:sbf)) != 0 "
		"&& x & y != 0).");
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	REQUIRE(ap::members<node_t>(f.clause).size() == 2);
	const auto got = folded(f);
	REQUIRE(got.has_value());
	REQUIRE(got->size() == 1);
	CHECK(!has_constant((*got)[0]));
	CHECK(has_member(f.clause, (*got)[0]));
}

TEST_CASE("FD4: a negative tree folds literal-wise") {
	// A two-literal tree whose decided literal is `T` is `T`, and dropped.
	fixture f = make("ex x ((((x' & {A}:sbf) | (x & {B}:sbf)) != 0 "
		"|| x & y != 0) && x & z != 0).");
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	REQUIRE(disjunctive(f).size() == 1);
	REQUIRE(ap::is_negative_tree<node_t>(disjunctive(f)[0]));
	const auto got = folded(f);
	REQUIRE(got.has_value());
	REQUIRE(got->size() == 1);
	CHECK(ap::is_negated_equation<node_t>((*got)[0]));
	CHECK(has_member(f.clause, (*got)[0]));
	// A decided literal under an inner ∧ leaves the tree's other material:
	// `(¬(f = 0) ∧ ¬(x·z = 0)) ∨ ¬(x·y = 0)` keeps the two other atoms.
	fixture g = make("ex x (((((x' & {A}:sbf) | (x & {B}:sbf)) != 0 "
		"&& x & z != 0) || x & y != 0) && x & w != 0).");
	const trefs ts = disjunctive(g);
	REQUIRE(ts.size() == 1);
	REQUIRE(ap::is_negative_tree<node_t>(ts[0]));
	REQUIRE(!ap::is_flat_tree<node_t>(ts[0]));
	REQUIRE(ap::atoms<node_t>(ts[0]).size() == 3);
	const auto kept = ap::fold_decided<node_t>(ap::members<node_t>(g.clause),
		g.P, g.c);
	REQUIRE(kept.has_value());
	REQUIRE(kept->size() == 2);
	tref t = nullptr;
	for (tref m : *kept) if (is_child<node_t>(m, tau::wff_or)) t = m;
	REQUIRE(t != nullptr);
	CHECK(ap::is_flat_tree<node_t>(t));
	const trefs after = ap::atoms<node_t>(t);
	CHECK(after.size() == 2);
	for (tref a : after) {
		CHECK(ap::has_atom<node_t>(ts[0], a));
		CHECK(!has_constant(a));
	}
}

TEST_CASE("FD5: the probe variable is the innermost block variable") {
	// `f = y′·(A ∪ x·B′) ∪ y·B` under `X = (x, y)`. On `y` the cofactors
	// are `A ∪ x·B′` and `B`, whose product is the constant `A·B`; on `x`
	// they are `y′·A ∪ y·B` and `y′·(A ∪ B′) ∪ y·B`, whose product
	// `y′·A ∪ y·B` is no constant. `y`, the innermost, has the higher prio
	// and is the one probed, so the atom is `F`.
	fixture f = make("ex x ex y (((y' & ({A}:sbf | (x & ({B}:sbf)'))) "
		"| (y & {B}:sbf)) = 0).");
	REQUIRE(f.P.size() == 2);
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	CHECK(!folded(f).has_value());
	// Under the block `(x)` alone the probe is on `x`: its product is no
	// constant, but NONZERO, its leaves meeting in `A·B`, so the atom is `F`.
	CHECK(!ap::fold_decided<node_t>(ap::members<node_t>(f.clause),
		ap::block{ f.P[0] }, f.c).has_value());
}

TEST_CASE("FD6: an open probe sweeps a residual the leaf product cannot see") {
	// `x ∪ Q′ = 0` with `Q = (r(a) ∪ s(a))·r(a)′·s(a)′·t(a)`: the
	// cofactors on `x` are `Q′` and `1`, so the residual is the one leaf
	// `Q′`. The node test sweeps `Q` to `0`, the residual is the nonzero
	// constant `1`, and the atom is `F`.
	fixture f = make("ex x ((x | (((r(a) | s(a)) & r(a)' & s(a)' "
		"& t(a))')) = 0).");
	REQUIRE(ap::members<node_t>(f.clause).size() == 1);
	CHECK(!folded(f).has_value());
}

// --- EXPAND -------------------------------------------------------------------------

TEST_CASE("X1: L17's clause resolves through two cases") {
	// `E = ¬(x·z = 0)` and `D = x·y = 0 ∨ x·w = 0`. Each case is a
	// conjunction of literals, so `x` settles and the leaf takes it.
	fixture f = make("ex x ((xy = 0 || xw = 0) && xz != 0).");
	const tref got = expanded(f);
	check_against_source(got, f);
	check_resolved(got, f);
}

TEST_CASE("X2: the cases need not be exclusive — a later case carries no "
	"complement of an earlier member") {
	// L19's clause with `a` for `v`. `a = 0` and `x·y = 0` have one size,
	// and the chain puts the X-free `a = 0` first: its case is
	// `a = 0 ∧ ∃x(x·k ≠ 0)`, and the second case is built without
	// `¬(a = 0)`, since `∃x` distributes over the cases' `∨` whether they
	// overlap or not.
	fixture f = make("ex x ((xy = 0 || a = 0) && xk != 0).");
	REQUIRE(disjunctive(f).size() == 1);
	const trefs ds = ap::members<node_t>(disjunctive(f)[0]);
	REQUIRE(ds.size() == 2);
	// The names put the X-free member first in the content order.
	REQUIRE(!ap::fv_meets<node_t>(ds[0], f.P));
	const tref got = expanded(f);
	check_against_source(got, f);
	check_resolved(got, f);
	REQUIRE(is_child<node_t>(got, tau::wff_or));
	const tref complement = ap::complement_of<node_t>(ds[0]);
	CHECK(std::ranges::none_of(ap::members<node_t>(got),
		[complement](tref m) {
			return same(m, complement) || has_member(m, complement);
		}));
}

TEST_CASE("X3: a dead case builds no copy") {
	// Unsimplified by the fixture, `x·z = 0` sits in `D` beside the
	// conjunct `¬(x·z = 0)`: its case meets its complement in the ∧-join
	// and dies unbuilt. The result is the second case's alone,
	// `∃x(x·a = 0 ∧ x·z ≠ 0)`.
	fixture f = make("ex x ((xz = 0 || xa = 0) && xz != 0).");
	REQUIRE(disjunctive(f).size() == 1);
	const trefs ds = ap::members<node_t>(disjunctive(f)[0]);
	REQUIRE(ds.size() == 2);
	// The names put `x·z = 0` first in the content order.
	REQUIRE(has_member(f.clause, ap::complement_of<node_t>(ds[0])));
	const tref got = expanded(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(ap::is_negated_equation<node_t>(got));
}

TEST_CASE("X4: a member proven T makes D T") {
	// `D = ¬(f = 0) ∨ x·y = 0` with FD2's `f`. Every member is folded
	// before any case, and `¬(f = 0)` folds to `T`, so `ψ` is `E` alone:
	// one push of `¬(x·z = 0)`, `z ≠ 0`, and no case is built.
	fixture f = make("ex x ((((x' & {A}:sbf) | (x & {B}:sbf)) != 0 "
		"|| x & y = 0) && x & z != 0).");
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	REQUIRE(disjunctive(f).size() == 1);
	const tref got = expanded(f);
	check_against_source(got, f);
	check_resolved(got, f);
	CHECK(ap::is_negated_equation<node_t>(got));
}

TEST_CASE("X5: a case that decides T leaves the later cases unbuilt") {
	// `x = 0` pins `x`, so its case comes first, and `∃x(x = 0 ∧ x·z = 0)`
	// is `T`: the ∨-join is decided and `¬(x·w = 0)` is never built.
	fixture f = make("ex x ((x = 0 || xw != 0) && xz = 0).");
	REQUIRE(disjunctive(f).size() == 1);
	REQUIRE(ap::members<node_t>(disjunctive(f)[0]).size() == 2);
	const tref got = expanded(f);
	check_against_source(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("X5b: the inner expansion through the floor decides T at its first "
	"case") {
	// The two disjunctions tie on prio and member count, so content order
	// picks `D = x·y = 0 ∨ x·w = 0`. Its members tie on every part of the
	// case key, each a residual `0` on `x` and no pin, so content order
	// pushes `x·y = 0` first: `x·y = 0 ∧ (x·z = 0 ∨ ¬(x·m = 0))`, which no
	// cheaper step takes, back to the floor. There both members charge no
	// bits, so the lighter `x·z = 0` goes first and gives
	// `∃x(x·y = 0 ∧ x·z = 0)`, `T` at `x := 0`, which decides the inner
	// ∨-join and then the outer one: two of the four members built.
	fixture f = make("ex x ((xy = 0 || xw = 0) && (xz = 0 || xm != 0)).");
	const trefs S = disjunctive(f);
	REQUIRE(S.size() == 2);
	auto all_positive = [](tref d) {
		return std::ranges::all_of(ap::members<node_t>(d), [](tref m) {
			return is_child<node_t>(m, tau::bf_eq); });
	};
	const tref D = all_positive(S[0]) ? S[0] : S[1];
	const tref other = D == S[0] ? S[1] : S[0];
	REQUIRE(all_positive(D));
	REQUIRE(!all_positive(other));
	// The names give the content order that picks `D`.
	REQUIRE(tau::subtree_less(D, other));
	const tref got = expanded(f);
	check_against_source(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("X6: every member of the disjunct is expanded, and the block "
	"resolves") {
	// L18's clause: the floor builds one case per member of the disjunct
	// it takes, each re-entering the ladder, and every case resolves.
	fixture f = make("ex x ((xy = 0 || xw = 0) && !(xz = 0) "
		"&& (xz = 0 || xk = 0)).");
	const tref got = expanded(f);
	check_against_source(got, f);
	check_resolved(got, f);
}

TEST_CASE("X7: members that are conjunctions of mixed literals give cases "
	"that resolve") {
	// Each case is a conjunction of literals, so its variable settles and
	// the case resolves.
	fixture f = make("ex x (((xa != 0 && xb = 0) "
		"|| (xc != 0 && xd = 0 && xe = 0)) && xf != 0).");
	REQUIRE(disjunctive(f).size() == 1);
	REQUIRE(ap::members<node_t>(disjunctive(f)[0]).size() == 2);
	const tref got = expanded(f);
	check_against_source(got, f);
	check_resolved(got, f);
}

TEST_CASE("X8: each case reads the clock first") {
	// X1's clause under a limit of zero: the first case is past it (§3), so
	// the input comes back re-wrapped and the call is marked expired.
	fixture f = make("ex x ((xy = 0 || xw = 0) && xz != 0).");
	const ap::call_scope limit(
		std::chrono::steady_clock::duration::zero());
	const size_t before = ap::taint_count<node_t>();
	CHECK(same(expanded(f), ap::rewrap<node_t>(f.clause, f.P)));
	CHECK(ap::time_limit_expired());
	CHECK(ap::taint_count<node_t>() > before);
}

// --- the surviving-binder exit --------------------------------------------------------

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("X9: a finite case that leaves the block variable bound stops the "
	"expansion") {
	// `D = x·y = 0 ∨ (x·w = 0 ∧ x·v = 0)`. No member pins `x` and every
	// equation has the residual `0` on it, so the lighter `x·y = 0` goes
	// first. Its case `x·y = 0 ∧ ¬(x·a = 0) ∧ ¬(x′·b = 0)` is a tier-2 query
	// open in `y, a, b`, neither valid (`a = 0`) nor unsatisfiable
	// (`y = 0`, `x = a = 1`, `b = 2`), so it re-wraps over `x`. The
	// expansion stops there, untainted, and its input comes back re-wrapped.
	fixture f = make("ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"|| (x:bv[2] & w:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2] & v:bv[2] = { 0 }:bv[2])) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2])).");
	REQUIRE(disjunctive(f).size() == 1);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	CHECK(same(got, ap::rewrap<node_t>(f.clause, f.P)));
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(!ap::time_limit_expired());
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("X10: a stopped inner expansion stops the enclosing one") {
	// X9's clause with a second disjunctive conjunct `x·z = 0 ∨ x·m = 0`.
	// The outer case `x·y = 0` keeps it, so its push reaches the floor
	// again. The inner case `x·z = 0` adds one positive to X9's open query,
	// which stays open, so the inner expansion re-wraps its whole input:
	// a unit binding `x`, on which the outer expansion stops in turn.
	fixture f = make("ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"|| (x:bv[2] & w:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2] & v:bv[2] = { 0 }:bv[2])) "
		"&& (x:bv[2] & z:bv[2] = { 0 }:bv[2] "
		"|| x:bv[2] & m:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2])).");
	REQUIRE(disjunctive(f).size() == 2);
	// The outer case as the floor builds it: its push is the inner
	// expansion's re-wrap of it.
	fixture g = make("ex x (x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"&& (x:bv[2] & z:bv[2] = { 0 }:bv[2] "
		"|| x:bv[2] & m:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2])).");
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	CHECK(same(got, ap::rewrap<node_t>(f.clause, f.P)));
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(same(ap::push_block<node_t>(g.clause, g.P, g.c),
		ap::rewrap<node_t>(g.clause, g.P)));
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("X11: a finite expansion whose cases all eliminate is unchanged") {
	// Each case holds one negative, so tier 1 eliminates `x` in each and
	// no case leaves a binder: both are built and joined.
	fixture f = make("ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"|| (x:bv[2] & w:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2] & v:bv[2] = { 0 }:bv[2])) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2])).");
	REQUIRE(disjunctive(f).size() == 1);
	const tref got = expanded(f);
	check_resolved(got, f);
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(invariant_4(got));
	REQUIRE(is_child<node_t>(got, tau::wff_or));
	CHECK(ap::members<node_t>(got).size() == 2);
}

#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("X12: an atomless case that keeps a binder does not stop the "
	"expansion") {
	// `D = ∃z(x·z = 0 ∧ z·w ≠ 0) ∨ (x·u = 0 ∧ x·v = 0 ∧ x·w ≠ 0)`. The
	// atomless method freezes a unit with its component (§7), so the unit's
	// case comes back a unit over `x`; the exit is the finite method's
	// alone, so both cases are built and joined, the other one eliminated.
	fixture f = make("ex x (((ex z (x:sbf & z:sbf = 0 "
		"&& z:sbf & w:sbf != 0)) "
		"|| (x:sbf & u:sbf = 0 && x:sbf & v:sbf = 0 "
		"&& x:sbf & w:sbf != 0)) && x:sbf & a:sbf != 0).");
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	REQUIRE(disjunctive(f).size() == 1);
	const tref got = expanded(f);
	check_against_source(got, f);
	REQUIRE(is_child<node_t>(got, tau::wff_or));
	const trefs ms = ap::members<node_t>(got);
	REQUIRE(ms.size() == 2);
	CHECK(std::ranges::count_if(ms, [&f](tref m) {
		return is_child_quantifier<node_t>(m)
			&& same(ap::binder_var<node_t>(m), f.P[0]); }) == 1);
	CHECK(std::ranges::count_if(ms, [&f](tref m) {
		return binder_count(m) == 0 && !ap::fv_meets<node_t>(m, f.P);
	}) == 1);
}

// --- the case budget ------------------------------------------------------------------
// Every case starts cold: a push_memo hit spends no case, so a warm table
// would hide cases from the count.

#ifdef TAU_PACK_HAS_BA_BV
/// X11's clause: two live cases, each a conjunction of literals that tier 1
/// eliminates without a nested expansion.
const char* const two_cases = "ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
	"|| (x:bv[2] & w:bv[2] = { 0 }:bv[2] "
	"&& x:bv[2] & v:bv[2] = { 0 }:bv[2])) "
	"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2])).";

/// Two disjunctive conjuncts: each outer case keeps the other one, so its
/// push reaches the floor again, and the nested expansions add their cases.
const char* const nested_cases = "ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
	"|| x:bv[2] & w:bv[2] = { 0 }:bv[2]) "
	"&& (x:bv[2] & z:bv[2] = { 0 }:bv[2] "
	"|| x:bv[2] & m:bv[2] = { 0 }:bv[2]) "
	"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2])).";

TEST_CASE("B1: a finite expansion past the case budget re-wraps its input, "
	"tainted") {
	// The re-wrap is open in `y`, `w`, `v` and `a`, so nothing decides it.
	fixture f = make(two_cases);
	REQUIRE(!get_free_vars<node_t>(ap::rewrap<node_t>(f.clause, f.P))
		.empty());
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, 1);
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	CHECK(same(got, ap::rewrap<node_t>(f.clause, f.P)));
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(ap::taint_count<node_t>() > before);
	CHECK(!ap::time_limit_expired());
}

TEST_CASE("B2: a dead case spends no budget") {
	// X3's clause over `bv[2]`: the case `x·z = 0` meets its complement and
	// dies, so the one live case fits a budget of one.
	fixture f = make("ex x ((x:bv[2] & z:bv[2] = { 0 }:bv[2] "
		"|| x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & z:bv[2] = { 0 }:bv[2])).");
	REQUIRE(disjunctive(f).size() == 1);
	REQUIRE(ap::members<node_t>(disjunctive(f)[0]).size() == 2);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, 1);
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	check_resolved(got, f);
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("B3: nested finite expansions share one budget, and the outermost "
	"one opens it afresh") {
	fixture f = make(nested_cases);
	REQUIRE(disjunctive(f).size() == 2);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	SUBCASE("each expansion alone fits two cases, all of them together not") {
		ap::flush_solver_dependent<node_t>();
		knob_guard g(ap::expand_case_max, 2);
		const size_t before = ap::taint_count<node_t>();
		const tref got = expanded(f);
		CHECK(same(got, ap::rewrap<node_t>(f.clause, f.P)));
		CHECK(bv_equivalent(got, f.quantified));
		CHECK(ap::taint_count<node_t>() > before);
	}
	SUBCASE("the whole expansion spends six cases") {
		// Two outer cases and two inner ones under each.
		ap::flush_solver_dependent<node_t>();
		knob_guard g(ap::expand_case_max, 5);
		CHECK(same(expanded(f), ap::rewrap<node_t>(f.clause, f.P)));
	}
	SUBCASE("two outermost expansions of one call each spend the whole "
		"budget") {
		knob_guard g(ap::expand_case_max, 6);
		const size_t before = ap::taint_count<node_t>();
		for (int run = 0; run < 2; ++run) {
			ap::flush_solver_dependent<node_t>();
			const tref got = expanded(f);
			check_resolved(got, f);
			CHECK(bv_equivalent(got, f.quantified));
		}
		CHECK(ap::taint_count<node_t>() == before);
	}
}

TEST_CASE("B6: a closed re-wrap past the case budget is decided, untainted") {
	// B1's clause with every variable bound: the first live case is past a
	// budget of zero, and the closed re-wrap is decided, `T` at `x = a = 1`,
	// `y = 0`.
	fixture f = make("ex x ex y ex w ex v ex a ((x:bv[2] & y:bv[2] = "
		"{ 0 }:bv[2] || (x:bv[2] & w:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2] & v:bv[2] = { 0 }:bv[2])) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2])).");
	REQUIRE(get_free_vars<node_t>(ap::rewrap<node_t>(f.clause, f.P))
		.empty());
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, 0);
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	CHECK(tau::get(got).equals_T());
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("B7: a budget exit whose fold leaves no block variable returns the "
	"folded formula, untainted") {
	// The trivial unit holds the last use of `x`; folding it to `T` empties
	// the disjunction, and what is left is `a = 0`.
	fixture f = make("ex x ((y:bv[2] = { 0 }:bv[2] "
		"|| (ex u (u:bv[2] = x:bv[2] & z:bv[2]))) "
		"&& a:bv[2] = { 0 }:bv[2]).");
	REQUIRE(binder_count(f.clause) == 1);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, 0);
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	CHECK(same(got, prepared("a:bv[2] = { 0 }:bv[2].")));
	CHECK(ap::taint_count<node_t>() == before);
}

TEST_CASE("B4: a finite expansion within the budget is unchanged") {
	fixture f = make(two_cases);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	const size_t before = ap::taint_count<node_t>();
	const tref unbudgeted = expanded(f);
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, 2);
	const tref got = expanded(f);
	CHECK(same(got, unbudgeted));
	check_resolved(got, f);
	CHECK(ap::taint_count<node_t>() == before);
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("B5: a non-finite expansion neither spends nor stops on the case "
	"budget") {
	// X5b's clause, whose type takes no finite method: its nested expansion
	// runs under a budget of zero.
	fixture f = make("ex x ((xy = 0 || xw = 0) "
		"&& (xz = 0 || xm != 0)).");
	REQUIRE(disjunctive(f).size() == 2);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, 0);
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	check_against_source(got, f);
	CHECK(tau::get(got).equals_T());
	CHECK(ap::taint_count<node_t>() == before);
}

// --- the case order -------------------------------------------------------------------
// A budget of one live case in a finite open block shows the order: the first
// case pushed decides `T`, or the second one is past the budget and the input
// comes back re-wrapped, tainted.

#ifdef TAU_PACK_HAS_BA_BV
/// EXPAND from a cold table under a budget of @p cases live cases;
/// @p tainted tells whether it tainted.
tref expanded_within(fixture& f, size_t cases, bool& tainted) {
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	knob_guard g(ap::expand_case_max, cases);
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	tainted = ap::taint_count<node_t>() != before;
	return got;
}

/// The one member of the clause's one disjunctive conjunct @p pick takes.
template <typename Pick>
tref the_member(const fixture& f, Pick pick) {
	const trefs S = disjunctive(f);
	REQUIRE(S.size() == 1);
	tref out = nullptr;
	for (tref m : ap::members<node_t>(S[0])) if (pick(m)) {
		REQUIRE(out == nullptr);
		out = m;
	}
	REQUIRE(out != nullptr);
	return out;
}

size_t size_of(tref n) { return ap::formula_size<node_t>(n); }

TEST_CASE("O1: a larger member that keeps more values goes before a smaller, "
	"tighter one") {
	// `x < 2` keeps 2 of the 16 values of `x`: three bits, a weight of eight
	// times its size. The disequations charge none, so the larger member
	// goes first, and its case is `T`: four disequations leave a value.
	fixture f = make("ex x ((x:bv[4] < { 2 }:bv[4] "
		"|| (x:bv[4] != y:bv[4] && x:bv[4] != z:bv[4])) "
		"&& x:bv[4] != w:bv[4] && x:bv[4] != v:bv[4]).");
	const tref bound = the_member(f, ap::is_order_atom<node_t>);
	const tref wide = the_member(f, [](tref m) {
		return is_child<node_t>(m, tau::wff_and); });
	REQUIRE(size_of(bound) < size_of(wide));
	bool tainted = true;
	CHECK(tau::get(expanded_within(f, 1, tainted)).equals_T());
	CHECK(!tainted);
}

TEST_CASE("O2: a member that pins a block variable goes first") {
	// `x = w′` pins `x`, and its case `w′ ≠ w ∧ w′·w ≠ 3` is `T`; the
	// smaller and lighter `x·y = 0` pins nothing and charges no bits.
	fixture f = make("ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"|| (x:bv[2] = w:bv[2]' "
		"&& !(x:bv[2] & w:bv[2] = { 3 }:bv[2]))) && x:bv[2] != w:bv[2]).");
	const tref pin = the_member(f, [](tref m) {
		return is_child<node_t>(m, tau::wff_and); });
	const tref other = the_member(f, [](tref m) {
		return !is_child<node_t>(m, tau::wff_and); });
	REQUIRE(size_of(other) < size_of(pin));
	bool tainted = true;
	CHECK(tau::get(expanded_within(f, 1, tainted)).equals_T());
	CHECK(!tainted);
}

TEST_CASE("O3: a guarded member goes after an unguarded one in an open "
	"block") {
	// `a = 0` is free of `x`, so the first member's case is never `T`
	// alone, although it is the smaller and the lighter one: its weight
	// counts `x ≠ u` alone.
	fixture f = make("ex x (((x:bv[4] != u:bv[4] && a:bv[4] = { 0 }:bv[4]) "
		"|| (x:bv[4] != y:bv[4] && x:bv[4] != z:bv[4])) "
		"&& x:bv[4] != w:bv[4]).");
	const tref guarded = the_member(f, [&f](tref m) {
		return std::ranges::any_of(ap::members<node_t>(m), [&f](tref l) {
			return !ap::fv_meets<node_t>(l, f.P); });
	});
	const tref loose = the_member(f, [&f](tref m) {
		return std::ranges::all_of(ap::members<node_t>(m), [&f](tref l) {
			return ap::fv_meets<node_t>(l, f.P); });
	});
	REQUIRE(size_of(guarded) < size_of(loose));
	bool tainted = true;
	CHECK(tau::get(expanded_within(f, 1, tainted)).equals_T());
	CHECK(!tainted);
}

TEST_CASE("O4: the constant bounds of one variable are counted once") {
	// `x < 8 ∧ x < 9 ∧ x < 10` leaves 8 of 16 values, one bit for the three
	// bounds together: a weight of twice their summed size, `2·c`.
	// `x·y = z` charges three bits, `8·m`; charged one bit each, the bounds
	// would weigh `8·c`, behind it.
	fixture f = make("ex x ((x:bv[4] & y:bv[4] = z:bv[4] "
		"|| (x:bv[4] < { 8 }:bv[4] && x:bv[4] < { 9 }:bv[4] "
		"&& x:bv[4] < { 10 }:bv[4])) && x:bv[4] != w:bv[4]).");
	const tref bounds = the_member(f, [](tref m) {
		return is_child<node_t>(m, tau::wff_and); });
	const tref other = the_member(f, [](tref m) {
		return !is_child<node_t>(m, tau::wff_and); });
	REQUIRE(ap::members<node_t>(bounds).size() == 3);
	size_t c = 0;
	for (tref l : ap::members<node_t>(bounds)) c += size_of(l);
	const size_t m = size_of(other);
	REQUIRE(m < size_of(bounds));
	REQUIRE(2 * c < 8 * m);
	REQUIRE(m < c);
	bool tainted = true;
	CHECK(tau::get(expanded_within(f, 1, tainted)).equals_T());
	CHECK(!tainted);
}

TEST_CASE("O5: a member proven T by the fold returns with no case pushed") {
	// FD2's shape over `bv[2]`: `f = x′·3 ∪ x·1` has the residual `1`, so
	// `¬(f = 0)` folds to `T` and `ψ` is `E` alone, pushed under a budget of
	// no case at all.
	fixture f = make("ex x ((((x:bv[2]' & { 3 }:bv[2]) "
		"| (x:bv[2] & { 1 }:bv[2])) != { 0 }:bv[2] "
		"|| x:bv[2] & y:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & z:bv[2] = { 0 }:bv[2])).");
	const tref decided = the_member(f, ap::is_negated_equation<node_t>);
	const auto dc = ap::fold_decided<node_t>(
		ap::members<node_t>(decided), f.P, f.c);
	REQUIRE(dc.has_value());
	REQUIRE(dc->empty());
	bool tainted = true;
	const tref got = expanded_within(f, 0, tainted);
	check_resolved(got, f);
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(!tainted);
}

TEST_CASE("O6: a sure binder goes last when another member is unguarded") {
	// `x·y` leaves `x` unreadable, and nothing takes it: the smaller
	// member's case would keep its binder and stop the expansion. The other
	// member's case is `T`.
	fixture f = make("ex x ((!(x:bv[2] * y:bv[2] = z:bv[2]) "
		"|| (x:bv[2] != u:bv[2] && x:bv[2] != v:bv[2])) "
		"&& x:bv[2] != w:bv[2]).");
	const tref binder = the_member(f, [](tref m) {
		return holds(m, tau::bf_mul); });
	const tref other = the_member(f, [](tref m) {
		return !holds(m, tau::bf_mul); });
	REQUIRE(size_of(binder) < size_of(other));
	bool tainted = true;
	CHECK(tau::get(expanded_within(f, 1, tainted)).equals_T());
	CHECK(!tainted);
}

TEST_CASE("O7: a sure binder goes first when every other member is "
	"guarded") {
	// No case is `T` alone, so the binder's case goes first although it is
	// the heavier one, and its surviving binder stops the expansion,
	// untainted, before the budget is spent.
	fixture f = make("ex x (((!(x:bv[2] * y:bv[2] = z:bv[2]) "
		"&& x:bv[2] != v:bv[2] && a:bv[2] = { 0 }:bv[2]) "
		"|| (x:bv[2] != u:bv[2] && b:bv[2] = { 0 }:bv[2])) "
		"&& x:bv[2] != w:bv[2]).");
	const tref binder = the_member(f, [](tref m) {
		return holds(m, tau::bf_mul); });
	const tref other = the_member(f, [](tref m) {
		return !holds(m, tau::bf_mul); });
	REQUIRE(size_of(other) < size_of(binder));
	bool tainted = true;
	const tref got = expanded_within(f, 1, tainted);
	CHECK(same(got, ap::rewrap<node_t>(f.clause, f.P)));
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(!tainted);
}

TEST_CASE("O8: one walk per literal finds the block variables outside every "
	"range term") {
	// The block sorted, and what one walk of the clause finds, once each.
	auto sorted_block = [](const fixture& f) {
		ap::block xs = f.P;
		std::ranges::sort(xs, tau::subtree_less);
		return xs;
	};
	auto outside = [&](const fixture& f) {
		trefs out;
		ap::expand_detail::outside_range_terms<node_t>(f.clause,
			sorted_block(f), out);
		std::ranges::sort(out, tau::subtree_less);
		out.erase(std::unique(out.begin(), out.end(), tau::subtree_equals),
			out.end());
		return out;
	};
	auto found = [](const trefs& s, tref v) {
		return std::ranges::any_of(s, [v](tref w) { return same(w, v); });
	};
	SUBCASE("a variable under min, max, a shift, a division or a remainder "
		"alone is not outside") {
		fixture f = make("ex x ex y ex z ex u ex v (min(x:bv[4], { 1 }:bv[4]) "
			"+ max(y:bv[4], { 2 }:bv[4]) + (z:bv[4] >> { 1 }:bv[4]) "
			"+ (u:bv[4] / { 3 }:bv[4]) + (v:bv[4] % { 3 }:bv[4]) "
			"= w:bv[4]).");
		REQUIRE(f.P.size() == 5);
		CHECK(outside(f).empty());
	}
	SUBCASE("a variable that also occurs bare is outside") {
		fixture f = make("ex x (min(x:bv[4], { 1 }:bv[4]) + x:bv[4] "
			"= y:bv[4]).");
		const trefs got = outside(f);
		REQUIRE(got.size() == 1);
		CHECK(same(got[0], f.P[0]));
	}
	SUBCASE("a variable inside a stored term is found") {
		fixture f = make("ex x ex y (x:bv[4] & y:bv[4] = z:bv[4]).");
		REQUIRE(holds(f.clause, tau::BDD_ID));
		const trefs got = outside(f);
		CHECK(got.size() == 2);
		for (tref x : f.P) CHECK(found(got, x));
	}
	SUBCASE("two candidates of one literal come back from one walk") {
		fixture f = make("ex x ex y (x:bv[4] * y:bv[4] = { 3 }:bv[4]).");
		const ap::block xs = sorted_block(f);
		trefs cand;
		ap::isolate_detail::visit_candidates<node_t>(f.clause, xs,
			[&cand](tref v, bool) { cand.push_back(v); return true; });
		const trefs got = outside(f);
		CHECK(got.size() == 2);
		for (tref x : f.P) {
			CHECK(found(cand, x));
			CHECK(found(got, x));
		}
	}
}
#endif // TAU_PACK_HAS_BA_BV

// --- the small-unit fold ------------------------------------------------------------

TEST_CASE("S1: a trivial small unit folds, and the junction above it re-joins") {
	const tref phi = prepared("x:sbf & a:sbf = 0 "
		"&& (ex b (b:sbf = x:sbf & y:sbf)).");
	REQUIRE(binder_count(phi) == 1);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	const ap::ctx<node_t> c;
	const tref got = ap::fold_small_units<node_t>(phi, c);
	CHECK(binder_count(got) == 0);
	CHECK(same(got, prepared("x:sbf & a:sbf = 0.")));
}

TEST_CASE("S2: a small unit larger than guard_size_max is untouched") {
	const tref phi = prepared("x:sbf & a:sbf = 0 "
		"&& (ex b (b:sbf = x:sbf & y:sbf)).");
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	knob_guard g(ap::guard_size_max, 0);
	const ap::ctx<node_t> c;
	CHECK(same(ap::fold_small_units<node_t>(phi, c), phi));
}

TEST_CASE("S5: a unit's inner run folds first, so the unit folds whole") {
	// `∀b` eliminates to `a = y` alone, which frees the leading `∃a`.
	const tref phi = prepared("x:sbf = 0 && (ex a all b "
		"(!(b:sbf = x:sbf) || a:sbf = y:sbf)).");
	REQUIRE(binder_count(phi) == 2);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	const ap::ctx<node_t> c;
	const tref got = ap::fold_small_units<node_t>(phi, c);
	CHECK(binder_count(got) == 0);
	CHECK(same(got, prepared("x:sbf = 0.")));
}

TEST_CASE("S6: FINITE_QUERY's re-wrap binds only the variables its fold "
	"leaves")
{
	// The trivial unit holds the last use of `x`.
	auto undecided = [](tref) { return std::optional<bool>{}; };
	auto unclosed = [](tref, tref) { return ap::closing::unknown; };
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	SUBCASE("one variable left") {
		fixture f = make("ex x ex w ((ex u (u:sbf = x:sbf & z:sbf)) "
			"&& w:sbf & a:sbf = 0).");
		const ap::ctx<node_t> c;
		const tref got = ap::query_or_rewrap<node_t>(
			ap::simplified_and_join<node_t>(
				ap::members<node_t>(f.clause)), f.P, undecided,
			unclosed,
			[&c](tref p) { return ap::fold_small_units<node_t>(p, c); });
		REQUIRE(binder_count(got) == 1);
		CHECK(same(tau::trim_right_sibling(ap::binder_var<node_t>(got)),
			f.P[1]));
	}
	SUBCASE("none left") {
		fixture f = make("ex x ((ex u (u:sbf = x:sbf & z:sbf)) "
			"&& a:sbf = 0).");
		const ap::ctx<node_t> c;
		const tref got = ap::query_or_rewrap<node_t>(
			ap::simplified_and_join<node_t>(
				ap::members<node_t>(f.clause)), f.P, undecided,
			unclosed,
			[&c](tref p) { return ap::fold_small_units<node_t>(p, c); });
		CHECK(same(got, prepared("a:sbf = 0.")));
	}
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("S3: a small unit the push cannot eliminate stays as it was") {
	// X9's tier-2 query, open in `a` and `b` and neither valid nor
	// unsatisfiable: its re-push re-wraps it over `x`.
	const tref phi = prepared("y:bv[2] = { 0 }:bv[2] "
		"&& (ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2]))).");
	REQUIRE(binder_count(phi) == 1);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	const ap::ctx<node_t> c;
	CHECK(same(ap::fold_small_units<node_t>(phi, c), phi));
}

TEST_CASE("S4: the surviving-binder exit's re-wrap carries no trivial unit") {
	// X9's clause with a trivial unit over `x` as one more conjunct. The
	// expansion stops as in X9, and its re-wrap folds the unit to `T`.
	fixture f = make("ex x ((x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"|| (x:bv[2] & w:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2] & v:bv[2] = { 0 }:bv[2])) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2]) "
		"&& (ex u (u:bv[2] = x:bv[2] & z:bv[2]))).");
	REQUIRE(binder_count(f.clause) == 1);
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	ap::flush_solver_dependent<node_t>();
	{
		// The unit survives the push without the fold.
		knob_guard g(ap::guard_size_max, 0);
		CHECK(binder_count(expanded(f)) == 2);
	}
	ap::flush_solver_dependent<node_t>();
	const size_t before = ap::taint_count<node_t>();
	const tref got = expanded(f);
	REQUIRE(is_child_quantifier<node_t>(got));
	CHECK(binder_count(got) == 1);
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(ap::taint_count<node_t>() == before);
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
