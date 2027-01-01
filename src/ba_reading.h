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

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BA_READING_H__
