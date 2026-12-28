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
bool already_met(typename tau_term_bdd<node>::ref f,
	typename tau_term_bdd<node>::ref g, ba_type_id type)
{
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	const auto h = tbdd::bdd_or(f, g);
	if (h == tbdd::T || h == tbdd::F) return h == tbdd::T;
	return node_test<node>(thandle::convert_to_tau_node_or_term(
		thandle(h), type), node_question::nonzero).is(node_question::nonzero);
}

/// Wᵢ = ∀_X(f ∪ gᵢ) can vanish for some parameters. Two rows can both
/// need a choice only where Wᵢ ∪ Wⱼ = 0. Each pair can use a different bit.
template <NodeType node>
bool at_most_one_unmet(typename tau_term_bdd<node>::ref f,
	const typename tau_term_bdd<node>::refs& gs, const block& X, ba_type_id type)
{
	using tbdd = tau_term_bdd<node>;
	if (gs.size() <= 1) return true;
	if (f == tbdd::F) return false;
	typename tbdd::refs prior;
	for (const auto g : gs) {
		const auto w = tbdd::bdd_all(tbdd::bdd_or(f, g), X);
		// Unconditionally met rows have already gone.
		if (w == tbdd::F) return false;
		for (const auto v : prior)
			if (!already_met<node>(v, w, type)) return false;
		prior.push_back(w);
	}
	return true;
}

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
	auto condition = [&](tref n) {
		return negative_condition<node>(term_of<node>(n, regime::backed),
			comps, p.vars, c);
	};
	if (others.size() == 1 && !is_accepted_linear<node>(others[0], p.vars)) {
		const tref n = others[0];
		if (is_negated_equation<node>(n)) return condition(n);
		if (is_flat_tree<node>(n)) return tree_condition<node>(n, comps, p.vars, c);
	}
	if (auto r = eliminate_uncontested<node>(p.conjuncts, p.vars, c)) return r;
	if (others.size() < 2 || comps.empty() || p.vars.empty()
		|| others.size() == p.conjuncts.size()) return std::nullopt;
	using tbdd = tau_term_bdd<node>;
	const auto type = find_ba_type<node>(p.vars.front());
	typename tbdd::refs fs, gs;
	for (const auto& k : comps)
		if (find_ba_type<node>(k.F) == type && fv_meets<node>(k.F, p.vars))
			fs.push_back(terms_detail::bdd_of<node>(k.F));
	if (fs.empty()) return std::nullopt;
	for (tref n : others) {
		if (!is_negated_equation<node>(n) || is_accepted_linear<node>(n, p.vars))
			return std::nullopt;
		const tref g = term_of<node>(n, regime::backed);
		if (find_ba_type<node>(g) != type) return std::nullopt;
		gs.push_back(terms_detail::bdd_of<node>(g));
	}
	if (!at_most_one_unmet<node>(tbdd::bdd_or_many(std::move(fs)), gs,
		p.vars, type)) return std::nullopt;
	join_builder<node, true> neg;
	for (tref n : others)
		if (neg.insert(condition(n))) break;
	return neg.result();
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
