// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Differential check of the qlt Algorithm D (`ltl-alg D`) against the
// default path, which decides the same formulas by the abstraction and the
// data game. Both claim to be exact, so every formula of the qlt suites that
// D decides gets the same verdict from both. The default path is the only
// one `auto`, `A` and `B` take: no qlt propositional synthesis claims a
// formula there. Each decision also reports the route that ended it
// (ltl_route_tally).

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

#include <cstring>
#include <map>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

namespace {

// The qlt formulas of the qlt suites (test_ltl_aba.cpp, test_algorithm_d.cpp
// and the qlt cases of the realizable_cmd, ba_constants_cmd and
// ltl_routing_verdicts REPL tests). Formulas with a
// lookback are in: Algorithm D accepts o1[t-1] and fixes the steps before 0
// by a convention of its own, so a difference there is one of D's. Past
// operators are left out, as the dispatch is never offered them.
const char* const corpus[] = {
	// no input: D applies under ltl-alg D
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
	// two outputs, which D's single output slot declines
	"(o1[t]:qlt = {3}:qlt) release (o2[t]:qlt = {1/2}:qlt).",
	"F (o1[t]:qlt > {0}:qlt && o2[t]:qlt < {0}:qlt).",
	// inputs, which D declines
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

bool qlt_route(const decision& d) {
	return d.route.find("qlt ") != std::string::npos;
}

bool reads_input(const char* s) {
	return std::strstr(s, "i1[") || std::strstr(s, "i2[");
}

} // namespace

TEST_SUITE("qlt Algorithm D against the data game") {

	TEST_CASE("every qlt formula D decides gets the default path's verdict"
		* doctest::skip(!ltlsynt_available()))
	{
		std::map<std::string, std::map<std::string, size_t>> routes;
		std::ostringstream report;
		size_t claimed_by_d = 0;
		for (const char* s : corpus) {
			const std::string text = s;
			CAPTURE(text);
			tref fm = spec_main(text);
			REQUIRE(fm != nullptr);
			// the decision as production makes it
			const decision game = decide(fm, "auto");
			CAPTURE(game.route);
			// no qlt propositional synthesis claims a formula by default
			CHECK_FALSE(qlt_route(game));
			++routes["auto"][game.route];
			report << game.verdict << "  " << game.route;
			// D applies to no formula that reads an input
			if (!reads_input(s)) {
				const decision d = decide(fm, "D");
				CAPTURE(d.route);
				const bool by_d = d.route.find("qlt algorithm D")
					!= std::string::npos;
				// where D declines, the default path decides: the
				// same decision
				if (!by_d) CHECK(d.verdict == game.verdict);
				// D's give-ups are counted, not compared
				else if (d.verdict != "no verdict"
					&& game.verdict != "no verdict")
					CHECK(d.verdict == game.verdict);
				++routes["ltl-alg D"][d.route];
				if (by_d) ++claimed_by_d;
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
		MESSAGE("verdict and route by default, then under ltl-alg D:\n"
			<< report.str());
		// the comparison is empty unless D claimed formulas
		CHECK(claimed_by_d > 0);
	}

	// ltl-alg A and B are deprecated and have no effect: the default path
	// decides, with the verdict and the route it gives under auto, for a
	// formula without an input and for one with an input.
	TEST_CASE("ltl-alg A and B decide as auto does"
		* doctest::skip(!ltlsynt_available()))
	{
		for (const char* s : {
			"G (F (o1[t]:qlt > {0}:qlt)).",
			"G (F (o1[t]:qlt > i1[t]:qlt))." })
		{
			const std::string text = s;
			CAPTURE(text);
			tref fm = spec_main(text);
			REQUIRE(fm != nullptr);
			const decision game = decide(fm, "auto");
			CHECK(game.verdict == "T");
			for (const char* alg : { "A", "B" }) {
				CAPTURE(alg);
				const decision d = decide(fm, alg);
				CHECK_FALSE(qlt_route(d));
				CHECK(d.verdict == game.verdict);
				CHECK(d.route == game.route);
			}
		}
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
			CHECK(decide(fm, "auto").verdict == expected);
			CHECK(decide(fm, "D").verdict == expected);
		}
	}
}
