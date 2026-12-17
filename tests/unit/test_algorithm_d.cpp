// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for Algorithm D: synthesis parity game × T_1 product game.
//
// Algorithm D avoids putting structural constraints (Φ_δ, Ψ_I) into the
// LTL formula.  Instead it builds the propositional synthesis game for
// φ*(D_i) and solves the data-enriched product game (game × T_1) with
// Zielonka's algorithm.
//
// Test naming: ALG-D-01..05 (Phase 1 DPA infrastructure, kept for regression),
//              ALG-D-10..XX (Phase 2 product game correctness).

#include "test_init.h"
#include <algorithm>
#include <random>
#include <set>
#include <sstream>
#include <vector>
#include "test_tau_helpers.h"
#include "ltl_aba.h"
#include "algorithm_d_game.h"

using namespace idni::tau_lang;

// The verdict under the deprecated ltl-alg D, whose data game decides first:
// no verdict comes from Algorithm D, and these are the verdicts it gave.
static bool alg_d_realizable(const char* s) {
	ltl_algorithm_param = "D";
	tref fm = spec_main(s);
	bool result = false;
	if (fm != nullptr) {
		// This asks realizability directly: is_tau_formula_sat now
		// answers satisfiability only, and leaves an unrealizable
		// full-LTL formula undecided rather than false.
		fm = flatten_always_conjuncts<node_t>(fm);
		::result<bool> r = is_ltl_aba_realizable<node_t>(fm, 0, false);
		result = r.has_value() && r.value();
	}
	ltl_algorithm_param = "auto";
	return result;
}

// The value of the HOA label @p g when bit `i` of @p bits is AP `i`.
static bool eval_label(const std::string& g, int bits, int n_aps) {
	auto e = hoa_label::read(g);
	REQUIRE(e.has_value());
	return hoa_label::eval(*e, [&](size_t ap) {
		return ap < static_cast<size_t>(n_aps) && ((bits >> ap) & 1);
	});
}

// The states of a small game that player 1 wins, from the definition.
// Parity games are positionally determined: player 1 wins from s iff one of
// its positional strategies wins the play from s against every positional
// strategy of player 0. Under two positional strategies the play ends in a
// dead end, which its owner loses, or goes round a cycle, which player 1
// wins iff the highest priority on it is odd.
static std::set<size_t> win_player1_by_strategies(
	const alg_d::product_game& pg)
{
	const size_t n = pg.n_states;
	// the successor each state takes: the strategies of both players
	std::vector<size_t> choice(n, 0);
	auto won_by_1 = [&](size_t s) {
		std::vector<size_t> seen(n, n), path;
		for (size_t u = s; ; u = pg.succs[u][choice[u]]) {
			if (pg.succs[u].empty()) return pg.player[u] == 0;
			if (seen[u] < n) {
				int top = -1;
				for (size_t i = seen[u]; i < path.size(); ++i)
					top = std::max(top, pg.priority[path[i]]);
				return top % 2 == 1;
			}
			seen[u] = path.size();
			path.push_back(u);
		}
	};
	// the states where each player chooses, and the next strategy of one
	// player, counted like the digits of a number; false after the last
	std::vector<size_t> chooses[2];
	for (size_t u = 0; u < n; ++u)
		if (!pg.succs[u].empty())
			chooses[static_cast<size_t>(pg.player[u])].push_back(u);
	auto next = [&](const std::vector<size_t>& states) {
		for (size_t u : states) {
			if (++choice[u] < pg.succs[u].size()) return true;
			choice[u] = 0;
		}
		return false;
	};
	std::set<size_t> W1;
	for (size_t s = 0; s < n; ++s) {
		std::fill(choice.begin(), choice.end(), 0);
		do {
			bool every = true;
			do every = won_by_1(s);
			while (every && next(chooses[0]));
			for (size_t u : chooses[0]) choice[u] = 0;
			if (every) {
				W1.insert(s);
				break;
			}
		} while (next(chooses[1]));
	}
	return W1;
}

// ── Phase 1: guard evaluator and HOA game parser (regression) ────────────

TEST_SUITE("[Algorithm D: guard evaluator]") {

	TEST_CASE("[ALG-D-01] 't' guard is always true") {
		CHECK(eval_label("t", 0, 2));
		CHECK(eval_label("t", 3, 2));
	}

	TEST_CASE("[ALG-D-02] 'f' guard is always false") {
		CHECK_FALSE(eval_label("f", 0, 2));
		CHECK_FALSE(eval_label("f", 3, 2));
	}

	TEST_CASE("[ALG-D-03] single AP guard") {
		CHECK(     eval_label("0",  1, 2));  // AP0=true
		CHECK_FALSE(eval_label("0", 2, 2));  // AP0=false
	}

	TEST_CASE("[ALG-D-04] negation") {
		CHECK(     eval_label("!0", 0, 2));  // !AP0 when AP0=false
		CHECK_FALSE(eval_label("!0",1, 2));  // !AP0 when AP0=true
	}

	TEST_CASE("[ALG-D-05] conjunction") {
		CHECK(     eval_label("0 & 1",  3, 2));  // AP0=AP1=true
		CHECK_FALSE(eval_label("0 & 1", 1, 2));  // AP1=false
		CHECK_FALSE(eval_label("0 & 1", 2, 2));  // AP0=false
	}

	TEST_CASE("[ALG-D-06] disjunction") {
		CHECK(eval_label("0 | 1", 1, 2));
		CHECK(eval_label("0 | 1", 2, 2));
		CHECK_FALSE(eval_label("0 | 1", 0, 2));
	}

	TEST_CASE("[ALG-D-07] complex guard") {
		// "0 & !1" — AP0 true, AP1 false → only bitmask 01 = 1
		CHECK(     eval_label("0 & !1", 1, 2));
		CHECK_FALSE(eval_label("0 & !1", 3, 2));
		CHECK_FALSE(eval_label("0 & !1", 0, 2));
	}

	TEST_CASE("[ALG-D-08] D-pattern extraction uses AP names, not AP order") {
		alg_d::synth_game g;
		g.aps = {"r_0", "d_1", "d_0"};
		g.controllable = {true, true, true};
		CHECK(alg_d::d_pattern_from_assignment(g, 0b110, 2) == 0b11);
		CHECK(alg_d::d_pattern_from_assignment(g, 0b010, 2) == 0b10);
		CHECK(alg_d::d_pattern_from_assignment(g, 0b100, 2) == 0b01);
	}

	TEST_CASE("[ALG-D-09] D-pattern extraction ignores non-D controllable APs") {
		alg_d::synth_game g;
		g.aps = {"acc", "d_0", "grant"};
		g.controllable = {true, true, true};
		CHECK(alg_d::d_pattern_from_assignment(g, 0b111, 1) == 0b1);
		CHECK(alg_d::d_pattern_from_assignment(g, 0b101, 1) == 0b0);
	}

	TEST_CASE("[ALG-D-10] multi-digit D AP names are parsed by name") {
		CHECK(alg_d::d_index_from_ap_name("d_0") == 0);
		CHECK(alg_d::d_index_from_ap_name("d_10") == 10);
		CHECK(alg_d::d_index_from_ap_name("q_10") == -1);
		CHECK(alg_d::d_index_from_ap_name("d_x") == -1);
		alg_d::synth_game g;
		g.aps = {"d_10", "d_2", "d_0"};
		g.controllable = {true, true, true};
		CHECK(alg_d::d_pattern_from_assignment(g, 0b111, 11)
			== ((1 << 10) | (1 << 2) | 1));
		CHECK(alg_d::d_pattern_from_assignment(g, 0b011, 11)
			== ((1 << 10) | (1 << 2)));
	}

	TEST_CASE("[ALG-D-75] a D AP index longer than nine digits is rejected") {
		// 4294967296 is 2^32: an int accumulator wraps it to d_0.
		CHECK(alg_d::d_index_from_ap_name("d_4294967296") == -1);
		CHECK(alg_d::d_index_from_ap_name("d_99999999999999999999") == -1);
		CHECK(alg_d::d_index_from_ap_name("d_999999999") == 999999999);
		alg_d::synth_game g;
		g.aps = {"d_4294967296"};
		g.controllable = {true};
		CHECK(alg_d::d_pattern_from_assignment(g, 0b1, 1) == 0);
	}
}

// ── Phase 1: HOA game parser ──────────────────────────────────────────────

TEST_SUITE("[Algorithm D: HOA game parser]") {

	TEST_CASE("[ALG-D-32] full basic parse: states, aps, controllable, player, "
	          "trans, all-acceptance priorities") {
		std::string hoa = R"(HOA: v1
States: 2
Start: 0
AP: 2 "p0" "d_0"
controllable-AP: 1
spot-state-player: 0 1
acc-name: all
tool: ltlsynt
--BODY--
State: 0
[0] 1
[!0] 0
State: 1
[t] 1
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		CHECK(g.num_states == 2);
		CHECK(g.init == 0);
		REQUIRE(g.aps.size() == 2u);
		CHECK(g.aps[0] == "p0");
		CHECK(g.aps[1] == "d_0");
		REQUIRE(g.controllable.size() == 2u);
		CHECK_FALSE(g.controllable[0]);
		CHECK(g.controllable[1]);
		REQUIRE(g.player.size() == 2u);
		CHECK(g.player[0] == 0);
		CHECK(g.player[1] == 1);
		REQUIRE(g.trans.size() == 2u);
		REQUIRE(g.trans[0].size() == 2u);
		CHECK(std::get<0>(g.trans[0][0]) == "0");
		CHECK(std::get<1>(g.trans[0][0]) == 1);
		CHECK(std::get<0>(g.trans[0][1]) == "!0");
		CHECK(std::get<1>(g.trans[0][1]) == 0);
		REQUIRE(g.trans[1].size() == 1u);
		CHECK(std::get<0>(g.trans[1][0]) == "t");
		CHECK(std::get<1>(g.trans[1][0]) == 1);
		REQUIRE(g.state_priority.size() == 2u);
		CHECK(g.state_priority[0] == 1);
		CHECK(g.state_priority[1] == 1);
		REQUIRE(g.edge_priority.size() == 2u);
		REQUIRE(g.edge_priority[0].size() == 2u);
		CHECK(g.edge_priority[0][0] == -1);
		CHECK(g.edge_priority[0][1] == -1);
	}

	// The header comes from an external process; a garbled or absurd header
	// is a parse error, never a game built on a garbage count.
	TEST_CASE("[ALG-D-32b] garbled header integers are a parse error") {
		const std::string tail = R"(
AP: 1 "p0"
acc-name: all
--BODY--
State: 0
[t] 0
--END--
)";
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: abc\nStart: 0" + tail).has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 0\nStart: 0" + tail).has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 99999999999999999999\nStart: 0" + tail)
				.has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: -1" + tail).has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: x" + tail).has_error());
		// A count above the length of the text is garbled; ltl-hoa-max-states
		// bounds nothing, so a game above it is read.
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 100000\nStart: 0" + tail).has_error());
		const size_t saved = ltl_hoa_max_states_param;
		ltl_hoa_max_states_param = 3;
		auto ok4_r = alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 4\nStart: 0" + tail);
		ltl_hoa_max_states_param = saved;
		REQUIRE(ok4_r.has_value());
		CHECK(ok4_r.value().num_states == 4);
	}

	TEST_CASE("[ALG-D-32c] the parser reads more atomic propositions than "
	          "the product game enumerates; the product game refuses them") {
		std::string aps;
		for (int i = 0; i <= ltl_max_game_aps(); ++i)
			aps += " \"p" + std::to_string(i) + "\"";
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: "
			+ std::to_string(ltl_max_game_aps() + 1) + aps
			+ "\nspot-state-player: 1\nacc-name: all\nAcceptance: 0 t"
			"\n--BODY--\nState: 0\n[t] 0\n--END--\n";
		auto parsed = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(parsed.has_value());
		CHECK(parsed.value().aps.size()
			== (size_t)ltl_max_game_aps() + 1);
		std::vector<omcat::qlt_type3> T3(1);
		CHECK(alg_d::build_product_game(parsed.value(), 1, T3, {0}, 0, 0)
			.has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: -1\nacc-name: all"
			"\n--BODY--\nState: 0\n[t] 0\n--END--\n").has_error());
	}

	TEST_CASE("[ALG-D-32d] a decomposed multi-game text is refused") {
		std::string one = R"(HOA: v1
States: 1
Start: 0
AP: 1 "p0"
acc-name: all
--BODY--
State: 0
[t] 0
--END--
)";
		auto one_r = alg_d::parse_synth_game_hoa(one);
		REQUIRE(one_r.has_value());
		CHECK(one_r.value().num_states == 1);
		CHECK(alg_d::parse_synth_game_hoa(one + one).has_error());
	}

	TEST_CASE("[ALG-D-32e] a guard with an absurd AP index is not a label") {
		CHECK_FALSE(hoa_label::read("99999999999").has_value());
		CHECK(!hoa_label::to_dnf("99999999999").has_value());
		CHECK(hoa_label::to_dnf("0 & 1").has_value());
	}

	TEST_CASE("[ALG-D-32f] a game edge label that is not a label over the "
	          "AP table is a parse error") {
		auto game = [](const std::string& label) {
			return "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
				"controllable-AP: 1\nspot-state-player: 0\n"
				"acc-name: all\n--BODY--\nState: 0\n[" + label
				+ "] 0\n--END--\n";
		};
		CHECK(alg_d::parse_synth_game_hoa(game("0 & !1")).has_value());
		CHECK(alg_d::parse_synth_game_hoa(game("t")).has_value());
		for (const char* bad : { "x", "0 &", "(0", "0 1", "2", "!" }) {
			CAPTURE(bad);
			CHECK(alg_d::parse_synth_game_hoa(game(bad)).has_error());
		}
	}

	TEST_CASE("[ALG-D-33] Buchi acceptance: colored state and edge get priority 1") {
		std::string hoa = R"(HOA: v1
States: 1
Start: 0
AP: 1 "p0"
acc-name: Buchi 1 Inf(0)
Acceptance: 1 Inf(0)
--BODY--
State: 0 {0}
[t] 0 {0}
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.state_priority.size() == 1u);
		CHECK(g.state_priority[0] == 1);
		REQUIRE(g.edge_priority.size() == 1u);
		REQUIRE(g.edge_priority[0].size() == 1u);
		CHECK(g.edge_priority[0][0] == 1);
	}

	TEST_CASE("[ALG-D-34] co-Buchi acceptance: colored state and edge get the "
	          "dominant even priority") {
		// Fin(0): colour 0 marks the *rejecting* states.  Visiting them
		// infinitely often must lose for sys, so colour 0 has to map to an
		// even priority that dominates the uncoloured (odd) priority 1.
		std::string hoa = R"(HOA: v1
States: 1
Start: 0
AP: 1 "p0"
acc-name: co-Buchi 1 Fin(0)
Acceptance: 1 Fin(0)
--BODY--
State: 0 {0}
[t] 0 {0}
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.state_priority.size() == 1u);
		CHECK(g.state_priority[0] == 2);
		REQUIRE(g.edge_priority.size() == 1u);
		REQUIRE(g.edge_priority[0].size() == 1u);
		CHECK(g.edge_priority[0][0] == 2);
	}

	// LG-3: the solver is hardwired to max-odd, so every other parity
	// flavor must be normalized on parse. For "min even 3": reflect
	// (c' = 2 - c) then shift (+1, because reflecting around the even
	// k-1 = 2 keeps the winning parity even) -- so p = 3 - c.
	TEST_CASE("[ALG-D-35] parity min even is normalized to max odd") {
		std::string hoa = R"(HOA: v1
States: 2
Start: 0
AP: 1 "p0"
acc-name: parity min even 3
Acceptance: 3 Inf(0)
--BODY--
State: 0 {2}
State: 1
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.state_priority.size() == 2u);
		// color 2 (even, accepting under min-even since a run stuck on
		// state 0 has min color 2) must land on an ODD max-odd priority
		CHECK(g.state_priority[0] == 1);
		// uncolored stays at the neutral lowest priority
		CHECK(g.state_priority[1] == 0);
	}

	TEST_CASE("[ALG-D-35b] parity max even is shifted by one") {
		std::string hoa = R"(HOA: v1
States: 2
Start: 0
AP: 1 "p0"
acc-name: parity max even 3
Acceptance: 3 Inf(0)
--BODY--
State: 0 {2}
State: 1 {1}
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.state_priority.size() == 2u);
		CHECK(g.state_priority[0] == 3);  // even winner 2 -> odd 3
		CHECK(g.state_priority[1] == 2);  // odd loser 1 -> even 2
	}

	TEST_CASE("[ALG-D-35c] parity max odd is the identity") {
		std::string hoa = R"(HOA: v1
States: 2
Start: 0
AP: 1 "p0"
acc-name: parity max odd 3
Acceptance: 3 Inf(0)
--BODY--
State: 0 {2}
State: 1 {1}
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.state_priority.size() == 2u);
		CHECK(g.state_priority[0] == 2);
		CHECK(g.state_priority[1] == 1);
	}

	TEST_CASE("[ALG-D-36] controllable-AP with multiple indices") {
		std::string hoa = R"(HOA: v1
States: 1
Start: 0
AP: 3 "a" "b" "c"
controllable-AP: 0 2
--BODY--
State: 0
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.controllable.size() == 3u);
		CHECK(g.controllable[0]);
		CHECK_FALSE(g.controllable[1]);
		CHECK(g.controllable[2]);
	}

	TEST_CASE("[ALG-D-37] trans-acc detection") {
		std::string hoa_trans = R"(HOA: v1
States: 1
Start: 0
AP: 1 "p0"
properties: trans-acc
--BODY--
State: 0
--END--
)";
		auto g1_r = alg_d::parse_synth_game_hoa(hoa_trans);
		REQUIRE(g1_r.has_value());
		alg_d::synth_game g1 = g1_r.value();
		CHECK(g1.trans_acc);

		std::string hoa_no_trans = R"(HOA: v1
States: 1
Start: 0
AP: 1 "p0"
--BODY--
State: 0
--END--
)";
		auto g2_r = alg_d::parse_synth_game_hoa(hoa_no_trans);
		REQUIRE(g2_r.has_value());
		alg_d::synth_game g2 = g2_r.value();
		CHECK_FALSE(g2.trans_acc);
	}

	TEST_CASE("[ALG-D-38] quoted AP names have surrounding quotes stripped") {
		std::string hoa = R"(HOA: v1
States: 1
Start: 0
AP: 1 "my_ap"
--BODY--
State: 0
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.aps.size() == 1u);
		CHECK(g.aps[0] == "my_ap");
	}

	// In a body every line is a state or an edge, and a game read without
	// one of its lines may lack a transition, so the game is refused.
	TEST_CASE("[ALG-D-39] a body line that is no state and no edge is "
	          "refused") {
		std::string hoa = R"(HOA: v1
States: 2
Start: 0
AP: 2 "p0" "p1"
--BODY--
State: 0
[0] 1
not a transition line
[1] 0
--END--
)";
		CHECK(alg_d::parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("[ALG-D-41] Spot's dotted 'spot.state-player' header assigns "
	          "ownership") {
		// Spot (--print-game-hoa) writes the header name with a dot.  If the
		// parser only matches the dashed spelling every state stays env-owned
		// and the sys branch of build_product_game is never taken.
		std::string hoa = R"(HOA: v1
States: 3
Start: 0
AP: 2 "p0" "d_0"
controllable-AP: 1
spot.state-player: 0 1 1
acc-name: all
tool: ltlsynt
--BODY--
State: 0
[0] 1
State: 1
[t] 2
State: 2
[t] 1
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.player.size() == 3u);
		CHECK(g.player[0] == 0);
		CHECK(g.player[1] == 1);
		CHECK(g.player[2] == 1);
	}

	// Spot wraps the players of a large game onto indented lines; every
	// state past the first line would otherwise stay env-owned.
	TEST_CASE("[ALG-D-41b] a state-player header wrapped over lines assigns "
	          "every state") {
		std::string hoa = R"(HOA: v1
States: 4
Start: 0
AP: 2 "p0"
      "p1"
controllable-AP: 1
spot-state-player: 0 0
                   1 1
acc-name: all
Acceptance: 0 t
--BODY--
State: 0
[0] 2
[!0] 3
State: 1
[t] 2
State: 2
[t] 0
State: 3
[1] 1
[!1] 0
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.player.size() == 4u);
		CHECK(g.player[0] == 0);
		CHECK(g.player[1] == 0);
		CHECK(g.player[2] == 1);
		CHECK(g.player[3] == 1);
		REQUIRE(g.aps.size() == 2u);
		CHECK(g.aps[1] == "p1");
		CHECK(g.controllable[1]);
	}

	TEST_CASE("[ALG-D-61] the acceptance of a run that sees no colour") {
		CHECK(alg_d::acceptance_without_colors("Inf(0)") == false);
		CHECK(alg_d::acceptance_without_colors("Fin(0)") == true);
		CHECK(alg_d::acceptance_without_colors(" t") == true);
		CHECK(alg_d::acceptance_without_colors("f") == false);
		CHECK(alg_d::acceptance_without_colors(
			"Fin(2) & (Inf(1) | Fin(0))") == true);
		CHECK(alg_d::acceptance_without_colors(
			"Inf(0) | (Fin(1) & Inf(2))") == false);
		CHECK(alg_d::acceptance_without_colors("!Inf(3)") == true);
		CHECK_FALSE(alg_d::acceptance_without_colors("Inf(0) &").has_value());
		CHECK_FALSE(alg_d::acceptance_without_colors("Rabin").has_value());
	}

	TEST_CASE("[ALG-D-62] a parity acceptance is known, a generalized "
		"Buchi one is not")
	{
		auto game = [](const std::string& acc) {
			auto r = alg_d::parse_synth_game_hoa("HOA: v1\nStates: 1\n"
				"Start: 0\nAP: 1 \"p0\"\n" + acc + "--BODY--\n"
				"State: 0\n[t] 0\n--END--\n");
			REQUIRE(r.has_value());
			return r.value();
		};
		auto buchi = game("acc-name: Buchi\nAcceptance: 1 Inf(0)\n");
		CHECK(buchi.acc_known);
		CHECK_FALSE(buchi.acc_accepts_uncolored);
		auto cobuchi = game("acc-name: co-Buchi\nAcceptance: 1 Fin(0)\n");
		CHECK(cobuchi.acc_known);
		CHECK(cobuchi.acc_accepts_uncolored);
		auto parity = game("acc-name: parity max odd 3\n"
			"Acceptance: 3 Fin(2) & (Inf(1) | Fin(0))\n");
		CHECK(parity.acc_known);
		CHECK(parity.acc_accepts_uncolored);
		// Streett 1 is the parity condition max odd 2 by another name
		auto streett = game("acc-name: Streett 1\n"
			"Acceptance: 2 Fin(0) | Inf(1)\n");
		CHECK(streett.acc_known);
		CHECK(streett.acc_accepts_uncolored);
		auto buchi2 = game("acc-name: generalized-Buchi 2\n"
			"Acceptance: 2 Inf(0)&Inf(1)\n");
		CHECK_FALSE(buchi2.acc_known);
	}

	// ltlsynt names a parity condition of two colours Rabin 1 or Streett 1
	// (sd does, for F G p0 and for G F p0): each colour takes its place in
	// the order that makes the condition a parity one, and a mark of
	// several colours the one that decides it.
	TEST_CASE("[ALG-D-63] a parity condition by another name gives "
		"priorities")
	{
		auto game = [](const std::string& acc, const std::string& marks) {
			auto r = alg_d::parse_synth_game_hoa("HOA: v1\nStates: 2\n"
				"Start: 0\nAP: 1 \"p0\"\n" + acc
				+ "spot-state-player: 0 1\ncontrollable-AP: 0\n"
				"--BODY--\nState: 0\n[t] 1\nState: 1\n" + marks
				+ "--END--\n");
			REQUIRE(r.has_value());
			return r.value();
		};
		// Fin(0) & Inf(1): colour 0 rejects above all, colour 1 accepts
		auto rabin = game("acc-name: Rabin 1\nAcceptance: 2 Fin(0) & Inf(1)\n",
			"[0] 0 {0}\n[!0] 0 {1}\n");
		CHECK(rabin.acc_known);
		CHECK_FALSE(rabin.acc_accepts_uncolored);
		REQUIRE(rabin.edge_priority.size() == 2u);
		REQUIRE(rabin.edge_priority[1].size() == 2u);
		CHECK(rabin.edge_priority[1][0] % 2 == 0);
		CHECK(rabin.edge_priority[1][1] % 2 == 1);
		CHECK(rabin.edge_priority[1][0] > rabin.edge_priority[1][1]);
		// a mark of both colours is the rejecting one
		auto both = game("acc-name: Rabin 1\nAcceptance: 2 Fin(0) & Inf(1)\n",
			"[t] 0 {0 1}\n");
		CHECK(both.acc_known);
		CHECK_FALSE(both.multi_colored);
		REQUIRE(both.trans[1].size() == 1u);
		CHECK(std::get<2>(both.trans[1][0]) == 0);
		CHECK(both.edge_priority[1][0] == rabin.edge_priority[1][0]);
		// a mark naming a colour the condition does not have stays unread
		auto stray = game("acc-name: Buchi\nAcceptance: 1 Inf(0)\n",
			"[t] 0 {0 1}\n");
		CHECK(stray.multi_colored);
	}

	// A condition without acc-name is read by its meaning alone: the
	// priorities of one edge per colour, nullopt when the game is refused.
	TEST_CASE("[ALG-D-64] the orders that make a condition a parity one") {
		auto priorities = [](int n, const std::string& cond)
			-> std::optional<std::vector<int>>
		{
			std::string edges;
			for (int c = 0; c < n; ++c)
				edges += "[t] 0 {" + std::to_string(c) + "}\n";
			auto r = alg_d::parse_synth_game_hoa("HOA: v1\nStates: 1\n"
				"Start: 0\nAP: 1 \"p0\"\nAcceptance: " + std::to_string(n)
				+ " " + cond + "\n--BODY--\nState: 0\n" + edges
				+ "--END--\n");
			REQUIRE(r.has_value());
			if (!r.value().acc_known || r.value().multi_colored)
				return std::nullopt;
			return r.value().edge_priority[0];
		};
		// parity max odd 3 keeps its colours as priorities
		CHECK(priorities(3, "Fin(2) & (Inf(1) | Fin(0))")
			== std::vector<int>{ 0, 1, 2 });
		// parity min odd 3 reverses them, its top colour accepting
		auto min_odd = priorities(3, "Fin(0) & (Inf(1) | Fin(2))");
		REQUIRE(min_odd.has_value());
		REQUIRE(min_odd->size() == 3u);
		CHECK((*min_odd)[0] > (*min_odd)[1]);
		CHECK((*min_odd)[1] > (*min_odd)[2]);
		CHECK((*min_odd)[0] % 2 == 0);
		CHECK((*min_odd)[1] % 2 == 1);
		// Rabin 1: the rejecting colour 0 above the accepting colour 1
		CHECK(priorities(2, "Fin(0) & Inf(1)") == std::vector<int>{ 2, 1 });
		CHECK(priorities(1, "Inf(0)") == std::vector<int>{ 1 });
		CHECK(priorities(1, "Fin(0)") == std::vector<int>{ 0 });
		// a colour the condition does not read takes the lowest priority
		CHECK(priorities(2, "Inf(1)") == std::vector<int>{ 0, 1 });
		// generalized Buchi, generalized co-Buchi and Rabin 2 are none
		CHECK_FALSE(priorities(2, "Inf(0) & Inf(1)").has_value());
		CHECK_FALSE(priorities(2, "Fin(0) | Fin(1)").has_value());
		CHECK_FALSE(priorities(4, "(Fin(0) & Inf(1)) | (Fin(2) & Inf(3))")
			.has_value());
		// the complement of a colour set is not read
		CHECK_FALSE(priorities(1, "Inf(!0)").has_value());
	}

	// AL-11 / AL-RT2 (re-port of the pre-rebase [ALG-D-45]): an HOA whose
	// acceptance is `Acceptance: 0 t` and that carries NO acc-name: line is
	// trivially-all.  Without this every state got priority 0 (env-good),
	// the all-even game was won by env everywhere, and the formula was
	// reported UNREALIZABLE regardless of structure.
	TEST_CASE("[ALG-D-60] Acceptance: 0 t with no acc-name: is treated as trivially-all") {
		const char* fixture =
			"HOA: v1\n"
			"States: 1\n"
			"Start: 0\n"
			"AP: 1 \"p0\"\n"
			"Acceptance: 0 t\n"
			"--BODY--\n"
			"State: 0\n"
			"[t] 0\n"
			"--END--\n";
		auto g_r = alg_d::parse_synth_game_hoa(fixture);
		REQUIRE(g_r.has_value());
		auto g = g_r.value();
		REQUIRE(g.state_priority.size() == 1);
		CHECK(g.state_priority[0] == 1);
	}

	// ... and `Acceptance: 0 f` (never accepting) stays env-good.
	TEST_CASE("[ALG-D-60b] Acceptance: 0 f with no acc-name: stays priority 0") {
		const char* fixture =
			"HOA: v1\n"
			"States: 1\n"
			"Start: 0\n"
			"AP: 1 \"p0\"\n"
			"Acceptance: 0 f\n"
			"--BODY--\n"
			"State: 0\n"
			"[t] 0\n"
			"--END--\n";
		auto g_r = alg_d::parse_synth_game_hoa(fixture);
		REQUIRE(g_r.has_value());
		auto g = g_r.value();
		REQUIRE(g.state_priority.size() == 1);
		CHECK(g.state_priority[0] == 0);
	}

	// Under a parity condition a mark of two colours is the colour of it
	// that decides: here 1, the greater under max odd.
	TEST_CASE("[ALG-D-76] a state or an edge with two colours takes the colour that decides") {
		const std::string head = "HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: parity max odd 2\nAcceptance: 2 Inf(1) | Fin(0)\n--BODY--\n";
		auto state_r = alg_d::parse_synth_game_hoa(
			head + "State: 0 {0 1}\n[t] 0\n--END--\n");
		REQUIRE(state_r.has_value());
		CHECK_FALSE(state_r.value().multi_colored);
		CHECK(state_r.value().acc_known);
		CHECK(state_r.value().state_color[0] == 1);
		CHECK(state_r.value().state_priority[0] % 2 == 1);
		auto edge_r = alg_d::parse_synth_game_hoa(
			head + "State: 0\n[t] 0 {0 1}\n--END--\n");
		REQUIRE(edge_r.has_value());
		CHECK_FALSE(edge_r.value().multi_colored);
		REQUIRE(edge_r.value().trans[0].size() == 1u);
		CHECK(std::get<2>(edge_r.value().trans[0][0]) == 1);
		CHECK(edge_r.value().edge_priority[0][0] % 2 == 1);
		auto one_r = alg_d::parse_synth_game_hoa(
			head + "State: 0 {1}\n[t] 0 {0}\n--END--\n");
		REQUIRE(one_r.has_value());
		CHECK_FALSE(one_r.value().multi_colored);
	}

	TEST_CASE("[ALG-D-77] a negative state number or target is a parse error") {
		const std::string head = "HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\n";
		CHECK(alg_d::parse_synth_game_hoa(
			head + "State: -1\n[t] 0\n--END--\n").has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			head + "State: 0\n[t] -1\n--END--\n").has_error());
	}

	TEST_CASE("[ALG-D-78] CRLF line ends are read; an edge before any state and an unclosed label are refused") {
		const std::string head = "HOA: v1\r\nStates: 1\r\nStart: 0\r\nAP: 1 \"p0\"\r\n"
			"acc-name: all\r\nAcceptance: 0 t\r\n--BODY--\r\n";
		auto g_r = alg_d::parse_synth_game_hoa(head + "State: 0\r\n[0] 0\r\n--END--\r\n");
		REQUIRE(g_r.has_value());
		const auto& g = g_r.value();
		CHECK(g.num_states == 1);
		CHECK(g.acc_known);
		REQUIRE(g.trans.size() == 1u);
		REQUIRE(g.trans[0].size() == 1u);
		CHECK(std::get<0>(g.trans[0][0]) == "0");
		CHECK(alg_d::parse_synth_game_hoa(
			head + "[t] 0\r\nState: 0\r\n--END--\r\n").has_error());
		CHECK(alg_d::parse_synth_game_hoa(
			head + "State: 0\r\n[t 0\r\n--END--\r\n").has_error());
	}

	TEST_CASE("[ALG-D-83] the game reads a header the way the strategy does") {
		auto game = [](const std::string& header, const std::string& body
			= "State: 0\n[t] 0\n")
		{
			// `Start:` is required, so the header gets one unless it has its own
			const std::string start = header.find("Start:")
				== std::string::npos ? "Start: 0\n" : "";
			return alg_d::parse_synth_game_hoa("HOA: v1\nStates: 1\n"
				+ start + header + "--BODY--\n" + body + "--END--\n");
		};
		// a quoted AP name may hold a blank; a short name list is refused
		auto quoted = game("AP: 2 \"a b\" c\n");
		REQUIRE(quoted.has_value());
		REQUIRE(quoted.value().aps.size() == 2u);
		CHECK(quoted.value().aps[0] == "a b");
		CHECK(quoted.value().aps[1] == "c");
		CHECK(game("AP: 2 \"p0\"\n").has_error());
		// a start outside the states, a state or a target with a trailing
		// suffix, a malformed acceptance or player list
		CHECK(game("Start: 1\n").has_error());
		// no `Start:` names no initial state, it is not state 0
		CHECK(alg_d::parse_synth_game_hoa("HOA: v1\nStates: 1\n--BODY--\n"
			"State: 0\n[t] 0\n--END--\n").has_error());
		CHECK(game("", "State: 0x\n[t] 0\n").has_error());
		CHECK(game("", "State: 0\n[t] 0x\n").has_error());
		CHECK(game("Acceptance: x\n").has_error());
		CHECK(game("spot-state-player: 0 x\n").has_error());
		CHECK(game("acc-name:\n").has_error());
		// trans-acc is a property, not a word anywhere in the header
		CHECK_FALSE(game("name: \"trans-acc\"\n").value().trans_acc);
		CHECK(game("properties: trans-labels trans-acc\n").value().trans_acc);
		// an unknown header line is skipped, an unknown body line refused,
		// as the strategy reader does (test_parse_hoa.cpp, HOA-11)
		CHECK(game("note: x\n").has_value());
		CHECK(game("", "State: 0\nnote\n[t] 0\n").has_error());
	}

	TEST_CASE("[ALG-D-79] Buchi and co-Buchi edges of another colour take the other priority") {
		auto buchi_r = alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\nacc-name: Buchi\n"
			"Acceptance: 1 Inf(0)\n--BODY--\nState: 0\n[t] 0 {1}\n--END--\n");
		REQUIRE(buchi_r.has_value());
		REQUIRE(buchi_r.value().edge_priority.size() == 1u);
		REQUIRE(buchi_r.value().edge_priority[0].size() == 1u);
		CHECK(buchi_r.value().edge_priority[0][0] == 0);
		auto cobuchi_r = alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\nacc-name: co-Buchi\n"
			"Acceptance: 1 Fin(0)\n--BODY--\nState: 0\n[t] 0 {1}\n--END--\n");
		REQUIRE(cobuchi_r.has_value());
		REQUIRE(cobuchi_r.value().edge_priority.size() == 1u);
		REQUIRE(cobuchi_r.value().edge_priority[0].size() == 1u);
		CHECK(cobuchi_r.value().edge_priority[0][0] == 1);
	}

	TEST_CASE("[ALG-D-80] an acceptance with no condition and no acc-name stays unknown") {
		auto g_r = alg_d::parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\nAcceptance: 0\n"
			"--BODY--\nState: 0\n[t] 0\n--END--\n");
		REQUIRE(g_r.has_value());
		CHECK_FALSE(g_r.value().acc_known);
		REQUIRE(g_r.value().state_priority.size() == 1u);
		CHECK(g_r.value().state_priority[0] == 0);
	}

	TEST_CASE("[ALG-D-81] a HOA: inside a header line starts no second game") {
		auto g_r = alg_d::parse_synth_game_hoa(
			"HOA: v1\nname: \"HOA: v1\"\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\nState: 0\n[t] 0\n--END--\n");
		REQUIRE(g_r.has_value());
		CHECK(g_r.value().num_states == 1);
	}

	TEST_CASE("[ALG-D-82] an unclosed group, an unclosed mark or trailing text is no acceptance") {
		CHECK_FALSE(alg_d::acceptance_without_colors("(Inf(0)").has_value());
		CHECK_FALSE(alg_d::acceptance_without_colors("Inf(0").has_value());
		CHECK_FALSE(alg_d::acceptance_without_colors("Inf(0) Fin(1)").has_value());
		CHECK_FALSE(alg_d::acceptance_without_colors("").has_value());
		CHECK(alg_d::acceptance_without_colors("Fin(0) & Fin(1) & t") == true);
		CHECK(alg_d::acceptance_without_colors("Inf(0) | Inf(1) | f") == false);
	}
}

// ── CG-RT6: hoa_label::to_dnf, the DNF of a label ────────────────────────

TEST_SUITE("[Algorithm D: hoa_label::to_dnf]") {

	using hoa_label::to_dnf;

	static std::set<std::vector<std::pair<size_t,bool>>> as_set(
		const std::vector<hoa_label::cube>& d)
	{
		std::set<std::vector<std::pair<size_t,bool>>> out;
		for (const auto& c : d) {
			std::vector<std::pair<size_t,bool>> v;
			for (const auto& l : c) v.emplace_back(l.ap, l.pos);
			out.insert(v);
		}
		return out;
	}

	TEST_CASE("[DNF-01] constants and the empty label") {
		auto t = to_dnf("t");  REQUIRE(t);  CHECK(t->size() == 1); CHECK((*t)[0].empty());
		auto e = to_dnf("");   REQUIRE(e);  CHECK(e->size() == 1); CHECK((*e)[0].empty());
		auto f = to_dnf("f");  REQUIRE(f);  CHECK(f->empty());
	}

	TEST_CASE("[DNF-02] a disjunction is one cube per disjunct") {
		auto d = to_dnf("0|1");
		REQUIRE(d);
		CHECK(as_set(*d) == as_set({{{0,true}}, {{1,true}}}));
	}

	TEST_CASE("[DNF-03] conjunction distributes over a parenthesised disjunction") {
		auto d = to_dnf("(0|1)&2");
		REQUIRE(d);
		CHECK(as_set(*d) == as_set({{{0,true},{2,true}}, {{1,true},{2,true}}}));
	}

	TEST_CASE("[DNF-04] negation of a disjunction is the conjunction of negations") {
		auto d = to_dnf("!(0|1)");
		REQUIRE(d);
		CHECK(as_set(*d) == as_set({{{0,false},{1,false}}}));
		auto c = to_dnf("!(0&1)");
		REQUIRE(c);
		CHECK(as_set(*c) == as_set({{{0,false}}, {{1,false}}}));
	}

	TEST_CASE("[DNF-05] a contradictory cube is dropped, duplicates merged") {
		auto d = to_dnf("0&!0");
		REQUIRE(d);
		CHECK(d->empty());
		auto e = to_dnf("0&!0|1&1");
		REQUIRE(e);
		CHECK(as_set(*e) == as_set({{{1,true}}}));
	}

	// No count of cubes ends the expansion: a label over many propositions
	// has thousands, and a refused one left its game undecided and its
	// strategy without a program. (0|1)&(2|3)&...&(18|19) has 2^10 cubes, as
	// many as the sum of products ltlsynt prints for the odd parity of 11
	// propositions.
	TEST_CASE("[DNF-06] a label expands into every cube, however many") {
		std::string product, parity;
		for (size_t i = 0; i < 10; ++i)
			product += (i ? "&(" : "(") + std::to_string(2 * i) + "|"
				+ std::to_string(2 * i + 1) + ")";
		for (size_t bits = 0; bits < (size_t{ 1 } << 11); ++bits) {
			std::string cube;
			bool odd = false;
			for (size_t ap = 0; ap < 11; ++ap) {
				const bool on = (bits >> ap) & 1;
				odd = odd != on;
				cube += (ap ? "&" : "") + std::string(on ? "" : "!")
					+ std::to_string(ap);
			}
			if (odd) parity += (parity.empty() ? "" : " | ") + cube;
		}
		auto p = to_dnf(product);
		REQUIRE(p);
		CHECK(p->size() == 1024);
		auto d = to_dnf(parity);
		REQUIRE(d);
		CHECK(d->size() == 1024);
		CHECK(std::ranges::all_of(*d, [](const hoa_label::cube& c) {
			return c.size() == 11; }));
	}

	TEST_CASE("[DNF-07] malformed labels are refused, not partially read") {
		CHECK_FALSE(to_dnf("(0|1").has_value());
		CHECK_FALSE(to_dnf("0&").has_value());
		CHECK_FALSE(to_dnf("0 1").has_value());
		CHECK_FALSE(to_dnf("&0").has_value());
		CHECK_FALSE(to_dnf("x").has_value());
	}

	TEST_CASE("[DNF-08] whitespace and nested groups") {
		auto d = to_dnf(" ( 0 & ( 1 | !2 ) ) | 3 ");
		REQUIRE(d);
		CHECK(as_set(*d) == as_set({{{0,true},{1,true}}, {{0,true},{2,false}}, {{3,true}}}));
	}

} // TEST_SUITE("[Algorithm D: hoa_label::to_dnf]")

// ── Phase 2: product game correctness ────────────────────────────────────

TEST_SUITE("[Algorithm D: product game correctness]") {

	TEST_CASE("[ALG-D-20] Zielonka on trivial 2-state game: sys always wins") {
		// Simple game: state 0 (player 0=env), state 1 (player 1=sys)
		// Env unconditional → sys. Sys self-loops. All priority 1 (odd → sys wins).
		alg_d::product_game pg;
		pg.n_states  = 2;
		pg.init      = 0;
		pg.player    = {0, 1};
		pg.priority  = {1, 1};
		pg.succs     = {{1}, {1}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(0));  // sys wins from initial state
		CHECK(W1.count(1));
	}

	TEST_CASE("[ALG-D-21] Zielonka: env wins if stuck sys") {
		// State 0 (sys/player 1), priority 0 (even = env wins), no successors
		alg_d::product_game pg;
		pg.n_states  = 1;
		pg.init      = 0;
		pg.player    = {1};
		pg.priority  = {0};
		pg.succs     = {{}};  // sys stuck
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());  // sys loses (stuck)
	}

	TEST_CASE("[ALG-D-42] co-Buchi Fin(0): a run revisiting a rejecting state "
	          "infinitely often is env-win") {
		// Two-state cycle 0 → 1 → 0, colour 0 (= Fin(0) rejecting) on state 0
		// only.  The single run of this game visits the rejecting state
		// infinitely often, so under Fin(0) it must be scored env-win.
		// Both states are env-owned, so the verdict is decided purely by the
		// priorities the parser assigns — no ownership or attractor choice is
		// involved.
		std::string hoa = R"(HOA: v1
States: 2
Start: 0
AP: 1 "p0"
acc-name: co-Buchi 1 Fin(0)
Acceptance: 1 Fin(0)
--BODY--
State: 0 {0}
[t] 1
State: 1
[t] 0
--END--
)";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		alg_d::synth_game g = g_r.value();
		REQUIRE(g.state_priority.size() == 2u);
		// The rejecting colour must dominate the uncoloured priority and be
		// even (even = env wins under the max-odd convention).
		CHECK(g.state_priority[0] > g.state_priority[1]);
		CHECK(g.state_priority[0] % 2 == 0);
		CHECK(g.state_priority[1] % 2 == 1);

		alg_d::product_game pg;
		pg.n_states = 2;
		pg.init     = 0;
		pg.player   = {0, 0};
		pg.priority = {g.state_priority[0], g.state_priority[1]};
		pg.succs    = {{1}, {0}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());  // sys wins nowhere
	}

	TEST_CASE("[ALG-D-40] Zielonka recursive branch: the opponent attractor "
	          "goes to the opponent's winning set") {
		// Hand-built game reaching the recursive branch of zielonka_impl::solve
		// (the branch taken when the sub-game's loser set is non-empty).
		// Two env-owned states, priorities {1, 0}, edges 0 → 1 and 1 → 1.
		// Every play ends in the self-loop on state 1, whose priority 0 is
		// even, so env wins from both states and sys wins nowhere.
		//
		// Hand trace (max-parity, even = env):
		//   V = {0,1}, c_max = 1 (state 0), beneficiary = 1 (sys).
		//   X = attr_1({0}) = {0}   (state 0 has no predecessors).
		//   solve({1}) → c_max = 0, beneficiary = 0, attractor swallows {1},
		//                sub-game loser set empty → returns W0' = {1}, W1' = {}.
		//   Back at the top: Wl = W0' = {1} is NON-empty, so the early return
		//   at the top of the branch is skipped and the recursion runs:
		//   Y = attr_0({1}) = {0,1}, V3 = {} → W0'' = W1'' = {}.
		//   Correct Zielonka: Y ∪ Wl belongs to the OPPONENT (player 0 here),
		//   so W0 = {0,1}, W1 = {}.
		alg_d::product_game pg;
		pg.n_states = 2;
		pg.init     = 0;
		pg.player   = {0, 0};
		pg.priority = {1, 0};
		pg.succs    = {{1}, {1}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());  // env wins everywhere
	}

	TEST_CASE("[ALG-D-43] Zielonka: flipping ownership of the choice state "
	          "flips the winner") {
		// Three states: 0 is a choice state with successors 1 and 2;
		// state 1 self-loops at priority 1 (odd → sys), state 2 self-loops at
		// priority 0 (even → env).  Whoever owns state 0 steers to its own
		// sink, so ownership alone decides the verdict at state 0 — while
		// states 1 and 2 keep their verdicts in both variants.
		//
		// Both variants take the recursive branch: c_max = 1 selects A = {1},
		// the beneficiary-1 attractor never covers the even sink 2, so the
		// sub-game hands back a non-empty player-0 set.  Under the swapped
		// merge the opponent attractor Y (which contains sink 2) is credited
		// to sys in both variants, so sys is reported to win everywhere and
		// the flip disappears.
		alg_d::product_game env_owns;
		env_owns.n_states = 3;
		env_owns.init     = 0;
		env_owns.player   = {0, 1, 0};
		env_owns.priority = {0, 1, 0};
		env_owns.succs    = {{1, 2}, {1}, {2}};
		auto W1_env = alg_d::zielonka_win_player1(env_owns);
		CHECK(!W1_env.count(0));  // env steers to the even sink
		CHECK(W1_env.count(1));
		CHECK(!W1_env.count(2));

		alg_d::product_game sys_owns = env_owns;
		sys_owns.player = {1, 1, 0};  // only the choice state changes hands
		auto W1_sys = alg_d::zielonka_win_player1(sys_owns);
		CHECK(W1_sys.count(0));   // sys steers to the odd sink
		CHECK(W1_sys.count(1));
		CHECK(!W1_sys.count(2));
	}

	// ── LG-32: dead ends lose for their owner ────────────────────────────
	//
	// Parity-game semantics: a player who cannot move loses the finite play.
	// `zielonka_impl::solve` had no dead-end handling at all — a successor-less
	// state was simply scored by its own priority's parity, so a stuck sys
	// state with an odd priority was counted a sys WIN.  ALG-D-21 uses an even
	// priority, where parity and the correct answer coincide, so it never
	// discriminated.  `build_product_game` can produce successor-less sys
	// states whenever T3 feasibility prunes every D-pattern of a product
	// state, which became reachable once LG-1 gave states real ownership.

	TEST_CASE("[ALG-D-44] a stuck sys state loses even at an odd priority") {
		// Single sys-owned state, priority 1 (odd = sys under max-parity),
		// no successors.  Sys cannot move → sys loses.
		alg_d::product_game pg;
		pg.n_states = 1;
		pg.init     = 0;
		pg.player   = {1};
		pg.priority = {1};
		pg.succs    = {{}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());
	}

	TEST_CASE("[ALG-D-45] a stuck env state loses even at an even priority") {
		// Mirror image: env-owned, priority 0 (even = env), no successors.
		// Env cannot move → sys wins the state.
		alg_d::product_game pg;
		pg.n_states = 1;
		pg.init     = 0;
		pg.player   = {0};
		pg.priority = {0};
		pg.succs    = {{}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(0));
	}

	TEST_CASE("[ALG-D-46] a dead end propagates through the attractor") {
		// 0 (sys) → 1 (sys, stuck).  Sys is forced into the dead end from
		// state 0, so sys loses both — despite both priorities being odd.
		alg_d::product_game pg;
		pg.n_states = 2;
		pg.init     = 0;
		pg.player   = {1, 1};
		pg.priority = {1, 1};
		pg.succs    = {{1}, {}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());
	}

	TEST_CASE("[ALG-D-47] a dead end does not poison a live alternative") {
		// 0 (sys) chooses between the stuck state 1 and the good odd sink 2.
		// Sys avoids the dead end and wins from 0 and 2; state 1 stays lost.
		alg_d::product_game pg;
		pg.n_states = 3;
		pg.init     = 0;
		pg.player   = {1, 1, 1};
		pg.priority = {1, 1, 1};
		pg.succs    = {{1, 2}, {}, {2}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(0));
		CHECK(!W1.count(1));
		CHECK(W1.count(2));
	}

	// AL-R1 / AL-RT4: the discriminating case [ALG-D-47] misses.  State 0
	// (sys) chooses between the stuck state 1 and state 2, an env-owned
	// EVEN self-loop (env wins there).  Both of sys's real options lose, so
	// W1 must be empty.  Before the fix, `solve` scored the dead end 1 as a
	// sys win by parity, handed {0,1} to sys, and the one-shot override
	// only erased 1 — leaving 0 in W1 (false REALIZABLE).
	TEST_CASE("[ALG-D-49] AL-R1: a dead end next to an env-won successor does not keep the predecessor") {
		alg_d::product_game pg;
		pg.n_states = 3;
		pg.init     = 0;
		pg.player   = {1, 1, 0};
		pg.priority = {1, 1, 0};
		pg.succs    = {{1, 2}, {}, {2}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());
	}

	// Batch O7 (textbook dead-end semantics): the env dead end 1 is
	// awarded to sys together with sys's attractor of it — which does NOT
	// include state 0, because env there has the live alternative 2 (the
	// ∀-rule only pulls in an opponent state ALL of whose successors are
	// in the set).  Hand-computing the textbook rule shows it stands: env
	// avoids its dead end by choice, not by a refused attractor.
	TEST_CASE("[ALG-D-50] textbook: an env dead end is sys-won; an env state with an alternative is not") {
		alg_d::product_game pg;
		pg.n_states = 3;
		pg.init     = 0;
		pg.player   = {0, 0, 0};
		pg.priority = {0, 0, 0};
		pg.succs    = {{1, 2}, {}, {2}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(1));      // env cannot move: lost for env
		CHECK(!W1.count(2));     // even self-loop: env wins
		CHECK(!W1.count(0));     // env takes the live alternative 2
	}

	// The dead-end treatment must not swallow the live alternative:
	// [ALG-D-47] with an extra sys edge from the dead end's sibling stays
	// REALIZABLE.
	TEST_CASE("[ALG-D-51] dead-end handling keeps live alternatives") {
		alg_d::product_game pg;
		pg.n_states = 4;
		pg.init     = 0;
		pg.player   = {1, 1, 0, 1};
		pg.priority = {1, 1, 0, 1};
		pg.succs    = {{1, 2, 3}, {}, {2}, {3}};
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(0));
		CHECK(!W1.count(1));
		CHECK(!W1.count(2));
		CHECK(W1.count(3));
	}

	// Games of one to seven states, with dead ends, either player at each
	// state and priorities 0 to 3: the winning region of player 1 is the
	// one the positional strategies give.
	TEST_CASE("[ALG-D-84] Zielonka agrees with the positional strategies of small games") {
		std::mt19937 rng(20261204);
		auto below = [&](size_t k) {
			return std::uniform_int_distribution<size_t>(0, k - 1)(rng);
		};
		// games where each player wins some state
		size_t split = 0;
		for (int g = 0; g < 2000; ++g) {
			alg_d::product_game pg;
			const size_t n = 1 + below(7);
			pg.n_states = n;
			pg.player.resize(n);
			pg.priority.resize(n);
			pg.succs.resize(n);
			std::ostringstream text;
			for (size_t u = 0; u < n; ++u) {
				pg.player[u] = static_cast<int>(below(2));
				pg.priority[u] = static_cast<int>(below(4));
				// a dead end about once in ten, else one or two successors
				const size_t r = below(10);
				const size_t k = r == 0 ? 0 : r < 5 ? 1 : std::min<size_t>(2, n);
				while (pg.succs[u].size() < k) {
					const size_t v = below(n);
					if (std::find(pg.succs[u].begin(), pg.succs[u].end(), v)
						== pg.succs[u].end()) pg.succs[u].push_back(v);
				}
				text << u << ":" << pg.player[u] << "/" << pg.priority[u]
					<< "->";
				for (size_t v : pg.succs[u]) text << v << ",";
				text << " ";
			}
			const std::string game = text.str();
			CAPTURE(game);
			const auto W1 = win_player1_by_strategies(pg);
			CHECK(alg_d::zielonka_win_player1(pg) == W1);
			if (!W1.empty() && W1.size() < n) ++split;
		}
		// about a quarter here; the draws of another standard library differ
		CHECK(split >= 200);
	}

	// A chain of environment states u -> u + 1 that ends in a dead end: the
	// environment is forced to the end, so the system wins every state. The
	// attractor of the dead end takes one state at a time, and the solver
	// still reads each state and each edge a bounded number of times.
	TEST_CASE("[ALG-D-85] the solver's work on a chain into a dead end is linear") {
		const size_t n = 8000;
		alg_d::product_game pg;
		pg.n_states = n;
		pg.player.assign(n, 0);
		pg.priority.assign(n, 0);
		pg.succs.resize(n);
		for (size_t u = 0; u + 1 < n; ++u) pg.succs[u] = { u + 1 };
		alg_d::zielonka_impl::solver s(pg);
		CHECK(s.win_player1().size() == n);
		// n states and n - 1 edges
		CHECK(s.work <= 8 * n);
	}

	// A chain of environment states u -> u + 1 that ends in a self-loop, and
	// one priority for each state, dropping along the chain: each level of
	// the recursion takes the top priority's state off and goes one deeper,
	// so the recursion is as deep as the game is long. It runs on an
	// explicit stack, so the depth is no limit on the thread's stack. The
	// play is forced to the self-loop, which decides the game: an odd
	// priority there makes the system win every state, an even one makes it
	// win none.
	TEST_CASE("[ALG-D-86] the solver's recursion depth is no limit: a game with a priority per state") {
		// the cost of a level is its subgame, so the depth is paid for twice
		auto chain = [](size_t n, int last) {
			alg_d::product_game pg;
			pg.n_states = n;
			pg.player.assign(n, 0);
			pg.priority.resize(n);
			pg.succs.resize(n);
			for (size_t u = 0; u < n; ++u) {
				pg.succs[u] = { u + 1 < n ? u + 1 : u };
				pg.priority[u] = last + static_cast<int>(n - 1 - u);
			}
			return pg;
		};
		SUBCASE("a small control keeps its answer") {
			CHECK(alg_d::zielonka_win_player1(chain(7, 1)).size() == 7);
			CHECK(alg_d::zielonka_win_player1(chain(7, 2)).empty());
			CHECK(alg_d::zielonka_win_player1(chain(1, 1)).size() == 1);
			CHECK(alg_d::zielonka_win_player1(chain(1, 2)).empty());
		}
		SUBCASE("a deep game is solved") {
			const size_t n = 20000;
			CHECK(alg_d::zielonka_win_player1(chain(n, 1)).size() == n);
			CHECK(alg_d::zielonka_win_player1(chain(n, 2)).empty());
		}
	}

	// ── LS-10: call_ltlsynt_game's input mechanism ───────────────────────
	//
	// `call_ltlsynt` retired inline `--formula="…"` for tempfile +
	// posix_spawn precisely because a grown formula (a skeleton over many
	// constants) blows past the Linux MAX_ARG_STRLEN cap of 131072 on a
	// single argument.  `call_ltlsynt_game` — the entry point for Algorithm D
	// and for semantic_pwr_optimal — kept the old popen path, so the same
	// formula comes back as an empty game, which every caller reads as
	// "unrealizable".
	TEST_CASE("[ALG-D-48] a formula past MAX_ARG_STRLEN still produces a game") {
		// Skip when ltlsynt is not on PATH: nothing to compare against.
		auto small = alg_d::call_ltlsynt_game("d_0", {}, {"d_0"});
		if (!small.has_value() || small->num_states == 0) return;

		// 140000 characters — just past the 131072-byte single-argument cap.
		// The conjunction is trivially reducible, so ltlsynt itself is cheap;
		// only the argument length is under test.
		std::string big = "d_0";
		big.reserve(150000);
		while (big.size() < 140000) big += " & d_0";
		auto g = alg_d::call_ltlsynt_game(big, {}, {"d_0"});
		REQUIRE(g.has_value());
		CHECK(g->num_states > 0);
	}

	TEST_CASE("[ALG-D-22] G(o1[t]:qlt > {0}:qlt) REALIZABLE via Alg D") {
		// Output always > 0: always achievable (system sets y > 0 each step)
		CHECK(alg_d_realizable("G (o1[t]:qlt > {0}:qlt)."));
	}

	TEST_CASE("[ALG-D-23] F(o1[t]:qlt > {0}:qlt) REALIZABLE via Alg D" * doctest::skip(!ltlsynt_available())) {
		// Eventually output > 0: trivially realizable
		CHECK(alg_d_realizable("F (o1[t]:qlt > {0}:qlt)."));
	}

	TEST_CASE("[ALG-D-24] G(o1[t]:qlt < {0}:qlt) REALIZABLE via Alg D") {
		// Output always < 0: realizable (set y = -1 always)
		CHECK(alg_d_realizable("G (o1[t]:qlt < {0}:qlt)."));
	}

	TEST_CASE("[ALG-D-25] GF(o1[t]:qlt > {0}:qlt) REALIZABLE via Alg D" * doctest::skip(!ltlsynt_available())) {
		// Always eventually output > 0: realizable (system sets y > 0 always)
		CHECK(alg_d_realizable("G F (o1[t]:qlt > {0}:qlt)."));
	}

	TEST_CASE("[ALG-D-26] G(o1[t]:qlt > {1/2}:qlt) && G(o1[t]:qlt < {0}:qlt) UNREALIZABLE") {
		// Requires y > 1/2 and y < 0 simultaneously: UNREALIZABLE
		CHECK_FALSE(alg_d_realizable(
			"G (o1[t]:qlt > {1/2}:qlt) && G (o1[t]:qlt < {0}:qlt)."));
	}

	TEST_CASE("[ALG-D-27] G(o1[t]:qlt > o1[t-1]:qlt) REALIZABLE") {
		// Output always strictly increasing: realizable in DLO (always pick larger)
		CHECK(alg_d_realizable("G (o1[t]:qlt > o1[t-1]:qlt)."));
	}

	TEST_CASE("[ALG-D-28] G(o1[t]:qlt > {0}:qlt) until (o1[t]:qlt < {0}:qlt) REALIZABLE" * doctest::skip(!ltlsynt_available())) {
		// G(y>0) U (y<0): the U releases when y<0; achievable since DLO has both
		// positive and negative elements
		CHECK(alg_d_realizable(
			"(o1[t]:qlt > {0}:qlt) until (o1[t]:qlt < {0}:qlt)."));
	}

	TEST_CASE("[ALG-D-29] ALG-D-gate falls through for non-qlt formula") {
		// Non-qlt formula: sbf type — Algorithm D says not applicable, falls through
		// to default path.  Use a simple formula that the default path handles.
		ltl_algorithm_param = "D";
		tref fm = spec_main("G (o1[t]:sbf = 0).");
		REQUIRE(fm != nullptr);
		auto sat_r = is_tau_formula_sat<node_t>(fm);
		REQUIRE(sat_r.has_value());
		bool result = sat_r.value();
		ltl_algorithm_param = "auto";
		// G(o1:sbf = 0) is satisfiable: always output 0
		CHECK(result);
	}

	TEST_CASE("[ALG-D-30] ALG-D-gate falls through when input variables are present") {
		// Algorithm D's current product game is output-only.  Input formulas must
		// fall through to the default path instead of using the T1-only product.
		CHECK(alg_d_realizable("G (o1[t]:qlt > i1[t]:qlt)."));
	}

	TEST_CASE("[ALG-D-31] ALG-D-gate falls through for input lookback variables") {
		// Input lookback falls through to the default path too.
		CHECK(alg_d_realizable("G (o1[t]:qlt > i1[t-1]:qlt)."));
	}
}


// ── AL-RT1: build_product_game direct tests (re-ported from the pre-rebase
// suite [ALG-D-55]/[ALG-D-56a]/[ALG-D-56b]) ───────────────────────────────

TEST_SUITE("[Algorithm D: product game construction]") {

	TEST_CASE("[ALG-D-55] edge-color layer creates intermediate stub states") {
		alg_d::synth_game g;
		g.num_states = 2;
		g.init = 0;
		g.player = {1, 0};       // state 0 = sys, state 1 = env
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1, -1};
		g.state_priority = {1, 1};
		g.trans.resize(2);
		g.trans[0].emplace_back("t", 1, 0);  // marked edge (color 0)
		g.trans[1].emplace_back("t", 0, -1); // unmarked edge
		g.edge_priority = {{1}, {-1}};

		size_t T1_size = 1;
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 0; T3[0].pos_y = 0;
		std::vector<int> type_A = {1}; // pattern 1 (d_0 = true) feasible

		auto pg_r = alg_d::build_product_game(g, T1_size, T3, type_A, /*K=*/1, /*init_rho=*/0);
		REQUIRE(pg_r.has_value());
		auto pg = pg_r.value();
		size_t base_n = g.num_states * T1_size;
		CHECK(pg.n_states > base_n);
		// The sys base state (0,rho=0) = index 0 must reach a stub with the
		// edge's priority (1), and that stub must have exactly one successor.
		REQUIRE(!pg.succs[0].empty());
		size_t stub = pg.succs[0][0];
		REQUIRE(stub >= base_n);
		CHECK(pg.priority[stub] == 1);
		CHECK(pg.succs[stub].size() == 1);
	}

	TEST_CASE("[ALG-D-56a] pattern-feasible D-pattern: sys wins") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.init = 0;
		g.player = {1};
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1};
		g.state_priority = {1};   // "all" acceptance: priority 1 everywhere
		g.trans.resize(1);
		g.trans[0].emplace_back("0", 0, -1); // self-loop, requires d_0 = true
		g.edge_priority = {{-1}};

		size_t T1_size = 1;
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 0; T3[0].pos_y = 0;
		std::vector<int> type_A = {1}; // D-pattern 1 feasible at (rho=0,rho'=0)

		auto pg_r = alg_d::build_product_game(g, T1_size, T3, type_A, /*K=*/1, /*init_rho=*/0);
		REQUIRE(pg_r.has_value());
		auto pg = pg_r.value();
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(0));
	}

	TEST_CASE("[ALG-D-56b] pattern-infeasible D-pattern: dead end must NOT win for sys") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.init = 0;
		g.player = {1};
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1};
		g.state_priority = {1};
		g.trans.resize(1);
		g.trans[0].emplace_back("0", 0, -1); // requires d_0 = true (pattern 1)
		g.edge_priority = {{-1}};

		size_t T1_size = 1;
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 0; T3[0].pos_y = 0;
		std::vector<int> type_A = {0}; // only pattern 0 feasible — guard needs 1

		auto pg_r = alg_d::build_product_game(g, T1_size, T3, type_A, /*K=*/1, /*init_rho=*/0);
		REQUIRE(pg_r.has_value());
		auto pg = pg_r.value();
		// Base sys state must have no successors (dead end).
		CHECK(pg.succs[0].empty());
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.empty());
	}

	// AL-R1 through the product game: sys state 0 has two edges under the
	// same feasible D-pattern — one into sys state 1, whose only edge needs
	// an infeasible pattern (a dead end), and one into env
	// state 2 whose even self-loop env wins.  Both options lose.
	TEST_CASE("[ALG-D-56c] AL-R1: dead-end edge plus env-won edge is UNREALIZABLE") {
		alg_d::synth_game g;
		g.num_states = 3;
		g.init = 0;
		g.player = {1, 1, 0};
		g.aps = {"d_0", "d_1"};
		g.controllable = {true, true};
		g.state_color = {-1, -1, -1};
		g.state_priority = {1, 1, 0};
		g.trans.resize(3);
		g.trans[0].emplace_back("0", 1, -1);   // pattern 1 (d_0 only): feasible
		g.trans[0].emplace_back("0", 2, -1);   // same pattern, into the env sink
		g.trans[1].emplace_back("1", 1, -1);   // needs d_1: no feasible pattern
		g.trans[2].emplace_back("t", 2, -1);   // env even sink
		g.edge_priority = {{-1, -1}, {-1}, {-1}};

		size_t T1_size = 1;
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 0; T3[0].pos_y = 0;
		std::vector<int> type_A = {1};         // only pattern 1 feasible

		auto pg_r = alg_d::build_product_game(g, T1_size, T3, type_A, /*K=*/2, /*init_rho=*/0);
		REQUIRE(pg_r.has_value());
		auto pg = pg_r.value();
		REQUIRE(pg.n_states >= 3);
		CHECK(pg.succs[1].empty());            // sys dead end
		CHECK(pg.succs[0].size() == 2);
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(!W1.count(0));
		CHECK(!W1.count(1));
		CHECK(!W1.count(2));
	}

} // TEST_SUITE("[Algorithm D: product game construction]")


// With --algo=sd, Spot 2.16.3 answers UNREALIZABLE for some realizable
// formulas, and the game it builds for them is one the environment wins.
// Neither answer carries a strategy to check, so tau asks acd where
// ltl-synth-algo names sd, with a warning.
TEST_SUITE("[Algorithm D: sd decides no verdict and no game]") {

	static bool system_wins_sd(const alg_d::synth_game& g) {
		std::vector<omcat::qlt_type3> T3(1);
		auto pg = alg_d::build_product_game(g, 1, T3, {0}, 0, 0);
		REQUIRE(pg.has_value());
		return pg.value().n_states > 0 && alg_d::zielonka_win_player1(
			pg.value()).count(pg.value().init) != 0;
	}

	static std::string printed(const report& rep) {
		std::ostringstream os;
		rep.print(os);
		return os.str();
	}

	// c holds at every step, a from the second on, and b follows i, so
	// F a holds at every step and the system wins. --algo=sd answers
	// UNREALIZABLE; acd, ps, ds, lar and lar.old answer REALIZABLE.
	static const char* sd_wrong =
		"G(F a | !F b) & G c & G(c <-> X a) & G(c -> (b <-> i))";

	TEST_CASE("a verdict asked with sd is that of acd"
		* doctest::skip(!ltlsynt_available()))
	{
		synthesis_options sd;
		sd.algo = "sd";
		auto r = synthesize(sd_wrong, { "i" }, { "a", "b", "c" }, 60, sd);
		const std::string text = printed(r.report());
		INFO(text);
		REQUIRE(r.has_value());
		CHECK(r.value().realizable);
		CHECK(text.find("so the verdict is that of --algo=acd")
			!= std::string::npos);
	}

	TEST_CASE("a game asked with sd is that of acd"
		* doctest::skip(!ltlsynt_available()))
	{
		auto g = synthesize_game(sd_wrong, { "i" }, { "a", "b", "c" }, 60,
			"sd");
		const std::string text = printed(g.report());
		INFO(text);
		REQUIRE(g.has_value());
		CHECK(text.find("so the game is that of --algo=acd")
			!= std::string::npos);
		auto game = alg_d::parse_synth_game_hoa(g.value());
		REQUIRE(game.has_value());
		CHECK(game.value().acc_known);
		CHECK(!game.value().multi_colored);
		CHECK(system_wins_sd(game.value()));
	}

	// The game of an identical request is cached; the warning that the
	// game is that of another construction is reported with every answer,
	// not only the one that made the entry.
	TEST_CASE("a cached game asked with sd still warns that it is that of acd"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string warn = "so the game is that of --algo=acd";
		const std::vector<std::string> ins{ "i" };
		const std::vector<std::string> outs{ "a", "b", "c" };
		auto first = alg_d::call_ltlsynt_game(sd_wrong, ins, outs, "sd");
		auto again = alg_d::call_ltlsynt_game(sd_wrong, ins, outs, "sd");
		const std::string t1 = printed(first.report());
		const std::string t2 = printed(again.report());
		INFO(t1);
		INFO(t2);
		REQUIRE(first.has_value());
		REQUIRE(again.has_value());
		CHECK(t1.find(warn) != std::string::npos);
		CHECK(t2.find(warn) != std::string::npos);
		CHECK(system_wins_sd(again.value()));
	}

	// Control: acd is asked as acd, so no answer, cached or not, warns.
	TEST_CASE("a cached game asked with acd carries no warning"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::vector<std::string> ins{ "i" };
		const std::vector<std::string> outs{ "a", "b", "c" };
		auto first = alg_d::call_ltlsynt_game(sd_wrong, ins, outs, "acd");
		auto again = alg_d::call_ltlsynt_game(sd_wrong, ins, outs, "acd");
		REQUIRE(first.has_value());
		REQUIRE(again.has_value());
		CHECK(printed(first.report()).find("--algo=acd")
			== std::string::npos);
		CHECK(printed(again.report()).find("--algo=acd")
			== std::string::npos);
		CHECK(system_wins_sd(again.value()));
	}
}

// ── LG-12 / AL-N4: one initial-memory convention, (F) ρ₀ = type_of(0) ────────
//
// At t = 0 the memory ρ ("1-type of the previous output") has no referent.
// The convention is (F): ρ₀ = qlt_type_of(0, constants) — the 1-type of the
// interpreter's defaulted previous output (steps before the first enforced
// one emit 0), so verdict and execution agree.  The old code disagreed with
// itself: build_product_game pinned ρ₀ = position 0, both verdict loops took
// ∃ρ₀ (the system "won" by asserting a phantom previous output), and
// semantic_pwr's Win₀ took the union over all winning ρ₀.

TEST_SUITE("[Algorithm D: initial memory convention (LG-12/AL-N4)]") {

	TEST_CASE("[ALG-D-70] initial_memory is qlt_type_of(0, constants)") {
		using omcat::rational;
		// No constants: single interval (-inf, +inf) = position 0.
		CHECK(alg_d::initial_memory({}) == 0);
		// 0 is a named constant: the POINT type {0} = position 1.
		CHECK(alg_d::initial_memory({rational(0, 1)}) == 1);
		// 0 below every constant: the interval (-inf, c_0) = position 0.
		CHECK(alg_d::initial_memory({rational(1, 2)}) == 0);
		// 0 strictly between constants: interval (c_0, c_1) = position 2.
		CHECK(alg_d::initial_memory({rational(-1, 1), rational(1, 1)}) == 2);
		// 0 above every constant: interval (c_{k-1}, +inf) = position 2k.
		CHECK(alg_d::initial_memory({rational(-1, 1)}) == 2);
	}

	// A rule reading the past binds only once that past exists: G(o1[t-1]>0)
	// is vacuous at t = 0 and enforced from t = 1 on, so no initial memory
	// value can defeat it -- the spec is realizable (output 2 forever).
	TEST_CASE("[ALG-D-71] G(o1[t-1]>0) && F(o1>1) REALIZABLE: the rule is "
	          "inactive before its past exists"
		* doctest::skip(!ltlsynt_available())) {
		CHECK(alg_d_realizable(
			"(G (o1[t-1]:qlt > {0}:qlt)) && (F (o1[t]:qlt > {1}:qlt))."));
	}

	// The convention flip, one level below the env mediation: a hand-built
	// game whose SYS-owned initial state has a single self-loop needing
	// pattern d_0 ("m > 0"), feasible only from memory type 2 = (0, +inf)
	// sustaining itself.  The retired ∃ρ₀ loop answered REALIZABLE for
	// this game unconditionally (ρ₀ = 2 wins); under the fixed convention
	// the verdict depends on the ONE initial memory: lost from
	// type_of(0) = {0} (position 1, the dead end), won from position 2.
	TEST_CASE("[ALG-D-74] fixed rho0 decides: dead end from {0}, "
	          "win from (0,+inf)") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.init = 0;
		g.player = {1};                        // sys-owned init
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1};
		g.state_priority = {1};                // trivial acceptance: all odd
		g.trans.resize(1);
		g.trans[0].emplace_back("0", 0, -1);   // needs d_0
		g.edge_priority = {{-1}};

		// Constants conceptually {0}: positions 0 = (-inf,0), 1 = {0},
		// 2 = (0,+inf).  d_0 = "previous output > 0" is realisable only
		// from m-position 2, staying there (y stays > 0).
		const size_t T1_size = 3;
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 2; T3[0].pos_y = 2;
		std::vector<int> type_A = {1};

		// From ρ₀ = type_of(0) = 1 (the point {0}) the only strategy
		// edge is infeasible: the init state is a sys dead end — lost.
		auto pg1_r = alg_d::build_product_game(g, T1_size, T3, type_A,
			/*K=*/1, /*init_rho=*/1);
		REQUIRE(pg1_r.has_value());
		auto pg1 = pg1_r.value();
		CHECK(pg1.init == g.init * T1_size + 1);
		auto W1 = alg_d::zielonka_win_player1(pg1);
		CHECK_FALSE(W1.count(pg1.init));

		// From ρ₀ = 2 the self-loop is feasible and all-odd: won.  The
		// retired ∃ρ₀ loop reported this game realizable regardless of
		// the initial memory, which is the unsound (E) reading.
		auto pg2_r = alg_d::build_product_game(g, T1_size, T3, type_A,
			/*K=*/1, /*init_rho=*/2);
		REQUIRE(pg2_r.has_value());
		auto pg2 = pg2_r.value();
		CHECK(pg2.init == g.init * T1_size + 2);
		auto W2 = alg_d::zielonka_win_player1(pg2);
		CHECK(W2.count(pg2.init) == 1);
	}

	// Guard in the other direction: the same shape winnable from
	// ρ₀ = type_of(0) stays REALIZABLE (>= admits the defaulted 0 itself).
	TEST_CASE("[ALG-D-72] G(o1[t-1]>=0) && F(o1>1) stays REALIZABLE "
	          "from type_of(0)"
		* doctest::skip(!ltlsynt_available())) {
		CHECK(alg_d_realizable(
			"(G (o1[t-1]:qlt >= {0}:qlt)) && (F (o1[t]:qlt > {1}:qlt))."));
	}

	// The three former disagreement sites refer to the same state now:
	// product_game.init, the verdict membership test, and the init_rho
	// handed to semantic PWR.
	TEST_CASE("[ALG-D-73] pg.init, verdict and init_rho are one state") {
		// Skip when ltlsynt is not on PATH (same guard as ALG-D-48).
		auto small = alg_d::call_ltlsynt_game("d_0", {}, {"d_0"});
		if (!small.has_value() || small->num_states == 0) return;

		using omcat::rational;
		const std::vector<rational> constants = {rational(0, 1)};
		auto T3 = omcat::enumerate_qlt_T3(constants);
		const size_t T1_size = 3;
		// d_0 = "current output > 0": true exactly in the types whose
		// y-component is the interval (0, +inf) = position 2.
		std::vector<int> type_A(T3.size(), 0);
		for (size_t t = 0; t < T3.size(); ++t)
			if (T3[t].pos_y == 2) type_A[t] = 1;

		const int rho0 = alg_d::initial_memory(constants);
		auto r = alg_d::solve_algorithm_d_full(
			"G(d_0)", T1_size, T3, type_A, 1, rho0);
		REQUIRE(r.has_value());
		CHECK(r->realizable);
		CHECK(r->init_rho == rho0);
		CHECK(r->product_game.init
			== r->synth_game.init * T1_size + stream_pos(rho0));
		CHECK(r->winning_region.count(r->product_game.init) == 1);
	}

} // TEST_SUITE("[Algorithm D: initial memory convention (LG-12/AL-N4)]")


TEST_SUITE("[Algorithm D: guard evaluator and parser edge cases]") {

	TEST_CASE("a parenthesised guard groups a disjunction under a conjunction") {
		// AP 0 true, AP 2 false
		CHECK(eval_label("(0 | 1) & !2", 0b001, 3));
		// AP 2 true defeats the conjunction
		CHECK_FALSE(eval_label("(0 | 1) & !2", 0b101, 3));
		// neither disjunct holds
		CHECK_FALSE(eval_label("(0 | 1) & !2", 0b000, 3));
		CHECK(eval_label("!(0 & 1)", 0b001, 2));
	}

	TEST_CASE("a guard character outside the grammar is not a label") {
		CHECK_FALSE(hoa_label::read("x").has_value());
		CHECK_FALSE(hoa_label::read("!x").has_value());
	}

	TEST_CASE("a non-integer controllable-AP entry is a parse error") {
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
			"controllable-AP: 1x\nacc-name: all\n--BODY--\nState: 0\n[t] 0\n"
			"--END--\n";
		CHECK(alg_d::parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("a controllable-AP index outside the AP table is a parse error") {
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
			"controllable-AP: 5\nacc-name: all\n--BODY--\nState: 0\n[t] 0\n"
			"--END--\n";
		CHECK(alg_d::parse_synth_game_hoa(hoa).has_error());
		std::string neg = "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
			"controllable-AP: -1\nacc-name: all\n--BODY--\nState: 0\n[t] 0\n"
			"--END--\n";
		CHECK(alg_d::parse_synth_game_hoa(neg).has_error());
	}

	TEST_CASE("a body state number outside the state table is a parse error") {
		std::string hoa = "HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\n--BODY--\nState: 7\n[t] 0\n--END--\n";
		CHECK(alg_d::parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("a transition to a state outside the state table is a parse error") {
		std::string hoa = "HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\n--BODY--\nState: 0\n[t] 9\n--END--\n";
		CHECK(alg_d::parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("a text without a state count yields no game") {
		std::string hoa = "HOA: v1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\n--BODY--\n--END--\n";
		CHECK(alg_d::parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("an edge mark under acceptance all gets the odd priority 1") {
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\nState: 0\n[0] 0 {0}\n"
			"[!0] 0\n--END--\n";
		auto g_r = alg_d::parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		auto g = g_r.value();
		REQUIRE(g.edge_priority.size() == 1u);
		REQUIRE(g.edge_priority[0].size() == 2u);
		CHECK(g.edge_priority[0][0] == 1);
		CHECK(g.edge_priority[0][1] == -1);
	}
}

TEST_SUITE("[Algorithm D: system choices and product game edge cases]") {

	TEST_CASE("sys_choices ranges over the APs that are not D propositions") {
		alg_d::synth_game g;
		g.aps = {"d_0", "p", "q"};
		// "p" is controllable but no d_N name; "q" is an input
		g.controllable = {true, true, false};
		auto ch = alg_d::sys_choices(g, 1);
		// 2 D-patterns times 2^2 assignments of the other APs
		CHECK(ch.size() == 8u);
		std::set<std::pair<size_t, int>> s(ch.begin(), ch.end());
		CHECK(s.size() == 8u);
		CHECK(s.count({0, 0b000}));
		CHECK(s.count({0, 0b110}));
		CHECK(s.count({1, 0b001}));
		CHECK(s.count({1, 0b111}));
		// d_0 is set exactly when the D-pattern says so
		for (auto& [d, a] : ch) CHECK(((a & 1) != 0) == (d == 1));
	}

	TEST_CASE("a hand-built game with too many APs is refused") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.player = {1};
		for (int i = 0; i <= ltl_max_game_aps(); ++i)
			g.aps.push_back("p" + std::to_string(i));
		g.controllable.assign(g.aps.size(), false);
		g.state_color = {-1};
		g.state_priority = {1};
		g.trans.resize(1);
		g.trans[0].emplace_back("t", 0, -1);
		g.edge_priority = {{-1}};
		std::vector<omcat::qlt_type3> T3(1);
		CHECK(alg_d::build_product_game(g, 1, T3, {0}, 0, 0).has_error());
	}

	// A game whose condition is no parity condition has no product game.
	// An empty one reads as "no state is won", that is UNREALIZABLE, so
	// the construction is refused as an error instead.
	TEST_CASE("a game with no parity condition is refused, not empty") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.player = {1};
		g.aps = {"p0"};
		g.controllable.assign(g.aps.size(), false);
		g.state_color = {-1};
		g.state_priority = {1};
		g.trans.resize(1);
		g.trans[0].emplace_back("t", 0, -1);
		g.edge_priority = {{-1}};
		std::vector<omcat::qlt_type3> T3(1);
		// control: the same game with a parity condition builds
		auto control = alg_d::build_product_game(g, 1, T3, {0}, 0, 0);
		REQUIRE(control.has_value());
		CHECK(control.value().n_states > 0);
		g.multi_colored = true;
		CHECK(alg_d::build_product_game(g, 1, T3, {0}, 0, 0).has_error());
		// colours with no acceptance declared are no priorities either
		g.multi_colored = false;
		g.n_colors = 2;
		g.acc_known = false;
		CHECK(alg_d::build_product_game(g, 1, T3, {0}, 0, 0).has_error());
	}

	TEST_CASE("ltl-max-game-aps lowers the cap of the product game") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.player = {1};
		g.aps = {"p0", "p1", "p2"};
		g.controllable.assign(g.aps.size(), false);
		g.state_color = {-1};
		g.state_priority = {1};
		g.trans.resize(1);
		g.trans[0].emplace_back("t", 0, -1);
		g.edge_priority = {{-1}};
		std::vector<omcat::qlt_type3> T3(1);
		const size_t saved = ltl_max_game_aps_param;
		ltl_max_game_aps_param = 3;
		CHECK(alg_d::build_product_game(g, 1, T3, {0}, 0, 0).has_value());
		ltl_max_game_aps_param = 2;
		auto refused = alg_d::build_product_game(g, 1, T3, {0}, 0, 0);
		REQUIRE(refused.has_error());
		std::ostringstream os;
		os << refused.report();
		CHECK(os.str().find("ltl-max-game-aps") != std::string::npos);
		// 0 and a value above 30 read the most, 30
		ltl_max_game_aps_param = 0;
		CHECK(ltl_max_game_aps() == 30);
		ltl_max_game_aps_param = 40;
		CHECK(ltl_max_game_aps() == 30);
		ltl_max_game_aps_param = saved;
	}

	TEST_CASE("a 3-type outside the memory table makes no pattern feasible") {
		alg_d::synth_game g;
		g.num_states = 1;
		g.player = {1};
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1};
		g.state_priority = {1};
		g.trans.resize(1);
		g.trans[0].emplace_back("t", 0, -1);
		g.edge_priority = {{-1}};
		std::vector<omcat::qlt_type3> T3(2);
		T3[0].pos_m = 3; T3[0].pos_y = 0;  // memory position out of range
		T3[1].pos_m = 0; T3[1].pos_y = 0;
		std::vector<int> type_A = {0, 4};  // pattern out of range for K = 1
		auto pg_r = alg_d::build_product_game(g, 1, T3, type_A, 1, 0);
		REQUIRE(pg_r.has_value());
		CHECK(pg_r.value().succs[0].empty());
		CHECK(alg_d::zielonka_win_player1(pg_r.value()).empty());
	}

	TEST_CASE("an env edge with an acceptance mark goes through a stub") {
		alg_d::synth_game g;
		g.num_states = 2;
		g.init = 0;
		g.player = {0, 1};       // state 0 = env, state 1 = sys
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1, -1};
		g.state_priority = {0, 0};
		g.trans.resize(2);
		g.trans[0].emplace_back("t", 1, 0);  // marked env edge
		g.trans[1].emplace_back("t", 0, -1);
		g.edge_priority = {{1}, {-1}};
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 0; T3[0].pos_y = 0;
		auto pg_r = alg_d::build_product_game(g, 1, T3, {0}, 1, 0);
		REQUIRE(pg_r.has_value());
		auto pg = pg_r.value();
		REQUIRE(pg.n_states == 3u);
		REQUIRE(pg.succs[0].size() == 1u);
		const size_t stub = pg.succs[0][0];
		CHECK(stub == 2u);
		CHECK(pg.priority[stub] == 1);
		REQUIRE(pg.succs[stub].size() == 1u);
		CHECK(pg.succs[stub][0] == 1u);
		// the odd stub recurs on every cycle: sys wins everywhere
		auto W1 = alg_d::zielonka_win_player1(pg);
		CHECK(W1.count(0));
		CHECK(W1.count(1));
	}

	TEST_CASE("an env edge whose D-content is infeasible does not exist") {
		alg_d::synth_game g;
		g.num_states = 2;
		g.init = 0;
		g.player = {0, 1};
		g.aps = {"d_0"};
		g.controllable = {true};
		g.state_color = {-1, -1};
		g.state_priority = {0, 0};
		g.trans.resize(2);
		g.trans[0].emplace_back("0", 1, 0);   // marked, needs d_0
		g.trans[0].emplace_back("0", 1, -1);  // unmarked, needs d_0
		g.trans[1].emplace_back("t", 0, -1);
		g.edge_priority = {{1, -1}, {-1}};
		std::vector<omcat::qlt_type3> T3(1);
		T3[0].pos_m = 0; T3[0].pos_y = 0;
		// only the pattern with d_0 false is feasible
		auto pg_r = alg_d::build_product_game(g, 1, T3, {0}, 1, 0);
		REQUIRE(pg_r.has_value());
		auto pg = pg_r.value();
		CHECK(pg.n_states == 2u);
		CHECK(pg.succs[0].empty());
		// an env dead end loses for env
		CHECK(alg_d::zielonka_win_player1(pg).count(0));
	}
}

TEST_SUITE("[Algorithm D: the constructions of the parity game]") {

	// The system wins the game from its start, played with no D
	// proposition: every output is free, as in the plain synthesis game.
	static bool system_wins(const alg_d::synth_game& g) {
		std::vector<omcat::qlt_type3> T3(1);
		auto pg = alg_d::build_product_game(g, 1, T3, {0}, 0, 0);
		REQUIRE(pg.has_value());
		return pg.value().n_states > 0 && alg_d::zielonka_win_player1(
			pg.value()).count(pg.value().init) != 0;
	}

	TEST_CASE("sd is asked for a parity game only as ltl-synth-algo") {
		const std::string saved = ltl_synth_algo_param;
		ltl_synth_algo_param.clear();
		const auto order = ltlsynt_game_algorithms();
		ltl_synth_algo_param = "sd";
		const auto asked = ltlsynt_game_algorithms();
		ltl_synth_algo_param = saved;
		CHECK(order == std::vector<std::string>{ "acd", "ps", "ds" });
		CHECK(asked == std::vector<std::string>{ "sd", "acd", "ps", "ds" });
	}

	// A realizable formula of the suite: Spot 2.16.3 builds, with
	// --algo=sd, a game of it that the environment wins.
	TEST_CASE("each construction of the order gives a game the system wins"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::string f =
			"(G((((((!((!o__ltl_ctr0__ & !o__ltl_ctr1__))) & "
			"o__ltl_ctr_latch0__) | (!(!((!o__ltl_ctr0__ & "
			"!o__ltl_ctr1__))) & F((!((!o__ltl_ctr0__ & !o__ltl_ctr1__))) & "
			"o__ltl_ctr_latch0__))) & ((1 | p2) | (p0 & __past_s0))) | "
			"(!(((!((!o__ltl_ctr0__ & !o__ltl_ctr1__))) & "
			"o__ltl_ctr_latch0__) | (!(!((!o__ltl_ctr0__ & "
			"!o__ltl_ctr1__))) & F((!((!o__ltl_ctr0__ & !o__ltl_ctr1__))) & "
			"o__ltl_ctr_latch0__))) & ((0 | p2) | (p0 & __past_s1)))))) & "
			"!o__ltl_ctr0__ & !o__ltl_ctr1__ & G(X(o__ltl_ctr0__) <-> "
			"((!o__ltl_ctr0__ & o__ltl_ctr1__ & o__ltl_ctr0__) | "
			"(!(!o__ltl_ctr0__ & o__ltl_ctr1__) & (o__ltl_ctr0__ ^ (1))))) "
			"& G(X(o__ltl_ctr1__) <-> ((!o__ltl_ctr0__ & o__ltl_ctr1__ & "
			"o__ltl_ctr1__) | (!(!o__ltl_ctr0__ & o__ltl_ctr1__) & "
			"(o__ltl_ctr1__ ^ (1 & o__ltl_ctr0__))))) & G((o__ltl_ctr0__ & "
			"!o__ltl_ctr1__) -> (o__ltl_ctr_latch0__ <-> p3)) & "
			"G((!((!o__ltl_ctr0__ & !o__ltl_ctr1__))) -> "
			"(o__ltl_ctr_latch0__ <-> X(o__ltl_ctr_latch0__))) & !__past_s0 "
			"& G(X(__past_s0) <-> ((1 | p2) | (p0 & __past_s0))) & "
			"!__past_s1 & G(X(__past_s1) <-> ((0 | p2) | (p0 & __past_s1)))";
		const std::vector<std::string> ins{ "p3" };
		const std::vector<std::string> outs{ "p0", "p2", "o__ltl_ctr0__",
			"o__ltl_ctr1__", "o__ltl_ctr_latch0__", "__past_s0",
			"__past_s1" };
		const std::string saved = ltl_synth_algo_param;
		ltl_synth_algo_param.clear();
		for (const auto& algo : ltlsynt_game_algorithms()) {
			INFO("--algo=" << algo);
			auto g = alg_d::call_ltlsynt_game(f, ins, outs, algo);
			REQUIRE(g.has_value());
			CHECK(g.value().acc_known);
			CHECK(!g.value().multi_colored);
			CHECK(system_wins(g.value()));
		}
		// the game the order gives
		auto first = alg_d::call_ltlsynt_game(f, ins, outs);
		ltl_synth_algo_param = saved;
		REQUIRE(first.has_value());
		CHECK(system_wins(first.value()));
	}
}
