// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Every answer T to realizability is checked on a run of the program `run`
// makes of the specification (--ltl-self-check-steps), whichever procedure
// gave it. Before, only the LTL route of `realizable` ran the check: the
// whole-query solver, the safety fixpoints, `sat`, the answer to
// a semantic negation and the sat fallback of an input-free formula answered
// T with no run.

#include "test_init.h"
#include "test_tau_helpers.h"
#ifdef TAU_PACK_HAS_BA_NLANG
#include "boolean_algebras/nlang/nlang_llm.h"
#endif

#include <algorithm>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

// These cases are about the LTL pipeline. The environment can run them on the
// direct fixpoint route instead.
[[maybe_unused]] static const int pipeline_by_default =
	setenv("TAU_LTL_FIXPOINT_ROUTE", "off", 0);

namespace {

// rep as printed.
std::string report_of(const report& rep) {
	std::ostringstream os;
	rep.print(os);
	return os.str();
}

// Whether rep holds the timing scope of a self-check.
bool self_checked(const report& rep) {
	return std::ranges::any_of(rep.nodes(), [&](const auto& n) {
		return n.tag == code::info_micros && rep.str(n.key) == "self-check";
	});
}

} // namespace

// The streams are named for this file: a stream's type holds for the whole
// process.
TEST_SUITE("self-check of every route") {

	TEST_CASE("every route that answers T runs the self-check"
		* doctest::skip(!ltlsynt_available()))
	{
		struct route { const char* name; const char* formula; bool sat; };
		for (const auto& [name, formula, by_sat] : {
			// non-temporal and input-free: the whole-query solver
			route{ "fast path", "o141[0]:bv[8] = {1}:bv[8]", false },
			// no game operator: the safety fixpoints
			route{ "safety", "G(o142[t]:bv[1] = i142[t]:bv[1])", false },
			route{ "sat", "G(F(o144[t]:bv[2] < {2}:bv[2])) && "
				"G(F(o144[t]:bv[2] > {0}:bv[2]))", true },
			route{ "sat of a safety specification",
				"G(o145[t]:bv[1] = i145[t]:bv[1])", true } })
		{
			CAPTURE(name);
			auto fm = api<node_t>::get_formula(formula);
			REQUIRE(fm.has_value());
			auto r = by_sat ? api<node_t>::sat(fm.value())
				: api<node_t>::realizable(fm.value());
			INFO(report_of(r.report()));
			REQUIRE(r.has_value());
			CHECK(r.value());
			CHECK(self_checked(r.report()));
		}
	}

	// `-ψ` is the complement of the programs of ψ: a program that outputs
	// 0 once is outside G o146 = 1, so the set is nonempty, and its T is
	// checked on the program of the compiled set.
	TEST_CASE("the T of a complement is checked"
		* doctest::skip(!ltlsynt_available()))
	{
		auto fm = api<node_t>::get_formula("-(G (o146[t]:bv[1] = 1))");
		REQUIRE(fm.has_value());
		auto r = api<node_t>::realizable(fm.value());
		INFO(report_of(r.report()));
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(self_checked(r.report()));
	}

	// A T is checked on the program `run` makes. The bitvector quantifier
	// under F is one proposition of the skeleton, so the LTL pipeline
	// decides it and `run` has its program.
	TEST_CASE("the sat fallback agrees with run") {
		const std::string text =
			"F(all x:bv[8] (o147[t]:bv[8] * x = {0}:bv[8]))";
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		auto r = api<node_t>::realizable(fm.value());
		INFO(report_of(r.report()));
		auto program = api<node_t>::get_interpreter(text + ".");
		INFO(report_of(program.report()));
		CHECK(program.has_value());
		REQUIRE(r.has_value());
		CHECK(r.value());
	}

	// An input-free formula with a quantifier over an uninterpreted
	// constant under F. The sat fallback decided it once, and `run` could
	// not choose the constant before the first step, so its T stood with a
	// warning that the self-check did not run. The data game decides it
	// now: it chooses the constant (`<:c> = 0`) and its strategy is the
	// program the self-check runs. The T stands, checked, and is never a
	// contradiction; sat gives the same T. The data game takes its arena
	// from ltlsynt: without it, the next case holds.
	TEST_CASE("a quantifier over a constant under F is decided and checked"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string text = "F(o153[t]:bv[1] = 1 && "
			"all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))";
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		const std::string unchecked = "the self-check did not run";
		for (const bool realizable : { true, false }) {
			CAPTURE(realizable);
			auto r = realizable ? api<node_t>::realizable(fm.value())
				: api<node_t>::sat(fm.value());
			const std::string rep = report_of(r.report());
			INFO(rep);
			REQUIRE(r.has_value());
			CHECK(r.value());
			CHECK(rep.find("self_check_reads") != std::string::npos);
			CHECK(rep.find(unchecked) == std::string::npos);
			CHECK(rep.find("contradicts itself") == std::string::npos);
		}
	}

	// Without ltlsynt the data game has no arena, and the formula above is
	// decided by its satisfiability. `run` cannot choose the constant
	// before the first step, so the check cannot build the program: that
	// is no contradiction of a right T, which stands with a warning that
	// the self-check did not run.
	TEST_CASE("without ltlsynt the sat fallback keeps its T unchecked"
		* doctest::skip(ltlsynt_available()))
	{
		const std::string text = "F(o154[t]:bv[1] = 1 && "
			"all x:bv[8] (x * <:c>:bv[8] = {0}:bv[8]))";
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		const std::string unchecked = "the self-check did not run, so the "
			"verdict is not checked: the program of this verdict could not "
			"be built: ";
		for (const bool realizable : { true, false }) {
			CAPTURE(realizable);
			auto r = realizable ? api<node_t>::realizable(fm.value())
				: api<node_t>::sat(fm.value());
			const std::string rep = report_of(r.report());
			INFO(rep);
			REQUIRE(r.has_value());
			CHECK(r.value());
			CHECK(rep.find(unchecked) != std::string::npos);
			CHECK(rep.find("contradicts itself") == std::string::npos);
		}
	}

	// A T that `run` refutes is contradicted, not merely unchecked: the
	// program is not built because the specification is unsat, and the
	// answer is the internal error of the check. The formula is unsat (o148 is 1 at every
	// step from step 1 on and 0 at every step before one: written forward,
	// as every statement starts at step 0), and the T is forged.
	TEST_CASE("a T that run refutes stays an internal error") {
		const std::string text =
			"G(o148[t+1]:bv[1] = 1 && o148[t]:bv[1] = 0)";
		auto fm = api<node_t>::get_formula(text);
		REQUIRE(fm.has_value());
		auto program = api<node_t>::get_interpreter(text + ".");
		const std::string refusal = report_of(program.report());
		INFO(refusal);
		REQUIRE_FALSE(program.has_value());
		REQUIRE(last_error_code(program.report()) == code::unsat);
		auto r = checked_realizable_verdict<node_t>(nullptr, fm.value(),
			result<bool>(true));
		INFO(report_of(r.report()));
		CHECK_FALSE(r.has_value());
		CHECK(report_has_code(r.report(), code::internal_error));
		CHECK(report_of(r.report()).find("Tau contradicts itself: it "
			"found this specification realizable, but the program of "
			"that verdict could not be built") != std::string::npos);
		CHECK(report_of(r.report()).find("the self-check did not run")
			== std::string::npos);
	}

	// Controls, the same before and after: an F runs no check, nor does a
	// formula that reads no stream, which no program runs, nor a check of 0
	// steps.
	TEST_CASE("no check where nothing is run") {
		auto unrealizable = api<node_t>::get_formula(
			"G(o148[t]:bv[1] = i148[t]:bv[1]) && "
			"G(o148[t]:bv[1] != i148[t]:bv[1])");
		REQUIRE(unrealizable.has_value());
		auto f = api<node_t>::realizable(unrealizable.value());
		REQUIRE(f.has_value());
		CHECK_FALSE(f.value());
		CHECK_FALSE(self_checked(f.report()));
		auto closed = api<node_t>::get_formula("{1}:bv[8] != {0}:bv[8]");
		REQUIRE(closed.has_value());
		auto t = api<node_t>::sat(closed.value());
		REQUIRE(t.has_value());
		CHECK(t.value());
		CHECK_FALSE(self_checked(t.report()));
		const size_t saved = api<node_t>::get_ltl_self_check_steps();
		api<node_t>::set_ltl_self_check_steps(0);
		auto fast = api<node_t>::get_formula("o149[0]:bv[8] = {1}:bv[8]");
		REQUIRE(fast.has_value());
		auto off = api<node_t>::realizable(fast.value());
		api<node_t>::set_ltl_self_check_steps(saved);
		REQUIRE(off.has_value());
		CHECK(off.value());
		CHECK_FALSE(self_checked(off.report()));
	}

	// ltl_self_check gives a finding as one sentence. `run` refutes the
	// formula: o151 is 1 from step 1 on and 0 at every step before one.
	TEST_CASE("ltl_self_check names a program that cannot be built") {
		auto fm = api<node_t>::get_formula(
			"G(o151[t+1]:bv[1] = 1 && o151[t]:bv[1] = 0)");
		REQUIRE(fm.has_value());
		auto found = ltl_self_check<node_t>(fm.value(), 4);
		INFO(report_of(found.report()));
		REQUIRE(found.has_value());
		REQUIRE(found.value().has_value());
		CHECK(found.value()->starts_with(
			"the synthesized program could not be built: "));
	}

	// `run` decides neither way for a data quantifier over sbf, whose values
	// are not listed, with a `sometimes` in its scope under G, of an output
	// bound to an input: no exchange moves it, and the skeleton has no
	// proposition for it. An undecided
	// question contradicts no verdict: a T of it stands, unchecked, and the
	// warning gives the reason.
	TEST_CASE("a program that run leaves undecided contradicts nothing") {
		auto fm = api<node_t>::get_formula(
			"G(all x:sbf F(o155[t]:sbf = x)) && "
			"G(o156[t]:sbf = (o155[t]:sbf & i155[t]:sbf))");
		REQUIRE(fm.has_value());
		auto r = checked_realizable_verdict<node_t>(nullptr, fm.value(),
			result<bool>(true));
		const std::string rep = report_of(r.report());
		INFO(rep);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(rep.find("the self-check did not run, so the verdict is not "
			"checked: the program of this verdict could not be built: ")
			!= std::string::npos);
		CHECK(rep.find("contradicts itself") == std::string::npos);
	}

	// Under a cap of 16 nodes on the data game (a hook of the tests) the
	// program of these goals finds no solution at step 1, as in
	// test_repl-self_check_routes.cmake. A run that takes every step finds
	// nothing, which is the other consistent outcome.
	TEST_CASE("ltl_self_check names the step a run stops at"
		* doctest::skip(!ltlsynt_available()))
	{
		auto fm = api<node_t>::get_formula("G F(o152[t]:sbf = {a}:sbf) && "
			"G F(o152[t-2]:sbf = {b}:sbf)");
		REQUIRE(fm.has_value());
		struct cap_guard {
			size_t saved = data_game_test_max_nodes;
			cap_guard() {
				option_change_guard<node_t> g;
				data_game_test_max_nodes = 16;
			}
			~cap_guard() {
				option_change_guard<node_t> g;
				data_game_test_max_nodes = saved;
			}
		};
		auto found = [&] {
			cap_guard cap;
			return ltl_self_check<node_t>(fm.value(), 6);
		}();
		INFO(report_of(found.report()));
		REQUIRE(found.has_value());
		if (found.value()) CHECK(found.value()->starts_with(
			"the synthesized program could not run step 1: "));
	}

#ifdef TAU_PACK_HAS_BA_NLANG
	// The program of an nlang output asks the oracle at step 0. With no
	// API key it gets no answer, for want of a setting the user makes:
	// no contradiction, so the verdict stands, with a warning that it is
	// not checked and why. Before: the internal error, "could not run
	// step 0". An endpoint of this machine takes no provider's key from
	// the environment, and the suite's environment sets none.
	TEST_CASE("a program that needs the nlang key leaves its verdict "
		"unchecked" * doctest::skip(!ltlsynt_available()))
	{
		const llm_options saved = nlang_llm_options();
		nlang_llm_options() = {};
		nlang_llm_options().endpoint = "http://127.0.0.1:9";
		auto fm = api<node_t>::get_formula(
			"!(T S (o150[t]:nlang != {it rains}:nlang))");
		REQUIRE(fm.has_value());
		auto r = api<node_t>::sat(fm.value());
		nlang_llm_options() = saved;
		const std::string printed = report_of(r.report());
		INFO(printed);
		REQUIRE(r.has_value());
		CHECK(r.value());
		CHECK(self_checked(r.report()));
		CHECK(printed.find("the self-check did not run, so the verdict is "
			"not checked: the program of this verdict needs nlang-api-key, "
			"which is missing or not set up here") != std::string::npos);
		CHECK(printed.find("contradicts itself") == std::string::npos);
	}
#endif
}
