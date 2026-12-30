// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/normalisers/nnf.h.
// Spec: anti_prenex.md §3 TO_NNF / NEG (factored) / NORMALIZE_OPERATORS,
// §1 `neg(φ)`, invariant 4.
//
// Invariant 4 is the suite's standing claim: no output holds a `bf_neq` or a
// negated/mirrored order operator ANYWHERE, binder bodies included.
// `no_fused_atoms` below walks the whole tree, and every case that builds
// something runs it.
//
// The construction hooks are ON: they fold `¬T`, `¬F` and `¬¬` at
// construction, so a case that means to observe TO_NNF's own rules keeps its
// input clear of those.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/foundations/terms.h"
#include "anti_prenex/normalisers/nnf.h"

#include <algorithm>
#include <array>
#include <string>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

tref bvar(const char* name) {
	return tau::build_bf_variable(name, tau_type_id<node_t>());
}

/// The atom `<name> = 0`.
tref atom(const char* name) { return tau::build_bf_eq_0(bvar(name)); }

/// A formula-level variable, for a binder.
tref fvar(const char* name) {
	return tau::build_variable(name, tau_type_id<node_t>());
}

tref neg(tref n)          { return tau::build_wff_neg(n); }
tref conj(tref l, tref r) { return tau::build_wff_and(l, r); }
tref disj(tref l, tref r) { return tau::build_wff_or(l, r); }

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

trefs members(tref n) { return ap::members<node_t>(n); }

tref nnf(tref n)  { return ap::to_canonically_factored_nnf<node_t>(n); }
tref neg_nnf(tref n) { return ap::canonically_factored_neg<node_t>(n); }

tref ite(tref g, tref a, tref b) { return tau::build_wff_conditional(g, a, b); }

/// The 3-conjunct guard `x = 0 ∧ y = 0 ∧ z = 0`.
tref guard3(const char* x, const char* y, const char* z) {
	return conj(conj(atom(x), atom(y)), atom(z));
}

/// Its complement `¬x ∨ ¬y ∨ ¬z`, the ONE part it is in the other branch.
tref guard3_bar(const char* x, const char* y, const char* z) {
	return disj(disj(neg(atom(x)), neg(atom(y))), neg(atom(z)));
}

/// `guard_size_max` for the scope of one case, restored on the way out.
struct guard_limit_guard {
	const size_t saved = ap::guard_size_max;
	explicit guard_limit_guard(size_t limit) { ap::guard_size_max = limit; }
	~guard_limit_guard() { ap::guard_size_max = saved; }
};

/// Invariant 4 over a whole formula: no fused negated atom anywhere — not a
/// `bf_neq`, not one of the eight negated or mirrored order operators — and
/// binder bodies, temporal bodies and reference arguments are all walked.
bool no_fused_atoms(tref n) {
	bool clean = true;
	auto check = [&clean](tref m) {
		const auto& t = tau::get(m);
		if (t.is(tau::bf_neq) || t.is(tau::bf_nlt) || t.is(tau::bf_nlteq)
			|| t.is(tau::bf_gt) || t.is(tau::bf_gteq)
			|| t.is(tau::bf_ngt) || t.is(tau::bf_ngteq))
				return clean = false;
		return true;
	};
	auto all_of_it = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node_t>(n).search_unique(check, all_of_it, up);
	return clean;
}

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

/// `¬c` both ways: phase 1 on the raw input (a raw `¬q` complement), and
/// `NEG` of the NNF spelling (a `NEG(p)` complement). Both must give `want`
/// and be their own NNF.
void check_both_spellings(tref c, tref want) {
	tref raw = nnf(neg(c));
	tref of_nnf = neg_nnf(nnf(c));
	CHECK(raw == want);
	CHECK(of_nnf == want);
	for (tref got : { raw, of_nnf }) {
		CHECK(no_fused_atoms(got));
		CHECK(nnf(got) == got);
	}
}

#ifdef TAU_PACK_HAS_BA_BV
/// The value a closed formula folds to through the hooks and the merge of
/// constants once every variable of `xs` is set to the matching constant of
/// `vs`; nullopt when it does not fold.
std::optional<bool> value_at(tref fm, const trefs& xs, const trefs& vs) {
	for (size_t i = 0; i < xs.size(); ++i)
		fm = tau::get(fm).substitute(xs[i], vs[i]);
	fm = fuse_constants<node_t>(fm);
	if (tau::get(fm).equals_T()) return true;
	if (tau::get(fm).equals_F()) return false;
	return std::nullopt;
}

/// The constants 0 .. 2^n - 1 of bv[n].
trefs bv_values(size_t n) {
	trefs vs;
	for (size_t v = 0; v < (size_t{1} << n); ++v)
		vs.push_back(pack_value_constant<node_t>(bv_type_id<node_t>(n), v));
	return vs;
}

/// The eight order operators over `l` and `r`.
trefs order_atoms(tref l, tref r) {
	return { tau::build_bf_lt(l, r), tau::build_bf_lteq(l, r),
		tau::build_bf_nlt(l, r), tau::build_bf_nlteq(l, r),
		tau::build_bf_gt(l, r), tau::build_bf_gteq(l, r),
		tau::build_bf_ngt(l, r), tau::build_bf_ngteq(l, r) };
}
#endif

} // namespace

TEST_SUITE("anti_prenex/normalisers/nnf") {

// --- invariant 4: the negation stays at formula level ---------------------------

TEST_CASE("N1: a negated atom keeps its `¬`, never a fused operator") {
	tref a = atom("a");
	// `¬(a = 0)` is the NNF of itself: the codebase's own `to_nnf` would
	// fuse this into `a != 0`, which invariant 4 forbids.
	tref got = nnf(neg(a));
	CHECK(same(got, neg(a)));
	CHECK(no_fused_atoms(got));
	CHECK(!holds(got, tau::bf_neq));
	// Inside a chain, under a binder, and under a temporal operator too.
	tref deep = tau::build_wff_ex(fvar("x"),
		conj(neg(a), tau::build_wff_always(neg(atom("b")))), false);
	CHECK(no_fused_atoms(nnf(deep)));
	// TO_NNF never touches an atom at all; rewriting a fused one is
	// `NORMALIZE_OPERATORS`' job, in phase 1.
	CHECK(no_fused_atoms(nnf(conj(a, atom("b")))));
}

TEST_CASE("N2: `¬¬` folds and the two constants are their duals") {
	tref a = atom("a");
	// The hooks fold `¬¬` at construction, and TO_NNF agrees with them.
	CHECK(nnf(neg(neg(a))) == a);
	CHECK(tau::get(neg_nnf(tau::_T())).equals_F());
	CHECK(tau::get(neg_nnf(tau::_F())).equals_T());
	CHECK(neg_nnf(neg(a)) == a);
}

// --- De Morgan ------------------------------------------------------------------

TEST_CASE("N3: De Morgan on a 3-chain is flat and in content order") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	tref got = nnf(neg(conj(conj(a, b), c)));
	// One ∨-node with three negated members, however the input nested.
	REQUIRE(is_child<node_t>(got, tau::wff_or));
	trefs ms = members(got);
	REQUIRE(ms.size() == 3);
	for (size_t i = 1; i < ms.size(); ++i)
		CHECK(tau::subtree_less(ms[i - 1], ms[i]));
	CHECK(got == ap::canonical_or<node_t>(
		trefs{ neg(a), neg(b), neg(c) }));
	// The nesting of the input does not show in the result.
	CHECK(got == nnf(neg(conj(a, conj(b, c)))));
	CHECK(no_fused_atoms(got));
}

TEST_CASE("N4: `C = ∅` makes the disjunction fall back to De Morgan") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	// Members sharing no conjunct: the result is the ∧-chain of the
	// negated members.
	tref got = nnf(neg(disj(a, conj(b, c))));
	REQUIRE(is_child<node_t>(got, tau::wff_and));
	CHECK(got == ap::canonical_and<node_t>(
		trefs{ neg(a), nnf(neg(conj(b, c))) }));
	CHECK(members(got).size() == 2);
	CHECK(no_fused_atoms(got));
}

// --- factored negation -----------------------------------------------------------

TEST_CASE("N5: the shared conjuncts come out first (the spec's shape)") {
	tref c1 = atom("c"), c2 = atom("d"), r1 = atom("p"), r2 = atom("q");
	tref C = conj(c1, c2);
	// ¬((C ∧ r₁) ∨ (C ∧ r₂)) = ¬c₁ ∨ ¬c₂ ∨ ¬(r₁ ∨ r₂)
	tref got = nnf(neg(disj(conj(C, r1), conj(C, r2))));
	REQUIRE(is_child<node_t>(got, tau::wff_or));
	trefs ms = members(got);
	REQUIRE(ms.size() == 3);
	tref want = ap::canonical_or<node_t>(trefs{ neg(c1), neg(c2),
		ap::canonical_and<node_t>(trefs{ neg(r1), neg(r2) }) });
	CHECK(got == want);
	CHECK(no_fused_atoms(got));
}

TEST_CASE("N6: a member equal to C drops the residue") {
	tref c1 = atom("c"), r1 = atom("p");
	// ¬(c ∨ (c ∧ p)): C = {c}, the first member leaves the empty ∧ = T, so
	// the residue join is T and its ¬ is F, which drops out — leaving ¬c.
	tref got = nnf(neg(disj(c1, conj(c1, r1))));
	CHECK(same(got, neg(c1)));
	CHECK(no_fused_atoms(got));
	// The same with two shared conjuncts and one member equal to C.
	tref c2 = atom("d");
	tref C = conj(c1, c2);
	tref got2 = nnf(neg(disj(C, conj(C, r1))));
	CHECK(got2 == ap::canonical_or<node_t>(trefs{ neg(c1), neg(c2) }));
}

TEST_CASE("N6b: a factoring left with one `¬c` over a junction is pushed on") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	tref X = disj(b, c);
	// ¬((¬a ∧ X) ∨ (a ∧ X)): C = {X}, the residues ¬a and a join to T, so
	// the factoring is the single `¬X`, which must still become ¬b ∧ ¬c.
	tref in = neg(disj(conj(neg(a), X), conj(a, X)));
	tref got = nnf(in);
	CHECK(got == ap::canonical_and<node_t>(trefs{ neg(b), neg(c) }));
	CHECK(nnf(got) == got);
}

// --- binders, temporal operators, references -------------------------------------

TEST_CASE("N7: a binder flips without renaming, a temporal operator dualises") {
	tref a = atom("a");
	tref x = fvar("x");
	tref ex = tau::build_wff_ex(x, a, false);
	tref all_ = tau::build_wff_all(x, a, false);
	// `¬∃x.ψ ↦ ∀x.NEG(ψ)` and back, with the SAME bound variable node:
	// the module never renames a binder.
	tref got = nnf(neg(ex));
	REQUIRE(is_child<node_t>(got, tau::wff_all));
	CHECK(same(ap::binder_var<node_t>(got), x));
	CHECK(same(ap::binder_body<node_t>(got), neg(a)));
	CHECK(got == tau::build_wff_all(x, neg(a), false));
	tref back = nnf(neg(got));
	CHECK(back == ex);
	CHECK(nnf(neg(all_)) == tau::build_wff_ex(x, neg(a), false));
	// `¬always ψ ↦ sometimes NEG(ψ)`, and its double negation is `always`
	// again.
	tref always_ = tau::build_wff_always(a);
	tref sometimes_neg = nnf(neg(always_));
	REQUIRE(is_child<node_t>(sometimes_neg, tau::wff_sometimes));
	CHECK(sometimes_neg == tau::build_wff_sometimes(neg(a)));
	CHECK(nnf(neg(sometimes_neg)) == always_);
	CHECK(no_fused_atoms(sometimes_neg));
}

TEST_CASE("N8: a reference keeps its `¬` and is never entered") {
	tref ref = tau::get("f(x)", parse_wff()).value_or(nullptr);
	REQUIRE(ref != nullptr);
	tref got = nnf(neg(ref));
	CHECK(same(got, neg(ref)));
	CHECK(no_fused_atoms(got));
}

// --- the neg slot -----------------------------------------------------------------

TEST_CASE("N9: `neg(ψ)` is filled on the first demand and answers the second") {
	tref a = atom("slot_a"), b = atom("slot_b");
	tref psi = conj(a, b);
	// Nothing has asked yet.
	CHECK(ap::neg_of<node_t>(psi) == nullptr);
	tref first = neg_nnf(psi);
	CHECK(ap::neg_of<node_t>(psi) == first);
	// The second call is the slot, not a walk: the same node comes back.
	CHECK(neg_nnf(psi) == first);
	CHECK(first == ap::canonical_or<node_t>(trefs{ neg(a), neg(b) }));
	// And a `¬ψ` met inside a formula is answered from that slot.
	CHECK(nnf(neg(psi)) == first);
	CHECK(no_fused_atoms(first));
}

// --- what phase 1 canonicalises ----------------------------------------------------

TEST_CASE("N10: a raw positive chain comes out canonical, a canonical one is "
	"the same tref") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	// No negation anywhere: the walk still re-emits every junction through
	// the joins, which is what canonicalises phase 1's raw input (§3).
	tref raw = conj(conj(b, a), a);
	tref canonical = ap::canonical_and<node_t>(trefs{ a, b });
	CHECK(nnf(raw) == canonical);
	CHECK(nnf(canonical) == canonical);
	// Idempotent, and equal for two spellings of one member set.
	CHECK(nnf(nnf(raw)) == canonical);
	CHECK(nnf(disj(disj(c, a), b))
		== ap::canonical_or<node_t>(trefs{ a, b, c }));
	// A junction under a binder is canonicalised too.
	tref under = tau::build_wff_ex(fvar("x"), conj(b, a), false);
	CHECK(nnf(under) == tau::build_wff_ex(fvar("x"), canonical, false));
}

// --- equivalence --------------------------------------------------------------------

TEST_CASE("N11: every rewrite preserves meaning") {
	tref a = atom("a"), b = atom("b"), c = atom("c");
	const tref not_b_nor_c = ap::canonical_and<node_t>(trefs{ neg(b), neg(c) });
	const std::vector<std::pair<tref, tref>> cases{
		{ neg(conj(a, b)), ap::canonical_or<node_t>(trefs{ neg(a), neg(b) }) },
		// no shared conjunct and no guard pair: De Morgan
		{ neg(disj(a, b)), ap::canonical_and<node_t>(trefs{ neg(a), neg(b) }) },
		// `a` shared, the residue `b ∨ c` negated
		{ neg(disj(conj(a, b), conj(a, c))),
			ap::canonical_or<node_t>(trefs{ neg(a), not_b_nor_c }) },
		{ neg(conj(a, disj(b, c))),
			ap::canonical_or<node_t>(trefs{ neg(a), not_b_nor_c }) },
		{ conj(neg(a), disj(b, neg(c))), ap::canonical_and<node_t>(trefs{
			neg(a), ap::canonical_or<node_t>(trefs{ b, neg(c) }) }) },
		{ neg(neg(conj(a, disj(b, c)))), ap::canonical_and<node_t>(trefs{
			a, ap::canonical_or<node_t>(trefs{ b, c }) }) },
		{ tau::build_wff_ex(fvar("x"), neg(conj(a, b)), false),
			tau::build_wff_ex(fvar("x"), ap::canonical_or<node_t>(
				trefs{ neg(a), neg(b) }), false) },
	};
	for (const auto& [in, want] : cases) {
		tref got = nnf(in);
		CHECK(got == want);
		CHECK(no_fused_atoms(got));
		// Idempotence: the NNF of an NNF is itself.
		CHECK(nnf(got) == got);
	}
}

// --- the guard split ----------------------------------------------------------------
//
// Every case names its own atoms: the neg slot and the walk's memo outlive a
// case, and a reused node would answer from them. `want` is the expected
// positive formula canonicalised by `nnf`, which only re-emits its chains
// there (N10).

TEST_CASE("N16: a negated conditional keeps its guard: (g ∧ ¬a) ∨ (ḡ ∧ ¬b)") {
	tref g = guard3("n16x", "n16y", "n16z");
	tref gbar = guard3_bar("n16x", "n16y", "n16z");
	tref a = atom("n16a"), b = atom("n16b");
	tref want = nnf(disj(conj(g, neg(a)), conj(gbar, neg(b))));
	// A disjunction of two cases, never a conjunction of disjunctions.
	REQUIRE(is_child<node_t>(want, tau::wff_or));
	trefs ms = members(want);
	REQUIRE(ms.size() == 2);
	for (tref m : ms) CHECK(is_child<node_t>(m, tau::wff_and));
	check_both_spellings(ite(g, a, b), want);
	// The NNF spelling demanded `NEG(ḡ)` and left it in the slot.
	CHECK(ap::neg_of<node_t>(nnf(gbar)) == nnf(g));
}

TEST_CASE("N17: the guard spread over the else branch splits the other way") {
	tref g = guard3("n17x", "n17y", "n17z");
	tref gbar = guard3_bar("n17x", "n17y", "n17z");
	tref a = atom("n17a"), b = atom("n17b");
	// `¬g ? a : b` puts g's conjuncts in the else member and its raw `¬g`
	// first, so the hit comes from the first member's parts.
	check_both_spellings(ite(neg(g), a, b),
		nnf(disj(conj(gbar, neg(a)), conj(g, neg(b)))));
	// The guard given as its ∨-complement: one part in the then member.
	tref c = atom("n17c"), d = atom("n17d");
	check_both_spellings(ite(gbar, c, d),
		nnf(disj(conj(gbar, neg(c)), conj(g, neg(d)))));
}

TEST_CASE("N18: nested in the then branch, every level keeps its guard") {
	tref g1 = guard3("n18x1", "n18y1", "n18z1");
	tref g1bar = guard3_bar("n18x1", "n18y1", "n18z1");
	tref g2 = guard3("n18x2", "n18y2", "n18z2");
	tref g2bar = guard3_bar("n18x2", "n18y2", "n18z2");
	tref g3 = guard3("n18x3", "n18y3", "n18z3");
	tref g3bar = guard3_bar("n18x3", "n18y3", "n18z3");
	tref a = atom("n18a"), b = atom("n18b"), c = atom("n18c"),
		d = atom("n18d");
	// g1 ? (g2 ? (g3 ? a : b) : c) : d
	tref in = ite(g1, ite(g2, ite(g3, a, b), c), d);
	tref inner3 = disj(conj(g3, neg(a)), conj(g3bar, neg(b)));
	tref inner2 = disj(conj(g2, inner3), conj(g2bar, neg(c)));
	tref want = nnf(disj(conj(g1, inner2), conj(g1bar, neg(d))));
	check_both_spellings(in, want);
	// A disjunction at every guard level: the case under g1 holds the
	// level-2 split as one ∨ part, and that one the level-3 split.
	REQUIRE(is_child<node_t>(want, tau::wff_or));
	CHECK(std::ranges::any_of(members(want), [&](tref m) {
		return std::ranges::any_of(members(m), [&](tref p) {
			return same(p, nnf(inner2)); }); }));
	CHECK(std::ranges::any_of(members(nnf(inner2)), [&](tref m) {
		return std::ranges::any_of(members(m), [&](tref p) {
			return same(p, nnf(inner3)); }); }));
}

TEST_CASE("N19: an else-if chain, every level keeps its guard") {
	tref g1 = guard3("n19x1", "n19y1", "n19z1");
	tref g1bar = guard3_bar("n19x1", "n19y1", "n19z1");
	tref g2 = guard3("n19x2", "n19y2", "n19z2");
	tref g2bar = guard3_bar("n19x2", "n19y2", "n19z2");
	tref g3 = guard3("n19x3", "n19y3", "n19z3");
	tref g3bar = guard3_bar("n19x3", "n19y3", "n19z3");
	tref a = atom("n19a"), b = atom("n19b"), c = atom("n19c"),
		d = atom("n19d");
	// g1 ? a : g2 ? b : g3 ? c : d
	tref in = ite(g1, a, ite(g2, b, ite(g3, c, d)));
	tref inner3 = disj(conj(g3, neg(c)), conj(g3bar, neg(d)));
	tref inner2 = disj(conj(g2, neg(b)), conj(g2bar, inner3));
	tref want = nnf(disj(conj(g1, neg(a)), conj(g1bar, inner2)));
	check_both_spellings(in, want);
	REQUIRE(is_child<node_t>(want, tau::wff_or));
	CHECK(std::ranges::any_of(members(want), [&](tref m) {
		return std::ranges::any_of(members(m), [&](tref p) {
			return same(p, nnf(inner2)); }); }));
	CHECK(std::ranges::any_of(members(nnf(inner2)), [&](tref m) {
		return std::ranges::any_of(members(m), [&](tref p) {
			return same(p, nnf(inner3)); }); }));
}

TEST_CASE("N20: a branch that is a conjunction mixes with the guard's parts") {
	tref g = guard3("n20x", "n20y", "n20z");
	tref gbar = guard3_bar("n20x", "n20y", "n20z");
	tref a1 = atom("n20a1"), a2 = atom("n20a2");
	tref b1 = atom("n20b1"), b2 = atom("n20b2");
	tref in = ite(g, conj(a1, a2), conj(b1, b2));
	check_both_spellings(in, nnf(disj(
		conj(g, disj(neg(a1), neg(a2))),
		conj(gbar, disj(neg(b1), neg(b2))))));
	// And nested inside a conjunctive branch, with the guard on either side.
	tref h = guard3("n20u", "n20v", "n20w");
	tref hbar = guard3_bar("n20u", "n20v", "n20w");
	tref c = atom("n20c");
	tref in2 = ite(g, conj(c, ite(neg(h), a1, a2)), b1);
	check_both_spellings(in2, nnf(disj(
		conj(g, disj(neg(c),
			disj(conj(hbar, neg(a1)), conj(h, neg(a2))))),
		conj(gbar, neg(b1)))));
}

TEST_CASE("N21: conjuncts shared by both branches come out first, then the "
	"residue splits") {
	tref g = guard3("n21x", "n21y", "n21z");
	tref gbar = guard3_bar("n21x", "n21y", "n21z");
	tref s = atom("n21s"), a = atom("n21a"), b = atom("n21b");
	tref in = ite(g, conj(s, a), conj(s, b));
	tref want = nnf(disj(neg(s),
		disj(conj(g, neg(a)), conj(gbar, neg(b)))));
	// One flat disjunction: `¬s` and the two guarded cases.
	REQUIRE(is_child<node_t>(want, tau::wff_or));
	CHECK(members(want).size() == 3);
	check_both_spellings(in, want);
}

TEST_CASE("N22: a guard above guard_size_max falls back to De Morgan") {
	const guard_limit_guard limit(0);
	tref g = guard3("n22x", "n22y", "n22z");
	tref gbar = guard3_bar("n22x", "n22y", "n22z");
	tref a = atom("n22a"), b = atom("n22b");
	tref in = ite(g, a, b);
	// ¬(g ∧ a) ∧ ¬(¬g ∧ b), each conjunct normalised.
	tref want = nnf(conj(disj(gbar, neg(a)), disj(g, neg(b))));
	REQUIRE(is_child<node_t>(want, tau::wff_and));
	check_both_spellings(in, want);
}

TEST_CASE("N23: guards that are not complements give De Morgan") {
	tref g = guard3("n23x", "n23y", "n23z");
	tref gbar = guard3_bar("n23x", "n23y", "n23z");
	tref h = guard3("n23u", "n23v", "n23w");
	tref hbar = guard3_bar("n23u", "n23v", "n23w");
	tref a = atom("n23a"), b = atom("n23b");
	tref in = disj(conj(g, a), conj(h, b));
	tref want = nnf(conj(disj(gbar, neg(a)), disj(hbar, neg(b))));
	REQUIRE(is_child<node_t>(want, tau::wff_and));
	CHECK(nnf(neg(in)) == want);
	CHECK(neg_nnf(nnf(in)) == want);
	CHECK(no_fused_atoms(want));
}

// --- NORMALIZE_OPERATORS -------------------------------------------------------------

TEST_CASE("N12: `≠` is rewritten in every type") {
	tref x = bvar("x");
	tref neq = tau::build_bf_neq(x, bvar("y"));
	REQUIRE(is_child<node_t>(neq, tau::bf_neq));
	tref got = ap::normalize_operators<node_t>(neq);
	CHECK(!holds(got, tau::bf_neq));
	CHECK(is_child<node_t>(got, tau::wff_neg));
	CHECK(no_fused_atoms(got));
	CHECK(matches_tree_mod_and_or(got, neg(tau::build_bf_eq(x, bvar("y")))));
	// Under a connective and a binder as well.
	tref deep = tau::build_wff_ex(fvar("z"),
		tau::build_wff_and(neq, atom("a")), false);
	CHECK(no_fused_atoms(ap::normalize_operators<node_t>(deep)));
}

TEST_CASE("N13: a mirrored operator is swapped in every type") {
	// A Boolean order atom never reaches the pass: the construction hooks
	// rewrite `<`/`<=` over a type whose algebra defines no order of its own
	// into equations, so there is nothing left to normalise.
	tref bool_le = tau::build_bf_lteq(bvar("x"), bvar("y"));
	CHECK(!holds(bool_le, tau::bf_lteq));
	CHECK(no_fused_atoms(ap::normalize_operators<node_t>(bool_le)));
#ifdef TAU_PACK_HAS_BA_BV
	// The order of a bitvector type is total: `>` becomes `<`.
	tref bv_gt = tau::get("x:bv[8] > y:bv[8]", parse_wff()).value_or(nullptr);
	REQUIRE(bv_gt != nullptr);
	REQUIRE(holds(bv_gt, tau::bf_gt));
	{
		tref got = ap::normalize_operators<node_t>(bv_gt);
		CHECK(!holds(got, tau::bf_gt));
		CHECK(holds(got, tau::bf_lt));
		CHECK(no_fused_atoms(got));
	}
#endif
	// A mirrored operator over a lattice order (held only with the hooks off)
	// is swapped, `x >= y` to `y <= x`, which the hooks build as `y & x' = 0`;
	// the total-order law `¬(x < y)` is unsound there (§3).
	tref lattice_gteq = [] {
		use_hooks_guard<node_t> g(false);
		return tau::build_bf_gteq(bvar("x"), bvar("y"));
	}();
	REQUIRE(is_child<node_t>(lattice_gteq, tau::bf_gteq));
	CHECK(ap::normalize_operators<node_t>(lattice_gteq)
		== tau::build_bf_lteq(bvar("y"), bvar("x")));
	// The default instantiation, which every other caller uses, leaves no
	// `>=` either.
	CHECK(!holds(normalize_atomic_formula_operators<node_t>(lattice_gteq),
		tau::bf_gteq));
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("N14: an arithmetic order atom has one spelling") {
	// `a <= b` is `¬(b < a)` whatever the operands, and a literal is
	// rewritten with its `¬`.
	const size_t bv3 = bv_type_id<node_t>(3);
	const tref x = tau::build_bf_variable("x", bv3);
	const tref y = tau::build_bf_variable("y", bv3);
	const tref z = tau::build_bf_variable("z", bv3);
	const tref sum = tau::build_bf_add(x, y);
	const tref le = tau::build_bf_lteq(sum, z);
	CHECK(ap::normalize_operators<node_t>(le)
		== neg(tau::build_bf_lt(z, sum)));
	CHECK(ap::normalize_operators<node_t>(neg(le))
		== tau::build_bf_lt(z, sum));
	// Every operator, the constant on either side, with and without `¬`,
	// over every value of bv[1..3]: `<` alone, the same truth table.
	for (size_t n = 1; n <= 3; ++n) {
		const tref v = tau::build_bf_variable("v", bv_type_id<node_t>(n));
		const trefs vs = bv_values(n);
		for (tref c : vs) for (bool left : { false, true })
		for (tref atom : left ? order_atoms(c, v) : order_atoms(v, c))
		for (bool negated : { false, true }) {
			const tref in = negated ? neg(atom) : atom;
			const tref got = ap::normalize_operators<node_t>(in);
			CAPTURE(tau::get(in).to_str());
			CAPTURE(tau::get(got).to_str());
			CHECK(!holds(got, tau::bf_lteq));
			CHECK(no_fused_atoms(got));
			for (tref w : vs) {
				const auto want = value_at(in, { v }, { w });
				REQUIRE(want.has_value());
				CHECK(value_at(got, { v }, { w }) == want);
			}
		}
	}
}

TEST_CASE("N24: in bv[1] the NEG of an equation is its complement literal") {
	const size_t bv1 = bv_type_id<node_t>(1);
	const tref x = tau::build_bf_variable("n24x", bv1);
	const tref y = tau::build_bf_variable("n24y", bv1);
	const tref z = tau::build_bf_variable("n24z", bv1);
	const tref a = tau::build_bf_eq(x, _0<node_t>(bv1));
	const tref b = tau::build_bf_eq(y, z);
	// the disequation conversion's spelling, and back on the second NEG
	CHECK(neg_nnf(a) == single_atom_complement<node_t>(a));
	CHECK(neg_nnf(neg_nnf(a)) == a);
	CHECK(nnf(neg(b)) == single_atom_complement<node_t>(b));
	// a conditional on `x = 0`, whose else-case holds `x = 1`, keeps its
	// guards: the split pairs them as complements
	const tref abar = single_atom_complement<node_t>(a);
	const tref p = tau::build_bf_eq(y, _0<node_t>(bv1));
	const tref q = tau::build_bf_eq(z, _0<node_t>(bv1));
	const tref in = disj(conj(a, p), conj(abar, q));
	const tref got = neg_nnf(nnf(in));
	CHECK(got == nnf(disj(conj(a, single_atom_complement<node_t>(p)),
		conj(abar, single_atom_complement<node_t>(q)))));
	CHECK(no_fused_atoms(got));
}
#endif // TAU_PACK_HAS_BA_BV

TEST_CASE("N15: `<=` keeps its spelling only where the order is not total") {
	tref lattice_le = [] {
		use_hooks_guard<node_t> g(false);
		return tau::build_bf_lteq(bvar("x"), bvar("y"));
	}();
	REQUIRE(is_child<node_t>(lattice_le, tau::bf_lteq));
	CHECK(ap::normalize_operators<node_t>(lattice_le) == lattice_le);
#ifdef TAU_PACK_HAS_BA_QLT
	// qlt's order is total between points, a variable and `{1}` alike, so
	// `a <= b` takes the one spelling `¬(b < a)`.
	tref lt = tau::get("{1}:qlt < x:qlt", parse_wff()).value_or(nullptr);
	REQUIRE(lt != nullptr);
	CHECK(ap::normalize_operators<node_t>(lt) == lt);
	for (const char* src : { "x:qlt <= {1}:qlt", "{1}:qlt <= x:qlt" }) {
		tref fm = tau::get(src, parse_wff()).value_or(nullptr);
		REQUIRE(fm != nullptr);
		REQUIRE(is_child<node_t>(fm, tau::bf_lteq));
		CAPTURE(src);
		const tau& c = tau::get(fm)[0];
		CHECK(ap::normalize_operators<node_t>(fm)
			== neg(tau::build_bf_lt(c.second(), c.first())));
	}
#endif
}

TEST_CASE("N25: an equation and the same with its sides exchanged are one literal") {
	auto eq = [](const char* l, const char* r) {
		return tau::build_bf_eq(bvar(l), bvar(r)); };
	auto one = [](tref n) { return ap::one_order_of_sides<node_t>(n); };
	// As written where there is one spelling, and as first written where there are two.
	CHECK(same(one(eq("y", "x")), eq("y", "x")));
	CHECK(same(one(conj(eq("y", "x"), eq("z", "x"))), conj(eq("y", "x"), eq("z", "x"))));
	CHECK(same(one(conj(eq("y", "x"), disj(atom("z"), eq("x", "y")))),
		conj(eq("y", "x"), disj(atom("z"), eq("y", "x")))));
	// Under a negation, a binder and a temporal operator, and inside a guard.
	CHECK(tau::get(nnf(one(disj(eq("x", "y"), neg(eq("y", "x")))))).equals_T());
	CHECK(tau::get(nnf(one(conj(eq("x", "y"), neg(eq("y", "x")))))).equals_F());
	CHECK(same(one(conj(eq("x", "y"), tau::build_wff_ex(fvar("z"),
			tau::build_wff_always(conj(eq("y", "x"), atom("z"))), false))),
		conj(eq("x", "y"), tau::build_wff_ex(fvar("z"),
			tau::build_wff_always(conj(eq("x", "y"), atom("z"))), false))));
	CHECK(tau::get(nnf(one(disj(neg(conj(eq("x", "y"), eq("z", "w"))),
		conj(eq("w", "z"), eq("y", "x")))))).equals_T());
}

TEST_CASE("N26: equal Boolean functions keep the first equation, other pairings stay put") {
	// Each bit is one of the sixteen valuations, independent of Tau.
	constexpr unsigned rows[] = { 0xaaaa, 0xcccc, 0xf0f0, 0xff00 };
	const auto type = tau_type_id<node_t>();
	const tref zero = _0<node_t>(type), unit = _1<node_t>(type);
	trefs calls;
	for (tref x : { zero, unit }) for (tref y : { zero, unit })
		calls.push_back(build_bf_ref<node_t>(build_ref<node_t>("f", { x, y }), type));
	const trefs names{ bvar("x"), bvar("y"), bvar("z"), bvar("w") };
	for (const auto& letters : { names, calls }) {
		const tref a = tau::build_bf_eq_0(tau::build_bf_or(
			tau::build_bf_and(letters[0], letters[1]),
			tau::build_bf_and(letters[2], letters[3])));
		std::array<size_t, 4> order{ 0, 1, 2, 3 };
		do {
			const auto [i, j, k, l] = order;
			const tref b = tau::build_bf_eq_0(tau::build_bf_or(
				tau::build_bf_and(letters[i], letters[j]),
				tau::build_bf_and(letters[k], letters[l])));
			const bool equal = ((rows[i] & rows[j]) | (rows[k] & rows[l]))
				== ((rows[0] & rows[1]) | (rows[2] & rows[3]));
			for (bool reverse : { false, true }) {
				const tref first = reverse ? b : a, next = reverse ? a : b;
				const tref in = conj(first, disj(atom("u"), next));
				const tref out = ap::one_order_of_sides<node_t>(in);
				if (equal) CHECK(same(out, conj(first, disj(atom("u"), first))));
				else CHECK(out == in);
			}
		} while (std::next_permutation(order.begin(), order.end()));
	}
}

TEST_CASE("N27: agreement and zero difference share an atom before and after preparation") {
	const tref x = bvar("x"), y = bvar("y"), z = bvar("z");
	const tref left = tau::build_bf_and(x, tau::build_bf_or(y, z));
	const tref right = tau::build_bf_or(tau::build_bf_and(x, y), tau::build_bf_and(x, z));
	const tref a = tau::build_bf_eq(left, bvar("w"));
	const tref b = tau::build_bf_eq_0(tau::build_bf_xor(bvar("w"), right));
	// Both a and its mirror must reach b, the first of the three.
	{
		use_hooks_guard<node_t> raw(false);
		const tref mirror = tau::build_bf_eq(bvar("w"), left);
		CHECK(same(ap::one_order_of_sides<node_t>(conj(b, disj(a, mirror))),
			conj(b, disj(b, b))));
	}
	for (bool prepared : { false, true }) {
		const tref p = prepared ? ap::prepare_terms<node_t>(a) : a;
		const tref q = prepared ? ap::prepare_terms<node_t>(b) : b;
		if (prepared) REQUIRE(holds(q, tau::BDD_ID));
		CHECK(tau::get(nnf(ap::one_order_of_sides<node_t>(
			disj(p, neg(q))))).equals_T());
		CHECK(tau::get(nnf(ap::one_order_of_sides<node_t>(
			conj(p, neg(q))))).equals_F());
		// The binder and the temporal operator both survive this pass.
		const tref in = conj(p, tau::build_wff_ex(fvar("u"),
			tau::build_wff_always(conj(q, atom("u"))), false));
		const tref want = conj(p, tau::build_wff_ex(fvar("u"),
			tau::build_wff_always(conj(p, atom("u"))), false));
		CHECK(same(ap::one_order_of_sides<node_t>(in), want));
	}
}

TEST_CASE("N28: a sum of calls in a stored leaf is read like the plain term") {
	const auto type = tau_type_id<node_t>();
	const tref f = build_bf_ref<node_t>(build_ref<node_t>("f", { _0<node_t>(type) }), type);
	const tref g = build_bf_ref<node_t>(build_ref<node_t>("f", { _1<node_t>(type) }), type);
	const tref x = bvar("x");
	// At x = 0 both sides vanish, and at x = 1 both give f(0) | f(1).
	const tref p = ap::prepare_terms<node_t>(tau::build_bf_eq_0(
		tau::build_bf_and(x, tau::build_bf_or(f, g))));
	REQUIRE(holds(p, tau::BDD_ID));
	const tref q = tau::build_bf_eq_0(tau::build_bf_or(
		tau::build_bf_and(x, f), tau::build_bf_and(x, g)));
	CHECK(same(ap::one_order_of_sides<node_t>(conj(p, disj(q, atom("u")))),
		conj(p, disj(p, atom("u")))));
}

TEST_CASE("N29: parity in either order has one atom even with exponentially many paths") {
	// The same 32 inputs give the same parity. A DNF would have 2^31 products.
	use_hooks_guard<node_t> raw(false);
	trefs inputs;
	for (size_t i = 0; i < 32; ++i)
		inputs.push_back(bvar(("x" + std::to_string(i)).c_str()));
	tref l = inputs.front(), r = inputs.back();
	for (size_t i = 1; i < inputs.size(); ++i) {
		l = tau::build_bf_xor(l, inputs[i]);
		r = tau::build_bf_xor(r, inputs[inputs.size() - 1 - i]);
	}
	const tref p = tau::build_bf_eq_0(l), q = tau::build_bf_eq_0(r);
	CHECK(same(ap::one_order_of_sides<node_t>(conj(p, q)), conj(p, p)));
}

}
