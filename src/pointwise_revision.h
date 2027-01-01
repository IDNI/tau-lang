// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Pointwise revision for nested-temporal LTL(ABA).
//
// Implements a hybrid semantic-syntactic algorithm:
//   - Semantic per-step formula ((∃o. α∧β) → α) ∧ β at atomic leaves
//   - REAL checks (is_tau_formula_sat) at temporal operator nodes for
//     commitment-side selection
//   - And-distribution into invariant slots for clause-level granularity
//
// On safety inputs G(α) * G(β), this produces the per-step formula
// G(((∃o.α∧β)→α) ∧ β).

#ifndef __IDNI__TAU__POINTWISE_REVISION_H__
#define __IDNI__TAU__POINTWISE_REVISION_H__

#include <functional>
#include <limits>
#include <map>
#include <set>
#include <string>

#include "satisfiability.h"
#include "early_time.h"
#include "logging.h"

#include <atomic>

namespace idni::tau_lang {

/// The deprecated `pwr-semantic` option (`--pwr-semantic` on the CLI,
/// `api::set_pwr_semantic_fallback`). It has no effect: the temporal
/// pointwise revision below always revises in fast mode. It stays settable
/// and reads back, so scripts that set it keep running; turning it on only
/// prints the warning of @ref warn_pwr_semantic_deprecated. OFF by default.
inline bool pwr_semantic_fallback = false;

/// Tells once per process that `pwr-semantic` is deprecated. Every way of
/// turning the option on (`set`, `enable`, `toggle`, the command line, the
/// environment, `api::set_pwr_semantic_fallback`) calls this, so the first
/// one warns and the others stay quiet.
inline void warn_pwr_semantic_deprecated() {
	static std::atomic<bool> warned{ false };
	if (warned.exchange(true)) return;
	TAU_LOG_WARNING << "the option pwr-semantic (semantic revision) is "
		"deprecated and has no effect: the default fast-mode pointwise "
		"revision revises";
}

// ---------------------------------------------------------------------------
// AST classification helpers
// ---------------------------------------------------------------------------

/// @brief Identify the temporal operator kind of a wff node.
enum class temporal_op { NONE, ALWAYS, SOMETIMES, U, R, W, S, T };

/**
 * @brief Return the temporal operator kind at the root of a wff node.
 * @tparam node Tree node type.
 * @param fm Formula to inspect (may be null).
 * @return The operator kind, or `temporal_op::NONE` when the root is not
 * a temporal operator.
 */
template <NodeType node>
temporal_op get_temporal_op(tref fm) {
	using tau = tree<node>;
	if (!fm) return temporal_op::NONE;
	const auto& t = tau::get(fm);
	if (!t.has_child()) return temporal_op::NONE;
	auto nt = t[0].value.nt;
	if (nt == tau::wff_always)    return temporal_op::ALWAYS;
	if (nt == tau::wff_sometimes) return temporal_op::SOMETIMES;
	if (nt == tau::wff_until)         return temporal_op::U;
	if (nt == tau::wff_release)         return temporal_op::R;
	if (nt == tau::wff_weak_until)         return temporal_op::W;
	if (nt == tau::wff_since)         return temporal_op::S;
	if (nt == tau::wff_trigger)         return temporal_op::T;
	return temporal_op::NONE;
}

/**
 * @brief True iff the root of @p fm is a temporal operator.
 * @tparam node Tree node type.
 * @param fm Formula to inspect.
 * @return `true` iff `get_temporal_op` is not `temporal_op::NONE`.
 */
template <NodeType node>
bool is_temporal(tref fm) {
	return get_temporal_op<node>(fm) != temporal_op::NONE;
}

/**
 * @brief Check if the operator is binary (U/R/W/S/T) vs unary
 * (G/F/sometimes).
 * @param op Operator kind.
 * @return `true` for U, R, W, S and T.
 */
inline bool is_binary_temporal(temporal_op op) {
	return op == temporal_op::U || op == temporal_op::R
	    || op == temporal_op::W || op == temporal_op::S
	    || op == temporal_op::T;
}

/**
 * @brief True iff @p fm is a non-temporal formula: an atom or any Boolean
 * combination of atoms with no temporal operator anywhere inside.
 *
 * PW-N2: the semantic per-step revision (semantic_revise_atoms) is defined
 * for these as a whole: its ∃o.(α∧β) → α construction only needs α and β
 * to be step formulas, not atoms. revise() relies on this so that a
 * conjunction such as `(i1 = 1 -> o1 = 1) && o2 = 0` against an atom
 * update is revised rather than dropped as an operator mismatch.
 * @tparam node Tree node type.
 * @param fm Formula to inspect; a null tref yields `false`.
 * @return `true` iff no temporal operator occurs in @p fm.
 */
template <NodeType node>
bool is_non_temporal_fm(tref fm) {
	using tau = tree<node>;
	if (!fm) return false;
	return tau::get(fm).find_top([](tref n) {
		return is_temporal<node>(n);
	}) == nullptr;
}

/**
 * @brief The fixed steps a non-temporal formula reads.
 *
 * Collects the absolute positions (`o1[3]`) of its stream reads. Fails when
 * it reads a stream relative to `t` or at a negative step, or reads none:
 * then the steps it pins are not a finite set of fixed ones.
 * @tparam node Tree node type.
 * @param fm Non-temporal formula.
 * @param steps Receives the fixed steps read.
 * @return `true` iff every read is at a fixed step >= 0 and there is one.
 */
template <NodeType node>
bool pinned_steps(tref fm, std::set<int_t>& steps) {
	using tau = tree<node>;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (!is_io_initial<node>(v)) return false;
		int_t k = get_io_time_point<node>(v);
		if (k < 0) return false;
		steps.insert(k);
	}
	return !steps.empty();
}

// ---------------------------------------------------------------------------
// Role decomposition: invariant side vs commitment side
// ---------------------------------------------------------------------------

/**
 * @brief The invariant and commitment sides of a binary temporal operator.
 * @tparam node Tree node type.
 */

template <NodeType node>
struct role_pair { tref invariant; tref commitment; };

/**
 * @brief For a binary temporal operator, extract the invariant and
 * commitment children.
 *
 *   U: inv=LHS, commit=RHS    (φ₁ U φ₂)
 *   W: inv=LHS, commit=RHS    (φ₁ W φ₂) — weak until
 *   R: inv=RHS, commit=LHS    (φ₁ R φ₂) — dual of U
 *   S: inv=LHS, commit=RHS    (φ₁ S φ₂)
 *   T: inv=RHS, commit=LHS    (φ₁ T φ₂) — dual of S
 *
 * Only valid for binary temporal operators (U/R/W/S/T); G, F/sometimes and
 * non-temporal roots yield `{nullptr, nullptr}`.
 * @tparam node Tree node type.
 * @param fm Binary temporal formula.
 * @return The invariant and commitment children.
 */
template <NodeType node>
role_pair<node> decompose_roles(tref fm) {
	using tau = tree<node>;
	auto op = get_temporal_op<node>(fm);
	if (!is_binary_temporal(op)) return { nullptr, nullptr };
	const auto& args = tau::get(fm)[0];
	if (op == temporal_op::R || op == temporal_op::T)
		return { args.child(1), args.first() };
	return { args.first(), args.child(1) };
}

/**
 * @brief Rebuild a binary temporal operator from invariant and commitment
 * sides.
 * @tparam node Tree node type.
 * @param op Binary operator kind (U/R/W/S/T).
 * @param inv Invariant side.
 * @param commit Commitment side.
 * @return The rebuilt formula, or nullptr for a non-binary @p op.
 */
template <NodeType node>
tref rebuild_from_roles(temporal_op op, tref inv, tref commit) {
	using tau = tree<node>;
	switch (op) {
		case temporal_op::U: return tau::build_wff_until(inv, commit);
		case temporal_op::W: return tau::build_wff_weak_until(inv, commit);
		case temporal_op::R: return tau::build_wff_release(commit, inv);
		case temporal_op::S: return tau::build_wff_since(inv, commit);
		case temporal_op::T: return tau::build_wff_trigger(commit, inv);
		default: return nullptr;
	}
}

// Visit the conjuncts in written order.
template <NodeType node>
void visit_top_conjuncts(tref fm, const auto& visit) {
	for (tref c : get_cnf_wff_clauses<node>(fm)) visit(c);
}

/**
 * @brief Gather top-level conjuncts from a conjunction chain.
 *
 * Nested `wff_and` nodes are flattened; any other node is appended as one
 * conjunct.
 * @tparam node Tree node type.
 * @param fm Formula to flatten (a null tref adds nothing).
 * @param out Receives the conjuncts in left-to-right order.
 */

template <NodeType node>
void gather_top_conjuncts(tref fm, std::vector<tref>& out) {
	get_leaves<node>(fm, tree<node>::wff_and, out);
}

/**
 * @brief Select current-time system output variables from a formula.
 *
 * For the per-step semantic formula, we quantify only current-step
 * controllable outputs (o_i[t]), NOT lookback outputs (o_i[t-k])
 * and NOT input variables (i_j[t]).  In tau-ltl's AST, atoms at
 * temporal-tree leaves reference the current time step after
 * normalization, so all output io_vars found here are current-time.
 * @tparam node Tree node type.
 * @param fm Formula to scan.
 * @return The current-time output io_vars of @p fm.
 */

template <NodeType node>
trefs select_output_vars(tref fm) {
	using tau = tree<node>;
	auto pred = [](tref n) {
		if (!is_child<node, tau::io_var>(n)) return false;
		if (!tau::get(n).is_output_variable()) return false;
		// Exclude lookback variables (o[t-k], k>0) — only current-time.
		if (get_io_var_shift<node>(n) != 0) return false;
		return true;
	};
	return tau::get(fm).select_top(pred);
}

/**
 * @brief The outputs of its own step that @p body reads: the relative reads
 * `o[t]`, not a lookback `o[t-k]` (a value already played) and not a fixed
 * position `o[n]`. Each once, in the order of the formula. These are the
 * outputs `o` of `ex o.` in the pointwise revision operator.
 * @tparam node Tree node type.
 * @param body A non-temporal formula, an always body.
 * @return The current-step outputs of @p body.
 */
template <NodeType node>
trefs pwr_step_outputs(tref body) {
	trefs outs;
	for (tref v : select_output_vars<node>(body))
		if (!is_io_initial<node>(v)
			&& std::find(outs.begin(), outs.end(), v) == outs.end())
				outs.push_back(v);
	return outs;
}

/**
 * @brief The step formula "@p body has a solution at this step":
 * `ex o. body`, o the outputs of the step (pwr_step_outputs), normalized.
 * The inputs and the lookback reads stay free: the run reads them before
 * the step solves. This is the antecedent `ex o. phi && psi` of the
 * pointwise revision operator, and the guard "the alternative solves" of
 * an iterated revision (interpreter::pointwise_revision).
 * @tparam node Tree node type.
 * @param body A non-temporal formula, an always body.
 * @return The normalized existential (@p body itself, normalized, when it
 * reads no output of its step); an error when the normalization fails.
 */
template <NodeType node>
result<tref> pwr_exists_current_outputs(tref body) {
	using tau = tree<node>;
	const trefs outs = pwr_step_outputs<node>(body);
	return normalize_non_temp<node>(outs.empty() ? body
		: tau::build_wff_ex_many(outs, body));
}

/**
 * @brief Whether no values of the streams satisfy @p fm, asked to shorten a
 * revision: by its normal form, and by the solver where that is neither T nor
 * F, as for two comparisons of a bitvector with different constants. False
 * when it is not decided; the question then leaves nothing behind.
 * @tparam node Tree node type.
 * @param fm A non-temporal formula.
 * @return True only when @p fm is shown to have no solution.
 */
template <NodeType node>
bool pwr_has_no_solution(tref fm) {
	using tau = tree<node>;
	far_attempt_budget aside;
	bool none = false;
	if (auto n = normalize_non_temp<node>(fm); n.has_value()) {
		const auto& t = tau::get(n.value());
		if (t.equals_F()) none = true;
		else if (!t.equals_T()) {
			auto sat = is_non_temp_nso_satisfiable<node>(n.value());
			none = sat.has_value() && !sat.value();
		}
	}
	if (aside.ran_out()) {
		aside.drop_budget();
		none = false;
		// what the question cached may hold a missing answer
		tau::clear_caches();
	}
	aside.drop_pending();
	return none;
}

// Defined in revision_rules.h.
template <NodeType node>
std::set<int_t> constraint_stretches(const trefs& bodies, int_t start);

/// Relative reads whose value comes from an earlier step.
template <NodeType node>
trefs pwr_lookbacks(tref fm) {
	return tree<node>::get(fm).select_top([](tref x) {
		return is_child<node, tree<node>::io_var>(x) && get_io_var_shift<node>(x) > 0;
	});
}

/**
 * @brief Decide elapsed clocks, keeping the boundaries that open a read
 * of a previous step in a rule still in force.
 * @tparam node Tree node type.
 * @param fm The body of an always statement.
 * @param start The step from which on it is asked.
 * @param keep_guards Keep the starting bounds in a statement of the run.
 * @return The formula, @p fm itself when no comparison is over.
 */
template <NodeType node>
tref pwr_asked_from(tref fm, int_t start, bool keep_guards = true) {
	using tau = tree<node>;
	subtree_map<node, tref> over;
	for (tref c : tau::get(fm).select_top(is<node, tau::constraint>)) {
		if (last_constraint_change<node>(c) < start) over.emplace(c,
			tau::trim(ctn_holds_at<node>(c, start) ? tau::_T() : tau::_F()));
	}
	if (over.empty()) return fm;
	use_hooks_guard<node> hooks_on(true);
	auto decide = [&](tref f) { return tau::reget(rewriter::replace<node>(f, over)); };
	const tref now = decide(fm);
	if (!keep_guards || !start) return now;
	trefs reads = pwr_lookbacks<node>(now);

	// A boundary belongs to both adjoining stages. Keep it once for
	// each live read, at the beginning of its uninterrupted use.
	const auto cuts = constraint_stretches<node>({ fm }, 0);
	const auto all = over;
	auto earlier = over;
	std::set<tref> opened;
	for (auto it = cuts.rbegin(); it != cuts.rend() && !reads.empty(); ++it) {
		if (!*it || *it > start) continue;
		for (auto& [c, value] : earlier)
			value = tau::trim(ctn_holds_at<node>(c, *it - 1) ? tau::_T() : tau::_F());
		const tref before = tau::reget(rewriter::replace<node>(fm, earlier));
		const auto there = pwr_lookbacks<node>(before);
		const size_t count = opened.size();
		for (tref v : reads)
			if (std::ranges::find(there, v) == there.end()) opened.insert(v);
		if (opened.size() == count) continue;
		reads = there;
		for (const auto& [c, _] : all)
			if (ctn_holds_at<node>(c, *it - 1) != ctn_holds_at<node>(c, *it))
				over.erase(c);
	}
	if (over.empty()) return fm;
	if (over.size() == all.size() && !tau::get(now).find_top(is<node, tau::constraint>))
		return now;
	// A stage whose end is still to come keeps its beginning. An
	// expired bounded stage cannot become a new first stage either.
	trefs given, parts;
	gather_top_conjuncts<node>(fm, given);
	parts = given;
	bool changed = false;
	for (tref& p : parts) {
		const tref left = tau::reget(rewriter::replace<node>(p, all));
		if (tau::subtree_equals(left, p)
			|| tau::get(left).find_top(is<node, tau::constraint>)
			|| !pwr_lookbacks<node>(left).empty()) continue;
		changed = true;
		if (tau::get(left).equals_T() && tau::get(p).find_top([&](tref x) {
			return is<node, tau::constraint>(x) && over.contains(x)
				&& ctn_holds_at<node>(x, 0) != ctn_holds_at<node>(x, start);
		}))
			p = tau::_T();
		else p = decide(p);
	}
	if (!changed) return fm;

	// A statement with its clocks can ask something else of an earlier step than from now
	// on. One that shares a stream with it and was not asked that step stays as it was, or
	// the two have no program together from step 0 on.
	std::map<tref, std::map<int_t, tref>> said;
	auto asked = [&](tref f, int_t step) {
		auto& at = said[f];
		if (at.empty()) for (int_t cut : constraint_stretches<node>({ f }, 0))
			at.emplace(cut, nullptr);
		auto& [from, there] = *std::prev(at.upper_bound(step));
		if (!there) there = tau::reget(constraints_at<node>(f, from));
		return there;
	};
	auto streams = [](tref f) {
		std::set<std::string> names;
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			names.insert(get_var_name<node>(v));
		return names;
	};
	std::map<int_t, std::set<std::string>> other;
	auto note = [&](tref p) {
		for (int_t c : cuts) if (c && c <= start) {
			const tref there = asked(p, c - 1);
			if (!tau::get(there).equals_T()
				&& !tau::subtree_equals(there, asked(p, start)))
					other[c - 1].merge(streams(p));
		}
	};
	for (tref p : parts) note(p);
	for (bool more = !other.empty(); more;) {
		more = false;
		for (size_t i = 0; i < parts.size(); ++i) {
			tref& p = parts[i];
			if (p == given[i] || tau::get(p).equals_T()) continue;
			const auto mine = streams(p);
			if (std::ranges::none_of(other, [&](const auto& x) {
				return !tau::subtree_equals(asked(given[i], x.first), asked(p, x.first))
					&& std::ranges::any_of(mine, [&](const auto& name) {
						return x.second.contains(name); });
			})) continue;
			note(p = given[i]);
			more = true;
		}
	}
	return build_wff_and<node>(parts);
}

/**
 * @brief @p clause with its always statements as they are asked from @p start on
 * (pwr_asked_from). A rule for one step so leaves the specification once the step
 * is over: `[t = 3] -> o1[t] = 1` is T from step 4 on.
 * @tparam node Tree node type.
 * @param clause A formula whose always statements nest no temporal operator.
 * @param start The step from which on the statements are asked.
 * @return The formula, @p clause itself when no comparison is over.
 */
template <NodeType node>
tref pwr_without_past_constraints(tref clause, int_t start) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref aw : tau::get(clause).select_top(is_child<node, tau::wff_always>)) {
		const tref body = tau::trim2(aw);
		if (tref now = pwr_asked_from<node>(body, start); now != body)
			values[aw] = tau::build_wff_always(now);
	}
	return values.empty() ? clause
		: tau::reget(rewriter::replace<node>(clause, values));
}

/**
 * @brief Whether @p body reads every stream at its own step only: no
 * lookback, no fixed position and no time constraint. Such a body has a
 * solution at a step exactly when `ex o. body` holds for the inputs of the
 * step, whatever was played before, so a run plays it where
 * pwr_exists_current_outputs holds.
 * @tparam node Tree node type.
 * @param body A non-temporal formula, an always body.
 * @return True when @p body reads its own step only.
 */
template <NodeType node>
bool pwr_reads_its_step_only(tref body) {
	using tau = tree<node>;
	for (tref v : tau::get(body).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v) || steps_ahead<node>(v) != 0)
			return false;
	return tau::get(body).find_top(is<node, tau::constraint>) == nullptr;
}

/**
 * @brief The time variable of a read of the stream of @p v at its own step in
 * @p body, else of any relative read there.
 *
 * Io variables are compared as whole trees, and one built with a typed time
 * variable would be another output than the `o1[t]` @p body reads elsewhere
 * (delay_part).
 * @tparam node Tree node type.
 * @param body A non-temporal formula, an always body.
 * @param v A read of a stream at a fixed step.
 * @return The time variable, an untyped `t` when @p body has no relative read.
 */
template <NodeType node>
tref pwr_time_of(tref body, tref v) {
	using tau = tree<node>;
	tref any = nullptr;
	for (tref x : tau::get(body).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(x)) continue;
		tref tv = time_of_read<node>(x);
		if (get_var_name<node>(x) == get_var_name<node>(v)) return tv;
		if (!any) any = tv;
	}
	return any ? any : build_variable<node>("t", untyped_type_id<node>());
}

// A statement about fixed steps alone is asked at the last of them.
// Only a one-step stretch (asked_from) may also have relative reads.
template <NodeType node>
struct fixed_step_clause {
	using tau = tree<node>;
	tref clause;
	trefs reads;
	int_t last = -1;
	bool moves = false;

	explicit fixed_step_clause(tref c, bool allow_relative = false)
		: clause(c), reads(tau::get(c).select_top(is_child<node, tau::io_var>))
	{
		for (tref v : reads)
			if (is_io_initial<node>(v))
				last = std::max(last, get_io_time_point<node>(v));
			else {
				moves = true;
				if (!allow_relative) break;
			}
	}

	tref read_from_step(int_t step, const auto& read) const {
		subtree_map<node, tref> back;
		for (tref v : reads) if (!moves || is_io_initial<node>(v))
			if (tref x = read(v, int64_t{ step } - get_io_time_point<node>(v)))
				back.emplace(v, x);
		return rewriter::replace<node>(clause, back);
	}

	// Pointwise revision keeps earlier fixed reads. A rule reads them
	// back on its own clock, and a played formula uses one time variable.
	enum class form { pointwise, rule, lookback };
	tref guarded(tref clock, form how) const {
		tref asked = read_from_step(last, [&](tref v, int64_t back) -> tref {
			if (back && how == form::pointwise) return nullptr;
			tref t = how == form::lookback ? clock : pwr_time_of<node>(clock, v);
			return io_var_read_at<node>(v, step_after<node>(t, static_cast<int_t>(-back)));
		});
		tref time = tau::get(tau::ctnvar, how == form::lookback
			? get_var_name<node>(clock) : relative_time_variable<node>(
				how == form::rule ? clock : asked));
		tref n = tau::get_num(static_cast<uint64_t>(last));
		return build_wff_or<node>(how == form::rule
			? build_wff_neg<node>(tau::build_wff_ctn_eq(time, n))
			: tau::build_wff_ctn_neq(time, n), asked);
	}
};

/**
 * @brief @p body with each conjunct that reads streams at fixed steps only
 * asked at the last step it names: `o1[3] = 0` as `[t != 3] || o1[t] = 0`.
 *
 * Such a conjunct says the same at every step, so under `always` this is the
 * same statement. A revision asks at each step whether the outputs of the step
 * can keep the body: as written, the conjunct is no matter of any step's
 * outputs, and a run that breaks it at step 3 would be let off the whole body
 * at the steps before.
 * @tparam node Tree node type.
 * @param body A non-temporal formula, an always body.
 * @param start_time The first step the body is asked at; a conjunct whose
 * steps are all before it stays as written.
 * @param beside For revision by rule, the rules whose clock to use.
 * With that clock o1[7] = o2[6] reads o1[t] = o2[t-1] at step 7.
 * Otherwise only o1[7] becomes relative, leaving o2[6] fixed.
 * @return The body, or @p body itself when it has no such conjunct.
 */
template <NodeType node>
tref pwr_fixed_at_their_step(tref body, const int_t start_time, tref beside = nullptr) {
	using tau = tree<node>;
	using form = typename fixed_step_clause<node>::form;
	trefs conjuncts;
	if (beside) conjuncts = get_cnf_wff_clauses<node>(body);
	else gather_top_conjuncts<node>(body, conjuncts);
	bool changed = false;
	for (tref& c : conjuncts) {
		auto constrained = [c] { return tau::get(c).find_top(is<node, tau::constraint>); };
		if (!beside && constrained()) continue;
		fixed_step_clause<node> fact(c);
		if (fact.moves || fact.last < start_time || (beside && constrained()))
			continue;
		c = beside ? fact.guarded(beside, form::rule)
			: fact.guarded(body, form::pointwise);
		changed = true;
	}
	return changed ? build_wff_and<node>(conjuncts) : body;
}

/**
 * @brief The running always body @p written, free at the steps where the update
 * body @p update refutes it by naming them.
 *
 * An update names steps by a fixed position (`o1[0] = 0`) or by a time
 * constraint (`[t < 3] -> o1[t] = 0`). The pointwise revision operator
 * `update && ((ex o. body && update) -> body)`, o the outputs of the step,
 * gives way there and keeps the body at every other step. `ex o.` over the
 * relative outputs `o[t]` does not see that a fixed position is one of them
 * at its own step, and `always (body && update)` holds nowhere when one
 * step refutes it. Nor does it where the body names the step, as one an earlier
 * update asked for: `o1[3] = 1` can hold with an update that no other step of
 * the body holds with. So the steps from @p start_time on are cut where the
 * update or the body names one:
 * - at a step the update reads as a fixed position, `ex o.` is read with both
 *   bodies at that step, and the body is asked there where it holds. The later steps
 *   the update names are not played yet: their outputs are still to be
 *   chosen, each after the inputs of its step (`o1[2] = o1[1]` refutes no value
 *   of o1[1]);
 * - between two cuts the constraints are T or F, and the body is dropped
 *   there when it has no solution with the update. A conflict that depends
 *   on more than the step is left to the caller.
 * Where neither names a step from @p start_time on, the body stays as it is.
 * @tparam node Tree node type.
 * @param written A non-temporal formula, the running always body.
 * @param update A non-temporal formula, the always body of the update, with
 * its steps on the clock of @p written.
 * @param start_time The first step the update holds at.
 * @return @p written, or `body || c` with c the steps where it is not asked and
 * body what pwr_fixed_at_their_step gives; an error when a normalization fails.
 */
template <NodeType node>
result<tref> pwr_free_where_named(tref written, tref update,
	const int_t start_time)
{
	using tau = tree<node>;
	namespace et = early_time_detail;
	result<tref> r;
	const tref body = pwr_fixed_at_their_step<node>(written, start_time);
	std::set<int_t> points, cuts;
	auto cut = [&](size_t step) {
		if (step <= static_cast<size_t>(
			std::numeric_limits<int_t>::max() - 1)
			&& static_cast<int_t>(step) > start_time)
				cuts.insert(static_cast<int_t>(step));
	};
	auto cut_at_constraints = [&](tref fm) {
		for (tref c : tau::get(fm).select_top(is<node, tau::constraint>))
			for (const auto& [lo, hi] : et::constraint_steps<node>(c).iv) {
				cut(lo);
				if (hi != early_time_never) cut(hi + 1);
			}
	};
	for (tref v : tau::get(update).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v)
			&& get_io_time_point<node>(v) >= start_time)
				points.insert(get_io_time_point<node>(v));
	cut_at_constraints(update);
	cut_at_constraints(body);
	if (points.empty() && cuts.empty()) return r.with_value(written);
	for (int_t p : points) cut(static_cast<size_t>(p)),
		cut(static_cast<size_t>(p) + 1);
	cuts.insert(start_time);

	tref tv = tau::get(tau::ctnvar, relative_time_variable<node>(
		build_wff_and<node>(body, update)));
	auto num = [](int_t k) {
		return tau::get_num(static_cast<uint64_t>(k)); };
	tref freed = nullptr;
	for (auto it = cuts.begin(); it != cuts.end(); ++it) {
		const int_t at = *it;
		const auto next = std::next(it);
		const bool last = next == cuts.end();
		tref where, holds, psi;
		// ex o. fm, o the outputs at step `at` a formula of fixed steps
		// reads, after `all i. ex o.` of each later step it names
		auto some_outputs_at = [&](tref fm) {
			std::map<int_t, std::pair<trefs, trefs>, std::greater<>> later;
			for (tref v : tau::get(fm).select_top(
				is_child<node, tau::io_var>))
			{
				if (!is_io_initial<node>(v)
					|| get_io_time_point<node>(v) < at) continue;
				auto& [outs, ins] = later[get_io_time_point<node>(v)];
				trefs& vs = tau::get(v).is_output_variable() ? outs : ins;
				if (std::find(vs.begin(), vs.end(), v) == vs.end())
					vs.push_back(v);
			}
			for (const auto& [step, vars] : later) {
				const auto& [outs, ins] = vars;
				if (!outs.empty()) fm = tau::build_wff_ex_many(outs, fm);
				if (step > at && !ins.empty())
					fm = tau::build_wff_all_many(ins, fm);
			}
			return fm;
		};
		if (points.contains(at)) {
			// both bodies at the step the update names
			const auto both = zero_at<node>(
				build_wff_and<node>(body, update), at);
			const auto own = zero_at<node>(update, at);
			// a read before step 0: the step is left to the revision
			if (both.kind == zero_value::open_v
				|| own.kind == zero_value::open_v
				|| own.kind == zero_value::f_v) continue;
			psi = own.kind == zero_value::t_v ? tau::_T() : own.fm;
			holds = both.kind == zero_value::t_v ? tau::_T()
				: both.kind == zero_value::f_v ? tau::_F() : both.fm;
			holds = some_outputs_at(holds);
			where = tau::build_wff_ctn_eq(tv, num(at));
		} else {
			auto here = [&](tref fm) {
				const tref x = constraints_at<node>(fm, at);
				return x == fm ? fm : tau::reget(x);
			};
			psi = here(update);
			TAU_TRY(holds, pwr_exists_current_outputs<node>(
				build_wff_and<node>(here(body), psi)));
			where = last ? tau::build_wff_ctn_gteq(tv, num(at))
				: *next == at + 1 ? tau::build_wff_ctn_eq(tv, num(at))
				: build_wff_and<node>(tau::build_wff_ctn_gteq(tv, num(at)),
					tau::build_wff_ctn_lt(tv, num(*next)));
		}
		TAU_TRY(holds, normalize_non_temp<node>(holds));
		if (tau::get(holds).equals_T()) continue;
		// what the update itself does not already ask at the step
		TAU_TRY(tref refuted, normalize_non_temp<node>(
			build_wff_and<node>(build_wff_neg<node>(holds), psi)));
		if (tau::get(refuted).equals_F()) continue;
		// between the named steps a conflict the inputs decide is left to
		// the operator, which asks at each step
		if (!points.contains(at)) {
			TAU_TRY(tref some, normalize_non_temp<node>(
				build_wff_and<node>(holds, psi)));
			if (!tau::get(some).equals_F()) continue;
		} else if (!tau::get(holds).equals_F())
			where = build_wff_and<node>(where,
				build_wff_neg<node>(holds));
		freed = freed ? build_wff_or<node>(freed, where) : where;
	}
	return r.with_value(freed ? build_wff_or<node>(body, freed) : written);
}

/**
 * @brief Semantic per-step formula:
 * ((exists o. alpha && beta) -> alpha) && beta.
 *
 * This is the pointwise revision operator (TABA, "Pointwise Revision")
 * on one step: alpha * beta = beta && ((ex o. alpha && beta) -> alpha).
 * The existential quantifies the outputs of the step alpha&&beta reads
 * (pwr_step_outputs: no lookback, no fixed position) and is normalized, so
 * a compatibility the outputs decide alone folds to T or F instead of
 * staying a quantifier in the revised specification.
 * @tparam node Tree node type.
 * @param alpha Spec side, a non-temporal formula.
 * @param beta Update side, a non-temporal formula.
 * @return The revised step formula; an error when the normalization of the
 * existential fails.
 */

template <NodeType node>
result<tref> semantic_revise_atoms(tref alpha, tref beta) {
	result<tref> r;
	// Build α ∧ β
	tref alpha_and_beta = build_wff_and<node>(alpha, beta);
	// ∃o. (α ∧ β), o the outputs of the step
	TAU_TRY(tref compat,
		pwr_exists_current_outputs<node>(alpha_and_beta));
	// (∃o. α∧β) → α    ≡    ¬(∃o. α∧β) ∨ α
	tref impl = build_wff_or<node>(
		build_wff_neg<node>(compat), alpha);
	// ((∃o. α∧β) → α) ∧ β
	return r.with_value(build_wff_and<node>(impl, beta));
}

// A clock guard around independent clauses does not join their outputs.
template <NodeType node>
trefs pwr_guarded_clauses(tref body) {
	trefs out;
	for (tref c : get_cnf_wff_clauses<node>(body))
		for (tref guarded : clauses_behind_guard<node>(c)) out.push_back(guarded);
	return out;
}

/**
 * @brief @p operate applied to each group of clauses that share an output or a
 * constant (parts_by_outputs) of the bodies @p written and @p update together.
 *
 * On the whole bodies a clause that has no answer beside the update would let
 * the run off the clauses about other outputs at that step too, although each
 * group has its own outputs to answer with.
 * @tparam node Tree node type.
 * @param written The running body, non-temporal.
 * @param update The update body, non-temporal.
 * @param operate Gives the body for the clauses of a group in @p written and
 * those in @p update, both present.
 * @return The conjunction over the groups, one of a single body as it is; an
 * error of @p operate.
 */
template <NodeType node, typename F>
result<tref> pwr_by_groups(tref written, tref update, F&& operate) {
	using tau = tree<node>;
	result<tref> r;
	auto holds = [](const trefs& cs, tref c) {
		return std::ranges::any_of(cs, [c](tref x) {
			return tau::subtree_equals(x, c); });
	};
	const auto of_written = pwr_guarded_clauses<node>(written);
	const auto of_update = pwr_guarded_clauses<node>(update);
	trefs clauses = of_written;
	for (tref c : of_update)
		if (!holds(of_written, c)) clauses.push_back(c);
	const auto groups = parts_by_outputs<node>(clauses);
	if (groups.size() < 2) {
		TAU_TRY(tref whole, operate(written, update));
		return r.with_value(whole);
	}
	trefs revised;
	for (const trefs& group : groups) {
		trefs phi, psi;
		for (tref c : group) {
			if (holds(of_written, c)) phi.push_back(c);
			if (holds(of_update, c)) psi.push_back(c);
		}
		if (phi.empty() || psi.empty()) {
			revised.push_back(build_wff_and<node>(group));
			continue;
		}
		TAU_TRY(tref one, operate(build_wff_and<node>(phi),
			build_wff_and<node>(psi)));
		revised.push_back(one);
	}
	return r.with_value(build_wff_and<node>(revised));
}

/**
 * @brief The operator (semantic_revise_atoms) at every step for the always body
 * @p written of a running specification and the body @p update, by groups of
 * outputs (pwr_by_groups).
 * @tparam node Tree node type.
 * @param written The running body, non-temporal.
 * @param update The update body, non-temporal.
 * @param start_time The step the revision takes effect at.
 * @return The revised body; an error when a normalization fails.
 */
template <NodeType node>
result<tref> pwr_revise_bodies(tref written, tref update,
	const int_t start_time)
{
	return pwr_by_groups<node>(written, update,
		[start_time](tref phi, tref psi) -> result<tref> {
			result<tref> r;
			TAU_TRY(tref body, pwr_free_where_named<node>(phi, psi,
				start_time));
			TAU_TRY(tref chi, semantic_revise_atoms<node>(
				pwr_fixed_at_their_step<node>(body, start_time), psi));
			return r.with_value(chi);
		});
}

/**
 * @brief Per-revision satisfiability memo.
 *
 * One revision asks is_tau_formula_sat for the same (formula, start_time)
 * several times: the trees are hash-consed, so Step 1's `spec ∧ update`,
 * Step 2's `clause ∧ update` on a single-clause spec and revise()'s
 * early-exit conjunction are one identical tref — and each repeat is a
 * fresh ltlsynt subprocess on temporal content. The memo answers repeats
 * within one revision in every build; the cross-revision TAU_CACHE memo
 * inside is_tau_formula_sat itself only exists where TAU_CACHE is on (not
 * in Debug or Coverage builds), so this one is load-bearing there. Keyed
 * by tref identity (hash-consing makes that structural identity) and the start
 * time; transient, so no GC integration is needed.
 */
using pwr_sat_memo = std::map<std::pair<tref, int_t>, bool>;

/**
 * @brief Memoised `is_tau_formula_sat` for one revision.
 *
 * A memo hit answers with the memoised verdict and an empty report, which is
 * what the ltlsynt call count measures. A solver failure is an error in the
 * result and is not memoised.
 * @tparam node Tree node type.
 * @param fm Formula to decide.
 * @param start_time Start time passed through to `is_tau_formula_sat`.
 * @param memo Memo to consult and fill; a null pointer disables memoisation.
 * @return The (possibly cached) satisfiability verdict, with
 * `is_tau_formula_sat`'s report merged on a computed verdict.
 */
template <NodeType node>
result<bool> pwr_memo_sat(tref fm, const int_t start_time, pwr_sat_memo* memo) {
	auto compute = [&]() -> result<bool> {
		result<bool> r;
		TAU_TRY(bool sat, is_tau_formula_sat<node>(fm, start_time));
		return r.with_value(sat);
	};
	if (!memo) return compute();
	const std::pair key(fm, start_time);
	if (auto it = memo->find(key); it != memo->end()) {
		result<bool> r;
		return r.with_value(it->second);
	}
	auto sat_r = compute();
	if (!sat_r.has_value()) return sat_r;
	(*memo)[key] = sat_r.value();
	return sat_r;
}

/**
 * @brief Core recursive revision: revise(phi, psi, psi_f).
 *
 * φ   = spec subtree
 * ψ   = aligned update subtree
 * ψ_f = full update formula (for REAL checks)
 *
 * Returns phi unchanged when REAL(phi && psi_f) holds; otherwise dispatches
 * on the operator kinds of phi and psi,
 * falling back to psi on an operator mismatch.
 * @tparam node Tree node type.
 * @param phi Spec subtree.
 * @param psi Aligned update subtree.
 * @param psi_f Full update formula.
 * @param start_time Start time for the satisfiability checks.
 * @param memo Optional per-revision memo (see `pwr_sat_memo`).
 * @return The revised subtree, with the satisfiability queries' reports;
 * an error when one of those checks fails.
 */

template <NodeType node>
result<tref> revise(tref phi, tref psi, tref psi_f, const int_t start_time,
	pwr_sat_memo* memo = nullptr)
{
	using tau = tree<node>;
	result<tref> r;

	// A candidate keeps the running side only if it holds with the full update.
	auto admitted = [&](tref candidate) {
		return pwr_memo_sat<node>(build_wff_and<node>(candidate, psi_f),
			start_time, memo);
	};
	TAU_TRY(const bool real, admitted(phi));
	if (real) return r.with_value(phi);

	using op = temporal_op;
	const auto old = get_temporal_op<node>(phi), by = get_temporal_op<node>(psi);
	const bool step = old == op::NONE && is_non_temporal_fm<node>(phi);
	const bool update_step = by == op::NONE
		&& (step || is_binary_temporal(old) || old == op::ALWAYS)
		&& is_non_temporal_fm<node>(psi);
	if (step && update_step) {
		TAU_TRY(tref revised, semantic_revise_atoms<node>(phi, psi));
		return r.with_value(revised);
	}

	auto inner = [](tref fm) { return tau::get(fm)[0].first(); };
	auto unary = [](op kind, tref body) {
		return kind == op::ALWAYS ? tau::build_wff_always(body)
			: build_wff_sometimes<node>(body);
	};
	auto revise_pair = [&](tref a, tref b) {
		return revise<node>(a, b, psi_f, start_time, memo);
	};
	if (old == by && (old == op::ALWAYS || old == op::SOMETIMES)) {
		TAU_TRY(tref body, revise_pair(inner(phi), inner(psi)));
		return r.with_value(unary(old, body));
	}
	if (old == by && is_binary_temporal(old)) {
		const auto a = decompose_roles<node>(phi), b = decompose_roles<node>(psi);
		TAU_TRY(tref inv, revise_pair(a.invariant, b.invariant));
		tref candidate = rebuild_from_roles<node>(old, inv, a.commitment);
		TAU_TRY(const bool keep, admitted(candidate));
		return r.with_value(keep ? candidate
			: rebuild_from_roles<node>(old, inv, b.commitment));
	}

	// A step formula can fill both roles of a non-strict operator.
	if (step && is_binary_temporal(by)) {
		TAU_TRY(tref out, revise_pair(rebuild_from_roles<node>(by, phi, phi), psi));
		return r.with_value(out);
	}
	if (update_step && is_binary_temporal(old)) {
		TAU_TRY(tref out, revise_pair(phi, rebuild_from_roles<node>(old, psi, psi)));
		return r.with_value(out);
	}

	// G revises the invariant of R/T, F the commitment of U/W.
	// Keep the other role unconditionally only when the update supplied it.
	const bool running_binary = is_binary_temporal(old);
	const op binary = running_binary ? old : by, single = running_binary ? by : old;
	const bool invariant = single == op::ALWAYS && (binary == op::R || binary == op::T);
	if (invariant || (single == op::SOMETIMES && (binary == op::U || binary == op::W))) {
		auto roles = decompose_roles<node>(running_binary ? phi : psi);
		tref& side = invariant ? roles.invariant : roles.commitment;
		TAU_TRY(side, running_binary ? revise_pair(side, inner(psi))
			: revise_pair(inner(phi), side));
		tref candidate = rebuild_from_roles<node>(binary, roles.invariant, roles.commitment);
		if (!running_binary) return r.with_value(candidate);
		TAU_TRY(const bool keep, admitted(candidate));
		return r.with_value(keep ? candidate : unary(single, side));
	}

	// A fixed-step update can free an invariant just at the steps it reads.
	if (old == op::ALWAYS && update_step) {
		std::set<int_t> pinned;
		if (pinned_steps<node>(psi, pinned)) {
			tref inner_phi = tau::get(phi)[0].first();
			const std::string tv = relative_time_variable<node>(inner_phi);
			tref freed = inner_phi;
			for (int_t k : pinned)
				freed = build_wff_or<node>(freed,
					tau::build_wff_ctn_eq(
						tau::get(tau::ctnvar, tv),
						tau::get_num(static_cast<uint64_t>(k))));
			tref candidate = tau::build_wff_always(freed);
			TAU_TRY(const bool keep, admitted(candidate));
			if (keep) return r.with_value(candidate);
		}
	}

	return r.with_value(psi);
}

/**
 * @brief And-distribution: distribute && into invariant slots.
 *
 *   (a∧b) U c → (a U c) ∧ (b U c)
 *   a R (b∧c) → (a R b) ∧ (a R c)
 *
 * Also splits `G(a&&b)` into `G(a) && G(b)` and recurses through a top-level
 * conjunction; the input is returned unchanged (same tref) when nothing
 * distributes.
 * @tparam node Tree node type.
 * @param fm Formula to distribute.
 * @return The distributed formula, or @p fm itself when unchanged.
 */

template <NodeType node>
tref and_distribute(tref fm) {
	using tau = tree<node>;
	const auto op = get_temporal_op<node>(fm);
	const bool plain = op == temporal_op::NONE;
	const bool always = op == temporal_op::ALWAYS;
	tref invariant = fm, commitment = nullptr;
	if (always) invariant = tau::get(fm)[0].first();
	else if (!plain) {
		if (!is_binary_temporal(op)) return fm;
		const auto roles = decompose_roles<node>(fm);
		invariant = roles.invariant;
		commitment = roles.commitment;
	}
	const auto& t = tau::get(invariant);
	if (!t.has_child() || t[0].value.nt != tau::wff_and) return fm;
	trefs parts;
	gather_top_conjuncts<node>(invariant, parts);
	if (parts.size() < 2) return fm;

	// Keep the original grouping of a conjunction if nothing inside changed.
	bool changed = !plain;
	tref out = nullptr;
	for (tref part : parts) {
		tref next = plain ? and_distribute<node>(part)
			: always ? tau::build_wff_always(part)
			: and_distribute<node>(rebuild_from_roles<node>(op, part, commitment));
		changed |= next != part;
		out = out ? build_wff_and<node>(out, next) : next;
	}
	return changed ? out : fm;
}

/**
 * @brief Top-level pointwise revision: spec * update.
 *
 * Steps 0-5 of the pointwise revision algorithm.
 *
 * Both inputs must already be normalized (the interpreter does this before
 * calling). A T side returns the other; a satisfiable `spec && update` is
 * returned as is; otherwise the result is the verified assembly of the
 * revised clauses and `update`. When that assembly is not satisfiable, the
 * clauses join `update` one at a time, the ones `update` left untouched
 * first, each one only when the assembly stays satisfiable.
 * @tparam node Tree node type.
 * @param spec Current (normalized) specification.
 * @param update Normalized update formula.
 * @param start_time Start time for the satisfiability checks.
 * @return The revised specification, with the satisfiability queries'
 * reports (they carry the ltlsynt call count); an error when a check
 * fails.
 */

template <NodeType node>
result<tref> pointwise_revision_temporal(
	tref spec, tref update, const int_t start_time)
{
	using tau = tree<node>;
	result<tref> r;

	// Trivial cases
	if (tau::get(update).equals_T()) return r.with_value(spec);
	if (tau::get(spec).equals_T())   return r.with_value(update);

	// One memo for the whole revision: Step 1/Step 2/early-exit
	// conjunctions are often the same hash-consed tref, and each repeat
	// would otherwise run ltlsynt again.
	pwr_sat_memo memo;

	// Split temporal invariants, but revise all the step rules together.
	// Two clauses admitted separately need not be possible at the same step.
	auto step_rule = [](tref c) {
		return get_temporal_op<node>(c) == temporal_op::ALWAYS
			&& is_non_temporal_fm<node>(tau::get(c)[0].first());
	};
	auto clauses = [&](tref fm) {
		trefs all, bodies, rest;
		gather_top_conjuncts<node>(fm, all);
		for (tref c : all) {
			if (step_rule(c)) bodies.push_back(tau::get(c)[0].first());
			else rest.push_back(c);
		}
		if (bodies.size() < 2) return all;
		rest.insert(rest.begin(), tau::build_wff_always(build_wff_and<node>(bodies)));
		return rest;
	};
	tref spec_d = and_distribute<node>(spec);
	tref update_d = and_distribute<node>(update);
	const trefs spec_clauses = clauses(spec_d), update_clauses = clauses(update_d);
	tref update_always = nullptr;
	for (tref c : update_clauses) if (step_rule(c)) update_always = c;

	// Step 1: Global vacuity. The update repeats the clauses it shares
	// with the spec (a replayed spec): each is kept once.
	tref global_conj = drop_repeated_conjuncts<node>(
		build_wff_and<node>(spec, update));
	TAU_TRY(bool globally_real,
		pwr_memo_sat<node>(global_conj, start_time, &memo));
	if (globally_real) return r.with_value(global_conj);

	struct clause { tref fm; bool untouched; };
	std::vector<clause> revised;
	revised.reserve(spec_clauses.size());
	for (tref sc : spec_clauses) {
		if (update_always && step_rule(sc)) {
			tref u_body = tau::get(update_always)[0].first();
			TAU_TRY(tref chi, pwr_revise_bodies<node>(
				tau::get(sc)[0].first(), u_body, start_time));
			revised.push_back({ tau::build_wff_always(chi), false });
			continue;
		}
		// Step 2: Per-clause vacuity
		tref clause_conj = build_wff_and<node>(sc, update);
		TAU_TRY(bool clause_real,
			pwr_memo_sat<node>(clause_conj, start_time, &memo));
		if (clause_real) {
			revised.push_back({ sc, true });
			continue;
		}

		// Prefer a clause with the same outer operator, else the first.
		if (update_clauses.empty()) continue;
		tref best = update_clauses.front();
		const auto op = get_temporal_op<node>(sc);
		if (op != temporal_op::NONE)
			for (tref uc : update_clauses) if (get_temporal_op<node>(uc) == op) {
				best = uc;
				break;
			}
		TAU_TRY(tref changed, revise<node>(sc, best, update, start_time, &memo));
		revised.push_back({ changed, false });
	}

	tref assembly = update;
	for (const clause& c : revised) assembly = build_wff_and<node>(assembly, c.fm);
	assembly = drop_repeated_conjuncts<node>(assembly);

	TAU_TRY(bool assembly_real,
		pwr_memo_sat<node>(assembly, start_time, &memo));
	if (assembly_real) return r.with_value(assembly);

	// Fallback: the clauses that conflict together are not all dropped
	// with them; an untouched clause goes first, as the update admits it
	// alone. With no clause admitted the result is the update.
	tref kept = update;
	for (bool first_pass : { true, false })
		for (const clause& c : revised) {
			if (c.untouched != first_pass) continue;
			tref candidate = drop_repeated_conjuncts<node>(
				build_wff_and<node>(kept, c.fm));
			TAU_TRY(bool candidate_real,
				pwr_memo_sat<node>(candidate, start_time, &memo));
			if (candidate_real) kept = candidate;
		}
	return r.with_value(kept);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__POINTWISE_REVISION_H__
