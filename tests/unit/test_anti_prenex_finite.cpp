// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/eliminate/finite.h: §7 "Finite — the
// router" — its `opaque?`, SPLIT_ARITHMETIC as `partition_parts` under
// impurity (shared/parts.h), the LINEAR conjuncts it hands the finite side,
// and ELIMINATE_FINITE_CLAUSE with SOLVE_ARITHMETIC; and a
// block of several finite types, joined by a cast, through ELIMINATE_BLOCK's
// dispatch. Spec: anti_prenex.md §7, §1 (LINEAR), invariant 2.
//
// Every case calls the router DIRECTLY on a `∃P.ψ` over a bitvector type,
// split the way ELIMINATE_BLOCK hands a clause over: the block read off the
// binder chain, the component's ctx over it, and the body prepared
// (`prepare_terms`) and taken as its conjunct list. Every variable is typed
// where it occurs. The ring sum is `^`; `+` is arithmetic. The solver's
// cases multiply two variables on purpose, which the LINEAR guard declines.
// A negative literal is spelled `!(l = r)`. The
// fixtures holding a chain are built with the library's chain constructor,
// the rest are parsed.
//
// THE ORACLE is the solver: `bv_equivalent(a, b)` holds when the
// exclusive-or of the two FINISHED formulas is unsatisfiable, its free
// variables read existentially. A reference and a chain are beyond it: those
// claims are structural.
//
// The observables are the answers, `binder_count`, `same` on the shapes, the
// delta of `taint_count`, and in Release `solver_memo` and `qbf_memo`
// through `lookup` and their sizes.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/eliminate/finite.h"
#include "anti_prenex/eliminate/eliminate_block.h"
#include "anti_prenex/driver/driver.h"
#include "anti_prenex/anti_prenex.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <string>
#include <tuple>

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

bool same(tref a, tref b) { return tau::subtree_equals(a, b); }

/// Two lists hold the same nodes in the same order.
bool same_list(const trefs& a, const trefs& b) {
	return std::ranges::equal(a, b, same);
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

/// THE ORACLE: `a` and `b` agree on every assignment of their free
/// variables, asked as the unsatisfiability of their exclusive-or.
bool bv_equivalent(tref a, tref b) {
	const tref A = finished(a), B = finished(b);
	const tref differ = tau::build_wff_or(
		tau::build_wff_and(A, tau::build_wff_neg(B)),
		tau::build_wff_and(tau::build_wff_neg(A), B));
	return bv_formula_sat_status<node_t>(differ).value_or(std::nullopt)
		== bv_sat_status::unsat;
}

/// A `∃P.ψ` split the way ELIMINATE_BLOCK hands it over: the block
/// OUTERMOST FIRST, the component's ctx over it, and `ψ` prepared and taken
/// as its conjunct list — an ∨-node is one conjunct.
struct fixture {
	tref quantified = nullptr;   ///< `∃P.ψ` as given, the oracle's reference
	ap::block P;
	ap::ctx<node_t> c;
	trefs conjuncts;
};

fixture make(tref quantified, bool keep = false) {
	fixture f;
	f.quantified = quantified;
	tref n = f.quantified;
	while (is_child_quantifier<node_t>(n)) {
		f.P.push_back(tau::trim_right_sibling(
			ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!f.P.empty());
	f.c = ap::ctx<node_t>::for_component(f.P, keep);
	f.conjuncts = get_cnf_wff_clauses<node_t>(
		ap::prepare_terms<node_t>(n));
	return f;
}

fixture make(const char* src, bool keep = false) {
	return make(parse(src), keep);
}

/// The block's algebra, its position in the pack.
std::optional<size_t> owner(const fixture& f) {
	return pack_owner_index<node_t>(find_ba_type<node_t>(f.P[0]));
}

/// The whole clause re-wrapped under the whole block: the answer when
/// nothing is decided.
tref rewrapped(const fixture& f) {
	return ap::rewrap<node_t>(ap::simplified_and_join<node_t>(f.conjuncts),
		f.P);
}

/// §7 SPLIT_ARITHMETIC on a fixture: the parts holding a conjunct neither
/// LINEAR nor PURE RELATIVE TO the block, the solver's side, as `hit`; the
/// finite side as `rest`.
ap::parts_partition<node_t> arithmetic_split(const fixture& f) {
	return ap::partition_parts<node_t>(f.conjuncts, f.P, [&f](tref m) {
		return !ap::is_linear_arithmetic<node_t>(m)
			&& !ap::is_pure_formula<node_t>(m, nullptr, &f.P); });
}

/// The entries of the table `T`; `0` where it does not exist.
template <ap::table T>
size_t entries() {
	const auto* m = ap::table_ptr<node_t, T>();
	return m ? m->size() : 0;
}

/// What every answer the oracle can read claims: equivalent to `∃P.ψ`, no
/// free variable escaped, invariant 4.
void check_against_source(tref got, const fixture& f) {
	CHECK(bv_equivalent(got, f.quantified));
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// The claims left when the answer is out of the oracle's reach.
void check_structure(tref got, const fixture& f) {
	CHECK(no_escape(finished(got), f.quantified));
	CHECK(invariant_4(got));
}

/// `∀_y body` over bv[2], built with the library's chain constructor.
tref fall(const char* y, tref body) {
	const tref chain = tb::build_functional_quantifiers(
		{ { tau::build_variable(y, bv_type_id<node_t>(2)), tb::all } },
		body);
	REQUIRE(tau::get(chain).child_is(tau::bf_fall));
	return chain;
}

/// The term reference `r(w)` over bv[2]: `w` stays free in it, so a chain
/// over a piece holding it stays open and is never folded.
tref ref_w() {
	const size_t bv2 = bv_type_id<node_t>(2);
	return tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
		tau::build_ref("r", trefs{ tau::build_bf_variable("w", bv2) }),
		bv2), bv2);
}

/// V7's clause: the solver side `x × x ⊞ a = 1` needs `a ∈ {0, 1}`, the
/// squares mod 4 being 0 and 1; the finite side `y ≤ a ∧ y·1 ≠ 0 ∧ y·2 ≠ 0`
/// needs `y = 3`, hence `a = 3`.
const char* const joint =
	"ex x ex y (x:bv[2] * x:bv[2] + a:bv[2] = { 1 }:bv[2] "
	"&& y:bv[2] & a:bv[2]' = { 0 }:bv[2] "
	"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
	"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).";

} // namespace

TEST_SUITE("anti_prenex/eliminate/finite") {

// --- opaque? ----------------------------------------------------------------------

TEST_CASE("V1: what neither engine reads freezes its component") {
	SUBCASE("a reference") {
		// `x·a = 0` shares `x` with `q(x)`: one component, the whole
		// clause, re-wrapped exactly.
		fixture f = make("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& q(x:bv[2])).");
		const auto ref = std::ranges::find_if(f.conjuncts, [](tref m) {
			return is_child<node_t>(m, tau::wff_ref); });
		REQUIRE(ref != f.conjuncts.end());
		CHECK(ap::finite_opaque<node_t>(*ref, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		check_structure(got, f);
	}
	SUBCASE("a unit with a chain in its body") {
		// `∃x (x·a = 0 ∧ ∀y (∀_z (x·y·z·r(w)) = 0))`: the solver cannot
		// translate the unit, and `x` binds the other conjunct to it. The
		// chain's piece holds `w` free in a reference, so it stays a chain.
		const size_t bv2 = bv_type_id<node_t>(2);
		const tref x = tau::build_bf_variable("x", bv2);
		const tref xyz = tau::build_bf_and(tau::build_bf_and(
			tau::build_bf_and(x, tau::build_bf_variable("y", bv2)),
			tau::build_bf_variable("z", bv2)), ref_w());
		const tref unit = tau::build_wff_all(
			tau::build_variable("y", bv2),
			build_bf_eq_0<node_t>(fall("z", xyz)), false);
		const tref xa = build_bf_eq_0<node_t>(tau::build_bf_and(x,
			tau::build_bf_variable("a", bv2)));
		fixture f = make(tau::build_wff_ex(tau::build_variable("x", bv2),
			tau::build_wff_and(xa, unit), false));
		const auto u = std::ranges::find_if(f.conjuncts,
			is_child_quantifier<node_t>);
		REQUIRE(u != f.conjuncts.end());
		CHECK(ap::finite_opaque<node_t>(*u, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 2);
		check_structure(got, f);
	}
	SUBCASE("an impure conjunct carrying a chain") {
		// `∃x (x ⊞ ∀_y (y·a) = 0)`: the chain keeps it from being LINEAR,
		// hence from the finite side, and from the solver.
		const size_t bv2 = bv_type_id<node_t>(2);
		const tref chain = fall("y", tau::build_bf_and(
			tau::build_bf_variable("y", bv2),
			tau::build_bf_variable("a", bv2)));
		fixture f = make(tau::build_wff_ex(tau::build_variable("x", bv2),
			build_bf_eq_0<node_t>(tau::build_bf_add(
				tau::build_bf_variable("x", bv2), chain)), false));
		REQUIRE(f.conjuncts.size() == 1);
		CHECK(ap::finite_opaque<node_t>(f.conjuncts[0], owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 1);
		check_structure(got, f);
	}
	SUBCASE("an order atom is not frozen") {
		// `<` compares arithmetically, which both engines read.
		fixture f = make("ex x (!(a:bv[2] < x:bv[2])).");
		REQUIRE(f.conjuncts.size() == 1);
		CHECK(!ap::finite_opaque<node_t>(f.conjuncts[0], owner(f)));
	}
}

// --- SPLIT_ARITHMETIC -------------------------------------------------------------

TEST_CASE("V2: the split") {
	SUBCASE("a pure conjunct rides with the impure one it shares x with") {
		// `x × b = 0` is impure and shares `x` with `x·a = 0`; the `y`
		// conjunct shares nothing and is pure.
		fixture f = make("ex x ex y (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& x:bv[2] * b:bv[2] = { 0 }:bv[2] "
			"&& !(y:bv[2] & c:bv[2] = { 0 }:bv[2])).");
		REQUIRE(f.conjuncts.size() == 3);
		const ap::block Xx{ f.P[0] }, Xy{ f.P[1] };
		trefs A, B;
		for (tref m : f.conjuncts)
			(ap::fv_meets<node_t>(m, Xx) ? A : B).push_back(m);
		REQUIRE(A.size() == 2);
		const auto sp = arithmetic_split(f);
		CHECK(same_list(sp.hit, A));
		CHECK(same_list(sp.hit_vars, Xx));
		CHECK(same_list(sp.rest, B));
		CHECK(same_list(sp.rest_vars, Xy));
	}
	SUBCASE("an all-pure clause leaves A empty") {
		// Two pure literals: nothing for the solver.
		fixture f = make("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
			"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).");
		const auto sp = arithmetic_split(f);
		CHECK(sp.hit.empty());
		CHECK(sp.hit_vars.empty());
		CHECK(same_list(sp.rest, f.conjuncts));
		CHECK(same_list(sp.rest_vars, f.P));
	}
	SUBCASE("an all-impure clause leaves B empty") {
		// An arithmetic atom and an order atom the guard declines:
		// nothing for the finite side.
		fixture f = make("ex x (x:bv[2] * a:bv[2] = { 0 }:bv[2] "
			"&& !(c:bv[2] < x:bv[2] * b:bv[2])).");
		const auto sp = arithmetic_split(f);
		CHECK(same_list(sp.hit, f.conjuncts));
		CHECK(same_list(sp.hit_vars, f.P));
		CHECK(sp.rest.empty());
		CHECK(sp.rest_vars.empty());
	}
	SUBCASE("LINEAR conjuncts and the pure ones they share x with go to B") {
		// A sum, an order atom and a pure literal over `x`, beside the
		// declined product over `y`.
		fixture f = make("ex x ex y (x:bv[2] + b:bv[2] = { 1 }:bv[2] "
			"&& !(c:bv[2] < x:bv[2]) && !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& y:bv[2] * d:bv[2] = { 1 }:bv[2]).");
		REQUIRE(f.conjuncts.size() == 4);
		const ap::block Xx{ f.P[0] }, Xy{ f.P[1] };
		trefs A, B;
		for (tref m : f.conjuncts)
			(ap::fv_meets<node_t>(m, Xy) ? A : B).push_back(m);
		REQUIRE(B.size() == 3);
		CHECK(std::ranges::count_if(B, ap::is_linear_arithmetic<node_t>)
			== 2);
		const auto sp = arithmetic_split(f);
		CHECK(same_list(sp.hit, A));
		CHECK(same_list(sp.hit_vars, Xy));
		CHECK(same_list(sp.rest, B));
		CHECK(same_list(sp.rest_vars, Xx));
	}
}

// --- the solver side --------------------------------------------------------------

TEST_CASE("V3: the solver side, closed") {
	SUBCASE("satisfiable: T") {
		// `x = 1`.
		fixture f = make("ex x (x:bv[2] * x:bv[2] = { 1 }:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("unsatisfiable: F") {
		// The squares modulo 4 are 0 and 1.
		fixture f = make("ex x (x:bv[2] * x:bv[2] = { 2 }:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
}

TEST_CASE("V4: the solver side, open") {
	SUBCASE("valid: T") {
		// `x = 1` for every `a`.
		fixture f = make("ex x (x:bv[2] * a:bv[2] = a:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("neither: the exact re-wrap") {
		// An odd `a` has an inverse modulo 4, an even one none: not
		// valid, not unsatisfiable.
		fixture f = make("ex x (x:bv[2] * a:bv[2] = { 1 }:bv[2]).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
}

TEST_CASE("V5: an order atom over a declined term reaches the solver") {
	SUBCASE("valid: T") {
		// `x = 0` squares to 0, below every `a`.
		fixture f = make("ex x (!(a:bv[2] < x:bv[2] * x:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("neither: the exact re-wrap") {
		// Unsigned order over the squares 0 and 1: `a ≤ 1` alone is
		// satisfiable.
		fixture f = make("ex x (!(x:bv[2] * x:bv[2] < a:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
}

// --- both sides -------------------------------------------------------------------

TEST_CASE("V6: both sides decided") {
	SUBCASE("the solver's T beside the finite T") {
		// `x = 1`; the elements 1 and 2 are left for `y`.
		fixture f = make("ex x ex y (x:bv[2] * a:bv[2] = a:bv[2] "
			"&& !(y:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] = { 3 }:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("the finite side's F decides over bv[1]") {
		// R13's clause for `y`: bv[1] has no third element.
		fixture f = make("ex x ex y (x:bv[1] * a:bv[1] = a:bv[1] "
			"&& !(y:bv[1] = { 0 }:bv[1]) "
			"&& !(y:bv[1] = { 1 }:bv[1])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
}

TEST_CASE("V7: open sides sharing a free variable") {
	SUBCASE("each side open alone") {
		// See `joint`: the two sides as clauses of their own.
		fixture fx = make("ex x (x:bv[2] * x:bv[2] + a:bv[2] "
			"= { 1 }:bv[2]).");
		CHECK(binder_count(ap::eliminate_finite_clause<node_t>(
			fx.conjuncts, fx.P, fx.c)) == 1);
		fixture fy = make("ex y (y:bv[2] & a:bv[2]' = { 0 }:bv[2] "
			"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).");
		// The disequations convert to `y·1 = 1` and `y·2 = 2`, which pin
		// `y`.
		const tref gy = ap::eliminate_finite_clause<node_t>(
			fy.conjuncts, fy.P, fy.c);
		CHECK(binder_count(gy) == 0);
		check_against_source(gy, fy);
	}
	SUBCASE("sharing a, together unsatisfiable: the block closing a "
		"decides F") {
		// The solver side re-wraps beside the finite side's verdict on
		// `a`; the enclosing block over `a` closes them and decides `F`.
		fixture f = make(joint);
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(!tau::get(got).equals_F());
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
		const ap::block A = get_free_vars<node_t>(got);
		REQUIRE(A.size() == 1);
		auto c = ap::ctx<node_t>::for_component(A, false);
		CHECK(tau::get(ap::eliminate_block<node_t>(got, A, c)).equals_F());
	}
	SUBCASE("V7b: no shared variable, two units") {
		// `b` for `a` on the finite side: the sides are independent; `y`
		// is pinned as in `fy`.
		fixture f = make("ex x ex y (x:bv[2] * x:bv[2] + a:bv[2] "
			"= { 1 }:bv[2] && y:bv[2] & b:bv[2]' = { 0 }:bv[2] "
			"&& !(y:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]) "
			"&& !(y:bv[2] & { 2 }:bv[2] = { 0 }:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(binder_count(got) == 1);
		check_against_source(got, f);
	}
}

// --- keep mode --------------------------------------------------------------------

TEST_CASE("V8: keep mode folds the pure side's chain") {
	// The callback is asked on the pure side's `pos`, `∀_y (y·a′) = 0`, and
	// keeps it SLID to y's levels, where every piece is closed and folds
	// (§1). No chain is left, and each side alone is open (V7), so the
	// solver side's unit stays for an enclosing block to close.
	fixture f = make(joint, true);
	size_t chains = 0;
	const ap::keep_functional_fn<node_t> keep_all = [&chains](tref n) {
		if (!ap::strip_chain<node_t>(n).first.empty()) ++chains;
		return true;
	};
	f.c.kf = keep_all;
	const tref got = ap::eliminate_finite_clause<node_t>(
		f.conjuncts, f.P, f.c);
	CHECK(chains > 0);
	CHECK(!holds(got, tau::bf_fall));
	CHECK(!holds(got, tau::bf_fex));
	CHECK(binder_count(got) == 1);
	check_against_source(got, f);
}

TEST_CASE("V9: a chain's conjunct freezes the arithmetic atom sharing its "
	"variable") {
	// `∃x (x + a = 0 ∧ ∀_y (x·y·r(w)) = 0)`: the chain's piece holds `w` free
	// in a reference, so it stays a chain and its conjunct freezes, taking
	// the arithmetic atom that shares `x`: both re-wrap as one unit over `x`.
	const size_t bv2 = bv_type_id<node_t>(2);
	const tref x = tau::build_bf_variable("x", bv2);
	const tref vx = tau::build_variable("x", bv2);
	const tref xa = build_bf_eq_0<node_t>(tau::build_bf_add(x,
		tau::build_bf_variable("a", bv2)));
	const tref xy = build_bf_eq_0<node_t>(fall("y", tau::build_bf_and(
		tau::build_bf_and(x, tau::build_bf_variable("y", bv2)), ref_w())));
	fixture f = make(tau::build_wff_ex(vx, tau::build_wff_and(xa, xy),
		false), true);
	const auto sp = arithmetic_split(f);
	REQUIRE(sp.hit.size() == 2);
	REQUIRE(sp.rest.empty());
	const size_t before = ap::taint_count<node_t>();
	const tref got = ap::eliminate_finite_clause<node_t>(
		f.conjuncts, f.P, f.c);
	CHECK(ap::taint_count<node_t>() == before);
	CHECK(same(got, rewrapped(f)));
	REQUIRE(binder_count(got) == 1);
	CHECK(same(tau::trim_right_sibling(ap::binder_var<node_t>(got)),
		f.P[0]));
	const tref body = finished(ap::binder_body<node_t>(got));
	CHECK((holds(body, tau::bf_fall) || holds(body, tau::bf_fex)));
	CHECK(holds(body, tau::bf_add));
	check_structure(got, f);
#ifdef TAU_CACHE
	// Neither the side's query nor its two closings reached the solver.
	const tref q = th::convert_to_tau_terms(ap::rewrap<node_t>(
		ap::simplified_and_join<node_t>(sp.hit), sp.hit_vars));
	const trefs Z = get_free_vars<node_t>(q);
	for (tref k : { q, ap::rewrap<node_t>(q, Z, tb::all),
		ap::rewrap<node_t>(q, Z, tb::ex) })
		CHECK(!ap::lookup<node_t, ap::table::solver_memo>(
			ap::canonicalise_binder_ids<node_t>(k)).has_value());
#endif
}

// --- several types ----------------------------------------------------------------

TEST_CASE("V10: a component joined by a cast takes the finite method, its cast "
	"atom the sweep") {
	// `(bv[16]) x ≤ y` joins `x:bv[8]` and `y:bv[16]` into one component of
	// two finite types of one algebra, beside pure atoms of each type. No
	// atom pins a variable, so the dispatch reads both types; the cast atom
	// is LINEAR and keeps the component on the finite side, whose sweep
	// decides it without the solver.
	auto check_routed = [](const fixture& f) {
		REQUIRE(ap::types_of<node_t>(f.P).size() == 2);
		CHECK(ap::method<node_t>(ap::types_of<node_t>(f.P))
			== ap::method_kind::finite);
		const auto sp = arithmetic_split(f);
		CHECK(sp.hit.empty());
		CHECK(std::ranges::any_of(sp.rest, [](tref m) {
			return ap::is_order_atom<node_t>(
				ap::atom_of<node_t>(m)); }));
	};
	SUBCASE("satisfiable: T") {
		// `x = y = 16`.
		fixture f = make("ex x ex y (!(y:bv[16] < (bv[16]) x:bv[8]) "
			"&& x:bv[8] & { 15 }:bv[8] = { 0 }:bv[8] "
			"&& !(x:bv[8] = { 0 }:bv[8]) "
			"&& y:bv[16] & { 65280 }:bv[16] = { 0 }:bv[16]).");
		check_routed(f);
		const size_t asked = entries<ap::table::solver_memo>();
		const tref got = ap::eliminate_block<node_t>(
			ap::simplified_and_join<node_t>(f.conjuncts), f.P, f.c);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("unsatisfiable: F") {
		// `y ≤ 15` while the widened `x` is at least 16.
		fixture f = make("ex x ex y (!(y:bv[16] < (bv[16]) x:bv[8]) "
			"&& x:bv[8] & { 15 }:bv[8] = { 0 }:bv[8] "
			"&& !(x:bv[8] = { 0 }:bv[8]) "
			"&& y:bv[16] & { 65520 }:bv[16] = { 0 }:bv[16]).");
		check_routed(f);
		const size_t asked = entries<ap::table::solver_memo>();
		const tref got = ap::eliminate_block<node_t>(
			ap::simplified_and_join<node_t>(f.conjuncts), f.P, f.c);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
}

TEST_CASE("V11: a unit whose body mixes two widths is swallowed into the "
	"sweep") {
	// `∀y:bv[4]` around atoms of bv[4] and bv[2]: pure, and of finite types
	// of the block's algebra, so neither engine's `opaque?` freezes it; the
	// pure side's tier-2 query takes it whole and the sweep decides it.
	auto unit_of = [](const fixture& f) {
		const auto u = std::ranges::find_if(f.conjuncts,
			is_child_quantifier<node_t>);
		REQUIRE(u != f.conjuncts.end());
		return *u;
	};
	SUBCASE("T") {
		// `x = 3` answers every `y`.
		fixture f = make("ex x (!(x:bv[2] = { 0 }:bv[2]) "
			"&& all y (!(y:bv[4] = { 15 }:bv[4]) "
			"|| x:bv[2] = { 3 }:bv[2])).");
		const tref u = unit_of(f);
		CHECK(ap::is_pure_formula<node_t>(u));
		CHECK(!ap::finite_opaque<node_t>(u, owner(f)));
		CHECK(!ap::pure_finite_opaque<node_t>(u, f.P, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
	SUBCASE("F") {
		// `y = 15` asks `x = 3`, which the other conjunct refuses.
		fixture f = make("ex x (!(x:bv[2] = { 3 }:bv[2]) "
			"&& all y (!(y:bv[4] = { 15 }:bv[4]) "
			"|| x:bv[2] = { 3 }:bv[2])).");
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("a type that is not finite freezes the unit") {
		// `y` is `tau`-typed: no engine of bv reads it.
		fixture f = make("ex x (!(x:bv[2] = { 0 }:bv[2]) "
			"&& all y (y = 0 || x:bv[2] = { 3 }:bv[2])).");
		const tref u = unit_of(f);
		CHECK(ap::finite_opaque<node_t>(u, owner(f)));
		CHECK(ap::pure_finite_opaque<node_t>(u, f.P, owner(f)));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(same(got, rewrapped(f)));
	}
}

// --- LINEAR conjuncts -------------------------------------------------------------

TEST_CASE("V12: each LINEAR operator lands on the finite side, decided without "
	"the solver") {
	// Every block is closed, so each answer is `T` or `F`; ASK, cvc5 behind
	// it, is asked the source afterwards and agrees. Beside `≫`, `/`, `%`,
	// `min` and `max`, `¬(x = 1)` holds `x` bare, so no RANGE RENAME takes
	// the operator before the sweep reads it.
	struct row { const char* src; bool truth; };
	const row rows[] = {
		// a sum: `x = 6`
		{ "ex x (x:bv[3] + { 3 }:bv[3] = { 1 }:bv[3]).", true },
		// a difference: `x ⊟ 1 = 7` asks `x = 0`, which is even
		{ "ex x (x:bv[3] - { 1 }:bv[3] = { 7 }:bv[3] "
			"&& x:bv[3] & { 1 }:bv[3] = { 1 }:bv[3]).", false },
		// a constant multiple: `2x` is even
		{ "ex x (x:bv[3] * { 2 }:bv[3] = { 3 }:bv[3]).", false },
		// a shift: `x = 6`
		{ "ex x (x:bv[3] >> { 1 }:bv[3] = { 3 }:bv[3] "
			"&& !(x:bv[3] = { 1 }:bv[3])).", true },
		// a division: `7 / 3 = 2` is the largest quotient
		{ "ex x (x:bv[3] / { 3 }:bv[3] = { 3 }:bv[3] "
			"&& !(x:bv[3] = { 1 }:bv[3])).", false },
		// a remainder: `x = 4`
		{ "ex x (x:bv[3] % { 5 }:bv[3] = { 4 }:bv[3] "
			"&& !(x:bv[3] = { 1 }:bv[3])).", true },
		// `min` stays at most 2, `max` reaches 3
		{ "ex x (min(x:bv[3], { 2 }:bv[3]) = { 3 }:bv[3] "
			"&& !(x:bv[3] = { 1 }:bv[3])).", false },
		{ "ex x (max(x:bv[3], { 2 }:bv[3]) = { 3 }:bv[3] "
			"&& !(x:bv[3] = { 1 }:bv[3])).", true },
		// beside the two above, rows no lattice row of SIMPLIFY_ATOM takes
		{ "ex x (min(x:bv[3], { 2 }:bv[3]) = { 2 }:bv[3] "
			"&& x:bv[3] < { 2 }:bv[3]).", false },
		{ "ex x (max(x:bv[3], { 2 }:bv[3]) = { 2 }:bv[3] "
			"&& !(x:bv[3] < { 2 }:bv[3])).", true },
		// a cast across two widths: zero-extended below 4, truncated to
		// `y = 5`
		{ "ex x ((bv[4]) x:bv[2] = { 4 }:bv[4]).", false },
		{ "ex y ((bv[2]) y:bv[4] = { 1 }:bv[2] "
			"&& !(y:bv[4] = { 1 }:bv[4])).", true },
		// order atoms: no cycle, and `x = 2`
		{ "ex x ex y (x:bv[3] < y:bv[3] && y:bv[3] < x:bv[3]).", false },
		{ "ex x (!({ 2 }:bv[3] < x:bv[3]) "
			"&& { 1 }:bv[3] < x:bv[3]).", true } };
	for (const row& r : rows) {
		CAPTURE(r.src);
		fixture f = make(r.src);
		CHECK(std::ranges::any_of(f.conjuncts,
			ap::is_linear_arithmetic<node_t>));
		CHECK(arithmetic_split(f).hit.empty());
		const size_t asked = entries<ap::table::solver_memo>();
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(tau::get(got).equals_T() == r.truth);
		CHECK(tau::get(got).equals_F() == !r.truth);
		check_against_source(got, f);
		CHECK(ap::ask<node_t>(ap::canonicalise_binder_ids<node_t>(
			f.quantified)) == (r.truth ? ap::answer::sat
				: ap::answer::unsat));
	}
}

TEST_CASE("V13: a conjunct the guard declines reaches the solver, never the "
	"sweep") {
	// A product and a quotient of two variables: every odd square is 1
	// modulo 8, and `7 / 1 = 7`.
	for (const char* src : { "ex x (x:bv[3] * x:bv[3] = { 1 }:bv[3]).",
		"ex x ex y (x:bv[3] / y:bv[3] = { 7 }:bv[3])." })
	{
		CAPTURE(src);
		fixture f = make(src);
		REQUIRE(f.conjuncts.size() == 1);
		REQUIRE((holds(f.conjuncts[0], tau::bf_mul)
			|| holds(f.conjuncts[0], tau::bf_div)));
		CHECK(!ap::is_linear_arithmetic<node_t>(f.conjuncts[0]));
		CHECK(arithmetic_split(f).rest.empty());
		[[maybe_unused]] const size_t asked =
			entries<ap::table::solver_memo>();
		const size_t swept = entries<ap::table::qbf_memo>();
		const ap::call_scope call(
			std::chrono::steady_clock::duration::max());
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(!ap::call_failed());
		CHECK(entries<ap::table::qbf_memo>() == swept);
#ifdef TAU_CACHE
		CHECK(entries<ap::table::solver_memo>() > asked);
#endif
		CHECK(tau::get(got).equals_T());
		check_against_source(got, f);
	}
}

// --- PURE RELATIVE TO X -----------------------------------------------------------

TEST_CASE("V15: X-free LINEAR arithmetic is a leaf of PURE RELATIVE TO X") {
	// Each clause is one positive over `x` beside `x ≠ 0`, over bv[8] and
	// open in `y` and `z`.
	auto positive = [](const fixture& f) {
		const auto it = std::ranges::find_if(f.conjuncts, [](tref m) {
			return is_child<node_t>(m, tau::bf_eq); });
		REQUIRE(it != f.conjuncts.end());
		return *it;
	};
	SUBCASE("an X-free sum is a leaf: tiers 0–1, no sweep, no solver") {
		fixture f = make("ex x (x:bv[8] & (y:bv[8] + z:bv[8]) "
			"= { 0 }:bv[8] && !(x:bv[8] = { 0 }:bv[8])).");
		const tref eq = positive(f);
		CHECK(!ap::is_pure_formula<node_t>(eq));
		CHECK(ap::is_pure_formula<node_t>(eq, nullptr, &f.P));
		CHECK(ap::is_pure_equation<node_t>(eq, &f.P));
		CHECK(ap::is_linear_arithmetic<node_t>(eq));
		CHECK(!ap::is_accepted_linear<node_t>(eq, f.P));
		CHECK(!ap::pure_finite_opaque<node_t>(eq, f.P, owner(f)));
		CHECK(arithmetic_split(f).hit.empty());
		const size_t asked = entries<ap::table::solver_memo>();
		const size_t swept = entries<ap::table::qbf_memo>();
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		CHECK(entries<ap::table::qbf_memo>() == swept);
		CHECK(entries<ap::table::solver_memo>() == asked);
		CHECK(binder_count(got) == 0);
		CHECK(!tau::get(got).equals_T());
		CHECK(!tau::get(got).equals_F());
		check_against_source(got, f);
	}
	SUBCASE("a product of two variables is no leaf") {
		fixture f = make("ex x (x:bv[8] & (y:bv[8] * z:bv[8]) "
			"= { 0 }:bv[8] && !(x:bv[8] = { 0 }:bv[8])).");
		const tref eq = positive(f);
		CHECK(!ap::is_pure_formula<node_t>(eq, nullptr, &f.P));
		CHECK(!ap::is_linear_arithmetic<node_t>(eq));
		CHECK(same_list(arithmetic_split(f).hit, f.conjuncts));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
	}
	SUBCASE("a sum holding the block variable is no leaf") {
		fixture f = make("ex x ((x:bv[8] + y:bv[8]) & z:bv[8] "
			"= { 0 }:bv[8] && !(x:bv[8] = { 0 }:bv[8])).");
		const tref eq = positive(f);
		CHECK(!ap::is_pure_formula<node_t>(eq, nullptr, &f.P));
		CHECK(ap::is_linear_arithmetic<node_t>(eq));
		CHECK(!ap::pure_finite_opaque<node_t>(eq, f.P, owner(f)));
		CHECK(same_list(arithmetic_split(f).rest, f.conjuncts));
		const tref got = ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c);
		check_against_source(got, f);
	}
}

// --- a closed unit ----------------------------------------------------------------

TEST_CASE("V14: a closed unit is one query of the engine that reads it") {
	// Each source is the unit itself, its `ctx` the one over its own block.
	auto decided = [](const char* src) {
		fixture f = make(src);
		return ap::decide_closed_finite_unit<node_t>(
			ap::prepare_terms<node_t>(f.quantified), f.c);
	};
	SUBCASE("LINEAR: the sweep decides it, no solver asked") {
		[[maybe_unused]] const size_t asked =
			entries<ap::table::solver_memo>();
		CHECK(tau::get(decided("ex z (!({ 1 }:bv[3] < z:bv[3]) "
			"&& !(z:bv[3] < { 1 }:bv[3])).")).equals_T());
		CHECK(tau::get(decided("ex z (!({ 1 }:bv[3] < z:bv[3]) "
			"&& !(z:bv[3] < { 2 }:bv[3])).")).equals_F());
		CHECK(entries<ap::table::solver_memo>() == asked);
	}
	SUBCASE("impure: the solver decides it") {
		// V3's squares modulo 4.
		CHECK(tau::get(decided("ex x (x:bv[2] * x:bv[2] "
			"= { 1 }:bv[2]).")).equals_T());
		CHECK(tau::get(decided("ex x (x:bv[2] * x:bv[2] "
			"= { 2 }:bv[2]).")).equals_F());
	}
	SUBCASE("opaque: the unit stays") {
		fixture f = make("ex x (x:bv[2] = { 0 }:bv[2] && q(x:bv[2])).");
		const tref u = ap::prepare_terms<node_t>(f.quantified);
		CHECK(same(ap::decide_closed_finite_unit<node_t>(u, f.c), u));
	}
}

} // TEST_SUITE

// --- the arithmetic isolation's reading -------------------------------------------

namespace {

const size_t bv8 = bv_type_id<node_t>(8);

tref v8(const char* name) { return tau::build_bf_variable(name, bv8); }
tref k8(uint64_t v) {
	return pack_modular_constant<node_t>(bv8, modular_word(8, v).to_bits());
}
tref var8(const char* name) { return tau::trim(v8(name)); }

/// The atoms as written, no hook between them, and prepared: what the
/// router reads in the backed regime.
tref eq(tref l, tref r) {
	return ap::prepare_terms<node_t>(tau::get(tau::wff,
		tau::get(tau::bf_eq, l, r)));
}
tref lt(tref l, tref r) {
	return ap::prepare_terms<node_t>(tau::get(tau::wff,
		tau::get(tau::bf_lt, l, r)));
}
tref negated(tref a) { return tau::get(tau::wff, tau::get(tau::wff_neg, a)); }

/// The side @p i of the literal @p c.
tref side(tref c, size_t i) {
	const auto& t = tau::get(ap::atom_of<node_t>(c))[0];
	return i ? t.second() : t.first();
}

/// The only occurrence of @p x in @p r.
const ap::occurrence& only(const ap::arith_reading<node_t>& r, tref x) {
	const auto o = r.of(x);
	REQUIRE(o.size() == 1);
	return o[0];
}

bool word_is(const modular_word& w, uint64_t v) {
	return w == modular_word(8, v);
}

/// @p rest holds the monomial {@p a} with @p c alone, and @p constant.
bool rest_is(const ap::form_rest& rest, tref a, uint64_t c,
	uint64_t constant)
{
	return rest.size() == 1 && rest[0].m.size() == 1
		&& same(rest[0].m[0], a) && word_is(rest[0].c, c)
		&& word_is(rest.constant(), constant);
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: the reading") {

using kind = ap::occurrence_kind;

TEST_CASE("R1: an arithmetic leaf side reads as its form") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	// `3 × x ⊞ y = z`: the left side one leaf, the right a decision variable.
	const tref c = eq(build_bf_add<node_t>(build_bf_mul<node_t>(k8(3), x), y),
		z);
	REQUIRE(!term_handle<node_t>::is_bdd_backed(side(c, 0)));
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 1)));
	const ap::arith_reading<node_t> r(c, { var8("x"), var8("y") });
	CHECK(r.is_equation());
	CHECK(!r.negated());
	const ap::occurrence& ox = only(r, var8("x"));
	CHECK(ox.kind == kind::ring_linear);
	CHECK(word_is(r.coefficient(ox), 3));
	// p = 3·x + y − z: the rest of x is y − z.
	const ap::form_rest rest = r.rest(ox);
	REQUIRE(rest.size() == 2);
	CHECK(word_is(rest.constant(), 0));
	const ap::occurrence& oy = only(r, var8("y"));
	CHECK(oy.kind == kind::ring_linear);
	CHECK(word_is(r.coefficient(oy), 1));
	CHECK(r.rest(oy).size() == 2);
	CHECK(r.form(0).terms.size() == 3);
	// `z` is no block variable: no occurrence.
	CHECK(r.of(var8("z")).empty());
	CHECK(r.occurrences().size() == 2);
}

TEST_CASE("R2: a lone decision variable reads as its monomial") {
	const tref x = v8("x"), y = v8("y");
	const tref c = negated(eq(x, build_bf_add<node_t>(y, k8(1))));
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 0)));
	const ap::arith_reading<node_t> r(c, { var8("x") });
	CHECK(r.negated());
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::ring_linear);
	CHECK(word_is(r.coefficient(o), 1));
	// p = x − y − 1
	CHECK(rest_is(r.rest(o), y, 255, 255));
}

TEST_CASE("R3: the complement of either reads as -AF - 1") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	SUBCASE("of a decision variable") {
		const tref c = eq(build_bf_neg<node_t>(x), build_bf_add<node_t>(y,
			k8(1)));
		REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 0)));
		const ap::arith_reading<node_t> r(c, { var8("x") });
		const ap::occurrence& o = only(r, var8("x"));
		CHECK(o.kind == kind::ring_linear);
		CHECK(word_is(r.coefficient(o), 255));
		// p = −x − 1 − y − 1
		CHECK(rest_is(r.rest(o), y, 255, 254));
	}
	SUBCASE("of an arithmetic leaf") {
		const tref c = eq(build_bf_neg<node_t>(build_bf_add<node_t>(x, y)),
			z);
		const ap::arith_reading<node_t> r(c, { var8("x") });
		const ap::occurrence& o = only(r, var8("x"));
		CHECK(o.kind == kind::ring_linear);
		CHECK(word_is(r.coefficient(o), 255));
		CHECK(word_is(r.rest(o).constant(), 255));
	}
}

TEST_CASE("R4: constants and the terminals") {
	const tref xy = build_bf_add<node_t>(v8("x"), v8("y"));
	auto constant_of_rest = [](tref c) {
		const ap::arith_reading<node_t> r(c, { var8("x") });
		const ap::occurrence& o = only(r, var8("x"));
		CHECK(o.kind == kind::ring_linear);
		return r.rest(o).constant();
	};
	CHECK(word_is(constant_of_rest(eq(xy, tau::_0(bv8))), 0));
	// The terminal 1 is every bit set, 2ⁿ − 1.
	CHECK(word_is(constant_of_rest(eq(xy, tau::_1(bv8))), 1));
	CHECK(word_is(constant_of_rest(eq(xy, k8(5))), 251));
}

TEST_CASE("R5: any other BDD is one Boolean atom, a Boolean side") {
	const tref x = v8("x"), y = v8("y"), w = v8("w"), z = v8("z");
	const tref xy = build_bf_and<node_t>(x, y);
	const tref backed = eq(xy, w);
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(backed, 0)));
	const ap::arith_reading<node_t> r(backed, { var8("x"), var8("y") });
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::boolean_side);
	CHECK(same(o.key, side(backed, 0)));
	CHECK(word_is(r.coefficient(o), 1));
	CHECK(only(r, var8("y")).kind == kind::boolean_side);
	SUBCASE("the same atom inside a leaf has the same key") {
		// `x·y ⊞ z = 3`: the leaf's plain Boolean atom is keyed by its BDD.
		const tref c = eq(build_bf_add<node_t>(xy, z), k8(3));
		REQUIRE(!term_handle<node_t>::is_bdd_backed(side(c, 0)));
		const ap::arith_reading<node_t> s(c, { var8("x") });
		const ap::occurrence& p = only(s, var8("x"));
		CHECK(p.kind == kind::slot);
		CHECK(same(p.key, o.key));
	}
	SUBCASE("and inside an order atom") {
		const ap::arith_reading<node_t> s(lt(xy, z), { var8("x") });
		const ap::occurrence& p = only(s, var8("x"));
		CHECK(p.kind == kind::slot);
		CHECK(p.side == 0);
		CHECK(same(p.key, o.key));
	}
}

TEST_CASE("R6: a leaf holding x hides it") {
	const tref x = v8("x"), y = v8("y");
	// `x ∪ (x ⊞ 1) = y`: x a decision variable and inside a leaf.
	const tref c = eq(build_bf_or<node_t>(x, build_bf_add<node_t>(x, k8(1))),
		y);
	REQUIRE(term_handle<node_t>::is_bdd_backed(side(c, 0)));
	const ap::arith_reading<node_t> r(c, { var8("x") });
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::unreadable);
	CHECK(o.hidden);
}

TEST_CASE("R7: unreadable occurrences") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	auto occurrence_of_x = [](tref c) { return only(ap::arith_reading<node_t>(c,
		{ var8("x") }), var8("x")); };
	SUBCASE("in a product") {
		const ap::occurrence o = occurrence_of_x(eq(build_bf_mul<node_t>(x, y), z));
		CHECK(o.kind == kind::unreadable);
		CHECK(!o.hidden);
	}
	SUBCASE("under an opaque operator") {
		CHECK(occurrence_of_x(eq(build_bf_div<node_t>(x, k8(3)), z)).kind
			== kind::unreadable);
	}
	SUBCASE("in two monomials") {
		// `x·y ⊞ x = z`: the slot and the variable both hold x.
		CHECK(occurrence_of_x(eq(build_bf_add<node_t>(build_bf_and<node_t>(x, y),
			x), z)).kind == kind::unreadable);
	}
}

TEST_CASE("R8: an order atom reads side by side") {
	const tref x = v8("x"), y = v8("y");
	// `3 × x ⊞ y < x`: one affine form per side.
	const tref c = negated(lt(build_bf_add<node_t>(build_bf_mul<node_t>(k8(3),
		x), y), x));
	const ap::arith_reading<node_t> r(c, { var8("x") });
	CHECK(r.is_order_atom());
	CHECK(r.negated());
	const auto o = r.of(var8("x"));
	REQUIRE(o.size() == 2);
	CHECK(o[0].kind == kind::affine);
	CHECK(o[0].side == 0);
	CHECK(word_is(r.coefficient(o[0]), 3));
	CHECK(rest_is(r.rest(o[0]), y, 1, 0));
	CHECK(o[1].kind == kind::affine);
	CHECK(o[1].side == 1);
	CHECK(word_is(r.coefficient(o[1]), 1));
	CHECK(r.rest(o[1]).size() == 0);
}

TEST_CASE("R9: a negative tree and a binder unit are unread") {
	const tref x = v8("x"), y = v8("y"), z = v8("z"), w = v8("w");
	const tref tree = ap::prepare_terms<node_t>(tau::get(tau::wff,
		tau::get(tau::wff_or, negated(tau::get(tau::wff, tau::get(
			tau::bf_eq, build_bf_add<node_t>(x, y), z))), negated(
			tau::get(tau::wff, tau::get(tau::bf_eq, x, w))))));
	REQUIRE(ap::is_negative_tree<node_t>(tree));
	const ap::arith_reading<node_t> r(tree, { var8("x"), var8("w") });
	CHECK(only(r, var8("x")).kind == kind::unread);
	CHECK(only(r, var8("w")).kind == kind::unread);
	const tref unit = tau::build_wff_all(tau::build_variable("w", bv8),
		eq(build_bf_add<node_t>(x, w), z), false);
	const ap::arith_reading<node_t> u(unit, { var8("x") });
	CHECK(only(u, var8("x")).kind == kind::unread);
	// A conjunct free of the block has no occurrence.
	CHECK(ap::arith_reading<node_t>(eq(y, z), { var8("x") })
		.occurrences().empty());
}

TEST_CASE("R10: an even coefficient in an order atom is scaled") {
	const tref x = v8("x"), y = v8("y"), z = v8("z");
	// `2 × x ⊞ y < z`
	const ap::arith_reading<node_t> r(lt(build_bf_add<node_t>(
		build_bf_mul<node_t>(k8(2), x), y), z), { var8("x") });
	const ap::occurrence& o = only(r, var8("x"));
	CHECK(o.kind == kind::scaled);
	CHECK(o.side == 0);
	CHECK(word_is(r.coefficient(o), 2));
	CHECK(rest_is(r.rest(o), y, 1, 0));
}

} // TEST_SUITE

// --- the arithmetic isolation's moves ---------------------------------------------

namespace {

/// `∃X′(indep ∧ clause)`, what an isolation claims equivalent to its input.
tref isolated(const ap::isolation<node_t>& iso) {
	return ap::rewrap<node_t>(ap::simplified_and_join<node_t>(ap::concat(
		trefs{ iso.indep }, iso.conjuncts)), iso.X);
}

/// The isolation of a fixture, required to have rewritten it.
ap::isolation<node_t> isolate(const fixture& f) {
	auto iso = ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
	REQUIRE(iso.has_value());
	return *iso;
}

/// The isolation eliminated the whole block: nothing but `indep` is left.
void check_eliminated(const ap::isolation<node_t>& iso, const fixture& f) {
	CHECK(iso.X.empty());
	CHECK(iso.conjuncts.empty());
	check_against_source(isolated(iso), f);
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: COUNT and FM") {

TEST_CASE("I1: COUNT drops the disequations of a variable they cannot pin") {
	SUBCASE("odd coefficients, k = 2") {
		fixture f = make("ex x (!(x:bv[8] + y:bv[8] = z:bv[8]) "
			"&& !(x:bv[8] * { 3 }:bv[8] + w:bv[8] = { 0 }:bv[8])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("odd coefficients, k = 3 of 2² values") {
		fixture f = make("ex x (!(x:bv[2] + a:bv[2] = b:bv[2]) "
			"&& !(x:bv[2] + c:bv[2] = d:bv[2]) "
			"&& !(x:bv[2] * { 3 }:bv[2] + e:bv[2] = { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("an even coefficient: 2 + 1 < 2²") {
		fixture f = make("ex x (!(x:bv[2] * { 2 }:bv[2] + a:bv[2] "
			"= { 0 }:bv[2]) && !(x:bv[2] + b:bv[2] = { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("2 + 2 is not below 2²: CONVERT, no COUNT") {
		// `a = 0, b = 2` excludes all four values. Both disequations are
		// CONVERTED into pure ones, `x` at Boolean positions alone.
		fixture f = make("ex x (!(x:bv[2] * { 2 }:bv[2] + a:bv[2] "
			"= { 0 }:bv[2]) && !(x:bv[2] * { 2 }:bv[2] + b:bv[2] "
			"= { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		for (tref m : iso.conjuncts) {
			CHECK(ap::is_literal<node_t>(m));
			CHECK(ap::is_pure_formula<node_t>(m, nullptr, &iso.X));
		}
		check_against_source(isolated(iso), f);
		check_against_source(ap::eliminate_finite_clause<node_t>(
			f.conjuncts, f.P, f.c), f);
	}
	SUBCASE("a rest holding another block variable") {
		// `y` stays in its slot, read by the pure tiers.
		fixture f = make("ex x ex y (!(x:bv[8] + y:bv[8] = a:bv[8]) "
			"&& !(x:bv[8] + y:bv[8] * { 3 }:bv[8] = b:bv[8]) "
			"&& y:bv[8] & a:bv[8] = { 0 }:bv[8]).");
		const auto iso = isolate(f);
		REQUIRE(iso.conjuncts.size() == 1);
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(ap::is_pure_formula<node_t>(iso.conjuncts[0]));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("I2: FM, every PAIR row") {
	struct row { const char* src; size_t atoms; };
	const row rows[] = {
		// ℓ < x, x < υ ↦ ℓ < υ ∧ ℓ ⊞ 1 < υ
		{ "ex x (a:bv[8] < x:bv[8] && x:bv[8] < b:bv[8]).", 2 },
		// ¬(x < ℓ), x < υ ↦ ℓ < υ
		{ "ex x (!(x:bv[8] < a:bv[8]) && x:bv[8] < b:bv[8]).", 1 },
		// ℓ < x, ¬(υ < x) ↦ ℓ < υ
		{ "ex x (a:bv[8] < x:bv[8] && !(b:bv[8] < x:bv[8])).", 1 },
		// ¬(x < ℓ), ¬(υ < x) ↦ ¬(υ < ℓ)
		{ "ex x (!(x:bv[8] < a:bv[8]) && !(b:bv[8] < x:bv[8])).", 1 } };
	for (const row& r : rows) {
		CAPTURE(r.src);
		fixture f = make(r.src);
		const auto iso = isolate(f);
		CHECK(get_cnf_wff_clauses<node_t>(iso.indep).size() == r.atoms);
		check_eliminated(iso, f);
	}
}

TEST_CASE("I3: FM, the LONE rows") {
	SUBCASE("a strict lower alone: ℓ < 2ⁿ − 1") {
		fixture f = make("ex x (a:bv[8] < x:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("a strict upper alone: 0 < υ") {
		fixture f = make("ex x (x:bv[8] < b:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("non-strict alone: T") {
		// COUNT takes these ahead of FM, with the same answer.
		for (const char* src : { "ex x (!(x:bv[8] < a:bv[8])).",
			"ex x (!(b:bv[8] < x:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			CHECK(tau::get(iso.indep).equals_T());
			check_eliminated(iso, f);
		}
	}
}

TEST_CASE("I4: FM reads the boundary disequations and CONSTANT RIGHT as "
	"bounds") {
	SUBCASE("¬(x = 0), the strict lower 0") {
		fixture f = make("ex x (!(x:bv[8] = { 0 }:bv[8]) "
			"&& x:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("¬(x = 2ⁿ − 1), the strict upper 2ⁿ − 1") {
		fixture f = make("ex x (!(x:bv[8] = { 255 }:bv[8]) "
			"&& a:bv[8] < x:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("CONSTANT RIGHT's ¬(x < c ⊞ 1), the non-strict lower c ⊞ 1") {
		fixture f = make("ex x ({ 3 }:bv[8] < x:bv[8] "
			"&& x:bv[8] < b:bv[8]).");
		for (tref& m : f.conjuncts)
			if (ap::is_order_atom<node_t>(m)
				&& pack_modular_bits<node_t>(bv8, side(m, 0)))
					m = ap::simplify_atom<node_t>(m,
						ap::regime::backed);
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return ap::is_negated_atom<node_t>(m)
				&& same(side(m, 1), k8(4)); }));
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("I5: FM over several bounds, holding outer and block variables") {
	SUBCASE("two lowers and two uppers: four pairs") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] "
			"&& !(x:bv[8] < b:bv[8]) && x:bv[8] < c:bv[8] "
			"&& !(d:bv[8] < x:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a bound holding another block variable") {
		fixture f = make("ex x ex y (y:bv[8] < x:bv[8] "
			"&& x:bv[8] < a:bv[8] + y:bv[8] "
			"&& !(y:bv[8] < b:bv[8])).");
		const auto iso = isolate(f);
		CHECK(std::ranges::none_of(iso.X, [&f](tref v) {
			return same(v, f.P[0]); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a chain of bounds eliminates the block") {
		fixture f = make("ex x ex y (a:bv[8] < y:bv[8] "
			"&& y:bv[8] < x:bv[8] && x:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("I6: an unreadable candidate is skipped, FM goes on with the next") {
	// `x` in a product fails RE_CHECK; `y` is bounded alone.
	fixture f = make("ex x ex y (x:bv[8] * x:bv[8] = a:bv[8] "
		"&& x:bv[8] < y:bv[8] && y:bv[8] < b:bv[8]).");
	const auto iso = isolate(f);
	CHECK(same_list(iso.X, { f.P[0] }));
	CHECK(std::ranges::none_of(iso.conjuncts, [&f](tref m) {
		return ap::free_in<node_t>(m, f.P[1]); }));
	check_against_source(isolated(iso), f);
}

TEST_CASE("I7: a literal whose form cancels x loses x before x leaves") {
	auto cancels = [](const fixture& f) {
		return std::ranges::any_of(f.conjuncts, [&f](tref m) {
			const ap::arith_reading<node_t> r(m, f.P);
			return r.is_equation() && r.of(f.P[0]).empty()
				&& !r.vars().empty();
		});
	};
	SUBCASE("FM") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = x:bv[8] "
			"&& a:bv[8] < x:bv[8]).");
		REQUIRE(cancels(f));
		check_eliminated(isolate(f), f);
	}
	SUBCASE("COUNT") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = x:bv[8] "
			"&& !(x:bv[8] + a:bv[8] = b:bv[8])).");
		REQUIRE(cancels(f));
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("I8: step 1′ hands the pure tiers what is left: no sweep, no "
	"solver") {
	fixture f = make("ex x ex u (a:bv[8] < x:bv[8] && x:bv[8] < b:bv[8] "
		"&& u:bv[8] & c:bv[8] = { 0 }:bv[8] "
		"&& !(u:bv[8] = { 0 }:bv[8])).");
	const size_t asked = entries<ap::table::solver_memo>();
	const size_t swept = entries<ap::table::qbf_memo>();
	const tref got = ap::eliminate_finite_clause<node_t>(f.conjuncts, f.P,
		f.c);
	CHECK(entries<ap::table::qbf_memo>() == swept);
	CHECK(entries<ap::table::solver_memo>() == asked);
	CHECK(binder_count(got) == 0);
	CHECK(!tau::get(got).equals_T());
	CHECK(!tau::get(got).equals_F());
	check_against_source(got, f);
}

TEST_CASE("I9: an occurrence in a negative tree or a unit blocks both moves") {
	for (const char* src : {
		"ex x (a:bv[8] < x:bv[8] && (!(x:bv[8] + b:bv[8] = c:bv[8]) "
			"|| !(x:bv[8] = d:bv[8]))).",
		"ex x (!(x:bv[8] + a:bv[8] = b:bv[8]) "
			"&& all y (!(y:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + y:bv[8] = c:bv[8])).",
		"ex x (a:bv[8] < x:bv[8] && all y (!(y:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] < y:bv[8]))." })
	{
		CAPTURE(src);
		fixture f = make(src);
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return !ap::is_literal<node_t>(m); }));
		CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
	}
}

} // TEST_SUITE

// --- SOLVE, CONVERT, RENAME and the transaction -----------------------------------

namespace {

/// Is @p v still a variable of the isolation's block?
bool kept_in(const ap::isolation<node_t>& iso, tref v) {
	return std::ranges::any_of(iso.X, [v](tref x) { return same(x, v); });
}

/// Every conjunct left is PURE RELATIVE TO what is left of the block: the
/// part was kept FULLY PURE.
bool all_pure(const ap::isolation<node_t>& iso) {
	return std::ranges::all_of(iso.conjuncts, [&iso](tref m) {
		return ap::is_pure_formula<node_t>(m, nullptr, &iso.X); });
}

/// The isolation of @p src: no part kept a move.
void check_declined(const char* src) {
	CAPTURE(src);
	fixture f = make(src);
	CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
}

/// The ALL pass alone over a fixture of one part: the part's formula when
/// a move fired; @p unsafe says whether an unsafe one did.
std::optional<tref> all_pass(const fixture& f, bool* unsafe = nullptr) {
	namespace d = ap::isolate_detail;
	d::part_isolation<node_t> p(f.conjuncts, f.P, d::move_set::all);
	const std::optional<tref> r = p.run();
	if (unsafe) *unsafe = p.unsafe();
	return r;
}

/// The SAFE pass alone over a fixture of one part: the part's formula when a
/// move fired. It has no RENAME to take an offset off `x`.
std::optional<tref> safe_pass(const fixture& f) {
	namespace d = ap::isolate_detail;
	return d::part_isolation<node_t>(f.conjuncts, f.P, d::move_set::safe)
		.run();
}

/// The SAFE pass took the whole block out; its formula comes back.
tref check_safe_eliminated(const fixture& f) {
	const std::optional<tref> r = safe_pass(f);
	REQUIRE(r.has_value());
	for (tref v : f.P) CHECK(!ap::free_in<node_t>(*r, v));
	check_against_source(*r, f);
	return *r;
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: SOLVE, CONVERT, RENAME and the "
	"transaction") {

TEST_CASE("S1: SOLVE with v = 0") {
	SUBCASE("an odd a, unsafe, kept: the part ends fully pure") {
		fixture f = make("ex x (x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a = 1 and a = 2ⁿ − 1, safe") {
		for (const char* src : {
			"ex x (x:bv[8] + y:bv[8] = z:bv[8] "
				"&& !(x:bv[8] & c:bv[8] = d:bv[8])).",
			"ex x (x:bv[8] * { 255 }:bv[8] + y:bv[8] = z:bv[8] "
				"&& x:bv[8] & c:bv[8] = { 0 }:bv[8]).",
			"ex x (x:bv[3] * { 7 }:bv[3] + y:bv[3] = z:bv[3] "
				"&& x:bv[3] & c:bv[3] = { 0 }:bv[3])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
		}
	}
}

TEST_CASE("S2: SOLVE enters negative trees and binder units") {
	SUBCASE("into a negative tree") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) "
			"|| !(x:bv[8] = c:bv[8]))).");
		REQUIRE(std::ranges::any_of(f.conjuncts,
			ap::is_negative_tree<node_t>));
		check_eliminated(isolate(f), f);
	}
	SUBCASE("into a binder unit") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = c:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a candidate through a tree alone") {
		// `x` is under no arithmetic in its equation, only in the tree.
		fixture f = make("ex x (x:bv[8] = y:bv[8] + { 1 }:bv[8] "
			"&& (!(x:bv[8] + a:bv[8] = b:bv[8]) "
			"|| !(x:bv[8] = c:bv[8]))).");
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S3: PIVOT ORDER pivots y in 3 × x ⊞ y = z ∧ x < w") {
	// `y` is ring-linear alone, so it goes first and leaves `x` one bound,
	// which FM takes: no multiplier is ever brought in.
	fixture f = make("ex x ex y (x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8] "
		"&& x:bv[8] < w:bv[8]).");
	const auto iso = isolate(f);
	CHECK(!holds(iso.indep, tau::bf_mul));
	check_eliminated(iso, f);
}

TEST_CASE("S4: SOLVE with v > 0, the mask") {
	SUBCASE("t·M_v = 0 is conjoined and x stays at Boolean positions") {
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a disequation of lower valuation is CONVERTED first") {
		fixture f = make("ex x (x:bv[8] * { 4 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& !(x:bv[8] * { 2 }:bv[8] + a:bv[8] = b:bv[8]) "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("skipped when x stays in an order atom") {
		// `x < w` is below `v`: the multiple leaves it, COUNT cannot drop it.
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] < w:bv[8]).");
	}
	SUBCASE("bv[2] and bv[3], the valuation n − 1") {
		for (const char* src : {
			"ex x (x:bv[2] * { 2 }:bv[2] + y:bv[2] = z:bv[2] "
				"&& x:bv[2] & c:bv[2] = d:bv[2]).",
			"ex x (x:bv[3] * { 4 }:bv[3] + y:bv[3] = z:bv[3] "
				"&& x:bv[3] & c:bv[3] = d:bv[3]).",
			"ex x (x:bv[3] * { 2 }:bv[3] + y:bv[3] = z:bv[3] "
				"&& !(x:bv[3] + a:bv[3] = b:bv[3]) "
				"&& x:bv[3] & c:bv[3] = d:bv[3])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			CHECK(same_list(iso.X, f.P));
			CHECK(all_pure(iso));
			check_against_source(isolated(iso), f);
		}
	}
}

TEST_CASE("S5: CONVERT") {
	for (const char* src : {
		// v = 0: `¬(x = R)`
		"ex x (!(x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8]) "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).",
		// v > 0: `¬(t·M_v ∪ (x + R)·M_{n−v} = 0)`
		"ex x (!(x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8]) "
			"&& x:bv[8] & c:bv[8] = d:bv[8])." })
	{
		CAPTURE(src);
		fixture f = make(src);
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("beside an unread occurrence at Boolean positions") {
		// CONVERT rewrites its literal alone; the tree holds `x` at Boolean
		// positions, so the part is kept fully pure.
		fixture f = make("ex x (!(x:bv[8] * { 2 }:bv[8] + a:bv[8] "
			"= { 0 }:bv[8]) && (!(x:bv[8] & b:bv[8] = { 0 }:bv[8]) "
			"|| !(x:bv[8] & c:bv[8] = d:bv[8]))).");
		REQUIRE(std::ranges::any_of(f.conjuncts,
			ap::is_negative_tree<node_t>));
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		CHECK(std::ranges::any_of(iso.conjuncts,
			ap::is_negative_tree<node_t>));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("bv[2]: ∃x(x = 0 ∧ ¬(2x ⊞ 1 = 0)) is T") {
		fixture f = make("ex x (x:bv[2] = { 0 }:bv[2] "
			"&& !(x:bv[2] * { 2 }:bv[2] + { 1 }:bv[2] = { 0 }:bv[2])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
}

namespace {

/// Is every `bv[8]` constant of @p n within @p max of `0` or of `2⁸`?
bool small_constants(tref n, uint64_t max) {
	return tau::get(finished(n)).find_top([max](tref m) {
		const auto& t = tau::get(m);
		if (!t.is(tau::bf) || t.get_ba_type() != bv8) return false;
		const auto bits = pack_modular_bits<node_t>(bv8, m);
		if (!bits) return false;
		const uint64_t c = std::stoull(*bits, nullptr, 2);
		return c > max && 256 - c > max;
	}) == nullptr;
}

/// Is @p m a literal on an order atom?
bool order_literal(tref m) {
	return ap::is_literal<node_t>(m)
		&& ap::is_order_atom<node_t>(ap::atom_of<node_t>(m));
}

/// `∃x (2·x = 2 ∧ ¬(x = 1) ∧ blocker)` over `bv[4]`.
std::string beside_pivot(const char* blocker) {
	return std::string("ex x (x:bv[4] * { 2 }:bv[4] = { 2 }:bv[4] "
		"&& !(x:bv[4] = { 1 }:bv[4]) && ") + blocker + ").";
}

} // namespace

TEST_CASE("S17: SOLVE with v > 0, the multiple and Prop 3") {
	SUBCASE("2·x = t ∧ 6·x ⊞ y ≤ 4 is t·1 = 0 ∧ 3·t ⊞ y ≤ 4") {
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] = t:bv[8] "
			"&& !({ 4 }:bv[8] < x:bv[8] * { 6 }:bv[8] + y:bv[8])).");
		bool unsafe = true;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		const auto iso = isolate(f);
		const trefs out = get_cnf_wff_clauses<node_t>(iso.indep);
		REQUIRE(out.size() == 2);
		// The order atom holds `3·t`; Prop 3 is the mask, with no product.
		for (tref m : out)
			CHECK(holds(finished(m), tau::bf_mul) == order_literal(m));
		check_eliminated(iso, f);
	}
	SUBCASE("a scaled side on either side, x on the right of its equation") {
		for (const char* src : {
			"ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
				"&& x:bv[8] * { 6 }:bv[8] + a:bv[8] < b:bv[8]).",
			"ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
				"&& b:bv[8] < x:bv[8] * { 6 }:bv[8] + a:bv[8]).",
			"ex x (z:bv[8] = x:bv[8] * { 4 }:bv[8] + y:bv[8] "
				"&& !(x:bv[8] * { 12 }:bv[8] + a:bv[8] < b:bv[8])).",
			"ex x (x:bv[16] * { 2 }:bv[16] + y:bv[16] = z:bv[16] "
				"&& x:bv[16] * { 6 }:bv[16] + a:bv[16] < b:bv[16])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_safe_eliminated(f);
			check_eliminated(isolate(f), f);
		}
	}
	SUBCASE("a = 2ⁿ − 2ᵛ, SAFE: 6·x is 3·(z ⊟ y), never 131·(z ⊟ y)") {
		fixture f = make("ex x (x:bv[8] * { 254 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 6 }:bv[8] + a:bv[8] < b:bv[8]).");
		REQUIRE(std::ranges::any_of(f.conjuncts, [&f](tref m) {
			const ap::arith_reading<node_t> r(m, f.P);
			return r.is_equation() && word_is(r.coefficient(
				only(r, f.P[0])), 254); }));
		const tref r = check_safe_eliminated(f);
		size_t atoms = 0;
		for (tref m : get_cnf_wff_clauses<node_t>(r)) if (order_literal(m)) {
			++atoms;
			CHECK(small_constants(m, 3));
		}
		CHECK(atoms == 1);
	}
	SUBCASE("(dis)equations at or above v lose x, two of one valuation") {
		for (const char* src : {
			"ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
				"&& !(x:bv[8] * { 4 }:bv[8] + a:bv[8] = b:bv[8])).",
			"ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
				"&& x:bv[8] * { 4 }:bv[8] + a:bv[8] = b:bv[8] "
				"&& !(x:bv[8] * { 8 }:bv[8] + c:bv[8] = d:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_safe_eliminated(f);
			check_eliminated(isolate(f), f);
		}
		// The pivot is the first in content order; with `6·x` it is no
		// SAFE pivot.
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 6 }:bv[8] + a:bv[8] = b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a rewritten literal folding to T and to F") {
		// `4·x` is `2·y` under `2·x = y`.
		fixture t = make("ex x (x:bv[8] * { 2 }:bv[8] = y:bv[8] "
			"&& x:bv[8] * { 4 }:bv[8] = y:bv[8] * { 2 }:bv[8]).");
		const auto it = isolate(t);
		CHECK(get_cnf_wff_clauses<node_t>(it.indep).size() == 1);
		check_eliminated(it, t);
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] = y:bv[8] "
			"&& !(x:bv[8] * { 4 }:bv[8] = y:bv[8] * { 2 }:bv[8])).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_F());
		check_eliminated(iso, f);
	}
	SUBCASE("Prop 3 linear: q a sum") {
		fixture f = make("ex x (x:bv[8] * { 4 }:bv[8] + y:bv[8] = z:bv[8]).");
		const auto iso = isolate(f);
		CHECK(holds(finished(iso.indep), tau::bf_mul));
		check_eliminated(iso, f);
	}
	SUBCASE("Prop 3 linear: a chain over even pivots") {
		// COUNT against `4·x` drops `¬(x = c)`, so `x` goes first; Prop 3
		// leaves `2ⁿ⁻¹·y ⊞ 2ⁿ⁻²·a = 0`, which `y` reads beside `8·y = b`.
		fixture f = make("ex x ex y (x:bv[8] * { 4 }:bv[8] "
			"= y:bv[8] * { 2 }:bv[8] + a:bv[8] && !(x:bv[8] = c:bv[8]) "
			"&& y:bv[8] * { 8 }:bv[8] = b:bv[8]).");
		bool unsafe = true;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		check_eliminated(isolate(f), f);
	}
	SUBCASE("Prop 3 linear: 2ⁿ⁻ᵛ takes a block variable out") {
		// `128·(2·y ⊞ a)` is `128·a`: `y` is left at Boolean positions.
		fixture f = make("ex x ex y (x:bv[8] * { 2 }:bv[8] "
			"= y:bv[8] * { 2 }:bv[8] + a:bv[8] "
			"&& y:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(!ap::free_in<node_t>(iso.indep, f.P[1]));
		CHECK(holds(finished(iso.indep), tau::bf_mul));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("Prop 3 with the mask: q a plain Boolean term") {
		for (const char* src : {
			"ex x (x:bv[8] * { 4 }:bv[8] = y:bv[8] & z:bv[8]).",
			// nothing below the pivot: no COUNT, which would drop it
			"ex x (x:bv[8] * { 2 }:bv[8] = t:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			CHECK(!tau::get(iso.indep).equals_T());
			CHECK(!holds(finished(iso.indep), tau::bf_mul));
			check_eliminated(iso, f);
		}
	}
	SUBCASE("a candidate failing RE_CHECK by its scaled sides") {
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 4 }:bv[8] + a:bv[8] < b:bv[8] "
			"&& c:bv[8] < x:bv[8] * { 6 }:bv[8] + d:bv[8]).");
		REQUIRE(std::ranges::count_if(f.conjuncts, [&f](tref m) {
			const ap::arith_reading<node_t> r(m, f.P);
			const auto o = r.of(f.P[0]);
			return o.size() == 1
				&& o[0].kind == ap::occurrence_kind::scaled; }) == 2);
		check_safe_eliminated(f);
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S17: COUNT against the pivot") {
	SUBCASE("two disequations below v drop, then Prop 3") {
		fixture f = make("ex x (x:bv[8] * { 4 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& !(x:bv[8] + a:bv[8] = b:bv[8]) "
			"&& !(x:bv[8] * { 3 }:bv[8] + c:bv[8] = d:bv[8])).");
		bool unsafe = true;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		const auto iso = isolate(f);
		CHECK(get_cnf_wff_clauses<node_t>(iso.indep).size() == 1);
		check_eliminated(iso, f);
	}
	SUBCASE("the retry: a drop in part, then CONVERT and the mask") {
		// At `k₀ = 3`, `4 + 4 + 1` values reach 2³; at `k₀ = 2` the odd
		// disequation drops.
		fixture f = make("ex x (x:bv[8] * { 8 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& !(x:bv[8] * { 4 }:bv[8] + a:bv[8] = b:bv[8]) "
			"&& !(x:bv[8] * { 4 }:bv[8] + c:bv[8] = d:bv[8]) "
			"&& !(x:bv[8] + u:bv[8] = w:bv[8])).");
		CHECK(safe_pass(f).has_value());
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		CHECK(std::ranges::none_of(iso.conjuncts, [](tref m) {
			return ap::free_in<node_t>(m, var8("u")); }));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S17: the residue path") {
	SUBCASE("disequations COUNT cannot drop are CONVERTED, then the mask") {
		fixture f = make("ex x (x:bv[4] * { 2 }:bv[4] + y:bv[4] = z:bv[4] "
			"&& !(x:bv[4] + a:bv[4] = b:bv[4]) "
			"&& !(x:bv[4] + c:bv[4] = d:bv[4])).");
		CHECK(!safe_pass(f));
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a mixed order atom keeps x, and the part rolls back") {
		const char* src = "ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 4 }:bv[8] + a:bv[8] < x:bv[8] + b:bv[8]).";
		fixture f = make(src);
		bool unsafe = false;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		check_declined(src);
	}
	SUBCASE("the multiple, then the mask; SAFE takes no multiple") {
		// `x & c = d` is the residue, so the SAFE pass leaves the order
		// atom as it is.
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 6 }:bv[8] + a:bv[8] < b:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		CHECK(!safe_pass(f));
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		CHECK(std::ranges::none_of(iso.conjuncts, [&f](tref m) {
			return order_literal(m) && ap::free_in<node_t>(m, f.P[0]); }));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S17: declines") {
	SUBCASE("COUNT against the pivot reads every occurrence") {
		// The SAFE pass has no other move. Beside `x & 8 = 0` the clause is
		// `F`, while the count alone would drop `¬(x = 1)`.
		for (const char* blocker : {
			"x:bv[4] & { 8 }:bv[4] = { 0 }:bv[4]",
			"(x:bv[4] & a:bv[4]) + b:bv[4] = c:bv[4]",
			"(!(x:bv[4] & a:bv[4] = b:bv[4]) || !(x:bv[4] = c:bv[4]))",
			"all w (!(w:bv[4] = { 0 }:bv[4]) "
				"|| x:bv[4] + w:bv[4] = d:bv[4])",
			"x:bv[4] + a:bv[4] < x:bv[4] * { 3 }:bv[4] + b:bv[4]" })
		{
			const std::string src = beside_pivot(blocker);
			CAPTURE(src);
			fixture f = make(src.c_str());
			CHECK(!safe_pass(f));
			if (const auto iso = ap::isolate_arithmetic<node_t>(
				f.conjuncts, f.P)) check_against_source(isolated(*iso), f);
		}
	}
	SUBCASE("the SAFE pass's guard refuses a wide q into a literal") {
		// `4·x ⊞ b < c` would hold 14 variables. The ALL pass takes the
		// multiple, unsafe, and Prop 3, and ends fully pure.
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + a1:bv[8] + a2:bv[8] "
			"+ a3:bv[8] + a4:bv[8] + a5:bv[8] + a6:bv[8] + a7:bv[8] "
			"+ a8:bv[8] + a9:bv[8] + a10:bv[8] + a11:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 4 }:bv[8] + b:bv[8] < c:bv[8]).");
		CHECK(!safe_pass(f));
		bool unsafe = false;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a rollback keeps the sibling's SOLVE and x as it entered") {
		// ALL rewrites the mixed atom's `4·x`, unsafe, and `x` stays in it;
		// SAFE solves `u` alone.
		fixture f = make("ex x ex u (x:bv[8] * { 2 }:bv[8] + y:bv[8] "
			"= z:bv[8] && x:bv[8] * { 4 }:bv[8] + a:bv[8] < x:bv[8] "
			"+ b:bv[8] && u:bv[8] + c:bv[8] = d:bv[8] "
			"&& u:bv[8] & x:bv[8] = g:bv[8]).");
		bool unsafe = false;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0] }));
		const auto mixed = std::ranges::find_if(f.conjuncts, order_literal);
		REQUIRE(mixed != f.conjuncts.end());
		CHECK(std::ranges::any_of(iso.conjuncts, [&mixed](tref m) {
			return same(m, *mixed); }));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S6: RENAME, an affine form") {
	SUBCASE("c odd, c ≠ 1, then FM") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] * { 3 }:bv[8] "
			"&& x:bv[8] * { 3 }:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("r ≠ 0, then FM") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] + c:bv[8] "
			"&& x:bv[8] + c:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("two affine forms fail RE_CHECK") {
		check_declined("ex x (a:bv[8] < x:bv[8] * { 3 }:bv[8] "
			"&& x:bv[8] < b:bv[8]).");
	}
	SUBCASE("then SOLVE: the renamed equation stays ring-linear") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] + c:bv[8] "
			"&& x:bv[8] * { 3 }:bv[8] + y:bv[8] = z:bv[8]).");
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S7: RENAME, a slot") {
	SUBCASE("(x & a) ⊞ y = z: x ⊞ y = z and the cube x·a′ = 0, then SOLVE") {
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8]).");
		const auto iso = isolate(f);
		CHECK(!tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("a Boolean side factoring through the slot is rewritten") {
		for (const char* src : {
			"ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
				"&& (x:bv[8] & a:bv[8]) | b:bv[8] = c:bv[8]).",
			// the Boolean side holds an X-free arithmetic leaf
			"ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
				"&& (x:bv[8] & a:bv[8]) | (b:bv[8] + c:bv[8]) "
				"= d:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
		}
	}
	SUBCASE("a Boolean side that does not factor: RENAME does nothing") {
		check_declined("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& x:bv[8] | b:bv[8] = c:bv[8]).");
	}
	SUBCASE("both sides of one equation Boolean sides of x") {
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) | b:bv[8] "
			"= (x:bv[8] & a:bv[8]) | c:bv[8]).");
		const auto both = std::ranges::find_if(f.conjuncts, [&f](tref m) {
			const ap::arith_reading<node_t> r(m, f.P);
			const auto o = r.of(f.P[0]);
			return o.size() == 1 && o[0].kind == ap::occurrence_kind
				::boolean_side && o[0].second_key != nullptr;
		});
		REQUIRE(both != f.conjuncts.end());
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a literal whose form cancels x is cancelled first") {
		// `(x & b) ⊞ y = (x & b) ⊞ w` holds an atom of another key, which
		// cancels: it becomes `y = w`.
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & b:bv[8]) + y:bv[8] "
			"= (x:bv[8] & b:bv[8]) + w:bv[8]).");
		const auto iso = isolate(f);
		CHECK(get_cnf_wff_clauses<node_t>(iso.indep).size() == 2);
		check_eliminated(iso, f);
	}
	SUBCASE("an atom of another key cancelling in p is left as it is") {
		// The one slot is `x & a`; `x & b`, and the opaque `x ≫ 1`, cancel
		// between the sides and stay on both. The renamed `x` is
		// ring-linear, and SOLVE eliminates it.
		for (const char* src : {
			"ex x ((x:bv[8] & a:bv[8]) + (x:bv[8] & b:bv[8]) + y:bv[8] "
				"= (x:bv[8] & b:bv[8]) + z:bv[8]).",
			"ex x ((x:bv[8] & a:bv[8]) + (x:bv[8] >> { 1 }:bv[8]) "
				"+ y:bv[8] = (x:bv[8] >> { 1 }:bv[8]) + z:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			REQUIRE(f.conjuncts.size() == 1);
			const ap::arith_reading<node_t> r(f.conjuncts[0], f.P);
			const auto o = r.of(f.P[0]);
			REQUIRE(o.size() == 1);
			REQUIRE(o[0].kind == ap::occurrence_kind::slot);
			const auto iso = isolate(f);
			CHECK(!tau::get(iso.indep).equals_T());
			check_eliminated(iso, f);
		}
	}
	SUBCASE("a bare x blocks it: SOLVE eliminates x directly") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) < w:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("an order atom with d ≠ 1 skips it") {
		check_declined("ex x ((x:bv[8] & a:bv[8]) < y:bv[8] "
			"&& z:bv[8] < (x:bv[8] & a:bv[8])).");
		check_declined("ex x ((x:bv[8] & a:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) < w:bv[8]).");
	}
	SUBCASE("d = 1: renamed, the cube folds to T, and FM follows") {
		fixture f = make("ex x ((x:bv[8] ^ b:bv[8]) < y:bv[8] "
			"&& z:bv[8] < (x:bv[8] ^ b:bv[8])).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a slot met in a leaf and in an order atom at once, d = 1") {
		fixture f = make("ex x ((x:bv[8] ^ b:bv[8]) + y:bv[8] = z:bv[8] "
			"&& (x:bv[8] ^ b:bv[8]) < w:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("then the mask: x stays, the part pure") {
		fixture f = make("ex x ((x:bv[8] & a:bv[8]) * { 2 }:bv[8] "
			"+ y:bv[8] = z:bv[8] "
			"&& (x:bv[8] & a:bv[8]) | b:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S8: several block variables") {
	SUBCASE("SOLVE turns another variable's product ring-linear") {
		// `x ← y·y ⊞ a` cancels `y·y`: `y = a ⊞ b`, which SOLVE takes.
		fixture f = make("ex x ex y (x:bv[8] = y:bv[8] * y:bv[8] + a:bv[8] "
			"&& y:bv[8] * y:bv[8] + y:bv[8] = x:bv[8] + b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("SOLVE leaves the next variable a boundary bound for FM") {
		// `x ← y ⊞ 1` makes `¬(x = 1)` the strict lower `¬(y = 0)`.
		fixture f = make("ex x ex y (x:bv[8] = y:bv[8] + { 1 }:bv[8] "
			"&& !(x:bv[8] = { 1 }:bv[8]) && y:bv[8] < b:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("SOLVE, then RENAME, then FM") {
		fixture f = make("ex x ex y (x:bv[8] = y:bv[8] + c:bv[8] "
			"&& a:bv[8] < x:bv[8] - c:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("one candidate skipped by RE_CHECK, the other eliminated") {
		fixture f = make("ex x ex y (x:bv[8] * x:bv[8] + x:bv[8] = a:bv[8] "
			"&& y:bv[8] + x:bv[8] = b:bv[8] "
			"&& y:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0] }));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S9: the transaction") {
	SUBCASE("an impure ALL pass rolls back to the SAFE pass") {
		// ALL solves `x` by 3⁻¹, which puts `u·u` under the Boolean side;
		// SAFE solves `v` alone and leaves `x` as it entered.
		fixture f = make("ex x ex u ex v (x:bv[8] * { 3 }:bv[8] "
			"+ u:bv[8] * u:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8] "
			"&& v:bv[8] + u:bv[8] = e:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0], f.P[1] }));
		CHECK(std::ranges::any_of(iso.conjuncts, [&f](tref m) {
			return ap::free_in<node_t>(m, f.P[0])
				&& holds(m, tau::bf_mul); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a SOLVE the SAFE guard refuses rolls back: declined") {
		// `u·u` makes the witness non-affine, and `x & c = d` mentions `x`.
		check_declined("ex x ex u (x:bv[8] + u:bv[8] * u:bv[8] = z:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
	}
	SUBCASE("a unit at Boolean positions refuses a non-ground mask") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] & x:bv[8] = { 0 }:bv[8]) "
			"|| w:bv[8] = c:bv[8] + d:bv[8])).");
	}
	SUBCASE("a unit holding x under arithmetic refuses a non-ground mask") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
	}
	SUBCASE("a unit the split takes to the finite side keeps a ground mask") {
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] = { 4 }:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] & x:bv[8] = { 0 }:bv[8]) "
			"|| w:bv[8] = c:bv[8] + d:bv[8])).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(std::ranges::any_of(iso.conjuncts,
			is_child_quantifier<node_t>));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a unit holding x under arithmetic rolls a ground mask back") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] = { 4 }:bv[8] "
			"&& (!(x:bv[8] & a:bv[8] = b:bv[8]) || !(x:bv[8] = c:bv[8])) "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
	}
}

TEST_CASE("S10: a part holding a cast is declined") {
	check_declined("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
		"&& (bv[16]) x:bv[8] < w:bv[16]).");
}

TEST_CASE("S11: the guard on SOLVE") {
	SUBCASE("SAFE keeps x under a min witness, no other unsafe move") {
		// ALL solves `x` and leaves `u` under `min`; SAFE solves `v` alone.
		// `u & b = f` holds `u` bare, so no RANGE RENAME frees it.
		fixture f = make("ex x ex u ex v (x:bv[8] + min(u:bv[8], c:bv[8]) "
			"= z:bv[8] && x:bv[8] & a:bv[8] = d:bv[8] "
			"&& v:bv[8] + u:bv[8] = e:bv[8] "
			"&& u:bv[8] & b:bv[8] = f:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0], f.P[1] }));
		CHECK(std::ranges::any_of(iso.conjuncts, [&f](tref m) {
			return ap::free_in<node_t>(m, f.P[0])
				&& holds(m, tau::bf_min); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("SAFE keeps x under a min witness, beside an unsafe move") {
		// ALL solves `v` by 3⁻¹ as well; SAFE solves `y` alone. `3 × u`
		// keeps SAFE from solving `u` by `v`'s equation.
		fixture f = make("ex x ex u ex v ex y (x:bv[8] "
			"+ min(u:bv[8], c:bv[8]) = z:bv[8] "
			"&& x:bv[8] & a:bv[8] = d:bv[8] "
			"&& v:bv[8] * { 3 }:bv[8] + u:bv[8] * { 3 }:bv[8] = e:bv[8] "
			"&& y:bv[8] + u:bv[8] = g:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[0], f.P[1], f.P[2] }));
		CHECK(std::ranges::any_of(iso.conjuncts, [&f](tref m) {
			return ap::free_in<node_t>(m, f.P[0])
				&& holds(m, tau::bf_min); }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("SAFE solves an affine witness within B") {
		// ALL solves `v` by 3⁻¹ and leaves `u` under `u·u`. `3 × u` keeps
		// SAFE from solving `u` by `v`'s equation.
		fixture f = make("ex x ex u ex v (x:bv[8] + u:bv[8] = z:bv[8] "
			"&& x:bv[8] & a:bv[8] = d:bv[8] "
			"&& v:bv[8] * { 3 }:bv[8] + u:bv[8] * { 3 }:bv[8] = g:bv[8] "
			"&& u:bv[8] * u:bv[8] = h:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1], f.P[2] }));
		CHECK(!all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("SAFE refuses an affine witness widening an atom past B") {
		// `x & u = d` would hold 13 variables.
		check_declined("ex x ex u (x:bv[8] + a1:bv[8] + a2:bv[8] "
			"+ a3:bv[8] + a4:bv[8] + a5:bv[8] + a6:bv[8] + a7:bv[8] "
			"+ a8:bv[8] + a9:bv[8] + a10:bv[8] = z:bv[8] "
			"&& x:bv[8] & u:bv[8] = d:bv[8] "
			"&& u:bv[8] * u:bv[8] = g:bv[8]).");
		fixture f = make("ex x ex u (x:bv[8] + a1:bv[8] + a2:bv[8] "
			"= z:bv[8] && x:bv[8] & u:bv[8] = d:bv[8] "
			"&& u:bv[8] * u:bv[8] = g:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("ALL keeps a min witness out of a unit") {
		check_declined("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
		fixture f = make("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& x:bv[8] & a:bv[8] = d:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a ground witness enters a unit, which ends closed in indep") {
		fixture f = make("ex x (x:bv[8] = { 5 }:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = { 3 }:bv[8])).");
		const auto iso = isolate(f);
		CHECK(holds(iso.indep, tau::wff_all));
		check_eliminated(iso, f);
	}
}

} // TEST_SUITE

// --- RANGE RENAME and SOLVE ahead of RE_CHECK ------------------------------------

namespace {

/// Does `indep` or some conjunct the isolation left hold a node of this
/// kind?
bool left_holds(const ap::isolation<node_t>& iso, size_t nt) {
	return holds(iso.indep, nt) || std::ranges::any_of(iso.conjuncts,
		[nt](tref m) { return holds(m, nt); });
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: RANGE RENAME and SOLVE ahead of "
	"RE_CHECK") {

TEST_CASE("S12: RANGE RENAME") {
	SUBCASE("every row of the table, then SOLVE") {
		// `g = b` becomes `x = b` beside the range, and SOLVE leaves the
		// range at `b`.
		struct row { const char* src; size_t op; };
		const row rows[] = {
			{ "ex x (min(x:bv[8], a:bv[8]) = b:bv[8]).", tau::bf_min },
			{ "ex x (min(a:bv[8], x:bv[8]) = b:bv[8]).", tau::bf_min },
			{ "ex x (max(x:bv[8], a:bv[8]) = b:bv[8]).", tau::bf_max },
			{ "ex x (max(a:bv[8], x:bv[8]) = b:bv[8]).", tau::bf_max },
			{ "ex x (x:bv[8] >> { 3 }:bv[8] = b:bv[8]).", tau::bf_shr },
			// `k ≥ n`: the range is `{0}`
			{ "ex x (x:bv[8] >> { 9 }:bv[8] = b:bv[8]).", tau::bf_shr },
			{ "ex x (x:bv[8] / { 3 }:bv[8] = b:bv[8]).", tau::bf_div },
			{ "ex x (x:bv[8] / { 1 }:bv[8] = b:bv[8]).", tau::bf_div },
			{ "ex x (x:bv[8] % { 5 }:bv[8] = b:bv[8]).", tau::bf_mod },
			{ "ex x (x:bv[8] % { 1 }:bv[8] = b:bv[8]).", tau::bf_mod } };
		for (const row& r : rows) {
			CAPTURE(r.src);
			fixture f = make(r.src);
			REQUIRE(std::ranges::any_of(f.conjuncts, [&r](tref m) {
				return holds(m, r.op); }));
			const auto iso = isolate(f);
			CHECK(!holds(iso.indep, r.op));
			check_eliminated(iso, f);
		}
	}
	SUBCASE("t holding another block variable") {
		fixture f = make("ex x ex y (min(x:bv[8], y:bv[8]) = b:bv[8] "
			"&& y:bv[8] + c:bv[8] = d:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("g in a backed leaf, in an order atom, and in both at once") {
		// In a leaf, `x` ends at a Boolean position beside its bound, which
		// no move takes; the part is kept, as no unsafe move fired.
		for (const char* src : {
			"ex x (min(x:bv[8], t:bv[8]) & a:bv[8] = b:bv[8]).",
			"ex x (min(x:bv[8], t:bv[8]) & a:bv[8] = b:bv[8] "
				"&& c:bv[8] < min(x:bv[8], t:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			CHECK(same_list(iso.X, f.P));
			CHECK(!left_holds(iso, tau::bf_min));
			check_against_source(isolated(iso), f);
		}
		fixture f = make("ex x (min(x:bv[8], t:bv[8]) < c:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("g in a negative tree and in a unit") {
		for (const char* src : {
			"ex x (min(x:bv[8], t:bv[8]) = b:bv[8] "
				"&& (!(min(x:bv[8], t:bv[8]) = c:bv[8]) "
				"|| !(d:bv[8] = e:bv[8]))).",
			"ex x (min(x:bv[8], t:bv[8]) = b:bv[8] "
				"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
				"|| min(x:bv[8], t:bv[8]) + w:bv[8] = c:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
				return !ap::is_literal<node_t>(m); }));
			const auto iso = isolate(f);
			CHECK(!left_holds(iso, tau::bf_min));
			check_eliminated(iso, f);
		}
	}
	SUBCASE("a binder of t away from every copy of g: renamed") {
		// The inner `ex t` holds no `x`, so it captures no copy.
		fixture f = make("ex x (min(x:bv[8], t:bv[8]) = b:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| min(x:bv[8], t:bv[8]) + w:bv[8] = c:bv[8] "
			"|| ex t (t:bv[8] + w:bv[8] = d:bv[8]))).");
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return holds(m, tau::wff_ex); }));
		const auto iso = isolate(f);
		CHECK(!left_holds(iso, tau::bf_min));
		check_eliminated(iso, f);
	}
	SUBCASE("then FM: a < min(x, t) becomes a < t") {
		fixture f = make("ex x (a:bv[8] < min(x:bv[8], t:bv[8])).");
		const auto iso = isolate(f);
		const trefs out = get_cnf_wff_clauses<node_t>(iso.indep);
		REQUIRE(out.size() == 1);
		CHECK(ap::is_order_atom<node_t>(out[0]));
		CHECK(!holds(iso.indep, tau::bf_min));
		check_eliminated(iso, f);
	}
	SUBCASE("x stuck in the SAFE pass after a rollback: the bound stays") {
		// ALL solves `y` by 3⁻¹ and leaves `x` at a Boolean position; SAFE
		// keeps `y`, renames `min(x, t)` and leaves `x` there beside its
		// bound.
		fixture f = make("ex x ex y (y:bv[8] * { 3 }:bv[8] + z:bv[8] "
			"= c:bv[8] && min(x:bv[8], t:bv[8]) & a:bv[8] = b:bv[8] "
			"&& min(x:bv[8], t:bv[8]) < y:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(!left_holds(iso, tau::bf_min));
		CHECK(std::ranges::count_if(iso.conjuncts, [&f](tref m) {
			return ap::is_order_atom<node_t>(ap::atom_of<node_t>(m))
				&& ap::free_in<node_t>(m, f.P[0]); }) == 2);
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a tower: renamed level by level, then SOLVE") {
		// The outer level is renamed through the bound `¬(a < x)` the inner
		// one left, which stays beside `¬(b < x)`.
		fixture f = make("ex x (min(min(x:bv[8], a:bv[8]), b:bv[8]) "
			"= c:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_min));
		CHECK(ap::isolate_detail::conjuncts_of<node_t>(iso.indep).size()
			== 2);
		CHECK(bv_equivalent(iso.indep, parse("!(a:bv[8] < c:bv[8]) "
			"&& !(b:bv[8] < c:bv[8]).")));
	}
	SUBCASE("declined") {
		for (const char* src : {
			// `x` also bare outside `g`, in arithmetic and at a Boolean
			// position
			"ex x (min(x:bv[8], t:bv[8]) + x:bv[8] = b:bv[8]).",
			"ex x (min(x:bv[8], t:bv[8]) = b:bv[8] "
				"&& x:bv[8] & a:bv[8] = c:bv[8]).",
			// two different range terms
			"ex x (min(x:bv[8], t:bv[8]) = b:bv[8] "
				"&& max(x:bv[8], u:bv[8]) = c:bv[8]).",
			// `x` as the divisor
			"ex x (t:bv[8] / x:bv[8] = b:bv[8]).",
			// a copy under a binder of `t`
			"ex x (min(x:bv[8], t:bv[8]) = b:bv[8] "
				"&& all t (!(t:bv[8] = { 0 }:bv[8]) "
				"|| min(x:bv[8], t:bv[8]) = c:bv[8]))." })
		{
			check_declined(src);
		}
		// `x / 0`, built with the hooks off, which would fold it.
		const tref q = [] {
			use_hooks_guard<node_t> off(false);
			return tau::build_wff_ex(var8("x"), tau::get(tau::wff,
				tau::get(tau::bf_eq, tau::build_bf_div(v8("x"), k8(0)),
					v8("b"))));
		}();
		fixture f = make(q);
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return holds(m, tau::bf_div); }));
		CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
	}
}

TEST_CASE("S13: SOLVE ahead of RE_CHECK") {
	SUBCASE("x = τ beside an unreadable occurrence: solved") {
		for (const char* src : {
			"ex x (x:bv[8] + y:bv[8] = z:bv[8] "
				"&& min(x:bv[8], a:bv[8]) = b:bv[8]).",
			"ex x (x:bv[8] + y:bv[8] = z:bv[8] "
				"&& x:bv[8] * x:bv[8] = b:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
		}
	}
	SUBCASE("the SAFE coefficient rule still holds") {
		// ALL solves `x` by 3⁻¹ and leaves `u` under `u·u`; SAFE does not
		// solve by 3⁻¹, so nothing is kept.
		fixture f = make("ex x ex u (x:bv[8] * { 3 }:bv[8] "
			"+ u:bv[8] * u:bv[8] = z:bv[8] "
			"&& min(x:bv[8], a:bv[8]) = b:bv[8]).");
		bool unsafe = false;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
	}
	SUBCASE("the width guard still refuses a min witness into a unit") {
		check_declined("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& min(x:bv[8], a:bv[8]) = b:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
	}
	SUBCASE("a refused SOLVE runs no CONVERT") {
		fixture f = make("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& !(x:bv[8] * { 3 }:bv[8] + e:bv[8] = g:bv[8]) "
			"&& min(x:bv[8], a:bv[8]) = b:bv[8] "
			"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + w:bv[8] = d:bv[8])).");
		CHECK(!all_pass(f));
	}
	SUBCASE("a v > 0 equation beside an unreadable occurrence: no move") {
		// Nothing for the multiple to rewrite, and no mask failing RE_CHECK.
		fixture f = make("ex x (x:bv[8] * { 2 }:bv[8] + y:bv[8] = z:bv[8] "
			"&& min(x:bv[8], a:bv[8]) = b:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		CHECK(!all_pass(f));
	}
	SUBCASE("two affine forms and an equation: solved, no RENAME") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] * { 3 }:bv[8] "
			"&& x:bv[8] < b:bv[8] && x:bv[8] + y:bv[8] = z:bv[8]).");
		bool unsafe = true;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		check_eliminated(isolate(f), f);
	}
	SUBCASE("PIVOT ORDER takes the candidate failing RE_CHECK last") {
		// Solving `y` first, `y ← b ⊟ x`, would leave `x` in the product;
		// `x` goes first and `y` alone stays.
		fixture f = make("ex x ex y (y:bv[8] * y:bv[8] + y:bv[8] = a:bv[8] "
			"&& x:bv[8] + y:bv[8] = b:bv[8] "
			"&& x:bv[8] & c:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("both moves end to end: x gone") {
		// RANGE RENAME takes `min(x, w)` to `x` beside `¬(w < x)`, and not
		// `min(x, 6)`, as `x = c` holds `x` bare; `x` then fails RE_CHECK, and
		// SOLVE takes `x = c`.
		fixture f = make("ex x (min(x:bv[8], w:bv[8]) = c:bv[8] "
			"&& b:bv[8] = min(min(x:bv[8], w:bv[8]), { 6 }:bv[8])).");
		const auto iso = isolate(f);
		CHECK(holds(iso.indep, tau::bf_min));
		check_eliminated(iso, f);
	}
}

} // TEST_SUITE

// --- COUNT over bound groups ------------------------------------------------------

namespace {

/// COUNT alone takes `x` out: the ALL pass fires no unsafe move and leaves
/// nothing of the clause. The fixtures bound forms `x ⊞ w`, which FM does
/// not read and RENAME, unsafe, would.
void check_counted(const char* src) {
	CAPTURE(src);
	fixture f = make(src);
	bool unsafe = true;
	CHECK(all_pass(f, &unsafe).has_value());
	CHECK(!unsafe);
	const auto iso = isolate(f);
	CHECK(tau::get(iso.indep).equals_T());
	check_eliminated(iso, f);
}

/// A knob of options.h set for the scope of one case, restored on the way
/// out.
struct knob_guard {
	size_t& knob;
	const size_t saved;
	knob_guard(size_t& k, size_t v) : knob(k), saved(k) { k = v; }
	~knob_guard() { knob = saved; }
};

/// No conjunct left is an order atom.
bool no_order_atom(const ap::isolation<node_t>& iso) {
	return std::ranges::none_of(iso.conjuncts, [](tref m) {
		return ap::is_literal<node_t>(m)
			&& ap::is_order_atom<node_t>(ap::atom_of<node_t>(m)); });
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: COUNT over bound groups") {

TEST_CASE("S14: COUNT counts bound groups beside disequations") {
	SUBCASE("k groups on k distinct forms, widths above (k − 1)·2ⁿ") {
		// Widths 12, 12, 12 over 16 values.
		check_counted("ex x (!(x:bv[4] + a:bv[4] < { 2 }:bv[4]) "
			"&& !({ 13 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& { 1 }:bv[4] < x:bv[4] + b:bv[4] "
			"&& x:bv[4] + b:bv[4] < { 14 }:bv[4] "
			"&& !(x:bv[4] + c:bv[4] < { 3 }:bv[4]) "
			"&& x:bv[4] + c:bv[4] < { 15 }:bv[4]).");
	}
	SUBCASE("disequations of three valuations beside a scaled bound") {
		// `2·x ⊞ w` has width 13 and valuation 1: μ_I = 6·2 > 2 + 1 + 4.
		check_counted("ex x (!({ 12 }:bv[4] < x:bv[4] * { 2 }:bv[4] "
			"+ w:bv[4]) "
			"&& !(x:bv[4] * { 2 }:bv[4] + a:bv[4] = { 0 }:bv[4]) "
			"&& !(x:bv[4] + b:bv[4] = c:bv[4]) "
			"&& !(x:bv[4] * { 4 }:bv[4] + d:bv[4] = e:bv[4])).");
	}
	SUBCASE("the guaranteed width, each case of its ends") {
		for (const char* src : {
			// two constants: 12 − 3 + 1
			"ex x (!(x:bv[4] + w:bv[4] < { 3 }:bv[4]) "
				"&& !({ 12 }:bv[4] < x:bv[4] + w:bv[4]) "
				"&& !(x:bv[4] = a:bv[4])).",
			// a lower term, its constant counted: 4·y ⊞ 8 ≤ 12, 14 − 12 + 1
			"ex x (!(x:bv[4] + w:bv[4] < y:bv[4] * { 4 }:bv[4] "
				"+ { 8 }:bv[4]) "
				"&& !({ 14 }:bv[4] < x:bv[4] + w:bv[4]) "
				"&& !(x:bv[4] = a:bv[4])).",
			// an upper term, its constant not counted: 4·z ⊞ 7 ≥ 3,
			// 3 − 1 + 1
			"ex x (!(x:bv[4] + w:bv[4] < { 1 }:bv[4]) "
				"&& !(z:bv[4] * { 4 }:bv[4] + { 7 }:bv[4] "
				"< x:bv[4] + w:bv[4]) "
				"&& !(x:bv[4] = a:bv[4]))." })
		{
			check_counted(src);
		}
	}
	SUBCASE("each order-atom shape, the plain ones strict on a term") {
		for (const char* src : {
			"ex x (x:bv[4] + w:bv[4] < y:bv[4] * { 4 }:bv[4] "
				"+ { 7 }:bv[4] && !(x:bv[4] = a:bv[4])).",
			"ex x (y:bv[4] * { 4 }:bv[4] < x:bv[4] + w:bv[4] "
				"&& !(x:bv[4] = a:bv[4])).",
			"ex x (!(x:bv[4] + w:bv[4] < y:bv[4] * { 4 }:bv[4]) "
				"&& !(x:bv[4] = a:bv[4])).",
			"ex x (!(y:bv[4] * { 4 }:bv[4] + { 7 }:bv[4] "
				"< x:bv[4] + w:bv[4]) && !(x:bv[4] = a:bv[4]))." })
		{
			check_counted(src);
		}
	}
	SUBCASE("a raw c < s beside CONSTANT RIGHT, a BOUNDARY disequation") {
		// `3 < s` and `¬(s < 4)` are one lower end; `¬(s = 0)` counts as a
		// disequation.
		check_counted("ex x ({ 3 }:bv[4] < x:bv[4] + w:bv[4] "
			"&& !(x:bv[4] + w:bv[4] < { 4 }:bv[4]) "
			"&& x:bv[4] + w:bv[4] < { 12 }:bv[4] "
			"&& !(x:bv[4] + w:bv[4] = { 0 }:bv[4])).");
	}
	SUBCASE("a group with two lowers, one a term") {
		check_counted("ex x (!(x:bv[4] + w:bv[4] < y:bv[4] * { 8 }:bv[4]) "
			"&& { 3 }:bv[4] < x:bv[4] + w:bv[4] "
			"&& !({ 13 }:bv[4] < x:bv[4] + w:bv[4]) "
			"&& !(x:bv[4] = a:bv[4])).");
	}
	SUBCASE("two odd parts at one valuation, three levels") {
		// `4·x ⊞ t` and `12·x ⊞ s` share the level 2.
		check_counted("ex x (!({ 13 }:bv[4] < x:bv[4] * { 4 }:bv[4] "
			"+ t:bv[4]) "
			"&& !(x:bv[4] * { 12 }:bv[4] + s:bv[4] < { 2 }:bv[4]) "
			"&& !({ 13 }:bv[4] < x:bv[4] * { 12 }:bv[4] + s:bv[4]) "
			"&& !(x:bv[4] * { 2 }:bv[4] + u:bv[4] < { 1 }:bv[4]) "
			"&& !({ 14 }:bv[4] < x:bv[4] * { 2 }:bv[4] + u:bv[4]) "
			"&& { 0 }:bv[4] < x:bv[4] + w:bv[4] "
			"&& x:bv[4] + w:bv[4] < { 15 }:bv[4] "
			"&& !(x:bv[4] * { 3 }:bv[4] + a:bv[4] = b:bv[4])).");
	}
	SUBCASE("a lone non-strict bound on a free word") {
		check_counted("ex x (!(x:bv[4] + w:bv[4] < z:bv[4])).");
	}
	SUBCASE("a width above 64") {
		check_counted("ex x (!(x:bv[72] * { 2 }:bv[72] + w:bv[72] "
			"< { 4 }:bv[72]) "
			"&& !(x:bv[72] + c:bv[72] < { 1 }:bv[72]) "
			"&& !(x:bv[72] + a:bv[72] = b:bv[72])).");
	}
}

TEST_CASE("S14: COUNT sets the literals of largest valuation aside") {
	SUBCASE("a drop in part: the set-aside disequations and x stay") {
		// `8·x` twice fills 16 values; below them the group alone counts.
		fixture f = make("ex x (!(x:bv[4] * { 8 }:bv[4] + a:bv[4] "
			"= { 0 }:bv[4]) "
			"&& !(x:bv[4] * { 8 }:bv[4] + b:bv[4] = { 0 }:bv[4]) "
			"&& !(x:bv[4] + w:bv[4] < { 2 }:bv[4]) "
			"&& !({ 13 }:bv[4] < x:bv[4] + w:bv[4])).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		CHECK(no_order_atom(iso));
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a second COUNT takes x out after a drop in part") {
		check_counted("ex x (!(x:bv[4] * { 8 }:bv[4] + a:bv[4] "
			"= { 0 }:bv[4]) "
			"&& !(x:bv[4] + w:bv[4] < { 4 }:bv[4]) "
			"&& !({ 11 }:bv[4] < x:bv[4] + w:bv[4])).");
	}
	SUBCASE("a drop in part survives the rollback to the SAFE pass") {
		// ALL solves `y` by 3⁻¹, which leaves `u·u` beside `x`; SAFE keeps
		// the drop and leaves the rest as it entered.
		fixture f = make("ex x ex y ex u (!(x:bv[4] * { 8 }:bv[4] + y:bv[4] "
			"= { 0 }:bv[4]) "
			"&& !(x:bv[4] * { 8 }:bv[4] + a:bv[4] = { 0 }:bv[4]) "
			"&& !(x:bv[4] + w:bv[4] < { 2 }:bv[4]) "
			"&& !({ 13 }:bv[4] < x:bv[4] + w:bv[4]) "
			"&& y:bv[4] * { 3 }:bv[4] + u:bv[4] * u:bv[4] = z:bv[4]).");
		bool unsafe = false;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 3);
		CHECK(no_order_atom(iso));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a drop in part of disequations alone") {
		// The odd disequation drops; CONVERT takes the two `8·x`.
		fixture f = make("ex x (!(x:bv[4] * { 8 }:bv[4] + a:bv[4] "
			"= { 0 }:bv[4]) "
			"&& !(x:bv[4] * { 8 }:bv[4] + b:bv[4] = { 0 }:bv[4]) "
			"&& !(x:bv[4] + c:bv[4] = d:bv[4])).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(iso.conjuncts.size() == 2);
		CHECK(all_pure(iso));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S14: COUNT declines") {
	// Each fixture fails RE_CHECK and holds no equation SOLVE takes, so COUNT
	// is the only move left. TEST POINTS would take these six: it is off, and
	// WINDOW FM with it.
	const knob_guard no_window_fm(ap::window_fm_atoms_max, 0);
	const knob_guard no_points(ap::test_points_max, 0);
	for (const char* src : {
		// an empty constant interval
		"ex x (!(x:bv[4] + w:bv[4] < { 9 }:bv[4]) "
			"&& !({ 5 }:bv[4] < x:bv[4] + w:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 1 }:bv[4])).",
		// a free lower and a constant upper
		"ex x (!(x:bv[4] + w:bv[4] < z:bv[4]) "
			"&& !({ 5 }:bv[4] < x:bv[4] + w:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 1 }:bv[4])).",
		// a lower term and an upper term
		"ex x (!(x:bv[4] + w:bv[4] < z:bv[4]) "
			"&& !(y:bv[4] < x:bv[4] + w:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 1 }:bv[4])).",
		// widths 12, 12, 8: not above 2·2ⁿ, and nothing to set aside
		"ex x (!(x:bv[4] + a:bv[4] < { 2 }:bv[4]) "
			"&& !({ 13 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& { 1 }:bv[4] < x:bv[4] + b:bv[4] "
			"&& x:bv[4] + b:bv[4] < { 14 }:bv[4] "
			"&& !(x:bv[4] + v:bv[4] < { 3 }:bv[4]) "
			"&& x:bv[4] + v:bv[4] < { 11 }:bv[4]).",
		// the lower term's constant counts: 4·y ⊞ 2 reaches 14
		"ex x (!(x:bv[4] + w:bv[4] < y:bv[4] * { 4 }:bv[4] "
			"+ { 2 }:bv[4]) "
			"&& !({ 14 }:bv[4] < x:bv[4] + w:bv[4]) "
			"&& !(x:bv[4] = a:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 1 }:bv[4])).",
		// a strict upper term whose least value is 0
		"ex x (x:bv[4] + w:bv[4] < y:bv[4] * { 4 }:bv[4] + { 4 }:bv[4] "
			"&& !(x:bv[4] = a:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 1 }:bv[4]))." })
	{
		check_declined(src);
	}
}

TEST_CASE("S14: COUNT and TEST POINTS decline") {
	for (const char* src : {
		// a scaled free bound: one value of 2·x ⊞ w pins none of the three
		// low bits of x
		"ex x (!(x:bv[4] * { 2 }:bv[4] + w:bv[4] < z:bv[4])).",
		// x on both sides of one order atom
		"ex x (x:bv[4] + w:bv[4] < x:bv[4] * { 3 }:bv[4] + v:bv[4]).",
		// an equation: COUNT against it cannot drop the two bounds below
		// it, and they keep `x` from the mask
		"ex x (x:bv[4] * { 2 }:bv[4] + w:bv[4] = z:bv[4] "
			"&& !(x:bv[4] + a:bv[4] < { 3 }:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 3 }:bv[4])).",
		// a slot
		"ex x ((x:bv[4] & y:bv[4]) + z:bv[4] = c:bv[4] "
			"&& !(x:bv[4] + a:bv[4] < { 3 }:bv[4])).",
		// a Boolean side
		"ex x (x:bv[4] & y:bv[4] = z:bv[4] "
			"&& !(x:bv[4] + a:bv[4] < { 3 }:bv[4]) "
			"&& !(x:bv[4] + v:bv[4] < { 3 }:bv[4]))." })
	{
		check_declined(src);
	}
}

TEST_CASE("S14: a scaled occurrence elsewhere") {
	SUBCASE("SOLVE with v = 0 beside it") {
		fixture f = make("ex x (x:bv[8] + y:bv[8] = z:bv[8] "
			"&& x:bv[8] * { 2 }:bv[8] + w:bv[8] < c:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("it fails RE_CHECK: no RENAME, no FM") {
		check_declined("ex x (x:bv[8] * { 2 }:bv[8] + w:bv[8] < z:bv[8] "
			"&& !(x:bv[8] < y:bv[8])).");
	}
}

} // TEST_SUITE

// --- TEST POINTS over arcs, and ENUMERATE ----------------------------------------

namespace {

/// `ex x (body).`
std::string ex_x(const std::string& body) { return "ex x (" + body + ")."; }

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: TEST POINTS over arcs, and ENUMERATE") {

TEST_CASE("S15: TEST POINTS over arcs, each row of the table") {
	// Each row alone, and beside `x ⊞ v < w`, an arc of another form. Alone,
	// a row with no guard is `T`, which COUNT may answer first.
	const char* const rows[] = {
		"x:bv[4] + t:bv[4] < u:bv[4]",
		"!(x:bv[4] + t:bv[4] < u:bv[4])",
		"u:bv[4] < x:bv[4] + t:bv[4]",
		"!(u:bv[4] < x:bv[4] + t:bv[4])",
		"t:bv[4] - x:bv[4] < u:bv[4]",
		"!(t:bv[4] - x:bv[4] < u:bv[4])",
		"u:bv[4] < t:bv[4] - x:bv[4]",
		"!(u:bv[4] < t:bv[4] - x:bv[4])",
		"!(x:bv[4] * { 3 }:bv[4] + t:bv[4] = u:bv[4])",
		"x:bv[4] + t:bv[4] < x:bv[4] + u:bv[4]",
		"!(x:bv[4] + t:bv[4] < x:bv[4] + u:bv[4])",
		"t:bv[4] - x:bv[4] < u:bv[4] - x:bv[4]",
		"!(t:bv[4] - x:bv[4] < u:bv[4] - x:bv[4])",
		// BOUNDARY disequations, the disequation row with a = 1
		"!(x:bv[4] = { 0 }:bv[4])",
		"!(x:bv[4] = { 15 }:bv[4])" };
	for (const char* row : rows)
		for (const char* partner : { "", " && x:bv[4] + v:bv[4] < w:bv[4]" })
	{
		// A disequation on `x` itself alone makes no candidate.
		if (*partner == '\0' && std::string(row).starts_with("!(x:bv[4] ="))
			continue;
		const std::string src = ex_x(std::string(row) + partner);
		CAPTURE(src);
		fixture f = make(src.c_str());
		check_safe_eliminated(f);
		check_eliminated(isolate(f), f);
		if (*partner == '\0') continue;
		// Beside the partner, no move but TEST POINTS takes `x`.
		const knob_guard off(ap::test_points_max, 0);
		const std::optional<tref> r = safe_pass(f);
		CHECK((!r || ap::free_in<node_t>(*r, f.P[0])));
	}
}

TEST_CASE("S15: TEST POINTS declines opposite signs of x on the two sides") {
	check_declined("ex x (x:bv[4] + t:bv[4] < u:bv[4] - x:bv[4]).");
}

TEST_CASE("S15: the guards decide") {
	// The answer at the value the guard excludes: `F` for the plain rows,
	// the full circle for the negated row on both sides.
	struct row { const char* src; const char* at; bool value; };
	const row rows[] = {
		{ "x:bv[4] + t:bv[4] < u:bv[4] && x:bv[4] + v:bv[4] < w:bv[4]",
			"u:bv[4] = { 0 }:bv[4].", false },
		{ "u:bv[4] < x:bv[4] + t:bv[4] && x:bv[4] + v:bv[4] < w:bv[4]",
			"u:bv[4] = { 15 }:bv[4].", false },
		{ "x:bv[4] + t:bv[4] < x:bv[4] + u:bv[4]",
			"u:bv[4] = t:bv[4].", false },
		{ "t:bv[4] - x:bv[4] < u:bv[4] - x:bv[4]",
			"u:bv[4] = t:bv[4].", false },
		{ "!(x:bv[4] + t:bv[4] < x:bv[4] + u:bv[4])",
			"u:bv[4] = t:bv[4].", true },
		{ "!(t:bv[4] - x:bv[4] < u:bv[4] - x:bv[4])",
			"u:bv[4] = t:bv[4].", true } };
	for (const row& r : rows) {
		const std::string src = ex_x(r.src);
		CAPTURE(src);
		fixture f = make(src.c_str());
		const tref got = check_safe_eliminated(f);
		const tref at = parse(r.at);
		CHECK(bv_equivalent(tau::build_wff_and(got, at),
			r.value ? at : tau::_F()));
	}
}

TEST_CASE("S15: TEST POINTS over two and three arcs") {
	for (const char* src : {
		// k = 2, every start and length free
		"ex x (x:bv[4] + a:bv[4] < b:bv[4] "
			"&& c:bv[4] < x:bv[4] + d:bv[4]).",
		// k = 3, a disequation among them
		"ex x (x:bv[4] + a:bv[4] < b:bv[4] "
			"&& c:bv[4] < x:bv[4] + d:bv[4] "
			"&& !(x:bv[4] * { 5 }:bv[4] + e:bv[4] = { 0 }:bv[4])).",
		// k = 2, one arc the full circle at u = t
		"ex x (!(x:bv[4] + t:bv[4] < x:bv[4] + u:bv[4]) "
			"&& x:bv[4] + a:bv[4] < b:bv[4])." })
	{
		CAPTURE(src);
		fixture f = make(src);
		const auto iso = isolate(f);
		CHECK(holds(iso.indep, tau::wff_or));
		check_eliminated(iso, f);
	}
}

TEST_CASE("S15: the ends of one form are FM's, ahead of the pair merge") {
	SUBCASE("a lower and an upper end on one form") {
		for (const char* src : {
			"ex x (a:bv[4] < x:bv[4] + t:bv[4] "
				"&& x:bv[4] + t:bv[4] < b:bv[4]).",
			"ex x (!(x:bv[4] + t:bv[4] < a:bv[4]) "
				"&& !(b:bv[4] < x:bv[4] + t:bv[4])).",
			"ex x (a:bv[4] < t:bv[4] - x:bv[4] "
				"&& !(b:bv[4] < t:bv[4] - x:bv[4])).",
			"ex x (!(t:bv[4] - x:bv[4] < a:bv[4]) "
				"&& t:bv[4] - x:bv[4] < b:bv[4])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			CHECK(!holds(check_safe_eliminated(f), tau::wff_or));
		}
	}
	SUBCASE("lo* above hi*: F") {
		fixture f = make("ex x (!(x:bv[4] + t:bv[4] < { 9 }:bv[4]) "
			"&& !({ 5 }:bv[4] < x:bv[4] + t:bv[4])).");
		CHECK(tau::get(check_safe_eliminated(f)).equals_F());
	}
	SUBCASE("two lowers and an upper: one conjunction") {
		fixture f = make("ex x (a:bv[4] < x:bv[4] + t:bv[4] "
			"&& c:bv[4] < x:bv[4] + t:bv[4] "
			"&& x:bv[4] + t:bv[4] < b:bv[4]).");
		CHECK(!holds(check_safe_eliminated(f), tau::wff_or));
	}
}

TEST_CASE("S15: the pair merge beside a second form: the first pair merges, "
	"the other lower stays an arc")
{
	fixture f = make("ex x (a:bv[4] < x:bv[4] + t:bv[4] "
		"&& c:bv[4] < x:bv[4] + t:bv[4] "
		"&& x:bv[4] + t:bv[4] < b:bv[4] && x:bv[4] + u:bv[4] < d:bv[4]).");
	const tref got = check_safe_eliminated(f);
	CHECK(holds(got, tau::wff_or));
	const fixture fa = make("ex x (a:bv[4] < x:bv[4] + t:bv[4]).");
	const fixture fc = make("ex x (c:bv[4] < x:bv[4] + t:bv[4]).");
	for (const fixture* one : { &fa, &fc })
		REQUIRE(std::ranges::any_of(f.conjuncts, [one](tref m) {
			return same(m, one->conjuncts[0]); }));
	const bool a_first = subtree_less<node_t>{}(fa.conjuncts[0],
		fc.conjuncts[0]);
	// The first lower literal in content order merges: `¬(hi* < lo*)`.
	const tref merged = parse(a_first
		? "!(b:bv[4] - { 1 }:bv[4] < a:bv[4] + { 1 }:bv[4])."
		: "!(b:bv[4] - { 1 }:bv[4] < c:bv[4] + { 1 }:bv[4]).");
	const tref single = parse(a_first
		? "!(b:bv[4] - { 1 }:bv[4] < c:bv[4] + { 1 }:bv[4])."
		: "!(b:bv[4] - { 1 }:bv[4] < a:bv[4] + { 1 }:bv[4]).");
	const trefs cs = ap::isolate_detail::conjuncts_of<node_t>(got);
	CHECK(std::ranges::count_if(cs, [merged](tref m) {
		return bv_equivalent(m, merged); }) == 1);
	CHECK(std::ranges::none_of(cs, [single](tref m) {
		return bv_equivalent(m, single); }));
}

TEST_CASE("S15: a literal whose form cancels x takes x ← 0") {
	fixture f = make("ex x (x:bv[8] + y:bv[8] = x:bv[8] "
		"&& x:bv[8] + a:bv[8] < b:bv[8] && c:bv[8] < x:bv[8] + d:bv[8]).");
	REQUIRE(std::ranges::any_of(f.conjuncts, [&f](tref m) {
		const ap::arith_reading<node_t> r(m, f.P);
		return r.is_equation() && r.of(f.P[0]).empty()
			&& !r.vars().empty();
	}));
	check_eliminated(isolate(f), f);
}

TEST_CASE("S15: x bound on one form beside a sibling under a product leaves "
	"without TEST POINTS")
{
	// With WINDOW FM off the SAFE pass takes the block; with TEST POINTS off
	// as well it still takes `x`, its bounds on the one form `x ⊞ y`.
	const knob_guard no_window_fm(ap::window_fm_atoms_max, 0);
	fixture f = make("ex x ex y (!(x:bv[8] + y:bv[8] < a:bv[8]) "
		"&& x:bv[8] + y:bv[8] < b:bv[8] && y:bv[8] * y:bv[8] = c:bv[8] "
		"&& y:bv[8] = d:bv[8]).");
	check_safe_eliminated(f);
	const knob_guard off(ap::test_points_max, 0);
	const std::optional<tref> r = safe_pass(f);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
}

TEST_CASE("S15: the final pass takes up x after the sibling it waited for") {
	// With WINDOW FM off the SAFE pass takes the block; with TEST POINTS off
	// as well it takes `y`, under a product, and `x`, on two forms, stays.
	const knob_guard no_window_fm(ap::window_fm_atoms_max, 0);
	fixture f = make("ex y ex x (!(x:bv[8] + y:bv[8] < a:bv[8]) "
		"&& x:bv[8] + y:bv[8] < b:bv[8] && x:bv[8] + z:bv[8] < e:bv[8] "
		"&& y:bv[8] * y:bv[8] = c:bv[8] && y:bv[8] = d:bv[8]).");
	check_safe_eliminated(f);
	const knob_guard off(ap::test_points_max, 0);
	const std::optional<tref> r = safe_pass(f);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(ap::free_in<node_t>(*r, f.P[1]));
}

TEST_CASE("S15: TEST POINTS after an unsafe move on a sibling is kept") {
	// ALL solves `v` by 3⁻¹, which leaves `x` last, on two forms.
	fixture f = make("ex x ex v (v:bv[8] * { 3 }:bv[8] + x:bv[8] = z:bv[8] "
		"&& x:bv[8] + t:bv[8] < u:bv[8] && !(x:bv[8] < { 6 }:bv[8])).");
	bool unsafe = false;
	CHECK(all_pass(f, &unsafe).has_value());
	CHECK(unsafe);
	check_eliminated(isolate(f), f);
}

TEST_CASE("S15: census shapes through the isolation") {
	// A2 S: two arcs of constant length, which WINDOW FM takes.
	for (const char* src : {
		"ex b (W:bv[8] - b:bv[8] + { 1 }:bv[8] < { 3 }:bv[8] "
			"&& !({ 6 }:bv[8] < b:bv[8])).",
		"ex b (W:bv[72] - b:bv[72] + { 1 }:bv[72] < { 3 }:bv[72] "
			"&& !({ 6 }:bv[72] < b:bv[72]))." })
	{
		CAPTURE(src);
		fixture f = make(src);
		const auto iso = isolate(f);
		CHECK(!holds(iso.indep, tau::wff_or));
		check_eliminated(iso, f);
	}
	for (const char* src : {
		// C1
		"ex x (x:bv[8]' < W:bv[8] && x:bv[8] < W:bv[8]).",
		// x on both sides of one atom
		"ex x (!(x:bv[8] + y:bv[8] < x:bv[8]) "
			"&& !({ 2 }:bv[8] < x:bv[8] + y:bv[8] - { 2 }:bv[8]))." })
	{
		CAPTURE(src);
		fixture f = make(src);
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S15: the router hands the pure tiers an X-free conjunction") {
	fixture f = make("ex b ex u (W:bv[8] - b:bv[8] + { 1 }:bv[8] "
		"< { 3 }:bv[8] && !({ 6 }:bv[8] < b:bv[8]) "
		"&& u:bv[8] & c:bv[8] = { 0 }:bv[8] "
		"&& !(u:bv[8] = { 0 }:bv[8])).");
	const size_t asked = entries<ap::table::solver_memo>();
	const size_t swept = entries<ap::table::qbf_memo>();
	const tref got = ap::eliminate_finite_clause<node_t>(f.conjuncts, f.P,
		f.c);
	CHECK(entries<ap::table::qbf_memo>() == swept);
	CHECK(entries<ap::table::solver_memo>() == asked);
	CHECK(binder_count(got) == 0);
	CHECK(!holds(got, tau::wff_or));
	check_against_source(got, f);
}

TEST_CASE("S15: two levels through the driver") {
	for (const char* src : {
		// the arcs block under ∀
		"all W ex b (W:bv[8] - b:bv[8] + { 1 }:bv[8] < c:bv[8] "
			"&& !({ 6 }:bv[8] < b:bv[8])).",
		// a ∀ arcs block under ∃
		"ex W all b (W:bv[8] - b:bv[8] + { 1 }:bv[8] < c:bv[8] "
			"|| { 6 }:bv[8] < b:bv[8])." })
	{
		CAPTURE(src);
		const tref phi = parse(src);
		const tref got = ap::anti_prenex<node_t>(phi).value();
		CHECK(binder_count(got) == 0);
		CHECK(bv_equivalent(got, phi));
		CHECK(invariant_4(got));
	}
}

TEST_CASE("S15: a settled sub-block's disjunction re-enters the push") {
	// `x` settles, in no disjunctive conjunct; `y`, its sibling in the arc
	// `x ⊞ y < a`, is read free there and meets the disjunction after.
	const tref phi = parse("ex x ex y (x:bv[8] + y:bv[8] < a:bv[8] "
		"&& !(x:bv[8] < { 6 }:bv[8]) "
		"&& (y:bv[8] = c:bv[8] || y:bv[8] < b:bv[8])).");
	const tref got = ap::anti_prenex<node_t>(phi).value();
	CHECK(binder_count(got) == 0);
	CHECK(bv_equivalent(got, phi));
	CHECK(invariant_4(got));
}

TEST_CASE("S15: the width bound") {
	// The instance of each literal at the other's start holds eleven or
	// twelve variables, past the ten its two literals allow.
	const char* src = "ex x (x:bv[8] + a1:bv[8] + a2:bv[8] + a3:bv[8] "
		"+ a4:bv[8] + a5:bv[8] < a6:bv[8] "
		"&& !(x:bv[8] + b1:bv[8] + b2:bv[8] + b3:bv[8] + b4:bv[8] "
		"+ b5:bv[8] < b6:bv[8])).";
	check_declined(src);
	const knob_guard wide(ap::pin_width_max, 12);
	fixture f = make(src);
	check_eliminated(isolate(f), f);
}

TEST_CASE("S15: TEST POINTS declines over arcs") {
	const char* const four = "ex x (x:bv[4] + a:bv[4] < b:bv[4] "
		"&& x:bv[4] + c:bv[4] < d:bv[4] && x:bv[4] + e:bv[4] < g:bv[4] "
		"&& !(x:bv[4] = h:bv[4])).";
	for (const char* src : {
		// five arcs, five starts past test_points_max
		"ex x (x:bv[4] + a:bv[4] < b:bv[4] "
			"&& x:bv[4] + c:bv[4] < d:bv[4] && x:bv[4] + e:bv[4] < g:bv[4] "
			"&& x:bv[4] + i:bv[4] < j:bv[4] && !(x:bv[4] = h:bv[4])).",
		// not the last: `y` stays under its product
		"ex x ex y (x:bv[8] + y:bv[8] < a:bv[8] "
			"&& !(x:bv[8] < { 6 }:bv[8]) "
			"&& y:bv[8] * y:bv[8] = b:bv[8]).",
		// a slot
		"ex x ((x:bv[8] & a:bv[8]) < b:bv[8] "
			"&& x:bv[8] + c:bv[8] < d:bv[8]).",
		// a scaled occurrence
		"ex x (x:bv[8] * { 2 }:bv[8] + a:bv[8] < b:bv[8] "
			"&& x:bv[8] + c:bv[8] < d:bv[8]).",
		// an odd coefficient other than ±1 in an order atom
		"ex x (x:bv[8] * { 3 }:bv[8] + a:bv[8] < b:bv[8] "
			"&& x:bv[8] + c:bv[8] < d:bv[8]).",
		// an equation: COUNT against it cannot drop the bounds, a strict
		// upper term among them, and they keep `x` from the mask
		"ex x (x:bv[8] * { 2 }:bv[8] + a:bv[8] = b:bv[8] "
			"&& x:bv[8] + c:bv[8] < d:bv[8] "
			"&& !(x:bv[8] + e:bv[8] < g:bv[8])).",
		// an even disequation
		"ex x (!(x:bv[8] * { 2 }:bv[8] + a:bv[8] = { 0 }:bv[8]) "
			"&& x:bv[8] + c:bv[8] < d:bv[8] "
			"&& !(x:bv[8] + e:bv[8] < g:bv[8]))." })
	{
		check_declined(src);
	}
	SUBCASE("four arcs, four starts at test_points_max") {
		fixture f = make(four);
		check_eliminated(isolate(f), f);
		const knob_guard three(ap::test_points_max, 3);
		check_declined(four);
	}
	SUBCASE("test_points_max = 0 switches it off, and WINDOW FM takes A2 S") {
		const char* a2s = "ex b (W:bv[8] - b:bv[8] + { 1 }:bv[8] "
			"< { 3 }:bv[8] && !({ 6 }:bv[8] < b:bv[8])).";
		const knob_guard off(ap::test_points_max, 0);
		fixture f = make(a2s);
		const auto iso = isolate(f);
		CHECK(!holds(iso.indep, tau::wff_or));
		check_eliminated(iso, f);
		const knob_guard no_window_fm(ap::window_fm_atoms_max, 0);
		check_declined(a2s);
	}
}

TEST_CASE("S15: FM keeps its case, COUNT runs first") {
	SUBCASE("bounds on x itself: FM's conjunction, no disjunction") {
		fixture f = make("ex x (a:bv[8] < x:bv[8] && x:bv[8] < b:bv[8] "
			"&& !(x:bv[8] < c:bv[8])).");
		const auto iso = isolate(f);
		CHECK(!holds(iso.indep, tau::wff_or));
		check_eliminated(iso, f);
	}
	SUBCASE("COUNT answers T where TEST POINTS would build arcs") {
		check_counted("ex x (!(x:bv[4] + a:bv[4] < { 2 }:bv[4]) "
			"&& !({ 13 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !(x:bv[4] + b:bv[4] = c:bv[4])).");
	}
}

TEST_CASE("S16: ENUMERATE reads its bound alone") {
	for (const char* src : {
		// x in a product
		"ex x (x:bv[8] < { 3 }:bv[8] "
			"&& x:bv[8] * x:bv[8] + a:bv[8] = b:bv[8]).",
		// under min, beside a bare x in arithmetic
		"ex x (x:bv[8] < { 3 }:bv[8] "
			"&& min(x:bv[8], a:bv[8]) + x:bv[8] = b:bv[8]).",
		// in a negative tree
		"ex x (x:bv[8] < { 3 }:bv[8] "
			"&& (!(x:bv[8] * x:bv[8] = a:bv[8]) "
			"|| !(x:bv[8] + b:bv[8] = c:bv[8]))).",
		// a Boolean side beside the bound
		"ex x (x:bv[8] < { 3 }:bv[8] && x:bv[8] & a:bv[8] = b:bv[8]).",
		// a width above 64
		"ex x (x:bv[72] < { 3 }:bv[72] "
			"&& x:bv[72] * x:bv[72] + a:bv[72] = b:bv[72])." })
	{
		CAPTURE(src);
		fixture f = make(src);
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S16: x in a binder unit declines") {
	check_declined("ex x (x:bv[8] < { 3 }:bv[8] "
		"&& all w (!(w:bv[8] = { 0 }:bv[8]) "
		"|| x:bv[8] * w:bv[8] = c:bv[8])).");
	SUBCASE("a unit nested in a disjunction") {
		const char* src = "ex x (x:bv[8] < { 3 }:bv[8] "
			"&& (!(x:bv[8] * x:bv[8] = a:bv[8]) "
			"|| all w (!(w:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] * w:bv[8] = c:bv[8]))).";
		fixture f = make(src);
		REQUIRE(std::ranges::any_of(f.conjuncts, [](tref m) {
			return is_child<node_t>(m, tau::wff_or)
				&& holds(m, tau::wff_all); }));
		check_declined(src);
	}
}

TEST_CASE("S16: the census shape A1 S") {
	// ANCHORED ENDS goes first: split from its merged pair, `3 × b ⊞ 5 ≤ hi`
	// starts `5` before the window `b ≤ 2`, so `b ← 0`. `b` enters as
	// `b ⊞ z`: no plain bound gives THE MONOTONE MOVE a static range.
	fixture f = make("ex b (!(hi:bv[8] < (b:bv[8] + z:bv[8]) * { 3 }:bv[8] "
		"+ { 5 }:bv[8]) && !({ 2 }:bv[8] < b:bv[8] + z:bv[8]) "
		"&& !((b:bv[8] + z:bv[8]) * { 3 }:bv[8] + { 5 }:bv[8] "
		"< { 4 }:bv[8])).");
	const knob_guard off(ap::enum_max, 0);
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	CHECK(!holds(iso.indep, tau::wff_or));
	CHECK(bv_equivalent(isolated(iso), parse("!(hi:bv[8] < { 5 }:bv[8]).")));
}

TEST_CASE("S16: a range-renamed min(x, 3), then ENUMERATE") {
	fixture f = make("ex x (min(x:bv[8], { 3 }:bv[8]) * y:bv[8] = c:bv[8]).");
	const auto iso = isolate(f);
	CHECK(!left_holds(iso, tau::bf_min));
	check_eliminated(iso, f);
}

TEST_CASE("S16: the values the constant bounds allow") {
	SUBCASE("exactly enum_max fires, one more declines") {
		for (const char* src : {
			"ex x (x:bv[8] < { 4 }:bv[8] && x:bv[8] * x:bv[8] = a:bv[8]).",
			"ex x (!({ 3 }:bv[8] < x:bv[8]) "
				"&& x:bv[8] * x:bv[8] = a:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
		}
		check_declined("ex x (x:bv[8] < { 5 }:bv[8] "
			"&& x:bv[8] * x:bv[8] = a:bv[8]).");
		check_declined("ex x (!({ 4 }:bv[8] < x:bv[8]) "
			"&& x:bv[8] * x:bv[8] = a:bv[8]).");
	}
	SUBCASE("two constant upper bounds: the least counts") {
		fixture f = make("ex x (x:bv[8] < { 9 }:bv[8] "
			"&& !({ 2 }:bv[8] < x:bv[8]) && x:bv[8] * x:bv[8] = a:bv[8]).");
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a constant lower bound trims the instances") {
		fixture f = make("ex x ({ 1 }:bv[8] < x:bv[8] "
			"&& x:bv[8] < { 4 }:bv[8] && x:bv[8] * x:bv[8] = a:bv[8]).");
		const auto iso = isolate(f);
		REQUIRE(is_child<node_t>(iso.indep, tau::wff_or));
		CHECK(ap::members<node_t>(iso.indep).size() == 2);
		check_eliminated(iso, f);
	}
	SUBCASE("a lower bound brings the count under the cap") {
		// 3, 4, 5, 6: four values, though seven lie below the upper bound.
		fixture f = make("ex x ({ 2 }:bv[8] < x:bv[8] "
			"&& x:bv[8] < { 7 }:bv[8] && x:bv[8] * x:bv[8] = a:bv[8]).");
		check_eliminated(isolate(f), f);
		// 2 to 6: five values.
		check_declined("ex x ({ 1 }:bv[8] < x:bv[8] "
			"&& x:bv[8] < { 7 }:bv[8] && x:bv[8] * x:bv[8] = a:bv[8]).");
	}
}

TEST_CASE("S16: ENUMERATE after a refused SOLVE") {
	// The SAFE pass refuses `x ← z ⊟ min(y, c)`: the witness is no affine
	// one, and two other atoms mention `x`.
	check_safe_eliminated(make("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) "
		"= z:bv[8] && x:bv[8] < { 3 }:bv[8] "
		"&& x:bv[8] * x:bv[8] = a:bv[8])."));
}

TEST_CASE("S16: instances folding to T and to F") {
	SUBCASE("x = 2 makes the result T") {
		fixture f = make("ex x (x:bv[8] < { 3 }:bv[8] "
			"&& x:bv[8] * x:bv[8] = { 4 }:bv[8]).");
		const auto iso = isolate(f);
		CHECK(tau::get(iso.indep).equals_T());
		check_eliminated(iso, f);
	}
	SUBCASE("every instance drops: F") {
		fixture f = make("ex x (x:bv[8] < { 2 }:bv[8] "
			"&& x:bv[8] * x:bv[8] = { 4 }:bv[8]).");
		const auto iso = ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
		REQUIRE(iso.has_value());
		CHECK(tau::get(iso->indep).equals_F());
	}
}

TEST_CASE("S16: ENUMERATE declines") {
	for (const char* src : {
		// not the last: `y` stays under its product
		"ex x ex y (x:bv[8] < { 3 }:bv[8] && x:bv[8] * y:bv[8] = a:bv[8] "
			"&& y:bv[8] * y:bv[8] = b:bv[8]).",
		// a free upper bound
		"ex x (x:bv[8] < b:bv[8] && x:bv[8] * x:bv[8] = a:bv[8])." })
	{
		check_declined(src);
	}
	SUBCASE("enum_max = 0 switches ENUMERATE off") {
		const knob_guard off(ap::enum_max, 0);
		check_declined("ex x (x:bv[8] < { 3 }:bv[8] "
			"&& x:bv[8] * x:bv[8] + a:bv[8] = b:bv[8]).");
	}
}

TEST_CASE("S16: ENUMERATE on a tie of cases") {
	// One case each: `a < b` at the start `0` and `⊟a < 3` at `⊟a`, against
	// three instances of `x ⊞ a < b`.
	fixture f = make("ex x (x:bv[8] + a:bv[8] < b:bv[8] "
		"&& x:bv[8] < { 3 }:bv[8]).");
	const auto both = isolate(f);
	check_eliminated(both, f);
	{
		const knob_guard off(ap::test_points_max, 0);
		CHECK(same(isolated(isolate(f)), isolated(both)));
	}
	const knob_guard off(ap::enum_max, 0);
	const auto points = isolate(f);
	check_eliminated(points, f);
	CHECK(!same(isolated(points), isolated(both)));
}

} // TEST_SUITE

// --- WINDOW FM over unit arcs ----------------------------------------------------

namespace {

/// @p body with every `x:bv[n]`, or @p name for `x`, replaced by the
/// constant @p v. No other variable of a fixture ends in that name.
std::string at_x(std::string body, size_t n, uint64_t v,
	const std::string& name = "x")
{
	const std::string w = ":bv[" + std::to_string(n) + "]";
	const std::string var = name + w;
	const std::string val = "{ " + std::to_string(v) + " }" + w;
	for (size_t p = body.find(var); p != std::string::npos;
		p = body.find(var, p + val.size())) body.replace(p, var.size(), val);
	return body;
}

/// BRUTE FORCE: `∃x body` over bv[n], or `∃name body`, as the disjunction
/// of its 2ⁿ instances, as text.
std::string brute_text(const std::string& body, size_t n,
	const std::string& name = "x")
{
	std::string d;
	for (uint64_t v = 0; v < (uint64_t{1} << n); ++v)
		d += (v ? " || (" : "(") + at_x(body, n, v, name) + ")";
	return d;
}

/// BRUTE FORCE: `∃x body` over bv[n], parsed.
tref brute_ex_x(const std::string& body, size_t n) {
	return parse((brute_text(body, n) + ".").c_str());
}

/// `ex x (body)` over bv[n] with ENUMERATE and TEST POINTS off: the
/// isolation of a fixture, if any.
std::optional<ap::isolation<node_t>> disjunctions_off(const std::string& body) {
	const knob_guard no_enum(ap::enum_max, 0),
		no_points(ap::test_points_max, 0);
	fixture f = make(ex_x(body).c_str());
	return ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
}

/// A move takes `x` out of `ex x (body)` over bv[n], the last moves off:
/// nothing is left but a conjunction, which agrees with brute force.
void check_taken(const std::string& body, size_t n) {
	CAPTURE(body);
	const auto iso = disjunctions_off(body);
	REQUIRE(iso.has_value());
	CHECK(iso->X.empty());
	CHECK(iso->conjuncts.empty());
	CHECK(!holds(iso->indep, tau::wff_or));
	CHECK(bv_equivalent(isolated(*iso), brute_ex_x(body, n)));
}

/// `ex x (body)` over bv[n] declined with the last moves off.
void check_not_taken(const std::string& body) {
	CAPTURE(body);
	CHECK(!disjunctions_off(body).has_value());
}

/// The literals of the arc table over bv[n] spelling one arc `x ⊟ s ≤ d`,
/// its start `s` the variable `var` plus `c`, or `c` alone.
struct arc_rows {
	size_t n;
	uint64_t N = uint64_t{1} << n, F = N - 1;

	std::string k(int64_t v) const {
		const uint64_t m = static_cast<uint64_t>(v) & F;
		return "{ " + std::to_string(m) + " }:bv[" + std::to_string(n) + "]";
	}
	std::string named(const char* v) const {
		return std::string(v) + ":bv[" + std::to_string(n) + "]";
	}
	/// `sx·x ⊞ sv·var ⊞ c`, each sign ±1.
	std::string term(int sx, const char* var, int sv, int64_t c) const {
		std::vector<std::string> pos, neg;
		(sx > 0 ? pos : neg).push_back(named("x"));
		if (var) (sv > 0 ? pos : neg).push_back(named(var));
		if ((static_cast<uint64_t>(c) & F) != 0) pos.push_back(k(c));
		if (pos.empty()) pos.push_back(k(0));
		std::string r = pos[0];
		for (size_t i = 1; i < pos.size(); ++i) r += " + " + pos[i];
		for (const std::string& m : neg) r += " - " + m;
		return r;
	}
	/// The row @p kind of the table, in its order: the four rows on
	/// `x ⊞ t`, the two on `t ⊟ x` without a mirror, the four with `x` on
	/// both sides.
	std::string row(size_t kind, const char* var, int64_t c, int64_t d) const
	{
		const int64_t f = static_cast<int64_t>(F);
		auto lt = [](const std::string& l, const std::string& r) {
			return l + " < " + r; };
		auto nlt = [](const std::string& l, const std::string& r) {
			return "!(" + l + " < " + r + ")"; };
		switch (kind) {
		case 0: return lt(term(1, var, -1, -c), k(d + 1));
		case 1: return nlt(term(1, var, -1, f - d - c), k(f - d));
		case 2: return lt(k(f - 1 - d), term(1, var, -1, f - d - c));
		case 3: return nlt(k(d), term(1, var, -1, -c));
		case 4: return lt(term(-1, var, 1, c + d), k(d + 1));
		case 5: return nlt(term(-1, var, 1, c - 1), k(f - d));
		case 6: return lt(term(1, var, -1, -c),
			term(1, var, -1, -c + f - d));
		case 7: return nlt(term(1, var, -1, -c - d - 1),
			term(1, var, -1, -c));
		case 8: return lt(term(-1, var, 1, c + d), term(-1, var, 1, c - 1));
		default: return nlt(term(-1, var, 1, c - 1),
			term(-1, var, 1, c + d));
		}
	}
};

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: WINDOW FM over unit arcs") {

TEST_CASE("S18: unit arcs agree with brute force at bv[3] and bv[4]") {
	// Unequal lengths in each family, the three longest at most 2ⁿ − 3, none
	// 0: CONSTANT RIGHT and BOUNDARY make a one-point arc SOLVE's equation.
	// Each family rotates through the rows, with constant starts, variable
	// starts or both.
	const std::vector<std::vector<int64_t>> families = { { 1, 2 },
		{ 3, 1 }, { 2, 1, 1 }, { 1, 3, 1 }, { 1, 1, 2, 1 },
		{ 2, 1, 1, 1, 1 } };
	const char* const vars[] = { "a", "b", "c", "e", "g" };
	// Five arcs on variable starts make ten pair atoms on ten parts.
	const knob_guard every_pair(ap::window_fm_atoms_max, 10);
	for (size_t n : { size_t{ 3 }, size_t{ 4 } }) {
		const arc_rows t{ n };
		for (const std::vector<int64_t>& ds : families)
			for (size_t shift = 0; shift < 10; ++shift)
		{
			std::string body;
			// The form of each end with a constant start, `x ⊞ t` or
			// `t ⊟ x` by its sign and `t`: a lower and an upper end on one
			// form would merge into one arc.
			std::vector<std::pair<bool, uint64_t>> forms;
			for (size_t j = 0; j < ds.size(); ++j) {
				const size_t kind = (j + shift) % 10;
				const bool named = shift % 3 == 1
					|| (shift % 3 == 2 && j % 2 == 0);
				const int64_t d = ds[j], f = static_cast<int64_t>(t.F);
				int64_t c = static_cast<int64_t>(3 * j + 1);
				auto form = [&] {
					const int64_t r = kind == 0 || kind == 3 ? -c
						: kind < 3 ? f - d - c : kind == 4 ? c + d : c - 1;
					return std::pair{ kind < 4,
						static_cast<uint64_t>(r) & t.F };
				};
				if (!named && kind < 6) {
					while (std::ranges::find(forms, form()) != forms.end())
						++c;
					forms.push_back(form());
				}
				if (j) body += " && ";
				body += t.row(kind, named ? vars[j] : nullptr, c, d);
			}
			check_taken(body, n);
		}
	}
}

TEST_CASE("S18: a merged pair with variable ends, strict at 0 and F") {
	// `y ⊞ 1 ≤ x ⊞ t ≤ y ⊞ 3`, length 2, under the live guards
	// `¬(y = 15)`, `¬(y ⊞ 4 = 0)` and `¬(y ⊞ 3 < y ⊞ 1)`.
	check_taken("y:bv[4] < x:bv[4] + t:bv[4] "
		"&& x:bv[4] + t:bv[4] < y:bv[4] + { 4 }:bv[4] "
		"&& x:bv[4] + a:bv[4] < { 3 }:bv[4]", 4);
}

TEST_CASE("S18: one arc without LAST is FM's") {
	// `y ⊞ 1 ≤ x ⊞ t ≤ y ⊞ 5`: FM over the one form `x ⊞ t`, one atom. The
	// SAFE pass needs no RENAME, and `y`, under its product, stays.
	fixture f = make("ex x ex y (!(x:bv[8] + t:bv[8] < y:bv[8] + { 1 }:bv[8]) "
		"&& !(y:bv[8] + { 5 }:bv[8] < x:bv[8] + t:bv[8]) "
		"&& y:bv[8] * y:bv[8] = c:bv[8]).");
	const knob_guard no_enum(ap::enum_max, 0);
	const std::optional<tref> r = safe_pass(f);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(ap::free_in<node_t>(*r, f.P[1]));
	CHECK(!holds(*r, tau::wff_or));
	CHECK(bv_equivalent(ap::rewrap<node_t>(*r, ap::block{ f.P[1] }),
		f.quantified));
}

TEST_CASE("S18: one arc of any length is FM's") {
	// `y < x ⊞ t < z`: an arc of length `z ⊟ y ⊟ 2`, FM over the one form
	// `x ⊞ t`. The SAFE pass needs no RENAME.
	const knob_guard no_enum(ap::enum_max, 0),
		no_points(ap::test_points_max, 0);
	SUBCASE("LAST") {
		const std::string body = "y:bv[4] < x:bv[4] + t:bv[4] "
			"&& x:bv[4] + t:bv[4] < z:bv[4]";
		fixture f = make(ex_x(body).c_str());
		const std::optional<tref> r = safe_pass(f);
		REQUIRE(r.has_value());
		CHECK(!ap::free_in<node_t>(*r, f.P[0]));
		CHECK(!holds(*r, tau::wff_or));
		CHECK(bv_equivalent(*r, brute_ex_x(body, 4)));
		// FM is no move of WINDOW FM's family.
		const knob_guard off(ap::window_fm_atoms_max, 0);
		const std::optional<tref> kept = safe_pass(f);
		REQUIRE(kept.has_value());
		CHECK(!ap::free_in<node_t>(*kept, f.P[0]));
	}
	SUBCASE("not LAST: the sibling `y` stays under its product") {
		const std::string body = "y:bv[4] < x:bv[4] + t:bv[4] "
			"&& x:bv[4] + t:bv[4] < y:bv[4] + z:bv[4] "
			"&& y:bv[4] * y:bv[4] = c:bv[4]";
		fixture f = make(("ex x ex y (" + body + ").").c_str());
		const std::optional<tref> r = safe_pass(f);
		REQUIRE(r.has_value());
		CHECK(!ap::free_in<node_t>(*r, f.P[0]));
		CHECK(ap::free_in<node_t>(*r, f.P[1]));
		CHECK(!holds(*r, tau::wff_or));
		CHECK(bv_equivalent(ap::rewrap<node_t>(*r, ap::block{ f.P[1] }),
			parse(("ex y (" + brute_text(body, 4) + ").").c_str())));
	}
}

TEST_CASE("S18: the points of the longest arcs") {
	SUBCASE("at most 2ⁿ") {
		// lengths 2, 2, 1: 8 points
		check_taken("x:bv[3] + a:bv[3] < { 3 }:bv[3] "
			"&& x:bv[3] + b:bv[3] < { 3 }:bv[3] "
			"&& x:bv[3] + c:bv[3] < { 2 }:bv[3]", 3);
		// k = 2, lengths 3, 3: 8 points
		check_taken("x:bv[3] + a:bv[3] < { 4 }:bv[3] "
			"&& x:bv[3] + b:bv[3] < { 4 }:bv[3]", 3);
	}
	SUBCASE("2ⁿ + 1 and 2ⁿ + 2: inside the window's condition") {
		// lengths 2, 2, 2 and 3, 2, 2: the window `c = 2` and the two
		// others sum to at most 2ⁿ − 1
		check_taken("x:bv[3] + a:bv[3] < { 3 }:bv[3] "
			"&& x:bv[3] + b:bv[3] < { 3 }:bv[3] "
			"&& x:bv[3] + c:bv[3] < { 3 }:bv[3]", 3);
		check_taken("x:bv[3] + a:bv[3] < { 4 }:bv[3] "
			"&& x:bv[3] + b:bv[3] < { 3 }:bv[3] "
			"&& x:bv[3] + c:bv[3] < { 3 }:bv[3]", 3);
		// k = 2, lengths 3 and 4, `c + d = 2ⁿ − 1`: `x` on both sides of
		// the first keeps COUNT, which the pigeonhole would answer `T`, out.
		check_taken("x:bv[3] - a:bv[3] < x:bv[3] - a:bv[3] + { 4 }:bv[3] "
			"&& x:bv[3] + b:bv[3] < { 5 }:bv[3]", 3);
	}
	SUBCASE("2ⁿ + 3, meeting pairwise with no common point: F, not "
		"WINDOW FM")
	{
		// [0, 3], [3, 6] and [6, 0]
		const std::string body = "x:bv[3] < { 4 }:bv[3] "
			"&& x:bv[3] + { 5 }:bv[3] < { 4 }:bv[3] "
			"&& x:bv[3] + { 2 }:bv[3] < { 3 }:bv[3]";
		check_not_taken(body);
		fixture f = make(ex_x(body).c_str());
		CHECK(tau::get(isolate(f).indep).equals_F());
	}
}

TEST_CASE("S18: a sibling in both starts, without LAST") {
	// `x` fails RE_CHECK, two forms, and `y` stays under its product: WINDOW
	// FM takes `x` in the loop, `y` getting the sum of its coefficients.
	fixture f = make("ex x ex y (x:bv[8] + y:bv[8] < { 3 }:bv[8] "
		"&& x:bv[8] - y:bv[8] < { 3 }:bv[8] "
		"&& y:bv[8] * y:bv[8] = c:bv[8]).");
	bool unsafe = true;
	const std::optional<tref> all = all_pass(f, &unsafe);
	REQUIRE(all.has_value());
	CHECK(!unsafe);
	const std::optional<tref> safe = safe_pass(f);
	REQUIRE(safe.has_value());
	CHECK(same(*all, *safe));
	const auto iso = isolate(f);
	CHECK(!kept_in(iso, f.P[0]));
	CHECK(kept_in(iso, f.P[1]));
	CHECK(!all_pure(iso));
	// `2·y ⊞ 2 ≤ 4`, over the block's own `y`.
	const tref y = tau::get_typed(tau::bf, f.P[1], bv8);
	const tref two_y = negated(lt(k8(4), build_bf_add<node_t>(
		build_bf_mul<node_t>(k8(2), y), k8(2))));
	CHECK(std::ranges::any_of(iso.conjuncts, [two_y](tref m) {
		return bv_equivalent(m, two_y); }));
	check_against_source(isolated(iso), f);
}

TEST_CASE("S18: the sibling taken next") {
	// `y` is LAST once WINDOW FM took `x`, and ENUMERATE takes it.
	fixture f = make("ex x ex y (x:bv[8] + y:bv[8] < { 3 }:bv[8] "
		"&& x:bv[8] - y:bv[8] < { 3 }:bv[8] "
		"&& y:bv[8] * y:bv[8] = c:bv[8] && y:bv[8] < { 3 }:bv[8]).");
	check_eliminated(isolate(f), f);
}

TEST_CASE("S18: the merge of the pair atoms") {
	// The negated row sorts apart from the other two, so the pairs of its
	// arc share one part. Arcs 2 and 3 are the start `b` shifted.
	SUBCASE("one arc of the part") {
		// `P ∈ [−2, 2]` and `P ∈ [−3, 0]`: one atom under the cap of one
		const knob_guard one_atom(ap::window_fm_atoms_max, 1);
		check_taken("!(x:bv[4] + { 13 }:bv[4] - a:bv[4] < { 13 }:bv[4]) "
			"&& x:bv[4] - b:bv[4] < { 3 }:bv[4] "
			"&& x:bv[4] - b:bv[4] - { 2 }:bv[4] < { 2 }:bv[4]", 4);
	}
	SUBCASE("more than 2ⁿ + 1 points: both stay") {
		const std::string body = "!(x:bv[3] + { 4 }:bv[3] - a:bv[3] "
			"< { 4 }:bv[3]) && x:bv[3] - b:bv[3] < { 2 }:bv[3] "
			"&& x:bv[3] - b:bv[3] - { 1 }:bv[3] < { 2 }:bv[3]";
		{
			const knob_guard one_atom(ap::window_fm_atoms_max, 1);
			check_not_taken(body);
		}
		const knob_guard two_atoms(ap::window_fm_atoms_max, 2);
		check_taken(body, 3);
	}
	SUBCASE("an empty merge: F") {
		const std::string body = "!(x:bv[4] + { 14 }:bv[4] - a:bv[4] "
			"< { 14 }:bv[4]) && x:bv[4] - b:bv[4] < { 2 }:bv[4] "
			"&& x:bv[4] - b:bv[4] - { 4 }:bv[4] < { 2 }:bv[4]";
		const auto iso = disjunctions_off(body);
		REQUIRE(iso.has_value());
		CHECK(tau::get(iso->indep).equals_F());
	}
}

TEST_CASE("S18: window_fm_atoms_max") {
	// Four arcs, six pair atoms on six parts.
	const std::string body = "x:bv[4] - a:bv[4] < { 2 }:bv[4] "
		"&& x:bv[4] - b:bv[4] < { 3 }:bv[4] "
		"&& x:bv[4] - c:bv[4] < { 2 }:bv[4] "
		"&& x:bv[4] - e:bv[4] < { 4 }:bv[4]";
	SUBCASE("at the cap") {
		const knob_guard cap(ap::window_fm_atoms_max, 6);
		check_taken(body, 4);
	}
	SUBCASE("one past it") {
		const knob_guard cap(ap::window_fm_atoms_max, 5);
		check_not_taken(body);
	}
	SUBCASE("0 switches WINDOW FM off") {
		const knob_guard off(ap::window_fm_atoms_max, 0);
		check_not_taken(body);
	}
}

TEST_CASE("S18: a BOUNDARY disequation beside the arcs is their disequation "
	"row") {
	// `¬(x = 0)` is the disequation row, no end merging with `x < 3`, so
	// WINDOW FM declines; COUNT declines too.
	check_not_taken("!(x:bv[8] = { 0 }:bv[8]) && x:bv[8] < { 3 }:bv[8] "
		"&& x:bv[8] + a:bv[8] < { 5 }:bv[8]");
}

TEST_CASE("S18: a disequation beside the arcs: WINDOW FM declines, TEST "
	"POINTS takes x")
{
	const std::string body = "x:bv[8] + a:bv[8] < { 3 }:bv[8] "
		"&& x:bv[8] + b:bv[8] < { 2 }:bv[8] && !(x:bv[8] = c:bv[8])";
	check_not_taken(body);
	fixture f = make(ex_x(body).c_str());
	const auto iso = isolate(f);
	CHECK(holds(iso.indep, tau::wff_or));
	check_eliminated(iso, f);
}

} // TEST_SUITE

// --- WINDOW FM -------------------------------------------------------------------

namespace {

/// The arcs `¬(d < a × x ⊞ t)` over bv[n], `a × x ⊞ t` in `[0, d]`, built
/// as trees: a case is read without a parse.
struct window_rows {
	size_t n;
	size_t type = bv_type_id<node_t>(n);
	uint64_t N = uint64_t{1} << n, F = N - 1;

	tref k(int64_t v) const {
		return pack_modular_constant<node_t>(type,
			modular_word(n, static_cast<uint64_t>(v) & F).to_bits());
	}
	tref var(const char* name) const {
		return tau::build_bf_variable(name, type);
	}
	tref x() const { return var("x"); }
	/// `¬(d < a × xt ⊞ t)`.
	tref arc(tref xt, int64_t a, tref t, int64_t d) const {
		const tref ax = (static_cast<uint64_t>(a) & F) == 1 ? xt
			: build_bf_mul<node_t>(xt, k(a));
		return tau::build_wff_neg(tau::build_bf_lt(k(d),
			build_bf_add<node_t>(ax, t)));
	}
	/// `∃x body(x)`.
	tref ex_x(const std::function<tref(tref)>& body) const {
		return tau::build_wff_ex(tau::build_variable("x", type), body(x()),
			false);
	}
	/// BRUTE FORCE: `∃x body(x)` as the disjunction of its 2ⁿ instances.
	tref brute(const std::function<tref(tref)>& body) const {
		tref d = body(k(0));
		for (uint64_t v = 1; v < N; ++v)
			d = tau::build_wff_or(d, body(k(static_cast<int64_t>(v))));
		return d;
	}
	/// `b`, the lesser of `a` and `⊟a`.
	uint64_t b_of(int64_t a) const {
		const uint64_t m = static_cast<uint64_t>(a) & F;
		return std::min(m, (N - m) & F);
	}
};

/// `∃x body` over bv[n] isolated with ENUMERATE off.
std::optional<ap::isolation<node_t>> window_isolate(tref quantified) {
	const knob_guard no_enum(ap::enum_max, 0);
	fixture f = make(quantified);
	return ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
}

/// The isolation took `x` out and left a conjunction alone.
bool conjunctive(const std::optional<ap::isolation<node_t>>& iso) {
	return iso && iso->X.empty() && iso->conjuncts.empty()
		&& !holds(iso->indep, tau::wff_or);
}

/// The conditions of WINDOW FM over the arcs `(b, d)`, the remainder
/// `d ≥ b − 1` included.
bool fits(const std::vector<std::pair<uint64_t, uint64_t>>& arcs, uint64_t N)
{
	if (std::ranges::none_of(arcs, [](const auto& a) { return a.first == 1; }))
		return false;
	const size_t w = static_cast<size_t>(std::ranges::min_element(arcs,
		[](const auto& p, const auto& q) {
			return (p.first == 1 ? p.second : UINT64_MAX)
				< (q.first == 1 ? q.second : UINT64_MAX); })
		- arcs.begin());
	const uint64_t c = arcs[w].second;
	for (size_t i = 0; i < arcs.size(); ++i) {
		if (i == w) continue;
		const auto [bi, di] = arcs[i];
		if (di + 1 < bi || bi * c + di > N - 1) return false;
		for (size_t j = 0; j < arcs.size(); ++j) {
			if (j == w || j == i || arcs[j].first != 1) continue;
			if (bi * (c + arcs[j].second) + di > N - 1) return false;
		}
		for (size_t j = i + 1; j < arcs.size(); ++j)
			if (j != w && bi != 1 && arcs[j].first != 1) return false;
	}
	return true;
}

/// The coefficients the sweeps take, odd and even, both signs.
const int64_t window_coefficients[] = { 1, -1, 2, -2, 3, -3, 5 };

/// One case of a sweep: the window `x ⊞ t_w ∈ [0, c]`, the literal
/// `a × x ⊞ t_i ∈ [0, dᵢ]` and, when `dⱼ ≥ 0`, the unit
/// `x ⊞ t_j ∈ [0, dⱼ]`; `expected` when the conditions hold.
struct window_case {
	int64_t a, c, di, dj;
	bool expected;
};

/// Every case over bv[n] the conditions take, and the first past them on
/// `dᵢ`; @p all adds every other one.
std::vector<window_case> window_cases(const window_rows& t, bool all) {
	std::vector<window_case> r;
	const int64_t N = static_cast<int64_t>(t.N);
	for (const int64_t a : window_coefficients)
		for (int64_t c = 0; c < N; ++c)
			for (int64_t di = 0; di < N; ++di)
				for (int64_t dj = -1; dj < N; ++dj)
	{
		auto arcs = [&](int64_t d) {
			std::vector<std::pair<uint64_t, uint64_t>> v = {
				{ 1, uint64_t(c) }, { t.b_of(a), uint64_t(d) } };
			if (dj >= 0) v.push_back({ 1, uint64_t(dj) });
			return v;
		};
		const bool expected = fits(arcs(di), t.N);
		if (all || expected || (di > 0 && fits(arcs(di - 1), t.N)))
			r.push_back({ a, c, di, dj, expected });
	}
	return r;
}

/// No arc of the case @p w is one point, which SOLVE's equation takes, or
/// the full circle, which vanishes.
bool inner(const window_case& w, int64_t N) {
	auto in = [N](int64_t d) { return 0 < d && d < N - 1; };
	return in(w.c) && in(w.di) && (w.dj < 0 || in(w.dj));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: WINDOW FM") {

TEST_CASE("S19: every length, closed, against the integers at bv[4] and "
	"bv[5]")
{
	// Every start a constant: the answer is `T` or `F`, read off the
	// integers. Every case at bv[4]; at bv[5] those the conditions take and
	// the first past them.
	for (size_t n : { size_t{ 4 }, size_t{ 5 } }) {
		const window_rows t{ n };
		const int64_t N = static_cast<int64_t>(t.N);
		size_t index = 0;
		for (const window_case& w : window_cases(t, n == 4)) {
			// Starts spread over the circle, the two units apart.
			++index;
			const int64_t sw = int64_t(index * 5 % t.N),
				si = int64_t(index * 11 % t.N),
				sj = (sw + 1 + int64_t(index * 3 % (t.N - 1))) % N;
			auto in = [N](int64_t y, int64_t d) {
				return ((y % N) + N) % N <= d; };
			bool truth = false;
			for (int64_t v = 0; v < N && !truth; ++v)
				truth = in(v + sw, w.c) && in(w.a * v + si, w.di)
					&& (w.dj < 0 || in(v + sj, w.dj));
			// A unit arc starting at `0` is a plain bound, which gives THE
			// MONOTONE MOVE a static range; `x ⊞ z` there keeps the answer.
			const bool shift = sw == 0 || (w.dj >= 0 && sj == 0)
				|| (w.a == 1 && si == 0);
			const tref q = t.ex_x([&](tref x) {
				const tref xt = shift ? build_bf_add<node_t>(x, t.var("z")) : x;
				const tref r = tau::build_wff_and(t.arc(xt, 1, t.k(sw), w.c),
					t.arc(xt, w.a, t.k(si), w.di));
				return w.dj < 0 ? r : tau::build_wff_and(r,
					t.arc(xt, 1, t.k(sj), w.dj));
			});
			INFO("bv[", n, "] a = ", w.a, " c = ", w.c, " dᵢ = ", w.di,
				" dⱼ = ", w.dj, " starts ", sw, " ", si, " ", sj);
			const auto iso = window_isolate(q);
			if (w.expected && inner(w, N)) CHECK(conjunctive(iso));
			if (!iso || !iso->X.empty()) continue;
			const tref r = isolated(*iso);
			if (tau::get(r).equals_T() || tau::get(r).equals_F())
				CHECK(tau::get(r).equals_T() == truth);
			else CHECK(bv_equivalent(r, truth ? tau::_T() : tau::_F()));
		}
	}
}

TEST_CASE("S19: every length, free starts, against brute force at bv[4]") {
	// `t` and `u` free words in the starts of the literal and of the unit;
	// over three arcs each coefficient takes every seventh case.
	const window_rows t{ 4 };
	const int64_t N = static_cast<int64_t>(t.N);
	size_t index = 0;
	for (const window_case& w : window_cases(t, false)) {
		const size_t k = size_t(std::ranges::find(window_coefficients, w.a)
			- std::ranges::begin(window_coefficients));
		if (w.dj >= 0 && size_t(w.c + w.di + w.dj) % 7 != k) continue;
		const int64_t sw = int64_t(++index * 7 % t.N);
		// A window starting at `0` is a plain bound, which gives THE
		// MONOTONE MOVE a static range; `x ⊞ z` there keeps the answer.
		auto body = [&](tref x) {
			const tref xt = sw == 0 ? build_bf_add<node_t>(x, t.var("z")) : x;
			const tref r = tau::build_wff_and(t.arc(xt, 1, t.k(sw), w.c),
				t.arc(xt, w.a, t.var("t"), w.di));
			return w.dj < 0 ? r : tau::build_wff_and(r,
				t.arc(xt, 1, t.var("u"), w.dj));
		};
		INFO("a = ", w.a, " c = ", w.c, " dᵢ = ", w.di, " dⱼ = ", w.dj,
			" t_w = ", sw);
		const auto iso = window_isolate(t.ex_x(body));
		if (w.expected && inner(w, N)) CHECK(conjunctive(iso));
		if (!iso || !iso->X.empty()) continue;
		CHECK(bv_equivalent(isolated(*iso), t.brute(body)));
	}
}

TEST_CASE("S19: the negative odd and the negative even coefficient") {
	// `−3` is AFFINE, `−2` SCALED; each beside the window `x ≤ 3`.
	for (const char* body : {
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& !({ 9 }:bv[5] < x:bv[5] * { 29 }:bv[5] + t:bv[5])",
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& !({ 9 }:bv[5] < x:bv[5] * { 30 }:bv[5] + t:bv[5])" })
	{
		check_taken(body, 5);
	}
}

TEST_CASE("S19: the boundary of each condition") {
	SUBCASE("bᵢ·c + dᵢ") {
		// `3·3 + 6 = 2ⁿ − 1` takes; at `3·3 + 7 = 2ⁿ` the two arcs always
		// meet, `T`.
		check_taken("!({ 3 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 6 }:bv[4] < x:bv[4] * { 3 }:bv[4] + t:bv[4])", 4);
		const std::string past = "!({ 3 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 7 }:bv[4] < x:bv[4] * { 3 }:bv[4] + t:bv[4])";
		CHECK(bv_equivalent(brute_ex_x(past, 4), tau::_T()));
		const auto iso = disjunctions_off(past);
		CHECK(conjunctive(iso));
		CHECK((iso && tau::get(isolated(*iso)).equals_T()));
	}
	SUBCASE("bᵢ·(c + dⱼ) + dᵢ") {
		// `2·(1 + 1) + 11 = 2ⁿ − 1` takes, the window's start a word so that
		// FOLD does not decide the scaled arc. At `2ⁿ` it declines: the
		// formula is `F`, where the pair atoms would say `T`.
		check_taken("!({ 1 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 11 }:bv[4] < x:bv[4] * { 2 }:bv[4] + { 12 }:bv[4]) "
			"&& !({ 1 }:bv[4] < x:bv[4] + { 15 }:bv[4])", 4);
		const std::string past = "!({ 1 }:bv[4] < x:bv[4]) "
			"&& !({ 12 }:bv[4] < x:bv[4] * { 2 }:bv[4] + { 12 }:bv[4]) "
			"&& !({ 1 }:bv[4] < x:bv[4] + { 15 }:bv[4])";
		CHECK(bv_equivalent(brute_ex_x(past, 4), tau::_F()));
		check_not_taken(past);
		check_not_taken("!({ 1 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 12 }:bv[4] < x:bv[4] * { 2 }:bv[4] + t:bv[4]) "
			"&& !({ 1 }:bv[4] < x:bv[4] + u:bv[4])");
	}
	SUBCASE("c + dᵢ + dⱼ over three unit arcs") {
		// `1 + 7 + 7 = 2ⁿ − 1` takes, `1 + 7 + 8 = 2ⁿ` declines.
		check_taken("!({ 1 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 7 }:bv[4] < x:bv[4] + b:bv[4]) "
			"&& !({ 7 }:bv[4] < x:bv[4] + e:bv[4])", 4);
		check_not_taken("!({ 1 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 7 }:bv[4] < x:bv[4] + b:bv[4]) "
			"&& !({ 8 }:bv[4] < x:bv[4] + e:bv[4])");
	}
}

TEST_CASE("S19: the window is the shortest unit arc") {
	// Units of lengths 1, 2 and 4 beside `2 × x ⊞ t ∈ [0, 4]`: with the
	// window at 1 the conditions hold, `2·(1 + 4) + 4 = 14`; with it at 2
	// they would not, `2·(2 + 4) + 4 = 16`.
	check_taken("!({ 2 }:bv[4] < x:bv[4] + a:bv[4]) "
		"&& !({ 1 }:bv[4] < x:bv[4] + b:bv[4]) "
		"&& !({ 4 }:bv[4] < x:bv[4] + e:bv[4]) "
		"&& !({ 4 }:bv[4] < x:bv[4] * { 2 }:bv[4] + t:bv[4])", 4);
}

TEST_CASE("S19: an arc as long as its coefficient less one") {
	SUBCASE("d = b − 1 takes") {
		check_taken("!({ 3 }:bv[5] < x:bv[5] + a:bv[5]) "
			"&& !({ 2 }:bv[5] < x:bv[5] * { 3 }:bv[5] + t:bv[5])", 5);
	}
	SUBCASE("d = b − 2 declines: a remainder") {
		check_not_taken("!({ 3 }:bv[5] < x:bv[5] + a:bv[5]) "
			"&& !({ 1 }:bv[5] < x:bv[5] * { 3 }:bv[5] + t:bv[5])");
	}
}

TEST_CASE("S19: two arcs that always meet, against brute force at bv[4] "
	"and bv[5]")
{
	// `a × x ⊞ t ∈ [0, dᵢ]` and the unit `x ⊞ u ∈ [0, dⱼ]`, `t` and `u`
	// free, every inner length with `dᵢ ≥ bᵢ − 1` and `bᵢ·dⱼ + dᵢ ≥ 2ⁿ − 1`.
	// Over `y = x ⊞ u` the first is `a·y ⊞ D ∈ [0, dᵢ]`, `D = t ⊟ a·u`: the
	// brute force runs every `D` and `y`, and at bv[4] the formula's own.
	for (size_t n : { size_t{ 4 }, size_t{ 5 } }) {
		const window_rows t{ n };
		const int64_t N = static_cast<int64_t>(t.N);
		for (const int64_t a : { 1, -1, 2, -2, 3, -3, 5, -5 })
			for (int64_t di = 1; di < N - 1; ++di)
				for (int64_t dj = 1; dj < N - 1; ++dj)
		{
			const int64_t b = static_cast<int64_t>(t.b_of(a));
			if (di < b - 1 || b * dj + di < N - 1) continue;
			INFO("bv[", n, "] a = ", a, " dᵢ = ", di, " dⱼ = ", dj);
			bool always = true;
			for (int64_t D = 0; D < N && always; ++D) {
				bool meet = false;
				for (int64_t y = 0; y <= dj && !meet; ++y)
					meet = (((a * y + D) % N) + N) % N <= di;
				always = meet;
			}
			CHECK(always);
			auto body = [&](tref xt) {
				return tau::build_wff_and(t.arc(xt, a, t.var("t"), di),
					t.arc(xt, 1, t.var("u"), dj));
			};
			const auto iso = window_isolate(t.ex_x(body));
			REQUIRE(conjunctive(iso));
			CHECK(tau::get(isolated(*iso)).equals_T());
			if (n == 4) CHECK(bv_equivalent(t.brute(body), tau::_T()));
		}
	}
}

TEST_CASE("S19: two arcs that always meet leave their guards") {
	// The merged unit `a ≤ x ⊞ t ≤ a ⊞ 3`, its guard `¬(a ⊞ 3 < a)`, beside
	// `3 × x ⊞ e ∈ [0, 9]`: `3·3 + 9 ≥ 2ⁿ − 1`.
	const std::string body = "!(x:bv[4] + t:bv[4] < a:bv[4]) "
		"&& !(a:bv[4] + { 3 }:bv[4] < x:bv[4] + t:bv[4]) "
		"&& !({ 9 }:bv[4] < x:bv[4] * { 3 }:bv[4] + e:bv[4])";
	check_taken(body, 4);
	const auto iso = disjunctions_off(body);
	REQUIRE(iso.has_value());
	CHECK(bv_equivalent(isolated(*iso),
		parse("!(a:bv[4] + { 3 }:bv[4] < a:bv[4]).")));
}

TEST_CASE("S19: two arcs one short of always meeting") {
	SUBCASE("bᵢ·dⱼ + dᵢ = 2ⁿ − 2: WINDOW FM's pair atom") {
		// `3·3 + 5` and `7 + 7`: the arcs miss at some starts.
		for (const char* body : {
			"!({ 3 }:bv[4] < x:bv[4] + a:bv[4]) "
				"&& !({ 5 }:bv[4] < x:bv[4] * { 3 }:bv[4] + t:bv[4])",
			"!({ 7 }:bv[4] < x:bv[4] + a:bv[4]) "
				"&& !({ 7 }:bv[4] < x:bv[4] + t:bv[4])" })
		{
			CAPTURE(body);
			check_taken(body, 4);
			CHECK(!bv_equivalent(brute_ex_x(body, 4), tau::_T()));
		}
	}
	SUBCASE("dᵢ = bᵢ − 2 declines: a remainder") {
		// `3·5 + 1 ≥ 2ⁿ − 1`, yet `3 × x ⊞ 15 ∈ [0, 1]` misses `x ∈ [0, 5]`.
		check_not_taken("!({ 5 }:bv[4] < x:bv[4] + a:bv[4]) "
			"&& !({ 1 }:bv[4] < x:bv[4] * { 3 }:bv[4] + t:bv[4])");
		CHECK(bv_equivalent(brute_ex_x("!({ 5 }:bv[4] < x:bv[4]) "
			"&& !({ 1 }:bv[4] < x:bv[4] * { 3 }:bv[4] + { 15 }:bv[4])", 4),
			tau::_F()));
	}
}

TEST_CASE("S19: the cube of two block variables") {
	// `∃u1 u2 (3·u2 ⊞ 3·u1 ⊞ w1 ⊞ w2 ⊟ 3 < 11 ∧ u1 ≤ 2 ∧ u2 ≤ 2 ∧
	// u1 ⊞ u2 ≤ P)` over bv[7] is one atom on `w1 ⊞ w2`.
	const char* const atom[] = { "w1:bv[7] + w2:bv[7] < { 14 }:bv[7]",
		"w1:bv[7] + w2:bv[7] + { 3 }:bv[7] < { 17 }:bv[7]",
		"w1:bv[7] + w2:bv[7] + { 6 }:bv[7] < { 20 }:bv[7]",
		"w1:bv[7] + w2:bv[7] + { 9 }:bv[7] < { 23 }:bv[7]" };
	const size_t conjuncts[] = { 2, 2, 2, 1 };
	for (size_t p = 1; p <= 4; ++p) {
		INFO("P = ", p);
		const std::string src = "ex u1 ex u2 (u2:bv[7] * { 3 }:bv[7] "
			"+ u1:bv[7] * { 3 }:bv[7] + w1:bv[7] + w2:bv[7] - { 3 }:bv[7] "
			"< { 11 }:bv[7] && !({ 2 }:bv[7] < u1:bv[7]) "
			"&& !({ 2 }:bv[7] < u2:bv[7]) && !({ " + std::to_string(p)
			+ " }:bv[7] < u1:bv[7] + u2:bv[7])).";
		fixture f = make(src.c_str());
		const auto iso = isolate(f);
		CHECK(iso.X.empty());
		CHECK(iso.conjuncts.empty());
		CHECK(!holds(iso.indep, tau::wff_or));
		CHECK(ap::isolate_detail::conjuncts_of<node_t>(iso.indep).size()
			== conjuncts[p - 1]);
		CHECK(bv_equivalent(iso.indep, parse((std::string(atom[p - 1])
			+ ".").c_str())));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S19: WINDOW FM declines") {
	for (const char* body : {
		// a disequation beside the window
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& !({ 9 }:bv[5] < x:bv[5] * { 2 }:bv[5] + t:bv[5]) "
			"&& !(x:bv[5] = u:bv[5])",
		// an equation beside the window
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& !({ 9 }:bv[5] < x:bv[5] * { 3 }:bv[5] + t:bv[5]) "
			"&& x:bv[5] * { 2 }:bv[5] = u:bv[5]",
		// `x` on both sides with two coefficients
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& x:bv[5] * { 2 }:bv[5] + t:bv[5] "
			"< x:bv[5] * { 6 }:bv[5] + t:bv[5] + { 9 }:bv[5]",
		// ... and with opposite signs
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& x:bv[5] * { 3 }:bv[5] + t:bv[5] "
			"< u:bv[5] - x:bv[5] * { 3 }:bv[5]",
		// two coefficients other than ±1
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& !({ 9 }:bv[5] < x:bv[5] * { 2 }:bv[5] + t:bv[5]) "
			"&& !({ 9 }:bv[5] < x:bv[5] * { 3 }:bv[5] + u:bv[5])",
		// a length that is no constant
		"!({ 3 }:bv[5] < x:bv[5]) "
			"&& !(v:bv[5] < x:bv[5] * { 2 }:bv[5] + t:bv[5])",
		// no unit arc
		"!({ 2 }:bv[5] < x:bv[5] * { 4 }:bv[5] + t:bv[5])" })
	{
		check_not_taken(body);
	}
	SUBCASE("a scaled row WINDOW FM declines: TEST POINTS leaves it") {
		// No unit arc of constant length, `x` LAST, TEST POINTS on.
		const knob_guard no_enum(ap::enum_max, 0);
		check_declined("ex x (x:bv[4] + a:bv[4] < v:bv[4] "
			"&& !({ 9 }:bv[4] < x:bv[4] * { 2 }:bv[4] + t:bv[4])).");
	}
	SUBCASE("the width guard") {
		// The pair atom would hold the twelve variables of both literals.
		const std::string body = "!({ 3 }:bv[8] < x:bv[8] + a1:bv[8] "
			"+ a2:bv[8] + a3:bv[8] + a4:bv[8] + a5:bv[8] + a6:bv[8]) "
			"&& !({ 9 }:bv[8] < x:bv[8] * { 2 }:bv[8] + b1:bv[8] "
			"+ b2:bv[8] + b3:bv[8] + b4:bv[8] + b5:bv[8] + b6:bv[8])";
		check_not_taken(body);
		const knob_guard wide(ap::pin_width_max, 12);
		const auto iso = disjunctions_off(body);
		CHECK(conjunctive(iso));
	}
}

TEST_CASE("S19: window_fm_atoms_max") {
	// Three units and `2 × x ⊞ t`, six pair atoms on six parts.
	const std::string body = "!({ 1 }:bv[5] < x:bv[5] + a:bv[5]) "
		"&& !({ 2 }:bv[5] < x:bv[5] + b:bv[5]) "
		"&& !({ 3 }:bv[5] < x:bv[5] + e:bv[5]) "
		"&& !({ 5 }:bv[5] < x:bv[5] * { 2 }:bv[5] + t:bv[5])";
	SUBCASE("at the cap") {
		const knob_guard cap(ap::window_fm_atoms_max, 6);
		check_taken(body, 5);
	}
	SUBCASE("one past it") {
		const knob_guard cap(ap::window_fm_atoms_max, 5);
		check_not_taken(body);
	}
	SUBCASE("0 switches WINDOW FM off") {
		const knob_guard off(ap::window_fm_atoms_max, 0);
		check_not_taken(body);
	}
}

TEST_CASE("S19: a sibling in a unit start, scaled, without LAST") {
	// `y` stays under its product; WINDOW FM takes `x` in the loop, `y`
	// getting the coefficient `2` of the other arc in their pair atom.
	fixture f = make("ex x ex y (!({ 3 }:bv[8] < x:bv[8]) "
		"&& !({ 4 }:bv[8] < x:bv[8] + y:bv[8]) "
		"&& !({ 9 }:bv[8] < x:bv[8] * { 2 }:bv[8] + t:bv[8]) "
		"&& y:bv[8] * y:bv[8] = c:bv[8]).");
	bool unsafe = true;
	const std::optional<tref> all = all_pass(f, &unsafe);
	REQUIRE(all.has_value());
	CHECK(!unsafe);
	const std::optional<tref> safe = safe_pass(f);
	REQUIRE(safe.has_value());
	CHECK(same(*all, *safe));
	const auto iso = isolate(f);
	CHECK(!kept_in(iso, f.P[0]));
	CHECK(kept_in(iso, f.P[1]));
	CHECK(!all_pure(iso));
	CHECK(!holds(isolated(iso), tau::wff_or));
	check_against_source(isolated(iso), f);
}

} // TEST_SUITE

// --- ANCHORED ENDS ---------------------------------------------------------------

namespace {

/// An end beside the window `x ⊞ z ∈ [0, c]`: `y = a × (x ⊞ z) ⊞ q` against
/// the free word `h`, spelled `h < y`, `¬(y < h)`, `y < h` or `¬(h < y)` by
/// `kind`.
struct anchored_end {
	int64_t a;
	size_t kind;
	int64_t q;
	const char* h;
};

/// A case of the sweeps over bv[n]: the window `¬(c < x ⊞ z)`, `z` the
/// constant `tw` or, without one, the free word `z`, and the ends beside it.
struct anchored_case {
	const window_rows& t;
	int64_t c;
	std::optional<int64_t> tw;
	std::vector<anchored_end> ends;

	/// `p ⊟ z`, the point `p` of the window.
	tref point(int64_t p) const {
		return tw ? t.k(p - *tw) : build_bf_sub<node_t>(t.k(p), t.var("z"));
	}
	tref end(tref xt, const anchored_end& e) const {
		const bool unit = (static_cast<uint64_t>(e.a) & t.F) == 1;
		const tref ax = unit ? xt : build_bf_mul<node_t>(xt, t.k(e.a));
		const tref y = tw ? build_bf_add<node_t>(ax, t.k(e.a * *tw + e.q))
			: build_bf_add<node_t>(build_bf_add<node_t>(ax, unit ? t.var("z")
				: build_bf_mul<node_t>(t.var("z"), t.k(e.a))), t.k(e.q));
		const tref h = t.var(e.h);
		switch (e.kind) {
		case 0: return tau::build_bf_lt(h, y);
		case 1: return tau::build_wff_neg(tau::build_bf_lt(y, h));
		case 2: return tau::build_bf_lt(y, h);
		default: return tau::build_wff_neg(tau::build_bf_lt(h, y));
		}
	}
	tref body(tref xt) const {
		tref r = t.arc(xt, 1, tw ? t.k(*tw) : t.var("z"), c);
		for (const anchored_end& e : ends)
			r = tau::build_wff_and(r, end(xt, e));
		return r;
	}
	/// From the integers: `true` when every end is END-ANCHORED, `false`
	/// when every end is START-ANCHORED, nothing otherwise. A lower end on
	/// `+b` and an upper end on `−b` end past the window; a static condition
	/// fails past `2ⁿ − 1`.
	std::optional<bool> anchored() const {
		std::optional<bool> dir;
		const int64_t F = static_cast<int64_t>(t.F);
		for (const anchored_end& e : ends) {
			const int64_t b = static_cast<int64_t>(t.b_of(e.a)),
				q = e.q & F;
			const bool plus = (e.a & F) == b;
			if (plus ? q + b * c > F : q < b * c) return std::nullopt;
			const bool at_end = (e.kind < 2) == plus;
			if (dir && *dir != at_end) return std::nullopt;
			dir = at_end;
		}
		return dir;
	}
};

/// `∃x` of @p w isolated with ENUMERATE off: conjunctive when the
/// integers say ANCHORED ENDS applies, and equal to brute force when `x`
/// left. Returns whether it applies.
bool check_anchored(const anchored_case& w) {
	const tref q = w.t.ex_x([&w](tref xt) { return w.body(xt); });
	const auto iso = window_isolate(q);
	const bool applies = w.anchored().has_value();
	if (applies) CHECK(conjunctive(iso));
	if (iso && iso->X.empty())
		CHECK(bv_equivalent(isolated(*iso),
			w.t.brute([&w](tref xt) { return w.body(xt); })));
	return applies;
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: ANCHORED ENDS") {

TEST_CASE("S20: one end, every offset and spelling, against brute force at "
	"bv[4]")
{
	// The window rotates through lengths and constant or free starts. On a
	// rotation of the cases taken, the mutants `φ` at the other end of the
	// window and `φ` one step inside it must differ from `∃x`.
	const window_rows t{ 4 };
	const int64_t lengths[] = { 1, 2, 4, 6, 9, 13 };
	size_t index = 0, taken = 0, mutated = 0;
	for (const int64_t a : { 1, -1, 2, 3, -3, 5 })
		for (size_t kind = 0; kind < 4; ++kind)
			for (int64_t q = 0; q < 16; ++q)
	{
		++index;
		const int64_t c = lengths[index % 6];
		// A start of `0` makes the window a plain bound, which gives THE
		// MONOTONE MOVE a static range: the free start stands in.
		const anchored_case w{ t, c, index % 3 == 0 || index * 5 % 16 == 0
			? std::nullopt : std::optional<int64_t>(int64_t(index * 5 % 16)),
			{ { a, kind, q, "h" } } };
		INFO("a = ", a, " kind = ", kind, " q = ", q, " c = ", c,
			" tw = ", w.tw.value_or(-1));
		if (!check_anchored(w)) continue;
		++taken;
		if (taken % 4) continue;
		++mutated;
		const bool at_end = *w.anchored();
		auto exact = [&w](tref xt) { return w.body(xt); };
		const tref brute = t.brute(exact);
		REQUIRE(!bv_equivalent(w.body(w.point(at_end ? 0 : c)), brute));
		REQUIRE(!bv_equivalent(w.body(w.point(at_end ? c - 1 : 1)), brute));
	}
	CHECK(taken > 100);
	CHECK(mutated > 25);
}

TEST_CASE("S20: two and three ends, a rotating sample, at bv[4] and bv[5]") {
	// Directions all lower, all upper or mixed; spellings, coefficients and
	// own or shared words rotate. Three offsets in four are drawn inside the
	// static condition, the fourth anywhere.
	const int64_t coefficients[] = { 1, -1, 1, 2, 3, -1, 5 };
	const char* const words[] = { "h1", "h2", "h3" };
	for (size_t n : { size_t{ 4 }, size_t{ 5 } }) {
		const window_rows t{ n };
		const int64_t N = static_cast<int64_t>(t.N);
		size_t taken = 0;
		for (size_t index = 0; index < 60; ++index) {
			const size_t k = 2 + index % 2, pattern = index % 3;
			const int64_t c = 1 + int64_t(index % 5);
			std::vector<anchored_end> ends;
			for (size_t j = 0; j < k; ++j) {
				const bool lower = pattern == 2 ? j % 2 == 0 : pattern == 0;
				const int64_t a = coefficients[(index + j) % 7],
					bc = int64_t(t.b_of(a)) * c;
				int64_t q = int64_t((index * 7 + j * 5) % t.N);
				if (index % 4 != 3 && bc < N)
					q = a > 0 ? q % (N - bc) : bc + q % (N - bc);
				ends.push_back({ a, (lower ? 0 : 2) + (index + j) % 2, q,
					index % 4 == 0 ? "h" : words[j] });
			}
			// As above: a start of `0` takes the free start.
			const anchored_case w{ t, c, index % 2 || index * 3 % t.N == 0
				? std::nullopt : std::optional<int64_t>(int64_t(index * 3 % t.N)),
				ends };
			INFO("bv[", n, "] index = ", index);
			if (check_anchored(w)) ++taken;
		}
		CHECK(taken > 10);
	}
}

TEST_CASE("S20: three ends past every window value enum_max allows") {
	// `hi < b ⊞ 7 ∧ hi < b ⊞ 1 ∧ hi < b ⊞ 4 ∧ b < 5`: every end ends past
	// the window, so `b ← 4`. `x ⊞ z` stands for `b`, so that no plain bound
	// gives THE MONOTONE MOVE a static range.
	const std::string body = "hi:bv[4] < x:bv[4] + z:bv[4] + { 7 }:bv[4] "
		"&& hi:bv[4] < x:bv[4] + z:bv[4] + { 1 }:bv[4] "
		"&& hi:bv[4] < x:bv[4] + z:bv[4] + { 4 }:bv[4] "
		"&& x:bv[4] + z:bv[4] < { 5 }:bv[4]";
	const auto iso = disjunctions_off(body);
	REQUIRE(conjunctive(iso));
	CHECK(bv_equivalent(isolated(*iso), brute_ex_x(body, 4)));
	const trefs got = ap::isolate_detail::conjuncts_of<node_t>(iso->indep);
	CHECK(got.size() == 3);
	for (const char* atom : { "hi:bv[4] < { 11 }:bv[4].",
		"hi:bv[4] < { 5 }:bv[4].", "hi:bv[4] < { 8 }:bv[4]." })
	{
		CAPTURE(atom);
		CHECK(std::ranges::any_of(got, [atom](tref m) {
			return bv_equivalent(m, parse(atom)); }));
	}
	SUBCASE("window_fm_atoms_max = 0 switches it off") {
		const knob_guard off(ap::window_fm_atoms_max, 0);
		check_not_taken(body);
	}
}

TEST_CASE("S20: the static condition at 2ⁿ − 1 and at 2ⁿ") {
	// The window `x ≤ 4` and `3 × x ⊞ q`: `q + 3·4 = 15` takes, `16`
	// declines, where `φ` at the window's end is no longer `∃x`. The moves
	// read `x ⊞ z`, which no plain bound gives THE MONOTONE MOVE a range for.
	for (const auto& [taken, past, plain, at] : {
		std::tuple{ "(x:bv[4] + z:bv[4]) * { 3 }:bv[4] + { 3 }:bv[4] < h:bv[4]",
			"(x:bv[4] + z:bv[4]) * { 3 }:bv[4] + { 4 }:bv[4] < h:bv[4]",
			"x:bv[4] * { 3 }:bv[4] + { 4 }:bv[4] < h:bv[4]", uint64_t{ 0 } },
		std::tuple{ "h:bv[4] < (x:bv[4] + z:bv[4]) * { 3 }:bv[4] + { 3 }:bv[4]",
			"h:bv[4] < (x:bv[4] + z:bv[4]) * { 3 }:bv[4] + { 4 }:bv[4]",
			"h:bv[4] < x:bv[4] * { 3 }:bv[4] + { 4 }:bv[4]", uint64_t{ 4 } } })
	{
		const std::string window = " && x:bv[4] + z:bv[4] < { 5 }:bv[4]";
		check_taken(taken + window, 4);
		check_not_taken(past + window);
		const std::string at_window = std::string(plain)
			+ " && x:bv[4] < { 5 }:bv[4]";
		CHECK(!bv_equivalent(parse((at_x(at_window, 4, at) + ".").c_str()),
			brute_ex_x(at_window, 4)));
	}
	SUBCASE("b·c alone past 2ⁿ − 1") {
		// `5·4 = 20`: `h < 5 × x` at `x = 4` is `h < 4`, `∃x` is `h < 15`.
		const std::string body = "h:bv[4] < x:bv[4] * { 5 }:bv[4] "
			"&& x:bv[4] < { 5 }:bv[4]";
		check_not_taken(body);
		CHECK(!bv_equivalent(parse((at_x(body, 4, 4) + ".").c_str()),
			brute_ex_x(body, 4)));
	}
}

TEST_CASE("S20: a window with a live guard") {
	// The merged window `z ≤ x ≤ z ⊞ 4`, its guard `¬(z ⊞ 4 < z)`, and an end
	// anchored to its free start.
	const std::string body = "!(x:bv[4] < z:bv[4]) "
		"&& !(z:bv[4] + { 4 }:bv[4] < x:bv[4]) "
		"&& h:bv[4] < x:bv[4] - z:bv[4] + { 7 }:bv[4]";
	check_taken(body, 4);
	CHECK(bv_equivalent(isolated(*disjunctions_off(body)),
		parse("!(z:bv[4] + { 4 }:bv[4] < z:bv[4]) "
			"&& h:bv[4] < { 11 }:bv[4].")));
}

TEST_CASE("S20: anchored both ways: the window's end") {
	// Two arcs of constant length holding the window, past WINDOW FM and
	// the two arcs that always meet: the window's guard is left.
	const std::string body = "!(x:bv[4] < z:bv[4]) "
		"&& !(z:bv[4] + { 4 }:bv[4] < x:bv[4]) "
		"&& !(x:bv[4] - z:bv[4] + { 5 }:bv[4] < { 2 }:bv[4]) "
		"&& !(x:bv[4] - z:bv[4] + { 6 }:bv[4] < { 4 }:bv[4])";
	check_taken(body, 4);
	CHECK(bv_equivalent(isolated(*disjunctions_off(body)),
		parse("!(z:bv[4] + { 4 }:bv[4] < z:bv[4]).")));
}

TEST_CASE("S20: a merged pair of non-constant length, split") {
	// `t < x ∧ x < 5` merges into one arc of length `3 ⊟ t`; split, `x < 5`
	// is the window and `t < x` ends past it. Without the move, TEST
	// POINTS. `x` enters as `x ⊞ z`: no plain bound gives THE MONOTONE MOVE
	// a range.
	const char* src = "ex x (t:bv[8] < x:bv[8] + z:bv[8] "
		"&& x:bv[8] + z:bv[8] < { 5 }:bv[8] "
		"&& u:bv[8] < x:bv[8] + z:bv[8] + { 3 }:bv[8]).";
	fixture f = make(src);
	{
		const knob_guard no_enum(ap::enum_max, 0);
		const auto iso = isolate(f);
		CHECK(!holds(iso.indep, tau::wff_or));
		check_eliminated(iso, f);
		const trefs got = ap::isolate_detail::conjuncts_of<node_t>(iso.indep);
		CHECK(got.size() == 2);
		for (const char* atom : { "t:bv[8] < { 4 }:bv[8].",
			"u:bv[8] < { 7 }:bv[8]." })
		{
			CAPTURE(atom);
			CHECK(std::ranges::any_of(got, [atom](tref m) {
				return bv_equivalent(m, parse(atom)); }));
		}
	}
	const knob_guard off(ap::window_fm_atoms_max, 0);
	CHECK(holds(isolate(f).indep, tau::wff_or));
}

TEST_CASE("S20: a short arc beside the ends") {
	SUBCASE("on a free start: declines") {
		// `x ⊞ z < 3` is the window; `x < 5` holds no constant offset to it.
		check_not_taken("x:bv[4] < { 5 }:bv[4] "
			"&& h:bv[4] < x:bv[4] + { 7 }:bv[4] "
			"&& x:bv[4] + z:bv[4] < { 3 }:bv[4]");
	}
	SUBCASE("on a constant start: itself anchored") {
		// `x ⊞ z` keeps a plain bound from giving THE MONOTONE MOVE a range.
		const std::string body = "x:bv[4] + z:bv[4] < { 5 }:bv[4] "
			"&& h:bv[4] < x:bv[4] + z:bv[4] + { 7 }:bv[4] "
			"&& !(x:bv[4] + z:bv[4] + { 1 }:bv[4] < { 4 }:bv[4])";
		check_taken(body, 4);
		CHECK(bv_equivalent(isolated(*disjunctions_off(body)),
			parse("h:bv[4] < { 11 }:bv[4].")));
	}
}

TEST_CASE("S20: ANCHORED ENDS declines") {
	for (const char* body : {
		// both directions
		"x:bv[4] < { 5 }:bv[4] && h:bv[4] < x:bv[4] + { 7 }:bv[4] "
			"&& x:bv[4] + { 1 }:bv[4] < g:bv[4]",
		// a free word in an end's offset
		"x:bv[4] < { 5 }:bv[4] "
			"&& h:bv[4] < x:bv[4] + w:bv[4] + { 7 }:bv[4]",
		// a disequation beside the ends
		"x:bv[4] < { 5 }:bv[4] && h:bv[4] < x:bv[4] + { 7 }:bv[4] "
			"&& !(x:bv[4] = g:bv[4])" })
	{
		check_not_taken(body);
	}
}

TEST_CASE("S20: a sibling in the other side of an end, without LAST") {
	// `y` stays under its product; `x` leaves at the window's end, `y ⊞ g`
	// against `11`. `x ⊞ z` keeps THE MONOTONE MOVE from a static range.
	fixture f = make("ex x ex y (y:bv[8] + g:bv[8] < x:bv[8] + z:bv[8] "
		"+ { 7 }:bv[8] && x:bv[8] + z:bv[8] < { 5 }:bv[8] "
		"&& y:bv[8] * y:bv[8] = c:bv[8]).");
	bool unsafe = true;
	const std::optional<tref> all = all_pass(f, &unsafe);
	REQUIRE(all.has_value());
	CHECK(!unsafe);
	const std::optional<tref> safe = safe_pass(f);
	REQUIRE(safe.has_value());
	CHECK(same(*all, *safe));
	const auto iso = isolate(f);
	CHECK(!kept_in(iso, f.P[0]));
	CHECK(kept_in(iso, f.P[1]));
	CHECK(!all_pure(iso));
	CHECK(!holds(isolated(iso), tau::wff_or));
	// `y ⊞ g < 11`, over the block's own `y`.
	const tref y = tau::get_typed(tau::bf, f.P[1], bv8);
	const tref reach = lt(build_bf_add<node_t>(y, v8("g")), k8(11));
	CHECK(std::ranges::any_of(iso.conjuncts, [reach](tref m) {
		return bv_equivalent(m, reach); }));
	check_against_source(isolated(iso), f);
}

TEST_CASE("S20: the sibling taken next") {
	// After `x`, `y ⊞ g < 11 ∧ y ⊞ h < 5`: two short unit arcs, WINDOW
	// FM's. `x ⊞ z` keeps THE MONOTONE MOVE from a static range.
	fixture f = make("ex x ex y (y:bv[8] + g:bv[8] < x:bv[8] + z:bv[8] "
		"+ { 7 }:bv[8] && y:bv[8] + h:bv[8] < x:bv[8] + z:bv[8] + { 1 }:bv[8] "
		"&& x:bv[8] + z:bv[8] < { 5 }:bv[8]).");
	const knob_guard no_enum(ap::enum_max, 0);
	const auto iso = isolate(f);
	CHECK(!holds(iso.indep, tau::wff_or));
	check_eliminated(iso, f);
}

TEST_CASE("S20: under ∀, through the driver") {
	// The cube `x < 5 ∧ ¬(hi < x ⊞ 7)` starts past the window: `x ← 0`.
	// `x ⊞ z` keeps THE MONOTONE MOVE from a static range.
	const tref phi = parse("all x (!(x:bv[8] + z:bv[8] < { 5 }:bv[8]) "
		"|| hi:bv[8] < x:bv[8] + z:bv[8] + { 7 }:bv[8]).");
	const knob_guard no_enum(ap::enum_max, 0);
	const tref got = ap::anti_prenex<node_t>(phi).value();
	CHECK(binder_count(got) == 0);
	CHECK(!holds(got, tau::wff_or));
	CHECK(bv_equivalent(got, phi));
	CHECK(bv_equivalent(got, parse("hi:bv[8] < { 7 }:bv[8].")));
	CHECK(invariant_4(got));
}

} // TEST_SUITE

// --- SPLIT MIN/MAX ------------------------------------------------------------------

namespace {

/// @p shape over bv[n], `$S`, `$T` and `$U` replaced by @p s, @p t and @p u,
/// `$0`, `$1` and `$F` by the constants `0`, `1` and `2ⁿ − 1`.
std::string fill(std::string shape, size_t n, const std::string& s,
	const std::string& t, const std::string& u)
{
	auto k = [n](uint64_t v) {
		return "{ " + std::to_string(v) + " }:bv[" + std::to_string(n) + "]";
	};
	const std::pair<std::string, std::string> subs[] = { { "$S", s },
		{ "$T", t }, { "$U", u }, { "$0", k(0) }, { "$1", k(1) },
		{ "$F", k((uint64_t{1} << n) - 1) } };
	for (const auto& [from, to] : subs)
		for (size_t p = shape.find(from); p != std::string::npos;
			p = shape.find(from, p + to.size()))
				shape.replace(p, from.size(), to);
	return shape;
}

/// The ALL pass takes `x` out of `ex x (body)` over bv[n] with no lattice
/// term left, in agreement with brute force; with @p safe, no unsafe move.
void check_split(const std::string& body, size_t n, bool safe) {
	CAPTURE(body);
	fixture f = make(ex_x(body).c_str());
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(!holds(*r, tau::bf_min));
	CHECK(!holds(*r, tau::bf_max));
	if (safe) CHECK(!unsafe);
	CHECK(bv_equivalent(*r, brute_ex_x(body, n)));
}

/// The conjuncts of @p r, one for one equivalent to the atoms @p want.
void check_atoms(tref r, std::initializer_list<const char*> want) {
	const trefs got = ap::isolate_detail::conjuncts_of<node_t>(r);
	CHECK(got.size() == want.size());
	for (const char* atom : want) {
		CAPTURE(atom);
		CHECK(std::ranges::any_of(got, [atom](tref m) {
			return bv_equivalent(m, parse(atom)); }));
	}
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: SPLIT MIN/MAX") {

TEST_CASE("S21: every row against brute force at bv[3] and bv[4]") {
	// RANGE RENAME stands back for the split; through `b < x` and `x < c` it
	// would leave a lattice end, which `check_split` rules out. CONVERT
	// rewrites the disequation half of an arm `x ⊞ 2`, an unsafe move.
	struct row { const char* shape; bool diseq; };
	const row order[] = {
		{ "max($S, $T) < $U", false },
		{ "$U < min($S, $T)", false },
		{ "!(min($S, $T) < $U)", false },
		{ "!($U < max($S, $T))", false },
		// the complement rows, spelled both ways
		{ "min($S, $T)' < $U", false },
		{ "$U < max($S, $T)'", false },
		{ "!(max($S, $T)' < $U)", false },
		{ "!($U < min($S, $T)')", false },
		{ "$F - min($S, $T) < $U", false },
		{ "$U < $F - max($S, $T)", false },
		{ "!($F - max($S, $T) < $U)", false },
		{ "!($U < $F - min($S, $T))", false } };
	// The equation rows through both arrivals, BOUNDARY's and the equation.
	const row boundary[] = {
		{ "max($S, $T) < $1", false }, { "max($S, $T) = $0", false },
		{ "$0 < min($S, $T)", true }, { "!(min($S, $T) = $0)", true },
		{ "!(min($S, $T) < $F)", false }, { "min($S, $T) = $F", false },
		{ "max($S, $T) < $F", true }, { "!(max($S, $T) = $F)", true } };
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const char* v) {
			return std::string(v) + ":bv[" + std::to_string(n) + "]"; };
		const std::string k5 = "{ 5 }:bv[" + std::to_string(n) + "]";
		const std::string k3 = "{ 3 }:bv[" + std::to_string(n) + "]";
		const std::string side = " && " + w("b") + " < " + w("x") + " && "
			+ w("x") + " < " + w("c");
		for (const std::string& s : { w("x"), w("x") + " + { 2 }:bv["
			+ std::to_string(n) + "]" })
		for (const std::string& t : { w("a"), k5 })
		for (bool swap : { false, true }) {
			const std::string& l = swap ? t : s;
			const std::string& r = swap ? s : t;
			const bool bare = s == w("x");
			for (const row& o : order)
				for (const std::string& u : { w("u"), k3 })
					check_split(fill(o.shape, n, l, r, u) + side, n, true);
			for (const row& o : boundary)
				check_split(fill(o.shape, n, l, r, "") + side, n,
					bare || !o.diseq);
		}
	}
}

TEST_CASE("S21: the pivot leaves after the split") {
	SUBCASE("FM") {
		const std::string body = "max(x:bv[4], a:bv[4]) < u:bv[4] "
			"&& b:bv[4] < x:bv[4]";
		fixture f = make(ex_x(body).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(bv_equivalent(isolated(iso), brute_ex_x(body, 4)));
		check_atoms(iso.indep, { "a:bv[4] < u:bv[4].", "b:bv[4] < u:bv[4].",
			"b:bv[4] + { 1 }:bv[4] < u:bv[4]." });
	}
	SUBCASE("WINDOW FM over unit arcs") {
		const std::string body = "max(x:bv[4] + a:bv[4], x:bv[4] + b:bv[4]) "
			"< { 5 }:bv[4]";
		check_taken(body, 4);
		check_atoms(disjunctions_off(body)->indep,
			{ "!({ 8 }:bv[4] < a:bv[4] - b:bv[4] + { 4 }:bv[4])." });
	}
	SUBCASE("WINDOW FM") {
		const std::string body = "max({ 2 }:bv[4] * x:bv[4] + a:bv[4], "
			"x:bv[4] + b:bv[4]) < { 3 }:bv[4]";
		check_taken(body, 4);
		check_atoms(disjunctions_off(body)->indep, {
			"!({ 6 }:bv[4] < { 2 }:bv[4] * ({ 0 }:bv[4] - b:bv[4]) "
			"- ({ 0 }:bv[4] - a:bv[4]) + { 4 }:bv[4])." });
	}
	SUBCASE("ANCHORED ENDS") {
		// `x ⊞ z` keeps THE MONOTONE MOVE from a static range.
		const std::string body = "hi:bv[4] < min(x:bv[4] + z:bv[4] "
			"+ { 7 }:bv[4], t:bv[4]) && x:bv[4] + z:bv[4] < { 5 }:bv[4]";
		check_taken(body, 4);
		const std::string body8 = "hi:bv[8] < min(x:bv[8] + z:bv[8] "
			"+ { 7 }:bv[8], t:bv[8]) && x:bv[8] + z:bv[8] < { 5 }:bv[8]";
		const auto iso = disjunctions_off(body8);
		REQUIRE(iso.has_value());
		CHECK(iso->X.empty());
		check_atoms(iso->indep, { "hi:bv[8] < { 11 }:bv[8].",
			"hi:bv[8] < t:bv[8]." });
	}
}

TEST_CASE("S21: RANGE RENAME first") {
	SUBCASE("a tower: the inner term renamed, the outer level split") {
		fixture f = make("ex x (c:bv[8] < min(min(x:bv[8], a:bv[8]), "
			"b:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_min));
		check_atoms(iso.indep, { "c:bv[8] < a:bv[8].",
			"c:bv[8] < b:bv[8]." });
	}
}

TEST_CASE("S21: a lattice term free of the pivot stays whole") {
	SUBCASE("FM: one atom per lower") {
		fixture f = make("ex x (x:bv[8] < min(a:bv[8], b:bv[8]) "
			"&& !(x:bv[8] < c:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "c:bv[8] < min(a:bv[8], b:bv[8])." });
	}
	SUBCASE("TEST POINTS over three arcs") {
		fixture f = make("ex x (x:bv[8] + a:bv[8] < { 3 }:bv[8] "
			"&& x:bv[8] + b:bv[8] < { 3 }:bv[8] "
			"&& x:bv[8] + c:bv[8] < min(d:bv[8], e:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(holds(iso.indep, tau::wff_or));
		CHECK(holds(iso.indep, tau::bf_min));
	}
	SUBCASE("FM over the one form in the SAFE pass") {
		fixture f = make("ex x (x:bv[8] + a:bv[8] < min(b:bv[8], c:bv[8])).");
		const tref r = check_safe_eliminated(f);
		check_atoms(r, { "!(min(b:bv[8], c:bv[8]) = { 0 }:bv[8])." });
	}
}

TEST_CASE("S21: the scope") {
	SUBCASE("x's bound over min(y, 5) stays whole, y renamed at its turn") {
		fixture f = make("ex x ex y (!(x:bv[8] < lo:bv[8]) "
			"&& !(min(y:bv[8], { 5 }:bv[8]) < x:bv[8]) "
			"&& min(y:bv[8], { 5 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_min));
		check_atoms(iso.indep, { "!(d:bv[8] - v:bv[8] < lo:bv[8]).",
			"!({ 5 }:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("no rename for y: split at y's turn") {
		fixture f = make("ex x ex y (!(x:bv[8] < lo:bv[8]) "
			"&& !(min(y:bv[8], { 5 }:bv[8]) < x:bv[8]) "
			"&& y:bv[8] < c:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!({ 5 }:bv[8] < lo:bv[8]).",
			"lo:bv[8] < c:bv[8]." });
	}
	SUBCASE("a sibling solved first: x renamed at its turn") {
		// As S12's backed leaf, `x` is left at a Boolean position beside
		// its bounds, the part kept as no unsafe move fired.
		fixture f = make("ex x ex y (y:bv[8] + x:bv[8] = d:bv[8] "
			"&& c:bv[8] < min(x:bv[8], t:bv[8]) "
			"&& min(x:bv[8], t:bv[8]) & a:bv[8] = b:bv[8]).");
		bool unsafe = true;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		const auto iso = isolate(f);
		CHECK(kept_in(iso, f.P[0]));
		CHECK(!kept_in(iso, f.P[1]));
		CHECK(!left_holds(iso, tau::bf_min));
		CHECK(iso.conjuncts.size() == 3);
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S21: siblings") {
	SUBCASE("no rename for either: four bounds") {
		fixture f = make("ex x ex y (max(x:bv[8], y:bv[8]) < u:bv[8] "
			"&& x:bv[8] < a:bv[8] && y:bv[8] < b:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
	}
	SUBCASE("a copy outside every row: x renamed through its bound") {
		// The inner binder goes first in content order: `x`, whose rename
		// maps `x < a` through `max(x, y)`.
		fixture f = make("ex y ex x (max(x:bv[8], y:bv[8]) < u:bv[8] "
			"&& x:bv[8] < a:bv[8] "
			"&& max(x:bv[8], y:bv[8]) + z:bv[8] = w:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
	}
	SUBCASE("both sides split: four literals") {
		// `x × x = c` keeps `x`, and `x < x ⊞ 2`, read through a spelling as
		// `x < 254`, is no bound FOLD can drop beside `x < b`.
		const knob_guard no_enum(ap::enum_max, 0),
			no_window(ap::window_fm_atoms_max, 0),
			no_points(ap::test_points_max, 0);
		fixture f = make("ex x (max(x:bv[8], a:bv[8]) "
			"< min(x:bv[8] + { 2 }:bv[8], b:bv[8]) "
			"&& x:bv[8] * x:bv[8] = c:bv[8]).");
		const std::optional<tref> r = all_pass(f);
		REQUIRE(r.has_value());
		CHECK(!holds(*r, tau::bf_min));
		CHECK(!holds(*r, tau::bf_max));
		CHECK(ap::isolate_detail::conjuncts_of<node_t>(*r).size() == 5);
		check_against_source(ap::rewrap<node_t>(*r, f.P), f);
	}
	SUBCASE("both sides split, then THE MONOTONE MOVE") {
		// The half `x < x ⊞ 1` is the bound `x < 255` read through a
		// spelling, which anchors `x ⊞ 1` above in `a < x ⊞ 1`.
		const knob_guard no_enum(ap::enum_max, 0),
			no_window(ap::window_fm_atoms_max, 0),
			no_points(ap::test_points_max, 0);
		fixture f = make("ex x (max(x:bv[8], a:bv[8]) "
			"< min(x:bv[8] + { 1 }:bv[8], b:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "a:bv[8] < b:bv[8].",
			"!(b:bv[8] = { 0 }:bv[8]).", "!(a:bv[8] = { 255 }:bv[8]).",
			"a:bv[8] < min(b:bv[8] - { 1 }:bv[8], { 254 }:bv[8]) "
				"+ { 1 }:bv[8]." });
	}
	SUBCASE("x stays: the halves stay, its x-free one in indep") {
		fixture f = make("ex x (max(x:bv[8], a:bv[8]) < u:bv[8] "
			"&& x:bv[8] * x:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(!left_holds(iso, tau::bf_max));
		check_atoms(iso.indep, { "a:bv[8] < u:bv[8]." });
		check_against_source(isolated(iso), f);
	}
	SUBCASE("the SAFE pass splits too, after a rollback") {
		fixture f = make("ex x ex y (x:bv[8] * { 3 }:bv[8] "
			"+ y:bv[8] * { 5 }:bv[8] = d:bv[8] "
			"&& max(x:bv[8], a:bv[8]) < u:bv[8] "
			"&& y:bv[8] * y:bv[8] = c:bv[8]).");
		bool unsafe = false;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		const auto iso = isolate(f);
		CHECK(!left_holds(iso, tau::bf_max));
		check_atoms(iso.indep, { "a:bv[8] < u:bv[8]." });
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S21: a literal built after a turn") {
	// y's SOLVE writes its whole-side literals whole, a safe move.
	auto safe = [](const fixture& f) {
		bool unsafe = true;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
	};
	SUBCASE("y's SOLVE builds max(x, 3) < u") {
		fixture f = make("ex x ex y (y:bv[8] = max(x:bv[8], { 3 }:bv[8]) "
			"&& x:bv[8] < a:bv[8] && max(y:bv[8], { 4 }:bv[8]) < u:bv[8]).");
		safe(f);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(bv_equivalent(iso.indep, parse("{ 0 }:bv[8] < a:bv[8] "
			"&& { 4 }:bv[8] < u:bv[8].")));
	}
	SUBCASE("before the final pass, the complement row among them") {
		// The inner binder goes first in content order: `x`, stuck.
		fixture f = make("ex y ex x (y:bv[8] = max(x:bv[8], { 3 }:bv[8]) "
			"&& x:bv[8] < a:bv[8] && y:bv[8] < u:bv[8] "
			"&& w:bv[8] < y:bv[8]').");
		safe(f);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		CHECK(bv_equivalent(iso.indep, parse("{ 0 }:bv[8] < a:bv[8] "
			"&& { 3 }:bv[8] < u:bv[8] && w:bv[8] < { 252 }:bv[8].")));
	}
}

TEST_CASE("S21: under ∀, through the driver") {
	const tref phi = parse("all x (min(x:bv[8], a:bv[8]) < u:bv[8] "
		"|| b:bv[8] < x:bv[8]).");
	const tref got = ap::anti_prenex<node_t>(phi).value();
	CHECK(binder_count(got) == 0);
	CHECK(!holds(got, tau::bf_min));
	CHECK(bv_equivalent(got, phi));
	CHECK(bv_equivalent(got, parse("a:bv[8] < u:bv[8] "
		"|| b:bv[8] < u:bv[8].")));
	CHECK(invariant_4(got));
	// The dual cube at the isolation.
	fixture f = make("ex x (!(min(x:bv[8], a:bv[8]) < u:bv[8]) "
		"&& !(b:bv[8] < x:bv[8])).");
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	check_atoms(iso.indep, { "!(a:bv[8] < u:bv[8]).",
		"!(b:bv[8] < u:bv[8])." });
}

TEST_CASE("S21: left whole") {
	SUBCASE("a chain, split into all its arms") {
		fixture f = make("ex x (max(max(x:bv[8] + { 1 }:bv[8], a:bv[8]), "
			"b:bv[8]) < u:bv[8] && c:bv[8] < x:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		const trefs got = ap::isolate_detail::conjuncts_of<node_t>(iso.indep);
		for (const char* atom : { "a:bv[8] < u:bv[8].",
			"b:bv[8] < u:bv[8]." })
		{
			CAPTURE(atom);
			CHECK(std::ranges::any_of(got, [atom](tref m) {
				return bv_equivalent(m, parse(atom)); }));
		}
	}
	// a negative tree
	check_declined("ex x ((!(max(x:bv[8] + { 1 }:bv[8], a:bv[8]) < u:bv[8]) "
		"|| !(d:bv[8] = e:bv[8])) && c:bv[8] < x:bv[8]).");
	SUBCASE("a lattice term inside a sum: four test points, at the cap") {
		const char* const src = "ex x (max(x:bv[8] + { 1 }:bv[8], a:bv[8]) "
			"+ v:bv[8] < u:bv[8] && c:bv[8] < x:bv[8]).";
		fixture f = make(src);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(holds(iso.indep, tau::bf_max));
		const knob_guard three(ap::test_points_max, 3);
		check_declined(src);
	}
	SUBCASE("the disjunctive polarity: no split, TEST POINTS") {
		const char* const src = "ex x (min(x:bv[8] + { 1 }:bv[8], a:bv[8]) "
			"< u:bv[8] && c:bv[8] < x:bv[8]).";
		fixture f = make(src);
		check_eliminated(isolate(f), f);
		const knob_guard off(ap::test_points_max, 0);
		check_declined(src);
	}
	SUBCASE("a literal free of the block") {
		// FM builds `max(a, b) < u` free of `x`; the final pass leaves it.
		fixture f = make("ex x (max(a:bv[8], b:bv[8]) < x:bv[8] "
			"&& x:bv[8] < u:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "max(a:bv[8], b:bv[8]) < u:bv[8].",
			"max(a:bv[8], b:bv[8]) + { 1 }:bv[8] < u:bv[8]." });
	}
}

} // TEST_SUITE

// --- RANGE RENAME through bounds ---------------------------------------------------

namespace {

/// The ALL pass takes `x` out of `ex x (body)` over bv[n], ENUMERATE off, by
/// safe moves alone, in agreement with brute force. `x` stands under range
/// terms in a sum and otherwise in bounds alone, so only RANGE RENAME frees
/// it.
void check_through(const std::string& body, size_t n) {
	CAPTURE(body);
	const knob_guard no_enum(ap::enum_max, 0);
	fixture f = make(ex_x(body).c_str());
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(!unsafe);
	CHECK(bv_equivalent(*r, brute_ex_x(body, n)));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: RANGE RENAME through bounds") {

TEST_CASE("S22: every range term of the class, every shape of bounds") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string x = w("x");
		const std::string terms[] = { "min(" + x + ", " + w("a") + ")",
			"min(" + w("a") + ", " + x + ")",
			"max(" + x + ", " + w("a") + ")",
			"max(" + w("a") + ", " + x + ")",
			"min(" + x + ", " + k(5) + ")", "max(" + k(5) + ", " + x + ")",
			x + " >> " + k(1), x + " / " + k(3) };
		// None, one strict or non-strict end, free or constant, and two.
		const std::string lowers[] = { "", w("lo") + " < " + x,
			"!(" + x + " < " + w("lo") + ")", k(2) + " < " + x,
			w("lo") + " < " + x + " && !(" + x + " < " + k(2) + ")" };
		const std::string uppers[] = { "", x + " < " + w("hi"),
			"!(" + w("hi") + " < " + x + ")", x + " < " + k(6),
			x + " < " + w("hi") + " && !(" + k(5) + " < " + x + ")" };
		for (const std::string& g : terms)
			for (const std::string& lo : lowers)
				for (const std::string& hi : uppers) {
					std::string body = "(" + g + ") + " + w("v") + " = "
						+ w("d");
					for (const std::string* b : { &lo, &hi })
						if (!b->empty()) body = *b + " && " + body;
					check_through(body, n);
				}
	}
}

TEST_CASE("S22: what is written") {
	SUBCASE("min: a mapped lower, the upper kept beside the range bound") {
		const std::string body = "!(x:bv[8] < lo:bv[8]) && x:bv[8] "
			"< c:bv[8] && min(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8]";
		check_through("!(x:bv[3] < lo:bv[3]) && x:bv[3] < c:bv[3] "
			"&& min(x:bv[3], t:bv[3]) + v:bv[3] = d:bv[3]", 3);
		fixture f = make(ex_x(body).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < c:bv[8].",
			"!(d:bv[8] - v:bv[8] < min(lo:bv[8], t:bv[8])).",
			"d:bv[8] - v:bv[8] < c:bv[8].",
			"!(t:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("max: a mapped upper, the range bound on the empty lower side") {
		fixture f = make("ex x (x:bv[8] < c:bv[8] "
			"&& max(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 0 }:bv[8] < c:bv[8].",
			"!(d:bv[8] - v:bv[8] < t:bv[8]).",
			"!(max(c:bv[8] - { 1 }:bv[8], t:bv[8]) < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("a shift: both ends mapped, a strict lower after strictness") {
		fixture f = make("ex x (lo:bv[8] < x:bv[8] && !(hi:bv[8] < x:bv[8]) "
			"&& (x:bv[8] >> { 1 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < hi:bv[8].",
			"!(d:bv[8] - v:bv[8] < (lo:bv[8] + { 1 }:bv[8]) >> { 1 }:bv[8]).",
			"!(hi:bv[8] >> { 1 }:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("a clamp against its own bound: the mapped end folds") {
		fixture f = make("ex i (i:bv[8] < { 5 }:bv[8] "
			"&& min(i:bv[8], { 5 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_min));
		check_atoms(iso.indep, { "d:bv[8] - v:bv[8] < { 5 }:bv[8]." });
		// Through the driver, whose SIMPLIFY unwraps `min(i, 5) < 5` first.
		const tref phi = parse("ex i (min(i:bv[8], { 5 }:bv[8]) "
			"< { 5 }:bv[8] && min(i:bv[8], { 5 }:bv[8]) + v:bv[8] "
			"= d:bv[8]).");
		const tref got = ap::anti_prenex<node_t>(phi).value();
		CHECK(binder_count(got) == 0);
		CHECK(!holds(got, tau::bf_min));
		CHECK(bv_equivalent(got, parse("d:bv[8] - v:bv[8] < { 5 }:bv[8].")));
		CHECK(invariant_4(got));
	}
	SUBCASE("a sibling's bound: x leaves by FM, y is renamed through it") {
		fixture f = make("ex x ex y (!(x:bv[8] < lo:bv[8]) "
			"&& !(y:bv[8] < x:bv[8]) && !({ 5 }:bv[8] < x:bv[8]) "
			"&& min(y:bv[8], { 5 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!({ 5 }:bv[8] < lo:bv[8]).",
			"!(d:bv[8] - v:bv[8] < min(lo:bv[8], { 5 }:bv[8])).",
			"!({ 5 }:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("ENUMERATE's former row: renamed and solved") {
		fixture f = make("ex x (x:bv[8] < { 3 }:bv[8] "
			"&& min(x:bv[8], a:bv[8]) = b:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::wff_or));
		check_atoms(iso.indep, { "b:bv[8] < { 3 }:bv[8].",
			"!(a:bv[8] < b:bv[8])." });
	}
}

TEST_CASE("S22: the stand-back, ENUMERATE's bound and the declines") {
	SUBCASE("every copy a row of the split: the split, not the rename") {
		fixture f = make("ex x (b:bv[8] < x:bv[8] && x:bv[8] < a:bv[8] "
			"&& max(x:bv[8], t:bv[8]) < u:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		check_atoms(iso.indep, { "b:bv[8] < a:bv[8].",
			"b:bv[8] + { 1 }:bv[8] < a:bv[8].", "t:bv[8] < u:bv[8].",
			"b:bv[8] < u:bv[8].", "b:bv[8] + { 1 }:bv[8] < u:bv[8]." });
	}
	SUBCASE("a protected operand: its rename through a bound comes first") {
		// The inner binder goes first in content order: `x`, stuck under its
		// product. `y`'s rename takes `max(x, y) < u` whole, so one bound of
		// `y` is mapped through the term, `y < b`.
		fixture f = make("ex y ex x (max(x:bv[8], y:bv[8]) < u:bv[8] "
			"&& y:bv[8] < b:bv[8] "
			"&& max(x:bv[8], y:bv[8]) + z:bv[8] = w:bv[8] "
			"&& x:bv[8] * x:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(std::ranges::count_if(iso.conjuncts, [](tref m) {
			return holds(m, tau::bf_max); }) == 1);
		check_against_source(isolated(iso), f);
	}
	SUBCASE("ENUMERATE keeps its constant bound") {
		fixture f = make("ex x (x:bv[8] < { 3 }:bv[8] "
			"&& max(x:bv[8], a:bv[8]) * max(x:bv[8], a:bv[8]) = b:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(holds(iso.indep, tau::wff_or));
		// Past `enum_max` values the rename goes on.
		fixture g = make("ex x (x:bv[8] < { 9 }:bv[8] "
			"&& max(x:bv[8], a:bv[8]) * y:bv[8] = b:bv[8]).");
		const auto renamed = isolate(g);
		CHECK(same_list(renamed.X, g.P));
		CHECK(std::ranges::any_of(renamed.conjuncts, [](tref m) {
			return holds(m, tau::bf_mul) && !holds(m, tau::bf_max); }));
		check_against_source(isolated(renamed), g);
	}
	SUBCASE("the width rule on a mapped bound") {
		auto sum = [](size_t k) {
			std::string s = "a1:bv[8]";
			for (size_t j = 2; j <= k; ++j)
				s += " + a" + std::to_string(j) + ":bv[8]";
			return s;
		};
		// `min(Σ, t) ≤ x` holds `k + 2` variables beside a bound of `k + 1`.
		auto src = [&](size_t k) {
			return "ex x (!(x:bv[8] < " + sum(k) + ") "
				"&& min(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8]).";
		};
		fixture f = make(src(8).c_str());
		check_eliminated(isolate(f), f);
		check_declined(src(9).c_str());
	}
	SUBCASE("the width rule: a pair atom of two wide bounds is not tested") {
		auto sum = [](const char* a, size_t k, size_t n) {
			std::string s;
			for (size_t j = 1; j <= k; ++j)
				s += (j > 1 ? " + " : "") + std::string(a)
					+ std::to_string(j) + ":bv[" + std::to_string(n) + "]";
			return s;
		};
		// `Σa < Σb` holds twelve variables beside literals of seven.
		auto body = [&](size_t n) {
			const std::string bv = ":bv[" + std::to_string(n) + "]";
			return "!(x" + bv + " < " + sum("a", 6, n) + ") && x" + bv + " < "
				+ sum("b", 6, n) + " && min(x" + bv + ", t" + bv + ") + v" + bv
				+ " = d" + bv;
		};
		fixture f = make(ex_x(body(8)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		const std::string a = sum("a", 6, 8), b = sum("b", 6, 8);
		check_atoms(iso.indep, { (a + " < " + b + ".").c_str(),
			"!(t:bv[8] < d:bv[8] - v:bv[8]).",
			("d:bv[8] - v:bv[8] < " + b + ".").c_str(),
			("!(d:bv[8] - v:bv[8] < min(" + a + ", t:bv[8])).").c_str() });
		fixture g = make(ex_x(body(3)).c_str());
		const auto narrow = isolate(g);
		check_eliminated(narrow, g);
		CHECK(bv_equivalent(isolated(narrow), brute_ex_x(body(3), 3)));
	}
	SUBCASE("x % c beside a bound") {
		check_declined("ex x (x:bv[8] < c:bv[8] "
			"&& x:bv[8] % { 5 }:bv[8] + v:bv[8] = d:bv[8]).");
	}
}

} // TEST_SUITE

TEST_SUITE("anti_prenex/eliminate/isolate: RANGE RENAME level by level") {

TEST_CASE("S23: towers and inner bijections against brute force") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string x = w("x"), sum = " + " + w("v") + " = " + w("d");
		// A tower, the median, a remainder below a shift, two heights.
		check_through("min(min(" + x + ", " + w("a") + "), " + w("b") + ")"
			+ sum, n);
		check_through("(min(" + x + ", " + k(5) + ") >> " + k(1) + ")" + sum,
			n);
		check_through("max(min(" + x + ", " + w("a") + "), " + w("b") + ")"
			+ sum, n);
		check_through("((" + x + " % " + k(5) + ") >> " + k(1) + ")" + sum,
			n);
		check_through("(min(" + x + ", " + w("t") + ") >> " + k(1) + ")"
			+ sum + " && min(" + x + ", " + w("t") + ") < " + w("u"), n);
		// An inner bijection, alone and under its own bounds.
		const std::string ops[] = { k(3) + " * " + x + " + " + w("r"),
			x + "'", w("r") + " - " + x, x + " + " + k(1) };
		for (const std::string& p : ops) {
			const std::string g = "min(" + p + ", " + w("t") + ")";
			check_through(g + sum, n);
			check_through("max(" + p + ", " + w("t") + ")" + sum, n);
			check_through("((" + p + ") >> " + k(1) + ")" + sum, n);
			check_through("((" + p + ") % " + k(5) + ")" + sum, n);
			check_through(p + " < " + w("t") + " && " + g + sum, n);
			check_through(w("lo") + " < " + p + " && !(" + w("hi") + " < "
				+ p + ") && " + g + sum, n);
			check_through(w("lo") + " < " + p + " && ((" + p + ") >> "
				+ k(1) + ")" + sum, n);
		}
		// The ring sum: its copies alone, as its bounds are not read.
		check_through("min(" + x + " ^ " + w("r") + ", " + w("t") + ")" + sum,
			n);
	}
}

TEST_CASE("S23: what each level writes") {
	SUBCASE("a tower: both uppers kept") {
		fixture f = make("ex x (min(min(x:bv[8], a:bv[8]), b:bv[8]) "
			"+ v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(a:bv[8] < d:bv[8] - v:bv[8]).",
			"!(b:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("a shift above a clamp: the mapped end folds") {
		fixture f = make("ex x ((min(x:bv[8], { 9 }:bv[8]) >> { 1 }:bv[8]) "
			"+ v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!({ 4 }:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("the median: the range bound below, a mapped upper") {
		fixture f = make("ex x (max(min(x:bv[8], a:bv[8]), b:bv[8]) "
			"+ v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(d:bv[8] - v:bv[8] < b:bv[8]).",
			"!(max(a:bv[8], b:bv[8]) < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("a remainder below a shift") {
		fixture f = make("ex x (((x:bv[8] % { 5 }:bv[8]) >> { 1 }:bv[8]) "
			"+ v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!({ 2 }:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("a remainder above a level stops there") {
		// `x % 5` declines beside the bound `¬(a < x)`.
		fixture f = make("ex x ((min(x:bv[8], a:bv[8]) % { 5 }:bv[8]) "
			"+ v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(!left_holds(iso, tau::bf_min));
		CHECK(left_holds(iso, tau::bf_mod));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("copies of two heights") {
		// The shared `min(x, t)` first, then `x ≫ 1` through `x < u` and
		// `¬(t < x)`.
		fixture f = make("ex x ((min(x:bv[8], t:bv[8]) >> { 1 }:bv[8]) "
			"+ v:bv[8] = d:bv[8] && min(x:bv[8], t:bv[8]) < u:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 0 }:bv[8] < u:bv[8].",
			"!((u:bv[8] - { 1 }:bv[8]) >> { 1 }:bv[8] "
				"< d:bv[8] - v:bv[8]).",
			"!(t:bv[8] >> { 1 }:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("an inner bijection: x leaves with the operand") {
		for (const char* src : {
			"ex x (min({ 3 }:bv[8] * x:bv[8] + r:bv[8], t:bv[8]) "
				"+ v:bv[8] = d:bv[8]).",
			"ex x (min(x:bv[8]', t:bv[8]) + v:bv[8] = d:bv[8]).",
			"ex x (min(r:bv[8] - x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = isolate(f);
			check_eliminated(iso, f);
			check_atoms(iso.indep, { "!(t:bv[8] < d:bv[8] - v:bv[8])." });
		}
	}
	SUBCASE("a bound on the operand stays, with x for the operand") {
		fixture f = make("ex x ({ 3 }:bv[8] * x:bv[8] + r:bv[8] < t:bv[8] "
			"&& min({ 3 }:bv[8] * x:bv[8] + r:bv[8], t:bv[8]) + v:bv[8] "
			"= d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(bv_equivalent(iso.indep, parse("d:bv[8] - v:bv[8] "
			"< t:bv[8].")));
	}
	SUBCASE("a bound on the operand mapped") {
		fixture f = make("ex x (lo:bv[8] < { 3 }:bv[8] * x:bv[8] + r:bv[8] "
			"&& min({ 3 }:bv[8] * x:bv[8] + r:bv[8], t:bv[8]) + v:bv[8] "
			"= d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < { 255 }:bv[8].",
			"!(d:bv[8] - v:bv[8] < min(lo:bv[8] + { 1 }:bv[8], t:bv[8])).",
			"!(t:bv[8] < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("a clamp of an offset against its own bound") {
		fixture f = make("ex i (i:bv[8] + { 1 }:bv[8] < { 5 }:bv[8] "
			"&& min(i:bv[8] + { 1 }:bv[8], { 5 }:bv[8]) + v:bv[8] "
			"= d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!({ 4 }:bv[8] < d:bv[8] - v:bv[8])." });
		// Through the driver, whose SIMPLIFY unwraps `min(i ⊞ 1, 5) < 5`
		// into `i ⊞ 1 < 5` first.
		const tref phi = parse("ex i (min(i:bv[8] + { 1 }:bv[8], "
			"{ 5 }:bv[8]) < { 5 }:bv[8] && min(i:bv[8] + { 1 }:bv[8], "
			"{ 5 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const tref got = ap::anti_prenex<node_t>(phi).value();
		CHECK(binder_count(got) == 0);
		CHECK(!holds(got, tau::bf_min));
		CHECK(bv_equivalent(got, parse("d:bv[8] - v:bv[8] < { 5 }:bv[8].")));
		CHECK(invariant_4(got));
	}
	SUBCASE("a bound on the bare x beside an inner bijection") {
		check_declined("ex x (x:bv[8] < c:bv[8] "
			"&& min({ 3 }:bv[8] * x:bv[8] + r:bv[8], t:bv[8]) + v:bv[8] "
			"= d:bv[8]).");
	}
}

} // TEST_SUITE

// --- THE PAIR RULE ---------------------------------------------------------------

namespace {

/// BRUTE FORCE: `∃x ∃y body` over bv[n], parsed.
tref brute_ex_xy(const std::string& body, size_t n) {
	return parse((brute_text(brute_text(body, n), n, "y") + ".").c_str());
}

/// The ALL pass takes `x` and `y` out of `ex x ex y (body)` over bv[n] with
/// no lattice term left, in agreement with brute force; with @p safe, no
/// unsafe move. RANGE RENAME declines on both, and SPLIT MIN/MAX leaves
/// each in an unreadable literal, so only THE PAIR RULE frees them.
void check_pair(const std::string& body, size_t n, bool safe = true) {
	CAPTURE(body);
	fixture f = make(("ex x ex y (" + body + ").").c_str());
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	for (tref v : f.P) CHECK(!ap::free_in<node_t>(*r, v));
	CHECK(!holds(*r, tau::bf_min));
	CHECK(!holds(*r, tau::bf_max));
	if (safe) CHECK(!unsafe);
	CHECK(bv_equivalent(*r, brute_ex_xy(body, n)));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: THE PAIR RULE") {

TEST_CASE("S24: against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string x = w("x"), y = w("y");
		const std::string lo = "min(" + x + ", " + y + ")";
		const std::string hi = "max(" + y + ", " + x + ")";
		const std::string at_d = " + " + w("v") + " = " + w("d");
		const std::string below_u = hi + " < " + w("u");
		const std::string sum = x + " + " + y + " = " + w("e");
		// `min` alone and `max` alone beside `x ⊞ y`, both, and the pair
		// compared with itself.
		check_pair(lo + at_d + " && " + sum, n);
		check_pair(hi + at_d + " && " + sum, n);
		check_pair(lo + at_d + " && " + hi + " + " + w("w") + " = "
			+ w("e"), n);
		check_pair("!(" + x + " = " + y + ") && " + lo + at_d, n);
		// `max ⊟ min`, as written and as LATTICE PAIRS spells it.
		check_pair(hi + " - " + lo + " = " + w("d") + " && " + below_u, n);
		check_pair(x + " + " + y + " - " + k(2) + " * " + lo + " = "
			+ w("d") + " && " + below_u, n);
		// Equal coefficients; SOLVE by `3⁻¹` follows.
		check_pair(k(3) + " * " + x + " + " + k(3) + " * " + y + " = "
			+ w("e") + " && " + lo + at_d, n, false);
		// Unequal coefficients: declined, `min` stays.
		const std::string body = x + " + " + k(2) + " * " + y + " = "
			+ w("e") + " && " + lo + at_d;
		CAPTURE(body);
		fixture f = make(("ex x ex y (" + body + ").").c_str());
		const auto iso = isolate(f);
		CHECK(left_holds(iso, tau::bf_min));
		CHECK(bv_equivalent(isolated(iso), brute_ex_xy(body, n)));
	}
}

TEST_CASE("S24: what is written") {
	SUBCASE("min and max beside each other") {
		fixture f = make("ex x ex y (min(x:bv[8], y:bv[8]) + v:bv[8] "
			"= d:bv[8] && max(y:bv[8], x:bv[8]) + w:bv[8] = e:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(e:bv[8] - w:bv[8] "
			"< d:bv[8] - v:bv[8])." });
	}
	SUBCASE("min beside x ⊞ y") {
		fixture f = make("ex x ex y (min(x:bv[8], y:bv[8]) + v:bv[8] "
			"= d:bv[8] && x:bv[8] + y:bv[8] = e:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(e:bv[8] - (d:bv[8] - v:bv[8]) "
			"< d:bv[8] - v:bv[8])." });
	}
	SUBCASE("LATTICE PAIRS's spelling of max ⊟ min becomes y ⊟ x") {
		fixture f = make("ex x ex y (x:bv[8] + y:bv[8] - { 2 }:bv[8] "
			"* min(x:bv[8], y:bv[8]) = d:bv[8] "
			"&& max(x:bv[8], y:bv[8]) < u:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		// `x ← y ⊟ d` makes the bound `¬(y < x)` the subtraction guard
		// `¬(y < y ⊟ d)`, read through a spelling as `d ≤ y`: FM takes `y`.
		check_atoms(iso.indep, { "d:bv[8] < u:bv[8]." });
	}
	SUBCASE("the pair compared with itself: x ≠ y stays") {
		// The fixture is prepared, not simplified: LATTICE ROWS's
		// `¬(x = y)` is written.
		fixture f = make("ex x ex y (!(x:bv[8] = y:bv[8]) "
			"&& min(x:bv[8], y:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(d:bv[8] - v:bv[8] = { 255 }:bv[8])." });
		// Through the driver, whose SIMPLIFY spells
		// `min(x, y) < max(x, y)` as `¬(x = y)` first.
		const tref phi = parse("ex x ex y (min(x:bv[8], y:bv[8]) "
			"< max(x:bv[8], y:bv[8]) && min(x:bv[8], y:bv[8]) + v:bv[8] "
			"= d:bv[8]).");
		const tref got = ap::anti_prenex<node_t>(phi).value();
		CHECK(binder_count(got) == 0);
		CHECK(!holds(got, tau::bf_min));
		CHECK(bv_equivalent(got, parse("!(d:bv[8] - v:bv[8] "
			"= { 255 }:bv[8]).")));
		CHECK(invariant_4(got));
	}
}

TEST_CASE("S24: declined") {
	SUBCASE("unequal coefficients: y stays under min") {
		fixture f = make("ex x ex y (x:bv[8] + { 2 }:bv[8] * y:bv[8] "
			"= e:bv[8] && min(x:bv[8], y:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(left_holds(iso, tau::bf_min));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a third variable in an operand") {
		// Two range terms of each variable, and no bare partner.
		check_declined("ex x ex y ex z (min(x:bv[8], y:bv[8] + z:bv[8]) "
			"+ v:bv[8] = d:bv[8] && max(x:bv[8], y:bv[8] + z:bv[8]) "
			"+ w:bv[8] = e:bv[8]).");
	}
}

} // TEST_SUITE

// --- RANGE RENAME's form-level rows ------------------------------------------------

namespace {

/// Is @p x free in a `min`, `max` or `≫` of @p n?
bool under_lattice_or_shift(tref n, tref x) {
	return tau::get(finished(n)).find_top([x](tref m) {
		const tau& t = tau::get(m);
		return (t.is(tau::bf_min) || t.is(tau::bf_max) || t.is(tau::bf_shr))
			&& ap::free_in<node_t>(m, x);
	}) != nullptr;
}

/// The form-level rows free `x` of every `min`, `max` and `≫` in
/// `ex x (body)` over bv[n], ENUMERATE off, in the SAFE pass and in the ALL
/// pass, which agrees with brute force; with @p safe it takes `x` out by
/// safe moves alone.
void check_form(const std::string& body, size_t n, bool safe) {
	CAPTURE(body);
	const knob_guard no_enum(ap::enum_max, 0);
	fixture f = make(ex_x(body).c_str());
	const std::optional<tref> s = safe_pass(f);
	REQUIRE(s.has_value());
	CHECK(!under_lattice_or_shift(*s, f.P[0]));
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!under_lattice_or_shift(*r, f.P[0]));
	if (safe) {
		CHECK(!unsafe);
		CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	}
	CHECK(bv_equivalent(ap::rewrap<node_t>(*r, f.P), brute_ex_x(body, n)));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: RANGE RENAME form-level") {

TEST_CASE("S25: every row and coefficient against brute force at bv[3] and "
	"bv[4]")
{
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string x = w("x"), t = w("t");
		const uint64_t half = uint64_t{1} << (n - 1);
		// `k·g` for the row `g` of each coefficient; the abs row's `−2k`
		// vanishes at `2ⁿ⁻¹`.
		auto rows = [&](uint64_t c, bool abs) {
			const std::string kx = c == 1 ? x : k(c) + " * " + x;
			auto times = [&](uint64_t d, const std::string& a) {
				return d == 1 ? a : k(d) + " * " + a; };
			if (abs) return std::vector<std::string>{ kx + " - "
				+ times(2 * c, "min(" + x + ", " + w("e") + ")") };
			return std::vector<std::string>{
				kx + " - " + times(c, "min(" + x + ", " + t + ")"),
				kx + " - " + times(c, "(" + x + " >> " + k(1) + ")"),
				times(c, "max(" + t + ", " + x + ")") + " - " + kx };
		};
		for (uint64_t c : { uint64_t{1}, uint64_t{3}, half })
			for (const std::string& g : rows(c, false)) {
				check_form(g + " + " + w("v") + " = " + w("d"), n, c == 1);
				check_form(g + " < " + w("u"), n, false);
			}
		for (uint64_t c : { uint64_t{1}, uint64_t{3}, half / 2 }) {
			const std::string g = rows(c, true)[0];
			check_form(g + " + " + w("v") + " = " + w("d"), n, c == 1);
			check_form(g + " < " + w("u"), n, false);
		}
		// Across `=`, inside `≫`, two forms of different `k`.
		check_form(x + " + " + w("v") + " = min(" + x + ", " + t + ") + "
			+ w("d"), n, true);
		check_form("((" + x + " - min(" + x + ", " + t + ")) >> " + k(1)
			+ ") + " + w("v") + " = " + w("d"), n, true);
		check_form(x + " - min(" + x + ", " + t + ") + " + w("v") + " = "
			+ w("d") + " && " + k(3) + " * " + x + " - " + k(3)
			+ " * min(" + x + ", " + t + ") < " + w("u"), n, false);
		// A tower with a table level above and below.
		check_form("min(" + x + " - (" + x + " >> " + k(1) + "), " + w("u")
			+ ") + " + w("v") + " = " + w("d"), n, true);
		check_form("min(" + x + ", " + t + ") - (min(" + x + ", " + t
			+ ") >> " + k(1) + ") + " + w("v") + " = " + w("d"), n, true);
		// A maximal sum in a negative tree and in a unit.
		const std::string at_d = x + " - min(" + x + ", " + t + ") + "
			+ w("v") + " = " + w("d");
		check_form(at_d + " && (" + x + " - min(" + x + ", " + t + ") < "
			+ w("u") + " || " + w("a") + " = " + w("b") + ")", n, false);
		check_form(at_d + " && all y (!(y:bv[" + std::to_string(n)
			+ "] = " + k(0) + ") || " + x + " - min(" + x + ", " + t
			+ ") < y:bv[" + std::to_string(n) + "])", n, false);
	}
}

TEST_CASE("S25: the first two rows through bounds against brute force") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string x = w("x");
		const std::string terms[] = { x + " - min(" + x + ", " + w("t") + ")",
			x + " - min(" + k(5) + ", " + x + ")",
			x + " - (" + x + " >> " + k(1) + ")" };
		const std::string lowers[] = { "", w("lo") + " < " + x,
			"!(" + x + " < " + w("lo") + ")", k(2) + " < " + x };
		const std::string uppers[] = { "", x + " < " + w("hi"),
			"!(" + w("hi") + " < " + x + ")", x + " < " + k(6) };
		for (const std::string& g : terms)
			for (const std::string& lo : lowers)
				for (const std::string& hi : uppers) {
					std::string body = g + " + " + w("v") + " = " + w("d");
					for (const std::string* b : { &lo, &hi })
						if (!b->empty()) body = *b + " && " + body;
					check_form(body, n, true);
				}
	}
}

TEST_CASE("S25: what is written") {
	SUBCASE("each row alone, then SOLVE") {
		struct row { const char* src; const char* bound; };
		const row rows[] = {
			{ "ex x (x:bv[8] - min(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8]).",
				"!(t:bv[8]' < d:bv[8] - v:bv[8])." },
			{ "ex x (x:bv[8] - (x:bv[8] >> { 1 }:bv[8]) + v:bv[8] "
				"= d:bv[8]).", "!({ 128 }:bv[8] < d:bv[8] - v:bv[8])." },
			{ "ex x (max(x:bv[8], t:bv[8]) - x:bv[8] + v:bv[8] = d:bv[8]).",
				"!(t:bv[8] < d:bv[8] - v:bv[8])." },
			{ "ex x (x:bv[8] + e:bv[8] - { 2 }:bv[8] * min(x:bv[8], e:bv[8]) "
				"+ v:bv[8] = d:bv[8]).",
				"!(max(e:bv[8], e:bv[8]') < d:bv[8] - v:bv[8])." } };
		for (const row& r : rows) {
			CAPTURE(r.src);
			fixture f = make(r.src);
			const auto iso = isolate(f);
			check_eliminated(iso, f);
			check_atoms(iso.indep, { r.bound });
		}
	}
	SUBCASE("the abs term over a constant: its range bound folds") {
		fixture f = make("ex x (x:bv[8] - { 2 }:bv[8] "
			"* min(x:bv[8], { 5 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		check_atoms(iso.indep, { "!({ 250 }:bv[8] < d:bv[8] - v:bv[8] "
			"+ { 5 }:bv[8])." });
	}
	SUBCASE("x ∸ t through a strict lower, the range bound above") {
		fixture f = make("ex x (lo:bv[8] < x:bv[8] && x:bv[8] "
			"- min(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < { 255 }:bv[8].",
			"!(d:bv[8] - v:bv[8] < lo:bv[8] + { 1 }:bv[8] "
				"- min(lo:bv[8] + { 1 }:bv[8], t:bv[8])).",
			"!(t:bv[8]' < d:bv[8] - v:bv[8])." });
	}
	SUBCASE("in a backed leaf: x left at a Boolean position") {
		fixture f = make("ex x ((x:bv[8] - min(x:bv[8], t:bv[8])) & a:bv[8] "
			"= b:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(!left_holds(iso, tau::bf_min));
		check_against_source(isolated(iso), f);
	}
	SUBCASE("a shift row through both bounds") {
		fixture f = make("ex x (!(x:bv[8] < lo:bv[8]) && x:bv[8] < hi:bv[8] "
			"&& x:bv[8] - (x:bv[8] >> { 1 }:bv[8]) + v:bv[8] = d:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < hi:bv[8].",
			"!(d:bv[8] - v:bv[8] < lo:bv[8] - (lo:bv[8] >> { 1 }:bv[8])).",
			"!(hi:bv[8] - { 1 }:bv[8] - ((hi:bv[8] - { 1 }:bv[8]) "
				">> { 1 }:bv[8]) < d:bv[8] - v:bv[8])." });
	}
}

TEST_CASE("S25: declined") {
	SUBCASE("no form-level row, TEST POINTS") {
		for (const char* src : {
			// two forms of different `t`
			"ex x (x:bv[8] - min(x:bv[8], a:bv[8]) + v:bv[8] = d:bv[8] "
				"&& x:bv[8] - min(x:bv[8], b:bv[8]) < u:bv[8]).",
			// a lone copy of `min(x, t)` beside the pattern
			"ex x (x:bv[8] - min(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8] "
				"&& min(x:bv[8], t:bv[8]) < u:bv[8]).",
			// `t ∸ x` beside a bound
			"ex x (x:bv[8] < c:bv[8] "
				"&& max(x:bv[8], t:bv[8]) - x:bv[8] + v:bv[8] = d:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			check_eliminated(isolate(f), f);
			const knob_guard off(ap::test_points_max, 0);
			check_declined(src);
		}
	}
	for (const char* src : {
		// `|x − E|` beside a bound: five test points, past the cap
		"ex x (!(x:bv[8] < c:bv[8]) && x:bv[8] - { 2 }:bv[8] "
			"* min(x:bv[8], e:bv[8]) + v:bv[8] = d:bv[8]).",
		// the pattern across `=` inside a tree
		"ex x (x:bv[8] + v:bv[8] = min(x:bv[8], t:bv[8]) + d:bv[8] "
			"|| w:bv[8] = e:bv[8]).",
		// a third monomial holding `x`
		"ex x (x:bv[8] - min(x:bv[8], t:bv[8]) + (x:bv[8] >> { 1 }:bv[8]) "
			"= d:bv[8])." })
	{
		check_declined(src);
	}
}

} // TEST_SUITE

// --- THE MONOTONE MOVE -------------------------------------------------------------

namespace {

/// WINDOW FM's family, ENUMERATE and TEST POINTS off for the scope of a case.
struct monotone_only {
	knob_guard no_enum{ ap::enum_max, 0 },
		no_pairs{ ap::window_fm_atoms_max, 0 },
		no_points{ ap::test_points_max, 0 };
};

/// THE MONOTONE MOVE takes `x` out of `ex x (body)` over bv[n], in the SAFE
/// pass and in the ALL pass, with no unsafe move and no disjunction, in
/// agreement with brute force. `x` stands under two operators, so RANGE
/// RENAME declines.
void check_monotone(const std::string& body, size_t n) {
	CAPTURE(body);
	const monotone_only only;
	fixture f = make(ex_x(body).c_str());
	const std::optional<tref> s = safe_pass(f);
	REQUIRE(s.has_value());
	CHECK(!ap::free_in<node_t>(*s, f.P[0]));
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(!unsafe);
	CHECK(!holds(*r, tau::wff_or));
	CHECK(bv_equivalent(*r, brute_ex_x(body, n)));
}

/// The isolation of @p f, THE MONOTONE MOVE the only move left for `x`.
ap::isolation<node_t> monotone_isolate(const fixture& f) {
	const monotone_only only;
	return isolate(f);
}

/// `ex x (body)` over bv[8], the same moves off: no part kept a move.
void check_no_monotone(const std::string& body) {
	CAPTURE(body);
	const monotone_only only;
	fixture f = make(ex_x(body).c_str());
	CHECK(!ap::isolate_arithmetic<node_t>(f.conjuncts, f.P));
}

/// `a1 + … + ak` over bv[n].
std::string var_sum(const char* a, size_t k, size_t n = 8) {
	std::string s;
	for (size_t j = 1; j <= k; ++j)
		s += (j > 1 ? " + " : "") + std::string(a) + std::to_string(j)
			+ ":bv[" + std::to_string(n) + "]";
	return s;
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: THE MONOTONE MOVE") {

TEST_CASE("S26: both directions against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string x = w("x"), u = w("u"), v = w("w");
		// Pairs of literals under two operators: DOWN, then UP.
		const std::string down[] = { "min(" + x + ", " + w("a") + ") < " + u,
			"(" + x + " >> " + k(1) + ") < " + v,
			"!(" + u + " < " + x + " / " + k(3) + ")", u + " < " + x + "'",
			x + " - min(" + x + ", " + w("t") + ") < " + u,
			"!(" + v + " < min(" + x + ", " + w("a") + "))" };
		const std::string up[] = { u + " < max(" + x + ", " + w("a") + ")",
			v + " < (" + x + " >> " + k(1) + ")",
			"!(" + x + " / " + k(3) + " < " + u + ")", x + "' < " + u,
			u + " < " + x + " - min(" + x + ", " + w("t") + ")",
			"!(max(" + x + ", " + w("a") + ") < " + v + ")" };
		const std::string lowers[] = { "", w("lo") + " < " + x,
			"!(" + x + " < " + w("lo") + ")", k(2) + " < " + x };
		const std::string uppers[] = { "", x + " < " + w("hi"),
			"!(" + w("hi") + " < " + x + ")", x + " < " + k(6) };
		for (const auto* ds : { &down, &up })
			for (size_t p = 0; p < 6; p += 2)
				for (const std::string& lo : lowers)
					for (const std::string& hi : uppers) {
						std::string body = (*ds)[p] + " && " + (*ds)[p + 1];
						for (const std::string* b : { &lo, &hi })
							if (!b->empty()) body = *b + " && " + body;
						check_monotone(body, n);
					}
	}
}

TEST_CASE("S26: what is written") {
	SUBCASE("no lower: every literal at the terminal 0") {
		fixture f = make("ex x (min(x:bv[8], a:bv[8]) < u:bv[8] "
			"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_min));
		CHECK(!holds(iso.indep, tau::bf_shr));
		check_atoms(iso.indep, { "!(u:bv[8] = { 0 }:bv[8]).",
			"!(w:bv[8] = { 0 }:bv[8])." });
	}
	SUBCASE("no upper: every UP literal at the terminal 1") {
		fixture f = make("ex x (u:bv[8] < max(x:bv[8], a:bv[8]) "
			"&& w:bv[8] < (x:bv[8] >> { 1 }:bv[8]) && !(x:bv[8] < t:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		CHECK(!holds(iso.indep, tau::bf_shr));
		check_atoms(iso.indep, { "!(u:bv[8] = { 255 }:bv[8]).",
			"w:bv[8] < { 127 }:bv[8]." });
	}
	SUBCASE("strict and non-strict ends") {
		fixture f = make("ex x (lo:bv[8] < x:bv[8] && !(x:bv[8] < c:bv[8]) "
			"&& x:bv[8] < hi:bv[8] && min(x:bv[8], a:bv[8]) < u:bv[8] "
			"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < hi:bv[8].",
			"lo:bv[8] + { 1 }:bv[8] < hi:bv[8].", "c:bv[8] < hi:bv[8].",
			"min(lo:bv[8] + { 1 }:bv[8], a:bv[8]) < u:bv[8].",
			"(lo:bv[8] + { 1 }:bv[8]) >> { 1 }:bv[8] < w:bv[8].",
			"min(c:bv[8], a:bv[8]) < u:bv[8].",
			"c:bv[8] >> { 1 }:bv[8] < w:bv[8]." });
	}
	SUBCASE("BOUNDARY: min(x, t) = 0 is DOWN") {
		fixture f = make("ex x (min(x:bv[8], t:bv[8]) = { 0 }:bv[8] "
			"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8] "
			"&& !(x:bv[8] < lo:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "min(lo:bv[8], t:bv[8]) = { 0 }:bv[8].",
			"lo:bv[8] >> { 1 }:bv[8] < w:bv[8]." });
	}
	SUBCASE("x on both sides: max(x, a)′ < min(x, t) is UP") {
		fixture f = make("ex x (max(x:bv[8], a:bv[8])' < min(x:bv[8], "
			"t:bv[8]) && x:bv[8] < hi:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		// SPLIT MIN/MAX takes `u < min(x, t)` first; both halves are UP.
		check_atoms(iso.indep, { "!(hi:bv[8] = { 0 }:bv[8]).",
			"max(hi:bv[8] - { 1 }:bv[8], a:bv[8])' < hi:bv[8] - { 1 }:bv[8].",
			"max(hi:bv[8] - { 1 }:bv[8], a:bv[8])' < t:bv[8]." });
	}
	SUBCASE("x′ < x is UP: x ← 1 makes it T") {
		fixture f = make("ex x (x:bv[4]' < x:bv[4]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(tau::get(iso.indep).equals_T());
	}
	SUBCASE("the monus spellings, increasing and decreasing") {
		for (const char* src : {
			"ex x (x:bv[8] - min(x:bv[8], t:bv[8]) < u:bv[8] "
				"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8]).",
			"ex x (x:bv[8] - min(t:bv[8], x:bv[8]) < u:bv[8] "
				"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8]).",
			"ex x (max(x:bv[8], t:bv[8]) - t:bv[8] < u:bv[8] "
				"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8])." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = monotone_isolate(f);
			check_eliminated(iso, f);
			check_atoms(iso.indep, { "!(u:bv[8] = { 0 }:bv[8]).",
				"!(w:bv[8] = { 0 }:bv[8])." });
		}
		for (const char* src : {
			"ex x (t:bv[8] - min(t:bv[8], x:bv[8]) < u:bv[8] "
				"&& w:bv[8] < (x:bv[8] >> { 1 }:bv[8])).",
			"ex x (max(t:bv[8], x:bv[8]) - x:bv[8] < u:bv[8] "
				"&& w:bv[8] < (x:bv[8] >> { 1 }:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			const auto iso = monotone_isolate(f);
			check_eliminated(iso, f);
			check_atoms(iso.indep, { "!(u:bv[8] = { 0 }:bv[8]).",
				"w:bv[8] < { 127 }:bv[8]." });
		}
	}
	SUBCASE("the stand-back: through bounds leaves x to the move") {
		fixture f = make("ex x (b:bv[8] < x:bv[8] && x:bv[8] < a:bv[8] "
			"&& min(x:bv[8], t:bv[8]) < u:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "b:bv[8] < a:bv[8].",
			"b:bv[8] + { 1 }:bv[8] < a:bv[8].",
			"min(b:bv[8] + { 1 }:bv[8], t:bv[8]) < u:bv[8]." });
	}
	SUBCASE("an instance past the width rule: through bounds renames x") {
		// At `pin_width_max = 4` the instance `min(a1 ⊞ a2, t) < u1 ⊞ u2`
		// holds five variables beside literals of four and three, where the
		// mapped bound `¬(x < min(a1 ⊞ a2, t))` holds four. The move would
		// write the first two atoms below; the rename and FM add the third.
		const knob_guard narrow(ap::pin_width_max, 4);
		const monotone_only only;
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			const std::string body = "!(x" + w + " < a1" + w + " + a2" + w
				+ ") && x" + w + " < c" + w + " && min(x" + w + ", t" + w
				+ ") < u1" + w + " + u2" + w;
			CAPTURE(body);
			fixture f = make(ex_x(body).c_str());
			bool unsafe = true;
			const std::optional<tref> r = all_pass(f, &unsafe);
			REQUIRE(r.has_value());
			CHECK(!ap::free_in<node_t>(*r, f.P[0]));
			CHECK(!unsafe);
			CHECK(bv_equivalent(*r, brute_ex_x(body, n)));
		}
		fixture f = make("ex x (!(x:bv[8] < a1:bv[8] + a2:bv[8]) "
			"&& x:bv[8] < c:bv[8] "
			"&& min(x:bv[8], t:bv[8]) < u1:bv[8] + u2:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "a1:bv[8] + a2:bv[8] < c:bv[8].",
			"min(a1:bv[8] + a2:bv[8], t:bv[8]) < u1:bv[8] + u2:bv[8].",
			"min(a1:bv[8] + a2:bv[8], t:bv[8]) < c:bv[8]." });
	}
	SUBCASE("a sibling in an end, outside LAST") {
		fixture f = make("ex x ex y (y:bv[8] < x:bv[8] "
			"&& min(x:bv[8], a:bv[8]) < u:bv[8] "
			"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8] "
			"&& y:bv[8] * y:bv[8] = c:bv[8]).");
		const auto iso = monotone_isolate(f);
		// `y < F`, `min(y ⊞ 1, a) < u`, `(y ⊞ 1) ≫ 1 < w` and the product.
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(tau::get(iso.indep).equals_T());
		CHECK(iso.conjuncts.size() == 4);
		check_against_source(isolated(iso), f);
	}
	SUBCASE("the final pass, after a sibling's move") {
		// The inner binder `x` is tried first and stuck on the tree; `y`'s
		// SOLVE folds it.
		fixture f = make("ex y ex x (min(x:bv[8], a:bv[8]) < u:bv[8] "
			"&& (x:bv[8] >> { 1 }:bv[8]) < w:bv[8] "
			"&& (x:bv[8] < v:bv[8] || y:bv[8] = d:bv[8]) "
			"&& y:bv[8] * y:bv[8] = e:bv[8] && y:bv[8] = d:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(u:bv[8] = { 0 }:bv[8]).",
			"!(w:bv[8] = { 0 }:bv[8]).", "d:bv[8] * d:bv[8] = e:bv[8]." });
	}
	SUBCASE("under ∀, through the driver: the dual cube") {
		const monotone_only only;
		const tref phi = parse("all x (x:bv[8] < lo:bv[8] "
			"|| u:bv[8] < min(x:bv[8], a:bv[8]) "
			"|| w:bv[8] < (x:bv[8] >> { 1 }:bv[8])).");
		const tref got = ap::anti_prenex<node_t>(phi).value();
		CHECK(binder_count(got) == 0);
		CHECK(bv_equivalent(got, phi));
		CHECK(bv_equivalent(got, parse("u:bv[8] < min(lo:bv[8], a:bv[8]) "
			"|| w:bv[8] < lo:bv[8] >> { 1 }:bv[8].")));
		CHECK(invariant_4(got));
	}
	SUBCASE("the width rule: a pair atom of two wide bounds is not tested") {
		// `Σa < Σb` holds twelve variables beside literals of seven.
		auto body = [](size_t n) {
			const std::string bv = ":bv[" + std::to_string(n) + "]";
			return "!(x" + bv + " < " + var_sum("a", 6, n) + ") && x" + bv
				+ " < " + var_sum("b", 6, n) + " && min(x" + bv + ", c" + bv
				+ ") < u" + bv + " && (x" + bv + " >> { 1 }" + bv + ") < w" + bv;
		};
		fixture f = make(ex_x(body(8)).c_str());
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		const std::string a = var_sum("a", 6), b = var_sum("b", 6);
		check_atoms(iso.indep, { (a + " < " + b + ".").c_str(),
			("min(" + a + ", c:bv[8]) < u:bv[8].").c_str(),
			("(" + a + ") >> { 1 }:bv[8] < w:bv[8].").c_str() });
		check_monotone(body(3), 3);
	}
}

TEST_CASE("S26: declined") {
	for (const char* body : {
		// both directions
		"min(x:bv[8], a:bv[8]) < u:bv[8] && w:bv[8] < (x:bv[8] >> { 1 }:bv[8])",
		// a literal with no direction
		"min(x:bv[8], a:bv[8]) < u:bv[8] && (x:bv[8] >> { 1 }:bv[8]) < w:bv[8] "
			"&& x:bv[8] + b:bv[8] < c:bv[8]",
		// a conjunct that is no literal
		"min(x:bv[8], a:bv[8]) < u:bv[8] && (x:bv[8] >> { 1 }:bv[8]) < w:bv[8] "
			"&& (x:bv[8] < v:bv[8] || b:bv[8] = c:bv[8])" })
	{
		check_no_monotone(body);
	}
	SUBCASE("the width rule on an instance") {
		// `min(ℓ, Σb) < u` holds `2k + 1` variables beside literals of
		// `k + 2` and `k + 1`.
		auto body = [&](size_t k) {
			return "!(x:bv[8] < " + var_sum("a", k) + ") && min(x:bv[8], "
				+ var_sum("b", k) + ") < u:bv[8] && (x:bv[8] >> { 1 }:bv[8]) "
				"< w:bv[8]";
		};
		fixture f = make(ex_x(body(4)).c_str());
		check_eliminated(monotone_isolate(f), f);
		check_no_monotone(body(5));
	}
}

} // TEST_SUITE

// --- SPLIT MIN/MAX's abs row --------------------------------------------------------

namespace {

/// Does a term of @p r hold a DISTANCE, a `min` summand FORM ROW reads as
/// ABS?
bool holds_distance(tref r) {
	return tau::get(finished(r)).find_top([](tref m) {
		if (!tau::get(m).is(tau::bf)) return false;
		const arith_form* f = ap::arith_form_of<node_t>(m);
		if (f == nullptr) return false;
		const modular_word one(f->constant.width(), 1);
		for (size_t j = 0; j < f->terms.size(); ++j) {
			if (f->terms[j].m.size() != 1) continue;
			const std::optional<arith_lattice> l = arith_lattice_of<node_t>(
				f->terms[j].m[0], tau::get(m).get_ba_type());
			if (!l) continue;
			const std::optional<ap::form_row> row = ap::form_row_of<node_t>(
				*f, j, l->a, one);
			if (row && row->row == ap::form_row::kind::abs) return true;
		}
		return false;
	}) != nullptr;
}

/// The ALL pass leaves no distance in `ex x (body)` over bv[n] and takes
/// `x`, with no unsafe move, in agreement with brute force.
void check_abs_split(const std::string& body, size_t n) {
	CAPTURE(body);
	fixture f = make(ex_x(body).c_str());
	REQUIRE(std::ranges::any_of(f.conjuncts, holds_distance));
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(!unsafe);
	CHECK(!holds_distance(*r));
	CHECK(bv_equivalent(ap::rewrap<node_t>(*r, f.P), brute_ex_x(body, n)));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: SPLIT MIN/MAX's abs row") {

TEST_CASE("S27: the abs row against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		auto k = [n](uint64_t v) {
			return "{ " + std::to_string(v) + " }:bv["
				+ std::to_string(n) + "]";
		};
		const std::string side = " && " + w("b") + " < " + w("x") + " && "
			+ w("x") + " < " + w("c");
		// Over `x ⊞ 2` the halves are an arc and a monus, which TEST POINTS
		// takes beside the bounds' one start.
		for (const std::string& s : { w("x"), w("x") + " + " + k(2) })
		for (bool swap : { false, true })
		for (const std::string& d : { w("d"), k(3) }) {
			const std::string& l = swap ? w("z") : s;
			const std::string& r = swap ? s : w("z");
			check_abs_split("!(" + d + " < " + l + " + " + r + " - " + k(2)
				+ " * min(" + l + ", " + r + "))" + side, n);
		}
	}
}

TEST_CASE("S27: what is written") {
	SUBCASE("the abs ball: a plain bound and a DOWN half") {
		const std::string body = "!(d:bv[4] < x:bv[4] + z:bv[4] - { 2 }:bv[4] "
			"* min(x:bv[4], z:bv[4])) && !(x:bv[4] < l:bv[4]) "
			"&& !(v:bv[4] < x:bv[4])";
		check_abs_split(body, 4);
		fixture f = make("ex x (!(d:bv[8] < x:bv[8] + z:bv[8] - { 2 }:bv[8] "
			"* min(x:bv[8], z:bv[8])) && !(x:bv[8] < l:bv[8]) "
			"&& !(v:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		CHECK(bv_equivalent(iso.indep, parse("!(v:bv[8] < l:bv[8]) "
			"&& !(v:bv[8] < z:bv[8] - min(z:bv[8], d:bv[8])) "
			"&& !(z:bv[8] < l:bv[8] - min(l:bv[8], d:bv[8])).")));
		check_atoms(iso.indep, { "!(v:bv[8] < l:bv[8]).",
			"!(v:bv[8] < z:bv[8] - min(z:bv[8], d:bv[8])).",
			"!(z:bv[8] < l:bv[8] - min(l:bv[8], d:bv[8]))." });
	}
	SUBCASE("beside the ball, z is taken after x") {
		// With a bound of its own `z` is no range term, so the split is not
		// held back for it: `x` leaves first, and THE MINUEND ROW folds the
		// instance `(z ∸ d) ∸ d ≤ z` that would leave `z` no direction.
		const std::string body = "!(d:bv[4] < x:bv[4] + z:bv[4] - { 2 }:bv[4] "
			"* min(x:bv[4], z:bv[4])) && !(x:bv[4] < l:bv[4]) "
			"&& !(v:bv[4] < x:bv[4]) && !(u:bv[4] < z:bv[4])";
		fixture f4 = make(("ex z ex x (" + body + ").").c_str());
		const auto iso4 = isolate(f4);
		check_eliminated(iso4, f4);
		CHECK(bv_equivalent(iso4.indep, parse((brute_text(brute_text(body,
			4), 4, "z") + ".").c_str())));
		fixture f = make("ex z ex x (!(d:bv[8] < x:bv[8] + z:bv[8] "
			"- { 2 }:bv[8] * min(x:bv[8], z:bv[8])) && !(x:bv[8] < l:bv[8]) "
			"&& !(v:bv[8] < x:bv[8]) && !(u:bv[8] < z:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(v:bv[8] < l:bv[8]).",
			"!(u:bv[8] < l:bv[8] - min(l:bv[8], d:bv[8])).",
			"!(v:bv[8] < l:bv[8] - min(l:bv[8], d:bv[8]) - min(l:bv[8] "
				"- min(l:bv[8], d:bv[8]), d:bv[8]))." });
	}
	SUBCASE("alone, |x − z| ≤ d is RANGE RENAME's: T") {
		fixture f = make("ex x (!(d:bv[8] < x:bv[8] + z:bv[8] - { 2 }:bv[8] "
			"* min(x:bv[8], z:bv[8]))).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(tau::get(iso.indep).equals_T());
	}
	SUBCASE("the protection: y's rename keeps the term whole") {
		// The inner binder goes first in content order: `x`. Split there, the
		// term would leave `y` a literal with no direction.
		fixture f = make("ex y ex x (!(x:bv[8] < l:bv[8]) "
			"&& !(v:bv[8] < x:bv[8]) && !(d:bv[8] < x:bv[8] + y:bv[8] "
			"- { 2 }:bv[8] * min(x:bv[8], y:bv[8]))).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(v:bv[8] < l:bv[8])." });
	}
}

} // TEST_SUITE

// --- THE MONOTONE MOVE: LOCAL ------------------------------------------------------

TEST_SUITE("anti_prenex/eliminate/isolate: THE MONOTONE MOVE, LOCAL") {

TEST_CASE("S28: LOCAL against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		auto w = [n](const std::string& v) {
			return v + ":bv[" + std::to_string(n) + "]"; };
		const std::string x = w("x"), u = w("u"), d = w("d");
		const std::string lower_r[] = { w("r") + " < " + x,
			"!(" + x + " < " + w("r") + ")" };
		const std::string upper_r[] = { x + " < " + w("r"),
			"!(" + w("r") + " < " + x + ")" };
		const std::string x_r = x + " - " + w("r"), r_x = w("r") + " - " + x;
		// The literals over `x − r` beside a lower bound on `r`, and over
		// `r − x` beside an upper one: DOWN, then UP.
		const std::string below_down[] = { x_r + " < " + u,
			"!(" + d + " < " + x_r + ")" };
		const std::string below_up[] = { u + " < " + x_r,
			"!(" + x_r + " < " + d + ")" };
		const std::string above_down[] = { u + " < " + r_x,
			"!(" + r_x + " < " + d + ")" };
		const std::string above_up[] = { r_x + " < " + u,
			"!(" + d + " < " + r_x + ")" };
		const std::string lowers[] = { "", w("a") + " < " + x,
			"!(" + x + " < " + w("a") + ") && " + w("b") + " < " + x };
		const std::string uppers[] = { "", x + " < " + w("a"),
			"!(" + w("a") + " < " + x + ") && " + x + " < " + w("b") };
		auto body = [](const std::string& anchor, const std::string& lit,
			const std::string& other)
		{
			return anchor + " && " + lit + (other.empty() ? "" : " && ")
				+ other;
		};
		// Anchored on the side it is taken at: the anchor alone there.
		for (const std::string& a : lower_r)
			for (const std::string& l : below_down)
				for (size_t o = 0; o < 2; ++o)
					check_monotone(body(a, l, uppers[o]), n);
		for (const std::string& a : upper_r)
			for (const std::string& l : above_up)
				for (size_t o = 0; o < 2; ++o)
					check_monotone(body(a, l, lowers[o]), n);
		// Anchored on the other side: every end, none, one or two.
		for (const std::string& a : lower_r)
			for (const std::string& l : below_up)
				for (const std::string& o : uppers)
					check_monotone(body(a, l, o), n);
		for (const std::string& a : upper_r)
			for (const std::string& l : above_down)
				for (const std::string& o : lowers)
					check_monotone(body(a, l, o), n);
		// The offset window and the pair rule's `w ⊟ u ≤ d ∧ u ≤ w`.
		check_monotone("!(" + x + " < " + w("lo") + ") && !(" + d + " < "
			+ x + " - " + w("lo") + ") && " + x + " < " + w("hi"), n);
		check_monotone("!(" + x + " < " + w("v") + ") && !(" + d + " < "
			+ x + " - " + w("v") + ") && " + x + " < " + w("c"), n);
		check_monotone("!(" + w("v") + " < " + x + ") && !(" + d + " < "
			+ w("v") + " - " + x + ") && " + w("a") + " < " + x, n);
	}
}

TEST_CASE("S28: what is written") {
	SUBCASE("anchored above, taken there: one end") {
		fixture f = make("ex x (!(x:bv[8] < l:bv[8]) && !(r:bv[8] < x:bv[8]) "
			"&& !(b:bv[8] < r:bv[8] - x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(r:bv[8] < l:bv[8])." });
	}
	SUBCASE("anchored below, taken there, a strict end") {
		fixture f = make("ex x (lo:bv[8] < x:bv[8] && x:bv[8] - lo:bv[8] "
			"< u:bv[8] && x:bv[8] < hi:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < hi:bv[8].",
			"lo:bv[8] + { 1 }:bv[8] < hi:bv[8].",
			"{ 1 }:bv[8] < u:bv[8]." });
	}
	SUBCASE("anchored below, taken above: every end") {
		fixture f = make("ex x (t:bv[8] < x:bv[8] && u:bv[8] < x:bv[8] "
			"- t:bv[8] && !(a:bv[8] < x:bv[8]) && !(b:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "t:bv[8] < a:bv[8].", "t:bv[8] < b:bv[8].",
			"u:bv[8] < a:bv[8] - t:bv[8].", "u:bv[8] < b:bv[8] - t:bv[8]." });
	}
	SUBCASE("anchored below, taken above, no upper: the terminal 1") {
		fixture f = make("ex x (t:bv[8] < x:bv[8] && u:bv[8] < x:bv[8] "
			"- t:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "t:bv[8] < { 255 }:bv[8].",
			"u:bv[8] < t:bv[8]'." });
	}
	SUBCASE("beside a literal of its direction that is not LOCAL") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("!(x" + w + " < l" + w + ") && !(r" + w + " < x" + w
				+ ") && !(b" + w + " < r" + w + " - x" + w + ") && u" + w
				+ " < max(x" + w + ", a" + w + ")", n);
		}
		fixture f = make("ex x (!(x:bv[8] < l:bv[8]) && !(r:bv[8] < x:bv[8]) "
			"&& !(b:bv[8] < r:bv[8] - x:bv[8]) "
			"&& u:bv[8] < max(x:bv[8], a:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(r:bv[8] < l:bv[8]).",
			"u:bv[8] < max(r:bv[8], a:bv[8])." });
	}
	SUBCASE("the offset window") {
		fixture f = make("ex x (!(x:bv[8] < lo:bv[8]) && !(d:bv[8] < x:bv[8] "
			"- lo:bv[8]) && x:bv[8] < hi:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < hi:bv[8]." });
	}
	SUBCASE("the pair rule's w ⊟ u ≤ d ∧ u ≤ w") {
		fixture f = make("ex u ex w (!(d:bv[8] < w:bv[8] - u:bv[8]) "
			"&& !(w:bv[8] < u:bv[8]) && w:bv[8] < c:bv[8] "
			"&& a:bv[8] < u:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "a:bv[8] < c:bv[8].",
			"a:bv[8] + { 1 }:bv[8] < c:bv[8]." });
	}
	SUBCASE("through the pair rule") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			auto w = [n](const std::string& v) {
				return v + ":bv[" + std::to_string(n) + "]"; };
			const std::string lo = "min(" + w("x") + ", " + w("y") + ")";
			const std::string hi = "max(" + w("x") + ", " + w("y") + ")";
			const std::string body = "!(" + w("d") + " < " + hi + " - " + lo
				+ ") && " + hi + " < " + w("c") + " && " + w("a") + " < " + lo;
			CAPTURE(body);
			const monotone_only only;
			fixture f = make(("ex x ex y (" + body + ").").c_str());
			bool unsafe = true;
			const std::optional<tref> r = all_pass(f, &unsafe);
			REQUIRE(r.has_value());
			for (tref v : f.P) CHECK(!ap::free_in<node_t>(*r, v));
			CHECK(!unsafe);
			CHECK(bv_equivalent(*r, brute_ex_xy(body, n)));
		}
	}
}

TEST_CASE("S28: declined") {
	SUBCASE("no bound on r: r ⊟ x has no direction") {
		check_no_monotone("!(r:bv[8] < x:bv[8] + { 1 }:bv[8]) "
			"&& !(b:bv[8] < r:bv[8] - x:bv[8])");
	}
}

} // TEST_SUITE

// --- STATIC RANGES and FOLD --------------------------------------------------------

namespace {

/// The literals @p lits joined by `&&`, the one at @p skip left out; `T`
/// when none is left.
std::string cube(const std::vector<std::string>& lits,
	std::optional<size_t> skip = std::nullopt)
{
	std::string r;
	for (size_t j = 0; j < lits.size(); ++j)
		if (j != skip) r += (r.empty() ? "" : " && ") + lits[j];
	return r.empty() ? "T" : r;
}

/// `∃x body`, or `∃x ∃y body` with @p two, as text.
std::string ex_block(const std::string& body, bool two) {
	return (two ? "ex x ex y (" : "ex x (") + body + ").";
}

/// The sibling no move but FOLD reads: `x × x = a`, or `x × y = a`.
std::string unreadable_sibling(size_t n, bool two) {
	const std::string w = ":bv[" + std::to_string(n) + "]";
	return "x" + w + " * " + (two ? "y" : "x") + w + " = a" + w;
}

/// The block quantified over @p body, over bv[n]: by brute force at a width
/// of at most 4, else as written.
tref exact(const std::string& body, size_t n, bool two) {
	if (n > 4) return parse(ex_block(body, two).c_str());
	return two ? brute_ex_xy(body, n) : brute_ex_x(body, n);
}

/// The conjuncts of @p r are those of the cube @p lits over bv[n] less its
/// literal @p drop, beside the unreadable sibling, node for node.
bool left_as(tref r, const std::vector<std::string>& lits, size_t drop,
	size_t n, bool two)
{
	const fixture less = make(ex_block(cube(lits, drop) + " && "
		+ unreadable_sibling(n, two), two).c_str());
	const trefs got = ap::isolate_detail::conjuncts_of<node_t>(r);
	return got.size() == less.conjuncts.size()
		&& std::ranges::all_of(less.conjuncts, [&got](tref m) {
			return std::ranges::any_of(got, [m](tref c) {
				return same(c, m); }); });
}

/// FOLD's path: beside the unreadable sibling, every other move off, the
/// ALL pass leaves the cube @p lits over bv[n] less its literal @p drop with
/// `x` kept, or with none `F`, and no unsafe move.
void check_fold_path(const std::vector<std::string>& lits,
	std::optional<size_t> drop, size_t n, bool two = false)
{
	const monotone_only only;
	fixture f = make(ex_block(cube(lits) + " && "
		+ unreadable_sibling(n, two), two).c_str());
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!unsafe);
	if (!drop) {
		CHECK(tau::get(*r).equals_F());
		return;
	}
	CHECK(ap::free_in<node_t>(*r, f.P[0]));
	CHECK(left_as(*r, lits, *drop, n, two));
}

/// FOLD decides the literal @p drop of the cube @p lits over bv[n] `T`, or
/// with none the cube `F`: brute force first, the cube equal to the cube
/// less @p drop, or to `F`; then FOLD's path.
void check_fold(const std::vector<std::string>& lits,
	std::optional<size_t> drop, size_t n, bool two = false)
{
	const std::string body = cube(lits);
	CAPTURE(body);
	CHECK(bv_equivalent(exact(body, n, two), drop
		? exact(cube(lits, drop), n, two) : tau::_F()));
	check_fold_path(lits, drop, n, two);
}

/// FOLD decides nothing in the cube @p lits over bv[n] beside the
/// unreadable sibling, every other move off: no move fires.
void check_no_fold(const std::vector<std::string>& lits, size_t n,
	bool two = false)
{
	const std::string body = cube(lits) + " && " + unreadable_sibling(n, two);
	CAPTURE(body);
	const monotone_only only;
	fixture f = make(ex_block(body, two).c_str());
	CHECK(!all_pass(f).has_value());
}

/// FOLD keeps the literal @p keep of the cube @p lits over bv[n]: beside
/// the unreadable sibling, every other move off, the ALL pass leaves
/// neither `F` nor the cube less it.
void check_fold_keeps(const std::vector<std::string>& lits, size_t keep,
	size_t n, bool two = false)
{
	CAPTURE(cube(lits));
	const monotone_only only;
	fixture f = make(ex_block(cube(lits) + " && "
		+ unreadable_sibling(n, two), two).c_str());
	const std::optional<tref> r = all_pass(f);
	if (!r) return;
	CHECK(!tau::get(*r).equals_F());
	CHECK(!left_as(*r, lits, keep, n, two));
}

/// Words over bv[n]: `w("x")` is `x:bv[n]`, `k(5)` the constant 5.
struct words {
	size_t n;
	std::string w(const std::string& v) const {
		return v + ":bv[" + std::to_string(n) + "]"; }
	std::string k(uint64_t v) const {
		return "{ " + std::to_string(v) + " }:bv[" + std::to_string(n) + "]";
	}
	std::string le(const std::string& l, const std::string& r) const {
		return "!(" + r + " < " + l + ")"; }
	std::string lt(const std::string& l, const std::string& r) const {
		return l + " < " + r; }
};

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: STATIC RANGES and FOLD") {

TEST_CASE("S29: FOLD against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const bool four = n == 4;
		const std::string x = b.w("x"), y = b.w("y");
		SUBCASE("a lattice literal no row of SIMPLIFY_ATOM takes") {
			check_fold({ "min(" + x + ", " + b.k(four ? 5 : 3) + ") < max("
				+ y + ", " + b.k(four ? 7 : 5) + ")" }, 0, n);
		}
		SUBCASE("bounds that cross: F") {
			check_fold({ b.le(x, b.k(3)), b.le(b.k(5), x) }, std::nullopt, n);
		}
		SUBCASE("of two upper bounds the looser drops") {
			check_fold({ b.le(x, b.k(four ? 5 : 3)),
				b.le(x, b.k(four ? 7 : 5)) }, 1, n);
		}
		SUBCASE("a shift and a remainder") {
			check_fold({ b.lt(x + " >> " + b.k(four ? 2 : 1), b.k(2)),
				b.le(x, b.k(four ? 7 : 3)) }, 0, n);
			check_fold({ b.lt(x + " % " + b.k(4), b.k(4)) }, 0, n);
		}
		SUBCASE("an equation on its difference, and its negation") {
			const std::string e = x + " + " + b.k(3) + " = " + b.k(1);
			check_fold({ e, b.le(x, b.k(5)) }, std::nullopt, n);
			check_fold({ "!(" + e + ")", b.le(x, b.k(5)) }, 0, n);
			// Pinned at `x = 5`, the difference is `{0}`: `T`.
			const std::string pin = x + " + " + b.k(four ? 3 : 1) + " = "
				+ b.k(four ? 8 : 6);
			const std::string at5[] = { b.le(b.k(5), x), b.le(x, b.k(5)) };
			check_fold({ pin, at5[0], at5[1] }, 0, n);
			check_fold({ "!(" + pin + ")", at5[0], at5[1] }, std::nullopt, n);
		}
		SUBCASE("two block variables") {
			check_fold({ b.le(x, y), b.le(b.k(four ? 9 : 5), x),
				b.le(y, b.k(four ? 5 : 3)) }, std::nullopt, n, true);
		}
		SUBCASE("the form rule with both signs") {
			// `x ⊟ 3` lies in one copy above `5`, not below `x ≤ 9` alone.
			const std::string d = b.lt(x + " - " + b.k(3), b.k(2));
			if (four) check_fold({ d, b.le(b.k(5), x), b.le(x, b.k(9)) },
				std::nullopt, n);
			else check_fold({ d, b.le(b.k(5), x) }, std::nullopt, n);
			check_no_fold({ d, b.le(x, b.k(four ? 9 : 6)) }, n);
			// The complement `x′`, `−x − 1`, above `F − hi`; a bound of its
			// own, read through a spelling, which the other implies.
			check_fold({ "!(" + x + "' < " + b.k(four ? 6 : 3) + ")",
				b.le(x, b.k(four ? 8 : 3)) }, 0, n);
		}
		SUBCASE("ends that are no constants") {
			const std::string t = b.w("t"), c = b.w("c");
			const std::string clamp = b.le(x, "min(" + t + ", "
				+ b.k(four ? 9 : 4) + ")");
			check_fold({ b.lt(x, b.k(four ? 12 : 6)), clamp }, 0, n);
			check_fold({ x + " + " + b.k(1) + " = " + b.k(0), b.lt(x, c) },
				std::nullopt, n);
			check_no_fold({ clamp }, n);
			check_no_fold({ b.lt(x, c) }, n);
		}
		SUBCASE("a literal that is its own only source stays") {
			check_no_fold({ b.le(x, b.k(5)) }, n);
		}
		SUBCASE("the shift row and a clamp's shift") {
			// `x ⊟ (x ≫ k)` holds at most `M ⊟ (M ≫ k)` under `x ≤ M`.
			const uint64_t m = four ? 9 : 5;
			for (uint64_t k : { uint64_t{1}, uint64_t{2} })
				check_fold({ b.le(x + " - (" + x + " >> " + b.k(k) + ") + (min("
					+ b.w("t") + ", " + b.k(m) + ") >> " + b.k(k) + ")", b.k(m)),
					b.le(x, b.k(m)) }, 0, n);
		}
	}
}

TEST_CASE("S29: of two equal bounds the first in content order drops") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const std::string x = b.w("x");
		const std::vector<std::string> lits = { b.le(x, b.k(5)),
			b.lt(x, b.k(6)) };
		fixture f = make(ex_block(cube(lits), false).c_str());
		REQUIRE(f.conjuncts.size() == 2);
		const bool first = subtree_less<node_t>{}(f.conjuncts[0],
			f.conjuncts[1]);
		// The conjuncts come in their own order: find which literal is which.
		const fixture one = make(ex_block(lits[0], false).c_str());
		const size_t le_at = same(f.conjuncts[0], one.conjuncts[0]) ? 0 : 1;
		check_fold(lits, (le_at == 0) == first ? 0 : 1, n);
	}
}

TEST_CASE("S29: the row terms' ranges against brute force") {
	// Each row's range is its term's least and largest value over the box,
	// enumerated here: `R < hi + 1` and `lo ≤ R` drop, `R < hi` and
	// `lo + 1 ≤ R` stay.
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const uint64_t F = (uint64_t{1} << n) - 1;
		const std::string x = b.w("x"), y = b.w("y");
		struct row {
			std::string term;
			std::function<uint64_t(uint64_t, uint64_t)> value;
		};
		auto monus = [](uint64_t s, uint64_t t) { return s > t ? s - t : 0; };
		const row rows[] = {
			{ x + " - min(" + x + ", " + y + ")", monus },
			{ "max(" + x + ", " + y + ") - " + y, monus },
			{ x + " - (" + x + " >> " + b.k(1) + ")",
				[](uint64_t s, uint64_t) { return s - (s >> 1); } },
			{ x + " + " + y + " - " + b.k(2) + " * min(" + x + ", " + y + ")",
				[monus](uint64_t s, uint64_t t) {
					return std::max(monus(s, t), monus(t, s)); } } };
		const std::array<uint64_t, 4> boxes[] = { { 1, 5, 2, 3 },
			{ 2, 6, 0, 4 }, { 0, 3, 4, F - 1 } };
		for (const row& r : rows) for (const auto& [lx, hx, ly, hy] : boxes) {
			std::vector<std::string> bounds;
			if (lx) bounds.push_back(b.le(b.k(lx), x));
			if (hx != F) bounds.push_back(b.le(x, b.k(hx)));
			if (ly) bounds.push_back(b.le(b.k(ly), y));
			if (hy != F) bounds.push_back(b.le(y, b.k(hy)));
			uint64_t lo = F, hi = 0;
			for (uint64_t s = lx; s <= hx; ++s)
				for (uint64_t t = ly; t <= hy; ++t) {
					lo = std::min(lo, r.value(s, t));
					hi = std::max(hi, r.value(s, t));
				}
			auto with = [&bounds](const std::string& lit) {
				std::vector<std::string> v{ lit };
				v.insert(v.end(), bounds.begin(), bounds.end());
				return v;
			};
			if (hi < F)
				check_fold_path(with(b.lt(r.term, b.k(hi + 1))), 0, n, true);
			if (lo > 0) check_fold_path(with(b.le(b.k(lo), r.term)), 0, n, true);
			// A term constant over the box has no value to keep them at.
			if (lo == hi) continue;
			check_fold_keeps(with(b.lt(r.term, b.k(hi))), 0, n, true);
			check_fold_keeps(with(b.le(b.k(lo + 1), r.term)), 0, n, true);
		}
	}
}

TEST_CASE("S29: a sum below 2ⁿ, and one past it") {
	const words b{ 8 };
	const std::string x = b.w("x"), y = b.w("y");
	const std::string sum = b.lt(x + " + " + y, b.k(20));
	check_fold({ sum, b.le(x, b.k(5)), b.le(y, b.k(5)) }, 0, 8, true);
	check_no_fold({ sum, b.le(x, b.k(200)), b.le(y, b.k(200)) }, 8, true);
}

TEST_CASE("S29: a source a move builds") {
	// FM on `x` leaves `y ≤ 5`, and the next round folds the sum.
	const monotone_only only;
	fixture f = make("ex x ex y (!(x:bv[8] < y:bv[8]) && !({ 5 }:bv[8] "
		"< x:bv[8]) && y:bv[8] + { 10 }:bv[8] < { 20 }:bv[8] "
		"&& y:bv[8] * y:bv[8] = a:bv[8]).");
	const auto iso = isolate(f);
	REQUIRE(iso.X.size() == 1);
	CHECK(same(iso.X[0], f.P[1]));
	CHECK(tau::get(iso.indep).equals_T());
	check_against_source(isolated(iso), f);
	// What is left: `y`'s product as it entered and FM's `y ≤ 5`.
	REQUIRE(iso.conjuncts.size() == 2);
	const auto at = std::ranges::find_if(f.conjuncts, [](tref m) {
		return holds(m, tau::bf_mul); });
	REQUIRE(at != f.conjuncts.end());
	const tref product = *at;
	const bool first = same(iso.conjuncts[0], product);
	CHECK((first || same(iso.conjuncts[1], product)));
	CHECK(bv_equivalent(iso.conjuncts[first ? 1 : 0], tau::build_wff_neg(
		tau::build_bf_lt(k8(5), tau::get_typed(tau::bf, f.P[1], bv8)))));
}

TEST_CASE("S29: the anchor of a LOCAL literal folds away") {
	// Under `5 ≤ x` the anchor `min(t, 3) ≤ x` folds, and LOCAL BY RANGE
	// keeps the direction of `x ⊟ min(t, 3)` from `5 ≤ x`.
	const std::string body = "!(x:bv[4] < { 5 }:bv[4]) "
		"&& !(x:bv[4] < min(t:bv[4], { 3 }:bv[4])) "
		"&& u:bv[4] < x:bv[4] - min(t:bv[4], { 3 }:bv[4]) "
		"&& !(a:bv[4] < x:bv[4])";
	fixture f4 = make(ex_x(body).c_str());
	const auto iso4 = isolate(f4);
	check_eliminated(iso4, f4);
	CHECK(bv_equivalent(isolated(iso4), brute_ex_x(body, 4)));
	fixture f = make("ex x (!(x:bv[8] < { 5 }:bv[8]) "
		"&& !(x:bv[8] < min(t:bv[8], { 3 }:bv[8])) "
		"&& u:bv[8] < x:bv[8] - min(t:bv[8], { 3 }:bv[8]) "
		"&& !(a:bv[8] < x:bv[8])).");
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	check_atoms(iso.indep, { "!(a:bv[8] < { 5 }:bv[8]).",
		"u:bv[8] < a:bv[8] - min(t:bv[8], { 3 }:bv[8])." });
}

} // TEST_SUITE

// --- THE MONOTONE MOVE: LOCAL BY RANGE ---------------------------------------------

namespace {

/// The literal over the sum @p s, increasing in `x` when @p inc, that is
/// DOWN when @p down: `s` against `u`, on the left of `<` or on the right,
/// negated with @p neg.
std::string sum_literal(const words& b, const std::string& s, bool inc,
	bool down, bool neg)
{
	const std::string u = b.w("u");
	const bool left = inc == down;
	if (neg) return "!(" + (left ? b.lt(u, s) : b.lt(s, u)) + ")";
	return left ? b.lt(s, u) : b.lt(u, s);
}

/// A literal of the direction @p down under an operator the sum does not
/// use, so that RANGE RENAME does not take `x`: the complement, or with
/// @p complement `min` and `max`.
std::string companion(const words& b, bool down, bool complement) {
	const std::string x = b.w("x"), v = b.w("v");
	if (complement) return down ? b.lt("min(" + x + ", " + b.w("b") + ")", v)
		: b.lt(v, "max(" + x + ", " + b.w("b") + ")");
	return down ? b.lt(v, x + "'") : b.lt(x + "'", v);
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: THE MONOTONE MOVE, LOCAL BY RANGE") {

TEST_CASE("S30: LOCAL BY RANGE against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const uint64_t N = uint64_t{1} << n, H = N / 2, Q = N / 4;
		const std::string x = b.w("x"), t = b.w("t");
		const std::string clamp_q = "min(" + b.w("r") + ", " + b.k(Q) + ")";
		auto le_min = [&](uint64_t k) { return b.le(x, "min(" + t + ", "
			+ b.k(k) + ")"); };
		auto max_le = [&](uint64_t k) { return b.le("max(" + t + ", "
			+ b.k(k) + ")", x); };
		// A certified sum: its trend, its anchors (empty when it has a
		// direction on the whole line) and whether `T` holds `x′`.
		struct sum {
			std::string s;
			bool inc;
			std::string below, above;
			bool complement = false;
		};
		const sum sums[] = {
			// No anchor: `c × T` and its rest lie in one copy.
			{ "(" + x + " >> " + b.k(1) + ") + " + clamp_q, true, "", "" },
			{ b.k(2) + " * (" + x + " >> " + b.k(1) + ") + " + b.k(1), true,
				"", "" },
			{ "(" + x + "' >> " + b.k(1) + ") + " + clamp_q, false, "", "",
				true },
			// Anchored above, a constant end and one that is none.
			{ "min(" + x + ", " + b.w("a") + ") + " + clamp_q, true, "",
				b.le(x, b.k(H)) },
			{ "min(" + x + ", " + b.w("a") + ") + " + clamp_q, true, "",
				le_min(H) },
			{ b.k(3) + " * " + x + " + " + b.k(1), true, "", b.le(x, b.k(Q)) },
			{ b.k(H) + " - " + x, false, "", le_min(H) },
			{ b.k(H) + " - " + b.k(2) + " * min(" + x + ", " + b.w("a") + ")",
				false, "", b.le(x, b.k(Q)) },
			// Anchored below.
			{ b.k(3) + " * " + x + " + " + b.k(1), true, b.le(b.k(N - Q), x),
				"" },
			{ "min(" + b.w("r") + ", " + b.k(H) + ") - " + x, false,
				max_le(H + 1), "" },
			{ "min(" + x + "', " + b.w("a") + ") + " + clamp_q, false,
				b.le(b.k(Q), x), "", true },
			{ b.k(2) + " * (" + x + "' >> " + b.k(1) + ") + " + clamp_q, false,
				max_le(H), "", true },
			// Anchored on both sides.
			{ b.k(3) + " * " + x + " + " + b.k(1), true,
				b.le(b.k(H - Q / 2), x), le_min(H) } };
		const std::string lowers[] = { b.lt(b.w("lo"), x),
			"!(" + x + " < " + b.w("l2") + ")" };
		const std::string uppers[] = { b.lt(x, b.w("hi")),
			"!(" + b.w("h2") + " < " + x + ")" };
		bool neg = false;
		for (const sum& c : sums) {
			auto check = [&](bool down, const std::vector<std::string>& bounds)
			{
				std::string body = sum_literal(b, c.s, c.inc, down, neg) + " && "
					+ companion(b, down, c.complement);
				for (const std::string& m : bounds)
					if (!m.empty()) body += " && " + m;
				neg = !neg;
				check_monotone(body, n);
			};
			if (c.below.empty() && c.above.empty()) {
				check(true, { lowers[0], uppers[0] });
				check(false, { lowers[1], uppers[0], uppers[1] });
				continue;
			}
			if (!c.below.empty() && !c.above.empty()) {
				check(true, { c.below, c.above });
				check(false, { c.below, c.above });
				continue;
			}
			// Taken at the anchoring bound, the one bound on its side; then
			// at every end of the other side.
			const bool below = !c.below.empty();
			const std::string& anchor = below ? c.below : c.above;
			const std::string* other = below ? uppers : lowers;
			check(below, { anchor, other[0] });
			check(!below, { anchor, other[0], other[1] });
		}
	}
}

TEST_CASE("S30: what is written") {
	SUBCASE("a clamp beside a range term and a constant upper bound") {
		fixture f = make("ex x (min(x:bv[8], t:bv[8]) + min(r:bv[8], "
			"{ 10 }:bv[8]) < u:bv[8] && (x:bv[8] >> { 1 }:bv[8]) < v:bv[8] "
			"&& !({ 100 }:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "min(r:bv[8], { 10 }:bv[8]) < u:bv[8].",
			"!(v:bv[8] = { 0 }:bv[8])." });
	}
	SUBCASE("a decreasing sum anchored below by an end that is no constant") {
		fixture f = make("ex x (!(x:bv[8] < max(t:bv[8], { 128 }:bv[8])) "
			"&& u:bv[8] < min(r:bv[8], { 100 }:bv[8]) - x:bv[8] "
			"&& min(x:bv[8], b:bv[8]) < v:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "u:bv[8] < min(r:bv[8], { 100 }:bv[8]) "
				"- max(t:bv[8], { 128 }:bv[8]).",
			"min(max(t:bv[8], { 128 }:bv[8]), b:bv[8]) < v:bv[8]." });
	}
	SUBCASE("a decreasing atom, taken at every upper end") {
		fixture f = make("ex x (!(x:bv[8] < { 64 }:bv[8]) "
			"&& min(x:bv[8]', a:bv[8]) + min(r:bv[8], { 32 }:bv[8]) < u:bv[8] "
			"&& v:bv[8] < max(x:bv[8], b:bv[8]) && !(c:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(c:bv[8] < { 64 }:bv[8]).",
			"min(c:bv[8]', a:bv[8]) + min(r:bv[8], { 32 }:bv[8]) < u:bv[8].",
			"v:bv[8] < max(c:bv[8], b:bv[8])." });
	}
}

TEST_CASE("S30: the census shape A1 S") {
	// FOLD drops `¬(3 × b ⊞ 5 < 4)`, which `b ≤ 2` implies. `3 × b ⊞ 5`
	// lies in one copy under `b ≤ 2`, so THE MONOTONE MOVE takes `b` at `0`
	// ahead of ANCHORED ENDS and ENUMERATE, either knob on or off.
	const char* src = "ex b (!(hi:bv[8] < b:bv[8] * { 3 }:bv[8] "
		"+ { 5 }:bv[8]) && !({ 2 }:bv[8] < b:bv[8]) "
		"&& !(b:bv[8] * { 3 }:bv[8] + { 5 }:bv[8] < { 4 }:bv[8])).";
	fixture f = make(src);
	const tref expected = parse("!(hi:bv[8] < { 5 }:bv[8]).");
	{
		const knob_guard off(ap::enum_max, 0);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::wff_or));
		CHECK(bv_equivalent(isolated(iso), expected));
	}
	const knob_guard no_anchored(ap::window_fm_atoms_max, 0);
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	CHECK(bv_equivalent(isolated(iso), expected));
	const knob_guard off(ap::enum_max, 0);
	const auto moved = isolate(f);
	check_eliminated(moved, f);
	CHECK(ap::isolate_detail::conjuncts_of<node_t>(moved.indep).size() == 1);
	CHECK(bv_equivalent(moved.indep, expected));
}

TEST_CASE("S30: a merged pair of non-constant length, split") {
	// `x ⊞ 3` lies in one copy under `x < 5`: THE MONOTONE MOVE takes `x` at
	// `4`, ahead of ANCHORED ENDS and with the pair atoms off alike.
	const char* src = "ex x (t:bv[8] < x:bv[8] && x:bv[8] < { 5 }:bv[8] "
		"&& u:bv[8] < x:bv[8] + { 3 }:bv[8]).";
	fixture f = make(src);
	auto check_written = [&f]() {
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		const trefs got = ap::isolate_detail::conjuncts_of<node_t>(iso.indep);
		CHECK(got.size() == 3);
		for (const char* atom : { "t:bv[8] < { 5 }:bv[8].",
			"t:bv[8] + { 1 }:bv[8] < { 5 }:bv[8].", "u:bv[8] < { 7 }:bv[8]." })
		{
			CAPTURE(atom);
			CHECK(std::ranges::any_of(got, [atom](tref m) {
				return bv_equivalent(m, parse(atom)); }));
		}
	};
	{
		const knob_guard no_enum(ap::enum_max, 0);
		check_written();
	}
	const knob_guard off(ap::window_fm_atoms_max, 0);
	check_written();
}

TEST_CASE("S30: declined") {
	// Each companion is a complement under an operator, in the polarity
	// SPLIT MIN/MAX leaves whole: `x′` alone is a bound, read through a
	// spelling.
	SUBCASE("no certificate: the rest a bare outer word") {
		check_no_monotone("u:bv[8] < min(x:bv[8], a:bv[8]) + r:bv[8] "
			"&& max(x:bv[8], a:bv[8])' < v:bv[8] "
			"&& !({ 100 }:bv[8] < x:bv[8])");
	}
	SUBCASE("the two directions together") {
		check_no_monotone("u:bv[8] < min(x:bv[8], a:bv[8]) + min(r:bv[8], "
			"{ 64 }:bv[8]) && v:bv[8] < min(x:bv[8], b:bv[8])' "
			"&& !({ 128 }:bv[8] < x:bv[8])");
	}
	SUBCASE("the coefficient 2ⁿ⁻¹") {
		// The monus row reads `128 × min(m, x) ⊞ 128 × m`, `m = min(r, 1)`,
		// as `128 × (m ∸ x)`, which falls as `x` grows.
		check_no_monotone("{ 128 }:bv[8] * min(min(r:bv[8], { 1 }:bv[8]), "
			"x:bv[8]) + { 128 }:bv[8] * min(r:bv[8], { 1 }:bv[8]) < u:bv[8] "
			"&& v:bv[8] < min(x:bv[8], a:bv[8])'");
	}
}

} // TEST_SUITE

// --- SPLIT MIN/MAX: THE LIFT ROW ---------------------------------------------------

namespace {

/// Does a `min` or `max` of @p r hold @p x?
bool lattice_holds(tref r, tref x) {
	return tau::get(r).find_top([x](tref m) {
		const tau& t = tau::get(m);
		return (t.is(tau::bf_min) || t.is(tau::bf_max))
			&& ap::free_in<node_t>(m, x);
	}) != nullptr;
}

/// `ex x (body && x × x = a)` over bv[n]: the sibling keeps `x`, so that
/// with the arc moves, WINDOW FM's family and ENUMERATE off only FOLD and
/// SPLIT MIN/MAX move.
fixture lift_fixture(const std::string& body, size_t n) {
	return make(ex_x(body + " && " + unreadable_sibling(n, false)).c_str());
}

/// THE LIFT ROW splits the first literal of @p body over bv[n]: no `min` or
/// `max` holds `x` after the ALL pass, no unsafe move, and the pass's
/// formula agrees with the cube on every assignment, `x` free.
void check_lift(const std::string& body, size_t n) {
	CAPTURE(body);
	const monotone_only only;
	fixture f = lift_fixture(body, n);
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!unsafe);
	CHECK(!lattice_holds(*r, f.P[0]));
	CHECK(bv_equivalent(*r, ap::simplified_and_join<node_t>(f.conjuncts)));
}

/// THE LIFT ROW declines the first literal of @p body over bv[n]: the ALL
/// pass moves nothing.
void check_no_lift(const std::string& body, size_t n) {
	CAPTURE(body);
	const monotone_only only;
	fixture f = lift_fixture(body, n);
	CHECK(!all_pass(f).has_value());
}

/// The conjuncts of @p r, one for one equivalent to @p atoms, read under
/// @p binders as a fixture reads its block, so that a variable of the block
/// names the same node.
void check_atoms_under(tref r, const std::string& binders,
	const std::vector<std::string>& atoms)
{
	const fixture want = make((binders + " (" + cube(atoms) + ").").c_str());
	const trefs got = ap::isolate_detail::conjuncts_of<node_t>(r);
	CHECK(got.size() == want.conjuncts.size());
	for (tref w : want.conjuncts)
		CHECK(std::ranges::any_of(got, [w](tref m) {
			return bv_equivalent(m, w); }));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: SPLIT MIN/MAX's lift row") {

TEST_CASE("S31: THE LIFT ROW against the oracle at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const uint64_t N = uint64_t{1} << n, H = N / 2, Q = N / 4;
		const std::string x = b.w("x"), u = b.w("u");
		auto clamp = [&b](const char* op, const char* v, uint64_t k) {
			return std::string(op) + "(" + b.w(v) + ", " + b.k(k) + ")"; };
		const std::string a1 = clamp("min", "t", Q), r1 = clamp("min", "r", Q);
		const std::string r2 = clamp("max", "r", H);
		const std::string a3 = clamp("min", "t", 1);
		const std::string r3 = clamp("min", "r", H - 1);
		auto mu = [&x](const char* op, const std::string& t) {
			return std::string(op) + "(" + x + ", " + t + ")"; };
		auto no = [](const std::string& l) { return "!(" + l + ")"; };
		const std::string to_q = " && " + b.le(x, b.k(Q));
		const std::string to_1 = " && " + b.le(x, b.k(1));
		for (const std::string& body : {
			// (c, R) = (1, r)
			b.lt(u, mu("min", a1) + " + " + r1) + to_q,
			no(b.lt(mu("min", a1) + " + " + r1, u)) + to_q,
			b.lt(mu("max", a1) + " + " + r1, u) + to_q,
			no(b.lt(u, mu("max", a1) + " + " + r1)) + to_q,
			// (c, 0)
			b.lt(u, b.k(3) + " * " + mu("min", a1)) + to_q,
			b.lt(b.k(3) + " * " + mu("max", a1), u) + to_q,
			// (−1, r) and (−2, r)
			b.lt(r2 + " - " + mu("min", a1), u) + to_q,
			b.lt(u, r2 + " - " + mu("max", a1)) + to_q,
			no(b.lt(u, r2 + " - " + mu("min", a1))) + to_q,
			b.lt(r2 + " - " + b.k(2) + " * " + mu("min", a1), u) + to_q,
			// c × max(s, t) ⊞ r
			b.lt(b.k(2) + " * " + mu("max", a3) + " + " + r1, u) + to_1,
			// c = 2ⁿ⁻¹, its own negative
			b.lt(u, b.k(H) + " * " + mu("min", a3) + " + " + r3) + to_1,
			b.lt(b.k(H) + " * " + mu("max", a3) + " + " + r3, u) + to_1,
			no(b.lt(b.k(H) + " * " + mu("min", a3) + " + " + r3, u)) + to_1 })
				check_lift(body, n);
		for (const std::string& body : {
			// a bare outer word in the rest, or in an arm
			b.lt(u, mu("min", a1) + " + " + b.w("r")) + to_q,
			b.lt(mu("max", b.w("t")) + " + " + r1, u) + to_q,
			// `x` without a bound
			b.lt(mu("max", a1) + " + " + r1, u),
			// the arm forms past one copy of `[0, 2ⁿ)`
			b.lt(u, b.k(3) + " * " + mu("min", a1) + " + " + r1) + to_q,
			b.lt(u, b.k(H) + " * " + mu("min", a1)) + to_q,
			// a static value whose arms have none: `min(x, Q) ⊞ min(r, Q)`
			b.lt(u, mu("min", b.k(Q)) + " + " + r1),
			// the other polarity
			b.lt(mu("min", a1) + " + " + r1, u) + to_q,
			b.lt(u, mu("max", a1) + " + " + r1) + to_q })
				check_no_lift(body, n);
	}
}

TEST_CASE("S31: the cap") {
	// Two lattice summands: each half of the first lift is again a row.
	const std::string body = "!(min(x:bv[8], min(p:bv[8], { 16 }:bv[8])) "
		"+ min(x:bv[8], min(q:bv[8], { 16 }:bv[8])) < u:bv[8]) "
		"&& !({ 16 }:bv[8] < x:bv[8])";
	check_lift(body, 8);
	const monotone_only only;
	fixture f = lift_fixture(body, 8);
	const std::optional<tref> r = all_pass(f);
	REQUIRE(r.has_value());
	check_atoms_under(*r, "ex x", { "!({ 16 }:bv[8] < x:bv[8])",
		"x:bv[8] * x:bv[8] = a:bv[8]", "!({ 2 }:bv[8] * x:bv[8] < u:bv[8])",
		"!(x:bv[8] + min(p:bv[8], { 16 }:bv[8]) < u:bv[8])",
		"!(x:bv[8] + min(q:bv[8], { 16 }:bv[8]) < u:bv[8])",
		"!(min(p:bv[8], { 16 }:bv[8]) + min(q:bv[8], { 16 }:bv[8]) "
			"< u:bv[8])" });
	// Four halves past the knob, and no plain row: the literal stays.
	for (size_t k : { size_t{0}, size_t{2}, size_t{3} }) {
		CAPTURE(k);
		const knob_guard cap(ap::lift_arms_max, k);
		CHECK(!all_pass(f).has_value());
	}
}

TEST_CASE("S31: a chain goes level by level") {
	const std::string body = "u:bv[8] < min(min(x:bv[8], min(p:bv[8], "
		"{ 16 }:bv[8])), min(q:bv[8], { 16 }:bv[8])) + { 1 }:bv[8] "
		"&& !({ 16 }:bv[8] < x:bv[8])";
	check_lift(body, 8);
	const monotone_only only;
	fixture f = lift_fixture(body, 8);
	const std::optional<tref> r = all_pass(f);
	REQUIRE(r.has_value());
	check_atoms_under(*r, "ex x", { "!({ 16 }:bv[8] < x:bv[8])",
		"x:bv[8] * x:bv[8] = a:bv[8]", "u:bv[8] < x:bv[8] + { 1 }:bv[8]",
		"u:bv[8] < min(p:bv[8], { 16 }:bv[8]) + { 1 }:bv[8]",
		"u:bv[8] < min(q:bv[8], { 16 }:bv[8]) + { 1 }:bv[8]" });
}

TEST_CASE("S31: the strict pair") {
	// RANGE RENAME stands back for the split, which leaves `y ⊞ 1 < u`,
	// `min(b, 5) ⊞ 1 < u` and `y < 9`; THE MONOTONE MOVE takes `y` at `0`,
	// `y ⊞ 1` lying in one copy under `y < 9`.
	fixture f = make("ex y (max(y:bv[8], min(b:bv[8], { 5 }:bv[8])) "
		"+ { 1 }:bv[8] < u:bv[8] && y:bv[8] < { 9 }:bv[8]).");
	const std::initializer_list<const char*> split = { "!(u:bv[8] < { 2 }:bv[8]).",
		"min(b:bv[8], { 5 }:bv[8]) + { 1 }:bv[8] < u:bv[8]." };
	{
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, split);
	}
	{
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, split);
	}
	// Past the cap the split takes nothing, and the rename goes first.
	const knob_guard cap(ap::lift_arms_max, 1);
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	check_atoms(iso.indep, { "min(b:bv[8], { 5 }:bv[8]) + { 1 }:bv[8] "
		"< u:bv[8]." });
}

TEST_CASE("S31: left whole") {
	SUBCASE("a monus is THE MONOTONE MOVE's") {
		// `x` at 5 and `t ≤ 5` certify `x ⊟ min(x, t)`, yet it is not lifted.
		const std::string body = "x:bv[8] - min(x:bv[8], min(t:bv[8], "
			"{ 5 }:bv[8])) < u:bv[8] && !(x:bv[8] < { 5 }:bv[8]) "
			"&& !({ 5 }:bv[8] < x:bv[8])";
		check_no_lift(body, 8);
		fixture f = make(ex_x(body).c_str());
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 5 }:bv[8] - min(t:bv[8], { 5 }:bv[8]) "
			"< u:bv[8]." });
	}
	SUBCASE("an equation, the reference shape beside a bound, reaches SOLVE") {
		// SOLVE is unsafe here. With TEST POINTS off `b` stays, and the
		// transaction rolls the pass back; with it `b` leaves too, and the
		// part ends fully pure.
		fixture f = make("ex b ex s (s:bv[8] = min(b:bv[8] + r:bv[8] "
			"* q:bv[8], c:bv[8]) && b:bv[8] < { 9 }:bv[8] "
			"&& s:bv[8] < d:bv[8]).");
		bool unsafe = false;
		{
			const knob_guard off(ap::test_points_max, 0);
			const std::optional<tref> r = all_pass(f, &unsafe);
			REQUIRE(r.has_value());
			CHECK(unsafe);
			check_atoms_under(*r, "ex b ex s", { "min(b:bv[8] + r:bv[8] "
				"* q:bv[8], c:bv[8]) < d:bv[8]", "b:bv[8] < { 9 }:bv[8]" });
		}
		unsafe = false;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(unsafe);
		check_eliminated(isolate(f), f);
	}
	SUBCASE("a copy outside every row: RANGE RENAME first") {
		fixture f = make("ex y (max(y:bv[8], min(b:bv[8], { 5 }:bv[8])) "
			"+ { 1 }:bv[8] < u:bv[8] && y:bv[8] < { 9 }:bv[8] "
			"&& max(y:bv[8], min(b:bv[8], { 5 }:bv[8])) * z:bv[8] "
			"= w:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, f.P));
		CHECK(tau::get(iso.indep).equals_T());
		check_atoms_under(ap::simplified_and_join<node_t>(iso.conjuncts),
			"ex y", { "y:bv[8] + { 1 }:bv[8] < u:bv[8]",
			"y:bv[8] * z:bv[8] = w:bv[8]",
			"!(y:bv[8] < min(b:bv[8], { 5 }:bv[8]))",
			"!(max({ 8 }:bv[8], min(b:bv[8], { 5 }:bv[8])) < y:bv[8])" });
		check_against_source(isolated(iso), f);
	}
	SUBCASE("the strict pair over an outer word: no range for its arm") {
		check_no_lift("max(x:bv[8], b:bv[8]) + { 1 }:bv[8] < u:bv[8] "
			"&& x:bv[8] < c:bv[8]", 8);
		// The same literal from FM on `x`; `y` leaves by another move.
		fixture f = make("ex x ex y (max(y:bv[8], b:bv[8]) < x:bv[8] "
			"&& x:bv[8] < u:bv[8] && y:bv[8] < c:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "b:bv[8] + { 1 }:bv[8] < u:bv[8].",
			"b:bv[8] < u:bv[8].", "!(c:bv[8] = { 0 }:bv[8])." });
	}
}

} // TEST_SUITE

// --- WINDOW FM WITH MIN/MAX SIDES --------------------------------------------------

namespace {

/// @p r is a disjunction whose disjuncts are, one for one, conjunctions of
/// atoms equivalent to those of @p want.
void check_disjuncts(tref r,
	const std::vector<std::vector<const char*>>& want)
{
	CHECK(is_child<node_t>(r, tau::wff_or));
	const trefs got = ap::members<node_t>(r);
	CHECK(got.size() == want.size());
	for (const std::vector<const char*>& w : want) {
		CAPTURE(w.front());
		trefs atoms;
		for (const char* a : w) atoms.push_back(parse(a));
		CHECK(std::ranges::any_of(got, [&atoms](tref d) {
			const trefs cs = ap::isolate_detail::conjuncts_of<node_t>(d);
			return cs.size() == atoms.size()
				&& std::ranges::all_of(atoms, [&cs](tref a) {
					return std::ranges::any_of(cs, [a](tref m) {
						return bv_equivalent(m, a); }); });
		}));
	}
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: WINDOW FM with min/max sides") {

TEST_CASE("S32: a constant operand folds into one constant window") {
	// The window `x ≤ min(5, 3)`, or `x ≤ 5` beside arcs on `min(x, 3)`,
	// which RANGE RENAME maps through the bound: either way `x ≤ 3`.
	const std::string x = "x:bv[4]", m = "min(x:bv[4], { 3 }:bv[4])";
	auto check_window = [&](const std::function<std::string(
		const std::string&)>& arcs, std::initializer_list<const char*> written)
	{
		for (const std::string& body : {
			"!(min({ 5 }:bv[4], { 3 }:bv[4]) < " + x + ") && " + arcs(x),
			"!({ 5 }:bv[4] < " + x + ") && " + arcs(m) })
		{
			CAPTURE(body);
			const auto iso = disjunctions_off(body);
			REQUIRE(conjunctive(iso));
			CHECK(bv_equivalent(isolated(*iso), brute_ex_x(body, 4)));
			check_atoms(iso->indep, written);
		}
	};
	SUBCASE("unit arcs: WINDOW FM") {
		check_window([](const std::string& g) {
			return "!({ 2 }:bv[4] < " + g + " + a:bv[4]) "
				"&& !({ 1 }:bv[4] < " + g + " + b:bv[4])"; },
			{ "a:bv[4] - b:bv[4] + { 1 }:bv[4] < { 4 }:bv[4].",
				"a:bv[4] + { 3 }:bv[4] < { 6 }:bv[4].",
				"b:bv[4] + { 3 }:bv[4] < { 5 }:bv[4]." });
	}
	SUBCASE("a scaled arc: WINDOW FM") {
		// `3·3 + 5 = 2ⁿ − 2`: the arcs miss at `t = 6` alone.
		check_window([](const std::string& g) {
			return "!({ 5 }:bv[4] < " + g + " * { 3 }:bv[4] + t:bv[4])"; },
			{ "!(t:bv[4] = { 6 }:bv[4])." });
	}
	SUBCASE("two arcs that always meet: T") {
		check_window([](const std::string& g) {
			return "!({ 7 }:bv[4] < " + g + " * { 3 }:bv[4] + t:bv[4])"; }, {});
	}
}

TEST_CASE("S32: the symbolic window, unit and LAST: TEST POINTS") {
	// `∀w ≤ 5. ¬(9 < min(w, t) ⊞ r)` arrives as its cube, which RANGE RENAME
	// maps to `w ≤ 5 ∧ w ≤ t ∧ 9 < w ⊞ r`; TEST POINTS writes `9 < r ∨ (s ≤ 5 ∧
	// s ≤ t)`, `s = 10 ⊟ r`.
	const std::string cube = "!({ 5 }:bv[4] < w:bv[4]) "
		"&& !(t:bv[4] < w:bv[4]) && { 9 }:bv[4] < w:bv[4] + r:bv[4]";
	const tref expected = parse("{ 9 }:bv[4] < r:bv[4] "
		"|| (!({ 5 }:bv[4] < { 10 }:bv[4] - r:bv[4]) "
		"&& !(t:bv[4] < { 10 }:bv[4] - r:bv[4])).");
	CHECK(bv_equivalent(parse((brute_text(cube, 4, "w") + ".").c_str()),
		expected));
	for (const std::string& body : { cube, std::string("!({ 5 }:bv[4] "
		"< w:bv[4]) && { 9 }:bv[4] < min(w:bv[4], t:bv[4]) + r:bv[4]") })
	{
		CAPTURE(body);
		fixture f = make(("ex w (" + body + ").").c_str());
		const auto iso = isolate(f);
		CHECK(iso.X.empty());
		CHECK(iso.conjuncts.empty());
		check_disjuncts(iso.indep, { { "{ 9 }:bv[4] < r:bv[4]." },
			{ "!({ 5 }:bv[4] < { 10 }:bv[4] - r:bv[4]).",
				"!(t:bv[4] < { 10 }:bv[4] - r:bv[4])." } });
		const knob_guard off(ap::test_points_max, 0);
		const auto kept = ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
		CHECK((!kept || kept_in(*kept, f.P[0])));
	}
	SUBCASE("under ∀, through the driver") {
		const tref phi = parse("all w ({ 5 }:bv[4] < w:bv[4] "
			"|| !({ 9 }:bv[4] < min(w:bv[4], t:bv[4]) + r:bv[4])).");
		const tref got = ap::anti_prenex<node_t>(phi).value();
		CHECK(binder_count(got) == 0);
		CHECK(bv_equivalent(got, tau::build_wff_neg(expected)));
		CHECK(invariant_4(got));
	}
}

TEST_CASE("S32: the symbolic window declines") {
	// a coefficient other than ±1
	check_declined("ex w (!({ 5 }:bv[4] < w:bv[4]) && !(t:bv[4] < w:bv[4]) "
		"&& { 9 }:bv[4] < w:bv[4] * { 3 }:bv[4] + r:bv[4]).");
	// `w` not LAST: `y` stays under its product
	check_declined("ex w ex y (!({ 5 }:bv[4] < w:bv[4]) "
		"&& !(t:bv[4] < w:bv[4]) && { 9 }:bv[4] < w:bv[4] + y:bv[4] "
		"&& y:bv[4] * y:bv[4] = e:bv[4]).");
}

TEST_CASE("S32: a lattice term in a sum, its conjunctive half") {
	// `t ≫ 6` and `min(r, 1)` have ranges: THE LIFT ROW splits the literal,
	// and THE MONOTONE MOVE takes `x` at `3` out of `¬(2 × x ⊞ min(r, 1) < 5)`.
	const std::string body = "!({ 2 }:bv[8] * min(x:bv[8], t:bv[8] "
		">> { 6 }:bv[8]) + min(r:bv[8], { 1 }:bv[8]) < { 5 }:bv[8]) "
		"&& !({ 3 }:bv[8] < x:bv[8])";
	check_lift(body, 8);
	fixture f = make(ex_x(body).c_str());
	const auto iso = monotone_isolate(f);
	check_eliminated(iso, f);
	const char* const half = "!({ 2 }:bv[8] * (t:bv[8] >> { 6 }:bv[8]) "
		"+ min(r:bv[8], { 1 }:bv[8]) < { 5 }:bv[8]).";
	check_atoms(iso.indep, { half,
		"!(min(r:bv[8], { 1 }:bv[8]) + { 6 }:bv[8] < { 5 }:bv[8])." });
	CHECK(bv_equivalent(iso.indep, parse(half)));
}

TEST_CASE("S32: THE LIFT ROW declines, another move takes x") {
	SUBCASE("a bare outer word under the lattice term: THE MONOTONE MOVE") {
		// `min(x, t)` lies in `[0, 3]` under `x ≤ 3`: LOCAL BY RANGE gives
		// the sum a direction, and the move takes `x` at `3`.
		const std::string body = "!({ 2 }:bv[8] * min(x:bv[8], t:bv[8]) "
			"+ min(r:bv[8], { 1 }:bv[8]) < { 5 }:bv[8]) "
			"&& !({ 3 }:bv[8] < x:bv[8])";
		check_no_lift(body, 8);
		fixture f = make(ex_x(body).c_str());
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!({ 2 }:bv[8] * min({ 3 }:bv[8], t:bv[8]) "
			"+ min(r:bv[8], { 1 }:bv[8]) < { 5 }:bv[8])." });
	}
	SUBCASE("a bare outer word in the rest: RANGE RENAME, then ENUMERATE") {
		const std::string body = "!({ 2 }:bv[8] * min(x:bv[8], t:bv[8] "
			">> { 6 }:bv[8]) + r:bv[8] < { 5 }:bv[8]) "
			"&& !({ 3 }:bv[8] < x:bv[8])";
		check_no_lift(body, 8);
		fixture f = make(ex_x(body).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_disjuncts(iso.indep, { { "!(r:bv[8] < { 5 }:bv[8])." },
			{ "!(r:bv[8] + { 2 }:bv[8] < { 5 }:bv[8]).",
				"!(t:bv[8] >> { 6 }:bv[8] = { 0 }:bv[8])." },
			{ "!(r:bv[8] + { 4 }:bv[8] < { 5 }:bv[8]).",
				"!(t:bv[8] >> { 6 }:bv[8] < { 2 }:bv[8])." },
			{ "!(r:bv[8] + { 6 }:bv[8] < { 5 }:bv[8]).",
				"!(t:bv[8] >> { 6 }:bv[8] < { 3 }:bv[8])." } });
		const knob_guard off(ap::enum_max, 0);
		CHECK(kept_in(isolate(f), f.P[0]));
	}
	SUBCASE("the other polarity: THE MONOTONE MOVE at x ← 0") {
		const std::string body = "{ 2 }:bv[8] * min(x:bv[8], t:bv[8] "
			">> { 6 }:bv[8]) + min(r:bv[8], { 1 }:bv[8]) < { 5 }:bv[8] "
			"&& !({ 3 }:bv[8] < x:bv[8])";
		check_no_lift(body, 8);
		fixture f = make(ex_x(body).c_str());
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		CHECK(tau::get(iso.indep).equals_T());
	}
}

TEST_CASE("S32: constant breakpoints: no window move, TEST POINTS") {
	for (const char* op : { "min", "max" }) {
		const std::string src = "ex x (!({ 3 }:bv[8] < x:bv[8] + a:bv[8]) "
			"&& !({ 4 }:bv[8] < " + std::string(op) + "(x:bv[8], { 5 }:bv[8]) "
			"+ b:bv[8])).";
		fixture f = make(src.c_str());
		check_eliminated(isolate(f), f);
		const knob_guard off(ap::test_points_max, 0);
		check_declined(src.c_str());
	}
}

TEST_CASE("S32: an L1 sum with ranges on the positions declines") {
	// The arms of `|x − p|`, spelled `x ⊞ p ⊟ 2 × min(x, p)`, lie in one copy
	// only at `x = p`.
	check_declined("ex x ex y (!({ 4 }:bv[8] < x:bv[8] + min(p:bv[8], "
		"{ 7 }:bv[8]) - { 2 }:bv[8] * min(x:bv[8], min(p:bv[8], { 7 }:bv[8])) "
		"+ y:bv[8] + min(q:bv[8], { 7 }:bv[8]) - { 2 }:bv[8] * min(y:bv[8], "
		"min(q:bv[8], { 7 }:bv[8]))) && !({ 7 }:bv[8] < x:bv[8]) "
		"&& !({ 7 }:bv[8] < y:bv[8])).");
}

TEST_CASE("S32: a clamp's shift as a window source, then ENUMERATE") {
	// RANGE RENAME reads `min(x, 9) ≫ 2` as one range term, `x ≤ 2`.
	fixture f = make("ex x ((min(x:bv[8], { 9 }:bv[8]) >> { 2 }:bv[8]) "
		"* (min(x:bv[8], { 9 }:bv[8]) >> { 2 }:bv[8]) = a:bv[8]).");
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	check_disjuncts(iso.indep, { { "a:bv[8] = { 0 }:bv[8]." },
		{ "a:bv[8] = { 1 }:bv[8]." }, { "a:bv[8] = { 4 }:bv[8]." } });
	const knob_guard off(ap::enum_max, 0);
	const auto renamed = isolate(f);
	CHECK(kept_in(renamed, f.P[0]));
	CHECK(!left_holds(renamed, tau::bf_min));
	CHECK(!left_holds(renamed, tau::bf_shr));
}

} // TEST_SUITE

// --- ARM-WISE SOLVE ----------------------------------------------------------------

namespace {

/// BRUTE FORCE: `∃y body` over bv[n], parsed.
tref brute_ex_y(const std::string& body, size_t n) {
	return parse((brute_text(body, n, "y") + ".").c_str());
}

/// `y = op(s, t)` over bv[n] in the spelling @p spelling: `y` on the left,
/// on the right, or with `a = 2ⁿ − 1`, `op(s, t) − y = 0`.
std::string lattice_eq(const words& b, const std::string& op,
	const std::string& s, const std::string& t, size_t spelling = 0)
{
	const std::string mu = op + "(" + s + ", " + t + ")", y = b.w("y");
	if (spelling == 0) return y + " = " + mu;
	if (spelling == 1) return mu + " = " + y;
	return mu + " - " + y + " = " + b.k(0);
}

/// SOLVE takes `y` out of `ex y (body)` over bv[n] by THE ARM-WISE TEST: the
/// ALL pass fires no unsafe move, and the SAFE pass, which refuses a lattice
/// witness the test fails, eliminates `y`, in agreement with brute force up
/// to bv[4], else with the source. Its formula comes back.
tref check_arm_wise(const std::string& body, size_t n) {
	CAPTURE(body);
	fixture f = make(("ex y (" + body + ").").c_str());
	bool unsafe = true;
	REQUIRE(all_pass(f, &unsafe).has_value());
	CHECK(!unsafe);
	const std::optional<tref> r = safe_pass(f);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(bv_equivalent(*r, n <= 4 ? brute_ex_y(body, n) : f.quantified));
	return *r;
}

/// THE ARM-WISE TEST fails on @p src, `y` its first block variable: the
/// SAFE pass keeps `y`; the ALL pass substitutes the witness as an unsafe
/// move or, with @p unit, keeps `y` too.
void check_arm_refused(const std::string& src, bool unit = false) {
	CAPTURE(src);
	fixture f = make(src.c_str());
	const std::optional<tref> s = safe_pass(f);
	CHECK((!s || ap::free_in<node_t>(*s, f.P[0])));
	bool unsafe = false;
	const std::optional<tref> a = all_pass(f, &unsafe);
	if (unit) {
		CHECK((!a || ap::free_in<node_t>(*a, f.P[0])));
		return;
	}
	REQUIRE(a.has_value());
	CHECK(unsafe);
	CHECK(!ap::free_in<node_t>(*a, f.P[0]));
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: ARM-WISE SOLVE") {

TEST_CASE("S33: the rows against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const std::string y = b.w("y"), u = b.w("u"), r = b.w("r"),
			s = b.w("s"), t = b.w("t");
		// Terms increasing in `y`: a shift, a quotient, a monus, and a sum
		// LOCAL BY RANGE certifies at `[0, F]`.
		const std::string shift = "(" + y + " >> " + b.k(1) + ")",
			quotient = "(" + y + " / " + b.k(3) + ")",
			monus = "(" + y + " - min(" + y + ", " + r + "))",
			ranged = "{ 2 }:bv[" + std::to_string(n) + "] * (" + y + " >> "
				+ b.k(n - 2) + ") + min(" + r + ", " + b.k(1) + ")";
		for (const std::string op : { "min", "max" }) {
			const bool is_min = op == "min";
			// UP under `min` distributes, DOWN under `max`.
			auto spread = [&](const std::string& p) {
				return is_min ? b.lt(u, p) : b.lt(p, u); };
			auto other = [&](const std::string& p) {
				return is_min ? b.lt(p, u) : b.lt(u, p); };
			const std::string eq = lattice_eq(b, op, s, t);
			for (const std::string& lit : {
				spread(shift), spread(quotient), spread(monus),
				spread(ranged),
				// KEPT WHOLE
				other(shift),
				// WHOLE SIDE: a bound, a BOUNDARY literal beside a literal
				// that makes `y` a candidate, a complement beside one that
				// keeps RENAME off `y′`, and the two absorbed by LATTICE ROWS
				b.le(y, u), (is_min ? "!(" + y + " = " + b.k(0) + ")"
					: y + " = " + b.k(0)) + " && " + spread(shift),
				b.lt(y + "'", u) + " && " + spread(shift), b.le(y, s),
				b.lt(s, y),
				// two receiving literals
				spread(shift) + " && " + other(quotient) })
			{
				check_arm_wise(eq + " && " + lit, n);
			}
			for (size_t spelling : { size_t{1}, size_t{2} })
				check_arm_wise(lattice_eq(b, op, s, t, spelling) + " && "
					+ spread(shift), n);
			// affine arms
			check_arm_wise(lattice_eq(b, op, s + " + " + r, b.k(5)) + " && "
				+ spread(shift), n);
		}
	}
}

TEST_CASE("S33: what is written") {
	const words b{ 8 };
	const std::string y = b.w("y"), u = b.w("u"), s = b.w("s"), t = b.w("t");
	const std::string shift = "(" + y + " >> " + b.k(1) + ")";
	const std::string eq = lattice_eq(b, "min", s, t);
	SUBCASE("DISTRIBUTED: one half per arm") {
		check_atoms(check_arm_wise(eq + " && " + b.lt(u, shift), 8),
			{ "u:bv[8] < (s:bv[8] >> { 1 }:bv[8]).",
				"u:bv[8] < (t:bv[8] >> { 1 }:bv[8])." });
	}
	SUBCASE("KEPT WHOLE") {
		check_atoms(check_arm_wise(eq + " && " + b.lt(shift, u), 8),
			{ "(min(s:bv[8], t:bv[8]) >> { 1 }:bv[8]) < u:bv[8]." });
	}
	SUBCASE("a WHOLE SIDE, left to SPLIT MIN/MAX") {
		check_atoms(check_arm_wise(eq + " && " + b.le(y, u), 8),
			{ "!(u:bv[8] < min(s:bv[8], t:bv[8]))." });
	}
	SUBCASE("a sum LOCAL BY RANGE certifies at [0, F]") {
		check_atoms(check_arm_wise(eq + " && u:bv[8] < { 2 }:bv[8] * (y:bv[8] "
			">> { 6 }:bv[8]) + min(r:bv[8], { 1 }:bv[8])", 8),
			{ "u:bv[8] < { 2 }:bv[8] * (s:bv[8] >> { 6 }:bv[8]) "
				"+ min(r:bv[8], { 1 }:bv[8]).",
				"u:bv[8] < { 2 }:bv[8] * (t:bv[8] >> { 6 }:bv[8]) "
				"+ min(r:bv[8], { 1 }:bv[8])." });
	}
	SUBCASE("a sum certified at the hull of the arms") {
		// `p ∈ [0, 5]` and the arm `4` give the hull `[0, 5]`; `p & c = d`
		// keeps RANGE RENAME off `p`.
		fixture f = make("ex y ex p (y:bv[8] = min(p:bv[8], { 4 }:bv[8]) "
			"&& !({ 5 }:bv[8] < p:bv[8]) && p:bv[8] & c:bv[8] = d:bv[8] "
			"&& u:bv[8] < { 2 }:bv[8] * y:bv[8] + min(r:bv[8], { 1 }:bv[8])).");
		bool unsafe = true;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		check_against_source(isolated(isolate(f)), f);
		const std::optional<tref> r = safe_pass(f);
		REQUIRE(r.has_value());
		CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	}
	SUBCASE("an arm variable taken next: RANGE RENAME, then FM") {
		fixture f = make("ex y ex z (y:bv[8] = min(z:bv[8], t:bv[8]) "
			"&& u:bv[8] < y:bv[8] && y:bv[8] < v:bv[8]).");
		const tref r = check_safe_eliminated(f);
		check_atoms(r, { "u:bv[8] < v:bv[8].",
			"u:bv[8] + { 1 }:bv[8] < v:bv[8].", "u:bv[8] < t:bv[8]." });
	}
	SUBCASE("the reference shape: absorption drops the bound") {
		fixture f = make("ex s (s:bv[8] = min(b:bv[8] + p:bv[8], c:bv[8]) "
			"&& !(b:bv[8] + p:bv[8] < s:bv[8]) && s:bv[8] < d:bv[8]).");
		bool unsafe = true;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		check_atoms(check_safe_eliminated(f),
			{ "min(b:bv[8] + p:bv[8], c:bv[8]) < d:bv[8]." });
	}
	SUBCASE("the SAFE pass keeps it in a part that does not end pure") {
		fixture f = make("ex y ex x (y:bv[8] = min(s:bv[8], t:bv[8]) "
			"&& x:bv[8] * x:bv[8] < y:bv[8]).");
		bool unsafe = true;
		REQUIRE(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		CHECK(!all_pure(iso));
		check_against_source(isolated(iso), f);
	}
}

TEST_CASE("S33: refused") {
	const std::string eq = "ex y (y:bv[8] = min(s:bv[8], t:bv[8]) && ";
	// `μ` in a sum
	check_arm_refused(eq + "y:bv[8] + r:bv[8] < u:bv[8]).");
	// a LOCAL literal, anchored below
	check_arm_refused(eq + "r:bv[8] < y:bv[8] "
		"&& u:bv[8] < y:bv[8] - r:bv[8]).");
	// `y` in a unit, in both passes
	check_arm_refused(eq + "all w (!(w:bv[8] = { 0 }:bv[8]) "
		"|| y:bv[8] + w:bv[8] = d:bv[8])).", true);
	// `y` in a negative tree
	check_arm_refused(eq + "(u:bv[8] < y:bv[8] || !(d:bv[8] = e:bv[8]))).");
	// non-affine arms: a shift, a chain, the clamp of the reference shape
	check_arm_refused("ex y (y:bv[8] = min(s:bv[8] >> { 1 }:bv[8], t:bv[8]) "
		"&& u:bv[8] < y:bv[8] >> { 1 }:bv[8]).");
	check_arm_refused("ex y (y:bv[8] = min(min(a:bv[8], b:bv[8]), c:bv[8]) "
		"&& u:bv[8] < y:bv[8] >> { 1 }:bv[8]).");
	check_arm_refused("ex s (s:bv[8] = min(b:bv[8] + min(q:bv[8], "
		"{ 7 }:bv[8]), c:bv[8]) && !(b:bv[8] + min(q:bv[8], { 7 }:bv[8]) "
		"< s:bv[8]) && s:bv[8] < d:bv[8]).");
	// equations with no direction, `y = u` and `y = s`, beside a literal
	// that makes `y` a candidate
	for (const char* e : { "u:bv[8]", "s:bv[8]" })
		check_arm_refused(eq + "y:bv[8] = " + e
			+ " && v:bv[8] < y:bv[8] >> { 1 }:bv[8]).");
	// `2ⁿ⁻¹`, which a row term may read with either sign
	check_arm_refused(eq + "u:bv[8] < { 128 }:bv[8] * (y:bv[8] "
		">> { 7 }:bv[8]) + min(r:bv[8], { 1 }:bv[8])).");
	// a sum certified at no hull: the arm `s` is a bare outer word
	check_arm_refused("ex y (y:bv[8] = min(s:bv[8], { 4 }:bv[8]) "
		"&& u:bv[8] < { 2 }:bv[8] * y:bv[8] + min(r:bv[8], { 1 }:bv[8])).");
	SUBCASE("a half past the width guard") {
		const std::string src = "ex y (y:bv[8] = min(s:bv[8], a:bv[8] "
			"+ b:bv[8] + c:bv[8]) && u:bv[8] < y:bv[8] >> { 1 }:bv[8]).";
		{
			const knob_guard narrow(ap::pin_width_max, 2);
			check_arm_refused(src);
		}
		check_arm_wise("y:bv[8] = min(s:bv[8], a:bv[8] + b:bv[8] + c:bv[8]) "
			"&& u:bv[8] < y:bv[8] >> { 1 }:bv[8]", 8);
	}
}

TEST_CASE("S33: the ALL pass substitutes what the test refuses") {
	// The part ends fully pure, so the unsafe move is kept. `y & c = d`
	// fails RE_CHECK beside the bound, so no RENAME comes first.
	fixture f = make("ex y (y:bv[8] = min(s:bv[8], t:bv[8]) "
		"&& y:bv[8] + r:bv[8] < u:bv[8] && y:bv[8] & c:bv[8] = d:bv[8]).");
	bool unsafe = false;
	REQUIRE(all_pass(f, &unsafe).has_value());
	CHECK(unsafe);
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	CHECK(holds(iso.indep, tau::bf_min));
}

} // TEST_SUITE

// --- TEST POINTS -------------------------------------------------------------------

namespace {

/// TEST POINTS takes `x` out of `ex x (body)` over bv[n] at exactly @p count
/// candidates: one below that cap `x` stays; at it both
/// passes take `x`, no unsafe move fired, in agreement with brute force. The
/// ALL pass's formula comes back.
tref check_test_points(const std::string& body, size_t n, size_t count) {
	CAPTURE(body);
	fixture f = make(ex_x(body).c_str());
	{
		const knob_guard below(ap::test_points_max, count - 1);
		const auto kept = ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
		CHECK((!kept || kept_in(*kept, f.P[0])));
	}
	const knob_guard at(ap::test_points_max, count);
	const std::optional<tref> s = safe_pass(f);
	REQUIRE(s.has_value());
	CHECK(!ap::free_in<node_t>(*s, f.P[0]));
	bool unsafe = true;
	const std::optional<tref> r = all_pass(f, &unsafe);
	REQUIRE(r.has_value());
	CHECK(!unsafe);
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	CHECK(bv_equivalent(*r, brute_ex_x(body, n)));
	return *r;
}

} // namespace

TEST_SUITE("anti_prenex/eliminate/isolate: TEST POINTS") {

TEST_CASE("S34: against brute force at bv[3] and bv[4]") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		auto w = [&b](const char* v) { return b.w(v); };
		const std::string x = w("x");
		for (const auto& [body, count] : std::vector<std::pair<std::string,
			size_t>>{
			// a lattice operand and the other side holding `x`
			{ "min(" + x + " + " + w("r") + ", " + w("t") + ") < " + x
				+ " + " + w("u"), 3 },
			{ "min(" + w("r") + " - " + x + ", " + w("t") + ") < " + w("w")
				+ " - " + x, 3 },
			// the mixed pair, which THE MONOTONE MOVE declines
			{ "min(" + x + ", " + w("t") + ") < " + w("u") + " && "
				+ w("v") + " < max(" + x + ", " + w("w") + ")", 4 },
			// a distance and a monus beside a bound
			{ "!(" + w("d") + " < " + x + " + " + w("a") + " - " + b.k(2)
				+ " * min(" + x + ", " + w("a") + ") + " + w("c") + ") && "
				+ x + " < " + w("b"), 4 },
			{ x + " - min(" + x + ", " + w("r") + ") < " + w("u") + " && "
				+ w("v") + " < " + x + " + " + w("w"), 3 },
			// an equation and a disequation
			{ "min(" + x + ", " + w("b") + ") + " + w("c") + " = " + w("d")
				+ " && !(" + x + " + " + w("a") + " = " + w("e") + ")", 4 },
			// the start `t` met twice
			{ "min(" + x + ", " + w("t") + ") < " + w("u") + " && "
				+ w("v") + " < max(" + x + ", " + w("t") + ")", 3 },
			// at the default cap
			{ "min(" + x + " + " + w("r") + ", " + w("t") + ") + " + w("a")
				+ " < " + w("u") + " && " + w("v") + " < " + x + " + "
				+ w("w"), 4 },
			// four arcs, one start shared
			{ x + " + " + w("a") + " < " + w("b") + " && " + x + " + "
				+ w("a") + " < " + w("c") + " && " + x + " + " + w("d")
				+ " < " + w("e") + " && " + b.le(x, w("u")), 3 } })
		{
			check_test_points(body, n, count);
		}
	}
}

TEST_CASE("S34: what is written") {
	// The mixed pair: one instance per candidate `0`, `t`, `w` and `v ⊞ 1`,
	// the hooks folding `min(0, t)` at the terminal.
	check_disjuncts(check_test_points("min(x:bv[4], t:bv[4]) < u:bv[4] "
		"&& v:bv[4] < max(x:bv[4], w:bv[4])", 4, 4), {
		{ "!(u:bv[4] = { 0 }:bv[4]).", "v:bv[4] < w:bv[4]." },
		{ "t:bv[4] < u:bv[4].", "v:bv[4] < max(t:bv[4], w:bv[4])." },
		{ "min(w:bv[4], t:bv[4]) < u:bv[4].", "v:bv[4] < w:bv[4]." },
		{ "min(v:bv[4] + { 1 }:bv[4], t:bv[4]) < u:bv[4].",
			"v:bv[4] < max(v:bv[4] + { 1 }:bv[4], w:bv[4])." } });
}

TEST_CASE("S34: declined") {
	for (const char* src : {
		// a coefficient other than ±1
		"ex x (min(x:bv[8] * { 2 }:bv[8], t:bv[8]) < u:bv[8] "
			"&& v:bv[8] < x:bv[8] + w:bv[8]).",
		// `x ≫ 1`
		"ex x (min(x:bv[8] >> { 1 }:bv[8], t:bv[8]) < u:bv[8] "
			"&& v:bv[8] < x:bv[8] + w:bv[8]).",
		// two compared forms of opposite sign
		"ex x (min(x:bv[8], r:bv[8] - x:bv[8]) < u:bv[8]).",
		// not LAST: `y` stays under its product
		"ex x ex y (min(x:bv[8], t:bv[8]) < u:bv[8] "
			"&& v:bv[8] < max(x:bv[8], w:bv[8]) + y:bv[8] "
			"&& y:bv[8] * y:bv[8] = e:bv[8]).",
		// `x` in a unit
		"ex x (min(x:bv[8], t:bv[8]) < u:bv[8] "
			"&& v:bv[8] < max(x:bv[8], w:bv[8]) "
			"&& all z (!(z:bv[8] = { 0 }:bv[8]) "
			"|| x:bv[8] + z:bv[8] = d:bv[8])).",
		// past the cap: five candidates
		"ex x (min(x:bv[8] + r:bv[8], t:bv[8]) + a:bv[8] < u:bv[8] "
			"&& v:bv[8] < x:bv[8] + w:bv[8] "
			"&& x:bv[8] + c:bv[8] < d:bv[8])." })
	{
		check_declined(src);
	}
	SUBCASE("test_points_max = 0 switches it off") {
		const knob_guard off(ap::test_points_max, 0);
		check_declined("ex x (min(x:bv[8], t:bv[8]) < u:bv[8] "
			"&& v:bv[8] < max(x:bv[8], w:bv[8])).");
	}
	SUBCASE("the pair test") {
		// `min(v ⊞ 1 ⊟ w, a ⊞ b ⊞ c) < u` holds six words, its literals five
		// and three.
		const std::string body = "min(x:bv[4], a:bv[4] + b:bv[4] + c:bv[4]) "
			"< u:bv[4] && v:bv[4] < x:bv[4] + w:bv[4]";
		check_test_points(body, 4, 3);
		const knob_guard narrow(ap::pin_width_max, 2);
		fixture f = make(ex_x(body).c_str());
		const auto kept = ap::isolate_arithmetic<node_t>(f.conjuncts, f.P);
		CHECK((!kept || kept_in(*kept, f.P[0])));
	}
	SUBCASE("a ring-linear equation SOLVE refused") {
		// The SAFE pass refuses the witness `z ⊟ min(y, c)`; TEST POINTS
		// would write it into `x ⊞ a < b`.
		fixture f = make("ex x (x:bv[8] + min(y:bv[8], c:bv[8]) = z:bv[8] "
			"&& x:bv[8] + a:bv[8] < b:bv[8]).");
		const std::optional<tref> s = safe_pass(f);
		CHECK((!s || ap::free_in<node_t>(*s, f.P[0])));
	}
	SUBCASE("a term past the form cap") {
		// Three candidates, `0`, `1` and `a`; the equation's difference has
		// four forms.
		const std::string body = "min(x:bv[4], a:bv[4]) "
			"= min(x:bv[4], { 1 }:bv[4]) && !(x:bv[4] < a:bv[4])";
		fixture f = make(ex_x(body).c_str());
		{
			const knob_guard three(ap::test_points_max, 3);
			const auto kept = ap::isolate_arithmetic<node_t>(f.conjuncts,
				f.P);
			CHECK((!kept || kept_in(*kept, f.P[0])));
		}
		check_eliminated(isolate(f), f);
	}
}

TEST_CASE("S34: the fewer cases between ENUMERATE and TEST POINTS") {
	// The move left on, the other off, gives the result; the other alone
	// writes another.
	auto check_cases = [](const char* src, bool points) {
		CAPTURE(src);
		fixture f = make(src);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		{
			const knob_guard off(points ? ap::enum_max : ap::test_points_max,
				0);
			CHECK(same(isolate(f).indep, iso.indep));
		}
		const knob_guard off(points ? ap::test_points_max : ap::enum_max, 0);
		const auto other = isolate(f);
		check_eliminated(other, f);
		CHECK(!same(other.indep, iso.indep));
	};
	SUBCASE("8 cases at the candidates against 64 at the values") {
		// Three candidates of two atoms, two ranges written as arc atoms,
		// against three values of the four literals holding another word.
		check_cases("ex x (x:bv[8] < { 3 }:bv[8] "
			"&& !(x:bv[8] + t:bv[8] < c:bv[8]) "
			"&& !(d:bv[8] < x:bv[8] + t:bv[8]) "
			"&& !(x:bv[8] + s:bv[8] < e:bv[8]) "
			"&& !(f:bv[8] < x:bv[8] + s:bv[8])).", true);
	}
	SUBCASE("4 cases at the values against 8 at the candidates") {
		check_cases("ex x (x:bv[8] < { 2 }:bv[8] "
			"&& x:bv[8] + a:bv[8] < b:bv[8] "
			"&& x:bv[8] + c:bv[8] < d:bv[8]).", false);
	}
	SUBCASE("1 case at the values against 4 at the candidates") {
		check_cases("ex x (x:bv[8] < { 4 }:bv[8] "
			"&& min(x:bv[8] + r:bv[8], t:bv[8]) < u:bv[8]).", false);
	}
	SUBCASE("8 cases at the values against 54 at the candidates") {
		check_cases("ex x (x:bv[8] < { 3 }:bv[8] "
			"&& min(x:bv[8], t:bv[8]) < u:bv[8] "
			"&& v:bv[8] < max(x:bv[8], w:bv[8])).", false);
	}
}

TEST_CASE("S34: under ∀, through the driver") {
	const std::string body = "min(x:bv[4], t:bv[4]) < u:bv[4] "
		"&& v:bv[4] < max(x:bv[4], w:bv[4])";
	const tref phi = parse("all x (!(min(x:bv[4], t:bv[4]) < u:bv[4]) "
		"|| !(v:bv[4] < max(x:bv[4], w:bv[4]))).");
	const tref got = ap::anti_prenex<node_t>(phi).value();
	CHECK(binder_count(got) == 0);
	CHECK(bv_equivalent(got, tau::build_wff_neg(brute_ex_x(body, 4))));
	CHECK(invariant_4(got));
}

} // TEST_SUITE

// --- THE MONOTONE MOVE: a LOCAL literal at every end -------------------------------

TEST_SUITE("anti_prenex/eliminate/isolate: THE MONOTONE MOVE, every end") {

TEST_CASE("S36: LOCAL at every end of its anchored side against brute force "
	"at bv[3] and bv[4]")
{
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const std::string x = b.w("x"), r = b.w("r"), u = b.w("u"),
			d = b.w("d");
		auto lower = [&](const std::string& e, bool strict) {
			return strict ? b.lt(e, x) : b.le(e, x); };
		auto upper = [&](const std::string& e, bool strict) {
			return strict ? b.lt(x, e) : b.le(x, e); };
		// The ends beside the anchor on its side, `a` and `b` before `r` in
		// content order, `s` and `t` after it, with their strictness.
		const std::vector<std::pair<std::string, bool>> further[] = {
			{ { "a", true } }, { { "s", false } },
			{ { "a", false }, { "b", true } }, { { "a", true }, { "s", false } },
			{ { "s", true }, { "t", false } } };
		size_t sample = 0;
		for (bool up : { false, true }) {
			// DOWN over `x − r` anchored below, UP over `r − x` above; the
			// difference after strictness, `x − r − 1` or `r − 1 − x`, beside
			// a strict anchor.
			for (bool after : { false, true }) {
				const std::string diff = up
					? r + (after ? " - " + b.k(1) : "") + " - " + x
					: x + " - " + r + (after ? " - " + b.k(1) : "");
				const std::string lits[] = { b.lt(diff, u), b.le(diff, d) };
				for (bool strict : { false, true }) {
					if (after && !strict) continue;
					const std::string anchor = up ? upper(r, strict)
						: lower(r, strict);
					for (size_t l = 0; l < (after ? 1 : 2); ++l)
						for (const auto& ends : further) {
							if (n == 4 && sample++ % 4) continue;
							std::string body = anchor + " && " + lits[l];
							for (const auto& [e, st] : ends)
								body += " && " + (up ? upper(b.w(e), st)
									: lower(b.w(e), st));
							if (ends.size() == 1) body += " && " + (up
								? lower(b.w("lo"), false) : upper(b.w("hi"), true));
							check_monotone(body, n);
						}
				}
			}
		}
		// A second bound with the anchor's own end.
		check_monotone(b.le(r, x) + " && " + b.lt(r, x) + " && "
			+ b.lt(x + " - " + r, u), n);
		check_monotone(b.le(x, r) + " && " + b.lt(x, r) + " && "
			+ b.lt(r + " - " + x, u) + " && " + b.le(b.w("a"), x), n);
		// Two anchors in one literal.
		check_monotone(b.le(r, x) + " && " + b.le(b.w("s"), x) + " && "
			+ b.le(b.w("a"), x) + " && " + b.le("min(" + x + " - " + r + ", "
			+ x + " - " + b.w("s") + ")", d), n);
	}
}

TEST_CASE("S36: the complement of the form against brute force at bv[3] and "
	"bv[4]")
{
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const uint64_t F = (uint64_t{1} << n) - 1;
		const std::string x = b.w("x"), sum = x + " + " + b.w("y");
		const std::string guard = b.le(x, b.w("y") + "'");
		// DOWN, anchored above: taken at the lower ends as they stand.
		for (const std::string& lit : { b.le(sum, b.w("l")),
			b.lt(sum, b.w("u")) })
		{
			check_monotone(guard + " && " + b.le(b.w("a"), x) + " && " + lit, n);
			check_monotone(guard + " && " + b.le(b.w("a"), x) + " && "
				+ b.lt(b.w("c"), x) + " && " + lit, n);
		}
		// UP, anchored above: a second upper end clamped, a BOUNDARY one
		// included.
		for (const std::string& lit : { b.lt(b.w("u"), sum),
			b.le(b.w("d"), sum) })
		{
			check_monotone(guard + " && " + b.lt(x, b.w("h")) + " && " + lit, n);
			check_monotone(guard + " && " + b.le(x, b.w("h")) + " && " + lit
				+ " && " + b.le(b.w("a"), x), n);
			check_monotone(guard + " && !(" + x + " = " + b.k(F) + ") && "
				+ lit, n);
		}
	}
}

TEST_CASE("S36: LOCAL BY RANGE at every end against brute force at bv[3] and "
	"bv[4]")
{
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const uint64_t N = uint64_t{1} << n, H = N / 2, Q = N / 4;
		const std::string x = b.w("x");
		const std::string clamp_q = "min(" + b.w("r") + ", " + b.k(Q) + ")";
		// DOWN anchored below by the constant `H`, UP anchored above by `H`,
		// each beside one and two further ends there.
		const std::string down = b.lt(x + " - min(" + b.w("t") + ", " + b.k(Q)
			+ ")", b.w("u"));
		const std::string up = b.lt(b.w("u"), "min(" + x + ", " + b.w("a")
			+ ") + " + clamp_q);
		const std::string below = b.le(b.k(H), x), above = b.le(x, b.k(H));
		check_monotone(below + " && " + down + " && " + b.le(b.w("c"), x), n);
		check_monotone(below + " && " + down + " && " + b.lt(b.w("c"), x)
			+ " && " + b.le(b.w("e"), x) + " && " + b.lt(x, b.w("h")), n);
		check_monotone(above + " && " + up + " && " + b.lt(x + "'", b.w("v"))
			+ " && " + b.lt(x, b.w("h")), n);
		check_monotone(above + " && " + up + " && " + b.lt(x + "'", b.w("v"))
			+ " && " + b.le(x, b.w("h")) + " && " + b.lt(x, b.w("g")) + " && "
			+ b.le(b.w("l"), x), n);
		// Anchored on both sides, taken below.
		check_monotone(b.le(b.k(H - Q / 2), x) + " && " + b.le(x, "min("
			+ b.w("t") + ", " + b.k(H) + ")") + " && " + b.lt(b.k(3) + " * "
			+ x + " + " + b.k(1), b.w("u")) + " && " + b.lt(b.w("v"), x + "'")
			+ " && " + b.lt(b.w("c"), x), n);
	}
}

TEST_CASE("S36: what is written") {
	SUBCASE("UP anchored above, a second upper end: the monus") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("!(r" + w + " < x" + w + ") && !(c" + w + " < x" + w
				+ ") && !(b" + w + " < r" + w + " - x" + w + ")", n);
		}
		fixture f = make("ex x (!(r:bv[8] < x:bv[8]) && !(c:bv[8] < x:bv[8]) "
			"&& !(b:bv[8] < r:bv[8] - x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep,
			{ "!(b:bv[8] < r:bv[8] - min(c:bv[8], r:bv[8]))." });
	}
	SUBCASE("DOWN anchored below, three lower ends") {
		{
			const size_t n = 3;
			const std::string w = ":bv[3]";
			check_monotone("!(x" + w + " < r" + w + ") && !(x" + w + " < a" + w
				+ ") && !(x" + w + " < c" + w + ") && !(h" + w + " < x" + w
				+ ") && !(b" + w + " < x" + w + " - r" + w + ")", n);
		}
		fixture f = make("ex x (!(x:bv[8] < r:bv[8]) && !(x:bv[8] < a:bv[8]) "
			"&& !(x:bv[8] < c:bv[8]) && !(h:bv[8] < x:bv[8]) "
			"&& !(b:bv[8] < x:bv[8] - r:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(h:bv[8] < r:bv[8]).",
			"!(h:bv[8] < a:bv[8]).", "!(h:bv[8] < c:bv[8]).",
			"!(b:bv[8] < max(a:bv[8], r:bv[8]) - r:bv[8]).",
			"!(b:bv[8] < max(c:bv[8], r:bv[8]) - r:bv[8])." });
	}
	SUBCASE("DOWN anchored below by a strict bound, a second lower end") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("lo" + w + " < x" + w + " && !(x" + w + " < a" + w
				+ ") && x" + w + " - lo" + w + " < u" + w, n);
		}
		fixture f = make("ex x (lo:bv[8] < x:bv[8] && !(x:bv[8] < a:bv[8]) "
			"&& x:bv[8] - lo:bv[8] < u:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "lo:bv[8] < { 255 }:bv[8].",
			"{ 1 }:bv[8] < u:bv[8].",
			"max(a:bv[8], lo:bv[8]) - lo:bv[8] < u:bv[8]." });
	}
	SUBCASE("a second bound with the anchor's own end: both as they stand") {
		fixture f = make("ex x (!(x:bv[8] < r:bv[8]) && r:bv[8] < x:bv[8] "
			"&& x:bv[8] - r:bv[8] < u:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		CHECK(bv_equivalent(iso.indep, parse("r:bv[8] < { 255 }:bv[8] "
			"&& { 1 }:bv[8] < u:bv[8].")));
	}
	SUBCASE("two anchors in one literal: clamped by both") {
		fixture f = make("ex x (!(x:bv[8] < r:bv[8]) && !(x:bv[8] < s:bv[8]) "
			"&& !(x:bv[8] < a:bv[8]) && !(b:bv[8] < min(x:bv[8] - r:bv[8], "
			"x:bv[8] - s:bv[8]))).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		auto at = [](const std::string& e) {
			return "!(b:bv[8] < min(" + e + " - r:bv[8], " + e
				+ " - s:bv[8])).";
		};
		// The ends of `r` and of `s`, then `a`'s.
		const std::string rs = at("max(r:bv[8], s:bv[8])"),
			sr = at("max(s:bv[8], r:bv[8])"),
			ars = at("max(max(a:bv[8], r:bv[8]), s:bv[8])");
		check_atoms(iso.indep, { rs.c_str(), sr.c_str(), ars.c_str() });
	}
	SUBCASE("the complement form: UP beside a second upper end") {
		fixture f = make("ex x (!(y:bv[8]' < x:bv[8]) && x:bv[8] < h:bv[8] "
			"&& u:bv[8] < x:bv[8] + y:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 0 }:bv[8] < h:bv[8].",
			"u:bv[8] < y:bv[8]' + y:bv[8].",
			"u:bv[8] < min(h:bv[8] - { 1 }:bv[8], y:bv[8]') + y:bv[8]." });
	}
	SUBCASE("the group's target, after x: a ≤ y′ ∧ a ⊞ y ≤ L") {
		{
			const size_t n = 3;
			const std::string w = ":bv[3]";
			check_monotone("!(x" + w + " < a" + w + ") && !(y" + w + "' < x" + w
				+ ") && !(l" + w + " < x" + w + " + y" + w + ")", n);
		}
		fixture f = make("ex x (!(x:bv[8] < a:bv[8]) && !(y:bv[8]' < x:bv[8]) "
			"&& !(l:bv[8] < x:bv[8] + y:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(y:bv[8]' < a:bv[8]).",
			"!(l:bv[8] < a:bv[8] + y:bv[8])." });
	}
	SUBCASE("the group's target, its strict twin at y: after strictness") {
		{
			const size_t n = 3;
			const std::string w = ":bv[3]";
			check_monotone("!(x" + w + " < b" + w + ") && x" + w + " < a" + w
				+ "' && !(l" + w + " < a" + w + " + { 1 }" + w + " + x" + w
				+ ")", n);
		}
		fixture f = make("ex y (!(y:bv[8] < b:bv[8]) && y:bv[8] < a:bv[8]' "
			"&& !(l:bv[8] < a:bv[8] + { 1 }:bv[8] + y:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "b:bv[8] < a:bv[8]'.",
			"!(l:bv[8] < a:bv[8] + b:bv[8] + { 1 }:bv[8])." });
	}
	SUBCASE("the next variable reads the monus") {
		{
			const size_t n = 3;
			const std::string w = ":bv[3]";
			const std::string body = "!(x" + w + " < y" + w + ") && !(x" + w
				+ " < r" + w + ") && !(b" + w + " < x" + w + " - r" + w
				+ ") && min(y" + w + ", c" + w + ") < u" + w + " && (y" + w
				+ " >> { 1 }" + w + ") < v" + w;
			CAPTURE(body);
			const monotone_only only;
			fixture f = make(("ex y ex x (" + body + ").").c_str());
			bool unsafe = true;
			const std::optional<tref> got = all_pass(f, &unsafe);
			REQUIRE(got.has_value());
			for (tref v : f.P) CHECK(!ap::free_in<node_t>(*got, v));
			CHECK(!unsafe);
			CHECK(bv_equivalent(*got, brute_ex_xy(body, n)));
		}
		fixture f = make("ex l ex x (!(x:bv[8] < l:bv[8]) "
			"&& !(x:bv[8] < r:bv[8]) && !(b:bv[8] < x:bv[8] - r:bv[8]) "
			"&& min(l:bv[8], c:bv[8]) < u:bv[8] "
			"&& (l:bv[8] >> { 1 }:bv[8]) < w:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 0 }:bv[8] < u:bv[8].",
			"{ 0 }:bv[8] < w:bv[8]." });
	}
	SUBCASE("LOCAL BY RANGE: the constant meet clamps a further end") {
		fixture f = make("ex x (!(x:bv[8] < { 5 }:bv[8]) "
			"&& !(x:bv[8] < c:bv[8]) "
			"&& x:bv[8] - min(t:bv[8], { 3 }:bv[8]) < u:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep,
			{ "{ 5 }:bv[8] - min(t:bv[8], { 3 }:bv[8]) < u:bv[8].",
			"max(c:bv[8], { 5 }:bv[8]) - min(t:bv[8], { 3 }:bv[8]) "
				"< u:bv[8]." });
	}
	SUBCASE("LOCAL BY RANGE beside one bound: as it stands") {
		fixture f = make("ex x (!(x:bv[8] < { 5 }:bv[8]) "
			"&& x:bv[8] - min(t:bv[8], { 3 }:bv[8]) < u:bv[8] "
			"&& !(h:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		CHECK(!holds(iso.indep, tau::bf_max));
		check_atoms(iso.indep, { "!(h:bv[8] < { 5 }:bv[8]).",
			"{ 5 }:bv[8] - min(t:bv[8], { 3 }:bv[8]) < u:bv[8]." });
	}
	SUBCASE("LOCAL BY RANGE, UP beside a second upper end") {
		fixture f = make("ex x (u:bv[8] < min(x:bv[8], a:bv[8]) "
			"+ min(r:bv[8], { 64 }:bv[8]) && x:bv[8]' < v:bv[8] "
			"&& !({ 128 }:bv[8] < x:bv[8]) && x:bv[8] < h:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		const std::string at = "min(h:bv[8] - { 1 }:bv[8], { 128 }:bv[8])";
		const std::string clamped = "u:bv[8] < min(" + at + ", a:bv[8]) "
			"+ min(r:bv[8], { 64 }:bv[8]).";
		// `x′ < v` is the lower bound `v′ < x`, read through a spelling.
		check_atoms(iso.indep, { "u:bv[8] < min({ 128 }:bv[8], a:bv[8]) "
				"+ min(r:bv[8], { 64 }:bv[8]).", clamped.c_str(),
			"v:bv[8]' < { 128 }:bv[8].", "v:bv[8]' < h:bv[8].",
			"v:bv[8]' + { 1 }:bv[8] < h:bv[8]." });
	}
}

TEST_CASE("S36: declined") {
	SUBCASE("the two directions together") {
		check_no_monotone("!(x:bv[8] < r:bv[8]) && !(x:bv[8] < c:bv[8]) "
			"&& x:bv[8] - r:bv[8] < u:bv[8] && u:bv[8] < x:bv[8] - c:bv[8]");
	}
}

} // TEST_SUITE

TEST_SUITE("anti_prenex/eliminate/isolate: bounds of x read through a spelling") {

TEST_CASE("S37: each spelling bounds x, against brute force at bv[3] and "
	"bv[4]")
{
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const std::string x = b.w("x"), t = b.w("t"), u = b.w("u"),
			y = b.w("y"), one = b.k(1);
		// Each literal's end on the form `x`, unnegated.
		const std::string lits[] = {
			b.lt(x + " + " + y, x),                   // y′ < x
			b.lt(x + " + " + t, t),                   // t′ < x
			b.lt(t, t + " - " + x),                   // t < x
			b.lt(x + "'", u),                         // u′ < x
			b.lt(u, x + "'"),                         // x < u′
			b.lt(t, x + " + " + t + " + " + one),     // x < t′
			b.lt(t + " - " + x, t + " + " + one),     // x < t ⊞ 1
			b.lt(x + "'", u + " - " + x),             // u < x
			b.lt(t + " - " + x, x + "'"),             // x < t ⊞ 1
			b.lt(x, x + " + " + u) };                 // x < ⊟u
		// Every literal is a bound: THE MONOTONE MOVE has none to take, and
		// FM takes `x`.
		for (const std::string& l : lits)
			for (const std::string& lit : { l, "!(" + l + ")" })
				check_monotone(lit + " && " + b.le(b.w("a"), x) + " && "
					+ b.lt(x, b.w("h")), n);
	}
}

TEST_CASE("S37: FM through spelled bounds") {
	SUBCASE("the overflow guard between two bounds") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("!(x" + w + " < a" + w + ") && !(x" + w + " + y"
				+ w + " < x" + w + ") && !(h" + w + " < x" + w + ")", n);
		}
		fixture f = make("ex x (!(x:bv[8] < a:bv[8]) "
			"&& !(x:bv[8] + y:bv[8] < x:bv[8]) && !(h:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(y:bv[8]' < a:bv[8]).",
			"!(h:bv[8] < a:bv[8])." });
	}
	// `y × y = c` keeps `y`, so `x` is not LAST and FM takes it in the loop.
	SUBCASE("x not LAST") {
		const std::string body = "!(x:bv[3] < a:bv[3]) "
			"&& !(x:bv[3] + y:bv[3] < x:bv[3]) && !(h:bv[3] < x:bv[3]) "
			"&& y:bv[3] * y:bv[3] = c:bv[3]";
		{
			const monotone_only only;
			fixture f = make(("ex x ex y (" + body + ").").c_str());
			const auto iso = isolate(f);
			CHECK(same_list(iso.X, { f.P[1] }));
			CHECK(bv_equivalent(isolated(iso), brute_ex_xy(body, 3)));
		}
		const monotone_only only;
		fixture f = make("ex x ex y (!(x:bv[8] < a:bv[8]) "
			"&& !(x:bv[8] + y:bv[8] < x:bv[8]) && !(h:bv[8] < x:bv[8]) "
			"&& y:bv[8] * y:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		check_against_source(isolated(iso), f);
		check_atoms(iso.indep, { "!(h:bv[8] < a:bv[8])." });
		check_atoms_under(ap::simplified_and_join<node_t>(iso.conjuncts),
			"ex y", { "!(y:bv[8]' < a:bv[8])", "y:bv[8] * y:bv[8] = c:bv[8]" });
	}
	SUBCASE("a complement side beside a variable no move takes") {
		const std::string body = "x:bv[3]' < y:bv[3] && x:bv[3] < h:bv[3] "
			"&& y:bv[3] * y:bv[3] = c:bv[3]";
		{
			const monotone_only only;
			fixture f = make(("ex x ex y (" + body + ").").c_str());
			const auto iso = isolate(f);
			CHECK(same_list(iso.X, { f.P[1] }));
			CHECK(bv_equivalent(isolated(iso), brute_ex_xy(body, 3)));
		}
		const monotone_only only;
		fixture f = make("ex x ex y (x:bv[8]' < y:bv[8] && x:bv[8] < h:bv[8] "
			"&& y:bv[8] * y:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		check_against_source(isolated(iso), f);
		check_atoms_under(ap::simplified_and_join<node_t>(iso.conjuncts),
			"ex y", { "y:bv[8]' < h:bv[8]", "y:bv[8]' + { 1 }:bv[8] < h:bv[8]",
				"y:bv[8] * y:bv[8] = c:bv[8]" });
	}
	SUBCASE("two complement sides: FM, no RENAME") {
		// `check_monotone` asks for no unsafe move: RENAME would be one.
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("x" + w + "' < u" + w + " && x" + w + "' < v" + w,
				n);
		}
		fixture f = make("ex x (x:bv[8]' < u:bv[8] && x:bv[8]' < w:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "u:bv[8]' < { 255 }:bv[8].",
			"w:bv[8]' < { 255 }:bv[8]." });
	}
}

TEST_CASE("S37: THE MONOTONE MOVE beside a spelled bound") {
	SUBCASE("the subtraction guard anchors t ⊟ x above") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("!(x" + w + " < a" + w + ") && !(t" + w + " < t" + w
				+ " - x" + w + ") && u" + w + " < t" + w + " - x" + w, n);
		}
		fixture f = make("ex x (!(x:bv[8] < a:bv[8]) "
			"&& !(t:bv[8] < t:bv[8] - x:bv[8]) "
			"&& u:bv[8] < t:bv[8] - x:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(t:bv[8] < a:bv[8]).",
			"u:bv[8] < t:bv[8] - a:bv[8]." });
	}
	SUBCASE("a guard on two forms of x is a bound, never a direction") {
		// Read UP, `x ⊞ z` anchored by the guard's own bound `x ≤ z′`, it
		// would be taken at `F`.
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("!(x" + w + " < b" + w + ") && !(x" + w + " + z" + w
				+ " < z" + w + ")", n);
		}
		fixture f = make("ex x (!(x:bv[8] < b:bv[8]) "
			"&& !(x:bv[8] + z:bv[8] < z:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(z:bv[8]' < b:bv[8])." });
	}
	SUBCASE("LOCAL BY RANGE: each clamp on its own end") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const words b{ n };
			const uint64_t N = uint64_t{1} << n, H = N / 2, Q = N / 4;
			const std::string x = b.w("x");
			const std::string up = b.lt(b.w("u"), "min(" + x + ", " + b.w("a")
				+ ") + min(" + b.w("r") + ", " + b.k(Q) + ")");
			const std::string above = b.le(x, b.k(H));
			// Upper ends written and spelled, in several content orders.
			for (const std::string& ends : {
				b.le(x, x + " + " + b.w("y")) + " && " + b.lt(x, b.w("h")),
				b.lt(b.w("c"), x + "'") + " && " + b.le(x, b.w("g")),
				b.lt(x, b.w("e")) + " && !(" + b.w("s") + " < " + b.w("s")
					+ " - " + x + ")" })
				check_monotone(above + " && " + up + " && " + ends, n);
		}
		fixture f = make("ex x (u:bv[8] < min(x:bv[8], a:bv[8]) "
			"+ min(r:bv[8], { 64 }:bv[8]) && !(x:bv[8] + y:bv[8] < x:bv[8]) "
			"&& !({ 128 }:bv[8] < x:bv[8]) && x:bv[8] < h:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		auto at = [](const std::string& e) {
			return "u:bv[8] < min(" + e + ", a:bv[8]) "
				"+ min(r:bv[8], { 64 }:bv[8]).";
		};
		const std::string h = at("min(h:bv[8] - { 1 }:bv[8], { 128 }:bv[8])"),
			y = at("min(y:bv[8]', { 128 }:bv[8])"), k = at("{ 128 }:bv[8]");
		check_atoms(iso.indep, { "{ 0 }:bv[8] < h:bv[8].", h.c_str(),
			y.c_str(), k.c_str() });
	}
	SUBCASE("a BOUNDARY end anchors LOCAL") {
		// `x ⊟ 1` grows beside `¬(x = 0)`, read after strictness as `1 ≤ x`.
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			check_monotone("!(x" + w + " = { 0 }" + w + ") && x" + w + " - { 1 }"
				+ w + " < u" + w + " && !(x" + w + " < a" + w + ") && x" + w
				+ " < h" + w, n);
		}
		fixture f = make("ex x (!(x:bv[8] = { 0 }:bv[8]) "
			"&& x:bv[8] - { 1 }:bv[8] < u:bv[8] && !(x:bv[8] < a:bv[8]) "
			"&& x:bv[8] < h:bv[8]).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 0 }:bv[8] < h:bv[8].",
			"{ 1 }:bv[8] < h:bv[8].", "a:bv[8] < h:bv[8].",
			"{ 0 }:bv[8] < u:bv[8].",
			"max(a:bv[8], { 1 }:bv[8]) - { 1 }:bv[8] < u:bv[8]." });
	}
	SUBCASE("a complement side is a bound: one direction is left") {
		fixture f = make("ex x (u:bv[8] < min(x:bv[8], a:bv[8]) "
			"+ min(r:bv[8], { 64 }:bv[8]) && v:bv[8] < x:bv[8]' "
			"&& !({ 128 }:bv[8] < x:bv[8])).");
		const auto iso = monotone_isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "{ 0 }:bv[8] < v:bv[8]'.",
			"u:bv[8] < min({ 128 }:bv[8], a:bv[8]) "
				"+ min(r:bv[8], { 64 }:bv[8]).",
			"u:bv[8] < min(min(v:bv[8]' - { 1 }:bv[8], { 128 }:bv[8]), "
				"a:bv[8]) + min(r:bv[8], { 64 }:bv[8])." });
	}
}

TEST_CASE("S37: FOLD decides a literal on its spelled end") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const bool four = n == 4;
		const std::string x = b.w("x"), y = b.w("y");
		const std::string guard = "!(" + x + " + " + y + " < " + x + ")";
		// `x ≤ y′` holds where `x` and `y` stay at or below the half: `T`.
		check_fold({ b.le(x, b.k(four ? 7 : 3)), b.le(y, b.k(four ? 7 : 3)),
			guard }, 2, n, true);
		// `y′` stays below every `x`: `F`.
		check_fold({ b.le(b.k(four ? 12 : 6), x), b.le(b.k(four ? 6 : 3), y),
			guard }, std::nullopt, n, true);
	}
	SUBCASE("at bv[8]") {
		const monotone_only only;
		fixture f = make("ex x ex y (!({ 100 }:bv[8] < x:bv[8]) "
			"&& !({ 100 }:bv[8] < y:bv[8]) && !(x:bv[8] + y:bv[8] < x:bv[8]) "
			"&& x:bv[8] * y:bv[8] = c:bv[8]).");
		const std::optional<tref> r = all_pass(f);
		REQUIRE(r.has_value());
		check_atoms_under(*r, "ex x ex y", { "!({ 100 }:bv[8] < x:bv[8])",
			"!({ 100 }:bv[8] < y:bv[8])", "x:bv[8] * y:bv[8] = c:bv[8]" });
		fixture g = make("ex x ex y (!(x:bv[8] < { 200 }:bv[8]) "
			"&& !(y:bv[8] < { 100 }:bv[8]) && !(x:bv[8] + y:bv[8] < x:bv[8]) "
			"&& x:bv[8] * y:bv[8] = c:bv[8]).");
		const std::optional<tref> s = all_pass(g);
		REQUIRE(s.has_value());
		CHECK(tau::get(*s).equals_F());
	}
}

TEST_CASE("S37: the guarded sum on one form") {
	// The guard in both spellings, every literal on the form `x ⊞ t`.
	auto body = [](size_t n, bool on_t) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		return "!(x" + w + " + t" + w + " < " + (on_t ? "t" : "x") + w
			+ ") && !(x" + w + " + t" + w + " < w" + w + ") && !(h" + w
			+ " < x" + w + " + t" + w + ")";
	};
	for (size_t n : { size_t{3}, size_t{4} })
		for (bool on_t : { true, false }) {
			const std::string src = body(n, on_t);
			CAPTURE(src);
			fixture f = make(ex_x(src).c_str());
			const auto iso = isolate(f);
			CHECK(iso.X.empty());
			CHECK(bv_equivalent(isolated(iso), brute_ex_x(src, n)));
		}
	// Either spelling of the guard is the lower end `t` of `x ⊞ t`.
	for (bool on_t : { true, false }) {
		fixture f = make(ex_x(body(8, on_t)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(h:bv[8] < w:bv[8]).",
			"!(h:bv[8] < t:bv[8])." });
	}
}

TEST_CASE("S37: the guard beside a range term, through bounds") {
	for (size_t n : { size_t{3}, size_t{4} }) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		for (const char* op : { "min", "max" })
			check_through("!(x" + w + " + y" + w + " < x" + w + ") && "
				+ op + "(x" + w + ", t" + w + ") + v" + w + " = d" + w, n);
	}
	const knob_guard no_enum(ap::enum_max, 0);
	fixture f = make("ex x (!(x:bv[8] + y:bv[8] < x:bv[8]) "
		"&& max(x:bv[8], t:bv[8]) + v:bv[8] = d:bv[8]).");
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	check_atoms(iso.indep, {
		"!(max(y:bv[8]', t:bv[8]) < d:bv[8] - v:bv[8]).",
		"!(d:bv[8] - v:bv[8] < t:bv[8])." });
}

TEST_CASE("S37: the guard beside a window on the sum") {
	// `3 × x < c` has no direction, so the arcs take `x`: the guard's
	// written end and the window merge into one arc.
	for (size_t n : { size_t{4}, size_t{5} }) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		const std::string body = "!(x" + w + " + t" + w + " < t" + w + ") && x"
			+ w + " + t" + w + " < t" + w + " + { 4 }" + w + " && { 3 }" + w
			+ " * x" + w + " < { " + (n == 4 ? "5" : "9") + " }" + w;
		CAPTURE(body);
		const auto iso = disjunctions_off(body);
		REQUIRE(iso.has_value());
		CHECK(iso->X.empty());
		CHECK(!holds(iso->indep, tau::wff_or));
		CHECK(bv_equivalent(iso->indep, brute_ex_x(body, n)));
	}
}

TEST_CASE("S37: the targets, both pivot orders") {
	// The guard on the first of `x`, `y` in the block or on the second.
	auto body = [](size_t n, bool strict, const std::string& g,
		const std::string& o)
	{
		const std::string w = ":bv[" + std::to_string(n) + "]";
		return (strict ? "a" + w + " < " + g + w : "!(" + g + w + " < a" + w
			+ ")") + " && !(" + o + w + " < b" + w + ") && !(" + g + w + " + "
			+ o + w + " < " + g + w + ") && !(l" + w + " < " + g + w + " + "
			+ o + w + ")";
	};
	auto closed = [](size_t n, bool strict) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		return strict ? "b" + w + " < a" + w + "' && !(l" + w + " < a" + w
			+ " + b" + w + " + { 1 }" + w + ")." : "!(a" + w + "' < b" + w
			+ ") && !(l" + w + " < a" + w + " + b" + w + ").";
	};
	for (bool strict : { false, true })
		for (const auto& [g, o] : { std::pair{ "x", "y" }, { "y", "x" } }) {
			for (size_t n : { size_t{3}, size_t{4} }) {
				const std::string src = body(n, strict, g, o);
				CAPTURE(src);
				fixture f = make(("ex x ex y (" + src + ").").c_str());
				const auto iso = isolate(f);
				CHECK(iso.X.empty());
				CHECK(bv_equivalent(isolated(iso), parse(closed(n, strict)
					.c_str())));
				if (n == 3)
					CHECK(bv_equivalent(isolated(iso), brute_ex_xy(src, n)));
			}
			fixture f = make(("ex x ex y (" + body(8, strict, g, o) + ").")
				.c_str());
			const auto iso = isolate(f);
			check_eliminated(iso, f);
			if (strict) check_atoms(iso.indep, { "a:bv[8] < b:bv[8]'.",
				"!(l:bv[8] < a:bv[8] + b:bv[8] + { 1 }:bv[8])." });
			else check_atoms(iso.indep, { "!(b:bv[8]' < a:bv[8]).",
				"!(l:bv[8] < a:bv[8] + b:bv[8])." });
		}
}

TEST_CASE("S37: x on both sides with one coefficient is an arc, against "
	"brute force at bv[3] and bv[4]")
{
	// Beside the window `x ≤ 1`, the arc of `a·x ⊞ t` WINDOW FM takes, its
	// length `F ⊟ a` or `a ⊟ 1` meeting WINDOW FM's conditions.
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const uint64_t half = uint64_t{1} << (n - 1);
		const std::string x = b.w("x"), t = b.w("t");
		for (uint64_t a : { uint64_t{1}, uint64_t{2}, half }) {
			const std::string ax = a == 1 ? x : x + " * " + b.k(a);
			const std::string lit = b.lt(ax + " + " + t, ax + " + " + t
				+ " + " + b.k(a));
			for (const std::string& l : { lit, "!(" + lit + ")" })
				check_taken(b.le(x, b.k(1)) + " && " + l, n);
		}
		// `2ⁿ⁻¹·x` against `−2ⁿ⁻¹·x` is one coefficient.
		const std::string hx = x + " * " + b.k(half);
		check_taken(b.le(x, b.k(1)) + " && " + b.lt(hx + " + " + t, t + " + "
			+ b.k(half) + " - " + hx), n);
	}
}

TEST_CASE("S37: x on both sides with the coefficient 2 is one scaled arc") {
	const std::string body = "!({ 3 }:bv[5] < x:bv[5]) "
		"&& x:bv[5] * { 2 }:bv[5] + t:bv[5] "
		"< x:bv[5] * { 2 }:bv[5] + t:bv[5] + { 9 }:bv[5]";
	check_taken(body, 5);
	const auto iso = disjunctions_off(body);
	REQUIRE(iso.has_value());
	check_atoms(iso->indep, { "t:bv[5] + { 6 }:bv[5] < { 29 }:bv[5]." });
}

TEST_CASE("S37: x on both sides beside partners of its side forms") {
	auto body = [](size_t n, bool right, bool left) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		std::string r = "x" + w + " + t" + w + " < x" + w + " + u" + w;
		if (right) r += " && !(h" + w + " < x" + w + " + u" + w + ")";
		if (left) r += " && !(x" + w + " + t" + w + " < w" + w + ")";
		return r;
	};
	// A partner on one side: FM over that side's form, ahead of the merge.
	for (size_t n : { size_t{3}, size_t{4} })
		for (bool right : { true, false }) check_taken(body(n, right, !right),
			n);
	{
		fixture f = make(ex_x(body(8, true, false)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, {
			"u:bv[8] - t:bv[8] - { 1 }:bv[8] < h:bv[8]." });
	}
	{
		fixture f = make(ex_x(body(8, false, true)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "w:bv[8] < t:bv[8] - u:bv[8]." });
	}
	SUBCASE("a partner on both sides: THE PAIR MERGE takes the left side") {
		for (size_t n : { size_t{3}, size_t{4} }) {
			const std::string src = body(n, true, true);
			CAPTURE(src);
			fixture f = make(ex_x(src).c_str());
			const auto iso = isolate(f);
			CHECK(iso.X.empty());
			CHECK(bv_equivalent(isolated(iso), brute_ex_x(src, n)));
		}
		fixture f = make(ex_x(body(8, true, true)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(t:bv[8] - u:bv[8] = { 0 }:bv[8]).",
			"!(t:bv[8] - u:bv[8] - { 1 }:bv[8] < w:bv[8]).",
			"!(h:bv[8] < w:bv[8] + u:bv[8] - t:bv[8]) "
				"|| !(t:bv[8] - w:bv[8] - u:bv[8] - { 1 }:bv[8] "
				"< t:bv[8] - w:bv[8] - u:bv[8])." });
	}
	SUBCASE("two literals sharing a side form: FM over it") {
		// `x ⊞ u` is the right side of the first and the left of the second.
		auto shared = [](size_t n) {
			const std::string w = ":bv[" + std::to_string(n) + "]";
			return "x" + w + " + t" + w + " < x" + w + " + u" + w + " && x" + w
				+ " + u" + w + " < x" + w + " + w" + w;
		};
		for (size_t n : { size_t{3}, size_t{4} }) check_taken(shared(n), n);
		fixture f = make(ex_x(shared(8)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		// The strict lower `u ⊟ t ⊟ 1` against the strict upper `u ⊟ w`.
		check_atoms(iso.indep, { "u:bv[8] - t:bv[8] < u:bv[8] - w:bv[8].",
			"u:bv[8] - t:bv[8] - { 1 }:bv[8] < u:bv[8] - w:bv[8]." });
	}
}

TEST_CASE("S37: x ⊞ y < x ⊞ z with y, and z, in the block") {
	SUBCASE("y under a product: x leaves, y stays") {
		fixture f = make("ex x ex y (x:bv[8] + y:bv[8] < x:bv[8] + z:bv[8] "
			"&& y:bv[8] * y:bv[8] = c:bv[8]).");
		const auto iso = isolate(f);
		CHECK(same_list(iso.X, { f.P[1] }));
		check_against_source(isolated(iso), f);
		check_atoms_under(ap::simplified_and_join<node_t>(iso.conjuncts),
			"ex y", { "y:bv[8] * y:bv[8] = c:bv[8]", "!(y:bv[8] = z:bv[8])" });
	}
	const std::string two = "x:bv[3] + y:bv[3] < x:bv[3] + z:bv[3] "
		"&& !(x:bv[3] + y:bv[3] < a:bv[3])";
	{
		fixture f = make(("ex x ex y (" + two + ").").c_str());
		const auto iso = isolate(f);
		CHECK(iso.X.empty());
		CHECK(bv_equivalent(isolated(iso), brute_ex_xy(two, 3)));
	}
	for (const char* src : {
		"ex x ex y (x:bv[8] + y:bv[8] < x:bv[8] + z:bv[8] "
			"&& !(x:bv[8] + y:bv[8] < a:bv[8])).",
		"ex x ex y ex z (x:bv[8] + y:bv[8] < x:bv[8] + z:bv[8] "
			"&& !(x:bv[8] + y:bv[8] < a:bv[8]) && !(z:bv[8] < b:bv[8]))." })
	{
		CAPTURE(src);
		fixture f = make(src);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(a:bv[8] = { 255 }:bv[8])." });
	}
}

TEST_CASE("S37: x on both sides of a half, and a degenerate atom") {
	auto split = [](size_t n) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		return "max(x" + w + " + t" + w + ", a" + w + ") < x" + w + " + u" + w;
	};
	// `x ⊞ t < x ⊞ t ⊟ 1` holds at `x ⊞ t = 0` alone.
	auto equation = [](size_t n) {
		const std::string w = ":bv[" + std::to_string(n) + "]";
		return "x" + w + " + t" + w + " < x" + w + " + t" + w + " - { 1 }" + w
			+ " && x" + w + " + v" + w + " < w" + w;
	};
	for (size_t n : { size_t{3}, size_t{4} })
		for (const std::string& src : { split(n), equation(n) }) {
			CAPTURE(src);
			fixture f = make(ex_x(src).c_str());
			const auto iso = isolate(f);
			CHECK(iso.X.empty());
			CHECK(bv_equivalent(isolated(iso), brute_ex_x(src, n)));
		}
	{
		fixture f = make(ex_x(split(8)).c_str());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		// Both halves have a lower end on `x ⊞ u`: FM's two LONE atoms.
		check_atoms(iso.indep, { "!(t:bv[8] - u:bv[8] = { 0 }:bv[8]).",
			"!(a:bv[8] = { 255 }:bv[8])." });
	}
	fixture f = make(ex_x(equation(8)).c_str());
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	check_atoms(iso.indep, { "!(w:bv[8] = { 0 }:bv[8]).",
		"v:bv[8] - t:bv[8] < w:bv[8] "
			"|| t:bv[8] - v:bv[8] < t:bv[8] - v:bv[8] - { 1 }:bv[8]." });
}

TEST_CASE("S37: x on both sides that stays declined") {
	for (const char* src : {
		// two coefficients
		"ex x (x:bv[8] + t:bv[8] < x:bv[8] * { 3 }:bv[8] + u:bv[8] "
			"&& !(x:bv[8] < h:bv[8])).",
		"ex x (x:bv[8] + t:bv[8] < u:bv[8] - x:bv[8] "
			"&& !(x:bv[8] < h:bv[8])).",
		// inside a negative tree
		"ex x (!(x:bv[8] + t:bv[8] < x:bv[8] + u:bv[8] "
			"&& x:bv[8] + v:bv[8] < w:bv[8]) && !(h:bv[8] < x:bv[8]))." })
	{
		check_declined(src);
	}
	SUBCASE("beside a pivot two coefficients at its valuation are read") {
		fixture f = make("ex x (x:bv[4] * { 2 }:bv[4] = { 2 }:bv[4] "
			"&& !(x:bv[4] = { 1 }:bv[4]) && x:bv[4] * { 2 }:bv[4] + t:bv[4] "
			"< x:bv[4] * { 6 }:bv[4] + u:bv[4]).");
		CHECK(safe_pass(f).has_value());
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "t:bv[4] + { 2 }:bv[4] < u:bv[4] "
			"+ { 6 }:bv[4]." });
	}
}

} // TEST_SUITE

// --- FM on one odd form ----------------------------------------------------------

TEST_SUITE("anti_prenex/eliminate/isolate: FM on one odd form") {

TEST_CASE("S38: every literal with an end in one odd group, against brute "
	"force at bv[3] and bv[4]")
{
	for (size_t n : { size_t{3}, size_t{4} }) {
		const words b{ n };
		const std::string x = b.w("x"), w = b.w("w"), t = b.w("t"),
			lo = b.w("lo"), hi = b.w("hi");
		const std::string f3 = x + " * " + b.k(3) + " + " + w;
		const std::string ft = x + " * " + b.k(3) + " + " + t;
		const std::string fu = x + " * " + b.k(3) + " + " + b.w("u");
		const std::string top = b.k((uint64_t{1} << n) - 1);
		for (const std::string& body : {
			// written ends, non-strict and strict
			b.le(lo, f3) + " && " + b.le(f3, hi),
			b.lt(lo, f3) + " && " + b.lt(f3, hi),
			// three ends on `x ⊞ w`
			b.lt(b.w("a"), x + " + " + w) + " && " + b.lt(b.w("c"), x + " + "
				+ w) + " && " + b.lt(x + " + " + w, hi),
			// a side end of `x` on both sides
			b.le(lo, ft) + " && " + b.le(ft, hi) + " && " + b.lt(ft, fu),
			// BOUNDARY ends at `0` and at `2ⁿ − 1`
			"!(" + f3 + " = " + b.k(0) + ") && " + b.le(f3, b.w("z")),
			"!(" + f3 + " = " + top + ") && " + b.lt(lo, f3),
			// the disequation's coefficient the negative of the form's
			"!(" + x + " * " + b.k(3) + " - " + w + " = " + b.k(0) + ") && "
				+ b.le(w + " - " + x + " * " + b.k(3), b.w("z")),
			// a disequation on the form `x` joins the group of `x ⊞ 5`
			"!(" + x + " + " + b.k(5) + " = " + b.k(0) + ") && " + x + " + "
				+ b.k(5) + " < " + b.w("u"),
			// `¬(x = 0)` is the upper end of `x ⊟ 1`
			"!(" + x + " = " + b.k(0) + ") && " + b.lt(b.w("u"), x + " - "
				+ b.k(1)),
			// the coefficient `2ⁿ − 1`
			b.le(lo, w + " - " + x) + " && " + b.lt(w + " - " + x, hi) })
		{
			check_monotone(body, n);
		}
	}
}

TEST_CASE("S38: what is written") {
	SUBCASE("two non-strict ends: one atom") {
		fixture f = make("ex x (!(x:bv[8] * { 3 }:bv[8] + w:bv[8] < lo:bv[8]) "
			"&& !(z:bv[8] < x:bv[8] * { 3 }:bv[8] + w:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(z:bv[8] < lo:bv[8])." });
	}
	SUBCASE("x on both sides beside two bounds") {
		fixture f = make("ex x (!(x:bv[8] * { 3 }:bv[8] + t:bv[8] < lo:bv[8]) "
			"&& !(hi:bv[8] < x:bv[8] * { 3 }:bv[8] + t:bv[8]) "
			"&& x:bv[8] * { 3 }:bv[8] + t:bv[8] "
			"< x:bv[8] * { 3 }:bv[8] + u:bv[8]).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(hi:bv[8] < lo:bv[8]).",
			"lo:bv[8] < t:bv[8] - u:bv[8]." });
	}
	SUBCASE("the BOUNDARY lower end 0") {
		fixture f = make("ex x (!(x:bv[8] * { 3 }:bv[8] + w:bv[8] = { 0 }:bv[8]) "
			"&& !(z:bv[8] < x:bv[8] * { 3 }:bv[8] + w:bv[8])).");
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(z:bv[8] = { 0 }:bv[8])." });
	}
	SUBCASE("¬(x = 0) beside u < x ⊟ 1") {
		fixture f = make("ex x (!(x:bv[8] = { 0 }:bv[8]) "
			"&& u:bv[8] < x:bv[8] - { 1 }:bv[8]).");
		bool unsafe = true;
		CHECK(all_pass(f, &unsafe).has_value());
		CHECK(!unsafe);
		const auto iso = isolate(f);
		check_eliminated(iso, f);
		check_atoms(iso.indep, { "!(u:bv[8] = { 255 }:bv[8]).",
			"!(u:bv[8] + { 1 }:bv[8] = { 255 }:bv[8])." });
	}
}

TEST_CASE("S38: the form x goes first") {
	// Each literal has an end on the form `x` and one on `x ⊞ t`.
	auto body = [](size_t n) {
		const words b{ n };
		const std::string x = b.w("x"), xt = x + " + " + b.w("t");
		return b.le(xt, x) + " && " + b.le(x, xt);
	};
	for (size_t n : { size_t{3}, size_t{4} }) check_monotone(body(n), n);
	fixture f = make(ex_x(body(8)).c_str());
	const auto iso = isolate(f);
	check_eliminated(iso, f);
	// On the form `x` the ends `⊟t` and `t′`; on `x ⊞ t` they are `t` and
	// `t ⊟ 1`, with no complement.
	check_atoms(iso.indep, { "!(t:bv[8]' < { 0 }:bv[8] - t:bv[8])." });
	CHECK(holds(iso.indep, tau::bf_neg));
}

TEST_CASE("S38: of two odd groups, a side of the first literal in content "
	"order")
{
	// Each literal has an end on `3 × x ⊞ t` and on `3 × x ⊞ u`; the result
	// does not hang on the order of the conjuncts.
	auto body = [](size_t n) {
		const words b{ n };
		const std::string ft = b.w("x") + " * " + b.k(3) + " + " + b.w("t"),
			fu = b.w("x") + " * " + b.k(3) + " + " + b.w("u");
		return b.lt(ft, fu) + " && " + b.le(ft, fu);
	};
	for (size_t n : { size_t{3}, size_t{4} }) check_monotone(body(n), n);
	fixture f = make(ex_x(body(8)).c_str());
	REQUIRE(f.conjuncts.size() == 2);
	fixture g = f;
	std::ranges::reverse(g.conjuncts);
	const auto iso = isolate(f), other = isolate(g);
	check_eliminated(iso, f);
	check_eliminated(other, g);
	CHECK(same(iso.indep, other.indep));
	// The first literal in content order is `¬(3 × x ⊞ u < 3 × x ⊞ t)`, its
	// left side `3 × x ⊞ u`: the strict lower `u ⊟ t ⊟ 1` against `2ⁿ − 1`,
	// where `3 × x ⊞ t` would give the strict upper `t ⊟ u` against `0`.
	check_atoms(iso.indep,
		{ "!(u:bv[8] - t:bv[8] - { 1 }:bv[8] = { 255 }:bv[8])." });
	CHECK(holds(iso.indep, tau::bf_t));
	CHECK(!holds(iso.indep, tau::bf_f));
}

TEST_CASE("S38: beside a stuck sibling, in the SAFE pass") {
	fixture f = make("ex x ex z (!(x:bv[8] * { 3 }:bv[8] + w:bv[8] "
		"< lo:bv[8]) && !(z:bv[8] < x:bv[8] * { 3 }:bv[8] + w:bv[8]) "
		"&& z:bv[8] * z:bv[8] = c:bv[8]).");
	const std::optional<tref> r = safe_pass(f);
	REQUIRE(r.has_value());
	CHECK(!ap::free_in<node_t>(*r, f.P[0]));
	bool unsafe = true;
	CHECK(all_pass(f, &unsafe).has_value());
	CHECK(!unsafe);
	const auto iso = isolate(f);
	CHECK(same_list(iso.X, { f.P[1] }));
	check_against_source(isolated(iso), f);
	check_atoms_under(ap::simplified_and_join<node_t>(iso.conjuncts), "ex z",
		{ "z:bv[8] * z:bv[8] = c:bv[8]", "!(z:bv[8] < lo:bv[8])" });
}

TEST_CASE("S38: declined") {
	SUBCASE("an even coefficient") {
		check_declined("ex x (a:bv[8] < x:bv[8] * { 2 }:bv[8] + t:bv[8] "
			"&& x:bv[8] * { 2 }:bv[8] + t:bv[8] < b:bv[8]).");
	}
	SUBCASE("a disequation opens no group, and reads no other value") {
		const monotone_only only;
		for (const char* src : {
			"ex x (!(x:bv[8] * { 3 }:bv[8] + w:bv[8] = { 0 }:bv[8]) "
				"&& !(z:bv[8] < x:bv[8] * { 3 }:bv[8] + v:bv[8])).",
			"ex x (!(x:bv[8] * { 3 }:bv[8] + w:bv[8] = { 5 }:bv[8]) "
				"&& !(z:bv[8] < x:bv[8] * { 3 }:bv[8] + w:bv[8]))." })
		{
			CAPTURE(src);
			fixture f = make(src);
			CHECK(!safe_pass(f).has_value());
		}
	}
}

} // TEST_SUITE
