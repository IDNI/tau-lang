// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file driver.tmpl.h
 * @brief Template implementations for driver.h. driver.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `binder_kind`, `binder_var`,
 * `binder_body` and `members` (foundations/dag.h) with `trim_right_sibling`
 * (src/tau_tree.h) for the walk down a binder chain, `prepare_terms`
 * (foundations/terms.h) for the conversion at its start,
 * `pre_order::apply_unique_pure` (the parser's tree.h) for the pass itself,
 * `simplified_and_join` / `simplified_or_join` (normalisers/joins.h) for
 * folding a result into the context it stood in, `decide_finite_briefly`
 * (eliminate/blast.h), `ask` (eliminate/ask.h) and `attempt_scope`
 * (foundations/ctx.h), behind the tests of `decide_closed_finite_unit`
 * (eliminate/finite.h), for the units that are one question, and
 * `process_block` (block.h) for the elimination. §6 `FOLD_SMALL_UNITS`,
 * declared in eliminate/pure_finite.h, is defined here to run this pass on
 * each small unit (`map_units`, foreign.h), with `holds_surviving_binder`
 * (push/expand.h) for its keep test, and so is `unit_truth`, declared in
 * foreign.h.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__DRIVER__DRIVER_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__DRIVER__DRIVER_TMPL_H__
#include "driver.h"

#include <cassert>
#include <optional>

namespace idni::tau_lang::anti_prenexing {

namespace driver_detail {

/**
 * @brief §4 `PROCESS_NODE`'s two mutually recursive halves with the state
 * they share: the caller's callback and the memo of run heads.
 *
 * ONE MEMO FOR THE WHOLE PASS, across every walk it starts. Its keys are RUN
 * HEADS, the only costly nodes; a junction re-join is cheap and stays with
 * the walk that made it, whose own per-call memo holds it. A head's entry is
 * exact — the result is a pure function of the head and of `kf` — and the
 * garbage collector is suspended while a traversal runs, so the stored nodes
 * stay alive for the pass.
 *
 * The recursion goes as deep as runs NEST, not as deep as the tree is.
 */
template <NodeType node>
struct pass {
	const keep_functional_fn<node>& kf;
	subtree_unordered_map<node, tref> memo{};

	/// One walk over @p n that stops above every binder, so that a run is
	/// met as ONE unit; the walk rebuilds everything else over its
	/// processed children.
	tref process_node(tref n);
	/// What the run from the head @p h leaves: for a unit that is one question
	/// what `decide_unit` finds, else what `push_run` leaves.
	tref process_run(tref h);
	/// The run from the head @p h eliminated over a matrix a nested walk has
	/// made final first.
	tref push_run(tref h);
	/// §4 `DECIDE_UNIT(h)`: the truth of the unit @p h, one question, by the
	/// first of its bounded routes that finds it; else what the push left as
	/// an attempt that did not end, or null.
	tref decide_unit(tref h);
};

template <NodeType node>
tref pass<node>::process_node(tref n) {
	using tau = tree<node>;
	// Nothing happens on the way down: the pass is post-order.
	auto down = [](tref m) { return m; };
	// The walk enters ∧, ∨, ¬, references — whose arguments are terms, so
	// there is nothing in one to process — and temporal operators. It
	// stops at a TERM (§4) and at a binder's own `wff_ex` / `wff_all`
	// node, which leaves the head's `wff` wrapper entered and the binder's
	// body untouched.
	//
	// Stopping one level INSIDE the head, rather than at it, is what makes
	// the head's `up` fire: the traversal calls `up` on every node it
	// applied `down` to, and a node this predicate turns away gets
	// neither. Stopping at the head instead would hand it back unlooked
	// at.
	auto guard = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m);
	};
	auto up = [this](tref r) -> tref {
		// The whole run, collected and eliminated as one unit.
		if (is_child_quantifier<node>(r)) return process_run(r);
		// A result folded into its context through the joins
		// (invariant 6): a chain of members it brought with it is
		// flattened and the result comes back canonical, which is what
		// keeps the pass an identity where nothing changed.
		if (is_child<node>(r, tau::wff_and))
			return simplified_and_join<node>(members<node>(r));
		if (is_child<node>(r, tau::wff_or))
			return simplified_or_join<node>(trefs{ r });
		return r;
	};
	return pre_order<node>(n).apply_unique_pure(down, guard, up);
}

/// §4: is the unit @p h one question for the finite sweep — closed, of a
/// finite type, pure or LINEAR?
template <NodeType node>
bool is_one_question(tref h) {
	const ba_type_id type = tree<node>::get(binder_var<node>(h))
		.get_ba_type();
	return pack_type_is_finite<node>(type)
		&& get_free_vars<node>(h).empty()
		&& !finite_opaque<node>(h, pack_owner_index<node>(type))
		&& is_pure_formula<node>(h);
}

/// Is @p n a truth value?
template <NodeType node>
bool is_truth(tref n) {
	const tree<node>& t = tree<node>::get(n);
	return t.equals_T() || t.equals_F();
}

/// The truth of the closed query @p q as a formula when one sweep of at most
/// @p budget new nodes finds it, else null.
template <NodeType node>
tref swept_truth(tref q, size_t budget) {
	// No block is in scope: the knobs alone.
	ctx<node> c{};
	c.qbf_open_node_max = budget;
	const std::optional<bool> d = decide_finite_briefly<node>(q, c);
	if (!d) return nullptr;
	return *d ? _T<node>() : _F<node>();
}

/// The truth of the closed query @p q as a formula when the solver finds it
/// in its first turn, else null.
template <NodeType node>
tref asked_truth(tref q, closed_decision decision) {
	if (solver_turns.empty()) return nullptr;
	ask_turn turn{ solver_turns.front() };
	const answer a = ask<node>(q, decision, &turn);
	if (a == answer::unknown) return nullptr;
	return a == answer::sat ? _T<node>() : _F<node>();
}

template <NodeType node>
tref pass<node>::decide_unit(tref h) {
	const tref t = fused<node>(term_handle<node>::convert_to_tau_terms(h));
	if (is_truth<node>(t)) return t;
	const tref q = canonicalise_binder_ids<node>(t);
	const size_t glance = std::min(qbf_open_node_max,
		unit_sweep_growth * formula_size<node>(h));
	if (const tref r = swept_truth<node>(q, glance)) return r;
	tref pushed = nullptr;
	{
		const attempt_scope<node> attempt(attempt_max);
		const tref r = push_run(h);
		// A truth value is one wherever the attempt ended (invariant 3).
		if (is_truth<node>(r)) return r;
		// No bound cut this push short.
		if (!attempt_ended()) pushed = r;
	}
	if (const tref r = asked_truth<node>(q, closed_decision::linear)) return r;
	if (const tref r = swept_truth<node>(q, qbf_open_node_max)) return r;
	return pushed;
}

template <NodeType node>
tref pass<node>::process_run(tref h) {
	if (const auto it = memo.find(h); it != memo.end()) return it->second;
	tref r = nullptr;
	// The units within the one an attempt pushes are part of its question.
	if (!in_attempt() && is_one_question<node>(h)) r = decide_unit(h);
	if (!r) r = push_run(h);
	// What an ended attempt leaves is unfinished.
	if (!attempt_ended()) memo.emplace(h, r);
	return r;
}

template <NodeType node>
tref pass<node>::push_run(tref h) {
	// The walk of the matrix reads all of it.
	if (ends_attempt<node>(attempt_push_cost * formula_size<node>(h)))
		return h;
	run<node> blk = collect_run<node>(h);
	// POST-ORDER: the matrix is final before the run is eliminated over
	// it. A NESTED walk, because it starts below the head — which is also
	// why an intermediate binder of the run is never seen as a head, the
	// walk above having stopped at the head and this one starting under
	// the whole chain.
	blk.matrix = process_node(blk.matrix);
	return process_block<node>(blk, kf);
}

} // namespace driver_detail

// --- the run ----------------------------------------------------------------------

template <NodeType node>
run<node> collect_run(tref h) {
	using tau = tree<node>;
	DBG(assert(is_child_quantifier<node>(h));)
	run<node> blk;
	blk.kind = binder_kind<node>(h);
	tref n = h;
	// Down the chain while the kind holds; whatever stops the loop is the
	// matrix. A binder's variable and body carry their right siblings, so
	// both are trimmed on the way out.
	while (is_child_quantifier<node>(n)
		&& binder_kind<node>(n) == blk.kind)
	{
		blk.vars.push_back(
			tau::trim_right_sibling(binder_var<node>(n)));
		n = tau::trim_right_sibling(binder_body<node>(n));
	}
	blk.matrix = n;
	return blk;
}

// --- FOLD_SMALL_UNITS -------------------------------------------------------------

template <NodeType node>
tref fold_small_units(tref phi, const ctx<node>& c) {
	return map_units<node>(phi, [&c](tref u) {
		if (formula_size<node>(u) > guard_size_max) return u;
		// `PROCESS_NODE` on a run head is `process_run`, here with a memo
		// of its own.
		driver_detail::pass<node> unit{ c.kf.get() };
		const tref p = unit.process_run(u);
		// A re-push that keeps a binder of the leading run would only
		// re-wrap it.
		return holds_surviving_binder<node>(p, collect_run<node>(u).vars)
			? u : p;
	});
}

// --- the truth of a unit ----------------------------------------------------------

template <NodeType node>
tref unit_truth(tref u, const keep_functional_fn<node>& kf, bool brief) {
	using namespace driver_detail;
	using tau = tree<node>;
	if (is_truth<node>(u)) return u;
	if (!is_child_quantifier<node>(u) || !get_free_vars<node>(u).empty())
		return nullptr;
	const ba_type_id type = tau::get(binder_var<node>(u)).get_ba_type();
	if (!pack_type_is_finite<node>(type)
		|| finite_opaque<node>(u, pack_owner_index<node>(type)))
			return nullptr;
	pass<node> unit{ kf };
	// The solver alone reads arithmetic beyond LINEAR.
	const tref r = !brief ? unit.process_run(u)
		: is_one_question<node>(u) ? unit.decide_unit(u)
		: asked_truth<node>(canonicalise_binder_ids<node>(fused<node>(
			term_handle<node>::convert_to_tau_terms(u))),
			closed_decision::plain);
	return r && is_truth<node>(r) ? r : nullptr;
}

// --- the pass ---------------------------------------------------------------------

template <NodeType node>
tref process_all_blocks(tref phi, const keep_functional_fn<node>& kf) {
	DBG(assert(phi != nullptr);)
	driver_detail::pass<node> p{ kf };
	// Canonical ids undo phase 2's renames apart, so every block's and
	// chain's variables are the lowest levels below their scope (§1).
	return p.process_node(prepare_terms<node>(
		canonicalise_binder_ids<node>(phi)));
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__DRIVER_TMPL_H__
