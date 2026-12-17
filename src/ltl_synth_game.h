// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The synthesis game of an LTL skeleton: ltlsynt's `--print-game-hoa`
// output, read into an explicit parity game. The data game
// (ltl_aba_data_game.tmpl.h) plays it on the data.

#ifndef __IDNI__TAU__LTL_SYNTH_GAME_H__
#define __IDNI__TAU__LTL_SYNTH_GAME_H__

#include "tau_diagnostics.h"
#include "ltl_aba_limits.h"
#include "hoa_scan.h"
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdlib>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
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
	/// The acceptance is a parity condition: all, Buchi, co-Buchi or
	/// parity by name, or another one that is a parity condition for some
	/// order of its colours (parity_priorities).
	bool acc_known = false;
	/// A run that sees no colour infinitely often is accepted.
	bool acc_accepts_uncolored = false;
	/// Some state or edge carries more than one colour, and no order of
	/// the colours makes the condition a parity one, or the mark has a
	/// colour the condition does not: the priorities above read the first
	/// colour only.
	bool multi_colored = false;
};

/// @brief Whether an acceptance condition (`Inf(n)`, `Fin(n)`, `t`, `f`,
/// `!`, `&`, `|`, parentheses) holds for a run that sees exactly the colours
/// of the bits of @p inf infinitely often; nullopt when the text does not
/// parse, or names a colour past 63 or the complement of a colour set.
inline std::optional<bool> acceptance_holds(const std::string& cond,
	uint64_t inf)
{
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
				ws();
				if (i >= cond.size() || cond[i] != '(') break;
				++i;
				ws();
				size_t c = 0, digits = 0;
				for (; i < cond.size() && std::isdigit((unsigned char)cond[i])
					&& c < 64; ++i, ++digits)
						c = c * 10 + static_cast<size_t>(cond[i] - '0');
				ws();
				if (!digits || c > 63 || i >= cond.size() || cond[i] != ')')
					break;
				++i;
				const bool seen = (inf >> c) & 1;
				return kw[0] == 'F' ? !seen : seen;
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

/// @brief Whether an acceptance condition holds for a run that sees no
/// colour infinitely often; nullopt when the text does not parse.
inline std::optional<bool> acceptance_without_colors(const std::string& cond) {
	return acceptance_holds(cond, 0);
}

/// @brief Priorities, in the solver's max-odd convention, under which the
/// acceptance condition @p cond over @p n colours is a parity condition: a
/// run that sees some colour infinitely often is accepted exactly when the
/// greatest priority among those colours is odd. Rabin 1 and Streett 1, as
/// well as all, Buchi, co-Buchi and every flavour of parity, are such
/// conditions; generalized Buchi is not. nullopt when no order of the
/// colours makes the condition one, when it does not parse, and past 12
/// colours, since the search reads the condition on every set of colours.
inline std::optional<std::vector<int>> parity_priorities(
	const std::string& cond, int n)
{
	if (n < 0 || n > 12) return std::nullopt;
	const size_t sets = size_t{1} << n;
	std::vector<char> holds(sets);
	for (size_t s = 0; s < sets; ++s) {
		auto v = acceptance_holds(cond, s);
		if (!v) return std::nullopt;
		holds[s] = *v;
	}
	// From the top down: the next colour is one that decides every set of
	// the colours left that holds it.
	std::vector<int> order;
	for (size_t left = sets - 1; left; ) {
		int top = -1;
		for (int c = 0; c < n && top < 0; ++c) {
			const size_t bit = size_t{1} << c;
			if (!(left & bit)) continue;
			bool decides = true;
			for (size_t s = left; decides; s = (s - 1) & left) {
				if ((s & bit) && holds[s] != holds[bit]) decides = false;
				if (!s) break;
			}
			if (decides) top = c;
		}
		if (top < 0) return std::nullopt;
		order.push_back(top);
		left &= ~(size_t{1} << top);
	}
	// From the bottom up: a priority grows where the acceptance changes.
	std::vector<int> prio(static_cast<size_t>(n), 0);
	int p = -1;
	for (auto it = order.rbegin(); it != order.rend(); ++it) {
		const int odd = holds[size_t{1} << *it] ? 1 : 0;
		p = p < 0 ? odd : (p % 2 == odd ? p : p + 1);
		prio[static_cast<size_t>(*it)] = p;
	}
	return prio;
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
			// contain the plain names; any other condition (Streett,
			// Rabin, ...) is read by its meaning below, after the
			// priorities by name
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
	// every colour of each mark, for a condition read by its meaning below
	std::vector<std::vector<long>> state_marks(g.num_states);
	std::vector<std::vector<std::vector<long>>> edge_marks(g.num_states);
	for (auto& st : scanned.states) {
		if (int c = colour(st.acc); c >= 0) g.state_color[st.n] = c;
		if (hoa_scan::marked(st.acc)) state_marks[st.n] = *st.acc;
		for (auto& ed : st.edges) {
			edge_marks[st.n].push_back(hoa_scan::marked(ed.acc)
				? *ed.acc : std::vector<long>{});
			g.trans[st.n].emplace_back(std::move(ed.guard), ed.dst,
				colour(ed.acc));
		}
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
	//   parity: color → priority directly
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
	// A condition by another name (Rabin 1, Streett 1, ...) or marks of
	// several colours: when the condition is a parity condition for some
	// order of its colours, a colour takes its priority in that order, and
	// a mark the colour of it with the greatest priority, which decides
	// whenever the mark is seen.
	if (!g.acc_known || g.multi_colored) {
		const auto empty = acceptance_without_colors(acc_cond);
		const auto prio = parity_priorities(acc_cond, g.n_colors);
		auto named = [&](const std::vector<long>& mark) {
			return std::ranges::all_of(mark, [&](long c) {
				return c >= 0 && c < g.n_colors; });
		};
		bool read = empty && prio && std::ranges::all_of(state_marks, named);
		for (const auto& marks : edge_marks)
			read = read && std::ranges::all_of(marks, named);
		// the colour of `mark` with the greatest priority, -1 for none
		auto decider = [&](const std::vector<long>& mark) {
			int color = -1;
			for (long c : mark)
				if (color < 0 || (*prio)[static_cast<size_t>(c)]
					> (*prio)[static_cast<size_t>(color)])
						color = static_cast<int>(c);
			return color;
		};
		if (read) {
			for (size_t q = 0; q < n_states; ++q) {
				const int c = decider(state_marks[q]);
				g.state_color[q] = c;
				g.state_priority[q] = c >= 0
					? (*prio)[static_cast<size_t>(c)] : 0;
				for (size_t j = 0; j < g.trans[q].size(); ++j) {
					const int ec = decider(edge_marks[q][j]);
					std::get<2>(g.trans[q][j]) = ec;
					g.edge_priority[q][j] = ec >= 0
						? (*prio)[static_cast<size_t>(ec)] : -1;
				}
			}
			g.acc_known = true;
			g.acc_accepts_uncolored = *empty;
			g.multi_colored = false;
		}
	}
	return r.with_value(std::move(g));
}

// ── Call ltlsynt and get parity game ──────────────────────────────────────

/**
 * @brief Run ltlsynt on `phi_prop` and parse `--print-game-hoa` into a
 * synth_game.
 *
 * Defined in ltl_aba_synthesis.tmpl.h, not here: it needs the Spot backend
 * (backends/spot/spot.h), included after this one. Not spelled inline here:
 * a unit that includes this header without the definition would declare an
 * inline function it never defines, which gcc rejects; the definition is
 * inline and is emitted by every unit that includes it.
 *
 * An error result means the subprocess produced no verdict; the caller
 * merges it into its own result rather than reading it as an empty,
 * definitively unrealizable game.
 * @param phi_prop Propositional LTL formula in Spot syntax.
 * @param ins Input proposition names.
 * @param outs Output proposition names.
 * @param algo ltlsynt's `--algo=` value; empty asks for a parity game
 * (`acd`, then `ps`, then `ds`; ltlsynt_game_algorithms), since the default
 * construction may give a condition that is no parity condition.
 * @return The parsed synthesis game, or an error result.
 */
result<synth_game> call_ltlsynt_game(
	const std::string& phi_prop,
	const std::vector<std::string>& ins,
	const std::vector<std::string>& outs,
	const std::string& algo = {});

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_SYNTH_GAME_H__
