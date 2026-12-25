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

/// Binds the KEY @p k of a literal to the value that makes the literal
/// equal to @p holds, and the keys derived from it.
template <NodeType node>
void bind_literal(key_env<node>& env, const canon_t& k, bool holds) {
	const bool v = holds != k.flipped;
	// A key bound already had its derivations bound with it.
	if (env.bind(k.key, v, true))
		for_each_derived_key<node>(k.key, v, [&env](tref dk, bool dv) {
			// The derived `b < a` would set the non-strict twin of the
			// bound its key just set, never tighter than that bound.
			env.bind(dk, dv, !is_child<node>(dk, tree<node>::bf_lt));
			return env.both_ways;
		});
}

} // namespace evaluate_detail

template <NodeType node>
const std::pair<tref, bool>* key_env<node>::find_bind(tref key) const {
	if (wide) {
		const auto it = wide->bind_pos.find(key);
		return it == wide->bind_pos.end() ? nullptr : &binds[it->second];
	}
	for (const auto& b : binds)
		if (tree<node>::subtree_equals(b.first, key)) return &b;
	return nullptr;
}

template <NodeType node>
std::optional<size_t> key_env<node>::range_at(tref term) const {
	if (wide) {
		const auto it = wide->range_pos.find(term);
		if (it == wide->range_pos.end()) return std::nullopt;
		return it->second;
	}
	for (size_t i = 0; i < ranges.size(); ++i)
		if (tree<node>::subtree_equals(ranges[i].first, term)) return i;
	return std::nullopt;
}

template <NodeType node>
void key_env<node>::sync() {
	if (!wide) {
		if (binds.size() <= scan_max) return;
		wide.emplace();
	}
	lookup& w = *wide;
	for (; w.binds_seen < binds.size(); ++w.binds_seen)
		w.bind_pos.emplace(binds[w.binds_seen].first, w.binds_seen);
	for (; w.handles_seen < handles.size(); ++w.handles_seen)
		w.handle_set.insert(handles[w.handles_seen]);
	for (; w.ranges_seen < ranges.size(); ++w.ranges_seen)
		w.range_pos.emplace(ranges[w.ranges_seen].first, w.ranges_seen);
}

template <NodeType node>
std::optional<bool> key_env<node>::value(tref key) const {
	if (const auto* b = find_bind(key)) return b->second;
	return std::nullopt;
}

template <NodeType node>
std::optional<bool> key_env<node>::range_value(tref key) const {
	if (ranges.empty()) return std::nullopt;
	return range_lookup<node>(key, false, [this](tref term)
		-> std::optional<term_range<const order_bound*>>
	{
		const std::optional<size_t> i = range_at(term);
		if (!i) return std::nullopt;
		const auto& r = ranges[*i].second;
		return term_range<const order_bound*>{ r.type, r.words,
			r.upper ? &*r.upper : nullptr, r.lower ? &*r.lower : nullptr };
	});
}

template <NodeType node>
bool key_env<node>::answers(tref handle) const {
	if (wide) return wide->handle_set.contains(handle);
	return std::ranges::any_of(handles, [handle](tref h) {
		return tree<node>::subtree_equals(h, handle); });
}

template <NodeType node>
bool key_env<node>::bind(tref key, bool v, bool ranged) {
	if (const auto* b = find_bind(key)) {
		if (b->second != v) both_ways = true;
		return false;
	}
	binds.emplace_back(key, v);
	tref h = nullptr;
	std::optional<range_source> s = range_source_of<node>(key,
		ranged ? std::optional<bool>(v) : std::nullopt, false, &h);
	if (!answers(h)) handles.push_back(h);
	if (s) {
		const std::optional<size_t> i = range_at(s->term);
		auto& r = i ? ranges[*i].second : ranges.emplace_back(s->term,
			term_range<std::optional<order_bound>>{ s->type, s->words,
				std::nullopt, std::nullopt }).second;
		std::optional<order_bound>& side = s->upper ? r.upper : r.lower;
		if (!side || tighter<node>(r.type, s->upper, s->bound, *side)) {
			side = std::move(s->bound);
			if (r.upper && r.lower
				&& range_crosses<node>(r.type, *r.upper, *r.lower))
					both_ways = true;
		}
	}
	sync();
	return true;
}

template <NodeType node>
key_env<node> env_of(tref c) {
	DBG(assert(!is_child<node>(c, tree<node>::wff_and));)
	key_env<node> env;
	for (const tref l : members<node>(c)) {
		DBG(assert(is_literal<node>(l));)
		evaluate_detail::bind_literal<node>(env,
			formula_literal_key<node>(l), false);
		if (env.both_ways) return env;
	}
	return env;
}

template <NodeType node, std::ranges::input_range Keys>
key_env<node> env_plus_of(Keys&& keys) {
	key_env<node> env;
	for (const canon_t& k : keys) {
		evaluate_detail::bind_literal<node>(env, k, true);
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

template <NodeType node>
bool literal_conjuncts_entail(tref e, tref d) {
	if (formula_size<node>(d) > guard_size_max) return false;
	return memoised<node, table::entail_memo>({ e, d }, [&] {
		const key_env<node> env = env_plus_of<node>(
			get_cnf_wff_clauses<node>(e)
			| std::views::filter(is_literal<node>)
			| std::views::transform(formula_literal_key<node>));
		return env.both_ways || evaluates_true<node>(d, env);
	});
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__NORMALISERS__EVALUATE_TMPL_H__
