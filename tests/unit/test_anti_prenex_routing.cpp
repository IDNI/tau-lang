// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for §7's type table over the CONFIGURED pack: METHOD reads the
// owning algebra's capabilities, never its name, so each algebra of the pack
// lands in its row, and a block of each is eliminated end to end through
// ELIMINATE_BLOCK. Spec: anti_prenex.md §7 (the table, the method contract,
// ELIMINATE_ATOMLESS_CLAUSE, ELIMINATE_OMCAT_CLAUSE).
//
// The harness is the expand suite's: parse `∃P.ψ`, put `ψ` into the form
// phase 4 meets — NNF, `f ≠ 0` spelled `¬(f = 0)`, §1's term representation —
// and hand it to ELIMINATE_BLOCK. A result is checked for no escaped free
// variable, for invariant 4, and against the formula worked out by hand from
// the spec — the finished formula compared up to ∧/∨ order
// (`matches_wff_mod_and_or`). An algebra outside the minimal pack sits under
// its TAU_PACK_HAS_BA_<ID> define.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/eliminate/eliminate_block.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"
#include "test_anti_prenex_helpers.h"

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

/// A parsed `∃P.ψ` split the way ELIMINATE_BLOCK's callers hand it over: the
/// block OUTERMOST FIRST, the component's ctx over it, and the body as phase 4
/// meets it.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as parsed
	ap::block P;
	ap::ctx<node_t> c;
	tref clause = nullptr;       ///< `ψ`, normalised and prepared over `P`
};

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

/// What every eliminated block claims: no free variable escaped, invariant 4.
void check_against_source(tref got, const fixture& f) {
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

} // namespace

TEST_SUITE("anti_prenex/routing") {

TEST_CASE("T1: every algebra of the pack lands in its capability's row") {
	// An algebra declaring itself atomless takes the atomless row, and
	// `EX_DISTRIBUTES_OVER_NEGATIVES` reads the same row.
	CHECK(ap::method<node_t>({ tau_type_id<node_t>() })
		== ap::method_kind::atomless);
	CHECK(ap::ex_distributes_over_negatives<node_t>(
		{ tau_type_id<node_t>() }));
#ifdef TAU_PACK_HAS_BA_SBF
	CHECK(ap::method<node_t>({ sbf_type_id<node_t>() })
		== ap::method_kind::atomless);
#endif
#ifdef TAU_PACK_HAS_BA_QINT
	CHECK(ap::method<node_t>({ qint_type_id<node_t>() })
		== ap::method_kind::atomless);
	CHECK(ap::ex_distributes_over_negatives<node_t>(
		{ qint_type_id<node_t>() }));
#endif
#ifdef TAU_PACK_HAS_BA_HSB
	CHECK(ap::method<node_t>({ hsb_type_id<node_t>() })
		== ap::method_kind::atomless);
#endif
#ifdef TAU_PACK_HAS_BA_NLANG
	CHECK(ap::method<node_t>({ nlang_type_id<node_t>() })
		== ap::method_kind::atomless);
#endif
#ifdef TAU_PACK_HAS_BA_BV
	// A finite type takes §7's router, and `∃` does not distribute there:
	// over `bv[1]`, `∃x(x ≠ 0 ∧ x′ ≠ 0)` is `F`.
	CHECK(ap::method<node_t>({ bv_type_id<node_t>(8) })
		== ap::method_kind::finite);
	CHECK(!ap::ex_distributes_over_negatives<node_t>(
		{ bv_type_id<node_t>(8) }));
#endif
#ifdef TAU_PACK_HAS_BA_QLT
	// A point of a dense order is no element of a Boolean algebra: the
	// owner eliminates it, and no Boolean law is licensed.
	CHECK(ap::method<node_t>({ qlt_type_id<node_t>() })
		== ap::method_kind::omcat);
	CHECK(!ap::ex_distributes_over_negatives<node_t>(
		{ qlt_type_id<node_t>() }));
#endif
}

// --- the atomless row ----------------------------------------------------------------

#ifdef TAU_PACK_HAS_BA_QINT
TEST_CASE("A1: a qint block takes the atomless method") {
	// `pos` is `∀_x x·c = 0`, which is `T`, and the one condition is
	// `∃_x (x·c)′·x·b ≠ 0`, i.e. `c′·b ≠ 0`. `x·c = 0` pins nothing: its
	// cofactors are `0` and `c`.
	fixture f = make("ex x (x:qint {[0, 1)}:qint = 0 "
		"&& !(x:qint b:qint = 0)).");
	REQUIRE(ap::method<node_t>(ap::types_of<node_t>(f.P))
		== ap::method_kind::atomless);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(ap::is_negated_equation<node_t>(got));
	// the BDD files the constant or its complement constant, whichever is
	// content-first, so both sides are read with the complement pushed in
	CHECK(matches_tree_mod_and_or(fuse_constants<node_t>(finished(got)),
		fuse_constants<node_t>(parse_wff_or_fail(
			"!({[0, 1)}:qint' b:qint = 0)"))));
}
#endif // TAU_PACK_HAS_BA_QINT

#ifdef TAU_PACK_HAS_BA_HSB
TEST_CASE("A2: an hsb block takes the atomless method") {
	// A1's clause, over half-open polyhedra.
	fixture f = make("ex x (x:hsb {x[0] < 0}:hsb = 0 "
		"&& !(x:hsb b:hsb = 0)).");
	REQUIRE(ap::method<node_t>(ap::types_of<node_t>(f.P))
		== ap::method_kind::atomless);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(ap::is_negated_equation<node_t>(got));
	CHECK(matches_tree_mod_and_or(fuse_constants<node_t>(finished(got)),
		fuse_constants<node_t>(parse_wff_or_fail(
			"!({x[0] < 0}:hsb' b:hsb = 0)"))));
}
#endif // TAU_PACK_HAS_BA_HSB

#ifdef TAU_PACK_HAS_BA_NLANG
TEST_CASE("A3: an nlang block takes the atomless method") {
	// No constant, so the method has no statement to put to nlang's
	// oracle.
	fixture f = make("ex x (x:nlang a:nlang = 0 "
		"&& !(x:nlang b:nlang = 0)).");
	REQUIRE(ap::method<node_t>(ap::types_of<node_t>(f.P))
		== ap::method_kind::atomless);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(ap::is_negated_equation<node_t>(got));
	CHECK(matches_wff_mod_and_or(finished(got),
		"!(a:nlang' b:nlang = 0)"));
}
#endif // TAU_PACK_HAS_BA_NLANG

// --- the non-ABA ω-categorical row ---------------------------------------------------

#ifdef TAU_PACK_HAS_BA_QLT
TEST_CASE("O1: a qlt variable between two free ones leaves their order") {
	// Density: `∃x(a < x ∧ x < b)` is `a < b`, which the theory decides
	// for no value of `a` and `b` alone, so it hands back the residual.
	fixture f = make("ex x (a:qlt < x:qlt && x:qlt < b:qlt).");
	REQUIRE(ap::method<node_t>(ap::types_of<node_t>(f.P))
		== ap::method_kind::omcat);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(!holds(got, tau::wff_ex));
	CHECK(holds(got, tau::bf_lt));
	CHECK(matches_wff_mod_and_or(finished(got), "a:qlt < b:qlt"));
}

TEST_CASE("O2: a qlt chain between constants is decided after a residual") {
	// Each variable is bounded by the other on one side, so neither is
	// decided alone; the inner one's residual `{0} < v` leaves `v` between
	// two constants, which the theory decides.
	fixture f = make("ex v ex w ({0}:qlt < w:qlt && w:qlt < v:qlt "
		"&& v:qlt < {1}:qlt).");
	REQUIRE(f.P.size() == 2);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(tau::get(got).equals_T());
}

TEST_CASE("O3: a qlt cycle through a free endpoint is F") {
	fixture f = make("ex v ex w (a:qlt < w:qlt && w:qlt < v:qlt "
		"&& v:qlt < a:qlt).");
	REQUIRE(f.P.size() == 2);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(tau::get(got).equals_F());
}

TEST_CASE("O4: what the theory cannot read keeps its binder") {
	// The reference makes the theory decline, so `x` keeps its binder
	// around its own conjuncts, and `y`, which shares no conjunct with it,
	// is still decided. A reference puts the equivalence checker out of
	// reach, so the claim is structural.
	fixture f = make("ex x ex y (q(x:qlt) && a:qlt < x:qlt "
		"&& {0}:qlt < y:qlt && y:qlt < {1}:qlt).");
	REQUIRE(f.P.size() == 2);
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	CHECK(invariant_4(got));
	CHECK(no_escape(finished(got), f.quantified));
	REQUIRE(binder_count(got) == 1);
	REQUIRE(is_child<node_t>(got, tau::wff_ex));
	CHECK(same(ap::binder_var<node_t>(got), f.P[0]));
	CHECK(ap::members<node_t>(ap::binder_body<node_t>(got)).size() == 2);
}

TEST_CASE("O5: the witness pre-step pins a point, never a set") {
	// `∃x (x = {[0,1]})` is F: no point is the set, so the pin is refused
	// and the theory decides; `x = {1}` is witnessed away.
	for (const char* src : { "ex x (x:qlt = {[0,1]}:qlt).",
		"ex x (x:qlt = {[0,1]}:qlt && x:qlt < y:qlt)." })
	{
		fixture f = make(src);
		const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
		check_against_source(got, f);
		CHECK(!tau::get(got).equals_T());
		CHECK(tau::get(got).equals_F());
	}
	fixture f = make("ex x (x:qlt = {1}:qlt && x:qlt < y:qlt).");
	REQUIRE(ap::try_witness<node_t>(f.P[0], f.clause, f.c).has_value());
	const tref got = ap::eliminate_block<node_t>(f.clause, f.P, f.c);
	check_against_source(got, f);
	CHECK(!holds(got, tau::wff_ex));
	// the strict pin's residual is `T`, and `x ← {1}` rewrites the rest
	CHECK(matches_wff_mod_and_or(finished(got), "{1}:qlt < y:qlt"));
}
#endif // TAU_PACK_HAS_BA_QLT

} // TEST_SUITE
