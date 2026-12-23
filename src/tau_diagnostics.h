// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.txt

#ifndef __IDNI__TAU__TAU_DIAGNOSTICS_H__
#define __IDNI__TAU__TAU_DIAGNOSTICS_H__

#include "utility/diagnostics.h"
#include "parser_strings.h"
#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace idni::tau_lang {

/// Short alias of the parser's diagnostics namespace.
namespace diag = ::idni::diagnostics;

/// A value of type @p T or an error, with the report that explains it.
template <typename T>
using result = diag::result<T>;

/// Structured diagnostics: nodes tagged with a code, with attrs and timed scopes.
using report = diag::report;
/// The tag of a report node; its top two bits encode the severity.
using code = diag::code;
/// A labelled value attached to a report node.
using attr = diag::attr;
/// The attr labels shared with the parser.
using label = idni::parser_strings::label;
/// The output slot of one severity band (a stream or a callable).
using diag_sink = diag::sink;
/// One sink per severity band (error, warning, info).
using diag_sinks = diag::sinks;

/// @brief Static message strings, mirroring idni::parser_strings::messages.
/// Use these instead of repeating the same literal across error sites.
struct messages {
	using sv = std::string_view;
	static constexpr sv failed_to_parse_spec
		= "Failed to parse spec";
	static constexpr sv normalization_produced_no_formula
		= "normalization produced no formula";
	static constexpr sv non_temp_normalization_produced_no_formula
		= "non-temporal normalization produced no formula";
	static constexpr sv temp_normalization_produced_no_formula
		= "temporal normalization produced no formula";
	static constexpr sv failed_to_calculate_initial_spec
		= "Failed to calculate initial spec";
	static constexpr sv no_input_provided = "No input provided";
	static constexpr sv input_and_output_on_one_file
		= "an input and an output stream name the same file";
	static constexpr sv auto_continue_is_false = "Auto continue is false";
	static constexpr sv tau_meet_own_starts_refused
		= "an intersection of tau constants whose specifications start at "
		  "different steps is decided with the start of each kept, and "
		  "its program-set expression is refused";
	static constexpr sv program_set_literal_before_start_refused
		= "program-set literal is a specification its programs play "
		  "from step 0";
	static constexpr sv tau_constant_condition_refused
		= "depends on the value of an uninterpreted constant it reads "
		  "together with streams; this condition on the constant is not "
		  "supported yet";
	static constexpr sv no_solution_found = "No solution found";
	static constexpr sv rejected_candidate = "rejected candidate";
	static constexpr sv kept_conditional_alternative
		= "kept conditional alternative";
	static constexpr sv built_value_failed_its_check = "The value the "
		"solver built for a variable failed its own check against the "
		"inequalities";
	static constexpr sv solution_failed_its_check = "The solution the "
		"solver built does not satisfy the formula when checked; it is "
		"not given";
	static constexpr sv invalid_arguments = "Invalid argument(s)";
	static constexpr sv far_run_rebuild_failed = "the run stops: a "
		"specification part that ran without unrolling its far steps "
		"gave up at this step, and the part could not be built in full";
	static constexpr sv normalization_failed = "Normalization failed";
	static constexpr sv failed_to_apply_definitions
		= "Failed to apply definitions";
	static constexpr sv invalid_formula = "Invalid formula";
	static constexpr sv failed_to_parse_formula_or_term
		= "Failed to parse formula or term";
	static constexpr sv substitution_failed = "Substitution failed";
	static constexpr sv spec_contains_free_variables
		= "Spec contains free variables";
	static constexpr sv specification_could_not_be_compiled
		= "the specification could not be compiled";
	static constexpr sv failed_to_write_outputs = "Failed to write outputs";
	static constexpr sv bv_extreme_undecided
		= "a step of the search for an extreme solution stayed "
		  "undecided, so no answer is given";
	static constexpr sv no_minimum_found
		= "Solutions exist, but no minimum solution was found";
	static constexpr sv no_maximum_found
		= "Solutions exist, but no maximum solution was found";
	static constexpr sv no_least_solution = "Solutions exist, but there is no least solution";
	static constexpr sv no_greatest_solution = "Solutions exist, but there is no greatest solution";
	static constexpr sv no_order_no_extreme = "The values of this type have no order, so no solution is least or greatest: solve without --min and --max";
	// A resource limit, as a memory limit is: a default table grows until
	// memory ends, so only a table of an explicit size
	// (bdd_options<>::create(id, shift)) fills, at 2^id nodes or at a
	// variable past its shift width. What the call computed after that is
	// no answer, and none is given.
	static constexpr sv bdd_node_table_exhausted
		= "bdd node table exhausted: a node or variable did not fit in a "
		  "bdd node table of a fixed size, a resource limit, so no answer "
		  "is given";
	static constexpr sv no_ba_element_assigned_to_output
		= "No Boolean algebra element assigned to output";
	static constexpr sv execution_stopped_on_failed_step
		= "Execution stopped on a failed step";
	static constexpr sv failed_to_read_step_input
		= "Failed to read step input";
	static constexpr sv part_without_temporal_operator
		= "write `G (...)` around this part, or use an absolute step: beside "
		  "a temporal operator it must be scoped by a temporal quantifier";
	static constexpr sv quantifier_around_time
		= "not decided yet: a quantifier around this temporal operator. "
		  "Near it, each with a meaning of its own: inside the operator, as "
		  "in `G (ex x ...)`, x may differ from step to step, and <:x> in "
		  "place of `ex x` is one value chosen before the first step";
	// Errors that only say the step around another error failed: they are
	// shown when nothing before them says why (hide_consequences).
	static constexpr sv type_inference_failed = "type inference failed";
	static constexpr sv formula_has_semantic_error
		= "the formula has a semantic error";
	static constexpr sv constant_of_type_failed
		= "parsing a constant failed for its type";
	static constexpr sv term_is_no_specification
		= "Invalid formula: a term stands for a specification only as a "
		  "Boolean combination of constants of type tau";
	static constexpr sv decision_without_verdict_or_error
		= "internal error: a decision returned neither a verdict nor "
		  "an error";
	static constexpr sv no_verdict_configuration
		= "configuration error: a tool or a setting the decision needs "
		  "is missing or not trusted (see above), so no verdict is given";
	static constexpr sv nlang_defunct
		= "nlang is defunct: do not rely on it, its answers come from an "
		  "LLM oracle and are not reproducible";
	static constexpr sv no_verdict_internal
		= "internal error: a step of the decision failed (see above), so "
		  "no verdict is given";
	static constexpr sv no_verdict_refused
		= "the decision refused the specification (see above), so no "
		  "verdict is given";
	static constexpr sv non_temporal_normalization_failed
		= "non-temporal normalization failed";
	static constexpr sv invalid_ba_type_id
		= "the Boolean-algebra type id is invalid";
	static constexpr sv ba_option_without_type_prefix
		= "The option of the algebra does not carry its type prefix";
	static constexpr sv env_variable_of_no_option
		= "No option reads this environment variable, one edit away "
		  "from the variable of an option";
};

/// @brief Gates per-rule application/hit accounting in nso_rr_apply(rule, tref),
/// which the normalizer flushes into its report; off by default since it costs
/// a map lookup per rewrite. The CLI sets it from its "benchmarks" option, so a
/// benchmark run (file spec or REPL) also gets rule counts. Process-wide, not
/// per thread: main() sets it on its own thread, and the interactive REPL
/// evaluates each command on a thread of its own.
inline bool rule_counting = false;

/// @brief The reports of work whose signature carries no channel: a
/// printer, a hashing function, a Boolean operator, a rewrite hook, an
/// extractor, a budget scope. They wait here until the next operation
/// boundary drains them: `with_budget` (tau_memory_budget.h) appends them to
/// the result of the operation, demoted to warnings when that result has no
/// error of its own, and the REPL evaluator prints them after each command.
/// Process-wide, not per thread, as @ref rule_counting is: one thread uses
/// it at a time, under the threading contract of api.h, but not always the
/// same thread.
inline report& pending_report() {
	static report rep;
	return rep;
}

/// @brief Appends @p rep to @ref pending_report.
/// @param rep The report of work that has no result to ride.
inline void note_pending_report(report&& rep) {
	pending_report().append(std::move(rep));
}

/// @brief Appends the report of @p r to @ref pending_report when it carries
/// an error; a result that merely has no value leaves nothing behind.
/// @param r The result a caller reduces to its value, or to a fallback.
template <typename T>
void note_pending_failure(result<T>&& r) {
	if (r.has_error()) note_pending_report(std::move(r).report());
}

/// @brief Whether @p msg refuses a tau constant: an intersection whose
/// operands start at different steps and whose program-set expression is
/// refused (messages::tau_meet_own_starts_refused), or a set of programs
/// whose literal reads a stream before step 0
/// (messages::program_set_literal_before_start_refused).
inline bool names_tau_constant_refusal(std::string_view msg) {
	return msg.find(messages::tau_meet_own_starts_refused)
			!= std::string::npos
		|| msg.find(messages::program_set_literal_before_start_refused)
			!= std::string::npos;
}

/// @brief Whether @p rep holds the error of a refused tau constant
/// (names_tau_constant_refusal).
inline bool has_nested_tau_refusal(const report& rep) {
	for (const auto& n : rep.nodes())
		if (diag::is_error(n.tag)
			&& names_tau_constant_refusal(rep.str(n.key))) return true;
	return false;
}

/// @brief The message of the tau constant refusal waiting in
/// @ref pending_report, if one does (names_tau_constant_refusal), or of the
/// refusal of a condition on an uninterpreted constant that a tau constant
/// reads (messages::tau_constant_condition_refused), which the comparison
/// hooks leave there when they keep the atom; its lines are then marked
/// printed, as the caller's own error carries the message in their place.
inline std::optional<std::string> take_nested_tau_refusal_message() {
	std::optional<std::string> msg;
	for (auto& n : pending_report().nodes())
		if (diag::is_error(n.tag)
			&& (names_tau_constant_refusal(pending_report().str(n.key))
				|| pending_report().str(n.key).find(
					messages::tau_constant_condition_refused)
						!= std::string::npos))
		{
			if (!msg) msg = std::string(pending_report().str(n.key));
			n.printed = true;
		}
	return msg;
}

/// @brief Returns and clears @ref pending_report.
inline report take_pending_report() {
	report r = std::move(pending_report());
	pending_report() = report{};
	return r;
}

/// @brief Drains @ref pending_report into @p r, the result of the operation
/// that reached a boundary. The errors become warnings when @p r has no
/// error of its own, so a result never carries both a value and an error;
/// a failed @p r keeps them as the errors they are.
/// @param r The result of the operation.
template <typename T>
void append_pending_report(result<T>& r) {
	report pending = take_pending_report();
	if (pending.nodes().empty()) return;
	if (!r.has_error()) pending.demote_errors_to_warnings();
	r.append(std::move(pending));
}

/// @brief Ends @p r, into which a decision that gave no verdict was merged:
/// the error of that decision says why, and is passed on alone, with no line
/// of the caller's own after it. A decision that gave neither a verdict nor
/// an error broke the contract of result: an internal error, never UNKNOWN.
/// @param r The result the failed decision was merged into.
/// @return @p r, failed.
template <typename T>
result<T> pass_on_no_verdict(result<T>& r) {
	if (r.has_error()) return std::move(r);
	return r.with_error(code::internal_error,
		messages::decision_without_verdict_or_error);
}

/// @brief Whether @p rep carries a node tagged @p c.
/// @param rep The report to search.
/// @param c The code to look for.
/// @return True when some node of @p rep has tag @p c.
inline bool report_has_code(const report& rep, code c) {
	for (const auto& n : rep.nodes()) if (n.tag == c) return true;
	return false;
}

/// @brief Whether @p rep holds an error or a warning, the messages a user
/// reads. Scopes, timings and counters are none.
/// @param rep The report to search.
inline bool report_tells_message(const report& rep) {
	return std::ranges::any_of(rep.nodes(), [](const auto& n) {
		return diag::is_error(n.tag) || diag::is_warning(n.tag);
	});
}

/// @brief Keeps @p rep in @p reports under @p key, for a hit of the cache
/// beside it to append, when it holds a message (report_tells_message).
/// A report of timings and counters alone is not kept: a hit does none of
/// that work again, and a caller that asks the same question many times, as
/// the data game does for each value of a comparison, would hold a copy of
/// it for every hit.
/// @tparam Reports A map from the keys of the cache to reports.
/// @param reports The reports kept beside the cache.
/// @param key The key of the cached value.
/// @param rep The report of its computation.
template <typename Reports, typename Key>
void keep_messages_for_hits(Reports& reports, const Key& key,
	const report& rep)
{
	if (report_tells_message(rep)) reports.emplace(key, rep);
}

/// @brief Whether @p rep carries an error tagged @p c and no error of any
/// other code, so a check expecting that one failure cannot pass on another:
/// a solve that gave up on a value for its size fails with code::unsat and
/// code::solver_error, which says nothing about a solution.
inline bool report_fails_only_with(const report& rep, code c) {
	bool found = false;
	for (const auto& n : rep.nodes()) {
		if (!diag::is_error(n.tag)) continue;
		if (n.tag != c) return false;
		found = true;
	}
	return found;
}

/// @brief The raw value of attr @p lbl on node @p n.
/// The one place that indexes a node's attrs by label; every other lookup
/// below is built on this.
/// @param rep The report owning @p n and its attrs.
/// @param n A node of @p rep.
/// @param lbl The attr label.
/// @return The stored value (an interned key for a text label), or nullopt
///         when @p n does not carry @p lbl.
inline std::optional<int64_t> node_attr_value(const report& rep,
	const diag::node& n, idni::int_t lbl)
{
	for (uint8_t a = 0; a < n.attr_cnt; ++a) {
		const auto& at = rep.attrs()[n.attr_off + a];
		if (at.key == lbl) return at.value;
	}
	return std::nullopt;
}

/// @brief node_attr_value's result decoded as interned text.
/// A text label -- name, value, type_name, path, expected -- stores an
/// interned key; is_text_label decides which, never the sign of the value.
/// The caller must pass a text label: the value is decoded unconditionally.
/// @param rep The report owning @p n and its string table.
/// @param n A node of @p rep.
/// @param lbl A text attr label.
/// @return The text, or nullopt when @p n does not carry @p lbl.
inline std::optional<std::string> node_attr_text(const report& rep,
	const diag::node& n, idni::int_t lbl)
{
	auto v = node_attr_value(rep, n, lbl);
	if (!v) return std::nullopt;
	return std::string(rep.str(static_cast<idni::int_t>(*v)));
}

/// @brief The value of the first attr tagged @p lbl found anywhere in @p rep.
/// @param rep The report to search, in node order.
/// @param lbl The attr label.
/// @return The raw value, or nullopt when no node carries @p lbl.
inline std::optional<int64_t> report_attr_value(const report& rep,
	idni::int_t lbl)
{
	for (const auto& n : rep.nodes())
		if (auto v = node_attr_value(rep, n, lbl)) return v;
	return std::nullopt;
}

/// @brief Whether some node in @p rep carries an attr tagged @p lbl.
/// @param rep The report to search.
/// @param lbl The attr label.
/// @return True when the attr is found.
inline bool report_has_attr(const report& rep, idni::int_t lbl) {
	return report_attr_value(rep, lbl).has_value();
}

/// @brief Whether node @p n of @p rep is a configuration error: a
/// `code::not_found` node that names (`label::name`) what the user has not
/// set up, a program missing or not trusted as spawn_capture and the Spot
/// backend name it, or a setting such as the API key of the nlang oracle.
/// @param rep The report owning @p n.
/// @param n A node of @p rep.
/// @return True when @p n is such an error.
inline bool names_missing_configuration(const report& rep,
	const diag::node& n)
{
	return n.tag == code::not_found
		&& node_attr_value(rep, n, label::name).has_value();
}

/// @brief The name of the first program or setting @p rep finds missing
/// (names_missing_configuration).
/// @param rep The report to search.
/// @return The name, or nullopt when @p rep holds no configuration error.
inline std::optional<std::string> missing_configuration(const report& rep) {
	for (const auto& n : rep.nodes())
		if (names_missing_configuration(rep, n))
			return node_attr_text(rep, n, label::name);
	return std::nullopt;
}

/// @brief Closes a decision that got no verdict with the error that names
/// its cause in the report of @p r: a configuration error when something
/// the decision needs is missing or not trusted (missing_configuration),
/// an internal error when a step failed (`code::internal_error`), a
/// refusal when the decision refused the specification (its own error,
/// the last of the report, is `code::unsupported_operation`, as when
/// ltl-verify-strategy rejects every strategy of ltlsynt), and otherwise
/// the decision's own error, passed on alone, as pass_on_no_verdict does.
/// None of them is an UNKNOWN of the caller's.
/// @param r The result of the decision, which holds the cause; the report
///        of the decision is the last merged into it.
/// @param prefix Put before the message of the first three.
/// @return @p r with the closing error.
template <typename T>
result<T>&& close_without_verdict(result<T>& r, const std::string& prefix = {})
{
	const report& rep = r.report();
	if (missing_configuration(rep))
		return r.with_error(code::not_found, prefix
			+ std::string(messages::no_verdict_configuration));
	if (report_has_code(rep, code::internal_error))
		return r.with_error(code::internal_error, prefix
			+ std::string(messages::no_verdict_internal));
	// the error of the decision itself, the last (the errors of its
	// steps come before it)
	std::optional<code> last;
	for (const auto& n : rep.nodes())
		if (diag::is_error(n.tag)) last = n.tag;
	if (last == code::unsupported_operation)
		return r.with_error(code::unsupported_operation, prefix
			+ std::string(messages::no_verdict_refused));
	if (r.has_error()) return std::move(r);
	return r.with_error(code::internal_error,
		messages::decision_without_verdict_or_error);
}

/// @brief Keeps out of the print of a route that another route replaced
/// what the route found missing or not trusted
/// (names_missing_configuration), which the answer of the other route did
/// not need and would read as its final word. The other errors of the
/// route still print, as warnings (append_rejected_candidate).
/// @param rep The report of the replaced route.
inline void hide_replaced_route_configuration(const report& rep) {
	for (const auto& n : rep.nodes())
		if (names_missing_configuration(rep, n)) n.printed = true;
}

/// @brief Whether a step stopped because it needs input.
/// code::invalid_state is reserved for exactly that: a completed step never
/// carries it.
/// @param rep The step's report.
/// @return True when @p rep carries a code::invalid_state node.
inline bool step_awaiting_input(const report& rep) {
	return report_has_code(rep, code::invalid_state);
}

/// @brief Whether a step stopped on an input it could not read or parse.
/// Such a step carries code::invalid_state too, so that a console prompt can
/// ask for the value again. A stream with no prompt, such as a file, cannot.
/// @param rep The step's report.
/// @return True when @p rep carries the error of a failed read.
inline bool step_read_failed(const report& rep) {
	return report_has_code(rep, code::parse_error)
		|| report_has_code(rep, code::io_error)
		|| report_has_code(rep, code::invalid_input_stream)
		|| report_has_code(rep, code::missing_type_information);
}

/// @brief Keep the pause marker of a step out of the next print of @p rep.
///
/// A step that pauses with auto continue off fails with
/// messages::auto_continue_is_false, so callers of the API see no value.
/// The pause is a normal stop, so a print shows the rest of the report only:
/// another error the step merged before it pauses still prints.
/// @param rep The step's report.
inline void hide_step_pause(const report& rep) {
	const auto& nodes = rep.nodes();
	for (size_t i = 0; i < nodes.size(); ++i)
		if (nodes[i].tag == code::invalid_state
			&& rep.str(nodes[i].key) == messages::auto_continue_is_false)
				nodes[i].printed = true;
}

/// @brief Keep the UNKNOWN lines of an attempt out of the prints of @p rep,
/// once another route has decided what the attempt left open, or a time
/// limit has stopped the command.
///
/// An undecided answer closes with a line that says UNKNOWN. When a later
/// route decides the question, the attempt's report joins the answer as a
/// rejected candidate, its errors demoted to warnings
/// (append_rejected_candidate), and a print would show its UNKNOWN line
/// beside the verdict, as a second answer that contradicts it. When a
/// bitvector question passed the time limit the user set, the command
/// answers with that limit (with_budget), and what the missing answer left
/// undecided would print an UNKNOWN line before it. The line stays in the
/// report, where a reprint shows it; the attempt's other lines still print.
/// @param rep The report of the attempt.
/// @param from The first node of @p rep the attempt holds.
/// @param to The node past its last: an attempt already appended to the
///        report of the search (append_rejected_candidate) is the range of
///        nodes the append added, and the nodes around it are left as they
///        are.
inline void hide_superseded_unknowns(const report& rep, size_t from = 0,
	size_t to = std::numeric_limits<size_t>::max())
{
	const auto& nodes = rep.nodes();
	for (size_t i = from; i < std::min(to, nodes.size()); ++i)
		if ((diag::is_error(nodes[i].tag) || diag::is_warning(nodes[i].tag))
			&& rep.str(nodes[i].key).starts_with("UNKNOWN"))
				nodes[i].printed = true;
}

/// @brief Collapses newlines and caps the length of value text quoted in a
/// diagnostic message, so a whole spec pasted as an input value does not
/// flood the report.
/// @param v The text to quote.
/// @param max_len Characters kept before the "..." suffix is appended.
/// @return @p v with each CR/LF replaced by a space, cut to @p max_len
///         characters plus "..." when longer.
inline std::string truncate_for_message(std::string_view v,
	size_t max_len = 120)
{
	std::string s;
	s.reserve(v.size());
	for (char c : v) s += (c == '\n' || c == '\r') ? ' ' : c;
	if (s.size() > max_len) s = s.substr(0, max_len) + "...";
	return s;
}

/// @brief Turns each error of @p rep tagged @p c into a warning; its
/// message, attrs and place in the tree stay, and so do the other errors.
///
/// A failure whose report holds a refutation (code::unsat) that did not
/// decide it, as a search that found no model before a budget stopped it,
/// passes it on as a warning: no error of its report then reads as one.
/// The report is rebuilt node by node, as the parser's report has no way
/// to change one tag in place. Call it on a report with no open scope.
/// @param rep The report.
/// @param demoted Whether an error with the given code is demoted.
template <typename F>
void demote_errors_if(report& rep, F&& demoted) {
	const auto& nodes = rep.nodes();
	auto demotes = [&](code c) { return diag::is_error(c) && demoted(c); };
	if (std::ranges::none_of(nodes, [&](const auto& n) {
		return demotes(n.tag); })) return;
	report out;
	// a key of rep in out: a static one is shared, a dynamic one is
	// interned again
	auto key_of = [&](idni::int_t k) {
		return k < 0 ? out.intern_dynamic(rep.str(k)) : k;
	};
	const auto& attrs = rep.attrs();
	// the nodes of rep that are open in out: a node's parent comes before
	// it, and its subtree right after it
	std::vector<int32_t> open;
	for (size_t i = 0; i < nodes.size(); ++i) {
		const auto& n = nodes[i];
		while (!open.empty() && open.back() != n.parent)
			out.pop_node(), open.pop_back();
		std::vector<diag::attr_in> extra;
		for (size_t a = n.attr_off; a < n.attr_off + n.attr_cnt; ++a) {
			const attr& at = attrs[a];
			if (idni::parser_strings::is_text_label(at.key))
				extra.emplace_back(at.key, rep.str(
					static_cast<idni::int_t>(at.value)));
			else {
				diag::attr_in in(at);
				in.key = key_of(at.key);
				extra.push_back(in);
			}
		}
		out.push_node(demotes(n.tag) ? code::warning : n.tag, key_of(n.key),
			n.value, extra);
		out.nodes().back().printed = n.printed;
		open.push_back(static_cast<int32_t>(i));
	}
	while (!open.empty()) out.pop_node(), open.pop_back();
	rep = std::move(out);
}

/// @brief demote_errors_if for the errors tagged @p c.
inline void demote_errors_with_code(report& rep, code c) {
	demote_errors_if(rep, [c](code x) { return x == c; });
}

/// @brief demote_errors_if for every error: what failed is refused, and the
/// work it was given to goes on.
inline void demote_errors(report& rep) {
	demote_errors_if(rep, [](code) { return true; });
}

/// @brief Appends node @p i of @p rep to @p out at the top level, with its
/// tag, message, value, attrs and printed mark, and none of its children.
/// An error or warning prints flat either way, so the line it prints is
/// the one it printed in @p rep.
/// @param out The report that takes the node; it has no open scope.
/// @param rep The report holding the node.
/// @param i The index of the node in @p rep.
inline void append_node_alone(report& out, const report& rep, size_t i) {
	const auto& n = rep.nodes()[i];
	auto key_of = [&](idni::int_t k) {
		return k < 0 ? out.intern_dynamic(rep.str(k)) : k;
	};
	const auto& attrs = rep.attrs();
	std::vector<diag::attr_in> extra;
	for (size_t a = n.attr_off; a < n.attr_off + n.attr_cnt; ++a) {
		const attr& at = attrs[a];
		if (idni::parser_strings::is_text_label(at.key))
			extra.emplace_back(at.key, rep.str(
				static_cast<idni::int_t>(at.value)));
		else {
			diag::attr_in in(at);
			in.key = key_of(at.key);
			extra.push_back(in);
		}
	}
	out.push_node(n.tag, key_of(n.key), n.value, extra);
	out.nodes().back().printed = n.printed;
	out.pop_node();
}

/// @brief Notes in @ref pending_report why @p r leaves the atom of its
/// caller undecided, when the answer must give the reason: the refusal of a
/// tau constant (has_nested_tau_refusal), so that the undecided answer says
/// it (nested_tau_refusal_message) and not UNKNOWN, or a tool or a setting
/// the user has not set up (missing_configuration), without which the atom
/// stays undecided whoever asks about it next. Another failure is not noted:
/// the decision that reaches the atom meets it again and reports it. Only
/// the errors are noted, each once while it waits: a rewriter asks about the
/// same atom at every place it occurs.
template <typename T>
void note_pending_undecided_reason(result<T>&& r) {
	if (!r.has_error()) return;
	const report rep = std::move(r).report();
	if (!has_nested_tau_refusal(rep) && !missing_configuration(rep)) return;
	std::set<std::string> told;
	const auto& waiting = pending_report();
	for (size_t i = 0; i < waiting.nodes().size(); ++i)
		told.insert(waiting.format_message(i));
	report reason;
	for (size_t i = 0; i < rep.nodes().size(); ++i)
		if (diag::is_error(rep.nodes()[i].tag)
			&& told.insert(rep.format_message(i)).second)
				append_node_alone(reason, rep, i);
	if (!reason.nodes().empty()) note_pending_report(std::move(reason));
}

/// @brief Keeps the errors and warnings of @p rep under every scope named
/// @p scope out of every later print of it, and of a report it is appended
/// to; with an empty @p scope, every error and warning of @p rep.
/// @param rep The report.
/// @param scope The name of the scopes whose messages are hidden.
/// @param each Called with the text of each message it hides, in order.
template <typename F>
void hide_scope_messages(const report& rep, std::string_view scope, F&& each) {
	const auto& nodes = rep.nodes();
	// nodes are in pre-order: a parent comes before its children
	std::vector<bool> inside(nodes.size(), false);
	for (size_t i = 0; i < nodes.size(); ++i) {
		const auto& n = nodes[i];
		inside[i] = scope.empty()
			|| (n.parent >= 0 && static_cast<size_t>(n.parent) < i
				&& inside[static_cast<size_t>(n.parent)])
			|| rep.str(n.key) == scope;
		if (!inside[i] || n.printed
			|| !(diag::is_error(n.tag) || diag::is_warning(n.tag)))
				continue;
		each(rep.format_message(i));
		n.printed = true;
	}
}

/// @brief The text of a rendered candidate for a message: the candidate,
/// unless it names a stream or a choice constant that Tau adds to decide a
/// union or complement value (a program-set stream, `w_ps...`, or a hidden
/// choice constant, `_w_ps...`). Those names only decide realizability
/// and are never shown, so a description stands in its place.
inline std::string hidden_free_candidate(std::string_view candidate) {
	auto ident = [](char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			|| (c >= '0' && c <= '9') || c == '_';
	};
	bool hidden = candidate.find("_w_ps") != std::string_view::npos;
	for (size_t p = candidate.find("w_ps"); !hidden
		&& p != std::string_view::npos; p = candidate.find("w_ps", p + 1))
			hidden = (p == 0 || !ident(candidate[p - 1]))
				&& p + 4 < candidate.size() && ident(candidate[p + 4]);
	if (!hidden) return std::string(candidate);
	return "(a specification over the streams Tau adds to decide a union "
		"or complement value, not shown)";
}

/// @brief Appends the report of a candidate that lost a search to @p r,
/// under a "rejected candidate" scope whose info says why it lost and
/// names it in a label::value attr.
/// @tparam R A report, or a result whose report takes the candidate.
/// @param r The report of the search.
/// @param why Why the candidate was rejected.
/// @param candidate The rendered candidate; it goes through
///        hidden_free_candidate and truncate_for_message.
/// @param cand The report of the candidate.
/// @param demote Whether the errors of @p cand become warnings. Pass false
///        when the search itself fails, so that the errors of the losing
///        candidates explain that failure.
template <typename R>
void append_rejected_candidate(R& r, std::string_view why,
	std::string_view candidate, report&& cand, bool demote = true)
{
	auto sc = r.open(messages::rejected_candidate);
	r.info(why, {{label::value,
		truncate_for_message(hidden_free_candidate(candidate))}});
	if (demote) cand.demote_errors_to_warnings();
	r.append(std::move(cand));
}

/// @brief Appends the report of a candidate that gave up to @p r as a
/// rejected candidate: its refutations (code::unsat) become warnings, as a
/// give-up that holds one is no refutation, and its other errors stay.
///
/// The refutations are demoted in the candidate before it joins @p r:
/// demote_errors_with_code rebuilds the report and drops its open scopes,
/// and @p r may be inside one, which the errors added to it afterwards
/// would then leave.
/// @tparam R A report, or a result whose report takes the candidate.
/// @param r The report of the search.
/// @param why Why the candidate gave up.
/// @param candidate The rendered candidate; it goes through
///        truncate_for_message.
/// @param cand The report of the candidate.
template <typename R>
void append_gave_up_candidate(R& r, std::string_view why,
	std::string_view candidate, report&& cand)
{
	demote_errors_with_code(cand, code::unsat);
	append_rejected_candidate(r, why, candidate, std::move(cand), false);
}

/// @brief Keeps the messages of the rejected candidates in @p rep out of
/// every later print of it, and of a report it is appended to.
///
/// A search that reached its result keeps the report of each candidate it
/// rejected on the way (append_rejected_candidate): the benchmarks still
/// show its scope, why it lost and its time. The errors and warnings inside
/// tell why a candidate lost, not what the result is, so no print shows
/// them; @p each takes the text of each one instead, for the debug log.
/// Only reprint shows them again.
/// @param rep The report of a search that reached its result.
/// @param each Called with the text of each message it hides, in order.
template <typename F>
void hide_rejected_candidates(const report& rep, F&& each) {
	hide_scope_messages(rep, messages::rejected_candidate,
		std::forward<F>(each));
}

/// @brief Appends the report of an alternative kept for the inputs that
/// allow it to @p r, under a "kept conditional alternative" scope whose info
/// says so and names it in a label::value attr, and keeps its messages out
/// of every later print.
///
/// The executability check of an alternative asks whether it can run for
/// every input. A conditional alternative cannot, so the check fails, yet a
/// step plays it whenever the inputs allow it. The failure is why it is
/// conditional, not a failure of the step: its errors become warnings, and
/// @p each takes the text of each message for the debug log.
/// @tparam R A report, or a result whose report takes the alternative.
/// @param r The report of the caller.
/// @param alternative The rendered alternative; it goes through
///        truncate_for_message.
/// @param alt The report of the executability check of the alternative.
/// @param each Called with the text of each message it hides, in order.
template <typename R, typename F>
void append_kept_conditional_alternative(R& r, std::string_view alternative,
	report&& alt, F&& each)
{
	alt.demote_errors_to_warnings();
	hide_scope_messages(alt, {}, std::forward<F>(each));
	auto sc = r.open(messages::kept_conditional_alternative);
	r.info("the alternative holds only for some inputs; a step plays it "
		"when the inputs allow it",
		{{label::value,
			truncate_for_message(hidden_free_candidate(alternative))}});
	r.append(std::move(alt));
}

/// @brief Keeps each error and warning of @p rep that repeats an earlier
/// one, word for word, out of every later print of it.
///
/// A decision that asks the same question several times (a constant
/// normalized at each occurrence, a step tried again) adds the same message
/// each time; the user reads it once. An error and a warning with the same
/// text are not repeats of each other: a demoted rejected candidate
/// (append_rejected_candidate) comes before the error of the failure it
/// belongs to, and hiding that error would leave the failure shown as a
/// warning only.
/// @param rep The report about to be printed.
inline void hide_repeated_messages(const report& rep) {
	std::set<std::pair<bool, std::string>> seen;
	const auto& nodes = rep.nodes();
	for (size_t i = 0; i < nodes.size(); ++i) {
		const auto& n = nodes[i];
		if (n.printed || !(diag::is_error(n.tag) || diag::is_warning(n.tag)))
			continue;
		if (!seen.insert({ diag::is_error(n.tag), rep.format_message(i) })
			.second) n.printed = true;
	}
}

/// @brief Keeps out of every later print of @p rep each error that only says
/// the step around an earlier error failed (messages::type_inference_failed
/// and its like).
///
/// Each layer an error passes may add its own line, and callers of the API
/// read them all. A user reads what is wrong and what to write once; the
/// lines after it would hide it. An error of that kind with no other error
/// before it is all there is, and stays. The cause of
/// messages::formula_has_semantic_error is a warning: has_semantic_error
/// records it so, since it answers a question and does not fail.
/// @param rep The report about to be printed.
inline void hide_consequences(const report& rep) {
	static constexpr auto consequences = std::to_array<std::string_view>({
		messages::type_inference_failed,
		messages::formula_has_semantic_error,
		messages::constant_of_type_failed,
		messages::term_is_no_specification,
		messages::failed_to_read_step_input });
	bool cause = false, warned = false;
	for (const auto& n : rep.nodes()) {
		if (diag::is_warning(n.tag)) warned = true;
		if (!diag::is_error(n.tag)) continue;
		const std::string_view text = rep.str(n.key);
		if (std::ranges::find(consequences, text) == consequences.end())
			cause = true;
		else if (cause || (warned
			&& text == messages::formula_has_semantic_error))
				n.printed = true;
	}
}

/// @brief Brings @p rep to what a user is shown of it: each message once, and
/// no line that only says something failed after the one that says why.
inline void prepare_for_print(const report& rep) {
	hide_repeated_messages(rep);
	hide_consequences(rep);
}

} // namespace idni::tau_lang

/// Token-pastes @p a and @p b without expanding them first.
#define TAU_TRY_CONCAT_INNER(a, b) a##b
/// Token-pastes @p a and @p b after expanding them (used with __LINE__).
#define TAU_TRY_CONCAT(a, b) TAU_TRY_CONCAT_INNER(a, b)

/// Sequential try-step for a function that owns a local `result<T> r;`.
/// `TAU_TRY(decl, expr)` evaluates `expr` (a `result<U>`), always merges its
/// report into `r`, and on success binds its value to `decl`; on failure it
/// returns `r` immediately. Use as a standalone statement (not as the
/// unbraced body of `if`/`else`/a loop). Put a `TAU_TRY` call inside the
/// same block as any `scope_guard` it should close on early return -- the
/// guard's destructor (or an explicit `.close()`) runs as part of that
/// block unwinding, the same as any other early `return r;`.
#define TAU_TRY(decl, expr) \
	auto TAU_TRY_CONCAT(_tau_try_, __LINE__) = r.merge_take(expr); \
	if (!TAU_TRY_CONCAT(_tau_try_, __LINE__)) return r; \
	decl = std::move(*TAU_TRY_CONCAT(_tau_try_, __LINE__))

/// Like TAU_TRY, for a `result<void>` child: always merges its report into
/// `r` and returns `r` on failure. Binds nothing, so it is a plain statement
/// (same scope_guard/early-return contract as TAU_TRY).
#define TAU_TRY_VOID(expr) \
	if (!r.merge_ok(expr)) return r

/// Like TAU_TRY, but for a malformed child (neither value nor error): synthesizes
/// @p c / @p msg via `result::take_or_error` instead of `merge_take`. Same
/// scope_guard/early-return contract as TAU_TRY.
#define TAU_TRY_OR(decl, expr, c, msg) \
	auto TAU_TRY_CONCAT(_tau_try_, __LINE__) = r.take_or_error(expr, c, msg); \
	if (!TAU_TRY_CONCAT(_tau_try_, __LINE__)) return r; \
	decl = std::move(*TAU_TRY_CONCAT(_tau_try_, __LINE__))

/// Like TAU_TRY_OR, but attaches @p attrs (a braced std::initializer_list<attr>)
/// to the synthesized error.
#define TAU_TRY_OR_ATTR(decl, expr, c, msg, attrs) \
	auto TAU_TRY_CONCAT(_tau_try_, __LINE__) = r.take_or_error(expr, c, msg, attrs); \
	if (!TAU_TRY_CONCAT(_tau_try_, __LINE__)) return r; \
	decl = std::move(*TAU_TRY_CONCAT(_tau_try_, __LINE__))

#endif // __IDNI__TAU__TAU_DIAGNOSTICS_H__
