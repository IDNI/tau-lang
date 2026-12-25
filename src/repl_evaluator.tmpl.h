// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__REPL_EVALUATOR_TMPL_H__
#define __IDNI__TAU__REPL_EVALUATOR_TMPL_H__

#include "repl_evaluator.h"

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

/** @internal @copydoc repl_evaluator::fail(const report&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::fail(const report& rep) const {
	prepare_for_print(rep);
	out.flush(); // the diagnostics follow the output written before them
	// the timings and counts print with the benchmarks only, as on a success
	if (opt.print_benchmarks) rep.print(err);
	else rep.print(idni::diagnostics::sinks{
		.error = &err, .warning = &err, .info = {} });
	error = true;
}

/** @internal @copydoc repl_evaluator::fail(const result<T>&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
template <typename T>
void repl_evaluator<BAs...>::fail(const result<T>& res) const {
	fail(res.report());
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

/** @internal @copydoc repl_evaluator::get_history_index @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<size_t> repl_evaluator<BAs...>::get_history_index(
	const tt& n, const size_t size, bool silent) const
{
	if (size == 0) {
		if (!silent) out << "history is empty\n";
		return {};
	}
	auto mem_type = n | tt::only_child | tt::nt;
	auto is_relative = (mem_type == tau::rel_history);
	auto mem_id = n | mem_type | tau::history_id;
	size_t idx = 0;
	if (mem_id) {
		const uint64_t n = mem_id.value_tree().get_num();
		// Narrow only after the full-width value provably fits; a
		// larger one reads as out of range on every target.
		idx = n <= std::numeric_limits<size_t>::max()
			? static_cast<size_t>(n)
			: std::numeric_limits<size_t>::max();
	}
	auto pos = history_position(is_relative, idx, size);
	if (!pos && !silent) {
		out << "history location " << TC_OUTPUT
			<< (is_relative ? "%-" : "%");
		if (!is_relative || idx) out << idx;
		out << TC.CLEAR() << " does not exist\n";
	}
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

/** @internal @copydoc repl_evaluator::history_retrieve @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
repl_evaluator<BAs...>::history_ref repl_evaluator<BAs...>::history_retrieve(
	const tt& n, bool silent) const
{
	if (auto pos = get_history_index(n, H.size(), silent); pos.has_value())
		return { { H[pos.value()], pos.value() } };
	if (!silent)
		print_error(code::invalid_argument,
			"History location does not exist");
	return {};
}

/** @internal @copydoc repl_evaluator::history_read_now @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
repl_evaluator<BAs...>::history_ref repl_evaluator<BAs...>::history_read_now(
	const tt& n, bool silent) const
{
	auto found = history_retrieve(n, silent);
	if (!found) return found;
	const size_t pos = found.value().second;
	const bool typed = pos < H_before_shift.size() && H_before_shift[pos];
	// An entry keeps its quantifiers as written (quantified_values_as_written).
	// A command that gives no text back reads the value of one off the stream
	// that keeps it, from the formula as typed, as a line is read: the entry
	// has its reads ahead moved back already, and with them the read that names
	// the value.
	if (typed && !keeps_quantifiers_as_written()
		&& history_infinite(pos) == !ltl_finite_routing()
		&& !(ltl_finite_routing() && reads_as_written)
		&& tau::get(H[pos]->get()).find_top(is_quantifier_over_time<node>))
	{
		use_hooks_guard<node> hooks_off(false);
		const defer_past_forward_shift_scope defer;
		const start_reads_at_zero_scope as_a_line;
		auto line = shift_forward_references<node>(tau::get(tau::cli,
			tau::get(tau::cli_command, tau::get(tau::history_store_cmd,
				H_before_shift[pos]->get()))));
		if (!line.has_value()) {
			if (!silent) fail(line);
			return {};
		}
		return { { tau::geth(canonize_quantifier_ids<node>(
			tau::get(line.value())[0][0].first())), pos } };
	}
	std::optional<defer_past_forward_shift_scope> defer;
	if (!ltl_finite_routing()) {
		// the entry holds the start of a formula that reads ahead, which
		// says nothing where each read is a variable
		if (!reads_as_written || !history_infinite(pos)) return found;
		if (!typed) return { { tau::geth(for_solver(pos)), pos } };
		defer.emplace();
	} else if (reads_as_written) return { { tau::geth(typed
		? strip_weak_marks<node>(H_before_shift[pos]->get())
		: where_all_reads_exist<node>(H[pos]->get(), true)), pos } };
	else if (refused_over_finite(pos)) {
		if (!silent) refuse_relative_entry(tau::get(n | tt::ref).to_str());
		return {};
	}
	if (!history_infinite(pos) || !typed) return found;
	auto now = shift_forward_references<node>(H_before_shift[pos]->get());
	if (!now.has_value()) {
		if (!silent) fail(now);
		return {};
	}
	print_warnings(now.report());
	return { { tau::geth(now.value()), pos } };
}

/** @internal @copydoc repl_evaluator::for_solver @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::for_solver(size_t pos) const {
	const tref read = without_starts<node>(H[pos]->get());
	if (read != H[pos]->get()) start_left_out_ = true;
	return read;
}

/** @internal @copydoc repl_evaluator::history_infinite @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::history_infinite(size_t pos) const {
	return pos < H_infinite.size() && H_infinite[pos];
}

/** @internal @copydoc repl_evaluator::refused_over_finite @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::refused_over_finite(size_t pos) const {
	if (!ltl_finite_routing() || reads_as_written || !history_infinite(pos))
		return false;
	// a term says nothing of a step that does not exist
	if (tau::get(H[pos]->get()).is(tau::bf)) return false;
	if (history_relative(pos)) return true;
	// an order of floating-point values a command gave back is written over
	// their bits
	const bool typed = pos < H_before_shift.size() && H_before_shift[pos];
	return !typed && refuse_orders_over_bits<node>(H[pos]->get()).has_error();
}

/** @internal @copydoc repl_evaluator::print_history @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_history(const htref& mem, const size_t id,
	const size_t size, bool print_relative_index) const
{
	out << TC_OUTPUT << "%" << id + 1 << TC.CLEAR();
	if (print_relative_index) {
		out << "/" << TC_OUTPUT;
		if (size - id == 1) out << "%";
		else out << "%-" << size - id - 1;
		out << TC.CLEAR();
	}
	out << ": ";
	// The entry is shown to be read back: it prints the type that its text
	// needs to keep (print_read_back_types_scope). Only the printing does;
	// the work of the command keeps the untyped text as its sort keys.
	print_read_back_types_scope read_back;
	std::stringstream ss;
	tau_api::print(ss, history_infinite(id) ? mem->get()
		: written_trace_guards<node>(mem->get(), H_texts[id]));
	// A variable printed alone whose name is a command that takes no
	// argument (`q`, `v`, `h`, `reset`, ...) read back is that command:
	// in parentheses it is the variable again.
	static const std::set<std::string> bare_commands{ "q", "quit", "v",
		"version", "c", "clear", "h", "help", "r", "run", "stop",
		"memory", "reset", "get", "defs", "definitions", "hist",
		"history" };
	const std::string text = ss.str();
	if (bare_commands.contains(text)) out << "(" << text << ")\n";
	else out << text << "\n";
}

/** @internal @copydoc repl_evaluator::history_print_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::history_print_cmd(const tt& command) {
	auto n = command | tau::history;
	if (!n) return;
	// a location that does not exist is reported as an error
	if (auto entry = history_retrieve(n.value()))
		print_history(entry.value().first, entry.value().second, H.size());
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
		print_history(H[i], i, H.size());
}

/** @internal @copydoc repl_evaluator::history_store @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::history_store(tref o, bool new_position,
	tref before_shift, bool relative)
{
	auto v = tau::geth(o);
	// do not add into history if the last history value is the same,
	// unless the command promises a new position (`select`): the
	// numbers of later positions would otherwise depend on what the
	// previous command stored. The entry keeps the texts of the command
	// that stored it first, so that a later command that prints the same
	// entry does not change what a reference to it reads. The same value
	// read from another formula as typed is another entry: once shifted,
	// `always (o1[t+1] = 1 && o2[t] = 0)` and `always (o1[t] = 1 &&
	// o2[t-1] = 0)` are one tree, which the start at step 0 reads
	// differently. A formula as typed that the shift did not move is the
	// value itself. An entry a decision over infinite traces refuses
	// (H_relative) is another entry than one it takes.
	auto moved_from = [](tref typed, tref value) {
		return typed && typed != value
			&& (max_forward_offset<node>(typed) > 0
				|| tau::get(typed).find_top(is_quantifier_over_time<node>))
			? typed : value;
	};
	bool same = false;
	if (H.size() && H.back() == v) {
		const size_t last = H.size() - 1;
		const tref last_typed = last < H_before_shift.size()
			&& H_before_shift[last] ? H_before_shift[last]->get()
			: nullptr;
		same = moved_from(last_typed, H[last]->get())
				== moved_from(before_shift, o)
			&& history_relative(last) == relative
			&& (history_infinite(last) == !ltl_finite_routing()
				|| (!relative && !holds_tau_value<node>(o)));
	}
	if (new_position || !same) {
		H.push_back(v);
		H_texts.resize(H.size());
		H_texts.back() = command_texts_;
		H_before_shift.resize(H.size());
		H_before_shift.back() = before_shift
			? tau::geth(before_shift) : htref{};
		H_relative.resize(H.size(), false);
		H_relative.back() = relative;
		H_infinite.resize(H.size(), false);
		H_infinite.back() = !ltl_finite_routing();
	}
	if (opt.print_history_store)
		print_history(H.back(), H.size() - 1, H.size(), false);
}

/** @internal @copydoc repl_evaluator::history_store_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::history_store_cmd(const tt& command) {
	tref stored = command | tt::first | tt::ref;
	// A line that begins with a command word, but whose argument the command
	// does not take (`help nonexistent`), or with a misspelled one
	// (`satt x = 0`), parses as a formula or a term: with charvar the product
	// of its letters, each a variable, without it the product of its words.
	// It is stored, but said so. The word is the one the user typed
	// (cmd_text_): the stored tree has lost the spelling, and
	// `helpful_2 = 0` or `h e l p x = 0` name no command.
	if (const std::string note = stored_line_note(cmd_text_); !note.empty())
		print_warning(note);
	// The formula as read before its forward references were shifted. A
	// formula stored as typed, with its time open for the command that
	// takes it (open_time_fragment), is that formula already, but for the
	// operators written over the types the engines read.
	tref before_shift = nullptr;
	if (cmd_before_shift_ && tau::get(stored).is(tau::wff))
		if (const auto& c = tau::get(cmd_before_shift_);
			c.child_is(tau::history_store_cmd)
			&& c[0].child_is(tau::wff)
			&& (!open_time_fragment<node>(stored)
				|| (!ltl_finite_routing() && tau::get(c[0].first())
					.find_top(pack_lowers<node>))))
			before_shift = c[0].first();
	// A formula typed alone is decided as typed. It is refused over
	// infinite traces when it names an entry refused there, or, kept
	// without the formula as typed, when it reads at a relative step
	// other than t.
	std::vector<size_t> named = named_entries(command.value());
	named.insert(named.end(), expanded_history_refs_.begin(),
		expanded_history_refs_.end());
	bool relative = std::ranges::any_of(named,
		[this](size_t pos) { return history_relative(pos); });
	if (!relative && !before_shift && tau::get(stored).is(tau::wff)
		&& !open_time_fragment<node>(stored))
		relative = reads_relative(stored);
	history_store(stored, false, before_shift, relative);
}

/** @internal @copydoc repl_evaluator::get_ @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_(typename node::type nt, tref n,
	bool suppress_error) const
{
	// @p n is @p held, or a history reference to it
	auto wrong_type = [&](tref held) {
		print_error(code::invalid_argument, "Argument has a wrong type: `"
			+ truncate_for_message(tau::get(n).to_str()) + "` is "
			+ (tau::get(held).is(tau::bf) ? "a term"
				: tau::get(held).is(tau::wff) ? "a formula" : "neither")
			+ ", and a " + (nt == tau::bf ? "term" : "formula")
			+ " is expected");
	};
	if (tau::get(n).is(nt)) return n;
	else if (tau::get(n).is(tau::history)) {
		// with suppress_error, a missing entry is left to the reading
		// that follows, which reports it
		auto check = history_read_now(n, suppress_error);
		if (!check) return nullptr;
		const auto& [h, pos] = check.value();
		if (tau::get(h).is(nt))
			return history_usable(pos, tau::get(n).to_str())
				? h->get() : nullptr;
		else if (!suppress_error) wrong_type(h->get());
		return nullptr;
	}
	if (!suppress_error) wrong_type(n);
	return nullptr;
}

/** @internal @copydoc repl_evaluator::get_bf @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_bf(tref n, bool suppress_error) const {
	return get_(tau::bf, n, suppress_error);
}
/** @internal @copydoc repl_evaluator::get_wff @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_wff(tref n) const {
	return get_(tau::wff, n, false);
}

// Matching is sensitive to the resolved BA type id on each node. A history
// entry produced by dnf/cnf/normalize has already been through inference and
// carries those ids, whereas an expression parsed straight off the command line
// carries none, so the two never match even when they print identically. Both
// sides therefore have to be inferred before they are compared.
//
// Inference stamps the nodes it resolves and leaves the others as parsed,
// while a command's result is rebuilt through the hooks, which give every
// node but a wff the type of its first typed child (tree::get): a quantifier
// carries its bound variable's type there and none after inference alone.
// The inferred tree is rebuilt the same way, so a subformula selected from a
// command's result matches the entry it was taken from.
//
// Inference is idempotent on an already inferred tree, so this is safe to apply
// to every argument. An expression inference rejects is returned unchanged
// rather than turned into an error.
/** @internal @copydoc repl_evaluator::infer_for_match @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::infer_for_match(tref n) const {
	if (!n) return n;
	auto inferred = tau_api::infer(n);
	return inferred.has_value() ? tau::reget(inferred.value()) : n;
}

// Structural equality ignoring types: `typed` annotation children are skipped
// and every node value is compared with its BA type id erased. Used to match
// a fully unannotated pattern against occurrences whose types were resolved
// by inference -- a pattern parsed from the command line can never carry
// those resolved ids, so it could never be strictly equal to them.
/** @internal @copydoc repl_evaluator::equal_modulo_types @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::equal_modulo_types(tref a, tref b) const {
	const auto& na = tau::get(a);
	const auto& nb = tau::get(b);
	// a ba_constant's data field reads differently depending on its
	// ba_type, and constants of different types are distinct anyway, so
	// compare those verbatim (see tree::untype)
	auto key = [](const auto& n) {
		return n.is(tau::ba_constant) ? n.value
			: n.value.ba_retype(untyped_type_id<node>());
	};
	if (!(key(na) == key(nb))) return false;
	trefs ca, cb;
	for (tref c : na.get_children())
		if (!tau::get(c).is(tau::typed)) ca.push_back(c);
	for (tref c : nb.get_children())
		if (!tau::get(c).is(tau::typed)) cb.push_back(c);
	if (ca.size() != cb.size()) return false;
	for (size_t i = 0; i < ca.size(); ++i)
		if (!equal_modulo_types(ca[i], cb[i])) return false;
	return true;
}

/** @internal @copydoc repl_evaluator::get_any @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_any(tref arg, bool run) const {
	if (auto check = get_type_and_arg(arg, false, true, nullptr, run); check)
		return check.value().second;
	return nullptr;
}

/** @internal @copydoc repl_evaluator::get_spec_as_written @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_spec_as_written(tref arg,
	bool start_at_zero) const
{
	// A history entry that does not exist, or that this mode cannot use,
	// is refused once here: both readings below would refuse it, each with
	// the message.
	if (tau::get(arg).is(tau::history)) {
		auto h = history_read_now(tt(arg));
		if (!h || !history_usable(h.value().second,
			tau::get(arg).to_str())) return nullptr;
	}
	// A formula that names, inside it, an entry a decision or a run over
	// infinite traces refuses (H_relative) is refused.
	if (start_at_zero && !ltl_finite_routing()
		&& !tau::get(arg).is(tau::history))
	{
		std::vector<size_t> named = named_entries(arg);
		named.insert(named.end(), expanded_history_refs_.begin(),
			expanded_history_refs_.end());
		for (size_t pos : named)
			if (history_relative(pos))
			{
				refuse_relative_entry("%" + std::to_string(pos + 1));
				return nullptr;
			}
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
	report as_written_failure;
	if (auto check = get_type_and_arg(arg, true, true, &as_written_failure,
			start_at_zero);
		check && !tau::get(check.value().second).find_top(
			is<node, tau::ref>))
	{
		print_warnings(as_written_failure);
		return shift_now(check.value().second);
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
	return get_any(arg, start_at_zero);
}

/** @internal @copydoc repl_evaluator::history_as_typed @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::history_as_typed(size_t pos) const {
	return pos < H_before_shift.size() && H_before_shift[pos]
		? H_before_shift[pos]->get() : H[pos]->get();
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

/** @internal @copydoc repl_evaluator::named_entries @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::vector<size_t> repl_evaluator<BAs...>::named_entries(tref fm) const {
	std::vector<size_t> out;
	if (!fm) return out;
	for (tref h : tau::get(fm).select_all(is<node, tau::history>))
		if (auto pos = get_history_index(tt(h), H.size(), true);
			pos && pos.value() < H.size())
			out.push_back(pos.value());
	return out;
}

/** @internal @copydoc repl_evaluator::history_relative @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::history_relative(size_t pos) const {
	return pos < H_relative.size() && H_relative[pos];
}

/** @internal @copydoc repl_evaluator::derived_relative @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::derived_relative(const tt& command,
	tref result, tref& before) const
{
	if (!result) return false;
	// The verdict a decision stored was decided from step 0 already.
	// Another command's T or F is a formula folded: one that reads ahead
	// or back may fold to F where the start at step 0 rejects it.
	if (const auto kind = command | tt::nt; (kind == tau::sat_cmd
		|| kind == tau::unsat_cmd || kind == tau::valid_cmd
		|| kind == tau::realizable_cmd
		|| kind == tau::unrealizable_cmd)
		&& (tau::get(result).equals_T()
			|| tau::get(result).equals_F()))
		return false;
	const bool shifted = reads_relative(result) || reads_relative(command.value());
	if (shifted) {
		if ((command | tt::nt) != tau::normalize_cmd || !cmd_before_shift_
			|| !tau::get(result).is(tau::wff)) return true;
		// keep_quantified_values may introduce a read of the next step.
		// A decision can start the formula before that rewrite again.
		// It must be self-contained: a later definition could change a call.
		const auto& typed = tau::get(cmd_before_shift_)[0];
		tref fm = typed.second();
		if (tau::get(fm).is(tau::spec))
			fm = tt(fm) | tau::main | tau::wff | tt::ref;
		if (!fm || !tau::get(fm).is(tau::wff)
			|| !tau::get(fm).find_top(is_quantifier_over_time<node>)
			|| tau::get(fm).find_top(is<node, tau::ref>)
			|| holds_tau_value<node>(fm)) return true;
		before = fm;
	}
	if (reads_relative(as_read_now(cmd_before_shift_))) return true;
	// the entries it names, as an argument or inside a formula, as stored
	// and as typed, and what they were derived from
	std::vector<size_t> named = named_entries(command.value());
	named.insert(named.end(), expanded_history_refs_.begin(),
		expanded_history_refs_.end());
	return std::ranges::any_of(named, [this](size_t pos) {
		return pos < H.size() && (history_relative(pos)
			|| reads_relative(H[pos]->get())
			|| reads_relative(as_read_now(history_as_typed(pos))));
	});
}

/** @internal @copydoc repl_evaluator::refuse_relative_entry @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::refuse_relative_entry(const std::string& ref)
	const
{
	if (ltl_finite_routing()) {
		print_error(code::unsupported_operation, "a history entry derived "
			"under `ltl-semantics infinite` from a formula that reads ahead "
			"or back, or an order of floating-point values that does, is "
			"not reused over finite traces, where such a read can miss its "
			"step; type the formula again",
			{{label::value, ref}});
		return;
	}
	print_error(code::unsupported_operation, "a history entry derived "
		"from a formula that reads ahead or back is not reused over "
		"infinite traces, where every statement starts at step 0; type "
		"the formula again", {{label::value, ref}});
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

/** @internal @copydoc repl_evaluator::read_over_finite @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::read_over_finite(tref typed) const {
	defer_past_forward_shift_scope defer;
	return shift_now(typed);
}

/** @internal @copydoc repl_evaluator::session_def @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::session_def(size_t i) const {
	return (ltl_finite_routing() ? rr_defs_typed : rr_defs)[i]->get();
}

/** @internal @copydoc repl_evaluator::register_session_defs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::register_session_defs() {
	if (rr_defs.empty()) return;
	for (size_t i = 0; i < rr_defs.size(); ++i) {
		tt def(session_def(i));
		definitions<node>::instance().add(def | tt::first | tt::handle,
			def | tt::second | tt::handle);
	}
	// a tau constant that calls a definition is the same tree under the body
	// registered now
	tau::clear_caches();
}

/** @internal @copydoc repl_evaluator::is_adt_io_def @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::is_adt_io_def(tref d) const {
	tref head = tt(d) | tt::first | tt::ref;
	size_t root_sid = head ? tau::get(head).get_string_id() : 0;
	return root_sid && definitions<node>::instance().get_io_context()
		->adt_streams.contains(root_sid);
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
std::vector<size_t> definitions_read_with(const htrefs& stored, tref root,
	const trefs& local) {
	using tau = tree<node>;
	if (stored.empty()) return {};
	const nearer_heads<node> own(local);
	std::vector<size_t> positions;
	call_definitions<node> defs;
	positions.reserve(stored.size());
	defs.reserve(stored.size());
	bool all = true;
	for (size_t i = 0; i < stored.size(); ++i) {
		const auto& d = tau::get(stored[i]->get());
		if (own.replaces(d.first())) continue;
		positions.push_back(i);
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
	const auto& defs = ltl_finite_routing() ? rr_defs_typed : rr_defs;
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
		const auto& typed = rr_texts_[i];
		if (typed.finite != ltl_finite_routing()) {
			TAU_TRY([[maybe_unused]] bool usable,
				check_trace(rr_defs_typed[i]->get(), typed.finite));
		}
		// Ordinary calls still have their names. Only a call that the
		// grammar read as an operation needs the text again.
		if (!std::ranges::any_of(names_here, [&](const auto& name) {
			return definition_calls(typed.text, name.first, name.second); })) {
			read.push_back(defs[i]);
			continue;
		}
		if (heads.empty()) {
			for (tref h : local) heads.push_back(tau::geth(h));
			for (size_t j : called) heads.push_back(
				tau::geth(tau::get(defs[j]->get()).first()));
		}
		tref before = nullptr;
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
	tref main, bool gate, report* failure) const
{
	// type_defs go first: tau_spec::add records each in the spec's own
	// session type defs. An io/rr def's ADT annotations were already
	// resolved when make_cli() parsed its declaration with the session's
	// type_defs.
	for (const htref& hd : type_defs) spec.add(hd->get());
	const auto& defs = ltl_finite_routing() ? rr_defs_typed : rr_defs;
	// Every relation of the session is refused here that a run cannot take,
	// called or not: a value the run reads may call it.
	if (gate) for (const htref& hd : defs)
		if (reject_unsupported_spec(hd->get())) return false;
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
	for (const htref& hd : io_defs) {
		tref d = hd->get();
		if (gate && reject_unsupported_spec(d)) return false;
		// A tuple-typed (ADT) io def was flattened and registered per
		// member when it was declared (adt_flatten_rewrite_io_def,
		// src/adt/adt_flatten.tmpl.h); io_defs keeps its original tree so
		// def_list_cmd() can echo it. Typing that tree again here has no
		// ADT registry to resolve its `typed: <ADT name>` annotation, and
		// registers a second, bare-root stream beside the per-member ones,
		// which `run` then fails to read or write. So it is skipped; an
		// ordinary io def is added, since infer_ba_types resolves its type
		// here.
		if (is_adt_io_def(d)) continue;
		spec.add(d);
	}
	return true;
}

/** @internal @copydoc repl_evaluator::get_applied @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::get_applied(tref arg, bool as_written,
	report* failure, bool run) const
{
	TAU_LOG_TRACE << "get_applied/arg: " << TAU_LOG_FM(arg);
	tau_spec<node> spec;
	if (as_written) spec.keep_as_written();
	if (!add_session_defs(spec, arg, false, failure)) return nullptr;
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
	if (!as_written) for (rewriter::rule& r : maybe_nso_rr.value().rec_relations) {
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

/** @internal @copydoc repl_evaluator::get_type_and_arg @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<std::pair<size_t, tref>>
	repl_evaluator<BAs...>::get_type_and_arg(const tt& n,
		bool as_written, bool shift, report* failure, bool run) const
{
	auto nt = n | tt::nt;
	tref r = nullptr;
	TAU_LOG_TRACE << "get_type_and_arg/n: " << TAU_LOG_FM(n | tt::ref);
	switch (nt) {
		case tau::history:
			if (auto check = history_read_now(n); check) {
				auto [value, pos] = check.value();
				if (!history_usable(pos,
					tau::get(n | tt::ref).to_str())) return {};
				nt = tt(value) | tt::nt;
				r = value->get();
				break;
			} else return {};
		default: r = n | tt::ref;
	}
	r = get_applied(r, as_written, failure, run);
	if (!r) return {};
	// get_spec_as_written shifts the tree read as written once it keeps it
	if (shift && !as_written && !(r = shift_now(r))) return {};
	return { { tau::get(r).get_type(), r } };
}

/** @internal @copydoc repl_evaluator::print_benchmarks(const result<T>&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
template <typename T>
void repl_evaluator<BAs...>::print_benchmarks(const result<T>& res) const {
	if (opt.print_benchmarks) print_benchmarks(res.report());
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

/** @internal @copydoc repl_evaluator::nf_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
template <typename F>
tref repl_evaluator<BAs...>::nf_cmd(tref arg, F&& convert) {
	tref value = get_any(arg);
	if (!value) return nullptr;
	auto res = convert(value);
	print_benchmarks(res);
	if (!res.has_value()) { fail(res); return nullptr; }
	print_warnings(res.report());
	return res.value();
}

/** @internal @copydoc repl_evaluator::subst_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::subst_cmd(const tt& n) {
	// what is replaced is what was written
	const quantified_values_as_written_scope as_written;
	// children: [0] the command symbol, [1] the input expression, then one
	// subst_group per bracket group (issue #99), each holding two children
	// per comma separated match/replace pair. Groups compose sequentially
	// -- each is applied to the previous group's result -- while the pairs
	// inside a group are applied simultaneously
	const auto& t = n.value_tree();
	size_t sz = t.children_size();
	DBG(assert(sz >= 3);)

	// A bare call (f(x), p(y)), typed or taken from the history, is a ref,
	// which neither get_bf nor get_wff takes: nf_cmd_arg offers it first,
	// and every other command that takes one applies it (get_any). It is
	// read the same way here, and is then the bf or the wff it stands for.
	// Type inference hands the call over wrapped (wff > wff_ref > ref, or
	// bf > bf_ref > ref), and a history entry keeps it so: the wrappers
	// are looked through, or the call is substituted into unapplied.
	const tref arg = t.second();
	// whether @p n is a term, or a reference to an entry that is one
	auto holds_bf = [this](tref n) {
		if (!tau::get(n).is(tau::history)) return tau::get(n).is(tau::bf);
		auto h = history_retrieve(n, true);
		return h && tau::get(h.value().first->get()).is(tau::bf);
	};
	const bool is_call = tau::get(arg).is(tau::history)
		? [&] { auto h = history_retrieve(arg, true);
			return h && unwrap_to_ref<node>(h.value().first->get()); }()
		: unwrap_to_ref<node>(arg) != nullptr;
	tref in = nullptr;
	bool bf_in = false;
	if (is_call) {
		in = get_any(arg);
		if (!in) return nullptr;
		// a function call read as a formula is applied to a term left
		// under the formula's wrapper (wff > wff_ref > bf): it is that
		// term, as normalize reads it
		if (tau::get(in).is(tau::wff))
			if (tref term = tt(in) | tau::wff_ref | tau::bf | tt::ref;
				term) in = term;
		bf_in = tau::get(in).is(tau::bf);
		if (!bf_in && !tau::get(in).is(tau::wff)) return invalid_argument();
	} else {
		// Since the history command cannot be type-checked we do it here
		// a term, or else a formula; an entry that is a term and may not be
		// used (history_usable) has been refused by the first reading
		in = get_bf(arg, true);
		bf_in = in != nullptr;
		if (!bf_in && holds_bf(arg)) return nullptr;
		if (!bf_in) in = get_wff(arg);
		if (!in) return nullptr;
	}
	// a formula the command line left as written is shifted now
	if (!(in = shift_now(in))) return nullptr;
	// A stream read keeps its direction (input or output) in the data of
	// its io_var node, and node equality compares that data. An entry of
	// the history is stamped with it, a pattern typed here is not: stamp
	// the input, the patterns and the replacements against the streams of
	// the session, or `s %1 [o1[t] / o2[t]]` never matches the o1[t] of
	// %1.
	auto stamp = [](tref x) {
		return x ? resolve_io_vars<node>(
			*definitions<node>::instance().get_io_context(), x) : x;
	};
	in = stamp(in);

	// one simultaneous substitution step: all of a group's pairs, laid out
	// flat as match/replace successors in `pairs`, applied in a single
	// pass over `in`, so no pair's replacement is ever re-matched by
	// another pair of the same group
	// A variable that `select` took out of its binder keeps the binder's
	// number, which is what lets `s %1 [%2 / %]` put an edited selection
	// back under it (help select). Put into another expression, the number
	// could be bound there: `select 3 all z (z = 0). i (all y (x = y))
	// [x/%]` read `all y (y = y)`, now or after a later step puts a binder
	// around it (the binders of a result are renumbered after every
	// substitution, so any of them may take the number). `step` refuses
	// such a step instead; the capture-avoiding renumbering that would let
	// it answer is open.
	auto is_binder = [](tref n) {
		const auto& t = tau::get(n);
		return t.is(tau::wff_all) || t.is(tau::wff_ex)
			|| t.is(tau::bf_fall) || t.is(tau::bf_fex);
	};
	auto number_of = [](tref v) {
		return bound_var_id(get_var_name<node>(v));
	};
	// the numbers a binder of the node @p n (wff_all, ...) binds
	auto bound_by = [&number_of](tref n) {
		std::set<int_t> ids;
		const auto& t = tau::get(n);
		for (size_t i = 0; i + 1 < t.children_size(); ++i)
			for (tref v : t[i].select_all(is<node, tau::variable>))
				if (auto id = number_of(v)) ids.insert(*id);
		return ids;
	};
	// the numbers of the variables of @p n that no binder around them binds
	std::function<void(tref, const std::set<int_t>&, std::set<int_t>&)>
		collect_free = [&](tref n, const std::set<int_t>& bound,
			std::set<int_t>& out)
	{
		const auto& t = tau::get(n);
		if (t.is(tau::variable)) {
			if (auto id = number_of(n); id && !bound.contains(*id))
				out.insert(*id);
			return;
		}
		if (is_binder(n)) {
			std::set<int_t> inner = bound;
			inner.merge(bound_by(n));
			collect_free(t.child(t.children_size() - 1), inner, out);
			return;
		}
		for (size_t i = 0; i < t.children_size(); ++i)
			collect_free(t.child(i), bound, out);
	};
	auto free_numbers = [&collect_free](tref x) {
		std::set<int_t> out;
		if (x) collect_free(x, {}, out);
		return out;
	};
	// The input of the step as written, before inference. Whether a
	// variable pattern names a variable that a fall or fex of it binds
	// and that occurs nowhere free in it: the pattern then asks to replace
	// a bound variable, which is no free occurrence of anything. A binder
	// keeps its written name (only a clash renames it), so a structural
	// match would replace it and the occurrences it binds.
	tref written_in = nullptr;
	auto binds_only = [](tref expr, tref pat) {
		const auto& p = tau::get(pat);
		if (!p.is(tau::variable) || !p.child_is(tau::var_name))
			return false;
		const uint64_t name = p[0].data();
		bool bound = false, free = false;
		std::vector<uint64_t> scope;
		std::function<void(tref)> walk = [&](tref m) {
			const auto& t = tau::get(m);
			if (t.is(tau::variable)) {
				if (t.child_is(tau::var_name) && t[0].data() == name
					&& std::find(scope.begin(), scope.end(), name)
						== scope.end()) free = true;
				return;
			}
			const trefs ch = t.get_children();
			// all and ex shadow the name too, but only a fall or fex
			// makes it "bound only": those two keep the written name
			const bool binder = is_logical_or_functional_quant<node>(m)
				&& ch.size() >= 2 && tau::get(ch[0]).is(tau::variable)
				&& tau::get(ch[0]).child_is(tau::var_name);
			if (binder) {
				const uint64_t b = tau::get(ch[0])[0].data();
				if (b == name && is_functional_quantifier<node>(m))
					bound = true;
				scope.push_back(b);
			}
			for (size_t i = binder ? 1 : 0; i < ch.size(); ++i)
				walk(ch[i]);
			if (binder) scope.pop_back();
		};
		walk(expr);
		return bound && !free;
	};

	auto substitute_step = [&](tref in, bool in_typed, const trefs& pairs) -> tref {
		DBG(assert(pairs.size() >= 2 && pairs.size() % 2 == 0);)
		// structurally keyed so a re-parsed duplicate pattern is caught
		subtree_map<node, tref> changes;
		auto is_annotated = [](tref c) {
			return tau::get(c).is(tau::typed)
				|| tau::get(c).get_ba_type()
					!= untyped_type_id<node>();
		};
		// A replacement without any annotation takes the type of the
		// term @p occ it replaces: inference reads `with = occ` as
		// written and gives the typed left side. The inference of the
		// result cannot do it where the replacement leaves no typed
		// term beside it (`inst x:bv[2] [x / 1]`), and would give it
		// the default type.
		auto typed_as = [&](tref with, tref occ, bool in_typed) -> tref {
			auto shifts_forward = [](tref n) {
				return tau::get(n).find_top(
					is<node, tau::fwd_shift>) != nullptr; };
			if (!in_typed || !tau::get(with).is(tau::bf)
				|| !tau::get(occ).is(tau::bf)
				|| tau::get(occ).get_ba_type()
					== untyped_type_id<node>()
				|| tau::get(with).find_top(is_annotated)
				|| shifts_forward(with) || shifts_forward(occ))
				return with;
			tref eq = [&] {
				use_hooks_guard<node> hooks_off(false);
				return tau::build_bf_eq(with, occ);
			}();
			auto inferred = tau_api::simplify_as_written(eq);
			if (!inferred.has_value() || !inferred.value()) return with;
			const auto& e = tau::get(inferred.value());
			if (!e.is(tau::wff) || !e.child_is(tau::bf_eq)) return with;
			return e[0].first();
		};
		std::vector<std::pair<tref, tref>> resolved;
		for (size_t i = 0; i + 1 < pairs.size(); i += 2) {
			tref thiz, with;
			if (bf_in) {
				// a bf input takes only bf pairs
				thiz = get_bf(pairs[i]),
				with = get_bf(pairs[i + 1]);
			} else {
				// a wff input takes a bf/bf or a wff/wff
				// pair, decided per pair
				thiz = get_bf(pairs[i], true);
				if (thiz || holds_bf(pairs[i]))
					with = thiz ? get_bf(pairs[i + 1]) : nullptr;
				else thiz = get_wff(pairs[i]),
					with = get_wff(pairs[i + 1]);
			}
			if (!thiz || !with) return nullptr;
			thiz = stamp(thiz), with = stamp(with);
			resolved.emplace_back(thiz, with);
		}
		// Refuse a step that could capture a selected variable (see
		// above): the result has a binder that the renumbering after the
		// step may give a free number, and the input holds one, or a
		// replacement holds one its own pattern does not hold (no
		// put-back).
		auto has_binder = [](tref x) {
			return tau::get(x).find_top([](tref n) {
				const auto& t = tau::get(n);
				return t.is(tau::wff_all) || t.is(tau::wff_ex); })
				!= nullptr;
		};
		bool binder = has_binder(in);
		for (const auto& pr : resolved)
			binder = binder || has_binder(pr.second);
		auto refuse = [&](int_t k) -> tref {
			print_error(code::unsupported_operation,
				"this substitution puts a variable that select took "
				"out of its binder (printed b" + std::to_string(k)
				+ " in its selection) where a binder could capture "
				"it; put the selection back where it came from with "
				"subst %1 [%2 / %], or write the expression with a "
				"variable of your own");
			return nullptr;
		};
		if (binder) {
			// a pattern that holds k may match one occurrence of it
			// and leave another to the renumbering: any free k of
			// the input is refused (a put-back input has none)
			if (const auto fn = free_numbers(in); !fn.empty())
				return refuse(*fn.begin());
			for (const auto& pr : resolved) {
				const std::set<int_t> keep = free_numbers(pr.first);
				for (int_t k : free_numbers(pr.second))
					if (!keep.contains(k)) return refuse(k);
			}
		}
		// A fall or fex of the input that binds a name a replacement holds
		// free would capture it (`s (fex y (x & y)) [x / y]` gave
		// `fex y (y & y)`): inference renames a binder only on a clash
		// inside the input, so it gives no help here. Rename those binders
		// apart now. A binder named in a pattern keeps its name, so a
		// pattern that holds a whole fall or fex still matches.
		if (tau::get(in).find_top(is_functional_quantifier<node>)) {
			std::set<uint64_t> avoid, matched;
			for (const auto& [pat, rep] : resolved) {
				auto names = replacement_names<node>(rep);
				avoid.insert(names.begin(), names.end());
				for (tref b : tau::get(pat).select_all(
					[](tref x) { return is_logical_or_functional_quant<node>(x); }))
				{
					const auto& v = tau::get(tau::get(b).first());
					if (v.is(tau::variable) && v.child_is(tau::var_name))
						matched.insert(v[0].data());
				}
			}
			for (uint64_t name : matched) avoid.erase(name);
			in = avoid_functional_capture<node>(in, avoid,
				[](const tau&, uint64_t) { return true; });
		}
		for (size_t p = 0; p < resolved.size(); ++p) {
			tref thiz = resolved[p].first, with = resolved[p].second;
			// only the match side needs the inferred,
			// type-annotated form (matching is type-id sensitive);
			// the replacement is left as parsed so an unannotated
			// replacement can adopt the matched context's type
			// during the result inference below -- inferring it
			// here would stamp the default type on it and
			// manufacture a conflict with any non-default context.
			// An input that could not be inferred at all still
			// carries its raw parsed nodes, so the pattern has to
			// stay raw as well or the two could never be
			// structurally equal
			tref raw = thiz;
			if (in_typed) thiz = stamp(infer_for_match(thiz));
			// strip bf of variables so we match also quantifiers
			const bool stripped = is<node, tau::bf>(thiz)
				&& is_child<node, tau::variable>(thiz);
			// the replacement for the occurrence @p occ, a term or
			// a stripped variable
			auto replacement = [&](tref occ) {
				if (!stripped) return typed_as(with, occ, in_typed);
				return tau::trim(typed_as(with,
					tau::get(tau::bf, occ), in_typed));
			};
			if (stripped) thiz = tau::trim(thiz), raw = tau::trim(raw);
			auto add_change = [&](tref key, tref val) {
				// Under `overflow off` a term has one type: a typed
				// replacement of another type is refused here, before a
				// cast in the rebuilt formula can hide or fold the
				// mismatch away; and a replacement that divides by a
				// term would bring a division whose atom has no
				// condition `d != 0`.
				if (opt.overflow_off) {
					const size_t kt = find_ba_type<node>(key),
						vt = find_ba_type<node>(val);
					bool mismatch = false;
					if (kt && vt && !is_untyped<node>(kt)
						&& !is_untyped<node>(vt) && kt != vt)
					{
						auto u = unify<node>(kt, vt);
						mismatch = !u.has_value()
							|| u.value() != kt;
						if (!u.has_value()) note_pending_failure(
							std::move(u));
					}
					if (mismatch) {
						print_error(code::type_error,
							"Substitution rejected: the result is not "
							"well-typed: the replacement's type differs "
							"from the type of what it replaces",
							{{label::value, truncate_for_message(
								tau::get(val).to_str())}});
						return false;
					}
					if (tau::get(val).find_top([](tref x) {
						return tau::get(x).is(tau::bf_div)
							|| tau::get(x).is(tau::bf_mod); }))
					{
						print_error(code::type_error,
							"Substitution rejected: under overflow off "
							"a replacement may not divide, since the "
							"formula it goes into has no condition "
							"that the divisor is not 0",
							{{label::value, truncate_for_message(
								tau::get(val).to_str())}});
						return false;
					}
				}
				if (!changes.emplace(key, val).second) {
					// inst gives each variable one value; subst one
					// replacement per pattern
					print_error(code::invalid_argument,
						n.value_tree().is(tau::inst_cmd)
						? "instantiate gives a variable two values; give "
							"each variable one value"
						: "Duplicate match pattern in substitution",
						{{label::value, truncate_for_message(
							tau::get(key).to_str())}});
					return false;
				}
				return true;
			};
			// A pattern that names a variable bound by a fall or fex of the
			// input as written, and occurs nowhere free in it, asks to
			// replace a bound variable: refuse it, before the structural
			// match below replaces the binder and what it binds.
			if (binds_only(written_in, raw)) {
				print_error(code::invalid_argument,
					"Substitution refused: the variable is "
					"bound in the input, and a bound variable "
					"cannot be replaced",
					{{label::value, truncate_for_message(
						tau::get(raw).to_str())}});
				return nullptr;
			}
			if (contains<node>(in, thiz)) {
				if (!add_change(thiz, replacement(thiz)))
					return nullptr;
				continue;
			}
			// The inferred pattern has no occurrence. A pattern
			// carrying no annotation at all is underspecified
			// rather than default-typed for matching purposes:
			// fall back to matching it with types erased, so it
			// also finds occurrences whose types were resolved by
			// inference (e.g. a variable an earlier substitution
			// or bracket group introduced into a non-default-typed
			// context). Annotated patterns stay strict.
			trefs occs;
			if (!tau::get(raw).find_top(is_annotated)) {
				auto q = [&](tref el) {
					return equal_modulo_types(el, raw);
				};
				occs = tau::get(in).select_top(q);
			}
			// A variable of a tuple type is flattened into its members
			// (`x.a`, `x.b`; adt_flatten) when its entry is read, so a
			// pattern with no annotation that names it, or a member that
			// is itself a tuple, stands for the members of the input
			// named after it: `s %1 [x / 0]` replaces each one, as the
			// substitution written member by member does. The
			// replacement is 0 or 1, which every member takes, or a
			// variable with no annotation, whose member of the same path
			// replaces each one.
			if (occs.empty() && stripped
				&& tau::get(raw).is(tau::variable)
				&& tau::get(raw).children_size() == 1
				&& tau::get(raw).child_is(tau::var_name))
			{
				const std::string prefix =
					tau::get(raw)[0].get_string() + ".";
				auto is_member = [&prefix](tref el) {
					const auto& e = tau::get(el);
					return e.is(tau::variable)
						&& e.child_is(tau::var_name)
						&& e[0].get_string().starts_with(prefix);
				};
				trefs members;
				for (tref m : tau::get(in).select_top(is_member))
					if (std::find(members.begin(), members.end(), m)
						== members.end()) members.push_back(m);
				const auto& w = tau::get(tau::trim(with));
				const bool constant = w.is(tau::bf_f) || w.is(tau::bf_t);
				const bool is_var = w.is(tau::variable)
					&& w.children_size() == 1
					&& w.child_is(tau::var_name);
				if (!members.empty() && !constant && !is_var) {
					print_error(code::invalid_argument,
						"a tuple is replaced member by member: "
						"replace it by 0, 1 or a variable of its type",
						{{label::value, truncate_for_message(
							tau::get(raw).to_str())}});
					return nullptr;
				}
				for (tref m : members) {
					// the member's path after the pattern's name
					const std::string path = tau::get(m)[0]
						.get_string().substr(prefix.size() - 1);
					tref by = constant ? with : tau::get(tau::bf,
						tau::get(tau::variable, tau::build_var_name(
							w[0].get_string() + path)));
					if (!add_change(m, tau::trim(typed_as(by,
						tau::get(tau::bf, m), in_typed)))) return nullptr;
				}
				if (!members.empty()) continue;
			}
			// a pattern that does not occur in the input can never
			// fire; say so instead of silently returning the input
			// unchanged. A warning, not an error: substituting
			// into an expression the pattern is absent from is
			// legitimate in history-driven flows
			if (occs.empty()) {
				const std::string pattern = tau::get(thiz).to_str();
				print_warning("Substitution pattern did not "
					"match anything in the input",
					{{label::value, truncate_for_message(pattern)}});
				if (binds_name(cmd_text_, pattern))
					print_warning("hint: a quantifier binds `" + pattern
						+ "`, and only a free variable is replaced");
			} else for (tref occ : occs)
				if (!add_change(occ, replacement(occ))) return nullptr;
		}
		// Substituted with hooks off: a hook could fold the result
		// before the type check sees it (a meet of two equal qlt points
		// collapsing to the point, a bare 0 read as a Boolean zero).
		// The API types the result as a whole, as far as its text
		// determines the types, and refuses it when it cannot (the one
		// place of that check: type_then_fold). The hooks stay off
		// here, so what comes back is typed and not folded.
		auto r_res = [&] {
			use_hooks_guard<node> hooks_off(false);
			return tau_api::substitute(in, std::map<tref, tref>(
				changes.begin(), changes.end()));
		}();
		print_benchmarks(r_res);
		if (!r_res.has_value()) { fail(r_res); return nullptr; }
		print_warnings(r_res.report());
		tref r = r_res.value();
		if (!r) return r;
		// The hooks run only on a result that is typed in full, with
		// the default types. For an input that was typed, a result that
		// is not (an sbf subterm replaced by a bv one, mismatched bv
		// widths) is rejected instead of stored: every later command
		// that runs inference would fail on it. Untyped expressions
		// carry the default type and unannotated replacements are
		// resolved by inference against their context, so only
		// genuinely conflicting annotations are rejected.
		auto inferred_r = tau_api::infer(r);
		if (!inferred_r.has_value()) {
			// An input that could not be typed in full (`a + b = c`
			// without a width) may give a result that cannot be
			// either: it is kept as built. No hook runs on it, so
			// nothing in it is folded before a later substitution
			// completes its types and it is checked again as a
			// whole.
			if (!in_typed) return r;
			fail(inferred_r);
			print_error(code::type_error,
				"Substitution rejected: the result is not well-typed",
				{{label::value, truncate_for_message(
					tau::get(r).to_str())}});
			return nullptr;
		}
		// keep the fully inferred result so the next group and later
		// type-id sensitive commands (further subst, n, sat, ...) see
		// resolved types
		r = inferred_r.value();
		return r ? tau::reget(r) : r;
	};
	auto step = [&](tref in, const trefs& pairs) -> tref {
		written_in = in;
		// infer_for_match hides inference failures, but whether the
		// input actually inferred is needed: only then can a failing
		// result inference be attributed to the substitution
		auto in_inferred_r = tau_api::infer(in);
		if (in_inferred_r.has_value() && in_inferred_r.value())
			return substitute_step(
				stamp(tau::reget(in_inferred_r.value())), true, pairs);
		// The input is substituted as parsed. When that succeeds, the
		// failed inference is a rejected candidate, kept as warnings;
		// when it fails too, the inference failure stays an error.
		tref r = substitute_step(in, false, pairs);
		report rep;
		if (r) {
			append_rejected_candidate(rep, "the input could not be "
				"type-inferred and was substituted as parsed",
				tau::get(in).to_str(), std::move(in_inferred_r).report());
		} else rep = std::move(in_inferred_r).report();
		if (r) print_benchmarks(rep), print_warnings(rep);
		else fail(rep);
		return r;
	};

	// each bracket group (subst_group, or inst_group when inst_cmd
	// delegates here) rewrites the previous group's result
	for (size_t g = 2; in && g < sz; ++g)
		in = step(in, tau::get(t.child(g)).get_children());
	// a substitution must not put a constant where a variable is bound
	if (auto [c, where] = in ? bound_uconst<node>(in)
		: std::pair<tref, const char*>{}; c)
	{
		print_error(code::type_error, bound_uconst_message<node>(c, where));
		return nullptr;
	}
	return in;
}

/** @internal @copydoc repl_evaluator::inst_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::inst_cmd(const tt& n) {
	// children: [0] the command symbol, [1] the input expression, then
	// one inst_group per bracket group, shaped exactly like subst's
	// groups (issue #99). The only difference to subst is that every
	// pair's match side must be a variable, checked here before
	// delegating to subst_cmd on the node as parsed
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

/** @internal @copydoc repl_evaluator::normalize_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::normalize_cmd(const tt& n) {
	tref arg = n[1].get();
	auto check = get_type_and_arg(arg);
	if (!check) return nullptr;
	auto [type, value] = check.value();
	if (reject_unsupported_spec(value)) return nullptr;
	// A call written as the whole argument parses as a formula; when its
	// definition is a function, type inference leaves the applied call as
	// a term under the formula's wrapper (wff > wff_ref > bf). It is
	// normalized as that term, as `n i1[t]` is: as a formula reading a
	// stream it would get an `always`.
	if (type == tau::wff)
		if (tref term = tt(value) | tau::wff_ref | tau::bf | tt::ref; term)
			value = term, type = tau::bf;
	tref r = nullptr;
	switch (type) {
	case tau::wff: {
		auto res = tau_api::normalize_formula(value);
		print_benchmarks(res);
		if (!res.has_value()) { fail(res); return nullptr; }
		print_warnings(res.report());
		r = res.value();
		break;
	}
	case tau::bf: {
		auto res = tau_api::normalize_term(value);
		print_benchmarks(res);
		if (!res.has_value()) { fail(res); return nullptr; }
		print_warnings(res.report());
		r = res.value();
		break;
	}
	default: return nullptr;
	}
	return r;
}

/** @internal @copydoc repl_evaluator::qelim_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::qelim_cmd(const tt& n) {
	tref r = nullptr;
	if (auto value = get_any(n[1].get());
		value && !reject_unsupported_spec(value))
	{
		auto res = tau_api::eliminate_quantifiers(value);
		print_benchmarks(res);
		if (!res.has_value()) { fail(res); return nullptr; }
		print_warnings(res.report());
		r = res.value();
	}
	return r;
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
	pre_order<node>(fm).visit(collect);
	return found;
}

/** @internal @copydoc repl_evaluator::subformulas_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::subformulas_cmd(const tt& n) {
	const quantified_values_as_written_scope as_written;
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
	// as subst reads it, which puts an edited selection back
	const quantified_values_as_written_scope as_written;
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
	return subs[static_cast<size_t>(pos) - 1];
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
	H_texts.clear();
	H_before_shift.clear();
	H_relative.clear();
	H_infinite.clear();
	rr_defs.clear();
	rr_texts_.clear();
	rr_defs_typed.clear();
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
	const quantified_values_as_written_scope as_written;
	auto check = get_type_and_arg(arg, false, false);
	if (!check) return nullptr;
	auto [type, value] = check.value();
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
			if (reject_free_variables(fc | tt::ref))
				return r.with_value(false);
			// over finite traces a formula is taken as it is guarded
			value = get_spec_as_written(fc | tt::ref, true);
			by_reference = tau::get(fc | tt::ref).is(tau::history);
			if (!value) return r.with_value(false);
			if (reject_unsupported_spec(value)) return r.with_value(false);
			// A run follows infinite traces: a formula read under finite
			// semantics gets the infinite reading of its reads here, as a
			// decision gets it when it infers the formula again.
			if (!ltl_finite_routing()) {
				auto shifted = shift_forward_references<node>(value);
				if (!shifted.has_value()) {
					fail(shifted);
					return r.with_value(false);
				}
				value = shifted.value();
			}
			TAU_LOG_DEBUG << "Spec to run: " << TAU_LOG_FM(value);
			// The tau_spec path resolves the io_vars of LTL and safety
			// formulas. The definition bodies are conjoined into the
			// spec, so they are gated like the main formula, or a refused
			// formula smuggled through a def would bypass the check.
			return r.with_value(add_session_defs(spec, value, true));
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
			// The values of the uninterpreted constants are chosen
			// from the specification as written (determinism: the
			// text decides, not the order normalization leaves), and
			// its `{ }` blocks are checked there. A history reference
			// stands for the texts its entry came from (command_texts_):
			// the stored result is folded, and ordered by the session.
			// Those texts come first: a reference inside a formula
			// (`(%1) && ...`) is read as the printed form of the stored
			// result, whose order of values follows the session, and the
			// texts the entry came from must decide before it. Then the
			// command as typed, then the specification read from it.
			trefs texts;
			for (size_t i = 1; i < command_texts_.size(); ++i)
				texts.push_back(command_texts_[i]->get());
			if (!command_texts_.empty())
				texts.push_back(command_texts_.front()->get());
			if (!by_reference) texts.push_back(value);
			if (texts.empty()) texts.push_back(value);
			constant_choice_text_scope<node> choice_text(
				std::move(texts), true);
			gi = tau_api::get_interpreter(spec);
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
void repl_evaluator<BAs...>::ltl_cmd(const tt& n) {
	TAU_LOG_TRACE << "ltl_cmd/n: " << TAU_LOG_FM(n.value());

	if (reject_free_variables(n[1].get())) return;
	// the formula realizable decides: every statement starts at step 0
	tref value = get_spec_as_written(n[1].get(), true);
	if (!value) return;
	// `ltl` is gated like the other formula commands.
	if (reject_unsupported_spec(value)) return;
	// `ltl` explains the formula realizable decides and gives its verdict,
	// so it refuses what realizable refuses, as `run` refuses it, before
	// it explains anything: otherwise its trace ended in the refusal and
	// an UNKNOWN.
	if (auto accepted = tau_api::run_accepts(value, true);
		!accepted.has_value())
	{
		fail(accepted);
		return;
	}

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
					<< tau::get(n.spec) << " (warm-up " << n.lookback
					<< ")\n";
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
		// IN-R4: the synthesis backend reports "no verdict" (a slow or
		// or missing ltlsynt) as a result<T>
		// error. Print the whole report -- UNKNOWN summary plus the
		// refusal detail -- exactly once here.
		//
		// ltl_explain prints its verdict itself, so it runs inside the
		// same boundary as the api calls, writing to a buffer: a bdd
		// node table that fills during it makes that verdict unknown,
		// and then nothing of the buffer is shown, only the error.
		std::stringstream explained;
		bool table_filled = false;
		// The trace explains the formula `realizable` decides, and the
		// verdict is `realizable`'s own, so both commands read the same
		// warm-ups and always part.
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

// The update of @p text, `preview` and an update; nullopt for any other text.
inline std::optional<std::string> previewed_update(const std::string& text) {
	static constexpr std::string_view word = "preview", blank = " \t\r\n";
	const size_t at = text.find_first_not_of(blank);
	if (at == std::string::npos || text.compare(at, word.size(), word) != 0)
		return std::nullopt;
	const size_t end = at + word.size(),
		rest = text.find_first_not_of(blank, end);
	if (rest == std::string::npos || rest == end) return std::nullopt;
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
			type_name = tn.value();
		else if (tn.has_error()) {
			out.flush();
			tn.report().print(err);
		}
		if (!type_name.empty() && type_name.front() == ':')
			type_name.erase(0, 1);
		lbl << name << "[" << step << "] : "
			<< type_name << " := ";
		type_tree = get_ba_type_tree<node>(tid);
	}
	return { pending_request::stream_value, lbl.str(), stream, name, step,
		type_tree };
}

/** @internal @copydoc repl_evaluator::read_history_refs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::read_history_refs(const pending_request& asked,
	std::string& value)
{
	if (!asked.type_tree || !is_tau_type<node>(asked.type_tree)
		|| value.find('%') == std::string::npos) return;
	if (auto read = expand_formula_history_refs(value, tau::spec))
		value = std::move(*read);
	expanded_history_refs_.clear();
}

/** @internal @copydoc repl_evaluator::take_value @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::take_value(const pending_request& req,
	const std::string& value)
{
	if (running && running->values_at != req.time_point) {
		running->values.clear();
		running->values_at = req.time_point;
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
			if (auto given = running->take_given(asked.name,
				asked.time_point))
			{
				read_history_refs(asked, *given);
				out << asked.label << *given << "\n";
				take_value(asked, *given);
				return continue_preview();
			}
			pending = std::move(asked);
			reprompt();
			return;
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
	// Times exactly this invocation's synchronous work: continue_running()
	// never blocks for input, it suspends via `pending` and returns, so
	// this scope never spans the interactive wait between invocations.
	auto s = running->rep.open("run");
	bool first = true;
	typename interpreter<node>::reads_to_come to_come;
	while (running) {
		// At budget: stop cleanly but KEEP the session for a later `run`.
		if (running->steps_to_run
			&& running->steps_done >= *running->steps_to_run) {
			return;
		}
		// time_point advances iff a step produced output; api::step reports
		// an error both when it needs input and when auto_continue is false.
		const int_t tp_before = running->interp.time_point;
		// IN-R4: a mid-run pointwise-revision update can reach ltlsynt
		// (through update() -> pointwise_revision); a backend failure
		// there is a result<T> error on `st`, ended below by the same
		// genuine-step-failure path as any other step error.
		result<std::map<stream_at, std::string>> st =
			tau_api::step(running->interp);

		if (!st.has_value()) {
			const bool produced =
				running->interp.time_point != tp_before;
			// Input-independent step: output already written.
			// "continue?" prompt, mirroring C++ run(fm, ctx, N).
			// A write or serialization failure also leaves `produced`
			// set; only an awaiting stop counts the step.
			// So does a run whose inputs all come from files, for a row to come.
			if (produced && step_awaiting_input(st.report())
				&& (running->steps_to_run
					|| (running->interp.reads_files_alone()
						&& to_come.any(running->interp)))) {
				++running->steps_done;
				hide_step_pause(st.report());
				// timings on standard error, as after every step
				if (opt.print_benchmarks) {
					out.flush();
					st.report().print(err);
				} else print_warnings(st.report());
				out << "\n";
				out.flush();
				first = false;
				continue;
			}
			if (!step_awaiting_input(st.report())) {
				// A genuine step failure, not a wait for input
				// (including a synthesis backend failure mid-run):
				// report it and end the run.
				fail(st);
				s.close();
				running.reset();
				return;
			}
			// a console input stream stopped the step needing a value:
			// find it and prompt for that value (label/type are ours).
			// find_repl_pending_input sees through an ADT tuple member's
			// adt_member_input_stream/adt_tuple_reader (and this library's
			// own ownership-bridging physical-stream wrapper,
			// interpreter.tmpl.h) to the actual repl_pending_input_stream,
			// so a tuple-typed console input is found here exactly like a
			// plain one -- it's the SAME shared stream regardless of which
			// member var this loop iteration looks at (one physical stream
			// per tuple root, interpreter.tmpl.h's rebuild_inputs), so only
			// the first member reached here ever finds it still awaiting:
			// read_time_point's memo (io_context.tmpl.h) makes every other
			// member's leaf() reuse the SAME successful read once one
			// member consumes the pending value, instead of re-querying
			// the physical stream and re-flagging it awaiting.
			bool given_by_name = false;
			for (auto& [var, stream] : running->interp.inputs) {
				auto rp = find_repl_pending_input<node>(stream);
				if (!rp || !rp->awaiting()) continue;
				pending_request asked = request_for(var, rp,
					rp->awaiting_time_point());
				if (auto given = running->take_given(asked.name,
					asked.time_point))
				{
					read_history_refs(asked, *given);
					out << asked.label << *given << "\n";
					take_value(asked, *given);
					// a value it does not take is asked for again
					retry = std::move(asked);
					first = given_by_name = true;
					break;
				}
				pending = std::move(asked);
				reprompt();
				return; // suspend: wait for the answer
			}
			if (given_by_name) continue;
			// A read that failed on a stream reading a file: no prompt can
			// ask a file again, and asking the console value again would
			// read the file's next row in its place.
			auto file_read_failed = [&] {
				// the stream read() failed on, not a name another
				// diagnostic of the step carries (an unknown key of a
				// console tuple can be named like a file input)
				const std::string& name =
					running->interp.failed_read_stream;
				if (name.empty()) return false;
				for (const auto& [v, sid] : running->interp.ctx.inputs)
					if (sid != 0 && get_var_name<node>(v->get()) == name)
						return true;
				return false;
			};
			// A file with no row for the step. No value typed at a prompt
			// gives it one, so the console value typed last is not asked
			// for again, and the file is named: without it a run that
			// stops before its number of steps gives no reason.
			const std::string file_ended = running->interp.file_without_row();
			if (!file_ended.empty()) out << file_ended << "\n", out.flush();
			// no awaiting stream: a rejected value is asked again, with or
			// without a step budget
			if (first && retry && file_ended.empty() && !file_read_failed()) {
				// a diagnostic: standard error, as in the file runner,
				// after the lines the run already wrote; the timings
				// only with the benchmarks, as fail() prints them
				out.flush();
				prepare_for_print(st.report());
				if (opt.print_benchmarks) st.print(err);
				else st.report().print(idni::diagnostics::sinks{
					.error = &err, .warning = &err, .info = {} });
				// the value that failed is an earlier one when a preview
				// asked for the values of the step
				const std::string& failed =
					running->interp.failed_read_stream;
				if (!failed.empty() && failed != retry->name)
					for (auto& [var, stream] : running->interp.inputs)
						if (get_var_name<node>(var) == failed)
							if (auto rp = find_repl_pending_input<node>(
								stream))
							{
								retry = request_for(var, rp,
									retry->time_point);
								break;
							}
				// the next value that waits is the second try
				if (auto given = running->take_given(retry->name,
					retry->time_point))
				{
					read_history_refs(*retry, *given);
					out << retry->label << *given << "\n";
					take_value(*retry, *given);
					continue;
				}
				// somebody who types a command here has not noticed that
				// the run still reads values
				if (!running->exit_told || command_head_of(answer_).argument)
				{
					running->exit_told = true;
					print_warning("the run is still reading values: `quit.` "
						"ends it");
				}
				pending = *retry;
				reprompt();
				return; // suspend: wait for the answer
			}
			// A value no prompt can ask again, such as a row of a file that
			// does not parse or conflicts with the types of the run, is an
			// error of the run and not the end of its input: report it and
			// end the run.
			if (!running->interp.input_ended
				&& (!running->interp.failed_read_stream.empty()
					|| step_read_failed(st.report())))
			{
				fail(st);
				s.close();
				running.reset();
				return;
			}
			// Ended before budget (e.g. input EOF): stop, do not prompt.
			if (running->steps_to_run) return;
			// The warnings of a step taken before the pause, such as an
			// update the run declined.
			if (produced) print_warnings(st.report());
			pending = { pending_request::continue_or_quit,
				"continue? [Enter]/[q]: ", nullptr };
			reprompt();
			return; // suspend: wait for the answer
		}
		// this step produced output: print its timing right after, on
		// standard error as the file runner does (values on standard
		// output, timings and diagnostics on standard error); standard
		// output is flushed first, so the timing follows the step it
		// measures, before the next "Execution step". Then a blank line.
		++running->steps_done;
		to_come = {};
		if (opt.print_benchmarks) {
			out.flush();
			st.report().print(err);
		} else print_warnings(st.report());
		out << "\n";
		out.flush(); // the next step's header follows this step's lines
		first = false;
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

/// @brief The solver mode the solve command tree @p n requests: minimum or
/// maximum when a solver_mode node is present, general otherwise.
template <NodeType node>
solver_mode get_solver_cmd_mode(tref n) {
	using tau = tree<node>;
	if (tref solver_mode = tau::get(n).find_top(is<node, tau::solver_mode>);
		solver_mode)
	{
		typename node::type mode = tau::get(solver_mode)[0].get_type();
		return (mode == tau::solver_mode_minimum) ? solver_mode::minimum
							: solver_mode::maximum;
	} else return solver_mode::general;
}

/// @brief The type tree the `--<type>` option of the solve command tree @p n
/// names, or null without one.
template <NodeType node>
tref get_solver_cmd_type(tref n) {
	using tau = tree<node>;
	tref options = tau::get(n).find_top(is<node, tau::solve_options>);
	tref type = options ? tau::get(options).find_top(is<node, tau::type>)
		: nullptr;
	// the registry keeps a type as its `typed` wrapper
	return type ? tau::get(tau::typed, type) : nullptr;
}

/// @brief Whether the solve command tree @p n gives contradictory options:
/// both `--min` and `--max`, or two different `--<type>`. Repeating one
/// option is harmless.
template <NodeType node>
bool has_contradictory_solver_options(tref n) {
	using tau = tree<node>;
	tref options = tau::get(n).find_top(is<node, tau::solve_options>);
	if (!options) return false;
	std::set<typename node::type> modes;
	for (tref m : tau::get(options).select_all(is<node, tau::solver_mode>))
		modes.insert(tau::get(m)[0].get_type());
	// compared as written: looking the trees up in the type registry
	// would register these raw option trees in it
	std::set<std::string> types;
	for (tref t : tau::get(options).select_all(is<node, tau::type>))
		types.insert(tau::get(t).to_str());
	return modes.size() > 1 || types.size() > 1;
}

/// @brief Print a solve command's result to @p out: "no solution" for
/// nullopt, otherwise one `var := value` line per assignment. bf_t/bf_f
/// values are rendered as the typed one/zero constant of the variable's own
/// annotated type when it has one, falling back to @p type_id (the
/// command's type). A value that cannot be rendered reports to @p err.
template <NodeType node>
void print_solver_cmd_solution(std::ostream& out, std::ostream& err,
		std::optional<solution<node>>& solution, size_t type_id)
{
	using tau = tree<node>;
	using tt = tau::traverser;
	// bf_t/bf_f carry no BA type; serialize_constant renders them as the
	// type's one/zero (see the ba_constant case in tau_tree_printers). This
	// also covers the general ba_constant case, unlike a narrower dedicated
	// bf_t/bf_f branch; type_id is the fallback for untyped variables.
	if (!solution) { out << "no solution\n"; return; }

	out << "solution: {\n";
	for (auto [var, value]: solution.value()) {
		// a constant, or the value of a function: a term in x1, x2, ...
		if ((tt(value) | tau::ba_constant)
			|| tau::get(value).find_top(is<node, tau::variable>)) {
			print_binding<node>(out, var, value);
			continue;
		}
		size_t t = find_ba_type<node>(var);
		if (t == 0) t = type_id;
		std::stringstream ss;
		auto ser = serialize_constant<node>(ss, value, t);
		if (ser.has_error()) {
			ser.report().print(err);
		}
		if (!ser.has_value() || !ser.value())
			print_binding<node>(out, var, value);
		else {
			auto nm = ba_types<node>::name(t);
			if (nm.has_value())
				out << "\t" << tau::get(var).to_str() << " := { "
					<< ss.str() << " }" << nm.value() << "\n";
			else if (nm.has_error()) {
				nm.report().print(err);
			}
		}
	}
	out << "}\n";
}

/// @brief Print the interpreter memory @p memory plus a binding count to
/// @p out, io variables first in stream order, the rest by printed form.
/// Uses the type-agnostic form because memory entries span BA types and not
/// all have a resolvable one.
template <NodeType node>
void print_memory(std::ostream& out, const assignment<node>& memory) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	if (memory.empty()) {
		out << "memory: {}\n0 bindings\n";
		return;
	}
	// subtree_map order is pointer identity, not stable across runs.
	// Sort io_var keys by constant_io_comp (matching interpreter::write);
	// other keys by printed form -- constant_io_comp assumes io_var shape.
	trefs io_keys, other_keys;
	io_keys.reserve(memory.size());
	for (auto [var, value] : memory)
		((tt(var) | tau::variable | tau::io_var) ? io_keys : other_keys)
			.push_back(var);
	std::sort(io_keys.begin(), io_keys.end(), constant_io_comp<node>);
	std::sort(other_keys.begin(), other_keys.end(), [](tref a, tref b) {
		return tau::get(a).to_str() < tau::get(b).to_str();
	});
	out << "memory: {\n";
	for (tref var : io_keys)    print_binding<node>(out, var, memory.at(var));
	for (tref var : other_keys) print_binding<node>(out, var, memory.at(var));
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

/** @internal @copydoc repl_evaluator::solver_cmd_arg @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::solver_cmd_arg(const tt& n, bool as_written) const {
	tref arg = n.value_tree().first();
	while (tau::get(arg).has_right_sibling())
		arg = tau::get(arg).right_sibling();
	// each read of a stream is a variable, with a value to find
	const reads_as_written_scope values;
	if (as_written) return get_spec_as_written(arg);
	if ((n | tt::nt) != tau::solve_cmd) return get_any(arg);
	// The free functions of an entry of the history, which was read for no
	// solve, and of the definitions that are called. They are read here, before
	// get_any gives what is untyped the default type of an element.
	std::optional<size_t> type;
	if (tref t = get_solver_cmd_type<node>(n.value()); t)
		if (const size_t id = get_ba_type_id<node>(t);
			pack_owns_ba_type<node>(id)) type = id;
	tref read = arg;
	if (tau::get(arg).is(tau::history)) {
		auto entry = history_read_now(tt(arg), true);
		if (!entry) return get_any(arg); // reports it
		if (!history_usable(entry.value().second, tau::get(arg).to_str()))
			return nullptr;
		read = entry.value().first->get();
	}
	auto functions = read_free_functions<node>(read, type);
	if (!functions.has_value()) {
		fail(functions);
		return nullptr;
	}
	return get_any(functions.value() == read ? arg : functions.value());
}

/** @internal @copydoc repl_evaluator::reject_term_argument @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::reject_term_argument(const tt& n, tref value,
	std::string_view cmd) const
{
	if (tau::get(value).is(tau::wff)) return false;
	// the argument as parsed, the last child after the options: a history
	// reference prints as written (`%1`)
	tref arg = n.value_tree().first();
	while (tau::get(arg).has_right_sibling())
		arg = tau::get(arg).right_sibling();
	const std::string c(cmd);
	const std::string text = tau::get(arg).to_str();
	std::string msg = c + " needs a formula, such as an equation, and `"
		+ text + "` is a term";
	if (!tau::get(arg).is(tau::history))
		msg += "; for example: " + c + " " + text + " = 0";
	print_error(code::invalid_argument, msg);
	return true;
}

/** @internal @copydoc repl_evaluator::print_solver_result @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::print_solver_result(
	result<subtree_map<node, tref>>& res, tref value)
{
	print_benchmarks(res);
	if (!res.has_value()) {
		// a part the solver could not decide (code::unsupported_operation)
		// is no proof of unsat
		if (!report_fails_only_with(res.report(), code::unsat)) fail(res);
		else if (start_left_out_) print_error(code::unsupported_operation,
			"the history entry asks nothing before its start, where every value "
			"is a solution, and none was found after it; type the formula again");
		else out << "no solution\n";
		return;
	}
	print_warnings(res.report());
	// the printer needs the BA type of the solution, not the grammar
	// nonterminal of the argument that get_type_and_arg also returns
	std::optional<solution<node>> solution = std::move(res).value();
	print_solver_cmd_solution<node>(out, err, solution,
		find_ba_type_or_default<node>(value));
}

/// A type written in a command: the annotated text (a variable or a
/// constant) and the type after its `:`, both as offsets of the command.
struct written_type {
	size_t begin, end;  ///< the annotated text, without the annotation
	std::string type;   ///< the type, without spaces
	bool variable;      ///< whether the annotated text is a variable
};

/// The types written in the parse tree @p n of @p src, and the text of the
/// first `--<type>` option of a `solve` command (empty when none).
inline void collect_written_types(tref n, const std::string& src,
	std::vector<written_type>& out, std::string& option)
{
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return;
	const auto text = [&src](const auto& loc) {
		return loc[0] <= loc[1] && loc[1] <= src.size()
			? src.substr(loc[0], loc[1] - loc[0]) : std::string();
	};
	if (t.get_nt() == tau_parser::solve_option && option.empty()) {
		for (tref c : t.get_children())
			if (const auto& ct = tau_parser::tree::get(c); ct.is_nt()
				&& ct.get_nt() == tau_parser::type)
					option = text(t.get_location());
	}
	for (tref c : t.get_children()) {
		const auto& ct = tau_parser::tree::get(c);
		if (!ct.is_nt() || ct.get_nt() != tau_parser::typed) continue;
		std::string type = text(ct.get_location());
		std::erase_if(type, [](unsigned char ch) {
			return std::isspace(ch) || ch == ':';
		});
		size_t end = ct.get_location()[0];
		const size_t begin = t.get_location()[0];
		while (end > begin && end <= src.size() && std::isspace(
			static_cast<unsigned char>(src[end - 1]))) --end;
		if (begin <= end && end <= src.size())
			out.push_back({ begin, end, type,
				t.get_nt() == tau_parser::variable });
	}
	for (tref c : t.get_children())
		collect_written_types(c, src, out, option);
}

/** @internal @copydoc repl_evaluator::report_contradicted_type @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::report_contradicted_type(tref typed) {
	auto type = get_ba_type_name<node>(tau::get(typed).get_ba_type());
	// the name as written after a `:`, without it
	std::string other = type.has_value() ? type.value() : "";
	if (other.starts_with(":")) other.erase(0, 1);
	// The tree has lost the spelling (a bound variable is renamed, `x` to
	// `b1`), so the annotation is looked up in the user's text (cmd_text_):
	// the first one, in written order, that names the type the option
	// contradicts.
	std::vector<written_type> written;
	std::string option;
	if (!cmd_text_.empty()) {
		const std::string marked = names_marked(cmd_text_);
		limited_reading text(marked);
		tau_parser::result parsed = parse_tau_text(text,
			{ .start = tau::cli, .dynamic_ctx = &names });
		if (parsed.found)
			if (const std::optional<tref> t =
				shaped_tree_within_depth<tau_parser>(parsed,
					parse_tree_max_depth()))
					collect_written_types(*t, cmd_text_, written,
						option);
	}
	std::ranges::sort(written, {}, &written_type::begin);
	if (option.empty()) option = "the type option";
	for (const auto& w : written) {
		if (other.empty() || w.type != other) continue;
		const std::string annotated = cmd_text_.substr(w.begin,
			w.end - w.begin);
		// the place in the line the user typed, when this command is
		// read from it as typed
		const std::string at = cmd_line_ && cmd_begin_
			&& *cmd_begin_ + w.begin <= cmd_line_->size()
			? " at " + parse_hint_detail::position(*cmd_line_,
				*cmd_begin_ + w.begin) : "";
		print_error(code::invalid_argument, "solve " + option
			+ " contradicts " + annotated + ":" + w.type + at
			+ "; remove the option to keep the written type"
			+ (w.variable && option.starts_with("--")
				? ", or write " + annotated + ":" + option.substr(2)
				: std::string()));
		return;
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
	tref value = solver_cmd_arg(n);
	if (!value || reject_term_argument(n, value, "solve")) return;
	// `solve --min x = y` (`--` read as two semantic negations) is
	// refused where the semantic operators are read
	// (desugar_semantic_operators), with the form that passes the option.
	// the first option of a kind would win silently over a later one
	if (has_contradictory_solver_options<node>(n.value())) {
		print_error(code::invalid_argument, "solve got contradictory "
			"options: give at most one of --min and --max, and at "
			"most one type");
		return;
	}
	// --min and --max use the coordinates as written, including those
	// removed when a constraint folds to T (such as `x <= x`). A
	// history entry is the formula it stores, as stored: `value` is its
	// folded form, where `x <= x` is T already.
	const auto mode = get_solver_cmd_mode<node>(n.value());
	tref written = n.value_tree().first();
	while (tau::get(written).has_right_sibling())
		written = tau::get(written).right_sibling();
	// The typed command has already read its constants, and a body such
	// as { <:s> = <:s> } can already be T. Type the original argument for
	// the coordinates, as the string API does.
	if (mode != solver_mode::general && cmd_as_written_
		&& !tau::get(written).is(tau::history))
	{
		tref raw = tau::get(tau::get(cmd_as_written_).first()).first();
		while (tau::get(raw).has_right_sibling())
			raw = tau::get(raw).right_sibling();
		if (holds_unread_tau_constant<node>(raw)) written = raw;
	}
	if (tau::get(written).is(tau::history)) {
		const reads_as_written_scope values;
		if (auto entry = history_read_now(tt(written), true); entry)
			written = entry.value().first->get();
		else written = value;
	}
	std::optional<size_t> untyped_as;
	if (tref t = get_solver_cmd_type<node>(n.value())) {
		const size_t id = get_ba_type_id<node>(t);
		if (!pack_owns_ba_type<node>(id)) {
			print_error(code::invalid_argument,
				"solve names a type this build does not have",
				{{label::value, tau::get(t)[0].to_str()},
				 {label::expected, std::string(
					node::ba::types_joined())}});
			return;
		}
		// value already carries the default type, so the option applies to
		// the argument as parsed; a history entry has its types for good
		tref arg = n.value_tree().first();
		while (tau::get(arg).has_right_sibling())
			arg = tau::get(arg).right_sibling();
		const bool parsed = !tau::get(arg).is(tau::history);
		// the option types what the formula leaves untyped, and nothing else
		if (tref typed = tau::get(parsed ? arg : value).find_top([id](tref x) {
			const auto& l = tau::get(x);
			const size_t other = l.get_ba_type();
			return (l.is(tau::variable) || l.is(tau::ba_constant))
				&& other != 0 && other != untyped_type_id<node>()
				&& other != id;
		})) {
			report_contradicted_type(typed);
			return;
		}
		if (parsed) {
			const reads_as_written_scope values;
			auto typed = tau_api::infer(arg, true, id);
			if (!typed.has_value()) { fail(typed); return; }
			value = typed.value();
		}
		untyped_as = id;
	}
	// Reading the argument registered the definitions it calls simplified
	// (get_applied); the coordinates are asked of their text.
	if (mode != solver_mode::general) register_session_defs();
	auto res = solve_as_written<node>(value, mode, written, untyped_as);
	print_solver_result(res, value);
}

/** @internal @copydoc repl_evaluator::lgrs_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::lgrs_cmd(const tt& n) {
	tref value = solver_cmd_arg(n);
	if (!value || reject_term_argument(n, value, "lgrs")) return;
	// An argument that folded to T lost its variables: read it again as
	// written, so that its identity keeps them (`lgrs x = x` gives x := x).
	// Only then, so that an argument that cannot be read reports once.
	if (tau::get(value).equals_T())
		if (tref written = solver_cmd_arg(n, true); written) value = written;
	const reads_as_written_scope values;
	auto res = tau_api::lgrs(value);
	print_solver_result(res, value);
}

/** @internal @copydoc repl_evaluator::written_arg @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
tref repl_evaluator<BAs...>::written_arg(tref arg) const {
	if (!arg || !tau::get(arg).is(tau::history)) return arg;
	auto check = history_retrieve(tt(arg), true);
	return check ? check.value().first->get() : nullptr;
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
			function_call_advice(free.names.front(), free.function_in_body)));
		return true;
	}
	// inside a formula an entry keeps its variables free
	if (written == arg && free.names.size() == 1) for (size_t pos : expanded_history_refs_)
		for (const auto& n : spec_free_variables<node>(
			history_as_typed(pos)).names)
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
			is_over_time<node>(written), cmd_as_written_));
	return true;
}

// Whether @p x is the stream of a mark (zero_open_mark), by its name: the passes
// after the one that gave it may rebuild its tree, but keep its name.
template <NodeType node>
bool is_mark_of_open_read(tref x) {
	return is_io_var<node>(x)
		&& get_var_name<node>(x).starts_with(zero_open_mark_prefix);
}

// The formula @p fm with each mark, the truth value of a comparison that reads
// before step 0, at the value that makes it strongest or weakest, by the polarity
// it is read with. The reads go to @p open. Null when a stream has the name of a
// mark and is none of this command line.
template <NodeType node>
tref marks_at_bound(tref fm, bool strongest, std::vector<zero_open_mark>& open) {
	using tau = tree<node>;
	subtree_map<node, tref> fixed;
	// the marks by name, and the reads already named, each found in constant or
	// logarithmic time: a formula may hold a mark for each step before its
	// lookback
	std::unordered_map<std::string, size_t> by_name;
	for (size_t i = 0; i < zero_open_marks.size(); ++i)
		by_name.emplace(zero_open_marks[i].name, i);
	std::set<std::pair<std::string, long long>> listed;
	for (tref b : tau::get(fm).select_all([](tref x) {
		const auto& t = tau::get(x);
		return t.is(tau::bf) && t.child_is(tau::variable)
			&& t[0].child_is(tau::io_var)
			&& is_mark_of_open_read<node>(t.first()); }))
	{
		const auto at = by_name.find(get_var_name<node>(
			tau::get(b).first()));
		if (at == by_name.end()) return nullptr;
		const zero_open_mark& m = zero_open_marks[at->second];
		if (listed.emplace(m.read, m.step).second) open.push_back(m);
		const size_t type = tau::get(b).get_ba_type();
		fixed[b] = strongest != m.positive ? tau::_1(type) : tau::_0(type);
	}
	return fixed.empty() ? fm : rewriter::replace<node>(fm, fixed);
}

// The formula B that the command @p command takes, as typed, as `B || !B`, read as
// the formula of a command `valid`: B and its negation have marks of their own
// then. With all of them at their strongest it is valid exactly when on no trace
// one choice of truth values makes B true and another makes it false. (`sat` would
// not do: it asks for outputs that meet every input.)
template <NodeType node>
result<tref> or_its_negation_at_strongest(tref command) {
	using tau = tree<node>;
	using tt = typename tau::traverser;
	result<tref> r;
	use_hooks_guard<node> hooks_off(false);
	const defer_past_forward_shift_scope defer;
	const start_reads_at_zero_scope as_a_line;
	tref typed = (tt(command) | tt::only_child)[1].get();
	tref fm = tau::get(typed).is(tau::spec)
		? tt(typed) | tau::main | tt::first | tt::ref : typed;
	tref main = tau::get(fm).is(tau::ref) ? build_wff_ref<node>(fm) : fm;
	main = tau::build_wff_or(main, tau::build_wff_neg(main));
	TAU_TRY(tref line, shift_forward_references<node>(tau::get(tau::cli,
		tau::get(tau::cli_command, tau::get(tau::valid_cmd, fm == typed
			? main : rewriter::replace<node>(typed, fm, main))))));
	std::vector<zero_open_mark> open;
	return r.with_value(marks_at_bound<node>(canonize_quantifier_ids<node>(
		tau::get(line)[0][0].first()), true, open));
}

/** @internal @copydoc repl_evaluator::verdict_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
template <typename F>
tref repl_evaluator<BAs...>::verdict_cmd(const tt& n, F&& decide, bool spec) {
	// as written: folding and expansion may drop a free variable
	if (reject_free_variables(n[1].get(), !spec)) return nullptr;
	tref arg = n[1].get();
	const auto kind = n | tt::nt;
	tref written = cmd_before_shift_ ? cmd_before_shift_ : cmd_as_written_;
	std::vector<zero_open_mark> open_reads;
	if (tau::get(arg).find_top(is_mark_of_open_read<node>)) {
		// A stream the command names with the prefix of a mark as written
		// is the user's: refused as any reserved name is.
		if (written) {
			if (auto named = reserved_stream_refusal<node>(written);
				!named.has_value())
			{
				fail(named);
				return nullptr;
			}
			arg = marks_at_bound<node>(arg, kind == tau::valid_cmd,
				open_reads);
		}
		if (!written || !arg) {
			print_error(code::unsupported_operation, "a read before "
				"step 0 is not supported yet in this formula, as every "
				"statement starts at step 0");
			return nullptr;
		}
	}
	auto read = [&](tref fm, bool validity) {
		// a stored formula, and the calls applied here, are read as the
		// negation valid decides reads them
		std::optional<validity_asked_scope> asked;
		if (validity) asked.emplace();
		return get_spec_as_written(fm, true);
	};
	tref value = read(arg, kind == tau::valid_cmd);
	if (!value || reject_unsupported_spec(value)) return nullptr;
	auto res = decide(value);
	print_benchmarks(res);
	if (!res.has_value()) { fail(res); return nullptr; }
	// Whether a choice for the open reads can change the truth of the formula
	// on a trace, as it can when its negation cannot be started: `unasked` says
	// why then. Nothing when an error was printed.
	report unasked;
	auto a_choice_matters = [&]() -> std::optional<bool> {
		if (!cmd_before_shift_) return true;
		auto asked = or_its_negation_at_strongest<node>(cmd_before_shift_);
		if (!asked.has_value()) {
			unasked = asked.report();
			unasked.demote_errors_to_warnings();
			return true;
		}
		tref either = read(asked.value(), true);
		if (!either || reject_unsupported_spec(either)) return {};
		const fixpoint_trace_scope no_trace(false);
		const inner_question_scope quiet;
		auto agree = tau_api::valid(either);
		print_benchmarks(agree);
		if (!agree.has_value()) { fail(agree); return {}; }
		return !agree.value();
	};
	// The strongest formula implies the weakest. So F for the weakest is the
	// answer of sat and realizable for every choice, T that of unsat and
	// unrealizable, and T for the strongest that of valid. Any other verdict
	// stands when no choice matters, and is refused otherwise.
	const bool every_choice = open_reads.empty() || res.value()
		!= (kind == tau::sat_cmd || kind == tau::realizable_cmd);
	const std::optional<bool> matters = every_choice
		? std::optional<bool>(false) : a_choice_matters();
	if (!matters) return nullptr;
	if (*matters) {
		// every read the formula left open: any of them may decide it
		std::string reads;
		long long deepest = 0;
		for (const auto& m : open_reads)
			deepest = std::max(deepest, m.lookback);
		for (size_t i = 0; i < open_reads.size(); ++i)
			reads += (i == 0 ? ""
				: i + 1 == open_reads.size() ? " and " : ", ")
				+ open_reads[i].read + " at step "
				+ std::to_string(open_reads[i].step);
		print_error(code::unsupported_operation, (open_reads.size() == 1
			? "the read " + reads + " is a read before step 0"
			: "the reads " + reads + " are reads before step 0")
			+ ", and the formula can depend on "
			+ (open_reads.size() == 1 ? "it" : "them") + " there: every "
			"statement starts at step 0, and a stream has no value "
			"before it. "
			+ cover_read_advice<node>(written, deepest));
		print_warnings(unasked);
		return nullptr;
	}
	print_warnings(res.report());
	return res.value() ? tau::_T() : tau::_F();
}

/** @internal @copydoc repl_evaluator::unrealizable_core @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<trefs> repl_evaluator<BAs...>::unrealizable_core(const tt& n) {
	if (reject_free_variables(n[1].get())) return {};
	tref value = get_spec_as_written(n[1].get(), true);
	if (!value || reject_unsupported_spec(value)) return {};
	auto core = tau_api::unsat_core(value, true);
	print_benchmarks(core);
	if (!core.has_value()) { fail(core); return {}; }
	print_warnings(core.report());
	if (core.value().empty()) { out << "realizable\n"; return {}; }
	return std::move(core).value();
}

/** @internal @copydoc repl_evaluator::unrealizable_core_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::unrealizable_core_cmd(const tt& n) {
	if (auto core = unrealizable_core(n)) {
		// printed so that it reads back with its types
		print_all_types_scope typed;
		for (tref c : *core) out << tau::get(c) << "\n";
	}
}

/** @internal @copydoc repl_evaluator::explain_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::explain_cmd(const tt& n) {
	auto core = unrealizable_core(n);
	if (!core) return;
	out << "unrealizable core:\n";
	{
		print_all_types_scope typed;
		for (tref c : *core) out << "  " << tau::get(c) << "\n";
	}
	struct capture {
		~capture() { ltl_witness_into_report = false; }
	} restore;
	ltl_witness_into_report = true;
	// The core is Tau's, of an input unsat_core checked: a program set's
	// conjuncts read its hidden streams, which `run` refuses from the user.
	// The specification gave its warnings when its core was found.
	// The core of a term of type tau is a list of sets whose intersection
	// is empty (api::unsat_core): it is decided as that intersection, a
	// set, whose compiled specification's hidden streams are not shown.
	const bool sets = !core->empty() && std::ranges::all_of(*core,
		[](tref c) { return tau::get(c).is(tau::bf); });
	auto verdict = [&] {
		quiet_implicit_always quiet;
		if (sets) {
			tref meet = nullptr;
			{
				use_hooks_guard<node> hooks_off(false);
				for (tref c : *core)
					meet = meet ? tau::build_bf_and(meet, c) : c;
			}
			return tau_api::decide_realizable(meet);
		}
		return tau_api::decide_realizable(tau::build_wff_and(*core));
	}();
	print_benchmarks(verdict);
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

/** @internal @copydoc repl_evaluator::def_rr_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_rr_cmd(const tt& n) {
	// grammar: rec_relation => ref ":=" (capture | ref | wff | bf)
	tref def = n | tt::first | tt::ref;
	const auto& t = tau::get(def);
	// Reading the definition recorded the members of its tuple formals; a
	// definition refused below is not stored, so its symbol's records are
	// put back as they were, and a call keeps reading the stored one.
	struct formals_restore {
		io_context<node>& io;
		const decltype(io_context<node>::adt_formals)& before;
		size_t sym;
		bool stored = false;
		~formals_restore() {
			if (stored) return;
			std::erase_if(io.adt_formals, [this](const auto& e) {
				return e.first[0] == sym; });
			for (const auto& e : before)
				if (e.first[0] == sym) io.adt_formals.insert(e);
		}
	} formals_guard{ *definitions<node>::instance().get_io_context(),
		adt_formals_before_, [&]() -> size_t {
			// the head reaches here as written (a ref) or wrapped by type
			// inference (wff > wff_ref > ref, bf > bf_ref > ref): its
			// symbol is the first child of the ref below the wrappers
			tref n = t[0].get();
			while (n && !tau::get(n).is(tau::ref)) {
				const auto& w = tau::get(n);
				if (w.children_size() == 0 || !(w.is(tau::bf)
					|| w.is(tau::bf_ref) || w.is(tau::wff)
					|| w.is(tau::wff_ref))) return size_t{0};
				n = w.first();
			}
			if (!n || tau::get(n).children_size() == 0) return size_t{0};
			const auto& sym = tau::get(tau::get(n).first());
			return sym.is_string() ? sym.get_string_id() : size_t{0};
		}() };
	// Reject a definition that can never be used before it is stored, so
	// that using it hangs the unfolding (issue 20) and so that it does not
	// invalidate every later command by sitting in the definition list.
	if (tref ref = get_unbindable_relative_offset<node>(
		t[0].get(), t[1].get()); ref)
	{
		print_error(code::invalid_argument,
			"Definition cannot use the relative offset: its head "
			"declares no offset to bind it. Give the head an offset, "
			"as in f[n](x), or use a fixed offset",
			{{label::value, truncate_for_message(tau::get(def).to_str())},
			 {label::name, truncate_for_message(tau::get(ref).to_str())}});
		return;
	}
	// A stream named with a prefix Tau keeps for its own streams is
	// refused here, as a stream definition refuses it and as `run` refuses
	// it in a spec file: every later specification of the session is
	// assembled with this definition.
	if (auto named = reserved_stream_refusal<node>(def);
		!named.has_value())
	{
		fail(named);
		return;
	}
	// A type the pack does not own and no earlier line declared (an alias
	// declared after the definition) is never resolved in the stored
	// definition, whose calls would then fail on it.
	{
		std::set<std::string> declared;
		for (const htref& hd : type_defs)
			declared.insert(dict(tt(hd->get()) | tau::new_type_name
				| tt::data));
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
			print_error(code::type_error, "Definition names a type that "
				"is neither declared nor one of "
				+ std::string(node::ba::types_joined())
				+ ": declare a type before the definitions that use it",
				{{label::name, name},
				 {label::value, truncate_for_message(
					tau::get(def).to_str())}});
			return;
		}
	}
	// Checked against the registered definitions before it is stored,
	// as the api checks one: a case whose types disagree with its
	// family's, or a call that can never match the definition it calls,
	// refuses it -- an offset-free (fixed-point) call to an indexed
	// family and a call to a predicate included, which the typed parse
	// does not check (validate_new_definition).
	if (auto checked = validate_new_definition<node>(
		definitions<node>::instance().get_sym_defs(),
		t[0].get(), t[1].get()); !checked.has_value())
	{
		fail(checked);
		return;
	}
	// A definition of a head already defined replaces it in place, and a
	// recurrence the definitions without an index of its name, as
	// definitions::add does: every spec is assembled from rr_defs, so a
	// kept old rule would still be applied. The heads are compared up to
	// their types, as the registry and validate_new_definition do: the
	// registry holds one rule per head, so a list that kept both
	// `p(x:bv[8])` and `p(x:bv[16])` would give every later spec cases
	// that disagree on their argument types.
	auto place = rr_def_places.put(untyped_definition_head<node>(t[0].get()));
	const size_t idx = place.at;
	tref typed = cmd_before_shift_ ? tt(cmd_before_shift_) | tau::def_rr_cmd
		| tau::rec_relation | tt::ref : nullptr;
	if (!typed) typed = def;
	const typed_definition text{ cmd_text_, arith_overflow_off,
		rounding_mode, opt.charvar, ltl_finite_routing() };
	for (size_t i : place.out)
		print_warning("this recurrence replaces a definition without an "
			"index: a call without an index asks for its fixed point",
			{{label::value, truncate_for_message(
				tau::get(rr_defs[i]->get())[0].to_str())}});
	definition_places<node>::take_out(rr_defs, place);
	definition_places<node>::take_out(rr_texts_, place);
	definition_places<node>::take_out(rr_defs_typed, place);
	// The tree caches are keyed on formulas, and a tau constant that
	// calls the definition is the same tree under the new body: a
	// result kept for it would answer from the old one.
	if (!place.out.empty() || (idx < rr_defs.size()
		&& rr_defs[idx]->get() != def)) tau::clear_caches();
	place.out.clear();
	if (idx < rr_defs.size()) {
		// `g(x:sbf, y:sbf)` and `g(x:P)`, P of two members of sbf, are
		// one head once a tuple is split into its members. The later
		// replaces the earlier, as of any two definitions of one head,
		// but that is not seen in what was typed, so it is said.
		const tref old_head = tau::get(rr_defs[idx]->get())[0].get();
		if (written_parameters<node>(old_head)
			!= written_parameters<node>(t[0].get()))
				print_warning("this definition replaces one of another "
					"number of parameters: a tuple parameter is one "
					"parameter per member",
					{{label::value, truncate_for_message(
						tau::get(old_head).to_str())}});
	}
	definition_places<node>::put_at(rr_defs, place, tau::geth(def));
	definition_places<node>::put_at(rr_texts_, place, text);
	definition_places<node>::put_at(rr_defs_typed, place, tau::geth(typed));
	formals_guard.stored = true;
	out << "[" << idx + 1 << "] "
		<< definition_text<node>(rr_defs[idx]->get()) << "\n";
	// Register definition head early so type inference recognizes it
	tt rrt(session_def(idx));
	htref head = rrt | tt::first | tt::handle;
	htref body = rrt | tt::second | tt::handle;
	if (head) definitions<node>::instance().add(head, body);
	read_again_for(idx);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<tref> repl_evaluator<BAs...>::read_definition(size_t i,
	const htrefs& heads, tref& before_shift) const
{
	const auto& typed = rr_texts_[i];
	overflow_mode_scope keep_overflow(typed.overflow_off);
	rounding_mode_scope keep_rounding(typed.rounding);
	struct charvar_scope {
		bool now, typed;
		charvar_scope(bool now, bool typed) : now(now), typed(typed) {
			if (now != typed) tau_api::set_charvar(typed); }
		~charvar_scope() {
			if (now != typed) tau_api::set_charvar(now); }
	} keep_charvar(opt.charvar, typed.charvar);
	typename definitions<node>::reading_scope reading(nullptr);
	auto options = get_options<node>(tau::rec_relation, true);
	options.definition_heads = &heads;
	options.session_type_defs = &type_defs;
	options.reget_with_hooks = false;
	options.defer_past_forward_shift = true;
	options.before_shift = &before_shift;
	return tau::get(typed.text, options);
}

/** @internal @copydoc repl_evaluator::read_again_for @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::read_again_for(size_t defined) {
	const tref head = unwrap_to_ref<node>(
		tau::get(rr_defs[defined]->get())[0].get());
	if (!head) return;
	const auto sig = get_rr_sig<node>(head);
	const std::string name = dict(sig.name);
	// a call of any other name was left as a call, which finds the definition
	if (!call_read_as_operation(name, sig.arg_arity)) return;
	bool changed = false;
	for (size_t i = 0; i < rr_defs.size(); ++i) {
		const typed_definition& typed = rr_texts_[i];
		if (i == defined || !definition_calls(typed.text, name,
			sig.arg_arity)) continue;
		if (typed.finite != ltl_finite_routing()
			&& holds_tau_value<node>(rr_defs_typed[i]->get())) continue;
		auto& defs = definitions<node>::instance();
		tref before_shift = nullptr;
		auto again = read_definition(i, *defs.get_definition_heads(), before_shift);
		if (again.has_value() && again.value()
			&& validate_new_definition<node>(defs.get_sym_defs(),
				tau::get(again.value()).first(), tau::get(again.value()).second(),
				true).has_value()) {
			rr_defs[i] = tau::geth(again.value());
			// and as typed, for the other trace semantics (session_def)
			rr_defs_typed[i] = before_shift ? tau::geth(before_shift) : rr_defs[i];
			tt def(session_def(i));
			defs.add(def | tt::first | tt::handle,
				def | tt::second | tt::handle, false);
			changed = true;
		} else out << "[" << i + 1 << "] was typed before " << name
			<< " and does not call it: define it again\n";
	}
	if (changed) tau::clear_caches();
}

/** @internal @copydoc repl_evaluator::def_list_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_list_cmd() {
	auto& defs = definitions<node>::instance();
	if (rr_defs.empty()) out << "Definitions: empty\n";
	else out << "Definitions:\n";
	for (size_t i = 0; i < rr_defs.size(); i++)
		out << "    [" << i + 1 << "] "
			<< definition_text<node>(rr_defs[i]->get()) << "\n";
	// numbered as def_type_cmd numbers them
	if (type_defs.empty()) out << "Types: empty\n";
	else out << "Types:\n";
	for (size_t i = 0; i < type_defs.size(); i++)
		out << "    [" << i + 1 << "] "
			<< tau::get(type_defs[i]->get()).to_str() << "\n";
	if (io_defs.empty()) out << "Streams: empty\n";
	else out << "Streams:\n";
	for (size_t i = 0; i < io_defs.size(); i++)
		out << "    [" << i + 1 << "] "
			<< tau::get(io_defs[i]->get()).to_str() << "\n";
	out << *defs.get_io_context();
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
		out << definition_text<node>(rr_defs[static_cast<size_t>(n)
			- 1]->get()) << "\n";
		return;
	}
	print_error(code::invalid_argument, "Definition does not exist",
		{{label::name, std::to_string(n)}});
	return;
}

/** @internal @copydoc repl_evaluator::def_stream_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_stream_cmd(const tt& n) {
	tref def = n | tt::first | tt::ref;
	// tree<node>::geth() asserts on a null tref, and the read sites
	// below would dereference it anyway.
	if (!def) {
		print_error(code::invalid_argument, "Invalid stream definition");
		return;
	}
	// IN-R6: `w_` is a reserved internal prefix -- the interpreter names
	// hidden streams w_<...> (program-set streams), so a user stream with
	// that prefix would collide with them.
	if (tref name_node = tau::get(def).first(); name_node) {
		const std::string sname = tau::get(name_node).to_str();
		if (is_reserved_stream_name(sname)) {
			print_error(code::invalid_argument,
				"Stream name uses a reserved internal prefix",
				{{label::name, sname}});
			return;
		}
	}
	// A redeclaration replaces the earlier definition of the stream, as
	// def_type_cmd() does for a type: the last definition wins (README,
	// "Errors and re-declaration"). Without this, `defs` listed both and
	// add_session_defs() added both to the spec. A redeclaration the type
	// check refuses (another type for the name) never gets here. A stream
	// is named by the string id of its head, as in is_adt_io_def().
	auto stream_sid = [](tref d) {
		tref head = tt(d) | tt::first | tt::ref;
		return head ? tau::get(head).get_string_id() : size_t{0};
	};
	if (size_t sid = stream_sid(def); sid)
		std::erase_if(io_defs, [&](const htref& hd) {
			return stream_sid(hd->get()) == sid;
		});
	io_defs.push_back(tau::geth(def));
	// The reading of the line registered the stream only: it is declared,
	// and so an input of every program of a set, when this command runs. A
	// command before it on the line does not see it; what was decided
	// without it is no answer now, nor what was decided with the stream
	// of another type (a definition again replaces the earlier one).
	if (auto* ctx = definitions<node>::instance().get_io_context())
		(void)ctx->declare(tau::get(tau::variable,
			tau::get(tau::io_var, tau::get(def).first())));
	tau::clear_caches();
	size_t idx = io_defs.size() - 1;
	out << "[" << idx + 1 << "] " << tau::get(io_defs[idx]->get()).to_str() << "\n";
}

/** @internal @copydoc repl_evaluator::def_type_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::def_type_cmd(const tt& n) {
	tref def = n | tt::first | tt::ref;
	size_t name_sid = tt(def) | tau::new_type_name | tt::data;
	// A redeclaration (same type name) replaces the earlier entry rather
	// than piling up: session_type_defs (get_options, threaded into
	// adt_registry::build via adt_flatten) always wants THIS session's
	// latest definition for a name to reach later lines, and the vector
	// otherwise grows unboundedly across a long REPL session re-declaring
	// the same type. Declaration order of the surviving entries is not
	// otherwise preserved (the redeclaration moves to the back); build()'s
	// own last-def-wins-in-vector-order semantics only matter for a session
	// list with duplicates, which this keeps from ever happening.
	std::erase_if(type_defs, [&](const htref& hd) {
		return (tt(hd->get()) | tau::new_type_name | tt::data) == name_sid;
	});
	type_defs.push_back(tau::geth(def));
	size_t idx = type_defs.size() - 1;
	out << "[" << idx + 1 << "] "
		<< tau::get(type_defs[idx]->get()).to_str() << "\n";
}

/// The source spans of the history references in the parse tree @p n that
/// stand for a formula, in source order: as a whole formula (`wff =>
/// history`), or alone as what a command takes. Where the latter begin goes
/// into @p alone too. @p parent is the kind of the node above @p n.
inline void collect_formula_history_refs(tref n,
	std::vector<std::array<size_t, 2>>& out,
	std::set<size_t>* alone = nullptr, size_t parent = 0)
{
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return;
	const size_t nt = t.get_nt();
	if (nt == tau_parser::history && reads_history_as_typed(parent)) {
		const auto loc = t.get_location();
		out.push_back({ loc[0], loc[1] });
		if (alone && !is_parsed_wff(parent)) alone->insert(loc[0]);
		return;
	}
	for (tref c : t.get_children())
		collect_formula_history_refs(c, out, alone, nt);
}

/// Whether the parse tree @p n holds a node of a kind @p asked says yes to.
template <typename Asked>
bool parse_tree_holds(tref n, const Asked& asked) {
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return false;
	if (asked(t.get_nt())) return true;
	for (tref c : t.get_children())
		if (parse_tree_holds(c, asked)) return true;
	return false;
}

/// The source spans of the commands of the parse tree @p n, in order.
inline void collect_cli_command_spans(tref n,
	std::vector<std::array<size_t, 2>>& out)
{
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return;
	if (t.get_nt() == tau_parser::cli_command) {
		const auto loc = t.get_location();
		out.push_back({ loc[0], loc[1] });
		return;
	}
	for (tref c : t.get_children()) collect_cli_command_spans(c, out);
}

/// The question of the command `realizable U after H` or `unrealizable U after
/// H` in the parse tree @p n of @p text.
inline std::optional<after_question> after_question_of(tref n,
	const std::string& text)
{
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return std::nullopt;
	if (t.get_nt() != tau_parser::after_cmd) {
		for (tref c : t.get_children())
			if (auto q = after_question_of(c, text)) return q;
		return std::nullopt;
	}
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

/// Whether the byte @p c continues a UTF-8 sequence (10xxxxxx).
inline bool utf8_continuation_byte(char c) {
	return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

/// The number of characters in the bytes [@p from, @p to) of @p s: a byte
/// that continues a UTF-8 sequence starts none.
inline size_t characters_in(const std::string& s, size_t from, size_t to) {
	size_t n = 0;
	for (size_t k = from; k < to && k < s.size(); ++k)
		if (!utf8_continuation_byte(s[k])) ++n;
	return n;
}

/// The number of bytes of the UTF-8 character that starts at byte @p at of
/// @p s, or 0 when no valid one starts there (a continuation byte, a cut
/// sequence, an overlong form, a surrogate or a value past U+10FFFF).
inline size_t utf8_char_size(const std::string& s, size_t at) {
	if (at >= s.size()) return 0;
	auto u = [&s](size_t k) { return static_cast<unsigned char>(s[k]); };
	const unsigned char c = u(at);
	if (c < 0x80) return 1;
	size_t n = 0;
	unsigned char lo = 0x80, hi = 0xBF; // the range of the second byte
	if (c >= 0xC2 && c <= 0xDF) n = 2;
	else if (c >= 0xE0 && c <= 0xEF) {
		n = 3;
		if (c == 0xE0) lo = 0xA0;
		if (c == 0xED) hi = 0x9F;
	} else if (c >= 0xF0 && c <= 0xF4) {
		n = 4;
		if (c == 0xF0) lo = 0x90;
		if (c == 0xF4) hi = 0x8F;
	} else return 0;
	if (at + n > s.size() || u(at + 1) < lo || u(at + 1) > hi)
		return 0;
	for (size_t k = 2; k < n; ++k)
		if (!utf8_continuation_byte(s[at + k])) return 0;
	return n;
}

/// @p text with each byte that is no part of a valid UTF-8 character, and
/// each control byte other than tab, line feed and carriage return, written
/// as \xNN, as the parser writes such a byte it quotes: the text is valid
/// UTF-8 and shows each of its bytes.
inline std::string visible_utf8(const std::string& text) {
	static const char* hex = "0123456789abcdef";
	std::string out;
	out.reserve(text.size());
	for (size_t k = 0; k < text.size(); ) {
		const unsigned char c = static_cast<unsigned char>(text[k]);
		const size_t n = utf8_char_size(text, k);
		if (n == 0 || c == 0x7F
			|| (c < 0x20 && c != '\t' && c != '\n' && c != '\r'))
		{
			out += "\\x";
			out += hex[c >> 4];
			out += hex[c & 15];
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
	const size_t start = loc - (col - 1);
	return lead + what + " at " + std::to_string(line) + ":"
		+ std::to_string(1 + characters_in(src, start, loc))
		+ " (" + std::to_string(1 + characters_in(src, 0, loc))
		+ "): " + excerpt;
}

/// The report of braces around a term of type tau (`{ {A}:tau }`,
/// `{{ A }}`) in the line @p src that the parse tree @p n was read from,
/// placed at the outer brace as the parser places a syntax error (line,
/// column and offset in characters); empty when no constant of @p n holds
/// such a term. The grammar reads such braces as a constant whose body
/// begins with a brace group, and the parse of the constant refuses it
/// (parse_tau) without knowing where it stands in the line.
inline std::string tau_term_braces_error(tref n, const std::string& src) {
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return {};
	if (t.get_nt() == tau_parser::ba_constant) {
		for (tref c : t.get_children()) {
			const auto& ct = tau_parser::tree::get(c);
			if (!ct.is_nt() || ct.get_nt() != tau_parser::source) continue;
			const auto body = ct.get_location();
			if (body[0] > body[1] || body[1] > src.size()) break;
			if (classify_brace_body(std::string_view(src).substr(body[0],
				body[1] - body[0])) == brace_body_kind::other) break;
			const auto at = t.get_location();
			const size_t loc = std::min<size_t>(at[0], src.size());
			const size_t end = std::max(loc,
				std::min<size_t>(at[1], src.size()));
			size_t line = 1, start = 0;
			for (size_t k = 0; k < loc; ++k)
				if (src[k] == '\n') { ++line; start = k + 1; }
			return "Syntax Error: braces around a term of type tau at "
				+ std::to_string(line) + ":"
				+ std::to_string(1 + characters_in(src, start, loc))
				+ " (" + std::to_string(1 + characters_in(src, 0, loc))
				+ "): " + truncate_for_message(src.substr(loc, end - loc))
				+ "\nhint: " + std::string(tau_term_in_braces_hint);
		}
	}
	for (tref c : t.get_children())
		if (auto e = tau_term_braces_error(c, src); !e.empty()) return e;
	return {};
}

/** @internal @copydoc repl_evaluator::collect_constant_history_refs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::collect_constant_history_refs(tref n,
	const std::string& src, size_t offset,
	std::vector<std::array<size_t, 2>>& out)
{
	const auto& t = tau_parser::tree::get(n);
	if (!t.is_nt()) return;
	if (t.get_nt() != tau_parser::ba_constant) {
		for (tref c : t.get_children())
			collect_constant_history_refs(c, src, offset, out);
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
			std::string type = src.substr(loc[0], loc[1] - loc[0]);
			std::erase_if(type, [](char ch) {
				return ch == ':' || std::isspace(
					static_cast<unsigned char>(ch)); });
			if (type != "tau") return;
		}
	}
	if (!text_of) return;
	const auto loc = tau_parser::tree::get(text_of).get_location();
	const std::string inner = src.substr(loc[0], loc[1] - loc[0]);
	if (inner.find('%') == std::string::npos) return;
	const std::string marked = names_marked(inner);
	limited_reading text(marked);
	tau_parser::result parsed = parse_tau_text(text,
		{ .dynamic_ctx = &names });
	if (!parsed.found) return; // the constant's parser reports it
	const std::optional<tref> shaped =
		shaped_tree_within_depth<tau_parser>(parsed,
			parse_tree_max_depth());
	if (!shaped) return;
	std::vector<std::array<size_t, 2>> refs;
	collect_formula_history_refs(*shaped, refs);
	for (const auto& [b, e] : refs)
		out.push_back({ offset + loc[0] + b, offset + loc[0] + e });
	collect_constant_history_refs(*shaped, inner, offset + loc[0], out);
}

/** @internal @copydoc repl_evaluator::names_marked @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::string repl_evaluator<BAs...>::names_marked(const std::string& text) const {
	auto& defs = definitions<node>::instance();
	return with_names_marked<node>(text, defs.get_io_context(),
		defs.get_definition_heads(), line_names_, &type_defs, true);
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
		if (!tree || parse_tree_holds(*tree, [](size_t nt) {
			return nt == tau_parser::history_store_cmd; })) return again;
	}
	// Preserve the original error and the decision whether to wait for
	// another line. A parse result borrows the text until the next parse.
	marked.swap(pending);
	text.restart();
	return parse_tau_text(text, options);
}

/** @internal @copydoc repl_evaluator::expand_formula_history_refs @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<std::string> repl_evaluator<BAs...>::expand_formula_history_refs(
	const std::string& src, size_t start)
{
	std::string marked = names_marked(src);
	limited_reading text(marked);
	tau_parser::result parsed = parse_repl_text(text, marked,
		{ .start = start, .dynamic_ctx = &names });
	if (!parsed.found) return src; // make_cli reports it
	// make_cli refuses a line nested too deep to shape
	const std::optional<tref> shaped =
		shaped_tree_within_depth<tau_parser>(parsed,
			parse_tree_max_depth());
	if (!shaped) return src;
	const tref ptree = *shaped;
	std::vector<std::array<size_t, 2>> refs;
	std::set<size_t> alone;
	collect_formula_history_refs(ptree, refs, &alone);
	// A reference inside a tau constant is read with the constant's text,
	// which make_cli does not splice into: it is always pasted as text.
	std::set<size_t> in_constants;
	{
		std::vector<std::array<size_t, 2>> inner;
		collect_constant_history_refs(ptree, src, 0, inner);
		for (const auto& span : inner) {
			in_constants.insert(span[0]);
			refs.push_back(span);
		}
		std::sort(refs.begin(), refs.end());
	}
	auto holds = [ptree](auto... nts) {
		return parse_tree_holds(ptree, [&](size_t nt) {
			return ((nt == static_cast<size_t>(nts)) || ...); });
	};
	// An entry a decision or a run over infinite traces refuses
	// (H_relative) is refused here, before the line is read, where the
	// command decides or runs it: in a decision or a run, unless a
	// semantic operator or a call is written in the line, which
	// get_spec_as_written checks once the line is
	// read, and in a definition or a value a run reads, which take the
	// entry as it is stored and that no later decision sees as an entry.
	const bool infinite = !ltl_finite_routing();
	const bool kept_apart = infinite && (start != tau::cli
		|| holds(tau_parser::rec_relation));
	const bool decides = infinite && parse_tree_holds(ptree, decides_or_runs)
		&& !holds(tau_parser::wff_semantic_neg, tau_parser::wff_sem_and,
			tau_parser::wff_sem_or, tau_parser::ref);
	// for a solver a read is a value, over any traces
	const bool solves = holds(tau_parser::solve_cmd, tau_parser::lgrs_cmd);
	std::string out = src;
	// right to left, so the spans still to replace keep their offsets
	for (auto it = refs.rbegin(); it != refs.rend(); ++it) {
		const auto [b, e] = *it;
		const std::string ref = src.substr(b, e - b);
		// %N is the N-th entry; % and %-N count back from the last
		const bool relative = ref.size() == 1 || ref[1] == '-';
		const std::string digits = ref.substr(relative
			? std::min<size_t>(2, ref.size()) : 1);
		// c is a digit (history_id => digits), so c - '0' is 0 to 9;
		// above max_history_position the position is refused as tree::get
		// refuses it, whatever the history holds
		uint64_t k64 = 0;
		for (char c : digits) {
			k64 = k64 * 10 + static_cast<uint64_t>(c - '0');
			if (k64 > max_history_position) {
				print_error(code::out_of_range,
					history_position_out_of_range(),
					{{label::value, digits}});
				return std::nullopt;
			}
		}
		const auto found = history_position(relative,
			static_cast<size_t>(k64), H.size());
		if (!found) {
			out_history_missing(ref);
			return std::nullopt;
		}
		const size_t pos = *found;
		if (!history_usable(pos, ref)) return std::nullopt;
		// a reference standing as a formula holds a formula, as a command
		// argument that is one does (get_); a stored bare call such as
		// p(y) is a ref, which reads as a formula once its text is pasted.
		// A stored term, such as a set of programs a semantic expression
		// was stored as, is taken alone, as a reference, or written out.
		const auto& h = tau::get(H[pos]->get());
		const bool formula = h.is(tau::wff) || h.is(tau::ref);
		if (!formula && !alone.contains(b)) {
			print_error(code::invalid_argument, h.is(tau::bf)
				? "Argument has a wrong type: the entry is a term, and "
					"a history reference in a formula stands for a "
					"formula; give the entry alone as a command's "
					"argument, or write it out to combine it"
				: "Argument has a wrong type", {{label::value, ref}});
			return std::nullopt;
		}
		// A decision, a run or a definition refuses it, and over finite
		// traces any command that finds it derived over infinite ones.
		if ((history_relative(pos) && (kept_apart || decides))
			|| (!solves && refused_over_finite(pos)))
		{
			refuse_relative_entry(ref);
			return std::nullopt;
		}
		if (!formula) continue;
		expanded_history_refs_.push_back(pos);
		// A formula of the history stays a reference in a command:
		// make_cli splices it in its place, as it was typed
		// (history_lookup).
		// It keeps its names, types and constants, which its printed text
		// does not carry in every case (a name read under `charvar off`,
		// the width of a binder), and its free variables stay free under
		// the binders around it. So does any entry under `overflow off`,
		// and one that holds a node marked exact, also inside its tau
		// constants (off_history_exact). A stored bare call (a ref) under
		// `overflow on` is read from its text with the command. The choice
		// depends on the entry's tree alone, never on how, where or after
		// what it was stored.
		const bool exact = opt.overflow_off
			|| off_history_exact<node>(H[pos]->get());
		const bool in_constant = in_constants.contains(b);
		if (start == tau::cli && !in_constant
			&& (exact || tau::get(H[pos]->get()).is(tau::wff))) continue;
		if (exact && in_constant) {
			// The text of a tau constant is parsed apart from the line:
			// a reference left in it would reach the constant raw.
			print_error(code::invalid_argument, "a history reference "
				"inside a tau constant is not read under `overflow off`, "
				"or for an entry that holds an exact node: write the "
				"formula", {{label::value, ref}});
			return std::nullopt;
		}
		if (exact) {
			// A tau value a run reads (tau::spec) goes to its stream as
			// text, never through make_cli: a reference left in it would
			// reach the run raw. Printed as text the entry would lose
			// what keeps it exact, so the value is refused and asked again.
			print_error(code::invalid_argument, "a history reference in "
				"a value a run reads is not read under `overflow off`, or "
				"for an entry that holds an exact node: write the value",
				{{label::value, ref}});
			return std::nullopt;
		}
		// The formula as it was typed (history_as_typed), with every
		// type written out: the text is parsed again, and an untyped
		// variable would take the default type there.
		print_all_types_scope all_types;
		// and as plain text, whatever the console shows: the escape codes
		// of colours and highlighting would be read as part of the command
		struct plain_text_scope {
			bool highlighting = pretty_printer_highlighting;
			bool indenting = pretty_printer_indenting;
			plain_text_scope() {
				pretty_printer_highlighting = false;
				pretty_printer_indenting = false;
			}
			~plain_text_scope() {
				pretty_printer_highlighting = highlighting;
				pretty_printer_indenting = indenting;
			}
		} plain_text;
		const std::string text =
			tau::get(history_as_typed(pos)).to_str();
		out.replace(b, e - b, "(" + text + ")");
	}
	return out;
}

template <typename... BAs>
requires BAsPack<BAs...>
result<bool> repl_evaluator<BAs...>::check_trace(tref value, bool finite) const {
	result<bool> r;
	if (finite == ltl_finite_routing() || !holds_tau_value<node>(value))
		return r.with_value(true);
	r.error(code::unsupported_operation,
		std::string("a constant of type tau was read under `ltl-semantics ")
			+ (finite ? "finite" : "infinite") + "`. Please type the line again",
		{{label::value, truncate_for_message(tau::get(value).to_str())}});
	return r;
}

/** @internal @copydoc repl_evaluator::history_usable @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::history_usable(size_t pos,
	const std::string& ref) const
{
	if (pos < H.size() && history_infinite(pos) == ltl_finite_routing()) {
		auto checked = check_trace(history_as_typed(pos), !history_infinite(pos));
		if (!checked.has_value()) { fail(checked); return false; }
	}
	// An exact tree (typed under `overflow off`) computes every operator
	// at a width where it cannot wrap: as a tree it means the same under
	// `overflow on`. A tree typed under `overflow on` whose arithmetic can
	// wrap (`+ - * / % << >>`, not marked exact) means modular arithmetic,
	// which `overflow off` does not give: it is used under `overflow on`
	// only. min and max mean the same in both modes. Both the entry and
	// the formula it stands for as typed (history_as_typed), which a
	// reference inside a formula and a decision read, are checked.
	if (!opt.overflow_off || pos >= H.size()
		|| (!off_has_modular_arith<node>(H[pos]->get())
			&& !off_has_modular_arith<node>(
				as_read_now(history_as_typed(pos)))))
		return true;
	print_error(code::type_error, "the history entry " + ref
		+ " holds arithmetic typed under `overflow on`, which can wrap: "
		"use it under `overflow on`, or write the formula again");
	return false;
}

/** @internal @copydoc repl_evaluator::make_cli @endinternal */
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
	auto reset = [](auto& m, const auto& old, auto&& reserved) {
		for (auto it = m.begin(); it != m.end();) {
			if (!reserved(it->first)) { ++it; continue; }
			if (auto b = old.find(it->first); b != old.end()) {
				it->second = b->second;
				++it;
			} else it = m.erase(it);
		}
		for (const auto& [k, v] : old)
			if (reserved(k) && !m.contains(k)) m.emplace(k, v);
	};
	auto by_var = [&](const htref& k) { return reserved_var(k->get()); };
	reset(now.types, before.types, by_var);
	reset(now.inputs, before.inputs, by_var);
	reset(now.outputs, before.outputs, by_var);
	reset(now.adt_streams, before.adt_streams,
		[](size_t sid) { return is_reserved_stream_name(dict(sid)); });
	auto by_name = [](const std::string& n) {
		return is_reserved_stream_name(n); };
	reset(now.input_remaps, before.input_remaps, by_name);
	reset(now.output_remaps, before.output_remaps, by_name);
	reset(scope, scope_before, reserved_var);
}

template <typename... BAs>
requires BAsPack<BAs...>
result<tref> repl_evaluator<BAs...>::make_cli(const std::string& src,
	std::vector<size_t>* lengths)
{
	result<tref> r;
	// The line is read as typed, each byte of it: '#' comments are left to
	// the grammar, which tells them from the `#` of a {#b...} constant, and
	// a byte no rule takes, a control byte say, is reported where it is.
	const std::string& filt = src;
	// The line is typed under the session's arithmetic, or, for a run that
	// eval planned, under the run's mode (which a `reset` at its start may
	// have changed), as a whole.
	arith_overflow_off = run_mode_ ? *run_mode_ : opt.overflow_off;
	rounding_mode = opt.rounding;
	struct planned_scope {
		bool saved = arith_planned_run;
		explicit planned_scope(bool on) { arith_planned_run = on; }
		~planned_scope() { arith_planned_run = saved; }
	} planned(run_mode_.has_value());
	std::string marked = names_marked(filt);
	limited_reading text(marked, deadline_due(reading_deadline_));
	tau_parser::result result = parse_repl_text(text, marked,
		{ .start = tau::cli, .dynamic_ctx = &names });
	// a line read past the time limit runs none of its commands
	if (text.stopped()) {
		error = true;
		r.error(code::runtime_error,
			std::string(limit_message(limit_kind::time)));
		r.print(err);
		return r;
	}
	if (!result.found) {
		auto msg = unmarked_error(result.parse_error
			.to_str(tau_parser::error::info_lvl::INFO_BASIC),
			filt, result.parse_error.loc);
		// a command that ends too early waits for its next line, unless
		// no line follows
		if (whole_input_ || !result.parse_error.at_eof())
		{
			// the session's declared types are valid annotations
			std::vector<std::string> declared;
			for (const htref& hd : type_defs)
				declared.push_back(dict(tt(hd->get())
					| tau::new_type_name | tt::data));
			// the hint is about the place where the parser gave up
			const size_t stop = result.parse_error.at_eof()
				? filt.size()
				: std::min(result.parse_error.loc, filt.size());
			const typed_text_scope typed(filt, &is_declared_stream<node>);
			std::string hint = classify_parse_error<node>(filt,
				declared, { .offset = stop });
			error = true;
			// The parser's message plus the hint is the report; it is
			// printed here because eval()'s result<int> return carries
			// REPL quit codes, not a report.
			// The parser counts the column in bytes and quotes a byte
			// outside ASCII alone, half of a character: the report
			// counts characters, quotes whole ones, and writes a byte
			// that is no text as \xNN.
			const auto& pe = result.parse_error;
			r.error(code::parse_error, visible_utf8(
				parse_error_in_characters(msg, filt, pe.line,
					pe.col, pe.loc)
				+ (hint.empty() ? "" : "\nhint: " + hint)));
			r.print(err);
			return r;
		}
		return r.with_value(nullptr); // Unexpected eof, continue with reading input
	}
	// a line nested deeper than the parser shapes within the stack this
	// thread has left is refused, before any of its commands runs
	const size_t max_depth = parse_tree_max_depth();
	const std::optional<tref> shaped =
		shaped_tree_within_depth<tau_parser>(result, max_depth);
	if (!shaped) {
		error = true;
		r.error(code::parse_error, parse_tree_too_deep_message(max_depth));
		r.print(err);
		return r;
	}
	auto t = *shaped;
	{
		std::vector<std::array<size_t, 2>> spans;
		collect_cli_command_spans(t, spans);
		if (lengths)
			for (const auto& [b, e] : spans) lengths->push_back(e - b);
		// what the user typed for each command, for the warnings about it
		cli_texts_.clear();
		cli_begins_.clear();
		for (const auto& [b, e] : spans) {
			cli_texts_.push_back(b <= e && e <= filt.size()
				? filt.substr(b, e - b) : std::string());
			cli_begins_.push_back(b);
		}
	}
	auto& defs = definitions<node>::instance();
	// a history reference standing as a formula is the stored formula as
	// it was typed (history_as_typed; expand_formula_history_refs checked
	// that it may be used here)
	// a line that names an entry is read command by command
	const bool solves = !ltl_finite_routing() && parse_tree_holds(t,
		[](size_t nt) { return nt == tau_parser::solve_cmd
			|| nt == tau_parser::lgrs_cmd; });
	const std::function<tref(tref)> history_lookup = [&](tref h) -> tref {
		auto check = history_retrieve(tt(h));
		if (!check) return nullptr;
		if (!tau::get(check.value().first->get()).is(tau::wff))
			return nullptr;
		const size_t pos = check.value().second;
		if (solves && history_infinite(pos) && !(pos < H_before_shift.size()
			&& H_before_shift[pos])) return for_solver(pos);
		tref typed = history_as_typed(pos);
		// A structural operation takes the normal form it was shown.
		// Only a decision needs to start its quantified input again.
		if (typed != H[pos]->get() && !H_texts[pos].empty()
			&& tau::get(H_texts[pos].front()->get()).is(tau::normalize_cmd)
			&& !parse_tree_holds(t, decides_or_runs))
			typed = H[pos]->get();
		// `overflow off` would type `x / y` of the entry again, as exact
		return opt.overflow_off ? as_read_now(typed) : typed;
	};
	tref as_written = nullptr;
	tref before_shift = nullptr;
	const auto like_applications = products_like_applications(t, filt);
	typename tau::get_options opts = {
		.infer_ba_types = true,
		.use_default_types = false,
		.reget_with_hooks = false,
		// the trace semantics of a forward reference under since or
		// trigger are those of the command that takes the formula
		// (get_type_and_arg), not those of the line when it is read
		.defer_past_forward_shift = true,
		.definition_heads = defs.get_definition_heads(),
		.global_scope = defs.get_global_scope(),
		.context = defs.get_io_context(),
		// a stream definition declares its stream when its command runs
		// (eval_cmd, def_stream_cmd), not when the line is read
		.defer_declarations = true,
		.session_type_defs = &type_defs,
		.as_written = &as_written,
		.warn_implicit_always = true,
		.check_spec_time = check_spec_time<node>,
		.history_lookup = &history_lookup,
		.like_applications = &like_applications,
		.before_shift = &before_shift
	};
	// Type inference records the streams and types it reads in the
	// session as it goes: a line it refuses must leave the session as it
	// was.
	const io_context<node> io_before = *defs.get_io_context();
	const subtree_map<node, size_t> scope_before = *defs.get_global_scope();
	adt_formals_before_ = io_before.adt_formals;
	// the types and the time of the whole line are checked here
	const typed_text_scope about_line(filt, &is_declared_stream<node>);
	limit_kind stopped;
	tref bound = r.merge_take(within_reading_deadline(reading_deadline_,
		stopped, [&] { return tau::get(tau_parser::tree::get(t), opts); }))
		.value_or(nullptr);
	if (stopped != limit_kind::none) caches_left_after_limit = true;
	cli_as_written_ = bound && as_written ? tau::geth(as_written) : htref{};
	cli_before_shift_ = bound && before_shift
		&& tau::get(before_shift).is(tau::cli)
		? tau::geth(before_shift) : htref{};
	// A command naming a stream Tau keeps for itself is refused when it
	// runs, but inference has already recorded that stream's direction and
	// type, and a later command, even the interpreter's own warm-up, would
	// inherit them. Put every reserved stream back as it was before this
	// line, and keep what the line's other commands recorded.
	if (bound) restore_reserved_streams(*defs.get_io_context(), io_before,
		*defs.get_global_scope(), scope_before);
	if (!bound) {
		*defs.get_io_context() = io_before;
		*defs.get_global_scope() = scope_before;
		// The parse registered the name of each type the line declares
		// (names) before the declaration was checked: `type
		// P={a:sbf,a:sbf}` is refused for its duplicate member only when
		// the line is typed. A line that is not read keeps no such name,
		// so `(P)` is still a variable on the next line; a type the
		// session declared before stays.
		std::function<void(tref)> forget = [&](tref p) {
			const auto& pt = tau_parser::tree::get(p);
			if (!pt.is_nt()) return;
			if (pt.get_nt() == tau_parser::new_type_name) {
				const auto loc = pt.get_location();
				const std::string name =
					filt.substr(loc[0], loc[1] - loc[0]);
				if (std::ranges::none_of(type_defs,
					[&](const htref& hd) {
						return dict(tt(hd->get())
							| tau::new_type_name
							| tt::data) == name;
					}))
					for (auto& [_, values] : names.values)
						values.erase(name);
				return;
			}
			for (tref c : pt.get_children()) forget(c);
		};
		forget(t);
		// Braces around a term of type tau: the syntax error placed at
		// the outer brace, in place of the parse of the constant's report,
		// which cannot say where it stands.
		if (std::string braces = tau_term_braces_error(t, filt);
			!braces.empty())
		{
			decltype(r) placed;
			placed.error(code::parse_error, visible_utf8(braces));
			fail(placed);
			return placed;
		}
		if (!r.has_error())
			r.error(code::parse_error, messages::failed_to_parse_spec);
		// eval()'s own result<int> return carries REPL quit codes, not
		// this report, so print it here where it still has a value.
		fail(r);
		return r;
	}
	// a parse that succeeds can still warn
	r.report().print(idni::diagnostics::sinks{
		.error = {}, .warning = &err, .info = {} });
	return r.with_value(bound);
}

/**
 * @brief Raw text of @p n's option_name node, or nullopt when @p n names no
 * option at all (the bare `get` form).
 */
template <NodeType node>
std::optional<std::string> option_name_str(
	const typename tree<node>::traverser& n)
{
	auto o = n | tau_parser::option_name;
	if (!o) return std::nullopt;
	return o | tree<node>::traverser::string;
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

/** @internal @copydoc repl_evaluator::print_option @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::print_option(const std::string& name) {
	auto text = idni::options().get_text(name);
	if (!text.has_value()) {
		refuse_option(text.report(), name);
		return false;
	}
	out << name << ": " << text.value() << "\n";
	return true;
}

/** @internal @copydoc repl_evaluator::get_cmd(const tt&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::get_cmd(const tt& n) {
	if (auto name = option_name_str<node>(n)) {
		print_option(*name);
		return;
	}
	for (const auto& name : session_option_names<node>())
		print_option(name);
}

/** @internal @copydoc repl_evaluator::set_cmd(const tt&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::set_cmd(const tt& n) {
	auto name = option_name_str<node>(n);
	auto ov = n | tau::option_value;
	if (!name || !ov) { err << "Invalid value\n"; return; }
	if (refuse_command_line_option(*name)) return;
	const bool finite = ltl_finite_routing();
	// the quotes stay, so set_text() reads a quoted text as a TGF string
	auto set = idni::options().set_text(*name, ov | tt::string);
	if (!set.has_value()) {
		// a rejected API key is not echoed
		redact_secret_option_values(set.report());
		refuse_option(set.report(), *name);
		return;
	}
	print_option(*name);
	if (ltl_finite_routing() != finite) register_session_defs();
}

/** @internal @copydoc repl_evaluator::update_bool_opt_cmd(const tt&, const std::function<bool(bool&)>&) @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::update_bool_opt_cmd(const tt& n,
	const std::function<bool(bool&)>& update_fn)
{
	auto name = option_name_str<node>(n);
	if (!name) return;
	auto& repo = idni::options();
	const auto spec = repo.find(*name);
	if (!spec) {
		report rep;
		rep.error(code::not_found,
			parser_strings::messages::option_not_found,
			{{label::name, *name}});
		refuse_option(rep, *name);
		return;
	}
	if (refuse_command_line_option(*name)) return;
	if (kind_of(*spec) != option_kind::flag) {
		print_error(code::invalid_argument,
			kind_of(*spec) == option_kind::numeric
				? "This option takes a count, not a flag: use `set " + *name
					+ " <n>`"
				: "This option takes a value, not a flag: use `set " + *name
					+ " <value>`",
			{{label::name, *name}});
		return;
	}
	bool v = std::get<bool>(repo.value(*name));
	update_fn(v);
	auto set = repo.set_text(*name, v ? "true" : "false");
	if (!set.has_value()) {
		set.report().print(err);
		error = true;
		return;
	}
	print_option(*name);
}

/** @internal @copydoc repl_evaluator::refuse_command_line_option @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::refuse_command_line_option(
	const std::string& name)
{
	const auto spec = idni::options().find(name);
	if (!spec || is_session_option<node>(*spec)) return false;
	print_error(code::invalid_argument, "this option is read only when tau "
		"starts: give it on the command line", {{label::name, name}});
	return true;
}

/** @internal @copydoc repl_evaluator::update_charvar @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::update_charvar(bool value) {
	api<node>::set_charvar(opt.charvar = value);
	return value;
}

/** @internal @copydoc repl_evaluator::reject_unsupported_spec @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
bool repl_evaluator<BAs...>::reject_unsupported_spec(tref fm) const {
	if (!fm) return false;
	// An update reads o[-1] as the step before the revision; a
	// specification has no such step, and the constraint would hold of
	// nothing a run produces. The C++ run() refuses it the same way.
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

/** @internal @copydoc repl_evaluator::early_time_warn_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::early_time_warn_cmd() const {
	if (!early_time_warnings_on() || !cmd_as_written_) return;
	tref cmd = cmd_as_written_;
	subtree_map<node, tref> held;
	// a missing history entry is reported by the command itself: looked up
	// here without a message
	for (tref h : tau::get(cmd).select_top(is<node, tau::history>))
		if (auto pos = get_history_index(tt(h), H.size(), true); pos)
			held[h] = H[pos.value()]->get();
	if (!held.empty()) cmd = rewriter::replace<node>(cmd, held);
	if (auto w = early_time_warning<node>(cmd); !w.empty())
		print_warning(w);
}

/** @internal @copydoc repl_evaluator::explicit_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::explicit_cmd(const tt& n, bool as_valid) {
	// the argument as written: a forward reference is still one there
	tref arg = n[1].get();
	// the argument after type inference, for the type of its constants
	tref inferred = nullptr;
	if (cmd_as_written_) {
		const auto& c = tau::get(tau::get(cmd_as_written_).first());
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
		arg = ltl_finite_routing() ? history_as_typed(v.value().second)
			: v.value().first->get();
		inferred = nullptr;
	}
	// a call of a definition, stored in the session or not, is refused
	// (rewrite_explicit_time)
	auto res = rewrite_explicit_time<node>(arg, as_valid, inferred);
	if (!res.has_value()) { fail(res); return; }
	out << early_time_str<node>(res.value()) << "\n";
}

/** @internal @copydoc repl_evaluator::eval_cmd @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
int repl_evaluator<BAs...>::eval_cmd(const tt& n,
	std::chrono::steady_clock::duration read)
{
	auto command = n | tt::only_child;
	auto command_type = command | tt::nt;
	// The control commands are exempt from the limits, and have to be:
	// they are how a session that reached one recovers. Limiting `quit`
	// strands the user in a REPL they cannot leave, and limiting
	// `set`/`clear` takes away the ways to change the limits. `stop`
	// releases the nodes a run holds; the commands that only print what
	// the session holds build nothing.
	bool control = false;
	switch (command_type) {
	case tau::quit_cmd: case tau::clear_cmd: case tau::help_cmd:
	case tau::version_cmd: case tau::get_cmd: case tau::set_cmd:
	case tau::enable_cmd: case tau::disable_cmd: case tau::toggle_cmd:
	case tau::reset_cmd: case tau::comment: case tau::stop_cmd:
	case tau::memory_cmd: case tau::def_list_cmd: case tau::def_print_cmd:
	case tau::history_list_cmd: case tau::history_print_cmd:
		control = true;
		break;
	default: break;
	}
	// A stream declared inside the specification of a command, as in
	// `sat i1 : sbf := in console. {{ ... }} != 0`, is declared when that
	// command starts, as one declared by a command of its own is when that
	// command runs (def_stream_cmd): the reading of the line only
	// registered it. A command refused after it starts leaves it declared,
	// as a declaration read with the line was. What was decided without it
	// is no answer now.
	if (command_type != tau::def_input_cmd
		&& command_type != tau::def_output_cmd)
		if (auto* ctx = definitions<node>::instance().get_io_context())
	{
		bool fresh = false;
		if (tref cmd = command | tt::ref)
			for (tref d : tau::get(cmd).select_all([](tref x) {
				const auto& t = tau::get(x);
				return t.is(tau::input_def) || t.is(tau::output_def);
			}))
				fresh |= ctx->declare(tau::get(tau::variable,
					tau::get(tau::io_var, tau::get(d).first())));
		if (fresh) tau::clear_caches();
	}
	// The time and memory limits (global_limits.h) bound the whole command
	// and every api call in it, the tree store it grows included. A run is
	// bounded step by step: its setup and each of its steps are api calls,
	// each a command of its own. The control commands are exempt, as
	// above.
	count_tree_store<node>();
	// the caches a stopped command could not empty are emptied first; a
	// command that cannot have them emptied is refused
	if (!control && !clear_left_after_limit<node>()) {
		error = true;
		print_error(code::runtime_error,
			limit_message(limit_kind::memory));
		return 0;
	}
	// The reading of the command counts in its time limit: the scope
	// opened here takes it, and for a run the first command it opens, its
	// setup or its next step. A reading taking all of the time stops the
	// command before it starts.
	std::optional<limits_reading> reading;
	if (!control) reading.emplace(read);
	std::optional<limits_scope> limited;
	if (!control && command_type != tau::run_cmd) limited.emplace();
	// this boundary empties the caches after a limit, once
	if (limited) limits().boundary_clears = true;
	limit_kind stopped = limited ? limits_scope::reached()
		: limit_kind::none;
	// whether this command printed an error, which a limit's then is
	const bool error_before = error;
	error = false;
#ifdef DEBUG
	if (opt.debug_repl) {
		// The value of a `set` is not shown: it may be a secret (the
		// nlang-api-key reads back only as set or unset). The empty line
		// after it is the one that ends every printed tree.
		if (command_type == tau::set_cmd)
			out << "tree: set_cmd (the value is not shown)\n\n";
		else command.value_tree().print_tree(out << "tree: ") << "\n";
	}
#endif // DEBUG
	// The command as the user wrote it (typed, no construction hook run),
	// then the texts of the history entries it refers to: what a history
	// entry it stores came from (H_texts).
	command_texts_.clear();
	command_texts_.push_back(tau::geth(command.value()));
	{
		auto add_entry = [&](size_t pos) {
			if (pos >= H.size()) return;
			if (pos < H_texts.size() && !H_texts[pos].empty())
				for (const htref& t : H_texts[pos])
					command_texts_.push_back(t);
			else command_texts_.push_back(H[pos]);
		};
		for (tref h : tau::get(command.value()).select_all(
			is<node, tau::history>))
			if (auto pos = get_history_index(tt(h), H.size(), true))
				add_entry(pos.value());
		for (size_t pos : expanded_history_refs_) add_entry(pos);
	}
	// the early-time rule (early_time.h): the commands that take a
	// specification warn about a read the rule makes false, while its
	// warnings are switched on
	switch (command_type) {
	case tau::sat_cmd: case tau::valid_cmd: case tau::unsat_cmd:
	case tau::realizable_cmd: case tau::unrealizable_cmd:
	case tau::unrealizable_core_cmd: case tau::explain_cmd:
	case tau::run_cmd: case tau::ltl_cmd: case tau::normalize_cmd:
	case tau::dnf_cmd: case tau::cnf_cmd: case tau::nnf_cmd:
	case tau::mnf_cmd: case tau::onf_cmd: case tau::pnf_cmd:
	case tau::qelim_cmd: case tau::solve_cmd: case tau::lgrs_cmd:
	case tau::def_rr_cmd:
		early_time_warn_cmd();
		break;
	default: break;
	}
	tref result = 0;
	// A definition written inside a command is local to it: the command
	// registers its own definitions in the process-wide registry while it
	// runs (get_applied, and the interpreter of a run), and the registry's
	// rule table is put back when it ends, whichever way it ends. A
	// definition line makes a global definition, and `reset` empties the
	// registry, so those two keep what they do.
	struct local_rules_guard {
		definitions<node>& defs;
		typename definitions<node>::rules_snapshot saved;
		bool active;
		local_rules_guard(bool active) : defs(definitions<node>::instance()),
			active(active)
		{
			if (active) saved = defs.save_rules();
		}
		~local_rules_guard() {
			if (active) defs.restore_rules(std::move(saved));
		}
	} local_rules(command_type != tau::def_rr_cmd
		&& command_type != tau::reset_cmd);
	if (stopped == limit_kind::none) try {
	switch (command_type) {
	case tau::quit_cmd:           return out << "Quit.\n", 1;
	case tau::clear_cmd:
		if (r) r->clear();
#ifdef TAU_PARSER_HAS_FTXUI
		else if (r_ftx) r_ftx->clear();
#endif
		break;
	case tau::help_cmd:           help_cmd(command); break;
	case tau::version_cmd:        version_cmd(); break;
	case tau::get_cmd:            get_cmd(command); break;
	case tau::set_cmd:            set_cmd(command);
					overflow_widening_guard(); break;
	case tau::enable_cmd:         update_bool_opt_cmd(command,
					[](bool& b){ return b = true; });
					overflow_widening_guard(); break;
	case tau::disable_cmd:        update_bool_opt_cmd(command,
					[](bool& b){ return b = false; });break;
	case tau::toggle_cmd:         update_bool_opt_cmd(command,
					[](bool& b){ return b = !b; });
					overflow_widening_guard(); break;
	case tau::overflow_cmd:       overflow_cmd(command); break;
	case tau::rounding_cmd:       rounding_cmd(command); break;
	case tau::history_list_cmd:   history_list_cmd(); break;
	case tau::history_print_cmd:  history_print_cmd(command); break;
	case tau::history_store_cmd:  history_store_cmd(command); break;
	// normalization
	case tau::normalize_cmd:      result = normalize_cmd(command); break;
	// execution
	case tau::run_cmd:            run_cmd(command); break;
	case tau::stop_cmd:           stop_cmd(); break;
	case tau::memory_cmd:         memory_cmd(); break;
	case tau::ltl_cmd:            ltl_cmd(command); break;
	case tau::solve_cmd:          solve_cmd(command); break;
	case tau::lgrs_cmd:           lgrs_cmd(command); break;
	// substitution and instantiation
	case tau::subst_cmd:          result = subst_cmd(command); break;
	case tau::inst_cmd:           result = inst_cmd(command); break;
	// formula checks
	case tau::sat_cmd: result = verdict_cmd(command,
		[](tref v) {
			auto r = tau_api::sat(v);
			tau_api::add_sometimes_input_hint(v, r);
			return r;
		}); break;
	case tau::valid_cmd: result = verdict_cmd(command,
		[](tref v) { return tau_api::valid(v); }); break;
	case tau::unsat_cmd: result = verdict_cmd(command,
		[](tref v) { return tau_api::unsat(v); }); break;
	case tau::realizable_cmd: result = verdict_cmd(command,
		[this](tref v) {
			if (after_) return tau_api::realizable_after(after_->formula,
				after_->played);
			auto r = tau_api::realizable(v);
			tau_api::add_overflow_warnings(v, r);
			return r;
		}, true); break;
	case tau::unrealizable_cmd: result = verdict_cmd(command,
		[this](tref v) {
			auto r = after_ ? tau_api::realizable_after(after_->formula,
				after_->played) : tau_api::realizable(v);
			if (!after_) tau_api::add_overflow_warnings(v, r);
			if (r.has_value()) r = !r.value();
			return r;
		}, true); break;
	case tau::unrealizable_core_cmd: unrealizable_core_cmd(command); break;
	case tau::explain_cmd:        explain_cmd(command); break;
	// normal forms
	case tau::onf_cmd: {
		// grammar: "onf" __ variable __ onf_cmd_arg. The variable is
		// taken as parsed: get_any expects a formula or a history entry.
		tref var = command[1].get();
		result = nf_cmd(command[2].get(),
			[var](tref v) { return tau_api::onf(v, var); });
		break;
	}
	case tau::dnf_cmd: result = nf_cmd(command[1].get(),
		[](tref v) { return tau_api::dnf(v); }); break;
	case tau::cnf_cmd: result = nf_cmd(command[1].get(),
		[](tref v) { return tau_api::cnf(v); }); break;
	case tau::nnf_cmd: result = nf_cmd(command[1].get(),
		[](tref v) { return tau_api::nnf(v); }); break;
	case tau::pnf_cmd: result = nf_cmd(command[1].get(),
		[](tref v) { return tau_api::pnf(v); }); break;
	case tau::mnf_cmd: result = nf_cmd(command[1].get(),
		[](tref v) { return tau_api::mnf(v); }); break;
	// definition of rec relations to be included during normalization
	case tau::def_rr_cmd:         def_rr_cmd(command); break;
	case tau::def_list_cmd:       def_list_cmd(); break;
	case tau::def_print_cmd:      def_print_cmd(command); break;
	// definitions of i/o streams
	case tau::def_input_cmd:
	case tau::def_output_cmd:     def_stream_cmd(command); break;
	// definition of ADT types
	case tau::def_type_cmd:       def_type_cmd(command); break;
	// qelim
	case tau::qelim_cmd:          result = qelim_cmd(command); break;
	// subformula selection
	case tau::subformulas_cmd:    subformulas_cmd(command); break;
	case tau::select_cmd:         result = select_cmd(command); break;
	// type inspection and session management
	case tau::whatis_cmd:         result = whatis_cmd(command); break;
	case tau::explicit_cmd:       explicit_cmd(command, false); break;
	case tau::explicit_valid_cmd: explicit_cmd(command, true); break;
	case tau::reset_cmd:          reset_cmd(); break;
	case tau::comment:            break;
	// error handling
	default: error = true; out << std::endl;
		print_error(code::invalid_argument, "Unknown command");
	}
	// The polls of the work check the limits once in a period of calls, so
	// work that blocks without polling (a solver running in this process)
	// can end after a limit with none noted: the command checks when its
	// work ends, and an answer that came after the limit is not given.
	if (limited) check_limits();
	} catch (const limit_reached& e) { stopped = e.kind, result = 0; }
	catch (const std::bad_alloc&) {
		stopped = limit_kind::memory, result = 0;
	} catch (...) {
		if (!handling_sat_solver_out_of_memory()) throw;
		stopped = limit_kind::memory, result = 0;
	}
	if (stopped == limit_kind::none && limited)
		stopped = limits_scope::reached();
	// The command ends here: what follows (cleaning up, printing, the
	// history) is no work of it, and throws no limit.
	limited.reset();
	reading.reset();
	if (stopped != limit_kind::none) {
		result = 0;
		// an api call of the command printed the limit already
		if (!error) print_error(code::runtime_error,
			limit_message(stopped));
		err.flush();
		// What the interrupted work computed may sit in any cache. To
		// empty them takes long after a large command: the next line
		// empties them before it is read, and the session that ends
		// here does not wait for it.
		caches_left_after_limit = true;
		if (command_type == tau::run_cmd) finish_running();
	}
	error = error || error_before;
	// The api reports a full bdd node table itself; this catches the
	// commands that reach the bdds around it.
	if (take_bdd_node_table_exhausted<node>()) {
		result = 0;
		print_error(code::runtime_error, messages::bdd_node_table_exhausted);
		if (command_type == tau::run_cmd) finish_running();
	}
	// likewise a solver query that passed its time budget: the budget is
	// the answer, as with_budget gives it
	if (auto m = take_time_budget_exhausted(); !m.empty()) {
		error = true, result = 0;
		tau::clear_caches();
		hide_superseded_unknowns(pending_report());
		pending_report().append(take_time_budget_report());
		pending_report().error(code::solver_error, m);
		if (command_type == tau::run_cmd) finish_running();
	}
	// the reports of the work that had no result to ride
	take_pending_report().print_pending(err);
#ifdef DEBUG
	if (opt.debug_repl && result) tau::get(result).print_tree(
		out << "result tree: ") << "\n";
#endif // DEBUG
	// `select` stores at a new memory position (README "Subformula
	// selection"), even when the last position holds the same expression
	if (result) {
		tref before = nullptr;
		const bool relative = derived_relative(command, result, before);
		history_store(result, command_type == tau::select_cmd,
			relative ? nullptr : before, relative);
	}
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
	update_charvar(this->opt.charvar);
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
		bind("benchmarks", repo.bind("benchmarks", opt.print_benchmarks,
			[this] { fixpoint_lines_on = opt.print_benchmarks; }));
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
	if (r) r->set_prompt(prompt), r->set_continuation_prompt(cs.str());
#ifdef TAU_PARSER_HAS_FTXUI
	if (r_ftx) r_ftx->set_prompt(prompt),
		r_ftx->set_continuation_prompt(cs.str());
#endif
}

/** @internal @copydoc repl_evaluator::eval @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
idni::diagnostics::result<int> repl_evaluator<BAs...>::eval(
	const std::string& src)
{
	if (!input_started_) {
		std::string text = src;
		term::drop_utf8_bom(text);
		input_started_ = true;
		auto r = eval(text);
		// only the first command, maybe over several lines, starts the input
		input_started_ = !(r.has_value() && r.value() == 2);
		return r;
	}
	// The session's mode holds while this input is read and run, and the
	// process's mode is the default again after it: an independent parse
	// in the same process (the API) does not inherit the session's
	// `overflow off`.
	overflow_mode_scope session_mode(opt.overflow_off);
	rounding_mode_scope session_rounding(opt.rounding);
	// the caches a command a limit stopped left are emptied before the
	// line is read; a command that still finds them full is refused
	clear_left_after_limit<node>();
	// while a `run` session is pending, src is its answer, not a new command
	if (pending) {
		const bool given_by_name = std::exchange(given_by_name_, false);
		incomplete_.clear();
		// Such a line begins a value of its own, also below a value that is
		// not finished. That one is read as it stands, refused and asked
		// again: missing a bracket, it would take every line after it, and
		// those can come from others.
		const std::string answered = std::exchange(answered_, {});
		if (!run_abort_ && !answered.empty() && src.starts_with(answered)) {
			auto r = eval(src.substr(answered.size()));
			if (r.has_value() && r.value() == 2)
				answered_ = answered + answered_;
			return r;
		}
		if (const size_t end = run_abort_ ? std::string::npos
			: src.rfind('\n'); end != std::string::npos)
		{
			const std::string last = src.substr(end + 1);
			if (auto line = read_named_input_line(last);
				line && console_input_type(line->stream))
			{
				auto r = eval_whole(src.substr(0, end));
				if (!pending || !r.has_value() || r.value() != 0)
					return r;
				r = eval(last);
				// the next line comes with all the text so far
				if (r.has_value() && r.value() == 2)
					answered_ = src.substr(0, end + 1);
				return r;
			}
		}
		// A line that names an input of the run and a step is the value of
		// that read, whatever is asked for now: a script then gives each
		// step its values without knowing which of them the step reads.
		if (auto line = run_abort_ ? std::nullopt
			: read_named_input_line(src))
				if (auto type = console_input_type(line->stream)) {
			if (pending->kind == pending_request::stream_value
				&& pending->name == line->stream
				&& pending->time_point == line->step)
			{
				given_by_name_ = true;
				return eval(line->value);
			}
			if (stream_value_incomplete(line->value, *type)) {
				incomplete_ = src;
				return idni::diagnostics::result<int>(2);
			}
			if (*type && is_tau_type<node>(*type)
				&& line->value.find('%') != std::string::npos)
			{
				// read now, as an answer is (below)
				auto value = expand_formula_history_refs(line->value,
					tau::spec);
				expanded_history_refs_.clear();
				if (value) line->value = std::move(*value);
			}
			running->named.keep(std::move(*line));
			if (pending->kind == pending_request::continue_or_quit)
				return eval("");
			reprompt();
			return idni::diagnostics::result<int>(0);
		}
		// q or quit, with spaces around it and the period that ends a
		// command
		const bool quit_answer = !given_by_name && is_quit_answer(src);
		// A tuple-typed console stream prompts for whole wire literals
		// ({ ... }); q or quit can never be one (req.type_tree is null
		// exactly for tuple prompts -- see continue_running), so accept it
		// as "end the run" here too. Without this, a piped script has no
		// way to leave an always-constrained tuple run: q would be fed to
		// the wire parser, rejected, and re-prompted until end-of-file.
		// A plain stream is in the same place when its type does not read
		// the word as a value (a bitvector, a specification of type tau):
		// it was refused and asked again, and every later line of a script
		// was taken for a value. There q ends the run as well. Where the
		// type reads it as a value (the sbf variable q), it stays the value.
		auto ends_run = [&](tref type_tree) {
			return !given_by_name && ends_the_run<node>(src, type_tree); };
		// incomplete value: return 2 so more lines accumulate (multiline);
		// a q or quit that ends the run is never one: a bare `quit` is a
		// prefix of a tau spec (`quit = 0`) and would wait for more lines
		if (!run_abort_ && pending->kind == pending_request::stream_value
			&& !ends_run(pending->type_tree)
			&& stream_value_incomplete(src, pending->type_tree))
		{
			incomplete_ = src;
			return idni::diagnostics::result<int>(2);
		}
		auto req = *pending;
		pending.reset();
		error = false;
		// A value a suspended run reads, and the end of the run, are
		// commands of their own: what they leave in the session's stream
		// types and directions is dropped as after a line (a value of
		// type tau is read as a specification, and records its streams).
		const stream_types_before before = save_stream_types();
		struct forget_on_exit {
			repl_evaluator& e;
			const stream_types_before& b;
			~forget_on_exit() { e.forget_inferred_stream_types(b); }
		} forget{ *this, before };
		bool stop = run_abort_
			|| (quit_answer && req.kind == pending_request::continue_or_quit)
			|| (req.kind == pending_request::stream_value
				&& ends_run(req.type_tree));
		if (!run_abort_ && !stop
			&& req.kind == pending_request::stream_value)
		{
			// A history reference in a tau value is the formula it
			// holds, as in a command: read raw, `%1` reached the run as
			// a formula no constant check could see into. One that
			// names no entry is reported and the value asked again.
			const bool reads_updates = req.type_tree
				&& is_tau_type<node>(req.type_tree);
			const auto update = reads_updates ? previewed_update(src)
				: std::nullopt;
			std::optional<std::string> value = update.value_or(src);
			if (reads_updates && src.find('%') != std::string::npos) {
				value = expand_formula_history_refs(*value, tau::spec);
				// the entries the value names are the value's: no command
				// reads them as the texts it came from
				expanded_history_refs_.clear();
			}
			if (!value) {
				pending = req;
				error = true;
				out << "\n", out.flush();
				if (opt.error_quits)
					return idni::diagnostics::result<int>(1);
				reprompt();
				return idni::diagnostics::result<int>(0);
			}
			// a preview given while another waits takes its place
			if (running && update) {
				if (running->values_at != req.time_point) {
					running->values.clear();
					running->values_at = req.time_point;
				}
				running->preview = held_preview{ *value, req };
			} else take_value(req, *value), answer_ = src;
		}
		run_abort_ = false;
		if (stop) finish_running();
		else {
			// any other line than an empty one is no answer to the question
			// whether to go on, but the value of the next read, in a run
			// that has an input for it
			if (running && req.kind == pending_request::continue_or_quit
				&& src.find_first_not_of(" \t\r\n") != std::string::npos)
			{
				if (running->interp.reads_typed())
					running->kept.push_back(src);
				else print_warning(messages::typed_for_no_input,
					{{label::value, truncate_for_message(src)}});
			}
			if (running && running->preview) continue_preview();
			else if (req.kind == pending_request::stream_value)
				continue_running(req);
			// no answer gives a step the row its file does not have
			else if (running
				&& !running->interp.file_without_row().empty())
					pending = req, reprompt();
			else continue_running();
			if (take_bdd_node_table_exhausted<node>()) {
				print_error(code::runtime_error,
					messages::bdd_node_table_exhausted);
				finish_running();
			}
		}
		out << "\n", out.flush();
		if (error && opt.error_quits)
			return idni::diagnostics::result<int>(1);
		if (!pending) reprompt();
		return idni::diagnostics::result<int>(0);
	}
	error = false;
	incomplete_.clear();
	// The parser reads a NUL byte as the end of the input, which would drop
	// the rest of the line and report an end of file
	if (const size_t nul = src.find('\0'); nul != std::string::npos) {
		const size_t bol = src.rfind('\n', nul);
		const size_t line = 1 + static_cast<size_t>(std::count(src.begin(),
			src.begin() + static_cast<std::ptrdiff_t>(nul), '\n'));
		// the column in characters, not bytes
		const size_t col = 1 + characters_in(src,
			bol == std::string::npos ? 0 : bol + 1, nul);
		print_error(code::parse_error, "a command holds a NUL byte",
			{{label::line, line}, {label::col, col}});
		out << "\n", out.flush();
		if (opt.error_quits) return idni::diagnostics::result<int>(1);
		reprompt();
		return idni::diagnostics::result<int>(0);
	}
	// A line runs command by command. Each command is read and typed after
	// the commands before it have run, as if it stood on a line of its own:
	// it knows their definitions, streams and history entries, but takes
	// no type from a variable of another command. A history reference
	// inside a formula is replaced by the formula it holds before its
	// command is read (expand_formula_history_refs), so it may name what an
	// earlier command of the same line stored.
	// Only a line with a `%`, or with a `.` before its last character, can
	// hold a reference or two commands, so no other line is parsed twice.
	// Reading the line counts in the time limits of its commands: this
	// first reading and run_commands' parse, each command its share, and
	// the expansion of a command's references, that command's.
	// The parser stops reading the line once the reading alone has taken
	// the time limit in force when it started (limited_reading.h).
	using clock = std::chrono::steady_clock;
	const auto reading = clock::now();
	reading_deadline_ = time_limit_param
		? std::optional(reading + std::chrono::seconds(static_cast<
			std::chrono::seconds::rep>(
				std::min(time_limit_param, time_limit_max))))
		: std::nullopt;
	const std::string& filt = src;
	std::string marked = names_marked(filt);
	std::optional<limited_reading> filt_text;
	std::vector<std::array<size_t, 2>> refs, commands;
	// A command that is refused, when it is read, typed or run, or that
	// names a history entry that does not exist, does not stop the
	// commands after it, unless --error-quits is set.
	if (filt.find('%') != std::string::npos
		|| filt.find('.') < filt.find_last_not_of(" \t\r\n"))
	{
		filt_text.emplace(marked, deadline_due(reading_deadline_));
		auto parsed = parse_repl_text(*filt_text, marked,
			{ .start = tau::cli, .dynamic_ctx = &names });
		// a line read past the limit is answered by make_cli, whose
		// reading stops at once
		// and a line nested too deep to shape is refused by make_cli
		if (parsed.found && !filt_text->stopped()) {
			const std::optional<tref> t =
				shaped_tree_within_depth<tau_parser>(parsed,
					parse_tree_max_depth());
			if (t) {
				collect_formula_history_refs(*t, refs);
				collect_constant_history_refs(*t, filt, 0, refs);
				collect_cli_command_spans(*t, commands);
			}
		}
	}
	auto expanding = clock::now();
	const auto read = expanding - reading;
	read_before_ = read;
	int quit = 0;
	// each command reads the entries its own formulas name, and none that
	// an earlier line or a run's input named
	expanded_history_refs_.clear();
	if (refs.empty() && commands.size() < 2)
		quit = run_commands(src, filt, 0);
	else {
		// A directive (`overflow on|off`) or a `reset` is a command like
		// any other: it has run when the next command is read, which is
		// typed in the mode and with the streams it left (make_cli reads
		// the session's mode).
		// the length of each command's text: its share of the reading
		std::vector<size_t> lengths;
		for (const auto& [b, e] : commands) lengths.push_back(e - b);
		const long double total = reading_total(lengths, commands.size());
		const bool whole = whole_input_;
		whole_input_ = true; // each is one complete command
		// and each knows the names of the whole line
		names_before outer_names = std::exchange(line_names_, {});
		line_names_.add(filt);
		// A type or a direction that inference finds for a stream lasts
		// for the commands of the line, not for the command alone:
		// run_commands records the streams each command declares or
		// defines here, and the line forgets the others at its end.
		struct line_stream_types_scope {
			repl_evaluator& e;
			explicit line_stream_types_scope(repl_evaluator& r) : e(r) {
				e.line_stream_types_.emplace(e.save_stream_types());
			}
			~line_stream_types_scope() {
				e.forget_inferred_stream_types(*e.line_stream_types_);
				e.line_stream_types_.reset();
			}
		} line_types{ *this };
		for (size_t i = 0; i < commands.size(); ++i) {
			const auto [b, e] = commands[i];
			const std::string cmd = filt.substr(b, e - b);
			expanded_history_refs_.clear();
			auto one = cmd.find('%') == std::string::npos
				? std::optional<std::string>(cmd)
				: expand_formula_history_refs(cmd);
			if (!one) {
				error = true;
				if (opt.error_quits) break;
				expanding = clock::now();
				continue;
			}
			// the command counts its share of the reading of the line
			// (reading_share) and what expanding its references took
			read_before_ = reading_share(read, lengths, i,
				commands.size(), total)
				+ (clock::now() - expanding);
			// The command is read again after the commands before it ran,
			// so the time limit in force now (a `set time-limit` earlier on
			// the line, say) bounds that reading too: it stops once the
			// command's time, from the share it already counted, is spent,
			// as limits_scope counts the command's own time.
			reading_deadline_ = time_limit_param
				? std::optional((clock::now() - read_before_)
					+ std::chrono::seconds(static_cast<
						std::chrono::seconds::rep>(std::min(
							time_limit_param, time_limit_max))))
				: std::nullopt;
			// a command whose references were replaced is read from a
			// rewritten text: its offsets are no places of the line
			quit = run_commands(*one, filt, *one == cmd
				? std::optional<size_t>(b) : std::nullopt);
			expanding = clock::now();
			if (quit == 1 || (error && opt.error_quits)) break;
		}
		expanded_history_refs_.clear();
		whole_input_ = whole;
		line_names_ = std::move(outer_names);
	}
	if (quit == 2) {
		incomplete_ = src;
		return idni::diagnostics::result<int>(2);
	}
	out << "\n", out.flush();
	if (error && opt.error_quits)
		return idni::diagnostics::result<int>(quit = 1);
	if (quit == 0) reprompt();
	return idni::diagnostics::result<int>(quit);
}

/** @internal @copydoc repl_evaluator::question_after_steps @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
std::optional<after_question> repl_evaluator<BAs...>::question_after_steps(
	const std::string& src)
{
	if (src.find("after") == std::string::npos) return std::nullopt;
	const std::string marked = names_marked(src);
	limited_reading text(marked, deadline_due(reading_deadline_));
	auto parsed = parse_tau_text(text,
		{ .start = tau::cli, .dynamic_ctx = &names });
	if (!parsed.found || text.stopped()) return std::nullopt;
	const std::optional<tref> t = shaped_tree_within_depth<tau_parser>(parsed,
		parse_tree_max_depth());
	return t ? after_question_of(*t, src) : std::nullopt;
}

/** @internal @copydoc repl_evaluator::run_commands @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
int repl_evaluator<BAs...>::run_commands(const std::string& given,
	const std::string& line, std::optional<size_t> at)
{
	const typename definitions<node>::reader read_with =
		[this](tref text) { return definitions_for(text); };
	typename definitions<node>::reading_scope reading_defs(
		rr_defs.empty() ? nullptr : &read_with);
	// The formula of `realizable U after H` starts after the steps H names, and
	// a line is read as starting at step 0: the command is run as a question
	// about T that is answered from the two texts (after_).
	std::string src = given;
	struct after_scope {
		std::optional<after_question>& asked;
		~after_scope() { asked.reset(); }
	} after_ends{ after_ };
	after_ = question_after_steps(given);
	if (after_) src = after_->negated ? "unrealizable T" : "realizable T";
	// The parser reads the whole line before any of its commands runs:
	// each command counts its share of the reading in its time limit
	// (reading_share), with its share of what eval() read before.
	using clock = std::chrono::steady_clock;
	const auto reading = clock::now();
	// A finite-trace read is named once per line: the parse below is one
	// of the passes that may name it, so the set is cleared before it.
	finite_trace_warned().clear();
	// The marks of a read before step 0 are those this parse makes, for
	// the commands of this line alone (zero_open_mark).
	zero_open_marks.clear();
	start_left_out_ = false;
	std::vector<size_t> lengths;
	// A type or a direction that inference finds for a stream lasts as
	// long as the commands of this line: an earlier question must not
	// change the meaning of a later one. A declaration of the stream, and
	// a definition that uses it, keep theirs. When eval() runs the line
	// command by command, the line saved them (line_stream_types_) and
	// forgets what its commands found at its end.
	std::optional<stream_types_before> own;
	if (!line_stream_types_) own.emplace(save_stream_types());
	stream_types_before& before = own ? *own : *line_stream_types_;
	const bool read_infinite = !ltl_finite_routing();
	// make_cli() already prints its own report (see its own comment);
	// eval()'s result<int> return carries REPL quit codes, not a report.
	tref cli = make_cli(src, &lengths).value_or(nullptr);
	// a command evaluated below may read a line of its own
	const std::vector<std::string> texts = cli_texts_;
	const std::vector<size_t> begins = cli_begins_;
	const auto read = std::exchange(read_before_, clock::duration{})
		+ (clock::now() - reading);
	// parsing builds the bdds of sbf constants: a line whose constants did
	// not fit in the node table is not run
	if (take_bdd_node_table_exhausted<node>()) {
		cli = nullptr;
		print_error(code::runtime_error, messages::bdd_node_table_exhausted);
	}
	// Pin the parsed command line for the whole evaluation: a `run` among
	// its commands steps the interpreter, which calls maybe_gc(), and the
	// commands still queued behind it live in this very tree. A line that
	// failed to parse has no tree and needs no pin -- tree<node>::geth()
	// asserts on a null tref, unlike bintree's.
	htref cli_pin = cli ? tau::geth(cli) : htref{};
	auto tau_spec = tt(cli);
	int quit = 0;
	bool reset = false;
	if (tau_spec) {
		// the same commands as written, in the same order
		htref aw_pin = cli_as_written_;
		trefs aw = aw_pin ? (tt(aw_pin->get()) || tau::cli_command
			|| tt::refs) : trefs{};
		htref bs_pin = cli_before_shift_;
		trefs bs = bs_pin ? (tt(bs_pin->get()) || tau::cli_command
			|| tt::refs) : trefs{};
		const auto commands = (tau_spec || tau::cli_command)();
		for (const auto& cmd : commands) {
			const size_t nt = cmd | tt::only_child | tt::nt;
			if (nt == tau::reset_cmd) reset = true;
			if (nt == tau::def_rr_cmd || nt == tau::def_input_cmd
				|| nt == tau::def_output_cmd)
					add_stream_names((cmd | tt::only_child).value(),
						before.kept);
		}
		note_streams_read_as_default(cli, src, before.kept);
		// the sum of the lengths, once for the line, not once per command
		const long double total = reading_total(lengths, commands.size());
		for (size_t i = 0; i < commands.size(); ++i) {
			cmd_as_written_ = i < aw.size() ? aw[i] : nullptr;
			// the same command, unless the shift changed their number
			cmd_before_shift_ = bs.size() == commands.size()
				? bs[i] : nullptr;
			cmd_text_ = texts.size() == commands.size() ? texts[i] : "";
			// for a message that is understood beside the text alone
			const typed_text_scope typed(cmd_text_,
				&is_declared_stream<node>);
			cmd_line_ = &line;
			cmd_begin_ = at && begins.size() == commands.size()
				? std::optional<size_t>(*at + begins[i]) : std::nullopt;
			// The line was read whole, before a `set ltl-semantics
			// finite` in it ran.
			htref again;
			if (read_infinite && ltl_finite_routing() && cmd_before_shift_)
			{
				tref now = read_over_finite(cmd_before_shift_);
				if (!now) continue;
				again = tau::geth(now);
			}
			quit = eval_cmd(again ? tt(again->get()) : commands[i],
				reading_share(read, lengths, i, commands.size(),
					total));
			// Under `tau -e` no line answers a run that waits for a
			// console value: it ends before the next command, so a later
			// run does not write first and a `stop` does not hide it.
			if (no_console_values_ && end_unanswerable_run()
				&& opt.error_quits) quit = 1;
			if (quit == 1) break;
		}
		cmd_as_written_ = nullptr;
		cmd_text_.clear();
		cmd_line_ = nullptr;
		cmd_begin_.reset();
		cmd_before_shift_ = nullptr;
	} else if (!error) return 2;
	// A reset cleared the session on purpose. Under a line run command by
	// command, the commands after the reset are read against the session
	// it left, and the line forgets what they find from there.
	if (reset && !own) before = save_stream_types();
	else if (!reset && own) forget_inferred_stream_types(*own);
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
	stream_types_before before{ ctx.types, ctx.inputs, ctx.outputs,
		*defs.get_global_scope(), {}, {} };
	for (const auto& kv : before.scope)
		before.pins.push_back(tau::geth(kv.first));
	return before;
}

/** @internal @copydoc repl_evaluator::add_stream_names @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::add_stream_names(tref t,
	std::set<std::string>& names)
{
	// the stream a declaration names (a bare name, not a variable)
	if (t && (tau::get(t).is(tau::def_input_cmd)
		|| tau::get(t).is(tau::def_output_cmd)))
			t = tt(t) | tt::first | tt::ref;
	if (t && (tau::get(t).is(tau::input_def)
		|| tau::get(t).is(tau::output_def)))
		if (tref name = tau::get(t).first(); name)
			names.insert(tau::get(name).to_str());
	// the streams a definition uses
	auto collect = [&](tref v) {
		if (tau::get(v).is(tau::variable) && is_io_var<node>(v))
			names.insert(get_var_name<node>(v));
		return true;
	};
	if (t) pre_order<node>(t).visit(collect);
}

/** @internal @copydoc repl_evaluator::stored_stream_names @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
const std::vector<std::string>& repl_evaluator<BAs...>::stored_stream_names(
	const htref& d)
{
	const tref t = d ? d->get() : nullptr;
	if (auto it = stream_names_memo_.find(t);
		it != stream_names_memo_.end()) return it->second.second;
	std::set<std::string> names;
	add_stream_names(t, names);
	auto& slot = stream_names_memo_[t];
	slot.first = d;
	slot.second.assign(names.begin(), names.end());
	return slot.second;
}

/// The first place of the stream @p name in the text @p src, with its index,
/// as in `o1[t-1]`; empty when the text writes a type for the stream
/// somewhere (`o1[0]:sbf`) or does not name it.
inline std::string stream_written_without_type(const std::string& src,
	const std::string& name)
{
	auto word = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
	auto space = [](char c) {
		return std::isspace(static_cast<unsigned char>(c)) != 0; };
	std::string first;
	for (size_t at = src.find(name); at != std::string::npos;
		at = src.find(name, at + 1))
	{
		size_t end = at + name.size();
		if ((at && word(src[at - 1]))
			|| (end < src.size() && word(src[end]))) continue;
		if (end < src.size() && src[end] == '[') {
			end = src.find(']', end);
			if (end == std::string::npos) break;
			++end;
		}
		size_t next = end;
		while (next < src.size() && space(src[next])) ++next;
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
	if (!cli) return;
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
	pre_order<node>(cli).visit(collect);
	if (types.empty()) return;
	std::set<std::string> session = kept;
	for (const auto* defs : { &io_defs, &rr_defs })
		for (const htref& d : *defs)
			for (const auto& n : stored_stream_names(d)) session.insert(n);
	for (const auto& [name, type] : types) {
		if (is_reserved_stream_name(name) || session.contains(name)
			|| session.contains(name.substr(0, name.find('.')))) continue;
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
			std::string s = ba_types<node>::name_or_invalid(id);
			if (!s.empty() && s.front() == ':') s.erase(0, 1);
			return s;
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
	// What the session defines: the declared streams and the streams the
	// definitions in force use. A definition replaced since no longer
	// counts. The members of a tuple stream are named <root>.<member>;
	// tuple streams keep their members.
	std::set<std::string> session;
	if (stream_names_memo_.size() > 2 * (io_defs.size() + rr_defs.size())
		+ 64) stream_names_memo_.clear();
	for (const htref& d : io_defs)
		for (const auto& n : stored_stream_names(d)) session.insert(n);
	for (const htref& d : rr_defs)
		for (const auto& n : stored_stream_names(d)) session.insert(n);
	for (const auto& [sid, layout] : ctx.adt_streams)
		session.insert(dict(sid));
	auto in = [](const std::set<std::string>& names, tref var) {
		const std::string name = get_var_name<node>(var);
		return names.contains(name)
			|| names.contains(name.substr(0, name.find('.')));
	};
	// The internal streams of a run (reserved names) stay registered for
	// the text the run parses later, so as long as a run is held. Those of
	// a verdict end with the line: `w_ps0_d_i1` has the type of the stream
	// i1 of a value of type tau, and the next line may read an i1 of
	// another type, whose own internal stream has the same name.
	auto reserved = [&](tref var) {
		return running
			&& is_reserved_stream_name(get_var_name<node>(var));
	};
	// A stream the session defines keeps the entry this line gave it if
	// the line declared or defined it, and the entry it had before the
	// line otherwise; every other stream has no entry after the line, so
	// a declaration without a type gives the stream none. Only an
	// internal stream of a run takes a new entry from a line that neither
	// declares nor defines it. Entries of other variables stay as the
	// line left them.
	auto put_back = [&](auto& now, const auto& old, auto key) {
		std::remove_cvref_t<decltype(now)> next;
		for (const auto& [var, value] : now)
			if (!is_io_var<node>(key(var))) next.emplace(var, value);
		for (const auto& [var, value] : old) {
			tref v = key(var);
			if (is_io_var<node>(v) && (in(session, v) || reserved(v))
				&& !in(before.kept, v))
					next.emplace(var, value);
		}
		for (const auto& [var, value] : now) {
			tref v = key(var);
			if (!is_io_var<node>(v)) continue;
			if (in(before.kept, v) ? in(session, v) || reserved(v)
				: reserved(v) && !old.contains(var))
					next.insert_or_assign(var, value);
		}
		now = std::move(next);
	};
	auto of_handle = [](const htref& h) { return h->get(); };
	put_back(ctx.types, before.types, of_handle);
	put_back(ctx.inputs, before.inputs, of_handle);
	put_back(ctx.outputs, before.outputs, of_handle);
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
	size_t nt = arg ? (arg | tt::nt) : tau::help_sym;
	help(nt);
}

/** @internal @copydoc repl_evaluator::help @endinternal */
template <typename... BAs>
requires BAsPack<BAs...>
void repl_evaluator<BAs...>::help(size_t nt) const {
	// The session options of the repository, sorted by name, with their
	// help text; only the flags for enable, disable and toggle.
	auto option_rows = [](std::optional<option_kind> kind) {
		auto& repo = idni::options();
		std::string rows = "Available options:\n";
		for (const auto& name : session_option_names<node>(kind)) {
			std::string label = "  " + name;
			rows += label + std::string(label.size() < 32
				? 32 - label.size() : 1, ' ')
				+ repo.find(name)->help + "\n";
		}
		return rows;
	};
	const std::string all_available_options = option_rows(std::nullopt);
	const std::string bool_available_options =
		option_rows(option_kind::flag);
	switch (nt) {
	case tau::help_sym: out
		<< "General commands:\n"
		<< "  help or h               print overview of available commands in Tau repl\n"
		<< "  quit or q               exit the Tau repl\n"
		<< "  version or v            print current version\n"
		<< "  clear or c              clear the screen\n"
		<< "\n"

		<< "Run command:\n"
		<< "  run or r                execute a Tau formula as a program\n"
		<< "  stop                    clear the stored run session\n"
		<< "  memory                  print the current run session's memory (variable-to-value map)\n"
		<< "  ltl                     print the full LTL(ABA) translation pipeline\n"
		<< "\n"

		<< "Logical procedures:\n"
		<< "  normalize or n          normalize a Tau expression\n"
		<< "  qelim                   eliminate non-temporal quantifiers in a Tau formula\n"
		<< "  sat                     check if a Tau formula is satisfiable\n"
		<< "  unsat                   check if a Tau formula is unsatisfiable\n"
		<< "  valid                   check if a Tau formula is valid\n"
		<< "  realizable              check if a Tau specification is realizable\n"
		<< "  unrealizable            check if a Tau specification is unrealizable\n"
		<< "  unrealizable_core       print a minimal unrealizable set of a specification's conjuncts\n"
		<< "  explain                 explain why a Tau specification is unrealizable\n"
		<< "  solve                   compute a satisfying assignment for the free variables and functions in a Tau formula\n"
		<< "  lgrs                    compute a LGRS for a given equation\n"
		<< "\n"

		<< "Normal form commands:\n"
		<< "  cnf                     convert a Tau expression to conjunctive normal form\n"
		<< "  dnf                     convert a Tau expression to disjunctive normal form\n"
		<< "  mnf                     convert a Tau expression to minterm normal form\n"
		<< "  nnf                     convert a Tau expression to negation normal form\n"
		<< "  onf                     convert a Tau formula to order normal form\n"
		<< "  pnf                     convert a Tau formula to prenex normal form\n"
		<< "\n"

		<< "History and definitions:\n"
		<< "  history or hist         show all Tau expressions stored in the repl history\n"
		<< "  definitions or defs     show the stored function and predicate definitions, types and IO streams\n"
		<< "  type                    define a type: another name of a type or a tuple type\n"
		<< "  reset                   reset the session and free unused memory\n"
		<< "\n"

		<< "Inspection commands:\n"
		<< "  whatis                  show the inferred type of a Tau expression\n"
		<< "  explicit                write the start of each statement into a specification\n"
		<< "  explicit_valid          the same, reading the specification as valid does\n"
		<< "\n"

		<< "Substitution and instantiation command:\n"
		<< "  substitute, subst or s  substitute one or more Tau expressions in a Tau expression by others\n"
		<< "  instantiate, inst or i  instantiate a variable in a Tau expression with a Tau term\n"
		<< "\n"
		<< "Subformula selection:\n"
		<< "  subformulas             list the subformulas of a Tau expression, numbered\n"
		<< "  select                  store a subformula of a Tau expression, by its number, in the repl history\n"
		<< "\n"

		<< "Arithmetic:\n"
		<< "  overflow on             bitvector arithmetic wraps at the declared width (default for now)\n"
		<< "  overflow off            typed widths: no wrap, arithmetic gives a wider type\n"
		<< "\n"

		<< "Settings commands:\n"
		<< "  get                     show option values\n"
		<< "  set                     set option's value\n"
		<< "  enable                  enable option's value\n"
		<< "  disable                 disable option's value\n"
		<< "  toggle                  toggle option's value\n"
		<< "\n"

		<< "Examples:\n"
		<< "  help or h examples      show examples related to the Tau language syntax\n"
		<< "\n"

		<< "Type \'help <command>\' for more information about a specific command\n";
		break;
	case tau::version_sym: out
		<< "version prints the current Tau version\n";
		break;
	case tau::quit_sym: out
		<< "quit exits the Tau repl\n";
		break;
	case tau::clear_sym: out
		<< "clear clears the terminal screen\n"
		<< "\n"
		<< "usage:\n"
		<< "  clear or c              clears the terminal screen\n";
		break;
	case tau::get_sym: out
		<< "get                       prints all options and their values\n"
		<< "get <option>              prints the value of the given option\n"
		<< "\n"
		<< all_available_options;
		break;
	case tau::set_sym: out
		<< "set <option> [=] <value> sets option to value\n"
		<< "\n"
		<< all_available_options;
		break;
	case tau::enable_sym: out
		<< "enable <option>           enables option\n"
		<< "\n"
		<< bool_available_options;
		break;
	case tau::disable_sym: out
		<< "disable <option>          disables option\n"
		<< "\n"
		<< bool_available_options;
		break;
	case tau::toggle_sym: out
		<< "toggle <option>           toggles option value\n"
		<< "\n"
		<< bool_available_options;
		break;
	case tau::history_sym:
	case tau::abs_history_sym:
	case tau::rel_history_sym: out
		<< "the history command shows all stored Tau expressions in the repl history\n"
		<< "\n"
		<< "  history or hist                 shows all stored Tau expressions\n"
		<< "  history or hist <repl_history>  shows the Tau expression stored at the specified repl history position\n"
		<< "  <tau> or <term>                 stores a Tau expression in the repl history at the latest position\n"
		<< "\n"
		<< "the repl history can be accessed in the following ways\n\n"
		<< "  %                       to retrieve the Tau expression stored at the latest position\n"
		<< "  %-<number>              to retrieve the Tau expression stored at the latest position minus <number>\n"
		<< "  %<number>               to retrieve the Tau expression stored at position <number>\n\n"
		<< "stored Tau expressions can be used wherever a command expects a Tau expression\n"
		<< "\n"
		<< "what is stored: a formula or term entered alone, and each result a command prints\n"
		<< "as %<number>: those of normalize, qelim, select, substitute, instantiate, the normal\n"
		<< "forms and whatis, and the T or F of sat, unsat, valid, realizable and unrealizable;\n"
		<< "solve, lgrs, run, ltl, explain, subformulas and unrealizable_core print without\n"
		<< "storing, and a definition is listed by definitions\n";
		break;
	case tau::normalize_sym: out
		<< "the normalize command normalizes a Tau expression, prints the result and\n"
		<< "saves it into the repl history\n"
		<< "\n"
		<< "usage:\n"
		<< "  normalize <rr>            normalizes the given tau formula with additional predicate and function definitions\n"
		<< "  normalize <tau>           normalizes the given tau formula\n"
		<< "  normalize <term>          normalizes the given term\n"
		<< "  normalize <repl_history>  normalizes the Tau expression stored at the specified repl history position\n";
		break;
	case tau::qelim_sym: out
		<< "the qelim command eliminates the non-temporal quantifiers, prints the result and\n"
		<< "saves it into the repl history; a quantifier it cannot eliminate stays in the\n"
		<< "result, and a warning names it and says why\n"
		<< "\n"
		<< "usage:\n"
		<< "  qelim <tau>             eliminates non-temporal quantifiers in the given tau formula\n"
		<< "  qelim <repl_history>    eliminates non-temporal quantifiers in the Tau formula stored at the specified repl history position\n";
		break;
	case tau::subformulas_sym: out
		<< "the subformulas command lists the distinct subformulas of a Tau expression, numbered from 1\n"
		<< "in the order they appear: the expression itself first, then each formula as it appears\n"
		<< "and the terms under a formula after it\n"
		<< "\n"
		<< "usage:\n"
		<< "  subformulas <tau>           lists the subformulas of the given tau formula\n"
		<< "  subformulas <term>          lists the subformulas of the given term\n"
		<< "  subformulas <repl_history>  lists the subformulas of the Tau expression stored at the specified repl history position\n"
		<< "\n"
		<< "the numbers are the ones the select command takes\n";
		break;
	case tau::select_sym: out
		<< "the select command stores one subformula of a Tau expression in the repl history and prints it\n"
		<< "\n"
		<< "usage:\n"
		<< "  select <n> <tau>            stores the n-th subformula of the given tau formula\n"
		<< "  select <n> <term>           stores the n-th subformula of the given term\n"
		<< "  select <n> <repl_history>   stores the n-th subformula of the Tau expression stored at the specified repl history position\n"
		<< "\n"
		<< "where <n> is the number the subformulas command prints for it; an <n> past the last\n"
		<< "subformula is an error naming how many there are\n"
		<< "\n"
		<< "a selection is a Tau expression like any other: with x = 0 && ex y (y = 0 && x = 1)\n"
		<< "at %1, 'select 5 %1' stores its quantified part at %2, 'qelim %' eliminates the\n"
		<< "quantifier of the selection and stores x = 1 at %3, and 'subst %1 [%2 / %]' puts\n"
		<< "the result back into the formula: x = 0 && x = 1\n"
		<< "\n"
		<< "a selected variable whose binder stays behind is free and prints as b1, b2, ...;\n"
		<< "subst and inst refuse to put it where a binder could capture it, except when\n"
		<< "putting back the selection it came from (the pattern holds it)\n";
		break;
	case tau::ltl_sym: out
		<< "the ltl command prints the full LTL(ABA) translation pipeline\n"
		<< "\n"
		<< "usage:\n"
		<< "  ltl <formula>           print the translation pipeline for the given LTL(ABA) formula\n"
		<< "  ltl <term>              print the compiled specification of a term of type tau ({S}:tau, the set of programs of S), then its pipeline\n"
		<< "  ltl <repl_history>      print the pipeline for the formula at the given history position\n"
		<< "\n"
		<< "pipeline steps shown:\n"
		<< "  - data atom extraction: which ABA subformulas map to propositional variables\n"
		<< "    (S and T are compiled to temporal testers first)\n"
		<< "  - input/output classification of each proposition\n"
		<< "  - ABA consistency constraints added to the LTL skeleton\n"
		<< "  - LTL skeleton sent to ltlsynt\n"
		<< "  - the first ltlsynt round: the HOA strategy automaton (states, edges with guards)\n"
		<< "  - ABA oracle feasibility check for each strategy edge\n"
		<< "  - the verdict of `realizable`, which may also come from the data game or later\n"
		<< "    refinement rounds (the trace says so when it differs from the first round)\n"
		<< "  - how `run` executes it: the safety formula, or the strategy of the data game\n"
		<< "\n";
		break;
	case tau::run_sym: out
		<< "the run command executes a Tau formula as a program\n"
		<< "\n"
		<< "run automatically chooses a single program from the set of programs satisfying a given Tau formula\n"
		<< "and executes it in such a way that in each step (starting at 0) each input variable reads a value from the specified stream\n"
		<< "and then a value is written into each specified output stream such that the Tau formula being executed is satisfied\n\n"
		<< "usage:\n"
		<< "  run <tau>               execute the given Tau formula\n"
		<< "  run <term>              execute the specification compiled from a term of type tau ({S}:tau, the set of programs of S)\n"
		<< "  run <repl_history>      execute the Tau formula stored at the specified repl history position\n"
		<< "  run N steps <tau>       execute the given formula for exactly N steps\n"
		<< "  run N steps             continue the stored run for N more steps\n"
		<< "  run                     continue the stored run (until it ends or needs input)\n"
		<< "  stop                    discard the stored run session\n"
		<< "  memory                  print the stored run session's current memory\n"
		<< "\n"
		<< "a new `run <tau>` replaces any stored session, unless it is refused; `run` /\n"
		<< "`run N steps` with no formula continue the stored one. `N step` (singular)\n"
		<< "also works.\n"
		<< "a step that fails, for instance on an output that cannot be written,\n"
		<< "ends the run and prints the error.\n"
		<< "\n"
		<< "at the prompt of a console input (`i1[0] : bv[8] := `) `q` or `quit` ends\n"
		<< "the run, unless the type of the stream reads the word as a value (an sbf\n"
		<< "variable). at `continue? [Enter]/[q]` an empty line runs the next step\n"
		<< "and `q` ends the run.\n"
		<< "\n"
		<< "at the prompt of an input of type tau, `preview <tau>` tells what the update\n"
		<< "would break if it were given there: the statements given so far that would no\n"
		<< "longer hold, and where. The other inputs of the step are asked for first, then\n"
		<< "the prompt comes back; the run stays as it is.\n"
		<< "\n";
		break;
	case tau::stop_sym: out
		<< "the stop command discards the stored run session\n\n"
		<< "a run started with `run N steps` keeps its session so that a later `run` or\n"
		<< "`run N steps` can continue it; stop clears that session\n"
		<< "\n"
		<< "usage:\n"
		<< "  stop                    discard the stored run session\n";
		break;
	case tau::rounding_sym: out
		<< "the rounding directive selects how the floating-point operations that follow it\n"
		<< "round a result their type does not hold\n\n"
		<< "usage:\n"
		<< "  rounding even           to nearest, ties to the even last digit (default)\n"
		<< "  rounding away           to nearest, ties away from zero\n"
		<< "  rounding up             toward plus infinity\n"
		<< "  rounding down           toward minus infinity\n"
		<< "  rounding zero           toward zero\n\n"
		<< "it holds from where it stands until the next rounding directive, on a line,\n"
		<< "in a specification and in a constant; reset restores the default. An\n"
		<< "operation keeps the mode it was written under\n";
		break;
	case tau::overflow_sym: out
		<< "the overflow directive selects the bitvector arithmetic of what follows it\n\n"
		<< "usage:\n"
		<< "  overflow on             arithmetic wraps at the declared width (1 + 3 = 0 in bv[2])\n"
		<< "  overflow off            typed widths: a sum is one bit wider than its widest\n"
		<< "                          operand, a product as wide as its operands together,\n"
		<< "                          nothing wraps, comparing different widths is a type\n"
		<< "                          error and every change of width is a written cast\n\n"
		<< "it holds from where it stands until the next overflow directive, on a line,\n"
		<< "in a session and in a specification file\n";
		break;
	case tau::memory_sym: out
		<< "the memory command prints the running interpreter's current\n"
		<< "memory: the variable-to-value map retained across `run` steps\n"
		<< "\n"
		<< "usage:\n"
		<< "  memory                  print the current run session's memory\n"
		<< "\n"
		<< "requires an active `run` session (start one with `run <tau>` or\n"
		<< "`run N steps <tau>`); prints a message instead of a map if none is active.\n"
		<< "also prints the number of bindings held, since the interpreter prunes\n"
		<< "memory entries no future step can read, so this count is expected to\n"
		<< "stay bounded as steps advance rather than grow without limit.\n"
		<< "\n";
		break;
	case tau::solve_sym: out
		<< "the solve command computes a single satisfying assignment for the free variables in a Tau formula\n"
		<< "\n"
		<< "usage:\n"
		<< "  solve [options] <tau>           computes a single satisfying assignment for the free variables in the Tau formula\n"
		<< "  solve [options] <repl_history>  computes a single satisfying assignment for the free variables in the Tau formula stored at the specified repl history position"
		<< "\n"
		<< "options:\n"
		<< "  --min, --minimum                   computes a minimum solution of the system of equations\n"
		<< "  --max, --maximum                   computes a maximum solution of the system of equations\n"
		<< "  --<type>                           uses the specified type for the solution ("
		<< node::ba::types_joined() << ")\n"
		<< "\n"
		<< "every value of the assignment is a constant (lgrs gives the reproductive solution)\n"
		<< "a name that is applied and has no definition is a function to solve for, with a\n"
		<< "value in its arguments x1, x2, ...: solve all x:sbf f(x) = x' gives f(x1) := x1'\n"
		<< "with an option, put the formula in parentheses: solve --min (x = y)\n"
		<< "\n";
		break;
	case tau::lgrs_sym: out
		<< "the lgrs command computes a LGRS for an equation\n"
		<< "\n"
		<< "usage:\n"
		<< "  lgrs <tau_eq>           computes a LGRS for a given equation\n"
		<< "  lgrs <repl_history>     computes a LGRS for the equation stored at the specified repl history position\n"
		<< "\n";
		break;
	case tau::explicit_sym: out
		<< "the explicit command prints a specification with the step each of its\n"
		<< "statements starts at today written into it: a guard [t > k-1] or a\n"
		<< "forward shift of every stream offset, so that no stream is read at a\n"
		<< "step before 0 (see Lookback initialization in the README)\n"
		<< "\n"
		<< "usage:\n"
		<< "  explicit <tau>           prints the given specification rewritten\n"
		<< "  explicit <repl_history>  prints the specification stored at the given history position rewritten\n"
		<< "\n"
		<< "explicit reads the specification as sat, realizable and run read it;\n"
		<< "explicit_valid reads it as valid does, by the clauses of its negation\n"
		<< "\n"
		<< "a formula that calls a definition (of the specification or stored,\n"
		<< "a recurrence too) is refused: expand the calls by hand, or write the\n"
		<< "formula without them\n";
		break;
	case tau::explicit_valid_sym: help(tau::explicit_sym); break;
	case tau::whatis_sym: out
		<< "the whatis command shows the inferred type of a Tau expression\n"
		<< "\n"
		<< "usage:\n"
		<< "  whatis <tau>            shows the type of the given Tau expression\n"
		<< "  whatis <term>           shows the type of the given term\n"
		<< "  whatis <repl_history>   shows the type of the expression at the given history position\n"
		<< "\n"
		// the BA type names are whatever the configured pack holds
		<< "type names: wff, bf, " << node::ba::types_joined() << "\n";
		break;
	case tau::reset_sym: out
		<< "the reset command starts the REPL session afresh\n"
		<< "\n"
		<< "it stops a run in progress, clears the history, the definitions,\n"
		<< "the IO streams and the caches, and frees the tree nodes nothing\n"
		<< "uses any more; options keep the values they were set to\n"
		<< "\n"
		<< "usage:\n"
		<< "  reset                   resets the session\n";
		break;
	case tau::sat_sym: out
		<< "the sat command checks if a Tau formula is satisfiable and if so prints T and else F\n\n"
		<< "a tau formula is satisfiable if for all possible inputs there exist time compatible outputs at each\n"
		<< "point in time; an uninterpreted constant <:x> has one value, chosen before the first step\n"
		<< "a free variable is refused: quantify it (ex x ...) or write <:x>\n"
		<< "inputs under sometimes are read the same way (sat sometimes i1[t] = 1 is F)\n"
		<< "a formula that reads t outside every temporal operator is refused as too open; write G (...) around it\n"
		<< "a formula specifies from step 0: a conjunct with no future temporal operator, such as (a S b),\n"
		<< "is read at step 0 only, with a warning; write G (...) around it to state it at every step\n"
		<< "a formula gets T or F, or an error that names why it gets none; the README lists the\n"
		<< "cases that are not decided (Known LTL limitations, Uninterpreted constants)\n"
		<< "\n"
		<< "usage:\n"
		<< "  sat <rr>                checks the given tau formula with additional predicate and function definitions for satisfiability\n"
		<< "  sat <tau>               checks the given tau formula for satisfiability\n"
		<< "  sat <repl_history>      checks the Tau formula stored at the specified repl history position for satisfiability\n"
		<< "  sat <term>              checks whether the set of programs of a term of type tau is nonempty, as realizable does\n"
		<< "  sat E != 0              checks whether the set of programs E, a term of type tau, is nonempty ({S}:tau is the set of\n"
		<< "                          programs of S, ' its complement, & the intersection, | the union)\n"
		<< "  sat S1 &&& -S2          checks whether the set of programs of a semantic expression is nonempty, as realizable\n"
		<< "                          does: -S is the complement of the programs of S, &&& the intersection, ||| the union;\n"
		<< "                          they combine whole specifications, at the top level only\n";
		break;
	case tau::valid_sym: out
		<< "the valid command checks if a Tau formula is valid and if so prints T and else F\n\n"
		<< "a tau formula is valid if no trace violates it: validity quantifies over traces, not over\n"
		<< "an environment, so every input stream is read as an output (valid sometimes i1[t] = 1 is F)\n"
		<< "a free variable is refused: quantify it (all x ...) or write <:x>\n"
		<< "a formula gets T or F, or an error that names why it gets none; the README lists the\n"
		<< "cases that are not decided (Known LTL limitations, Uninterpreted constants)\n"
		<< "\n"
		<< "usage:\n"
		<< "  valid <rr>              checks the given tau formula with additional predicate and function definitions for validity\n"
		<< "  valid <tau>             checks the given tau formula for validity\n"
		<< "  valid <repl_history>    checks the Tau formula stored at the specified repl history position for validity\n"
		<< "  valid <term>            checks whether every program is in the set of programs of a term of type tau, as E = 1:\n"
		<< "                          {S}:tau is the set of programs of S, ' the complement of a set, & the intersection, | the union\n"
		<< "  valid S1 ||| -S2        checks whether every program is in the set of a semantic expression (-, &&&, |||)\n";
		break;
	case tau::unsat_sym: out
		<< "the unsat command checks if a Tau formula is unsatisfiable and if so prints T and else F\n\n"
		<< "a tau formula is unsatisfiable if there exist inputs such that there are no time compatible outputs\n"
		<< "at some point in time, whatever the values of the uninterpreted constants\n"
		<< "a free variable is refused: quantify it (ex x ...) or write <:x>\n"
		<< "a formula gets T or F, or an error that names why it gets none; the README lists the\n"
		<< "cases that are not decided (Known LTL limitations, Uninterpreted constants)\n"
		<< "\n"
		<< "usage:\n"
		<< "  unsat <rr>              checks the given tau formula with additional predicate and function definitions for unsatisfiability\n"
		<< "  unsat <tau>             checks the given tau formula for unsatisfiability\n"
		<< "  unsat <repl_history>    checks the Tau formula stored at the specified repl history position for unsatisfiability\n";
		break;
	case tau::realizable_sym: out
		<< "the realizable command checks if a Tau specification is realizable and if so prints T and else F\n\n"
		<< "a tau specification is realizable if there exists a winning system strategy that, for\n"
		<< "every possible sequence of inputs, produces outputs whose trace satisfies the specification\n"
		<< "(an always part at every step, a sometimes part at some step)\n"
		<< "a specification gets T or F, or an error that names why it gets none; the README lists the\n"
		<< "cases that are not decided (Known LTL limitations, Uninterpreted constants)\n"
		<< "\n"
		<< "usage:\n"
		<< "  realizable <rr>              checks the given tau formula with additional predicate and function definitions for realizability\n"
		<< "  realizable <tau>             checks the given tau formula for realizability\n"
		<< "  realizable <term>            checks whether the set of programs of a term of type tau is nonempty, as E != 0: {S}:tau is the set of\n"
		<< "                               programs of S, ' its complement, & the intersection, | the union\n"
		<< "  realizable <repl_history>    checks the Tau formula stored at the specified repl history position for realizability\n"
		<< "  realizable <tau> after <values>  checks whether the formula has a program that starts after the steps whose\n"
		<< "                               values are given, as in realizable G (o1[t] = o1[t-1]) after o1[0] = 1\n";
		break;
	case tau::unrealizable_sym: out
		<< "the unrealizable command checks if a Tau specification is unrealizable and if so prints T and else F\n\n"
		<< "a tau specification is unrealizable if no system strategy exists that, for every possible\n"
		<< "sequence of inputs, produces outputs whose trace satisfies the specification\n"
		<< "a specification gets T or F, or an error that names why it gets none; the README lists the\n"
		<< "cases that are not decided (Known LTL limitations, Uninterpreted constants)\n"
		<< "\n"
		<< "usage:\n"
		<< "  unrealizable <rr>              checks the given tau formula with additional predicate and function definitions for unrealizability\n"
		<< "  unrealizable <tau>             checks the given tau formula for unrealizability\n"
		<< "  unrealizable <term>            checks whether the set of programs of a term of type tau ({S}:tau) is empty\n"
		<< "  unrealizable <repl_history>    checks the Tau formula stored at the specified repl history position for unrealizability\n";
		break;
	case tau::unrealizable_core_sym: out
		<< "the unrealizable_core command prints a subset-minimal set of the top-level conjuncts\n"
		<< "of a Tau specification that is already unrealizable (`always (A && B)` counts as\n"
		<< "`always A` and `always B`); it prints `realizable` when the specification is\n"
		<< "realizable\n"
		<< "\n"
		<< "usage:\n"
		<< "  unrealizable_core <tau>          prints the core of the given specification\n"
		<< "  unrealizable_core <term>         prints a subset-minimal set of the sets intersected at the top of a term of type tau\n"
		<< "                                   ({S}:tau, & the intersection) whose intersection is empty\n"
		<< "  unrealizable_core <repl_history> prints the core of the specification at the given history position\n";
		break;
	case tau::explain_sym: out
		<< "the explain command says why a Tau specification is unrealizable: it prints the\n"
		<< "unrealizable core, then the environment's winning strategy against the core (the\n"
		<< "counter-strategy): a Moore machine over the atoms it names when ltlsynt decided\n"
		<< "the core, any inputs when the core is unsatisfiable, and otherwise why there is none\n"
		<< "\n"
		<< "usage:\n"
		<< "  explain <tau>                    explains the given specification\n"
		<< "  explain <term>                   explains the specification compiled from a term of type tau ({S}:tau)\n"
		<< "  explain <repl_history>           explains the specification at the given history position\n";
		break;
	case tau::dnf_sym: out
		<< "dnf converts a Tau expression to disjunctive normal form (DNF)\n"
		<< "\n"
		<< "usage:\n"
		<< "  dnf <term>              converts the given term to DNF\n"
		<< "  dnf <tau>               converts the given Tau formula to DNF\n"
		<< "  dnf <repl_history>      converts the Tau expression stored at the specified repl history position to DNF\n";
		break;
	case tau::cnf_sym: out
		<< "cnf converts a Tau expression to conjunctive normal form (CNF)\n"
		<< "\n"
		<< "usage:\n"
		<< "  cnf <term>              converts the given term to CNF\n"
		<< "  cnf <tau>               converts the given Tau formula to CNF\n"
		<< "  cnf <repl_history>      converts the Tau expression stored at the specified repl history position to CNF\n";
		break;
	case tau::nnf_sym: out
		<< "nnf converts a Tau expression to negation normal form (NNF)\n"
		<< "\n"
		<< "usage:\n"
		<< "  nnf <term>              converts the given term to NNF\n"
		<< "  nnf <tau>               converts the given tau formula to NNF\n"
		<< "  nnf <repl_history>      converts the Tau expression stored at the specified repl history position to NNF\n";
		break;
	case tau::mnf_sym: out
		<< "mnf converts a Tau expression to minterm normal form (MNF)\n"
		<< "\n"
		<< "usage:\n"
		<< "  mnf <term>              converts the given term to MNF\n"
		<< "  mnf <tau>               converts the given tau formula to MNF\n"
		<< "  mnf <repl_history>      converts the Tau expression stored at the specified repl history position to MNF\n";
		break;
	case tau::pnf_sym: out
		<< "pnf converts a Tau formula to prenex normal form (PNF): its quantifiers are\n"
		<< "moved to its front, each with a name of its own, over a quantifier-free matrix.\n"
		<< "A quantifier cannot be moved over or out of always, sometimes or another\n"
		<< "temporal operator without changing the meaning, so for a formula with both\n"
		<< "pnf says so instead of giving a form.\n"
		<< "\n"
		<< "usage:\n"
		<< "  pnf <tau>               converts the given Tau formula to PNF\n"
		<< "  pnf <repl_history>      converts the Tau formula stored at the specified repl history position to PNF\n";
		break;
	case tau::onf_sym: out
		<< "onf converts a tau formula to order normal form (ONF) on the specified variable\n"
		<< "\n"
		<< "usage:\n"
		<< "  onf <var> <tau>           converts the given tau formula to ONF using <var>\n"
		<< "  onf <var> <repl_history>  converts the Tau formula stored at the specified repl history position to ONF using <var>\n";
		break;
	case tau::subst_sym: out
		<< "the substitute command substitutes one or more Tau expressions in a Tau expression by other Tau expressions\n"
		<< "\n"
		<< "usage:\n"
		<< "  substitute <input> '[' <match> / <replace> ']'\n"
		<< "  substitute <input> '[' <match> / <replace> , <match> / <replace> , ... ']'\n"
		<< "  substitute <input> '[' ... ']' '[' ... ']' ...\n"
		<< "\n"
		<< "where:\n"
		<< "  <input> is the Tau expression in which to replace\n"
		<< "  <match> is the Tau expression to be replaced in <input>\n"
		<< "  <replace> is the Tau expression that is replaced for <match>\n"
		<< "\n"
		<< "  Note that if <input> is of type term, <match> and <replace> must be of type term\n"
		<< "  In general <match> and <replace> must be of the same type, so either both term or tau\n"
		<< "\n"
		<< "  All pairs of a bracket group are applied simultaneously in a single pass over\n"
		<< "  its input: every <match> is found against the original expression and no pair's\n"
		<< "  <replace> is ever re-matched by another pair of the group, so\n"
		<< "  'substitute x & y [x / y, y / x]' swaps x and y\n"
		<< "  Repeating the same <match> in two pairs of one group is an error\n"
		<< "\n"
		<< "  Several bracket groups compose sequentially: each group is applied to the\n"
		<< "  previous group's result, so 'substitute a | c [a / b] [b / d]' chains a to d\n"
		<< "  while 'substitute a | c [a / b, b / d]' yields b | c\n"
		<< "\n"
		<< "  The result must remain well-typed: a <replace> whose type conflicts with the\n"
		<< "  matched context (a different base type, or a different bitvector width) is\n"
		<< "  rejected. An unannotated <replace> adopts the matched context's type\n"
		<< "  A <match> that does not occur in <input> is reported with a warning\n"
		<< "\n";
		break;
	case tau::inst_sym: out
		<< "the instantiate command instantiates one or more variables in a Tau formula with the specified terms\n"
		<< "\n"
		<< "usage:\n"
		<< "  instantiate <input> '[' <variable> / <value> ']'\n"
		<< "  instantiate <input> '[' <variable> / <value> , <variable> / <value> , ... ']'\n"
		<< "  instantiate <input> '[' ... ']' '[' ... ']' ...\n"
		<< "\n"
		<< "where:\n"
		<< "  <input> is the Tau term to instantiate in\n"
		<< "  <variable> is the variable to be instantiated\n"
		<< "  <value> is the Tau term to instantiate with\n"
		<< "\n"
		<< "  Pairs and bracket groups behave exactly as in the substitute command: the pairs\n"
		<< "  of one group are applied simultaneously, several groups compose sequentially,\n"
		<< "  and the same type safety and no-match reporting apply (see 'help subst')\n"
		<< "\n";
		break;
	case tau::def_sym: out
		<< "the definitions command shows the stored function and predicate definitions, types\n"
		<< "and input/output stream variables\n"
		<< "\n"
		<< "usage:\n"
		<< "  <tau_rec_relation>      defines a tau predicate\n"
		<< "  <term_rec_relation>     defines a tau function\n"
		<< "  <def_input_cmd>         defines an input stream variable\n"
		<< "  <def_output_cmd>        defines an output stream variable\n"
		<< "  <def_type_cmd>          defines a type (see 'help type')\n"
		<< "  definitions             lists all definitions present in repl\n"
		<< "  definitions <number>    prints predicate or function at specified position\n"
		<< "\n"
		<< "Examples defining stream variables and functions can be found by typing \'help examples\'\n";
		break;
	case tau::type_sym: out
		<< "a type statement names a type: another name of a type (an alias), or a tuple\n"
		<< "type of named members; it holds for the rest of the session, a later statement\n"
		<< "for the same name replaces it, and definitions lists it\n"
		<< "\n"
		<< "usage:\n"
		<< "  type <name> = <type>                        defines an alias\n"
		<< "  type <name> = {<member>: <type>, ...}       defines a tuple type\n"
		<< "  type <name> of (<parent>, ...) = {...}      a tuple type that has the members of its\n"
		<< "                                              parents first\n"
		<< "\n"
		<< "is may stand for = and / for of\n"
		<< "\n"
		<< "examples:\n"
		<< "  type byte = bv[8]                 then x:byte is x:bv[8]\n"
		<< "  type Point = {a: sbf, b: sbf}     then p:Point = q:Point is p.a = q.a && p.b = q.b\n";
		break;
	case tau::examples_sym: out
		<< "examples\n"
		<< "\n"
		<< "  # an input stream variable reads the console or a file\n"
		<< "  i1 : sbf := in console\n"
		<< "  i2 : tau := in file(\"inputs.in\")\n"
		<< "\n"
		<< "  # an output stream variable writes the console or a file\n"
		<< "  o1 : sbf := out console\n"
		<< "  o2 : tau := out file(\"outputs.out\")\n"
		<< "\n"
		<< "  # a function: its body is a term\n"
		<< "  rr1(x,y,z) := (x & y) | z\n"
		<< "  # a predicate: its body is a formula\n"
		<< "  rr2(x,y,z) := (x = 0 || y = 0) && z = 0\n"
		<< "\n"
		<< "  # using them: prints %1: ab|c, then %2: T, then the definitions\n"
		<< "  normalize rr1(a,b,c)\n"
		<< "  sat ex a, b, c rr2(a,b,c)\n"
		<< "  definitions\n"
		<< "\n"
		<< "  # a Boolean function of two arguments over sbf with one result\n"
		<< "  sat ex f:bf<sbf>[2->1] all x, y f(x,y) = x & y\n"
		<< "\n"
		<< "each line runs as it is printed, one line at a time; a # starts a comment\n"
		<< "\n";
		break;
	default: out
		<< "no help available for this command; `help` lists the commands\n";
		break;
	}
}

// undef terminal color macros valid only for this file
#undef TC_STATUS
#undef TC_STATUS_OUTPUT
#undef TC_ERROR
#undef TC_PROMPT
#undef TC_OUTPUT

} // namespace idni::tau_lang

#endif // __IDNI__TAU__REPL_EVALUATOR_TMPL_H__
