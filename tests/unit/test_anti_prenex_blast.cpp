// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/eliminate/ask.h and blast.h: §7 ASK, the
// entry's warning for its cut-off (§3), and §7 DECIDE_FINITE with BIT_BLAST
// fused into its BDD sweep. Spec: anti_prenex.md
// §7 ("Finite — the router" for ASK, "Finite (pure Boolean)" for the blast,
// its narrowing and the sweep), §1 (`qbf_node_max`, `solver_memo`,
// `qbf_memo`, cache scope).
//
// Every query is CLOSED and PARSED with `get_nso_rr`, so inference types its
// variables, and its terms are plain; the chain queries alone are built with
// the library's chain constructor. The ring sum is `^`: Tau parses `+` as
// arithmetic, which the sweep reads when it is LINEAR (§1). A negative
// literal is spelled `!(l = r)`, the one negative shape the blast reads
// (invariant 4); a `bf_neq` is FAIL. Each case's ctx is `for_component` over
// the query's outermost block. R13 names the case of
// test_anti_prenex_regression.cpp whose query B2 and B7 decide.
//
// The observables are the answers, the delta of `taint_count` — global and
// never reset — and in Release (`TAU_CACHE`) the two tables through `lookup`.
//
// THE TURNS. `decide_finite` lets the solver and the sweep take turns, the
// solver first (§7). A case that tests the sweep itself switches the turns
// off (`solver_turns_guard`), which leaves the sweep first and the solver
// after it; every other case runs with the default list.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "test_anti_prenex_helpers.h"
#include "anti_prenex/eliminate/blast.h"
#include "anti_prenex/anti_prenex.h"
#include "tau_memory_budget.h"

#include <chrono>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

using tb = tau_term_bdd<node_t>;

tref parse(const char* sample) {
	auto rr = get_nso_rr(sample);
	REQUIRE(rr.has_value());
	return rr.value().main->get();
}

/// The ctx of the query's outermost block — its leading run of binders of
/// one kind.
ap::ctx<node_t> ctx_of(tref q) {
	ap::block P;
	const bool ex = is_child<node_t>(q, tau::wff_ex);
	tref n = q;
	while (is_child_quantifier<node_t>(n)
		&& is_child<node_t>(n, tau::wff_ex) == ex)
	{
		P.push_back(tau::trim_right_sibling(ap::binder_var<node_t>(n)));
		n = tau::trim_right_sibling(ap::binder_body<node_t>(n));
	}
	REQUIRE(!P.empty());
	return ap::ctx<node_t>::for_component(P, false);
}

std::optional<bool> decide(tref q) {
	auto c = ctx_of(q);
	return ap::decide_finite<node_t>(q, c);
}

/// @p k with its first @p n binders flipped.
tref dual_of(tref k, size_t n) {
	ap::block run;
	tref body = k;
	const auto kind = ap::binder_kind<node_t>(k);
	for (size_t i = 0; i < n; ++i) {
		run.push_back(tau::trim_right_sibling(ap::binder_var<node_t>(body)));
		body = tau::trim_right_sibling(ap::binder_body<node_t>(body));
	}
	return ap::rewrap<node_t>(body, run, kind == tb::all ? tb::ex : tb::all);
}

/// `qbf_node_max` for the scope of one case, restored on the way out. A ctx
/// copies the knob at setup, so a ctx made under the guard carries it.
struct qbf_node_max_guard {
	const size_t saved = ap::qbf_node_max;
	explicit qbf_node_max_guard(size_t v) { ap::qbf_node_max = v; }
	~qbf_node_max_guard() { ap::qbf_node_max = saved; }
};

/// The full-table flag raised for the scope of one block, lowered on the way
/// out.
struct table_full_guard {
	table_full_guard() { bdd_node_table_exhausted = true; }
	~table_full_guard() { bdd_node_table_exhausted = false; }
};

/// `∃x (∀_y (x·y) = 0)` over bv[@p width], built with the library's chain
/// constructor; the solver and the sweep both read it.
tref chain_query(size_t width = 2) {
	const size_t type = bv_type_id<node_t>(width);
	const tref x = tau::build_variable("x", type);
	const tref y = tau::build_variable("y", type);
	const tref xy = tau::build_bf_and(tau::build_bf_variable("x", type),
		tau::build_bf_variable("y", type));
	const tref chain = tb::build_functional_quantifiers(
		{ { y, tb::all } }, xy);
	REQUIRE(tau::get(chain).child_is(tau::bf_fall));
	return tau::build_wff_ex(x, build_bf_eq_0<node_t>(chain), false);
}

std::optional<ap::answer> linear_answer(tref k) {
	return ap::lookup<node_t, ap::table::solver_memo>({ k, closed_decision::linear });
}

/// Record that the solver gave up on @p k, as `ask` does when the algebra gives
/// no verdict: `decide_finite` then leaves @p k to the sweep.
void solver_gave_up_on(tref k) {
	REQUIRE(!linear_answer(k).has_value());
	ap::store<node_t, ap::table::solver_memo>({ k, closed_decision::linear },
		ap::answer::unknown);
}

/// `x ≠ 0` for every variable named in @p names and `x·y = 0` for every pair
/// of them, all of bv[@p width]: nonempty pairwise disjoint elements, as
/// conjuncts ending in `&&`.
std::string disjoint(const std::string& names, size_t width) {
	const std::string type = ":bv[" + std::to_string(width) + "]";
	auto var = [&type](char x) { return std::string(1, x) + type; };
	std::string q;
	for (char x : names) q += "!(" + var(x) + " = { 0 }" + type + ") && ";
	for (size_t i = 0; i < names.size(); ++i)
		for (size_t j = i + 1; j < names.size(); ++j)
			q += var(names[i]) + " & " + var(names[j]) + " = { 0 }"
				+ type + " && ";
	return q;
}

/// R13's query, `∃x (x ≠ 0 ∧ x ≠ 1)` over bv[1], each `≠` spelled `¬(=)`.
const char* const r13 =
	"ex x (!(x:bv[1] = { 0 }:bv[1]) && !(x:bv[1] = { 1 }:bv[1])).";

} // namespace

TEST_SUITE("anti_prenex/eliminate/blast") {

// --- ASK ------------------------------------------------------------------------

TEST_CASE("A1: ASK answers sat and unsat, and reads a chain") {
	CHECK(ap::ask<node_t>(parse("ex x (x:bv[2] = { 0 }:bv[2])."))
		== ap::answer::sat);
	// R13 as the solver reads it, `≠` and all.
	CHECK(ap::ask<node_t>(parse("ex x (x:bv[1] != { 0 }:bv[1] "
		"&& x:bv[1] != { 1 }:bv[1]).")) == ap::answer::unsat);
	// A chain translates bit by bit: `x ← 0` satisfies this one. A free
	// variable in the query trips ask's Debug assertion.
	CHECK(ap::ask<node_t>(chain_query()) == ap::answer::sat);
}

TEST_CASE("A2: ASK asks the one algebra owning every type of the query") {
	// Two widths of one algebra: bv decides.
	CHECK(ap::ask<node_t>(parse("ex x ex y (x:bv[2] = { 1 }:bv[2] "
		"&& y:bv[4] = { 9 }:bv[4]).")) == ap::answer::sat);
	// A bitvector beside a `tau` variable: no single owner, `unknown`.
	CHECK(ap::ask<node_t>(parse("ex x ex y (x:bv[2] = { 1 }:bv[2] "
		"&& y = 0).")) == ap::answer::unknown);
}

// --- the budget -------------------------------------------------------------------

TEST_CASE("B7: a spent budget hands the query to the solver, which decides it") {
	const tref q = parse(r13);
	[[maybe_unused]] const tref k = ap::canonicalise_binder_ids<node_t>(q);
	qbf_node_max_guard g(0);
	auto c = ctx_of(q);
#ifdef TAU_CACHE
	REQUIRE(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
	REQUIRE(!linear_answer(k).has_value());
#endif
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(q, c) == false);
	CHECK(ap::taint_count<node_t>() == before);
#ifdef TAU_CACHE
	// The solver's verdict, not the sweep's.
	CHECK(linear_answer(k) == ap::answer::unsat);
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
	// B2 asks the same query and has to reach the sweep.
	ap::flush_solver_dependent<node_t>();
}

#ifdef TAU_CACHE
TEST_CASE("B8: a spent budget and a solver that gave up on the query taint") {
	const tref q = chain_query(5);
	solver_gave_up_on(q);
	qbf_node_max_guard g(0);
	auto c = ctx_of(q);
	const size_t before = ap::taint_count<node_t>();
	CHECK(!ap::decide_finite<node_t>(q, c).has_value());
	CHECK(ap::taint_count<node_t>() == before + 1);
}
#endif

TEST_CASE("B14: a capped sweep is nothing, and the same query sweeps "
	"uncapped") {
	using engine = ap::blast_detail::engine;
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x, y (x:bv[5] & y:bv[5] = { 3 }:bv[5] "
		"&& !(x:bv[5] = y:bv[5]))."));
	{
		qbf_node_max_guard g(0);
		auto c = ctx_of(k);
		CHECK(!ap::blast_detail::sweep<node_t>(k, c).has_value());
		// The sweep's scope leaves the cap's flag lowered.
		CHECK(!engine::node_cap_reached);
		// x = 3, y = 7: the solver's verdict, in its own table.
		CHECK(ap::decide_finite<node_t>(k, c) == true);
	}
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
	ap::flush_solver_dependent<node_t>();
	{
		const solver_turns_guard off;
		CHECK(decide(k) == true);
	}
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(k) == true);
#endif
}

TEST_CASE("B17: a LINEAR query past the budget is the solver's, which decides "
	"it") {
	// `11·x = 7` over bv[6] at `x = 53`; `x ⊞ x = 1` over bv[4] never, a
	// double being even. The capped call asks the solver, untainted, and
	// the same query sweeps uncapped to the same verdict.
	struct row { const char* q; bool truth; };
	const row rows[] = {
		{ "ex x (x:bv[6] * { 11 }:bv[6] = { 7 }:bv[6]).", true },
		{ "ex x (x:bv[4] + x:bv[4] = { 1 }:bv[4]).", false } };
	for (const row& r : rows) {
		INFO(std::string(r.q));
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(r.q));
		{
			qbf_node_max_guard g(0);
			auto c = ctx_of(k);
			const size_t before = ap::taint_count<node_t>();
			CHECK(ap::decide_finite<node_t>(k, c) == r.truth);
			CHECK(ap::taint_count<node_t>() == before);
		}
#ifdef TAU_CACHE
		CHECK(linear_answer(k)
			== (r.truth ? ap::answer::sat : ap::answer::unsat));
		CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
		ap::flush_solver_dependent<node_t>();
		{
			const solver_turns_guard off;
			CHECK(decide(k) == r.truth);
		}
#ifdef TAU_CACHE
		CHECK(ap::lookup<node_t, ap::table::qbf_memo>(k) == r.truth);
#endif
	}
}

TEST_CASE("B20: past the budget an alternating LINEAR query is posed the "
	"owner's decision for LINEAR content") {
	// Every odd x is no double; `y = 5 ⊟ x` exists for every x. The capped
	// call's verdict is the linear decision's, and the plain one agrees.
	struct row { const char* q; bool truth; };
	const row rows[] = {
		{ "all x ex y (y:bv[7] + y:bv[7] = x:bv[7]).", false },
		{ "all x ex y (x:bv[7] + y:bv[7] = { 5 }:bv[7]).", true } };
	for (const row& r : rows) {
		INFO(std::string(r.q));
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(r.q));
		const size_t type = tau::get(ap::binder_var<node_t>(k)).get_ba_type();
		auto linear = pack_decide_closed<node_t>(type, k,
			closed_decision::linear);
		REQUIRE_FALSE(linear.has_error());
		REQUIRE(std::move(linear).value_or(std::nullopt) == r.truth);
		{
			qbf_node_max_guard g(0);
			auto c = ctx_of(k);
			const size_t before = ap::taint_count<node_t>();
			CHECK(ap::decide_finite<node_t>(k, c) == r.truth);
			CHECK(ap::taint_count<node_t>() == before);
		}
#ifdef TAU_CACHE
		CHECK(linear_answer(k)
			== (r.truth ? ap::answer::sat : ap::answer::unsat));
		CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
		ap::flush_solver_dependent<node_t>();
		CHECK(ap::ask<node_t>(k) == (r.truth ? ap::answer::sat
			: ap::answer::unsat));
		ap::flush_solver_dependent<node_t>();
	}
}

TEST_CASE("B15: the full-table flag stops a sweep, which leaves it raised") {
	// Every memoised operation answers F while it stands, so nothing is
	// swept; lowering it is a unit-of-work boundary's, here the case's.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (!(x:bv[3] & { 6 }:bv[3] = { 0 }:bv[3]) "
		"&& x:bv[3] & { 1 }:bv[3] = { 0 }:bv[3])."));
	auto c = ctx_of(k);
	bdd_node_table_exhausted = true;
	const bool swept = ap::blast_detail::sweep<node_t>(k, c).has_value();
	const bool still_raised = bdd_node_table_exhausted;
	bdd_node_table_exhausted = false;
	CHECK(!swept);
	CHECK(still_raised);
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
	// x = 2: x·110 ≠ 0 and x·001 = 0.
	CHECK(decide(k) == true);
}

TEST_CASE("B13: the budget stops a sweep inside the operation that would pass it") {
	const solver_turns_guard off;
	using engine = ap::blast_detail::engine;
	const tref q = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x, y, z (x:bv[4] & y:bv[4] = z:bv[4] "
		"&& !(x:bv[4] | y:bv[4] = z:bv[4]) && !(z:bv[4] = { 0 }:bv[4]))."));
	// Every budget starts at the shared leaf. Each failure must stop
	// exactly at its own cap, including in the middle of an operation.
	std::optional<ap::blast_detail::swept> r;
	for (size_t budget = 0; !r && budget < 1000; ++budget) {
		qbf_node_max_guard g(budget);
		auto c = ctx_of(q);
		r = ap::blast_detail::sweep<node_t>(q, c);
		CHECK(engine::V.size() <= 1 + budget);
		if (!r) CHECK(engine::V.size() == 1 + budget);
	}
	REQUIRE(r.has_value());
	CHECK(r->truth);
}

// --- the sweep ------------------------------------------------------------------

TEST_CASE("B1: a closed existential is true") {
	const solver_turns_guard off;
	CHECK(decide(parse("ex x (x:bv[2] = { 0 }:bv[2]).")) == true);
}

TEST_CASE("B2: two negatives compete for the atoms of a small algebra") {
	const solver_turns_guard off;
	// Over bv[1] both are nonzero only if x is neither 0 nor 1.
	const tref q = parse(r13);
	CHECK(decide(q) == false);
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(
		ap::canonicalise_binder_ids<node_t>(q)) == false);
#endif
	// Over bv[2] the elements 1 and 2 are left.
	CHECK(decide(parse("ex x (!(x:bv[2] = { 0 }:bv[2]) "
		"&& !(x:bv[2] = { 3 }:bv[2])).")) == true);
}

TEST_CASE("B3: an alternation is decided whole") {
	const solver_turns_guard off;
	// y = x′ meets both equations for every x.
	CHECK(decide(parse("all x ex y (x:bv[2] & y:bv[2] = { 0 }:bv[2] "
		"&& x:bv[2] | y:bv[2] = { 3 }:bv[2]).")) == true);
}

TEST_CASE("B4: the sweep reads a constant's bits and the ring sum") {
	const solver_turns_guard off;
	// x·10 = 10 holds for x ∈ {10, 11}, not for x = 00.
	CHECK(decide(parse("ex x (x:bv[2] & { 2 }:bv[2] = { 2 }:bv[2]).")) == true);
	CHECK(decide(parse("all x (x:bv[2] & { 2 }:bv[2] = { 2 }:bv[2]).")) == false);
	// x ⊕ 01 = 0 at x = 01.
	CHECK(decide(parse("ex x (x:bv[2] ^ { 1 }:bv[2] = { 0 }:bv[2]).")) == true);
}

TEST_CASE("B5: the sweep decides a unit nested inside the matrix") {
	const solver_turns_guard off;
	// By hand: y = 0 meets `y·x = 0` and every other y meets `y ≠ 0`, so the
	// inner ∀y holds for every x and the query is ∃x (x ≠ 0): true.
	CHECK(decide(parse("ex x (!(x:bv[2] = { 0 }:bv[2]) && all y ("
		"y:bv[2] & x:bv[2] = { 0 }:bv[2] || !(y:bv[2] = { 0 }:bv[2]))).")
		) == true);
}

TEST_CASE("B6: the sweep reads a functional quantifier in the query") {
	const solver_turns_guard off;
	// ∀_y (x·y) = (x·0)·(x·1) = 0, so the equation holds for every x.
	CHECK(decide(chain_query()) == true);
}

TEST_CASE("B9: arithmetic outside the LINEAR operators is FAIL, never a "
	"verdict") {
	const solver_turns_guard off;
	// A product with no constant side. The call fails and taints, neither
	// the sweep nor the solver records anything, and the scope lowers the
	// flag again.
	const tref q = parse("ex x (x:bv[2] * x:bv[2] = { 1 }:bv[2]).");
	auto c = ctx_of(q);
	const size_t before = ap::taint_count<node_t>();
	{
		const ap::call_scope call(
			std::chrono::steady_clock::duration::max());
		CHECK(!ap::decide_finite<node_t>(q, c).has_value());
		CHECK(ap::call_failed());
	}
	CHECK(!ap::call_failed());
	CHECK(ap::taint_count<node_t>() == before + 1);
	CHECK(!ap::blast_detail::engine::node_cap_reached);
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(q).has_value());
	CHECK(!linear_answer(q).has_value());
#endif
}

// An equation's slices are shifted copies of one node, conjoined by the
// engine's and_many; B10 and B11 guard verdicts that hinge on it.

TEST_CASE("B10: six nonempty pairwise disjoint elements do not fit in bv[5]") {
	const solver_turns_guard off;
	const std::string v = "abcdef";
	auto var = [](char x) { return std::string(1, x) + ":bv[5]"; };
	std::string q = "ex a, b, c, d, e, f (";
	for (char x : v) q += "!(" + var(x) + " = { 0 }:bv[5]) && ";
	for (size_t i = 0; i < v.size(); ++i)
		for (size_t j = i + 1; j < v.size(); ++j)
			q += var(v[i]) + " & " + var(v[j]) + " = { 0 }:bv[5] && ";
	q.replace(q.size() - 4, 4, ").");
	CHECK(decide(parse(q.c_str())) == false);
}

TEST_CASE("B11: two atoms of bv[8], each distinct from its predecessor") {
	const solver_turns_guard off;
	// `x ≤ v → x = 0 ∨ x = v` makes v an atom; bv[8] has eight.
	CHECK(decide(parse("ex u, v, w (!(v:bv[8] = { 0 }:bv[8]) "
		"&& all x (!(x:bv[8] & v:bv[8]' = { 0 }:bv[8]) "
		"|| x:bv[8] = { 0 }:bv[8] || x:bv[8] = v:bv[8]) "
		"&& !(v:bv[8] = u:bv[8]) && !(w:bv[8] = { 0 }:bv[8]) "
		"&& all y (!(y:bv[8] & w:bv[8]' = { 0 }:bv[8]) "
		"|| y:bv[8] = { 0 }:bv[8] || y:bv[8] = w:bv[8]) "
		"&& !(w:bv[8] = v:bv[8])).")) == true);
}

TEST_CASE("B12: a constant folded from two constants is read by its value") {
	const solver_turns_guard off;
	CHECK(decide(parse("ex s (!(s:bv[8] & ({ 2 }:bv[8] | { 4 }:bv[8]) "
		"= { 0 }:bv[8]) && !(s:bv[8] & { 1 }:bv[8] = { 0 }:bv[8]))."))
		== true);
	CHECK(decide(parse("ex s (!(s:bv[8] & ({ 2 }:bv[8] | { 4 }:bv[8]) "
		"= { 0 }:bv[8]) && s:bv[8] & ({ 1 }:bv[8] | { 6 }:bv[8]) "
		"= { 0 }:bv[8]).")) == false);
}

TEST_CASE("B16: a query over two widths reads each variable at its own") {
	const solver_turns_guard off;
	// Three nonempty pairwise disjoint elements fit in bv[4] and not in
	// bv[2]: read at one width, one of the two verdicts would flip. The
	// sweep decides, and cvc5, through ASK, agrees.
	const tref fits = ap::canonicalise_binder_ids<node_t>(parse(
		("ex a, b, c, y, z (" + disjoint("abc", 4) + disjoint("yz", 2)
			+ "T).").c_str()));
	const tref overflows = ap::canonicalise_binder_ids<node_t>(parse(
		("ex a, b, c, x, y, z (" + disjoint("abc", 4)
			+ disjoint("xyz", 2) + "T).").c_str()));
	CHECK(decide(fits) == true);
	CHECK(decide(overflows) == false);
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(fits) == true);
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(overflows) == false);
	CHECK(!linear_answer(fits).has_value());
	CHECK(!linear_answer(overflows).has_value());
#endif
	CHECK(ap::ask<node_t>(fits) == ap::answer::sat);
	CHECK(ap::ask<node_t>(overflows) == ap::answer::unsat);
}

TEST_CASE("B18: the sweep reads every LINEAR operator, the solver asked nothing") {
	const solver_turns_guard off;
	// Each verdict is recorded in `qbf_memo` alone; ASK, cvc5 behind it,
	// is asked afterwards and agrees.
	struct row { const char* q; bool truth; };
	const row rows[] = {
		{ "all x ex y (x:bv[4] + y:bv[4] = { 0 }:bv[4]).", true },
		{ "all x ex y (y:bv[4] - x:bv[4] = { 5 }:bv[4]).", true },
		// `6x` is even; `3·11 = 33 = 2·16 + 1`
		{ "ex x (x:bv[4] * { 6 }:bv[4] = { 3 }:bv[4]).", false },
		{ "ex x (x:bv[4] * { 3 }:bv[4] = { 1 }:bv[4]).", true },
		// a shift by 2 clears the low bits; one by 3 leaves bit 3
		{ "ex x (x:bv[4] << { 2 }:bv[4] = { 6 }:bv[4]).", false },
		{ "all x (x:bv[4] >> { 3 }:bv[4] = { 0 }:bv[4] "
			"|| !(x:bv[4] & { 8 }:bv[4] = { 0 }:bv[4])).", true },
		// `15 / 3 = 5` is the largest quotient; a remainder by 5 is below 5
		{ "ex x (x:bv[4] / { 3 }:bv[4] = { 6 }:bv[4]).", false },
		{ "all x (x:bv[4] % { 5 }:bv[4] < { 5 }:bv[4]).", true },
		{ "ex x (min(x:bv[4], { 9 }:bv[4]) = { 10 }:bv[4]).", false },
		{ "all x (!(max(x:bv[4], { 9 }:bv[4]) < { 9 }:bv[4])).", true },
		// zero-extended below 16; truncated, `y = 19` gives 3
		{ "ex x ((bv[8]) x:bv[4] = { 16 }:bv[8]).", false },
		{ "ex y ((bv[4]) y:bv[8] = { 3 }:bv[4] "
			"&& !(y:bv[8] = { 3 }:bv[8])).", true },
		{ "ex x ex y (x:bv[4] < y:bv[4] && y:bv[4] < x:bv[4]).", false },
		{ "all x ex y (x:bv[4] < y:bv[4] "
			"|| x:bv[4] = { 15 }:bv[4]).", true } };
	for (const row& r : rows) {
		CAPTURE(r.q);
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(r.q));
		CHECK(decide(k) == r.truth);
#ifdef TAU_CACHE
		CHECK(ap::lookup<node_t, ap::table::qbf_memo>(k) == r.truth);
		CHECK(!linear_answer(k).has_value());
#endif
		CHECK(ap::ask<node_t>(k) == (r.truth ? ap::answer::sat
			: ap::answer::unsat));
	}
}

TEST_CASE("B19: a comparison reads its pair's chain once a subtraction built "
	"it, and is built from the top bit down before") {
	using sweeper = ap::blast_detail::sweeper<node_t>;
	const tref q = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x, y (x:bv[4] - y:bv[4] = { 3 }:bv[4] "
		"&& x:bv[4] < y:bv[4])."));
	const auto e = ap::blast_detail::enumerate<node_t>(q, 0);
	const tref lt = tau::get(q).find_top([](tref m) {
		return ap::is_order_atom<node_t>(m); });
	const tref sub = tau::get(q).find_top([](tref m) {
		return tau::get(m).child_is(tau::bf_sub); });
	REQUIRE(lt);
	REQUIRE(sub);
	const size_t bv4 = bv_type_id<node_t>(4);
	bdd_init<Bool, ap::sweep_options>();
	// Alone: no chain.
	sweeper alone(e);
	const ap::blast_detail::sweep_bdd lone = alone.formula(lt);
	CHECK(alone.read_as(bv4)->borrows.empty());
	CHECK(alone.read_as(bv4)->comparisons.size() == 1);
	// After the subtraction: its chain's last borrow.
	sweeper after(e);
	(void) after.term(sub, *after.read_as(bv4));
	const ap::blast_detail::sweep_bdd shared = after.formula(lt);
	REQUIRE(after.read_as(bv4)->borrows.size() == 1);
	CHECK(after.read_as(bv4)->comparisons.empty());
	CHECK(shared == after.read_as(bv4)->borrows.begin()->second.back());
	CHECK(lone == shared);
	CHECK(!ap::call_failed());
}

// --- narrowing --------------------------------------------------------------------

namespace {

/// The variables and constants of bv[n], spelled for `parse`.
struct bv {
	size_t n;
	std::string type() const { return ":bv[" + std::to_string(n) + "]"; }
	std::string operator()(const char* x) const { return x + type(); }
	/// The constant `v mod 2ⁿ`.
	std::string c(size_t v) const {
		return "{ " + std::to_string(v % (size_t(1) << n)) + " }" + type();
	}
};

/// The enumeration of @p k with every variable read at its type's width.
ap::blast_detail::enumeration<node_t> unnarrowed(tref k) {
	auto e = ap::blast_detail::enumerate<node_t>(k, 0);
	for (const auto& [v, r] : e.rank)
		e.width[r] = pack_modular_width<node_t>(tau::get(v).get_ba_type());
	return e;
}

/// @p values, one per rank of @p e, for each formula binder of @p k in pre-order.
std::vector<size_t> per_binder(const ap::blast_detail::enumeration<node_t>& e, tref k,
	const std::vector<size_t>& values)
{
	std::vector<size_t> of;
	for (tref b : tau::get(k).select_all(is_child_quantifier<node_t>))
		of.push_back(values[e.rank.at(ap::binder_var<node_t>(b))]);
	return of;
}

/// The width of each formula binder's variable of @p k, in pre-order.
std::vector<size_t> widths(tref k, size_t open = 0) {
	const auto e = ap::blast_detail::enumerate<node_t>(k, open);
	return per_binder(e, k, e.width);
}

/// Where the bits of each binder's variable begin, and how far apart they are.
std::vector<size_t> first_bits(const ap::blast_detail::enumeration<node_t>& e, tref k) {
	return per_binder(e, k, e.first); }
std::vector<size_t> steps_of_bits(const ap::blast_detail::enumeration<node_t>& e, tref k) {
	return per_binder(e, k, e.step); }

/// Over bv[@p n], built with the library's chain constructor:
/// `∃z ((∃y (y < k ∧ y = z)) ∧ (∃_y (y·z)) = z)`, and when @p detached
/// `∀z ((∃y (y < k ∧ y·z = y)) ∧ (∃_y (y·z)) = z)`. The subscript shares the
/// binder's id; read narrowed, its high slices give 0 instead of `z`.
tref chain_bound_query(size_t n, size_t k, bool detached) {
	const size_t t = bv_type_id<node_t>(n);
	std::string bits(n, '0');
	for (size_t i = 0; i < n; ++i) if (k >> i & 1) bits[n - 1 - i] = '1';
	const tref kc = pack_modular_constant<node_t>(t, bits);
	REQUIRE(kc);
	const tref y = tau::build_variable("y", t);
	const tref z = tau::build_variable("z", t);
	const tref by = tau::build_bf_variable("y", t);
	const tref bz = tau::build_bf_variable("z", t);
	const tref yz = tau::build_bf_and(by, bz);
	const tref bounded = tau::build_wff_ex(y, tau::build_wff_and(
		tau::build_bf_lt(by, kc), detached ? tau::build_bf_eq(yz, by)
			: tau::build_bf_eq(by, bz)), false);
	const tref chain = tb::build_functional_quantifiers(
		{ { y, tb::ex } }, yz);
	REQUIRE(tau::get(chain).child_is(tau::bf_fex));
	const tref body = tau::build_wff_and(bounded,
		tau::build_bf_eq(chain, bz));
	return detached ? tau::build_wff_all(z, body, false)
		: tau::build_wff_ex(z, body, false);
}

/// The narrowed sweep of the canonical @p k, closed and with its first binder
/// open, against the unnarrowed sweeper and, unless @p chain, ASK; the
/// closed truth.
bool check_narrowed(tref k, bool chain) {
	using sweeper = ap::blast_detail::sweeper<node_t>;
	bool whole, all_reading, ex_reading;
	{
		const auto e = unnarrowed(k);
		bdd_init<Bool, ap::sweep_options>();
		sweeper s(e);
		whole = s.formula(k)->is_one();
		const ap::blast_detail::sweep_bdd b =
			s.formula(ap::binder_body<node_t>(k));
		all_reading = b->is_one();
		ex_reading = !b->is_zero();
	}
	{
		// The run read through `quantified` as well as at the top.
		const auto e = ap::blast_detail::enumerate<node_t>(k, 0);
		sweeper s(e);
		CHECK(s.formula(k)->is_one() == whole);
	}
	auto c = ctx_of(k);
	const auto closed = ap::blast_detail::sweep<node_t>(k, c);
	REQUIRE(closed.has_value());
	CHECK(closed->truth == whole);
	const bool universal = ap::binder_kind<node_t>(k) == tb::all;
	const bool dual = universal ? ex_reading : all_reading;
	const auto open = ap::blast_detail::sweep<node_t>(k, c, 1);
	REQUIRE(open.has_value());
	CHECK(open->truth == whole);
	CHECK(open->dual_truth == dual);
	CHECK(!ap::call_failed());
	if (!chain) {
		CHECK(ap::ask<node_t>(k) == (whole ? ap::answer::sat
			: ap::answer::unsat));
		CHECK(ap::ask<node_t>(dual_of(k, 1)) == (dual ? ap::answer::sat
			: ap::answer::unsat));
	}
	return whole;
}

} // namespace

TEST_CASE("N1: a variable's width is the greatest over its scopes, a scope's "
	"the least its bounds give") {
	const bv t{ 4 };
	const std::string x = t("x"), y = t("y"), z = t("z");
	auto lt = [](const std::string& l, const std::string& r) {
		return l + " < " + r;
	};
	auto phi = [&t](const std::string& v) {
		return "!(" + v + " & " + t.c(5) + " = " + t.c(0) + ")";
	};
	struct row { std::string q; size_t open; std::vector<size_t> widths; };
	const std::string sibling_x = "(ex x (" + lt(x, t.c(4)) + " && " + x
		+ " = " + z + "))";
	const std::string sibling_y = "(ex y (" + y + " = " + z + " + " + t.c(8)
		+ "))";
	const std::string bounded_y = "(ex y (" + lt(y, t.c(8)) + " && " + y
		+ " = " + z + " + " + t.c(1) + "))";
	const row rows[] = {
		// k a power of two, and not
		{ "ex x (" + lt(x, t.c(8)) + " && " + phi(x) + ").", 0, { 3 } },
		{ "ex x (" + lt(x, t.c(9)) + " && " + phi(x) + ").", 0, { 4 } },
		{ "ex x (!(" + lt(t.c(5), x) + ") && " + phi(x) + ").", 0, { 3 } },
		{ "ex x (!(" + lt(t.c(15), x) + ") && " + phi(x) + ").", 0, { 4 } },
		{ "ex x (" + lt(x, t.c(1)) + " && " + phi(x) + ").", 0, { 0 } },
		// a bound in a disjunction, in a nested unit, by a variable
		{ "ex x ((" + lt(x, t.c(4)) + " && " + phi(x) + ") || " + x + " & "
			+ t.c(2) + " = " + t.c(2) + ").", 0, { 4 } },
		{ "ex x (" + phi(x) + " && ex y (" + lt(x, t.c(4)) + " && " + y
			+ " & " + x + " = " + y + ")).", 0, { 4, 4 } },
		{ "ex x, y (" + lt(x, y) + " && " + lt(y, t.c(4)) + " && " + phi(x)
			+ ").", 0, { 4, 2 } },
		// ∀ reads the complement of a disjunct
		{ "all x (!(" + lt(x, t.c(4)) + ") || " + phi(x) + ").", 0, { 2 } },
		{ "all x (" + lt(t.c(4), x) + " || " + phi(x) + ").", 0, { 3 } },
		{ "all x (" + lt(x, t.c(4)) + " || " + phi(x) + ").", 0, { 4 } },
		// the wrong kind
		{ "ex x (!(" + lt(x, t.c(4)) + ") || " + phi(x) + ").", 0, { 4 } },
		{ "all x (" + lt(x, t.c(4)) + " && " + phi(x) + ").", 0, { 4 } },
		// the open run
		{ "ex x (" + lt(x, t.c(4)) + " && " + phi(x) + ").", 0, { 2 } },
		{ "ex x (" + lt(x, t.c(4)) + " && " + phi(x) + ").", 1, { 4 } },
		{ "ex x, y (" + lt(x, t.c(4)) + " && " + lt(y, t.c(2)) + " && "
			+ phi(x) + ").", 1, { 4, 1 } },
		// sibling scopes sharing an id, in both orders
		{ "ex z (" + sibling_x + " && " + sibling_y + ").", 0, { 4, 4, 4 } },
		{ "ex z (" + sibling_y + " && " + sibling_x + ").", 0, { 4, 4, 4 } },
		{ "ex z (" + sibling_x + " && " + bounded_y + ").", 0, { 4, 3, 3 } },
		{ "ex z (" + bounded_y + " && " + sibling_x + ").", 0, { 4, 3, 3 } },
		// lower bounds and a truncating cast are no bounds
		{ "ex x (" + lt(t.c(4), x) + " && " + phi(x) + ").", 0, { 4 } },
		{ "ex x (!(" + lt(x, t.c(4)) + ") && " + phi(x) + ").", 0, { 4 } },
		{ "all x (!(" + lt(t.c(4), x) + ") || " + phi(x) + ").", 0, { 4 } },
		{ "ex y ((bv[2]) " + y + " < { 2 }:bv[2] && " + phi(y) + ").", 0,
			{ 4 } } };
	for (const row& r : rows) {
		const std::string where = r.q + " open "
			+ std::to_string(r.open);
		INFO(where);
		const tref k = ap::canonicalise_binder_ids<node_t>(
			parse(r.q.c_str()));
		CHECK(widths(k, r.open) == r.widths);
	}
	// A chain subscript sharing the bounded binder's id: one rank, whole.
	const tref k = ap::canonicalise_binder_ids<node_t>(
		chain_bound_query(4, 4, false));
	CHECK(ap::blast_detail::enumerate<node_t>(k, 0).rank.size() == 2);
	CHECK(widths(k) == std::vector<size_t>{ 4, 4 });
}

TEST_CASE("N2: the narrowed sweep agrees with the unnarrowed one and with ASK "
	"for every constant of bv[3] and bv[4]") {
	using query = std::string (*)(const bv&, size_t);
	// Each template's bound constant is `k`; each flips some row when a
	// width is read too narrow.
	const query templates[] = {
		// `⊞` with a wrap
		[](const bv& t, size_t k) { return "ex x (" + t("x") + " < " + t.c(k)
			+ " && " + t("x") + " + " + t.c((size_t(1) << t.n) - 3) + " < "
			+ t.c(2) + ")."; },
		// true below every `k`: the open run's ∀ reading would hold narrowed
		[](const bv& t, size_t k) { return "ex x (" + t("x") + " < " + t.c(k)
			+ " && !(" + t("x") + " + " + t.c(1) + " = " + t.c(0) + "))."; },
		// `⊟` borrows
		[](const bv& t, size_t k) { return "ex x, y (" + t("x") + " < "
			+ t.c(k) + " && " + t("y") + " - " + t("x") + " = " + t.c(3)
			+ " && " + t("y") + " < " + t.c(3) + ")."; },
		// shifts, a multiplier, a widening cast
		[](const bv& t, size_t k) { return "ex x (" + t("x") + " < " + t.c(k)
			+ " && " + t("x") + " << " + t.c(1) + " = " + t.c(4) + ")."; },
		[](const bv& t, size_t k) { return "ex x (" + t("x") + " < " + t.c(k)
			+ " && " + t("x") + " >> " + t.c(1) + " = " + t.c(3) + ")."; },
		[](const bv& t, size_t k) { return "ex x (" + t("x") + " < " + t.c(k)
			+ " && " + t("x") + " * " + t.c(3) + " = "
			+ t.c((size_t(1) << t.n) - 1) + ")."; },
		[](const bv& t, size_t k) {
			const bv w{ 2 * t.n };
			return "ex x (" + t("x") + " < " + t.c(k) + " && ((bv["
				+ std::to_string(w.n) + "]) " + t("x") + ") * " + w.c(3)
				+ " = " + w.c(15) + ")."; },
		// `min` and `max` against another bounded variable
		[](const bv& t, size_t k) { return "ex x, y (" + t("x") + " < "
			+ t.c(k) + " && " + t("y") + " < " + t.c(3) + " && max("
			+ t("x") + ", " + t("y") + ") = " + t.c(4) + ")."; },
		[](const bv& t, size_t k) { return "ex x, y (" + t("x") + " < "
			+ t.c(k) + " && " + t("y") + " < " + t.c(3) + " && !(min("
			+ t("x") + ", " + t("y") + ") < " + t.c(2) + "))."; },
		// `≤`
		[](const bv& t, size_t k) { return "ex x (!(" + t.c(k) + " < "
			+ t("x") + ") && " + t("x") + " + " + t.c(3) + " = " + t.c(1)
			+ ")."; },
		// the ∀ disjunct in both spellings
		[](const bv& t, size_t k) { return "all x (!(" + t("x") + " < "
			+ t.c(k) + ") || !(" + t("x") + " + " + t.c(3) + " < " + t.c(3)
			+ "))."; },
		[](const bv& t, size_t k) { return "all x (" + t.c(k) + " < "
			+ t("x") + " || !(" + t("x") + " + " + t.c(3) + " < " + t.c(3)
			+ "))."; },
		// an alternation
		[](const bv& t, size_t k) { return "all y ex x (" + t("x") + " < "
			+ t.c(k) + " && (" + t("x") + " + " + t("y") + ") & " + t.c(1)
			+ " = " + t.c(1) + ")."; },
		// sibling scopes sharing an id, the other one unbounded, both orders
		[](const bv& t, size_t k) { return "ex z ((ex x (" + t("x") + " < "
			+ t.c(k) + " && " + t("x") + " = " + t("z") + ")) && (ex y ("
			+ t("y") + " = " + t("z") + " + " + t.c(size_t(1) << (t.n - 1))
			+ ")))."; },
		[](const bv& t, size_t k) { return "ex z ((ex y (" + t("y") + " = "
			+ t("z") + " + " + t.c(size_t(1) << (t.n - 1)) + ")) && (ex x ("
			+ t("x") + " < " + t.c(k) + " && " + t("x") + " = " + t("z")
			+ ")))."; },
		// both bounded, both orders
		[](const bv& t, size_t k) {
			const size_t h = size_t(1) << (t.n - 1);
			return "ex z (!(" + t("z") + " < " + t.c(h) + ") && (ex x ("
				+ t("x") + " < " + t.c(k) + " && " + t("x") + " = " + t("z")
				+ ")) && (ex y (" + t("y") + " < " + t.c(h) + " && " + t("y")
				+ " = " + t("z") + " - " + t.c(h) + ")))."; },
		[](const bv& t, size_t k) {
			const size_t h = size_t(1) << (t.n - 1);
			return "ex z (!(" + t("z") + " < " + t.c(h) + ") && (ex y ("
				+ t("y") + " < " + t.c(h) + " && " + t("y") + " = " + t("z")
				+ " - " + t.c(h) + ")) && (ex x (" + t("x") + " < " + t.c(k)
				+ " && " + t("x") + " = " + t("z") + ")))."; },
		// lower bounds and a truncating cast are no bounds
		[](const bv& t, size_t k) { return "ex x (" + t.c(k) + " < " + t("x")
			+ " && " + t("x") + " & " + t.c(1) + " = " + t.c(0) + ")."; },
		[](const bv& t, size_t k) { return "ex x (!(" + t("x") + " < "
			+ t.c(k) + ") && " + t("x") + " & " + t.c(1) + " = " + t.c(0)
			+ ")."; },
		[](const bv& t, size_t k) { return "all x (!(" + t.c(k) + " < "
			+ t("x") + ") || " + t("x") + " & " + t.c(1) + " = " + t.c(1)
			+ ")."; },
		[](const bv& t, size_t k) {
			const bv m{ t.n - 2 };
			return "ex y ((bv[" + std::to_string(m.n) + "]) " + t("y") + " < "
				+ m.c(k) + " && !(" + t("y") + " < "
				+ t.c(size_t(1) << (t.n - 1)) + "))."; } };
	for (const size_t n : { size_t{ 3 }, size_t{ 4 } }) {
		const bv t{ n };
		for (size_t k = 0; k < size_t(1) << n; ++k) {
			for (const query q : templates) {
				const std::string s = q(t, k);
				INFO(s);
				check_narrowed(ap::canonicalise_binder_ids<node_t>(
					parse(s.c_str())), false);
			}
			// A chain subscript sharing a bounded binder's id: both are
			// true exactly for k > 0.
			for (const bool detached : { false, true }) {
				const std::string where = "chain over bv["
					+ std::to_string(n) + "], k = " + std::to_string(k)
					+ (detached ? ", detached" : "");
				INFO(where);
				CHECK(check_narrowed(ap::canonicalise_binder_ids<node_t>(
					chain_bound_query(n, k, detached)), true) == (k > 0));
			}
		}
	}
}

TEST_CASE("N3: a bound at a power of two reads as 1 over its narrowed "
	"variable") {
	using sweeper = ap::blast_detail::sweeper<node_t>;
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[4] < { 8 }:bv[4] "
		"&& !(x:bv[4] & { 5 }:bv[4] = { 0 }:bv[4]))."));
	REQUIRE(widths(k) == std::vector<size_t>{ 3 });
	const tref lt = tau::get(k).find_top([](tref m) {
		return ap::is_order_atom<node_t>(m); });
	REQUIRE(lt);
	bdd_init<Bool, ap::sweep_options>();
	const auto e = ap::blast_detail::enumerate<node_t>(k, 0);
	sweeper narrowed(e);
	CHECK(narrowed.formula(lt)->is_one());
	const auto full = unnarrowed(k);
	sweeper whole(full);
	CHECK(!whole.formula(lt)->is_one());
	CHECK(!ap::call_failed());
}

// --- binder runs over junctions --------------------------------------------------

namespace {

/// Every binder run of the canonical @p q as the sweep reads it, against the
/// same run read naively: its body's BDD quantified in one pass. A nested
/// run reads the same in both, so each check covers its own run's rule.
void check_runs(tref q) {
	using sweeper = ap::blast_detail::sweeper<node_t>;
	using tbdd = tau_term_bdd<node_t>;
	const auto e = ap::blast_detail::enumerate<node_t>(q, 0);
	bdd_init<Bool, ap::sweep_options>();
	for (tref n : tau::get(q).select_all(is_child_quantifier<node_t>)) {
		const auto kind = ap::binder_kind<node_t>(n);
		ap::block run;
		tref body = n;
		while (is_child_quantifier<node_t>(body)
			&& ap::binder_kind<node_t>(body) == kind)
		{
			run.push_back(ap::binder_var<node_t>(body));
			body = ap::binder_body<node_t>(body);
		}
		sweeper fast(e), naive(e);
		const ap::blast_detail::sweep_bdd expected = naive.formula(body)
			->quantify(naive.bits_of(run), kind == tbdd::all);
		CHECK(fast.formula(n) == expected);
	}
	CHECK(!ap::call_failed());
}

} // namespace

TEST_CASE("E1: one atom interleaves the bits of its variables and of no other") {
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x, y, z (x:bv[4] = y:bv[4] && z:bv[4] = { 3 }:bv[4])."));
	const auto e = ap::blast_detail::enumerate<node_t>(k, 0);
	CHECK(steps_of_bits(e, k) == std::vector<size_t>{ 2, 2, 1 });
	CHECK(e.bits == 12);
	// no two bits have one place
	std::set<size_t> places;
	for (size_t r = 0; r < 3; ++r) for (size_t i = 0; i < 4; ++i)
		places.insert(e.first[r] + i * e.step[r]);
	CHECK(places.size() == 12);
	CHECK(*places.begin() == 1);
	CHECK(*places.rbegin() == 12);
}

TEST_CASE("E2: atoms that join all variables leave one group, slice by slice") {
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x, y, z (x:bv[4] & y:bv[4] = z:bv[4] && z:bv[4] = { 3 }:bv[4])."));
	const auto e = ap::blast_detail::enumerate<node_t>(k, 0);
	CHECK(steps_of_bits(e, k) == std::vector<size_t>{ 3, 3, 3 });
	for (size_t r = 0; r < 3; ++r) CHECK(e.first[r] == r + 1);
}

TEST_CASE("E3: variables that share a junction stand beside each other") {
	const solver_turns_guard off;
	// The binders name a, b and c first. Each of them shares a junction with one
	// of x, y and z.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"all a, b, c ex x, y, z ("
		"(a:bv[4] = { 1 }:bv[4] || x:bv[4] = { 2 }:bv[4]) && "
		"(b:bv[4] = { 1 }:bv[4] || y:bv[4] = { 2 }:bv[4]) && "
		"(c:bv[4] = { 1 }:bv[4] || z:bv[4] = { 2 }:bv[4]))."));
	const auto e = ap::blast_detail::enumerate<node_t>(k, 0);
	CHECK(steps_of_bits(e, k) == std::vector<size_t>(6, 1));
	const std::vector<size_t> at = first_bits(e, k);
	for (size_t i = 0; i < 3; ++i)
		CHECK(std::max(at[i], at[i + 3]) - std::min(at[i], at[i + 3]) == 4);
	CHECK(decide(k) == true);
}

TEST_CASE("J1: ∃ over ⋀ takes the relational product, with two components, "
	"a member holding no bit of the run and a bit no member holds") {
	const solver_turns_guard off;
	// y and z share no member, the last member holds x alone, and no member
	// holds y's high bit. The query fails at x = 3.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"all x ex y, z (y:bv[2] & { 1 }:bv[2] = x:bv[2] & { 1 }:bv[2] "
		"&& z:bv[2] | x:bv[2] = { 3 }:bv[2] "
		"&& !(x:bv[2] = { 3 }:bv[2]))."));
	check_runs(k);
	CHECK(decide(k) == false);
	CHECK(ap::ask<node_t>(k) == ap::answer::unsat);
}

TEST_CASE("J2: ∀ over ⋁ is the complement of the product over the "
	"complements") {
	const solver_turns_guard off;
	// x = 0 meets the first disjunct for every y.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x all y, z (y:bv[2] & x:bv[2] = { 0 }:bv[2] "
		"|| !(z:bv[2] = x:bv[2]) || x:bv[2] = { 3 }:bv[2])."));
	check_runs(k);
	CHECK(decide(k) == true);
	CHECK(ap::ask<node_t>(k) == ap::answer::sat);
}

TEST_CASE("J3: ∀ over ⋀ and ∃ over ⋁ quantify each member alone") {
	const solver_turns_guard off;
	// x = 0: y·0 = 0 for every y, and y = 0 is some y.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x ((all y (y:bv[2] & x:bv[2] = { 0 }:bv[2] "
		"&& (y:bv[2] ^ x:bv[2]) ^ x:bv[2] = y:bv[2])) "
		"&& ex y, z (y:bv[2] = x:bv[2] "
		"|| z:bv[2] & x:bv[2] = { 3 }:bv[2]))."));
	check_runs(k);
	CHECK(decide(k) == true);
	CHECK(ap::ask<node_t>(k) == ap::answer::sat);
}

TEST_CASE("J4: the outermost run of a closed query over a junction reads "
	"its query alone; read open, one BDD answers the dual too") {
	// Per row the query's truth. ∃ over ⋀ and ∀ over ⋁ are the relational
	// product's, the other kind the members' own; the members of the last
	// four rows are their junction's unit as the BDDs read them.
	struct row { const char* q; bool truth; };
	const row junctions[] = {
		{ "ex x, y (x:bv[2] & y:bv[2] = { 1 }:bv[2] "
			"&& y:bv[2] = { 3 }:bv[2]).", true },
		{ "ex x, y (x:bv[2] & y:bv[2] = { 1 }:bv[2] "
			"&& x:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]).", false },
		{ "ex x, y (x:bv[2] = { 1 }:bv[2] "
			"|| x:bv[2] & y:bv[2] = { 3 }:bv[2]).", true },
		{ "all x, y (x:bv[2] = { 1 }:bv[2] "
			"|| y:bv[2] = { 2 }:bv[2]).", false },
		{ "all x, y ((x:bv[2] ^ y:bv[2]) ^ y:bv[2] = x:bv[2] "
			"&& (x:bv[2] ^ y:bv[2]) ^ x:bv[2] = y:bv[2]).", true },
		{ "ex x, y ((x:bv[2] ^ y:bv[2]) ^ y:bv[2] = x:bv[2] "
			"&& (x:bv[2] ^ y:bv[2]) ^ x:bv[2] = y:bv[2]).", true },
		{ "ex x, y (!((x:bv[2] ^ y:bv[2]) ^ y:bv[2] = x:bv[2]) "
			"|| !((x:bv[2] ^ y:bv[2]) ^ x:bv[2] = y:bv[2])).", false },
		{ "all x, y (!((x:bv[2] ^ y:bv[2]) ^ y:bv[2] = x:bv[2]) "
			"|| !((x:bv[2] ^ y:bv[2]) ^ x:bv[2] = y:bv[2])).", false } };
	for (const row& r : junctions) {
		INFO(std::string(r.q));
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(r.q));
		auto c = ctx_of(k);
		const auto s = ap::blast_detail::sweep<node_t>(k, c);
		REQUIRE(s.has_value());
		CHECK(s->truth == r.truth);
		CHECK(ap::ask<node_t>(k) == (r.truth ? ap::answer::sat
			: ap::answer::unsat));
		check_runs(k);
	}
	// Per row the query's and the dual's truth; the dual flips the run of
	// two.
	struct single { const char* q; bool truth, dual; };
	const single bodies[] = {
		{ "ex x, y (x:bv[2] & y:bv[2] = { 1 }:bv[2]).", true, false },
		{ "all x, y (!(x:bv[2] & y:bv[2] = { 1 }:bv[2])).", false, true },
		{ "all x, y (x:bv[2] & { 0 }:bv[2] = { 0 }:bv[2] "
			"&& (x:bv[2] ^ y:bv[2]) ^ y:bv[2] = x:bv[2]).", true, true },
		{ "all x, y (y:bv[2] & { 0 }:bv[2] = { 0 }:bv[2] "
			"&& x:bv[2] = { 1 }:bv[2]).", false, true },
		{ "ex x, y (x:bv[2] & { 1 }:bv[2] = { 2 }:bv[2] "
			"|| !(y:bv[2] ^ y:bv[2] = { 0 }:bv[2])).", false, false },
		{ "all x, y (x:bv[2] = y:bv[2] "
			"|| !(x:bv[2] = y:bv[2])).", true, true } };
	for (const single& r : bodies) {
		INFO(std::string(r.q));
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(r.q));
		auto c = ctx_of(k);
		const auto s = ap::blast_detail::sweep<node_t>(k, c);
		REQUIRE(s.has_value());
		CHECK(s->truth == r.truth);
		const auto o = ap::blast_detail::sweep<node_t>(k, c, 2);
		REQUIRE(o.has_value());
		CHECK(o->truth == r.truth);
		CHECK(o->dual_truth == r.dual);
		// The dual read as a query of its own.
		const tref d = dual_of(k, 2);
		auto cd = ctx_of(d);
		const auto ds = ap::blast_detail::sweep<node_t>(d, cd);
		REQUIRE(ds.has_value());
		CHECK(ds->truth == r.dual);
		CHECK(ap::ask<node_t>(k) == (r.truth ? ap::answer::sat
			: ap::answer::unsat));
		CHECK(ap::ask<node_t>(d) == (r.dual ? ap::answer::sat
			: ap::answer::unsat));
		check_runs(k);
	}
}

TEST_CASE("J5: a closed run's product races its whole conjunction and the "
	"schedule, each cut attempt leaving the next an exact universe") {
	using sweeper = ap::blast_detail::sweeper<node_t>;
	using engine = ap::blast_detail::engine;
	using handle = ap::blast_detail::handle;
	bdd_init<Bool, ap::sweep_options>();
	auto var = [](uint_t v) {
		return handle::get(engine::add(v, engine::T, engine::F));
	};
	// `x_i ↔ y_i` with every x above every y: the whole conjunction takes
	// 2^13 nodes, past the first budget, while each pair is a component of
	// its own. Variables no other case reaches.
	const uint_t base = 3001, n = 12;
	std::vector<ap::blast_detail::sweep_bdd> bs;
	std::vector<uint_t> bits;
	for (uint_t i = 0; i < n; ++i) {
		bs.push_back(~(var(base + i) ^ var(base + n + i)));
		bits.push_back(base + i), bits.push_back(base + n + i);
	}
	const size_t named = handle::name_polynomial_nodes;
	CHECK(sweeper::relational_product(bs, bits, true) == handle::one());
	bs.push_back(var(base) & ~var(base + n));
	CHECK(sweeper::relational_product(bs, bits, true) == handle::zero());
	CHECK(handle::name_polynomial_nodes == named);
	CHECK(!engine::node_cap_reached);
}

TEST_CASE("J6: a product computed while the full-table flag stands is not "
	"kept") {
	using sweeper = ap::blast_detail::sweeper<node_t>;
	using engine = ap::blast_detail::engine;
	using handle = ap::blast_detail::handle;
	bdd_init<Bool, ap::sweep_options>();
	auto var = [](uint_t v) {
		return handle::get(engine::add(v, engine::T, engine::F));
	};
	// `∃a, b (a ∧ b)` is 1. Variables no other case reaches.
	const uint_t a = 4001, b = 4002;
	const std::vector<ap::blast_detail::sweep_bdd> bs{ var(a), var(b) };
	const std::vector<uint_t> bits{ a, b };
	ap::blast_detail::sweep_bdd while_full;
	{
		table_full_guard full;
		while_full = sweeper::relational_product(bs, bits, true);
	}
	CHECK(while_full == handle::zero());
	CHECK(sweeper::relational_product(bs, bits, true) == handle::one());
}

// --- the time limit (§3) -----------------------------------------------------------

TEST_CASE("T1: past a zero limit neither the sweep nor the solver runs") {
	// A query no other case asks, so no table answers it and the clock is
	// read. Each check point answers `unknown` and taints, nothing is
	// recorded, and the same query decides once the limit is gone.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (!(x:bv[3] = { 5 }:bv[3]) && !(x:bv[3] = { 2 }:bv[3]))."));
	{
		const ap::call_scope limit(
			std::chrono::steady_clock::duration::zero());
		auto c = ctx_of(k);
		const size_t before = ap::taint_count<node_t>();
		CHECK(!ap::decide_finite<node_t>(k, c).has_value());
		CHECK(ap::ask<node_t>(k) == ap::answer::unknown);
		CHECK(ap::taint_count<node_t>() == before + 2);
		CHECK(ap::time_limit_expired());
	}
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
	CHECK(!linear_answer(k));
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(
		{ k, closed_decision::plain }));
#endif
	CHECK(decide(k) == true);
}

TEST_CASE("T2: after a FAIL neither the sweep nor the solver runs") {
	// A query no other case asks, so no table answers it. Once the call has
	// failed each check point answers `unknown` and taints, as past the
	// limit, but marks no expiry; nothing is recorded, and the same query
	// decides once the call is over.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (!(x:bv[3] = { 3 }:bv[3]) "
		"&& !(x:bv[3] = { 4 }:bv[3]))."));
	{
		const ap::call_scope call(
			std::chrono::steady_clock::duration::max());
		auto c = ctx_of(k);
		ap::fail<node_t>();
		const size_t before = ap::taint_count<node_t>();
		CHECK(!ap::decide_finite<node_t>(k, c).has_value());
		CHECK(ap::ask<node_t>(k) == ap::answer::unknown);
		CHECK(ap::taint_count<node_t>() == before + 2);
		CHECK(!ap::time_limit_expired());
	}
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
	CHECK(!linear_answer(k));
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(
		{ k, closed_decision::plain }));
#endif
	CHECK(decide(k) == true);
}

/// `bv_solve_timeout` for the scope of one case, with the bits off so that
/// cvc5 takes every question; both restored on the way out.
struct bv_solver_guard {
	const size_t timeout = bv_solve_timeout;
	const size_t nodes = bv_bitblast_max_nodes;
	explicit bv_solver_guard(size_t t) {
		bv_solve_timeout = t;
		bv_bitblast_max_nodes = 0;
	}
	~bv_solver_guard() {
		bv_solve_timeout = timeout;
		bv_bitblast_max_nodes = nodes;
	}
};

/// A closed question cvc5 does not decide within seconds.
tref hard_query() {
	return ap::canonicalise_binder_ids<node_t>(parse(
		"all x:bv[16] ex y:bv[16] all z:bv[16] ex u:bv[16] "
		"(y * x != z * u && z - u < z + y && x * z != y * u + {3}:bv[16])."));
}

TEST_CASE("T3: a question cut off at the call's deadline is unknown, "
	"recorded nowhere and one taint, and expires the call") {
	using clock = std::chrono::steady_clock;
	using namespace std::chrono_literals;
	const bv_solver_guard knobs(bv_solve_timeout);
	const tref k = hard_query();
	{
		const ap::call_scope call(500ms);
		const size_t before = ap::taint_count<node_t>();
		const clock::time_point start = clock::now();
		CHECK(ap::ask<node_t>(k) == ap::answer::unknown);
		CHECK(clock::now() - start < 10s);
		CHECK(ap::taint_count<node_t>() == before + 1);
		CHECK(ap::time_limit_expired());
		CHECK(!shared_deadline().has_value());
	}
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(
		{ k, closed_decision::plain }));
#endif
	CHECK(time_budget_exhausted().empty());
}

TEST_CASE("T4: without a limit a question cut off by the algebra's own "
	"budget is unknown, recorded nowhere and one taint, and the next is "
	"posed") {
	const bv_solver_guard knobs(1);
	const tref k = hard_query();
	const tref easy = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[8] = { 197 }:bv[8])."));
	{
		const ap::call_scope call(std::chrono::steady_clock::duration::max());
		const size_t before = ap::taint_count<node_t>();
		CHECK(ap::ask<node_t>(k) == ap::answer::unknown);
		CHECK(ap::taint_count<node_t>() == before + 1);
		CHECK(!ap::time_limit_expired());
		CHECK(ap::ask<node_t>(easy) == ap::answer::sat);
		CHECK(ap::taint_count<node_t>() == before + 1);
	}
#ifdef TAU_CACHE
	CHECK(!ap::lookup<node_t, ap::table::solver_memo>(
		{ k, closed_decision::plain }));
#endif
	CHECK(time_budget_exhausted().empty());
}

TEST_CASE("T5: a call whose question the algebra's own budget cut off warns "
	"once with the algebra's message and leaves the query undecided") {
	const bv_solver_guard knobs(1);
	const auto r = ap::anti_prenex<node_t>(hard_query());
	REQUIRE(r.has_value());
	std::vector<std::string> warnings;
	for (const auto& n : r.report().nodes())
		if (n.tag == code::warning)
			warnings.emplace_back(r.report().str(n.key));
	CHECK(warnings == std::vector{ bv_solve_timeout_message() });
	// qualified: the macOS SDK declares a global struct label (test_init.h)
	CHECK(report_has_attr(r.report(), idni::tau_lang::label::timeout));
	CHECK(tau::get(r.value()).find_top(is_child_quantifier<node_t>)
		!= nullptr);
	CHECK(time_budget_exhausted().empty());
}

TEST_CASE("a normalization stopped by a bitvector limit prints it once") {
	const bv_solver_guard knobs(1);
	const tref k = hard_query();
	auto r = with_budget<node_t>([&] { return normalize_non_temp<node_t>(k); });
	REQUIRE_FALSE(r.has_value());
	// The command needs the missing quantifier decision. Its error says
	// why, and the reduction's warning stays in the report for a reprint.
	size_t shown = 0;
	const auto& rep = r.report();
	for (const auto& n : rep.nodes()) {
		if (n.printed || !(diag::is_error(n.tag) || diag::is_warning(n.tag))
			|| rep.str(n.key) != bv_solve_timeout_message()) continue;
		++shown;
		CHECK(n.tag == code::solver_error);
		CHECK_FALSE(node_attr_value(rep, n, idni::tau_lang::label::timeout)
			.has_value());
	}
	CHECK(shown == 1);
}

TEST_CASE("a handled question leaves no timeout marker beside an answer") {
	const bv_solver_guard knobs(1);
	const tref k = hard_query();
	auto r = with_budget<node_t>([&] {
		result<bool> v;
		// An independent true disjunct settles the disjunction even if
		// the first disjunct was left undecided.
		time_budget_handled first;
		auto left = normalize_non_temp<node_t>(k);
		CHECK(first.ran_out());
		v.append(std::move(left).report());
		return v.with_value(true);
	});
	REQUIRE(r.has_value());
	CHECK(r.value());
	for (const auto& n : r.report().nodes())
		if (n.tag == code::warning && r.report().str(n.key) == bv_solve_timeout_message())
			CHECK(n.printed);
}

TEST_CASE("a reduction cannot reopen a budget its caller already spent") {
	const bv_solver_guard knobs(1);
	const tref k = hard_query();
	time_budget_handled budget;
	note_time_budget_exhausted("earlier");
	const auto before = cvc5_solvers_created.load();
	const ap::call_scope call(std::chrono::steady_clock::duration::max());
	CHECK(ap::ask<node_t>(k) == ap::answer::unknown);
	CHECK(cvc5_solvers_created.load() == before);
	CHECK(time_budget_exhausted() == "earlier");
}

TEST_CASE("a normal form that a time budget cut off is not kept") {
	tau::clear_caches();
	// T, as y = 1 shows, and no rewriting finds it
	const tref fm = parse("all x:bv[8] ex y:bv[8] x * y = x.");
	{
		time_budget_handled budget;
		note_time_budget_exhausted("earlier");
		const auto cut = normalize<node_t>(fm);
		REQUIRE(cut.has_value());
		REQUIRE_FALSE(tau::get(cut.value()).equals_T());
	}
	const auto again = normalize<node_t>(fm);
	REQUIRE(again.has_value());
	CHECK(tau::get(again.value()).equals_T());
}

TEST_CASE("a comparison of arguments that a time budget cut off is asked again") {
	tau::clear_caches();
	// Bit 1 of a square is 0, and no rewriting finds it.
	const tref equation = parse("(x:bv[8] * x:bv[8]) & {2}:bv[8] = {0}:bv[8].");
	REQUIRE(tau::get(equation).child_is(tau::bf_eq));
	const std::vector<std::pair<tref, tref>> sides{ std::pair<tref, tref>{
		tau::get(equation)[0].first(), tau::get(equation)[0].second() } };
	{
		time_budget_handled budget;
		note_time_budget_exhausted("earlier");
		REQUIRE_FALSE(arguments_equal<node_t>(sides, nullptr).has_value());
	}
	CHECK(arguments_equal<node_t>(sides, nullptr) == std::optional<bool>(true));
}

TEST_CASE("a call whose arguments were not compared in time is asked again") {
	tau::clear_caches();
	auto call = [](const std::string& bit) {
		return get_nso_rr(("hb(x:bv[8],x:bv[8]) := T. "
			"hb(x:bv[8],y:bv[8]) := F. "
			"hb((a:bv[8] * a:bv[8]) & {" + bit + "}:bv[8], {0}:bv[8]).")
			.c_str());
	};
	// Bit 1 of a square is 0 for every a, bit 2 for some a only.
	const auto spec = call("2"), depends = call("4");
	REQUIRE(spec.has_value());
	REQUIRE(depends.has_value());
	{
		time_budget_handled budget;
		note_time_budget_exhausted("earlier");
		// Either rule can still be the one: the call keeps the condition, or the limit
		// ends it without an answer. T is right for the first, where it always holds.
		const auto open = nso_rr_apply<node_t>(spec.value());
		if (open.has_value()) CHECK_FALSE(tau::get(open.value()).equals_F());
		const auto either = nso_rr_apply<node_t>(depends.value());
		if (either.has_value()) {
			CHECK_FALSE(tau::get(either.value()).equals_T());
			CHECK_FALSE(tau::get(either.value()).equals_F());
		}
	}
	const auto again = nso_rr_apply<node_t>(spec.value());
	REQUIRE(again.has_value());
	CHECK(tau::get(again.value()).equals_T());
	{
		// What was compared in time is known, also after a limit.
		time_budget_handled budget;
		note_time_budget_exhausted("earlier");
		const auto known = nso_rr_apply<node_t>(spec.value());
		REQUIRE(known.has_value());
		CHECK(tau::get(known.value()).equals_T());
	}
}

TEST_CASE("a command limit leaves no question timeout to print beside it") {
	// The REPL can defer clearing the caches until the next line, but
	// it reads the question timeout before then.
	time_budget_handled budget;
	note_time_budget_exhausted("earlier");
	leave_caches_after_limit<node_t>(limit_kind::time);
	CHECK_FALSE(budget.ran_out());
	CHECK(clear_left_after_limit<node_t>());
}

TEST_CASE("T6: a sweep under way stops at the call's limit, and the call "
	"comes back partly pushed with the time-limit warning") {
	const solver_turns_guard off;
	using clock = std::chrono::steady_clock;
	using namespace std::chrono_literals;
	// 2^39 - 7 is prime, so no two factors below 2^20 have it as their
	// product. The sweep has to go through the factors and takes many times
	// the limit: only a clock read inside it ends the call near the limit.
	const tref phi = parse("ex x:bv[40] ex y:bv[40] "
		"x * y = {549755813881}:bv[40] && x > {1}:bv[40] && y > {1}:bv[40] "
		"&& x < {1048576}:bv[40] && y < {1048576}:bv[40].");
	ap::flush_solver_dependent<node_t>();
	const clock::time_point start = clock::now();
	const auto r = ap::anti_prenex<node_t>(phi,
		ap::keep_no_functional<node_t>, 500ms);
	CHECK(clock::now() - start < 3s);
	REQUIRE(r.has_value());
	REQUIRE(r.value() != nullptr);
	size_t warnings = 0;
	for (const auto& n : r.report().nodes())
		if (n.tag == code::warning) {
			++warnings;
			CHECK(node_attr_value(r.report(), n, label::limit)
				== int64_t{ 0 });
		}
	CHECK(warnings == 1);
	CHECK(tau::get(r.value()).find_top(is_child_quantifier<node_t>)
		!= nullptr);
	CHECK(!ap::time_limit_expired());
}

// --- the turns (§7) ------------------------------------------------------------------
// A turn of a microsecond ends before cvc5 is asked: `out of time` on demand.

namespace {

using std::chrono::microseconds;
using std::chrono::seconds;

/// A question the solver answers in a turn, and whose sweep polls its hook
/// before it ends.
tref slow_sweep_query() {
	return ap::canonicalise_binder_ids<node_t>(parse(
		"ex a:bv[16] ex b:bv[16] ex c:bv[16] ex d:bv[16] "
		"ex e:bv[16] ex f:bv[16] ex g:bv[16] ex h:bv[16] ex i:bv[16] "
		"ex j:bv[16] ex k:bv[16] ex l:bv[16] ex m:bv[16] ex o:bv[16] "
		"ex p:bv[16] ex q:bv[16] a < b && b < c && c < d && d < e "
		"&& e < f && f < g && g < h && i = a + h && j = b + g "
		"&& k = c + f && l = d + e && m = i ^ j && o = k ^ l "
		"&& p = m ^ o && q = p + a && a < q."));
}

} // namespace

TEST_CASE("U1: the solver answers in its first turn, and the sweep never "
	"begins") {
	using engine = ap::blast_detail::engine;
	// 7 is odd, so `7·x = 3` has a solution. A long turn, so that the
	// solver's speed does not matter.
	const solver_turns_guard turns({ seconds(10) });
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[5] * { 7 }:bv[5] = { 3 }:bv[5])."));
	auto c = ctx_of(k);
	const size_t nodes = engine::V.size();
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(k, c) == true);
	CHECK(engine::V.size() == nodes);
	CHECK(ap::taint_count<node_t>() == before);
#ifdef TAU_CACHE
	CHECK(linear_answer(k) == ap::answer::sat);
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
}

TEST_CASE("U2: a first turn out of time leaves the question to the sweep, and "
	"the solver records nothing") {
	// 6x is even. The sweep ends before its stop hook is first polled.
	const solver_turns_guard turns({ microseconds(1) });
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[5] * { 6 }:bv[5] = { 3 }:bv[5])."));
	auto c = ctx_of(k);
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(k, c) == false);
	CHECK(ap::taint_count<node_t>() == before);
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(k) == false);
	CHECK(!linear_answer(k).has_value());
#endif
}

TEST_CASE("U3: a turn the sweep's hook poses answers, and stops the sweep") {
	using engine = ap::blast_detail::engine;
	// The first turn is out of time, the sweep begins, and at its first poll
	// the second turn decides: a = 0 … g = 6, h = 8 gives q = 15.
	const solver_turns_guard turns({ microseconds(1), seconds(60) });
	const tref k = slow_sweep_query();
	auto c = ctx_of(k);
	const size_t before = ap::taint_count<node_t>();
	{
		const ap::call_scope call(std::chrono::minutes(10));
		CHECK(ap::decide_finite<node_t>(k, c) == true);
		CHECK(engine::V.size() > 1);
		CHECK(!ap::time_limit_expired());
		CHECK(ap::call_cut_off().empty());
	}
	CHECK(ap::taint_count<node_t>() == before);
#ifdef TAU_CACHE
	CHECK(linear_answer(k) == ap::answer::sat);
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
}

#ifdef TAU_CACHE
TEST_CASE("U4: a question the solver gave up on is the sweep's alone") {
	const tref k = ap::canonicalise_binder_ids<node_t>(chain_query(3));
	solver_gave_up_on(k);
	CHECK(ap::ask<node_t>(k) == ap::answer::sat);
	auto c = ctx_of(k);
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(k, c) == true);
	CHECK(ap::taint_count<node_t>() == before);
	CHECK(linear_answer(k) == ap::answer::unknown);
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(k) == true);
}
#endif

TEST_CASE("U5: a sweep past its budget leaves the solver, still in play after "
	"a turn out of time, to decide alone") {
	// 13 is odd, so `13·x = 9` has a solution.
	const solver_turns_guard turns({ microseconds(1) });
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[6] * { 13 }:bv[6] = { 9 }:bv[6])."));
	qbf_node_max_guard g(0);
	auto c = ctx_of(k);
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(k, c) == true);
	CHECK(ap::taint_count<node_t>() == before);
#ifdef TAU_CACHE
	CHECK(linear_answer(k) == ap::answer::sat);
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
}

TEST_CASE("U6: when both give up the answer is unknown and one taint, with "
	"the algebra's message when its own bound ended the solver's last turn") {
	qbf_node_max_guard g(0);
#ifdef TAU_CACHE
	{
		// The solver gave up on the question before: no message.
		const tref k = ap::canonicalise_binder_ids<node_t>(chain_query(4));
		solver_gave_up_on(k);
		auto c = ctx_of(k);
		const ap::call_scope call(std::chrono::steady_clock::duration::max());
		const size_t before = ap::taint_count<node_t>();
		CHECK(!ap::decide_finite<node_t>(k, c).has_value());
		CHECK(ap::taint_count<node_t>() == before + 1);
		CHECK(ap::call_cut_off().empty());
	}
#endif
	{
		// A turn longer than bv-solve-timeout, which ends it: the solver's
		// last. cvc5 does not decide this alternation in a second.
		const bv_solver_guard knobs(1);
		const solver_turns_guard turns({ seconds(5) });
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(
			"all x ex y all z ex u (!(x:bv[32] ^ y:bv[32] = z:bv[32] "
			"& u:bv[32]) && z:bv[32] - u:bv[32] < z:bv[32] + y:bv[32] "
			"&& !(x:bv[32] & z:bv[32] = (y:bv[32] | u:bv[32]) "
			"+ { 3 }:bv[32]))."));
		auto c = ctx_of(k);
		const ap::call_scope call(std::chrono::steady_clock::duration::max());
		const size_t before = ap::taint_count<node_t>();
		CHECK(!ap::decide_finite<node_t>(k, c).has_value());
		CHECK(ap::taint_count<node_t>() == before + 1);
		CHECK(ap::call_cut_off() == bv_solve_timeout_message());
		CHECK(!ap::time_limit_expired());
#ifdef TAU_CACHE
		CHECK(!linear_answer(k).has_value());
		CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k).has_value());
#endif
	}
	CHECK(time_budget_exhausted().empty());
}

TEST_CASE("U7: with no turns the sweep goes first and the solver after it") {
	const solver_turns_guard off;
	// 5 is odd, so `5·x = 2` has a solution; `10·x = 5` does not.
	const tref swept = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[5] * { 5 }:bv[5] = { 2 }:bv[5])."));
	const tref asked = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[6] * { 10 }:bv[6] = { 5 }:bv[6])."));
	CHECK(decide(swept) == true);
	{
		qbf_node_max_guard g(0);
		CHECK(decide(asked) == false);
	}
#ifdef TAU_CACHE
	CHECK(ap::lookup<node_t, ap::table::qbf_memo>(swept) == true);
	CHECK(!linear_answer(swept).has_value());
	CHECK(linear_answer(asked) == ap::answer::unsat);
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(asked).has_value());
#endif
}

#ifdef TAU_CACHE
TEST_CASE("U8: a plain refusal does not retire the linear solver") {
	// 9 is odd, so `9·x = 4` has a solution. With no nodes and no
	// turns, the linear decision must still be asked after the sweep.
	const tref k = ap::canonicalise_binder_ids<node_t>(parse(
		"ex x (x:bv[5] * { 9 }:bv[5] = { 4 }:bv[5])."));
	const solver_turns_guard off;
	ap::store<node_t, ap::table::solver_memo>({ k, closed_decision::plain },
		ap::answer::unknown);
	auto c = ctx_of(k);
	c.qbf_node_max = 0;
	const size_t before = ap::taint_count<node_t>();
	CHECK(ap::decide_finite<node_t>(k, c) == true);
	CHECK(ap::taint_count<node_t>() == before);
	CHECK(!ap::lookup<node_t, ap::table::qbf_memo>(k));
	CHECK(linear_answer(k) == ap::answer::sat);
	CHECK(ap::ask<node_t>(k) == ap::answer::unknown);
	ap::flush_solver_dependent<node_t>();
}
#endif

// --- the reset ---------------------------------------------------------------------

TEST_CASE("two open projections with one universal closing have different answers") {
	// With only x free no x equals every y. With both free they can
	// agree or differ. The universal closing is identical in both.
	const tref all = ap::canonicalise_binder_ids<node_t>(parse(
		"all x, y (x:bv[3] = y:bv[3])."));
	auto c = ctx_of(all);
	const tref one = dual_of(all, 1), two = dual_of(all, 2);
	CHECK(ap::decide_finite_open<node_t>(all, one, c) == ap::closing::unsat);
	CHECK(ap::decide_finite_open<node_t>(all, two, c) == ap::closing::neither);
	CHECK(ap::decide_finite_open<node_t>(all, one, c) == ap::closing::unsat);
	c.qbf_open_node_max = 0;
	CHECK(ap::decide_finite_open<node_t>(all, two, c) == ap::closing::unknown);
}

TEST_CASE("numbers tied bit by bit are swept within a small table") {
	// No comparison reads both numbers. With all bits of x before those of y the table
	// has 2^14 nodes for what it has read of x.
	std::string ties;
	for (size_t bit = 0; bit < 14; ++bit) {
		const std::string one = "{ " + std::to_string(size_t{1} << bit) + " }:bv[14]";
		ties += (bit ? " && " : "") + ("(x:bv[14] & " + one + " = " + one
			+ " <-> y:bv[14] & " + one + " = " + one + ")");
	}
	qbf_node_max_guard g(size_t{1} << 13);
	struct row { const char* prefix; bool truth; };
	for (const row& q : { row{ "all x ex y (", true }, row{ "ex x all y (", false } }) {
		const tref k = ap::canonicalise_binder_ids<node_t>(
			parse((q.prefix + ties + ").").c_str()));
		auto c = ctx_of(k);
		const auto r = ap::blast_detail::sweep<node_t>(k, c);
		REQUIRE( r.has_value() );
		CHECK( r->truth == q.truth );
	}
}

TEST_CASE("R1: even a universe below the budget is reset, and every verdict stays") {
	using engine = ap::blast_detail::engine;
	struct row { const char* q; bool truth; };
	// The first row takes no product; J1's and J4's take one, open and
	// closed; B17's is LINEAR.
	const row rows[] = {
		{ "ex x (x:bv[2] & { 2 }:bv[2] = { 2 }:bv[2]).", true },
		{ "all x (x:bv[2] & { 2 }:bv[2] = { 2 }:bv[2]).", false },
		{ r13, false },
		{ "all x ex y, z (y:bv[2] & { 1 }:bv[2] = x:bv[2] & { 1 }:bv[2] "
			"&& z:bv[2] | x:bv[2] = { 3 }:bv[2] "
			"&& !(x:bv[2] = { 3 }:bv[2])).", false },
		{ "ex x, y (x:bv[2] & y:bv[2] = { 1 }:bv[2] "
			"&& y:bv[2] = { 3 }:bv[2]).", true },
		{ "ex x, y (x:bv[2] & y:bv[2] = { 1 }:bv[2] "
			"&& x:bv[2] & { 1 }:bv[2] = { 0 }:bv[2]).", false },
		{ "ex x (x:bv[6] * { 11 }:bv[6] = { 7 }:bv[6]).", true } };
	auto sweep = [](const char* q) {
		const tref k = ap::canonicalise_binder_ids<node_t>(parse(q));
		auto c = ctx_of(k);
		return ap::blast_detail::sweep<node_t>(k, c);
	};
	auto verdicts = [&rows, &sweep]() {
		std::vector<std::optional<bool>> v;
		for (const row& r : rows) {
			const auto s = sweep(r.q);
			v.push_back(s ? std::optional(s->truth) : std::nullopt);
		}
		return v;
	};
	std::vector<std::optional<bool>> expected;
	for (const row& r : rows) expected.push_back(r.truth);
	CHECK(verdicts() == expected);
	// Leave a product in a table well below the next sweep's cap.
	REQUIRE(sweep(rows[4].q).has_value());
	REQUIRE(!ap::blast_detail::relational_products.empty());
	const size_t before = engine::V.size();
	REQUIRE(before < ap::qbf_node_max);
	REQUIRE(sweep(rows[0].q).has_value());
	CHECK(engine::V.size() < before);
	CHECK(ap::blast_detail::relational_products.empty());
	CHECK(ap::blast_detail::member_supports.empty());
	CHECK(verdicts() == expected);
}

} // TEST_SUITE
