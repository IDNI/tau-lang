// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file anti_prenex.tmpl.h
 * @brief Template implementation for anti_prenex.h: the phases of §3
 * `ANTI_PRENEX`, each one call into the module below, in the order the spec
 * fixes.
 *
 * Phases 1 to 3 run in the PLAIN regime, phase 5's `simplify` in the BACKED
 * one: every equation side is backed from phase 4's conversion to phase 5's
 * spelling (§1). No block is in scope in either, so `simplify`'s propagation
 * guard is vacuous.
 *
 * The phases run under the call's `call_scope` (ctx.h). Every check point
 * and every FAIL sits inside phase 4 or `decide_leftovers`, so the call's
 * failed flag is read right after phase 4 and phase 5's `decide_leftovers`,
 * and its expired flag once phase 5 has run. A formula that leaves after
 * phase 1 holds no unit, so it meets no FAIL and reads the expired flag alone.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#include "anti_prenex.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>
#include <vector>

namespace idni::tau_lang::anti_prenexing {

namespace anti_prenex_detail {

/// Does `phi` carry a quantifier anywhere: a formula binder (`wff_ex` /
/// `wff_all`) or a term-level functional one (`bf_fex` / `bf_fall`)? Both
/// count, because a chain phase 1 kept still meets phase 4's conversion
/// (§1, §3). The search enters everything, temporal bodies and reference
/// arguments included.
template <NodeType node>
bool carries_quantifier(tref phi) {
	using tau = tree<node>;
	return tau::get(phi).find_top([](tref n) {
		return is_child_quantifier<node>(n)
			|| is_functional_quantifier<node>(n);
	}) != nullptr;
}

/// §3 `DECIDE_LEFTOVERS` on a constant-only piece: @p fm decided by the
/// owner's ground decision (`pack_decide_ground`) when it holds no variable,
/// capture, stream, reference or temporal operator and its BA constants are
/// all of one type; @p fm itself otherwise, when the owner leaves it
/// undecided, or when a check point stops the call.
template <NodeType node>
tref decide_ground_formula(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.equals_T() || t.equals_F()) return fm;
	if (t.find_top([](tref n) {
		const auto& m = tau::get(n);
		return m.is(tau::variable) || m.is(tau::capture)
			|| m.is(tau::io_var) || m.is(tau::ref)
			|| is_temporal_quantifier<node>(n);
	})) return fm;
	std::optional<size_t> type;
	for (tref k : t.select_all(is<node, tau::ba_constant>)) {
		const size_t ty = tau::get(k).get_ba_type();
		if (type && *type != ty) return fm;
		type = ty;
	}
	if (!type) return fm;
	if (call_should_stop<node>()) return fm;
	auto v = pack_decide_ground<node>(*type, fm);
	if (!v) return fm;
	return *v ? tau::_T() : tau::_F();
}

/// The phases of §3 over @p phi, once. @p cut is set when a limit cut them
/// short, which the report says too.
template <NodeType node>
result<tref> run_phases(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit, bool& cut);

} // namespace anti_prenex_detail

template <NodeType node>
tref decide_leftovers(tref phi) {
	using tau = tree<node>;
	// Stopping one level inside a unit's head keeps the walk off its body.
	auto skeleton = [](tref m) {
		return while_is_formula<node>(m) && !is_quantifier<node>(m);
	};
	// No block is in scope: the knobs alone.
	ctx<node> c;
	subtree_unordered_map<node, tref> decided;
	// The open units the sweep reads, each with its binder type's algebra.
	subtree_unordered_map<node, std::optional<size_t>> open;
	// What a group stands for: an ∧-node, or a unit outside one. The node
	// above collects it, since the walk meets a shared node from one parent.
	trefs heads;
	subtree_unordered_set<node> seen;
	auto head = [&](tref h) {
		if ((is_child_quantifier<node>(h) || is_child<node>(h, tau::wff_and))
			&& seen.insert(h).second) heads.push_back(h);
	};
	auto visit = [&](tref m, tref parent) {
		if (parent == nullptr) head(m);
		if (is_child_quantifier<node>(m)) {
			const tref x = binder_var<node>(m);
			if (method<node>(types_of<node>(block{ x }))
				!= method_kind::finite) return;
			if (get_free_vars<node>(m).empty()) {
				if (const tref d = decide_closed_finite_unit<node>(
					m, c); d != m) decided.emplace(m, d);
				return;
			}
			const std::optional<size_t> owner = pack_owner_index<node>(
				tau::get(x).get_ba_type());
			// The sweep FAILs on what it cannot read.
			if (!finite_opaque<node>(m, owner)
				&& is_pure_formula<node>(m)) open.emplace(m, owner);
		} else if (tau::get(m).is(tau::wff)
			&& !is_child<node>(m, tau::wff_and))
		{
			for (tref o : tau::get(m)[0].children())
				if (tau::get(o).is(tau::wff)) head(o);
		}
		if constexpr (pack_has_ground_decision_v<node>)
			if (tau::get(m).is(tau::wff) && !is_child_quantifier<node>(m)
				&& get_free_vars<node>(m).empty())
				if (const tref d = anti_prenex_detail::decide_ground_formula<
					node>(m); d != m) decided.emplace(m, d);
	};
	auto up = [](tref) {};
	pre_order<node>(phi).visit_unique(visit, skeleton, up);
	if (decided.empty() && open.empty()) return phi;
	auto decide = [&c](tref q) { return decide_finite<node>(q, c); };
	auto close = [&c](tref all, tref ex) {
		return decide_finite_open<node>(all, ex, c); };
	for (tref h : heads) {
		// One sweep reads the types of one algebra.
		std::vector<std::pair<std::optional<size_t>, trefs>> groups;
		for (tref u : is_child<node>(h, tau::wff_and) ? members<node>(h)
			: trefs{ h })
		{
			const auto it = open.find(u);
			if (it == open.end()) continue;
			const auto g = std::ranges::find(groups, it->second,
				&decltype(groups)::value_type::first);
			if (g == groups.end()) groups.push_back({ it->second, { u } });
			else g->second.push_back(u);
		}
		for (const auto& g : groups) {
			const tref r = query_or_rewrap<node>(g.second, {}, decide,
				close);
			if (tau::get(r).equals_F()) {
				decided.insert_or_assign(h, r);
				break;
			}
			if (tau::get(r).equals_T())
				for (tref u : g.second) decided.emplace(u, r);
		}
	}
	if (decided.empty()) return phi;
	// Every entry is an equivalence, so it holds wherever its node occurs;
	// the construction hooks fold each `T` and `F` into its connective.
	auto replace = [&decided](tref m) {
		const auto it = decided.find(m);
		return it == decided.end() ? m : it->second;
	};
	auto keep = [](tref m) { return m; };
	return pre_order<node>(phi).apply_unique_pure(replace, skeleton, keep);
}

template <NodeType node>
result<tref> anti_prenex(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit)
{
	using namespace anti_prenex_detail;
	auto binds = [](tref f) { return tree<node>::get(f).find_top(
		is_child_quantifier<node>) != nullptr; };
	// The phases that run again share the limit of the first.
	const call_scope call(time_limit);
	bool cut = false;
	auto r = run_phases<node>(phi, kf, time_limit, cut);
	if (!r.has_value() || cut) return r;
	size_t worlds = 0;
	for (tref left = r.value(); binds(left); ) {
		const tref split = split_foreign_parts<node>(
			to_canonically_factored_nnf<node>(
				normalize_operators<node>(left)), worlds);
		if (!split) break;
		auto again = run_phases<node>(split, kf, time_limit, cut);
		if (cut) r.append(std::move(again).report());
		if (cut || !again.has_value()) break;
		left = again.value();
		if (!binds(left)) return again;
	}
	return r;
}

template <NodeType node>
result<tref> anti_prenex_detail::run_phases(tref phi,
	const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit, bool& cut)
{
	result<tref> r;
	DBG(assert(phi != nullptr);)
	// Every chain built below relies on the construction hooks: a neutral
	// operand, and the n-ary builders' seed, fold away only while they are on.
	DBG(assert(tree<node>::use_hooks);)
	phi = tree<node>::trim_right_sibling(phi);
	const call_scope call(time_limit);
	auto warn_if_expired = [&r, &cut, time_limit] {
		if (!time_limit_expired()) return;
		cut = true;
		r.warning("anti-prenexing hit its time limit; the result is "
				"partly pushed", {{ label::limit, size_t(std::chrono::
					duration_cast<std::chrono::seconds>(time_limit)
					.count()) }});
	};
	//    The quantifiers over operators leave first: a refusal then names
	//    the variables as they are written (second_order/so_tau_operators.h).
	TAU_TRY(phi, second_order::eliminate_operators<node>(phi));
	// 0. Binder ids by depth: it makes every later substitution
	//    capture-safe and lets alpha-variants share one node (§3).
	phi = canonicalise_binder_ids<node>(phi);
	// 1. The operator normalisation precedes NNF, so NEG, the joins and every
	//    atom's simplification meet one spelling of each literal (invariant
	//    4); the `ref_args` simplification gives invariant 6 (§3).
	phi = resolve_functional_quantifiers_plain<node>(phi, kf);
	phi = normalize_operators<node>(phi);
	//    The quantifiers over Boolean functions leave here, before any
	//    first-order one is pushed: their method reads the whole matrix
	//    with its inner quantifiers (second_order/so_tau.h). What it
	//    returns is first order, its binders numbered anew.
	const bool applications = second_order::has_application<node>(phi);
	if (applications) {
		TAU_TRY(phi, second_order::eliminate_functions<node>(phi));
		phi = canonicalise_binder_ids<node>(phi);
	}
	phi = one_order_of_sides<node>(phi);
	//    A closed prefix of bits can use the same Horn rule without
	//    any application. Read it whole, even under a negation.
	phi = second_order::horn_bits<node>(phi);
	phi = to_canonically_factored_nnf<node>(phi);
	phi = simplify<node>(phi, regime::plain, {}, true);
	// Nothing to push: the formula leaves simplified, its constant-only
	// pieces decided and its BA constants fused. With no unit it meets no
	// FAIL, so only the expired flag is read (§3).
	if (!anti_prenex_detail::carries_quantifier<node>(phi)) {
		phi = decide_leftovers<node>(phi);
		phi = fuse_constants<node>(phi);
		phi = tau_lang::to_nnf<node>(phi);
		warn_if_expired();
		return r.with_assert_check_value(phi);
	}
	// 2. The deep witness pass, then the global simplification it
	//    leaves to its caller (§3, `TRY_WITNESS_DEEP`).
	const tref pre_witness = phi;
	phi = eliminate_by_substitution<node>(phi);
	// Nothing rewritten, nothing to clean up after phase 1's
	// simplification.
	if (phi != pre_witness) phi = simplify<node>(phi);
	// 3. The calls that a quantified element is still an argument of, by
	//    the values of their functions at 0 and 1 (normalisers/corners.h):
	//    no block variable is left in such a leaf, where no cofactor
	//    reaches it. After the witnesses, which go into a call as it is
	//    written. A chain that was stuck on a call is resolved now.
	if (const tref read = calls_at_corners<node>(phi); read != phi) {
		phi = resolve_functional_quantifiers_plain<node>(
			canonicalise_binder_ids<node>(read), kf);
		phi = to_canonically_factored_nnf<node>(phi);
		phi = simplify<node>(phi, regime::plain, {}, true);
	}
	// 4. The one conversion, then every quantifier run pushed inward
	//    and eliminated over its final matrix (§4, §5).
	phi = process_all_blocks<node>(phi, kf);
	// A FAIL is never a verdict, so it outranks the timeout (§3).
	if (call_failed())
		return r.with_assert_check_error(call_failure().kind,
			call_failure().message);
	// 5. The close: the equations the push brought in beside those that were
	//    there, simplify, decide the units and the constant-only
	//    pieces left, the ONE spelling, fuse the BA constants, drop the
	//    binders that bind nothing, fuse the negations, and canonicalise the
	//    ids again (§3).
	phi = one_order_of_sides<node>(phi);
	phi = simplify<node>(phi, regime::backed);
	// Inside the push a weak pin can block a strict fold, but on the
	// final result nothing follows it.
	phi = simplify<node>(phi, regime::backed, {}, false,
		pin_admission::weak_too);
	phi = decide_leftovers<node>(phi);
	if (call_failed())
		return r.with_assert_check_error(call_failure().kind,
			call_failure().message);
	// A BDD spells the decision variables before its leaf, which can be a
	// free application. Give the resulting products and sums the same
	// literal order as a plain term on input.
	phi = term_handle<node>::convert_to_tau_terms(phi, [applications](tref t) {
		return applications && second_order::has_application<node>(t)
			? syntactic_path_simplification<node>(t) : t;
	});
	// The spelling is total: no stored BDD leaves the call.
	DBG(assert(tree<node>::get(phi).find_top([](tref m) {
		return tree<node>::get(m).is(tree<node>::BDD_ID);
	}) == nullptr);)
	phi = fuse_constants<node>(phi);
	phi = fold_degenerate_binders<node>(phi);
	phi = tau_lang::to_nnf<node>(phi);
	warn_if_expired();
	// The tag marks the cut-off for callers; its value is unused.
	if (!call_cut_off().empty()) {
		cut = true;
		r.warning(call_cut_off(), {{ label::timeout, size_t{0} }});
	}
	return r.with_assert_check_value(canonicalise_binder_ids<node>(phi));
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
