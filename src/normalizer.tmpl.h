// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NORMALIZER_TMPL_H__
#define __IDNI__TAU__NORMALIZER_TMPL_H__

#include <array>
#include <cstdlib>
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
 * @brief Descriptor of a single reference offset.
 *
 * The first element identifies the offset kind (one of `tau_parser::nonterminal`
 * values: `num`, `capture`, `shift`, or `variable`). The second element holds
 * the numeric value for `num`, the `rr_dict` identifier for `capture`, or 0 for
 * `shift` and `variable`.
 * @endinternal
 */
using offset_t = std::pair<tau_parser::nonterminal, size_t>;

/**
 * @internal
 * @brief Lift conjuncts that do not mention a quantified variable out of that
 * variable's scope: `Q x (A && B)` becomes `A && Q x B` whenever `x` is not
 * free in `A`. Sound for both quantifier kinds, and dropping a binder whose
 * scope no longer mentions it is sound under the standing non-empty-domain
 * assumption `process_quantifier_blocks` already relies on.
 *
 * Bit-blasting rewrites bv arithmetic in place, so a mixed-type conjunction
 * such as `ex x ex y (x + y = 0 && s = 0)` (with `s` atomless) keeps the
 * foreign conjunct `s = 0` inside the bv quantifiers' scope. That single
 * conjunct is enough to make `is_bv_solvable_formula` reject the whole scope,
 * so neither the solver nor `resolve_quantifiers2` can decide it, and the
 * blasted bits fall through to generic Boole decomposition instead --
 * hundreds of bv-typed atoms, each split copying the entire formula, with
 * every BDD node operation on a bv leaf allocating solver terms. Scoping the
 * foreign conjuncts out first leaves a closed, purely bitvector scope that
 * the solver settles directly.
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
		// Worth doing here because a skip-matched block is re-wrapped
		// verbatim by process_quantifier_block's wrap_skipped, so a bv
		// binder left vacuous by earlier simplification would otherwise
		// survive into the output.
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
	// over I/O variables, which this pass must leave intact -- the same guard
	// select_innermost_blocks and anti_prenex_block use, and for the same
	// reason. Without it `is_child_quantifier` matches those internal binders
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

// The value that the equation @p eq gives the variable @p x of a type of numbers, as
// `o1[t] + x = o2[t]` gives o2[t] - o1[t]: sums and differences wrap, so each can be taken
// to the other side. nullptr where x stands on both sides, or under anything else.
template <NodeType node>
static tref value_by_equation(tref eq, tref x) {
	using tau = tree<node>;
	if (!tau::get(eq).child_is(tau::bf_eq)) return nullptr;
	tref side = tau::get(eq)[0].first(), other = tau::get(eq)[0].second();
	auto holds = [&](tref n) { return contains<node>(n, x); };
	if (!holds(side)) std::swap(side, other);
	if (!holds(side) || holds(other)) return nullptr;
	while (!tau::subtree_equals(tau::trim(side), x)) {
		const auto& t = tau::get(side)[0];
		const auto n = t.children_size();
		if (!n || n > 2) return nullptr;
		const tref a = t.first(), b = n == 2 ? t.second() : nullptr;
		const bool left = holds(a);
		if (b && left == holds(b)) return nullptr;
		if (t.is(tau::bf_neg)) other = tau::build_bf_neg(other);
		else if (t.is(tau::bf_xor)) other = tau::build_bf_xor(other, left ? b : a);
		else if (t.is(tau::bf_add)) other = tau::build_bf_sub(other, left ? b : a);
		else if (t.is(tau::bf_sub)) other = left ? tau::build_bf_add(other, b)
			: tau::build_bf_sub(a, other);
		else if (!t.is(tau::bf_parenthesis)) return nullptr;
		side = left ? a : b;
	}
	return other;
}

// `ex x always B` without the quantifier where a conjunct of B names x at every step:
// with x = v[t] there it is `always (B && v[t+1] = v[t])`, v[t] in the place of x. It
// holds for every run, so for a verdict, a run and a program, and no value of the type is
// written out. nullptr where no conjunct does, and over finite traces, whose last step
// has no next one.
template <NodeType node>
static tref value_of_every_step(tref x, tref scope) {
	using tau = tree<node>;
	scope = flatten_always_conjuncts<node>(scope);
	while (tau::get(scope).child_is(tau::wff_parenthesis))
		scope = tau::get(scope)[0].first();
	const auto type = get_ba_type_name<node>(tau::get(x).get_ba_type());
	if (!is_plain_always<node>(scope) || ltl_finite_reading()
		|| pack_widening_active<node>() || !type.has_value()
		|| !(type.value().starts_with("bv[") || type.value().starts_with("int[")))
			return nullptr;
	trefs parts = get_cnf_wff_clauses<node>(tau::get(scope)[0].first());
	tref value = nullptr, by = nullptr;
	for (tref p : parts) if (const tref v = value_by_equation<node>(p, x);
		v && !has_weak_read<node>(v)
		&& std::ranges::all_of(get_free_vars<node>(v), is_io_var<node>)
		&& (!value || max_forward_offset<node>(v) < max_forward_offset<node>(value)))
			value = v, by = p;
	if (!value) return nullptr;
	std::erase(parts, by);
	for (tref& p : parts) p = quantifiers_over_time_detail::put_value<node>(p, x,
		tau::trim(value));
	parts.push_back(tau::build_bf_eq(delay_part<node>(value, -1), value));
	return tau::build_wff_always(tau::build_wff_and(parts));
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
		if (const tref one = value_of_every_step<node>(var, body))
			return all ? to_nnf<node>(tau::build_wff_neg(one)) : one;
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
	// while eliminating quantifiers, a declined blast): a hit tells them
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
 * @brief Extracts reference metadata from a `ref` node.
 *
 *  Returns a pair of `rr_sig` (name id and arity) and a vector of `offset_t`
 *  values. Currently only the first offset is considered.
 * @tparam node Tree node type.
 * @param ref The `ref` tree node to extract information from.
 * @return A pair of the recurrence relation signature and its offset list.
 *
 * @par Example
 * @code{.cpp}
 * // "h(Y)" has no bracketed offset and one argument
 * auto nso_rr = get_bf_nso_rr("h(X):tau := 1.", "h(Y)").value();
 * tref ref = get_ref<node_t>(nso_rr.main->get());
 * auto [sig, offsets] = get_ref_info<node_t>(ref);
 * // offsets.size() == 0, sig.arg_arity == 1
 * @endcode
 * @endinternal
 */
// extracts ref info. returns pair of rr_sig (name id and arity)
// and vector of its offsets (offset_t)
template <NodeType node>
std::pair<rr_sig, std::vector<offset_t>> get_ref_info(tref ref,
	bool all_offsets = false)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	std::pair<rr_sig, std::vector<offset_t>>
					ret{ get_rr_sig<node>(ref), {} };
	auto offsets = tt(ref) | tau::offsets || tau::offset;
	for (auto offset : offsets()) {
		const auto& t = offset[0];
		int_t d = 0;
		if (t.is_integer()) d = t.get_integer();
		else if (t.get_type() == tau::capture) d = get_payload_int<node>(t);
		ret.second.emplace_back(t.get_type(), d);
		// the first offset only, unless the caller asks for them all
		if (!all_offsets) break;
		// TODO (LOW) support multiindex offsets
		// need to find a canonical way of enumeration first
	}
	return ret;
};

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
	const bool holds_tau_constant = tree<node>::get(normalized).find_top(
		[](tref n) {
			const auto& t = tree<node>::get(n);
			return t.is_ba_constant() && is_spec_type<node>(t.get_ba_type());
		}) != nullptr;
	if (holds_tau_constant)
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
//   it has no such argument. Different in one of them means different.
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
//   no call, at most anti_prenexing::max_corner_args of them, when no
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
	auto is_call = [](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::bf) || t.is(tau::wff)) && t.children_size() == 1
			&& (t[0].is(tau::bf_ref) || t[0].is(tau::wff_ref))
			&& !t[0].child_is(tau::application);
	};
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
	};
	std::vector<call_info> info;
	subtree_map<node, tref> by_call;
	std::map<std::tuple<rr_sig, std::string, size_t>, tref> of_function;
	bool free_meaning = true;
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
// a value it has seen. Over tau, `x + y = 0` is the equality of sets of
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
		// Terms of an order that is no Boolean algebra (qlt) have no
		// xor: their equality is the point equation itself.
		const bool points
			= pack_type_is_non_aba_omcat<node>(find_ba_type<node>(a))
			|| pack_type_is_non_aba_omcat<node>(find_ba_type<node>(b));
		tref bf_equal_fm = points ? tau::build_bf_eq(a, b)
			: tau::build_bf_eq_0(tau::build_bf_xor(a, b));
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

/** @internal @copydoc is_untyped_term @endinternal */
template <NodeType node>
bool is_untyped_term(tref n) {
	const auto& t = tree<node>::get(n);
	return t.is(tree<node>::bf) && (!t.get_ba_type()
		|| is_untyped<node>(t.get_ba_type()));
}

// Adds to @p rules, for each call in @p spec of a function without arguments that
// has a type where the definition states none, the definition as it is called:
// with `k() := 1`, the call in `{ G o1[t] = k() }:tau` was typed with its constant
// and matches no head without a type. So for the calls in the bodies added.
template <NodeType node>
void add_definitions_as_called(tref spec, rewriter::rules& rules) {
	using tau = tree<node>;
	auto is_typed_call = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::bf) && t.child_is(tau::bf_ref)
			&& !is_untyped_term<node>(n); };
	auto& defs = definitions<node>::instance();
	const rewriter::rules stated = rules;
	trefs todo = tau::get(spec).select_all(is_typed_call);
	std::set<tref> seen;
	for (size_t i = 0; i < todo.size(); ++i) {
		const tref call = todo[i];
		const auto sig = get_rr_sig<node>(unwrap_to_ref<node>(call));
		if (sig.arg_arity || sig.offset_arity || !seen.insert(call).second)
			continue;
		for (const auto& [head, body] : stated) {
			const tref h = unwrap_to_ref<node>(head->get());
			if (!h || get_rr_sig<node>(h) != sig
				|| !tau::get(body->get()).is(tau::bf)
				|| !is_untyped_term<node>(body->get())) continue;
			// typed as the side of an equation with the call's type
			use_hooks_guard<node> hooks_off(false);
			const tref typed = infer_ba_types<node>(
				tau::build_bf_eq(body->get(), build_bf_f_type<node>(
					tau::get(call).get_ba_type())),
				defs.get_global_scope(), defs.get_definition_heads(),
				{ .use_defaults = false, .comparisons_wait = true }).first;
			if (!typed) continue;
			const tref as_called = tau::trim_right_sibling(
				tau::get(typed)[0].first());
			rules.emplace_back(tau::geth(call), tau::geth(as_called));
			for (tref c : tau::get(as_called).select_all(is_typed_call))
				todo.push_back(c);
		}
	}
}

// @p fm, the formula of a constant of type tau with its calls expanded, typed
// where a body brought in terms without a type. A definition of the session is
// kept as it was read, and one that states no types has none. In a command it is
// typed with the command; a constant was typed when it was read, its calls still
// calls, and `o1[t]` from a body would be another stream than the `o1[t]:tau`
// beside it. A stream has the type the command gives it, else the default type.
// The type says which comparisons are negations, so now they are constrained over
// finite traces, and their starred reads decided over infinite ones
// (bodies_typed_next).
template <NodeType node>
result<tref> applied_bodies_typed(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!tau::get(fm).find_top(is_untyped_term<node>)
		|| calls_definition<node>(fm)) return r.with_value(fm);
	auto& defs = definitions<node>::instance();
	tref typed = infer_ba_types<node>(fm, defs.get_global_scope(),
		defs.get_definition_heads(), { .diagnostics = &r.report(),
			.comparisons_wait = true }).first;
	if (typed && ltl_finite_routing() && !reads_as_written) {
		TAU_TRY(tref constrained, comparisons_over_finite<node>(typed));
		return r.with_value(tau::use_hooks ? tau::reget(constrained)
			: constrained);
	}
	if (typed && !reads_as_written && has_weak_read<node>(typed)) {
		if (!defer_past_forward_shift) {
			TAU_TRY(typed, shift_forward_references<node>(typed));
		}
		TAU_TRY(typed, pack_lower_readings<node>(typed));
	}
	if (typed) return r.with_value(typed);
	if (!r.has_error()) r.error(code::type_error, "a constant of type tau does "
		"not type with the definitions it calls",
		{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	return r;
}

/**
 * @internal
 * @brief Applies registered function and predicate definitions to @p spec.
 *
 *  Builds an `rr` with the global symbol definitions appended and unfolds it
 *  via `nso_rr_apply`. Returns @p spec unchanged if no `ref` nodes are present.
 * @tparam node Tree node type.
 * @param spec The specification formula to expand.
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
result<tref> apply_defs_to_spec (tref spec) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "apply_defs_to_spec/spec: " << LOG_FM(spec);
	rr<node> spec_with_defs {tau::geth(spec)};
	if (tau::get(spec).find_top(is<node, tau::ref>)) {
		// A registered body is kept as it was read. Its streams are
		// classified here, against the session, as get_rec_relations
		// classifies the bodies of a specification's own definitions: a
		// stream that only the definition names is an input or an output
		// once the call is expanded, also inside a constant of type tau,
		// which no other classification reaches.
		auto& registry = definitions<node>::instance();
		const io_context<node>& ctx = *registry.get_io_context();
		for (const auto& [head, body] : registry.get_sym_defs()) {
			std::optional<use_hooks_guard<node>> hooks_off;
			// a comparison is not folded before it is constrained
			if (ltl_finite_routing()) hooks_off.emplace(false);
			spec_with_defs.rec_relations.emplace_back(head,
				tau::geth(resolve_io_vars<node>(ctx, body->get())));
		}
		add_definitions_as_called<node>(spec, spec_with_defs.rec_relations);
		auto applied = r.merge_take(nso_rr_apply<node>(spec_with_defs));
		if (!applied) {
			r.error(code::internal_error,
				"failed to apply recurrence relations to the spec",
				{{label::value,
					truncate_for_message(TAU_TO_STR(spec))}});
			return r;
		}
		LOG_DEBUG << "Registered definitions applied to the spec: "
			<< LOG_FM(*applied);
		LOG_TRACE << "apply_defs_to_spec/result: " << LOG_FM(*applied);
		return r.with_value(*applied);
	}
	return r.with_value(spec);
}

// The formula @p fm of a constant of type tau with the definitions of the session
// applied, typed. An order in a body without types waits for the typing
// (orders_wait_for_types) and is built again after it.
template <NodeType node>
result<tref> apply_session_defs_to_constant(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	// an indexed definition reaches its base case only when the hooks fold
	// the offset of each call
	use_hooks_guard<node> hooks_on(true);
	bool waited = false;
	{
		orders_wait_for_types_scope wait(true);
		{
			bodies_typed_next_scope typed_next(true);
			TAU_TRY(fm, apply_defs_to_spec<node>(fm));
		}
		waited = tau::get(fm).find_top(orders_untyped_terms<node>)
			!= nullptr;
		TAU_TRY(fm, applied_bodies_typed<node>(fm));
	}
	if (!waited) return r.with_value(fm);
	orders_wait_for_types_scope typed(false);
	return r.with_value(tau::reget(fm));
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
	const bool calls = tree<node>::get(nso_rr.main->get())
		.find_top(is<node, tree<node>::ref>) != nullptr;
	result<tref> r;
	// an indexed definition reaches its base case only when the hooks fold
	// the offset of each call
	use_hooks_guard<node> hooks_on(true);
	tau_constant_shift_scope constant_shift(!as_value);
	tref applied = nullptr;
	{
		bodies_typed_next_scope typed_next(calls);
		TAU_TRY(applied, nso_rr_apply<node>(nso_rr));
	}
	if (calls) {
		TAU_TRY(applied, apply_session_defs_to_constant<node>(applied));
	}
	return r.with_value(applied);
}

/**
 * @internal
 * @brief Whether one registered definition, applied alone, changes @p fm.
 * @tparam node Tree node type.
 * @param fm Formula to test.
 * @return `true` if a registered rule rewrites @p fm.
 * @endinternal
 */
template <NodeType node>
bool registered_def_rewrites(tref fm) {
	using tau = tree<node>;
	// a definition rewrites a call: applied to a formula with none, a rule
	// only rebuilds it, which is no rewrite
	if (!tau::get(fm).find_top(is<node, tau::ref>)) return false;
	rr<node> with_defs {tau::geth(fm)};
	with_defs.rec_relations = definitions<node>::instance().get_sym_defs();
	const rr<node> captured = transform_ref_args_to_captures<node>(with_defs);
	tref main = captured.main->get();
	for (const auto& rule : captured.rec_relations)
		if (tau::get(nso_rr_apply<node>(rule, main)) != tau::get(main))
			return true;
	return false;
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
 *  oscillates forever between two states, while a growing definition never
 *  revisits a state at all. The first is found by a revisit check and is an
 *  error that blames the definitions; the second runs until a limit of the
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
	auto oscillates = [&fm]() {
		return definition_expansion_cycles<node>(fm);
	};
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
			if (registered_def_rewrites<node>(fm)) return oscillates();
			LOG_DEBUG << "Definition expansion settled, no definition "
				"applies after passes: " << LOG_VAL(pass);
			LOG_TRACE << "expand_defs_until_settled/fm: " << LOG_FM(fm);
			return r.with_value(fm);
		}
		TAU_TRY(tref post_fm, post(expanded));
		fm = post_fm;
		LOG_DEBUG << "Definition expansion pass " << LOG_VAL(pass)
			<< " simplified to: " << LOG_FM(fm);
		// compared as apply_rules_until_repeat compares its rounds
		if (!visited.insert(expansion_state<node>(fm)).second)
			return oscillates();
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
 * @brief Returns the maximum integer lookback offset found in `offsets` nodes of @p form.
 * @tparam node Tree node type.
 * @param form The formula to scan for integer offset values.
 * @return The largest integer offset value found, or 0 if none exist.
 *
 * @par Example
 * @code{.cpp}
 * // Rule heads f[0], f[2], f[4], f[8] have integer lookbacks 0/2/4/8;
 * // f[n] has a symbolic (capture) offset, so its lookback is reported as 0.
 * auto nso_rr = get_bf_nso_rr(
 *     "f[0](x):tau := 0."
 *     "f[2](x):tau := 0."
 *     "f[4](x):tau := 0."
 *     "f[8](x):tau := 0."
 *     "f[n](x):tau := 1.",
 *     "f(x):tau").value();
 * // get_max_lookback_in_rr<node_t>(nso_rr.rec_relations[3].first->get()) == 8
 * // get_max_lookback_in_rr<node_t>(nso_rr.rec_relations[4].first->get()) == 0
 * @endcode
 * @endinternal
 */
template <NodeType node>
size_t get_max_lookback_in_rr(tref form) {
	using tau = tree<node>;
	using tt = tau::traverser;
	size_t max = 0;
	for (tref offsets : tau::get(form).select_top(is<node, tau::offsets>)) {
		for (auto offset : (tt(offsets) || tau::offset)())
			if (auto i = offset | tau::integer; i) {
				int_t c = i | tt::integer;
				max = std::max(max, static_cast<size_t>(c));
			}
	}
	return max;
}

/**
 * @internal
 * @brief Returns the largest step back `k` of a relative offset `n-k` in
 * @p form, or 0 if it has none.
 *
 * `f[n](x) := f[n-1](x) || !f[n-2](x)` reaches back 2 steps: its step at
 * index i reads the ones at i-1 and i-2.
 * @endinternal
 */
template <NodeType node>
size_t get_max_shift_in_rr(tref form) {
	using tau = tree<node>;
	using tt = tau::traverser;
	size_t max = 0;
	for (tref offsets : tau::get(form).select_top(is<node, tau::offsets>))
		for (auto offset : (tt(offsets) || tau::offset)())
			if (auto num = offset | tau::shift | tau::num; num)
				max = std::max(max, static_cast<size_t>(num | tt::num));
	return max;
}

/**
 * @internal
 * @brief Builds a new shift node from an existing `shift` reference adjusted to `step - offset`.
 *
 *  Returns the capture node directly when `step == offset`.
 * @tparam node Tree node type.
 * @param shift The existing shift node whose numeric offset will be adjusted.
 * @param step The target step value used to compute the new offset.
 * @return A new shift node with the adjusted offset, or the capture node if `step == offset`.
 *
 * @par Example
 * @code{.cpp}
 * // Extract the "n - 1" shift node from the body of "h[n](X):tau := h[n-1](X)'."
 * auto nso_rr = get_bf_nso_rr(
 *     "h[n](X):tau := h[n - 1](X)'."
 *     "h[0](X):tau := X.", "h(Y)").value();
 * auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
 * tref body = rr_captures.rec_relations[0].second->get(); // h[n-1](X)'
 * tref ref = get_ref<node_t>(body);
 * tref shift = (tt(ref) | tau::offsets | tau::offset | tau::shift).value();
 * // tau::get(shift).to_str() == "n-1"
 *
 * tref res1 = build_shift_from_shift<node_t>(shift, 1); // step == offset (1)
 * // tau::get(res1).to_str() == "n"     (bare capture)
 * tref res3 = build_shift_from_shift<node_t>(shift, 3);
 * // tau::get(res3).to_str() == "n-2"   (step - offset = 3 - 1)
 * @endcode
 * @endinternal
 */
template <NodeType node>
tref build_shift_from_shift(tref shift, size_t step) {
	using tau = tree<node>;
	using tt = tau::traverser;
	auto num = tt(shift) | tau::num;
	auto offset = num | tt::num;
	if (step == offset) return tt(shift) | tau::capture | tt::ref;
	subtree_map<node, tref> changes{
		{ num.value(), tau::get_num(step - offset) }};
	return rewriter::replace<node>(shift, changes);
}

/**
 * @internal
 * @brief Replaces all `shift` sub-nodes in @p form with adjusted shifts for the given @p step.
 *
 *  Each shift is rewritten by `build_shift_from_shift` to reflect the current step.
 * @tparam node Tree node type.
 * @param form The recurrence main formula containing shift nodes.
 * @param step The current enumeration step used to adjust each shift offset.
 * @return The formula with all shift nodes replaced by their step-adjusted equivalents.
 *
 * @par Example
 * This drives `build_enumerated_main_step`'s use of `build_shift_from_shift`
 * across every `shift` sub-node of @p form in one pass: for each top-level
 * `offsets` node found, its `shift` child (if any) is looked up and replaced
 * by `build_shift_from_shift<node>(shift, step)`. See @ref build_shift_from_shift
 * for the underlying single-shift adjustment (e.g. the `"n - 1"` shift of an
 * `h[n](X):tau := h[n-1](X)'.` rule body becomes `"n"` at `step == 1` and
 * `"n-2"` at `step == 3`).
 * @endinternal
 */
template <NodeType node>
tref build_main_step(tref form, size_t step) {
	using tau = tree<node>;
	using tt = tau::traverser;
	subtree_map<node, tref> changes;
	for (tref offsets : tau::get(form).select_top(is<node, tau::offsets>)) {
		auto shift = tt(offsets) | tau::shift;
		if (!shift.has_value()) continue;
		auto nshift = build_shift_from_shift<node>(shift.value(), step);
		changes[shift.value()] = nshift;
	}
	return rewriter::replace<node>(form, changes);
}

/**
 * @internal
 * @brief Creates an enumerated (concrete) step of the recurrence main formula.
 *
 *  Fixes the first offset to @p i and all remaining offsets to 0, then
 *  delegates to `build_main_step` for shift adjustment.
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
	form = rewriter::replace<node>(form, changes);
	tref step_form = build_main_step<node>(form, i);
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

/**
 * @internal
 * @brief Validates a recurrence relation.
 *
 *  Checks that no rule's body uses a relative offset its head does not bind
 *  (`get_unbindable_relative_offset`), that the main formula has no relative
 *  offsets, that no rule's head contains a shift offset, that an
 *  integer-indexed rule neither depends on a relative offset nor on a future
 *  state, and that a relative rule reads no fixed index past the lowest one
 *  it runs at (`f[n](x) := g[1](x)` at 0), nor that index of its own
 *  relation unchanged (`f[n](x) := f[0](x)` with no `f[0]` rule). Every
 *  offset of a reference is examined: a head has no shift in any index, and
 *  the fixed indexes of a head are compared with a call's in order, up to
 *  the first that differs. The lowest index of a relative rule is that of
 *  its first offset.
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
// The rules of @p nso_rr that its main formula reaches through calls, by
// the name of the relation (an offset-free call reaches the indexed family
// of its name): those a command uses. Kept in their order.
template <NodeType node>
rr<node> rules_reached_from_main(const rr<node>& nso_rr) {
	using tau = tree<node>;
	const auto& rels = nso_rr.rec_relations;
	std::vector<bool> reached(rels.size(), false);
	std::set<size_t> names;
	std::vector<tref> todo;
	if (nso_rr.main) todo.push_back(nso_rr.main->get());
	while (!todo.empty()) {
		const tref x = todo.back();
		todo.pop_back();
		for (tref ref : tau::get(x).select_all(is<node, tau::ref>)) {
			const size_t name = get_rr_sig<node>(ref).name;
			if (!names.insert(name).second) continue;
			for (size_t i = 0; i < rels.size(); ++i) {
				if (reached[i]) continue;
				const tref h = get_ref<node>(rels[i].first->get());
				if (!h || get_rr_sig<node>(h).name != name) continue;
				reached[i] = true;
				todo.push_back(rels[i].second->get());
			}
		}
	}
	rr<node> out(rewriter::rules{}, nso_rr.main);
	for (size_t i = 0; i < rels.size(); ++i)
		if (reached[i]) out.rec_relations.push_back(rels[i]);
	return out;
}

// Only the rules the main formula reaches are checked
// (rules_reached_from_main): a definition wrong in itself, which the session
// keeps (`g[0,0](x) := g[0,1](x)`), refuses the commands that call it, and
// not every later command of the session (`n x = 0` was refused with it).
template <NodeType node>
result<bool> is_valid(const rr<node>& all_rules) {
	using tau = tree<node>;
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
	for (tref main_offsets : tau::get(nso_rr.main)
		.select_all(is<node,tau::offsets>)) if (tau::get(main_offsets)
			.find_top(is<node, tau::capture>))
	{
		return r.with_error(code::type_error,
			"an index in a formula is a number, as in f[3](x): a letter "
			"counts only in a definition, which binds it in its head",
			{{label::value,
				truncate_for_message(TAU_TO_STR(main_offsets))}});
	}
	// The first indexes each relation's initial conditions take.
	std::map<rr_sig, std::set<int_t>> initial;
	for (const auto& rel : nso_rr.rec_relations) {
		auto h = get_ref_info<node>(get_ref<node>(rel.first->get()));
		if (h.second.size() && h.second.front().first == tau::integer)
			initial[h.first].insert(
				static_cast<int_t>(h.second.front().second));
	}
	// A body call goes back to the head unchanged when all but its first
	// offset, and every argument, are those of the head. An argument is
	// compared by its pattern hole, since its wrappers may carry a type.
	auto hole = [](tref a) {
		while (a && !tau::get(a).is(tau::capture)
			&& tau::get(a).children_size() == 1)
				a = tau::get(a).first();
		return a && tau::get(a).is(tau::capture) ? a : nullptr;
	};
	auto same_term = [&hole](tref a, tref b) {
		if (tau::subtree_equals(a, b)) return true;
		tref ha = hole(a), hb = hole(b);
		return ha && hb && tau::subtree_equals(ha, hb);
	};
	auto same_but_first_offset = [&same_term](tref href, tref ref) {
		const auto& h = tau::get(href);
		const auto& b = tau::get(ref);
		if (h.children_size() != b.children_size()) return false;
		for (size_t i = 0; i < h.children_size(); ++i) {
			const auto& hc = h[i];
			const auto& bc = b[i];
			if (hc.get_type() != bc.get_type()
				|| hc.children_size() != bc.children_size())
					return false;
			const bool offsets = hc.is(tau::offsets);
			if (!offsets && !hc.is(tau::ref_args)) {
				if (!tau::subtree_equals(hc.get(), bc.get()))
					return false;
				continue;
			}
			for (size_t j = offsets ? 1 : 0;
				j < hc.children_size(); ++j)
					if (!same_term(hc[j].get(), bc[j].get()))
						return false;
		}
		return true;
	};
	for (size_t ri = 0; ri != nso_rr.rec_relations.size(); ++ri) {
		const auto& rel = nso_rr.rec_relations[ri];
		tref href = get_ref<node>(rel.first->get());
		// Every offset of a reference, not its first only: a shift in a
		// later head index, or a later index read ahead, is as invalid.
		auto left = get_ref_info<node>(href, true);
		for (const auto& [ot, _] : left.second)
			if (ot == tau::shift) {
				return r.with_error(code::type_error,
					"a recurrence relation head contains an "
					"offset shift",
					{{label::value, truncate_for_message(
						TAU_TO_STR(rel.first->get()))}});
			}
		if (left.second.size() == 0) continue; // no offsets
		const auto& hos = left.second;
		const offset_t head_first = hos.front();
		// A relative rule runs from the lowest index that its steps back
		// from the head's index reach (`n-2` needs 2) and that no initial
		// condition of its relation takes: a more specific rule owns its
		// calls first. An initial condition that takes only some arguments
		// at an index counts as taking all of them, so this index is never
		// set lower than the one the rule really starts at.
		int_t lowest = 0;
		if (head_first.first == tau::capture) {
			for (tref s : tau::get(rel.second)
				.select_all(is<node, tau::shift>))
			{
				const auto& shift = tau::get(s);
				if (shift[0].is(tau::capture)
					&& get_payload_int<node>(shift[0])
						== static_cast<int_t>(head_first.second))
					lowest = std::max(lowest,
						get_payload_int<node>(shift[1]));
			}
			if (auto it = initial.find(left.first);
				it != initial.end())
					while (it->second.contains(lowest)) ++lowest;
		}
		for (tref ref : tau::get(rel.second)
			.select_all(is<node, tau::ref>))
		{
			const auto right = get_ref_info<node>(ref, true);
			const auto& bos = right.second;
			if (bos.empty()) continue; // no offsets
			// At its lowest index the rule reads a fixed index ahead of
			// it, or its own call unchanged, which never ends. Both read
			// the first offset of the head and of the call.
			if (const auto& bo = bos.front();
				head_first.first == tau::capture
				&& bo.first == tau::integer)
			{
				const int_t c = static_cast<int_t>(bo.second);
				if (c > lowest)
					return r.with_error(code::type_error,
						"a recurrence relation depends on a "
						"future state",
						{{label::name, truncate_for_message(
							TAU_TO_STR(ref))},
						 {label::value, truncate_for_message(
							TAU_TO_STR(rel.second->get()))}});
				if (c == lowest && right.first == left.first
					&& same_but_first_offset(href, ref))
					return r.with_error(code::type_error,
						"a relative recurrence rule reads its "
						"own fixed index",
						{{label::value, truncate_for_message(
							TAU_TO_STR(rel.second->get()))}});
			}
			// The indexes are read in order, as long as the head's is
			// fixed and the call's equals it: the first that differs
			// decides. A smaller fixed index there is an earlier state,
			// whatever follows it (`g[1,0] := g[0,1]`); a relative or
			// non-fixed head index leaves the call to the enumeration.
			for (size_t i = 0; i < std::min(hos.size(), bos.size()); ++i) {
				const auto& ho = hos[i];
				const auto& bo = bos[i];
				if (ho.first != tau::integer) break;
				if (bo.first == tau::capture) {
					return r.with_error(code::type_error,
						"a recurrence relation with a fixed "
						"offset depends on a relative offset",
						{{label::value, truncate_for_message(
							TAU_TO_STR(rel.second->get()))}});
				}
				if (bo.first != tau::integer
					|| ho.second > bo.second) break;
				if (ho.second < bo.second) {
					return r.with_error(code::type_error,
						"a recurrence relation depends on a "
						"future state",
						{{label::name, truncate_for_message(
							TAU_TO_STR(ref))},
						 {label::value, truncate_for_message(
							TAU_TO_STR(rel.second->get()))}});
				}
			}
		}
	}
	LOG_DEBUG << "Recurrence relation is valid: every relative offset is "
		"bound, no head shifts, no fixed offset depends on a relative or "
		"future one, no relative rule reads ahead of its lowest index";
	return r.with_value(true);
}

/**
 * @internal
 * @brief True when the rules of @p nso_rr call each other in a circle at one
 * index.
 *
 *  A rule's head depends on a body reference at the same first index: a
 *  relative rule on one with its own relative offset (`p[n] := q[n]`), and
 *  a rule written for the fixed index k on one at k (`p[0] := q[0]`). A
 *  shift (`n-1`) moves to a smaller index and is no dependency here, nor is
 *  a call that steps a later relative index down (`g[n,m] := g[n,m-1]`). A
 *  relative rule reading a fixed index is left out, as before: whether the
 *  rule applies there depends on the initial conditions. At each index k
 *  the rules written for k and every relative rule may serve a call: a fixed
 *  rule may take only some arguments, or only some later indexes, and leave
 *  the other calls at k to the relative rules. The indices checked are every
 *  fixed index the rules mention, plus one index none of them mentions.
 *  Keying by index keeps `p[0] := q[0]` and `q[1] := p[1]` apart: no call
 *  loops there. The graph and the marks are ordered maps and the walk
 *  inserts nothing into the graph, so every cycle is found, in the same
 *  order on every machine.
 * @endinternal
 */
template <NodeType node>
bool has_dependency_cycle(const rr<node>& nso_rr) {
	using tau = tree<node>;
	struct rule_info {
		rr_sig sig;
		offset_t head;
		std::vector<std::pair<rr_sig, offset_t>> body;
	};
	std::vector<rule_info> rules;
	std::set<int_t> indices;
	for (const auto& r : nso_rr.rec_relations) {
		auto left = get_ref_info<node>(get_ref<node>(r.first->get()), true);
		if (left.second.empty()) continue; // no offsets
		const auto& hos = left.second;
		rule_info info{ left.first, hos.front(), {} };
		if (info.head.first == tau::integer)
			indices.insert(static_cast<int_t>(info.head.second));
		for (tref ref : tau::get(r.second).select_all(is<node, tau::ref>)) {
			auto right = get_ref_info<node>(ref, true);
			if (right.second.empty()) continue; // no offsets
			const auto& bos = right.second;
			bool steps_down = false;
			for (size_t i = 1; i < std::min(hos.size(), bos.size()); ++i)
				if (hos[i].first == tau::capture
					&& bos[i].first == tau::shift)
						steps_down = true;
			if (steps_down) continue;
			if (bos.front().first == tau::integer)
				indices.insert(static_cast<int_t>(bos.front().second));
			info.body.emplace_back(right.first, bos.front());
		}
		rules.push_back(std::move(info));
	}
	auto is_fixed_at = [](const offset_t& o, const std::optional<int_t>& k) {
		return k && o.first == tau::integer
			&& static_cast<int_t>(o.second) == *k;
	};
	std::vector<std::optional<int_t>> at(indices.begin(), indices.end());
	at.push_back(std::nullopt); // an index no rule mentions
	for (const auto& k : at) {
		std::map<rr_sig, std::set<rr_sig>> graph;
		for (const auto& ri : rules) {
			const bool relative = ri.head.first == tau::capture;
			if (!relative && !is_fixed_at(ri.head, k)) continue;
			auto& out = graph[ri.sig];
			for (const auto& [target, bo] : ri.body)
				if (relative ? bo == ri.head : is_fixed_at(bo, k))
					out.insert(target);
		}
		std::map<rr_sig, int> mark; // 1 visiting, 2 done
		std::function<bool(const rr_sig&)> cyclic = [&](const rr_sig& v) {
			if (mark[v] == 1) return true;
			if (mark[v] == 2) return false;
			mark[v] = 1;
			if (auto it = graph.find(v); it != graph.end())
				for (const auto& w : it->second)
					if (cyclic(w)) return true;
			mark[v] = 2;
			return false;
		};
		for (const auto& [v, _] : graph)
			if (cyclic(v)) return true;
	}
	return false;
}

/// Why a recurrence relation without a relative rule is not well-founded.
inline constexpr std::string_view only_initial_rules
	= "the recurrence relation has no rules other than initial conditions";

/**
 * @internal
 * @brief Checks that a recurrence relation is well-founded.
 *
 *  Requires at least one relative (capture-offset) rule and verifies that the
 *  rules have no circular dependency at one index (has_dependency_cycle).
 * @tparam node Tree node type.
 * @param nso_rr The recurrence relation to check.
 * @param why When not null and the relation is not well-founded, receives
 * the reason.
 * @return `true` if the relation is well-founded, `false` otherwise.
 *
 * @par Example
 * @code{.cpp}
 * // Must run after transform_ref_args_to_captures (as nso_rr_apply does)
 * // so the relative-offset variable "n" is recognized as a capture offset;
 * // without it, has_relative_rule stays false and this returns false.
 * auto nso_rr = get_bf_nso_rr(
 *     "h[n](X):tau := h[n - 1](X)'."
 *     "h[0](X):tau := X.", "h[8](Y)").value();
 * auto rr_captures = transform_ref_args_to_captures<node_t>(nso_rr);
 * CHECK( is_well_founded<node_t>(rr_captures) );
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool is_well_founded(const rr<node>& nso_rr,
	std::string* why = nullptr)
{
	using tau = tree<node>;
	LOG_TRACE << "is_well_founded/nso_rr: " << LOG_RR(nso_rr);
	bool has_relative_rule = false;
	for (const auto& r : nso_rr.rec_relations)
		for (const auto& [ot, _] : get_ref_info<node>(
			get_ref<node>(r.first->get())).second)
				if (ot == tau::capture)
					has_relative_rule = true;
	if (!has_relative_rule) {
		LOG_DEBUG << "Recurrence relation is not well founded: it has only "
			"initial conditions";
		if (why) *why = only_initial_rules;
		return false;
	}
	if (has_dependency_cycle<node>(nso_rr)) {
		LOG_DEBUG << "Recurrence relation is not well founded: its "
			"dependency graph is cyclic at one index";
		if (why) *why = "the recurrence relation is cyclic";
		return false;
	}
	LOG_DEBUG << "Recurrence relation is well founded: it has a relative "
		"rule and an acyclic dependency graph";
	return true;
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
	using tau = tree<node>;
	std::set<rr_sig> reached{ call_sig };
	auto is_reached = [&reached](rr_sig head) {
		if (reached.contains(head)) return true;
		head.offset_arity = 0;
		return reached.contains(head);
	};
	const size_t n = defs.rec_relations.size();
	std::vector<bool> taken(n, false);
	for (bool grew = true; grew; ) {
		grew = false;
		for (size_t ri = 0; ri != n; ++ri) {
			const auto& [head, body] = defs.rec_relations[ri];
			if (taken[ri] || !is_reached(
				get_rr_sig<node>(tau::trim(head->get())))) continue;
			taken[ri] = grew = true;
			for (tref ref : tau::get(body->get()).select_all(
				is<node, tau::ref>))
					reached.insert(get_rr_sig<node>(ref));
		}
	}
	rewriter::rules rules;
	for (size_t ri = 0; ri != n; ++ri)
		if (taken[ri]) rules.push_back(defs.rec_relations[ri]);
	return rr<node>(rules, defs.main);
}

/**
 * @internal
 * @brief Enumerates the steps of a fixed point call until the state of its
 * recurrence repeats: a fixed point if the call kept one value over the
 * repeat, a loop otherwise.
 *
 *  Each step is the call at an index with every rule applied until none
 *  applies, in the rounds of the unfolding (nso_rr_apply(const
 *  rewriter::rules&, tref)): a rule leaves a call that an earlier rule of
 *  its relation rewrites, so a call has the value the unfolding gives it
 *  whichever rule brings it in. The step at i+1 is the call's relative rule at i+1: its values
 *  up to `max_shift` (the largest step back of the rules) indexes before,
 *  and the values of the other calls the rule makes. Two equal steps are
 *  therefore not yet a fixed point: from T, F the steps of
 *  `f[n] := f[n-1] || !f[n-2]` are T, F, F, T, T, ..., and `rotate(0,0,1)`
 *  of `rotate[n](x,y,z) := rotate[n-1](y,z,x)` is 1, 0, 0, 1, ....
 *
 *  So the enumeration compares states. A template is a call the steps
 *  depend on, with its other indexes and its arguments: the call itself,
 *  and every call a template's rule makes, also in an argument of
 *  another, unfolded one rule at a time; a call with arguments other than
 *  those of the template that makes it, or with an argument that holds a
 *  call whose index moves with the step, stands for its relation at fresh
 *  variables, unless its relation selects its rule by its arguments. Such
 *  a relation, called with an argument that holds a moving call
 *  (`g[n](h[n-2](x))`, `p(z[n](0))`), is a template at those arguments:
 *  the indexes of the calls in them move with the step too, each a delta
 *  below the largest moving index of the call (`g[i](h[i-2](x))`), and
 *  the rule it selects reads them as the rules leave them, not as their
 *  values. The state at i is the class, under equivalence, of each
 *  template's values at i and at the indexes before i that a rule
 *  reaches back to it.
 *
 *  A call with several indexes is enumerated on its first, its other
 *  indexes at 0 (`g(Y)` of `g[n, 0](Y) := g[n-1, 0](Y)` follows
 *  `g[i, 0](Y)`). A call a rule makes may have several indexes that move
 *  with the step (`g[n, m](Y) := g[m, n-1](Y)` makes `g[0, i-1](Y)` from
 *  `g[i, 0](Y)`): a template keeps each of its indexes fixed or at a
 *  delta below the index it is at, its pattern, and the templates are as
 *  many as their patterns, arguments and relations.
 *
 *  Why a repeated state decides: past the largest literal index of the
 *  rules (`max_lookback`) no initial condition applies, and from index
 *  `max_shift` on every step back lands on an index, so from
 *  max(max_lookback, max_shift - 1) plus the largest delta of a template
 *  on (and on until a call of an open template the step makes is past
 *  every literal index) the step from one state to the next does not
 *  depend on the index: the rule that rewrites a template there is the
 *  one that rewrites it at every later index, since a moving index never
 *  equals a literal one and two moving ones are equal at every index or
 *  at none. It depends on the state alone: each
 *  call a rule makes is a template at a lag the state keeps, or at a
 *  literal index, and the other indexes of a template are the same at
 *  every index; equivalent values put in the same context are
 *  equivalent, also as arguments; and a relation whose rules all have
 *  distinct variables for parameters, and pass its parameters only to
 *  such relations, has at any arguments its value at fresh variables
 *  with the arguments put in. A state seen at j < i thus repeats every
 *  i - j steps from j on: the call has a fixed point exactly if its value
 *  stayed the same from j to i. This assumes that each call is rewritten
 *  by the first rule, in the order the rules are applied, that matches
 *  it, also a call that another rule brought in during the same round.
 *
 *  For a relation that selects its rule by its arguments, called with an
 *  argument that holds a moving call, which rule rewrites first decides
 *  the rule it selects: its own (`p(z[t](0)) := ...` reads the call
 *  itself), or one that rewrites a call in its arguments first (`h` in
 *  `g[n](h[n-2](x))` before `g[n](0) := T`), after which the call is a
 *  template again, at the arguments as now rewritten. So such a call is
 *  refused, with an error that names it, where the rules a round applies
 *  after the rule that brings it in rewrite it otherwise than its own
 *  unfolding, which starts at the first rule; where a call of its own
 *  relation is in its arguments; where no rule rewrites it; and where
 *  the step of such a call makes another at a wider spread (a call in its
 *  arguments that steps back at each step, `g[n](h[n-1](x))` from
 *  `g[n](h[n](x))` under `h[n](x) := h[n-1](x)`, which would make new
 *  ones without end). Its value is computed from its arguments as the
 *  rules leave them: a value known for a call in them is not put in
 *  there, and its own value is put in for it only where a single rule
 *  rewrites it. A state holds its values only where each of its moving
 *  indexes is past every literal index: at a literal one a rule later in
 *  the round can rewrite a call in its arguments first (`z[4](x) := 1`
 *  in `j(z[4](0))`), and it reads that instead. A value that depends on
 *  a call that no rule rewrites past the fixed-index rules is an error
 *  too: the definitions leave its value open there.
 *
 *  A step is normalized as a formula, or reduced as a term, before it is
 *  compared. A formula step that reads a stream outside every temporal
 *  operator is normalized without the always of a clause body
 *  (normalize_non_temp): the value stands in the caller's formula and reads
 *  the stream at the caller's step. A term step that holds a fixed point
 *  call of a function (an offset-free call of an indexed relation, whose
 *  value the caller calculates later) is left as the rules gave it:
 *  Boole's expansion over the call's arguments holds only for a Boolean
 *  body. A relation that selects its rule by its arguments, or hands a
 *  parameter to one, keeps the expansion: its value at a variable is not
 *  its value at the constants the expansion puts in. A formula step is
 *  normalized whatever calls it holds.
 *
 *  A recurrence that neither settles nor loops, or whose calls reach back
 *  to ever more values (`g[n, m](Y) := g[n, m-1](Y)` from `g[i, i](Y)`),
 *  runs until a limit of the command is reached (global_limits.h); the
 *  check that tells a
 *  type-blocked residual reference from an uninterpreted one always ends.
 * @tparam node Tree node type.
 * @param defs The definitions the call can use.
 * @param form The main formula template to enumerate.
 * @param nt The non-terminal type (e.g. `wff` or `bf`) determining normalization and equivalence checks.
 * @param offset_arity The number of offsets in the main formula's reference.
 * @param fallback The formula to return when a loop (no fixed point) is
 * detected: a formula of type @p nt, or a `first_sym` / `last_sym` node to
 * return the first or last value of the loop instead.
 * @param call_sig The signature of the call being resolved, when known:
 * only the rules of @p defs the call reaches (see rules_reached_by_call)
 * drive the iteration, and the type-mismatch check reads its own rules.
 * Absent (the default), every rule of @p defs is used.
 * @return The fixed-point formula; on a loop, @p fallback (or the loop value it
 * selects). An error on any failure: a fallback or rule type mismatch, a
 * relation that is not well-founded, a call no rule applies to
 * past the fixed-offset rules, a residual reference a type mismatch blocks, or a failed normalization
 * of a step.
 *
 * @par Example
 * @code{.cpp}
 * // h[n](X) := h[n-1](X)' with h[0](X) := X alternates between X and X'
 * // forever as n grows, so no single value is ever reached: the iteration
 * // loops and the supplied fallback (0) is returned instead.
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
	using tt = tau::traverser;
	result<tref> r;
	// The enumeration reads the indexes a rule step gives as numbers: the
	// shift hook folds `n - 1` at n = 2 to 1, and does not take a step to
	// an index below 0. Hooks on whatever the caller's setting, so that a
	// caller writing calls out with the hooks off (check_spec_time) gets
	// the value the decision reads.
	use_hooks_guard<node> hooks_on(true);
	// A rule that does not match rebuilds the tree it is applied to, and
	// the enumeration tells by a change of the tree that a rule rewrote a
	// call. A caller with the hooks off can hand in a call the rebuild
	// folds (`p({1})` over bv[1] to `p(1)`, `p(x + {0})` to `p(x)`). Read as
	// a rewriting, the fold would hide that no rule matches the call, whose
	// unexpanded copies then are a new value at every index, without end,
	// and would make the call the successor of itself. So the call, and
	// each template (add_template), is folded first until the rebuild, the
	// one the matcher does, leaves it as it is. The arguments of the call are
	// typed before that, as a rule leaves them.
	auto folded = [](tref n) {
		auto rebuild = [](tref m) {
			const auto& t = tau::get(m);
			tref built = lcrs_tree<node>::get(t.value, t.get_children());
			return built ? built : m;
		};
		std::unordered_set<tref> seen{ n };
		for (;;) {
			check_limits();
			tref next = post_order<node>(n).apply_unique(rebuild);
			if (!next || !seen.insert(next).second) return n;
			n = next;
		}
	};
	form = folded(tau::reget(form));
	// Only the rules the call reaches decide it: another relation's rule
	// would move the first enumerated index, or fail the cycle check.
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

	// `h(1)` of a relation with initial conditions alone
	const std::string index_is_missing = "write the index of the call, as in "
		"f[0](x): without one it asks for a fixed point, and "
		+ std::string(only_initial_rules);
	if (std::string why; !is_well_founded<node>(nso_rr, &why)) {
		if (why == only_initial_rules) why = index_is_missing;
		return r.with_error(code::type_error, why,
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});
	}
	// The relative rule must be one of the called relation: with initial
	// conditions alone it has nothing to enumerate, whatever the relations
	// it reaches have.
	auto is_own_relative_rule = [&call_sig](const auto& rule) {
		tref head = rule.first->get();
		if (get_rr_sig<node>(tau::trim(head)) != call_sig.value())
			return false;
		for (const auto& [ot, _] : get_ref_info<node>(
			get_ref<node>(head)).second)
				if (ot == tau::capture) return true;
		return false;
	};
	if (call_sig && std::ranges::none_of(nso_rr.rec_relations,
		is_own_relative_rule))
			return r.with_error(code::type_error, index_is_missing,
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

	// The enumeration ends at a fixed point, a loop or an error; one whose
	// normalized steps keep changing runs until a limit of the command is
	// reached (check_limits at each step).

	// The largest literal index of the rules, and their largest step back.
	size_t max_lookback = 0, max_shift = 0;
	for (const auto& [head, body] : nso_rr.rec_relations) {
		max_lookback = std::max({ max_lookback,
			get_max_lookback_in_rr<node>(head->get()),
			get_max_lookback_in_rr<node>(body->get()) });
		max_shift = std::max({ max_shift,
			get_max_shift_in_rr<node>(head->get()),
			get_max_shift_in_rr<node>(body->get()) });
	}
	// A call in an argument of the fixed point call reads a fixed index
	// too: past them all, an index is one that moves with the step.
	max_lookback = std::max(max_lookback,
		get_max_lookback_in_rr<node>(form));
	LOG_DEBUG << "Largest literal index and step back of the rules: "
		<< LOG_VAL(max_lookback) << ", " << LOG_VAL(max_shift);

	// Families defined by the driving recurrence: the full rr_sig (name,
	// offset arity, AND ref-arg arity), matching is_functional_ref's
	// fixpoint-call family match. Name+arg_arity alone would conflate an
	// indexed family like `f[n]/f[0]` with an unrelated plain function
	// `f(x)` of the same name/arity (see validate_rr_case_types's family
	// key in tau_tree_extractors.tmpl.h for the same rule and the fuller
	// rationale) -- here that conflation would make this guard treat a
	// residual belonging to the unrelated plain function as if it were
	// part of the recurrence this call actually drives.
	std::set<rr_sig> def_families;
	for (const auto& rule : nso_rr.rec_relations)
		if (tref h = unwrap_to_ref<node>(rule.first->get()); h)
			def_families.insert(get_rr_sig<node>(h));

	// Support for the partial-match guard below (search "Partial-match
	// guard" for the rationale). Hoisted out of the `for (i)` loop since
	// both are loop-invariant: `untyped_rules` depends only on @p nso_rr,
	// not on the current step, and `legit_uninterpreted` accumulates
	// verdicts *across* steps -- trees are hash-consed, so a residual
	// with the same shape recurring at a later step (as it typically
	// does for a legitimately-uninterpreted base) is literally the same
	// tref, and the untyped check below need only ever be paid once for
	// it, not once per step.
	// apply_unique takes its callable by non-const lvalue reference (see
	// pre_order<node>::apply_unique's signature in
	// external/parser/src/utility/tree.h/tree_traversals_pre_order.tmpl.h)
	// -- it must be a named variable, not a temporary lambda, or overload
	// resolution fails to bind. Mirrors resolve_io_vars's `resolve`
	// lambda, passed the same way.
	auto do_untype = [](tref m) { return untype<node>(m); };
	auto strip_types = [&do_untype](tref n) {
		return pre_order<node>(n).apply_unique(do_untype);
	};
	rewriter::rules untyped_rules;
	if (!def_families.empty())
		for (const auto& ur : nso_rr.rec_relations)
			untyped_rules.emplace_back(
				tau::geth(strip_types(ur.first->get())),
				tau::geth(strip_types(ur.second->get())));
	subtree_unordered_set<node> legit_uninterpreted;

	// The state of the recurrence (see the function's doc). A template is
	// a call the value of the fixed point call depends on: the call
	// itself (template 0), and every call a template's relative rule
	// makes, with its arguments. The state at index i holds, for each
	// template, the classes of its values at i and at the indexes before
	// i that a rule reaches back to it: `depth` of them.
	//
	// The indexes of a template follow its pattern: each is fixed, the
	// same number at every index, or moves with the step, `delta` below
	// the index the template is at (the pair holds whether it moves, and
	// its number or its delta). At index i the template is its call with
	// each moving index at i - delta; at least one has delta 0, and its
	// largest delta is its `spread`.
	using pattern_t = std::vector<std::pair<bool, int_t>>;
	std::vector<tref> tmpl;  // each template's call, at index `discover`
	std::vector<pattern_t> pattern;
	std::vector<size_t> spread;
	std::vector<typename node::type> kinds;  // its wff or bf
	std::vector<size_t> depth;
	// A template no rule rewrites past the fixed-index rules is open: the
	// definitions leave its value at each such index open, a value of its
	// own. It is no part of the state; a value that depends on it is an
	// error (below).
	std::vector<char> open;
	// A template of a relation that selects its rule by its arguments,
	// called with an argument that holds a call whose index moves with
	// the step (its pattern lists the indexes of that call too)
	std::vector<char> nests;
	// Such a template that a single rule rewrites: it reads its arguments
	// as that rule finds them whichever rule brings it in, so its value
	// at an index is its value wherever it stands (see the known values)
	std::vector<char> order_free;
	auto add_template = [&](tref call, const pattern_t& pat,
		bool nest = false)
	{
		tmpl.push_back(folded(call));
		nests.push_back(static_cast<char>(nest));
		order_free.push_back(0);
		pattern.push_back(pat);
		size_t s = 0;
		for (const auto& [mv, d] : pat)
			if (mv) s = std::max(s, static_cast<size_t>(d));
		spread.push_back(s);
		kinds.push_back(tau::get(call).get_type());
		depth.push_back(1);
		open.push_back(0);
		return tmpl.size() - 1;
	};
	// The values computed so far, by the call they are the value of, at
	// the indexes a rule can still reach back to: a template other than
	// the fixed point call puts them in for the calls its rules make, so
	// that its value at an index takes one round of the rules, not an
	// unfolding down to the fixed-index rules.
	subtree_map<node, tref> known_values;
	std::map<size_t, trefs> known_at;
	// The references whose indexes the pattern of a template lists, in
	// order: the call's own, then each one in its arguments, in the order
	// select_all visits them. Only a template of a relation that selects
	// its rule by its arguments, called with an argument that holds a
	// call whose index moves with the step, has a pattern past the
	// indexes of its own reference.
	auto pattern_refs = [](tref call) {
		tref rf = tau::get(call)[0][0].get();
		trefs refs{ rf };
		if (tref args = tt(rf) | tau::ref_args | tt::ref)
			for (tref in : tau::get(args).select_all(
				is<node, tau::ref>)) refs.push_back(in);
		return refs;
	};
	// @p call, a wrapped reference, at index @p i of the pattern @p pat:
	// each moving index at i - delta, the fixed ones kept (i is at least
	// every delta of the pattern). Two references with the same indexes
	// have the same entries in the pattern (an index moves or not by its
	// number alone, and its delta is its distance to the largest one), so
	// replacing their indexes alike is replacing each of them.
	auto with_indexes = [&pattern_refs](tref call, const pattern_t& pat,
		size_t i)
	{
		subtree_map<node, tref> changes;
		size_t k = 0;
		for (tref rf : pattern_refs(call)) {
			if (k == pat.size()) break;
			tref ofs = tt(rf) | tau::offsets | tt::ref;
			if (!ofs) continue;
			trefs ch = tau::get(ofs).get_children();
			for (size_t c = 0; c != ch.size() && k != pat.size();
				++c, ++k)
					if (pat[k].first)
						ch[c] = tau::get(tau::offset,
							tau::get_integer(static_cast<int_t>(i)
								- pat[k].second));
			changes.emplace(ofs, tau::get(tau::offsets, ch));
		}
		return rewriter::replace<node>(call, changes);
	};
	// template @p q at index @p i
	auto at_index = [&](size_t q, size_t i) {
		return with_indexes(tmpl[q], pattern[q], i);
	};
	// Whether some call hands in an argument that reads the step it stands at. A
	// constant, a variable, free or bound, and a read of a fixed step do not. A
	// parameter hands on what its own call was given; what is put in later for one of
	// the call calculated here, or for a call in an argument, is not known.
	auto hands_in_a_step = [](tref fm, bool parameters) {
		auto moves = [parameters](tref n) {
			return is<node, tau::ref>(n)
				|| (parameters && is<node, tau::capture>(n))
				|| (is_child<node>(n, tau::io_var)
					&& !is_io_initial<node>(n));
		};
		return std::ranges::any_of(
			tau::get(fm).select_all(is<node, tau::ref_args>),
			[&moves](tref args) {
				return tau::get(args).find_top(moves) != nullptr; });
	};
	const bool arguments_move = hands_in_a_step(form, true)
		|| std::ranges::any_of(nso_rr.rec_relations,
			[&](const rewriter::rule& rule) {
				return hands_in_a_step(rule.second->get(), false); });
	// The name of the streams put in for arguments that can move: no name of the call or
	// of a rule begins with it.
	std::string moving_argument = "o__argument_";
	if (arguments_move) {
		auto taken = [&moving_argument](tref fm) {
			return tau::get(fm).find_top([&moving_argument](tref n) {
				return is<node, tau::var_name>(n) && tau::get(n).get_string()
					.starts_with(moving_argument); }) != nullptr;
		};
		while (taken(form) || std::ranges::any_of(nso_rr.rec_relations,
			[&taken](const rewriter::rule& rule) {
				return taken(rule.first->get())
					|| taken(rule.second->get()); }))
						moving_argument += "_";
	}
	size_t moving_arguments = 0; // how many there are
	// @p call with each argument replaced by a fresh one of its type: a variable, or
	// where an argument can read the step it stands at, a stream. `G (x = 0) ||
	// G (x != 0)` holds for each value x and not for each stream, and a step is
	// normalized before it is compared, so a variable would be too late a stream.
	auto with_fresh_args = [&](tref call) {
		tref args = tt(tau::get(call)[0][0].get()) | tau::ref_args
			| tt::ref;
		if (!args) return call;
		trefs fresh;
		for (size_t k = 0; k != tau::get(args).children_size(); ++k) {
			const size_t type = tau::get(args)[k].get_ba_type();
			fresh.push_back(tau::get_typed(tau::ref_arg, arguments_move
				? build_out_var_at_t<node>(build_var_name<node>(
					moving_argument
						+ std::to_string(moving_arguments++)), type)
				: tau::build_bf_variable(type), type));
		}
		subtree_map<node, tref> changes{
			{ args, tau::get(tau::ref_args, fresh) }};
		return rewriter::replace<node>(call, changes);
	};
	auto untyped_args = [&strip_types](tref call) {
		trefs out;
		if (tref args = tt(tau::get(call)[0][0].get()) | tau::ref_args
			| tt::ref)
				for (size_t k = 0;
					k != tau::get(args).children_size(); ++k)
						out.push_back(strip_types(
							tau::get(args)[k].get()));
		return out;
	};
	auto is_call = [](tref n) {
		const auto& t = tau::get(n);
		return t.has_child()
			&& ((t.is(tau::wff) && t[0].is(tau::wff_ref))
				|| (t.is(tau::bf) && t[0].is(tau::bf_ref)
					&& !t[0].child_is(tau::application)));
	};
	// A rule head whose parameters are distinct variables (`g[n](x)`, not
	// `g[n](0)`)
	auto plain_head = [](tref h) {
		tref args = tt(h) | tau::ref_args | tt::ref;
		if (!args) return true;
		std::set<uint64_t> ids;
		for (size_t k = 0; k != tau::get(args).children_size(); ++k) {
			const auto& a = tau::get(args)[k];
			if (!a.has_child() || !a[0].has_child()
				|| !a[0][0].is(tau::capture)
				|| !ids.insert(a[0][0].data()).second) return false;
		}
		return true;
	};
	// A rule may call another recurrence by its fixed point (`q(x)` for
	// `q[n](x) := x + {1}`): no rule head matches that call, so it stays
	// in the step until the caller calculates it, and its value is not
	// known here. Boole's expansion over its arguments (`x q(1) | x'
	// q(0)`) holds only for a Boolean body, which an arithmetic one is
	// not: a term step holding such a call is not reduced. The offset-free
	// signatures of the indexed relations of @p defs are those calls,
	// except a relation that selects its rule by its arguments
	// (`q[n](0) := 1`), or hands a parameter of its own to one: its value
	// at a variable is not its value at the constants the variable takes,
	// and Boole's expansion is what puts those constants in. The
	// signatures are kept offset-free on both sides.
	auto offset_free = [](rr_sig s) { s.offset_arity = 0; return s; };
	std::set<rr_sig> selects_by_args;
	for (const auto& [head, _] : defs.rec_relations)
		if (tref h = unwrap_to_ref<node>(head->get()); h && !plain_head(h))
			selects_by_args.insert(offset_free(get_rr_sig<node>(h)));
	auto hands_parameter_to_selecting = [&](tref body) {
		for (tref rf : tau::get(body).select_all(is<node, tau::ref>))
			if (selects_by_args.contains(offset_free(
				get_rr_sig<node>(rf))))
					if (tref args = tt(rf) | tau::ref_args | tt::ref;
						args && tau::get(args).find_top(
							is<node, tau::capture>))
								return true;
		return false;
	};
	for (bool grew = true; grew; ) {
		grew = false;
		for (const auto& [head, body] : defs.rec_relations)
			if (tref h = unwrap_to_ref<node>(head->get()); h
				&& !selects_by_args.contains(offset_free(
					get_rr_sig<node>(h)))
				&& hands_parameter_to_selecting(body->get()))
			{
				selects_by_args.insert(offset_free(
					get_rr_sig<node>(h)));
				grew = true;
			}
	}
	std::set<rr_sig> fixed_point_sigs;
	for (const auto& [head, _] : defs.rec_relations)
		if (tref h = unwrap_to_ref<node>(head->get()); h) {
			const rr_sig s = get_rr_sig<node>(h);
			if (s.offset_arity == 0
				|| selects_by_args.contains(offset_free(s)))
					continue;
			fixed_point_sigs.insert(offset_free(s));
		}
	// A term step is left unreduced only when it calls a plain fixed-point
	// relation and no relation that selects its rule by its arguments: the
	// latter needs the expansion over its arguments to pick its rule.
	auto holds_fixed_point_term_call = [&](tref fm) {
		if (fixed_point_sigs.empty()) return false;
		bool plain = false;
		for (tref call : tau::get(fm).select_all(is_call)) {
			if (!tau::get(call).is(tau::bf)) continue;
			const rr_sig sig = get_rr_sig<node>(tau::get(call)[0][0].get());
			if (selects_by_args.contains(offset_free(sig))) return false;
			if (fixed_point_sigs.contains(sig)) plain = true;
		}
		return plain;
	};
	// A step that reads a stream or has a time constraint outside every
	// temporal operator reads it at the step of the formula the call is in
	// (`sometimes p(o1[t])`, `sometimes [t < 1]`):
	// normalize would read it as a clause body under an always, which put
	// the value under an always of its own inside the caller's temporal
	// operator. Such a step is normalized as the non-temporal formula it
	// is, and keeps the caller's scope.
	auto in_caller_scope = [](tref fm) {
		const auto& t = tau::get(fm);
		return has_temp_var<node>(fm)
			&& t.find_top(is_child_temporal_quantifier<node>) == nullptr;
	};

	// The relations whose value at given arguments is not their value at
	// fresh variables with the arguments put in: one with a rule whose
	// parameters are not distinct variables (`g[n](0) := T`), or which
	// hands a parameter of its own to such a relation.
	// (plain_head above)
	std::set<rr_sig> patterned;
	for (const auto& [head, _] : nso_rr.rec_relations)
		if (tref h = unwrap_to_ref<node>(head->get()); h && !plain_head(h))
			patterned.insert(get_rr_sig<node>(h));
	auto hands_parameter = [&patterned](tref body) {
		for (tref rf : tau::get(body).select_all(is<node, tau::ref>))
			if (patterned.contains(get_rr_sig<node>(rf)))
				if (tref args = tt(rf) | tau::ref_args | tt::ref; args
					&& tau::get(args).find_top(is<node, tau::capture>))
						return true;
		return false;
	};
	for (bool grew = true; grew; ) {
		grew = false;
		for (const auto& [head, body] : nso_rr.rec_relations)
			if (tref h = unwrap_to_ref<node>(head->get()); h
				&& !patterned.contains(get_rr_sig<node>(h))
				&& hands_parameter(body->get()))
					patterned.insert(get_rr_sig<node>(h)), grew = true;
	}

	// @p fm with each call whose value is known put in as that value,
	// except a call in an argument of a call of a relation that selects
	// its rule by its arguments: the rule it selects reads the argument
	// as the rules leave it, as it does when the call is unfolded in full,
	// so the call is left to the rules there (and everywhere else in @p fm
	// in that round, which only takes longer). The value of such a call of
	// a relation that selects its rule by its arguments is known only where
	// a single rule rewrites it (order_free), at an index past every
	// literal one (first_index): elsewhere which rule rewrites it first
	// depends on the rule that brought it in.
	auto put_in_known = [&](tref fm) {
		subtree_unordered_set<node> kept;
		for (tref call : tau::get(fm).select_all(is_call)) {
			tref rf = tau::get(call)[0][0].get();
			if (!patterned.contains(get_rr_sig<node>(rf))) continue;
			if (tref args = tt(rf) | tau::ref_args | tt::ref)
				for (tref in : tau::get(args).select_all(is_call))
					kept.insert(in);
		}
		if (kept.empty())
			return rewriter::replace<node>(fm, known_values);
		subtree_map<node, tref> known_here;
		for (const auto& [call, v] : known_values)
			if (!kept.contains(call)) known_here.emplace(call, v);
		return rewriter::replace<node>(fm, known_here);
	};

	// A round of the rules is the one the unfolding makes
	// (nso_rr_apply(const rewriter::rules&, tref)): the rules in their
	// order, most specific first within a relation, and a rule leaves a
	// call that an earlier rule of its relation rewrites to that rule,
	// which rewrites it in the next round. Applied alone, a rule would
	// take such a call when the round brings it in after the earlier
	// rule's turn: `u[n](x) := F` would rewrite the `u[4](x)` that
	// `w[n](x) := u[n-1](x)` brings in, where `u[4](x) := T` gives T.
	// The value of a call then would depend on the rule that brings it in,
	// and the value known for it (put_in_known) would not be the one the
	// unfolding gives where it stands. earlier_same[ri] lists the rules
	// before rule ri with its head signature.
	const auto& round_rules = nso_rr.rec_relations;
	std::vector<std::vector<size_t>> earlier_same(round_rules.size());
	{
		std::map<rr_sig, std::vector<size_t>> by_sig;
		for (size_t ri = 0; ri != round_rules.size(); ++ri)
			if (tref h = unwrap_to_ref<node>(
				round_rules[ri].first->get()))
			{
				auto& same = by_sig[get_rr_sig<node>(h)];
				earlier_same[ri] = same;
				same.push_back(ri);
			}
	}
	// A rule rewrites a call, the reference its head wraps: a step with no
	// call left is expanded, and a rule applied to it only rebuilds it
	// (its traversal builds the nodes again, the construction hooks
	// included), which is no change of the step. Only when every head
	// wraps a reference.
	const bool heads_are_calls = std::ranges::all_of(round_rules,
		[](const auto& rule) {
			return unwrap_to_ref<node>(rule.first->get()) != nullptr; });
	auto expanded = [&](tref f) {
		return heads_are_calls && !tau::get(f).find_top(is<node, tau::ref>);
	};
	auto apply_in_round = [&](size_t ri, tref fm) {
		return earlier_same[ri].empty()
			? nso_rr_apply<node>(round_rules[ri], fm)
			: nso_rr_apply_unless_earlier<node>(round_rules, ri,
				earlier_same[ri], fm);
	};

	// The fixed point calls of other relations that a step holds, with the
	// values already calculated (put_in_values).
	fixed_point_transformer<node> others(defs);
	// @p step with the value of each fixed point call its rules bring in and
	// none of them rewrites (`q(h[n-1](x))` in the rule of h[n](x), or h(x) in
	// `w[n](x) := s[n-1](h(x))`). Read as opaque values such calls nest one
	// deeper at each step, or make steps differ that are equal at their
	// values. A step that reaches a relation whose value depends on itself
	// keeps its calls: that value is what is being calculated.
	auto put_in_values = [&](tref step) -> result<tref> {
		result<tref> r;
		if (!others.holds_fpcall(step)
			|| others.reaches_circular_value(step))
				return r.with_value(step);
		// a rule body came in with its ids shifted out of the way
		// (alpha_shift_rule_body), the calculation expects canonical ones
		tref value = others.expand_term(
			canonize_quantifier_ids<node>(step));
		r.merge(std::exchange(others.outcome, {}));
		if (r.has_error()) return r;
		if (!value) return r.with_error(code::internal_error,
			"calculate_fixed_point: a call in a step has no value",
			{{label::value, truncate_for_message(TAU_TO_STR(step))}});
		return r.with_value(value);
	};

	// The value of template @p q at index @p i: the rules applied in
	// rounds as the unfolding applies them (apply_in_round), to
	// saturation, the residual references checked, the values of the
	// fixed point calls put in, normalized. Only template 0 gets these
	// values: another template can stand at variables of its own, and its
	// value at an argument is that value with the argument put in, while
	// the fixed point of a call at a variable can be the default of a loop
	// where it settles at the argument.
	// With @p known_too, the fixed point call (template 0) puts in the
	// values known for the calls its rules make, as the other templates
	// do: its step then takes one round of the rules, not an unfolding
	// down to the fixed-index rules, but is not the unfolding it prints.
	auto value_at = [&](size_t q, size_t i, bool known_too = false)
		-> result<tref>
	{
		result<tref> r;
		tref current = q ? at_index(q, i)
			: build_enumerated_main_step<node>(form, i, offset_arity);
		bool step_changed = false, changed;
		// A definition that oscillates (`f(x) := f(x)'`, whose `''` the
		// hooks fold back) changes the step in every round without
		// settling: a revisited step ends it, and one that keeps growing
		// runs until a limit of the command is reached. Steps are compared
		// up to double negations, which stay unfolded with the hooks off,
		// and repeated operands of a chain (expansion_state).
		subtree_unordered_set<node> step_states;
		step_states.insert(expansion_state<node>(current));
		do { // apply rec relation rules and check for cycle dependency
			check_limits();
			changed = false;
			for (size_t ri = 0; ri != round_rules.size(); ++ri) {
				if (expanded(current)) break;
				auto prev = current;
				current = apply_in_round(ri, prev);
				if (tau::get(current) != tau::get(prev)) {
					changed = step_changed = true;
					// a call whose value is known is that value
					// (the fixed point call is unfolded in full, so
					// that its printed value is the one it was, unless
					// known_too: only its class is wanted then)
					if ((q || known_too) && !known_values.empty())
						current = put_in_known(current);
				}
			}
			if (changed && !step_states.insert(
				expansion_state<node>(current)).second)
				return definition_expansion_cycles<node>(current);
		} while (changed);

		// Past max_lookback no fixed-offset rule matches the call, and
		// from max_shift on every step back of a relative rule lands on
		// an index: whether a relative rule matches the call no longer
		// depends on the index. If no rule rewrites such a step, none
		// rewrites any later one, and enumerating bare `name[i](args)`
		// refs would never end. Below max_shift a relative rule that
		// reaches back further than i does not apply, and a recurrence
		// without base rules (`g[n](x) := g[n-2](x)'`) leaves its call at
		// 0 and 1 as it is.
		if (q == 0 && !step_changed && i > max_lookback
			&& i >= max_shift)
		{
			// The heads of the rules that define the call, which it
			// fails to match: they show which indexes and arguments
			// the definitions cover.
			std::string heads;
			tref call = unwrap_to_ref<node>(current);
			for (const auto& [head, _] : nso_rr.rec_relations) {
				tref h = unwrap_to_ref<node>(head->get());
				if (call && h && !defines_call(get_rr_sig<node>(h),
					get_rr_sig<node>(call))) continue;
				if (!heads.empty()) heads += ", ";
				heads += TAU_TO_STR(head->get());
			}
			return r.with_error(code::type_error,
				"no recurrence rule applies "
				"to the call past its fixed-offset rules; it does "
				"not match its definitions (an index no rule "
				"covers, such as one a rule would take below 0, "
				"or an argument, kind or type mismatch between "
				"the call site and the rules)",
				{{label::value, truncate_for_message(
					TAU_TO_STR(current))},
				 {label::expected, truncate_for_message(heads)}});
		}

		// Partial-match guard: rules were applied to saturation, yet the
		// step still holds a reference into a family this recurrence
		// defines. This is only a defect when some rule's PATTERN
		// actually covers this position and a type mismatch is what
		// blocked it (typically the family's cases disagree on argument
		// types -- normally caught earlier by validate_rr_case_types;
		// this is the fallback for any future partial-match cause). It
		// is NOT a defect when no rule covers this position at all
		// regardless of type -- e.g. a step-only recurrence (no base
		// case) enumerated down to an offset no rule's pattern reaches
		// leaves an uninterpreted call that are_nso_equivalent treats as
		// an opaque atom, and a fixpoint parametric in it can still be
		// found (see "no initial condition",
		// test_integration-nso_rr_fixed_point.cpp).
		//
		// Tell the two apart one residual at a time: apply each rule,
		// UNTYPED (the hoisted untyped rules), once to the untyped
		// residual alone. A rule whose head matches it covers its
		// position, and only the types kept it from matching -- this IS
		// the defect, and the error names that residual and that rule.
		// When no rule rewrites it, it was never going to match
		// regardless of type: it is legitimately left alone (and
		// memoized: trees are hash-consed, so the same shape recurring
		// at a later step is literally the same tref and is skipped
		// without checking again). A single application per rule always
		// ends; saturating the untyped step instead did not, since
		// stripping the types can enable matches that rewrite forever
		// (definitions that call each other with arguments of the
		// other's types), and any bound on that saturation either
		// hangs or calls a probe that would still have settled blocked.
		//
		// Deliberately does not re-check lookbacks[ri] > i (the main
		// loop's skip for a fixed-offset rule whose literal offset the
		// enumeration hasn't reached yet): by this point in the outer
		// loop i >= max_lookback always holds, so every rule was
		// already eligible above and stays eligible here.
		trefs residuals; // the calls (wrapped references) left in the step
		for (tref call : tau::get(current).select_all(is_call)) {
			tref rr_ref = tau::get(call)[0][0].get();
			if (def_families.contains(get_rr_sig<node>(rr_ref))
				&& !legit_uninterpreted.contains(call))
				residuals.push_back(call);
		}
		for (tref call : residuals) {
			tref untyped_call = strip_types(call);
			for (size_t ri = 0; ri != untyped_rules.size(); ++ri) {
				if (tau::get(nso_rr_apply<node>(untyped_rules[ri],
					untyped_call)) == tau::get(untyped_call))
						continue;
				const auto& rule = nso_rr.rec_relations[ri];
				return r.with_error(code::type_error,
					"a call remains after every rule was applied: the "
					"definition that would expand it takes arguments of "
					"other types",
					{{label::value, truncate_for_message(
						TAU_TO_STR(call))},
					 {label::expected, truncate_for_message(
						TAU_TO_STR(rule.first->get()) + " := "
						+ TAU_TO_STR(rule.second->get()))}});
			}
			legit_uninterpreted.insert(call);
		}
		if (!residuals.empty())
			LOG_DEBUG << "Residual references left uninterpreted, no rule "
				"matches them even untyped: " << LOG_VAL(residuals);

		if (q == 0) {
			TAU_TRY(current, put_in_values(current));
		}
		if (kinds[q] == tau::wff && in_caller_scope(current)) {
			TAU_TRY_OR(current, normalize_non_temp<node>(current),
				code::internal_error, "calculate_fixed_point: "
				"normalization of an enumeration step failed");
		} else if (kinds[q] == tau::wff) {
			TAU_TRY_OR(current, normalize<node>(current),
				code::internal_error, "calculate_fixed_point: "
				"normalization of an enumeration step failed");
		} else if (holds_fixed_point_term_call(current)) {
			// a term step left as the rules gave it (see
			// fixed_point_sigs): the comparisons read the call as an
			// opaque value (read_unresolved_calls)
			LOG_DEBUG << "Step holds a fixed point call of a function, "
				"left unreduced: " << LOG_FM(current);
		} else {
			TAU_TRY_OR(current, bf_reduced_dnf<node>(current),
				code::internal_error, "calculate_fixed_point: "
				"reduction of an enumeration step failed");
		}
		LOG_DEBUG << "Step " << LOG_VAL(i) << " of template " << LOG_VAL(q)
			<< " expanded and normalized: " << LOG_FM(current);
		return r.with_value(current);
	};

	// The templates, found by unfolding one rule at a time from the call
	// at an index `discover` past every literal index by more than every
	// step back and every spread of a template: there an index above
	// max_lookback moves with the step, its lag (discover - index) at most
	// the spread of the template that makes it plus max_shift, and one at
	// or below it is fixed, the same at every index. The fixed point call
	// enumerates its first index, its other indexes at 0; a rule takes
	// each index of a call from an index of its own (a moving one from a
	// moving one, a fixed one from a fixed one) or from a literal. A call
	// whose indexes all are fixed is the same at every index; any other is
	// a template at its own pattern: its smallest lag is the lag of the
	// template, and each moving index is its lag less that one below it.
	// A template is a call at index `discover`, keyed by its relation, its
	// pattern and its arguments. A call whose arguments are all
	// arguments of the template that makes it is a template of its own, as
	// is a call of a relation that selects its rule by its arguments
	// (`patterned`): its arguments are then the same at every index, and
	// choose its rule. For any other arguments the template is the
	// relation at fresh variables (its value at the arguments is that value
	// with the arguments put in), also for arguments that hold a call at an
	// index that moves with the step (`g[n](h[n-2](x))`): that call is a
	// template of its own (select_all visits it), and its value is put in
	// as an argument. A relation that selects its rule by its arguments has
	// no such value at fresh variables: called with an argument that holds
	// a moving call, it is a template at its arguments, with the indexes
	// of the calls in them in its pattern (pattern_refs), keyed at index
	// `discover` whatever its lag. Its spread then counts those indexes.
	//
	// That a template's moving indexes sit above max_lookback at
	// `discover` needs discover > max_lookback + max_shift + its spread:
	// the spreads are known only once the templates are, so the search
	// starts with a margin of 0 (every spread 0 when only the first index
	// of a call moves) and starts over with a wider margin when a template
	// spreads past it. A recurrence whose spreads keep growing (one that
	// reaches back to unboundedly many values) runs until a limit of the
	// command is reached. A template at an argument that holds a moving
	// call, made by the step of another, spreads no wider than it, or the
	// search stops with an error that names it: each step of a call in
	// its arguments that steps back (`h[n](x) := h[n-1](x)` in
	// `g[n](h[n](x))`) would make one at a wider spread, without end.
	size_t discover = 0;
	// the indexes of the reference @p rf, when each is a number
	auto indexes_of = [](tref rf) -> std::optional<std::vector<int_t>> {
		std::vector<int_t> ix;
		if (tref ofs = tt(rf) | tau::offsets | tt::ref)
			for (size_t k = 0; k != tau::get(ofs).children_size(); ++k) {
				const auto& o = tau::get(ofs)[k];
				if (!o.has_child() || !o[0].is_integer()) return {};
				ix.push_back(o[0].get_integer());
			}
		return ix;
	};
	auto moves = [&max_lookback](int_t k) {
		return k < 0 || static_cast<size_t>(k) > max_lookback;
	};
	// whether @p args hold a call at an index that moves with the step
	auto moving_args = [&](tref args) {
		for (tref rf : tau::get(args).select_all(is<node, tau::ref>)) {
			auto ix = indexes_of(rf);
			if (!ix || std::ranges::any_of(*ix, moves)) return true;
		}
		return false;
	};
	// the indexes of the references in the pattern of @p call
	// (pattern_refs), when each is a number
	auto pattern_indexes = [&](tref call)
		-> std::optional<std::vector<int_t>>
	{
		std::vector<int_t> ix;
		for (tref rf : pattern_refs(call)) {
			auto more = indexes_of(rf);
			if (!more) return {};
			ix.insert(ix.end(), more->begin(), more->end());
		}
		return ix;
	};
	// Whether the call @p c, which rule @p m brings in, is rewritten in
	// the round of the rules that brings it in as its own unfolding,
	// which starts at the first rule, rewrites it: by the first rule that
	// rewrites it. The rules after m come first; they must leave it
	// alone, unless that rule is one of them. The rule a call of a
	// relation that selects its rule by its arguments meets first decides
	// whether it reads its arguments before or after they are rewritten.
	auto keeps_order = [&](tref c, size_t m) {
		const auto& rs = nso_rr.rec_relations;
		auto rewrites = [&](size_t j) {
			return tau::get(nso_rr_apply<node>(rs[j], c)) != tau::get(c);
		};
		size_t first = 0;
		while (first != rs.size() && !rewrites(first)) ++first;
		if (first > m) return true;
		for (size_t j = m + 1; j < rs.size(); ++j)
			if (rewrites(j)) return false;
		return true;
	};
	auto unsupported = [&](const std::string& why, tref call) {
		return r.with_error(code::unsupported_operation,
			"the recurrence cannot be computed: " + why,
			{{label::value, truncate_for_message(TAU_TO_STR(call))},
			 {label::name, truncate_for_message(TAU_TO_STR(form))}});
	};
	using key_t = std::tuple<rr_sig, pattern_t, trefs>;
	std::map<key_t, size_t> by_args;
	std::map<std::pair<rr_sig, pattern_t>, size_t> generic;
	for (size_t margin = 0; ; ) {
		discover = max_lookback + max_shift + 1 + margin;
		tmpl.clear();
		pattern.clear();
		spread.clear();
		kinds.clear();
		depth.clear();
		open.clear();
		nests.clear();
		order_free.clear();
		by_args.clear();
		generic.clear();
		{
			tref call = build_enumerated_main_step<node>(
				form, discover, offset_arity);
			tref rf = tau::get(call)[0][0].get();
			auto ix = indexes_of(rf);
			if (!ix || ix->empty())
				return r.with_error(code::internal_error,
					"calculate_fixed_point: the enumerated call "
					"has no index", {{label::value,
						truncate_for_message(TAU_TO_STR(call))}});
			pattern_t pat;
			pat.emplace_back(true, 0);
			for (size_t k = 1; k != ix->size(); ++k)
				pat.emplace_back(false, (*ix)[k]);
			by_args.emplace(key_t{ get_rr_sig<node>(rf), pat,
				untyped_args(call) }, add_template(call, pat));
			kinds[0] = nt;
		}
		size_t wider = 0; // a spread past the margin, if any
		for (size_t q = 0; q != tmpl.size(); ++q) {
			if (spread[q] > margin) {
				wider = spread[q];
				break;
			}
			// One step: the first rule that rewrites the template.
			tref step = nullptr;
			size_t step_rule = 0;
			for (const auto& rule : nso_rr.rec_relations) {
				if (tref s = nso_rr_apply<node>(rule, tmpl[q]);
					tau::get(s) != tau::get(tmpl[q]))
				{
					step = s;
					break;
				}
				++step_rule;
			}
			// No rule gives the call a value at any index past its
			// fixed-index rules: each index stands for a value of its
			// own, which the definitions leave open (an open template,
			// below). For the fixed point call itself value_at says so,
			// at the first such index the enumeration reaches, before
			// it compares a state.
			if (!step && q == 0) break;
			// A call of a relation that selects its rule by its
			// arguments, at an argument that holds a moving call, that
			// no rule rewrites would be a value of its own at each
			// index, which no state holds and no open call names.
			if (!step && nests[q])
				return unsupported("no rule rewrites a call of a "
					"relation that selects its rule by its arguments, "
					"called with an argument that holds a call whose "
					"index moves with the step", tmpl[q]);
			if (!step) {
				open[q] = 1;
				continue;
			}
			// Each template is one more call whose values the search
			// enumerates; the limits of the command bound how many.
			check_limits();
			const trefs own = untyped_args(tmpl[q]);
			// The step of a template whose argument holds a moving call
			// rewrites either its own call or only calls in its
			// arguments: then the step is its call again, at the
			// arguments as now rewritten (`left`), a template of its
			// own, which the rest of the round rewrites as its own
			// unfolding does (keeps_order).
			tref left = nullptr;
			if (nests[q]) {
				// Past every literal index the rules that rewrite it are
				// the same at every index, as at `discover`.
				size_t rewriting = 0;
				for (const auto& rule : nso_rr.rec_relations)
					if (tau::get(nso_rr_apply<node>(rule, tmpl[q]))
						!= tau::get(tmpl[q])) ++rewriting;
				order_free[q] = static_cast<char>(rewriting == 1);
				tref own_rf = tau::get(tmpl[q])[0][0].get();
				const rr_sig own_sig = get_rr_sig<node>(own_rf);
				tref h = unwrap_to_ref<node>(
					nso_rr.rec_relations[step_rule].first->get());
				tref own_args = tt(own_rf) | tau::ref_args | tt::ref;
				if (h && get_rr_sig<node>(h) == own_sig) {
					// a rule of its relation rewrote its call, unless
					// it rewrote one of the same relation in its
					// arguments
					if (own_args && std::ranges::any_of(
						tau::get(own_args).select_all(is_call),
						[&](tref c) { return get_rr_sig<node>(
							tau::get(c)[0][0].get()) == own_sig; }))
						return unsupported("a relation that selects "
							"its rule by its arguments is called "
							"with an argument that holds a call of "
							"the same relation and a call whose index "
							"moves with the step", tmpl[q]);
				} else if (is_call(step) && get_rr_sig<node>(
					tau::get(step)[0][0].get()) == own_sig)
						left = step;
				else return unsupported("a call of a relation that "
					"selects its rule by its arguments, at an argument "
					"that holds a call whose index moves with the step, "
					"is not left a call of its relation by the rule "
					"that rewrites its arguments", tmpl[q]);
			}
			for (tref call : tau::get(step).select_all(is_call)) {
				tref rf = tau::get(call)[0][0].get();
				const rr_sig sig = get_rr_sig<node>(rf);
				tref args = tt(rf) | tau::ref_args | tt::ref;
				const bool moving = args && moving_args(args);
				// A relation that selects its rule by its arguments,
				// called with an argument that holds a moving call, is
				// a template keyed by its arguments, with the indexes
				// of the calls in them in its pattern, each relative to
				// the largest moving index of them all: the rule it
				// selects reads those calls as they are, and past every
				// literal index it is the same rule at every index.
				const bool nest = moving && patterned.contains(sig);
				// such a call, or the call a step leaves, at index
				// `discover` (@p c), is rewritten in the round the
				// step is in as its own unfolding rewrites it
				auto out_of_order = [&](tref c) {
					return (nest || call == left)
						&& !keeps_order(c, step_rule);
				};
				auto unordered = [&]() {
					return unsupported("a call of a relation that "
						"selects its rule by its arguments, at an "
						"argument that holds a call whose index moves "
						"with the step, is rewritten by another rule "
						"first when a rule brings it in than when it "
						"is unfolded alone", call);
				};
				// the same at every index
				if (sig.offset_arity == 0 && !nest) {
					if (out_of_order(call)) return unordered();
					continue;
				}
				auto ix = nest ? pattern_indexes(call) : indexes_of(rf);
				// unfolded from a call at a number, a rule gives
				// numbers, none below 0 and none above the call's
				if (nest && !ix)
					return unsupported("a relation that selects its "
						"rule by its arguments is called with an "
						"argument that holds a call at an index that "
						"is no number", call);
				if (!ix || ix->empty() || std::ranges::any_of(*ix,
					[discover](int_t k) { return k < 0
						|| static_cast<size_t>(k) > discover; }))
						return r.with_error(code::internal_error,
							"calculate_fixed_point: a call the "
							"recurrence makes has an index that is "
							"no number at or below the call's",
							{{label::value, truncate_for_message(
								TAU_TO_STR(call))}});
				// the largest moving index: the template's own
				int_t top = -1;
				for (int_t k : *ix) if (moves(k)) top = std::max(top, k);
				if (top < 0) { // every index fixed
					if (out_of_order(call)) return unordered();
					continue;
				}
				pattern_t pat;
				for (int_t k : *ix)
					pat.emplace_back(moves(k), moves(k) ? top - k : k);
				const size_t lag = discover - static_cast<size_t>(top);
				// keyed and checked at index `discover`, whatever its lag
				tref at_top = with_indexes(call, pat, discover);
				if (out_of_order(at_top)) return unordered();
				size_t target;
				if (nest) {
					key_t key{ sig, pat, untyped_args(at_top) };
					// One made by the step of such a template must not
					// spread wider than it: a call in its arguments whose
					// index steps back further at each step it takes
					// (`g[n](h[n-1](x))` from `g[n](h[n](x))` under
					// `h[n](x) := h[n-1](x)`) makes a new template at a
					// wider spread each time, which no margin covers.
					size_t s = 0;
					for (const auto& [mv, d] : pat)
						if (mv) s = std::max(s, static_cast<size_t>(d));
					if (nests[q] && s > spread[q]
						&& !by_args.contains(key))
							return unsupported("a relation that selects "
								"its rule by its arguments is called "
								"with an argument that holds a call whose "
								"index moves with the step, so the rule "
								"it selects is not the same at every "
								"index", call);
					auto [it, fresh] = by_args.try_emplace(
						std::move(key), tmpl.size());
					if (fresh) add_template(at_top, pat, true);
					depth[it->second] = std::max(depth[it->second],
						lag);
					continue;
				}
				trefs args_of = untyped_args(call);
				if (!moving && (patterned.contains(sig)
					|| std::ranges::all_of(args_of, [&own](tref a) {
						return std::ranges::find(own, a)
							!= own.end(); })))
				{
					key_t key{ sig, pat, std::move(args_of) };
					auto [it, fresh] = by_args.try_emplace(
						std::move(key), tmpl.size());
					if (fresh) add_template(at_top, pat);
					target = it->second;
				} else {
					std::pair<rr_sig, pattern_t> key{ sig, pat };
					auto [it, fresh] = generic.try_emplace(
						std::move(key), tmpl.size());
					if (fresh) add_template(with_indexes(
						with_fresh_args(call), pat, discover), pat);
					target = it->second;
				}
				depth[target] = std::max(depth[target], lag);
			}
		}
		if (!wider) break;
		margin = std::max(wider, 2 * margin);
		// The indexes stay within those of an integer.
		if (max_lookback + max_shift + 1 + margin > static_cast<size_t>(
			std::numeric_limits<int_t>::max() / 2))
				return unsupported("the indexes of the calls the "
					"recurrence makes spread too far apart",
					tmpl[0]);
		LOG_DEBUG << "A template spreads past the margin, "
			<< "the templates are found again with "
			<< LOG_VAL(margin);
	}
	size_t widest = 0;
	for (size_t s : spread) widest = std::max(widest, s);
	// Two states are compared from compare_from on, where the step from
	// a state to the next no longer depends on the index; the values a
	// state there holds start at `start`. There each moving index of a
	// template the state holds is past every literal index, and at least
	// the largest step back. A call of an open template that the next
	// step makes is then one no rule rewrites either: below that, a
	// fixed-index rule could still give it a value, which no state holds.
	size_t compare_from =
		std::max(max_lookback, max_shift ? max_shift - 1 : 0) + widest;
	// A template of a relation that selects its rule by its arguments,
	// at an argument that holds a moving call, is its value where it
	// stands only where each of its moving indexes is past every literal
	// index and at least the largest step back, as at `discover`: at a
	// literal one a rule later in the order of a round can rewrite a
	// call in its arguments first (`z[4](x) := 1` in `j(z[4](0))`), and
	// its value alone is not what it reads there. So every value of it a
	// state holds is at such an index, and so is every value of it the
	// search computes (from first_index on).
	for (size_t q = 0; q != tmpl.size(); ++q)
		if (open[q]) compare_from = std::max(compare_from,
			max_lookback + depth[q] + spread[q]);
		else if (nests[q]) compare_from = std::max(compare_from,
			std::max(max_lookback, max_shift ? max_shift - 1 : 0)
				+ depth[q] + spread[q]);
	const size_t start = std::min(max_lookback,
		compare_from + 1 - std::ranges::max(depth));
	std::vector<size_t> first_index(tmpl.size());
	for (size_t q = 0; q != tmpl.size(); ++q)
		first_index[q] = q ? compare_from + 1 - depth[q] : start;
	LOG_DEBUG << "Recurrence state: " << LOG_VAL(tmpl.size())
		<< " templates, compared from "
		<< LOG_VAL(compare_from) << ", enumerated from " << LOG_VAL(start);

	// The class of each template's values: equal trees first, then
	// equivalence with a representative of each class, the newest first
	// (normalization is not canonical). Over tau the equality is that of
	// sets of programs (are_bf_equal: the symmetric difference `+` is
	// empty), a congruence of the operations `&`, `|`, `'` the rules apply,
	// so a repeated state is a repeat of the values; `g[n](y) := g[n-1](y)
	// | B` reaches its fixed point at the value equal to the one before as
	// a set. A class only decides the end of the search: every value read
	// on, and the one returned, is the value as the rules computed it
	// (values, unfolded_value), never a representative put in its place.
	std::vector<trefs> reps(tmpl.size());
	std::vector<subtree_map<node, size_t>> known(tmpl.size());
	// Which classes surely differ. A loop is one only where two values in it do.
	std::vector<std::set<std::pair<size_t, size_t>>> differ(tmpl.size());
	// Two rounds that are_rounds_equal leaves undecided, and that are equal while no
	// stream changes, stay apart: the search goes on to a round that repeats one letter
	// for letter. A search that makes more of them than this is undecided, so that one
	// whose rounds never repeat has an end.
	std::vector<size_t> kept_apart(tmpl.size(), 0);
	static constexpr size_t most_kept_apart = 4;
	// The comparisons over the traces the search may ask for: they tell the rounds of
	// a recurrence that never repeats apart for ever.
	size_t games_left = 64;
	// Why two classes that are not known to differ were left undecided: none is set
	// while every two classes surely differ.
	std::optional<report> not_told;
	auto undecided_rounds = [&](tref v) {
		result<size_t> er;
		if (not_told) er.report().append(std::move(*not_told));
		return er.with_error(code::solver_error, "the equivalence could not "
			"be decided: whether the rounds of a recurrence come to a fixed "
			"point depends on rounds that may be the same or not",
			{{label::value, truncate_for_message(TAU_TO_STR(v))}});
	};
	// A comparison left undecided is the error of the search: read as
	// "not equivalent" it opened a class for a value already seen, so the
	// states never repeated (a search that ended only at the user's limit)
	// or two equivalent values made a loop where there is a fixed point.
	// The representatives are pairwise decided different, so a value
	// decided equal to one of them is in its class whatever the other
	// comparisons say: only when none is, an undecided one is the error.
	auto class_of = [&](size_t q, tref v) -> result<size_t> {
		result<size_t> cr;
		// `always always p` is `always p`: without this each round of
		// `r[n]() := always r[n-1]()` would be another text
		if (kinds[q] == tau::wff) v = unnest_nested_always<node>(v);
		if (auto it = known[q].find(v); it != known[q].end())
			return cr.with_value(it->second);
		// the calls of the values no rule resolves are read as values
		// of their own (read_unresolved_calls)
		fixed_point_patterned_scope calls_of_values(&patterned);
		std::optional<result<bool>> undecided;
		bool apart = false;
		std::vector<size_t> others; // the classes v surely is not in
		std::optional<report> unsure; // why v may be in another one
		for (size_t c = reps[q].size(); c-- > 0; ) {
			std::optional<bool> as_values;
			auto same = kinds[q] == tau::wff
				? are_rounds_equal<node>(v, reps[q][c],
					games_left, as_values)
				: are_bf_equal<node>(v, reps[q][c]);
			if (same.has_value()) {
				if (*cr.merge_take(std::move(same))) {
					known[q].emplace(v, c);
					return cr.with_value(c);
				}
				others.push_back(c);
				continue;
			}
			// Equal or not as values, the two stay apart, and nothing is
			// said of a loop that holds no others.
			if (as_values) {
				apart = apart || *as_values;
				if (!unsure) unsure.emplace(std::move(same).report());
				continue;
			}
			if (!undecided) undecided.emplace(std::move(same));
		}
		if (undecided) {
			cr.merge(std::move(*undecided));
			return cr;
		}
		if (apart && ++kept_apart[q] > most_kept_apart)
			return undecided_rounds(v);
		if (unsure && !not_told) not_told = std::move(unsure);
		for (size_t c : others) differ[q].emplace(c, reps[q].size());
		reps[q].push_back(v);
		known[q].emplace(v, reps[q].size() - 1);
		return cr.with_value(reps[q].size() - 1);
	};

	// the first call in @p v of an open template at some index: its
	// relation, its fixed indexes, and its moving indexes each delta
	// below one index. One left in a value is one no rule rewrote.
	std::vector<size_t> open_tmpls;
	for (size_t q = 0; q != tmpl.size(); ++q)
		if (open[q]) open_tmpls.push_back(q);
	auto open_call_in = [&](tref v) -> tref {
		if (open_tmpls.empty()) return nullptr;
		auto fits = [&](size_t q, const std::vector<int_t>& ix) {
			if (ix.size() != pattern[q].size()) return false;
			std::optional<int_t> at;
			for (size_t k = 0; k != ix.size(); ++k) {
				const auto& [mv, d] = pattern[q][k];
				if (!mv) {
					if (ix[k] != d) return false;
				} else if (!at) at = ix[k] + d;
				else if (*at != ix[k] + d) return false;
			}
			return true;
		};
		for (tref rf : tau::get(v).select_all(is<node, tau::ref>)) {
			auto ix = indexes_of(rf);
			if (!ix || ix->empty()) continue;
			const rr_sig sig = get_rr_sig<node>(rf);
			for (size_t q : open_tmpls)
				if (get_rr_sig<node>(tau::get(tmpl[q])[0][0].get())
					== sig && fits(q, *ix)) return rf;
		}
		return nullptr;
	};
	// The value of the fixed point call is the one it printed when it was
	// unfolded in full, however the search found its class: the search
	// reads the class of template 0 from a step that puts in the values
	// known (value_at, known_too), which takes one round of the rules at
	// each index, not the unfolding of every index before it. That step is
	// the same value only up to equivalence, so only the classes come from
	// it; the one or two values the search ends with are unfolded in full
	// once, below. This holds where the known value of a call is its
	// value wherever it stands: no relation selects its rule by its
	// arguments (patterned), and no template reads them as a rule leaves
	// them (nests).
	const bool class_from_known = patterned.empty()
		&& std::ranges::none_of(nests, [](char n) { return n != 0; });
	trefs values; // of the call, from `start` on; 0 where only its class
	auto unfolded_value = [&](size_t k) -> result<tref> {
		if (tref v = values[k - start]) {
			result<tref> got;
			return got.with_value(v);
		}
		return value_at(0, k);
	};
	// Whether a step of the classes @p looped of the fixed point call holds a
	// call of a name without a definition. Nothing is known of its value,
	// so that a loop of steps that differ at it has no default. An
	// application `f(x)` of a quantified function is no such call: f is a
	// variable, and a loop at the value of a variable has its default.
	auto undefined_in_loop = [&](const std::set<size_t>& looped) {
		auto undefined = [&](tref rf) {
			return !second_order::is_application<node>(rf)
				&& std::ranges::none_of(defs.rec_relations,
				[&](const rewriter::rule& rule) {
					tref h = unwrap_to_ref<node>(rule.first->get());
					return h && defines_call(get_rr_sig<node>(h),
						get_rr_sig<node>(rf)); });
		};
		return std::ranges::any_of(looped, [&](size_t c) {
			return std::ranges::any_of(tau::get(reps[0][c]).select_all(
				is<node, tau::ref>), undefined); });
	};
	std::vector<std::vector<size_t>> classes(tmpl.size());
	std::map<std::vector<size_t>, size_t> states; // to its first index
	for (size_t i = start; ; ++i) {
		check_limits();
		for (size_t q = 0; q != tmpl.size(); ++q) {
			if (open[q] || i < first_index[q]) continue;
			result<tref> step;
			bool from_known = false;
			if (q == 0 && class_from_known) {
				// an error of this step is left to the unfolding in
				// full, which is tried next and gives the error as
				// before
				step = value_at(0, i, true);
				from_known = step.has_value();
			}
			if (!from_known) step = value_at(q, i);
			TAU_TRY(tref v, std::move(step));
			// A value that holds an open call depends on a value the
			// definitions leave open, which may differ at each index:
			// no repeated state would show a repeat of the values.
			// One that holds none is the same whatever those values
			// are, and the state decides it as before.
			if (tref oc = open_call_in(v))
				return r.with_error(code::type_error,
					"no rule of the "
					"recurrence applies to a call it makes, at "
					"the indexes past its fixed-index rules, and "
					"the value of the call depends on it; the "
					"definitions leave its value open there",
					{{label::value, truncate_for_message(
						TAU_TO_STR(oc))},
					 {label::name, truncate_for_message(
						TAU_TO_STR(form))}});
			if (q == 0) values.push_back(from_known ? nullptr : v);
			TAU_TRY(size_t cls, class_of(q, v));
			classes[q].push_back(cls);
			// A template of a relation that selects its rule by its
			// arguments, at an argument that holds a moving call, that
			// more than one rule rewrites reads its arguments as the rule
			// that brings it in leaves them: its value is not put in
			// for it, the rules rewrite it where it stands.
			if (nests[q] && !order_free[q]) continue;
			tref call = q ? at_index(q, i)
				: build_enumerated_main_step<node>(form, i,
					offset_arity);
			known_values[call] = v;
			known_at[i].push_back(call);
		}
		// a rule reaches back at most max_shift steps
		while (!known_at.empty()
			&& known_at.begin()->first + max_shift + widest < i)
		{
			for (tref c : known_at.begin()->second)
				known_values.erase(c);
			known_at.erase(known_at.begin());
		}
		if (i < compare_from) continue;
		std::vector<size_t> state;
		for (size_t q = 0; q != tmpl.size(); ++q)
			if (!open[q]) for (size_t l = 0; l != depth[q]; ++l)
				state.push_back(classes[q][i - l - first_index[q]]);
		const auto [seen, fresh] = states.emplace(std::move(state), i);
		if (fresh) continue;

		// The state at i is the one at `from`: the values repeat from
		// `from` on, every i - from steps.
		const size_t from = seen->second;
		bool fixed = true;
		for (size_t k = from; k != i; ++k)
			fixed = fixed && classes[0][k - start]
				== classes[0][i - start];
		if (fixed) {
			TAU_TRY(tref before, unfolded_value(i - 1));
			LOG_DEBUG << "Fixed point reached at step " << LOG_VAL(i)
				<< ": " << LOG_FM(before);
			LOG_TRACE << "calculate_fixed_point/result: "
				<< LOG_FM(before);
			return r.with_value(before);
		}
		// Where two classes may be one, the values may repeat from an earlier step
		// on, whose first and last value can be others.
		if ((last || first) && not_told) {
			TAU_TRY(tref now, unfolded_value(i));
			auto er = undecided_rounds(now);
			r.merge(std::move(er));
			return r;
		}
		if (last) {
			TAU_TRY(tref before, unfolded_value(i - 1));
			LOG_DEBUG << "Loop without fixed point at step "
				<< LOG_VAL(i) << ", returning its last value: "
				<< LOG_FM(before);
			return r.with_value(before);
		}
		if (first) {
			TAU_TRY(tref now, unfolded_value(i));
			LOG_DEBUG << "Loop without fixed point at step "
				<< LOG_VAL(i) << ", returning its first value: "
				<< LOG_FM(now);
			return r.with_value(now);
		}
		const std::set<size_t> looped(
			classes[0].begin() + static_cast<std::ptrdiff_t>(from - start),
			classes[0].begin() + static_cast<std::ptrdiff_t>(i - start));
		if (undefined_in_loop(looped)) {
			LOG_DEBUG << "Loop at a call without a definition, the call "
				"is kept: " << LOG_FM(form);
			return r.with_value(form);
		}
		// Where all its values may be equal, the loop may be a fixed point.
		if (std::ranges::none_of(differ[0], [&](const auto& d) {
			return looped.contains(d.first) && looped.contains(d.second); }))
		{
			TAU_TRY(tref now, unfolded_value(i));
			auto er = undecided_rounds(now);
			r.merge(std::move(er));
			return r;
		}
		LOG_DEBUG << "Loop without fixed point at step " << LOG_VAL(i)
			<< ", returning the fallback: " << LOG_FM(fallback);
		return r.with_value(fallback);
	}
	// Unreachable: every exit from the loop above is a return. The loop
	// ends only on a fixed point, a loop, a failure or a limit of the
	// command.
	return r.with_error(code::internal_error,
		"calculate_fixed_point: the enumeration ended without a result");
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

// The clauses of a specification as a run makes its parts of them: the
// statements of the conjunction @p fm, and of each `always` the clauses of its
// body, taken out of a guard that stands around several.
template <NodeType node>
static trefs clauses_of_specification(tref fm) {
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
