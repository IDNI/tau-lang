// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Self-check of a realizable verdict: the specification is executed for a
// few steps on generated inputs, and each of its top-level clauses is read on
// the trace. A clause the trace already violates shows that the strategy
// executed is not one of the specification, so the verdict is not given.
//
// The trace is finite, so a clause is read in three values: violated,
// satisfied, or open (an `always` the trace does not break, a `sometimes` it
// does not meet, an atom that reads before step 0 or after the last step).
// Only a violation counts.

#ifndef __IDNI__TAU__LTL_SELF_CHECK_H__
#define __IDNI__TAU__LTL_SELF_CHECK_H__

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "engine_streams.h"
#include "global_limits.h"

namespace idni::tau_lang {

namespace self_check_detail {

enum class tv { f, t, open };

inline tv tv_not(tv a) {
	return a == tv::t ? tv::f : a == tv::f ? tv::t : tv::open;
}
inline tv tv_and(tv a, tv b) {
	if (a == tv::f || b == tv::f) return tv::f;
	if (a == tv::t && b == tv::t) return tv::t;
	return tv::open;
}
inline tv tv_or(tv a, tv b) { return tv_not(tv_and(tv_not(a), tv_not(b))); }

// The values a run gave each stream, by name and step, and the values it
// chose for its uninterpreted constants (interpreter::chosen_constants).
template <NodeType node>
struct trace {
	std::map<std::pair<std::string, int_t>, htref> values;
	int_t length = 0;
	assignment<node> constants;
};

// Whether fm reads an uninterpreted constant the run has given no value:
// one the normalized specification no longer reads, so the run never chose
// it.
template <NodeType node>
bool reads_free_constant(tref fm, const trace<node>& tr) {
	using tau = tree<node>;
	if (!tau::get(fm).find_top(is_uconst<node>)) return false;
	tref bound = tr.constants.empty() ? fm
		: rewriter::replace<node>(fm, tr.constants);
	return tau::get(bound).find_top(is_uconst<node>) != nullptr;
}

// The values eval has given, by formula and step, for one trace. A past
// operator reads every step before its own, so without them a nesting of
// depth d under an `always` costs length^(d+1) evaluations. It also counts
// the reads of formulas without a temporal operator on a step that got an
// answer, and those whose decision gave none.
struct eval_memo : std::map<std::pair<tref, int_t>, tv> {
	size_t decided = 0, undecided = 0;
};

// The check's interpreter reads and writes memory only: every stream of the
// session, a tuple stream by its root, is remapped to an in-memory one. A
// file stream would be opened as for a run, which empties an output file the
// user's own run wrote. Building an interpreter stores its streams, their
// types and its remaps in the session's definitions, so these are put back
// as they were when the check ends, also on unwinding: a stream the checked
// formula leaves untyped, read as tau there, would refuse a later
// specification that types it otherwise.
template <NodeType node>
struct memory_streams_scope {
	definitions<node>& defs;
	typename definitions<node>::snapshot saved;
	io_context<node>& ctx;
	interpreter_options options;
	memory_streams_scope()
		: defs(definitions<node>::instance()), saved(defs.save()),
		ctx(*defs.get_io_context())
	{
		for (const auto& [v, _] : ctx.inputs)
			options.input_remaps[get_var_name<node>(v->get())]
				= std::make_shared<vector_input_stream>();
		for (const auto& [v, _] : ctx.outputs)
			options.output_remaps[get_var_name<node>(v->get())]
				= std::make_shared<vector_output_stream>();
		for (const auto& [root, layout] : ctx.adt_streams) {
			if (layout.is_input) options.input_remaps[dict(root)]
				= std::make_shared<vector_input_stream>();
			else options.output_remaps[dict(root)]
				= std::make_shared<vector_output_stream>();
		}
	}
	~memory_streams_scope() { defs.restore(std::move(saved)); }
	memory_streams_scope(const memory_streams_scope&) = delete;
	memory_streams_scope& operator=(const memory_streams_scope&) = delete;
};

template <NodeType node>
tv eval(tref fm, int_t t, const trace<node>& tr, eval_memo& memo);

// fm's value at step t of tr, computed.
template <NodeType node>
tv eval_step(tref fm, int_t t, const trace<node>& tr, eval_memo& memo) {
	using tau = tree<node>;
	const auto& n = tau::get(fm);
	if (n.equals_T()) return tv::t;
	if (n.equals_F()) return tv::f;
	if (!n.has_child()) return tv::open;
	// A part without a temporal operator that reads a constant the run
	// has no value for is read whole, below: its comparisons read one
	// value of the constant, and split up each would choose its own
	// (`<:c> = 0 && <:c> = 1` read as true).
	const bool whole = !n.find_top(is_child_temporal_quantifier<node>)
		&& reads_free_constant<node>(fm, tr);
	const auto& op = n[0];
	auto sub = [&](size_t i, int_t at) {
		return eval<node>(op.child(i), at, tr, memo);
	};
	// The disjunction over the steps u of "left up to u, right at u", of the
	// negated operands when @p negated. A step whose right side is open may
	// already meet it, so a later failure of the left side decides nothing.
	auto until = [&](bool negated) {
		auto side = [&](size_t i, int_t at) {
			tv v = sub(i, at);
			return negated ? tv_not(v) : v;
		};
		tv met = tv::f, before = tv::t;
		for (int_t u = t; u < tr.length; ++u) {
			met = tv_or(met, tv_and(before, side(1, u)));
			if (met == tv::t) return tv::t;
			before = tv_and(before, side(0, u));
			if (before == tv::f) return met;
		}
		return tv::open;
	};
	if (!whole) switch (op.get_type()) {
	case tau::wff_neg: return tv_not(sub(0, t));
	case tau::wff_and: case tau::wff_or: {
		// The operands of a chain of the same connective, read in order
		// with no frame per link: a long conjunction nests one node per
		// conjunct (the normalizer merges every top-level `G` into one
		// body), and a call of eval per link would overflow the stack.
		// A link that would be read whole is an operand (as above).
		const auto kind = op.get_type();
		const bool conj = kind == tau::wff_and;
		const bool constants = n.find_top(is_uconst<node>) != nullptr;
		tv v = conj ? tv::t : tv::f;
		trefs todo;
		for (size_t i = op.children_size(); i-- > 0; )
			todo.push_back(op.child(i));
		while (!todo.empty()) {
			poll_limits();
			tref cur = todo.back();
			todo.pop_back();
			const auto& c = tau::get(cur);
			if (c.child_is(kind) && !(constants
				&& !c.find_top(is_child_temporal_quantifier<node>)
				&& reads_free_constant<node>(cur, tr)))
			{
				const auto& cop = c[0];
				for (size_t i = cop.children_size(); i-- > 0; )
					todo.push_back(cop.child(i));
				continue;
			}
			const tv x = eval<node>(cur, t, tr, memo);
			v = conj ? tv_and(v, x) : tv_or(v, x);
		}
		return v;
	}
	case tau::wff_imply: return tv_or(tv_not(sub(0, t)), sub(1, t));
	case tau::wff_rimply: return tv_or(sub(0, t), tv_not(sub(1, t)));
	case tau::wff_equiv: case tau::wff_xor: {
		tv a = sub(0, t), b = sub(1, t);
		if (a == tv::open || b == tv::open) return tv::open;
		return ((a == b) == (op.get_type() == tau::wff_equiv))
			? tv::t : tv::f;
	}
	// `always φ` is false at t when φ is false at some step from t on,
	// open otherwise; `sometimes φ` is true when φ is true at some step from
	// t on. Asked at every step, as the operand of `since` is, a scan of the
	// rest of the trace each time is quadratic in its length. The scan stops
	// at a later step whose value is known, and the value it finds holds at
	// every step it passed, which are set: each step is scanned once, and
	// φ is read at the same steps as by a scan of its own.
	case tau::wff_always: case tau::wff_sometimes: {
		const tv decides = op.is(tau::wff_always) ? tv::f : tv::t;
		tv v = tv::open;
		int_t u = t;
		for (; u < tr.length; ++u) {
			if (u > t) if (auto it = memo.find({ fm, u });
				it != memo.end()) { v = it->second; break; }
			if (sub(0, u) == decides) { v = decides; ++u; break; }
		}
		for (int_t w = t + 1; w < u && w < tr.length; ++w)
			memo[{ fm, w }] = v;
		return v;
	}
	case tau::wff_until: case tau::wff_weak_until:
		return until(false);
	case tau::wff_release:
		return tv_not(until(true));
	case tau::wff_since: case tau::wff_trigger: {
		// φ S ψ: ψ at some step k <= t and φ after it; φ T ψ is
		// !(!φ S !ψ)
		const bool trig = op.get_type() == tau::wff_trigger;
		auto lit = [&](size_t i, int_t at) {
			tv v = sub(i, at);
			return trig ? tv_not(v) : v;
		};
		// the value at a step follows from the value one step before:
		// start after the latest step the memo holds, and keep each one
		tv s = tv::f;
		int_t u = t;
		while (u > 0 && !memo.contains({ fm, u - 1 })) --u;
		if (u > 0) {
			const tv prev = memo.at({ fm, u - 1 });
			s = trig ? tv_not(prev) : prev;
		}
		for (; u <= t; ++u) {
			s = tv_or(lit(1, u), tv_and(lit(0, u), s));
			memo[{ fm, u }] = trig ? tv_not(s) : s;
		}
		return trig ? tv_not(s) : s;
	}
	default: break;
	}
	// a formula without a temporal operator: its streams and time
	// constraints read at step t
	if (n.find_top(is_child_temporal_quantifier<node>)) return tv::open;
	// With arithmetic widening on, an atom's meaning depends on its shape
	// (bv_widening.h, widen_atom): an equation with a stream on one side
	// keeps the low bits of the other side, one between two terms
	// compares them exactly, and a shift grows by a written amount but
	// not by a stream's. A value written in place of a stream changes the
	// shape: with 254, 255 and 255, `o1[t] = i1[t] + i2[t]` becomes
	// `{254} = {255} + {255}`, false, where the decision and the run read
	// the clause as true. So with widening on, a stream of a type with
	// arithmetic stays, an equation pins it to its value, and the clause
	// reads as the decision reads it. Widening reads no other type, and
	// a pin can be wrong there: a qlt variable is a point, while the
	// check draws an input as its type's 0 or 1, which no point equals.
	// A value written in place reads the same as the stream otherwise.
	const bool widening = pack_widening_active<node>();
	subtree_map<node, tref> m;
	// a stream the trace has no row for: the formula may still be decided
	// by the rest, a time constraint above all (`[t = 0] && o9[9] = <:c>`
	// is false at step 1)
	bool missing = false;
	trefs pins;
	for (tref v : n.select_top(is_child<node, tau::io_var>)) {
		const int_t at = is_io_initial<node>(v) ? get_io_time_point<node>(v)
			: t - get_io_var_shift<node>(v);
		auto it = tr.values.find({ get_var_name<node>(v), at });
		if (at < 0 || it == tr.values.end()) { missing = true; continue; }
		tref value = it->second->get();
		if (widening && pack_type_has_arith_ops<node>(
				tau::get(value).get_ba_type()))
			pins.push_back(build_bf_eq<node>(tau::get(tau::bf, v),
				value));
		else m[v] = tau::trim(value);
	}
	for (tref c : n.select_top(is<node, tau::constraint>))
		m[c] = tau::trim(ctn_holds_at<node>(c, t) ? tau::_T() : tau::_F());
	// the constants at the values the run chose
	for (const auto& [c, v] : tr.constants) m[c] = v;
	tref ground = m.empty() ? fm : rewriter::replace<node>(fm, m);
	// and inside the `{ }` blocks, which the run plays with the same
	// values (make_interpreter): left free there, the block would be read
	// with a constant no step of the run has
	if (!tr.constants.empty())
		ground = read_chosen_constants_deep<node>(ground, tr.constants);
	if (tau::get(ground).equals_T() || tau::get(ground).equals_F()) {
		++memo.decided;
		return tau::get(ground).equals_T() ? tv::t : tv::f;
	}
	if (missing) {
		++memo.undecided;
		return tv::open;
	}
	// the pinned streams read as the decision reads them
	auto pinned = [&](tref f) {
		if (pins.empty()) return f;
		trefs all = pins;
		all.push_back(f);
		return tau::build_wff_and(all);
	};
	auto sat = is_non_temp_nso_satisfiable<node>(pinned(ground));
	if (!sat.has_value()) {
		++memo.undecided;
		return tv::open;
	}
	if (!sat.value()) {
		++memo.decided;
		return tv::f;
	}
	// A constant without a value is one value for the whole run, not one
	// per comparison: the part is true when it holds for every value,
	// false when for none, and open otherwise.
	if (!tau::get(ground).find_top(is_uconst<node>)) {
		++memo.decided;
		return tv::t;
	}
	auto refuted = is_non_temp_nso_satisfiable<node>(
		pinned(tau::build_wff_neg(ground)));
	if (!refuted.has_value() || refuted.value()) {
		++memo.undecided;
		return tv::open;
	}
	++memo.decided;
	return tv::t;
}

// fm's value at step t of tr.
template <NodeType node>
tv eval(tref fm, int_t t, const trace<node>& tr, eval_memo& memo) {
	if (auto it = memo.find({ fm, t }); it != memo.end()) return it->second;
	const tv v = eval_step<node>(fm, t, tr, memo);
	memo[{ fm, t }] = v;
	return v;
}

} // namespace self_check_detail

/// What a self-check found against a realizable verdict: a clause the trace
/// violates, a run that stopped before the horizon, or a program that could
/// not be built. Each is Tau contradicting itself: the verdict promises a
/// program that keeps the specification, and the program built from it does
/// not. A time or memory limit the user set, met during the check, is no
/// finding: the check returns that limit's own error instead. Nor is a
/// program or a setting the program needs and the user has not set up
/// (missing_configuration): the check then leaves a warning. Nor is a
/// program of a conjunction of parts sharing no output, whose verdict the
/// parts decided, that `run` refuses (unsupported_operation: a program it
/// cannot express, or a game with no strategy that passes
/// ltl-verify-strategy) while the program of each part runs and keeps it:
/// a warning says that `run` refuses the program of the whole.
struct self_check_finding {
	/// true: the run stopped at @ref step; false: a clause is violated
	bool stopped = false;
	/// the step the run could not take (a stop only)
	int_t step = 0;
	/// a stop: why the step could not be taken; a violation: the text of
	/// the violated clause, with the run's length
	std::string text;
	/// a stop before the first step: the program could not be built
	bool not_made = false;
	/// a program not built because `run` refuted the specification (it is
	/// unsat, or unrealizable): the verdict T is then contradicted, not
	/// merely unchecked
	bool refuted = false;
	/// The finding as one sentence, as `ltl_self_check` returns it.
	std::string message() const {
		if (!stopped) return text;
		if (not_made) return "the synthesized program could not be "
			"built: " + text;
		return "the synthesized program could not run step "
			+ std::to_string(step) + ": " + text;
	}
	/// The internal error the finding makes of a realizable verdict: Tau
	/// contradicts itself, and the user is asked to report it. The error
	/// names a violated clause by its value (label::value, @ref text).
	std::string contradiction() const {
		const std::string what = !stopped
			? std::string("violates the specification when run")
			: not_made ? "could not be built: " + text
			: "could not run step " + std::to_string(step) + ": " + text;
		return "Tau contradicts itself: it found this specification "
			"realizable, but the program of that verdict " + what
			+ ". Please report this as a bug (self-check, "
			"--ltl-self-check-steps)";
	}
};

namespace self_check_detail {

/// Why a step failed, from its report: its last error, which says what
/// failed, after its first one, which is usually the cause (a value past
/// the range of a solver, say), when the two differ. Without an error, the
/// last warning; empty when there is neither.
inline std::string failure_text(const report& rep) {
	const auto& ns = rep.nodes();
	std::optional<size_t> first, last;
	for (size_t k = 0; k < ns.size(); ++k)
		if (is_error(ns[k].tag)) {
			if (!first) first = k;
			last = k;
		}
	if (!last)
		for (size_t k = ns.size(); k-- > 0; )
			if (is_warning(ns[k].tag)) return truncate_for_message(
				rep.format_message(k), 240);
	if (!last) return {};
	std::string out = truncate_for_message(rep.format_message(*last), 240);
	if (const std::string cause = truncate_for_message(
		rep.format_message(*first), 240); *first != *last && cause != out)
			out += " (first error: " + cause + ")";
	return out;
}

/// Whether @p rep, the report of a program `run` did not build, says that
/// `run` refuted the specification: its last error, the error of the call
/// that refused (the errors of its parts come before it), has code unsat or
/// says that the specification is unsat or unrealizable. An error before it
/// (a candidate rejected on the way, whose unsat error was kept) is not
/// that call's answer, and does not count.
inline bool refutes_specification(const report& rep) {
	const auto& ns = rep.nodes();
	for (size_t k = ns.size(); k-- > 0; ) {
		if (!is_error(ns[k].tag)) continue;
		if (ns[k].tag == code::unsat) return true;
		const std::string text = rep.format_message(k);
		return text.find("is unsat") != std::string::npos
			|| text.find("unrealizable") != std::string::npos;
	}
	return false;
}

/// Whether @p rep failed on a limit the user sets: time (an error with a
/// timeout, as a bounded call gives it, or a time budget that ran out), or
/// a time or memory limit of the command reached (the tree store counts
/// under the memory limit). Such a failure says nothing against the
/// verdict. A time budget is noted
/// only for a question past the time the user gave it (bv-solve-timeout);
/// a child that ended without an answer notes none and is an internal
/// error (bv_bounded_verdict).
template <NodeType node>
bool user_limit_met(const report& rep) {
	return report_has_attr(rep, label::timeout)
		|| !time_budget_exhausted().empty()
		|| limits_scope::reached() != limit_kind::none;
}

/// The warning of a check that stopped at @p step, before or during the
/// run, because the program needs @p what, which is not set up here.
inline std::string unchecked_for_configuration(int_t step,
	const std::string& what)
{
	std::string why = ": the program of this verdict needs " + what
		+ ", which is missing or not set up here";
	// what the nlang oracle lacks: its algebra is defunct, which the
	// warning says too
	if (what.rfind("nlang-", 0) == 0)
		why += "; " + std::string(messages::nlang_defunct);
	if (step == 0) return "the self-check did not run, so the verdict is "
		"not checked" + why;
	return "the self-check stopped at step " + std::to_string(step)
		+ ", so the verdict is checked on the steps before it only" + why;
}

/// The warning of a check that stopped at @p step, before or during the
/// run, because `run` refused a strategy whose encoding is too large to
/// execute (ltl_executable_max_depth, ltl_executable_max_width), for the
/// reason @p why (build_too_large).
inline std::string unchecked_for_size(int_t step, const std::string& why) {
	if (step == 0) return "the self-check did not run, so the verdict is "
		"not checked: " + why;
	return "the self-check stopped at step " + std::to_string(step)
		+ ", so the verdict is checked on the steps before it only: " + why;
}

/// The warning of a check that does not run because the formula looks
/// @p lookback steps back, as far as the @p steps steps of the check or
/// further.
inline std::string unchecked_for_lookback(int_t lookback, size_t steps) {
	auto counted = [](auto n) {
		return std::to_string(n) + (n == 1 ? " step" : " steps");
	};
	return "the self-check did not run, so the verdict is not checked: the "
		"formula looks " + counted(lookback) + " back, and the check runs "
		+ counted(steps) + "; set ltl-self-check-steps above "
		+ std::to_string(lookback) + " to check it";
}

/// The warning of a check that does not run because `run` has no program
/// for a specification that reads a stream at a fixed step before step 0, for the
/// reason @p why (stream_before_start_message).
inline std::string unchecked_for_start(const std::string& why) {
	return "the self-check did not run, so the verdict is not checked: "
		"`run` has no program for a specification that reads a stream at a fixed "
		"step before step 0 (" + why + ")";
}

/// Whether the build that @p rep reports was refused by `run`, as a program
/// it cannot express or a game with no strategy that passes
/// ltl-verify-strategy (call_ltlsynt): its last error, the error of the build itself (the
/// errors of its parts come before it), is code::unsupported_operation.
inline bool build_unsupported(const report& rep) {
	std::optional<code> last;
	for (const auto& n : rep.nodes())
		if (is_error(n.tag)) last = n.tag;
	return last == code::unsupported_operation;
}

/// Why the build or the step that @p rep reports was refused because the
/// encoding of its strategy is too large to execute
/// (ltl_executable_max_depth, ltl_executable_max_width): its last error has
/// code::out_of_range, and @p rep holds the refusal of the encoding
/// (strategy_refusal_in), whose reason is returned; empty otherwise. Read
/// from the report alone, so a refusal of another build, or of an encoding
/// a later one of this build replaced, is not taken for this one.
inline std::string build_too_large(const report& rep) {
	std::optional<code> last;
	for (const auto& n : rep.nodes())
		if (is_error(n.tag)) last = n.tag;
	if (last != code::out_of_range) return {};
	return strategy_refusal_in(rep);
}

/// Whether the verdict whose report is @p rep was decided part by part, on
/// the parts of its formula that share no output (decide_ltl_aba_parts,
/// which counts them as `ltl_compositional_parts`), and not as one game:
/// that count outside every rejected candidate, where a route that gave no
/// verdict is kept (append_rejected_candidate).
inline bool decided_by_parts(const report& rep) {
	const auto& ns = rep.nodes();
	// nodes are in pre-order: a parent comes before its children
	std::vector<bool> inside(ns.size(), false);
	for (size_t i = 0; i < ns.size(); ++i) {
		const auto& n = ns[i];
		inside[i] = (n.parent >= 0 && static_cast<size_t>(n.parent) < i
				&& inside[static_cast<size_t>(n.parent)])
			|| rep.str(n.key) == messages::rejected_candidate;
		if (!inside[i] && n.tag == code::info_count
			&& rep.str(n.key) == "ltl_compositional_parts") return true;
	}
	return false;
}

// The first clause of @p spec, the formula the decision decides, that the
// trace @p tr violates; nullptr when it violates none. The clauses are
// those the decision asks: @p spec split at the top-level conjunctions,
// disjunctions and parentheses as its skeleton splits them
// (ltl_skeleton_with_testers), each read from the step the decision starts
// it (skeleton_clause_start). No implicit always is read into @p spec: a
// bare top-level conjunct, and a formula whose only temporal operators are
// past ones, are read at their start. A formula without any temporal
// operator reads streams at fixed steps only (a time t outside every
// temporal operator is refused before) and is read at every step, which
// says the same. The trace of a run (ltl_self_check_finding) and that of an
// exported circuit (aiger_of) are read so.
template <NodeType node>
tref first_violated_clause(tref spec, const trace<node>& tr,
	eval_memo& memo)
{
	using tau = tree<node>;
	if (!tau::get(spec).find_top(is_temporal_quantifier<node>))
		spec = tau::build_wff_always(spec);
	// a top-level past operator over a future operand is asked where the
	// always part starts, as the decision asks it
	spec = root_past_over_future_at_always_start<node>(spec);
	std::function<tv(tref)> judge = [&](tref n) -> tv {
		const auto& t = tau::get(n);
		if (t.child_is(tau::wff_parenthesis)) return judge(t[0].first());
		if (t.child_is(tau::wff_and) || t.child_is(tau::wff_or)) {
			// a chain of one connective is walked with no frame per
			// link, as eval_step reads it
			const bool conj = t.child_is(tau::wff_and);
			tv v = conj ? tv::t : tv::f;
			trefs todo;
			for (size_t k = t[0].children_size(); k-- > 0; )
				todo.push_back(t[0].child(k));
			while (!todo.empty()) {
				poll_limits();
				tref cur = todo.back();
				todo.pop_back();
				const auto& c = tau::get(cur);
				if (c.child_is(conj ? tau::wff_and : tau::wff_or)) {
					for (size_t k = c[0].children_size(); k-- > 0; )
						todo.push_back(c[0].child(k));
					continue;
				}
				const tv x = judge(cur);
				v = conj ? tv_and(v, x) : tv_or(v, x);
			}
			return v;
		}
		const int_t start = skeleton_clause_start<node>(n);
		return start < tr.length ? eval<node>(n, start, tr, memo) : tv::open;
	};
	for (tref c : get_cnf_wff_clauses<node>(spec))
		if (judge(c) == tv::f) return c;
	return nullptr;
}

} // namespace self_check_detail

/**
 * @brief Open while a verdict is checked. The run of the check decides
 * verdicts of its own, such as whether a value of type tau is 0, and a check
 * of each of those would run a program that decides more of them: with a
 * specification that compares its own `this` with 0 the checks never end.
 * The verdicts asked inside a check are not checked.
 */
class self_check_scope {
	static int& depth() {
		static thread_local int d = 0;
		return d;
	}
public:
	self_check_scope() { ++depth(); }
	~self_check_scope() { --depth(); }
	self_check_scope(const self_check_scope&) = delete;
	self_check_scope& operator=(const self_check_scope&) = delete;
	/// Whether a check is under way.
	static bool running() { return depth() != 0; }
};

/**
 * @brief Run the program `run` makes of @p program for at most @p steps
 * steps on generated inputs and read each top-level clause of @p fm on the
 * trace.
 *
 * The program is made as `run` makes it: from the specification as written
 * (@p program; @p fm when null), through a `tau_spec` that keeps the
 * warm-ups it is written with, and the same interpreter. So the check plays
 * what `run` executes, part by part exactly when `run` plays the parts.
 * The compiled specification of a value of type tau, which `run` is never
 * given as such (it compiles the set of programs itself), is run from the prepared
 * formula through the formula overload of `get_interpreter`.
 *
 * Each input of a step takes `0` or `1` of its type (a qlt input the
 * point), drawn with a fixed seed, so a check is repeatable. The clauses
 * read are those of the formula the decision decides
 * (api::realizability_target_of), each from the step the decision starts
 * it (skeleton_clause_start, README "Lookback initialization").
 *
 * A run that stops before @p steps steps is a finding of its own: the
 * strategy the verdict promises could not be played on, so the verdict is
 * not confirmed. So is a program that cannot be built at all
 * (`get_interpreter` refuses @p program): a check that cannot start proves
 * nothing. A stopped run used to end the check with nothing found, which
 * let a realizable verdict through whose program `run` cannot execute.
 * One exception: when @p verdict_by_parts says that the verdict was
 * decided part by part, on the parts of the formula that share no output
 * (ltl_output_groups, decided_by_parts), and the program of the whole is
 * refused by `run` (its build ends with code::unsupported_operation: a
 * program it cannot express, or a game with no strategy that passes
 * ltl-verify-strategy), that refusal is no finding by itself: each part is
 * checked on a run of its own program instead, and with no finding in any,
 * a warning says that `run` refuses the program of the whole. A build that fails with any other code, or a verdict the whole
 * formula decided, is a finding as before.
 * The check finds nothing only when the run takes every step and violates
 * no clause, or when the program needs a program or a setting the user has
 * not set up (missing_configuration: a tool this build or installation
 * cannot start, such as ltlsynt missing from PATH or any tool without a
 * process model, or the API key of the nlang oracle), at its build or at a
 * step: the check cannot go on here, which shows nothing against the
 * verdict, and it leaves a warning that names what is missing. A clause the
 * steps taken before already violate is still a finding.
 *
 * A build or a step that fails on a time or memory limit the user set
 * (@ref self_check_detail::user_limit_met), the tree store counting under
 * the memory limit, is no finding: the program was not shown
 * wrong, so the result is an error carrying that limit's own report, unless
 * the steps taken before it already violate a clause.
 * Nor is a program refused because the encoding of its strategy is too
 * large to execute (ltl_executable_max_depth, ltl_executable_max_width,
 * build_too_large): the check does not run, or stops at the step that met
 * it, and a warning names the size.
 * A formula that looks back @p steps steps or more is not checked: the
 * clause that reads that far starts after the last step. A warning says so,
 * and the program is not built.
 * @param fm The formula whose verdict is checked.
 * @param steps The steps the run takes at most.
 * @param program The specification as written; @p fm when null.
 * @param verdict_by_parts Whether the verdict was decided part by part
 * (decided_by_parts).
 * @return The first clause the trace violates, else the run's stop;
 * nullopt when there is neither, when the check stopped for what is not
 * set up, or when it did not run for the lookback or for a read before
 * step 0; an error when a user
 * limit was met.
 */
template <NodeType node>
result<std::optional<self_check_finding>> ltl_self_check_finding(tref fm,
	size_t steps, tref program = nullptr, bool verdict_by_parts = false)
{
	using tau = tree<node>;
	using namespace self_check_detail;
	result<std::optional<self_check_finding>> r;
	const self_check_scope checking;
	const no_mealy_view as_run_plays;
	const htref keep_fm = tau::geth(fm);
	// What `run` reads: a spec, a formula, a term of type tau or a set of
	// programs. A parsed spec comes as `start`, which holds the spec.
	tref written = program ? program : fm;
	if (tau::get(written).is(tau::start)
		&& tau::get(written).child_is(tau::spec))
			written = tau::get(written).first();
	if (!tau::get(written).is(tau::spec) && !tau::get(written).is(tau::wff)
		&& !tau::get(written).is(tau::bf)) written = fm;
	// `run` refuses a specification that reads a fixed step before step 0,
	// which no run plays. A decision of such a formula is the zero test of a constant of
	// type tau, which reads that step as a value the system chooses before
	// the play: `run` has no program to check it on, and building one would
	// ask a game for a held copy of that step, whose step constraint does
	// not parse. That shows nothing against the verdict.
	std::string before_start = stream_before_start_message<node>(written);
	if (before_start.empty())
		before_start = stream_before_start_message<node>(fm);
	if (!before_start.empty()) {
		r.warning(unchecked_for_start(before_start));
		return r.with_value(std::nullopt);
	}
	tau_spec<node> run_spec;
	run_spec.add(written);
	// The program can decide the specification again: its normalization
	// trace, its strategy and its warnings are not the decision's, nor is
	// a counter-strategy an ltlsynt call of it finds on an abstraction
	// (ltl-witness, `explain`): the verdict checked here is a T, which
	// shows none.
	fixpoint_trace_scope no_trace(false);
	struct decision_output_scope {
		bool saved = std::exchange(ltl_decision_output_on, false);
		~decision_output_scope() { ltl_decision_output_on = saved; }
	} quiet_decision;
	ltl_witness_suppressed_scope quiet_witness(true);
	// the run's report is the check's own business. A program that cannot
	// be built is a check that cannot start, which proves nothing either:
	// a stop before the first step.
	// declared before the interpreter, which it outlives
	memory_streams_scope<node> memory_only;
	// the reason an encoding of this build is refused for its size
	struct not_executable_scope {
		not_executable_scope() { ltl_strategy_not_executable.clear(); }
		~not_executable_scope() { ltl_strategy_not_executable.clear(); }
		not_executable_scope(const not_executable_scope&) = delete;
		not_executable_scope& operator=(const not_executable_scope&)
			= delete;
	} not_executable;
	// The formula the decision decides, whose clauses are read on the
	// trace below. A clause starts at its deepest lookback, so where the
	// formula looks back as far as the check runs, or further, the clause
	// that does is never read. Then the check does not run, and its
	// program, whose cost grows with that lookback, is not built.
	auto target = api<node>::realizability_target_of(keep_fm->get());
	const htref keep_target = target.has_value() && target.value()
		? tau::geth(target.value()) : nullptr;
	if (keep_target) {
		const int_t lookback = body_max_lookback<node>(keep_target->get());
		if (lookback > 0 && static_cast<size_t>(lookback) >= steps) {
			r.warning(unchecked_for_lookback(lookback, steps));
			return r.with_value(std::nullopt);
		}
	}
	// The compiled specification of a value of type tau, with its hidden streams
	// (w_ps..., compile_program_set), is no text `run` is given: `run`
	// takes the set of programs and compiles it itself (make_interpreter),
	// and the tau_spec overload refuses the reserved prefix of the hidden
	// streams. Such a specification is run as the check ran it before: the
	// prepared formula through the formula overload.
	const bool compiled_program_set = tau::get(written).find_top(
		[](tref n) {
			return is_io_var<node>(n)
				&& is_program_set_stream(get_var_name<node>(n));
		}) != nullptr;
	// Where a set reads `this`, its program quotes the specification it plays.
	// The compiled one has no text to quote here, as `run` has it from the set
	// it is given: the run would stop at its first step, which shows nothing
	// against the verdict.
	if (compiled_program_set && tau::get(written).find_top([](tref n) {
		return is_io_var<node>(n) && get_var_name<node>(n) == "this"; }))
	{
		r.warning("the self-check did not run, so the verdict is not "
			"checked: the set of programs reads `this`, and the program "
			"of the verdict has no text of its own to give for it");
		return r.with_value(std::nullopt);
	}
	auto interp = compiled_program_set
		? api<node>::get_interpreter(fm, memory_only.options)
		: api<node>::get_interpreter(run_spec, memory_only.options);
	if (!interp.has_value()) {
		// a user limit met while the program was built shows nothing
		// against the verdict: the limit's own error is the answer
		if (user_limit_met<node>(interp.report())) {
			r.merge(std::move(interp));
			return r;
		}
		// a program or a setting the program needs that the user has not
		// set up: the check cannot run, which shows nothing against the
		// verdict
		if (auto what = missing_configuration(interp.report())) {
			r.warning(unchecked_for_configuration(0, *what));
			return r.with_value(std::nullopt);
		}
		// a strategy whose encoding is too large to execute
		// (ltl_executable_max_depth, ltl_executable_max_width): `run` refuses it with its size
		// rather than overflow the stack, which shows nothing against
		// the verdict either
		if (const std::string why = build_too_large(interp.report());
			!why.empty())
		{
			r.warning(unchecked_for_size(0, why));
			return r.with_value(std::nullopt);
		}
		self_check_finding not_made{ true, 0,
			failure_text(interp.report()) };
		// `run` refutes the specification with its own final error: of
		// code unsat (a refusal without a verdict leaves none), or saying
		// that it is unsat or unrealizable
		not_made.refuted = refutes_specification(interp.report());
		if (not_made.text.empty()) not_made.text = "no reason was given";
		not_made.not_made = true;
		// Parts that share no output are realizable each for itself
		// exactly when their conjunction is, and the verdict decides them
		// so (ltl_output_groups): a part with no game operator by the Tau
		// fixpoints, which read nodes the game does not, such as a data
		// quantifier over a fixed step. `run` plays such a part inside a
		// game part (make_interpreter), whose program may then be refused
		// where the program of each part is not. Each part is then
		// checked on a run of its own program: a finding of a part is the
		// finding, and with none the verdict stands, with a warning that
		// `run` cannot build the program of the whole.
		// Only a program `run` refuses (unsupported_operation, the code of
		// the build's own error, its last) of a verdict the parts decided
		// (decided_by_parts): one it cannot express, or one whose game as
		// a whole has no strategy that passes ltl-verify-strategy
		// (call_ltlsynt), while each part's own does. A refusal for
		// another reason, such as a game shown unrealizable or an internal
		// error, and a verdict the whole formula decided as one game, stay
		// a finding.
		static thread_local bool checking_parts = false;
		const trefs parts = verdict_by_parts && !checking_parts
			&& !compiled_program_set && keep_target
			&& build_unsupported(interp.report())
			&& realizability_has_game_operators<node>(keep_target->get())
				? ltl_output_groups<node>(keep_target->get()) : trefs{};
		if (parts.size() < 2) return r.with_value(std::move(not_made));
		struct parts_scope {
			parts_scope() { checking_parts = true; }
			~parts_scope() { checking_parts = false; }
		} by_parts;
		std::vector<htref> keep_parts;
		for (tref part : parts) keep_parts.push_back(tau::geth(part));
		for (const htref& part : keep_parts) {
			auto of_part = r.merge_take(ltl_self_check_finding<node>(
				part->get(), steps));
			// a user limit met in the check of a part: its own error
			if (!of_part) return r;
			if (*of_part) return r.with_value(std::move(*of_part));
		}
		r.warning("`run` refuses the program of the whole specification ("
			+ not_made.text + "); its "
			+ std::to_string(parts.size()) + " parts, which share no "
			"output, were each checked on a run of their own program");
		return r.with_value(std::nullopt);
	}
	// the strategies the run took from the verdict (data_game_reuse_scope)
	size_t reused = 0;
	for (const auto& n : interp.report().nodes())
		if (n.tag == code::info_count
			&& interp.report().str(n.key) == "data_games_reused")
				reused += static_cast<size_t>(n.value);
	if (reused) r.report().count("data_games_reused", reused);
	auto& i = interp.value();
	// the caller holds its trees as trefs, which a sweep would free, for this
	// check only: the factor is a session setting shared by every interpreter
	struct growth_factor_scope {
		double saved = interpreter<node>::gc_growth_factor;
		~growth_factor_scope() {
			interpreter<node>::gc_growth_factor = saved;
		}
	} keep_growth_factor;
	i.gc_growth_factor = 0.0;
	// nor the sweep a store near the memory limit forces: the store only
	// grows while the check runs, and the memory limit, under which it
	// counts, stops the command
	i.sweeps_near_memory_limit = false;
	i.announce_no_output = false;
	trace<node> tr;
	std::mt19937 rng(0x5e1fc4ec);
	// The values strictly between 0 and 1 an input of an atomless type
	// (sbf, qint, hsb, tau) is also drawn from, built once per type. With
	// 0 and 1 alone a strategy is never played on a value a two-element
	// algebra does not have: a branch on `i1 != 0 && i1 != 1`, a split of
	// an input, an output that must copy one of two distinct inputs. The
	// values are related as a strategy may tell them apart: m, a value
	// disjoint from m, a proper part of m, and one independent of m.
	// - sbf, qint, hsb: m the type's splitter of 1 (splitter_one), its
	//   complement, the type's own split of m, and m without that split.
	// - tau: literals over output streams of their own, kept as written:
	//   `{always o__chk1[t]:bv[1] = 0}:tau`, the same stream at 1 (no
	//   program realizes both), both streams at 0 (a proper part: fewer
	//   programs), and the second stream alone at 0. Each is realized by
	//   some program and not by every one. The streams are `:tau` when
	//   the build has no bv.
	// A value that cannot be built is left out; a type with none is drawn
	// at 0 and 1 only, as a finite type always is.
	std::map<size_t, std::vector<htref>> middles;
	auto middle_values = [&middles](size_t type)
		-> const std::vector<htref>&
	{
		if (auto it = middles.find(type); it != middles.end())
			return it->second;
		std::vector<htref>& out = middles[type];
		if (!pack_type_is_atomless<node>(type)) return out;
		tref type_tree = get_ba_type_tree<node>(type);
		auto keep = [&out, type](tref v) {
			if (!v || tau::get(v).get_ba_type() != type) return false;
			if (tau::get(v).equals_0() || tau::get(v).equals_1())
				return false;
			for (const htref& h : out) if (h->get() == v) return false;
			out.push_back(tau::geth(v));
			return true;
		};
		if (is_tau_type<node>(type)) {
			const std::string forms[] = {
				"always o__chk1[t]:S = 0",
				"always o__chk1[t]:S = 1",
				"always (o__chk1[t]:S = 0 && o__chk2[t]:S = 0)",
				"always o__chk2[t]:S = 0" };
			for (const char* s : { "bv[1]", "tau" }) {
				std::vector<tref> built;
				for (std::string f : forms) {
					for (size_t at; (at = f.find(":S")) != f.npos;)
						f.replace(at, 2, std::string(":") + s);
					// over the self-check's own output
					// streams o__chk<n>, ordinary streams a
					// user may name too (engine_streams.h)
					auto c = ba_constants<node>::get_input(
						"{" + f + "}", type_tree);
					if (!c.has_value()) break;
					built.push_back(build_bf_ba_constant<node>(
						c.value().first, type));
				}
				if (built.size() < std::size(forms)) continue;
				for (tref v : built) keep(v);
				break;
			}
			return out;
		}
		tref m = node::ba::splitter_one(type_tree);
		if (!keep(m)) return out;
		if (auto neg = normalize_ba<node>(tau::build_bf_neg(m));
			neg.has_value()) keep(neg.value());
		using tt = tau::traverser;
		tref held = tt(m) | tau::ba_constant | tt::ref;
		if (!held) return out;
		auto part = tau_splitter(tau::get(held));
		if (!part.has_value() || part.value() == m) return out;
		if (!keep(part.value())) return out;
		if (auto rest = normalize_ba<node>(tau::build_bf_and(m,
			tau::build_bf_neg(part.value()))); rest.has_value())
				keep(rest.value());
		return out;
	};
	// One input value, drawn from the seed: 0 or 1 of the type, and for an
	// atomless type also one of its middle values above. One number is
	// drawn per value whatever the type, and its lowest bit picks 0 or 1
	// as before, so the draws of the other inputs, and every draw of a
	// finite type, stay what they were. A qlt stream holds points, which
	// `run` reads a typed 0 or 1 as, while the algebra's 0 and 1 are the
	// empty set and the whole line, which no step of the program reads: a
	// qlt input takes the point.
	auto draw = [&rng, &middle_values](size_t type) -> tref {
		const auto drawn = rng();
		const bool one = drawn & 1;
		if (auto name = get_ba_type_name<node>(type);
			name.has_value() && (name.value() == "qlt"
				|| name.value() == ":qlt"))
		{
			auto c = ba_constants<node>::get_input(one ? "1" : "0",
				get_ba_type_tree<node>(type));
			if (c.has_value())
				return build_bf_ba_constant<node>(c.value().first, type);
		}
		// every other value of an atomless input is a middle one
		if (const auto& mid = middle_values(type);
			!mid.empty() && ((drawn >> 1) & 1))
				return mid[(drawn >> 2) % mid.size()]->get();
		return one ? tau::_1(type) : tau::_0(type);
	};
	// the step the run stopped at, and why
	std::optional<self_check_finding> stop;
	// the error of a user limit the run met, which ends it with no finding
	report limit;
	// the step that needed what the user has not set up, and its name,
	// which end the run with no finding
	std::optional<std::pair<int_t, std::string>> unset;
	// the step at which `run` refused a strategy whose encoding is too
	// large to execute (a revision or a reset encodes one), and why: no
	// finding either
	std::optional<std::pair<int_t, std::string>> too_large;
	auto stop_at = [&stop](int_t step, std::string why) {
		if (why.empty()) why = "the step gave no reason";
		stop = self_check_finding{ true, step, std::move(why) };
	};
	for (size_t k = 0; k < steps; ++k) {
		// the trees held here cannot survive a sweep, so the store only
		// grows: it counts under the memory limit of the command, which
		// stops the check as any work, with that limit's own error
		auto needed = api<node>::get_inputs_for_step(i);
		if (!needed.has_value()) {
			if (user_limit_met<node>(needed.report()))
				limit.append(std::move(needed.report()));
			else if (auto what = missing_configuration(needed.report()))
				unset.emplace(i.time_point, std::move(*what));
			else if (std::string why = build_too_large(needed.report());
				!why.empty())
					too_large.emplace(i.time_point, std::move(why));
			else stop_at(i.time_point, failure_text(needed.report()));
			break;
		}
		assignment<node> values;
		for (const auto& in : needed.value()) {
			tref var = nullptr;
			for (const auto& [v, _] : i.ctx.inputs)
				if (get_var_name<node>(v->get()) == in.name) {
					var = v->get();
					break;
				}
			if (!var) break;
			const size_t type = i.ctx.type_of(var);
			tref c = draw(type);
			values[build_in_var_at_n<node>(in.name,
				static_cast<int_t>(in.time_point), type)] = c;
			tr.values[{ in.name, static_cast<int_t>(in.time_point) }]
				= tau::geth(c);
		}
		// The inputs of the universe of programs that a compiled value of
		// type tau adds are asked of no caller. A program of the value
		// meets it on every path of them, so they are drawn as well.
		for (const auto& [v, _] : i.ctx.inputs) {
			const std::string& name = get_var_name<node>(v->get());
			if (!is_universe_input_name(name)) continue;
			const size_t type = i.ctx.type_of(v->get());
			tref c = draw(type);
			values[build_in_var_at_n<node>(name, i.time_point, type)] = c;
			tr.values[{ name, static_cast<int_t>(i.time_point) }]
				= tau::geth(c);
		}
		const int_t now = i.time_point;
		auto stepped = i.step(values);
		if (!stepped.has_value()) {
			if (user_limit_met<node>(stepped.report()))
				limit.append(std::move(stepped.report()));
			else if (auto what = missing_configuration(stepped.report()))
				unset.emplace(now, std::move(*what));
			else if (std::string why = build_too_large(stepped.report());
				!why.empty())
					too_large.emplace(now, std::move(why));
			else stop_at(now, failure_text(stepped.report()));
			break;
		}
		if (!stepped.value().first) {
			stop_at(now, "the step gave no outputs");
			break;
		}
		for (const auto& [out, val] : *stepped.value().first) {
			// a step also gives the uninterpreted constants it solved:
			// they are no value of a stream at a step
			tref key = tau::trim(out);
			if (!is_io_var<node>(key) || !is_io_initial<node>(key))
				continue;
			// The trace keeps the values the check gave the inputs. A
			// value a step reports under the name of an input is no
			// output of the program: taken, it would replace the input
			// the program read, and the clauses would be read on inputs
			// it never got, where a wrong program could pass.
			if (std::ranges::any_of(i.ctx.inputs, [&key](const auto& in) {
				return get_var_name<node>(in.first->get())
					== get_var_name<node>(key); }))
						continue;
			const int_t at = get_io_time_point<node>(key);
			if (at >= 0) tr.values[{ get_var_name<node>(out), at }]
				= tau::geth(val);
		}
		tr.length = now + 1;
	}
	// a stop is reported after the clauses: a clause the steps taken
	// already violate is the stronger finding. A user limit the run met
	// is no finding: its error is the answer. Nor is what the user has not
	// set up: a warning says so.
	auto stop_or_limit = [&]() -> result<std::optional<self_check_finding>> {
		if (limit.has_error()) {
			r.report().append(std::move(limit));
			return std::move(r);
		}
		if (unset) {
			r.warning(unchecked_for_configuration(unset->first,
				unset->second));
			return r.with_value(std::nullopt);
		}
		if (too_large) {
			r.warning(unchecked_for_size(too_large->first,
				too_large->second));
			return r.with_value(std::nullopt);
		}
		return r.with_value(std::move(stop));
	};
	if (tr.length == 0) return stop_or_limit();
	// An input the strategy never read leaves its outputs as they are for
	// any value of it, so it is drawn here; a clause over it is then read
	// like the others instead of staying open.
	for (const auto& [v, _] : i.ctx.inputs) {
		const std::string name = get_var_name<node>(v->get());
		if (name == "this") continue;
		const size_t type = i.ctx.type_of(v->get());
		for (int_t t = 0; t < tr.length; ++t)
			if (!tr.values.contains({ name, t }))
				tr.values[{ name, t }] = tau::geth(draw(type));
	}

	// The clauses as the decision asks them: those of the formula it
	// decides, split at the top-level conjunctions, disjunctions and
	// parentheses as its skeleton splits them (ltl_skeleton_with_testers),
	// each read from the step the decision starts it
	// (skeleton_clause_start). There every always statement of a clause is
	// in its one always part, one under `||` and a negated `sometimes`
	// included, so that part starts at the deepest lookback of them all,
	// with a pinned warm-up and the delay of a lowered forward read.
	// Without a future operator the formula is one invariant, and a bare
	// top-level conjunct beside one is an `always`.
	if (!target.has_value()) {
		// a user limit met here is no finding either
		if (user_limit_met<node>(target.report()) || limit.has_error()) {
			limit.append(std::move(target.report()));
			return stop_or_limit();
		}
		r.merge(std::move(target));
		return r;
	}
	// the decision gave the report of the same normalization
	tref spec = keep_target ? keep_target->get() : nullptr;
	if (spec && tau::get(spec).is(tau::spec))
		spec = tau::get(spec).find_top(is<node, tau::wff>);
	if (!spec) return stop_or_limit();
	// The run chose one value for each uninterpreted constant, and a
	// comparison is read with it (eval_step). Left free, a constant was
	// chosen anew in every comparison: `0 = <:c>` passed as satisfiable
	// beside the conjunct `<:c> = 1`, and under a negated `once` that read
	// as a violation of a specification the run keeps. The clauses and
	// their start steps are taken from the formula as decided: with the
	// values substituted first, `(H [t = 0] || F (<:c> != 0)) &&
	// G(<:c> = 0)` lost its future operator and its `H` was read at every
	// step.
	tr.constants = i.chosen_constants();
	eval_memo memo;
	// how many reads the check decided, and how many it could not
	auto counted = [&]() -> decltype(r)& {
		if (memo.decided)
			r.report().count("self_check_reads", memo.decided);
		if (memo.undecided) r.report().count(
			"self_check_reads_undecided", memo.undecided);
		return r;
	};
	if (tref c = first_violated_clause<node>(spec, tr, memo))
		return counted().with_value(self_check_finding{ false,
			tr.length,
			std::string("the run of ")
			+ std::to_string(tr.length) + " steps violates "
			+ truncate_for_message(TAU_TO_STR(c)) });
	counted();
	return stop_or_limit();
}

/**
 * @brief The finding of @ref ltl_self_check_finding as one sentence: the
 * violated clause, "the synthesized program could not run step N:
 * <reason>" for a run that stopped, or "the synthesized program could not
 * be built: <reason>" for one that could not start; nullopt when there is
 * none.
 */
template <NodeType node>
result<std::optional<std::string>> ltl_self_check(tref fm, size_t steps) {
	result<std::optional<std::string>> r;
	auto found = r.merge_take(ltl_self_check_finding<node>(fm, steps));
	if (!found) return r;
	if (!*found) return r.with_value(std::nullopt);
	return r.with_value((*found)->message());
}

/// Whether a T of @p fm is checked (@ref checked_realizable_verdict): the
/// check is on (`ltl-self-check-steps`), traces are infinite, @p fm reads a
/// stream, which a program runs, and no check is under way
/// (@ref self_check_scope).
template <NodeType node>
bool self_check_applies(tref fm) {
	using tau = tree<node>;
	if (!fm || !ltl_self_check_steps() || ltl_finite_semantics()
		|| self_check_scope::running())
		return false;
	// a stream may also be read inside a definition
	return tau::get(fm).find_top(is_child<node, tau::io_var>)
		|| tau::get(fm).find_top(is<node, tau::ref>);
}

/**
 * @brief @p verdict, an answer to "is @p fm realizable?", checked when it is
 * T: @ref ltl_self_check_finding runs the program `run` makes of
 * @p program (the specification as written; @p fm when null) and reads
 * @p fm's clauses on the trace. A violated clause, a run that stops before
 * its last step, or a program that cannot be built turns T into an internal
 * error: Tau contradicts itself (@ref self_check_finding::contradiction). A
 * time or memory limit the user set, met during the check, gives that
 * limit's own error. A program or a setting the program needs and the user
 * has not set up (missing_configuration) leaves the verdict as it is, with a
 * warning that it was not checked and why.
 *
 * A T that is the satisfiability of a specification reading no input,
 * taken because the LTL pipeline gave no verdict, rests on no strategy, and
 * `run` may have none to play (a data quantifier under a temporal
 * operator). @p by_satisfiability, asked only when the program of a T
 * cannot be built, says whether the T is such a one; its error (a user
 * limit met while asking) is the answer. A program that cannot
 * be built is then no finding: the verdict stands, with a warning that it
 * was not checked. A run that stops or breaks a clause still is one, and so
 * is a program that `run` does not build because it refutes the
 * specification (unsat, unrealizable): that contradicts the T.
 *
 * A second program that cannot be built is no contradiction: that of a verdict
 * decided part by part, on the parts of @p fm that share no output
 * (decided_by_parts), which `run` refuses (code::unsupported_operation).
 * The program of each part is then run instead, and with no finding in any
 * the T stands, with a warning that `run` refuses the program of the whole
 * (ltl_self_check_finding).
 *
 * Every answer T to realizability passes here, whatever decided it:
 * `realizable` on each of its routes and `sat`. So `sat` and `realizable` take the same check.
 *
 * Not checked: F, an error, `ltl-self-check-steps 0`, finite semantics
 * (a run reads infinite traces), a formula that reads no stream, which
 * no program runs, and, with a warning, one that looks back as many steps
 * as the check runs or more, or one that reads a stream at a fixed step
 * before step 0, which `run` refuses.
 */
template <NodeType node>
result<bool> checked_realizable_verdict(tref program, tref fm,
	result<bool>&& verdict,
	const std::function<result<bool>()>& by_satisfiability)
{
	if (!verdict.has_value() || !verdict.value()
		|| !self_check_applies<node>(fm))
			return std::move(verdict);
	// whether the parts decided the verdict, read from its own report
	const bool by_parts = self_check_detail::decided_by_parts(
		verdict.report());
	result<bool> r;
	r.merge(std::move(verdict));
	// The verdict's data game is won, but its strategy did not fit (the
	// open data_game_reuse_scope keeps what stopped it): the check has
	// nothing to play, and the verdict stands.
	if (const auto* games = won_data_games<node>())
		for (const auto& g : *games)
			if (!g.strategy && !g.unbuilt.empty()) {
				r.warning("the self-check did not run: the strategy of "
					"the data game that decided the verdict could not be "
					"built (" + g.unbuilt + ")");
				return r.with_assert_check_value(true);
			}
	// The scope closes before any return: a report leaving with r must
	// hold no open scope.
	auto sc = r.open("self-check");
	auto found = r.merge_take(ltl_self_check_finding<node>(fm,
		ltl_self_check_steps(), program, by_parts));
	sc.close();
	// a user limit met in the check: its own error
	if (!found) return r;
	// A finding is Tau contradicting itself: the program the verdict
	// promises breaks the specification, stops before the horizon, or
	// cannot be built (but for the program of the whole of a verdict the
	// parts decided, ltl_self_check_finding). There is no verdict to give,
	// and the user is asked to report it.
	auto taken_from_sat = [&by_satisfiability] {
		// asking may decide again: its trace and output, a
		// counter-strategy included, are not the verdict's
		fixpoint_trace_scope no_trace(false);
		struct decision_output_scope {
			bool saved = std::exchange(ltl_decision_output_on, false);
			~decision_output_scope() { ltl_decision_output_on = saved; }
		} quiet_decision;
		ltl_witness_suppressed_scope quiet_witness(true);
		return by_satisfiability();
	};
	if (*found && (*found)->not_made && !(*found)->refuted
		&& by_satisfiability)
	{
		auto from_sat = taken_from_sat();
		// a user limit met while asking: its own error
		if (!from_sat.has_value()) {
			r.merge(std::move(from_sat));
			return pass_on_no_verdict(r);
		}
		if (from_sat.value()) {
			r.warning("the self-check did not run, so the verdict is "
				"not checked: the verdict is the satisfiability of a "
				"specification that reads no input, and `run` has no "
				"program for it (" + (*found)->text + ")");
			return r.with_assert_check_value(true);
		}
	}
	if (*found && (*found)->stopped)
		return r.with_error(code::internal_error,
			(*found)->contradiction());
	if (*found)
		return r.with_error(code::internal_error,
			(*found)->contradiction(), {{label::value, (*found)->text}});
	return r.with_assert_check_value(true);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_SELF_CHECK_H__
