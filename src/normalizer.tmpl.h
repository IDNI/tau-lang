// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__NORMALIZER_TMPL_H__
#define __IDNI__TAU__NORMALIZER_TMPL_H__

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "normalizer.h"
#include "normal_forms.h"
#include "definitions.h"
#include "ba_reading.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "anti_prenex/anti_prenex.h"
#include "backends/bdds/babdd.h"
#include "heuristics/normalize_arith.h"
#include "overflow_mode.h"
#include "rounding_mode.h"
#include "scoped_value.h"
#include "second_order/so_written.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "normalizer"

namespace idni::tau_lang {

/// `--max-enum-steps` (REPL `enumsteps`, `api::set_max_enum_steps`)
/// is accepted but has no effect. Enumeration can continue indefinitely.
/// A configured time or memory limit can stop it.
inline size_t max_enum_steps = 0;

/// Retired: formerly a cap on the untyped saturation probe of
/// `calculate_fixed_point`. The probe is gone: a residual reference is
/// matched against the untyped rule heads once, which always ends. The option
/// `--max-probe-steps` (REPL `probesteps`, `api::set_max_probe_steps`) is
/// still accepted and has no effect.
inline size_t max_probe_steps = 0;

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

/// Whether @p fm reads a stream or the time, or calls a name without a definition
/// yet, which may read one.
template <NodeType node>
bool may_read_time(tref fm) {
	return has_temp_var<node>(fm) || depends_on_step<node>(fm);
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

// Visit each and/or spine as a whole, stopping at temporal-free parts.
template <NodeType node>
inline bool enter_temporal_part(tref n, tref parent) {
	using tau = tree<node>;
	if (!tau::get(n).is(tau::wff)) return parent && tau::get(parent).is(tau::wff);
	return is_spine<node>(n, parent) || has_temporal_operator<node>(n);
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
	auto f = [&](tref n) {
		return scope_onto_temporal_free_members<node>(r, n);
	};
	auto enter = [&](tref n, tref parent) {
		return !r.has_error() && enter_temporal_part<node>(n, parent);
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
		trefs ch = t.get_children();
		bool changed = false;
		for (tref& c : ch) if (tau::get(c).is(tau::wff) && !has_temporal_operator<node>(c)) {
			const tref before = c;
			c = norm(c);
			changed |= c != before;
		}
		return changed ? tau::get(t.value, ch) : n;
	};
	tref res = has_temporal_operator<node>(fm)
		? pre_order<node>(fm).apply(f, enter, up) : norm(fm);
	if (r.has_error()) return r;
	LOG_TRACE << "normalize_parts/res: " << LOG_FM(res);
	return r.with_value(res);
}

template <NodeType node>
result<tref> normalize_parts(tref fm, asked_for what) {
	return normalize_parts<node>(fm, [what](tref part) {
		return normalize_non_temp_for<node>(part, what); });
}

// Only always and sometimes participate in merging temporal units.
template <NodeType node>
inline bool binary_temporal_operator(size_t nt) {
	using tau = tree<node>;
	return nt == tau::wff_until || nt == tau::wff_release || nt == tau::wff_weak_until
		|| nt == tau::wff_since || nt == tau::wff_trigger;
}

/** @internal @copydoc scope_temporal_layer @endinternal */
template <NodeType node>
result<tref> scope_temporal_layer(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "scope_temporal_layer/fm: " << LOG_FM(fm);
	tref res = fm;
	// An LTL operator keeps its own temporal scope.
	if (!may_read_time<node>(fm) && !tau::get(fm).find_top([](tref n) {
		return binary_temporal_operator<node>(tau::get(n).value.nt); }))
	{
		LOG_DEBUG << "No temporal variable: temporal quantifiers dropped";
		res = drop_temporal_wrappers<node>(fm);
	} else if (!tau::get(fm).find_top(is_temporal_quantifier<node>)) {
		// No temporal operator at all: a formula that reads streams at
		// fixed steps only says the same at every step. One that reads
		// the step outside every temporal operator is refused from the
		// user by every command (check_spec_time); Tau builds such a
		// formula only as the body of a clause, which holds at every step
		// its clause asks. A call beside no such read is read at step 0.
		LOG_DEBUG << "No temporal operator: one clause body";
		if (!tau::get(fm).find_top(is_definition_call<node>)
			|| tau::get(fm).find_top(is<node, tau::constraint>)
			|| zero_reads_relative<node>(fm))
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
		auto up = [&](tref n, tref parent) -> tref {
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
		res = pre_order<node>(fm).apply(f, enter_temporal_part<node>, up);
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
	return temporal_binders<node>::scoped(fm).expanded();
}

template <NodeType node>
result<tref> temporal_binders<node>::expanded() const {
	using tau = tree<node>;
	using namespace quantifiers_over_time_detail;
	result<tref> r;
	if (!finite) return r.with_value(fm);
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
			check_limits();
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
	if (!out || tau::get(out).find_top(is_finite_quantifier_over_time<node>))
		return r.with_assert_check_error(code::internal_error,
			"the expansion of a quantified variable over its values left a "
			"quantifier over time of finitely many values");
	LOG_DEBUG << "Quantifiers over time expanded over the values of their "
		"variables: " << LOG_FM(out);
	return r.with_value(out);
}

#ifdef TAU_CACHE
// Separate instances for the temporal and non-temporal normal forms.
// The same value and any messages go under the widened formula and, when
// the walks were free of effects, under the incoming formula and reading.
template <NodeType node, bool incoming = false>
struct normalization_cache {
	using reading = std::tuple<bool, float_core::rounding, std::vector<size_t>>;
	using key = std::conditional_t<incoming, std::pair<tref, reading>, tref>;
	template <typename V>
	using table = std::conditional_t<incoming,
		std::unordered_map<key, V, subtree_pair_hash<node, reading>,
			subtree_pair_equal<node, reading>>, subtree_unordered_map<node, V>>;
	table<tref>& values = tree<node>::template create_cache<table<tref>>();
	table<report>& reports = tree<node>::template create_cache<table<report>>();

	std::optional<tref> find(const key& fm, report& out) const {
		auto it = values.find(fm);
		if (it == values.end()) return {};
		if (auto msg = reports.find(fm); msg != reports.end()) out.append(msg->second);
		return it->second;
	}

	void keep(const key& fm, tref value, const report& messages) const {
		if (!value || !time_budget_exhausted().empty() || bdd_node_table_exhausted
			|| limits_scope::reached() != limit_kind::none) return;
		if (values.emplace(fm, value).second)
			keep_messages_for_hits(reports, fm, messages);
	}
};
#endif // TAU_CACHE

// Nested calls count towards the outer call, after all its cache writes.
struct normalization_work {
	size_t walks = 0, hits = 0;
	inline static thread_local normalization_work* current = nullptr;
};

template <NodeType node, bool temporal, auto work>
result<tref> normalize_entry(tref fm, asked_for what = {}) {
	auto& counts = normalization_work::current;
	if (rule_counting && !counts) {
		normalization_work total;
		scoped_value counting(counts, &total);
		auto answer = normalize_entry<node, temporal, work>(fm, what);
		if (total.walks) answer.report().count("normalization walks", total.walks);
		if (total.hits) answer.report().count("normalization hits", total.hits);
		return answer;
	}
	result<tref> r;
	if (!fm)
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	LOG_TRACE << (temporal ? "normalize/form: " : "normalize_non_temp/fm: ") << LOG_FM(fm);
#ifdef TAU_CACHE
	static two_sides<normalization_cache<node, true>> incoming;
	const auto key = std::pair{ fm, std::tuple{ tree<node>::use_hooks,
		rounding_mode, pack_widening_reading<node>() } };
	if (auto hit = incoming.find(what, key, r.report())) {
		if (counts) ++counts->hits;
		return r.with_assert_check_value(*hit);
	}
	const auto effects = ba_fold_effects;
	const auto pending = pending_report().nodes().size();
	const auto taint = anti_prenexing::taint_count<node>();
	const auto before = asked_for::departures();
#endif // TAU_CACHE
	if (counts) ++counts->walks;
	// Widening reads a constant as one, so the constants are merged first;
	// a complement whose bits depend on the width waits for the pass.
	fm = fuse_constants<node>(fm);
	TAU_TRY(fm, pack_widen_arithmetic<node>(fm));
	if (!temporal && !fm)
		return r.with_assert_check_error(code::internal_error,
			messages::non_temp_normalization_produced_no_formula);
	DBG(assert(!report_tells_message(r.report()));)
#ifdef TAU_CACHE
	const bool quiet = effects == ba_fold_effects
		&& pending == pending_report().nodes().size()
		&& taint == anti_prenexing::taint_count<node>();
	static two_sides<normalization_cache<node>> widened;
	if (auto hit = widened.find(what, fm, r.report())) {
		if (quiet) incoming.keep(what, before, key, *hit, r.report());
		return r.with_assert_check_value(*hit);
	}
#endif // TAU_CACHE
	auto answer = [&] {
		if constexpr (requires { work(fm, std::move(r), what); })
			return work(fm, std::move(r), what);
		else return work(fm, std::move(r));
	}();
#ifdef TAU_CACHE
	// Another route can decide the formula after a cut-off. Its report
	// still belongs to this budget alone.
	if (answer.has_value() && taint == anti_prenexing::taint_count<node>()
		&& !report_has_attr(answer.report(), label::limit)
		&& !report_has_attr(answer.report(), label::timeout)) {
		widened.keep(what, before, fm, answer.value(), answer.report());
		if (quiet) incoming.keep(what, before, key, answer.value(), answer.report());
	}
#endif // TAU_CACHE
	return answer;
}

template <NodeType node>
result<tref> normalize_widened(tref form, result<tref> r, asked_for what) {
	// A data quantifier whose scope holds a temporal operator goes under
	// the operators its exchanges allow (`all x G φ` is `G all x φ`), where
	// the elimination below reaches it.
	const auto scoped = temporal_binders<node>::scoped(form);
	tref result;
	// A quantifier over time the exchanges leave, whose variable has
	// finitely many values, is its expansion, normalized as a whole: the
	// instances may hold quantifiers the elimination then reaches. The
	// expansion leaves no such quantifier, so this recurses once.
	if (scoped.finite) {
		tref expanded;
		{
			auto sg = r.open("eliminate_quantifiers_over_time");
			TAU_TRY(expanded, eliminate_quantifiers_over_time<node>(scoped.fm));
		}
		TAU_TRY(result, normalize_for<node>(expanded, what));
	} else {
		auto sg = r.open("normalize_temporal_quantifiers");
		TAU_TRY(result, normalize_temporal_quantifiers<node>(scoped.fm, what));
	}
	if (!result) {
		return r.with_assert_check_error(code::internal_error,
			messages::normalization_produced_no_formula);
	}
	LOG_TRACE << "normalize/result: " << LOG_FM(result);
	return r.with_assert_check_value(result);
}

/** @internal @copydoc normalize @endinternal */
template <NodeType node>
result<tref> normalize_for(tref form, asked_for what) {
	return normalize_entry<node, true, normalize_widened<node>>(form, what);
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

// For a ⇒ b, drop F b from F a ∧ F b or G a from G a ∨ G b.
// In both cases the dropped member must read no further back than the survivor.
template <NodeType node, bool conj>
void drop_implied_temporal_members(trefs& members, const std::vector<int_t>& lb) {
	using tau = tree<node>;
	constexpr auto op = conj ? tau::wff_sometimes : tau::wff_always;
	auto live = [&](size_t i) { return members[i] && is_child<node>(members[i], op); };
	for (size_t a = 0; a < members.size(); ++a) {
		if (!live(a)) continue;
		for (size_t b = 0; b < members.size(); ++b) {
			const size_t drop = conj ? b : a, keep = conj ? a : b;
			if (a == b || !live(b) || lb[drop] > lb[keep]) continue;
			if (!anti_prenexing::literal_conjuncts_entail<node>(
				tau::trim2(members[a]), tau::trim2(members[b]))) continue;
			LOG_DEBUG << (conj ? "An entailed sometimes member dropped: "
				: "An entailing always member dropped: ") << LOG_FM(members[drop]);
			members[drop] = nullptr;
			if constexpr (!conj) break;
		}
	}
	std::erase(members, nullptr);
}

/// The ∧ rules: the `always` members merge, a `sometimes` body is simplified
/// under an `always` body of no greater lookback, an entailed `sometimes` is
/// dropped; `true` when a `sometimes` member contradicts the `always` member.
/// An `always` member may start as late as @p deepest, the deepest lookback
/// of an `always` in the whole formula.
template <NodeType node, typename norm_t>
bool simplify_temporal_conjunction(trefs& members, norm_t& norm,
	int_t deepest)
{
	using tau = tree<node>;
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
	for (size_t g = 0; g < members.size(); ++g) {
		if (!members[g] || !is_child<node>(members[g], tau::wff_always)) continue;
		for (size_t f = 0; f < members.size(); ++f) {
			if (!members[f] || !is_child<node>(members[f], tau::wff_sometimes)
				|| std::max(lb[g], deepest) > lb[f]) continue;
			const tref b = under(members[g], members[f]);
			if (tau::get(b).equals_F()) {
				LOG_DEBUG << "A sometimes member contradicts"
					" the always member: " << LOG_FM(members[f]);
				return true;
			}
			if (tau::get(b).equals_T()) {
				LOG_DEBUG << "A sometimes member holds under"
					" the always member: " << LOG_FM(members[f]);
				members[f] = nullptr;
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
	drop_implied_temporal_members<node, true>(members, lb);
	return false;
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
	drop_implied_temporal_members<node, false>(members, lb);
	return r.with_value();
}

/// The rules at the ∧ (@p conj) or ∨ chain @p n: `F` when an ∧ chain is
/// decided, else @p n when no member changed, else the chain of the members
/// left. The members without a temporal operator are one part, whose normal
/// form stands in the place of the first of them.
/// @p norm normalizes that part and a merged body; its errors reach its own
/// report only.
/// @p deepest and @p uniform describe the `always` statements of the whole
/// formula (`drop_equal_and_absorbed_temporal_units`).
template <NodeType node, typename norm_t>
result<tref> simplify_temporal_chain(tref n, bool conj, norm_t& norm,
	int_t deepest, bool uniform)
{
	using tau = tree<node>;
	result<tref> r;
	const trefs ms = get_leaves<node>(n, conj ? tau::wff_and : tau::wff_or);
	trefs members = ms, part, temporal;
	size_t place = 0;
	for (tref m : ms) if (has_temporal_operator<node>(m)) temporal.push_back(m);
		else {
			if (part.empty()) place = temporal.size();
			part.push_back(m);
		}
	if (!part.empty()) {
		const tref p = conj ? tau::build_wff_and(part) : tau::build_wff_or(part);
		if (const tref np = norm(p); np != p) {
			if (conj ? tau::get(np).equals_F() : tau::get(np).equals_T())
				return r.with_value(np);
			temporal.insert(temporal.begin() + static_cast<std::ptrdiff_t>(place), np);
			members = std::move(temporal);
		}
	}
	TAU_TRY(const bool met_dual,
		drop_equal_and_absorbed_temporal_units<node>(members, conj,
			deepest, uniform));
	if (met_dual) return r.with_value(tau::_F());
	if (conj) {
		if (simplify_temporal_conjunction<node>(members, norm, deepest))
			return r.with_value(tau::_F());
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
result<tref> normalize_temporal_quantifiers(tref fm, asked_for what) {
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "normalize_temporal_quantifiers/fm: " << LOG_FM(fm);
	// norm keeps returning a plain tref -- the tree walker below uses its
	// return value as the replacement node -- but merges each parts report
	// into r first, falling back to the argument only afterward; an error
	// it merged ends the function before a value is set.
	auto norm = [&r, what](tref arg) {
		if (!normalize_scopes) return arg;
		return r.merge_take(normalize_parts<node>(arg, what)).value_or(arg);
	};
	// A part without a future operator is read at step 0, as written; a
	// formula with no temporal operator is one clause body.
	TAU_TRY(fm, scope_temporal_layer<node>(fm));
	LOG_DEBUG << "Temporal layer scoped: " << LOG_FM(fm);
	auto is_ltl_op_node = [](tref n) {
		const auto& t = tau::get(n);
		return t.has_child() && binary_temporal_operator<node>(t[0].value.nt);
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
	if (!may_read_time<node>(fm)
		|| !tau::get(fm).find_top(is_temporal_quantifier<node>))
	{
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
		tref nb = norm(b);
		// Time-free, so it holds at no step or at every step.
		if (st && !may_read_time<node>(nb))
			return tau::build_wff_always(nb);
		// F F a is F a, and G G a is G a.
		const auto op = tau::get(n)[0].get_type();
		for (tref in = nb; is_child<node>(in, op); in = tau::trim2(in)) nb = in;
		if (is_child<node>(nb, op)) return nb;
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
	// Compare the deepest and shallowest lookbacks for the conservative
	// uniformity check. The verdict starts at the supplied step, normally 0.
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
		// A chain without one is part of its parent, or the root's one part.
		if (!has_temporal_operator<node>(n)) return parent ? n : norm(n);
		const bool conj = is_child<node>(n, tau::wff_and);
		// A quantifier that stays around time: the parts of its scope.
		if (!conj && !is_child<node>(n, tau::wff_or)) return norm(n);
		if (is_spine<node>(n, parent)) return n;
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
	if (!may_read_time<node>(res)) {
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
	// A quantifier that stays around time can have lost another one below it, whose
	// number it takes, so that one meaning has one text.
	if (res != fm && tau::get(res).find_top(is_child_quantifier<node>))
		res = anti_prenexing::canonicalise_binder_ids<node>(res);
	LOG_TRACE << "normalize_temporal_quantifiers/res: " << LOG_FM(res);
	return r.with_value(res);
}

// Only names already in the input can collide with an increasing suffix.
template <NodeType node>
inline auto unused_names(const char* prefix, std::initializer_list<tref> roots) {
	std::set<std::string> taken;
	for (tref root : roots)
		for (tref v : tree<node>::get(root).select_all(is<node, tree<node>::variable>))
			taken.insert(get_var_name<node>(v));
	return [prefix, taken = std::move(taken), next = size_t{}]() mutable {
		std::string name;
		do name = prefix + std::to_string(++next); while (taken.contains(name));
		return name;
	};
}

// For a Boolean function f, Boole's expansion f(x) = x f(1) | x' f(0) makes
// the join of f over all x (`fex x f`) f(0) | f(1) and the meet (`fall x f`)
// f(0) & f(1). The rewrite is exact only for a Boolean body; arithmetic,
// casts, min/max, calls over x (whose bodies are not visible here) and
// applications of a term with x, as in x(0), that second_order::resolve_values
// cannot write out keep the quantifier. A call that does not hold x is a constant
// for it. Over bitvectors the solver then decides it bit by bit (bv_eval_node);
// a function reference left in the body declines there, and a closed residue
// over one is reported undecided.
// Post-order, so an inner fex/fall is gone before its enclosing one is checked.
/** @internal @copydoc eliminate_functional_quantifiers @endinternal */
template <NodeType node>
tref eliminate_functional_quantifiers(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_functional_quantifier<node>)) return fm;
	auto fresh = unused_names<node>("fq", { fm });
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
	auto holds = [](tref n, tref var) {
		return tau::get(n).find_top([var](tref v) {
			return tau::get(v) == tau::get(var); }) != nullptr;
	};
	// Does the quantifier q bind a variable of a term that its body applies?
	auto applies = [&holds](const tau& q) {
		return tau::get(q.second()).find_top([&](tref m) {
			return second_order::is_application<node>(m) && holds(
				second_order::call_arguments<node>(m).front(), q.first());
		}) != nullptr;
	};
	auto f = [&](tref n) -> tref {
		// what cannot be written out is no error here: the quantifier stays
		if (const auto& t = tau::get(n); t.is(tau::bf) && t.has_child()
			&& is_functional_quantifier<node>(t.first()) && applies(t[0]))
				n = second_order::resolve_values<node>(n).value_or(n);
		const auto& t = tau::get(n);
		if (!t.is(tau::bf) || !t.has_child()) return n;
		const auto& q = t[0];
		const bool ex = q.is(tau::bf_fex);
		if (!ex && !q.is(tau::bf_fall)) return n;
		tref var = q.first(), body = q.second();
		auto keeps = [&](tref m) {
			return is_non_boolean(m)
				&& (!tau::get(m).is(tau::bf_ref) || holds(m, var));
		};
		if (applies(q) || tau::get(body).find_top(keeps)) {
			// Only a name that also occurs free in the formula can be
			// captured; leaving the rest alone keeps the pass idempotent.
			// select_all cannot count it: it visits equal subtrees once,
			// and a free and a bound occurrence of a name are equal.
			std::unordered_set<tref> seen;
			auto occurs_free = [&](auto& self, tref m) -> bool {
				if (!seen.insert(m).second) return false;
				const auto& mt = tau::get(m);
				if (mt == tau::get(var)) return true;
				if (is_functional_quantifier<node>(m)
					&& tau::get(mt.first()) == tau::get(var)) return false;
				for (tref c : mt.children()) if (self(self, c)) return true;
				return false;
			};
			if (!occurs_free(occurs_free, fm)) return n;
			tref nv = tau::build_variable(fresh(), tau::get(var).get_ba_type());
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

/// What @p rep says of a time that ran out in the elimination of a quantifier: the message
/// for `normalize-timeout`, or that of the algebra whose question took too long; else empty.
inline std::string time_limit_message(const report& rep) {
	for (const auto& n : rep.nodes()) {
		if (n.tag != code::warning) continue;
		if (node_attr_value(rep, n, label::limit)) return normalize_timeout_message();
		if (node_attr_value(rep, n, label::timeout)) return std::string(rep.str(n.key));
	}
	return {};
}

template <NodeType node>
result<tref> normalize_non_temp_widened(tref fm, result<tref> r, asked_for what) {
	using tau = tree<node>;
	tref result;
	std::string cut_off;
	{
		auto sg = r.open("anti_prenex");
		// The atoms are widened: from here on they are computed at the
		// width of their types.
		[[maybe_unused]] pack_own_width_scopes<node> own_widths;
		// `x | y = 0` and `x = 0 && y = 0` are one question from here on.
		auto pushed = pack_ask_over_carriers<node>(fm, [what](tref asked) {
			using namespace anti_prenexing;
			return anti_prenex<node>(asked, keep_no_functional<node>,
				configured_time_limit(), what); });
		cut_off = time_limit_message(pushed.report());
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
	LOG_TRACE << "normalize_non_temp/result: " << LOG_FM(result);
	return r.with_assert_check_value(result);
}

/** @internal @copydoc normalize_non_temp @endinternal */
template <NodeType node>
result<tref> normalize_non_temp_for(tref fm, asked_for what) {
	return normalize_entry<node, false, normalize_non_temp_widened<node>>(fm, what);
}

// Given a tref produce a number i such that the uninterpreted constant const_i is
// not present
/** @internal @copydoc get_new_uninterpreted_constant @endinternal */
template <NodeType node>
tref get_new_uninterpreted_constant(tref fm, const std::string& name, size_t type) {
	using tau = tree<node>;
	const std::string prefix = ":" + name;
	int largest = 0;
	for (tref n : tau::get(fm).select_top(is<node, tau::uconst_name>)) {
		const std::string_view text = tau::get(n).get_string();
		if (!text.starts_with(prefix)) continue;
		// A negative suffix cannot raise the floor. An overlong one is ignored.
		if (auto id = parse_whole_integer<int>(text.substr(prefix.size())))
			largest = std::max(largest, *id);
	}
	// Process-wide floor per name family, combined with the per-fm scan
	// above: two calls minting from different formulas can never land on
	// the same numeral.
	static std::mutex mtx;
	static std::map<std::string, size_t> next_by_family;
	size_t id = static_cast<size_t>(largest) + 1;
	{
		std::lock_guard lock(mtx);
		size_t& next = next_by_family[name];
		id = std::max(next, id);
		next = id + 1;
	}
	return tau::build_bf_uconst("", name + std::to_string(id), type);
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
	const auto& fm = tau::get(n);
	if (fm.find_top([](tref x) {
		const auto& t = tau::get(x);
		return t.has_child() && (t[0].value.nt == tau::wff_sometimes
			|| binary_temporal_operator<node>(t[0].value.nt));
	})) return r.with_assert_check_value(true);
	const auto& body = fm.child_is(tau::wff_always) ? fm[0][0] : fm;
	return r.with_assert_check_value(!body.find_top(is<node, tau::wff_always>)
		&& !body.find_top(is<node, tau::wff_sometimes>));
}

// The comparison hooks keep an atom when its decision fails. Recover
// the failure only for a constant still needed after normalization. A
// successful decision is cached by the algebra. An unsupported operation
// may just need a condition on an uninterpreted constant, and a refused
// past has its own pending report. A quantifier left open by the temporal
// decision already has the reason for refusing this very question.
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
		if (zero.has_value()) continue;
		const report& rep = zero.report();
		if (report_has_code(rep, code::unsupported_operation)
			&& std::ranges::none_of(rep.nodes(), [](const auto& n) {
				return n.tag == code::unsupported_operation
					&& is_temporal_binder_refusal(n);
			})) continue;
		(void)r.merge_take(std::move(zero));
		return true;
	}
	return false;
}

/**
 * @internal
 * @brief The answer to a question that `normalize_non_temp` made @p normalized.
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
 * read_unresolved_calls), the report of a constant it needs, and an
 * UNKNOWN otherwise.
 *
 * A time constraint (`[t > 3]`) left in the result is no decision either:
 * the callers read the result as `T` or `F` only, so `sat` would read it as
 * F and `unsat` as "not F" for the same formula. A constraint is resolved
 * before a question gets here (evaluated at a time point or turned into a
 * flag stream), so one that survives is a broken contract: an internal
 * error and not an UNKNOWN.
 * @tparam node Tree node type.
 * @param normalized The normalized formula.
 * @param what What is asked, for the error.
 * @return `true` for `T`, `false` for `F`; for anything else the error: an
 * internal one for a time constraint, the report of a failed constant
 * decision when available, otherwise a solver error.
 * @endinternal
 */
template <NodeType node>
result<bool> decision_of(tref normalized, const char* what) {
	result<bool> r;
	const auto& t = tree<node>::get(normalized);
	if (t.equals_T() || t.equals_F()) return r.with_value(t.equals_T());
	LOG_DEBUG << "Normalization could not decide " << LOG_FM(normalized)
		<< ", the " << what << " is undecided";
	if (t.find_top(is<node, tree<node>::constraint>))
		return r.with_error(code::internal_error,
			"a time constraint reached a non-temporal decision "
			"unresolved, in " + t.to_str() + "; " + what
			+ " is not given");
	if (merge_constant_failure<node>(normalized, r))
		return pass_on_no_verdict(r);
	// a refused tau constant is why, when the undecided formula still
	// holds a tau constant: a refusal the user can act on, not an
	// UNKNOWN. A refusal noted for another atom leaves this one UNKNOWN.
	if (holds_tau_value<node>(normalized))
		if (auto refusal = take_nested_tau_refusal_message())
			return r.with_error(code::solver_error, *refusal);
	std::stringstream ss;
	ss << "UNKNOWN: normalization could not decide " << t.to_str() << "; "
		<< what << " could not be decided";
	// a type that knows what to try says so
	if (const std::string hint = pack_undecided_hint<node>(normalized);
		!hint.empty()) ss << ": " << hint;
	return r.with_error(code::solver_error, ss.str());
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
// fresh variable of the type of the term it stands for.
template <NodeType node>
tref existential_closure(tref n) {
	using tau = tree<node>;
	const trefs free_vars = get_free_vars<node>(n);
	trefs vars;
	subtree_map<node, tref> fresh;
	for (tref v : free_vars) {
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
		// a name no source can write
		tref var = tau::build_variable("_" + tau::get(v).get_string(), type);
		fresh.emplace(v, var);
		// typed at one place and not at another, it is one capture
		if (std::ranges::find(vars, var) == vars.end()) vars.push_back(var);
	}
	if (!fresh.empty()) n = rewriter::replace<node>(n, fresh);
	return tau::build_wff_ex_many(vars, n);
}

template <NodeType node>
result<tref> normalize_existential_closure(tref fm) {
	return normalize_non_temp<node>(existential_closure<node>(fm));
}

template <NodeType node>
result<tref> normalize_universal_closure(tref fm) {
	return normalize_non_temp<node>(
		tree<node>::build_wff_all_many(get_free_vars<node>(fm), fm));
}

template <NodeType node, bool sat, bool to_the_end = false>
result<bool> decide_existential_closure(tref n) {
	constexpr auto who = sat ? "is_non_temp_nso_satisfiable" : "is_non_temp_nso_unsat";
	using tau = tree<node>;
	result<bool> r;
	if (!n) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}

	const auto& fm = tau::get(n);
	DBG(assert(!fm.find_top(is<node, tau::wff_always>));)
	DBG(assert(!fm.find_top(is<node, tau::wff_sometimes>));)

	LOG_TRACE << who << "/n: " << LOG_FM(n);
	const auto lean = sat ? lean_capture_conjunction_sat<node>(n) : std::nullopt;
	if (lean && !lean_decide_crosscheck_param) {
		LOG_DEBUG << "Decided by the capture conjunction shortcut, "
			"satisfiable: " << LOG_VAL(*lean);
		return r.with_assert_check_value(*lean);
	}

	TAU_TRY_OR(tref normalized,
		normalize_existential_closure<node>(n),
		code::internal_error, "non-temporal normalization failed");
	LOG_DEBUG << "Existential closure normalized to: " << LOG_FM(normalized);

	// a call left undecided has no definition (refuse_unresolved_calls)
	TAU_TRY(normalized, refuse_unresolved_calls<node>(normalized));
	TAU_TRY(normalized, refuse_value_as_formula<node>(normalized, true));
	if constexpr (to_the_end) {
		TAU_TRY(normalized, decision_loop::decide_rest<node>(normalized));
	}
	TAU_TRY(const bool holds, decision_of<node>(normalized,
		sat ? "satisfiability" : "unsatisfiability"));
	const bool full = holds == sat;
	if (lean && *lean != full) {
		return r.with_error(code::internal_error,
			"the lean capture-conjunction shortcut disagreed with "
			"the full normalization",
			{{label::value, truncate_for_message(fm.to_str())}});
	}
	LOG_TRACE << who << (sat ? "/full: " : "/result: ") << LOG_VAL(full);
	return r.with_assert_check_value(full);
}

/** @internal @copydoc is_non_temp_nso_satisfiable @endinternal */
template <NodeType node>
result<bool> is_non_temp_nso_satisfiable(tref n) {
	return decide_existential_closure<node, true>(n);
}

/** @internal @copydoc is_non_temp_satisfiable_to_the_end @endinternal */
template <NodeType node>
result<bool> is_non_temp_satisfiable_to_the_end(tref n) {
	return decide_existential_closure<node, true, true>(n);
}

/** @internal @copydoc is_non_temp_nso_unsat @endinternal */
template <NodeType node>
result<bool> is_non_temp_nso_unsat(tref n) {
	return decide_existential_closure<node, false>(n);
}

// Defined below.
template <NodeType node>
bool registered_def_rewrites(tref fm);

// The relations of the recurrence whose values calculate_fixed_point
// compares that a rule fixes at some arguments (`g[n](0) := T`, or one
// handing a parameter to such a relation): set while it compares two
// values. Their calls stand for no function the comparison may choose, so
// no meaning of the calls is tried for them (read_unresolved_calls).
inline thread_local const std::set<rr_sig>* fixed_point_patterned = nullptr;

struct fixed_point_patterned_scope : scoped_value<const std::set<rr_sig>*> {
	explicit fixed_point_patterned_scope(const std::set<rr_sig>* p)
		: scoped_value(fixed_point_patterned, p) {}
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
//   no call, when none has a `fallback`, which supplies the value when its
//   relation loops, when no
//   binder gives a call another value at each binding, and when the meaning
//   is free (no fixed_point_patterned relation). Each of its valuations is a
//   meaning, so its "different" is exact. Its "same" is not: a definition can
//   apply an operator or arithmetic to an argument. inexact names why the reading
//   does not settle a question, for the error where nothing else does.
// A call a registered definition rewrites is no unresolved call: then no
// reading is made (has_calls false).
template <NodeType node>
struct unresolved_call_readings {
	bool has_calls = false;
	bool binders = false;
	// some function is called on two different arguments
	bool shared = false;
	tref a_by_call = nullptr, b_by_call = nullptr;
	// Written when it is asked for: its size doubles with every argument.
	std::function<std::pair<tref, tref>()> by_corner;
	const char* inexact = nullptr;
	std::vector<std::pair<tref, tref>> meanings;
};

template <NodeType node>
unresolved_call_readings<node> read_unresolved_calls(tref n1, tref n2)
{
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
		return is_logical_or_functional_quant<node>(n) || is_temporal_quantifier<node>(n);
	};
	cr.binders = tau::get(n1).find_top(binder) || tau::get(n2).find_top(binder);
	auto name = unused_names<node>("rc", { n1, n2 });
	auto fresh = [&](size_t type) { return tau::build_bf_variable(name(), type); };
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
		if (offsets && !has_empty_place<node>(ref)) ci.in_loop = value(ci.constant);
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
			// a function is no argument to read at 0 and 1
			if (tau::get(arg).children_size() == 1
				&& tau::get(arg)[0].is(tau::bf)
				&& !second_order::is_given_function<node>(arg))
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
		cr.inexact = "a definition can apply an operator or arithmetic to an "
			"argument";
		cr.by_corner = [n1, n2, calls, info, name]() mutable {
			std::map<std::pair<tref, std::vector<bool>>, tref> values;
			subtree_map<node, tref> functions;
			for (size_t i = 0; i != calls.size(); ++i)
				functions.emplace(calls[i], anti_prenexing::over_corners<node>(
					anti_prenexing::corners_detail::choices<node>(info[i].args),
					[&](const std::vector<bool>& corner) {
						tref& v = values[{ info[i].constant, corner }];
						if (!v) v = tau::build_bf_variable(name(), info[i].type);
						return v;
					}));
			return std::pair{ rewriter::replace<node>(n1, functions),
				rewriter::replace<node>(n2, functions) };
		};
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
// rule resolves in them, by `same` over the readings above. The same in the
// reading by call (with no binder) is the same. When a function is called on
// two arguments (`g[0](y)` and `g[0](x)`), the two as they stand are also
// asked: the normalizer keeps a call as one letter,
// and "the same" from it holds for every meaning (its
// "different" is not taken: it does not range over the meanings). Different
// in one of the meanings is different, and so is different in the reading by
// corners, where it is made. This one is asked last: the others are no longer
// than the two themselves. What none of these settles is an error naming the two.
template <NodeType node, typename F>
result<bool> same_over_unresolved_calls(tref n1, tref n2,
	const char* what, F&& same)
{
	const auto cr = read_unresolved_calls<node>(n1, n2);
	if (!cr.has_calls) return same(n1, n2);
	result<bool> r;
	// the first question left undecided, the error when nothing settles
	std::optional<result<bool>> undecided;
	auto ask = [&](tref a, tref b) -> std::optional<bool> {
		auto d = same(a, b);
		if (d.has_value()) return d.value();
		if (!undecided) undecided.emplace(std::move(d));
		return std::nullopt;
	};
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
	if (cr.by_corner) {
		const auto [a, b] = cr.by_corner();
		LOG_DEBUG << "Calls read as Boolean functions by their corners: "
			<< LOG_FM(a) << " and " << LOG_FM(b);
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

// Both implication and equivalence compare the bodies of outer always operators.
template <NodeType node>
inline tref comparison_operand(tref n) {
	DBG(auto valid = has_no_boolean_combs_of_models<node>(n);
		assert(valid.has_value() && valid.value());)
	const auto& op = tree<node>::get(n)[0];
	return op.is(tree<node>::wff_always) ? op.first() : n;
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

	n1 = comparison_operand<node>(n1);
	n2 = comparison_operand<node>(n2);
	if (tau::get(n1) == tau::get(n2)) {
		LOG_DEBUG << "Equivalent: the formulas are identical";
		return r.with_value(true);
	}

	// Each direction is decided per connected component, as is_nso_impl
	// decides it. An implication that cannot be decided is the error of
	// the answer, naming the implication.
	auto equivalent = [](tref m1, tref m2) -> result<bool> {
		result<bool> er;
		// the same for every quotient by 0, and not for one choice of it alone
		if (has_division<node>(m1) || has_division<node>(m2)) {
			tref same = tau::build_wff_equiv(m1, m2);
			if (tau::get(same).find_top(is<node, tau::ref>))
				return er.with_error(code::unsupported_operation,
					"a call still has no value beside a divisor that can be 0");
			return decide_divisions<node>(same, [](tref f) {
				return are_nso_equivalent<node>(f, tau::_T()); });
		}
		auto implies = [&er](tref a, tref b) {
			auto holds = er.merge_take(is_nso_impl<node>(a, b));
			if (!holds) er.error(code::solver_error, "the equivalence could "
				"not be decided: an implication between the "
				"formulas stayed undecided",
				{{label::value, truncate_for_message(TAU_TO_STR(
					tau::build_wff_imply(a, b)))}});
			return holds;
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

	TAU_TRY(bool eq, same_over_unresolved_calls<node>(n1, n2,
		"equivalence", equivalent));
	LOG_TRACE << "are_nso_equivalent/res: " << LOG_VAL(eq);
	return r.with_value(eq);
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

// Between consecutive cuts the same comparisons are open, the same time
// constraints hold and the same reads coincide. A fixed read at k meets
// a moving one at t+d only at k-d. Include that step and the one after it.
// At each such t, the end of a finite trace can change a guard only when
// it reaches a step read by that guard. All remaining stream values are
// independent, shared by stream and position across the two conditions.
template <NodeType node>
result<bool> compare_rounds(tref v, tref w, auto compare) {
	using tau = tree<node>;
	result<bool> r;
	if (tau::subtree_equals(v, w)) return r.with_value(true);
	// some callers ask from which step on the answer counts
	auto compare_from = [&compare](int64_t step, tref a, tref b) -> result<bool> {
		if constexpr (requires { compare(a, b, step); }) return compare(a, b, step);
		else return compare(a, b);
	};

	std::set<int64_t> steps{ 0 }, fixed, offsets{ 0 };
	auto cut = [&](int64_t k) {
		if (k >= 0) steps.insert({ k, k + 1 });
	};
	trefs reads, guards, constraints;
	bool back = false;
	for (tref fm : { v, w }) {
		for (tref c : tau::get(fm).select_top(is_child<node, tau::constraint>)) {
			constraints.push_back(c);
			cut(constraint_numeral<node>(tau::get(c).first()));
		}
		for (tref b : tau::get(fm).select_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::bf) && t.child_is(tau::variable)
				&& is_child<node>(t.first(), tau::io_var);
		})) {
			const tref x = tau::get(b).first();
			(get_var_name<node>(x) == ltl_alive_stream ? guards : reads).push_back(b);
			if (is_io_initial<node>(x)) fixed.insert(get_io_time_point<node>(x));
			else {
				const int64_t d = steps_ahead<node>(x);
				offsets.insert(d);
				if (d < 0) {
					back = true;
					steps.insert(-d);
				}
			}
		}
	}
	// A late step realizes every independent assignment. Coincidences at
	// earlier steps only restrict it, unless a boundary can decide an atom.
	if (constraints.empty() && guards.empty() && !back)
		return compare_from(0, strip_weak_marks<node>(v),
			strip_weak_marks<node>(w));
	for (int64_t k : fixed) for (int64_t d : offsets) cut(k - d);

	// Over infinite traces a comparison requiring an absent step is open.
	// Keep it independent of the samples that exist. The start check decides
	// whether the surrounding formula actually needs it. Finite comparisons
	// already carry the guards installed by rules_over_finite.
	for (int64_t step : steps) {
		auto at = [step](tref x) -> int64_t {
			return is_io_initial<node>(x) ? get_io_time_point<node>(x)
				: step + steps_ahead<node>(x);
		};
		subtree_map<node, tref> values;
		for (tref c : constraints) {
			const tref op = tau::get(c).first();
			bool holds = ctn_holds_at<node>(op,
				static_cast<int_t>(std::min(step, last_time_point)));
			if (step > last_time_point && constraint_numeral<node>(op) == last_time_point) {
				const auto& t = tau::get(op)[0];
				holds = t.is(tau::ctn_neq) || (t[0].is(tau::num)
					? t.is(tau::ctn_lt) || t.is(tau::ctn_lteq)
					: t.is(tau::ctn_gt) || t.is(tau::ctn_gteq));
			}
			values.emplace(c, holds ? tau::_T() : tau::_F());
		}
		if (back && !ltl_finite_reading()) for (tref fm : { v, w })
			for (tref atom : tau::get(fm).select_top(is_read_comparison<node>)) {
				if (values.contains(atom)) continue;
				bool weak = false;
				for (tref x : tau::get(atom).select_top(is_child<node, tau::io_var>)) {
					if (at(x) >= 0) continue;
					if (is_weak_read<node>(x)) { weak = true; continue; }
					const size_t type = tau::get(x).get_ba_type();
					values.emplace(atom, tau::build_bf_eq_0(build_bf_variable<node>(type)));
					break;
				}
				if (weak) values.emplace(atom, tau::_T());
			}
		std::map<std::pair<std::string, int64_t>, tref> samples;
		for (tref b : reads) {
			const tref x = tau::get(b).first();
			tref& sample = samples[{ get_var_name<node>(x), at(x) }];
			if (!sample) sample = build_variable<node>(tau::get(x).get_ba_type());
			values.emplace(x, sample);
		}
		std::set<int64_t> ends{ step };
		for (tref b : guards) if (const auto k = at(tau::get(b).first()); k > step)
			ends.insert(k);
		for (int64_t end : ends) {
			check_limits();
			for (tref b : guards) {
				const tref x = tau::get(b).first();
				const size_t type = tau::get(x).get_ba_type();
				values[b] = at(x) <= end ? build_bf_t_type<node>(type)
					: build_bf_f_type<node>(type);
			}
			TAU_TRY(const bool same, compare_from(step,
				rewriter::replace<node>(v, values), rewriter::replace<node>(w, values)));
			if (!same) return r.with_value(false);
		}
	}
	return r.with_value(true);
}

template <NodeType node>
result<bool> are_rounds_equal(tref v, tref w) {
	return compare_rounds<node>(v, w, are_nso_equivalent<node>);
}

// Whether @p same holds for one of @p previous. A question left open is the answer
// only where no other one is answered yes.
inline result<bool> holds_for_any_of(const trefs& previous, const auto& same) {
	result<bool> r;
	std::optional<result<bool>> undecided;
	for (tref p : previous) {
		auto eq = same(p);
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
	return holds_for_any_of(previous,
		[n](tref p) { return are_nso_equivalent<node>(n, p); });
}

/** @internal @copydoc is_nso_impl @endinternal */
template <NodeType node>
result<bool> is_nso_impl(tref n1, tref n2) {
	using tau = tree<node>;
	result<bool> r;
	LOG_TRACE << "is_nso_impl/n1: " << LOG_FM(n1);
	LOG_TRACE << "is_nso_impl/n2: " << LOG_FM(n2);
	if (!n1 || !n2) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}

	n1 = comparison_operand<node>(n1);
	n2 = comparison_operand<node>(n2);
	if (tau::get(n1) == tau::get(n2)) {
		LOG_DEBUG << "Implication holds: the formulas are identical";
		return r.with_assert_check_value(true);
	}

	// Decides `all vars (f -> g)` by closing over f's and g's free
	// variables, the uninterpreted constants among them, and normalizing
	// (normalize_universal_closure): an implication that holds only for
	// some values of a constant does not hold. nullopt with the cause
	// merged onto `r` when it is not decided.
	auto closed_impl_holds = [&](tref f, tref g) -> std::optional<bool> {
		tref imp = tau::build_wff_imply(f, g);
		LOG_DEBUG << "Implication to decide closed: " << LOG_FM(imp);
		auto nres = r.take_or_error(normalize_universal_closure<node>(imp),
			code::internal_error, "implication normalization failed");
		// a call left undecided has no definition (refuse_unresolved_calls)
		if (nres) nres = r.merge_take(refuse_unresolved_calls<node>(*nres));
		if (!nres) return std::nullopt;
		return r.merge_take(decision_of<node>(*nres, "implication"));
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
	LOG_DEBUG << "Implication decided per connected component (GitHub #82), "
		"components: " << LOG_VAL(groups.size());
	std::vector<trefs> group_ante(groups.size()), group_cons(groups.size());
	for (size_t gi = 0; gi < groups.size(); ++gi)
		for (tref c : groups[gi])
			(cons_set.contains(c) ? group_cons : group_ante)[gi]
				.push_back(c);
	for (size_t gi = 0; gi < groups.size(); ++gi) {
		if (group_cons[gi].empty()) continue;
		auto implied = closed_impl_holds(tau::build_wff_and(group_ante[gi]),
			tau::build_wff_and(group_cons[gi]));
		if (!implied) {
			DBG(assert(r.is_well_formed());)
			return r;
		}
		if (*implied) continue;
		// Not implied within its component: the implication still
		// holds if some other component's antecedent is unsatisfiable.
		for (size_t gj = 0; gj < groups.size(); ++gj) {
			if (gj == gi || group_ante[gj].empty()) continue;
			auto unsat = closed_impl_holds(tau::build_wff_and(group_ante[gj]), tau::_F());
			if (!unsat) {
				DBG(assert(r.is_well_formed());)
				return r;
			}
			if (!*unsat) continue;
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
		result<bool> r;
		// not `a ^ b = 0`: points of an order (qlt) have no xor, and that
		// x + {1} and x + {2} differ is seen by the arithmetic of `=` alone
		tref bf_equal_fm = tau::build_bf_eq(a, b);
		LOG_DEBUG << "Equality to decide closed: " << LOG_FM(bf_equal_fm);

		auto normalized = r.merge_take(
			normalize_universal_closure<node>(bf_equal_fm));
		if (!normalized) return r.with_error(code::solver_error,
			"the equality of two Boolean functions could not be "
			"normalized", {{label::value,
				truncate_for_message(TAU_TO_STR(bf_equal_fm))}});
		LOG_DEBUG << "Equality normalized to: " << LOG_FM(*normalized);
		TAU_TRY(bool eq, decision_of<node>(*normalized, "equality"));
		return r.with_value(eq);
	};

	TAU_TRY(bool eq, same_over_unresolved_calls<node>(n1, n2, "equality", equal));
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
	return holds_for_any_of(previous,
		[n](tref p) { return are_bf_equal<node>(n, p); });
}

// The comparison a user would write, `a = b && c = d`, and whether it
// covers every pair. An uninterpreted constant and a stream stand for any value, as a
// variable does. A call that no definition applies to leaves it open, since a
// definition given later may still give it a value. So does an operator between
// algebras, which is put in its values only once every call is written out
// (second_order::eliminate_operators), and a constant that waits for its type, since
// the type tells which value its text is. A pair with one is left out of the question,
// and the others can then say no and not yes.
template <NodeType node>
std::pair<tref, bool> argument_guard(const std::vector<std::pair<tref, tref>>& pairs)
{
	using tau = tree<node>;
	auto opaque = [](tref n) {
		return is_definition_call<node>(n)
			|| second_order::is_step_call<node>(n)
			|| is_unread_tau_constant<node>(n);
	};
	bool all = true; // whether every pair is in the question
	tref same = tau::_T();
	for (const auto& [a, b] : pairs) {
		if (tau::subtree_equals(a, b)) continue;
		if (tau::get(a).find_top(opaque) || tau::get(b).find_top(opaque))
			all = false;
		else same = tau::build_wff_and(same, tau::build_bf_eq(a, b));
	}
	return { same, all };
}

// One part of the argument space of a round. A head can divide it
// again. Only the rule being selected sees it, never a comparison
// in the solver or a calculation of another fixed point.
template <NodeType node>
struct argument_region {
	tref where;
	subtree_map<node, bool> decided = {};
	tref split = nullptr;
	static inline thread_local argument_region* current = nullptr;

	bool implies(tref condition) const {
		using tau = tree<node>;
		if (auto i = decided.find(condition); i != decided.end()) return i->second;
		return are_rounds_equal<node>(tau::build_wff_imply(where, condition),
			tau::_T()).value_or(false);
	}
};

// Whether the arguments are equal always, never or only at some values.
// An undecided comparison leaves a call open rather than giving it to a
// rule that may not be its own.
template <NodeType node>
std::optional<bool> arguments_equal(
	const std::vector<std::pair<tref, tref>>& pairs, tref* guard)
{
	using tau = tree<node>;
	use_hooks_guard<node> hooks_on(true);
	auto* region = guard ? argument_region<node>::current : nullptr;
	const scoped_value outside{ argument_region<node>::current, nullptr };
	const auto [same, all] = argument_guard<node>(pairs);
	if (all && guard) *guard = same;
	if (region && all)
		if (auto i = region->decided.find(same); i != region->decided.end())
			return i->second;
	auto answer = [&](std::optional<bool> equal) -> std::optional<bool> {
		if (!all) return equal == false ? equal : std::nullopt;
		if (equal || !region || region->split) return equal;
		// Only a test independent of the enclosing binders can divide
		// the row. A local name in the arguments can cancel in the test.
		tref test = same;
		if (find_biggest_var_id<node>(same)) {
			trefs local = get_free_vars<node>(same);
			std::erase_if(local, [](tref v) {
				return !bound_var_id(get_var_name<node>(v)); });
			if (!local.empty()) {
				test = tau::build_wff_all_many(local, same);
				if (!are_rounds_equal<node>(test, same).value_or(false)) return {};
				if (auto i = region->decided.find(test); i != region->decided.end())
					return region->decided.emplace(same, i->second).first->second;
			}
		}
		if (!tau::get(region->where).equals_T()) for (bool yes : { true, false }) {
			const tref side = yes ? test : tau::build_wff_neg(test);
			if (region->implies(side))
				return region->decided.emplace(same, yes).first->second;
		}
		region->split = test;
		return {};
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
	// one that was cut off leaves no row
	if (time_budget_exhausted().empty()) cache.emplace(same, equal);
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
			const auto called = defs.called(in_force, of_own);
			typename definitions<node>::rule_sources sources{ called, {} };
			if (session_arithmetic<node> && !session_arithmetic<node>->empty())
				for (size_t i = stated; i < in_force.size(); ++i)
					sources.session.insert(in_force[i].first->get());
			const scoped_value origins{ defs.sources, &sources };
			whole = infer_ba_types<node>(joined, defs.get_global_scope(),
				defs.get_definition_heads(), { .diagnostics = &r.report(),
					.comparisons_wait = true,
					.keep_value_syntax = keep_syntax,
					.called = &called }).first;
		}
		if (!whole) {
			if (!r.has_error()) r.error(code::type_error, "a constant of type tau "
				"does not type with the definitions it calls",
				{{label::value, truncate_for_message(TAU_TO_STR(main))}});
			return r;
		}
		// A nested quotation has its own reading of the session.
		if (defs.read_with || !evaluating) in_force.resize(stated);
		const typename definitions<node>::text_scope here(own.rec_relations);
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
 * brings in are moved back here and not when the constant is read
 * (tau_constant_shift).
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

// Defined with tau_ba, after the data game.
template <NodeType node>
tref written_values_for_verdict(tref fm);

// Decide the expanded literal before normalization can separate a write
// from a comparison of the same stream. A carried update still belongs
// to its run, which supplies the steps when it reads the update.
template <NodeType node>
result<tref> decided_constant(const rr<node>& nso_rr, bool as_value = false) {
	result<tref> r;
	TAU_TRY(tref fm, apply_defs_to_constant<node>(nso_rr, as_value));
	TAU_TRY(fm, settled_divisions<node>(fm));
	if constexpr (pack_has_tau_ba_v<node>)
		if (fm && !(as_value && run_update_depth))
			fm = written_values_for_verdict<node>(fm);
	return r.with_value(fm);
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
 *  revisits a state at all. The revisit check reports the first as an
 *  error (definition_expansion_cycles). The second can continue indefinitely
 *  unless stopped by a configured limit. Never return a partial expansion.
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
		if (!tau::get(fm).find_top(is<node, tau::ref>)) break;
		fm = pre(fm);
		TAU_TRY(tref expanded, apply_defs_to_spec<node>(fm));
		// Structural comparison: unfolding may rebuild equal nodes.
		if (tau::get(expanded) == tau::get(fm)) {
			// A cycle closing within one pass leaves fm as it was too.
			if (registered_def_rewrites<node>(fm))
				return definition_expansion_cycles<node>(fm);
			LOG_DEBUG << "Definition expansion settled, no definition "
				"applies after passes: " << LOG_VAL(pass);
			break;
		}
		TAU_TRY(fm, post(expanded));
		LOG_DEBUG << "Definition expansion pass " << LOG_VAL(pass)
			<< " simplified to: " << LOG_FM(fm);
		// compared as expand_until_settled compares its rounds
		if (!visited.insert(expansion_state<node>(fm)).second)
			return definition_expansion_cycles<node>(fm);
	}
	LOG_TRACE << "expand_defs_until_settled/fm: " << LOG_FM(fm);
	return r.with_value(fm);
}

// Substitution based eliminations rebuild nodes without running the construction
// hooks. The hooks fold everything but a quantifier over T or F, and fold again
// what stands around one that goes.
/** @internal @copydoc fold_trivial_quantifiers @endinternal */
template <NodeType node>
tref fold_trivial_quantifiers(tref fm) {
	use_hooks_guard<node> hooks_on(true);
	return post_order<node>(tree<node>::reget(fm)).apply_unique(
		fold_constant_scope<node>);
}

template <NodeType node>
static void collect_top_and_conjuncts(tref fm, trefs& out);

// A later always need not hold yet at the step of the sometimes.
template <NodeType node>
bool temporal_pair_clashes(tref aw, tref st) {
	using tau = tree<node>;
	if (get_deepest_lookback<node>(aw) > get_deepest_lookback<node>(st))
		return false;
	const tref f = tau::build_wff_and(
		get_temporally_quantified_formula<node>(aw),
		get_temporally_quantified_formula<node>(st));
	auto uns = is_non_temp_nso_unsat<node>(f);
	return uns.has_value() && uns.value();
}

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
std::optional<tref> simplify_temporal_clause(tref clause, bool pairs_checked) {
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
		const tref body = aw || st ? tau::trim2(c) : c;
		if (tau::get(body).find_top(is_temporal_quantifier<node>)) return clause;
		if (aw || st) (aw ? aw_parts : st_parts).push_back(c);
	}
	if (aw_parts.size() + st_parts.size() == 1)
		return clause;

	// Replace all temporal parts with T to isolate the non-temporal skeleton.
	subtree_map<node, tref> changes;
	for (tref aw : aw_parts) changes.emplace(aw, tau::_T());
	for (tref st : st_parts) changes.emplace(st, tau::_T());
	tref new_clause = rewriter::replace<node>(clause, changes);
	LOG_DEBUG << "Non-temporal part of the clause: " << LOG_FM(new_clause);

	// Compare lookbacks before removing an implied part.
	auto lookback = get_deepest_lookback<node>;
	// Eliminate parts in a group that are implied by another part in the same group.
	// repr(parts[i]) returns the formula to use for implication checking.
	// Keep an implied part that reads further back than the part implying it.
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
	eliminate_implied(aw_parts, std::identity{});

	if (!pairs_checked) for (tref aw : aw_parts) for (tref st : st_parts)
		if (temporal_pair_clashes<node>(aw, st))
			return std::nullopt;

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

template <NodeType node>
std::optional<tref> simplify_temporal_clause(tref clause) {
	return simplify_temporal_clause<node>(clause, false);
}

// Collect the top-level wff_and conjuncts of a formula into `out`, left to right.
template <NodeType node>
static void collect_top_and_conjuncts(tref fm, trefs& out) {
	get_leaves<node>(fm, tree<node>::wff_and, out);
}

// Rewrite: G(A) && G(B) && ... → G(A && B && ...) at the top level only.
// Also handles G(A) && G(B) && X, leaving non-G conjuncts unchanged.
//
// Strips wff_parenthesis wrappers so that `(G A) && (G B)` (spec syntax)
// is treated identically to `G A && G B`.
template <NodeType node>
inline tref flatten_always_conjuncts(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).child_is(tau::wff_and)) return fm;
	trefs conjuncts, bodies;
	collect_top_and_conjuncts<node>(fm, conjuncts);
	size_t kept = 0;
	for (tref original : conjuncts) {
		tref c = original;
		while (tau::get(c).child_is(tau::wff_parenthesis)) c = tau::trim2(c);
		if (tau::get(c).child_is(tau::wff_always)) bodies.push_back(tau::trim2(c));
		else conjuncts[kept++] = original;
	}
	if (bodies.size() < 2) return fm;
	conjuncts.resize(kept);
	conjuncts.push_back(tau::build_wff_always(tau::build_wff_and(bodies)));
	return tau::build_wff_and(conjuncts);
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
		append_as_warnings(r, std::move(nt).report());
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
result<tref> normalize_with_temp_simp(tref fm, asked_for what,
	const temporal_reader& reader) {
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
	{
		auto sg = r.open("normalize");
		TAU_TRY_OR(fm, normalize_for<node>(fm, what),
			code::internal_error,
			"quantifier/temporal normalization failed");
	}
	LOG_DEBUG << "Normalized quantifier and temporal layers: " << LOG_FM(fm);
	fm = fold_trivial_quantifiers<node>(fm);
	// Apply present function/predicate definitions
	{
		auto sg = r.open("expand_definitions");
		TAU_TRY(fm, expand_defs_until_settled<node>(fm, std::identity{}, normalize<node>));
	}

	LOG_DEBUG << "After expanding the definitions: " << LOG_FM(fm);
	TAU_TRY(fm, normalize_ba_terms<node>(fm));
	LOG_DEBUG << "After normalizing the BA constants of each term: "
		<< LOG_FM(fm);
	auto temporal = [&] {
		const auto& t = tau::get(fm);
		return !t.equals_T() && !t.equals_F() && t.find_top(is_temporal_quantifier<node>);
	};
	auto done = [&] {
		LOG_TRACE << "normalize_with_temp_simp/fm: " << LOG_FM(fm);
		return r.with_assert_check_value(fm);
	};
	if (!temporal()) return done();
	// A formula normalize_temporal_quantifiers leaves as written (a
	// full-LTL operator, or nested temporal operators reading step
	// t only) still has its negations in place and its temporal layer is
	// not in DNF. The LTL pipeline pushes its negations itself.
	if (temporal_layer_left_as_written<node>(fm)) {
		LOG_DEBUG << "Full LTL operator, or nested temporal "
			"operators, present: the temporal layer is left to the LTL "
			"pipeline";
		return done();
	}
	tref nn = tau::_F();
	bool reading = false;
	auto append = [&](tref clause, bool pairs_checked) {
		if (auto simplified = simplify_temporal_clause<node>(clause, pairs_checked)) {
			if (reading) return reader.append<node>(nn, *simplified);
			nn = tau::build_wff_or(nn, *simplified);
		} else LOG_DEBUG << "Unsatisfiable temporal clause dropped: " << LOG_FM(clause);
		return !tau::get(nn).equals_T();
	};
	// A path may go straight to simplification only if neither the
	// intervening reductions nor the last one can change it. In particular
	// a chain of equivalences needs resolution at each multiplication.
	{
		auto sg = r.open("temporal_layer_to_dnf");
		const bool merge = !always_statements_start_together<node>(fm);
		bool finished = false;
		auto write = [&](const trefs& clause, bool final) {
			if (final) {
				if (!finished) {
					finished = true;
					reading = reader.read && reader.accepts(fm) && what.verdict_alone();
				}
				return append(tau::build_wff_and(clause), true);
			}
			nn = tau::build_wff_or(nn,
				merge_clause_always_statements<node>(clause, nullptr));
			return !tau::get(nn).equals_T();
		};
		if (!merge && walk_temporal_products<node>(fm, write,
				temporal_pair_clashes<node>).has_value()) {
			if (reading && !tau::get(nn).equals_T())
				return r.with_value(nullptr);
			fm = std::exchange(nn, tau::_F());
			if (finished || tau::get(fm).equals_F()) return done();
		} else {
			TAU_TRY(fm, temporal_layer_to_dnf<node>(fm, merge));
			fm = merge_clause_always_statements<node>(fm);
		}
		TAU_TRY(fm, reduce<node>(fm));
	}
	LOG_DEBUG << "Temporal layer in reduced DNF: " << LOG_FM(fm);
	if (!temporal()) return done();
	// Already a DNF. Walk its outer disjunction once, left to right.
	auto enter = [](tref, tref parent) {
		return !parent || tau::get(parent).is(tau::wff_or)
			|| tau::get(parent).child_is(tau::wff_or);
	};
	bool failed = false;
	auto simplify = [&](tref clause) {
		const auto& t = tau::get(clause);
		if (t.is(tau::wff_or) || t.child_is(tau::wff_or)) return true;
		clause = tau::trim_right_sibling(clause);
		// A path can take an always member from each of several chains.
		if (const tref mc = flatten_always_conjuncts<node>(clause);
			mc != clause)
		{
			trefs ms = get_leaves<node>(mc, tau::wff_and);
			for (tref& m : ms) if (is_child<node>(m, tau::wff_always)) {
				auto b = r.merge_take(normalize_parts<node>(tau::trim2(m), what));
				if (!b) { failed = true; return false; }
				m = tau::build_wff_always(*b);
			}
			auto c = r.merge_take(normalize_ba_terms<node>(tau::build_wff_and(ms)));
			if (!c) { failed = true; return false; }
			clause = *c;
		}
		append(clause, false);
		return true;
	};
	pre_order<node>(fm).search(simplify, enter, identity);
	if (failed) return r;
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
 *  Puts @p i into the first place of the index that the call leaves empty. A fallback
 *  stays as long as another place is empty: it speaks for each of these fixed points.
 * @tparam node Tree node type.
 * @param form The fixed point call to instantiate.
 * @param i The number of the round.
 * @param offset_arity The number of indexes; 1 for a call without brackets.
 * @return The call at its round @p i.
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
template <NodeType node>
tref build_enumerated_main_step(tref form, size_t i,
	[[maybe_unused]] size_t offset_arity)
{
	using tau = tree<node>;
	LOG_TRACE << "build_enumerated_main_step/form: " << LOG_FM(form);
	LOG_TRACE << "build_enumerated_main_step/i: " << LOG_VAL(i);
	const auto& t = tau::get(form)[0][0];
	trefs ch = t.get_children();
	const tref here = tau::get(tau::offset, tau::get_integer(static_cast<int_t>(i)));
	bool filled = true;
	if (auto at = std::ranges::find_if(ch, is<node, tau::offsets>); at != ch.end()) {
		trefs places = tau::get(*at).get_children();
		places[place_of_rounds<node>(form)] = here;
		*at = tau::get(tau::offsets, places);
		filled = !tau::get(*at).find_top(is<node, tau::empty_index>);
	} else {
		assert(offset_arity == 1);
		ch.insert(ch.begin() + 1, tau::get(tau::offsets, here));
	}
	if (filled) std::erase_if(ch, is<node, tau::fp_fallback>);
	const subtree_map<node, tref> changes{
		{ t.get(), tau::get(t.value, ch, t.right_sibling()) } };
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
	auto name = [](tref v) { return is<node>(v, { tau::var_name, tau::capture }); };
	auto offsets = [](tref n) { return tau::get(n).select_all(is<node, tau::offsets>); };
	std::set<size_t> bound;
	for (tref at : offsets(head))
		for (tref v : tau::get(at).select_all(name))
			bound.insert(static_cast<size_t>(tau::get(v).data()));
	for (tref ref : tau::get(body).select_all(is<node, tau::ref>))
		for (tref at : offsets(ref))
			if (tau::get(at).find_top([&](tref v) {
				return name(v) && !bound.contains(static_cast<size_t>(tau::get(v).data()));
			})) return ref;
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
	// In the fixed point walk moving_index - d denotes the moving index less d.
	// It exceeds every number that a text writes and admits every written shift.
	// The index of a fixed point inside a round is any number there, inner_index.
	static constexpr int64_t moving_index = int64_t{ 1 } << 62;
	static constexpr int64_t inner_index = int64_t{ 1 } << 61;
	static bool moves(int64_t k) { return k > inner_index; }
	static bool runs(int64_t k) { return k > std::numeric_limits<int_t>::max(); }
	using numbers_t = std::vector<int64_t>;
	using variables_t = std::map<uint64_t, int64_t>;

	struct state_t {
		rr_sig sig;
		numbers_t at;
		// First position of each argument known to be equal, or
		// empty when no two positions are known to agree.
		std::vector<size_t> equal = {};
		auto operator<=>(const state_t&) const = default;
	};

	struct call {
		rr_sig sig;
		std::vector<call_index> at;
		tref ref;
	};
	struct rule {
		std::vector<call_index> at;
		bool any_arguments;
		std::vector<call> calls; // as written
	};
	std::vector<rule> rules;
	std::map<rr_sig, std::vector<size_t>> of;

	static std::vector<call> calls_in_body(tref body) {
		std::vector<call> calls;
		for (tref ref : tau::get(body).select_all(is<node, tau::ref>))
			calls.push_back({ get_rr_sig<node>(ref), indexes_of_ref<node>(ref), ref });
		return calls;
	}

	// Each argument belongs to the class of the first one it is
	// certain to equal. Captures here still range over all values.
	static std::vector<size_t> argument_classes(tref ref) {
		const auto args = second_order::call_arguments<node>(ref);
		std::vector<size_t> equal;
		bool repeated = false;
		for (size_t j = 0; j < args.size(); ++j) {
			size_t k = 0;
			for (; k < j; ++k) {
				if (equal[k] != k) continue;
				if (tau::subtree_equals(args[k], args[j])) break;
				const auto& a = tau::get(args[k]);
				const auto& b = tau::get(args[j]);
				if (!a.is(tau::bf) || !b.is(tau::bf)
					|| a.get_ba_type() != b.get_ba_type()
					|| (a.child_is(tau::capture) && b.child_is(tau::capture))) continue;
				const auto [same, all] = argument_guard<node>({ { args[k], args[j] } });
				if (all && !has_division<node>(same) && is_non_temp_nso_unsat<node>(
					tau::build_wff_neg(same)).value_or(false)) break;
			}
			repeated |= k != j;
			equal.push_back(k);
		}
		if (!repeated) equal.clear();
		return equal;
	}

	explicit index_relation(const rewriter::rules& ordered) {
		for (const auto& [head, body] : ordered) {
			tref h = get_ref<node>(head->get());
			if (!h) continue;
			of[get_rr_sig<node>(h)].push_back(rules.size());
			rules.push_back({ indexes_of_ref<node>(h),
				takes_any_arguments<node>(h), calls_in_body(body->get()) });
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
				&& i.value != at[k] && at[k] != inner_index)) return {};
			if (i.kind != call_index::relative) continue;
			int64_t& known = v.emplace(i.name, at[k]).first->second;
			if (known == inner_index) known = at[k];
			if (known != at[k] && at[k] != inner_index) return {};
		}
		for (const call& c : r.calls) for (const call_index& i : c.at)
			if (i.kind == call_index::relative) {
				auto it = v.find(i.name);
				if (it != v.end() && it->second < i.value) return {};
			}
		return v;
	}

	// Whether the rule @p r takes a call at the numbers @p at for each value of the inner
	// indexes among them: it has neither a number nor another place to compare them with.
	static bool takes_inner_indexes(const rule& r, const numbers_t& at) {
		for (size_t k = 0; k != at.size(); ++k)
			if (at[k] == inner_index && (r.at[k].kind != call_index::relative
				|| std::ranges::count(r.at, r.at[k]) > 1)) return false;
		return true;
	}

	// The calls that the call @p s can make: those of each rule that may take it,
	// up to one that takes every tuple reaching it. A call has no numbers where
	// one of its indexes is none. One that leaves a place empty has left_out there: it
	// is no round, and makes none of these calls itself.
	std::vector<state_t> calls_of(const state_t& s,
		const rewriter::rules* folding = nullptr,
		const std::set<rr_sig>* selects = nullptr) const {
		std::vector<state_t> out;
		auto it = of.find(s.sig);
		if (it == of.end() || std::ranges::contains(s.at, call_index::left_out)) return out;
		const bool open = s.at.size() != s.sig.offset_arity;
		for (size_t i : it->second) {
			const auto v = open ? variables_t{}
				: variables(rules[i], s.at);
			if (!v) continue;
			// A repeated parameter is certain to match if its places
			// already agree. Pass such equalities through other heads
			// too, replacing whole arguments so indexes keep their names.
			bool covers = rules[i].any_arguments;
			subtree_map<node, tref> aliases;
			if (folding && !s.equal.empty()) {
				const auto args = second_order::call_arguments<node>(
					get_ref<node>((*folding)[i].first->get()));
				std::map<uint64_t, size_t> first;
				covers = args.size() == s.equal.size();
				if (covers) for (size_t j = 0; j < args.size(); ++j) {
					const auto& arg = tau::get(args[j]);
					if (!arg.is(tau::bf) || !arg.child_is(tau::capture)) {
						covers = false;
						continue;
					}
					const size_t k = s.equal[j];
					if (first.emplace(arg[0].data(), k).first->second != k) covers = false;
					if (k != j) aliases.emplace(args[j], args[k]);
				}
			}
			const tref body = folding ? (*folding)[i].second->get() : nullptr;
			// A folded guard can remove a branch before any call is made.
			const tref live = body && !rules[i].calls.empty() ? tau::reget(
				aliases.empty() ? body : rewriter::replace<node>(body, aliases)) : body;
			const bool changed = live && live != body;
			const auto folded = changed ? calls_in_body(live) : std::vector<call>{};
			for (const call& c : changed ? folded : rules[i].calls) {
				numbers_t at;
				for (const call_index& k : c.at) {
					if (k.kind == call_index::number || k.kind == call_index::empty)
						at.push_back(k.value);
					else if (auto b = v->find(k.name);
						k.kind == call_index::relative
							&& b != v->end())
						at.push_back(b->second - k.value);
				}
				if (at.size() != c.at.size()) at.clear();
				out.push_back({ c.sig, std::move(at) });
				if (selects && c.sig.arg_arity > 1 && selects->contains(c.sig))
					out.back().equal = argument_classes(c.ref);
			}
			if (covers && !open && takes_inner_indexes(rules[i], s.at)) break;
		}
		return out;
	}

	// Whether the calls that the rules can make lead from @p start into a circle.
	// @p done holds the calls known to lead into none; a call that the walk
	// is below has false there.
	bool circle_from(state_t start, std::map<state_t, bool>& done) const {
		// The map owns each state and keeps its completion flag stable.
		struct level { bool* finished; std::vector<state_t> todo; };
		std::vector<level> path;
		for (;;) {
			auto [it, fresh] = done.try_emplace(std::move(start), false);
			if (fresh) {
				check_limits();
				path.push_back({ &it->second, calls_of(it->first) });
			} else if (!it->second) return true;
			while (!path.empty() && path.back().todo.empty()) {
				*path.back().finished = true;
				path.pop_back();
			}
			if (path.empty()) return false;
			auto& todo = path.back().todo;
			start = std::move(todo.back());
			todo.pop_back();
		}
	}
};

/**
 * @internal
 * @brief Validates a recurrence relation.
 *
 *  Checks that no rule's body uses a relative offset its head does not bind
 *  (`get_unbindable_relative_offset`), that the main formula has no relative
 *  offsets, and that no rule's head contains a shift offset. A rule may call
 *  any index, even a later one (`g[n,0](x) := g[n,1](x)`). An uncovered
 *  call can remain as written. A needed cycle with the same arguments is
 *  refused. With changing arguments a folded comparison can end expansion,
 *  or expansion can keep growing.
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
	TAU_TRY_VOID(validate_recurrence_bodies<node>(all_rules.rec_relations));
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
	const relation_t relation(rules_of<node>(captured.rec_relations)->ordered);
	std::map<state, bool> done;
	return std::ranges::any_of(
		tau::get(captured.main->get()).select_all(is<node, tau::ref>),
		[&](tref ref) {
			state start{ get_rr_sig<node>(ref), {} };
			const auto at = indexes_of_ref<node>(ref);
			if (std::ranges::all_of(at, [](const call_index& i) {
				return i.kind == call_index::number || i.kind == call_index::empty; }))
					for (const call_index& i : at)
						start.at.push_back(i.value);
			return relation.circle_from(std::move(start), done);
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

// A value at fresh parameters serves every tuple at that index. If a
// rule tests arguments, or an unresolved call could disappear at actual
// arguments, follow the instance. Only calls still needed after substitution
// can cause an error. Compare classes across steps by which indexes move
// with the main call and which are fixed numbers in the rules.
template <NodeType node>
struct recurrence_values {
	using tau = tree<node>;
	using tt = tau::traverser;
	using entry = typename expansion_rules<node>::entry;
	using told = typename expansion_pass<node>::told;
	using indexes = std::vector<call_index>;
	// By the rounds of which search each index of a call moves (level), 0 for none.
	using moves_t = std::vector<size_t>;
	// the calls that the body of a rule makes at numbers
	using calls_t = std::map<std::pair<rr_sig, indexes>, moves_t>;

	// The values that a call has at the steps, in classes of equal ones.
	struct values_of_call {
		typename node::type kind; // wff or bf
		tref where = nullptr;     // the arguments this value is for
		trefs reps = {};          // the first value of each class
		std::vector<std::array<tref, 3>> at = {}; // each of them at_places
		subtree_map<node, size_t> known = {};
	};

	// The value of a call, or why it has none. @p circle: it needs its own.
	struct answer {
		result<tref> value;
		bool circle = false;
	};
	struct lack {
		tref call;
		answer why;
	};
	// The key of the calculation and the call that asked for it. A failure
	// belongs to this occurrence in the body, even when the key is shared.
	struct question {
		tref call;
		moves_t moves;
		tref written;
	};
	struct frame : question {
		tref now = nullptr; // the body so far, none before a rule is taken
		calls_t makes = {};
		std::vector<lack> lacks = {}; // the calls in it that have no value
		subtree_unordered_set<node> seen = {};
	};

	// A call with an empty place in the body of a rule, as y[n-1,](x), has a search of its
	// own over that index, made in a round of the search that asks for it.
	recurrence_values* const outer;
	const size_t level;
	frame* row = nullptr; // whose value such a search is looking for
	// What the rounds of an outer search change has its values and its circles there. A
	// question for one ends the inner search, which begins again with the answer.
	struct asked_outside {};

	const tref form; // the fixed point call, with @p arity indexes
	const size_t arity;
	const indexes own;  // those written in it
	const size_t axis;  // the place that the rounds go over
	const tref default_of_rounds; // the fallback of a round with another empty place
	rr_sig main_sig;
	const std::shared_ptr<const expansion_rules<node>> rules, untyped_rules;
	const index_relation<node> relation;
	using position = std::pair<rr_sig, size_t>;
	std::set<position> unused;
	// Relations that need the argument values to select a rule.
	const std::set<rr_sig> selects;
	// the relations whose fixed point a term step keeps as a call (reduced)
	std::set<rr_sig> kept_in_terms, selects_fixed_point;
	fixed_point_transformer<node> others; // the fixed points of other relations
	// The largest number at an index of the rules and of the call, and the largest step
	// back. Past both, which rule takes a call does not depend on an index that moves.
	size_t max_lookback = 0, max_shift = 0;

	size_t step = 0;
	moves_t initial; // how the indexes of the requested call move
	// Place zero supplies the answer. The other places, when needed,
	// distinguish rounds that agree at the requested arguments.
	using round_t = std::vector<size_t>;
	trefs subjects;
	// Each region reads the same independent arguments. Remember what
	// its calls mean separately, including calls with computed arguments.
	std::vector<argument_region<node>> regions;
	size_t region = 0; // 1-based, 0 outside the partition
	bool lookup = false; // the requested tuple is outside the list of table cells
	bool several = false, shifted = false, direct = false;
	bool rows = false; // whether a call in a round leaves a place empty
	bool needs_table = false, countdown = false;
	std::deque<values_of_call> values; // of the fixed point call first
	// the place in values of a call: its name, type, indexes that move, indexes as what
	// they are below the largest that moves, and arguments
	std::map<std::tuple<rr_sig, size_t, moves_t, std::vector<int_t>, size_t>,
		subtree_map<node, size_t>> places;
	// the classes by the largest index that moves and the place
	std::map<int_t, std::map<size_t, size_t>> classes;
	struct answers {
		// Each value as a rule for its call, none for a call that stands for itself.
		subtree_map<node, std::optional<entry>> known;
		// A failed calculation at fresh parameters says nothing about an instance.
		subtree_unordered_set<node> partial;
	};
	std::map<std::pair<size_t, moves_t>, answers> memory;

	// How many steps back the next step reads, and the first step from which on the
	// next one depends on what these hold alone (state).
	size_t window = 0, comparable_from = 0;
	// whether a call needed its own value: ever, and for want of it the last step has none
	bool circles = false, needs_itself = false;
	std::optional<question> asked;
	// what the calculations report, and why one failed that has no result to return
	result<tref> outcome;

	// One fresh argument per place and type, and its capture in a saved rule.
	std::map<std::pair<size_t, size_t>, tref> fresh;
	subtree_map<node, tref> parameters;

	recurrence_values(const rr<node>& defs, const rr<node>& reached, tref form,
		size_t arity, recurrence_values* outer = nullptr)
		: outer(outer), level(outer ? outer->level + 1 : 1), form(form), arity(arity),
		own(indexes_of_ref<node>(ref_of(form))), axis(place_of_rounds<node>(form)),
		default_of_rounds(fallback_of(main_at(0))),
		rules(rules_of<node>(reached.rec_relations)),
		untyped_rules(rules_of<node>(without_types(reached.rec_relations))),
		relation(rules->ordered),
		selects(selecting(reached.rec_relations, std::identity{})), others(defs),
		initial(outer ? outer->row->moves : moves_t(arity))
	{
		assert(relation.rules.size() == rules->rules.size());
		auto read = [this](const indexes& at) {
			for (const call_index& i : at)
				if (i.kind == call_index::number || i.kind == call_index::relative) {
					size_t& largest = i.kind == call_index::number
						? max_lookback : max_shift;
					largest = std::max(largest, static_cast<size_t>(i.value));
				} else rows |= i.kind == call_index::empty;
		};
		bool compared = false; // whether a head tells two indexes apart, as r[n, n]
		for (const auto& rule : relation.rules) {
			several |= rule.at.size() > 1;
			read(rule.at);
			for (const auto& call : rule.calls) read(call.at);
			compared |= std::ranges::any_of(rule.at, [&](const call_index& i) {
				return i.kind == call_index::relative
					&& std::ranges::count(rule.at, i) > 1; });
		}
		rows |= std::ranges::count(own, call_index::empty, &call_index::kind) > 1;
		// A row starts at its indexes, also at one that no rule reads (follow_indexes).
		if (several && !rows) find_unused_indexes();
		// A call in an argument reads a fixed index too. A number written in the call
		// itself stays there in every round, and the index that moves can only meet it
		// in a head that compares the two.
		for (tref ref : tau::get(form).select_all(is<node, tau::ref>))
			if (compared || ref != ref_of(form)) {
				const scoped_value kept(rows, false);
				read(indexes_of_ref<node>(ref));
			}
		window = std::max<size_t>(max_shift, 1) - 1;
		comparable_from = std::max(max_lookback, window);

		auto offset_free = [](rr_sig s) { s.offset_arity = 0; return s; };
		selects_fixed_point = selecting(defs.rec_relations, offset_free);
		for (const auto& [head, _] : defs.rec_relations)
			if (tref h = unwrap_to_ref<node>(head->get()))
				if (const rr_sig s = get_rr_sig<node>(h); s.offset_arity
					&& !selects_fixed_point.contains(offset_free(s)))
						kept_in_terms.insert(offset_free(s));

		initial[axis] = level;
		add_subject(form);
	}

	void add_subject(tref subject) {
		const tref call = build_enumerated_main_step<node>(subject, 0, arity);
		if (subjects.empty()) main_sig = get_rr_sig<node>(call);
		std::vector<int_t> below;
		for (const call_index& i : indexes_of_ref<node>(ref_of(call)))
			below.push_back(at_rest(i));
		if (place_of(call, initial, std::move(below)) == subjects.size())
			subjects.push_back(subject);
	}

	// Dropping argument equalities can only add possible calls. If even
	// these stay together, no partition of the arguments is needed.
	//
	// A search inside a round is over another index, any number here (inner_index). The
	// rounds are compared by the whole rows that such a search gives. What it leaves out of
	// sight may therefore not reach the next round: a cell of an earlier row at an inner
	// index, or a head that compares the two indexes.
	result<void> follow_indexes(bool distinguish_arguments = false) {
		result<void> r;
		if (!max_shift && !rows) return r.with_value();
		using relation_t = index_relation<node>;
		using state = typename relation_t::state_t;
		constexpr int64_t moving_index = relation_t::moving_index;
		auto moves = relation_t::moves;
		state start{ main_sig, std::vector<int64_t>(arity) };
		for (size_t k = 0; k < arity; ++k) start.at[k] = k == axis ? moving_index
			: own[k].kind == call_index::empty ? relation_t::inner_index : at_rest(own[k]);
		std::vector<state> todo{ start };
		std::set<state> seen{ start }, shapes;
		uint64_t pairs = 0;
		while (!todo.empty()) {
			check_limits();
			if (rows) { TAU_TRY_VOID(refuse_compared_rounds(todo.back().sig, todo.back().at)); }
			auto next = relation.calls_of(todo.back(), several ? &rules->ordered : nullptr,
				distinguish_arguments ? &selects : nullptr);
			todo.pop_back();
			for (auto& call : next) {
				const auto& sig = call.sig;
				auto& at = call.at;
				const bool row = std::ranges::contains(at, call_index::left_out);
				bool inner = false;
				int64_t lead = 0;
				size_t first = 0, last = 0, moving = 0;
				for (size_t j = 0; j < at.size(); ++j) {
					if (unused.contains({ sig, j })) at[j] = 0;
					if (row && sig == main_sig && relation_t::runs(at[j]) && (j == axis
						? !moves(at[j]) : own[j].kind != call_index::empty))
							return refused_rows("an inner index starts another row of the "
								"same recurrence, which starts a further one in turn");
					if (at[j] == call_index::left_out) at[j] = relation_t::inner_index;
					else if (!moves(at[j])) {
						if (!relation_t::runs(at[j])) continue;
						at[j] = relation_t::inner_index;
						inner = true;
					}
					if (!moves(at[j])) continue;
					shifted |= at[j] < moving_index;
					if (shifted && !several) return r.with_value();
					if (!moving || at[j] > lead) { first = j; lead = at[j]; }
					if (!moving || at[j] < at[last]) last = j;
					++moving;
				}
				if (!moving) continue;
				if (inner && lead < moving_index) return refused_rows("an earlier round is "
					"read at an inner index. A round reads an earlier one as a whole, "
					"with that place left empty, or at a number");
				for (auto& k : at) if (moves(k)) k += moving_index - lead;
				if (!seen.insert(call).second) continue;
				// Trace a difference back to the copy that began it. Each
				// ordered pair can add at most max_shift. More requires
				// revisiting a pair with a different difference.
				if (moving > 1) {
					auto shape = call;
					for (auto& k : shape.at) if (moves(k)) k = moving_index;
					if (shapes.insert(shape).second) pairs += moving * (moving - 1);
					if (uint64_t(moving_index - at[last]) > pairs * max_shift) {
						if (!distinguish_arguments && !selects.empty()) {
							shifted = false;
							return follow_indexes(true);
						}
						return r.with_error(code::unsupported_operation,
							"in " + dict(sig.name) + ", index " + std::to_string(first + 1)
							+ " and index " + std::to_string(last + 1)
							+ " may move arbitrarily far apart. Write the index of the "
							"call, as in " + truncate_for_message(TAU_TO_STR(main_at(8))));
					}
				}
				todo.push_back(std::move(call));
			}
		}
		return r.with_value();
	}

	result<void> refuse_compared_rounds(const rr_sig& sig, const std::vector<int64_t>& at) const {
		using relation_t = index_relation<node>;
		const auto of = relation.of.find(sig);
		if (of != relation.of.end()) for (size_t i : of->second) {
			const indexes& head = relation.rules[i].at;
			bool taken = true;
			for (size_t k = 0; k < at.size(); ++k) taken &= head[k].kind != call_index::number
				|| at[k] == relation_t::inner_index || at[k] == head[k].value;
			for (size_t j = 0; taken && j < at.size(); ++j) for (size_t k = 0; k < at.size(); ++k)
				if (relation_t::moves(at[j]) && at[k] == relation_t::inner_index
					&& head[j].kind == call_index::relative && head[j] == head[k])
						return refused_rows("a rule compares independent rounds by "
							"their index, in its head " + truncate_for_message(TAU_TO_STR(
								rules->ordered[i].first)));
		}
		return result<void>{}.with_value();
	}

	result<void> refused_rows(const std::string& why) const {
		result<void> r;
		return r.with_error(code::unsupported_operation, why,
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});
	}

	// One fresh variable per argument position and type.
	tref with_fresh_args(tref call) {
		size_t k = 0;
		return with_arguments<node>(call, [&](tref, size_t type) {
			tref& arg = fresh[{ k++, type }];
			// The names come from the search at work, which can be an inner one.
			for (bool taken = arg != nullptr; !taken; ) {
				arg = tau::build_bf_variable(type);
				const auto& var = tau::get(arg)[0];
				taken = parameters.emplace(var.get(),
					tau::get(node(tau::capture, var[0].data()))).second;
			}
			return arg;
		});
	}

	// Return the subject that ranges over all tuples. Independent
	// names already do. An unresolved argument may have no value.
	tref prepare() {
		if (!shifted) return nullptr;
		const trefs args = second_order::call_arguments<node>(ref_of(form));
		std::set<uint64_t> names;
		for (tref a : args) {
			const auto& t = tau::get(a);
			if (t.find_top(is_definition_call<node>)) return nullptr;
			if (t.child_is(tau::variable) && t[0].child_is(tau::var_name))
				names.insert(t[0][0].data());
		}
		if (names.size() == args.size() && std::ranges::none_of(rules->rules,
			[&](const entry& e) { return std::ranges::any_of(e.free_names,
				[&](uint64_t id) { return names.contains(id); }); })) return form;
		const tref open = with_fresh_args(form);
		add_subject(open);
		return open;
	}

	// A change from the seed at any predecessor propagates to this
	// tuple. Compute all tuples from which an equality can be reached.
	static tref word_orbit(const trefs& args, tref op, tref seed) {
		const size_t type = tau::get(args.front()).get_ba_type();
		const auto& body = tau::get(op);
		// Only total word expressions. In particular no partial reads or
		// applications whose meaning could change under substitution.
		if (body.find_top([&](tref n) {
			const auto& t = tau::get(n);
			if (!t.is(tau::bf)) return is_logical_or_functional_quant<node>(n)
				|| is_temporal_quantifier<node>(n);
			const auto& x = t[0];
			return t.get_ba_type() != type || !(literal_key_detail::is_constant_side<node>(n)
				|| (x.is(tau::variable) && x.child_is(tau::var_name))
				|| x.is(tau::bf_parenthesis) || is_arith_form_operator<node>(x.get_type())
				|| is_arith_boolean_operator<node>(x.get_type()));
		})) return nullptr;

		// These cofactors determine the step for every combination of
		// predecessor truths, including a test introduced by rule_of.
		const bool down = tau::get(seed).equals_T();
		const tref end = down ? tau::_F() : tau::_T();
		const trefs reads = body.select_all(is_definition_call<node>);
		if (reads.empty()) return nullptr;
		subtree_map<node, tref> initial_values;
		for (tref read : reads) {
			if (!tau::get(read).is(tau::wff) || !tau::subtree_equals(
				rewriter::replace<node>(op, read, end), end)) return nullptr;
			initial_values.emplace(read, seed);
		}
		const tref first = unequal_to_not_equal<node>(rewriter::replace<node>(op, initial_values));
		const tref hit = down ? tau::build_wff_neg(first) : first;
		const auto& test = tau::get(hit)[0];
		if (!test.is(tau::bf_eq)) return nullptr;

		struct transition {
			subtree_map<node, tref> to;
			tref left, right;
			tref apply(tref n) const { return rewriter::replace<node>(n, to); }
		};
		std::vector<transition> moves;
		subtree_map<node, tref> zero;
		for (tref read : reads) {
			const auto to = second_order::call_arguments<node>(ref_of(read));
			auto& m = moves.emplace_back();
			for (size_t j = 0; j < args.size(); ++j) {
				if (tau::subtree_equals(args[j], to[j])) continue;
				m.to.emplace(args[j], to[j]);
				zero.emplace(args[j], tau::_0(type));
			}
			m.left = m.apply(test.first());
			m.right = m.apply(test.second());
		}

		// D = left - right. After any first move, each move must add
		// its own stride to D. Only coordinates preserved by every move
		// may be parameters of the stride.
		auto equal = [](tref a, tref b) {
			const auto proof = normalize_arith_equation<node>(a, b, std::identity{});
			if (proof.holds) return *proof.holds;
			const tref differs = tau::build_bf_neq(proof.lhs, proof.rhs);
			return tau::get(differs).equals_F()
				|| (pack_can_solve<node>(differs) && pack_sat_status<node>(differs) == false);
		};
		tref strides = tau::_0(type);
		for (const auto& m : moves) {
			const tref change = tau::build_bf_sub(tau::build_bf_sub(m.left, test.first()),
				tau::build_bf_sub(m.right, test.second()));
			tref stride = nullptr;
			for (const auto& from : moves) {
				check_limits();
				const tref after = from.apply(change);
				if (!stride) stride = normalize_arith<node>(
					rewriter::replace<node>(after, zero), std::identity{});
				if (!equal(after, stride)) return nullptr;
			}
			strides = tau::build_bf_or(strides, stride);
		}

		// The generated subgroup consists of the words zero on the
		// common trailing zeros of the strides, all bits if none moves.
		const tref one = pack_value_constant<node>(type, 1);
		if (!one) return nullptr;
		const tref mask = normalize_arith<node>(tau::build_bf_and(tau::build_bf_neg(strides),
			tau::build_bf_sub(strides, one)), std::identity{});
		tref ever = hit;
		for (const auto& m : moves)
			ever = tau::build_wff_or(ever, tau::build_bf_eq(
				tau::build_bf_and(m.left, mask), tau::build_bf_and(m.right, mask)));
		return down ? tau::build_wff_neg(ever) : ever;
	}

	// With one delay and equal starting rows every residue follows
	// the same iteration. An ordered chain or a strict descent along
	// every dependency then excludes a nonconstant cycle.
	tref settled_value(tref open, tref written) {
		if (arity != 1 || !max_shift || max_lookback < max_shift - 1
			|| std::cmp_greater_equal(max_lookback, std::numeric_limits<int_t>::max()))
			return nullptr;
		if (written) for (const auto& [_, body] : rules->ordered)
			if (reads_other_steps<node>(body->get())) return nullptr;
		const auto args = second_order::call_arguments<node>(ref_of(open));
		const bool predicate = tau::get(form).is(tau::wff);
		const size_t word = predicate && !args.empty() ? tau::get(args.front()).get_ba_type() : 0;
		const bool words = word && !arith_overflow_off && !pack_widening_active<node>()
			&& pack_modular_width<node>(word) && !pack_keeps_type<node>(word)
			&& pack_type_has_arith_ops<node>(word) && std::ranges::all_of(args, [word](tref a) {
				return tau::get(a).get_ba_type() == word; });
		if (open == form && !words) return nullptr;
		// Coalescing several residues requires finite rows of finite height.
		if (max_shift > 1 && std::ranges::any_of(args, [](tref a) {
			return !pack_type_is_finite<node>(tau::get(a).get_ba_type()); })) return nullptr;
		const size_t next_index = max_lookback + 1;
		const tref now = build_enumerated_main_step<node>(open, next_index, 1);
		const tref prev = build_enumerated_main_step<node>(open, next_index - max_shift, 1);
		expansion_round round;
		expansion_pass<node> pass(*rules, round);
		std::vector<size_t> branches;
		const auto tail = pass.rule_of(now, rule_counting, &branches);
		if (tail.fit != rule_fit::takes) return nullptr;
		branches.push_back(tail.rule);
		// The same operator must apply from here on. In particular
		// no helper, same-round call or use of the index as data.
		for (size_t i : branches) {
			const auto& rule = relation.rules[i];
			const auto& n = rule.at.front();
			if (n.kind != call_index::relative) return nullptr;
			for (const auto& c : rule.calls)
				if (c.sig != main_sig
					|| c.at.front() != call_index{ call_index::relative,
						static_cast<int_t>(max_shift), n.name })
					return nullptr;
			for (tref part : tau::get(rules->ordered[i].second->get()).select_top(
				is<node>({ tau::offsets, tau::capture })))
				if (tau::get(part).is(tau::capture) && tau::get(part).data() == n.name)
					return nullptr;
		}
		const auto seed = pass.rule_of(prev, rule_counting);
		if (seed.fit != rule_fit::takes || tau::get(seed.body).find_top(is_definition_call<node>))
			return nullptr;
		const auto& s = tau::get(seed.body);
		const size_t type = s.get_ba_type();
		if (!predicate && (pack_type_is_non_aba_omcat<node>(type)
			|| (max_shift > 1 && !pack_type_is_finite<node>(type)))) return nullptr;
		// Compare at independent parameters. Agreement at the supplied
		// tuple alone would allow two different rows to alternate.
		for (size_t j = next_index - max_shift + 1; j < next_index; ++j) {
			check_limits();
			const tref at = build_enumerated_main_step<node>(open, j, 1);
			const auto other = pass.rule_of(at, rule_counting);
			if (other.fit != rule_fit::takes
				|| tau::get(other.body).find_top(is_definition_call<node>)) return nullptr;
			if (tau::subtree_equals(seed.body, other.body)) continue;
			auto same = same_value(values[0], seed.body, other.body);
			if (!same.has_value()) {
				not_needed(outcome, other.body, std::move(same).report());
				return nullptr;
			}
			if (!*same) return nullptr;
		}
		round.count(*rules);
		if (words && (s.equals_T() || s.equals_F())) {
			if (tref v = word_orbit(args, tail.body, seed.body)) {
				if (open == form) return v;
				const auto actual = second_order::call_arguments<node>(ref_of(form));
				subtree_map<node, tref> instance;
				for (size_t j = 0; j < args.size(); ++j) instance.emplace(args[j], actual[j]);
				return tau::get(v).substitute(instance);
			}
		}
		// At independent names the ordinary search already iterates
		// whole rows. Only an instance has a second end to follow.
		if (open == form) return nullptr;
		auto chain = [&](bool up, tref next = nullptr) {
			const tref bound = predicate ? (up ? tau::_T() : tau::_F())
				: (up ? tau::_1(type) : tau::_0(type));
			return iterate(prev, tail.body, seed.body, bound, next);
		};
		for (bool up : { true, false }) {
			const auto op = predicate ? (up ? tau::wff_or : tau::wff_and)
				: (up ? tau::bf_or : tau::bf_and);
			if (subtree_vec_contains<node>(get_leaves<node>(tail.body, op), prev))
				return chain(up);
		}

		// Follow each occurrence with its polarity and the condition
		// under which the other operands can leave its value relevant.
		struct part { tref n, guard; bool neg; };
		std::vector<part> todo{ { tail.body, tau::_T(), false } }, reads;
		while (!todo.empty()) {
			check_limits();
			const auto [n, guard, neg] = todo.back();
			todo.pop_back();
			const auto& t = tau::get(n);
			if (!t.find_top(is_definition_call<node>)) continue;
			if (is_definition_call<node>(n)) {
				if (t[0].find_top(is_definition_call<node>)) return nullptr;
				reads.push_back({ n, guard, neg });
				continue;
			}
			const auto& op = t[0];
			const bool flip = op.is(tau::wff_neg) || op.is(tau::bf_neg);
			if (flip || op.is(tau::wff_parenthesis) || op.is(tau::bf_parenthesis))
				todo.push_back({ op.first(), guard, neg != flip });
			else if (is_logical_or_functional_quant<node>(op.get()))
				todo.push_back({ op.second(), guard, neg });
			else if (op.is(predicate ? tau::wff_and : tau::bf_and)
				|| op.is(predicate ? tau::wff_or : tau::bf_or)) {
				for (size_t i = 0; i < 2; ++i) {
					tref g = guard;
					if (predicate && !op[1 - i].find_top(is_definition_call<node>)) {
						const tref other = op.child(1 - i);
						g = tau::build_wff_and(g, op.is(tau::wff_and) ? other
							: tau::build_wff_neg(other));
					}
					todo.push_back({ op.child(i), g, neg });
				}
			} else return nullptr;
		}
		if (std::ranges::none_of(reads, &part::neg)) {
			const bool bottom = predicate ? s.equals_F() : s.equals_0();
			if (bottom || (predicate ? s.equals_T() : s.equals_1())) return chain(bottom);
			// A positive operator can still permute incomparable sets.
			expansion_pass<node> image(*rules, round);
			const tref next = image(tail.body);
			if (next && !image.failed && !tau::get(next).find_top(is_definition_call<node>)) {
				const tref meet = predicate ? tau::build_wff_and(seed.body, next)
					: tau::build_bf_and(seed.body, next);
				for (tref v : { seed.body, next }) {
					auto same = same_value(values[0], meet, v);
					if (!same.has_value()) not_needed(outcome, v, std::move(same).report());
					else if (*same) return chain(v == seed.body, next);
				}
			}
		}
		for (size_t j = 0; j < args.size(); ++j) {
			if (!pack_type_is_finite<node>(tau::get(args[j]).get_ba_type())) continue;
			if (std::ranges::all_of(reads, [&](const part& read) {
				const tref to = second_order::call_arguments<node>(ref_of(read.n))[j];
				if (tau::get(read.guard).equals_T() || tau::subtree_equals(to, args[j])
					|| tau::get(to).get_ba_type() != tau::get(args[j]).get_ba_type())
					return false;
				const tref less = tau::build_bf_lt(to, args[j]);
				auto down = are_rounds_equal<node>(
					tau::build_wff_imply(read.guard, less), tau::_T());
				if (down.has_value()) return *down;
				not_needed(outcome, less, std::move(down).report());
				return false;
			})) return iterate(prev, tail.body, seed.body, nullptr, nullptr);
		}
		return nullptr;
	}

	// Both ends of the same iteration. A row substitutes into the step,
	// or the step into the outstanding question. Only after convergence
	// is established can a returning question stand for its limit.
	tref iterate(tref prev, tref op, tref row, tref bound, tref next) {
		const auto args = second_order::call_arguments<node>(ref_of(prev));
		const auto actual = second_order::call_arguments<node>(ref_of(form));
		// Coordinates preserved by every read are parameters of the iteration.
		subtree_map<node, tref> fixed;
		for (size_t j = 0; j < args.size(); ++j)
			if (literal_key_detail::is_constant_side<node>(actual[j]))
				fixed.emplace(args[j], actual[j]);
		for (tref call : tau::get(op).select_all(is_definition_call<node>)) {
			check_limits();
			const auto to = second_order::call_arguments<node>(ref_of(call));
			for (size_t j = 0; j < args.size(); ++j)
				if (!tau::subtree_equals(args[j], to[j])) fixed.erase(args[j]);
		}
		op = tau::get(op).substitute(fixed);
		row = tau::get(row).substitute(fixed);
		if (next) next = tau::get(next).substitute(fixed);
		const tref seed = row, asked_at = main_at(max_lookback + 1 - max_shift);
		tref pending = asked_at;

		// A substitution depends on both operands. Keeping its whole
		// subject in the key also keeps the scopes of its binders.
		struct action { entry by; subtree_unordered_map<node, tref> applied; };
		subtree_map<node, action> table;
		auto apply = [&](tref outer, tref inner) -> tref {
			auto it = table.find(inner);
			if (it == table.end())
				it = table.emplace(inner, action{ value_rule(prev, inner), {} }).first;
			auto& [by, applied] = it->second;
			if (auto hit = applied.find(outer); hit != applied.end()) return hit->second;
			expansion_round round;
			expansion_pass<node> pass(*rules, round);
			pass.tell = [&](tref call) { return told{ &by, call }; };
			const tref v = pass(outer);
			if (!v || pass.failed || !round.took) return nullptr;
			check_limits();
			return applied.emplace(outer, canonize_quantifier_ids<node>(v)).first->second;
		};

		// Count the expressions still at issue. A call at literals
		// is one dependency. Comparing an open word needs all its bits.
		size_t from_call = 0, from_seed = 0;
		for (;;) {
			check_limits();
			const bool left = from_call <= from_seed;
			if (left) {
				if (auto it = table.find(op); it != table.end() && it->second.applied.contains(pending))
					return apply(pending, seed);
				if (bound) {
					const tref v = apply(pending, seed);
					if (v && tau::subtree_equals(v, bound)) return bound;
				}
				pending = apply(pending, op);
				if (!pending || !tau::get(pending).find_top(is_definition_call<node>)) return pending;
			} else {
				const tref v = next ? std::exchange(next, nullptr) : apply(op, row);
				if (!v || tau::get(v).find_top(is_definition_call<node>)) return nullptr;
				if (tau::subtree_equals(v, row) || same_value(values[0], row, v).value_or(false))
					return apply(asked_at, row);
				row = v;
			}
			size_t cost = 0;
			auto charge = [&](tref n) {
				poll_limits();
				const auto& t = tau::get(n);
				if (t.is(tau::wff) || is_definition_call<node>(n)) ++cost;
				else if (t.is(tau::bf) && !literal_key_detail::is_constant_side<node>(n)) {
					const size_t type = t.get_ba_type();
					cost += std::max<size_t>(1, type ? pack_modular_width<node>(type) : 0);
				}
				return true;
			};
			pre_order<node>(left ? pending : row).search_unique(charge);
			(left ? from_call : from_seed) += std::max<size_t>(1, cost);
		}
	}

	// A descent within a round can need each value. Register a finite
	// table before reading any cell, otherwise follow the expressions.
	bool list_arguments() {
		const trefs args = second_order::call_arguments<node>(ref_of(form));
		trefs first;
		for (tref a : args) {
			first.push_back(pack_first_value<node>(tau::get(a).get_ba_type()));
			if (!first.back()) { prepare(); return true; }
		}
		trefs tuple = first;
		lookup = true;
		for (;;) {
			check_limits();
			size_t j = 0;
			const size_t before = subjects.size();
			add_subject(with_arguments<node>(form, [&](tref, size_t) {
				return tuple[j++]; }));
			if (before == subjects.size()) lookup = false;
			for (;;) {
				if (!j) return true;
				--j;
				const auto next = pack_next_value<node>(
					tau::get(args[j]).get_ba_type(), tuple[j]);
				if (!next) return false;
				if (*next) { tuple[j] = *next; break; }
				tuple[j] = first[j];
			}
		}
	}

	result<round_t> at_step(size_t i) {
		result<round_t> r;
		if (std::cmp_greater(i, std::numeric_limits<int_t>::max()))
			return r.with_error(code::unsupported_operation,
				"the recurrence cannot be computed: its values neither "
				"settle nor repeat up to the largest index",
				{{label::value, truncate_for_message(TAU_TO_STR(form))}});
		step = i;
		round_t row(subjects.size());
		for (size_t p = lookup ? 1 : 0; p < subjects.size(); ++p) {
			if (!regions.empty()) region = p;
			const tref call = build_enumerated_main_step<node>(subjects[p], i, arity);
			TAU_TRY(row[p], at_call(call, p));
		}
		region = 0;
		return r.with_value(std::move(row));
	}

	result<size_t> at_call(tref call, size_t place) {
		result<size_t> r;
		if (memory[{ region, initial }].known.contains(call))
			return r.with_value(classes.at(static_cast<int_t>(step)).at(place));
		std::vector<frame> stack;
		subtree_unordered_set<node> active;
		for (asked = question{ call, initial, call };;) {
			check_limits();
			if (asked) {
				question q = *std::exchange(asked, {});
				if (active.insert(q.call).second) stack.push_back({ std::move(q) });
				else if (shifted && (!direct || region) && holds_fresh(q.call)
					&& !tau::subtree_equals(q.written, q.call)) {
					// The template met itself. Its instances can still
					// reach a base case within this round.
					countdown = true;
					r.merge(cyclic(q.written).value);
					return r;
				} else stack.back().lacks.push_back({ q.written, q.moves.empty()
					? needs_own_value(definition_expansion_cycles<node>(q.call))
					: cyclic(q.call) });
			}
			std::optional<answer> got = advance(stack.back());
			if (!got) continue;
			if (region && regions[region - 1].split) {
				r.merge(std::move(got->value));
				return r;
			}
			const frame done = std::move(stack.back());
			stack.pop_back();
			active.erase(done.call);
			if (tref value = got->value.has_value()
				? *r.merge_take(std::move(got->value)) : nullptr)
			{
				auto kept = remember(done, value);
				if (kept.has_value() || !holds_fresh(done.call)) {
					TAU_TRY(const size_t c, std::move(kept));
					if (!stack.empty()) continue;
					r.merge(std::exchange(outcome, {}));
					return r.with_value(c);
				}
				// Equality at arbitrary parameters can be undecided even
				// when the instances are constants.
				got->value = result<tref>{};
				got->value.merge(std::move(kept));
			}
			if (stack.empty()) {
				needs_itself = got->circle;
				r.merge(std::move(got->value));
				return r;
			}
			if (holds_fresh(done.call) && !holds_fresh(done.written)) {
				// Return to the caller that supplied the arguments. Following
				// z - 1, z - 2, ... inside the trial cannot find its base case.
				memory[{ region, done.moves }].partial.insert(done.call);
				not_needed(outcome, done.call, std::move(got->value).report());
			} else stack.back().lacks.push_back(
				{ done.written, std::move(*got) });
		}
	}

	// From comparable_from onwards compare the classes of all values the
	// next step can read.
	std::vector<size_t> state() const {
		std::vector<size_t> out;
		for (size_t back = 0; back <= std::min(window, step); ++back)
			if (const auto it = classes.find(static_cast<int_t>(step - back));
				it != classes.end())
					for (const auto& [place, c] : it->second)
						out.insert(out.end(), { back, place, c });
		return out;
	}

	// Read the row at the arguments of a call. A recursive use needs
	// the cell's rule, so that expansion can bind the arguments under
	// the caller's quantifiers. The final use needs the value itself.
	struct row_entry { size_t place = 0; tref value = nullptr; };

	row_entry lookup_row(int_t index, tref call) const {
		const auto at = classes.find(index);
		if (at == classes.end()) return {};
		const auto& row = at->second;
		// An index below the first full row may have only some entries.
		if (region) for (size_t p = 1; p < subjects.size(); ++p)
			if (!row.contains(p)) return {};
		auto cell = [&](size_t p) { return values[p].reps[row.at(p)]; };
		const auto actual = second_order::call_arguments<node>(ref_of(call));
		subtree_map<node, tref> args;
		if (!regions.empty()) {
			const auto vars = second_order::call_arguments<node>(ref_of(subjects[1]));
			for (size_t j = 0; j < vars.size(); ++j) args.emplace(vars[j], actual[j]);
		}
		auto instance = [&](tref v) {
			if (args.empty()) return v;
			return tau::get(shift_bound_var_ids<node>(v,
				find_biggest_var_id<node>(call))).substitute(args);
		};
		if (!region && values[0].kind == tau::wff) {
			tref v = tau::_F();
			for (size_t p = 1; p < subjects.size(); ++p) {
				tref guard = values[p].where;
				if (!guard) {
					guard = tau::_T();
					const auto tuple = second_order::call_arguments<node>(ref_of(subjects[p]));
					for (size_t j = 0; j < tuple.size(); ++j)
						guard = tau::build_wff_and(guard, tau::build_bf_eq(actual[j], tuple[j]));
				}
				v = tau::build_wff_or(v, tau::build_wff_and(guard, cell(p)));
			}
			return { 0, instance(v) };
		}
		auto use = [&](size_t p) -> row_entry {
			return { p, region ? nullptr : instance(cell(p)) };
		};
		const tref v = cell(1);
		size_t p = 2;
		while (p < subjects.size() && tau::subtree_equals(v, cell(p))) ++p;
		if (p == subjects.size()) return use(1);
		if (regions.empty()) return {};
		// The arguments can carry a whole region into another. If
		// they cross a boundary, a single expression may still cover
		// both sides, e.g. x on x=y and y elsewhere.
		for (size_t j = 1; j < subjects.size(); ++j) {
			const tref guard = instance(values[j].where);
			if (tau::get(guard).equals_T()) return use(j);
			if (tau::get(guard).equals_F()) continue;
			if (region) {
				if (regions[region - 1].implies(guard)) return use(j);
				continue;
			}
			bool covers = true;
			for (size_t k = 1; k < subjects.size() && covers; ++k)
				if (!tau::subtree_equals(cell(j), cell(k)))
					covers = are_rounds_equal<node>(instance(on_arguments(
						values[k], cell(k), cell(j))), tau::_T()).value_or(false);
			if (covers) return use(j);
		}
		return {};
	}

	// The value of the fixed point call at index @p i, of class @p c, with every rule
	// applied before it is reduced: its text does not hang on what was remembered. Where a
	// call in it has no value it may have no such text.
	result<tref> value_at(size_t i, size_t c, tref written) {
		result<tref> r;
		// The trace checks read the selected text through call_writer.
		// A cell or an argument reduced to zero can still read a missing
		// sample in the comparison containing the call.
		if (written && !circles) {
			use_hooks_guard<node> hooks_off(false);
			return r.with_value(build_enumerated_main_step<node>(written, i, arity));
		}
		if (lookup) {
			// Only the selected row needs to be expressible at the
			// caller's arguments. A loop can use its default without it.
			if (tref v = lookup_row(static_cast<int_t>(i), form).value) {
				if (values[0].kind == tau::wff) return reduced(v, tau::wff);
				return r.with_value(v);
			}
			step = i;
			TAU_TRY(c, at_call(main_at(i), 0));
		}
		if (!direct && !circles && !outer && !rows) {
			frame f{ { main_at(i), {}, nullptr } };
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

	// The value @p v over bv where every variable, read and call in it is 0, where each
	// is 1, and where each call alone is 0: the hooks calculate them. nullptr where they
	// stand for no values: below a quantifier, for a call of a relation that a rule
	// fixes at some arguments, and for one that a registered definition takes.
	std::array<tref, 3> at_places(tref v) const {
		auto is_value = [](tref n) {
			return is_definition_call<node>(n) || (is<node, tau::bf>(n)
				&& is_child<node>(n, tau::variable)); };
		auto width = [](tref n) {
			return pack_modular_width<node>(tau::get(n).get_ba_type()); };
		std::array<subtree_map<node, tref>, 3> to;
		if (!tau::get(v).is(tau::bf) || !width(v) || has_division<node>(v)
			|| tau::get(v).find_top(is_logical_or_functional_quant<node>)) return {};
		for (tref n : tau::get(v).select_top(is_value)) {
			const size_t type = tau::get(n).get_ba_type();
			const bool call = is_definition_call<node>(n);
			if (!width(n) || (call && (registered_def_rewrites<node>(n)
				|| selects.contains(get_rr_sig<node>(ref_of(n)))))) return {};
			const tref zero = build_bf_f_type<node>(type);
			to[0].emplace(n, zero);
			to[1].emplace(n, build_bf_t_type<node>(type));
			if (call) to[2].emplace(n, zero);
		}
		std::array<tref, 3> at{};
		for (size_t i = 0; i < at.size(); ++i)
			at[i] = rewriter::replace<node>(v, to[i]);
		return at;
	}
	// Whether two values, given by at_places, are different at 0 or at 1. Constants
	// alone tell: of anything else nothing is said.
	static bool differ_at_a_place(const std::array<tref, 3>& a,
		const std::array<tref, 3>& b)
	{
		for (size_t i = 0; i < 2; ++i) if (a[i] && b[i]
			&& tau::get(tau::build_bf_eq(a[i], b[i])).equals_F()) return true;
		return false;
	}
	// Whether they are equal at all values of the variables where each call is 0.
	static bool equal_without_calls(const std::array<tref, 3>& a,
		const std::array<tref, 3>& b)
	{
		return a[2] && b[2]
			&& tau::get(tau::build_bf_eq(a[2], b[2])).equals_T();
	}

	// The class of the value @p v among the values @p of.
	//
	// Equal trees first, then equivalence with a representative of each class, the
	// newest first: normalization is not canonical. Over tau the equality is that of sets
	// of programs (are_bf_equal), a congruence of the operations the rules apply.
	result<size_t> class_of(values_of_call& of, tref v) {
		result<size_t> r;
		if (auto it = of.known.find(v); it != of.known.end())
			return r.with_value(it->second);
		// the calls of the values no rule resolves are read as values
		// of their own (read_unresolved_calls)
		fixed_point_patterned_scope calls_of_values(&selects);
		std::optional<result<bool>> undecided;
		const auto at = of.where ? std::array<tref, 3>{} : at_places(v);
		for (size_t c = of.reps.size(); c-- > 0; ) {
			if (differ_at_a_place(at, of.at[c])) continue;
			auto same = same_value(of, v, of.reps[c]);
			if (same.has_value()) {
				if (*r.merge_take(std::move(same))) {
					of.known.emplace(v, c);
					return r.with_value(c);
				}
			} else if (!undecided) undecided.emplace(std::move(same));
		}
		if (undecided) {
			r.merge(std::move(*undecided));
			return r;
		}
		const size_t c = of.reps.size();
		of.reps.push_back(v);
		of.at.push_back(at);
		of.known.emplace(v, c);
		return r.with_value(c);
	}

	// Keeps in @p r why @p what has no value, where the answer does not need it: for the
	// debug log, not for the user.
	static void not_needed(result<tref>& r, tref what, report&& why) {
		append_rejected_candidate(r, "not needed for the value of the call",
			TAU_TO_STR(what), std::move(why));
		hide_rejected_candidates(r.report(), [](const std::string& m) {
			LOG_DEBUG << "Not needed for a fixed point: " << m; });
	}

	// Whether @p row holds a call whose value is not known: of a name without a
	// definition, at an index that no rule covers, or a fixed point call that is kept for
	// one of these. An application of a quantified function is none. The fixed point that
	// is calculated here, in its own value, is another matter: asked for with @p own.
	bool holds_open(const round_t& row, bool own) {
		auto open = [this, own](tref n) {
			return is_definition_call<node>(n)
				&& own == (others.rules->fixed_point(n)
					&& others.reaches_circular_value(n)); };
		for (size_t p = lookup ? 1 : 0; p < row.size(); ++p)
			if (tau::get(values[p].reps[row[p]]).find_top(open)) return true;
		return false;
	}

	// The constants of a model stay free, and so do @p choices and, unless @p streams, the reads.
	tref at_all_arguments(tref same, const trefs& choices = {}, bool streams = true) const {
		trefs vars = get_free_vars<node>(same);
		std::erase_if(vars, [&](tref x) { return is_child<node, tau::uconst_name>(x)
			|| (!streams && is_child<node, tau::io_var>(x))
			|| subtree_vec_contains<node>(choices, x); });
		return vars.empty() ? same : tau::build_wff_all_many(vars, same);
	}

	// At least one instance differs whatever the remaining calls mean. A rule that is
	// missing can read each stream that the rounds read, so its call has a value of its
	// own at each sample. It knows no argument that the call does not hold: these are
	// asked for all values beside one value of the call.
	bool surely_differ(const round_t& a, const round_t& b) const {
		// a quantifier can bind what a call in it holds, and has one value with it
		auto opaque = [](tref n) {
			const auto& t = tau::get(n);
			return is_definition_call<node>(n) || (t.has_child()
				&& is_logical_or_functional_quant<node>(t.first())
				&& t.find_top(is_definition_call<node>));
		};
		for (size_t p = lookup ? 1 : 0; p < a.size(); ++p) {
			const auto& of = values[p];
			if (a[p] == b[p] || equal_without_calls(of.at[a[p]], of.at[b[p]]))
				continue;
			const tref va = of.reps[a[p]], vb = of.reps[b[p]];
			tref same = on_arguments(of, va, vb);
			subtree_map<node, tref> meaning, quantified;
			// A call keeps its name, indexes, fallback and argument types.
			// Compare only arguments whose value stays put if a definition
			// reads them at another step.
			struct instance { trefs args; tref value; };
			subtree_map<node, std::vector<instance>> instances;
			trefs conditions;
			trefs letters, alone = get_free_vars<node>(subjects[p]);
			std::erase_if(alone, [](tref v) {
				return is_child<node, tau::io_var>(v)
					|| is_child<node, tau::uconst_name>(v); });
			for (tref c : tau::get(same).select_top(opaque)) {
				if (meaning.contains(c)) continue;
				const bool predicate = tau::get(c).is(tau::wff);
				// Read both sides of the quantifier duality as one universal
				// statement. The binders of a round already have canonical ids.
				const bool dual = is_child<node>(c, tau::wff_ex);
				const tref key = is_child_quantifier<node>(c)
					? to_nnf<node>(dual ? tau::build_wff_neg(c) : c) : nullptr;
				if (key) if (auto i = quantified.find(key); i != quantified.end()) {
					meaning.emplace(c, dual ? tau::build_wff_neg(i->second) : i->second);
					continue;
				}
				letters.push_back(tau::build_variable(predicate
					? tau_type_id<node>() : tau::get(c).get_ba_type()));
				const tref letter = tau::get(tau::bf, letters.back());
				const tref value = predicate ? tau::build_bf_eq_0(letter) : letter;
				meaning.emplace(c, value);
				if (key) quantified.emplace(key, dual ? tau::build_wff_neg(value) : value);
				std::erase_if(alone, [&held = get_free_vars<node>(c)](tref v) {
					return subtree_vec_contains<node>(held, v); });
				if (!is_definition_call<node>(c)
					|| tau::get(c).find_top(second_order::is_given_function<node>)) continue;
				trefs args;
				const tref head = with_arguments<node>(c, [&](tref x, size_t) {
					const auto& t = tau::get(x);
					if (!t.is(tau::bf) || !t.get_ba_type() || depends_on_step<node>(x)
						|| has_division<node>(x)) return x;
					args.push_back(x);
					return tau::_0(t.get_ba_type());
				});
				if (args.empty()) continue;
				auto& prior = instances[head];
				for (const auto& other : prior) {
					poll_limits();
					std::vector<std::pair<tref, tref>> pairs;
					for (size_t j = 0; j < args.size(); ++j)
						pairs.emplace_back(args[j], other.args[j]);
					const auto [equal, all] = argument_guard<node>(pairs);
					if (!all || tau::get(equal).equals_F()) continue;
					const tref agree = predicate ? tau::build_wff_equiv(value, other.value)
						: tau::build_bf_eq(value, other.value);
					conditions.push_back(tau::build_wff_imply(equal, agree));
				}
				prior.push_back({ std::move(args), value });
			}
			if (!letters.empty()) {
				same = rewriter::replace<node>(same, meaning);
				if (!conditions.empty()) same = tau::build_wff_and(same,
					tau::build_wff_and(conditions));
				if (!alone.empty()) same = tau::build_wff_all_many(alone, same);
				same = tau::build_wff_ex_many(letters, same);
			}
			auto never = are_nso_equivalent<node>(at_all_arguments(same), tau::_F());
			if (never.has_value() && *never) return true;
		}
		return false;
	}

	// Where the values of @p row begin that two rounds are compared by. With a separate
	// parameter tuple the requested instance adds no condition. In a table every cell
	// counts, including cell zero.
	size_t first_compared(const round_t& row) const {
		return lookup || (!direct && row.size() > 1) ? 1 : 0;
	}

	// The missing samples that the rounds @p rows hold, by their names (with_missing_samples).
	std::map<std::string, tref> missing_samples(const auto& rows) const {
		std::map<std::string, tref> found;
		if (others.missing.comparisons) for (const round_t& row : rows)
			for (size_t p = first_compared(row); p < row.size(); ++p)
				for (tref x : tau::get(values[p].reps[row[p]]).select_top(
					is_child<node, tau::io_var>))
						if (const auto& name = get_var_name<node>(x);
							is_missing_sample(name))
								found.emplace(name, tau::trim_right_sibling(x));
		return found;
	}

	// Outside the region this cell says nothing. Keep its condition
	// inside the closure over parameters, also for named constants.
	static tref on_arguments(const values_of_call& of, tref x, tref y) {
		const tref same = of.kind == tau::wff
			? tau::build_wff_equiv(x, y) : tau::build_bf_eq(x, y);
		return of.where ? tau::build_wff_imply(of.where, same) : same;
	}

	static result<bool> same_value(const values_of_call& of, tref x, tref y) {
		using steps = second_order::detail::step_definer<node>;
		if (steps::has_step(x) || steps::has_step(y)) {
			// A symbolic application in a round now has an enclosing
			// comparison. Compare the values it defines on the parameters.
			result<bool> r;
			TAU_TRY(tref eq, second_order::define_steps<node>(on_arguments(of, x, y)));
			return are_rounds_equal<node>(eq, tau::_T());
		}
		if (of.where || (of.kind != tau::wff
			&& (has_division<node>(x) || has_division<node>(y))))
			return are_rounds_equal<node>(on_arguments(of, x, y), tau::_T());
		return of.kind == tau::wff ? are_rounds_equal<node>(x, y) : are_bf_equal<node>(x, y);
	}

	// The least or the @p greatest truth that the copies of a missing comparison leave @p v
	// (with_round_bounds).
	tref end_of(tref v, bool greatest) const {
		const tref bit = others.missing.variable;
		if (!bit) return v;
		const auto type = tau::get(bit).get_ba_type();
		return tau::get(v).substitute(bit, greatest ? tau::_0(type) : tau::_1(type));
	}

	result<bool> varies_with_copies(const round_t& row) const {
		result<bool> r;
		for (size_t p = first_compared(row); p < row.size(); ++p) {
			const tref v = values[p].reps[row[p]],
				least = end_of(v, false), greatest = end_of(v, true);
			if (tau::subtree_equals(least, greatest)) continue;
			TAU_TRY(const bool same, same_value(values[p], least, greatest));
			if (!same) return r.with_value(true);
		}
		return r.with_value(false);
	}

	// The condition on the constants under which @p fm holds at every step.
	result<tref> holds_where(tref fm) const {
		result<tref> r;
		tref where = tau::_T();
		auto there = [&](tref v, tref) -> result<bool> {
			result<bool> ok;
			where = tau::build_wff_and(where, at_all_arguments(v));
			return ok.with_value(!tau::get(where).equals_F());
		};
		TAU_TRY(const bool possible, compare_rounds<node>(fm, tau::_T(), there));
		return r.with_value(possible ? where : tau::_F());
	}

	// The condition on the constants under which the values @p x and @p y of two classes are
	// equal at all arguments.
	result<tref> equal_where(const values_of_call& of, tref x, tref y) const {
		result<tref> r;
		const tref same = on_arguments(of, x, y);
		if (std::ranges::none_of(get_free_vars<node>(same),
			is_child<node, tau::uconst_name>)) return r.with_value(tau::_F());
		if (of.where || of.kind == tau::wff) return holds_where(same);
		return r.with_value(at_all_arguments(same));
	}

	// When the rounds @p rows can be one, at each step: a condition on the constants and on
	// the truths there of the samples @p missing. A comparison has its truth at a step for all
	// streams and arguments. What stands for a long formula with present reads in it
	// (kept_between) can change with these: more is held possible then, and never less.
	result<std::vector<rounds_at_steps>> one_at_steps(const auto& rows,
		const std::map<std::string, tref>& missing) const
	{
		result<std::vector<rounds_at_steps>> r;
		trefs truths, of_known, all;
		subtree_map<node, tref> names, marks;
		std::vector<int_t> backs;
		for (const auto& [name, x] : missing) {
			const size_t type = tau::get(x).get_ba_type();
			all.push_back(tau::build_variable(type));
			names.emplace(x, all.back());
			backs.push_back(get_io_var_shift<node>(x));
			(stands_beside_known(name) ? of_known : truths).push_back(all.back());
			marks.emplace(all.back(),
				tau::get(build_out_var_at_n<node>(name, 0, type)).first());
		}
		const round_t& front = *rows.begin();
		tref one = tau::_T();
		for (size_t p = first_compared(front);
			p < front.size() && !tau::get(one).equals_F(); ++p)
		{
			const auto& of = values[p];
			trefs least, greatest;
			for (const round_t& row : rows) {
				const tref v = of.reps[row[p]];
				if (of.kind == tau::wff) {
					least.push_back(end_of(v, false));
					greatest.push_back(end_of(v, true));
				} else if (row[p] != front[p]) {
					TAU_TRY(const tref same, equal_where(of, of.reps[front[p]], v));
					one = tau::build_wff_and(one, same);
				}
			}
			// all of them are true, or all of them are false
			if (!least.empty()) one = tau::build_wff_and(one, on_arguments(of,
				tau::build_wff_imply(tau::build_wff_or(least),
					tau::build_wff_and(greatest)), tau::_T()));
		}
		one = rewriter::replace<node>(one, names);
		if (!of_known.empty()) one = tau::build_wff_ex_many(of_known,
			at_all_arguments(one, all, false));
		std::vector<rounds_at_steps> steps;
		auto there = [&](tref v, tref, int64_t step) -> result<bool> {
			result<bool> r;
			if (!steps.empty()) steps.back().to = step;
			// where a comparison has its sample no truth is chosen
			subtree_map<node, tref> played;
			for (tref b : tau::get(v).select_all(is<node, tau::bf>))
				for (size_t i = 0; i < all.size(); ++i) if (step >= backs[i]
					&& tau::subtree_equals(tau::get(b).first(), all[i]))
						played.emplace(b, tau::_0(tau::get(b).get_ba_type()));
			if (!played.empty()) v = rewriter::replace<node>(v, played);
			TAU_TRY(v, normalize_non_temp<node>(at_all_arguments(v, truths)));
			auto bound = [&](bool every) -> result<tref> {
				trefs open = get_free_vars<node>(v);
				std::erase_if(open, [&](tref x) {
					return !subtree_vec_contains<node>(truths, x); });
				if (open.empty()) return result<tref>{}.with_value(v);
				return normalize_non_temp<node>(every
					? tau::build_wff_all_many(open, v) : tau::build_wff_ex_many(open, v));
			};
			TAU_TRY(const tref surely, bound(true));
			TAU_TRY(const tref possibly, bound(false));
			steps.push_back({ step, std::numeric_limits<long long>::max(),
				tau::geth(rewriter::replace<node>(v, marks)),
				tau::geth(surely), tau::geth(possibly) });
			return r.with_value(!tau::get(possibly).equals_F());
		};
		TAU_TRY([[maybe_unused]] const bool whole,
			compare_rounds<node>(one, tau::_T(), there));
		return r.with_value(std::move(steps));
	}

	// Where rounds are one: a condition on the constants, or, where they are one for some
	// truths of the missing comparisons alone, the question for these (rounds_are_one).
	struct agreed {
		tref where;
		bool chosen = false;
	};

	// Each comparison that lacks its sample is true or false on its own at each place where
	// it is written, and the copies that the recursion makes of a place share its truth
	// (with_missing_samples). The condition on the constants under which the rounds @p rows
	// say the same whatever these truths are. Where that hangs on them, the question for
	// them if the start marks them, or nothing.
	result<std::optional<agreed>> agreement(const auto& rows) const {
		result<std::optional<agreed>> r;
		const round_t& front = *rows.begin();
		tref same = tau::_T();
		for (const round_t& row : rows) {
			TAU_TRY(const bool varies, varies_with_copies(row));
			if (varies) same = tau::_F();
			for (size_t p = first_compared(row); p < row.size()
				&& !tau::get(same).equals_F(); ++p)
			{
				if (row[p] == front[p]) continue;
				const auto& of = values[p];
				TAU_TRY(const tref equal, equal_where(of, of.reps[front[p]], of.reps[row[p]]));
				same = tau::build_wff_and(same, equal);
			}
		}
		if (tau::get(same).equals_T()) return r.with_value(agreed{ same });
		if (!tau::get(same).equals_F()) { TAU_TRY(same, normalize_non_temp<node>(same)); }
		const auto missing = missing_samples(rows);
		if (missing.empty() && !others.missing.variable) return r.with_value(agreed{ same });
		TAU_TRY(auto steps, one_at_steps(rows, missing));
		tref possible = tau::_T();
		for (const auto& at : steps) possible = tau::build_wff_and(possible, at.possibly->get());
		TAU_TRY(const bool settled, are_nso_equivalent<node>(same, possible));
		if (settled) return r.with_value(agreed{ same });
		const bool between_ends = std::ranges::any_of(missing,
			[](const auto& x) { return stands_beside_known(x.first); });
		if (between_ends) *others.missing.between_ends = true;
		if (!others.missing.choices || others.missing.variable
			|| values[0].kind != tau::wff || between_ends)
				return r.with_value(std::nullopt);
		auto& choices = *others.missing.choices;
		choices.push_back(std::move(steps));
		return r.with_value(agreed{ tau::build_bf_eq_0(build_out_var_at_n<node>(
			rounds_are_one + std::to_string(choices.size() - 1), 0,
			get_ba_type_id<node>(bool_carrier_type<node>()))), true });
	}

	// The refusal where the value hangs on which of the rounds @p rows are one (agreement).
	result<tref> hangs_on_missing(const auto& rows) const {
		result<tref> r;
		if (others.missing.variable) return r.with_error(code::unsupported_operation,
			"calls bring a comparison with this value of an earlier step "
			"into a round, possibly more than once. Tau cannot determine "
			"from its bounds whether the copies change the selected result",
			{{label::value, truncate_for_message(TAU_TO_STR(others.missing.read))}});
		// two of them show it
		const auto missing = missing_samples(rows);
		std::string written;
		for (const auto& [name, _] : missing | std::views::take(2))
			written += (written.empty() ? "" : " and ")
				+ truncate_for_message(TAU_TO_STR(
					others.missing.comparisons->at(name).written));
		const tref read = others.missing.comparisons->at(missing.begin()->first).read;
		return r.with_error(code::unsupported_operation, "the read " + TAU_TO_STR(read)
			+ " is a read before step 0 at the first steps, and the value of the "
			"recurrence can depend on it there: a comparison is true or false on its "
			"own at each place where it is written, here " + written + ". "
			+ cover_read_advice<node>(form, get_io_shift<node>(read)),
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});
	}

	// A term follows one branch at a time. Stop at the first mismatch
	// on that branch, even if earlier rounds depend on other constants.
	tref branch(tref guard) const {
		if (!others.path || values[0].kind == tau::wff
			|| tau::get(guard).equals_T() || tau::get(guard).equals_F()) return guard;
		for (const auto& branch : *others.path)
			if (tau::subtree_equals(branch.guard, guard))
				return branch.yes ? tau::_F() : tau::_T();
		others.path->push_back({ guard });
		return tau::_T();
	}

	result<tref> search(tref fallback, bool first, bool last, tref written);

	answer needs_own_value(result<tref> why) {
		circles = true;
		return { std::move(why), true };
	}
	answer cyclic(tref call) {
		result<tref> r;
		return needs_own_value(r.with_error(code::type_error,
			"the recurrence relation is cyclic because this call needs its own value",
			{{label::value, truncate_for_message(TAU_TO_STR(call))}}));
	}

private:
	tref main_at(size_t i) const {
		return build_enumerated_main_step<node>(form, i, arity);
	}

	static tref ref_of(tref call) { return unwrap_to_ref<node>(call); }

	// What tells an index that does not move: its number, or one below any for a constant.
	static int_t at_rest(const call_index& i) {
		return i.kind == call_index::other
			? call_index::left_out - 1 - static_cast<int_t>(i.name) : i.value;
	}

	static tref fallback_of(tref call) { return tt(ref_of(call)) | tau::fp_fallback | tt::ref; }

	// Whether the call @p call at @p at is a round of the one asked for.
	bool is_round(tref call, const indexes& at) const {
		for (size_t k = 0; k < at.size(); ++k)
			if (k != axis && at[k] != own[k]) return false;
		if (!rows) return true;
		const tref fallback = fallback_of(call);
		return fallback == default_of_rounds || (fallback && default_of_rounds
			&& tau::subtree_equals(fallback, default_of_rounds));
	}

	// The search whose rounds change last what moves by @p moves, and the outermost one
	// where nothing does.
	recurrence_values& home_of(const moves_t& moves) {
		const size_t last = std::ranges::max(moves);
		recurrence_values* home = this;
		while (home->outer && home->level > last) home = home->outer;
		return *home;
	}

	// A coordinate passed unchanged to other unused coordinates has no
	// effect. Compute the greatest set of such positions. A number, an
	// equality of two head indexes, a shift or a use as data observes it.
	// Require coverage too. Otherwise the value could contain the original
	// indexed call itself, for example g[n,0] without a base case.
	void find_unused_indexes() {
		std::map<position, std::vector<position>> sends;
		std::set<position> used;
		std::set<rr_sig> covered;
		// A general head with shifts on one coordinate covers a tail.
		// Fixed heads with no shifts can cover the remaining prefix.
		std::map<position, int_t> tails;
		std::map<position, std::set<int_t>> bases;
		for (size_t i = 0; i < relation.rules.size(); ++i) {
			const auto& rule = relation.rules[i];
			if (rule.at.size() < 2) continue;
			const auto& [head, body] = rules->ordered[i];
			const tref ref = ref_of(head->get());
			const rr_sig sig = get_rr_sig<node>(ref);
			std::map<uint64_t, size_t> letters;
			std::map<size_t, int_t> fixed, shifts;
			bool any = rule.any_arguments;
			for (size_t k = 0; k < rule.at.size(); ++k) {
				const auto& a = rule.at[k];
				if (a.kind != call_index::relative) {
					used.emplace(sig, k);
					if (a.kind == call_index::number) fixed[k] = a.value;
					else any = false;
				} else if (auto [it, fresh] = letters.emplace(a.name, k); !fresh) {
					used.emplace(sig, k);
					used.emplace(sig, it->second);
					any = false;
				} else unused.emplace(sig, k);
			}
			for (tref part : { ref, body->get() })
				for (tref x : tau::get(part).select_top(is<node>({
					tau::offsets, tau::capture })))
					if (const auto& t = tau::get(x); t.is(tau::capture)
						&& letters.contains(t.data()))
						used.emplace(sig, letters.at(t.data()));
			for (const auto& c : rule.calls) for (size_t k = 0; k < c.at.size(); ++k) {
				const auto& a = c.at[k];
				if (a.kind != call_index::relative || !letters.contains(a.name)) continue;
				const size_t j = letters.at(a.name);
				if (a.value) {
					used.emplace(sig, j);
					shifts[j] = std::max(shifts[j], a.value);
				} else sends[{ sig, j }].emplace_back(c.sig, k);
			}
			if (!any) continue;
			if (fixed.empty() && shifts.empty()) covered.insert(sig);
			if (fixed.size() == 1 && shifts.empty())
				bases[{ sig, fixed.begin()->first }].insert(fixed.begin()->second);
			if (fixed.empty() && shifts.size() == 1) {
				const auto [j, d] = *shifts.begin();
				int_t& tail = tails.try_emplace({ sig, j }, d).first->second;
				tail = std::min(tail, d);
			}
		}
		for (const auto& [p, d] : tails) {
			int_t k = 0;
			while (k < d && bases[p].contains(k)) ++k;
			if (k == d) covered.insert(p.first);
		}
		while (std::erase_if(unused, [&](const position& p) {
			return used.contains(p) || !covered.contains(p.first)
				|| std::ranges::any_of(sends[p], [&](const position& to) {
					return !unused.contains(to); });
		})) check_limits();
	}

	// Choose the same representative for all values of unused coordinates.
	// Thus g[i,i-1] can reuse g[i-1,i-1] if only the second
	// index matters. The written occurrence stays in the caller's frame.
	tref representative(tref call, const rr_sig& sig, const indexes& at, moves_t& moves) const {
		const tref offsets = tt(ref_of(call)) | tau::offsets | tt::ref;
		trefs parts;
		for (size_t k = 0; k < moves.size(); ++k) {
			if (at[k].kind == call_index::empty || !unused.contains({ sig, k })) continue;
			moves[k] = 0;
			if (parts.empty()) parts = tau::get(offsets).get_children();
			parts[k] = tau::get(tau::offset, tau::get_integer(0));
		}
		if (parts.empty()) return call;
		return with_call_part<node>(call, tau::get(tau::offsets, parts));
	}

	static rewriter::rules without_types(const rewriter::rules& typed) {
		auto strip = [](const htref& h) { return tau::geth(untype_all<node>(h->get())); };
		rewriter::rules out;
		for (const auto& [head, body] : typed)
			out.emplace_back(strip(head), strip(body));
		return out;
	}

	// The relations of @p rules, by what @p key makes of their signature, whose value
	// at given arguments is not their value at fresh variables with the arguments
	// put in: one with a rule whose parameters are not distinct variables
	// (`g[n](x, x) := T`), or which hands a parameter of its own to such a relation.
	static std::set<rr_sig> selecting(const rewriter::rules& rules, auto key)
	{
		std::set<rr_sig> found;
		auto hands_parameter = [&](tref body) {
			return tau::get(body).find_top([&](tref ref) {
				if (!is<node, tau::ref>(ref)) return false;
				const rr_sig sig = get_rr_sig<node>(ref);
				return found.contains(key(sig))
					&& std::ranges::any_of(second_order::call_arguments<node>(ref),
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

	result<tref> unsupported(const char* why, tref call) const {
		result<tref> r;
		return r.with_error(code::unsupported_operation,
			std::string("the recurrence cannot be computed: ") + why,
			{{label::value, truncate_for_message(TAU_TO_STR(call))},
			 {label::name, truncate_for_message(TAU_TO_STR(form))}});
	}

	// The largest of the indexes @p at that the rounds of this search move, or -1.
	int_t top_of(const indexes& at, const moves_t& moves) const {
		int_t top = -1;
		for (size_t k = 0; k != at.size(); ++k)
			if (moves[k] == level) top = std::max(top, at[k].value);
		return top;
	}

	// Adds to @p f the calls that rule @p i makes at the indexes of its call. Below the
	// numbers of the rules a call can be made by a number and by a letter: it moves then.
	void add_calls(frame& f, size_t i) const {
		const indexes at = indexes_of_ref<node>(ref_of(f.call));
		const auto& rule = relation.rules[i];
		std::map<uint64_t, std::pair<int_t, size_t>> letters;
		for (size_t k = 0; k != at.size(); ++k) {
			auto& [value, moves] = letters[rule.at[k].name];
			value = at[k].value;
			moves = std::max(moves, f.moves[k]);
		}
		for (const auto& call : rule.calls) {
			indexes to = call.at;
			moves_t moves;
			for (call_index& k : to) {
				const bool relative = k.kind == call_index::relative;
				moves.push_back(relative ? letters[k.name].second : 0);
				if (relative) k = { call_index::number,
					letters[k.name].first - k.value, 0 };
			}
			moves_t& known = f.makes.try_emplace({ call.sig, to }, moves)
				.first->second;
			for (size_t k = 0; k != moves.size(); ++k)
				known[k] = std::max(known[k], moves[k]);
		}
	}

	moves_t moves_of(const frame& f, const rr_sig& sig, const indexes& at) const {
		const auto it = f.makes.find({ sig, at });
		return it == f.makes.end() ? moves_t(at.size()) : it->second;
	}

	// One round of the calculation of @p f: the value once there is nothing left to put
	// in, none while it goes on, with the question in `asked` where it needs one.
	std::optional<answer> advance(frame& f) {
		if (rows && has_empty_place<node>(f.call)) return whole_row(f);
		expansion_round round;
		expansion_pass<node> pass(*rules, round);
		if (!f.now) {
			std::vector<size_t> branches;
			// Keep a choice in the value whenever its algebra admits
			// the head test. Only a remaining open test divides the cell.
			const scoped_value here{ argument_region<node>::current,
				region ? &regions[region - 1] : nullptr };
			const auto taken = pass.rule_of(f.call, rule_counting,
				shifted && (!direct || region) ? &branches : nullptr);
			round.count(*rules);
			if (region && taken.fit == rule_fit::takes) regions[region - 1].split = nullptr;
			if (taken.fit == rule_fit::open && !branches.empty())
				needs_table = true;
			if (taken.fit != rule_fit::takes) return without_rule(f, taken.fit);
			for (size_t i : branches) add_calls(f, i);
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
		bool waits = false;
		for (auto* of = this; of; of = of->outer) {
			if (of->asked && !tau::get(next).find_top([of](tref n) {
				return tau::subtree_equals(n, of->asked->written); })) of->asked.reset();
			waits |= of != this && of->asked;
		}
		if (waits) throw asked_outside{};
		if (round.took && !pass.failed) {
			f.now = canonize_quantifier_ids<node>(next);
			if (!f.seen.insert(expansion_state<node>(f.now)).second && !asked)
				return needs_own_value(
					definition_expansion_cycles<node>(f.now));
			return {};
		}
		// The hooks can fold a guard or an argument even without a rule.
		if (!pass.failed) f.now = next;
		if (asked || put_in_fixed_points(f)) return {};
		return finished(f);
	}

	// The value of the call of @p f, the fixed point over its empty place.
	std::optional<answer> whole_row(frame& f) {
		const scoped_value here(row, &f);
		const auto& call = tau::get(f.call);
		const auto kind = call.get_type();
		const rr_sig sig = get_rr_sig<node>(f.call);
		try {
			auto value = others.calculate(f.call, kind, sig.offset_arity,
				others.get_fallback(kind, call.first()), sig, nullptr, this);
			if (value.has_value() && tau::subtree_equals(value.value(), f.call))
				return answer{ unsupported("a round needs the value of this row, and it "
					"hangs on a constant or on a missing definition", f.call) };
			const bool circle = !value.has_value() && std::ranges::any_of(f.lacks,
				[](const lack& l) { return l.why.circle; });
			return answer{ std::move(value), circle };
		} catch (const asked_outside&) {
			if (!asked) throw;
			return {};
		}
	}

	// What is known of the call @p call in the body of @p f: its value, or that it stays,
	// until an answer to what it asks for. The rules say what a call without an index is.
	std::optional<told> tell(frame& f, tref call) {
		const tref ref = ref_of(call);
		const rr_sig sig = get_rr_sig<node>(ref);
		const indexes at = indexes_of_ref<node>(ref);
		// Plain helpers can also select by equality or count down
		// inside a round. A return to a template must be visible here.
		if (at.empty()) {
			if (!shifted) return {};
			auto nested = [this](size_t i) {
				return std::ranges::any_of(relation.rules[i].calls, [this](const auto& c) {
					return c.at.empty() && rules->by_call.contains(c.sig); });
			};
			if (!selects.contains(sig) && std::ranges::none_of(rules->candidates(call), nested))
				return {};
		}
		if (std::ranges::any_of(at, [](const call_index& i) {
			return i.kind != call_index::number && i.kind != call_index::empty; })
			|| (std::ranges::contains(at, call_index::empty, &call_index::kind)
				&& !rules->fixed_point(ref))) return {};
		const moves_t moves = moves_of(f, sig, at);
		recurrence_values& home = at.empty() ? *this : home_of(moves);
		if (&home == this) return value_of(f, call, sig, at, moves);
		const told known = home.value_of(*home.row, call, sig, at, moves);
		if (!known.value && !lacking(f, call)) for (const lack& l : home.row->lacks)
			if (tau::subtree_equals(l.call, call)) f.lacks.push_back({ call, {
				result<tref>(l.why.value.report()), l.why.circle } });
		return known;
	}

	// What is known here of the call @p call, one of the relation @p sig at @p at. The
	// frame @p f gets the answer to what is asked.
	told value_of(const frame& f, tref call, const rr_sig& sig, const indexes& at,
		moves_t moves)
	{
		const tref ref = ref_of(call);
		const tref written = call;
		if (!unused.empty() && at.size() > 1) call = representative(call, sig, at, moves);
		const auto& saved = memory[{ region, moves }];
		const trefs args = second_order::call_arguments<node>(ref);
		tref as = call, key = call;
		// The requested relation needs every tuple. A helper may
		// be defined only at the tuples the caller supplies.
		const bool selected = selects.contains(sig);
		const bool whole = (selected || region) && shifted && sig == main_sig
			&& moves == initial && !at.empty() && is_round(call, at);
		const bool here = whole && (!direct || region)
			&& std::cmp_equal(at[axis].value, step);
		auto symbolic = [](tref a) {
			return tau::get(a).find_top(is<node>({ tau::variable, tau::ref })) != nullptr;
		};
		const bool by_value = (direct && !here) || (selected && !whole)
			|| ((!shifted || here) && std::ranges::none_of(args, symbolic));
		bool instance = false;
		if (!by_value && !args.empty()) {
			const trefs own = second_order::call_arguments<node>(ref_of(f.call));
			for (tref a : args) if (!subtree_vec_contains<node>(own, a)) {
				key = with_fresh_args(call);
				instance = !saved.partial.empty() && saved.partial.contains(key)
					&& !holds_fresh(call);
				break;
			}
		}
		if (by_value && !std::ranges::all_of(args, [this](tref a) {
			return rules->is_written_out(a); })) return told{};
		auto it = saved.known.find(key);
		if (it == saved.known.end() && (by_value || instance)) {
			// A completed row already contains the result at these
			// arguments. Use its template before asking the older rules
			// again with another layer of operations on their arguments.
			if (region && whole && std::cmp_less(at[axis].value, step)) {
				const int_t previous = at[axis].value;
				if (const size_t p = lookup_row(previous, call).place) {
					const auto& cells = memory.at({ p, moves }).known;
					if (auto cell = cells.find(with_fresh_args(call));
						cell != cells.end() && cell->second) {
						read(previous);
						return told{ &*cell->second, call };
					}
				}
			}
			as = key = with_computed_args(call);
			if (!key) return told{};
			if (instance || key != call) it = saved.known.find(key);
		}
		if (it == saved.known.end()) {
			// An outer call can discard its arguments. Before following a
			// failed general calculation at a new argument, let the other
			// calls supply a guard or the argument itself.
			if ((!instance || !asked) && !lacking(f, written))
				asked = question{ key, moves, written };
			return told{};
		}
		read(top_of(at, moves));
		if (!it->second) return told{};
		return told{ &*it->second, as };
	}

	// @p call with each argument at its value: `y | x` at 2 and 1 is 3, and at 3 and 1
	// again. As the rules write them, `2 | 1`, `(2 | 1) | 1` and so on, the arguments would
	// make a new call of each step.
	tref with_computed_args(tref call) {
		return with_arguments<node>(call, [this](tref arg, size_t) {
			if (!tau::get(arg).is(tau::bf)
				|| tau::get(arg).find_top(is<node, tau::ref>)) return arg;
			auto value = outcome.merge_take(
				bf_reduced_dnf<node>(fuse_constants<node>(arg)));
			return value ? *value : nullptr;
		});
	}

	bool holds_fresh(tref n) const {
		return tau::get(n).find_top([this](tref m) {
			return is<node, tau::variable>(m) && parameters.contains(m); }) != nullptr;
	}

	// The value of a call at @p top, the largest index that moves, is used at this step.
	void read(int_t top) {
		if (top < 0 || step <= static_cast<size_t>(top) + window + 1) return;
		window = step - static_cast<size_t>(top) - 1;
		comparable_from = std::max(comparable_from, step);
	}

	// A moving index is recorded by its distance below the largest moving
	// index. At the initial step all indexes and distances are zero.
	size_t place_of(tref call, const moves_t& moves, std::vector<int_t> below) {
		const tref ref = ref_of(call);
		const auto& t = tau::get(call);
		tref args = tt(ref) | tau::ref_args | tt::ref;
		if (rows && fallback_of(ref)) {
			// The rows of two fallbacks are two values.
			trefs parts = tau::get(ref).get_children();
			std::erase_if(parts, is<node, tau::offsets>);
			args = tau::get(tau::get(ref).value, parts);
		}
		const size_t place = places[{ get_rr_sig<node>(ref), t.get_ba_type(), moves,
			std::move(below), region }].try_emplace(args ? args : tau::_T(), values.size())
				.first->second;
		if (place == values.size()) values.push_back({ t.get_type(),
			region ? regions[region - 1].where : nullptr });
		return place;
	}

	// Keeps the value @p v of the call of @p f: the representative of its class, so that
	// what is calculated from it depends on the class alone. The class, where an index
	// moves.
	result<size_t> remember(const frame& f, tref v) {
		result<size_t> r;
		// Calls can bring in binders beside free variables of the caller.
		v = canonize_quantifier_ids<node>(v);
		size_t c = 0;
		const indexes at = indexes_of_ref<node>(ref_of(f.call));
		if (const int_t top = top_of(at, f.moves); top >= 0) {
			std::vector<int_t> below(at.size());
			for (size_t k = 0; k != at.size(); ++k)
				below[k] = f.moves[k] == level ? top - at[k].value : at_rest(at[k]);
			const size_t place = place_of(f.call, f.moves, std::move(below));
			TAU_TRY(c, class_of(values[place], v));
			v = values[place].reps[c];
			classes[top][place] = c;
			read(top);
			if (!past_numbers(at, f.moves))
				comparable_from = std::max(comparable_from, step);
		}
		auto& kept = memory[{ region, f.moves }].known[f.call];
		if (!tau::subtree_equals(v, f.call)) kept.emplace(value_rule(f.call, v));
		return r.with_value(c);
	}

	entry value_rule(tref call, tref v) const {
		return entry(rewriter::rule{ tau::geth(rewriter::replace<node>(call, parameters)),
			tau::geth(rewriter::replace<node>(v, parameters)) });
	}

	// Whether which rule takes a call at the indexes @p at, of which @p moves tells what
	// moves, is the same at every later step. Each that moves counts: in g[2,1] the
	// second can still be at a number of a rule when the first is past them all.
	bool past_numbers(const indexes& at, const moves_t& moves) const {
		if (top_of(at, moves) < 0) return false;
		for (size_t k = 0; k != at.size(); ++k)
			if (moves[k] == level && (std::cmp_less_equal(at[k].value, max_lookback)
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
		if (fit != rule_fit::no || (rows && has_empty_place<node>(call)
			&& rules->fixed_point(call))) return unsupported("a relation that selects its "
			"rule by its arguments is called with an argument whose value "
			"depends on itself", call);
		if (untyped_rules->fit_of(untype_all<node>(call)) != rule_fit::no)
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
			if (get_rr_sig<node>(ref_of(call)).offset_arity // a row, or one cell (tell)
				|| !others.rules->fixed_point(call) || others.reaches_circular_value(call)
				|| lacking(f, call)) continue;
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
		auto needed = [&](tref call) {
			if (!subtree_vec_contains<node>(left, call)) return false;
			if (!a.value.has_value()) return true;
			const tref ref = ref_of(call);
			return tau::get(a.value.value()).find_top([&](tref n) {
				if (!is_definition_call<node>(n)) return false;
				if (tau::subtree_equals(n, call)) return true;
				// Reduction can expand u(x) into u(0) and u(1).
				// An existing sibling has its own answer.
				if (subtree_vec_contains<node>(left, n)) return false;
				const tref other = ref_of(n);
				return get_rr_sig<node>(ref) == get_rr_sig<node>(other)
					&& indexes_of_ref<node>(ref) == indexes_of_ref<node>(other);
			}) != nullptr;
		};
		for (lack& l : f.lacks) {
			if (needed(l.call)) return std::move(l.why);
			not_needed(outcome, l.call, std::move(l.why.value).report());
		}
		return a;
	}

	static bool lacking(const frame& f, tref call) {
		return std::ranges::any_of(f.lacks, [call](const lack& l) {
			return tau::subtree_equals(l.call, call); });
	}

	// The body @p step with nothing left to put in, as it is compared.
	//
	// The round reads streams and tests the clock at the step of its caller.
	result<tref> reduced(tref step, typename node::type kind) const {
		result<tref> r;
		// Compare rounds as functions of their image choices. In
		// particular a test in a round can be negated by the caller.
		// Its operator's domain is imposed only on the final question.
		TAU_TRY(step, second_order::name_operator_images<node>(step));
		using steps = second_order::detail::step_definer<node>;
		if (steps::has_step(step)) {
			if (kind == tau::wff) {
				TAU_TRY(step, second_order::define_steps<node>(step));
			} else {
				step = steps::reduce(step);
				// A symbolic step is not a Boolean polynomial in its argument.
				if (steps::has_step(step)) return r.with_value(step);
			}
		}
		// The values put in can cover a divisor. Then the quotient folds as any other,
		// which its mark prevented, and a normal form keeps no mark.
		if (has_division<node>(step))
			step = tau::reget(without_covered_divisions<node>(step));
		if (has_division<node>(step) || (kind != tau::wff && holds_fixed_point_term(step)))
			return r.with_value(step);
		TAU_TRY_OR(tref value, kind != tau::wff ? bf_reduced_dnf<node>(step)
			: has_temp_var<node>(step) ? normalize_non_temp<node>(step)
			: normalize<node>(step),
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
			if (has_empty_place<node>(call)) sig.offset_arity = 0;
			kept = kept || kept_in_terms.contains(sig);
			sig.offset_arity = 0;
			if (selects_fixed_point.contains(sig)) return false;
		}
		return kept;
	}
};

/**
 * @internal
 * @brief Resolve a fixed point at successive numbers in the place left empty.
 *
 * Only rules reached by @p call_sig affect this search. Without a signature
 * all rules participate. A repeated state includes every class a later step
 * can read. The requested relation must agree at all tuples throughout the
 * period, even when a helper changes. Otherwise @p fallback selects a value
 * or the first or last row. An unresolved call stays open wherever a later
 * definition could change the result.
 *
 * With @p writing the trace checks need the selected index wherever a
 * comparison may lack a sample, even if its value has folded.
 * @endinternal
 */
template <NodeType node>
result<tref> calculate_fixed_point(const rr<node>& defs,
	tref form, typename node::type nt, size_t offset_arity,
	tref fallback, std::optional<rr_sig> call_sig = {}, bool writing = false)
{
	return fixed_point_transformer<node>(defs).calculate(form, nt,
		offset_arity, fallback, call_sig, writing ? form : nullptr);
}

// Refuses a call @p form of a fixed point that has no rounds, or whose rules or fallback are
// not of its type @p nt. @p rules: those that it reaches.
template <NodeType node>
result<void> check_fixed_point_call(const rr<node>& rules, tref form, typename node::type nt,
	size_t offset_arity, tref fallback, const std::optional<rr_sig>& call_sig)
{
	using tau = tree<node>;
	result<void> r;
	const auto ft = tau::get(fallback).get_type();
	if (ft != tau::first_sym && ft != tau::last_sym && ft != nt) {
		return r.with_error(code::type_error,
			"the fallback of the fixed point call does not have the "
			"type of the call", {{label::value,
				truncate_for_message(TAU_TO_STR(form))}});
	}

	if (offset_arity > 1 && !has_empty_place<node>(form)) {
		auto at = [&](const trefs& places) {
			return truncate_for_message(TAU_TO_STR(with_call_part<node>(form,
				tau::get(tau::offsets, places))));
		};
		const tref none = tau::get(tau::offset, tau::get(tau::empty_index));
		trefs first(offset_arity, tau::get(tau::offset, tau::get_integer(0)));
		first.front() = none;
		return r.with_error(code::type_error, "the call has no index, and the recurrence "
			"relation has " + std::to_string(offset_arity) + ". Write each place between the "
			"brackets and leave empty the ones the fixed point goes over, as in "
			+ at(trefs(offset_arity, none)) + ", or in " + at(first),
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});
	}

	// The relative rule must be one of the called relation: with initial
	// conditions alone it has no steps, whatever the relations
	// it reaches have.
	const size_t axis = place_of_rounds<node>(form);
	if (std::ranges::none_of(rules.rec_relations, [&](const auto& rule) {
		const tref head = unwrap_to_ref<node>(rule.first->get());
		if (!head || (call_sig && get_rr_sig<node>(head) != *call_sig)) return false;
		const auto at = indexes_of_ref<node>(head);
		return axis < at.size() && at[axis].kind == call_index::relative; }))
		return r.with_error(code::type_error, "write the index of the "
			"call, as in f[0](x): without one it asks for a fixed point, "
			"and the recurrence relation has no rules other than initial "
			"conditions",
			{{label::value, truncate_for_message(TAU_TO_STR(form))}});

	// `nt` (the call site's type) must match every rule of this call's
	// signature, not every rule in `rules` -- the latter is the whole
	// reachable definition set, most of which belongs to other calls --
	// or the loop would spin silently.
	for (const auto& rule : rules.rec_relations) {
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
	return r.with_value();
}

template <NodeType node>
result<tref> fixed_point_transformer<node>::calculate(tref form, type nt,
	size_t offset_arity, tref fallback, std::optional<rr_sig> call_sig, tref original,
	recurrence_values<node>* outer) const
{
	result<tref> r;
	// The search reads the indexes a rule gives as numbers: the
	// shift hook folds `n - 1` at n = 2 to 1, and does not take a step to
	// an index below 0. Hooks on whatever the caller's setting, so that a
	// caller writing calls out with the hooks off (check_spec_time) gets
	// the value the decision reads.
	use_hooks_guard<node> hooks_on(true);
	form = tau::reget(form);
	// the arguments of the templates (with_fresh_args) are named apart
	trefs named{ form, fallback };
	for (const auto& [head, body] : defs.rec_relations)
		named.insert(named.end(), { head->get(), body->get() });
	const fresh_name_scope<node> names(named);
	// Only the rules the call reaches decide it: another relation's rule
	// would move the first index the search takes.
	const rr<node> nso_rr = call_sig
		? rules_reached_by_call<node>(defs, call_sig.value()) : defs;
	// The finite rules already folded their guarded bodies. Only the writer
	// still has the reads of the original rules, including those of a term.
	tref written = original;
	if (original && !writing.for_rule) {
		if (writing.rules && ltl_finite_routing()) {
			if (!reads_other_steps<node>(original,
				{ .within = defs.main->get(), .rules = writing.rules })) written = nullptr;
		} else if (!reads_other_steps<node>(original)
			&& std::ranges::none_of(nso_rr.rec_relations, [](const auto& rule) {
				return reads_other_steps<node>(rule.second->get()); })) written = nullptr;
	}
	LOG_TRACE << "calculate_fixed_point/nso_rr: " << LOG_RR(nso_rr);
	LOG_TRACE << "calculate_fixed_point/form: " << LOG_FM(form);
	LOG_DEBUG << "Calculating the fixed point of the call: " << LOG_FM(form);

	TAU_TRY_VOID(check_fixed_point_call<node>(nso_rr, form, nt, offset_arity, fallback,
		call_sig));
	if (call_sig) {
		TAU_TRY(auto selected, operator_rounds(nso_rr, form, *call_sig));
		// The seed may already answer every comparison, but only the
		// successor has the step's reads. As in value_at, the writer
		// needs the indexed call with the original arguments.
		if (selected) {
			use_hooks_guard<node> hooks(!written);
			return r.with_value(build_enumerated_main_step<node>(
				written ? written : form, written ? 1 : *selected, 1));
		}
	}
	const auto ft = tau::get(fallback).get_type();
	const bool first = ft == tau::first_sym, last = ft == tau::last_sym;
	recurrence_values<node> steps(defs, nso_rr, form, offset_arity, outer);
	steps.others.path = path;
	steps.others.missing = missing;
	// A question for the truths of missing comparisons is new each time, and rounds that
	// hold one would never repeat.
	if (outer) steps.others.missing.choices = nullptr;
	TAU_TRY_VOID(steps.follow_indexes());
	auto answer = steps.search(fallback, first, last, written);
	if (answer.has_value() || !(steps.countdown || steps.needs_table)) return answer;

	std::vector<argument_region<node>> regions;
	if (!steps.countdown) regions.push_back({ tau::_T() });
	for (;;) {
		check_limits();
		recurrence_values<node> table(defs, nso_rr, form, offset_arity, outer);
		table.others.path = path;
		table.others.missing = steps.others.missing;
		table.shifted = steps.shifted;
		table.direct = true;
		if (!regions.empty()) {
			// Every refinement must use the same parameters for the
			// conditions, the saved rules and their later instances.
			const tref open = steps.with_fresh_args(form);
			table.fresh = steps.fresh;
			table.parameters = steps.parameters;
			table.lookup = true;
			table.regions = std::move(regions);
			for (size_t p = 1; p <= table.regions.size(); ++p) {
				table.region = p;
				table.add_subject(open);
			}
			table.region = 0;
		} else if (!table.list_arguments()) return answer;
		auto retry = table.search(fallback, first, last, written);
		if (retry.has_value()) steps.not_needed(retry, form, std::move(answer).report());
		if (retry.has_value() || !table.region) return retry;
		// A head test can be needed before the first same-round
		// dependency is seen. Its instances still need a finite table.
		if (table.countdown) {
			regions.clear();
			continue;
		}
		regions = std::move(table.regions);
		auto& yes = regions[table.region - 1];
		const tref test = std::exchange(yes.split, nullptr);
		if (!test) return retry;
		// Compare earlier rounds on the finer partition too. An
		// equality first tested well into the loop can change its start.
		auto no = yes;
		yes.decided.emplace(test, true);
		no.decided.emplace(test, false);
		yes.where = tau::build_wff_and(yes.where, test);
		no.where = tau::build_wff_and(no.where, tau::build_wff_neg(test));
		regions.push_back(std::move(no));
	}
}

// Without a convergence proof the whole rows determine the loop,
// including its earliest beginning and the index the writer needs.
template <NodeType node>
result<tref> recurrence_values<node>::search(tref fallback, bool first,
	bool last, tref written)
{
	result<tref> r;
	// The writer inserts actual arguments after selection. A folded
	// entry alone cannot certify their reads in two different texts.
	// In finite mode even the uses of a parameter can have folded away
	// in the search rules. Only the original rules certify their reads.
	bool needs_text = written && ltl_finite_routing();
	if (!needs_text && written && reads_other_steps<node>(written)) {
		const auto given = second_order::call_arguments<node>(ref_of(written));
		const auto used = rules->observed_arguments();
		for (size_t j = 0; j < given.size(); ++j)
			needs_text |= used.contains({ main_sig, j }) && reads_other_steps<node>(given[j]);
	}
	const tref whole = direct ? nullptr : prepare();
	if (whole && !rules->partial && !others.missing.variable && !needs_text)
		if (tref v = settled_value(whole, written); v && !holds_fresh(v)
			&& !tau::get(v).find_top(is_definition_call<node>)) return reduced(v, values[0].kind);
	// The text of the call for a value of it. Beside a question for the truths of missing
	// comparisons the value holds the same marks, unless an argument has reads of its own.
	auto as_written = [&](bool marked) { return marked && !needs_text ? nullptr : written; };
	const size_t start = max_lookback - std::min(max_lookback, window);
	std::vector<round_t> rounds; // of the call from start on
	std::map<std::vector<size_t>, size_t> states; // to the last index
	for (size_t i = start; ; ++i) {
		TAU_TRY(round_t row, at_step(i));
		rounds.push_back(std::move(row));
		const size_t c = rounds.back().front();
		const auto [seen, inserted] = states.emplace(state(), i);
		if (inserted) continue;
		const size_t from = std::exchange(seen->second, i);
		if (from < comparable_from) continue;

		// The values repeat from `from` on, every i - from steps.
		const auto loop = std::ranges::subrange(rounds.begin()
			+ static_cast<std::ptrdiff_t>(from - start), rounds.end() - 1);
		const std::set<round_t> looped(loop.begin(), loop.end());
		bool spread = false;
		for (const round_t& row : looped) {
			TAU_TRY(spread, varies_with_copies(row));
			if (spread) break;
		}
		if (!spread && looped.size() == 1) {
			// The returning step has applied the rule. Its predecessor
			// may be a base case with the same value and no reads.
			TAU_TRY(tref value, value_at(written ? i : i - 1, c, written));
			LOG_DEBUG << "Fixed point reached at step " << LOG_VAL(i)
				<< ": " << LOG_FM(value);
			return r.with_value(value);
		}
		auto any_open = [&](bool own) {
			return std::ranges::any_of(looped, [&](const round_t& row) {
				return holds_open(row, own); }); };
		// whether the values go round hangs on the very value asked for
		auto fail = [&](result<tref>&& why) {
			r.merge(std::move(why));
			return std::move(r);
		};
		if (any_open(true)) return fail(cyclic(form).value);
		const bool open = any_open(false);
		auto left_open = [&] {
			if (!open || std::ranges::any_of(looped, [&](const round_t& a) {
				return std::ranges::any_of(looped, [&](const round_t& b) {
					return a < b && surely_differ(a, b); }); })) return false;
			LOG_DEBUG << "Loop at a call without a value, the call "
				"is kept: " << LOG_FM(form);
			return true;
		};
		if (!first && !last) {
			if (!open && !written && !lookup
				&& tau::subtree_equals(values[0].reps[c], fallback))
					return r.with_value(fallback);
			// A helper may keep changing. Only the requested relation
			// must agree with one of its rounds throughout the period.
			std::optional<agreed> fixed;
			if (!open) { TAU_TRY(fixed, agreement(looped)); }
			if (!fixed || fixed->chosen) {
				// If the relation settles, every recurring phase gives its
				// limit. Where that is the fallback, nothing hangs on it.
				// Arguments with their own reads still need the written text.
				if (!lookup && ((open && !spread)
					|| (!needs_text && !reads_other_steps<node>(fallback))))
				{
					auto same = class_of(values[0], fallback);
					if (same.has_value() && std::ranges::any_of(looped,
						[&](const round_t& row) { return row.front() == *same; }))
						return r.with_value(fallback);
					not_needed(r, fallback, std::move(same).report());
				}
			}
			if (!fixed) {
				if (!open || spread) return fail(hangs_on_missing(looped));
				return r.with_value(left_open() ? form : fallback);
			}
			const tref where = branch(fixed->where);
			if (tau::get(where).equals_F()) {
				LOG_DEBUG << "Loop without fixed point at step " << LOG_VAL(i)
					<< ", returning the fallback: " << LOG_FM(fallback);
				return r.with_value(fallback);
			}
			const tref text = as_written(fixed->chosen);
			TAU_TRY(tref value, value_at(text ? i : from, c, text));
			if (tau::get(where).equals_T()) return r.with_value(value);
			return r.with_value(values[0].kind == tau::bf ? form
				: tau::build_wff_conditional(where, value, fallback));
		}
		if (spread) {
			// Copies at other arguments leave the value asked for as it is.
			if (!lookup && !needs_text && std::ranges::all_of(looped,
				[&](const round_t& row) { return row.front() == c; }))
			{
				const tref v = values[0].reps[c];
				TAU_TRY(const bool exact, same_value(values[0],
					end_of(v, false), end_of(v, true)));
				if (exact) return value_at(i, c, written);
			}
			return fail(hangs_on_missing(looped));
		}
		if (left_open()) return r.with_value(form);
		// The relation can repeat before the state. Where the preceding
		// round agrees, move back one phase. Else this is the beginning.
		struct phase { tref same; size_t at, value; };
		std::vector<phase> later;
		bool marked = false; // whether one of these asks for the truth of a comparison
		size_t begin = from, selected = i;
		const round_t* chosen = nullptr;
		bool itself = false, varies = false;
		std::vector<round_t> hang; // two rounds that are one for some truths alone
		auto head = loop.begin();
		auto tail = [&] { return head == loop.begin() ? loop.end() - 1 : head - 1; };
		auto may_begin = [&] {
			const auto& row = first ? *head : *tail();
			if (!chosen) {
				selected = first ? begin : begin + loop.size() - 1;
				chosen = &row;
			} else varies |= lookup ? row != *chosen : row.front() != chosen->front();
		};
		for (; begin; --begin, head = tail()) {
			check_limits();
			round_t before;
			if (begin > start) before = rounds[begin - 1 - start];
			else {
				auto earlier = at_step(begin - 1);
				if (!earlier.has_value() && needs_itself && !countdown) {
					not_needed(r, form, std::move(earlier).report());
					break;
				}
				TAU_TRY(before, std::move(earlier));
			}
			if (before == *tail()) continue;
			const bool own = holds_open(before, true);
			std::array rows{ before, *tail() };
			tref same = nullptr;
			if (open || own || holds_open(before, false)) {
				TAU_TRY(const bool uncertain, varies_with_copies(before));
				if (!uncertain && surely_differ(before, *tail())) break;
				itself |= own;
				if (uncertain) hang.assign(rows.begin(), rows.end());
			} else {
				TAU_TRY(const auto one, agreement(rows));
				if (!one) hang.assign(rows.begin(), rows.end());
				else {
					same = branch(one->where);
					if (tau::get(same).equals_T()) continue;
					if (tau::get(same).equals_F()) break;
					marked |= one->chosen;
				}
			}
			if (same && hang.empty()) {
				if (values[0].kind == tau::bf) return r.with_value(form);
				later.push_back({ same, first ? begin : begin + loop.size() - 1,
					(first ? *head : *tail()).front() });
				continue;
			}
			// Retain the known phase for the writer while considering
			// every earlier start that might select a different entry.
			may_begin();
		}
		may_begin();
		if (!hang.empty() && (varies || needs_text)) return fail(hangs_on_missing(hang));
		if (varies) return itself ? fail(cyclic(form).value) : r.with_value(form);
		const tref text = as_written(marked);
		TAU_TRY(tref value, value_at(selected, chosen->front(), text));
		for (const auto& [same, at, c] : later | std::views::reverse) {
			TAU_TRY(tref current, value_at(at, c, text));
			value = tau::build_wff_conditional(same, value, current);
		}
		LOG_DEBUG << "Loop at step " << LOG_VAL(i) << ", returning its "
			<< (first ? "first" : "last") << " value: " << LOG_FM(value);
		return r.with_value(value);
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
	auto reduce_term = [](tref n) {
		return bf_reduced_dnf<node>(fuse_constants<node>(
			eliminate_functional_quantifiers<node>(n)));
	};
	TAU_TRY(tref expanded, expand_defs_until_settled<node>(reduced,
		syntactic_path_simplification<node>, reduce_term));

	// The call of a function with a type is read by the values of its
	// function, as anti_prenex() reads it in a formula.
	if (tree<node>::get(expanded).find_top(is_functional_quantifier<node>))
		if (tref read = anti_prenexing::calls_at_corners<node>(expanded);
			read != expanded)
		{
			TAU_TRY(expanded, reduce_term(read));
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

template <NodeType node, bool with_rules>
void finish_normalization(result<tref>& r, tref fm) {
	if (auto res = r.take_or_error(normalize_with_temp_simp<node>(fm),
		code::internal_error, "Normalization failed"))
	{
		r = *res;
		if constexpr (with_rules) { LOG_DEBUG << "Normalization result: " << LOG_FM(*res); }
		LOG_TRACE << "normalizer/result: " << LOG_FM(*res);
	}
	if (rule_counting) flush_rule_counts<node>(r.report());
	DBG(assert(r.is_well_formed());)
}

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
	finish_normalization<node, true>(r, fm);
	return r;
}

/**
 * @internal
 * @brief The normalized main formula of a constant of type tau, its own
 * definitions and the session's applied first (decided_constant).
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
	TAU_TRY_OR(tref fm, decided_constant<node>(nso_rr, as_value),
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
	finish_normalization<node, false>(r, fm);
	return r;
}

// The name that the call @p n of a definition calls.
template <NodeType node>
static const std::string& called_name(tref n) {
	return tree<node>::get(unwrap_to_ref<node>(n))[0].get_string();
}

// Whether one of @p heads defines @p name, for any number of arguments.
template <NodeType node>
static bool defines_name(auto&& heads, const std::string& name) {
	return std::ranges::any_of(heads, [&name](const htref& head) {
		const tref ref = unwrap_to_ref<node>(head->get());
		return ref && tree<node>::get(ref)[0].get_string() == name; });
}

/** @internal @copydoc refuse_calls_beside_definitions @endinternal */
template <NodeType node>
result<tref> refuse_calls_beside_definitions(tref fm) {
	using tau = tree<node>;
	const auto* heads = definitions<node>::instance().get_definition_heads();
	if (heads) if (tref call = tau::get(fm).find_top([heads](tref n) {
		return is_definition_call<node>(n)
			&& defines_name<node>(*heads, called_name<node>(n)); }))
				return refuse_unresolved_calls<node>(call);
	return refuse_value_as_formula<node>(fm, false);
}

// @p fm with every call of the name that @p call calls as the application of a free
// function of that name, whose type is that of the calls (with_types_from_calls).
template <NodeType node>
static result<tref> with_type_from_calls(tref fm, tref call) {
	using tau = tree<node>;
	result<tref> r;
	const std::string name = called_name<node>(call);
	const size_t type = tau::get(call).get_ba_type();
	const auto* heads = definitions<node>::instance().get_definition_heads();
	auto is_function = [](tref n) {
		return tau::get(n).is(tau::bf)
			&& second_order::function_call_name<node>(unwrap_to_ref<node>(n)); };
	auto arguments = [](tref n) {
		return second_order::call_arguments<node>(unwrap_to_ref<node>(n)); };
	auto text = [](tref n) {
		const print_all_types_scope all_types;
		return truncate_for_message(TAU_TO_STR(n)); };
	if (!is_function(call) || (heads && defines_name<node>(*heads, name)))
		return refuse_unresolved_calls<node>(call);
	auto is_call = [&name](tref n) {
		return is_definition_call<node>(n) && called_name<node>(n) == name; };
	// 0 and 1 are elements of every algebra
	auto is_argument = [type](tref a) {
		const auto& t = tau::get(a);
		return t.is(tau::bf)
			&& (t.get_ba_type() == type || t.equals_0() || t.equals_1()); };
	const size_t arity = arguments(call).size();
	for (tref n : tau::get(fm).select_all(is_call)) {
		const trefs args = arguments(n);
		if (is_function(n) && tau::get(n).get_ba_type() == type && args.size() == arity
			&& std::ranges::all_of(args, is_argument)) continue;
		return r.with_error(code::type_error, "the calls of " + name + " do not say "
			"which function it is: a function has one type for its arguments and its "
			"value, and one number of arguments. Found " + text(call) + " and "
			+ text(n));
	}
	if (tau::get(fm).find_top([&name](tref n) {
		return tau::get(n).is(tau::variable) && tau::get(n).child_is(tau::var_name)
			&& tau::get(n)[0].get_string() == name; }))
				return r.with_error(code::type_error, name + " is a variable, and "
					"no definition says what it is as a function: " + text(call));
	const tref function = tau::build_bf_variable(name, type);
	auto applied = [&](tref n) -> tref {
		if (!is_call(n)) return second_order::detail::complementary_arguments<node>(n);
		trefs args{ function };
		for (tref a : arguments(n)) args.push_back(tau::get(a).equals_0()
			? tau::_0(type) : tau::get(a).equals_1() ? tau::_1(type) : a);
		return second_order::build_application<node>(second_order::apply_bf, args, type);
	};
	const tref typed = post_order<node>(fm).apply_unique(applied);
	if (std::string wrong = second_order::no_boolean_algebra<node>(typed); !wrong.empty())
		return r.with_error(code::type_error, wrong);
	return r.with_value(typed);
}

/** @internal @copydoc with_types_from_calls @endinternal */
template <NodeType node, typename F>
result<tref> with_types_from_calls(tref fm, const rewriter::rules& rules, F&& ask,
	bool (*eliminated)(tref), bool require_progress)
{
	using tau = tree<node>;
	std::set<std::string> inferred;
	auto undefined_over = [&rules](tref n, tref v) {
		return is_definition_call<node>(n)
			&& !second_order::is_operator_call<node>(unwrap_to_ref<node>(n))
			&& subtree_vec_contains<node>(get_free_vars<node>(n), v)
			&& !(defines_name<node>(std::views::keys(rules), called_name<node>(n))
				&& refuse_unresolved_calls<node>(n, rules).has_value());
	};
	while (true) {
		poll_limits();
		result<tref> r = ask(fm);
		if (!r.has_value() || !r.value()) return r;
		tref call = nullptr;
		tau::get(r.value()).find_top([&](tref q) {
			if (!eliminated(q)) return false;
			call = tau::get(tau::get(q).second()).find_top([&](tref n) {
				return undefined_over(n, tau::get(q).first()); });
			return call != nullptr;
		});
		if (!call) {
			// A successful retry can still leave a choice outside time.
			// Only check the names that needed inference on this question.
			if (inferred.empty()) return r;
			for (tref w : tau::get(r.value()).select_all(is_quantifier_over_time<node>)) {
				const auto& q = tau::get(w)[0];
				tref left = q[1].find_top_until([&](tref x) {
					if (!tau::get(x).is(tau::bf)) return false;
					tref a = second_order::detail::term_application<node>(x);
					tref f = a ? second_order::applied_variable<node>(a) : nullptr;
					return f && tau::get(f).child_is(tau::var_name)
						&& inferred.contains(tau::get(f)[0].get_string())
						&& subtree_vec_contains<node>(get_free_vars<node>(x), q.first());
				}, [&](tref x) {
					return is_logical_or_functional_quant<node>(x)
						&& tau::subtree_equals(tau::get(x).first(), q.first()); });
				if (!left) continue;
				result<tref> refused;
				return refused.with_error(code::type_error,
					"the type inferred from the calls of "
					+ truncate_for_message(TAU_TO_STR(left))
					+ " still leaves a quantified argument across time. "
					"Write the function type or use qelim for a partial result");
			}
			return r;
		}
		LOG_DEBUG << "The name takes its type from its calls: " << LOG_FM(call);
		result<tref> typed = with_type_from_calls<node>(fm, call);
		if (!typed.has_value()) return typed;
		if (require_progress) inferred.insert(called_name<node>(call));
		DBG(assert(typed.value() != fm);)
		fm = typed.value();
	}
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
result<tref> normalizer_keeping_parts(tref fm) {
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
	trefs normalized;
	for (const trefs& part : parts) {
		TAU_TRY(tref n, normalizer<node>(tau::build_wff_and(part)));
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
