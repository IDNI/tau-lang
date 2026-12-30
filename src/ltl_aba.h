// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// LTL(ABA) realizability — extends tau-lang's safety fragment to full LTL.
//
// Operators: F (finally/eventually), U (until), R (release), W (weak until),
//   and the past S (since) and T (trigger). G (globally) reuses wff_always. X (neXt) and Y (Yesterday) are
//   subsumed by io_var time indices.
//
// Pipeline (is_ltl_aba_realizable, solve_ltl_aba), for what the direct
// fixpoint route (fixpoint_route.h) leaves:
//   - The data subformulas become the propositions of an LTL skeleton, each
//     classified as input or output.
//   - ltlsynt gives the parity game of the skeleton, and the data game
//     (ltl_aba_data_game.tmpl.h) plays it on the data and decides.
//   - What ltlsynt says of the skeleton decides only when the propositions
//     are independent (abstraction_is_exact). What the game leaves open stays
//     open.
// The routes and their reasons: docs/design/temporal_decisions.md.

#ifndef __IDNI__TAU__LTL_ABA_H__
#define __IDNI__TAU__LTL_ABA_H__

#include "normalizer.h"
#include "io_context.h"
#include "ltl_aba_result.h"
#include "bounded_cache.h"
#include "bounded_call.h"
#include "boolean_algebras/nso_ba.h"
#include "logging.h"
#include "ltl_aba_limits.h"
#include "spawn_capture.h"
#include "heuristics/modular_word.h"
#include "hoa_label.h"
#include "utility/hashing.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cctype>
#include <chrono>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace idni::tau_lang {

/**
 * @brief Retired: the option `--max-consistency-subsets` (REPL
 * `set max-consistency-subsets`, `api::set_max_consistency_subsets`) has no
 * effect: the walk over the subsets of an atom group that it bounded is gone.
 * Default 0. Nothing reads it.
 */
inline size_t max_consistency_subsets_param = 0;

/**
 * @brief Retired: the option `--max-cover-products` (REPL
 * `set max-cover-products`, `api::set_max_cover_products`) has no effect. The
 * ABA oracle's exact mixed-type coverage check expands `I_k ∧ ⋀_j ¬I_j` into
 * literal products, a finite distribution that polls the limits of the
 * command; no count of products ends it. Default 0. Nothing reads it.
 */
inline size_t max_cover_products_param = 0;

// The algorithm choice (`ltl_algorithm_param` and its accessors) lives in
// ltl_aba_limits.h.

/**
 * @brief Fingerprint of every runtime parameter that can change a
 * satisfiability or realizability verdict.
 *
 * The verdict memos (`is_tau_formula_sat`, `is_clause_sat`, the
 * oracle feasibility caches) are keyed on the formula only; a budget change
 * between two queries would otherwise return the first query's bounded
 * give-up as the second's answer. Each memo compares this fingerprint with
 * the one it was filled under and drops its entries when they differ.
 * @param seed Initial hash value.
 * @return @p seed mixed with every verdict-relevant limit.
 */
inline uint64_t ltl_verdict_budget_fingerprint(uint64_t seed = 0) {
	auto mix = [&seed](uint64_t v) {
		seed ^= v + grcprime + (seed << 6) + (seed >> 2);
	};
	mix(data_game_test_max_nodes);
	mix(data_game_test_whole_game ? 1 : 0);
	mix(data_game_test_no_formulas ? 1 : 0);
	mix(std::hash<std::string>{}(spot_bin_param));
	mix(std::hash<std::string>{}(ltl_synth_algo_param));
	mix(std::hash<std::string>{}(ltl_decompose_param));
	mix(std::hash<std::string>{}(ltl_simplification_param));
	mix(std::hash<std::string>{}(ltl_propositions_param));
	mix(std::hash<std::string>{}(ltl_safety_route_param));
	mix(ltl_fixpoint_route_param ? 1 : 0);
	mix(ltl_falling_quantity_param ? 1 : 0);
	mix(ltl_minimize_strategy_param ? 1 : 0);
	mix(ltl_verify_strategy_param ? 1 : 0);
	// a verdict found without the check stands for no checked one
	mix(ltl_self_check_steps());
	mix(ltl_strategy_max_states());
	mix(ltl_fixed_step_split_max_bits());
	// the routing, not the option: a check inside a decision over finite
	// traces reads infinite ones, and its memo entries must not answer
	// the decision
	mix(ltl_finite_routing() ? 1 : 0);
	mix(ltl_compositional_param);
	return seed;
}

// ── Detection ────────────────────────────────────────────────────────────────

/**
 * @brief True iff the formula has an operator the safety pipeline cannot
 * decide satisfiability for.
 *
 * True iff the formula has an operator the safety pipeline cannot decide
 * satisfiability for: wff_until, wff_release, wff_weak_until, and the past operators wff_since,
 * wff_trigger (past formulas must route to the LTL pipeline's temporal testers).
 * A nested sometimes, or an always whose body contains another temporal
 * operator, is routed the same way.
 * @tparam node Tree node type.
 * @param fm Formula to inspect.
 * @return `true` iff @p fm must be routed to the LTL(ABA) pipeline.
 */
template <NodeType node>
bool sat_has_ltl_operators(tref fm);

/**
 * @brief True iff the formula has an operator whose realizability needs the
 * game.
 *
 * True iff the formula has an operator whose realizability needs the game:
 * sat_has_ltl_operators's set, plus wff_sometimes -- the safety pipeline
 * answers satisfiability, and that is a different question once the
 * environment can control an eventuality.
 * @tparam node Tree node type.
 * @param fm Formula to inspect.
 * @return `true` iff realizability of @p fm needs the synthesis game.
 */
template <NodeType node>
bool realizability_has_game_operators(tref fm);

// ── Data-atom extraction ──────────────────────────────────────────────────────

/**
 * @brief Extract the data atoms of a formula and name them "p0", "p1", ...
 *
 * A "data atom" is an ABA comparison (`=`, `!=`, `<`, ...) that contains
 * at least one io_var, whether or not it sits under a temporal operator.
 * Each distinct atom is assigned a fresh proposition name "p0","p1"...
 *
 * Distinct atoms are told apart by structural equality (subtree_equals).
 * @tparam node Tree node type.
 * @param fm Formula to scan.
 * @return Pairs {atom, proposition name} in discovery order.
 */
template <NodeType node>
std::vector<std::pair<tref, std::string>> extract_data_atoms(tref fm);

// ── Propositional LTL skeleton ────────────────────────────────────────────────

/**
 * @brief Produce a Spot-parseable LTL formula string by replacing every data
 * atom with its assigned proposition name.
 *
 * Non-atom Boolean subformulas are kept.
 *
 * A node with no propositional encoding reaching the skeleton walk is a
 * `result<T>` error; the caller must check has_value() before using the
 * skeleton.
 * @tparam node Tree node type.
 * @param fm Formula to abstract.
 * @param atoms Data atoms and their proposition names, as returned by
 * `extract_data_atoms`.
 * @return The propositional LTL skeleton in Spot syntax, or an error.
 */
template <NodeType node>
result<std::string> ltl_skeleton(tref fm,
    const std::vector<std::pair<tref, std::string>>& atoms);

// ── DFA temporal testers (ppLTLTT approach) ──────────────────────────────────

/**
 * @brief DFA temporal tester for one past-operator (S/T) subformula.
 *
 * Past-operator S/T → DFA temporal tester following Azzopardi et al. (ATVA'23).
 * Each S/T subformula is replaced by a fresh propositional state variable
 * in the skeleton.  The DFA transition + initial condition are encoded as
 * LTL constraints (G, X, propositional) that ltlsynt handles natively.
 */
struct past_temporal_tester {
	/// Name of the fresh propositional state variable.
	std::string state_var;
	/// Informational only: always false ((φ S ψ)(−1) = false);
	/// the encoding hard-codes !state_var at t=0. Kept for the
	/// explain/debug output.
	bool        initial_value;
	/// LTL constraint (Spot syntax) encoding the tester's transition.
	std::string transition;
	/// Informational only: the negation is already inlined in the
	/// expression returned by skeleton_str_with_testers; this flag merely
	/// annotates the explain/debug output for T-testers.
	bool        negate_output;
	/// An operand holds a future operator, so the value at a step depends
	/// on inputs not given yet.
	bool        reads_future = false;
	/// How the formula reads the operator's value after the negations above
	/// it: 1 only as it is, -1 only negated, 0 both ways (inside an operand
	/// of `<->` or `^`, or a condition).
	int         polarity = 0;
};

template <NodeType node>
bool reads_no_stream_or_time(tref c);

/**
 * @brief Build the propositional skeleton with past-operator temporal
 * testers.
 *
 * Build skeleton with temporal testers.  Returns {skeleton, testers}.
 * Caller must call append_tester_constraints() and add state vars to outputs.
 * A node with no propositional encoding reaching the skeleton
 * walk is a `result<T>` error; the caller must check has_value() before
 * using the returned skeleton.
 * @tparam node Tree node type.
 * @param fm Formula to abstract.
 * @param atoms Data atoms and their proposition names.
 * @return The skeleton string and the testers it introduced, or an error.
 */
template <NodeType node>
result<std::pair<std::string, std::vector<past_temporal_tester>>>
ltl_skeleton_with_testers(
    tref fm,
    const std::vector<std::pair<tref, std::string>>& atoms);

/**
 * @brief Append DFA tester constraints to the skeleton string.
 *
 * A tester that reads the future and that the formula reads in one polarity
 * only is bounded from the side that polarity needs, unless @p exact: its
 * state stays at or above the operator's value where the formula reads it
 * negated, and at or below where it reads it as it is. The formula then
 * holds whenever it holds with the state's value, and a system that sets
 * the state never has to predict an input the formula does not need.
 * @param skeleton Skeleton string to extend in place.
 * @param testers Testers returned by `ltl_skeleton_with_testers`.
 * @param exact Every state equals its operator's value, as the definition
 * that the environment's states meet.
 */
void append_tester_constraints(
    std::string& skeleton,
    const std::vector<past_temporal_tester>& testers, bool exact = false);

// ── Input / output classification ────────────────────────────────────────────

/**
 * @brief True iff every io_var appearing in the atom is an INPUT variable.
 *
 * Reads `io_var_direction`: the resolved direction bit (data 1=input /
 * 2=output), and for an unresolved io_var its name (`i...` or `this` =
 * input, `o...` or `u` = output). An atom with no output io_var, including
 * one with no io_var at all, counts as pure input.
 * @tparam node Tree node type.
 * @param atom Data atom to classify.
 * @return `true` iff the atom mentions no output variable.
 */
template <NodeType node>
bool is_pure_input_atom(tref atom);

// ── Spot interface ────────────────────────────────────────────────────────────

// A failed or killed ltlsynt is NOT an UNREALIZABLE answer (LT-7): every
// backend failure is a `result<T>` error, merged into the caller's own `r`.
// Every skeleton/translation walker reports the same way, via its own
// `result<T>` return.
//
// The Spot tool calls, including their exit-code convention, live in
// backends/spot/spot.h over spawn_capture (spawn_capture.h); nothing outside them
// reads a raw exit code.

/// Prop name and the text of the atom it stands for.
using ltlsynt_legend = std::vector<std::pair<std::string, std::string>>;

/**
 * @brief Invoke ltlsynt as a subprocess and return {realizable,
 * hoa_strategy_text}.
 *
 * hoa_strategy_text is non-empty only when realizable == true.
 *
 * The result carries an error (code::solver_error) when the subprocess
 * produced no verdict, and when ltlsynt cannot be found (`spot-bin`, then
 * the Spot folder of a package, then PATH).
 * Every caller merges that error into its own result rather than reading it
 * as a definite UNREALIZABLE.
 * @param ltl_formula Propositional LTL formula in Spot syntax.
 * @param input_props Names of the environment-controlled propositions.
 * @param output_props Names of the system-controlled propositions.
 * @param legend The text of the atom each prop stands for, printed with the
 * environment's counter-strategy (`ltl-witness`) on UNREALIZABLE.
 * @return {realizable, hoa_strategy_text}, or an error result.
 */
result<std::pair<bool, std::string>> call_ltlsynt(
    const std::string& ltl_formula,
    const std::vector<std::string>& input_props,
    const std::vector<std::string>& output_props,
    const ltlsynt_legend& legend);

/// call_ltlsynt with no atom text for the props.
result<std::pair<bool, std::string>> call_ltlsynt(
    const std::string& ltl_formula,
    const std::vector<std::string>& input_props,
    const std::vector<std::string>& output_props);

/**
 * @brief Whether this build can actually invoke ltlsynt.
 *
 * Delegates to the Spot backend's own cached PATH probe
 * (backends/spot/spot.h), so this and `call_ltlsynt` can never disagree
 * about whether ltlsynt is reachable.
 * @return `true` iff `ltlsynt` can be spawned.
 */
bool ltlsynt_available();

// The HOA automaton and parse_hoa live in ltl_aba_result.h.

// ── ABA oracle ────────────────────────────────────────────────────────────────

/**
 * @brief The data atom each AP stands for, matched by name.
 *
 * The one mapping from a label literal to its atom: an AP that names no data
 * atom is a bookkeeping proposition of the synthesis encoding and maps to
 * nullptr.
 * @param aps Atomic proposition names, by AP index.
 * @param atoms Data atoms and their proposition names.
 * @return The atom of each AP index, or nullptr.
 */
inline std::vector<tref> ap_atoms(const std::vector<std::string>& aps,
	const std::vector<std::pair<tref, std::string>>& atoms)
{
	std::vector<tref> out(aps.size(), nullptr);
	for (size_t i = 0; i < aps.size(); ++i)
		for (const auto& [f, name] : atoms)
			if (name == aps[i]) { out[i] = f; break; }
	return out;
}

/**
 * @brief Build the ABA conjunction of data atoms / their negations denoted
 * by a HOA transition guard label.
 *
 * Given a HOA transition guard label and the proposition→data_atom mapping,
 * build the ABA conjunction of instantiated data atoms / their negations.
 * Returns T if guard is trivially true (no propositions), F if trivially false.
 * A proposition that is no data atom (a bookkeeping proposition of the
 * synthesis encoding) drops out as T in either polarity.
 * @tparam node Tree node type.
 * @param guard_label Guard label over AP indices, e.g. "0&!1".
 * @param aps Atomic proposition names indexed as in the label.
 * @param atoms Data atoms and their proposition names.
 * @return The instantiated formula, or T / F for a trivial guard; a
 * `code::parse_error` when the label is not a HOA label (`hoa_label::read`).
 */
template <NodeType node>
result<tref> guard_to_aba(const std::string& guard_label,
    const std::vector<std::string>& aps,
    const std::vector<std::pair<tref, std::string>>& atoms);

/**
 * @brief True iff @p atom contains an input io_var anywhere.
 * @tparam node Tree node type.
 * @param atom Atom or formula to inspect.
 * @return `true` iff an input stream variable occurs in @p atom.
 */
template <NodeType node>
bool atom_has_any_input(tref atom);

/**
 * @brief True iff @p fm reads a program-set stream (is_program_set_stream).
 * Such a formula is decided by the LTL(ABA) game whatever its operators.
 * @tparam node Tree node type.
 * @param fm Formula to inspect.
 * @return `true` iff a program-set stream occurs in @p fm.
 */
template <NodeType node>
bool has_program_set_stream(tref fm);

/// The answer of the direct fixpoint route (fixpoint_route.h): not taken,
/// or the verdict.
enum class fixpoint_verdict { not_taken, realizable, unrealizable };

// A strategy of the data game (ltl_aba_data_game.tmpl.h).
template <NodeType node>
struct data_game_strategy;

/**
 * @brief Whether a run or a program of @p fm plays the game of the direct
 * fixpoint route (fixpoint_route.h), and so takes @p fm as written, before
 * normalization changes its shape: the route has a game for @p fm, and an
 * operator of @p fm needs one (realizability_has_game_operators; an
 * invariant runs on the safety pipeline). Parts that a run plays each for
 * itself (ltl_parts_first) need a game each.
 * @tparam node Tree node type.
 * @param fm The formula, its definitions applied.
 * @return `true` iff the game of the route plays @p fm.
 */
template <NodeType node>
bool fixpoint_route_plays(tref fm);

/**
 * @brief @p fm without each quantifier over time whose value one value can
 * stand for, whatever the streams are: `ex n always o1[t] <= n` is `always ex n
 * o1[t] <= n`, as the greatest n serves every step. The direct route decides
 * and plays such a formula itself.
 */
template <NodeType node>
tref without_dominated_numbers(tref fm);

/**
 * @brief The realizability of @p fm by the direct fixpoint route
 * (fixpoint_route.h), or `not_taken` when the route does not answer: the
 * reduction refuses @p fm, @p fm asked from a later step than 0 reads a step
 * before that one, one of its streams is neither an input nor an output, or the
 * data game fails or leaves the game undecided. The LTL(ABA) pipeline then
 * decides; the report of a game that failed is kept as a rejected candidate.
 * The route tells the strategy of the winner too when it is asked for: the
 * winning strategy (strategy_export_asked), or the one of the environment
 * against @p fm (counter_strategy_asked). Parts of @p fm that share no output
 * have a game each (ltl_output_groups), with a strategy told beside the verdict
 * those of a run (ltl_played_parts, ltl_parts_first), and the route answers only
 * when it has one for every part.
 * @tparam node Tree node type.
 * @param fm The formula, as written.
 * @param start_time The step the formula is asked from. Its time constraints
 * and fixed steps count from step 0 all the same.
 * @param output Whether the verdict is one the user asked for, which tells
 * the strategies asked for beside it (`ltl-export-strategy`, `ltl-witness`).
 * @return The verdict, or `not_taken`.
 */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_realizable(tref fm,
	int_t start_time, bool output = true);

/**
 * @brief @p fm with each output it reads at a fixed step before step 0 as an
 * uninterpreted constant, a value the system chooses once, before the play.
 * @tparam node Tree node type.
 * @param fm The formula, its inputs before step 0 read as outputs
 * (inputs_before_start_as_outputs); with another it is given back as it is.
 * @param introduced The constants put in are added to it.
 */
template <NodeType node>
tref output_reads_before_start_as_constants(tref fm,
	trefs* introduced = nullptr);

/**
 * @brief The realizability of @p fm from step 0 as the direct fixpoint route
 * finds it with a bounded amount of work, or `not_taken`: no other program is
 * asked. The work is counted and not timed, so the same question ends the same way
 * on every machine and under every load.
 *
 * One question to an algebra is not counted. Where it can take long
 * (long_operations) the game is played on codes alone, whose table is counted, and
 * where a value is too wide for a code the answer is `not_taken`.
 * @tparam node Tree node type.
 * @param fm The formula, as written.
 * @param work Steps of the reduction the search for a game goes on for after the
 * first work of a verdict, and what a game is played with.
 * @return The verdict, or `not_taken`.
 */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_verdict_within(tref fm, size_t work);

/// One intersection of literals of type tau (program_set_parts): the programs
/// that realize each specification of `realized` and none of `broken`. Each is
/// read as it is on its own, wherever it stands, so none starts later because
/// of what the one beside it reads.
struct program_set_part {
	trefs realized, broken;
};

/**
 * @brief Whether some program is in one of the intersections @p parts, by one
 * game on the runs of their formulas (run_product.h): no stream is added to
 * them and ltlsynt is not asked.
 *
 * Of the complemented literals each is searched for alone.
 * @tparam node Tree node type.
 * @param parts The intersections, their formulas prepared for a decision.
 * @return `realizable` when some intersection holds a program, `unrealizable`
 * when none does, `not_taken` when a formula has no game of the route
 * (fixpoint_route_realizable), over finite traces, or when the data game
 * leaves the game undecided.
 */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_nonempty(
	const std::vector<program_set_part>& parts);

/**
 * @brief The strategy of the game of the direct fixpoint route for @p fm
 * asked from step 0, for a run or a program. A game won with no strategy to
 * play is `not_taken`, as one the route does not decide is.
 * @tparam node Tree node type.
 * @param fm The formula, as written.
 * @param strategy Receives the strategy exactly when the verdict is
 * `realizable`, and nullptr otherwise.
 * @param needs_machine Take only a strategy with a machine
 * (data_game_strategy::view), as the table of a program does.
 * @param unfinished For a caller that has another way to a program: set, with
 * `not_taken`, where the first round of the reduction makes no game. With
 * nullptr the route goes on until it has one.
 * @return The verdict, or `not_taken`.
 */
template <NodeType node>
result<fixpoint_verdict> fixpoint_route_strategy(tref fm,
	std::shared_ptr<data_game_strategy<node>>& strategy,
	bool needs_machine = false, bool* unfinished = nullptr);

/**
 * @brief Print the game of the direct fixpoint route for @p fm asked from
 * step 0 and the machine of its winning strategy, one after the other for the
 * parts of @p fm that play a game each.
 * @tparam node Tree node type.
 * @param fm The formula, as written.
 * @param out Stream receiving the trace; nothing when the value is false.
 * @return Whether the route decides @p fm.
 */
template <NodeType node>
result<bool> fixpoint_route_trace(tref fm, std::ostream& out);

/**
 * @brief The values of the uninterpreted constants of @p fm for which the
 * system wins the game of the direct fixpoint route for @p fm asked from
 * step 0, `F` when it wins for none. Over finite traces it is the game whose
 * verdict fixpoint_route_realizable gives there.
 * @tparam node Tree node type.
 * @param fm The formula, as written.
 * @return The condition, or nullopt when the route does not give one.
 */
template <NodeType node>
result<std::optional<tref>> fixpoint_route_constants(tref fm);

/**
 * @brief The values of the uninterpreted constants of @p fm for which the
 * system wins the game of @p fm: a formula over the constants alone.
 *
 * A constant is a symbol of the signature, one value for the whole run,
 * chosen before step 0 (README "Variables and uninterpreted constants").
 * The data game over formula regions keeps it a free symbol of every
 * region, so its regions are functions of the constants; the region won
 * at the start, with the steps before step 0 played (as
 * data_quantifier::reached_before_start plays them), is the condition. A
 * run chooses its values from it once, before its first step, and then
 * plays the formula with the values in it.
 * @tparam node Tree node type.
 * @param fm Formula the game decides.
 * @return The condition, `F` when the game is lost for every value, or
 * nullptr when the data game over formulas does not decide @p fm.
 */
template <NodeType node>
result<tref> ltl_constants_condition(tref fm);

/// A sufficient region for choosing one winning assignment. Only a
/// proved loss returns F. Never complement this region to infer a loss.
template <NodeType node>
result<tref> ltl_constant_witness(tref fm);

// ── Explain pipeline ─────────────────────────────────────────────────────────

/**
 * @brief Print a human-readable trace of the decision of a formula: the game of
 * the direct fixpoint route and its strategy (fixpoint_route_trace), and where
 * the route does not decide it the LTL(ABA) translation pipeline.
 *
 * The value is true if realizable, false if unrealizable; an error means
 * the verdict is undecided (backend failure or timeout) -- the caller must check
 * has_value() and must not read an error as a decided false. A synthesis
 * round that ends before a verdict (a backend failure, or a refusal of the
 * solving path) still prints the head of the trace that it built: the
 * data atoms, and once ltlsynt was called its propositions, constraints
 * and skeleton.
 * @tparam node Tree node type.
 * @param fm Formula to explain: a wff, or a spec whose main part is one;
 *        anything else is an invalid_argument error, not a verdict.
 * @param out Stream receiving the trace.
 * @param decide When given, the verdict printed and returned: the caller's
 *        realizability check of the spec @p fm was prepared from, so the
 *        trace never answers differently from it.
 * @return `true` iff @p fm is realizable, or an error when undecided.
 */
template <NodeType node>
result<bool> ltl_explain(tref fm, std::ostream& out,
	const std::function<result<bool>()>& decide = {});

// ── Main entry point ──────────────────────────────────────────────────────────

/**
 * @brief Check whether `fm` is LTL(ABA)-realizable.
 *
 * `fm` must already be normalised (i.e. have passed through the standard
 * tau-lang normaliser).  `start_time` and `output` follow the same convention
 * as `is_tau_formula_sat`.
 * @tparam node Tree node type.
 * @param fm Normalised formula to decide.
 * @param start_time Start time, as for `is_tau_formula_sat`.
 * @param output Diagnostic-output flag, as for `is_tau_formula_sat`.
 * @return `true` iff @p fm is REALIZABLE, or an error when no verdict
 * could be obtained.
 */
template <NodeType node>
result<bool> is_ltl_aba_realizable(tref fm, int_t start_time, bool output);

/**
 * @brief Whether @p fm is realizable: by the direct fixpoint route
 * (fixpoint_route_realizable), and by the LTL(ABA) pipeline
 * (is_ltl_aba_realizable) where the route leaves @p fm.
 * @tparam node Tree node type.
 * @param fm Formula to decide.
 * @param start_time Start time, as for `is_tau_formula_sat`.
 * @param output Diagnostic-output flag, as for `is_tau_formula_sat`.
 * @return `true` iff @p fm is realizable, or an error when no verdict could
 * be obtained.
 */
template <NodeType node>
result<bool> decide_realizability(tref fm, int_t start_time, bool output);

/**
 * @brief What the LTL pipeline is asked about @p fm, which the direct route reads as
 * typed: its normal form where only that is free of quantifiers over data, else @p fm.
 *
 * The pipeline makes one proposition of each comparison and has none for a quantifier,
 * as over the places of a table. With `ltl-fixpoint-route off` a command normalizes a
 * formula before it asks. A formula with a value of type tau stays, since a run marks
 * the values it hands on to its updates before it normalizes.
 * @tparam node Tree node type.
 * @param fm Formula to decide or to run.
 * @return The formula to ask about.
 */
template <NodeType node>
tref formula_for_pipeline(tref fm);

/**
 * @brief Remove the past operators over future operands of @p fm that a
 * language-preserving identity covers.
 *
 * The identities, applied bottom-up to a fixpoint and only to a `S` or `T`
 * whose operand holds a future operator (`O ψ` is `T S ψ`, `H ψ` is
 * `!(T S !ψ)`):
 * - `φ S ψ` is ψ when ψ is persistent (true from some step on once true:
 *   `G χ`, `O χ`, `F χ` with χ persistent, and their Boolean combinations),
 *   and `φ T ψ` is ψ when ψ is antipersistent (`F χ`, `H χ`, `G χ` with χ
 *   antipersistent, and their combinations). So `O (G χ)`, `H (F χ)`,
 *   `φ S (G χ)` and `φ T (F χ)` are `G χ`, `F χ`, `G χ` and `F χ`.
 * - At the root of the formula, or under its root-level Boolean
 *   connectives, `φ S ψ`, `φ T ψ`, `O ψ` and `H ψ` are ψ: time starts at
 *   step 0, and ψ is spelled so that it is read at one step.
 * - Under a root-level `always`, `G(β || O ψ)` is `β W ψ` and
 *   `G(β || !O ψ)` is `G(ψ -> G β)`, for past-free β; so
 *   `G(α -> O F χ)` is `(!α) W (F χ)` and `G(α -> H G χ)` is
 *   `G((F α) -> G χ)`.
 * A past operator over a future operand that no identity covers stays, and
 * is_ltl_aba_realizable decides it through its testers, which the system
 * does not see.
 * @tparam node Tree node type.
 * @param fm Formula to rewrite.
 * @param at_start Whether @p fm is read from step 0, which lets the root
 * identities apply.
 * @return The rewritten formula, @p fm itself when no identity applies.
 */
template <NodeType node>
tref rewrite_past_over_future(tref fm, bool at_start);

/**
 * @brief Write @p fm so that no past operator holds a future one, as far as
 * the rules reach. It has the same value at every step.
 *
 * What a past operator holds is known at its step then, and one bit
 * remembers it. With `F χ` or `G χ` inside, that bit depends on the steps to
 * come. For χ over the past, and W for `φ S a`:
 * - `O (a && F χ && …)` is `O a && F O (χ && O a) && …`, one more operator for
 *   each goal, where a case for each set of goals that hold later would make
 *   2^n for n goals. For `φ S` in place of `O`, `F O (…)` becomes
 *   `F (χ || φ S (χ && W))`;
 * - `φ S (a && G χ)` is `G χ && ((φ && χ) S (a && χ))`;
 * - `φ S (a && λ)` is `λ && φ S a` for a λ with one value at every step, as
 *   `G F χ` has;
 * - `φ S (a || b)` is `φ S a || φ S b`;
 * - `φ S (a U χ)` is `(a U χ) || φ S χ`, and so for a weak until;
 * - `φ S (a && (b R c))` is `φ S (b && W) || (W && (b R c))` with W for
 *   `(φ && c) S (a && c)`, and n releases one inside another take a past
 *   operator each and one more;
 * - `φ S a` with a φ over the future is `O a && !(!a S (!a && !φ))`;
 * - `φ S ψ` with both over the future is `ψ || φ && ((a && χ) S ψ)` for the φ
 *   `a && G χ && λ` with a λ that stays false once it is false, as `F χ` does.
 *
 * An operator stays as it is over an until with a condition or another goal
 * beside it, over a release with another goal beside it, with another φ over the
 * future beside such a ψ, and where two disjunctions over the future are joined
 * that hold more than one future operator: the forms without it can be larger
 * than what they replace.
 * @tparam node Tree node type.
 * @param fm Formula to write so.
 * @return The formula, @p fm itself when no past operator holds a future one.
 */
template <NodeType node>
tref past_apart_from_future(tref fm);

/**
 * @brief The parts of a conjunction that share no output, for
 * ltl-compositional.
 *
 * A clause is a top-level conjunct. An always clause is split conjunct by
 * conjunct, also below a time constraint (`[t > 0] -> (A && B)`), each
 * conjunct under an always of its own. Every piece joins the part of its
 * outputs; inputs join no parts.
 * @tparam node Tree node type.
 * @param fm Formula to split.
 * @return The parts, or none when @p fm has fewer than two, calls a
 * definition, or reads a relative step outside a temporal operator.
 */
template <NodeType node>
trefs ltl_output_groups(tref fm);

/**
 * @brief The parts of ltl_output_groups as a run plays them, each by a
 * strategy of its own: a part without an output joins the first of the others,
 * and so does one without a game operator unless it reads points of an order.
 * @tparam node Tree node type.
 * @param fm Formula to split.
 * @return The parts, or none when fewer than two are played.
 */
template <NodeType node>
trefs ltl_played_parts(tref fm);

/**
 * @brief The copies that a conjunction of `always` statements falls into over
 * time: parts that share no value of a stream at a step.
 *
 * The distances between the steps that one conjunct of a statement reads have a
 * greatest common divisor g over all conjuncts. Two steps whose numbers differ
 * modulo g then never meet in a comparison, so the statements are g
 * conjunctions, one for each remainder, each over the steps with that
 * remainder: the same statements with the steps looked back at divided by g.
 * `G (o1[t] = o1[t-48] && o1[t-24] & o1[t] = 0)` is 24 times
 * `G (o1[t] = o1[t-2] && o1[t-1] & o1[t] = 0)`. The copies share no output,
 * and what one reads of the inputs no other reads, so the conjunction is
 * realizable exactly when each copy is. They differ in what a time constraint
 * says of their steps, and in the fixed steps that belong to them; equal ones
 * are given once. g comes from the steps that are read together, not from the
 * text, so one statement or several, in any order, give the same copies. Streams
 * that are only compared at different steps are not moved against each other:
 * `G (o1[t] = o2[t-3])` reads steps 3 apart, though each o1 meets one o2 alone.
 * @tparam node Tree node type.
 * @param fm Formula asked from step 0, reads ahead already moved back.
 * @return The different copies, or none when g is 0 or 1, or when @p fm has
 * another temporal operator than `always` (or `!` of `sometimes`), a value that
 * all steps share (a constant chosen beforehand, a call), a comparison that
 * joins a fixed step and a relative one, a comparison of steps before step 0 alone
 * that no time constraint excludes, or fixed steps of two copies.
 */
template <NodeType node>
trefs ltl_copies_over_time(tref fm);

/**
 * @brief Whether the parts of @p fm that share no output go before the whole
 * formula: with ltl-compositional, when it reads points of an order, or when it
 * reads more than ltl_split_verdict_above stream positions (streams at steps).
 */
template <NodeType node>
bool ltl_parts_first(tref fm);

// Strategy-automaton solution returned by `solve_ltl_aba` and (via
// `ltl_to_safety_formula_full`) cached on the interpreter for runtime
// introspection of the Mealy strategy.
//
// Forward-declared here; the full struct definition lives in
// `ltl_aba_normalization.tmpl.h`. Forward-decl is enough for
// `std::optional<ltl_aba_solution<node>>` in the signatures below — the type
// only needs to be complete at instantiation sites (interpreter.tmpl.h,
// cpp_codegen.tmpl.h), which include the tmpl chain that defines it.

// ── Interpreter-facing helpers ───────────────────────────────────────────────
//
// Defined in ltl_aba_builders.tmpl.h / ltl_aba_normalization.tmpl.h; declared
// here so the contracts are visible without reading the template bodies.
//
// ltl_aba_solution conventions (every algorithm honours these):
//   - `aut.num_states == 0` means "realizable with no strategy automaton";
//     is_ltl_aba_realizable reports such a solution REALIZABLE without
//     running the ABA oracle; parse_hoa never produces it (a strategy text
//     with fewer than one state is refused).
//   - `atoms` carry the AP names the automaton uses (p_i); the oracle and
//     the safety encoding match by NAME, so a mismatch makes both vacuous.

/**
 * @brief Run the whole LTL(ABA) pipeline on a (normalised) formula and
 * return the strategy solution, or nullopt when the formula is
 * UNREALIZABLE.
 *
 * An error on the returned result means no verdict could be obtained (e.g.
 * a malformed HOA strategy out of ltlsynt) -- distinct from, and never
 * collapsed into, the UNREALIZABLE nullopt.
 * partial_out, when non-null, stays populated even when the return value
 * ends up std::nullopt, and on an error holds what was built before it:
 * the data atoms once extracted, and everything ltlsynt was given (its
 * skeleton included) once the call of ltlsynt is reached. The defaults
 * live here: a function template cannot
 * gain a default argument in a later declaration, so the definition in
 * ltl_aba_builders.tmpl.h declares the parameters without one.
 * @tparam node Tree node type.
 * @param fm Normalised formula to solve.
 * @param partial_out Optional sink for the partial solution.
 * @param deferred When non-null and the formula reaches the ltlsynt call of
 * its data atoms' abstraction, that call is not made: `*deferred` is set,
 * @p partial_out holds the abstraction built up to it and the value is
 * `std::nullopt` (synthesize_ltl_aba makes the call). Needs @p partial_out.
 * @return The strategy solution, `std::nullopt` when UNREALIZABLE, or an
 * error when no verdict could be obtained.
 */
template <NodeType node>
result<std::optional<ltl_aba_solution<node>>> solve_ltl_aba(tref fm,
	ltl_aba_solution<node>* partial_out = nullptr, bool* deferred = nullptr);

/**
 * @brief Encode a Mealy strategy as always(phi). One state needs only
 * its self-loop guards. For k > 1, ceil(log2 k) auxiliary outputs
 * `o__ltl_ms<i>__` hold the state in binary (mealy_state_bits).
 * @tparam node Tree node type.
 * @param sol Strategy solution to encode.
 * @return The safety formula `always(phi)`; an error for an edge to a state
 * the automaton does not have or a body that does not normalize.
 */
template <NodeType node>
static result<tref> encode_mealy_as_safety(const ltl_aba_solution<node>& sol);

/**
 * @brief Convert a realizable LTL formula to a tau-lang safety formula
 * (always(phi)) that the interpreter pipeline can execute, together with
 * the ltl_aba_solution<node> (the strategy automaton + atoms map) when one
 * was synthesised.
 *
 * Strategy:
 *   - A formula with past operators is synthesized like any other, and the
 *     strategy the decision found is encoded below. Where a past operator
 *     over a future operand reads an input, the game is the one of
 *     is_ltl_aba_realizable: the system's testers first, and when they give
 *     no strategy, the testers hidden from the system, the environment's
 *     under their definitions; that strategy reads no tester.
 *   - Single-state Mealy strategies: extract the self-loop output constraint,
 *     wrap in always().
 *   - Multi-state Mealy strategies: encoded as a safety formula with auxiliary
 *     binary state bits `o__ltl_ms<i>__` per `encode_mealy_as_safety`.
 *
 * The interpreter caches the solution to introspect the Mealy state at
 * runtime.
 *
 * A first element that is nullptr does not say that the formula is
 * unrealizable: the strategy may be in @p data_strategy. Only @p unrealizable
 * says so. When neither is set, no strategy was found and none was excluded.
 * The optional is empty when the strategy has no machine of the abstraction,
 * or the formula has no future operator and @p synthesize is false.
 *
 * On the multi-state encoding path, the caller can read sol.aut.num_states,
 * sol.aut.edges, sol.atoms etc. without re-running synthesis.
 * @tparam node Tree node type.
 * A formula the data game decides gets that game's strategy in
 * @p data_strategy, and the first element is nullptr. The game is the
 * one built from the formula where the direct fixpoint route has one
 * (fixpoint_route_strategy), which needs no ltlsynt.
 * @param fm Normalised LTL formula.
 * @param data_strategy Sink for the strategy of the data game. With nullptr
 * only a machine over the atoms can be given: a formula whose atoms depend on
 * each other is then an error where that machine cannot be played.
 * @param synthesize Synthesize a strategy also for a formula without future
 * operators, which is otherwise returned as its own safety formula.
 * @param unrealizable Optional sink, set when a procedure deciding the
 * formula exactly (the data game, or an algebra's own synthesis) proves
 * that no strategy exists. Where a past operator over a future operand
 * reads an input, only the game with the testers hidden from the system
 * sets it: the system's own testers must predict the input, so their loss
 * proves nothing (is_ltl_aba_realizable decides the same way).
 * @param needs_machine The caller plays a machine only: a strategy of the
 * direct fixpoint route without one is not taken.
 * @return {safety formula or nullptr, optional solution}; an error when the strategy cannot be
 * synthesised or encoded as a safety formula and the data game gives none.
 */
template <NodeType node>
result<std::pair<tref, std::optional<ltl_aba_solution<node>>>>
ltl_to_safety_formula_full(tref fm,
	std::shared_ptr<data_game_strategy<node>>* data_strategy,
	bool synthesize = false, bool* unrealizable = nullptr,
	bool needs_machine = false);

} // namespace idni::tau_lang

#include "ltl_aba.tmpl.h"
#include "program_set.h"

#endif // __IDNI__TAU__LTL_ABA_H__
