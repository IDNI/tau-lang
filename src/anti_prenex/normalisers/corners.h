// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file corners.h
 * @brief §3 `CALLS_AT_CORNERS`: a call over a quantified element, written over
 * the values of its function at 0 and 1.
 *
 * A function is a Boolean function of its arguments, so it is the table of its
 * values at the CORNERS, the tuples of 0 and 1:
 *
 *     g(t) = g(1) t | g(0) t'
 *
 * and over k arguments the join over the 2^k corners c of g(c) t^c. The values
 * may be any elements, one choice of them for each function. A term over its
 * arguments and these values, which hold no quantified element, is one BDD, and
 * two such terms are equal for every function exactly when their BDDs are.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_H__

#include "../foundations/fwd.h"

namespace idni::tau_lang::anti_prenexing {

/// The most arguments of one function read at their corners: a table of 2^6.
inline constexpr size_t max_corner_args = 6;

/// Has a function of type @p type a table over the corners at all: is @p type
/// owned by an algebra with a complement (no order)?
template <NodeType node>
bool has_corners(ba_type_id type);

/// Is every function of type @p type the one its table gives? Not over a type
/// with arithmetic: x + 1 is no Boolean function of x.
template <NodeType node>
bool is_read_at_corners(ba_type_id type);

/**
 * @brief The Boolean function of the terms @p args with the table @p value_at:
 * at the corner c the argument j is 1 where bit j of c is set.
 * @param value_at from a corner, a `size_t`, to a `bf`; asked once for each
 */
template <NodeType node, typename F>
tref over_corners(const trefs& args, F&& value_at);

/**
 * @brief §3 `CALLS_AT_CORNERS(φ)`: @p phi with no quantified element in an
 * argument of a call of a function that is read at its corners.
 *
 * A call is a `ref`, whose definition nobody gave, or the application of a
 * free variable (second_order/so_link.h). Where one call of a function has a
 * variable of a quantifier, of a formula or of a term, in an argument, that
 * argument is read at 0 and 1 in every call of the function: `g(b | c)` and
 * `g(1) b | g(c) b'` are the same only when g(c) is read too. The other
 * arguments stay as they are.
 *
 * The rewrite is local, so no variable is captured and the ids stay canonical.
 * A predicate is not given by its values at the corners and keeps its
 * arguments, and so do a function with more than `max_corner_args` arguments
 * to read and a call with a `fallback`. With nothing to read @p phi comes back
 * as the same node.
 *
 * @pre no definition applies in @p phi any more: a definition may apply an
 * operator to its argument, and then it is no Boolean function.
 * @param phi a `wff` or a `bf`
 */
template <NodeType node>
tref calls_at_corners(tref phi);

} // namespace idni::tau_lang::anti_prenexing

#include "corners.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__CORNERS_H__
