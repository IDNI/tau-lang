// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A specification `run` refuses as the user's error, a stream named with a
// reserved internal prefix or a free variable, gets the same error from
// every command that gives a verdict on it: the same code, message and
// offending name. Before, `realizable` answered T, or, where the self-check
// ran, gave its internal error, as if Tau contradicted itself.

#include "test_init.h"
#include "test_tau_helpers.h"

#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace idni::tau_lang;

namespace {

// rep as printed.
std::string report_of(const report& rep) {
	std::ostringstream os;
	rep.print(os);
	return os.str();
}

// The errors of rep and the warnings that name a free variable, each with
// its code and its message and labels.
std::vector<std::pair<code, std::string>> refusal_of(const report& rep) {
	std::vector<std::pair<code, std::string>> out;
	for (size_t k = 0; k < rep.nodes().size(); ++k) {
		const auto tag = rep.nodes()[k].tag;
		const std::string text = rep.format_message(k);
		if (is_error(tag) || (is_warning(tag)
			&& text.find("cannot appear free") != std::string::npos))
				out.emplace_back(tag, text);
	}
	return out;
}

// The refusal `run` gives for text (get_interpreter of the spec text).
std::vector<std::pair<code, std::string>> run_refusal(
	const std::string& text)
{
	auto program = api<node_t>::get_interpreter(text + ".");
	INFO(report_of(program.report()));
	REQUIRE_FALSE(program.has_value());
	auto refusal = refusal_of(program.report());
	REQUIRE_FALSE(refusal.empty());
	CHECK(report_has_code(program.report(), code::invalid_argument));
	return refusal;
}

} // namespace

// The streams are named for this file: a stream's type holds for the whole
// process.
TEST_SUITE("verdicts refuse what run refuses") {

	TEST_CASE("a reserved stream name gets the error of run"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const std::string text : {
			// the safety route
			"G(o__warmup[t]:bv[2] = i161[t]:bv[2])",
			// the game
			"G F(o__warmup[t]:bv[2] = i161[t-1]:bv[2])" })
		{
			CAPTURE(text);
			const auto run = run_refusal(text);
			CHECK(run.back().second.find("name=o__warmup")
				!= std::string::npos);
			auto fm = api<node_t>::get_formula(text);
			REQUIRE(fm.has_value());
			for (const auto& [name, verdict] : {
				std::pair{ "realizable", api<node_t>::realizable(fm.value()) },
				std::pair{ "unrealizable",
					api<node_t>::unrealizable(fm.value()) },
				std::pair{ "sat", api<node_t>::sat(fm.value()) },
				std::pair{ "unsat", api<node_t>::unsat(fm.value()) },
				std::pair{ "valid", api<node_t>::valid(fm.value()) } })
			{
				CAPTURE(name);
				INFO(report_of(verdict.report()));
				CHECK_FALSE(verdict.has_value());
				CHECK(refusal_of(verdict.report()) == run);
			}
			for (bool realizability : { true, false }) {
				CAPTURE(realizability);
				auto core = api<node_t>::unsat_core(fm.value(),
					realizability);
				INFO(report_of(core.report()));
				CHECK_FALSE(core.has_value());
				CHECK(refusal_of(core.report()) == run);
			}
		}
	}

	TEST_CASE("a free variable gets the error of run from realizable"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const std::string text : {
			// the game
			"G(o162[t]:bv[2] = y:bv[2]) && G F(o163[t]:bv[2] = i162[t]:bv[2])",
			// the safety route
			"G(o164[t]:bv[2] = y:bv[2] + i164[t]:bv[2]) && "
				"G(o164[t]:bv[2] != i164[t]:bv[2])",
			// no stream: the whole-query solver
			"y:bv[2] = {1}:bv[2]" })
		{
			CAPTURE(text);
			const auto run = run_refusal(text);
			auto fm = api<node_t>::get_formula(text);
			REQUIRE(fm.has_value());
			for (const auto& [name, verdict] : {
				std::pair{ "realizable", api<node_t>::realizable(fm.value()) },
				std::pair{ "unrealizable",
					api<node_t>::unrealizable(fm.value()) } })
			{
				CAPTURE(name);
				INFO(report_of(verdict.report()));
				CHECK_FALSE(verdict.has_value());
				CHECK(refusal_of(verdict.report()) == run);
			}
			auto core = api<node_t>::unsat_core(fm.value(), true);
			INFO(report_of(core.report()));
			CHECK_FALSE(core.has_value());
			CHECK(refusal_of(core.report()) == run);
		}
	}

	// The refusal does not wait for the self-check: with the check off,
	// realizable refuses as before. Before: T.
	TEST_CASE("the refusal does not depend on the self-check") {
		const std::string text = "G(o165[t]:bv[2] = y:bv[2] + "
			"i165[t]:bv[2]) && G(o165[t]:bv[2] != i165[t]:bv[2])";
		const auto run = run_refusal(text);
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		const size_t saved = api<node_t>::get_ltl_self_check_steps();
		api<node_t>::set_ltl_self_check_steps(0);
		auto r = api<node_t>::realizable(fm.value());
		api<node_t>::set_ltl_self_check_steps(saved);
		INFO(report_of(r.report()));
		CHECK_FALSE(r.has_value());
		CHECK(refusal_of(r.report()) == run);
	}

	// sat decides open formulas, and `run` refuses one: a T of sat has no
	// program to be checked on, so it stands with a warning, and is no
	// internal error. Before: the internal error of the check.
	TEST_CASE("sat answers on a free variable, unchecked") {
		auto fm = api<node_t>::get_formula("G(o166[t]:sbf = x)");
		REQUIRE(fm.has_value());
		auto r = api<node_t>::sat(fm.value());
		const std::string printed = report_of(r.report());
		INFO(printed);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK_FALSE(report_has_code(r.report(), code::internal_error));
		CHECK(printed.find("not checked on a run of its program")
			!= std::string::npos);
	}

	// Controls, the same before and after: an uninterpreted constant keeps
	// a specification closed, and a variable that normalization folds
	// away leaves none free, for `run` as for realizable.
	TEST_CASE("what run takes, realizable decides") {
		for (const std::string text : {
			"G(o167[t]:sbf = <:c>:sbf)",
			"G(o168[t]:sbf = 0) && z:sbf = z:sbf" })
		{
			CAPTURE(text);
			auto program = api<node_t>::get_interpreter(text + ".");
			INFO(report_of(program.report()));
			CHECK(program.has_value());
			auto fm = api<node_t>::get_formula(text);
			REQUIRE(fm.has_value());
			auto r = api<node_t>::realizable(fm.value());
			INFO(report_of(r.report()));
			REQUIRE(r.has_value());
			CHECK(r.value());
		}
	}
}
