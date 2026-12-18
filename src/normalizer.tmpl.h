// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NORMALIZER_TMPL_H__
#define __IDNI__TAU__NORMALIZER_TMPL_H__

#include <cstdlib>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <set>

#include "normalizer.h"
#include "normal_forms.h"
#include "definitions.h"
#include "anti_prenex/anti_prenex.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normalizer"

namespace idni::tau_lang {

/// Cap on recurrence-relation enumeration steps; 0 = unlimited (the default).
/// A recurrence whose normalized steps are all distinct (e.g. one that keeps
/// growing) iterates forever when unlimited, and each iteration runs a full
/// normalization plus up to `previous.size()` equivalence proofs; real
/// recurrences settle in single-digit steps. Set via `--max-enum-steps`,
/// REPL `enumsteps`, or `api::set_max_enum_steps`.
inline size_t max_enum_steps = 0;

/// Cap on the untyped saturation probe `calculate_fixed_point` runs over a
/// residual recurrence reference to tell a type-blocked rule from a
/// legitimately uninterpreted one; 0 = unlimited. A diverging probe (e.g.
/// cross-family type-blocked mutual recursion) never stabilizes, so the
/// default is a finite 10000 rather than unlimited; the effective cap is the
/// smaller of this and a finite `max_enum_steps`. Runtime parameter by
/// policy: set via `--max-probe-steps`, REPL `probesteps`, or
/// `api::set_max_probe_steps`.
inline size_t max_probe_steps = 10000;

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
		if (!hasbc(get_free_vars<node>(body), var, tau::subtree_less))
			return body;
		if (!tau::get(body).child_is(tau::wff_and)) return n;
		trefs dep, indep;
		for (tref c : get_cnf_wff_clauses<node>(body)) {
			if (hasbc(get_free_vars<node>(c), var, tau::subtree_less))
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
			{
				r.error(code::invalid_argument,
					"a quantified variable is free in a "
					"temporal operator of its scope",
					{{label::value, truncate_for_message(
						TAU_TO_STR(q))}});
				return n;
			} else outside.push_back(m);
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

/** @internal @copydoc place_implicit_always @endinternal */
template <NodeType node>
result<tref> place_implicit_always(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "place_implicit_always/fm: " << LOG_FM(fm);
	tref res = fm;
	// An LTL or CTL* operator keeps its own temporal scope.
	if (!has_temp_var<node>(fm) && !tau::get(fm).find_top([](tref n) {
		return is_temporal_quantifier<node>(n)
			&& !tau::get(n).is(tau::wff_always)
			&& !tau::get(n).is(tau::wff_sometimes); }))
	{
		LOG_DEBUG << "No temporal variable: temporal quantifiers dropped";
		res = drop_temporal_wrappers<node>(fm);
	} else if (!tau::get(fm).find_top(is_future_temporal_quantifier<node>)) {
		LOG_DEBUG << "No future operator: the formula holds at every step";
		res = tau::build_wff_always(fm);
	} else {
		// The temporal operators above the visited node.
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
			if (depth || !tau::get(n).is(tau::wff)) return n;
			const bool is_and = is_child<node>(n, tau::wff_and);
			if ((!is_and && !is_child<node>(n, tau::wff_or))
				|| is_spine<node>(n, parent)) return n;
			const typename node::type nt =
				is_and ? tau::wff_and : tau::wff_or;
			trefs ms, temps;
			for (tref m : get_leaves<node>(n, nt))
				(cached_find_top<node>(m, [](tref x) {
					return is_future_temporal_quantifier<node>(x);
				}) ? temps : ms).push_back(m);
			// A chain without a future member is in the part of its
			// parent.
			if (temps.empty()) return n;
			tref placed = n;
			if (!ms.empty()) {
				ms = { tau::build_wff_always(is_and
					? tau::build_wff_and(ms) : tau::build_wff_or(ms)) };
				ms.insert(ms.end(), temps.begin(), temps.end());
				placed = is_and ? tau::build_wff_and(ms)
					: tau::build_wff_or(ms);
			}
			return is_and ? flatten_always_conjuncts<node>(placed)
				: placed;
		};
		res = pre_order<node>(fm).apply(f, enter, up);
		if (r.has_error()) return r;
		LOG_DEBUG << "Each part beside a future operator under always: "
			<< LOG_FM(res);
	}
	LOG_TRACE << "place_implicit_always/res: " << LOG_FM(res);
	return r.with_value(res);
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
	// Widening reads only a bare constant, so complements go into the
	// constants first.
	form = fuse_constants<node>(form);
	// Callers outside normalize_with_temp_simp pass formulas nobody widened
	// (is_tau_impl's arguments, a fixed point step). The pass is
	// idempotent and returns form unchanged when widening is off.
	TAU_TRY(form, pack_widen_arithmetic<node>(form));
#ifdef TAU_CACHE
	using cache_t = subtree_unordered_map<node, tref>;
	static cache_t& cache = tau::template create_cache<cache_t>();
	if (auto it = cache.find(form); it != cache.end()) {
		return r.with_assert_check_value(it->second);
	}
	// Key the memo on the original input: `form` is reassigned below.
	const tref cache_key = form;
#endif // TAU_CACHE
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
/// the chain; `true` when a unit meets its dual, which decides the chain.
/// @p deepest is the deepest lookback of an `always` in the whole formula,
/// @p uniform whether every such `always` has it. In an ∧ chain a dual
/// decides only from a unit at @p deepest; a member is absorbed only when
/// @p uniform or by an `always` unit at @p deepest.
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
				if (!conj
					|| deepest <= get_deepest_lookback<node>(m))
				{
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

/// The ∨ rules: the `sometimes` members of equal lookback merge, an
/// entailing `always` is dropped.
template <NodeType node, typename norm_t>
result<void> simplify_temporal_disjunction(trefs& members, norm_t& norm) {
	using tau = tree<node>;
	result<void> r;
	if (!std::ranges::any_of(members, [](tref m) {
		if (!is_child<node>(m, tau::wff_sometimes)) return false;
		const auto& b = tau::get(tau::trim2(m));
		return b.find_top(is_child<node, tau::wff_always>)
			|| b.find_top(is_child<node, tau::wff_sometimes>); }))
	{
		// F a ∨ F b = F(a ∨ b) when both start at the same step; as
		// with always, nothing merges when a body holds G or F.
		std::vector<int_t> lb;
		lb.reserve(members.size());
		std::map<int_t, trefs> bodies;
		for (tref m : members) {
			const bool st = is_child<node>(m, tau::wff_sometimes);
			lb.push_back(st ? get_deepest_lookback<node>(m) : 0);
			if (st) bodies[lb.back()].push_back(tau::trim2(m));
		}
		std::map<int_t, tref> merged;
		for (const auto& [k, bs] : bodies) if (bs.size() > 1) {
			merged[k] = tau::build_wff_sometimes(
				norm(tau::build_wff_or(bs)));
			LOG_DEBUG << "Sometimes members merged: "
				<< LOG_FM(merged[k]);
		}
		if (!merged.empty()) {
			size_t kept = 0;
			for (size_t i = 0; i < members.size(); ++i) {
				const auto it = is_child<node>(members[i],
					tau::wff_sometimes) ? merged.find(lb[i])
					: merged.end();
				if (it == merged.end()) members[kept++] = members[i];
				else if (it->second) {
					members[kept++] = it->second;
					it->second = nullptr;
				}
			}
			members.resize(kept);
		}
	}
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

/// The rules at the ∧ (@p conj) or ∨ chain @p n: the constant deciding it,
/// else @p n when no member changed, else the chain of the members left.
/// @p norm normalizes a merged body; its errors reach its own report only.
/// @p deepest and @p uniform describe the `always` statements of the whole
/// formula (`drop_equal_and_absorbed_temporal_units`).
template <NodeType node, typename norm_t>
result<tref> simplify_temporal_chain(tref n, bool conj, norm_t& norm,
	int_t deepest, bool uniform)
{
	using tau = tree<node>;
	result<tref> r;
	const tref decided = conj ? tau::_F() : tau::_T();
	const trefs ms = get_leaves<node>(n, conj ? tau::wff_and : tau::wff_or);
	trefs members = ms;
	TAU_TRY(const bool met_dual,
		drop_equal_and_absorbed_temporal_units<node>(members, conj,
			deepest, uniform));
	if (met_dual) return r.with_value(decided);
	if (conj) {
		TAU_TRY(const bool contradicted,
			simplify_temporal_conjunction<node>(members, norm, deepest));
		if (contradicted) return r.with_value(decided);
	} else {
		TAU_TRY_VOID(simplify_temporal_disjunction<node>(members, norm));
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
	// A part beside a future operator holds at every step, as the front
	// end reads it; a definition expanded since can bring that operator.
	// No caller negates a formula before this point.
	TAU_TRY(fm, place_implicit_always<node>(fm));
	LOG_DEBUG << "Implicit always made explicit: " << LOG_FM(fm);
	// Full LTL / CTL* operators manage their own temporal scope, and
	// A/E and wff_semantic_neg are no BDD variables of the rules below
	// (kept in sync with is_temporal_quantifier).
	auto is_ltl_op_node = [](tref n) {
		const auto& t = tree<node>::get(n);
		if (!t.has_child()) return false;
		auto nt = t[0].value.nt;
		return nt == tree<node>::wff_until
		    || nt == tree<node>::wff_release || nt == tree<node>::wff_weak_until
		    || nt == tree<node>::wff_since || nt == tree<node>::wff_trigger
		    || nt == tree<node>::wff_A || nt == tree<node>::wff_E
		    || nt == tree<node>::wff_semantic_neg;
	};
	const bool had_ltl = tau::get(fm).find_top(is_ltl_op_node) != nullptr;
	if (had_ltl) {
		fm = norm(fm);
		if (r.has_error()) return r;
		if (tau::get(fm).find_top(is_ltl_op_node)) {
			LOG_DEBUG << "Formula has LTL or CTL* operators, which keep"
				" their own temporal scope: temporal layer left as is";
			LOG_TRACE << "normalize_temporal_quantifiers/res: "
				<< LOG_FM(fm);
			return r.with_value(fm);
		}
		LOG_DEBUG << "Normalized parts left no LTL or CTL* operator: "
			<< LOG_FM(fm);
	}
	if (!has_temp_var<node>(fm)) {
		LOG_DEBUG << "No temporal variable: one temporal-free part";
		// Placement drops the wrappers only of a formula without LTL
		// or CTL* operators.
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
// casts, min/max and function references (whose bodies are not visible here)
// keep the quantifier, and the closed residue is then reported undecided.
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
		if (tau::get(body).find_top(is_non_boolean)) {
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

// Assumes that the formula passed does not have temporal quantifiers
/// The UNKNOWN message recorded when a normalization passes its
/// `normalize-timeout` budget.
inline std::string normalize_timeout_message() {
	return "UNKNOWN: a normalization passed its time budget "
		"(normalize-timeout, "
		+ std::to_string(anti_prenexing::time_limit_sec)
		+ " s; 0 = unbounded), so no answer is given";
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
	// Widening reads only a bare constant, so complements go into the
	// constants first.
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
	if (auto it = cache.find(fm); it != cache.end()) {
		return r.with_assert_check_value(it->second);
	}
#endif // TAU_CACHE
	tref result;
	std::string cut_off;
	{
		auto sg = r.open("anti_prenex");
		auto pushed = anti_prenexing::anti_prenex<node>(fm);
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
	}
	LOG_DEBUG << "Quantifiers pushed and eliminated: " << LOG_FM(result);
	// NOTE: Do NOT add `tau::reget` here. It strips the explicit bitwidth
	// subtype from BV-typed nodes (io_vars and BV constants), causing
	// get_bv_size assertions downstream.
	// A quantifier left after a cut-off may be one an answer would have
	// removed: the unit of work ends undecided. With none left, another
	// route decided the formula.
	if (!cut_off.empty() && tau::get(result).find_top(
		is_logical_or_functional_quant<node>))
			note_time_budget_exhausted(cut_off);
#ifdef TAU_CACHE
	cache.emplace(fm, result);
	cache.emplace(result, result);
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
std::pair<rr_sig, std::vector<offset_t>> get_ref_info(tref ref) {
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
		break; // consider only first offset for now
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
// wff_weak_until / wff_since / wff_trigger / wff_A / wff_E /
// wff_semantic_neg) are handled by the LTL(ABA) pipeline and bypass the
// safety pipeline entirely, so they are exempt from this check.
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
		    || nt == tau::wff_since || nt == tau::wff_trigger
		    || nt == tau::wff_A || nt == tau::wff_E
		    || nt == tau::wff_semantic_neg;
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
 * @brief Report a formula that `normalize_non_temp` could not decide.
 *
 * The predicates below all normalize a closed formula and read the result as
 * `T` or `F`. That is not guaranteed: a closed bitvector scope the solver cannot
 * settle -- cvc5 answering `unknown`, or a translation failure such as an
 * unresolved `wff_ref` inside bv arithmetic -- comes back with its quantifier
 * intact, and `is_bv_solvable_formula` does not reject it because it inspects
 * only `variable` nodes. Such an input is user-reachable, so the predicates
 * fall back to their negative answer, which is the conservative direction for
 * every current caller
 * (`api::is_valid` reports "not valid", `simplify_temporal_clause` declines to
 * eliminate a part, `find_fixpoint_phi`/`chi` keep unrolling until their step
 * cap) -- and say so loudly instead of silently.
 *
 * A negative answer is not conservative for every public decision: read by
 * `sat` it is F for a satisfiable formula, read by `valid` it is T for a
 * falsifiable one. The result-returning predicates
 * (`is_non_temp_nso_satisfiable`, `is_non_temp_nso_unsat`, `is_nso_impl`)
 * therefore pass `negative_fallback = false` and turn an undecided formula
 * into an UNKNOWN error, the third state of `result<bool>`. Only
 * `are_nso_equivalent`, which stays `bool` and whose callers read "not
 * equivalent" as "keep going", answers negatively.
 *
 * One shape among the undecided ones is not a gap to chase: a temporal
 * operator (`always`, `sometimes`, ...) directly inside a quantifier scope
 * (e.g. `all b (always b != c)`) is undecidable by this project's
 * quantifier-elimination machinery on principle, not by omission --
 * substituting a time-invariant constant for `b` says nothing about a scope
 * whose truth varies over time, so no case-split on `b` alone can ever
 * settle it (see `complete_quantifier_elimination`'s doc comment, and
 * the pinned `UndecidableNormalizationFallback` / `wff_normalization`
 * tests). That shape is reported at `LOG_WARNING`, not `LOG_ERROR`, so it
 * does not read as a regression; every other undecided shape keeps
 * `LOG_ERROR` so a real one still surfaces loudly.
 * @tparam node Tree node type.
 * @param who Name of the calling predicate, for the log line.
 * @param normalized The normalized formula to check.
 * @param negative_fallback `true` (default) logs the negative answer the
 * caller will give; `false` logs at debug level only, for a caller that
 * reports UNKNOWN in its result instead.
 * @return `true` if the formula was decided (`T`, `F`, or a constraint);
 * `false` otherwise, after the log line described above.
 * @endinternal
 */
template <NodeType node>
bool check_decided(const char* who, tref normalized,
	bool negative_fallback = true)
{
	using tau = tree<node>;
	const auto& t = tau::get(normalized);
	if (t.equals_T() || t.equals_F()
		|| t.find_top(is<node, tau::constraint>)) return true;
	// The caller carries the diagnostic in its report.
	if (!negative_fallback) {
		LOG_DEBUG << "Normalization could not decide " << LOG_FM(normalized)
			<< ", " << who << " reports UNKNOWN";
		return false;
	}
	// A quantifier whose scope still holds a temporal operator.
	auto is_temporal_under_quantifier = [](tref m) {
		return is_child_quantifier<node>(m)
			&& tree<node>::get(tree<node>::get(m)[0].second())
				.find_top(is_temporal_quantifier<node>);
	};
	if (t.find_top(is_temporal_under_quantifier)) {
		LOG_WARNING << who << ": normalization could not decide "
			<< LOG_FM(normalized) << "; answering negatively. This is a "
			"conservative fallback, not a proof -- a temporal operator "
			"directly inside a quantifier scope is undecidable by "
			"this pipeline.";
		return false;
	}
	LOG_ERROR << who << ": normalization could not decide "
		<< LOG_FM(normalized) << "; answering negatively. This is a "
		"conservative fallback, not a proof.";
	return false;
}

// The error of a predicate whose normalization left the formula undecided,
// with the "UNKNOWN:" prefix of the other no-verdict errors (messages::unknown_*).
template <NodeType node>
std::string undecided_message(const char* what, tref normalized) {
	std::stringstream ss;
	ss << "UNKNOWN: normalization could not decide "
		<< tree<node>::get(normalized).to_str() << "; " << what
		<< " could not be decided";
	return ss.str();
}

// Shape-gated shortcut for is_non_temp_nso_satisfiable: a conjunction of
// comparisons each equating/dis-equating one free `capture` variable to its
// algebra's own zero. Existential closure distributes over such a
// conjunction, so it is unsatisfiable only if some capture carries both
// `=0` and `!=0`; any other shape returns nullopt (bail to the general path).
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
		tref var = fv[0];
		tref lhs = t[0].first(), rhs = t[0].second();
		bool var_is_lhs = tau::subtree_equals(lhs, var);
		bool var_is_rhs = tau::subtree_equals(rhs, var);
		if (var_is_lhs == var_is_rhs) return false; // not a bare-var compare
		tref other = var_is_lhs ? rhs : lhs;
		if (!tau::subtree_equals(other, tau::_0(find_ba_type<node>(f))))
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

	tref nn = n;
	const trefs& vars = fm.get_free_vars();
	nn = tau::build_wff_ex_many(vars, nn);
	TAU_TRY_OR(tref normalized, normalize_non_temp<node>(nn),
		code::internal_error, "non-temporal normalization failed");

	LOG_DEBUG << "Existential closure normalized to: " << LOG_FM(normalized);

	if (!check_decided<node>("is_non_temp_nso_satisfiable", normalized,
		false))
		return r.with_error(code::solver_error,
			undecided_message<node>("satisfiability", normalized));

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
	tref nn = n;
	const trefs& vars = get_free_vars<node>(nn);
	nn = tau::build_wff_ex_many(vars, nn);
	TAU_TRY_OR(tref normalized, normalize_non_temp<node>(nn),
		code::internal_error, "non-temporal normalization failed");
	LOG_DEBUG << "Existential closure normalized to: " << LOG_FM(normalized);
	if (!check_decided<node>("is_non_temp_nso_unsat", normalized, false))
		return r.with_error(code::solver_error,
			undecided_message<node>("unsatisfiability", normalized));
	LOG_TRACE << "is_non_temp_nso_unsat/result: "
		<< LOG_VAL(tau::get(normalized).equals_F());
	return r.with_assert_check_value(tau::get(normalized).equals_F());
}

// Defined with is_nso_impl below.
template <NodeType node>
result<bool> nso_impl(tref n1, tref n2, const char* who,
	bool negative_fallback);

// Stays bool: called directly (not as result<T>) by the splitter and by many
// tests; a normalization failure here degrades to the conservative "not
// equivalent" answer instead of propagating.
/** @internal @copydoc are_nso_equivalent @endinternal */
template <NodeType node>
bool are_nso_equivalent(tref n1, tref n2) {
	using tau = tree<node>;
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
		return true;
	}

	// equivalence of references
	tref r1opt = get_ref<node>(n1), r2opt = get_ref<node>(n2);
	if (r1opt != nullptr && r2opt != nullptr) { // both are refs
		// Equal calls are equal trees: the signature and the first
		// offset alone would make p(x) equivalent to p(y).
		bool equiv = tau::get(r1opt) == tau::get(r2opt);
		LOG_DEBUG << "Both formulas are references, equivalent iff equal: "
			<< LOG_VAL(equiv);
		return equiv;
	}
	else if (r1opt != nullptr || r2opt != nullptr) { // one is a ref
		LOG_DEBUG << "Not equivalent: only one formula is a reference";
		return false;
	}

	// Each direction is decided per connected component, as is_nso_impl
	// decides it.
	// An implication that cannot be decided is answered negatively; the
	// report of the failure waits for the next boundary.
	auto implies = [](tref a, tref b) {
		auto holds = nso_impl<node>(a, b, "are_nso_equivalent", true);
		if (!holds.has_value()) {
			report rep = std::move(holds).report();
			rep.error(code::solver_error, "are_nso_equivalent: the "
				"implication could not be decided; answering negatively",
				{{label::value, truncate_for_message(
					TAU_TO_STR(tau::build_wff_imply(a, b)))}});
			note_pending_report(std::move(rep));
			return false;
		}
		return holds.value();
	};
	if (!implies(n1, n2)) {
		LOG_DEBUG << "Not equivalent: the first formula does not imply "
			"the second";
		return false;
	}
	const bool res = implies(n2, n1);
	LOG_DEBUG << "Both implications decided, equivalent: " << LOG_VAL(res);
	LOG_TRACE << "are_nso_equivalent/res: " << LOG_VAL(res);
	return res;
}

/**
 * @internal
 * @brief Returns `true` if @p n is logically equivalent to any formula in @p previous.
 *
 *  Equivalence is checked via `are_nso_equivalent`.
 * @tparam node Tree node type.
 * @param n The formula to test.
 * @param previous The list of candidate formulas to compare against.
 * @return `true` if @p n is equivalent to at least one formula in @p previous.
 *
 * @par Example
 * @code{.cpp}
 * tref n = get_nso_rr("x = 0.").value().main->get();
 * trefs previous {
 *     get_nso_rr("y = 0.").value().main->get(),
 *     get_nso_rr("!(x != 0).").value().main->get()
 * };
 * CHECK( is_nso_equivalent_to_any_of<node_t>(n, previous) ); // matches !(x!=0)
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool is_nso_equivalent_to_any_of(tref n, trefs& previous) {
	return std::any_of(previous.begin(), previous.end(), [n] (tref& p) {
			return are_nso_equivalent<node>(n, p);
		});
}

// Decides n1 -> n2 as is_nso_impl does. With `negative_fallback`, as in
// check_decided, an implication normalization leaves undecided answers
// false after the log line of check_decided naming `who`; without it, it
// is an UNKNOWN error. A true answer is decided either way.
template <NodeType node>
result<bool> nso_impl(tref n1, tref n2, const char* who,
	bool negative_fallback)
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
	// variables and normalizing. nullopt only on a hard normalization
	// failure, which is already merged onto `r` by the time it returns.
	auto closed_impl_holds = [&](tref f, tref g) -> std::optional<bool> {
		tref imp = tau::build_wff_imply(f, g);
		const trefs& vars = get_free_vars<node>(imp);
		imp = tau::build_wff_all_many(vars, imp);
		LOG_DEBUG << "Closed implication to decide: " << LOG_FM(imp);
		auto nres = r.take_or_error(normalize_non_temp<node>(imp),
			code::internal_error, "implication normalization failed");
		if (!nres) return std::nullopt;
		if (!check_decided<node>(who, *nres, negative_fallback)) {
			if (negative_fallback) return false;
			r.error(code::solver_error,
				undecided_message<node>("implication", *nres));
			return std::nullopt;
		}
		return tau::get(*nres).equals_T();
	};

	// GitHub #82: decide the implication per connected component rather
	// than closing the whole `n1 -> n2` over every free variable in one
	// piece. `find_fixpoint_phi`'s iterates are top-level conjunctions
	// whose atoms fall into many variable-disjoint components (one per
	// accumulated clause), and one monolithic normalization of them is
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
	const std::vector<trefs> groups =
		group_by_shared_vars<node>(both, all_vars);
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
	return nso_impl<node>(n1, n2, "is_nso_impl", false);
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
 * @return `true` if @p n1 and @p n2 are semantically equal.
 *
 * @par Example
 * @code{.cpp}
 * auto pbf = parse_bf();
 * tref n1 = tau::get("X", pbf);
 * tref n2 = tau::get("X & X", pbf);  // idempotent AND: X&X == X
 * CHECK( are_bf_equal<node_t>(n1, n2) );
 * @endcode
 * @endinternal
 */
// Stays bool: called directly by many pre-existing tests; a normalization
// failure degrades to the conservative "not equal" answer instead of
// propagating.
template <NodeType node>
bool are_bf_equal(tref n1, tref n2) {
	using tau = tree<node>;
	using tt = tau::traverser;

	LOG_TRACE << "are_bf_equal/n1: " << LOG_FM(n1);
	LOG_TRACE << "are_bf_equal/n2: " << LOG_FM(n2);
	const auto& t1 = tau::get(n1);
	const auto& t2 = tau::get(n2);
	DBG(assert(t1.is(tau::bf)));
	DBG(assert(t2.is(tau::bf)));

	if (t1 == t2) {
		LOG_DEBUG << "Equal: the Boolean functions are identical";
		return true;
	}

	tref bf_equal_fm = tau::build_bf_eq_0(tau::build_bf_xor(n1, n2));
	const trefs& vars = get_free_vars<node>(bf_equal_fm);
	bf_equal_fm = tau::build_wff_all_many(vars, bf_equal_fm);
	LOG_DEBUG << "Equality to decide: " << LOG_FM(bf_equal_fm);

	auto normalized = normalize_non_temp<node>(bf_equal_fm);
	// an equality that does not normalize is answered negatively; the
	// report of the failure waits for the next boundary
	if (!normalized.has_value()) {
		report rep = std::move(normalized).report();
		rep.error(code::solver_error, "are_bf_equal: the equality could "
			"not be normalized; answering negatively",
			{{label::value, truncate_for_message(TAU_TO_STR(bf_equal_fm))}});
		note_pending_report(std::move(rep));
		return false;
	}
	LOG_DEBUG << "Equality normalized to: " << LOG_FM(normalized.value());

	auto check = tt(normalized.value()) | tau::wff_t;
	LOG_TRACE << "are_bf_equal/result: " << LOG_VAL(check.has_value());
	return check.has_value();
}

/**
 * @internal
 * @brief Returns `true` if Boolean function @p n is equal to any formula in @p previous.
 *
 *  Equality is checked via `are_bf_equal`.
 * @tparam node Tree node type.
 * @param n The Boolean function to test.
 * @param previous The list of candidate Boolean functions to compare against.
 * @return `true` if @p n equals at least one formula in @p previous.
 *
 * @par Example
 * @code{.cpp}
 * auto pbf = parse_bf();
 * tref n1 = tau::get("X", pbf);
 * tref n2 = tau::get("X & X", pbf);
 * tref n3 = tau::get("Y", pbf);
 * trefs previous { n3, n2 };
 * CHECK( is_bf_same_to_any_of<node_t>(n1, previous) ); // matches n2 (X&X == X)
 * @endcode
 * @endinternal
 */
template <NodeType node>
bool is_bf_same_to_any_of(tref n, trefs& previous) {
	return std::any_of(previous.begin(), previous.end(), [n](tref p) {
		return are_bf_equal<node>(n, p);
	});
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
		const auto& defs = definitions<node>::instance().get_sym_defs();
		spec_with_defs.rec_relations.insert(spec_with_defs.rec_relations.end(),
		       defs.begin(), defs.end());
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
 *  revisits a state at all. The first needs a revisit check, the second a pass
 *  cap. Both mean the formula has no normal form, so neither may return the
 *  formula reached so far -- a half-expanded term is indistinguishable from a
 *  real result to every caller.
 * @tparam node Tree node type.
 * @param fm Formula whose references are to be expanded.
 * @param pre Simplification applied before each unfolding.
 * @param post Simplification applied after an unfolding that changed @p fm.
 * @return The expanded formula, or an error report if the expansion never
 * settles.
 * @endinternal
 */
template <NodeType node>
result<tref> expand_defs_until_settled(tref fm, auto&& pre, auto&& post) {
	using tau = tree<node>;
	result<tref> r;
	auto oscillates = [&r, &fm]() {
		return r.with_error(code::solver_error,
			"definition expansion oscillates without "
			"reaching a normal form; the definitions in use "
			"are most likely non-terminating for this "
			"argument",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
	};
	// Pass cap: the global max_def_passes, 0 = unlimited (see its doc).
	LOG_TRACE << "expand_defs_until_settled/fm: " << LOG_FM(fm);
	std::unordered_set<tref> visited;
	for (size_t pass = 0; !max_def_passes || pass != max_def_passes;
		++pass) {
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
		if (!visited.insert(fm).second) return oscillates();
	}
	return r.with_error(code::solver_error, def_passes_message,
		{{label::limit, max_def_passes},
		 {label::value, truncate_for_message(TAU_TO_STR(fm))}});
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
				const int_t li = lookback(parts[i]);
				const int_t lj = lookback(parts[j]);
				if (lj <= li && impl(repr(parts[i]), repr(parts[j])))
					parts[j] = tau::_T();
				else if (li <= lj
					&& impl(repr(parts[j]), repr(parts[i])))
					parts[i] = tau::_T();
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
template <NodeType node>
static void collect_top_and_conjuncts(tref fm, trefs& out) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (t.has_child() && t[0].value.nt == tau::wff_and) {
		collect_top_and_conjuncts<node>(t[0].first(), out);
		collect_top_and_conjuncts<node>(t[0].second(), out);
	} else {
		out.push_back(fm);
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
	// Widening reads only a bare constant, so complements go into the
	// constants first.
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
	// A full-LTL or CTL* operator is left untouched above, so a negation
	// over it is still in place: expression_paths would fork below that
	// negation and turn
	// !(X || Y) into !X || !Y. The LTL pipeline owns such a formula and
	// pushes its negations itself.
	if (tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		if (!t.has_child()) return false;
		const auto nt = t[0].value.nt;
		return nt == tau::wff_until || nt == tau::wff_release
			|| nt == tau::wff_weak_until || nt == tau::wff_since
			|| nt == tau::wff_trigger || nt == tau::wff_A
			|| nt == tau::wff_E || nt == tau::wff_semantic_neg; }))
	{
		LOG_DEBUG << "Full LTL or CTL* operator present, the temporal "
			"layer is left to the LTL pipeline";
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
 *  offsets, that no rule's head contains a shift offset, and that an
 *  integer-indexed rule neither depends on a relative offset nor on a future
 *  state. Only the first offset of each reference is examined.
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
result<bool> is_valid(const rr<node>& nso_rr) {
	using tau = tree<node>;
	result<bool> r;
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
			"the main formula contains a relative offset",
			{{label::value,
				truncate_for_message(TAU_TO_STR(main_offsets))}});
	}
	for (size_t ri = 0; ri != nso_rr.rec_relations.size(); ++ri) {
		const auto& rel = nso_rr.rec_relations[ri];
		auto left = get_ref_info<node>(get_ref<node>(rel.first->get()));
		for (const auto& [ot, _] : left.second)
			if (ot == tau::shift) {
				return r.with_error(code::type_error,
					"a recurrence relation head contains an "
					"offset shift",
					{{label::value, truncate_for_message(
						TAU_TO_STR(rel.first->get()))}});
			}
		if (left.second.size() == 0) continue; // no offsets
		// take only first offset for consideration
		offset_t ho = left.second.front();
		for (tref ref : tau::get(rel.second)
			.select_all(is<node, tau::ref>))
		{
			auto right = get_ref_info<node>(ref);
			if (right.second.size() == 0) continue; // no offsets
			auto& bo = right.second.front();
			if (ho.first == tau::integer) {
				if (bo.first == tau::capture) {
					return r.with_error(code::type_error,
						"a recurrence relation with a fixed "
						"offset depends on a relative offset",
						{{label::value, truncate_for_message(
							TAU_TO_STR(rel.second->get()))}});
				}
				if (bo.first == tau::integer
					&& ho.second < bo.second)
				{
					return r.with_error(code::type_error,
						"a recurrence relation depends on a "
						"future state",
						{{label::value, truncate_for_message(
							TAU_TO_STR(rel.second->get()))}});
				}
			}
		}
	}
	LOG_DEBUG << "Recurrence relation is valid: every relative offset is "
		"bound, no head shifts, no fixed offset depends on a relative or "
		"future one";
	return r.with_value(true);
}

/**
 * @internal
 * @brief Checks that a recurrence relation is well-founded.
 *
 *  Requires at least one relative (capture-offset) rule and verifies that the
 *  dependency graph among rule signatures is acyclic, where a rule's head
 *  depends on a body reference carrying the same first offset.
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
	std::unordered_map<rr_sig, std::set<rr_sig>> graph;
	std::unordered_map<rr_sig, bool> visited, visiting;
	std::function<bool(rr_sig)> is_cyclic = [&](const rr_sig& sig) {
		if (visiting[sig]) return true;
		if (visited[sig]) return false;
		visiting[sig] = true;
		for (const auto& neighbor : graph[sig])
			if (is_cyclic(neighbor)) return true;
		visiting[sig] = false;
		visited[sig]  = true;
		return false;
	};
	bool has_relative_rule = false;
	for (size_t ri = 0; ri != nso_rr.rec_relations.size(); ++ri) {
		const auto& r = nso_rr.rec_relations[ri];
		auto left = get_ref_info<node>(get_ref<node>(r.first->get()));
		for (const auto& [ot, _] : left.second)
			if (ot == tau::capture)
				has_relative_rule = true;
		if (left.second.size() == 0) continue; // no offsets
		// take only first offset for consideration
		offset_t ho = left.second.front();
		for (const auto& ref : tau::get(r.second).select_all(
			is<node, tau::ref>))
		{
			auto right = get_ref_info<node>(ref);
			if (right.second.size() == 0) continue; // no offsets
			auto& bo = right.second.front();
			if (ho == bo) graph[left.first].insert(right.first);
		}
		visited[left.first]  = false;
		visiting[left.first] = false;
	}
	if (!has_relative_rule) {
		LOG_DEBUG << "Recurrence relation is not well founded: it has only "
			"initial conditions";
		if (why) *why = "the recurrence relation has no rules other "
			"than initial conditions";
		return false;
	}
	for (const auto& [left, _] : graph)
		if (!visited[left] && is_cyclic(left)) {
			LOG_DEBUG << "Recurrence relation is not well founded: its "
				"dependency graph is cyclic";
			if (why) *why = "the recurrence relation is cyclic";
			return false;
		}
	LOG_DEBUG << "Recurrence relation is well founded: it has a relative "
		"rule and an acyclic dependency graph";
	return true;
}

/**
 * @internal
 * @brief Iterates the recurrence relation to find a fixed point starting from `max_lookback`.
 *
 *  Applies all rules at each step until the result stabilizes (fixed point) or
 *  a loop is detected. Bounded by `max_enum_steps`; the untyped probe that
 *  tells a type-blocked residual reference from an uninterpreted one is
 *  bounded by `max_probe_steps`.
 * @tparam node Tree node type.
 * @param nso_rr The recurrence relation driving the iteration.
 * @param form The main formula template to enumerate.
 * @param nt The non-terminal type (e.g. `wff` or `bf`) determining normalization and equivalence checks.
 * @param offset_arity The number of offsets in the main formula's reference.
 * @param fallback The formula to return when a loop (no fixed point) is
 * detected: a formula of type @p nt, or a `first_sym` / `last_sym` node to
 * return the first or last value of the loop instead.
 * @param call_sig The signature of the call being resolved, when known --
 * narrows the type-mismatch check below to this call's own rules instead of
 * every rule in @p nso_rr. Absent (the default) checks every rule.
 * @return The fixed-point formula; on a loop, @p fallback (or the loop value it
 * selects). An error on any failure: a fallback or rule type mismatch, a
 * relation that is not well-founded, the step cap, a call no rule ever applies
 * to, a residual reference a type mismatch blocks, or a failed normalization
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
result<tref> calculate_fixed_point(const rr<node>& nso_rr,
	tref form, typename node::type nt, size_t offset_arity,
	tref fallback, std::optional<rr_sig> call_sig = {})
{
	using tau = tree<node>;
	result<tref> r;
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

	if (std::string why; !is_well_founded<node>(nso_rr, &why))
		return r.with_error(code::type_error, why,
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});

	// `nt` (the call site's type) must match every rule of this call's
	// signature, not every rule in `nso_rr` -- the latter is the whole
	// reachable definition set, most of which belongs to other calls --
	// or the loop would spin silently until `max_enum_steps`.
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

	trefs previous;
	// Identity index over `previous`, so a repeated value is recognised in O(1)
	// instead of one full normalize_non_temp-based equivalence proof per stored
	// step. It only *pre-empts* the semantic scan below -- normalization is not
	// canonical, so two equivalent steps need not be structurally identical and
	// dropping the semantic check would weaken loop detection.
	subtree_unordered_set<node> seen;
	tref current;

	// Termination cap: the global max_enum_steps, 0 = unlimited (see its
	// doc for why an unlimited run on a growing recurrence never ends).
	size_t steps = 0;

	size_t max_lookback = 0;
	std::vector<size_t> lookbacks;
	for (const auto& rule : nso_rr.rec_relations) {
		size_t lookback = std::max(
			get_max_lookback_in_rr<node>(rule.first->get()),
			get_max_lookback_in_rr<node>(rule.second->get()));
		lookbacks.push_back(lookback);
		max_lookback = std::max(max_lookback, lookback);
	}
	LOG_DEBUG << "Enumeration starts at the maximum lookback of the rules: "
		<< LOG_VAL(max_lookback);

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
	// tref, and the untyped re-saturation probe below need only ever be
	// paid once for it, not once per step.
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
	// The untyped probe's own saturation cap. Stripping types only
	// ENABLES matches (never blocks one the typed loop above already
	// found), so an untyped re-saturation can diverge on a shape the
	// typed loop never reached -- e.g. cross-family type-blocked mutual
	// recursion (`a[n](x:sbf) := b[n](x)` with `b[n](x:tau) := a[n](x)`:
	// each family is internally consistent on its own, so
	// validate_rr_case_types passes both, the typed loop leaves a
	// residual, and the untyped probe would rewrite a->b->a->b... with
	// no fixed point, forever). The cap is the runtime `max_probe_steps`
	// (finite by default, so the guard that exists to turn a hang into a
	// fast error cannot itself hang), tightened by `max_enum_steps` when
	// the caller bounded the enumeration itself; 0 means unlimited for
	// either.
	const size_t unlimited = std::numeric_limits<size_t>::max();
	const size_t probe_cap = std::min(
		max_probe_steps ? max_probe_steps : unlimited,
		max_enum_steps ? max_enum_steps : unlimited);
	subtree_unordered_set<node> legit_uninterpreted;

	// Whether any rule application has ever rewritten an enumerated step.
	// A rule with a capture offset matches every index from its lookback
	// on, and a fixed-offset rule only indices up to max_lookback, so if
	// nothing fired at the first two steps nothing ever will: the call
	// does not reach its definitions at all (typically a kind or type
	// mismatch between the call site and the stored rules), and enumerating
	// bare `name[i](args)` refs would never end.
	bool ever_changed = false;

	for (size_t i = max_lookback; ; i++) {
		++steps;
		if (max_enum_steps && steps > max_enum_steps) {
			return r.with_error(code::solver_error,
				"calculate_fixed_point: no fixed point and no "
				"loop after " + std::to_string(max_enum_steps)
				+ " enumeration steps (max-enum-steps); giving up. "
				"This is a bound on the search, not a proof that no "
				"fixed point exists.",
				{{label::value, truncate_for_message(
					TAU_TO_STR(form))},
				{label::limit, max_enum_steps}});
		}
		current = build_enumerated_main_step<node>(
							form, i, offset_arity);
		bool changed;
		do { // apply rec relation rules and check for cycle dependency
			changed = false;
			for (size_t ri = 0;
				ri != nso_rr.rec_relations.size(); ++ri)
			{
				const auto& rule = nso_rr.rec_relations[ri];
				if (lookbacks[ri] > i) {
					continue; // skip steps depending on future fixed offsets
				}
				auto prev = current;
				current = nso_rr_apply<node>(rule, prev);
				if (tau::get(current) != tau::get(prev)) changed = true,
					ever_changed = true;
			}
		} while (changed);

		if (!ever_changed && i > max_lookback) {
			return r.with_error(code::type_error,
				"calculate_fixed_point: no recurrence rule applies "
				"to the call; it does not match its definitions "
				"(kind or type mismatch between the call site and "
				"the rules); giving up.",
				{{label::value, truncate_for_message(
					TAU_TO_STR(current))}});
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
		// Tell the two apart by re-attempting saturation on an UNTYPED
		// clone of the whole step (using the hoisted untyped rules),
		// via the exact same per-rule application the loop above just
		// used, and see which residual(s) that unblocks: a residual
		// whose own untyped shape is no longer present anywhere in the
		// probe result was rewritten by some rule once its type stopped
		// blocking -- that rule's shape does cover the position and
		// this IS the defect. A residual whose untyped shape is still
		// present unchanged was never going to match here regardless of
		// type -- legitimately left alone (and memoized: trees are
		// hash-consed, so the same shape recurring at a later step is
		// literally the same tref and is skipped without re-probing).
		// Checking every not-yet-cleared residual against the SAME
		// single probe run (rather than probing per residual) is what
		// lets one whole-step probe correctly attribute the error to
		// the specific residual a rule actually unblocks, instead of
		// always blaming whichever residual happens to appear first in
		// document order.
		trefs residuals;
		for (tref rr_ref : tau::get(current).select_all(is<node, tau::ref>)) {
			if (def_families.contains(get_rr_sig<node>(rr_ref))
				&& !legit_uninterpreted.contains(rr_ref))
				residuals.push_back(rr_ref);
		}
		if (!residuals.empty()) {
			tref untyped_current = strip_types(current);
			tref probe = untyped_current;
			bool probe_changed;
			bool probe_exhausted = false;
			size_t probe_steps = 0;
			do {
				probe_changed = false;
				// Deliberately does not re-check lookbacks[ri] > i (the
				// main loop's skip for a fixed-offset rule whose literal
				// offset the enumeration hasn't reached yet): by this
				// point in the outer loop i >= max_lookback always
				// holds, so every rule was already eligible above and
				// stays eligible here.
				for (const auto& ur : untyped_rules) {
					tref pprev = probe;
					probe = nso_rr_apply<node>(ur, probe);
					if (tau::get(probe) != tau::get(pprev))
						probe_changed = true;
				}
				if (probe_changed && ++probe_steps >= probe_cap) {
					// Divergence, not silence: the probe kept finding
					// something to rewrite, so some rule's shape DOES
					// cover this residual -- it was genuinely type-
					// blocked in the typed loop above. Exhausting the
					// cap is therefore itself the "blocked" verdict,
					// same as if the probe had stabilized on a changed
					// result; fall through to attribution below with
					// whatever the probe last produced.
					probe_exhausted = true;
					break;
				}
			} while (probe_changed);
			subtree_unordered_set<node> probe_refs;
			for (tref pr : tau::get(probe).select_all(is<node, tau::ref>))
				probe_refs.insert(pr);
			tref blocked = nullptr;
			for (tref rr_ref : residuals) {
				if (!probe_refs.contains(strip_types(rr_ref))) {
					blocked = rr_ref;
					break;
				}
			}
			// A stabilized probe with every residual's untyped shape
			// still present means none of them was ever going to match
			// (the normal, legitimate case, handled below); an
			// exhausted (diverging) probe never gets to claim that --
			// name whichever residual triggered this probe run.
			if (!blocked && probe_exhausted) blocked = residuals.front();
			if (blocked) {
				return r.with_error(code::type_error,
					"calculate_fixed_point: a reference remains "
					"after every rule was applied to saturation; "
					"one of its cases never matches the call (kind "
					"or type mismatch); giving up.",
					{{label::value, truncate_for_message(
						TAU_TO_STR(blocked))}});
			}
			for (tref rr_ref : residuals) legit_uninterpreted.insert(rr_ref);
			LOG_DEBUG << "Residual references left uninterpreted, no rule "
				"matches them even untyped: " << LOG_VAL(residuals);
		}

		if (nt == tau::wff) {
			TAU_TRY_OR(current, normalize<node>(current),
				code::internal_error, "calculate_fixed_point: "
				"normalization of an enumeration step failed");
		} else {
			TAU_TRY_OR(current, bf_reduced_dnf<node>(current),
				code::internal_error, "calculate_fixed_point: "
				"reduction of an enumeration step failed");
		}
		LOG_DEBUG << "Step " << LOG_VAL(i) << " expanded and normalized: "
			<< LOG_FM(current);

		if (previous.size() && (nt == tau::wff
			? are_nso_equivalent<node>(current, previous.back())
			: are_bf_equal<node>(current, previous.back())))
		{
			LOG_DEBUG << "Fixed point reached at step " << LOG_VAL(i)
				<< ": " << LOG_FM(previous.back());
			LOG_TRACE << "calculate_fixed_point/result: "
				<< LOG_FM(previous.back());
			return r.with_value(previous.back());
		}
		else if (previous.size() > 1 && (seen.contains(current) || (nt == tau::wff
			? is_nso_equivalent_to_any_of<node>(current, previous)
			: is_bf_same_to_any_of<node>(current, previous))))
		{
			if (last) {
				LOG_DEBUG << "Loop without fixed point at step "
					<< LOG_VAL(i) << ", returning its last value: "
					<< LOG_FM(previous.back());
				return r.with_value(previous.back());
			}
			if (first) {
				LOG_DEBUG << "Loop without fixed point at step "
					<< LOG_VAL(i) << ", returning its first value: "
					<< LOG_FM(current);
				return r.with_value(current);
			}
			LOG_DEBUG << "Loop without fixed point at step " << LOG_VAL(i)
				<< ", returning the fallback: " << LOG_FM(fallback);
			return r.with_value(fallback);
		}
		previous.push_back(current);
		seen.insert(current);
	}
	// Unreachable: every exit from the loop above is a return. With
	// `max_enum_steps` 0 (unlimited) the loop ends only on a fixed point, a
	// loop or a failure.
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
	bf = eliminate_functional_quantifiers<node>(bf);
	bf = syntactic_path_simplification<node>(bf);
	TAU_TRY(tref reduced, bf_reduced_dnf<node>(bf));
	LOG_DEBUG << "Reduced DNF of the Boolean function: " << LOG_FM(reduced);
	// Apply present function/predicate definitions
	TAU_TRY(tref expanded, expand_defs_until_settled<node>(reduced,
		[](tref n) -> result<tref> {
			return result<tref>(syntactic_path_simplification<node>(n));
		},
		[](tref n) -> result<tref> {
			return bf_reduced_dnf<node>(
				eliminate_functional_quantifiers<node>(n));
		}));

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
