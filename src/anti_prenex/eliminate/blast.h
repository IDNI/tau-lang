// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file blast.h
 * @brief §7 `BIT_BLAST`, `DECIDE_FINITE` and `DECIDE_FINITE_OPEN`: the
 * truth of a closed pure or LINEAR query over finite types of one algebra,
 * and the two closings of an open one, decided by a propositional BDD
 * sweep, with the algebra's decision for LINEAR content behind it.
 *
 * THE BLAST rides the isomorphism `τ ≅ bool^n` of a finite type of `n` atoms
 * (§7; `bv[n]`, for one): every pure operation acts per bit, so a term is
 * `n` propositional functions, one per SLICE, an equation the conjunction of
 * its slices' equivalences, and a binder the quantification of its
 * variable's bits, each at its own width: a term and an atom at their value
 * type's, a variable at its type's narrowed by the bounds its scopes state
 * (§7 NARROWING), its bits above that width F. A LINEAR operator and an order
 * atom take their operands' whole slice vectors through
 * `LINEAR_ARITHMETIC_TO_BA` (linear_arithmetic.h). It is compositional, so
 * the blast and the sweep are ONE walk: each formula node yields one BDD,
 * each term node one BDD per slice, and a binder run abstracts its bits as
 * the walk returns, over a junction member by member. The quantified Boolean
 * formula itself is never built, and `BIT_BLAST` has no function of its own.
 *
 * THE UNIVERSE is the sweep's own, `bdd<Bool, sweep_options>`, never the
 * library's default one. It is process-wide and grows across sweeps, one node
 * serving every query of its shape, until a sweep, closed or open, that
 * finds it past `ctx.qbf_node_max` entries resets it.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_H__

#include <optional>

#include "../foundations/fwd.h"
#include "../foundations/ctx.h"
#include "../foundations/dag.h"
#include "../foundations/terms.h"
#include "../foundations/prims.h"
#include "../../ba_types.h"
#include "../../backends/bdds/bdd_handle.h"
#include "ask.h"
#include "linear_arithmetic.h"

namespace idni::tau_lang::anti_prenexing {

/// The sweep's BDD universe: variable shifters on, since under slice-major
/// ids the slices of one pure term are shifted copies of one skeleton, which
/// the shifters store once; the node cap on, so that the node budget stops
/// an operation as it allocates; 2^40 nodes, so that the node budget is the
/// only limit; 2^22 variable ids.
inline constexpr auto sweep_options =
	bdd_options<INV_IN | INV_OUT | VARSHIFT | NODE_CAP>::create(40, 22);

/**
 * @brief §7 `DECIDE_FINITE(q, ctx)`: the truth of the CLOSED pure or LINEAR
 * query @p q, every variable of a finite type of one algebra — `true`,
 * `false`, or nothing, the spec's `unknown`.
 *
 * In order: `qbf_memo`; a `sat` / `unsat` entry of `solver_memo`, where
 * `unknown` is a miss; the BDD sweep over `BIT_BLAST(q)` within
 * `ctx.qbf_node_max` new nodes, whose verdict is recorded in `qbf_memo`;
 * then `ASK`, posing the owner's decision for LINEAR content. Nothing comes
 * back when
 * the sweep did not finish and no solver answered — the elimination's budget
 * taint source (§1 cache scope). A query whose bits exceed the universe's
 * 2^22 variable ids is not swept at all; neither is any query while the
 * full-table flag `bdd_node_table_exhausted` stands. The clock is read
 * before the sweep and again in `ASK` (§3 time limit); a cached verdict
 * reads none. Past the limit, or after a FAIL, nothing comes back either,
 * unswept and unrecorded.
 *
 * `BIT_BLAST`'s `FAIL`: a node the sweep has no rule for — arithmetic
 * outside the LINEAR operators (§1) or with a non-constant multiplier,
 * divisor or shift count, a division by zero, a `bf_neq`, a reference, a
 * temporal operator, a node of a type other than its term's but a cast's
 * operand, a variable or an atom of a type `finite_types` does not admit, a
 * symbolic constant — is `fail` (ctx.h) in every build: the call is marked
 * failed and tainted, the walk stops, nothing is recorded, `ASK` is not
 * asked, and nothing comes back. Such a node is a routing bug, never a
 * verdict (§7). A free variable, which the contract excludes, fails the same
 * way.
 *
 * The caller canonicalises @p q (`canonicalise_binder_ids`): it is the memo
 * key as it stands.
 */
template <NodeType node>
std::optional<bool> decide_finite(tref q, ctx<node>& c);

/// `DECIDE_FINITE_OPEN`'s verdict, and whether it GAVE UP (§7): its sweep
/// stopped on its node cap, or it was skipped. Only `unknown` gives up.
struct open_closing {
	closing verdict;
	bool gave_up = false;
};

/**
 * @brief §7 `DECIDE_FINITE_OPEN(q, ctx)`: the two closings of an OPEN query
 * `q`, free variables `Z`, from ONE projection — `valid` when `∀Z.q` holds,
 * `unsat` when `∃Z.q` fails, `neither`, or `unknown`.
 *
 * In order: the tables on both keys, as `decide_finite` reads them; the
 * check point; the SKIP, when `ctx.qbf_open_node_max` is at most @p held;
 * one sweep of @p all with `Z`'s bits free within `ctx.qbf_open_node_max`
 * new nodes, building `B(Z)`, the BDD of `q` whatever its shape, read as
 * `B = 1` and `B ≠ 0` and recorded under both keys in `qbf_memo`. Past the
 * budget, or skipped, no solver is asked: `unknown`, given up, ONE taint
 * source for the query (§1 cache scope), and the enclosing block that
 * closes the re-wrap decides it. Check points, FAIL and the refused sweeps
 * are as in `decide_finite`, and none of them gives up. No closing is ever
 * swept on its own.
 *
 * @param all `∀Z.q`, canonical (`canonicalise_binder_ids`)
 * @param ex @p all with its `Z` binders flipped, which keeps it canonical
 * @param held the largest cap the `gave_up` record holds for the query's
 *        units (`finite_tier2`); nothing on every other path
 */
template <NodeType node>
open_closing decide_finite_open(tref all, tref ex, ctx<node>& c,
	std::optional<size_t> held = std::nullopt);

} // namespace idni::tau_lang::anti_prenexing

#include "blast.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_H__
