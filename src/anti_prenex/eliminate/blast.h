// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file blast.h
 * @brief §7 `BIT_BLAST`, `DECIDE_FINITE` and `DECIDE_FINITE_OPEN`: the
 * truth of a closed pure or LINEAR query over finite types of one algebra,
 * decided by a propositional BDD sweep and the algebra's decision for
 * LINEAR content taking turns, and the two closings of an open one, decided
 * by the sweep alone.
 *
 * THE TURNS: the solver poses the query first, for a turn of
 * `solver_turns`' length, then the sweep runs for a slice, then the solver
 * again, each turn and slice longer than the last. The sweep is ONE sweep:
 * its stop hook poses the next turn, so its state stays on the stack from
 * slice to slice. A solver turn is one `ASK`, begun afresh.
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
 * library's default one. Each sweep starts from the single entry shared
 * by the leaves. Only insertions count against the budget, so a sweep
 * can reuse the nodes it built in an earlier slice of its own. Nothing on the
 * solver's route may touch it: a turn runs inside the sweep's own node
 * construction.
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

/// The sweep's BDD universe. Under slice-major ids the slices of one pure term
/// are shifted copies of one skeleton, which is stored once. The node cap is on,
/// so that the node budget and the call's clock stop an operation as it runs;
/// 2^40 nodes, so that the node budget is the only limit on size; 2^22 variable
/// ids.
inline constexpr auto sweep_options =
	bdd_options<NODE_CAP>::create(40, 22);

/**
 * @brief §7 `DECIDE_FINITE(q, ctx)`: the truth of the CLOSED pure or LINEAR
 * query @p q, every variable of a finite type of one algebra — `true`,
 * `false`, or nothing, the spec's `unknown`.
 *
 * In order: `qbf_memo`, the LINEAR decision's entry of `solver_memo` (an
 * `unknown` means that procedure gave up on @p q), then two engines take turns
 * (§7): `ASK`, posing the owner's decision for LINEAR content, for turn `i`
 * of `solver_turns`, and the BDD sweep over `BIT_BLAST(q)` within
 * `ctx.qbf_node_max` new nodes, for slice `i`, the solver first. A solver
 * verdict is recorded in `solver_memo`, the sweep's in `qbf_memo`. The
 * solver gives up on an `unknown` or after a turn the algebra's own bound
 * ended, the sweep at its budget; the other then runs on alone — the sweep
 * to its end, the solver for one `ASK` with no turn. An empty
 * `solver_turns` gives the solver no turn before the sweep gave up. Nothing
 * comes back when both gave up — the elimination's budget taint source (§1
 * cache scope), which keeps the algebra's message when its own bound ended
 * the solver's last turn. A query whose bits exceed the universe's 2^22
 * variable ids is not swept at all; neither is any query while the
 * full-table flag `bdd_node_table_exhausted` stands. The clock is read
 * before the first engine, at regular intervals of the sweep's work, and in
 * each `ASK` (§3 time limit); a cached verdict reads none. Past the limit,
 * or after a FAIL, nothing comes back either, and nothing of a stopped
 * sweep is recorded.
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

/**
 * @brief §7 `DECIDE_FINITE_OPEN(q, ctx)`: the two closings of an OPEN query
 * `q`, free variables `Z`, from ONE projection — `valid` when `∀Z.q` holds,
 * `unsat` when `∃Z.q` fails, `neither`, or `unknown`.
 *
 * A completed projection in `projection_memo` under the pair (@p all, @p ex)
 * answers when its node count fits `ctx.qbf_open_node_max`. Otherwise one
 * sweep of @p all with `Z`'s bits free builds `B(Z)`, the BDD of `q`
 * whatever its shape, read as `B = 1` and `B ≠ 0`. A verdict on a
 * closing alone tells nothing about the cost of this projection. Past the
 * budget no solver is asked: `unknown`, ONE taint source for the query (§1
 * cache scope), and the enclosing block that closes the re-wrap decides it;
 * at the top level `decide_leftovers` closes it once more.
 * Check points, FAIL and the refused sweeps are as in `decide_finite`. No
 * closing is ever swept on its own.
 *
 * @param all `∀Z.q`, canonical (`canonicalise_binder_ids`)
 * @param ex @p all with its `Z` binders flipped, which keeps it canonical
 */
template <NodeType node>
closing decide_finite_open(tref all, tref ex, ctx<node>& c);

} // namespace idni::tau_lang::anti_prenexing

#include "blast.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__BLAST_H__
