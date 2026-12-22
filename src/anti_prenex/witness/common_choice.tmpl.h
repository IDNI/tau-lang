// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file common_choice.tmpl.h
 * @brief Template implementations for common_choice.h, which states the rule
 * and proves it; the comments here say how it is built.
 *
 * The pieces come from the files below: `cof` and `discharge`
 * (shared/cofactors.h) for the cofactors and the images, `node_test` and
 * `is_pure_equation` (foundations/terms.h), the member view and the free-
 * variable tests (foundations/dag.h) and the result joins
 * (normalisers/joins.h).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__WITNESS__COMMON_CHOICE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__WITNESS__COMMON_CHOICE_TMPL_H__
#include "common_choice.h"

#include <utility>

namespace idni::tau_lang::anti_prenexing {

namespace common_choice_detail {

/// What a subtree's literals want of `x`, on the free region alone: 1 and 0,
/// the positives' and the negatives' apart, as only the first ones compete
/// where `∃` distributes over negatives.
template <NodeType node>
struct wants {
	using tbdd = tau_term_bdd<node>;
	using ref = typename tbdd::ref;
	ref pos1 = tbdd::F, pos0 = tbdd::F, neg1 = tbdd::F, neg0 = tbdd::F;
};

/// The test of the rule on one variable: `f`'s cofactors, then one walk.
template <NodeType node>
struct chooser {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	using ref = typename tbdd::ref;

	const tref x;
	const block& X;
	const bool distributes;
	const size_t type;
	/// The free region `r = f₀′f₁′`.
	ref r = tbdd::T;
	/// Per ∧/∨ node, its wants: a shared subtree is read once.
	subtree_unordered_map<node, wants<node>> seen;

	/// `a·b = 0`? The product is derived, so its node test's sweep is
	/// dropped.
	bool apart(ref a, ref b) const {
		const ref m = tbdd::bdd_and(a, b);
		return m == tbdd::F || node_test<node>(
			thandle::convert_to_tau_node_or_term(thandle(m), type),
			node_question::zero).is(node_question::zero);
	}

	/// The cofactors at `x` of the literal's term; nothing when the rule
	/// does not read it.
	std::optional<std::pair<ref, ref>> cofactors(tref lit) const {
		if (!is_pure_equation<node>(lit, &X)) return {};
		const tref h = term_of<node>(lit, regime::backed);
		if (find_ba_type<node>(h) != type) return {};
		// The ring sum of the two sides may have lost `x`.
		if (!free_in<node>(h, x))
			return std::pair{ tbdd::F, tbdd::F };
		const cof_entry e = cof<node>(h, x);
		if (!e.usable) return {};
		return std::pair{ tbdd::build_bdd(e.f0), tbdd::build_bdd(e.f1) };
	}

	/// Does `b` compete with what the members before it, `a`, want?
	bool compete(const wants<node>& a, const wants<node>& b) const {
		return !apart(a.pos1, b.pos0) || !apart(a.pos0, b.pos1)
			|| !apart(a.pos1, b.neg0) || !apart(a.pos0, b.neg1)
			|| !apart(a.neg1, b.pos0) || !apart(a.neg0, b.pos1)
			|| (!distributes && (!apart(a.neg1, b.neg0)
				|| !apart(a.neg0, b.neg1)));
	}

	/// The wants under a conjunction or a disjunction of @p ms; nothing
	/// when a literal is not read or two conjuncts compete.
	std::optional<wants<node>> of_members(const trefs& ms, bool conj) {
		wants<node> a;
		for (tref m : ms) {
			if (!free_in<node>(m, x)) continue;
			const std::optional<wants<node>> b = of(m);
			if (!b || (conj && compete(a, *b))) return {};
			a.pos1 = tbdd::bdd_or(a.pos1, b->pos1);
			a.pos0 = tbdd::bdd_or(a.pos0, b->pos0);
			a.neg1 = tbdd::bdd_or(a.neg1, b->neg1);
			a.neg0 = tbdd::bdd_or(a.neg0, b->neg0);
		}
		return a;
	}

	std::optional<wants<node>> of(tref n) {
		const bool conj = is_child<node>(n, tau::wff_and);
		if (conj || is_child<node>(n, tau::wff_or)) {
			if (const auto it = seen.find(n); it != seen.end())
				return it->second;
			const std::optional<wants<node>> w =
				of_members(members<node>(n), conj);
			if (w) seen.emplace(n, *w);
			return w;
		}
		const bool negative = is_negated_equation<node>(n);
		if (!negative && !is_child<node>(n, tau::bf_eq)) return {};
		const auto h = cofactors(n);
		if (!h) return {};
		const ref up = tbdd::bdd_and(r,
			tbdd::bdd_and(h->second, tbdd::bdd_not(h->first)));
		const ref down = tbdd::bdd_and(r,
			tbdd::bdd_and(h->first, tbdd::bdd_not(h->second)));
		return negative
			? wants<node>{ tbdd::F, tbdd::F, up, down }
			: wants<node>{ down, up, tbdd::F, tbdd::F };
	}
};

} // namespace common_choice_detail

template <NodeType node>
std::optional<tref> try_common_choice(tref x, tref psi, const block& X,
	bool distributes, ctx<node>& c)
{
	using namespace common_choice_detail;
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	x = tau::trim_right_sibling(x);
	chooser<node> ch{ x, X, distributes, find_ba_type<node>(x), tbdd::T,
		{} };
	// `f`, the top-level equations holding `x`; `ψ`, what else holds it.
	trefs out, rest;
	typename tbdd::refs fs, f0s, f1s;
	for (tref m : get_cnf_wff_clauses<node>(psi)) {
		if (!free_in<node>(m, x)) { out.push_back(m); continue; }
		if (!is_child<node>(m, tau::bf_eq)) {
			rest.push_back(m);
			continue;
		}
		const auto f = ch.cofactors(m);
		if (!f) return {};
		fs.push_back(tbdd::build_bdd(term_of<node>(m, regime::backed)));
		f0s.push_back(f->first), f1s.push_back(f->second);
	}
	// The free region is built only for a rest that reads it.
	if (!rest.empty() && !fs.empty())
		ch.r = tbdd::bdd_not(tbdd::bdd_or(
			tbdd::bdd_or_many(std::move(f0s)),
			tbdd::bdd_or_many(std::move(f1s))));
	if (!ch.of_members(rest, true)) return {};
	// THE IMAGES. `f` is united whole here alone, when the rule applies.
	const typename tbdd::ref f = tbdd::bdd_or_many(std::move(fs));
	const block bx{ x };
	auto image = [&](typename tbdd::ref h, bool negative) {
		return discharge<node>(thandle::convert_to_tau_node_or_term(
			thandle(h), ch.type), negative, bx, c);
	};
	if (f != tbdd::F) out.push_back(image(f, false));
	// Each literal's image on the way down, the junctions re-joined on the
	// way up, so that a literal that decided folds. An `x`-free subtree is
	// not entered and comes back verbatim.
	auto down = [&](tref n) -> tref {
		if (!tau::get(n).is(tau::wff) || is_child<node>(n, tau::wff_and)
			|| is_child<node>(n, tau::wff_or)) return n;
		const auto h = tbdd::build_bdd(term_of<node>(n, regime::backed));
		return is_negated_equation<node>(n)
			? image(tbdd::bdd_and(tbdd::bdd_not(f), h), true)
			: image(tbdd::bdd_or(f, h), false);
	};
	auto enter = [x](tref n) {
		const tau& t = tau::get(n);
		if (t.is(tau::wff)) return free_in<node>(n, x);
		return t.is(tau::wff_and) || t.is(tau::wff_or);
	};
	auto up = [](tref n) -> tref {
		if (is_child<node>(n, tau::wff_and))
			return simplified_and_join<node>(members<node>(n));
		if (is_child<node>(n, tau::wff_or))
			return simplified_or_join<node>(trefs{ n });
		return n;
	};
	for (tref m : rest)
		out.push_back(pre_order<node>(m).apply_unique_pure(down, enter,
			up));
	return simplified_and_join<node>(out);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__WITNESS__COMMON_CHOICE_TMPL_H__
