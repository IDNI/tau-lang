// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Differential check of the deprecated `ltl-alg A`, `B` and `D` against the
// default routing, which they take unchanged: every formula of the qlt suites
// gets the same verdict and the same route under each. Each decision also
// reports the route that ended it (ltl_route_tally).

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

#include <map>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

// These cases are about the LTL pipeline. The environment can run them on the
// direct fixpoint route instead.
[[maybe_unused]] static const int pipeline_by_default =
	setenv("TAU_LTL_FIXPOINT_ROUTE", "off", 0);

namespace {

// The qlt formulas of the qlt suites (test_ltl_aba.cpp and the qlt cases of
// the realizable_cmd, ba_constants_cmd and ltl_routing_verdicts REPL tests),
// with and without a lookback.
const char* const corpus[] = {
	// no input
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
	// two outputs
	"(o1[t]:qlt = {3}:qlt) release (o2[t]:qlt = {1/2}:qlt).",
	"F (o1[t]:qlt > {0}:qlt && o2[t]:qlt < {0}:qlt).",
	// inputs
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
	// uninterpreted constants
	"F (o1[t]:qlt = {c}:qlt && i1[t]:qlt = {c}:qlt).",
	"G F ((o1[t]:qlt < i1[t]:qlt) && (o1[t]:qlt > {a}:qlt)).",
};

// A verdict and the routes that ended its decision, joined by '+'.
struct decision {
	std::string verdict;
	std::string route;
};

// Decides @p fm with ltl-alg @p alg.
decision decide(tref fm, const char* alg) {
	struct saved_switches {
		std::string alg = ltl_algorithm_param;
		~saved_switches() { ltl_algorithm_param = alg; }
	} saved;
	ltl_algorithm_param = alg;
	// The switch is set directly, not through the option and its hook, so
	// the verdict memos still hold the decision under the other value.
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

bool by_data_game(const decision& d) {
	return d.route.find("data game") != std::string::npos;
}

} // namespace

TEST_SUITE("ltl-alg A, B and D against the default routing") {

	TEST_CASE("every qlt formula gets auto's verdict and route under A, B "
		"and D" * doctest::skip(!ltlsynt_available()))
	{
		std::map<std::string, size_t> routes;
		std::ostringstream report;
		size_t decided_by_game = 0;
		for (const char* s : corpus) {
			const std::string text = s;
			CAPTURE(text);
			tref fm = spec_main(text);
			REQUIRE(fm != nullptr);
			// the decision as production makes it
			const decision game = decide(fm, "auto");
			CAPTURE(game.route);
			++routes[game.route];
			if (by_data_game(game)) ++decided_by_game;
			report << game.verdict << "  " << game.route << "  " << text
				<< "\n";
			// a deprecated value changes neither the verdict nor the
			// route
			for (const char* alg : { "A", "B", "D" }) {
				CAPTURE(alg);
				const decision d = decide(fm, alg);
				CHECK(d.verdict == game.verdict);
				CHECK(d.route == game.route);
			}
		}
		report << "auto:";
		for (const auto& [route, n] : routes)
			report << " " << route << " " << n << ";";
		report << "\n";
		MESSAGE("verdict and route by default:\n" << report.str());
		// the corpus reaches the data game
		CHECK(decided_by_game > 0);
	}

	// Values that agree can all be wrong: verdicts the qlt suites state.
	TEST_CASE("the known verdicts hold under auto and D"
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
			CHECK(decide(fm, "auto").verdict == expected);
			CHECK(decide(fm, "D").verdict == expected);
		}
	}
}
