// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file evaluate.tmpl.h
 * @brief Template implementations for evaluate.h. evaluate.h says what each
 * function means; the comments here say how it is built.
 *
 * The keys come from the path sweep's `formula_literal_key` and
 * `for_each_derived_key`, the RANGEs from its `range_source_of`, `tighter`,
 * `range_crosses` and `range_lookup`
 * (heuristics/syntactic_path_simplification.h), the literal test from
 * `is_literal` (dag.h), and the walk is one `pre_order::visit`.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_TMPL_H__
#include "evaluate.h"

#include <algorithm>
#include <cassert>

namespace idni::tau_lang::anti_prenexing {

namespace evaluate_detail {

/// Kleene ∧ (`conj`) or ∨ of two three-valued truths, nullopt being open.
inline std::optional<bool> kleene(bool conj, std::optional<bool> a,
	std::optional<bool> b)
{
	if (a == !conj || b == !conj) return !conj;
	if (a && b) return conj;
	return std::nullopt;
}

/// The value of a node `EVALUATES` does not enter.
template <NodeType node>
std::optional<bool> leaf_value(tref n, const key_env<node>& env) {
	const tree<node>& t = tree<node>::get(n);
	if (t.equals_T()) return true;
	if (t.equals_F()) return false;
	if (!is_literal<node>(n)) return std::nullopt;
	const canon_t k = formula_literal_key<node>(n);
	std::optional<bool> v = env.value(k.key);
	if (!v) v = env.range_value(k.key);
	if (!v) return std::nullopt;
	return *v != k.flipped;
}

} // namespace evaluate_detail

template <NodeType node>
std::optional<bool> key_env<node>::value(tref key) const {
	for (const auto& [k, v] : binds)
		if (tree<node>::subtree_equals(k, key)) return v;
	return std::nullopt;
}

template <NodeType node>
std::optional<bool> key_env<node>::range_value(tref key) const {
	if (ranges.empty()) return std::nullopt;
	return range_lookup<node>(key, [this](tref term)
		-> std::optional<term_range<const order_bound*>>
	{
		for (const auto& [t, r] : ranges)
			if (tree<node>::subtree_equals(t, term))
				return term_range<const order_bound*>{ r.type, r.words,
					r.upper ? &*r.upper : nullptr,
					r.lower ? &*r.lower : nullptr };
		return std::nullopt;
	});
}

template <NodeType node>
bool key_env<node>::answers(tref handle) const {
	using tau = tree<node>;
	if (!tau::get(handle).is(tau::bf)) return value(handle).has_value();
	return std::ranges::any_of(term_handles, [handle](tref t) {
		return tau::subtree_equals(t, handle); });
}

template <NodeType node>
bool key_env<node>::bind(tref key, bool v) {
	using tau = tree<node>;
	if (const std::optional<bool> old = value(key)) {
		if (*old != v) both_ways = true;
		return false;
	}
	binds.emplace_back(key, v);
	std::optional<range_source> s = range_source_of<node>(key, v);
	// A key that sets a RANGE has its term as its HANDLE.
	const tref h = s ? s->term : formula_literal_handle<node>(key);
	if (tau::get(h).is(tau::bf) && !answers(h)) term_handles.push_back(h);
	if (!s) return true;
	auto it = std::ranges::find_if(ranges, [&s](const auto& tr) {
		return tau::subtree_equals(tr.first, s->term); });
	if (it == ranges.end()) it = ranges.insert(it, { s->term,
		{ s->type, s->words, std::nullopt, std::nullopt } });
	auto& r = it->second;
	std::optional<order_bound>& side = s->upper ? r.upper : r.lower;
	if (side && !tighter<node>(r.type, s->upper, s->bound, *side))
		return true;
	side = std::move(s->bound);
	if (r.upper && r.lower
		&& range_crosses<node>(r.type, *r.upper, *r.lower))
			both_ways = true;
	return true;
}

template <NodeType node>
key_env<node> env_of(tref c) {
	DBG(assert(!is_child<node>(c, tree<node>::wff_and));)
	key_env<node> env;
	for (const tref l : members<node>(c)) {
		DBG(assert(is_literal<node>(l));)
		const canon_t k = formula_literal_key<node>(l);
		// A key bound already had its derivations bound with it.
		if (env.bind(k.key, k.flipped))
			for_each_derived_key<node>(k.key, k.flipped,
				[&env](tref dk, bool v) {
					env.bind(dk, v);
					return env.both_ways;
				});
		if (env.both_ways) return env;
	}
	return env;
}

template <NodeType node>
bool evaluates_true(tref d, const key_env<node>& env) {
	using tau = tree<node>;
	using namespace evaluate_detail;
	// The open ∧/∨ operator nodes, innermost at the back, each with its fold
	// so far: a node's children finish before it, so a finished value folds
	// into the back, which is its parent, or into `root` when none is open.
	struct open_join { tref at; bool conj; std::optional<bool> v; };
	std::vector<open_join> open;
	std::optional<bool> root, closed;
	auto fold = [&](std::optional<bool> v, [[maybe_unused]] tref parent) {
		DBG(assert(parent == (open.empty() ? nullptr : open.back().at));)
		if (open.empty()) root = v;
		else open.back().v = kleene(open.back().conj, open.back().v, v);
	};
	auto visitor = [&](tref n, tref parent) {
		const tau& t = tau::get(n);
		if (!t.is(tau::wff)) {
			DBG(assert(t.is(tau::wff_and) || t.is(tau::wff_or));)
			const bool conj = t.is(tau::wff_and);
			open.push_back({ n, conj, conj });
			return true;
		}
		// A sibling decided the join already: the rest is not read.
		if (!open.empty() && open.back().v == !open.back().conj)
			return false;
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or))
			return true;
		fold(leaf_value<node>(n, env), parent);
		return false;
	};
	// Called on the nodes the visitor entered: an operator node closes its
	// fold, and the `wff` wrapping it passes the value on.
	auto up = [&](tref n, tref parent) {
		if (!tau::get(n).is(tau::wff)) {
			closed = open.back().v;
			open.pop_back();
		} else fold(closed, parent);
	};
	pre_order<node>(d).visit(visitor, idni::all, up);
	return root == true;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_TMPL_H__
