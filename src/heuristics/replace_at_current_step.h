// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file replace_at_current_step.h
 * @brief Replacing a formula by what it is at the step it is read at, never
 * below an operator that reads it at another step.
 *
 * A Boole split replaces its pivot atom by `T` in one branch and by `F` in the
 * other. Both values hold at the step the formula is read at. A temporal
 * operator (`G`, `F`, `U`, ...) reads its operand at other steps, where an atom
 * that reads a stream at a relative step, such as `o1[t] = 0`, can have
 * another value: in `o1[t] = 0 && F(o1[t] != 0)` the `o1[t]` under `F` names a
 * later step, and replacing it there by what holds now turns a satisfiable
 * formula into `F`.
 */

#ifndef __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__
#define __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__

namespace idni::tau_lang {

/**
 * @brief Whether the value of @p fm depends on the step it is read at: it
 * reads a stream at a relative step or holds a reference (`depends_on_step`),
 * or it holds a time constraint (`[t > 3]`).
 *
 * A formula that does not, one that reads streams at fixed steps only
 * (`o1[0]`) or reads none, has the same value at every step.
 * @tparam node Tree node type.
 * @param fm A formula or a term.
 * @return `true` if the value of @p fm holds at the current step only.
 */
template <NodeType node>
bool reads_current_step(tref fm);

/**
 * @brief Replace @p what, which has the value @p with at the step @p fm is
 * read at, as far as that value carries: everywhere in @p fm, or outside
 * every temporal operator (any that `is_temporal_quantifier` names) when
 * @p what `reads_current_step`.
 * @tparam node Tree node type.
 * @param fm The formula to rewrite.
 * @param what The formula to replace.
 * @param with Its value at the step of @p fm.
 * @return @p fm with @p what replaced.
 *
 * @par Example
 * Replacing `o1[t] = 0` by `T` leaves `o2[t] = 0 || F(o1[t] = 0)` as it is,
 * while replacing `o1[0] = 0` by `T` turns `o2[t] = 0 || F(o1[0] = 0)`
 * into `T`.
 */
template <NodeType node>
tref replace_at_current_step(tref fm, tref what, tref with);

} // namespace idni::tau_lang

#include "replace_at_current_step.tmpl.h"

#endif // __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__
