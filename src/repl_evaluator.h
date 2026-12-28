// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file repl_evaluator.h
 * @brief REPL evaluator for the Tau interactive shell.
 *
 * Declares `repl_evaluator<BAs...>`, which handles command parsing, dispatch
 * to the Tau API, history management, and configuration for the interactive
 * read-eval-print loop.
 */

#ifndef __IDNI__TAU__REPL_EVALUATOR_H__
#define __IDNI__TAU__REPL_EVALUATOR_H__

#include <algorithm>
#include <chrono>
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include <ostream>
#include <set>
#include <cctype>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "boolean_algebras/ba_pack_traits.h"
#include "overflow_mode.h"
#include "rounding_mode.h"
#include "boolean_algebras/tau/tau_ba.h"
#include "api.h"
#include "io_context.h"
#include "cli_options.h"
#include "tau_spec.h"
#include "utility/diagnostics.h"
#include "utility/repl.h"
#include "parse_error_hint.h"
#include "typed_line_note.h"
#ifdef TAU_PARSER_HAS_FTXUI
#include "utility/repl_ftxui.h"
#endif

namespace idni::tau_lang {

/// A type written in a command: the annotated text (a variable or a
/// constant) and the type after its `:`, both as offsets of the command.
struct annotated_text {
	size_t begin, end;  ///< the annotated text, without the annotation
	std::string type;   ///< the type, without spaces
	bool variable;      ///< whether the annotated text is a variable
};

/// The two formulas of the command `realizable U after H` or `unrealizable U
/// after H`, as written, and which of the two it is.
struct after_question {
	std::string formula, played;
	bool negated = false;
};

/**
 * @brief REPL evaluator for the Tau interactive shell.
 *
 * Handles command parsing, dispatch to the Tau API, history management,
 * and option configuration for the interactive REPL session.
 * @tparam BAs Boolean-algebra type pack.
 */
template <typename... BAs>
requires BAsPack<BAs...>
struct repl_evaluator {
	friend struct repl<repl_evaluator<BAs...>>;
#ifdef TAU_PARSER_HAS_FTXUI
	friend struct repl_ftxui<repl_evaluator<BAs...>>;
#endif
	using history_ref = std::optional<std::pair<htref, size_t>>;

	using node = tau_lang::node<tau_ba<BAs...>, BAs...>;
	using tau_api = api<node>;
	using tau = tree<node>;
	using tt = tau::traverser;

	/// @brief Sinks for the evaluator's normal and error output; declared
	/// before every other member so they are ready for any member whose
	/// construction could print.
	std::ostream& out;
	std::ostream& err;

	/** @brief Runtime configuration options for the REPL session. */
	struct options {
		bool status              = true;  ///< Print status after each command.
		bool colors              = false; ///< Enable ANSI color output.
		bool print_history_store = true;  ///< Print index when storing to history.
		bool error_quits         = false; ///< Exit on error.
		bool charvar             = true;  ///< Use character-variable notation.
		bool repl_running 	 = true;  ///< Whether the REPL loop is active.
		bool print_benchmarks    = true;  ///< Print timing benchmarks.
		// The numeric limit options have no fields here: `set` writes
		// the library values through the api setters and `get` reads them
		// back, so a copy here could only fall out of sync.
#ifdef DEBUG
		/// Print each command's tree and result tree; on in a DEBUG build.
		bool debug_repl          = true;
		/// Log severity threshold; debug in a DEBUG build, else info.
		boost::log::trivial::severity_level
			severity = boost::log::trivial::debug;
#else // DEBUG
		/// Print each command's tree and result tree; on in a DEBUG build.
		bool debug_repl          = false;
		/// Log severity threshold; debug in a DEBUG build, else info.
		boost::log::trivial::severity_level
			severity = boost::log::trivial::info;
#endif // DEBUG
		bool experimental        = false; ///< Enable experimental features.
		/// The session's arithmetic: true after `overflow off` (typed
		/// widths, no wrap), false after `overflow on` (overflow_mode.h).
		bool overflow_off = !overflow_on_by_default;
		/// The session's rounding of floating-point results
		/// (rounding_mode.h).
		float_core::rounding rounding = float_core::rounding::even;
	};

	/**
	 * @brief Construct the evaluator with the given @p opt configuration.
	 *
	 * Binds the fields of @p opt to their options of
	 * @ref tau_cli_option_set, so a value that the repository holds, such
	 * as one of the command line, replaces the field. Applies the colors,
	 * the severity and charvar to the library, and makes every console
	 * input stream of a later `run` a non-blocking stream answered through
	 * eval().
	 * @param opt REPL options (default-constructed if not provided).
	 * @param out Sink of the normal output.
	 * @param err Sink of the errors and warnings.
	 */
	repl_evaluator(options opt = options{},
		std::ostream& out = std::cout, std::ostream& err = std::cerr);
	/// Unbinds the options and gives each of them its default value.
	~repl_evaluator();
	// the repository holds the address of each bound field
	repl_evaluator(const repl_evaluator&) = delete;
	repl_evaluator& operator=(const repl_evaluator&) = delete;
	/**
	 * @brief Parse and evaluate the REPL source string @p src.
	 *
	 * While a `run` session waits for an answer, @p src is that answer (a
	 * stream value, or Enter/q at the continue prompt) instead of a
	 * command. Errors are printed to the error stream, not returned.
	 * @param src One or more `.`-separated commands entered by the user.
	 * @return The REPL code: 0 to go on, 1 to quit (the `quit` command, or
	 * any error when `error_quits` is set), 2 when @p src is incomplete and
	 * more lines are needed.
	 */
	idni::diagnostics::result<int> eval(const std::string& src);
	/**
	 * @brief Evaluate @p src as the whole input, as `tau -e` does.
	 *
	 * No line follows, so an input that ends too early is reported as a
	 * syntax error, as any other one, instead of waiting for more lines.
	 * With @p console_values false (`tau -e`), a run that waits for the
	 * value of a console input is an error and ends right after its
	 * command, before the next command of @p src runs.
	 * @param src One or more `.`-separated commands.
	 * @param console_values Whether the input could give the value of a
	 * console input stream.
	 * @return The REPL code of eval(), never 2.
	 */
	idni::diagnostics::result<int> eval_whole(const std::string& src,
		bool console_values = true);
	/**
	 * @brief End the input of the session, once the frontend or `tau -e`
	 * has no more of it.
	 *
	 * A command the input left incomplete is evaluated as the whole input,
	 * so it runs or is a syntax error like any other. A run that asks
	 * whether to go on does so while a value given there waits for its read.
	 * With @p console_values false (`tau -e`, which reads no value of a
	 * console input), a run that waits for such a value is an error, and ends.
	 * @param console_values Whether the input could give the value of a
	 * console input stream.
	 * @return The REPL code of eval_whole(), or 1 when the run that waits
	 * is an error under `error_quits`, else 0.
	 */
	idni::diagnostics::result<int> end_input(bool console_values = true);
	/** @brief Rebuild the prompt string and push it to the active REPL frontend. */
	void reprompt();

	/// @brief The exit code of the session once it ended: 1 after a line
	/// failed under `--error-quits`, 0 after a clean end.
	int exit_code() const { return error && opt.error_quits ? 1 : 0; }

#ifdef TAU_PARSER_HAS_FTXUI
	/**
	 * @brief Single-key hook for the FTXUI REPL: drives the interactive
	 * `run` continue/quit gate and Ctrl-C abort without a submitted line.
	 * @param key The key name, e.g. "enter", "q", "ctrl-c".
	 * @return What the frontend does with the key: nothing claimed while no
	 * `run` waits, submit (Enter continues, q or Ctrl-C quits; Ctrl-C at a
	 * stream prompt aborts the run) or consume.
	 */
	repl_key_action on_repl_key(const std::string& key);
#endif

private:
	/// @brief What the *next* eval() call's input line answers, while set;
	/// eval() checks this before parsing src as a normal CLI command.
	struct pending_request {
		/// The continue/quit gate, or a value for a console input stream.
		enum kind_t { continue_or_quit, stream_value } kind;
		std::string label; ///< prompt text shown while awaiting the answer
		/// Stream the answer is written to, and its name.
		std::shared_ptr<repl_pending_input_stream> stream; // stream_value only
		/// The name of the stream asked for, of the whole tuple for a member.
		std::string name{}; // stream_value only
		/// Time point the stream waits at.
		size_t time_point = 0; // stream_value only
		/// BA type of the value; null for a tuple-typed (ADT) stream.
		tref type_tree = nullptr; // stream_value only: for incomplete check
	};
	/// An update given after the word `preview` at a prompt: the question it
	/// asks waits for the values of its step.
	struct held_preview {
		std::string update;
		/// The prompt it was given at, asked again after the answer.
		pending_request asked;
	};
	/// @brief State for one resumable `run` session: the interpreter and
	/// its benchmarking survive across multiple eval() calls. `rep`
	/// accumulates one timed scope per continue_running() invocation, so
	/// the session total never includes the interactive wait between
	/// invocations.
	struct run_session {
		interpreter<node> interp;
		report rep;
		/// @brief Step count at which `run N steps` pauses; empty means
		/// unbounded.
		std::optional<size_t> steps_to_run;
		/// Steps that produced output so far in this session.
		size_t steps_done   = 0;
		/// Whether a refused value was followed by how a run is ended.
		bool exit_told = false;
		/// The values given by name for reads that have not come yet.
		named_input_lines named;
		/// The values given at the question whether to go on, for the next
		/// reads, the oldest first.
		std::deque<std::string> kept;
		/// The preview that waits for the values of its step.
		std::optional<held_preview> preview;
		/// The values given at the prompts of one step, by the name of the
		/// stream, and that step.
		std::map<std::string, std::string> values;
		size_t values_at = 0;
		/// Take ownership of the interpreter @p i.
		run_session(interpreter<node> i) : interp(std::move(i)) {}
	};

	// commands
	/// @brief Execute the `version` command: print the version and the
	/// algebras of the pack.
	void version_cmd();
	/// @brief Execute the `help` command @p n: help on its argument, or the
	/// command overview when it has none.
	void help_cmd(const tt& n) const;
	/// @brief The help on the command or the topic whose nonterminal is @p nt.
	static std::string help_text(size_t nt);

	// history of previous results
	/// @brief Print the history entry @p command names (`%n` or `%-n`); a
	/// location that does not exist is an error.
	void history_print_cmd(const tt& command);
	/// @brief Store the expression of @p command in the history.
	void history_store_cmd(const tt& command);
	/// @brief List all history entries, with absolute and relative index.
	void history_list_cmd();

	// options
	/// @brief Read or update a session option through its codec and hook.
	/// A bare get lists the session options. A flag command takes no value.
	void option_cmd(const tt& n, size_t kind);
	/// @brief Print @p rep, the refusal of the option @p name or of a value
	/// for it, and what to write instead: the names like it, or what the
	/// option takes and what it is.
	void refuse_option(const report& rep, const std::string& name);
	// substitution and instantiation of formulas
	/// @brief Execute the `subst` command @p n: each bracket group of
	/// match/replace pairs applies simultaneously to the previous group's
	/// result. A pattern that matches nothing is a warning; a result that
	/// no longer type-checks is rejected.
	/// @return The substituted expression, or nullptr after an error.
	tref subst_cmd(const tt& n);
	/// @brief Execute the `inst` command @p n: `subst` whose match sides
	/// must all be variables.
	/// @return The instantiated expression, or nullptr after an error.
	tref inst_cmd(const tt& n);

	// subformula selection
	/// @brief The distinct subformulas of the formula or term @p fm in
	/// pre-order: @p fm first, each formula as it appears and the terms
	/// under a formula after it.
	trefs subformulas(tref fm) const;
	/// @brief Execute the `subformulas` command @p n: print the
	/// subformulas of its argument, numbered from 1.
	void subformulas_cmd(const tt& n);
	/// @brief Execute the `select` command @p n: the subformula of its
	/// argument at the position `subformulas` prints.
	/// @return The subformula, or nullptr when the position is out of range.
	tref select_cmd(const tt& n);

	// definitions
	/// @brief Store the recurrence relation of @p n and register its head;
	/// a relation whose relative offset its head cannot bind is rejected.
	void def_rr_cmd(const tt& n);
	/// Reads again the definitions typed before the one at @p defined that call
	/// its name, where that is the name of a builtin operation: they were read
	/// with the builtin, and a call finds a definition typed later as well.
	void read_again_for(size_t defined);
	/// Rebind a stored body to the heads in scope, keeping its input modes.
	result<tref> read_definition(size_t i, const htrefs& heads,
		tref& before_shift) const;
	/// The session definitions called by a text, in definition order.
	result<htrefs> definitions_for(tref text) const;
	/// @brief Print the stored recurrence relation numbered by @p n
	/// (1-based).
	void def_print_cmd(const tt& n);
	/// @brief List the stored recurrence relations, streams and the io
	/// context.
	void def_list_cmd();
	/// @brief Store the input or output stream definition of @p n; a name
	/// with a reserved internal prefix is rejected.
	void def_stream_cmd(const tt& n);
	/// @brief Store the ADT type definition of @p n, replacing an earlier
	/// one of the same name.
	void def_type_cmd(const tt& n);

	// session management
	/// @brief Execute `reset`: stop the run, clear the history and the
	/// definitions, and free the unreachable tree nodes (api::reset).
	void reset_cmd();
	// type inspection
	/// @brief Execute `whatis` on @p n: print its node type and, for a term
	/// or formula, its BA type.
	/// @return The argument as applied, or nullptr when it has none.
	tref whatis_cmd(const tt& n);
	/// @brief Execute `explicit` on @p n: print the specification with the
	/// start each statement has today written into it
	/// (rewrite_explicit_time), read as `valid` reads it when @p as_valid;
	/// a formula with a definition call is refused. Nothing is stored in
	/// the history.
	void explicit_cmd(const tt& n, bool as_valid);

	// Tau API
	// The commands below that return a tref return the result to store in
	// the history, or nullptr when there is none (an error was printed, or
	// the argument was rejected).
	/// Report a conversion or substitution and return its history value.
	tref expression_result(const result<tref>& res) const {
		return report_result(res) ? res.value() : nullptr;
	}
	/// @brief The term left under a formula wrapper by a function call,
	/// or the applied expression itself.
	static tref unwrap_term(tref value);
	/// @brief Decide the specification in @p n with @p decide, one of
	/// sat, unsat, valid, realizable and unrealizable of the api. Free
	/// variables are refused first, in the words of a specification
	/// command with @p spec.
	/// @return T or F.
	template <typename F>
	tref verdict_cmd(const tt& n, F&& decide, bool spec = false);
	/// @brief The unrealizable core of the specification in @p n, for
	/// `unrealizable_core` and `explain`.
	/// @return The core; nullopt once the command is answered: the spec was
	/// rejected, an error was printed, or the core is empty and
	/// `realizable` was printed.
	std::optional<trefs> unrealizable_core(const tt& n);
	/// Print the unrealizable core and, for explain, its counter-strategy.
	void unrealizable_core_cmd(const tt& n);
	/// @brief Execute `run [N steps] [<spec>]` from @p n: start a session
	/// on the spec and the stored definitions (replacing any stored one),
	/// or continue the stored session; N bounds the steps of this call.
	void run_cmd(const tt& n);
	/// @brief `stop` command: clear the stored `run` session (if any).
	void stop_cmd();
	/// @brief `memory` command: print the interpreter's variable map.
	void memory_cmd();
	/// @brief Execute `ltl` on @p n: print the LTL(ABA) explanation of the
	/// formula `realizable` decides, with its verdict.
	void ltl_cmd(const tt& n);
	/// @brief Resume a `run` session until it finishes or needs input
	/// (suspends via `pending`); @p retry re-asks it on a rejected value.
	void continue_running(std::optional<pending_request> retry = std::nullopt);
	/// @brief The type tree of the console input @p name of the run, null for
	/// a tuple; nullopt when the run reads no such stream from the console.
	std::optional<tref> console_input_type(const std::string& name) const;
	/// @brief The request that asks for the value of the input @p var at step
	/// @p step, which @p stream holds.
	pending_request request_for(tref var,
		const std::shared_ptr<repl_pending_input_stream>& stream, size_t step);
	/// @brief Give the stream @p req asks for the value @p value, and keep it
	/// for a preview of the same step.
	void take_value(const pending_request& req, const std::string& value);
	/// @brief Expand history in an input of type tau. On failure a queued
	/// answer keeps its text and a direct answer is asked for again.
	bool read_history_refs(bool tau_value, std::string& value);
	/// @brief Supply a queued answer to @p asked, if there is one.
	bool take_given(const pending_request& asked);
	/// @brief Answer the preview of the running session, or ask for a value of
	/// its step first.
	void continue_preview();
	/// @brief Print what @p told says of an update.
	void print_preview(const typename api<node>::update_preview& told) const;
	/// @brief Print benchmarks and clear the current `run` session.
	void finish_running();
	/// @brief True if @p src is an incomplete (multiline) value of BA type
	/// @p type_tree, enabling the same continuation as top-level input.
	bool stream_value_incomplete(const std::string& src,
		tref type_tree) const;
	/// @brief Apply the argument of solve or lgrs and print its solution.
	void solve_cmd(const tt& n);
	/// @brief Print the solution @p res of @p value, "no solution" when
	/// unsat is its only error, or the error.
	void print_solver_result(const result<subtree_map<node, tref>>& res,
		tref value);
	/// @brief Report that the type option of `solve` contradicts the type
	/// of @p typed, a variable or constant of its formula, naming the
	/// annotation as the user wrote it and where.
	void report_contradicted_type(tref typed);
	/// @brief Evaluate the single command @p n and store its result in the
	/// history. A command other than a control command (quit, clear, help,
	/// version, get, set, enable, disable, toggle, reset) runs under the
	/// time and memory limits.
	/// @param read The time reading the command took, its share of the
	/// reading of its line (reading_share): it counts in the command's time
	/// limit.
	/// @return 1 for `quit`, 0 otherwise.
	int eval_cmd(const tt& n,
		std::chrono::steady_clock::duration read = {});

	/// @brief Print an "invalid argument" error and return `nullptr`.
	tref invalid_argument() const;

	/// @brief Print one command-level error to the REPL's error stream
	/// and mark the line failed.
	void print_error(code c, std::string_view msg,
		std::initializer_list<idni::diagnostics::attr_in> extra = {}) const;
	/// @brief fail() for the report of the failed @p res.
	template <typename T>
	void fail(const result<T>& res) const;
	/// @brief Print the report @p rep of the work that failed to the REPL's
	/// error stream and mark the line failed. Its timings and counts print
	/// only with `benchmarks` on.
	void fail(const report& rep) const;
	/// @brief Print one command-level warning to the REPL's error stream.
	void print_warning(std::string_view msg,
		std::initializer_list<idni::diagnostics::attr_in> extra = {}) const;

	struct history_span {
		size_t begin, end;
		bool alone, in_constant;
	};
	struct parsed_cli {
		tref root = nullptr;
		std::vector<std::array<size_t, 2>> commands{};
		std::vector<history_span> refs{};
		size_t kind = 0;
		std::optional<after_question> after{};
		bool solves() const {
			return kind == tau_parser::solve_cmd || kind == tau_parser::lgrs_cmd;
		}
	};
	/// Shape a line or one of its commands. A null tree with no error
	/// asks for more input. Type only after earlier commands have run.
	parsed_cli parse_cli(const std::string& src);
	result<tref> make_cli(const parsed_cli& parsed, const std::string& src);

	/// @brief The types and the directions of the streams and the global
	/// type scope before a command line, and the names of the streams the
	/// line declared or used in a definition.
	struct stream_types_before {
		subtree_htref_map<node, size_t> types, inputs, outputs;
		subtree_map<node, size_t> scope;
		std::set<std::string> kept;
		/// the keys of scope are raw trees: held here, so that a gc
		/// while the line runs (a `run` steps) keeps them
		std::vector<htref> pins;
	};
	/// Read one command in the session left by its predecessors. The start
	/// includes its share of reading the line. A rewrite has no line offset.
	int run_command(parsed_cli parsed, const std::string& src,
		const std::string& line, size_t at, std::chrono::steady_clock::time_point start,
		stream_types_before& before);
	stream_types_before save_stream_types() const;
	/// @brief After a line: keeps the types and directions of the
	/// streams the session declares or its definitions use (as this line
	/// left them for the streams it declared or defined, in @p
	/// before.kept, and as they were before it otherwise), and those of
	/// the internal streams of a run while the session holds one, and drops
	/// every other stream's: what type inference found for a stream a
	/// command only uses ends with that command.
	void forget_inferred_stream_types(const stream_types_before& before);
	/// @brief Warns when the line @p src, typed as @p cli, reads a stream
	/// it writes no type for as the default type, and an earlier line of the
	/// session had another type for it: a type inside a command ends with
	/// the command. Once for a stream, and not for the streams the session
	/// declares or its definitions use, nor for those in @p kept, which
	/// this line declares.
	void note_streams_read_as_default(tref cli, const std::string& src,
		const std::set<std::string>& kept);
	/// @brief Adds to @p names the stream a declaration @p t names and
	/// the streams the formula or definition @p t uses.
	static void add_stream_names(tref t, std::set<std::string>& names);
	/// Add the streams of the current definitions, collected once per tree.
	void add_stored_stream_names(std::set<std::string>& names);
	/// The names of each stored definition's tree, with a handle that
	/// keeps the tree, so its address names no other tree while it is
	/// here. Emptied when it holds many more trees than the definitions
	/// in force.
	std::unordered_map<tref, std::pair<htref, std::vector<std::string>>>
		stream_names_memo_;

	/// Mark the streams, definitions and types of the session and line.
	std::string names_marked(const std::string& text) const;
	/// References standing for formulas, including in nested tau constants.
	void collect_history_refs(tref n, const std::string& src,
		std::vector<history_span>& out, size_t offset = 0, size_t parent = 0);
	/// Check each reference before typing, and read its entry
	/// (read_entry_now). Only write @p rewritten when text must replace a
	/// reference: a console value and a constant have no command tree to
	/// splice an entry into.
	bool expand_formula_history_refs(const parsed_cli& parsed,
		const std::string& src, std::string& rewritten, bool console);

	struct history_entry;
	/// Operations by name and number of arguments, each with how often a text calls it.
	using operation_calls = std::map<std::pair<std::string, size_t>, size_t>;
	struct history_answer;
	/// @brief A reference stands for the text of its entry, read in the
	/// modes in force. An entry typed in them is its tree, unless it calls an operation
	/// whose name has a definition (calls_defined_operation). The text of any other is
	/// read here, as a line of its own is and with the names it has, for the command
	/// that runs (entry_now).
	/// @return False when the text is refused, with the error printed.
	bool read_entry_now(size_t pos);
	/// @brief The operations that the text @p text calls, in its constants `{ }` too.
	static operation_calls operations_called(const std::string& text);
	/// @brief The operations that the command that runs calls, in its own text and in
	/// the lines of the entries that it names.
	operation_calls operations_typed() const;
	/// @brief Whether @p entry calls an operation by the name and the number of arguments
	/// of a definition, as `sqrt(x)` after `sqrt(x:f16):f16 := x`. The tree of an entry
	/// read before that definition still holds the operation.
	bool calls_defined_operation(const history_entry& entry) const;
	/// @brief The text of @p entry (entry_text) for a line that is read with the
	/// definitions there are now.
	/// @return None, with the error printed, when it shows another operator as a call of
	/// a name that has a definition. It can only do so where it calls the name more often
	/// than the tree does. Then each of them has to be one that was typed
	/// (history_entry::calls). A call that was typed and is shown in another way, as
	/// `fgt(x, y)` by `flt(y, x)`, is refused, too.
	std::optional<std::string> text_read_now(const history_entry& entry) const;
	/// @brief The history entry at 0-based position @p pos, with each function that has
	/// got its definition since then as a call of it (functions_as_defined).
	/// @return None when the entry is refused, with the error printed.
	std::optional<history_entry> entry_as_defined(size_t pos) const;
	/// @brief The history entry at 0-based position @p pos as the command
	/// that runs reads it (read_entry_now).
	const history_entry& entry_now(size_t pos) const;
	/// @brief The text of @p entry as it was typed (history_entry::to_read),
	/// or else as it is shown, for the parser: with every type written out,
	/// as an untyped variable would take the default type there.
	/// Without @p as_calls only what is a call in the tree is one in the text, and
	/// `-x` or `x ^ {-0.0}:f16` is no `neg(x)`: a text to count, not to read again.
	std::string entry_text(const history_entry& entry, bool as_calls = true) const;
	/// A quoted specification in a definition keeps the trace semantics it
	/// was read under.
	result<bool> check_trace(tref value, bool finite) const;

	/// @brief Report that the history reference @p ref names no entry.
	void out_history_missing(const std::string& ref) const;

	/// @brief Bind the fields of `opt` to their options. A failure goes to
	/// the error stream.
	void bind_repl_options();
	/// The names that bind_repl_options() bound.
	std::vector<std::string_view> bound_options;

	/// @brief Specification gate: print an error when @p fm reads a
	/// stream at a fixed position before step 0.
	/// @return True when @p fm is rejected; false for a null @p fm.
	bool reject_unsupported_spec(tref fm) const;
	/// @brief The command argument @p arg as written: a history reference
	/// is the entry it names; nullptr when there is none.
	tref written_arg(tref arg) const;
	/// @brief Specification gate: print an error naming the free variables
	/// of the argument @p arg as written (spec_free_variables). A term is
	/// left to the command, which refuses it or compiles it. With
	/// @p formula, the error is the one of sat, unsat and valid.
	/// @return True when @p arg is rejected.
	bool reject_free_variables(tref arg, bool formula = false) const;

	/// @brief Execute `overflow on|off` from @p n: the arithmetic of what
	/// the session reads next (overflow_mode.h).
	void overflow_cmd(const tt& n);
	/// `rounding even|away|up|down|zero`: the mode of the floating-point
	/// operations the session reads next (rounding_mode.h).
	void rounding_cmd(const tt& n);

	/// @brief Turn bv-widening off again, with an error, when an option
	/// command turned it on under `overflow off`: the two exclude each
	/// other, whichever comes second is refused.
	void overflow_widening_guard();

	// history
	/// @brief Retrieve the history entry @p n references.
	/// @param silent Do not print why the location does not exist.
	/// @return Its 0-based position, or nullopt (with an error printed) when it
	/// does not exist.
	std::optional<size_t> history_retrieve(const tt& n, bool silent = false) const;
	/// @brief The history entry @p n references as a command reads it
	/// (entry_now). A solver, for which a read is a value (reads_as_written),
	/// gets no constraint of a read (where_all_reads_exist), nor the start of a
	/// formula that reads ahead: the entry has its reads ahead moved back. An
	/// entry typed alone keeps a quantifier whose value a stream keeps as
	/// written; every command but those that keep it too
	/// (quantified_values_as_written) gets the stream in its place.
	/// @param silent Do not print why there is none.
	history_ref history_read_now(const tt& n, bool silent = false) const;
	/// @brief The entry that the command makes of @p value.
	/// @param before_shift The formula @p value stands for as typed, before
	/// its forward references were shifted (history_entry::typed), or nullptr.
	history_entry entry_of(tref value, tref before_shift);
	/// @brief The entry of the formula or term @p command, typed alone.
	history_entry entry_typed(const tt& command);
	/// @brief The answer @p now of the command. It is a new entry of the
	/// history unless the last entry is the same, also as typed
	/// (history_as_typed), or always with @p new_position, as `select` asks.
	history_answer answer_of(history_entry now, bool new_position = false);
	/// @brief Append the entry of @p answer to the history when it is a new
	/// one, and print the last entry when `print_history_store` is on.
	void history_store(history_answer answer);
	/// @brief Whether @p fm, or a definition it calls, reads a stream at a
	/// relative step other than t, ahead [t+k] or back [t-k]. The index of
	/// a call, `f[n-1](x)`, reads none.
	bool reads_relative(tref fm) const;
	/// @brief The formula that `normalize` was given, as typed, where its
	/// normal form @p result reads another step only to keep a quantified
	/// value: a decision can start the formula before that rewrite again. It
	/// must be self-contained, as a later definition could change a call.
	/// nullptr for any other command or result.
	tref before_normal_form(const tt& command, tref result) const;
	/// @brief The text of @p entry, which reads back as its value.
	std::string history_text(const history_entry& entry) const;
	/// @brief Print the history entry at 0-based position @p id, whose text is
	/// @p text, as `%id+1`, and also its relative index when
	/// @p print_relative_index.
	void print_history(const size_t id, const std::string& text,
		bool print_relative_index = true) const;

	/// @brief Whether the stored io def @p d declares a tuple-typed (ADT)
	/// stream, which was flattened and registered per member when it was
	/// declared (adt_flatten_rewrite_io_def), so a spec skips its tree.
	bool is_adt_io_def(tref d) const;

	/// @brief Add @p main, the session's stored ADT types and streams, and
	/// the stored recurrence relations @p main calls, directly or through
	/// another, to @p spec. A tuple-typed stream is left out: its members
	/// were registered when it was declared. A definition in @p main
	/// replaces the session's definition of the same head, whatever the
	/// types of the two (definitions_read_with).
	/// @param failure Collect an error reading a definition on a tentative
	/// reading of the command.
	/// @return False when a definition could not be read.
	bool add_session_defs(tau_spec<node>& spec, tref main,
		report* failure = nullptr) const;
	/// @brief Resolve a history reference and apply the session definitions.
	/// @param run Read from step 0 (nso_rr_apply_to_run).
	/// @param failure For a tentative reading as written, collect its report
	/// and leave the global definitions alone. Otherwise register the folded
	/// definitions and print diagnostics directly.
	tref get_applied(tref arg, bool run = false, report* failure = nullptr) const;
	/// @brief @p n when it is a @p nt node, or the history entry it names
	/// when that is one.
	tref subst_arg(typename node::type nt, tref n) const;
	/// @brief The applied tree shifted for the current trace, or nullptr.
	/// @param run As in get_applied().
	tref get_any(tref arg, bool run = false) const;
	/// @brief get_any() for the commands that decide or run a
	/// specification: every literal as written.
	/// @param start_at_zero The command decides or runs the specification
	/// (sat, unsat, valid, realizable, unrealizable, unrealizable_core,
	/// explain, run, and ltl, which prints realizable's verdict).
	tref get_spec_as_written(tref arg, bool start_at_zero = false) const;
	/// @brief The history entry at 0-based position @p pos as it was typed:
	/// for an entry stored from a formula typed alone, that formula before
	/// its forward references were shifted (history_entry::typed); the entry
	/// itself otherwise. A reference inside a larger formula stands for
	/// it, so that the shift, and the start at step 0 of a decision over
	/// infinite traces, read it once, as they read the formula written in
	/// its place: the entry has its reads ahead moved back already, which
	/// the start at step 0 would read as reads before step 0. A command's
	/// result carries its own start.
	tref history_as_typed(size_t pos) const;
	/// @brief @p typed, an entry or a command kept as typed
	/// (get_options::before_shift), as a line reads it under the trace
	/// semantics in force: over infinite traces with its operators over the
	/// types the engines read (pack_lower_readings). Over finite ones, and
	/// with a starred read, it is @p typed: its comparisons are decided first
	/// where they read a step that does not exist.
	tref as_read_now(tref typed) const;
	/// @brief @p fm with its forward references shifted under the trace
	/// semantics in force now (shift_forward_references), which a command
	/// line is parsed without for a clause with since or trigger
	/// (defer_past_forward_shift).
	/// @return The shifted tree, or nullptr with the report printed.
	tref shift_now(tref fm) const;
	/// @brief The definition rr_defs[@p i] under the trace semantics in
	/// force: over finite traces as it was typed (rr_defs_typed).
	tref session_def(size_t i) const;
	/// @brief Registers every session_def() again, after the trace semantics
	/// changed or a command registered some of them simplified.
	void register_session_defs();
	/// @brief Infer @p n's BA types and rebuild it through the hooks, so it
	/// can be matched against a command's result. Returns @p n if
	/// inference fails.
	tref infer_for_match(tref n) const;

	/// Report a command's diagnostics and say whether it has an answer.
	template <typename T>
	bool report_result(const result<T>& res) const;
	/// @brief Print @p rep to the error stream, if benchmarking is on.
	void print_benchmarks(const report& rep) const;
	/// @brief Print the warnings of @p rep, a command that succeeded, that no
	/// print wrote yet: with the benchmarks on, their tree has them already where
	/// the command prints it (print_benchmarks).
	void print_warnings(const report& rep) const;

	/// @brief Structural equality of @p a and @p b ignoring type
	/// annotations and resolved BA type ids.
	bool equal_modulo_types(tref a, tref b) const;

	/// The modes that say how an operator is typed, and a read of a step
	/// that a trace may not have.
	struct typing_modes {
		arithmetic_modes arithmetic;
		bool finite;
		bool operator==(const typing_modes&) const = default;
	};
	typing_modes modes_in_force() const {
		return { { opt.overflow_off, opt.rounding }, ltl_finite_routing() }; }

	/// An entry of the history.
	struct history_entry {
		/// The formula or term as it is shown, with its reads ahead moved
		/// back over infinite traces.
		htref value;
		/// For a formula typed alone, or a normal form whose only shifts
		/// keep quantified values, the formula before its forward references
		/// were shifted and its operators written over the types the engines
		/// read (get_options::before_shift); empty for any other entry. A
		/// decision or a run reads this formula (history_lookup).
		htref typed;
		/// What its text is made of (entry_text), and what a line that names
		/// the entry takes in (history_lookup): the formula or term of a line
		/// as typed, each constant of type tau with its text beside its value;
		/// `typed` for a normal form; empty for any other result.
		htref to_read;
		/// The texts it came from as the user wrote them: the command that
		/// stored it, and the texts of the entries that command referred to.
		/// A stored result is folded and normalized, in an order that follows
		/// the session. A `run` of a history reference uses these texts
		/// to choose its depth-zero constants (constant_choice_texts).
		htrefs texts;
		/// Whether it was typed with `-`, `&&&` or `|||`, or comes from such an
		/// entry: it is a specification then, though its value is the term of
		/// type tau these operators are written into.
		bool specification;
		/// The modes it was typed in; none for an answer that holds an
		/// operator of other modes than its command (note_modes).
		/// In other modes a reference reads its text (read_entry_now).
		std::optional<typing_modes> modes;
		/// How its names were read (`charvar`): they stay as they are.
		bool charvar;
		/// The operations that its lines call (operations_typed). Its text can call one
		/// more often: `-x` and `x ^ {-0.0}:f16` print as `neg(x)`. For an answer each
		/// number is 0, since no call of it was typed.
		operation_calls calls;
	};
	/// What a command answers with a formula or a term.
	struct history_answer {
		history_entry entry;
		/// Whether the entry is a new one: otherwise the last entry says the
		/// same and is shown again.
		bool fresh;
		/// The text of the entry shown.
		std::string text;
	};
	/// The history, oldest first.
	std::vector<history_entry> H;
	/// The session's options.
	options opt{};
	// Held as htrefs, not raw trefs: interpreter::step() calls maybe_gc(),
	// and bintree<node>::gc() destroys every node that is neither reachable
	// from a live htref nor in the keep set collect_live_refs() builds --
	// which never mentions the REPL. A `run` would otherwise free the
	// definitions this session keeps reading afterwards.
	/// Stored recurrence relations, in definition order.
	htrefs rr_defs;
	/// A definition as the user typed it, with what decided how it was read:
	/// it means the same when it is read again (read_again_for).
	struct typed_definition {
		std::string text;
		bool overflow_off;
		float_core::rounding rounding;
		bool charvar;
		bool finite;
	};
	/// What the user typed for each of rr_defs, the text empty where it is
	/// not known.
	std::vector<typed_definition> rr_texts_;
	/// Each of rr_defs as typed, before its reads were shifted: read over
	/// infinite traces it loses its stars, which finite traces tell apart.
	htrefs rr_defs_typed;
	/// Where each of rr_defs stands, by its head untyped.
	definition_places<node> rr_def_places;
	/// Stored input and output stream definitions, as declared.
	htrefs io_defs;
	// ADT type_def statements accepted via def_type_cmd, kept so they can be
	// prepended (before rr_defs/io_defs) wherever a spec is assembled from
	// stored definitions -- see get_applied() -- and, via names, so a `type`
	// statement typed at the REPL still parses as a type_name on every
	// later line.
	htrefs type_defs;
	/// Names the session's parses grow into type_name, spanning every line.
	tau_dynamic_context names;
	// TODO (MEDIUM) this dependency should be removed
	/// The terminal frontend, set by the repl itself; null otherwise.
	repl<repl_evaluator<BAs...>>* r = 0;
#ifdef TAU_PARSER_HAS_FTXUI
	/// The FTXUI frontend, set by it; null otherwise.
	repl_ftxui<repl_evaluator<BAs...>>* r_ftx = nullptr;
#endif
	/// The current line failed: every error the evaluator prints sets it,
	/// the const lookups' too. It colors the prompt and, with error_quits,
	/// ends the REPL.
	mutable bool error = false;
	/// Terminal colors, on when `opt.colors` is.
	term::colors TC{};

	/// The stored `run` session; null when none.
	std::unique_ptr<run_session> running;
	/// What the next eval() call answers, while a `run` waits.
	std::optional<pending_request> pending;
	/// When the reading of the line eval() reads stops: its start and the
	/// time limit in force then; none without a time limit. A line read past
	/// it answers that limit, and none of its commands runs.
	std::optional<std::chrono::steady_clock::time_point> reading_deadline_;
	// the first input may start with a UTF-8 byte order mark
	bool input_started_ = false;
	// Set by eval_whole: no line follows, so an unexpected end is an error.
	bool whole_input_ = false;
	// The names that a line states while eval() runs it command by command:
	// each is known in the commands before it, too.
	names_before line_names_{};
	/// The type other than the default an earlier line had for a stream, and
	/// the streams note_streams_read_as_default has warned of.
	std::map<std::string, size_t> earlier_stream_types_;
	std::set<std::string> told_stream_types_;
	// Set by eval_whole for a source with no console values (`tau -e`):
	// no later line answers a run that waits for one, so run_command
	// ends such a run after its command.
	bool no_console_values_ = false;
	/// @brief End a run that waits for the value of a console input that
	/// no line will give, and report the stream and step as an error.
	/// @return Whether a run was ended.
	bool end_unanswerable_run();
	// The text of the command or value the last eval() found incomplete, which
	// the next line continues; end_input() evaluates it when none comes.
	std::string incomplete_;
	// Whether the text eval() gets next stood behind the name of its read: it is
	// a value then, and never the answer that ends the run.
	bool given_by_name_ = false;
	// The front of the text a run waits to have finished that is answered
	// already: the unfinished value a line with a name ended. The next line
	// comes with all of it again.
	std::string answered_;
	/// The line given last as an input value of a run.
	std::string answer_;
	/// One command while it runs. The spelling gives diagnostics their
	/// places, the untyped tree gives structural operations their input,
	/// and the typed tree before shifting preserves the original reads.
	struct command_input {
		const std::string& line;
		std::optional<size_t> begin;
		std::string text{};
		tref written = nullptr, before_shift = nullptr;
		// before_shift with the texts of its constants of type tau.
		tref with_texts = nullptr;
		std::optional<after_question> after{};
		// Entries inside formulas explain free names. All entries,
		// direct references first, determine the origin of a result.
		std::vector<size_t> expanded{}, entries{};
		// Those typed in other modes than its own (read_entry_now).
		std::map<size_t, history_entry> read_anew{};
		std::vector<annotated_text> annotations{};
		std::string type_option{};
		// Before an omitted start every assignment works, so failure
		// to solve the rest cannot rule out a solution of the entry.
		bool start_left_out = false;
		tref for_solver(tref value) {
			const tref read = without_starts<node>(value);
			if (read != value) start_left_out = true;
			return read;
		}
		// What a result came from, including the entries it names.
		htrefs texts{};
		// Restore a refused definition's tuple formals (def_rr_cmd).
		decltype(io_context<node>::adt_formals) formals{};
	};
	command_input* current_ = nullptr;
	// Set by on_repl_key (Ctrl-C) to abort the current run on the next
	// resume, instead of treating the (empty) submit as a stream value.
	bool run_abort_ = false;
};

} //idni::tau_lang namespace

#include "repl_evaluator.tmpl.h"

#endif //__IDNI__TAU__REPL_EVALUATOR_H__
