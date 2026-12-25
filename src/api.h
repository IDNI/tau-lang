// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file api.h
 * @brief Public C++ API for Tau: parsing, normalisation, satisfiability, solving, and execution.
 *
 * All operations are exposed as static methods on `api<node>`. Callers typically
 * create a type alias `using tau_api = api<node<BAs...>>` and call through it.
 * Every operation returns a `result<T>`: a value on success, or a structured
 * error/diagnostics report on failure (see `tau_diagnostics.h`).
 *
 * Threading contract: the API mutates shared parser settings, pretty-printer
 * flags, definition registries, and other caches without synchronization.
 * Treat the public API, interpreter, and REPL integration as single-threaded
 * unless callers provide their own external serialization.
 *
 * The interface is not stable yet: names and results can still change.
 */

// TODO (LOW) add non string api for execution?
// TODO (MEDIUM) parsing with `bool simplify = true` argument

#ifndef __IDNI__TAU__API_H__
#define __IDNI__TAU__API_H__

#include "interpreter.h"
#include "program_set.h"
#include "tau_diagnostics.h"
#include "tau_memory_budget.h"
#include "reset_hooks.h"

#include <cstdint>
#include <span>

namespace idni::tau_lang {

/// Operator-preference strengthening order for `api::apply_preferences`.
/// Defined in preferences.h, which a caller building one includes; only a
/// reference crosses the api boundary.
struct preference_order;

/**
 * @brief Identifies a named I/O stream at a specific discrete time point.
 */
struct stream_at {
	std::string name;    ///< Stream identifier.
	size_t time_point;   ///< Discrete time index.

	auto operator<=>(const stream_at& other) const = default;
};

/**
 * @brief Empties the tree caches when the scope changed a semantic option.
 *
 * The normalizer and the other tree caches are keyed on the formula alone,
 * so a result computed under the old options would otherwise answer for the
 * new ones. Every api setter of such an option opens one; a caller that
 * writes an option by another route (a BA option set directly) opens its own.
 * Open it only between units of work, where no reference into a cache is
 * held.
 */
template <NodeType node>
struct option_change_guard {
	/// Record the fingerprint of the semantic options.
	option_change_guard();
	/// Empty the tree caches (`tree::clear_caches`) when the fingerprint
	/// differs from the one recorded.
	~option_change_guard();
	option_change_guard(const option_change_guard&) = delete;
	option_change_guard& operator=(const option_change_guard&) = delete;
private:
	/// Fingerprint recorded on entry.
	uint64_t before;
};

/**
 * @brief I/O stream remapping options passed to `api::get_interpreter`.
 */
struct interpreter_options {
	input_streams_remap  input_remaps;  ///< Redirect named input streams.
	output_streams_remap output_remaps; ///< Redirect named output streams.
};

/**
 * @brief One-time setup for @p node: the BDD backend and the grammar's
 * dynamic type names. Call before the first parse; it replaces a direct
 * `bdd_init<Bool>()` call.
 *
 * Registers the core type names (`nat`, `untyped`, `bool`) and every type
 * name of the pack as dynamic `type_name` terminals, and makes a type a
 * spec declares parse as a `type_name` for the rest of that spec. A second
 * call only re-runs `bdd_init<Bool>()`. The result carries the report of
 * the dynamic type name registration.
 */
template <NodeType node>
[[nodiscard]] result<void> tau_init();

/// Main public API for the Tau language engine.
///
/// All operations are exposed as static methods on a class template
/// parameterized by the node type.  This allows callers to alias the API
/// with their chosen Boolean-algebra pack:
/// @code
///   using tau_api = api<node<BAs...>>;
///   auto interp = tau_api::get_interpreter("G (o1[t] = 0).");
/// @endcode
///
/// The API is organized into the following groups:
///   - **Settings** — configure parser/printer behavior (charvar, indenting, …)
///   - **Parsing** — convert strings into internal tree representations (tref / htref)
///   - **Querying** — inspect parsed trees (is_term, is_formula, contains)
///   - **Definitions** — register and apply recursive definitions
///   - **Printing** — serialize trees back to strings
///   - **Substitution** — replace sub-expressions
///   - **Normal forms** — DNF, CNF, NNF, Boole normal form
///   - **Procedures** — simplification, normalization, quantifier elimination
///   - **Realizability** — LTL realizability and satisfiability checks
///   - **Solving** — find variable assignments satisfying a formula
///   - **Execution** — construct an interpreter and step through it
///
/// Every group provides three overload families:
///   1. **string** — accepts/returns `std::string` (convenience layer)
///   2. **tref** — operates on raw tree pointers (zero-copy, not GC-safe)
///   3. **htref** — operates on shared-pointer handles (GC-safe)
///
/// Every method returns a `result<T>` carrying either the value or a
/// structured diagnostics report (see `tau_diagnostics.h`). A call during
/// which a bdd node table fills returns an error and no value
/// (`messages::bdd_node_table_exhausted`); the next call runs normally
/// (see `with_budget` in `tau_memory_budget.h`).
template <NodeType node>
struct api {
	/// Tree type of the pack.
	using tau = tree<node>;
	/// Boost.Log severity taken by @ref set_severity.
	using severity_level = boost::log::trivial::severity_level;

	friend tau;

	// -----------------------------------------------------------------------
	// Global options
	// -----------------------------------------------------------------------
	/// Switch between single-char variable names ("charvar" mode, e.g. x, y)
	/// and multi-char variable names ("var" mode, e.g. foo, bar).
	/// Affects the tau grammar, every BA of the pack that declares a
	/// charvar switch, and the pretty printer.
	static void set_charvar(bool state);
	/**
	 * @brief Enable/disable the core master preprocessing switch
	 * (`preprocessing` in heuristics/preprocess_placement.h).
	 *
	 * This is the pipeline-scheduling gate core itself reads; a BA's own
	 * preprocessing pass (bv predicate blasting) also needs its own
	 * per-BA switch on -- see `bv-blasting` (bv_descriptor.tmpl.h's
	 * options()) -- so flipping this alone does not by itself turn a BA's
	 * pass on if that BA's own switch is off. To set every BA's own switch
	 * instead, without touching this master, use `pack_set_preprocessing`
	 * (ba_pack_traits.h).
	 */
	static void set_preprocessing(bool state);
	/**
	 * @brief Select where preprocessing may run (see `preprocess_site`).
	 *
	 * 0 = `per_leaf` (default), 1 = `per_block`,
	 * 2 = `per_formula`. An out-of-range value clamps to the default.
	 */
	static void set_preprocess_placement(int site);
	/**
	 * @brief Select what happens to a preprocessed formula (see `preprocess_mode`).
	 *
	 * 0 = `anti_prenex_result` (default: re-enter `anti_prenex` on the
	 * preprocessed formula), 1 = `defer` (rewrite only
	 * and leave the introduced quantifiers to the next resolve pass). An
	 * out-of-range value clamps to the default.
	 */
	static void set_preprocess_method(int mode);
	/**
	 * @brief Select where the cvc5 solver may be queried (see `solver_site`).
	 *
	 * 0 = `eager` (default), 1 = `per_closed_block`,
	 * 2 = `per_formula`. An out-of-range value clamps to the default.
	 */
	static void set_solver_placement(int site);
	/**
	 * @brief Select the cvc5 option set (see `cvc5_option_set`).
	 *
	 * Values follow the `cvc5_option_set` enumerators; an out-of-range
	 * value selects the default `ext_rewrite_no_models`. A change clears
	 * the verdicts of `bv_formula_sat_status`: `semantic_options_fingerprint`
	 * mixes the option set in.
	 */
	static void set_cvc5_options(int set);
	/**
	 * @brief Set the per-block Boole-decomposition split budget.
	 *
	 * Bounds the Shannon splits ONE block elimination may charge, across its
	 * whole recursion rather than along one path. Exhausting it costs
	 * precision, not soundness: the elimination takes its graceful re-wrap
	 * path and leaves the quantifier in place. 0 = unlimited (the default).
	 */
	static void set_block_max_splits(size_t n);
	/**
	 * @brief Set the anti-prenex driver's maximum round count.
	 *
	 * Bounds how many times the driver re-collects innermost blocks before
	 * giving up and returning the formula unprocessed, with a log line.
	 * 0 = unlimited (the default); convergence is normally reached in well
	 * under 20 rounds.
	 */
	static void set_block_max_rounds(size_t n);
	/**
	 * @brief Cap the DNF clauses `complete_quantifier_elimination` may
	 * distribute one quantifier scope into (estimated as the product of
	 * the scope's CNF factors' disjunct counts). Above the cap the
	 * quantifier is kept verbatim, with a log line. 0 = unlimited (the
	 * default).
	 */
	static void set_cqe_max_clauses(size_t n);
	/**
	 * @brief Above this many distinct variables a pure-equality bitvector
	 * partition goes to the pack solver instead of being squeezed per width
	 * and solved algebraically (`find_solution`), whose Boole expansion is
	 * exponential in them (default 8; 0 = unlimited).
	 */
	static void set_lgrs_max_vars(size_t n);
	/**
	 * @brief Cap `blast_block`'s blast-then-re-enter nesting in
	 * anti-prenexing; 0 = unlimited (default). Real formulas use one level.
	 * Environment fallback `TAU_BV_BLASTDEPTH`.
	 */
	static void set_max_blast_reentry_depth(size_t n);
	/**
	 * @brief Operand-set size above which block squeezing declines and the
	 * general Boole decomposition runs instead; default 64, 0 = unlimited
	 * (always squeeze).
	 */
	static void set_block_squeeze_cap(size_t n);
	/**
	 * @brief Retired: the option of the definition-expansion passes has
	 * no effect; the expansion is not capped. Default 0.
	 */
	static void set_max_def_passes(size_t n);
	/**
	 * @brief Retired: the option of the recurrence-relation enumeration
	 * steps has no effect; the enumeration is not capped. Default 0.
	 */
	static void set_max_enum_steps(size_t n);
	/**
	 * @brief Retired: the option of the untyped saturation probe of a
	 * residual recurrence reference has no effect; the check is a
	 * one-step match that always ends. Default 0 (no effect).
	 */
	static void set_max_probe_steps(size_t n);
	/**
	 * @brief Retired: the option of the rewrite-to-fixpoint rounds of
	 * `repeat_all` and `repeat_each` has no effect; the rewriting is not
	 * capped. Default 0.
	 */
	static void set_max_rewrite_rounds(size_t n);
	/**
	 * @brief Tree-node count floor before the interpreter's gc may
	 * trigger. Default 256, a tuned value rather than a cap; 0 = no floor,
	 * only the growth factor decides.
	 */
	static void set_gc_min_size(size_t n);
	/**
	 * @brief Growth factor of the interpreter's adaptive gc trigger; a
	 * sweep fires when the node count grew by this factor since the last
	 * sweep. Default 1.5; <= 0 turns off the growth-triggered sweeps (a store
	 * near the memory limit still sweeps).
	 */
	static void set_gc_growth_factor(double f);
	/**
	 * @brief The time limit of a command, in seconds; 0 sets none, the
	 * default (`time_limit_param`, global_limits.h). A command is an api
	 * call made outside any other, a REPL command, the setup of a run or
	 * one of its steps; the Spot tools and solver processes it starts get
	 * what is left of it. A command that reaches it fails with the error
	 * "time limit reached" and gives no verdict. Values above a year
	 * clamp.
	 */
	static void set_time_limit(size_t seconds);
	/**
	 * @brief The time an update of a run may take, in seconds; 0 sets none,
	 * the default (`update_time_limit_param`, global_limits.h). One that
	 * takes longer is refused (`update_refusal::failed`), and the step it
	 * came with is taken. Values above a year clamp.
	 */
	static void set_update_time_limit(size_t seconds);
	/**
	 * @brief The memory limit of a command, in MB; 0 sets none, the
	 * default (`memory_limit_param`, global_limits.h). It bounds what
	 * the command adds to the memory of the process, the interned tree
	 * store included, and all of the processes it runs; a command that reaches it fails with the error
	 * "memory limit reached" and gives no verdict, as does one where an
	 * allocation fails (with no limit set, "the machine ran out of
	 * memory").
	 */
	static void set_memory_limit(size_t megabytes);
	/// Live interned tree node count.
	static size_t tref_count();
	/**
	 * @brief Warn when an updated specification exceeds this many printed
	 * characters; 0 = off (default).
	 */
	static void set_spec_size_warn(size_t n);
	/**
	 * @brief The played steps a run keeps for its revisions: an update
	 * that reads an older step performs no update; 0 = every step,
	 * default 32.
	 */
	static void set_revision_history_steps(size_t n);
	/**
	 * @brief Retired: the option of the ∀∃-synthesis checks the k-ary
	 * consistency-subset walk may spend per atom group (LT-17) has no
	 * effect; the walk is not capped. Default 0.
	 */
	static void set_max_consistency_subsets(size_t n);
	/**
	 * @brief Bound the string-keyed synthesis caches and the verdict memos
	 * keyed on a start time (FIFO eviction); default 4096 entries,
	 * 0 = unbounded.
	 */
	static void set_cache_bound(size_t n);
	/**
	 * @brief Retired: the option of the ABA oracle's mixed-type coverage
	 * expansion has no effect; the expansion is not capped. Default 0.
	 */
	static void set_max_cover_products(size_t n);
	/**
	 * @brief Set the deprecated synthesis algorithm choice
	 * (`ltl_algorithm_param`); default `"auto"`, and the empty string
	 * reads as `auto` too. `"A"`, `"B"` and `"D"` print a one-time
	 * warning and have no effect: the default routing decides.
	 * Case-insensitive; an unrecognised value is reported once and read
	 * as `auto`.
	 */
	static void set_ltl_algorithm(const std::string& alg);
	/**
	 * @brief Choose what one proposition of an LTL skeleton stands for
	 * (`ltl_propositions_param`, option `ltl-propositions`): `"atoms"`, one
	 * comparison over a stream; `"subformulas"`, one data subformula, a
	 * largest subformula without a temporal operator; `"hybrid"`, the
	 * default, a data subformula none of whose comparisons, or their
	 * negations, another proposition holds, and its comparisons otherwise.
	 * @param mode `"atoms"`, `"subformulas"` or `"hybrid"`.
	 * @return An error for any other word, which leaves the mode as it was.
	 */
	static result<void> set_ltl_propositions(const std::string& mode);
	/**
	 * @brief Retired: the option of the ABA-oracle refinement rounds of a
	 * realizability check (`ltl_max_refinement_rounds_param`) has no effect;
	 * the refinement is not capped. Default 0.
	 */
	static void set_ltl_max_refinement_rounds(size_t n);
	/**
	 * @brief Steps of the run that checks a realizable or satisfiable
	 * verdict (`ltl_self_check_steps_param`); a clause the run violates,
	 * a run that stops before its last step, or a program that cannot be
	 * built makes the answer an internal error (Tau contradicts itself); a
	 * time or memory limit met during the check gives its own error, and a
	 * program or setting it needs that is missing leaves the verdict
	 * unchecked, with a warning. 0 = no check, the default (the tests run
	 * with 64).
	 */
	static void set_ltl_self_check_steps(size_t n);
	/**
	 * @brief Most states of a strategy of ltlsynt, after the minimisation
	 * of `ltl-minimize-strategy` (`ltl_strategy_max_states_param`). Above
	 * it ltlsynt is asked again with `--simplify=bwoa-sat`, and a strategy
	 * still above it is used, with a warning: the verdict never depends on
	 * it. Default 0 = no bound.
	 */
	static void set_ltl_strategy_max_states(size_t n);
	/**
	 * @brief Over finite traces only: widest bitvector whose later fixed
	 * step, compared with step t inside since or trigger, is split into its
	 * values (`ltl_fixed_step_split_max_bits_param`); a wider one, and any
	 * other type, reads a held copy there, as every such fixed step does
	 * over infinite traces. Default 2, 0 = never split, read as at most 16.
	 */
	static void set_ltl_fixed_step_split_max_bits(size_t n);
	/**
	 * @brief Retired: `ltl-max-game-aps` (`ltl_max_game_aps_param`) has
	 * no effect; the product game it capped is gone.
	 * Default 30, which is also the most; 0 reads 30.
	 */
	static void set_ltl_max_game_aps(size_t n);
	/**
	 * @brief Retired: the option of the strategy paths the multi-step window
	 * oracle examines per check (`ltl_window_max_paths_param`) has no effect;
	 * the walk is not capped. Default 0.
	 */
	static void set_ltl_window_max_paths(size_t n);
	/**
	 * @brief Most intersections a program-set expression with a union is
	 * decided as, one by one (`program_set_max_disjuncts_param`); past it
	 * the expression is decided as one specification. Default 64,
	 * 0 = never split.
	 */
	static void set_program_set_max_disjuncts(size_t n);
	/**
	 * @brief Retired: the option of the observation props whose impossible
	 * joint values the synthesis skeleton assumes away
	 * (`ltl_max_observations_param`) has no effect; they are not capped.
	 * Default 0.
	 */
	static void set_ltl_max_observations(size_t n);
	/**
	 * @brief Retired: the options of the bounds of the Mealy view a
	 * data-game strategy is played through (`data_game_mealy_max_states` /
	 * `data_game_mealy_max_edges`) have no effect; the view of a program's
	 * strategy is not bounded. Default 0.
	 */
	static void set_ltl_mealy_max_states(size_t n);
	/// @copydoc set_ltl_mealy_max_states
	static void set_ltl_mealy_max_edges(size_t n);
	/**
	 * @brief Most edges of a Mealy view `tau gen` / `tau compile` carries
	 * as a table (`compile_max_table_edges`); a larger strategy is solved
	 * as the program runs. 0 carries none. Default 400.
	 */
	static void set_compile_max_table_edges(size_t n);
	/**
	 * @brief Retired: the option of the seconds the cmake build of
	 * `tau compile` may take (`compile_build_timeout`) has no effect; the
	 * build ends by itself or at the time or memory limit of the command.
	 * Default 0.
	 */
	static void set_compile_build_timeout(size_t seconds);
	/**
	 * @brief Seconds one quantifier elimination may take, whoever asks for
	 * it: a normalization, `qelim` or the API
	 * (`anti_prenexing::time_limit_sec`). Past it a quantifier left makes
	 * a normalization answer UNKNOWN, and `qelim` and the API return it
	 * with a warning. Default 0, 0 = no limit.
	 */
	static void set_normalize_timeout(size_t seconds);
	/**
	 * @brief Cap on the BDD nodes the syntactic variable simplification
	 * builds to tell whether a Boolean function depends on a variable
	 * (`bf_dependence_max_nodes`); past it the question is left open.
	 * Default 65536, 0 = unlimited.
	 */
	static void set_bf_dependence_max_nodes(size_t n);
	/**
	 * @brief Most nodes of a formula a debug or trace line prints
	 * (`log_max_nodes`), counting a shared subterm once per occurrence; a
	 * larger formula prints as its size. Default 10000, 0 = unlimited.
	 */
	static void set_log_max_nodes(size_t n);
	/**
	 * @brief Deprecated, no effect: set `pwr-semantic` (see
	 * `pwr_semantic_fallback`); OFF by default. Turning it on prints a
	 * one-time warning; the default fast-mode revision revises.
	 */
	static void set_pwr_semantic_fallback(bool on);
	/**
	 * @brief Decide and run the parts of a conjunction that share no
	 * output each for itself (`ltl_compositional_param`); OFF by default.
	 */
	static void set_ltl_compositional(bool on);
	/**
	 * @brief Merge the bisimilar states of each strategy ltlsynt returns
	 * (`ltl_minimize_strategy_param`); OFF by default.
	 */
	static void set_ltl_minimize_strategy(bool on);
	/**
	 * @brief Check each strategy ltlsynt returns against its formula and
	 * ask its other constructions when it does not satisfy it
	 * (`ltl_verify_strategy_param`); OFF by default.
	 */
	static void set_ltl_verify_strategy(bool on);
	/**
	 * @brief Propagate the constants a step formula determines before its
	 * paths are enumerated (`interpreter::definitional_propagation`); ON
	 * by default.
	 */
	static void set_step_definitional_propagation(bool on);
	/**
	 * @brief Revise a specification that defines its outputs one after the
	 * other rule by rule (`interpreter::revision_by_rule`); OFF by default.
	 */
	static void set_revision_by_rule(bool on);
	/// Enable or disable indented pretty-printing of tree output.
	static void set_indenting(bool state);
	/// Enable or disable support-component factoring of the Tau-BA
	/// constant/valid tests (tau_ba.tmpl.h). On by default, and the option
	/// `ba-component-factoring` writes the same field. A pack without tau
	/// ignores it.
	static void set_ba_component_factoring(bool state);
	/// Cap the decided Tau-BA rows whose key tree is kept alive across the
	/// interpreter's sweep, oldest released first (0 = no pinning;
	/// tau_ba.h). Default 4096; the option `ba-decision-pins` writes the
	/// same field.
	/// A pack without tau ignores it.
	static void set_ba_decision_pins(size_t n);

	// -----------------------------------------------------------------------
	// Runtime limits read back
	// -----------------------------------------------------------------------
	// Each getter returns the effective value of the limit its setter of the
	// same name sets. A cap reads 0 when unlimited, as its setter takes it.
	// Each line names the default and what 0 reads as.
	/// The effective per-block Boole-decomposition split budget
	/// (default and 0 = unlimited).
	static size_t get_block_max_splits();
	/// The effective anti-prenex driver's round cap
	/// (default and 0 = unlimited).
	static size_t get_block_max_rounds();
	/// The effective DNF clause cap of `complete_quantifier_elimination`
	/// (default and 0 = unlimited).
	static size_t get_cqe_max_clauses();
	/// The effective variable count above which a bitvector equality partition
	/// goes to the pack solver (default 8, 0 = unlimited).
	static size_t get_lgrs_max_vars();
	/// The effective blast-then-re-enter nesting cap (`TAU_BV_BLASTDEPTH`;
	/// default and 0 = unlimited).
	static size_t get_max_blast_reentry_depth();
	/// The effective operand-set size above which block squeezing declines
	/// (default 64, 0 = unlimited).
	static size_t get_block_squeeze_cap();
	/// The value set by `set_max_def_passes`, which has no effect
	/// (default 0).
	static size_t get_max_def_passes();
	/// The value set by `set_max_enum_steps`, which has no effect
	/// (default 0).
	static size_t get_max_enum_steps();
	/// The value set by `set_max_probe_steps`, which has no effect
	/// (default 10000).
	static size_t get_max_probe_steps();
	/// The value set by `set_max_rewrite_rounds`, which has no effect
	/// (default 0).
	static size_t get_max_rewrite_rounds();
	/// The effective interpreter gc's tree-node floor
	/// (default 256, 0 = no floor).
	static size_t get_gc_min_size();
	/// The effective interpreter gc's growth factor
	/// (default 1.5, <= 0 = no growth-triggered sweep).
	static double get_gc_growth_factor();
	/// The time limit of a command in seconds (default 0 = none).
	static size_t get_time_limit();
	/// Seconds an update of a run may take (`update-time-limit`).
	static size_t get_update_time_limit();
	/// The memory limit of a command in MB (default 0 = none).
	static size_t get_memory_limit();
	/// The effective updated-spec size warning threshold
	/// (default and 0 = off).
	static size_t get_spec_size_warn();
	/// The effective number of played steps a run keeps for its
	/// revisions (default 32, 0 = every step).
	static size_t get_revision_history_steps();
	/// The effective consistency-subset check cap per atom group
	/// (default 4096, 0 = unlimited).
	static size_t get_max_consistency_subsets();
	/// The effective bound of the string-keyed synthesis caches and the
	/// verdict memos keyed on a start time (default 4096, 0 = unbounded).
	static size_t get_cache_bound();
	/// The effective oracle's mixed-type coverage cap
	/// (default 256, 0 = unlimited).
	static size_t get_max_cover_products();
	/// The effective deprecated synthesis algorithm choice (default and an
	/// unrecognised value read `"auto"`): `"A"`, `"B"`, `"D"` or `"auto"`.
	static std::string get_ltl_algorithm();
	/// What one proposition of an LTL skeleton stands for: `"atoms"`,
	/// `"subformulas"` or `"hybrid"` (default).
	static std::string get_ltl_propositions();
	/// The effective ABA-oracle refinement round cap
	/// (default 64, 0 = unlimited).
	static size_t get_ltl_max_refinement_rounds();
	/// The steps of the self-check of a realizable verdict (default 0, off).
	static size_t get_ltl_self_check_steps();
	/// The bound on the states of a strategy (default 0 = no bound).
	static size_t get_ltl_strategy_max_states();
	/// The widest bitvector a fixed step is split for (default 2).
	static size_t get_ltl_fixed_step_split_max_bits();
	/// The value of the retired `ltl-max-game-aps` (default 30; no effect).
	static size_t get_ltl_max_game_aps();
	/// The effective window oracle's path cap
	/// (default 4096, 0 = unlimited).
	static size_t get_ltl_window_max_paths();
	/// The most intersections a program-set union is decided as
	/// (default 64, 0 = never split).
	static size_t get_program_set_max_disjuncts();
	/// The value of the retired observation prop cap (default 0).
	static size_t get_ltl_max_observations();
	/// The value of the retired Mealy view state bound (default 0).
	static size_t get_ltl_mealy_max_states();
	/// The value of the retired Mealy view edge bound (default 0).
	static size_t get_ltl_mealy_max_edges();
	/// The effective Mealy table edge bound of `tau gen` / `tau compile`
	/// (default 400, 0 = no table).
	static size_t get_compile_max_table_edges();
	/// The value of the retired build timeout option of `tau compile`; it
	/// has no effect (default 0).
	static size_t get_compile_build_timeout();
	/// The effective time limit of the quantifier elimination of one
	/// normalization in seconds (default 0, 0 = no limit).
	static size_t get_normalize_timeout();
	/// The effective BDD node cap of the variable-dependence test
	/// (default 65536, 0 = unlimited).
	static size_t get_bf_dependence_max_nodes();
	/// The node cap of a formula in a log line (default 10000,
	/// 0 = unlimited).
	static size_t get_log_max_nodes();
	/// The Tau-BA decision pin cap (`ba-decision-pins`; default
	/// 4096, 0 = no pinning; 0 in a pack without tau).
	static size_t get_ba_decision_pins();

	/// A numeric runtime limit addressed by name, as the bindings enumerate
	/// them: `name` is its setter's and getter's name without the `set_` /
	/// `get_` prefix.
	struct count_limit {
		/// Setter/getter name without the prefix.
		const char* name;
		/// The `set_<name>` setter.
		void (*set)(size_t);
		/// The `get_<name>` getter.
		size_t (*get)();
	};
	/// Every numeric runtime limit with a `size_t` setter and getter above,
	/// in declaration order. The span refers to a static table, valid for
	/// the whole process.
	static std::span<const count_limit> count_limits();
	/// Enable or disable ANSI color highlighting in pretty-printed output.
	static void set_highlighting(bool state);
	/// Print the type of every variable and constant in pretty-printed
	/// output (`print-types` of the command line and the REPL).
	static void set_print_types(bool state);
	/// Enable or disable ANSI colour in engine output, the same switch
	/// the CLI exposes as --color. Off makes diagnostics plain text.
	static void set_colors(bool state);
	/// Whether the engine may use the standard streams of the process: its
	/// messages are printed, an output stream without a remap prints its
	/// values and an input stream without one asks for them on the console.
	/// On from the start, as the `tau` program uses them. A host that owns
	/// the streams turns it off: an interpreter built from then on returns
	/// its outputs only, a step that needs an input nobody gave says so
	/// (code::invalid_state), and each message goes to the handler of
	/// set_message_handler(), or nowhere without one.
	static void set_console(bool on);
	/// The value set_console() set.
	static bool get_console();
	/// The function that takes the messages of the engine, by severity,
	/// while the console is off (set_console). It runs inside the call that
	/// gives the message, on its thread, and must not call the engine.
	static void set_message_handler(logging::message_handler handler);
	/// Set the Boost.Log severity threshold. Messages below this level
	/// are suppressed.
	static void set_severity(severity_level level);

	// -----------------------------------------------------------------------
	// Switches and modes read back
	// -----------------------------------------------------------------------
	// Each getter returns the value its setter of the same name sets.
	/// Whether variable names are single characters (`charvar`).
	static bool get_charvar();
	/// The core master preprocessing switch (`preprocessing`).
	static bool get_preprocessing();
	/// Where preprocessing may run, as `set_preprocess_placement` takes it.
	static int get_preprocess_placement();
	/// What happens to a preprocessed formula, as `set_preprocess_method`
	/// takes it.
	static int get_preprocess_method();
	/// When the solver runs, as `set_solver_placement` takes it.
	static int get_solver_placement();
	/// The cvc5 option set, as `set_cvc5_options` takes it.
	static int get_cvc5_options();
	/// The value of the deprecated `pwr-semantic` (no effect).
	static bool get_pwr_semantic_fallback();
	/// Compositional LTL synthesis (`ltl-compositional`).
	static bool get_ltl_compositional();
	/// Minimization of a synthesized strategy (`ltl-minimize-strategy`).
	static bool get_ltl_minimize_strategy();
	/// Verification of a synthesized strategy (`ltl-verify-strategy`).
	static bool get_ltl_verify_strategy();
	/// Definitional propagation in a step
	/// (`step-definitional-propagation`).
	static bool get_step_definitional_propagation();
	/// Revision rule by rule (`revision-by-rule`).
	static bool get_revision_by_rule();
	/// Indented pretty-printing (`indenting`).
	static bool get_indenting();
	/// Tau-BA component factoring (`ba-component-factoring`); false in a
	/// pack without tau.
	static bool get_ba_component_factoring();
	/// ANSI color highlighting of pretty-printed output (`highlighting`).
	static bool get_highlighting();
	/// Whether pretty-printed output carries every type (`print-types`).
	static bool get_print_types();
	/// ANSI colour in engine output (`color`).
	static bool get_colors();
	/// The Boost.Log severity threshold.
	static severity_level get_severity();

	// -----------------------------------------------------------------------
	// Options by name
	// -----------------------------------------------------------------------
	// The options of the options repository: the core options
	// (`tau_options.h`) and the options of the algebras of the pack, which
	// `tau_init` declares. The options of the executable alone are not in
	// it.
	/// Set the option @p name from @p value, read and checked as the
	/// command line and the REPL read it (`true`/`false` for a flag, a
	/// count for a limit, a word or a text for the others). An unknown name
	/// or a value the option refuses is an error, and the option keeps its
	/// value.
	static result<void> set_option(const std::string& name,
		const std::string& value);
	/// The value of the option @p name as text, as the REPL's `get`
	/// prints it; an unknown name is an error.
	static result<std::string> get_option(const std::string& name);
	/// The names of every option of the options repository.
	static std::vector<std::string> option_names();

	// -----------------------------------------------------------------------
	// Parsing
	// ------------------------------------------------------------

	/// Parse a Boolean function (bf) term from a string.
	/// @param term   Source string in Tau syntax (e.g. "x & y").
	/// @param simplified  When true (default), infer BA types and apply
	///                    rewriting hooks after parsing.
	/// @return Parsed tree reference, or a structured error on parse failure.
	static result<tref> get_term(const std::string& term, bool simplified = true);
	/// @copydoc get_term
	/// @return GC-safe handle variant.
	static result<htref> geth_term(const std::string& term, bool simplified = true);

	/// Parse a well-formed formula (wff) from a string.
	/// @param formula  Source string in Tau syntax (e.g. "x = 0").
	/// @param simplified  When true, infer BA types and apply hooks.
	/// @return Parsed tree reference, or a structured error on parse failure.
	static result<tref> get_formula(const std::string& formula, bool simplified = true);
	/// @copydoc get_formula
	static result<htref> geth_formula(const std::string& formula, bool simplified = true);

	/// Parse a function definition (rec_relation with bf body).
	/// The input must parse as a rec_relation whose body is a bf or a ref.
	/// The definition is registered in the global definition store only
	/// once it is validated. @p simplified is not read: the definition is
	/// always parsed with type inference and hooks.
	/// @return Parsed tree, or a structured error if the body is not a bf/ref.
	static result<tref> get_function_def(const std::string& function_def, bool simplified = true);
	/// @copydoc get_function_def
	static result<htref> geth_function_def(const std::string& function_def, bool simplified = true);

	/// Parse a predicate definition (rec_relation with wff body).
	/// The input must parse as a rec_relation whose body is a wff or a ref.
	/// The definition is registered in the global definition store only
	/// once it is validated. @p simplified is not read, as for
	/// @ref get_function_def.
	/// @return Parsed tree, or a structured error if the body is not a wff/ref.
	static result<tref> get_predicate_def(const std::string& predicate_def, bool simplified = true);
	/// @copydoc get_predicate_def
	static result<htref> geth_predicate_def(const std::string& predicate_def, bool simplified = true);

	/// Parse an I/O stream definition (input_def or output_def).
	/// @return Parsed and trimmed tree, or a structured error on failure.
	static result<tref> get_stream_def(const std::string& stream_def);
	/// @copydoc get_stream_def
	static result<htref> geth_stream_def(const std::string& stream_def);

	/// Parse a full Tau specification (may contain definitions,
	/// stream declarations, and a main formula terminated by '.').
	/// @return Parsed spec tree, or a structured error on failure.
	static result<tref> get_spec(const std::string& spec);
	/// get_spec() without the construction hooks: types inferred, every
	/// literal kept as written, for the procedures that decide or run it
	/// (sat, realizable, valid, get_interpreter, unsat_core), which keep
	/// the warm-up of each clause (pin_written_warm_ups) and fold it
	/// themselves.
	static result<tref> get_spec_as_written(const std::string& spec);
	/// @copydoc get_spec
	static result<htref> geth_spec(const std::string& spec);

	/// Parse a recursive definition (rec_relation) and register it
	/// in the global definitions store, checked as @ref add_definition
	/// checks one. With @p simplified false it is read and stored raw,
	/// and typed for the check only.
	/// @return Parsed tree, or a structured error on failure.
	static result<tref> get_definition(const std::string& definition, bool simplified = true);
	/// @copydoc get_definition
	static result<htref> geth_definition(const std::string& definition, bool simplified = true);

	/// Parse input as a spec first; if that fails, try parsing as a bf term.
	/// Useful for REPL-style input where the user may type either.
	/// @p simplified applies to the term fallback only; the spec's parse
	/// errors are reported only when the term parse fails too.
	/// @return Parsed tree, or a structured error if neither parse succeeds.
	static result<tref> get_spec_or_term(const std::string& expression, bool simplified = true);
	/// @copydoc get_spec_or_term
	static result<htref> geth_spec_or_term(const std::string& expression, bool simplified = true);

	/// Parse input as either a wff or a bf term (single production rule).
	/// A wff gets its io_vars classified as @ref get_formula does.
	/// @return Parsed and trimmed tree, or a structured error on failure.
	static result<tref> get_formula_or_term(const std::string& expression, bool simplified = true);
	/// @copydoc get_formula_or_term
	static result<htref> geth_formula_or_term(const std::string& expression, bool simplified = true);

	/// Register a definition from pre-parsed head and body tree nodes.
	/// Both are converted to htref internally and added to the global
	/// definitions store. Before that the definition is typed against the
	/// registered ones (a raw head and body for this check only; they are
	/// stored as given) and checked against them: a type error, a case
	/// whose argument types disagree with the registered cases of its
	/// family, or a call that can never match the definition it calls
	/// (an offset-free call to an indexed family and a call to a predicate
	/// included) refuses it with a type_error and leaves the store as it
	/// was.
	/// A definition of a head already registered replaces it, and a case of a
	/// recurrence (`h[n](x)`) the definitions without an index of its name.
	/// @return The 1-based definition id (>0) on success (AP1-6: ids are
	///         1-based precisely so the first definition is distinguishable
	///         from failure), or a structured error if either argument is
	///         nullptr or the definition is refused. The ids count the
	///         definitions in their order: one that is taken out moves up
	///         those behind it.
	static result<size_t> add_definition(tref head, tref body);
	/// Drop every registered definition, stream declaration and stream
	/// type. A decision on text and an interpreter built from text leave
	/// no stream type behind. Reading a specification (get_spec, tau_spec),
	/// infer, simplify and the normal forms do, and so does an interpreter
	/// built from a tau_spec, also when it fails: a host that then types
	/// the same stream differently (o5:bv[16], then o5:bv[24]) must reset
	/// in between. Interpreters already built keep their own I/O context.
	static void reset_definitions();
	/**
	 * @brief Return the process to a fresh state: drop the definitions (as
	 * @ref reset_definitions), empty the caches, and free every interned
	 * tree node that no `htref` holds.
	 *
	 * Options and limits keep their values. The interning pools -- BA
	 * types, BA constants and the BDD stores of the algebras -- are kept,
	 * since the values still held index into them. The store of the Tau
	 * term BDDs frees the diagrams no `term_handle` holds, and the atoms
	 * only they named.
	 *
	 * Destroy every interpreter first: an interpreter holds raw trefs the
	 * sweep cannot see. A value kept across the call must be an `htref`
	 * (a `term_handle` for a term BDD); a raw `tref` into a freed node
	 * dangles.
	 * @return The number of tree nodes freed.
	 */
	static size_t reset();

	/// Whether reset() ran after @p i was built. @p i then holds freed
	/// nodes, and destroying it is the only safe use left.
	static bool released(const interpreter<node>& i);

	// -----------------------------------------------------------------------
	// Querying
	// ------------------------------------------------------------

	/// Check whether @p expression (or any of its descendants) contains
	/// a node of nonterminal type @p nt.  Uses a pre-order DFS. A null
	/// expression contains nothing.
	static bool contains(tref expression, typename node::type nt);
	/// @copydoc contains(tref,typename node::type)
	static bool contains(htref expression, typename node::type nt);

	/// Whether @p expression parses as a bf term: false when get_term()
	/// does not parse it. A call refused or stopped (a full bdd node table,
	/// a limit reached) is an error, not an answer.
	static result<bool> is_term(const std::string& expression);
	/// Return true if the root node of @p expression is flagged as a term;
	/// false for a null expression.
	static bool is_term(tref expression);
	/// @copydoc is_term(tref)
	static bool is_term(htref expression);

	/// Whether @p expression parses as a wff, as is_term(const std::string&).
	static result<bool> is_formula(const std::string& expression);
	/// Return true if the root node of @p expression has type wff; false
	/// for a null expression.
	static bool is_formula(tref expression);
	/// @copydoc is_formula(tref)
	static bool is_formula(htref expression);

	// -----------------------------------------------------------------------
	// Using definitions
	// -----------------------------------------------------------------------

	/// Apply a single recursive definition to an expression.
	/// Same as @ref apply_defs with a one-element set: the definition
	/// applies to this call only.
	/// @return The rewritten expression, or a structured error on parse failure.
	static result<std::string> apply_def(
		const std::string& def,
		const std::string& expression);
	/// Apply a single definition tree to an expression tree.
	/// Internally wraps it in a singleton set and calls apply_defs().
	static result<tref> apply_def(tref def, tref expression);
	/// @copydoc apply_def(tref,tref)
	static result<htref> apply_def(htref def, htref expression);

	/// Apply a set of recursive definitions to an expression.
	/// Each definition's head/body pair is added to the expression's own
	/// rec_relations (a spec's definitions), then `nso_rr_apply` rewrites
	/// the main formula. The definitions registered in the global store are
	/// not applied; @ref apply_all_defs applies those. The tref and htref
	/// overloads skip a null or non-rec_relation definition. The string
	/// overload parses each definition as @ref get_definition does, without
	/// registering it in the global store, and fails on the first one that
	/// does not parse; it reads @p expression untyped, so a call still
	/// matches an untyped definition head, and returns the main formula of
	/// a spec. It reads the definitions without the heads of the
	/// registered ones, and @p expression with the heads of the given
	/// ones alone, so a registered definition of the same name does not
	/// type them. A call is typed against the head of the definition it
	/// calls, as @ref simplify types a call of a registered one, so a call
	/// whose argument is typed (`f(z:sbf)`) matches an untyped head
	/// (`f(x) := ...`); so is a call an expansion brings in (`c(x) :=
	/// f(x)` called as `c(z:sbf)`, or each level of a recursion), and the
	/// definitions are applied again to it while a call is retyped; an
	/// expansion that keeps growing runs until a limit of the command is
	/// reached, as the REPL's does. A parameter whose annotation a
	/// definition read raw keeps as written (`f(x:sbf)`) is typed as
	/// written. A definition whose parameter is left untyped is first
	/// copied once for each combination of types the typed arguments of its
	/// calls give it, the copy's body typed with them, so the calls its
	/// expansion makes match it inside a fixed point calculation too
	/// (`g(z:sbf)` with `g[0](x) := x = 0` and `g[n](x) := g[n-1](x)` is
	/// `z = 0`, and `g(z:sbf) && g(w:tau)` is `z = 0 && w = 0`, as the REPL
	/// gives them); a quantified variable of the name of a parameter keeps
	/// its own type. A definition whose body has a free variable other
	/// than its parameters (`f(x) := x = y`), or calls one that has, is not
	/// copied, and applies as the definitions given. An error names a
	/// copy as the definition it was copied from. A call
	/// whose argument's type does not unify with a typed
	/// parameter of its definition (a bare family `x:bv` takes a `bv[8]`
	/// argument, and the expansion is typed `bv[8]`), and an expansion
	/// that gives a parameter arguments of two types, are a type_error,
	/// as the REPL refuses them.
	/// @return The rewritten expression, or a structured error on failure
	///         (invalid_argument for a null expression, type_error for a
	///         call its definition's parameter types refuse,
	///         solver_error when the expansion of the calls it brings in
	///         comes back to an earlier formula).
	static result<std::string> apply_defs(
		const std::set<std::string>& defs,
		const std::string& expression);
	/// @copydoc apply_defs(const std::set<std::string>&,const std::string&)
	static result<tref> apply_defs(subtree_set<node> defs, tref expression);
	/// @copydoc apply_defs(const std::set<std::string>&,const std::string&)
	static result<htref> apply_defs(const std::set<htref>& defs, htref expression);

	/// Apply all globally registered definitions, together with the
	/// expression's own (a spec's definitions), to an expression. A call
	/// of a registered definition is typed against its head, and refused,
	/// as @ref apply_defs types and refuses a call of a definition given
	/// to it.
	/// @return The rewritten expression, or a structured error on failure
	///         (invalid_argument for a null expression, type_error for a
	///         call its definition's parameter types refuse).
	static result<std::string> apply_all_defs(
		const std::string& expression);
	/// @copydoc apply_all_defs(const std::string&)
	static result<tref> apply_all_defs(tref expression);
	/// @copydoc apply_all_defs(const std::string&)
	static result<htref> apply_all_defs(htref expression);

	// -----------------------------------------------------------------------
	// Printing
	// ------------------------------------------------------------

	/// Pretty-print @p expression to the output stream @p os.
	/// Returns @p os for chaining.  If @p expression is nullptr, nothing
	/// is written.
	static std::ostream& print(std::ostream& os, tref expression);
	/// @copydoc print(std::ostream&,tref)
	static std::ostream& print(std::ostream& os, htref expression);

	/// Serialize @p expression to a string.  Returns "" if nullptr.
	static std::string to_str(tref expression);
	/// @copydoc to_str(tref)
	static std::string to_str(htref expression);

	// -----------------------------------------------------------------------
	// Substitution
	// -----------------------------------------------------------------------

	/// Replace every occurrence of @p that in @p expression with @p with.
	/// All three arguments must be either all terms or all formulas;
	/// mismatched types or a null argument are an invalid_argument error.
	static result<std::string> substitute(
		const std::string& expression,
		const std::string& that,
		const std::string& with);
	/// @copydoc substitute(const std::string&,const std::string&,const std::string&)
	static result<tref> substitute(tref expression, tref that, tref with);
	/// @copydoc substitute(const std::string&,const std::string&,const std::string&)
	static result<htref> substitute(htref expression, htref that, htref with);

	/** @brief Apply all substitutions in @p that_with to @p expression
	 * simultaneously: every match is found against the original
	 * expression and no pair's replacement is re-matched by another. */
	static result<std::string> substitute(
		const std::string& expression,
		const std::map<std::string, std::string>& that_with);
	/** @brief Apply all substitutions in @p that_with to @p expression
	 * simultaneously: every match is found against the original
	 * expression and no pair's replacement is re-matched by another.
	 * Each pair is checked as the single-pair overload checks it, and two
	 * structurally equal keys are an invalid_argument error. */
	static result<tref> substitute(tref expression, std::map<tref, tref> that_with);
	/** @brief Apply all substitutions in @p that_with to @p expression
	 * simultaneously: every match is found against the original
	 * expression and no pair's replacement is re-matched by another. */
	static result<htref> substitute(
		htref expression,
		std::map<htref, htref> that_with);

	// -----------------------------------------------------------------------
	// Normal forms
	// ------------------------------------------------------------

	/// Convert an expression to Boole normal form.
	/// Applies all definitions first, then rewrites. Works on both
	/// bf terms and wff formulas.
	static result<std::string> boole_normal_form(
		const std::string& expression);
	/// @copydoc boole_normal_form(const std::string&)
	static result<tref> boole_normal_form(tref expression);
	/// @copydoc boole_normal_form(const std::string&)
	static result<htref> boole_normal_form(htref expression);

	/// Convert an expression to disjunctive normal form (DNF).
	/// Dispatches to bf or wff DNF depending on the root node type.
	static result<std::string> dnf(const std::string& expression);
	/// @copydoc dnf(const std::string&)
	static result<tref> dnf(tref expression);
	/// @copydoc dnf(const std::string&)
	static result<htref> dnf(htref expression);

	/// Convert an expression to conjunctive normal form (CNF).
	/// Dispatches to bf or wff CNF depending on the root node type.
	static result<std::string> cnf(const std::string& expression);
	/// @copydoc cnf(const std::string&)
	static result<tref> cnf(tref expression);
	/// @copydoc cnf(const std::string&)
	static result<htref> cnf(htref expression);

	/// Convert an expression to negation normal form (NNF).
	/// For wff: pushes negation inward via De Morgan's laws.
	/// For bf: pushes negation into sub-terms.
	static result<std::string> nnf(const std::string& expression);
	/// @copydoc nnf(const std::string&)
	static result<tref> nnf(tref expression);
	/// @copydoc nnf(const std::string&)
	static result<htref> nnf(htref expression);

	/// Convert a wff to order normal form (ONF) with respect to @p var.
	/// @p var is a variable, or a bf wrapping one; it is NOT a formula and
	/// is passed through untouched. Unlike the other normal forms this one
	/// does not run `simplify` on the expression: inference there can give
	/// the formula's own variables a BA type, which would stop them
	/// matching the caller's untyped @p var.
	static result<std::string> onf(const std::string& formula,
						const std::string& var);
	/// @copydoc onf(const std::string&, const std::string&)
	static result<tref> onf(tref formula, tref var);
	/// @copydoc onf(const std::string&, const std::string&)
	static result<htref> onf(htref formula, htref var);

	/// Convert a formula to prenex normal form (PNF): its quantifiers
	/// moved to its front, each with a name of its own, over a matrix
	/// with no `all` or `ex`. Like `nnf` it simplifies the formula and
	/// applies its definitions first. A quantifier cannot be moved over
	/// or out of `always`, `sometimes` or another temporal operator
	/// without changing how Tau reads the formula: a formula with both
	/// reports `code::unsupported_operation`. A term, or a
	/// null argument, reports `code::invalid_argument`.
	static result<std::string> pnf(const std::string& formula);
	/// @copydoc pnf(const std::string&)
	static result<tref> pnf(tref formula);
	/// @copydoc pnf(const std::string&)
	static result<htref> pnf(htref formula);

	/// Convert an expression to minimal normal form (MNF): a reduced DNF
	/// with `!=` atoms presented as negated equalities.
	/// Dispatches to bf or wff MNF depending on the root node type.
	static result<std::string> mnf(const std::string& expression);
	/// @copydoc mnf(const std::string&)
	static result<tref> mnf(tref expression);
	/// @copydoc mnf(const std::string&)
	static result<htref> mnf(htref expression);

	// -----------------------------------------------------------------------
	// Procedures
	// ------------------------------------------------------------

	/// Apply cheap non-local simplifications to a bf term, including
	/// symbolic clause contradiction detection.
	static result<std::string> syntactic_term_simplification(
		const std::string& term);
	/// @copydoc syntactic_term_simplification(const std::string&)
	static result<tref> syntactic_term_simplification(tref term);
	/// @copydoc syntactic_term_simplification(const std::string&)
	static result<htref> syntactic_term_simplification(htref term);

	/// Apply cheap non-local simplifications to a wff, including
	/// symbolic clause contradiction and simple equality reasoning.
	static result<std::string> syntactic_formula_simplification(
		const std::string& formula);
	/// @copydoc syntactic_formula_simplification(const std::string&)
	static result<tref> syntactic_formula_simplification(tref formula);
	/// @copydoc syntactic_formula_simplification(const std::string&)
	static result<htref> syntactic_formula_simplification(htref formula);

	/// Fully normalize a bf term: apply definitions, resolve
	/// recursive relations, and produce a canonical form.
	/// @return Normalized term, or a structured error if input is not a bf.
	static result<std::string> normalize_term(const std::string& term);
	/// @copydoc normalize_term(const std::string&)
	static result<tref> normalize_term(tref term);
	/// @copydoc normalize_term(const std::string&)
	static result<htref> normalize_term(htref term);

	/// Fully normalize a wff formula: apply definitions, resolve
	/// recursive relations, and produce a canonical form via the
	/// normalizer pipeline.
	/// @return Normalized formula, or a structured error if input is not a wff.
	static result<std::string> normalize_formula(const std::string& fm);
	/// @copydoc normalize_formula(const std::string&)
	static result<tref> normalize_formula(tref fm);
	/// @copydoc normalize_formula(const std::string&)
	static result<htref> normalize_formula(htref fm);

	/// Push quantifiers inward and eliminate what can be eliminated
	/// (anti-prenex transformation), after simplifying the formula.
	static result<std::string> anti_prenex(const std::string& fm);
	/// @copydoc anti_prenex(const std::string&)
	static result<tref> anti_prenex(tref fm);
	/// @copydoc anti_prenex(const std::string&)
	static result<htref> anti_prenex(htref fm);

	/// Push quantifiers inward and eliminate what can be eliminated. All
	/// definitions are applied first and the result simplified:
	/// simplifying first types the calls, and a typed call no longer
	/// matches an untyped definition head. A quantifier left is returned
	/// in place, with a warning.
	static result<std::string> eliminate_quantifiers(const std::string& fm);
	/// @copydoc eliminate_quantifiers(const std::string&)
	static result<tref> eliminate_quantifiers(tref fm);
	/// @copydoc eliminate_quantifiers(const std::string&)
	static result<htref> eliminate_quantifiers(htref fm);

	/// Check if a specification is realizable (∃ winning system strategy).
	/// Merges top-level G-conjuncts before normalization; unsat(fm)
	/// implies unrealizable(fm), so a non-full-LTL formula sat() decides
	/// unsatisfiable is rejected without running the LTL realizability
	/// pipeline. A specification `run` refuses as the user's error, a
	/// stream named with a reserved internal prefix or a free variable, is
	/// refused first, with the error `run` gives (code::invalid_argument).
	/// A term of type tau is the set of programs it denotes: it is
	/// realizable when the set is nonempty, decided as its compiled
	/// expression (program_set_realizable), as `E != 0` decides it.
	static result<bool> realizable(const std::string& spec);
	/// @copydoc realizable(const std::string&)
	static result<bool> realizable(tref spec);
	/// @copydoc realizable(const std::string&)
	static result<bool> realizable(htref spec);
	/**
	 * @brief Whether @p spec has a program that starts after the steps
	 * whose values @p played gives.
	 *
	 * @p played is a conjunction of equations of a stream at a fixed step
	 * with a value, `i1[0] = 1 && o1[0] = 0`. The last step it names is the
	 * last one played, and @p spec is read as an update that takes effect at
	 * the next one: `o1[t-1]` and `o1[-1]` read the played values, and
	 * `[t = 0]` is its own first step. A stream takes the type either text
	 * gives it.
	 * @return The verdict, or an error where @p played is another formula or
	 * gives two values to one step, or where @p spec can depend on a value it
	 * does not give (code::invalid_argument).
	 */
	static result<bool> realizable_after(const std::string& spec,
		const std::string& played);
	/**
	 * @brief realizable() of @p spec, without its check of the user's
	 * input (run_accepts): for a specification Tau built from an input
	 * already checked, such as the core unsat_core found or the bit
	 * specification of an AIGER export.
	 *
	 * The streams Tau names itself, a program set's hidden streams (w_ps...)
	 * and the marker of a kept warm-up (o__warmup), bear the names `run`
	 * refuses from the user, so such a specification is not checked again.
	 */
	static result<bool> decide_realizable(tref spec);
	/**
	 * @brief Whether `run` takes @p spec as far as the errors of the user
	 * go that it refuses a specification for before it builds a program
	 * (get_interpreter(tau_spec&)): a stream of @p spec as written, its
	 * main formula and every definition given with it, called or not,
	 * that bears a name Tau keeps for its own streams, and a free
	 * variable: with @p normal_form one that the normal form `run` builds
	 * its program from leaves free, else one of @p spec as it is written.
	 *
	 * realizable() and unsat_core() of realizability ask with the normal
	 * form, sat(), valid(), valid_spec() and unsat_core() of
	 * satisfiability without: they decide formulas `run` need not take.
	 * Each asks once, of the input the user gave, and refuses such a
	 * specification before it decides it, with the error `run` gives: the
	 * same code (invalid_argument) and offending name. Every stream of
	 * @p spec is read as the
	 * user's: what Tau builds of the input (a program set's compiled
	 * specification, a prepared formula with the marker of a kept warm-up)
	 * is decided by decide_realizable() and its kin, unchecked. A term of
	 * type tau (the set of programs it denotes), which `run` reads itself,
	 * is taken.
	 * The REPL's `ltl` asks both before it explains a specification.
	 * @return true; `run`'s error for a refused specification, and the
	 * error `run` gives where it cannot build that normal form.
	 */
	static result<bool> run_accepts(tref spec, bool normal_form);
	/**
	 * @brief The AIGER circuit (`aag`) of a controller for the spec file
	 * text @p spec (definitions, then the main formula), whose streams
	 * must all be bv[1] (see aiger_of): its inputs and outputs are
	 * the input and output streams. An error outside that fragment, for an
	 * unrealizable spec, and without Spot.
	 */
	static result<std::string> aiger(const std::string& spec);
	/**
	 * @brief The formula of the spec file text @p spec that aiger and
	 * `tau gen --machine` synthesize a controller of: the main formula with
	 * its definitions applied, as realizable decides it
	 * (realizability_target_of of the prepared formula). The bit game
	 * holds a formula with past operators only at every step, as
	 * realizable does. The text is first checked as realizable checks it (run_accepts), as
	 * written: a refused name that simplification would fold away is
	 * refused too.
	 */
	static result<tref> bit_spec(const std::string& spec);
	/// The formula realizable(spec) decides: the spec simplified with the
	/// warm-ups it is written with, its always statements merged into one
	/// always part, then normalized. The REPL's `ltl` explains this one.
	static result<tref> realizability_target(tref spec);
	/// The formula the decision procedures get from a prepared spec:
	/// realizability_target() after its prefix. The self-check reads the
	/// clauses of a realizable verdict in it.
	static result<tref> realizability_target_of(tref prepared);

	/**
	 * @brief Compile a program-set expression (program_set.h): a term
	 * whose constants are specifications, `'` the complement of a set of
	 * programs, `&` the intersection, `|` the union, `^` the symmetric
	 * difference. The term is a term over constants of type tau
	 * (`{A}:tau & {B}:tau'`), each the set of programs that realize its
	 * specification. The term is read as written, so it is built with the
	 * construction hooks off (use_hooks_guard).
	 * @param term A `bf` of type tau.
	 * @return The compiled specification with its hidden streams, or the
	 * error of a term that is no such expression.
	 */
	static result<program_set_compiled<node>> program_set_compile(tref term);
	/// @copydoc program_set_compile(tref)
	static result<program_set_compiled<node>> program_set_compile(
		const program_set_expr<node>& expr);
	/**
	 * @brief Whether the set of programs @p expr denotes holds one, by one
	 * game on the runs of its literals (fixpoint_route_nonempty). No stream
	 * is added to them, and there is no program to run after a verdict.
	 * @param expr The expression.
	 * @return The verdict, or nullopt when this way does not give one.
	 */
	static result<std::optional<bool>> program_set_by_runs(
		const program_set_expr<node>& expr);
	/**
	 * @brief The values of the uninterpreted constants of @p expr for which
	 * its set of programs holds one, by the game of program_set_by_runs
	 * (fixpoint_route_nonempty_for).
	 * @param expr The expression.
	 * @return Exactly these values as a formula over the constants, or
	 * nullopt when this way does not give them.
	 */
	static result<std::optional<tref>> program_set_values_by_runs(
		const program_set_expr<node>& expr);

	/**
	 * @brief Whether a program-set expression denotes a nonempty set: some
	 * causal program is in it. Decided as the realizability of the
	 * compiled specification (program_set_compile); realizable(tref),
	 * sat(tref) and their cores ask this for a term of type tau, and
	 * valid(tref) asks it of the complement. A union
	 * or a symmetric difference over inputs is decided as its
	 * intersections (program_set_intersections), each alone over the
	 * inputs of the whole: T at the first nonempty one, F when each is
	 * empty, and the whole compiled specification when one gives no
	 * verdict and none is nonempty. An intersection with no parameter, at
	 * most one complement, and always statements that read every stream
	 * at step t is decided per group of the output streams they write
	 * (api_detail::program_set_output_groups): nonempty when the
	 * complement breaks on one group and every other group is nonempty.
	 * One with several complements is nonempty when it is with each of
	 * them alone, and is decided so. It is decided whole over finite
	 * traces, where a strategy is asked for, and where a literal reads a
	 * step before 0, an uninterpreted constant or `this`, calls a
	 * definition or holds a constant of type tau
	 * (api_detail::program_set_single_complements).
	 * @param term A `bf` of type tau, built with the hooks off.
	 * @return `true` iff the set has a program, or an error when the
	 * expression is refused or the verdict could not be obtained.
	 */
	static result<bool> program_set_realizable(tref term);
	/// @copydoc program_set_realizable(tref)
	static result<bool> program_set_realizable(
		const program_set_expr<node>& expr);
	/**
	 * @brief program_set_realizable with the parameters in @p values
	 * fixed to them (program_set_with_values). A parameter without a
	 * value stays the uninterpreted constant it is.
	 * @param term A `bf` of type tau, built with the hooks off.
	 * @param values The value of each fixed parameter, keyed by its
	 * constant (program_set_parameter::constant, or the `bf` that
	 * `build_bf_uconst` builds for the name and type).
	 * @return `true` iff the set has a program under those values, or an
	 * error when the expression is refused or the verdict could not be
	 * obtained.
	 */
	static result<bool> program_set_realizable(tref term,
		const subtree_map<node, tref>& values);
	/// @copydoc program_set_realizable(tref, const subtree_map<node, tref>&)
	static result<bool> program_set_realizable(
		const program_set_expr<node>& expr,
		const subtree_map<node, tref>& values);

	/// Check if a specification is unrealizable.  Equivalent to
	/// negating realizable(spec).
	static result<bool> unrealizable(const std::string& spec);
	/// @copydoc unrealizable(const std::string&)
	static result<bool> unrealizable(tref spec);

	/// Append to @p r, the result of a realizability check of @p spec,
	/// one warning per operation without an exact value that a run of
	/// @p spec reaches: a division or remainder by 0, and under bv
	/// widening a subtraction below 0 or a shift by a variable amount that
	/// pushes bits out. A run reaches it when some trace of @p spec has a
	/// step where the case holds and the atom the operation stands in is
	/// true, so the atom reads the value Tau gives the operation there; a
	/// guarded operation (`i2 != 0 && o1 = i1 / i2 || ...`) does not warn.
	/// For a realizable @p spec the warning says whether a controller can
	/// avoid the case. A specification is checked as its main formula,
	/// its definitions applied. A case whose check gives no verdict warns
	/// that it could not be decided; the reports of the checks join @p r
	/// with no message of theirs printed. Off with `overflow-warnings`; at
	/// most overflow_warnings_max operations are checked. The REPL's
	/// `realizable` and `unrealizable` and the string API call it.
	static void add_overflow_warnings(tref spec, result<bool>& r);
	/// Append to @p r, the result of a satisfiability check of @p spec, a
	/// hint when the verdict is false and @p spec holds a `sometimes` or a
	/// negated `always` whose body reads an input: either asks for every
	/// input sequence, and the programs with some input sequence reaching
	/// χ are the complement of a set, `{ always !χ }:tau'`. The REPL's `sat`
	/// calls it.
	static void add_sometimes_input_hint(tref spec, result<bool>& r);
	/// @copydoc unrealizable(const std::string&)
	static result<bool> unrealizable(htref spec);

	/// Check satisfiability as README "Satisfiability" defines it: for
	/// all inputs there exist outputs at each step, quantified in time
	/// order, such that the formula holds. Input streams are read
	/// universally under `sometimes` too, so `sometimes i1[t] = 1` is
	/// unsatisfiable. For full LTL the verdict is realizability, and
	/// realizable(fm) implies sat(fm). A spec root (what get_spec yields)
	/// is unwrapped to its main formula with its definitions applied. A
	/// call of a registered definition (get_definition) is applied too, in
	/// a formula as in a spec root, as unsat, valid and realizable do.
	/// Merges top-level G-conjuncts before checking. A formula that reads
	/// `t` outside every temporal operator is refused as too open, as the
	/// REPL refuses it, a tree passed here too (run_accepts): no implicit
	/// `always` is read into a formula, and a conjunct without a future
	/// operator is read at step 0 only. A formula
	/// without a verdict is an error that names why, never false: a
	/// refusal, the user's error, the time or memory limit of the command,
	/// the configuration error `code::not_found` that names `nlang-api-key`
	/// when the nlang oracle has no key, or the error of the oracle that
	/// names why it did not answer. An error that says the formula could
	/// not be decided (one whose message starts with "UNKNOWN:" is a
	/// `code::solver_error`) remains only for the cases the README names
	/// as not decided: a data quantifier
	/// around a temporal operator (Known LTL limitations) and a `{ }`
	/// constant whose condition on an uninterpreted constant is not
	/// computed (Uninterpreted constants).
	/// A stream named with a reserved internal prefix is refused with the
	/// error `run` gives, and so is a formula with a free variable as
	/// written, a variable or a function: it is quantified, or written as
	/// the uninterpreted constant <:x>. unsat, valid, valid_spec and
	/// unsat_core refuse it as well; `solve` solves for free variables.
	/// A term of type tau is the set of programs it denotes, and sat asks
	/// whether it is nonempty (sat means realizable), as realizable()
	/// decides it.
	static result<bool> sat(const std::string& formula);
	/// @copydoc sat(const std::string&)
	static result<bool> sat(tref formula);
	/// sat() past its simplify/flatten prefix, for callers (realizable)
	/// that already simplified and flattened `fm`.
	static result<bool> sat_prepared(tref fm);
	/// @copydoc sat(const std::string&)
	static result<bool> sat(htref formula);

	/// Check unsatisfiability.  Equivalent to negating sat(formula).
	static result<bool> unsat(const std::string& formula);
	/// @copydoc unsat(const std::string&)
	static result<bool> unsat(tref formula);
	/// @copydoc unsat(const std::string&)
	static result<bool> unsat(htref formula);

	/// Check validity: true iff no trace violates the formula (every
	/// input stream read as an output). Merges top-level G-conjuncts, then
	/// checks via valid_spec(). The cases the README names as not decided
	/// yet give an error that says the formula could not be decided (see
	/// sat()).
	/// A term of type tau is the set of programs it denotes, valid when
	/// every program is in it: when its semantic complement is empty.
	static result<bool> valid(const std::string& formula);
	/// @copydoc valid(const std::string&)
	static result<bool> valid(tref formula);
	/// @copydoc valid(const std::string&)
	static result<bool> valid(htref formula);

	/// Check if T (tautology) implies the normalized formula with every
	/// input stream read as an output, i.e. whether no trace violates it.
	/// This is the underlying validity check used by valid().
	static result<bool> valid_spec(const std::string& spec);
	/// @copydoc valid_spec(const std::string&)
	static result<bool> valid_spec(tref spec);
	/// @copydoc valid_spec(const std::string&)
	static result<bool> valid_spec(htref spec);

	/**
	 * @brief A minimal set of the top-level conjuncts of @p spec that is
	 * already unsatisfiable (@p realizability false) or unrealizable
	 * (@p realizability true, the default).
	 *
	 * The conjuncts are the operands of the main formula's top-level `&&`,
	 * with `always (A && B)` split into `always A` and `always B`
	 * (G distributes over conjunction). Every checked subset keeps the
	 * one start of the always part: each of its conjuncts is checked from
	 * the deepest lookback of the whole always part, so dropping a
	 * conjunct does not start the others earlier. Both properties are
	 * then monotone in the conjunct set, so a deletion pass that drops a
	 * conjunct whenever the rest still conflicts ends on a subset-minimal
	 * core: n + 1 decisions for n conjuncts.
	 *
	 * The string overload parses a full specification (definitions,
	 * trailing '.'), as get_interpreter does, and over infinite traces
	 * starts every statement at step 0, as the specification sat and
	 * realizable take (README "Lookback initialization"): `always o1[t] =
	 * 1` meets `o1[0] = 0` at step 0. A specification whose read before
	 * step 0 is not decided by that rule is refused, naming the read, and
	 * gets no core. The conjuncts are those the start at step 0 writes:
	 * `always B` over a lookback k counts as its instances at the steps
	 * before k and `always ([t > k-1] -> B)`, each of which holds the same
	 * from any start up to k. The tref overload decides @p spec as given,
	 * as sat(tref) and realizable(tref) do.
	 *
	 * A term of type tau (a spec whose main part is one) is a set of
	 * programs, with or without @p realizability: its core is a
	 * subset-minimal part of the operands of its top intersections whose
	 * intersection is empty, each as written (never the conjuncts of its
	 * compiled specification, which name hidden streams).
	 *
	 * @return The core in source order; empty when @p spec is satisfiable
	 *         (realizable). An error when the whole spec gets no verdict.
	 *         A sub-check that gets no verdict keeps its conjunct and adds
	 *         a warning: the core then still conflicts but may not be
	 *         minimal.
	 */
	static result<std::vector<std::string>> unsat_core(
		const std::string& spec, bool realizability = true);
	/// @copydoc unsat_core(const std::string&,bool)
	static result<trefs> unsat_core(tref spec, bool realizability = true);

	// -----------------------------------------------------------------------
	// Solving
	// -----------------------------------------------------------------------

	/// Solve a formula for its free variables.
	/// Applies all definitions, then runs the solver.  Rejects formulas
	/// containing temporal quantifiers.
	/// @param formula  A wff. A name that it applies, that no quantifier binds
	///                 and that has no definition is a free Boolean function,
	///                 solved for as a free variable is: `f(0):sbf = 1`. The
	///                 value of one is a term in x1, x2, ..., its arguments,
	///                 under the key `f(x1, x2)`.
	/// @param mode     Solver strategy: general, maximum or minimum (see
	///                 `solver_mode`).
	/// @return A map from variable names (or trefs/htrefs) to their
	///         solution values, ordered by name for strings and by
	///         `subtree_less` on the trees for trefs and htrefs, or a
	///         structured error (code::unsat alone when no solution exists)
	///         on failure.
	static result<std::map<std::string, std::string>> solve(
		const std::string& formula,
		solver_mode mode = solver_mode::general);
	/// @copydoc solve(const std::string&,solver_mode)
	static result<subtree_map<node, tref>> solve(
		tref formula,
		solver_mode mode = solver_mode::general);
	/// Solve @p formula for its free @p variables as written, including
	/// coordinates removed by simplification. A free point that nothing
	/// constrains prevents a satisfiable system from having an extreme.
	/// With different types the order is the product order.
	static result<subtree_map<node, tref>> solve(
		tref formula,
		solver_mode mode,
		const trefs& variables);
	/// @copydoc solve(const std::string&,solver_mode)
	static result<subtree_htref_map<node, htref>> solve(
		htref formula,
		solver_mode mode = solver_mode::general);

	/// Compute the Least General Reproductive Solution (LGRS) for a
	/// Boolean equation.  The equation must be a single bf_eq equality
	/// with no non-Boolean operations, or a formula that folds to T or F:
	/// T gets the identity on the free variables of the argument (each
	/// mapped to itself; none when parsing folded it already), F gets
	/// code::unsat.
	/// @return A map from variables to their LGRS values, ordered as
	///         solve orders its map, or a structured error (code::unsat when
	///         no solution exists) on invalid input.
	static result<std::map<std::string, std::string>> lgrs(
		const std::string& equation);
	/// @copydoc lgrs(const std::string&)
	static result<subtree_htref_map<node, htref>> lgrs(htref equation);
	/// @copydoc lgrs(const std::string&)
	static result<subtree_map<node, tref>> lgrs(tref equation);

	// -----------------------------------------------------------------------
	// Execution
	// -----------------------------------------------------------------------

	/// Construct an interpreter from a Tau specification string.
	/// Parses, normalizes, and checks for free variables.  Returns a
	/// structured error on parse failure, normalization failure, if
	/// the normalized formula has free variables, or if the specification
	/// cannot be compiled (code::solver_error). A time constraint that
	/// never holds once its clause applies adds a warning. The streams of
	/// the specification, their types and the remaps of the options are the
	/// interpreter's own: the global io_context stays as it was. The
	/// overloads for a tree and a tau_spec write the remaps there, on
	/// success only. Every overload
	/// applies the registered definitions (get_definition) the
	/// specification calls, keeping its own for a head it defines, and
	/// the interpreter keeps the registered definitions as they are now:
	/// one registered later changes neither its steps nor a revision
	/// given to update() or can_extend().
	static result<interpreter<node>> get_interpreter(
		const std::string& spec);
	/// Construct an interpreter with explicit I/O stream remapping, which
	/// holds for this interpreter alone.
	static result<interpreter<node>> get_interpreter(
		const std::string& spec,
		interpreter_options& options);
	/// Construct an interpreter from a pre-parsed spec tree. Unlike the
	/// string and tau_spec overloads, it does not refuse a stream named
	/// with a reserved internal prefix: Tau runs the specifications it
	/// builds itself through it, such as a compiled program set with its
	/// hidden streams (w_ps...).
	static result<interpreter<node>> get_interpreter(
		tref spec);
	/// Construct an interpreter from a pre-parsed spec tree with options.
	static result<interpreter<node>> get_interpreter(
		tref spec,
		interpreter_options& options);
	/// Construct an interpreter from a parsed tau_spec object. While the
	/// temporary early-time warnings are on (early_time_warnings_on), a
	/// read before step 0 adds a warning (early_time_warning); so does the
	/// string overload, which parses into a tau_spec. A spec whose main was
	/// given by add(), and the tref overloads, have no tree as written and
	/// get none. The build runs on a copy of @p spec, whose build mode
	/// and tree as written stay as they were.
	static result<interpreter<node>> get_interpreter(
		tau_spec<node>& spec);
	/// Construct an interpreter from a parsed tau_spec with options.
	static result<interpreter<node>> get_interpreter(
		tau_spec<node>& spec,
		interpreter_options& options);

	/// Query which input streams the interpreter needs for its next step.
	/// @return A vector of (stream_name, time_point) pairs that must be
	///         provided to the step() call, or a structured error
	///         (code::internal_error) if the interpreter's initial spec
	///         never calculated.
	static result<std::vector<stream_at>> get_inputs_for_step(
		interpreter<node>& i);

	/// Advance the interpreter by one time step with explicit inputs.
	/// Parses each input value string into the appropriate BA constant,
	/// calls the interpreter's step, writes outputs, and processes any
	/// specification update stream. An entry for `this` is ignored; an
	/// input stream the context does not declare is a
	/// code::invalid_input_stream error, and a value that does not parse
	/// as its stream's type, or holds an open tau formula, is an error.
	/// A stream a value of a tau stream names without a type is the
	/// stream of @p i of that name, of its type (one namespace of
	/// streams); a value that annotates a stream or names an
	/// uninterpreted constant of @p i with another type is a
	/// code::type_error. An update that the
	/// step's update stream carries and that gives a stream or an
	/// uninterpreted constant of @p i another type is declined: the step
	/// is taken, and its outputs are returned with the type error as a
	/// warning. So is an update whose rule reads a time t outside every
	/// temporal operator, with the code::invalid_argument refusal that
	/// `update` gives such a revision.
	/// @param interactive  When true (default), reports code::invalid_state
	///   if the interpreter signals auto_continue=false (used by CLI tools
	///   to pause and prompt).  When false, outputs are always returned.
	/// @return A map from (stream_name, time_point) to output value
	///         strings, or a structured error (code::invalid_state when
	///         awaiting input or an interactive pause) on failure. After an
	///         error @p i is as it was, except for the interactive pause,
	///         which follows a step that was taken.
	static result<std::map<stream_at, std::string>> step(
		interpreter<node>& i,
		std::map<stream_at, std::string> inputs,
		bool interactive = true);

	/// Advance the interpreter by one time step without explicit inputs.
	/// Used when the specification has no input streams. Reports
	/// code::invalid_state if auto_continue is false. An update of the
	/// update stream that gives a stream another type is declined with a
	/// warning, as in step(i, inputs).
	static result<std::map<stream_at, std::string>> step(
		interpreter<node>& i);

	/// step(i), reading its inputs from the remapped streams as step(i)
	/// does, but never pausing: the outputs are always returned, as by
	/// step(i, inputs, false). For a caller that runs its own loop, such
	/// as a binding; a separate name, since an overload step(i, bool)
	/// would take over a call step(i, {}).
	static result<std::map<stream_at, std::string>> step_noninteractive(
		interpreter<node>& i);

	/**
	 * @brief Return @p i's current specification, serialized.
	 *
	 * Follows every update the interpreter has applied, so a caller that
	 * has to rebuild an interpreter can read this instead of scraping the
	 * "Updated specification" log line. Not the `u` output stream, which
	 * carries the incoming revision rather than the merged result. A
	 * fixed step the run has played carries the value played there. For a
	 * run that plays a formula which implies its specification, as beside a
	 * quantifier that is not decided, it is the specification.
	 */
	static std::string current_spec(const interpreter<node>& i);

	/**
	 * @brief Return @p i's spec revision counter.
	 *
	 * Bumped once per applied update, never on a rejected one nor on one the
	 * running specification already implies (last_update()), so a caller
	 * can tell that the merged specification changed without diffing it.
	 * `current_spec` also changes at an ordinary step, when the run plays a
	 * fixed step the specification names.
	 */
	static size_t spec_revision(const interpreter<node>& i);

	/**
	 * @brief What became of the update the last step(), update() or
	 * can_extend() of @p i was given: none, applied, unchanged or refused,
	 * with the reason of a refusal and the revision before and after it.
	 *
	 * After can_extend() it is what update() would answer. An update is
	 * `unchanged` only when the running specification was proved to imply
	 * it; with bitvector arithmetic the two are compared as written, so an
	 * update that adds nothing can then read `applied`. A step whose
	 * update stream u is 0 although a rule was given on an input u reads
	 * is `refused`. The report of the call keeps the sentences.
	 */
	static const update_result& last_update(const interpreter<node>& i);

	/// What take_step() did.
	struct step_outcome {
		/// An output as written, with the name of its type (`bv[8]`).
		struct value { std::string text, type; };
		/// The outputs of the step.
		std::map<stream_at, value> outputs;
		/// The inputs the step reads that were not given. When there are
		/// any, no step was taken and the interpreter is as it was.
		std::vector<stream_at> missing;
		/// What became of the update the step carried.
		update_result update;
	};

	/// The name of the type of each input stream of @p i, by the name of
	/// the stream (`bv[24]`, `tau`).
	static std::map<std::string, std::string> input_types(
		const interpreter<node>& i);

	/**
	 * @brief Take one step with @p inputs, the value of each input stream by
	 * its name.
	 *
	 * An input the step reads that is not given is named in
	 * `step_outcome::missing`, never filled in, and then nothing changes.
	 * An input the step does not read is taken as step() takes it.
	 * @return What the step did, or the error of step(), and then @p i is as
	 * it was: a step is taken with its outputs written and its update
	 * decided, or not at all, also when a limit stops it.
	 */
	static result<step_outcome> take_step(interpreter<node>& i,
		const std::map<std::string, std::string>& inputs);

	/**
	 * @brief What take_step() of @p i with @p inputs would do, without doing
	 * it: the outputs, the inputs that are missing and what would become of
	 * the update the step carries.
	 *
	 * The step is taken on a clone (clone()), which is then dropped. @p i
	 * and the types of the session stay as they were, also when a limit
	 * stops the query, and no stream is read or written.
	 */
	static result<step_outcome> query(interpreter<node>& i,
		const std::map<std::string, std::string>& inputs);

	/**
	 * @brief A second run that goes on from the step @p i is at.
	 *
	 * Given the same values, the two answer alike from there on, and nothing
	 * done to one changes the other. What never changes, such as a solved
	 * game, is shared, so a clone costs little.
	 *
	 * The clone has none of the streams of @p i. Its inputs come from the
	 * values given to step() or take_step() and its outputs are what those
	 * return; it opens no file, also not one that a later update names.
	 * @p options gives it streams of its own, by name.
	 * @return The clone, or an error when a stream of @p options cannot be
	 * opened.
	 */
	static result<interpreter<node>> clone(const interpreter<node>& i,
		const interpreter_options& options = {});

	/// The state @p i is in, to go back to with restore().
	static result<checkpoint<node>> checkpoint_of(const interpreter<node>& i);

	/**
	 * @brief Put @p i back into the state @p at, taken of @p i or of a clone
	 * of it: the step, the specification with its revisions, and the values
	 * the run remembers.
	 *
	 * The streams of @p i stay as they are: what was written stays written,
	 * and the steps after @p at are written again when they are taken again.
	 * @return An error, with @p i as it was, when @p at is of another run or
	 * a stream it names cannot be opened.
	 */
	static result<void> restore(interpreter<node>& i,
		const checkpoint<node>& at);

	/// Drive the interpreter through its full step loop (see
	/// interpreter::run_loop): steps until the spec is exhausted, input
	/// ends, or the user quits.
	/// @param quit_on_idle  When true, stop instead of prompting once the
	///   loop goes idle (matches the CLI's `-q`); when false (default),
	///   prompt interactively.
	/// @param step_report  Optional callback that takes the report of each
	///   step once it is done (interpreter::run_loop); without one, the
	///   warnings of a step print at the step and the rest is dropped.
	/// @return true when the loop ends; an error without a value
	///   (code::runtime_error) when a step fails.
	static result<bool> run(interpreter<node>& i, bool quit_on_idle = false,
		const std::function<void(report&&)>& step_report = {});

	/// Per-revision realisability pre-check: would merging `psi` with
	/// @p i's running spec keep it realisable?  Dry-runs the same planner
	/// `update` commits, without mutating @p i, and types `psi` as
	/// `update` does.
	/// @return The verdict, or a structured error if `psi` fails to parse,
	///         reads a time t outside every temporal operator (refused as
	///         too open, as update() refuses it), gives a stream or an
	///         uninterpreted constant another type than @p i does, or the
	///         check hits a broken invariant.
	static result<bool> can_extend(interpreter<node>& i,
		const std::string& psi);

	/// A statement an update would take something from, in words.
	struct lost_statement {
		/// The statement, as the first specification or an update gave it.
		std::string statement;
		/// The step it holds from.
		size_t since;
		/// Whether it holds as a whole today. Otherwise an earlier update
		/// has taken some of its steps, and this one would take more.
		bool held;
		/// The condition on inputs and earlier steps under which a run could
		/// break it, and cannot today; T for any step. Empty where a goal is
		/// involved, which no single step breaks.
		std::string where;
	};
	/// What an update would do.
	struct update_preview {
		/// What update() would answer.
		update_result update;
		/// The statements it would take something from, those that hold as a
		/// whole today first.
		std::vector<lost_statement> lost;
	};
	/**
	 * @brief What the update @p psi would break: what update() would answer,
	 * and the statements given so far that would no longer hold at each step
	 * where they hold today. Nothing changes in @p i; last_update() is as
	 * after can_extend().
	 *
	 * The answer costs a question for each statement about an output the
	 * update touches. A statement given twice is listed once.
	 * @return The answer, or an error as can_extend() gives one.
	 */
	static result<update_preview> preview(interpreter<node>& i,
		const std::string& psi);

	/// Apply a pointwise revision to @p i's running specification. A
	/// registered definition `psi` calls is read as it was when @p i was
	/// built (get_interpreter), here and in can_extend().
	/// The streams of `psi` are the streams of @p i (one namespace, one
	/// type per stream): a stream `psi` names without a type anywhere
	/// takes the type @p i gives it, so `always o1[t] = 1` revises the
	/// sbf stream o1 of a run of `o1[t]:sbf`; a stream @p i has no type
	/// for is `tau`, the default type. A stream that `psi` types otherwise
	/// than @p i does is a code::type_error naming the stream and both
	/// types, as `o1:tau in the update, o1:sbf in the run`. So is an
	/// uninterpreted constant of @p i that `psi` names with another type,
	/// tau when it gives none: `<:c>:tau in the update, <:c>:sbf in the
	/// run`.
	/// A revision is a specification: a time t that `psi` reads outside
	/// every temporal operator, as in `o2[t] = 1`, is too open, and is
	/// refused (code::invalid_argument) as the run of such a specification
	/// is; no implicit always is read into it. Write `always (...)` around
	/// it or use an absolute step.
	/// @return The verdict: true iff the revision was accepted and
	///         committed; false leaves @p i exactly as it was. The report
	///         carries the rejection reason, or the error: a parse error
	///         for `psi`, the refusal of a time t outside every temporal
	///         operator, or the type error above.
	static result<bool> update(interpreter<node>& i, const std::string& psi);

	/// Enumerate output assignments admissible at @p i's current step
	/// without advancing time.
	/// @param max_results  Upper bound on the number of enumerated
	///                     assignments.
	static result<std::vector<assignment<node>>> admissible_outputs(
		interpreter<node>& i, size_t max_results = 1024);

	/// The operator-approval hash @p i last committed via
	/// `interpreter::commit_realiser` (empty if none was ever committed).
	/// Cannot fail, so this returns the value plainly.
	static std::string approval_hash(const interpreter<node>& i);

	/// Reset @p i to time t=0 (interpreter::reset), as a command of its
	/// own: the time and memory limits apply to it, which may solve a
	/// restarted strategy again, and a failed allocation or a full bdd
	/// node table is an error.
	static result<void> reset_interpreter(interpreter<node>& i);

	/// The name of the place that @p i stands at (interpreter::current_state), as a
	/// command of its own.
	static result<size_t> current_state(const interpreter<node>& i);

	/// The value of the accumulator @p name of @p i
	/// (interpreter::accumulator_state), as a command of its own.
	static result<std::string> accumulator_state(const interpreter<node>& i,
		const std::string& name);

	/// Up to @p n simple paths of @p i's strategy, longest first
	/// (interpreter::boundary_traces), as a command of its own: its
	/// search, exponential on some machines, ends at the time or memory
	/// limit with an error and no value.
	static result<std::vector<std::vector<size_t>>> boundary_traces(
		const interpreter<node>& i, int n, int max_length = 100);

	/// Strengthen a spec with operator preferences (lex-priority; see
	/// preferences.h). Parses @p spec, then applies the ordered
	/// preferences to its main formula, its definitions applied, dropping
	/// any that would make the spec unrealisable; the report names each
	/// dropped preference and says why it was dropped.
	/// @return The strengthened formula, serialized as a specification
	///         that parses again, or a structured error if @p spec fails
	///         to parse.
	static result<std::string> apply_preferences(const std::string& spec,
		const preference_order& po);

	/// Run BA type inference on an expression.  Infers types, canonizes
	/// quantifier IDs, unnests G-in-G, and checks for semantic errors.
	/// @param use_defaults  When true, apply default type rules.
	/// @return The inferred expression, or a structured error on type errors.
	static result<tref> infer(tref expr, bool use_defaults = true,
		std::optional<size_t> default_type = std::nullopt);

	/// Infer types and apply local simplifications (e.g. 1 & 0 → 0,
	/// canonical quantifier IDs, reget in post-order). A call of a
	/// registered definition (get_definition) stays a call, typed as its
	/// head is, so apply_all_defs() still applies it; so does a call that
	/// anti_prenex() or a syntactic simplification gives back.
	static result<std::string> simplify(const std::string& expr,
						bool use_defaults = true);
	/// @copydoc simplify(const std::string&,bool)
	static result<tref> simplify(tref expr, bool use_defaults = true);
	/// @copydoc simplify(const std::string&,bool)
	static result<htref> simplify(htref expr, bool use_defaults = true);
	/// simplify() without the construction hooks: types inferred, every
	/// literal kept as written.
	static result<tref> simplify_as_written(tref expr);
	/// The main formula of @p expr (a formula or a spec root) with the
	/// warm-up of each clause kept at its lookback as written
	/// (pin_written_warm_ups). With @p negate the clauses are read under
	/// a negation, for a procedure that decides the negation of @p expr.
	static result<tref> pin_main(tref expr, bool negate = false);
	/// simplify_as_written(), pin_main() and the construction hooks. The
	/// registered definitions (get_definition) that @p expr calls are typed
	/// with it: a formula or a term comes back with them applied, a spec
	/// root whose main is a formula with them among its own definitions,
	/// which it keeps for a head it defines itself. The prefix of the
	/// decision procedures: a formula or a term with a call that no
	/// definition applies to is refused (refuse_unresolved_calls).
	static result<tref> simplify_keeping_warm_ups(tref expr,
		bool negate = false);

private:
	/// Extract a normalized rr<node> from an expression tree.
	/// Handles both spec nodes (via tau_lang::get_nso_rr) and bare
	/// wff/bf nodes (via resolve_io_vars).
	static result<rr<node>> get_nso_rr(tref expr);
	/// The tail of both step() overloads: writes the outputs of
	/// @p stepped, returns the ones write() writes and runs the update the
	/// step carries. @p goes_on tells whether the run continues on its own.
	/// @p r holds the report of the step so far.
	static result<std::map<stream_at, std::string>> finish_step(
		interpreter<node>& i,
		result<std::map<stream_at, std::string>>&& r,
		result<typename interpreter<node>::step_result>&& stepped,
		bool& goes_on);
	/// A step of @p i as one command: @p step takes it and sets its
	/// argument to whether the run continues on its own. A step that fails
	/// is not taken (interpreter::whole_or_nothing). With @p pause, one that
	/// was taken and does not continue on its own is an error as well.
	template <typename F>
	static result<std::map<stream_at, std::string>> whole_step(
		interpreter<node>& i, bool pause, F&& step);
	/// The body of step(i) and step_noninteractive(i): a step whose
	/// inputs come from the remapped streams; @p pause as whole_step's.
	static result<std::map<stream_at, std::string>> step_from_streams(
		interpreter<node>& i, bool pause);
	/// get_spec(), with @p as_written choosing get_spec_as_written().
	/// @p facts places the facts about constants applied as operators.
	static result<tref> get_spec(const std::string& spec, bool as_written,
		bool check_time = false, typename tree<node>::facts_place facts
			= tree<node>::facts_place::refused);
	/// get_formula_or_term() without the construction hooks, for the
	/// decision procedures, which keep the warm-ups as written; an input
	/// that is no formula or term, a spec with definitions, reads through
	/// get_spec_as_written().
	static result<tref> parse_as_written(const std::string& expr,
		bool check_time = true, typename tree<node>::facts_place facts
			= tree<node>::facts_place::refused);
	/// True, with the reason in @p r, when the revision @p psi of
	/// can_extend() or update() has a free variable as written, with the
	/// registered definitions @p i was built with, which the revision is
	/// applied with (spec_free_variable_names); such a revision is not
	/// applied.
	static bool has_free_revision(const interpreter<node>& i,
		const std::string& psi, result<bool>& r);
	/// What @p ask answers of the update @p given of @p i, read as update()
	/// reads it; @p refused for one its text already refuses. @p types gives
	/// streams of the update a type.
	template <typename T>
	static result<T> ask_of_revision(interpreter<node>& i,
		const std::string& given, const T& refused, const auto& ask,
		subtree_map<node, size_t>* types = nullptr);
	/// realizable()'s prefix: simplify_keeping_warm_ups() and the merge
	/// of the top-level always statements, checked to be a formula or a
	/// spec root.
	static result<tref> prepare_realizability(tref spec);
	/// The intersections of @p expr (program_set_parts), each formula prepared
	/// as decide_realizable hands one to the direct fixpoint route.
	static result<std::vector<program_set_part>> prepared_parts(
		const program_set_expr<node>& expr);
	/// The body of normalize_formula(): the definitions of @p fm, its own
	/// and the registered ones it calls, applied, then the formula they
	/// give normalized. With @p refuse_unresolved, for a decision
	/// procedure, a call that none of them applies to is refused
	/// (refuse_unresolved_calls) before anything is normalized;
	/// normalize_formula() keeps it, since a definition given later may
	/// apply to it.
	static result<tref> formula_normal_form(tref fm, bool refuse_unresolved);
	/// sat() of @p fm without its check of the user's input: for a
	/// formula Tau built, such as the negation valid decides or a subset
	/// of conjuncts unsat_core tries (see decide_realizable). A T is
	/// checked on the program `run` makes of @p program, @p fm when null.
	static result<bool> decide_sat(tref fm, tref program = nullptr);
	/// valid_spec() of @p fm without its check of the user's input, which
	/// valid() and valid_spec() make first. A term of type tau is valid
	/// when its semantic complement is empty; decide_sat() of one asks
	/// whether it is nonempty.
	static result<bool> decide_valid(tref fm);
};


} // namespace idni::tau_lang

#include "api.tmpl.h"
#include "api.tmpl.htref.h"
#include "api.tmpl.string.h"
#include "api.tmpl.overflow.h"

#endif // __IDNI__TAU__API_H__
