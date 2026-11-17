// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// THE WHOLE PIPELINE with the conjunction's LICENSED DECOMPOSITION and its
// floor, the EXPANSION, in it. Spec: anti_prenex.md §6 (TRY_DECOMPOSE with
// FOLD_DECIDED's probe, DECOMPOSE_ARMS, EXPAND), §7 (the leaves, DISCHARGE
// under `keep_functional`, FAIL), §3 (the phases around the push, the time
// limit), invariant 5.
//
// Every case is one whole spec through `anti_prenexing::anti_prenex`, parsed
// with `get_nso_rr` so that the types come from inference — §7's table has no
// row for an untyped block. What every case claims, through node identity and
// comparison up to ∧/∨ order (`matches_wff_mod_and_or`) and never through an
// output string:
//  1. the output is the result worked out by hand from the spec (running the
//     pipeline on its own output is not claimed to give the same node back);
//  2. INVARIANT 4 — no `bf_neq`, no negated or mirrored order operator, and a
//     `¬` only directly over a formula leaf;
//  3. binder ids are canonical (§3's phase 5 close);
//  4. no free variable ESCAPED, and nothing of §1's term representation left
//     the push: a component's close is total, so no `BDD_ID` survives.
// Then ONE SHAPE CLAIM, the strict criterion: `binder_count == 0` and the
// value for an input the ladder RESOLVES. Each case's comment names the route
// its input takes.
//
// FOLD_DECIDED proves an atom `F` only in a BA with constants beyond 0 and 1
// (§6), so this suite is built over the `tau` pack of BAs, the one that
// carries `sbf`, whose constants parse as `{A}:sbf`.
//
// A case naming `L`<n> shares its input with that case of
// tests/unit/test_anti_prenex_layer5.cpp, except L18 (its second disjunction
// holds `x·z = 0` here, `x·u = 0` there) and L23 (untyped here, typed there);
// one naming `C`<n> shares with tests/unit/test_anti_prenex_decompose.cpp,
// and one naming `X`<n> with tests/unit/test_anti_prenex_expand.cpp.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/anti_prenex.h"

#include <algorithm>
#include <utility>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

tref parse(const char* sample) {
	// The engine behind `sbf`'s constants is set up before one is parsed;
	// the call is idempotent.
	bdd_init<Bool>();
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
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
/// order operator anywhere, and every `¬` sits directly over a formula LEAF —
/// an atom or a REFERENCE, which `is_atomic_fm` leaves out and NNF cannot
/// enter (§4).
bool invariant_4(tref n) {
	bool clean = true;
	auto check = [&clean](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::bf_neq) || t.is(tau::bf_nlt) || t.is(tau::bf_nlteq)
			|| t.is(tau::bf_gt) || t.is(tau::bf_gteq)
			|| t.is(tau::bf_ngt) || t.is(tau::bf_ngteq))
				return clean = false;
		if (t.child_is(tau::wff_neg)) {
			const tref under = tau::trim_right_sibling(
				t[0].first());
			if (!is_atomic_fm<node_t>(under)
				&& !is_child<node_t>(under, tau::wff_ref))
					return clean = false;
		}
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return clean;
}

/// THE CLAIMS EVERY CASE MAKES besides its own result.
tref anti_prenexed(tref phi) {
	const tref got = ap::anti_prenex<node_t>(phi).value();
	CHECK(invariant_4(got));
	CHECK(ap::canonicalise_binder_ids<node_t>(got) == got);
	CHECK(no_escape(got, phi));
	CHECK(!holds(got, tau::BDD_ID));
	return got;
}

/// THE BLOCK IS RESOLVED: the pipeline left no binder at all.
void resolved(tref got) { CHECK(binder_count(got) == 0); }

constexpr const char* l17 = "ex x ((xy = 0 || xw = 0) && xz != 0).";

/// A limit every check point is past, whenever it is reached: no case
/// depends on how fast it runs.
constexpr std::chrono::steady_clock::duration no_time =
	std::chrono::steady_clock::duration::zero();

} // namespace

TEST_SUITE("anti_prenex/layer6") {

TEST_CASE("M1: the inputs that reach the conjunction's floor resolve") {
	// L17–L23 and L26, whose comments give each route. All but L23 reach
	// EXPAND (L18 over the clause phase 1 folded); L23, untyped, is one
	// component with no negative and no X-free leaf, so §6's 2b takes it.
	// L21's all-positive first case is `T` at `x := 0` and decides every
	// ∨-join on the way up.
	// Each case `x·p = 0` beside the negated `x·q = 0` and the positives `P`
	// gives `(p ∪ P)′·q ≠ 0`. L18's `x·z = 0` under `¬(x·z = 0)` is swept
	// to `F` by phase 1, which leaves `x·k = 0` a positive of every case.
	struct row { const char* name; const char* src; const char* want; };
	const row rows[] = {
		{ "L17", l17, "!(y' z = 0) || !(w' z = 0)" },
		{ "L18", "ex x ((xy = 0 || xw = 0) && !(xz = 0) "
			"&& (xz = 0 || xk = 0)).",
			"!(k' y' z = 0) || !(k' w' z = 0)" },
		{ "L19", "ex x ((xy = 0 || v = 0) && xk != 0).",
			"(v = 0 && !(k = 0)) || !(k y' = 0)" },
		{ "L20", "ex x ((xw = 0 || v = 0) && xy != 0).",
			"(v = 0 && !(y = 0)) || !(w' y = 0)" },
		{ "L21", "ex x ((xa = 0 || xb != 0) && (xc = 0 || xd != 0) && "
			"(xe = 0 || xf != 0) && (xg = 0 || xh != 0)).", "T" },
		// the pin `x ← y` gives `y·w ≠ 0`
		{ "L22", "ex x ((x ^ y = 0 || z = 0) && xw != 0).",
			"(z = 0 && !(w = 0)) || !(w y = 0)" },
		// `x := 0`, `z := 0` and `y := 1` zero every conjunct's first or
		// second disjunct
		{ "L23", "ex x, y, z ((x a = 0 || y b = 0) "
			"&& (z c = 0 || x' d = 0) && (y' e = 0 || z' g = 0)).",
			"T" },
		// L17's answer, negated back
		{ "L26", "all x ((xy != 0 && xw != 0) || xz = 0).",
			"y' z = 0 && w' z = 0" },
	};
	for (const row& r : rows) {
		CAPTURE(r.name);
		const tref got = anti_prenexed(parse(r.src));
		resolved(got);
		CHECK(matches_wff_mod_and_or(got, r.want));
	}
}

TEST_CASE("M2: an expansion over an X-free member resolves") {
	// L19's clause. The X-free `v = 0` refuses 2b and the positive beside
	// it 2a, nothing pins `x`, and no atom is both-signed, so the floor
	// expands `x·y = 0 ∨ v = 0`: the case `v = 0` strips `v = 0` out of the
	// block and the case `x·y = 0` settles. The members tie in size and
	// content order picks the first; either way the answer is an ∨ of the
	// two cases.
	const tref got = anti_prenexed(
		parse("ex x ((xy = 0 || v = 0) && xk != 0)."));
	resolved(got);
	CHECK(matches_wff_mod_and_or(got,
		"(v = 0 && !(k = 0)) || !(k y' = 0)"));
	CHECK(is_child<node_t>(got, tau::wff_or));
	CHECK(ap::members<node_t>(got).size() == 2);
}

TEST_CASE("M3: a spanning atom is decomposed, and its arms decide T") {
	// C1's clause with `x` made binate. The X-free `a = 0` refuses 2b and
	// the negated one 2a, nothing pins `x`, and neither disjunct is a case
	// pin. `a = 0` sits at a member top of each disjunctive conjunct, once
	// per sign, and its cofactors weigh 4 against 7, so TRY_DECOMPOSE
	// takes it: the arms `a = 0 ∧ x′·z = 0` and `¬(a = 0) ∧ x·y = 0` push
	// to `a = 0` and `¬(a = 0)`, whose ∨-join is `T`.
	const tref got = anti_prenexed(
		parse("ex x ((a = 0 || xy = 0) && (a != 0 || x'z = 0))."));
	resolved(got);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("M4: the pin arm deletes its binder") {
	// C6's clause. `x = a` is taken as M3's atom is, and its term `x + a`
	// pins `x` (cofactors `a`, `a′`), witness `a`: the T-arm is `z = 0`
	// with the binder deleted, and the F-arm `¬(x = a) ∧ y = 0` pushes to
	// `y = 0`, 2a answering `∃x(x + a ≠ 0)` with `T`.
	const tref got = anti_prenexed(
		parse("ex x ((x = a || y = 0) && (x != a || z = 0))."));
	resolved(got);
	CHECK(matches_wff_mod_and_or(got, "y = 0 || z = 0"));
}

TEST_CASE("M5: two disjunctive conjuncts are expanded, and decide T") {
	// X5b's clause. The negated `x·k = 0` refuses 2b and the positives 2a,
	// nothing pins `x`, and no atom is both-signed, so the floor expands;
	// the disjunctions tie on prio and member count, and content order
	// picks one. Either way the first case re-enters and reaches a clause
	// of positives, `x·y = 0 ∧ x·z = 0` or 2b's squeeze of `x·z = 0 ∧
	// (x·y = 0 ∨ x·w = 0)`, which is `T` at `x := 0` and decides the
	// ∨-joins.
	const tref got = anti_prenexed(
		parse("ex x ((xy = 0 || xw = 0) && (xz = 0 || xk != 0))."));
	resolved(got);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("M6: a constant-false census atom is folded, and no arm is "
	"built") {
	// C4's clause, `f = x′·A ∪ x·B` over `sbf`. Phase 1's SIMPLIFY keeps
	// `f = 0`: its sum `f` is no constant, and its cofactors on `x`, `A`
	// and `B`, differ. The census refuses both fast paths and `f = 0` pins
	// nothing (`A ∪ B ≠ 1`). TRY_DECOMPOSE's census selects `f = 0`, one
	// sign in each disjunctive conjunct, and its PROBE decides it: `A·B` is
	// a nonzero constant, so `f = 0` is `F`, and `ψ[f = 0 ↦ F]` is
	// `x·y = 0`, `T` at `x := 0`, with no arm built.
	const tref got = anti_prenexed(
		parse("ex x ((((x' & {A}:sbf) | (x & {B}:sbf)) = 0 "
			"|| x & y = 0) && (((x' & {A}:sbf) | (x & {B}:sbf)) != 0 "
			"|| x & z = 0))."));
	resolved(got);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("M7: keep mode on an expanding input stays binder-free") {
	// L17's clause under a callback that keeps every chain, on M1's route:
	// EXPAND's two cases each settle whole, and under `keep_functional` the
	// leaf's DISCHARGE asks the callback ONCE on `∀_x` of the case's
	// positive and on `∃_x` of each negative condition, as built. Each yes
	// keeps its chain SLID to x's levels, where every piece is closed and
	// folds (§1): nothing is kept, no formula binder is ever built, and the
	// answer is the plain one.
	//
	// The claims are spelled out rather than taken from `anti_prenexed`:
	// what this case pins is the keep-mode run, under its own callback.
	// A push the tables answer asks no callback.
	ap::flush_solver_dependent<node_t>();
	const tref phi = parse(l17);
	size_t chains = 0;
	auto keep_all = [&chains](tref n) {
		if (!ap::strip_chain<node_t>(n).first.empty()) ++chains;
		return true;
	};
	const tref got = ap::anti_prenex<node_t>(phi, keep_all).value();
	CHECK(chains > 0);
	CHECK(!holds(got, tau::bf_fall));
	CHECK(!holds(got, tau::bf_fex));
	CHECK(binder_count(got) == 0);
	CHECK(invariant_4(got));
	CHECK(no_escape(got, phi));
	CHECK(!holds(got, tau::BDD_ID));
	CHECK(matches_wff_mod_and_or(got, "!(y' z = 0) || !(w' z = 0)"));
}

// --- the time limit (§3) -----------------------------------------------------------
// Each case flushes first: a push the tables answer reaches no check point.

/// Does the call's report carry the timeout warning?
bool timed_out(const result<tref>& r) {
	return report_has_code(r.report(), code::warning);
}

TEST_CASE("T1: past a zero limit an input that reaches the floor comes back "
	"partly pushed, with one warning") {
	// L17 reaches EXPAND (M1) and M3's clause DECOMPOSE_ARMS: the first case
	// or arm reads the clock past the limit and the call takes its graceful
	// exit; phase 5 still runs. EXPAND re-wraps its input, DECOMPOSE_ARMS
	// its two guarded arms.
	const std::pair<const char*, const char*> rows[] = {
		{ l17, "ex x ((xy = 0 || xw = 0) && !(xz = 0))." },
		{ "ex x ((a = 0 || xy = 0) && (a != 0 || x'z = 0)).",
			"ex x ((a = 0 && x'z = 0) || (!(a = 0) && xy = 0))." } };
	for (const auto& [src, want] : rows) {
		CAPTURE(src);
		const tref phi = parse(src);
		ap::flush_solver_dependent<node_t>();
		const auto r = ap::anti_prenex<node_t>(phi,
			ap::keep_no_functional<node_t>, no_time);
		REQUIRE(r.has_value());
		REQUIRE(r.value() != nullptr);
		CHECK(timed_out(r));
		size_t warnings = 0;
		for (const auto& n : r.report().nodes())
			if (n.tag == code::warning) ++warnings;
		CHECK(warnings == 1);
		CHECK(matches_tree_mod_and_or(r.value(), parse(want)));
		CHECK(invariant_4(r.value()));
		CHECK(!holds(r.value(), tau::BDD_ID));
	}
}

TEST_CASE("T2: an input that reaches no check point ignores a zero limit") {
	// `x` settles at once and the leaf eliminates it: no case, no arm and
	// no case-witness branch is built, so the clock is never read.
	const tref phi = parse("ex x (xy = 0 && xz != 0).");
	ap::flush_solver_dependent<node_t>();
	const tref got = ap::anti_prenex<node_t>(phi,
		ap::keep_no_functional<node_t>, no_time).value();
	REQUIRE(got != nullptr);
	CHECK(got == anti_prenexed(phi));
	resolved(got);
	CHECK(matches_wff_mod_and_or(got, "!(y' z = 0)"));
	CHECK(!timed_out(ap::anti_prenex<node_t>(phi,
		ap::keep_no_functional<node_t>, no_time)));
}

TEST_CASE("T3: an aborted call writes no entry for what it cut short") {
	// The inner block is eliminated, its entries written, before the outer
	// one reaches a check point and aborts. Run again without a limit, the
	// input gives what a run on flushed tables that never aborted gives.
	const tref phi = parse("ex x ((xy = 0 || xw = 0) && xz != 0 "
		"&& (ex u (ux = 0 && uv != 0))).");
	ap::flush_solver_dependent<node_t>();
	const auto cut = ap::anti_prenex<node_t>(phi,
		ap::keep_no_functional<node_t>, no_time);
	REQUIRE(cut.has_value());
	REQUIRE(cut.value() != nullptr);
	CHECK(timed_out(cut));
	const tref after = anti_prenexed(phi);
	ap::flush_solver_dependent<node_t>();
	CHECK(after == anti_prenexed(phi));
	resolved(after);
	// the inner block leaves `x′·v ≠ 0`, which each case of the outer
	// EXPAND turns into `v ≠ 0`
	CHECK(matches_wff_mod_and_or(after, "(!(y' z = 0) && !(v = 0)) "
		"|| (!(w' z = 0) && !(v = 0))"));
}

TEST_CASE("T4: a limit the call stays within changes nothing") {
	// An hour is past any ctest timeout, so every check point reads the
	// clock and lets the push through.
	const tref phi = parse(l17);
	ap::flush_solver_dependent<node_t>();
	const auto r = ap::anti_prenex<node_t>(phi,
		ap::keep_no_functional<node_t>, std::chrono::hours(1));
	CHECK(!timed_out(r));
	CHECK(r.value() == anti_prenexed(phi));
}

TEST_CASE("T5: a call made inside the callback ends by the enclosing call's "
	"deadline") {
	// The outer call's deadline is past when the callback runs, so the
	// nested call, given an hour, reaches the same check points as T1 and
	// takes its graceful exit.
	ap::flush_solver_dependent<node_t>();
	const tref inner = parse("ex x ((a = 0 || xy = 0) "
		"&& (a != 0 || x'z = 0)).");
	size_t calls = 0, timed = 0;
	const ap::keep_functional_fn<node_t> nest = [&](tref) {
		const auto r = ap::anti_prenex<node_t>(inner,
			ap::keep_no_functional<node_t>, std::chrono::hours(1));
		CHECK(r.has_value());
		++calls;
		if (timed_out(r)) ++timed;
		return false;
	};
	const auto outer = ap::anti_prenex<node_t>(parse(l17), nest, no_time);
	REQUIRE(outer.has_value());
	CHECK(timed_out(outer));
	CHECK(calls > 0);
	CHECK(timed == calls);
	// The nested calls left no state behind.
	CHECK(!ap::time_limit_expired());
	CHECK(!ap::call_failed());
	ap::flush_solver_dependent<node_t>();
	CHECK(!timed_out(ap::anti_prenex<node_t>(inner,
		ap::keep_no_functional<node_t>, std::chrono::hours(1))));
}

// --- FAIL (§7) ---------------------------------------------------------------------

TEST_CASE("F1: a call that met a FAIL is an error, past a zero limit too") {
	// No input routes a node to a method that cannot read it, so the
	// callback, asked per component inside the call, stands in for that
	// routing bug. The FAIL outranks the timeout.
	const ap::keep_functional_fn<node_t> failing = [](tref) {
		ap::fail<node_t>();
		return false;
	};
	for (const auto limit : { std::chrono::steady_clock::duration::max(),
		no_time })
	{
		ap::flush_solver_dependent<node_t>();
		const auto r = ap::anti_prenex<node_t>(parse(l17), failing,
			limit);
		CHECK(!r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
	}
	CHECK(!ap::call_failed());
}

} // TEST_SUITE
