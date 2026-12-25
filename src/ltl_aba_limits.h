// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file ltl_aba_limits.h
 * @brief Runtime limits of the LTL(ABA) synthesis game machinery that the
 * game header (ltl_synth_game.h) needs before ltl_aba.h is complete.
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
#include <array>
#include <atomic>
#include <cstdlib>
#include <cctype>
#include <cstddef>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/**
 * @brief Retired: the option `--ltl-refinement-rounds` (REPL
 * `set ltl-refinement-rounds`, `api::set_ltl_max_refinement_rounds`) has no
 * effect. The ABA-oracle refinement of `is_ltl_aba_realizable` blocks one
 * infeasible strategy edge per round and re-runs `ltlsynt`, a child that
 * stops at the limits of the command; the loop ends when a round adds no new
 * blocking clause, or at the time or memory limit, never at a count. Default
 * 0. Nothing reads it.
 */
inline size_t ltl_max_refinement_rounds_param = 0;

/**
 * @brief Steps of the run that checks a realizable verdict, whichever
 * procedure gave it (checked_realizable_verdict): a clause the run of the
 * program `run` makes violates, a run that stops before its last step, or a
 * program that cannot be built turns the verdict into an internal error,
 * unless what stopped it is a program or setting that is missing
 * (missing_configuration) or a strategy whose encoding is too large to
 * execute (ltl_executable_max_depth, ltl_executable_max_width): the verdict
 * then stands, with a warning, before the run or at the step that met it.
 * So it does when the parts that share no output decided the verdict and `run`
 * refuses the program of the whole (unsupported_operation), while
 * a run of the program of each part finds nothing. A formula that looks
 * back as many steps or more is not checked, with a warning.
 *
 * Runtime parameter by policy (`--ltl-self-check-steps`, REPL
 * `set ltl-self-check-steps`, `api::set_ltl_self_check_steps`); 0 = no
 * check. Off by default: the self-check runs when the user asks for it
 * (`--ltl-self-check-steps N` on the command line, `set`, the environment)
 * and in the tests, whose harness gives every test that sets no value of its
 * own TAU_LTL_SELF_CHECK_STEPS=64 (cmake/tau-cross-test-environment.cmake).
 * Read through @ref ltl_self_check_steps.
 */
inline size_t ltl_self_check_steps_param = 0;

/**
 * @brief The deepest formula a strategy may encode into for execution, in
 * nodes of its tree from the root to its deepest leaf
 * (encode_mealy_as_safety, encode_mealy_warmup, the single-state route, and
 * each normalization the interpreter makes of an encoding, measured before
 * and after it).
 *
 * The normalizer and the interpreter walk a formula recursively, about one
 * call frame per node of a path, and a binary connective is two nodes (the
 * wff and its wff_and or wff_or). The self-check of a 145-state strategy,
 * whose one-hot encoding joined 10,440 exclusions as a left fold, overflowed
 * the default 8 MB stack at about 10,000 nested levels, each at least one
 * node. 2048 nodes is at most a fifth of that, which leaves room for the larger frames of an unoptimized
 * or sanitized build and for the walks that recurse twice per node. The
 * encodings are balanced trees over a binary state code, so their depth is
 * that of the deepest guard plus a term logarithmic in the states and in
 * the edges of a state: a strategy is refused for its depth only for a
 * guard nearly that deep.
 *
 * A deeper encoding is refused with its size (code::out_of_range): `run`
 * then plays the strategy of the data game on formulas when that gives one,
 * and otherwise says so in its error, and the self-check says that it did
 * not run, so the verdict stands unchecked. Not an option: it guards the
 * stack; the tests lower it.
 */
inline size_t ltl_executable_max_depth = 2048;

/**
 * @brief The most operands of one conjunction or disjunction of a formula a
 * strategy may encode into for execution, counted through nested ones of
 * its kind (`a && (b && c)` has three), where the same encodings are
 * measured as for @ref ltl_executable_max_depth.
 *
 * Width is bounded on its own because the normalizer folds the operands of
 * one conjunction or disjunction into a chain as deep as their number,
 * whatever the depth of its input: 1024 operands give a chain of about 2048
 * nodes, within @ref ltl_executable_max_depth, so the chain the normalizer
 * makes of an input within both bounds stays near a fifth of the depth that
 * crashed (its normal form is measured again before the interpreter walks
 * it).
 * The widest junction of the encoding of a k-state strategy is the
 * conjunction of its k transition rules (and the few atoms every edge
 * asserts), or the edges of its busiest state: a 145-state strategy fits.
 *
 * A wider encoding is refused as a deeper one is. Not an option; the tests
 * lower it.
 */
inline size_t ltl_executable_max_width = 1024;

/// Why the latest strategy encoding of this thread was refused for its size
/// (empty when none was), for its messages. Whether a build or a step was
/// refused so is read from its report (strategy_refusal_in), which does not
/// depend on which encoding ran last.
inline thread_local std::string ltl_strategy_not_executable;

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
 * @brief Retired: the option `--ltl-window-max-paths` (REPL
 * `set ltl-window-max-paths`, `api::set_ltl_window_max_paths`) has no
 * effect. The window oracle (`window_infeasible_paths`) walks every path of
 * a fixed depth in a finite automaton and stops only at the time or memory
 * limit of the command. Default 0. Nothing reads it.
 */
inline size_t ltl_window_max_paths_param = 0;

/**
 * @brief Most intersections a program-set expression with a union is
 * decided as, one by one (program_set_intersections); an expression with
 * more is decided as one compiled specification.
 * A choice of method, not a limit: either way the verdict is the same.
 *
 * Runtime parameter by policy (`--program-set-max-disjuncts`, REPL
 * `set program-set-max-disjuncts`, `api::set_program_set_max_disjuncts`);
 * 0 = never split. Default 64.
 */
inline size_t program_set_max_disjuncts_param = 64;

/**
 * @brief Most value combinations the first codes of a data game tabulate
 * for one comparison their circuits do not encode (`tabulate`); past it the
 * comparison has no code there, and the game takes formula regions for it.
 *
 * A choice of method, not a limit: one normalization per combination is
 * cheaper than the formula regions only for few combinations: the 2^24 of
 * three 8-bit values would hold a command for hours, where the formula
 * regions ask one question for the comparison. When those leave the game
 * open, the codes built again tabulate every combination, and only the
 * limits of the command end them. The default of the removed option
 * `ltl-data-game-max-combinations`; no option sets it.
 */
inline constexpr size_t data_game_tabulate_max = 4096;

/// Simulate a full first code table after the verdict, before the moves.
/// A small table alone may hold both when the moves reuse existing nodes.
inline bool data_game_test_exhaust_moves = false;

/// A hook of the tests: the data game is solved to its end, also when its
/// start is won by the positions found so far (data_game_solver::settles).
/// No option sets it: a verdict and the outputs of a run are the same with
/// it and without it.
inline bool data_game_test_whole_game = false;
/// How many data games ended once their start was won, for the tests.
inline size_t data_game_early_stops = 0;
/// How many labels that are neither T nor F the codes of the data games read,
/// and how many comparisons they evaluated for them, for the tests.
inline size_t data_game_labels_read = 0, data_game_comparisons_read = 0;
/// The work of the direct fixpoint route on the game of a verdict before ltlsynt
/// is asked beside it, for the tests; 0: fixpoint_reduction::verdict_work. No
/// option sets it: it changes which of the two answers first, not the verdict.
inline size_t ltl_route_verdict_work = 0;

/**
 * @brief A hook of the tests: most live nodes of the BDD of a data game over
 * codes, so few that the codes do not fit and the game is decided on
 * formulas. 0, the default, leaves the table to data_game_bdd_caps (2^23
 * nodes, or what the memory limit of the command leaves). No option sets
 * it: a test sets it, or the environment variable
 * TAU_TEST_DATA_GAME_MAX_NODES when tau starts. A value that is no count
 * leaves the default, and the executable refuses it
 * (data_game_test_max_nodes_bad).
 */
/// The value of TAU_TEST_DATA_GAME_MAX_NODES when it is no count, empty
/// otherwise. The executable refuses such a value, as a bad value of the
/// variable of an option.
inline std::string data_game_test_max_nodes_bad;
inline size_t data_game_test_max_nodes = [] {
	auto v = read_env("TAU_TEST_DATA_GAME_MAX_NODES");
	if (!v.has_value() || !v.value()) return size_t{0};
	const std::string& text = *v.value();
	if (text.find_first_not_of("0123456789") != std::string::npos) {
		data_game_test_max_nodes_bad = text;
		return size_t{0};
	}
	return static_cast<size_t>(std::strtoull(text.c_str(), nullptr, 10));
}();

/**
 * @brief A hook of the tests: the data game is played on its codes alone,
 * never on formula regions, so a game the codes leave undecided
 * (data_game_test_max_nodes) is left to the abstraction, which the
 * realizability check and `run` ask only then. No option sets it: a test
 * sets it, or TAU_TEST_DATA_GAME_NO_FORMULAS=1 when tau starts. A value
 * other than 0 or 1 leaves it off, and the executable refuses it
 * (data_game_test_no_formulas_bad).
 */
/// The value of TAU_TEST_DATA_GAME_NO_FORMULAS when it is neither 0 nor 1,
/// empty otherwise.
inline std::string data_game_test_no_formulas_bad;
inline bool data_game_test_no_formulas = [] {
	auto v = read_env("TAU_TEST_DATA_GAME_NO_FORMULAS");
	if (!v.has_value() || !v.value()) return false;
	const std::string& text = *v.value();
	if (text.empty() || text == "0") return false;
	if (text != "1") data_game_test_no_formulas_bad = text;
	return text == "1";
}();

/// The first turns of the two ways to solve a data game (solve_data_game_once):
/// the nodes of the table of the codes, the work of the formula regions
/// (formula_regions::work), and the factor from each turn to the next.
struct data_game_turn_sizes { size_t nodes, work, growth; };
/// What a turn of the codes may collect its table (data_game_bdd_size).
inline constexpr size_t data_game_turn_collections = 8;
/// What a turn of the regions that keep their quantifiers may ask.
inline constexpr size_t data_game_quick_questions = 32;
/**
 * @brief The turns, and a hook of the tests and of measurements for them.
 *
 * A table of 2^16 nodes fills in under 0.1 s, one of 2^18 in 0.3 s, of 2^20 in
 * 1 to 1.4 s, of 2^22 in 5 to 11 s (codes of orders, the slowest). Of 114 games
 * measured, those that suit the codes fit 2^16 nodes, but for one that needs
 * 2^18 and a 12-bit product, which has no turns and needs 2^22; of the 1109 in
 * the tests all but two, both with products as well. The formulas get
 * more units than the table has nodes: they are asked only where the small table
 * was not enough, so they are the likelier way by then. A factor of 4 makes the
 * turns that end without a verdict cost a third of the last one of each way.
 *
 * No option sets it: the turns choose no verdict. A test sets it, or
 * TAU_TEST_DATA_GAME_TURNS=NODES,WORK,GROWTH when tau starts, with a growth
 * from 2 to 64; 0 alone plays no turns. The executable refuses any other value
 * (data_game_test_turns_bad).
 */
/// The value of TAU_TEST_DATA_GAME_TURNS when it is none, empty otherwise.
inline std::string data_game_test_turns_bad;
inline data_game_turn_sizes data_game_turns = [] {
	const data_game_turn_sizes standard{ size_t{1} << 16, size_t{1} << 18, 4 };
	auto v = read_env("TAU_TEST_DATA_GAME_TURNS");
	if (!v.has_value() || !v.value() || v.value()->empty()) return standard;
	const std::string& text = *v.value();
	// a table of the largest size has no turn before it
	if (text == "0") return data_game_turn_sizes{ SIZE_MAX, 0, 2 };
	std::array<size_t, 3> n{};
	size_t at = 0;
	for (size_t i = 0; i < n.size(); ++i) {
		const size_t end = std::min(text.find(',', at), text.size());
		const std::string part = text.substr(at, end - at);
		if (part.empty() || part.size() > 9
			|| part.find_first_not_of("0123456789") != std::string::npos
			|| (end == text.size()) != (i + 1 == n.size()))
		{
			data_game_test_turns_bad = text;
			return standard;
		}
		n[i] = static_cast<size_t>(std::stoul(part));
		at = end + 1;
	}
	if (!n[0] || n[2] < 2 || n[2] > 64) {
		data_game_test_turns_bad = text;
		return standard;
	}
	return data_game_turn_sizes{ n[0], n[1], n[2] };
}();

/**
 * @brief Retired: the option `--ltl-max-observations` (REPL
 * `set ltl-max-observations`, `api::set_ltl_max_observations`) has no effect.
 * `assume_observation_consistency` assumes away the impossible joint values
 * of every observation prop, however many there are: its walk over the
 * partial valuations (3^n feasibility checks) polls the limits of the command
 * and stops only at the time or memory limit. Default 0. Nothing reads it.
 */
inline size_t ltl_max_observations_param = 0;

/// The bounds of the Mealy view of a data-game strategy
/// (`code_strategy::build_mealy`): a machine to show or to write out, with one
/// move for each case. A run chooses among the moves of the strategy, so the
/// command `run` makes no view (@ref no_mealy_view). The view of a program
/// (`tau gen` / `tau compile`) has no such bound: it ends only at the room of
/// the node table and the limits of the command.
/// Not an option.
inline size_t data_game_mealy_states = 4096;
/// @copydoc data_game_mealy_states
inline size_t data_game_mealy_edges = size_t{1} << 16;

/// While it lives, a strategy that is no program's gets no Mealy view.
struct no_mealy_view {
	size_t saved = data_game_mealy_states;
	no_mealy_view() { data_game_mealy_states = 0; }
	~no_mealy_view() { data_game_mealy_states = saved; }
	no_mealy_view(const no_mealy_view&) = delete;
	no_mealy_view& operator=(const no_mealy_view&) = delete;
};

/**
 * @brief Retired: the options `--ltl-mealy-max-states` and
 * `--ltl-mealy-max-edges` (REPL `set ltl-mealy-max-states`,
 * `api::set_ltl_mealy_max_states`, and the same for the edges) have no
 * effect. The view of a program's strategy is not bounded, and any other keeps
 * its internal bounds (@ref data_game_mealy_states,
 * @ref data_game_mealy_edges). Default 0.
 */
inline size_t data_game_mealy_max_states = 0;
/// @copydoc data_game_mealy_max_states
inline size_t data_game_mealy_max_edges = 0;

/// The most edges of a Mealy view `tau gen` / `tau compile` carries as a
/// table: past a few hundred edges the C++ compiler takes longer over the
/// table than over the program that solves the spec as it runs. 0 carries
/// none. Set via the option `compile-max-table-edges`
/// (`--compile-max-table-edges`, `set compile-max-table-edges`,
/// `TAU_COMPILE_MAX_TABLE_EDGES`) or `api::set_compile_max_table_edges`
/// (default 400).
inline size_t compile_max_table_edges = 400;

/// Retired: the option `--compile-build-timeout` (REPL
/// `set compile-build-timeout`, `TAU_COMPILE_BUILD_TIMEOUT`,
/// `api::set_compile_build_timeout`) has no effect. The cmake build of
/// `tau compile` ends by itself or at the `time-limit` or `memory-limit` of
/// the command, which spawn_capture polls; no count of seconds of its own
/// stops it. Default 0.
inline size_t compile_build_timeout = 0;

/**
 * @brief Retired: bound to the option `ltl-max-game-aps`, which has no
 * effect: the product game it capped is removed.
 *
 * Still settable (`--ltl-max-game-aps`, REPL `set ltl-max-game-aps`,
 * `api::set_ltl_max_game_aps`) so scripts keep running. Default 30, which
 * is also the most; 0 reads 30. Read through @ref ltl_max_game_aps.
 */
inline size_t ltl_max_game_aps_param = 30;

/**
 * @brief Deprecated synthesis algorithm choice: `"auto"` for the default
 * routing; `"A"`, `"B"` and `"D"` are deprecated, and setting one warns once
 * (@ref warn_ltl_alg_retired). None has an effect: the default routing,
 * whose data game decides first (decide_ltl_aba_realizable), decides.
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
/// computed into the report as with ltl-witness, without the stderr copy,
/// and a route other than ltlsynt reports its own counter-strategy, or why
/// it has none (report_env_counter_strategy).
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

/// Whether a decision exports its strategy (`ltl-export-strategy` and its
/// file) and warns of a capped consistency walk. The self-check turns it
/// off for the program it runs, which can decide the specification again:
/// what prints is what the decision decided.
inline thread_local bool ltl_decision_output_on = true;

/// Whether a machine of a strategy makes choices of its own where several moves win:
/// one that is printed, traced or written as a circuit. The table of a compiled
/// program plays what `run` plays.
inline thread_local bool machine_chooses = false;
struct machine_chooses_scope {
	const bool outer = machine_chooses;
	machine_chooses_scope() { machine_chooses = true; }
	~machine_chooses_scope() { machine_chooses = outer; }
	machine_chooses_scope(const machine_chooses_scope&) = delete;
	machine_chooses_scope& operator=(const machine_chooses_scope&) = delete;
};

/// Whether the winning strategy is asked for beside the verdict
/// (`ltl-export-strategy`, `ltl-export-strategy-file`).
inline bool strategy_export_asked() {
	return ltl_decision_output_on && (!ltl_export_strategy_param.empty()
		|| !ltl_export_strategy_file_param.empty());
}

/// Whether the environment's strategy is asked for beside the verdict
/// UNREALIZABLE (`ltl-witness`, `explain`).
inline bool counter_strategy_asked() {
	return !ltl_witness_suppressed
		&& (ltl_witness_param || ltl_witness_into_report);
}

/// Whether an ltlsynt call of a decision has an output asked of it besides
/// its verdict: the strategy export, or the environment's counter-strategy
/// (`ltl-witness`, `explain`). The abstraction then makes its call before
/// the data game, which decides without it.
inline bool ltlsynt_outputs_asked() {
	return strategy_export_asked() || counter_strategy_asked();
}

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
/// is asked again with the other constructions of ltlsynt. When none
/// does, ltlsynt's verdict comes without a strategy, with a warning that
/// names the constructions rejected, and a command that needs the strategy
/// refuses the formula. OFF by default: the check starts
/// three more tools per strategy. Turn it on where a wrong strategy is not
/// acceptable:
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
 * @brief Over finite traces only: widest bitvector whose later fixed step,
 * compared with step t inside since or trigger, is split into its values.
 *
 * Such a comparison c(x[k]) becomes OR_v (x[k] = v && c(v)), one case per
 * value, so each bit doubles the cases. A wider one, and one of any other
 * type, reads a held copy of x[k] and, before step k, the value ahead,
 * which the tester of the since or trigger reads up to the end of the
 * trace. Over infinite traces such a comparison always reads its held
 * copy, and the value ahead delays its clause: that decides alike, and
 * the split repeats its latches and the since or trigger testers for each
 * value, a game ltlsynt can take minutes on for 2 bits. Runtime parameter
 * by policy (`--ltl-fixed-step-split-max-bits`,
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

/// `ltl-safety-route`: how sat decides a formula the safety pipeline can
/// take (no temporal operator beyond un-nested always and sometimes, no
/// Boolean combination of models). `fixpoints` (or empty): by the Tau
/// fixpoints, the game deciding only what they leave open; `game`: by the
/// game, ltlsynt's parity game of the skeleton played on the data, as every
/// other temporal formula, the fixpoints deciding only what it leaves open
/// and a formula without streams. Read through @ref ltl_safety_by_game.
inline std::string ltl_safety_route_param = "fixpoints";

/// `ltl-fixpoint-route`: play the game that the direct fixpoint reduction
/// gives for a temporal formula (fixpoint_route.h) before ltlsynt is asked
/// for one. Off, every formula goes through the LTL pipeline, so the two can
/// be compared; both decide realizability.
inline bool ltl_fixpoint_route_param = true;

/// `program-set-route`: how a set of programs, an expression over values of
/// type tau, is found empty or not. `streams` (or empty): it is compiled to one
/// specification with hidden streams that predict the inputs a complement is
/// broken on (compile_program_set), and that is decided; `runs`: by one game
/// on the runs of the literals (fixpoint_route_nonempty), which adds no
/// stream, the other way deciding what it leaves open; `both`: each way, and a
/// difference is an error.
inline std::string program_set_route_param = "streams";

/// @brief Whether the data game ends the attractor of a quantity that only falls or
/// only grows in one step (data_game_solver::fall) instead of one for each of
/// its values. The option `ltl-falling-quantity`.
inline bool ltl_falling_quantity_param = false;

/// `phi-delta-crosscheck`: no effect. The closed form of Φ_Δ it compared
/// against the solver is gone (the solver always decided); the option stays
/// settable so that a script naming it still parses.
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
 * for the default routing. None routes differently: every choice takes the
 * default routing.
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
 * @brief Tells once per process that `ltl-alg A`, `B` and `D` are
 * deprecated, when @ref ltl_algorithm_param names one of them. Every way of
 * setting the option (`set`, the command line, the environment,
 * `api::set_ltl_algorithm`) calls this, so the first one warns and the
 * others stay quiet.
 */
inline void warn_ltl_alg_retired() {
	const auto v = ltl_algorithm_name(ltl_algorithm_param);
	if (!v || v->empty()) return;
	static std::atomic<bool> warned{ false };
	if (warned.exchange(true)) return;
	TAU_LOG_WARNING << "ltl-alg " << *v << " is deprecated and has no "
		"effect: the default routing, whose data game decides qlt, decides "
		"the formula";
}

/// The steps of the self-check of a realizable verdict (0 = no check).
inline size_t ltl_self_check_steps() { return ltl_self_check_steps_param; }

/// The bound on the states of a strategy (0 = no bound).
inline size_t ltl_strategy_max_states() {
	return ltl_strategy_max_states_param;
}

/// The value of the retired `ltl-max-game-aps`, 1 to 30 (0 reads 30); it
/// has no effect.
inline int ltl_max_game_aps() {
	const size_t n = ltl_max_game_aps_param;
	return n == 0 || n > 30 ? 30 : (int) n;
}

/// The most `ltl-fixed-step-split-max-bits` may be set to.
inline constexpr size_t ltl_fixed_step_split_bits_cap = 16;

/// The widest bitvector a fixed step is split for, at most
/// @ref ltl_fixed_step_split_bits_cap bits.
inline size_t ltl_fixed_step_split_max_bits() {
	return std::min<size_t>(ltl_fixed_step_split_max_bits_param,
		ltl_fixed_step_split_bits_cap);
}

/// True when `ltl-semantics` asks for the finite traces of LTLf.
inline bool ltl_finite_semantics() { return ltl_semantics_param == "finite"; }

/// True when `ltl-propositions` gives a data subformula one proposition:
/// `subformulas` or `hybrid`.
inline bool ltl_subformula_propositions() {
	return ltl_propositions_param == "subformulas"
		|| ltl_propositions_param == "hybrid";
}

/// True when `ltl-safety-route` sends a safety formula to the game.
inline bool ltl_safety_by_game() { return ltl_safety_route_param == "game"; }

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

/// True while the reads of streams stay as written over finite traces, without
/// the constraints of guard_reads_outside_trace. `solve` and `lgrs` look for
/// values, and take each read as a variable. A formula parsed without its types
/// does not show which of its comparisons are negations: it gets the
/// constraints when its types are inferred.
inline thread_local bool reads_as_written = false;

/// The extent of reads_as_written.
struct reads_as_written_scope {
	bool saved = reads_as_written;
	reads_as_written_scope() { reads_as_written = true; }
	~reads_as_written_scope() { reads_as_written = saved; }
	reads_as_written_scope(const reads_as_written_scope&) = delete;
	reads_as_written_scope& operator=(const reads_as_written_scope&)
		= delete;
};

/// True while a formula is read without its types: no operator in it is written
/// over the types the engines read (pack_lower_readings) before it has one.
inline thread_local bool reads_untyped = false;

/// The extent of reads_untyped, where reads_as_written holds too.
struct reads_untyped_scope {
	reads_as_written_scope written;
	bool saved = reads_untyped;
	reads_untyped_scope() { reads_untyped = true; }
	~reads_untyped_scope() { reads_untyped = saved; }
	reads_untyped_scope(const reads_untyped_scope&) = delete;
	reads_untyped_scope& operator=(const reads_untyped_scope&) = delete;
};

/// True while the calls of a constant of type tau are expanded, whose bodies are
/// typed with it afterwards (applied_bodies_typed). The comparisons of an expanded
/// formula with a term that has no type are constrained there over finite traces,
/// and their starred reads decided there over infinite ones, not before: `a <= b` is
/// a negation over numbers and none over a Boolean algebra.
inline thread_local bool bodies_typed_next = false;

/// The extent of bodies_typed_next.
struct bodies_typed_next_scope {
	bool saved = bodies_typed_next;
	explicit bodies_typed_next_scope(bool on) { bodies_typed_next = on; }
	~bodies_typed_next_scope() { bodies_typed_next = saved; }
	bodies_typed_next_scope(const bodies_typed_next_scope&) = delete;
	bodies_typed_next_scope& operator=(const bodies_typed_next_scope&)
		= delete;
};

/// The extent in which a constant of type tau is decided, normalized, split or
/// combined with others. Such a constant is one value, the set of the programs
/// of its specification, so it is read over the traces `ltl-semantics` names
/// wherever it is asked, also inside an LTL decision, whose own checks read
/// infinite ones (ltl_finite_routing). Read by the place, `X = 0` held at the
/// command while a decision found a stream equal to X and not 0.
struct tau_constant_traces_scope {
	size_t depth = std::exchange(ltl_decision_depth, 0);
	bool finite = std::exchange(ltl_finite_decision, false);
	bool written = std::exchange(reads_as_written, false);
	bool typed_next = std::exchange(bodies_typed_next, false);
	tau_constant_traces_scope() {}
	~tau_constant_traces_scope() {
		bodies_typed_next = typed_next;
		reads_as_written = written;
		ltl_decision_depth = depth;
		ltl_finite_decision = finite;
	}
	tau_constant_traces_scope(const tau_constant_traces_scope&) = delete;
	tau_constant_traces_scope& operator=(
		const tau_constant_traces_scope&) = delete;
};

/// The decisions of compiled sets of programs running on this thread, each one
/// a program_set_decision_scope.
inline thread_local size_t program_set_decision_depth = 0;

/// The extent of the decision of a set of programs (program_set.h), whose
/// formulas are compiled from its operands and are no text of the user.
struct program_set_decision_scope {
	program_set_decision_scope() { ++program_set_decision_depth; }
	~program_set_decision_scope() { --program_set_decision_depth; }
	program_set_decision_scope(const program_set_decision_scope&) = delete;
	program_set_decision_scope& operator=(const program_set_decision_scope&)
		= delete;
};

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

/// True while the formula of a constant of type tau is parsed (parse_tau,
/// not a stream value). shift_forward_references then keeps the start of a
/// delayed statement with a time constraint, `always ([t < k] || ...)` or
/// `sometimes ([t >= k] && ...)`, in place of the written literal
/// `x[t-k] = x[t-k]`: the constant keeps its main as the construction
/// hooks fold it, and they fold that literal away, so the statement would
/// start k steps early (`{o2[0] = 0 && always o2[t+1] = 1}` would read
/// o2[0] = 1). A start the constraints cannot keep (a delayed disjunct beside
/// a statement, or a call) is refused.
inline thread_local bool tau_constant_shift = false;

/// True while a stream value of type tau is parsed (parse_tau). Its delayed
/// statements keep their start as those of a constant do: an update on `u` holds from its first step, so its `o1[t+1] = i1[t]`,
/// delayed to `o1[t] = i1[t-1]`, would read the step before the update. A
/// start the constraints cannot keep is not refused.
inline thread_local bool tau_value_shift = false;

/// False while a constant of type tau or a stream value is parsed: the
/// semantic operators -, &&& and ||| combine whole specifications at the
/// top level of a command or a specification file, never inside a value.
inline thread_local bool semantic_operators_allowed = true;

/// The typing of the streams of a command and of its constants of type tau,
/// at any depth (one namespace of streams, one type per stream). Before any
/// constant is read, the command's formula is typed once together with the
/// bodies of its constants, parsed only (command_stream_types,
/// ba_types_inference.tmpl.h); `types` is what that typing gives each
/// stream, by name, tau for a stream nothing types. While it runs
/// (`typing`), a constant of type tau is not read: its body takes part as a
/// tree of its own. Then each constant is read with `types`, once in each
/// mode it stands in (parse_tau), and its value kept in `read` for the rest
/// of the command's typing. A proof that runs meanwhile has a session of its
/// own and none of this (private_session_scope).
struct tau_stream_typing {
	bool keep_value_syntax = false;
	bool typing = false;
	std::map<std::string, size_t> types;
	/// the value of each constant read (of the reader's node type), by its
	/// source text, whether it is read as a stream value, and the modes it
	/// is read in, `overflow off` and the rounding: one command can hold one
	/// text in two modes, and `x + {1}` means another element in each
	using read_key = std::tuple<std::string, bool, bool, int>;
	std::map<read_key, std::shared_ptr<const void>> read;
};

/// The typing of the command being typed, or nullptr.
inline thread_local tau_stream_typing* tau_stream_typing_in_force = nullptr;

/// The names the typing of a command gives the definitions of the bodies of
/// its constants to keep them apart (tau_constant_bodies), `f#2`, each with
/// the name it is written with, `f`: while such a typing runs, a tree is
/// printed with the written names, so that its messages name a definition
/// as the user wrote it. (A user's name has no `#`.)
inline thread_local std::map<std::string, std::string>
	tau_body_definition_names;

/// The extent in which @p t is the typing in force.
struct tau_stream_typing_scope {
	tau_stream_typing* const saved;
	explicit tau_stream_typing_scope(tau_stream_typing* t)
		: saved(std::exchange(tau_stream_typing_in_force, t)) {}
	~tau_stream_typing_scope() { tau_stream_typing_in_force = saved; }
	tau_stream_typing_scope(const tau_stream_typing_scope&) = delete;
	tau_stream_typing_scope& operator=(const tau_stream_typing_scope&)
		= delete;
};

/// The extent of a parse of a value, where semantic_operators_allowed is
/// false.
struct semantic_operators_refused_scope {
	bool saved = semantic_operators_allowed;
	semantic_operators_refused_scope() { semantic_operators_allowed = false; }
	~semantic_operators_refused_scope() {
		semantic_operators_allowed = saved;
	}
	semantic_operators_refused_scope(
		const semantic_operators_refused_scope&) = delete;
	semantic_operators_refused_scope& operator=(
		const semantic_operators_refused_scope&) = delete;
};

/// The extent of a parse that sets tau_constant_shift: on for a constant,
/// off for a stream value, which is decided from step 0 as it is even when
/// it is parsed inside a constant's parse.
struct tau_constant_shift_scope {
	bool saved = tau_constant_shift, saved_value = tau_value_shift;
	explicit tau_constant_shift_scope(bool on) {
		tau_constant_shift = on;
		tau_value_shift = !on;
	}
	~tau_constant_shift_scope() {
		tau_constant_shift = saved;
		tau_value_shift = saved_value;
	}
	tau_constant_shift_scope(const tau_constant_shift_scope&) = delete;
	tau_constant_shift_scope& operator=(
		const tau_constant_shift_scope&) = delete;
};

/// True while a REPL command that gives its formula back or stores it reads the
/// formula: subst, inst, select, subformulas, whatis, and a formula typed alone.
/// shift_forward_references then leaves a quantifier whose value a stream keeps
/// where it is. For a decision, a run or a normal form `ex x G (o1[t] = x)` is
/// `G (o1[t+1] = o1[t])`, but a stream put in the place of o1[t] there would
/// leave the other read of o1, which nobody wrote. Such a command decides nothing,
/// so the scope check reads the quantifier as its scope (missing_temp_quants).
inline thread_local bool quantified_values_as_written = false;

/// The extent that sets quantified_values_as_written.
struct quantified_values_as_written_scope {
	bool saved = quantified_values_as_written;
	quantified_values_as_written_scope() {
		quantified_values_as_written = true;
	}
	~quantified_values_as_written_scope() {
		quantified_values_as_written = saved;
	}
	quantified_values_as_written_scope(
		const quantified_values_as_written_scope&) = delete;
	quantified_values_as_written_scope& operator=(
		const quantified_values_as_written_scope&) = delete;
};

/// Whether the formula read now keeps its quantifiers so. A constant of type tau
/// that is read, or a set of programs that is decided, while such a command runs
/// is not the formula it gives back.
inline bool keeps_quantifiers_as_written() {
	return quantified_values_as_written && !tau_constant_shift
		&& !tau_value_shift && program_set_decision_depth == 0;
}

/// True while the parser shifts the forward references of a formula that a
/// decision or a run takes (get_options::check_spec_time, unless
/// get_options::start_at_zero is cleared, as for a revision an update
/// applies to a running interpreter). Every statement
/// of such a formula starts at step 0: shift_forward_references first
/// rewrites a formula that reads before the current step so that the start
/// the engine gives each clause, its deepest lookback, does not matter, or
/// refuses it (start_reads_at_zero). Only a formula its command reads over
/// infinite traces is rewritten, by the trace semantics in force when the
/// command runs (a `set ltl-semantics` before it on the same line counts):
/// over finite traces each comparison says itself whether the step it reads
/// exists (guard_reads_outside_trace). A definition
/// is read where it is called, and a formula the engine builds is not
/// rewritten. While it is set, the always statements of a formula that
/// starts at step 0 are delayed as one group, and those of any other formula
/// of the input keep the old grouping (one stored in the history, one a
/// command takes over finite traces): a decision that reads the formula
/// later over infinite traces shifts it again.
inline thread_local bool start_reads_at_zero_on = false;

/// The deepest lookback the start at step 0 (start_reads_at_zero) writes
/// out: it writes each statement of a formula that reads k steps back out
/// at the k fixed steps before its lookback, so a formula that reads
/// further back is refused before any instance is written, as a time point
/// past the last one Tau represents is refused (satisfiability's
/// no_time_point). README "Lookback initialization".
inline constexpr size_t zero_start_max_lookback = size_t{1} << 14;

/// True while the formula of a constant of type tau is started at step 0
/// (constant_at_step_zero): `x[t-k]` at a step u < k is then the read `x[u-k]`
/// of a fixed step before step 0, a value of the past, as it is when the text
/// names that step. In a specification such a read refuses the formula.
inline thread_local bool reads_before_start_are_past = false;

/// How often a start at step 0 (start_reads_at_zero) wrote a statement about a
/// step before the lookback out. constant_at_step_zero keeps the formula of a
/// constant as it is when none was: its statements then say all they say from
/// their deepest lookback on.
inline thread_local size_t early_steps_written = 0;

/// The deepest lookback beside the formula that a start at step 0
/// (start_reads_at_zero) reads: the first steps are written out up to it, also
/// for a formula that reads less far back itself. The values of an expression
/// are decided as one formula, whose clauses start at the deepest lookback of
/// all of them.
inline thread_local int32_t start_lookback_beside = 0;

/// Sets start_lookback_beside for its lifetime.
struct start_lookback_beside_scope {
	const int32_t saved = start_lookback_beside;
	explicit start_lookback_beside_scope(int32_t k) {
		start_lookback_beside = k;
	}
	~start_lookback_beside_scope() { start_lookback_beside = saved; }
	start_lookback_beside_scope(const start_lookback_beside_scope&) = delete;
	start_lookback_beside_scope& operator=(
		const start_lookback_beside_scope&) = delete;
};

/// The extent of a shift that sets start_reads_at_zero_on.
struct start_reads_at_zero_scope {
	bool saved = start_reads_at_zero_on;
	start_reads_at_zero_scope() { start_reads_at_zero_on = true; }
	~start_reads_at_zero_scope() { start_reads_at_zero_on = saved; }
	start_reads_at_zero_scope(const start_reads_at_zero_scope&) = delete;
	start_reads_at_zero_scope& operator=(
		const start_reads_at_zero_scope&) = delete;
};

/// A comparison that reads before step 0 at a fixed step where the start at
/// step 0 (start_reads_at_zero) could not fold it away, in a formula that a
/// sat, unsat or valid command takes. The comparison as written gets one
/// truth value of its own there (README "Lookback initialization"). The
/// pass writes it as `o__zero_<n>[0] = 1` on a fresh output, n its index in
/// zero_open_marks, at a place of known polarity in a formula whose
/// statements are in negation normal form. The command fixes each mark to
/// the value that makes the formula strongest (valid) or weakest (sat,
/// unsat) and accepts only the verdict that then holds for every choice:
/// T for valid and unsat, F for sat. Any other verdict is refused, naming
/// every read left open. The command knows a mark by the name of its
/// stream (name), which the passes after this one keep, and not by the
/// tree the pass built, which a later pass of the parse may rebuild. The
/// name is reserved (is_reserved_stream_name): a stream the command names
/// with it as written is refused before a mark could stand for it, as any
/// other command refuses a formula that still holds a mark.
struct zero_open_mark {
	std::string read;      ///< the read before step 0, as written
	long long step = 0;    ///< the step it is read at
	bool positive = true;  ///< the comparison is read positively there
	std::string name;      ///< the mark's stream, `o__zero_<n>`
	long long lookback = 0; ///< how many steps back it reads
};

/// The marks the parse of the current command line made, in the order the
/// pass made them; emptied before each line is read and after its commands
/// ran (repl_evaluator::run_commands).
inline thread_local std::vector<zero_open_mark> zero_open_marks;

/// The prefix of the name of a mark's stream.
inline constexpr const char* zero_open_mark_prefix = "o__zero_";

/// The proposition of an LTLf skeleton that holds on the finite trace.
inline constexpr const char* ltl_alive_prop = "__alive";

/// The hidden output stream that is 1 at every step of a finite trace. A
/// comparison that can read past the end is guarded by a read of it at the
/// same distance (guard_reads_outside_trace), so that a step past the end makes
/// the comparison false (a plain read) or true (a starred read) whatever
/// the normalizer later does to the comparison itself.
inline constexpr const char* ltl_alive_stream = "o__ltl_alive";

/// Whether @p name is a hidden stream of the finite-trace guards.
inline bool is_ltl_guard_stream(const std::string& name) {
	return name == ltl_alive_stream;
}

/**
 * @brief Set when a feasibility check of the synthesis pipeline gave no
 * answer, so an UNREALIZABLE verdict may rest on a guess.
 *
 * Per thread; each reader opens an ltl_verdict_scope first and reports an
 * UNREALIZABLE result as undecided when the flag is set.
 */
inline thread_local bool ltl_verdict_undecided = false;

/** @brief Number of ltl_verdict_scope objects alive on this thread. */
inline thread_local size_t ltl_verdict_scope_depth = 0;

/**
 * @brief Whether the current decision has already warned that the literals
 * of an always-satisfiable output algebra are assumed non-empty.
 *
 * Cleared when the outermost ltl_verdict_scope opens, so each query says it
 * once, not once per process.
 */
inline thread_local bool ltl_assumption_said = false;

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
 * @brief Clears ltl_verdict_undecided for one decision.
 *
 * On exit a nested scope passes its flag on to the enclosing one, and the
 * outermost scope clears it, so one query's undecided check never reaches
 * the next.
 */
struct ltl_verdict_scope {
	bool outer_undecided = ltl_verdict_undecided;
	ltl_verdict_scope() {
		if (!ltl_verdict_scope_depth) ltl_assumption_said = false;
		++ltl_verdict_scope_depth;
		ltl_verdict_undecided = false;
	}
	~ltl_verdict_scope() {
		const bool nested = --ltl_verdict_scope_depth;
		ltl_verdict_undecided = nested
			&& (outer_undecided || ltl_verdict_undecided);
	}
	ltl_verdict_scope(const ltl_verdict_scope&) = delete;
	ltl_verdict_scope& operator=(const ltl_verdict_scope&) = delete;
};

/**
 * @brief Why an UNREALIZABLE verdict is undecided, from the flag of the
 * current ltl_verdict_scope; nullopt when it is not set.
 * @return The cause, worded for "unrealizable only because <cause>".
 */
inline std::optional<std::string> ltl_verdict_unknown_cause() {
	if (ltl_verdict_undecided) return "a feasibility check gave no answer";
	return std::nullopt;
}

/**
 * @brief The UNKNOWN message of an UNREALIZABLE verdict that rests on
 * @p cause.
 */
inline std::string ltl_verdict_unknown_message(const std::string& cause) {
	return "UNKNOWN: unrealizable only because " + cause
		+ "; realizability could not be decided";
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
 * @brief Read by no route: no algebra synthesises its formulas
 * propositionally any more, so every formula gets the abstraction and the
 * game skeleton of the data game. The execution of a specification with
 * hidden witness streams still clears it.
 */
inline thread_local bool ltl_propositional_synthesis = true;

/**
 * @brief How many decisions each route of decide_ltl_aba_realizable ended
 * on this thread, by name: the Tau fixpoints ("fixpoints"), the parts of a
 * split ("parts"), the exact abstraction ("exact abstraction"), the data
 * game ("data game on codes", "data game on formulas") and, where the data
 * game is undecided or has no arena, the abstraction and its refinement
 * ("abstraction"). A run counts the strategy of the abstraction it plays,
 * or takes the values of its constants from, there ("abstraction
 * strategy"). A verdict of the direct fixpoint route, and a strategy a run
 * plays from it, count as "direct fixpoints" (fixpoint_route.h).
 * Only counted, never read by a decision: the differential test of
 * `ltl-alg A`, `B` and `D` against the default routing
 * (test_qlt_route_differential) reports from it which route decided each
 * formula.
 */
inline thread_local std::map<std::string, size_t> ltl_route_tally;

/// Counts in ltl_route_tally one decision that @p route ended.
inline void count_ltl_route(const char* route) { ++ltl_route_tally[route]; }

/**
 * @brief Set while the game of a revision is built that starts from values
 * the run already played: a clause reads them at its first step, so the
 * skeleton gives no clause the warm-up of its lookback and guards no
 * literal by it. The step guards of time constraints still count steps.
 */
inline thread_local bool ltl_skeleton_without_warm_up = false;

/// A formula is asked or played with its undecided parts replaced
/// (with_undecided_parts_as) only when it has fewer of them than this. The question
/// that replaces them sets it to their number, so each question inside another has
/// fewer, and there is a last one. A constant of type tau is a question of its own
/// (own_question_scope).
inline thread_local size_t undecided_parts_below
	= std::numeric_limits<size_t>::max();
struct undecided_parts_scope {
	const size_t outer = undecided_parts_below;
	explicit undecided_parts_scope(size_t parts) {
		undecided_parts_below = parts; }
	~undecided_parts_scope() { undecided_parts_below = outer; }
	undecided_parts_scope(const undecided_parts_scope&) = delete;
	undecided_parts_scope& operator=(const undecided_parts_scope&) = delete;
};

/**
 * @brief Set while the game of a revision made after step 0 is built. Its
 * formula is played from the step of the revision, and the decision of a
 * revision (is_tau_formula_sat at that step) applies only the identities of
 * rewrite_past_over_future that hold at every step, so
 * ltl_to_safety_formula_full applies only those too.
 */
inline thread_local bool ltl_played_from_later_step = false;

/**
 * @brief Set while the interpreter plays the games of the candidates of a
 * revision (plan_data_game_update), and while it solves a revised
 * specification again at a reset (data_game_step_provider::reset_from_start):
 * the strategy builder asks the data game first also over an exact
 * abstraction, so an accepted candidate runs, prints and is revised later as
 * the revised specification, not as the safety formula of one ltlsynt
 * strategy for it.
 */
inline thread_local bool ltl_revision_planned = false;

/**
 * @brief Set while one part of a compositional decision is decided or
 * played, so the part is not split again and its clauses keep the scope they
 * have in the whole formula.
 */
inline thread_local bool ltl_compositional_part = false;

/// Sets ltl_compositional_part while it lives, when @p part holds.
struct ltl_part_scope {
	const bool saved = ltl_compositional_part;
	explicit ltl_part_scope(bool part = true) {
		if (part) ltl_compositional_part = true;
	}
	~ltl_part_scope() { ltl_compositional_part = saved; }
	ltl_part_scope(const ltl_part_scope&) = delete;
	ltl_part_scope& operator=(const ltl_part_scope&) = delete;
};

/// Where a formula reads more than this many stream positions and splits, a
/// run plays each part by itself, also without `ltl-compositional`, and the
/// LTL pipeline decides the parts first: one game over all of them grows
/// exponentially with the parts. A smaller formula runs as one game, so its
/// outputs are those of that game. The direct fixpoint route decides a verdict
/// part by part at any size. Not a limit: when the parts leave the verdict open
/// the whole formula is tried, and the other way round, so it orders the two
/// ways and changes no verdict.
inline constexpr size_t ltl_split_verdict_above = 8;

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_ABA_LIMITS_H__
