// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file dag.tmpl.h
 * @brief Template implementations for dag.h. Included by dag.h. dag.h says
 * what each function means; the comments here say how it is built.
 *
 * Everything is assembled from what the codebase already has: `get_free_vars`
 * for the free variables, `get_leaves` for the member view,
 * `subtree_vec_contains` for the membership scan, `build_wff_*` for the raw
 * constructors, the `is_child_*` family for the wrapper-form classification,
 * and `pre_order` — whose `up` callback is the post-order visit — for the two
 * walks that fill a table. The cached facets reach their tables through
 * ctx.h's `find` and `store` and never spell `#ifdef TAU_CACHE`.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__DAG_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__DAG_TMPL_H__

#include <algorithm>

#include "ctx.h"
#include "normal_forms.h"

namespace idni::tau_lang::anti_prenexing {

// --- size and free-variable intersections ---------------------------------------

namespace detail {

/// The OPERATOR nodes `formula_size` walks through: the two connectives, the
/// negation and the two binders, i.e. the ones whose formula children carry a
/// `|·|` of their own. Anything else below a wrapper — an atom's operator
/// node and its terms, `wff_ref`, the temporal operators, the constants, a
/// binder's variable — is opaque and is never entered, so the wrapper above
/// it counts 1. Wrappers themselves are decided before this is reached.
template <NodeType node>
bool size_structural(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff_and) || t.is(tau::wff_or) || t.is(tau::wff_neg)
		|| t.is(tau::wff_ex) || t.is(tau::wff_all);
}

/// A `wff` wrapper whose formula children count towards `|·|`: an ∧-node, an
/// ∨-node, a negation or a binder. Every other wrapper — an atom, a
/// reference, a temporal operator, a constant, and any shape this module does
/// not restructure — counts 1 on its own (§1, "opaque like an atom").
template <NodeType node>
bool size_has_formula_children(tref n) {
	using tau = tree<node>;
	return is_child<node>(n, tau::wff_and) || is_child<node>(n, tau::wff_or)
		|| is_child_quantifier<node>(n) || is_child<node>(n, tau::wff_neg);
}

} // namespace detail

template <NodeType node>
size_t formula_size(tref n) {
	if (n == nullptr) return 0;
	if (const size_t* cached = find<node, table::size_memo>(n); cached)
		return *cached;

	// Post-order fill: `up` runs on a node after its children, so a
	// wrapper's formula children are measured before its own entry is
	// computed. `local` holds this walk's results; a wrapper pruned
	// because an earlier query already measured it is read back from
	// `size_memo`, and anything opaque (a term, a variable) contributes
	// nothing. `local` is not a duplicate of the table for its own sake:
	// the walk has to reach the right answer without depending on a
	// lookup succeeding. The traversal is iterative, which a chain needs:
	// a spine is as deep as it is long.
	subtree_unordered_map<node, size_t> local;
	auto measured = [&local](tref m) -> size_t {
		if (auto it = local.find(m); it != local.end()) return it->second;
		if (const size_t* c = find<node, table::size_memo>(m); c)
			return *c;
		return 0;
	};
	auto down = [](tref) { return true; };
	auto descend = [](tref m) {
		// A wrapper is entered unless it is already measured; below it,
		// only the operator nodes that have formula children are.
		// Pruning here and not one level up is deliberate: a pruned node
		// gets no `up` call, and every wrapper needs one.
		if (tree<node>::get(m).is(tree<node>::wff))
			return find<node, table::size_memo>(m) == nullptr;
		return detail::size_structural<node>(m);
	};
	auto up = [&local, &measured](tref m) {
		using tau = tree<node>;
		const auto& t = tau::get(m);
		if (!t.is(tau::wff)) return;
		size_t sz = 1;
		if (detail::size_has_formula_children<node>(m))
			for (tref c : tau::get(t.first()).children())
				sz += measured(c);
		local.emplace(m, sz);
		store<node, table::size_memo>(m, sz);
	};
	pre_order<node>(n).visit_unique(down, descend, up);
	return measured(n);
}

template <NodeType node>
bool fv_meets(tref n, const block& X) {
	using tau = tree<node>;
	const trefs& vars = get_free_vars<node>(n);
	if (vars.empty()) return false;
	for (tref x : X)
		if (std::binary_search(vars.begin(), vars.end(), x,
			tau::subtree_less)) return true;
	return false;
}

template <NodeType node>
bool free_in(tref t, tref y) {
	const trefs& fv = get_free_vars<node>(t);
	return std::binary_search(fv.begin(), fv.end(), y,
		tree<node>::subtree_less);
}

template <NodeType node>
block fv_intersect(tref n, const block& X) {
	using tau = tree<node>;
	block out;
	{
		// `vars` points into `get_free_vars`' table, which a GC sweep
		// rebuilds, so nothing that can construct a node runs while it
		// is held: the trim below comes after.
		const trefs& vars = get_free_vars<node>(n);
		if (vars.empty()) return out;
		out.reserve(std::min(X.size(), vars.size()));
		for (tref x : X)
			if (std::binary_search(vars.begin(), vars.end(), x,
				tau::subtree_less)) out.push_back(x);
	}
	// A block variable read off a binder carries the body as its right
	// sibling; `get_free_vars` hands out trimmed refs, so trim to match.
	for (tref& x : out) x = tau::trim_right_sibling(x);
	return out;
}

template <NodeType node>
block without(const block& X, const block& ys) {
	using tau = tree<node>;
	// Two short lists, so a linear scan.
	block out = X;
	std::erase_if(out, [&ys](tref v) {
		return std::any_of(ys.begin(), ys.end(),
			[v](tref y) { return tau::subtree_equals(v, y); }); });
	return out;
}

template <NodeType node>
type_set types_of(const block& X) {
	type_set ts;
	for (tref x : X)
		if (const ba_type_id t = tree<node>::get(x).get_ba_type();
			std::ranges::find(ts, t) == ts.end()) ts.push_back(t);
	return ts;
}

// --- member view and raw canonical chains ---------------------------------------

template <NodeType node>
trefs members(tref n) {
	using tau = tree<node>;
	if (is_child<node>(n, tau::wff_and)) return get_leaves<node>(n, tau::wff_and);
	if (is_child<node>(n, tau::wff_or))  return get_leaves<node>(n, tau::wff_or);
	return trefs{ n };
}

template <NodeType node>
bool is_member(tref n, tref m) {
	// By CONTENT: a member that is not the last child of its operator node
	// carries a right sibling, so it is a different `tref` from the same
	// formula standing alone.
	return subtree_vec_contains<node>(members<node>(n), m);
}

template <NodeType node>
bool is_spine(tref n, tref parent) {
	using tau = tree<node>;
	if (!parent) return false;
	const auto& p = tau::get(parent);
	if (p.is(tau::wff_and)) return is_child<node>(n, tau::wff_and);
	if (p.is(tau::wff_or))  return is_child<node>(n, tau::wff_or);
	return false;
}

template <typename... Lists>
trefs concat(const Lists&... ls) {
	trefs out;
	out.reserve((ls.size() + ...));
	(out.insert(out.end(), ls.begin(), ls.end()), ...);
	return out;
}

namespace detail {

/// The shared body of `canonical_and` and `canonical_or`: sort in content
/// order, drop content-equal duplicates, fold left through the binary
/// builder. `neutral` is returned for an empty list.
template <NodeType node, typename Build>
tref canonical_chain(trefs& ms, Build&& build, tref neutral) {
	using tau = tree<node>;
	if (ms.empty()) return neutral;
	std::sort(ms.begin(), ms.end(), tau::subtree_less);
	ms.erase(std::unique(ms.begin(), ms.end(), [](tref a, tref b) {
		return tau::subtree_equals(a, b);
	}), ms.end());
	// A single member is returned as it stands, so a right sibling it
	// carries as somebody's operand has to go; from two members on, the
	// builder re-links every child anyway (`get_raw`).
	if (ms.size() == 1) return tau::trim_right_sibling(ms.front());
	tref result = ms.front();
	for (size_t i = 1; i < ms.size(); ++i) result = build(result, ms[i]);
	return result;
}

} // namespace detail

template <NodeType node>
tref canonical_and(trefs members) {
	DBG(assert(!members.empty());)
	return detail::canonical_chain<node>(members,
		[](tref l, tref r) { return build_wff_and<node>(l, r); },
		_T<node>());
}

template <NodeType node>
tref canonical_or(trefs members) {
	DBG(assert(!members.empty());)
	return detail::canonical_chain<node>(members,
		[](tref l, tref r) { return build_wff_or<node>(l, r); },
		_F<node>());
}

template <NodeType node>
tref complement_of(tref l) {
	using tau = tree<node>;
	if (is_child<node>(l, tau::wff_neg)) return tau::trim2(l);
	if (const tref c = single_atom_complement<node>(l)) return c;
	return build_wff_neg<node>(l);
}

// --- neg(φ) slot ----------------------------------------------------------------

template <NodeType node>
tref neg_of(tref n) {
	const tref* cached = find<node, table::neg_memo>(n);
	return cached ? *cached : nullptr;
}

template <NodeType node>
void set_neg(tref n, tref negated) {
	DBG(assert(n != nullptr && negated != nullptr);)
	store<node, table::neg_memo>(n, negated);
}

// --- classification (§1 literals and trees) -------------------------------------

template <NodeType node>
bool is_order_atom(tref n) {
	using tau = tree<node>;
	DBG(assert(!is_child<node>(n, tau::bf_lteq)
		|| !pack_type_has_arith_ops<node>(find_ba_type<node>(n)));)
	return is_child<node>(n, tau::bf_lt);
}

template <NodeType node>
bool is_negated_atom(tref n) {
	using tau = tree<node>;
	return is_child<node>(n, tau::wff_neg)
		&& is_atomic_fm<node>(tau::trim2(n));
}

template <NodeType node>
bool is_literal(tref n) {
	return is_atomic_fm<node>(n) || is_negated_atom<node>(n);
}

template <NodeType node>
bool is_negated_equation(tref n) {
	using tau = tree<node>;
	return is_child<node>(n, tau::wff_neg)
		&& is_child<node>(tau::trim2(n), tau::bf_eq);
}

template <NodeType node>
tref atom_of(tref literal) {
	return is_negated_atom<node>(literal) ? tree<node>::trim2(literal)
					     : literal;
}

template <NodeType node>
bool is_negative_tree(tref n) {
	using tau = tree<node>;
	if (!is_child<node>(n, tau::wff_or)) return false;
	if (const bool* cached = find<node, table::negative_tree_memo>(n);
		cached) return *cached;
	bool negative = true;
	// The walk stays on the mixed ∨/∧ skeleton: `skeleton` lets it enter a
	// wrapper and the two connective nodes and nothing else, so it stops
	// on top of every leaf, and `check` decides there. A leaf that is not
	// a negated equation returns false, which ends the search.
	auto check = [&negative](tref m) {
		if (!tau::get(m).is(tau::wff)) return true;
		if (is_child<node>(m, tau::wff_and) || is_child<node>(m, tau::wff_or))
			return true;
		if (is_negated_equation<node>(m)) return true;
		return negative = false;
	};
	auto skeleton = [](tref m) {
		const auto& t = tau::get(m);
		return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or);
	};
	auto up = [](tref) {};
	// `search_unique`: a sub-skeleton reachable twice is checked once. The
	// test is universal over the leaves, so skipping a repeat cannot change
	// the answer, and a shared negative sub-tree is not re-walked per
	// occurrence.
	pre_order<node>(n).search_unique(check, skeleton, up);
	store<node, table::negative_tree_memo>(n, negative);
	return negative;
}

template <NodeType node>
bool is_flat_tree(tref n) {
	if (!is_negative_tree<node>(n)) return false;
	for (tref m : members<node>(n))
		if (!is_literal<node>(m)) return false;
	return true;
}

// --- binder accessors -----------------------------------------------------------

template <NodeType node>
quantifier<node> binder_kind(tref n) {
	DBG(assert(is_child_quantifier<node>(n));)
	return is_child<node>(n, tree<node>::wff_ex) ? tau_term_bdd<node>::ex
		: tau_term_bdd<node>::all;
}

template <NodeType node>
tref binder_var(tref n) {
	DBG(assert(is_child_quantifier<node>(n));)
	return tree<node>::trim2(n);
}

template <NodeType node>
tref binder_body(tref n) {
	DBG(assert(is_child_quantifier<node>(n));)
	return tree<node>::get(n)[0].second();
}

template <NodeType node>
bool unit_skeleton(tref n) {
	using tau = tree<node>;
	const tau& t = tau::get(n);
	return t.is(tau::wff) || t.is(tau::wff_and) || t.is(tau::wff_or)
		|| t.is(tau::wff_neg);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__DAG_TMPL_H__
