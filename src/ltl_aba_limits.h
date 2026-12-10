// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ltl_aba_limits.h
 * @brief Runtime limits of the LTL(ABA) synthesis game machinery that the
 * game headers (algorithm_d_game.h) need before ltl_aba.h is complete.
 *
 * Every limit here is a runtime parameter by policy (CLI flag, REPL `set`,
 * `api::set_*`), never a header constant; ltl_aba.h documents the surface.
 * Each one is read through its accessor.
 */

#ifndef __IDNI__TAU__LTL_ABA_LIMITS_H__
#define __IDNI__TAU__LTL_ABA_LIMITS_H__

#include "logging.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <optional>
#include <set>
#include <string>

namespace idni::tau_lang {

/**
 * @brief No effect, kept so that a script that sets it still runs: a
 * garbled state count of an `ltlsynt` HOA is one above the length of its
 * text (hoa_scan::scan), and no number decides whether a HOA is read.
 *
 * Runtime parameter (`--ltl-hoa-max-states`, REPL
 * `set ltl-hoa-max-states`, `api::set_ltl_hoa_max_states`). Default 2^22.
 * Read through @ref ltl_hoa_max_states.
 */
inline size_t ltl_hoa_max_states_param = size_t(1) << 22;

/**
 * @brief Cap on the states, and on the covers of one state, of the tableau
 * of a CTL* `E` asked at several steps; past it the witness paths share one
 * set of directions and an unrealizable verdict is undecided.
 *
 * Runtime parameter by policy (`--ltl-ctl-star-tableau-max-states`, REPL
 * `set ltl-ctl-star-tableau-max-states`,
 * `api::set_ltl_ctl_star_tableau_max_states`); 0 = unlimited. Default 64.
 * Read through @ref ltl_ctl_star_tableau_max_states.
 */
inline size_t ltl_ctl_star_tableau_max_states_param = 64;

/**
 * @brief Cap on the DNF cubes a HOA guard label may expand into in the
 * Algorithm D product game; a guard beyond it is refused (no verdict).
 *
 * Runtime parameter by policy (`--ltl-guard-max-cubes`, REPL
 * `set ltl-guard-max-cubes`, `api::set_ltl_guard_max_cubes`); 0 = unlimited.
 * Default 512. Read through @ref ltl_guard_max_cubes.
 */
inline size_t ltl_guard_max_cubes_param = 512;

/**
 * @brief Cap on the ABA-oracle refinement rounds of `is_ltl_aba_realizable`:
 * each round blocks one infeasible strategy edge and re-runs `ltlsynt`. On
 * the cap the verdict is UNKNOWN (an error), never a false answer.
 *
 * Runtime parameter by policy (`--ltl-refinement-rounds`, REPL
 * `set ltl-refinement-rounds`, `api::set_ltl_max_refinement_rounds`);
 * 0 = unlimited. Default 64. Read through @ref ltl_max_refinement_rounds.
 */
inline size_t ltl_max_refinement_rounds_param = 64;

/**
 * @brief Cap on the rounds of one data fixpoint: the check of a strategy
 * against the data (`strategy_wins_on_data`) and each fixpoint of a data
 * game over formulas. On the cap the verdict is UNKNOWN.
 *
 * Runtime parameter by policy (`--ltl-data-fixpoint-rounds`, REPL
 * `set ltl-data-fixpoint-rounds`, `api::set_ltl_data_fixpoint_rounds`). At
 * most @ref ltl_data_fixpoint_rounds_hard, and 0 means that bound: a fixpoint
 * over formulas need not converge. Default 64. Read through
 * @ref ltl_data_fixpoint_rounds.
 */
inline size_t ltl_data_fixpoint_rounds_param = 64;

/// Hard bound on @ref ltl_data_fixpoint_rounds_param.
inline constexpr size_t ltl_data_fixpoint_rounds_hard = 4096;

/**
 * @brief Steps of the run that checks a realizable verdict of the LTL
 * pipeline (ltl_self_check): a clause the run violates, a run that stops
 * before its last step, or a program that cannot be built turns the verdict
 * into an internal error.
 *
 * Runtime parameter by policy (`--ltl-self-check-steps`, REPL
 * `set ltl-self-check-steps`, `api::set_ltl_self_check_steps`); 0 = no
 * check. Default 64. Read through @ref ltl_self_check_steps.
 */
inline size_t ltl_self_check_steps_param = 64;

/**
 * @brief Decide a conjunction whose parts share no output part by part,
 * and run each part with its own data-game strategy.
 *
 * Runtime parameter by policy (`--ltl-compositional`, REPL
 * `set ltl-compositional`, `api::set_ltl_compositional`). Off by default.
 */
inline bool ltl_compositional_param = false;

/**
 * @brief Warn after a realizability check where a run of the specification
 * reaches an operation without an exact value: a division or remainder by
 * 0, and under bv widening a subtraction below 0 or a shift by a variable
 * amount that pushes bits out (api::add_overflow_warnings, README
 * "Overflow warnings").
 *
 * Runtime parameter by policy (`--overflow-warnings`, REPL
 * `set overflow-warnings`). On by default.
 */
inline bool overflow_warnings_param = true;

/// The most operations of one specification the overflow warnings check;
/// each costs a satisfiability and a realizability question.
inline constexpr size_t overflow_warnings_max = 8;

/**
 * @brief Cap on the strategy paths the window oracle examines per check
 * (`window_infeasible_paths`); a hit cap yields UNKNOWN, never a verdict.
 *
 * Runtime parameter by policy (`--ltl-window-max-paths`, REPL
 * `set ltl-window-max-paths`, `api::set_ltl_window_max_paths`); 0 = unlimited.
 * Default 4096. Read through @ref ltl_window_max_paths.
 */
inline size_t ltl_window_max_paths_param = 4096;

/**
 * @brief Seconds the data game may spend on regions that keep their
 * quantifiers (formula_regions::closed_type), all their questions together,
 * each taking at most a quarter of it; past either that attempt is
 * undecided, and the game with it.
 *
 * Runtime parameter by policy (`--ltl-closed-regions-timeout`, REPL
 * `set ltl-closed-regions-timeout`, `api::set_ltl_closed_regions_timeout`);
 * 0 skips the attempt. Default 20. Read through
 * @ref ltl_closed_regions_timeout.
 */
inline size_t ltl_closed_regions_timeout_param = 20;

/**
 * @brief Most nodes live at once in the BDD of a data game over codes
 * (`code_regions`); a full table makes the game undecided, never a verdict.
 * A product of two bitvector streams wider than 4 bits needs millions of
 * nodes; 2^23 nodes and their tables take about 1 GB.
 *
 * Runtime parameter by policy (`--ltl-data-game-max-nodes`, REPL
 * `set ltl-data-game-max-nodes`, `api::set_ltl_data_game_max_nodes`);
 * 0 = unlimited. Default 2^23. Read through @ref ltl_data_game_max_nodes.
 */
inline size_t ltl_data_game_max_nodes_param = size_t{1} << 23;

/**
 * @brief Most entries of the operation memo of a data game's BDD; the memo
 * is emptied when it reaches the cap, which costs recomputation only.
 *
 * Runtime parameter by policy (`--ltl-data-game-max-memo`, REPL
 * `set ltl-data-game-max-memo`, `api::set_ltl_data_game_max_memo`);
 * 0 = unlimited. Default 2^25. Read through @ref ltl_data_game_max_memo.
 */
inline size_t ltl_data_game_max_memo_param = size_t{1} << 25;

/**
 * @brief Most value combinations the data game tabulates for one comparison
 * its circuits do not encode (`tabulate`); past it the comparison has no
 * code, and the game falls back to formula regions or is undecided.
 *
 * Runtime parameter by policy (`--ltl-data-game-max-combinations`, REPL
 * `set ltl-data-game-max-combinations`,
 * `api::set_ltl_data_game_max_combinations`); 0 = unlimited. Default 4096.
 * Read through @ref ltl_data_game_max_combinations.
 */
inline size_t ltl_data_game_max_combinations_param = 4096;

/**
 * @brief Most observation props whose impossible joint values the skeleton
 * assumes away (`assume_observation_consistency`, 3^n feasibility checks);
 * beyond it nothing is assumed, which leaves the environment moves no data
 * produces.
 *
 * Runtime parameter by policy (`--ltl-max-observations`, REPL
 * `set ltl-max-observations`, `api::set_ltl_max_observations`). At most
 * @ref ltl_max_observations_hard, and 0 means that bound. Default 8. Read
 * through @ref ltl_max_observations.
 */
inline size_t ltl_max_observations_param = 8;

/// Hard bound on @ref ltl_max_observations_param: the masks of the
/// observations are `size_t` bit sets, and 3^30 checks is hopeless anyway.
inline constexpr size_t ltl_max_observations_hard = 30;

/// The bounds of the Mealy view a data-game strategy is played through
/// (`code_strategy::build_mealy`); past either the moves are played directly,
/// and 0 builds no view. Set via the options `ltl-mealy-max-states` and
/// `ltl-mealy-max-edges` (`--ltl-mealy-max-states`, `set ltl-mealy-max-states`,
/// `TAU_LTL_MEALY_MAX_STATES`, and the same for the edges) or
/// `api::set_ltl_mealy_max_states` / `api::set_ltl_mealy_max_edges`
/// (defaults 4096 and 65536).
inline size_t data_game_mealy_max_states = 4096;
/// @copydoc data_game_mealy_max_states
inline size_t data_game_mealy_max_edges = size_t{1} << 16;

/// The most edges of a Mealy view `tau gen` / `tau compile` carries as a
/// table: past a few hundred edges the C++ compiler takes longer over the
/// table than over the program that solves the spec as it runs. 0 carries
/// none. Set via the option `compile-max-table-edges`
/// (`--compile-max-table-edges`, `set compile-max-table-edges`,
/// `TAU_COMPILE_MAX_TABLE_EDGES`) or `api::set_compile_max_table_edges`
/// (default 400).
inline size_t compile_max_table_edges = 400;

/// Seconds the cmake build `tau compile` runs may take before it is stopped
/// and the compile fails. 0 waits for it without bound. Set via
/// `--compile-build-timeout`, REPL `compile-build-timeout` or
/// `api::set_compile_build_timeout` (default 3600).
inline size_t compile_build_timeout = 3600;

/**
 * @brief Most atomic propositions of the product game of Algorithm D
 * (`ltl-alg D` and the qlt semantic revision), whose assignments are
 * enumerated as `1 << n`; a larger game answers UNKNOWN.
 *
 * Runtime parameter by policy (`--ltl-max-game-aps`, REPL
 * `set ltl-max-game-aps`, `api::set_ltl_max_game_aps`). Default 30, which
 * is also the most: a signed shift is undefined at 31, and 0 reads 30.
 * Read through @ref ltl_max_game_aps.
 */
inline size_t ltl_max_game_aps_param = 30;

/**
 * @brief Wall-clock cap, in seconds, on each synthesis request; 0 disables
 * the watchdog. The constructions a request asks `ltlsynt` for and the tools
 * that check a strategy share it, each tool getting the time left, so one
 * verdict takes at most this long; so does the `ltlfilt` tautology check.
 *
 * Runtime parameter by policy (`--ltl-timeout`, REPL `set ltl-timeout`,
 * `api::set_ltl_timeout_sec`). Default @ref ltl_timeout_sec_default, at most
 * @ref ltl_timeout_sec_max: the setter and the option clamp a larger value.
 * Read through @ref ltl_timeout_sec.
 */
inline constexpr size_t ltl_timeout_sec_default = 60;
/// @copydoc ltl_timeout_sec_default
inline size_t ltl_timeout_sec_param = ltl_timeout_sec_default;

/// Largest accepted `ltl_timeout_sec_param`: one day.
inline constexpr size_t ltl_timeout_sec_max = 86400;

/**
 * @brief Synthesis algorithm override for the omcat (qlt) encodings:
 * `"A"`, `"B"` or `"D"`, or `"auto"` for the default routing.
 *
 * Runtime parameter by policy (`--ltl-alg`, REPL `set ltl-alg`,
 * `api::set_ltl_algorithm`). Default `auto`; the empty string reads as
 * `auto` too. Read through @ref ltl_algorithm_choice.
 */
inline std::string ltl_algorithm_param = "auto";

/**
 * @brief Free-variable cap of the per-variable omcat quantifier-elimination
 * fast path in `aba_existential_feasible`; above it the joint solver decides.
 *
 * With at most two free variables the per-variable check is exact; values
 * above 2 re-enable a fast path that is NOT sound and exist only for
 * measurement, and 0 turns the fast path off. Runtime parameter by policy
 * (`--ltl-qe-max-vars`, REPL `set ltl-qe-max-vars`, `api::set_ltl_qe_max_vars`).
 * Default 2. Read through @ref ltl_qe_max_vars.
 */
inline size_t ltl_qe_max_vars_param = 2;

/// `ltl-witness`: on UNREALIZABLE, print the environment's winning
/// strategy (HOA) to stderr.
inline bool ltl_witness_param = false;

/// Set while `explain` asks for the environment counter-strategy: it is
/// computed into the report as with ltl-witness, without the stderr copy.
inline thread_local bool ltl_witness_into_report = false;

/// Set while a game whose loss decides nothing is played: the testers of a
/// past operator over a future operand owned by the system, which must
/// predict the inputs (is_ltl_aba_realizable, ltl_to_safety_formula_full).
/// No counter-strategy of it is shown, neither on stderr (ltl-witness) nor
/// in the report (`explain`), so that the one shown is the deciding game's.
inline thread_local bool ltl_witness_suppressed = false;

/// Sets ltl_witness_suppressed for its lifetime when @p on.
struct ltl_witness_suppressed_scope {
	bool outer = ltl_witness_suppressed;
	explicit ltl_witness_suppressed_scope(bool on) {
		ltl_witness_suppressed = outer || on;
	}
	~ltl_witness_suppressed_scope() { ltl_witness_suppressed = outer; }
	ltl_witness_suppressed_scope(const ltl_witness_suppressed_scope&)
		= delete;
	ltl_witness_suppressed_scope& operator=(
		const ltl_witness_suppressed_scope&) = delete;
};

/// `ltl-export-strategy`: `hoa` or `dot` prints the winning strategy to
/// stderr. Empty prints nothing.
inline std::string ltl_export_strategy_param;

/// `ltl-export-strategy-file`: a path that also receives the HOA strategy.
/// Empty writes no file.
inline std::string ltl_export_strategy_file_param;

/// `ltl-simplification`: the level of `ltlsynt --simplify=`. Empty keeps
/// the default of ltlsynt.
inline std::string ltl_simplification_param;

/// `ltl-synth-algo`: the construction of `ltlsynt --algo=` for a verdict.
/// The parity game of the data game tries it before acd, ps and ds. sd is
/// asked as acd (sd_not_asked_warning). Empty keeps the default of ltlsynt.
inline std::string ltl_synth_algo_param;

/// `ltl-decompose`: `ltlsynt --decompose=` for a verdict, yes or no. The
/// parity game is never decomposed. Empty keeps the default of ltlsynt.
inline std::string ltl_decompose_param;

/// `ltl-minimize-strategy`: merge the bisimilar states of each strategy
/// ltlsynt returns (minimize_strategy) before tau reads it.
inline bool ltl_minimize_strategy_param = false;

/// `ltl-verify-strategy`: check each strategy ltlsynt returns against the
/// formula it was asked (strategy_satisfies). One that does not satisfy it
/// is asked again with the other constructions of ltlsynt, and when none
/// does the answer is UNKNOWN. OFF by default: the check starts three more
/// tools per strategy. Turn it on where a wrong strategy is not acceptable:
/// for some formulas Spot 2.16 answers REALIZABLE with a strategy of its
/// default construction that does not satisfy the formula.
inline bool ltl_verify_strategy_param = false;

/**
 * @brief Most states a strategy of ltlsynt may keep, after the
 * minimisation of `ltl-minimize-strategy`.
 *
 * Above it the strategy is asked again with `--simplify=bwoa-sat`, and the
 * smaller is kept; a strategy still above it is used, with a warning. A
 * method choice: the verdict never depends on it. Runtime parameter by policy
 * (`--ltl-strategy-max-states`, REPL `set ltl-strategy-max-states`,
 * `api::set_ltl_strategy_max_states`); 0 = no bound. Read through
 * @ref ltl_strategy_max_states.
 */
inline size_t ltl_strategy_max_states_param = 0;

/**
 * @brief Widest bitvector whose later fixed step, compared with step t in a
 * formula with since or trigger, is split into its values.
 *
 * Such a comparison c(x[k]) becomes OR_v (x[k] = v && c(v)), one case per
 * value, so each bit doubles the cases. A wider one reads a held copy of
 * x[k] and, before step k, the value ahead, which delays its clause; over
 * infinite traces the verdict is the same either way, only the encoding
 * differs, and over finite traces a clause with since or trigger that reads
 * ahead is refused. Runtime
 * parameter by policy (`--ltl-fixed-step-split-max-bits`,
 * REPL `set ltl-fixed-step-split-max-bits`,
 * `api::set_ltl_fixed_step_split_max_bits`);
 * 0 = never split. Default 2: ltlsynt does not finish the game of a 3-bit
 * split in minutes.
 * Read through @ref ltl_fixed_step_split_max_bits.
 */
inline size_t ltl_fixed_step_split_max_bits_param = 2;

/// `ltl-semantics`: `infinite` (or empty) reads a temporal formula over
/// infinite traces, `finite` over the finite traces of LTLf, whose end the
/// system chooses. Read through @ref ltl_finite_semantics.
inline std::string ltl_semantics_param = "infinite";

/// `ltl-propositions`: what one proposition of the LTL skeleton stands for.
/// `atoms` gives each comparison over a stream its own proposition;
/// `subformulas` gives one to each data subformula, a largest subformula
/// without a temporal operator; `hybrid` gives one to a data subformula
/// none of whose comparisons, or their negations, another proposition
/// holds, and splits the others into their comparisons. Read
/// through @ref ltl_subformula_propositions and @ref ltl_hybrid_propositions.
inline std::string ltl_propositions_param = "hybrid";

/// `phi-delta-crosscheck`: compare the closed form of Φ_Δ against the
/// solver on matching shapes. It changes logging only, never a verdict.
inline bool phi_delta_crosscheck_param = false;


/**
 * @brief Effective `ltlsynt` watchdog in seconds (0 = disabled).
 * @return The timeout in seconds, in [0, @ref ltl_timeout_sec_max].
 */
inline int ltl_timeout_sec() {
	return (int) std::min(ltl_timeout_sec_param, ltl_timeout_sec_max);
}

/**
 * @brief The synthesis algorithm @p v names, upper-cased: `"A"`, `"B"`,
 * `"D"`, or `""` for `auto` and the empty string; nullopt for any other
 * word.
 *
 * Case-insensitive. The one list of accepted words: the option reads it to
 * refuse a typo, and @ref ltl_algorithm_choice to route.
 */
inline std::optional<std::string> ltl_algorithm_name(std::string v) {
	for (auto& c : v) c = (char) std::toupper((unsigned char) c);
	if (v.empty() || v == "AUTO") return std::string();
	if (v == "A" || v == "B" || v == "D") return v;
	return std::nullopt;
}

/**
 * @brief Effective synthesis algorithm choice: `"A"`, `"B"`, `"D"` or `""`
 * for the default routing.
 *
 * Anything other than A, B, D or auto (case-insensitive) is reported once
 * per value and thread and read as the default: a typo must not silently
 * disable every gate.
 * @return The upper-cased choice, or `""` for `auto`, empty or invalid.
 */
inline std::string ltl_algorithm_choice() {
	if (auto v = ltl_algorithm_name(ltl_algorithm_param)) return *v;
	static thread_local std::set<std::string> warned;
	if (warned.insert(ltl_algorithm_param).second) {
		TAU_LOG_WARNING << "[ltl_aba] synthesis algorithm \""
			<< ltl_algorithm_param << "\" is not recognised (only A, "
			"B, D and auto are); using the default routing";
	}
	return "";
}

/// Effective free-variable cap of the omcat QE fast path; 0 turns it off.
inline size_t ltl_qe_max_vars() { return ltl_qe_max_vars_param; }

/**
 * @brief Effective largest state count accepted from an `ltlsynt` HOA
 * strategy (0 = unlimited).
 */
inline size_t ltl_hoa_max_states() { return ltl_hoa_max_states_param; }

/**
 * @brief Effective cap on the tableau of a CTL* `E` asked at several steps
 * (0 = unlimited).
 */
inline size_t ltl_ctl_star_tableau_max_states() {
	return ltl_ctl_star_tableau_max_states_param;
}

/**
 * @brief Effective cap on the DNF cubes a HOA guard may expand into
 * (0 = unlimited).
 */
inline size_t ltl_guard_max_cubes() { return ltl_guard_max_cubes_param; }

/**
 * @brief Effective cap on the ABA-oracle refinement rounds of one
 * realizability check (0 = unlimited).
 */
inline size_t ltl_max_refinement_rounds() {
	return ltl_max_refinement_rounds_param;
}

/// The steps of the self-check of a realizable verdict (0 = no check).
inline size_t ltl_self_check_steps() { return ltl_self_check_steps_param; }

/// The bound on the states of a strategy (0 = no bound).
inline size_t ltl_strategy_max_states() {
	return ltl_strategy_max_states_param;
}

/// The most atomic propositions of an Algorithm D product game, 1 to 30.
inline int ltl_max_game_aps() {
	const size_t n = ltl_max_game_aps_param;
	return n == 0 || n > 30 ? 30 : (int) n;
}

/// The widest bitvector a fixed step is split for, at most 16 bits.
inline size_t ltl_fixed_step_split_max_bits() {
	return std::min<size_t>(ltl_fixed_step_split_max_bits_param, 16);
}

/// True when `ltl-semantics` asks for the finite traces of LTLf.
inline bool ltl_finite_semantics() { return ltl_semantics_param == "finite"; }

/// True when `ltl-propositions` gives a data subformula one proposition:
/// `subformulas` or `hybrid`.
inline bool ltl_subformula_propositions() {
	return ltl_propositions_param == "subformulas"
		|| ltl_propositions_param == "hybrid";
}

/// True when `ltl-propositions` keeps a data subformula whole only when no
/// other proposition holds one of its comparisons or their negations.
inline bool ltl_hybrid_propositions() {
	return ltl_propositions_param == "hybrid";
}

/// The LTL decisions running on this thread, each one an ltl_semantics_scope.
inline thread_local size_t ltl_decision_depth = 0;

/// True while the decision of the innermost ltl_semantics_scope reads
/// finite traces.
inline thread_local bool ltl_finite_decision = false;

/// True when a decision asked now reads finite traces. A check that runs
/// inside a decision (a strategy checked as a safety formula) reads
/// infinite traces, as it does under the default semantics.
inline bool ltl_finite_routing() {
	return ltl_finite_semantics() && ltl_decision_depth == 0;
}

/// The extent of one LTL decision: it reads finite traces when
/// ltl_finite_routing() holds at its start.
struct ltl_semantics_scope {
	bool saved = ltl_finite_decision;
	ltl_semantics_scope() {
		ltl_finite_decision = ltl_finite_routing();
		++ltl_decision_depth;
	}
	~ltl_semantics_scope() {
		--ltl_decision_depth;
		ltl_finite_decision = saved;
	}
	ltl_semantics_scope(const ltl_semantics_scope&) = delete;
	ltl_semantics_scope& operator=(const ltl_semantics_scope&) = delete;
};

/// True when a formula rewritten now is read over finite traces: inside a
/// decision over finite traces, or outside every decision (when a command
/// runs) under `ltl-semantics finite`.
inline bool ltl_finite_reading() {
	return ltl_finite_decision || ltl_finite_routing();
}

/// True while the forward references of a parsed command line are shifted
/// (get_options::defer_past_forward_shift). shift_forward_references then
/// leaves as written a formula whose clause with since or trigger reads
/// ahead: whether that clause is delayed or refused depends on the trace
/// semantics, and a `set ltl-semantics` on the same line runs after the
/// parse, as do the commands that decide a formula the line stores. It
/// leaves a formula that calls a definition, and the body of a definition,
/// as written too, as their since and trigger meet only once the calls are
/// expanded. The command that takes the formula shifts it.
inline thread_local bool defer_past_forward_shift = false;

/// The extent of a shift that sets defer_past_forward_shift.
struct defer_past_forward_shift_scope {
	bool saved = defer_past_forward_shift;
	defer_past_forward_shift_scope() { defer_past_forward_shift = true; }
	~defer_past_forward_shift_scope() { defer_past_forward_shift = saved; }
	defer_past_forward_shift_scope(
		const defer_past_forward_shift_scope&) = delete;
	defer_past_forward_shift_scope& operator=(
		const defer_past_forward_shift_scope&) = delete;
};

/// The proposition of an LTLf skeleton that holds on the finite trace.
inline constexpr const char* ltl_alive_prop = "__alive";

/// The hidden output stream that is 1 at every step of a finite trace. A
/// comparison that can read past the end is guarded by a read of it at the
/// same distance (guard_reads_past_end), so that a step past the end makes
/// the comparison false (a plain read) or true (a starred read) whatever
/// the normalizer later does to the comparison itself.
inline constexpr const char* ltl_alive_stream = "o__ltl_alive";

/// Whether @p name is a hidden stream of the finite-trace guards.
inline bool is_ltl_guard_stream(const std::string& name) {
	return name == ltl_alive_stream;
}

/**
 * @brief Effective cap on the rounds of one data fixpoint, within
 * [1, @ref ltl_data_fixpoint_rounds_hard].
 */
inline size_t ltl_data_fixpoint_rounds() {
	const size_t n = ltl_data_fixpoint_rounds_param;
	return n == 0 || n > ltl_data_fixpoint_rounds_hard
		? ltl_data_fixpoint_rounds_hard : n;
}

/**
 * @brief Effective cap on the strategy paths the window oracle examines per
 * check (0 = unlimited).
 */
inline size_t ltl_window_max_paths() { return ltl_window_max_paths_param; }

/**
 * @brief Effective budget, in seconds, of the data game's regions that keep
 * their quantifiers (0 = no such attempt).
 */
inline size_t ltl_closed_regions_timeout() {
	return ltl_closed_regions_timeout_param;
}

/**
 * @brief Effective cap on the live nodes of a data game's BDD
 * (0 = unlimited).
 */
inline size_t ltl_data_game_max_nodes() {
	return ltl_data_game_max_nodes_param;
}

/**
 * @brief Effective cap on the operation memo entries of a data game's BDD
 * (0 = unlimited).
 */
inline size_t ltl_data_game_max_memo() {
	return ltl_data_game_max_memo_param;
}

/**
 * @brief Effective cap on the value combinations the data game tabulates per
 * comparison (0 = unlimited).
 */
inline size_t ltl_data_game_max_combinations() {
	return ltl_data_game_max_combinations_param;
}

/**
 * @brief Effective cap on the observation props whose joint values are
 * assumed consistent, within [1, @ref ltl_max_observations_hard].
 *
 * 0 and values above the hard bound read as the hard bound.
 */
inline size_t ltl_max_observations() {
	const size_t n = ltl_max_observations_param;
	return n == 0 || n > ltl_max_observations_hard
		? ltl_max_observations_hard : n;
}

/**
 * @brief Set when a cap of the synthesis pipeline gave up on a check whose
 * skipped part could make an UNREALIZABLE verdict wrong.
 *
 * Per thread; each reader opens an ltl_verdict_scope first and reports an
 * UNREALIZABLE result as undecided when the flag is set.
 */
inline thread_local bool ltl_verdict_incomplete = false;

/**
 * @brief Set when a feasibility check of the synthesis pipeline gave no
 * answer, so an UNREALIZABLE verdict may rest on a guess.
 *
 * Read and scoped like ltl_verdict_incomplete; the two are apart only so
 * the UNKNOWN names its cause.
 */
inline thread_local bool ltl_verdict_undecided = false;

/** @brief Number of ltl_verdict_scope objects alive on this thread. */
inline thread_local size_t ltl_verdict_scope_depth = 0;

/**
 * @brief The environment owns the past testers that read the future, under
 * `definition -> formula`, and the system does not see them: the exact
 * decision of is_ltl_aba_realizable.
 */
inline thread_local bool ltl_past_testers_by_environment = false;

/**
 * @brief Whether is_ltl_aba_realizable removes the past operators over
 * future operands that rewrite_past_over_future can, before the testers.
 * Off, the testers decide them; the oracle tests of the identities read
 * the original formula that way.
 */
inline thread_local bool ltl_past_over_future_rewrite = true;

/**
 * @brief Set when the last data game ran past `ltl-timeout`. The checks that
 * would follow it read the same steps with no bound, so the decision stops.
 */
inline thread_local bool ltl_data_game_timed_out = false;

/**
 * @brief While a data game is solved, when its `ltl-timeout` passes. Every
 * step of the game that can take long reads it through
 * @ref ltl_data_game_past_deadline.
 */
inline thread_local std::optional<std::chrono::steady_clock::time_point>
	ltl_data_game_deadline;

/**
 * @brief Whether the data game being solved is past its `ltl-timeout`; sets
 * @ref ltl_data_game_timed_out when it is.
 */
inline bool ltl_data_game_past_deadline() {
	if (!ltl_data_game_deadline
		|| std::chrono::steady_clock::now() < *ltl_data_game_deadline)
			return false;
	ltl_data_game_timed_out = true;
	return true;
}

/**
 * @brief Set by a caller that decides the formula some other way when the
 * LTL(ABA) pipeline refuses its shape. The refusal then carries only its
 * cause, and the caller adds the closing UNKNOWN line
 * (messages::unknown_realizability_unsupported_shape) itself when the other
 * way gives no verdict either.
 */
inline thread_local bool ltl_refusal_closed_by_caller = false;

/** @brief Sets ltl_refusal_closed_by_caller while alive, when @p on. */
struct ltl_refusal_closed_by_caller_scope {
	bool outer = ltl_refusal_closed_by_caller;
	explicit ltl_refusal_closed_by_caller_scope(bool on) {
		ltl_refusal_closed_by_caller = outer || on;
	}
	~ltl_refusal_closed_by_caller_scope() {
		ltl_refusal_closed_by_caller = outer;
	}
	ltl_refusal_closed_by_caller_scope(
		const ltl_refusal_closed_by_caller_scope&) = delete;
	ltl_refusal_closed_by_caller_scope& operator=(
		const ltl_refusal_closed_by_caller_scope&) = delete;
};

/**
 * @brief Clears ltl_verdict_incomplete and ltl_verdict_undecided for one
 * decision.
 *
 * On exit a nested scope passes its flags on to the enclosing one, and the
 * outermost scope clears them, so one query's cap never reaches the next.
 */
struct ltl_verdict_scope {
	bool outer = ltl_verdict_incomplete;
	bool outer_undecided = ltl_verdict_undecided;
	ltl_verdict_scope() {
		++ltl_verdict_scope_depth;
		ltl_verdict_incomplete = false;
		ltl_verdict_undecided = false;
	}
	~ltl_verdict_scope() {
		const bool nested = --ltl_verdict_scope_depth;
		ltl_verdict_incomplete = nested
			&& (outer || ltl_verdict_incomplete);
		ltl_verdict_undecided = nested
			&& (outer_undecided || ltl_verdict_undecided);
	}
	ltl_verdict_scope(const ltl_verdict_scope&) = delete;
	ltl_verdict_scope& operator=(const ltl_verdict_scope&) = delete;
};

/**
 * @brief Why an UNREALIZABLE verdict is undecided, from the flags of the
 * current ltl_verdict_scope; nullopt when neither flag is set.
 * @return The cause, worded for "unrealizable only because <cause>".
 */
inline std::optional<std::string> ltl_verdict_unknown_cause() {
	if (ltl_verdict_undecided && ltl_verdict_incomplete)
		return "a feasibility check gave no answer and a consistency cap "
			"skipped checks";
	if (ltl_verdict_undecided) return "a feasibility check gave no answer";
	if (ltl_verdict_incomplete) return "a consistency cap skipped checks";
	return std::nullopt;
}

/**
 * @brief The UNKNOWN message of an UNREALIZABLE verdict that rests on
 * @p cause; a cap's cause names the options that raise it.
 */
inline std::string ltl_verdict_unknown_message(const std::string& cause) {
	std::string msg = "UNKNOWN: unrealizable only because " + cause;
	if (ltl_verdict_incomplete)
		msg += " (--max-consistency-subsets / --max-cover-products)";
	return msg + "; realizability could not be decided";
}

/**
 * @brief Set while the observed abstraction is built (a second solve after
 * a strategy lost against the data): the consistency constraints then
 * forbid only combinations no data satisfies, since observations tell a
 * strategy when a claim depending on the inputs can be kept.
 */
inline thread_local bool ltl_observed_abstraction = false;

/**
 * @brief Set, with ltl_observed_abstraction, while the abstraction that
 * settles an UNREALIZABLE verdict is built: an input atom reading a past
 * step then gets a present-time twin (add_input_twins).
 */
inline thread_local bool ltl_input_twins = false;

/**
 * @brief Cleared while execution solves again a formula whose algebra
 * synthesised it propositionally with a strategy that names no data (a
 * strategy over bookkeeping bits): the default path then builds the
 * abstraction and the data game, whose strategies can be played.
 */
inline thread_local bool ltl_propositional_synthesis = true;

/**
 * @brief Set while the game of a revision is built that starts from values
 * the run already played: a clause reads them at its first step, so the
 * skeleton gives no clause the warm-up of its lookback and guards no
 * literal by it. The step guards of time constraints still count steps.
 */
inline thread_local bool ltl_skeleton_without_warm_up = false;

/**
 * @brief Set while one part of a compositional decision is decided, so the
 * part is not split again.
 */
inline thread_local bool ltl_compositional_part = false;

/// A formula reading more than this many stream positions has its verdict
/// decided part by part first where it splits, also without
/// `ltl-compositional`: one game over all of them grows exponentially with
/// the parts. Not a limit: when the parts leave the verdict open the whole
/// formula is tried, and the other way round, so it orders the two ways and
/// changes no verdict.
inline constexpr size_t ltl_split_verdict_above = 8;

/// Set when a verdict was reached part by part without `ltl-compositional`,
/// and while the run that checks it plays the parts.
inline thread_local bool ltl_verdict_was_split = false;
inline thread_local bool ltl_run_by_parts = false;

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_LIMITS_H__
