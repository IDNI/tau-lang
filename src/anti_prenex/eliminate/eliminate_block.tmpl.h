// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file eliminate_block.tmpl.h
 * @brief Template implementations for eliminate_block.h. eliminate_block.h
 * says what each procedure means; the comments here say how it is built.
 *
 * The pieces come from the files below: the capability folds of
 * ba_pack_traits.h for the table, `fv_intersect` / `fv_meets` (dag.h) for
 * the pre-steps, `try_witness` in its COF mode (witness/witness.h) for the
 * witness pass, `rewrap` (prims.h) for the key and for every graceful exit,
 * `memoised` (ctx.h) for the table, and the three methods,
 * `eliminate_atomless_clause` (atomless.h), `eliminate_finite_clause`
 * (finite.h) and `eliminate_omcat_clause` (omcat.h).
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ELIMINATE_BLOCK_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ELIMINATE_BLOCK_TMPL_H__
#include "eliminate_block.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

// --- the type table ---------------------------------------------------------------

template <NodeType node>
method_kind method(const type_set& types) {
	DBG(assert(!types.empty());)
	if (types.size() > 1) {
		const std::optional<size_t> owner =
			pack_owner_index<node>(types.front());
		const bool one_finite_owner = std::ranges::all_of(types,
			[&owner](ba_type_id t) {
				return pack_type_is_finite<node>(t)
					&& pack_owner_index<node>(t) == owner;
			});
		return one_finite_owner ? method_kind::finite
			: method_kind::none;
	}
	const ba_type_id type = types.front();
	if (pack_type_is_atomless<node>(type)) return method_kind::atomless;
	if (pack_type_is_finite<node>(type)) return method_kind::finite;
	if (pack_type_is_non_aba_omcat<node>(type)) return method_kind::omcat;
	// Not a row: a block of this type must never have reached the push.
	DBG(assert(false && "method: this BA type is outside the algorithm");)
	return method_kind::none;
}

template <NodeType node>
bool ex_distributes_over_negatives(const type_set& types) {
	// ONE row, read twice: several types never take the atomless one.
	return method<node>(types) == method_kind::atomless;
}

// --- the wrapper ------------------------------------------------------------------

template <NodeType node>
tref eliminate_block(tref clause, const block& X, ctx<node>& c) {
	using tau = tree<node>;
	DBG(assert(clause != nullptr);)
	if (tau::get(clause).equals_T() || tau::get(clause).equals_F())
		return clause;
	// Nothing enters the key that `∃X` does not scope.
	const block Xc = fv_intersect<node>(clause, X);
	if (Xc.empty()) return clause;
	// The wrap node carries the ordered `X`, so formula and block are one
	// key part; the flag joins it because the entry embeds `DISCHARGE`'s
	// output, which the flag switches (§1).
	const std::pair<tref, bool> key{ rewrap<node>(clause, Xc),
		c.keep_functional };
	// The wrapper carries §1's taint rule, and is a plain computation
	// wherever the table does not exist.
	return memoised<node, table::elim_memo>(key, [&] {
		return eliminate_block_uncached<node>(clause, Xc, c); }, c.what);
}

// --- the pre-steps and the dispatch -------------------------------------------------

template <NodeType node>
tref eliminate_block_uncached(tref clause, const block& X, ctx<node>& c) {
	using tau = tree<node>;
	// 1. THE WITNESS PASS. The loop reads the block as it arrived and
	// writes a copy, so a variable witnessed away is gone from what the
	// steps below see while the pass itself walks every variable once.
	const tref entry = clause;
	block left = X;
	for (tref x : X) {
		if (tau::get(clause).equals_T() || tau::get(clause).equals_F())
			break;
		// COF mode: the conjuncts' terms are BDD-backed, and the pin is
		// read off their cofactors (§3).
		const std::optional<tref> witnessed =
			try_witness<node>(x, clause, c);
		if (!witnessed) continue;   // `x` stays, the clause is untouched
		clause = *witnessed;
		std::erase_if(left, [x](tref v) {
			return tau::subtree_equals(v, x); });
	}
	if (left.size() < X.size())
		clause = decide_closed_units<node>(clause, entry, c);
	if (tau::get(clause).equals_T() || tau::get(clause).equals_F())
		return clause;
	// 2. THE STRIP, one cached free-variable test per conjunct. The
	// conjunct list is taken HERE, once, with `get_cnf_wff_clauses`, which
	// flattens ∧ alone: a clause that is an ∨-node is a NEGATIVE TREE (§1),
	// ONE conjunct that goes whole to the method.
	const trefs ms = get_cnf_wff_clauses<node>(clause);
	trefs indep, dep;
	for (tref m : ms) (fv_meets<node>(m, left) ? dep : indep).push_back(m);
	// `X` narrowed to what the dependent conjuncts still hold, in `X`'s
	// order: a variable whose last occurrence the witness substituted away
	// scopes nothing any more.
	subtree_unordered_set<node> held;
	for (tref m : dep)
		for (tref v : fv_intersect<node>(m, left)) held.insert(v);
	block Xd;
	for (tref v : left) if (held.contains(v)) Xd.push_back(v);
	if (Xd.empty()) return simplified_and_join<node>(ms);
	// 3. THE DISPATCH. `indep` rides outside the block either way, so the
	// method's answer — or the re-wrap that stands in for it — is one more
	// operand of the same join.
	switch (method<node>(types_of<node>(Xd))) {
	case method_kind::atomless:
		indep.push_back(eliminate_atomless_clause<node>(dep, Xd, c));
		break;
	case method_kind::finite:
		indep.push_back(eliminate_finite_clause<node>(dep, Xd, c));
		break;
	case method_kind::omcat:
		indep.push_back(eliminate_omcat_clause<node>(dep, Xd, c));
		break;
	case method_kind::none:
		// No method for this type: the block comes back around the
		// dependent conjuncts, undecided (invariant 3).
		indep.push_back(rewrap<node>(
			simplified_and_join<node>(dep), Xd));
		break;
	}
	return simplified_and_join<node>(indep);
}

// --- the units a rewrite closed ---------------------------------------------------

template <NodeType node>
tref decide_closed_units(tref phi, tref before, ctx<node>& c) {
	// Stopping one level inside a unit's head makes `up` fire on the head.
	auto skeleton = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m);
	};
	auto closed_units = [&skeleton](tref n) {
		subtree_unordered_set<node> us;
		auto visit = [&us](tref m) {
			if (is_child_quantifier<node>(m)
				&& get_free_vars<node>(m).empty()) us.insert(m);
			return true;
		};
		auto up = [](tref) {};
		pre_order<node>(n).search_unique(visit, skeleton, up);
		return us;
	};
	subtree_unordered_set<node> fresh = closed_units(phi);
	if (!fresh.empty())
		for (tref u : closed_units(before)) fresh.erase(u);
	if (fresh.empty()) return phi;
	auto keep = [](tref m) { return m; };
	// A decided unit is `T` or `F`, which the construction hooks fold
	// into the connective above it.
	auto decide = [&fresh, &c](tref m) {
		if (!fresh.contains(m)) return m;
		const block v{ binder_var<node>(m) };
		return method<node>(types_of<node>(v)) == method_kind::finite
			? decide_closed_finite_unit<node>(m, c) : m;
	};
	return pre_order<node>(phi).apply_unique_pure(keep, skeleton, decide);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__ELIMINATE_BLOCK_TMPL_H__
