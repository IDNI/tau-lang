// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file early_time.h
 * @brief The early-time rule: which stream reads `x[t-k]` a specification
 * asks at a step before k, the warning that names them, and the rewrite
 * that writes today's start of each statement into the formula.
 *
 * The rule: every specification starts at
 * t = 0, a time constraint is an absolute position, and a data atom that
 * reads back k steps is false at every step t < k, as a whole (so
 * `x[t-1] != 0` is false at step 0 while `!(x[t-1] = 0)` is true there).
 * The engine does not decide by this rule yet (it starts each clause at its
 * deepest lookback, README "Lookback initialization"); this file only finds
 * the reads the rule makes false and rewrites a specification into one
 * whose meaning is the same under both.
 *
 * A read `x[t-k]` with k > 0 is *covered* when, on the path from the root
 * to the read, the formula guarantees t >= k, so that the value the rule
 * gives its atom before step k never matters. The analysis computes a
 * set of steps top-down (a lower bound L on t in the list below), all
 * steps at the root:
 *
 * - a time constraint that must hold for the read to matter raises L. A
 *   conjunct matters only where its sibling conjuncts hold, a disjunct
 *   only where its siblings fail, the right side of `->` only where the
 *   left holds, the left side only where the right fails (`<-` mirrored),
 *   the branches of `c ? a : b` only where `c` holds, resp. fails. What a
 *   sibling's truth (or falsity) says about t is computed with a polarity
 *   bit through `!`, `&&`, `||`, `->`, `<-`, `<->`, `^^`, `?:`, `all`,
 *   `ex`, `T` and `F` (early_time_guard_bound). `!` itself does not
 *   change where its operand matters, so it passes L on.
 * - the future operators (`G`, `F`, `U`, `R`, `W`), `A`, `E` and the
 *   quantifiers pass L on: their operands are asked at the step they are
 *   asked at or later.
 * - the past operators `S`, `T`, `H`, `O` reset L to 0 for their operands,
 *   which are asked at earlier steps: a guard must stand inside them.
 *   The left operand of `S` and of `T` is never asked at step 0 (the
 *   tester of `a S b` is `b || (a && the state one step back)`, false
 *   before step 0), so L is 1 there.
 * - fixed positions `x[3]`, reads at `t` and forward reads `x[t+k]` need
 *   no cover.
 * - the formula φ of a semantic negation `-φ` is a specification of its
 *   own, decided by its realizability: its reads are checked from L = 0,
 *   and they do not move the start of the statement around it.
 *   rewrite_explicit_time writes the starts of φ into it as guards, and
 *   never shifts a statement that holds `-φ`.
 *
 * All time variables of a formula name the same step (the engine reads
 * `o1[t]` and `o1[s]` as the same position), so a guard on any of them
 * bounds a read on any other.
 *
 * Nothing here changes how a formula is decided.
 */

#ifndef __IDNI__TAU__EARLY_TIME_H__
#define __IDNI__TAU__EARLY_TIME_H__

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

#include "tau_tree.h"
#include "io_context.h"
#include "ltl_aba_limits.h"

namespace idni::tau_lang {

/**
 * @brief Whether the early-time warnings are on: the TEMPORARY development
 * switch, the environment variable `TAU_EARLY_TIME_WARNINGS_TEMPORARY`.
 *
 * When on, the REPL commands that take a specification, a spec file, `tau
 * compile` and the updates of a run warn about each specification with a
 * read the early-time rule makes false (early_time_warning). Off by
 * default and on no option, help text or README table, because the engine
 * does not apply the rule yet: the step that does turns the warnings on
 * for good and deletes this switch. It is not an option of the options
 * repository on purpose: the project allows one obviously temporary
 * internal switch per development branch, and a
 * new option would change the option set that hosts such as the testnet
 * pin. The variable is read once, so nothing writes the switch while it is
 * read: `1` turns it on, unset, empty or `0` leaves it off, and any other
 * value leaves it off with a warning (review c14-03, c16-08: `true` was off
 * silently).
 */
inline bool early_time_warnings_on() {
	static const bool on = [] {
		const char* e = std::getenv("TAU_EARLY_TIME_WARNINGS_TEMPORARY");
		const std::string v = e ? e : "";
		if (v == "1") return true;
		if (!v.empty() && v != "0") TAU_LOG_WARNING
			<< "TAU_EARLY_TIME_WARNINGS_TEMPORARY=" << v << " is neither "
			"1 nor 0; the early-time warnings stay off";
		return false;
	}();
	return on;
}

/// The bound of a guard that cannot be met: everything under it is covered.
inline constexpr size_t early_time_never = std::numeric_limits<size_t>::max();

/// One read that is not covered.
struct early_time_read {
	tref read = nullptr;      ///< the `io_var` node of the read
	tref statement = nullptr; ///< its top-level conjunct (or definition body)
	size_t lookback = 0;      ///< k of `x[t-k]`
	size_t bound = 0;         ///< the earliest step the read may be asked at
};

/**
 * @brief The first step at which @p fm can be true (@p holds) or false
 * (`!holds`) as far as its time constraints say; @ref early_time_never
 * when it cannot be, 0 when nothing is known. @p fm is a `wff` node. The
 * steps are computed as sets, so `[t != 0] && [t != 1]` gives 2.
 */
template <NodeType node>
size_t early_time_guard_bound(tref fm, bool holds = true);

/**
 * @brief The uncovered reads of @p spec, in tree order. @p spec is a `spec`,
 * a `wff`, or any tree holding them (a REPL command): each top-most `wff`
 * is checked from L = 0, and so is the body of each definition. History
 * references and the formulas inside `{ }` constants are not looked into.
 */
template <NodeType node>
std::vector<early_time_read> early_time_uncovered_reads(tref spec);

/**
 * @brief The warning for the first read of @p spec that is not covered, ""
 * when every read is: it names the read and the earliest step it is asked
 * at, says the atom is false there, and prints its statement started at
 * its own deepest lookback k, guarded and (when every offset can move)
 * shifted forward. Both forms are covered.
 */
template <NodeType node>
std::string early_time_warning(tref spec);

/**
 * @brief @p spec with the start each statement has today written into it,
 * so that every read of the result is covered (it has the same meaning
 * under the early-time rule) and `sat`, `valid` and `realizable` give the
 * verdicts they give the input today; or an error "not rewritten: ..."
 * for a shape where that is not certain. This is the migration tool to
 * the early-time rule.
 *
 * Today (README "Lookback initialization") the statements a formula
 * reaches through conjunctions (with negations pushed inward) form one
 * clause: its `G` statements (an `F` under a negation) and its bare
 * top-level conjuncts are the always part, which starts at the deepest
 * lookback K of any of them, and each other statement starts at its own
 * deepest lookback k. Each alternative of a disjunction (`||`, `->`, a
 * negated `&&`) is a clause of its own, starting at its own lookback.
 * - the always part with K > 0: when each of its statements is a top-level
 *   bare conjunct or `G B` with a body free of temporal operators, and none
 *   has a time constraint, a fixed position, a past operator, `A`, `E` or
 *   a semantic negation,
 *   every one is shifted forward by K (every stream offset
 *   + K). Otherwise every one is guarded (one with `A` or `E` may be
 *   refused, see below): `G ([t > K-1] -> B)`, also a bare
 *   B, with the conjuncts of B that read no relative stream (`o2[0] = 0`)
 *   kept in a `G` of their own; `F ([t > K-1] && B)` for an `F` there. A
 *   statement that already holds before K is kept. Shifting some and
 *   guarding others would change today's meaning: forward reads move the
 *   shared start.
 * - a top-level statement of its own: shifted forward by k under the same
 *   conditions; otherwise, and inside a disjunction always,
 *   `G ([t > k-1] -> B)`, `F ([t > k-1] && B)`, or `F ([t = k] && S)` for
 *   U, R and W (S asked at step k; `G ([t = k] -> S)` under a negation,
 *   so that the negated statement stays a sometimes).
 * - the operand of a past operator is asked from its deepest lookback k on:
 *   `[t > k-1] -> x` on the left of `S`, the right of `T` and under `H`,
 *   `[t > k-1] && x` on the right of `S`, the left of `T` and under `O`.
 * - under `--ltl-semantics finite` nothing is shifted (a trace can end
 *   before the shifted obligation), and U, R and W that read back are
 *   refused, and so is an always statement (or a negated sometimes) that
 *   holds a fixed initializer and is not a top-level always: a trace can
 *   end before its guard opens, and the guard would drop the initializer.
 *
 * A formula that calls a definition (one of @p spec or one stored apart,
 * a recurrence included) is refused, naming the first call, and so is a
 * call in a `{ }` constant of tau, written or held as a value (a history
 * entry): neither reading a call through its definitions nor expanding it
 * kept the verdicts in every case. A definition that no call reaches reads
 * nothing and changes no verdict: it is kept as written, whatever it reads
 * or holds.
 *
 * Refused besides: a definition that a call reaches and that reads back or
 * holds a past operator, a `{ }` constant that reads back (the specification it holds reads a
 * stream before the current step, `x[t-k]` with k > 0, in its main formula,
 * in a definition that formula calls or in a constant inside them; today
 * such a specification starts at its deepest read, and a covered read
 * counts too, since it moves the start of the rest of the specification
 * and of what the constant is combined with), a
 * statement under `<->`, `^^`, `?:`, a quantifier, `A`, `E` or a past
 * operator, a statement that starts after step 0 and holds an `A` read
 * positively or an `E` read negatively (its guard would put the path
 * operator under `->`, where the engine does not reduce `A`), or any `A`
 * or `E` when the statement is neither an always nor a sometimes (its
 * guard can ask the operator at every step; `A` and `E` inside a semantic
 * negation do not count), two statements in one alternative of a disjunction, a read
 * back outside every statement beside one, and a negated sometimes in a
 * formula that reads back and holds `U`, `R`, `W` or a past operator
 * anywhere: there the engine does not start the negated sometimes with the
 * always part, and where it does start it is not read here. Also refused:
 * an always statement in an alternative of a disjunction that can share a
 * clause with another always statement (top-level, or in an alternative of
 * another disjunction) of a different deepest lookback, since today the
 * always statements of a clause start together; when they can share one
 * and agree, nothing is shifted.
 *
 * @p as_valid reads the formula as `valid` does: by the clauses of its
 * negation, so every polarity above is swapped. `sat`, `unsat`,
 * `realizable`, `unrealizable` and `run` read it as it stands.
 *
 * @p inferred is the same formula after type inference, when @p spec is
 * the formula as written: a `{ }` constant written without a type takes the
 * type inference gives it, and one of an algebra other than tau holds no
 * specification (`{ h(0) }` beside an nlang stream), as when it is written
 * with that type. Without it every constant written without a type is read
 * as tau.
 *
 * The rewrite of a formula that needs none is the formula itself.
 */
template <NodeType node>
result<tref> rewrite_explicit_time(tref spec, bool as_valid = false,
	tref inferred = nullptr);

/// early_time_warning when the warnings are on (early_time_warnings_on),
/// "" otherwise.
template <NodeType node>
std::string early_time_warning_if_on(tref spec) {
	return early_time_warnings_on() ? early_time_warning<node>(spec)
		: std::string();
}

/// The text of @p n, a tree as written, without the `:untyped` mark its
/// `{ }` constants carry before type inference (`{ c }:untyped:T`), so
/// that it parses again.
template <NodeType node>
std::string early_time_str(tref n);

/// `name[t-k]` of an `io_var` node.
template <NodeType node>
std::string early_time_read_str(tref io_var);

} // namespace idni::tau_lang

#include "early_time.tmpl.h"

#endif // __IDNI__TAU__EARLY_TIME_H__
