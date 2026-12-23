// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "tau_diagnostics.h"

#include <sstream>
#include <string>
#include <vector>

using namespace idni::tau_lang;

namespace {

// The index of the first node of @p rep whose message or name is @p text,
// or the node count when there is none.
size_t node_named(const report& rep, std::string_view text) {
	const auto& ns = rep.nodes();
	for (size_t i = 0; i < ns.size(); ++i)
		if (rep.str(ns[i].key) == text) return i;
	return ns.size();
}

}

TEST_SUITE("tau_diagnostics") {

	TEST_CASE("a rejected candidate is named under its scope and demoted") {
		report r;
		report cand;
		cand.error(code::unsat, "the candidate failed");
		append_rejected_candidate(r, "the candidate lost",
			"line one\nline two", std::move(cand));
		CHECK( !r.has_error() );
		const auto& ns = r.nodes();
		size_t scope = node_named(r, "rejected candidate");
		size_t why = node_named(r, "the candidate lost");
		size_t err = node_named(r, "the candidate failed");
		REQUIRE( scope < ns.size() );
		REQUIRE( why < ns.size() );
		REQUIRE( err < ns.size() );
		CHECK( ns[why].parent == static_cast<int32_t>(scope) );
		CHECK( ns[err].parent == static_cast<int32_t>(scope) );
		CHECK( is_warning(ns[err].tag) );
		CHECK( node_attr_text(r, ns[why], tau_lang::label::value)
			== std::optional<std::string>("line one line two") );
	}

	TEST_CASE("a long candidate is truncated") {
		report r;
		append_rejected_candidate(r, "the candidate lost",
			std::string(200, 'x'), report{});
		size_t why = node_named(r, "the candidate lost");
		REQUIRE( why < r.nodes().size() );
		CHECK( node_attr_text(r, r.nodes()[why], tau_lang::label::value)
			== std::optional<std::string>(std::string(120, 'x') + "...") );
	}

	TEST_CASE("without demotion the errors of the candidate stay") {
		report r;
		report cand;
		cand.error(code::unsat, "the candidate failed");
		append_rejected_candidate(r, "the candidate lost", "c",
			std::move(cand), false);
		CHECK( r.has_error() );
		size_t err = node_named(r, "the candidate failed");
		REQUIRE( err < r.nodes().size() );
		CHECK( is_error(r.nodes()[err].tag) );
	}
	// A search that gave up inside its own scope adds the error that says
	// so after the candidates: it belongs in that scope. The refutations of
	// the candidates were demoted by rebuilding the whole report, which
	// dropped the open scope, and the error landed at the root.
	TEST_CASE("a give-up error added after a gave-up candidate stays in "
		"the open scope")
	{
		report r;
		report cand;
		{
			auto inner = cand.open("inner check");
			cand.error(code::unsat, "no solution found");
		}
		cand.error(code::solver_error, "the budget stopped it");
		{
			auto sc = r.open("the search");
			append_gave_up_candidate(r, "the candidate gave up", "c",
				std::move(cand));
			r.error(code::solver_error, "the search could not decide");
		}
		const auto& ns = r.nodes();
		size_t scope = node_named(r, "the search");
		size_t err = node_named(r, "the search could not decide");
		size_t refuted = node_named(r, "no solution found");
		size_t gave_up = node_named(r, "the budget stopped it");
		REQUIRE( scope < ns.size() );
		REQUIRE( err < ns.size() );
		REQUIRE( refuted < ns.size() );
		REQUIRE( gave_up < ns.size() );
		CHECK( ns[err].parent == static_cast<int32_t>(scope) );
		// the refutation inside the give-up is a warning, in its place
		CHECK( is_warning(ns[refuted].tag) );
		CHECK( ns[refuted].parent == static_cast<int32_t>(
			node_named(r, "inner check")) );
		// control: the give-up itself stays an error
		CHECK( is_error(ns[gave_up].tag) );
		CHECK( ns[gave_up].tag == code::solver_error );
	}

	// control: a candidate with no refutation joins as it is, and the error
	// after it stays in the scope too
	TEST_CASE("a gave-up candidate without a refutation keeps its errors") {
		report r;
		report cand;
		cand.error(code::solver_error, "the budget stopped it");
		{
			auto sc = r.open("the search");
			append_gave_up_candidate(r, "the candidate gave up", "c",
				std::move(cand));
			r.error(code::solver_error, "the search could not decide");
		}
		const auto& ns = r.nodes();
		size_t scope = node_named(r, "the search");
		size_t err = node_named(r, "the search could not decide");
		size_t gave_up = node_named(r, "the budget stopped it");
		REQUIRE( scope < ns.size() );
		REQUIRE( err < ns.size() );
		REQUIRE( gave_up < ns.size() );
		CHECK( ns[err].parent == static_cast<int32_t>(scope) );
		CHECK( ns[gave_up].tag == code::solver_error );
	}
	TEST_CASE("a hidden pause leaves another error of the step printed") {
		report r;
		r.error(code::invalid_argument, "the update failed");
		r.error(code::invalid_state,
			std::string(tau_lang::messages::auto_continue_is_false));
		hide_step_pause(r);
		size_t upd = node_named(r, "the update failed");
		size_t pause = node_named(r, tau_lang::messages::auto_continue_is_false);
		REQUIRE( upd < r.nodes().size() );
		REQUIRE( pause < r.nodes().size() );
		CHECK( r.nodes()[pause].printed );
		CHECK_FALSE( r.nodes()[upd].printed );
		std::stringstream ss;
		r.print(ss);
		CHECK( ss.str().find("the update failed") != std::string::npos );
		CHECK( ss.str().find(tau_lang::messages::auto_continue_is_false)
			== std::string::npos );
	}
	TEST_CASE("the messages of a rejected candidate are hidden from print") {
		report r;
		report cand;
		cand.error(code::unsat, "the candidate failed");
		append_rejected_candidate(r, "the candidate lost", "c",
			std::move(cand));
		r.warning("the result warns");
		std::vector<std::string> hidden;
		hide_rejected_candidates(r, [&](const std::string& m) {
			hidden.push_back(m);
		});
		REQUIRE( hidden.size() == 1 );
		CHECK( hidden[0].find("the candidate failed") != std::string::npos );
		report outer;
		outer.append(r);
		std::stringstream ss;
		outer.print(ss);
		CHECK( ss.str().find("the candidate failed") == std::string::npos );
		CHECK( ss.str().find("the candidate lost") != std::string::npos );
		CHECK( ss.str().find("the result warns") != std::string::npos );
		std::stringstream again;
		outer.reprint(again);
		CHECK( again.str().find("the candidate failed") != std::string::npos );
	}
	TEST_CASE("a repeated error is not hidden by a warning with its text") {
		// a later part that gave up in the same words as the first one: its
		// demoted candidate comes before the error of the failure
		report r;
		report cand;
		cand.error(code::unsat, "the part could not be decided");
		append_rejected_candidate(r, "the candidate lost", "c",
			std::move(cand));
		r.error(code::unsat, "the part could not be decided");
		hide_repeated_messages(r);
		size_t warn = node_named(r, "the part could not be decided");
		REQUIRE( warn < r.nodes().size() );
		CHECK( is_warning(r.nodes()[warn].tag) );
		size_t err = warn + 1;
		while (err < r.nodes().size() && !is_error(r.nodes()[err].tag))
			++err;
		REQUIRE( err < r.nodes().size() );
		CHECK_FALSE( r.nodes()[err].printed );
		CHECK_FALSE( r.nodes()[warn].printed );
	}
	TEST_CASE("a message repeated at the same severity is still hidden once") {
		report r;
		r.error(code::unsat, "the same error");
		r.error(code::unsat, "the same error");
		r.warning("the same warning");
		r.warning("the same warning");
		hide_repeated_messages(r);
		size_t shown = 0, hidden = 0;
		for (const auto& n : r.nodes()) {
			if (!is_error(n.tag) && !is_warning(n.tag)) continue;
			(n.printed ? hidden : shown)++;
		}
		CHECK( shown == 2 );
		CHECK( hidden == 2 );
	}
	TEST_CASE("a line that only says a step failed is hidden after its cause") {
		report r;
		r.error(code::parse_error, "Unable to parse { 17 }");
		r.error(code::parse_error,
			tau_lang::messages::constant_of_type_failed);
		r.error(code::type_error, tau_lang::messages::type_inference_failed);
		prepare_for_print(r);
		std::ostringstream os;
		r.print(os);
		CHECK( os.str().find("Unable to parse { 17 }") != std::string::npos );
		CHECK( os.str().find(tau_lang::messages::constant_of_type_failed)
			== std::string::npos );
		CHECK( os.str().find(tau_lang::messages::type_inference_failed)
			== std::string::npos );
	}
	TEST_CASE("the semantic check gives its reason as a warning") {
		report r;
		r.warning("a quantifier around a temporal operator");
		r.error(code::type_error,
			tau_lang::messages::formula_has_semantic_error);
		prepare_for_print(r);
		std::ostringstream os;
		r.print(os);
		CHECK( os.str().find("a quantifier around") != std::string::npos );
		CHECK( os.str().find(tau_lang::messages::formula_has_semantic_error)
			== std::string::npos );
	}
	TEST_CASE("a line that only says a step failed stays when it is alone") {
		report r;
		r.warning("a warning is no cause");
		r.error(code::type_error, tau_lang::messages::type_inference_failed);
		prepare_for_print(r);
		std::ostringstream os;
		r.print(os);
		CHECK( os.str().find(tau_lang::messages::type_inference_failed)
			!= std::string::npos );
	}
	// compile, after `run` refused a formula whose every strategy failed
	// ltl-verify-strategy, asks the decision, which refuses it too: the
	// refusal, its own error and so the last, is passed on, never UNKNOWN.
	TEST_CASE("a decision that refused closes as a refusal") {
		result<bool> r;
		r.report().error(code::solver_error, "a step gave up");
		r.report().error(code::unsupported_operation,
			"the formula is refused");
		result<bool> c = close_without_verdict(r, "compile: ");
		REQUIRE_FALSE( c.has_value() );
		const std::string refused = "compile: "
			+ std::string(tau_lang::messages::no_verdict_refused);
		size_t at = node_named(c.report(), refused);
		REQUIRE( at < c.report().nodes().size() );
		CHECK( c.report().nodes()[at].tag == code::unsupported_operation );
	}
	// A refusal of a step before the decision's own error is not the
	// decision's answer: the decision's own error is passed on alone.
	TEST_CASE("a decision undecided after a refused step passes on its error") {
		result<bool> r;
		r.report().error(code::unsupported_operation, "a step is refused");
		r.report().error(code::solver_error, "the decision gave up");
		const size_t before = r.report().nodes().size();
		result<bool> c = close_without_verdict(r, "compile: ");
		REQUIRE_FALSE( c.has_value() );
		CHECK( c.report().nodes().size() == before );
		size_t at = node_named(c.report(), "the decision gave up");
		REQUIRE( at < c.report().nodes().size() );
		CHECK( c.report().nodes()[at].tag == code::solver_error );
	}
}
