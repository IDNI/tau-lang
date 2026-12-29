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
#include <unordered_map>
#include <utility>

#include "../normalisers/corners.h"

namespace idni::tau_lang::anti_prenexing {

namespace element_detail {

/// At every point outside bad the coordinates solve all the equations.
template <typename B>
struct model {
	typename B::ref bad;
	typename B::refs values;
};

template <NodeType node>
struct unknowns {
	using B = tau_term_bdd<node>;
	using ref = typename B::ref;
	using handle = term_handle<node>;
	const block& X;
	const ba_type_id type;
	subtree_unordered_map<node, size_t> index{};

	tref term(ref r) const {
		return handle::convert_to_tau_node_or_term(handle(r), type);
	}

	block support(ref r) const {
		block vars;
		for (tref v : handle::get_free_tau_vars(r.b))
			if (index.contains(v)) vars.push_back(v);
		return vars;
	}

	// Noncanonical leaves can hide a zero. Only a proof licenses the cover.
	bool covered(ref rest) const {
		return rest == B::F || node_test<node>(term(rest), node_question::zero)
			.is(node_question::zero);
	}
};

/// A pointwise demand g beside the equations. If g′ = 0 leaves the
/// method's domain, take the cofactors of the whole demand instead.
template <NodeType node>
model<tau_term_bdd<node>> demand(typename tau_term_bdd<node>::ref h, const block& X) {
	using B = tau_term_bdd<node>;
	typename B::refs low;
	for (tref x : X) {
		low.push_back(B::bdd_cofactor(h, x, false));
		h = B::bdd_or(low.back(), B::bdd_cofactor(h, x, true));
	}
	typename B::subs_t by;
	for (size_t i = X.size(); i-- > 0; ) {
		low[i] = B::bdd_not(B::bdd_compose(low[i], by));
		by.emplace_back(X[i], low[i]);
	}
	return { B::bdd_not(h), std::move(low) };
}

template <NodeType node, typename Method>
std::optional<element_solution> solve(const trefs& clause, const block& X,
	Method method)
{
	using tau = tree<node>;
	using B = tau_term_bdd<node>;
	using ref = typename B::ref;
	if (X.empty()) return {};
	const ba_type_id type = tau::get(X.front()).get_ba_type();
	if (!has_corners<node>(type)) return {};
	unknowns<node> u{ X, type };
	for (tref x : X)
		if (!tau::get(x).is(tau::variable) || tau::get(x).get_ba_type() != type
			|| !u.index.emplace(x, u.index.size()).second) return {};
	const competing_detail::counter<node> count{ X, type, pack_modular_width<node>(type) };
	// A visible join at zero can be read one summand at a time, before
	// its joint diagram exists. The join can also fit when a summand fails.
	trefs parts;
	for (tref m : clause) {
		if (is_child<node>(m, tau::bf_eq)) {
			const auto& eq = tau::get(m)[0];
			const tref l = eq.first(), r = eq.second();
			const tref t = tau::get(l).equals_0() ? r : tau::get(r).equals_0() ? l : nullptr;
			if (t && is_child<node>(t, tau::bf_or)
				&& find_ba_type<node>(m) == type && fv_meets<node>(m, X)) {
				for (tref p : get_dnf_bf_clauses<node>(t))
					parts.push_back(build_bf_eq_0<node>(p));
				continue;
			}
		}
		parts.push_back(m);
	}
	typename B::refs fs, gs;
	auto outside = count.read(parts, fs, gs);
	auto s = outside ? method(u, fs) : std::nullopt;
	if (!s && parts.size() != clause.size()) {
		fs.clear();
		gs.clear();
		outside = count.read(clause, fs, gs);
		if (outside) s = method(u, fs);
	}
	if (!s) return {};
	tref out = tau::build_wff_and(*outside, build_bf_eq_0<node>(u.term(s->bad)));

	// On one atom all demands must hold at the same point.
	if (gs.size() > 1 && (count.width == 1 || pack_type_is_two_element<node>(type)))
		gs = { B::bdd_and_many(std::move(gs)) };
	if (gs.size() > 1 && !pack_type_is_atomless<node>(type)) {
		const ref f = B::bdd_or_many(fs);
		const auto alone = count.independent(f, gs, true);
		if (!alone) return {};
		if (gs.size() > 1)
			return element_solution{ count.project(out, f, gs, *alone), {},
				!*alone };
	}
	for (ref g : gs) {
		fs.push_back(B::bdd_not(g));
		auto more = method(u, fs);
		if (!more) {
			const ref h = B::bdd_not(B::bdd_or_many(fs));
			if (gs.size() == 1) more = demand<node>(h, X);
			else {
				trefs xs = X;
				more = model<B>{ B::bdd_not(B::bdd_ex(h, xs)), {} };
			}
		}
		fs.pop_back();
		const ref where = B::bdd_not(more->bad);
		out = tau::build_wff_and(out, tau::build_wff_neg(build_bf_eq_0<node>(u.term(where))));
		if (gs.size() == 1) for (size_t i = 0; i < X.size(); ++i)
			s->values[i] = B::bdd_ite(where, more->values[i], s->values[i]);
	}
	trefs witness;
	if (gs.size() <= 1) for (ref v : s->values) witness.push_back(u.term(v));
	return element_solution{ out, std::move(witness) };
}

} // namespace element_detail

template <NodeType node>
std::optional<element_solution> solve_horn(const trefs& clause, const block& X, bool dual) {
	using B = tau_term_bdd<node>;
	using ref = typename B::ref;
	using model = element_detail::model<B>;
	auto least = [dual](const element_detail::unknowns<node>& u,
		const typename B::refs& fs) -> std::optional<model>
	{
		// Largest increasing minorant. At a block level the lower
		// branch must also hold throughout the upper branch.
		std::unordered_map<ref, ref> memo;
		auto increasing = [&](auto& self, ref f) -> ref {
			if (B::leaf(f)) return f;
			if (auto it = memo.find(f); it != memo.end()) return it->second;
			const tref x = B::get_var(f);
			ref lo = self(self, B::child(f, false)), hi = self(self, B::child(f, true));
			if (u.index.contains(x)) {
				if (dual) hi = B::bdd_and(hi, lo);
				else lo = B::bdd_and(lo, hi);
			}
			return memo.emplace(f, B::add(x, hi, lo)).first->second;
		};
		const size_t n = u.X.size();
		struct rule { ref body; size_t head; block vars; };
		std::vector<rule> rules;
		std::vector<std::vector<size_t>> uses(n);
		std::vector<size_t> todo, next;
		typename B::refs denials;
		for (ref f : fs) {
			const ref d = increasing(increasing, f);
			if (d != B::F) denials.push_back(d);
			ref rest = B::bdd_and(f, B::bdd_not(d));
			for (tref x : u.support(f)) {
				if (rest == B::F) break;
				const ref p = increasing(increasing, B::bdd_cofactor(f, x, dual));
				if (p == B::F) continue;
				const ref bit = B::from_bit(x);
				const ref part = B::bdd_and(p, dual ? bit : B::bdd_not(bit));
				const ref left = B::bdd_and(rest, B::bdd_not(part));
				if (left == rest) continue;
				const size_t r = rules.size();
				todo.push_back(r);
				rules.push_back({ p, u.index.at(x), u.support(p) });
				for (tref y : rules.back().vars) uses[u.index.at(y)].push_back(r);
				rest = left;
			}
			if (!u.covered(rest)) return {};
		}

		model s{ B::F, typename B::refs(n, dual ? B::T : B::F) };
		auto value = [&](ref f, const block& vars) {
			typename B::subs_t by;
			for (tref x : vars) by.emplace_back(x, s.values[u.index.at(x)]);
			return B::bdd_compose(f, std::move(by));
		};
		// At a point each coordinate can change only once. The bound
		// holds even when equal leaves have different spellings.
		std::vector<size_t> queued(rules.size()), changed(n);
		for (size_t wave = 1; wave <= n && !todo.empty(); ++wave) {
			for (size_t r : todo) {
				const auto& [body, head, vars] = rules[r];
				ref& x = s.values[head];
				const ref p = value(body, vars);
				const ref v = dual ? B::bdd_and(x, B::bdd_not(p)) : B::bdd_or(x, p);
				if (v == x) continue;
				x = v;
				if (changed[head] == wave) continue;
				changed[head] = wave;
				for (size_t j : uses[head]) if (queued[j] != wave) {
					next.push_back(j);
					queued[j] = wave;
				}
			}
			todo.swap(next);
			next.clear();
		}
		for (ref d : denials) s.bad = B::bdd_or(s.bad, value(d, u.support(d)));
		return s;
	};
	return element_detail::solve<node>(clause, X, least);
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
	const auto f = tbdd::bdd_or_many(std::move(fs));
	if (f == tbdd::F || !at_most_one_unmet<node>(f, gs, p.vars, type))
		return std::nullopt;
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
