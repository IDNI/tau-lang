// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Algorithm D: parity game product solver for LTL(ABA).
//
// Paper sketch (Conclusion): replace each data subformula δ_i with propositional
// variable D_i, build the synthesis parity game for φ*(D_i), then solve the
// data-enriched product game (game × T_1 memory types) using Zielonka's
// algorithm with per-step T_3 feasibility checks.
//
// This avoids putting T_2/T_3 structural constraints into the LTL formula:
// instead, Φ_δ / Ψ_I / Φ_I are enforced lazily via feasibility pruning of
// the product-game transitions.
//
// Scope: currently handles output-only qlt formulas (all D_i are system
// outputs, no uncontrollable input atoms).  Input atoms need extension.

#ifndef __IDNI__TAU__ALGORITHM_D_GAME_H__
#define __IDNI__TAU__ALGORITHM_D_GAME_H__

#include "omcat_types.h"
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
#if !defined(__EMSCRIPTEN__) && !defined(_WIN32)
#include <sys/wait.h>
#endif
#include <functional>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace idni::tau_lang::alg_d {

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
 * DEFINED IN ltl_aba_synthesis.tmpl.h, not here (LS-10).  It needs the Spot
 * backend (backends/spot/spot.h), included after this one; the callers
 * below need only this declaration. Not spelled inline here: a unit that
 * includes this header without the definition (the qlt plugin's own) would
 * declare an inline function it never defines, which gcc rejects; the
 * definition is inline and is emitted by every unit that includes it.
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

// ── Product game (game × T_1) ─────────────────────────────────────────────
//
// Product state index: q * T1_size + rho.
// For each sys state (q, rho): sys picks D_pattern AND rho'.
//   Transition is valid iff T3_feasible(pos_m=rho, pos_y=rho', D_pattern).
//   New state: (q', rho') where q' = game_next(q, D_pattern).
// For each env state (q, rho): env keeps an edge only when its guard admits
//   a D-pattern feasible from rho (the same T3 filter as sys edges).
//   New state: (q', rho) [rho unchanged].
//
// For trans-based acceptance: insert intermediate "color" state per edge.
// State i in intermediate layer: (q * T1_size + rho) + offset.

/// @brief Product of the synthesis game with the T_1 memory types (state
/// index q * T1_size + rho, plus edge stubs for transition acceptance).
struct product_game {
	/// Number of product states, edge stubs included.
	size_t n_states = 0;
	/// The initial product state, (G.init, init_rho).
	size_t init = 0;
	/// player[s]: 0 = env, 1 = sys.
	std::vector<int> player;
	std::vector<int> priority;      // state-based (after intermediate conversion)
	/// succs[s]: the successors of state s.
	std::vector<std::vector<size_t>> succs;
};

/// @brief Parse the disjunct index N from a `d_N` atomic-proposition name.
/// Returns -1 if @p ap is not a `d_` AP or N has more than nine digits.
inline int d_index_from_ap_name(const std::string& ap) {
	if (ap.size() <= 2 || ap[0] != 'd' || ap[1] != '_') return -1;
	// At most nine digits, so the index fits an int.
	if (ap.size() - 2 > 9) return -1;
	int idx = 0;
	for (size_t i = 2; i < ap.size(); ++i) {
		if (!std::isdigit(static_cast<unsigned char>(ap[i]))) return -1;
		idx = idx * 10 + (ap[i] - '0');
	}
	return idx;
}

/// @brief Project an AP assignment (bit `i` = truth of AP index `i`) onto the
/// controllable `d_N` APs: bit `N` of the result is set iff `d_N` is true
/// in @p assignment. @p K bounds the accepted disjunct indices.
inline size_t d_pattern_from_assignment(const synth_game& G, int assignment, int K) {
	size_t pat = 0;
	for (size_t ap = 0; ap < G.aps.size(); ++ap) {
		if (ap >= G.controllable.size() || !G.controllable[ap]) continue;
		if (((assignment >> ap) & 1) == 0) continue;
		int d = d_index_from_ap_name(G.aps[ap]);
		if (0 <= d && d < K) pat |= (size_t{1} << d);
	}
	return pat;
}

/**
 * @brief The system's choices as (D_pattern, AP assignment) pairs.
 *
 * An output AP the game does not mention is unconstrained by the formula,
 * so its D-bit still ranges over both values instead of silently reading as
 * false -- otherwise half the system's moves disappear and a realizable spec
 * can report UNREALIZABLE.
 * @param G Synthesis game.
 * @param K Number of D propositions.
 * @return Every (D_pattern, assignment) pair the system may pick.
 */
inline std::vector<std::pair<size_t,int>> sys_choices(const synth_game& G, int K) {
	// K is a non-negative proposition count, so it sizes the table.
	const size_t K_sz = static_cast<size_t>(K);
	std::vector<std::optional<size_t>> ap_of_d(K_sz);
	std::vector<size_t> other_aps;
	for (size_t ap = 0; ap < G.aps.size(); ++ap) {
		const bool ctrl = ap < G.controllable.size()
			&& G.controllable[ap];
		const int d = ctrl ? d_index_from_ap_name(G.aps[ap]) : -1;
		// d is a D-pattern bit position; the table takes its index form.
		if (0 <= d && d < K) ap_of_d[static_cast<size_t>(d)] = ap;
		else other_aps.push_back(ap);
	}
	const int n_other = (int)other_aps.size();
	std::vector<std::pair<size_t,int>> out;
	out.reserve((size_t{1} << K) << n_other);
	for (size_t D_pat = 0; D_pat < (size_t{1} << K); ++D_pat)
		for (int o = 0; o < (1 << n_other); ++o) {
			int a = 0;
			for (size_t i = 0; i < K_sz; ++i)
				if (((D_pat >> i) & 1) && ap_of_d[i])
					a |= 1 << *ap_of_d[i];
			for (size_t t = 0; t < other_aps.size(); ++t)
				if ((o >> t) & 1) a |= 1 << other_aps[t];
			out.emplace_back(D_pat, a);
		}
	return out;
}

// ── LG-12 / AL-N4: the t = 0 initial-memory convention ───────────────────
//
// At t = 0 the memory ρ ("1-type of the previous output") has no referent:
// no output has ever been emitted.  The convention here is (F), FIXED:
//
//     ρ₀ = qlt_type_of(0, constants)
//
// because it is the 1-type of the previous output the INTERPRETER actually
// supplies at its first enforced step: steps before `formula_time_point`
// are auto-continued with defaulted outputs (zero), so a lookback atom
// `o[t-1] ⋈ …` there is evaluated against the constant 0.  Fixing ρ₀ to the
// same type makes the Algorithm-D verdict and the execution agree.
//
// Neither alternative is right: ∃ρ₀ ("the system chooses its initial
// memory") is unsound — ρ is not a free bookkeeping state like
// a Mealy initial state but the type of an actual prior output, so choosing
// it asserts a phantom value (starkest for a point type {c_j}) that no
// first move can implement, and the interpreter then fails at its first
// enforced step; ∀ρ₀ is needlessly incomplete — it pessimises against
// initial memories that can never occur.
//
// This is one of the three t = 0 conventions in the codebase; the other two
// are the safety pipeline's "initial lookback values are 0" (see
// `atom_has_lookback` in ltl_aba_normalization.tmpl.h) and the LA-N3
// S auxiliary anchor `S(-1) = false` (see `compile_since_trigger_rec`
// there, and `seed_since_aux_bits` in interpreter.tmpl.h).  All three say
// the same thing: history before the first enforced step is the defaulted
// zero stream.

/**
 * @brief The fixed t = 0 initial memory type, rho_0 = qlt_type_of(0,
 * constants) (convention (F), see the section comment above).
 *
 * `sorted_constants` must be the sorted, deduplicated constants list the
 * T1/T3 positions were enumerated from (collect_qlt_constants returns it in
 * exactly that form).
 * @param sorted_constants Sorted, deduplicated qlt constants.
 * @return The T_1 index of the value 0.
 */
inline int initial_memory(const std::vector<omcat::rational>& sorted_constants) {
	return omcat::qlt_type_of(omcat::rational(0, 1), sorted_constants);
}

/**
 * @brief Build the product game (game x T_1) described in the section
 * comment above.
 *
 * Sys edges enumerate `sys_choices` and keep only D-patterns with a T3
 * type feasible from the current memory; env edges keep the memory and are
 * filtered by the same feasibility (sec. 14); edge stubs carry transition-based
 * priorities.  The initial product state is (G.init, init_rho); an
 * out-of-range @p init_rho is a caller bug (asserted; left as-is in Release,
 * which downstream reads as UNREALIZABLE). A game whose acceptance is not
 * all, Buchi, co-Buchi or parity, or that carries several colours on one
 * state or edge, is an error result: it has no product game, and an empty
 * one would read as UNREALIZABLE.
 * @param G Synthesis game.
 * @param T1_size |T_1|.
 * @param T3 Enumerated 3-types.
 * @param type_A D-bitmask per T3 type.
 * @param K Number of D propositions.
 * @param init_rho Initial memory, from `initial_memory()`.
 * @return The product game, or an error result when the acceptance is
 * unsupported or the game has more atomic propositions than the
 * assignment enumeration supports.
 */
inline result<product_game> build_product_game(
	const synth_game& G,
	size_t T1_size,
	const std::vector<omcat::qlt_type3>& T3,
	const std::vector<int>& type_A,   // D-bitmask per T3 type
	int K,                             // number of D propositions
	int_t init_rho)                    // initial memory, from initial_memory()
{
	result<product_game> r;
	// The product state id is q * T1_size + rho, so |T_1| and the memory
	// position share the state id's size_t. A D-pattern is a bitmask and
	// stays int.
	const int n_aps = (int)G.aps.size();
	// The assignment loops below shift `1 << n_aps`: a signed shift is
	// undefined at 31, which ltl_max_game_aps never exceeds.
	if (n_aps > ltl_max_game_aps()) {
		return r.with_error(code::unsupported_operation,
			"the product game has more atomic propositions than "
			"ltl-max-game-aps (--ltl-max-game-aps / `set "
			"ltl-max-game-aps` / TAU_LTL_MAX_GAME_APS); refusing",
			{{label::limit, ltl_max_game_aps()},
			 {label::value, std::to_string(n_aps)}});
	}
	// Each edge label, read once; bit `ap` of an assignment is AP `ap`.
	std::vector<std::vector<hoa_label::expr>> labels(G.trans.size());
	for (size_t q = 0; q < G.trans.size(); ++q)
		for (const auto& t : G.trans[q]) {
			auto lab = hoa_label::read(std::get<0>(t));
			if (!lab) return r.with_error(code::parse_error,
				"the synthesis game has an edge label that is not "
				"a label",
				{{label::value,
					truncate_for_message(std::get<0>(t))}});
			labels[q].push_back(std::move(*lab));
		}
	auto holds = [&](const hoa_label::expr& lab, int a) {
		return hoa_label::eval(lab, [&](size_t ap) {
			return ap < static_cast<size_t>(n_aps) && ((a >> ap) & 1);
		});
	};
	// Colours of a condition that is no parity condition (generalized
	// Buchi, ...) are not priorities. No game can be built from them, and
	// an empty game would read downstream as "no state is won", that is as
	// UNREALIZABLE: say that the game is unsupported instead.
	if (G.multi_colored || (!G.acc_known && G.n_colors > 0))
		return r.with_error(code::unsupported_operation,
			"the synthesis game has an acceptance condition that is no "
			"parity condition (several colours on one state or edge); "
			"no verdict can be given",
			{{label::value, std::to_string(G.n_colors)}});
	// A parsed game's colours sit two above the priority of a run that
	// sees none, as in build_data_arena. A game built by hand, with no
	// acceptance declared, keeps the priorities it was given.
	const bool lift = G.acc_known;
	const int uncolored = G.acc_accepts_uncolored ? 1 : 0;
	auto state_prio = [&](size_t q) {
		if (!lift) return G.state_priority[q];
		return G.state_color[q] < 0 ? uncolored : G.state_priority[q] + 2;
	};

	// Fast feasibility lookup: given (pos_m, pos_y, D_pattern), does any T3 type match?
	// Index: rho * T1_size * (2^K) + rho_prime * (2^K) + D_pattern  → bool
	const int A_max = 1 << K;
	const size_t a_max = static_cast<size_t>(A_max);
	std::vector<std::vector<std::vector<bool>>> feasible(
		T1_size,
		std::vector<std::vector<bool>>(T1_size,
			std::vector<bool>(a_max, false)));
	// A qlt position and a D-pattern are non-negative by construction; the
	// table index takes that form here once.
	auto feasible_at = [&](size_t pos_m, size_t pos_y, size_t d_pat) {
		return feasible[pos_m][pos_y][d_pat];
	};
	for (size_t t = 0; t < T3.size(); ++t) {
		// A qlt position and a D-pattern are non-negative by
		// construction; reject a negative one before the conversion.
		const int_t pm = T3[t].pos_m;
		const int_t py = T3[t].pos_y;
		if (pm < 0 || py < 0
			|| !std::cmp_less(pm, T1_size) || !std::cmp_less(py, T1_size)
			|| type_A[t] < 0 || type_A[t] >= A_max)
				continue;
		feasible_at(static_cast<size_t>(pm), static_cast<size_t>(py),
			static_cast<size_t>(type_A[t])) = true;
	}

	// Precise environment edges.  An env edge exists only when its
	// guard's D-pattern is feasible from ρ, not merely when the guard is
	// satisfiable by any propositional assignment (the guard's D-content is
	// data, and data feasibility from ρ is the same fact regardless of which
	// player owns the state).
	// Filter: an env edge from (q, ρ) exists iff its guard admits an
	// assignment whose D-pattern is feasible from ρ to SOME ρ' (the memory
	// still updates on sys moves only, so the env target keeps ρ).
	auto env_edge_reachable = [&](size_t rho, const hoa_label::expr& lab) {
		for (int a = 0; a < (1 << n_aps); ++a) {
			if (!holds(lab, a)) continue;
			const size_t D_pat = d_pattern_from_assignment(G, a, K);
			for (size_t rp = 0; rp < T1_size; ++rp)
				if (feasible_at(rho, rp, D_pat))
					return true;
		}
		return false;
	};

	// Base layer: G.num_states * T1_size states
	// Intermediate layer for trans-based acceptance: one extra state per edge
	// Layer 0: base (q, rho) with state priority
	// Layer 1: intermediate edge states (for trans-based priorities)
	//
	// For simplicity: if all trans have edge_priority = -1 (state-based acceptance),
	// we skip the intermediate layer entirely.
	bool need_edge_layer = false;
	for (size_t q = 0; q < G.num_states && !need_edge_layer; ++q)
		for (int p : G.edge_priority[q])
			if (p >= 0) { need_edge_layer = true; break; }

	// Count intermediate states: one per (q, rho, trans_idx) with edge priority
	// Intermediate state id = base + offset
	struct edge_stub {
		size_t q;
		size_t rho;
		size_t trans_idx;
		size_t next_q;
		size_t next_rho;
		int priority;
		int player; // pass-through to next_q's player (doesn't matter, single succ)
	};
	std::vector<edge_stub> stubs;
	// Map (q, rho, trans_idx) → stub_id
	std::map<std::tuple<size_t,size_t,size_t>, size_t> stub_map;

	const size_t base_n = G.num_states * T1_size;
	size_t stub_base = base_n;

	if (need_edge_layer) {
		for (size_t q = 0; q < G.num_states; ++q) {
			for (size_t rho = 0; rho < T1_size; ++rho) {
				for (size_t j = 0; j < G.trans[q].size(); ++j) {
					int ep = G.edge_priority[q][j];
					if (ep < 0) continue; // no edge color, skip
					const auto& [guard, next_q, edge_col] = G.trans[q][j];
					// Env stubs are independent of the
					// assignment -- create them once from any
					// satisfying assignment instead of
					// re-testing the key 2^n_aps times.
					if (G.player[q] != 1) {
						// Same feasibility filter as
						// the transition site below.
						if (!env_edge_reachable(rho,
							labels[q][j])) continue;
						auto key = std::make_tuple(
							q * T1_size + rho, j,
							rho);
						if (stub_map.find(key)
							== stub_map.end()) {
							stub_map[key] = stub_base
								+ stubs.size();
							stubs.push_back({q, rho,
								j, next_q, rho,
								ep, 0});
						}
						continue;
					}
					// Sys: picks D_pattern by AP name, picks rho'.
					for (const auto& [D_pat, a] : sys_choices(G, K)) {
						if (!holds(labels[q][j], a)) continue;
						for (size_t rp = 0; rp < T1_size; ++rp) {
							if (!feasible_at(rho, rp, D_pat))
								continue;
							auto key = std::make_tuple(q * T1_size + rho, j, rp);
							if (stub_map.find(key) == stub_map.end()) {
								stub_map[key] = stub_base + stubs.size();
								stubs.push_back({q, rho, j, next_q, rp, ep, 0});
							}
						}
					}
					// (env handled above)
				}
			}
		}
	}

	product_game pg;
	pg.n_states = base_n + stubs.size();
	// LG-12: the initial memory is the caller-supplied fixed convention
	// (see initial_memory above) — not position 0, not a solver choice.
	// Out of range is a caller bug (assert); in Release the bad index is
	// left as-is, which downstream membership tests read as UNREALIZABLE —
	// fail-safe, unlike a silent clamp to position 0.
	assert(0 <= init_rho && static_cast<size_t>(init_rho) < T1_size);
	pg.init = G.init * T1_size + static_cast<size_t>(init_rho);
	pg.player.assign(pg.n_states, 0);
	pg.priority.assign(pg.n_states, 0);
	pg.succs.resize(pg.n_states);

	// Fill base states
	for (size_t q = 0; q < G.num_states; ++q) {
		for (size_t rho = 0; rho < T1_size; ++rho) {
			const size_t s = q * T1_size + rho;
			pg.player[s]   = G.player[q];
			pg.priority[s] = state_prio(q); // overridden by edge stubs if needed
		}
	}

	// Fill intermediate (stub) states
	for (size_t i = 0; i < stubs.size(); ++i) {
		const size_t s = stub_base + i;
		pg.player[s]   = 0; // pass-through: single successor, player irrelevant
		pg.priority[s] = lift ? stubs[i].priority + 2 : stubs[i].priority;
	}

	// Build transitions
	for (size_t q = 0; q < G.num_states; ++q) {
		for (size_t rho = 0; rho < T1_size; ++rho) {
			const size_t s = q * T1_size + rho;

			if (G.player[q] == 1) {
				// Sys: enumerate D-patterns, not raw AP assignments
				for (const auto& [D_pat, a] : sys_choices(G, K)) {
					// Find matching transition in game
					for (size_t j = 0; j < G.trans[q].size(); ++j) {
						const auto& [guard, nq, ec] = G.trans[q][j];
						if (!holds(labels[q][j], a)) continue;

						int ep = G.edge_priority[q][j];
						for (size_t rp = 0; rp < T1_size; ++rp) {
							if (!feasible_at(rho, rp, D_pat))
								continue;
							size_t dest = nq * T1_size + rp;
							if (ep >= 0) {
								// Use stub for edge priority
								auto key = std::make_tuple(q * T1_size + rho, j, rp);
								auto it = stub_map.find(key);
								if (it != stub_map.end()) {
									size_t stub = it->second;
									// s → stub → dest (if not already added)
									auto& succs_s = pg.succs[s];
									if (std::find(succs_s.begin(), succs_s.end(), stub) == succs_s.end())
										succs_s.push_back(stub);
									auto& succs_stub = pg.succs[stub];
									if (std::find(succs_stub.begin(), succs_stub.end(), dest) == succs_stub.end())
										succs_stub.push_back(dest);
									continue;
								}
							}
							// Direct transition
							auto& sv = pg.succs[s];
							if (std::find(sv.begin(), sv.end(), dest) == sv.end())
								sv.push_back(dest);
						}
					}
				}
			} else {
				// Env (player 0): rho unchanged (memory updates on
				// sys moves).  Env observes (but does not control)
				// output APs, and its edges are filtered by the
				// same T3 feasibility the sys edges use, since a
				// guard's data content is player-independent.
				for (size_t j = 0; j < G.trans[q].size(); ++j) {
					const auto& [guard, nq, ec] = G.trans[q][j];
					// Only edges whose D-content is
					// feasible from rho exist for the real
					// environment.
					if (!env_edge_reachable(rho, labels[q][j]))
						continue;
					int ep = G.edge_priority[q][j];
					size_t dest = nq * T1_size + rho;
					if (ep >= 0) {
						auto key = std::make_tuple(q * T1_size + rho, j, rho);
						auto it = stub_map.find(key);
						if (it != stub_map.end()) {
							size_t stub = it->second;
							auto& ss = pg.succs[s];
							if (std::find(ss.begin(), ss.end(), stub) == ss.end())
								ss.push_back(stub);
							auto& st = pg.succs[stub];
							if (std::find(st.begin(), st.end(), dest) == st.end())
								st.push_back(dest);
							continue;
						}
					}
					auto& sv = pg.succs[s];
					if (std::find(sv.begin(), sv.end(), dest) == sv.end())
						sv.push_back(dest);
				}
			}
		}
	}
	return r.with_value(std::move(pg));
}

// ── Zielonka parity game solver ───────────────────────────────────────────
// Convention: ODD priorities favor player 1 (sys = controller = "wins").
// Returns: set of state indices where player 1 wins.

namespace zielonka_impl {

/// @brief Zielonka's algorithm on one product game. The predecessor lists
/// are built once, a subgame is the set of states marked in `in`, and an
/// attractor counts, for each state of the opponent it reaches, the moves
/// that do not lead into it yet: a step costs the states and the edges of
/// its subgame, not those of the whole game.
struct solver {
	const product_game& pg;
	/// preds[v]: the states with an edge to v.
	std::vector<std::vector<size_t>> preds;
	/// The subgame being solved.
	std::vector<char> in;
	/// The states of an attractor or of a winning region while a step reads
	/// them; clear between steps.
	std::vector<char> mark;
	/// For an attractor: the moves of a state of the opponent that do not
	/// lead into it yet, valid where `seen` holds `epoch`.
	std::vector<size_t> deg, seen;
	size_t epoch = 0;
	/// The edges and states the solver has read, for a test of its work.
	size_t work = 0;

	explicit solver(const product_game& g)
		: pg(g), preds(g.n_states), in(g.n_states, 1), mark(g.n_states, 0),
		deg(g.n_states, 0), seen(g.n_states, 0)
	{
		for (size_t u = 0; u < g.n_states; ++u)
			for (size_t v : g.succs[u]) preds[v].push_back(u);
	}

	/// The successors of @p u in the subgame.
	size_t successors_in(size_t u) {
		size_t d = 0;
		for (size_t v : pg.succs[u]) {
			++work;
			if (in[v]) ++d;
		}
		return d;
	}

	/// @brief The attractor of @p target for player @p p in the subgame:
	/// the states from which @p p can force a visit to @p target. Marked in
	/// `mark` on return, for the caller to clear.
	std::vector<size_t> attractor(int p, const std::vector<size_t>& target) {
		++epoch;
		std::vector<size_t> attr;
		for (size_t v : target)
			if (!mark[v]) {
				mark[v] = 1;
				attr.push_back(v);
			}
		for (size_t i = 0; i < attr.size(); ++i)
			for (size_t u : preds[attr[i]]) {
				++work;
				if (!in[u] || mark[u]) continue;
				if (pg.player[u] != p) {
					// the opponent is attracted once every move is
					if (seen[u] != epoch) {
						seen[u] = epoch;
						deg[u] = successors_in(u);
					}
					if (--deg[u] > 0) continue;
				}
				mark[u] = 1;
				attr.push_back(u);
			}
		return attr;
	}

	/// The states of the subgame @p V that are not marked.
	std::vector<size_t> unmarked(const std::vector<size_t>& V) {
		std::vector<size_t> out;
		for (size_t u : V) {
			++work;
			if (!mark[u]) out.push_back(u);
		}
		return out;
	}

	/// Leaves the states of @p X out of the subgame, and clears their marks.
	void remove(const std::vector<size_t>& X) {
		for (size_t u : X) {
			mark[u] = 0;
			in[u] = 0;
		}
	}

	/// Takes the states of @p X back into the subgame.
	void restore(const std::vector<size_t>& X) {
		for (size_t u : X) in[u] = 1;
	}

	/// One pending call of the Zielonka recursion, see `solve`.
	struct frame {
		/// The subgame of the call; empty while a sub-game of it is solved
		/// (it is the sub-game plus `removed` again once that returns).
		std::vector<size_t> V;
		/// 0 until the first sub-game is solved, 1 until the second is.
		int stage = 0;
		/// The player the top priority favors: 0 = env, 1 = sys.
		int beneficiary = 0;
		/// The attractor removed for the sub-game being solved (X, then Y).
		std::vector<size_t> removed;
	};

	/// @brief Zielonka recursion on the subgame @p V0, the states marked in
	/// `in`; returns the states of @p V0 that player 1 wins. Dead ends are
	/// decided by the caller, not here (see the NOTE in the body).
	///
	/// The recursion runs on an explicit stack of frames, not on the call
	/// stack: its depth is bounded by the number of states (a level drops
	/// only the states of its top priority), so a large game overflows the
	/// thread's stack. A call hands its result to its caller in `ret`. It
	/// also hands the states of its subgame back in `sub`, so that a frame
	/// need not keep its own copy while a deeper call runs: the copies
	/// would take memory quadratic in the depth.
	std::vector<size_t> solve(std::vector<size_t> V0) {
		// NOTE on dead ends: they are decided ONCE, BEFORE this recursion,
		// in `win_player1`'s textbook preprocessing — deliberately NOT here.
		// Inside the recursion "no successor in V" is not the same
		// statement as "cannot move": the sub-games Zielonka builds are
		// traps for one player only, so the OTHER player may still have
		// moves that leave V, and declaring it stuck would be wrong.  The
		// game handed to the top-level solve call has no dead ends at all.

		std::vector<frame> stack(1);
		stack.back().V = std::move(V0);
		std::vector<size_t> ret, sub;
		while (!stack.empty()) {
			// a push_back below moves the frames: use `f` only before it
			frame& f = stack.back();
			if (f.stage == 0) {
				int c_max = -1;
				for (size_t u : f.V) c_max = std::max(c_max, pg.priority[u]);
				if (c_max < 0) {
					ret.clear();
					sub = std::move(f.V);
					stack.pop_back();
					continue;
				}
				std::vector<size_t> A;
				for (size_t u : f.V) if (pg.priority[u] == c_max) A.push_back(u);
				work += f.V.size();

				f.beneficiary = c_max % 2; // 0=even→env wins, 1=odd→sys wins
				f.removed = attractor(f.beneficiary, A);
				// Sub-game on V \ X
				std::vector<size_t> V2 = unmarked(f.V);
				remove(f.removed);
				f.V = {};
				f.stage = 1;
				stack.emplace_back();
				stack.back().V = std::move(V2);
			} else if (f.stage == 1) {
				const int beneficiary = f.beneficiary;
				const auto& W1p = ret;
				std::vector<size_t> V2 = std::move(sub);
				restore(f.removed);

				// L: what the opponent, player 1-b, wins in the sub-game
				for (size_t u : W1p) mark[u] = 1;
				std::vector<size_t> L;
				for (size_t u : V2)
					if ((mark[u] != 0) == (beneficiary == 0)) L.push_back(u);
				for (size_t u : W1p) mark[u] = 0;
				work += V2.size();
				// V again: the sub-game and the attractor taken from it
				f.V = std::move(V2);
				f.V.insert(f.V.end(), f.removed.begin(), f.removed.end());
				// the beneficiary wins everywhere in V
				if (L.empty()) {
					if (beneficiary == 1) ret = f.V;
					else ret.clear();
					sub = std::move(f.V);
					stack.pop_back();
					continue;
				}

				// Standard Zielonka: the opponent wins on Y — the states
				// from which it can force the play into L — plus whatever
				// it wins in the remaining sub-game V \ Y.  The beneficiary
				// keeps only its own share of that sub-game.
				f.removed = attractor(1 - beneficiary, L);
				std::vector<size_t> V3 = unmarked(f.V);
				remove(f.removed);
				f.V = {};
				f.stage = 2;
				stack.emplace_back();
				stack.back().V = std::move(V3);
			} else {
				restore(f.removed);
				// `ret` is what the beneficiary wins in V \ Y
				if (f.beneficiary == 0)
					ret.insert(ret.end(), f.removed.begin(), f.removed.end());
				f.V = std::move(sub);
				f.V.insert(f.V.end(), f.removed.begin(), f.removed.end());
				sub = std::move(f.V);
				stack.pop_back();
			}
		}
		return ret;
	}

	/// @brief The states where player 1 wins, the dead ends decided first
	/// (see zielonka_win_player1).
	std::set<size_t> win_player1() {
		std::vector<size_t> V(pg.n_states);
		std::iota(V.begin(), V.end(), size_t{ 0 });
		std::vector<size_t> W1acc;   // env dead ends and sys's attractor
		auto leave_out = [&](const std::vector<size_t>& X) {
			remove(X);
			work += V.size();
			std::erase_if(V, [&](size_t u) { return !in[u]; });
		};
		for (;;) {
			std::vector<size_t> d_sys, d_env;
			for (size_t u : V)
				if (successors_in(u) == 0)
					(pg.player[u] == 1 ? d_sys : d_env).push_back(u);
			if (d_sys.empty() && d_env.empty()) break;
			if (!d_sys.empty()) {
				// Sys stuck: env wins the attractor.  (Not accumulated:
				// only W1 is returned.)  The env dead ends wait for the
				// next round.
				leave_out(attractor(0, d_sys));
				continue;
			}
			const auto won = attractor(1, d_env);
			W1acc.insert(W1acc.end(), won.begin(), won.end());
			leave_out(won);
		}
		const auto W1 = solve(std::move(V));
		std::set<size_t> out(W1acc.begin(), W1acc.end());
		out.insert(W1.begin(), W1.end());
		return out;
	}
};

} // namespace zielonka_impl

/**
 * @brief Returns the set of states where player 1 (sys) wins.
 *
 * TEXTBOOK dead-end semantics.  Parity-game
 * semantics say the player who cannot move LOSES the finite play, while
 * `solve` scores every state by its priority's parity — so dead ends are
 * decided here, BEFORE the parity recursion, the standard way:
 *
 *   while the subgame has dead ends:
 *     a dead end is lost for its owner; award it to the opponent TOGETHER
 *     WITH the opponent's attractor of it, and remove that attractor from
 *     the subgame, the sys dead ends first;
 *   then run Zielonka on the residual subgame, which has none.
 *
 * An attractor takes every state all of whose moves lead into it, so its
 * removal makes no new dead end: the loop ends after the sys and the env
 * dead ends.  Every state the attractors removed carries exactly one of
 * two facts: the winner can force the play into the dead-end set
 * (∃-rule), or the loser cannot avoid it (∀-rule).  A state remaining in
 * the residual keeps at least one in-subgame successor by the same rules,
 * so `solve`'s internal restriction to V creates no fresh dead ends.
 *
 * Each step costs the states and the edges of its subgame
 * (zielonka_impl::solver).
 * @param pg Product game to solve.
 * @return Indices of the product states won by player 1.
 */
inline std::set<size_t> zielonka_win_player1(const product_game& pg) {
	return zielonka_impl::solver(pg).win_player1();
}

// ── Main Algorithm D entry point ──────────────────────────────────────────

/**
 * @brief Decide realizability via Algorithm D: synthesis game, product with
 * T_1, Zielonka from the one initial state.
 *
 * PRECONDITION: output-only qlt atoms. Nothing below guards this --
 * input atoms would silently produce garbage (the env branch never models
 * input choice). Callers must check atom_has_any_input first, as both
 * current callers (qlt_try_propositional_synthesis and, through
 * solve_algorithm_d_full, qlt_semantic_pwr_optimal) do.
 * Returns REALIZABLE/UNREALIZABLE via Algorithm D, or an error result when
 * the ltlsynt subprocess gave no verdict -- that case is undecided, not
 * UNREALIZABLE, and the caller must not read it as one.
 * @param phi_star propositional LTL with D_0,...,D_{K-1} as output
 * propositions.
 * @param T1_size |T_1|.
 * @param T3 enumerated 3-types.
 * @param type_A D_pattern bitmask for each T3 type.
 * @param K number of D propositions.
 * @param init_rho the fixed initial memory type -- pass
 *   initial_memory(constants), which returns the fixed t = 0 memory type
 *   (LG-12: see the convention block at initial_memory).
 * @return `true` iff player 1 wins from (G.init, init_rho); `false` for an
 * empty formula, an empty T_1 or an empty game; an error result when
 * ltlsynt gave no verdict.
 */
inline result<bool> solve_algorithm_d(
	const std::string& phi_star,
	size_t T1_size,
	const std::vector<omcat::qlt_type3>& T3,
	const std::vector<int>& type_A,
	int K,
	int_t init_rho)
{
	result<bool> r;
	if (phi_star.empty() || T1_size == 0) { return r.with_value(false); }

	// Build list of D propositions as output
	std::vector<std::string> D_outs;
	for (int i = 0; i < K; ++i) D_outs.push_back("d_" + std::to_string(i));

	// Get synthesis parity game for φ*(D_i)
	TAU_TRY(auto G, call_ltlsynt_game(phi_star, {}, D_outs));
	if (G.num_states == 0) { return r.with_value(false); }

	// Build product game (G × T_1). A refused construction (too many
	// APs) is not an UNREALIZABLE verdict.
	TAU_TRY(auto pg, build_product_game(G, T1_size, T3, type_A, K, init_rho));

	// Solve parity game with Zielonka
	auto W1 = zielonka_win_player1(pg);

	// REALIZABLE iff player 1 wins from the ONE initial state
	// (G.init, init_rho) — convention (F), see initial_memory.
	return r.with_value(W1.count(pg.init) != 0);
}

// ── Extended Algorithm D: returns winning region for semantic PWR ──────────

/// @brief Extended Algorithm D result: verdict plus the winning region and
/// the games it was computed on (consumed by semantic PWR).
struct alg_d_result {
	/// Player 1 wins from the initial product state.
	bool realizable = false;
	std::set<size_t> winning_region; // W1 state indices in product game
	/// The product game the region is computed on.
	struct product_game product_game;
	/// The synthesis game from ltlsynt.
	struct synth_game synth_game;
	/// |T_1|, as passed in.
	size_t T1_size = 0;
	int K = 0;                        // number of D propositions
	// The FIXED initial memory type (LG-12 convention (F), equal to the
	// initial_memory() argument) when realizable; -1 if unrealizable.
	// Consistent with product_game.init by construction:
	// product_game.init == synth_game.init * T1_size + init_rho.
	int_t init_rho = -1;
};

/**
 * @brief Same as `solve_algorithm_d`, but returns the winning region and
 * the games for semantic PWR.
 *
 * PRECONDITION: output-only qlt atoms; see solve_algorithm_d above.
 * An error result means the ltlsynt subprocess gave no verdict (undecided,
 * not unrealizable); see solve_algorithm_d above.
 * @param phi_star propositional LTL with D_0,...,D_{K-1} as output
 * propositions.
 * @param T1_size |T_1|.
 * @param T3 enumerated 3-types.
 * @param type_A D_pattern bitmask for each T3 type.
 * @param K number of D propositions.
 * @param init_rho the fixed initial memory type -- pass
 * initial_memory(constants).
 * @return The result; `init_rho` stays -1 when unrealizable.
 */
inline result<alg_d_result> solve_algorithm_d_full(
	const std::string& phi_star,
	size_t T1_size,
	const std::vector<omcat::qlt_type3>& T3,
	const std::vector<int>& type_A,
	int K,
	int_t init_rho)
{
	result<alg_d_result> r;
	alg_d_result result;
	result.T1_size = T1_size;
	result.K = K;

	if (phi_star.empty() || T1_size == 0) { return r.with_value(std::move(result)); }

	std::vector<std::string> D_outs;
	for (int i = 0; i < K; ++i) D_outs.push_back("d_" + std::to_string(i));

	TAU_TRY(result.synth_game, call_ltlsynt_game(phi_star, {}, D_outs));
	if (result.synth_game.num_states == 0) { return r.with_value(std::move(result)); }

	TAU_TRY(result.product_game, build_product_game(
		result.synth_game, T1_size, T3, type_A, K, init_rho));

	result.winning_region = zielonka_win_player1(result.product_game);

	// LG-12: one initial state — (synth_game.init, init_rho) — not ∃ρ₀.
	// init_rho stays -1 when unrealizable (pinned by SPWR-A-02).
	if (result.winning_region.count(result.product_game.init)) {
		result.realizable = true;
		result.init_rho = init_rho;
	}
	return r.with_value(std::move(result));
}

} // namespace idni::tau_lang::alg_d

#endif // __IDNI__TAU__ALGORITHM_D_GAME_H__
