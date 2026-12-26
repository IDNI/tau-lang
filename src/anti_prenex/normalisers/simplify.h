// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file simplify.h
 * @brief §3 `SIMPLIFY` — equality propagation, then the path sweep — and the
 * pin match and the width guard it shares with the other pin sites.
 *
 * EQUALITY PROPAGATION then the PATH SWEEP on an NNF formula (§3). A
 * structural fold can expose new conjuncts, so both passes see them too.
 * Neither re-spells an atom (invariant 4), and neither
 * re-assembles a chain: absorption and canonical assembly belong to the
 * result joins at the construction sites, so a conjunction keeps its nesting
 * with its members rewritten in place (§10).
 *
 * WHAT PROPAGATION IS FOR: a conjunct pinning a FREE variable licenses
 * substituting the pin's witness for that variable in its sibling conjuncts.
 * It is the only step that carries an assumption from one conjunct into
 * another's TERMS, and it is what lets the syntactic tests fire on shapes
 * like `f = xy ∪ x′a`, where `f₀ = a` and `f₁ = y` compare unequal until
 * `y := a` turns `f` into `a`. A heuristic, not a monotone gain, hence the
 * cap (`propagate_growth`, options.h).
 *
 * WHAT IT MAY TOUCH (§4): the substitution descends through a sibling's whole
 * ∧/∨ structure and INTO a binder unit's body, with a pin SUSPENDED under a
 * binder over its variable or over a variable of its witness. Temporal
 * operators are opaque to both passes. A reference never matches; a pin's
 * substitution reaches its arguments like any other occurrence and
 * re-simplifies the argument it changed through `SIMPLIFY_TERM` (invariant
 * 6); under `ref_args` every argument goes through `SIMPLIFY_TERM`, changed
 * or not. The pinning conjunct STAYS, rewritten by every pin but its OWN: it
 * still constrains its variable, while its own pin would fold it to `T`.
 *
 * ONLY A STRICT PIN PROPAGATES, where §3 admits weak ones too: a weak pin's
 * witness can rewrite a sibling that pins the same variable strictly into an
 * atom that pins nothing, and the fold the strict pin brings is lost. A
 * caller that admits weak pins (`pin_admission`) takes, for an atom without
 * a strict pin, its weak pin with the smallest witness.
 *
 * TWO CONSTANTS FOR ONE TERM ARE COMPARED (§3) by `SIMPLIFY_ATOM(k = k′)`,
 * a value holding in its conjunction and below it: `F` decides the
 * conjunction of the later equation, `T` replaces the other constant there by
 * `0` or `1` when one of them is, else by the content-first, and an atom left
 * standing changes nothing.
 *
 * ARITHMETIC PINS ARE WIDTH-GUARDED (§3), per atom, and no rewrite at all
 * when an entry whose variable the atom mentions is not affine: a refused
 * atom stays as it stands, a refused candidate pins nothing, and a pin that
 * may not rewrite the range of a pin whose variable occurs in its
 * conjunction is not admitted.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__SIMPLIFY_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__SIMPLIFY_H__

#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/dag.h"
#include "../foundations/ctx.h"
#include "../foundations/terms.h"
#include "../foundations/subst.h"
#include "../foundations/options.h"
#include "../shared/cofactors.h"
#include "nnf.h"

namespace idni::tau_lang::anti_prenexing {

/// Which pins equality propagation substitutes: strict ones only, or also a
/// weak one for an atom that has no strict pin.
enum class pin_admission { strict_only, weak_too };

/**
 * @brief §3 `TRY_WITNESS`'s match: the variable an equation pins, the
 * witness to substitute for it, and whether the pin is STRICT.
 *
 * `var` is a free variable of the equation's term, `witness` is `f₁′` — the
 * lower end of the interval the one-point rule leaves — and `strict` says
 * that the residual `p = f₀f₁` folds to `0`, i.e. that the pin is the spelled
 * shape `y + t = 0`. A WEAK pin keeps its residual in the pinning conjunct.
 */
template <NodeType node>
struct pin {
	tref var = nullptr;
	tref witness = nullptr;
	bool strict = false;
};

/// §3 THE WIDTH GUARD's rule for an affine pin: the rewrite of an atom of
/// width @p a into one of width @p rewritten is ADMITTED iff
/// `rewritten ≤ max(a, pin_width_max)`.
inline bool width_admitted(size_t a, size_t rewritten);

/**
 * @brief §3 THE WIDTH GUARD on the pin `x ← t`.
 *
 * The pin is ARITHMETIC when `t` holds an arithmetic operator or a cast
 * (`is_non_boolean_term`), inside a leaf included. It is AFFINE when `t` is
 * ground or built from variables, constants, `+`, `−`, `′`, the bitwise
 * `&`, `|`, `^` and their negations, and products with a ground factor
 * alone. A non-affine arithmetic pin admits no rewrite. An affine one
 * rewrites an atom `a` into one of width `|(FV(a) ∖ {x}) ∪ FV(t)|` at most,
 * read off the cached free-variable sets before anything is built, and
 * `width_admitted` decides. A pin that is not arithmetic admits every
 * rewrite. Widths count free and bound variables alike: they are taken on
 * the atom, where every variable is free.
 */
template <NodeType node>
struct width_guard {
	width_guard(tref x, tref t);
	/// Is the rewrite of every atom of @p atoms that mentions `x` admitted,
	/// the pinning atom @p own aside?
	bool admits(const trefs& atoms, tref own = nullptr) const;
	tref x = nullptr;
	tref t = nullptr;
	bool arithmetic = false;
	bool affine = true;
};

/// §3 the width guard's scope at a bound-variable pin site: the atoms of
/// @p phi that mention @p x, units' bodies included, each once. The pin
/// substitutes every occurrence, so each of them is a rewrite to admit.
template <NodeType node>
trefs atoms_mentioning(tref phi, tref x);

/**
 * @brief §3 THE STEP GUARD's scope: does @p phi hold @p x where its value can be
 * read at another step than the one of the formula @p phi stands in — below a
 * temporal operator, or in the arguments of a predicate call, whose definition
 * may put them below one? A pin may rewrite no such occurrence unless its
 * witness has one value at every step (`depends_on_step`).
 */
template <NodeType node>
bool held_at_other_steps(tref phi, tref x);

/// Does the value of the witness @p t, plain or BDD-backed, depend on the step?
template <NodeType node>
bool witness_depends_on_step(tref t);

/**
 * @brief §3 `TRY_WITNESS`'s PIN TEST in the PLAIN regime, over a pair of
 * cofactors: what `f₀` and `f₁` say about the variable `y` they were taken
 * on, recorded in a `cof_entry` (fwd.h).
 *
 * `usable` holds iff `y ∉ FV(f₀) ∪ FV(f₁)`; where it does not, `y` still
 * hides inside a subterm no cofactor reached (§1, the LEAF HAZARD) and the
 * record must not be used. `pin` holds iff `usable` and
 * `SIMPLIFY_TERM(f₀ ∪ f₁) = 1`, the test that collapses Boole's interval
 * `f₀ ≤ y ≤ f₁′` to a point. A pin carries the residual
 * `p = SIMPLIFY_TERM(f₀·f₁)`, the witness `SIMPLIFY_TERM(f₁′)` and the
 * STRICT flag, `p` folding to `0`; a record that is no pin has none of them.
 *
 * The plain half of the one pin match: `find_strict_pin` / `find_pin_for`
 * take the cofactors by SUBSTITUTION outside arithmetic and casts in the
 * plain regime and hand them here,
 * the record memoised in `plain_cof_memo` (§1); on backed terms the match is
 * `COF`'s recipe (cofactors.h), memoised in `cof_memo`.
 */
template <NodeType node>
cof_entry pin_from_cofactors(tref f0, tref f1, tref y);

/**
 * @brief §3 equality propagation's pin match on an `X`-free atom: the STRICT
 * pin of `atom`, or `nullopt`.
 *
 * `atom` must be a POSITIVE equation — an equation under `¬` pins nothing —
 * and must be free of every variable of `X`: pushing a block variable into a
 * leaf would break the child-is-cofactor identity, so an `X`-free conjunct is
 * the guard. On
 * `f = TERM_OF(atom)` a free `y` is pinned iff `usable ∧ f₀ ∪ f₁ = 1` on the
 * cofactors `f₀ = f[y←0]` and `f₁ = f[y←1]`, where `usable` is
 * `y ∉ FV(f₀) ∪ FV(f₁)`. A WEAK pin counts as none (the file header says
 * why); among several strict pins the first free variable scanned wins. Where
 * all reads stand at fixed steps the outputs are scanned before the inputs, so
 * that of two reads set equal the input stays.
 *
 * @p rg is the regime (fwd.h). In the plain one (phases 1 to 3) nothing
 * is BDD-backed, the `X` guard is vacuous, the OBVIOUS pin — `y` or `y′`
 * alone an operand of the ring sum `f`, `y` free in no other — is taken
 * before any cofactor is formed, and the cofactors are substitutions; in
 * the backed one (phases 4 and 5) the record is `COF`'s, taken by
 * restricts.
 */
template <NodeType node>
std::optional<pin<node>> find_strict_pin(tref atom, const block& X,
	regime rg = regime::plain);

/**
 * @brief The WEAK pin of an `X`-free atom with the smallest witness (`‖·‖`,
 * the first in the order of `find_strict_pin` on a tie), or `nullopt`: the
 * match `find_strict_pin` makes, asked of weak pins.
 */
template <NodeType node>
std::optional<pin<node>> find_weak_pin(tref atom, const block& X,
	regime rg = regime::plain);

/**
 * @brief §3 `TRY_WITNESS`'s pin match asked about ONE variable: the pin `x`
 * has in `atom`, or `nullopt`.
 *
 * The same match as `find_strict_pin`, asked about a GIVEN variable instead
 * of scanning the atom's free variables. There is nothing to choose: an atom
 * pins a given variable at most one way. `atom` must be a POSITIVE equation.
 * The block guard of `find_strict_pin` is not repeated: a caller with a
 * block hands in an atom its own guard already found block-free. `nullopt`
 * when the atom is no positive equation, when `x` is not free in its term,
 * and when `x` is not pinned.
 */
template <NodeType node>
std::optional<pin<node>> find_pin_for(tref atom, tref x,
	regime rg = regime::plain);

/**
 * @brief §3 `SIMPLIFY(φ)`: equality propagation, then the spelling-preserving
 * path sweep.
 *
 * @param phi      a `wff` node (a `bf` term is handed straight to the sweep,
 *                 which has nothing to propagate)
 * @param rg       the regime (fwd.h): `plain` in phases 1 to 3, where
 *                 every term is plain, `backed` in phases 4 and 5
 * @param X        the block in scope, bound by the caller: the component's
 *                 block inside a push or an elimination, empty in phases 1 to 3
 *                 and 5, which makes the propagation guard vacuous
 * @param ref_args for phases 1 and 3, which ESTABLISH invariant 6: every
 *                 atom goes through `SIMPLIFY_ATOM` whether the environment
 *                 changed it or not, and every reference argument through
 *                 `SIMPLIFY_TERM`
 * @param admit    the pins propagation substitutes
 * @return the simplified formula; an untouched formula comes back as the same
 *         node
 */
template <NodeType node>
tref simplify(tref phi, regime rg = regime::plain, const block& X = {},
	bool ref_args = false, pin_admission admit = pin_admission::strict_only);

} // namespace idni::tau_lang::anti_prenexing

#include "simplify.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__SIMPLIFY_H__
