// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file subst.h
 * @brief Anti-prenexing foundations: the two substitutions of §3 — the
 * formula-level `φ[atm ↦ T/F]` with the occurrence guard of §10 and §1's
 * `atoms_memo` behind it, and the variable substitution `φ[x ← t]`, with its
 * term-keyed form `φ[g ← t]`.
 *
 * `φ[x ← t]` IS the library's `tree<node>::substitute` (tau_tree.h), wrapped
 * here with the re-simplifying hook §3 and invariant 6
 * ask for: every atom the rewrite changed goes through `SIMPLIFY_ATOM`, every
 * reference argument through `SIMPLIFY_TERM`, every functional-quantifier
 * chain through the term constructor. That hook is what makes the
 * library call the spec's primitive. `SIMPLIFY`'s propagation takes the
 * argument half from here and re-simplifies its atoms itself.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__SUBST_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__SUBST_H__

#include "fwd.h"
#include "dag.h"
#include "terms.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §3 `φ[atm ↦ T/F]`: erase every REACHABLE occurrence of the atom
 * `atm`, compared by content as it occurs in the formula — never re-spelled
 * — with units, references and temporal operators OPAQUE (§4): the
 * substitution reaches through ∧, ∨ and ¬ only.
 *
 * `value = true` puts `T`, `false` puts `F`; a negated occurrence `¬atm`
 * receives the complement, because the `¬` folds through the construction
 * hooks. For an equation of a single-atom type every spelling of its KEY
 * (§1, `literal_key`) in `φ`'s vocabulary is erased, each with the constant
 * its parity gives, so `atm` itself need not occur. `T`/`F` fold along a chain through the hooks too, so members only
 * VANISH: a canonical chain stays canonical, and any other input keeps its
 * nesting minus the erased occurrences. No hook exists for a binder, so
 * `∃x.T` stands until `fold_degenerate_binders` or the caller's `simplify`.
 * `φ` itself comes back when `atm` is not reachable in it.
 */
template <NodeType node>
tref subst_atom(tref phi, tref atm, bool value);

/**
 * @brief §1 `atoms_memo`: formula node → the atoms occurring in it, units
 * opaque (§4). Purely structural, and exactly `subst_atom`'s reach (∧, ∨, ¬).
 * The result is trimmed, deduplicated and sorted by `subtree_less<node>`,
 * hence binary-searchable like `get_free_vars`' result.
 *
 * The rows live in the UNCONDITIONAL structural table `atoms_memo` of ctx.h
 * (value type `tref_set`, fwd.h), so the returned reference is valid in every
 * build type; a GC sweep invalidates it.
 *
 * Lazy: the first query fills a row for every wrapper in the reach below `n`
 * in one post-order walk. The exception is the same-connective continuation
 * nodes of a chain — its "spine" — which get no row, the rule `get_free_vars`
 * follows as well: a chain of k members would otherwise store k sets of size
 * O(k). A spine node asked about directly is a root and does get its row.
 */
template <NodeType node>
const trefs& atoms(tref n);

/// `atm ∈ atoms(n)`, for an equation of a single-atom type some spelling of
/// its key (§1) — the occurrence guard of `subst_atom`.
template <NodeType node>
bool has_atom(tref n, tref atm);

/**
 * @brief §3 `φ[x ← t]`: the library's substitution with the argument hook of
 * invariant 6, which re-simplifies once every reference argument the rewrite
 * changed. Every atom the rewrite changed goes through `SIMPLIFY_ATOM` in the
 * regime @p rg once, in the same walk, and a constant that yields folds out
 * through the construction hooks. Every functional-quantifier chain it
 * changed goes through `SIMPLIFY_TERM` and then the constructor
 * (`build_functional_quantifiers`), which folds a piece the rewrite closed.
 *
 * @p x is the VARIABLE node; the key the library matches is its `bf` term,
 * the form every occurrence takes inside a term, and it is formed here so
 * that no caller spells it. An occurrence under a binder over @p x is bound,
 * not free, and the library leaves it where it is.
 *
 * @param phi a `wff` formula or a `bf` term
 */
template <NodeType node>
tref subst_var(tref phi, tref x, tref t, regime rg = regime::plain);

/**
 * @brief §3 `φ[g ← t]` for a TERM key @p that, matched by content, with the
 * hook above. A term key turns off the library's variable fast paths, so
 * @p descend, asked of every node before the walk enters it, is the
 * occurrence guard; an empty one enters everything.
 */
template <NodeType node>
tref subst_term(tref phi, tref that, tref with, regime rg = regime::plain,
	const typename tree<node>::descent_guard& descend = {});

/// `subst_term` for several TERM keys in one simultaneous rewrite; @p changes
/// maps each key to its term.
template <NodeType node>
tref subst_term(tref phi, const subtree_map<node, tref>& changes,
	regime rg = regime::plain,
	const typename tree<node>::descent_guard& descend = {});

/// §3 `φ[x ← t]` for several variables in one simultaneous rewrite, with the
/// hook above; @p by_var maps each VARIABLE node to its term.
template <NodeType node>
tref subst_var(tref phi, const subtree_map<node, tref>& by_var,
	regime rg = regime::plain);

} // namespace idni::tau_lang::anti_prenexing

#include "subst.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__SUBST_H__
