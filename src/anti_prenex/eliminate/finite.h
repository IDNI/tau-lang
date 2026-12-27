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
 * bit; it asks the solver only where its sweep of a closed query gives up.
 * The rest is the solver's: a block variable under an arithmetic operator
 * admits no Shannon expansion, so no term-BDD move applies to it (§1 leaf
 * hazard), and an order atom is arithmetic. Tau writes the ring sum `^`; its
 * `+` is arithmetic.
 *
 * THE SPLIT, `SPLIT_ARITHMETIC`, is `partition_parts` (parts.h) under
 * impurity. A conjunct is impure when it is neither in `L` — the LINEAR
 * conjuncts not pure relative to the block, `is_accepted_linear` — nor
 * PURE RELATIVE TO the block, `is_pure_formula` given the block: a
 * (¬)equation whose X-free LINEAR arithmetic is a leaf, functional-quantifier
 * terms included, a negative tree of such literals, or a binder unit whose
 * body is recursively (strictly) pure, its LINEAR atoms accepted. A part
 * holding an impure conjunct goes to the solver's side `A` whole and the
 * rest to the finite side `B`; parts share no block variable, so
 * `∃X(A ∧ B) ≡ ∃X_A.A ∧ ∃X_B.B`.
 *
 * WHAT NEITHER ENGINE READS FREEZES (invariant 3): a reference, a temporal
 * operator, and a unit whose body the engines cannot translate. An impure
 * conjunct carrying a functional quantifier is the solver's: the bitvector
 * decision reads one, as the join or the meet of its body over every value,
 * and an algebra whose decision cannot answers `unknown`, which re-wraps.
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
#include "isolate.h"
#include "ask.h"

namespace idni::tau_lang::anti_prenexing {

/**
 * @brief §7 the router's `opaque?`: can NEITHER engine read @p conjunct?
 *
 * Opaque: a conjunct with a REFERENCE anywhere in it; a TEMPORAL OPERATOR,
 * which no engine opens (§4); and a BINDER UNIT whose body the engines cannot
 * translate — a reference, or a node of a type that is not finite or not
 * owned by @p owner inside. A BDD-backed term is read leaf by leaf.
 *
 * Everything else one engine reads: a pure or LINEAR conjunct the finite
 * side, any other one, a functional quantifier over arithmetic included, the
 * solver.
 *
 * @param owner the block's algebra, its position in the pack
 *        (`pack_owner_index`)
 * @param in_unit read @p conjunct as a part of a unit's body, whose types
 *        count
 */
template <NodeType node>
bool finite_opaque(tref conjunct, std::optional<size_t> owner,
	bool in_unit = false);

/**
 * @brief §7 `ELIMINATE_FINITE_CLAUSE(clause, X, ctx)`: a formula
 * equivalent to `∃X.⋀conjuncts` over a finite type.
 *
 * The method contract (§7) holds on entry. FREEZE what neither engine
 * reads, ISOLATE the block variables under arithmetic at the word level
 * (`isolate_arithmetic`), SPLIT the rest; the pure side, LINEAR conjuncts
 * with it, is
 * `ELIMINATE_PURE_FINITE_CLAUSE`'s, and its `F` decides; the arithmetic side
 * is `SOLVE_ARITHMETIC`'s — one solver
 * query with its binder units swallowed as written, decided closed as it is
 * or open by closing its free variables both ways.
 *
 * The per-side closings lose no validity, but UNSATISFIABILITY does not
 * distribute: the two sides may share a free variable satisfiable only
 * under incompatible assignments, which is found when an enclosing block
 * closes them, at the top level by `decide_leftovers` when both are pure
 * units.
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
 * @brief The solver on a CLOSED comparison of a finite type that holds a
 * functional quantifier or arithmetic: `T` or `F` when one `ASK` decides it,
 * else @p atom itself, as is any other atom. `RESOLVE_FUNCTIONAL_PLAIN` (§3)
 * resolves a chain over Boolean operations alone, so a chain left here
 * quantifies over arithmetic: `(fex x (x * {2}:bv[8])) = {254}:bv[8]`.
 * Arithmetic over constants is left under a widening, where a value that does
 * not fit its type is not folded: `{9}:bv[4] - {10}:bv[4] < {3}:bv[4]`.
 */
template <NodeType node>
tref decide_closed_finite_atom(tref atom);

} // namespace idni::tau_lang::anti_prenexing

#include "finite.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_H__
