// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file omcat.h
 * @brief §7 `ELIMINATE_OMCAT_CLAUSE`: the leaf method of a NON-ABA
 * ω-CATEGORICAL type, the owning algebra's own elimination applied one block
 * variable at a time.
 *
 * A variable of such a type denotes a POINT of an ω-categorical structure
 * (qlt, for one: a point of a dense linear order), not an element of a
 * Boolean algebra, so no law of the shared helpers reaches it — `∃x(x = c)`,
 * for one, holds only when `c` is a point. Two capabilities of the owner do
 * the work, asked about one variable and the conjuncts that mention it:
 *
 *     pack_omcat_qe(τ, x, ψ)           ∃x.ψ decided for EVERY value of the
 *                                      other variables, or undetermined
 *     pack_omcat_qe_residual(τ, x, ψ)  a quantifier-free formula equivalent
 *                                      to ∃x.ψ, or none
 *
 * TWO PASSES. First every variable the theory decides outright is dropped,
 * repeatedly, in any order — existentials commute — so that a variable
 * bounded on both sides by others becomes one-sided once they are gone.
 * Then the rest, innermost first: decided, eliminated into its residual, or
 * KEPT as a binder around its own conjuncts. An outer variable then meets
 * the kept binder as a conjunct the theory does not read, and is kept in
 * turn, which nests the surviving binders in the block's order.
 *
 * THE THEORY READS PLAIN TERMS: what it is handed is spelled out first
 * (`FINISH_TERMS`), its BA constants then fused (`FUSE_CONSTANTS`), and a
 * conjunct the method keeps goes out as it came in.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__OMCAT_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__OMCAT_H__

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/prims.h"
#include "../normalisers/joins.h"
#include "../normalisers/nnf.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §7 `ELIMINATE_OMCAT_CLAUSE(clause, X, ctx)`: a formula equivalent to
 * `∃X.⋀conjuncts` over a non-ABA ω-categorical type.
 *
 * The method contract (§7) holds on entry. Nothing is frozen: a conjunct the
 * theory cannot read — a reference, an order atom of a shape it has no rule
 * for, a surviving binder — makes it decline, and the variables it mentions
 * keep their binders around their own conjuncts (invariant 3).
 *
 * `F` comes out only where the theory decides some variable's conjuncts
 * unsatisfiable for every value of the others. A residual goes out in the
 * module's spelling: negation at formula level and no fused operator
 * (invariant 4).
 */
template <NodeType node>
tref eliminate_omcat_clause(const trefs& conjuncts, const block& X,
	ctx<node>& c);

} // namespace idni::tau_lang::anti_prenexing

#include "omcat.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__OMCAT_H__
