// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file two_literals.h
 * @brief Two-literal systems over elements of any Boolean algebra.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TWO_LITERALS_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TWO_LITERALS_H__

#include "horn.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief Solve equations whose failure terms are joins of parts involving
 * at most two of X each, with arbitrary coefficients independent of X.
 * The input and result conventions, including inequations, are solve_horn's.
 * For equations alone the witness prefers 0 at each point, in X order.
 */
template <NodeType node>
std::optional<element_solution> solve_two_literals(const trefs& clause, const block& X);

} // namespace idni::tau_lang::anti_prenexing

#include "two_literals.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__TWO_LITERALS_H__
