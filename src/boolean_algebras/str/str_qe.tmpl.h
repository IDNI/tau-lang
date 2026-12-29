// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file str_qe.tmpl.h
 * @brief Quantifier elimination for equality over infinitely many strings.
 */

#ifndef __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_QE_TMPL_H__
#define __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_QE_TMPL_H__

#include <algorithm>
#include <optional>
#include <utility>

#include "tau_tree.h"

namespace idni::tau_lang {

/// The conjuncts of @p fm, @p fm itself when it is no conjunction.
template <NodeType node>
void str_conjuncts(tref fm, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.is(tau::wff) && t.has_child() && t[0].is(tau::wff_and)) {
		str_conjuncts<node>(t[0].first(), out);
		str_conjuncts<node>(t[0].second(), out);
	} else out.push_back(fm);
}

/**
 * @brief The existential elimination of one variable of the type.
 *
 * An atom of the body with the variable x is `x = t` or `x != t`, with t a
 * term without x. With T the set of the t of the equalities,
 *
 *     ex x phi  ==  phi[*]  \/  \/_{t in T} phi[t]
 *
 * where phi[*] reads every `x = t` as false and every `x != t` as true: a
 * witness either equals a term of T, or makes no equality true and can be
 * exchanged for a string that differs from every term, of which there are
 * always some. Where phi falls with an atom (operand_way), `x != t` counts as
 * `x = t` and the other way round, and where it may do both, each counts as
 * both. So the elimination never fails for want of a string, no binder is
 * left standing, and the result has the terms of the body only.
 *
 * A conjunct `x = t` decides the witness, and t alone is tried.
 */
template <NodeType node>
struct str_elimination {
	using tau = tree<node>;
	const tref var;

	/// The atom @p n as (whether it is an equality, t); nullopt when it is
	/// no comparison of x alone on one side.
	std::optional<std::pair<bool, tref>> atom(tref n) const {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()
			|| !(t[0].is(tau::bf_eq) || t[0].is(tau::bf_neq)))
				return std::nullopt;
		tref l = t[0].first(), r = t[0].second();
		if (contains<node>(r, var)) std::swap(l, r);
		const auto& x = tau::get(l);
		if (contains<node>(r, var) || !x.is(tau::bf) || !x.has_child()
			|| !tau::subtree_equals(x.first(), var)) return std::nullopt;
		return std::pair{ t[0].is(tau::bf_eq), r };
	}
	/// Whether @p n is `x = x` or `x != x`, and which.
	std::optional<bool> reflexive(tref n) const {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()
			|| !(t[0].is(tau::bf_eq) || t[0].is(tau::bf_neq))
			|| !tau::subtree_equals(t[0].first(), t[0].second()))
				return std::nullopt;
		return t[0].is(tau::bf_eq);
	}
	/// Collects T from @p n; false when x occurs in @p n outside an atom.
	/// @p way: 1 where the body grows with @p n, -1 where it falls, 0 for either.
	bool scan(tref n, trefs& terms, int way = 1) const {
		if (!contains<node>(n, var)) return true;
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) return false;
		const auto& c = t[0];
		if (const size_t op = c.value.nt; is_connective(op)) {
			for (size_t i = 0, end = c.children_size(); i < end; ++i)
				if (!scan(c.child(i), terms, way * operand_way(op, i)))
					return false;
			return true;
		}
		if (reflexive(n)) return true;
		const auto a = atom(n);
		if (!a) return false;
		if ((way == 0 || a->first == (way > 0))
			&& std::ranges::none_of(terms, [&](tref u) {
			return tau::subtree_equals(u, a->second); }))
				terms.push_back(a->second);
		return true;
	}

	static tref truth(bool b) { return b ? tau::_T() : tau::_F(); }
	/// phi[t] for the body @p n that `scan` accepted, or phi[*] when @p t is
	/// null.
	tref at(tref n, tref t) const {
		if (!contains<node>(n, var)) return n;
		const auto& c = tau::get(n)[0];
		const size_t op = c.value.nt;
		if (!is_connective(op)) {
			if (const auto r = reflexive(n)) return truth(*r);
			const auto a = atom(n);
			if (!t) return truth(!a->first);
			return a->first ? tau::build_bf_eq(t, a->second)
				: tau::build_bf_neq(t, a->second);
		}
		return connective_value(op, formula_algebra<node>{},
			[&](size_t i) { return at(c.child(i), t); });
	}

	/// A formula without x equivalent to `ex x body`; nullptr when x occurs
	/// under a binder or a temporal operator, whose terms read other scopes
	/// or steps.
	tref eliminate(tref body) const {
		trefs all, keep, mine, terms;
		str_conjuncts<node>(body, all);
		for (tref c : all)
			(contains<node>(c, var) ? mine : keep).push_back(c);
		for (tref c : mine) if (!scan(c, terms)) return nullptr;
		auto phi = [&](tref t) {
			trefs out;
			for (tref c : mine) out.push_back(at(c, t));
			return tau::build_wff_and(out);
		};
		for (tref c : mine)
			if (const auto a = atom(c); a && a->first) {
				keep.push_back(phi(a->second));
				return tau::build_wff_and(keep);
			}
		if (!mine.empty()) {
			trefs cases{ phi(nullptr) };
			for (tref t : terms) {
				if (tau::get(cases.back()).equals_T()) break;
				cases.push_back(phi(t));
			}
			keep.push_back(tau::build_wff_or(cases));
		}
		return keep.empty() ? tau::_T() : tau::build_wff_and(keep);
	}
};

/**
 * @brief `ex var body` without the quantifier, or `ex var psi` or
 * `all var psi` when @p body is that quantifier itself. A quantifier of
 * another variable at the top of @p body is one of its conjuncts.
 * @return The formula; nullptr when the body reads @p var under a binder or a
 * temporal operator.
 */
template <NodeType node>
tref str_eliminate(tref var, tref body) {
	using tau = tree<node>;
	using elimination = str_elimination<node>;
	const elimination e{ var };
	const auto& t = tau::get(body);
	const bool ex = t.has_child() && t[0].is(tau::wff_ex);
	const bool all = t.has_child() && t[0].is(tau::wff_all);
	if (!(ex || all) || !tau::subtree_equals(t[0].first(), var))
		return e.eliminate(body);
	if (ex) return e.eliminate(t[0].second());
	tref r = e.eliminate(formula_algebra<node>::neg(t[0].second()));
	return r ? formula_algebra<node>::neg(r) : nullptr;
}

/// The truth of the quantified formula str_eliminate reads when it holds, or
/// fails, for every value of the other variables; nullopt otherwise.
template <NodeType node>
std::optional<bool> str_decide(tref var, tref body) {
	tref r = str_eliminate<node>(var, body);
	if (!r) return std::nullopt;
	const auto& t = tree<node>::get(r);
	if (t.equals_T()) return true;
	if (t.equals_F()) return false;
	return std::nullopt;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__BOOLEAN_ALGEBRAS__STR__STR_QE_TMPL_H__
