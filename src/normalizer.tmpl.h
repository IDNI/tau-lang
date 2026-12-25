// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NORMALIZER_TMPL_H__
#define __IDNI__TAU__NORMALIZER_TMPL_H__

#include <array>
#include <cstdlib>
#include <deque>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>

#include "normalizer.h"
#include "normal_forms.h"
#include "definitions.h"
#include "anti_prenex/anti_prenex.h"
#include "independent_parts.h"
#include "value_parameters.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normalizer"

namespace idni::tau_lang {

/// Retired: formerly a cap on the enumeration steps of `calculate_fixed_point`.
/// Nothing reads it any more: a recurrence whose normalized steps neither
/// settle nor loop runs until a limit of the command (`time-limit`,
/// `memory-limit`) is reached. The option `--max-enum-steps` (REPL
/// `enumsteps`, `api::set_max_enum_steps`) is still accepted and has no
/// effect.
inline size_t max_enum_steps = 0;

/// Retired: formerly a cap on the untyped saturation probe of
/// `calculate_fixed_point`. The probe is gone: a residual reference is
/// matched against the untyped rule heads once, which always ends. The option
/// `--max-probe-steps` (REPL `probesteps`, `api::set_max_probe_steps`) is
/// still accepted and has no effect.
inline size_t max_probe_steps = 0;

/**
 * @internal
 * @brief Lift conjuncts that do not mention a quantified variable out of that
 * variable's scope: `Q x (A && B)` becomes `A && Q x B` whenever `x` is not
 * free in `A`. Sound for both quantifier kinds, and dropping a binder whose
 * scope no longer mentions it is sound, since the domain of every type is
 * not empty.
 *
 * A mixed-type conjunction such as `ex x ex y (x + y = 0 && s = 0)` (with `s`
 * atomless) has the foreign conjunct `s = 0` inside the scope of the bv
 * quantifiers. That single conjunct is enough to make `is_bv_solvable_formula`
 * reject the whole scope. Scoping the foreign conjuncts out first leaves a
 * closed, purely bitvector scope that the solver settles directly.
 *
 * Applied bottom-up so an inner lift exposes the next one further out.
 * @tparam node Tree node type.
 * @param fm Formula to rewrite.
 * @return Formula with independent conjuncts scoped out of every quantifier.
 * @endinternal
 */
template <NodeType node>
tref scope_out_independent_conjuncts(tref fm) {
	using tau = tree<node>;
	auto lift = [](tref n) -> tref {
		if (!is_child_quantifier<node>(n)) return n;
		tref var = tau::trim2(n);
		tref body = tau::get(n)[0].second();
		// A binder whose scope never mentions it contributes nothing, so
		// drop it outright -- the same non-empty-domain reasoning as the
		// `dep.empty()` case below, just without requiring a conjunction.
		// A binder left vacuous by an earlier simplification would
		// otherwise survive into the output.
		// `var` comes from trim2 and still has its right sibling, while
		// get_free_vars stores trim_right_sibling'ed nodes. Searching one
		// against the other is safe because subtree_less bottoms out in
		// lcrs_tree::operator<, which compares value and left child only
		// and ignores the right sibling.
		// Bound to a local: hasbc expands its range argument twice (begin
		// and end), which would otherwise evaluate the call twice.
		const trefs& body_fv = get_free_vars<node>(body);
		if (!hasbc(body_fv, var, tau::subtree_less))
			return body;
		if (!tau::get(body).child_is(tau::wff_and)) return n;
		trefs dep, indep;
		for (tref c : get_cnf_wff_clauses<node>(body)) {
			const trefs& c_fv = get_free_vars<node>(c);
			if (hasbc(c_fv, var, tau::subtree_less))
				dep.push_back(c);
			else indep.push_back(c);
		}
		if (indep.empty()) return n;
		tref kept = tau::build_wff_and(indep);
		// Unreachable: a body in which no conjunct mentions `var` was
		// already returned by the vacuous-binder check above.
		DBG(assert(!dep.empty());)
		if (dep.empty()) return kept;
		return tau::build_wff_and(kept, is_child<node>(n, tau::wff_ex)
			? build_wff_ex<node>(var, tau::build_wff_and(dep), false)
			: build_wff_all<node>(var, tau::build_wff_and(dep), false));
	};
	// Do not descend into terms: tau_ba sub-trees carry their own wff_ex/wff_all
	// over I/O variables, which this pass must leave intact.
	// Without the guard `is_child_quantifier` matches those internal binders
	// and both the vacuous-binder drop and the conjunct lift rebuild the
	// enclosing term, which additionally loses inference-assigned bitwidths on
	// bv-containing scopes.
	return post_order<node>(fm).apply_unique(lift, while_is_formula<node>);
}

template <NodeType node>
inline tref flatten_always_conjuncts(tref fm);

/// Declared for normalizer_keeping_parts; documented in satisfiability.h.
template <NodeType node>
tref always_statements_from_warm_up(tref fm, const int_t warm_up);

/// Whether @p n holds a temporal operator (`is_temporal_quantifier`). One
/// function, so that its callers share the cache of `cached_find_top`.
template <NodeType node>
bool has_temporal_operator(tref n) {
	return cached_find_top<node>(n, [](tref x) {
		return is_temporal_quantifier<node>(x); });
}

/// Q x (A ∘ T) is (Q x A) ∘ T when x is free in no member of T, the
/// members holding a temporal operator. A prefix is scoped innermost
/// first, so an inner binder is out of the way of an outer one.
/// A prefix one of whose variables is free in a member of T stays as
/// written: such a data quantifier over time binds one value for its whole
/// scope. One of finitely many values is expanded over them first
/// (eliminate_quantifiers_over_time, in normalize and at the entries of
/// the LTL pipeline); one of infinitely many is left to the pipeline that
/// decides the formula, which reports it when it has no reading for it.
template <NodeType node>
tref scope_onto_temporal_free_members(auto& r, tref n) {
	using tau = tree<node>;
	if (r.has_error() || !is_child_quantifier<node>(n)) return n;
	trefs binders;
	tref body = n;
	for (; is_child_quantifier<node>(body);
		body = tau::get(body)[0].second())
		binders.push_back(body);
	for (tref q : binders | std::views::reverse) {
		const tref var = tau::trim2(q);
		const bool is_or = is_child<node>(body, tau::wff_or);
		const typename node::type nt = is_or ? tau::wff_or : tau::wff_and;
		trefs inside, outside;
		for (tref m : get_leaves<node>(body, nt)) {
			if (!has_temporal_operator<node>(m)) inside.push_back(m);
			else if (hasbc(get_free_vars<node>(m), var,
				tau::subtree_less))
				return n;
			else outside.push_back(m);
		}
		if (!inside.empty()) {
			tref a = is_or ? tau::build_wff_or(inside)
				: tau::build_wff_and(inside);
			outside.insert(outside.begin(),
				is_child<node>(q, tau::wff_ex)
				? build_wff_ex<node>(var, a, false)
				: build_wff_all<node>(var, a, false));
		}
		body = is_or ? tau::build_wff_or(outside)
			: tau::build_wff_and(outside);
	}
	return body;
}

/// @p fm with every `always` and `sometimes` replaced by its body.
template <NodeType node>
tref drop_temporal_wrappers(tref fm) {
	using tau = tree<node>;
	auto strip = [](tref n) {
		while (is_child<node>(n, tau::wff_always)
			|| is_child<node>(n, tau::wff_sometimes)) n = tau::trim2(n);
		return n;
	};
	return pre_order<node>(fm).apply_unique(strip);
}

/** @internal @copydoc normalize_parts @endinternal */
template <NodeType node, typename part_fn_t>
result<tref> normalize_parts(tref fm, part_fn_t&& part) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "normalize_parts/fm: " << LOG_FM(fm);
	auto norm = [&](tref p) {
		if (r.has_error()) return p;
		const auto v = r.merge_take(part(p));
		return v && *v ? *v : p;
	};
	if (!has_temporal_operator<node>(fm)) {
		tref res = norm(fm);
		if (r.has_error()) return r;
		LOG_TRACE << "normalize_parts/res: " << LOG_FM(res);
		return r.with_value(res);
	}
	auto f = [&](tref n) {
		return scope_onto_temporal_free_members<node>(r, n);
	};
	auto enter = [&](tref n, tref parent) {
		if (r.has_error()) return false;
		if (!tau::get(n).is(tau::wff))
			return parent && tau::get(parent).is(tau::wff);
		return is_spine<node>(n, parent) || has_temporal_operator<node>(n);
	};
	auto up = [&](tref n, tref parent) -> tref {
		if (r.has_error()) return n;
		const auto& t = tau::get(n);
		if (t.is(tau::wff)) {
			const bool is_and = is_child<node>(n, tau::wff_and);
			if ((!is_and && !is_child<node>(n, tau::wff_or))
				|| is_spine<node>(n, parent)) return n;
			const typename node::type nt =
				is_and ? tau::wff_and : tau::wff_or;
			trefs ms, temps;
			for (tref m : get_leaves<node>(n, nt))
				(has_temporal_operator<node>(m) ? temps : ms)
					.push_back(m);
			if (ms.empty()) return n;
			// A chain left temporal-free by the hooks is a part
			// of its parent, or the root's one part.
			if (temps.empty()) return parent ? n : norm(n);
			ms = { norm(is_and ? tau::build_wff_and(ms)
				: tau::build_wff_or(ms)) };
			ms.insert(ms.end(), temps.begin(), temps.end());
			return is_and ? tau::build_wff_and(ms) : tau::build_wff_or(ms);
		}
		// a chain is rebuilt at its head
		if (t.is(tau::wff_and) || t.is(tau::wff_or)) return n;
		trefs ch;
		bool changed = false;
		for (tref c : t.get_children()) {
			const tref nc = tau::get(c).is(tau::wff)
				&& !has_temporal_operator<node>(c) ? norm(c) : c;
			changed |= nc != c;
			ch.push_back(nc);
		}
		return changed ? tau::get(t.value, ch) : n;
	};
	tref res = pre_order<node>(fm).apply(f, enter, up);
	if (r.has_error()) return r;
	LOG_TRACE << "normalize_parts/res: " << LOG_FM(res);
	return r.with_value(res);
}

/** @internal @copydoc scope_temporal_layer @endinternal */
template <NodeType node>
result<tref> scope_temporal_layer(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "scope_temporal_layer/fm: " << LOG_FM(fm);
	tref res = fm;
	// An LTL operator keeps its own temporal scope.
	if (!has_temp_var<node>(fm) && !tau::get(fm).find_top([](tref n) {
		return is_temporal_quantifier<node>(n)
			&& !tau::get(n).is(tau::wff_always)
			&& !tau::get(n).is(tau::wff_sometimes); }))
	{
		LOG_DEBUG << "No temporal variable: temporal quantifiers dropped";
		res = drop_temporal_wrappers<node>(fm);
	} else if (!tau::get(fm).find_top(is_temporal_quantifier<node>)) {
		// No temporal operator at all: a formula that reads streams at
		// fixed steps only says the same at every step. One that reads
		// the step outside every temporal operator is refused from the
		// user by every command (check_spec_time); Tau builds such a
		// formula only as the body of a clause, which holds at every step
		// its clause asks.
		LOG_DEBUG << "No temporal operator: one clause body";
		res = tau::build_wff_always(fm);
	} else if (tau::get(fm).find_top(is_future_temporal_quantifier<node>)) {
		// A part without a future operator stays as written: a
		// specification starts at step 0, and such a part is read there,
		// not at every step (warn_implicit_always tells the user).
		size_t depth = 0;
		auto f = [&](tref n) {
			n = scope_onto_temporal_free_members<node>(r, n);
			if (is_temporal_quantifier<node>(n)) ++depth;
			return n;
		};
		auto enter = [&](tref n, tref parent) {
			if (r.has_error()) return false;
			if (!tau::get(n).is(tau::wff))
				return parent && tau::get(parent).is(tau::wff);
			return is_spine<node>(n, parent)
				|| has_temporal_operator<node>(n);
		};
		auto up = [&](tref n, tref parent) -> tref {
			if (r.has_error()) return n;
			if (is_temporal_quantifier<node>(n)) {
				--depth;
				return n;
			}
			if (depth || !is_child<node>(n, tau::wff_and)
				|| is_spine<node>(n, parent)) return n;
			for (tref m : get_leaves<node>(n, tau::wff_and))
				if (cached_find_top<node>(m, [](tref x) {
					return is_future_temporal_quantifier<node>(x);
				})) return flatten_always_conjuncts<node>(n);
			return n;
		};
		res = pre_order<node>(fm).apply(f, enter, up);
		if (r.has_error()) return r;
		LOG_DEBUG << "Temporal layer scoped: " << LOG_FM(res);
	}
	// Otherwise only past operators: the formula is read at step 0, as
	// written.
	LOG_TRACE << "scope_temporal_layer/res: " << LOG_FM(res);
	return r.with_value(res);
}

/** @internal @copydoc eliminate_quantifiers_over_time @endinternal */
template <NodeType node>
result<tref> eliminate_quantifiers_over_time(tref fm) {
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	result<tref> r;
	fm = commute_quantifiers_over_time<node>(fm);
	if (!fm || !tau::get(fm).find_top(is_temporal_quantifier<node>)
		|| !tau::get(fm).find_top(is_finite_quantifier_over_time<node>))
		return r.with_value(fm);
	bool broken = false;
	// Post-order: an inner quantifier is expanded before the one around it.
	auto expand = [&](tref n) -> tref {
		if (broken || !is_finite_quantifier_over_time<node>(n)) return n;
		const tref var = tau::get(n)[0].first();
		const tref scope = tau::get(n)[0].second();
		const bool all = tau::get(n).child_is(tau::wff_all);
		const size_t type = tau::get(var).get_ba_type();
		// A scope that names the one value it can hold at needs no other
		// instance: `ex x (x = t && S)` is S at t, and dually for `all`.
		// Not where t would be read at another step than the quantifier
		// (moves_witness_out_of_context).
		const tref body = all
			? to_nnf<node>(tau::build_wff_neg(scope)) : scope;
		if (const tref one = ex_subs_based_elimination<node>(var, body);
			one != body) return all
				? to_nnf<node>(tau::build_wff_neg(one)) : one;
		trefs instances;
		for (tref v = pack_first_value<node>(type); v; ) {
			// a value is a bf around the constant, which takes the
			// place of the variable inside the bf around it
			instances.push_back(put_value<node>(scope, var,
				tau::trim(v)));
			auto next = pack_next_value<node>(type, v);
			if (!next) { broken = true; return n; }
			v = *next;
		}
		return all ? tau::build_wff_and(instances)
			: tau::build_wff_or(instances);
	};
	auto visit = [](tref x) { return while_is_formula<node>(x); };
	tref out = post_order<node>(fm).apply_unique(expand, visit);
	if (broken) return r.with_error(code::internal_error, "the values of "
		"the type of a quantified variable could not be listed: its "
		"algebra did not read back a value it gave");
	LOG_DEBUG << "Quantifiers over time expanded over the values of their "
		"variables: " << LOG_FM(out);
	return r.with_value(out);
}

// IDEA (HIGH) rewrite steps as a tuple to optimize the execution
/** @internal @copydoc normalize @endinternal */
template <NodeType node>
result<tref> normalize(tref form) {
	using tau = tree<node>;
	result<tref> r;
	if (!form) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	LOG_TRACE << "normalize/form: " << LOG_FM(form);
	// Widening reads a constant as one, so the constants are merged first;
	// a complement whose bits depend on the width waits for the pass.
	form = fuse_constants<node>(form);
	// Callers outside normalize_with_temp_simp pass formulas nobody widened
	// (is_tau_impl's arguments, a fixed point step). The pass is
	// idempotent and returns form unchanged when widening is off.
	TAU_TRY(form, pack_widen_arithmetic<node>(form));
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	// The first computation can leave user-facing warnings (a limit hit
	// while eliminating quantifiers): a hit tells them
	// again, as boole_normal_form does, so a repeated request explains an
	// undecided answer the same way the first one did.
	using report_cache_t = subtree_unordered_map<node, report>;
	static report_cache_t& report_cache
		= tau::template create_cache<report_cache_t>();
	if (auto it = cache.find(form); it != cache.end()) {
		if (auto rit = report_cache.find(form); rit != report_cache.end())
			r.report().append(rit->second);
		return r.with_assert_check_value(it->second);
	}
	// Key the memo on the original input: `form` is reassigned below.
	const tref cache_key = form;
#endif // TAU_CACHE
	// A data quantifier whose scope holds a temporal operator goes under
	// the operators its exchanges allow (`all x G φ` is `G all x φ`), where
	// the elimination below reaches it.
	form = commute_quantifiers_over_time<node>(form);
	// A quantifier over time the exchanges leave, whose variable has
	// finitely many values, is its expansion, normalized as a whole: the
	// instances may hold quantifiers the elimination then reaches. The
	// expansion leaves no such quantifier, so this recurses once.
	if (tau::get(form).find_top(is_temporal_quantifier<node>)
		&& tau::get(form).find_top(is_finite_quantifier_over_time<node>))
	{
		tref expanded = nullptr, normalized = nullptr;
		{
			auto sg = r.open("eliminate_quantifiers_over_time");
			TAU_TRY(expanded, eliminate_quantifiers_over_time<node>(form));
		}
		if (!expanded || tau::get(expanded).find_top(
			is_finite_quantifier_over_time<node>))
				return r.with_assert_check_error(code::internal_error,
					"the expansion of a quantified variable over its "
					"values left a quantifier over time of finitely "
					"many values");
		TAU_TRY(normalized, normalize<node>(expanded));
#ifdef TAU_CACHE
		cache.emplace(cache_key, normalized);
		keep_messages_for_hits(report_cache, cache_key, r.report());
#endif // TAU_CACHE
		LOG_TRACE << "normalize/result: " << LOG_FM(normalized);
		return r.with_assert_check_value(normalized);
	}
	// Now normalize the temporal layer and convert the formulas below the temporal
	// quantifiers to Boole normal form
	tref result;
	{
		auto sg = r.open("normalize_temporal_quantifiers");
		TAU_TRY(result, normalize_temporal_quantifiers<node>(form));
	}
	if (!result) {
		return r.with_assert_check_error(code::internal_error,
			messages::normalization_produced_no_formula);
	}
#ifdef TAU_CACHE
	cache.emplace(cache_key, result);
	keep_messages_for_hits(report_cache, cache_key, r.report());
	cache.emplace(form, result); // the intermediate is a valid key too
	keep_messages_for_hits(report_cache, form, r.report());
#endif // TAU_CACHE
	LOG_TRACE << "normalize/result: " << LOG_FM(result);
	return r.with_assert_check_value(result);
}

/// The duality key of a unit: `sometimes β` read as `!always !β`.
template <NodeType node>
result<canon_t> temporal_unit_key(tref unit) {
	using tau = tree<node>;
	using cache_t = subtree_unordered_map<node, canon_t>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	result<canon_t> r;
	if (auto it = cache.find(unit); it != cache.end())
		return r.with_value(it->second);
	TAU_TRY(const tref d, sometimes_as_negated_always<node>(unit));
	return r.with_value(cache.emplace(unit, formula_literal_key<node>(d))
		.first->second);
}

/// Keeps the first of the equal units among the @p members of an ∧ (@p conj)
/// or ∨ chain and drops a member of the other connective holding a unit of
/// the chain; `true` when a unit of an ∧ chain meets its dual, which makes
/// the chain false. In an ∨ chain a unit and its dual stay, since neither
/// side has to hold for every input sequence.
/// @p deepest is the deepest lookback of an `always` in the whole formula,
/// @p uniform whether every such `always` has it. A dual decides only from a
/// unit at @p deepest; a member is absorbed only when @p uniform or by an
/// `always` unit at @p deepest.
template <NodeType node>
result<bool> drop_equal_and_absorbed_temporal_units(trefs& members,
	bool conj, int_t deepest, bool uniform)
{
	using tau = tree<node>;
	result<bool> r;
	const auto dual = conj ? tau::wff_or : tau::wff_and;
	subtree_unordered_map<node, bool> seen;
	size_t kept = 0;
	for (size_t i = 0; i < members.size(); ++i) {
		const tref m = members[i];
		if (is_child_temporal_quantifier<node>(m)) {
			TAU_TRY(const canon_t k, temporal_unit_key<node>(m));
			const auto [it, fresh] = seen.try_emplace(k.key, k.flipped);
			if (!fresh && it->second != k.flipped) {
				if (conj && deepest <= get_deepest_lookback<node>(m)) {
					LOG_DEBUG << "A unit meets its dual: "
						<< LOG_FM(m);
					return r.with_value(true);
				}
			} else if (!fresh) continue;
		}
		members[kept++] = m;
	}
	members.resize(kept);
	// The absorbed member can hold an always that, once the formula is
	// split into clauses, delays the start of an always of the chain.
	std::erase_if(members, [&](tref m) {
		if (!is_child<node>(m, dual)) return false;
		for (tref u : get_leaves<node>(m, dual)) {
			if (!is_child_temporal_quantifier<node>(u)) continue;
			if (!uniform && (!is_child<node>(u, tau::wff_always)
				|| get_deepest_lookback<node>(u) < deepest)) continue;
			const auto k = r.merge_take(temporal_unit_key<node>(u));
			if (!k) return false;
			const auto it = seen.find(k->key);
			if (it != seen.end() && it->second == k->flipped)
				return true;
		}
		return false;
	});
	if (r.has_error()) return r;
	return r.with_value(false);
}

/// The ∧ rules: the `always` members merge, a `sometimes` body is simplified
/// under an `always` body of no greater lookback, an entailed `sometimes` is
/// dropped; `true` when a `sometimes` member contradicts the `always` member.
/// An `always` member may start as late as @p deepest, the deepest lookback
/// of an `always` in the whole formula.
template <NodeType node, typename norm_t>
result<bool> simplify_temporal_conjunction(trefs& members, norm_t& norm,
	int_t deepest)
{
	using tau = tree<node>;
	result<bool> r;
	if (std::ranges::count_if(members, [](tref m) {
		return is_child<node>(m, tau::wff_always); }) > 1)
	{
		const tref c = tau::build_wff_and(members);
		if (const tref mc = flatten_always_conjuncts<node>(c); mc != c) {
			members = get_leaves<node>(mc, tau::wff_and);
			for (tref& m : members)
				if (is_child<node>(m, tau::wff_always)) {
					const tref b = norm(tau::trim2(m));
					if (b != tau::trim2(m)) m = tau::build_wff_always(b);
				}
			LOG_DEBUG << "Always members merged: " << LOG_FM(mc);
		}
	}
	// A sometimes body under an always body (G a ∧ F b ≡ G a ∧ F(b under
	// a)); F when the always body contradicts itself.
	using pair_memo_t = std::unordered_map<std::pair<tref, tref>, tref,
		subtree_pair_hash<node, tref>, subtree_pair_equal<node, tref>>;
	static pair_memo_t& under_memo =
		tau::template create_cache<pair_memo_t>();
	auto under = [](tref g, tref f) {
		const std::pair<tref, tref> k{ tau::trim2(g), tau::trim2(f) };
		if (auto it = under_memo.find(k); it != under_memo.end())
			return it->second;
		tref res = syntactic_path_simplification_under<node>(
			k.first, k.second);
		return under_memo.emplace(k, res ? res : tau::_F())
			.first->second;
	};
	std::vector<int_t> lb;
	lb.reserve(members.size());
	for (tref m : members)
		lb.push_back(is_child_temporal_quantifier<node>(m)
			? get_deepest_lookback<node>(m) : 0);
	std::vector<char> live(members.size(), 1);
	auto live_as =[&](size_t i, size_t nt) {
		return live[i] && is_child<node>(members[i], nt);
	};
	for (size_t g = 0; g < members.size(); ++g) {
		if (!live_as(g, tau::wff_always)) continue;
		for (size_t f = 0; f < members.size(); ++f) {
			if (!live_as(f, tau::wff_sometimes)
				|| std::max(lb[g], deepest) > lb[f]) continue;
			const tref b = under(members[g], members[f]);
			if (tau::get(b).equals_F()) {
				LOG_DEBUG << "A sometimes member contradicts"
					" the always member: " << LOG_FM(members[f]);
				return r.with_value(true);
			}
			if (tau::get(b).equals_T()) {
				LOG_DEBUG << "A sometimes member holds under"
					" the always member: " << LOG_FM(members[f]);
				live[f] = 0;
				continue;
			}
			if (tau::subtree_equals(b, tau::trim2(members[f]))) continue;
			const tref nf = tau::build_wff_sometimes(b);
			if (get_deepest_lookback<node>(nf) != lb[f]) continue;
			LOG_DEBUG << "A sometimes member simplified under"
				" the always member: " << LOG_FM(nf);
			members[f] = nf;
		}
	}
	using anti_prenexing::literal_conjuncts_entail;
	// F a ∧ F b = F a when a ⊨ b and b reads no further back.
	for (size_t a = 0; a < members.size(); ++a)
		for (size_t b = 0; live_as(a, tau::wff_sometimes)
			&& b < members.size(); ++b)
			if (b != a && live_as(b, tau::wff_sometimes)
				&& lb[b] <= lb[a]
				&& literal_conjuncts_entail<node>(
					tau::trim2(members[a]), tau::trim2(members[b])))
			{
				LOG_DEBUG << "An entailed sometimes member dropped: "
					<< LOG_FM(members[b]);
				live[b] = 0;
			}
	size_t kept = 0;
	for (size_t i = 0; i < members.size(); ++i)
		if (live[i]) members[kept++] = members[i];
	members.resize(kept);
	return r.with_value(false);
}

/// The ∨ rule: an entailing `always` member is dropped.
template <NodeType node>
result<void> simplify_temporal_disjunction(trefs& members) {
	using tau = tree<node>;
	result<void> r;
	std::vector<int_t> lb;
	lb.reserve(members.size());
	for (tref m : members) lb.push_back(is_child<node>(m, tau::wff_always)
		? get_deepest_lookback<node>(m) : 0);
	std::vector<char> live(members.size(), 1);
	auto live_always = [&](size_t i) {
		return live[i] && is_child<node>(members[i], tau::wff_always);
	};
	using anti_prenexing::literal_conjuncts_entail;
	// G a ∨ G b = G b when a ⊨ b and b reads no less far back.
	for (size_t a = 0; a < members.size(); ++a)
		for (size_t b = 0; live_always(a) && b < members.size(); ++b)
			if (b != a && live_always(b) && lb[b] >= lb[a]
				&& literal_conjuncts_entail<node>(
					tau::trim2(members[a]), tau::trim2(members[b])))
			{
				LOG_DEBUG << "An entailing always member dropped: "
					<< LOG_FM(members[a]);
				live[a] = 0;
			}
	size_t kept = 0;
	for (size_t i = 0; i < members.size(); ++i)
		if (live[i]) members[kept++] = members[i];
	members.resize(kept);
	return r.with_value();
}

/// The rules at the ∧ (@p conj) or ∨ chain @p n: `F` when an ∧ chain is
/// decided, else @p n when no member changed, else the chain of the members
/// left.
/// @p norm normalizes a merged body; its errors reach its own report only.
/// @p deepest and @p uniform describe the `always` statements of the whole
/// formula (`drop_equal_and_absorbed_temporal_units`).
template <NodeType node, typename norm_t>
result<tref> simplify_temporal_chain(tref n, bool conj, norm_t& norm,
	int_t deepest, bool uniform)
{
	using tau = tree<node>;
	result<tref> r;
	const trefs ms = get_leaves<node>(n, conj ? tau::wff_and : tau::wff_or);
	trefs members = ms;
	TAU_TRY(const bool met_dual,
		drop_equal_and_absorbed_temporal_units<node>(members, conj,
			deepest, uniform));
	if (met_dual) return r.with_value(tau::_F());
	if (conj) {
		TAU_TRY(const bool contradicted,
			simplify_temporal_conjunction<node>(members, norm, deepest));
		if (contradicted) return r.with_value(tau::_F());
	} else {
		TAU_TRY_VOID(simplify_temporal_disjunction<node>(members));
	}
	if (members.size() == ms.size() && std::ranges::equal(members, ms))
		return r.with_value(n);
	return r.with_value(conj ? tau::build_wff_and(members)
		: tau::build_wff_or(members));
}

/** @internal @copydoc normalize_temporal_quantifiers @endinternal */
template <NodeType node, bool normalize_scopes>
result<tref> normalize_temporal_quantifiers(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "normalize_temporal_quantifiers/fm: " << LOG_FM(fm);
	// norm keeps returning a plain tref -- the tree walker below uses its
	// return value as the replacement node -- but merges each parts report
	// into r first, falling back to the argument only afterward; an error
	// it merged ends the function before a value is set.
	auto norm = [&r](tref arg) {
		if (!normalize_scopes) return arg;
		return r.merge_take(normalize_parts<node>(arg,
			normalize_non_temp<node>)).value_or(arg);
	};
	// A part without a future operator is read at step 0, as written; a
	// formula with no temporal operator is one clause body.
	TAU_TRY(fm, scope_temporal_layer<node>(fm));
	LOG_DEBUG << "Temporal layer scoped: " << LOG_FM(fm);
	// Full LTL operators manage their own temporal scope (kept in sync
	// with is_temporal_quantifier).
	auto is_ltl_op_node = [](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		return nt == tree<node>::wff_until
		    || nt == tree<node>::wff_release || nt == tree<node>::wff_weak_until
		    || nt == tree<node>::wff_since || nt == tree<node>::wff_trigger;
	};
	const bool had_ltl = tau::get(fm).find_top(is_ltl_op_node) != nullptr;
	if (had_ltl) {
		fm = norm(fm);
		if (r.has_error()) return r;
		if (tau::get(fm).find_top(is_ltl_op_node)) {
			// what another member of its chain implies goes all the same
			if (streams_read_step_t_only<node>(fm))
				fm = absorb_temporal_layer<node>(fm);
			LOG_DEBUG << "Formula has LTL operators, which keep"
				" their own temporal scope: temporal layer left as is";
			LOG_TRACE << "normalize_temporal_quantifiers/res: "
				<< LOG_FM(fm);
			return r.with_value(fm);
		}
		LOG_DEBUG << "Normalized parts left no LTL operator: "
			<< LOG_FM(fm);
	}
	if (!has_temp_var<node>(fm)) {
		LOG_DEBUG << "No temporal variable: one temporal-free part";
		// Placement drops the wrappers only of a formula without LTL
		// operators.
		if (had_ltl) fm = drop_temporal_wrappers<node>(fm);
		tref res = norm(fm);
		if (r.has_error()) return r;
		LOG_TRACE << "normalize_temporal_quantifiers/res: " << LOG_FM(res);
		return r.with_value(res);
	}
	auto unit = [&](tref n) {
		const bool st = is_child<node>(n, tau::wff_sometimes);
		const tref b = tau::trim2(n);
		const tref nb = norm(b);
		// Time-free, so it holds at no step or at every step.
		if (st && !has_temp_var<node>(nb))
			return tau::build_wff_always(nb);
		if (nb == b) return n;
		return st ? tau::build_wff_sometimes(nb)
			: tau::build_wff_always(nb);
	};
	// The temporal layer: the ∧/∨ structure above the temporal operators.
	auto layer = [](tref n, tref parent) {
		const auto& t = tau::get(n);
		if (t.is(tau::wff)) return !parent
			|| tau::get(parent).is(tau::wff_and)
			|| tau::get(parent).is(tau::wff_or);
		return parent && tau::get(parent).is(tau::wff)
			&& (t.is(tau::wff_and) || t.is(tau::wff_or));
	};
	// ¬G φ is F ¬φ and ¬F φ is G ¬φ, pushed down to the operators only.
	auto push = [](tref n) {
		return tau::get(n).is(tau::wff) ? push_negation_one_in<node>(n) : n;
	};
	// Split into clauses, an always starts at the deepest lookback of the
	// always statements of its clause, so a start never moves past
	// `deepest`, and moves at all only when the formula is not `uniform`.
	int_t deepest = 0;
	int_t shallowest = std::numeric_limits<int_t>::max();
	auto note = [&](tref q) {
		const int_t lb = get_deepest_lookback<node>(q);
		deepest = std::max(deepest, lb);
		shallowest = std::min(shallowest, lb);
		return false;
	};
	// Under a negation either operator can turn into an always.
	auto note_negated = [&](tref n) {
		return is_child_temporal_quantifier<node>(n) ? note(n) : true;
	};
	auto note_always = [&](tref n) {
		if (is_child<node>(n, tau::wff_always)) return note(n);
		if (is_child<node>(n, tau::wff_neg)) {
			pre_order<node>(n).visit_unique(note_negated);
			return false;
		}
		return !is_child<node>(n, tau::wff_sometimes);
	};
	pre_order<node>(fm).visit_unique(note_always);
	const bool uniform = shallowest >= deepest;
	auto up = [&](tref n, tref parent) -> tref {
		if (r.has_error() || !tau::get(n).is(tau::wff)) return n;
		// Past the LTL exit a temporal quantifier is an always or a
		// sometimes.
		if (is_child_temporal_quantifier<node>(n)) return unit(n);
		const bool conj = is_child<node>(n, tau::wff_and);
		if ((!conj && !is_child<node>(n, tau::wff_or))
			|| is_spine<node>(n, parent)) return n;
		// norm merges its errors into r without failing the chain's result.
		const auto res = r.merge_take(simplify_temporal_chain<node>(
			n, conj, norm, deepest, uniform));
		return r.has_error() ? n : *res;
	};
	tref res = pre_order<node>(fm).apply(push, layer, up);
	if (r.has_error()) return r;
	LOG_DEBUG << "Temporal layer simplified: " << LOG_FM(res);
	// Placement decided before the parts were normalized, so a wrapper can
	// outlive the last temporal variable.
	if (!has_temp_var<node>(res)) {
		// The walk normalized the body below the root wrappers.
		tref body = res;
		while (is_child_temporal_quantifier<node>(body))
			body = tau::trim2(body);
		const tref d = drop_temporal_wrappers<node>(body);
		if (d != body) body = norm(d);
		if (r.has_error()) return r;
		if (body != res) {
			res = body;
			LOG_DEBUG << "No temporal variable left: wrappers dropped: "
				<< LOG_FM(res);
		}
	}
	LOG_TRACE << "normalize_temporal_quantifiers/res: " << LOG_FM(res);
	return r.with_value(res);
}

// For a Boolean function f, Boole's expansion f(x) = x f(1) | x' f(0) makes
// the join of f over all x (`fex x f`) f(0) | f(1) and the meet (`fall x f`)
// f(0) & f(1). The rewrite is exact only for a Boolean body; arithmetic,
// casts, min/max and calls over x (whose bodies are not visible here) keep the
// quantifier. A call that does not hold x is a constant for it. Over
// bitvectors the solver then decides it bit by bit (bv_eval_node); a function
// reference left in the body declines there, and a closed residue over one is
// reported undecided.
// Post-order, so an inner fex/fall is gone before its enclosing one is checked.
/** @internal @copydoc eliminate_functional_quantifiers @endinternal */
template <NodeType node>
tref eliminate_functional_quantifiers(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_functional_quantifier<node>)) return fm;
	std::set<std::string> taken;
	for (tref v : tau::get(fm).select_all(is<node, tau::variable>))
		taken.insert(get_var_name<node>(v));
	size_t next = 0;
	auto fresh = [&](tref var) {
		std::string name;
		do name = "fq" + std::to_string(++next);
		while (taken.contains(name));
		taken.insert(name);
		return tau::build_variable(name, tau::get(var).get_ba_type());
	};
	auto is_non_boolean = [](tref n) {
		// a Boolean function of terms is as Boolean as they are
		if (tau::get(n).child_is(tau::application)) return false;
		switch (tau::get(n).get_type()) {
		case tau::bf_ref: case tau::bf_add: case tau::bf_sub:
		case tau::bf_mul: case tau::bf_div: case tau::bf_mod:
		case tau::bf_shr: case tau::bf_shl: case tau::bf_min:
		case tau::bf_max: case tau::bf_cast: case tau::bf_fex:
		case tau::bf_fall:
			return true;
		default: return false;
		}
	};
	auto f = [&](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return n;
		const auto& q = t[0];
		const bool ex = q.is(tau::bf_fex);
		if (!ex && !q.is(tau::bf_fall)) return n;
		tref var = q.first(), body = q.second();
		auto keeps = [&](tref m) {
			return is_non_boolean(m) && (!tau::get(m).is(tau::bf_ref)
				|| tau::get(m).find_top([var](tref v) {
					return tau::get(v) == tau::get(var); }));
		};
		if (tau::get(body).find_top(keeps)) {
			// Only a name that also occurs free in the formula can be
			// captured; leaving the rest alone keeps the pass idempotent.
			// select_all cannot count it: it visits equal subtrees once,
			// and a free and a bound occurrence of a name are equal.
			std::unordered_map<tref, bool> memo;
			std::function<bool(tref)> occurs_free = [&](tref m) {
				if (auto it = memo.find(m); it != memo.end())
					return it->second;
				const auto& mt = tau::get(m);
				bool found = mt == tau::get(var);
				if (!found && !((mt.is(tau::bf_fex) || mt.is(tau::bf_fall))
					&& tau::get(mt.first()) == tau::get(var)))
				{
					for (tref c : mt.children())
						if (occurs_free(c)) { found = true; break; }
				}
				return memo[m] = found;
			};
			if (!occurs_free(fm)) return n;
			tref nv = fresh(var);
			tref nb = tau::get(body).replace(var, nv);
			return ex ? tau::build_bf_fex(nv, nb)
				: tau::build_bf_fall(nv, nb);
		}
		const size_t type = find_ba_type<node>(var);
		tref at1 = tau::get(body).replace(var, tau::_1_trimmed(type));
		tref at0 = tau::get(body).replace(var, tau::_0_trimmed(type));
		return ex ? tau::build_bf_or(at0, at1)
			: tau::build_bf_and(at0, at1);
	};
	tref res = post_order<node>(fm).apply_unique(f);
	LOG_DEBUG << "Functional quantifiers fex/fall expanded by Boole's "
		"expansion: " << LOG_FM(res);
	return res;
}

/** @internal @copydoc decide_closed_functional_parts @endinternal */
template <NodeType node>
tref decide_closed_functional_parts(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_functional_quantifier<node>)) return fm;
	// the widest closed parts: a closed scope is asked whole, not the
	// atoms in it
	auto closed_part = [](tref n) {
		return (is_child_quantifier<node>(n) || is_atomic_fm<node>(n))
			&& get_free_vars<node>(n).empty()
			&& tau::get(n).find_top(is_functional_quantifier<node>)
			&& !tau::get(n).find_top([](tref m) {
				return is_temporal_quantifier<node>(m)
					|| tau::get(m).is(tau::capture); });
	};
	subtree_map<node, tref> decided;
	for (tref part : tau::get(fm).select_top(closed_part)) {
		auto answer = pack_decide_closed<node>(
			anti_prenexing::ask_detail::owning_type<node>(part), part);
		// The normal form is asked for, not a verdict: a part its owner
		// cannot read stays as it is, and a decision that needs the
		// verdict reports the cause.
		if (answer.has_error()) {
			LOG_DEBUG << "A closed part over a functional quantifier "
				"is left: " << answer.report();
			continue;
		}
		if (const std::optional<bool> v = std::move(answer)
			.value_or(std::nullopt))
				decided.emplace(part, *v ? tau::_T() : tau::_F());
	}
	return decided.empty() ? fm : rewriter::replace<node>(fm, decided);
}

// Assumes that the formula passed does not have temporal quantifiers
/// The UNKNOWN message recorded when a normalization passes its
/// `normalize-timeout` budget.
inline std::string normalize_timeout_message() {
	return "UNKNOWN: a normalization passed its time budget "
		"(normalize-timeout, "
		+ std::to_string(anti_prenexing::time_limit_sec)
		+ " s; 0 = unbounded), so no answer is given";
}

// The truth of the closed formula @p fm where one algebra owns all of it and
// decides it with a little work (closed_decision::quick): then nothing has to be
// pushed or eliminated. Ten numbers that all differ take a solver of bitvectors
// milliseconds, and their elimination one by one half a second. nullopt for any other
// formula, and for one without a quantifier, which only has to be simplified.
template <NodeType node>
std::optional<bool> quick_closed_truth(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.find_top(is_child_quantifier<node>)
		|| !get_free_vars<node>(fm).empty()
		|| t.find_top([](tref n) {
			return is_temporal_quantifier<node>(n) || tau::get(n).is(tau::ref)
				|| tau::get(n).is(tau::capture); })) return std::nullopt;
	const auto type = anti_prenexing::ask_detail::owning_type<node>(fm);
	if (!type || !pack_type_decides_closed_quickly<node>(type))
		return std::nullopt;
	// the atoms are widened: they are computed at the width of their types
	[[maybe_unused]] pack_own_width_scopes<node> own_widths;
	// a budget that the user set for one question and that ends this one leaves the
	// formula to the elimination
	time_budget_handled budget;
	auto holds = pack_decide_closed<node>(type, fm, closed_decision::quick);
	if (budget.ran_out()) return std::nullopt;
	// so does a formula that the algebra cannot read
	if (holds.has_error()) {
		LOG_DEBUG << "The quick closed decision failed: " << holds.report();
	}
	return std::move(holds).value_or(std::nullopt);
}

// This normalization will not perform the temporal normalization
/** @internal @copydoc normalize_non_temp @endinternal */
template <NodeType node>
result<tref> normalize_non_temp(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	// Guard against a nullptr ARGUMENT, not just a nullptr result: a
	// growing set of call sites feed one normalization's (possibly null)
	// result straight back in as another call's fm.
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	LOG_TRACE << "normalize_non_temp/fm: " << LOG_FM(fm);
	// Widening reads a constant as one, so the constants are merged first;
	// a complement whose bits depend on the width waits for the pass.
	fm = fuse_constants<node>(fm);
	// Widen before the cache lookup, so a cached result is keyed on the
	// widened formula; a BA's own width-cap violation returns nullptr
	// here and must propagate rather than crash downstream.
	TAU_TRY(fm, pack_widen_arithmetic<node>(fm));
	if (!fm) {
		return r.with_assert_check_error(code::internal_error,
			messages::non_temp_normalization_produced_no_formula);
	}
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	// A hit tells the first computation's messages again (see normalize).
	using report_cache_t = subtree_unordered_map<node, report>;
	static report_cache_t& report_cache
		= tau::template create_cache<report_cache_t>();
	if (auto it = cache.find(fm); it != cache.end()) {
		if (auto rit = report_cache.find(fm); rit != report_cache.end())
			r.report().append(rit->second);
		return r.with_assert_check_value(it->second);
	}
#endif // TAU_CACHE
	tref result;
	if (const auto holds = quick_closed_truth<node>(fm)) {
		result = *holds ? tau::_T() : tau::_F();
#ifdef TAU_CACHE
		cache.emplace(fm, result);
#endif // TAU_CACHE
		return r.with_assert_check_value(result);
	}
	std::string cut_off;
	{
		auto sg = r.open("anti_prenex");
		// The atoms are widened: from here on they are computed at the
		// width of their types.
		[[maybe_unused]] pack_own_width_scopes<node> own_widths;
		// `x | y = 0` and `x = 0 && y = 0` are one question from here on.
		auto pushed = pack_ask_over_carriers<node>(fm, [](tref asked) {
			return anti_prenexing::anti_prenex<node>(
				in_independent_parts<node>(asked)); });
		for (const auto& n : pushed.report().nodes()) {
			if (n.tag != code::warning) continue;
			if (node_attr_value(pushed.report(), n, label::limit)) {
				cut_off = normalize_timeout_message();
				break;
			}
			if (node_attr_value(pushed.report(), n, label::timeout)) {
				cut_off = pushed.report().str(n.key);
				break;
			}
		}
		TAU_TRY(result, std::move(pushed));
		result = decide_closed_functional_parts<node>(result);
	}
	result = off_marked_as<node>(fm, result);
	// ... and keep that width for the passes that read them again
	TAU_TRY(result, pack_pin_atom_widths<node>(result));
	LOG_DEBUG << "Quantifiers pushed and eliminated: " << LOG_FM(result);
	// NOTE: Do NOT add `tau::reget` here. It strips the explicit bitwidth
	// subtype from BV-typed nodes (io_vars and BV constants), causing
	// get_bv_size assertions downstream.
	// A quantifier left after a cut-off may be one an answer would have
	// removed: the unit of work ends undecided. With none left, another
	// route decided the formula.
	const bool undecided = !cut_off.empty() && tau::get(result).find_top(
		is_logical_or_functional_quant<node>);
	if (undecided) note_time_budget_exhausted(cut_off);
#ifdef TAU_CACHE
	// one left undecided is asked again: the next question may have more time
	if (!undecided) {
		cache.emplace(fm, result);
		keep_messages_for_hits(report_cache, fm, r.report());
		cache.emplace(result, result);
	}
#endif // TAU_CACHE
	LOG_TRACE << "normalize_non_temp/result: " << LOG_FM(result);
	return r.with_assert_check_value(result);
}

/**
 * @internal
 * @brief Collects all variable and capture nodes from tree node @p n using `select_top`.
 * @tparam node Tree node type.
 * @param n The root node to search within.
 * @return A flat list of all variable and capture sub-nodes found.
 * @endinternal
 */
template <NodeType node>
trefs get_vars_from_nso(tref n) {
	return tree<node>::get(n).select_top(is_var_or_capture<node>());
}

// Given a tref produce a number i such that the uninterpreted constant const_i is
// not present
/** @internal @copydoc get_new_uninterpreted_constant @endinternal */
template <NodeType node>
tref get_new_uninterpreted_constant(tref fm, const std::string& name, size_t type) {
	using tau = tree<node>;
	trefs uninter_consts
		= tau::get(fm).select_top(is<node, tau::uconst_name>);
	auto is_number = [](const std::string& s) static {
		if (s.empty()) return false;
		for (const char c : s)
			// isdigit wants the value as an unsigned char, so a
			// negative char does not reach it as a negative int.
			if (!std::isdigit(static_cast<unsigned char>(c))) return false;
		return true;
	};
	// build_bf_uconst("", name + id, type) stores the name as ":" + name + id
	// (see build_bf_uconst); only uconsts matching that exact prefix followed
	// by a numeric suffix belong to this family and should be numbered.
	const std::string prefix = ":" + name;
	std::set ids{ 0 };
	for (tref uninter_const : uninter_consts) {
		const auto& tmp = tau::get(uninter_const).get_string();
		if (tmp.size() <= prefix.size()
			|| tmp.compare(0, prefix.size(), prefix) != 0) continue;
		std::string id = tmp.substr(prefix.size());
		// An over-long user-written digit suffix (e.g.
		// :split99999999999999) does not fit int and is skipped.
		if (is_number(id))
			if (auto v = parse_whole_integer<int>(id)) ids.insert(*v);
	}
	// Process-wide floor per name family, combined with the per-fm scan
	// above: two calls minting from different formulas can never land on
	// the same numeral.
	static std::mutex mtx;
	static std::map<std::string, size_t> next_by_family;
	size_t local_next = static_cast<size_t>(*ids.rbegin()) + 1;
	size_t id_num;
	{
		std::lock_guard<std::mutex> lock(mtx);
		size_t& global_next = next_by_family[name];
		id_num = std::max(global_next, local_next);
		global_next = id_num + 1;
	}
	tref uninter_const = tau::build_bf_uconst("", name + std::to_string(id_num), type);
	return uninter_const;
}

/**
 * @internal
 * @brief Traverses @p n downward through single-child nodes to find a `ref` node.
 * @tparam node Tree node type.
 * @param n The node to start the search from.
 * @return The first `ref` node found, or `nullptr` if none exists.
 *
 * @par Example
 * @code{.cpp}
 * auto nso_rr = get_bf_nso_rr("h(X):tau := 1.", "h(Y)").value();
 * tref ref = get_ref<node_t>(nso_rr.main->get());
 * // tau::get(ref).to_str() == "h(Y)"
 *
 * tref fm_no_ref = get_nso_rr("x = 0.").value().main->get();
 * CHECK( get_ref<node_t>(fm_no_ref) == nullptr );
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref get_ref(tref n) {
	using tau = tree<node>;
	using tt = tau::traverser;
	auto ref = tt(n);
	while (ref && !ref.is(tau::ref)) ref = ref | tt::only_child;
	if (!ref || !ref.is(tau::ref)) return nullptr;
	return ref.value();
}

// LTL formulas (containing wff_sometimes / wff_until / wff_release /
// wff_weak_until / wff_since / wff_trigger) are handled by
// the LTL(ABA) pipeline and bypass the safety pipeline entirely, so they are exempt from this check.
/** @internal @copydoc has_no_boolean_combs_of_models @endinternal */
template <NodeType node>
result<bool> has_no_boolean_combs_of_models(tref n) {
	using tau = tree<node>;
	result<bool> r;
	if (!n) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// LTL formulas are routed to is_ltl_aba_realizable; don't reject them here.
	auto is_ltl_op = [](tref x) {
		const auto& t = tau::get(x);
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		return nt == tau::wff_sometimes || nt == tau::wff_until
		    || nt == tau::wff_release || nt == tau::wff_weak_until
		    || nt == tau::wff_since || nt == tau::wff_trigger;
	};
	bool ok = true;
	if (!tau::get(n).find_top(is_ltl_op)) {
		const auto& fm = tau::get(n);
		if (is<node>(fm.first(), tau::wff_always)) {
			// check that there is no wff_always or wff_sometimes in the subtree
			if (fm[0][0].find_top(is<node, tau::wff_always>))
				ok = false;
			else if (fm[0][0].find_top(is<node, tau::wff_sometimes>))
				ok = false;
		} else {
			if (fm.find_top(is<node, tau::wff_always>))
				ok = false;
			else if (fm.find_top(is<node, tau::wff_sometimes>))
				ok = false;
		}
	}
	return r.with_assert_check_value(ok);
}

/**
 * @internal
 * @brief Whether `normalize_non_temp` decided a formula.
 *
 * The predicates below all normalize a closed formula and read the result as
 * `T` or `F`. That is not guaranteed: a closed bitvector scope the solver cannot
 * settle -- cvc5 answering `unknown`, or a translation failure such as an
 * unresolved `wff_ref` inside bv arithmetic -- comes back with its quantifier
 * intact, and `is_bv_solvable_formula` does not reject it because it inspects
 * only `variable` nodes. So does a temporal operator directly inside a
 * quantifier scope (e.g. `all b (always b != c)`), which no case split on `b`
 * settles (see `complete_quantifier_elimination`'s doc comment): `normalize`
 * removes such a quantifier where it moves it under `always` (`all`) or
 * `sometimes` (`ex`), or expands it over a type of finitely many values
 * (eliminate_quantifiers_over_time), but `normalize_non_temp` reads no
 * temporal operator. Such an input is user-reachable.
 *
 * A negative answer is no conservative reading of an undecided formula: read
 * by `sat` it is F for a satisfiable formula, read by `valid` it is T for a
 * falsifiable one, read as "not equivalent" it lets a fixed-point search
 * open a new class for a value it has seen, and lets a splitter search take
 * a candidate equivalent to the formula it splits. Every predicate below
 * (`is_non_temp_nso_satisfiable`, `is_non_temp_nso_unsat`, `is_nso_impl`,
 * `are_nso_equivalent`) therefore turns an undecided formula into an error,
 * the third state of `result<bool>`, which its caller passes on: the
 * user's error of `refuse_unresolved_calls` when the formula left holds a
 * call no definition applies to, which has no meaning to decide (the
 * equivalence reads such a call over its meanings first,
 * read_unresolved_calls), and an UNKNOWN otherwise.
 *
 * A time constraint (`[t > 3]`) left in the result is no decision either:
 * the callers read the result as `T` or `F` only, so `sat` would read it as
 * F and `unsat` as "not F" for the same formula. A constraint is resolved
 * before a question gets here (evaluated at a time point or turned into a
 * flag stream), so one that survives is a broken contract: undecided_code
 * names it an internal error.
 * @tparam node Tree node type.
 * @param who Name of the calling predicate, for the log line.
 * @param normalized The normalized formula to check.
 * @return `true` if the formula was decided (`T` or `F`); `false`
 * otherwise, after a debug line: the caller carries the diagnostic in its
 * report.
 * @endinternal
 */
template <NodeType node>
bool check_decided(const char* who, tref normalized) {
	const auto& t = tree<node>::get(normalized);
	if (t.equals_T() || t.equals_F()) return true;
	LOG_DEBUG << "Normalization could not decide " << LOG_FM(normalized)
		<< ", " << who << " reports it undecided";
	return false;
}

// The code of the error of a predicate whose normalization left the formula
// undecided: an internal error when a time constraint survived, which the
// callers resolve before asking (see check_decided), a solver error
// otherwise.
template <NodeType node>
code undecided_code(tref normalized) {
	using tau = tree<node>;
	return tau::get(normalized).find_top(is<node, tau::constraint>)
		? code::internal_error : code::solver_error;
}

// The error of a predicate whose normalization left the formula undecided,
// with the "UNKNOWN:" prefix of the other no-verdict errors (messages::unknown_*).
template <NodeType node>
std::string undecided_message(const char* what, tref normalized) {
	// A time constraint is resolved before a non-temporal question is
	// asked: one left is a broken contract (undecided_code), not UNKNOWN.
	if (tree<node>::get(normalized).find_top(
		is<node, tree<node>::constraint>))
		return "a time constraint reached a non-temporal decision "
			"unresolved, in " + tree<node>::get(normalized).to_str()
			+ "; " + what + " is not given";
	// a refused tau constant is why, when the undecided formula still
	// holds a tau constant: a refusal the user can act on, not an
	// UNKNOWN. A refusal noted for another atom leaves this one UNKNOWN.
	if (holds_tau_value<node>(normalized))
		if (auto refusal = take_nested_tau_refusal_message()) return *refusal;
	std::stringstream ss;
	ss << "UNKNOWN: normalization could not decide "
		<< tree<node>::get(normalized).to_str() << "; " << what
		<< " could not be decided";
	// a type that knows what to try says so
	if (const std::string hint = pack_undecided_hint<node>(normalized);
		!hint.empty()) ss << ": " << hint;
	return ss.str();
}

// The error of a constant left in @p normalized, a formula normalization
// did not decide (not T, F or a constraint), whose own decision failed for
// a reason other than an unsupported case (a missing tool, an internal
// error, a decision that gave up): that failure is why there is no
// verdict. Its report is merged into @p r, and the caller passes it on in
// place of the undecided message. The comparison hooks leave the atom of
// such a constant as it is and keep only a nested tau refusal of its
// failure (wff_eq_cte, wff_neq_cte), so its decision is asked again here;
// a decision that succeeded is cached by its algebra. A failure that holds
// an unsupported case (a constant whose emptiness depends on an
// uninterpreted constant without a condition given, a refused nested tau
// constant) keeps the undecided message, which names a refusal. False
// when no constant failed so.
template <NodeType node, typename T>
bool merge_constant_failure(tref normalized, result<T>& r) {
	using tau = tree<node>;
	const auto& t = tau::get(normalized);
	if (t.equals_T() || t.equals_F()
		|| t.find_top(is<node, tau::constraint>)) return false;
	for (tref c : t.select_all([](tref n) {
		return tau::get(n).is_ba_constant(); }))
	{
		auto zero = node::ba::is_zero(tau::get(c).get_ba_constant());
		if (zero.has_value()
			|| report_has_code(zero.report(), code::unsupported_operation))
			continue;
		(void)r.merge_take(std::move(zero));
		return true;
	}
	return false;
}

// Shape-gated shortcut for is_non_temp_nso_satisfiable: a conjunction of
// comparisons each equating/dis-equating one free `capture` variable to its
// algebra's own zero. Existential closure distributes over such a
// conjunction, so it is unsatisfiable only if some capture carries both
// `=0` and `!=0`. That holds in a Boolean algebra, which has 0 and an
// element besides it; a variable of a non-ABA omega-categorical type is a
// point, which its algebra decides. Any other shape or type returns nullopt
// (bail to the general path).
template <NodeType node>
std::optional<bool> lean_capture_conjunction_sat(tref n) {
	using tau = tree<node>;
	subtree_map<node, std::pair<bool, bool>> seen; // var -> (saw =0, saw !=0)

	std::function<bool(tref)> walk = [&](tref f) -> bool {
		const auto& t = tau::get(f);
		if (t.equals_T()) return true;
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		if (nt == tau::wff_and)
			return walk(t[0].first()) && walk(t[0].second());
		if (nt != tau::bf_eq && nt != tau::bf_neq) return false;
		trefs fv = get_free_vars<node>(f);
		if (fv.size() != 1 || !tau::get(fv[0]).is(tau::capture)) return false;
		const size_t type = find_ba_type<node>(f);
		if (pack_type_is_non_aba_omcat<node>(type)) return false;
		tref var = fv[0];
		// get_free_vars names the capture node; an operand is the `bf`
		// above it.
		tref lhs = t[0].first(), rhs = t[0].second();
		bool var_is_lhs = tau::subtree_equals(tau::trim(lhs), var);
		bool var_is_rhs = tau::subtree_equals(tau::trim(rhs), var);
		if (var_is_lhs == var_is_rhs) return false; // not a bare-var compare
		tref other = var_is_lhs ? rhs : lhs;
		if (!tau::subtree_equals(other, tau::_0(type)))
			return false;
		auto& [eq, neq] = seen[var];
		(nt == tau::bf_eq ? eq : neq) = true;
		return true;
	};
	if (!walk(n)) return std::nullopt;
	for (auto& [var, flags] : seen)
		if (flags.first && flags.second) return false; // x=0 and x!=0
	return true;
}

// The existential closure of n over its free variables and captures. A
// capture is an unknown as a variable is, and lean_capture_conjunction_sat
// reads it so; the binders take variables only, so each capture becomes a
// fresh variable of the type of the term it stands for. A projection can
// keep uninterpreted constants free.
template <NodeType node>
tref existential_closure(tref n, bool close_constants = true) {
	using tau = tree<node>;
	const trefs free_vars = get_free_vars<node>(n);
	trefs vars;
	subtree_map<node, tref> fresh;
	for (tref v : free_vars) {
		if (!close_constants && tau::get(v).child_is(tau::uconst_name))
			continue;
		if (!tau::get(v).is(tau::capture)) {
			vars.push_back(v);
			continue;
		}
		// A capture may be untyped; the `bf` above it carries the type.
		size_t type = tau::get(v).get_ba_type();
		if (!type)
			if (tref b = tau::get(n).find_top([&v](tref m) {
				return tau::get(m).is(tau::bf)
					&& tau::subtree_equals(tau::trim(m), v); }))
				type = tau::get(b).get_ba_type();
		tref var = tau::build_variable(type);
		fresh.emplace(v, var);
		vars.push_back(var);
	}
	if (!fresh.empty()) n = rewriter::replace<node>(n, fresh);
	return tau::build_wff_ex_many(vars, n);
}

// Both the normalizer and the data game close formulas over rigid names.
// Discard a branch only when its guards are known to be inconsistent.
template <NodeType node>
tref expose_closure_guards(tref fm) {
	return expose_parameter_guards<node>(fm, [](tref held) {
		auto test = normalize_non_temp<node>(existential_closure<node>(held));
		return test.has_value() && tree<node>::get(test.value()).equals_F();
	});
}

// A binder reaches the visible occurrences of a name only. Eliminate the
// ordinary variables with the parameters fixed, then bring rigid tests out
// of the remaining values before closing over their names.
template <NodeType node>
result<tref> normalize_parameter_closure(tref fm, bool universal) {
	using tau = tree<node>;
	auto close = [&](tref f, bool constants) {
		if (!universal) return existential_closure<node>(f, constants);
		trefs vars;
		for (tref v : get_free_vars<node>(f))
			if (constants || !tau::get(v).child_is(tau::uconst_name))
				vars.push_back(v);
		return tau::build_wff_all_many(vars, f);
	};
	if (!tau::get(fm).find_top(is_child<node, tau::ba_constant>)
		|| parameters_in_values<node>(fm, true).empty())
		return normalize_non_temp<node>(close(fm, true));

	result<tref> r;
	TAU_TRY(tref projected, normalize_non_temp<node>(close(fm, false)));
	if (tau::get(projected).equals_T() || tau::get(projected).equals_F())
		return r.with_value(projected);
	if (!parameters_in_values<node>(projected, true).empty()) {
		// a label of a value, in a run's step (map_parameters)
		if (run_values_depth > 0)
			return normalize_non_temp<node>(close(fm, true));
		tref exposed = expose_closure_guards<node>(projected);
		if (exposed != projected) {
			TAU_TRY(projected, normalize_non_temp<node>(exposed));
		}
		// No visible binder can specialize an occurrence still in a value.
		if (!parameters_in_values<node>(projected).empty())
			return r.with_error(code::unsupported_operation,
				"a value still depends on an uninterpreted constant "
				"after eliminating the other variables");
	}
	TAU_TRY(tref normalized, normalize_non_temp<node>(close(projected, true)));
	return r.with_value(normalized);
}

template <NodeType node>
result<tref> normalize_existential_closure(tref fm) {
	return normalize_parameter_closure<node>(fm, false);
}

template <NodeType node>
result<tref> normalize_universal_closure(tref fm) {
	return normalize_parameter_closure<node>(fm, true);
}

/** @internal @copydoc is_non_temp_nso_satisfiable @endinternal */
template <NodeType node>
result<bool> is_non_temp_nso_satisfiable(tref n) {
	using tau = tree<node>;
	result<bool> r;
	if (!n) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}

	const auto& fm = tau::get(n);
	DBG(assert(!fm.find_top(is<node, tau::wff_always>));)
	DBG(assert(!fm.find_top(is<node, tau::wff_sometimes>));)

	LOG_TRACE << "is_non_temp_nso_satisfiable/n: " << LOG_FM(n);
	auto lean = lean_capture_conjunction_sat<node>(n);
	if (lean && !lean_decide_crosscheck_param) {
		LOG_DEBUG << "Decided by the capture conjunction shortcut, "
			"satisfiable: " << LOG_VAL(*lean);
		return r.with_assert_check_value(*lean);
	}

	TAU_TRY_OR(tref normalized,
		normalize_existential_closure<node>(n),
		code::internal_error, "non-temporal normalization failed");
	if (merge_constant_failure<node>(normalized, r))
		return pass_on_no_verdict(r);

	LOG_DEBUG << "Existential closure normalized to: " << LOG_FM(normalized);

	if (!check_decided<node>("is_non_temp_nso_satisfiable", normalized)) {
		// a call left undecided has no definition (refuse_unresolved_calls)
		TAU_TRY(normalized, refuse_unresolved_calls<node>(normalized));
		TAU_TRY(normalized, refuse_value_as_formula<node>(normalized, true));
		return r.with_error(undecided_code<node>(normalized),
			undecided_message<node>("satisfiability", normalized));
	}

	bool full = tau::get(normalized).equals_T();
	if (lean && *lean != full) {
		return r.with_error(code::internal_error,
			"the lean capture-conjunction shortcut disagreed with "
			"the full normalization",
			{{label::value, truncate_for_message(fm.to_str())}});
	}
	LOG_TRACE << "is_non_temp_nso_satisfiable/full: " << LOG_VAL(full);
	return r.with_assert_check_value(full);
}

/** @internal @copydoc is_non_temp_nso_unsat @endinternal */
template <NodeType node>
result<bool> is_non_temp_nso_unsat(tref n) {
	result<bool> r;
	using tau = tree<node>;
	if (!n) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	DBG(assert(!tau::get(n).find_top(is<node, tau::wff_always>));)
	DBG(assert(!tau::get(n).find_top(is<node, tau::wff_sometimes>));)

	LOG_TRACE << "is_non_temp_nso_unsat/n: " << LOG_FM(n);
	TAU_TRY_OR(tref normalized,
		normalize_existential_closure<node>(n),
		code::internal_error, "non-temporal normalization failed");
	if (merge_constant_failure<node>(normalized, r))
		return pass_on_no_verdict(r);
	LOG_DEBUG << "Existential closure normalized to: " << LOG_FM(normalized);
	if (!check_decided<node>("is_non_temp_nso_unsat", normalized)) {
		// a call left undecided has no definition (refuse_unresolved_calls)
		TAU_TRY(normalized, refuse_unresolved_calls<node>(normalized));
		TAU_TRY(normalized, refuse_value_as_formula<node>(normalized, true));
		return r.with_error(undecided_code<node>(normalized),
			undecided_message<node>("unsatisfiability", normalized));
	}
	LOG_TRACE << "is_non_temp_nso_unsat/result: "
		<< LOG_VAL(tau::get(normalized).equals_F());
	return r.with_assert_check_value(tau::get(normalized).equals_F());
}

// Defined with is_nso_impl below.
template <NodeType node>
result<bool> nso_impl(tref n1, tref n2, const char* who);

// Defined below.
template <NodeType node>
bool registered_def_rewrites(tref fm);

// The relations of the recurrence whose values calculate_fixed_point
// compares that a rule fixes at some arguments (`g[n](0) := T`, or one
// handing a parameter to such a relation): set while it compares two
// values. Their calls stand for no function the comparison may choose, so
// no meaning of the calls is tried for them (read_unresolved_calls).
inline thread_local const std::set<rr_sig>* fixed_point_patterned = nullptr;

struct fixed_point_patterned_scope {
	const std::set<rr_sig>* saved;
	explicit fixed_point_patterned_scope(const std::set<rr_sig>* p)
		: saved(fixed_point_patterned) { fixed_point_patterned = p; }
	~fixed_point_patterned_scope() { fixed_point_patterned = saved; }
	fixed_point_patterned_scope(const fixed_point_patterned_scope&) = delete;
	fixed_point_patterned_scope& operator=(
		const fixed_point_patterned_scope&) = delete;
};

// The calls no rule resolves in two terms or two formulas (a recurrence
// without base rules leaves its first calls, `g[0](y)` or `p[0](x)`):
// values the formulas do not fix, which normalization keeps as opaque terms
// and cannot quantify over. The two are the same when they are for every
// meaning of the functions called. Two readings decide that:
// - by_call replaces each distinct call (the same tree) by a fresh variable
//   of its type, a predicate call by the atom `v = 0` over a fresh variable
//   v of tau (true or false as v is 0 or not). The same in it means the same
//   for every meaning, as long as no binder (a quantifier or a temporal
//   operator) gives a call another value at each binding.
// - meanings each give every function called one meaning that a function
//   may have: first each function constant (one fresh variable per name,
//   indexes and type), then each function the projection onto its k-th
//   argument (`g(t, ...)` is t, `p(t, ...)` is t = 0), or its constant where
//   it has no such argument, then each call without an index a loop, whose
//   value is what its `fallback` says. Different in one of them means different.
//   None is made when a call is of a relation a rule fixes at some
//   arguments (fixed_point_patterned), whose meaning is not free.
// - by_corner reads each call as the Boolean function of its arguments it
//   is: g(t) = g(0)t' | g(1)t, and over all k arguments the join of
//   g(c) & (each t_i or t_i' as c_i is 1 or 0) over the corners c of
//   {0,1}^k. The value of a function at a corner is the one thing a meaning
//   chooses, and it may choose any element of the algebra (a constant term),
//   so each function and corner is one fresh variable of its type. It is
//   made when every call is of a function (no predicate) of an algebra
//   with a complement (no order), on arguments of its own type that hold
//   no call, at most anti_prenexing::max_corner_args of them, when none has
//   a `fallback`, which is the value at the arguments where it loops, when no
//   binder gives a call another value at each binding, and when the meaning
//   is free (no fixed_point_patterned relation). Each of its valuations is a
//   meaning, so its "different" is exact; its "same" is exact too where no
//   type called has arithmetic (corner_same), whose functions need not be
//   Boolean (anti_prenex/normalisers/corners.h). Where it is not exact,
//   inexact names why, for the error of a question nothing else settles.
// A call a registered definition rewrites is no unresolved call: then no
// reading is made (has_calls false).
template <NodeType node>
struct unresolved_call_readings {
	bool has_calls = false;
	bool binders = false;
	// some function is called on two different arguments
	bool shared = false;
	tref a_by_call = nullptr, b_by_call = nullptr;
	tref a_by_corner = nullptr, b_by_corner = nullptr;
	// the "same" of the reading by corners holds for every meaning
	bool corner_same = true;
	const char* inexact = nullptr;
	std::vector<std::pair<tref, tref>> meanings;
};

template <NodeType node>
unresolved_call_readings<node> read_unresolved_calls(tref n1, tref n2) {
	using tau = tree<node>;
	using tt = tau::traverser;
	unresolved_call_readings<node> cr;
	auto is_call = is_definition_call<node>;
	trefs calls;
	{
		subtree_set<node> seen;
		for (tref n : { n1, n2 })
			for (tref c : tau::get(n).select_top(is_call))
				if (seen.insert(c).second) calls.push_back(c);
	}
	if (calls.empty()) return cr;
	for (tref c : calls)
		if (registered_def_rewrites<node>(c)) return cr;
	cr.has_calls = true;
	auto binder = [](tref n) {
		return is_logical_or_functional_quant<node>(n)
			|| is_temporal_quantifier<node>(n);
	};
	cr.binders = tau::get(n1).find_top(binder) != nullptr
		|| tau::get(n2).find_top(binder) != nullptr;
	std::set<std::string> taken;
	for (tref n : { n1, n2 })
		for (tref v : tau::get(n).select_all(is<node, tau::variable>))
			taken.insert(get_var_name<node>(v));
	size_t next = 0;
	auto fresh = [&](size_t type) {
		std::string name;
		do name = "rc" + std::to_string(++next);
		while (taken.contains(name));
		taken.insert(name);
		return tau::build_bf_variable(name, type);
	};
	struct call_info {
		bool predicate;
		size_t type;
		trefs args; // the bf of each argument
		tref constant; // the fresh variable of its function
		// its value where its function loops, nullptr when that is a call
		tref in_loop;
	};
	std::vector<call_info> info;
	subtree_map<node, tref> by_call;
	std::map<std::tuple<rr_sig, std::string, size_t>, tref> of_function;
	// the first and the last value of the loop of a function, any two values
	std::map<std::pair<tref, bool>, tref> end_of_loop;
	bool free_meaning = true, fallback = false;
	size_t arity = 0;
	for (tref c : calls) {
		call_info ci;
		ci.predicate = tau::get(c)[0].is(tau::wff_ref);
		ci.type = ci.predicate ? tau_type_id<node>()
			: tau::get(c).get_ba_type();
		tref var = fresh(ci.type);
		by_call.emplace(c, ci.predicate ? tau::build_bf_eq_0(var) : var);
		tref ref = tt(c) | tt::first | tau::ref | tt::ref;
		const rr_sig sig = get_rr_sig<node>(ref);
		if (fixed_point_patterned && fixed_point_patterned->contains(sig))
			free_meaning = false;
		tref offsets = tt(ref) | tau::offsets | tt::ref;
		const std::tuple<rr_sig, std::string, size_t> key{ sig,
			offsets ? TAU_TO_STR(offsets) : std::string(), ci.type };
		auto it = of_function.find(key);
		if (it == of_function.end())
			it = of_function.emplace(key, fresh(ci.type)).first;
		else cr.shared = true;
		ci.constant = it->second;
		auto value = [&](tref v) {
			return ci.predicate ? tau::build_bf_eq_0(v) : v; };
		const tref otherwise = tt(ref) | tau::fp_fallback | tt::first | tt::ref;
		fallback = fallback || otherwise;
		if (offsets) ci.in_loop = value(ci.constant);
		else if (!otherwise)
			ci.in_loop = ci.predicate ? tau::_F() : tau::_0(ci.type);
		else if (has_fallback<node>(ref)) ci.in_loop =
			tau::get(otherwise).is(ci.predicate ? tau::wff : tau::bf)
				&& !tau::get(otherwise).find_top(is_call)
			? otherwise : nullptr;
		else {
			tref& end = end_of_loop[{ ci.constant,
				tau::get(otherwise).is(tau::first_sym) }];
			if (!end) end = fresh(ci.type);
			ci.in_loop = value(end);
		}
		for (tref arg : (tt(ref) | tau::ref_args || tau::ref_arg).values())
			if (tau::get(arg).children_size() == 1
				&& tau::get(arg)[0].is(tau::bf))
					ci.args.push_back(tau::get(arg).first());
			else ci.args.push_back(nullptr);
		arity = std::max(arity, ci.args.size());
		info.push_back(std::move(ci));
	}
	cr.a_by_call = rewriter::replace<node>(n1, by_call);
	cr.b_by_call = rewriter::replace<node>(n2, by_call);
	// the reading by corners, where it is made (see above)
	if (cr.binders) cr.inexact = "a quantifier or a temporal operator "
		"binds a variable the calls may read";
	else if (!free_meaning) cr.inexact = "a rule fixes the relation "
		"called at some arguments";
	else if (fallback) cr.inexact = "a call has a fallback";
	for (size_t i = 0; !cr.inexact && i != calls.size(); ++i) {
		const call_info& ci = info[i];
		if (ci.predicate) cr.inexact = "a predicate is called, and a "
			"predicate is not fixed by its values at 0 and 1";
		else if (!anti_prenexing::has_corners<node>(ci.type))
			cr.inexact = "a call is of a type whose terms have no "
				"complement";
		else if (ci.args.size() > anti_prenexing::max_corner_args)
			cr.inexact = "a call has more than 6 arguments";
		else for (tref arg : ci.args) {
			if (!arg || tau::get(arg).find_top(is_call)
				|| !(tau::get(arg).equals_0()
					|| tau::get(arg).equals_1()
					|| tau::get(arg).get_ba_type() == ci.type))
			{
				cr.inexact = "an argument of a call holds a call or "
					"is of another type than the call";
				break;
			}
		}
	}
	if (!cr.inexact) {
		std::map<std::pair<tref, size_t>, tref> corner_value;
		subtree_map<node, tref> by_corner;
		for (size_t i = 0; i != calls.size(); ++i) {
			const call_info& ci = info[i];
			by_corner.emplace(calls[i], anti_prenexing::over_corners<
				node>(ci.args, [&](size_t c) {
					tref& v = corner_value[{ ci.constant, c }];
					if (!v) v = fresh(ci.type);
					return v;
				}));
			// a function of such a type need not be Boolean: the
			// reading's "same" does not range over its meanings
			if (!anti_prenexing::is_read_at_corners<node>(ci.type))
				cr.corner_same = false;
		}
		cr.a_by_corner = rewriter::replace<node>(n1, by_corner);
		cr.b_by_corner = rewriter::replace<node>(n2, by_corner);
		if (!cr.corner_same) cr.inexact = "a call is of a type with "
			"arithmetic, whose functions need not be Boolean";
	}
	if (!free_meaning) return cr;
	// meaning 0: every function constant; meaning k: the projection onto
	// argument k where the call has one of a fitting type
	for (size_t k = 0; k <= arity; ++k) {
		subtree_map<node, tref> meaning;
		bool projects = k == 0;
		for (size_t i = 0; i != calls.size(); ++i) {
			const call_info& ci = info[i];
			tref value = ci.predicate ? tau::build_bf_eq_0(ci.constant)
				: ci.constant;
			if (k > 0 && k <= ci.args.size() && ci.args[k - 1]) {
				tref arg = ci.args[k - 1];
				const size_t at = tau::get(arg).get_ba_type();
				if (ci.predicate && at
					&& !pack_type_is_non_aba_omcat<node>(at))
					value = tau::build_bf_eq_0(arg), projects = true;
				else if (!ci.predicate && at && at == ci.type)
					value = arg, projects = true;
			}
			meaning.emplace(calls[i], value);
		}
		if (!projects) continue;
		cr.meanings.emplace_back(rewriter::replace<node>(n1, meaning),
			rewriter::replace<node>(n2, meaning));
	}
	if (fallback && std::ranges::all_of(info, &call_info::in_loop)) {
		subtree_map<node, tref> loops;
		for (size_t i = 0; i != calls.size(); ++i)
			loops.emplace(calls[i], info[i].in_loop);
		cr.meanings.emplace_back(rewriter::replace<node>(n1, loops),
			rewriter::replace<node>(n2, loops));
	}
	return cr;
}

// Decides whether n1 and n2 are the same for every meaning of the calls no
// rule resolves in them, by `same` over the readings above. The reading by
// corners, where it is made, is exact for "different", and for "the same"
// where corner_same holds: such an answer is the answer. Otherwise
// the same in the reading by call (with no binder) is the same, different
// in one of the meanings is different. When a function is called on two arguments
// (`g[0](y)` and `g[0](0)y'|g[0](1)y`), the two as they stand are also
// asked: the normalizer reads a call as a Boolean function of its
// arguments, and "the same" from it holds for every meaning (its
// "different" is not taken: it does not range over the meanings). What none
// of these settles is an error naming the two.
template <NodeType node, typename F>
result<bool> same_over_unresolved_calls(tref n1, tref n2,
	const unresolved_call_readings<node>& cr, const char* what, F&& same)
{
	result<bool> r;
	// the first question left undecided, the error when nothing settles
	std::optional<result<bool>> undecided;
	auto ask = [&](tref a, tref b) -> std::optional<bool> {
		auto d = same(a, b);
		if (d.has_value()) return d.value();
		if (!undecided) undecided.emplace(std::move(d));
		return std::nullopt;
	};
	if (cr.a_by_corner) {
		LOG_DEBUG << "Calls read as Boolean functions by their corners: "
			<< LOG_FM(cr.a_by_corner) << " and " << LOG_FM(cr.b_by_corner);
		auto d = same(cr.a_by_corner, cr.b_by_corner);
		if (!d.has_value()) undecided.emplace(std::move(d));
		else {
			const bool eq = d.value();
			r.merge(std::move(d));
			if (!eq || cr.corner_same) return r.with_value(eq);
		}
	}
	if (!cr.binders) {
		LOG_DEBUG << "Calls read as variables, one per call: "
			<< LOG_FM(cr.a_by_call) << " and " << LOG_FM(cr.b_by_call);
		if (auto eq = ask(cr.a_by_call, cr.b_by_call)) {
			if (*eq) return r.with_value(true);
			// each function called once: the constant meaning is this
			// reading, and tells the two apart
			if (!cr.shared && !cr.meanings.empty())
				return r.with_value(false);
		}
	}
	if (cr.shared || cr.binders) {
		auto as_they_stand = same(n1, n2);
		if (as_they_stand.has_value() && as_they_stand.value()) {
			LOG_DEBUG << "The same as they stand";
			return r.with_value(true);
		}
	}
	for (const auto& [a, b] : cr.meanings) {
		LOG_DEBUG << "Calls given one meaning: " << LOG_FM(a)
			<< " and " << LOG_FM(b);
		if (auto eq = ask(a, b); eq && !*eq) return r.with_value(false);
	}
	if (undecided) r.merge(std::move(*undecided));
	return r.with_error(code::solver_error, std::string("the ") + what
		+ " could not be decided: the two read calls no rule resolves, "
		"and no meaning of those calls tried tells them apart"
		+ (cr.inexact ? std::string(", and they are not read exactly as "
			"Boolean functions of their arguments: ") + cr.inexact
			: std::string()),
		{{label::value, truncate_for_message(TAU_TO_STR(n1) + " and "
			+ TAU_TO_STR(n2))}});
}

// An implication left undecided is an error, not "not equivalent": the
// splitter would take a candidate equivalent to the formula it splits, and
// calculate_fixed_point would open a class for a value it has seen.
/** @internal @copydoc are_nso_equivalent @endinternal */
template <NodeType node>
result<bool> are_nso_equivalent(tref n1, tref n2) {
	using tau = tree<node>;
	result<bool> r;
	LOG_TRACE << "are_nso_equivalent/n1: " << LOG_FM(n1);
	LOG_TRACE << "are_nso_equivalent/n2: " << LOG_FM(n2);

	// If this method is called on a formula that has Boolean combinations of models, it is used incorrectly
	DBG(
		assert([&] {
			auto no_bool_combs = [](tref n) {
				auto nr = has_no_boolean_combs_of_models<node>(n);
				return nr.has_value() && nr.value();
			};
			return no_bool_combs(n1) && no_bool_combs(n2);
		}());
	)

	const auto& t1 = tau::get(n1);
	const auto& t2 = tau::get(n2);
	if (t1[0].is(tau::wff_always)) n1 = t1[0].first();
	if (t2[0].is(tau::wff_always)) n2 = t2[0].first();

	if (tau::get(n1) == tau::get(n2)) {
		LOG_DEBUG << "Equivalent: the formulas are identical";
		return r.with_value(true);
	}

	// Each direction is decided per connected component, as is_nso_impl
	// decides it. An implication that cannot be decided is the error of
	// the answer, naming the implication.
	auto equivalent = [](tref m1, tref m2) -> result<bool> {
		result<bool> er;
		auto implies = [&er](tref a, tref b) -> std::optional<bool> {
			auto holds = nso_impl<node>(a, b, "are_nso_equivalent");
			if (!holds.has_value()) {
				er.merge(std::move(holds));
				er.error(code::solver_error, "the equivalence could "
					"not be decided: an implication between the "
					"formulas stayed undecided",
					{{label::value, truncate_for_message(TAU_TO_STR(
						tau::build_wff_imply(a, b)))}});
				return std::nullopt;
			}
			const bool v = holds.value();
			er.merge(std::move(holds));
			return v;
		};
		auto forward = implies(m1, m2);
		if (!forward) return er;
		if (!*forward) {
			LOG_DEBUG << "Not equivalent: the first formula does not "
				"imply the second";
			return er.with_value(false);
		}
		auto backward = implies(m2, m1);
		if (!backward) return er;
		LOG_DEBUG << "Both implications decided, equivalent: "
			<< LOG_VAL(*backward);
		return er.with_value(*backward);
	};

	// A call no rule resolves is an opaque value (see
	// read_unresolved_calls): the formulas are equivalent when they are
	// for every meaning of the calls. Compared as they stand, a predicate
	// call left the normalization undecided, and a different tree was
	// read as "not equivalent".
	const auto calls = read_unresolved_calls<node>(n1, n2);
	if (calls.has_calls) {
		TAU_TRY(bool eq, same_over_unresolved_calls<node>(n1, n2, calls,
			"equivalence", equivalent));
		LOG_TRACE << "are_nso_equivalent/res: " << LOG_VAL(eq);
		return r.with_value(eq);
	}
	TAU_TRY(bool eq, equivalent(n1, n2));
	LOG_TRACE << "are_nso_equivalent/res: " << LOG_VAL(eq);
	return r.with_value(eq);
}

/// Declared for are_rounds_equal; documented in satisfiability.h.
template <NodeType node>
result<bool> are_equal_at_every_step(tref f1, tref f2);

// @p fm at a late step of a trace whose steps repeat two by two, as a formula without
// time. Step @p at of two is the current one, 0 or 1, and after step 1 the trace goes
// on with step 0, or with @p ends is over. @p leaf gives a part without a temporal
// operator at one of the two. @p done keeps the parts already written, for each of them.
template <NodeType node>
tref at_repeated_step(tref fm, size_t at, bool ends,
	std::array<subtree_map<node, tref>, 2>& done,
	const std::function<tref(tref, size_t)>& leaf)
{
	using tau = tree<node>;
	if (auto it = done[at].find(fm); it != done[at].end()) return it->second;
	const auto& t = tau::get(fm);
	tref out = nullptr;
	if (is_child_temporal_quantifier<node>(fm)) {
		const auto& op = t[0];
		auto operand = [&](size_t i, size_t step) {
			return at_repeated_step<node>(op[i].get(), step, ends, done,
				leaf);
		};
		auto both = [](tref a, tref b) { return tau::subtree_equals(a, b)
			? a : tau::build_wff_and(a, b); };
		auto either = [](tref a, tref b) { return tau::subtree_equals(a, b)
			? a : tau::build_wff_or(a, b); };
		const bool past = op.is(tau::wff_since) || op.is(tau::wff_trigger);
		// The step seen from here beside this one: the next or the one before, and
		// all the others are one of the two. At the last step there is no next one.
		const size_t other = ends && at == 1 && !past ? 1 : 1 - at;
		const tref p = operand(0, at), p_other = operand(0, other);
		// in one order, whichever of the two steps is the current one
		const tref p_0 = at <= other ? p : p_other,
			p_1 = at <= other ? p_other : p;
		if (op.is(tau::wff_always)) out = both(p_0, p_1);
		else if (op.is(tau::wff_sometimes)) out = either(p_0, p_1);
		else {
			const tref q = operand(1, at), q_other = operand(1, other);
			// What says the same at both is written once, so that operators in
			// each other do not double what does not change.
			const bool q_stands = tau::subtree_equals(q, q_other);
			if (op.is(tau::wff_weak_until)) out = either(q, both(p,
				q_stands ? p_other : either(p_other, q_other)));
			else if (q_stands) out = q;
			else if (op.is(tau::wff_until) || op.is(tau::wff_since))
				out = either(q, both(p, q_other));
			else // release and trigger
				out = both(q, either(p, q_other));
		}
	} else {
		subtree_map<node, tref> parts;
		for (tref part : t.select_top(is_child_temporal_quantifier<node>))
			parts.emplace(part, at_repeated_step<node>(part, at, ends, done,
				leaf));
		// (What was put in for the parts reads no stream.)
		out = leaf(rewriter::replace<node>(fm, parts), at);
	}
	return done[at][fm] = out;
}

// Whether a trace whose steps repeat, one by one with @p period 1 and two by two with
// 2, tells @p v and @p w apart at a late step. Such a trace needs no game, only the
// values of the streams at one step or two. "true" is exact: that trace is one of all.
// "false" says that none of these does, or that the two steps are too long to write,
// not that no trace does.
//
// With @p ends the traces are finite, and the late step is the last one or the one
// before it. A read past the end stands beside its guard, the stream ltl_alive_stream,
// which says whether that step is there. The two hold no starred read, and a past
// operator in them sees neither the first steps nor the last ones: no read back, no
// constraint, and over finite traces nothing of a later step. With @p period 2 none
// stands below another one, which has seen only one of the two steps at step 0.
template <NodeType node>
result<bool> repeated_steps_tell_apart(tref v, tref w, size_t period, bool ends) {
	using tau = tree<node>;
	result<bool> r;
	auto sees_past = [](tref n) {
		return is<node, tau::wff_since>(n) || is<node, tau::wff_trigger>(n); };
	const bool past = tau::get(v).find_top(sees_past)
		|| tau::get(w).find_top(sees_past);
	// what a stream is at each of the repeated steps
	std::map<std::pair<std::string, size_t>, tref> repeated;
	// What one is at a fixed step, which comes before those: a value of its own,
	// unless a past operator sees that step.
	subtree_map<node, tref> fixed;
	auto value = [&](tref x, size_t at) -> tref {
		const bool is_fixed = is_io_initial<node>(x);
		const int_t step = is_fixed ? get_io_time_point<node>(x)
			: static_cast<int_t>(at)
				+ quantifiers_over_time_detail::steps_ahead<node>(x);
		tref& one = is_fixed && !past ? fixed[x]
			: repeated[{ get_var_name<node>(x),
				period == 2 && step % 2 != 0 ? size_t{ 1 } : size_t{ 0 } }];
		if (!one) one = build_variable<node>(tau::get(x).get_ba_type());
		return one;
	};
	auto is_guard = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && is_child<node>(n, tau::variable)
			&& is_child<node>(t.first(), tau::io_var)
			&& get_var_name<node>(t.first()) == ltl_alive_stream;
	};
	const std::function<tref(tref, size_t)> leaf = [&](tref fm, size_t at) {
		// every numeral of a constraint is behind
		subtree_map<node, tref> known, reads;
		for (tref c : tau::get(fm).select_top(is_child<node, tau::constraint>))
			known.emplace(c, ctn_holds_at<node>(tau::get(c).first(),
				std::numeric_limits<int_t>::max()) ? tau::_T() : tau::_F());
		for (tref guard : tau::get(fm).select_top(is_guard)) {
			const tref x = tau::get(guard).first();
			const size_t type = tau::get(x).get_ba_type();
			const bool is_there = is_io_initial<node>(x)
				|| static_cast<int_t>(at) + quantifiers_over_time_detail
					::steps_ahead<node>(x) <= 1;
			known.emplace(guard, is_there ? build_bf_t_type<node>(type)
				: build_bf_f_type<node>(type));
		}
		fm = rewriter::replace<node>(fm, known);
		for (tref x : tau::get(fm).select_top(is_child<node, tau::io_var>))
			reads.emplace(x, value(x, at));
		return rewriter::replace<node>(fm, reads);
	};
	// Operators in each other can double the text at each level, and the question
	// takes the text as it unfolds.
	static constexpr size_t short_text = size_t{1} << 12, most = size_t{1} << 24;
	auto nodes = [](tref x, tref y) {
		return log_unfolded_size<node>(x, most) + log_unfolded_size<node>(y, most);
	};
	const size_t written = nodes(v, w);
	std::array<subtree_map<node, tref>, 2> done;
	for (size_t at = ends ? 2 : 1; at-- > 0; ) {
		const tref a = tau::trim_right_sibling(
			at_repeated_step<node>(v, at, ends, done, leaf));
		const tref b = tau::trim_right_sibling(
			at_repeated_step<node>(w, at, ends, done, leaf));
		if (const size_t text = nodes(a, b);
			text > short_text && text > 2 * written) continue;
		TAU_TRY(const bool same, are_nso_equivalent<node>(a, b));
		if (!same) return r.with_value(true);
	}
	return r.with_value(false);
}

// The terms of @p fm with which one question to an algebra can take long: a product of two
// terms that vary, a quotient by one that varies or of one with two variables, a
// remainder or a shift by one that varies, the quotients of one comparison where they are
// joined to more and read two variables or more together, and what floating point needs.
template <NodeType node>
trefs long_operations(tref fm) {
	using tau = tree<node>;
	auto variables = [](const trefs& terms) {
		subtree_set<node> seen;
		for (tref term : terms)
			for (tref x : tau::get(term).select_top(is<node, tau::variable>))
				seen.insert(x);
		return seen.size();
	};
	auto varies = [&](tref term) { return variables(trefs{ term }) != 0; };
	trefs found = tau::get(fm).select_top([&](tref n) {
		const auto& t = tau::get(n);
		if (t.is(tau::bf_mul)) return varies(t.first()) && varies(t.second());
		if (t.is(tau::bf_div)) return varies(t.second())
			|| variables(trefs{ t.first() }) > 1;
		if (t.is(tau::bf_mod) || t.is(tau::bf_shl) || t.is(tau::bf_shr))
			return varies(t.second());
		return t.is(tau::bf_float_op);
	});
	for (tref c : tau::get(fm).select_top(is_read_comparison<node>)) {
		const trefs quotients = tau::get(c).select_top(is<node, tau::bf_div>);
		// one quotient against another, `o1[t] / {7} = o2[t] / {7}`, is quick
		const trefs sides = tau::get(c)[0].get_children();
		auto is_side = [&sides](tref q) {
			return std::ranges::any_of(sides, [q](tref side) {
				while (tau::get(side).child_is(tau::bf_parenthesis))
					side = tau::get(side)[0].first();
				const auto& s = tau::get(side);
				return s.has_child() && tau::subtree_equals(s.first(), q);
			});
		};
		if (variables(quotients) > 1
			&& !std::ranges::all_of(quotients, is_side))
				found.insert(found.end(), quotients.begin(), quotients.end());
	}
	return found;
}

// Whether an infinite trace holds `always p` and not `always q`, shown by two facts: p
// holds at some late step where q does not, and from every step where p holds the trace
// can go on so that p holds at the next one too. "true" is exact, "false" is not. It needs
// no game, and finds what no trace with repeated steps shows, as where p counts:
// `o1[t+1] = o1[t] + {1}`.
//
// @p p and @p q hold no constraint, no starred read, no read before step 0 and no temporal
// operator over what moves. No claim is made where q reads a stream later than p does: p
// at the next steps has a say in that value too, so that `o1[t] = 0` and
// `o1[t] = 0 && o1[t+1] = 0` are one below `always`.
//
// The next step has one new value for each stream, at one step after the latest that p
// reads. It is any value that fits. Where p has the stream below an operation that a
// quantifier over it makes long (long_operations), two values are tried in place of the
// quantifier: 0, as in `o1[t] * o3[t] <= 5` where o1 counts; and the value before it if p
// reads the stream at one step only, else the one two steps before it, as in
// `i1[t] * o2[t] = 10` beside a counter. 0 comes first: the question with it is the
// shorter one. Which values are tried has no say in whether "true" is right: each is a way
// to go on.
template <NodeType node>
result<bool> goes_on_alone(tref p, tref q) {
	using tau = tree<node>;
	result<bool> r;
	auto moves = [](tref n) {
		return is_child<node>(n, tau::io_var) && !is_io_initial<node>(n); };
	auto step_of = [](tref x) {
		return quantifiers_over_time_detail::steps_ahead<node>(x); };
	const trefs reads = tau::get(p).select_top(moves);
	std::map<std::string, int_t> latest;
	std::set<std::string> at_more_steps;
	for (tref x : reads) {
		const auto [it, is_new] = latest.emplace(get_var_name<node>(x),
			step_of(x));
		if (it->second != step_of(x)) at_more_steps.insert(it->first);
		if (!is_new) it->second = std::max(it->second, step_of(x));
	}
	for (tref x : tau::get(q).select_top(moves))
		if (const auto it = latest.find(get_var_name<node>(x));
			it != latest.end() && step_of(x) > it->second)
				return r.with_value(false);
	TAU_TRY(const bool within,
		are_nso_equivalent<node>(tau::build_wff_and(p, q), p));
	if (within) return r.with_value(false);
	std::set<std::string> repeated;
	for (tref n : long_operations<node>(p))
		for (tref x : tau::get(n).select_top(moves))
			if (const auto name = get_var_name<node>(x);
				step_of(x) == latest.at(name)) repeated.insert(name);
	// what each stream is at a step
	std::map<std::pair<std::string, int_t>, tref> values;
	auto value = [&](tref x, int_t step) -> tref {
		tref& one = values[{ get_var_name<node>(x), step }];
		if (!one) one = build_variable<node>(tau::get(x).get_ba_type());
		return one;
	};
	subtree_map<node, tref> now;
	for (tref x : reads) now.emplace(x, value(x, step_of(x)));
	const tref here = rewriter::replace<node>(p, now);
	for (const bool zero : { true, false }) {
		if (zero && repeated.empty()) continue;
		subtree_map<node, tref> next;
		trefs chosen;
		// p at this step, and that the values tried are 0. (No read of this step is
		// one of them, so there is always such a value.)
		tref known = here;
		for (tref x : reads) {
			const auto name = get_var_name<node>(x);
			const int_t step = step_of(x);
			const bool is_new = step == latest.at(name);
			const bool repeats = is_new && repeated.contains(name);
			const tref then = value(x, !repeats || zero ? step + 1
				: at_more_steps.contains(name) ? step - 1 : step);
			next.emplace(x, then);
			if (!is_new || (repeats && !zero)
				|| std::ranges::find(chosen, then) != chosen.end())
					continue;
			if (!repeats) chosen.push_back(then);
			else known = tau::build_wff_and(known, tau::build_bf_eq_0(
				tau::get_typed(tau::bf, then, tau::get(x).get_ba_type())));
		}
		tref after = rewriter::replace<node>(p, next);
		for (tref x : chosen) after = tau::build_wff_ex(x, after);
		auto goes_on = are_nso_equivalent<node>(
			tau::build_wff_and(known, after), known);
		if (goes_on.has_value() && goes_on.value()) return r.with_value(true);
	}
	return r.with_value(false);
}

// Whether two values @p v and @p w of a recurrence are the same formula: equal
// at every step of every trace, for all values of their free variables, however they
// are written. The search for a fixed point asks this of each new round, and both
// answers have to hold: a wrong "equal" ends it a round early, and a wrong
// "different" makes a loop where there is a fixed point.
//
// are_nso_equivalent reads each `o1[t+j]` and `o1[k]` as a variable of its own and a
// temporal operator as its operand. That is exact where no time is read, since a late
// enough step has all these values free. Where time is read,
// - "different" is not, since `G p(o1[t])` is `G (p(o1[t]) && p(o1[t+1]))`. A trace
//   whose steps repeat shows it (repeated_steps_tell_apart), unless a past operator
//   reads back: the value of its own that a comparison has where it reads before step 0
//   is then seen at every step. Of two `always` statements a trace that can go on for
//   ever shows it too (goes_on_alone);
// - "equal" is exact for `always p` beside `always q` with no time read in p and q. A
//   formula that reads no moving step is its own `always`. It is not in general:
//   p, `sometimes p` and `q until p` are equal so.
// Two formulas are equal as well when they are with a name in the place of each
// outermost temporal part. The game over the traces (are_equal_at_every_step) decides
// what these leave.
//
// An error says that the two were not decided; @p as_values then receives what
// are_nso_equivalent says of them, where time is read. @p games is how many games the
// search may still ask for: each question asked of are_equal_at_every_step counts as
// one, and a game that ends without an answer as many.
template <NodeType node>
result<bool> are_rounds_equal(tref v, tref w, size_t& games,
	std::optional<bool>& as_values)
{
	static constexpr size_t undecided_game = 8;
	using tau = tree<node>;
	result<bool> r;
	if (tau::get(v) == tau::get(w)) return r.with_value(true);
	auto holds = [](tref fm, const auto& what) {
		return tau::get(fm).find_top(what) != nullptr; };
	// a constraint, a starred read, and which steps a finite trace has: a step is
	// there only when the one before it is. None of them is a free value.
	auto no_value = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::constraint) || t.is(tau::weak_mark)
			|| (t.is(tau::io_var)
				&& get_var_name<node>(n) == ltl_alive_stream);
	};
	// what can have another value at another step
	auto moves = [&](tref n) {
		return no_value(n)
			|| (is_child<node>(n, tau::io_var) && !is_io_initial<node>(n));
	};
	// an operator over what stands still says what its operand says
	auto is_time = [&](tref n) {
		return no_value(n)
			|| (is_temporal_quantifier<node>(n) && holds(n, moves));
	};
	auto reads_time = [&](tref fm) { return holds(fm, is_time); };
	if (!reads_time(v) && !reads_time(w))
		return are_nso_equivalent<node>(v, w);
	// (The caller says of which round. A round can share parts so often that its
	// text is too long to write for each pair.)
	auto undecided = [&](const char* why) {
		return r.with_error(code::solver_error, std::string(
			"the equivalence could not be decided: ") + why);
	};
	// @p name, longer while a name in @p a or @p b begins with it
	auto unused = [&holds](std::string name, tref a, tref b) {
		auto begins_with_it = [&name](tref n) {
			return is<node, tau::var_name>(n)
				&& tau::get(n).get_string().starts_with(name); };
		while (holds(a, begins_with_it) || holds(b, begins_with_it))
			name += "_";
		return name;
	};
	auto reads_of = [](tref fm) {
		return tau::get(fm).select_top(is_child<node, tau::io_var>);
	};
	// a and b, which may hold calls no rule resolves
	auto compare = [&](tref a, tref b) -> result<bool> {
		result<bool> r;
		if (tau::get(a) == tau::get(b)) return r.with_value(true);
		if (!reads_time(a) && !reads_time(b))
			return are_nso_equivalent<node>(a, b);
		// p of `always p`, or a formula that is the same at every step
		auto always_body = [&](tref fm) -> tref {
			if (is_child<node>(fm, tau::wff_always))
				return tau::trim2(fm);
			return std::ranges::all_of(reads_of(fm), is_io_initial<node>)
				? fm : nullptr;
		};
		// a read past the end of a finite trace without the guard that says so
		auto unguarded = [&](tref fm) {
			return ltl_finite_routing() && !holds(fm, no_value)
				&& reads_outside_trace<node>(fm);
		};
		const bool free_values = !holds(a, no_value) && !holds(b, no_value)
			&& !unguarded(a) && !unguarded(b);
		// What repeated_steps_tell_apart asks of the two: starred reads and a step
		// before step 0 have no value there, and a past operator sees the first
		// steps where it reads back or holds a constraint, and the end of a finite
		// trace where it holds a read ahead or another operator.
		const bool finite = ltl_finite_routing();
		auto is_ahead = [](tref n) {
			return (is_child<node>(n, tau::io_var) && !is_io_initial<node>(n)
					&& quantifiers_over_time_detail::steps_ahead<node>(n) > 0)
				|| (is_temporal_quantifier<node>(n)
					&& !is<node, tau::wff_since>(n)
					&& !is<node, tau::wff_trigger>(n));
		};
		auto does_not_repeat = [&](tref n) {
			const auto& t = tau::get(n);
			if (t.is(tau::weak_mark)) return true;
			if (is_child<node>(n, tau::io_var)) return
				(is_io_initial<node>(n) && get_io_time_point<node>(n) < 0)
				|| (!finite && get_var_name<node>(n) == ltl_alive_stream);
			return (t.is(tau::wff_since) || t.is(tau::wff_trigger))
				&& (get_deepest_lookback<node>(n) > 0
					|| holds(n, is<node, tau::constraint>)
					|| (finite && holds(n, is_ahead)));
		};
		// (over infinite traces a star says nothing at a late step)
		const tref late_a = finite ? a : strip_weak_marks<node>(a);
		const tref late_b = finite ? b : strip_weak_marks<node>(b);
		const bool has_late_steps = !unguarded(a) && !unguarded(b)
			&& !holds(late_a, does_not_repeat)
			&& !holds(late_b, does_not_repeat);
		auto sees_past = [](tref n) {
			return is<node, tau::wff_since>(n)
				|| is<node, tau::wff_trigger>(n); };
		auto past_of_past = [&](tref n) {
			return sees_past(n) && std::ranges::any_of(
				tau::get(n).get_children(),
				[&](tref c) { return holds(c, sees_past); });
		};
		auto told_apart = [&](size_t period) {
			if (!has_late_steps) return false;
			if (period == 2 && (holds(late_a, past_of_past)
				|| holds(late_b, past_of_past))) return false;
			auto apart = repeated_steps_tell_apart<node>(late_a, late_b,
				period, finite);
			return apart.has_value() && apart.value();
		};
		auto one_goes_on_alone = [&] {
			if (finite || !has_late_steps) return false;
			const tref p = always_body(late_a), q = always_body(late_b);
			if (!p || !q || reads_time(p) || reads_time(q)) return false;
			for (const auto& [x, y] : { std::pair{ p, q }, std::pair{ q, p } })
				if (auto alone = goes_on_alone<node>(x, y);
					alone.has_value() && alone.value()) return true;
			return false;
		};
		if (told_apart(1)) return r.with_value(false);
		if (tref p = always_body(a), q = always_body(b); free_values && p && q
			&& !reads_time(p) && !reads_time(q))
		{
			auto same = are_nso_equivalent<node>(a, b);
			if (same.has_value() && same.value()) return same;
		}
		if constexpr (pack_has_tau_ba_v<node>) {
			// A part below a quantifier can read the variable bound there,
			// which its name would not.
			auto is_part = [](tref n) {
				return is_child_temporal_quantifier<node>(n)
					|| tau::get(n).child_is(tau::constraint); };
			auto binds_a_part = [&](tref n) {
				return is_logical_or_functional_quant<node>(n)
					&& holds(n, is_part); };
			if (!holds(a, binds_a_part) && !holds(b, binds_a_part)) {
				const std::string name = unused("part_", a, b);
				subtree_map<node, tref> named;
				for (tref fm : { a, b })
					for (tref part : tau::get(fm).select_top(is_part))
						if (!named.contains(part)) named.emplace(part,
							tau::build_bf_eq_0(tau::build_bf_variable(
								name + std::to_string(named.size()),
								tau_type_id<node>())));
				const tref c = rewriter::replace<node>(a, named);
				const tref d = rewriter::replace<node>(b, named);
				auto left = [&](tref n) {
					return is_part(n) || tau::get(n).is(tau::weak_mark);
				};
				if (!holds(c, left) && !holds(d, left)
					&& !unguarded(c) && !unguarded(d))
				{
					auto same = are_nso_equivalent<node>(c, d);
					if (same.has_value() && same.value()) return same;
				}
			}
			if (told_apart(2) || one_goes_on_alone())
				return r.with_value(false);
			if (games == 0) return r.with_error(code::solver_error,
				"the equivalence could not be decided: the search for the "
				"fixed point of a recurrence has compared as many rounds "
				"over the traces as it may");
			--games;
			auto same = are_equal_at_every_step<node>(a, b);
			if (!same.has_value()
				&& report_has_code(same.report(), code::solver_error))
				games -= std::min(games, undecided_game - 1);
			return same;
		} else if (told_apart(2) || one_goes_on_alone())
			return r.with_value(false);
		else return r.with_error(code::unsupported_operation,
			"the equivalence could not be decided: no algebra of "
			"specifications is built in, which two rounds of a recurrence "
			"are compared with over the traces");
	};
	// for every meaning of the calls no rule resolves
	const auto calls = read_unresolved_calls<node>(v, w);
	auto same = calls.has_calls ? same_over_unresolved_calls<node>(v, w, calls,
		"equivalence", compare) : compare(v, w);
	if (same.has_value()) return same;
	r.merge(std::move(same));
	if (auto values = are_nso_equivalent<node>(v, w); values.has_value())
		as_values = values.value();
	return undecided("two rounds of a recurrence are neither told apart nor "
		"shown to be one at every step of every trace, with the work this "
		"question is given");
}

/**
 * @internal
 * @brief Returns `true` if @p n is logically equivalent to any formula in @p previous.
 *
 *  Equivalence is checked via `are_nso_equivalent`.
 * @tparam node Tree node type.
 * @param n The formula to test.
 * @param previous The list of candidate formulas to compare against.
 * @return `true` if @p n is equivalent to at least one formula in @p previous,
 * `false` if to none; when none is decided equivalent, the error of the
 * first comparison left undecided.
 *
 * @par Example
 * @code{.cpp}
 * tref n = get_nso_rr("x = 0.").value().main->get();
 * trefs previous {
 *     get_nso_rr("y = 0.").value().main->get(),
 *     get_nso_rr("!(x != 0).").value().main->get()
 * };
 * CHECK( is_nso_equivalent_to_any_of<node_t>(n, previous).value() ); // matches !(x!=0)
 * @endcode
 * @endinternal
 */
template <NodeType node>
result<bool> is_nso_equivalent_to_any_of(tref n, trefs& previous) {
	result<bool> r;
	std::optional<result<bool>> undecided;
	for (tref p : previous) {
		auto eq = are_nso_equivalent<node>(n, p);
		if (!eq.has_value()) {
			if (!undecided) undecided.emplace(std::move(eq));
			continue;
		}
		if (*r.merge_take(std::move(eq))) return r.with_value(true);
	}
	if (undecided) {
		r.merge(std::move(*undecided));
		return r;
	}
	return r.with_value(false);
}

// Decides n1 -> n2 as is_nso_impl does. An implication normalization
// leaves undecided is an error (check_decided names `who` in its log line).
template <NodeType node>
result<bool> nso_impl(tref n1, tref n2, const char* who)
{
	using tau = tree<node>;
	result<bool> r;
	if (!n1 || !n2) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}

	// If this method is called on a formula that has Boolean combinations of models, it is used incorrectly
	DBG(
		assert([&] {
			auto no_bool_combs = [](tref n) {
				auto nr = has_no_boolean_combs_of_models<node>(n);
				return nr.has_value() && nr.value();
			};
			return no_bool_combs(n1) && no_bool_combs(n2);
		}());
	)

	const auto& t1 = tau::get(n1);
	const auto& t2 = tau::get(n2);
	if (t1[0].is(tau::wff_always)) n1 = t1[0].first();
	if (t2[0].is(tau::wff_always)) n2 = t2[0].first();

	if (tau::get(n1) == tau::get(n2)) {
		LOG_DEBUG << "Implication holds: the formulas are identical";
		return r.with_assert_check_value(true);
	}

	// Decides `all vars (f -> g)` by closing over f's and g's free
	// variables, the uninterpreted constants among them, and normalizing
	// (normalize_universal_closure): an implication that holds only for
	// some values of a constant does not hold. nullopt only on a hard
	// normalization failure, which is already merged onto `r` by the time
	// it returns.
	auto closed_impl_holds = [&](tref f, tref g) -> std::optional<bool> {
		tref imp = tau::build_wff_imply(f, g);
		LOG_DEBUG << "Implication to decide closed: " << LOG_FM(imp);
		auto nres = r.take_or_error(normalize_universal_closure<node>(imp),
			code::internal_error, "implication normalization failed");
		if (!nres) return std::nullopt;
		if (!check_decided<node>(who, *nres)) {
			// a call left undecided has no definition
			// (refuse_unresolved_calls)
			if (!r.merge_take(refuse_unresolved_calls<node>(*nres)))
				return std::nullopt;
			r.error(undecided_code<node>(*nres),
				undecided_message<node>("implication", *nres));
			return std::nullopt;
		}
		return tau::get(*nres).equals_T();
	};

	// GitHub #82: decide the implication per connected component rather
	// than closing the whole `n1 -> n2` over every free variable in one
	// piece. The iterates of the temporal fixpoint searches can be
	// top-level conjunctions whose atoms fall into many variable-disjoint
	// components, and one monolithic normalization of them is
	// exponential in the component count. Group the conjuncts of BOTH
	// sides together by shared variables; with P = /\ P_c and Q = /\ Q_c
	// over the resulting components c (variable-disjoint by
	// construction), exactly:
	//
	//   all V (P -> Q)  iff  for every c: P && !Q_c is unsat,
	//   P && !Q_c unsat  iff  (P_c && !Q_c) unsat  or  R_c unsat,
	//
	// where R_c = /\ of the other components' antecedent parts. The first
	// disjunct is `all (P_c -> Q_c)` on a component-sized formula; the
	// second only matters when the first fails, and R_c is unsatisfiable
	// iff one of those other components is, so they are checked one at a
	// time and only on demand. When everything is connected this is
	// exactly the single check it replaces (one component), so it costs
	// nothing on specs whose state is all one component -- grouping per
	// consequent conjunct instead would re-decide that one big antecedent
	// once per conjunct. Consequent conjuncts that are literally
	// antecedent conjuncts are implied syntactically and dropped first.
	const trefs ante = get_cnf_wff_clauses<node>(n1);
	trefs cons;
	{
		subtree_unordered_set<node> ante_set(ante.begin(), ante.end());
		for (tref q : get_cnf_wff_clauses<node>(n2))
			if (!tau::get(q).equals_T() && !ante_set.contains(q))
				cons.push_back(q);
	}
	if (cons.empty()) {
		LOG_DEBUG << "Implication holds: every consequent conjunct is an "
			"antecedent conjunct";
		return r.with_assert_check_value(true);
	}
	if (ante.size() + cons.size() <= 2) {
		auto holds = closed_impl_holds(n1, n2);
		if (!holds) {
			DBG(assert(r.is_well_formed());)
			return r;
		}
		LOG_DEBUG << "Implication decided as one piece, holds: "
			<< LOG_VAL(*holds);
		return r.with_assert_check_value(*holds);
	}
	// Antecedent conjuncts first, so each group's members split into a
	// leading antecedent part and a trailing consequent part.
	trefs both(ante);
	both.insert(both.end(), cons.begin(), cons.end());
	subtree_unordered_set<node> cons_set(cons.begin(), cons.end());
	const trefs& all_vars =
		get_free_vars<node>(tau::build_wff_imply(n1, n2));
	std::vector<trefs> groups =
		group_by_shared_vars<node>(both, all_vars);
	// An uninterpreted constant inside a tau constant is no free variable
	// of it, yet it is the constant read outside: the groups that hold a
	// tau constant or read a constant may share one, and are one group.
	auto rigid = [](tref c) {
		return tau::get(c).find_top([](tref n) {
			const auto& t = tau::get(n);
			return is_uconst<node>(n) || (t.is_ba_constant()
				&& is_spec_type<node>(t.get_ba_type()));
		}) != nullptr;
	};
	if (groups.size() > 1 && std::ranges::any_of(both, [](tref c) {
			return tau::get(c).find_top([](tref n) {
				const auto& t = tau::get(n);
				return t.is_ba_constant()
					&& is_spec_type<node>(t.get_ba_type());
			}) != nullptr; }))
	{
		std::vector<trefs> kept;
		trefs shared;
		for (auto& g : groups)
			if (std::ranges::any_of(g, rigid))
				shared.insert(shared.end(), g.begin(), g.end());
			else kept.push_back(std::move(g));
		if (!shared.empty()) kept.push_back(std::move(shared));
		groups = std::move(kept);
	}
	LOG_DEBUG << "Implication decided per connected component (GitHub #82), "
		"components: " << LOG_VAL(groups.size());
	std::vector<trefs> group_ante(groups.size()), group_cons(groups.size());
	for (size_t gi = 0; gi < groups.size(); ++gi)
		for (tref c : groups[gi])
			(cons_set.contains(c) ? group_cons : group_ante)[gi]
				.push_back(c);
	auto ante_of = [&](size_t gi) -> tref {
		return group_ante[gi].empty() ? tau::_T()
			: tau::build_wff_and(group_ante[gi]);
	};
	// Lazily decided unsatisfiability of each group's antecedent part.
	std::vector<std::optional<bool>> group_unsat(groups.size());
	auto is_group_unsat = [&](size_t gi) -> std::optional<bool> {
		if (group_ante[gi].empty()) return false;
		if (!group_unsat[gi]) {
			auto h = closed_impl_holds(ante_of(gi), tau::_F());
			if (!h) return std::nullopt;
			group_unsat[gi] = *h;
		}
		return *group_unsat[gi];
	};
	for (size_t gi = 0; gi < groups.size(); ++gi) {
		if (group_cons[gi].empty()) continue;
		auto implied = closed_impl_holds(ante_of(gi),
			tau::build_wff_and(group_cons[gi]));
		if (!implied) {
			DBG(assert(r.is_well_formed());)
			return r;
		}
		if (*implied) continue;
		// Not implied within its component: the implication still
		// holds if some other component's antecedent is unsatisfiable.
		bool found_unsat = false;
		for (size_t gj = 0; gj < groups.size() && !found_unsat; ++gj) {
			if (gj == gi) continue;
			auto unsat = is_group_unsat(gj);
			if (!unsat) {
				DBG(assert(r.is_well_formed());)
				return r;
			}
			if (*unsat) found_unsat = true;
		}
		if (found_unsat) {
			LOG_DEBUG << "Implication holds: the antecedent of another "
				"component is unsatisfiable";
			return r.with_assert_check_value(true);
		}
		LOG_DEBUG << "Implication fails, component consequent not implied: "
			<< LOG_FM(tau::build_wff_and(group_cons[gi]));
		return r.with_assert_check_value(false);
	}
	LOG_DEBUG << "Implication holds: every component consequent is implied";
	return r.with_assert_check_value(true);
}

/** @internal @copydoc is_nso_impl @endinternal */
template <NodeType node>
result<bool> is_nso_impl(tref n1, tref n2) {
	LOG_TRACE << "is_nso_impl/n1: " << LOG_FM(n1);
	LOG_TRACE << "is_nso_impl/n2: " << LOG_FM(n2);
	return nso_impl<node>(n1, n2, "is_nso_impl");
}

/**
 * @internal
 * @brief Checks whether two Boolean functions @p n1 and @p n2 are equal.
 *
 *  Builds `(n1 XOR n2) = 0`, universally quantifies all free variables,
 *  normalizes, and returns `true` if the result is `T`.
 * @tparam node Tree node type.
 * @param n1 The first Boolean function.
 * @param n2 The second Boolean function.
 * @return `true` if @p n1 and @p n2 are semantically equal, `false` if not;
 * an error when their equality is not decided.
 *
 * @par Example
 * @code{.cpp}
 * auto pbf = parse_bf();
 * tref n1 = tau::get("X", pbf);
 * tref n2 = tau::get("X & X", pbf);  // idempotent AND: X&X == X
 * CHECK( are_bf_equal<node_t>(n1, n2).value() );
 * @endcode
 * @endinternal
 */
// An equality that does not normalize, or normalizes to neither T nor F, is
// an error, not "not equal": calculate_fixed_point would open a class for
// a value it has seen. Over tau, `x = y` is the equality of sets of
// programs (the symmetric difference of tau_ba is empty), never the
// realizability of the exclusive or of two formulas.
template <NodeType node>
result<bool> are_bf_equal(tref n1, tref n2) {
	using tau = tree<node>;
	result<bool> r;

	LOG_TRACE << "are_bf_equal/n1: " << LOG_FM(n1);
	LOG_TRACE << "are_bf_equal/n2: " << LOG_FM(n2);
	const auto& t1 = tau::get(n1);
	const auto& t2 = tau::get(n2);
	DBG(assert(t1.is(tau::bf)));
	DBG(assert(t2.is(tau::bf)));

	if (t1 == t2) {
		LOG_DEBUG << "Equal: the Boolean functions are identical";
		return r.with_value(true);
	}

	auto equal = [](tref a, tref b) -> result<bool> {
		result<bool> er;
		// not `a ^ b = 0`: points of an order (qlt) have no xor, and that
		// x + {1} and x + {2} differ is seen by the arithmetic of `=` alone
		tref bf_equal_fm = tau::build_bf_eq(a, b);
		LOG_DEBUG << "Equality to decide closed: " << LOG_FM(bf_equal_fm);

		auto normalized = er.merge_take(
			normalize_universal_closure<node>(bf_equal_fm));
		if (!normalized) {
			er.error(code::solver_error, "the equality of two Boolean "
				"functions could not be normalized",
				{{label::value,
					truncate_for_message(TAU_TO_STR(bf_equal_fm))}});
			return er;
		}
		LOG_DEBUG << "Equality normalized to: " << LOG_FM(*normalized);
		if (!check_decided<node>("are_bf_equal", *normalized)) {
			er.error(undecided_code<node>(*normalized),
				undecided_message<node>("equality", *normalized));
			return er;
		}
		return er.with_value(tau::get(*normalized).equals_T());
	};

	// A call no rule resolves (a recurrence without base rules leaves its
	// first calls, `g[0](y)`) is a value the term does not fix, which
	// normalization keeps as an opaque term and cannot quantify over: the
	// terms are equal when they are for every meaning of the calls (see
	// read_unresolved_calls).
	const auto calls = read_unresolved_calls<node>(n1, n2);
	if (calls.has_calls) {
		TAU_TRY(bool eq, same_over_unresolved_calls<node>(n1, n2, calls,
			"equality", equal));
		LOG_TRACE << "are_bf_equal/result: " << LOG_VAL(eq);
		return r.with_value(eq);
	}
	TAU_TRY(bool eq, equal(n1, n2));
	LOG_TRACE << "are_bf_equal/result: " << LOG_VAL(eq);
	return r.with_value(eq);
}

/**
 * @internal
 * @brief Returns `true` if Boolean function @p n is equal to any formula in @p previous.
 *
 *  Equality is checked via `are_bf_equal`.
 * @tparam node Tree node type.
 * @param n The Boolean function to test.
 * @param previous The list of candidate Boolean functions to compare against.
 * @return `true` if @p n equals at least one formula in @p previous, `false`
 * if none; when none is decided equal, the error of the first comparison
 * left undecided.
 *
 * @par Example
 * @code{.cpp}
 * auto pbf = parse_bf();
 * tref n1 = tau::get("X", pbf);
 * tref n2 = tau::get("X & X", pbf);
 * tref n3 = tau::get("Y", pbf);
 * trefs previous { n3, n2 };
 * CHECK( is_bf_same_to_any_of<node_t>(n1, previous).value() ); // matches n2 (X&X == X)
 * @endcode
 * @endinternal
 */
template <NodeType node>
result<bool> is_bf_same_to_any_of(tref n, trefs& previous) {
	result<bool> r;
	std::optional<result<bool>> undecided;
	for (tref p : previous) {
		auto eq = are_bf_equal<node>(n, p);
		if (!eq.has_value()) {
			if (!undecided) undecided.emplace(std::move(eq));
			continue;
		}
		if (*r.merge_take(std::move(eq))) return r.with_value(true);
	}
	if (undecided) {
		r.merge(std::move(*undecided));
		return r;
	}
	return r.with_value(false);
}

// Whether the two arguments of each pair are one value. The question is the comparison
// a user would write, `a = b && c = d`: true for every value, false for every value, or
// neither. An uninterpreted constant and a stream stand for any value, as a
// variable does. A call that no definition applies to leaves it open, since a
// definition given later may still give it a value. So does an operator between
// algebras, which is put in its values only once every call is written out
// (second_order::eliminate_operators). A pair with one is left out of the question, and
// the others can then say no and not yes. A comparison that is not decided is open
// too: a call is refused rather than given to a rule that may not be its own.
template <NodeType node>
std::optional<bool> arguments_equal(
	const std::vector<std::pair<tref, tref>>& pairs)
{
	using tau = tree<node>;
	auto opaque = [](tref n) {
		return is_definition_call<node>(n)
			|| second_order::is_step_call<node>(n);
	};
	use_hooks_guard<node> hooks_on(true);
	bool all = true; // whether every pair is in the question
	tref same = tau::_T();
	for (const auto& [a, b] : pairs) {
		if (tau::subtree_equals(a, b)) continue;
		if (tau::get(a).find_top(opaque) || tau::get(b).find_top(opaque))
			all = false;
		else same = tau::build_wff_and(same, tau::build_bf_eq(a, b));
	}
	auto answer = [all](std::optional<bool> equal) {
		return equal && *equal && !all ? std::nullopt : equal;
	};
#ifdef TAU_CACHE
	using cache_t = subtree_map<node, std::optional<bool>>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	if (auto it = cache.find(same); it != cache.end())
		return answer(it->second);
#endif // TAU_CACHE
	auto always = [](tref fm) {
		const auto closed = normalize_universal_closure<node>(fm);
		return closed.has_value() && tau::get(closed.value()).equals_T();
	};
	std::optional<bool> equal;
	if (always(same)) equal = true;
	else if (always(tau::build_wff_neg(same))) equal = false;
	LOG_DEBUG << "Equal arguments " << LOG_FM(same) << ": "
		<< (equal ? *equal ? "always" : "never" : "for some values");
#ifdef TAU_CACHE
	cache.emplace(same, equal);
#endif // TAU_CACHE
	return answer(equal);
}

// The main formula of @p own with the definitions in force there applied: those of @p own,
// of the texts @p around it and of the session, the nearest one of each head
// (add_given_definitions).
// So are the calls in its constants of type tau (with_enclosing_definitions). nullptr where
// there are texts around and none of their definitions takes a call.
//
// The text and the definitions it calls are typed as one, as a command is: the session keeps
// a definition as it was read, so one that states no types has none.
template <NodeType node>
result<tref> apply_definitions_in_force(const rr<node>& own,
	const rewriter::rules& around, constant_reading how)
{
	result<tref> r;
	// With no surrounding declarations, a waiting inner quotation
	// needs the session's values now.
	if (around.empty() && how == constant_reading::enclosing)
		how = constant_reading::value;
	const bool keep_syntax = how == constant_reading::as_written;
	const bool evaluating = how != constant_reading::enclosing;
	std::optional<use_hooks_guard<node>> hooks_off;
	hooks_off.emplace(false);
	const tref main = own.main->get(), text = text_of<node>(own);
	auto& defs = definitions<node>::instance();
	rewriter::rules in_force = own.rec_relations;
	const size_t of_own = in_force.size();
	add_given_definitions<node>(in_force, around);
	const size_t stated = in_force.size();
	// Identify the question before reading any session body. Its constants
	// can ask the same question while that body is being typed.
	const tref scope = stated == of_own ? text
		: text_of<node>(rr<node>{ in_force, own.main });
	static thread_local subtree_set<node> under_way;
	if (!under_way.insert(scope).second)
		return definition_expansion_cycles<node>(main);
	struct leave { tref text; ~leave() { under_way.erase(text); } } on_exit{ scope };
	if ((stated || evaluating) && defs.read_with) {
		TAU_TRY(auto called, (*defs.read_with)(scope));
		for (const auto& d : called) {
			const auto& t = tree<node>::get(d->get());
			in_force.emplace_back(tree<node>::geth(t.first()),
				tree<node>::geth(t.second()));
		}
	} else add_given_definitions<node>(in_force, defs.get_sym_defs());
	const bool taken = evaluating
		|| tree<node>::get(text).find_top(is_calling_constant<node>)
		|| std::ranges::any_of(
		definitions_reached<node>(calls_in<node>(main),
			heads_and_bodies<node>(in_force)),
		[&](size_t i) { return of_own <= i && i < stated; });
	const tref joined = join_registered_definitions<node>(text,
		rewriter::rules(std::next(in_force.begin(),
			std::ssize(own.rec_relations)), in_force.end()));
	tref whole = joined;
	{
		if (joined != text) {
			const text_around_scope typed(joined);
			whole = infer_ba_types<node>(joined, defs.get_global_scope(),
				defs.get_definition_heads(), { .diagnostics = &r.report(),
					.comparisons_wait = true,
					.keep_value_syntax = keep_syntax }).first;
		}
		if (!whole) {
			if (!r.has_error()) r.error(code::type_error, "a constant of type tau "
				"does not type with the definitions it calls",
				{{label::value, truncate_for_message(TAU_TO_STR(main))}});
			return r;
		}
		// A nested quotation has its own reading of the session.
		if (defs.read_with || !evaluating) in_force.resize(stated);
		TAU_TRY(tref with, with_enclosing_definitions<node>(whole, in_force,
			how));
		if (!taken && with == whole) return r.with_value(nullptr);
		whole = with;
	}
	// The coordinates of an extremum include even a name in x = x.
	if (keep_syntax) {
		TAU_TRY(auto read, get_nso_rr<node>(whole));
		TAU_TRY(tref written, calls_written_out<node>(read));
		if (!calls_definition<node>(written)) return r.with_value(written);
		read.main = tree<node>::geth(written);
		TAU_TRY(written, nso_rr_apply<node>(read));
		return r.with_value(written);
	}
	hooks_off.reset();
	// a comparison with an open constant folds to a value and hides it
	TAU_TRY(const bool open, has_open_tau_fm_in_constant<node>(whole));
	if (open) return r.with_error(code::type_error,
		messages::formula_has_semantic_error);
	rr<node> rules = own;
	if (tref read = reget_canonized<node>(whole); read != text) {
		TAU_TRY(rules, get_nso_rr<node>(read));
		rules.as_typed = own.as_typed;
	}
	TAU_TRY_OR(tref applied, nso_rr_apply<node>(rules), code::internal_error,
		"failed to apply recurrence relations to the spec");
	LOG_DEBUG << "Definitions in force applied: " << LOG_FM(applied);
	return r.with_value(applied);
}

/**
 * @internal
 * @brief The main formula of @p own with its definitions and those of the session
 * applied.
 * @tparam node Tree node type.
 * @param own The formula and the definitions it states.
 * @return The formula with all applicable definitions unfolded.
 *
 * @par Example
 * @code{.cpp}
 * definitions<node_t>::instance().clear();
 * api<node_t>::get_function_def("f(x) := x + 1");
 * tref expr = api<node_t>::get_term("f(t)", false);
 * result<tref> res = apply_defs_to_spec<node_t>(expr);
 * // tau::get(res.value()).to_str() == "t+1"
 * CHECK( !tau::get(res.value()).find_top(is<node_t, tau::ref>) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
result<tref> apply_defs_to_spec(const rr<node>& own) {
	using tau = tree<node>;
	result<tref> r;
	const tref spec = own.main->get();
	LOG_TRACE << "apply_defs_to_spec/spec: " << LOG_FM(spec);
	const bool calls = tau::get(spec).find_top([](tref n) {
		return tau::get(n).is(tau::ref) || is_calling_constant<node>(n); });
	TAU_TRY(tref applied, calls ? apply_definitions_in_force<node>(own, {})
		: nso_rr_apply<node>(own));
	LOG_TRACE << "apply_defs_to_spec/result: " << LOG_FM(applied);
	return r.with_value(applied);
}

template <NodeType node>
result<tref> apply_defs_to_spec(tref spec) {
	return apply_defs_to_spec<node>(rr<node>{ tree<node>::geth(spec) });
}

/**
 * @internal
 * @brief The main formula of a constant of type tau with its own definitions
 * and the session's applied.
 *
 * A call stays in the constant as written, so the reads ahead of the body it
 * brings in are moved back here and not when the constant is read. The
 * delayed statement keeps its start with a time constraint, as one written in
 * the constant does (tau_constant_shift): the literal `x[t-k] = x[t-k]`, which
 * keeps it elsewhere, reads before step 0, and the normalization of a constant
 * drops it.
 * @tparam node Tree node type.
 * @param nso_rr The definitions of the constant and its main formula.
 * @param as_value Whether the constant is a stream value (tau_value_shift).
 * @return The formula with every call that a definition applies to expanded.
 * @endinternal
 */
template <NodeType node>
result<tref> apply_defs_to_constant(const rr<node>& nso_rr,
	bool as_value = false)
{
	// an indexed definition reaches its base case only when the hooks fold
	// the offset of each call
	use_hooks_guard<node> hooks_on(true);
	tau_constant_shift_scope constant_shift(!as_value);
	return apply_defs_to_spec<node>(nso_rr);
}

/**
 * @internal
 * @brief Whether a registered definition takes a call of @p fm.
 * @tparam node Tree node type.
 * @param fm Formula to test.
 * @return `true` if one of the registered definitions is the rule of a call.
 * @endinternal
 */
template <NodeType node>
bool registered_def_rewrites(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_definition_call<node>)) return false;
	rr<node> with_defs {tau::geth(fm)};
	with_defs.rec_relations = definitions<node>::instance().get_sym_defs();
	const rr<node> captured = transform_ref_args_to_captures<node>(with_defs);
	return expand_once<node>(*rules_of<node>(captured.rec_relations),
		captured.main->get()).took;
}

/**
 * @internal
 * @brief Unfolds the registered definitions in @p fm until none applies.
 *
 *  Alternates `apply_defs_to_spec` with a simplification pass, since a
 *  definition can become applicable only after the previous unfolding has been
 *  simplified. @p pre runs before each unfolding, @p post on the result of an
 *  unfolding that changed the formula.
 *
 *  User-supplied definitions need not terminate, and a single pass cannot tell
 *  that they do not: `f(x) := f(x)'` unfolds one level per pass and the
 *  simplifier folds the new double negation straight back, so the formula
 *  goes to and fro between two states, while a growing definition never
 *  revisits a state at all. The first is found by a revisit check and is an
 *  error (definition_expansion_cycles); the second runs until a limit of the
 *  command is reached. Neither returns the formula reached so far -- a
 *  half-expanded term is indistinguishable from a real result to every
 *  caller.
 * @tparam node Tree node type.
 * @param fm Formula whose references are to be expanded.
 * @param pre Simplification applied before each unfolding.
 * @param post Simplification applied after an unfolding that changed @p fm.
 * @return The expanded formula, or an error report if the expansion comes
 * back to an earlier form.
 * @throws limit_reached when a limit of the command is reached first.
 * @endinternal
 */
template <NodeType node>
result<tref> expand_defs_until_settled(tref fm, auto&& pre, auto&& post) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "expand_defs_until_settled/fm: " << LOG_FM(fm);
	std::unordered_set<tref> visited;
	for (size_t pass = 0; ; ++pass) {
		check_limits();
		// Unresolved symbol is still present
		if (!tau::get(fm).find_top(is<node, tau::ref>)) {
			LOG_TRACE << "expand_defs_until_settled/fm: " << LOG_FM(fm);
			return r.with_value(fm);
		}
		TAU_TRY(tref pre_fm, pre(fm));
		fm = pre_fm;
		TAU_TRY(tref expanded, apply_defs_to_spec<node>(fm));
		// Structural comparison: unfolding may rebuild equal nodes.
		if (tau::get(expanded) == tau::get(fm)) {
			// A cycle closing within one pass leaves fm as it was too.
			if (registered_def_rewrites<node>(fm))
				return definition_expansion_cycles<node>(fm);
			LOG_DEBUG << "Definition expansion settled, no definition "
				"applies after passes: " << LOG_VAL(pass);
			LOG_TRACE << "expand_defs_until_settled/fm: " << LOG_FM(fm);
			return r.with_value(fm);
		}
		TAU_TRY(tref post_fm, post(expanded));
		fm = post_fm;
		LOG_DEBUG << "Definition expansion pass " << LOG_VAL(pass)
			<< " simplified to: " << LOG_FM(fm);
		// compared as expand_until_settled compares its rounds
		if (!visited.insert(expansion_state<node>(fm)).second)
			return definition_expansion_cycles<node>(fm);
	}
}

// Folds constants out of quantifiers, negations and the binary connectives:
// ex x T = all x T = T, ex x F = all x F = F, !T = F, !F = T, plus the usual
// T/F identities for && and ||. Such residues can be left behind by
// substitution based eliminations, which rebuild nodes without running the
// construction hooks.
/** @internal @copydoc fold_trivial_quantifiers @endinternal */
template <NodeType node>
tref fold_trivial_quantifiers(tref fm) {
	using tau = tree<node>;
	auto f = [](tref n) -> tref {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff)) return n;
		const auto& c = t[0];
		// ex x T/F → T/F, all x T/F → T/F
		if (c.is(tau::wff_ex) || c.is(tau::wff_all)) {
			tref body = c.second();
			if (tau::get(body).equals_T() || tau::get(body).equals_F())
				return body;
		}
		// !T → F, !F → T
		if (c.is(tau::wff_neg)) {
			tref b = c.first();
			if (tau::get(b).equals_T()) return tau::_F();
			if (tau::get(b).equals_F()) return tau::_T();
		}
		// Boolean identities: T/F with && and ||
		if (c.is(tau::wff_and)) {
			tref l = c.first(), r = c.second();
			if (tau::get(l).equals_T()) return r;
			if (tau::get(r).equals_T()) return l;
			if (tau::get(l).equals_F() || tau::get(r).equals_F())
				return tau::_F();
		}
		if (c.is(tau::wff_or)) {
			tref l = c.first(), r = c.second();
			if (tau::get(l).equals_T() || tau::get(r).equals_T())
				return tau::_T();
			if (tau::get(l).equals_F()) return r;
			if (tau::get(r).equals_F()) return l;
		}
		return n;
	};
	return post_order<node>(fm).apply_unique(f);
}

template <NodeType node>
static void collect_top_and_conjuncts(tref fm, trefs& out);

/**
 * @internal
 * @brief Simplifies a single clause from the outer DNF of a normalized temporal formula.
 *
 *  Removes `always`/`sometimes` sub-formulas that are implied by others in the
 *  same clause, and checks for unsatisfiable `always ∧ sometimes` pairs.
 * @tparam node Tree node type.
 * @param clause A conjunctive clause from the temporal DNF to simplify.
 * @return The simplified clause, or `std::nullopt` if the clause is unsatisfiable.
 *
 * @par Example
 * @code{.cpp}
 * // (always x=0 && y=0) && (always x=0): the second always is implied by the
 * // first (x=0 && y=0 => x=0), so it is dropped.
 * tref p = get_nso_rr("x = 0 && y = 0.").value().main->get();
 * tref q = get_nso_rr("x = 0.").value().main->get();
 * tref clause = tau::build_wff_and(tau::build_wff_always(p), tau::build_wff_always(q));
 * auto res = simplify_temporal_clause<node_t>(clause);
 * // res.has_value() == true
 * // tau::get(*res).to_str() == "always x = 0 && y = 0"
 * @endcode
 * @endinternal
 */
// Simplifies one temporal clause from the outer DNF of a normalized formula.
// Returns the simplified clause, or nullopt if the clause is unsatisfiable.
template<NodeType node>
std::optional<tref> simplify_temporal_clause(tref clause) {
	using tau = tree<node>;
	LOG_TRACE << "simplify_temporal_clause/clause: " << LOG_FM(clause);

	// Stays bool: is_nso_impl<node>'s conservative "not implied" answer on
	// a hard normalization failure is the right degrade here too.
	auto impl = [](tref a, tref b) {
		auto ir = is_nso_impl<node>(a, b);
		return ir.has_value() && ir.value();
	};

	// Only the flat fragment `always φ && sometimes ψ && ...` with
	// temporal-free bodies is simplified here. A nested temporal operator
	// makes the clause full LTL, which the LTL pipeline owns untouched.
	trefs conjuncts;
	collect_top_and_conjuncts<node>(clause, conjuncts);
	trefs aw_parts, st_parts;
	for (tref c : conjuncts) {
		const bool aw = is_child<node, tau::wff_always>(c);
		const bool st = is_child<node, tau::wff_sometimes>(c);
		if (aw || st) {
			tref body = tau::get(c)[0].first();
			if (tau::get(body).find_top(is_temporal_quantifier<node>))
				return clause;
			(aw ? aw_parts : st_parts).push_back(c);
		} else if (tau::get(c).find_top(is_temporal_quantifier<node>)) {
			return clause;
		}
	}
	if ((aw_parts.size() == 1 && st_parts.empty()) ||
		(aw_parts.empty() && st_parts.size() == 1))
		return clause;

	// Replace all temporal parts with T to isolate the non-temporal skeleton.
	subtree_map<node, tref> changes;
	for (tref aw : aw_parts) changes.emplace(aw, tau::_T());
	for (tref st : st_parts) changes.emplace(st, tau::_T());
	tref new_clause = rewriter::replace<node>(clause, changes);
	LOG_DEBUG << "Non-temporal part of the clause: " << LOG_FM(new_clause);

	// Each part is enforced from its own lookback (README "Lookback
	// initialization").
	auto lookback = get_deepest_lookback<node>;
	// Eliminate parts in a group that are implied by another part in the same group.
	// repr(parts[i]) returns the formula to use for implication checking.
	// A part reading further back than the one implying it is kept: it
	// starts later, where the other may no longer hold.
	auto eliminate_implied = [&](trefs& parts, auto&& repr) {
		// A part's lookback is a walk over its io variables, and the pair
		// loop below asks for it O(n^2) times: compute it once per part
		// and refresh it only when a part is replaced by T (whose
		// lookback is the same for every replacement).
		const int_t lookback_of_T = lookback(tau::_T());
		std::vector<int_t> lb;
		lb.reserve(parts.size());
		for (tref part : parts) lb.push_back(lookback(part));
		for (size_t i = 0; i < parts.size(); ++i) {
			// Skip parts already replaced by T: is_nso_impl(x, T) is
			// trivially true and would only re-assign T, so the pair
			// cannot eliminate anything and the two full
			// normalizations it costs are wasted. Deliberately no
			// `break` when parts[i] itself becomes T: the remaining
			// is_nso_impl(T, parts[j]) checks still ask whether
			// parts[j] is valid, and dropping that would change which
			// parts survive, not just how long it takes.
			if (tau::get(parts[i]).equals_T()) continue;
			for (size_t j = i + 1; j < parts.size(); ++j) {
				if (tau::get(parts[j]).equals_T()) continue;
				const int_t li = lb[i];
				const int_t lj = lb[j];
				if (lj <= li && impl(repr(parts[i]), repr(parts[j])))
					parts[j] = tau::_T(), lb[j] = lookback_of_T;
				else if (li <= lj
					&& impl(repr(parts[j]), repr(parts[i])))
					parts[i] = tau::_T(), lb[i] = lookback_of_T;
			}
		}
	};
	// Eliminate always parts implied by other always parts.
	eliminate_implied(aw_parts, [](tref x) { return x; });

	// Clause is unsatisfiable if any always ∧ sometimes pair is unsat. An
	// always part reading further back than the sometimes part asks
	// nothing during its warm-up, where the sometimes part may already
	// hold (README "Lookback initialization"), so such a pair decides
	// nothing here.
	for (tref aw : aw_parts) for (tref st : st_parts) {
		if (lookback(aw) > lookback(st)) continue;
		tref f = tau::build_wff_and(
			get_temporally_quantified_formula<node>(aw),
			get_temporally_quantified_formula<node>(st));
		if (auto uns = is_non_temp_nso_unsat<node>(f);
			uns.has_value() && uns.value()) {
			LOG_DEBUG << "Clause unsatisfiable, an always part contradicts "
				"a sometimes part: " << LOG_FM(f);
			return std::nullopt;
		}
	}

	// Eliminate sometimes parts implied by any always part.
	for (tref aw : aw_parts) for (tref& st : st_parts)
		if (impl(aw, get_temporally_quantified_formula<node>(st))) st = tau::_T();

	// Eliminate sometimes parts implied by other sometimes parts.
	eliminate_implied(st_parts, get_temporally_quantified_formula<node>);

	new_clause = tau::build_wff_and(new_clause, tau::build_wff_and(
				tau::build_wff_and(aw_parts),
				tau::build_wff_and(st_parts)));
	LOG_TRACE << "simplify_temporal_clause/new_clause: " << LOG_FM(new_clause);
	return new_clause;
}

// Collect the top-level wff_and conjuncts of a formula into `out`.
// Iterative with an explicit stack: a long flat conjunction nests one wff_and
// per conjunct, so a recursive walk would overflow the call stack.  The right
// operand is pushed first so conjuncts come out in left-to-right order.
template <NodeType node>
static void collect_top_and_conjuncts(tref fm, trefs& out) {
	using tau = tree<node>;
	trefs todo{ fm };
	while (!todo.empty()) {
		tref cur = todo.back();
		todo.pop_back();
		const auto& t = tau::get(cur);
		if (t.has_child() && t[0].value.nt == tau::wff_and) {
			todo.push_back(t[0].second());
			todo.push_back(t[0].first());
		} else out.push_back(cur);
	}
}

// Rewrite: G(A) && G(B) && ... → G(A && B && ...) at the top level only.
// Also handles G(A) && G(B) && X, leaving non-G conjuncts unchanged.
//
// FIXME (HIGH) README "Lookback initialization" demands that all always
// statements of a clause start together, at the deepest lookback among them.
// Read on its own, `G(o1[t] = 0)` fixes o1[0]; beside `G(o2[t-1] = 1)` it no
// longer does. So what a statement demands depends on the other statements
// of its clause.
// Each statement should start at its own lookback, with the merge shifting a
// shallower body back (`G(o1[t-1] = 0)` here). This merge still follows the
// README.
//
// Strips wff_parenthesis wrappers so that `(G A) && (G B)` (spec syntax)
// is treated identically to `G A && G B`.
template <NodeType node>
inline tref flatten_always_conjuncts(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.has_child()) return fm;
	auto nt = t[0].value.nt;
	// Only act on top-level conjunction containing multiple wff_always.
	if (nt != tau::wff_and) return fm;

	// Collect all top-level conjuncts.
	trefs conjuncts;
	collect_top_and_conjuncts<node>(fm, conjuncts);

	// Helper: given a conjunct (a wff tref), peel any wff_parenthesis
	// wrappers and return the body of the innermost wff_always, or nullptr.
	auto get_always_body = [](tref c) -> tref {
		// Walk: wff → (wff_parenthesis | wff_always) → recurse / return
		while (true) {
			const auto& ct = tau::get(c);
			if (!ct.has_child()) return nullptr;
			auto inner_nt = ct[0].value.nt;
			if (inner_nt == tau::wff_always)
				return tau::trim2(c); // strip wff + wff_always
			if (inner_nt == tau::wff_parenthesis)
				c = ct[0].first(); // descend into parens: wff_paren → wff
			else
				return nullptr;
		}
	};

	// Separate wff_always from non-always conjuncts.
	trefs always_bodies;
	trefs other_conjuncts;
	for (tref c : conjuncts) {
		if (tref body = get_always_body(c); body)
			always_bodies.push_back(body);
		else
			other_conjuncts.push_back(c);
	}

	// Nothing to merge.
	if (always_bodies.size() <= 1) return fm;

	// Build G(A && B && ...) from all always bodies.
	tref combined_body = always_bodies[0];
	for (size_t i = 1; i < always_bodies.size(); ++i)
		combined_body = tau::build_wff_and(combined_body, always_bodies[i]);
	tref merged_always = tau::build_wff_always(combined_body);

	// Reconstruct the full conjunction with non-always parts.
	other_conjuncts.push_back(merged_always);
	tref result = other_conjuncts[0];
	for (size_t i = 1; i < other_conjuncts.size(); ++i)
		result = tau::build_wff_and(result, other_conjuncts[i]);
	return result;
}

/// The formula @p fm with each of its terms passed through `normalize_ba`, so
/// an atom over a changed term is rebuilt by the construction hooks. A term
/// whose normalization fails keeps its form; its report joins as warnings.
template <NodeType node>
result<tref> normalize_ba_terms(tref fm) {
	using tau = tree<node>;
	LOG_TRACE << "normalize_ba_terms/fm: " << LOG_FM(fm);
	result<tref> r;
	// pre_order has no report channel, so the lambda keeps a tref and hands
	// each term's report to the ambient result.
	auto normalize_term = [&r](tref n) -> tref {
		if (!tau::get(n).is(tau::bf)) return n;
		result<tref> nt = normalize_ba<node>(n);
		if (nt.has_value()) return *r.merge_take(std::move(nt));
		// The term kept as written is still equivalent, so a constant its
		// algebra cannot normalize is a warning here and not an error.
		report failed = std::move(nt).report();
		failed.demote_errors_to_warnings();
		r.append(std::move(failed));
		return n;
	};
	// Stops at the root of each term, so normalize_term sees every term whole.
	auto outside_terms = [](tref, tref parent) {
		return parent == nullptr || !tau::get(parent).is_term();
	};
	tref res = pre_order<node>(fm).apply_unique(normalize_term, outside_terms);
	LOG_TRACE << "normalize_ba_terms/result: " << LOG_FM(res);
	return r.with_value(res);
}

/** @internal @copydoc normalize_with_temp_simp @endinternal */
template <NodeType node>
result<tref> normalize_with_temp_simp(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	LOG_TRACE << "normalize_with_temp_simp/fm: " << LOG_FM(fm);
	// Widening reads a constant as one, so the constants are merged first;
	// a complement whose bits depend on the width waits for the pass.
	fm = fuse_constants<node>(fm);
	// Widen right after, before anything else runs; a BA's own width-cap
	// violation returns nullptr and must propagate rather than crash
	// downstream.
	TAU_TRY(fm, pack_widen_arithmetic<node>(fm));
	if (!fm) {
		return r.with_assert_check_error(code::internal_error,
			messages::temp_normalization_produced_no_formula);
	}
	tref normalized_fm = nullptr;
	{
		auto sg = r.open("normalize");
		TAU_TRY_OR(normalized_fm, normalize<node>(fm),
			code::internal_error,
			"quantifier/temporal normalization failed");
	}
	fm = normalized_fm;
	LOG_DEBUG << "Normalized quantifier and temporal layers: " << LOG_FM(fm);
	// Substitution based eliminations rebuild nodes without running the
	// construction hooks, so trivially foldable residues (constant
	// equations, quantifiers over T/F...) may survive; rebuild with hooks
	// and fold the remaining trivial quantifiers.
	fm = fold_trivial_quantifiers<node>(tau::reget(fm));
	// Apply present function/predicate definitions
	{
		auto sg = r.open("expand_definitions");
		TAU_TRY(tref expanded_fm, expand_defs_until_settled<node>(fm,
			[](tref n) -> result<tref> {
				return result<tref>(n);
			},
			[](tref n) -> result<tref> {
				return normalize<node>(n);
			}));
		fm = expanded_fm;
	}

	LOG_DEBUG << "After expanding the definitions: " << LOG_FM(fm);
	TAU_TRY(fm, normalize_ba_terms<node>(fm));
	LOG_DEBUG << "After normalizing the BA constants of each term: "
		<< LOG_FM(fm);
	if (tau::get(fm).equals_T() || tau::get(fm).equals_F()) {
		LOG_TRACE << "normalize_with_temp_simp/fm: " << LOG_FM(fm);
		return r.with_assert_check_value(fm);
	}
	// If after normalization no temporal quantifier is present, the formula
	// is non-temporal
	if (!tau::get(fm).find_top(is_temporal_quantifier<node>)) {
		LOG_TRACE << "normalize_with_temp_simp/fm: " << LOG_FM(fm);
		return r.with_assert_check_value(fm);
	}
	// A formula normalize_temporal_quantifiers leaves as written (a
	// full-LTL operator, or nested temporal operators reading step
	// t only) still has its negations in place and its temporal layer is
	// not in DNF: expression_paths would fork below a negation and turn
	// !(X || Y) into !X || !Y. The LTL pipeline owns such a formula and
	// pushes its negations itself.
	if (temporal_layer_left_as_written<node>(fm)) {
		LOG_DEBUG << "Full LTL operator, or nested temporal "
			"operators, present: the temporal layer is left to the LTL "
			"pipeline";
		LOG_TRACE << "normalize_with_temp_simp/fm: " << LOG_FM(fm);
		return r.with_assert_check_value(fm);
	}
	// The temporal layer in reduced DNF before its clauses are read one
	// by one. reduce reads each always and sometimes statement as a
	// literal, sometimes by its dual (`sometimes !a` is `!always a`), and
	// folds clauses that differ in one literal: without it the clauses
	// of a chain of `<->` over always statements do not fold (a
	// tautology of four statements gives 16 clauses), and a caller that
	// negates the normal form (valid, is_tau_impl) walks every choice of
	// one literal per clause, millions of paths. temporal_layer_to_dnf
	// distributes with a reduce after each step, the always statements
	// of a clause kept apart when every statement starts at the same
	// step (always_statements_start_together), merged otherwise, as a
	// clause's always part starts at its deepest lookback; the clauses
	// are then merged and reduced as a whole. A part without a future
	// operator is read at step 0 (normalize_temporal_quantifiers leaves
	// it as written), so a negation this pushes into it keeps its
	// meaning.
	{
		auto sg = r.open("temporal_layer_to_dnf");
		TAU_TRY(tref dnf, temporal_layer_to_dnf<node>(fm));
		dnf = merge_clause_always_statements<node>(dnf);
		TAU_TRY(dnf, reduce<node>(dnf));
		fm = dnf;
	}
	LOG_DEBUG << "Temporal layer in reduced DNF: " << LOG_FM(fm);
	if (tau::get(fm).equals_T() || tau::get(fm).equals_F()
		|| !tau::get(fm).find_top(is_temporal_quantifier<node>))
	{
		LOG_TRACE << "normalize_with_temp_simp/fm: " << LOG_FM(fm);
		return r.with_assert_check_value(fm);
	}
	tref nn = tau::_F();
	for (tref clause : expression_paths<node>(fm)) {
		// A path can take an always member from each of several chains.
		if (const tref mc = flatten_always_conjuncts<node>(clause);
			mc != clause)
		{
			trefs ms = get_leaves<node>(mc, tau::wff_and);
			for (tref& m : ms) if (is_child<node>(m, tau::wff_always)) {
				TAU_TRY(const tref b, normalize_parts<node>(
					tau::trim2(m), normalize_non_temp<node>));
				m = tau::build_wff_always(b);
			}
			clause = tau::build_wff_and(ms);
			TAU_TRY(clause, normalize_ba_terms<node>(clause));
		}
		if (auto simplified = simplify_temporal_clause<node>(clause)) {
			nn = tau::build_wff_or(nn, *simplified);
		} else {
			LOG_DEBUG << "Unsatisfiable temporal clause dropped: "
				<< LOG_FM(clause);
		}
	}
	DBG(assert(nn != nullptr);)
	if (!nn) {
		return r.with_assert_check_error(code::internal_error,
			messages::temp_normalization_produced_no_formula);
	}
	LOG_DEBUG << "Temporal DNF after simplifying each clause: " << LOG_FM(nn);
	LOG_TRACE << "normalize_with_temp_simp/nn: " << LOG_FM(nn);
	return r.with_assert_check_value(nn);
}

/**
 * @internal
 * @brief Creates an enumerated (concrete) step of the recurrence main formula.
 *
 *  Fixes the first offset to @p i and all remaining offsets to 0.
 * @tparam node Tree node type.
 * @param form The recurrence main formula to instantiate.
 * @param i The concrete index to assign to the first offset.
 * @param offset_arity The total number of offsets to generate.
 * @return The main formula with the first offset set to @p i and the rest to 0.
 *
 * @par Example
 * @code{.cpp}
 * // "h(Y)" (a fixed-point call, no offset) instantiated at concrete steps
 * auto nso_rr = get_bf_nso_rr(
 *     "h[n](X):tau := h[n - 1](X)'."
 *     "h[0](X):tau := X.", "h(Y)").value();
 * auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
 * tref main = rr_captures.main->get(); // "h(Y)"
 * tref step0 = build_enumerated_main_step<node_t>(main, 0, 1);
 * // tau::get(step0).to_str() == "h[0](Y)"
 * tref step3 = build_enumerated_main_step<node_t>(main, 3, 1);
 * // tau::get(step3).to_str() == "h[3](Y)"
 * @endcode
 * @endinternal
 */
// enumerates index in main with step i - used for finding a fixed point
template <NodeType node>
tref build_enumerated_main_step(tref form, size_t i, size_t offset_arity) {
	using tau = tree<node>;
	LOG_TRACE << "build_enumerated_main_step/form: " << LOG_FM(form);
	LOG_TRACE << "build_enumerated_main_step/i: " << LOG_VAL(i);
	subtree_map<node, tref> changes;
	trefs ofs; // create offsets node
	ofs.push_back(tau::get(tau::offset, tau::get_integer(static_cast<int_t>(i))));
	for (size_t o = 1; o < offset_arity; ++o)
		ofs.push_back(tau::get(tau::offset, tau::get_integer(0)));

	// create enumerated replacement
	const auto& t = tau::get(form)[0][0];
	changes[t.get()] = tau::get(t.value,
		{ t.first(), tau::get(tau::offsets, ofs), t.second() },
		t.right_sibling());
	tref step_form = rewriter::replace<node>(form, changes);
	LOG_TRACE << "build_enumerated_main_step/step_form: " << LOG_FM(step_form);
	return step_form;
}

/** @internal @copydoc get_unbindable_relative_offset @endinternal */
template <NodeType node>
tref get_unbindable_relative_offset(tref head, tref body) {
	using tau = tree<node>;
	// Every variable an offset in the head mentions is bound for the body.
	// That is not only the head's own offset -- `r[n](x)` -- but also one
	// nested in an argument: `pred(int[t](1)) := int[t-1](1)` binds `t`
	// just as well, and rejecting it would break ordinary definitions.
	// Captures and variables share a name id (transform_ref_args_to_captures
	// builds a capture from its var_name's data), so one set covers this
	// running either before or after that transformation.
	auto offset_vars = [](tref n, std::set<size_t>& out) {
		for (tref offsets : tau::get(n).select_all(is<node, tau::offsets>))
			for (tref v : tau::get(offsets).select_all(
				is<node>({ tau::var_name, tau::capture }))) {
				// The name id is a pool index, stored as size_t.
				const uint64_t sid = tau::get(v).data();
				out.insert(static_cast<size_t>(sid));
			}
	};
	std::set<size_t> bound;
	offset_vars(head, bound);
	for (tref ref : tau::get(body).select_all(is<node, tau::ref>)) {
		std::set<size_t> used;
		offset_vars(ref, used);
		for (size_t v : used) if (!bound.contains(v)) return ref;
	}
	return nullptr;
}

// The rules of @p nso_rr that its main formula reaches through calls: those a
// command uses.
template <NodeType node>
rr<node> rules_reached_from_main(const rr<node>& nso_rr) {
	return rr<node>(rules_reached<node>(calls_in<node>(
			nso_rr.main ? nso_rr.main->get() : nullptr),
		nso_rr.rec_relations), nso_rr.main);
}

// An index of a head or of a call: a number, a variable less a number (the
// variable itself is less 0), or something else, an uninterpreted constant.
struct call_index {
	enum kind_t { number, relative, other } kind = other;
	int_t value = 0;   // the number, or what is taken off the variable
	uint64_t name = 0; // of the variable, or of the constant
	auto operator<=>(const call_index&) const = default;
};

// The indexes of the reference @p ref, in their order. The variables that a
// head binds are captures (transform_ref_args_to_captures).
template <NodeType node>
std::vector<call_index> indexes_of_ref(tref ref) {
	using tau = tree<node>;
	using tt = tau::traverser;
	std::vector<call_index> out;
	for (auto offset : (tt(ref) | tau::offsets || tau::offset)()) {
		const auto& t = offset[0];
		call_index i;
		if (t.is_integer()) i = { call_index::number, t.get_integer(), 0 };
		else if (t.is(tau::capture))
			i = { call_index::relative, 0, t.data() };
		else if (t.is(tau::shift) && t[0].is(tau::capture))
			i = { call_index::relative, get_payload_int<node>(t[1]),
				t[0].data() };
		else if (t.has_child()) i.name = t[0].data();
		out.push_back(i);
	}
	return out;
}

// The indexes at which each rule of a recurrence applies, and those its body
// calls from there: a relation between tuples of numbers. A definition without an
// index is a relation on the empty tuple.
//
// A rule applies at the numbers that its head has at its fixed indexes, from
// which no step back of its body falls below 0, and that no more specific rule
// takes whatever the arguments: a head that repeats a parameter leaves the
// other arguments to the rules after it.
template <NodeType node>
struct index_relation {
	using tau = tree<node>;
	using numbers_t = std::vector<int_t>;
	using variables_t = std::map<uint64_t, int_t>;

	using state_t = std::pair<rr_sig, numbers_t>; // a call at numbers

	struct call {
		rr_sig sig;
		std::vector<call_index> at;
	};
	struct rule {
		rr_sig sig;
		std::vector<call_index> at;
		bool any_arguments;
		std::vector<call> calls; // as written
	};
	std::vector<rule> rules;
	std::map<rr_sig, std::vector<size_t>> of; // the most specific first

	// @p rs with captures
	explicit index_relation(const rewriter::rules& rs) {
		for (const auto& [head, body]
			: order_rules_most_specific_first<node>(rs))
		{
			tref h = get_ref<node>(head->get());
			if (!h) continue;
			rule r{ get_rr_sig<node>(h), indexes_of_ref<node>(h),
				takes_any_arguments<node>(h), {} };
			for (tref ref : tau::get(body->get()).select_all(
				is<node, tau::ref>))
					r.calls.push_back({ get_rr_sig<node>(ref),
						indexes_of_ref<node>(ref) });
			of[r.sig].push_back(rules.size());
			rules.push_back(std::move(r));
		}
	}

	// What the index variables of @p r are at the numbers @p at, or nothing
	// where the rule does not apply whatever the arguments.
	static std::optional<variables_t> variables(const rule& r,
		const numbers_t& at)
	{
		if (r.at.size() != at.size()) return {};
		variables_t v;
		for (size_t k = 0; k != at.size(); ++k) {
			const call_index& i = r.at[k];
			if (i.kind == call_index::other || (i.kind == call_index::number
				&& i.value != at[k])) return {};
			if (i.kind != call_index::relative) continue;
			if (v.emplace(i.name, at[k]).first->second != at[k]) return {};
		}
		for (const call& c : r.calls) for (const call_index& i : c.at)
			if (i.kind == call_index::relative) {
				auto it = v.find(i.name);
				if (it != v.end() && it->second < i.value) return {};
			}
		return v;
	}

	// The calls that the call @p s can make: those of each rule that may take it,
	// up to one that takes it whatever the arguments. A call has no numbers where
	// one of its indexes is none.
	std::vector<state_t> calls_of(const state_t& s) const {
		std::vector<state_t> out;
		auto it = of.find(s.first);
		if (it == of.end()) return out;
		const bool open = s.second.size() != s.first.offset_arity;
		for (size_t i : it->second) {
			const auto v = open ? variables_t{}
				: variables(rules[i], s.second);
			if (!v) continue;
			for (const call& c : rules[i].calls) {
				numbers_t at;
				for (const call_index& k : c.at) {
					if (k.kind == call_index::number)
						at.push_back(k.value);
					else if (auto b = v->find(k.name);
						k.kind == call_index::relative
							&& b != v->end())
						at.push_back(b->second - k.value);
				}
				if (at.size() != c.at.size()) at.clear();
				out.emplace_back(c.sig, std::move(at));
			}
			if (rules[i].any_arguments && !open) break;
		}
		return out;
	}

	// Whether the calls that the rules can make lead from @p start into a circle.
	// @p done holds the calls known to lead into none; a call that the walk
	// is below has false there.
	bool circle_from(const state_t& start, std::map<state_t, bool>& done) const {
		std::vector<std::pair<state_t, std::vector<state_t>>> path;
		auto enter = [&](const state_t& s) {
			check_limits();
			done.emplace(s, false);
			path.emplace_back(s, calls_of(s));
		};
		if (!done.contains(start)) enter(start);
		while (!path.empty()) {
			auto& [at, todo] = path.back();
			if (todo.empty()) {
				done[at] = true;
				path.pop_back();
				continue;
			}
			const state_t s = std::move(todo.back());
			todo.pop_back();
			if (auto it = done.find(s); it == done.end()) enter(s);
			else if (!it->second) return true;
		}
		return false;
	}
};

/**
 * @internal
 * @brief Validates a recurrence relation.
 *
 *  Checks that no rule's body uses a relative offset its head does not bind
 *  (`get_unbindable_relative_offset`), that the main formula has no relative
 *  offsets, and that no rule's head contains a shift offset. A rule may call
 *  any index, also a later one than its own (`g[n,0](x) := g[n,1](x)`): a call
 *  at numbers has a value unless it comes back to itself. That the expansion
 *  tells (`expand_once`), and for a fixed point calculate_fixed_point.
 *
 *  Only the rules the main formula reaches are checked
 *  (rules_reached_from_main): a definition wrong in itself, which the session
 *  keeps (`g[n-1](x) := T`), refuses the commands that call it, and no other.
 * @tparam node Tree node type.
 * @param nso_rr The recurrence relation to validate.
 * @return `true` if all validity conditions are satisfied, or a
 * `code::type_error` report that names the first violation.
 *
 * @par Example
 * @code{.cpp}
 * // As in nso_rr_apply, offsets must first be transformed to captures so
 * // the relative-offset variable ("n") is recognized as such.
 * auto nso_rr = get_bf_nso_rr(
 *     "h[n](X):tau := h[n - 1](X)'."
 *     "h[0](X):tau := X.", "h[8](Y)").value();
 * auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
 * CHECK( is_valid<node_t>(rr_captures).has_value() );
 * @endcode
 * @endinternal
 */
template <NodeType node>
result<bool> is_valid(const rr<node>& all_rules) {
	result<bool> r;
	const rr<node> nso_rr = rules_reached_from_main<node>(all_rules);
	LOG_TRACE << "is_valid/nso_rr: " << LOG_RR(nso_rr);
	for (const auto& rel : nso_rr.rec_relations)
		if (tref ref = get_unbindable_relative_offset<node>(
			rel.first->get(), rel.second->get()); ref)
	{
		return r.with_error(code::type_error,
			"a recurrence relation uses the relative offset of a "
			"term its head does not bind",
			{{label::value,
				truncate_for_message(TAU_TO_STR(ref))}});
	}
	TAU_TRY_VOID(refuse_letter_index<node>(nso_rr.main->get()));
	TAU_TRY_VOID(refuse_shifted_head<node>(nso_rr.rec_relations));
	LOG_DEBUG << "Recurrence relation is valid: every relative offset is "
		"bound, and no head shifts";
	return r.with_value(true);
}

// Whether a call in the main formula of @p defs can come back to itself by the
// rules, as far as names and indexes tell: `p(x) := x = 0 || p(x - {1})` does,
// `f[n](x) := f[n-1](x)` at `f[3]` does not. A definition that calls such a one is
// read before any argument tells whether it ends.
template <NodeType node>
bool calls_can_come_back(const rr<node>& defs) {
	using tau = tree<node>;
	using relation_t = index_relation<node>;
	using state = typename relation_t::state_t;
	const rr<node> captured = transform_ref_args_to_captures<node>(defs);
	const relation_t relation(captured.rec_relations);
	std::map<state, bool> done;
	return std::ranges::any_of(
		tau::get(captured.main->get()).select_all(is<node, tau::ref>),
		[&](tref ref) {
			state start{ get_rr_sig<node>(ref), {} };
			const auto at = indexes_of_ref<node>(ref);
			if (std::ranges::all_of(at, [](const call_index& i) {
				return i.kind == call_index::number; }))
					for (const call_index& i : at)
						start.second.push_back(i.value);
			return relation.circle_from(start, done);
		});
}

/**
 * @internal
 * @brief The rules of @p defs that a fixed point call of @p call_sig reaches:
 * those of its own relation and, transitively, those of every relation their
 * bodies reference. A body reference without offsets (a fixed point call)
 * also reaches the indexed relation of its name and arity.
 * @return @p defs with the other rules left out, and its main kept.
 * @endinternal
 */
template <NodeType node>
rr<node> rules_reached_by_call(const rr<node>& defs, const rr_sig& call_sig) {
	return rr<node>(rules_reached<node>(std::vector<rr_sig>{ call_sig },
		defs.rec_relations), defs.main);
}

// The values of the calls that a recurrence makes, each calculated when the value of
// another call needs it, and remembered: what calculate_fixed_point compares from step
// to step.
//
// A call is calculated by its rule. In the body, at the arguments, each call that has a
// value is replaced by it, until none is left. A call whose arguments are not those of
// the call it stands in is remembered at fresh arguments, and its value gets the
// arguments put in: `f[n](x) := f[n-1](x + {1})` has one value at each index, not one for
// each argument. A call of a relation that selects its rule by its arguments, or hands
// them to a fixed point (selecting), is remembered at the values of its arguments, which
// are calculated first.
//
// A call can have no value: it needs its own, or no rule takes it where the definitions
// leave it open. That is an error where the value asked for holds the call when all is
// put in, and nowhere else: `T || f[n](x)` needs no f[n](x).
//
// An index of a call moves when it is that of the fixed point call less a number; one that
// a rule gives as a number is the same at every step. The values of two calls that differ
// only in how far their indexes have moved are compared (values_of_call).
template <NodeType node>
struct recurrence_values {
	using tau = tree<node>;
	using tt = tau::traverser;
	using entry = typename expansion_rules<node>::entry;
	using told = typename expansion_pass<node>::told;
	using indexes = std::vector<call_index>;
	using moves_t = std::vector<bool>; // which indexes of a call move
	// the calls that the body of a rule makes at numbers
	using calls_t = std::map<std::pair<rr_sig, indexes>, moves_t>;

	// The values that a call has at the steps, in classes of equal ones.
	struct values_of_call {
		typename node::type kind; // wff or bf
		trefs reps = {};          // the first value of each class
		subtree_map<node, size_t> known = {};
		// Which classes surely differ. A loop is one only where two values in it do.
		std::set<std::pair<size_t, size_t>> differ = {};
		// Two values that are_rounds_equal leaves undecided, and that are equal while
		// no stream changes, stay apart: the search goes on to one that repeats letter
		// for letter. A search that makes more of them than most_kept_apart is
		// undecided, so that one whose values never repeat has an end.
		size_t kept_apart = 0;
	};
	static constexpr size_t most_kept_apart = 4;

	// The value of a call, or why it has none. @p circle: it needs its own.
	struct answer {
		result<tref> value;
		bool circle = false;
	};
	struct lack {
		tref call;
		answer why;
	};
	// A call whose value is being calculated.
	struct frame {
		tref call;
		moves_t moves;
		tref now = nullptr; // the body so far, none before a rule is taken
		calls_t makes = {};
		std::vector<lack> lacks = {}; // the calls in it that have no value
		subtree_unordered_set<node> seen = {};
	};
	// A call that is asked for: as it is remembered, and as it stands in the body.
	struct question {
		tref call;
		moves_t moves;
		tref written;
	};

	const tref form; // the fixed point call, with @p arity indexes
	const size_t arity;
	const index_relation<node> relation;
	const std::shared_ptr<const expansion_rules<node>> rules, untyped_rules;
	// the relations that select their rule by the arguments, and with them those that
	// are remembered at the values of their arguments
	const std::set<rr_sig> selects, at_values;
	// the relations whose fixed point a term step keeps as a call (reduced)
	std::set<rr_sig> kept_in_terms, selects_fixed_point;
	fixed_point_transformer<node> others; // the fixed points of other relations
	// The largest number at an index of the rules and of the call, and the largest step
	// back. Past both, which rule takes a call does not depend on an index that moves.
	size_t max_lookback = 0, max_shift = 0;

	size_t step = 0;
	std::deque<values_of_call> values; // of the fixed point call first
	// the place in values of a call: its name, type, indexes that move, indexes as what
	// they are below the largest that moves, and arguments
	std::map<std::tuple<rr_sig, size_t, moves_t, std::vector<int_t>>,
		subtree_map<node, size_t>> places;
	// the classes by the largest index that moves and the place
	std::map<int_t, std::map<size_t, size_t>> classes;
	// each value as a rule for its call, none for a call that stands for itself
	std::map<moves_t, subtree_map<node, std::optional<entry>>> memory;
	subtree_map<node, entry> unfolded; // see value_at_arguments
	// How many steps back the next step reads, and the first step from which on the
	// next one depends on what these hold alone (state).
	size_t window = 0, comparable_from = 0;
	// whether a call needed its own value: ever, and for want of it the last step has none
	bool circles = false, needs_itself = false;
	std::optional<question> asked;
	// what the calculations report, and why one failed that has no result to return
	result<tref> outcome;

	// The comparisons over the traces the search may ask for: they tell the rounds of
	// a recurrence that never repeats apart for ever.
	size_t games_left = 64;
	// Why two classes that are not known to differ were left undecided: none is set
	// while every two classes surely differ.
	std::optional<report> not_told;

	// The fresh arguments, by place and type, their names, and what stands for them in a
	// remembered value.
	std::map<std::pair<size_t, size_t>, tref> fresh;
	std::set<uint64_t> fresh_names;
	subtree_map<node, tref> parameters;
	std::string fresh_name = "o__argument_";
	bool arguments_move = false; // whether an argument can read the step it stands at

	recurrence_values(const rr<node>& defs, const rr<node>& reached, tref form,
		size_t arity) : form(form), arity(arity), relation(reached.rec_relations),
		rules(rules_of<node>(reached.rec_relations)),
		untyped_rules(rules_of<node>(without_types(reached.rec_relations))),
		selects(selecting(reached.rec_relations, std::identity{})),
		at_values(selecting(reached.rec_relations, std::identity{},
			&rules->fixed_points)), others(defs)
	{
		assert(relation.rules.size() == rules->rules.size());
		auto read = [this](const indexes& at) {
			for (const call_index& i : at) if (i.kind != call_index::other) {
				size_t& largest = i.kind == call_index::number
					? max_lookback : max_shift;
				largest = std::max(largest, static_cast<size_t>(i.value));
			}
		};
		for (const auto& rule : relation.rules) {
			read(rule.at);
			for (const auto& call : rule.calls) read(call.at);
		}
		// a call in an argument reads a fixed index too
		for (tref ref : tau::get(form).select_all(is<node, tau::ref>))
			read(indexes_of_ref<node>(ref));
		window = std::max<size_t>(max_shift, 1) - 1;
		comparable_from = std::max(max_lookback, window);

		auto offset_free = [](rr_sig s) { s.offset_arity = 0; return s; };
		selects_fixed_point = selecting(defs.rec_relations, offset_free);
		for (const auto& [head, _] : defs.rec_relations)
			if (tref h = unwrap_to_ref<node>(head->get()))
				if (const rr_sig s = get_rr_sig<node>(h); s.offset_arity
					&& !selects_fixed_point.contains(offset_free(s)))
						kept_in_terms.insert(offset_free(s));

		arguments_move = hands_in_a_step(form, true) || std::ranges::any_of(
			reached.rec_relations, [](const rewriter::rule& rule) {
				return hands_in_a_step(rule.second->get(), false); });
		auto taken = [this](tref fm) {
			return tau::get(fm).find_top([this](tref n) {
				return is<node, tau::var_name>(n) && tau::get(n).get_string()
					.starts_with(fresh_name); }) != nullptr;
		};
		while (taken(form) || std::ranges::any_of(reached.rec_relations,
			[&taken](const rewriter::rule& rule) {
				return taken(rule.first->get()) || taken(rule.second->get()); }))
					fresh_name += "_";
		moves_t moves(arity);
		moves[0] = true;
		place_of(main_at(0), moves);
	}

	// The class of the value of the fixed point call at index @p i.
	result<size_t> at_step(size_t i) {
		result<size_t> r;
		if (std::cmp_greater(i, std::numeric_limits<int_t>::max()))
			return r.with_error(code::unsupported_operation,
				"the recurrence cannot be computed: its values neither "
				"settle nor repeat up to the largest index",
				{{label::value, truncate_for_message(TAU_TO_STR(form))}});
		step = i;
		const tref call = main_at(i);
		moves_t moves(arity);
		moves[0] = true;
		if (memory[moves].contains(call))
			return r.with_value(classes.at(static_cast<int_t>(i)).at(0));
		std::vector<frame> stack;
		for (asked = question{ call, moves, call };;) {
			check_limits();
			if (asked) {
				const question q = *std::exchange(asked, {});
				if (std::ranges::none_of(stack, [&q](const frame& f) {
					return tau::subtree_equals(f.call, q.call); }))
						stack.push_back({ q.call, q.moves });
				else stack.back().lacks.push_back({ q.call, cyclic() });
			}
			std::optional<answer> got = advance(stack.back());
			if (!got) continue;
			const frame done = std::move(stack.back());
			stack.pop_back();
			if (tref value = got->value.has_value()
				? *r.merge_take(std::move(got->value)) : nullptr)
			{
				TAU_TRY(const size_t c, remember(done, value));
				if (!stack.empty()) continue;
				r.merge(std::exchange(outcome, {}));
				return r.with_value(c);
			} else if (stack.empty()) {
				needs_itself = got->circle;
				r.merge(std::move(got->value));
				return r;
			} else stack.back().lacks.push_back(
				{ done.call, std::move(*got) });
		}
	}

	// The classes that the next step can read. Where they are those of an earlier step,
	// from comparable_from on, all goes on as it did from there: a rule takes a call at
	// every such index or at none, and equal values put into the same body are equal.
	std::vector<size_t> state() const {
		std::vector<size_t> out;
		for (size_t back = 0; back <= std::min(window, step); ++back)
			if (const auto it = classes.find(static_cast<int_t>(step - back));
				it != classes.end())
					for (const auto& [place, c] : it->second)
						out.insert(out.end(), { back, place, c });
		return out;
	}

	// The value of the fixed point call at index @p i, of class @p c, with every rule
	// applied before it is reduced: its text does not hang on what was remembered. Where a
	// call in it has no value it may have no such text.
	result<tref> value_at(size_t i, size_t c) {
		result<tref> r;
		if (!circles) {
			frame f{ main_at(i), {} };
			auto text = expand_until_settled<node>(*rules, f.call);
			if (text.has_value()) {
				f.now = *r.merge_take(std::move(text));
				put_in_fixed_points(f);
				r.merge(std::exchange(outcome, {}));
				if (f.lacks.empty()) {
					TAU_TRY(tref value, reduced(f.now, values[0].kind));
					return r.with_value(value);
				}
			}
		}
		return r.with_value(values[0].reps[c]);
	}

	// The class of the value @p v among the values @p of.
	//
	// Equal trees first, then equivalence with a representative of each class, the
	// newest first: normalization is not canonical. Over tau the equality is that of sets
	// of programs (are_bf_equal), a congruence of the operations the rules apply.
	// The representatives are pairwise decided different, so a value decided equal to one
	// of them is in its class whatever the other comparisons say. Only when none is, an
	// undecided one is the error of the search: read as "not equivalent" it would open a
	// class for a value already seen, and make a loop where there is a fixed point.
	result<size_t> class_of(values_of_call& of, tref v) {
		result<size_t> r;
		// `always always p` is `always p`: without this each round of
		// `r[n]() := always r[n-1]()` would be another text
		if (of.kind == tau::wff) v = unnest_nested_always<node>(v);
		if (auto it = of.known.find(v); it != of.known.end())
			return r.with_value(it->second);
		// the calls of the values no rule resolves are read as values
		// of their own (read_unresolved_calls)
		fixed_point_patterned_scope calls_of_values(&selects);
		std::optional<result<bool>> undecided;
		bool apart = false;
		std::vector<size_t> differs;  // the classes v surely is not in
		std::optional<report> unsure; // why v may be in another one
		for (size_t c = of.reps.size(); c-- > 0; ) {
			std::optional<bool> as_values;
			auto same = of.kind == tau::wff
				? are_rounds_equal<node>(v, of.reps[c], games_left, as_values)
				: are_bf_equal<node>(v, of.reps[c]);
			if (same.has_value()) {
				if (*r.merge_take(std::move(same))) {
					of.known.emplace(v, c);
					return r.with_value(c);
				}
				differs.push_back(c);
			// Equal or not as values, the two stay apart, and nothing is
			// said of a loop that holds no others.
			} else if (as_values) {
				apart = apart || *as_values;
				if (!unsure) unsure.emplace(std::move(same).report());
			} else if (!undecided) undecided.emplace(std::move(same));
		}
		if (undecided) {
			r.merge(std::move(*undecided));
			return r;
		}
		if (apart && ++of.kept_apart > most_kept_apart) {
			r.merge(undecided_rounds(v));
			return r;
		}
		if (unsure && !not_told) not_told = std::move(unsure);
		const size_t c = of.reps.size();
		for (size_t other : differs) of.differ.emplace(other, c);
		of.reps.push_back(v);
		of.known.emplace(v, c);
		return r.with_value(c);
	}

	result<tref> undecided_rounds(tref v) {
		result<tref> r;
		if (not_told) r.report().append(std::move(*not_told));
		return r.with_error(code::solver_error, "the equivalence could not "
			"be decided: whether the rounds of a recurrence come to a fixed "
			"point depends on rounds that may be the same or not",
			{{label::value, truncate_for_message(TAU_TO_STR(v))}});
	}

	// Keeps in @p r why @p what has no value, where the answer does not need it: for the
	// debug log, not for the user.
	static void not_needed(result<tref>& r, tref what, report&& why) {
		append_rejected_candidate(r, "not needed for the value of the call",
			TAU_TO_STR(what), std::move(why));
		hide_rejected_candidates(r.report(), [](const std::string& m) {
			LOG_DEBUG << "Not needed for a fixed point: " << m; });
	}

	// Whether @p v holds a call whose value is not known: of a name without a
	// definition, at an index that no rule covers, or a fixed point call that is kept for
	// one of these. An application of a quantified function is none. The fixed point that
	// is calculated here, in its own value, is another matter: asked for with @p own.
	bool holds_open_call(tref v, bool own = false) {
		return tau::get(v).find_top([this, own](tref n) {
			return is_definition_call<node>(n)
				&& own == (others.fpcall(get_rr_sig<node>(ref_of(n)))
					&& others.reaches_circular_value(n)); }) != nullptr;
	}

	answer needs_own_value(result<tref> why) {
		circles = true;
		return { std::move(why), true };
	}
	answer cyclic() {
		result<tref> r;
		return needs_own_value(r.with_error(code::type_error,
			"the recurrence relation is cyclic",
			{{label::value, truncate_for_message(TAU_TO_STR(form))}}));
	}

private:
	tref main_at(size_t i) const {
		return build_enumerated_main_step<node>(form, i, arity);
	}

	static tref ref_of(tref call) { return unwrap_to_ref<node>(call); }

	static rewriter::rules without_types(const rewriter::rules& typed) {
		auto strip = [](const htref& h) { return tau::geth(untyped(h->get())); };
		rewriter::rules out;
		for (const auto& [head, body] : typed)
			out.emplace_back(strip(head), strip(body));
		return out;
	}
	static tref untyped(tref n) {
		auto strip = [](tref m) { return untype<node>(m); };
		return pre_order<node>(n).apply_unique(strip);
	}

	// The relations of @p rules, by what @p key makes of their signature, whose value
	// at given arguments is not their value at fresh variables with the arguments
	// put in: one with a rule whose parameters are not distinct variables
	// (`g[n](x, x) := T`), or which hands a parameter of its own to such a relation or
	// to a call of @p fixed_points: the fixed point at a variable can be the default of
	// a loop where it settles at the argument, and is no Boolean function of it.
	static std::set<rr_sig> selecting(const rewriter::rules& rules, auto key,
		const std::unordered_map<rr_sig, rr_sig>* fixed_points = nullptr)
	{
		std::set<rr_sig> found;
		auto hands_parameter = [&](tref body) {
			return tau::get(body).find_top([&](tref ref) {
				if (!is<node, tau::ref>(ref)) return false;
				const rr_sig sig = get_rr_sig<node>(ref);
				return (found.contains(key(sig))
						|| (fixed_points && fixed_points->contains(sig)))
					&& std::ranges::any_of(ref_arg_terms<node>(ref),
						[](tref a) { return tau::get(a).find_top(
							is<node, tau::capture>) != nullptr; });
			}) != nullptr;
		};
		for (size_t before = 1; before != found.size(); ) {
			before = found.size();
			for (const auto& [head, body] : rules)
				if (tref h = ref_of(head->get()); h
					&& (!takes_any_arguments<node>(h)
						|| hands_parameter(body->get())))
					found.insert(key(get_rr_sig<node>(h)));
		}
		return found;
	}

	// Whether some call hands in an argument that reads the step it stands at. A
	// constant, a variable, free or bound, and a read of a fixed step do not. A
	// parameter hands on what its own call was given; what is put in later for one of
	// the call calculated here, or for a call in an argument, is not known.
	static bool hands_in_a_step(tref fm, bool in_form) {
		auto moves = [in_form](tref n) {
			return is<node, tau::ref>(n)
				|| (in_form && is<node, tau::capture>(n))
				|| (is_child<node>(n, tau::io_var)
					&& !is_io_initial<node>(n));
		};
		return std::ranges::any_of(
			tau::get(fm).select_all(is<node, tau::ref_args>),
			[&moves](tref args) {
				return tau::get(args).find_top(moves) != nullptr; });
	}

	result<tref> unsupported(const char* why, tref call) const {
		result<tref> r;
		return r.with_error(code::unsupported_operation,
			std::string("the recurrence cannot be computed: ") + why,
			{{label::value, truncate_for_message(TAU_TO_STR(call))},
			 {label::name, truncate_for_message(TAU_TO_STR(form))}});
	}

	// The largest of the indexes @p at that moves, or -1.
	static int_t top_of(const indexes& at, const moves_t& moves) {
		int_t top = -1;
		for (size_t k = 0; k != at.size(); ++k)
			if (moves[k]) top = std::max(top, at[k].value);
		return top;
	}

	// Adds to @p f the calls that rule @p i makes at the indexes of its call. Below the
	// numbers of the rules a call can be made by a number and by a letter: it moves then.
	void add_calls(frame& f, size_t i) const {
		const indexes at = indexes_of_ref<node>(ref_of(f.call));
		const auto& rule = relation.rules[i];
		std::map<uint64_t, std::pair<int_t, bool>> letters;
		for (size_t k = 0; k != at.size(); ++k) {
			auto& [value, moves] = letters[rule.at[k].name];
			value = at[k].value;
			moves = moves || f.moves[k];
		}
		for (const auto& call : rule.calls) {
			indexes to = call.at;
			moves_t moves;
			for (call_index& k : to) {
				const bool relative = k.kind == call_index::relative;
				moves.push_back(relative && letters[k.name].second);
				if (relative) k = { call_index::number,
					letters[k.name].first - k.value, 0 };
			}
			moves_t& known = f.makes.try_emplace({ call.sig, to }, moves)
				.first->second;
			for (size_t k = 0; k != moves.size(); ++k)
				known[k] = known[k] || moves[k];
		}
	}

	moves_t moves_of(const frame& f, const rr_sig& sig, const indexes& at) const {
		const auto it = f.makes.find({ sig, at });
		return it == f.makes.end() ? moves_t(at.size()) : it->second;
	}

	// One round of the calculation of @p f: the value once there is nothing left to put
	// in, none while it goes on, with the question in `asked` where it needs one.
	std::optional<answer> advance(frame& f) {
		expansion_round round;
		expansion_pass<node> pass(*rules, round);
		if (!f.now) {
			const auto taken = pass.rule_of(f.call, rule_counting);
			round.count(*rules);
			if (taken.fit != rule_fit::takes) return without_rule(f, taken.fit);
			add_calls(f, taken.rule);
			f.now = canonize_quantifier_ids<node>(taken.body);
			return {};
		}
		pass.tell = [&](tref call) { return tell(f, call); };
		const tref next = pass(f.now);
		if (rule_counting) {
			round.finish();
			round.count(*rules);
		}
		if (outcome.has_error()) return answer{ std::exchange(outcome, {}) };
		if (asked && !tau::get(next).find_top([this](tref n) {
			return tau::subtree_equals(n, asked->written); })) asked.reset();
		if (round.took && !pass.failed) {
			f.now = canonize_quantifier_ids<node>(next);
			if (!f.seen.insert(expansion_state<node>(f.now)).second && !asked)
				return needs_own_value(
					definition_expansion_cycles<node>(f.now));
			return {};
		}
		if (asked || put_in_fixed_points(f)) return {};
		return finished(f);
	}

	// What is known of the call @p call in the body of @p f: its value, or that it stays,
	// until an answer to what it asks for. The rules say what a call without an index is.
	std::optional<told> tell(frame& f, tref call) {
		const tref ref = ref_of(call);
		const rr_sig sig = get_rr_sig<node>(ref);
		const indexes at = indexes_of_ref<node>(ref);
		if (at.empty() || std::ranges::any_of(at, [](const call_index& i) {
			return i.kind != call_index::number; })) return {};
		const trefs args = ref_arg_terms<node>(ref);
		tref as = call, key = call;
		if (at_values.contains(sig)) {
			if (!std::ranges::all_of(args, [this](tref a) {
				return rules->is_written_out(a); })) return told{};
			as = key = with_computed_args(call);
			if (!key) return told{};
		} else {
			const trefs own = ref_arg_terms<node>(ref_of(f.call));
			if (!std::ranges::all_of(args, [&own](tref a) {
				return std::ranges::any_of(own, [a](tref o) {
					return tau::subtree_equals(a, o); }); }))
						key = with_fresh_args(call);
		}
		const moves_t moves = moves_of(f, sig, at);
		const auto& known = memory[moves];
		const auto it = known.find(key);
		if (it == known.end()) {
			// the last one asked for: it may drop the calls in its arguments
			if (std::ranges::none_of(f.lacks, [key](const lack& l) {
				return tau::subtree_equals(l.call, key); }))
					asked = question{ key, moves, call };
			return told{};
		}
		read(top_of(at, moves));
		if (!it->second) return told{};
		if (holds_fresh(it->second->rule.second->get()))
			return told{ value_at_arguments(f, key, call), call };
		return told{ &*it->second, as };
	}

	// The value of @p call, remembered at fresh arguments as @p key, where that value reads
	// an argument at another step than its own: by the rules, applied until none is left.
	const entry* value_at_arguments(frame& f, tref key, tref call) {
		if (auto it = unfolded.find(call); it != unfolded.end()) return &it->second;
		auto value = expand_until_settled<node>(*rules, call);
		if (value.has_value()) return &unfolded.emplace(call, entry({
			tau::geth(call), tau::geth(*outcome.merge_take(std::move(value)))
			})).first->second;
		f.lacks.push_back({ key, { std::move(value) } });
		return nullptr;
	}

	// @p call with each argument at its value: `y | x` at 2 and 1 is 3, and at 3 and 1
	// again. As the rules write them, `2 | 1`, `(2 | 1) | 1` and so on, the arguments would
	// make a new call of each step.
	tref with_computed_args(tref call) {
		return with_arguments<node>(call, [this](tref arg, size_t) {
			if (tau::get(arg).find_top(is<node, tau::ref>)) return arg;
			auto value = outcome.merge_take(
				bf_reduced_dnf<node>(fuse_constants<node>(arg)));
			return value ? *value : nullptr;
		});
	}

	// @p call with each argument replaced by a fresh one of its type: a variable, or
	// where an argument can read the step it stands at, a stream. `G (x = 0) ||
	// G (x != 0)` holds for each value x and not for each stream, and a value is
	// normalized before the argument is put in.
	tref with_fresh_args(tref call) {
		size_t k = 0;
		return with_arguments<node>(call, [&](tref, size_t type) {
			tref& arg = fresh[{ k++, type }];
			if (arg) return arg;
			const tref name = build_var_name<node>(
				fresh_name + std::to_string(fresh.size()));
			arg = arguments_move ? build_out_var_at_t<node>(name, type)
				: tau::build_bf_variable(name, type);
			fresh_names.insert(tau::get(name).data());
			parameters.emplace(tau::get(arg).first(), tau::get(
				node(tau::capture, tau::get(name).data())));
			return arg;
		});
	}

	bool holds_fresh(tref n) const {
		return tau::get(n).find_top([this](tref m) {
			return is<node, tau::var_name>(m)
				&& fresh_names.contains(tau::get(m).data()); }) != nullptr;
	}

	// The value of a call at @p top, the largest index that moves, is used at this step.
	void read(int_t top) {
		if (top < 0 || step <= static_cast<size_t>(top) + window + 1) return;
		window = step - static_cast<size_t>(top) - 1;
		comparable_from = std::max(comparable_from, step);
	}

	// The place in `values` of the call @p call of which @p moves tells what moves.
	size_t place_of(tref call, const moves_t& moves) {
		const tref ref = ref_of(call);
		const indexes at = indexes_of_ref<node>(ref);
		const int_t top = top_of(at, moves);
		std::vector<int_t> below;
		for (size_t k = 0; k != at.size(); ++k)
			below.push_back(moves[k] ? top - at[k].value : at[k].value);
		const auto& t = tau::get(call);
		const tref args = tt(ref) | tau::ref_args | tt::ref;
		const size_t place = places[{ get_rr_sig<node>(ref), t.get_ba_type(), moves,
			std::move(below) }].try_emplace(args ? args : tau::_T(), values.size())
				.first->second;
		if (place == values.size()) values.push_back({ t.get_type() });
		return place;
	}

	// Keeps the value @p v of the call of @p f: the representative of its class, so that
	// what is calculated from it depends on the class alone. The class, where an index
	// moves.
	result<size_t> remember(const frame& f, tref v) {
		result<size_t> r;
		// normalize numbers the quantifiers of each temporal part by itself: one can
		// have the number of a variable that is free beside it
		v = canonize_quantifier_ids<node>(v);
		size_t c = 0;
		const indexes at = indexes_of_ref<node>(ref_of(f.call));
		if (const int_t top = top_of(at, f.moves); top >= 0) {
			const size_t place = place_of(f.call, f.moves);
			TAU_TRY(c, class_of(values[place], v));
			v = values[place].reps[c];
			classes[top][place] = c;
			read(top);
			if (!past_numbers(at, f.moves))
				comparable_from = std::max(comparable_from, step);
		}
		auto& kept = memory[f.moves][f.call];
		if (!tau::subtree_equals(v, f.call)) kept.emplace(rewriter::rule{
			tau::geth(rewriter::replace<node>(f.call, parameters)),
			tau::geth(rewriter::replace<node>(v, parameters)) });
		return r.with_value(c);
	}

	// Whether which rule takes a call at the indexes @p at, of which @p moves tells what
	// moves, is the same at every later step. Each that moves counts: in g[2,1] the
	// second can still be at a number of a rule when the first is past them all.
	bool past_numbers(const indexes& at, const moves_t& moves) const {
		if (top_of(at, moves) < 0) return false;
		for (size_t k = 0; k != at.size(); ++k)
			if (moves[k] && (std::cmp_less_equal(at[k].value, max_lookback)
				|| std::cmp_less(at[k].value, max_shift))) return false;
		return true;
	}

	// The answer for the call of @p f, which no rule surely takes. Where a number of the
	// rules or a step back below 0 can be the reason, such as g[0](x) of a recurrence
	// without a base rule, the call stands for itself.
	answer without_rule(const frame& f, rule_fit fit) const {
		result<tref> r;
		if (auto why = why_left(f, f.call, fit)) return { std::move(*why) };
		if (!past_numbers(indexes_of_ref<node>(ref_of(f.call)), f.moves))
			return { r.with_value(f.call) };
		const std::string value = truncate_for_message(TAU_TO_STR(f.call));
		if (!tau::subtree_equals(f.call, main_at(step))) return {
			r.with_error(code::type_error, "no rule of the recurrence applies to a "
				"call it makes, at the indexes past its fixed-index rules, and "
				"the value of the call depends on it; the definitions leave its "
				"value open there", {{label::value, value},
				{label::name, truncate_for_message(TAU_TO_STR(form))}}) };
		// The heads of the rules that define the call show which indexes and arguments
		// the definitions cover.
		std::string heads;
		for (const auto& rule : rules->rules)
			if (tref h = ref_of(rule.rule.first->get()); h && defines_call(
				get_rr_sig<node>(h), get_rr_sig<node>(ref_of(f.call))))
					heads += (heads.empty() ? "" : ", ")
						+ TAU_TO_STR(rule.rule.first->get());
		return { r.with_error(code::type_error, "no recurrence rule applies "
			"to the call past its fixed-offset rules; it does not match its "
			"definitions (an index no rule covers, such as one a rule would take "
			"below 0, or an argument, kind or type mismatch between the call site "
			"and the rules)", {{label::value, value},
			{label::expected, truncate_for_message(heads)}}) };
	}

	// Why the call @p call has no value though a definition is there for it, or none where
	// no rule covers it: it stands for itself then. One that only the types of its
	// arguments keep from its rule would be a new value at each index.
	std::optional<result<tref>> why_left(const frame& f, tref call, rule_fit fit)
		const
	{
		result<tref> r;
		if (fit == rule_fit::open) return rule_depends_on_values<node>(call);
		if (fit != rule_fit::no) return unsupported("a relation that selects its "
			"rule by its arguments is called with an argument whose value "
			"depends on itself", call);
		if (untyped_rules->fit_of(untyped(call)) != rule_fit::no)
			return r.with_error(code::type_error, "a call remains after every rule "
				"was applied: the definition that would expand it takes "
				"arguments of other types",
				{{label::value, truncate_for_message(TAU_TO_STR(call))}});
		const indexes at = indexes_of_ref<node>(ref_of(call));
		const moves_t moves = moves_of(f, get_rr_sig<node>(ref_of(call)), at);
		if (top_of(at, moves) >= 0 && std::ranges::contains(at, call_index::other,
			&call_index::kind)) return unsupported("a call has a constant beside "
				"an index that moves with the step", call);
		return {};
	}

	// Puts in the values of the fixed point calls of other relations that are left in the
	// body of @p f, and tells whether that changed it. The call of a relation whose value
	// depends on itself stays: that value is what is being calculated.
	bool put_in_fixed_points(frame& f) {
		subtree_map<node, tref> changes;
		for (tref call : tau::get(f.now).select_all(is_definition_call<node>)) {
			if (!others.fpcall(get_rr_sig<node>(ref_of(call)))
				|| others.reaches_circular_value(call)
				|| std::ranges::any_of(f.lacks, [call](const lack& l) {
					return tau::subtree_equals(l.call, call); })) continue;
			const tref value = others.expand_term(call);
			auto why = std::exchange(others.outcome, {});
			if (!value && !why.has_error()) why.error(code::internal_error,
				"calculate_fixed_point: a call in a step has no value",
				{{label::value, truncate_for_message(TAU_TO_STR(call))}});
			if (why.has_error()) {
				f.lacks.push_back({ call, { std::move(why) } });
				continue;
			}
			outcome.merge(std::move(why));
			if (!tau::subtree_equals(value, call)) changes.emplace(call, value);
		}
		if (changes.empty()) return false;
		f.now = canonize_quantifier_ids<node>(
			rewriter::replace<node>(f.now, changes));
		return true;
	}

	// The value of the call of @p f, whose body holds no call that gets a value any more.
	answer finished(frame& f) {
		const trefs left = tau::get(f.now).select_all(is_definition_call<node>);
		for (tref call : left)
			if (auto why = lacking(f, call) ? std::nullopt
				: why_left(f, call, rules->fit_of(call)))
					f.lacks.push_back({ call, { std::move(*why) } });
		answer a{ reduced(f.now, tau::get(f.call).get_type()) };
		// what the value does not hold it does not need
		for (lack& l : f.lacks) {
			if (!a.value.has_value() || same_call_in(a.value.value(), l.call))
				return std::move(l.why);
			not_needed(outcome, l.call, std::move(l.why.value).report());
		}
		return a;
	}

	static bool same_call(tref a, tref b) {
		const tref ra = ref_of(a), rb = ref_of(b);
		return get_rr_sig<node>(ra) == get_rr_sig<node>(rb)
			&& indexes_of_ref<node>(ra) == indexes_of_ref<node>(rb);
	}
	static bool lacking(const frame& f, tref call) {
		return std::ranges::any_of(f.lacks, [call](const lack& l) {
			return same_call(l.call, call); });
	}
	// Whether @p v holds the call @p call at some arguments: to reduce a value can write
	// them in another way.
	static bool same_call_in(tref v, tref call) {
		return tau::get(v).find_top([call](tref n) {
			return is_definition_call<node>(n) && same_call(n, call); }) != nullptr;
	}

	// The body @p step with nothing left to put in, as it is compared.
	//
	// A step that reads a stream or has a time constraint outside every temporal operator
	// reads it at the step of the formula the call is in (`sometimes p(o1[t])`,
	// `sometimes [t < 1]`): normalize would read it as a clause body under an always,
	// which put the value under an always of its own inside the caller's temporal
	// operator. It is normalized as the non-temporal formula it is.
	result<tref> reduced(tref step, typename node::type kind) const {
		result<tref> r;
		const auto& t = tau::get(step);
		if (kind != tau::wff && holds_fixed_point_term(step)) return r.with_value(step);
		const bool here = kind == tau::wff && has_temp_var<node>(step)
			&& !t.find_top(is_child_temporal_quantifier<node>);
		TAU_TRY_OR(tref value, kind != tau::wff ? bf_reduced_dnf<node>(step)
			: here ? normalize_non_temp<node>(step) : normalize<node>(step),
			code::internal_error, "calculate_fixed_point: normalization of an "
			"enumeration step failed");
		LOG_DEBUG << "Step expanded and normalized: " << LOG_FM(value);
		return r.with_value(value);
	}

	// Whether the term @p fm is left as the rules gave it, since it calls another
	// recurrence by its fixed point (`q(x)` for `q[n](x) := x + {1}`). Boole's expansion
	// over the arguments (`x q(1) | x' q(0)`) holds only for a Boolean body, which an
	// arithmetic one is not. A relation that selects its rule by its arguments needs the
	// expansion: its value at a variable is not that at the constants the expansion puts
	// in.
	bool holds_fixed_point_term(tref fm) const {
		bool kept = false;
		for (tref call : tau::get(fm).select_all(is_definition_call<node>)) {
			if (!tau::get(call).is(tau::bf)) continue;
			rr_sig sig = get_rr_sig<node>(ref_of(call));
			kept = kept || kept_in_terms.contains(sig);
			sig.offset_arity = 0;
			if (selects_fixed_point.contains(sig)) return false;
		}
		return kept;
	}
};

/**
 * @internal
 * @brief The value of a fixed point call: the value its recurrence keeps from some
 * index on, or what the call says for a loop.
 *
 *  The call is followed at one index after another, its other indexes at 0 (`g(Y)`
 *  of `g[n, 0](Y) := g[n-1, 0](Y)` follows `g[i, 0](Y)`). Two equal values are not yet
 *  a fixed point: from T, F the values of `f[n] := f[n-1] || !f[n-2]` are T, F, F, T,
 *  T, ..., and those of `rotate(0,0,1)` with `rotate[n](x,y,z) := rotate[n-1](y,z,x)`
 *  are 1, 0, 0, 1, .... So the search compares states (recurrence_values::state): the
 *  values that the next step can read. Past the numbers of the rules a state that comes
 *  back brings back all that followed it. The call has a fixed point exactly if its
 *  value stayed the same in between.
 *
 *  What a repeated state says is told once, before a value is chosen: a fixed
 *  point; values that a call without a value leaves open; values of which it is
 *  not decided whether they differ; or a loop. Only a loop has a first and a
 *  last value and a default. A looped value that holds a call whose value is not known
 *  (recurrence_values::holds_open_call) can be any: the fixed point call is returned as
 *  it is, with its fallback, unless the answer is the same whatever that value is. A
 *  definition given later may make it a fixed point.
 *
 *  A recurrence that neither settles nor loops, or whose calls reach back
 *  to ever more values (`g[n, m](Y) := g[n, m-1](Y)` from `g[i, i](Y)`),
 *  runs until a limit of the command is reached (global_limits.h).
 * @tparam node Tree node type.
 * @param defs The definitions the call can use.
 * @param form The fixed point call.
 * @param nt The non-terminal type (e.g. `wff` or `bf`) of the call.
 * @param offset_arity The number of indexes of the relation called.
 * @param fallback The formula to return for a loop (no fixed point): a formula of
 * type @p nt, or a `first_sym` / `last_sym` node to
 * return the first or last value of the loop instead.
 * @param call_sig The signature of the call being resolved, when known:
 * only the rules of @p defs the call reaches (see rules_reached_by_call)
 * drive the search, and the type-mismatch check reads its own rules.
 * Absent (the default), every rule of @p defs is used.
 * @return The fixed-point formula; on a loop, @p fallback (or the loop value it
 * selects). An error on any failure: a fallback or rule type mismatch, a
 * relation with initial conditions alone, a value that needs itself or a call that no
 * rule takes past the numbers of the rules, or a failed normalization of a value.
 *
 * @par Example
 * @code{.cpp}
 * // h[n](X) := h[n-1](X)' with h[0](X) := X alternates between X and X'
 * // forever as n grows, so no single value is ever reached: the
 * // values loop and the supplied fallback (0) is returned instead.
 * auto nso_rr = get_bf_nso_rr(
 *     "h[n](X):tau := h[n - 1](X)'."
 *     "h[0](X):tau := X.", "h(Y)").value();
 * auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
 * tref main = rr_captures.main->get(); // "h(Y)", the fixed-point call
 * tref fp = calculate_fixed_point<node_t>(rr_captures, main, tau::bf, 1,
 *     tau::_0(tau_type_id<node_t>())).value();
 * // tau::get(fp).to_str() == "0"   (the fallback, since no fixed point exists)
 * @endcode
 * @endinternal
 */
template <NodeType node>
result<tref> calculate_fixed_point(const rr<node>& defs,
	tref form, typename node::type nt, size_t offset_arity,
	tref fallback, std::optional<rr_sig> call_sig = {})
{
	using tau = tree<node>;
	result<tref> r;
	// The search reads the indexes a rule gives as numbers: the
	// shift hook folds `n - 1` at n = 2 to 1, and does not take a step to
	// an index below 0. Hooks on whatever the caller's setting, so that a
	// caller writing calls out with the hooks off (check_spec_time) gets
	// the value the decision reads.
	use_hooks_guard<node> hooks_on(true);
	form = tau::reget(form);
	// Only the rules the call reaches decide it: another relation's rule
	// would move the first index the search takes.
	const rr<node> nso_rr = call_sig
		? rules_reached_by_call<node>(defs, call_sig.value()) : defs;
	LOG_TRACE << "calculate_fixed_point/nso_rr: " << LOG_RR(nso_rr);
	LOG_TRACE << "calculate_fixed_point/form: " << LOG_FM(form);
	LOG_DEBUG << "Calculating the fixed point of the call: " << LOG_FM(form);

	auto ft = tau::get(fallback).get_type();
	bool first = ft == tau::first_sym, last = ft == tau::last_sym;
	if (!first && !last && ft != nt) {
		return r.with_error(code::type_error,
			"the fallback of the fixed point call does not have the "
			"type of the call", {{label::value,
				truncate_for_message(TAU_TO_STR(form))}});
	}

	// The relative rule must be one of the called relation: with initial
	// conditions alone it has no steps, whatever the relations
	// it reaches have.
	if (std::ranges::none_of(nso_rr.rec_relations, [&](const auto& rule) {
		const tref head = unwrap_to_ref<node>(rule.first->get());
		return head && (!call_sig || get_rr_sig<node>(head) == *call_sig)
			&& std::ranges::contains(indexes_of_ref<node>(head),
				call_index::relative, &call_index::kind); }))
		return r.with_error(code::type_error, "write the index of the "
			"call, as in f[0](x): without one it asks for a fixed point, "
			"and the recurrence relation has no rules other than initial "
			"conditions",
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});

	// `nt` (the call site's type) must match every rule of this call's
	// signature, not every rule in `nso_rr` -- the latter is the whole
	// reachable definition set, most of which belongs to other calls --
	// or the loop would spin silently.
	for (const auto& rule : nso_rr.rec_relations) {
		if (call_sig && get_rr_sig<node>(tau::trim(rule.first->get()))
			!= call_sig.value())
			continue;
		auto pt = tau::get(rule.first->get()).get_type();
		auto bt = tau::get(rule.second->get()).get_type();
		if (pt != nt || bt != nt) {
			return r.with_error(code::type_error,
				"a rule of the recurrence relation does not match "
				"the type of the call site",
				{{label::value, truncate_for_message(
					TAU_TO_STR(rule.first->get()) + " := "
					+ TAU_TO_STR(rule.second->get()))}});
		}
	}

	recurrence_values<node> steps(defs, nso_rr, form, offset_arity);
	auto& values = steps.values[0];
	// Whether the values of two classes differ whatever the calls in them stand for.
	auto surely_differ = [&](size_t a, size_t b) {
		const tref va = values.reps[a], vb = values.reps[b];
		auto never = are_nso_equivalent<node>(nt == tau::wff
			? tau::build_wff_equiv(va, vb) : tau::build_bf_eq(va, vb), tau::_F());
		return never.has_value() && *never;
	};
	const size_t start = steps.max_lookback - std::min(steps.max_lookback,
		steps.window);
	std::vector<size_t> classes; // of the call from start on
	std::map<std::vector<size_t>, size_t> states; // to the last index
	for (size_t i = start; ; ++i) {
		TAU_TRY(const size_t c, steps.at_step(i));
		classes.push_back(c);
		const auto [seen, fresh] = states.emplace(steps.state(), i);
		if (fresh) continue;
		const size_t from = std::exchange(seen->second, i);
		if (from < steps.comparable_from) continue;

		// The values repeat from `from` on, every i - from steps.
		std::vector<size_t> loop(classes.begin()
			+ static_cast<std::ptrdiff_t>(from - start), classes.end() - 1);
		const std::set<size_t> looped(loop.begin(), loop.end());
		if (looped.size() == 1) {
			TAU_TRY(tref value, steps.value_at(i - 1, c));
			LOG_DEBUG << "Fixed point reached at step " << LOG_VAL(i)
				<< ": " << LOG_FM(value);
			return r.with_value(value);
		}
		// Several values repeat. What that means is told before one of them
		// is chosen.
		auto holds_open = [&](bool own) {
			return std::ranges::any_of(looped, [&](size_t k) {
				return steps.holds_open_call(values.reps[k], own); }); };
		// whether the values go round hangs on the very value asked for
		if (holds_open(true)) {
			r.merge(steps.cyclic().value);
			return r;
		}
		const bool open = holds_open(false);
		if (open && std::ranges::none_of(looped, [&](size_t a) {
			return std::ranges::any_of(looped, [&](size_t b) {
				return a < b && surely_differ(a, b); }); }))
		{
			// Were it a fixed point, its value would be each of these: one that
			// is the fallback leaves no other answer.
			if (!first && !last) {
				auto same = steps.class_of(values, fallback);
				if (same.has_value() && looped.contains(*same))
					return r.with_value(fallback);
				steps.not_needed(r, fallback, std::move(same).report());
			}
			LOG_DEBUG << "Loop at a call without a value, the call "
				"is kept: " << LOG_FM(form);
			return r.with_value(form);
		}
		// The first step from which the values go round. The states can repeat from
		// a later one on: a rule reaches back to a call whose own values go round
		// from later on, or a number is written that the loop does not need.
		// Where a call without a value leaves open whether a step belongs to the loop,
		// each step it can begin at has its say.
		size_t begin = from;
		std::optional<size_t> asked; // the step of the first or last value
		std::set<size_t> can_be;     // the classes of that value
		bool itself = false;         // whether the call left open is this one
		auto may_begin = [&] {
			if (!asked) asked = first ? begin : begin + loop.size() - 1;
			can_be.insert(first ? loop.front() : loop.back());
		};
		if (first || last) for (; begin; --begin) {
			size_t before;
			if (begin > start) before = classes[begin - 1 - start];
			else if (auto step = steps.at_step(begin - 1); step.has_value())
				before = *r.merge_take(std::move(step));
			else if (steps.needs_itself) {
				steps.not_needed(r, form, std::move(step).report());
				break;
			} else {
				r.merge(std::move(step));
				return r;
			}
			if (before != loop.back()) {
				const tref v = values.reps[before];
				const bool own = steps.holds_open_call(v, true);
				if (!(open || own || steps.holds_open_call(v))
					|| surely_differ(before, loop.back())) break;
				itself = itself || own;
				may_begin();
			}
			std::ranges::rotate(loop, loop.end() - 1);
		}
		may_begin();
		if (can_be.size() > 1) {
			if (!itself) return r.with_value(form);
			r.merge(steps.cyclic().value);
			return r;
		}
		// Where all its values may be equal, the loop may be a fixed point.
		// Where two of them may be, the values may repeat from an earlier step
		// on, whose first and last value can be others.
		if ((last || first) ? steps.not_told.has_value()
			: std::ranges::none_of(values.differ, [&](const auto& d) {
				return looped.contains(d.first)
					&& looped.contains(d.second); }))
		{
			r.merge(steps.undecided_rounds(values.reps[c]));
			return r;
		}
		if (first || last) {
			TAU_TRY(tref one, steps.value_at(*asked, *can_be.begin()));
			LOG_DEBUG << "Loop without fixed point, returning its "
				<< (first ? "first" : "last") << " value, of step "
				<< LOG_VAL(*asked) << ": " << LOG_FM(one);
			return r.with_value(one);
		}
		LOG_DEBUG << "Loop without fixed point at step " << LOG_VAL(i)
			<< ", returning the fallback: " << LOG_FM(fallback);
		return r.with_value(fallback);
	}
}

// Normalizes a Boolean function having no recurrence relation
/** @internal @copydoc bf_normalizer_without_rec_relation @endinternal */
template <NodeType node>
result<tref> bf_normalizer_without_rec_relation(tref bf) {
	result<tref> r;
	LOG_TRACE << "bf_normalizer_without_rec_relation/bf: " << LOG_FM(bf);

	// The passes below read a fex or fall as an atom and replace it through
	// binders; an unfolding can bring in a new one.
	// The constants of a Boolean operator below an arithmetic one are merged
	// first, so that the arithmetic folds: `{4} / ({1} ^ {2})` is `{1}`.
	bf = fuse_constants<node>(eliminate_functional_quantifiers<node>(bf));
	bf = syntactic_path_simplification<node>(bf);
	TAU_TRY(tref reduced, bf_reduced_dnf<node>(bf));
	LOG_DEBUG << "Reduced DNF of the Boolean function: " << LOG_FM(reduced);
	// Apply present function/predicate definitions
	TAU_TRY(tref expanded, expand_defs_until_settled<node>(reduced,
		[](tref n) -> result<tref> {
			return result<tref>(syntactic_path_simplification<node>(n));
		},
		[](tref n) -> result<tref> {
			return bf_reduced_dnf<node>(fuse_constants<node>(
				eliminate_functional_quantifiers<node>(n)));
		}));

	// No definition applies any more, so a call that is left is read by the
	// values of its function, as anti_prenex() reads it in a formula.
	if (tree<node>::get(expanded).find_top(is_functional_quantifier<node>))
		if (tref read = anti_prenexing::calls_at_corners<node>(expanded);
			read != expanded)
		{
			TAU_TRY(expanded, bf_reduced_dnf<node>(fuse_constants<node>(
				eliminate_functional_quantifiers<node>(read))));
			LOG_DEBUG << "Calls under fex and fall read at 0 and 1: "
				<< LOG_FM(expanded);
		}

	LOG_TRACE << "bf_normalizer_without_rec_relation/expanded: "
		<< LOG_FM(expanded);
	return r.with_value(expanded);
}

// Normalizes a Boolean function in which recurrence relations are present.
/** @internal @copydoc bf_normalizer_with_rec_relation @endinternal */
template <NodeType node>
result<tref> bf_normalizer_with_rec_relation(const rr<node> &bf) {
	result<tref> r;
	LOG_TRACE << "bf_normalizer_with_rec_relation/bf: " << LOG_RR(bf);
	TAU_TRY(tref applied, nso_rr_apply<node>(bf));
	TAU_TRY(tref result, bf_normalizer_without_rec_relation<node>(applied));
	LOG_TRACE << "bf_normalizer_with_rec_relation/result: " << LOG_FM(result);

	return r.with_value(result);
}

// REVIEW (HIGH) review overall execution
/** @internal @copydoc normalizer(const rr<node>&) @endinternal */
template <NodeType node>
result<tref> normalizer(const rr<node>& nso_rr) {
	// IDEA extract this to an operator| overload
	result<tref> r;

	LOG_TRACE << "normalizer/nso_rr: " << LOG_RR(nso_rr);

	TAU_TRY_OR(tref fm, nso_rr_apply<node>(nso_rr),
		code::internal_error, "Failed to apply recurrence relations");
	LOG_DEBUG << "Recurrence relations applied, formula to normalize: "
		<< LOG_FM(fm);
	auto res = r.take_or_error(normalize_with_temp_simp<node>(fm),
		code::internal_error, "Normalization failed");
	if (res) {
		r = *res;
		LOG_DEBUG << "Normalization result: " << LOG_FM(*res);
		LOG_TRACE << "normalizer/result: " << LOG_FM(*res);
	}
	if (rule_counting) flush_rule_counts<node>(r.report());
	DBG(assert(r.is_well_formed());)
	return r;
}

/**
 * @internal
 * @brief The normalized main formula of a constant of type tau, its own
 * definitions and the session's applied first (apply_defs_to_constant).
 * @tparam node Tree node type.
 * @param nso_rr The definitions of the constant and its main formula.
 * @param as_value Whether the constant is a stream value.
 * @return The normalized formula.
 * @endinternal
 */
template <NodeType node>
result<tref> normalized_constant(const rr<node>& nso_rr,
	bool as_value = false)
{
	result<tref> r;
	TAU_TRY_OR(tref fm, apply_defs_to_constant<node>(nso_rr, as_value),
		code::internal_error, "Failed to apply recurrence relations");
	return normalizer<node>(fm);
}

/** @internal @copydoc normalizer(tref) @endinternal */
template <NodeType node>
result<tref> normalizer(tref fm) {
	result<tref> r;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	LOG_TRACE << "normalizer/fm: " << LOG_FM(fm);
	auto res = r.take_or_error(normalize_with_temp_simp<node>(fm),
		code::internal_error, "Normalization failed");
	if (res) {
		r = *res;
		LOG_TRACE << "normalizer/result: " << LOG_FM(*res);
	}
	if (rule_counting) flush_rule_counts<node>(r.report());
	DBG(assert(r.is_well_formed());)
	return r;
}

// The names of the output streams and of the uninterpreted constants in @p fm.
template <NodeType node>
static trefs outputs_and_constants_of(tref fm) {
	using tau = tree<node>;
	trefs found;
	auto f = [&found](tref n) {
		if (tau::get(n).is(tau::io_var) && is_output_var<node>(n)) {
			found.push_back(tau::trim(n));
			return false;
		} else if (is_uconst<node>(n)) {
			found.push_back(n);
			return false;
		}
		return true;
	};
	pre_order<node>(fm).visit_unique(f);
	return found;
}

/** @internal @copydoc parts_by_outputs @endinternal */
template <NodeType node>
std::vector<trefs> parts_by_outputs(const trefs& clauses) {
	// The part of a clause is the first clause it is connected with.
	std::vector<size_t> part(clauses.size());
	auto find = [&part](size_t i) {
		while (part[i] != i) i = part[i] = part[part[i]];
		return i;
	};
	subtree_unordered_map<node, size_t> named_in;
	std::vector<bool> names_none(clauses.size(), false);
	size_t first_naming = clauses.size();
	for (size_t i = 0; i < clauses.size(); ++i) {
		part[i] = i;
		const trefs names = outputs_and_constants_of<node>(clauses[i]);
		names_none[i] = names.empty();
		if (!names.empty()) first_naming = std::min(first_naming, i);
		for (tref name : names) {
			const auto [it, fresh] = named_in.emplace(name, i);
			if (fresh) continue;
			const size_t a = find(i), b = find(it->second);
			part[std::max(a, b)] = std::min(a, b);
		}
	}
	std::vector<trefs> parts;
	std::vector<size_t> index(clauses.size(), clauses.size());
	for (size_t i = 0; i < clauses.size(); ++i) {
		size_t p = names_none[i] ? first_naming : find(i);
		if (p == clauses.size()) p = 0; // no clause names any
		if (index[p] == clauses.size()) {
			index[p] = parts.size();
			parts.emplace_back();
		}
		parts[index[p]].push_back(clauses[i]);
	}
	return parts;
}

/** @internal @copydoc clauses_behind_guard @endinternal */
template <NodeType node>
trefs clauses_behind_guard(tref body) {
	using tau = tree<node>;
	trefs guards, guarded;
	for (tref d : get_dnf_wff_clauses<node>(body)) {
		const bool guard = !tau::get(d).find_top(is<node, tau::io_var>)
			&& !tau::get(d).find_top(is_uconst<node>);
		(guard ? guards : guarded).push_back(d);
	}
	if (guards.empty() || guarded.size() != 1) return { body };
	// A guard within the guard comes off first, else its clauses count as one.
	trefs within;
	for (tref c : get_cnf_wff_clauses<node>(guarded.front()))
		for (tref clause : clauses_behind_guard<node>(c))
			within.push_back(clause);
	const auto parts = parts_by_outputs<node>(within);
	if (parts.size() < 2) return { body };
	const tref guard = tau::build_wff_or(guards);
	trefs clauses;
	for (const trefs& part : parts)
		clauses.push_back(tau::build_wff_or(guard,
			tau::build_wff_and(part)));
	return clauses;
}

/** @internal @copydoc clauses_of_specification @endinternal */
template <NodeType node>
trefs clauses_of_specification(tref fm) {
	using tau = tree<node>;
	trefs statements, clauses;
	collect_top_and_conjuncts<node>(fm, statements);
	for (tref s : statements) {
		if (!tau::get(s).child_is(tau::wff_always)) {
			clauses.push_back(s);
			continue;
		}
		for (tref c : get_cnf_wff_clauses<node>(tau::trim2(s)))
			for (tref guarded : clauses_behind_guard<node>(c))
				clauses.push_back(tau::build_wff_always(guarded));
	}
	return clauses;
}

/** @internal @copydoc normalizer_keeping_parts @endinternal */
template <NodeType node>
result<tref> normalizer_keeping_parts(tref fm, bool from_its_start) {
	using tau = tree<node>;
	result<tref> r;
	TAU_TRY(tref whole, normalizer<node>(fm));
	const auto parts = parts_by_outputs<node>(
		clauses_of_specification<node>(fm));
	if (parts.size() < 2) return r.with_value(whole);
	subtree_unordered_map<node, size_t> part_of;
	for (size_t i = 0; i < parts.size(); ++i)
		for (tref c : parts[i])
			for (tref name : outputs_and_constants_of<node>(c))
				part_of.emplace(name, i);
	// Asked of clauses and not of atoms, since a clause is what a part is
	// made of: `o8 = i && (i = 0 || o1 = 1)` becomes
	// `o8 = i && (o8 = 0 || o1 = 1)`, where no atom names both outputs.
	auto joins = [&](tref clause) {
		std::optional<size_t> part;
		for (tref name : outputs_and_constants_of<node>(clause)) {
			const auto it = part_of.find(name);
			if (it == part_of.end()) continue;
			if (part && *part != it->second) return true;
			part = it->second;
		}
		return false;
	};
	const trefs of_whole = clauses_of_specification<node>(whole);
	if (std::none_of(of_whole.begin(), of_whole.end(), joins))
		return r.with_value(whole);
	LOG_DEBUG << "The normal form names an output of one part in another, "
		"so each part is normalized on its own: " << LOG_FM(whole);
	// None beside updates: with the marker in two such parts, an update of
	// one can take the choice of the other away.
	if (from_its_start) for (tref v : tau::get(fm).select_top(
		is_child<node, tau::io_var>))
			if (get_var_name<node>(v) == "u") from_its_start = false;
	// The step the always statements start at together: their deepest
	// lookback, where a lag on a program-set stream does not count.
	int_t start = 0;
	if (from_its_start) for (const trefs& part : parts) for (tref c : part) {
		if (!tau::get(c).child_is(tau::wff_always)) continue;
		for (tref v : tau::get(c).select_top(is_child<node, tau::io_var>))
			if (!is_program_set_stream(get_var_name<node>(v)))
				start = std::max(start, get_io_var_shift<node>(v));
	}
	auto always_in_disjunct = [](tref n) {
		trefs conjuncts;
		collect_top_and_conjuncts<node>(n, conjuncts);
		return std::ranges::any_of(conjuncts, [](tref c) {
			return !tau::get(c).child_is(tau::wff_always)
				&& tau::get(c).find_top(is<node, tau::wff_always>);
		});
	};
	trefs normalized;
	for (const trefs& part : parts) {
		const tref text = tau::build_wff_and(part);
		TAU_TRY(tref n, normalizer<node>(text));
		// flatten_always_conjuncts joins only always statements that stand
		// beside each other, so the others carry the start themselves
		if (start > 0 && always_in_disjunct(n)) {
			const tref started =
				always_statements_from_warm_up<node>(text, start);
			if (started != text) {
				TAU_TRY(n, normalizer<node>(started));
			}
		}
		normalized.push_back(n);
	}
	return r.with_value(flatten_always_conjuncts<node>(
		tau::build_wff_and(normalized)));
}

/** @internal @copydoc normalize_or_keep @endinternal */
template <NodeType node>
tref normalize_or_keep(auto& r, tref fm, std::string_view why) {
	auto nf = normalize<node>(fm);
	if (!nf.has_value()) {
		append_rejected_candidate(r, why, TAU_TO_STR(fm),
			std::move(nf).report());
		return fm;
	}
	tref n = nf.value();
	r.merge(std::move(nf));
	return n ? n : fm;
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__NORMALIZER_TMPL_H__
