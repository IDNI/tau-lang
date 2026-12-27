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
#include <array>
#include <functional>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "modular_word.h"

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
 * @param compound_size_max The size limit @p compound_neg applies, which a
 * result kept across calls is filed under (`path_sweep_options`).
 * @param backed_terms @p fm is in that spec's BDD-backed regime: a RANGE
 * reads an order atom's side as an equation there holds it (`range_source_of`).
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
	tref (*compound_neg)(tref) = nullptr, size_t compound_size_max = 0,
	bool backed_terms = false);

/**
 * @brief `syntactic_path_simplification` of the formula @p fm with the
 * conjuncts of @p context in force, as a conjunct is in force in its
 * siblings: @p fm under the assumption that @p context holds. A compound
 * conjunct is in force as itself only, so an identical subtree folds to T.
 *
 * Both are prepared as the plain entry prepares its input; when the sweep
 * changes nothing, @p fm itself is returned.
 *
 * @tparam node Tree node type.
 * @param context The formula whose conjuncts are assumed.
 * @param fm The formula to simplify.
 * @return @p fm simplified under @p context, or nullptr when the literal
 * conjuncts of @p context contradict.
 */
template <NodeType node>
tref syntactic_path_simplification_under(tref context, tref fm);

/// A literal's KEY: the atom it is filed under, and whether the literal is
/// that atom's complement.
struct canon_t {
	tref key;
	bool flipped;
	// A cache holding these as values must keep `key` alive: the garbage
	// collector looks only into values that name their nodes.
	void for_each_tref(auto&& f) const { if (key) f(key); }
};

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
 * complement of `l = r`. Where `order_is_total` fails (a lattice order),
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
 * belongs; the bound a key sets on its term (anti_prenex.md §1 RANGE) is
 * `range_source_of`'s.
 */
template <NodeType node, typename F>
bool for_each_derived_key(tref key, bool value, F&& f);

/**
 * @brief The HANDLE of the formula literal @p n (anti_prenex.md §1): the term
 * `t` when its KEY (`formula_literal_key`) is an order atom `t < k` or
 * `k < t` against a constant `k`, whatever the type, or a boundary equation
 * `t = 0` or `t = 2ⁿ − 1`, in either orientation, of an arithmetic type of
 * width n; the KEY itself otherwise.
 *
 * Purely syntactic: a term is a `bf` node and a key a `wff` node, so the two
 * kinds of handle never meet.
 */
template <NodeType node>
tref formula_literal_handle(tref n);

// ── RANGES (anti_prenex.md §1) ───────────────────────────────────────────────
//
// The pieces the path sweep and the ∨-join's ENV share. Each store keeps its
// own record per term and decides which of its sides are in force.

/// A bound's constant: a word on a type whose constants compare as words,
/// the constant node on any other (anti_prenex.md §10).
struct range_point { std::optional<modular_word> word; tref constant = nullptr; };

/// One side of a RANGE: its constant and STRICTNESS.
struct order_bound { range_point at; bool strict = false; };

/// The RANGE of a term of `type`, each side a `Side`; `words` says whether
/// its constants are words.
template <typename Side>
struct term_range { size_t type; bool words; Side upper, lower; };

/// The side of its term's RANGE a key sets.
struct range_source {
	tref term; size_t type; bool words; bool upper; order_bound bound;
};

/// What the KEY @p key holding @p value sets in its term's RANGE, by the
/// table of §1 RANGE; nullopt when it sets nothing or no @p value is given.
/// The RANGE is filed under the term as an equation holds it: in the
/// BDD-backed regime (@p backed_terms) an order atom's side is converted as
/// an equation's side is, as a key alone. @p handle, when given, receives the
/// HANDLE of @p key (§1), read off the same atom: that term of an order atom
/// against a constant or of a boundary equation, the key otherwise.
template <NodeType node>
std::optional<range_source> range_source_of(tref key,
	std::optional<bool> value, bool backed_terms, tref* handle = nullptr);

/// TIGHTER (§1 RANGE): whether @p a is strictly tighter than @p b as the
/// upper (@p upper) or the lower bound of a RANGE over @p type; false when
/// their constants do not compare.
template <NodeType node>
bool tighter(size_t type, bool upper, const order_bound& a,
	const order_bound& b);

/// CROSSES (§1 RANGE): no value of @p type lies within @p upper and @p lower.
template <NodeType node>
bool range_crosses(size_t type, const order_bound& upper,
	const order_bound& lower);

/**
 * @brief LOOKUP (§1 RANGE): the value the RANGE of its term gives @p key, a
 * boundary equation read as its order form (`t = 0` as `t < 1`,
 * `t = 2ⁿ − 1` as `¬(t < 2ⁿ − 1)`); nullopt when open.
 *
 * @p find maps a term, filed as `range_source_of` files it under
 * @p backed_terms, to its RANGE as a
 * `std::optional<term_range<const order_bound*>>`, a side in force or
 * nullptr. The key's constant is read only once its term has a side.
 */
template <NodeType node, typename F>
std::optional<bool> range_lookup(tref key, bool backed_terms, F&& find);

// ── FACT SETS (anti_prenex.md §10) ───────────────────────────────────────────
//
// A pass whose result depends on the facts in force remembers it under the
// node and the set of the facts that matter to it, named by one number.

/// A map keyed by a node, compared by content, and a number.
template <NodeType node, typename V>
using by_node = std::unordered_map<std::pair<tref, size_t>, V,
	subtree_pair_hash<node, size_t>, subtree_pair_equal<node, size_t>>;

/**
 * @brief FACT SETS interned by content into one number each. A set is the
 * set before it with one fact added, starting from the empty set, 0; added in
 * an order fixed by content, the same facts give the same number wherever
 * they are met.
 * @tparam Fact A fact, compared with `==`.
 * @tparam Hash Its hash.
 */
template <typename Fact, typename Hash>
class fact_sets {
public:
	/// The number of the set @p before with @p f added.
	size_t add(size_t before, const Fact& f) {
		return ids.try_emplace({ before, f }, ids.size() + 1).first->second;
	}
private:
	struct entry_hash {
		size_t operator()(const std::pair<size_t, Fact>& e) const {
			std::uint64_t seed = 0;
			hash_combine(seed, e.first, Hash{}(e.second));
			return static_cast<size_t>(seed);
		}
	};
	std::unordered_map<std::pair<size_t, Fact>, size_t, entry_hash> ids;
};

} // namespace idni::tau_lang

#include "syntactic_path_simplification.tmpl.h"

#endif // __IDNI__TAU__SYNTACTIC_PATH_SIMPLIFICATION_H__
