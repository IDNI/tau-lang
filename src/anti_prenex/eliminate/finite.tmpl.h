// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file finite.tmpl.h
 * @brief Template implementations for finite.h. finite.h says what the
 * router means; the comments here say how it is built.
 *
 * The freeze comes from conditions.h, the split from parts.h, the purity
 * test and the LINEAR guard from terms.h, the finite method and the query
 * closing from pure_finite.h, and the solver's verdict from `ask` (ask.h).
 * What is written here is the router's `opaque?` and the spec's step order
 * with the joint ask.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_TMPL_H__

#include <algorithm>
#include <optional>

namespace idni::tau_lang::anti_prenexing {

namespace finite_detail {

/// Does @p hit hold of some node of @p n? One `find_top` walk, stopping at
/// the first; a BDD-backed term is read leaf by leaf, as `is_pure_term`
/// reads it, since what a stored BDD could hide sits in a leaf.
template <NodeType node, typename Hit>
bool holds_anywhere(tref n, const Hit& hit) {
	using tau = tree<node>;
	using tbdd = tau_term_bdd<node>;
	using th = term_handle<node>;
	auto in_leaf = [&hit](typename tbdd::ref x, bool leaf) {
		return !leaf || tau::get(tbdd::get_var_term(x)).find_top(hit)
			== nullptr;
	};
	auto at = [&hit, &in_leaf](tref m) {
		return hit(m) || (th::is_bdd_backed(m) && !tbdd::visit_nodes(
			th::convert_to_handle(m).get(), in_leaf));
	};
	return tau::get(n).find_top(at) != nullptr;
}

/// `ASK`'s verdict as the closing reads it: nothing for `unknown`.
template <NodeType node>
std::optional<bool> solver_verdict(tref q) {
	const answer r = ask<node>(q);
	if (r == answer::unknown) return std::nullopt;
	return r == answer::sat;
}

} // namespace finite_detail

// --- opaque? ----------------------------------------------------------------------

template <NodeType node>
bool finite_opaque(tref conjunct, std::optional<size_t> owner) {
	using tau = tree<node>;
	using namespace finite_detail;
	auto chain_or_reference = [](tref n) {
		return is_functional_quantifier<node>(n)
			|| tau::get(n).is(tau::ref);
	};
	if (is_child_temporal_quantifier<node>(conjunct)) return true;
	if (is_child_quantifier<node>(conjunct)) {
		finite_types<node> readable(owner);
		return holds_anywhere<node>(conjunct, [&](tref n) {
			return chain_or_reference(n)
				|| !readable.admits(tau::get(n).get_ba_type());
		});
	}
	// A reference makes a conjunct impure, so one walk finds either, and
	// purity tells a chain the finite side reads from one nobody does.
	return holds_anywhere<node>(conjunct, chain_or_reference)
		&& !is_pure_formula<node>(conjunct);
}

// --- ELIMINATE_FINITE_CLAUSE ------------------------------------------------------

template <NodeType node>
tref eliminate_finite_clause(const trefs& conjuncts, const block& X,
	ctx<node>& c)
{
	using tau = tree<node>;
	using namespace finite_detail;
	// 1. FREEZE, by connected component, what neither engine reads. Every
	// type of the block has one owner, `METHOD`'s finite row.
	const std::optional<size_t> owner = pack_owner_index<node>(
		tau::get(X.front()).get_ba_type());
	const freeze_result<node> fr = freeze_opaque_components<node>(conjuncts,
		X, [owner](tref m) { return finite_opaque<node>(m, owner); });
	if (fr.X.empty()) return fr.frozen;
	// The slide folds every closed piece of a chain (§1), so a chain left
	// holds an impure leaf or sits in an impure conjunct or a unit: it froze
	// above, and neither the solver side nor the joint ask meets one.
	DBG(assert(std::ranges::none_of(fr.conjuncts, [](tref m) {
		return holds_anywhere<node>(m, is_functional_quantifier<node>);
	}));)
	// 2. L, the LINEAR conjuncts, is the guard's verdict, memoised per
	// node and read by the split below; nothing is rewritten.
	// 3. §7 SPLIT_ARITHMETIC: the parts holding a conjunct neither PURE nor
	// in L are the solver's side `A` over `X_A`, the rest the finite side
	// `B` over `X_B`.
	const parts_partition<node> sp = partition_parts<node>(fr.conjuncts,
		fr.X, [](tref m) {
			return !is_linear_arithmetic<node>(m)
				&& !is_pure_formula<node>(m); });
	// 4. The pure side first: its `F` decides before any solver query.
	const tref b = sp.rest.empty() ? _T<node>()
		: eliminate_pure_finite_clause<node>(sp.rest, sp.rest_vars, c);
	if (tau::get(b).equals_F()) return _F<node>();
	// 5. §7 SOLVE_ARITHMETIC: `∃X_A.A` as one query, binder units entering
	// it as written.
	const tref a = sp.hit.empty() ? _T<node>()
		: query_or_rewrap<node>(sp.hit, sp.hit_vars,
			solver_verdict<node>);
	// 6. THE JOINT ASK over two open sides that share a free variable.
	// `frozen` stays out: a sub-conjunction's unsatisfiability decides.
	if (is_child_quantifier<node>(a) && !tau::get(b).equals_T()
		&& fv_meets<node>(a, get_free_vars<node>(b)))
	{
		const tref ab = simplified_and_join<node>(trefs{ a, b });
		const trefs Z = get_free_vars<node>(ab);
		const tref j = term_handle<node>::convert_to_tau_terms(
			rewrap<node>(ab, Z));
		if (ask<node>(canonicalise_binder_ids<node>(j))
			== answer::unsat)
			return _F<node>();
	}
	return simplified_and_join<node>(trefs{ fr.frozen, b, a });
}

template <NodeType node>
tref decide_closed_finite_unit(tref unit, ctx<node>& c) {
	using tau = tree<node>;
	using namespace finite_detail;
	const std::optional<size_t> owner = pack_owner_index<node>(
		tau::get(binder_var<node>(unit)).get_ba_type());
	if (finite_opaque<node>(unit, owner)) return unit;
	const trefs q{ unit };
	if (!is_pure_formula<node>(unit))
		return query_or_rewrap<node>(q, {}, solver_verdict<node>);
	return query_or_rewrap<node>(q, {}, [&c](tref k) {
		return decide_finite<node>(k, c); });
}

template <NodeType node>
void try_whole_sweep() {
	using tau = tree<node>;
	const tref phi = whole_sweep_due();
	if (!phi || !is_child_quantifier<node>(phi)
		|| !get_free_vars<node>(phi).empty()) return;
	const std::optional<size_t> owner = pack_owner_index<node>(
		tau::get(binder_var<node>(phi)).get_ba_type());
	if (finite_opaque<node>(phi, owner) || !is_pure_formula<node>(phi)
		|| call_should_stop<node>()) return;
	ctx<node> c = ctx<node>::for_component({}, false);
	// The sweep reads its budget as `qbf_node_max`.
	c.qbf_node_max = c.whole_sweep_node_max;
	if (const auto r = blast_detail::sweep<node>(
		canonicalise_binder_ids<node>(phi), c))
		record_whole_sweep_verdict(r->truth);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ELIMINATE__FINITE_TMPL_H__
