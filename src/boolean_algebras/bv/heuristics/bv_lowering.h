// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file bv_lowering.h
 * @brief The operators of `int[n]` written with those of `bv[n]`.
 *
 * `int[n]` has the values of `bv[n]`, n bits, read in two's complement. The
 * Boolean operators, `=`, `+`, `-`, `*` and `<<` give the same bits under
 * both readings and stay as they are. The meaning of the others depends on
 * the reading: the order comparisons, `min`, `max`, `/`, `%`, `>>` and a cast
 * to a wider type. What such a node means is told by the types of its
 * operands alone, so a tree says the same wherever it is used.
 *
 * No engine reads the signed operators: a node of theirs is built over
 * operands of type `bv[n]`, each reached by a cast to the same width, which
 * keeps the bits. With @f$ m = 2^{n-1} @f$ and every sum modulo @f$ 2^n @f$,
 *
 * - `a < b` is `(bv[n]) a + m < (bv[n]) b + m`, and so for each comparison:
 *   the signed value of a is the unsigned value of a + m, less m;
 * - `min(a, b)` is `min(a + m, b + m) + m`;
 * - a cast to a width w > n is `(bv[w]) (a + m) - m`;
 * - `a >> k` is `((a + m) >> k) - (m >> k)`, k at most n - 1;
 * - `a / b` and `a % b` are the unsigned ones of the magnitudes with the sign
 *   put back, which is SMT-LIB's definition of bvsdiv and bvsrem, a zero
 *   divisor included.
 *
 * The construction hooks build them so (@ref simplify_bv_symbol, the
 * comparison folds and @ref term_cast), whoever builds the node: a
 * comparison an engine makes is signed as one the user wrote. A tree typed
 * while the hooks are off is lowered by @ref lower_bv_readings at the end of
 * its typing. Lowered nodes have no operand of type `int[n]` left whose
 * reading matters, so lowering them again changes nothing. The operators
 * added carry the exact mark (`ext`), as those of `overflow off`: they are
 * computed at their own width, whatever mode the tree is used in.
 *
 * Why the types and modes of numbers are as they are: docs/design/numbers.md.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_H__

#include "tau_tree.h"
#include "tau_diagnostics.h"
#include "boolean_algebras/bv/heuristics/float_lowering.h"

namespace idni::tau_lang {

/// Widths in the bitvector family have a 16-bit type parameter.
inline constexpr size_t bv_type_max_width = 0xffff;

/// A term or operator built without its type inherits the first child's.
template <NodeType node>
size_t bv_operator_type(const tree<node>& op) {
	const size_t type = op.get_ba_type();
	return type || !op.has_child() ? type : op.first_tree().get_ba_type();
}

namespace bv_lowering_detail {
template <NodeType node> struct terms;
template <NodeType node> bool is_read_apart(size_t type);

/// Whether the operator node @p o has `int[n]` operands and a meaning that
/// depends on the sign. Declared here for the hooks, which are defined before
/// it when this header is the first one included.
template <NodeType node>
bool reads_sign(const tree<node>& o);
}

/**
 * @brief The bits of the term @p t (a `bf` node) as a term of `bv[n]`, n its
 * width: a cast to the same width, left out where @p t is itself a cast of a
 * term that gives those bits. @p t itself when it is not of type `int[n]`.
 */
template <NodeType node>
tref bv_carrier_term(tref t);

/**
 * @brief The order comparison @p nt (`bf_lt`, `bf_nlteq`, ...) of the terms
 * @p l and @p r of one type `int[n]`, over unsigned operands: a `wff`.
 */
template <NodeType node>
tref lower_int_comparison(size_t nt, tref l, tref r);

/**
 * @brief The `bf` node @p symbol, an operator over `int[n]` operands, over
 * unsigned operands; @p symbol itself when its meaning does not depend on
 * the reading.
 */
template <NodeType node>
tref lower_int_symbol(tref symbol);

/**
 * @brief The cast of the term @p t, of type `int[n]`, to the wider type
 * @p target (`bv[w]` or `int[w]`): the top bit copied into the new ones.
 * @p exact when the width rule of `overflow off` inserted the cast.
 */
template <NodeType node>
tref lower_int_extension(tref t, size_t target, bool exact = false);

/**
 * @brief The typed tree @p fm with every operator over `int[n]` operands
 * whose meaning depends on the reading written over `bv[n]` operands. The
 * result says the same, and is a fixed point. Without @p all the orders and
 * tests stay as they are, and so do the operators over `int[n]`: `min(x, y)`
 * with the least value for y folds to it, and no longer says that it reads x.
 * An operator over `float[e,p]` takes the rounding mode in force now.
 * @return @p fm itself when it has no such operator; a type_error for `abs`
 * of an unsigned value.
 */
template <NodeType node>
result<tref> lower_bv_readings(tref fm, bool all = true);

/// Whether lower_bv_readings rewrites the operator, order or test @p x.
template <NodeType node>
bool lowers_bv_reading(tref x);

/**
 * @brief @p fm, lowered, with every variable and constant of a type `int[n]`
 * as one of `bv[n]`, for an engine: the same bits, so the same truth.
 *
 * In a lowered tree a variable of `int[n]` under an order is reached through
 * a cast to `bv[n]`, which an engine that reads linear arithmetic cannot look
 * through. In the view the cast is gone. A variable stays as it is where
 * @p fm has another one of its name that is a `bv[n]`.
 * @param written Receives, for each variable made, the one it stands for.
 * @return The view; @p fm itself, and nothing in @p written, when it has no
 * type `int[n]`, and when it has a call that is not expanded, whose arguments
 * and type are those of the definition that may still come.
 */
template <NodeType node>
tref bv_carrier_view(tref fm, subtree_map<node, tref>& written);

/**
 * @brief The inverse of bv_carrier_view on a result @p fm of the engine: the
 * variables of @p written as they were, each under a cast to `bv[n]`, and an
 * equation between terms of theirs as an equation in `int[n]`.
 */
template <NodeType node>
tref bv_written_view(tref fm, const subtree_map<node, tref>& written);

/**
 * @brief The inverse of the lowering, for printing: @p fm with the shapes
 * the lowering builds written as the operators over `int[n]` they came
 * from. A shape it does not know stays as it is, under its casts, and reads
 * back to the same formula either way. Its result is to be printed, not
 * given to an engine.
 */
template <NodeType node>
tref raise_bv_readings(tref fm);

} // namespace idni::tau_lang

#include "boolean_algebras/bv/heuristics/bv_lowering.tmpl.h"

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__BV__HEURISTICS__BV_LOWERING_H__
