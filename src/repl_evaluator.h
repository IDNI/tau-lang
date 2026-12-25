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
	using history = htref;
	using history_ref = std::optional<std::pair<history, size_t>>;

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
		/// The value given before for the read @p name at @p step, taken out.
		std::optional<std::string> take_given(const std::string& name,
			size_t step)
		{
			auto given = named.take(name, step);
			if (given || kept.empty()) return given;
			given = std::move(kept.front());
			kept.pop_front();
			return given;
		}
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
	/// @brief Print the help of the command whose symbol is the
	/// nonterminal @p nt (`help_sym` prints the overview).
	void help(size_t nt) const;

	// history of previous results
	/// @brief Print the history entry @p command names (`%n` or `%-n`); a
	/// location that does not exist is an error.
	void history_print_cmd(const tt& command);
	/// @brief Store the expression of @p command in the history.
	void history_store_cmd(const tt& command);
	/// @brief List all history entries, with absolute and relative index.
	void history_list_cmd();

	// options
	/// @brief Execute the `get` command @p n: print the option it names, or
	/// every session option, sorted by name, when it names none.
	void get_cmd(const tt& n);
	/// @brief Execute the `set` command @p n: write the value text through
	/// the option's codec and hook, then print the option's new value. An
	/// option only the command line reads is an error.
	void set_cmd(const tt& n);
	/// @brief Execute the `enable`/`disable`/`toggle` command @p n with
	/// @p update_fn, then print the option's new value. An option that is
	/// no flag, or that only the command line reads, is an error.
	void update_bool_opt_cmd(const tt& n,
		const std::function<bool(bool&)>& update_fn);
	/// @brief Print an error when @p name is an option only the command
	/// line reads (an option of the executable alone, which
	/// `is_session_option` rejects): a session cannot change it.
	/// @return True when the option was refused.
	bool refuse_command_line_option(const std::string& name);
	/// @brief Print @p rep, the refusal of the option @p name or of a value
	/// for it, and what to write instead: the names like it, or what the
	/// option takes and what it is.
	void refuse_option(const report& rep, const std::string& name);
	/// @brief Print `<name>: <value>` for the option @p name.
	/// @return False, with the error printed, when no option has the name.
	bool print_option(const std::string& name);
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
	/// @brief While the early-time warnings are on (early_time.h), print
	/// the warning about the first read of the command being evaluated that
	/// the early-time rule makes false, on its tree as written; a history
	/// reference is read as the formula it holds.
	void early_time_warn_cmd() const;

	// Tau API
	// The commands below that return a tref return the result to store in
	// the history, or nullptr when there is none (an error was printed, or
	// the argument was rejected).
	/// @brief Normalize the formula or term in @p n.
	tref normalize_cmd(const tt& n);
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
	/// @brief Print a subset-minimal set of the top-level conjuncts of the
	/// specification in @p n that is already unrealizable.
	void unrealizable_core_cmd(const tt& n);
	/// @brief Explain why the specification in @p n is unrealizable: its
	/// core, then the environment's counter-strategy for the core.
	void explain_cmd(const tt& n);
	/// @brief Eliminate the non-temporal quantifiers of the formula in @p n.
	tref qelim_cmd(const tt& n);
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
	/// @brief Reads the history references in @p value, a value given before
	/// @p asked asked for it, as those of an answer.
	void read_history_refs(const pending_request& asked, std::string& value);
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
	/// @brief Solve the formula in @p n (general, minimum or maximum mode)
	/// and print the solution, or "no solution".
	void solve_cmd(const tt& n);
	/// @brief Compute and print the LGRS solution of the equation in @p n,
	/// or "no solution".
	void lgrs_cmd(const tt& n);
	/// @brief The argument of the `solve` or `lgrs` command @p n: its last
	/// child, after the options.
	/// For `solve` with its free functions read as such, also those of a history
	/// entry and of the definitions it calls (read_free_functions).
	/// @param as_written The argument as written (get_spec_as_written), not
	/// folded, so that `lgrs x = x` keeps its variable.
	/// @return The argument as applied, or nullptr after an error.
	tref solver_cmd_arg(const tt& n, bool as_written = false) const;
	/// @brief Report that @p value, the argument of the `solve` or `lgrs`
	/// command @p n (named @p cmd), is a term where a formula is needed,
	/// naming the argument as parsed.
	/// @return Whether @p value is a term, and so was reported.
	bool reject_term_argument(const tt& n, tref value,
		std::string_view cmd) const;
	/// @brief Print the solution @p res of @p value, "no solution" when
	/// unsat is its only error, or the error.
	void print_solver_result(result<subtree_map<node, tref>>& res,
		tref value);
	/// @brief Report that the type option of `solve` contradicts the type
	/// of @p typed, a variable or constant of its formula, naming the
	/// annotation as the user wrote it and where.
	void report_contradicted_type(tref typed);
	// normal forms
	/// @brief Convert the formula, term or history entry @p arg with the
	/// normal form @p convert of the api.
	/// @return The converted expression, or nullptr after an error.
	template <typename F>
	tref nf_cmd(tref arg, F&& convert);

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

	/// @brief Parse @p src as a REPL command line, with the session's ADT
	/// types, and infer its BA types. A parse error is printed here and sets
	/// `error`.
	/// @param lengths When given, receives the length of the text of each
	/// command of the line, in order.
	/// @return The command line tree; a null value when @p src ends before
	/// the command does (more input is needed); an error on a parse
	/// failure.
	result<tref> make_cli(const std::string& src,
		std::vector<size_t>* lengths = nullptr);

	/// @brief Parse, then run, the commands of @p src (the part of eval()
	/// after a `run` answer is ruled out). The time reading @p src took,
	/// read_before_ and its parse here, counts in the time limits of its
	/// commands, each its share (reading_share).
	/// @param line The line as the user typed it.
	/// @param at Where @p src begins in @p line; none when @p src is a
	/// rewritten text (its history references replaced).
	/// @return eval()'s code: 0, 1 to quit, 2 when more input is needed.
	int run_commands(const std::string& src, const std::string& line,
		std::optional<size_t> at);

	/// @brief The question of @p src when it is `realizable U after H` or
	/// `unrealizable U after H`.
	std::optional<after_question> question_after_steps(const std::string& src);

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
	/// @brief The stream types, directions and global type scope now,
	/// for forget_inferred_stream_types after a command line.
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
	/// @brief The names add_stream_names gives for the stored definition
	/// @p d, found once per tree (stream_names_memo_): each line asks them
	/// for every definition in force.
	const std::vector<std::string>& stored_stream_names(const htref& d);
	/// The names of each stored definition's tree, with a handle that
	/// keeps the tree, so its address names no other tree while it is
	/// here. Emptied when it holds many more trees than the definitions
	/// in force.
	std::unordered_map<tref, std::pair<htref, std::vector<std::string>>>
		stream_names_memo_;

	/// @brief @p src with each history reference that stands as a whole
	/// formula inside a command (`(%1) && T`) checked: it names an entry,
	/// usable in the session's mode (history_usable). An entry that holds
	/// a node marked exact, also inside its tau constants
	/// (off_history_exact), any entry under `overflow off`, and in a
	/// command line any formula, stays a reference, which make_cli splices
	/// as a tree; any other is replaced by its text, in parentheses, read
	/// and typed with the rest of the command. Either way the reference
	/// stands for the formula as it was typed (history_as_typed).
	/// Over infinite traces an entry H_relative marks is refused in a
	/// decision or a run, unless the line holds a semantic operator or a
	/// call, which are checked once it is read, in a
	/// definition, and in a value
	/// a run reads. Nullopt,
	/// with the reason printed, when one cannot be used. @p start is what
	/// @p src is read as: a command line, or (tau::spec) a tau value a run
	/// reads from the console, which make_cli never reads, so there an
	/// exact entry or any entry under `overflow off` is refused instead.
	/// @p text with its names marked for the parse (declared_names.h): the
	/// streams and the definitions of the session, those it states, and those
	/// of the line it stands in.
	std::string names_marked(const std::string& text) const;
	std::optional<std::string> expand_formula_history_refs(
		const std::string& src, size_t start = tau::cli);

	/// The source spans, offset by @p offset, of the history references
	/// standing as a formula inside the text of a tau constant of the
	/// parse tree @p n of @p src (`{ %1 }:tau`), also in constants nested
	/// in it. The constant's text is parsed apart from the line, so the
	/// line's tree holds these references only as text.
	void collect_constant_history_refs(tref n, const std::string& src,
		size_t offset, std::vector<std::array<size_t, 2>>& out);

	/// @brief Whether the history entry at 0-based position @p pos, named
	/// @p ref, may be used in the session's mode: under `overflow off`, not
	/// when it, or the formula it stands for as typed (history_as_typed),
	/// holds arithmetic typed under `overflow on` that can wrap. Prints
	/// why not.
	bool history_usable(size_t pos, const std::string& ref) const;

	/// @brief Whether the command @p cmd (a cli_command), with each history
	/// entry it takes as an argument standing alone (`sat %1`) written in
	/// place of its reference, is refused by the time check
	/// (check_spec_time_written_out) or the scoping check
	/// (missing_temp_quants) as that command typed now would be: its calls
	/// written out by the definitions in force now, not by those in force
	/// when the entry was stored. Prints the refusal. An entry is stored
	/// as written, its time open (stored_fragments_under_always): a command
	/// that decides or runs an entry without a call refuses a time t
	/// outside every temporal operator of it (check_spec_time), and warns
	/// about a part of it read at step 0 only, as for the formula typed in
	/// its place. The command runs an entry as stored, scoped by the definitions in
	/// force then: an entry with a call that those in force now would
	/// scope otherwise is refused, so the check reads the entries as they
	/// run.
	/// An entry inside a formula is checked when the line is read, where
	/// make_cli splices it; a missing or unusable entry is left to the
	/// command, which reports it.
	bool history_arg_unscoped(tref cmd) const;

	/// @brief Report that the history reference @p ref names no entry.
	void out_history_missing(const std::string& ref) const;

	/// @brief Set the charvar option and the library's to @p value.
	/// @return @p value.
	bool update_charvar(bool value);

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
	/// @return The entry and its 0-based position, or nullopt (with an
	/// error printed) when it does not exist.
	history_ref history_retrieve(const tt& n, bool silent = false) const;
	/// @brief The history entry @p n references as a command reads it under
	/// the trace semantics in force. Over finite traces an entry stored
	/// under `ltl-semantics infinite` (H_infinite) is the formula as it was
	/// typed (H_before_shift), read again: the entry itself has its reads
	/// ahead moved back and has lost its stars, which finite traces tell
	/// apart. Such an entry that was derived from a formula that reads at
	/// another step (H_relative) is refused. A solver, for which a read is a
	/// value (reads_as_written), gets no constraint of a read
	/// (where_all_reads_exist). An entry typed alone keeps a quantifier whose
	/// value a stream keeps as written; every command but those that keep it
	/// too (quantified_values_as_written) gets the stream in its place.
	/// @param silent Do not print why there is none.
	history_ref history_read_now(const tt& n, bool silent = false) const;
	/// @brief Whether the entry at 0-based position @p pos was stored while
	/// decisions read infinite traces (H_infinite).
	bool history_infinite(size_t pos) const;
	/// @brief Whether a command over finite traces refuses the entry at
	/// 0-based position @p pos (history_read_now): one with H_relative, or
	/// an order of floating-point values of another step that a command gave
	/// back written over their bits (guard_reads_outside_trace).
	bool refused_over_finite(size_t pos) const;
	/// @brief Append @p value to the history unless the last entry is the
	/// same, also as typed (history_as_typed) and in H_relative (always
	/// when @p new_position, as `select` asks), and print the last entry
	/// when `print_history_store` is on.
	/// @param before_shift The formula @p value stands for as typed, before
	/// its forward references were shifted (H_before_shift), or nullptr.
	/// @param relative A decision or a run over infinite traces refuses
	/// the entry (H_relative).
	void history_store(tref value, bool new_position = false,
		tref before_shift = nullptr, bool relative = false);
	/// @brief Whether @p fm, or a definition it calls, holds a relative
	/// step other than t: a read ahead [t+k] or a read back [t-k], also in
	/// the offsets of a call.
	bool reads_relative(tref fm) const;
	/// @brief The 0-based positions of the history entries that @p fm
	/// names as history references.
	std::vector<size_t> named_entries(tref fm) const;
	/// @brief Whether a decision or a run over infinite traces refuses the
	/// history entry at 0-based position @p pos (H_relative).
	bool history_relative(size_t pos) const;
	/// @brief Whether a decision or a run over infinite traces refuses the
	/// result @p result of the command @p command (H_relative): the
	/// result, the command as typed, or an entry it names, as stored or
	/// as typed, holds a relative step other than t (reads_relative), or
	/// that entry is refused itself. The verdict, T or F, that sat,
	/// unsat, valid, realizable or unrealizable stored is never refused.
	bool derived_relative(const tt& command, tref result) const;
	/// @brief Print the refusal of the history entry @p ref (H_relative)
	/// over the traces in force.
	void refuse_relative_entry(const std::string& ref) const;
	/// @brief Print the history entry @p mem at 0-based position @p id of
	/// @p size entries, as `%id+1`, and also its relative index when
	/// @p print_relative_index.
	void print_history(const htref& mem, const size_t id,
		const size_t size, bool print_relative_index = true) const;
	/// @brief The 0-based index of the history location @p n (`%n`,
	/// 1-based, or `%-n`, counted back from the last) in a history of
	/// @p size entries.
	/// @param silent Do not print why the location does not exist.
	/// @return The index, or `std::nullopt` when it is out of range.
	std::optional<size_t> get_history_index(const tt& n, const size_t size,
						bool silent = false) const;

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
	/// @param gate Refuse a relation or stream that reject_unsupported_spec
	/// refuses.
	/// @return False when @p gate refused one, with the error printed.
	bool add_session_defs(tau_spec<node>& spec, tref main, bool gate) const;
	/// @brief @p arg with the session's stored ADT types, recurrence
	/// relations and streams added and the relations applied; unless
	/// @p as_written, the relations are also added to the global
	/// definitions.
	/// @param as_written As in tau_spec::keep_as_written.
	/// @param failure When given, receives the report of a failure, which
	/// is then not printed.
	/// @param run The formula is the one a run takes, started at step 0
	/// (nso_rr_apply_to_run).
	/// @return The applied formula or term, or nullptr (with the report
	/// printed, or in @p failure) when the spec does not build.
	tref get_applied(tref arg, bool as_written = false,
		report* failure = nullptr, bool run = false) const;
	/// @brief The argument @p n, or the history entry it names, applied by
	/// get_applied() and, when @p shift and not @p as_written, shifted by
	/// shift_now().
	/// @param failure As in get_applied().
	/// @param run As in get_applied().
	/// @return Its node type (the grammar nonterminal, e.g. wff or bf) and
	/// the applied tree, or nullopt on failure.
	std::optional<std::pair<size_t, tref>> get_type_and_arg(
		const tt& n, bool as_written = false, bool shift = true,
		report* failure = nullptr, bool run = false) const;
	/// @brief @p n when it is a @p nt node, or the history entry it names
	/// when that is one.
	/// @param suppress_error Do not print "wrong type", nor that the history
	/// entry @p n names does not exist.
	/// @return The tree, or nullptr when the type does not match or the
	/// entry does not exist.
	tref get_(typename node::type nt, tref n, bool suppress_error = false)
									const;
	/// @brief get_() for a term (bf).
	tref get_bf(tref n, bool suppress_error = false) const;
	/// @brief get_() for a formula (wff), printing a wrong type.
	tref get_wff(tref n) const;
	/// @brief The applied tree of get_type_and_arg(), or nullptr.
	/// @param run As in get_applied().
	tref get_any(tref arg, bool run = false) const;
	/// @brief get_any() for the commands that decide or run a
	/// specification: every literal as written, so that each clause keeps
	/// its warm-up (pin_written_warm_ups).
	/// @param start_at_zero The command decides or runs the specification
	/// (sat, unsat, valid, realizable, unrealizable, unrealizable_core,
	/// explain, run, and ltl, which prints realizable's verdict): a
	/// history entry or a call it takes is the formula it
	/// stands for, and over infinite traces every statement of it starts
	/// at step 0 (start_at_step_zero), as a formula written there does.
	/// @param run The command is `run`, over infinite traces (get_applied()).
	tref get_spec_as_written(tref arg, bool start_at_zero = false,
		bool run = false) const;
	/// @brief The history entry @p arg, a formula, with every statement
	/// started at step 0 when a command that decides it over infinite
	/// traces takes it (get_spec_as_written): the formula it was read from
	/// (H_before_shift) rewritten, or the entry itself, when nothing
	/// changes.
	/// @return @p arg, the formula that replaces it, or nullptr when the
	/// rule refuses the formula, or the entry is refused there
	/// (H_relative), with the error printed.
	tref history_started_at_zero(tref arg) const;
	/// @brief The history entry at 0-based position @p pos as it was typed:
	/// for an entry stored from a formula typed alone, that formula before
	/// its forward references were shifted (H_before_shift); the entry
	/// itself otherwise. A reference inside a larger formula stands for
	/// it, so that the shift, and the start at step 0 of a decision over
	/// infinite traces, read it once, as they read the formula written in
	/// its place: the entry has its reads ahead moved back already, which
	/// the start at step 0 would read as reads before step 0. A command's
	/// result is used as it is stored only when the start at step 0 reads
	/// it as the engine does (H_relative).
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
	/// @brief @p typed, a command kept as typed before its reads were
	/// shifted, read over finite traces.
	/// @return The tree read, or nullptr with the report printed.
	tref read_over_finite(tref typed) const;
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

	/// @brief Print @p res's diagnostics report to the error stream, if
	/// benchmarking is on.
	template <typename T>
	void print_benchmarks(const result<T>& res) const;
	/// @brief Print @p rep to the error stream, if benchmarking is on.
	void print_benchmarks(const report& rep) const;
	/// @brief Print the warnings of @p rep, a command that succeeded, that no
	/// print wrote yet: with the benchmarks on, their tree has them already where
	/// the command prints it (print_benchmarks).
	void print_warnings(const report& rep) const;

	/// @brief Structural equality of @p a and @p b ignoring type
	/// annotations and resolved BA type ids.
	bool equal_modulo_types(tref a, tref b) const;

	/// The history, oldest first.
	std::vector<history> H;
	/// For each history entry, the texts it came from as the user wrote
	/// them: the command that stored it, and the texts of the entries that
	/// command referred to. A stored result is folded and normalized, in an
	/// order that follows the session; a `run` of a history reference
	/// chooses the values of its uninterpreted constants from these texts
	/// and checks their `{ }` blocks (constant_choice_texts).
	std::vector<htrefs> H_texts;
	/// For each history entry stored from a formula typed alone, that
	/// formula typed and scoped, before its forward references were
	/// shifted and its operators written over the types the engines read
	/// (get_options::before_shift); empty for any other entry. A
	/// decision over infinite traces starts every statement of it at step
	/// 0 (history_started_at_zero): the entry itself has the reads ahead
	/// already moved back.
	std::vector<htref> H_before_shift;
	/// For each history entry, whether a decision or a run over infinite
	/// traces refuses it, alone, inside a formula, in a definition or in a
	/// value a run reads:
	/// a command's result that holds, or was derived from a formula or an
	/// entry that holds, a relative step other than t (derived_relative);
	/// a formula typed alone that names such an entry, or that is kept
	/// without its formula as typed and holds such a step. The start at
	/// step 0 would read the reads ahead the shift moved back in it again,
	/// and the formula as typed is not kept.
	std::vector<bool> H_relative;
	/// For each history entry, whether it was stored while decisions read
	/// infinite traces.
	std::vector<bool> H_infinite;
	/// The texts of the command being evaluated: the command as written,
	/// then the texts of the history entries it refers to.
	htrefs command_texts_;
	/// The history entries the command being evaluated names inside a
	/// formula (expand_formula_history_refs), by position. Cleared for
	/// each command and after a run's input is expanded (eval).
	std::vector<size_t> expanded_history_refs_;
	/// The mode eval planned for the run of commands being typed (make_cli
	/// types it as a whole in that mode); none outside such a run.
	std::optional<bool> run_mode_;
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
	};
	/// What the user typed for each of rr_defs, the text empty where it is
	/// not known.
	std::vector<typed_definition> rr_texts_;
	/// Each of rr_defs as typed, before its reads were shifted: read over
	/// infinite traces it loses its stars, which finite traces tell apart.
	htrefs rr_defs_typed;
	/// The position in rr_defs of each stored head, by its
	/// definition_head_hash: a new definition compares only with heads of
	/// its own hash instead of rehashing every stored one. Kept wherever
	/// rr_defs changes (cleared with it, a new head appended; a replaced
	/// head keeps its hash and its position).
	std::unordered_multimap<size_t, size_t> rr_def_index;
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
	/// The time eval() took to read the text it hands run_commands next,
	/// before run_commands parses it: run_commands takes it, and it counts
	/// in the time limits of the commands of that text (reading_share).
	std::chrono::steady_clock::duration read_before_{};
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
	/// The stream types, directions and global type scope before a line
	/// that eval() runs command by command, while it runs them: what type
	/// inference finds for a stream lasts for the commands of the line and
	/// ends with the line (forget_inferred_stream_types), so run_commands
	/// saves and forgets none of its own then.
	std::optional<stream_types_before> line_stream_types_;
	/// The type other than the default an earlier line had for a stream, and
	/// the streams note_streams_read_as_default has warned of.
	std::map<std::string, size_t> earlier_stream_types_;
	std::set<std::string> told_stream_types_;
	// Set by eval_whole for a source with no console values (`tau -e`):
	// no later line answers a run that waits for one, so run_commands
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
	/// The command line as written (before forward references are
	/// shifted), from the last make_cli(); and the command of it that
	/// eval_cmd() is evaluating.
	htref cli_as_written_;
	tref cmd_as_written_ = nullptr;
	/// The source text of each command of the line make_cli() read last,
	/// and of the command eval_cmd() is evaluating: what the user typed,
	/// where the stored tree only has what it was read as.
	std::vector<std::string> cli_texts_;
	std::string cmd_text_;
	/// The line given last as an input value of a run.
	std::string answer_;
	/// The question run_commands() is evaluating, when it is one about a
	/// program that starts after given steps.
	std::optional<after_question> after_;
	/// Where each command of the line make_cli() read last begins in it;
	/// and the line as typed of the command eval_cmd() is evaluating, with
	/// where that command begins in it (none when unknown), to name a
	/// place of the line in a message.
	std::vector<size_t> cli_begins_;
	const std::string* cmd_line_ = nullptr;
	std::optional<size_t> cmd_begin_;
	/// The tuple formals recorded by the definitions read before the last
	/// make_cli(); a definition the REPL refuses after reading it puts its
	/// symbol's records back (def_rr_cmd).
	decltype(io_context<node>::adt_formals) adt_formals_before_;
	/// The command line typed and scoped, before its forward references
	/// were shifted, from the last make_cli(); and the command of it that
	/// eval_cmd() is evaluating (H_before_shift).
	htref cli_before_shift_;
	tref cmd_before_shift_ = nullptr;
	// Set by on_repl_key (Ctrl-C) to abort the current run on the next
	// resume, instead of treating the (empty) submit as a stream value.
	bool run_abort_ = false;
};

} //idni::tau_lang namespace

#include "repl_evaluator.tmpl.h"

#endif //__IDNI__TAU__REPL_EVALUATOR_H__
