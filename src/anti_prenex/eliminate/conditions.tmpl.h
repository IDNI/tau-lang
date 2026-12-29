// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file conditions.tmpl.h
 * @brief Template implementations for conditions.h. conditions.h says what
 * each procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `parts` and `partition_parts` (§6)
 * for every grouping, `norm_equation`, `term_of` and `simplify_atom` (§3) for
 * the rewrite, `discharge` (§7) for every quantified atom that goes out, the
 * result joins (§3) for every formula, and `rewrap` (§3) for what is frozen.
 * Every term built here — a component's union, the whole positive part, the
 * absorption term — is the library's BDD operation on the terms' BDDs, and
 * what feeds `discharge` needs no leaf sweep on top.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__CONDITIONS_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__CONDITIONS_TMPL_H__
#include "conditions.h"

#include <algorithm>
#include <cassert>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace conditions_detail {

/**
 * @brief §7 `SQUEEZE` step 1 on ONE conjunct: the zero form.
 *
 * A (¬)equation goes through `NORM_EQUATION` and is simplified again —
 * `TERM_OF`'s ring sum makes leaves the path simplifier has not seen, and
 * invariant 6 wants every atom simplified. A NEGATIVE TREE is rewritten at its
 * LITERALS, by a content map handed to the library's `replace`: the
 * replacements sit at the leaves, so the tree's own `∧`/`∨` structure is
 * rebuilt as it stands and is not re-simplified — only the construction hooks
 * fold a literal that became a constant, which can collapse the tree to a
 * conjunction, a literal or a constant. Anything else comes back untouched.
 */
template <NodeType node>
tref zero_form(tref c) {
	using tau = tree<node>;
	if (is_child<node>(c, tau::bf_eq) || is_negated_equation<node>(c))
		return simplify_atom<node>(norm_equation<node>(c,
			regime::backed), regime::backed);
	if (!is_negative_tree<node>(c)) return c;
	// One walk down to the literals, each of them once: the map is keyed by
	// content, and every leaf of a negative tree is a negated equation (§1),
	// so nothing below a literal has to be entered.
	subtree_map<node, tref> zero;
	auto collect = [&zero](tref m) {
		if (!is_negated_equation<node>(m)) return true;
		// Not converted: an equation among the leaves would leave the
		// ∨-node no negative tree (§1).
		const tref z = simplify_atom<node>(norm_equation<node>(m,
			regime::backed), regime::backed, false);
		if (!tree<node>::subtree_equals(z, m))
			zero.emplace(tree<node>::trim_right_sibling(m), z);
		return false;
	};
	auto up = [](tref) {};
	pre_order<node>(c).visit_unique(collect, while_is_formula<node>, up);
	// Every literal was in zero form already: the tree is its own rewrite.
	if (zero.empty()) return c;
	return rewriter::replace<node>(c, zero);
}

/// `squeeze`'s early quantification (conditions.h): the terms of one component,
/// `terms`, lose every variable of `vars` that is not in `shared`, each by `∀_x`
/// of the union of the terms holding it. The variables left are returned.
template <NodeType node>
block retire_variables(trefs& terms, const block& vars, const block& shared) {
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	// A union of few terms is small and cheaper built whole: one variable at a
	// time costs a union and a cofactor pair each.
	constexpr size_t few_terms = 8;
	if (terms.size() < few_terms) return vars;
	block left = vars, todo = without<node>(vars, shared);
	while (!todo.empty() && terms.size() > 1) {
		// The variable in the fewest terms, the innermost of those.
		size_t best = 0, fewest = terms.size() + 1;
		for (size_t i = 0; i < todo.size(); ++i) {
			const auto n = static_cast<size_t>(std::ranges::count_if(
				terms, [x = todo[i]](tref t) {
					return free_in<node>(t, x); }));
			if (n <= fewest) best = i, fewest = n;
		}
		const tref x = todo[best];
		todo.erase(todo.begin() + static_cast<std::ptrdiff_t>(best));
		trefs rest;
		typename tbdd::refs with_x;
		for (tref t : terms) {
			if (free_in<node>(t, x))
				with_x.push_back(tbdd::build_bdd(t));
			else rest.push_back(t);
		}
		tref u = thandle::convert_to_tau_node_or_term(
			thandle(tbdd::bdd_or_many(std::move(with_x))),
			find_ba_type<node>(terms.front()));
		if (const cof_entry e = cof<node>(u, x); e.usable) {
			u = e.p;
			std::erase_if(left, [x](tref v) {
				return tree<node>::subtree_equals(v, x); });
		}
		rest.push_back(u);
		terms = std::move(rest);
	}
	// A union can lose a variable no one retired.
	std::erase_if(left, [&terms](tref x) {
		return std::ranges::none_of(terms, [x](tref t) {
			return free_in<node>(t, x); }); });
	return left;
}

template <NodeType node>
squeeze_result<node> squeeze_with(const trefs& conjuncts, const block& X,
	ctx<node>* c)
{
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	squeeze_result<node> r;
	// STEP 1 — the zero form, conjunct by conjunct, the positives and the
	// negatives read off in the clause's order. An atom that folds to `T`
	// says nothing and is dropped; one that folds to `F` decides the
	// clause, and nothing after it is computed. A tree whose literal folds
	// can collapse to a conjunction: its members are conjuncts of their
	// own, or step 2 would read none of them.
	r.conjuncts.reserve(conjuncts.size());
	trefs positives;
	for (tref m : conjuncts) {
		// No BA polynomial in X: neither a positive nor a negative.
		if (is_accepted_linear<node>(m, X)) {
			r.conjuncts.push_back(m);
			continue;
		}
		for (tref n : get_cnf_wff_clauses<node>(zero_form<node>(m)))
		{
			if (tau::get(n).equals_T()) continue;
			if (tau::get(n).equals_F()) {
				squeeze_result<node> decided;
				decided.decided_false = true;
				return decided;
			}
			DBG(assert(!is_negative_tree<node>(m)
				|| is_negated_equation<node>(n)
				|| is_negative_tree<node>(n));)
			r.conjuncts.push_back(n);
			if (is_child<node>(n, tau::bf_eq))
				positives.push_back(n);
			else if (is_negated_equation<node>(n)
				|| is_negative_tree<node>(n))
				r.negatives.push_back(n);
		}
	}
	// STEP 2 — the positives squeezed per component.
	// A union takes its terms' type id, so a one-term union is that term's
	// own node.
	std::vector<part<node>> ps = parts<node>(positives, X);
	// The block variables a conjunct that is no positive holds.
	block shared;
	if (c && !c->keep_functional) for (tref m : r.conjuncts)
		if (!is_child<node>(m, tau::bf_eq)
			|| is_linear_arithmetic<node>(m))
				for (tref x : fv_intersect<node>(m, X))
					if (!subtree_vec_contains<node>(shared, x))
						shared.push_back(x);
	// Per value type, its components' unions: `f`'s operands.
	// Only SUBSUME_NEGATIVES reads across components in a method.
	// A single flat disjunction can still compare its own literals.
	const bool need_union = !c || r.negatives.size() > 1
		|| (!r.negatives.empty() && is_flat_tree<node>(r.negatives.front()));
	std::vector<std::pair<ba_type_id, typename tbdd::refs>> fs;
	r.comps.reserve(ps.size());
	for (part<node>& p : ps) {
		trefs terms;
		terms.reserve(p.conjuncts.size());
		for (tref a : p.conjuncts)
			terms.push_back(term_of<node>(a, regime::backed));
		const ba_type_id type = find_ba_type<node>(terms.front());
		if (c && !c->keep_functional)
			p.vars = retire_variables<node>(terms, p.vars, shared);
		typename tbdd::refs part_terms;
		part_terms.reserve(terms.size());
		for (tref t : terms) {
			DBG(assert(type == find_ba_type<node>(t));)
			part_terms.push_back(tbdd::build_bdd(t));
		}
		const auto F = tbdd::bdd_or_many(std::move(part_terms));
		r.comps.push_back(component<node>{
			thandle::convert_to_tau_node_or_term(thandle(F), type),
			std::move(p.vars) });
		if (!need_union || (c && pack_type_is_atomless<node>(type))) continue;
		auto it = std::ranges::find(fs, type,
			&std::pair<ba_type_id, typename tbdd::refs>::first);
		if (it == fs.end())
			it = fs.emplace(fs.end(), type, typename tbdd::refs{});
		it->second.push_back(F);
	}
	// Per type, `f = ⋃_k F_k` over pairwise disjoint `X_k`.
	r.f.reserve(fs.size());
	for (auto& [type, Fs] : fs)
		r.f.push_back(thandle::convert_to_tau_node_or_term(
			thandle(tbdd::bdd_or_many(std::move(Fs))), type));
	return r;
}

} // namespace conditions_detail

// --- the freeze -------------------------------------------------------------------

template <NodeType node, typename Opaque>
freeze_result<node> freeze_opaque_components(const trefs& conjuncts,
	const block& X, Opaque&& opaque)
{
	// Every conjunct touches `X` (§7 method contract), so the grouping is
	// total and each conjunct lands in exactly one part.
	parts_partition<node> p = partition_parts<node>(conjuncts, X,
		std::forward<Opaque>(opaque));
	if (p.hit.empty())
		return freeze_result<node>{ _T<node>(), std::move(p.rest),
			std::move(p.rest_vars) };
	// RE-WRAPPED, never decided (invariant 3). The BDD-backed terms inside
	// stay as they are; phase 5's spelling reaches them under the binder.
	return freeze_result<node>{
		rewrap<node>(simplified_and_join<node>(p.hit), p.hit_vars),
		std::move(p.rest), std::move(p.rest_vars) };
}

template <NodeType node, typename Eliminate, typename Opaque>
freeze_result<node> freeze_opaque_components(Eliminate&& eliminate,
	const trefs& conjuncts, const block& X, Opaque&& opaque)
{
	parts_partition<node> p = partition_parts<node>(conjuncts, X, opaque);
	freeze_result<node> r{ _T<node>(), std::move(p.rest),
		std::move(p.rest_vars) };
	if (p.hit.empty()) return r;
	trefs body = p.hit;
	block bound = p.hit_vars;
	block seen = bound;
	for (tref m : p.hit) if (opaque(m)) std::erase_if(seen, [m](tref x) {
		return free_in<node>(m, x); });
	if (!seen.empty()) {
		trefs A, rest;
		for (tref m : p.hit)
			(fv_meets<node>(m, seen) ? A : rest).push_back(m);
		const tref e = eliminate(A, seen);
		// Nothing of `seen` free or bound: the visible part is gone.
		bool gone = true;
		auto binds = [&gone, &seen](tref m) {
			if (is_child_quantifier<node>(m)
				&& subtree_vec_contains<node>(seen,
					binder_var<node>(m))) gone = false;
			return gone;
		};
		auto up = [](tref) {};
		pre_order<node>(e).search_unique(binds, while_is_formula<node>,
			up);
		if (gone) {
			rest.push_back(e);
			body = std::move(rest);
			bound = without<node>(bound, seen);
		}
	}
	const tref f = simplified_and_join<node>(body);
	r.frozen = rewrap<node>(f, fv_intersect<node>(f, bound));
	return r;
}

// --- the squeeze ------------------------------------------------------------------

template <NodeType node>
squeeze_result<node> squeeze(const trefs& conjuncts, const block& X) {
	return conditions_detail::squeeze_with<node>(conjuncts, X, nullptr);
}

template <NodeType node>
squeeze_result<node> squeeze(const trefs& conjuncts, const block& X,
	ctx<node>& c)
{
	return conditions_detail::squeeze_with<node>(conjuncts, X, &c);
}

// --- the three conditions ---------------------------------------------------------

template <NodeType node>
tref positive_condition(const std::vector<component<node>>& comps, ctx<node>& c)
{
	// One discharged atom per component, into one join: an empty `comps`
	// leaves the empty ∧-join, which is `T`, and a component with no common
	// zero decides `F` before the next one is discharged (invariant 7).
	join_builder<node, true> acc;
	for (const component<node>& k : comps)
		if (acc.insert(discharge<node>(k.F, false, k.vars, c))) break;
	return acc.result();
}

template <NodeType node>
tref negative_condition(tref g, const std::vector<component<node>>& comps,
	const block& X, ctx<node>& c)
{
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	DBG(assert(g != nullptr);)
	// `∃_X f′·g = (∀_X f)′ ≠ 0` under `pos`, whatever `X` is. The node
	// test's rebuild is the `g` of the two cases below.
	const node_answer o1 = node_test<node>(g, node_question::one);
	if (o1.is(node_question::one)) return _T<node>();
	g = o1.term;
	// `K`, by the cached free-variable sets alone: `X_k ∩ FV(g) ≠ ∅`.
	typename tbdd::refs FK;
	subtree_unordered_set<node> vars;
	for (const component<node>& k : comps) {
		if (!fv_meets<node>(g, k.vars)) continue;
		FK.push_back(tbdd::build_bdd(k.F));
		for (tref x : k.vars) vars.insert(x);
	}
	const block Xg = fv_intersect<node>(g, X);
	// No component touches `g`: every factor of the product is 1 under
	// `pos`, so `g` is discharged on its own. An `X`-free `g` lands here
	// with an empty `X_g` and emits `¬(g = 0)` itself — under §1's term
	// representation a BDD-backed `g` is canonical over its variables, so
	// "independent of `X`" IS `FV(g) ∩ X = ∅`.
	if (FK.empty()) return discharge<node>(g, true, Xg, c);
	for (tref x : Xg) vars.insert(x);
	block vs;
	for (tref x : X)
		if (vars.contains(x)) vs.push_back(tau::trim_right_sibling(x));
	const auto h = tbdd::bdd_and(tbdd::bdd_not(tbdd::bdd_or_many(
		std::move(FK))), tbdd::build_bdd(g));
	return discharge<node>(thandle::convert_to_tau_node_or_term(thandle(h),
		find_ba_type<node>(g)), true, vs, c);
}

template <NodeType node>
tref tree_condition(tref t, const std::vector<component<node>>& comps,
	const block& X, ctx<node>& c)
{
	using tau = tree<node>;
	DBG(assert(is_negative_tree<node>(t));)
	// Nothing is rewritten on the way down: the walk is there for its
	// post-order callback, which sees every node over its finished
	// children.
	auto down = [](tref n) { return n; };
	auto up = [&comps, &X, &c](tref n) -> tref {
		if (is_child<node>(n, tau::wff_or))
			return simplified_or_join<node>(trefs{ n });
		if (is_child<node>(n, tau::wff_and))
			return simplified_and_join<node>(members<node>(n));
		if (!is_negated_equation<node>(n)) return n;
		return negative_condition<node>(
			term_of<node>(n, regime::backed), comps, X, c);
	};
	// The memo is the walk's own, local to this call, which is what makes
	// it exact: `comps` and `X` are fixed here and nowhere else. `up`
	// answers by the node alone, so the memo holds ITS result and a
	// repeated subtree is handed that result without being entered again.
	// The descent stops at the terms.
	return pre_order<node>(t).apply_unique_pure(down,
		while_is_formula<node>, up);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__CONDITIONS_TMPL_H__
