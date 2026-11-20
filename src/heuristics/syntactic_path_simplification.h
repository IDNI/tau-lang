// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file syntactic_path_simplification.h
 * @brief Path-based syntactic simplification heuristic.
 *
 * Detects syntactically contradictory or tautological sub-formulas along every
 * conjunction path and replaces them by `F`/`T` (or `0`/`1` for bf). Works
 * syntactically (no semantic normalization), asking a type only how it orders
 * its constants, and runs in near-linear time in the formula size and the
 * number of paths.
 */

#ifndef __IDNI__TAU__SYNTACTIC_PATH_SIMPLIFICATION_H__
#define __IDNI__TAU__SYNTACTIC_PATH_SIMPLIFICATION_H__

#include <algorithm>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace idni::tau_lang {

/**
 * @brief Simplify contradictions and tautologies along every path.
 *
 * Converts @p fm to NNF, normalises the ordering atoms, then sweeps it once
 * with both kinds of assumption in force along every path: a conjunct is
 * true in its siblings, a disjunct false in its siblings. A syntactically
 * contradictory conjunction collapses to `F`/`0`, a tautological disjunction
 * to `T`/`1`. Every spelling of a literal is filed under its atom's key with
 * the right polarity, so `l != r` is read as the complement of `l = r`
 * without being rewritten, and the NNF spelling `l != r` is what the output
 * carries. Handles both wff (formulas) and bf (boolean terms).
 *
 * @param fm Formula or boolean term to simplify; bound variables renamed
 * apart from free ones.
 * @return Simplified formula/term, equivalent to @p fm.
 *
 * @par Example
 * @code{.cpp}
 * // "x = 0 && !(x = 0 || y = 0)": NNF-normalizing first exposes the
 * // contradiction between "x = 0" and "x != 0", collapsing to F (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp:209-214).
 * tref fm = get_nso_rr("x = 0 && !(x = 0 || y = 0).").value().main->get();
 * tref res = syntactic_path_simplification<node_t>(fm);
 * CHECK( tau::get(res).equals_F() );
 * @endcode
 */
template <NodeType node>
tref syntactic_path_simplification(tref fm);

/**
 * @brief Simplify contradictions along paths without manipulating existing negations.
 *
 * Like `syntactic_path_simplification` but with conjunction assumptions only
 * (no tautology folding), no NNF conversion and no atom normalisation: the
 * input's negations are left exactly where they are. A literal is still
 * recognised as the complement of its atom in every spelling (`!(x = 0)`,
 * `x != 0`, `a <= b` against `b < a`), so a contradiction between them is
 * found without rewriting either.
 *
 * @param fm Formula or boolean term to simplify; bound variables renamed
 * apart from free ones.
 * @return Simplified formula/term with only contradictions removed.
 *
 * @par Example
 * @code{.cpp}
 * // Both spellings of the contradiction collapse, and neither is rewritten
 * // on the way (see
 * // tests/integration/test_integration-heuristics-syntactic_path_simplification.cpp).
 * tref fm1 = get_nso_rr("x = 0 && !(x = 0).").value().main->get();
 * CHECK( tau::get(syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm1)).equals_F() );
 *
 * tref fm2 = get_nso_rr("x = 0 && x != 0.").value().main->get();
 * CHECK( tau::get(syntactic_path_simplification_unsat_on_unchanged_negations<node_t>(fm2)).equals_F() );
 * @endcode
 */
template <NodeType node>
tref syntactic_path_simplification_unsat_on_unchanged_negations(tref fm);

/**
 * @brief Simplify contradictions AND tautologies along every path without
 * manipulating existing negations.
 *
 * `syntactic_path_simplification`'s sweep — a conjunct assumed true in its
 * siblings, a disjunct assumed false in its siblings — on the formula AS
 * WRITTEN: no NNF conversion and no atom normalisation, so a `!(x = 0)` stays
 * spelled that way and no `!=` or negated ordering operator is introduced. A
 * literal is still recognised as the complement of its atom in every
 * spelling, so the folds fire as they do for the other entries.
 *
 * It is the second pass of the anti-prenexing module's `SIMPLIFY`
 * (anti_prenex.md §3), whose invariant 4 forbids the rewrites the plain entry
 * does on the way in; binder bodies are entered under the keys in force,
 * which is that spec's §4 rule for `SIMPLIFY`. `compound_neg`, when given,
 * makes a compound member a key as well (`path_sweep_options`). A term input
 * takes the same route as in `syntactic_path_simplification`, having no
 * negated atoms to preserve.
 *
 * @tparam node Tree node type.
 * @param fm Formula or boolean term to simplify.
 * @return Simplified formula/term, with every negation where it was.
 *
 * @par Example
 * @code{.cpp}
 * // The contradiction folds, and `!(x = 0)` is not rewritten into `x != 0`.
 * tref fm = get_nso_rr("x = 0 && !(x = 0).").value().main->get();
 * CHECK( tau::get(syntactic_path_simplification_unchanged_negations<node_t>(fm)).equals_F() );
 * @endcode
 */
template <NodeType node>
tref syntactic_path_simplification_unchanged_negations(tref fm,
	tref (*compound_neg)(tref) = nullptr);

/// A literal's KEY: the atom it is filed under, and whether the literal is
/// that atom's complement.
struct canon_t { tref key; bool flipped; };

/**
 * @brief The type of the equation @p a when that type has a single atom —
 * its owner declares modular width 1, so every term ranges over {0, 1} —
 * and 0 for anything else.
 */
template <NodeType node>
size_t single_atom_equation_type(tref a);

/**
 * @brief The COMPLEMENT LITERAL of an equation `l = r` of a single-atom
 * type: the equation with its constant side complemented when it has one,
 * otherwise with `r` complemented, or nullptr for any other formula.
 *
 * A BDD-backed side is complemented by its BDD's complement edge, any other
 * side through the construction hooks, which fold `0'`, `1'`, a constant's
 * complement and `t''`; so the complement literal of the result is the
 * input again.
 */
template <NodeType node>
tref single_atom_complement(tref a);

/**
 * @brief The KEY of the literal @p n: the atom it is filed under and whether
 * @p n is that atom's complement.
 *
 * `!(l)` toggles. An equation of a single-atom type is filed with the
 * complement stripped from both sides and the parity of the stripped
 * complements as the flip, so `l = r` and `l' = r'` share one key with
 * `l = r'` and `l' = r`, the last two flipped. A side reads as complemented
 * when it is `1`, the complemented `0`; when it is BDD-backed with the
 * complement edge; when it is a plain `t'`; and, a BA constant, when its
 * complement comes first in content order. Anything else is its own key.
 */
template <NodeType node>
canon_t literal_key(tref n);

/**
 * @brief The KEY of the formula literal @p n, the one lookup the path sweep
 * and the ∨-join's shrink share: `literal_key`'s, with every ordering
 * spelling a `<` atom or its complement by the total-order identities
 * (`a <= b` is `!(b < a)`, `a > b` is `b < a`, ...) and `l != r` the
 * complement of `l = r`. Where `order_is_total` fails (a set constant),
 * `<=` is no negated `<`: `<=`, `>=` and their negations take a `<=` key.
 */
template <NodeType node>
canon_t formula_literal_key(tref n);

/**
 * @brief Calls @p f(k, v) for each key `k` with value `v` that the key
 * @p key holding @p value entails by the laws of every strict order, in a
 * fixed order; stops and returns `true` as soon as @p f returns `true`.
 *
 * A strict `a < b` holding true makes `b < a` false (asymmetry) and `a = b`,
 * `b = a` false (irreflexivity); a derived key the hooks fold to a constant
 * is skipped. Each derived key is filed by `formula_literal_key`, with the
 * value adjusted by its flip. This is the one place a further derived key
 * belongs; the bounds a key sets on its term (anti_prenex.md §1 RANGE) are
 * the path sweep's.
 */
template <NodeType node, typename F>
bool for_each_derived_key(tref key, bool value, F&& f);

/**
 * @brief The HANDLE of the formula literal @p n (anti_prenex.md §1): the term
 * `t` when its KEY (`formula_literal_key`) is an order atom `t < k` or
 * `k < t` against a constant `k`, whatever the type, or a boundary equation
 * `t = 0` or `t = 2ⁿ − 1`, in either orientation, of an arithmetic type of
 * width n with `t` not BDD-backed; the KEY itself otherwise.
 *
 * Purely syntactic: a term is a `bf` node and a key a `wff` node, so the two
 * kinds of handle never meet.
 */
template <NodeType node>
tref formula_literal_handle(tref n);

} // namespace idni::tau_lang

#include "syntactic_path_simplification.tmpl.h"

#endif // __IDNI__TAU__SYNTACTIC_PATH_SIMPLIFICATION_H__
