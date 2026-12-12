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
#include "read_env.h"
#include <algorithm>
#include <cstdlib>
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
 * @brief Steps of the run that checks a realizable verdict, whichever
 * procedure gave it (checked_realizable_verdict): a clause the run of the
 * program `run` makes violates, a run that stops before its last step, or a
 * program that cannot be built turns the verdict into an internal error,
 * unless what stopped it is a program or setting that is missing
 * (missing_configuration): the verdict then stands, with a warning. A
 * formula that looks back as many steps or more is not checked, with a
 * warning.
 *
 * Runtime parameter by policy (`--ltl-self-check-steps`, REPL
 * `set ltl-self-check-steps`, `api::set_ltl_self_check_steps`); 0 = no
 * check. Default 64. Read through @ref ltl_self_check_steps.
 */
inline size_t ltl_self_check_steps_param = 64;

/**
 * @brief States of the game above which the self-check of a realizable
 * verdict is skipped: the verdict then stands unchecked.
 *
 * Runtime parameter by policy (`--ltl-self-check-max-game-states`, REPL
 * `set ltl-self-check-max-game-states`,
 * `api::set_ltl_self_check_max_game_states`); 0 = unlimited. Default 1000.
 * Read through @ref ltl_self_check_max_game_states.
 */
inline size_t ltl_self_check_max_game_states_param = 1000;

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
 * @brief Most value combinations the data game tabulates for one comparison
 * its circuits do not encode (`tabulate`); past it the comparison has no
 * code, and the game takes formula regions for it.
 *
 * A choice of method, not a limit: one normalization per combination is
 * cheaper than the formula regions only for few combinations: the 2^24 of
 * three 8-bit values would hold a command for hours, where the formula
 * regions ask one question for the comparison. The default of the removed
 * option `ltl-data-game-max-combinations`; no option sets it.
 */
inline constexpr size_t data_game_tabulate_max = 4096;

/**
 * @brief A hook of the tests: most live nodes of the BDD of a data game over
 * codes, so few that the codes do not fit and the game is decided on
 * formulas. 0, the default, leaves the table to data_game_bdd_caps (2^23
 * nodes, or what the memory limit of the command leaves). No option sets
 * it: a test sets it, or the environment variable
 * TAU_TEST_DATA_GAME_MAX_NODES when tau starts.
 */
inline size_t data_game_test_max_nodes = [] {
	auto v = read_env("TAU_TEST_DATA_GAME_MAX_NODES");
	if (!v.has_value() || !v.value()) return size_t{0};
	return static_cast<size_t>(std::strtoull(v.value()->c_str(), nullptr,
		10));
}();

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
 * @brief Synthesis algorithm override for the omcat (qlt) encodings:
 * `"A"`, `"B"` or `"D"`, or `"auto"` for the default routing.
 *
 * Runtime parameter by policy (`--ltl-alg`, REPL `set ltl-alg`,
 * `api::set_ltl_algorithm`). Default `auto`; the empty string reads as
 * `auto` too. Read through @ref ltl_algorithm_choice.
 */
inline std::string ltl_algorithm_param = "auto";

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

/// `gr1-route`: whether a GR(1)-shaped specification is decided with tau's
/// own fixpoints. `auto` tries them first and falls back to ltlsynt on a
/// cap, `native` never calls ltlsynt for it, `off` keeps the ltlsynt route.
inline std::string gr1_route_param = "auto";

/// `gr1-implication`: what `A -> G` means to the GR(1) engine. `plain` is
/// the implication of the README; `strict` keeps the safety of G until the
/// safety of A breaks, as GR(1) tools read it.
inline std::string gr1_implication_param = "plain";

/// `gr1-auto-max-steps`: the backward steps the GR(1) fixpoints may take
/// for one game under gr1-route=auto, which then hands the specification to
/// ltlsynt. A count, so the route does not depend on the machine.
/// gr1-route=native has no such bound: the user's time and memory limits
/// end it. The default is twice the steps the GR(1) cases of the suite
/// take; a step can take a second. 0 = no bound.
inline size_t gr1_auto_max_steps_param = 64;

/// `phi-delta-crosscheck`: compare the closed form of Φ_Δ against the
/// solver on matching shapes. It changes logging only, never a verdict.
inline bool phi_delta_crosscheck_param = false;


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

/// The states of a game above which the self-check is skipped (0 = no bound).
inline size_t ltl_self_check_max_game_states() {
	return ltl_self_check_max_game_states_param;
}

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
 * @brief Set while a revision made after step 0 decides formulas that read
 * the run before it in their past operators (fold_run_history in
 * interpreter.tmpl.h): no past operator of them reads a step before the
 * revision's, so is_ltl_aba_realizable applies the identities of
 * rewrite_past_over_future that hold at step 0 at the revision's step.
 */
inline thread_local bool ltl_past_from_start_time = false;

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
 * @brief Set while the game of a revision made after step 0 is built. Its
 * formula is played from the step of the revision, and the decision of a
 * revision (is_tau_formula_sat at that step) applies only the identities of
 * rewrite_past_over_future that hold at every step, so
 * ltl_to_safety_formula_full applies only those too.
 */
inline thread_local bool ltl_played_from_later_step = false;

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

/// Set while the self-check builds the interpreter of the run it checks.
inline thread_local bool ltl_self_check_building = false;
/// Set when that build met a game above ltl-self-check-max-game-states.
inline thread_local bool ltl_self_check_game_too_large = false;

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_LIMITS_H__
