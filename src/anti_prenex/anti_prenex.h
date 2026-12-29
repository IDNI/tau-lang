// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file anti_prenex.h
 * @brief Anti-prenexing, written from `anti_prenex.md` (the spec).
 *
 * The module's single entry header: it includes every layer in dependency
 * order and declares the top-level procedure `anti_prenex` (spec §3,
 * `ANTI_PRENEX`). The spec is the sole source of truth. Every function
 * carries a comment naming the spec section it implements, and names mirror
 * the spec one to one in snake case (`PUSH_BLOCK` → `push_block`). A `§n`
 * reference anywhere in the module points into the spec.
 *
 * The namespace is `idni::tau_lang::anti_prenexing`.
 *
 * §7's table routes a type by its algebra's capabilities: an atomless type
 * to the atomless method, a finite one to the router — the finite method for
 * pure and LINEAR content, the algebra's closed decision for the rest, a
 * freeze for what neither reads — and a non-ABA ω-categorical one to its
 * owner's own elimination; its `⊥` row re-wraps, undecided rather than
 * answered (invariant 3). A call past its time limit returns its partly
 * pushed formula with a warning (§3), and a call that met a FAIL an error
 * (§7).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_H__
#define __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_H__

#include <chrono>

// foundations
#include "foundations/fwd.h"
#include "foundations/options.h"
#include "foundations/dag.h"
#include "foundations/terms.h"
#include "foundations/subst.h"
#include "foundations/prims.h"
#include "foundations/ctx.h"
// normalisers
#include "normalisers/evaluate.h"
#include "normalisers/joins.h"
#include "normalisers/nnf.h"
#include "normalisers/simplify.h"
#include "normalisers/corners.h"
// witness
#include "witness/witness.h"
// the elimination core
#include "shared/parts.h"
#include "shared/cofactors.h"
#include "eliminate/conditions.h"
#include "eliminate/atomless.h"
#include "eliminate/eliminate_block.h"
// the push — the hub, which includes the steps
#include "push/push_block.h"
// quantifiers over Boolean functions
#include "../second_order/so_tau.h"
#include "../second_order/so_tau_operators.h"
// the driver
#include "driver/block.h"
#include "driver/driver.h"
#include "driver/foreign.h"

namespace idni::tau_lang::anti_prenexing {

inline std::chrono::steady_clock::duration configured_time_limit() {
	return time_limit_sec == 0 ? std::chrono::steady_clock::duration::max()
		: std::chrono::seconds(time_limit_sec);
}

template <NodeType node>
result<tref> anti_prenex(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit, asked_for what);

/**
 * @brief §3 `ANTI_PRENEX(φ, keep_functional = (· ↦ false), time_limit = ∞)`
 * — the whole pipeline.
 *
 * Phases, in this fixed order: 0 `CANONICALISE_BINDER_IDS`; 1
 * `RESOLVE_FUNCTIONAL_PLAIN`, `NORMALIZE_OPERATORS`, `TO_NNF` then
 * `SIMPLIFY(φ, ref_args = true)`; 2 `ELIMINATE_BY_SUBSTITUTION` then
 * `SIMPLIFY`; 3 `CALLS_AT_CORNERS`, then phase 1 again on what it read; 4
 * `PROCESS_ALL_BLOCKS`; 5 `SIMPLIFY`, `DECIDE_LEFTOVERS`,
 * `FINISH_TERMS`, `FUSE_CONSTANTS`, `FOLD_DEGENERATE_BINDERS`,
 * `CANONICALISE_BINDER_IDS`. A formula without a quantifier after phase 1 is
 * returned there, simplified, its constant-only pieces decided
 * (`DECIDE_LEFTOVERS`) and its BA constants fused (`FUSE_CONSTANTS`).
 *
 * Where a quantifier is left after that, the phases run once more over the
 * formula with its units split over their FOREIGN PARTS (§5
 * `SPLIT_FOREIGN_PARTS`), and again while a split is left to make. What comes
 * out counts only when it holds no quantifier; else the first result stands.
 *
 * @param phi a `wff` node
 * @param kf  §1 `keep_functional` (fwd.h `keep_functional_fn`): a yes allows
 *            a functional-quantifier chain to stay symbolic instead of being
 *            resolved, a closed piece of it still folding (§1). The default
 *            keeps nothing
 * @param time_limit §3 `time_limit`, the one cutoff on the call's total
 *            work, by default `time_limit_sec` seconds (options.h), none
 *            when that is 0. A check point past it takes its
 *            graceful exit and no computation it cuts short writes a table
 *            entry; the push runs on and the call returns its partly pushed
 *            formula, sound as it stands (invariant 3). The clock is read
 *            at each case `EXPAND` builds, each arm `DECOMPOSE_ARMS` pushes,
 *            each case-witness branch, and before each solver query,
 *            finite sweep and ground decision, so an input that reaches none
 *            of them returns in full whatever the limit. A solver query
 *            posed under it ends by the deadline where the algebra can
 *            bound it (§7 `ASK`); a ground decision reads no clock. A call
 *            started inside another ends by the earlier of its own deadline
 *            and the enclosing call's
 * @return the anti-prenexed formula, a `wff` node, with one warning in the
 *         report when a check point found @p time_limit past, its
 *         `label::limit` the limit in whole seconds; an internal
 *         error, with no value, when the call met a FAIL (§7): a node routed
 *         to a method that cannot read it, a bug and never a verdict
 */
template <NodeType node>
result<tref> anti_prenex(tref phi,
	const keep_functional_fn<node>& kf = keep_no_functional<node>,
	std::chrono::steady_clock::duration time_limit = configured_time_limit()) {
	return anti_prenex<node>(phi, kf, time_limit, {});
}

/**
 * @brief §3 `DECIDE_LEFTOVERS(φ)`, phase 5 and the phase 1 exit: the finite
 * units at @p phi's formula level, which no enclosing block closes, and its
 * constant-only pieces, decided where an engine or an owner can.
 *
 * The walk passes the connectives and the temporal operators and never
 * enters a unit; it reads a node's terms only when the node has no free
 * variable. A closed unit takes `decide_closed_finite_unit`. The open units
 * the sweep reads — not `finite_opaque`, pure — form a group per ∧-node, and
 * a unit outside an ∧-node one of its own, split by algebra; each group is
 * one `query_or_rewrap` with the open closing of `decide_finite_open`, no
 * solver. Valid makes each unit `T`, unsatisfiable the node the group stands
 * for `F`; else the group stays.
 *
 * Every other `wff` node the walk meets with no free variable is a piece
 * when it holds no variable, capture, stream, reference or temporal operator
 * and holds BA constants, all of one type: `pack_decide_ground`, behind a
 * check point, makes it `T` or `F`; undecided, or past the limit, it stays.
 * A piece inside another is asked too. A pack whose owners declare no ground
 * decision asks none. With nothing decided, @p phi comes back as the same
 * node.
 */
template <NodeType node>
tref decide_leftovers(tref phi);

} // namespace idni::tau_lang::anti_prenexing

#include "anti_prenex.tmpl.h"

#endif // __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_H__
