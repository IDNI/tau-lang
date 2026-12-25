// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file horn.tmpl.h
 * @brief Template implementations for horn.h. The conditions are
 * conditions.h's, the parts parts.h's, the rule for several negatives
 * common_choice.h's.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__HORN_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__HORN_TMPL_H__
#include "horn.h"

#include <algorithm>
#include <utility>

namespace idni::tau_lang::anti_prenexing {

template <NodeType node>
std::optional<tref> eliminate_uncontested(const trefs& conjuncts, const block& X,
	ctx<node>& c)
{
	if (conjuncts.empty()) return std::nullopt;
	// A single literal can be projected in one step even with free
	// applications at its leaves. No bound variable may hide there.
	if (conjuncts.size() == 1) {
		const tref lit = conjuncts.front();
		const auto& a = tree<node>::get(atom_of<node>(lit));
		// Two plain sides have no decision variable to project.
		if (a.child_is(tree<node>::bf_eq)
			&& (term_handle<node>::is_bdd_backed(a[0].first())
				|| term_handle<node>::is_bdd_backed(a[0].second()))
			&& !atomless_opaque<node>(lit, X))
			return discharge<node>(term_of<node>(lit, regime::backed),
				is_negated_equation<node>(lit), X, c);
	}
	tref clause = simplified_and_join<node>(conjuncts);
	block left = X;
	// One pass, each variable tried on what the ones before it left; the
	// rest starts afresh once, not once a variable.
	for (tref x : X)
		if (const std::optional<tref> r =
			try_common_choice<node>(x, clause, left, false, c))
				clause = *r, left = without<node>(left, { x });
	if (left.size() == X.size()) return std::nullopt;
	return left.empty() ? clause : eliminate_block<node>(clause, left, c);
}

template <NodeType node>
std::optional<tref> horn_part(const part<node>& p,
	const std::vector<component<node>>& comps, ctx<node>& c)
{
	// The conjuncts that are no pure positive. A unit or a LINEAR conjunct
	// does not factor, so beside one a lone negative is no tier-1 clause.
	trefs others;
	for (tref m : p.conjuncts)
		if (!is_child<node>(m, tree<node>::bf_eq)
			|| is_accepted_linear<node>(m, p.vars))
				others.push_back(m);
	if (others.size() == 1 && !is_accepted_linear<node>(others[0], p.vars)) {
		const tref n = others[0];
		if (is_negated_equation<node>(n))
			return negative_condition<node>(
				term_of<node>(n, regime::backed), comps, p.vars, c);
		if (is_negative_tree<node>(n) && is_flat_tree<node>(n))
			return tree_condition<node>(n, comps, p.vars, c);
	}
	return eliminate_uncontested<node>(p.conjuncts, p.vars, c);
}

template <NodeType node>
std::optional<tref> horn_parts(const trefs& conjuncts, const block& X,
	const std::vector<component<node>>& comps, ctx<node>& c)
{
	using tau = tree<node>;
	const std::vector<part<node>> ps = parts<node>(conjuncts, X);
	join_builder<node, true> acc;
	trefs rest;
	bool answered = false;
	for (const part<node>& p : ps) {
		// A part of positives alone is its own `pos`.
		if (std::ranges::all_of(p.conjuncts, [&p](tref m) {
			return is_child<node>(m, tau::bf_eq)
				&& !is_accepted_linear<node>(m, p.vars); })) continue;
		const std::optional<tref> r = horn_part<node>(p, comps, c);
		if (!r) rest.insert(rest.end(), p.conjuncts.begin(),
			p.conjuncts.end());
		else if (answered = true; acc.insert(*r)) return _F<node>();
	}
	if (!answered) return std::nullopt;
	if (!rest.empty()) {
		const block Xr = fv_intersect<node>(
			simplified_and_join<node>(rest), X);
		acc.insert(Xr.empty() ? simplified_and_join<node>(rest)
			: eliminate_pure_finite_clause<node>(rest, Xr, c));
	}
	return acc.result();
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__HORN_TMPL_H__
