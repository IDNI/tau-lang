// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/witness/common_choice.h: §6
// TRY_COMMON_CHOICE, the atomless rule for one variable wherever it is exact.
// Spec: anti_prenex.md §6 (TRY_COMMON_CHOICE, the conjunction's ladder), §7
// (the tier-1 lemma, HORN_PARTS).
//
// Every case calls the step DIRECTLY on a parsed `∃P.ψ`, normalised and
// prepared as phase 4 meets it. Three claims per case: whether the rule
// applies, that a result holds the variable no more, and that it is right —
// by the solver over bitvectors (`bv_equivalent`), by the formula worked out
// by hand over the atomless type. Where the rule must decline, the rewrite it
// would have made is shown wrong, so that the condition is seen to be needed.
//
// The ring sum is `^`: Tau parses `+` as arithmetic.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/push/push_block.h"
#include "anti_prenex/witness/common_choice.h"
#include "anti_prenex/normalisers/nnf.h"
#include "anti_prenex/driver/driver.h"
#include "test_anti_prenex_helpers.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using th = term_handle<node_t>;

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

/// Every formula binder of `n`, nested ones included.
size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

/// The formula with every stored BDD spelled out.
tref finished(tref n) { return th::convert_to_tau_terms(n); }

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

/// A parsed `∃P.ψ`: the block OUTERMOST FIRST, the component's ctx over it,
/// and `ψ` normalised and prepared.
struct fixture {
	tref quantified = nullptr;
	ap::block P;
	ap::ctx<node_t> c;
	tref clause = nullptr;
};

fixture make(const char* src) {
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

/// The rule on the innermost block variable, as the ladder asks it.
std::optional<tref> chosen(fixture& f) {
	return ap::try_common_choice<node_t>(f.P.back(), f.clause, f.P,
		ap::ex_distributes_over_negatives<node_t>(
			ap::types_of<node_t>(f.P)), f.c);
}

/// The rule applies to the one-variable bitvector block of @p src and its
/// result is `∃x.ψ`, no binder left; the push finds the same.
void check_applies(const char* src) {
	CAPTURE(src);
	fixture f = make(src);
	REQUIRE(f.P.size() == 1);
	const std::optional<tref> got = chosen(f);
	REQUIRE(got.has_value());
	CHECK(!ap::fv_meets<node_t>(*got, f.P));
	CHECK(binder_count(*got) == 0);
	CHECK(bv_equivalent(*got, f.quantified));
	const tref pushed = ap::push_block<node_t>(f.clause, f.P, f.c);
	CHECK(binder_count(pushed) == 0);
	CHECK(bv_equivalent(pushed, f.quantified));
}

/// The rule declines on @p src, and the push is right without it.
void check_declines(const char* src) {
	CAPTURE(src);
	fixture f = make(src);
	CHECK(!chosen(f).has_value());
	CHECK(bv_equivalent(ap::push_block<node_t>(f.clause, f.P, f.c),
		f.quantified));
}

} // namespace

TEST_SUITE("anti_prenex/common_choice") {

TEST_CASE("H1: one negative over any number of equations, the Horn clause") {
	check_applies("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2]' & b:bv[2] = { 0 }:bv[2] "
		"&& !(x:bv[2] ^ c:bv[2] = { 0 }:bv[2])).");
	// No equation at all: the whole range is free.
	check_applies("ex x (!((x:bv[2] & a:bv[2]) | (x:bv[2]' & b:bv[2]) "
		"= { 0 }:bv[2])).");
}

TEST_CASE("H2: the members of a disjunction never compete") {
	// Each DNF clause holds one of the two negatives.
	check_applies("ex x (x:bv[2] & c:bv[2] = { 0 }:bv[2] "
		"&& (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"|| !(x:bv[2]' & b:bv[2] = { 0 }:bv[2]))).");
}

TEST_CASE("N1: two conjoined negatives that want both values decline") {
	// Where one element is left to both, `a·b` a single bit, the conditions
	// hold one by one and no `x` serves the two.
	check_declines("ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2])).");
	CHECK(!bv_equivalent(
		parse("ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
			"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2]))."),
		parse("!(a:bv[2] = { 0 }:bv[2]) "
			"&& !(b:bv[2] = { 0 }:bv[2]).")));
	// The competition may sit deeper, one side under a disjunction.
	check_declines("ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& (!(x:bv[2]' & b:bv[2] = { 0 }:bv[2]) "
		"|| d:bv[2] = { 0 }:bv[2])).");
	// Over one bit `h ≠ 0` is the equation `h = 1`: nothing is left to
	// compete, and the rule applies.
	check_applies("ex x (!(x:bv[1] & a:bv[1] = { 0 }:bv[1]) "
		"&& !(x:bv[1]' & b:bv[1] = { 0 }:bv[1])).");
}

TEST_CASE("N2: two Horn clauses under one quantifier are no Horn step") {
	// `(x = 0 → a = 0) ∧ (x′ = 0 → b = 0)`. Each clause is Horn, yet a DNF
	// clause of the two holds two inequations. Where one element has room
	// for a nonzero `x` with a nonzero complement the formula holds; over
	// one bit it says that `a` or `b` is `0`.
	const char* one_bit = "ex x ((!(x:bv[1] = { 0 }:bv[1]) "
		"|| a:bv[1] = { 0 }:bv[1]) "
		"&& (!(x:bv[1]' = { 0 }:bv[1]) || b:bv[1] = { 0 }:bv[1])).";
	check_declines(one_bit);
	CHECK(bv_equivalent(parse(one_bit),
		parse("a:bv[1] = { 0 }:bv[1] || b:bv[1] = { 0 }:bv[1].")));
	check_declines("ex x ((!(x:bv[2] = { 0 }:bv[2]) "
		"|| a:bv[2] = { 0 }:bv[2]) "
		"&& (!(x:bv[2]' = { 0 }:bv[2]) || b:bv[2] = { 0 }:bv[2])).");
	// The same two clauses, each region cut down by a constant: where the
	// regions meet in one element the atomless answer is wrong.
	check_declines("ex x ((!(x:bv[2] & c:bv[2] = { 0 }:bv[2]) "
		"|| a:bv[2] = { 0 }:bv[2]) "
		"&& (!(x:bv[2]' & c:bv[2] = { 0 }:bv[2]) "
		"|| b:bv[2] = { 0 }:bv[2])).");
}

TEST_CASE("U1: any number of negatives that want one value") {
	// All grow with `x`: its greatest value `c′` serves every one.
	check_applies("ex x (x:bv[2] & c:bv[2] = { 0 }:bv[2] "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] | d:bv[2] = { 0 }:bv[2])).");
	// All shrink.
	check_applies("ex x (x:bv[2]' & c:bv[2] = { 0 }:bv[2] "
		"&& !(x:bv[2]' & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & b:bv[2] = { 0 }:bv[2])).");
}

TEST_CASE("U2: the wants are read on the free region alone") {
	// `x ^ a` neither grows nor shrinks, but `x·a = 0` leaves `a′` free and
	// there it is `x`.
	check_applies("ex x (x:bv[2] & a:bv[2] = { 0 }:bv[2] "
		"&& !(x:bv[2] ^ a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).");
	// Values wanted on two disjoint regions, 1 on `a` and 0 on `a′`.
	check_applies("ex x (!(x:bv[2] & a:bv[2] & b:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2]' & a:bv[2]' & d:bv[2] = { 0 }:bv[2])).");
}

TEST_CASE("P1: a positive below a disjunction wants a value like any other") {
	// Both want 0.
	check_applies("ex x (!(x:bv[2]' & a:bv[2] = { 0 }:bv[2]) "
		"&& (x:bv[2] & b:bv[2] = { 0 }:bv[2] "
		"|| d:bv[2] = { 0 }:bv[2])).");
	// The negative wants 1 where the positive wants 0.
	check_declines("ex x (!(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& (x:bv[2] & b:bv[2] = { 0 }:bv[2] "
		"|| d:bv[2] = { 0 }:bv[2])).");
	// Two conjoined disjunctions of positives.
	check_applies("ex x ((x:bv[2] & a:bv[2] = { 0 }:bv[2] "
		"|| b:bv[2] = { 0 }:bv[2]) "
		"&& (x:bv[2] & d:bv[2] = { 0 }:bv[2] "
		"|| x:bv[2] & e:bv[2] = { 0 }:bv[2])).");
}

TEST_CASE("D1: what is no equation declines where it holds the variable") {
	check_declines("ex x (x:bv[2] < a:bv[2] "
		"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2])).");
	// Beside the variable it comes back as it stands.
	check_applies("ex x (a:bv[2] < b:bv[2] "
		"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2])).");
}

TEST_CASE("B1: a block variable beside the chosen one stays bound") {
	fixture f = make("ex y ex x (x:bv[2] & y:bv[2]' = { 0 }:bv[2] "
		"&& !(x:bv[2] & a:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] & b:bv[2] = { 0 }:bv[2]) "
		"&& !(y:bv[2]' & c:bv[2] = { 0 }:bv[2])).");
	const std::optional<tref> got = chosen(f);
	REQUIRE(got.has_value());
	CHECK(!ap::fv_meets<node_t>(*got, ap::block{ f.P.back() }));
	CHECK(ap::fv_meets<node_t>(*got, ap::block{ f.P.front() }));
	CHECK(bv_equivalent(ap::rewrap<node_t>(*got,
		ap::block{ f.P.front() }), f.quantified));
}

TEST_CASE("A1: over an atomless type two negatives split the region") {
	fixture f = make("ex x (x c = 0 && x a != 0 && x' b != 0).");
	const std::optional<tref> got = chosen(f);
	REQUIRE(got.has_value());
	CHECK(binder_count(*got) == 0);
	CHECK(matches_wff_mod_and_or(finished(*got),
		"!(a c' = 0) && !(b = 0)"));
}

TEST_CASE("A3: over an atomless type two Horn clauses do not compete") {
	// The formula of N2: an element and its complement can both be nonzero.
	fixture f = make("ex x ((x != 0 || a = 0) && (x' != 0 || b = 0)).");
	const std::optional<tref> got = chosen(f);
	REQUIRE(got.has_value());
	CHECK(tau::get(finished(*got)).equals_T());
}

TEST_CASE("A2: over an atomless type a positive competes as anywhere") {
	// `x·y = 0` wants 0 where `x·z ≠ 0` wants 1, on `y·z`.
	fixture f = make("ex x ((x y = 0 || x w = 0) && x z != 0).");
	CHECK(!chosen(f).has_value());
}

} // TEST_SUITE
