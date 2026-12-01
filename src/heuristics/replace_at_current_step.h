// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file replace_at_current_step.h
 * @brief Replacing formulas by what they are at the step a formula is read
 * at, never below a temporal operator that reads them at another step.
 *
 * The path simplification replaces each conjunct of a conjunction by `T`
 * where the conjunction holds it, and a Boole split replaces its pivot atom
 * by `T` in one branch and by `F` in the other. Both values hold at the step
 * the formula is read at. A temporal operator (`G`, `F`, `U`, ...) reads its
 * operands at other steps, where an atom that reads a stream at a relative
 * step, such as `o1[t] = 0`, can have another value: in
 * `o1[t] = 0 && F(o1[t] != 0)` the `o1[t]` under `F` names a later step, and
 * replacing it there by what holds now turns a satisfiable formula into `F`.
 */

#ifndef __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__
#define __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__

namespace idni::tau_lang {

/**
 * @brief Whether the value of @p fm depends on the step it is read at: it
 * reads a stream at a relative step (an offset that is not an integer, as in
 * `o1[t]` or `o1[t-1]`) or holds a time constraint (`[t > 3]`).
 *
 * A formula that does not, one that reads streams at fixed steps only
 * (`o1[0]`) or reads none, has the same value at every step.
 * @tparam node Tree node type.
 * @param fm A formula or a term.
 * @return `true` if @p fm holds a relative stream offset or a time
 * constraint.
 */
template <NodeType node>
bool reads_current_step(tref fm);

/**
 * @brief Replace the keys of @p changes in @p fm by their values, where each
 * key has its value at the step @p fm is read at.
 *
 * Below a temporal operator of @p fm (any that `is_temporal_quantifier`
 * names) only the keys that do not `reads_current_step` are replaced, since
 * there the others name other steps. Elsewhere every key is replaced. When
 * no key reads the current step, or @p fm holds no temporal operator, this
 * is `rewriter::replace`.
 * @tparam node Tree node type.
 * @param fm The formula to rewrite.
 * @param changes Each key mapped to its value at the step of @p fm.
 * @return @p fm with the keys replaced.
 *
 * @par Example
 * Replacing `o1[t] = 0` by `T` leaves `o2[t] = 0 || F(o1[t] = 0)` as it is,
 * while replacing `o1[0] = 0` by `T` turns `o2[t] = 0 || F(o1[0] = 0)`
 * into `T`.
 */
template <NodeType node>
tref replace_at_current_step(tref fm, const subtree_map<node, tref>& changes);

/**
 * @brief `replace_at_current_step` of the single change of @p what, which has
 * the value @p with at the step @p fm is read at.
 * @tparam node Tree node type.
 * @param fm The formula to rewrite.
 * @param what The formula to replace.
 * @param with Its value at the step of @p fm.
 * @return @p fm with @p what replaced.
 */
template <NodeType node>
tref replace_at_current_step(tref fm, tref what, tref with);

} // namespace idni::tau_lang

#include "replace_at_current_step.tmpl.h"

#endif // __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__
