// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The reading of the Boolean operations on tau-typed values during a run.

#ifndef __IDNI__TAU__BA_READING_H__
#define __IDNI__TAU__BA_READING_H__

namespace idni::tau_lang {

/**
 * @brief Depth of the interpreter activity in progress (tau_ba_trace_scope).
 * Inside a run the Boolean operations on tau-typed stream values keep the
 * trace reading, the one the pointwise revision checks use, where outside
 * one they are the set operations of their type (ba_complement_program).
 */
inline unsigned tau_ba_trace_depth = 0;

/// Marks an interpreter activity for its lifetime (tau_ba_trace_depth).
struct tau_ba_trace_scope {
	tau_ba_trace_scope() { ++tau_ba_trace_depth; }
	~tau_ba_trace_scope() { --tau_ba_trace_depth; }
	tau_ba_trace_scope(const tau_ba_trace_scope&) = delete;
	tau_ba_trace_scope& operator=(const tau_ba_trace_scope&) = delete;
};

/**
 * @brief Depth of a run's step or update in progress (run_values_scope).
 * The tau-typed values a run reads there, its inputs and updates among
 * them, are decided as before: a `{ }` block that reads a constant `<:c>`
 * is not replaced by the condition it places on the value
 * (tau_zero_condition, tau_one_condition). The run has read them at the
 * values it chose already (interpreter::read_input_constants,
 * plan_update); a constant left in them is one the run does not hold (a
 * label an input names), and as a condition it would be a free symbol the
 * step's solver tries to write. An input's own blocks over such constants
 * of finitely many values are read with their condition (run_values_lift):
 * it stays inside the input's value.
 */
inline thread_local unsigned run_values_depth = 0;

/// Marks a run's step or update for its lifetime (run_values_depth).
struct run_values_scope {
	run_values_scope() { ++run_values_depth; }
	~run_values_scope() { --run_values_depth; }
	run_values_scope(const run_values_scope&) = delete;
	run_values_scope& operator=(const run_values_scope&) = delete;
};

/// Reads values as outside a run for its lifetime (run_values_depth 0):
/// a `{ }` block that reads a constant is replaced by the condition it
/// places on the value. For an input of a step whose blocks read constants
/// the run does not hold, each of a type of finitely many values
/// (interpreter::read): the condition stays inside the input's value, and
/// an update read so chooses the constant with it (plan_update).
struct run_values_lift {
	const unsigned saved = run_values_depth;
	run_values_lift() { run_values_depth = 0; }
	~run_values_lift() { run_values_depth = saved; }
	run_values_lift(const run_values_lift&) = delete;
	run_values_lift& operator=(const run_values_lift&) = delete;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_READING_H__
