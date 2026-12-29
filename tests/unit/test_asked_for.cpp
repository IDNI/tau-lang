// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "asked_for.h"
#include "test_tau_helpers.h"

#include <algorithm>
#include <sstream>
#include <string_view>

namespace {

// One key, the specification o = 0. A constant zero output realizes it,
// but the truth of that statement cannot replace the specification.
struct row {
	std::optional<std::string_view> text;
	auto find() const { return text; }
	void keep(std::string_view s) { text = s; }
};

const asked_for form, verdict = asked_for::verdict();
constexpr std::string_view formula = "o = 0", yes = "T";

std::string_view rule(asked_for what) {
	return what.verdict_alone() ? yes : formula;
}

} // namespace

TEST_SUITE("what is asked") {

TEST_CASE("a rule can depart only for a verdict and its row stays there") {
	two_sides<row> memo;
	const auto before = asked_for::departures();
	CHECK(rule(form) == formula);
	CHECK(asked_for::departures() == before);
	memo.keep(verdict, before, rule(verdict));
	CHECK(asked_for::departures() == before + 1);
	CHECK_FALSE(memo.find(form));
	CHECK(memo.find(verdict) == yes);
}

TEST_CASE("asking for a verdict without a departure shares the answer in both orders") {
	for (auto first : {form, verdict}) {
		two_sides<row> memo;
		const auto before = asked_for::departures();
		CHECK_FALSE(memo.find(first));
		memo.keep(first, before, formula);
		CHECK(memo.find(form) == formula);
		CHECK(memo.find(verdict) == formula);
		CHECK(asked_for::departures() == before);
	}
}

TEST_CASE("a verdict-only hit marks its caller even when no rule runs again") {
	two_sides<row> inner, outer;
	const auto start = asked_for::departures();
	inner.keep(verdict, start, rule(verdict));
	const auto before = asked_for::departures();
	const auto hit = inner.find(verdict);
	REQUIRE(hit == yes);
	outer.keep(verdict, before, *hit);
	CHECK(asked_for::departures() == before + 1);
	CHECK_FALSE(outer.find(form));
	CHECK(outer.find(verdict) == yes);
}

TEST_CASE("a decider's report cannot enter an enclosing formula row") {
	two_sides<row> memo;
	const auto before = asked_for::departures();
	const auto line = rule(verdict);
	memo.keep(form, before, line);
	CHECK_FALSE(memo.find(form));
	CHECK_FALSE(memo.find(verdict));
}

TEST_CASE("a shared answer takes priority and leaves its caller shareable") {
	two_sides<row> memo;
	const auto start = asked_for::departures();
	memo.keep(verdict, start, rule(verdict));
	const auto before = asked_for::departures();
	memo.keep(form, before, rule(form));
	CHECK(memo.find(verdict) == formula);
	CHECK(asked_for::departures() == before);
}

TEST_CASE("a reference fill can neither depart nor take a verdict-only hit") {
	two_sides<row> memo;
	const auto start = asked_for::departures();
	memo.keep(verdict, start, rule(verdict));
	const auto before = asked_for::departures();
	const asked_for::form_scope only_forms;
	CHECK_FALSE(memo.find(verdict));
	CHECK(rule(verdict) == formula);
	CHECK(asked_for::departures() == before);
}

}

TEST_SUITE("verdict rows") {

#ifdef TAU_PACK_HAS_BA_BV
// The output can stay 1, the input can stay 0. Both decisions must say
// which construction replaces sd, even when no new process was started.
TEST_CASE("a repeated decision gives the same warning and counts only new calls"
	* doctest::skip(!ltlsynt_available()))
{
	const definitions_scope<node_t> session;
	const scoped_value pipeline{ltl_fixpoint_route_param, false};
	const scoped_value algorithm{ltl_synth_algo_param, "sd"};
	tau::clear_caches();
	for (bool wins : {true, false}) {
		tref fm = spec_or_fail(wins ? "G F (o1[t]:bv[1] = 1)."
			: "G F (i1[t]:bv[1] = 1).");
		std::string first;
		for (bool output : {true, false, false, true}) {
			auto answer = is_tau_formula_sat<node_t>(fm, 0, output);
			REQUIRE(answer.has_value());
			CHECK(answer.value() == wins);
			std::ostringstream lines;
			answer.report().print_pending(lines);
			CHECK(lines.str().find("--algo=sd is not used") != std::string::npos);
			if (first.empty()) first = lines.str();
			else CHECK(lines.str() == first);
#ifdef TAU_CACHE
			const auto& rep = answer.report();
			const bool called = std::ranges::any_of(rep.nodes(), [&](const auto& n) {
				return n.tag == code::info_count && rep.str(n.key) == "ltlsynt_calls";
			});
			CHECK(called == output);
#endif
		}
	}
}
#endif

#ifdef TAU_CACHE
using clauses = verdict_rows<node_t, verdict_kind::clause>;
using formulas = verdict_rows<node_t, verdict_kind::formula>;
using feasibility = verdict_rows<node_t, verdict_kind::data>;

TEST_CASE("a hit keeps warnings and errors in their scopes without replaying work") {
	tau::clear_caches();
	report first;
	{
		auto scope = first.open("decision");
		first.count("ltlsynt_calls", size_t{1});
		first.warning("one warning", {{tau_lang::label::value, "a term"}});
		auto rejected = first.open(tau_lang::messages::rejected_candidate);
		first.info("why the candidate lost");
		first.error(code::solver_error, "one error");
		clauses(tau::_F()).keep(false, first);
	}
	// Printing one answer marks its messages, never those of the next answer.
	for (int i = 0; i < 2; ++i) {
		report hit;
		CHECK(clauses(tau::_F()).find(hit) == false);
		const auto& ns = hit.nodes();
		REQUIRE(ns.size() == 4);
		CHECK(ns[0].tag == code::info_scope);
		CHECK(hit.str(ns[0].key) == "decision");
		CHECK(ns[1].parent == 0);
		CHECK(diag::is_warning(ns[1].tag));
		CHECK(hit.str(ns[1].key) == "one warning");
		CHECK(node_attr_text(hit, ns[1], tau_lang::label::value) == "a term");
		CHECK(ns[2].tag == code::info_scope);
		CHECK(ns[2].parent == 0);
		CHECK(ns[3].parent == 2);
		CHECK(ns[3].tag == code::solver_error);
		CHECK(hit.format_message(3) == "one error");
		CHECK(hit.has_error());
		CHECK_FALSE(ns[3].printed);
		hide_rejected_candidates(hit, [](const std::string&) {});
		CHECK(ns[3].printed);
		CHECK_FALSE(ns[1].printed);
	}
}

TEST_CASE("a verdict answers only its own question, step and reading") {
	tau::clear_caches();
	const scoped_value bound{cache_bound, size_t{1}};
	report warning, hit;
	warning.warning("first step");
	const tref f = tau::_T();
	formulas(f).keep(true, warning);
	CHECK_FALSE(clauses(f).find(hit));
	CHECK_FALSE(feasibility(f).find(hit));
	CHECK_FALSE(formulas(f, 1).find(hit));
	{
		const scoped_value work{data_game_most_work, data_game_most_work + 1};
		CHECK_FALSE(formulas(f).find(hit));
	}
	clauses(f).keep(true, {});
	feasibility(f).keep(true, {});
	feasibility(tau::_F()).keep(false, {});
	CHECK(feasibility(f).find(hit) == true);
	CHECK(formulas(f).find(hit) == true);
	CHECK(report_tells_message(hit));
	formulas(f, 1).keep(true, {});
	CHECK_FALSE(formulas(f).find(hit));
	CHECK(clauses(f).find(hit) == true);
	formulas(f).keep(true, {});
	report again;
	CHECK(formulas(f).find(again) == true);
	CHECK(again.nodes().empty());
}

TEST_CASE("a question inside another budget cannot leave a row for it") {
	tau::clear_caches();
	const tref f = tau::_F();
	report hit;
	const formulas outer(f);
	formulas(f, 1).keep(false, {});
	{
		const scoped_value other{ltl_fixpoint_route_param, !ltl_fixpoint_route_param};
		CHECK_FALSE(formulas(f, 1).find(hit));
		outer.keep(false, {});
		CHECK_FALSE(formulas(f).find(hit));
		formulas(f, 1).keep(false, {});
	}
	outer.keep(false, {});
	CHECK(formulas(f).find(hit) == false);
	CHECK_FALSE(formulas(f, 1).find(hit));
}

TEST_CASE("neither a spent time budget nor a departure leaves a verdict row") {
	tau::clear_caches();
	const tref f = tau::_T();
	report hit;
	const feasibility check(f);
	{
		time_budget_handled budget;
		note_time_budget_exhausted("out of time");
		check.keep(true, {});
	}
	CHECK_FALSE(feasibility(f).find(hit));
	const clauses clause(f);
	const formulas whole(f);
	REQUIRE(verdict.verdict_alone());
	clause.keep(true, {});
	whole.keep(true, {});
	CHECK_FALSE(clauses(f).find(hit));
	CHECK_FALSE(formulas(f).find(hit));
}

#ifdef TAU_PACK_HAS_BA_NLANG
TEST_CASE("an assumption logged once per decision keeps even the enclosing row out") {
	tau::clear_caches();
	const tref x = tau::build_bf_variable("x", nlang_type_id<node_t>());
	const tref f = tau::build_bf_eq_0(x);
	const ltl_verdict_scope decision;
	for (int i = 0; i < 2; ++i) {
		const formulas whole(f);
		auto checked = aba_existential_feasibility<node_t>(f);
		REQUIRE(checked.has_value());
		CHECK(checked.value() == true);
		CHECK(ltl_assumption_said);
		whole.keep(true, checked.report());
		report hit;
		CHECK_FALSE(feasibility(f).find(hit));
		CHECK_FALSE(formulas(f).find(hit));
	}
}
#endif
#endif // TAU_CACHE

}
