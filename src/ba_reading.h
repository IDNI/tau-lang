// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The reading of the Boolean operations on tau-typed values during a run.

#ifndef __IDNI__TAU__BA_READING_H__
#define __IDNI__TAU__BA_READING_H__

namespace idni::tau_lang {

/**
 * @brief Depth of the interpreter activity in progress (tau_ba_trace_scope).
 * Inside a run the Boolean operations on tau-typed stream values keep the
 * trace reading, the one the pointwise revision checks use, whatever the
 * `ba-complement` option says (ba_complement_program).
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
 * step's solver tries to write.
 */
inline thread_local unsigned run_values_depth = 0;

/// Marks a run's step or update for its lifetime (run_values_depth).
struct run_values_scope {
	run_values_scope() { ++run_values_depth; }
	~run_values_scope() { --run_values_depth; }
	run_values_scope(const run_values_scope&) = delete;
	run_values_scope& operator=(const run_values_scope&) = delete;
};

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_READING_H__
