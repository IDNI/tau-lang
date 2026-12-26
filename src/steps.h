// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The numbers of steps: the step a read asks for, how far a formula reads, what a time
// constraint says at a step, a formula moved in time, and the steps of a run bound in
// turn. Included by tau_tree.tmpl.h.

#ifndef __IDNI__TAU__STEPS_H__
#define __IDNI__TAU__STEPS_H__

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "tau_tree.h"

namespace idni::tau_lang {

// The io_var helpers below expect the enclosing `variable` node whose
// first child is an `io_var` carrying an offset: x[3] addresses an
// absolute time point ("initial position"), x[t] the current step and
// x[t-N] a lookback of N steps ("shift").

// Accept either the `variable` node wrapping `io_var` (the documented
// contract below) or a bare `io_var` node directly -- mirroring is_io_var's
// own dual acceptance (tau_tree_queries.tmpl.h). Callers such as
// interpreter::prune_memory/step key their memory map by whatever shape a
// variable happens to have where it was captured (some already unwrapped
// to the bare `variable(io_var(...))` node, others still `bf`-wrapped) and
// use tau::trim() to peel one wrapper level before querying these helpers;
// that peels a `bf` wrapper down to `variable(io_var(...))` correctly, but
// over-strips an already-unwrapped `variable(io_var(...))` down to a bare
// `io_var(...)`. Normalizing here keeps both trimmed forms working.
template <NodeType node>
static tref io_var_node(tref v) {
	using tau = tree<node>;
	return tau::get(v).is(tau::io_var) ? v : tau::get(v).child(0);
}

/** @brief True iff @p io_var addresses an absolute (integer) time point. */
template <NodeType node>
bool is_io_initial(tref io_var) {
	return tree<node>::get(io_var_node<node>(io_var))[1][0].is_integer();
}

/** @brief True iff @p io_var's offset is a shift of the form t-N. */
template <NodeType node>
bool is_io_shift(tref io_var) {
	using tau = tree<node>;
	return tau::get(io_var_node<node>(io_var))[1][0].is(tau::shift);
}

/** @brief True iff @p io_var's offset is a shift of the form t+N. */
template <NodeType node>
bool is_io_ahead(tref io_var) {
	using tau = tree<node>;
	return tau::get(io_var_node<node>(io_var))[1][0].is(tau::fwd_shift);
}

/**
 * @brief Return the absolute time point of an initial-position variable.
 * Only valid when is_io_initial holds.
 */
template <NodeType node>
int_t get_io_time_point(tref io_var) {
	using tau = tree<node>;
	return tau::get(io_var_node<node>(io_var))[1][0].get_integer();
}

/**
 * @brief Read a node's inline payload as `int_t`.
 * The shift, time-point and capture-name payloads it reads are small
 * non-negative values, so one past `int_t`'s range is a caller bug.
 */
template <NodeType node>
int_t get_payload_int(const tree<node>& n) {
	const uint64_t payload = n.data();
	DBG(assert(payload <= static_cast<uint64_t>(
		std::numeric_limits<int_t>::max()));)
	return static_cast<int_t>(payload);
}

/**
 * @brief Return the lookback N of a shifted offset t-N. Only valid when
 * is_io_shift holds.
 */
template <NodeType node>
int_t get_io_shift(tref io_var) {
	return get_payload_int<node>(
		tree<node>::get(io_var_node<node>(io_var))[1][0][1]);
}

/**
 * @brief Return the lookback N for an offset of the form t-N, and 0 for
 * any other offset form (current step or absolute time point).
 */
template <NodeType node>
int_t get_io_var_shift(tref io_var) {
	// If there is a shift
	if (is_io_shift<node>(io_var)) return get_io_shift<node>(io_var);
	return 0;
}

// How far ahead the io variable `v` reads: k for `x[t+k]`, else 0.
template <NodeType node>
static int_t forward_offset(tref v) {
	const auto& off = tree<node>::get(io_var_node<node>(v))[1][0];
	return off.is(tree<node>::fwd_shift) ? get_payload_int<node>(off[1]) : 0;
}

// How far ahead of the current step the read @p x of a stream at a relative
// step is, negative for a step back.
template <NodeType node>
int_t steps_ahead(tref x) {
	return forward_offset<node>(x) - get_io_var_shift<node>(x);
}

// The step of the read @p v as its offset holds it (io_var_read_at).
template <NodeType node>
static tref step_of_read(tref v) {
	return tree<node>::get(io_var_node<node>(v))[1].first();
}

// The time variable that the read @p v at a relative step counts from.
template <NodeType node>
static tref time_of_read(tref v) {
	const tref at = step_of_read<node>(v);
	return is_io_shift<node>(v) || is_io_ahead<node>(v)
		? tree<node>::get(at).first() : at;
}

// The time variable of the first of @p rules that reads a stream at the step.
template <NodeType node>
tref time_variable_of(const trefs& rules) {
	using tau = tree<node>;
	for (tref f : rules)
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
			if (!is_io_initial<node>(v)) return time_of_read<node>(v);
	return nullptr;
}

// The time variable of the first relative io variable of `part`, `t` when
// it reads fixed positions only.
template <NodeType node>
static std::string relative_time_variable(tref part) {
	tref time = time_variable_of<node>(trefs{ part });
	return time ? get_var_name<node>(time) : "t";
}

// Test for a star on the read @p io_var. On a finite trace a positive
// comparison missing only starred reads is true, one missing only plain
// reads false. See guard_reads_outside_trace for mixed reads and
// start_reads_at_zero for the missing past on infinite traces.
template <NodeType node>
static bool is_weak_read(tref io_var) {
	using tau = tree<node>;
	const auto& off = tau::get(io_var_node<node>(io_var))[1];
	return off.children_size() > 1 && off[1].is(tau::weak_mark);
}

// The io variable `v` with `at` as the child of its offset. It keeps its
// direction, resolved or not: a spec is shifted while it is parsed, before
// resolve_io_vars stamps directions, and built as an output there, a delayed
// input was an output of the spec as written, to which `run` gave a stream of
// its own and a value at every step (interpreter::keep_written_outputs). It
// keeps the type written on it too, a child of its own until the types are
// inferred: the body of a constant is shifted before that.
template <NodeType node>
static tref io_var_read_at(tref v, tref at, const bool weak = false) {
	using tau = tree<node>;
	const auto& io = tau::get(io_var_node<node>(v));
	trefs ch = tau::get(v).get_children();
	ch[0] = tau::get(io.value, get_var_name_node<node>(v),
		weak ? tau::get(tau::offset, trefs{ at, tau::get(tau::weak_mark) })
			: tau::get(tau::offset, at));
	return tau::get(tau::get(v).value, ch);
}

// The step @p ahead steps after the one of the time variable @p time, before it when
// @p ahead is negative, as the offset of an io variable holds it (io_var_read_at).
template <NodeType node>
static tref step_after(tref time, const int_t ahead) {
	using tau = tree<node>;
	return ahead == 0 ? time : tau::get(ahead > 0 ? tau::fwd_shift : tau::shift,
		time, tau::get_num(static_cast<size_t>(std::abs(ahead))));
}

/**
 * @brief Return the largest lookback (get_io_var_shift) over @p io_vars,
 * 0 when none is shifted. With @p ignore_temps, streams whose name
 * begins with '_' (interpreter temporaries) are skipped.
 */
template <NodeType node>
int_t get_max_shift(const trefs& io_vars, bool ignore_temps = false) {
	int_t max_shift = 0;
	for (tref v : io_vars) {
		if (ignore_temps && get_var_name<node>(v)[0] == '_')
			continue;
		max_shift = std::max(max_shift, get_io_var_shift<node>(v));
	}
	return max_shift;
}

/**
 * @brief Return the deepest lookback of @p fm: the largest get_io_var_shift
 * over every io variable in it, nested temporal operators included.
 */
template <NodeType node>
int_t get_deepest_lookback(tref fm) {
	using tau = tree<node>;
	return get_max_shift<node>(
		tau::get(fm).select_top(is_child<node, tau::io_var>));
}

template <NodeType node>
static int_t max_forward_offset(tref part) {
	using tau = tree<node>;
	int_t ahead = 0;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>))
		ahead = std::max(ahead, forward_offset<node>(v));
	return ahead;
}

/**
 * @brief Return the largest absolute time point among the
 * initial-position variables of @p io_vars, or -1 when there is none.
 */
template <NodeType node>
int_t get_max_initial(const trefs& io_vars) {
	int_t max_init = -1;
	for (tref v : io_vars) {
		if (is_io_initial<node>(v)) {
			int_t init = get_io_time_point<node>(v);
			max_init = std::max(max_init, init);
		}
	}
	return max_init;
}

// The last fixed step @p f reads, -1 when it reads none.
template <NodeType node>
int_t last_fixed_step(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v))
			last = std::max(last, get_io_time_point<node>(v));
	return last;
}

// The steps relative to t that @p conjuncts read: the deepest lookback and
// lookahead of their strong reads, then of their weak reads. A read at a
// fixed step is no relative read. Two always bodies of one reach start and
// end at the same steps, under a decision that gives each body its own
// start as under one that merges them.
template <NodeType node>
static std::array<int_t, 4> relative_reach(const trefs& conjuncts) {
	using tau = tree<node>;
	std::array<int_t, 4> reach{};
	for (tref c : conjuncts)
		for (tref v : tau::get(c).select_top(
			is_child<node, tau::io_var>))
		{
			if (is_io_initial<node>(v)) continue;
			const size_t w = is_weak_read<node>(v) ? 2 : 0;
			reach[w] = std::max(reach[w],
				get_io_var_shift<node>(v));
			reach[w + 1] = std::max(reach[w + 1],
				forward_offset<node>(v));
		}
	return reach;
}

// The numeral of the time constraint @p c.
template <NodeType node>
int_t constraint_numeral(tref c) {
	using tau = tree<node>;
	const auto& t = tau::get(c);
	return get_payload_int<node>(
		t[0][0].is(tau::num) ? t[0][0] : t[0][1]);
}

/**
 * @internal
 * @brief Evaluate a constant-time constraint (e.g. `t <= 3`) at a concrete
 * time point.
 * @tparam node Tree node type.
 * @param constraint Constraint node comparing `t` against a fixed numeral
 * (`ctn_eq`, `ctn_neq`, `ctn_lt`, `ctn_lteq`, `ctn_gt`, or `ctn_gteq`);
 * must not be null.
 * @param time_point Concrete value substituted for `t`.
 * @return `true` if the constraint holds at `time_point`.
 * @endinternal
 *
 * @par Example
 * For the constraint `t <= 3`, `time_point = 2` evaluates `2 <= 3` and
 * returns `true`; `time_point = 5` evaluates `5 <= 3` and returns `false`.
 */
template <NodeType node>
bool ctn_holds_at(tref constraint, int_t time_point) {
	DBG(assert(constraint != nullptr);)
	using tau = tree<node>;
	using tt = tau::traverser;
	const auto& ctn = tau::get(constraint);
	tt t = ctn();
	const bool is_left = ctn[0][0].is(tau::num);
	const int_t condition = constraint_numeral<node>(constraint);

	if (t | tau::ctn_neq) return condition != time_point;
	if (t | tau::ctn_eq)  return condition == time_point;
	if (t | tau::ctn_gteq)
		return is_left ? condition >= time_point : time_point >= condition;
	if (t | tau::ctn_gt)
		return is_left ? condition > time_point : time_point > condition;
	if (t | tau::ctn_lteq)
		return is_left ? condition <= time_point : time_point <= condition;
	if (t | tau::ctn_lt)
		return is_left ? condition < time_point : time_point < condition;
	// The above is exhaustive for the possible children of a constraint;
	// the grammar admits only these kinds, so an unrecognized one is a
	// shape error caught in debug. Return false to keep the caller total.
	DBG(assert(false && "Unrecognized constraint kind");)
	return false;
}

// True when the constant-time constraint holds at some time point from
// @p start on. Each kind is constant past its numeral, so the start, the
// numeral and the point after both decide it.
template <NodeType node>
bool ctn_holds_from(tref constraint, int_t start) {
	const int_t c = constraint_numeral<node>(constraint);
	return ctn_holds_at<node>(constraint, start)
		|| (c >= start && ctn_holds_at<node>(constraint, c))
		|| ctn_holds_at<node>(constraint, std::max(start, c) + 1);
}

// The steps at which the time constraint @p c says something else than one step
// before, at most two of them: 3 for `[t >= 3]`, 4 for `[t > 3]`, both for `[t = 3]`.
template <NodeType node>
std::vector<int_t> constraint_changes(tref c) {
	const int_t n = constraint_numeral<node>(c);
	std::vector<int_t> at;
	for (int_t s : { n, n == std::numeric_limits<int_t>::max() ? n : n + 1 })
		if (s > 0 && (at.empty() || at.back() != s)
			&& ctn_holds_at<node>(c, s) != ctn_holds_at<node>(c, s - 1))
				at.push_back(s);
	return at;
}

// The last step at which a time constraint of @p f says something else than at the
// next one, -1 when each says the same at every step. A program that waits one step
// longer meets a goal beside it one step late.
template <NodeType node>
int_t last_constraint_change(tref f) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref c : tau::get(f).select_all(is<node, tau::constraint>))
		for (int_t s : constraint_changes<node>(c)) last = std::max(last, s - 1);
	return last;
}

// @p f with its time constraints decided at step @p t.
template <NodeType node>
tref constraints_at(tref f, int_t t) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>))
		values.emplace(c, tau::trim(ctn_holds_at<node>(c, t)
			? tau::_T() : tau::_F()));
	return values.empty() ? f : rewriter::replace<node>(f, values);
}

// The time variable of a constraint that counts from step 0 of the run, where
// the others of an update count from the step it takes effect at. In a formula
// decided or run from step 0 it says the same as they do.
inline constexpr std::string_view run_time_variable = "run";

// Time points are int_t. The temporal normalization makes time points as
// sums of the time points of a spec: the step after its last fixed step, a
// lookback past it, the step a search starts from. Each such sum is made in
// 64 bits and checked where it is made. A sum past the last time point an
// int_t holds is an error that names the time point needed, where the sum
// would wrap around to a negative time point and the search would go on
// from there.
inline constexpr int64_t last_time_point = std::numeric_limits<int_t>::max();

// Adds to @p m each time constraint of @p f on a clock whose step 0 is step -@p by of
// theirs: `[t > c]` as `[t > c + by]`, and `[c > t]` as `[c + by > t]`. An update moves
// onto the run's clock (by the step it takes effect at), and a revision onto its game's
// (by minus that step). A constraint whose numeral the move takes below 0 is constant
// from step 0 on: it is T or F. With @p update, @p f is an update moved onto the run's
// clock: its constraints on run_time_variable are there already, and become
// constraints on `t`.
template <NodeType node>
static void constraints_later(tref f, const int_t by, subtree_map<node, tref>& m,
	const bool update = false)
{
	using tau = tree<node>;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>)) {
		const auto& rel = tau::get(c)[0];
		const bool num_left = rel[0].is(tau::num);
		const int_t k = constraint_numeral<node>(c);
		const bool of_run = update
			&& rel[num_left ? 1 : 0].get_string() == run_time_variable;
		if (!of_run && k + by < 0) {
			m[c] = tau::trim(ctn_holds_at<node>(c, k + 1)
				? tau::_T() : tau::_F());
			continue;
		}
		tref num = tau::get_num(static_cast<uint64_t>(of_run ? k : k + by));
		tref var = of_run ? tau::get(tau::ctnvar, "t")
			: rel.child(num_left ? 1 : 0);
		m[c] = tau::get(tau::constraint, tau::get(rel.get_type(),
			num_left ? trefs{ num, var } : trefs{ var, num }));
	}
}

// An io_var of an input stream: marked as one, or, where no direction was
// set (a bare formula), named like one, as is_pure_input_atom reads it.
template <NodeType node>
static bool is_input_stream(tref v) {
	return io_var_direction<node>(tree<node>::trim(v)) == 1;
}

// The stream @p name of type @p type, an input or an output, at the fixed step @p n.
template <NodeType node>
tref stream_at_step(const auto& name, const size_t type, const bool input,
	const int_t n)
{
	return input ? build_in_var_at_n<node>(name, n, type)
		: build_out_var_at_n<node>(name, n, type);
}

// The stream @p name of type @p type, an input or an output, @p back steps before
// step t. It is built with the hooks on, whatever the caller has: only then does the
// node of the offset take the type of what is in it, and a read with that type is
// another tree than one without. So equal reads are equal trees.
template <NodeType node>
tref stream_steps_back(tref name, const size_t type, const bool input,
	const size_t back)
{
	use_hooks_guard<node> one_spelling(true);
	if (back == 0) return input ? build_in_var_at_t<node>(name, type)
		: build_out_var_at_t<node>(name, type);
	return input ? build_in_var_at_t_minus<node>(name, back, type)
		: build_out_var_at_t_minus<node>(name, back, type);
}

// The read @p v at the fixed step @p n instead.
template <NodeType node>
tref read_at_step(tref v, const int_t n) {
	return tree<node>::trim(stream_at_step<node>(get_var_name_node<node>(v),
		tree<node>::get(v).get_ba_type(), is_input_stream<node>(v), n));
}

// The read @p v @p back steps before step t instead.
template <NodeType node>
tref read_steps_back(tref v, const int64_t back) {
	DBG(assert(back >= 0);)
	return tree<node>::trim(stream_steps_back<node>(
		build_var_name<node>(get_var_name<node>(v)), find_ba_type<node>(v),
		is_input_stream<node>(v), static_cast<size_t>(back)));
}

// The read of the output @p name at the step at which @p v reads its stream.
template <NodeType node>
static tref read_of_output(tref v, const std::string& name) {
	using tau = tree<node>;
	trefs io = tau::get(io_var_node<node>(v)).get_children(),
		ch = tau::get(v).get_children();
	io[0] = build_var_name<node>(name);
	ch[0] = tau::get(node::output_variable(), io);
	return tau::get(tau::get(v).value, ch);
}

// @p f with each stream read v of it as @p to(v), where that is one.
template <NodeType node>
static tref with_reads(tref f, const auto& to) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (tref x = to(v)) m.emplace(v, x);
	return m.empty() ? f : rewriter::replace<node>(f, m);
}

// @p fm without the weak marks of those of its reads that @p those holds for.
template <NodeType node>
static tref strip_weak_marks(tref fm, const auto& those) {
	return with_reads<node>(fm, [&](tref v) {
		return is_weak_read<node>(v) && those(v)
			? io_var_read_at<node>(v, step_of_read<node>(v)) : nullptr; });
}

// Every relative read of `fm` moved `delta` steps later: x[t-j] becomes x[t-j+delta].
// The caller keeps every shift >= 0. The rest of the formula is rebuilt as the caller
// has the hooks.
template <NodeType node>
tref shift_io_vars(tref fm, int_t delta) {
	return with_reads<node>(fm, [&](tref v) { return is_io_initial<node>(v)
		? nullptr : read_steps_back<node>(v, get_io_var_shift<node>(v) - delta); });
}

// @p fm with its relative reads @p io_vars @p shift steps further back.
template <NodeType node>
tref shift_io_vars_in_fm(tref fm, const auto& io_vars, const int_t shift) {
	if (shift <= 0) return fm;
	subtree_map<node, tref> changes;
	for (tref v : io_vars) if (!is_io_initial<node>(v))
		changes[v] = read_steps_back<node>(v,
			int64_t{ get_io_var_shift<node>(v) } + shift);
	return rewriter::replace<node>(fm, changes);
}

// The instance at step @p t of @p f, which has no time constraint, read from
// step @p s >= t: a read x[t-k] is spelled x[t-(s-t+k)] and a read x[p] of a
// fixed step p <= s is spelled x[t-(s-p)]. The game reads it at step s, where every
// position it reads is known.
template <NodeType node>
tref read_from(tref f, int_t t, int_t s) {
	return with_reads<node>(f, [&](tref v) { return read_steps_back<node>(v,
		is_io_initial<node>(v) ? s - get_io_time_point<node>(v)
			: get_io_var_shift<node>(v) + (s - t)); });
}

// `part` read `delta` steps later: every relative io variable reads `delta`
// steps further back, `x[t+k]` becoming `x[t-(delta-k)]`, and every time
// constraint's numeral grows by `delta`. Fixed positions are kept.
//
// Only the step of a read changes: its time variable is the read's own
// node, spelled as it was. The parser and type inference leave the time
// variable of every offset untyped, while build_io_time_offset types it
// nat, and io variables are compared as whole trees (when atoms are merged
// or interned and when pairs of atoms are checked for consistency): a
// delayed `o1[t+1]` built as `o1[t:nat]` would be another variable than the
// formula's `o1[t]`, as a fixed position moved to step t or a held copy's
// definition reads it, and a contradiction between them would be missed.
// A read built with the nat time variable (such as the guard of a read past
// the end of a finite trace) keeps it, and so stays the variable that its
// definition reads.
template <NodeType node>
tref delay_part(tref part, int_t delta) {
	using tau = tree<node>;
	subtree_map<node, tref> m;
	for (tref v : tau::get(part).select_top(is_child<node, tau::io_var>)) {
		if (is_io_initial<node>(v)) continue;
		m[v] = io_var_read_at<node>(v, step_after<node>(
			time_of_read<node>(v), steps_ahead<node>(v) - delta));
	}
	constraints_later<node>(part, delta, m);
	return m.empty() ? part : rewriter::replace<node>(part, m);
}

// @p f on another clock: its time constraints alone (constraints_later).
template <NodeType node>
tref shift_time_constraints(tref f, const int_t by, const bool update = false) {
	if (!by && !update) return f;
	subtree_map<node, tref> moved;
	constraints_later<node>(f, by, moved, update);
	return moved.empty() ? f : rewriter::replace<node>(f, moved);
}

// @p f with each read of a fixed step x[n] as x[n+by], which can be before step 0.
template <NodeType node>
tref fixed_steps_moved(tref f, const int_t by) {
	using tau = tree<node>;
	subtree_map<node, tref> moved;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>))
		if (is_io_initial<node>(v))
			moved.emplace(v, read_at_step<node>(v, get_io_time_point<node>(v) + by));
	return rewriter::replace<node>(f, moved);
}

// The same, or nullptr where that takes a read before step 0, which is @p before then.
template <NodeType node>
tref fixed_steps_later(tref f, const int_t by, tref* before = nullptr) {
	using tau = tree<node>;
	const tref early = tau::get(f).find_top([by](tref v) {
		return is_child<node, tau::io_var>(v) && is_io_initial<node>(v)
			&& get_io_time_point<node>(v) + by < 0; });
	if (!early) return fixed_steps_moved<node>(f, by);
	if (before) *before = early;
	return nullptr;
}

// The update @p f on the clock of the run, which takes it at step @p at: step 0 of the
// update is that step, for its time constraints and its fixed steps alike. F when it
// reads a step before step 0 of the run, which is @p before then.
template <NodeType node>
tref on_run_clock(tref f, const int_t at, tref* before = nullptr) {
	f = shift_time_constraints<node>(f, at, true);
	if (at == 0) return f;
	f = fixed_steps_later<node>(f, at, before);
	return f ? f : tree<node>::_F();
}

// The refusal of moving @p f @p by steps later, as shift_time_constraints
// and fixed_steps_later do, when a fixed step or the numeral of a
// time constraint of @p f lands past the last time point Tau represents,
// where the sum would wrap around to a negative time point; nullopt when
// every one of them lands at or before it.
template <NodeType node>
std::optional<std::string> moved_past_last_time_point(tref f,
	const int_t by)
{
	int_t furthest = last_fixed_step<node>(f);
	for (tref c : tree<node>::get(f).select_all(is<node, tree<node>::constraint>))
		furthest = std::max(furthest, constraint_numeral<node>(c));
	if (furthest < 0 || int64_t{ furthest } + by <= last_time_point)
		return std::nullopt;
	return "the update needs time point " + std::to_string(int64_t{ furthest } + by)
		+ ", past " + std::to_string(last_time_point)
		+ ", the last one Tau represents";
}

// The conjunction of @p steps, which read io variables at fixed steps only, with all its
// reads bound in the order of a run: at each step the inputs for all values, and inside
// them the outputs for some. It is made from the latest step down. Each time a step is
// bound, @p after gets the formula and gives the one to go on with, for example its
// normal form, which reads only the earlier steps that a later one looks back to.
template <NodeType node>
result<tref> bound_by_steps(const trefs& steps,
	const std::function<result<tref>(tref)>& after)
{
	using tau = tree<node>;
	result<tref> r;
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
		TAU_TRY(fm, after(fm));
	}
	return r.with_value(fm);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__STEPS_H__
