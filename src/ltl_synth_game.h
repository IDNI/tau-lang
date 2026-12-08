// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The synthesis game of an LTL skeleton: ltlsynt's `--print-game-hoa`
// output, read into an explicit parity game. The data game
// (ltl_aba_data_game.tmpl.h) plays it on the data.

#ifndef __IDNI__TAU__LTL_SYNTH_GAME_H__
#define __IDNI__TAU__LTL_SYNTH_GAME_H__

#include "tau_diagnostics.h"
#include "ltl_aba_limits.h"
#include "hoa_scan.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <tuple>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace idni::tau_lang {

// ── Synthesis game (from ltlsynt --print-game-hoa) ───────────────────────

/// @brief Synthesis parity game parsed from `ltlsynt --print-game-hoa`.
struct synth_game {
	/// Number of states.
	size_t num_states = 0;
	/// Initial state.
	size_t init = 0;
	/// player[q]: 0 = env (uncontrollable), 1 = sys (controller)
	std::vector<int> player;
	/// state_color[q]: color for state-based acceptance (-1 if none)
	std::vector<int> state_color;
	/// trans[q]: list of (guard_string, next_state, edge_color)
	/// edge_color = -1 if no acceptance mark on this transition
	std::vector<std::vector<std::tuple<std::string,size_t,int>>> trans;
	/// Atomic proposition names, by AP index.
	std::vector<std::string> aps;
	/// controllable[i]: AP i is a system output.
	std::vector<bool> controllable;
	// Acceptance info
	int  n_colors  = 0;    // number of acceptance sets
	bool trans_acc = false; // true = transition-based acceptance
	/// Parity priority for each state (computed from color + acceptance type)
	/// Even priority = good for env (player 0); odd = good for sys (player 1).
	/// For trivial (all): priority 1 everywhere.
	/// For Büchi  Inf(0): color 0 → priority 1 elsewhere priority 0.
	/// For co-Büchi Fin(0): color 0 → priority 2 elsewhere priority 1.
	/// For parity: the color, normalized to the max-odd convention.
	std::vector<int> state_priority;
	/// Edge priorities: edge_priority[q][j] = priority of j-th trans from q
	std::vector<std::vector<int>> edge_priority;
	/// The acceptance is one of all, Buchi, co-Buchi or parity.
	bool acc_known = false;
	/// A run that sees no colour infinitely often is accepted.
	bool acc_accepts_uncolored = false;
	/// Some state or edge carries more than one colour; the priorities
	/// above read the first one only.
	bool multi_colored = false;
};

/// @brief Whether an acceptance condition (`Inf(n)`, `Fin(n)`, `t`, `f`,
/// `!`, `&`, `|`, parentheses) holds for a run that sees no colour
/// infinitely often; nullopt when the text does not parse.
inline std::optional<bool> acceptance_without_colors(const std::string& cond) {
	size_t i = 0;
	bool failed = false;
	auto ws = [&] { while (i < cond.size() && std::isspace((unsigned char)cond[i])) ++i; };
	std::function<bool()> disj, conj, prim;
	prim = [&]() -> bool {
		ws();
		if (i >= cond.size()) { failed = true; return false; }
		if (cond[i] == '(') {
			++i;
			bool v = disj();
			ws();
			if (i < cond.size() && cond[i] == ')') ++i; else failed = true;
			return v;
		}
		if (cond[i] == '!') { ++i; return !prim(); }
		if (cond[i] == 't') { ++i; return true; }
		if (cond[i] == 'f') { ++i; return false; }
		for (const char* kw : { "Inf", "Fin" })
			if (cond.compare(i, 3, kw) == 0) {
				i += 3;
				size_t close = cond.find(')', i);
				if (close == std::string::npos) { failed = true; return false; }
				i = close + 1;
				return kw[0] == 'F';
			}
		failed = true;
		return false;
	};
	conj = [&]() -> bool {
		bool v = prim();
		for (ws(); !failed && i < cond.size() && cond[i] == '&'; ws())
			{ ++i; v = prim() && v; }
		return v;
	};
	disj = [&]() -> bool {
		bool v = conj();
		for (ws(); !failed && i < cond.size() && cond[i] == '|'; ws())
			{ ++i; v = conj() || v; }
		return v;
	};
	bool v = disj();
	ws();
	if (failed || i != cond.size()) return std::nullopt;
	return v;
}

// ── HOA synthesis game parser ─────────────────────────────────────────────

/**
 * @brief Parse the HOA text of `ltlsynt --print-game-hoa` into a
 * `synth_game`.
 *
 * The text is read by `hoa_scan::scan`; this reads the header items of a
 * game (controllable APs, state players, acceptance) from the lines it
 * hands back, then derives state and edge priorities in the solver's
 * max-odd convention as described in the body comments.
 * @param hoa_text HOA text to parse.
 * @return The parsed game, or an error result: a decomposed multi-game
 * text, the `code::parse_error` of `hoa_scan::scan`, or a malformed game
 * header item.
 */
inline result<synth_game> parse_synth_game_hoa(const std::string& hoa_text) {
	result<synth_game> r;

	// A decomposed specification prints one game per part. Parsing only the
	// first would drop the other parts' constraints, and their output APs
	// with them, which reads downstream as those APs being false.
	size_t n_games = 0;
	for (size_t p = hoa_text.find("HOA:"); p != std::string::npos;
		p = hoa_text.find("HOA:", p + 4))
		if (p == 0 || hoa_text[p - 1] == '\n') ++n_games;
	if (n_games > 1) {
		return r.with_error(code::unsupported_operation,
			"the synthesis game HOA holds several games (a decomposed "
			"specification); only a single game can be parsed -- run "
			"ltlsynt with --decompose=no",
			{{label::value, std::to_string(n_games)}});
	}

	TAU_TRY(auto scanned, hoa_scan::scan(hoa_text, "the synthesis game HOA"));
	synth_game g;
	g.num_states = scanned.num_states;
	g.init = scanned.start;
	g.aps = std::move(scanned.aps);
	g.controllable.assign(g.aps.size(), false);
	g.player.assign(g.num_states, 0);
	g.state_color.assign(g.num_states, -1);
	g.state_priority.assign(g.num_states, 0);
	g.trans.resize(g.num_states);
	g.edge_priority.resize(g.num_states);

	bool is_buchi = false, is_cobuchi = false, is_all = false;
	bool is_parity = false, parity_min = false, parity_even = false;
	std::string acc_cond;   // the condition after the colour count
	auto malformed = [&r](const std::string& ln) -> result<synth_game> {
		return r.with_error(code::parse_error,
			"the synthesis game HOA has a malformed header item",
			{{label::value, truncate_for_message(ln)}});
	};
	// The words of the rest of a header line.
	auto words = [](hoa_scan::line& l) {
		std::vector<std::string_view> out;
		for (l.blanks(); !l.done(); l.blanks()) {
			size_t b = l.i;
			while (!l.done() && !hoa_scan::blank(l.s[l.i])) ++l.i;
			out.push_back(l.s.substr(b, l.i - b));
		}
		return out;
	};
	for (const auto& ln : scanned.other) {
		hoa_scan::line l{ ln };
		if (l.eat("controllable-AP:")) {
			auto idxs = l.nums();
			if (!idxs) return malformed(ln);
			for (long i : *idxs) {
				if (static_cast<size_t>(i) >= g.controllable.size())
					return r.with_error(code::parse_error,
						"the synthesis game HOA has a "
						"controllable AP index outside the "
						"AP table",
						{{label::value, truncate_for_message(ln)}});
				g.controllable[static_cast<size_t>(i)] = true;
			}
		} else if (l.eat("spot-state-player:")
			|| l.eat("spot.state-player:"))
		{
			// Spot 2.16 (--print-game-hoa) spells the header name with a
			// dash; the dotted form is accepted too for hand-written
			// fixtures. Getting this wrong silently leaves every state
			// env-owned.
			auto players = l.nums();
			if (!players) return malformed(ln);
			// A player list shorter than the state table is ordinary;
			// fill only the states it covers.
			for (size_t q = 0; q < players->size() && q < g.player.size(); ++q)
				g.player[q] = (*players)[q] != 0;
		} else if (l.eat("acc-name:")) {
			// by the exact name: generalized-Buchi and generalized-co-Buchi
			// contain the plain names, and any other condition (Streett,
			// Rabin, ...) is left unknown, so the game is refused
			auto ws = words(l);
			if (ws.empty()) return malformed(ln);
			if (ws[0] == "all") is_all = true;
			else if (ws[0] == "Buchi") is_buchi = true;
			else if (ws[0] == "co-Buchi") is_cobuchi = true;
			else if (ws[0] == "parity") {
				// LG-3: capture the flavor; normalized to max-odd (the
				// solver's convention) below.
				is_parity = true;
				parity_min = std::ranges::find(ws, "min") != ws.end();
				parity_even = std::ranges::find(ws, "even") != ws.end();
			}
		} else if (l.eat("Acceptance:")) {
			l.blanks();
			auto n = l.num();
			if (!n || *n < 0 || *n > INT_MAX) return malformed(ln);
			g.n_colors = static_cast<int>(*n);
			acc_cond = std::string(l.s.substr(l.i));
		} else if (l.eat("properties:")) {
			auto ws = words(l);
			if (std::ranges::find(ws, "trans-acc") != ws.end())
				g.trans_acc = true;
		}
	}

	// The first colour of a mark, -1 for none; a mark of several colours
	// marks the game multi-coloured.
	bool too_wide = false;
	auto colour = [&](const std::optional<std::vector<long>>& acc) -> int {
		if (!hoa_scan::marked(acc)) return -1;
		if (acc->size() > 1) g.multi_colored = true;
		if (acc->front() > INT_MAX) { too_wide = true; return -1; }
		return static_cast<int>(acc->front());
	};
	for (auto& st : scanned.states) {
		if (int c = colour(st.acc); c >= 0) g.state_color[st.n] = c;
		for (auto& ed : st.edges)
			g.trans[st.n].emplace_back(std::move(ed.guard), ed.dst,
				colour(ed.acc));
	}
	if (too_wide)
		return r.with_error(code::parse_error, "the synthesis game HOA "
			"has a colour beyond the integer range");

	// Compute state_priority from acceptance type and colors.
	// Convention: odd priority = good for player 1 (sys = controller).
	//   is_all: priority 1 everywhere (player 1 always "wins" structurally)
	//   is_buchi   Inf(0): color 0 → priority 1, else priority 0
	//   is_cobuchi Fin(0): color 0 → priority 2, else priority 1
	//     Color 0 marks the rejecting states: a run visiting them
	//     infinitely often must lose for sys, so color 0 needs an EVEN
	//     priority that DOMINATES the uncolored (odd) one.  Mapping it to
	//     0 instead would let any run that also revisits an uncolored
	//     state have max recurring priority 1 (odd) and be scored sys-win.
	//   parity/Streett: color → priority directly
	// LG-3: normalize any parity flavor to the solver's max-odd
	// convention. min flavors reflect (c' = k-1-c, so the min color
	// becomes the max priority); a flavor whose winning parity lands on
	// even after that reflection shifts by one (parity of k-1 decides
	// whether reflection flips it).
	auto parity_prio = [&](int c) {
		if (!is_parity) return c;             // no acc-name: raw color
		const int k = g.n_colors;
		int p = parity_min ? (k - 1 - c) : c;
		const bool win_even_after = parity_min
			? (((k - 1) % 2 == 0) ? parity_even : !parity_even)
			: parity_even;
		return win_even_after ? p + 1 : p;
	};
	// AL-11: a header without `acc-name:` but with the trivially-all
	// condition `Acceptance: 0 t` would otherwise give every state
	// priority 0 (env-good) and the all-even game is won by env everywhere
	// — a blanket UNREALIZABLE for hand-fed HOA.  (Spot always emits
	// acc-name; this only matters for fixtures and foreign tools.)
	if (!is_all && !is_buchi && !is_cobuchi && !is_parity
	    && g.n_colors == 0) {
		auto first = acc_cond.find_first_not_of(" \t\r");
		if (first != std::string::npos && acc_cond[first] == 't')
			is_all = true;
	}
	if (is_all || is_buchi || is_cobuchi || is_parity) {
		auto empty = acceptance_without_colors(acc_cond);
		g.acc_known = empty.has_value();
		g.acc_accepts_uncolored = empty.value_or(false);
	}
	// The state count is non-negative (checked at parse), so it sizes the
	// priority tables and bounds the loops.
	const size_t n_states = g.num_states;
	for (size_t q = 0; q < n_states; ++q) {
		int c = g.state_color[q];
		if (is_all)
			g.state_priority[q] = 1;
		else if (is_buchi)
			g.state_priority[q] = (c == 0) ? 1 : 0;
		else if (is_cobuchi)
			g.state_priority[q] = (c == 0) ? 2 : 1;
		else
			g.state_priority[q] = (c >= 0) ? parity_prio(c) : 0;
	}
	// Compute edge priorities similarly
	g.edge_priority.resize(n_states);
	for (size_t q = 0; q < n_states; ++q) {
		g.edge_priority[q].resize(g.trans[q].size(), -1);
		for (size_t j = 0; j < g.trans[q].size(); ++j) {
			int ec = std::get<2>(g.trans[q][j]);
			if (ec < 0) {
				g.edge_priority[q][j] = -1;
			} else if (is_all) {
				g.edge_priority[q][j] = 1;
			} else if (is_buchi) {
				g.edge_priority[q][j] = (ec == 0) ? 1 : 0;
			} else if (is_cobuchi) {
				// see the state_priority comment: Fin(0)'s color 0
				// must map to a dominant EVEN priority
				g.edge_priority[q][j] = (ec == 0) ? 2 : 1;
			} else {
				g.edge_priority[q][j] = parity_prio(ec);
			}
		}
	}
	return r.with_value(std::move(g));
}

// ── Call ltlsynt and get parity game ──────────────────────────────────────

/**
 * @brief Run ltlsynt on `phi_prop` and parse `--print-game-hoa` into a
 * synth_game.
 *
 * Defined in ltl_aba_synthesis.tmpl.h, which has the Spot backend
 * (backends/spot/spot.h) that this header comes before.
 *
 * An error result means the subprocess produced no verdict; the caller
 * merges it into its own result rather than reading it as an empty,
 * definitively unrealizable game.
 * @param phi_prop Propositional LTL formula in Spot syntax.
 * @param ins Input proposition names.
 * @param outs Output proposition names.
 * @param algo ltlsynt's `--algo=` value; empty asks for a parity game
 * (`acd`, then `sd`), since the default construction may give a Streett one.
 * @return The parsed synthesis game, or an error result.
 */
result<synth_game> call_ltlsynt_game(
	const std::string& phi_prop,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::string& algo = {});

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_SYNTH_GAME_H__
