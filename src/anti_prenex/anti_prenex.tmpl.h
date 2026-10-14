// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file anti_prenex.tmpl.h
 * @brief Template implementation for anti_prenex.h: the phases of §3
 * `ANTI_PRENEX`, each one call into the module below, in the order the spec
 * fixes.
 *
 * Phases 1 and 2 run in the PLAIN regime, phase 5's `simplify` in the BACKED
 * one: every equation side is backed from phase 4's conversion to phase 5's
 * spelling (§1). No block is in scope in either, so `simplify`'s propagation
 * guard is vacuous.
 *
 * A step §3 does not have runs inside phase 4: the formula phase 3 leaves
 * is kept in the call, and if the push walls on it, one sweep of it whole
 * (`try_whole_sweep`, finite.h) may reach a verdict, which stops the call
 * and is its answer.
 *
 * The phases run under the call's `call_scope` (ctx.h). Every check point,
 * every FAIL and the whole sweep sit inside phase 4, so the call's failed
 * and expired flags and its verdict are read once, right after it.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__

#include <cassert>
#include <optional>

namespace idni::tau_lang::anti_prenexing {

namespace anti_prenex_detail {

/// Does `phi` carry a quantifier anywhere: a formula binder (`wff_ex` /
/// `wff_all`) or a term-level functional one (`bf_fex` / `bf_fall`)? Both
/// count, because phases 0 and 1 work on functional chains too (§3). The
/// search enters everything, temporal bodies and reference arguments
/// included.
template <NodeType node>
bool carries_quantifier(tref phi) {
	using tau = tree<node>;
	return tau::get(phi).find_top([](tref n) {
		return is_child_quantifier<node>(n)
			|| is_functional_quantifier<node>(n);
	}) != nullptr;
}

} // namespace anti_prenex_detail

template <NodeType node>
result<tref> anti_prenex(tref phi, const keep_functional_fn<node>& kf,
	std::chrono::steady_clock::duration time_limit)
{
	result<tref> r;
	DBG(assert(phi != nullptr);)
	// Every chain built below relies on the construction hooks: a neutral
	// operand, and the n-ary builders' seed, fold away only while they are on.
	DBG(assert(tree<node>::use_hooks);)
	phi = tree<node>::trim_right_sibling(phi);
	// §3's entry test: with no quantifier of either kind there is nothing
	// to push and nothing to resolve, so the formula comes back as the
	// SAME node — no phase runs, and no atom is re-spelled either.
	if (!anti_prenex_detail::carries_quantifier<node>(phi))
		return r.with_assert_check_value(phi);
	const call_scope call(time_limit);
	// 0. Binder ids by depth: it makes every later substitution
	//    capture-safe and lets alpha-variants share one node (§3).
	phi = canonicalise_binder_ids<node>(phi);
	// 1. Resolve the functional chains the callback does not keep,
	//    then NNF, then the one `ref_args` simplification of the
	//    run, which establishes invariant 6 for reference arguments
	//    (§3).
	phi = resolve_functional_quantifiers_plain<node>(phi, kf);
	phi = to_canonically_factored_nnf<node>(phi);
	phi = simplify<node>(phi, regime::plain, {}, true);
	// 2. The deep witness pass, then the global simplification it
	//    leaves to its caller (§3, `TRY_WITNESS_DEEP`).
	const tref pre_witness = phi;
	phi = eliminate_by_substitution<node>(phi);
	// Nothing rewritten, nothing to clean up after phase 1's
	// simplification.
	if (phi != pre_witness) phi = simplify<node>(phi);
	// 3. `f ≠ 0 ↦ ¬(f = 0)` and the fused comparisons, after phase 2
	//    by the fixed order (§3).
	phi = normalize_operators<node>(phi);
	defer_whole_sweep(phi);
	// 4. The one conversion, then every quantifier run pushed inward
	//    and eliminated over its final matrix (§4, §5).
	phi = process_all_blocks<node>(phi, kf);
	// A FAIL is a bug, never a verdict, so it outranks the timeout (§7).
	if (call_failed())
		return r.with_assert_check_error(code::internal_error,
			"anti-prenexing routed a node outside the pure and "
			"linear fragment to the finite sweep");
	// The push the verdict stopped is a partial re-wrap.
	if (const std::optional<bool> v = whole_sweep_verdict())
		return r.with_assert_check_value(*v ? _T<node>() : _F<node>());
	// A partly pushed formula is of no use to the caller (§3).
	if (time_limit_expired()) return r.with_assert_check_value(nullptr);
	// 5. The close: simplify, the ONE spelling, drop the binders that
	//    bind nothing, and canonicalise the ids again (§3).
	phi = simplify<node>(phi, regime::backed);
	// Inside the push a weak pin can block a strict fold, but on the
	// final result nothing follows it.
	phi = simplify<node>(phi, regime::backed, {}, false,
		pin_admission::weak_too);
	phi = term_handle<node>::convert_to_tau_terms(phi);
	// The spelling is total: no stored BDD leaves the call.
	DBG(assert(tree<node>::get(phi).find_top([](tref m) {
		return tree<node>::get(m).is(tree<node>::BDD_ID);
	}) == nullptr);)
	phi = fold_degenerate_binders<node>(phi);
	return r.with_assert_check_value(canonicalise_binder_ids<node>(phi));
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
