// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file block.tmpl.h
 * @brief Template implementations for block.h. block.h says what each
 * procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: `union_find_with_sets`
 * (src/union_find_with_sets.h) for the partition, `members`
 * (foundations/dag.h) with `is_atomic_fm` and `while_is_formula`
 * (src/tau_tree.h) for the per-conjunct walks that feed it, and
 * `holds_anywhere` (foundations/terms.h) with `is_non_boolean_term`
 * (src/tau_tree.h) for the arithmetic atoms the same walks record,
 * `ctx::for_component` (ctx.h) for a component's setup, `push_block`
 * (push/push_block.h) for the push itself, `formula_size`, `fv_meets`,
 * `fv_intersect` and `members` (foundations/dag.h) with
 * `simplified_and_join` (normalisers/joins.h) and `rewrap`
 * (foundations/prims.h) for the size acceptance, and
 * `canonically_factored_neg` with `holds_fused_operator` (normalisers/nnf.h)
 * for the dualisation. The unate deletion reads `cof` (shared/cofactors.h)
 * and `node_test` (foundations/terms.h), asks `pack_term_is_domain_element`
 * (ba_pack_traits.h) of each end, and rewrites by `subst_var`
 * (foundations/subst.h) and `simplify` (normalisers/simplify.h).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__DRIVER__BLOCK_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__DRIVER__BLOCK_TMPL_H__
#include "block.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <optional>
#include <utility>

#include "../../union_find_with_sets.h"

namespace idni::tau_lang::anti_prenexing {

// --- the partition ----------------------------------------------------------------

template <NodeType node>
std::vector<block> connected_components(const block& X, tref body,
	subtree_unordered_set<node>* arithmetic)
{
	using tau = tree<node>;
	// The comparator picks the root of a merged class and is the content
	// order (§1), so the roots are content-derived; it is held BY
	// REFERENCE inside the union-find and outlives every call made on it.
	auto root_less = [](tref l, tref r) { return tau::subtree_less(l, r); };
	union_find_with_sets<decltype(root_less), node> uf(root_less);
	// Every block variable is a class from the start, so one that no atom
	// mentions comes back below as a singleton.
	for (tref x : X) uf.insert(x);
	auto unclassified = [arithmetic](const block& vs) {
		return arithmetic && std::ranges::any_of(vs,
			[arithmetic](tref v) { return !arithmetic->contains(v); });
	};
	// Per conjunct, the first variable of each type its atoms mention;
	// every later one of that type merges into it. The variables of one
	// atom merge whatever their types: a cast is the one way two types
	// meet in an atom.
	std::vector<std::pair<ba_type_id, tref>> first_of_type;
	// `while_is_formula` enters ∧, ∨, ¬, binder units and temporal
	// operators and stops at terms, so an atom under a nested binder
	// connects like any other. A reference is entered and holds no atom —
	// `is_atomic_fm` rejects it and its arguments are terms — so it merges
	// nothing without a special case. An atom has nothing below it to
	// find, hence the `false`.
	auto merge_atom = [&](tref n) {
		if (!is_atomic_fm<node>(n)) return true;
		// One intersection of cached sets per atom (§1), never a
		// descent.
		const block vs = fv_intersect<node>(n, X);
		for (tref v : vs) {
			uf.merge(vs.front(), v);
			const ba_type_id t = tau::get(v).get_ba_type();
			auto it = std::ranges::find(first_of_type, t,
				&std::pair<ba_type_id, tref>::first);
			if (it == first_of_type.end())
				first_of_type.emplace_back(t, v);
			else uf.merge(it->second, v);
		}
		if (unclassified(vs) && holds_anywhere<node>(n, [](tref m) {
			return is_non_boolean_term<node>(m); }))
				arithmetic->insert(vs.begin(), vs.end());
		return false;
	};
	auto up = [](tref) {};
	// One walk per conjunct, each with its own dedup, so a subtree two
	// conjuncts share connects inside both.
	const trefs cs = is_child<node>(body, tau::wff_and)
		? members<node>(body) : trefs{ body };
	for (tref c : cs) {
		// At most one variable and none left to classify: nothing to
		// merge or record, no walk. With two or more, a cast atom may
		// join them whatever their types, so only the walk tells.
		const block vs = fv_intersect<node>(c, X);
		if (vs.size() <= 1 && !unclassified(vs)) continue;
		first_of_type.clear();
		pre_order<node>(c).visit_unique(merge_atom,
			while_is_formula<node>, up);
	}
	// `X` in ITS OWN order, one `find` per variable: each variable is
	// appended to the component of its class, and a component opens on a
	// root seen first — so members and components both come out in `X`'s
	// order. The union-find's `get_set` hands a class over directly, but
	// in its ring's order, which would have to be sorted back into `X`'s.
	std::vector<block> ps;
	subtree_unordered_map<node, size_t> of_root;
	for (tref x : X) {
		auto [it, fresh] = of_root.try_emplace(uf.find(x), ps.size());
		if (fresh) ps.push_back(block{});
		// Trimmed, like `fv_intersect`'s own result: a block variable
		// read off a binder carries the body as its right sibling.
		ps[it->second].push_back(tau::trim_right_sibling(x));
	}
	return ps;
}

// --- the expansion order ----------------------------------------------------------

template <NodeType node>
block expansion_order(const block& P, tref body,
	const subtree_unordered_set<node>& arithmetic)
{
	using tau = tree<node>;
	const size_t n = P.size();
	if (n < 3) return P;
	// The scopes: the block variables of each disjunctive conjunct, of
	// every disjunct where the body is a disjunction. A conjunct without
	// one is a case of nothing, so it links no variables.
	subtree_unordered_map<node, size_t> index;
	for (size_t i = 0; i < n; ++i) index.emplace(P[i], i);
	std::vector<std::vector<bool>> linked(n, std::vector<bool>(n));
	size_t scopes = 0;
	const trefs clauses = is_child<node>(body, tau::wff_or)
		? members<node>(body) : trefs{ body };
	for (tref k : clauses) for (tref m : is_child<node>(k, tau::wff_and)
		? members<node>(k) : trefs{ k })
	{
		if (!is_child<node>(m, tau::wff_or)) continue;
		const block vs = fv_intersect<node>(m, P);
		if (vs.empty()) continue;
		++scopes;
		for (tref a : vs) for (tref b : vs) if (a != b)
			linked[index.at(a)][index.at(b)] = true;
	}
	if (scopes < 2) return P;
	// `open[i]`: the variables linked to `i` that have not retired.
	std::vector<size_t> open(n);
	for (size_t i = 0; i < n; ++i) open[i] = static_cast<size_t>(
		std::ranges::count(linked[i], true));
	std::vector<bool> retired(n);
	block out;
	for (size_t frontier = 0; out.size() < n; ) {
		std::optional<std::array<size_t, 5>> best;
		for (size_t i = 0; i < n; ++i) {
			if (retired[i]) continue;
			size_t left = frontier + (open[i] > 0), near_by = 0;
			for (size_t j = 0; j < n; ++j)
				if (retired[j] && linked[i][j])
					near_by = 1, left -= open[j] == 1;
			const std::array<size_t, 5> key{
				arithmetic.contains(P[i]), left, 1 - near_by,
				open[i], i };
			if (!best || key < *best) best = key;
		}
		const size_t i = best->back();
		frontier = (*best)[1];
		retired[i] = true;
		for (size_t j = 0; j < n; ++j) if (linked[i][j]) --open[j];
		out.push_back(P[i]);
	}
	return out;
}

// --- unate binders ---------------------------------------------------------------

template <NodeType node>
tref delete_unate_binders(tref body, const block& X) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using thandle = term_handle<node>;
	const block Y = fv_intersect<node>(body, X);
	if (Y.empty()) return body;
	// Per variable of `Y`, the closures some literal breaks: one that is
	// not x-LOW breaks the downward closure, one not x-HIGH the upward.
	enum : unsigned char { not_low = 1, not_high = 2, binate = 3 };
	subtree_unordered_map<node, unsigned char> broken;
	for (tref y : Y) broken.emplace(y, 0);
	// `f₀·f₁′` and `f₁·f₀′` are derived, so their node tests' sweeps are
	// dropped.
	auto below = [](const auto& a, const auto& b, size_t type) {
		return node_test<node>(thandle::convert_to_tau_node_or_term(
			thandle(tbdd::bdd_and(a, tbdd::bdd_not(b))), type),
			node_question::zero).is(node_question::zero);
	};
	// `f` monotone in `y` makes `f = 0` y-LOW and `¬(f = 0)` y-HIGH;
	// antitone, the mirror.
	auto literal = [&](tref lit, bool negative) {
		const tref f = term_of<node>(lit, regime::backed);
		const size_t type = find_ba_type<node>(f);
		for (tref y : fv_intersect<node>(lit, Y)) {
			if (!free_in<node>(f, y)) continue;
			const cof_entry e = cof<node>(f, y);
			// The leaf hazard: `y` hidden in a leaf reads binate.
			if (!e.usable) { broken.at(y) = binate; continue; }
			const auto b0 = tbdd::build_bdd(e.f0);
			const auto b1 = tbdd::build_bdd(e.f1);
			const bool mono = below(b0, b1, type);
			const bool anti = below(b1, b0, type);
			if (!(negative ? anti : mono)) broken.at(y) |= not_low;
			if (!(negative ? mono : anti)) broken.at(y) |= not_high;
		}
	};
	// ONE walk through ∧ and ∨ to the literals; anything else mentioning
	// `Y` makes what it mentions binate. A spine node is entered unasked,
	// as it has no FV row of its own.
	auto visit = [&](tref m, tref parent) {
		const tau& t = tau::get(m);
		if (!t.is(tau::wff))
			return t.is(tau::wff_and) || t.is(tau::wff_or);
		if (!is_spine<node>(m, parent)
			&& !fv_meets<node>(m, Y)) return false;
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or))
			return true;
		if (t.child_is(tau::bf_eq)) literal(m, false);
		else if (is_negated_equation<node>(m)) literal(m, true);
		else for (tref y : fv_intersect<node>(m, Y))
			broken.at(y) = binate;
		return false;
	};
	auto all_nodes = [](tref) { return true; };
	auto up = [](tref) {};
	pre_order<node>(body).visit_unique(visit, all_nodes, up);
	// A variable no literal constrains is in both `L` and `H`; it takes 0.
	subtree_map<node, tref> by_var;
	for (tref y : Y) {
		const unsigned char b = broken.at(y);
		if (b == binate) continue;
		const size_t ba = find_ba_type<node>(y);
		const tref end = b & not_low ? _1<node>(ba) : _0<node>(ba);
		// The end witnesses `∃y` only as a value of `y`'s type: qlt's 0
		// and 1 are the order's ends, no points, so its `y` stays.
		if (pack_term_is_domain_element<node>(ba, end))
			by_var.emplace(y, end);
	}
	if (by_var.empty()) return body;
	return simplify<node>(subst_var<node>(body, by_var, regime::backed),
		regime::backed, X);
}

/// A block variable with no type has no row in §7's table, so the call is
/// the caller's mistake and not a routing bug.
inline constexpr failure untyped_block_failure{ code::missing_type_information,
	"anti-prenexing met a quantified variable with no type" };

// --- the ∃ push over the components -----------------------------------------------

template <NodeType node>
tref push_ex_block(tref body, const block& X,
	const keep_functional_fn<node>& kf)
{
	using tau = tree<node>;
	if (const type_set ts = types_of<node>(X);
		std::ranges::find(ts, untyped_type_id<node>()) != ts.end())
	{
		fail<node>(untyped_block_failure);
		return body;
	}
	body = delete_unate_binders<node>(body, X);
	// A variable the body does not mention binds nothing: no component is
	// set up for it, and the callback's node carries the narrowed block.
	// A time variable is no free variable, so its binder is dropped here.
	const block Xc = fv_intersect<node>(body, X);
	if (Xc.empty()) return body;
	subtree_unordered_set<node> arithmetic;
	for (const block& Q :
		connected_components<node>(Xc, body, &arithmetic))
	{
		const block P = expansion_order<node>(Q, body, arithmetic);
		// The callback, per component, on the ∃ wrap of the whole
		// narrowed block over the body AS IT STANDS — a scratch
		// node, never a memo key.
		const bool keep = kf(rewrap<node>(body, Xc));
		// `for_component` is §5's whole ctx setup: `prio` over `P` and
		// the knobs. The callback rides along for the chains
		// `DISCHARGE` emits.
		ctx<node> c = ctx<node>::for_component(P, keep, arithmetic);
		c.kf = kf;
		const tref prev = body;
		body = push_block<node>(body, P, c);
		// SIZE ACCEPTANCE: a result cheap to build and ruinous to
		// carry is discarded for its own input, re-wrapped (§5,
		// inv. 3). Both sizes are cached, so the comparison is O(1).
		if (formula_size<node>(body) > std::max(
			c.accept_growth * formula_size<node>(prev),
			c.accept_floor))
		{
			// `∃P(dep ∧ indep) = ∃P.dep ∧ indep`, the push's own
			// strip, so the reject withholds nothing a later
			// component could still push. The member view is
			// taken for an ∧-node alone — a formula that is an
			// ∨-node is ONE conjunct.
			const trefs ms = is_child<node>(prev, tau::wff_and)
				? members<node>(prev) : trefs{ prev };
			trefs dep, indep;
			for (tref m : ms)
				(fv_meets<node>(m, P) ? dep : indep)
					.push_back(m);
			const tref dj = simplified_and_join<node>(dep);
			indep.push_back(rewrap<node>(dj,
				fv_intersect<node>(dj, P)));
			body = simplified_and_join<node>(indep);
		}
		// The close does nothing to terms: every chain was decided at
		// its emission (§7 `DISCHARGE`), and the spelling waits for
		// phase 5 (§3 `FINISH_TERMS`).
	}
	return body;
}

// --- the run --------------------------------------------------------------------

template <NodeType node>
tref process_block(const run<node>& blk, const keep_functional_fn<node>& kf) {
	if (blk.kind != tau_term_bdd<node>::all)
		return push_ex_block<node>(blk.matrix, blk.vars, kf);
	const tref body = canonically_factored_neg<node>(blk.matrix);
	DBG(assert(!holds_fused_operator<node>(body));)
	const tref r = push_ex_block<node>(body, blk.vars, kf);
	const tref negated = canonically_factored_neg<node>(r);
	DBG(assert(!holds_fused_operator<node>(negated));)
	return negated;
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__DRIVER__BLOCK_TMPL_H__
