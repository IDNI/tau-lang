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

#include <chrono>
#include <map>
#include <optional>
#include <random>
#include <string>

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
// user's own run wrote. Building an interpreter stores its remaps in the
// session's io context, so the context's own remaps are put back when the
// check ends, also on unwinding.
template <NodeType node>
struct memory_streams_scope {
	io_context<node>& ctx;
	input_streams_remap saved_inputs;
	output_streams_remap saved_outputs;
	interpreter_options options;
	memory_streams_scope()
		: ctx(*definitions<node>::instance().get_io_context()),
		saved_inputs(ctx.input_remaps), saved_outputs(ctx.output_remaps)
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
	~memory_streams_scope() {
		ctx.input_remaps = std::move(saved_inputs);
		ctx.output_remaps = std::move(saved_outputs);
	}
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
	case tau::wff_and: {
		tv v = tv::t;
		for (size_t i = 0; i < op.children_size(); ++i)
			v = tv_and(v, sub(i, t));
		return v;
	}
	case tau::wff_or: {
		tv v = tv::f;
		for (size_t i = 0; i < op.children_size(); ++i)
			v = tv_or(v, sub(i, t));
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
	case tau::wff_always: {
		for (int_t u = t; u < tr.length; ++u)
			if (sub(0, u) == tv::f) return tv::f;
		return tv::open;
	}
	case tau::wff_sometimes: {
		for (int_t u = t; u < tr.length; ++u)
			if (sub(0, u) == tv::t) return tv::t;
		return tv::open;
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

/**
 * @brief Run @p fm for at most @p steps steps on generated inputs and read
 * each top-level clause on the trace.
 *
 * Each input of a step takes `0` or `1` of its type, drawn with a fixed
 * seed, so a check is repeatable. A clause starts at its deepest lookback,
 * the `always` clauses at the deepest of theirs (README "Lookback
 * initialization").
 * @return The text of the first clause the trace violates, with the step
 * count, or nullopt when none is (also when @p fm cannot be executed: the
 * check then has nothing to say).
 */
template <NodeType node>
result<std::optional<std::string>> ltl_self_check(tref fm, size_t steps) {
	using tau = tree<node>;
	using namespace self_check_detail;
	result<std::optional<std::string>> r;
	const htref keep_fm = tau::geth(fm);
	// the run's report is the check's own business: a run that fails tells
	// nothing about the verdict
	// declared before the interpreter, which it outlives
	memory_streams_scope<node> memory_only;
	struct building_scope {
		building_scope() {
			ltl_self_check_building = true;
			ltl_self_check_game_too_large = false;
		}
		~building_scope() { ltl_self_check_building = false; }
	};
	auto interp = [&] {
		building_scope building;
		return api<node>::get_interpreter(fm, memory_only.options);
	}();
	if (ltl_self_check_game_too_large) {
		ltl_self_check_game_too_large = false;
		r.report().count("self_check_skipped", (size_t) 1);
		return r.with_value(std::nullopt);
	}
	if (!interp.has_value()) return r.with_value(std::nullopt);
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
	i.announce_no_output = false;
	trace<node> tr;
	std::mt19937 rng(0x5e1fc4ec);
	// A GR(1) strategy solves every step from its stages: its check runs
	// the steps gr1-timeout leaves time for, and reads them as the others.
	std::optional<std::chrono::steady_clock::time_point> until;
	if (gr1_timeout_param && i.plays_gr1())
			until = std::chrono::steady_clock::now()
				+ std::chrono::seconds(gr1_timeout_param);
	for (size_t k = 0; k < steps; ++k) {
		// near the node budget a step sweeps whatever gc_growth_factor says
		if (over_tref_soft_mark<node>()) break;
		if (until && std::chrono::steady_clock::now() > *until) {
			r.report().count("self_check_truncated", (size_t) 1);
			break;
		}
		auto needed = api<node>::get_inputs_for_step(i);
		if (!needed.has_value()) break;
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
			tref c = (rng() & 1) ? tau::_1(type) : tau::_0(type);
			values[build_in_var_at_n<node>(in.name,
				static_cast<int_t>(in.time_point), type)] = c;
			tr.values[{ in.name, static_cast<int_t>(in.time_point) }]
				= tau::geth(c);
		}
		const int_t now = i.time_point;
		auto stepped = i.step(values);
		if (!stepped.has_value() || !stepped.value().first) break;
		for (const auto& [out, val] : *stepped.value().first) {
			// a step also gives the uninterpreted constants it solved:
			// they are no value of a stream at a step
			tref key = tau::trim(out);
			if (!is_io_var<node>(key) || !is_io_initial<node>(key))
				continue;
			const int_t at = get_io_time_point<node>(key);
			if (at >= 0) tr.values[{ get_var_name<node>(out), at }]
				= tau::geth(val);
		}
		tr.length = now + 1;
	}
	if (tr.length == 0) return r.with_value(std::nullopt);
	// An input the strategy never read leaves its outputs as they are for
	// any value of it, so it is drawn here; a clause over it is then read
	// like the others instead of staying open.
	for (const auto& [v, _] : i.ctx.inputs) {
		const std::string name = get_var_name<node>(v->get());
		if (name == "this") continue;
		const size_t type = i.ctx.type_of(v->get());
		for (int_t t = 0; t < tr.length; ++t)
			if (!tr.values.contains({ name, t }))
				tr.values[{ name, t }] = tau::geth((rng() & 1)
					? tau::_1(type) : tau::_0(type));
	}

	// the clauses as tau reads them: without a future operator the formula
	// is one invariant, and a bare conjunct beside one is an `always`
	tref spec = keep_fm->get();
	if (tau::get(spec).is(tau::spec))
		spec = tau::get(spec).find_top(is<node, tau::wff>);
	if (!spec) return r.with_value(std::nullopt);
	// The run chose one value for each uninterpreted constant, and a
	// comparison is read with it (eval_step). Left free, a constant was
	// chosen anew in every comparison: `0 = <:c>` passed as satisfiable
	// beside the conjunct `<:c> = 1`, and under a negated `once` that read
	// as a violation of a specification the run keeps. The clauses and
	// their start steps are taken from the formula as written: with the
	// values substituted first, `(H [t = 0] || F (<:c> != 0)) &&
	// G(<:c> = 0)` lost its future operator and its `H` was read at every
	// step.
	tr.constants = i.chosen_constants();
	const bool has_future = tau::get(spec).find_top(
		is_future_temporal_quantifier<node>) != nullptr;
	trefs clauses = has_future ? get_cnf_wff_clauses<node>(spec)
		: trefs{ tau::build_wff_always(spec) };
	auto lookback = [](tref c) {
		return get_max_shift<node>(tau::get(c).select_top(
			is_child<node, tau::io_var>), true);
	};
	auto is_always = [&](tref c) {
		return tau::get(c).child_is(tau::wff_always)
			|| !tau::get(c).find_top(is_future_temporal_quantifier<node>);
	};
	int_t always_start = 0;
	for (tref c : clauses)
		if (is_always(c)) always_start = std::max(always_start, lookback(c));
	eval_memo memo;
	// how many reads the check decided, and how many it could not
	auto counted = [&]() -> decltype(r)& {
		if (memo.decided)
			r.report().count("self_check_reads", memo.decided);
		if (memo.undecided) r.report().count(
			"self_check_reads_undecided", memo.undecided);
		return r;
	};
	for (tref c : clauses) {
		tref clause = is_always(c) && !tau::get(c).child_is(tau::wff_always)
			? tau::build_wff_always(c) : c;
		const int_t start = is_always(c) ? always_start : lookback(c);
		if (start >= tr.length) continue;
		if (eval<node>(clause, start, tr, memo) == tv::f)
			return counted().with_value(std::string("the run of ")
				+ std::to_string(tr.length) + " steps violates "
				+ truncate_for_message(TAU_TO_STR(c)));
	}
	return counted().with_value(std::nullopt);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__LTL_SELF_CHECK_H__
