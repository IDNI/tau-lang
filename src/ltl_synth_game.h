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
std::optional<bool> acceptance_holds(const std::string& cond,
	uint64_t inf);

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
std::optional<std::vector<int>> parity_priorities(
	const std::string& cond, int n);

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
result<synth_game> parse_synth_game_hoa(const std::string& hoa_text);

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
