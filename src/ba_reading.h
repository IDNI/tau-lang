// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// How a run reads the tau-typed values of its steps and updates.

#ifndef __IDNI__TAU__BA_READING_H__
#define __IDNI__TAU__BA_READING_H__

#include "scoped_value.h"

namespace idni::tau_lang {

/**
 * @brief Depth of a run's step or update in progress (run_values_scope).
 * The tau-typed values a run reads there, its inputs and updates among
 * them, are decided as before: a `{ }` block that reads a constant `<:c>`
 * is not replaced by the condition it places on the value
 * (tau_zero_condition, tau_one_condition). The run has read them at the
 * values it chose already (interpreter::read_input_constants,
 * plan_update); a constant left in them is one the run does not hold (a
 * label an input names), and as a condition it would be a free symbol the
 * step's solver tries to write. What an input says of such a constant is
 * written as a condition before the step (run_values_lift,
 * interpreter::with_conditions_on_constants): it stays inside the input's
 * value.
 */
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
 * formula, read as one inside a run as outside it. Unlike run_values_depth
 * no read lifts it: an input read with its conditions (run_values_lift) is
 * still read inside the run.
 */
inline thread_local unsigned run_update_depth = 0;

/// Marks a run's construction, step or update for its lifetime
/// (run_update_depth).
struct run_update_scope : scoped_value<unsigned> {
	run_update_scope() : scoped_value(run_update_depth, run_update_depth + 1) {}
};

/// Reads values as outside a run for its lifetime (run_values_depth 0):
/// a `{ }` block that reads a constant is replaced by the condition it
/// places on the value. For an input of a step whose blocks read constants
/// the run does not hold, each of a type of finitely many values
/// (interpreter::read): the condition stays inside the input's value, and
/// an update read so chooses the constant with it (plan_update).
struct run_values_lift : scoped_value<unsigned> {
	run_values_lift() : scoped_value(run_values_depth, 0) {}
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_READING_H__
