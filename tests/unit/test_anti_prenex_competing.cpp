// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/eliminate/competing.h: §3 COUNT_COMPETING,
// the binders kept only for competing inequations, eliminated by counting the
// atoms of a bitvector type.
//
// The cases give the step what the elimination leaves, as
// `api::eliminate_quantifiers` does. Two claims each: no binder is left, or the
// binder is left where the step does not apply, and the result means what the
// input means, asked of the solver on every value of the free variables.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/anti_prenex.h"
#include "anti_prenex/eliminate/competing.h"
#include "test_anti_prenex_helpers.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

tref parse(const std::string& sample) {
	auto rr = get_nso_rr(sample.c_str());
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

size_t binder_count(tref n) {
	return tau::get(n).select_all(is_child_quantifier<node_t>).size();
}

/// Do `a` and `b` agree on every assignment of their free variables?
bool bv_equivalent(tref a, tref b) {
	const tref differ = tau::build_wff_or(
		tau::build_wff_and(a, tau::build_wff_neg(b)),
		tau::build_wff_and(tau::build_wff_neg(a), b));
	return bv_formula_sat_status<node_t>(differ).value_or(std::nullopt)
		== bv_sat_status::unsat;
}

/// `src` with every variable of the type `bv[width]` and `0` its zero.
std::string typed(std::string src, size_t width) {
	const std::string type = ":bv[" + std::to_string(width) + "]";
	std::string out;
	for (size_t i = 0; i < src.size(); ++i) {
		const char ch = src[i];
		const bool alone = (i == 0 || !std::isalnum(src[i - 1]))
			&& (i + 1 == src.size() || !std::isalnum(src[i + 1]));
		if (alone && ch == '0') out += "{ 0 }" + type;
		else if (alone && std::isalpha(ch)) out += ch + type;
		else out += ch;
	}
	return out;
}

/// The pipeline on `src` over `bv[width]`: `binders` are left, and the result
/// is equivalent.
tref check_result(const char* src, size_t width, size_t binders) {
	const std::string text = typed(src, width);
	CAPTURE(text);
	const tref in = parse(text);
	auto r = ap::anti_prenex<node_t>(in);
	REQUIRE(r.has_value());
	const tref got = ap::count_competing<node_t>(r.value());
	CAPTURE(tau::get(got).to_str());
	CHECK(binder_count(got) == binders);
	CHECK(bv_equivalent(got, in));
	return got;
}

} // namespace

TEST_SUITE("anti_prenex/competing") {

TEST_CASE("P1: the partitions of a set") {
	using ap::competing_detail::partitions;
	CHECK(partitions(0).size() == 1);
	CHECK(partitions(1).size() == 1);
	CHECK(partitions(2).size() == 2);
	CHECK(partitions(3).size() == 5);
	for (const auto& p : partitions(3)) {
		size_t all = 0;
		for (size_t c : p) {
			CHECK((all & c) == 0);
			all |= c;
		}
		CHECK(all == 7);
	}
}

TEST_CASE("C1: two inequations that want both values of a variable") {
	// `a` and `b` nonzero is not enough: they need two bits together.
	for (size_t width : { 1u, 2u, 3u, 8u })
		check_result("ex x (!((x & a) = 0) && !((x' & b) = 0)).",
			width, 0);
	// The answer the atomless rule would give is wrong.
	CHECK(!bv_equivalent(parse(typed(
		"ex x (!((x & a) = 0) && !((x' & b) = 0)).", 3)),
		parse(typed("!(a = 0) && !(b = 0).", 3))));
}

TEST_CASE("C2: an equation bounds the values that compete") {
	for (size_t width : { 1u, 2u, 3u }) {
		check_result("ex x ((x & c) = 0 && !((x & a) = 0) "
			"&& !((x' & b) = 0)).", width, 0);
		check_result("ex x ((x & c) = 0 && (x' & d) = 0 "
			"&& !((x & a) = 0) && !((x' & b) = 0)).", width, 0);
		// One bit can serve both: they meet where `x` is 1.
		check_result("ex x (!((x & a) = 0) "
			"&& !(((x' & b) | (x & c)) = 0)).", width, 0);
	}
}

TEST_CASE("C3: three inequations") {
	for (size_t width : { 1u, 2u, 3u, 4u }) {
		check_result("ex x (!((x & a) = 0) && !((x & b) = 0) "
			"&& !((x' & c) = 0)).", width, 0);
		check_result("ex x ((x & d) = 0 && !((x & a) = 0) "
			"&& !((x' & b) = 0) && !((x' & c) = 0)).", width, 0);
	}
}

TEST_CASE("C4: a run of two variables is one block") {
	for (size_t width : { 1u, 2u, 3u })
		check_result("ex x ex y ((x & y) = 0 && !((x & a) = 0) "
			"&& !((y & b) = 0) && !((x' & y' & c) = 0)).", width, 0);
}

TEST_CASE("C5: a universal run is the dual, equations competing") {
	for (size_t width : { 1u, 2u, 3u }) {
		check_result("all x ((x & a) = 0 || (x' & b) = 0).", width, 0);
		check_result("all x (!((x & c) = 0) || (x & a) = 0 "
			"|| (x' & b) = 0).", width, 0);
	}
}

TEST_CASE("C6: a disjunction is distributed over") {
	for (size_t width : { 1u, 2u, 3u })
		check_result("ex x (!((x & a) = 0) && (!((x' & b) = 0) "
			"|| !((x' & c) = 0) && (x & d) = 0)).", width, 0);
}

TEST_CASE("C7: beside what does not hold the variable") {
	check_result("d = 0 || ex x (!((x & a) = 0) && !((x' & b) = 0)).", 3, 0);
	check_result("!(ex x (!((x & a) = 0) && !((x' & b) = 0))) && !(d = 0).",
		3, 0);
}

TEST_CASE("D1: more than three inequations keep the binder") {
	check_result("ex x (!((x & a) = 0) && !((x & b) = 0) "
		"&& !((x' & c) = 0) && !((x' & d) = 0)).", 4, 1);
}

TEST_CASE("D2: a run below another keeps both") {
	// The subtraction would stand below `∀y`.
	const tref in = parse(typed("all y ex x (!((x & a & y) = 0) "
		"&& !((x' & b) = 0) || !((y & c) = 0)).", 3));
	auto r = ap::anti_prenex<node_t>(in);
	REQUIRE(r.has_value());
	const tref got = ap::count_competing<node_t>(r.value());
	CHECK(bv_equivalent(got, in));
	// Two binders came out of the elimination, and both stay.
	CHECK(binder_count(got) == binder_count(r.value()));
}

TEST_CASE("A1: an atomless type never comes this far") {
	auto r = ap::anti_prenex<node_t>(parse(
		"ex x (x:sbf & a:sbf != 0 && x:sbf' & b:sbf != 0)."));
	REQUIRE(r.has_value());
	CHECK(matches_wff_mod_and_or(ap::count_competing<node_t>(r.value()),
		"a:sbf != 0 && b:sbf != 0"));
}

TEST_CASE("S1: an answer's spelling is read and kept") {
	// `t ≠ 0` and `¬(t = 0)` are one literal, and the result says `≠`.
	const tref in = parse(typed("ex x ((x & a) != 0 && (x' & b) != 0).", 4));
	const tref got = ap::count_competing<node_t>(in);
	CHECK(binder_count(got) == 0);
	CHECK(bv_equivalent(got, in));
	CHECK(tau::get(got).select_all(is<node_t, tau::wff_neg>).empty());
	// Nothing to replace: the same node.
	CHECK(tau::subtree_equals(ap::count_competing<node_t>(got), got));
}

} // TEST_SUITE
