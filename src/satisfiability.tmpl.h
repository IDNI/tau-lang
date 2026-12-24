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

#include <atomic>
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

// Time points are int_t. The temporal normalization makes time points as
// sums of the time points of a spec: the step after its last fixed step, a
// lookback past it, the step a search starts from. Each such sum is made in
// 64 bits and checked where it is made. A sum past the last time point an
// int_t holds is an error that names the time point needed, where the sum
// would wrap around to a negative time point and the search would go on
// from there.
inline constexpr int64_t last_time_point = std::numeric_limits<int_t>::max();

/// How the refusal of a time point past last_time_point starts.
inline constexpr std::string_view no_time_point_words =
	"the search needs time point ";

/// The error for time point @p point, past the last one an int_t holds.
inline std::string no_time_point(int64_t point) {
	return std::string(no_time_point_words) + std::to_string(point)
		+ ", past " + std::to_string(last_time_point)
		+ ", the last one Tau represents";
}

/// Whether @p rep holds the refusal of a time point past last_time_point:
/// the spec asks a time point Tau does not represent, which is a refusal
/// of the spec, not a search that stopped without its result.
inline bool refused_time_point(const report& rep) {
	for (const auto& n : rep.nodes())
		if (n.tag == code::unsupported_operation
			&& rep.str(n.key).starts_with(no_time_point_words))
			return true;
	return false;
}

/// @p point as an int_t, or the error that names it when it is past the
/// last time point an int_t holds.
inline result<int_t> checked_time_point(int64_t point) {
	result<int_t> r;
	if (point > last_time_point)
		return r.with_error(code::unsupported_operation,
			no_time_point(point));
	return r.with_value(static_cast<int_t>(point));
}

/// When set, `print_fixpoint_info` writes to std::cerr instead of `LOG_INFO`.
inline static bool use_debug_output_in_sat = false;

/// Whether `print_fixpoint_info` prints in this process: the option
/// `benchmarks`, which these lines on the work of the engine belong to.
inline std::atomic<bool> fixpoint_lines_on = true;

/// Whether `print_fixpoint_info` prints: a check that a decision asks itself
/// (an overflow check, a subset of an unrealizable core) turns it off, so
/// the trace printed is the one of the formula decided.
inline thread_local bool fixpoint_trace_on = true;

/// Sets whether `print_fixpoint_info` prints, while alive.
struct fixpoint_trace_scope {
	explicit fixpoint_trace_scope(bool on)
		: saved(std::exchange(fixpoint_trace_on, on)) {}
	~fixpoint_trace_scope() { fixpoint_trace_on = saved; }
	fixpoint_trace_scope(const fixpoint_trace_scope&) = delete;
	fixpoint_trace_scope& operator=(const fixpoint_trace_scope&) = delete;
private:
	bool saved;
};

/// The fixpoint lines (message, result) a `fixpoint_trace_hold` keeps back
/// instead of printing; null when none is alive.
inline thread_local std::vector<std::pair<std::string, std::string>>*
	held_fixpoint_lines = nullptr;

/// Prints one fixpoint line, via `LOG_INFO` or std::cerr.
inline void emit_fixpoint_info(const std::string& message,
	const std::string& result)
{
	if (!use_debug_output_in_sat)
		LOG_INFO << "\n" << message << "\n" << result << "\n\n";
	else std::cerr << message << "\n" << result << "\n";
}

/// @p text with each whole stream name that @p renamed maps written as the
/// name it maps to: a name is a maximal run of letters, digits and `_`, so
/// `_f1` is not read inside `_f10`.
inline std::string rename_streams_in_text(const std::string& text,
	const std::map<std::string, std::string>& renamed)
{
	if (renamed.empty()) return text;
	auto word = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
	};
	std::string out;
	out.reserve(text.size());
	for (size_t i = 0; i < text.size(); ) {
		if (!word(text[i])) { out += text[i++]; continue; }
		size_t j = i;
		while (j < text.size() && word(text[j])) ++j;
		const std::string name = text.substr(i, j - i);
		const auto it = renamed.find(name);
		out += it != renamed.end() ? it->second : name;
		i = j;
	}
	return out;
}

/// While alive, keeps back the fixpoint lines `print_fixpoint_info` would
/// print. The interpreter builds the parts of a run one by one, and each
/// build names its flag streams from 0 (`_f0`, ...); the flags a part shares
/// with an earlier part are renamed apart only after its build
/// (keep_flags_apart). Holding its lines until then lets them name the
/// flags the run uses: `release` prints them with those renames, and the
/// destructor prints what is still held as it was built (a part whose build
/// failed is not renamed). Inside another hold, the lines go to it.
struct fixpoint_trace_hold {
	fixpoint_trace_hold() : saved(std::exchange(held_fixpoint_lines,
		&lines)) {}
	~fixpoint_trace_hold() {
		held_fixpoint_lines = saved;
		release({});
	}
	void release(const std::map<std::string, std::string>& renamed) {
		for (auto& [message, result] : lines) {
			std::string named = rename_streams_in_text(result,
				renamed);
			if (saved) saved->emplace_back(std::move(message),
				std::move(named));
			else emit_fixpoint_info(message, named);
		}
		lines.clear();
	}
	fixpoint_trace_hold(const fixpoint_trace_hold&) = delete;
	fixpoint_trace_hold& operator=(const fixpoint_trace_hold&) = delete;
private:
	std::vector<std::pair<std::string, std::string>> lines;
	std::vector<std::pair<std::string, std::string>>* saved;
};

// Why the searches of the temporal normalization end. `find_fixpoint_phi`,
// `find_fixpoint_chi` and the flag search of `to_unbounded_continuation`
// have no step cap of their own: they poll the user's time and memory
// limits (global_limits.h) once per step, and those are their only bounds.
//
// - Each fixpoint iterate is a formula over a fixed set of free variables:
//   the stream positions of one window of the always part, the positions
//   fixed by the specification and its uninterpreted constants. Its
//   parameters are the constants of the specification.
// - The phi iterates only strengthen (one more step to keep the always
//   part), the chi iterates only weaken (one more chance to force the flags
//   down) or, without flags, only strengthen. Each is the previous one under
//   a monotone operator, so the first iterate equivalent to the one before
//   is the fixpoint. The test is by meaning (`fixpoint_implies`), not by
//   text. An iterate that is the same tree as the one before is a fixpoint
//   without the test: the operator is a function of the iterate.
// - Both searches normalize each iterate, so it speaks about the state
//   alone, and a step costs what the state costs, not what the steps
//   before it cost. Once the normalizer keeps a quantifier of a phi
//   iterate, find_fixpoint_phi builds the later iterates without
//   normalizing them: each would hold that quantifier again, under one
//   more.
// - Every built-in type except nlang has finitely many sets definable over
//   a fixed number of variables with finitely many constants: bv and Bool
//   are finite; sbf, tau, qint and hsb are countable atomless Boolean
//   algebras; a qlt variable is a point of the dense order of the
//   rationals. Their theories are omega-categorical, so by
//   Ryll-Nardzewski a monotone chain of such sets becomes constant, and the
//   search ends. The same argument proves the data game's fixpoints end.
// - The flag search ends within the step count of chi past the anchor of
//   chi_inf, as the comment before it says. Once the flags can be forced
//   down by a step they can by every later step, so it bisects to the
//   first such step, which is the step trying each one in turn finds.
//
// The argument needs a fixpoint confirmed by meaning. An undecided
// implication stops find_fixpoint_phi with an error. find_fixpoint_chi
// takes another step instead: its iterates form a monotone chain, so a
// later implication decided true, or an iterate that is the same tree as
// an earlier one (every iterate between them is then equivalent to it),
// confirms the fixpoint as well; the user's limits bound a chain whose
// implications all stay undecided.
//
// The number of steps can still be large: a bv[N] counter takes one step
// per value. A reader of the verdict alone asks the direct fixpoint route
// first (clause_verdict_without_continuation). nlang decides its atoms by a
// language model, whose answers need not form a theory, so for nlang the
// limits are the bound.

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
	uint64_t seed = 0;
	auto mix = [&seed](uint64_t v) {
		seed ^= v + grcprime + (seed << 6) + (seed >> 2);
	};
	mix(preprocessing);
	// the hooks of the backward walk of continuation_use::verdict
	mix(static_cast<uint64_t>(continuation_schedule_mode));
	mix(static_cast<uint64_t>(continuation_schedule_min_run));
	mix(static_cast<uint64_t>(continuation_schedule_short_gap));
	mix(static_cast<uint64_t>(continuation_schedule_max_entries));
	return ltl_verdict_budget_fingerprint(
		ba_options_fingerprint(seed));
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

/**
 * @internal
 * @brief Print a diagnostic message describing a fixpoint computation's
 * outcome, if diagnostic output was requested.
 * @param message Human-readable description of what was computed (e.g. how
 * many steps a fixpoint search took).
 * @param result Printed form of the resulting formula.
 * @param output When `false`, this call is a no-op.
 * @endinternal
 *
 * @par Example
 * Calling `is_tau_formula_sat<node_t>(spec, 0, true)` (note the `output =
 * true` argument) propagates `output` down into `transform_to_execution`
 * and then into `always_to_unbounded_continuation`, which calls
 * `print_fixpoint_info("Temporal normalization of always specification
 * reached fixpoint after 3 steps, yielding the result: ", TAU_TO_STR(res),
 * true)`, printing that message either via `LOG_INFO` or `std::cerr`
 * depending on the `use_debug_output_in_sat` flag. With the default
 * `output = false` (as used by every example above), the call does
 * nothing, and so it does inside a `fixpoint_trace_scope` that turns the
 * trace off and while `fixpoint_lines_on` is off.
 */
inline void print_fixpoint_info(const std::string& message,
	const std::string& result, const bool output)
{
	if (!output || !fixpoint_trace_on || !fixpoint_lines_on) return;
	// a part being built prints its lines once its flags are renamed
	if (held_fixpoint_lines) {
		held_fixpoint_lines->emplace_back(message, result);
		return;
	}
	emit_fixpoint_info(message, result);
}

/**
 * @internal
 * @brief Compute the greatest constant time point among the constant-time
 * (initial-condition) IO variables in @p io_vars.
 * @tparam node Tree node type.
 * @param io_vars IO variable nodes to inspect (may mix constant-time and
 * relative-time variables).
 * @return The largest constant time point found, or `0` if none exist.
 * @endinternal
 *
 * @par Example
 * Given `io_vars = { o1[0], o1[2], i1[t] }` (`i1[t]` is a relative-time
 * variable, not a constant-time one, so `is_io_initial` excludes it),
 * `get_lookback_after_normalization<node>(io_vars)` returns `2`, the
 * largest constant time point among the remaining `o1[0]` and `o1[2]`.
 */
template <NodeType node>
int_t get_lookback_after_normalization(const trefs& io_vars) {
	int_t max_lookback = 0;
	for (tref v : io_vars) if (is_io_initial<node>(v)) {
		int_t lookback = get_io_time_point<node>(v);
		max_lookback = std::max(max_lookback, lookback);
	}
	return max_lookback;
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
	int_t shift = get_io_var_shift<node>(io_var);
	size_t type = tau::get(io_var).get_ba_type();
	// The input/output data bit is assigned while parsing a *spec*; it is not
	// derived from the `i`/`o` name prefix. An unclassified variable is an
	// error.
	if (tau::get(io_var).is_input_variable())
		return r.with_value(tau::trim(build_in_var_at_n<node>(
			get_var_name_node<node>(io_var), time_point - shift, type)));
	if (tau::get(io_var).is_output_variable())
		return r.with_value(tau::trim(build_out_var_at_n<node>(
			get_var_name_node<node>(io_var), time_point - shift, type)));
	DBG(assert(false && "transform_io_var: io_var is neither input nor output");)
	return r.with_error(code::internal_error,
		"the io variable is classified neither as input nor as output; "
		"the in/out bit comes from spec parsing, not from the name prefix",
		{{label::value, truncate_for_message(TAU_TO_STR(io_var))}});
}

/**
 * @internal
 * @brief The shared body of `existentially_quantify_output_streams`
 * (@p outputs true: `ex` over the output streams) and
 * `universally_quantify_input_streams` (@p outputs false: `all` over the
 * input streams).
 * @endinternal
 */
template <NodeType node, bool outputs>
tref quantify_streams_at(tref fm, const trefs& io_vars, int_t time_point,
	const auto& initials)
{
	using tau = tree<node>;
	subtree_set<node> cache;
	for (tref io_var : io_vars) {
		// An io_var classified as neither (see transform_io_var) would be
		// quantified as the other direction; make that loud instead of
		// defaulting silently.
		DBG(assert(tau::get(io_var)[0].is_input_variable()
			|| tau::get(io_var)[0].is_output_variable());)
		// Skip the streams of the other direction
		if constexpr (outputs) {
			if (tau::get(io_var)[0].is_input_variable()) continue;
		} else if (tau::get(io_var)[0].is_output_variable()) continue;
		// Skip initial conditions
		if (is_io_initial<node>(io_var)) continue;
		// Do not quantify time steps which are predefined by initial conditions
		if (initials.contains({
			get_var_name<node>(io_var), time_point })) continue;
		size_t type = tau::get(io_var).get_ba_type();
		tref name = get_var_name_node<node>(io_var);
		tref var = tau::trim(outputs
			? build_out_var_at_n<node>(name, time_point, type)
			: build_in_var_at_n<node>(name, time_point, type));
		// The bound variables are the stream positions themselves, not
		// renamed (see existentially_quantify_output_streams)
		if (cache.emplace(var).second) fm = outputs
			? tau::build_wff_ex(var, fm, false)
			: tau::build_wff_all(var, fm, false);
	}
	return fm;
}

/**
 * @internal
 * @brief Prefix @p fm with `ex` quantifiers over every output stream at
 * @p time_point — the output half of the time-compatible quantification
 * pattern (see README.md, "Satisfiability and execution").
 *
 * Constant-time (initial-condition) variables in @p io_vars are skipped,
 * as are streams whose value at @p time_point is predefined by
 * @p initials; each remaining output stream name is quantified once.
 * The bound variables are not renamed: they are the stream positions at
 * @p time_point themselves, which the fixpoint searches bind after moving
 * the state one step forward (`quantified_next_state`).
 * @tparam node Tree node type.
 * @param fm Formula to quantify.
 * @param io_vars IO variable nodes of the surrounding formula.
 * @param time_point Time step whose output values are quantified.
 * @param initials Set of `(variable name, time point)` pairs predefined
 * by explicit initial conditions.
 * @return @p fm wrapped in one `ex o[time_point]` per output stream.
 * @endinternal
 */
template <NodeType node>
tref existentially_quantify_output_streams(tref fm, const trefs& io_vars,
                                int_t time_point, const auto& initials)
{
	return quantify_streams_at<node, true>(fm, io_vars, time_point, initials);
}

/**
 * @internal
 * @brief Prefix @p fm with `all` quantifiers over every input stream at
 * @p time_point — the input half of the time-compatible quantification
 * pattern, dual to `existentially_quantify_output_streams`.
 *
 * Constant-time (initial-condition) variables in @p io_vars are skipped,
 * as are streams whose value at @p time_point is predefined by
 * @p initials; each remaining input stream name is quantified once, and
 * the bound variables are not renamed, as in
 * `existentially_quantify_output_streams`. Applied after that function
 * (`quantified_next_state`), so the `all` binders end up outermost:
 * `all i[n] ex o[n] ...`.
 * @tparam node Tree node type.
 * @param fm Formula to quantify.
 * @param io_vars IO variable nodes of the surrounding formula.
 * @param time_point Time step whose input values are quantified.
 * @param initials Set of `(variable name, time point)` pairs predefined
 * by explicit initial conditions.
 * @return @p fm wrapped in one `all i[time_point]` per input stream.
 * @endinternal
 */
template <NodeType node>
tref universally_quantify_input_streams(tref fm, const trefs& io_vars,
					int_t time_point, const auto& initials)
{
	return quantify_streams_at<node, false>(fm, io_vars, time_point, initials);
}

// `ctn_holds_at` as a constant of the decision's Boolean carrier type: `1`
// when @p constraint holds at @p time_point, `0` otherwise.
template <NodeType node>
tref calculate_ctn(tref constraint, int_t time_point) {
	const size_t type = get_ba_type_id<node>(bool_carrier_type<node>());
	return ctn_holds_at<node>(constraint, time_point)
		? tree<node>::_1(type) : tree<node>::_0(type);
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

/**
 * @internal
 * @brief Check whether @p time_point still lies in the "initial phase" of a
 * constant-time constraint, i.e. before the point at which its associated
 * flag stream (built by `transform_ctn_to_streams`) has stabilized and no
 * longer needs an explicit initial condition.
 * @tparam node Tree node type.
 * @param constraint Constraint node, already reduced to one of `ctn_lt`,
 * `ctn_lteq`, `ctn_gt`, or `ctn_gteq` (equality/inequality constraints must
 * already have been converted before calling this).
 * @param time_point Time step to check.
 * @return `true` if `time_point` is still within the constraint's initial
 * phase.
 * @endinternal
 *
 * @par Example
 * For the constraint `t <= 3` (`ctn_lteq`, condition `3`),
 * `is_initial_ctn_phase` returns `true` while `3 + 1 >= time_point`, i.e.
 * for `time_point` in `{0, 1, 2, 3, 4}`, and `false` for `time_point >=
 * 5`.
 */
template <NodeType node>
bool is_initial_ctn_phase(tref constraint, int_t time_point) {
	using tau = tree<node>;
	const auto& ctn = tau::get(constraint);
	const int_t condition = ctn[0][0].is(tau::num)
		? get_payload_int<node>(ctn[0][0])
		: get_payload_int<node>(ctn[0][1]);

	// At this point the equality and inequality constraints should have been converted
	auto t = ctn();
	DBG(assert(!(t | tau::ctn_neq) && !(t | tau::ctn_eq));)

	// Unlike calculate_ctn, which branches on whether the numeral is the left
	// or the right operand, the tests below are deliberately side-agnostic.
	// The initial phase is "up to and including the time point at which the
	// flag stream has settled", and that point depends only on `condition`,
	// not on the direction of the comparison: `c >= t` settles at t = c and
	// `t >= c` settles at t = c as well (the flag is constant on either side
	// of c), so both are covered by `condition >= time_point`; `c > t` and
	// `t > c` likewise both settle one step later, hence the `+ 1`. The bound
	// is intentionally an over-approximation -- an extra initial condition is
	// harmless, a missing one is not.
	if (t | tau::ctn_gteq) return condition >= time_point;
	if (t | tau::ctn_gt)   return condition + 1 >= time_point;
	if (t | tau::ctn_lteq) return condition + 1 >= time_point;
	if (t | tau::ctn_lt)   return condition >= time_point;

	// The above is exhaustive for the possible children of a constraint;
	// the grammar admits only these kinds.
	DBG(assert(false && "Unrecognized constraint kind");)
	return false;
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
 * @brief Move every constant-time IO variable of @p fm whose time point is at
 * least @p from by @p delta steps.
 *
 * Variables below @p from (initial conditions) stay put. All occurrences are
 * replaced at once, so a variable moved onto the time point of another one
 * is not moved again.
 * @tparam node Tree node type.
 * @param fm Formula whose IO variables all refer to constant time points.
 * @param from Smallest time point that moves.
 * @param delta Number of steps to move by; may be negative.
 * @return @p fm with the moved variables.
 * @endinternal
 */
template <NodeType node>
tref shift_state_io_vars(tref fm, int_t from, int_t delta) {
	using tau = tree<node>;
	subtree_map<node, tref> changes;
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		DBG(assert(is_io_initial<node>(v));)
		const int_t tp = get_io_time_point<node>(v);
		if (tp < from || changes.contains(v)) continue;
		const size_t type = tau::get(v).get_ba_type();
		tref name = get_var_name_node<node>(v);
		changes.emplace(v, tau::trim(tau::get(v).is_input_variable()
			? build_in_var_at_n<node>(name, tp + delta, type)
			: build_out_var_at_n<node>(name, tp + delta, type)));
	}
	return rewriter::replace<node>(fm, changes);
}

/**
 * @internal
 * @brief The part of a step of the fixpoint searches that comes from the
 * iterate before: @p prev, a formula over the state that ends just before
 * @p next_point, moved one step forward and quantified at @p next_point,
 * `all i[next_point] ex o[next_point] prev'`.
 *
 * The state is every stream position from @p first_state (the time point
 * minus the lookback) to the one before @p next_point; @p prev speaks
 * about it, the initial conditions before it and the uninterpreted
 * constants. Its positions move one step (`shift_state_io_vars`), and the
 * positions that move to @p next_point are then bound.
 * `find_fixpoint_phi` and `find_fixpoint_chi` conjoin the result with the
 * step at the time point before @p next_point and normalize it, so every iterate is a formula over the state alone and
 * does not grow with the number of steps. An iterate `find_fixpoint_phi`
 * leaves unnormalized also binds positions from @p next_point on; they
 * move with the state, so they stay apart from the positions bound here.
 * @tparam node Tree node type.
 * @param prev Iterate over constant time points.
 * @param io_vars IO variable nodes of the step.
 * @param initials Set of `(variable name, time point)` pairs predefined
 * by explicit initial conditions (not quantified).
 * @param first_state First time point of the state.
 * @param next_point The time point after the state, checked by the caller.
 * @return The moved and quantified @p prev.
 * @endinternal
 */
template <NodeType node>
tref quantified_next_state(tref prev, const trefs& io_vars,
	const auto& initials, int_t first_state, int_t next_point)
{
	tref next = shift_state_io_vars<node>(prev, first_state, 1);
	next = existentially_quantify_output_streams<node>(
		next, io_vars, next_point, initials);
	return universally_quantify_input_streams<node>(
		next, io_vars, next_point, initials);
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
 * @brief Check whether a fully time-instantiated "run" (a formula built
 * from IO variables at constant time points only, as produced by repeated
 * `fm_at_time_point` calls) is satisfiable under time-compatible
 * quantification, i.e. all input streams universally and all output
 * streams existentially quantified in increasing time order.
 *
 * This method is designed to be called on the output of
 * `find_fixpoint_phi`/`find_fixpoint_chi` when the run was started at the
 * earliest well-defined time point.
 * @tparam node Tree node type.
 * @param fm Formula consisting solely of IO variables at constant time
 * points.
 * @return `true` if the time-compatibly quantified formula is satisfiable
 * (short-circuiting to `true`/`false` immediately if `fm` is already `T`
 * or `F`); an error when @p fm is null or a normalization fails.
 * @endinternal
 *
 * @par Example
 * `always_to_unbounded_continuation` builds up a `run` formula by
 * conjoining successive `fm_at_time_point<node>(ubd_ctn, io_vars, t)`
 * instantiations and calls `is_run_satisfiable<node>(run)` after 1, 2, 4,
 * ... steps and after the last one, which alone decides. For the always-part of
 * the test case "smaller_lookback_one_st" of
 * tests/integration/satisfiability/test_integration-satisfiability-bool.cpp
 * (`o1[t] = o1[t-1] && o1[t-1] = 1`), the run instantiated at times 0 and
 * 1 (`o1[0] = 1 && (o1[1] = o1[0] && o1[0] = 1)`) is satisfiable, since an
 * output stream constantly equal to `1` exists; for the always-part of
 * "equal_lookback_one_st" (`o1[t-1] = 0`) combined with a run step
 * that additionally forces `o1[t] = 1`, no such assignment exists and
 * `is_run_satisfiable` returns `false`.
 */
template <NodeType node>
result<bool> is_run_satisfiable(tref fm) {
	result<bool> r;
	using tau = tree<node>;

	LOG_TRACE << "is_run_satisfiable/fm: " << LOG_FM(fm);

	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}

	const auto& t = tau::get(fm);
	if (t.equals_F()) { return r.with_assert_check_value(false); }
	if (t.equals_T()) { return r.with_assert_check_value(true); }

	const trefs& free_io_vars = t.get_free_vars();
	// TODO: filter free_io_vars instead of searching whole formula again
	trefs io_vars = t.select_top(is_child<node, tau::io_var>);
	std::sort(io_vars.begin(), io_vars.end(), constant_io_comp<node>);

	// All io_vars in fm have to refer to constant time positions
	DBG(assert(std::all_of(io_vars.begin(), io_vars.end(),
		[](tref el) { return is_io_initial<node>(el); }));)

	auto sat_fm = fm;
	while (!io_vars.empty()) {
		if (!tau::contains_subtree(free_io_vars, io_vars.back())) {
			io_vars.pop_back();
			continue;
		}
		if (tau::get(io_vars.back())[0].is_input_variable())
			sat_fm = tau::build_wff_all(
				io_vars.back(), sat_fm, false);
		else sat_fm = tau::build_wff_ex(
			io_vars.back(), sat_fm, false);
		io_vars.pop_back();
	}

	LOG_DEBUG << "Run with inputs universally and outputs existentially "
		"quantified in time order: " << LOG_FM(sat_fm);

	TAU_TRY(tref sat_normed, normalize_non_temp<node>(sat_fm));
	TAU_TRY(bool sat, is_non_temp_nso_satisfiable<node>(sat_normed));
	r = sat;
	LOG_TRACE << "is_run_satisfiable/result: " << LOG_VAL(sat);

	DBG(assert(r.is_well_formed());)
	return r;
}

/**
 * @internal
 * @brief `is_run_satisfiable` for a run given as the conjunction of
 * @p steps, deciding the time-compatible quantification one time point at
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

/** @internal @copydoc get_uninterpreted_constants_constraints @endinternal */
template <NodeType node>
result<tref> get_uninterpreted_constants_constraints(tref fm, trefs& io_vars, const int_t start_time) {
	using tau = tree<node>;
	result<tref> r;
	// Substitute lookback as current time point
	int_t look_back = get_max_shift<node>(io_vars);
	TAU_TRY(const int_t uconst_point,
		checked_time_point(int64_t{ look_back } + start_time));
	TAU_TRY(tref uconst_ctns,
		fm_at_time_point<node>(fm, io_vars, uconst_point));
	io_vars = tau::get(uconst_ctns).select_top(is_child<node, tau::io_var>);

	// All io_vars in fm have to refer to constant time positions
	DBG(assert(std::all_of(io_vars.begin(), io_vars.end(),
		[](tref el){ return is_io_initial<node>(el); }));)
	std::sort(io_vars.begin(), io_vars.end(), constant_io_comp<node>);

	trefs free_io_vars(get_free_vars<node>(uconst_ctns));
	while (io_vars.size()) {
		if (!tau::contains_subtree(free_io_vars, io_vars.back()))
		{
			io_vars.pop_back();
			continue;
		}
		auto& v = io_vars.back();

		// free_io_vars is a copy of get_free_vars' result, which is sorted
		// by subtree_less, so locate v by binary search instead of scanning
		// the whole vector per io_var.
		if (auto it = std::lower_bound(free_io_vars.begin(),
			free_io_vars.end(), v, tau::subtree_less);
			it != free_io_vars.end() && tau::subtree_equals(*it, v))
				free_io_vars.erase(it);
		uconst_ctns = tau::get(v).is_input_variable()
			? tau::build_wff_all(v, uconst_ctns, false)
			: tau::build_wff_ex( v, uconst_ctns, false);
		io_vars.pop_back();
	}
	// Existentially quantify remaining variables
	trefs uconsts;
	for (tref v : free_io_vars) {
		if (!tau::get(v).child_is(tau::uconst_name))
			uconst_ctns = tau::build_wff_ex(v, uconst_ctns, false);
		else uconsts.push_back(v);
	}
	// Eliminate all variables
	TAU_TRY(tref normed_ctns, normalize_non_temp<node>(uconst_ctns));
	uconst_ctns = normed_ctns;
	// Now add all uninterpreted constants which disappeared during elimination of variables
	// and set them to 0
	trefs left_uconsts = tau::get(uconst_ctns).select_top(
		is_child<node, tau::uconst_name>);
	for (tref uc : uconsts) {
		if (std::ranges::find_if(left_uconsts, [&uc](const auto& n) {
			return tau::get(n) == tau::get(uc);
		}) == left_uconsts.end())
			uconst_ctns = tau::build_wff_and(uconst_ctns,
				tau::build_bf_eq(tau::get(tau::bf, uc),
					pack_zero_constant<node>(tau::get(uc).get_ba_type())
					? pack_zero_constant<node>(tau::get(uc).get_ba_type())
					: build_bf_f_type<node>(tau::get(uc).get_ba_type())));
	}

	LOG_DEBUG<<"Formula describing constraints on uninterpreted constants: "
		<< LOG_FM(uconst_ctns);

	return r.with_value(uconst_ctns);
}

// Whether `a` implies `b`, for a fixpoint search. An undecided implication
// leaves the step unrolled: it answers false, sets `undecided` when given
// and joins `r` as a rejected candidate, not a verdict.
template <NodeType node>
bool fixpoint_implies(auto& r, tref a, tref b, bool* undecided = nullptr) {
	// For a retained arithmetic quantifier the whole counterexample
	// can be far smaller than its normal form. The implication holds
	// at every assignment iff no assignment satisfies a && !b. Both
	// iterates are at a fixed time, so there is no temporal closure.
	if constexpr (pack_has_arithmetic_theory_v<node>) {
		using tau = tree<node>;
		if (tau::get(a).find_top(is_quantifier<node>)
			|| tau::get(b).find_top(is_quantifier<node>)) {
			check_limits();
			tref bad = tau::build_wff_and(a, tau::build_wff_neg(b));
			if (pack_can_solve<node>(bad)
				&& !pack_has_preprocessing_residue<node>(bad)) {
				if (auto sat = pack_sat_status<node>(bad)) return !*sat;
				// The caller stops on the spent budget. An ordinary
				// decline still needs the usual implication test.
				if (!time_budget_exhausted().empty()) return false;
			}
		}
	}
	auto ir = is_nso_impl<node>(a, b);
	if (ir.has_value()) {
		bool v = ir.value();
		r.merge(std::move(ir));
		return v;
	}
	if (undecided) *undecided = true;
	append_rejected_candidate(r, "the fixpoint implication could not be "
		"decided", TAU_TO_STR(b), std::move(ir).report());
	return false;
}

/**
 * @internal
 * @brief Compute the unbounded (infinite-horizon) continuation of an
 * `always`-part `base_fm`: the states from which the always part can be
 * kept at every later step, as the greatest fixpoint of a backward
 * iteration.
 *
 * Writing `phi@tp` for @p base_fm instantiated at @p time_point and `Q`
 * for the time-compatible quantification `all i[tp+1] ex o[tp+1]`, the
 * iterates are `phi_0 = ctn_initials && phi@tp` and
 * `phi_{n+1} = phi@tp && Q phi_n'`, where `phi_n'` is `phi_n` with its
 * state (every variable at @p time_point minus the lookback or later)
 * moved one step forward (`quantified_next_state`). `phi_n` holds exactly
 * in the states from which the always part can be kept for `n` more
 * steps. Every iterate is normalized, so its size stays bounded by the
 * state and does not grow with `n`, until a normalized iterate keeps a
 * quantifier the normalizer could not eliminate; the later iterates are
 * left unnormalized. `phi_n` is equivalent to the unrolling
 * `phi@tp && Q (phi@tp+1 && Q (phi@tp+2 && ...))` of `n` steps.
 *
 * Each step keeps the always part for one more step, so the iterates only
 * strengthen and the fixpoint is reached once `phi_n -> phi_{n+1}`. The
 * test is first made once `n + 1` reaches the lookback. An iterate equal
 * to the one before (the same tree) is a fixpoint at once: the step is a
 * function of the iterate, so every later iterate is that tree too, and
 * the search goes on from the step where the test is first made.
 * @tparam node Tree node type.
 * @param base_fm Always-part local specification to unroll.
 * @param ctn_initials Initial-condition formula for any constant-time
 * constraint flags occurring in `base_fm`.
 * @param io_vars IO variable nodes appearing in `base_fm`.
 * @param initials Set of `(variable name, time point)` pairs marking
 * positions predefined by explicit initial conditions (skipped when
 * existentially/universally quantifying).
 * @param time_point Time step at which the state is anchored; the initial
 * conditions must all lie before @p time_point minus the lookback.
 * @param max_steps The most steps before the search fails, for a caller
 * that has another way to decide; 0, the default, for no such bound.
 * @return A result carrying the pair `(phi, steps)`: `phi` is the
 * formula at the fixpoint, normalized unless an iterate kept a quantifier,
 * and `steps` is the number of steps taken to reach it. A failed result
 * means the time budget ran out (`time_budget_exhausted`), a fixpoint
 * implication went undecided, a step could not be built or normalized,
 * @p max_steps was reached, or the steps need a time point past the last
 * one an int_t holds. Without @p max_steps the search has no step cap: it
 * polls the user's limits (see the note at the top of this file).
 * @endinternal
 *
 * @par Example
 * This is a deeper fixpoint-search helper operating on the instantiated
 * always part, so a literal spec-string round trip does not apply; the
 * following is illustrative rather than a runnable snippet. For the
 * always-part of the test case "smaller_lookback_one_st" in
 * tests/integration/satisfiability/test_integration-satisfiability-bool.cpp
 * (`o1[t] = o1[t-1] && o1[t-1] = 1`), each unrolling step directly
 * determines `o1` at the new time point from the previous one with no
 * additional free choices, so the iterates stabilize (up to logical
 * implication) after very few steps — `find_fixpoint_phi` returns
 * that stabilized formula together with the step count it took. For
 * `o1[t] = o1[t-501]`, every iterate is `o1[501] = o1[0]`: the search
 * sees the same tree at its first step and takes no more.
 */
template <NodeType node>
result<std::pair<tref, int_t>> find_fixpoint_phi(tref base_fm,
	tref ctn_initials, const trefs& io_vars, const auto& initials,
	int_t time_point, const int_t max_steps = 0)
{
	using tau = tree<node>;
	result<std::pair<tref, int_t>> r;
	LOG_TRACE << "find_fixpoint_phi/base_fm: " << LOG_FM(base_fm);
	// Step k of the search stands at time point time_point + k, an int_t.
	// A fixed step of the spec near the last time point leaves too few
	// time points after it: the search says so, where the sum would wrap
	// around to negative time points and the search would never end.
	// Every step moves the state one step forward and quantifies the
	// positions at next_point, time_point + 1.
	auto past_the_last_time_point = [&](int64_t step) {
		return int64_t{ time_point } + step > last_time_point;
	};
	if (past_the_last_time_point(1))
		return r.with_error(code::unsupported_operation,
			no_time_point(int64_t{ time_point } + 1));
	const int_t next_point = static_cast<int_t>(int64_t{ time_point } + 1);
	const int_t lookback = get_max_shift<node>(io_vars);
	const int_t first_state = time_point - lookback;
	TAU_TRY(tref phi_now, fm_at_time_point<node>(base_fm, io_vars,
								time_point));
	// A normalized iterate that keeps a quantifier is not a formula over
	// the state alone: the normalizer could not eliminate what a step binds
	// (an open arithmetic scope, say). The next iterate holds it again,
	// under the quantifier of its own step, so normalizing would go through
	// the whole unrolling once more at every step, which costs more than
	// the fixpoint test on the unrolling saves. The later iterates are
	// built without normalizing.
	bool normalize_steps = true;
	auto step = [&](tref prev) -> result<tref> {
		tref next = tau::build_wff_and(phi_now,
			quantified_next_state<node>(prev, io_vars, initials,
						first_state, next_point));
		if (!normalize_steps) {
			result<tref> rr;
			return rr.with_value(next);
		}
		auto normed = normalize_non_temp<node>(next);
		if (normed.has_value() && tau::get(normed.value())
				.find_top(is_quantifier<node>))
		{
			LOG_DEBUG << "A phi iterate keeps a quantifier: the later "
				"iterates are not normalized";
			normalize_steps = false;
		}
		return normed;
	};
	TAU_TRY(tref phi_prev, normalize_non_temp<node>(
				tau::build_wff_and(ctn_initials, phi_now)));
	int_t step_num = 1;
	TAU_TRY(tref phi, step(phi_prev));

	LOG_DEBUG << "Phi iterate at step " << step_num << ": " << LOG_FM(phi);

	// Find the fixpoint once the step count reaches the lookback. The
	// iterates only strengthen and form a chain of sets of states that
	// becomes constant (see the note at the top of this file), so the
	// search ends; it has no step cap and polls the user's limits.
	bool undecided = false;
	auto impl = [&](tref a, tref b) {
		return fixpoint_implies<node>(r, a, b, &undecided);
	};
	while (step_num < lookback || !impl(phi_prev, phi)){
		// a solver question left without an answer ends the search: no
		// step after it gives a result to trust
		if (!time_budget_exhausted().empty())
			return r.with_error(code::solver_error,
				"the search stopped once a solver question went "
				"unanswered");
		if (undecided)
			return r.with_error(code::solver_error,
				"the search stopped once a fixpoint implication "
				"went undecided: no fixpoint can be confirmed");
		if (max_steps && step_num >= max_steps)
			return r.with_error(code::solver_error,
				"no fixpoint within the steps the caller allows");
		// beside them the user's time and memory limits are the only bounds
		check_limits();
		if (past_the_last_time_point(int64_t{ step_num } + 1))
			return r.with_error(code::unsupported_operation,
				no_time_point(int64_t{ time_point } + step_num + 1));
		// the same tree again: every later iterate is this tree, and the
		// test at the lookback holds at once
		if (tau::get(phi) == tau::get(phi_prev)) {
			step_num = std::max(step_num, lookback);
			continue;
		}
		phi_prev = phi;
		++step_num;
		TAU_TRY(phi, step(phi_prev));

		LOG_DEBUG << "Phi iterate at step " << step_num << ": "
								<< LOG_FM(phi);
	}
	LOG_DEBUG << "Fixpoint phi_inf reached after " << step_num - 1
		<< " steps: the next step implies no more";
	LOG_TRACE << "find_fixpoint_phi/phi_prev: " << LOG_FM(phi_prev);
	return r.with_value(std::make_pair(phi_prev, step_num - 1));
}

/**
 * @internal
 * @brief Compute the set of states of the combined always/flag ("chi")
 * recurrence from which a `sometimes` clause's flag can still be raised,
 * as the least fixpoint of a backward reachability iteration.
 *
 * Writing `chi@tp` and `st@tp` for @p chi_base and @p st instantiated at
 * @p time_point, and `Q` for the time-compatible quantification
 * `all i[tp+1] ex o[tp+1]`, the iterates are
 * `chi_0 = chi@tp && st@tp` and
 * `chi_{n+1} = chi@tp && (st@tp || Q chi_n')`, where `chi_n'` is `chi_n`
 * with its state (every variable at @p time_point minus the lookback or
 * later) moved one step forward. `chi_n` holds exactly in the states from
 * which the flag can be raised within `n` steps. Every iterate is
 * normalized, so its size stays bounded by the state and does not grow
 * with `n`.
 *
 * Each step adds one more chance to raise the flag, so the iterates only
 * weaken and the fixpoint is reached once `chi_{n+1} -> chi_n`. With
 * @p st `T` the flag part is absent, `chi_{n+1} = chi@tp && Q chi_n'`,
 * the iterates only strengthen and the test is `chi_n -> chi_{n+1}`.
 * As in `find_fixpoint_phi`, the test is first made once `n + 1` reaches
 * the lookback, and an iterate equal to the one before is a fixpoint at
 * once.
 * @tparam node Tree node type.
 * @param chi_base Always-part local specification driving the recurrence.
 * @param st Eventual-variable flag formula (from
 * `transform_to_eventual_variables`) whose satisfiability is being
 * tracked.
 * @param io_vars IO variable nodes appearing in `chi_base` and `st`.
 * @param initials Set of `(variable name, time point)` pairs marking
 * positions predefined by explicit initial conditions.
 * @param time_point Time step at which the state is anchored; the
 * initial conditions must all lie before @p time_point minus the lookback.
 * @param iterates When given, receives `chi_0`, `chi_1`, ... up to the
 * returned fixpoint; an iterate equal to the one before is not repeated,
 * so every later step is the last one listed.
 * @return A `result` carrying the pair `(chi, steps)`: `chi` is the
 * normalized fixpoint over constant-time variables anchored at
 * @p time_point, and `steps` is the number of steps taken. A failed
 * result means a normalization failed or the time budget ran out. An
 * undecided fixpoint implication confirms nothing, and the search takes
 * another step: a later implication decided true, or an iterate that
 * repeats an earlier tree, confirms the fixpoint (the iterates are
 * monotone). The search has no step cap: it polls the user's limits.
 * @endinternal
 *
 * @par Example
 * For the always-part `o2[t] = o1[t-1] && o3[t] = o2[t-1] &&
 * o4[t] = o3[t-1]` and the flag `o4[t] = 1` anchored at 1, `chi_n` accepts
 * the states where one of `o4[1]`, `o3[1]`, ... already carries the 1
 * that reaches `o4` within `n` steps; the free `o1` makes every state
 * reach it, so the fixpoint is `chi@1` after four steps
 * (tests/integration/test_integration-satisfiability6.cpp).
 */
template <NodeType node>
result<std::pair<tref, int_t>> find_fixpoint_chi(tref chi_base, tref st,
	const trefs& io_vars, const auto& initials, int_t time_point,
	trefs* iterates = nullptr)
{
	using tau = tree<node>;
	result<std::pair<tref, int_t>> r;
	LOG_TRACE << "find_fixpoint_chi/chi_base: " << LOG_FM(chi_base);
	LOG_TRACE << "find_fixpoint_chi/st: " << LOG_FM(st);
	const int_t lookback = get_max_shift<node>(io_vars);
	const int_t first_state = time_point - lookback;
	const bool weakening = !tau::get(st).equals_T();
	// Each step reads the time point after time_point.
	TAU_TRY(const int_t next_point,
		checked_time_point(int64_t{ time_point } + 1));
	TAU_TRY(tref chi_now, fm_at_time_point<node>(chi_base, io_vars,
								time_point));
	TAU_TRY(tref st_now, fm_at_time_point<node>(st, io_vars, time_point));

	auto step = [&](tref prev) {
		tref next = quantified_next_state<node>(prev, io_vars, initials,
							first_state, next_point);
		if (weakening) next = tau::build_wff_or(st_now, next);
		return normalize_non_temp<node>(tau::build_wff_and(chi_now, next));
	};
	auto impl = [&](tref a, tref b) {
		return fixpoint_implies<node>(r, a, b);
	};

	TAU_TRY(tref chi_prev, normalize_non_temp<node>(
					tau::build_wff_and(chi_now, st_now)));
	if (iterates) iterates->assign({ chi_prev });
	int_t step_num = 1;
	TAU_TRY(tref chi, step(chi_prev));
	LOG_DEBUG << "Chi iterate at step " << step_num
		<< (weakening ? " (states that can force the flags down): "
			: " (states that keep the always part): ")
		<< LOG_FM(chi);

	// The iterates the test was made on. The chain is monotone, so an
	// iterate that is the same tree as one of them is equivalent to every
	// iterate between: the one before it is the fixpoint, whatever an
	// implication left undecided said (fixpoint_implies reads it as false
	// and the search takes another step).
	subtree_set<node> tested;
	auto repeats = [&](tref a) {
		return step_num >= lookback && tested.contains(a);
	};

	// The iterates only weaken (only strengthen without flags), so, as
	// for find_fixpoint_phi, the search ends; it polls the user's limits.
	while (step_num < lookback || !(repeats(chi)
		|| (weakening ? impl(chi, chi_prev) : impl(chi_prev, chi))))
	{
		if (!time_budget_exhausted().empty())
			return r.with_error(code::solver_error,
				"the search stopped once a solver question went "
				"unanswered");
		check_limits();
		if (step_num >= lookback) tested.insert(chi_prev);
		// the same tree again: every later iterate is this tree, and the
		// test at the lookback holds at once (as in find_fixpoint_phi),
		// by the repeat when the implication of the tree with itself is
		// left undecided
		if (tau::get(chi) == tau::get(chi_prev)) {
			step_num = std::max(step_num, lookback);
			tested.insert(chi_prev);
			continue;
		}
		if (iterates) iterates->push_back(chi);
		chi_prev = chi, ++step_num;
		TAU_TRY(chi, step(chi_prev));
		LOG_DEBUG << "Chi iterate at step " << step_num << ": "
			<< LOG_FM(chi);
	}
	LOG_DEBUG << "Fixpoint chi_inf reached after " << step_num - 1
		<< " steps";
	LOG_TRACE << "find_fixpoint_chi/chi_prev: " << LOG_FM(chi_prev);
	return r.with_value(std::make_pair(chi_prev, step_num - 1));
}

/**
 * @internal
 * @brief Translate a fixpoint result from constant time points back to
 * relative (`t`-based) IO variables, keeping genuine initial conditions
 * constant.
 *
 * Inverse of the `fm_at_time_point` instantiation used by the fixpoint
 * searches: quantifier ids are re-canonized, the lookback is taken as
 * the greatest constant time point occurring in @p fm, and every IO
 * variable at a time point above @p highest_init_cond becomes `x[t]`
 * (when it sits at the lookback itself) or `x[t-k]` (`k` = lookback
 * minus its time point). Variables at or below @p highest_init_cond are
 * initial conditions and stay constant.
 * @tparam node Tree node type.
 * @param fm Formula over constant-time IO variables, as produced by
 * `find_fixpoint_phi` after normalization.
 * @param highest_init_cond Greatest time point still predefined by an
 * explicit initial condition.
 * @return @p fm with all non-initial IO variables made relative again.
 * @endinternal
 */
template <NodeType node>
tref transform_back_non_initials(tref fm, const int_t highest_init_cond) {
	using tau = tree<node>;
	// First, make quantifiers canonical again
	fm = canonize_quantifier_ids<node>(fm);
	// Find lookback
	auto current_io_vars = tau::get(fm).select_top(
			is_child<node, tau::io_var>);
	int_t lookback = get_lookback_after_normalization<node>(current_io_vars);

	subtree_map<node, tref> changes;
	// Get time positions which are higher than highest_init_cond and transform back to
	// time variable depending on t
	for (tref io_var : current_io_vars) {
		int_t time_point = get_io_time_point<node>(io_var);
		if (time_point <= highest_init_cond) continue;
		tref transformed_var;
		size_t type = tau::get(io_var).get_ba_type();
		if (time_point - lookback != 0) {
			// The shift argument is a size_t; abs makes it non-negative here.
			const size_t shift = static_cast<size_t>(abs(time_point - lookback));
			transformed_var = tau::get(io_var).is_input_variable()
				? tau::trim(build_in_var_at_t_minus<node>(
					get_var_name_node<node>(io_var), shift, type, "t"))
				: tau::trim(build_out_var_at_t_minus<node>(
					get_var_name_node<node>(io_var), shift, type, "t"));
		}
		else
			transformed_var = tau::get(io_var).is_input_variable()
				? tau::trim(build_in_var_at_t<node>(
					get_var_name_node<node>(io_var), type, "t"))
				: tau::trim(build_out_var_at_t<node>(
					get_var_name_node<node>(io_var), type, "t"));
		changes.emplace(io_var, transformed_var);
	}
	return rewriter::replace<node>(fm, changes);
}

/**
 * @internal
 * @brief Build the "current" flag stream occurrence for a flag
 * recurrence rule, anchored to the surrounding formula's lookback.
 *
 * Returns the output stream `name[var-(lookback-1)]`, typed with the
 * decision's Boolean carrier type (`bool_carrier_type`), when
 * `lookback >= 2`, and `name[var]` otherwise. Paired with
 * `build_prev_flag_on_lookback` this always yields two occurrences
 * exactly one step apart whose deeper member sits at
 * `max(lookback, 1)`, so a flag rule never increases the formula's
 * lookback beyond the minimum of 1 it needs.
 * @tparam node Tree node type.
 * @param var_name_node Flag stream name node (e.g. `_f0`, `_e0`).
 * @param var Name of the time variable (typically `"t"`).
 * @param lookback Lookback of the surrounding formula.
 * @return The current-step flag occurrence, e.g. `_f0[t-1]` for
 * `lookback == 2` and `_f0[t]` for `lookback <= 1`.
 * @endinternal
 */
template <NodeType node>
tref build_flag_on_lookback(tref var_name_node, const std::string& var,
							const int_t lookback)
{
	size_t flag_type = get_ba_type_id<node>(bool_carrier_type<node>());
	// The shift argument is a size_t; the branch above makes lookback - 1 non-negative.
	if (lookback >= 2) return build_out_var_at_t_minus<node>(
		var_name_node, static_cast<size_t>(lookback - 1), flag_type, var);
	else return build_out_var_at_t<node>(var_name_node, flag_type, var);
}

/**
 * @internal
 * @brief Build the previous-step companion of `build_flag_on_lookback`:
 * the flag stream occurrence one step before the "current" one.
 *
 * Returns the output stream `name[var-lookback]`, typed with the
 * decision's Boolean carrier type, when
 * `lookback >= 2`, and `name[var-1]` otherwise — i.e. the occurrence at
 * the surrounding formula's lookback (at least 1).
 * @tparam node Tree node type.
 * @param io_var_node Flag stream name node (e.g. `_f0`, `_e0`).
 * @param var Name of the time variable (typically `"t"`).
 * @param lookback Lookback of the surrounding formula.
 * @return The previous-step flag occurrence, e.g. `_f0[t-2]` for
 * `lookback == 2` and `_f0[t-1]` for `lookback <= 1`.
 * @endinternal
 */
template <NodeType node>
tref build_prev_flag_on_lookback(tref io_var_node,
				const std::string& var, const int_t lookback)
{
	size_t flag_type = get_ba_type_id<node>(bool_carrier_type<node>());
	// The shift argument is a size_t; the branch above makes lookback non-negative.
	if (lookback >= 2)
		return build_out_var_at_t_minus<node>(
			io_var_node, static_cast<size_t>(lookback), flag_type, var);
	else return build_out_var_at_t_minus<node>(io_var_node, 1, flag_type, var);
}

/**
 * @internal
 * @brief The flag-stream numbering counter used by `transform_ctn_to_streams`.
 *
 * Held in one place, per node type, instead of as a function-local `static`
 * inside `transform_ctn_to_streams`: callers reset it explicitly via that
 * function's `reset_ctn_id` argument, and tests can inspect or reset it
 * directly. Process-global, and therefore single-thread only, like the rest
 * of this subsystem.
 * @tparam node Tree node type.
 * @return Reference to the counter for @p node.
 * @endinternal
 */
template <NodeType node>
size_t& ctn_flag_counter() {
	static size_t ctn_id = 0;
	return ctn_id;
}

/**
 * @internal
 * @brief Replace every constant-time constraint (e.g. `t <= 3`) in @p fm
 * with a fresh Boolean flag output stream, plus the recurrence rules and
 * initial conditions needed for that flag to track the constraint over
 * time.
 * @tparam node Tree node type.
 * @param fm Formula possibly containing constant-time constraint nodes.
 * @param flag_initials [out] Conjunction of initial conditions fixing each
 * new flag stream's value at the time points within the constraint's
 * initial phase (see `is_initial_ctn_phase`).
 * @param flag_rules [out] Conjunction of recurrence rules relating each
 * flag's value at `t` to its value at `t-1`.
 * @param lookback Lookback of the whole formula: the initial conditions
 * reach at least `start_time + lookback`.
 * @param start_time Time step at which the run begins (used to seed
 * initial conditions).
 * @param reset_ctn_id When `true`, resets the flag-numbering counter
 * (`ctn_flag_counter`) back to `0` before processing @p fm.
 * @param init_list When not null, each initial condition is appended to it
 * as a literal of its own, and @p flag_initials is left `T`: a far numeral
 * then gives a list of literals instead of a conjunction nested as deep as
 * the numeral (build_far_run). Default: null.
 * @return A result carrying `fm` with each constraint replaced by
 * `_fK[t] = 1` for a fresh flag stream `_fK` (time variable as in the
 * constraint), or `fm` unchanged if it contains no constraints. A failed
 * result means a flag's initial condition could not be instantiated.
 * @endinternal
 *
 * @par Example
 * This transforms an internal constraint node into fresh, generated flag
 * streams (`_f0`, `_f1`, ...), so there is no direct spec-string
 * round-trip; the following is conceptual. For a constraint `t <= 3`
 * occurring in a formula, `transform_ctn_to_streams` introduces a flag
 * stream `_f0[t]` such that `_f0[t] != 0` replaces the constraint,
 * together with `flag_rules` encoding "once `_f0` drops to `0` it stays
 * `0`" (or the dual, for `>`/`>=` constraints) and, with start time 0,
 * `flag_initials` fixing `_f0[0..3] = 1` and `_f0[4] = 0` over the
 * constraint's initial phase (`is_initial_ctn_phase`).
 */
template <NodeType node>
result<tref> transform_ctn_to_streams(tref fm, tref& flag_initials,
	tref& flag_rules, const int_t lookback, const int_t start_time,
	const bool reset_ctn_id, std::vector<tref>* init_list = nullptr)
{
	using tau = tree<node>;
	result<tref> r;
	auto to_eq_1 = [](tref n) {
			return tau::build_bf_eq_0(tau::build_bf_neg(n)); };
	auto create_initial =
		[&flag_initials, init_list](tref ctn, tref flag_iovar,
			const int_t t) -> result<tref>
	{
		result<tref> r;
		TAU_TRY(tref flag_init_cond, transform_io_var<node>(flag_iovar, t));
		flag_init_cond = tau::get(tau::bf, flag_init_cond);
		tref literal = tau::build_bf_eq_0(tau::build_bf_xor(
			flag_init_cond, calculate_ctn<node>(ctn, t)));
		if (init_list) {
			init_list->push_back(literal);
			return r.with_value(flag_initials);
		}
		return r.with_value(tau::build_wff_and(literal, flag_initials));
	};
	flag_initials = tau::_T();
	subtree_map<node, tref> changes;
	// The flag counter is owned by the caller (see ctn_flag_counter) so that
	// different parts of one formula can be transformed independently.
	size_t& ctn_id = ctn_flag_counter<node>();
	if (reset_ctn_id) ctn_id = 0;
	for (tref ctn : tau::get(fm).select_top(is<node, tau::constraint>)) {
		const auto& ct = tau::get(ctn);
		std::string ctnvar = tau::get(
			ct.find_top(is<node, tau::ctnvar>)).get_string();
		std::stringstream ss; ss << "_f" << ctn_id++;
		tref var = tau::build_var_name(ss.str());
		size_t flag_type = get_ba_type_id<node>(bool_carrier_type<node>());
		tref flag_iovar = tau::trim(
			build_out_var_at_t<node>(var, flag_type, ctnvar));

		// The clause reads the flag at its own step, so the rule must reach
		// that step whatever the lookback: it holds at _fk[t-1] and _fk[t].
		tref flag_rule1 = build_prev_flag_on_lookback<node>(
						var, ctnvar, 1);
		tref flag_rule2 = build_flag_on_lookback<node>(var, ctnvar, 1);
		changes[ctn] = tau::trim(to_eq_1(tau::get(tau::bf, flag_iovar)));
		// `k > t` is a "less" constraint: false once t reaches k
		const bool greater = (ct() | tau::ctn_gt || ct() | tau::ctn_gteq)
			!= ct[0][0].is(tau::num);
		if (greater) {
			// Add flag rule _fk[t-1] != 0 -> _fk[t] = 1
			auto flag_rule = tau::build_wff_or(
				tau::build_bf_eq_0(flag_rule1),
				to_eq_1(flag_rule2));
			// Conjunct flag rule with formula
			flag_rules = tau::build_wff_and(flag_rules, flag_rule);
		} else {
			// Flag is of type less or less_equal
			// Add flag rule _fk[t-1] != 1 -> _fk[t] = 0
			auto flag_rule = tau::build_wff_or(to_eq_1(flag_rule1),
						tau::build_bf_eq_0(flag_rule2));
			// Conjunct flag rule with formula
			flag_rules = tau::build_wff_and(flag_rules, flag_rule);
		}

		// The rule binds no step before the formula's lookback, so the
		// initial conditions run at least that far: a free flag there
		// could carry an expired constraint past it.
		for (int_t t = start_time; t == start_time || int64_t{ t }
			<= int64_t{ start_time } + lookback
			|| is_initial_ctn_phase<node>(ctn, t); ++t)
		{
			// One initial for every step up to the numeral: a far
			// numeral makes this loop as long as the numeral, so it
			// stops at the user's limits itself, not only through the
			// polls of the tree store.
			check_limits();
			TAU_TRY(tref inits, create_initial(ctn, flag_iovar, t));
			flag_initials = inits;
		}
	}
	if (!changes.empty())
		return r.with_value(rewriter::replace<node>(fm, changes));
	return r.with_value(fm);
}

// ---------------------------------------------------------------------------
// The backward walk of continuation_use::verdict (far fixed steps, verdict side).
//
// A fixed step far from the first step (a numeral such as [t = 100001] or a
// fixed position such as o2[100000]) makes the step-by-step computation below
// run one step at a time up to it. A reader that only tests the value for F
// gets it from a backward walk instead. Write s for the first step the
// always part is asked at (start time plus its warm-up), L for the lookback of
// its relation, and S_t for the clauses at step t with their time constraints
// decided at t, together with the fixed conjuncts whose last position is t.
// The run is satisfiable exactly when Low && W_s is, quantified in time order
// (is_run_satisfiable), where Low holds the fixed conjuncts before s,
//   W_t = S_t && all i[t+1] ex o[t+1] W_{t+1}   for s <= t < T,
// and W_T is the fixpoint find_fixpoint_phi finds for the relation from the
// step T on, where every constraint is constant and no fixed step is left.
// This is the nesting of is_run_satisfiable once each step is moved inside
// the quantifiers of the later steps, which holds because no step reads a
// position after it (the relation reads no fixed position after s, and a
// fixed conjunct after s reads only the window of its last step).
// Between two fixed steps S_t is the same formula shifted, so the walk over
// such a stretch is one function iterated on a state anchored at one step;
// its iterates repeat from some mu with period lambda (finitely many
// definable states, the note at the top of this file), and the state at the
// start of a stretch of n steps is the iterate at mu + (n - mu) mod lambda.
// No iterate past n is formed, so the parity of a stretch is kept.
// Whatever the walk cannot read exactly (a state that keeps a quantifier, a
// normalization that fails, more than continuation_schedule_max_entries
// steps or iterates, a tail with no fixpoint) gives the decision back to the
// step-by-step computation: it is never a refusal and never a guess. Only
// the time and memory limits stop it, as they stop that computation; the
// walk can answer where that computation would meet a limit, and a walk
// given back adds its cost to that computation's.
// ---------------------------------------------------------------------------

template <typename S>
const S& schedule_jump<S>::at(int64_t n) const {
	if (what == kind::period && n >= static_cast<int64_t>(mu)) {
		const int64_t m = static_cast<int64_t>(mu);
		const int64_t l = static_cast<int64_t>(lambda);
		return seq[static_cast<size_t>(m + (n - m) % l)];
	}
	return seq[static_cast<size_t>(n)];
}

/** @internal @copydoc jump_stretch @endinternal */
template <typename S, typename Less, typename Step, typename Equiv>
schedule_jump<S> jump_stretch(const S& x0, int64_t n, size_t max_entries,
	const Step& step, const Equiv& equiv)
{
	using reason = continuation_schedule_fallback_reason;
	using kind = typename schedule_jump<S>::kind;
	schedule_jump<S> res;
	res.seq.push_back(x0);
	std::map<S, size_t, Less> index;
	index.emplace(x0, size_t{ 0 });
	// Brent's tortoise and the length of its round: p = 0, 1, 3, 7, 15, ...
	size_t p = 0, power = 1;
	for (int64_t j = 1; j <= n; ++j) {
		check_limits();
		S next{};
		const schedule_step_outcome o = step(res.seq.back(), next);
		if (o == schedule_step_outcome::is_false) {
			// the state at a step of the stretch: false within n steps
			res.what = kind::is_false;
			return res;
		}
		if (o != schedule_step_outcome::ok) {
			res.what = kind::fallback;
			res.reason = o == schedule_step_outcome::keeps_quantifier
				? reason::quantifier : reason::normalize;
			return res;
		}
		const size_t uj = static_cast<size_t>(j);
		if (uj > max_entries) {
			res.what = kind::fallback;
			res.reason = reason::size;
			return res;
		}
		res.seq.push_back(next);
		// the same iterate again: the step is a function of it
		if (auto it = index.find(next); it != index.end()) {
			res.what = kind::period;
			res.mu = it->second;
			res.lambda = uj - it->second;
			return res;
		}
		index.emplace(next, uj);
		// Equivalent to the tortoise: the step maps equivalent states to
		// equivalent ones, so j - p is a multiple of the least period and p
		// is past its start. Every j of a round is tested in order, so the
		// first hit gives the least period.
		if (p >= 15 && equiv(res.seq[uj], res.seq[p])) {
			const size_t lambda = uj - p;
			// The least m with seq[m] ~ seq[m + lambda] holds from there
			// on; an undecided test reads as false, which leaves a later m
			// whose equivalence was decided, still a start of the period.
			size_t lo = 0, hi = p;
			while (lo < hi) {
				const size_t mid = lo + (hi - lo) / 2;
				if (equiv(res.seq[mid], res.seq[mid + lambda])) hi = mid;
				else lo = mid + 1;
			}
			res.what = kind::period;
			res.mu = hi;
			res.lambda = lambda;
			return res;
		}
		if (uj - p == power) {
			p = uj;
			power *= 2;
		}
	}
	res.what = kind::walked_out;
	return res;
}

// @p f with each time constraint decided at step @p t (the body of the
// interpreter's decide_time_constraints, which stays where it is).
template <NodeType node>
tref decide_ctns_at(tref f, const int_t t) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	for (tref c : tau::get(f).select_top(is<node, tau::constraint>))
		values.emplace(c, tau::trim(ctn_holds_at<node>(c, t)
			? tau::_T() : tau::_F()));
	return values.empty() ? f : rewriter::replace<node>(f, values);
}

// `all i[u] ex o[u] fm` over every free position of @p fm at step @p u, by
// the positions themselves rather than the stream names: a stream only a
// fixed conjunct reads is bound too. Inputs outside, as in
// quantified_next_state and is_run_satisfiable.
template <NodeType node>
tref quantify_free_at(tref fm, const int_t u) {
	using tau = tree<node>;
	trefs inputs, outputs;
	for (tref v : tau::get(fm).get_free_vars()) {
		if (!tau::get(v).child_is(tau::io_var)
			|| !is_io_initial<node>(v)
			|| get_io_time_point<node>(v) != u) continue;
		(tau::get(v)[0].is_input_variable() ? inputs : outputs)
			.push_back(v);
	}
	for (tref v : outputs) fm = tau::build_wff_ex(v, fm, false);
	for (tref v : inputs) fm = tau::build_wff_all(v, fm, false);
	return fm;
}

// @p fm normalized into @p out, as one state of the walk.
template <NodeType node>
schedule_step_outcome normalized_state(tref fm, tref& out) {
	using tau = tree<node>;
	auto normed = normalize_non_temp<node>(fm);
	if (!normed.has_value()) return schedule_step_outcome::normalize_failed;
	out = normed.value();
	if (tau::get(out).equals_F()) return schedule_step_outcome::is_false;
	if (tau::get(out).find_top(is_quantifier<node>))
		return schedule_step_outcome::keeps_quantifier;
	return schedule_step_outcome::ok;
}

// The shape of an always part the backward walk reads, made from its text
// alone (plan_continuation_schedule).
template <NodeType node>
struct continuation_schedule_plan {
	// A stretch of steps [lo, hi]: jumped, or walked one step at a time.
	struct stretch { int_t lo, hi; bool jumped; };
	bool engaged = false;
	// the first step asked, the first step of the tail, the lookback of
	// the relation
	int_t s = 0, T = 0, L = 0;
	// the fixed conjuncts before s; the clauses that are no fixed conjunct
	tref low = nullptr, rel = nullptr;
	trefs rel_io_vars;
	// the fixed positions the relation reads, all at s or before
	std::set<std::pair<std::string, int_t>> pinned;
	// the fixed conjuncts from s on, by their last position
	std::map<int_t, tref> fixed_at;
	// the steps after s and before T, from the first on
	std::vector<stretch> stretches;
};

// The plan of the backward walk for the always body @p fm asked from
// @p start_time with @p warm_up, or a plan not engaged, which leaves the
// step-by-step computation to decide. Syntactic and cheap.
template <NodeType node>
continuation_schedule_plan<node> plan_continuation_schedule(tref fm,
	const int_t start_time, const int_t warm_up)
{
	using tau = tree<node>;
	continuation_schedule_plan<node> p;
	const auto& body = tau::get(fm);
	// a plain always body: no other temporal operator, no reference
	if (body.find_top([](tref n) {
		if (is<node, tau::ref>(n)) return true;
		for (size_t nt : { size_t{ tau::wff_always },
			size_t{ tau::wff_sometimes }, size_t{ tau::wff_until },
			size_t{ tau::wff_release }, size_t{ tau::wff_weak_until },
			size_t{ tau::wff_since }, size_t{ tau::wff_trigger },
			size_t{ tau::wff_once }, size_t{ tau::wff_historically } })
			if (is_child<node>(n, nt)) return true;
		return false;
	})) return p;
	// every read is x[t], x[t-k] or x[k], none weak
	const trefs io_vars = body.select_top(is_child<node, tau::io_var>);
	for (tref v : io_vars) {
		const auto& io = tau::get(v).is(tau::io_var)
			? tau::get(v) : tau::get(v)[0];
		const auto& off = io[1];
		if (off.children_size() != 1) return p;
		const auto& o = off[0];
		if (!o.is_integer() && !o.is(tau::shift)
			&& !o.is(tau::variable) && !o.is(tau::capture)) return p;
	}
	// s: the step the always part is first asked at, as the step-by-step
	// computation takes it (its lookback, at least the warm-up)
	const int64_t s64 = int64_t{ start_time }
		+ std::max(get_max_shift<node>(io_vars), warm_up);
	if (s64 > last_time_point) return p;
	p.s = static_cast<int_t>(s64);
	// fixed conjuncts: clauses over fixed positions only, with no time
	// constraint; the relation: every other clause
	trefs fixed;
	tref rel = tau::_T();
	for (tref c : get_cnf_wff_clauses<node>(fm)) {
		const trefs vs = tau::get(c).select_top(
			is_child<node, tau::io_var>);
		const bool is_fixed = !vs.empty()
			&& !tau::get(c).find_top(is<node, tau::constraint>)
			&& std::all_of(vs.begin(), vs.end(), [](tref v) {
				return is_io_initial<node>(v); });
		if (is_fixed) fixed.push_back(c);
		else rel = tau::build_wff_and(rel, c);
	}
	p.rel = rel;
	p.rel_io_vars = tau::get(rel).select_top(is_child<node, tau::io_var>);
	p.L = get_max_shift<node>(p.rel_io_vars);
	// the relation reads no fixed position after s (no forward reference)
	for (tref v : p.rel_io_vars) if (is_io_initial<node>(v)) {
		const int_t tp = get_io_time_point<node>(v);
		if (tp > p.s) return p;
		p.pinned.emplace(get_var_name<node>(v), tp);
	}
	// T: past every numeral, every fixed step and the window after s
	int64_t T = int64_t{ p.s } + p.L + 1;
	std::vector<int_t> numerals;
	for (tref c : tau::get(rel).select_top(is<node, tau::constraint>)) {
		const auto& ctn = tau::get(c);
		const int_t k = ctn[0][0].is(tau::num)
			? get_payload_int<node>(ctn[0][0])
			: get_payload_int<node>(ctn[0][1]);
		numerals.push_back(k);
		T = std::max(T, int64_t{ k } + 2);
	}
	tref low = tau::_T();
	for (tref f : fixed) {
		int_t q = -1, m = -1;
		for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
			const int_t tp = get_io_time_point<node>(v);
			q = q < 0 ? tp : std::max(q, tp);
			m = m < 0 ? tp : std::min(m, tp);
		}
		if (q < p.s) { low = tau::build_wff_and(low, f); continue; }
		// a fixed conjunct after s reads the window of its last step
		if (q > p.s && int64_t{ q } - m > p.L) return p;
		auto [it, fresh] = p.fixed_at.emplace(q, f);
		if (!fresh) it->second = tau::build_wff_and(it->second, f);
		T = std::max(T, int64_t{ q } + 1);
	}
	p.low = low;
	// the walk anchors a stretch at its step after, at most T, and reads
	// the step after that
	if (T >= last_time_point) return p;
	p.T = static_cast<int_t>(T);
	const bool force = continuation_schedule_mode
		== continuation_schedule_setting::force;
	if (!force && T - p.s <= continuation_schedule_min_run) return p;
	// the steps walked one at a time: the window after s, each numeral and
	// the step after it, each fixed step
	const size_t max_entries = continuation_schedule_max_entries;
	auto too_many = [&]() {
		++continuation_schedule_fallback[static_cast<size_t>(
			continuation_schedule_fallback_reason::size)];
		LOG_DEBUG << "The backward walk has more fixed steps than "
			<< max_entries << ": decided step by step";
		return p;
	};
	if (static_cast<uint64_t>(p.L) > max_entries) return too_many();
	// the step arithmetic is in 64 bits: no int_t sum can overflow
	std::set<int_t> explicit_steps;
	for (int64_t k = 1; k <= int64_t{ p.L }; ++k)
		explicit_steps.insert(static_cast<int_t>(int64_t{ p.s } + k));
	for (int_t k : numerals) if (k > p.s) {
		explicit_steps.insert(k);
		explicit_steps.insert(static_cast<int_t>(int64_t{ k } + 1));
	}
	for (const auto& entry : p.fixed_at) if (entry.first > p.s)
		explicit_steps.insert(entry.first);
	if (explicit_steps.size() > max_entries) return too_many();
	// the stretches between them; a short one is walked step by step
	const int64_t short_gap = continuation_schedule_short_gap > 0
		? int64_t{ continuation_schedule_short_gap }
		: std::max(int64_t{ 2 } * p.L + 2, int64_t{ 8 });
	bool some_jumped = false;
	int64_t from = int64_t{ p.s } + 1;
	auto add_stretch = [&](int64_t lo, int64_t hi) {
		const bool jumped = hi - lo >= short_gap;
		some_jumped = some_jumped || jumped;
		p.stretches.push_back({ static_cast<int_t>(lo),
			static_cast<int_t>(hi), jumped });
	};
	for (int_t e : explicit_steps) {
		if (int64_t{ e } > from) add_stretch(from, int64_t{ e } - 1);
		p.stretches.push_back({ e, e, false });
		from = int64_t{ e } + 1;
	}
	if (from < int64_t{ p.T }) add_stretch(from, int64_t{ p.T } - 1);
	// A long lookback can cover the entire interval, leaving no
	// stretch to jump. Walking it explicitly still avoids building
	// and quantifying a flag stream for every step of a long guard.
	const bool long_guard = std::ranges::any_of(numerals, [](int_t k) {
		return k > continuation_schedule_min_run;
	});
	if (!force && !some_jumped && !(long_guard
		&& p.L > continuation_schedule_min_run)) return p;
	LOG_DEBUG << "Backward walk of the always part: s = " << p.s
		<< ", T = " << p.T << ", lookback " << p.L << ", "
		<< explicit_steps.size() << " fixed steps";
	p.engaged = true;
	return p;
}

// The verdict of the always part of @p p by the backward walk: F, or the
// condition on the first steps under which it holds (non-F), or nullopt
// when the walk gives the decision back to the step-by-step computation.
// @p max_tail_steps bounds the search for the fixpoint of the tail, 0 for
// no bound. Prints one fixpoint line when it answers.
template <NodeType node>
std::optional<tref> verdict_by_schedule(
	const continuation_schedule_plan<node>& p, const bool output,
	const int_t max_tail_steps = 0)
{
	using tau = tree<node>;
	using reason = continuation_schedule_fallback_reason;
	auto give_back = [](reason why) -> std::optional<tref> {
		++continuation_schedule_fallback[static_cast<size_t>(why)];
		LOG_DEBUG << "The backward walk gives the decision back "
			"(reason "
			<< static_cast<size_t>(why) << ")";
		return std::nullopt;
	};
	auto reason_of = [](schedule_step_outcome o) {
		return o == schedule_step_outcome::keeps_quantifier
			? reason::quantifier : reason::normalize;
	};
	continuation_schedule_periods.clear();
	// the tail: from T on every constraint is constant and no fixed step
	// is left, so the fixpoint of the relation is the state at T
	tref tail_body = decide_ctns_at<node>(p.rel, p.T);
	const trefs tail_io = tau::get(tail_body)
		.select_top(is_child<node, tau::io_var>);
	auto tail = find_fixpoint_phi<node>(tail_body, tau::_T(), tail_io,
		p.pinned, p.T, max_tail_steps);
	if (!tail.has_value()) return give_back(reason::tail);
	const tref phi_inf = tail.value().first;
	const int_t steps = tail.value().second;
	auto line = [&](tref v) {
		print_fixpoint_info("Temporal normalization of G specification "
			"reached fixpoint after " + std::to_string(steps)
			+ " steps, yielding the result: ", TAU_TO_STR(v), output);
	};
	auto answer_f = [&]() -> std::optional<tref> {
		line(tau::_F());
		return tau::_F();
	};
	if (tau::get(phi_inf).equals_F()) return answer_f();
	if (tau::get(phi_inf).find_top(is_quantifier<node>))
		return give_back(reason::quantifier);
	// W_t from W_{t+1}, at a step walked alone
	auto step_at = [&](const int_t t, tref next, tref& out) {
		auto at = fm_at_time_point<node>(p.rel, p.rel_io_vars, t);
		if (!at.has_value()) return schedule_step_outcome::normalize_failed;
		tref st = decide_ctns_at<node>(at.value(), t);
		if (auto it = p.fixed_at.find(t); it != p.fixed_at.end())
			st = tau::build_wff_and(st, it->second);
		return normalized_state<node>(tau::build_wff_and(st,
			quantify_free_at<node>(next, t + 1)), out);
	};
	tref w = phi_inf;
	for (auto it = p.stretches.rbegin(); it != p.stretches.rend(); ++it) {
		const int_t lo = it->lo, hi = it->hi;
		if (!it->jumped) {
			for (int_t t = hi; t >= lo; --t) {
				check_limits();
				tref out = nullptr;
				const auto o = step_at(t, w, out);
				if (o == schedule_step_outcome::is_false)
					return answer_f();
				if (o != schedule_step_outcome::ok)
					return give_back(reason_of(o));
				w = out;
			}
			continue;
		}
		// A jumped stretch, anchored at the step after it: the state there
		// reads its window and the fixed positions the relation reads.
		const int_t anchor = hi + 1, first = anchor - p.L;
		for (tref v : tau::get(w).select_top(is_child<node, tau::io_var>)) {
			if (!is_io_initial<node>(v)) return give_back(reason::normalize);
			const int_t tp = get_io_time_point<node>(v);
			if ((tp < first || tp > anchor) && !p.pinned.contains(
				{ get_var_name<node>(v), tp }))
					return give_back(reason::normalize);
		}
		auto seg = fm_at_time_point<node>(decide_ctns_at<node>(p.rel, lo),
			p.rel_io_vars, anchor);
		if (!seg.has_value()) return give_back(reason::normalize);
		const tref s_seg = seg.value();
		// one step back over the stretch, in anchored coordinates
		auto step = [&](const tref& prev, tref& next) {
			const tref moved = shift_state_io_vars<node>(prev, first, 1);
			return normalized_state<node>(tau::build_wff_and(s_seg,
				quantify_free_at<node>(moved, anchor + 1)), next);
		};
		auto equiv = [](const tref& a, const tref& b) {
			if (tau::get(a) == tau::get(b)) return true;
			auto ab = is_nso_impl<node>(a, b);
			if (!ab.has_value() || !ab.value()) return false;
			auto ba = is_nso_impl<node>(b, a);
			return ba.has_value() && ba.value();
		};
		const int64_t n = int64_t{ hi } + 1 - lo;
		const auto jr = jump_stretch<tref, idni::subtree_less<node>>(w, n,
			continuation_schedule_max_entries, step, equiv);
		using kind = typename schedule_jump<tref>::kind;
		if (jr.what == kind::is_false) return answer_f();
		if (jr.what == kind::fallback) return give_back(jr.reason);
		if (jr.what == kind::period)
			continuation_schedule_periods.emplace_back(jr.mu, jr.lambda);
		else continuation_schedule_periods.emplace_back(
			static_cast<size_t>(n), 0);
		LOG_DEBUG << "Stretch [" << lo << ", " << hi << "]: "
			<< (jr.what == kind::period ? "period " : "walked out ")
			<< jr.mu << " " << jr.lambda;
		w = shift_state_io_vars<node>(jr.at(n), first, lo - anchor);
	}
	// W_s, and the condition on the first steps
	check_limits();
	tref w_s = nullptr;
	const auto o = step_at(p.s, w, w_s);
	if (o == schedule_step_outcome::is_false) return answer_f();
	if (o != schedule_step_outcome::ok) return give_back(reason_of(o));
	const tref pre = tau::build_wff_and(p.low, w_s);
	auto sat = is_run_satisfiable<node>(pre);
	if (!sat.has_value()) return give_back(reason::normalize);
	if (!sat.value()) return answer_f();
	line(pre);
	return pre;
}

// The frame of the step-by-step continuation of the always body @p fm,
// asked from @p start_time with @p warm_up (always_to_unbounded_continuation):
// the body with each time constraint turned into a flag stream and the rules
// of the flags (moved one step on when the body reads no step back), the
// initial values of the flags, the io vars of both, the fixed positions they
// name, the lookback, the step after the last fixed position and the step
// the fixpoint search starts at. The step-by-step computation and the run
// side (build_far_run) read the same numbers and flag names from it. With
// @p collect the initial values are listed one literal each in `init_list`
// and `flag_initials` is T; otherwise they are the conjunction the
// step-by-step computation reads.
template <NodeType node>
struct continuation_frame {
	tref body = nullptr;
	tref flag_initials = nullptr;
	trefs init_list;
	trefs io_vars;
	std::set<std::pair<std::string, int_t>> initials;
	int_t lookback = 0, point_after_inits = 0, search_start = 0;
};

template <NodeType node>
result<continuation_frame<node>> head_continuation_frame(tref fm,
	const int_t start_time, const int_t warm_up, const bool collect)
{
	using tau = tree<node>;
	result<continuation_frame<node>> r;
	continuation_frame<node> f;
	trefs io_vars = tau::get(fm).select_top(is_child<node, tau::io_var>);
	int_t lookback = std::max(get_max_shift<node>(io_vars), warm_up);
	tref flag_initials = tau::_T(), flag_rules = tau::_T();
	TAU_TRY(tref transformed_fm, transform_ctn_to_streams<node>(
		fm, flag_initials, flag_rules, lookback, start_time, true,
		collect ? &f.init_list : nullptr));
	if (lookback == 0 && fm != transformed_fm) {
		io_vars = tau::get(transformed_fm)
				.select_top(is_child<node, tau::io_var>);
		fm = shift_io_vars_in_fm<node>(transformed_fm, io_vars, 1);
	} else fm = transformed_fm;
	fm = tau::build_wff_and(fm, flag_rules);

	if (!collect) {
		LOG_DEBUG << "Always-part with time constraints turned into "
			"flag streams: "
			<< LOG_FM(tau::build_wff_and(fm, flag_initials));
		// TODO (LOW) Maybe is better to compute io_vars separately and
		// merge them
		io_vars = tau::get(tau::build_wff_and(fm, flag_initials))
				.select_top(is_child<node, tau::io_var>);
	} else {
		// the io vars of the body and of each literal: the same set as
		// those of their conjunction
		io_vars = tau::get(fm).select_top(is_child<node, tau::io_var>);
		for (tref lit : f.init_list) {
			const trefs lv = tau::get(lit).select_top(
				is_child<node, tau::io_var>);
			io_vars.insert(io_vars.end(), lv.begin(), lv.end());
		}
	}

	// Save positions of io_variables which are initial conditions
	for (size_t i = 0; i < io_vars.size(); ++i)
		if (is_io_initial<node>(io_vars[i]))
			f.initials.emplace(get_var_name<node>(io_vars[i]),
				get_io_time_point<node>(io_vars[i]));

	// Calculate unbound continuation of fm
	lookback = std::max(get_max_shift<node>(io_vars), warm_up);
	// The step after the last fixed step, and the lookback past it, where
	// the phi search starts: sums of the time points of the spec.
	TAU_TRY(const int_t point_after_inits, checked_time_point(
		int64_t{ get_max_initial<node>(io_vars) } + 1));
	TAU_TRY(const int_t search_start, checked_time_point(
		int64_t{ point_after_inits } + lookback));
	f.body = fm;
	f.flag_initials = flag_initials;
	f.io_vars = std::move(io_vars);
	f.lookback = lookback;
	f.point_after_inits = point_after_inits;
	f.search_start = search_start;
	return r.with_value(std::move(f));
}

// The last fixed step at which the always body @p fm reads an input beside its own
// step, -1 when it reads none so.
//
// phi_inf at a step t says that the body can be kept from t on: for all inputs of
// step t+1 there are outputs of step t+1, and so on. A fixed step is a constant in
// it. So where the body reads i1[5], phi_inf at step 4 asks for an answer to every
// input of step 5 beside the value i1[5], but these two are one input, and
// `i1[t] = i1[5]` holds at step 5. phi_inf asks too much there. The steps before are
// asked by the body alone, and phi_inf from step 5 on, where every input it
// quantifies is a new one. An output at a fixed step does no harm, as the program
// can take the same value for both. A clause over fixed steps alone is no part of
// the search and counts for nothing.
template <NodeType node>
int_t last_fixed_input(tref fm) {
	using tau = tree<node>;
	int_t last = -1;
	for (tref c : get_cnf_wff_clauses<node>(fm)) {
		const trefs vs = tau::get(c).select_top(is_child<node, tau::io_var>);
		if (std::ranges::all_of(vs, is_io_initial<node>)) continue;
		for (tref v : vs)
			if (is_io_initial<node>(v) && tau::get(v).is_input_variable())
				last = std::max(last, get_io_time_point<node>(v));
	}
	return last;
}

// The continuation @p fm of an always part with @p lookback, asked from
// @p start_time, as one that asks nothing before the time point @p from:
// `[t < from] || fm`. A run decides the constraint at each step. The search for the
// step of a goal does not (to_unbounded_continuation), but its always part looks a step
// back, and there the constraint is a flag stream, as those of the body are
// (transform_ctn_to_streams): the rule of the flag reads the step before too. A part
// that looks no step back keeps the constraint, since with a lookback of one it
// would first be asked at step 1, and with it each part beside it.
template <NodeType node>
result<tref> asked_from_time_point(tref fm, const int_t from,
	const int_t lookback, const int_t start_time)
{
	using tau = tree<node>;
	result<tref> r;
	fm = tau::build_wff_or(tau::build_wff_ctn_lt(tau::get(tau::ctnvar, "t"),
		tau::get_num(static_cast<uint64_t>(from))), fm);
	if (lookback == 0) return r.with_value(fm);
	tref initials = tau::_T(), rules = tau::_T();
	TAU_TRY(fm, transform_ctn_to_streams<node>(fm, initials, rules, lookback,
		start_time, false));
	return r.with_value(tau::build_wff_and(fm,
		tau::build_wff_and(rules, initials)));
}

/**
 * @internal
 * @brief Compute the unbounded (infinite-horizon) continuation of a single
 * `always` statement: the formula obtained by unrolling the recurrence
 * until it reaches a fixpoint, then checking that formula stays
 * satisfiable across every initial time step.
 *
 * Assumes the formula has run through the normalizer before and is a
 * single `always` statement (with the `always` wrapper optionally already
 * stripped).
 * @tparam node Tree node type.
 * @param fm The `always`-part local specification (or the whole `wff_always`
 * node) to compute the continuation of.
 * @param start_time Time step at which execution begins.
 * @param output When `true`, print diagnostic fixpoint information via
 * `print_fixpoint_info`.
 * @param warm_up Lookback of the always part @p fm is a part of, when it
 * reads further back than @p fm: @p fm is first asked @p warm_up steps
 * after @p start_time, as that always part is.
 * @param use Who reads the result (`continuation_use`). With `verdict` a far
 * fixed step of an always part with no sometimes clause is decided by the
 * backward walk, whose non-F value is the condition on the first steps under
 * which the always part holds, not a continuation to execute.
 * @return A result carrying `F` if the always-part is unsatisfiable at
 * some initial time step; otherwise the unbounded continuation formula
 * (still wrapped in `always` if the recurrence remains open-ended). A
 * failed result means the fixpoint search stopped without a fixpoint
 * (an undecided implication or solver question) or a normalization
 * failed.
 * @endinternal
 *
 * @par Example
 * `transform_to_execution` calls this on the always-part of a spec before
 * combining it with any `sometimes` clauses. For the always-part of the
 * test case "smaller_lookback_one_st" in
 * tests/integration/satisfiability/test_integration-satisfiability-bool.cpp
 * (`o1[t] = o1[t-1] && o1[t-1] = 1`), `always_to_unbounded_continuation`
 * conceptually determines that `o1` is forced to be constantly `1` from
 * time step 1 onward and returns a formula equivalent to that recurrence
 * (satisfiable). For the always-part of "equal_lookback_one_st"
 * (`o1[t-1] = 0`), it likewise returns a satisfiable continuation (`o1`
 * constantly `0`); it is the combination with the conflicting `sometimes`
 * clause elsewhere in `transform_to_execution` that later makes the whole
 * spec unsatisfiable. This is illustrative rather than a literal
 * `create_spec`/`CHECK` snippet, since `always_to_unbounded_continuation`
 * is called on an already-extracted always-part fragment, not a fresh
 * spec string.
 */
template <NodeType node>
result<tref> always_to_unbounded_continuation(tref fm,
	const int_t start_time, const bool output, const int_t warm_up = 0,
	const continuation_use use = continuation_use::head)
{
	using tau = tree<node>;
	result<tref> r;

	LOG_TRACE << "always_to_unbounded_continuation/fm: " << LOG_FM(fm);

	DBG({ auto nbc = has_no_boolean_combs_of_models<node>(fm);
		assert(nbc.has_value() && nbc.value()); })

	if (tau::get(fm).child_is(tau::wff_always)) fm = tau::trim2(fm);

	// Each unrolled step of a U, R, W, S or T body puts that operator
	// under a quantifier, where no implication is decided: the fixpoint
	// search would stop at its first implication without a result.
	if (tau::get(fm).find_top([](tref n) {
		return is_child<node>(n, tau::wff_until)
			|| is_child<node>(n, tau::wff_release)
			|| is_child<node>(n, tau::wff_weak_until)
			|| is_child<node>(n, tau::wff_since)
			|| is_child<node>(n, tau::wff_trigger);
	})) return r.with_error(code::unsupported_operation,
		"an always-part with U, R, W, S or T has no step-by-step "
		"continuation; only the LTL pipeline decides it",
		{{label::value, truncate_for_message(TAU_TO_STR(fm))}});

	// A reader that only tests the value for F: a far fixed step is decided
	// by the backward walk (above), which gives the decision back to the
	// step-by-step computation below wherever it is not exact.
	if (use == continuation_use::verdict && continuation_schedule_mode
		!= continuation_schedule_setting::off)
	{
		const auto plan = plan_continuation_schedule<node>(fm, start_time,
			warm_up);
		if (plan.engaged) {
			++continuation_schedule_engaged;
			if (auto v = verdict_by_schedule<node>(plan, output)) {
				++continuation_schedule_answered;
				LOG_TRACE << "always_to_unbounded_continuation/"
					"verdict: " << LOG_FM(*v);
				return r.with_value(*v);
			}
		}
	}

	// Preparation to transform flags to output streams
	TAU_TRY(auto frame, head_continuation_frame<node>(fm, start_time,
		warm_up, false));
	fm = frame.body;
	tref flag_initials = frame.flag_initials;
	trefs io_vars = frame.io_vars;
	const auto& initials = frame.initials;
	int_t lookback = frame.lookback;
	const int_t point_after_inits = frame.point_after_inits;
	const int_t search_start = frame.search_start;
	TAU_TRY(auto ubd_ctn_steps, find_fixpoint_phi<node>(fm, flag_initials,
		io_vars, initials, search_start));
	auto [ubd_ctn, steps] = ubd_ctn_steps;

	{
		TAU_TRY(auto normed, normalize_non_temp<node>(ubd_ctn));
		ubd_ctn = normed;
	}
	ubd_ctn = transform_back_non_initials<node>(ubd_ctn, point_after_inits - 1);
	LOG_DEBUG << "Unbounded continuation phi_inf back in relative time: "
		<< LOG_FM(ubd_ctn);

	// Run phi_inf until all initial conditions are taken into account
	const trefs body_vars = std::exchange(io_vars,
		tau::get(ubd_ctn).select_top(is_child<node, tau::io_var>));
	tref run = tau::_T();
	TAU_TRY(const int_t s, checked_time_point(
		int64_t{ start_time } + lookback));
	const int_t exact_from = std::max(s, last_fixed_input<node>(fm));
	// // In case no initial condition is being checked
	// // we still need to check a run once
	bool conjunct_with_run = true;
	int_t run_end = search_start;
	if (run_end <= s) {
		TAU_TRY(run_end, checked_time_point(int64_t{ s } + 1));
		conjunct_with_run = false;
	}
	// With only absolute reads transform_io_var is the identity at
	// every step. The nonempty run is then a conjunction of copies
	// of the same formula. Check it once, keeping its absolute indices
	// and thus the original time order of input and output choices.
	if (run_end - int64_t{ s } > 1 && exact_from == s
		&& std::ranges::all_of(io_vars, [](tref v) {
			return is_io_initial<node>(v);
		})) run_end = s + 1;
	// variable furthest back needs to pass all initial conditions
	for (int_t t = s; t < run_end; ++t) {
		// The run reaches one step past the last fixed step, however far
		// that is, and each step normalizes the whole run so far: a far
		// fixed step makes this loop long and every step slower. It stops
		// at the user's limits at every step.
		check_limits();
		TAU_TRY(tref current_step, t < exact_from
			? fm_at_time_point<node>(fm, body_vars, t)
			: fm_at_time_point<node>(ubd_ctn, io_vars, t));
		run = tau::build_wff_and(run, current_step);
		LOG_DEBUG << "Run of the always part, by phi_inf from time point "
			<< exact_from << " on, up to time point " << t << ": "
			<< LOG_FM(run);

		TAU_TRY(auto normed_run, normalize_non_temp<node>(run));
		run = normed_run;
		// Check if run is still sat. The run of the last step decides
		// alone: a later run is the conjunction of an earlier one with
		// more steps, so it is unsat when an earlier one is, and an
		// earlier one is sat when it is (dropping conjuncts, and the
		// quantifiers of the variables only they read, only weakens the
		// time-compatible quantification). The earlier checks only stop
		// an unsat run sooner; each quantifies the whole run so far, so
		// they are made after 1, 2, 4, 8, ... steps, and at once when the
		// run normalizes to F: an unsat run stops within twice the steps
		// it needs, and a long run asks the solver a logarithmic number
		// of times instead of once per step.
		const int64_t done = int64_t{ t } - s + 1;
		if (t + 1 < run_end && (done & (done - 1)) != 0
			&& !tau::get(run).equals_F()) continue;
		TAU_TRY(auto sat, is_run_satisfiable<node>(run));
		if (!sat) {
			LOG_DEBUG << "Run is unsat at time point " << t
				<< ": the initial conditions contradict phi_inf";
			print_fixpoint_info(
				"Temporal normalization of G specification reached fixpoint after "
				+ std::to_string(steps) +
				" steps, yielding the result: ",
				TAU_TO_STR(tau::_F()), output);
			return r.with_value(tau::_F());
		}
	}
	// Whoever plays the value asks it at every step, and phi_inf is part of it
	// from exact_from on. Its steps before are the body at each of them, which
	// the run holds.
	if (exact_from > s) {
		TAU_TRY(ubd_ctn, asked_from_time_point<node>(ubd_ctn, exact_from,
			lookback, start_time));
	}
	TAU_TRY(auto normed_result, normalize_non_temp<node>(
		conjunct_with_run ? tau::build_wff_and(ubd_ctn, run) : ubd_ctn));
	tref result = normed_result;
	print_fixpoint_info(
		"Temporal normalization of G specification reached fixpoint after "
		+ std::to_string(steps) + " steps, yielding the result: ",
		TAU_TO_STR(tau::get(result).child_is(tau::wff_always)
			? tau::trim2(result) : result), output);

	LOG_TRACE << "always_to_unbounded_continuation/result: " << LOG_FM(result);
	return r.with_value(result);
}

// ---------------------------------------------------------------------------
// Far fixed steps, the run side (far_run, build_far_run).
//
// For a part whose always body is plain (no other temporal operator, no
// arithmetic, cast, reference or quantifier, no constant), whose
// relation reads no fixed position, and whose run of the step-by-step
// computation reaches a far fixed step, the executable is built as
//   X = U && Init && Fx && AND_{s <= u < run_end} U@u
// with the frame of that computation (head_continuation_frame): Init the
// initial values of the flags, Fx the clauses of the body over fixed
// positions, and U the tail fixpoint of the relation without them, made
// relative. Since Init && Fx shares no variable with the window of the
// fixpoint search, the step-by-step fixpoint is Init && Fx && U, so X is
// equivalent to the step-by-step executable. The interpreter reads the same
// numbers from both (the highest fixed position, the lookback) when U is
// anchored at the step the search starts at and keeps a relevant variable at
// its deepest shift, and a relevant variable is at the last position of X:
// each is checked here on the small U and the fixed conjuncts (relevant: U
// does not imply its universal closure over the variable; at the last
// position: fixed there by a fixed conjunct, by U, or by U keeping a value
// a fixed conjunct pins at s - 1 or later), and a part that fails a check
// takes the step-by-step build. The walk keeps the state of X's conjuncts at
// every step from s on: a warm-up step t of the part then asks U, the fixed
// conjuncts of X from t up to max(t, s), and the walk state at max(t, s),
// which has the same solutions as X under the values the run played.
// ---------------------------------------------------------------------------

/** @internal @copydoc far_run::state_at @endinternal */
template <NodeType node>
tref far_run<node>::state_at(int_t m) const {
	using tau = tree<node>;
	if (m > P) return tau::_T();
	if (auto it = states.find(m); it != states.end()) return it->second->get();
	for (const jumped& j : jumps) {
		if (m < j.lo || m > j.hi) continue;
		const int_t anchor = j.hi + 1;
		size_t k = static_cast<size_t>(int64_t{ anchor } - m);
		if (j.period && j.lambda > 0 && k >= j.mu)
			k = j.mu + (k - j.mu) % j.lambda;
		if (k >= j.seq.size()) return nullptr;
		return shift_state_io_vars<node>(j.seq[k]->get(), j.first,
			m - anchor);
	}
	return nullptr;
}

/** @internal @copydoc far_run::surrogate @endinternal */
template <NodeType node>
tref far_run<node>::surrogate(int_t t) const {
	using tau = tree<node>;
	const int_t m = std::max(t, s);
	tref w = state_at(m);
	if (!w) return nullptr;
	tref z = U->get();
	for (auto it = fixed.lower_bound(t); it != fixed.end() && it->first < m;
		++it) z = tau::build_wff_and(z, it->second->get());
	return tau::build_wff_and(z, w);
}

// The conjunction of @p fs[lo, hi) as a balanced tree: its depth grows with
// the logarithm of their number, so no walker of the executable recurses as
// deep as the far step.
template <NodeType node>
tref far_balanced_and(const trefs& fs, size_t lo, size_t hi) {
	using tau = tree<node>;
	if (lo >= hi) return tau::_T();
	if (hi - lo == 1) return fs[lo];
	const size_t mid = lo + (hi - lo) / 2;
	return tau::build_wff_and(far_balanced_and<node>(fs, lo, mid),
		far_balanced_and<node>(fs, mid, hi));
}

// Whether @p fm, a formula over fixed positions, depends on the io var @p v:
// fm does not imply `all v fm`. Empty when undecided.
template <NodeType node>
std::optional<bool> far_relevant(tref fm, tref v) {
	using tau = tree<node>;
	auto closed = normalize_non_temp<node>(tau::build_wff_all(v, fm, false));
	if (!closed.has_value()) return std::nullopt;
	tref c = closed.value();
	if (tau::get(c).find_top(is_quantifier<node>)) return std::nullopt;
	auto impl = is_nso_impl<node>(fm, c);
	if (!impl.has_value()) return std::nullopt;
	return !impl.value();
}

// Whether @p fm, a formula over fixed positions up to @p top, fixes the
// output @p x at @p top given its other variables: fm, fm with x read one
// step later (a position fm does not name) and the two values different
// is unsatisfiable. Empty when undecided.
template <NodeType node>
std::optional<bool> far_determined(tref fm, tref x, int_t top) {
	using tau = tree<node>;
	tref y = tau::trim(build_out_var_at_n<node>(get_var_name_node<node>(x),
		top + 1, tau::get(x).get_ba_type()));
	subtree_map<node, tref> to_y;
	to_y.emplace(x, y);
	tref other = rewriter::replace<node>(fm, to_y);
	tref differ = tau::build_wff_neg(tau::build_bf_eq_0(tau::build_bf_xor(
		tau::get(tau::bf, x), tau::get(tau::bf, y))));
	auto sat = is_non_temp_nso_satisfiable<node>(tau::build_wff_and(fm,
		tau::build_wff_and(other, differ)));
	if (!sat.has_value()) return std::nullopt;
	return !sat.value();
}

// The last and the first position a formula over fixed positions names;
// (-1, -1) when it names none.
template <NodeType node>
std::pair<int_t, int_t> far_position_range(tref f) {
	using tau = tree<node>;
	int_t q = -1, m = -1;
	for (tref v : tau::get(f).select_top(is_child<node, tau::io_var>)) {
		const int_t tp = get_io_time_point<node>(v);
		q = q < 0 ? tp : std::max(q, tp);
		m = m < 0 ? tp : std::min(m, tp);
	}
	return { q, m };
}

// Whether the always body @p fm has the plain shape the run side covers: no
// other temporal operator, no reference, no arithmetic or shift operator, no
// cast, min or max, no quantifier, no capture and no uninterpreted constant;
// each formula node is a connective, an equation, a disequation, a time
// constraint or a truth value.
template <NodeType node>
bool far_plain_body(tref fm) {
	using tau = tree<node>;
	return !tau::get(fm).find_top([](tref n) {
		const auto& t = tau::get(n);
		for (size_t nt : { size_t{ tau::bf_fall }, size_t{ tau::bf_fex },
			size_t{ tau::bf_min }, size_t{ tau::bf_max },
			size_t{ tau::bf_ref }, size_t{ tau::wff_ref },
			size_t{ tau::bf_cast }, size_t{ tau::bf_shr },
			size_t{ tau::bf_shl }, size_t{ tau::bf_add },
			size_t{ tau::bf_sub }, size_t{ tau::bf_mod },
			size_t{ tau::bf_mul }, size_t{ tau::bf_div },
			size_t{ tau::capture }, size_t{ tau::uconst_name },
			size_t{ tau::ref } })
			if (t.is(nt)) return true;
		if (!t.is(tau::wff)) return false;
		if (!t.has_child()) return true;
		const size_t c = t[0].value.nt;
		for (size_t nt : { size_t{ tau::wff_and }, size_t{ tau::wff_or },
			size_t{ tau::wff_neg }, size_t{ tau::wff_imply },
			size_t{ tau::wff_rimply }, size_t{ tau::wff_equiv },
			size_t{ tau::wff_xor }, size_t{ tau::wff_conditional },
			size_t{ tau::bf_eq }, size_t{ tau::bf_neq },
			size_t{ tau::constraint }, size_t{ tau::wff_t },
			size_t{ tau::wff_f } })
			if (c == nt) return false;
		return true;
	});
}

template <NodeType node>
tref far_run<node>::omitted_prefix() const {
	if (!last_instance) return tree<node>::_T();
	trefs instances;
	for (int_t t = s; t < P; ++t) {
		check_limits();
		instances.push_back(shift_state_io_vars<node>(
			last_instance->get(), 0, t - P));
	}
	return far_balanced_and<node>(instances, 0, instances.size());
}

/** @internal @copydoc build_far_run @endinternal */
template <NodeType node>
far_build<node> build_far_run(tref clause, const int_t start_time,
	const int_t warm_up)
{
	return build_far_run_with_walk<node>(clause, start_time, warm_up, false);
}

template <NodeType node>
far_build<node> build_far_run_with_walk(tref clause, int_t start_time,
	int_t warm_up, bool omit_prefix)
{
	using tau = tree<node>;
	using why = continuation_run_fallback_reason;
	far_build<node> none;
	auto fallback = [&none](why w) {
		++continuation_run_fallback[static_cast<size_t>(w)];
		LOG_DEBUG << "The far part takes the step-by-step build (reason "
			<< static_cast<size_t>(w) << ")";
		return none;
	};
	if (continuation_run_mode == continuation_schedule_setting::off)
		return none;
	const bool force = continuation_run_mode
		== continuation_schedule_setting::force;
	const size_t node_cap = continuation_run_attempt_nodes;
	auto too_big = [node_cap](tref f) {
		return node_cap != 0 && log_unfolded_size<node>(f, node_cap)
			> node_cap;
	};
	if (!clause || !tau::get(clause).child_is(tau::wff_always)) return none;
	const tref fm = tau::trim2(clause);
	// a plain body, read as x[t], x[t-k] or x[k]
	if (!far_plain_body<node>(fm)) return fallback(why::qe_fragment);
	for (tref v : tau::get(fm).select_top(is_child<node, tau::io_var>)) {
		const size_t ty = tau::get(v).get_ba_type();
		if (pack_type_is_non_aba_omcat<node>(ty)
			|| pack_type_is_dense_order<node>(ty))
				return fallback(why::shape);
		const auto& io = tau::get(v).is(tau::io_var)
			? tau::get(v) : tau::get(v)[0];
		const auto& off = io[1];
		if (off.children_size() != 1) return fallback(why::shape);
		const auto& o = off[0];
		if (!o.is_integer() && !o.is(tau::shift) && !o.is(tau::variable))
			return fallback(why::shape);
	}
	// the frame of the step-by-step computation, the initial values of the
	// flags one literal each; the always part is asked from the deeper of
	// its own lookback and the clause's, as transform_to_execution asks it
	const int_t aw_warm_up = std::max(get_max_shift<node>(tau::get(clause)
		.select_top(is_child<node, tau::io_var>)), warm_up);
	auto fr_r = head_continuation_frame<node>(fm, start_time, aw_warm_up,
		true);
	if (!fr_r.has_value()) return fallback(why::shape);
	const continuation_frame<node> fr = fr_r.value();
	// Fx: the clauses over fixed positions only; the relation: the others
	trefs fx;
	tref rel = tau::_T();
	for (tref c : get_cnf_wff_clauses<node>(fr.body)) {
		const trefs vs = tau::get(c).select_top(is_child<node, tau::io_var>);
		const bool is_fixed = !vs.empty()
			&& !tau::get(c).find_top(is<node, tau::constraint>)
			&& std::all_of(vs.begin(), vs.end(), [](tref v) {
				return is_io_initial<node>(v); });
		if (is_fixed) fx.push_back(c);
		else rel = tau::build_wff_and(rel, c);
	}
	if (tau::get(rel).find_top(is<node, tau::constraint>))
		return fallback(why::shape);
	const trefs rel_io = tau::get(rel).select_top(
		is_child<node, tau::io_var>);
	// no pinned position: the relation reads relative positions only
	for (tref v : rel_io)
		if (is_io_initial<node>(v)) return fallback(why::pinned);
	// the fixed conjuncts by their last position, none before 0
	std::map<int_t, trefs> fixed_at;
	int_t spread = 0;
	const trefs* groups[] = { &fr.init_list, &fx };
	for (const trefs* group : groups)
		for (tref c : *group) {
			const auto [q, m] = far_position_range<node>(c);
			if (q < 0 || m < 0) return fallback(why::shape);
			fixed_at[q].push_back(c);
			spread = std::max(spread, q - m);
		}
	// the numbers of the step-by-step computation
	const int64_t s64 = int64_t{ start_time } + fr.lookback;
	const int_t ss = fr.search_start;
	if (s64 >= int64_t{ ss } || int64_t{ ss } >= last_time_point)
		return none;
	const int_t s = static_cast<int_t>(s64);
	const int_t run_end = ss, P = ss - 1;
	if (!force && int64_t{ run_end } - s <= continuation_run_min_run)
		return none;
	if (!fixed_at.empty() && fixed_at.rbegin()->first > P)
		return fallback(why::shape);
	++continuation_run_engaged;
	// U: the tail fixpoint of the relation alone, as the step-by-step
	// search finds it with the fixed conjuncts
	const std::set<std::pair<std::string, int_t>> no_initials;
	auto tail = find_fixpoint_phi<node>(rel, tau::_T(), rel_io, no_initials,
		ss);
	if (!tail.has_value()) return fallback(why::tail);
	const int_t steps = tail.value().second;
	if (continuation_run_attempt_iters != 0 && steps >= 0
		&& static_cast<size_t>(steps) > continuation_run_attempt_iters)
		return fallback(why::attempt_budget);
	auto normed = normalize_non_temp<node>(tail.value().first);
	if (!normed.has_value()) return fallback(why::tail);
	const tref psi_c = normed.value();
	if (tau::get(psi_c).find_top(is_quantifier<node>))
		return fallback(why::qe_fragment);
	// a false tail refutes the part: the step-by-step build says so
	if (tau::get(psi_c).equals_F()) return fallback(why::tail);
	if (too_big(psi_c)) return fallback(why::attempt_budget);
	const tref U = transform_back_non_initials<node>(psi_c,
		fr.point_after_inits - 1);
	const trefs U_io = tau::get(U).select_top(is_child<node, tau::io_var>);
	const trefs pc_io = tau::get(psi_c).select_top(
		is_child<node, tau::io_var>);
	const int_t L_rel = get_max_shift<node>(rel_io);
	// the variables shown relevant, for the decode check below
	trefs relevant;
	auto relevant_at = [&](int_t pos) {
		for (tref v : pc_io) {
			if (!is_io_initial<node>(v)
				|| get_io_time_point<node>(v) != pos) continue;
			if (auto rv = far_relevant<node>(psi_c, v); rv && *rv) {
				relevant.push_back(v);
				return true;
			}
		}
		return false;
	};
	// The anchor: the relation names no variable, or reads its own step
	// only, or a relevant variable of the tail is at the step the search
	// starts at, the greatest position the tail names.
	if (!rel_io.empty() && L_rel != 0
		&& !(get_lookback_after_normalization<node>(pc_io) == ss
			&& relevant_at(ss)))
		return fallback(why::cert_anchor);
	// The lookback: a relevant variable at the deepest shift.
	if (L_rel != 0 && !relevant_at(ss - L_rel))
		return fallback(why::cert_lookback);
	if (get_max_shift<node>(U_io) != L_rel)
		return fallback(why::cert_lookback);
	// The highest fixed position, P: a fixed conjunct over P alone that is
	// not valid, or an output the tail fixes at its own step.
	bool hip_ok = false, decode_ok = false;
	auto non_atomless = [](tref v) {
		return !pack_type_is_atomless<node>(tau::get(v).get_ba_type());
	};
	if (auto it = fixed_at.find(P); it != fixed_at.end())
		for (tref c : it->second) {
			if (far_position_range<node>(c).second != P) continue;
			auto sat = is_non_temp_nso_satisfiable<node>(
				tau::build_wff_neg(c));
			if (!sat.has_value() || !sat.value()) continue;
			hip_ok = true;
			const trefs cv = tau::get(c).select_top(
				is_child<node, tau::io_var>);
			if (std::all_of(cv.begin(), cv.end(), non_atomless))
				decode_ok = true;
		}
	if (!hip_ok) {
		std::set<std::string> tried;
		for (tref v : pc_io) {
			if (!is_io_initial<node>(v) || get_io_time_point<node>(v) != ss
				|| tau::get(v).is_input_variable()
				|| !tried.insert(get_var_name<node>(v)).second) continue;
			if (auto d = far_determined<node>(psi_c, v, ss); d && *d) {
				hip_ok = true;
				relevant.push_back(v);
				break;
			}
		}
	}
	// Or a stream that a fixed conjunct over it alone pins at a step e with
	// e + 1 >= s to a value the tail keeps from one step to the next: the
	// instances of U from e + 1 to P carry the value to P, so X fixes x[P],
	// which the instance of U at P names. The flag of a time constraint
	// such as the guard of G([t > 0] -> o1[t] = o1[t-1]) is one: its last
	// initial value is the one its rule keeps, while the tail alone fixes
	// neither the flag nor o1 at its own step.
	if (!hip_ok) {
		// the last position each stream is pinned at alone, from s - 1 on
		std::map<std::string, std::pair<int_t, trefs>> pins;
		for (const auto& [q, cs] : fixed_at) {
			if (int64_t{ q } + 1 < int64_t{ s }) continue;
			for (tref c : cs) {
				const trefs cv = tau::get(c).select_top(
					is_child<node, tau::io_var>);
				if (cv.empty() || std::any_of(cv.begin(), cv.end(),
					[&cv](tref v) { return v != cv[0]; })) continue;
				auto& pin = pins[get_var_name<node>(cv[0])];
				if (pin.second.empty() || pin.first < q)
					pin = { q, trefs{} };
				pin.second.push_back(c);
			}
		}
		auto value_is = [](tref x, bool one) {
			const tref b = tau::get(tau::bf, x);
			return tau::build_bf_eq_0(one ? tau::build_bf_neg(b) : b);
		};
		auto unsat = [](tref f) {
			auto sat = is_non_temp_nso_satisfiable<node>(f);
			return sat.has_value() && !sat.value();
		};
		for (const auto& [name, pin] : pins) {
			if (hip_ok) break;
			const int_t e = pin.first;
			tref xs = nullptr, xp = nullptr;
			for (tref v : pc_io) {
				if (!is_io_initial<node>(v)
					|| get_var_name<node>(v) != name) continue;
				const int_t tp = get_io_time_point<node>(v);
				if (tp == ss) xs = v;
				else if (tp == ss - 1) xp = v;
			}
			if (!xs) continue;
			const tref xe = tau::get(pin.second[0]).select_top(
				is_child<node, tau::io_var>)[0];
			// one stream: x at e, at the step before and at the step of U
			const size_t ty = tau::get(xs).get_ba_type();
			if (tau::get(xe).get_ba_type() != ty
				|| (xp && tau::get(xp).get_ba_type() != ty)) continue;
			// the instance of U after e reads the pinned position itself
			if (xp && e < P) {
				auto inst = fm_at_time_point<node>(U, U_io, e + 1);
				if (!inst.has_value()) continue;
				const trefs iv = tau::get(inst.value()).select_top(
					is_child<node, tau::io_var>);
				if (std::find(iv.begin(), iv.end(), xe) == iv.end())
					continue;
			}
			tref pinned = tau::_T();
			for (tref c : pin.second)
				pinned = tau::build_wff_and(pinned, c);
			for (bool one : { false, true }) {
				if (!unsat(tau::build_wff_and(pinned,
					tau::build_wff_neg(value_is(xe, one))))) continue;
				tref kept = tau::build_wff_and(psi_c,
					tau::build_wff_neg(value_is(xs, one)));
				if (xp) kept = tau::build_wff_and(kept,
					value_is(xp, one));
				if (!unsat(kept)) continue;
				hip_ok = true;
				relevant.push_back(xs);
				break;
			}
		}
	}
	if (!hip_ok) return fallback(why::cert_hip);
	// The decode: a relevant variable of a type that is not atomless, so
	// that the atom-by-atom decode of a step applies in neither executable.
	if (!decode_ok && std::none_of(relevant.begin(), relevant.end(),
		non_atomless)) return fallback(why::cert_decode);
	// The walk, from P back to s: W_m = C_m && ex [m+1] W_{m+1}, C_m the
	// fixed conjuncts with last position m and U at m. A stretch where C_m
	// is the same formula moved is jumped (jump_stretch).
	auto run = std::make_shared<far_run<node>>();
	run->s = s;
	run->run_end = run_end;
	run->P = P;
	run->U = tau::geth(U);
	for (const auto& [q, cs] : fixed_at) {
		tref conj = tau::_T();
		for (tref c : cs) conj = tau::build_wff_and(conj, c);
		run->fixed.emplace(q, tau::geth(conj));
	}
	// the pattern of the initial values at m moved to 0; a clause of Fx at
	// m makes m a step walked alone
	std::set<tref> fx_set(fx.begin(), fx.end());
	auto pattern = [&](int_t m) -> std::optional<trefs> {
		trefs pat;
		auto it = fixed_at.find(m);
		if (it == fixed_at.end()) return pat;
		for (tref c : it->second) {
			if (fx_set.contains(c)) return std::nullopt;
			pat.push_back(shift_state_io_vars<node>(c, 0, -m));
		}
		std::sort(pat.begin(), pat.end());
		return pat;
	};
	struct segment { int_t lo, hi; bool jumped; };
	std::vector<segment> segments;
	const int64_t window = std::max(L_rel, spread);
	const int64_t short_gap = continuation_schedule_short_gap > 0
		? int64_t{ continuation_schedule_short_gap }
		: std::max(int64_t{ 2 } * window + 2, int64_t{ 8 });
	{
		int_t lo = s;
		std::optional<trefs> lo_pat = pattern(s);
		auto close = [&](int_t hi) {
			const bool jumped = lo_pat.has_value()
				&& int64_t{ hi } - lo + 1 >= short_gap;
			segments.push_back({ lo, hi, jumped });
		};
		// Every position in a gap has the same empty pattern. Visit
		// only its first position and the positions with fixed clauses.
		for (int_t m = s + 1; m <= P; ) {
			check_limits();
			std::optional<trefs> pat = pattern(m);
			if (!pat || !lo_pat || *pat != *lo_pat) {
				close(m - 1);
				lo = m;
				lo_pat = std::move(pat);
			}
			auto it = fixed_at.lower_bound(m);
			if (it == fixed_at.end()) break;
			m = it->first == m ? m + 1 : it->first;
		}
		close(P);
	}
	size_t walked = 0;
	auto fail_of = [&](schedule_step_outcome o) {
		return fallback(o == schedule_step_outcome::keeps_quantifier
			? why::qe_fragment : why::walk);
	};
	auto c_at = [&](int_t m, int_t at, tref& out) {
		auto inst = fm_at_time_point<node>(U, U_io, at);
		if (!inst.has_value()) return false;
		out = inst.value();
		if (auto it = fixed_at.find(m); it != fixed_at.end())
			for (tref c : it->second) out = tau::build_wff_and(out,
				m == at ? c : shift_state_io_vars<node>(c, 0, at - m));
		return true;
	};
	tref w = tau::_T();
	for (auto it = segments.rbegin(); it != segments.rend(); ++it) {
		const int_t lo = it->lo, hi = it->hi;
		if (!it->jumped) {
			for (int_t m = hi; m >= lo; --m) {
				check_limits();
				if (++walked > continuation_schedule_max_entries)
					return fallback(why::size);
				tref cm = nullptr, out = nullptr;
				if (!c_at(m, m, cm)) return fallback(why::walk);
				const auto o = normalized_state<node>(tau::build_wff_and(
					cm, quantify_free_at<node>(w, m + 1)), out);
				if (o != schedule_step_outcome::ok) return fail_of(o);
				if (too_big(out)) return fallback(why::attempt_budget);
				run->states.emplace(m, tau::geth(out));
				w = out;
			}
			continue;
		}
		// a jumped stretch, anchored at the step after it
		const int_t anchor = hi + 1;
		const int_t first = static_cast<int_t>(int64_t{ anchor } - window);
		for (tref v : tau::get(w).select_top(is_child<node, tau::io_var>)) {
			const int_t tp = get_io_time_point<node>(v);
			if (!is_io_initial<node>(v) || tp < first || tp > anchor)
				return fallback(why::walk);
		}
		tref seg = nullptr;
		if (!c_at(lo, anchor, seg)) return fallback(why::walk);
		auto step = [&](const tref& prev, tref& next) {
			const tref moved = shift_state_io_vars<node>(prev, first, 1);
			return normalized_state<node>(tau::build_wff_and(seg,
				quantify_free_at<node>(moved, anchor + 1)), next);
		};
		auto equiv = [](const tref& a, const tref& b) {
			if (tau::get(a) == tau::get(b)) return true;
			auto ab = is_nso_impl<node>(a, b);
			if (!ab.has_value() || !ab.value()) return false;
			auto ba = is_nso_impl<node>(b, a);
			return ba.has_value() && ba.value();
		};
		const int64_t n = int64_t{ hi } + 1 - lo;
		const auto jr = jump_stretch<tref, idni::subtree_less<node>>(w, n,
			continuation_schedule_max_entries, step, equiv);
		using kind = typename schedule_jump<tref>::kind;
		if (jr.what == kind::is_false || jr.what == kind::fallback)
			return fallback(why::walk);
		typename far_run<node>::jumped j;
		j.lo = lo;
		j.hi = hi;
		j.first = first;
		j.period = jr.what == kind::period;
		j.mu = jr.mu;
		j.lambda = jr.lambda;
		for (tref x : jr.seq) {
			if (too_big(x)) return fallback(why::attempt_budget);
			j.seq.push_back(tau::geth(x));
		}
		w = shift_state_io_vars<node>(jr.at(n), first, lo - anchor);
		run->jumps.push_back(std::move(j));
	}
	// the verdict: the fixed conjuncts before s with W_s
	tref low = tau::_T();
	for (auto it = fixed_at.begin(); it != fixed_at.end() && it->first < s;
		++it) for (tref c : it->second) low = tau::build_wff_and(low, c);
	auto sat = is_run_satisfiable<node>(tau::build_wff_and(low, w));
	if (!sat.has_value() || !sat.value()) return fallback(why::walk);
	// The interpreter asks the walk at every step before P. At P
	// the earlier instances hold in the history it has played, so
	// only the instance at P still needs to be checked. Keep that
	// instance to preserve the last position, and to reconstruct the
	// others by translation if the walk is dropped. A fixed read in
	// U would not translate with the other reads.
	const bool compact = omit_prefix && s < P && !U_io.empty()
		&& std::ranges::none_of(U_io, [](tref v) {
			return is_io_initial<node>(v);
		});
	trefs conj;
	conj.reserve(fr.init_list.size() + fx.size() + 1);
	conj.insert(conj.end(), fr.init_list.begin(), fr.init_list.end());
	conj.insert(conj.end(), fx.begin(), fx.end());
	if (!tau::get(U).equals_T())
		for (int_t u = compact ? P : s; u < run_end; ++u) {
			check_limits();
			auto inst = fm_at_time_point<node>(U, U_io, u);
			if (!inst.has_value()) return fallback(why::shape);
			if (compact) run->last_instance = tau::geth(inst.value());
			conj.push_back(inst.value());
		}
	far_build<node> res;
	res.executable = tau::build_wff_and(U,
		far_balanced_and<node>(conj, 0, conj.size()));
	if (compact && get_max_initial<node>(tau::get(res.executable)
		.select_top(is_child<node, tau::io_var>)) != P)
		return fallback(why::cert_hip);
	res.run = std::move(run);
	res.steps = steps;
	LOG_DEBUG << "Far part built with its walk: s = " << s << ", P = " << P
		<< ", lookback " << L_rel << ", " << segments.size()
		<< " stretches";
	return res;
}

// The outputs transform_to_eventual_variables adds for the early instances
// of the Nth sometimes body (early_instances_of_sometimes): `_eNw`, raised
// at the last fixed step k the body reads when an early instance holds, and
// `_eNm`, raised at a step t when the local part of the instance at t holds.
inline std::string early_witness_name(size_t n) {
	return "_e" + std::to_string(n) + "w";
}
inline std::string early_local_name(size_t n) {
	return "_e" + std::to_string(n) + "m";
}

/**
 * @internal
 * @brief The instances of a `sometimes` body asked before the last fixed
 * step it reads, as one disjunction over fixed steps.
 *
 * `transform_to_eventual_variables` meets a sometimes by the drop of a
 * flag, which implies the body at the step of the drop. A body that reads
 * a stream at a fixed step k, such as `i1[5]` in
 * `sometimes o1[t-2] = i1[5] && t < 4`, is known at a step t < k only once
 * step k has come: a drop at t would have to predict i1[5], although a
 * strategy can fill the instances before k (o1[0] = 0, o1[1] = 1) and know
 * at step k that one of them holds. The disjunction returned here meets
 * the sometimes at step k instead: it holds the instances at the steps
 * from @p start_time + @p st_lookback up to k - 1, each with its time
 * constraints evaluated at its step, so it implies the sometimes.
 *
 * The instances are kept off the inputs of their own steps where they can
 * be, whose game the normalizer decides in time exponential in the number
 * of instances (a minute for four, beyond two for six). The conjuncts of
 * the body that read no fixed step and no time constraint, its local part,
 * are asked at their own step instead: @p local receives their
 * conjunction, which the caller requires at each step t where the output
 * `_eNm[t]` (early_local_name) is raised, and the instance at t holds
 * `_eNm[t] != 0` in their place. That keeps the disjunction an implication
 * of the sometimes. Likewise a disjunct of the body that reads no fixed
 * step and no time constraint is left out of the instances: the drop of the
 * flag meets it at its own step. A conjunct that mixes a fixed step with an
 * input of its own step, such as `o1[t] = i1[5] + i1[t]`, cannot be split
 * off, and its input stays free in the instance: the game orders it as it orders
 * every stream at a fixed step, before the outputs of its step, so the
 * output at t answers it without seeing i1[5]. Closing that input
 * universally in the instance would make the output at t answer for every
 * value of it, and the instance F (a sometimes that holds then lost every
 * early instance, and `sat` answered F), and closing it existentially
 * would let the output at t see i1[5].
 * @tparam node Tree node type.
 * @param smt A `sometimes` clause (the wff whose child is the
 * `wff_sometimes`), before its time constraints become flag streams.
 * @param st_lookback Lookback of @p smt.
 * @param start_time Time step at which execution begins.
 * @param n Number of the sometimes clause, naming `_eNm`.
 * @param last_fixed [out] The last fixed step @p smt reads, -1 if none.
 * @param local [out] The local part of the body when the disjunction uses
 * `_eNm`, else nullptr.
 * @return A result carrying the disjunction, or `F` when @p smt reads no
 * fixed step after its first instance or no instance can hold; a failed
 * result when an instance cannot be normalized.
 * @endinternal
 */
template <NodeType node>
result<tref> early_instances_of_sometimes(tref smt, const int_t st_lookback,
	const int_t start_time, size_t n, int_t& last_fixed, tref& local)
{
	using tau = tree<node>;
	result<tref> r;
	local = nullptr;
	tref body = tau::trim2(smt);
	trefs io_vars = tau::get(body).select_top(is_child<node, tau::io_var>);
	last_fixed = -1;
	for (tref v : io_vars)
		if (is_io_initial<node>(v))
			last_fixed = std::max(last_fixed,
				get_io_time_point<node>(v));
	if (last_fixed <= start_time + st_lookback)
		return r.with_value(tau::_F());
	// The normalizer puts a stream read at a fixed step in place of an
	// output of the instance's step it equals (`o1[t] != i1[t]` beside
	// `o1[t] = i1[5]` comes as `i1[t] != i1[5]`), which ties an input of
	// the step to the fixed step. In the conjunction the output stands for
	// it again, an equivalent body, so that such a conjunct reads its own
	// step alone and is asked there (the local part below).
	{
		auto stream = [](tref side) -> tref {
			const auto& s = tau::get(side);
			return s.is(tau::bf) && s.has_child()
				&& s[0].child_is(tau::io_var) ? s.first() : nullptr;
		};
		trefs cs = get_cnf_wff_clauses<node>(body);
		subtree_map<node, tref> back;
		std::vector<char> defines(cs.size(), 0);
		for (size_t i = 0; i < cs.size(); ++i) {
			const auto& c = tau::get(cs[i]);
			if (!c.child_is(tau::bf_eq)) continue;
			const tref sides[2] = { c[0].first(), c[0].second() };
			for (size_t k = 0; k < 2; ++k) {
				const tref o = stream(sides[k]);
				const tref f = stream(sides[1 - k]);
				if (!o || !f || is_io_initial<node>(o)
					|| !tau::get(o).is_output_variable()
					|| !is_io_initial<node>(f)) continue;
				if (back.emplace(sides[1 - k], sides[k]).second)
					defines[i] = 1;
				break;
			}
		}
		if (!back.empty()) {
			for (size_t i = 0; i < cs.size(); ++i)
				if (!defines[i])
					cs[i] = rewriter::replace<node>(cs[i], back);
			body = tau::build_wff_and(cs);
			io_vars = tau::get(body).select_top(
				is_child<node, tau::io_var>);
		}
	}
	// Split off the local part
	trefs local_part, rest;
	for (tref c : get_cnf_wff_clauses<node>(body)) {
		const trefs vs = tau::get(c).select_top(is_child<node, tau::io_var>);
		bool is_local = !vs.empty()
			&& !tau::get(c).find_top(is<node, tau::constraint>);
		for (tref v : vs) if (is_io_initial<node>(v)) is_local = false;
		(is_local ? local_part : rest).push_back(c);
	}
	if (!local_part.empty() && !rest.empty()) {
		local = tau::build_wff_and(local_part);
		body = tau::build_wff_and(rest);
		io_vars = tau::get(body).select_top(is_child<node, tau::io_var>);
	}
	// The disjuncts of the body that read no fixed step and no time
	// constraint stay out of the instances: where one holds, the body holds
	// whatever the fixed steps hold, so the flag drops at that step without
	// predicting anything. Kept in, each instance would read every stream
	// they read, the inputs of its own step included, and the normalizer
	// decides those instances in time exponential in their number (over tau
	// comparisons, minutes for a fixed step 8 steps on).
	{
		const trefs disjuncts = get_dnf_wff_clauses<node>(body);
		trefs ahead;
		for (tref d : disjuncts) {
			const trefs vs = tau::get(d)
				.select_top(is_child<node, tau::io_var>);
			bool own_step = !vs.empty()
				&& !tau::get(d).find_top(is<node, tau::constraint>);
			for (tref v : vs) if (is_io_initial<node>(v)) own_step = false;
			if (!own_step) ahead.push_back(d);
		}
		if (!ahead.empty() && ahead.size() < disjuncts.size()) {
			body = tau::build_wff_or(ahead);
			io_vars = tau::get(body)
				.select_top(is_child<node, tau::io_var>);
		}
	}
	const size_t flag_type = get_ba_type_id<node>(bool_carrier_type<node>());
	tref early = tau::_F();
	for (int_t t = start_time + st_lookback; t < last_fixed; ++t) {
		TAU_TRY(tref instance, fm_at_time_point<node>(body, io_vars, t));
		subtree_map<node, tref> ctns;
		for (tref c : tau::get(instance)
				.select_top(is<node, tau::constraint>))
			ctns.emplace(c, ctn_holds_at<node>(c, t)
				? tau::_T_trimmed() : tau::_F_trimmed());
		if (!ctns.empty())
			instance = rewriter::replace<node>(instance, ctns);
		TAU_TRY(tref normed, normalize_non_temp<node>(instance));
		if (tau::get(normed).equals_F()) continue;
		if (local) normed = tau::build_wff_and(normed, tau::build_bf_neq_0(
			build_out_var_at_n<node>(tau::build_var_name(
				early_local_name(n)), t, flag_type)));
		early = tau::build_wff_or(early, normed);
	}
	return r.with_value(early);
}

/**
 * @internal
 * @brief Replace every `sometimes` sub-formula in a single normalized Tau
 * DNF clause with an "eventual variable" flag stream and a corresponding
 * `always`-part assumption, so that satisfiability of the `sometimes`
 * clauses can be decided as part of the always-part's fixpoint search.
 *
 * Assumes @p fm is a single normalized Tau DNF clause.
 * @tparam node Tree node type.
 * @param fm Normalized Tau DNF clause, possibly containing `always` and/or
 * `sometimes` sub-formulas.
 * @param reset_ctn_stream Forwarded to `transform_ctn_to_streams` for each
 * `sometimes` clause, to reset the flag-numbering counter.
 * @param start_time Time step at which execution begins.
 * @param aw_warm_up Lookback of the always part as written, when @p fm
 * carries its unbounded continuation instead, whose lookback can be
 * smaller: the always part asks nothing before this step.
 * @return A result carrying the pair `(res, max_st_lookback)`. If @p fm
 * has no `sometimes` sub-formula, `res` is `fm` unchanged and
 * `max_st_lookback` is `0`. Otherwise `res` is `fm` with each `sometimes`
 * clause replaced by a flag assumption folded into the `always`-part,
 * plus a new `sometimes` clause tracking when all flags have latched to
 * zero, and `max_st_lookback` is the greatest lookback among the original
 * `sometimes` clauses.
 * @endinternal
 *
 * @par Example
 * This is a deeper AST-to-AST transformation introducing generated flag
 * streams (`_e0`, `_e1`, ...), so the following is conceptual rather than
 * a literal `create_spec`/`CHECK` snippet. For the test case
 * "smaller_lookback_one_st" in
 * tests/integration/satisfiability/test_integration-satisfiability-bool.cpp
 * (`(always o1[t] = o1[t-1] && o1[t-1] = 1) && (sometimes o2[t] = 0)`),
 * `transform_to_eventual_variables` introduces a flag stream `_e0[t]` and
 * folds the assumption "once `_e0` transitions from nonzero to zero,
 * `o2[t] = 0` must hold at that time" into the always-part, replacing the
 * original `sometimes o2[t] = 0` with `sometimes _e0[t] = 0` (tracking
 * when the flag has latched). Since `o2` is otherwise unconstrained, this
 * flag can always be made to latch immediately, reflecting the spec's
 * satisfiability.
 */
// Assumes single normalized Tau DNF clause
template <NodeType node>
result<std::pair<tref, int_t>> transform_to_eventual_variables(tref fm,
	bool reset_ctn_stream, const int_t start_time,
	const int_t aw_warm_up = 0)
{
	using tau = tree<node>;
	result<std::pair<tref, int_t>> r;
	LOG_TRACE << "transform_to_eventual_variables/fm: " << LOG_FM(fm);
	const auto& t = tau::get(fm);
	trefs smt_fms = t.select_top(is_child<node, tau::wff_sometimes>);
	if (smt_fms.empty()) return r.with_value(std::make_pair(fm, 0));
	tref aw_fm = t.find_top(is_child<node, tau::wff_always>);

	int_t max_st_lookback = get_max_shift<node>(
		t.select_top_until(is_child<node, tau::io_var>,
					is_child<node, tau::wff_always>));

	int_t aw_lookback = 0;
	trefs aw_io_vars;
	if (aw_fm != nullptr) {
		aw_io_vars = tau::get(aw_fm)
				.select_top(is_child<node, tau::io_var>);
		aw_lookback = std::max(get_max_shift<node>(aw_io_vars),
								aw_warm_up);
	}

	// The flags look back over both lookbacks from start_time on, a sum of
	// the time points of the spec.
	const int64_t flag_reach =
		int64_t{ start_time } + max_st_lookback + aw_lookback;
	if (flag_reach > last_time_point)
		return r.with_error(code::unsupported_operation,
			no_time_point(flag_reach));
	const int_t flag_lookback = max_st_lookback + aw_lookback;

	size_t flag_type = get_ba_type_id<node>(bool_carrier_type<node>());
	tref ev_assm = tau::_T();
	tref ev_collection = tau::_0(flag_type);
	for (size_t n = 0; n < smt_fms.size(); ++n) {
		trefs st_io_vars = tau::get(smt_fms[n])
				.select_top(is_child<node, tau::io_var>);
		int_t st_lookback = get_max_shift<node>(st_io_vars);
		int_t last_fixed = -1;
		tref early_local = nullptr;
		TAU_TRY(tref early, early_instances_of_sometimes<node>(
			smt_fms[n], st_lookback, start_time, n, last_fixed,
			early_local));

		// Transform constant time constraints to io var in sometimes statement
		tref ctn_initials = tau::_T(), ctn_assm = tau::_T();
		TAU_TRY(tref transformed_smt, transform_ctn_to_streams<node>(
			smt_fms[n], ctn_initials, ctn_assm,
			flag_lookback, start_time,
			reset_ctn_stream && n == 0));
		smt_fms[n] = transformed_smt;
		st_io_vars = tau::get(smt_fms[n])
				.select_top(is_child<node, tau::io_var>);

		std::stringstream ss; ss << "_e" << n;
		tref out = tau::build_var_name(ss.str());
		// Build the eventual var flags based on the maximal lookback
		tref eNt_without_lookback = build_out_var_at_t<node>(
			out, flag_type, "t");
		tref eNt = build_flag_on_lookback<node>(out, "t",
						flag_lookback);
		tref eNt_prev = build_prev_flag_on_lookback<node>(out, "t",
						flag_lookback);
		// The flag drops at the step psi below is asked at, never before
		// it: the drop is an output of its step, chosen before the inputs
		// of later steps, so a drop k-1 steps before the current step of
		// a psi of lookback k >= 2 would have to predict the inputs psi
		// reads there (`sometimes i1[t] <= i1[t-2]` was refuted so). The
		// flag is then held up before its first possible drop.
		const int_t lookback = flag_lookback;
		int_t pinned = 1;
		if (st_lookback >= 2) {
			const int_t at = lookback - st_lookback;
			eNt = at == 0 ? build_out_var_at_t<node>(out, flag_type, "t")
				: build_out_var_at_t_minus<node>(out,
					static_cast<size_t>(at), flag_type, "t");
			eNt_prev = build_out_var_at_t_minus<node>(out,
				static_cast<size_t>(at + 1), flag_type, "t");
			pinned = st_lookback;
		}

		// The flag is up at step start_time + pinned - 1, the step the
		// first instance of the always part (at start_time +
		// max(lookback, 1), to_unbounded_continuation) reads as eNt_prev.
		// No instance reads an earlier step of the flag, and from this one
		// on the rules below govern it, so this one atom holds the flag up
		// before its first possible drop. An atom for each earlier step
		// would add nothing but a cost: every step of the run and every
		// iterate of the fixpoint search would carry them all.
		tref eN0_is_not_zero = tau::build_bf_neq_0(build_out_var_at_n<node>(
			out, start_time + pinned - 1, flag_type));
		tref eNt_is_zero          = tau::build_bf_eq_0(eNt);
		// tref eNt_is_not_zero      = tau::build_bf_neq_0(eNt);
		tref eNt_prev_is_zero     = tau::build_bf_eq_0(eNt_prev);
		tref eNt_prev_is_not_zero = tau::build_bf_neq_0(eNt_prev);
		// transform `sometimes psi` to:
		// (_eN[t-1] != 0 && _eN[t] == 0) -> psi (N is nth `sometimes`)
		tref shifted_sometimes = (max_st_lookback==0 && aw_lookback==0)
			? shift_io_vars_in_fm<node>(tau::trim2(smt_fms[n]),
				st_io_vars, 1)
			: shift_io_vars_in_fm<node>(tau::trim2(smt_fms[n]),
				st_io_vars, (max_st_lookback - st_lookback)
								+ aw_lookback);

		// The inputs of psi stay free here: the fixpoint searches quantify
		// them at their time step, before the outputs of that step and the
		// flag.
		ev_assm = tau::build_wff_and(ev_assm, tau::build_wff_imply(
			tau::build_wff_and(eNt_prev_is_not_zero, eNt_is_zero),
							shifted_sometimes));

		// for each _eN add conjunction
		// 	(_eN[0] != 0 && (_eN[t-1] = 0 -> _eN[t] = 0))
		ev_assm = tau::build_wff_and(ev_assm,
			tau::build_wff_and(eN0_is_not_zero,
				tau::build_wff_imply(
					eNt_prev_is_zero, eNt_is_zero)));

		// Add flag assumptions from constant time constraints
		ev_assm = tau::build_wff_and(ev_assm,
				tau::build_wff_and(ctn_initials, ctn_assm));

		LOG_DEBUG << "Sometimes clause " << LOG_FM(smt_fms[n])
			<< " replaced by flag " << ss.str()
			<< ", accumulated flag assumptions: " << LOG_FM(ev_assm);

		// An instance before the last fixed step k psi reads also meets
		// the sometimes (early_instances_of_sometimes), without a drop of
		// the flag: the output _eNw[k], chosen after every stream those
		// instances read, may be raised only when one of them holds, and
		// it stands for the flag in the final sometimes. The drop rule
		// above and the steps of the always part stay as they are: the
		// instances written into the drop rule were copied into every step,
		// and the runs over those steps grew from a second to a minute when
		// psi also reads an input at its own step.
		tref flag_term = eNt_without_lookback;
		if (!tau::get(early).equals_F()) {
			tref early_w = build_out_var_at_n<node>(
				tau::build_var_name(early_witness_name(n)),
				last_fixed, flag_type);
			ev_assm = tau::build_wff_and(ev_assm, tau::build_wff_imply(
				tau::build_bf_neq_0(early_w), early));
			flag_term = tau::build_bf_and(flag_term,
				tau::build_bf_neg(early_w));
			// _eNm[t] != 0 -> (local part of psi at t), at the step of
			// psi in the drop rule above
			if (early_local) {
				const int_t sh = (max_st_lookback == 0
					&& aw_lookback == 0) ? 1
					: (max_st_lookback - st_lookback) + aw_lookback;
				tref m = tau::build_var_name(early_local_name(n));
				tref m_at = sh == 0
					? build_out_var_at_t<node>(m, flag_type, "t")
					: build_out_var_at_t_minus<node>(m,
						static_cast<size_t>(sh), flag_type, "t");
				ev_assm = tau::build_wff_and(ev_assm,
					tau::build_wff_imply(tau::build_bf_neq_0(m_at),
						shift_io_vars_in_fm<node>(early_local,
							tau::get(early_local).select_top(
								is_child<node, tau::io_var>),
							sh)));
			}
		}
		ev_collection = tau::build_bf_or(ev_collection, flag_term);
	}
	tref res = tau::_T();
	// Check if always part is present
	if (aw_fm != nullptr) {
		tref aw = tau::trim2(aw_fm);
		// Conjunct former always part and eventual variable assumptions
		res = tau::build_wff_always(
			tau::build_wff_and(aw, ev_assm));
		// Conjunct new sometimes part if present
		if (!tau::get(ev_assm).equals_T()) {
			// if the lookback of all parts is 0, we need to shift the always part
			// to account for the modified lookback due to the eventual variables
			if (max_st_lookback == 0 && aw_lookback == 0)
				res = shift_io_vars_in_fm<node>(
							res, aw_io_vars, 1);
			res = tau::build_wff_and(res,
				tau::build_wff_sometimes(
					tau::build_bf_eq_0(ev_collection)));
		}
	} else {
		// Conjunct new sometimes part if present
		if (!tau::get(ev_assm).equals_T())
			res = tau::build_wff_and(
				tau::build_wff_always(ev_assm),
				tau::build_wff_sometimes(
					tau::build_bf_eq_0(ev_collection)));
		else return r.with_value(std::make_pair(fm, max_st_lookback));
	}

	LOG_TRACE << "transform_to_eventual_variables/res: " << LOG_FM(res);
	return r.with_value(std::make_pair(res, max_st_lookback));
}

/**
 * @internal
 * @brief Build the initial segment of a run of the always-part @p aw:
 * its instantiations at the first @p max_st_lookback time points from
 * its own lookback onward, conjoined and normalized.
 *
 * Used by `to_unbounded_continuation` to seed its run with the early
 * time points of the original always-part: the eventual-variable flags
 * were built with the combined sometimes/always lookback
 * (`transform_to_eventual_variables`), so the flag-augmented
 * continuation's own instantiations only start that many steps later.
 * @tparam node Tree node type.
 * @param aw Original (pre-continuation) always-part.
 * @param max_st_lookback Greatest lookback among the original
 * `sometimes` clauses.
 * @param aw_warm_up Lookback of the always part as written, when @p aw is
 * its unbounded continuation.
 * @param start_time Step the run starts at: the segment sits in absolute
 * time, right before the run's first step `start_time + time_point`.
 * @return A `result<tref>` carrying the conjunction
 * `aw@(d+l) && ... && aw@(d+l+max_st_lookback-1)`, where `d` is
 * @p start_time and `l` is the greater of
 * @p aw's lookback and @p aw_warm_up;
 * an engaged value of `T` is the legitimate "no initial segment at all"
 * answer for @p max_st_lookback `0`, the identity callers conjoin in as an
 * empty conjunct rather than a failure. A failed result -- e.g. on a D4
 * bv-widening cap violation -- means normalizing the segment failed:
 * callers must propagate that failure rather than continue without the
 * initial run, since silently dropping those conjuncts only ever makes the
 * remaining formula EASIER to satisfy (an anti-conservative answer).
 * @endinternal
 */
template <NodeType node>
result<tref> make_initial_run(tref aw, const int_t max_st_lookback,
	const int_t aw_warm_up = 0, const int_t start_time = 0)
{
	using tau = tree<node>;
	result<tref> r;
	trefs io_vars = tau::get(aw).select_top(is_child<node, tau::io_var>);
	// The run is placed in absolute time (to_unbounded_continuation asks
	// its steps from start_time + time_point on), so the segment before it
	// starts at start_time as well; instantiating it at start_time 0 would
	// leave the steps right before the run unconstrained.
	const int_t t = start_time
		+ std::max(get_max_shift<node>(io_vars), aw_warm_up);

	tref run = nullptr;
	for (int_t i = 0; i < max_st_lookback; ++i) {
		// A sometimes clause that looks far back makes max_st_lookback as
		// large as its lookback, and an always part without streams (T)
		// builds no node here, so the polls of the tree store do not
		// reach this loop. The user's limits bound it here.
		check_limits();
		TAU_TRY(tref current_aw, fm_at_time_point<node>(aw, io_vars, t + i));
		if (run) {
			TAU_TRY(tref normed, normalize_non_temp<node>(
				tau::build_wff_and(run, current_aw)));
			run = normed;
		} else run = current_aw;
	}
	// A `nullptr` value reads as a failed result, not the empty run.
	return r.with_value(run ? run : tau::_T());
}

/**
 * @internal
 * @brief Given the unbounded continuation of an always-part combined with
 * eventual-variable flags (from `transform_to_eventual_variables`),
 * determine whether the system can force the flag guarding the original
 * `sometimes` clause whatever the inputs do: first at the first step and,
 * failing that, by computing the flag's own unbounded continuation
 * (`find_fixpoint_chi`), then searching the step by which the flag is
 * forced.
 *
 * Assumes `ubd_aw_continuation` is the result of computing the unbounded
 * always continuation of the always-part of the output of
 * `transform_to_eventual_variables`, and that `ev_var_flags` is the
 * `sometimes` part of that same output.
 * @tparam node Tree node type.
 * @param ubd_aw_continuation Unbounded continuation of the always-part.
 * @param ev_var_flags The `sometimes` flag-tracking formula produced
 * alongside `ubd_aw_continuation` by `transform_to_eventual_variables`.
 * @param original_aw The original (pre-continuation) always-part, `T` if
 * none, conjoined back into a satisfiable result.
 * @param start_time Time step at which execution begins.
 * @param max_st_lookback Greatest lookback among the original `sometimes`
 * clauses, as returned by `transform_to_eventual_variables`.
 * @param output When `true`, print diagnostic fixpoint information via
 * `print_fixpoint_info`.
 * @param aw_warm_up Lookback of the always part as written, as passed to
 * `transform_to_eventual_variables`.
 * @return A `result<tref>` carrying `F` if the flag can never be raised
 * (the `sometimes` clause is unsatisfiable given the always-part), or a
 * formula describing a run in which the flag is raised, conjoined with
 * `original_aw`. A failed result means a normalization cap, the time
 * budget or an undecided fixpoint implication stopped the search before
 * a verdict was reached, or the always part holds a Boolean combination of
 * models.
 * @endinternal
 *
 * @par Example
 * This operates on already fixpoint-transformed AST fragments, so the
 * following is conceptual rather than a literal `create_spec`/`CHECK`
 * snippet. For the test case "smaller_lookback_one_st" in
 * tests/integration/satisfiability/test_integration-satisfiability-bool.cpp (whose
 * `sometimes o2[t] = 0` was turned into a flag by
 * `transform_to_eventual_variables`), `to_unbounded_continuation` finds
 * that the flag can be raised within the initial segment (since `o2` is
 * unconstrained by the always-part), so it returns a satisfying run
 * immediately, without needing to fall back to `find_fixpoint_chi`.
 */
template <NodeType node>
result<tref> to_unbounded_continuation(tref ubd_aw_continuation,
	tref ev_var_flags, tref original_aw, const int_t start_time,
	const int_t max_st_lookback, const bool output,
	const int_t aw_warm_up = 0)
{
	using tau = tree<node>;
	result<tref> r;
	LOG_TRACE << "to_unbounded_continuation/ubd_aw_continuation: "
		<< LOG_FM(ubd_aw_continuation);
	LOG_TRACE << "to_unbounded_continuation/ev_var_flags: "
		<< LOG_FM(ev_var_flags);
	{
		TAU_TRY(bool nbc, has_no_boolean_combs_of_models<node>(
			ubd_aw_continuation));
		if (!nbc) return r.with_error(code::internal_error,
			"the always part of an unbounded continuation holds a "
			"Boolean combination of models",
			{{ label::value, truncate_for_message(
				TAU_TO_STR(ubd_aw_continuation)) }});
	}
	DBG(assert(is_child<node>(ev_var_flags, tau::wff_sometimes));)

	tref st_flags = tau::trim2(ev_var_flags);
	tref aw = is_child<node>(ubd_aw_continuation, tau::wff_always)
				? tau::trim2(ubd_aw_continuation)
				: ubd_aw_continuation;
	tref ori_aw_ctn = original_aw != nullptr
				? (is_child<node>(original_aw, tau::wff_always)
					? tau::trim2(original_aw)
					: original_aw)
				: tau::_T();

	trefs io_vars = tau::get(aw).select_top(is_child<node, tau::io_var>);
	trefs st_io_vars = tau::get(st_flags)
				.select_top(is_child<node, tau::io_var>);
	// A clause of the always part that reads fixed steps only, such as an
	// initial condition of the flag of a time constraint (`_f0[3] = 0`, one
	// per step up to its numeral) or a rule `_eNw[k] != 0 -> (instances of
	// psi before step k)` of transform_to_eventual_variables, holds at every
	// step once it holds at one. Each is asked once, as a step of its own of
	// each run below, which is_run_satisfiable_by_steps conjoins at its last
	// fixed step, and is left out of the steps of the always part and of
	// chi_inf. In every step, each step of a run would read the last fixed
	// step: the whole run would be conjoined there and decided as one
	// formula at each step down, quadratic in the numeral of
	// `sometimes (... && [t = k])`. The fixed steps they read stay in
	// io_vars, so the runs still reach them.
	trefs aw_once;
	{
		trefs rest;
		for (tref c : get_cnf_wff_clauses<node>(aw)) {
			const trefs vs = tau::get(c)
				.select_top(is_child<node, tau::io_var>);
			const bool fixed_only = !vs.empty() && std::all_of(
				vs.begin(), vs.end(), [](tref v) {
					return is_io_initial<node>(v); });
			(fixed_only ? aw_once : rest).push_back(c);
		}
		if (!aw_once.empty()) {
			aw = rest.empty() ? tau::_T() : tau::build_wff_and(rest);
			LOG_DEBUG << "Clauses over fixed steps asked once: "
				<< LOG_FM(tau::build_wff_and(aw_once));
		}
	}

	// Note that time_point is also the lookback
	const int_t time_point = get_max_shift<node>(io_vars);

	// There must not be a constant time constraint at this point
	DBG(assert(!tau::get(aw).find_top(is<node, tau::constraint>));)

	// The time points below are sums of the time points of the spec; the
	// run goes up to flag_boundary, which bounds them all but the steps the
	// search for the forcing step tries, so checking it checks them. Those
	// steps stop at the last time point.
	const int64_t after_inits =
		int64_t{ get_max_initial<node>(io_vars) } + 1;
	const int64_t boundary = std::max(int64_t{ time_point } + after_inits,
		int64_t{ start_time } + 2 * int64_t{ time_point } + 1) + 1;
	if (boundary > last_time_point)
		return r.with_error(code::unsupported_operation,
			no_time_point(boundary));
	int_t point_after_inits = static_cast<int_t>(after_inits);
	// The last step whose instance of the always part reads a fixed step of
	// a stream of the spec, such as o1[2] from a sometimes body: the run
	// reaches it even when the flags drop earlier, or that step escapes the
	// always part. The flag streams are left out: their fixed steps carry
	// values their own rules already agree with.
	int_t last_fixed_step = -1;
	for (tref v : io_vars)
		if (is_io_initial<node>(v) && get_var_name<node>(v)[0] != '_')
			last_fixed_step = std::max(last_fixed_step,
				get_io_time_point<node>(v) + time_point);
	// Shift flags in order to match lookback of always part: each flag
	// is asked at the newest step the always part reads it, the step
	// whose instance decides its drop (transform_to_eventual_variables),
	// that is time_point - 1 steps back unless its sometimes clause looks
	// back two steps or more.
	for (tref v : st_io_vars) {
		if (is_io_initial<node>(v)) continue;
		const std::string name = get_var_name<node>(v);
		int_t newest = time_point - 1;
		bool found = false;
		for (tref w : io_vars)
			if (!is_io_initial<node>(w)
				&& get_var_name<node>(w) == name)
			{
				const int_t back = get_io_var_shift<node>(w);
				newest = found ? std::min(newest, back) : back;
				found = true;
			}
		st_flags = shift_io_vars_in_fm<node>(st_flags, trefs{ v },
			newest - get_io_var_shift<node>(v));
	}
	st_io_vars = tau::get(st_flags).select_top(is_child<node, tau::io_var>);
	LOG_DEBUG << "Sometimes flags to force down, aligned with the always "
		"lookback " << time_point << ": " << LOG_FM(st_flags);

	// Create the initial phase of the always part. A failed result (as
	// opposed to an engaged `T`, which just means "no initial segment",
	// the max_st_lookback == 0 case) is a normalization failure -- a width
	// cap of the bitvector widening -- and must be propagated like every other
	// guarded site below: continuing with `run = nullptr` would silently
	// DROP the initial-run conjuncts and make the remaining search easier,
	// i.e. answer satisfiable/realizable when it must not.
	TAU_TRY(tref initial_run,
		make_initial_run<node>(ori_aw_ctn, max_st_lookback, aw_warm_up,
			start_time));
	const int_t s = start_time + time_point;
	// TODO: flag_boundary is upper bound, improve!
	const int_t flag_boundary = static_cast<int_t>(boundary);
	// The run, kept as the list of its steps (which
	// is_run_satisfiable_by_steps decides one time point at a time):
	// run[0] is the initial run and run[k] the always part at step s+k-1.
	trefs run{ initial_run };
	auto extend_run = [&](result<tref>& into, int_t i) {
		while (int64_t(run.size()) <= int64_t{ i } - s + 1) {
			auto step = into.merge_take(fm_at_time_point<node>(aw, io_vars,
						s + (int_t)run.size() - 1));
			if (!step) return false;
			run.push_back(*step);
		}
		return true;
	};
	// Check whether the system can force every flag down by step i
	// whatever the inputs do. The value is the formula to execute, or `F`
	// when the flags cannot be forced down by step i; without `build`, `T`
	// in place of the formula. No step before i is assumed to keep a flag
	// up: on some inputs a flag may drop earlier, and a strategy whose drop
	// step depends on the inputs is only found this way.
	auto raise_by = [&](int_t i, bool build = true) -> result<tref> {
		result<tref> rr;
		const int_t last = std::max(i, last_fixed_step);
		if (!extend_run(rr, last)) return rr;
		trefs goal(run.begin(), run.begin()
			+ static_cast<std::ptrdiff_t>(int64_t{ last } - s + 2));
		auto st_step = rr.merge_take(
			fm_at_time_point<node>(st_flags, st_io_vars, i));
		if (!st_step) return rr;
		goal.push_back(*st_step);
		goal.insert(goal.end(), aw_once.begin(), aw_once.end());
		auto sat = rr.merge_take(
			is_run_satisfiable_by_steps<node>(goal));
		if (!sat) return rr;
		if (!*sat) return rr.with_value(tau::_F());
		if (!build) return rr.with_value(tau::_T());
		auto normed = rr.merge_take(normalize_non_temp<node>(
						tau::build_wff_and(goal)));
		if (!normed) return rr;
		LOG_DEBUG << "Flags forced down by time point " << i - time_point
			<< ", run to execute: " << LOG_FM(*normed);
		return rr.with_value(tau::build_wff_and(*normed, ori_aw_ctn));
	};
	// The flags can most often be forced down at the first step; any
	// later step is only searched once chi_inf below has shown that the
	// flags can be forced down at all, since each later check is costlier
	// than the previous one.
	{
		TAU_TRY(tref res, raise_by(s));
		if (!tau::get(res).equals_F()) {
			print_fixpoint_info("Temporal normalization of "
				"Tau specification did not rely on fixpoint "
				"finding, yielding the result: ",
				TAU_TO_STR(res), output);
			LOG_TRACE << "to_unbounded_continuation/res: " << LOG_FM(res);
			return r.with_value(res);
		}
	}
	LOG_DEBUG << "Flags cannot be forced down at the first step: "
		"computing the fixpoint chi_inf";
	if (!extend_run(r, flag_boundary)) return r;
	// Check whether the flags can be forced down at all. To this end we
	// calculate chi_inf

	// Save positions of io_variables which are initial conditions
	std::set<std::pair<std::string, int_t>> initials;

	for (size_t i = 0; i < io_vars.size(); ++i)
		if (is_io_initial<node>(io_vars[i]))
			initials.emplace(get_var_name<node>(io_vars[i]),
				get_io_time_point<node>(io_vars[i]));

	// Calculate fix point and get unbound continuation
	LOG_DEBUG << "Chi base (always part and flags): "
		<< LOG_FM(tau::build_wff_and(aw, st_flags));

	// Find fixpoint of chi after highest initial condition
	trefs chi_iterates;
	auto chi_fp = r.merge_take(find_fixpoint_chi<node>(aw, st_flags, io_vars,
		initials, time_point + point_after_inits, &chi_iterates));
	// A fixpoint-step give-up surfaces as an error on `r`; propagate it.
	if (!chi_fp) return r;
	auto [chi_inf, steps] = *chi_fp;
	TAU_TRY(tref chi_norm, normalize_non_temp<node>(chi_inf));
	chi_inf = chi_norm;
	if (!chi_inf) return r.with_error(code::internal_error,
		messages::non_temp_normalization_produced_no_formula);

	LOG_DEBUG << "Normalized chi_inf: " << LOG_FM(chi_inf);
	if (tau::get(chi_inf).equals_F()) {
		LOG_DEBUG << "The fixpoint chi_inf is F: the flags can never be forced down";
		print_fixpoint_info(
			"Temporal normalization of Tau specification reached "
			"fixpoint after " + std::to_string(steps) +
			" steps, yielding the result: ",
			TAU_TO_STR(tau::_F()), output);
		return r.with_value(tau::_F());
	}
	// chi_inf is anchored at time_point + point_after_inits; its state
	// starts at point_after_inits and moves as a whole to the new anchor.
	auto chi_inf_anchored = shift_state_io_vars<node>(chi_inf,
		point_after_inits, std::max(point_after_inits, time_point)
					- (time_point + point_after_inits));

	// The run up to the anchor of chi_inf: chi_inf implies the always part
	// at its anchor, from where the unbounded continuation can always be
	// kept, so the later steps of the run add nothing.
	int_t anchor = -1;
	for (tref v : tau::get(chi_inf_anchored)
			.select_top(is_child<node, tau::io_var>))
		anchor = std::max(anchor, get_io_time_point<node>(v));
	trefs reach(run.begin(), run.begin() + std::clamp<int_t>(
		anchor - s + 2, 1, (int_t)run.size()));
	reach.insert(reach.end(), aw_once.begin(), aw_once.end());
	// last: the search below finds it from the end to put chi_k in its place
	reach.push_back(chi_inf_anchored);
	LOG_DEBUG << "Fm to check sat (run up to the anchor and chi_inf): "
		<< LOG_FM(tau::build_wff_and(reach));
	auto run_sat = r.merge_take(is_run_satisfiable_by_steps<node>(reach));
	// A real failure (as opposed to a legitimate "not satisfiable")
	// propagates as an error instead of masquerading as the F verdict.
	if (!run_sat) return r;
	if (!*run_sat)
	{
		LOG_DEBUG << "The run cannot reach a state of chi_inf: unsat";
		print_fixpoint_info(
			"Temporal normalization of Tau specification reached "
			"fixpoint after " + std::to_string(steps) +
			" steps, yielding the result: ",
			TAU_TO_STR(tau::_F()), output);
		return r.with_value(tau::_F());
	}
	// The run reaches a state of chi_inf, the chi iterate of `steps`
	// steps, so the flags can be forced down within `steps` steps past
	// the anchor whatever the inputs do. A flag once down stays down, and
	// the always part, an unbounded continuation, can be kept at every
	// later step, so every step from then on forces the flags down: once
	// the flags can be forced down by a step, they can by every later step.
	//
	// So the first such step is searched from a guess, by galloping and
	// bisection, and not by trying each step in turn: each check decides
	// the run up to its step, and trying each step costs one check per
	// step. The guess comes from the chi iterates: chi_k holds where the
	// flags can be forced down within k steps past the anchor, and the
	// first k for which the run reaches chi_k is found by bisection, each
	// check deciding the run up to the anchor only. A right guess g costs
	// two checks: the flags cannot be forced down by g - 1, and the formula
	// to execute is built for g. A wrong guess costs more checks, not
	// another answer: the step found is the step trying each one in turn
	// finds, and its formula is built the same way. The search ends, since
	// every step from the first one on forces the flags down. It has no
	// step cap of its own and polls the user's limits.
	LOG_DEBUG << "The run reaches chi_inf: searching the step by which "
		"the flags are forced down";
	auto found = [&, chi_steps = steps](tref res) {
		print_fixpoint_info(
			"Temporal normalization of Tau specification "
			"reached fixpoint after "+std::to_string(chi_steps)+
			" steps, yielding the result: ",
			TAU_TO_STR(res), output);
		return r.with_value(res);
	};
	auto budget_left = [&]() {
		if (!time_budget_exhausted().empty()) return false;
		check_limits();
		return true;
	};
	auto stopped = [&]() {
		return r.with_error(code::solver_error,
			"the search stopped once a solver question went "
			"unanswered");
	};
	// A check of the guess, the gallop or the bisection: no answer when it
	// failed or one of its solver questions went unanswered. A failed check
	// may lie past the step that trying each step in turn stops at, so it
	// is dropped and the search goes on step by step: a failure comes back
	// only where trying each step in turn meets it. An unanswered question
	// stops the search with the error below, as it stops trying each step
	// in turn: what read the missing answer computed nothing to trust.
	auto probe = [&](auto&& check) -> std::optional<bool> {
		auto res = check();
		if (!res.has_value() || !budget_left()) return std::nullopt;
		const bool v = !tau::get(res.value()).equals_F();
		r.merge(std::move(res));
		return v;
	};
	// i + d, or the last time point when the sum is past it: a step the
	// search tries past the last time point stands at the last one, where
	// the sum would wrap around to a negative time point.
	auto up_to_the_last = [](int_t i, int64_t d) {
		return static_cast<int_t>(std::min(int64_t{ i } + d,
							last_time_point));
	};
	// The guess: the anchor plus the first k for which the run reaches
	// chi_k (it reaches the last one, chi_inf); without an answer, the
	// step after s.
	int_t guess = s + 1;
	{
		const int_t chi_shift = std::max(point_after_inits, time_point)
					- (time_point + point_after_inits);
		// the run reaches chi_k for k >= k_hi and not for k <= k_lo
		int_t k_lo = -1, k_hi = (int_t)chi_iterates.size() - 1;
		bool ok = k_hi >= 0;
		while (ok && k_hi - k_lo > 1) {
			if (!budget_left()) return stopped();
			const int_t k = k_lo + (k_hi - k_lo) / 2;
			// the check above with chi_k in place of chi_inf
			trefs reach_k(reach);
			auto at = std::find(reach_k.rbegin(), reach_k.rend(),
							chi_inf_anchored);
			if (at == reach_k.rend()) break;
			*at = shift_state_io_vars<node>(chi_iterates[(size_t)k],
					point_after_inits, chi_shift);
			auto reached = probe([&]() -> result<tref> {
				result<tref> rr;
				auto sat = rr.merge_take(
					is_run_satisfiable_by_steps<node>(reach_k));
				if (!sat) return rr;
				return rr.with_value(*sat ? tau::_T() : tau::_F());
			});
			if (!reached) ok = false;
			else (*reached ? k_hi : k_lo) = k;
		}
		if (ok && k_hi - k_lo <= 1) guess = std::max(guess,
			up_to_the_last(std::max(point_after_inits, time_point),
									k_hi));
	}
	LOG_DEBUG << "First step to try: " << guess - time_point;
	// The flags cannot be forced down by lo, and can by hi when hi > lo.
	int_t lo = s, hi = -1;
	auto narrow = [&](int_t i) {
		auto forced = probe([&] { return raise_by(i, false); });
		if (forced) (*forced ? hi : lo) = i;
		return forced.has_value();
	};
	if (!budget_left()) return stopped();
	bool step_by_step = guess - 1 > lo && !narrow(guess - 1);
	if (!step_by_step && lo == guess - 1) {
		// guess - 1 fails, so no step before the guess is the one: the
		// formula is built for the guess if the flags are forced down by it
		if (!budget_left()) return stopped();
		TAU_TRY(tref res, raise_by(guess));
		if (!tau::get(res).equals_F()) return found(res);
		lo = guess;
		// up from it until a step is forced, or the last time point fails
		for (int64_t d = 1; !step_by_step && hi < 0
					&& lo != last_time_point; d *= 2) {
			if (!budget_left()) return stopped();
			step_by_step = !narrow(up_to_the_last(guess, d));
		}
	} else if (!step_by_step) {
		// forced by guess - 1: down from it until a step fails
		for (int64_t d = 2; !step_by_step && hi - lo > 1; d *= 2) {
			if (!budget_left()) return stopped();
			const int_t i = static_cast<int_t>(std::max(
				int64_t{ lo } + 1, int64_t{ guess } - d));
			step_by_step = !narrow(i);
			if (lo == i) break;
		}
	}
	while (!step_by_step && hi - lo > 1) {
		if (!budget_left()) return stopped();
		step_by_step = !narrow(lo + (hi - lo) / 2);
	}
	// every step up to lo fails: try each later one in turn (once the
	// search above found hi, that is hi itself), up to the last time point
	for (int_t i = lo; i != last_time_point;) {
		if (!budget_left()) return stopped();
		TAU_TRY(tref res, raise_by(++i));
		if (!tau::get(res).equals_F()) return found(res);
	}
	return r.with_error(code::unsupported_operation,
		no_time_point(last_time_point + 1));
}

// A single eventuality reading only the current step can be forced
// exactly when some step admits a response to every input. Otherwise
// the environment can choose a defeating input at each step independently.
// Its time constraints change only at their numerals and one step later.
template <NodeType node>
static std::optional<bool> current_step_event(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).child_is(tau::wff_sometimes)) return {};
	const tref body = tau::trim2(fm);
	const auto& t = tau::get(body);
	const trefs clocks = t.select_top(is<node, tau::constraint>);
	if (clocks.empty()) return {};
	std::set<int_t> steps{ 0 };
	for (tref clock : clocks) {
		const auto& op = tau::get(clock)[0];
		const int_t k = get_payload_int<node>(op[0].is(tau::num)
			? op[0] : op[1]);
		if (k >= last_time_point) return {};
		steps.insert(k);
		steps.insert(k + 1);
	}
	if (*steps.rbegin() <= continuation_schedule_min_run
		|| !far_plain_body<node>(body)
		|| t.find_top([](tref n) { return tau::get(n).is_ba_constant(); }))
		return {};
	const trefs vars = t.select_top(is_child<node, tau::io_var>);
	for (tref v : vars)
		if (is_io_initial<node>(v) || is_io_shift<node>(v)
			|| is_weak_read<node>(v) || (!tau::get(v).is_input_variable()
				&& !tau::get(v).is_output_variable())) return {};
	for (tref v : t.get_free_vars())
		if (!tau::get(v).child_is(tau::io_var)) return {};
	// Ground the stream names once. The clock still reads the actual
	// step. Each instance is a separate decision on fresh stream values.
	auto instance = fm_at_time_point<node>(body, vars, 0);
	if (!instance.has_value()) return {};
	for (int_t step : steps) {
		check_limits();
		tref at = decide_ctns_at<node>(instance.value(), step);
		auto sat = is_run_satisfiable_by_steps<node>({ at });
		if (!sat.has_value()) return {};
		if (sat.value()) return true;
	}
	return false;
}

// A simultaneous choice of outputs witnesses the bodies. The
// fixed-only case also works after an arbitrary warm-up.
template <NodeType node>
bool output_witness(tref scope, const trefs& bodies, bool fixed_only) {
	using tau = tree<node>;
	const trefs vars = tau::get(scope).select_top(is_child<node, tau::io_var>);
	bool fixed = false;
	for (tref v : vars) {
		if (!tau::get(v).is_output_variable() || is_weak_read<node>(v))
			return false;
		if (!is_io_initial<node>(v)) {
			if (fixed_only) return false;
			continue;
		}
		if (get_io_time_point<node>(v) < 0) return false;
		fixed = true;
	}
	if (!fixed || tau::get(scope).find_top([](tref n) {
		return tau::get(n).is_ba_constant();
	})) return false;
	for (tref v : tau::get(scope).get_free_vars())
		if (!tau::get(v).child_is(tau::io_var)) return false;
	const int_t step = get_max_shift<node>(vars);
	auto at = fm_at_time_point<node>(tau::build_wff_and(bodies), vars, step);
	if (!at.has_value()) return false;
	tref instance = decide_ctns_at<node>(at.value(), step);
	auto sat = is_run_satisfiable_by_steps<node>({ instance });
	return sat.has_value() && sat.value();
}

// On an infinite trace one fixed comparison can witness the whole
// eventuality, independently of the other disjuncts. Only outputs
// under the system's control can give such a witness on every input.
template <NodeType node>
static bool fixed_output_witnesses_event(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).child_is(tau::wff_sometimes)) return false;
	const tref body = tau::trim2(fm);
	if (!tau::get(body).child_is(tau::wff_or)
		|| !far_plain_body<node>(body)) return false;
	for (tref d : get_dnf_wff_clauses<node>(body)) {
		const auto& t = tau::get(d);
		if ((t.child_is(tau::bf_eq) || t.child_is(tau::bf_neq))
			&& output_witness<node>(d, { d }, true)) return true;
	}
	return false;
}

// An environment that holds an input constant prevents any event
// requiring two different values of that stream. Check this after
// normalization, which can expose the disequality by substituting an
// output definition. The prehistory and weak reads have separate rules.
template <NodeType node>
static bool constant_input_prevents_event(tref fm) {
	using tau = tree<node>;
	if (!tau::get(fm).child_is(tau::wff_sometimes)) return false;
	for (tref part : get_cnf_wff_clauses<node>(tau::trim2(fm))) {
		if (!tau::get(part).child_is(tau::bf_neq)) continue;
		const auto& neq = tau::get(part)[0];
		if (!neq[0].is_input_variable() || !neq[1].is_input_variable())
			continue;
		tref a = neq[0].first(), b = neq[1].first();
		if (is_io_initial<node>(a) == is_io_initial<node>(b)
			|| is_weak_read<node>(a) || is_weak_read<node>(b)
			|| is_io_shift<node>(a) || is_io_shift<node>(b)
			|| (is_io_initial<node>(a) && get_io_time_point<node>(a) < 0)
			|| (is_io_initial<node>(b) && get_io_time_point<node>(b) < 0))
			continue;
		if (!get_var_name<node>(a).empty()
			&& get_var_name<node>(a) == get_var_name<node>(b)
			&& tau::get(a).get_ba_type() == tau::get(b).get_ba_type())
			return true;
	}
	return false;
}

// The clause @p fm with each conjunct that has no temporal operator (`o1[0] = 0`,
// which is written without an always) in its always part, whether it stands
// beside always and sometimes statements or is the whole clause. Such a conjunct
// reads fixed steps, so it says the same at every step.
//
// So a clause is asked in one way: every input of a step before the outputs of
// that step, and one step after the other. A conjunct left out of the always
// part is not asked so. Beside a statement it went unasked, as the unrolling
// reads the statements of a clause only: `o1[0] = 0 && F(o1[0] = 1)` had a
// program. Alone it was asked for some value of each stream, its inputs
// included, and `i1[0] = 1` had one as a disjunct of a formula, though no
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

// The verdict on the clause @p fm of always and sometimes statements, for a
// reader of the verdict alone, by the two ways that build no continuation;
// nullopt when neither gives one.
//
// The step-by-step computation follows the values of the streams: for
// `always o1[t]:bv[8] > o1[t-1]:bv[8]` it takes one step for each of the 256
// values, and each step normalizes a formula and proves an implication. The
// direct fixpoint route reads the same clause as a game over the bits, where a
// round costs a few operations on a decision diagram. So the route is asked
// before it, wherever a clause is decided: a check of validity or of an
// implication and the constants of type tau, not `sat` alone.
//
// The backward walk goes first where it applies (a far fixed step): it jumps
// the steps between two fixed steps, and the route has a position for each of
// them. The tail after the last fixed step is a step-by-step search again, so
// here it gets the steps an ordinary recurrence settles in, which grow with
// its lookback only; one that still moves then follows the values, and the
// route decides it.
template <NodeType node>
std::optional<bool> clause_verdict_without_continuation(report& rep, tref fm,
	const int_t start_time, const bool output, const int_t clause_aw_warm_up)
{
	using tau = tree<node>;
	// over finite traces a clause belongs to the LTL pipeline
	if (ltl_finite_routing()) return std::nullopt;
	const tref aw = tau::get(fm).find_top(is_child<node, tau::wff_always>);
	if (aw && continuation_schedule_mode != continuation_schedule_setting::off
		&& !tau::get(fm).find_top(is_child<node, tau::wff_sometimes>))
	{
		const auto plan = plan_continuation_schedule<node>(tau::trim2(aw),
			start_time, std::max(get_deepest_lookback<node>(aw),
				clause_aw_warm_up));
		if (plan.engaged) {
			++continuation_schedule_engaged;
			if (auto v = verdict_by_schedule<node>(plan, output,
				2 * plan.L + 8))
			{
				++continuation_schedule_answered;
				return !tau::get(*v).equals_F();
			}
		}
	}
	// The decision diagram of a product or a quotient of two values grows
	// exponentially with their width: over 16 bits the route took 290 and 530
	// MB for a comparison that the step-by-step computation hands to the
	// solver and closes in its first step. It keeps such a clause.
	auto varies = [](const auto& x) {
		return x.find_top(is<node, tau::variable>) != nullptr; };
	if (tau::get(fm).find_top([&](tref n) {
		const auto& t = tau::get(n);
		return (t.is(tau::bf_mul) || t.is(tau::bf_div) || t.is(tau::bf_mod))
			&& varies(t[0]) && varies(t[1]);
	})) return std::nullopt;
	// A revision plays its own game without a warm-up. A clause asked about
	// beside it is not that game: it is asked from its lookback on, as the
	// step-by-step computation asks it.
	const struct own_warm_up {
		const bool saved = std::exchange(ltl_skeleton_without_warm_up, false);
		~own_warm_up() { ltl_skeleton_without_warm_up = saved; }
	} warm_up;
	++clause_verdict_route_asked;
	// the hidden 0/1 streams of the game, in the carrier its types name
	bool_carrier_scope<node> carrier(fm);
	auto fv = fixpoint_route_realizable<node>(fm, start_time,
		clause_aw_warm_up);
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

/** @internal @copydoc transform_to_execution @endinternal */
template <NodeType node>
result<tref> transform_to_execution(tref fm, const int_t start_time,
	const bool output, const int_t clause_aw_warm_up,
	const continuation_use asked_use)
{
	result<tref> r;
	using tau = tree<node>;
	const continuation_use use = asked_use == continuation_use::head
		? continuation_use::head : continuation_use::verdict;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument, messages::invalid_arguments);
	}
	DBG(assert(get_dnf_wff_clauses<node>(fm).size() == 1);)
	// A function/predicate symbol still present has no definition that
	// applies to it: no verdict can be given about it
	TAU_TRY([[maybe_unused]] tref resolved,
		refuse_unresolved_calls<node>(fm));
	// The unrolling below reads fm as a clause: it takes the always and the
	// sometimes statements it finds in fm as the statements of fm. One
	// below a negation, an implication, an equivalence, an exclusive or or a
	// conditional is no statement of fm -- !(always X) is not always X --
	// and deciding fm with it read as one decides another formula. Such a
	// formula is normalized first (is_tau_formula_sat does) or belongs to
	// the LTL(ABA) pipeline: every caller routes it there before it gets
	// here, so one arriving is a broken contract, an internal error, not a
	// refusal of the user's formula.
	if (!temporal_layer_is_positive<node>(fm))
		return r.with_error(code::internal_error,
			"a temporal operator below a negation or another connective "
			"than a conjunction reached the always/sometimes unrolling, "
			"which its callers route to normalization or the LTL "
			"pipeline first",
			{{ label::value, truncate_for_message(TAU_TO_STR(fm)) }});
	// The flag-based unrolling below decides an always part and sometimes
	// clauses whose bodies hold no temporal operator. A nesting such as
	// `sometimes (always ...)` belongs to the LTL(ABA) pipeline.
	{
		auto is_aw_or_st = [](tref n) {
			return is_child<node>(n, tau::wff_always)
				|| is_child<node>(n, tau::wff_sometimes);
		};
		for (tref t : tau::get(fm).select_top(is_aw_or_st))
			if (tau::get(tau::get(t)[0].first()).find_top(is_aw_or_st))
				return r.with_error(code::unsupported_operation,
					"a temporal operator nested in an always or "
					"sometimes clause cannot be executed by the "
					"always/sometimes unrolling",
					{{ label::value, truncate_for_message(
						TAU_TO_STR(t)) }});
		// Nor does a statement below a data quantifier stand for itself.
		if (tref q = tau::get(fm).find_top(
			is_quantifier_kept_over_time<node>))
				return r.with_error(code::unsupported_operation,
					messages::quantifier_around_time,
					{{ label::value, truncate_for_message(
						TAU_TO_STR(q)) }});
	}
	fm = scope_bare_conjuncts_of_clause<node>(fm);
#ifdef TAU_CACHE
	// bounded: a running specification's updates ask at new start times.
	// The use is part of the key: a value a backward walk answered (a
	// condition on the first steps, continuation_use) is kept under
	// `verdict` alone and never reaches a reader that executes the value.
	// So is the T or F of the direct fixpoint route, which is no
	// continuation. Every other value is the step-by-step computation, the
	// same for both uses: it is kept under `head`, where a verdict request also
	// looks, so an ordinary spec computes its continuation once for both.
	using memo_key_t = std::tuple<int_t, int_t, int>;
	using cache_t = bounded_cache<std::pair<tref, memo_key_t>, tref,
		subtree_pair_less<node, memo_key_t>, 0, &cache_bound>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	auto cache_key = [&](tref f, continuation_use u) {
		return std::make_pair(f, memo_key_t{ start_time,
			clause_aw_warm_up, static_cast<int>(u) });
	};
	// A walk that answered during this request (this clause's own or a
	// nested one: either keeps the value under `verdict`, the safe side)
	// moves the counter.
	const size_t answered_before = continuation_schedule_answered;
	auto store_use = [&]() {
		return use == continuation_use::verdict
			&& continuation_schedule_answered != answered_before
				? continuation_use::verdict : continuation_use::head;
	};
	// The continuation depends on the runtime budgets (the synthesis
	// knobs, the algebras' options); a change between two queries must
	// not return the first one's result.
	static uint64_t cache_budget = verdict_budget_fingerprint<node>();
	auto remember = [&](tref f, tref v) -> tref {
		drop_rows_of_other_budgets<node>(cache, cache_budget);
		return cache.emplace(cache_key(f, store_use()), v).first->second;
	};
	drop_rows_of_other_budgets<node>(cache, cache_budget);
	if (auto it = cache.find(cache_key(fm, use)); it != cache.end())
		return r.with_assert_check_value(it->second);
	if (use == continuation_use::verdict) {
		if (auto it = cache.find(cache_key(fm, continuation_use::head));
			it != cache.end())
		{
			return r.with_assert_check_value(it->second);
		}
	}
#endif // TAU_CACHE
	auto elim_aw = [](tref f) {
		return tau::get(f)
			.child_is(tau::wff_always) ? tau::trim2(f) : f;
	};
	LOG_TRACE << "transform_to_execution/fm: " << LOG_FM(fm);

	if (use == continuation_use::verdict && start_time == 0
		&& !ltl_finite_routing()) {
		if (auto sat = current_step_event<node>(fm))
			return r.with_value(*sat ? tau::_T() : tau::_F());
		if (constant_input_prevents_event<node>(fm))
			return r.with_value(tau::_F());
		if (fixed_output_witnesses_event<node>(fm))
			return r.with_value(tau::_T());
	}
	if (asked_use == continuation_use::verdict) {
		if (auto sat = clause_verdict_without_continuation<node>(r.report(),
			fm, start_time, output, clause_aw_warm_up))
		{
			const tref v = *sat ? tau::_T() : tau::_F();
			LOG_DEBUG << "Decided without a continuation: " << LOG_FM(v);
#ifdef TAU_CACHE
			// a T is no continuation, so no reader of `head` may find
			// it (an F is one for both)
			cache.emplace(cache_key(fm, continuation_use::verdict), v);
#endif // TAU_CACHE
			return r.with_value(v);
		}
	}

	// Several sometimes clauses are decided together, with one flag each,
	// and that joint search grows quickly with their number. Each clause
	// with the always part alone is a weaker formula, so one of them that
	// is unsatisfiable decides the whole clause. A clause left undecided
	// here only means the joint search below decides.
	if (trefs sts = tau::get(fm).select_top(
		is_child<node, tau::wff_sometimes>); sts.size() >= 2)
	{
		tref aw = tau::get(fm).find_top(is_child<node, tau::wff_always>);
		for (tref st : sts) {
			// A verdict on the whole clause was sought before, by the
			// route too where it takes such a clause; the parts are
			// asked of the search only.
			auto single = transform_to_execution<node>(
				aw ? tau::build_wff_and(aw, st) : st,
				start_time, false, clause_aw_warm_up,
				use == continuation_use::head ? use
					: continuation_use::verdict_route_asked);
			if (!single.has_value()
				|| !tau::get(single.value()).equals_F())
			{
				// a clause that is not F is no verdict: a rejected
				// candidate for the joint search below
				append_rejected_candidate(r, "the sometimes clause was not "
					"refuted alone", TAU_TO_STR(st),
					std::move(single).report());
				continue;
			}
			LOG_DEBUG << "Sometimes clause unsat with the always part "
				"alone, the whole clause is unsat: " << LOG_FM(st);
#ifdef TAU_CACHE
			remember(fm, tau::_F());
#endif // TAU_CACHE
			return r.with_value(tau::_F());
		}
	}

	tref aw_fm = tau::get(fm).find_top(is_child<node, tau::wff_always>);
	// The always part asks nothing before its deepest lookback as written
	// (README "Lookback initialization"), or before that of the clause
	// fm is a part of; its unbounded continuation can read less far back,
	// so the sometimes transformation is given this lookback explicitly.
	const int_t aw_warm_up = aw_fm ? std::max(
		get_deepest_lookback<node>(aw_fm), clause_aw_warm_up) : 0;
	std::pair<tref, int_t> ev_t;
	tref ubd_aw_fm = nullptr;
	{
		auto _s = r.open("always_continuation");
		if (aw_fm != nullptr) {
			// If there is an always part, replace it with its unbound continuation
			// the backward walk reads an always part with no
			// sometimes clause; the sometimes transformation reads
			// the step-by-step continuation
			const continuation_use aw_use = tau::get(fm).find_top(
				is_child<node, tau::wff_sometimes>)
					? continuation_use::head : use;
			auto ubd_res = r.merge_take(always_to_unbounded_continuation<node>(
				aw_fm, start_time, output, aw_warm_up, aw_use));
			// No value = a search stopped without a fixpoint (an
			// undecided implication or solver question) or a
			// normalization cap: no verdict, so report an error
			// instead of deciding on a missing continuation. A spec
			// that asks a time point past the last one Tau represents
			// is refused with that time point and the limit: no search
			// stopped undecided there.
			if (!ubd_res) {
				if (refused_time_point(r.report())) return r;
				return r.with_assert_check_error(code::solver_error,
					"the temporal normalization stopped before "
					"reaching a result; the specification could "
					"not be decided");
			}
			ubd_aw_fm = *ubd_res;
			LOG_DEBUG << "Always part replaced by its unbounded "
				"continuation: " << LOG_FM(ubd_aw_fm);
			auto ubd_fm = rewriter::replace<node>(fm, aw_fm,
						tau::build_wff_always(ubd_aw_fm));
			TAU_TRY(ev_t, transform_to_eventual_variables<node>(ubd_fm,
					false, start_time, aw_warm_up));
			// Check if there is a sometimes present
			if (ev_t.first == ubd_fm) {
				tref res = elim_aw(ubd_fm);
				LOG_DEBUG << "No sometimes clause: the unbounded "
					"continuation is the execution";
				LOG_TRACE << "transform_to_execution/res: "
					<< LOG_FM(res);
#ifdef TAU_CACHE
				// a later executable request for the continuation
				// finds it; a value a walk answered is never keyed
				// as a formula of its own
				if (store_use() == continuation_use::head)
					cache.emplace(cache_key(elim_aw(ubd_fm),
						continuation_use::head), res);
				r = remember(fm, res);
#else
				r = res;
#endif // TAU_CACHE
				DBG(assert(r.is_well_formed());)
				return r;
			}
		} else {
			TAU_TRY(ev_t, transform_to_eventual_variables<node>(
							fm, true, start_time));
			// Check if there is a sometimes present
			if (ev_t.first == fm) {
				// A clause that reads no stream: one that does has an
				// always part (scope_bare_conjuncts_of_clause), as
				// this question knows no order of inputs and outputs.
				DBG(assert(!tau::get(fm).find_top(is_io_var<node>));)
				// Use aw_fm to store result
				aw_fm = elim_aw(fm);
				TAU_TRY_OR(bool sat,
					is_non_temp_nso_satisfiable<node>(fm),
					code::internal_error,
					"Failed to determine non-temporal satisfiability");
				if (!sat) aw_fm = tau::_F();
				LOG_DEBUG << "Clause without a stream, decided directly: "
					<< "sat = " << LOG_VAL(sat);
				LOG_TRACE << "transform_to_execution/result: "
					<< LOG_FM(aw_fm);
#ifdef TAU_CACHE
				r = remember(fm, aw_fm);
#else
				r = aw_fm;
#endif // TAU_CACHE
				DBG(assert(r.is_well_formed());)
				return r;
			}
		}
	}
	auto aw_after_ev = tau::get(ev_t.first)
				.find_top(is_child<node, tau::wff_always>);
	// Both producers of ev_t above wrap their result in build_wff_always
	// whenever they transformed anything (and the untransformed cases already
	// returned), so this should not happen. If it ever does, returning the
	// untransformed `fm` discards the eventual-variable transformation just
	// computed -- assert rather than let that pass silently.
	DBG(assert(aw_after_ev != nullptr);)
	if (aw_after_ev == nullptr) {
		tref res = elim_aw(fm);
#ifdef TAU_CACHE
		r = remember(fm, res);
#else
		r = res;
#endif // TAU_CACHE
		DBG(assert(r.is_well_formed());)
		return r;
	}
	trefs st = tau::get(ev_t.first)
				.select_top(is_child<node, tau::wff_sometimes>);
	// transform_to_eventual_variables folds every sometimes clause into
	// one flag-carrying clause, so at most one may survive here; a second
	// one means a nested `sometimes` leaked through the fragment
	// reduction. That breaks the transform's contract, so it is an
	// internal error (a bug to report), never a solver give-up: reading
	// the rest as dropped would decide another formula.
	if (st.size() >= 2) {
		return r.with_assert_check_error(code::internal_error,
			"nested or multiple `sometimes` clauses survived the "
			"eventual-variable transform, which folds them into one",
			{{label::size, st.size()}});
	}

	LOG_DEBUG << "Sometimes clauses turned into flags of the always part: "
		<< LOG_FM(ev_t.first);
	tref res;
	{
		auto _s = r.open("unbounded_continuation");
		if (!tau::get(aw_after_ev).equals_F() && !st.empty()) {
			// A search stopped without a fixpoint (an undecided
			// implication or solver question) or a normalization cap
			// surfaces as an error here; `result<tref>` rejects
			// `nullptr` as a value.
			TAU_TRY(tref ctn, to_unbounded_continuation<node>(
					aw_after_ev, st[0], ubd_aw_fm, start_time,
					ev_t.second, output, aw_warm_up));
			TAU_TRY_OR(res, normalize_non_temp<node>(ctn),
				code::internal_error,
				"Normalization of the unbounded continuation failed");
		} else res = aw_after_ev;
	}
	res = elim_aw(res);
	LOG_TRACE << "transform_to_execution/res: " << LOG_FM(res);
#ifdef TAU_CACHE
	if (store_use() == continuation_use::head)
		cache.emplace(cache_key(res, continuation_use::head), res);
	r = remember(fm, res);
#else
	r = res;
#endif // TAU_CACHE
	DBG(assert(r.is_well_formed());)
	return r;
}

/** @internal @copydoc pin_written_warm_ups @endinternal */
template <NodeType node>
result<tref> pin_written_warm_ups(tref fm) {
	using tau = tree<node>;
	result<tref> r;
	if (!fm) {
		return r.with_assert_check_error(code::invalid_argument,
			messages::invalid_arguments);
	}
	// over finite traces every clause starts at step 0
	if (ltl_finite_routing()) return r.with_value(fm);
	// New nodes are built raw: a construction hook could fold a literal
	// of a clause that is still to be read.
	auto raw = [](auto&& build) {
		use_hooks_guard<node> hooks_off(false);
		return build();
	};
	auto peel = [](tref n) {
		while (tau::get(n).child_is(tau::wff_parenthesis))
			n = tau::get(n)[0].first();
		return n;
	};
	auto is_temporal = [](tref n) {
		return tau::get(n).find_top(is_temporal_quantifier<node>)
			!= nullptr;
	};
	// A lag on a program-set stream gives no warm-up (body_max_lookback),
	// so it neither pins nor keeps one.
	auto shifted_vars = [](tref n) {
		trefs vs;
		for (tref v : tau::get(n).select_top(is_child<node, tau::io_var>))
			if (!is_program_set_stream(get_var_name<node>(v)))
				vs.push_back(v);
		return vs;
	};
	auto has_ref = [](tref n) {
		return tau::get(n).find_top(is<node, tau::ref>) != nullptr;
	};
	bool failed = false;
	// Deepest lookback left once the non-temporal parts of @p n are
	// normalized, each on its own. The part is rebuilt through the
	// construction hooks first: that is the tree every caller normalizes
	// after `tau::reget`, and the normal form of the raw tree is computed
	// by no path but this one; its rows in the memo tables are keyed by
	// raw nodes.
	auto kept_lookback = [&](tref n) -> int_t {
		int_t kept = 0;
		trefs parts = tau::get(n).select_top([&](tref x) {
			return tau::get(x).is(tau::wff) && !is_temporal(x); });
		for (tref part : parts) {
			auto nf = r.merge_take(normalize_non_temp<node>(
				tau::reget(part)));
			if (!nf) { failed = true; return 0; }
			if (*nf) kept = std::max(kept, get_max_shift<node>(
				shifted_vars(*nf)));
		}
		return kept;
	};
	// The deepest io variable of @p n and its shift.
	auto written = [&](tref n) -> std::pair<tref, int_t> {
		tref deepest = nullptr;
		int_t k = 0;
		for (tref v : shifted_vars(n))
			if (int_t s = get_io_var_shift<node>(v); s > k)
				k = s, deepest = v;
		return { deepest, k };
	};
	// `o__warmup[t-k] = 0` at the offset of @p deepest, a fresh output
	// that holds at every step.
	auto marker = [&](tref deepest) {
		const auto& io = tau::get(deepest).is(tau::io_var)
			? tau::get(deepest) : tau::get(deepest)[0];
		return raw([&] { return tau::build_bf_eq_0(build_out_var<node>(
			tau::build_var_name("o__warmup"), io.child(1),
			get_ba_type_id<node>(bool_carrier_type<node>()))); });
	};
	// A body read positively gets the marker conjoined. One read under a
	// negation gets its negation disjoined, so the marker is conjoined
	// again once the negation is pushed through the temporal operator.
	auto pin_body = [&](tref body, tref deepest, bool positive) {
		tref m = marker(deepest);
		return raw([&] { return positive ? tau::build_wff_and(body, m)
			: tau::build_wff_or(body, tau::build_wff_neg(m)); });
	};
	// Rebuilds @p n with the children @p ch, or returns it unchanged.
	auto rebuild = [&](tref n, const trefs& ch) {
		const auto& t = tau::get(n);
		const auto& op = t[0];
		bool same = ch.size() == op.children_size();
		for (size_t i = 0; same && i < ch.size(); ++i)
			same = ch[i] == op.child(i);
		if (same) return n;
		return raw([&] {
			return tau::get(tau::wff, tau::get(op.value, ch)); });
	};
	auto with_body = [&](tref statement, size_t i, tref body) {
		trefs ch = tau::get(statement)[0].get_children();
		ch[i] = body;
		return rebuild(statement, ch);
	};
	// Whether the walk reached the current statement through conjunctions,
	// disjunctions and negations of the statement itself only. A negation
	// of a conjunction or disjunction, or an implication, is decided as
	// one clause shifted whole by its deepest lookback, so a marker on one
	// statement there would delay its siblings too.
	bool clauses_kept = true;
	// The decided formula without its outer negations and parentheses,
	// set once the operands of since and trigger are pinned.
	tref core = nullptr;
	// A stream the user named like the marker would constrain the marker.
	const bool marker_named = tau::get(fm).find_top([](tref n) {
		return is_child<node, tau::io_var>(n)
			&& get_var_name<node>(n) == "o__warmup";
	}) != nullptr;
	// Whether a statement @p s read under a negation can take the negated
	// marker without moving another clause. Besides the cases above, a
	// negated sometimes with a temporal body turns into an always, which
	// normalization merges with the always part beside it, so it is
	// pinned only when it is the whole formula. Elsewhere the statement is
	// left as written.
	auto negated_pin_keeps_clauses = [&](tref s, bool becomes_always) {
		return clauses_kept && !marker_named
			&& (!becomes_always || s == core);
	};
	// A clause whose written lookback normalization would shrink; the
	// body at child @p i gets the marker in the polarity it is read with.
	auto pin_statement = [&](tref s, size_t i, bool positive) {
		if (has_ref(s)) return s;
		auto [deepest, k] = written(s);
		if (k == 0 || kept_lookback(s) >= k) return s;
		return with_body(s, i, pin_body(tau::get(s)[0].child(i),
			deepest, positive));
	};
	// An operand of a since or trigger is guarded by its own written
	// lookback: a witness that reads t-k does not hold before step k
	// (README "Lookback initialization"). A marker on the clause around
	// it would start the clause at k but leave the operand free of that
	// guard, so an earlier step could still witness it. An operand whose
	// written lookback normalization would shrink therefore gets the
	// marker itself when it is read positively (S and T are monotone in
	// both operands, like the other temporal operators). Read under a
	// negation the operand is left as written: there the marker can only
	// be disjoined, `x || !m`, which delays the clause but would not keep
	// x from witnessing before step k.
	std::function<tref(tref, bool)> pin_past = [&](tref n, bool positive)
		-> tref
	{
		const auto& t = tau::get(n);
		if (failed || !t.is(tau::wff) || !t.has_child() || !is_temporal(n))
			return n;
		const auto& op = t[0];
		auto all = [&](bool pos) {
			trefs ch;
			for (tref c : op.get_children()) ch.push_back(pin_past(c, pos));
			return rebuild(n, ch);
		};
		switch (op.value.nt) {
		case tau::wff_neg: return all(!positive);
		case tau::wff_imply:
			return rebuild(n, { pin_past(op.first(), !positive),
				pin_past(op.second(), positive) });
		case tau::wff_rimply:
			return rebuild(n, { pin_past(op.first(), positive),
				pin_past(op.second(), !positive) });
		case tau::wff_parenthesis:
		case tau::wff_and:
		case tau::wff_or:
		case tau::wff_always:
		case tau::wff_sometimes:
		case tau::wff_until:
		case tau::wff_release:
		case tau::wff_weak_until:
			return all(positive);
		case tau::wff_since:
		case tau::wff_trigger: {
			trefs ch;
			for (tref c : op.get_children()) {
				tref x = pin_past(c, positive);
				if (failed) return n;
				if (positive && !has_ref(x)) {
					auto [deepest, k] = written(x);
					if (k > 0 && kept_lookback(x) < k)
						x = pin_body(x, deepest, true);
				}
				ch.push_back(x);
			}
			return rebuild(n, ch);
		}
		// <->, ^, ?: read an operand in both polarities; quantifiers
		// are left as written
		default: return n;
		}
	};
	std::function<tref(tref, bool)> walk;
	// A written conjunction of statements: its always statements whose
	// bodies have no temporal operator form one always part (README
	// "Lookback initialization"), enforced from their deepest lookback. Those
	// of the whole formula become one statement (flatten_always_conjuncts), so
	// one marker does for all. Under a connective each can stay a clause that
	// starts at its own lookback, so each that would start sooner gets one.
	tref whole = nullptr;
	auto group = [&](tref n, bool positive) -> tref {
		trefs leaves;
		std::function<void(tref)> collect = [&](tref x) {
			if (const auto& t = tau::get(peel(x)); t.child_is(tau::wff_and)) {
				collect(t[0].first());
				collect(t[0].second());
			} else leaves.push_back(x);
		};
		collect(n);
		subtree_map<node, tref> repl;
		trefs aw;
		for (tref leaf : leaves) {
			tref s = peel(leaf);
			const auto& t = tau::get(s);
			if (!t.has_child()) continue;
			const auto nt = t[0].value.nt;
			const bool temporal_body = t[0].children_size() == 1
				&& is_temporal(t[0].first());
			tref res = leaf;
			if (nt == tau::wff_always && !temporal_body) {
				aw.push_back(s);
				continue;
			} else if (nt == tau::wff_sometimes && !temporal_body)
				res = pin_statement(s, 0, positive);
			// A statement read under a negation is a clause too, with
			// the same start (README "Lookback initialization"): its
			// body or right operand gets the negated marker, which the
			// negation pushed through the operator conjoins again
			// (negated_pin_keeps_clauses says where that is safe).
			else if (nt == tau::wff_always || nt == tau::wff_sometimes)
				res = positive ? pin_statement(s, 0, true)
					: negated_pin_keeps_clauses(s,
						nt == tau::wff_sometimes)
					? pin_statement(s, 0, false) : s;
			else if (nt == tau::wff_until || nt == tau::wff_release
				|| nt == tau::wff_weak_until)
				res = positive ? pin_statement(s, 1, true)
					: negated_pin_keeps_clauses(s, false)
					? pin_statement(s, 1, false) : s;
			else res = walk(s, positive);
			if (res != s) repl[leaf] = res;
		}
		if (!aw.empty()) {
			trefs bodies;
			bool refs = false;
			for (tref s : aw) {
				bodies.push_back(tau::get(s)[0].first());
				refs = refs || has_ref(s);
			}
			tref merged = raw([&] { return tau::build_wff_and(bodies); });
			auto [deepest, k] = written(merged);
			if (!refs && k > 0) {
				if (positive) {
					const bool one_statement = n == whole;
					// a warm-up kept as written needs no marker
					if (!one_statement || kept_lookback(merged) < k)
					for (size_t i = 0; i < aw.size(); ++i) {
						if (!one_statement
							&& kept_lookback(bodies[i]) >= k) continue;
						repl[aw[i]] = with_body(aw[i], 0,
							pin_body(bodies[i], deepest, true));
						if (one_statement) break;
					}
				// Under a negation each always statement becomes
				// a clause of its own, which keeps the always
				// part's warm-up.
				} else for (size_t i = 0; i < aw.size(); ++i) {
					if (kept_lookback(bodies[i]) >= k) continue;
					repl[aw[i]] = with_body(aw[i], 0, pin_body(
						bodies[i], deepest, false));
				}
			}
		}
		if (repl.empty()) return n;
		std::function<tref(tref)> apply = [&](tref x) -> tref {
			if (auto it = repl.find(x); it != repl.end()) return it->second;
			const auto& t = tau::get(x);
			if (t.child_is(tau::wff_and) || t.child_is(tau::wff_parenthesis)) {
				trefs ch;
				for (tref c : t[0].get_children()) ch.push_back(apply(c));
				return rebuild(x, ch);
			}
			return x;
		};
		return apply(n);
	};
	// Tracks the polarity each statement is read with. Operators that read
	// an operand in both polarities (<->, ^, ?:) are left as written.
	walk = [&](tref n, bool positive) -> tref {
		const auto& t = tau::get(n);
		if (failed || !t.is(tau::wff) || !t.has_child()) return n;
		const auto& op = t[0];
		switch (op.value.nt) {
		case tau::wff_parenthesis:
			return rebuild(n, { walk(op.first(), positive) });
		case tau::wff_neg: {
			const bool kept = clauses_kept;
			const auto& c = tau::get(peel(op.first()));
			if (c.child_is(tau::wff_and) || c.child_is(tau::wff_or)
				|| c.child_is(tau::wff_imply)
				|| c.child_is(tau::wff_rimply))
				clauses_kept = false;
			tref res = rebuild(n, { walk(op.first(), !positive) });
			clauses_kept = kept;
			return res;
		}
		case tau::wff_imply:
		case tau::wff_rimply: {
			const bool kept = clauses_kept;
			clauses_kept = false;
			const bool left = op.value.nt == tau::wff_imply;
			tref res = rebuild(n, {
				walk(op.first(), left ? !positive : positive),
				walk(op.second(), left ? positive : !positive) });
			clauses_kept = kept;
			return res;
		}
		case tau::wff_or:
			return rebuild(n, { walk(op.first(), positive),
				walk(op.second(), positive) });
		case tau::wff_and:
		case tau::wff_always:
		case tau::wff_sometimes:
		case tau::wff_until:
		case tau::wff_release:
		case tau::wff_weak_until:
			return group(n, positive);
		default: return n;
		}
	};
	// A formula without temporal operator is one clause body, read at
	// every step: from the user it reads streams at fixed steps only (a
	// time t outside every temporal operator is refused, check_spec_time),
	// which says the same at every step.
	tref pfm = pin_past(fm, true);
	if (failed) return r;
	core = pfm;
	for (;;) {
		core = peel(core);
		if (!tau::get(core).child_is(tau::wff_neg)) break;
		core = tau::get(core)[0].first();
	}
	whole = peel(pfm);
	tref res = is_temporal(pfm) ? walk(pfm, true) : pin_statement(
		raw([&] { return tau::build_wff_always(pfm); }), 0, true);
	if (failed) return r;
	if (!is_temporal(pfm)) {
		tref body = tau::get(res)[0].first();
		res = body == pfm ? pfm : body;
	}
	return r.with_value(res);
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
// answers whether one is. `decide` gives the execution of a path, F when the
// path is unsatisfiable. A path without a verdict does not stop the scan --
// a later satisfiable one still decides the disjunction -- and each joins
// the report as a rejected candidate: demoted when a path is satisfiable,
// as the failure of the answer when none is.
template <NodeType node>
result<bool> some_path_sat(tref fm, const auto& decide) {
	using tau = tree<node>;
	result<bool> r;
	std::vector<std::pair<tref, report>> undecided;
	// true while no path is satisfiable
	auto unsat_path = [&](tref clause) {
		auto val = decide(clause);
		if (!val.has_value()) {
			undecided.emplace_back(clause, std::move(val).report());
			return true;
		}
		bool unsat = tau::get(val.value()).equals_F();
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
	if (!failed) r.error(code::internal_error, "transform_to_execution "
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

/** @internal @copydoc always_statements_from_warm_up @endinternal */
template <NodeType node>
tref always_statements_from_warm_up(tref fm, const int_t warm_up) {
	using tau = tree<node>;
	if (warm_up <= 0) return fm;
	auto peel = [](tref n) {
		while (tau::get(n).child_is(tau::wff_parenthesis))
			n = tau::get(n)[0].first();
		return n;
	};
	// the top-level conjuncts, in order, with no frame per link
	trefs conjs;
	for (trefs todo{ fm }; !todo.empty(); ) {
		tref n = peel(todo.back());
		todo.pop_back();
		if (const auto& t = tau::get(n); t.child_is(tau::wff_and)) {
			todo.push_back(t[0].second());
			todo.push_back(t[0].first());
		} else conjs.push_back(n);
	}
	// New nodes are built raw, as pin_written_warm_ups builds them: a
	// construction hook could fold a literal of a statement still to be
	// read.
	use_hooks_guard<node> hooks_off(false);
	bool changed = false;
	for (tref& c : conjs) {
		const auto& t = tau::get(c);
		if (!t.child_is(tau::wff_always)) continue;
		tref body = t[0].first();
		// a lag on a program-set stream starts no clause later
		// (body_max_lookback)
		trefs io_vars;
		for (tref v : tau::get(body).select_top(
			is_child<node, tau::io_var>))
			if (!is_program_set_stream(get_var_name<node>(v)))
				io_vars.push_back(v);
		if (get_max_shift<node>(io_vars) >= warm_up) continue;
		tref marker = tau::build_bf_eq_0(build_out_var_at_t_minus<node>(
			"o__warmup", static_cast<size_t>(warm_up),
			get_ba_type_id<node>(bool_carrier_type<node>()),
			relative_time_variable<node>(body)));
		c = tau::build_wff_always(tau::build_wff_and(body, marker));
		changed = true;
	}
	return changed ? tau::build_wff_and(conjs) : fm;
}

// With one bit in each direction and one previous step, the game
// remembers just four possible pairs besides the outstanding goals.
// Avoid building a quantified continuation for every subset of goals.
// At step zero no previous pair exists, so require every safety body
// to hold and every goal to be false there, independently of the reads.
template <NodeType node>
bool guarded_bit_game(tref fm) {
	using tau = tree<node>;
	const auto& t = tau::get(fm);
	if (!t.child_is(tau::wff_and)) return false;
	const auto clauses = get_cnf_wff_clauses<node>(fm);
	bool goal = false, history = false;
	for (tref c : clauses) {
		if (tau::get(c).child_is(tau::wff_sometimes)) goal = true;
		else if (!tau::get(c).child_is(tau::wff_always)) return false;
	}
	// A tautological safety condition may have disappeared entirely.
	if (!goal) return false;
	// A simplified tautology may leave only the output added by
	// pin_written_warm_ups. Accept it only as a positive equality
	// to zero, never by name alone. A constant zero strategy then
	// satisfies every such equality from the first defined read.
	auto warm_up = [](tref v) {
		return tau::get(v).child_is(tau::io_var)
			&& get_var_name<node>(v) == "o__warmup";
	};
	bool pinned = false;
	std::optional<size_t> input, output;
	for (tref v : t.select_top(is_child<node, tau::io_var>)) {
		const auto& x = tau::get(v);
		if (pack_modular_width<node>(x.get_ba_type()) != 1
			|| is_io_initial<node>(v) || is_weak_read<node>(v)
			|| (!x.is_input_variable() && !x.is_output_variable()))
			return false;
		if (warm_up(v)) {
			if (!x.is_output_variable() || !is_io_shift<node>(v)
				|| get_io_shift<node>(v) != 1) return false;
			pinned = true;
			continue;
		}
		if (is_io_shift<node>(v)) {
			if (get_io_shift<node>(v) != 1) return false;
			history = true;
		}
		auto& name = x.is_input_variable() ? input : output;
		const auto id = get_var_name_sid<node>(v);
		if (name && *name != id) return false;
		name = id;
	}
	if (!history || !input || !output) return false;
	for (tref v : t.get_free_vars())
		if (!tau::get(v).child_is(tau::io_var)) return false;
	if (t.find_top([](tref n) {
		const auto& x = tau::get(n);
		if (x.is(tau::constraint)) {
			const auto& op = x[0];
			return get_payload_int<node>(op[0].is(tau::num)
				? op[0] : op[1]) != 0;
		}
		return is_logical_or_functional_quant<node>(n)
			|| x.is(tau::fwd_shift) || x.is(tau::ref)
			|| x.is(tau::bf_cast) || x.is(tau::uconst_name);
	})) return false;
	for (tref c : clauses) {
		const tref body = tau::trim2(c);
		if (tau::get(body).find_top(is_temporal_quantifier<node>))
			return false;
		const bool always = tau::get(c).child_is(tau::wff_always);
		if (pinned) {
			auto marker = [&](tref n) {
				const auto& p = tau::get(n);
				return p.child_is(tau::bf_eq) && p[0][1].equals_0()
					&& p[0][0].child_is(tau::variable)
					&& warm_up(p[0][0].first());
			};
			if (always && marker(body)) continue;
			for (tref part : get_cnf_wff_clauses<node>(body))
				if ((always || !marker(part))
					&& tau::get(part).find_top(warm_up)) return false;
		}
		const auto parts = always ? get_dnf_wff_clauses<node>(body)
			: get_cnf_wff_clauses<node>(body);
		if (!std::ranges::any_of(parts, [always](tref part) {
			// Normalization expands [t != 0] into two strict
			// inequalities. Both are false at zero. Dually an
			// equality may become a conjunction true at zero.
			const auto terms = always ? get_cnf_wff_clauses<node>(part)
				: get_dnf_wff_clauses<node>(part);
			return !terms.empty() && std::ranges::all_of(terms,
				[always](tref term) {
					const auto& p = tau::get(term);
					return p.child_is(tau::constraint)
						&& ctn_holds_at<node>(p.first(), 0) == always;
				});
		})) return false;
	}
	return true;
}

/** @internal @copydoc is_tau_formula_sat @endinternal */
template <NodeType node>
result<bool> is_tau_formula_sat(tref fm, const int_t start_time,
	const bool output, const int_t clause_aw_warm_up)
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
	// the verdict under TAU_CACHE, keyed like `transform_to_execution`'s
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
	using cache_t = bounded_cache<std::pair<tref, std::pair<int_t, int_t>>,
		bool, subtree_pair_less<node, std::pair<int_t, int_t>>, 0,
		&cache_bound>;
	static cache_t& cache = tree<node>::template create_cache<cache_t>();
	const auto cache_key = std::make_pair(key_fm,
		std::make_pair(start_time, clause_aw_warm_up));
	// The memo is keyed on (formula, start_time, warm-up) only, while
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
		// A constant of type tau asked about meanwhile sets the game of a
		// revision aside (tau_ba_detail::own_question_scope), and one over
		// other traces leaves its own rows: this verdict is stored under the
		// budgets it was asked with, or not at all.
		drop_rows_of_other_budgets<node>(cache, cache_budget);
		if (cache_budget == asked_budget)
			cache.emplace(cache_key, value);
#endif // TAU_CACHE
		r = value;
	};

	LOG_TRACE << "is_tau_formula_sat/fm: " << LOG_FM(fm);
	LOG_TRACE << "is_tau_formula_sat/clause_aw_warm_up: "
		<< clause_aw_warm_up;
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
		start_time, clause_aw_warm_up, output));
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
	// `paths`, when given, is the normalized formula, a disjunction the
	// safety pipeline decides path by path.
	auto decide_by_game = [&](tref paths = nullptr) -> result<bool> {
		auto _s = r.open("ltl_realizability");
		LOG_DEBUG << "Sat decided as LTL(ABA) realizability (ltlsynt "
			"game): " << LOG_FM(fm);
		// The always statements are asked from the warm-up of the clause
		// fm is a part of, as the safety route asks them: without it the
		// game starts them earlier, where a fixed read of the clause can
		// conflict with them although they hold from the warm-up on.
		auto realizable = is_ltl_aba_realizable<node>(
			always_statements_from_warm_up<node>(fm, clause_aw_warm_up),
			start_time, output);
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
				return transform_to_execution<node>(clause,
					start_time, output, clause_aw_warm_up,
					continuation_use::verdict_route_asked);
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
	// are beyond the safety pipeline. Formulas whose only temporal
	// operators are un-nested always and sometimes normally stay with
	// it: its unrolling reads the initial values of lookback atoms exactly.
	if (sat_has_ltl_operators<node>(fm)) {
		LOG_DEBUG << "Temporal operators beyond un-nested always and "
			"sometimes: the safety pipeline does not apply";
		return decide_by_game();
	}
	// `ltl-safety-route game`: the game decides a formula that reads a
	// stream too; it falls back to the Tau fixpoints where it gives no
	// verdict (decide_ltl_aba_realizable). Its verdict is the verdict of
	// the safety pipeline wherever both decide: both decide realizability
	// (README "Satisfiability"). A formula without streams has no
	// proposition the game could play, and without ltlsynt there is no
	// game: the safety pipeline decides those as before.
	if (ltl_safety_by_game() && ltlsynt_available()
		&& tree<node>::get(fm).find_top(is_io_var<node>)) {
		LOG_DEBUG << "ltl-safety-route game: the game decides";
		return decide_by_game();
	}
	if (!start_time && !clause_aw_warm_up && !ltl_finite_routing()
		&& guarded_bit_game<node>(fm) && ltlsynt_available())
		return decide_by_game();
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
	LOG_DEBUG << "Normalized formula, each path decided by the Tau "
		"fixpoints: " << LOG_FM(normalized_fm);
	{
		auto _s = r.open("expression_paths");
		// Convert each disjunct to unbounded continuation.
		TAU_TRY(bool sat, some_path_sat<node>(normalized_fm,
			[&](tref clause) {
				return transform_to_execution<node>(
					clause, start_time, output,
					clause_aw_warm_up,
					continuation_use::verdict_route_asked);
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

// Over an infinite trace, a statement about fixed positions has the
// same truth value at every step. Negating a validity check can leave
// it under F beside a G. Move it into that G so a distant time guard
// can still use the backward walk. Finite traces keep their end rules.
template <NodeType node>
static tref trace_fixed_conjuncts(tref clause) {
	using tau = tree<node>;
	if (ltl_finite_routing() || !tau::get(clause).child_is(tau::wff_and))
		return clause;
	tref always = nullptr;
	trefs fixed;
	for (tref c : get_cnf_wff_clauses<node>(clause)) {
		if (tau::get(c).child_is(tau::wff_always) && !always) {
			always = tau::trim2(c);
			continue;
		}
		if (!tau::get(c).child_is(tau::wff_sometimes)) return clause;
		tref body = tau::trim2(c);
		if (tau::get(body).find_top([](tref n) {
			const auto& t = tau::get(n);
			return t.is(tau::constraint) || t.is(tau::ref)
				|| is_temporal_quantifier<node>(n)
				|| (t.child_is(tau::io_var) && !is_io_initial<node>(n));
		})) return clause;
		fixed.push_back(body);
	}
	if (!always || fixed.empty()) return clause;
	fixed.push_back(always);
	return tau::build_wff_always(tau::build_wff_and(fixed));
}

// A trace witnessing all the events at one step already refutes the
// implication. Try the first step at which every lookback is available
// before building flags for the entire interval up to a fixed read.
// Failure here says nothing: the events can hold at different steps.
template <NodeType node>
static bool simultaneous_trace_witness(tref clause) {
	using tau = tree<node>;
	if (ltl_finite_routing()) return false;
	trefs bodies;
	for (tref event : get_cnf_wff_clauses<node>(clause)) {
		if (!tau::get(event).child_is(tau::wff_sometimes)) return false;
		const tref body = tau::trim2(event);
		if (!far_plain_body<node>(body)) return false;
		bodies.push_back(body);
	}
	if (bodies.empty()) return false;
	return output_witness<node>(clause, bodies, false);
}

/**
 * @internal
 * @brief Whether the normalized check @p fm of `is_tau_impl` or
 * `are_tau_equivalent` has a model over traces: every input stream is read
 * as an output (`inputs_as_outputs`) and the formula is decided, the safety
 * fragment path by path by `transform_to_execution`, a check with full-LTL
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
	// transform_to_execution decides the safety fragment only; what sat
	// routes to the LTL pipeline is decided there
	if (sat_has_ltl_operators<node>(check))
		return is_tau_formula_sat<node>(check);
	// One satisfiable disjunct refutes the check even when another is
	// undecided.
	auto _s = r.open("expression_paths");
	TAU_TRY(bool sat, some_path_sat<node>(check, [](tref c) {
		if (simultaneous_trace_witness<node>(c))
			return result<tref>{tree<node>::_T()};
		return transform_to_execution<node>(trace_fixed_conjuncts<node>(c),
			0, false, 0, continuation_use::verdict);
	}));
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
	// The decided formula is f1 && !f2 over traces; its clauses keep the
	// warm-ups f1 and f2 are written with.
	tref decided;
	{
		use_hooks_guard<node> hooks_off(false);
		decided = tau::build_wff_and(f1, tau::build_wff_neg(f2));
	}
	LOG_DEBUG << "Implication over traces, refuted by a model of: "
		<< LOG_FM(decided);
	TAU_TRY(tref pinned, pin_written_warm_ups<node>(decided));
	tref imp_check;
	if (pinned != decided) {
		TAU_TRY(imp_check, normalize_with_temp_simp<node>(
			tau::reget(pinned)));
	} else {
		TAU_TRY(tref f1n, normalize<node>(f1));
		TAU_TRY(tref f2n, normalize<node>(f2));
		TAU_TRY(imp_check, normalize_with_temp_simp<node>(
			tau::build_wff_neg(tau::build_wff_imply(f1n, f2n))));
	}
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
	// The decided formula is (f1 && !f2) || (!f1 && f2) over traces, each
	// side read with the warm-ups it is written with.
	tref decided;
	{
		use_hooks_guard<node> hooks_off(false);
		decided = tau::build_wff_or(
			tau::build_wff_and(f1, tau::build_wff_neg(f2)),
			tau::build_wff_and(tau::build_wff_neg(f1), f2));
	}
	LOG_DEBUG << "Equivalence over traces, refuted by a model of: "
		<< LOG_FM(decided);
	TAU_TRY(tref pinned, pin_written_warm_ups<node>(decided));
	tref equiv_check;
	if (pinned != decided) {
		TAU_TRY_OR(equiv_check, normalize_with_temp_simp<node>(
				tau::reget(pinned)),
			code::internal_error,
			"Normalization of the equivalence check failed");
	} else {
		// Negate equivalence for unsat check
		TAU_TRY_OR(tref f1n, normalize<node>(f1), code::internal_error,
			"Normalization of the first formula failed");
		TAU_TRY_OR(tref f2n, normalize<node>(f2), code::internal_error,
			"Normalization of the second formula failed");
		TAU_TRY_OR(equiv_check, normalize_with_temp_simp<node>(
				tau::build_wff_neg(tau::build_wff_equiv(f1n, f2n))),
			code::internal_error,
			"Normalization of the equivalence check failed");
	}
	TAU_TRY(bool sat, trace_check_sat<node>(equiv_check));
	return r.with_assert_check_value(!sat);
}

// The steps of the reduction that the question whether two formulas are equal at
// every step may take beyond the first ones of a verdict. The games of most pairs of
// rounds are made with far fewer, and those of the rounds of a recurrence that never
// repeats pass any bound (docs/design/fixpoint_route.md has the numbers, and what is
// not counted).
inline constexpr size_t equality_question_work = size_t{1} << 17;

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
		const bool warm_up = std::exchange(ltl_skeleton_without_warm_up, false),
			later = std::exchange(ltl_played_from_later_step, false);
		~own_question() {
			ltl_skeleton_without_warm_up = warm_up;
			ltl_played_from_later_step = later;
		}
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
		result<bool> r;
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
		TAU_TRY(const fixpoint_verdict v, fixpoint_route_verdict_within<node>(
			fm, equality_question_work));
		if (v == fixpoint_verdict::not_taken) return r.with_error(
			code::solver_error, "whether two formulas are equal at every "
			"step could not be decided with the work this question is given",
			{{label::value, truncate_for_message(TAU_TO_STR(fm))}});
		return r.with_value(v == fixpoint_verdict::realizable);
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
			// the unrolling decides the safety fragment only; a clause
			// sat routes to the LTL pipeline is decided there. So is a
			// path of a formula kept as written that has a temporal
			// operator below a negation: the unrolling refuses it, and
			// is_tau_formula_sat normalizes it first.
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
			if (started != clause || sat_has_ltl_operators<node>(clause)
				|| !temporal_layer_is_positive<node>(clause))
			{
				auto sat = is_tau_formula_sat<node>(started, start_time,
					output);
				if (!sat.has_value()) {
					failed.emplace(result<tref>{});
					failed->merge(std::move(sat));
					return false;
				}
				if (sat.value()) clauses.push_back(clause);
				r.merge(std::move(sat));
				return true;
			}
			// only F is read: the output is built from the
			// clauses themselves, which keep their input reads
			// before step 0 for the run to fill; the decision reads
			// them as is_tau_formula_sat does
			auto val = transform_to_execution<node>(
				inputs_before_start_as_outputs<node>(clause),
				start_time, output, 0,
				continuation_use::verdict);
			if (!val.has_value()) {
				failed.emplace(std::move(val));
				return false;
			}
			bool is_f = tau::get(val.value()).equals_F();
			r.merge(std::move(val));
			if (!is_f) clauses.push_back(clause);
			return true;
		};
		for (tref c : paths) if (!keep_sat(c)) break;
		if (failed) {
			TAU_TRY_OR(tref unused, std::move(*failed),
				code::internal_error,
				"transform_to_execution returned neither a "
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
