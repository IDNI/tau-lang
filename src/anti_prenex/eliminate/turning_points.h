// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file turning_points.h
 * @brief The witnesses of a finite arithmetic quantifier in a final answer.
 *
 * In NNF, if the least witness is not the least value, at least one
 * literal became true on the step to it. On a circle the true values of
 * u < t, u >= t, t < u, t >= u, u = t and u != t begin respectively at
 * 0, t, t+1, 0, t and t+1 (possibly empty or full). A translation rotates
 * these points. The same argument from the greatest value gives a second
 * sufficient list. Only one list is needed, even for nested conjunctions
 * and disjunctions. The order here is the carrier's, after the algebra's
 * translation of signed comparisons.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_H__

#include "../foundations/subst.h"
#include "../normalisers/nnf.h"
#include "../normalisers/simplify.h"

namespace idni::tau_lang::anti_prenexing {

/// Eliminate one numeric binder in plain terms at the widths of its atoms.
/// When a literal has no known list of starts, try the count of competing
/// inequations, the bit projection and the image of one comparison. Then
/// intersect the starts with fixed bits or one period before taking every
/// value, which only a limit of the user ends.
template <NodeType node, typename Count>
tref turning_points(tref q, Count count);

} // namespace idni::tau_lang::anti_prenexing

#include "turning_points.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TURNING_POINTS_H__
