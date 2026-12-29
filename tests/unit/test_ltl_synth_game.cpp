// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for the reader of the synthesis games ltlsynt prints
// (ltl_synth_game.h): the HOA game parser, its acceptance helpers, the
// labels it reads, and call_ltlsynt_game's call, cache and constructions.

#include "test_init.h"
#include <algorithm>
#include <set>
#include <sstream>
#include <vector>
#include "test_tau_helpers.h"
#include "ltl_aba.h"
#include "ltl_synth_game.h"

using namespace idni::tau_lang;

// The value of the HOA label @p g when bit `i` of @p bits is AP `i`.
static bool eval_label(const std::string& g, int bits, int n_aps) {
	auto e = hoa_label::read(g);
	REQUIRE(e.has_value());
	return hoa_label::eval(*e, [&](size_t ap) {
		return ap < static_cast<size_t>(n_aps) && ((bits >> ap) & 1);
	});
}

// ── Phase 1: guard evaluator and HOA game parser (regression) ────────────

TEST_SUITE("[synthesis game: guard evaluator]") {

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
}

// ── Phase 1: HOA game parser ──────────────────────────────────────────────

TEST_SUITE("[synthesis game: HOA game parser]") {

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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		CHECK(parse_synth_game_hoa(
			"HOA: v1\nStates: abc\nStart: 0" + tail).has_error());
		CHECK(parse_synth_game_hoa(
			"HOA: v1\nStates: 0\nStart: 0" + tail).has_error());
		CHECK(parse_synth_game_hoa(
			"HOA: v1\nStates: 99999999999999999999\nStart: 0" + tail)
				.has_error());
		CHECK(parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: -1" + tail).has_error());
		CHECK(parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: x" + tail).has_error());
		// A count above the length of the text is garbled; no other count
		// decides whether a game is read.
		CHECK(parse_synth_game_hoa(
			"HOA: v1\nStates: 100000\nStart: 0" + tail).has_error());
		auto ok4_r = parse_synth_game_hoa(
			"HOA: v1\nStates: 4\nStart: 0" + tail);
		REQUIRE(ok4_r.has_value());
		CHECK(ok4_r.value().num_states == 4);
	}

	TEST_CASE("[ALG-D-32c] the parser reads more than 30 atomic "
	          "propositions; a negative count is refused") {
		const int n_aps = 33;
		std::string aps;
		for (int i = 0; i < n_aps; ++i)
			aps += " \"p" + std::to_string(i) + "\"";
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: "
			+ std::to_string(n_aps) + aps
			+ "\nspot-state-player: 1\nacc-name: all\nAcceptance: 0 t"
			"\n--BODY--\nState: 0\n[t] 0\n--END--\n";
		auto parsed = parse_synth_game_hoa(hoa);
		REQUIRE(parsed.has_value());
		CHECK(parsed.value().aps.size() == (size_t) n_aps);
		CHECK(parse_synth_game_hoa(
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
		auto one_r = parse_synth_game_hoa(one);
		REQUIRE(one_r.has_value());
		CHECK(one_r.value().num_states == 1);
		CHECK(parse_synth_game_hoa(one + one).has_error());
	}

	TEST_CASE("[ALG-D-32e] a guard with an absurd AP index is not a label") {
		CHECK_FALSE(hoa_label::read("99999999999").has_value());
		CHECK(hoa_label::read("0 & 1").has_value());
	}

	TEST_CASE("[ALG-D-32f] a game edge label that is not a label over the "
	          "AP table is a parse error") {
		auto game = [](const std::string& label) {
			return "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
				"controllable-AP: 1\nspot-state-player: 0\n"
				"acc-name: all\n--BODY--\nState: 0\n[" + label
				+ "] 0\n--END--\n";
		};
		CHECK(parse_synth_game_hoa(game("0 & !1")).has_value());
		CHECK(parse_synth_game_hoa(game("t")).has_value());
		for (const char* bad : { "x", "0 &", "(0", "0 1", "2", "!" }) {
			CAPTURE(bad);
			CHECK(parse_synth_game_hoa(game(bad)).has_error());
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g1_r = parse_synth_game_hoa(hoa_trans);
		REQUIRE(g1_r.has_value());
		synth_game g1 = g1_r.value();
		CHECK(g1.trans_acc);

		std::string hoa_no_trans = R"(HOA: v1
States: 1
Start: 0
AP: 1 "p0"
--BODY--
State: 0
--END--
)";
		auto g2_r = parse_synth_game_hoa(hoa_no_trans);
		REQUIRE(g2_r.has_value());
		synth_game g2 = g2_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		CHECK(parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("[ALG-D-41] Spot's dotted 'spot.state-player' header assigns "
	          "ownership") {
		// Spot (--print-game-hoa) writes the header name with a dot.  If the
		// parser only matches the dashed spelling every state stays
		// env-owned and the system never chooses.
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		synth_game g = g_r.value();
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
		CHECK(acceptance_without_colors("Inf(0)") == false);
		CHECK(acceptance_without_colors("Fin(0)") == true);
		CHECK(acceptance_without_colors(" t") == true);
		CHECK(acceptance_without_colors("f") == false);
		CHECK(acceptance_without_colors(
			"Fin(2) & (Inf(1) | Fin(0))") == true);
		CHECK(acceptance_without_colors(
			"Inf(0) | (Fin(1) & Inf(2))") == false);
		CHECK(acceptance_without_colors("!Inf(3)") == true);
		CHECK_FALSE(acceptance_without_colors("Inf(0) &").has_value());
		CHECK_FALSE(acceptance_without_colors("Rabin").has_value());
	}

	TEST_CASE("[ALG-D-62] a parity acceptance is known, a generalized "
		"Buchi one is not")
	{
		auto game = [](const std::string& acc) {
			auto r = parse_synth_game_hoa("HOA: v1\nStates: 1\n"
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
			auto r = parse_synth_game_hoa("HOA: v1\nStates: 2\n"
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
			auto r = parse_synth_game_hoa("HOA: v1\nStates: 1\n"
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
		auto g_r = parse_synth_game_hoa(fixture);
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
		auto g_r = parse_synth_game_hoa(fixture);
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
		auto state_r = parse_synth_game_hoa(
			head + "State: 0 {0 1}\n[t] 0\n--END--\n");
		REQUIRE(state_r.has_value());
		CHECK_FALSE(state_r.value().multi_colored);
		CHECK(state_r.value().acc_known);
		CHECK(state_r.value().state_color[0] == 1);
		CHECK(state_r.value().state_priority[0] % 2 == 1);
		auto edge_r = parse_synth_game_hoa(
			head + "State: 0\n[t] 0 {0 1}\n--END--\n");
		REQUIRE(edge_r.has_value());
		CHECK_FALSE(edge_r.value().multi_colored);
		REQUIRE(edge_r.value().trans[0].size() == 1u);
		CHECK(std::get<2>(edge_r.value().trans[0][0]) == 1);
		CHECK(edge_r.value().edge_priority[0][0] % 2 == 1);
		auto one_r = parse_synth_game_hoa(
			head + "State: 0 {1}\n[t] 0 {0}\n--END--\n");
		REQUIRE(one_r.has_value());
		CHECK_FALSE(one_r.value().multi_colored);
	}

	TEST_CASE("the last state mark and every edge use the first colour on a tie") {
		// Both colours always win. The superseded state mark is outside
		// the two colours and cannot invalidate their order.
		auto parsed = parse_synth_game_hoa("HOA: v1\nStates: 1\nStart: 0\n"
			"AP: 0\nAcceptance: 2 t\n--BODY--\n"
			"State: 0 {2}\n[t] 0 {0 1}\nState: 0 {1 0}\n[t] 0 {}\n--END--\n");
		REQUIRE(parsed.has_value());
		const auto& g = parsed.value();
		CHECK(g.acc_known);
		CHECK_FALSE(g.multi_colored);
		CHECK(g.state_color[0] == 1);
		CHECK(g.state_priority[0] == 1);
		REQUIRE(g.trans[0].size() == 2);
		CHECK(std::get<2>(g.trans[0][0]) == 0);
		CHECK(g.edge_priority[0][0] == 1);
		CHECK(g.edge_priority[0][1] == -1);
	}

	TEST_CASE("co-Buchi takes precedence over a second name for the same condition") {
		// Fin(0) accepts an uncoloured run. An edge of colour zero
		// must outrank the uncoloured state and reject the run.
		auto parsed = parse_synth_game_hoa("HOA: v1\nStates: 1\nStart: 0\nAP: 0\n"
			"acc-name: co-Buchi\nacc-name: parity max odd 1\nAcceptance: 1 Fin(0)\n"
			"--BODY--\nState: 0\n[t] 0 {0}\n--END--\n");
		REQUIRE(parsed.has_value());
		CHECK(parsed.value().state_priority[0] == 1);
		CHECK(parsed.value().edge_priority[0][0] == 2);
	}

	TEST_CASE("[ALG-D-77] a negative state number or target is a parse error") {
		const std::string head = "HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\n";
		CHECK(parse_synth_game_hoa(
			head + "State: -1\n[t] 0\n--END--\n").has_error());
		CHECK(parse_synth_game_hoa(
			head + "State: 0\n[t] -1\n--END--\n").has_error());
	}

	TEST_CASE("[ALG-D-78] CRLF line ends are read; an edge before any state and an unclosed label are refused") {
		const std::string head = "HOA: v1\r\nStates: 1\r\nStart: 0\r\nAP: 1 \"p0\"\r\n"
			"acc-name: all\r\nAcceptance: 0 t\r\n--BODY--\r\n";
		auto g_r = parse_synth_game_hoa(head + "State: 0\r\n[0] 0\r\n--END--\r\n");
		REQUIRE(g_r.has_value());
		const auto& g = g_r.value();
		CHECK(g.num_states == 1);
		CHECK(g.acc_known);
		REQUIRE(g.trans.size() == 1u);
		REQUIRE(g.trans[0].size() == 1u);
		CHECK(std::get<0>(g.trans[0][0]) == "0");
		CHECK(parse_synth_game_hoa(
			head + "[t] 0\r\nState: 0\r\n--END--\r\n").has_error());
		CHECK(parse_synth_game_hoa(
			head + "State: 0\r\n[t 0\r\n--END--\r\n").has_error());
	}

	TEST_CASE("[ALG-D-83] the game reads a header the way the strategy does") {
		auto game = [](const std::string& header, const std::string& body
			= "State: 0\n[t] 0\n")
		{
			// `Start:` is required, so the header gets one unless it has its own
			const std::string start = header.find("Start:")
				== std::string::npos ? "Start: 0\n" : "";
			return parse_synth_game_hoa("HOA: v1\nStates: 1\n"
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
		CHECK(parse_synth_game_hoa("HOA: v1\nStates: 1\n--BODY--\n"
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
		auto buchi_r = parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\nacc-name: Buchi\n"
			"Acceptance: 1 Inf(0)\n--BODY--\nState: 0\n[t] 0 {1}\n--END--\n");
		REQUIRE(buchi_r.has_value());
		REQUIRE(buchi_r.value().edge_priority.size() == 1u);
		REQUIRE(buchi_r.value().edge_priority[0].size() == 1u);
		CHECK(buchi_r.value().edge_priority[0][0] == 0);
		auto cobuchi_r = parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\nacc-name: co-Buchi\n"
			"Acceptance: 1 Fin(0)\n--BODY--\nState: 0\n[t] 0 {1}\n--END--\n");
		REQUIRE(cobuchi_r.has_value());
		REQUIRE(cobuchi_r.value().edge_priority.size() == 1u);
		REQUIRE(cobuchi_r.value().edge_priority[0].size() == 1u);
		CHECK(cobuchi_r.value().edge_priority[0][0] == 1);
	}

	TEST_CASE("[ALG-D-80] an acceptance with no condition and no acc-name stays unknown") {
		auto g_r = parse_synth_game_hoa(
			"HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\nAcceptance: 0\n"
			"--BODY--\nState: 0\n[t] 0\n--END--\n");
		REQUIRE(g_r.has_value());
		CHECK_FALSE(g_r.value().acc_known);
		REQUIRE(g_r.value().state_priority.size() == 1u);
		CHECK(g_r.value().state_priority[0] == 0);
	}

	TEST_CASE("[ALG-D-81] a HOA: inside a header line starts no second game") {
		auto g_r = parse_synth_game_hoa(
			"HOA: v1\nname: \"HOA: v1\"\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\nState: 0\n[t] 0\n--END--\n");
		REQUIRE(g_r.has_value());
		CHECK(g_r.value().num_states == 1);
	}

	TEST_CASE("[ALG-D-82] an unclosed group, an unclosed mark or trailing text is no acceptance") {
		CHECK_FALSE(acceptance_without_colors("(Inf(0)").has_value());
		CHECK_FALSE(acceptance_without_colors("Inf(0").has_value());
		CHECK_FALSE(acceptance_without_colors("Inf(0) Fin(1)").has_value());
		CHECK_FALSE(acceptance_without_colors("").has_value());
		CHECK(acceptance_without_colors("Fin(0) & Fin(1) & t") == true);
		CHECK(acceptance_without_colors("Inf(0) | Inf(1) | f") == false);
	}
}

// ── CG-RT6: hoa_label::for_each_cube, the cubes of a label ───────────────

TEST_SUITE("[synthesis game: the cubes of a label]") {

	// The cubes hoa_label::for_each_cube gives, nullopt for no label.
	static std::optional<std::vector<hoa_label::cube>> to_dnf(
		const std::string& text)
	{
		const auto e = hoa_label::read(text);
		if (!e) return std::nullopt;
		std::vector<hoa_label::cube> out;
		hoa_label::for_each_cube(*e, [&](const hoa_label::cube& c) {
			return out.push_back(c), true; });
		return out;
	}

	static std::set<std::vector<std::pair<size_t,bool>>> as_set(
		const std::vector<hoa_label::cube>& d)
	{
		std::set<std::vector<std::pair<size_t,bool>>> out;
		for (const auto& c : d) out.emplace(c.begin(), c.end());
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

} // TEST_SUITE("[synthesis game: the cubes of a label]")

TEST_SUITE("[synthesis game: call_ltlsynt_game]") {

	// ── call_ltlsynt_game's input mechanism ──────────────────────────────
	//
	// `call_ltlsynt` retired inline `--formula="…"` for tempfile +
	// posix_spawn precisely because a grown formula (a skeleton over many
	// constants) blows past the Linux MAX_ARG_STRLEN cap of 131072 on a
	// single argument.  `call_ltlsynt_game`, the entry point of the data
	// game, kept the old popen path, so the same formula came back as an
	// empty game, which every caller read as "unrealizable".
	TEST_CASE("[ALG-D-48] a formula past MAX_ARG_STRLEN still produces a game") {
		// Skip when ltlsynt is not on PATH: nothing to compare against.
		auto small = call_ltlsynt_game("d_0", {}, {"d_0"});
		if (!small.has_value() || small->num_states == 0) return;

		// 140000 characters — just past the 131072-byte single-argument cap.
		// The conjunction is trivially reducible, so ltlsynt itself is cheap;
		// only the argument length is under test.
		std::string big = "d_0";
		big.reserve(150000);
		while (big.size() < 140000) big += " & d_0";
		auto g = call_ltlsynt_game(big, {}, {"d_0"});
		REQUIRE(g.has_value());
		CHECK(g->num_states > 0);
	}
}

// With --algo=sd, Spot 2.16.3 answers UNREALIZABLE for some realizable
// formulas, and the game it builds for them is one the environment wins.
// Neither answer carries a strategy to check, so tau asks acd where
// ltl-synth-algo names sd, with a warning.
TEST_SUITE("[synthesis game: sd decides no verdict and no game]") {

	// The two games have the same states, owners and edges.
	static bool same_game(const synth_game& a, const synth_game& b) {
		return a.num_states == b.num_states && a.init == b.init
			&& a.player == b.player && a.trans == b.trans
			&& a.aps == b.aps;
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
		auto game = parse_synth_game_hoa(g.value());
		REQUIRE(game.has_value());
		CHECK(game.value().acc_known);
		CHECK(!game.value().multi_colored);
		// the game asked with acd itself
		auto acd = synthesize_game(sd_wrong, { "i" }, { "a", "b", "c" },
			60, "acd");
		REQUIRE(acd.has_value());
		CHECK(g.value() == acd.value());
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
		auto first = call_ltlsynt_game(sd_wrong, ins, outs, "sd");
		auto again = call_ltlsynt_game(sd_wrong, ins, outs, "sd");
		const std::string t1 = printed(first.report());
		const std::string t2 = printed(again.report());
		INFO(t1);
		INFO(t2);
		REQUIRE(first.has_value());
		REQUIRE(again.has_value());
		CHECK(t1.find(warn) != std::string::npos);
		CHECK(t2.find(warn) != std::string::npos);
		CHECK(same_game(first.value(), again.value()));
	}

	// Control: acd is asked as acd, so no answer, cached or not, warns.
	TEST_CASE("a cached game asked with acd carries no warning"
		* doctest::skip(!ltlsynt_available()))
	{
		const std::vector<std::string> ins{ "i" };
		const std::vector<std::string> outs{ "a", "b", "c" };
		auto first = call_ltlsynt_game(sd_wrong, ins, outs, "acd");
		auto again = call_ltlsynt_game(sd_wrong, ins, outs, "acd");
		REQUIRE(first.has_value());
		REQUIRE(again.has_value());
		CHECK(printed(first.report()).find("--algo=acd")
			== std::string::npos);
		CHECK(printed(again.report()).find("--algo=acd")
			== std::string::npos);
		CHECK(same_game(first.value(), again.value()));
	}
}

TEST_SUITE("[synthesis game: guard evaluator and parser edge cases]") {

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
		CHECK(parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("a controllable-AP index outside the AP table is a parse error") {
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
			"controllable-AP: 5\nacc-name: all\n--BODY--\nState: 0\n[t] 0\n"
			"--END--\n";
		CHECK(parse_synth_game_hoa(hoa).has_error());
		std::string neg = "HOA: v1\nStates: 1\nStart: 0\nAP: 2 \"p0\" \"d_0\"\n"
			"controllable-AP: -1\nacc-name: all\n--BODY--\nState: 0\n[t] 0\n"
			"--END--\n";
		CHECK(parse_synth_game_hoa(neg).has_error());
	}

	TEST_CASE("a body state number outside the state table is a parse error") {
		std::string hoa = "HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\n--BODY--\nState: 7\n[t] 0\n--END--\n";
		CHECK(parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("a transition to a state outside the state table is a parse error") {
		std::string hoa = "HOA: v1\nStates: 2\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\n--BODY--\nState: 0\n[t] 9\n--END--\n";
		CHECK(parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("a text without a state count yields no game") {
		std::string hoa = "HOA: v1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\n--BODY--\n--END--\n";
		CHECK(parse_synth_game_hoa(hoa).has_error());
	}

	TEST_CASE("an edge mark under acceptance all gets the odd priority 1") {
		std::string hoa = "HOA: v1\nStates: 1\nStart: 0\nAP: 1 \"p0\"\n"
			"acc-name: all\nAcceptance: 0 t\n--BODY--\nState: 0\n[0] 0 {0}\n"
			"[!0] 0\n--END--\n";
		auto g_r = parse_synth_game_hoa(hoa);
		REQUIRE(g_r.has_value());
		auto g = g_r.value();
		REQUIRE(g.edge_priority.size() == 1u);
		REQUIRE(g.edge_priority[0].size() == 2u);
		CHECK(g.edge_priority[0][0] == 1);
		CHECK(g.edge_priority[0][1] == -1);
	}
}

TEST_SUITE("[synthesis game: the constructions of the parity game]") {

	TEST_CASE("an explicit parity construction goes first and occurs once") {
		const std::string saved = ltl_synth_algo_param;
		ltl_synth_algo_param = "ps";
		const auto ps = ltlsynt_game_algorithms();
		ltl_synth_algo_param = "lar";
		const auto lar = ltlsynt_game_algorithms();
		ltl_synth_algo_param = saved;
		CHECK(ps == std::vector<std::string>{ "ps", "acd", "ds" });
		CHECK(lar == std::vector<std::string>{ "lar", "acd", "ps", "ds" });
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
	TEST_CASE("each construction of the order gives a game with one known acceptance"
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
			auto g = call_ltlsynt_game(f, ins, outs, algo);
			REQUIRE(g.has_value());
			CHECK(g.value().acc_known);
			CHECK(!g.value().multi_colored);
		}
		// the game the order gives
		auto first = call_ltlsynt_game(f, ins, outs);
		ltl_synth_algo_param = saved;
		REQUIRE(first.has_value());
		CHECK(first.value().num_states > 0);
	}
}
