// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// How a run reads the tau-typed values of its steps and updates.

#ifndef __IDNI__TAU__BA_READING_H__
#define __IDNI__TAU__BA_READING_H__

#include "scoped_value.h"

namespace idni::tau_lang {

/// Depth of a step or update. The solver and the tau algebra may reuse
/// comparisons and overlaps during a step.
inline thread_local unsigned run_values_depth = 0;

/// Marks a run's step or update for its lifetime (run_values_depth).
struct run_values_scope : scoped_value<unsigned> {
	run_values_scope() : scoped_value(run_values_depth, run_values_depth + 1) {}
};

/**
 * @brief Depth of a run in progress (run_update_scope): its construction,
 * a step or an update. There an update the run carries (tau_ba::run_update)
 * is read by its normalization alone, since whether it has a program
 * depends on the steps before the one it takes effect at, which the
 * revision reads (interpreter::read_history). Every other tau value is a
 * formula, read as one inside a run as outside it.
 */
inline thread_local unsigned run_update_depth = 0;

/// Marks a run's construction, step or update for its lifetime
/// (run_update_depth).
struct run_update_scope : scoped_value<unsigned> {
	run_update_scope() : scoped_value(run_update_depth, run_update_depth + 1) {}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_READING_H__
