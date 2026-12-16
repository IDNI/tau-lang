// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Differential check of the qlt propositional synthesis (Algorithms A, B and
// D and the constant-output path) against the default path, which decides
// the same formulas by the abstraction and the data game. Both claim to be
// exact, so every formula of the qlt suites gets the same verdict with the
// synthesis (ltl_propositional_synthesis set, as in production) as without
// it. That must hold before those algorithms can be removed: the data game
// then decides qlt alone. Each decision also reports the route that ended
// it (ltl_route_tally), to measure what the removal moves to the data game.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

#include <cstring>
#include <map>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

namespace {

// The qlt formulas of test_ltl_aba.cpp, test_algorithm_b.cpp,
// test_algorithm_d.cpp and the qlt cases of the realizable_cmd,
// ba_constants_cmd and ltl_routing_verdicts REPL tests. Formulas with a
// lookback are in: Algorithms A, B and D accept o1[t-1] and fix the steps
// before 0 by conventions of their own, so a difference there is one of
// theirs. Past operators are left out, as the dispatch is never offered them.
const char* const corpus[] = {
	// no input: Algorithm A (D under ltl-alg D) or the constant output
	"G (o1[t]:qlt = o1[t-1]:qlt).",
	"G (o1[t]:qlt > o1[t-1]:qlt).",
	"G (o1[t]:qlt > o1[t-1]:qlt) && G (o1[t]:qlt < o1[t-1]:qlt).",
	"G (o1[t]:qlt > {0}:qlt).",
	"F (o1[t]:qlt > {1/2}:qlt).",
	"G (o1[t]:qlt > {0}:qlt) && G (o1[t]:qlt < {0}:qlt).",
	"G (o1[t]:qlt > {1/2}:qlt) && G (o1[t]:qlt < {0}:qlt).",
	"G (F (o1[t]:qlt > {0}:qlt)).",
	"(o1[t]:qlt > {0}:qlt) until (o1[t]:qlt < {0}:qlt).",
	"!(o1[t]:qlt = {0}:qlt until o1[t]:qlt != {0}:qlt).",
	"(G (o1[t-1]:qlt > {0}:qlt)) && (F (o1[t]:qlt > {1}:qlt)).",
	"(G (o1[t-1]:qlt >= {0}:qlt)) && (F (o1[t]:qlt > {1}:qlt)).",
	"F (o1[t]:qlt = {0}:qlt && o1[t]:qlt = {1}:qlt).",
	"F (o1[t]:qlt = {1/3}:qlt && o1[t]:qlt = {2/3}:qlt).",
	"F (o1[t]:qlt = {3}:qlt).",
	"F (o1[t]:qlt = {-7/3}:qlt).",
	"G (o1[t]:qlt = {3}:qlt).",
	"((o1[t]:qlt = {3}:qlt) until (o1[t]:qlt = {1}:qlt)) until "
		"(o1[t]:qlt = {-1}:qlt).",
	"(o1[t]:qlt = {0}:qlt) until ((o1[t]:qlt = {1}:qlt) until "
		"(o1[t]:qlt = {2}:qlt)).",
	"((o1[t]:qlt = {3}:qlt) until (o1[t]:qlt = {1}:qlt)) until "
		"((o1[t]:qlt = {3}:qlt) && (o1[t]:qlt = {1}:qlt)).",
	"F (o1[t]:qlt > {1/5}:qlt && o1[t]:qlt < {1/4}:qlt).",
	"F (o1[t]:qlt > {1/5}:qlt && o1[t]:qlt < {2/3}:qlt && "
		"o1[t]:qlt != {3/8}:qlt).",
	"G (F (o1[t]:qlt > {1/5}:qlt && o1[t]:qlt < {1/4}:qlt)) && "
		"G (F (o1[t]:qlt < {-1000}:qlt)).",
	"F (o1[t]:qlt > {9223372036854775807}:qlt).",
	"F (o1[t]:qlt > {9223372036854775806}:qlt && "
		"o1[t]:qlt < {9223372036854775807}:qlt).",
	// two outputs, which A's single output slot declines
	"(o1[t]:qlt = {3}:qlt) release (o2[t]:qlt = {1/2}:qlt).",
	"F (o1[t]:qlt > {0}:qlt && o2[t]:qlt < {0}:qlt).",
	// inputs: Algorithm B or the constant output
	"G (o1[t]:qlt > i1[t]:qlt).",
	"G (o1[t]:qlt > i1[t-1]:qlt).",
	"G (o1[t]:qlt > i1[t]:qlt) && G (o1[t]:qlt < i1[t]:qlt).",
	"G (F (o1[t]:qlt > i1[t]:qlt)).",
	"G F ((o1[t]:qlt < i1[t]:qlt) && (o1[t]:qlt > {0}:qlt)).",
	"G F ((o1[t]:qlt > i1[t]:qlt) && (o1[t]:qlt != {0}:qlt)).",
	"G F ((o1[t]:qlt != i1[t]:qlt) && {5}:qlt <= o1[t]:qlt && "
		"o1[t]:qlt <= {6}:qlt).",
	"G F ((o1[t]:qlt < i1[t]:qlt) && {5}:qlt <= o1[t]:qlt && "
		"o1[t]:qlt <= {6}:qlt).",
	"G (i1[t]:qlt > {0}:qlt -> o1[t]:qlt > {0}:qlt).",
	"F (o1[t]:qlt = {3}:qlt && i1[t]:qlt = {3}:qlt).",
	"F (i1[t]:qlt <= {1}:qlt) || F (i1[t]:qlt >= {1}:qlt).",
	"F (i1[t]:qlt < {1}:qlt) || F (i1[t]:qlt > {1}:qlt).",
	"G (o1[t]:qlt = i1[t]:qlt) && "
		"G (i1[t]:qlt = {1}:qlt -> F (o1[t]:qlt !< {1}:qlt)).",
	"F (o1[t]:qlt > {0}:qlt) && "
		"G (!(i1[t]:qlt > {0}:qlt && i2[t]:qlt < {0}:qlt)).",
	"((o1[t]:qlt = {3}:qlt) until (o1[t]:qlt = i1[t-1]:qlt)) until "
		"(o1[t]:qlt = {1/2}:qlt).",
	"G ((o1[t]:qlt = i1[t]:qlt) && (o1[t]:qlt = i2[t]:qlt)).",
	"F ((o1[t]:qlt = {3}:qlt) && (o1[t]:qlt = i1[t-2]:qlt)).",
	"(o1[t]:qlt = i1[t]:qlt) until (o2[t]:qlt = i2[t]:qlt).",
	// uninterpreted constants, which only the default path decides
	"F (o1[t]:qlt = {c}:qlt && i1[t]:qlt = {c}:qlt).",
	"G F ((o1[t]:qlt < i1[t]:qlt) && (o1[t]:qlt > {a}:qlt)).",
};

// A verdict and the routes that ended its decision, joined by '+'.
struct decision {
	std::string verdict;
	std::string route;
};

// Decides @p fm with ltl-alg @p alg, with the qlt propositional synthesis or
// without it.
decision decide(tref fm, const char* alg, bool propositional) {
	struct saved_switches {
		std::string alg = ltl_algorithm_param;
		bool propositional = ltl_propositional_synthesis;
		~saved_switches() {
			ltl_algorithm_param = alg;
			ltl_propositional_synthesis = propositional;
		}
	} saved;
	ltl_algorithm_param = alg;
	ltl_propositional_synthesis = propositional;
	// The verdict memos are keyed on the formula and not on this switch:
	// the earlier decision of the same formula would answer for this one.
	tree<node_t>::clear_caches();
	const auto before = ltl_route_tally;
	auto r = is_ltl_aba_realizable<node_t>(fm, 0, false);
	decision d{ r.has_value() ? (r.value() ? "T" : "F") : "no verdict", "" };
	for (const auto& [name, n] : ltl_route_tally) {
		auto it = before.find(name);
		if (n > (it == before.end() ? 0 : it->second))
			d.route += (d.route.empty() ? "" : "+") + name;
	}
	if (d.route.empty()) d.route = "abstraction";
	return d;
}

bool qlt_route(const decision& d) {
	return d.route.find("qlt ") != std::string::npos;
}

bool reads_input(const char* s) {
	return std::strstr(s, "i1[") || std::strstr(s, "i2[");
}

} // namespace

TEST_SUITE("qlt propositional synthesis against the data game") {

	TEST_CASE("every qlt formula gets the same verdict on both routes"
		* doctest::skip(!ltlsynt_available()))
	{
		std::map<std::string, std::map<std::string, size_t>> routes;
		std::ostringstream report;
		size_t claimed = 0, claimed_by_d = 0;
		for (const char* s : corpus) {
			const std::string text = s;
			CAPTURE(text);
			tref fm = spec_main(text);
			REQUIRE(fm != nullptr);
			// what the decision is once the algorithms are gone
			const decision game = decide(fm, "auto", false);
			// the switch keeps every formula from the dispatch
			CHECK_FALSE(qlt_route(game));
			const decision dispatch = decide(fm, "auto", true);
			CAPTURE(game.route);
			CAPTURE(dispatch.route);
			// a verdict, or none, on both: a verdict only the dispatch
			// gives is one the removal would lose
			CHECK(dispatch.verdict == game.verdict);
			++routes["without"][game.route];
			++routes["auto"][dispatch.route];
			if (qlt_route(dispatch)) ++claimed;
			report << dispatch.verdict << " / " << game.verdict << "  "
				<< dispatch.route << " / " << game.route;
			// D applies to no formula that reads an input; auto already
			// runs A on all others, so ltl-alg A adds nothing
			if (!reads_input(s)) {
				const decision d = decide(fm, "D", true);
				CAPTURE(d.route);
				// D's give-ups are counted, not compared
				if (d.verdict != "no verdict"
					&& game.verdict != "no verdict")
					CHECK(d.verdict == game.verdict);
				++routes["ltl-alg D"][d.route];
				if (d.route.find("qlt algorithm D") != std::string::npos)
					++claimed_by_d;
				report << "  D: " << d.verdict << " " << d.route;
			}
			report << "  " << text << "\n";
		}
		for (const auto& [pass, counts] : routes) {
			report << pass << ":";
			for (const auto& [route, n] : counts)
				report << " " << route << " " << n << ";";
			report << "\n";
		}
		MESSAGE("verdict with / without the dispatch, routes with / "
			"without:\n" << report.str());
		// the comparison is empty unless the dispatch claimed formulas
		CHECK(claimed > 0);
		CHECK(claimed_by_d > 0);
	}

	// Two routes that agree can both be wrong: verdicts the qlt suites state.
	TEST_CASE("the known verdicts hold on both routes"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const auto& [s, expected] : {
			std::pair{ "G (F (o1[t]:qlt > {0}:qlt)).", "T" },
			std::pair{ "G (o1[t]:qlt > {1/2}:qlt) && "
				"G (o1[t]:qlt < {0}:qlt).", "F" },
			std::pair{ "G (F (o1[t]:qlt > i1[t]:qlt)).", "T" },
			std::pair{ "G (o1[t]:qlt > i1[t]:qlt) && "
				"G (o1[t]:qlt < i1[t]:qlt).", "F" } })
		{
			const std::string text = s;
			CAPTURE(text);
			tref fm = spec_main(text);
			REQUIRE(fm != nullptr);
			CHECK(decide(fm, "auto", true).verdict == expected);
			CHECK(decide(fm, "auto", false).verdict == expected);
		}
	}
}
