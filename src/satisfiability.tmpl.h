// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__SATISFIABILITY_TMPL_H__
#define __IDNI__TAU__SATISFIABILITY_TMPL_H__

#include "satisfiability.h"
#include "normalizer.h"
#include "ltl_aba.h"
#include "solver_types.h"
#include "boolean_algebras/ba_pack_traits.h"
#include "heuristics/preprocess_placement.h"
#include "bounded_cache.h"
#include "global_limits.h"

#include <cctype>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "satisfiability"

namespace idni::tau_lang {

/// Implication and equivalence checks decided over traces
/// (`trace_check_sat`) and the nodes of the formulas they decided, for
/// tests and diagnostics.
inline size_t trace_check_decisions = 0;
inline size_t trace_check_decided_nodes = 0;
// Debug counter: the clauses whose verdict was asked of the direct fixpoint
// route (clause_verdict_without_continuation).
inline size_t clause_verdict_route_asked = 0;

/**
 * @brief Fingerprint of every runtime parameter that can change a
 * satisfiability or realizability verdict: the master preprocessing
 * switch, the options the algebras of the pack declare
 * (`ba_options_fingerprint`) and the LTL(ABA) knobs
 * (`ltl_verdict_budget_fingerprint`). The verdict memos in this file are
 * keyed on the formula only and drop their entries when it changes.
 * @tparam node Tree node type.
 * @return A hash of the current values; equal values give equal hashes.
 */
template <NodeType node>
uint64_t verdict_budget_fingerprint() {
	return ltl_verdict_budget_fingerprint(ba_options_fingerprint(preprocessing));
}

/// Empties @p cache when the budgets are no longer @p budget, those of its rows.
/// Called before a lookup and again before a store: a question asked in between
/// can have left the rows of its own budgets there (under `ltl-semantics finite`
/// a command reads finite traces and a decision inside it infinite ones), and a
/// row stored among them would answer for both.
template <NodeType node>
void drop_rows_of_other_budgets(auto& cache, uint64_t& budget) {
	const uint64_t now = verdict_budget_fingerprint<node>();
	if (now != budget) cache.clear(), budget = now;
}

// True when @p fm holds an IO variable whose name starts with "_", the
// temporary streams of the flag handling.
template <NodeType node>
bool has_temporary_io_var(tref fm) {
	using tau = tree<node>;
	auto io_vars = tau::get(fm)
		.select_top(is_child<node, tau::io_var>);
	for (tref var : io_vars) // Check if the name of var starts with "_"
		if (get_var_name<node>(var)[0] == '_') return true;
	return false;
}

/**
 * @internal
 * @brief Instantiate a single relative-time IO variable at a concrete time
 * point.
 * @tparam node Tree node type.
 * @param io_var IO variable node to instantiate (e.g. `o1[t-1]`).
 * @param time_point Time step the variable's implicit `t` refers to.
 * @return A result carrying `io_var` unchanged if it already refers to a
 * constant time point, otherwise a new IO variable at `time_point` minus
 * @p io_var's relative shift. A failed result means @p io_var carries no
 * input/output classification.
 * @endinternal
 *
 * @par Example
 * Given the IO variable `o1[t-1]` (relative shift `1`) and `time_point =
 * 5`, `transform_io_var<node>(io_var, 5)` returns the constant-time
 * variable `o1[4]` (`5 - 1`). Given `o1[t]` (shift `0`) with the same
 * `time_point`, it returns `o1[5]`. An already-constant variable such as
 * `o1[0]` is returned unchanged regardless of `time_point`. This is the
 * per-variable building block used by `fm_at_time_point`.
 */
template <NodeType node>
result<tref> transform_io_var(tref io_var, int_t time_point) {
	using tau = tree<node>;
	result<tref> r;
	// Check if io_var has constant time point
	if (is_io_initial<node>(io_var)) return r.with_value(io_var);
	// The input/output data bit is assigned while parsing a *spec*; it is not
	// derived from the `i`/`o` name prefix. An unclassified variable is an
	// error.
	if (tau::get(io_var).is_input_variable()
		|| tau::get(io_var).is_output_variable())
			return r.with_value(read_at_step<node>(io_var,
				time_point - get_io_var_shift<node>(io_var)));
	DBG(assert(false && "transform_io_var: io_var is neither input nor output");)
	return r.with_error(code::internal_error,
		"the io variable is classified neither as input nor as output; "
		"the in/out bit comes from spec parsing, not from the name prefix",
		{{label::value, truncate_for_message(TAU_TO_STR(io_var))}});
}

/**
 * @brief Warn on a variable named `X` or `Y` in a formula over streams.
 *
 * Tau has no next or previous operator, so `G(X o1[t] = 1)` reads `X` as a
 * variable conjoined with `o1[t]` and is decided as such.
 * @tparam node Tree node type.
 * @tparam R A result or report type with a `warning(msg, attrs)` member.
 * @param fm Formula as written; may be null (nothing is checked).
 * @param r Receives one warning per name found.
 */
template <NodeType node, typename R>
void warn_next_operator_names(tref fm, R& r) {
	using tau = tree<node>;
	if (!fm || !tau::get(fm).find_top(is_child<node, tau::io_var>)) return;
	bool x = false, y = false;
	for (tref v : tau::get(fm).select_top(is<node, tau::variable>)) {
		if (tau::get(v).child_is(tau::io_var)) continue;
		const std::string& n = get_var_name<node>(v);
		x = x || n == "X", y = y || n == "Y";
	}
	if (x) r.warning("X is not an operator: it is read as a variable, "
		"conjoined with the term after it; the value of a stream at the "
		"next step is a forward index such as o1[t+1]",
		{{label::name, "X"}});
	if (y) r.warning("Y is not an operator: it is read as a variable, "
		"conjoined with the term after it; the value of a stream at the "
		"previous step is a lookback such as o1[t-1]",
		{{label::name, "Y"}});
}

/** @internal @copydoc fm_at_time_point @endinternal */
template <NodeType node>
result<tref> fm_at_time_point(tref original_fm, const trefs &io_vars, int_t time_point) {
	result<tref> r;
	subtree_map<node, tref> changes;
	for (size_t i = 0; i < io_vars.size(); ++i) {
		TAU_TRY(tref new_io_var, transform_io_var<node>(io_vars[i], time_point));
		changes[io_vars[i]] = new_io_var;
	}
	return r.with_value(rewriter::replace<node>(original_fm, changes));
}

/**
 * @internal
 * @brief Comparator for sorting constant-time IO variables into
 * time-compatible quantification order.
 * @tparam node Tree node type.
 * @param v1 First IO variable (or its wrapping `bf`) to compare.
 * @param v2 Second IO variable (or its wrapping `bf`) to compare.
 * @return `true` if `v1` should be ordered before `v2`: ascending by time
 * point first; at equal time points, input variables before output
 * variables; ties among variables of the same kind broken by variable
 * name.
 * @endinternal
 *
 * @par Example
 * Sorting `{ o1[2], i1[2], o1[0] }` with `constant_io_comp<node>` yields
 * `{ o1[0], i1[2], o1[2] }`: `o1[0]` comes first (smallest time point);
 * `i1[2]` and `o1[2]` tie on time point `2`, but the input variable `i1[2]`
 * is ordered before the output variable `o1[2]`.
 */
// comparator for sorting constant io variables
template <NodeType node>
inline auto constant_io_comp = [](tref v1, tref v2) {
	using tau = tree<node>;
	// trim the bf of v1 and v2 if present
	v1 = tau::get(v1).is(tau::bf) ? tau::trim(v1) : v1;
	v2 = tau::get(v2).is(tau::bf) ? tau::trim(v2) : v2;
	if (get_io_time_point<node>(v1) < get_io_time_point<node>(v2))
		return true;
	if (get_io_time_point<node>(v1) == get_io_time_point<node>(v2)) {
		bool v1_in = tau::get(v1)[0].is_input_variable();
		bool v2_in = tau::get(v2)[0].is_input_variable();
		if (!v1_in &&  v2_in) return false;
		if ( v1_in && !v2_in) return true;
		if ( v1_in &&  v2_in)
			return get_var_name<node>(v1) < get_var_name<node>(v2);
		if (!v1_in && !v2_in)
			return get_var_name<node>(v1) < get_var_name<node>(v2);
			// This covers all cases already
		else return false;
	} else return false;
};

/**
 * @internal
 * @brief Whether a run given as the conjunction of @p steps is
 * satisfiable, deciding the time-compatible quantification one time point at
 * a time.
 *
 * From the latest time point down to the earliest, the steps whose
 * latest variable sits at that time point are conjoined, the variables of
 * that time point are quantified (outputs existentially inside inputs
 * universally) and the result is normalized. Each intermediate formula
 * therefore only speaks about the time points a step can look back to,
 * while quantifying the whole run at once grows with its length.
 * @tparam node Tree node type.
 * @param steps Formulas over IO variables at constant time points only.
 * @return `true` if the time-compatibly quantified conjunction of
 * @p steps is satisfiable; a failed result when a normalization fails.
 * @endinternal
 */
template <NodeType node>
result<bool> is_run_satisfiable_by_steps(const trefs& steps) {
	using tau = tree<node>;
	result<bool> r;
	// A retained quantifier can make elimination distribute a growing
	// formula at every earlier time. Try the whole finite game once if
	// the arithmetic solver owns it. Only fixed stream positions may
	// remain free here. Wrap from last to first, outputs before inputs
	// at each step, so the output sees this input and no later one.
	if constexpr (pack_has_arithmetic_theory_v<node>) {
		if (std::ranges::any_of(steps, [](tref step) {
			return tau::get(step).find_top(is_quantifier<node>) != nullptr;
		})) {
			check_limits();
			tref q = tau::build_wff_and(steps);
			if (pack_can_solve<node>(q)
				&& !pack_has_preprocessing_residue<node>(q)) {
				trefs vars = get_free_vars<node>(q);
				if (std::ranges::all_of(vars, [](tref v) {
					return tau::get(v).child_is(tau::io_var)
						&& is_io_initial<node>(v);
				})) {
					std::sort(vars.begin(), vars.end(), constant_io_comp<node>);
					for (auto it = vars.rbegin(); it != vars.rend(); ++it)
						q = tau::get(*it)[0].is_input_variable()
							? tau::build_wff_all(*it, q, false)
							: tau::build_wff_ex(*it, q, false);
					if (auto sat = pack_sat_status<node>(q))
						return r.with_value(*sat);
					if (!time_budget_exhausted().empty())
						return r.with_error(code::solver_error,
							"the run question went unanswered");
				}
			}
		}
	}
	std::map<int_t, trefs> by_time;
	tref fm = tau::_T();
	// Every variable at a time point must be quantified, including
	// variables occurring only in a constraint on a later step. No
	// other time point changes the formula.
	std::set<int_t, std::greater<int_t>> times;
	for (tref step : steps) {
		trefs vs = tau::get(step).select_top(is_child<node, tau::io_var>);
		if (vs.empty()) {
			fm = tau::build_wff_and(fm, step);
			continue;
		}
		int_t latest = get_io_time_point<node>(vs[0]);
		for (tref v : vs) {
			DBG(assert(is_io_initial<node>(v));)
			const int_t vt = get_io_time_point<node>(v);
			latest = std::max(latest, vt);
			times.insert(vt);
		}
		by_time[latest].push_back(step);
	}
	for (int_t tp : times) {
		check_limits();
		if (tau::get(fm).equals_F()) break;
		if (auto it = by_time.find(tp); it != by_time.end())
			for (tref step : it->second)
				fm = tau::build_wff_and(fm, step);
		trefs inputs, outputs;
		for (tref v : tau::get(fm).get_free_vars()) {
			if (!tau::get(v).child_is(tau::io_var)
				|| get_io_time_point<node>(v) != tp) continue;
			(tau::get(v)[0].is_input_variable()
				? inputs : outputs).push_back(v);
		}
		for (tref v : outputs) fm = tau::build_wff_ex(v, fm, false);
		for (tref v : inputs) fm = tau::build_wff_all(v, fm, false);
		TAU_TRY(fm, normalize_non_temp<node>(fm));
	}
	if (tau::get(fm).equals_F()) return r.with_value(false);
	if (tau::get(fm).equals_T()) return r.with_value(true);
	TAU_TRY(bool sat, is_non_temp_nso_satisfiable<node>(fm));
	return r.with_value(sat);
}

// Separate comparisons go straight to the game's layers. Within one
// comparison a fixed step k beside t still takes k cases before the game
// (hold_fixed_steps_beside_relative), and two fixed steps need a window
// spanning both. Only then are the events asked at one step before the game is
// made (events_at_one_step).
template <NodeType node>
static bool comparison_spans_steps(tref fm) {
	using tau = tree<node>;
	return tau::get(fm).find_top([](tref c) {
		if (!is_atomic_fm<node>(c)) return false;
		const auto vars = tau::get(c).select_top(is_child<node, tau::io_var>);
		const int_t last = get_max_initial<node>(vars);
		return last > 0 && std::ranges::any_of(vars, [last](tref v) {
			return !is_io_initial<node>(v)
				|| int64_t{ last } - get_io_time_point<node>(v)
					>= continuation_schedule_min_run;
		});
	}) != nullptr;
}

// Whether the event body @p fm admits a one-step witness: no
// other temporal operator, no reference, no arithmetic or shift operator, no
// cast, min or max, no quantifier, no capture and no uninterpreted constant;
// each formula node is a connective, an equation, a disequation, a time
// constraint or a truth value.
template <NodeType node>
bool far_plain_body(tref fm) {
	using tau = tree<node>;
	return !tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		constexpr size_t excluded[] = {
			tau::bf_fall, tau::bf_fex, tau::bf_min, tau::bf_max, tau::bf_ref,
			tau::wff_ref, tau::bf_cast, tau::bf_shr, tau::bf_shl, tau::bf_add,
			tau::bf_sub, tau::bf_mod, tau::bf_mul, tau::bf_div, tau::capture,
			tau::uconst_name, tau::ref };
		for (size_t nt : excluded) if (t.is(nt)) return true;
		if (!t.is(tau::wff)) return false;
		if (!t.has_child()) return true;
		const size_t c = t[0].value.nt;
		return !is_connective(c) && c != tau::bf_eq && c != tau::bf_neq
			&& c != tau::constraint && c != tau::wff_t && c != tau::wff_f;
	});
}

// Whether an environment that holds its inputs constant prevents the event
// @p body: it needs two different values of one input, at a fixed step and at
// the present one. The prehistory and weak reads have separate rules.
template <NodeType node>
bool constant_input_prevents(tref body) {
	using tau = tree<node>;
	return std::ranges::any_of(get_cnf_wff_clauses<node>(body), [](tref n) {
		if (!tau::get(n).child_is(tau::bf_neq)) return false;
		const auto& neq = tau::get(n)[0];
		if (!neq[0].is_input_variable() || !neq[1].is_input_variable())
			return false;
		const tref a = neq[0].first(), b = neq[1].first();
		const bool fixed_a = is_io_initial<node>(a);
		if (fixed_a == is_io_initial<node>(b)
			|| is_weak_read<node>(a) || is_weak_read<node>(b)
			|| is_io_shift<node>(a) || is_io_shift<node>(b)
			|| get_io_time_point<node>(fixed_a ? a : b) < 0)
				return false;
		const auto& name = get_var_name<node>(a);
		return !name.empty() && name == get_var_name<node>(b)
			&& tau::get(a).get_ba_type() == tau::get(b).get_ba_type();
	});
}

/** @internal @copydoc events_at_one_step @endinternal */
template <NodeType node>
std::optional<bool> events_at_one_step(tref fm) {
	using tau = tree<node>;
	if (!comparison_spans_steps<node>(fm)) return std::nullopt;
	auto reads_input = [](tref f) {
		return tau::get(f).find_top([](tref n) {
			return tau::get(n).is_input_variable(); }) != nullptr;
	};
	trefs bodies;
	for (tref event : get_cnf_wff_clauses<node>(fm)) {
		if (!tau::get(event).child_is(tau::wff_sometimes))
			return std::nullopt;
		tref body = tau::trim2(event);
		if (constant_input_prevents<node>(body)) return false;
		if (!far_plain_body<node>(body)) return std::nullopt;
		// the alternatives that the outputs meet on their own
		if (reads_input(body)) {
			trefs own = get_dnf_wff_clauses<node>(body);
			std::erase_if(own, reads_input);
			if (own.empty()) return std::nullopt;
			body = tau::build_wff_or(own);
		}
		bodies.push_back(body);
	}
	const tref all = tau::build_wff_and(bodies);
	const trefs vars = tau::get(all).select_top(is_child<node, tau::io_var>);
	if (std::ranges::any_of(vars, [](tref v) {
		return is_weak_read<node>(v) || (is_io_initial<node>(v)
			&& get_io_time_point<node>(v) < 0); })
		|| tau::get(all).find_top([](tref n) {
			return tau::get(n).is_ba_constant(); })
		|| std::ranges::any_of(tau::get(all).get_free_vars(), [](tref v) {
			return !tau::get(v).child_is(tau::io_var); }))
				return std::nullopt;
	// the first step at which every lookback is available
	const int_t step = get_max_shift<node>(vars);
	auto at = fm_at_time_point<node>(all, vars, step);
	if (!at.has_value()) return std::nullopt;
	const auto sat = is_run_satisfiable_by_steps<node>(
		{ constraints_at<node>(at.value(), step) });
	// no such step says nothing: the events can hold at different ones
	return sat.has_value() && sat.value() ? std::optional{ true }
		: std::nullopt;
}

// The clause @p fm with each conjunct that has no temporal operator (`o1[0] = 0`,
// which is written without an always) in its always part, whether it stands
// beside always and sometimes statements or is the whole clause. Such a conjunct
// reads fixed steps, so it says the same at every step.
//
// So a clause is asked in one way: every input of a step before the outputs of
// that step, and one step after the other. A conjunct left out of the always
// part would be asked for some value of each stream, its inputs included, and
// `i1[0] = 1` would have a program as a disjunct of a formula, though no
// program chooses an input.
//
// A clause that reads no stream has no step, and stays as it is written: its
// constants are the only values there are to choose.
template <NodeType node>
tref scope_bare_conjuncts_of_clause(tref fm) {
	using tau = tree<node>;
	auto stated = [](tref n) {
		return tau::get(n).find_top(is_temporal_quantifier<node>) != nullptr;
	};
	if (!stated(fm) && !tau::get(fm).find_top(is_io_var<node>)) return fm;
	trefs conjuncts = get_cnf_wff_clauses<node>(fm);
	bool changed = false;
	for (tref& c : conjuncts) {
		const auto& t = tau::get(c);
		if (t.equals_T() || t.equals_F() || stated(c)) continue;
		c = tau::build_wff_always(c);
		changed = true;
	}
	return changed ? flatten_always_conjuncts<node>(
		tau::build_wff_and(conjuncts)) : fm;
}

// A clause can have a game even when the whole formula had none. Also with
// `ltl-fixpoint-route off`: a clause is asked only where ltlsynt is not.
template <NodeType node>
std::optional<bool> clause_verdict_without_continuation(report& rep, tref fm,
	const int_t start_time)
{
	if (ltl_finite_routing()) return std::nullopt;
	struct route_scope {
		bool outer = std::exchange(ltl_fixpoint_route_param, true);
		~route_scope() { ltl_fixpoint_route_param = outer; }
	} route;
	++clause_verdict_route_asked;
	// the hidden 0/1 streams of the game, in the carrier its types name
	bool_carrier_scope<node> carrier(fm);
	auto fv = fixpoint_route_realizable<node>(fm, start_time);
	if (!fv.has_value()) {
		append_rejected_candidate(rep, "the direct fixpoint route gave no "
			"verdict on the clause", TAU_TO_STR(fm),
			std::move(fv).report());
		return std::nullopt;
	}
	const fixpoint_verdict v = fv.value();
	rep.append(std::move(fv).report());
	if (v == fixpoint_verdict::not_taken) return std::nullopt;
	return v == fixpoint_verdict::realizable;
}

/** @internal @copydoc is_clause_sat @endinternal */
template <NodeType node>
result<bool> is_clause_sat(tref fm, const int_t start_time)
{
	result<bool> r;
	using tau = tree<node>;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	DBG(assert(get_dnf_wff_clauses<node>(fm).size() == 1);)
	// A function/predicate symbol still present has no definition that
	// applies to it: no verdict can be given about it
	TAU_TRY([[maybe_unused]] tref resolved,
		refuse_unresolved_calls<node>(fm));
	if (tref q = tau::get(fm).find_top(is_quantifier_kept_over_time<node>))
		return r.with_error(code::unsupported_operation,
			messages::quantifier_around_time,
			{{ label::value, truncate_for_message(TAU_TO_STR(q)) }});
	fm = scope_bare_conjuncts_of_clause<node>(fm);
#ifdef TAU_CACHE
	// bounded: a running specification's updates ask at new start times
	using memo_key_t = std::pair<int_t, decltype(decision_reading())>;
	using cache_t = bounded_cache<std::pair<tref, memo_key_t>, bool,
		subtree_pair_less<node, memo_key_t>, 0, &cache_bound>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	const auto cache_key = std::make_pair(fm,
		memo_key_t{ start_time, decision_reading() });
	// The verdict depends on the runtime budgets (the synthesis knobs, the
	// algebras' options); a change between two queries must not return the
	// first one's result.
	static uint64_t cache_budget = verdict_budget_fingerprint<node>();
	drop_rows_of_other_budgets<node>(cache, cache_budget);
	if (auto it = cache.find(cache_key); it != cache.end())
		return r.with_assert_check_value(it->second);
#endif // TAU_CACHE
	LOG_TRACE << "is_clause_sat/fm: " << LOG_FM(fm);
	std::optional<bool> sat;
	if (tau::get(fm).find_top([](tref n) {
		return is_temporal_quantifier<node>(n) || is_io_var<node>(n); }))
	{
		sat = clause_verdict_without_continuation<node>(r.report(), fm,
			start_time);
	} else {
		TAU_TRY_OR(sat, is_non_temp_nso_satisfiable<node>(fm),
			code::internal_error,
			"Failed to determine non-temporal satisfiability");
	}
	if (!sat) {
		// The values of a window are all new after as many steps as it is
		// deep, and stand still after as many more (fixpoint_route.tmpl.h).
		const int64_t back = get_max_shift<node>(tau::get(fm)
			.select_top(is_child<node, tau::io_var>)), last = std::max(
			2 * back + 2, last_fixed_step<node>(fm) + back + 1);
		if (last > last_time_point)
			return r.with_error(code::unsupported_operation,
				"a clause that looks back " + std::to_string(back)
				+ " steps needs time point " + std::to_string(last)
				+ ", past " + std::to_string(last_time_point)
				+ ", the last one Tau represents");
		return r.with_error(code::solver_error, "the direct fixpoint route "
			"gives no verdict on a clause of the specification",
			{{ label::value, truncate_for_message(TAU_TO_STR(fm)) }});
	}
#ifdef TAU_CACHE
	drop_rows_of_other_budgets<node>(cache, cache_budget);
	cache.emplace(cache_key, *sat);
#endif // TAU_CACHE
	LOG_DEBUG << "Clause decided: " << LOG_VAL(*sat);
	return r.with_value(*sat);
}

// fm with every input stream read as an output: satisfiable exactly when
// some input sequence lets fm hold, i.e. when some trace satisfies it.
// The stream is renamed as well as re-tagged: resolve_io_vars stamps every
// io_var from the io context and then the name prefix, so a stream still
// called i1 would be read as an input again on any path that parses or
// normalizes the formula. The new name is an output by prefix, is
// registered nowhere, and is not the name of any other stream of fm, so an
// input is never merged with an output the user named after it.
template <NodeType node>
tref inputs_as_outputs(tref fm, const io_context<node>* ctx) {
	using tau = tree<node>;
	const trefs io_vars = tau::get(fm).select_all([](tref n) {
		return tau::get(n).is(tau::io_var); });
	std::set<std::string> used;
	for (tref v : io_vars) used.insert(get_var_name<node>(v));
	std::map<std::string, std::string> renamed;
	auto fresh = [&](const std::string& in) {
		if (auto it = renamed.find(in); it != renamed.end())
			return it->second;
		std::string out = "o_in_" + in;
		// Validity can run in a session that already knows this name,
		// even when the formula never mentions the other stream.
		auto taken = [&] {
			if (used.contains(out)) return true;
			if (!ctx) return false;
			tref key = build_canonized_io_var<node>(out);
			return ctx->inputs.contains(key) || ctx->outputs.contains(key)
				|| ctx->types.contains(key) || ctx->adt_streams.contains(dict(out));
		};
		while (taken()) out += "_";
		used.insert(out);
		return renamed[in] = out;
	};
	subtree_map<node, tref> flip;
	for (tref v : io_vars) {
		const auto& t = tau::get(v);
		if (!t.is_input_variable()) continue;
		trefs ch;
		ch.push_back(build_var_name<node>(fresh(get_var_name<node>(v))));
		for (size_t i = 1; i < t.children_size(); ++i)
			ch.push_back(t.child(i));
		flip.emplace(v, tau::get(node::output_variable(), ch));
	}
	return flip.empty() ? fm : rewriter::replace<node>(fm, flip);
}

template <NodeType node>
tref inputs_as_outputs(tref fm) {
	return inputs_as_outputs<node>(fm, nullptr);
}

/** @internal @copydoc inputs_before_start_as_outputs @endinternal */
template <NodeType node>
tref inputs_before_start_as_outputs(tref fm) {
	using tau = tree<node>;
	if (!fm) return fm;
	trefs before;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) && get_io_time_point<node>(v) < 0
			&& io_var_direction<node>(tau::get(v).first()) == 1)
				before.push_back(v);
	if (before.empty()) return fm;
	// a name no stream of fm has, at any depth of its Tau constants
	const std::string text = TAU_TO_STR(fm);
	std::set<std::string> taken;
	subtree_map<node, tref> outputs;
	for (tref v : before) {
		if (outputs.contains(v)) continue;
		const int_t tp = get_io_time_point<node>(v);
		std::string name = "o__before_start_" + get_var_name<node>(v)
			+ "_" + std::to_string(-int64_t{ tp });
		while (taken.contains(name) || text.find(name) != std::string::npos)
			name += "_";
		taken.insert(name);
		outputs.emplace(v, tau::trim(build_out_var_at_n<node>(name, tp,
			tau::get(v).get_ba_type())));
	}
	tref out = rewriter::replace<node>(fm, outputs);
	LOG_DEBUG << "Inputs read before step 0 as values the system chooses: "
		<< LOG_FM(out);
	return out;
}

/** @internal @copydoc temporal_layer_is_positive @endinternal */
template <NodeType node>
bool temporal_layer_is_positive(tref fm) {
	using tau = tree<node>;
	trefs todo{ fm };
	while (!todo.empty()) {
		tref n = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) || !t.has_child()) continue;
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			todo.push_back(t[0].first());
			todo.push_back(t[0].second());
		} else if (!is_child_temporal_quantifier<node>(n)
			&& !is_child_quantifier<node>(n)
			&& t.find_top(is_temporal_quantifier<node>))
				return false;
	}
	return true;
}

// Whether the paths of `fm` can be enumerated by for_each_static_path: no io
// variable (so no lookback decides when a conjunct is enforced), no temporal
// operator, and no disjunction below a node other than a conjunction,
// disjunction or quantifier.
template <NodeType node>
bool has_static_paths(tref fm) {
	using tau = tree<node>;
	if (tau::get(fm).find_top([](tref n) {
		return is_io_var<node>(n) || is_temporal_quantifier<node>(n);
	})) return false;
	std::vector<tref> todo{ fm };
	while (!todo.empty()) {
		tref n = todo.back();
		todo.pop_back();
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			todo.push_back(t[0].first());
			todo.push_back(t[0].second());
		} else if (!is_child_quantifier<node>(n)
			&& t.find_top(is<node, tau::wff_or>))
			return false;
	}
	return true;
}

// Calls `f` on the paths of `fm`, a conjunction of literals each, until `f`
// returns false; returns false then, true otherwise. The disjunction of the
// paths is equivalent to `fm`, as with expression_paths, but no path holds a
// literal and its negation, no literal twice, and no path is made for a
// disjunction one of whose disjuncts the path already holds (those paths
// would be absorbed by the one that takes that disjunct). Expects
// has_static_paths(fm).
template <NodeType node>
bool for_each_static_path(tref fm, const auto& f) {
	using tau = tree<node>;
	const subtree_less<node> less;
	auto same = [&](tref a, tref b) { return !less(a, b) && !less(b, a); };
	auto negates = [&](tref a, tref b) {
		const auto& x = tau::get(a);
		const auto& y = tau::get(b);
		if (x.child_is(tau::wff_neg)) return same(tau::trim2(a), b);
		if (y.child_is(tau::wff_neg)) return same(tau::trim2(b), a);
		auto eq_neq = [&](const tau& e, const tau& n) {
			return e.child_is(tau::bf_eq) && n.child_is(tau::bf_neq)
				&& same(e[0].first(), n[0].first())
				&& same(e[0].second(), n[0].second());
		};
		return eq_neq(x, y) || eq_neq(y, x);
	};
	// The and/or skeleton of fm, with its leaves numbered by literal
	enum kind_t { K_AND, K_OR, K_LIT, K_TRUE, K_FALSE };
	struct part { kind_t kind; std::vector<size_t> sub; size_t lit = 0; };
	std::vector<part> parts;
	trefs lits;
	std::map<tref, size_t, subtree_less<node>> lit_ids;
	std::function<size_t(tref)> build = [&](tref g) -> size_t {
		const auto& t = tau::get(g);
		part p;
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			p.kind = t.child_is(tau::wff_and) ? K_AND : K_OR;
			for (tref c : t.child_is(tau::wff_and)
					? get_cnf_wff_clauses<node>(g)
					: get_dnf_wff_clauses<node>(g))
				p.sub.push_back(build(c));
		} else if (t.equals_T()) p.kind = K_TRUE;
		else if (t.equals_F()) p.kind = K_FALSE;
		else {
			p.kind = K_LIT;
			auto [it, fresh] = lit_ids.emplace(g, lits.size());
			if (fresh) lits.push_back(g);
			p.lit = it->second;
		}
		parts.push_back(std::move(p));
		return parts.size() - 1;
	};
	const size_t root = build(fm);
	std::vector<std::vector<size_t>> negations(lits.size());
	for (size_t i = 0; i < lits.size(); ++i)
		for (size_t j = i + 1; j < lits.size(); ++j)
			if (negates(lits[i], lits[j]))
				negations[i].push_back(j),
				negations[j].push_back(i);
	std::vector<size_t> held(lits.size(), 0);
	std::vector<size_t> path, todo{ root };
	std::function<bool()> go = [&]() -> bool {
		if (todo.empty()) {
			if (path.empty()) return f(tau::_T());
			trefs conj;
			for (size_t l : path) conj.push_back(lits[l]);
			return f(conj.size() == 1 ? conj[0]
				: tau::build_wff_and(conj));
		}
		const size_t g = todo.back();
		todo.pop_back();
		const part& p = parts[g];
		bool cont = true;
		switch (p.kind) {
		case K_AND:
			todo.insert(todo.end(), p.sub.rbegin(), p.sub.rend());
			cont = go();
			todo.resize(todo.size() - p.sub.size());
			break;
		case K_OR:
			if (std::ranges::any_of(p.sub, [&](size_t c) {
				return parts[c].kind == K_TRUE
					|| (parts[c].kind == K_LIT
						&& held[parts[c].lit]);
			})) cont = go();
			else for (size_t c : p.sub) {
				todo.push_back(c);
				cont = go();
				todo.pop_back();
				if (!cont) break;
			}
			break;
		case K_LIT:
			if (held[p.lit]) cont = go();
			else if (std::ranges::none_of(negations[p.lit],
				[&](size_t n) { return held[n] > 0; }))
			{
				++held[p.lit], path.push_back(p.lit);
				cont = go();
				--held[p.lit], path.pop_back();
			}
			break;
		case K_TRUE: cont = go(); break;
		case K_FALSE: break;
		}
		todo.push_back(g);
		return cont;
	};
	return go();
}

// Calls `f` on the paths of `fm` until `f` returns false; returns false
// then, true otherwise. Static formulas take for_each_static_path, the rest
// expression_paths.
template <NodeType node>
bool for_each_path(tref fm, const auto& f) {
	if (has_static_paths<node>(fm))
		return for_each_static_path<node>(fm, f);
	for (tref c : expression_paths<node>(fm)) if (!f(c)) return false;
	return true;
}

// Decides the paths of `fm` with `decide` until one is satisfiable and
// answers whether one is. A path without a verdict does not stop the scan --
// a later satisfiable one still decides the disjunction -- and each joins
// the report as a rejected candidate: demoted when a path is satisfiable,
// as the failure of the answer when none is.
template <NodeType node>
result<bool> some_path_sat(tref fm, const auto& decide) {
	result<bool> r;
	std::vector<std::pair<tref, report>> undecided;
	// true while no path is satisfiable
	auto unsat_path = [&](tref clause) {
		auto val = decide(clause);
		if (!val.has_value()) {
			undecided.emplace_back(clause, std::move(val).report());
			return true;
		}
		const bool unsat = !val.value();
		LOG_DEBUG << "Path " << LOG_FM(clause)
			<< (unsat ? " is unsat" : " is sat");
		r.merge(std::move(val));
		return unsat;
	};
	const bool sat = !for_each_path<node>(fm, unsat_path);
	bool failed = false;
	for (auto& [clause, rep] : undecided) {
		failed = failed || rep.has_error();
		append_rejected_candidate(r, "the path has no verdict",
			TAU_TO_STR(clause), std::move(rep), sat);
	}
	if (sat || undecided.empty()) return r.with_assert_check_value(sat);
	if (!failed) r.error(code::internal_error, "is_clause_sat "
		"returned neither a value nor an error while deciding a path");
	return r;
}

/** @internal @copydoc disjunction_needs_game @endinternal */
template <NodeType node>
bool disjunction_needs_game(tref fm, tref normalized) {
	if (!atom_has_any_input<node>(fm)) return false;
	size_t paths = 0;
	for_each_path<node>(normalized, [&paths](tref) { return ++paths < 2; });
	if (paths < 2) return false;
	if (realizability_has_game_operators<node>(fm)) return true;
	// fm is not null, the only failure of the predicate
	auto nbc = has_no_boolean_combs_of_models<node>(fm);
	return nbc.has_value() && !nbc.value();
}

// Keeps the first occurrence of each conjunct within a disjunct and of each
// disjunct, and drops a disjunct that holds every conjunct of another
// (A || A && B = A). A disjunct with an io variable is neither dropped nor
// used to drop another this way: the lookbacks of a disjunct set the time
// from which each of its conjuncts is enforced, so A && B need not imply A.
// Each complement or conjunction of Tau constants is normalized through
// here, and every repeated or absorbed disjunct it keeps multiplies the
// paths of the next complement.
template <NodeType node>
trefs simplify_dnf_clauses(const trefs& clauses) {
	using tau = tree<node>;
	const subtree_less<node> less;
	auto same = [&](tref a, tref b) { return !less(a, b) && !less(b, a); };
	struct disjunct { tref fm; trefs lits; bool timed; };
	std::vector<disjunct> ds;
	std::set<trefs, decltype([](const trefs& a, const trefs& b) {
		return std::ranges::lexicographical_compare(a, b,
			subtree_less<node>{}); })> seen;
	for (tref c : clauses) {
		if (tau::get(c).equals_F()) continue;
		trefs conj = get_cnf_wff_clauses<node>(c);
		trefs lits;
		for (tref l : conj)
			if (std::ranges::none_of(lits,
				[&](tref k) { return same(k, l); }))
				lits.push_back(l);
		trefs key = lits;
		std::ranges::sort(key, less);
		if (!seen.insert(key).second) continue;
		bool timed = tau::get(c).find_top(is<node, tau::io_var>) != nullptr;
		tref fm = lits.size() == conj.size() ? c
			: lits.size() == 1 ? lits[0] : tau::build_wff_and(lits);
		ds.push_back({ fm, std::move(key), timed });
	}
	std::vector<bool> absorbed(ds.size(), false);
	for (size_t i = 0; i < ds.size(); ++i) {
		if (ds[i].timed) continue;
		for (size_t j = 0; j < ds.size() && !absorbed[i]; ++j)
			if (j != i && !absorbed[j] && !ds[j].timed
				&& ds[j].lits.size() < ds[i].lits.size()
				&& std::ranges::includes(ds[i].lits, ds[j].lits,
					less))
				absorbed[i] = true;
	}
	trefs out;
	for (size_t i = 0; i < ds.size(); ++i)
		if (!absorbed[i]) out.push_back(ds[i].fm);
	if (out.empty()) out.push_back(tau::_F());
	return out;
}

/** @internal @copydoc is_tau_formula_sat @endinternal */
template <NodeType node>
result<bool> is_tau_formula_sat(tref fm, const int_t start_time,
	const bool output)
{
	result<bool> r;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// the hidden 0/1 streams of this decision, in the carrier its types name
	bool_carrier_scope<node> carrier(fm);
	// This is the cross-revision satisfiability result cache. Any U/R/W/S/T
	// content routes a query through the full LTL(ABA) pipeline -- one
	// ltlsynt subprocess per call -- and the pointwise revision asks the
	// same (formula, start_time) query again on every later update. Memoise
	// the verdict under TAU_CACHE, keyed like `is_clause_sat`'s
	// cache and invalidated by the tree GC like every other create_cache
	// table. The `output` flag only adds logging/exports on top of the same
	// verdict, so it is not part of the key -- but an output=true call
	// still runs the full computation for its side effects (and stores the
	// verdict for others). Never share a cvc5 solver or ltlsynt session
	// across calls -- the result cache is the only safe port.
	//
	// the memos are keyed on the formula as given; fm is rewritten below
	[[maybe_unused]] const tref key_fm = fm;
#ifdef TAU_CACHE
	// bounded: a running specification's updates ask at new start times
	using memo_key_t = std::tuple<int_t, std::pair<unsigned, size_t>>;
	using cache_t = bounded_cache<std::pair<tref, memo_key_t>, bool,
		subtree_pair_less<node, memo_key_t>, 0, &cache_bound>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	const auto cache_key = std::make_pair(key_fm, memo_key_t{ start_time,
		decision_reading() });
	// The memo is keyed on (formula, start_time, reading) only, while
	// every runtime budget (the LTL(ABA) caps and knobs, the algebras'
	// options) can change the verdict: `sat φ`, a changed budget, `sat φ`
	// must not return the first query's answer. Drop the entries whenever
	// the budgets moved.
	static uint64_t cache_budget = verdict_budget_fingerprint<node>();
	const uint64_t asked_budget = verdict_budget_fingerprint<node>();
	drop_rows_of_other_budgets<node>(cache, cache_budget);
	if (!output) {
		if (auto it = cache.find(cache_key); it != cache.end())
			return r.with_assert_check_value(it->second);
	}
#endif // TAU_CACHE
	auto memoize = [&](bool value) {
#ifdef TAU_CACHE
		// A constant of type tau asked about meanwhile over other traces
		// leaves its own rows: this verdict is stored under the budgets it
		// was asked with, or not at all.
		drop_rows_of_other_budgets<node>(cache, cache_budget);
		if (cache_budget == asked_budget)
			cache.emplace(cache_key, value);
#endif // TAU_CACHE
		r = value;
	};

	LOG_TRACE << "is_tau_formula_sat/fm: " << LOG_FM(fm);
	// Merge top-level (G A) && (G B) → G(A && B) up-front.  Direct
	// callers (the PWR-output → is_realizable path in test_pwr_*,
	// for example) reach is_tau_formula_sat without going through
	// api::sat / api::realizable, so the flatten that lives there
	// would be skipped.  Doing it here too is idempotent and ensures
	// every entry point sees a normalised conjunction-of-G shape.
	fm = flatten_always_conjuncts<node>(fm);
	// An input read before step 0 is the text of a Tau constant, whose
	// past the system chooses, on every route below.
	fm = inputs_before_start_as_outputs<node>(fm);
	// As written: the direct fixpoint route builds the game from the
	// formula, and the data game plays it, without ltlsynt
	// (fixpoint_route.h).
	TAU_TRY(const fixpoint_verdict fv, fixpoint_route_realizable<node>(fm,
		start_time, output));
	if (fv != fixpoint_verdict::not_taken) {
		const bool value = fv == fixpoint_verdict::realizable;
		LOG_DEBUG << "Decided by the direct fixpoint route: "
			<< LOG_VAL(value);
		LOG_TRACE << "is_tau_formula_sat/result: " << LOG_VAL(value);
		memoize(value);
		DBG(assert(r.is_well_formed());)
		return r;
	}
	// A specification is satisfiable when it can be executed indefinitely
	// whatever the inputs (README "Satisfiability"): for full LTL that is
	// realizability, decided by the game.
	// `paths`, when given, is the normalized formula, a disjunction whose
	// paths are asked one by one.
	auto decide_by_game = [&](tref paths = nullptr) -> result<bool> {
		auto _s = r.open("ltl_realizability");
		LOG_DEBUG << "Sat decided as LTL(ABA) realizability (ltlsynt "
			"game): " << LOG_FM(fm);
		auto realizable = is_ltl_aba_realizable<node>(fm, start_time,
			output);
		// Only a game that could not run at all (no ltlsynt, or a build
		// that starts no programs: code::not_found) falls back: any other
		// error of the game (a limit, a failed or distrusted ltlsynt) stands.
		if (!realizable.has_value() && paths
			&& report_has_code(realizable.report(), code::not_found)) {
			// The game could not run.
			// A disjunct that is satisfiable alone still decides: the
			// system plays it whatever the inputs, and it implies the
			// disjunction. Unsatisfiable disjuncts decide nothing, as
			// the game may choose between them by the inputs: the
			// error of the game stands then.
			LOG_DEBUG << "The game gave no verdict: looking for a "
				"disjunct satisfiable alone in " << LOG_FM(paths);
			auto by_path = some_path_sat<node>(paths, [&](tref clause) {
				return is_clause_sat<node>(clause, start_time);
			});
			if (by_path.has_value() && by_path.value()) {
				append_rejected_candidate(r, "the game gave no verdict; "
					"a disjunct satisfiable alone decides the "
					"disjunction", TAU_TO_STR(fm),
					std::move(realizable).report());
				r.merge(std::move(by_path));
				LOG_TRACE << "is_tau_formula_sat/result: "
					<< LOG_VAL(true);
				memoize(true);
				DBG(assert(r.is_well_formed());)
				return std::move(r);
			}
			append_rejected_candidate(r, "no disjunct is satisfiable "
				"alone, which does not refute a disjunction over "
				"inputs", TAU_TO_STR(paths),
				std::move(by_path).report());
		}
		if (!realizable.has_value()) {
			// no verdict at all: the error of the decision says why
			r.merge(std::move(realizable));
			return pass_on_no_verdict(r);
		}
		// Keep the decision's report on the success path too: it carries
		// the ltlsynt call count, which the case [PWR-R6-01] of
		// tests/unit/test_pointwise_revision.cpp reads.
		const bool value = realizable.value();
		r.merge(std::move(realizable));
		LOG_TRACE << "is_tau_formula_sat/result: " << LOG_VAL(value);
		memoize(value);
		DBG(assert(r.is_well_formed());)
		return std::move(r);
	};
	// U, R, W, S, T, a nested sometimes and an always over a temporal body
	// go to ltlsynt's game whole. Formulas whose only temporal operators are
	// un-nested always and sometimes are asked path by path below.
	if (sat_has_ltl_operators<node>(fm)) {
		LOG_DEBUG << "Temporal operators beyond un-nested always and "
			"sometimes: the formula is decided whole";
		return decide_by_game();
	}
	// `ltl-safety-route game`: ltlsynt's game decides a formula that reads a
	// stream too. Its verdict is the verdict of the paths wherever both
	// decide: both decide realizability (README "Satisfiability"). A formula
	// without streams has no proposition the game could play, and without
	// ltlsynt there is no game: the paths decide those.
	if (ltl_safety_by_game() && ltlsynt_available()
		&& tree<node>::get(fm).find_top(is_io_var<node>)) {
		LOG_DEBUG << "ltl-safety-route game: the game decides";
		return decide_by_game();
	}
	tref normalized_fm;
	{
		auto _s = r.open("normalize");
		TAU_TRY_OR(normalized_fm, normalize_with_temp_simp<node>(fm),
			code::internal_error, "Normalization failed");
	}
	if (disjunction_needs_game<node>(fm, normalized_fm)) {
		LOG_DEBUG << "Disjunction over inputs: no single path decides, "
			"the game must choose between them";
		return decide_by_game(normalized_fm);
	}
	LOG_DEBUG << "Normalized formula, decided path by path: "
		<< LOG_FM(normalized_fm);
	{
		auto _s = r.open("expression_paths");
		TAU_TRY(bool sat, some_path_sat<node>(normalized_fm,
			[&](tref clause) {
				return is_clause_sat<node>(clause, start_time);
			}));
		if (sat) {
			LOG_TRACE << "is_tau_formula_sat/result: " << LOG_VAL(true);
			memoize(true);
			DBG(assert(r.is_well_formed());)
			return r;
		}
	}
	LOG_TRACE << "is_tau_formula_sat/result: " << LOG_VAL(false);
	memoize(false);
	DBG(assert(r.is_well_formed());)
	return r;
}

/**
 * @internal
 * @brief Whether the normalized check @p fm of `is_tau_impl` or
 * `are_tau_equivalent` has a model over traces: every input stream is read
 * as an output (`inputs_as_outputs`) and the formula is decided, the safety
 * fragment path by path by `is_clause_sat`, a check with full-LTL
 * operators by `is_tau_formula_sat`, on the same trace reading. The
 * renaming comes after the normalization, so the normalization of the check
 * shares its memos with every other reading of the formula, and two checks
 * that normalize alike decide one renamed tree.
 * @param fm The normalized refutation of a check, inputs as written.
 * @return `true` when some trace satisfies @p fm, `false` as soon as no
 * disjunct is satisfiable; an error when no disjunct is satisfiable and
 * one of them is undecided.
 * @endinternal
 */
template <NodeType node>
result<bool> trace_check_sat(tref fm) {
	result<bool> r;
	tref check;
	{
		use_hooks_guard<node> hooks_off(false);
		check = inputs_as_outputs<node>(fm);
	}
	++trace_check_decisions;
	trace_check_decided_nodes += log_unfolded_size<node>(check,
		std::numeric_limits<size_t>::max() / 2);
	LOG_DEBUG << "Decided over traces, inputs read as outputs: "
		<< LOG_FM(check);
	// is_clause_sat decides the safety fragment only; what sat
	// routes to the LTL pipeline is decided there
	if (sat_has_ltl_operators<node>(check))
		return is_tau_formula_sat<node>(check);
	// One satisfiable disjunct refutes the check even when another is
	// undecided.
	auto _s = r.open("expression_paths");
	TAU_TRY(bool sat, some_path_sat<node>(check, [](tref c) {
		return is_clause_sat<node>(c); }));
	return r.with_value(sat);
}

/** @internal @copydoc is_tau_impl @endinternal */
template <NodeType node>
result<bool> is_tau_impl(tref f1, tref f2) {
	result<bool> r;
	using tau = tree<node>;
	if (!f1 || !f2) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	TAU_TRY(tref f1n, normalize<node>(f1));
	TAU_TRY(tref f2n, normalize<node>(f2));
	TAU_TRY(tref imp_check, normalize_with_temp_simp<node>(
		tau::build_wff_neg(tau::build_wff_imply(f1n, f2n))));
	LOG_DEBUG << "Implication over traces, refuted by a model of: "
		<< LOG_FM(imp_check);
	TAU_TRY(bool sat, trace_check_sat<node>(imp_check));
	return r.with_assert_check_value(!sat);
}

/** @internal @copydoc are_tau_equivalent @endinternal */
template <NodeType node>
result<bool> are_tau_equivalent(tref f1, tref f2) {
	result<bool> r;
	using tau = tree<node>;
	if (!f1 || !f2) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	// Negate equivalence for unsat check
	TAU_TRY_OR(tref f1n, normalize<node>(f1), code::internal_error,
		"Normalization of the first formula failed");
	TAU_TRY_OR(tref f2n, normalize<node>(f2), code::internal_error,
		"Normalization of the second formula failed");
	TAU_TRY_OR(tref equiv_check, normalize_with_temp_simp<node>(
			tau::build_wff_neg(tau::build_wff_equiv(f1n, f2n))),
		code::internal_error,
		"Normalization of the equivalence check failed");
	LOG_DEBUG << "Equivalence over traces, refuted by a model of: "
		<< LOG_FM(equiv_check);
	TAU_TRY(bool sat, trace_check_sat<node>(equiv_check));
	return r.with_assert_check_value(!sat);
}

/** @internal @copydoc are_equal_at_every_step @endinternal */
template <NodeType node>
result<bool> are_equal_at_every_step(tref f1, tref f2) {
	result<bool> r;
	using tau = tree<node>;
	if (!f1 || !f2) return r.with_assert_check_error(
		code::invalid_argument, messages::invalid_arguments);
	// a question of its own, also when it comes up in an update of a running
	// specification: it is asked from step 0
	const struct own_question {
		const inner_question_scope no_output;
		const bool later = std::exchange(ltl_played_from_later_step, false);
		~own_question() { ltl_played_from_later_step = later; }
	} own;
	auto undecided = [&](const char* why) {
		return r.with_error(code::unsupported_operation, std::string(
			"whether two formulas are equal at every step could not be "
			"decided: ") + why, {{label::value, truncate_for_message(
				TAU_TO_STR(f1) + " and " + TAU_TO_STR(f2))}});
	};
	const bool infinite = !ltl_finite_routing();
	int_t back = 0; // the furthest a read goes back before step 0
	int_t ahead = 0; // the furthest one reads ahead
	tref differ;
	{
		// no hook folds a read of a finite trace away
		use_hooks_guard<node> hooks_off(false);
		differ = tau::build_wff_or(
			tau::build_wff_and(f1, tau::build_wff_neg(f2)),
			tau::build_wff_and(tau::build_wff_neg(f1), f2));
		if (tau::get(differ).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::ref) || t.is(tau::capture); }))
				return undecided("a call without a value is not compared step "
					"by step");
		// a free variable has one value for the whole trace, as an uninterpreted
		// constant has
		auto is_used = [&differ](const std::string& name) {
			return tau::get(differ).find_top([&name](tref n) {
				const auto& t = tau::get(n);
				return (t.is(tau::var_name) || t.is(tau::uconst_name))
					&& t.get_string().find(name) != std::string::npos;
			}) != nullptr;
		};
		const trefs open = get_free_vars<node>(differ);
		subtree_map<node, tref> constants;
		for (tref v : open) {
			if (!is_child<node>(v, tau::var_name)) continue;
			const size_t type = tau::get(v).get_ba_type();
			if (!pack_type_is_atomless<node>(type)
				&& !pack_type_is_atomic<node>(type))
					return undecided("a free variable of no algebra is not "
						"compared step by step");
			// The type is in the name: one name is of one type.
			std::string name = "free" + std::to_string(constants.size())
				+ "_" + std::to_string(type);
			while (is_used(name)) name += "_";
			constants.emplace(v, tau::trim(
				tau::build_bf_uconst("", name, type)));
		}
		// replaced as a tree, a variable would be replaced where a quantifier
		// binds it too
		if (tau::get(differ).find_top([&constants](tref n) {
			return is_logical_or_functional_quant<node>(n)
				&& std::ranges::any_of(tau::get(n).get_children(),
					[&constants](tref c) { return constants.contains(c); });
		})) return undecided("a variable is free and bound at once");
		differ = inputs_as_outputs<node>(
			rewriter::replace<node>(differ, constants));
		// (Over finite traces each comparison says itself which steps it reads.)
		if (infinite) {
			back = get_deepest_lookback<node>(differ);
			ahead = max_forward_offset<node>(differ);
			int64_t last = 0;
			for (tref v : tau::get(differ).select_top(
				is_child<node, tau::io_var>))
			{
				if (!is_io_initial<node>(v)) continue;
				const int64_t at = get_io_time_point<node>(v);
				if (at < -int64_t{ back }) back = static_cast<int_t>(
					std::min(-at, int64_t{
						std::numeric_limits<int_t>::max() }));
				last = std::max(last, at);
			}
			if (last + ahead + back > std::numeric_limits<int_t>::max())
				return undecided("a step past the last time point is not "
					"compared");
			if (tau::get(differ).find_top(is<node, tau::weak_mark>)) {
				// a starred read says of its own what holds before step 0
				if (back > 0) return undecided("a starred read is not "
					"compared beside a read back");
				// every step ahead is there
				differ = strip_weak_marks<node>(differ);
			}
			if (back > 0 && tau::get(differ).find_top(has_condition<node>))
				return undecided("a comparison with a condition is not "
					"compared beside a read back");
		}
	}
	// Whether @p fm holds at some step of some trace. Step 0 of @p fm is step
	// `back` + `ahead` of the traces asked about: every step it reads is one of
	// theirs, those before step 0 with values of their own, and no read is ahead.
	auto holds_somewhere = [back, ahead](tref fm) -> result<bool> {
		{
			// nor the start of the question
			use_hooks_guard<node> hooks_off(false);
			const int_t start = back + ahead;
			if (ahead > 0) fm = delay_part<node>(fm, ahead);
			if (back > 0) fm = on_later_clock<node>(fm, back);
			if (start > 0) fm = tau::build_wff_and(
				tau::build_wff_ctn_gteq(tau::get(tau::ctnvar, "t"),
					tau::get_num(static_cast<uint64_t>(start))),
				keep_past_ranges<node>(fm, start, "t"));
			fm = tau::build_wff_sometimes(fm);
		}
		LOG_DEBUG << "Equality at every step, refuted by a model of: "
			<< LOG_FM(fm);
		return is_tau_formula_sat<node>(fm);
	};
	// @p fm with each comparison @p value at the steps where it reads a step
	// before step 0
	auto with_missing_samples = [](tref fm, bool value) {
		use_hooks_guard<node> hooks_off(false);
		subtree_map<node, tref> read;
		for (tref c : tau::get(fm).select_top(is_read_comparison<node>)) {
			const int_t k = get_deepest_lookback<node>(c);
			if (k <= 0) continue;
			tref v = tau::get(tau::ctnvar, "t");
			tref n = tau::get_num(static_cast<uint64_t>(k));
			read.emplace(c, value
				? tau::build_wff_or(tau::build_wff_ctn_lt(v, n), c)
				: tau::build_wff_and(tau::build_wff_ctn_gteq(v, n), c));
		}
		return read.empty() ? fm : rewriter::replace<node>(fm, read);
	};
	TAU_TRY(const bool different, holds_somewhere(differ));
	if (!different || back == 0) return r.with_value(!different);
	// A read before step 0 is a missing sample (README "Lookback
	// initialization"): the comparison has a truth value of its own there.
	// Two formulas that are equal for a choice of these values do not differ.
	for (const bool value : { false, true }) {
		TAU_TRY(const bool still,
			holds_somewhere(with_missing_samples(differ, value)));
		if (!still) return undecided("the two differ only by the value of "
			"a read before step 0");
	}
	return r.with_value(false);
}

/** @internal @copydoc simp_tau_unsat_valid @endinternal */
template <NodeType node>
result<tref> simp_tau_unsat_valid(tref fm, const int_t start_time,
	const bool output, const bool may_be_valid)
{
	result<tref> r;
	using tau = tree<node>;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	LOG_TRACE << "simp_tau_unsat_valid/fm: " << LOG_FM(fm);
	// Check if formula is valid. Validity distributes over conjunction, so
	// where the formula is a conjunction of independent units the unit-wise
	// verdict is exact and cheap; the monolithic check stays for the rest.
	// The unit-wise verdicts are taken at start time 0 (the only start time
	// the caller uses); any other start time keeps the monolithic checks.
	const bool factor = pack_ba_component_factoring_enabled<node>()
		&& start_time == 0;
	// The formula of a constant is decided from step 0 on, as the zero test
	// of the constant decides it (tau_ba::is_zero)
	auto asked = [&](tref f) -> result<tref> {
		if (start_time) return result<tref>{}.with_value(f);
		return constant_at_step_zero<node>(f);
	};
	// 0 when the caller knows the formula is not valid
	int fv = may_be_valid ? -1 : 0;
	if (factor && fv < 0) {
		auto fvr = factored_tau_valid<node>(fm);
		if (fvr.has_value()) {
			fv = fvr.value();
			r.merge(std::move(fvr));
		} else {
			// the monolithic check below decides instead: a rejected
			// candidate
			append_rejected_candidate(r, "the unit-wise validity of the "
				"formula could not be decided", TAU_TO_STR(fm),
				std::move(fvr).report());
		}
	}
	if (fv == 1) {
		LOG_DEBUG << "Every independent unit is valid: simplified to T";
		return r.with_assert_check_value(tau::_T());
	}
	// is_tau_impl decides validity from step 0: a formula valid from there
	// need not be valid from a later start (sometimes [t = 0])
	if (fv < 0 && start_time == 0) {
		// an undecided validity only means no simplification here
		LOG_DEBUG << "Validity of the whole formula: " << LOG_FM(fm);
		auto v = [&]() -> result<bool> {
			result<bool> r;
			TAU_TRY(tref started, asked(fm));
			return is_tau_impl<node>(tau::_T(), started);
		}();
		if (v.has_value()) {
			bool valid = v.value();
			r.merge(std::move(v));
			if (valid) {
				LOG_DEBUG << "Formula is valid: simplified to T";
				return r.with_assert_check_value(tau::_T());
			}
		} else {
			// the simplification keeps its answer: a rejected
			// candidate
			append_rejected_candidate(r, "the validity of the formula could "
				"not be decided", TAU_TO_STR(fm), std::move(v).report());
		}
	}
	// (a value of type tau can be an update, whose rules a revision takes one
	// by one: two that share no output stay two)
	TAU_TRY_OR(tref normalized_fm, normalizer_keeping_parts<node>(fm),
		code::internal_error, "Normalization failed");
	trefs clauses = {tau::_F()};
	// Check satisfiability of each clause -- unit-wise where exact
	{
		auto _s = r.open("expression_paths");
		// the report of the first clause that could not be decided
		std::optional<result<tref>> failed;
		trefs paths;
		for_each_path<node>(normalized_fm, [&](tref c) {
			paths.push_back(c);
			return true;
		});
		auto keep_sat = [&](tref clause) {
			// A clause that reads an input is zero when it is not
			// realizable, which does not distribute over a disjunction:
			// (G o = i) && (F o = 1 || G o = 0) is realizable although
			// neither disjunct is. Beside another path it is kept, and
			// the decision of the whole formula judges it. Alone it is
			// kept too: it has traces, so F is no formula equivalent to
			// it, and a constant of type tau keeps its value as written.
			// Its formula is what a conjunction with another literal
			// (`&` of two literals) and a revision read, and there the
			// clause may meet one that makes it realizable. Its zero test
			// still decides it unrealizable. An input-free clause is
			// dropped below only when it is unrealizable, which for it
			// (no input to answer) means it has no trace: the formula
			// stays equivalent over traces, and the set of programs of
			// a literal stays as it was.
			if (atom_has_any_input<node>(clause)) {
				clauses.push_back(clause);
				return true;
			}
			if (factor) {
				auto fs = factored_tau_realizable<node>(clause);
				if (!fs.has_value()) {
					failed.emplace(result<tref>{});
					failed->merge(std::move(fs));
					return false;
				}
				const int v = fs.value();
				r.merge(std::move(fs));
				if (v >= 0) {
					if (v == 1) clauses.push_back(clause);
					return true;
				}
			}
			// a clause sat routes to the LTL pipeline is decided there.
			// So is a path of a formula kept as written that has a
			// temporal operator below a negation: is_tau_formula_sat
			// normalizes it first.
			// And so is a clause started at step 0, which has statements
			// about the steps before its lookback beside its own.
			auto from_zero = asked(clause);
			if (!from_zero.has_value()) {
				// the zero test of the constant refuses it alike:
				// the clause is kept as it is written
				append_rejected_candidate(r, "a disjunct has no form "
					"started at step 0", TAU_TO_STR(clause),
					std::move(from_zero).report());
				clauses.push_back(clause);
				return true;
			}
			tref started = from_zero.value();
			// The clauses keep their input reads before step 0 for
			// the run to fill; the decision reads them as
			// is_tau_formula_sat does.
			auto sat = started != clause
				|| sat_has_ltl_operators<node>(clause)
				|| !temporal_layer_is_positive<node>(clause)
				? is_tau_formula_sat<node>(started, start_time,
					output)
				: is_clause_sat<node>(
					inputs_before_start_as_outputs<node>(clause),
					start_time);
			if (!sat.has_value()) {
				failed.emplace(result<tref>{});
				failed->merge(std::move(sat));
				return false;
			}
			if (sat.value()) clauses.push_back(clause);
			r.merge(std::move(sat));
			return true;
		};
		for (tref c : paths) if (!keep_sat(c)) break;
		if (failed) {
			TAU_TRY_OR(tref unused, std::move(*failed),
				code::internal_error,
				"is_clause_sat returned neither a "
				"value nor an error while simplifying a "
				"disjunct");
			(void)unused;
		}
	}
	r = tau::build_wff_or(simplify_dnf_clauses<node>(clauses));
	LOG_TRACE << "simp_tau_unsat_valid/result: " << LOG_FM(r.value());
	DBG(assert(r.is_well_formed());)
	return r;
}

/*
 *  Possible tests:
 *  (o1[t-1] = 0 -> o1[t] = 1) && (o1[t-1] = 1 -> o1[t] = 0) && o1[0] = 0, passing
 *  o1[0] = 0 && o1[t] = 0 -> o1[0] = 0 && o1[t] = 0, passing
 *  o1[t] = i1[t] && o1[3] = 0 -> F, passing
 *  o1[t-1] = i1[t] -> F, passing
 *  o1[t-2] = 0 && o1[1] = 0 -> should be o1[t-2] = 0 && o1[t-1] = 0 && o1[t] = 0 && o1[1] = 0, passing
 */

} // namespace idni::tau_lang

#endif // __IDNI__TAU__SATISFIABILITY_TMPL_H__
