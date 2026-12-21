// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file splitter.h
 * @brief Splitter functions for Tau satisfiability solving.
 *
 * Provides `tau_splitter` and `tau_bad_splitter`, which compute a splitter of
 * a normalized Tau formula: a satisfiable formula strictly implying it and
 * not equivalent to it. Internal helpers reside in `splitter.tmpl.h`.
 *
 * These split the traces of a formula, which is not the splitter of the tau
 * algebra: a value `{ S }:tau` is the set of programs that realize S, and a
 * formula strictly below S can have the same programs or none. A value of
 * type tau is split by `splitter()` of tau_ba.tmpl.h: the value intersected
 * with a test of an output stream it already reads when one gives a proper
 * part, and otherwise with `{ always o__split<n>[t]:tau = 0 }:tau`
 * (`temporal_split_guard_avoiding`), n fresh for every literal of the value.
 */

#ifndef __IDNI__TAU__SPLITTER_H__
#define __IDNI__TAU__SPLITTER_H__

#include "splitter_types.h"
#include "satisfiability.h"

namespace idni::tau_lang {

/**
 * @brief Return a "bad" splitter for @p fm.
 *
 * Conjoins `o__split<n>[t]:tau = 0` to @p fm, for the least n such that @p fm
 * does not read `o__split<n>` (a function of @p fm alone). The result implies
 * @p fm but is only trivially smaller. Assumes @p fm is fully normalized by the
 * normalizer.
 * @tparam BAs Boolean-algebra type pack.
 * @param fm Formula to produce a bad splitter for (defaults to `T`).
 * @return The bad splitter; never `nullptr`.
 */
template <typename... BAs>
requires BAsPack<BAs...>
tref tau_bad_splitter(tref fm = tree<node<BAs...>>::_T());

/**
 * @brief Compute a splitter for a normalized DNF Tau formula.
 *
 * Assumes @p fm is normalized in DNF. A non-temporal @p fm is split by its
 * equalities, inequalities, coefficients or disjuncts; a temporal one clause
 * by clause through its `always`/`sometimes` parts, then by dropping a clause
 * the others do not imply. Every candidate is checked with the satisfiability
 * and equivalence procedures, so the cost is that of several solver calls.
 * @tparam BAs Boolean-algebra type pack.
 * @param fm Formula normalized in DNF.
 * @param st Splitter type selector; `splitter_type::bad` asks directly for
 *        a bad splitter of a non-temporal @p fm.
 * @return Result holding the splitter formula; a value is never `nullptr`.
 *         Falls back to a bad splitter (tau_bad_splitter) when no real
 *         splitter is found. A failed child report travels in the returned
 *         result.
 */
template <typename... BAs>
requires BAsPack<BAs...>
result<tref> tau_splitter(tref fm, splitter_type st);

} // namespace idni::tau_lang

#include "splitter.tmpl.h"

#endif //__IDNI__TAU__SPLITTER_H__
