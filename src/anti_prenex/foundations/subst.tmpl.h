// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file subst.tmpl.h
 * @brief Template implementations for subst.h. Included by subst.h. subst.h
 * says what each function means; the comments here say how it is built.
 *
 * `[atm ↦ T/F]` IS the library's `rewriter::replace_if`: content match, the
 * `atoms` guard as its descent predicate, hooked rebuild. It needs no walk of
 * its own, because its replacement is a CONSTANT and the hooks fold it out of
 * a chain in place.
 *
 * `[x ← t]` IS the library's `tree<node>::substitute`, which is where the
 * compose, the capture rules and the rename-apart live. What is added here is
 * the key — the variable's `bf` term — the hook, and the atoms and chains
 * named for it.
 *
 * SPINE nodes — a `wff` wrapping the same connective as its parent operator
 * node, on either nesting side — get no `atoms_memo` row, the rule
 * `get_free_vars` follows as well: a chain of k members has k spine nodes,
 * each with a set of size O(k). A spine node met later STANDALONE is a root
 * and does get its row, which is why the fill uses `visit` with row-based
 * pruning rather than `visit_unique`. `[atm ↦ T/F]` recognises a spine node
 * by the ABSENCE of a row, since the guard's fill gave every other wrapper in
 * the reach one.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__SUBST_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__SUBST_TMPL_H__
#include "subst.h"

#include <algorithm>
#include <optional>

#include "ctx.h"

namespace idni::tau_lang::anti_prenexing {

namespace subst_detail {

/// The operator nodes `[atm ↦ T/F]` and `atoms` descend through: the two
/// connectives and the negation, their common REACH (§4; units, references
/// and temporal operators are opaque).
template <NodeType node>
bool reach_structural(tref n) {
	using tau = tree<node>;
	const auto& t = tau::get(n);
	return t.is(tau::wff_and) || t.is(tau::wff_or) || t.is(tau::wff_neg);
}

/// `[atm ↦ T/F]`'s descent. A wrapper with a row is entered iff `holds`
/// finds a target in its vocabulary — one lookup, never a walk (§10). A
/// wrapper WITHOUT a row is a spine node of the chain being walked (the fill
/// gave every other wrapper in the reach one) and is entered
/// unconditionally. Below a wrapper only the reach is entered: ∧, ∨ and ¬
/// (§4). A unit, a reference and a temporal operator have the empty
/// vocabulary and stop at their wrapper.
template <NodeType node, typename Holds>
auto vocabulary_reach(const Holds& holds) {
	return [&holds](tref m) -> bool {
		if (!tree<node>::get(m).is(tree<node>::wff))
			return reach_structural<node>(m);
		const tref_set* row = find<node, table::atoms_memo>(m);
		return row == nullptr || holds(row->items);
	};
}

/// Whether the atom @p s spells the KEY @p k of an equation of the
/// single-atom type @p type (§1), and if so whether it reads as the
/// complement of the literal @p k was taken from.
template <NodeType node>
std::optional<bool> key_spelling(tref s, const canon_t& k, size_t type) {
	if (!is_child<node>(s, tree<node>::bf_eq)
		|| find_ba_type<node>(s) != type) return std::nullopt;
	const canon_t ks = literal_key<node>(s);
	if (!tree<node>::subtree_equals(ks.key, k.key)) return std::nullopt;
	return ks.flipped != k.flipped;
}

} // namespace subst_detail

namespace detail {

/// The argument hook of every variable substitution in the module (§1,
/// invariant 6): a reference argument the substitution changed is
/// re-simplified once, in the PLAIN regime — an argument is the inside of a
/// leaf, never BDD-backed, whatever the regime around it. One
/// `std::function`, built once.
template <NodeType node>
const typename tree<node>::argument_hook& resimplify_argument() {
	static const typename tree<node>::argument_hook hook =
		[](tref a) { return simplify_term<node>(a); };
	return hook;
}

/// The hook of `φ[x ← t]` in the regime of its atoms, and the `hook_target`
/// naming the nodes it is handed.
template <NodeType node>
struct subst_var_hooks {
	typename tree<node>::argument_hook resimplify;
	typename tree<node>::hook_target named;
};

/// @p condition is set when a rewritten atom became a CONDITION (§3), a formula
/// where a literal stood.
template <NodeType node>
subst_var_hooks<node> resimplify_rewritten(regime rg, bool& condition) {
	using tau = tree<node>;
	auto is_chain = [](tref n) {
		const tau& u = tau::get(n);
		return u.child_is(tau::bf_fall) || u.child_is(tau::bf_fex);
	};
	// One hook for every kind the library hands it: a rewritten atom is a
	// `wff`, a reference argument and a chain are `bf` terms. A chain goes
	// through the constructor, which folds a piece the rewrite closed; the
	// hook cannot tell a chain that IS an argument, so a chain is
	// re-simplified as an argument first.
	return {
		[rg, is_chain, &condition](tref n) {
			if (tau::get(n).is(tau::wff)) {
				const tref a = simplify_atom<node>(n, rg);
				condition = condition || !(is_literal<node>(a)
					|| tau::get(a).equals_T()
					|| tau::get(a).equals_F());
				return a;
			}
			const tref s = resimplify_argument<node>()(n);
			if (!is_chain(s)) return s;
			const auto [q, body] = strip_chain<node>(s);
			return tau_term_bdd<node>::build_functional_quantifiers(q, body);
		},
		[is_chain](tref n) { return is_atomic_fm<node>(n) || is_chain(n); }
	};
}

} // namespace detail

// --- φ[atm ↦ T/F] ------------------------------------------------------------------

template <NodeType node>
tref subst_atom(tref phi, tref atm, bool value) {
	using tau = tree<node>;
	using namespace subst_detail;
	DBG(assert(phi != nullptr && atm != nullptr);)
	DBG(assert(is_atomic_fm<node>(atm));)
	DBG(assert(tau::get(phi).is(tau::wff));)
	// The atom row's first query fills `atoms_memo` for every non-spine
	// wrapper in the reach below `phi`, so every later guard is a lookup.
	const size_t type = single_atom_equation_type<node>(atm);
	if (type == 0) {
		if (!has_atom<node>(phi, atm)) return phi;
		const tref cst = value ? tau::_T() : tau::_F();
		auto holds = [atm](const trefs& row) {
			return std::binary_search(row.begin(), row.end(), atm,
				tau::subtree_less);
		};
		auto reach = vocabulary_reach<node>(holds);
		// `replace_if`: an occurrence becomes the constant, nothing below
		// it is entered, and every changed parent is rebuilt through the
		// hooked constructor, which folds the constant out of a chain or
		// collapses the chain, and folds `¬T`/`¬F`. A shared subtree is
		// rewritten once (the traversal's cache).
		return rewriter::replace_if<node>(phi, atm, cst, reach);
	}
	// Every spelling of `atm`'s key the vocabulary holds, each with the
	// constant its parity gives: the census counted them all as one atom.
	const canon_t k = literal_key<node>(atm);
	subtree_map<node, tref> changes;
	for (tref s : atoms<node>(phi))
		if (const std::optional<bool> flip = key_spelling<node>(s, k, type))
			changes.emplace(s, value != *flip ? tau::_T() : tau::_F());
	if (changes.empty()) return phi;
	auto holds = [&changes](const trefs& row) {
		return std::ranges::any_of(changes, [&row](const auto& c) {
			return std::binary_search(row.begin(), row.end(), c.first,
				tau::subtree_less); });
	};
	auto reach = vocabulary_reach<node>(holds);
	return rewriter::replace_if<node>(phi, changes, reach);
}

// --- atoms_memo ----------------------------------------------------------------------

template <NodeType node>
const trefs& atoms(tref n) {
	using tau = tree<node>;
	using namespace subst_detail;
	DBG(assert(n != nullptr && tau::get(n).is(tau::wff));)
	if (const tref_set* row = find<node, table::atoms_memo>(n); row)
		return row->items;
	// Post-order fill over the reach: a wrapper's row is computed in `up`
	// from its children's rows — a chain top from its full member view, which
	// never names a spine node — and stored at once. A spine node gets no
	// row, the queried root always does, and a wrapper that has a row already
	// is not entered.
	auto descend = [](tref m) -> bool {
		if (tau::get(m).is(tau::wff))
			return find<node, table::atoms_memo>(m) == nullptr;
		return reach_structural<node>(m);
	};
	auto visitor = [](tref) { return true; };
	auto up = [](tref m, tref parent) {
		const tau& tm = tau::get(m);
		if (!tm.is(tau::wff) || is_spine<node>(m, parent)) return;
		if (find<node, table::atoms_memo>(m)) return;
		trefs items;
		if (is_atomic_fm<node>(m)) items.push_back(tau::trim_right_sibling(m));
		else if (is_child<node>(m, tau::wff_and) || is_child<node>(m, tau::wff_or)) {
			// Every member is a non-spine wrapper of the reach, filled
			// before its chain top.
			subtree_set<node> merged;
			for (tref mm : members<node>(m)) {
				const tref_set* row = find<node, table::atoms_memo>(mm);
				DBG(assert(row != nullptr);)
				if (row) merged.insert(row->items.begin(), row->items.end());
			}
			items.assign(merged.begin(), merged.end());
		} else if (tm.child_is(tau::wff_neg)) {
			const tref_set* row =
				find<node, table::atoms_memo>(tau::trim2(m));
			DBG(assert(row != nullptr);)
			if (row) items = row->items;
		}
		// A binder, a reference, a temporal operator, a constant, anything
		// else: opaque, with the empty vocabulary (§4).
		store<node, table::atoms_memo>(m, tref_set{ std::move(items) });
	};
	pre_order<node>(n).visit(visitor, descend, up);
	const tref_set* row = find<node, table::atoms_memo>(n);
	DBG(assert(row != nullptr);)
	return row->items;
}

template <NodeType node>
bool has_atom(tref n, tref atm) {
	using namespace subst_detail;
	const size_t type = single_atom_equation_type<node>(atm);
	if (type == 0) {
		const trefs& as = atoms<node>(n);
		return std::binary_search(as.begin(), as.end(), atm,
			tree<node>::subtree_less);
	}
	const canon_t k = literal_key<node>(atm);
	return std::ranges::any_of(atoms<node>(n), [&k, type](tref s) {
		return key_spelling<node>(s, k, type).has_value(); });
}

// --- φ[x ← t] ------------------------------------------------------------------------

template <NodeType node>
tref subst_var(tref phi, tref x, tref t, regime rg) {
	using tau = tree<node>;
	bool condition = false;
	const auto h = detail::resimplify_rewritten<node>(rg, condition);
	// The rewrite happens inside `phi`, so a right sibling it carries as a
	// chain member is not part of it.
	const tref res = tau::get(tau::trim_right_sibling(phi))
		.substitute(tau::get(tau::bf, x), t, h.resimplify, {}, h.named);
	// The `¬` of a literal may stand over the condition now.
	return condition ? to_canonically_factored_nnf<node>(res) : res;
}

template <NodeType node>
tref subst_var(tref phi, const subtree_map<node, tref>& by_var, regime rg) {
	using tau = tree<node>;
	subtree_map<node, tref> changes;
	for (const auto& [x, t] : by_var) changes.emplace(tau::get(tau::bf, x), t);
	bool condition = false;
	const auto h = detail::resimplify_rewritten<node>(rg, condition);
	const tref res = tau::get(tau::trim_right_sibling(phi))
		.substitute(changes, h.resimplify, {}, h.named);
	// The `¬` of a literal may stand over the condition now.
	return condition ? to_canonically_factored_nnf<node>(res) : res;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__FOUNDATIONS__SUBST_TMPL_H__
