// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Layer-0 INTEGRATION test of src/anti_prenex/foundations/ — packages A (dag),
// B (terms), C (subst), D (prims) and E (ctx) working together, the layer-0
// milestone. Spec: anti_prenex.md §1 (|·|, FV, the term representation), §3
// (primitives, phase 0), §5 (PUSH_EX_BLOCK's ctx fill), §10 (per-node
// caching). Every case crosses at least two packages; the five package tests
// are complemented, never duplicated.
//
// The milestone's four claims and how each is observed — through table state
// (ctx.h's `find` on the unconditional tables) and node identity, never
// through timing:
//  1. sizes and FV lazily filled, never recomputed: nothing is published at
//     construction, one query measures every wrapper, a facet is stable
//     across queries and agrees with the value that fed the enclosing
//     formula; `get_free_vars` is right on module-built nodes and its reference is
//     stable. Both build types: the structural tables are unconditional.
//  2. cofactors are children: the BDD child at the top, the compose oracle
//     below it, commutation as nodes, a P-free cofactor plain and out of the
//     P-touching set. Both build types.
//  3. the module's call of the library substitution: it reaches inside a
//     reference and re-emits every argument it touched through the module's
//     re-simplifier, with `atoms` and `get_free_vars` keeping their reach
//     (the substitution itself is tested in test_tau_tree.cpp). Both build
//     types.
//  4. every pass caches per node: table state after one query. Both build
//     types.
//     No layer-0 function writes a gated table, so the milestone's
//     `#ifdef TAU_CACHE` clause applies from layer 3's `cof_memo` on; the one
//     Release-only case here pins that table's key identity on a real
//     (BDD_ID term, x) pair.
//
// Conventions (the brief): a chain member carries a right sibling, so every
// comparison against a separately built node is by CONTENT; `get_free_vars` stores
// trimmed nodes; a "no row yet" check runs on FRESH content only (hash
// consing would otherwise find the row an earlier case filled); prepared
// chains are compared as member SETS, since the content order among
// BDD-backed atoms follows the interning order of their BDDs (deterministic
// within a process, not a function of content across processes); members
// are located by a predicate, never by position; never assert on to_str()
// of a BDD-backed term.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/foundations/dag.h"
#include "anti_prenex/foundations/terms.h"
#include "anti_prenex/foundations/prims.h"
#include "anti_prenex/foundations/ctx.h"
#include "anti_prenex/foundations/subst.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using tb      = tau_term_bdd<node_t>;
using th      = term_handle<node_t>;

// --- mirrored from tests/unit/test_anti_prenex_terms.cpp ----------------------

tref bf(const char* s) {
	tref t = tau::get(s, parse_bf()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}
tref wff(const char* s) {
	tref t = tau::get(s, parse_wff()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}
/// The trimmed `variable` node of a one-variable term — the shape
/// blocks and free-variable sets hold.
tref vr(const char* s) { return tau::trim(bf(s)); }

/// The BDD ref of a term (a BDD-backed term's own ref).
tb::ref ref_of(tref t) {
	if (th::is_bdd_backed(t))
		return th::U.find(th::key_of(t))->second.get();
	return tb::build_bdd(t);
}

/// Semantic equality of two terms: equal ROBDDs (leaves opaque), both
/// finished first.
bool same_function(tref a, tref b) {
	return tb::build_bdd(th::convert_to_tau_terms(a))
		== tb::build_bdd(th::convert_to_tau_terms(b));
}

/// The two sides of an `l = r` atom, trimmed.
std::pair<tref, tref> sides(tref atom) {
	const tau& t = tau::get(atom);
	REQUIRE(t.is(tau::wff));
	REQUIRE(t[0].has_child());
	return { tau::trim_right_sibling(t[0].first()),
		tau::trim_right_sibling(t[0].second()) };
}

bool has_bdd_id(tref n) {
	return tau::get(n).find_top([](tref m) {
		return tree<node_t>::get(m).is(tau::BDD_ID); }) != nullptr;
}

// --- mirrored from tests/unit/test_anti_prenex_dag.cpp ------------------------

/// A formula-level variable, for a binder (type 0, like the builder atoms).
tref fvar(const char* name) { return tau::build_variable(name, 0); }
tref neg(tref n) { return tau::build_wff_neg(n); }
bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

// --- mirrored from tests/unit/test_anti_prenex_ctx.cpp ------------------------

/// A distinct formula per name: `x_<name> = 0`, the shape §1 calls an atom.
tref mk_atom(const std::string& name) {
	return tau::build_bf_eq_0(tau::build_bf_variable("x_" + name, 0));
}

// --- mirrored from tests/unit/test_anti_prenex_subst.cpp ----------------------

/// The first member of `chain` satisfying `pred`, TRIMMED; nullptr if none.
template <typename P>
tref member_where(tref chain, P pred) {
	for (tref m : ap::members<node_t>(chain))
		if (pred(m)) return tau::trim_right_sibling(m);
	return nullptr;
}

/// The first node of kind `nt` below `n` (the root included).
tref find_kind(tref n, size_t nt) {
	return tau::get(n).find_top([nt](tref m) {
		return tree<node_t>::get(m).is(nt); });
}

// --- this file's own -----------------------------------------------------------

/// The atom `<v> & <w> = 0` over builder variables (type 0), so that the
/// block variable `fvar(v)` is free in it and the content is fresh per name.
tref atom2(const char* v, const char* w) {
	return tau::build_bf_eq_0(tau::build_bf_and(
		tau::build_bf_variable(v, 0), tau::build_bf_variable(w, 0)));
}

/// Membership in a set `get_free_vars` hands out (sorted by `subtree_less`).
bool has(const trefs& sorted, tref v) {
	return std::binary_search(sorted.begin(), sorted.end(), v,
		tau::subtree_less);
}

/// The member of `chain` touching every variable of `yes` and none of `no`.
tref member_touching(tref chain, const ap::block& yes, const ap::block& no) {
	return member_where(chain, [&](tref m) {
		for (tref v : yes) if (!ap::fv_meets<node_t>(m, { v })) return false;
		return !ap::fv_meets<node_t>(m, no);
	});
}

const size_t* size_row(tref n) {
	return ap::find<node_t, ap::table::size_memo>(n);
}

/// Fill rows for `n` fresh atoms in BOTH structural tables a facet reference
/// points into (`size_memo`, `get_free_vars`' own), so the maps rehash.
void churn(const char* prefix, int n) {
	for (int i = 0; i < n; ++i) {
		tref a = mk_atom(prefix + std::to_string(i));
		(void) ap::formula_size<node_t>(a);
		(void) get_free_vars<node_t>(a);
	}
}

} // namespace

TEST_SUITE("anti_prenex/foundations/layer0") {

// --- claim 1: sizes and FV lazily filled, never recomputed ------------------------

TEST_CASE("|·|: nothing published at construction, everything measured by one query") {
	// FRESH content — these names occur nowhere else in this file, so no
	// earlier case can have filled a row for any node built here.
	tref a = atom2("l0_p1x", "l0_p1a"), b = atom2("l0_p1y", "l0_p1b");
	tref c = atom2("l0_p1x", "l0_p1c");
	tref x = fvar("l0_p1x"), y = fvar("l0_p1y");
	// A's raw constructor and D's rewrap publish nothing (ruled Sep 8 2026).
	tref chain   = ap::canonical_and<node_t>(trefs{ a, b, c });
	tref wrapped = ap::rewrap<node_t>(chain, { x, y });
	tref inner   = ap::binder_body<node_t>(wrapped);
	REQUIRE(ap::fv_meets<node_t>(chain, { x, y }));
	CHECK(size_row(a) == nullptr);
	CHECK(size_row(chain) == nullptr);
	CHECK(size_row(inner) == nullptr);
	CHECK(size_row(wrapped) == nullptr);
	// One query: |∃x∃y chain| = 2 + (k−1 + Σ|members|) with k = 3.
	CHECK(ap::formula_size<node_t>(wrapped) == 7);
	// Every wrapper below has its row now, holding the value that fed the
	// whole: the inner binder, the chain, the chain's spine node (looked up
	// by content: it carries the third member as its right sibling) and an
	// atom.
	const size_t* top = size_row(wrapped);
	REQUIRE(top != nullptr);
	CHECK(*top == 7);
	REQUIRE(size_row(inner) != nullptr);
	CHECK(*size_row(inner) == 6);
	REQUIRE(size_row(chain) != nullptr);
	CHECK(*size_row(chain) == 5);
	tref spine = tau::get(chain)[0].first();
	REQUIRE(size_row(spine) != nullptr);
	CHECK(*size_row(spine) == 3);
	REQUIRE(size_row(a) != nullptr);
	CHECK(*size_row(a) == 1);
	// Stable across queries: the same row, the same value.
	CHECK(ap::formula_size<node_t>(wrapped) == 7);
	CHECK(size_row(wrapped) == top);
	CHECK(*top == 7);
	// A later constructor over measured parts still publishes nothing for
	// the node it returns, and that node's first query composes the parts.
	tref more = ap::canonical_or<node_t>(trefs{ wrapped, neg(a) });
	CHECK(size_row(more) == nullptr);
	CHECK(ap::formula_size<node_t>(more) == 1 + 7 + 2);
	// D's fold on a block that is used leaves the node alone.
	CHECK(ap::fold_degenerate_binders<node_t>(wrapped) == wrapped);
}

TEST_CASE("FV: right on module-built nodes, by reference, stable across construction") {
	tref x = vr("x"), y = vr("y"), z = vr("z");
	tref a = vr("a"), b = vr("b"), c = vr("c");
	tref phi = ap::canonical_and<node_t>(trefs{
		wff("x & a = 0"), wff("y & b = 0"), wff("c = 0") });
	const trefs& fv1 = get_free_vars<node_t>(phi);
	CHECK(fv1.size() == 5);
	CHECK(std::is_sorted(fv1.begin(), fv1.end(), tau::subtree_less));
	for (tref v : { x, y, a, b, c }) CHECK(has(fv1, v));
	CHECK(&get_free_vars<node_t>(phi) == &fv1);             // one row, handed out by reference
	// The chain's set is the union of its members' sets (each its own row).
	subtree_set<node_t> u;
	for (tref m : ap::members<node_t>(phi)) {
		const trefs& mv = get_free_vars<node_t>(m);
		u.insert(mv.begin(), mv.end());
	}
	CHECK(u.size() == 5);
	for (tref v : fv1) CHECK(u.contains(v));
	// rewrap removes exactly X, and the rewrapped node's set is its own.
	tref r = ap::rewrap<node_t>(phi, { x, y });
	const trefs& fvr = get_free_vars<node_t>(r);
	CHECK(fvr.size() == 3);
	CHECK(!ap::fv_meets<node_t>(r, { x, y }));
	CHECK(ap::fv_meets<node_t>(r, { z, c }));
	CHECK(!ap::fv_meets<node_t>(r, { z }));
	CHECK(get_free_vars<node_t>(ap::binder_body<node_t>(r)).size() == 4);   // ∃y φ: x is free again
	// fv_intersect keeps X's order (the key narrowing of §6/§7) and returns
	// trimmed nodes — the same nodes `vr` gives.
	ap::block got = ap::fv_intersect<node_t>(phi, { y, z, x });
	REQUIRE(got.size() == 2);
	CHECK(got[0] == y);
	CHECK(got[1] == x);
	CHECK(ap::fv_intersect<node_t>(r, { y, z, x }).empty());
	// LIFETIME (ctx.h): filling rows for unrelated nodes in both tables
	// (rehashes) moves no row.
	churn("fv_churn_", 300);
	CHECK(&get_free_vars<node_t>(phi) == &fv1);
	CHECK(fv1.size() == 5);
	CHECK(&get_free_vars<node_t>(r) == &fvr);
}

// --- §5's setup across packages: parsed binders → ctx → prepare_terms ---------------

TEST_CASE("a parsed block into prepare_terms: free variables on top, binders outermost first, |·| and FV across D2, ids kept") {
	tref outer = wff("ex x ex y (x & y & a = 0 && x & b = 0 && c = 0)");
	REQUIRE(is_child_quantifier<node_t>(outer));
	// The block read off the binders, outermost first (§1), in the spelling
	// the binder holds: the variable carrying the body as its right sibling.
	tref x = ap::binder_var<node_t>(outer);
	tref inner = ap::binder_body<node_t>(outer);
	tref y = ap::binder_var<node_t>(inner);
	tref body = ap::binder_body<node_t>(inner);
	ap::block P{ x, y };
	tref prepared = ap::prepare_terms<node_t>(body);
	CHECK(prepared != body);
	REQUIRE(ap::members<node_t>(prepared).size() == 3);
	// The atom touching both: the free `a` on top, then the binders
	// outermost first, x above y (§1's global order).
	tref both = member_touching(prepared, { x, y }, {});
	REQUIRE(both != nullptr);
	tref l0 = sides(both).first;
	REQUIRE(th::is_bdd_backed(l0));
	tb::ref f0 = ref_of(l0);
	REQUIRE(!tb::leaf(f0));
	CHECK(get_var_name<node_t>(tb::get_var(f0)) == "a");
	tb::ref f0x = tb::child(f0, true);
	REQUIRE(!tb::leaf(f0x));
	CHECK(same(tb::get_var(f0x), x));
	CHECK(same(tb::get_var(tb::child(f0x, true)), y));
	// The atom touching x alone: the free `b` on top, x below it.
	tref only_x = member_touching(prepared, { x }, { y });
	REQUIRE(only_x != nullptr);
	tref l1 = sides(only_x).first;
	REQUIRE(th::is_bdd_backed(l1));
	CHECK(get_var_name<node_t>(tb::get_var(ref_of(l1))) == "b");
	CHECK(same(tb::get_var(tb::child(ref_of(l1), true)), x));
	// The P-free atom: backed as well, as every side holding a variable is.
	tref free = member_touching(prepared, {}, P);
	REQUIRE(free != nullptr);
	CHECK(has_bdd_id(free));
	CHECK(same_function(sides(free).first, bf("c")));
	// |·| and FV are invariant across D2's boundary: an atom counts 1
	// whatever its terms, and `get_free_vars` reads the BDD leaves and decision
	// variables alike.
	CHECK(ap::formula_size<node_t>(body) == 5);
	CHECK(ap::formula_size<node_t>(prepared) == 5);
	const trefs& fvp = get_free_vars<node_t>(prepared);
	const trefs& fvb = get_free_vars<node_t>(body);
	REQUIRE(fvp.size() == fvb.size());
	for (size_t i = 0; i < fvp.size(); ++i) CHECK(same(fvp[i], fvb[i]));
	CHECK(ap::fv_meets<node_t>(prepared, P));
	// Re-wrapped over P (the graceful exit of inv. 3): FV loses P, |·|
	// gains |P|, the binders keep their ids and order.
	tref r = ap::rewrap<node_t>(prepared, P);
	CHECK(!ap::fv_meets<node_t>(r, P));
	CHECK(ap::formula_size<node_t>(r) == 7);
	CHECK(same(ap::binder_var<node_t>(r), x));
	CHECK(same(ap::binder_var<node_t>(ap::binder_body<node_t>(r)), y));
	// finish and rewrap commute as nodes; the D2 round trip is the identity;
	// the parser's ids survive the whole pipeline (ground rule 4).
	tref finished = th::convert_to_tau_terms(r);
	CHECK(!has_bdd_id(finished));
	CHECK(finished == ap::rewrap<node_t>(th::convert_to_tau_terms(prepared), P));
	CHECK(ap::prepare_terms<node_t>(th::convert_to_tau_terms(prepared))
		== prepared);
	CHECK(ap::canonicalise_binder_ids<node_t>(finished) == finished);
}

// --- claim 2: cofactors are children ------------------------------------------------

TEST_CASE("cofactors under the global order are children; a P-free cofactor leaves the P-touching set") {
	tref x = vr("x"), y = vr("y"), a = vr("a");
	ap::block P{ x, y };
	tref atom = ap::prepare_terms<node_t>(wff("x & y & a | x' & b = 0"));
	tref l = sides(atom).first;
	REQUIRE(th::is_bdd_backed(l));
	tb::ref f = ref_of(l);
	REQUIRE(!tb::leaf(f));
	REQUIRE(same(tb::get_var(f), a));                   // by name: a on top
	// The top variable: child selection.
	tref fa1 = ap::cofactor<node_t>(l, a, true);
	tref fa0 = ap::cofactor<node_t>(l, a, false);
	CHECK(ref_of(fa1) == tb::child(f, true));
	CHECK(ref_of(fa0) == tb::child(f, false));
	tref fy1 = ap::cofactor<node_t>(l, y, true);
	tref fy0 = ap::cofactor<node_t>(l, y, false);
	// Below the top: the nodes above x are rebuilt, and the emitted term
	// reads back as the library's cofactor (`bdd_compose` on a terminal
	// delegates to it).
	tref fx1 = ap::cofactor<node_t>(l, x, true);
	tref fx0 = ap::cofactor<node_t>(l, x, false);
	CHECK(ref_of(fx1) == tb::bdd_compose(f, x, tb::T));
	CHECK(ref_of(fx0) == tb::bdd_compose(f, x, tb::F));
	// Child selection commutes: the same node either way round.
	CHECK(ap::cofactor<node_t>(fy1, x, true) == ap::cofactor<node_t>(fx1, y, true));
	CHECK(ap::cofactor<node_t>(fy0, x, false) == ap::cofactor<node_t>(fx0, y, false));
	// Fully cofactored over P: the atom over it is out of the P-touching
	// set (§5's `dep` selection) while still counting 1.
	tref g = ap::cofactor<node_t>(fy1, x, true);      // x = y = 1: a
	CHECK(same_function(g, bf("a")));
	tref ga = build_bf_eq_0<node_t>(g);
	CHECK(ap::formula_size<node_t>(ga) == 1);
	CHECK(!ap::fv_meets<node_t>(ga, P));
	CHECK(get_free_vars<node_t>(ga).size() == 1);
	// Partially cofactored: still backed on x, in the set, y gone.
	CHECK(th::is_bdd_backed(fy1));
	tref hb = build_bf_eq_0<node_t>(fy1);
	CHECK(ap::formula_size<node_t>(hb) == 1);
	CHECK(ap::fv_meets<node_t>(hb, P));
	CHECK(ap::fv_meets<node_t>(hb, { x }));
	CHECK(!ap::fv_meets<node_t>(hb, { y }));
	CHECK(same_function(fy1, bf("x & a | x' & b")));
	// The §1 classification is invariant across D2's boundary.
	CHECK(is_atomic_fm<node_t>(atom));
	CHECK(is_child<node_t>(atom, tau::bf_eq));
	CHECK(ap::is_literal<node_t>(atom));
	CHECK(!ap::is_order_atom<node_t>(atom));
	CHECK(!is_child<node_t>(atom, tau::wff_or));
	CHECK(ap::is_negated_equation<node_t>(neg(atom)));
	CHECK(ap::is_literal<node_t>(neg(atom)));
	tref other = ap::prepare_terms<node_t>(wff("x & b = 0"));
	tref tree = ap::canonical_or<node_t>(trefs{ neg(atom), neg(other) });
	CHECK(ap::is_negative_tree<node_t>(tree));
	CHECK(ap::is_flat_tree<node_t>(tree));
	CHECK(is_child<node_t>(tree, tau::wff_or));
	CHECK(!ap::is_negative_tree<node_t>(ap::canonical_or<node_t>(trefs{ neg(atom), other })));
}

#ifdef TAU_CACHE
TEST_CASE("cof_memo: one row for the trimmed and the untrimmed spelling of a BDD-backed key (Release)") {
	// The gated table exists here alone (cache-gating ruling). Its key is
	// (settled term, x) with the term a `BDD_ID` node minted by B: both
	// halves are hashed by content (ctx.h `tref_pair_hash`), so the spelling
	// a caller reads off an atom or a binder — carrying a right sibling —
	// lands on the row the trimmed spelling wrote.
	tref x = vr("x"), y = vr("y");
	tref atom = ap::prepare_terms<node_t>(wff("x & y & a = 0"));
	tref l = sides(atom).first;                          // trimmed
	tref l_in_place = tau::get(atom)[0].first();         // carries the right side
	REQUIRE(th::is_bdd_backed(l));
	REQUIRE(l_in_place != l);
	REQUIRE(same(l_in_place, l));
	tref x_bound = ap::binder_var<node_t>(build_wff_ex<node_t>(x, atom, false));
	REQUIRE(x_bound != x);
	REQUIRE(same(x_bound, x));
	size_t calls = 0;
	auto compute = [&] {
		++calls;
		return ap::cof_entry{ ap::cofactor<node_t>(l, x, false),
			ap::cofactor<node_t>(l, x, true), nullptr, true, false };
	};
	ap::cof_entry e1 = ap::memoised<node_t, ap::table::cof_memo>({ l, x }, compute);
	CHECK(calls == 1);
	ap::cof_entry e2 = ap::memoised<node_t, ap::table::cof_memo>({ l_in_place, x_bound }, compute);
	CHECK(calls == 1);
	CHECK(e2.f0 == e1.f0);
	CHECK(e2.f1 == e1.f1);
	CHECK(ap::find<node_t, ap::table::cof_memo>({ l_in_place, x_bound }) != nullptr);
	// A different variable is a different row.
	ap::memoised<node_t, ap::table::cof_memo>({ l, y }, compute);
	CHECK(calls == 2);
	// And the row holds the children (claim 2 through the table).
	CHECK(same_function(e1.f1, bf("y & a")));
	CHECK(!th::is_bdd_backed(e1.f0));
}
#endif // TAU_CACHE

// --- D on A: the D3 key and the graceful exit -----------------------------------------

TEST_CASE("rewrap over fv_intersect is the D3 key; fold cleans a re-wrapped lost variable") {
	tref x = vr("x"), y = vr("y"), z = vr("z");
	tref phi = wff("x & a = 0 && y & b = 0");
	tref xy = ap::rewrap<node_t>(phi, { x, y });
	tref yx = ap::rewrap<node_t>(phi, { y, x });
	CHECK(xy != yx);
	CHECK(ap::rewrap<node_t>(phi, ap::block{ x, y }) == xy);
	CHECK(ap::formula_size<node_t>(xy) == 5);
	CHECK(ap::formula_size<node_t>(yx) == 5);
	CHECK(get_free_vars<node_t>(xy).size() == 2);
	CHECK(!ap::fv_meets<node_t>(xy, { x, y }));
	CHECK(!ap::fv_meets<node_t>(yx, { x, y }));
	// Inv. 3 may re-wrap a variable the body has since lost; the callers
	// narrow through fv_intersect first (§6/§7), and phase 5's fold drops
	// what a re-wrap without narrowing left — through A's `get_free_vars`, keeping the
	// order of the rest.
	ap::block X{ x, z, y };
	tref lost = ap::rewrap<node_t>(phi, X);
	CHECK(ap::formula_size<node_t>(lost) == 6);
	CHECK(ap::rewrap<node_t>(phi, ap::fv_intersect<node_t>(phi, X)) == xy);
	CHECK(ap::fold_degenerate_binders<node_t>(lost) == xy);
	CHECK(ap::fold_degenerate_binders<node_t>(xy) == xy);
}

// --- A over B: canonical chains of prepared atoms -----------------------------------------

TEST_CASE("canonical chains over prepared atoms and a unit: one node, members as a set, facets composed") {
	tref x = vr("x");
	ap::block P{ x };
	tref A = ap::prepare_terms<node_t>(wff("x & a = 0"));
	tref B = ap::prepare_terms<node_t>(wff("x & b = 0"));
	// a unit: prepare_terms enters it, so it is taken converted
	tref U0 = wff("ex y (x & y = 0)");
	tref U = ap::prepare_terms<node_t>(U0);
	// x-free, and backed all the same
	tref C = ap::prepare_terms<node_t>(wff("c = 0"));
	REQUIRE(th::is_bdd_backed(sides(A).first));
	REQUIRE(th::is_bdd_backed(sides(B).first));
	CHECK(U != U0);
	CHECK(ap::prepare_terms<node_t>(U) == U);
	tref chain = ap::canonical_and<node_t>(trefs{ A, U, C, B });
	CHECK(chain == ap::canonical_and<node_t>(trefs{ B, C, U, A }));
	CHECK(chain == ap::canonical_and<node_t>(trefs{ A, A, U, C, B, U }));
	// Membership as a set: the content order among BDD-backed atoms is the
	// interning order of their BDDs, so no position is pinned.
	CHECK(ap::members<node_t>(chain).size() == 4);
	for (tref m : { A, U, C, B }) CHECK(ap::is_member<node_t>(chain, m));
	CHECK(ap::formula_size<node_t>(chain) == 3 + (1 + 2 + 1 + 1));   // the unit is 2
	CHECK(get_free_vars<node_t>(chain).size() == 4);              // a, b, c, x — the unit's y is bound
	CHECK(ap::fv_meets<node_t>(chain, P));
	CHECK(!ap::fv_meets<node_t>(chain, { ap::binder_var<node_t>(U) }));
	// Negative trees over prepared literals, flat and nested.
	CHECK(ap::is_negative_tree<node_t>(ap::canonical_or<node_t>(trefs{ neg(A), neg(B) })));
	CHECK(ap::is_flat_tree<node_t>(ap::canonical_or<node_t>(trefs{ neg(A), neg(B) })));
	CHECK(!ap::is_negative_tree<node_t>(ap::canonical_or<node_t>(trefs{ neg(A), U })));
	tref nested = ap::canonical_or<node_t>(trefs{
		ap::canonical_and<node_t>(trefs{ neg(A), neg(B) }),
		neg(ap::prepare_terms<node_t>(wff("x & c = 0"))) });
	CHECK(ap::is_negative_tree<node_t>(nested));
	CHECK(!ap::is_flat_tree<node_t>(nested));
	// Spelled and converted again, the chain is the same node.
	tref fin = th::convert_to_tau_terms(chain);
	CHECK(!has_bdd_id(fin));
	CHECK(ap::prepare_terms<node_t>(fin) == chain);
}

// --- claim 3: package C and the module's call of the library substitution ------------------

TEST_CASE("atoms vs fv on a unit: [atm ↦ T/F] is unit-opaque, [x ← t] descends; rows on members, none on the spine") {
	tref x = vr("x");
	tref A = wff("k1 = 0"), B = wff("k2 = 0"), U = wff("ex y (x & y = 0)");
	tref inner = ap::binder_body<node_t>(U);
	tref phi = ap::canonical_and<node_t>(trefs{ A, U, B });
	REQUIRE(ap::members<node_t>(phi).size() == 3);
	// A's reach: through the unit, minus its own variable.
	CHECK(get_free_vars<node_t>(phi).size() == 3);
	CHECK(ap::fv_meets<node_t>(phi, { x }));
	CHECK(!ap::fv_meets<node_t>(phi, { ap::binder_var<node_t>(U) }));
	// C's reach: the unit is opaque (§4).
	const trefs& at = ap::atoms<node_t>(phi);
	CHECK(at.size() == 2);
	CHECK(ap::has_atom<node_t>(phi, A));
	CHECK(ap::has_atom<node_t>(phi, B));
	CHECK(!ap::has_atom<node_t>(phi, inner));
	CHECK(!ap::has_atom<node_t>(phi, U));
	CHECK(ap::atoms<node_t>(U).empty());
	CHECK(ap::has_atom<node_t>(inner, inner));
	// Rows: the queried root and every member wrapper; none on the chain's
	// spine node, like get_free_vars (ruling, Sep 10 2026).
	CHECK(ap::find<node_t, ap::table::atoms_memo>(phi) != nullptr);
	CHECK(ap::find<node_t, ap::table::atoms_memo>(A) != nullptr);
	CHECK(ap::find<node_t, ap::table::atoms_memo>(U) != nullptr);
	CHECK(ap::find<node_t, ap::table::atoms_memo>(tau::get(phi)[0].first()) == nullptr);
	// The atom substitution erases what it reaches and nothing inside the unit.
	CHECK(ap::subst_atom<node_t>(phi, inner, true) == phi);
	tref dropped = ap::subst_atom<node_t>(phi, A, true);    // A ↦ T, folded by the hooks
	CHECK(dropped != phi);
	CHECK(!ap::is_member<node_t>(dropped, A));
	CHECK(ap::is_member<node_t>(dropped, U));
	CHECK(ap::is_member<node_t>(dropped, B));
	CHECK(tau::get(ap::subst_atom<node_t>(phi, A, false)).equals_F());
	// The variable substitution descends into the unit and leaves the
	// vocabulary as it was.
	tref res = tau::get(phi).substitute(bf("x"), bf("z"));
	CHECK(res != phi);
	CHECK(!ap::fv_meets<node_t>(res, { x }));
	tref unit2 = member_where(res, is_child_quantifier<node_t>);
	REQUIRE(unit2 != nullptr);
	CHECK(ap::fv_meets<node_t>(ap::binder_body<node_t>(unit2), { vr("z") }));
	CHECK(ap::atoms<node_t>(res).size() == 2);
}

TEST_CASE("the library substitution reaches a reference's arguments and re-simplifies them") {
	// §1/§4: substitution is the one rewrite that reaches inside a
	// reference; every argument it touches is re-emitted through the hook,
	// once per touched argument. This is the
	// MODULE's call of `tree<node>::substitute`: a hook that sends a `bf`
	// argument to SIMPLIFY_TERM. A `wff` argument
	// gets the identity here because SIMPLIFY is layer 1 and does not
	// exist yet; layer 1 replaces that identity by SIMPLIFY.
	auto resimplify = [](tref a) {
		return tau::get(a).is(tau::wff) ? a : ap::simplify_term<node_t>(a);
	};
	tref x = vr("x"), z = vr("z");
	tref phi = wff("f(x) && x & u1 = 0");
	REQUIRE(ap::members<node_t>(phi).size() == 2);
	tref res = tau::get(phi).substitute(bf("x"), bf("z"), resimplify);
	CHECK(res != phi);
	CHECK(!ap::fv_meets<node_t>(res, { x }));
	CHECK(ap::fv_meets<node_t>(res, { z }));
	CHECK(ap::is_member<node_t>(res, wff("f(z)")));
	CHECK(ap::is_member<node_t>(res, wff("z & u1 = 0")));
	// A witness that folds inside the argument folds there: the argument
	// is SIMPLIFY_TERM's own output (per-path contradiction, u1′ under
	// u1), the function u1·u2, the symbol untouched.
	tref t2 = bf("u1 & (u1' | u2)");
	tref res2 = tau::get(phi).substitute(bf("x"), t2, resimplify);
	tref ref2 = member_where(res2, is_child<node_t, tau::wff_ref>);
	REQUIRE(ref2 != nullptr);
	tref arg2 = find_kind(ref2, tau::ref_arg);
	REQUIRE(arg2 != nullptr);
	tref a2 = tau::trim_right_sibling(tau::get(arg2).first());
	CHECK(same(a2, ap::simplify_term<node_t>(t2)));
	CHECK(same_function(a2, bf("u1 & u2")));
	CHECK(find_kind(a2, tau::bf_neg) == nullptr);
	CHECK(same(find_kind(ref2, tau::sym), find_kind(phi, tau::sym)));
	// A reference whose arguments do not hold the variable is the same node.
	CHECK(tau::get(wff("f(u1)")).substitute(bf("x"), bf("z"), resimplify)
		== wff("f(u1)"));
	// SIMPLIFY's propagation prepares its environment ONCE and rewrites
	// atom after atom with it: each atom comes out as a call of its own
	// would make it, and an argument two atoms share is re-emitted once.
	tref two = wff("f(x) && g(x)");
	tref fx = member_where(two, [](tref m) {
		return same(m, wff("f(x)")); });
	tref gx = member_where(two, [](tref m) {
		return same(m, wff("g(x)")); });
	REQUIRE(fx != nullptr);
	REQUIRE(gx != nullptr);
	size_t calls = 0;
	const tau::argument_hook counted = [&calls, &resimplify](tref a) {
		return ++calls, resimplify(a);
	};
	const auto env = tau::prepare(two,
		subtree_map<node_t, tref>{ { bf("x"), bf("z") } });
	CHECK(tau::substitute(fx, env, counted)
		== tau::get(fx).substitute(bf("x"), bf("z"), resimplify));
	CHECK(tau::substitute(gx, env, counted)
		== tau::get(gx).substitute(bf("x"), bf("z"), resimplify));
	CHECK(calls == 1);
}

// --- last: a sweep rebuilds every table in the process --------------------------------------

TEST_CASE("facet rows survive construction, and a sweep keeps the live ones and their values") {
	tref x = vr("x"), y = vr("y");
	ap::block P{ x, y };
	tref body = wff("x & y & a = 0 && b = 0");
	tref prepared = ap::prepare_terms<node_t>(body);
	tref r = ap::rewrap<node_t>(prepared, P);
	const size_t sz = ap::formula_size<node_t>(r);
	CHECK(sz == 5);
	const size_t* row = size_row(r);
	REQUIRE(row != nullptr);
	const trefs& fvr = get_free_vars<node_t>(r);
	const trefs fv_copy = fvr;
	CHECK(fv_copy.size() == 2);
	// Filling many rows in both tables (rehashes) moves nothing (ctx.h,
	// LIFETIME).
	churn("gc_churn_", 600);
	CHECK(size_row(r) == row);
	CHECK(*row == sz);
	CHECK(&get_free_vars<node_t>(r) == &fvr);
	CHECK(fvr == fv_copy);
	// A sweep as the interpreter runs one (interpreter.tmpl.h:964-968): the
	// BDD store holds its decision variables and leaf terms as raw trefs and
	// is never swept, so they are pinned through collect_live_refs; the
	// formula through its handle. Nothing else: the atom's side carries `0`
	// as its right sibling, so the TRIMMED bf(BDD_ID) wrapper `l_before` is
	// no subtree of `r` and dies — the store is keyed by the id of the BDD_ID
	// node the two spellings share (tau_bdd.h, `key_of`), so the term keeps
	// its BDD.
	// The kept node then keeps its rows and its interned terms; the churn
	// dies.
	tref l_before = sides(member_touching(prepared, P, {})).first;
	REQUIRE(th::is_bdd_backed(l_before));
	const size_t key_before = th::key_of(l_before);
	htref keep = tau::geth(r);
	std::unordered_set<tref> ks{ r };
	tb::collect_live_refs(ks);
	tau::gc(ks);
	const size_t* row2 = size_row(r);
	REQUIRE(row2 != nullptr);
	CHECK(*row2 == sz);
	CHECK(ap::formula_size<node_t>(r) == sz);
	CHECK(get_free_vars<node_t>(r) == fv_copy);
	tref l = sides(member_touching(ap::binder_body<node_t>(ap::binder_body<node_t>(r)), P, {})).first;
	CHECK(th::key_of(l) == key_before);      // the same BDD_ID node, so the same entry
	CHECK(th::is_bdd_backed(l));
	CHECK(ap::prepare_terms<node_t>(th::convert_to_tau_terms(prepared)) == prepared);
	CHECK(keep.get() != nullptr);
}

} // TEST_SUITE
