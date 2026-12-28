// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file early_time.h
 * @brief Coverage of reads before step 0 for `explicit` and run revision.
 *
 * A read x[t-k] is covered if it matters only at steps t >= k. Starting
 * with all steps, walk restricts each operand to the steps where its
 * siblings let it matter (truth_steps). All time variables name the same
 * step. Future operators extend the set forward, past operators backward.
 * With no played history the left side of since or trigger starts at 1.
 *
 * Decisions use start_reads_at_zero (docs/design/time.md). Only `explicit`
 * and `explicit_valid` write into a formula the starts of a specification that
 * begins at its deepest lookback.
 */

#ifndef __IDNI__TAU__EARLY_TIME_H__
#define __IDNI__TAU__EARLY_TIME_H__

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "tau_tree.h"
#include "io_context.h"
#include "ltl_aba_limits.h"

namespace idni::tau_lang {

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
 * @brief The uncovered reads of @p spec, in tree order. @p spec is a `spec`,
 * a `wff`, or any tree holding them (a REPL command): each top-most `wff`
 * is checked from step 0, and so is the body of each definition. History
 * references and the formulas inside `{ }` constants are not looked into.
 */
template <NodeType node>
std::vector<early_time_read> early_time_uncovered_reads(tref spec);

/**
 * @brief Write the former deepest-lookback starts of @p spec as guards or
 * shifts. Return "not rewritten: ..." for unsupported shapes. Decisions
 * and runs now start at step 0.
 *
 * On infinite traces the invariants of a clause share their deepest
 * lookback. Other statements start at their own. Shift a group together
 * when possible, otherwise guard it. Each alternative of a disjunction
 * needs its own start. Refuse when a shared clause would change it.
 * With @p as_valid group the statements of the negation.
 *
 * On finite traces guard each comparison in place (guard_reads_outside_trace).
 * @p inferred supplies stream and constant types for the text as written.
 * Without it a constant written without a type is read as tau.
 *
 * Name the first call, including one in a tau constant. Unused definitions
 * stay as written. See README, "Reads before step 0 and the explicit command",
 * for the supported shapes.
 */
template <NodeType node>
result<tref> rewrite_explicit_time(tref spec, bool as_valid = false,
	tref inferred = nullptr);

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
