// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__REPL_EVALUATOR_TMPL_H__
#define __IDNI__TAU__REPL_EVALUATOR_TMPL_H__

#include "repl_evaluator.h"
#include "scoped_value.h"
#include "utility/characters.h"
#include <functional>
#include <limits>
#include <new>
#include <sstream>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "repl_evaluator"

namespace idni::tau_lang {

#define TC_STATUS        TC.BG_LIGHT_CYAN()
#define TC_STATUS_OUTPUT TC(term::color::GREEN, term::color::BG_LIGHT_CYAN, \
							term::color::BRIGHT)
#define TC_ERROR         TC(term::color::RED,   term::color::BRIGHT)
#define TC_PROMPT        TC(term::color::WHITE, term::color::BRIGHT)
#define TC_OUTPUT        TC.GREEN() // TODO: change to term::color::GREEN()

/** @internal @copydoc repl_evaluator::invalid_argument @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::invalid_argument() const {
	print_error(code::invalid_argument, "Invalid argument");
	return nullptr;
}

/** @internal @copydoc repl_evaluator::print_error @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_error(code c, std::string_view msg,
	std::initializer_list<idni::diagnostics::attr_in> extra) const
{
	report rep;
	rep.error(c, msg, extra);
	rep.print(err);
	error = true;
}

/** @internal @copydoc repl_evaluator::fail(const report&, bool) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::fail(const report& rep, bool retry) const {
	prepare_for_print(rep);
	out.flush(); // the diagnostics follow the output written before them
	// the timings and counts print with the benchmarks only, as on a success
	if (opt.print_benchmarks) rep.print(err);
	else rep.print(idni::diagnostics::sinks{
		.error = &err, .warning = &err, .info = {} });
	if (!retry) error = true;
}

/** @internal @copydoc repl_evaluator::print_warning @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_warning(std::string_view msg,
	std::initializer_list<idni::diagnostics::attr_in> extra) const
{
	report rep;
	rep.warning(msg, extra);
	out.flush();
	rep.print(err);
}

/// The position, in a history of @p size entries, of the entry `%k` names
/// (@p relative false) or `%-k` names (@p relative true; `%` is `%-0`), or
/// nullopt when there is no such entry.
inline std::optional<size_t> history_position(bool relative, size_t k,
	size_t size)
{
	if ((relative && k >= size) || (!relative && (k == 0 || k > size)))
		return std::nullopt;
	return relative ? size - k - 1 : k - 1;
}

/** @internal @copydoc repl_evaluator::history_retrieve @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<size_t> repl_evaluator<BAs...>::history_retrieve(
	const tt& n, bool silent) const
{
	const auto kind = n | tt::only_child | tt::nt;
	const bool relative = kind == tau::rel_history;
	const auto id = n | kind | tau::history_id;
	// Saturate before narrowing, even on a 32-bit host.
	const size_t idx = id ? static_cast<size_t>(std::min<uint64_t>(
		id.value_tree().get_num(), std::numeric_limits<size_t>::max())) : 0;
	auto pos = history_position(relative, idx, H.size());
	if (!pos && !silent)
		out_history_missing(std::string(relative ? "%-" : "%")
			+ (relative && !idx ? "" : std::to_string(idx)));
	return pos;
}

/** @internal @copydoc repl_evaluator::out_history_missing @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::out_history_missing(const std::string& ref) const {
	if (H.empty()) out << "history is empty\n";
	else out << "history location " << TC_OUTPUT << ref << TC.CLEAR()
		<< " does not exist\n";
	print_error(code::invalid_argument, "History location does not exist");
}

/** @internal @copydoc repl_evaluator::history_read_now @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
repl_evaluator<BAs...>::history_ref repl_evaluator<BAs...>::history_read_now(
	const tt& n, bool silent) const
{
	const auto pos = history_retrieve(n, silent);
	if (!pos) return {};
	const auto& entry = entry_now(*pos);
	const htref& typed = entry.typed;
	auto read_as = [&](tref fm) {
		return history_ref(std::make_pair(tau::geth(fm), *pos)); };
	// An entry keeps its quantifiers as written (quantified_values_as_written).
	// A command that gives no text back reads the value of one off the stream
	// that keeps it, from the formula as typed, as a line is read: the entry
	// has its reads ahead moved back already, and with them the read that names
	// the value.
	if (typed && !keeps_quantifiers_as_written()
		&& !(ltl_finite_routing() && reads_as_written)
		&& tau::get(entry.value).find_top(is_quantifier_over_time<node>))
	{
		use_hooks_guard<node> hooks_off(false);
		const defer_past_forward_shift_scope defer;
		const start_reads_at_zero_scope as_a_line;
		auto line = shift_forward_references<node>(tau::get(tau::cli,
			tau::get(tau::cli_command, tau::get(tau::history_store_cmd,
				typed->get()))));
		if (!line.has_value()) {
			if (!silent) fail(line);
			return {};
		}
		return read_as(canonize_quantifier_ids<node>(
			tau::get(line.value())[0][0].first()));
	}
	if (!reads_as_written) return read_as(entry.value->get());
	if (ltl_finite_routing()) return read_as(typed
		? strip_weak_marks<node>(typed->get())
		: where_all_reads_exist<node>(entry.value->get(), true));
	// the entry holds the start of a formula that reads ahead, which says
	// nothing where each read is a variable
	if (!typed) return read_as(current_->for_solver(entry.value->get()));
	const defer_past_forward_shift_scope defer;
	auto now = shift_forward_references<node>(typed->get());
	if (!now.has_value()) {
		if (!silent) fail(now);
		return {};
	}
	print_warnings(now.report());
	return read_as(now.value());
}

/// @p fm without the marks of its divisions (division_operand). The lowering of a signed
/// operand wrote its sign and its magnitude around the mark. Without it they fold as those
/// of any operand do, and the printer knows the operator again. The quotient itself does
/// not fold: `6 / 0` is shown as typed.
template <NodeType node>
tref without_division_marks(tref fm) {
	using tau = tree<node>;
	if (!has_division<node>(fm)) return fm;
	auto operands = [](tref n) -> tref {
		if (!is_open_division<node>(n)) return n;
		const use_hooks_guard<node> folds(true);
		trefs ch = tau::get(n).get_children();
		for (tref& x : ch) x = unmark_division<node>(x);
		return tau::get(tau::get(n).value, ch);
	};
	{
		const use_hooks_guard<node> hooks_off(false);
		fm = post_order<node>(fm).apply_unique(operands);
	}
	const use_hooks_guard<node> folds(true);
	return unmark_division<node>(fm);
}

/// The whole text of @p fm, without definitions of the parts it repeats
/// (tree::to_str): it stands inside another line. A mark on a division
/// is no text and would keep the casts of its operands visible. In a stored
/// quotation an operator keeps its spelling when it could name a later rule.
template <NodeType node>
std::string text_in_place(tref fm, bool as_is = false) {
	std::stringstream ss;
	fm = without_division_marks<node>(fm);
	if (as_is) fm = with_functions_0_and_1_as_values<node>(fm);
	tree<node>::get(fm).print(ss, as_is);
	// a stream that finds no memory notes it and drops the rest
	if (!ss) throw std::bad_alloc();
	return ss.str();
}

/** @internal @copydoc repl_evaluator::history_text @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::string repl_evaluator<BAs...>::history_text(const history_entry& entry)
	const
{
	// The entry is shown to be read back: it prints the type that its text
	// needs to keep (print_read_back_types_scope). Only the printing does;
	// the work of the command keeps the untyped text as its sort keys.
	print_read_back_types_scope read_back;
	// A variable printed alone whose name is a command that takes no
	// argument (`q`, `v`, `h`, `reset`, ...) read back is that command:
	// in parentheses it is the variable again.
	static const std::set<std::string> bare_commands{ "q", "quit", "v",
		"version", "c", "clear", "h", "help", "r", "run", "stop",
		"memory", "reset", "get", "defs", "definitions", "hist",
		"history" };
	std::string text = text_in_place<node>(
		written_trace_guards<node>(entry.value->get(), entry.texts));
	return bare_commands.contains(text) ? "(" + text + ")" : text;
}

/** @internal @copydoc repl_evaluator::print_history @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_history(const size_t id,
	const std::string& text, bool print_relative_index) const
{
	out << TC_OUTPUT << "%" << id + 1 << TC.CLEAR();
	if (print_relative_index) {
		out << "/" << TC_OUTPUT;
		if (H.size() - id == 1) out << "%";
		else out << "%-" << H.size() - id - 1;
		out << TC.CLEAR();
	}
	out << ": " << text << "\n";
}

/** @internal @copydoc repl_evaluator::history_print_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::history_print_cmd(const tt& command) {
	auto n = command | tau::history;
	if (!n) return;
	// a location that does not exist is reported as an error
	if (auto pos = history_retrieve(n.value()))
		print_history(*pos, history_text(H[*pos]));
}

/** @internal @copydoc repl_evaluator::history_list_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::history_list_cmd() {
	// says what would be listed, as solve, run and the definitions print
	// without storing
	if (H.size() == 0) out << "history is empty: it holds the formulas and "
		"terms entered alone and the results printed as %<number>\n";
	else for (size_t i = 0; i < H.size(); i++)
		print_history(i, history_text(H[i]));
}

/** @internal @copydoc repl_evaluator::entry_of @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
typename repl_evaluator<BAs...>::history_entry
repl_evaluator<BAs...>::entry_of(const tt& command, tref result)
{
	auto& input = *current_;
	const tref value = result ? result : (command | tt::first | tt::ref);
	tref before = result ? before_normal_form(command, result) : nullptr;
	// An open fragment already has its original reads. A lowered operator
	// still needs the tree from before lowering.
	if (!result && input.before_shift && tau::get(value).is(tau::wff)) {
		const auto& c = tau::get(input.before_shift);
		if (c.child_is(tau::history_store_cmd) && c[0].child_is(tau::wff)
			&& (!open_time_fragment<node>(value) || (!ltl_finite_routing()
				&& tau::get(c[0].first()).find_top(pack_lowers<node>))))
			before = c[0].first();
	}
	arithmetic_modes held;
	note_modes<node>(value, held);
	const bool term = tau_term_of<node>(value);
	const bool semantic = (!result || term) && has_semantic_operator<node>(input.written);
	const bool specification = term && (semantic || std::ranges::any_of(
		input.entries, [&](size_t pos) { return H[pos].specification; }));
	const htref typed = before ? tau::geth(before) : htref{};
	// A stored expression and the result of an edit both keep their typed
	// operators. Only the value shown to the user has them lowered.
	const bool operations = input.operators
		&& tau::get(input.operators).find_top(history_operation<node>);
	tref source = operations ? tau::trim_right_sibling(input.operators) : nullptr;
	if (!result && !source) {
		const tref line = semantic ? input.written : input.with_texts;
		if (line && tau::get(line).child_is(tau::history_store_cmd))
			source = tau::get(line)[0].first();
	}
	return { { tau::geth(value), typed, source ? tau::geth(source) : typed, operations },
		{}, specification,
		held == arithmetic_modes{} ? std::optional(modes_in_force()) : std::nullopt,
		opt.charvar, std::move(input.calls), type_defs };
}

/** @internal @copydoc repl_evaluator::answer_of @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
typename repl_evaluator<BAs...>::history_answer
repl_evaluator<BAs...>::answer_of(const tt& command, tref result)
{
	auto now = entry_of(command, result);
	// Only a stored answer needs to keep the sources alive.
	auto refs = current_->references();
	size_t count = 1;
	for (size_t pos : refs) count += H[pos].texts.size();
	now.texts.reserve(count);
	now.texts.push_back(tau::geth(command.value()));
	for (size_t pos : refs) {
		const auto& from = H[pos].texts;
		now.texts.insert(now.texts.end(), from.begin(), from.end());
	}
	// Repeating an entry keeps its first source. The shifted value alone
	// cannot distinguish [t+1] and [t] from [t] and [t-1] at step zero.
	auto moved_from = [](const history_trees& entry) {
		const tref typed = entry.as_typed(), value = entry.value->get();
		// The numbered source already includes the original offsets.
		return !entry.operations && typed != value
			&& (max_forward_offset<node>(typed) > 0
				|| tau::get(typed).find_top(is_quantifier_over_time<node>))
			? typed : value;
	};
	// Quotations, semantic operators and calls in different positions can share a value.
	auto texts = [](const history_entry& entry) {
		tref line = entry.to_read->get();
		return entry.specification || entry.operations ? trefs{ line }
			: tau::get(line).select_all(is<node, tau::source>);
	};
	const bool same = !H.empty() && H.back().value == now.value
		&& H.back().specification == now.specification
		&& H.back().operations == now.operations
		&& (!H.back().to_read || !now.to_read || texts(H.back()) == texts(now))
		&& moved_from(H.back()) == moved_from(now);
	const bool fresh = command.is(tau::select_cmd) || !same;
	std::string text;
	if (opt.print_history_store) text = history_text(fresh ? now : H.back());
	return { std::move(now), fresh, std::move(text) };
}

/** @internal @copydoc repl_evaluator::history_store @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::history_store(history_answer answer) {
	if (answer.fresh) H.push_back(std::move(answer.entry));
	else H.back().modes = answer.entry.modes;
	if (opt.print_history_store)
		print_history(H.size() - 1, answer.text, false);
}

/** @internal @copydoc repl_evaluator::subst_arg @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::subst_arg(typename node::type nt, tref n) const
{
	const bool history = tau::get(n).is(tau::history);
	auto entry = history ? history_read_now(n) : history_ref{};
	if (history && !entry) return nullptr;
	tref held = entry ? entry->first->get() : n;
	if (entry && entry_now(entry->second).operations)
		held = entry_now(entry->second).to_read->get();
	if (tau::get(held).is(nt)) return held;
	print_error(code::invalid_argument, "Argument has a wrong type: `"
		+ truncate_for_message(tau::get(n).to_str()) + "` is "
		+ (tau::get(held).is(tau::bf) ? "a term"
			: tau::get(held).is(tau::wff) ? "a formula" : "neither")
		+ ", and a " + (nt == tau::bf ? "term" : "formula") + " is expected");
	return nullptr;
}

// An unannotated pattern may match a typed occurrence. Constants keep
// their types because their data indexes the pool of that algebra.
/** @internal @copydoc repl_evaluator::equal_modulo_types @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::equal_modulo_types(tref a, tref b) const {
	const auto& na = tau::get(a);
	const auto& nb = tau::get(b);
	auto key = [](const auto& n) {
		return n.is(tau::ba_constant) ? n.value
			: n.value.ba_retype(untyped_type_id<node>());
	};
	if (!(key(na) == key(nb))) return false;
	auto skip_types = [](tref c) {
		while (c && tau::get(c).is(tau::typed)) c = tau::get(c).right_sibling();
		return c;
	};
	tref x = na.has_child() ? skip_types(na.first()) : nullptr;
	tref y = nb.has_child() ? skip_types(nb.first()) : nullptr;
	while (x && y) {
		if (!equal_modulo_types(x, y)) return false;
		x = skip_types(tau::get(x).right_sibling());
		y = skip_types(tau::get(y).right_sibling());
	}
	return !x && !y;
}

/** @internal @copydoc repl_evaluator::get_any @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_any(tref arg, bool run) const {
	const tref value = get_applied(arg, run);
	return value ? shift_now(value) : nullptr;
}

/** @internal @copydoc repl_evaluator::get_spec_as_written @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_spec_as_written(tref arg,
	bool start_at_zero) const
{
	// A history entry that does not exist is refused once here: both
	// readings below would refuse it, each with the message.
	bool specification = false;
	if (tau::get(arg).is(tau::history)) {
		auto h = history_read_now(tt(arg));
		if (!h) return nullptr;
		specification = H[h.value().second].specification;
	}
	// The command's input in full, as written: a stream named with a
	// prefix Tau keeps for its own streams is refused, as `run` refuses it
	// in a spec file, in the main formula and in a definition given with
	// it, called or not, before simplification could fold it away. What
	// is returned is the main formula alone, the definitions applied.
	if (auto named = reserved_stream_refusal<node>(arg);
		!named.has_value())
	{
		fail(named);
		return nullptr;
	}
	// Definitions are matched on the folded specification: one whose
	// calls stay unapplied as written is read folded instead. A reading as
	// written that fails is read folded too, which refuses what it
	// refused, or folds it away, and prints its own messages.
	auto accept = [&](tref value) -> tref {
		if (!value || !start_at_zero || specification) return value;
		auto checked = command_formula<node>(value, current_->written);
		if (checked.has_error()) { fail(checked); return nullptr; }
		return value;
	};
	report as_written_failure;
	if (tref value = get_applied(arg, start_at_zero, &as_written_failure);
		value && !tau::get(value).find_top(is<node, tau::ref>))
	{
		print_warnings(as_written_failure);
		return accept(shift_now(value));
	}
	if (as_written_failure.has_error()) {
		// the benchmarks show the rejected reading, not its messages
		report rep;
		append_rejected_candidate(rep, "the reading as written failed, "
			"the folded reading decides", tau::get(arg).to_str(),
			std::move(as_written_failure));
		hide_rejected_candidates(rep, [](const std::string& m) {
			TAU_LOG_DEBUG << "The reading as written failed: " << m; });
		print_benchmarks(rep);
	}
	// The folded reading chooses the maps of its operators anew.
	if (auto* maps = second_order::choosing_operators<node>) maps->clear();
	return accept(get_any(arg, start_at_zero));
}

/** @internal @copydoc repl_evaluator::as_read_now @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::as_read_now(tref typed) const {
	if (!typed || ltl_finite_routing()
		|| tau::get(typed).find_top(is<node, tau::weak_mark>)) return typed;
	// the line that gave it was refused for any error of this
	auto lowered = pack_lower_readings<node>(typed);
	return lowered.has_value() ? lowered.value() : typed;
}

/** @internal @copydoc repl_evaluator::reads_relative @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::reads_relative(tref fm) const {
	if (!fm) return false;
	auto relative = [](tref n) {
		return tau::get(n).find_top_until([](tref x) {
			const auto& t = tau::get(x);
			return t.is(tau::shift) || t.is(tau::fwd_shift);
		}, is<node, tau::offsets>) != nullptr;
	};
	if (relative(fm)) return true;
	return std::ranges::any_of(definitions_read_by_calls<node>(fm),
		[&](const auto& d) { return relative(d.second); });
}

/** @internal @copydoc repl_evaluator::before_normal_form @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::before_normal_form(const tt& command,
	tref result) const
{
	if ((command | tt::nt) != tau::normalize_cmd || !current_->before_shift
		|| !tau::get(result).is(tau::wff)
		|| !(reads_relative(result) || reads_relative(command.value()))
		|| reads_relative(as_read_now(current_->before_shift))) return nullptr;
	tref fm = tau::get(current_->before_shift)[0].second();
	if (tau::get(fm).is(tau::spec))
		fm = tt(fm) | tau::main | tau::wff | tt::ref;
	return fm && tau::get(fm).is(tau::wff)
		&& tau::get(fm).find_top(is_quantifier_over_time<node>)
		&& !tau::get(fm).find_top(is<node, tau::ref>)
		&& !holds_tau_value<node>(fm) ? fm : nullptr;
}

/** @internal @copydoc repl_evaluator::shift_now @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::shift_now(tref fm) const {
	auto shifted = shift_forward_references<node>(fm);
	if (!shifted.has_value()) {
		fail(shifted);
		return nullptr;
	}
	return shifted.value();
}

/** @internal @copydoc repl_evaluator::register_session_defs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::register_session_defs() {
	if (rr_defs.empty()) return;
	for (const auto& def : rr_defs) def.state(false);
	// a tau constant that calls a definition is the same tree under the body
	// registered now
	tau::clear_caches();
}

// The definitions of the session, @p stored, that the command
// @p fm, a formula, a term or a specification, is read with.
// - None that gives way to one of the command's own (nearer_heads): both kept
//   would be two cases of one recurrence, refused when their types differ.
// - None that the command does not call, directly, through another
//   definition or in a constant of type tau: the types of all that are joined
//   are checked together, so one that no longer fits a definition it calls
//   (`g(z:bv[2]) := h(z)`, once h is defined again over sbf) would refuse every
//   later command, those that call neither included.
// Where not every call is known, all are given but the ones of the first kind.
template <NodeType node>
std::vector<size_t> definitions_read_with(const auto& stored, tref root,
	const trefs& local) {
	using tau = tree<node>;
	if (stored.empty()) return {};
	const nearer_heads<node> own(local);
	std::vector<size_t> positions;
	call_definitions<node> defs;
	positions.reserve(stored.size());
	defs.reserve(stored.size());
	bool all = true;
	size_t next = 0;
	for (const auto& stated : stored) {
		const size_t position = next++;
		const auto& d = tau::get(stated->get());
		if (own.replaces(d.first())) continue;
		positions.push_back(position);
		const tref ref = unwrap_to_ref<node>(d.first());
		if (!ref) all = false;
		defs.emplace_back(ref, d.second());
	}
	if (!root || !all) return positions;
	auto calls_of = [&all](tref n) { return calls_at_any_depth<node>(n, all); };
	auto called = definitions_reached<node>(calls_of(root), defs, calls_of, local);
	if (!all) return positions;
	std::ranges::sort(called);
	for (size_t& i : called) i = positions[i];
	return called;
}

// A predicate on numbers has ordinary call syntax too, but the tree
// already holds its operation when no definition was in reach.
inline bool call_read_as_operation(std::string_view name, size_t arguments) {
	return needs_definition_first(name)
		|| float_core::find_operation(name, arguments);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<htrefs> repl_evaluator<BAs...>::definitions_for(tref text) const {
	result<htrefs> r;
	htrefs read;
	if (rr_defs.empty()) return r.with_value(std::move(read));
	const tref root = text && tau::get(text).is(tau::start)
		&& tau::get(text).child_is(tau::spec) ? tau::get(text).first() : text;
	const trefs local = stated_heads<node>(root);
	const auto defs = rr_defs | std::views::transform(&typed_definition::session_def);
	const auto called = definitions_read_with<node>(defs, root, local);
	if (called.empty()) return r.with_value(std::move(read));
	definition_names names_here;
	for (tref h : local) {
		const auto sig = get_rr_sig<node>(h);
		const auto& name = dict(sig.name);
		if (call_read_as_operation(name, sig.arg_arity))
			names_here.emplace(name, sig.arg_arity);
	}
	htrefs heads;
	read.reserve(called.size());
	for (size_t i : called) {
		const auto& stored = rr_defs[i];
		if (stored.incompatible_trace())
			return r.with_error(code::unsupported_operation,
				std::string("a constant of type tau was read under `ltl-semantics ")
				+ (stored.finite ? "finite" : "infinite") + "`. Please type the line again",
				{{label::value, truncate_for_message(tau::get(stored.typed).to_str())}});
		// Ordinary calls still have their names. Only a call that the
		// grammar read as an operation needs the text again.
		if (!std::ranges::any_of(names_here, [&](const auto& name) {
			return stored.calls.contains(name); })) {
			read.push_back(stored.session_def());
			continue;
		}
		if (heads.empty()) {
			for (tref h : local) heads.push_back(tau::geth(h));
			for (size_t j : called) heads.push_back(
				tau::geth(tau::get(rr_defs[j].session_def()->get()).first()));
		}
		tref before = nullptr;
		// A quotation can call a local head whose body joins it only in the enclosing text.
		const text_around_scope around(root);
		TAU_TRY(tref def, read_definition(i, heads, before));
		if (!def) return r.with_error(code::parse_error,
			"the stored definition could not be read with the local definitions");
		read.push_back(tau::geth(ltl_finite_routing() && before ? before : def));
	}
	return r.with_value(std::move(read));
}

/** @internal @copydoc repl_evaluator::add_session_defs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::add_session_defs(tau_spec<node>& spec,
	tref main, report* failure) const
{
	// definitions_for selects by signature, so check against all heads first.
	auto checked = check_call_arities<node>(main);
	if (checked.has_error()) {
		if (failure) failure->append(std::move(checked).report());
		else fail(checked);
		return false;
	}
	// type_defs go first: tau_spec::add records each in the spec's own
	// session type defs. An io/rr def's ADT annotations were already
	// resolved when make_cli() parsed its declaration with the session's
	// type_defs.
	for (const htref& hd : type_defs) spec.add(hd->get());
	auto called = definitions_for(main);
	const bool ok = called.has_value();
	if (ok) spec.add_session_relations(called.value());
	if (!std::ranges::empty(called.report().nodes())) {
		if (failure) failure->append(std::move(called).report());
		else if (ok) print_warnings(called.report());
		else fail(called);
	}
	if (!ok) return false;
	// After the session's relations: tau_spec::get keeps the later of two
	// definitions of a head, and the command's own is the nearer one.
	spec.add(main);
	// The original tuple declaration stays in io_defs for display. Its
	// members are registered already. Typing its root again without the
	// tuple registry would introduce a second stream.
	const auto& tuples = definitions<node>::instance().get_io_context()->adt_streams;
	for (const htref& hd : io_defs) {
		const auto id = declaration_id(hd->get());
		if (!id || !tuples.contains(id)) spec.add(hd->get());
	}
	return true;
}

/** @internal @copydoc repl_evaluator::get_applied @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_applied(tref arg, bool run,
	report* failure) const
{
	TAU_LOG_TRACE << "get_type_and_arg/n: " << TAU_LOG_FM(arg);
	if (tau::get(arg).is(tau::history)) {
		auto entry = history_read_now(tt(arg));
		if (!entry) return nullptr;
		arg = entry->first->get();
	}
	TAU_LOG_TRACE << "get_applied/arg: " << TAU_LOG_FM(arg);
	tau_spec<node> spec;
	if (failure || has_division<node>(arg)) spec.keep_as_written();
	if (!add_session_defs(spec, arg, failure)) return nullptr;
	auto& defs = definitions<node>::instance();
	auto maybe_nso_rr = spec.get_nso_rr();
	if (!maybe_nso_rr.has_value()) {
		if (failure) failure->append(std::move(maybe_nso_rr).report());
		else fail(maybe_nso_rr);
		return nullptr;
	}
	tref main = maybe_nso_rr.value().main->get();
	if (!main) {
		TAU_LOG_DEBUG << "The spec has no main formula";
		return nullptr;
	}
	// add defs to global definitions; the definitions read as written
	// are the same ones, left unfolded:
	if (!failure) for (rewriter::rule& r : maybe_nso_rr.value().rec_relations) {
		defs.add(r.first, r.second);
		TAU_LOG_DEBUG << "Definition added to the global definitions: "
			<< TAU_LOG_RULE(r);
	}
	maybe_nso_rr.value().as_typed = true; // session_def
	auto applied_r = run ? nso_rr_apply_to_run(maybe_nso_rr.value())
		: nso_rr_apply(maybe_nso_rr.value());
	if (!applied_r.has_value()) {
		if (failure) failure->append(std::move(applied_r).report());
		else fail(applied_r);
		return nullptr;
	}
	const tref applied = applied_r.value();
	// The warnings of reading and applying the definitions reach the user
	// as those of any command do; a caller that collects failures (it
	// tries alternatives) prints those of applying them when it takes the
	// result.
	if (failure) failure->append(std::move(applied_r).report());
	else {
		print_warnings(maybe_nso_rr.report());
		print_warnings(applied_r.report());
	}
	TAU_LOG_TRACE << "get_applied/applied: " << TAU_LOG_FM(applied);
	return applied;
}

/** @internal @copydoc repl_evaluator::report_result @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
template <typename T>
bool repl_evaluator<BAs...>::report_result(const result<T>& res) const {
	print_benchmarks(res.report());
	if (!res.has_value()) { fail(res); return false; }
	print_warnings(res.report());
	return true;
}

/** @internal @copydoc repl_evaluator::print_benchmarks(const report&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_benchmarks(const report& rep) const {
	if (!opt.print_benchmarks) return;
	prepare_for_print(rep);
	out.flush();
	rep.print(err);
}

/** @internal @copydoc repl_evaluator::print_warnings @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_warnings(const report& rep) const {
	prepare_for_print(rep);
	// stdout is block-buffered when piped and stderr is not: what the step
	// wrote reaches the stream before its diagnostics do
	out.flush();
	rep.print_pending(idni::diagnostics::sinks{
		.error = {}, .warning = &err, .info = {} });
}

/** @internal @copydoc repl_evaluator::unwrap_term @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::unwrap_term(tref value) {
	// A function call parsed as a formula must not acquire an always.
	if (tau::get(value).is(tau::wff))
		if (tref term = tt(value) | tau::wff_ref | tau::bf | tt::ref; term)
			return term;
	return value;
}

// A selection keeps its binder number for a put-back. Renumbering a
// logical binder can capture a free number anywhere else in the result.
template <NodeType node>
std::optional<int_t> selection_at_risk(tref in,
	const std::vector<std::pair<tref, tref>>& pairs)
{
	auto quantified = [](tref x) {
		return tree<node>::get(x).find_top(is_quantifier<node>) != nullptr; };
	if (!quantified(in) && std::ranges::none_of(pairs,
		[&](const auto& pair) { return quantified(pair.second); }))
		return std::nullopt;
	auto free_numbers = [](tref expr) {
		std::set<int_t> numbers;
		for (tref v : get_free_vars<node>(expr))
			if (auto k = bound_var_id(get_var_name<node>(v))) numbers.insert(*k);
		return numbers;
	};
	// One occurrence may match and another remain free in the input.
	if (auto free = free_numbers(in); !free.empty()) return *free.begin();
	for (const auto& [pattern, replacement] : pairs) {
		const auto keep = free_numbers(pattern);
		for (int_t k : free_numbers(replacement))
			if (!keep.contains(k)) return k;
	}
	return std::nullopt;
}

// The key of a subexpression is its value. Compute it from its children,
// never by following a path through the lowered formula: abs, for
// example, writes its argument in more than one place.
template <NodeType node>
subtree_map<node, tref> operator_values(tref text, bool typed = true) {
	using tau = tree<node>;
	subtree_map<node, tref> values;
	const use_hooks_guard<node> hooks(typed);
	auto value = [&](tref x) {
		const auto& t = tau::get(x);
		const bool operand = (t.is(tau::bf) || t.is(tau::wff)) && t.has_child();
		tref v = nullptr;
		if (typed && operand && (history_operation<node>(t.first()) || pack_lowers<node>(t.first()))) {
			const use_hooks_guard<node> off(false);
			v = rebuild_children<node>(x, values);
			if (t.is(tau::bf) && !t.get_ba_type()) {
				// Widening takes place during inference itself.
				auto& defs = definitions<node>::instance();
				report diagnostics;
				if (tref inferred = infer_ba_types<node>(v, defs.get_global_scope(),
					defs.get_definition_heads(), { .diagnostics = &diagnostics }).first)
					v = inferred;
			} else if (auto lowered = pack_lower_readings<node>(v); lowered.has_value())
				v = lowered.value();
			{
				const use_hooks_guard<node> on(true);
				v = tau::reget(v);
			}
		} else if (history_operation<node>(x)) {
			const use_hooks_guard<node> off(false);
			v = linked_operation<node>(rebuild_children<node>(x, values));
		} else v = rebuild_children<node>(x, values);
		if (!tau::subtree_equals(v, x)) values.emplace(x, v);
		return true;
	};
	post_order<node>(text).search_unique(value);
	return values;
}

// A bracket needs the same two readings of its input, its patterns and
// its replacements. Match a saved operation as written, infer its value.
// A cast can need its spelling even when linking leaves its tree unchanged.
template <NodeType node>
struct substitution_terms {
	using tau = tree<node>;
	bool numeric;
	struct reading { tref written, value; bool operations; };

	bool keeps_operations(tref x) const {
		return numeric && tau::get(x).find_top(history_operation<node>);
	}

	reading linked(tref x) const {
		return keeps_operations(x) ? reading{ x, with_linked_operations<node>(x), true }
			: reading{ x, x, false };
	}

	static bool annotated(tref c) {
		const auto& t = tau::get(c);
		return t.is(tau::typed) || t.get_ba_type() != untyped_type_id<node>();
	}

	// In an unannotated replacement the occurrence may be the only
	// source of a type, as in inst x:bv[2] [x / 1].
	tref typed_as(tref with, tref occ) const {
		if (!tau::get(with).is(tau::bf) || !tau::get(occ).is(tau::bf)
			|| tau::get(occ).get_ba_type() == untyped_type_id<node>()
			|| tau::get(with).find_top([](tref x) {
				return annotated(x) || is<node, tau::fwd_shift>(x); })
			|| tau::get(occ).find_top(is<node, tau::fwd_shift>))
			return with;
		const use_hooks_guard<node> hooks_off(false);
		const auto by = linked(with);
		const tref eq = tau::build_bf_eq(by.value, linked(occ).value);
		if (by.operations) {
			auto& defs = definitions<node>::instance();
			report diagnostics;
			const tref typed = infer_ba_types_unlowered<node>(eq, defs.get_global_scope(),
				defs.get_definition_heads(), { .diagnostics = &diagnostics }).first;
			if (!typed || !tau::get(typed).child_is(tau::bf_eq)) return with;
			return history_syntax<node>(by.value, tau::get(typed)[0].first());
		}
		auto typed = api<node>::simplify_as_written(eq);
		if (!typed.has_value() || !typed.value()) return with;
		const auto& e = tau::get(typed.value());
		return e.is(tau::wff) && e.child_is(tau::bf_eq) ? e[0].first() : with;
	}
};

/** @internal @copydoc repl_evaluator::subst_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::subst_cmd(const tt& n) {
	// Each bracket works on the previous result. Its pairs act simultaneously.
	const auto& t = current_->operators ? tau::get(current_->operators) : n.value_tree();
	const substitution_terms<node> terms{ current_->operators
		|| std::ranges::any_of(current_->entries,
			[&](size_t pos) { return entry_now(pos).operations; }) };
	current_->operators = nullptr;
	const size_t sz = t.children_size();
	DBG(assert(sz >= 3);)

	// A trace change can shift a history entry, but cannot turn a term
	// into a formula. Choose its kind before reading it under that trace.
	auto term = [](tref value) { return value && tau::get(value).is(tau::bf); };
	const tref arg = t.second(), written = written_arg(arg);
	tref in;
	// Apply even a wrapped call from history before matching against it.
	if (written && unwrap_to_ref<node>(written)) {
		if (!(in = get_any(arg))) return nullptr;
		in = unwrap_term(in);
		if (!term(in) && !tau::get(in).is(tau::wff)) return invalid_argument();
	} else if (!(in = subst_arg(term(written) ? tau::bf : tau::wff, arg)))
		return nullptr;
	const bool bf_in = term(in);
	// Stream direction participates in matching, including against history.
	auto stamp = [](tref x) {
		return x ? resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), x) : x;
	};
	// A formula the command line left as written is shifted now.
	{
		const bool saved = terms.keeps_operations(in);
		const scoped_value defer{ reads_untyped, reads_untyped || saved };
		const use_hooks_guard<node> hooks(tau::use_hooks && !saved);
		if (!(in = stamp(shift_now(in)))) return nullptr;
	}
	// History results went through the hooks, which propagate a child's
	// type to e.g. its quantifier. Rebuild both sides of a match likewise.
	auto for_match = [&](const result<tref>& inferred, tref raw) {
		return stamp(inferred.has_value() ? tau::reget(inferred.value()) : raw);
	};
	auto named = [](const tau& v) {
		return v.is(tau::variable) && v.child_is(tau::var_name);
	};
	auto bound_names = [&](tref expr, auto binder) {
		std::set<uint64_t> names;
		for (tref b : tau::get(expr).select_all(binder)) {
			const auto& v = tau::get(b)[0];
			if (named(v)) names.insert(v[0].data());
		}
		return names;
	};
	auto simple = [&](const tau& v) { return named(v) && v.children_size() == 1; };
	using reading = typename substitution_terms<node>::reading;
	reading source{};
	auto step = [&](const reading& input, tref in, bool in_typed, size_t g) -> tref {
		const trefs pairs = t[g].get_children();
		DBG(assert(pairs.size() >= 2 && pairs.size() % 2 == 0);)
		// structurally keyed so a re-parsed duplicate pattern is caught
		subtree_map<node, tref> changes;
		std::vector<std::pair<tref, tref>> resolved;
		resolved.reserve(pairs.size() / 2);
		for (size_t i = 0; i + 1 < pairs.size(); i += 2) {
			const auto kind = bf_in || term(written_arg(pairs[i])) ? tau::bf : tau::wff;
			tref thiz = subst_arg(kind, pairs[i]);
			if (!bf_in && kind == tau::bf && !thiz) return nullptr;
			tref with = subst_arg(kind, pairs[i + 1]);
			if (!thiz || !with) return nullptr;
			thiz = stamp(thiz), with = stamp(with);
			resolved.emplace_back(thiz, with);
		}
		if (auto k = selection_at_risk<node>(in, resolved)) {
			print_error(code::unsupported_operation,
				"this substitution puts a variable that select took "
				"out of its binder (printed b" + std::to_string(*k)
				+ " in its selection) where a binder could capture "
				"it; put the selection back where it came from with "
				"subst %1 [%2 / %], or write the expression with a "
				"variable of your own");
			return nullptr;
		}
		// All four binders shadow a name. Only fall and fex can keep
		// its spelling. Ask once before inference which names are bound
		// there and nowhere free, so a pattern cannot replace the binder.
		auto bound_only = bound_names(input.written, is_functional_quantifier<node>);
		const bool named_binder = !bound_only.empty();
		if (named_binder)
			for (auto name : replacement_names<node>(input.written))
				bound_only.erase(name);
		// Keep free names of replacements free under fall and fex. A
		// pattern matching a whole binder needs its original name.
		if (in == input.written ? named_binder
			: tau::get(in).find_top(is_functional_quantifier<node>) != nullptr) {
			std::set<uint64_t> avoid;
			for (const auto& pair : resolved)
				avoid.merge(replacement_names<node>(pair.second));
			for (const auto& pair : resolved)
				for (auto name : bound_names(pair.first,
					is_logical_or_functional_quant<node>)) avoid.erase(name);
			in = avoid_functional_capture<node>(in, avoid,
				[](const tau&, uint64_t) { return true; });
		}
		auto reject = [&](code c, tref v, std::string_view message) {
			print_error(c, message,
				{{label::value, truncate_for_message(tau::get(v).to_str())}});
			return false;
		};
		// Every match, including a flattened member, gets the type of
		// its own occurrence. Variables match without their bf wrapper.
		auto add_change = [&](tref key, tref by, bool stripped) {
			tref val = by;
			if (in_typed) val = terms.typed_as(by, stripped ? tau::get(tau::bf, key) : key);
			if (stripped) val = tau::trim(val);
			// Check exact arithmetic before folding can hide a type
			// mismatch.
			if (opt.overflow_off) {
				const size_t kt = find_ba_type<node>(key), vt = find_ba_type<node>(val);
				if (kt && vt && kt != vt && !is_untyped<node>(kt)
					&& !is_untyped<node>(vt)) {
					auto u = unify<node>(kt, vt);
					if (!u.has_value() || u.value() != kt) {
						if (!u.has_value()) note_pending_failure(std::move(u));
						return reject(code::type_error, val,
							"Substitution rejected: the result is not well-typed: "
							"the replacement's type differs from the type of what it replaces");
					}
				}
			}
			return changes.emplace(key, val).second || reject(code::invalid_argument,
				key, t.is(tau::inst_cmd)
					? "instantiate gives a variable two values; give each variable one value"
					: "Duplicate match pattern in substitution");
		};
		const bool operators = in == input.written ? input.operations : terms.keeps_operations(in);
		std::optional<subtree_map<node, tref>> values;
		for (auto [thiz, with] : resolved) {
			// Match raw against raw or typed against typed. Inferring
			// the replacement here would stamp the default type on it
			// before the matched context can give it another one.
			tref raw = thiz;
			if (in_typed) thiz = for_match(tau_api::infer(terms.linked(thiz).value), thiz);
			// strip bf of variables so we match also quantifiers
			const bool stripped = is<node, tau::bf>(thiz)
				&& is_child<node, tau::variable>(thiz);
			if (stripped) thiz = tau::trim(thiz), raw = tau::trim(raw);
			const auto& pat = tau::get(raw);
			if (named(pat) && bound_only.contains(pat[0].data())) {
				reject(code::invalid_argument, raw, "Substitution refused: the variable "
					"is bound in the input, and a bound variable cannot be replaced");
				return nullptr;
			}
			// Prefer the inferred match. Only a wholly unannotated
			// pattern may fall back to matching with types erased.
			trefs occs;
			if (!operators || stripped) {
				if (contains<node>(in, thiz)) occs.push_back(thiz);
			} else {
				if (!in_typed) thiz = terms.linked(thiz).value;
				if (!values) values = operator_values<node>(in, in_typed);
				occs = tau::get(in).select_top([&](tref x) {
					return tau::subtree_equals(get_cached<node>(x, *values), thiz); });
			}
			if (occs.empty() && !pat.find_top(terms.annotated))
				occs = tau::get(in).select_top([&](tref el) {
					return equal_modulo_types(el, raw); });
			// A stored tuple may have only its flattened members left.
			// select_top visits each distinct subtree once.
			tref rename = nullptr;
			if (occs.empty() && stripped && simple(pat)) {
				const std::string prefix = pat[0].get_string() + ".";
				occs = tau::get(in).select_top([&](tref el) {
					const auto& e = tau::get(el);
					return named(e) && e[0].get_string().starts_with(prefix);
				});
				const auto& w = tau::get(tau::trim(with));
				if (simple(w)) rename = w.first();
				else if (!occs.empty() && !w.is(tau::bf_f) && !w.is(tau::bf_t)) {
					reject(code::invalid_argument, raw, "a tuple is replaced member by "
						"member: replace it by 0, 1 or a variable of its type");
					return nullptr;
				}
			}
			for (tref occ : occs) {
				tref by = with;
				if (rename) {
					std::string name = tau::get(rename).get_string();
					name.append(tau::get(occ)[0].get_string(), pat[0].get_string().size());
					by = tau::get(tau::bf, tau::get(tau::variable, tau::build_var_name(name)));
				}
				if (!add_change(occ, by, stripped)) return nullptr;
			}
			if (!occs.empty()) continue;
			const std::string pattern = tau::get(thiz).to_str();
			print_warning("Substitution pattern did not match anything in the input",
				{{label::value, truncate_for_message(pattern)}});
			if (binds_name(current_->text, pattern))
				print_warning("hint: a quantifier binds `" + pattern
					+ "`, and only a free variable is replaced");
		}
		// subst_arg checked the kinds and stamp resolved the stream
		// directions. Take the result of the tree substitution before
		// the API's type_then_fold turns a call into its value.
		auto r_res = with_budget<node>([&]() -> result<tref> {
			use_hooks_guard<node> hooks_off(false);
			result<tref> r;
			tref replaced = tau::get(in).substitute(changes);
			if (!replaced) return r.with_error(code::internal_error, "Substitution failed");
			if (std::ranges::any_of(changes, [](const auto& pair) {
				return tau::get(pair.second).find_top(is_logical_or_functional_quant<node>)
					!= nullptr; })) replaced = canonize_quantifier_ids<node>(replaced);
			source = terms.linked(replaced);
			if (ltl_finite_routing()) {
				TAU_TRY_VOID(refuse_orders_over_bits<node>(source.value));
			}
			r = source.value;
			type_then_fold<node>(r);
			return r;
		});
		tref r = expression_result(r_res);
		if (!r) return r;
		auto inferred_r = tau_api::infer(r);
		if (!inferred_r.has_value()) {
			// A later group can supply a missing type. Only a previously
			// typed input makes this failure a substitution error.
			if (!in_typed) return r;
			fail(inferred_r);
			reject(code::type_error, r, "Substitution rejected: the result is not well-typed");
			return nullptr;
		}
		r = inferred_r.value();
		return r ? tau::reget(r) : r;
	};
	// Groups compose in order. Only when the input inferred can a
	// failure to infer the result be attributed to this substitution.
	for (size_t g = 2; g < sz; ++g) {
		const auto input = source.operations ? source : terms.linked(in);
		auto inferred = tau_api::infer(input.value);
		const bool typed = inferred.has_value() && inferred.value();
		const tref match = typed && !input.operations
			? for_match(inferred, input.written) : input.written;
		in = step(input, match, typed, g);
		if (!in) {
			if (!typed) fail(inferred);
			return nullptr;
		}
		// A successful fallback demotes the rejected reading to a warning.
		if (!typed) {
			report rep;
			append_rejected_candidate(rep, "the input could not be "
				"type-inferred and was substituted as parsed",
				tau::get(input.written).to_str(), std::move(inferred).report());
			print_benchmarks(rep), print_warnings(rep);
		}
	}
	// a substitution must not put a constant where a variable is bound
	if (auto [c, where] = bound_uconst<node>(in); c) {
		print_error(code::type_error, bound_uconst_message<node>(c, where));
		return nullptr;
	}
	current_->operators = source.operations ? source.written : nullptr;
	return in;
}

/** @internal @copydoc repl_evaluator::inst_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::inst_cmd(const tt& n) {
	// An instantiation is a substitution whose patterns must be variables.
	const auto& t = n.value_tree();
	for (size_t g = 2; g < t.children_size(); ++g) {
		const trefs pairs = tau::get(t.child(g)).get_children();
		for (size_t i = 0; i + 1 < pairs.size(); i += 2)
			if (!tau::get(pairs[i])[0].is(tau::variable)) {
				print_error(code::invalid_argument, "Invalid argument: "
					"inst replaces a variable, and `"
					+ truncate_for_message(tau::get(pairs[i]).to_str())
					+ "` is none. Use subst to replace it.");
				return nullptr;
			}
			// a constant is not a variable to instantiate
			else if (tau::get(pairs[i])[0].child_is(tau::uconst_name)) {
				print_error(code::invalid_argument, "inst replaces a "
					"variable; " + tau::get(tau::get(tau::variable,
					tau::get(pairs[i])[0].first())).to_str()
					+ " is a constant. "
					"Use subst to replace a constant.");
				return nullptr;
			}
	}
	return subst_cmd(n);
}

/** @internal @copydoc repl_evaluator::subformulas @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
trefs repl_evaluator<BAs...>::subformulas(tref fm) const {
	trefs found;
	std::unordered_set<tref> seen;
	auto collect = [&found, &seen](tref n) {
		const auto& t = tau::get(n);
		if (!t.is(tau::wff) && !t.is(tau::bf)) return true;
		// without its right sibling, an equal subtree is the same tref
		tref sub = tau::trim_right_sibling(n);
		if (seen.insert(sub).second) found.push_back(sub);
		return true;
	};
	pre_order<node>(fm).visit_unique(collect);
	return found;
}

/** @internal @copydoc repl_evaluator::subformulas_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::subformulas_cmd(const tt& n) {
	tref value = get_any(n[1].get());
	if (!value) return;
	size_t i = 0;
	const trefs subs = subformulas(value);
	// each subformula is printed to be read back on its own, with the type
	// its text needs (print_history)
	print_read_back_types_scope read_back;
	for (tref sub : subs)
		tau_api::print(out << TC_OUTPUT << ++i << TC.CLEAR() << ": ", sub)
			<< "\n";
}

/** @internal @copydoc repl_evaluator::select_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::select_cmd(const tt& n) {
	const uint64_t pos = (n | tau::num).value_tree().get_num();
	tref value = get_any(n[2].get());
	if (!value) return nullptr;
	const trefs subs = subformulas(value);
	if (pos == 0 || pos > subs.size()) {
		// the full-width value is compared; the attr takes a size_t
		const size_t shown = static_cast<size_t>(std::min<uint64_t>(
			pos, std::numeric_limits<size_t>::max()));
		print_error(code::invalid_argument, "Subformula does not exist",
			{{label::actual, shown}, {label::limit, subs.size()}});
		return nullptr;
	}
	const tref selected = subs[static_cast<size_t>(pos) - 1];
	// Number by value as in subformulas. Take the first typed expression
	// with that value. A generated part can also be selected on its own.
	if (tref source = current_->operators; source && pos != 1) {
		const auto values = operator_values<node>(source);
		auto same = [&](tref x) {
			return tau::subtree_equals(get_cached<node>(x, values), selected);
		};
		tref part = tau::get(source).find_top(same);
		current_->operators = part ? tau::trim_right_sibling(part) : nullptr;
	}
	return selected;
}

/** @internal @copydoc repl_evaluator::reset_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::reset_cmd() {
	// The run goes first: its interpreter holds raw trefs the sweep in
	// api::reset cannot see.
	const bool was_running = (bool)running;
	finish_running();
	H.clear();
	rr_defs.clear();
	rr_def_places = {};
	io_defs.clear();
	type_defs.clear();
	names = {};
	earlier_stream_types_.clear();
	told_stream_types_.clear();
	opt.overflow_off = !overflow_on_by_default;
	arith_overflow_off = opt.overflow_off;
	opt.rounding = float_core::rounding::even;
	rounding_mode = opt.rounding;
	const size_t freed = api<node>::reset();
	out << "Session reset: " << (was_running ? "run stopped, " : "")
		<< "history, definitions, IO streams and caches cleared, "
		<< freed << " tree nodes freed (live: "
		<< api<node>::tref_count() << ").\n";
}

/** @internal @copydoc repl_evaluator::whatis_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::whatis_cmd(const tt& n) {
	tref arg = n[1].get();
	// the formula is stored as it was given, for a later command to shift
	// (also when its calls are expanded, nso_rr_apply)
	defer_past_forward_shift_scope defer;
	tref value = get_applied(arg);
	if (!value) return nullptr;
	const auto type = tau::get(value).get_type();
	const std::string& node_type = tau::get(value).get_type_name();
	out << "node type: " << node_type;
	if (type == tau::bf || type == tau::wff) {
		size_t ba_type = tau::get(value).get_ba_type();
		if (ba_type) {
			auto nm = ba_types<node>::name(ba_type);
			if (nm.has_value())
				out << "  BA type: " << nm.value();
			else if (nm.has_error()) {
				// end the partial "node type: ..." line before the report.
				out << "\n";
				nm.report().print(err);
			}
		}
	}
	out << "\n";
	return value;
}

/** @internal @copydoc repl_evaluator::run_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::run_cmd(const tt& n) {
	TAU_LOG_TRACE << "run_cmd/n: " << TAU_LOG_FM(n.value());
	const no_mealy_view moves_only;

	// run [N steps] [<fm>]: new or continued session, bounded or natural.
	auto num_t = n | tau::num;
	const bool bounded = (bool) num_t;
	const size_t steps = bounded ? (size_t)(num_t | tt::num) : 0;

	// Formula is the 3rd child when a count was given, else the 2nd.
	tref value = nullptr;
	// the specification is a history reference, not a formula
	bool by_reference = false;
	// a refused specification replaces no session
	auto refused = [this] {
		if (running) print_warning("the run before this one is still there: "
			"`run` and `run N steps` go on with it, `stop` discards it");
	};
	tau_spec<node> spec;
	second_order::chosen_hemis maps;
	auto fc = bounded ? (n | tt::third) : (n | tt::second);
	if (fc) {
		// The preparation (type inference, the expansion of the
		// definitions, the checks) is no api call, and a run is not one
		// command under the limits (see eval_cmd): it is a command of
		// its own, like the setup and each step after it, or a set
		// time or memory limit would not stop an expensive expansion
		// here, though it stops the same expansion under `sat`.
		auto prepared = limited_step<node>([&]() -> result<bool> {
			result<bool> r;
			const tref arg = fc | tt::ref;
			const auto bounds = readings_of(arg, false, &r);
			if (!bounds) {
				if (r.has_error()) return r;
				return r.with_value(false);
			}
			{
				// Applying the definitions chooses the operators' maps.
				const scoped_value<second_order::chosen_hemis*> capture{
					second_order::choosing_operators<node>, &maps };
				value = get_spec_as_written(bounds->weak, true);
			}
			by_reference = tau::get(arg).is(tau::history);
			if (!value) return r.with_value(false);
			TAU_LOG_DEBUG << "Spec to run: " << TAU_LOG_FM(value);
			// The tau_spec path resolves the io_vars of LTL and safety
			// formulas.
			if (!add_session_defs(spec, value)) return r.with_value(false);
			// The command's own declarations have already been flattened
			// out of value. They shadow the session for this run alone.
			if (current_->written) for (tref td : tau::get(current_->written)
				.select_all(is<node, tau::type_def>)) spec.add(td);
			return r.with_value(true);
		});
		// a limit reached during the preparation is its answer
		if (!prepared.has_value()) { fail(prepared); return refused(); }
		if (!prepared.value()) return refused();
	}

	if (value) {
		report setup_rep;
		result<interpreter<node>> gi;
		{
			auto s = setup_rep.open("setup");
			// Folding can reorder constants. Consult the original texts
			// of the references before this command and its expansion.
			trefs texts;
			for (size_t pos : current_->references())
				for (const auto& text : H[pos].texts) texts.push_back(text->get());
			texts.push_back(n.value());
			if (!by_reference) texts.push_back(value);
			constant_choice_text_scope<node> choice_text(
				std::move(texts), true);
			gi = interpreter_from_spec<node>(spec, {}, true, nullptr,
				std::move(maps));
		}
		if (!gi.has_value()) {
			// With the benchmarks on, the setup timing prints alongside
			// the failure it led to.
			gi.append(std::move(setup_rep));
			fail(gi);
			return refused();
		}

		// Shown before the run starts: the setup report itself prints
		// only with the benchmarks, once the run ends.
		out.flush();
		gi.report().print(idni::diagnostics::sinks{
			.error = {}, .warning = &err, .info = {} });
		setup_rep.append(std::move(gi.report()));
		// A new formula replaces any stored session.
		running = std::make_unique<run_session>(std::move(gi).value());
		running->rep.append(std::move(setup_rep));
		running->steps_done   = 0;
		if (bounded) running->steps_to_run = steps;
		continue_running();
		return;
	}

	// No formula: continue the stored session (error if none).
	if (!running) {
		print_error(code::runtime_error,
			"no run to continue; start one with "
			"`run <formula>` (optionally `run N steps <formula>`)");
		return;
	}
		// `run N steps` runs N more steps; bare `run` continues naturally.
	running->steps_to_run = bounded
		? std::make_optional(running->steps_done + steps) : std::nullopt;
	continue_running();
}

/** @internal @copydoc repl_evaluator::stop_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::stop_cmd() {
	if (!running) { out << "no run in progress\n"; return; }
	finish_running();
	out << "run stopped\n";
}

/** @internal @copydoc repl_evaluator::ltl_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::ltl_cmd(tref value) {
	// Refuse before printing a trace of a program that cannot run.
	if (auto accepted = tau_api::run_accepts(value, true);
		!accepted.has_value())
	{
		fail(accepted);
		return;
	}

	auto program = robust_program<node>(value, current_->written);
	if (!report_result(program)) return;
	value = program.value();
	TAU_LOG_DEBUG << "Spec to decide by LTL synthesis: " << TAU_LOG_FM(value);

	// A term of type tau, a set of programs, is explained through its
	// compiled expression: the hidden streams first, so the trace below
	// can be read.
	if (tau::get(value).is(tau::bf)
		&& is_tau_type<node>(tau::get(value).get_ba_type()))
	{
		auto compiled = tau_api::program_set_compile(value);
		if (!compiled.has_value()) { fail(compiled); return; }
		const auto& c = compiled.value();
		out << "program-set expression: " << tau::get(value) << "\n";
		if (c.input_free)
			out << "no literal reads an input: the expression is the "
				"Boolean combination of its specifications\n";
		for (const auto& n : c.negatives)
			for (size_t i = 0; i < n.predictions.size(); ++i)
				out << "  " << n.predictions[i] << ": the prediction of "
					<< c.inputs[i].first << " on the path that breaks "
					<< tau::get(n.spec) << "\n";
		for (const auto& b : c.selectors)
			out << "  " << b << ": the selector of a union, constant from "
				"before step 0 (0 the first operand, else the second)\n";
		for (const auto& m : c.memberships)
			out << "  " << m << ": the membership of a literal of a "
				"symmetric difference, constant from before step 0 "
				"(nonzero when the program is in the literal)\n";
		for (const auto& u : c.universe_inputs)
			out << "  " << u << ": an input of the universe of programs "
				"that no literal reads, so that the complements of one "
				"intersection have input paths of their own (a run feeds "
				"it itself)\n";
		for (const auto& p : c.parameters)
			out << "  <" << p.name << ">: an uninterpreted constant, "
				"kept in the literals\n";
		out << "compiled specification: " << tau::get(c.formula) << "\n";
	}

	report rep;
	{
		auto s = rep.open_if(opt.print_benchmarks, "ltl");
		// ltl_explain prints its verdict itself, so it runs inside the
		// same boundary as the api calls, writing to a buffer: a bdd
		// node table that fills during it makes that verdict unknown,
		// and then nothing of the buffer is shown, only the error.
		std::stringstream explained;
		bool table_filled = false;
		// The trace explains the formula `realizable` decides, and the
		// verdict is `realizable`'s own.
		auto explain_r = with_budget<node>([&] {
			result<bool> r;
			TAU_TRY(tref target,
				tau_api::realizability_target(value));
			// value was checked above
			auto e = r.merge_take(ltl_explain<node>(target,
				explained, [&] {
					return tau_api::decide_realizable(value); }));
			table_filled = bdd_node_table_exhausted;
			if (e) r = *e;
			return r;
		});
		if (!table_filled) out << explained.str();
		if (!explain_r.has_value()) fail(explain_r);
	}
	print_benchmarks(rep);
}

/** @internal @copydoc repl_evaluator::console_input_type @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<tref> repl_evaluator<BAs...>::console_input_type(
	const std::string& name) const
{
	if (running) for (const auto& [var, stream] : running->interp.inputs) {
		if (!find_repl_pending_input<node>(stream)) continue;
		if (const adt_stream_layout<node>* layout =
			find_adt_stream_for_member<node>(running->interp.ctx, var);
			layout)
		{
			if (dict(layout->root_name_sid) == name) return nullptr;
		} else if (get_var_name<node>(var) == name)
			return get_ba_type_tree<node>(
				running->interp.ctx.type_of(var));
	}
	return std::nullopt;
}

// The update of @p text, `preview` and an update; nullopt for any other text, also
// where `preview` is the name of a stream or a definition, `preview := out console`.
inline std::optional<std::string> previewed_update(const std::string& text) {
	static constexpr std::string_view word = "preview", blank = " \t\r\n";
	const size_t at = text.find_first_not_of(blank);
	if (at == std::string::npos || text.compare(at, word.size(), word) != 0)
		return std::nullopt;
	const size_t end = at + word.size(),
		rest = text.find_first_not_of(blank, end);
	if (rest == std::string::npos || rest == end
		|| declared_names_detail::states_word(text, rest)) return std::nullopt;
	return text.substr(rest);
}

/** @internal @copydoc repl_evaluator::request_for @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
typename repl_evaluator<BAs...>::pending_request
	repl_evaluator<BAs...>::request_for(tref var,
		const std::shared_ptr<repl_pending_input_stream>& stream,
		size_t step)
{
	std::stringstream lbl;
	std::string name = get_var_name<node>(var);
	tref type_tree = nullptr;
	if (const adt_stream_layout<node>* layout =
		find_adt_stream_for_member<node>(
			running->interp.ctx, var); layout)
	{
		// One physical stream/prompt for the WHOLE tuple
		// literal -- label with the stream's own root name,
		// not this member's dotted name, plus a wire-shaped
		// hint of what to type.
		// type_tree stays null: a tuple literal isn't a single
		// BA type, so stream_value_incomplete (below) skips
		// its type-specific incomplete-value checks for it.
		name = dict(layout->root_name_sid);
		lbl << name << "[" << step
			<< "] := " << adt_wire_hint<node>(*layout) << " ";
	} else {
		size_t tid = running->interp.ctx.type_of(var);
		auto tn = get_ba_type_name<node>(tid);
		std::string type_name;
		if (tn.has_value())
			type_name = type_without_colon(tn.value());
		else if (tn.has_error()) {
			out.flush();
			tn.report().print(err);
		}
		lbl << name << "[" << step << "] : "
			<< type_name << " := ";
		type_tree = get_ba_type_tree<node>(tid);
	}
	return { pending_request::stream_value, lbl.str(), stream, name, step,
		type_tree };
}

// A formula for the history may call a predicate defined on a later
// line, even under a value name. Keep every reading the grammar took.
inline tau_parser::result parse_repl_text(limited_reading& text,
	std::string& marked, tau_parser::parse_options options)
{
	auto parsed = parse_tau_text(text, options);
	// A product can begin with the same letters. Keep that reading
	// when the grammar admits no declaration here.
	if (!parsed.found && !text.stopped()
		&& marked.find(declared_names_detail::type_keyword) != marked.npos)
	{
		std::ranges::replace(marked, declared_names_detail::type_keyword, 't');
		text.restart();
		return parse_repl_text(text, marked, options);
	}
	if (parsed.found || text.stopped() || options.start != tau_parser::cli
		|| marked.find('(') == marked.npos) return parsed;
	std::string pending = marked;
	if (!mark_pending_calls(pending)) return parsed;
	marked.swap(pending);
	text.restart();
	auto again = parse_tau_text(text, options);
	if (text.stopped()) return again;
	if (again.found) {
		auto tree = shaped_tree_within_depth<tau_parser>(again, parse_tree_max_depth());
		if (!tree || tau_parser::tree::get(*tree).find_top([](tref n) {
			return tau_parser::tree::get(n).is(tau_parser::history_store_cmd);
		})) return again;
	}
	// Preserve the original error and the decision whether to wait for
	// another line. A parse result borrows the text until the next parse.
	marked.swap(pending);
	text.restart();
	return parse_tau_text(text, options);
}

/** @internal @copydoc repl_evaluator::read_history_refs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::read_history_refs(bool tau_value, std::string& value) {
	if (!tau_value || value.find('%') == std::string::npos) return true;
	std::string marked = names_marked(value);
	limited_reading text(marked);
	auto parsed = parse_repl_text(text, marked,
		{ .start = tau::spec, .dynamic_ctx = &names });
	if (!parsed.found) return true; // the value's parser reports it
	auto t = shaped_tree_within_depth<tau_parser>(parsed, parse_tree_max_depth());
	if (!t) return true;
	parsed_cli input;
	reading_deadline_.reset(); // the value is read after the command
	collect_history_refs(*t, value, input.refs);
	std::string rewritten;
	if (!expand_formula_history_refs(input, value, rewritten, true)) return false;
	if (!rewritten.empty()) value = std::move(rewritten);
	return true;
}

/** @internal @copydoc repl_evaluator::take_given @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::take_given(const pending_request& asked) {
	auto given = running->named.take(asked.name, asked.time_point);
	if (!given) {
		if (running->kept.empty()) return false;
		given = std::move(running->kept.front());
		running->kept.pop_front();
	}
	read_history_refs(asked.type_tree && is_tau_type<node>(asked.type_tree), *given);
	out << asked.label << *given << "\n";
	take_value(asked, std::move(*given));
	return true;
}

/** @internal @copydoc repl_evaluator::take_value @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::take_value(const pending_request& req,
	std::string value, bool preview)
{
	if (running && running->values_at != req.time_point) {
		running->values.clear();
		running->values_at = req.time_point;
	}
	if (preview) {
		running->preview = held_preview{ std::move(value), req };
		return;
	}
	// the literal of a tuple is no value of one member
	if (running && req.type_tree) running->values[req.name] = value;
	req.stream->set(value);
}

/** @internal @copydoc repl_evaluator::print_preview @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_preview(
	const typename api<node>::update_preview& told) const
{
	if (told.update.status == update_status::refused) {
		out << "The update would be refused";
		if (told.update.reason)
			out << ": " << update_refusal_name(*told.update.reason);
		out << ".\n";
		return;
	}
	if (told.update.status == update_status::unchanged) {
		out << "The running specification says this already.\n";
		return;
	}
	out << "The update would be taken.\n";
	const char* heading = nullptr;
	for (const auto& l : told.lost) {
		const char* kind = l.held ? "No longer holds as a whole:\n"
			: "Has given up steps before, and would give up more:\n";
		if (kind != heading) out << (heading = kind);
		out << "  " << l.statement << "\n    ";
		if (l.where.empty()) out << "a run need not keep it any more\n";
		else if (l.where == "T") out << "at any step\n";
		else out << "where " << l.where << "\n";
	}
	out << (told.lost.empty() ? "Every statement given so far stays.\n"
		: "Every other statement stays.\n");
}

/** @internal @copydoc repl_evaluator::continue_preview @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::continue_preview() {
	const held_preview& held = *running->preview;
	auto answered = [&] {
		pending = held.asked;
		running->preview.reset();
		reprompt();
	};
	// The update would take effect after this step: a copy of the run takes
	// the step without it, and is asked then.
	auto copy = tau_api::clone(running->interp);
	if (!copy.has_value()) return fail(copy), answered();
	auto inputs = running->values;
	inputs[held.asked.name] = "F";
	auto step = tau_api::take_step(copy.value(), inputs);
	if (!step.has_value()) {
		// The step itself asks again for a value it cannot take
		// (continue_running); another preview asks for all of them.
		fail(step);
		running->values.clear();
		return answered();
	}
	if (!step.value().missing.empty()) {
		const stream_at& need = step.value().missing.front();
		for (auto& [var, stream] : running->interp.inputs) {
			if (get_var_name<node>(var) != need.name
				|| find_adt_stream_for_member<node>(
					running->interp.ctx, var)) continue;
			auto rp = find_repl_pending_input<node>(stream);
			if (!rp) continue;
			pending_request asked = request_for(var, rp, need.time_point);
			if (take_given(asked)) return continue_preview();
			return reprompt(std::move(asked));
		}
		// a row of a file, or a member of a tuple, is read by the step alone
		out << "Step " << need.time_point << " reads " << need.name
			<< ", whose value is not known yet: the answer is for the update "
			"taking effect at this step.\n";
	}
	auto told = tau_api::preview(copy.value(), held.update);
	if (!told.has_value()) fail(told);
	else {
		print_warnings(told.report());
		print_preview(told.value());
	}
	answered();
}

// Drives a `run` session's step loop, suspending via `pending` (instead of
// blocking) when it needs input; the next eval() call resumes it.
/** @internal @copydoc repl_evaluator::continue_running @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::continue_running(
	std::optional<pending_request> retry)
{
	if (!running) return;
	pending.reset();
	// Count only work between prompts, excluding the wait for input.
	auto s = running->rep.open("run");
	bool first = true;
	typename interpreter<node>::reads_to_come to_come;
	while (running) {
		if (running->steps_to_run && running->steps_done >= *running->steps_to_run)
			return;
		auto& interp = running->interp;
		const int_t tp_before = interp.time_point;
		auto st = tau_api::step(interp);
		auto fail_step = [&] {
			fail(st);
			s.close();
			running.reset();
		};
		// Flush the step's output before its report and the next step's header.
		auto finished = [&] {
			if (opt.print_benchmarks) {
				out.flush();
				st.report().print(err);
			} else print_warnings(st.report());
			out << "\n";
			out.flush();
			first = false;
		};
		if (st.has_value()) {
			++running->steps_done;
			to_come = {};
			finished();
			continue;
		}
		// A paused step can already have written its output. Only a
		// pause counts here: a write failure can advance the clock too.
		if (!step_awaiting_input(st.report())) return fail_step();
		const bool produced = interp.time_point != tp_before;
		if (produced && (running->steps_to_run
				|| (interp.reads_files_alone()
					&& to_come.any(interp)))) {
			++running->steps_done;
			hide_step_pause(st.report());
			finished();
			continue;
		}
		// Tuple members share one physical stream. The first member
		// asks for the whole tuple and the rest reuse that read.
		bool given_by_name = false;
		for (auto& [var, stream] : interp.inputs) {
			auto rp = find_repl_pending_input<node>(stream);
			if (!rp || !rp->awaiting()) continue;
			pending_request asked = request_for(var, rp,
				rp->awaiting_time_point());
			if (take_given(asked)) {
				// a value it does not take is asked for again
				retry = std::move(asked);
				first = given_by_name = true;
				break;
			}
			return reprompt(std::move(asked));
		}
		if (given_by_name) continue;
		// A file cannot be asked again: that would consume its next
		// row. Use the stream that failed, not a name in its report.
		const std::string& failed = interp.failed_read_stream;
		auto file_read_failed = [&] {
			return !failed.empty() && std::ranges::any_of(interp.ctx.inputs,
				[&](const auto& in) {
					return in.second != 0 && get_var_name<node>(in.first->get()) == failed;
				});
		};
		const std::string file_ended = interp.file_without_row();
		if (!file_ended.empty()) out << file_ended << "\n", out.flush();
		if (first && retry && file_ended.empty() && !file_read_failed()) {
			fail(st.report(), true);
			// A preview may have asked for more than one value.
			if (!failed.empty() && failed != retry->name)
				for (auto& [var, stream] : interp.inputs) {
					if (get_var_name<node>(var) != failed) continue;
					if (auto rp = find_repl_pending_input<node>(stream)) {
						retry = request_for(var, rp, retry->time_point);
						break;
					}
				}
			// the next value that waits is the second try
			if (take_given(*retry)) continue;
			// somebody who types a command here has not noticed that
			// the run still reads values
			if (!running->exit_told || command_head_of(answer_).argument)
			{
				running->exit_told = true;
				print_warning("the run is still reading values: `quit.` "
					"ends it");
			}
			return reprompt(std::move(*retry));
		}
		if (!interp.input_ended && (!failed.empty() || step_read_failed(st.report())))
			return fail_step();
		// Ended before budget (e.g. input EOF): stop, do not prompt.
		if (running->steps_to_run) return;
		// The warnings of a step taken before the pause, such as an
		// update the run declined.
		if (produced) print_warnings(st.report());
		return reprompt({ pending_request::continue_or_quit,
			"continue? [Enter]/[q]: ", nullptr });
	}
}

/** @internal @copydoc repl_evaluator::finish_running @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::finish_running() {
	if (running) print_benchmarks(running->rep);
	running.reset();
	pending.reset();
}

/** @internal @copydoc repl_evaluator::stream_value_incomplete @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::stream_value_incomplete(
	const std::string& src, tref type_tree) const
{
	// no line follows: the value is what there is (eval_whole)
	if (whole_input_) return false;
	if (type_tree && is_tau_type<node>(type_tree))
		if (auto update = previewed_update(src))
			return stream_value_incomplete(*update, type_tree);
	// The BA owning the type answers for its own literals. Also covers a
	// tuple-typed (ADT) stream's prompt, whose type_tree is null
	// (continue_running leaves it null: see its own comment) -- a wire
	// literal isn't type-checked line-by-line, so it is always complete.
	if (auto r = pack_literal_incomplete<node>(type_tree, src))
		return *r;
	// Only a tau value is a spec; tau_spec::parse() returns true on
	// EOF-incomplete input and flags is_eof().
	if (type_tree && is_tau_type<node>(type_tree)) {
		// By REPL convention a '.'-terminated line is a completed tau
		// value. member_path makes "name." a valid prefix (of
		// "name.member"), which would otherwise reclassify bad values
		// as incomplete and leave the run silently waiting for more
		// input.
		if (auto p = src.find_last_not_of(" \t\r\n");
			p != std::string::npos && src[p] == '.') return false;
		tau_spec<node> s;
		s.parse(src);
		return s.is_eof();
	}
	return false;
}

#ifdef TAU_PARSER_HAS_FTXUI
/** @internal @copydoc repl_evaluator::on_repl_key @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
repl_key_action repl_evaluator<BAs...>::on_repl_key(const std::string& key) {
	// only claim keys while a `run` session is awaiting input
	if (!pending) return {};
	if (pending->kind == pending_request::continue_or_quit) {
		// single-key gate: Enter continues, q (or Ctrl-C) quits
		if (key == "enter") return { repl_key_action::submit, "" };
		if (key == "q" || key == "ctrl-c")
			return { repl_key_action::submit, "q" };
		return { repl_key_action::consume, {} }; // ignore other keys
	}
	// stream value: type normally, but Ctrl-C aborts the whole run
	if (key == "ctrl-c") {
		run_abort_ = true;
		return { repl_key_action::submit, "" };
	}
	return {};
}
#endif

/// Repeating an option is harmless. Compare the types as written:
/// a registry lookup would register even the rejected types.
template <NodeType node>
bool contradictory_solver_options(tref options, const trefs& types,
	solver_mode& mode)
{
	using tau = tree<node>;
	const auto& t = tau::get(options);
	for (tref m : t.select_all(is<node, tau::solver_mode>)) {
		const auto asked = tau::get(m)[0].is(tau::solver_mode_minimum)
			? solver_mode::minimum : solver_mode::maximum;
		if (mode != solver_mode::general && mode != asked) return true;
		mode = asked;
	}
	if (types.size() < 2) return false;
	const auto first = tau::get(types.front()).to_str();
	for (size_t i = 1; i < types.size(); ++i)
		if (tau::get(types[i]).to_str() != first) return true;
	return false;
}

/// @brief The left sides of @p bindings in the order they are printed: the
/// streams at fixed steps in the order of a run (constant_io_comp), then the
/// rest by printed form. The order of the map is that of its pointers, which
/// changes with what the session read before.
template <NodeType node>
trefs in_print_order(const subtree_map<node, tref>& bindings) {
	using tau = tree<node>;
	trefs all, rest;
	for (const auto& [left, _] : bindings) {
		const tref v = tau::get(left).is(tau::bf) ? tau::trim(left) : left;
		(is_child<node, tau::io_var>(v) && is_io_initial<node>(v)
			? all : rest).push_back(left);
	}
	std::ranges::sort(all, constant_io_comp<node>);
	std::ranges::sort(rest, {}, [](tref n) { return tau::get(n).to_str(); });
	all.insert(all.end(), rest.begin(), rest.end());
	return all;
}

/// Show literal values with their type so they read back as the same element.
template <NodeType node>
void print_solver_cmd_solution(std::ostream& out, std::ostream& err,
	const solution<node>& solved, size_t type_id)
{
	using tau = tree<node>;
	out << "solution: {\n";
	const auto order = in_print_order<node>(solved);
	std::set<tref> shown;
	if (second_order::asked_hemis && !second_order::asked_hemis->empty()) {
		std::map<std::string, tref> values;
		for (tref var : order)
			if (tref c = tau::get(var).find_top(is_uconst<node>))
				values.emplace(tau::get(c).get_string(), var);
		for (const auto& [name, graph] : *second_order::asked_hemis) {
			std::vector<std::pair<std::string, std::string>> pairs;
			for (const auto& [key, arg] : graph.arguments) {
				auto it = values.find(key);
				if (it == values.end()) continue;
				tref var = it->second;
				auto y = literal_of_solution<node>(var, solved.at(var), type_id, &err);
				if (!y) continue;
				auto substitute = [&](tref n) {
					const auto& t = tau::get(n);
					if (t.is(tau::bf) && t.child_is(tau::variable)
						&& t[0].child_is(tau::uconst_name))
						if (auto v = values.find(t[0][0].get_string()); v != values.end())
							return solved.at(v->second);
					return n;
				};
				tref x = pre_order<node>(arg->get()).apply_unique_until_change(substitute);
				// An element that stands in the place of a function is applied to
				// the arguments after it: `{p & x1'}(0, 0)` is no text that can be typed.
				x = second_order::resolve_values<node>(x).value_or(x);
				pairs.emplace_back(tau::get(x).to_str(), *y);
				shown.insert(var);
			}
			if (pairs.empty()) continue;
			out << "\t" << name << " := hemi(";
			if (graph.atoms || pairs.size() == 1) {
				for (size_t i = 0; i < pairs.size(); ++i) {
					if (i) out << ", ";
					out << pairs[i].first << " -> " << pairs[i].second;
				}
				out << ")\n";
				continue;
			}
			// Overlapping arguments cannot be used directly as blocks.
			// On each cell take the meet of the images containing it.
			// This contains the actual image of the cell and adds nothing
			// outside any prescribed image, so their unions are exact.
			for (second_order::point p(pairs.size()); p; ++p) {
				if (!p.index) continue;
				poll_limits();
				if (p.index > 1) out << ", ";
				for (size_t i = 0; i < pairs.size(); ++i) {
					if (i) out << " & ";
					out << "(" << pairs[i].first << ")" << (p.bits[i] ? "" : "'");
				}
				out << " -> ";
				bool first = true;
				for (size_t i = 0; i < pairs.size(); ++i) if (p.bits[i]) {
					if (!first) out << " & ";
					out << pairs[i].second;
					first = false;
				}
			}
			out << ")\n";
		}
	}
	for (tref var : order) {
		if (shown.contains(var)) continue;
		if (auto text = literal_of_solution<node>(var, solved.at(var), type_id, &err))
			out << "\t" << tree<node>::get(var).to_str() << " := " << *text << "\n";
	}
	out << "}\n";
}

/// @brief Print the interpreter memory @p memory plus a binding count to
/// @p out, io variables first in stream order, the rest by printed form.
/// Uses the type-agnostic form because memory entries span BA types and not
/// all have a resolvable one.
template <NodeType node>
void print_memory(std::ostream& out, const assignment<node>& memory) {
	if (memory.empty()) {
		out << "memory: {}\n0 bindings\n";
		return;
	}
	out << "memory: {\n";
	for (tref var : in_print_order<node>(memory))
		print_binding<node>(out, var, memory.at(var));
	out << "}\n" << memory.size() << " binding"
		<< (memory.size() == 1 ? "" : "s") << "\n";
}

/** @internal @copydoc repl_evaluator::memory_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::memory_cmd() {
	if (!running) {
		out << "no run in progress; memory is only tracked "
			"during an active `run` session\n";
		return;
	}
	print_memory<node>(out, running->interp.memory);
}

/** @internal @copydoc repl_evaluator::print_solver_result @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_solver_result(
	const result<subtree_map<node, tref>>& res, tref value)
{
	// An undecided part is no proof of unsatisfiability.
	if (!res.has_value() && report_fails_only_with(res.report(), code::unsat)) {
		print_benchmarks(res.report());
		if (current_->start_left_out) print_error(code::unsupported_operation,
			"the history entry asks nothing before its start, where every value "
			"is a solution, and none was found after it; type the formula again");
		else out << "no solution\n";
		return;
	}
	if (report_result(res))
		print_solver_cmd_solution<node>(out, err, res.value(),
			find_ba_type_or_default<node>(value));
}

// A written annotation compared with an algebra name or the type tau.
inline std::string annotation_name(std::string text) {
	std::erase_if(text, [](char c) { return c == ':' || declared_names_detail::is_space(c); });
	return text;
}

/** @internal @copydoc repl_evaluator::report_contradicted_type @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::report_contradicted_type(tref typed) {
	using pt = tau_parser::tree;
	const auto& cmd = *current_;
	const auto other = type_without_colon(
		get_ba_type_name<node>(tau::get(typed).get_ba_type()).value_or(""));
	const auto base = cmd.parse_begin;
	auto text = [&](const pt& p) {
		const auto [b, e] = p.get_location();
		return base <= b && b <= e && e - base <= cmd.text.size()
			? cmd.text.substr(b - base, e - b) : std::string{};
	};
	// Only a conflict needs the spelling of the option and the earliest
	// annotation of this type. Inference may already have renamed its variable.
	std::string option, annotated;
	size_t first = std::string::npos;
	bool variable = false;
	auto look = [&](tref n, tref parent) {
		const auto& t = pt::get(n);
		if (!parent || !(t.is(tau_parser::type) || t.is(tau_parser::typed))) return true;
		const auto& p = pt::get(parent);
		if (t.is(tau_parser::type) && p.is(tau_parser::solve_option) && option.empty())
			option = text(p);
		const auto b = p.get_location()[0], e = t.get_location()[0];
		if (t.is(tau_parser::typed) && base <= b && b < first && b <= e
			&& e - base <= cmd.text.size() && !other.empty()
			&& annotation_name(text(t)) == other)
		{
			first = b;
			const size_t end = declared_names_detail::back(cmd.text, e - base,
				declared_names_detail::is_space, b - base);
			annotated = cmd.text.substr(b - base, end - (b - base));
			variable = p.is(tau_parser::variable) || p.is(tau_parser::applied_name);
		}
		return true;
	};
	if (cmd.parse_root) pre_order<tau_parser::pnode>(cmd.parse_root).visit(look);
	if (option.empty()) option = "the type option";
	if (first != std::string::npos) {
		const size_t offset = first - base;
		const std::string at = cmd.begin && *cmd.begin + offset <= cmd.line.size()
			? " at " + parse_hint_detail::position(cmd.line, *cmd.begin + offset) : "";
		return print_error(code::invalid_argument, "solve " + option
			+ " contradicts " + annotated + ":" + other + at
			+ "; remove the option to keep the written type"
			+ (variable && option.starts_with("--")
				? ", or write " + annotated + ":" + option.substr(2)
				: std::string()));
	}
	// a history entry, or a type a declaration gives: no annotation in
	// the text to name, and no generated name either
	print_error(code::invalid_argument, "solve " + option
		+ " contradicts the type " + (other.empty() ? "" : other + " ")
		+ "the formula has; remove the option to keep that type");
}

/** @internal @copydoc repl_evaluator::solve_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::solve_cmd(const tt& n) {
	const bool lgrs = n.is(tau::lgrs_cmd);
	using printer = print_syntax::printer<node>;
	const tref arg = printer::last_child(n.value_tree());
	const bool history = tau::get(arg).is(tau::history);
	const tref opts = lgrs ? nullptr
		: n.value_tree().find_top(is<node, tau::solve_options>);
	// The first type is needed to read free functions. Check for
	// conflicting options only after the argument has been read.
	const auto types = opts ? tau::get(opts).select_all(is<node, tau::type>) : trefs{};
	const tref option = types.empty() ? nullptr : types.front();
	std::optional<size_t> untyped_as;
	tref value = [&]() -> tref {
		const reads_as_written_scope values;
		if (lgrs) return get_any(arg);
		// Read free functions before get_any gives them a default type.
		if (option) {
			const auto id = get_ba_type_id<node>(tau::get(tau::typed, option));
			if (pack_owns_ba_type<node>(id)) untyped_as = id;
		}
		tref read = arg;
		if (history) {
			auto entry = history_read_now(tt(arg), true);
			if (!entry) return get_any(arg); // reports it
			read = entry->first->get();
		}
		auto functions = read_free_functions<node>(read, untyped_as);
		if (!functions.has_value()) { fail(functions); return nullptr; }
		return get_any(functions.value() == read ? arg : functions.value());
	}();
	if (!value) return;
	if (!tau::get(value).is(tau::wff)) {
		const std::string cmd = lgrs ? "lgrs" : "solve";
		const std::string text = tau::get(arg).to_str();
		std::string msg = cmd + " needs a formula, such as an equation, and `"
			+ text + "` is a term";
		if (!history) msg += "; for example: " + cmd + " " + text + " = 0";
		return print_error(code::invalid_argument, msg);
	}
	if (lgrs) {
		// Folding x = x to T loses the x of its identity solution.
		const reads_as_written_scope values;
		if (tau::get(value).equals_T())
			if (tref written = get_spec_as_written(arg)) value = written;
		return print_solver_result(tau_api::lgrs(value), value);
	}
	solver_mode mode = solver_mode::general;
	if (opts && contradictory_solver_options<node>(opts, types, mode))
		return print_error(code::invalid_argument, "solve got contradictory "
			"options: give at most one of --min and --max, and at "
			"most one type");
	// --min and --max need even coordinates folded away by x <= x
	// or by reading a constant such as { <:s> = <:s> }.
	tref written = arg;
	if (history) {
		const reads_as_written_scope values;
		auto entry = history_read_now(tt(arg), true);
		written = entry ? entry->first->get() : value;
	} else if (mode != solver_mode::general && current_->written) {
		const tref raw = printer::last_child(tau::get(current_->written)[0]);
		if (holds_unread_tau_constant<node>(raw)) written = raw;
	}
	if (option && !untyped_as)
		return print_error(code::invalid_argument,
			"solve names a type this build does not have",
			{{label::value, tau::get(tau::get(tau::typed, option))[0].to_str()},
			 {label::expected, std::string(node::ba::types_joined())}});
	if (untyped_as) {
		// Only the parsed argument can take a default. An entry keeps its types.
		const size_t id = *untyped_as;
		if (tref typed = tau::get(history ? value : arg).find_top([id](tref x) {
			const auto& l = tau::get(x);
			const size_t other = l.get_ba_type();
			return (l.is(tau::variable) || l.is(tau::ba_constant))
				&& other != 0 && other != untyped_type_id<node>() && other != id;
		})) return report_contradicted_type(typed);
		if (!history) {
			const reads_as_written_scope values;
			auto typed = tau_api::infer(arg, true, id);
			if (!typed.has_value()) { fail(typed); return; }
			value = typed.value();
		}
	}
	// Reading the argument registered the definitions it calls simplified
	// (get_applied); the coordinates are asked of their text.
	if (mode != solver_mode::general) register_session_defs();
	print_solver_result(solve_as_written<node>(value, mode, written, untyped_as),
		value);
}

/** @internal @copydoc repl_evaluator::written_arg @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::written_arg(tref arg) const {
	if (!arg || !tau::get(arg).is(tau::history)) return arg;
	auto pos = history_retrieve(tt(arg), true);
	if (!pos) return nullptr;
	return entry_now(*pos).value->get();
}

/** @internal @copydoc repl_evaluator::reject_free_variables @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::reject_free_variables(tref arg,
	bool formula) const
{
	tref written = written_arg(arg);
	if (!written) return false;
	// a term is no formula: the command says so (a program-set
	// expression is checked as its compiled specification)
	tref main = written;
	if (tau::get(main).is(tau::spec))
		main = tt(main) | tau::main | tt::first | tt::ref;
	if (!main || tau::get(main).is(tau::bf)) return false;
	const auto free = spec_free_variables<node>(written);
	if (free.empty()) return false;
	if (free.names.size() == 1 && free.function && tau::get(free.function).is(tau::ref)) {
		fail(no_definition_applies<node>(free.function,
			function_call_advice<node>(free.function, free.function_in_body)));
		return true;
	}
	// inside a formula an entry keeps its variables free
	if (written == arg && free.names.size() == 1) for (size_t pos : current_->expanded)
		for (const auto& n : spec_free_variables<node>(
			entry_now(pos).as_typed()).names)
	{
		if (free.names.front() != n) continue;
		const std::string entry = "%" + std::to_string(pos + 1);
		print_error(code::invalid_argument, n + " is a free variable of "
			+ entry + ", and a quantifier written around " + entry
			+ " does not bind it: type the formula of " + entry
			+ " out, or give " + n + " a value there first, as in `s "
			+ entry + " [" + n + "/0]`.");
		return true;
	}
	print_error(code::invalid_argument,
		spec_free_variables_message(free, formula,
			is_over_time<node>(written), current_->written));
	return true;
}

/** @internal @copydoc repl_evaluator::readings_of @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
auto repl_evaluator<BAs...>::readings_of(tref arg, bool formula, result<bool>* setup) const
	-> std::optional<open_read_bounds<node>>
{
	// Folding and expansion can drop a free variable.
	if (reject_free_variables(arg, formula)) return {};
	open_read_bounds<node> bounds;
	auto bound = bounds.bind(arg, current_->before_shift
		? current_->before_shift : current_->written);
	if (setup) {
		if (!setup->merge_ok(std::move(bound))) return {};
	} else {
		print_benchmarks(bound.report());
		if (bound.has_error()) { fail(bound); return {}; }
	}
	return bounds;
}

/** @internal @copydoc repl_evaluator::verdict_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::verdict_cmd(const tt& n) {
	const auto kind = n | tt::nt;
	if (kind == tau::ltl_cmd) {
		TAU_LOG_TRACE << "ltl_cmd/n: " << TAU_LOG_FM(n.value());
	}
	const bool formula = kind == tau::sat_cmd || kind == tau::unsat_cmd
		|| kind == tau::valid_cmd;
	const auto bounds = readings_of(n[1].get(), formula);
	if (!bounds) return nullptr;
	tref value;
	if (kind == tau::valid_cmd) {
		// Read stored formulas and calls as the negation valid decides.
		validity_asked_scope asked;
		value = get_spec_as_written(bounds->strong, true);
	} else value = get_spec_as_written(bounds->weak, true);
	if (!value) return nullptr;
	if (kind == tau::ltl_cmd) {
		ltl_cmd(value);
		return nullptr;
	}

	auto res = [&] {
		if (kind == tau::valid_cmd) return tau_api::valid(value, true);
		if (kind == tau::unsat_cmd) return tau_api::unsat(value, true);
		if (kind == tau::sat_cmd) {
			auto r = tau_api::sat(value, true);
			tau_api::add_sometimes_input_hint(value, r);
			return r;
		}
		const auto& after = current_->after;
		auto r = after ? tau_api::realizable_after(after->formula, after->played)
			: realizable_with_warnings<node>(value);
		if (kind == tau::unrealizable_cmd && r.has_value()) r = !r.value();
		return r;
	}();
	if (!report_result(res)) return nullptr;
	return res.value() ? tau::_T() : tau::_F();
}

/** @internal @copydoc repl_evaluator::unrealizable_core @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<trefs> repl_evaluator<BAs...>::unrealizable_core(const tt& n) {
	const auto bounds = readings_of(n[1].get());
	if (!bounds) return {};
	// As core_from_zero. The outputs of the greatest reading are none of the session.
	const definitions_scope<node> session;
	tref value = get_spec_as_written(bounds->greatest, true);
	if (!value) return {};
	auto core = tau_api::unsat_core(value, true, true);
	if (core.has_value()) bounds->name_truths(core.value(), core);
	if (!report_result(core)) return {};
	if (core.value().empty()) { out << "realizable\n"; return {}; }
	return std::move(core).value();
}

/** @internal @copydoc repl_evaluator::unrealizable_core_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::unrealizable_core_cmd(const tt& n) {
	auto core = unrealizable_core(n);
	if (!core) return;
	const bool explain = (n | tt::nt) == tau::explain_cmd;
	if (explain) out << "unrealizable core:\n";
	{
		print_all_types_scope typed;
		for (tref c : *core) {
			if (explain) out << "  ";
			out << tau::get(without_ltl_guards<node>(c)) << "\n";
		}
	}
	if (!explain) return;
	const scoped_value capture{ ltl_witness_into_report, true };
	// Ask about the core itself. Its warnings appeared with the whole input.
	const bool sets = std::ranges::all_of(*core,
		[](tref c) { return tau::get(c).is(tau::bf); });
	auto verdict = [&] {
		quiet_implicit_always quiet;
		return tau_api::decide_realizable(sets ? core_intersection<node>(*core)
			: tau::build_wff_and(*core));
	}();
	print_benchmarks(verdict.report());
	if (!verdict.has_value()) { fail(verdict); return; }
	// The route that decides the verdict reports its counter-strategy, or
	// why it has none, after the attempts it replaced: an ltlsynt game on
	// an abstraction the data game then decided, say. The last such node
	// is the verdict's.
	const auto& rep = verdict.report();
	const auto& nodes = rep.nodes();
	std::optional<size_t> last;
	for (size_t i = 0; i < nodes.size(); ++i) {
		const auto& k = rep.str(nodes[i].key);
		if (k == "environment counter-strategy"
			|| k == "no environment counter-strategy") last = i;
	}
	if (!last) {
		out << "no counter-strategy: the route that decided the core "
			"builds no strategy for the environment\n";
		return;
	}
	const auto& d = nodes[*last];
	const std::string text = node_attr_text(rep, d, label::value)
		.value_or(std::string());
	if (rep.str(d.key) == "environment counter-strategy")
		out << "environment counter-strategy:\n" << text << "\n";
	else out << "no counter-strategy: " << text << "\n";
}

/// The text a stored definition is shown with: a comparison of signed or
/// floating-point values as it is written, and not over the bits it is kept
/// as.
template <NodeType node>
std::string definition_text(tref def) {
	return tree<node>::get(pack_raise_readings<node>(def)).to_str();
}

/// The definition @p def of the session with the types it took from its calls
/// (types_from_calls) in its head.
template <NodeType node>
tref with_types_taken(tref def) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	const auto& t = tau::get(def);
	const tref ref = unwrap_to_ref<node>(t.first());
	const auto sig = get_rr_sig<node>(ref);
	const trefs parameters = (tt(ref) | tau::ref_args || tau::ref_arg).values();
	auto types = off_head_params<node>(ref);
	size_t of_function = 0;
	for (const auto& taken : definitions<node>::instance().types_taken) {
		if (!taken.belongs_to(sig, 0)) continue;
		if (!taken.place) of_function = taken.type;
		else types[taken.place - 1] = taken.type;
	}
	// A shared function type supplies only the places without a type
	// of their own, regardless of which the call gave first.
	subtree_map<node, tref> typed;
	for (size_t i = 0; i < parameters.size(); ++i)
		if (const size_t type = types[i] ? types[i] : of_function)
			for (tref v : (tt(parameters[i]) | tau::bf || tau::variable).values())
				if (get_effective_ba_type<node>(v) != type)
					typed.insert_or_assign(v, update_tref<node>(v, type));
	if (typed.empty() && !of_function) return def;
	return tau::get(tau::rec_relation, of_function
		? tau::get_typed(tau::bf, tau::get_typed(tau::bf_ref,
			rewriter::replace<node>(ref, typed), of_function), of_function)
		: rewriter::replace<node>(t.first(), typed), t.second());
}

/** @internal @copydoc repl_evaluator::def_rr_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_rr_cmd(const tt& n) {
	const tref def = n | tt::first | tt::ref;
	const auto& t = tau::get(def);
	auto& defs = definitions<node>::instance();
	if (tref ref = get_unbindable_relative_offset<node>(t.first(), t.second()))
		return print_error(code::invalid_argument,
			"Definition cannot use the relative offset: its head "
			"declares no offset to bind it. Give the head an offset, "
			"as in f[n](x), or use a fixed offset",
			{{label::value, truncate_for_message(tau::get(def).to_str())},
			 {label::name, truncate_for_message(tau::get(ref).to_str())}});
	if (auto named = reserved_stream_refusal<node>(def); !named.has_value())
		return fail(named);
	// An alias declared later cannot resolve a type in a stored body.
	{
		std::set<std::string> declared;
		for (const htref& hd : type_defs) declared.insert(declaration_name(hd));
		std::set<size_t> seen;
		for (tref x : tau::get(def).select_all([](tref x) {
				return tau::get(x).get_ba_type() != 0; }))
		{
			const size_t id = tau::get(x).get_ba_type();
			if (!seen.insert(id).second) continue;
			auto type_tree = ba_types<node>::type_tree(id);
			if (!type_tree.has_value() || !type_tree.value()) continue;
			const std::string name =
				tau::get(type_tree.value())[0].get_string();
			if (pack_owns_ba_type_name<node>(name)
				|| declared.contains(name)) continue;
			return print_error(code::type_error, "Definition names a type that "
				"is neither declared nor one of "
				+ std::string(node::ba::types_joined())
				+ ": declare a type before the definitions that use it",
				{{label::name, name},
				 {label::value, truncate_for_message(
					tau::get(def).to_str())}});
		}
	}
	// The typed parse alone does not check fixed-point and predicate calls.
	if (auto checked = validate_new_definition<node>(defs.get_sym_defs(),
		t.first(), t.second()); !checked.has_value()) return fail(checked);
	// before anything is stored, as a limit can end the writing of it
	const std::string shown = definition_text<node>(def);
	tref typed = current_->before_shift ? tt(current_->before_shift) | tau::def_rr_cmd
		| tau::rec_relation | tt::ref : nullptr;
	typed_definition stored{ tau::geth(def), tau::geth(typed ? typed : def),
		current_->text, {}, opt.charvar, ltl_finite_routing(),
		std::move(current_->calls), current_->streams, type_defs };
	// Match the registry's untyped heads. Keeping both p(x:bv[8]) and
	// p(x:bv[16]) would give every later spec cases of conflicting types.
	auto place = rr_def_places.put(untyped_definition_head<node>(t.first()));
	const size_t idx = place.at;
	for (size_t i : place.out)
		print_warning("this recurrence replaces a definition without an "
			"index: a call without an index asks for its fixed point",
			{{label::value, truncate_for_message(
				tau::get(rr_defs[i].value)[0].to_str())}});
	for (size_t i : place.out) current_->retired.merge(rr_defs[i].streams);
	definition_places<node>::take_out(rr_defs, place);
	// A constant calling the old body can still be the same tree.
	if (!place.out.empty() || (idx < rr_defs.size()
		&& rr_defs[idx].value->get() != def)) tau::clear_caches();
	if (idx < rr_defs.size()) {
		current_->retired.merge(rr_defs[idx].streams);
		// Flattening can make g(x:P) replace g(x:sbf, y:sbf).
		const tref old_head = tau::get(rr_defs[idx].value).first();
		if (written_parameters<node>(old_head) != written_parameters<node>(t.first()))
			print_warning("this definition replaces one of another "
				"number of parameters: a tuple parameter is one "
				"parameter per member",
				{{label::value, truncate_for_message(
					tau::get(old_head).to_str())}});
	}
	// A forward call can first learn that the result has its own width.
	// Replacing a known result leaves existing callers with their saved
	// types, so the call check can identify the one to define again.
	const auto sig = get_rr_sig<node>(t.first());
	const bool first_width = !sig.offset_arity && idx && idx == rr_defs.size()
		&& (term_typing_state<node>::separate_result(t[0].get_ba_type(),
			off_head_params<node>(t.first())) || (stored.arithmetic.overflow_off
				&& leaves_type_open<node>(def) && needs_term_types<node>(t.second())))
		&& std::ranges::none_of(rr_defs, [&](const auto& d) {
			return defines_call(get_rr_sig<node>(tau::get(d.value).first()), sig);
		});
	definition_places<node>::put_at(rr_defs, { idx, {} }, std::move(stored));
	out << "[" << idx + 1 << "] " << shown << "\n";
	rr_defs[idx].state(true);
	if (first_width || call_read_as_operation(dict(sig.name), sig.arg_arity)) {
		// The earlier callers are read again in this command.
		if (auto* modes = session_arithmetic<node>)
			modes->insert_or_assign(t.first(), rr_defs[idx].arithmetic);
		read_again_for(idx);
	}
}

template <typename... BAs>
requires BAsPack<BAs...>
result<tref> repl_evaluator<BAs...>::read_definition(size_t i,
	const htrefs& heads, tref& before_shift) const
{
	const auto& stored = rr_defs[i];
	const scoped_value types{ value_type_defs<node>, &stored.type_defs };
	overflow_mode_scope keep_overflow(stored.arithmetic.overflow_off);
	rounding_mode_scope keep_rounding(stored.arithmetic.rounding);
	charvar_scope<node> keep_charvar(stored.charvar);
	typename definitions<node>::reading_scope reading(nullptr);
	const scoped_value own_source{ names_before::on_source, nullptr };
	auto options = get_options<node>(tau::rec_relation, true);
	options.definition_heads = &heads;
	options.session_type_defs = &stored.type_defs;
	options.reget_with_hooks = false;
	options.defer_past_forward_shift = true;
	options.before_shift = &before_shift;
	// As on the first reading, leave lowering of the body to inference.
	const scoped_value defer{ reads_untyped, true };
	return read_in_stream_context<node>(stored.text, options);
}

/** @internal @copydoc repl_evaluator::read_again_for @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::read_again_for(size_t defined) {
	const auto sig = get_rr_sig<node>(tau::get(rr_defs[defined].value).first());
	const std::string name = dict(sig.name);
	// The grammar can already have made the call into an operation.
	// An ordinary forward call instead kept the provisional shared
	// type. Follow the new result through its callers in dependency order.
	const bool operation = call_read_as_operation(name, sig.arg_arity);
	term_typing_state<node> plan;
	trefs relations;
	std::vector<arithmetic_modes> settings;
	for (const auto& d : rr_defs) {
		relations.push_back(d.session_def()->get());
		settings.push_back(d.arithmetic);
	}
	std::set<rr_sig> learned;
	if (!operation) {
		const tref head = tau::get(relations[defined]).first();
		plan.params[sig] = off_head_params<node>(head);
		plan.mark_results(relations, {{ sig, get_effective_ba_type<node>(head) }}, settings);
		if (!plan.computed.contains(sig)) return;
		learned.insert(sig);
	}
	bool changed = false;
	for (size_t i : plan.reading_order(relations)) {
		if (i == defined) continue;
		auto& stored = rr_defs[i];
		if (operation) {
			if (!stored.calls.contains({ name, sig.arg_arity })) continue;
		} else if (!std::ranges::any_of(calls_in<node>(tau::get(relations[i]).second()),
			[&](const rr_sig& call) { return learned.contains(call); })) continue;
		if (stored.incompatible_trace()) continue;
		auto& defs = definitions<node>::instance();
		tref before_shift = nullptr;
		auto again = read_definition(i, *defs.get_definition_heads(), before_shift);
		if (again.has_value() && again.value()
			&& validate_new_definition<node>(defs.get_sym_defs(),
				tau::get(again.value()).first(),
				tau::get(again.value()).second()).has_value()) {
			const auto& head = tau::get(again.value())[0];
			if (!operation && head.get_ba_type() != tau::get(relations[i])[0].get_ba_type())
				learned.insert(get_rr_sig<node>(head.get()));
			stored.value = tau::geth(again.value());
			stored.typed = before_shift ? tau::geth(
				without_texts_of_constants<node>(before_shift)) : stored.value;
			stored.state(false);
			changed = true;
		} else if (operation) out << "[" << i + 1 << "] was typed before " << name
			<< " and does not call it: define it again\n";
	}
	if (changed) tau::clear_caches();
}

/** @internal @copydoc repl_evaluator::def_list_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_list_cmd() {
	auto list = [&](const char* title, const auto& entries, auto show) {
		out << title << (entries.empty() ? ": empty\n" : ":\n");
		for (size_t i = 0; i < entries.size(); ++i) {
			const auto text = show(entries[i]);
			out << "    [" << i + 1 << "] " << text << "\n";
		}
	};
	list("Definitions", rr_defs, [](const typed_definition& d) {
		return definition_text<node>(with_types_taken<node>(d.value->get())); });
	auto written = [](const htref& d) { return tau::get(d).to_str(); };
	list("Types", type_defs, written);
	list("Streams", io_defs, written);
	out << *definitions<node>::instance().get_io_context();
}

/** @internal @copydoc repl_evaluator::def_print_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_print_cmd(const tt& command) {
	auto num = command | tau::num;
	if (!num) return;
	const uint64_t n = num.value_tree().get_num();
	// Check the full-width value against the def count before it
	// narrows; only an in-range index reaches the table.
	if (n && n <= rr_defs.size()) {
		out << definition_text<node>(with_types_taken<node>(
			rr_defs[static_cast<size_t>(n) - 1].value->get())) << "\n";
		return;
	}
	print_error(code::invalid_argument, "Definition does not exist",
		{{label::name, std::to_string(n)}});
	return;
}

/** @internal @copydoc repl_evaluator::declaration_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::declaration_cmd(const tt& n) {
	const bool stream = (n | tt::nt) != tau::def_type_cmd;
	const tref def = n | tt::first | tt::ref;
	if (!def) return print_error(code::invalid_argument, "Invalid stream definition");
	if (stream && tau::get(def).has_child()) {
		const auto name = tau::get(def)[0].to_str();
		if (is_reserved_stream_name(name))
			return print_error(code::invalid_argument,
				reserved_stream_message, {{label::name, name}});
	}
	// The latest declaration moves to the back, both in the listing
	// and when the declarations are given to the next specification.
	auto& entries = stream ? io_defs : type_defs;
	const auto id = declaration_id(def);
	if (id || !stream) std::erase_if(entries, [id](const htref& h) {
		return declaration_id(h->get()) == id; });
	entries.push_back(tau::geth(def));
	if (stream) {
		// Only now does this stream belong to every program of a set.
		// A decision made before its declaration no longer applies.
		if (auto* ctx = definitions<node>::instance().get_io_context())
			(void)ctx->declare(tau::get(tau::variable,
				tau::get(tau::io_var, tau::get(def).first())));
		tau::clear_caches();
	}
	out << "[" << entries.size() << "] " << tau::get(def).to_str() << "\n";
}

/// The question of the command `realizable U after H` or `unrealizable U after
/// H` in the parse tree @p n of @p text.
inline std::optional<after_question> after_question_of(tref n,
	const std::string& text)
{
	const auto& t = tau_parser::tree::get(n);
	after_question q;
	std::vector<std::string> args;
	for (tref c : t.get_children()) {
		const auto& ct = tau_parser::tree::get(c);
		if (!ct.is_nt() || ct.get_nt() == tau_parser::realizable_sym) continue;
		if (ct.get_nt() == tau_parser::unrealizable_sym) {
			q.negated = true;
			continue;
		}
		const auto loc = ct.get_location();
		if (loc[0] > loc[1] || loc[1] > text.size()) return std::nullopt;
		args.push_back(text.substr(loc[0], loc[1] - loc[0]));
	}
	if (args.size() != 2) return std::nullopt;
	q.formula = std::move(args[0]), q.played = std::move(args[1]);
	return q;
}

// Every byte except a continuation byte starts a character, even in a
// broken sequence. The byte itself is escaped when printed.
inline size_t characters_in(const std::string& s, size_t from, size_t to) {
	size_t n = 0;
	for (size_t k = from; k < to && k < s.size(); ++k)
		if ((static_cast<unsigned char>(s[k]) & 0xC0) != 0x80) ++n;
	return n;
}

// The parser can count the preceding line feed in its column. Use
// the line start of the caller for both kinds of syntax error.
inline std::string character_place(const std::string& src, size_t line,
	size_t start, size_t loc)
{
	return " at " + std::to_string(line) + ":"
		+ std::to_string(1 + characters_in(src, start, loc))
		+ " (" + std::to_string(1 + characters_in(src, 0, loc)) + "): ";
}

inline size_t utf8_char_size(const std::string& s, size_t at) {
	if (at >= s.size()) return 0;
	char32_t cp;
	const auto n = idni::peek_codepoint(
		reinterpret_cast<const idni::utf8char*>(s.data() + at), s.size() - at, cp);
	return n <= 4 ? n : 0;
}

/// @p text with each byte that is no part of a valid UTF-8 character, and
/// each control byte other than tab, line feed and carriage return, written
/// as \xNN, as the parser writes such a byte it quotes: the text is valid
/// UTF-8 and shows each of its bytes.
inline std::string visible_utf8(const std::string& text) {
	std::string out;
	out.reserve(text.size());
	for (size_t k = 0; k < text.size(); ) {
		const unsigned char c = static_cast<unsigned char>(text[k]);
		const size_t n = utf8_char_size(text, k);
		if (n == 0 || c == 0x7F
			|| (c < 0x20 && c != '\t' && c != '\n' && c != '\r'))
		{
			out += escaped_byte(c);
			++k;
		} else {
			out.append(text, k, n);
			k += n;
		}
	}
	return out;
}

/// The parser's report @p msg of a parse of @p src that stopped at byte
/// @p loc, which the parser places at @p line and @p col, with the column
/// and the offset counted in characters, not bytes. When the byte at @p loc
/// is outside ASCII, the parser quotes it alone and ends its excerpt with
/// it, half of a character: the whole character is quoted, and the excerpt
/// ends with all of it. A report of another shape is returned as it is.
inline std::string parse_error_in_characters(const std::string& msg,
	const std::string& src, size_t line, size_t col, size_t loc)
{
	// the parser writes "<lead><what><place><excerpt>"; its column is
	// counted from the byte that starts the line (or the line feed before
	// it) and its offset from the start of the input, each from 1
	const std::string lead = "Syntax Error: Unexpected ";
	if (loc > src.size() || col == 0 || col - 1 > loc
		|| !msg.starts_with(lead)) return msg;
	const std::string place = " at " + std::to_string(line) + ":"
		+ std::to_string(col) + " (" + std::to_string(loc + 1) + "): ";
	const size_t p = msg.find(place, lead.size());
	if (p == std::string::npos) return msg;
	std::string what = msg.substr(lead.size(), p - lead.size());
	std::string excerpt = msg.substr(p + place.size());
	if (loc < src.size() && static_cast<unsigned char>(src[loc]) >= 0x80) {
		const size_t n = utf8_char_size(src, loc);
		if (n > 1) {
			if (what == "'" + src.substr(loc, 1) + "'")
				what = "'" + src.substr(loc, n) + "'";
			if (!excerpt.empty() && excerpt.back() == src[loc])
				excerpt.append(src, loc + 1, n - 1);
		}
	}
	return lead + what + character_place(src, line, loc - (col - 1), loc) + excerpt;
}

/// The report of braces around a term of type tau (`{ {A}:tau }`,
/// `{{ A }}`) in the line @p src that the parse tree @p n was read from,
/// placed at the outer brace as the parser places a syntax error (line,
/// column and offset in characters); empty when no constant of @p n holds
/// such a term. The grammar reads such braces as a constant whose body
/// begins with a brace group, and the parse of the constant refuses it
/// (parse_tau) without knowing where it stands in the line.
inline std::string tau_term_braces_error(tref n, const std::string& src) {
	using pt = tau_parser::tree;
	const tref constant = pt::get(n).find_top([&](tref x) {
		const auto& t = pt::get(x);
		if (!t.is(tau_parser::ba_constant)) return false;
		for (tref c : t.children()) {
			const auto& child = pt::get(c);
			if (!child.is(tau_parser::source)) continue;
			const auto [b, e] = child.get_location();
			return b <= e && e <= src.size() && classify_brace_body(
				std::string_view(src).substr(b, e - b)) != brace_body_kind::other;
		}
		return false;
	});
	if (!constant) return {};
	const auto [b, e] = pt::get(constant).get_location();
	const auto loc = std::min(b, src.size());
	size_t line = 1, start = 0;
	for (size_t k = 0; k < loc; ++k)
		if (src[k] == '\n') { ++line; start = k + 1; }
	return "Syntax Error: braces around a term of type tau"
		+ character_place(src, line, start, loc)
		+ truncate_for_message(src.substr(loc, std::max(loc, e) - loc))
		+ "\nhint: " + std::string(tau_term_in_braces_hint);
}

/** @internal @copydoc repl_evaluator::collect_history_refs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::collect_history_refs(tref n,
	const std::string& src, std::vector<history_span>& out,
	size_t offset, size_t parent)
{
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return;
	const size_t nt = t.get_nt();
	if (nt == tau_parser::history && reads_history_as_typed(parent)) {
		const auto loc = t.get_location();
		out.push_back({ offset + loc[0], offset + loc[1],
			!offset && !is_parsed_wff(parent), offset != 0 });
		return;
	}
	if (nt != tau_parser::ba_constant) {
		for (tref c : t.get_children())
			collect_history_refs(c, src, out, offset, nt);
		return;
	}
	// only the text of a constant of type tau, typed or not, is a formula
	tref text_of = nullptr;
	for (tref c : t.get_children()) {
		const auto& ct = tau_parser::tree::get(c);
		if (!ct.is_nt()) continue;
		if (ct.get_nt() == tau_parser::source) text_of = c;
		else if (ct.get_nt() == tau_parser::typed) {
			const auto loc = ct.get_location();
			if (annotation_name(src.substr(loc[0], loc[1] - loc[0])) != "tau") return;
		}
	}
	if (!text_of) return;
	const auto loc = tau_parser::tree::get(text_of).get_location();
	const std::string inner = src.substr(loc[0], loc[1] - loc[0]);
	if (inner.find('%') == std::string::npos) return;
	const std::string marked = names_marked(inner);
	limited_reading text(marked, deadline_due(reading_deadline_));
	auto parsed = parse_tau_text(text, { .dynamic_ctx = &names });
	if (!parsed.found || text.stopped()) return; // the constant's parser reports it
	const std::optional<tref> shaped =
		shaped_tree_within_depth<tau_parser>(parsed,
			parse_tree_max_depth());
	if (shaped) collect_history_refs(*shaped, inner, out, offset + loc[0]);
}

/** @internal @copydoc repl_evaluator::names_marked @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::string repl_evaluator<BAs...>::names_marked(const std::string& text) const {
	auto& defs = definitions<node>::instance();
	return with_names_marked<node>(text, defs.get_io_context(),
		defs.get_definition_heads(), line_names_, value_type_defs<node>, true);
}

template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::history_view::expression(size_t command, bool quoted) const {
	if (!trees.to_read || trees.to_read == trees.value) return trees.value->get();
	// A structural command takes the normal form or set of programs it
	// was shown. A specification in a formula still has its operators.
	if (!quoted && !decides_or_runs(command)
		&& ((source.specification && command != tau::history_store_cmd)
			|| tau::get(source.texts.front()).is(tau::normalize_cmd)))
		return trees.value->get();
	return trees.to_read->get();
}

/** @internal @copydoc repl_evaluator::expand_formula_history_refs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::expand_formula_history_refs(const parsed_cli& parsed,
	const std::string& src, std::string& rewritten, bool console)
{
	const auto& refs = parsed.refs;
	// right to left, so the spans still to replace keep their offsets
	for (auto it = refs.rbegin(); it != refs.rend(); ++it) {
		const auto [b, e, alone, in_constant] = *it;
		const std::string ref = src.substr(b, e - b);
		// %N is the N-th entry; % and %-N count back from the last
		const bool relative = ref.size() == 1 || ref[1] == '-';
		const std::string digits = ref.substr(relative
			? std::min<size_t>(2, ref.size()) : 1);
		// History positions have the same range on 32- and 64-bit hosts.
		const auto k = digits.empty() ? std::optional<uint32_t>(0)
			: parse_whole_integer<uint32_t>(digits);
		if (!k) {
			print_error(code::out_of_range, history_position_out_of_range(),
				{{label::value, digits}});
			return false;
		}
		const auto found = history_position(relative, *k, H.size());
		if (!found) {
			out_history_missing(ref);
			return false;
		}
		const size_t pos = *found;
		// a reference standing as a formula holds a formula, as a command
		// argument that is one does (get_); a stored bare call such as
		// p(y) is a ref, which reads as a formula once its text is pasted.
		const history_view stored{ H[pos] };
		const auto& h = tau::get(stored.expression(parsed.kind, console || in_constant));
		const bool formula = h.is(tau::wff) || h.is(tau::ref);
		if (!formula && !alone) {
			print_error(code::invalid_argument, h.is(tau::bf)
				? "Argument has a wrong type: the entry is a term, and "
					"a history reference in a formula stands for a "
					"formula; give the entry alone as a command's "
					"argument, or write it out to combine it"
				: "Argument has a wrong type", {{label::value, ref}});
			return false;
		}
		if (!formula) continue;
		if (!console) current_->expanded.push_back(pos);
		// A formula of the history stays a reference in a command:
		// make_cli splices it in its place, as it was typed
		// (history_lookup). It keeps its names, types and constants, and
		// its free variables stay free under the binders around it.
		if (!console && !in_constant && h.is(tau::wff)) {
			if (!read_entry_now(pos)) return false;
			continue;
		}
		// The text of a tau constant is parsed apart from the line, and a
		// value a run reads goes to its stream as text: the entry is
		// written there. A free variable of it is no variable of a binder
		// beside it, and a constant has none.
		const auto entry = entry_as_defined(pos);
		if (!entry) return false;
		if (h.is(tau::wff)) if (const auto free = spec_free_variables<node>(
			entry->as_typed()); !free.empty())
		{
			print_error(code::type_error,
				"a Tau formula constant must be closed: "
				+ spec_free_variables_message(free.names));
			return false;
		}
		const auto text = entry_text({ H[pos], *entry });
		if (rewritten.empty()) rewritten = src;
		rewritten.replace(b, e - b, "(" + text + ")");
	}
	return true;
}

/** @internal @copydoc repl_evaluator::entry_text @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::string repl_evaluator<BAs...>::entry_text(history_view view) const
{
	const auto& [source, trees] = view;
	const auto modes = source.modes.value_or(modes_in_force());
	const overflow_mode_scope overflow(modes.arithmetic.overflow_off);
	const rounding_mode_scope rounding(modes.arithmetic.rounding);
	print_all_types_scope all_types;
	// plain text, whatever the console shows: the escape codes of colours
	// and highlighting would be read as part of the command
	const scoped_value highlighting{ pretty_printer_highlighting, false };
	const scoped_value indenting{ pretty_printer_indenting, false };
	tref text = trees.to_read ? trees.to_read->get()
		: written_trace_guards<node>(trees.value->get(), source.texts);
	// A formula pasted into another value is read with that value's
	// declarations. Print its concrete types if the names have changed.
	if (!source.type_defs.empty() && value_type_defs<node>
		&& source.type_defs != *value_type_defs<node>) {
		// Even after a change of trace semantics a guard belongs to
		// the original finite reading. Its source carries its types.
		text = without_texts_of_constants<node>(text, modes.finite);
	}
	return text_in_place<node>(text, true);
}

/** @internal @copydoc repl_evaluator::entry_now @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
const typename repl_evaluator<BAs...>::history_trees&
repl_evaluator<BAs...>::entry_now(size_t pos) const {
	if (current_) if (auto it = current_->read_anew.find(pos);
		it != current_->read_anew.end()) return it->second;
	return H[pos];
}

/** @internal @copydoc repl_evaluator::entry_as_defined @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<typename repl_evaluator<BAs...>::history_trees>
repl_evaluator<BAs...>::entry_as_defined(size_t pos) const {
	history_trees entry = H[pos];
	for (htref* part : { &entry.value, &entry.typed, &entry.to_read }) if (*part) {
		const auto now = functions_as_defined<node>((*part)->get());
		if (!now.has_value()) {
			fail(now);
			return {};
		}
		if (now.value() != (*part)->get()) *part = tau::geth(now.value());
	}
	return entry;
}

/** @internal @copydoc repl_evaluator::read_entry_now @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::read_entry_now(size_t pos) {
	auto& readings = current_->read_anew;
	if (readings.contains(pos)) return true;
	auto trees = entry_as_defined(pos);
	if (!trees) return false;
	const history_view view{ H[pos], *trees };
	const auto& calls = view.source.calls;
	auto hides_operation = [&](const typed_definition& def) {
		const auto sig = get_rr_sig<node>(tau::get(def.value).first());
		return calls.contains({ dict(sig.name), sig.arg_arity });
	};
	if (view.source.modes == modes_in_force()
		&& (calls.empty() || std::ranges::none_of(rr_defs, hides_operation))) {
		if (*trees != view.source) readings.emplace(pos, std::move(*trees));
		return true;
	}
	const charvar_scope<node> names_as_typed(view.source.charvar);
	const scoped_value types{ value_type_defs<node>, &view.source.type_defs };
	// in parentheses no word of it is a command
	const auto text = entry_text(view);
	const std::string line = tau::get(trees->value).is(tau::ref) ? text
		: "(" + text + ")";
	command_input input{ line, {} };
	const scoped_value command{ current_, &input };
	const scoped_value whole{ whole_input_, true };
	const auto parsed = parse_cli(line);
	if (!parsed.root) return false;
	const tref cli = make_cli(parsed, line, save_stream_types());
	if (!cli) return false;
	readings.emplace(pos, entry_of(tt(cli) | tau::cli_command | tt::only_child));
	return true;
}

// Keep the current entries that survive the operation and restore the
// selected snapshot entries, including any removed during the operation.
// Where both survive, the snapshot wins.
template <typename Map, typename Keep>
void restore_stream_entries(Map& now, const Map& before, Keep keep) {
	std::erase_if(now, [&](const auto& entry) { return !keep(entry.first, false); });
	for (const auto& [key, value] : before)
		if (keep(key, true)) now.insert_or_assign(key, value);
}

// Sets every entry of a reserved stream (is_reserved_stream_name) in the
// session's I/O context and scope back to the one in the snapshot: an entry
// a line added is removed, one it changed or removed is restored. Entries of
// other streams are left as they are.
template <NodeType node>
void restore_reserved_streams(io_context<node>& now,
	const io_context<node>& before, subtree_map<node, size_t>& scope,
	const subtree_map<node, size_t>& scope_before)
{
	auto reserved_var = [](tref v) {
		return v && is_io_var<node>(v)
			&& is_reserved_stream_name(get_var_name<node>(v));
	};
	auto reset = [](auto& m, const auto& old, auto reserved) {
		restore_stream_entries(m, old, [&](const auto& key, bool saved) {
			if (!reserved(key)) return !saved;
			return saved || old.contains(key);
		});
	};
	auto by_var = [&](const htref& k) { return reserved_var(k->get()); };
	reset(now.types, before.types, by_var);
	reset(now.inputs, before.inputs, by_var);
	reset(now.outputs, before.outputs, by_var);
	reset(now.layouts, before.layouts,
		[](size_t sid) { return is_reserved_stream_name(dict(sid)); });
	reset(now.adt_streams, before.adt_streams,
		[](size_t sid) { return is_reserved_stream_name(dict(sid)); });
	auto by_name = [](const std::string& n) {
		return is_reserved_stream_name(n); };
	reset(now.input_remaps, before.input_remaps, by_name);
	reset(now.output_remaps, before.output_remaps, by_name);
	reset(scope, scope_before, reserved_var);
}

/// @p text with the count of each `run N steps` as blanks, so that every other
/// character stays where it is.
inline std::string without_step_counts(std::string text) {
	using namespace declared_names_detail;
	for (size_t at = 0; (at = text.find("step", at)) != text.npos; ++at) {
		const size_t num_end = back(text, at, is_space), num = back(text, num_end, digit),
			run_end = back(text, num, is_space), run = back(text, run_end, in_word),
			end = at + (text.compare(at, 5, "steps") ? 4 : 5);
		const auto command = std::string_view(text).substr(run, run_end - run);
		if (num_end < at && num < num_end && run_end < num
			&& (command == "run" || command == "r")
			&& !in_word(text[end]))
				text.replace(num, end - num, end - num, ' ');
	}
	return text;
}

template <typename... BAs>
requires BAsPack<BAs...>
typename repl_evaluator<BAs...>::parsed_cli
repl_evaluator<BAs...>::parse_cli(const std::string& filt)
{
	const size_t continued = std::exchange(continued_, 0);
	// The line is read as typed, each byte of it: '#' comments are left to
	// the grammar, which tells them from the `#` of a {#b...} constant, and
	// a byte no rule takes, a control byte say, is reported where it is.
	arith_overflow_off = opt.overflow_off;
	rounding_mode = opt.rounding;
	parsed_cli parsed;
	std::string marked = names_marked(filt);
	limited_reading text(marked, deadline_due(reading_deadline_));
	tau_parser::result result = parse_repl_text(text, marked,
		{ .start = tau::cli, .dynamic_ctx = &names });
	// a line read past the time limit runs none of its commands
	if (text.stopped()) {
		print_error(code::runtime_error, limit_message(limit_kind::time));
		return {};
	}
	if (!result.found) {
		constexpr auto basic = tau_parser::error::info_lvl::INFO_BASIC;
		tau_parser::error pe = result.parse_error;
		std::string msg = pe.to_str(basic);
		// The grammar keeps `3 steps` out of the specification of
		// `run 3 steps SPEC` by a rule that reads on to the end of any text
		// (steps_lead), so an error in SPEC looks like a line that ends too
		// early. The line without its counts has the error where it is.
		std::string uncounted;
		if (pe.at_eof() && (uncounted = without_step_counts(marked)) != marked)
		{
			limited_reading rest(uncounted, deadline_due(reading_deadline_));
			const auto again = parse_repl_text(rest, uncounted,
				{ .start = tau::cli, .dynamic_ctx = &names });
			if (!again.found && !rest.stopped()
				&& !again.parse_error.at_eof())
			{
				pe = again.parse_error;
				msg = pe.to_str(basic);
				// it ends in the line up to the error, shown as typed
				size_t j = std::min(pe.loc + 1, uncounted.size());
				for (size_t i = msg.size(); i && j
					&& msg[i - 1] == uncounted[j - 1]; --i, --j)
						msg[i - 1] = marked[j - 1];
			}
		}
		if (!whole_input_ && pe.at_eof()) return {}; // wait for another line
		// refused at its first character, the line continues nothing
		if (continued
			&& filt.find_first_not_of(" \t\r\n", continued) == pe.loc)
		{
			continued_ = filt.npos;
			return {};
		}
		msg = unmarked_error(msg, filt, pe.loc);
		// Keep declaration order for ties between suggested type names.
		std::vector<std::string> declared;
		for (const htref& hd : type_defs) declared.push_back(declaration_name(hd));
		// the hint is about the place where the parser gave up
		const size_t stop = pe.at_eof() ? filt.size()
			: std::min(pe.loc, filt.size());
		const typed_text_scope typed(filt, &is_declared_stream<node>);
		std::string hint = classify_parse_error<node>(filt,
			declared, { .offset = stop });
		// The parser counts the column in bytes and quotes a byte
		// outside ASCII alone, half of a character: the report
		// counts characters, quotes whole ones, and writes a byte
		// that is no text as \xNN.
		print_error(code::parse_error, visible_utf8(
			parse_error_in_characters(msg, filt, pe.line,
				pe.col, pe.loc)
			+ (hint.empty() ? "" : "\nhint: " + hint)));
		return {};
	}
	// a line nested deeper than the parser shapes within the stack this
	// thread has left is refused, before any of its commands runs
	const size_t max_depth = parse_tree_max_depth();
	const std::optional<tref> shaped =
		shaped_tree_within_depth<tau_parser>(result, max_depth);
	if (!shaped) {
		print_error(code::parse_error, parse_tree_too_deep_message(max_depth));
		return {};
	}
	parsed.root = *shaped;
	// cli holds the commands directly. A period inside a specification
	// may end a definition or separate a tuple member.
	for (tref c : tau_parser::tree::get(*shaped).get_children()) {
		const auto& cmd = tau_parser::tree::get(c);
		if (!cmd.is(tau_parser::cli_command)) continue;
		const auto loc = cmd.get_location();
		parsed.commands.push_back({ loc[0], loc[1] });
		parsed.kind = cmd.first_tree().get_nt();
		if (parsed.kind == tau_parser::after_cmd && parsed.commands.size() == 1)
			parsed.after = after_question_of(cmd.first_tree().get(), filt);
	}
	if (parsed.commands.size() == 1 && filt.find('%') != filt.npos)
		collect_history_refs(*shaped, filt, parsed.refs);
	return parsed;
}

/** @internal @copydoc repl_evaluator::make_cli @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::make_cli(const parsed_cli& parsed,
	const std::string& filt, const stream_types_before& saved)
{
	const tref t = parsed.root;
	auto& defs = definitions<node>::instance();
	if (!parsed.commands.empty()) {
		const auto [b, e] = parsed.commands.front();
		current_->text = filt.substr(b, e - b);
		if (current_->begin) *current_->begin += b;
		current_->parse_root = t;
		current_->parse_begin = b;
	}
	// The history entry was read before inference (read_entry_now). Splice
	// it as typed.
	const std::function<tref(tref)> history_lookup = [&](tref h) -> tref {
		const auto pos = history_retrieve(tt(h));
		if (!pos) return nullptr;
		const history_view view{ H[*pos], entry_now(*pos) };
		const tref typed = view.expression(parsed.kind);
		if (!tau::get(typed).is(tau::wff)) return nullptr;
		// Calls and the sides of semantic expressions are typed with this line.
		if (view.trees.operations || view.source.specification) return typed;
		if (parsed.solves() && !ltl_finite_routing() && !view.trees.typed)
			return current_->for_solver(view.trees.value->get());
		// under `overflow off` the line is typed with the entry in it,
		// whose orders are written over the bits by then
		return opt.overflow_off ? as_read_now(typed) : typed;
	};
	tref as_written = nullptr, operators = nullptr;
	const bool expression = parsed.kind == tau::history_store_cmd
		|| parsed.kind == tau::subst_cmd || parsed.kind == tau::inst_cmd
		|| parsed.kind == tau::select_cmd || parsed.kind == tau::whatis_cmd;
	tref before_shift = nullptr;
	const auto like_applications = products_like_applications(t, filt);
	typename tau::get_options opts = {
		.infer_ba_types = true,
		.use_default_types = false,
		.reget_with_hooks = false,
		// the trace semantics of a forward reference under since or
		// trigger are those of the command that takes the formula
		// (get_any), not those of the line when it is read
		.defer_past_forward_shift = true,
		.definition_heads = defs.get_definition_heads(),
		.global_scope = defs.get_global_scope(),
		.context = defs.get_io_context(),
		// a stream definition declares its stream when its command runs
		// (eval_cmd, declaration_cmd), not when the line is read
		.defer_declarations = true,
		.session_type_defs = value_type_defs<node>,
		.as_written = &as_written,
		.warn_implicit_always = true,
		.check_spec_time = check_spec_time<node>,
		.history_lookup = &history_lookup,
		.like_applications = &like_applications,
		.before_shift = &before_shift,
		.operators = expression ? &operators : nullptr
	};
	// the types and the time of the whole line are checked here
	const typed_text_scope about_line(filt, &is_declared_stream<node>);
	// Each source, including a quotation, supplies the signatures that
	// can make a later definition require another reading.
	const names_before::reader note_calls = [&](const auto& visible) {
		declared_names_detail::named_calls(visible,
			[](std::string_view n) { return needs_definition_first(n) || names_operation(n); },
			[&](size_t, std::string_view name, size_t arguments, bool head) {
				if (!head && call_read_as_operation(name, arguments))
					current_->calls.emplace(name, arguments);
			});
	};
	if (filt.contains('(')) note_calls(declared_names_detail::outside_constants(filt).text);
	const scoped_value sources{ names_before::on_source, &note_calls };
	limit_kind stopped;
	auto r = within_reading_deadline(reading_deadline_, stopped,
		[&] {
			// A definition is shifted where it is called. The time
			// pass must not lower operands that inference left open.
			const scoped_value defer{ reads_untyped,
				reads_untyped || parsed.kind == tau::def_rr_cmd };
			return tau::get(tau_parser::tree::get(t), opts);
		});
	if (stopped != limit_kind::none) leave_caches_after_limit<node>(stopped);
	if (r.has_value() && r.value()) {
		current_->written = tt(as_written) | tau::cli_command | tt::ref;
		if (operators) {
			const auto& cmd = tau::get(operators)[0][0];
			current_->operators = parsed.kind == tau::history_store_cmd ? cmd.first()
				: parsed.kind == tau::whatis_cmd ? cmd.second()
				: parsed.kind == tau::select_cmd ? cmd.child(2) : cmd.get();
			if (parsed.kind == tau::whatis_cmd && cmd[1].is(tau::spec))
				current_->operators = tt(cmd.second()) | tau::main | tt::first | tt::ref;
		}
		if (before_shift && tau::get(before_shift).is(tau::cli)) {
			current_->with_texts = tt(before_shift) | tau::cli_command | tt::ref;
			current_->before_shift = without_texts_of_constants<node>(
				current_->with_texts);
		}
		// Inference may have recorded a reserved stream even though
		// the command that names it will be refused when it runs.
		restore_reserved_streams(*opts.context, saved.io, *defs.get_global_scope(), saved.scope);
		r.report().print(idni::diagnostics::sinks{
			.error = {}, .warning = &err, .info = {} });
		return r.value();
	}
	// Parsing already registered the names of unchecked types. A refused
	// declaration leaves only names the session knew before this line.
	for (tref p : tau_parser::tree::get(t).select_all([](tref x) {
		return tau_parser::tree::get(x).is(tau_parser::new_type_name); }))
	{
		const auto [b, e] = tau_parser::tree::get(p).get_location();
		const auto name = filt.substr(b, e - b);
		if (!std::ranges::contains(type_defs, name, declaration_name))
			for (auto& [_, values] : names.values) values.erase(name);
	}
	// Braces around a term of type tau: the syntax error placed at
	// the outer brace, in place of the parse of the constant's report,
	// which cannot say where it stands.
	if (std::string braces = tau_term_braces_error(t, filt);
		!braces.empty())
	{
		decltype(r) placed;
		placed.error(code::parse_error, visible_utf8(braces));
		fail(placed);
	} else {
		if (!r.has_error())
			r.error(code::parse_error, messages::failed_to_parse_spec);
		fail(r);
	}
	return nullptr;
}

/// @brief Whether @p spec is an option of a REPL session: an option of the
/// owners limits, solver, ltl, gc, run and ui, or of a BA of the pack. The options of
/// the command line alone (global, cli) are not.
template <NodeType node>
bool is_session_option(const option_spec& spec) {
	for (std::string_view owner : { "limits", "solver", "ltl", "gc", "run",
		"ui" })
		if (spec.owner == owner) return true;
	return std::ranges::any_of(pack_ba_option_specs<node>(),
		[&](const option_spec& ba) { return ba.owner == spec.owner; });
}

/// @brief The names of the session options, sorted; only the options of
/// @p kind when it is given.
template <NodeType node>
std::vector<std::string> session_option_names(
	std::optional<option_kind> kind = std::nullopt)
{
	auto& repo = idni::options();
	std::vector<std::string> names;
	for (const std::string& name : repo.names()) {
		const auto spec = repo.find(name);
		if (is_session_option<node>(*spec)
			&& (!kind || kind_of(*spec) == *kind))
				names.push_back(name);
	}
	std::ranges::sort(names);
	return names;
}

/** @internal @copydoc repl_evaluator::refuse_option @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::refuse_option(const report& rep,
	const std::string& name)
{
	rep.print(err);
	error = true;
	const auto spec = idni::options().find(name);
	if (!spec) return print_warning("hint: " + unknown_option_hint(name,
		session_option_names<node>(), "get"));
	print_warning("hint: `" + name + "` " + option_takes(*spec));
}

/** @internal @copydoc repl_evaluator::option_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::option_cmd(const tt& n, size_t kind) {
	auto& repo = idni::options();
	auto print = [&](const std::string& name) {
		auto text = repo.get_text(name);
		if (!text.has_value()) return refuse_option(text.report(), name);
		out << name << ": " << text.value() << "\n";
	};
	auto named = n | tau::option_name;
	if (!named) {
		if (kind == tau::get_cmd)
			for (const auto& name : session_option_names<node>()) print(name);
		else if (kind == tau::set_cmd) err << "Invalid value\n";
		return;
	}
	const std::string name = named | tt::string;
	if (kind == tau::get_cmd) return print(name);
	const auto spec = repo.find(name);
	if (spec && !is_session_option<node>(*spec))
		return print_error(code::invalid_argument, "this option is read only when tau "
			"starts: give it on the command line", {{label::name, name}});
	if (kind == tau::set_cmd) {
		auto value = n | tau::option_value;
		if (!value) { err << "Invalid value\n"; return; }
		const bool finite = ltl_finite_routing();
		// Keep the quotes for the TGF string codec.
		auto set = repo.set_text(name, value | tt::string);
		if (!set.has_value()) {
			redact_secret_option_values(set.report());
			return refuse_option(set.report(), name);
		}
		print(name);
		if (ltl_finite_routing() != finite) register_session_defs();
		return;
	}
	if (!spec) {
		report rep;
		rep.error(code::not_found, parser_strings::messages::option_not_found,
			{{label::name, name}});
		return refuse_option(rep, name);
	}
	if (kind_of(*spec) != option_kind::flag)
		return print_error(code::invalid_argument,
			kind_of(*spec) == option_kind::numeric
				? "This option takes a count, not a flag: use `set " + name + " <n>`"
				: "This option takes a value, not a flag: use `set " + name + " <value>`",
			{{label::name, name}});
	const bool on = kind == tau::enable_cmd
		|| (kind == tau::toggle_cmd && !std::get<bool>(repo.value(name)));
	auto set = repo.set_text(name, on ? "true" : "false");
	if (set.has_value()) return print(name);
	set.report().print(err);
	error = true;
}

/** @internal @copydoc repl_evaluator::reject_unsupported_spec @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::reject_unsupported_spec(tref fm) const {
	if (!fm) return false;
	// An update reads o[-1] as the step before the revision; a
	// specification has no such step, and the constraint would hold of
	// nothing a run produces. A run and a verdict refuse it by themselves
	// (before_start_refusal, api.tmpl.h).
	if (const std::string why = stream_before_start_message<node>(fm);
		!why.empty())
	{
		print_error(code::invalid_argument, why);
		return true;
	}
	return false;
}

/** @internal @copydoc repl_evaluator::overflow_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::overflow_cmd(const tt& n) {
	const bool off = (bool)(n | tau_parser::overflow_directive
		| tau_parser::overflow_mode | tau_parser::overflow_off);
	if (off && pack_widening_active<node>()) {
		print_error(code::invalid_argument, "`overflow off` cannot be used "
			"while the option bv-widening is true, which widens the "
			"arithmetic by itself. Turn it off with `set bv-widening off`, "
			"or keep `overflow on`");
		return;
	}
	opt.overflow_off = off;
	arith_overflow_off = off;
	out << "overflow: " << (off ? "off" : "on") << "\n";
}

/** @internal @copydoc repl_evaluator::rounding_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::rounding_cmd(const tt& n) {
	opt.rounding = rounding_directive_mode<node>(n.value());
	rounding_mode = opt.rounding;
	out << "rounding: " << rounding_mode_name(opt.rounding) << "\n";
}

/** @internal @copydoc repl_evaluator::overflow_widening_guard @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::overflow_widening_guard() {
	if (!opt.overflow_off || !pack_widening_active<node>()) return;
	print_error(code::invalid_argument, "the option bv-widening cannot be "
		"on under `overflow off`, which types the widths itself; it is "
		"off again. Write `overflow on` first");
	auto off = idni::options().set_text("bv-widening", "false");
	off.print_pending();
}

/** @internal @copydoc repl_evaluator::explicit_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::explicit_cmd(const tt& n, bool as_valid) {
	// the argument as written: a forward reference is still one there
	tref arg = n[1].get();
	// the argument after type inference, for the type of its constants
	tref inferred = nullptr;
	if (current_->written) {
		const auto& c = tau::get(tau::get(current_->written).first());
		if ((c.is(tau::explicit_cmd) || c.is(tau::explicit_valid_cmd))
			&& c.children_size() > 1) {
			arg = c.child(1);
			inferred = n[1].get();
		}
	}
	if (tau::get(arg).is(tau::history)) {
		auto v = history_read_now(tt(arg));
		if (!v) { error = true; return; }
		// over finite traces the formula as it was typed, whose reads past
		// the end say themselves what they say there
		arg = ltl_finite_routing() ? entry_now(v.value().second).as_typed()
			: v.value().first->get();
		inferred = nullptr;
	}
	// a call of a definition, stored in the session or not, is refused
	// (rewrite_explicit_time)
	auto res = rewrite_explicit_time<node>(arg, as_valid, inferred);
	if (!res.has_value()) { fail(res); return; }
	out << early_time_str<node>(res.value()) << "\n";
}

template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::dispatch(const tt& command) {
	const auto kind = command | tt::nt;
	auto convert = [&](result<tref> (*fn)(tref)) -> tref {
		const tref value = get_any(command[1].get());
		return value ? expression_result(fn(value)) : nullptr;
	};
	switch (kind) {
	case tau::clear_cmd:
		if (front) front->clear();
		break;
	case tau::help_cmd:           help_cmd(command); break;
	case tau::version_cmd:        version_cmd(); break;
	case tau::get_cmd: case tau::set_cmd: case tau::enable_cmd:
	case tau::disable_cmd: case tau::toggle_cmd:
		option_cmd(command, kind);
		if (kind != tau::disable_cmd && kind != tau::get_cmd)
			overflow_widening_guard();
		break;
	case tau::overflow_cmd:       overflow_cmd(command); break;
	case tau::rounding_cmd:       rounding_cmd(command); break;
	case tau::history_list_cmd:   history_list_cmd(); break;
	case tau::history_print_cmd:  history_print_cmd(command); break;
	case tau::history_store_cmd:
		// Only the spelling distinguishes "help nonexistent" from a product.
		// The entry is made by eval_cmd, where a limit can still discard it.
		if (const auto note = stored_line_note(current_->text); !note.empty())
			print_warning(note);
		break;
	case tau::run_cmd:            run_cmd(command); break;
	case tau::stop_cmd:           stop_cmd(); break;
	case tau::memory_cmd:         memory_cmd(); break;
	case tau::solve_cmd:
	case tau::lgrs_cmd:           solve_cmd(command); break;
	case tau::subst_cmd:          return subst_cmd(command);
	case tau::inst_cmd:           return inst_cmd(command);
	case tau::sat_cmd: case tau::unsat_cmd: case tau::valid_cmd:
	case tau::realizable_cmd: case tau::unrealizable_cmd: case tau::ltl_cmd:
		return verdict_cmd(command);
	case tau::unrealizable_core_cmd:
	case tau::explain_cmd:        unrealizable_core_cmd(command); break;
	case tau::normalize_cmd:
	case tau::qelim_cmd: {
		tref v = get_any(command[1].get());
		if (!v || reject_unsupported_spec(v)) return nullptr;
		if (kind == tau::qelim_cmd)
			return expression_result(tau_api::eliminate_quantifiers(v));
		v = unwrap_term(v);
		if (tau::get(v).is(tau::bf)) return expression_result(tau_api::normalize_term(v));
		if (tau::get(v).is(tau::wff)) return expression_result(tau_api::normalize_formula(v));
		return nullptr;
	}
	case tau::onf_cmd:
		// Only the formula is applied. The variable stays as parsed.
		if (tref v = get_any(command[2].get()))
			return expression_result(tau_api::onf(v, command[1].get()));
		return nullptr;
	case tau::dnf_cmd:            return convert(tau_api::dnf);
	case tau::cnf_cmd:            return convert(tau_api::cnf);
	case tau::nnf_cmd:            return convert(tau_api::nnf);
	case tau::pnf_cmd:            return convert(tau_api::pnf);
	case tau::mnf_cmd:            return convert(tau_api::mnf);
	case tau::def_rr_cmd:         def_rr_cmd(command); break;
	case tau::def_list_cmd:       def_list_cmd(); break;
	case tau::def_print_cmd:      def_print_cmd(command); break;
	case tau::def_input_cmd:
	case tau::def_output_cmd:
	case tau::def_type_cmd:       declaration_cmd(command); break;
	case tau::subformulas_cmd:    subformulas_cmd(command); break;
	case tau::select_cmd:         return select_cmd(command);
	case tau::whatis_cmd:         return whatis_cmd(command);
	case tau::explicit_cmd:       explicit_cmd(command, false); break;
	case tau::explicit_valid_cmd: explicit_cmd(command, true); break;
	case tau::reset_cmd:          reset_cmd(); break;
	case tau::comment:            break;
	default:
		out << std::endl;
		print_error(code::invalid_argument, "Unknown command");
	}
	return nullptr;
}

/** @internal @copydoc repl_evaluator::eval_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
int repl_evaluator<BAs...>::eval_cmd(const tt& command,
	std::chrono::steady_clock::duration read)
{
	const auto kind = command | tt::nt;
	// Recovery must stay available after a limit. Listings of stored
	// expressions are bounded since their texts can dwarf their trees.
	const bool control = is<node>(command.value(), {
		tau::quit_cmd, tau::clear_cmd, tau::help_cmd, tau::version_cmd,
		tau::get_cmd, tau::set_cmd, tau::enable_cmd, tau::disable_cmd,
		tau::toggle_cmd, tau::reset_cmd, tau::comment, tau::stop_cmd, tau::memory_cmd });
	auto& defs = definitions<node>::instance();
	// An embedded declaration belongs to this command. Standalone
	// declarations check their names first.
	if (kind != tau::def_input_cmd && kind != tau::def_output_cmd) {
		auto& ctx = *defs.get_io_context();
		bool fresh = false;
		for (tref d : command.value_tree().select_all([](tref x) {
			return is<node>(x, { tau::input_def, tau::output_def }); }))
			fresh |= ctx.declare(tau::get(tau::variable,
				tau::get(tau::io_var, tau::get(d).first())));
		if (fresh) tau::clear_caches();
	}

	// A run charges the reading to its first step or setup. Each step
	// opens its own scope. Other commands share one with all their calls.
	count_tree_store<node>();
	std::optional<limits_reading> reading;
	std::optional<limits_scope> limited;
	if (!control) {
		if (!clear_left_after_limit<node>()) {
			print_error(code::runtime_error, limit_message(limit_kind::memory));
			return 0;
		}
		reading.emplace(read);
		if (kind != tau::run_cmd) {
			limited.emplace();
			limits().boundary_clears = true;
		}
	}
	limit_kind stopped = limited ? limits_scope::reached() : limit_kind::none;
	const bool error_before = std::exchange(error, false);
#ifdef DEBUG
	if (opt.debug_repl) {
		// An option's value can be a secret.
		if (kind == tau::set_cmd)
			out << "tree: set_cmd (the value is not shown)\n\n";
		else command.value_tree().print_tree(out << "tree: ") << "\n";
	}
#endif // DEBUG
	// A command can temporarily register local or folded definitions.
	// Only a definition or reset changes the session's rule table.
	struct local_rules_guard {
		definitions<node>& defs;
		std::optional<typename definitions<node>::rules_snapshot> saved;
		~local_rules_guard() { if (saved) defs.restore_rules(std::move(*saved)); }
	} rules{ defs, {} };
	if (kind != tau::def_rr_cmd && kind != tau::reset_cmd) rules.saved = defs.save_rules();

	std::optional<history_answer> answer;
	if (stopped == limit_kind::none) try {
		const scoped_value source{ division_source, current_->written };
		if (kind == tau::quit_cmd) return out << "Quit.\n", 1;
		if (tref value = dispatch(command)) answer = answer_of(command, value);
		else if (kind == tau::history_store_cmd) answer = answer_of(command);
		// A solver can finish between polls. Formatting the answer also counts.
		if (limited) check_limits();
	} catch (const limit_reached& e) { stopped = e.kind; }
	catch (const std::bad_alloc&) { stopped = limit_kind::memory; }
	catch (...) {
		if (!handling_sat_solver_out_of_memory()) throw;
		stopped = limit_kind::memory;
	}
	if (stopped == limit_kind::none && limited) stopped = limits_scope::reached();
	// Cleanup and publication run outside the limits.
	limited.reset();
	reading.reset();
	auto discard = [&] {
		answer.reset();
		if (kind == tau::run_cmd) finish_running();
	};
	if (stopped != limit_kind::none) {
		// An API call can already have printed the limit.
		if (!error) print_error(code::runtime_error, limit_message(stopped));
		err.flush();
		discard();
		leave_caches_after_limit<node>(stopped);
	}
	error = error || error_before;
	// The api reports a full bdd node table itself; this catches work that
	// reaches the bdds around it.
	if (take_bdd_node_table_exhausted<node>()) {
		print_error(code::runtime_error, messages::bdd_node_table_exhausted);
		discard();
	}
	// A solver query past its time budget: the budget is the answer.
	if (auto m = take_time_budget_exhausted(); !m.empty()) {
		error = true;
		tau::clear_caches();
		hide_superseded_unknowns(pending_report());
		pending_report().append(take_time_budget_report());
		pending_report().error(code::solver_error, m);
		discard();
	}
	// the reports of work that had no answer to carry them
	take_pending_report().print_pending(err);
	if (!answer) return 0;
#ifdef DEBUG
	if (opt.debug_repl) tau::get(answer->entry.value).print_tree(out << "result tree: ") << "\n";
#endif // DEBUG
	history_store(std::move(*answer));
	return 0;
}

/** @internal @copydoc repl_evaluator::repl_evaluator @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
repl_evaluator<BAs...>::repl_evaluator(options opt, std::ostream& out,
	std::ostream& err): out(out), err(err), opt(opt)
{
	bind_repl_options();
	TC.set(this->opt.colors);
	logging::set_filter(this->opt.severity);
	if (this->opt.experimental) out << "\n!!! Experimental features "
		"enabled (expect unstable behavior) !!!\n\n";
	tau_api::set_charvar(this->opt.charvar);
	definitions<node>::instance().as_typed = true; // register_session_defs
	// console input streams resolve through the REPL cycle, never blocking
	definitions<node>::instance().get_io_context()->console_input_factory =
		[](const std::string&) {
			return std::make_shared<repl_pending_input_stream>();
		};
}

template <typename... BAs>
requires BAsPack<BAs...>
repl_evaluator<BAs...>::~repl_evaluator() {
	// the mode is the process's: a later parse outside this session reads
	// with the default
	arith_overflow_off = !overflow_on_by_default;
	rounding_mode = float_core::rounding::even;
	definitions<node>::instance().as_typed = false;
	auto& repo = idni::options();
	// the unbind leaves the last field value, which the reset clears, so a
	// later evaluator starts from its own options
	for (auto name : bound_options) {
		repo.unbind(name);
		repo.reset_option(name).report().print_pending(err);
	}
}

/** @internal @copydoc repl_evaluator::bind_repl_options @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::bind_repl_options() {
	auto& repo = idni::options();
	result<void> res;
	// a bind that reports a bad stored value still binds the field
	auto bind = [&](std::string_view name, auto&& bound) {
		res.merge(std::move(bound));
		bound_options.push_back(name);
	};
	if (res.merge_ok(repo.declare(tau_cli_option_set))) {
		bind("status", repo.bind("status", opt.status));
		bind("error-quits", repo.bind("error-quits", opt.error_quits));
		bind("color", repo.bind("color", opt.colors,
			[this] {
				TC.set(opt.colors);
				tau_api::set_colors(opt.colors);
			}));
		bind("charvar", repo.bind("charvar", opt.charvar,
			[this] { api<node>::set_charvar(opt.charvar); }));
		bind("benchmarks", repo.bind("benchmarks", opt.print_benchmarks));
#ifdef DEBUG
		bind("debug", repo.bind("debug", opt.debug_repl));
#endif // DEBUG
		bind("severity", repo.bind("severity", opt.severity,
			severity_codec{},
			[this] { logging::set_filter(opt.severity); }));
		bind("experimental", repo.bind("experimental", opt.experimental));
		// library fields that main() sets for a spec file, so `set` by
		// name reaches them in a session
		bind("highlighting", repo.bind("highlighting",
			pretty_printer_highlighting));
		bind("indenting", repo.bind("indenting", pretty_printer_indenting));
		bind("print-types", repo.bind("print-types",
			pretty_printer_all_types));
	}
	res.report().print_pending(err);
}

/** @internal @copydoc repl_evaluator::reprompt @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::reprompt() {
	std::stringstream ss;
	if (pending) {
		// pending->label already ends with one trailing space
		ss << (error ? TC_ERROR : TC_PROMPT) << pending->label
			<< TC.CLEAR();
	} else {
		if (opt.status) {
			std::stringstream status;
			if (H.size()) status << " " << TC_STATUS_OUTPUT << "%"
				<< H.size() << TC.CLEAR() << TC_STATUS;
			if (opt.severity != boost::log::trivial::info)
				status << " " << to_string(opt.severity);
			if (status.tellp()) ss << TC_STATUS << "["
				<< status.str() << " ]" << TC.CLEAR() << " ";
		}
		ss << (error ? TC_ERROR : TC_PROMPT) << "tau>" << TC.CLEAR()
			<< " ";
	}
	// Lines after the first of an incomplete input get "...> ", ending
	// where the prompt ends, so a line awaiting more input is visibly one.
	std::string prompt = ss.str();
	size_t width = 0;
	for (size_t i = 0; i < prompt.size(); ++i)
		if (prompt[i] == '\033')
			while (i < prompt.size() && prompt[i] != 'm') ++i;
		else ++width;
	std::stringstream cs;
	cs << std::string(width > 5 ? width - 5 : 0, ' ') << TC_PROMPT << "...>"
		<< TC.CLEAR() << " ";
	if (front) front->set_prompt(prompt),
		front->set_continuation_prompt(cs.str());
}

/** @internal @copydoc repl_evaluator::eval @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
idni::diagnostics::result<int> repl_evaluator<BAs...>::eval(
	const std::string& src)
{
	if (input_started_) return eval_line(src);
	std::string text = src;
	term::drop_utf8_bom(text);
	input_started_ = true;
	auto r = eval_line(text);
	// The first command may take several lines.
	input_started_ = !(r.has_value() && r.value() == 2);
	return r;
}

template <typename... BAs>
requires BAsPack<BAs...>
result<int> repl_evaluator<BAs...>::eval_line(const std::string& src, bool given_by_name) {
	// Independent API calls must regain the process modes after this line.
	overflow_mode_scope session_mode(opt.overflow_off);
	rounding_mode_scope session_rounding(opt.rounding);
	const scoped_value types{ value_type_defs<node>, &type_defs };
	const scoped_value dynamic{ value_type_names, &names };
	// Ctrl-C ends the command, or the step of a run, beside what ends it
	// for the caller. An inner line finds the two put together.
	if (const auto* given = limits_of_call(); given != &stoppable_) {
		stoppable_ = given ? *given : call_limits{};
		// two pointers: a copy allocates nothing
		if (front) stoppable_.interrupted = [this, given] {
			return front->stop_requested()
				|| (given && given->interrupted && given->interrupted()); };
	}
	const call_limits_scope by_key(stoppable_);
	clear_left_after_limit<node>();
	const std::string answered = std::exchange(answered_, {});
	if (!run_abort_ && !answered.empty() && src.starts_with(answered)) {
		auto r = eval(src.substr(answered.size()));
		if (r.has_value() && r.value() == 2) answered_ = answered + answered_;
		return r;
	}
	const std::string unfinished = std::exchange(incomplete_, {});
	// The line behind src[0, end) does not continue it. Refuse the unfinished
	// text once, then skip it on continuations.
	auto end_unfinished = [&](size_t end) {
		const bool asked = pending.has_value();
		auto r = eval_whole(src.substr(0, end));
		if (!r.has_value() || r.value() != 0 || (asked && !pending)) return r;
		r = eval(src.substr(end + 1));
		if (r.has_value() && r.value() == 2) answered_ = src.substr(0, end + 1);
		return r;
	};
	auto finish_line = [&](int status, bool prompt = true) {
		if (status == 2) {
			incomplete_ = src;
			return result<int>(2);
		}
		out << "\n", out.flush();
		if (error && opt.error_quits) status = 1;
		if (status == 0 && prompt) reprompt();
		return result<int>(status);
	};
	if (!pending) {
		error = false;
		if (!unfinished.empty() && src.starts_with(unfinished + "\n"))
			continued_ = unfinished.size() + 1;
		const int status = eval_commands(src);
		return std::exchange(continued_, 0) == src.npos
			? end_unfinished(unfinished.size()) : finish_line(status);
	}

	// A named line starts a new value even after an unfinished one.
	const size_t end = run_abort_ ? std::string::npos : src.rfind('\n');
	if (end != std::string::npos) {
		const std::string last = src.substr(end + 1);
		if (auto line = read_named_input_line(last);
			line && console_input_type(line->stream))
				return end_unfinished(end);
	}
	// A script can supply a step's inputs in any order.
	const bool value_prompt = pending->kind == pending_request::stream_value;
	auto line = run_abort_ ? std::nullopt : read_named_input_line(src);
	if (auto type = line ? console_input_type(line->stream) : std::nullopt) {
		if (value_prompt && pending->name == line->stream
			&& pending->time_point == line->step)
			return eval_line(line->value, true);
		if (stream_value_incomplete(line->value, *type)) return finish_line(2);
		read_history_refs(*type && is_tau_type<node>(*type), line->value);
		running->named.keep(std::move(*line));
		if (!value_prompt) return eval("");
		reprompt();
		return result<int>(0);
	}
	// A named q is data. Decide before asking for continuation lines,
	// since quit can also begin a tau formula.
	const bool stop = run_abort_ || (!given_by_name && (value_prompt
		? ends_the_run<node>(src, pending->type_tree) : is_quit_answer(src)));
	if (!stop && value_prompt && stream_value_incomplete(src, pending->type_tree))
		return finish_line(2);
	auto req = *pending;
	pending.reset();
	error = run_abort_ = false;
	line_streams streams{ *this };
	if (stop) {
		finish_running();
		return finish_line(0);
	}
	if (value_prompt) {
		const bool updates = req.type_tree && is_tau_type<node>(req.type_tree);
		auto update = updates ? previewed_update(src) : std::nullopt;
		const bool preview = running && update.has_value();
		std::string value = std::move(update).value_or(src);
		if (!read_history_refs(updates, value)) {
			pending = req;
			error = true;
			return finish_line(0);
		}
		take_value(req, std::move(value), preview);
		if (!preview) answer_ = src;
	} else if (running && src.find_first_not_of(" \t\r\n") != std::string::npos) {
		// At a continuation prompt a nonempty answer supplies the next read.
		if (running->interp.reads_typed()) running->kept.push_back(src);
		else print_warning(messages::typed_for_no_input,
			{{label::value, truncate_for_message(src)}});
	}
	if (running && running->preview) continue_preview();
	else if (value_prompt) continue_running(req);
	// No answer gives a step the row its file does not have.
	else if (running && !running->interp.file_without_row().empty()) reprompt(req);
	else continue_running();
	if (take_bdd_node_table_exhausted<node>()) {
		print_error(code::runtime_error, messages::bdd_node_table_exhausted);
		finish_running();
	}
	return finish_line(0, !pending);
}

template <typename... BAs>
requires BAsPack<BAs...>
int repl_evaluator<BAs...>::eval_commands(const std::string& src) {
	// The parser would silently stop at a NUL. Count characters for the column.
	if (const size_t nul = src.find('\0'); nul != std::string::npos) {
		const size_t bol = src.rfind('\n', nul);
		const size_t line = 1 + static_cast<size_t>(std::count(src.begin(),
			src.begin() + static_cast<std::ptrdiff_t>(nul), '\n'));
		const size_t col = 1 + characters_in(src,
			bol == std::string::npos ? 0 : bol + 1, nul);
		print_error(code::parse_error, "a command holds a NUL byte",
			{{label::line, line}, {label::col, col}});
		return 0;
	}
	// Only the grammar knows which periods separate commands.
	using clock = std::chrono::steady_clock;
	const auto reading = clock::now();
	auto deadline = [&](clock::time_point start) {
		reading_deadline_ = time_limit_param
			? std::optional(start + std::chrono::seconds(std::min(time_limit_param, time_limit_max)))
			: std::nullopt;
	};
	deadline(reading);
	auto line = parse_cli(src);
	if (!line.root) return error ? 0 : 2;
	const size_t count = line.commands.size();
	if (count < 2 && line.refs.empty()) {
		line_streams streams{ *this };
		const int status = run_command(std::move(line), src, src, 0, reading, streams.before);
		streams.complete = status != 2;
		return status;
	}

	auto expanding = clock::now();
	const auto read = expanding - reading;
	std::vector<size_t> lengths;
	for (const auto& [b, e] : line.commands) lengths.push_back(e - b);
	const long double total = reading_total(lengths, count);
	// Each command sees declarations anywhere on the line, and the modes,
	// definitions, streams and history left by its predecessors.
	const scoped_value whole{ whole_input_, true };
	const scoped_value names_scope{ line_names_, {} };
	line_names_.add(src);
	line_streams streams{ *this };
	int status = 0;
	for (size_t i = 0; i < count; ++i) {
		// Charge the share of the first pass under the limit in force now.
		const auto start = expanding - reading_share(read, lengths, i, count, total);
		deadline(start);
		const auto [b, e] = line.commands[i];
		if (count == 1 && !b && e == src.size() && line_names_.streams.empty()
			&& line_names_.types.empty() && line_names_.definitions.empty())
			status = run_command(std::move(line), src, src, b, start, streams.before);
		else {
			const std::string cmd = src.substr(b, e - b);
			status = run_command(parse_cli(cmd), cmd, src, b, start, streams.before);
		}
		// Ctrl-C leaves the rest of the line, too.
		if (status == 1 || (error && opt.error_quits)
			|| (front && front->stop_requested())) break;
		expanding = clock::now();
	}
	return status;
}

/** @internal @copydoc repl_evaluator::run_command @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
int repl_evaluator<BAs...>::run_command(parsed_cli parsed,
	const std::string& given, const std::string& line, size_t at,
	std::chrono::steady_clock::time_point start, stream_types_before& before)
{
	if (!parsed.root) return error ? 0 : 2;
	const typename definitions<node>::reader read_with =
		[this](tref text) { return definitions_for(text); };
	typename definitions<node>::reading_scope reading_defs(
		rr_defs.empty() ? nullptr : &read_with);
	subtree_map<node, arithmetic_modes> modes;
	for (const auto& stored : rr_defs) {
		const tref d = stored.session_def()->get();
		if (needs_term_types<node>(tau::get(d).second())
			&& (leaves_type_open<node>(d) || body_needs_types<node>(d)))
			modes.emplace(tau::get(d).first(), stored.arithmetic);
	}
	const scoped_value settings{ session_arithmetic<node>, &modes };
	command_input input{ line, at };
	const scoped_value previous{ current_, &input };
	// A finite read warns once across parsing and evaluation, that of the
	// entries included.
	finite_trace_warned().clear();
	// An edit or inspection needs the same quantifiers when reading
	// the command as when replacing or showing part of its formula.
	std::optional<quantified_values_as_written_scope> as_written;
	if (parsed.kind == tau::subst_cmd || parsed.kind == tau::inst_cmd
		|| parsed.kind == tau::select_cmd || parsed.kind == tau::subformulas_cmd
		|| parsed.kind == tau::whatis_cmd) as_written.emplace();
	std::string rewritten;
	if (!expand_formula_history_refs(parsed, given, rewritten, false)) return 0;
	if (!rewritten.empty()) {
		input.begin.reset(); // the new offsets are no places in the line
		parsed = parse_cli(rewritten);
		if (!parsed.root) return 0;
	}
	// A question after H starts beyond step zero. Check T here and
	// decide the original two texts together in realizable_after.
	input.after = std::move(parsed.after);
	if (input.after) {
		rewritten = input.after->negated ? "unrealizable T" : "realizable T";
		parsed = parse_cli(rewritten);
		if (!parsed.root) return 0;
	}
	// Marks of reads before step zero belong to this command alone.
	zero_open_marks.clear();
	// Whether this command is refused, and not one before it.
	struct refusal_scope {
		bool& refused;
		stream_types_before saved;
		const bool earlier = std::exchange(refused, false);
		typename definitions<node>::types_scope types{};
		~refusal_scope() {
			// A rule can fail validation after its streams and formals
			// have been recorded. Restore them together.
			types.kept = !refused;
			if (refused) {
				auto& defs = definitions<node>::instance();
				*defs.get_io_context() = std::move(saved.io);
				defs.set_global_scope(std::move(saved.scope));
			}
			refused = refused || earlier;
		}
	} command{ error, save_stream_types() };
	second_order::hemi_graphs images;
	const scoped_value capture{ second_order::asked_hemis,
		parsed.kind == tau_parser::solve_cmd ? &images : nullptr };
	const std::string& src = rewritten.empty() ? given : rewritten;
	tref cli = make_cli(parsed, src, command.saved);
	// Resolve direct references before storing any answer could change
	// what % means. `history` shows an entry as it stands.
	if (cli) for (tref h : tau::get(cli).select_all(is<node, tau::history>))
		if (const auto pos = history_retrieve(tt(h), true)) {
			input.entries.push_back(*pos);
			if (parsed.kind != tau_parser::history_print_cmd
				&& !read_entry_now(*pos)) { cli = nullptr; break; }
			if ((parsed.kind == tau_parser::select_cmd || parsed.kind == tau_parser::whatis_cmd)
				&& entry_now(*pos).operations) input.operators = entry_now(*pos).to_read->get();
		}
	for (size_t pos : input.references())
		input.calls.insert(H[pos].calls.begin(), H[pos].calls.end());
	const auto read = std::chrono::steady_clock::now() - start;
	// Parsing builds the BDDs of sbf constants.
	if (take_bdd_node_table_exhausted<node>()) {
		cli = nullptr;
		print_error(code::runtime_error, messages::bdd_node_table_exhausted);
	}
	if (!cli) {
		const bool refused = error || command.earlier;
		if (refused) zero_open_marks.clear();
		return refused ? 0 : 2;
	}
	// A run can collect trees while the command still needs its inputs.
	const htref pin = tau::geth(cli);
	const htref written = input.written ? tau::geth(input.written) : htref{};
	const htref typed = input.before_shift ? tau::geth(input.before_shift) : htref{};
	const htref texts = input.with_texts ? tau::geth(input.with_texts) : htref{};
	const htref syntax = input.operators ? tau::geth(input.operators) : htref{};
	const auto cmd = tt(cli) | tau::cli_command;
	if (!cmd) { zero_open_marks.clear(); return 0; } // blank line
	const auto body = cmd | tt::only_child;
	const size_t nt = body | tt::nt;
	const bool declaration = nt == tau::def_input_cmd || nt == tau::def_output_cmd;
	auto& defs = definitions<node>::instance();
	auto& ctx = *defs.get_io_context();
	if (nt == tau::def_rr_cmd || declaration) {
		add_stream_names(ctx, body.value(), input.streams);
		add_stream_names(ctx, input.written, input.streams);
	}
	auto named = before.kept;
	named.insert(input.streams.begin(), input.streams.end());
	note_streams_read_as_default(cli, src, named);
	const typed_text_scope about(input.text, &is_declared_stream<node>);
	int quit = eval_cmd(body, read);
	// Under tau -e no console value follows. End a waiting run before
	// another run writes or a stop hides the missing value.
	if (no_console_values_ && end_unanswerable_run() && opt.error_quits) quit = 1;
	// Never put the old session back after reset.
	if (nt == tau::reset_cmd) before = save_stream_types();
	else if (!error) {
		if (!declaration) {
			ctx.declared = std::move(command.saved.io.declared);
			ctx.adt_streams = std::move(command.saved.io.adt_streams);
		}
		if (nt != tau::def_rr_cmd)
			ctx.adt_formals = std::move(command.saved.io.adt_formals);
		if (!input.retired.empty()) {
			std::set<std::string> live;
			add_stored_stream_names(live);
			release_stream_names(ctx, *defs.get_global_scope(), input.retired, live);
		}
		before.kept.merge(input.streams);
	}
	zero_open_marks.clear();
	return quit;
}

/** @internal @copydoc repl_evaluator::save_stream_types @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
typename repl_evaluator<BAs...>::stream_types_before
	repl_evaluator<BAs...>::save_stream_types() const
{
	auto& defs = definitions<node>::instance();
	auto& ctx = *defs.get_io_context();
	stream_types_before before{ ctx,
		*defs.get_global_scope(), {}, {} };
	for (const auto& kv : before.scope)
		before.pins.push_back(tau::geth(kv.first));
	return before;
}

/** @internal @copydoc repl_evaluator::add_stored_stream_names @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::add_stored_stream_names(std::set<std::string>& names) {
	const auto& ctx = *definitions<node>::instance().get_io_context();
	for (const auto& d : io_defs) add_stream_names(ctx, d->get(), names);
	for (const auto& d : rr_defs) names.insert(d.streams.begin(), d.streams.end());
}

/// The first place of the stream @p name in the text @p src, with its index,
/// as in `o1[t-1]`; empty when the text writes a type for the stream
/// somewhere (`o1[0]:sbf`) or does not name it.
inline std::string stream_written_without_type(const std::string& src,
	const std::string& name)
{
	using declared_names_detail::in_word;
	std::string first;
	for (size_t at = src.find(name); at != std::string::npos;
		at = src.find(name, at + 1))
	{
		size_t end = at + name.size();
		if ((at && in_word(src[at - 1]))
			|| (end < src.size() && in_word(src[end]))) continue;
		if (end < src.size() && src[end] == '[') {
			end = src.find(']', end);
			if (end == std::string::npos) break;
			++end;
		}
		const size_t next = parse_hint_detail::skip_space(src, end);
		if (next < src.size() && src[next] == ':'
			&& (next + 1 == src.size() || src[next + 1] != '='))
				return {};
		if (first.empty()) first = src.substr(at, end - at);
	}
	return first;
}

/** @internal @copydoc repl_evaluator::note_streams_read_as_default @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::note_streams_read_as_default(tref cli,
	const std::string& src, const std::set<std::string>& kept)
{
	const size_t standard = default_type_id<node>();
	std::map<std::string, size_t> types;
	auto collect = [&](tref v) {
		const auto& t = tau::get(v);
		if (!t.is(tau::variable) || !is_io_var<node>(v)) return true;
		// one that the line leaves without a type gets the default one
		// when its command runs
		const size_t type = t.get_ba_type();
		types.emplace(get_var_name<node>(v), type
			&& !is_untyped<node>(type) ? type : standard);
		return true;
	};
	pre_order<node>(cli).visit_unique(collect);
	if (types.empty()) return;
	std::set<std::string> session = kept;
	add_stored_stream_names(session);
	for (const auto& [name, type] : types) {
		if (is_reserved_stream_name(name) || session.contains(name)) continue;
		if (type != standard) {
			earlier_stream_types_[name] = type;
			continue;
		}
		const auto had = earlier_stream_types_.find(name);
		if (had == earlier_stream_types_.end()
			|| told_stream_types_.contains(name)) continue;
		const std::string written = stream_written_without_type(src, name);
		if (written.empty()) continue;
		auto name_of = [](size_t id) {
			return type_without_colon(ba_types<node>::name_or_invalid(id));
		};
		const std::string was = name_of(had->second);
		told_stream_types_.insert(name);
		print_warning(name + " is read as " + name_of(standard)
			+ " here; in an earlier command it was " + was + " (declare it "
			"once, or write " + written + ":" + was + ")");
	}
}

/** @internal @copydoc repl_evaluator::forget_inferred_stream_types @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::forget_inferred_stream_types(
	const stream_types_before& before)
{
	auto& defs = definitions<node>::instance();
	auto& ctx = *defs.get_io_context();
	std::set<std::string> session;
	add_stored_stream_names(session);
	restore_stream_entries(ctx.layouts, before.io.layouts, [&](size_t root, bool saved) {
		const auto& name = dict(root);
		return session.contains(name) && saved != before.kept.contains(name);
	});
	// A declaration or definition keeps the new entry if still in
	// force. Other session streams keep their old entries. A run also
	// keeps its new internal streams for later input. Those of a verdict
	// expire here since a later verdict can reuse the name at another type.
	auto put_back = [&](auto& now, const auto& old, auto key) {
		restore_stream_entries(now, old, [&](const auto& k, bool saved) {
			tref v = key(k);
			if (!is_io_var<node>(v)) return !saved;
			const auto& name = get_var_name<node>(v);
			const bool internal = running && is_reserved_stream_name(name);
			if (before.kept.contains(name))
				return !saved && (internal || session.contains(name));
			return saved ? internal || session.contains(name)
				: internal && !old.contains(k);
		});
	};
	auto of_handle = [](const htref& h) { return h->get(); };
	put_back(ctx.types, before.io.types, of_handle);
	put_back(ctx.inputs, before.io.inputs, of_handle);
	put_back(ctx.outputs, before.io.outputs, of_handle);
	// get_global_scope() merges in the stream types kept above
	auto& scope = *defs.get_global_scope();
	put_back(scope, before.scope, [](tref t) { return t; });
}

/** @internal @copydoc repl_evaluator::eval_whole @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
idni::diagnostics::result<int> repl_evaluator<BAs...>::eval_whole(
	const std::string& src, bool console_values)
{
	whole_input_ = true;
	no_console_values_ = !console_values;
	auto r = eval(src);
	whole_input_ = false;
	no_console_values_ = false;
	return r;
}

/** @internal @copydoc repl_evaluator::end_unanswerable_run @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::end_unanswerable_run() {
	if (!pending || pending->kind != pending_request::stream_value)
		return false;
	// the prompt names the stream, its step and its type: `i1[0] : sbf := `
	std::string waiting = pending->label;
	if (auto e = waiting.rfind(":="); e != std::string::npos)
		waiting.erase(e);
	if (auto e = waiting.find_last_not_of(' '); e != std::string::npos)
		waiting.erase(e + 1);
	out.flush(); // the error follows the steps the run printed
	print_error(code::runtime_error, "the run waits for the value of a "
		"console input, which -e does not read: read the stream from a "
		"file (in file(...)), or run the specification as a file or in "
		"the REPL", {{label::value, waiting}});
	finish_running();
	return true;
}

/** @internal @copydoc repl_evaluator::end_input @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
idni::diagnostics::result<int> repl_evaluator<BAs...>::end_input(
	bool console_values)
{
	if (!incomplete_.empty()) {
		auto last = eval_whole(std::exchange(incomplete_, std::string{}));
		if (!running || !last.has_value() || last.value() != 0) return last;
	}
	// What waits for a read is read although the input ended, as in a run of a
	// specification file (interpreter::run_loop), while a step can be taken. Of
	// what no step has read the run says so, whatever it asks for now.
	auto waits = [&] {
		return running ? values_that_wait(running->kept, running->named,
			stream_pos(running->interp.time_point)) : std::string{};
	};
	std::string unread = waits();
	for (typename interpreter<node>::reads_to_come to_come; !unread.empty() && pending
		&& pending->kind == pending_request::continue_or_quit
		&& !running->interp.input_ended && to_come.any(running->interp);)
	{
		auto went_on = eval("");
		if (!went_on.has_value() || went_on.value() != 0) return went_on;
		if (std::string left = waits(); left != unread)
			unread = std::move(left), to_come = {};
	}
	if (!unread.empty()) {
		print_warning(messages::typed_and_not_read,
			{{label::value, truncate_for_message(unread)},
			{label::time_point, running->interp.time_point}});
		if (pending && pending->kind == pending_request::continue_or_quit)
			finish_running();
	}
	if (console_values || !end_unanswerable_run())
		return idni::diagnostics::result<int>(0);
	return idni::diagnostics::result<int>(opt.error_quits ? 1 : 0);
}

/** @internal @copydoc repl_evaluator::version_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::version_cmd() {
	out << full_version << "\n"
		<< "algebras: " << node::ba::types_joined() << "\n";
}

/** @internal @copydoc repl_evaluator::help_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::help_cmd(const tt& n) const {
	auto arg = n | tau::help_arg | tt::only_child;
	out << help_text(arg ? (arg | tt::nt) : tau::help_sym);
}

// Fixed topics are the same in every pack. Only the options, algebra
// names and families of commands with shared usage need formatting.
inline constexpr std::pair<size_t, const char*> fixed_help[] = {
	{ tau_parser::help_sym,
		"General commands:\n"
		"  help or h               print overview of available commands in Tau repl\n"
		"  quit or q               exit the Tau repl\n"
		"  version or v            print current version\n"
		"  clear or c              clear the screen\n\n"

		"Run command:\n"
		"  run or r                execute a Tau formula as a program\n"
		"  stop                    clear the stored run session\n"
		"  memory                  print the current run session's memory (variable-to-value map)\n"
		"  ltl                     show how Tau reached the verdict\n\n"

		"Logical procedures:\n"
		"  normalize or n          normalize a Tau expression\n"
		"  qelim                   eliminate non-temporal quantifiers in a Tau formula\n"
		"  sat                     check if a Tau formula is satisfiable\n"
		"  unsat                   check if a Tau formula is unsatisfiable\n"
		"  valid                   check if a Tau formula is valid\n"
		"  realizable              check if a Tau specification is realizable\n"
		"  unrealizable            check if a Tau specification is unrealizable\n"
		"  unrealizable_core       print a minimal unrealizable set of a specification's conjuncts\n"
		"  explain                 explain why a Tau specification is unrealizable\n"
		"  solve                   compute a satisfying assignment for the free variables and functions in a Tau formula\n"
		"  lgrs                    compute a LGRS for a given equation\n\n"

		"Normal form commands:\n"
		"  cnf                     convert a Tau expression to conjunctive normal form\n"
		"  dnf                     convert a Tau expression to disjunctive normal form\n"
		"  mnf                     convert a Tau expression to minterm normal form\n"
		"  nnf                     convert a Tau expression to negation normal form\n"
		"  onf                     convert a Tau formula to order normal form\n"
		"  pnf                     convert a Tau formula to prenex normal form\n\n"

		"History and definitions:\n"
		"  history or hist         show all Tau expressions stored in the repl history\n"
		"  definitions or defs     show the stored function and predicate definitions, types and IO streams\n"
		"  type                    define a type: another name of a type or a tuple type\n"
		"  reset                   reset the session and free unused memory\n\n"

		"Inspection commands:\n"
		"  whatis                  show the inferred type of a Tau expression\n"
		"  explicit                write the starts of earlier versions into a specification\n"
		"  explicit_valid          the same, reading the specification as valid does\n\n"

		"Substitution and instantiation command:\n"
		"  substitute, subst or s  substitute one or more Tau expressions in a Tau expression by others\n"
		"  instantiate, inst or i  instantiate a variable in a Tau expression with a Tau term\n\n"
		"Subformula selection:\n"
		"  subformulas             list the subformulas of a Tau expression, numbered\n"
		"  select                  store a subformula of a Tau expression, by its number, in the repl history\n\n"

		"Arithmetic:\n"
		"  overflow on             bitvector arithmetic wraps at the declared width (default for now)\n"
		"  overflow off            typed widths: no wrap, arithmetic gives a wider type\n\n"

		"Settings commands:\n"
		"  get                     show option values\n"
		"  set                     set option's value\n"
		"  enable                  enable option's value\n"
		"  disable                 disable option's value\n"
		"  toggle                  toggle option's value\n\n"

		"Examples:\n"
		"  help or h examples      show examples related to the Tau language syntax\n\n"

		"Type \'help <command>\' for more information about a specific command\n" },
	{ tau_parser::version_sym,
		"version prints the current Tau version\n" },
	{ tau_parser::quit_sym,
		"quit exits the Tau repl\n" },
	{ tau_parser::clear_sym,
		"clear clears the terminal screen\n\nusage:\n"
		"  clear or c              clears the terminal screen\n" },
	{ tau_parser::history_sym,
		"the history command shows all stored Tau expressions in the repl history\n\n"
		"  history or hist                 shows all stored Tau expressions\n"
		"  history or hist <repl_history>  shows the Tau expression stored at the specified repl history position\n"
		"  <tau> or <term>                 stores a Tau expression in the repl history at the latest position\n\n"
		"the repl history can be accessed in the following ways\n\n"
		"  %                       to retrieve the Tau expression stored at the latest position\n"
		"  %-<number>              to retrieve the Tau expression stored at the latest position minus <number>\n"
		"  %<number>               to retrieve the Tau expression stored at position <number>\n\n"
		"stored Tau expressions can be used wherever a command expects a Tau expression\n\n"
		"what is stored: a formula or term entered alone, and each result a command prints\n"
		"as %<number>: those of normalize, qelim, select, substitute, instantiate, the normal\n"
		"forms and whatis, and the T or F of sat, unsat, valid, realizable and unrealizable;\n"
		"solve, lgrs, run, ltl, explain, subformulas and unrealizable_core print without\n"
		"storing, and a definition is listed by definitions\n" },
	{ tau_parser::normalize_sym,
		"the normalize command normalizes a Tau expression, prints the result and\n"
		"saves it into the repl history\n\nusage:\n"
		"  normalize <rr>            normalizes the given tau formula with additional predicate and function definitions\n"
		"  normalize <tau>           normalizes the given tau formula\n"
		"  normalize <term>          normalizes the given term\n"
		"  normalize <repl_history>  normalizes the Tau expression stored at the specified repl history position\n" },
	{ tau_parser::qelim_sym,
		"the qelim command eliminates the non-temporal quantifiers, prints the result and\n"
		"saves it into the repl history; a quantifier it cannot eliminate stays in the\n"
		"result, and a warning names it and says why\n\nusage:\n"
		"  qelim <tau>             eliminates non-temporal quantifiers in the given tau formula\n"
		"  qelim <repl_history>    eliminates non-temporal quantifiers in the Tau formula stored at the specified repl history position\n" },
	{ tau_parser::subformulas_sym,
		"the subformulas command lists the distinct subformulas of a Tau expression, numbered from 1\n"
		"in the order they appear: the expression itself first, then each formula as it appears\n"
		"and the terms under a formula after it\n\nusage:\n"
		"  subformulas <tau>           lists the subformulas of the given tau formula\n"
		"  subformulas <term>          lists the subformulas of the given term\n"
		"  subformulas <repl_history>  lists the subformulas of the Tau expression stored at the specified repl history position\n\n"
		"the numbers are the ones the select command takes\n" },
	{ tau_parser::select_sym,
		"the select command stores one subformula of a Tau expression in the repl history and prints it\n\nusage:\n"
		"  select <n> <tau>            stores the n-th subformula of the given tau formula\n"
		"  select <n> <term>           stores the n-th subformula of the given term\n"
		"  select <n> <repl_history>   stores the n-th subformula of the Tau expression stored at the specified repl history position\n\n"
		"where <n> is the number the subformulas command prints for it; an <n> past the last\n"
		"subformula is an error naming how many there are\n\n"
		"a selection is a Tau expression like any other: with x = 0 && ex y (y = 0 && x = 1)\n"
		"at %1, 'select 5 %1' stores its quantified part at %2, 'qelim %' eliminates the\n"
		"quantifier of the selection and stores x = 1 at %3, and 'subst %1 [%2 / %]' puts\n"
		"the result back into the formula: x = 0 && x = 1\n\n"
		"a selected variable whose binder stays behind is free and prints as b1, b2, ...;\n"
		"subst and inst refuse to put it where a binder could capture it, except when\n"
		"putting back the selection it came from (the pattern holds it)\n" },
	{ tau_parser::ltl_sym,
		"ltl shows how Tau reached the verdict\n\nusage:\n"
		"  ltl <formula>           explain the verdict for a formula\n"
		"  ltl E != 0              explain nonemptiness of the set of programs E\n"
		"  ltl <repl_history>      explain the formula at the given history position\n\n"
		"The direct route shows the comparisons, game and available strategy.\n"
		"The LTL route shows the atoms and skeleton and, when available, the\n"
		"strategy automaton and edge checks. The output also describes execution.\n\n" },
	{ tau_parser::run_sym,
		"the run command executes a Tau formula as a program\n\n"
		"run chooses one program satisfying the formula. Starting at step 0, each step\n"
		"asks for the inputs it needs, then writes the outputs.\n\nusage:\n"
		"  run <tau>               execute the given Tau formula\n"
		"  run S                   for {S}:tau write the specification S without the braces\n"
		"  run <repl_history>      execute the Tau formula stored at the specified repl history position\n"
		"  run N steps <tau>       execute the given formula for up to N steps\n"
		"  run N steps             continue the stored run for up to N more steps\n"
		"  run                     continue the stored run (until it ends or needs input)\n"
		"  stop                    discard the stored run session\n"
		"  memory                  print the stored run session's current memory\n\n"
		"a new `run <tau>` replaces any stored session, unless it is refused; `run` /\n"
		"`run N steps` with no formula continue the stored one. `N step` (singular)\n"
		"also works.\n"
		"a step that fails, for instance on an output that cannot be written,\n"
		"ends the run and prints the error.\n\n"
		"at the prompt of a console input (`i1[0] : bv[8] := `) `q` or `quit` ends\n"
		"the run, unless the type of the stream reads the word as a value (an sbf\n"
		"variable). at `continue? [Enter]/[q]` an empty line runs the next step\n"
		"and `q` ends the run.\n\n"
		"at the prompt of an input of type tau, `preview <tau>` tells what the update\n"
		"would break if it were given there: the statements given so far that would no\n"
		"longer hold, and where. The other inputs of the step are asked for first, then\n"
		"the prompt comes back; the run stays as it is.\n\n" },
	{ tau_parser::stop_sym,
		"the stop command discards the stored run session\n\n"
		"a run started with `run N steps` keeps its session so that a later `run` or\n"
		"`run N steps` can continue it; stop clears that session\n\nusage:\n"
		"  stop                    discard the stored run session\n" },
	{ tau_parser::rounding_sym,
		"the rounding directive selects how the floating-point operations that follow it\n"
		"round a result their type does not hold\n\nusage:\n"
		"  rounding even           to nearest, ties to the even last digit (default)\n"
		"  rounding away           to nearest, ties away from zero\n"
		"  rounding up             toward plus infinity\n"
		"  rounding down           toward minus infinity\n"
		"  rounding zero           toward zero\n\n"
		"it holds from where it stands until the next rounding directive, on a line,\n"
		"in a specification and in a constant; reset restores the default. An\n"
		"operation keeps the mode it was written under\n" },
	{ tau_parser::overflow_sym,
		"the overflow directive selects the bitvector arithmetic of what follows it\n\nusage:\n"
		"  overflow on             arithmetic wraps at the width: {1}:bv[2] + {3}:bv[2] = 0\n"
		"  overflow off            typed widths: a sum is one bit wider than its widest\n"
		"                          operand, a product as wide as its operands together,\n"
		"                          nothing wraps, comparing different widths is a type\n"
		"                          error and every change of width is a written cast\n\n"
		"it holds from where it stands until the next overflow directive, on a line,\n"
		"in a session and in a specification file\n" },
	{ tau_parser::memory_sym,
		"the memory command prints the running interpreter's current\n"
		"memory: the variable-to-value map retained across `run` steps\n\nusage:\n"
		"  memory                  print the current run session's memory\n\n"
		"requires an active `run` session (start one with `run <tau>` or\n"
		"`run N steps <tau>`); prints a message instead of a map if none is active.\n"
		"also prints the number of bindings held, since the interpreter prunes\n"
		"memory entries no future step can read, so this count is expected to\n"
		"stay bounded as steps advance rather than grow without limit.\n\n" },
	{ tau_parser::lgrs_sym,
		"the lgrs command computes a LGRS for an equation\n\nusage:\n"
		"  lgrs <tau_eq>           computes a LGRS for a given equation\n"
		"  lgrs <repl_history>     computes a LGRS for the equation stored at the specified repl history position\n\n" },
	{ tau_parser::explicit_sym,
		"the explicit command prints a specification with the step each of its statements\n"
		"started at in earlier versions, its deepest lookback, written into it: a guard\n"
		"[t > k-1] or a forward shift of every stream offset.\n"
		"Decisions and runs now start at step 0. See Lookback initialization in the README.\n\nusage:\n"
		"  explicit <tau>           prints the given specification rewritten\n"
		"  explicit <repl_history>  prints the specification stored at the given history position rewritten\n\n"
		"explicit takes the formula as sat reads it, explicit_valid as valid does:\n"
		"by the statements of its negation.\n\n"
		"a formula that calls a definition (of the specification or stored,\n"
		"a recurrence too) is refused: expand the calls by hand, or write the\n"
		"formula without them\n" },
	{ tau_parser::reset_sym,
		"the reset command starts the REPL session afresh\n\n"
		"it stops a run in progress, clears the history, the definitions,\n"
		"the IO streams and the caches, and frees the tree nodes nothing\n"
		"uses any more; options keep the values they were set to\n\nusage:\n"
		"  reset                   resets the session\n" },
	{ tau_parser::unrealizable_core_sym,
		"the unrealizable_core command prints a set of the top-level conjuncts of a Tau\n"
		"specification that is already unrealizable (`always (A && B)` counts as `always A`\n"
		"and `always B`); none of them can be left out, unless a warning says that a check\n"
		"was not decided; it prints `realizable` when the specification is realizable\n\nusage:\n"
		"  unrealizable_core <tau>          prints the core of the given specification\n"
		"  unrealizable_core E != 0         asks for a core of the nonemptiness comparison on the set E of type tau\n"
		"  unrealizable_core <repl_history> prints the core of the specification at the given history position\n" },
	{ tau_parser::explain_sym,
		"the explain command says why a Tau specification is unrealizable: it prints the\n"
		"unrealizable core. When no trace satisfies it, the command\n"
		"reports `any inputs`. Otherwise it prints an environment strategy when available\n"
		"or explains why none can be displayed. A strategy from ltlsynt is a Moore\n"
		"machine over the named atoms.\n\nusage:\n"
		"  explain <tau>                    explains the given specification\n"
		"  explain E != 0                   explains why the set E of type tau is empty\n"
		"  explain <repl_history>           explains the specification at the given history position\n" },
	{ tau_parser::pnf_sym,
		"pnf converts a Tau formula to prenex normal form (PNF): its quantifiers are\n"
		"moved to its front, each with a name of its own, over a quantifier-free matrix.\n"
		"A quantifier cannot be moved over or out of always, sometimes or another\n"
		"temporal operator without changing the meaning, so for a formula with both\n"
		"pnf says so instead of giving a form.\n\nusage:\n"
		"  pnf <tau>               converts the given Tau formula to PNF\n"
		"  pnf <repl_history>      converts the Tau formula stored at the specified repl history position to PNF\n" },
	{ tau_parser::onf_sym,
		"onf converts a tau formula to order normal form (ONF) on the specified variable\n\nusage:\n"
		"  onf <var> <tau>           converts the given tau formula to ONF using <var>\n"
		"  onf <var> <repl_history>  converts the Tau formula stored at the specified repl history position to ONF using <var>\n" },
	{ tau_parser::subst_sym,
		"the substitute command substitutes one or more Tau expressions in a Tau expression by other Tau expressions\n\nusage:\n"
		"  substitute <input> '[' <match> / <replace> ']'\n"
		"  substitute <input> '[' <match> / <replace> , <match> / <replace> , ... ']'\n"
		"  substitute <input> '[' ... ']' '[' ... ']' ...\n\n"
		"where:\n"
		"  <input> is the Tau expression in which to replace\n"
		"  <match> is the Tau expression to be replaced in <input>\n"
		"  <replace> is the Tau expression that is replaced for <match>\n\n"
		"  Note that if <input> is of type term, <match> and <replace> must be of type term\n"
		"  In general <match> and <replace> must be of the same type, so either both term or tau\n\n"
		"  All pairs of a bracket group are applied simultaneously in a single pass over\n"
		"  its input: every <match> is found against the original expression and no pair's\n"
		"  <replace> is ever re-matched by another pair of the group, so\n"
		"  'substitute x & y [x / y, y / x]' swaps x and y\n"
		"  Repeating the same <match> in two pairs of one group is an error\n\n"
		"  Several bracket groups compose sequentially: each group is applied to the\n"
		"  previous group's result, so 'substitute a | c [a / b] [b / d]' chains a to d\n"
		"  while 'substitute a | c [a / b, b / d]' yields b | c\n\n"
		"  The result must remain well-typed: a <replace> whose type conflicts with the\n"
		"  matched context (a different base type, or a different bitvector width) is\n"
		"  rejected. An unannotated <replace> adopts the matched context's type\n"
		"  A <match> that does not occur in <input> is reported with a warning\n\n" },
	{ tau_parser::inst_sym,
		"instantiate replaces one or more variables in a Tau formula or term. Each\n"
		"replacement is a term.\n\nusage:\n"
		"  instantiate <input> '[' <variable> / <value> ']'\n"
		"  instantiate <input> '[' <variable> / <value> , <variable> / <value> , ... ']'\n"
		"  instantiate <input> '[' ... ']' '[' ... ']' ...\n\n"
		"where:\n"
		"  <input> is the Tau formula or term in which to substitute\n"
		"  <variable> is the variable to be instantiated\n"
		"  <value> is the Tau term to instantiate with\n\n"
		"  Pairs and bracket groups behave exactly as in the substitute command: the pairs\n"
		"  of one group are applied simultaneously, several groups compose sequentially,\n"
		"  and the same type safety and no-match reporting apply (see 'help subst')\n\n" },
	{ tau_parser::def_sym,
		"the definitions command shows the stored function and predicate definitions, types\n"
		"and input/output stream variables\n\nusage:\n"
		"  <tau_rec_relation>      defines a tau predicate\n"
		"  <term_rec_relation>     defines a tau function\n"
		"  <def_input_cmd>         defines an input stream variable\n"
		"  <def_output_cmd>        defines an output stream variable\n"
		"  <def_type_cmd>          defines a type (see 'help type')\n"
		"  definitions             lists all definitions present in repl\n"
		"  definitions <number>    prints predicate or function at specified position\n\n"
		"Examples defining stream variables and functions can be found by typing \'help examples\'\n" },
	{ tau_parser::type_sym,
		"a type statement names a type: another name of a type (an alias), or a tuple\n"
		"type of named members; it holds for the rest of the session, a later statement\n"
		"for the same name replaces it, and definitions lists it\n\nusage:\n"
		"  type <name> = <type>                        defines an alias\n"
		"  type <name> = {<member>: <type>, ...}       defines a tuple type\n"
		"  type <name> of (<parent>, ...) = {...}      a tuple type that has the members of its\n"
		"                                              parents first\n\n"
		"is may stand for = and / for of\n\n"
		"examples:\n"
		"  type byte = bv[8]                 then x:byte is x:bv[8]\n"
		"  type Point = {a: sbf, b: sbf}     then p:Point = q:Point is p.a = q.a && p.b = q.b\n" },
	{ tau_parser::examples_sym,
		"examples\n\n"
		"  # an input stream variable reads the console or a file\n"
		"  i1 : sbf := in console\n"
		"  i2 : tau := in file(\"inputs.in\")\n\n"
		"  # an output stream variable writes the console or a file\n"
		"  o1 : sbf := out console\n"
		"  o2 : tau := out file(\"outputs.out\")\n\n"
		"  # a function: its body is a term\n"
		"  rr1(x,y,z) := (x & y) | z\n"
		"  # a predicate: its body is a formula\n"
		"  rr2(x,y,z) := (x = 0 || y = 0) && z = 0\n\n"
		"  # using them: prints %1: ab|c, then %2: T, then the definitions\n"
		"  normalize rr1(a,b,c)\n"
		"  sat ex a, b, c rr2(a,b,c)\n"
		"  definitions\n\n"
		"  # a Boolean function of two arguments over sbf with one result\n"
		"  sat ex f:bf<sbf>[2->1] all x, y f(x,y) = x & y\n\n"
		"each line runs as it is printed, one line at a time; a # starts a comment\n\n" },
};

// The descriptions in each group start in the same column.
inline std::string help_row(std::string label, const std::string& description,
	size_t column = 26)
{
	label.insert(0, "  ");
	label.resize(std::max(column, label.size() + 1), ' ');
	return label + description + "\n";
}

/** @internal @copydoc repl_evaluator::help_text @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::string repl_evaluator<BAs...>::help_text(size_t nt) {
	// The session options of the repository, sorted by name, with their
	// help text; only the flags for enable, disable and toggle.
	auto option_rows = [](std::optional<option_kind> kind) {
		auto& repo = idni::options();
		std::string rows = "Available options:\n";
		for (const auto& name : session_option_names<node>(kind))
			rows += help_row(name, repo.find(name)->help, 32);
		return rows;
	};
	auto normal_form = [](const std::string& command, const std::string& form,
		const std::string& abbreviation, const std::string& language) {
		return command + " converts a Tau expression to " + form
			+ " normal form (" + abbreviation + ")\n\nusage:\n"
			+ help_row(command + " <term>", "converts the given term to " + abbreviation)
			+ help_row(command + " <tau>", "converts the given " + language
				+ " formula to " + abbreviation)
			+ help_row(command + " <repl_history>", "converts the Tau expression "
				"stored at the specified repl history position to " + abbreviation);
	};
	// The help on a command that prints T or F: @p meaning says what it asks of
	// a @p subject, @p sets are the usage lines before the one of the history.
	auto verdict = [](const std::string& command, const std::string& subject,
		const std::string& property, const std::string& noun,
		const std::string& meaning, const std::string& sets = "")
	{
		auto usage = [&](const std::string& argument, const std::string& checked) {
			return help_row(command + " " + argument, "checks the " + checked
				+ " for " + noun, std::max<size_t>(26, command.size() + 21));
		};
		return "the " + command + " command checks if a Tau " + subject + " is "
			+ property + " and if so prints T and else F\n\n" + meaning
			+ "a " + subject + " gets T or F, or an error that names why it gets "
				"none; the README lists the\ncases that are not decided (Known "
				"LTL limitations)\n\nusage:\n"
			+ usage("<rr>", "given tau formula with additional predicate and "
				"function definitions")
			+ usage("<tau>", "given tau formula") + sets
			+ usage("<repl_history>", "Tau formula stored at the specified repl "
				"history position");
	};
	switch (nt) {
	case tau::abs_history_sym: case tau::rel_history_sym: nt = tau::history_sym; break;
	case tau::explicit_valid_sym: nt = tau::explicit_sym; break;
	case tau::get_sym: return
		   "get                       prints all options and their values\n"
		   "get <option>              prints the value of the given option\n\n"
		   + option_rows(std::nullopt);
	case tau::set_sym: return
		   "set <option> [=] <value> sets option to value\n\n"
		   + option_rows(std::nullopt);
	case tau::enable_sym: return
		   "enable <option>           enables option\n\n"
		   + option_rows(option_kind::flag);
	case tau::disable_sym: return
		   "disable <option>          disables option\n\n"
		   + option_rows(option_kind::flag);
	case tau::toggle_sym: return
		   "toggle <option>           toggles option value\n\n"
		   + option_rows(option_kind::flag);
	case tau::solve_sym: return
		   "the solve command computes a single satisfying assignment for the free variables in a Tau formula\n\n"
		   "usage:\n"
		   "  solve [options] <tau>           computes a single satisfying assignment for the free variables in the Tau formula\n"
		   "  solve [options] <repl_history>  computes a single satisfying assignment for the free variables in the Tau formula stored at the specified repl history position\n"
		   "options:\n"
		   "  --min, --minimum                   computes a minimum solution of the system of equations\n"
		   "  --max, --maximum                   computes a maximum solution of the system of equations\n"
		   "  --<type>                           uses the specified type for the solution ("
		   + std::string(node::ba::types_joined()) + ")\n\n"
		   "solve gives one solution. An element receives a value and a function can receive\n"
		   "a definition in its arguments. lgrs gives a reproductive solution.\n"
		   "a name that is applied and has no definition is a function to solve for, with a\n"
		   "value in its arguments x1, x2, ...: solve all x:sbf f(x) = x' gives f(x1) := x1'\n"
		   "with an option, put the formula in parentheses: solve --min (x = y)\n\n";
	case tau::whatis_sym: return
		   "the whatis command shows the inferred type of a Tau expression\n\n"
		   "usage:\n"
		   "  whatis <tau>            shows the type of the given Tau expression\n"
		   "  whatis <term>           shows the type of the given term\n"
		   "  whatis <repl_history>   shows the type of the expression at the given history position\n\n"
		// the BA type names are whatever the configured pack holds
		   "type names: wff, bf, " + std::string(node::ba::types_joined()) + "\n";
	case tau::sat_sym: return verdict("sat", "formula",
		   "satisfiable", "satisfiability",
		   "sat asks whether one program can satisfy the formula for every input sequence.\n"
		   "It chooses the value of each <:x> at its depth before step 0 and can use inputs\n"
		   "only through the current step.\n"
		   "a free variable is refused: quantify it (ex x ...) or write <:x>\n"
		   "inputs under sometimes are read the same way (sat sometimes i1[t] = 1 is F)\n"
		   "a formula that reads t outside every temporal operator is refused as too open; write G (...) around it\n"
		   "a formula specifies from step 0: a conjunct with no future temporal operator, such as (a S b),\n"
		   "is read at step 0 only, with a warning; write G (...) around it to state it at every step\n")
		   + "  sat E != 0              checks whether the set of programs E, a term of type tau, is nonempty ({S}:tau is the set of\n"
		   "                          programs of S, ' its complement, & the intersection, | the union)\n"
		   "  sat S1 &&& -S2          checks whether the set of programs of a semantic expression is nonempty, as realizable\n"
		   "                          does: -S is the complement of the programs of S, &&& the intersection, ||| the union;\n"
		   "                          they combine whole specifications, at the top level only\n";
	case tau::valid_sym: return verdict("valid", "formula",
		   "valid", "validity",
		   "a tau formula is valid if no trace violates it: validity quantifies over traces, not over\n"
		   "an environment, so every input stream is read as an output (valid sometimes i1[t] = 1 is F)\n"
		   "a free variable is refused: quantify it (all x ...) or write <:x>\n")
		   + "  valid E = 1             checks whether every program belongs to the set E of type tau\n"
		   "                          {S}:tau is the set of programs of S, ' the complement of a set, & the intersection, | the union\n"
		   "  valid S1 ||| -S2        checks whether every program is in the set of a semantic expression (-, &&&, |||)\n";
	case tau::unsat_sym: return verdict("unsat", "formula",
		   "unsatisfiable", "unsatisfiability",
		   "unsat asks whether no program can satisfy the formula for every input sequence.\n"
		   "A program chooses constants before step 0 and can use inputs only through the\n"
		   "current step.\n"
		   "a free variable is refused: quantify it (ex x ...) or write <:x>\n",
		   "  unsat E != 0            checks whether the set E of type tau is empty\n");
	case tau::realizable_sym: return verdict("realizable", "specification",
		   "realizable", "realizability",
		   "a tau specification is realizable if there exists a winning system strategy that, for\n"
		   "every possible sequence of inputs, produces outputs whose trace satisfies the specification\n"
		   "(an always part at every step, a sometimes part at some step)\n",
		   "  realizable E != 0            checks whether the set E of type tau is nonempty. {S}:tau is the set of\n"
		   "                               programs of S, ' its complement, & the intersection, | the union\n")
		   + "  realizable <tau> after <values>  checks whether the formula has a program that starts after the steps whose\n"
		   "                               values are given, as in realizable G (o1[t] = o1[t-1]) after o1[0] = 1\n";
	case tau::unrealizable_sym: return verdict("unrealizable", "specification",
		   "unrealizable", "unrealizability",
		   "a tau specification is unrealizable if no system strategy exists that, for every possible\n"
		   "sequence of inputs, produces outputs whose trace satisfies the specification\n",
		   "  unrealizable E != 0            checks whether the set E of type tau is empty\n");
	case tau::dnf_sym: return normal_form("dnf", "disjunctive", "DNF", "Tau");
	case tau::cnf_sym: return normal_form("cnf", "conjunctive", "CNF", "Tau");
	case tau::nnf_sym: return normal_form("nnf", "negation", "NNF", "tau");
	case tau::mnf_sym: return normal_form("mnf", "minterm", "MNF", "tau");
	}
	for (const auto& [symbol, text] : fixed_help)
		if (nt == symbol) return text;
	return "no help available for this command; `help` lists the commands\n";
}

// undef terminal color macros valid only for this file
#undef TC_STATUS
#undef TC_STATUS_OUTPUT
#undef TC_ERROR
#undef TC_PROMPT
#undef TC_OUTPUT

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REPL_EVALUATOR_TMPL_H__
