// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/foundations/subst.h.
// Spec: anti_prenex.md §1 (atoms_memo), §3 (`[atm ↦ T/F]`, `[x ← t]`), §4
// (what may touch a unit), §10 (occurrence guards).
//
// `φ[x ← t]` is `subst_var`: the library's `tree<node>::substitute`, with
// the key formed from the variable and the re-simplifying argument hook. The
// library's substitution has its own suite (tests/unit/test_tau_tree.cpp)
// and a hand-built hook is exercised in test_anti_prenex_layer0.cpp, so the
// cases here are about what the wrapper adds: the key, the hook and the
// regime it hands on.
//
// Conventions. Every substitution takes the `wff` WRAPPER. A member of a chain
// that is not the last child of its operator node carries a right sibling, so
// it is a different `tref` from the same formula standing alone: pointer
// identity of an UNTOUCHED member is checked on the trimmed member, content
// on anything rebuilt (`tau::subtree_equals`). The parser canonicalises binder
// ids (`ex x ex y … all z` → 3, 2, 1).

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/foundations/subst.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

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
/// The trimmed `variable` node of a one-variable term — the shape `x`, order
/// keys and free-variable sets hold.
tref vr(const char* s) { return tau::trim(bf(s)); }

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// The first member of `chain` satisfying `pred`, TRIMMED; nullptr if none.
template <typename P>
tref member_where(tref chain, P pred) {
	for (tref m : ap::members<node_t>(chain))
		if (pred(m)) return tau::trim_right_sibling(m);
	return nullptr;
}

bool in_fv(tref n, tref v) {
	const trefs& vars = get_free_vars<node_t>(n);
	return std::binary_search(vars.begin(), vars.end(), v, tau::subtree_less);
}

bool has_bdd_id(tref n) {
	return tau::get(n).find_top([](tref m) {
		return tree<node_t>::get(m).is(tau::BDD_ID); }) != nullptr;
}

} // namespace

TEST_SUITE("anti_prenex/foundations/subst") {

// --- the occurrence guard: untouched means the same tref ---------------------------

TEST_CASE("subst_atom: an atom that is not reachable leaves the formula untouched") {
	tref phi = wff("a = 0 && b = 0");
	CHECK(ap::subst_atom<node_t>(phi, wff("c = 0"), true) == phi);
	// Only inside a unit: not reachable (§4).
	tref only = wff("ex z (a = 0 && z = 0)");
	CHECK(ap::subst_atom<node_t>(only, wff("a = 0"), false) == only);
	// An x-free member of a rewritten chain keeps its tref too.
	tref psi = wff("a = 0 && (b = 0 || c = 0)");
	tref d = member_where(psi, is_child<node_t, tau::wff_or>);
	tref r = ap::subst_atom<node_t>(psi, wff("a = 0"), true);
	CHECK(r == d); // T ∧ d → d: the whole result IS the untouched member
}

// --- what may touch a unit (§4) ------------------------------------------------------

TEST_CASE("[atm ↦ T/F] treats a unit as an opaque leaf") {
	tref a = wff("a = 0");
	tref phi = wff("a = 0 && ex z (a = 0 && z = 0)");
	tref u = member_where(phi, is_child_quantifier<node_t>);
	REQUIRE(u != nullptr);
	tref s = ap::subst_atom<node_t>(phi, a, true);
	CHECK(s == u);                    // T ∧ unit → the unit, the SAME tref
	CHECK(!ap::has_atom<node_t>(u, a));
	CHECK(ap::atoms<node_t>(u).empty());
	// The same unit under `[x ← t]` IS entered — the one licensed rewrite,
	// and the library's business (test_tau_tree.cpp).
}

// --- the chain shape ------------------------------------------------------------------

TEST_CASE("[atm ↦ T/F] erases in place, so a canonical chain stays canonical") {
	// Members only vanish — the left fold of the remaining members,
	// whichever member goes. (A non-canonical input is not re-shaped.)
	tref abc = ap::canonical_and<node_t>({ wff("a = 0"), wff("b = 0"), wff("c = 0") });
	for (const char* gone : { "a = 0", "b = 0", "c = 0" }) {
		trefs rest;
		for (tref m : ap::members<node_t>(abc))
			if (!same(m, wff(gone))) rest.push_back(tau::trim_right_sibling(m));
		CHECK(same(ap::subst_atom<node_t>(abc, wff(gone), true),
			ap::canonical_and<node_t>(rest)));
	}
}

TEST_CASE("a temporal operator is opaque to [atm ↦ T/F]") {
	tref a = wff("x = 0");
	tref alw = tau::build_wff_always(a);
	REQUIRE(is_child_temporal_quantifier<node_t>(alw));
	REQUIRE(in_fv(alw, vr("x")));
	CHECK(ap::atoms<node_t>(alw).empty());
	tref psi = tau::build_wff_and(alw, wff("c = 0"));
	CHECK(ap::subst_atom<node_t>(psi, a, true) == psi);
	CHECK(ap::subst_atom<node_t>(psi, wff("c = 0"), true) == alw);
}

// --- [atm ↦ T/F] ----------------------------------------------------------------------

TEST_CASE("subst_atom: every reachable occurrence, the complement under ¬, the hooks fold") {
	tref a = wff("a = 0"), b = wff("b = 0"), c = wff("c = 0");
	CHECK(same(ap::subst_atom<node_t>(wff("a = 0 && b = 0"), a, true), b));
	CHECK(tau::get(ap::subst_atom<node_t>(wff("a = 0 && b = 0"), a, false)).equals_F());
	CHECK(tau::get(ap::subst_atom<node_t>(wff("a = 0 || b = 0"), a, true)).equals_T());
	CHECK(same(ap::subst_atom<node_t>(wff("a = 0 || b = 0"), a, false), b));
	CHECK(tau::get(ap::subst_atom<node_t>(wff("!(a = 0) && b = 0"), a, true)).equals_F());
	CHECK(same(ap::subst_atom<node_t>(wff("!(a = 0) && b = 0"), a, false), b));
	CHECK(tau::get(ap::subst_atom<node_t>(wff("!(a = 0) || b = 0"), a, false)).equals_T());
	// Both polarities at once, shared across two disjuncts.
	tref phi = wff("(a = 0 && b = 0) || (!(a = 0) && c = 0)");
	CHECK(same(ap::subst_atom<node_t>(phi, a, true), b));
	CHECK(same(ap::subst_atom<node_t>(phi, a, false), c));
	// The root itself, plain and negated.
	CHECK(tau::get(ap::subst_atom<node_t>(a, a, true)).equals_T());
	CHECK(tau::get(ap::subst_atom<node_t>(wff("!(a = 0)"), a, true)).equals_F());
	// The atom as it occurs: a semantically equal spelling is another atom.
	tref spelled = wff("a' = 1 && b = 0");
	CHECK(ap::subst_atom<node_t>(spelled, a, true) == spelled);
}

// --- atoms_memo ---------------------------------------------------------------------

TEST_CASE("atoms: the vocabulary with subst_atom's reach, sorted, one row per node") {
	tref a = wff("a = 0"), b = wff("b = 0"), c = wff("c = 0");
	tref phi = wff("a = 0 && !(b = 0) || c = 0");
	const trefs& as = ap::atoms<node_t>(phi);
	CHECK(as.size() == 3);
	CHECK(std::is_sorted(as.begin(), as.end(), tau::subtree_less));
	for (tref t : { a, b, c }) CHECK(ap::has_atom<node_t>(phi, t));
	CHECK(!ap::has_atom<node_t>(phi, wff("d = 0")));
	CHECK(&ap::atoms<node_t>(phi) == &as);          // one row, never recomputed
	// The reach: ¬ is passed; a unit, a reference, a temporal operator and a
	// constant are opaque.
	REQUIRE(ap::atoms<node_t>(wff("!(a = 0)")).size() == 1);
	CHECK(same(ap::atoms<node_t>(wff("!(a = 0)"))[0], a));
	CHECK(ap::atoms<node_t>(wff("ex z (a = 0 && z = 0)")).empty());
	CHECK(ap::atoms<node_t>(wff("f(x)")).empty());
	CHECK(ap::atoms<node_t>(tau::build_wff_sometimes(a)).empty());
	CHECK(ap::atoms<node_t>(tau::_T()).empty());
	CHECK(ap::atoms<node_t>(tau::_F()).empty());
	CHECK(ap::atoms<node_t>(wff("a = 0 && ex z (b = 0)")).size() == 1);
	// Duplicates collapse; a member carrying a right sibling is found.
	tref dup = wff("a = 0 && (a = 0 || b = 0)");
	CHECK(ap::atoms<node_t>(dup).size() == 2);
	CHECK(ap::has_atom<node_t>(dup, ap::members<node_t>(dup)[0]));
	// atoms vs fv on a unit: its variables are free, its atoms unreachable.
	tref u = wff("a = 0 && ex z (x & z = 0)");
	CHECK(ap::atoms<node_t>(u).size() == 1);
	CHECK(in_fv(u, vr("x")));
}

TEST_CASE("atoms: no row on a spine node, a row on every other wrapper") {
	// Fresh names: the table is process-wide and hash-consing would hand a
	// row from another case to the same node.
	tref s1 = wff("s1 = 0"), s2 = wff("s2 = 0"), s3 = wff("s3 = 0");
	tref inner = tau::build_wff_and(s2, s3);
	tref phi = tau::build_wff_and(s1, inner);     // right-nested: `inner` is a spine node
	REQUIRE(ap::find<node_t, ap::table::atoms_memo>(inner) == nullptr);
	CHECK(ap::atoms<node_t>(phi).size() == 3);
	for (tref m : ap::members<node_t>(phi))
		CHECK(ap::find<node_t, ap::table::atoms_memo>(m) != nullptr);
	CHECK(ap::find<node_t, ap::table::atoms_memo>(phi) != nullptr);
	CHECK(ap::find<node_t, ap::table::atoms_memo>(inner) == nullptr);
	// Asked about directly it is a root and gets its row.
	CHECK(ap::atoms<node_t>(inner).size() == 2);
	CHECK(ap::find<node_t, ap::table::atoms_memo>(inner) != nullptr);
	// A spine node that has a row is not entered again, and its members are
	// still what a chain top above it reads.
	tref s0 = wff("s0 = 0");
	CHECK(ap::atoms<node_t>(tau::build_wff_and(s0, inner)).size() == 3);
}

// --- GC (last: a sweep rebuilds every table in the process) ----------------------------

TEST_CASE("gc: an atoms row survives a sweep with a live key, its trimmed atoms pinned") {
	tref phi = wff("g1 = 0 && g2 = 0");
	const trefs& as = ap::atoms<node_t>(phi);
	REQUIRE(as.size() == 2);
	// The row holds TRIMMED atoms; the first member carries its sibling in
	// `phi`, so its trimmed twin is NOT a subtree of the key and lives only
	// through the row's for_each_tref.
	tref a0 = as[0], a1 = as[1];
	htref keep_phi = tau::geth(phi);
	std::unordered_set<tref> keep;
	tau::gc(keep);
	const auto* row = ap::find<node_t, ap::table::atoms_memo>(phi);
	REQUIRE(row != nullptr);
	REQUIRE(row->items.size() == 2);
	CHECK(row->items[0] == a0);
	CHECK(row->items[1] == a1);
	CHECK(ap::has_atom<node_t>(phi, wff("g1 = 0")));
	CHECK(ap::has_atom<node_t>(phi, wff("g2 = 0")));
}

// --- φ[x ← t] -------------------------------------------------------------------

TEST_CASE("subst_var: every free occurrence, and a reference argument re-simplified") {
	tref x = vr("x");
	tref phi = wff("f(x) && x & u1 = 0");
	REQUIRE(ap::members<node_t>(phi).size() == 2);
	// Every free occurrence, inside the reference as well — the one rewrite
	// that enters one (§4).
	tref res = ap::subst_var<node_t>(phi, x, bf("z"));
	CHECK(!in_fv(res, x));
	CHECK(in_fv(res, vr("z")));
	CHECK(ap::is_member<node_t>(res, wff("f(z)")));
	CHECK(ap::is_member<node_t>(res, wff("u1 & z = 0")));
	// THE HOOK: an argument the rewrite changed comes back through
	// `SIMPLIFY_TERM`, so a witness that folds inside the argument folds
	// there — `u1·(u1′ ∪ u2)` is the function `u1·u2` by per-path
	// contradiction, which no construction hook does.
	tref res2 = ap::subst_var<node_t>(phi, x, bf("u1 & (u1' | u2)"));
	CHECK(ap::is_member<node_t>(res2, wff("f(u1 & u2)")));
	// Every atom the rewrite changed goes through `SIMPLIFY_ATOM` (§3), so
	// `u1·(u1′ ∪ u2)·u1 = 0` folds to `u1·u2 = 0` as well.
	CHECK(ap::is_member<node_t>(res2, wff("u1 & u2 = 0")));
	// A formula the variable is not free in is the same node.
	CHECK(ap::subst_var<node_t>(wff("f(u1)"), x, bf("z")) == wff("f(u1)"));
}

TEST_CASE("subst_var: an occurrence a binder below binds is left alone") {
	tref x = vr("x");
	// The binder is built over the very node the free occurrence is, which
	// no parse reproduces: the parser gives every bound variable an id of
	// its own.
	tref inner = tau::build_wff_ex(x, wff("x & b = 0"), false);
	tref phi = tau::build_wff_and(wff("x & a = 0"), inner);
	REQUIRE(in_fv(phi, x));
	tref res = ap::subst_var<node_t>(phi, x, bf("c"));
	CHECK(res != phi);
	CHECK(!in_fv(res, x));
	CHECK(ap::is_member<node_t>(res, wff("a & c = 0")));
	// The unit is the formula it was, bound occurrence included.
	tref u = member_where(res, is_child_quantifier<node_t>);
	REQUIRE(u != nullptr);
	CHECK(same(u, inner));
}

TEST_CASE("subst_var: in the backed regime the rewrite composes a stored BDD") {
	tref y = vr("y");
	tref phi = ap::prepare_terms<node_t>(wff("x & y | x' & z = 0"));
	REQUIRE(has_bdd_id(phi));
	// `y` is a decision variable, so the rewrite is a compose inside the
	// BDD, and the term keeps its backing.
	tref res = ap::subst_var<node_t>(phi, y, bf("a"), ap::regime::backed);
	CHECK(has_bdd_id(res));
	CHECK(!in_fv(res, y));
	CHECK(in_fv(res, vr("a")));
	// The order is the library's, so the result is the BDD the same formula
	// prepares to: one node, by interning.
	CHECK(res == ap::prepare_terms<node_t>(wff("x & a | x' & z = 0")));
}

TEST_CASE("subst_var: a backed replacement composes as its own BDD, and a leaf receives its spelling") {
	using th = term_handle<node_t>;
	using tb = tau_term_bdd<node_t>;
	tref x = vr("x");
	tref t = th::convert_to_tau_node(bf("a & b"));
	REQUIRE(th::is_bdd_backed(t));
	// `x` a decision variable alone: one compose, the BDD the same formula
	// prepares to.
	tref phi = ap::prepare_terms<node_t>(wff("x & y | x' & z = 0"));
	CHECK(ap::subst_var<node_t>(phi, x, t, ap::regime::backed)
		== ap::prepare_terms<node_t>(wff("a & b & y | (a & b)' & z = 0")));
	// `x` inside a reference too: the leaf takes the replacement spelled,
	// so no leaf of the result holds a `BDD_ID`.
	tref psi = ap::prepare_terms<node_t>(wff("x & r(x) | x' & z = 0"));
	tref res = ap::subst_var<node_t>(psi, x, t, ap::regime::backed);
	CHECK(!in_fv(res, x));
	CHECK(in_fv(res, vr("a")));
	tref l = tau::trim_right_sibling(tau::get(res)[0].first());
	REQUIRE(th::is_bdd_backed(l));
	size_t leaves = 0, backed_leaves = 0;
	auto count = [&](tb::ref n, bool is_leaf) {
		if (is_leaf) ++leaves,
			backed_leaves += has_bdd_id(tb::get_var_term(n));
		return true;
	};
	tb::visit_nodes(th::convert_to_handle(l).get(), count);
	CHECK(leaves == 1);                   // r(a·b)
	CHECK(backed_leaves == 0);
}

TEST_CASE("subst_var: a chain the rewrite closes folds through the constructor") {
	tref x = vr("x");
	// ∀w (w ∪ x) under x ← 0 is ∀w w, closed: the constructor folds it to
	// 0, which takes the argument's product with it.
	tref phi = wff("f(a & fall w (w | x)) && u = 0");
	tref res = ap::subst_var<node_t>(phi, x, bf("0"));
	tref ref = member_where(res, is_child<node_t, tau::wff_ref>);
	REQUIRE(ref != nullptr);
	CHECK(tau::get(ref).find_top([](tref m) {
		return tau::get(m).is(tau::bf_fall); }) == nullptr);
	tref arg = tau::get(ref).find_top([](tref m) {
		return tau::get(m).is(tau::ref_arg); });
	REQUIRE(arg != nullptr);
	CHECK(tau::get(tau::get(arg).first()).equals_0());
	CHECK(ap::is_member<node_t>(res, wff("u = 0")));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("subst_atom: in bv[1] every spelling of the atom's key, by its parity") {
	const tref a = wff("x:bv[1] = 0"), b = wff("y:bv[1] = 0");
	// `x = 1` and `x′ = 0` read as `¬a`, `x′ = 1` as `a`
	CHECK(same(ap::subst_atom<node_t>(wff(
		"x:bv[1] = 0 && (x:bv[1] = 1 || y:bv[1] = 0)"), a, true), b));
	CHECK(same(ap::subst_atom<node_t>(wff(
		"x:bv[1]' = 0 || y:bv[1] = 0"), a, true), b));
	CHECK(tau::get(ap::subst_atom<node_t>(wff(
		"x:bv[1]' = 1 || y:bv[1] = 0"), a, true)).equals_T());
	// the key need not occur: its negative spelling is found and erased
	const tref one = wff("x:bv[1] = 1 && y:bv[1] = 0");
	CHECK(ap::has_atom<node_t>(one, a));
	CHECK(tau::get(ap::subst_atom<node_t>(one, a, true)).equals_F());
	CHECK(same(ap::subst_atom<node_t>(one, a, false), b));
	// backed sides, the complement on the other side
	const tref ba = ap::prepare_terms<node_t>(wff("x:bv[1] & y:bv[1] = 0"));
	const tref bphi = ap::prepare_terms<node_t>(wff(
		"(x:bv[1] & y:bv[1])' = 0 && z:bv[1] = 0"));
	CHECK(same(ap::subst_atom<node_t>(bphi, ba, false),
		ap::prepare_terms<node_t>(wff("z:bv[1] = 0"))));
	// no spelling of the key: untouched
	const tref none = wff("y:bv[1] = 1");
	CHECK(!ap::has_atom<node_t>(none, a));
	CHECK(ap::subst_atom<node_t>(none, a, true) == none);
}

TEST_CASE("subst_var: an order atom the rewrite makes constant folds") {
	// `0` and `1` are the least and the greatest value of bv[3], and the
	// construction hooks fold a constant-only atom (§3 `SIMPLIFY_ATOM`).
	auto typed = [](const char* src) {
		auto rr = get_nso_rr(src);
		REQUIRE(rr.has_value());
		return rr.value().main->get();
	};
	const size_t bv3 = bv_type_id<node_t>(3);
	for (const auto& [src, below] : {
		std::pair{ "x:bv[3] < { 2 }:bv[3].", true },
		std::pair{ "{ 2 }:bv[3] < x:bv[3].", false } })
	{
		CAPTURE(src);
		const tref phi = typed(src);
		const trefs& fv = get_free_vars<node_t>(phi);
		REQUIRE(fv.size() == 1);
		const tref at_0 = ap::subst_var<node_t>(phi, fv[0], _0<node_t>(bv3));
		const tref at_1 = ap::subst_var<node_t>(phi, fv[0], _1<node_t>(bv3));
		CHECK(tau::get(at_0).equals_T() == below);
		CHECK(tau::get(at_0).equals_F() == !below);
		CHECK(tau::get(at_1).equals_T() == !below);
		CHECK(tau::get(at_1).equals_F() == below);
	}
}

TEST_CASE("subst_var: in the backed regime a leaf the rewrite collapses to a branching side comes back stored") {
	using th = term_handle<node_t>;
	const size_t bv8 = bv_type_id<node_t>(8);
	const tref x = tau::build_bf_variable("x", bv8);
	const tref y = tau::build_bf_variable("y", bv8);
	for (const uint64_t c : { 3u, 0u }) {
		CAPTURE(c);
		const tref k = pack_modular_constant<node_t>(bv8,
			modular_word(8, c).to_bits());
		// `x ⊞ y` is one leaf, so `prepare_terms` leaves the side plain;
		// `x ← 0` folds it to `y`, a decision variable.
		const tref phi = ap::prepare_terms<node_t>(
			build_bf_eq<node_t>(build_bf_add<node_t>(x, y), k));
		REQUIRE(!th::is_bdd_backed(tau::get(phi)[0].first()));
		const tref res = ap::subst_var<node_t>(phi, tau::trim(x),
			_0<node_t>(bv8), ap::regime::backed);
		REQUIRE(tau::get(res).child_is(tau::bf_eq));
		CHECK(th::is_bdd_backed(tau::get(res)[0].first()));
		// `y` spells as itself, its cofactors being `1` and `0`
		CHECK(matches_tree_mod_and_or(th::convert_to_tau_terms(res),
			build_bf_eq<node_t>(y, k)));
	}
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
