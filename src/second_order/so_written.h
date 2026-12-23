// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file so_written.h
 * @brief Operators written by their values on blocks, inside the terms that a
 * definition brings into a formula.
 *
 * The linker (so_link_operators.h) writes `hemi(p -> a, q -> b)(t)` out where it
 * stands in a formula. The body of a definition such as
 *
 *   J(x) := hemi(p -> p, p' -> p')(x)
 *
 * is a term, with no place for a quantifier: there it stays the call
 * `@step(p, a, q, b, t)`, of the one type that a definition has, until the
 * definition is applied. define_steps then writes it out in every atom.
 */

#ifndef __IDNI__TAU__SECOND_ORDER__SO_WRITTEN_H__
#define __IDNI__TAU__SECOND_ORDER__SO_WRITTEN_H__

#include "../tau_diagnostics.h"
#include "so_link_operators.h"

namespace idni::tau_lang::second_order {

/// The formula @p fm with every `@step(..)` in it defined around its atom; an
/// error when one stands in a term outside all formulas.
template <NodeType node>
result<tref> define_steps(tref fm);

/// An error when a constant is an operator in the formula @p fm, which holds a
/// value `<:r(t)>` of it, and an element in a definition that @p fm called.
template <NodeType node>
result<void> operators_apart(tref fm);

/// so_tau_operators.h; declared here for the application of definitions, after
/// which both run.
template <NodeType node>
result<tref> eliminate_operators(tref phi);

} // namespace idni::tau_lang::second_order

#include "so_written.tmpl.h"

#endif // __IDNI__TAU__SECOND_ORDER__SO_WRITTEN_H__
