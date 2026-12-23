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

/**
 * @brief The name of the time variable of the first relative stream read
 * in @p fm, `t` when it reads fixed steps only.
 * @tparam node Tree node type.
 * @param fm Formula to inspect.
 * @return The time variable name.
 */
template <NodeType node>
std::string relative_time_var(tref fm) {
	using tau = tree<node>;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const auto& off = tau::get(tau::get(v).child(0))[1][0];
		const bool shifted = off.is(tau::shift) || off.is(tau::fwd_shift);
		return get_var_name<node>(shifted ? off.first() : off.get());
	}
	return "t";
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
	// Only valid for binary temporal operators (U/R/W/S/T).
	// G, sometimes are unary — do not call this on them.
	if (op == temporal_op::ALWAYS || op == temporal_op::SOMETIMES
	    || op == temporal_op::NONE)
		return { nullptr, nullptr };
	tref lhs = tau::get(fm)[0].first();
	tref rhs = tau::get(fm)[0].child(1);
	switch (op) {
		case temporal_op::U:
		case temporal_op::W:
		case temporal_op::S:
			return { lhs, rhs };
		case temporal_op::R:
		case temporal_op::T:
			return { rhs, lhs };
		default:
			return { nullptr, nullptr };
	}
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
	using tau = tree<node>;
	// Explicit stack instead of recursion: a long flat conjunction nests one
	// wff_and per conjunct, so a recursive walk would overflow the call
	// stack.  Children are pushed last-first to keep left-to-right order.
	std::vector<tref> todo{ fm };
	while (!todo.empty()) {
		tref cur = todo.back();
		todo.pop_back();
		if (!cur) continue;
		const auto& t = tau::get(cur);
		if (t.has_child() && t[0].value.nt == tau::wff_and) {
			const auto& op = t[0];
			for (size_t i = op.children_size(); i-- > 0; )
				todo.push_back(op.child(i));
		} else out.push_back(cur);
	}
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
 * @brief The answer to @p question, or nothing where it took the time the options
 * give a solver. A step asks it only to prepare for later ones and goes on without
 * it, so the time it ran out of is not that of the step.
 */
template <NodeType node, typename F>
auto pwr_within_budget(F&& question)
	-> std::optional<std::decay_t<decltype(question())>>
{
	std::optional<std::decay_t<decltype(question())>> answer;
	far_attempt_budget budget;
	answer.emplace(question());
	if (!budget.ran_out()) {
		budget.keep_pending();
		return answer;
	}
	budget.drop_budget();
	budget.drop_pending();
	// what the question cached may hold a missing answer
	tree<node>::clear_caches();
	answer.reset();
	return answer;
}

/// @brief The variables that stand for the values of later steps in what a rule
/// asks before they are played (pwr_rules_asked_later): one for each stream and
/// each number of steps after t.
using pwr_later_values = std::map<std::pair<std::string, int_t>, tref>;

/// @brief How many steps after t the relative read @p v is, below 0 for a
/// lookback.
template <NodeType node>
int_t pwr_steps_after_now(tref v) {
	using tau = tree<node>;
	return tau::get(io_var_node<node>(v))[1][0].is(tau::shift)
		? -get_io_shift<node>(v) : forward_offset<node>(v);
}

/**
 * @brief The formula @p f, without temporal operators, as it reads @p later
 * steps after t, each value it then reads after t as a variable of @p values.
 *
 * A time constraint is moved along. One that counts from a step before
 * @p later has one value from step 0 of t on, which is written.
 * @tparam node Tree node type.
 * @param f A formula without reads ahead; its reads of fixed steps stay.
 * @param later The number of steps, at least 1.
 * @param values The variables so far; new ones are added.
 * @return The formula.
 */
template <NodeType node>
tref pwr_read_later(tref f, int_t later, pwr_later_values& values) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		const int_t at = later + pwr_steps_after_now<node>(v);
		if (at > 0) {
			const std::string& name = get_var_name<node>(v);
			// no stream can be typed with a `+` in its name
			auto [it, fresh] = values.try_emplace({ name, at });
			if (fresh) it->second = tau::build_variable(
				name + "+" + std::to_string(at),
				tau::get(v).get_ba_type());
			m[v] = it->second;
			continue;
		}
		const auto& off = tau::get(io_var_node<node>(v))[1][0];
		tref tv = off.is(tau::shift) || off.is(tau::fwd_shift)
			? off.first() : off.get();
		m[v] = io_var_read_at<node>(v, at == 0 ? tv
			: tau::get(tau::shift, tv,
				tau::get_num(static_cast<size_t>(-at))));
	}
	for (tref w : tau::get(f).select_top(is_child<node, tau::constraint>)) {
		tref c = tau::get(w).first();
		const auto& op = tau::get(c)[0];
		trefs ch;
		bool passed = false;
		for (size_t i = 0; i < op.children_size(); ++i) {
			tref x = op.child(i);
			if (tau::get(x).is(tau::num)) {
				const int_t n = get_payload_int<node>(tau::get(x))
					- later;
				passed = passed || n < 0;
				x = tau::get_num(static_cast<size_t>(
					std::max(n, int_t{0})));
			}
			ch.push_back(x);
		}
		m[w] = !passed ? tau::get(tau::wff, tau::get(tau::constraint,
				tau::get(op.get_type(), ch)))
			: ctn_holds_at<node>(c, later) ? tau::_T() : tau::_F();
	}
	return m.empty() ? f : rewriter::replace<node>(f, m);
}

/// @brief The rules a specification or an update gave a run, as they were
/// written. The alternatives of a part hold them as the revisions left them: at
/// a step where a rule has no answer beside an update it is written as free
/// (pwr_free_where_named), so an alternative does not say any more what the rule
/// asks of the steps before (pwr_rules_asked_later).
struct pwr_written_rules {
	/// The conjuncts of the always statements.
	std::vector<htref> rules;
	/// The names of the outputs of the whole text, its goals included.
	std::set<std::string> outputs;
	/// The names of the outputs of what it says beside these rules and can say
	/// again at any step: a nested statement, not `o7[0] = 1` or a goal.
	std::set<std::string> others;
	/// Whether an update gave them.
	bool update = false;
	/// The number of the update that said them last, 0 for the first
	/// specification (output_rule::said_at).
	int_t said_at = 0;
	/// Whether they are one of several alternatives the run began with.
	bool one_of_several = false;
	/// The rules that share outputs as one form, as a step is asked that they
	/// go on (interpreter::whole_by_step_).
	struct whole {
		/// The executable form of these rules alone.
		htref form;
		/// What a step t is asked so that they hold from t + 1 on, then so
		/// that they do from t + 2 on, and so forth (pwr_go_on_after).
		std::vector<htref> go_on;
		/// The first and the last step the form is about.
		int_t from = 0;
		int_t to = std::numeric_limits<int_t>::max();
	};
	/// The forms by those outputs, from the step after the one they were made
	/// at on; made when an older text can first take a step from them.
	std::map<std::set<std::string>, std::vector<whole>> as_one;
};

/// @brief Puts @p text into @p written, the newest text first, after those that are
/// newer or as new.
inline void pwr_put_by_age(std::vector<pwr_written_rules>& written,
	pwr_written_rules text)
{
	const auto at = std::ranges::find_if(written, [&](const auto& w) {
		return w.said_at < text.said_at; });
	written.insert(at, std::move(text));
}

/// @brief What the rules of a run ask of the outputs of step t by their reads of
/// it at later steps (pwr_rules_asked_later).
struct pwr_later_rules {
	/// A rule as it is asked some steps after t, each value it then reads
	/// after t as a variable.
	struct rule {
		htref asked;
		/// The place of its text in the list: 0 for the newest.
		size_t age;
		/// Of the rules with one number there are values after t with
		/// which all of them hold, or not: they speak of the same ones.
		size_t group;
		/// The first and the last step it is asked at.
		int_t from = 0;
		int_t to = std::numeric_limits<int_t>::max();
		/// Where set, a stronger formula: a step is asked for the rule only
		/// if it has an answer to this one beside what it is asked for
		/// already. Without one the text is broken later whatever the step
		/// plays, and the rule would take it from older ones for nothing.
		htref where = nullptr;
		/// Whether it says what the text needs beside newer ones, in a part
		/// that goes by the age of the texts: asked after all rules.
		bool beside_newer = false;
	};
	/// The newer rules first, and of one text those asked nearer to t.
	std::vector<rule> rules;
	/// Per group, the variables for the values after t.
	std::vector<std::vector<htref>> values;
	/// Per group, the names of the outputs it reads at step t.
	std::vector<std::set<std::string>> outputs;
};

/**
 * @brief What the rules @p written, the newest text first, ask of the outputs of
 * step t by their reads of it at later steps.
 *
 * `i1[t-1] = 1 <-> (o1[t-1] = i2[t-1] && o2[t] = 0)` speaks of o1 at step t when it
 * is asked at t + 1. Once o1[t] is played the rule can only give way. That there
 * are later values with which it holds is known at step t: `i1[t] = 1 -> o1[t] =
 * i2[t]`. The rules that hold at the same steps and speak of the same later
 * values belong to its group: beside `o3[t] = 1`, `o3[t] = 1 -> o1[t-1] = i2[t-1]`
 * asks for o1[t] = i2[t], and alone it asks nothing, as o3 can be 0. A group that
 * asks nothing of step t is left out.
 * @tparam node Tree node type.
 * @param written The rules by the text that gave them, non-temporal formulas
 * that read nothing ahead.
 * @return The rules, each as it is asked at a later step, in the order in which
 * they are asked for.
 */
template <NodeType node>
result<pwr_later_rules> pwr_rules_asked_later(
	const std::vector<pwr_written_rules>& written)
{
	using tau = tree<node>;
	using read = std::pair<std::string, int_t>;
	// a rule, asked so many steps after t
	using asked_later = std::pair<size_t, int_t>;
	result<pwr_later_rules> r;
	struct rule {
		tref fm;
		size_t age;
		std::set<read> reads;
		// how far back it reads outputs
		std::set<int_t> outputs;
	};
	std::vector<rule> rules;
	// where each stream is read: the rule and the steps after t
	std::map<std::string, std::vector<asked_later>> readers;
	for (size_t age = 0; age < written.size(); ++age)
		for (const htref& h : written[age].rules) {
			rule q{ h->get(), age, {}, {} };
			for (tref v : tau::get(q.fm).select_top(
				is_child<node, tau::io_var>))
			{
				if (is_io_initial<node>(v)) continue;
				const int_t at = pwr_steps_after_now<node>(v);
				q.reads.emplace(get_var_name<node>(v), at);
				if (at < 0 && tau::get(v).is_output_variable())
					q.outputs.insert(-at);
			}
			for (const auto& [name, at] : q.reads)
				readers[name].emplace_back(rules.size(), at);
			rules.push_back(std::move(q));
		}

	// The groups: each is found from one rule that looks back at an output,
	// and those that share a rule or a later value are one.
	std::vector<size_t> joined;
	auto root = [&](size_t g) {
		while (joined[g] != g) g = joined[g] = joined[joined[g]];
		return g;
	};
	std::map<asked_later, size_t> group_of;
	std::map<read, size_t> group_of_value;
	std::set<std::pair<std::set<asked_later>, std::set<int_t>>> seen;
	for (size_t i = 0; i < rules.size(); ++i) {
		if (rules[i].outputs.empty()) continue;
		const size_t g = joined.size();
		joined.push_back(g);
		// The later steps are those the rule reads itself. Every other
		// rule that speaks of one of the values, and of no later step
		// beside these, joins, and brings its values.
		std::set<int_t> steps;
		std::vector<read> open;
		auto take = [&](const asked_later& q) {
			auto [it, fresh] = group_of.emplace(q, g);
			if (!fresh) joined[root(it->second)] = root(g);
			for (const auto& [name, at] : rules[q.first].reads)
				if (const read v{ name, at + q.second }; v.second > 0) {
					auto [of, first] = group_of_value.emplace(v, g);
					if (!first) joined[root(of->second)] = root(g);
					open.push_back(v);
				}
		};
		std::set<asked_later> members;
		for (const int_t back : rules[i].outputs) {
			members.emplace(i, back);
			take({ i, back });
		}
		for (const auto& v : open) steps.insert(v.second);
		// one that starts from rules a search over the same steps met
		// finds what that one found
		if (std::ranges::any_of(seen, [&](const auto& s) {
			return s.second == steps && std::ranges::includes(
				s.first, members); })) continue;
		std::set<read> asked;
		while (!open.empty()) {
			const read v = open.back();
			open.pop_back();
			if (!asked.insert(v).second) continue;
			for (const auto& [q, at] : readers[v.first]) {
				const asked_later joins{ q, v.second - at };
				if (joins.second < 1 || members.contains(joins)
					|| std::ranges::any_of(rules[q].reads,
						[&](const read& x) {
							const int_t s = x.second + joins.second;
							return s > 0 && !steps.contains(s);
						})) continue;
				members.insert(joins);
				take(joins);
			}
		}
		seen.emplace(std::move(members), std::move(steps));
	}
	std::map<size_t, std::vector<asked_later>> groups;
	for (const auto& [q, g] : group_of) groups[root(g)].push_back(q);

	pwr_later_rules later;
	struct placed { size_t age; int_t step; size_t rule; htref asked; size_t group; };
	std::vector<placed> order;
	for (auto& [_, members] : groups) {
		pwr_later_values values;
		trefs asked;
		std::set<std::string> outputs;
		for (const auto& [i, step] : members) {
			asked.push_back(pwr_read_later<node>(rules[i].fm, step, values));
			for (tref v : tau::get(rules[i].fm).select_top(
				is_child<node, tau::io_var>))
					if (!is_io_initial<node>(v)
						&& tau::get(v).is_output_variable()
						&& pwr_steps_after_now<node>(v) + step == 0)
							outputs.insert(get_var_name<node>(v));
		}
		trefs vars;
		for (const auto& value : values) vars.push_back(value.second);
		tref all = build_wff_and<node>(asked);
		// Later values that are all 0 or all 1 answer many a rule over a
		// window whatever step t plays, with no quantifier to eliminate.
		bool nothing = tau::get(all).equals_T();
		for (const bool one : { false, true }) {
			if (nothing || vars.empty()) break;
			subtree_map<node, tref> m;
			for (tref x : vars) {
				const size_t type = tau::get(x).get_ba_type();
				m[x] = one ? tau::_1_trimmed(type) : tau::_0_trimmed(type);
			}
			nothing = tau::get(rewriter::replace<node>(all, m)).equals_T();
		}
		// The quantifiers of a small group are eliminated once for all
		// steps. A larger one is decided at the step, with the values the
		// run has by then.
		if (!nothing && members.size() <= 4) {
			tref some = vars.empty() ? all
				: tau::build_wff_ex_many(vars, all);
			auto normalized = pwr_within_budget<node>([&]() {
				return normalize_non_temp<node>(some); });
			if (normalized && normalized->has_value()) {
				tref n = normalized->value();
				r.merge(std::move(*normalized));
				nothing = tau::get(n).equals_T();
				if (members.size() == 1) {
					asked = { n };
					vars.clear();
				}
			} else if (normalized) append_rejected_candidate(r, "the "
				"quantifiers of what rules ask before their last step were "
				"not eliminated for all steps", TAU_TO_STR(some),
				std::move(*normalized).report());
		}
		if (nothing) continue;
		const size_t g = later.values.size();
		for (size_t k = 0; k < members.size(); ++k)
			order.push_back({ rules[members[k].first].age,
				members[k].second, members[k].first,
				tau::geth(asked[k]), g });
		std::vector<htref> kept;
		for (tref x : vars) kept.push_back(tau::geth(x));
		later.values.push_back(std::move(kept));
		later.outputs.push_back(std::move(outputs));
	}
	std::ranges::sort(order, {}, [](const placed& p) {
		return std::make_tuple(p.age, p.step, p.rule); });
	for (placed& p : order)
		later.rules.push_back({ std::move(p.asked), p.age, p.group });
	return r.with_value(std::move(later));
}

/// @brief Rules of one text that share outputs, and the names of those outputs.
struct pwr_rules_part {
	trefs rules;
	std::set<std::string> outputs;
	/// The place of its text in the list: 0 for the newest.
	size_t age = 0;
	/// Whether it has an output of @p names.
	bool meets(const std::set<std::string>& names) const {
		return std::ranges::any_of(outputs, [&](const std::string& o) {
			return names.contains(o); });
	}
};

/**
 * @brief The rules of @p w that say the same at every step, by the outputs they
 * share. A rule that reads a fixed step or an open constant, or that has no
 * output, is left out.
 * @tparam node Tree node type.
 * @param w Rules that read nothing ahead.
 * @param left_out Gets the names of the outputs of the rules left out that read
 * a stream at the current step or around it as well. One without such a read,
 * `o7[0] = 1`, is over after the step it names.
 * @return The parts, no two of them with a common output.
 */
template <NodeType node>
std::vector<pwr_rules_part> pwr_parts_of_rules(const pwr_written_rules& w,
	std::set<std::string>* left_out = nullptr)
{
	using tau = tree<node>;
	std::vector<pwr_rules_part> parts;
	for (const htref& h : w.rules) {
		const auto& rule = tau::get(h->get());
		pwr_rules_part p{ { h->get() }, {} };
		bool fixed = rule.find_top(is_uconst<node>) != nullptr;
		bool moves = false;
		for (tref v : rule.select_top(is_child<node, tau::io_var>)) {
			const bool named = is_io_initial<node>(v);
			fixed = fixed || named;
			moves = moves || !named;
			if (tau::get(v).is_output_variable())
				p.outputs.insert(get_var_name<node>(v));
		}
		if (fixed && moves && left_out) left_out->merge(p.outputs);
		if (fixed || p.outputs.empty()) continue;
		std::vector<pwr_rules_part> apart;
		for (pwr_rules_part& q : parts) {
			if (!q.meets(p.outputs)) {
				apart.push_back(std::move(q));
				continue;
			}
			q.rules.insert(q.rules.end(), p.rules.begin(), p.rules.end());
			p.rules = std::move(q.rules);
			p.outputs.merge(q.outputs);
		}
		apart.push_back(std::move(p));
		parts = std::move(apart);
	}
	return parts;
}

/// @brief What some rules say at the steps from the first to the last one given:
/// each of their time constraints has one value there, which stands in its place.
struct pwr_stretch {
	htref rules;
	int_t from;
	int_t to;
};

/**
 * @brief The stretches of steps over which the time constraints of @p rules keep
 * their values.
 *
 * `[t < 6] -> o7 = 0` is `o7 = 0` up to step 5 and T after it.
 * @tparam node Tree node type.
 * @param rules A formula without temporal operators.
 * @param start The first step that matters.
 * @return The stretches in their order, the first from @p start on, the last one
 * without an end, no two neighbours with the same formula.
 */
template <NodeType node>
std::vector<pwr_stretch> pwr_stretches(tref rules, int_t start) {
	using tau = tree<node>;
	constexpr int_t no_end = std::numeric_limits<int_t>::max();
	const trefs constraints = tau::get(rules).select_top(
		is_child<node, tau::constraint>);
	// a constraint changes at the step it names or at the one after it
	std::set<int_t> begins{ start };
	for (tref c : constraints) {
		const auto& op = tau::get(tau::get(c).first())[0];
		for (size_t i = 0; i < op.children_size(); ++i)
			if (tau::get(op.child(i)).is(tau::num)) {
				const int_t named = get_payload_int<node>(
					tau::get(op.child(i)));
				for (const int_t begin : { named, named + 1 })
					if (begin > start) begins.insert(begin);
			}
	}
	std::vector<pwr_stretch> stretches;
	for (const int_t begin : begins) {
		subtree_map<node, tref> m;
		for (tref c : constraints)
			m[c] = ctn_holds_at<node>(tau::get(c).first(), begin)
				? tau::_T() : tau::_F();
		tref here = m.empty() ? rules : rewriter::replace<node>(rules, m);
		if (!stretches.empty()) {
			if (tau::subtree_equals(stretches.back().rules->get(), here))
				continue;
			stretches.back().to = begin - 1;
		}
		stretches.push_back({ tau::geth(here), begin, no_end });
	}
	return stretches;
}

/**
 * @brief That the values after step t can be played so that @p f holds: at each
 * step in turn, whatever its inputs are, there are outputs.
 * @tparam node Tree node type.
 * @param f A formula with the @p values of the steps after t as variables.
 * @param values The variables by name of the stream and number of steps after t.
 * @param outputs The names of the outputs among them.
 * @param steps The furthest step after t.
 * @return The formula over step t and the steps before, normalized.
 */
template <NodeType node>
result<tref> pwr_can_be_played(tref f, const pwr_later_values& values,
	const std::set<std::string>& outputs, int_t steps)
{
	using tau = tree<node>;
	for (int_t step = steps; step > 0; --step) {
		trefs ins, outs;
		for (const auto& value : values)
			if (value.first.second == step)
				(outputs.contains(value.first.first) ? outs : ins)
					.push_back(value.second);
		if (!outs.empty()) f = tau::build_wff_ex_many(outs, f);
		if (!ins.empty()) f = tau::build_wff_all_many(ins, f);
	}
	return normalize_non_temp<node>(f);
}

/// @brief The names of the outputs @p f reads, added to @p names.
template <NodeType node>
void pwr_add_output_names(tref f, std::set<std::string>& names) {
	using tau = tree<node>;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (tau::get(v).is_output_variable())
			names.insert(get_var_name<node>(v));
}

/**
 * @brief What step t is asked so that @p form holds at step t + 1: whatever the
 * inputs of t + 1 are, there are outputs of it with which it does.
 *
 * Asked of the executable form of some rules, it is what they need to hold from
 * t + 1 on, and asked of the result, from t + 2 on. The first says nothing of the
 * oldest step the form reads, and each further one of one step less. So rules that
 * a value played before t breaks at the next steps are still asked for from the
 * first step on that this value does not reach.
 * @tparam node Tree node type.
 * @param form A formula that reads nothing ahead and no fixed step.
 * @return The formula, normalized: T where every value of step t will do.
 */
template <NodeType node>
result<tref> pwr_go_on_after(tref form) {
	std::set<std::string> outputs;
	pwr_add_output_names<node>(form, outputs);
	pwr_later_values values;
	tref next = pwr_read_later<node>(form, 1, values);
	return pwr_can_be_played<node>(next, values, outputs, 1);
}

/// @brief The positions of the parts among those of @p parts that @p counts says
/// yes to which speak of @p outputs, or of an output of another such part.
template <typename F>
std::vector<size_t> pwr_parts_that_meet(const std::vector<pwr_rules_part>& parts,
	std::set<std::string> outputs, const F& counts)
{
	std::vector<bool> met(parts.size(), false);
	for (bool more = true; more; ) {
		more = false;
		for (size_t k = 0; k < parts.size(); ++k)
			if (!met[k] && counts(k) && parts[k].meets(outputs)) {
				met[k] = more = true;
				outputs.insert(parts[k].outputs.begin(),
					parts[k].outputs.end());
			}
	}
	std::vector<size_t> meeting;
	for (size_t k = 0; k < parts.size(); ++k)
		if (met[k]) meeting.push_back(k);
	return meeting;
}

/// @brief A part of the rules and when it holds for certain at the steps after t
/// (pwr_part_holds): a formula over t alone, with time constraints only.
struct pwr_held_part {
	pwr_rules_part part;
	tref when;
};

/**
 * @brief At which t the rules @p part hold at each of the next @p steps steps for
 * certain beside those of @p newer: wherever these can be played on, they can be
 * with @p part as well, whatever was played and whatever the inputs are, and
 * these hold for certain themselves.
 *
 * `o7 = 1` never does beside a newer `i3 = 1 -> o7 = 0`, nor `o0 = o9'` with `o0 =
 * 0` beside a newer rule that plays o9 = 1. An update before them can hold where
 * they give way. Beside a newer `[t < 100] -> o7 = 0` it does from t = 99 on.
 * @tparam node Tree node type.
 * @param part The rules.
 * @param newer All parts of newer texts that meet it (pwr_parts_that_meet).
 * @param steps The number of steps, at least 1.
 * @return The formula over t, normalized. F also where it was not found.
 */
template <NodeType node>
result<tref> pwr_part_holds(const pwr_rules_part& part,
	const std::vector<pwr_held_part>& newer, int_t steps)
{
	using tau = tree<node>;
	result<tref> r;
	pwr_later_values values;
	std::set<std::string> outputs;
	trefs rules, when;
	auto add = [&](const pwr_rules_part& p) {
		for (tref rule : p.rules) {
			pwr_add_output_names<node>(rule, outputs);
			for (int_t step = 1; step <= steps; ++step)
				rules.push_back(pwr_read_later<node>(rule, step,
					values));
		}
	};
	for (const pwr_held_part& h : newer) {
		add(h.part);
		when.push_back(h.when);
	}
	TAU_TRY(tref before, pwr_can_be_played<node>(
		build_wff_and<node>(rules), values, outputs, steps));
	add(part);
	TAU_TRY(tref with, pwr_can_be_played<node>(
		build_wff_and<node>(rules), values, outputs, steps));
	const tref lost = tau::build_wff_and(before, tau::build_wff_neg(with));
	if (tau::get(lost).find_top(is_child<node, tau::constraint>)) {
		// over every stream and not over t
		TAU_TRY(tref at, normalize_existential_closure<node>(lost));
		if (tau::get(at).find_top(is<node, tau::bf>))
			return r.with_value(tau::_F());
		when.push_back(tau::build_wff_neg(at));
	} else {
		TAU_TRY(bool never, is_non_temp_nso_unsat<node>(lost));
		if (!never) return r.with_value(tau::_F());
	}
	TAU_TRY(tref certain, normalize_non_temp<node>(build_wff_and<node>(when)));
	return r.with_value(certain);
}

/**
 * @brief @p go_on, what step t is asked so that an update with the executable form
 * @p form holds from t + @p steps on, where it can hold there beside the newer
 * rules @p held: where there are some inputs and outputs of the steps up to t +
 * @p steps with which @p form holds at the last of them and those rules at each.
 *
 * `o7 = o5'` and `o7 = 1 || i4 = 1` go on alone where o5 is 1. Under a newer `o7 =
 * 0` they are broken at every step all the same, and an older rule about o5 would
 * give way for nothing.
 * @tparam node Tree node type.
 * @param go_on The formula of pwr_go_on_after for that many steps.
 * @param form The executable form of the update alone. Or its rules: then where they
 * can hold at that step, whatever becomes of the update after it.
 * @param steps The number of steps, at least 1.
 * @param held The newer parts that meet the update (pwr_parts_that_meet) among
 * those that hold for certain at some t (pwr_part_holds). Each counts at these.
 * @return The formula, normalized: F where the update never can.
 */
template <NodeType node>
result<tref> pwr_go_on_beside(tref go_on, tref form, int_t steps,
	const std::vector<pwr_held_part>& held)
{
	using tau = tree<node>;
	pwr_later_values values;
	trefs all{ pwr_read_later<node>(form, steps, values) };
	for (const pwr_held_part& h : held)
		for (tref rule : h.part.rules)
			for (int_t step = 1; step <= steps; ++step)
				// `when` speaks of t, not of the later step
				all.push_back(tau::build_wff_imply(h.when,
					pwr_read_later<node>(rule, step, values)));
	trefs vars;
	for (const auto& value : values) vars.push_back(value.second);
	tref can = build_wff_and<node>(all);
	if (!vars.empty()) can = tau::build_wff_ex_many(vars, can);
	return normalize_non_temp<node>(tau::build_wff_and(go_on, can));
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

/**
 * @brief @p fm with each comparison of the clock with a number that has one value
 * at every step from @p start on replaced by that value.
 * @tparam node Tree node type.
 * @param fm A formula without temporal operators, asked at no step before
 * @p start.
 * @param start The step from which on it is asked.
 * @return The formula, @p fm itself when no comparison is over.
 */
template <NodeType node>
tref pwr_asked_from(tref fm, int_t start) {
	using tau = tree<node>;
	subtree_map<node, tref> over;
	for (tref c : tau::get(fm).select_top(is<node, tau::constraint>)) {
		const auto& ctn = tau::get(c);
		const int_t n = get_payload_int<node>(
			ctn[0][0].is(tau::num) ? ctn[0][0] : ctn[0][1]);
		if (n < start) over[c] = tau::get(ctn_holds_at<node>(c, start)
			? tau::_T() : tau::_F()).first();
	}
	return over.empty() ? fm
		: tau::reget(rewriter::replace<node>(fm, over));
}

/**
 * @brief Leaves a rule that two texts of @p written ask alike from step @p start on
 * with the newer of them only.
 *
 * An update writes a time constraint with the step it began at, so `[t > 0] ->
 * o1[t] = o2[t-1]` sent at every step is another rule each time. The rule keeps the
 * words of the oldest text, which ask the most of the steps before: a run that
 * starts again plays them. One that asks nothing any more stays where it is.
 * @tparam node Tree node type.
 * @param written The rules by the text that gave them, the newest first.
 * @param start The next step of the run.
 */
template <NodeType node>
void pwr_said_once(std::vector<pwr_written_rules>& written, int_t start) {
	using tau = tree<node>;
	// a rule as it is asked from now on, its text and its place there
	subtree_map<node, std::pair<size_t, size_t>> newer;
	for (size_t i = 0; i < written.size(); ++i) {
		pwr_written_rules& w = written[i];
		if (w.one_of_several) continue;
		const size_t gone = std::erase_if(w.rules, [&](const htref& rule) {
			const auto it = newer.find(
				pwr_asked_from<node>(rule->get(), start));
			if (it == newer.end()) return false;
			const auto [text, place] = it->second;
			written[text].rules[place] = rule;
			return true;
		});
		if (gone) w.as_one.clear();
		for (size_t j = 0; j < w.rules.size(); ++j)
			if (tref now = pwr_asked_from<node>(w.rules[j]->get(), start);
				!tau::get(now).equals_T()) newer.emplace(now,
					std::pair{ i, j });
	}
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
	for (tref aw : tau::get(clause).select_top(is_child<node, tau::wff_always>))
		if (tref now = pwr_asked_from<node>(aw, start); now != aw)
			values[aw] = now;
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
		if (is_io_initial<node>(v) || get_io_var_shift<node>(v) != 0)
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
		const auto& off = tau::get(io_var_node<node>(x))[1][0];
		tref tv = off.is(tau::shift) || off.is(tau::fwd_shift)
			? off.first() : off.get();
		if (get_var_name<node>(x) == get_var_name<node>(v)) return tv;
		if (!any) any = tv;
	}
	return any ? any : build_variable<node>("t", untyped_type_id<node>());
}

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
 * @return The body, or @p body itself when it has no such conjunct.
 */
template <NodeType node>
tref pwr_fixed_at_their_step(tref body, const int_t start_time) {
	using tau = tree<node>;
	trefs conjuncts;
	gather_top_conjuncts<node>(body, conjuncts);
	bool changed = false;
	for (tref& c : conjuncts) {
		if (tau::get(c).find_top(is<node, tau::constraint>)) continue;
		const trefs reads = tau::get(c).select_top(
			is_child<node, tau::io_var>);
		int_t last = -1;
		bool fixed = !reads.empty();
		for (tref v : reads) {
			fixed = fixed && is_io_initial<node>(v);
			if (fixed) last = std::max(last, get_io_time_point<node>(v));
		}
		if (!fixed || last < start_time) continue;
		subtree_map<node, tref> now;
		for (tref v : reads) if (get_io_time_point<node>(v) == last)
			now.emplace(v, io_var_read_at<node>(v,
				pwr_time_of<node>(body, v)));
		tref asked = rewriter::replace<node>(c, now);
		c = build_wff_or<node>(tau::build_wff_ctn_neq(
			tau::get(tau::ctnvar, relative_time_var<node>(asked)),
			tau::get_num(static_cast<uint64_t>(last))), asked);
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
 *   on more than the step is left to the caller, but with @p by_played for
 *   one that reads an output of a step before: the body is asked there
 *   where the values played let it hold with the update.
 * Where neither names a step from @p start_time on, the body stays as it is.
 * The more steps are cut, the more has to be decided of the result: a caller
 * that could not decide it asks again without the steps only the body names.
 * @tparam node Tree node type.
 * @param written A non-temporal formula, the running always body.
 * @param update A non-temporal formula, the always body of the update, with
 * its steps on the clock of @p written.
 * @param start_time The first step the update holds at.
 * @param by_played True for a caller that plays the result as it is; false
 * for one that builds the operator of it, which binds the outputs of the
 * step itself (semantic_revise_atoms).
 * @param next_plays True for an alternative of a rule with another one after
 * it, which plays where @p written has no solution by itself. There it does
 * not give way: it is asked, and is not the one that plays.
 * @param waits Set to true, when given, where @p next_plays made that
 * difference at a step: the result then has no solution at some steps by
 * intent, and need not hold at every step.
 * @param own_steps When given, false leaves @p written as it is where the update
 * names no step. Set to whether the result gives way at steps cut only because
 * the body names them.
 * @return @p written, or `body || c` with c the steps where it is not asked and
 * body what pwr_fixed_at_their_step gives; an error when a normalization fails.
 */
template <NodeType node>
result<tref> pwr_free_where_named(tref written, tref update,
	const int_t start_time, const bool by_played = false,
	const bool next_plays = false, bool* waits = nullptr,
	bool* own_steps = nullptr)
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
	auto constraints = [&](tref fm) {
		return tau::get(fm).select_top(is<node, tau::constraint>); };
	auto cut_at_constraints = [&](tref fm) {
		for (tref c : constraints(fm))
			for (const auto& [lo, hi] : et::constraint_steps<node>(c).iv) {
				cut(lo);
				if (hi != early_time_never) cut(hi + 1);
			}
	};
	// whether fm, a formula of the steps from `at` on, reads an output of a
	// step before its own
	auto reads_played_output = [](tref fm, int_t at) {
		return tau::get(fm).find_top([&](tref v) {
			return is_child<node, tau::io_var>(v)
				&& tau::get(v).is_output_variable()
				&& (is_io_initial<node>(v)
					? get_io_time_point<node>(v) < at
					: get_io_var_shift<node>(v) > 0);
		}) != nullptr;
	};
	for (tref v : tau::get(update).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v)
			&& get_io_time_point<node>(v) >= start_time)
				points.insert(get_io_time_point<node>(v));
	cut_at_constraints(update);
	const bool update_names = !points.empty() || !cuts.empty();
	if (!update_names && own_steps && !*own_steps)
		return r.with_value(written);
	cut_at_constraints(body);
	if (own_steps) *own_steps = !update_names && !cuts.empty();
	if (points.empty() && cuts.empty()) return r.with_value(written);
	for (int_t p : points) cut(static_cast<size_t>(p)),
		cut(static_cast<size_t>(p) + 1);
	cuts.insert(start_time);

	tref tv = tau::get(tau::ctnvar, relative_time_var<node>(
		build_wff_and<node>(body, update)));
	auto num = [](int_t k) {
		return tau::get_num(static_cast<uint64_t>(k)); };
	tref freed = nullptr;
	for (auto it = cuts.begin(); it != cuts.end(); ++it) {
		const int_t at = *it;
		const auto next = std::next(it);
		const bool last = next == cuts.end();
		// `alone`: whether the body has a solution without the update
		tref where, holds, psi, alone = tau::_T();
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
			if (next_plays) {
				const auto mine = zero_at<node>(body, at);
				alone = mine.kind == zero_value::f_v ? tau::_F()
					: mine.kind == zero_value::formula_v
						? some_outputs_at(mine.fm) : tau::_T();
			}
			where = tau::build_wff_ctn_eq(tv, num(at));
		} else {
			auto here = [&](tref fm) {
				subtree_map<node, tref> m;
				for (tref c : constraints(fm))
					m[c] = tau::get(et::has_step(
						et::constraint_steps<node>(c),
						static_cast<size_t>(at))
							? tau::_T() : tau::_F()).first();
				return m.empty() ? fm : tau::reget(
					rewriter::replace<node>(fm, m));
			};
			psi = here(update);
			TAU_TRY(holds, pwr_exists_current_outputs<node>(
				build_wff_and<node>(here(body), psi)));
			if (next_plays) {
				TAU_TRY(alone,
					pwr_exists_current_outputs<node>(here(body)));
			}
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
		if (next_plays) {
			TAU_TRY(alone, normalize_non_temp<node>(alone));
			TAU_TRY(tref gives_way, normalize_non_temp<node>(
				build_wff_and<node>(alone, refuted)));
			if (waits && !tau::get(alone).equals_T()) *waits = true;
			if (tau::get(gives_way).equals_F()) continue;
			if (!tau::get(alone).equals_T())
				where = build_wff_and<node>(where, alone);
		}
		// between the named steps a conflict the inputs decide is left to
		// the alternatives of the revision, which are tried at each step.
		// One that a played output decides is none of theirs: a body with
		// memory that no run keeps through the step is no alternative.
		if (!points.contains(at)) {
			TAU_TRY(tref some, normalize_non_temp<node>(
				build_wff_and<node>(holds, psi)));
			const bool never = tau::get(some).equals_F();
			if (!never && !(by_played
				&& reads_played_output(holds, at))) continue;
			if (!never) where = build_wff_and<node>(where,
				build_wff_neg<node>(holds));
		} else if (!tau::get(holds).equals_F())
			where = build_wff_and<node>(where,
				build_wff_neg<node>(holds));
		freed = freed ? build_wff_or<node>(freed, where) : where;
	}
	if (!freed && own_steps) *own_steps = false;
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
	auto clauses_of = [](tref body) {
		trefs out;
		for (tref c : get_cnf_wff_clauses<node>(body))
			for (tref guarded : clauses_behind_guard<node>(c))
				out.push_back(guarded);
		return out;
	};
	auto holds = [](const trefs& cs, tref c) {
		return std::ranges::any_of(cs, [c](tref x) {
			return tau::subtree_equals(x, c); });
	};
	const trefs of_written = clauses_of(written), of_update = clauses_of(update);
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
 * by tref identity (hash-consing makes that structural identity), the start
 * time and the warm-up; transient, so no GC integration is needed.
 */
using pwr_sat_memo = std::map<std::tuple<tref, int_t, int_t>, bool>;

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
 * @param clause_aw_warm_up Lookback of the always part of the update clause
 * @p fm is revised by, passed through to `is_tau_formula_sat`.
 * @return The (possibly cached) satisfiability verdict, with
 * `is_tau_formula_sat`'s report merged on a computed verdict.
 */
template <NodeType node>
result<bool> pwr_memo_sat(tref fm, const int_t start_time, pwr_sat_memo* memo,
	const int_t clause_aw_warm_up = 0)
{
	auto compute = [&]() -> result<bool> {
		result<bool> r;
		TAU_TRY(bool sat, is_tau_formula_sat<node>(fm, start_time, false,
			clause_aw_warm_up));
		return r.with_value(sat);
	};
	if (!memo) return compute();
	const auto key = std::make_tuple(fm, start_time, clause_aw_warm_up);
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
 * on the operator kinds of phi and psi (the numbered cases in the body),
 * falling back to psi on an operator mismatch.
 * @tparam node Tree node type.
 * @param phi Spec subtree.
 * @param psi Aligned update subtree.
 * @param psi_f Full update formula.
 * @param start_time Start time for the satisfiability checks.
 * @param memo Optional per-revision memo (see `pwr_sat_memo`).
 * @param clause_aw_warm_up Lookback of the always part of the update clause
 * being revised by, passed to every satisfiability check (default: 0).
 * @return The revised subtree, with the satisfiability queries' reports;
 * an error when one of those checks fails.
 */

template <NodeType node>
result<tref> revise(tref phi, tref psi, tref psi_f, const int_t start_time,
	pwr_sat_memo* memo = nullptr, const int_t clause_aw_warm_up = 0)
{
	using tau = tree<node>;
	result<tref> r;

	// Early exit: if REAL(φ ∧ ψ_f), keep spec unchanged
	tref conj = build_wff_and<node>(phi, psi_f);
	TAU_TRY(bool real, pwr_memo_sat<node>(conj, start_time, memo,
		clause_aw_warm_up));
	if (real) return r.with_value(phi);

	// Case 1: Both non-temporal (atoms or Boolean combinations of atoms,
	// PW-N2) → semantic per-step formula over the whole subformulas.
	if (is_non_temporal_fm<node>(phi) && is_non_temporal_fm<node>(psi)) {
		TAU_TRY(tref revised, semantic_revise_atoms<node>(phi, psi));
		return r.with_value(revised);
	}

	temporal_op op_phi = get_temporal_op<node>(phi);
	temporal_op op_psi = get_temporal_op<node>(psi);

	// Case 2: Same binary temporal operator (U/R/W/S/T)
	if (is_binary_temporal(op_phi) && op_phi == op_psi) {
		auto [inv_phi, commit_phi] = decompose_roles<node>(phi);
		auto [inv_psi, commit_psi] = decompose_roles<node>(psi);

		// Recurse on invariant sides
		TAU_TRY(tref r_inv, revise<node>(inv_phi, inv_psi, psi_f,
			start_time, memo, clause_aw_warm_up));

		// Try keeping spec's commitment side
		tref candidate = rebuild_from_roles<node>(op_phi, r_inv, commit_phi);
		tref check = build_wff_and<node>(candidate, psi_f);
		TAU_TRY(bool keep, pwr_memo_sat<node>(check, start_time, memo,
			clause_aw_warm_up));
		if (keep) return r.with_value(candidate);

		// Fall back to update's commitment side
		return r.with_value(
			rebuild_from_roles<node>(op_phi, r_inv, commit_psi));
	}

	// Case 2b: Same unary temporal operator (G/sometimes).
	if (op_phi == op_psi
	    && !is_binary_temporal(op_phi)
	    && op_phi != temporal_op::NONE) {
		tref inner_phi = tau::get(phi)[0].first();
		tref inner_psi = tau::get(psi)[0].first();
		TAU_TRY(tref r_inner, revise<node>(inner_phi, inner_psi, psi_f,
			start_time, memo, clause_aw_warm_up));
		if (op_phi == temporal_op::ALWAYS)
			return r.with_value(tau::build_wff_always(r_inner));
		if (op_phi == temporal_op::SOMETIMES)
			return r.with_value(build_wff_sometimes<node>(r_inner));
		// unreachable -- the guard admits only ALWAYS/SOMETIMES,
		// each handled above.
	}

	// Case 3: Non-temporal vs binary temporal — lift the step formula
	// α ≡ op(α, α) under non-strict semantics (PW-N2: any non-temporal
	// formula, not only an atom leaf)
	if (is_non_temporal_fm<node>(phi) && is_binary_temporal(op_psi)) {
		tref lifted = rebuild_from_roles<node>(op_psi, phi, phi);
		TAU_TRY(tref lifted_rev, revise<node>(lifted, psi, psi_f,
			start_time, memo, clause_aw_warm_up));
		return r.with_value(lifted_rev);
	}
	if (is_binary_temporal(op_phi) && is_non_temporal_fm<node>(psi)) {
		tref lifted = rebuild_from_roles<node>(op_phi, psi, psi);
		TAU_TRY(tref lifted_rev, revise<node>(phi, lifted, psi_f,
			start_time, memo, clause_aw_warm_up));
		return r.with_value(lifted_rev);
	}

	// Case 4: G vs binary temporal — unwrap G(α) as invariant
	// G(α) = ⊥ R α.  If ψ is R-based, decompose and recurse.
	if (op_phi == temporal_op::ALWAYS && (op_psi == temporal_op::R
	    || op_psi == temporal_op::T)) {
		tref inner_phi = tau::get(phi)[0].first();
		auto [inv_psi, commit_psi] = decompose_roles<node>(psi);
		TAU_TRY(tref r_inv, revise<node>(inner_phi, inv_psi, psi_f,
			start_time, memo, clause_aw_warm_up));
		return r.with_value(
			rebuild_from_roles<node>(op_psi, r_inv, commit_psi));
	}
	if ((op_phi == temporal_op::R || op_phi == temporal_op::T)
	    && op_psi == temporal_op::ALWAYS) {
		auto [inv_phi, commit_phi] = decompose_roles<node>(phi);
		tref inner_psi = tau::get(psi)[0].first();
		TAU_TRY(tref r_inv, revise<node>(inv_phi, inner_psi, psi_f,
			start_time, memo, clause_aw_warm_up));
		tref candidate = rebuild_from_roles<node>(op_phi, r_inv, commit_phi);
		tref check = build_wff_and<node>(candidate, psi_f);
		TAU_TRY(bool keep, pwr_memo_sat<node>(check, start_time, memo,
			clause_aw_warm_up));
		if (keep) return r.with_value(candidate);
		return r.with_value(tau::build_wff_always(r_inv));
	}

	// Case 5: sometimes vs U/W, and U/W vs sometimes — unwrap
	// sometimes(α) = ⊤ U α as a commitment, decompose the U-based side
	// and recurse on the commitments.
	if (op_phi == temporal_op::SOMETIMES && (op_psi == temporal_op::U
	    || op_psi == temporal_op::W)) {
		tref inner_phi = tau::get(phi)[0].first();
		auto [inv_psi, commit_psi] = decompose_roles<node>(psi);
		TAU_TRY(tref r_commit, revise<node>(inner_phi, commit_psi, psi_f,
			start_time, memo, clause_aw_warm_up));
		return r.with_value(
			rebuild_from_roles<node>(op_psi, inv_psi, r_commit));
	}
	if ((op_phi == temporal_op::U || op_phi == temporal_op::W)
	    && op_psi == temporal_op::SOMETIMES) {
		auto [inv_phi, commit_phi] = decompose_roles<node>(phi);
		tref inner_psi = tau::get(psi)[0].first();
		TAU_TRY(tref r_commit, revise<node>(commit_phi, inner_psi, psi_f,
			start_time, memo, clause_aw_warm_up));
		tref candidate = rebuild_from_roles<node>(op_phi, inv_phi, r_commit);
		tref check = build_wff_and<node>(candidate, psi_f);
		TAU_TRY(bool keep, pwr_memo_sat<node>(check, start_time, memo,
			clause_aw_warm_up));
		if (keep) return r.with_value(candidate);
		return r.with_value(build_wff_sometimes<node>(r_commit));
	}

	// Case 5b: G vs a non-temporal update that pins fixed steps (`o1[0] = 0`).
	// Such an update contradicts the invariant only at the steps it reads;
	// returning psi (Case 6) would drop the invariant at every other step.
	// Free the invariant at those steps alone and keep it elsewhere, when
	// the result still holds with the update.
	if (op_phi == temporal_op::ALWAYS && is_non_temporal_fm<node>(psi)) {
		std::set<int_t> pinned;
		if (pinned_steps<node>(psi, pinned)) {
			tref inner_phi = tau::get(phi)[0].first();
			const std::string tv = relative_time_var<node>(inner_phi);
			tref freed = inner_phi;
			for (int_t k : pinned)
				freed = build_wff_or<node>(freed,
					tau::build_wff_ctn_eq(
						tau::get(tau::ctnvar, tv),
						tau::get_num(static_cast<uint64_t>(k))));
			tref candidate = tau::build_wff_always(freed);
			tref check = build_wff_and<node>(candidate, psi_f);
			TAU_TRY(bool keep, pwr_memo_sat<node>(check, start_time, memo));
			if (keep) return r.with_value(candidate);
		}
	}

	// Case 6: Operator mismatch — update wins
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
	auto op = get_temporal_op<node>(fm);
	if (op == temporal_op::NONE) {
		// LS-1: `pointwise_revision_temporal` calls this once on the whole
		// spec BEFORE `gather_top_conjuncts`, and the interpreter feeds it
		// the shape `unsqueeze_always` produces, `G(∧ inners) ∧ (∧ rest)`,
		// whenever any non-always clause exists.  Recurse through the
		// conjunction: a root-only check leaves `G(a ∧ b) ∧ F(c)`
		// undistributed, and its whole G-block is then revised or dropped
		// wholesale.
		const auto& t = tau::get(fm);
		if (!t.has_child() || t[0].value.nt != tau::wff_and) return fm;
		std::vector<tref> conjs;
		gather_top_conjuncts<node>(fm, conjs);
		if (conjs.size() < 2) return fm;
		tref result = nullptr;
		bool changed = false;
		for (tref c : conjs) {
			tref d = and_distribute<node>(c);
			if (d != c) changed = true;
			result = result ? build_wff_and<node>(result, d) : d;
		}
		// Preserve identity when nothing distributed: gather_top_conjuncts
		// recurses into both children of every wff_and and drops the binary
		// nodes, so a rebuild would change the tree shape for no reason.
		return changed ? result : fm;
	}

	// Only distribute for binary operators with a conjunction in the
	// invariant slot.
	if (op == temporal_op::U || op == temporal_op::W
	    || op == temporal_op::S) {
		// Invariant is LHS.  Check if LHS is a conjunction.
		tref lhs = tau::get(fm)[0].first();
		tref rhs = tau::get(fm)[0].child(1);
		const auto& lhs_t = tau::get(lhs);
		if (lhs_t.has_child() && lhs_t[0].value.nt == tau::wff_and) {
			std::vector<tref> conjs;
			gather_top_conjuncts<node>(lhs, conjs);
			if (conjs.size() > 1) {
				tref result = nullptr;
				for (tref c : conjs) {
					tref distributed = rebuild_from_roles<node>(
						op, c, rhs);
					distributed = and_distribute<node>(distributed);
					result = result
						? build_wff_and<node>(result, distributed)
						: distributed;
				}
				return result;
			}
		}
	}
	if (op == temporal_op::R || op == temporal_op::T) {
		// Invariant is RHS.  Check if RHS is a conjunction.
		tref lhs = tau::get(fm)[0].first();
		tref rhs = tau::get(fm)[0].child(1);
		const auto& rhs_t = tau::get(rhs);
		if (rhs_t.has_child() && rhs_t[0].value.nt == tau::wff_and) {
			std::vector<tref> conjs;
			gather_top_conjuncts<node>(rhs, conjs);
			if (conjs.size() > 1) {
				tref result = nullptr;
				for (tref c : conjs) {
					tref distributed = rebuild_from_roles<node>(
						op, c, lhs);
					distributed = and_distribute<node>(distributed);
					result = result
						? build_wff_and<node>(result, distributed)
						: distributed;
				}
				return result;
			}
		}
	}

	// G(a∧b) → G(a) ∧ G(b)
	if (op == temporal_op::ALWAYS) {
		tref inner = tau::get(fm)[0].first();
		std::vector<tref> conjs;
		gather_top_conjuncts<node>(inner, conjs);
		if (conjs.size() > 1) {
			tref result = nullptr;
			for (tref c : conjs) {
				tref g = tau::build_wff_always(c);
				result = result
					? build_wff_and<node>(result, g)
					: g;
			}
			return result;
		}
	}

	return fm;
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
 * @param clause_aw_warm_up Lookback of the always part of the update clause
 * @p update is a part of (default: 0). The interpreter revises one part of a
 * clause at a time, and each always statement of the clause starts at the
 * deepest lookback of any, so every check asks from there.
 * @return The revised specification, with the satisfiability queries'
 * reports (they carry the ltlsynt call count); an error when a check
 * fails.
 */

template <NodeType node>
result<tref> pointwise_revision_temporal(
	tref spec, tref update, const int_t start_time,
	const int_t clause_aw_warm_up = 0)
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

	// Step 0: And-distribute into invariant slots, then split into clauses
	tref spec_d   = and_distribute<node>(spec);
	tref update_d = and_distribute<node>(update);

	std::vector<tref> spec_clauses;
	gather_top_conjuncts<node>(spec_d, spec_clauses);
	std::vector<tref> update_clauses;
	gather_top_conjuncts<node>(update_d, update_clauses);
	// The always clauses with a non-temporal body are one body again, on
	// either side. The operator keeps the running always part at a step exactly
	// where `ex o. phi && psi` holds, phi all its clauses that are connected by
	// their outputs (pwr_revise_bodies); and_distribute
	// split G(a && b) into G a && G b, and keeping each conjunct the update
	// admits on its own kept a where the update admits a and b, but not both
	// together, at the same step.
	auto join_always = [](std::vector<tref>& cs) {
		trefs bodies;
		std::vector<tref> rest;
		for (tref c : cs) {
			if (get_temporal_op<node>(c) == temporal_op::ALWAYS
				&& is_non_temporal_fm<node>(tau::get(c)[0].first()))
					bodies.push_back(tau::get(c)[0].first());
			else rest.push_back(c);
		}
		if (bodies.size() < 2) return;
		cs.clear();
		cs.push_back(tau::build_wff_always(build_wff_and<node>(bodies)));
		cs.insert(cs.end(), rest.begin(), rest.end());
	};
	join_always(spec_clauses);
	join_always(update_clauses);
	// the always clause of the update with a non-temporal body, if any
	tref update_always = nullptr;
	for (tref uc : update_clauses)
		if (get_temporal_op<node>(uc) == temporal_op::ALWAYS
			&& is_non_temporal_fm<node>(tau::get(uc)[0].first()))
				update_always = uc;

	// Step 1: Global vacuity. The update repeats the clauses it shares
	// with the spec (a replayed spec): each is kept once.
	tref global_conj = drop_repeated_conjuncts<node>(
		build_wff_and<node>(spec, update));
	TAU_TRY(bool globally_real,
		pwr_memo_sat<node>(global_conj, start_time, &memo,
			clause_aw_warm_up));
	if (globally_real) return r.with_value(global_conj);

	// Step 2-3: Per-clause revision
	std::vector<tref> revised;
	revised.reserve(spec_clauses.size());
	// untouched[k]: revised[k] is a spec clause the update admits as is
	std::vector<bool> untouched;
	untouched.reserve(spec_clauses.size());

	for (tref sc : spec_clauses) {
		// The always part of the spec against the always part of the
		// update is the operator itself, at every step:
		// G(psi && ((ex o. phi && psi) -> phi)). Kept whole where the
		// update admits it, it would be kept where the clauses of the
		// update that are no always statement need it given up; the
		// operator keeps it where it holds with psi, and no more.
		if (update_always
			&& get_temporal_op<node>(sc) == temporal_op::ALWAYS
			&& is_non_temporal_fm<node>(tau::get(sc)[0].first()))
		{
			tref u_body = tau::get(update_always)[0].first();
			TAU_TRY(tref chi, pwr_revise_bodies<node>(
				tau::get(sc)[0].first(), u_body, start_time));
			revised.push_back(tau::build_wff_always(chi));
			untouched.push_back(false);
			continue;
		}
		// Step 2: Per-clause vacuity
		tref clause_conj = build_wff_and<node>(sc, update);
		TAU_TRY(bool clause_real,
			pwr_memo_sat<node>(clause_conj, start_time, &memo,
				clause_aw_warm_up));
		if (clause_real) {
			revised.push_back(sc);
			untouched.push_back(true);
			continue;
		}

		// Step 3: Recursive revision against best-matching update clause
		tref best = nullptr;
		for (tref uc : update_clauses) {
			// Step 4: Clause selection — try same-structure match first
			temporal_op op_sc = get_temporal_op<node>(sc);
			temporal_op op_uc = get_temporal_op<node>(uc);
			if (op_sc == op_uc && op_sc != temporal_op::NONE) {
				best = uc;
				break;
			}
		}
		if (!best && !update_clauses.empty())
			best = update_clauses[0];

		if (best) {
			TAU_TRY(tref rev_clause, revise<node>(sc, best, update,
				start_time, &memo, clause_aw_warm_up));
			revised.push_back(rev_clause);
			untouched.push_back(false);
		}
	}

	// Step 5: Assemble and verify
	// assembly = (∧ revised_clauses) ∧ update
	tref assembly = update;
	for (tref rc : revised)
		assembly = build_wff_and<node>(assembly, rc);
	assembly = drop_repeated_conjuncts<node>(assembly);

	TAU_TRY(bool assembly_real,
		pwr_memo_sat<node>(assembly, start_time, &memo,
			clause_aw_warm_up));
	if (assembly_real) return r.with_value(assembly);

	// Fallback: the clauses that conflict together are not all dropped
	// with them; an untouched clause goes first, as the update admits it
	// alone. With no clause admitted the result is the update.
	tref kept = update;
	for (bool first_pass : { true, false })
		for (size_t k = 0; k < revised.size(); ++k) {
			if (untouched[k] != first_pass) continue;
			tref candidate = drop_repeated_conjuncts<node>(
				build_wff_and<node>(kept, revised[k]));
			TAU_TRY(bool candidate_real,
				pwr_memo_sat<node>(candidate, start_time, &memo,
					clause_aw_warm_up));
			if (candidate_real) kept = candidate;
		}
	return r.with_value(kept);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__POINTWISE_REVISION_H__
