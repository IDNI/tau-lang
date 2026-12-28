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

/// Has a function of type @p type a table over the corners at all: is @p type
/// owned by an algebra with a complement (no order)?
template <NodeType node>
bool has_corners(ba_type_id type);

namespace corners_detail {

/// Each argument reads a bit of the smaller table, possibly inverted.
/// A constant reads no bit.
template <NodeType node>
struct choices {
	trefs terms;
	std::vector<std::pair<size_t, bool>> places;

	explicit choices(const trefs& args);
};

} // namespace corners_detail

/**
 * @brief The Boolean function of the arguments in @p table with values @p value_at.
 * @param value_at from a corner, a `std::vector<bool>` with the value of each
 * argument there, to a `bf`. Equal or complementary terms share a choice.
 */
template <NodeType node, typename F>
tref over_corners(const corners_detail::choices<node>& table, F&& value_at);

/**
 * @brief §3 `CALLS_AT_CORNERS(φ)`: @p phi with no quantified element in an
 * argument of a call of a function that is read at its corners.
 *
 * A call is here the application of a free variable (second_order/so_link.h),
 * whose type says that it is a Boolean function. A name with neither a
 * definition nor a type may come to stand for x + 1 or an operator, so its
 * call is one letter here (with_types_from_calls gives it a type where a
 * quantifier would stay). Read the positions reached by a quantified element
 * together. When fewer elements than terms determine the tuple, read their
 * cofactors instead. Free parts of these tuples stay in the arguments.
 *
 * The rewrite is local, so no variable is captured and the ids stay canonical.
 * With nothing to read @p phi comes back as the same node.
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
