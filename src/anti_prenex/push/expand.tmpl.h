// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file expand.tmpl.h
 * @brief Template implementations for expand.h. expand.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `members`, `formula_size`,
 * `fv_intersect`, `concat` and the shape predicates (foundations/dag.h) for
 * the lists and the keys, `prio_of` and `innermost` (foundations/ctx.h) for
 * the probe variable and the disjunct key, `term_of` and `node_test`
 * (foundations/terms.h) with `cof` (shared/cofactors.h) for the probe,
 * `atoms` and `subst_atom` (foundations/subst.h) for a tree's literal-wise
 * fold, the result joins (normalisers/joins.h) for every assembly, `simplify`
 * (normalisers/simplify.h) at the case edge, `method` over `types_of`
 * (eliminate/eliminate_block.h, foundations/dag.h) for the finite gate and
 * the binder accessors (foundations/dag.h) for the surviving-binder test,
 * `call_should_stop` per case and `case_budget_scope` per live finite case
 * (foundations/ctx.h) with `rewrap` (foundations/prims.h) for the three
 * exits, `fold_small_units` (eliminate/pure_finite.h) and
 * `decide_closed_finite_unit` (eliminate/finite.h) at the two finite ones,
 * and `push_block` — the hub,
 * `push/push_block.h` — for every case.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_TMPL_H__
#include "expand.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>

namespace idni::tau_lang::anti_prenexing {

namespace expand_detail {

/// §6 `FOLD_DECIDED`'s probe: is the equation `atom` `F`? Its term's
/// cofactors on the innermost block variable have a product that is never
/// `0`, by the node test's NONZERO on it. `COF` memoises the product.
template <NodeType node>
bool probe(tref atom, const block& X, ctx<node>& c) {
	// `TERM_OF(atom)` holds no variable the atom lacks.
	if (!fv_meets<node>(atom, X)) return false;
	const tref f = term_of<node>(atom, regime::backed);
	const block vs = fv_intersect<node>(f, X);
	if (vs.empty()) return false;
	const cof_entry e = cof<node>(f, innermost<node>(vs, c));
	return e.usable && node_test<node>(e.p, node_question::nonzero)
		.is(node_question::nonzero);
}

/// `FOLD_DECIDED` on a negative tree, literal-wise: an atom the probe proves
/// `F` is set to `F`, so its literal `¬a` is `T` and folds up through the
/// hooks.
template <NodeType node>
tref fold_tree(tref t, const block& X, ctx<node>& c) {
	t = tree<node>::trim_right_sibling(t);
	// A copy: `atoms` hands out a table row, which a sweep during the
	// rewrites below may rebuild.
	const trefs as = atoms<node>(t);
	for (tref a : as)
		if (probe<node>(a, X, c)) t = subst_atom<node>(t, a, false);
	return t;
}

} // namespace expand_detail

// --- the surviving-binder test ----------------------------------------------------

template <NodeType node>
bool holds_surviving_binder(tref r, const block& X) {
	using tau = tree<node>;
	bool hit = false;
	auto visit = [&hit, &X](tref m) {
		for (tref u = m; !hit && is_child_quantifier<node>(u);
			u = binder_body<node>(u))
				hit = subtree_vec_contains<node>(X,
					binder_var<node>(u));
		return !hit;
	};
	auto skeleton = [](tref m) {
		const tau& t = tau::get(m);
		return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or)
			|| t.is(tau::wff_neg);
	};
	auto up = [](tref) {};
	pre_order<node>(r).search_unique(visit, skeleton, up);
	return hit;
}

// --- FOLD_DECIDED -----------------------------------------------------------------

template <NodeType node>
std::optional<trefs> fold_decided(const trefs& C, const block& X,
	ctx<node>& c)
{
	using namespace expand_detail;
	using tau = tree<node>;
	trefs out;
	out.reserve(C.size());
	// `term_of` is reached through the (¬)equation and tree branches alone:
	// it Debug-asserts on anything else. A unit, a reference, an order atom
	// and an ∨-node that is no tree are kept as they are.
	for (tref m : C) {
		if (is_child<node>(m, tau::bf_eq)) {
			if (probe<node>(m, X, c)) return std::nullopt;
		} else if (is_negated_equation<node>(m)) {
			if (probe<node>(atom_of<node>(m), X, c)) continue;
		} else if (is_negative_tree<node>(m)) {
			m = fold_tree<node>(m, X, c);
			if (tau::get(m).equals_T()) continue;
		}
		out.push_back(m);
	}
	return out;
}

// --- EXPAND -----------------------------------------------------------------------

template <NodeType node>
tref expand(tref psi, const block& X, ctx<node>& c) {
	using namespace expand_detail;
	using tau = tree<node>;
	DBG(assert(psi != nullptr && !X.empty());)
	DBG(assert(is_child<node>(psi, tau::wff_and));)
	trefs plain, S;
	for (tref m : members<node>(psi))
		(is_child<node>(m, tau::wff_or) ? S : plain).push_back(m);
	const std::optional<trefs> E = fold_decided<node>(plain, X, c);
	if (!E) return _F<node>();
	// The settle move pushes a clause without a disjunctive conjunct home,
	// so the floor never sees one.
	DBG(assert(!S.empty());)
	const bool finite =
		method<node>(types_of<node>(X)) == method_kind::finite;
	std::optional<case_budget_scope> budget;
	if (finite) budget.emplace();
	// A closed re-wrap is decided here, so a stop leaves no closed unit
	// behind; a decided one is the same under any budget and does not
	// taint.
	auto rewrapped = [&](bool past_budget) {
		const tref folded = fold_small_units<node>(psi, c);
		// A fold can drop a block variable's last use: `∃X ψ = ψ` is exact.
		const block Xf = fv_intersect<node>(folded, X);
		if (Xf.empty()) return folded;
		const tref u = rewrap<node>(folded, Xf);
		if (tau::get(u).equals_T() || tau::get(u).equals_F()) return u;
		if (Xf.size() == get_free_vars<node>(folded).size())
			if (const tref d = decide_closed_finite_unit<node>(u, c);
				tau::get(d).equals_T() || tau::get(d).equals_F())
					return d;
		if (past_budget) taint<node>();
		return u;
	};

	// THE DISJUNCT whose innermost variable is outermost, then the fewest
	// members, then content order.
	auto key = [&](tref d) {
		const block vs = fv_intersect<node>(d, X);
		// The wrapper strips X-free conjuncts: every `d` meets `X`.
		DBG(assert(!vs.empty());)
		return std::pair<int_t, size_t>{
			prio_of<node>(innermost<node>(vs, c), c),
			members<node>(d).size() };
	};
	size_t at = 0;
	std::pair<int_t, size_t> best = key(S[0]);
	for (size_t i = 1; i < S.size(); ++i)
		if (const auto k = key(S[i]); k < best
			|| (k == best && tau::subtree_less(S[i], S[at])))
				at = i, best = k;
	trefs rest;
	for (size_t i = 0; i < S.size(); ++i) if (i != at) rest.push_back(S[i]);

	// Cheap deciders first, stably: ties keep the chain's order.
	trefs ds = members<node>(S[at]);
	std::stable_sort(ds.begin(), ds.end(), [](tref a, tref b) {
		return formula_size<node>(a) < formula_size<node>(b); });
	join_builder<node, false> acc;
	for (tref d : ds) {
		// Work multiplies per case, so the check point is here (§3).
		if (call_should_stop<node>()) return rewrap<node>(psi, X);
		const std::optional<trefs> dc =
			fold_decided<node>(members<node>(d), X, c);
		// A dead case: no copy.
		if (!dc) continue;
		// A member proven `T` makes `D` `T`, which subsumes every case.
		if (dc->empty())
			return push_block<node>(
				simplified_and_join<node>(concat(*E, rest)), X, c);
		// DEEP over `E` and the member alone: the other disjunctive
		// conjuncts are simplified at their own expansion.
		const tref cc = simplify<node>(
			simplified_and_join<node>(concat(*E, *dc)),
			regime::backed, c.P);
		if (tau::get(cc).equals_F()) continue;
		// Only a live case spends: the dead ones above push nothing.
		if (budget && !budget->spend()) return rewrapped(true);
		// The wrapper narrows `X` and strips what the case decided about
		// free variables.
		const tref r = push_block<node>(
			simplified_and_join<node>(concat(trefs{ cc }, rest)), X, c);
		// A case that left a block variable bound has stopped eliminating:
		// the compact input waits whole for the closed query of §7.
		if (finite && holds_surviving_binder<node>(r, X))
			return rewrapped(false);
		// `T` decides the ∨-join (∃'s short-circuit).
		if (acc.insert(r)) break;
	}
	// Every case dead is the empty join, `F`.
	return acc.result();
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__PUSH__EXPAND_TMPL_H__
