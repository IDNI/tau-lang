// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file finite.h
 * @brief §7 "Finite — the router": `ELIMINATE_FINITE_CLAUSE`, the
 * method of a finite type, with its `opaque?` and `SPLIT_ARITHMETIC`.
 *
 * TWO ENGINES SERVE a finite type (`bv[n]`, for one), split by
 * translatability. The solver is the owning algebra's closed decision (`ASK`,
 * ask.h). The PURE fragment —
 * (¬)equations over `∪ · ′` and the ring sum, functional quantifiers
 * included — and the LINEAR conjuncts `IS_LINEAR_ARITHMETIC` accepts are the
 * finite method's (pure_finite.h), whose sweep reads LINEAR content bit by
 * bit; it asks the solver only where its sweep gives up on pure content.
 * The rest is the solver's: a block variable under an arithmetic operator
 * admits no Shannon expansion, so no term-BDD move applies to it (§1 leaf
 * hazard), and an order atom is arithmetic. Tau writes the ring sum `^`; its
 * `+` is arithmetic.
 *
 * THE SPLIT, `SPLIT_ARITHMETIC`, is `partition_parts` (parts.h) under
 * impurity. A conjunct is impure when it is neither in `L` — the LINEAR
 * conjuncts, `is_linear_arithmetic` — nor PURE, `is_pure_formula`: a pure
 * (¬)equation, functional-quantifier terms included, a negative tree of pure
 * literals, or a binder unit whose body is recursively pure, its LINEAR
 * atoms accepted. A part holding an impure conjunct goes to the solver's
 * side `A` whole and the rest to the finite side `B`; parts share no block
 * variable, so `∃X(A ∧ B) ≡ ∃X_A.A ∧ ∃X_B.B`.
 *
 * WHAT NEITHER ENGINE READS FREEZES (invariant 3): a reference, a temporal
 * operator, a unit whose body the engines cannot translate, and an impure
 * conjunct carrying a functional quantifier — the solver has no term-level
 * binder, and the finite side reads pure and LINEAR content alone.
 *
 * A block may hold several finite types of one algebra, joined by casts
 * (invariant 2): the sweep reads each at its own width, the solver every
 * type of its algebra.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_H__

#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../foundations/prims.h"
#include "../shared/parts.h"
#include "../normalisers/joins.h"
#include "conditions.h"
#include "pure_finite.h"
#include "ask.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §7 the router's `opaque?`: can NEITHER engine read @p conjunct?
 *
 * Opaque: a conjunct with a REFERENCE anywhere in it; a TEMPORAL OPERATOR,
 * which no engine opens (§4); a BINDER UNIT whose body the engines cannot
 * translate — a reference, a functional quantifier, or a node of a type
 * that is not finite or not owned by @p owner inside; and an IMPURE
 * conjunct carrying a FUNCTIONAL QUANTIFIER. A BDD-backed term is read leaf
 * by leaf.
 *
 * Everything else one engine reads: a pure or LINEAR conjunct the finite
 * side, any other one without a chain the solver.
 *
 * @param owner the block's algebra, its position in the pack
 *        (`pack_owner_index`)
 */
template <NodeType node>
bool finite_opaque(tref conjunct, std::optional<size_t> owner);

/**
 * @brief §7 `ELIMINATE_FINITE_CLAUSE(clause, X, ctx)`: a formula
 * equivalent to `∃X.⋀conjuncts` over a finite type.
 *
 * The method contract (§7) holds on entry. FREEZE what neither engine
 * reads, SPLIT the rest; the pure side, LINEAR conjuncts with it, is
 * `ELIMINATE_PURE_FINITE_CLAUSE`'s, and its `F` decides; the arithmetic side
 * is `SOLVE_ARITHMETIC`'s — one solver
 * query with its binder units swallowed as written, decided closed as it is
 * or open by closing its free variables both ways.
 *
 * The per-side closings lose no validity, but UNSATISFIABILITY does not
 * distribute: the two sides may share a free variable satisfiable only
 * under incompatible assignments, and ONE JOINT ASK over both detects that.
 *
 * `F` comes out only where the clause is unsatisfiable; what no engine
 * decides is re-wrapped, never answered `F` (invariant 3).
 */
template <NodeType node>
tref eliminate_finite_clause(const trefs& conjuncts, const block& X,
	ctx<node>& c);

/**
 * @brief The router on a CLOSED binder unit of a finite type: `T` or `F`
 * when an engine decides it, else @p unit itself.
 *
 * The unit is read as step 1 reads one swallowed into a query: an opaque
 * unit stays, a pure or LINEAR body is one `DECIDE_FINITE` query, and any
 * other body one `ASK`.
 */
template <NodeType node>
tref decide_closed_finite_unit(tref unit, ctx<node>& c);

/**
 * @brief A step §3 does not have, run at each EXPAND case: at the
 * `whole_sweep_after`-th case of the call, ONE sweep of the formula the call
 * kept after phase 3 (`defer_whole_sweep`, ctx.h), within
 * `ctx.whole_sweep_node_max` new nodes; a verdict is recorded in the call,
 * which stops it, and the entry answers it.
 *
 * Admitted as `decide_closed_finite_unit` hands a unit to the sweep: a
 * closed formula with a binder at the top, neither opaque nor impure. A push
 * that walls pays for the sweep, one that decides sooner never does. Nothing
 * is recorded but the verdict, and `ASK` is not asked. A check point
 * precedes the sweep.
 */
template <NodeType node>
void try_whole_sweep();

} // namespace idni::tau_lang::anti_prenexing

#include "finite.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_H__
