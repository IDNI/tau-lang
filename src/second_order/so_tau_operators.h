// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_tau_operators.h
 * @brief Elimination of the quantifiers over operators of a Tau formula: the
 * translation between Tau trees and the representation of so_ir.h for formulas
 * over several algebras, and the pass that anti-prenexing runs first.
 *
 * eliminate_operators takes every outermost quantifier that has an operator in
 * its scope and no temporal operator, translates it, eliminates its operators
 * (so_operators.h) and translates the result back, which is a formula without
 * operators. It runs before the quantifiers over functions are eliminated: an
 * application of a function is a term that is not read here, its function a
 * variable like any other, so h(f(x)) needs nothing of its own.
 *
 * The algebras of the formula are numbered, and each constant but 0 and 1
 * belongs to one of them. An atom that is not read (a comparison of numbers, a
 * predicate) keeps its place, and a value h(t) in it its name.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_H__
#define __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_H__

#include "so_link_operators.h"
#include "so_operators.h"
#include "so_tau.h"

namespace idni::tau_lang::second_order {

/// @p phi without its quantifiers over operators; @p phi itself when it has
/// none. An error when an operator is between types that are no Boolean
/// algebras, or cannot be eliminated (docs/design/operators.md).
template <NodeType node>
result<tref> eliminate_operators(tref phi);

} // namespace idni::tau_lang::second_order

#include "so_tau_operators.tmpl.h"

#endif // __IDNI__TAU__SECOND_ORDER__SO_TAU_OPERATORS_H__
