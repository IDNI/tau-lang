// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// End-to-end tests for src/anti_prenex/anti_prenex.h: the whole pipeline on
// one formula, claiming the phases AROUND the push — the push itself is
// claimed in tests/unit/test_anti_prenex_layer4.cpp. Spec: anti_prenex.md §3
// (ANTI_PRENEX's phase list, TRY_WITNESS_DEEP, RESOLVE_FUNCTIONAL_PLAIN,
// NORMALIZE_OPERATORS, FUSE_NEGATIONS), §1's `keep_functional` row.
//
// What the cases claim, observed through node identity, comparison up to ∧/∨
// order (`matches_tree_mod_and_or`) and predicates over the output — never
// through an output string:
//  1. every input comes out as the result worked out by hand from the spec.
//     Running the pipeline on its own output is not claimed to give the same
//     node back: what a run hands back re-wrapped, phase 5's `SIMPLIFY` may
//     fold further.
//  2. the output leaves with its negations fused (`FUSE_NEGATIONS`): a
//     disequation is spelled `t != 0`.
//  3. binder ids are canonical: `canonicalise_binder_ids` of the output is
//     the output.
//  4. phase 2 is visible end to end — a pin deletes its binder — while a
//     witness the spec's conditions bar is not taken.
//  5. phase 1 resolves a functional-quantifier chain under the default
//     callback and keeps it under a keep-all one, which is handed the chain
//     NODE (its prefix read off with `strip_chain`).
//  6. a formula with NO QUANTIFIER of either kind after phase 1 — formula
//     binder or functional — is returned there as phase 1 simplified it.
//  7. §5 block setup: a block variable with no type is an error of the call,
//     and a binder over a time variable is dropped.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END, and
// juxtaposition is conjunction, so `ex x (...)` is spelled with its own
// parentheses wherever the body must stop.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/anti_prenex.h"

#include <sstream>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using tb = tau_term_bdd<node_t>;

/// Hand-built variables are TYPED: §7's table has no row for an untyped
/// block and `method` Debug-asserts on one. A parsed input gets its type
/// from inference.
tref bvar(const char* name) {
	return tau::build_bf_variable(name, tau_type_id<node_t>());
}
tref fvar(const char* name) {
	return tau::build_variable(name, tau_type_id<node_t>());
}

/// The term reference `q(arg)`, built over a built argument as this file
/// builds its typed variables.
tref qref(tref arg) {
	return tau::get(tau::bf, tau::get(tau::bf_ref,
		tau::build_ref("q", trefs{ arg })));
}

tref eq(tref l, tref r)   { return tau::build_bf_eq(l, r); }
tref eq0(tref t)          { return tau::build_bf_eq_0(t); }
tref neq(tref l, tref r)  { return tau::build_bf_neq(l, r); }
tref neg(tref n)          { return tau::build_wff_neg(n); }
tref conj(tref l, tref r) { return tau::build_wff_and(l, r); }
tref disj(tref l, tref r) { return tau::build_wff_or(l, r); }

tref land(tref l, tref r) { return tau::build_bf_and(l, r); }
tref lor(tref l, tref r)  { return tau::build_bf_or(l, r); }
tref lneg(tref t)         { return tau::build_bf_neg(t); }

tref ex(const char* v, tref body) {
	return tau::build_wff_ex(fvar(v), body, false);
}
tref all_(const char* v, tref body) {
	return tau::build_wff_all(fvar(v), body, false);
}

/// A parsed `wff`, the shape the pipeline meets in production.
tref wff(const char* s) {
	tref t = tau::get(s, parse_wff()).value_or(nullptr);
	REQUIRE(t != nullptr);
	return t;
}

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

tref pipeline(tref phi) { return ap::anti_prenex<node_t>(phi).value(); }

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

bool holds_var(tref n, const char* name) {
	return ap::fv_meets<node_t>(n, ap::block{ fvar(name) });
}

/// FUSE_NEGATIONS (§3): every `¬` left in @p n sits directly over a reference.
bool fused_nnf(tref n) {
	bool fused = true;
	auto check = [&fused](tref m) {
		const auto& t = tau::get(m);
		if (t.child_is(tau::wff_neg) && !is_child<node_t>(
			tau::trim_right_sibling(t[0].first()), tau::wff_ref))
				return fused = false;
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return fused;
}

/// The claims every run makes: fused NNF and canonical binder ids (§3's
/// phase 5 close).
tref anti_prenexed(tref phi) {
	tref got = pipeline(phi);
	CHECK(fused_nnf(got));
	CHECK(ap::canonicalise_binder_ids<node_t>(got) == got);
	return got;
}

} // namespace

TEST_SUITE("anti_prenex/layer2") {

TEST_CASE("closed parts project every run in the original order") {
	const tref xy = eq(bvar("x"), bvar("y"));
	const tref zw = eq(bvar("z"), bvar("w"));
	auto prefix = [](tref m) {
		return all_("x", ex("y", all_("z", ex("w", m)))); };
	trefs seen;
	auto collect = [&](tref q) {
		CHECK(get_free_vars<node_t>(q).empty());
		seen.push_back(q);
		return q;
	};
	using ap::anti_prenex_detail::fold_closed;
	fold_closed<node_t>(prefix(conj(xy, zw)), collect);
	REQUIRE(seen.size() == 2);
	CHECK(same(seen[0], all_("x", ex("y", xy))));
	CHECK(same(seen[1], all_("z", ex("w", zw))));
	// One outer variable ties the two blocks together.
	seen.clear();
	const tref tied = prefix(conj(conj(xy, zw), eq(bvar("x"), bvar("w"))));
	fold_closed<node_t>(tied, collect);
	REQUIRE(seen.size() == 1);
	CHECK(same(seen.front(), tied));
	// Negation exchanges the two junctions and both binder kinds.
	seen.clear();
	fold_closed<node_t>(neg(prefix(conj(xy, zw))), collect);
	REQUIRE(seen.size() == 2);
	CHECK(is_child<node_t>(seen.front(), tau::wff_ex));
}

TEST_CASE("a residual cannot decide a sibling or hide an absorbing truth") {
	const tref u = ex("x", eq0(bvar("x")));
	const tref v = all_("y", eq0(bvar("y")));
	for (const bool first : { true, false }) {
		for (const bool all : { true, false }) {
			const tref a = first ? u : v, b = first ? v : u;
			const tref q = all ? conj(a, b) : disj(a, b);
			for (const bool truth : { true, false }) {
				auto owner = [&](tref c) {
					return same(c, u) ? c : truth ? tau::_T() : tau::_F();
				};
				const tref out = ap::anti_prenex_detail::fold_closed<node_t>(q, owner);
				if (truth == all) CHECK(same(out, u));
				else CHECK(same(out, truth ? tau::_T() : tau::_F()));
			}
		}
	}
}

// --- 1. the pipeline runs end to end ----------------------------------------------

TEST_CASE("P1: parsed inputs with binders come out as worked out and "
	"canonically bound") {
	const std::vector<std::pair<const char*, const char*>> cases{
		// a pin under one binder: `x = t` is strict, and whichever of its
		// variables phase 1 propagates, phase 2 takes `x ← t`
		{ "ex x (x = t && (x | a) = 0)", "a | t = 0" },
		// the body runs to the right end, so `∀y` sits inside `∃x`;
		// dualised, `y` only raises the truth, `y := 1` gives `T`, and `F`
		// negated back decides the conjunction
		{ "ex x ((x & b) = 0 && (x | a) = 0) && all y (y | c) = 0", "F" },
		// a disjunction of conjunctions under a binder, with a negation:
		// phase 2 descends into the one disjunct holding `x` and takes
		// its pin `x = 0`
		{ "ex x ((a = 0 && !(b = 0)) || (x = 0 && c = 0))",
			"(a = 0 && b != 0) || c = 0" },
		// a `!=` atom, which phase 1 turns into a formula negation; the
		// weak pin `x ∪ a = 0` (witness 0, residual `a = 0`) leaves
		// `a = 0 ∧ t ≠ 0`
		{ "ex x (x != t && (x | a) = 0)", "a = 0 && t != 0" },
		// a binder under a negation, so TO_NNF flips it: `∀x` over
		// `¬(x = t) ∨ ¬(x ∪ a = 0)`, whose pin `x ≠ t` phase 2 takes
		{ "!(ex x (x = t && (x | a) = 0))", "a | t != 0" },
		// nested binders of both kinds: the dualised `∀y` takes `y := 1`
		// and leaves `x = 0`, which `∃x` discharges at `x := 0`
		{ "ex x all y ((x | y | a) = 0 || (x & y) = 0)", "T" },
	};
	for (const auto& [src, want] : cases) {
		INFO("input: ", src);
		CHECK(matches_wff_mod_and_or(anti_prenexed(wff(src)), want));
	}
}

// --- 2. phase 2 end to end --------------------------------------------------------

TEST_CASE("P2: a pin deletes its binder, and a nested one too") {
	tref x = bvar("x"), w = bvar("w"), t = bvar("t");
	tref a = bvar("a"), b = bvar("b");
	// `∃x.(x = t ∧ ¬(x ∪ a = 0))` — the witness step's rewrite, then the
	// pipeline's own simplification: what is left is `ψ[x ← t]`.
	//
	// Phase 1 admits strict pins only (§3), so the pinning conjunct `x = t`
	// stays whichever of its variables it propagates, and phase 2 takes it;
	// the NEGATED sibling shows the witness reaching a term under `¬`.
	const tref one = ex("x", conj(eq(x, t), neg(eq0(lor(x, a)))));
	tref got = anti_prenexed(one);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(!holds_var(got, "x"));
	// The witness landed in the sibling's term: `t ∪ a ≠ 0`, spelled
	// from its BDD (§3 `FINISH_TERMS`) as the OR form `a ∪ t`.
	CHECK(matches_tree_mod_and_or(got, tau::build_bf_neq_0(lor(a, t))));
	// Nested: the outer rewrite substitutes into the inner binder's body
	// (§4), and the inner binder falls in the same pass.
	const tref nested = ex("x", conj(eq(x, t),
		ex("w", conj(eq(w, b), neg(eq0(lor(lor(x, w), a)))))));
	tref r = anti_prenexed(nested);
	CHECK(!holds(r, tau::wff_ex));
	// Spelled from its BDD (§3 `FINISH_TERMS`): `a`, `b`, `t` in the global
	// order, each node with cofactor 1 on top, so the OR form gives the
	// flat disjunction `a ∪ (b ∪ t)`.
	CHECK(same(r, tau::build_bf_neq_0(lor(a, lor(b, t)))));
}

TEST_CASE("P3: no witness fires on the spec's counterexamples") {
	tref x = bvar("x"), y = bvar("y"), z = bvar("z"), a = bvar("a");
	// `∃x ∀y.(x = y ∧ …)` and `∃x ∀y ∃z.(x = z ∧ z = y)`: condition (c)
	// bars a witness bound past the kind flip (§3). The first one's second
	// conjunct is negated for the reason P2 gives — a positive one would be
	// dissolved by phase 1's propagation before phase 2 ever looks.
	//
	// NO WITNESS FIRES on either, which is what this case is about; what
	// is left of them is decided by phase 4, not rewritten by phase 2.
	// The first: `∀y. x = y` holds for no `x` in a BA with more than one
	// element, so the answer is `F` and no binder stands.
	const tref one = ex("x", all_("y", conj(eq(x, y), neg(eq0(lor(y, a))))));
	tref got = anti_prenexed(one);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(!holds(got, tau::wff_all));
	CHECK(tau::get(got).equals_F());
	// The second one the same way — `x = z ∧ z = y` forces `x = y`, and
	// `∃x ∀y. x = y` is `F` in any BA with more than one element.
	const tref two = ex("x", all_("y", ex("z", conj(eq(x, z), eq(z, y)))));
	tref r = anti_prenexed(two);
	CHECK(tau::get(r).equals_F());
	// The case-pin counterexample: past the flip the branch CHOICE may not
	// depend on the inner variable, so no witness fires. `y = 0` forces
	// `x = 0` and `y = 1` forces `x = 1`, so no `x` serves every `y`: `F`.
	const tref guard = disj(conj(eq0(y), eq0(x)),
		conj(neg(eq0(y)), eq0(lneg(x))));
	tref g = anti_prenexed(ex("x", all_("y", guard)));
	CHECK(!holds(g, tau::wff_ex));
	CHECK(!holds(g, tau::wff_all));
	CHECK(tau::get(g).equals_F());
}

// --- 3. phase 1 and the callback --------------------------------------------------

TEST_CASE("P4: a functional-quantifier chain is resolved at phase 1, or kept") {
	tref x = bvar("x"), b = bvar("b"), y = tau::trim(bvar("y"));
	// `∀_y (y ∪ q(z))` inside a term, under a binder. Its piece holds `z`
	// free in a reference, so a kept chain is not folded when phase 4
	// slides it (§1).
	const tref chain = tb::build_functional_quantifiers(
		{{ y, tb::all }}, lor(bvar("y"), qref(bvar("z"))));
	REQUIRE(tau::get(chain).child_is(tau::bf_fall));
	const tref phi = ex("x", conj(eq0(land(x, b)), eq0(lor(x, chain))));
	REQUIRE(holds(phi, tau::bf_fall));
	// Default callback: keep nothing, so the chain is resolved away.
	tref got = pipeline(phi);
	CHECK(fused_nnf(got));
	CHECK(!holds(got, tau::bf_fall));
	CHECK(!holds(got, tau::bf_fex));
	// Keep-all: the chain stays, and the callback is handed the chain NODE
	// — its canonical prefix is read off with `strip_chain` (§3, §1's
	// `keep_functional` row). The subscript is NOT `y` any more: phase 0
	// canonicalises functional-quantifier subscripts too, so what the
	// callback sees is the canonical chain, one `∀` deep.
	std::vector<tb::quants> seen;
	auto keep_all = [&seen](tref n) {
		seen.push_back(ap::strip_chain<node_t>(n).first);
		return true;
	};
	tref kept = ap::anti_prenex<node_t>(phi, keep_all).value();
	CHECK(holds(kept, tau::bf_fall));
	REQUIRE(seen.size() >= 1);
	CHECK(seen[0].size() == 1);
	CHECK(seen[0][0].second == tb::all);
	CHECK(tau::get(seen[0][0].first).is(tau::variable));
}

// --- 4. the exit without a quantifier --------------------------------------------

TEST_CASE("P5: without a quantifier the input leaves phase 1 simplified") {
	tref a = bvar("a"), b = bvar("b"), y = tau::trim(bvar("y"));
	// `a ∪ a` folds to `a` at construction, so the input is
	// `a = 0 ∧ a ≠ b`: `≠` becomes `¬(a = b)`, and the strict pin `a = 0`
	// rewrites it to `¬(0 = b)`, whose sum `b` decides nothing; the exit
	// fuses it to `0 ≠ b`.
	const tref plain = conj(eq0(lor(a, a)), neq(a, b));
	const tref got_plain = pipeline(plain);
	CHECK(fused_nnf(got_plain));
	CHECK(matches_tree_mod_and_or(got_plain,
		conj(eq0(a), neq(_0<node_t>(tau_type_id<node_t>()), b))));
	// A chain phase 1 resolves leaves no quantifier, so this formula leaves
	// there too: `∀_y(y ∪ z)` is `(0 ∪ z)·(1 ∪ z)`, that is `z`.
	const tref chain = tb::build_functional_quantifiers(
		{{ y, tb::all }}, lor(bvar("y"), bvar("z")));
	const tref only_chain = eq0(lor(a, chain));
	REQUIRE(holds(only_chain, tau::bf_fall));
	tref got = pipeline(only_chain);
	CHECK(matches_tree_mod_and_or(got, eq0(lor(a, bvar("z")))));
	// Under a keep-all callback phase 1 keeps it, and phase 4's conversion
	// slides it: its piece is closed and folds whatever the callback says
	// (§1), `∀_y(y ∪ z)` being `z`.
	auto keep_all = [](tref) { return true; };
	const tref kept = ap::anti_prenex<node_t>(only_chain, keep_all).value();
	CHECK(!holds(kept, tau::bf_fall));
	CHECK(matches_tree_mod_and_or(kept, eq0(lor(a, bvar("z")))));
	// A chain whose piece keeps `z` free inside a reference stays under the
	// keep-all callback.
	const tref hidden = tb::build_functional_quantifiers(
		{{ y, tb::all }}, lor(bvar("y"), qref(bvar("z"))));
	CHECK(holds(ap::anti_prenex<node_t>(eq0(lor(a, hidden)),
		keep_all).value(), tau::bf_fall));
}

// --- 5. a `!=` through the pipeline -----------------------------------------------

TEST_CASE("P6: a `!=` leaves fused, over the equation the push wrote") {
	tref x = bvar("x"), t = bvar("t"), a = bvar("a");
	const tref phi = ex("x", conj(neq(x, t), eq0(lor(x, a))));
	REQUIRE(holds(phi, tau::bf_neq));
	tref got = anti_prenexed(phi);
	// The exit fuses each negation into its atom (§3 `FUSE_NEGATIONS`). The
	// weak pin `x ∪ a = 0` (witness 0, residual `a = 0`) takes `x`.
	CHECK(holds(got, tau::bf_neq));
	CHECK(!holds(got, tau::wff_neg));
	CHECK(holds(got, tau::bf_eq));
	CHECK(matches_tree_mod_and_or(got, conj(eq0(a), tau::build_bf_neq_0(t))));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("P6b: a fused order literal meets its complement's spelling in "
	"phase 1") {
	// `c ≮ 1` is `¬(c < 1)` before NNF, so phase 1 spells it `¬(c = 0)`
	// beside `c = 0` from `c < 1`: the disjunction joins to `T`, and the
	// pin `x = 3` then discharges the binder.
	const tref phi = wff("ex x (x:bv[8] = { 3 }:bv[8] && (c:bv[8] < { 1 }:bv[8]"
		" || c:bv[8] !< { 1 }:bv[8]))");
	CHECK(tau::get(anti_prenexed(phi)).equals_T());
}
#endif // TAU_PACK_HAS_BA_BV

// --- 6. block setup: typing and time binders -------------------------------------

TEST_CASE("P7: a block over an untyped variable is an error of the call") {
	const size_t untyped = untyped_type_id<node_t>();
	auto var = [untyped](const char* n) {
		return tau::build_bf_variable(n, untyped);
	};
	// `x` is binate, so it reaches the block setup instead of leaving by
	// the unate deletion.
	tref x = var("x"), a = var("a"), b = var("b");
	const tref phi = tau::build_wff_ex(
		tau::build_variable("x", untyped),
		conj(eq0(land(x, a)), neg(eq0(land(x, b)))), false);
	auto r = ap::anti_prenex<node_t>(phi);
	REQUIRE(r.has_error());
	CHECK(!ap::call_failed());
	std::ostringstream os;
	r.print(os);
	CHECK(os.str().find("no type") != std::string::npos);
	CHECK(os.str().find("finite sweep") == std::string::npos);
}

TEST_CASE("P7b: an untyped unate variable is an error of the call") {
	const size_t untyped = untyped_type_id<node_t>();
	auto var = [untyped](const char* n) {
		return tau::build_bf_variable(n, untyped);
	};
	// `x` is unate, so the unate deletion would remove it before any
	// later check.
	const tref phi = tau::build_wff_ex(
		tau::build_variable("x", untyped),
		neg(eq0(land(var("x"), var("a")))), false);
	auto r = ap::anti_prenex<node_t>(phi);
	REQUIRE(r.has_error());
	CHECK(!ap::call_failed());
	std::ostringstream os;
	r.print(os);
	CHECK(os.str().find("no type") != std::string::npos);
}

TEST_CASE("a false closed part cannot hide a missing binder type") {
	const auto bad = untyped_type_id<node_t>();
	const tref malformed = tau::build_wff_ex(tau::build_variable("z", bad),
		eq0(tau::build_bf_variable("z", bad)), false);
	const tref no = all_("x", eq0(bvar("x")));
	CHECK(ap::anti_prenex<node_t>(conj(no, malformed)).has_error());
	CHECK(ap::anti_prenex<node_t>(conj(malformed, no)).has_error());
}

TEST_CASE("P8: a binder over a time variable is dropped") {
	// A constraint holds a `ctnvar`, which is no free variable, so the
	// binder binds nothing.
	const tref phi = wff("ex t [t > 3]");
	REQUIRE(holds(phi, tau::wff_ex));
	const tref got = ap::anti_prenex<node_t>(phi).value();
	CHECK(!holds(got, tau::wff_ex));
	CHECK(holds(got, tau::ctn_gt));
}

} // TEST_SUITE
