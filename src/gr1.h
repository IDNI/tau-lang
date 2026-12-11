// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file gr1.h
 * @brief GR(1) games over the data, decided with tau's own fixpoints.
 *
 * The engine iterates backward steps over windows of the streams (see
 * `controllable_pre` in satisfiability.tmpl.h), each in one of three
 * quantifier modes.
 */

#ifndef __IDNI__TAU__GR1_H__
#define __IDNI__TAU__GR1_H__

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "tau_tree.h"
#include "tau_diagnostics.h"

namespace idni::tau_lang {

/**
 * @brief Who moves in a backward step, and how the next step's streams are
 * quantified.
 */
enum class pre_mode : uint8_t {
	system,        ///< all next inputs, then some next outputs
	environment,   ///< some next inputs, then all next outputs
	single_player  ///< some next inputs and outputs
};

/// Which of the two dual fixpoints of the game is computed.
enum class gr1_pattern : uint8_t {
	nu_mu_nu,  ///< the system's winning region
	mu_nu_mu   ///< the environment's, its complement
};

/// A body that holds at every step from its start on.
struct gr1_clause {
	tref body;        ///< an always body over the window at t
	int_t start = 0;  ///< the first step it applies at
};

/**
 * @brief A specification read as a GR(1) game: a safety part, assumptions
 * the environment owes infinitely often and guarantees the system owes
 * infinitely often, with the past the guarantees need kept in monitors.
 */
template <NodeType node>
struct gr1_shape {
	/// The user's always part first, then one per monitor update.
	std::vector<gr1_clause> clauses;
	/// The conjunction of the clause bodies.
	tref safety = nullptr;
	/// a_i; empty: none.
	trefs assumptions;
	/// g_j; empty: the one guarantee T.
	trefs guarantees;
	/// The literals at fixed steps, the monitors' pins among them (T: none).
	tref initial = nullptr;
	/// The `_g…` streams added, as io variables at t.
	trefs monitors;
	/// The io variables of the window, as at t.
	trefs io_vars;
	/// The formula was !(A -> G).
	bool negated = false;
	/// The user's always part or a user literal at a fixed step is a
	/// clause of the game, not held in a monitor.
	bool user_safety = false;
};

/// The stages of a solved game, kept for the strategy.
template <NodeType node>
struct gr1_stages {
	/// The winning region, the outermost fixpoint.
	tref win = nullptr;
	/// y[j][s]: the middle stages for guarantee j; y[j][0] = F.
	std::vector<std::vector<tref>> y;
	/// x[j][s][i]: the innermost layer at stage s for assumption i.
	std::vector<std::vector<std::vector<tref>>> x;
};

template <NodeType node>
struct gr1_solution {
	gr1_stages<node> stages;
	/// The step whose window the stage formulas read.
	int_t time_point = 0;
	/// Outer iterations.
	int_t rounds = 0;
	/// The regions of the steps before the anchor, from the start on.
	std::vector<tref> prefix;
	/// The step whose window enters stages.win.
	int_t anchor = 0;
	/// The start of the run reaches stages.win.
	bool wins = false;
};

/**
 * @brief Read @p fm as a GR(1) game.
 * @return nullopt when @p fm has a shape the engine does not take; an
 * error for an internal failure only.
 */
template <NodeType node>
result<std::optional<gr1_shape<node>>> recognize_gr1(tref fm);

/**
 * @brief Solve the game of @p shape over the window at @p time_point.
 * @return The stages of the last outer round; an error past
 * gr1-auto-max-steps under gr1-route auto, or on an undecided implication.
 * The user's time and memory limits end the command (check_limits).
 */
template <NodeType node>
result<gr1_solution<node>> solve_gr1(const gr1_shape<node>& shape,
	const auto& initials, int_t time_point,
	gr1_pattern pattern = gr1_pattern::nu_mu_nu,
	pre_mode mode = pre_mode::system);

/**
 * @brief The regions of the steps from @p start_time to @p anchor - 1, each
 * the states at its step from which the system reaches @p region at
 * @p anchor.
 * @return nullopt when the start is lost.
 */
template <NodeType node>
result<std::optional<std::vector<tref>>> run_regions(tref region,
	const gr1_shape<node>& shape, int_t anchor, int_t start_time);

/// A solved game with the shape it was solved for.
template <NodeType node>
struct gr1_game {
	std::shared_ptr<const gr1_solution<node>> solution;
	gr1_shape<node> shape;
	/// The step the run starts at.
	int_t start = 0;
};

/**
 * @brief Read @p fm as a GR(1) game and solve it from @p start_time. With
 * @p negations, a formula with no input whose negation is a GR(1) shape is
 * solved as that shape's dual game for one player (`negated`), whose win
 * is a trace satisfying @p fm; such a solution has no strategy to play.
 * @return nullopt when @p fm is no GR(1) shape.
 */
template <NodeType node>
result<std::optional<gr1_game<node>>> solve_gr1_spec(tref fm,
	int_t start_time, bool negations = false);

/// The rank of a window in a solved game: what the strategy does next.
struct gr1_rank {
	/// The guarantee pursued.
	size_t j = 0;
	/// The least middle stage holding the window (0 at a goal).
	size_t s = 0;
	/// The innermost layer, when the window waits for assumption i.
	std::optional<size_t> i;
	/// The window meets g_j and can stay in the winning region.
	bool at_goal = false;
};

/**
 * @brief @p region, a region over the window at @p time_point, read at the
 * window ending at @p t with the values of @p memory; with @p open_now the
 * outputs of step @p t stay open.
 */
template <NodeType node>
result<tref> gr1_region_at(tref region, const gr1_shape<node>& shape,
	int_t time_point, int_t t, const subtree_map<node, tref>& memory, bool open_now);

/**
 * @brief The rank of the window of the run ending at @p t, for guarantee
 * @p j; an error when the window is outside the winning region. The
 * backward steps of the stages go to @p pre_cache, when given, for the
 * next steps of the run.
 */
template <NodeType node>
result<gr1_rank> gr1_rank_of(const gr1_solution<node>& sol,
	const gr1_shape<node>& shape, size_t j, const subtree_map<node, tref>& memory,
	int_t t, subtree_map<node, tref>* pre_cache = nullptr);

/// The region the next window must enter, by @p rank.
template <NodeType node>
result<tref> gr1_next_target(const gr1_solution<node>& sol,
	const gr1_rank& rank);

/**
 * @brief The counter-strategy of the environment's solved game @p env, one
 * line per stage: the next inputs that keep the play there whatever the
 * outputs.
 */
template <NodeType node>
result<std::string> gr1_counter_strategy_text(const gr1_solution<node>& env,
	const gr1_shape<node>& shape);

/**
 * @brief Decide the realizability of @p fm with the GR(1) engine.
 * @return nullopt when gr1-route is off or @p fm is no GR(1) shape.
 */
template <NodeType node>
result<std::optional<bool>> decide_gr1(tref fm, int_t start_time,
	bool output);

} // namespace idni::tau_lang

#endif // __IDNI__TAU__GR1_H__
