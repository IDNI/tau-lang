// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file replace_at_current_step.h
 * @brief Replacing formulas by what they are at the step a formula is read
 * at, never below an operator that reads them somewhere else: at another
 * step, on another path or in another game.
 *
 * The path simplification replaces each conjunct of a conjunction by `T`
 * where the conjunction holds it, and a Boole split replaces its pivot atom
 * by `T` in one branch and by `F` in the other. Both values hold at the step
 * the formula is read at, on the path it is read on. Three kinds of operator
 * read their operand somewhere else:
 *
 * - A temporal operator (`G`, `F`, `U`, ...) reads it at other steps of the
 *   same path, where an atom that reads a stream at a relative step, such as
 *   `o1[t] = 0`, can have another value: in `o1[t] = 0 && F(o1[t] != 0)` the
 *   `o1[t]` under `F` names a later step, and replacing it there by what
 *   holds now turns a satisfiable formula into `F`.
 * - A path quantifier (`A`, `E`) reads it on the other paths from the current
 *   state. They share what the state has read, and differ in every stream
 *   value after it, one at a fixed step included: before step 1,
 *   `i1[1] = 0` on this path says nothing about `i1[1]` on another one.
 * - A semantic negation (`-`) reads it in its own game, started fresh:
 *   `- φ` says that φ is unrealizable, the same statement wherever it sits.
 *   No stream value of the formula around it is a value of that game, and
 *   neither is the value of a free variable or of an uninterpreted constant,
 *   which the game chooses anew: `x = 0 && -(x != 0)` is `F`, since
 *   `x != 0` is realizable.
 */

#ifndef __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__
#define __IDNI__TAU__REPLACE_AT_CURRENT_STEP_H__

#include <unordered_map>

namespace idni::tau_lang {

/**
 * @brief How far the value that a formula has at one step of one path
 * carries. Ordered: a later enumerator carries less far.
 */
enum class value_reach {
	/// To every step of every path from the current state: the formula
	/// reads no stream (`x = 0`).
	every_path,
	/// To every step of the path it is read on: the formula reads streams
	/// at fixed steps only (`o1[0] = 0`).
	one_path,
	/// No further than the step it is read at: the formula reads a stream
	/// at a relative step (an offset that is not an integer, as in `o1[t]`
	/// or `o1[t-1]`) or through a stream term without an offset, holds a
	/// time constraint (`[t > 3]`), holds a path quantifier, whose
	/// statement depends on the state it is asked at (before step 5
	/// `E(i1[5] = 0)` holds, and after it only where `i1[5]` was 0), or
	/// holds a reference (`k()`, `k(y)`), whose definition is not known
	/// here and may be given later as a read at the current step
	/// (`k() := o1[t]`).
	one_step
};

/**
 * @brief How far the value of @p fm carries, see `value_reach`.
 * @tparam node Tree node type.
 * @param fm A formula or a term.
 * @return The reach of the value of @p fm.
 */
template <NodeType node>
value_reach reach_of_value(tref fm);

/**
 * @brief Whether the value of @p fm depends on the step it is read at:
 * its reach is `value_reach::one_step`.
 *
 * A formula that does not, one that reads streams at fixed steps only
 * (`o1[0]`) or reads none, has the same value at every step of a path.
 * @tparam node Tree node type.
 * @param fm A formula or a term.
 * @return `true` if the value of @p fm holds at the current step only.
 */
template <NodeType node>
bool reads_current_step(tref fm);

/**
 * @brief Replace the keys of @p changes in @p fm by their values, where each
 * key has its value at the step @p fm is read at.
 *
 * A key is replaced as far as its value carries (`reach_of_value`):
 * - Outside every temporal operator of @p fm (any that
 *   `is_temporal_quantifier` names): every key.
 * - Below a temporal operator of one path (`G`, `F`, `U`, `R`, `W`, `S`,
 *   `T`): the keys that do not `reads_current_step`.
 * - Below a path quantifier (`A`, `E`): the keys that read no stream, since a
 *   variable and an uninterpreted constant have one value on every path.
 * - Below a semantic negation (`-`): no key.
 *
 * When @p fm holds none of these operators this is `rewriter::replace`.
 * @tparam node Tree node type.
 * @param fm The formula to rewrite.
 * @param changes Each key mapped to its value at the step of @p fm.
 * @return @p fm with the keys replaced.
 *
 * @par Example
 * Replacing `o1[t] = 0` by `T` leaves `o2[t] = 0 || F(o1[t] = 0)` as it is,
 * while replacing `o1[0] = 0` by `T` turns `o2[t] = 0 || F(o1[0] = 0)`
 * into `T` and leaves `o2[t] = 0 || A(o1[0] = 0)` and
 * `o2[t] = 0 || -(o1[0] != 0)` as they are.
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
