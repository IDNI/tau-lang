// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/push/decompose.h: §6's TRY_DECOMPOSE and
// DECOMPOSE_ARMS, the licensed Boole decomposition above the conjunction's
// floor. Spec: anti_prenex.md §6 (TRY_DECOMPOSE, DECOMPOSE_ARMS,
// FOLD_DECIDED), §1 (`prio`), §3 (TRY_WITNESS's pin test), invariants 5 and
// 8.
//
// The harness is the expansion suite's: parse `∃P.ψ`, normalise `ψ` the way
// phases 1 and 3 leave it — no SIMPLIFY, so a shape phase 1 would fold still
// reaches the step — put it into §1's term representation and call the step
// DIRECTLY on the prepared clause. What is claimed of a result: no free
// variable ESCAPED, INVARIANT 4, and per case the block RESOLVED or the
// binders left, and the result worked out by hand from the spec — the
// finished formula compared up to ∧/∨ order (`matches_tree_mod_and_or`), or
// by node. A bound variable is spelled as the parser names it, `b1` the
// innermost.
//
// SIZES are §1's `|φ|`: an atom is 1, `|¬ψ| = 1 + |ψ|`, and a chain of `k`
// members costs `k − 1` plus its members. The licence passes iff
// `4·lhs ≤ 5·rhs`, `rhs` the touched conjuncts' sizes and `lhs` their two
// cofactors'.
//
// The constant-false atom runs over `sbf`, whose constants parse as
// `{A}:sbf` — which is why this suite is built over the `tau` pack of BAs,
// the one that carries `sbf`.
//
// A case naming `L`<n> shares its input with that case of
// tests/unit/test_anti_prenex_layer5.cpp, one naming `FD`<n> with that case
// of tests/unit/test_anti_prenex_expand.cpp.
//
// Parsing note: a parsed quantifier's body runs to the RIGHT END and
// juxtaposition is conjunction, so every input keeps its parentheses.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/push/push_block.h"
#include "anti_prenex/push/decompose.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"

#include <algorithm>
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

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// Every formula binder of `n`, nested ones included.
size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

/// A member of `n` content-equal to `m`?
bool has_member(tref n, tref m) {
	for (tref c : ap::members<node_t>(n)) if (same(c, m)) return true;
	return false;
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

/// A parsed `∃P.ψ` split the way the push's callers hand it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and the body as phase 4 meets
/// it, put into §1's term representation.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed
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

/// TRY_DECOMPOSE on the prepared clause.
std::optional<tref> decomposed(fixture& f) {
	return ap::try_decompose<node_t>(f.clause, f.P, f.c);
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

/// The clause's disjunctive conjuncts, in member order.
trefs disjunctive(const fixture& f) {
	trefs out;
	for (tref m : ap::members<node_t>(f.clause))
		if (is_child<node_t>(m, tau::wff_or)) out.push_back(m);
	return out;
}

/// The sizes of the clause's disjunctive conjuncts, ascending.
std::vector<size_t> disjunctive_sizes(const fixture& f) {
	std::vector<size_t> sizes;
	for (tref s : disjunctive(f)) sizes.push_back(ap::formula_size<node_t>(s));
	std::ranges::sort(sizes);
	return sizes;
}

/// The atom under the one negated literal at a member top of the clause's
/// disjunctive conjuncts: the atom each case splits on.
tref negated_top(const fixture& f) {
	tref a = nullptr;
	size_t found = 0;
	for (tref s : disjunctive(f))
		for (tref m : ap::members<node_t>(s))
			if (ap::is_negated_atom<node_t>(m))
				a = ap::atom_of<node_t>(m), ++found;
	REQUIRE(found == 1);
	return a;
}

/// `a`'s occurrences at member tops of the disjunctive conjuncts, positive
/// and negative: what the census counts.
std::pair<size_t, size_t> member_tops(const fixture& f, tref a) {
	std::pair<size_t, size_t> k{ 0, 0 };
	for (tref s : disjunctive(f))
		for (tref m : ap::members<node_t>(s)) {
			if (same(m, a)) ++k.first;
			else if (ap::is_negated_atom<node_t>(m)
				&& same(ap::atom_of<node_t>(m), a)) ++k.second;
		}
	return k;
}

/// The X-free member of `n`, which a case reads back as a node.
tref free_member(tref n, const fixture& f) {
	for (tref m : ap::members<node_t>(n))
		if (!ap::fv_meets<node_t>(m, f.P))
			return tau::trim_right_sibling(m);
	FAIL("no X-free member");
	return nullptr;
}

/// `pin_width_max` for the scope of one case, restored on the way out.
struct width_max_guard {
	const size_t saved = ap::pin_width_max;
	explicit width_max_guard(size_t v) { ap::pin_width_max = v; }
	~width_max_guard() { ap::pin_width_max = saved; }
};

constexpr const char* spanning =
	"ex x ((a = 0 || xy = 0) && (a != 0 || xz = 0)).";

} // namespace


TEST_SUITE("anti_prenex/decompose") {

TEST_CASE("C1: the spanning atom is taken") {
	// `a = 0` spans the two disjuncts, and its cofactors weigh 4 against 7.
	// The arms `a = 0 ∧ x·z = 0` and `¬(a = 0) ∧ x·y = 0` push to `a = 0`
	// and `¬(a = 0)`, whose ∨-join is `T`: both arms pushed.
	fixture f = make(spanning);
	const tref a = negated_top(f);
	REQUIRE(member_tops(f, a) == std::pair<size_t, size_t>{ 1, 1 });
	// No cheaper step applies: 2a and 2b are refuted, no positive equation
	// is a conjunct, `x` does not settle, and neither pin matches.
	const trefs cs = ap::members<node_t>(f.clause);
	REQUIRE(std::ranges::none_of(cs, [](tref m) {
		return is_child<node_t>(m, tau::bf_eq); }));
	REQUIRE(!ap::try_fast_paths<node_t>(f.clause, f.P, f.c).has_value());
	const ap::incidence_result<node_t> inc =
		ap::incidence<node_t>(cs, f.P);
	REQUIRE(inc.parts.size() == 1);
	REQUIRE(inc.settled.empty());
	REQUIRE(!ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	REQUIRE(!ap::try_case_witness<node_t>(f.P[0], f.clause, f.c)
		.has_value());
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
}

TEST_CASE("C2: a one-signed atom is no candidate") {
	// L17's clause: `x·y = 0` and `x·w = 0` are positive member tops, and
	// the spine's `¬(x·z = 0)` does not count.
	fixture f = make("ex x ((xy = 0 || xw = 0) && xz != 0).");
	REQUIRE(disjunctive(f).size() == 1);
	CHECK(!decomposed(f).has_value());
}

TEST_CASE("C3: an ∧-member's literal conjuncts count, one level deep") {
	// `a = 0` is negated at a member top of the second disjunct, and its
	// positive occurrence sits inside the ∧-member `a = 0 ∧ x·y = 0`: both
	// signs, the only such atom. Licensed 6 against 9; the arms push to
	// `a = 0` and `¬(a = 0)`, whose ∨-join is `T`.
	fixture f = make("ex x (((a = 0 && xy = 0) || xw = 0) "
		"&& (a != 0 || xz = 0)).");
	const tref a = negated_top(f);
	REQUIRE(member_tops(f, a) == std::pair<size_t, size_t>{ 0, 1 });
	REQUIRE(std::ranges::any_of(disjunctive(f), [a](tref s) {
		return std::ranges::any_of(ap::members<node_t>(s), [a](tref m) {
			return is_child<node_t>(m, tau::wff_and)
				&& has_member(m, a); }); }));
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
}

TEST_CASE("C4: a constant-false candidate is folded, not decomposed") {
	// FD2's atom `f = 0`, `f = x′·A ∪ x·B`: its cofactors' product `A·B` is a
	// nonzero constant, so the probe proves it `F`. `ψ[a ↦ F]` is `x·y = 0`,
	// `T` at `x := 0`, with no arm.
	fixture f = make("ex x ((((x' & {A}:sbf) | (x & {B}:sbf)) = 0 "
		"|| x & y = 0) && (((x' & {A}:sbf) | (x & {B}:sbf)) != 0 "
		"|| x & z = 0)).");
	REQUIRE(find_ba_type<node_t>(f.P[0]) == sbf_type_id<node_t>());
	const tref a = negated_top(f);
	REQUIRE(member_tops(f, a) == std::pair<size_t, size_t>{ 1, 1 });
	REQUIRE(!ap::fold_decided<node_t>({ a }, f.P, f.c).has_value());
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
}

TEST_CASE("C5: the licence refuses an atom that copies bulk") {
	// `|B| = 17` (nine atoms); the third conjunct is 26, so rhs = 3 + 4 + 26
	// = 33. Its cofactors `B ∨ x·u = 0` and `B ∨ x·v = 0` are 19 each and the
	// others 1 each: lhs = 42, and 4·42 = 168 > 165 = 5·33.
	fixture f = make("ex x ((a = 0 || xy = 0) && (a != 0 || xz = 0) "
		"&& ((xb = 0 && xc = 0 && xd = 0 && xe = 0 && xg = 0 && xh = 0 "
		"&& xk = 0 && xm = 0 && xn = 0) || (a = 0 && xu = 0) "
		"|| (a != 0 && xv = 0))).");
	const tref a = negated_top(f);
	REQUIRE(member_tops(f, a) == std::pair<size_t, size_t>{ 1, 1 });
	const trefs S = disjunctive(f);
	REQUIRE(S.size() == 3);
	std::vector<size_t> sizes;
	for (tref s : S) sizes.push_back(ap::formula_size<node_t>(s));
	std::ranges::sort(sizes);
	REQUIRE(sizes == std::vector<size_t>{ 3, 4, 26 });
	for (tref s : S) REQUIRE(ap::has_atom<node_t>(s, a));
	CHECK(!decomposed(f).has_value());
}

TEST_CASE("C6: the pin arm deletes its binder") {
	// `x = a` pins `x` strictly (cofactors `a`, `a′`), witness `a`: the T-arm
	// is `z = 0` under the empty block, the F-arm `¬(x = a) ∧ y = 0` pushes
	// to `y = 0` (`x := a′`). Both arms pushed; `y = 0 ∨ z = 0`.
	fixture f = make("ex x ((x = a || y = 0) && (x != a || z = 0)).");
	const tref a = negated_top(f);
	REQUIRE(member_tops(f, a) == std::pair<size_t, size_t>{ 1, 1 });
	REQUIRE(ap::cof_pin<node_t>(a, f.P[0]).has_value());
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	check_against_source(*got, f);
	check_resolved(*got, f);
	CHECK(matches_wff_mod_and_or(finished(*got), "y = 0 || z = 0"));
	// The arms alone, on the clause's own `z = 0` and `y = 0`, build the
	// same node.
	fixture g = make("ex x ((x = a || y = 0) && (x != a || z = 0)).");
	const trefs S = disjunctive(g);
	REQUIRE(S.size() == 2);
	const tref a_g = negated_top(g);
	const tref y0 = free_member(has_member(S[0], a_g) ? S[0] : S[1], g);
	const tref z0 = free_member(has_member(S[0], a_g) ? S[1] : S[0], g);
	const tref arms = ap::decompose_arms<node_t>(a_g, z0, y0, g.P, g.c);
	CHECK(same(arms, *got));
}

TEST_CASE("C9: an arm that folds to a constant is inserted as it stands") {
	// C1's clause plus `a = 0`, added raw since the joins would absorb the
	// first disjunct. Licensed 6 against 8; `C_F` holds `a = 0 ↦ F`, so the
	// F-arm is `F`, never pushed, and the T-arm pushes to `a = 0`.
	fixture f = make(spanning);
	const tref a = negated_top(f);
	trefs cs = ap::members<node_t>(f.clause);
	cs.push_back(a);
	f.clause = ap::canonical_and<node_t>(cs);
	f.quantified = parse("ex x ((a = 0 || xy = 0) && (a != 0 || xz = 0) "
		"&& a = 0).");
	REQUIRE(member_tops(f, a) == std::pair<size_t, size_t>{ 1, 1 });
	REQUIRE(ap::members<node_t>(f.clause).size() == 3);
	REQUIRE(has_member(f.clause, a));
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(same(*got, a));
	check_against_source(*got, f);
	check_resolved(*got, f);
}

TEST_CASE("C10: each arm pushed reads the clock first") {
	// C1's clause under a limit of zero: the probe folds nothing, and the
	// first arm is past it (§3), so both guarded arms come back re-wrapped,
	// unpushed, and the call is marked expired.
	fixture f = make(spanning);
	const ap::call_scope limit(
		std::chrono::steady_clock::duration::zero());
	const size_t before = ap::taint_count<node_t>();
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(ap::time_limit_expired());
	CHECK(ap::taint_count<node_t>() > before);
	CHECK(binder_count(*got) == 1);
	check_against_source(*got, f);
	CHECK(matches_wff_mod_and_or(finished(*got),
		"ex b1 ((a = 0 && b1 z = 0) || (!(a = 0) && b1 y = 0))"));
}

TEST_CASE("C11: a compound guard is split on as one unit") {
	// `(a = 0 ∨ b = 0) ∧ (c = 0 ∨ d = 0)` is an X-free member of the first
	// disjunctive conjunct and its neg the group
	// `(¬(a = 0) ∧ ¬(b = 0)) ∨ (¬(c = 0) ∧ ¬(d = 0))` of the second. The
	// census reads literals one ∧ deep and meets every atom in one sign
	// only, so TRY_GUARD_SPLIT takes the unit: the arms push to the guard
	// and its neg, whose ∨-join folds to `T`.
	fixture f = make("ex x ((((a = 0 || b = 0) && (c = 0 || d = 0)) "
		"|| xy = 0) && ((a != 0 && b != 0) || (c != 0 && d != 0) "
		"|| xz = 0)).");
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
	// The split decides: with no compound guard admitted, the atom census
	// alone has nothing to decompose on.
	const size_t guard_max = ap::guard_size_max;
	ap::guard_size_max = 0;
	const std::optional<tref> census_only = decomposed(f);
	ap::guard_size_max = guard_max;
	CHECK(!census_only.has_value());
}

TEST_CASE("C12: the guard split's licence refuses a split that copies bulk") {
	// The guard `a = 0 ∨ b = 0` sits in a case of each of the first two
	// disjunctive conjuncts, its neg in the second. Those weigh 7 + 9 = 16
	// and their arms 4 + 4 = 8; a third conjunct of size `u` is copied into
	// both arms, so under a block of two the split passes iff
	// `4·(8 + 2u) ≤ 5·(16 + u)`, u ≤ 16.
	const std::string touched = "ex x ex v ((((a = 0 || b = 0) && xy = 0) "
		"|| xc = 0) && ((a != 0 && b != 0 && xz = 0) || xc = 0) && ";
	fixture small = make((touched + "(xd = 0 || ve = 0)).").c_str());
	fixture big = make((touched + "((xd = 0 && ve = 0 && xg = 0 && vh = 0) "
		"|| (xd = 0 && ve = 0 && xk = 0 && vm = 0) "
		"|| (xg = 0 && vh = 0 && xk = 0 && vm = 0))).").c_str());
	REQUIRE(small.P.size() == 2);
	REQUIRE(big.P.size() == 2);
	REQUIRE(disjunctive_sizes(small) == std::vector<size_t>{ 3, 7, 9 });
	REQUIRE(disjunctive_sizes(big) == std::vector<size_t>{ 7, 9, 23 });
	const std::optional<tref> got = decomposed(small);
	REQUIRE(got.has_value());
	check_against_source(*got, small);
	// each arm leaves its guard, `x := 0` zeroing the rest, and the guard
	// and its neg join to `T`
	CHECK(tau::get(*got).equals_T());
	CHECK(!decomposed(big).has_value());
}

TEST_CASE("C13: a guard split that changes every conjunct needs no licence") {
	// Both disjunctive conjuncts hold a case of the guard and keep the seven
	// atoms after it in both arms: they weigh 19 + 21 = 40 and their arms
	// 15 + 13 + 13 + 15 = 56, and `4·56 > 5·40`. Nothing is copied, so even
	// under a block of two the split is taken.
	fixture f = make("ex x ex v ((((a = 0 || b = 0) && xy = 0) || xc = 0 "
		"|| xd = 0 || ve = 0 || xg = 0 || xh = 0 || xk = 0 || xm = 0) "
		"&& ((a != 0 && b != 0 && xz = 0) || xc = 0 || xd = 0 || ve = 0 "
		"|| xg = 0 || xh = 0 || xk = 0 || xm = 0)).");
	REQUIRE(f.P.size() == 2);
	REQUIRE(disjunctive_sizes(f) == std::vector<size_t>{ 19, 21 });
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	check_against_source(*got, f);
	// C12's argument: each arm leaves its guard, which join to `T`
	CHECK(tau::get(*got).equals_T());
}

TEST_CASE("C14: under one block variable a split that copies bulk is taken") {
	// C12's refused clause with `v` spelled `x`: EXPAND could settle
	// nothing first, so the licence is not applied.
	fixture f = make("ex x ((((a = 0 || b = 0) && xy = 0) || xc = 0) "
		"&& ((a != 0 && b != 0 && xz = 0) || xc = 0) "
		"&& ((xd = 0 && xe = 0 && xg = 0 && xh = 0) "
		"|| (xd = 0 && xe = 0 && xk = 0 && xm = 0) "
		"|| (xg = 0 && xh = 0 && xk = 0 && xm = 0))).");
	REQUIRE(f.P.size() == 1);
	REQUIRE(disjunctive_sizes(f) == std::vector<size_t>{ 7, 9, 23 });
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	check_against_source(*got, f);
	// C12's argument: each arm leaves its guard, which join to `T`
	CHECK(tau::get(*got).equals_T());
}

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("C16: a unit the pin arm closes is decided") {
	// The T-arm substitutes the pin `x = 1` into the unit, which is closed
	// afterwards; the F-arm is `F`. `z = 1` lies between 1 and 1, and no
	// `z ≤ 1` is at least 2.
	for (const auto& [src, truth] : {
		std::pair{ "ex x (x:bv[3] = { 1 }:bv[3] && ex z (z:bv[3] "
			"<= { 1 }:bv[3] && x:bv[3] <= z:bv[3])).", true },
		std::pair{ "ex x (x:bv[3] = { 2 }:bv[3] && ex z (z:bv[3] "
			"<= { 1 }:bv[3] && x:bv[3] <= z:bv[3])).", false } })
	{
		CAPTURE(src);
		fixture f = make(src);
		tref a = nullptr, unit = nullptr;
		for (tref m : ap::members<node_t>(f.clause))
			(is_child_quantifier<node_t>(m) ? unit : a) = m;
		REQUIRE((a != nullptr && unit != nullptr));
		REQUIRE(ap::cof_pin<node_t>(a, f.P[0]).has_value());
		const tref got = ap::decompose_arms<node_t>(a, unit,
			_F<node_t>(), f.P, f.c);
		CHECK(tau::get(got).equals_T() == truth);
		CHECK(tau::get(got).equals_F() == !truth);
	}
}

TEST_CASE("C17: the pin arm passes the width guard over its T-arm") {
	// `x ← y + a` widens `q = x * b + d` from 4 to 5: past a budget of 4
	// the pin arm is withheld, and the product leaves `x` unreadable to the
	// isolation, so `x` stays bound and the clause comes back re-wrapped; a
	// budget of 5 admits it, and its strict pin folds to `T`.
	const char* src = "ex x (x:bv[2] = y:bv[2] + a:bv[2] "
		"&& q:bv[2] = x:bv[2] * b:bv[2] + d:bv[2]).";
	// `q = (y + a)·b + d`: the sum is an atom of the product, factors and
	// monomials in content order (§3, the arithmetic spelling)
	trefs factors{ sum_in_content_order({ "y:bv[2]", "a:bv[2]" }),
		parse_bf_or_fail("b:bv[2]") };
	std::ranges::sort(factors, tau::subtree_less);
	trefs monomials{ tau::build_bf_mul(factors[0], factors[1]),
		parse_bf_or_fail("d:bv[2]") };
	std::ranges::sort(monomials, tau::subtree_less);
	const tref substituted = tau::build_bf_eq(parse_bf_or_fail("q:bv[2]"),
		tau::build_bf_add(monomials[0], monomials[1]));
	for (const auto& [budget, admitted] : {
		std::pair{ size_t(4), false }, std::pair{ size_t(5), true } })
	{
		CAPTURE(budget);
		width_max_guard guard(budget);
		fixture f = make(src);
		tref a = nullptr, rest = nullptr;
		for (tref m : ap::members<node_t>(f.clause))
			(ap::cof_pin<node_t>(m, f.P[0]) ? a : rest) = m;
		REQUIRE((a != nullptr && rest != nullptr));
		const tref got = ap::decompose_arms<node_t>(a, rest,
			_F<node_t>(), f.P, f.c);
		check_against_source(got, f);
		CHECK((binder_count(got) == 0) == admitted);
		if (admitted)
			CHECK(matches_tree_mod_and_or(finished(got), substituted));
		else CHECK(same(got, ap::rewrap<node_t>(f.clause, f.P)));
	}
}
#endif // TAU_PACK_HAS_BA_BV

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("C15: the pin arm needs a witness of the variable's type") {
	// A qlt variable is a point: `x = {[0,1]}` pins nothing, since no point
	// is the set, and its T-arm keeps the binder; `x = {1}` pins `x`, and
	// its T-arm deletes the binder, as in C6.
	struct row { const char* src; bool point; const char* want; };
	const row cases[] = {
		{ "ex x ((x:qlt = {[0,1]}:qlt || y:qlt < {0}:qlt) "
			"&& (!(x:qlt = {[0,1]}:qlt) || z:qlt < {0}:qlt)).", false,
			"y:qlt < {0}:qlt" },
		{ "ex x ((x:qlt = {1}:qlt || y:qlt < {0}:qlt) "
			"&& (!(x:qlt = {1}:qlt) || z:qlt < {0}:qlt)).", true,
			"y:qlt < {0}:qlt || z:qlt < {0}:qlt" } };
	for (const auto& [src, point, want] : cases) {
		fixture f = make(src);
		const trefs S = disjunctive(f);
		REQUIRE(S.size() == 2);
		const tref a = negated_top(f);
		CHECK(ap::cof_pin<node_t>(a, f.P[0]).has_value() == point);
		const tref y0 = free_member(has_member(S[0], a) ? S[0] : S[1], f);
		const tref z0 = free_member(has_member(S[0], a) ? S[1] : S[0], f);
		const tref got = ap::decompose_arms<node_t>(a, z0, y0, f.P, f.c);
		check_against_source(got, f);
		// a point is never the set, so that T-arm is `F`; the F-arm's
		// `∃x ¬(x = c)` is `T` either way
		CHECK(matches_wff_mod_and_or(finished(got), want));
	}
}
#endif // TAU_PACK_HAS_BA_QLT

#ifdef TAU_PACK_HAS_BA_BV
TEST_CASE("C18: in bv[1] a guard's two cases are one atom in two signs") {
	// C1 as the disequation conversion leaves it in bv[1]: the cases carry
	// `a = 0` and `a = 1`, one key in both signs, and decompose as at
	// every other width.
	fixture f = make("ex x ((a:bv[1] = 0 || x:bv[1] & y:bv[1] = 0) "
		"&& (a:bv[1] = 1 || x:bv[1] & z:bv[1] = 0)).");
	REQUIRE(std::ranges::none_of(ap::members<node_t>(f.clause), [](tref m) {
		return is_child<node_t>(m, tau::bf_eq); }));
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
}

TEST_CASE("C19: in bv[1] a compound guard meets its other case") {
	// C11 with the else-case converted: the guard's `neg` is spelled with
	// complement literals, so it is the group the second conjunct holds.
	fixture f = make("ex x ((((a:bv[1] = 0 || b:bv[1] = 0) "
		"&& (c:bv[1] = 0 || d:bv[1] = 0)) || x:bv[1] & y:bv[1] = 0) "
		"&& ((a:bv[1] = 1 && b:bv[1] = 1) || (c:bv[1] = 1 && d:bv[1] = 1) "
		"|| x:bv[1] & z:bv[1] = 0)).");
	const std::optional<tref> got = decomposed(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(*got).equals_T());
	check_against_source(*got, f);
	const size_t guard_max = ap::guard_size_max;
	ap::guard_size_max = 0;
	const std::optional<tref> census_only = decomposed(f);
	ap::guard_size_max = guard_max;
	CHECK(!census_only.has_value());
}
#endif // TAU_PACK_HAS_BA_BV

} // TEST_SUITE
