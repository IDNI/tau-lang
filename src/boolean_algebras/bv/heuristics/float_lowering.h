// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file float_lowering.h
 * @brief The operators of `float[e,p]` written over its bits.
 *
 * A value of `float[e,p]` is a pattern of n = e + p bits. The Boolean
 * operators and `=` are those of the bits and stay as they are. Of the rest,
 *
 * - `neg`, `abs` and `copysign` are Boolean operators with a constant;
 * - an order comparison, a comparison of C and a test of the class of a value
 *   are formulas of unsigned comparisons of the bits, each operand under a
 *   cast to `bv[n]`. The order is IEEE 754's total order: with m = 2^(n-1)
 *   and a, b the bits read as unsigned numbers, `x < y` is
 *   `b < m && (a >= m || a < b) || b >= m && b < a`;
 * - an operation that rounds, `min`, `max`, `rem`, `floor` and its like, and
 *   a conversion are calls: a node `bf_float_op` whose data say all the
 *   value depends on beside the operands (floating_point/float_calls.h), of the type
 *   `bv[w]` of its bits, under a cast to the type of the value.
 *
 * No engine reads a call: it stands under a cast, which every engine takes
 * as a term it cannot look into, and the bits and the solver get its circuit
 * (floating_point/float_core.h). Between `float[e,p]` and another type of the same
 * width a cast in a typed tree keeps the bits, as between `bv[n]` and
 * `int[n]`; the cast a program writes converts the number, and is lowered to
 * a conversion. Until then its node is marked (@ref cast_mark).
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__FLOAT_LOWERING_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__FLOAT_LOWERING_H__

#include "tau_tree.h"
#include "tau_diagnostics.h"
#include "floating_point/float_calls.h"

namespace idni::tau_lang {

/// Whether the term @p t (a `bf` node) is a call, `bf_float_op` with its
/// formats.
template <NodeType node>
bool is_float_call(tref t);

/// Whether the operator node @p o, the child of a `bf` or a `wff`, is over a
/// type `float[e,p]`, or a cast from or to one that is not lowered.
template <NodeType node>
bool reads_float(const tree<node>& o);

/**
 * @brief The `wff` for the comparison or the test @p o over operands of one
 * type `float[e,p]`, over their bits. It folds with the hooks on, and then the
 * variables of one that holds for every value or for none are gone.
 */
template <NodeType node>
tref lower_float_atom(const tree<node>& o);

/**
 * @brief The `bf` node @p symbol, an operator over operands of `float[e,p]`
 * or a marked cast, as it is held in a typed tree; @p symbol itself when it
 * is no such operator, or one a floating-point type does not have.
 */
template <NodeType node>
tref lower_float_symbol(tref symbol);

/// Whether the formula @p x is an order between the bits of a value of a type
/// `float[e,p]`, as lower_float_atom builds them for one comparison. The
/// equalities it builds beside them are atomic like the comparison itself.
template <NodeType node>
bool compares_float_bits(tref x);

/// The formula that the term @p t of a type `float[e,p]`, without its
/// fraction, is a number of the type @p target, `bv[w]` or `int[w]`; nullptr
/// for other types.
template <NodeType node>
tref float_cast_guard(tref t, size_t target);

/// The call @p symbol (is_float_call) with each operand of the type the
/// operation takes: an engine gives the bits of one as a term of `bv[n]`,
/// which are the same bits. @p symbol itself when they are so.
template <NodeType node>
tref float_call_operands(tref symbol);

/// The value of the call @p symbol (is_float_call) when all its operands are
/// constants; @p symbol itself otherwise.
template <NodeType node>
tref fold_float_call(tref symbol);

/**
 * @brief For printing, the inverse of the lowering at the node @p x, a `bf` or
 * a `wff`: the operator, call, cast or test it came from, over the operands as
 * they stand in @p x. nullptr when @p x is no shape of the lowering. A shape
 * is taken only when lowering what it is read as gives it again.
 */
template <NodeType node>
tref raise_float_reading(tref x);

/// Why the typed operator node @p o cannot stand: an operator a
/// floating-point type does not have, or operands of another kind; empty
/// when it can.
template <NodeType node>
std::string float_refusal(const tree<node>& o);

} // namespace idni::tau_lang

// The definitions, float_lowering.tmpl.h, use the builders of
// bv_lowering.tmpl.h, which includes them at its end.

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__FLOAT_LOWERING_H__
