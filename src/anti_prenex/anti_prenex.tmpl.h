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
 * The phases run under the call's `call_scope` (ctx.h). Every check point
 * and every FAIL sits inside phase 4 or `decide_leftovers`, so the call's
 * failed flag is read right after phase 4 and phase 5's `decide_leftovers`,
 * and its expired flag once the last round has run. A formula that leaves
 * after phase 1 holds no unit, so it meets no FAIL.
 */

#ifndef __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#define __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
#include "anti_prenex.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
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

/// Whether the BA constant @p c (a `bf` node) reads an uninterpreted
/// constant: its algebra hands over the formulas it holds only then.
template <NodeType node>
bool reads_uninterpreted_constant(tref c) {
	return std::visit([]([[maybe_unused]] const auto& x) {
		using BA = std::decay_t<decltype(x)>;
		bool reads = false;
		if constexpr (ba_has_parameter_formulas<node, BA>)
			(void) ba_descriptor<BA, node>::map_parameter_formulas(x,
				[&reads](tref f) { return reads = true, f; });
		return reads;
	}, *tree<node>::get(c)[0].get_ba_constant_shared());
}

/// §3 PARAMETERS: the BA constants of one formula that read an uninterpreted
/// constant, each with the fresh uninterpreted constant that stands for it
/// while the phases run.
template <NodeType node>
class constant_parameters {
	using tau = tree<node>;
	subtree_map<node, tref> constant_of_;
	bool decided_ = false;

	static bool holds_one(tref fm) {
		return std::ranges::any_of(tau::get(fm).select_top(
			is_child<node, tau::ba_constant>),
			reads_uninterpreted_constant<node>);
	}
public:
	/// §3 `ABSTRACT_CONSTANTS`. The names are numbered in content order and
	/// no name of @p phi; they hold braces, which no written name does.
	tref abstract(tref phi) {
		trefs constants = tau::get(phi).select_top(
			is_child<node, tau::ba_constant>);
		std::ranges::sort(constants, tau::subtree_less);
		constants.erase(std::unique(constants.begin(), constants.end(),
			tau::subtree_equals), constants.end());
		std::erase_if(constants, [](tref c) {
			return !reads_uninterpreted_constant<node>(c); });
		if (constants.empty()) return phi;
		std::set<std::string> taken;
		for (tref n : tau::get(phi).select_top(is<node, tau::uconst_name>))
			taken.emplace(tau::get(n).get_string());
		subtree_map<node, tref> parameter_of;
		size_t next = 0;
		for (tref c : constants) {
			std::string name;
			do name = "{" + std::to_string(next++) + "}";
			while (taken.contains(":" + name));
			const tref p = build_bf_uconst<node>("", name,
				tau::get(c).get_ba_type());
			parameter_of.emplace(c, p);
			constant_of_.emplace(p, c);
		}
		return rewriter::replace<node>(phi, parameter_of);
	}

	/// §3 `RESTORE_CONSTANTS`, with `FUSE_CONSTANTS` over the result: the
	/// construction hooks read each comparison with its constants again. A
	/// term outside a comparison (a bare term, the side of an interval) gets
	/// them back too.
	tref restore(tref phi) {
		if (constant_of_.empty()) return fused<node>(phi);
		auto back = [this](tref n) {
			const auto& t = tau::get(n);
			const bool atom = is_atomic_fm<node>(n);
			if (!atom && !t.child_is(tau::wff_ref) && !t.is(tau::bf))
				return n;
			const tref m = rewriter::replace<node>(n, constant_of_);
			if (m == n) return n;
			const tref f = fused<node>(m);
			decided_ |= atom && (!is_atomic_fm<node>(f)
				|| !holds_one(f));
			return f;
		};
		auto outside_terms = [](tref, tref parent) {
			return parent == nullptr || !tau::get(parent).is_term();
		};
		return fused<node>(
			pre_order<node>(phi).apply_unique(back, outside_terms));
	}

	/// Whether `restore` left a comparison without its constant: decided, or
	/// the condition on the uninterpreted constants in its place.
	bool decided() const { return decided_; }
};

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
			if (const tref d = decide_closed_finite_atom<node>(m); d != m)
				decided.emplace(m, d);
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

namespace anti_prenex_detail {

/// Does @p now hold an equation as a conjunct that @p before does not?
template <NodeType node>
bool finds_fact(tref before, tref now) {
	using tau = tree<node>;
	auto conjuncts = [](tref n) {
		return is_child<node>(n, tau::wff_and) ? members<node>(n)
			: trefs{ n }; };
	const trefs old = conjuncts(before);
	const subtree_unordered_set<node> held(old.begin(), old.end());
	return std::ranges::any_of(conjuncts(now), [&held](tref c) {
		return is_child<node>(c, tau::bf_eq) && !held.contains(c); });
}

/// §3 `SETTLE`: `SIMPLIFY` over a simplified @p phi, @p before being what it
/// was simplified from, again while the last one found a fact in a smaller
/// formula. An equation that a pin leaves alone in its disjunction is a pin of
/// the conjunction, which no conjunct has met.
template <NodeType node>
tref settle(tref before, tref phi, regime rg) {
	while (formula_size<node>(phi) < formula_size<node>(before)
		&& finds_fact<node>(before, phi) && !call_should_stop<node>())
	{
		before = phi;
		phi = simplify<node>(phi, rg);
	}
	return phi;
}

/// The phases of §3 `ANTI_PRENEX` over @p phi, in which @p params stand for
/// constants, with the constants back in the result. A call that met a FAIL
/// ends them where it is read.
template <NodeType node>
tref run_phases(tref phi, const keep_functional_fn<node>& kf,
	constant_parameters<node>& params)
{
	// 0. Binder ids by depth: it makes every later substitution
	//    capture-safe and lets alpha-variants share one node (§3).
	phi = canonicalise_binder_ids<node>(phi);
	// 1. The operator normalisation precedes NNF, so NEG, the joins and every
	//    atom's simplification meet one spelling of each literal (invariant
	//    4); the one `ref_args` simplification gives invariant 6 (§3).
	phi = resolve_functional_quantifiers_plain<node>(phi, kf);
	phi = normalize_operators<node>(phi);
	phi = to_canonically_factored_nnf<node>(phi);
	const tref entry = phi;
	phi = simplify<node>(phi, regime::plain, {}, true);
	// Nothing to push: the formula leaves simplified, its constant-only
	// pieces decided and its BA constants fused. With no unit it meets no
	// FAIL (§3).
	if (!carries_quantifier<node>(phi)) {
		phi = settle<node>(entry, phi, regime::plain);
		phi = decide_leftovers<node>(phi);
		return tau_lang::to_nnf<node>(params.restore(phi));
	}
	// 2. The deep witness pass, then the global simplification it
	//    leaves to its caller (§3, `TRY_WITNESS_DEEP`).
	const tref pre_witness = phi;
	phi = eliminate_by_substitution<node>(phi);
	// Nothing rewritten, nothing to clean up after phase 1's
	// simplification.
	if (phi != pre_witness) phi = simplify<node>(phi);
	// 4. The one conversion, then every quantifier run pushed inward
	//    and eliminated over its final matrix (§4, §5).
	phi = process_all_blocks<node>(phi, kf);
	if (call_failed()) return phi;
	// 5. The close: simplify, decide the units and the constant-only
	//    pieces left, the ONE spelling, the constants back and fused, drop
	//    the binders that bind nothing, fuse the negations, and canonicalise
	//    the ids again (§3).
	const tref pushed = phi;
	phi = settle<node>(pushed, simplify<node>(phi, regime::backed),
		regime::backed);
	// Inside the push a weak pin can block a strict fold, but on the
	// final result nothing follows it.
	phi = simplify<node>(phi, regime::backed, {}, false,
		pin_admission::weak_too);
	phi = decide_leftovers<node>(phi);
	if (call_failed()) return phi;
	phi = term_handle<node>::convert_to_tau_terms(phi);
	// The spelling is total: no stored BDD leaves the call.
	DBG(assert(tree<node>::get(phi).find_top([](tref m) {
		return tree<node>::get(m).is(tree<node>::BDD_ID);
	}) == nullptr);)
	phi = params.restore(phi);
	phi = fold_degenerate_binders<node>(phi);
	phi = tau_lang::to_nnf<node>(phi);
	return canonicalise_binder_ids<node>(phi);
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
	const call_scope call(time_limit);
	// One round, and one more over a result in which a constant's comparison
	// became a condition the round had not seen (§3 PARAMETERS).
	for (bool again = true; again; ) {
		anti_prenex_detail::constant_parameters<node> params;
		phi = anti_prenex_detail::run_phases<node>(params.abstract(phi),
			kf, params);
		// A FAIL is never a verdict, so it outranks the timeout (§3).
		if (call_failed())
			return r.with_assert_check_error(call_failure().kind,
				call_failure().message);
		again = params.decided() && !time_limit_expired();
	}
	if (time_limit_expired())
		r.warning("anti-prenexing hit its time limit; the result is "
			"partly pushed", {{ label::limit, size_t(std::chrono::
				duration_cast<std::chrono::seconds>(time_limit)
				.count()) }});
	// The tag marks the cut-off for callers; its value is unused.
	if (!call_cut_off().empty())
		r.warning(call_cut_off(), {{ label::timeout, size_t{0} }});
	return r.with_assert_check_value(phi);
}

} // namespace idni::tau_lang::anti_prenexing

#endif // __IDNI__TAU__ANTI_PRENEX__ANTI_PRENEX_TMPL_H__
