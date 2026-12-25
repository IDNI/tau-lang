// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file satisfiability.h
 * @brief Temporal satisfiability checking for Tau formulas.
 *
 * Declares the public interface: `fm_at_time_point`,
 * `get_uninterpreted_constants_constraints`, `transform_to_execution`,
 * `is_tau_formula_sat`, `pin_written_warm_ups`, `is_tau_impl`,
 * `are_tau_equivalent`, and `simp_tau_unsat_valid`. Template implementations and internal helpers
 * reside in `satisfiability.tmpl.h`.
 */

#ifndef __IDNI__TAU__SATISFIABILITY_H__
#define __IDNI__TAU__SATISFIABILITY_H__

#include "tau_tree.h"
#include "tau_diagnostics.h"
#include "bounded_call.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace idni::tau_lang {


/**
 * @brief Instantiate @p original_fm for IO variables at @p time_point.
 *
 * Every variable of @p io_vars is replaced at once by its instantiation;
 * a variable already at a constant time point is kept.
 * @tparam node Tree node type.
 * @param original_fm Formula template to instantiate.
 * @param io_vars IO variable nodes to substitute.
 * @param time_point Time step to substitute into IO variables.
 * @return A result carrying the formula with IO variables instantiated at
 * @p time_point. A failed result means an IO variable reached no
 * input/output classification.
 *
 * @par Example
 * This function works on internal formula templates with generic IO
 * variables (as produced during fixpoint computation), not on a spec string
 * you would parse with `create_spec`, so no compilable snippet is given
 * here. Conceptually: given a formula template containing `o1[t]` and
 * `o1[t-1]`, calling `fm_at_time_point<node>(fm, io_vars, 5)` substitutes
 * `o1[t]` with the constant-time variable `o1[5]` and `o1[t-1]` with
 * `o1[4]` (i.e. `time_point` minus the variable's relative shift), while an
 * IO variable already at a constant time point (e.g. `o1[0]`) is left
 * unchanged.
 */
template <NodeType node>
result<tref> fm_at_time_point(tref original_fm, const trefs &io_vars, int_t time_point);

/**
 * @brief Compute constraints for uninterpreted constants in an unbounded continuation.
 *
 * Assumes @p fm is an unbound continuation formula. Instantiates @p fm at
 * its lookback plus @p start_time, quantifies its IO variables in
 * time-compatible order (inputs universally, outputs existentially),
 * existentially quantifies every other free variable except the
 * uninterpreted constants, and normalizes the result.
 * @tparam node Tree node type.
 * @param fm Unbounded continuation formula.
 * @param io_vars [in,out] IO variable nodes of @p fm on entry; consumed
 * (left empty) on exit.
 * @param start_time Time step at which the continuation was started.
 * @return A result carrying the formula constraining uninterpreted
 * constants, or `T` if none exist. A failed result means the continuation
 * could not be instantiated or normalized (e.g. a `bv_widening`
 * width-cap violation).
 *
 * @par Example
 * This function only operates on an already-transformed unbounded
 * continuation formula that contains uninterpreted constants (the `<:c>`
 * of a specification, after the transformations of the always part), so
 * there is no direct spec string to round-trip through `create_spec` here.
 * Conceptually: if the continuation says an output stream must equal a
 * constant that stands for "whatever value input stream `i1` would have
 * when the clause fires", this function quantifies away all the ordinary
 * IO variables of the continuation and returns the residual formula
 * relating only the
 * uninterpreted constants (e.g. forcing that guard constant to equal a
 * specific value if that is the only value consistent with the
 * continuation), defaulting any uninterpreted constant that drops out
 * entirely (no remaining constraint) to `0`, or simply `T` if no
 * uninterpreted constants are involved at all.
 */
template <NodeType node>
result<tref> get_uninterpreted_constants_constraints(tref fm, trefs& io_vars, int_t start_time);

/**
 * @brief Who reads the value of `transform_to_execution` and
 * `always_to_unbounded_continuation`.
 *
 * `head`, the default, is every reader that builds a program, a run, memory,
 * history or an update from the value: it gets the step-by-step computation.
 * `verdict` is passed only where the value is tested for `F` and then dropped
 * (the safety paths of `is_tau_formula_sat`, `trace_check_sat` and the clause
 * filter of `simp_tau_unsat_valid`). For an always part with no sometimes
 * clause and a far fixed step, `verdict` decides by walking the steps backward
 * and jumping the periodic stretches between the fixed steps
 * (`continuation_schedule_mode`); its non-F value is a condition on the first
 * steps, not a continuation, and no `head` reader ever receives it (the memo
 * of `transform_to_execution` keeps a value a walk answered under `verdict`
 * alone). Where that walk is not proven exact and the route below gives no
 * verdict, `verdict` runs the step-by-step computation, whose value is the
 * `head` one and is memoized as such.
 *
 * `transform_to_execution` asks for a `verdict` the backward walk and then the
 * direct fixpoint route (clause_verdict_without_continuation) before it builds
 * a continuation; its value is then T or F. `verdict_route_asked` is `verdict`
 * for a caller that asked the route already, about the formula the clause is a
 * path of: a game the route left open is not built once more for every path.
 */
enum class continuation_use : int { head, verdict, verdict_route_asked };

/// Settings of the backward walk of `continuation_use::verdict`: `automatic`
/// takes it for a far fixed step (`continuation_schedule_min_run`), `off`
/// never, `force` whenever its shape applies, however near the steps are.
enum class continuation_schedule_setting : int { automatic, off, force };

/// Why a backward walk gave the decision back to the step-by-step
/// computation; indexes `continuation_schedule_fallback`.
enum class continuation_schedule_fallback_reason : size_t {
	quantifier, normalize, size, tail
};

// Internal hooks of the backward walk (tests only; no option sets them). The
// walk is exact where it answers, so they steer time, never a verdict; they
// are still mixed into `verdict_budget_fingerprint`, so the memos drop their
// entries when a test changes them.
/// Whether the walk is taken (`automatic` by default).
inline continuation_schedule_setting continuation_schedule_mode =
	continuation_schedule_setting::automatic;
/// `automatic` walks backward only when the steps from the clause's first
/// step to the step after its last fixed step are more than this many.
inline int_t continuation_schedule_min_run = 32;
/// A stretch between fixed steps of more than this many steps is jumped, a
/// shorter one walked step by step; 0 means `max(2 * lookback + 2, 8)`.
inline int_t continuation_schedule_short_gap = 0;
/// The most fixed steps, and the most states kept while one stretch looks
/// for its period, before the walk gives the decision back.
inline size_t continuation_schedule_max_entries = 4096;
/// Debug counters: walks taken, and walks given back by reason.
inline size_t continuation_schedule_engaged = 0;
inline size_t continuation_schedule_fallback[4] = { 0, 0, 0, 0 };
/// Walks that answered, never reset: `transform_to_execution` compares it
/// before and after a request to know whether its value may come from a walk.
inline size_t continuation_schedule_answered = 0;
/// Debug record of the last walk taken: one `(mu, lambda)` per jumped
/// stretch, from the last stretch to the first; a stretch walked out with no
/// period found is recorded as `(n, 0)`.
inline std::vector<std::pair<size_t, size_t>> continuation_schedule_periods;

/// What one step of a jumped stretch gave (`jump_stretch`).
enum class schedule_step_outcome : int {
	ok, is_false, keeps_quantifier, normalize_failed
};

/// The result of `jump_stretch`.
template <typename S>
struct schedule_jump {
	enum class kind : int { period, walked_out, is_false, fallback };
	kind what = kind::fallback;
	continuation_schedule_fallback_reason reason =
		continuation_schedule_fallback_reason::size;
	/// For `period`: the iterates from `mu` on repeat with period `lambda`.
	size_t mu = 0, lambda = 0;
	/// The iterates computed, `seq[0]` the start; never past index `n`.
	std::vector<S> seq;
	/// The iterate equivalent to the one at index @p n.
	const S& at(int64_t n) const;
};

/**
 * @brief Iterate a step from @p x0 at most @p n times and find where the
 * iterates repeat (Brent's search, by identity and by @p equiv).
 *
 * @p step maps the previous iterate to the next one, or says it is false,
 * keeps a quantifier or failed. An iterate equal (by @p Less) to an earlier
 * one, or decided equivalent by @p equiv to the tortoise of a Brent round
 * once that tortoise is the 15th iterate or later, ends the search with
 * `(mu, lambda)`: every later iterate is equivalent to the one at
 * `mu + (j - mu) mod lambda`. No iterate past index @p n is ever computed, so
 * an iterate that is false is false within the @p n steps. With no repeat
 * found within @p n steps the result is `walked_out`, and more than
 * @p max_entries iterates give `fallback` with reason `size`.
 * @tparam S The iterate type.
 * @tparam Less Strict order of iterates, for the identity index.
 * @param x0 The first iterate.
 * @param n The number of steps; at least 1.
 * @param max_entries The most iterates computed.
 * @param step `schedule_step_outcome(const S& prev, S& next)`.
 * @param equiv `bool(const S& a, const S& b)`: true only when decided
 * equivalent; an undecided equivalence is false.
 */
template <typename S, typename Less, typename Step, typename Equiv>
schedule_jump<S> jump_stretch(const S& x0, int64_t n, size_t max_entries,
	const Step& step, const Equiv& equiv);

/// A scope of work that may be dropped: the bitvector time budget that runs out in it
/// and the pending reports it adds are kept from the boundary of the unit of work then.
/// Every exit calls one of keep_pending and drop_pending.
struct far_attempt_budget {
	report pending_before = take_pending_report();
	time_budget_handled budget;
	report dropped{};
	bool settled = false;
	far_attempt_budget() = default;
	far_attempt_budget(const far_attempt_budget&) = delete;
	far_attempt_budget& operator=(const far_attempt_budget&) = delete;
	/// A scope left without either call (a limit unwinding it) keeps the
	/// pending reports of both.
	~far_attempt_budget() {
		if (settled) return;
		try { keep_pending(); } catch (...) {}
	}
	bool ran_out() const { return budget.ran_out(); }
	/// What the attempt left in the budget state is dropped.
	void drop_budget() {
		(void) take_time_budget_exhausted();
		(void) take_time_budget_report();
	}
	/// The pending reports: those before the attempt, then its own.
	void keep_pending() {
		settled = true;
		report added = take_pending_report();
		pending_report() = std::move(pending_before);
		note_pending_report(std::move(added));
	}
	/// The pending reports before the attempt; its own are set aside.
	void drop_pending() {
		settled = true;
		dropped = take_pending_report();
		pending_report() = std::move(pending_before);
	}
};

/**
 * @brief Transform a normalized Tau formula into execution form.
 *
 * Replaces the always part by its unbounded continuation and folds the
 * `sometimes` clauses into eventual-variable flags whose raising is then
 * searched. With two or more `sometimes` clauses each is first decided
 * alone with the always part, and one refuted alone refutes @p fm. With
 * `TAU_CACHE` the result is memoized per (formula, start time,
 * @p clause_aw_warm_up, @p use): a value a backward walk or the direct
 * fixpoint route answered under `verdict` alone, every other value under
 * `head`, where a `verdict` request also looks; the memo is dropped when
 * `verdict_budget_fingerprint` changes. Its searches have no step cap: the
 * user's time and memory limits bound them.
 * @tparam node Tree node type.
 * @param fm Normalized Tau formula; a single DNF clause.
 * @param start_time Starting time step (default: 0).
 * @param output When `true`, print diagnostic messages (default: `false`).
 * @param clause_aw_warm_up Lookback of the always part of the clause @p fm
 * is a part of (default: 0). The always statements of @p fm are asked from
 * @p start_time plus the greater of it and their own lookback, since every
 * always statement of a clause starts at the deepest lookback of any (README
 * "Lookback initialization"); the interpreter decides a clause one part at a
 * time.
 * @param use Who reads the result (`continuation_use`); with `verdict` or
 * `verdict_route_asked` a non-F result is only a witness that @p fm is
 * satisfiable, not a formula to execute.
 * @return Formula ready for step-by-step execution (`F` when @p fm has no
 * satisfiable continuation); an error when @p fm is null, still holds a
 * function or predicate reference, nests a temporal operator inside an
 * `always` or `sometimes` clause, has a temporal operator below a negation
 * or another connective than a conjunction (`temporal_layer_is_positive`),
 * or when a step cap, the time budget or a normalization stops the search
 * before a verdict.
 *
 * @par Example
 * @code{.cpp}
 * // Unsatisfiable clause: o1 is always 0, yet must sometimes be both 0 and 1
 * // (see the test case "equal_lookback_two_st" in
 * // tests/integration/satisfiability/test_integration-satisfiability-bool.cpp)
 * tref fm = create_spec(
 *     "(always o1[t] = 0) && (sometimes o1[t] = 0) && (sometimes o1[t] = 1).");
 * CHECK(transform_to_execution<node_t>(fm).value() == tau::_F());
 *
 * // Satisfiable bitvector conditional: holds for every possible input
 * // (see the REPL test realizable_cmd-bv-simple_conditional_case in
 * // tests/repl/commands/test_repl-realizable_cmd.cmake)
 * tref fm2 = create_spec(
 *     "(always i1[t]:bv[16] = { 1 } ? o1[t]:bv[16] = { 0 } : o1[t]:bv[16] = { 1 }).");
 * CHECK(transform_to_execution<node_t>(fm2).value() != tau::_F());
 * @endcode
 */
template <NodeType node>
result<tref> transform_to_execution(tref fm, const int_t start_time = 0,
	const bool output = false, const int_t clause_aw_warm_up = 0,
	const continuation_use use = continuation_use::head);

/**
 * @brief Whether the temporal layer of @p fm is a positive combination: no
 * temporal operator sits below a negation, an implication, an equivalence,
 * an exclusive or or a conditional that is reached from the root through
 * conjunctions and disjunctions.
 *
 * Each path of such a formula (`expression_paths`) is a conjunction whose
 * temporal conjuncts are temporal operators themselves, which is what the
 * always/sometimes machinery reads: it takes the `always` and the
 * `sometimes` statements found in a clause as the statements of that clause.
 * A formula the normalizer leaves as written can fail this: in
 * `!((always X) || (Y U Z))` the `always X` is no statement of the clause,
 * and reading it as one decides another formula. The bodies of temporal
 * operators and of quantifiers are not inspected.
 * @tparam node Tree node type.
 * @param fm Formula to inspect; must not be null.
 */
template <NodeType node>
bool temporal_layer_is_positive(tref fm);


/**
 * @brief True iff the realizability of @p fm needs the game although it has
 * no operator beyond the safety pipeline.
 *
 * The safety pipeline decides each disjunct of a formula alone, which is
 * exact only without inputs: a strategy may wait for the inputs before it
 * picks the disjunct to fulfil, as in `(G A) -> (G B)` over an input. True
 * when @p normalized, the normalized @p fm, has more than one path, @p fm
 * reads an input, and the game takes @p fm whole (it has a sometimes or a
 * Boolean combination of models; otherwise the game hands it back). One
 * disjunct that is satisfiable alone is still exact: is_tau_formula_sat
 * reads one when the game gives no verdict (no ltlsynt, say).
 * @tparam node Tree node type.
 * @param fm Formula as given.
 * @param normalized @p fm after normalization.
 * @return `true` iff @p fm goes to the game.
 */
template <NodeType node>
bool disjunction_needs_game(tref fm, tref normalized);

/**
 * @brief Whether some program meets a Tau formula whatever the inputs are:
 * realizability. The name is older than this meaning.
 *
 * The direct fixpoint route is asked first where it reads the formula, then
 * the Tau fixpoints, then the LTL pipeline.
 *
 * Full-LTL formulas (and Boolean
 * combinations of models the safety pipeline cannot read) go to the
 * LTL(ABA) realizability check; the rest is normalized and each DNF path is
 * decided by `transform_to_execution`. With `TAU_CACHE` the verdict is
 * memoized per (formula, start time, @p clause_aw_warm_up) unless @p output
 * is set, and the memo is dropped when `verdict_budget_fingerprint` changes.
 * @tparam node Tree node type.
 * @param fm Tau formula to test; must not be null.
 * @param start_time Starting time step (default: 0).
 * @param output When `true`, print diagnostic messages (default: `false`).
 * @param clause_aw_warm_up Lookback of the always part of the clause @p fm
 * is a part of (default: 0, which leaves the answer of `sat` as it is): on
 * the safety route the always statements of @p fm are asked from
 * @p start_time plus the greater of it and their own lookback, as
 * `transform_to_execution` asks them. The pointwise revision decides one
 * part of an update clause at a time. The LTL(ABA) check asks the always
 * statements among the top-level conjuncts of @p fm from the warm-up too;
 * one under a disjunction or a negation keeps its own lookback.
 * @return `true` if the formula is satisfiable: it can be executed
 * indefinitely whatever the inputs (README "Satisfiability"), which for
 * full LTL (U/R/W/S/T, nested temporal operators) is realizability; an
 * error result when that could not be decided (backend failure, a cap that
 * gave up).
 *
 * @par Example
 * @code{.cpp}
 * // Unsatisfiable: "always" forces o1 to be 0 at every time step, but the
 * // "sometimes" clause demands a time step where o1[t] = 1 while o1[t-1] = 0
 * // (see the test case "equal_lookback_one_st" in
 * // tests/integration/satisfiability/test_integration-satisfiability-bool.cpp)
 * tref fm_unsat = create_spec(
 *     "(always o1[t-1] = 0) && (sometimes o1[t] = 1 && o1[t-1] = 0).");
 * CHECK(!is_tau_formula_sat<node_t>(fm_unsat).value());
 *
 * // Satisfiable: "always" pins o1 to the constant 1, and "sometimes" only
 * // constrains the unrelated stream o2
 * // (see the test case "smaller_lookback_one_st" in
 * // tests/integration/satisfiability/test_integration-satisfiability-bool.cpp)
 * tref fm_sat = create_spec(
 *     "(always o1[t] = o1[t-1] && o1[t-1] = 1) && (sometimes o2[t] = 0).");
 * CHECK(is_tau_formula_sat<node_t>(fm_sat).value());
 * @endcode
 */
template <NodeType node>
result<bool> is_tau_formula_sat(tref fm, const int_t start_time = 0,
	const bool output = false, const int_t clause_aw_warm_up = 0);

/**
 * @brief @p fm with each read of an input at a fixed step before step 0
 * (`i1[-1]`) read as an output at that step: a value the system chooses.
 *
 * Such a read is in the text of a Tau constant only, as in an update: a
 * specification and a run refuse it. The zero test of a Tau constant is
 * unrealizability with the inputs universal and the past chosen by the
 * system, and the past is every step before step 0, its inputs included: the
 * specification of a Tau constant (a set of programs) floats, read at any
 * position of a trace, and its value
 * must not change when it is put into an update that reads the run's
 * history there. So an input read before step 0 is decided as an output
 * read before step 0 is: one value the system chooses before the play. The
 * output gets a fresh name, one per stream and step, an output by its
 * prefix, which no stream of @p fm has at any depth of its Tau constants.
 * @tparam node Tree node type.
 * @param fm Formula to decide; returned as it is when it reads no input
 * before step 0.
 * @return @p fm with those reads renamed.
 */
template <NodeType node>
tref inputs_before_start_as_outputs(tref fm);


/**
 * @brief Keep the warm-up of each clause of @p fm at its lookback as written.
 *
 * A clause asks nothing before the deepest lookback it reads (README
 * "Lookback initialization"). The clauses of a written conjunction are its
 * always part (every always statement whose body has no temporal operator,
 * merged), each other conjunct headed by `always`, `sometimes`, `U`, `R` or
 * `W`, or the whole formula when it has no temporal operator. Normalization
 * can drop the literal that carries that lookback, a tautology such as
 * `o1[t-2] = o1[t-2]` or one absorbed by another always statement; whether
 * it does is read off the body rebuilt through the construction hooks,
 * the tree the decision procedures normalize. Such a clause gets the
 * literal `o__warmup[t-k] = 0` on a fresh output of the
 * Boolean carrier type, `k` the written lookback; execution never prints
 * this stream. A clause read positively gets it conjoined to its body. A
 * clause read under a negation gets its negation disjoined, so that the
 * marker is conjoined once the negation is pushed through the temporal
 * operator; there each always statement of the always part keeps the always
 * part's lookback. Clauses under `<->`, `^` or `?:`, full-LTL clauses under
 * a negation and clauses that call a definition are left as they are.
 * Over finite traces every clause starts at step 0, so @p fm is returned as it
 * is.
 *
 * Run it on the formula that is decided, as written: after any negation the
 * decision applies and before the construction hooks fold it (`tau::reget`,
 * `api::simplify`). A formula pinned for one polarity must not be negated
 * afterwards.
 * @tparam node Tree node type.
 * @param fm Formula, typed but not yet rebuilt through the hooks.
 * @return @p fm with the clauses pinned, built without the hooks, or the
 * error of a normalization that failed.
 *
 * @par Example
 * @code{.cpp}
 * // (always o2[t] = 1 && o1[t-2] = o1[t-2]) && (sometimes o2[t-1] = 0)
 * // becomes (always o2[t] = 1 && o1[t-2] = o1[t-2] && o__warmup[t-2] = 0)
 * //         && (sometimes o2[t-1] = 0)
 * // and under a negation the always body becomes
 * // (o2[t] = 1 && o1[t-2] = o1[t-2]) || o__warmup[t-2] != 0
 * @endcode
 */
template <NodeType node>
result<tref> pin_written_warm_ups(tref fm);

/**
 * @brief @p fm with each always statement among its top-level conjuncts asked
 * from step @p warm_up on, when its body reads less far back.
 *
 * The body gets the marker `o__warmup[t-warm_up] = 0` of pin_written_warm_ups,
 * a fresh output that holds at every step. The game starts a clause at the
 * deepest lookback it reads (skeleton_clause_start), so the marker starts the
 * statement where the safety route starts it with the same warm-up
 * (transform_to_execution); unlike a tautology on a stream of the body, no
 * normalization folds it. An always statement under a disjunction or a negation
 * keeps its own lookback.
 * @tparam node Tree node type.
 * @param fm Formula with its statements as top-level conjuncts.
 * @param warm_up Step the always statements start at.
 * @return The formula, built without the hooks; @p fm itself when nothing
 * changes.
 */
template <NodeType node>
tref always_statements_from_warm_up(tref fm, const int_t warm_up);

/**
 * @brief Check whether temporal formula @p f1 implies @p f2 on every trace.
 *
 * The implication is decided over traces: the refutation `f1 && !f2` is
 * normalized as written and decided with every input stream read as an
 * output (`inputs_as_outputs`, as `api::valid_spec` does; `trace_check_sat`),
 * and `false` means some trace satisfies @p f1 and violates @p f2. This is the
 * reading of a validity check (`is_tau_impl(T, fm)`), of the Tau algebra's
 * `= 1` of a literal (every program realizes a specification exactly when
 * it holds on every trace), of the trace-level formula splitter
 * (splitter.h) and of the pointwise revision checks; which programs a
 * specification or an expression of tau values admits, with the inputs
 * chosen by an environment, is the question of the compiler of set
 * expressions (`api::program_set_realizable`), not of this check.
 * @tparam node Tree node type.
 * @param f1 Antecedent formula.
 * @param f2 Consequent formula.
 * @return `true` if every trace of @p f1 satisfies @p f2, `false` as soon
 * as one disjunct of the check is satisfiable; an error (UNKNOWN) when no
 * disjunct is satisfiable and one of them is undecided, or when
 * normalization fails. A check with full-LTL operators is decided by
 * `is_tau_formula_sat` on the same trace reading.
 *
 * @par Example
 * @code{.cpp}
 * // o1[t] = 1 trivially implies o1[t] = 1 || o2[t] = 0, regardless of o2:
 * // negating the implication gives (always o1[t] = 1) && (sometimes
 * // o1[t] != 1 && ...), which contradicts the "always" part and is
 * // therefore unsatisfiable, so the implication holds. This mirrors the
 * // "is fm valid/a tautology" idiom of api::valid_spec
 * // (`is_tau_impl<node>(tau::_T(), nfm)`) and src/boolean_algebras/tau/tau_ba.tmpl.h.
 * tref f1 = create_spec("always o1[t] = 1.");
 * tref f2 = create_spec("always (o1[t] = 1 || o2[t] = 0).");
 * bool result = is_tau_impl<node_t>(f1, f2).value();
 * // CHECK(result == true);
 * @endcode
 */
template <NodeType node>
result<bool> is_tau_impl(tref f1, tref f2);

/**
 * @brief Check whether two closed temporal formulas hold on the same traces.
 *
 * The formulas must be closed (no free variables). The check is decided
 * over traces as in `is_tau_impl`: two specifications over an input
 * that no program realizes alike, such as `always (sometimes i1[t] = 1)`
 * and `F`, are not equivalent here, since their traces differ; the Tau
 * algebra compares their sets of programs instead.
 * @tparam node Tree node type.
 * @param f1 First formula (closed).
 * @param f2 Second formula (closed).
 * @return `true` if @p f1 and @p f2 have identical traces, `false` as soon
 * as one disjunct of the check is satisfiable; an error (UNKNOWN) when no
 * disjunct is satisfiable and one of them is undecided, or when
 * normalization fails. A check with full-LTL operators is decided by `is_tau_formula_sat` on
 * the same trace reading.
 *
 * @par Example
 * @code{.cpp}
 * // o1[t] = 1 and its double negation !(o1[t] != 1) describe the same
 * // models: negating the biconditional and checking satisfiability yields
 * // an unsatisfiable formula, so the two are equivalent.
 * tref f1 = create_spec("always o1[t] = 1.");
 * tref f2 = create_spec("always !(o1[t] != 1).");
 * bool result = are_tau_equivalent<node_t>(f1, f2).value();
 * // CHECK(result == true);
 * @endcode
 */
template <NodeType node>
result<bool> are_tau_equivalent(tref f1, tref f2);

/**
 * @brief Check whether two formulas are equal at every step of every trace.
 *
 * Asked is whether at some step of some trace, for some values of the free
 * variables, one holds and the other does not: `sometimes !(f1 <-> f2)`, with
 * each free variable as an uninterpreted constant, which has one value for the
 * whole trace, and every input stream read as an output. So two formulas that
 * are equal here can replace each other below any operator. A read before step 0
 * has any value, the same at every step that reads it; two formulas that are equal
 * when each comparison with such a read is false there, or each is true, and not
 * for all values, are left undecided. are_tau_equivalent
 * compares closed formulas at step 0 only, and are_nso_equivalent reads
 * neither time constraints nor temporal operators as what they say.
 *
 * The direct fixpoint route alone is asked, with a bounded amount of work that is
 * counted and not timed (fixpoint_route_verdict_within). Past it there is no
 * answer, as where the route takes no such question.
 * @tparam node Tree node type.
 * @param f1 First formula, without calls.
 * @param f2 Second formula, without calls.
 * @return `true` if the two are equal at every step, `false` if they differ
 * somewhere; an error when that is not decided.
 *
 * @par Example
 * @code{.cpp}
 * // equal on a trace that never changes, and not in general:
 * tref f1 = get_nso_rr<node_t>(tau::get("o1[t] = x.")).value().main->get();
 * tref f2 = get_nso_rr<node_t>(tau::get("(o2[t] = 0) U (o1[t] = x)."))
 *	.value().main->get();
 * bool result = are_equal_at_every_step<node_t>(f1, f2).value();
 * // CHECK(result == false);
 * @endcode
 */
template <NodeType node>
result<bool> are_equal_at_every_step(tref f1, tref f2);

// Support-component factoring (defined in boolean_algebras/tau/tau_ba.tmpl.h,
// same translation unit): factored_tau_realizable and factored_tau_valid let
// simp_tau_unsat_valid below decide its validity and per-path
// satisfiability tests unit-wise where that is exact.
/// @brief Unit-wise realizability of @p fm, the test is_tau_formula_sat
/// makes: 1 realizable, 0 unrealizable, -1 not applicable (the caller falls
/// back to the monolithic check); no value when the decision of a group
/// failed.
template <typename node> result<int> factored_tau_realizable(tref fm);
/// @brief Unit-wise validity of @p fm: 1 valid, 0 not valid, -1 not
/// applicable (the caller falls back to the monolithic check); no value when
/// the decision of a unit failed.
template <typename node> result<int> factored_tau_valid(tref fm);

/**
 * @brief Simplify @p fm by removing unsatisfiable or valid temporal sub-formulas.
 *
 * A valid @p fm becomes `T`; validity is decided only at @p start_time
 * `0`. Otherwise @p fm is normalized and every DNF
 * path that is not unsatisfiable is kept, and so is every path that reads an
 * input, whose zero test does not distribute over `|`; the kept paths are deduplicated
 * and absorbed by `simplify_dnf_clauses`. With component factoring on
 * (`pack_ba_component_factoring_enabled`) and @p start_time `0`, validity
 * and each path's satisfiability are decided unit-wise where that is exact.
 * An undecided validity only skips that simplification.
 * @tparam node Tree node type.
 * @param fm Formula to simplify; must not be null.
 * @param start_time Starting time step (default: 0).
 * @param output When `true`, print diagnostic messages (default: `false`).
 * @param may_be_valid `false` when the caller knows @p fm is not valid:
 * the validity checks are skipped (default: `true`).
 * @return Simplified formula (`F` when no path is satisfiable); an error
 * when normalization fails or a path's satisfiability cannot be decided.
 *
 * @par Example
 * @code{.cpp}
 * // First disjunct is unsatisfiable (o2[t] cannot be both 0 and 1 at the
 * // same time step), second disjunct is satisfiable. fm is not valid, so it
 * // is normalized into DNF paths and each path that is not unsatisfiable is
 * // kept; the unsatisfiable first disjunct is therefore dropped from the
 * // result.
 * tref fm = create_spec(
 *     "(always (o2[t] = 0 && o2[t] = 1)) || (always o1[t] = 1).");
 * tref result = simp_tau_unsat_valid<node_t>(fm).value();
 * // The unsatisfiable disjunct is dropped; result is satisfiability-
 * // equivalent to create_spec("always o1[t] = 1."). The exact printed
 * // form of `result` is not asserted here since simp_tau_unsat_valid does
 * // not guarantee a particular normal form for the surviving disjuncts.
 * @endcode
 */
template <NodeType node>
result<tref> simp_tau_unsat_valid(tref fm, const int_t start_time = 0,
	const bool output = false, const bool may_be_valid = true);

} // namespace idni::tau_lang

#include "satisfiability.tmpl.h"

#endif // __IDNI__TAU__SATISFIABILITY_H__
