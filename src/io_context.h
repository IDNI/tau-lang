// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

/**
 * @file io_context.h
 * @brief I/O stream abstractions and context for Tau execution.
 *
 * Defines the abstract base classes for serialized input/output streams
 * (`serialized_constant_input_stream`, `serialized_constant_output_stream`),
 * concrete implementations (console, file, vector), and `io_context<node>`
 * which bundles stream mappings for the interpreter.
 */

#ifndef __IDNI__TAU__IO_CONTEXT_H__
#define __IDNI__TAU__IO_CONTEXT_H__

#include <array>
#include <cctype>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "tau_tree.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "io_context"

namespace idni::tau_lang {

/**
 * @brief True for a hidden stream of a program-set expression: the
 * prediction outputs `w_ps<n>_d_<input>` and the selector outputs
 * `w_ps<n>_b` and the membership outputs `w_ps<n>_m` that
 * compile_program_set adds (program_set.h), solved by the system and never
 * written, and the fresh inputs `w_ps_u<j>` of the universe of programs
 * (program_set_compiled::universe_inputs), never named by a user (the parse
 * refuses a text that declares one or reads one in the body of a constant,
 * engine_streams.h; `run` and the verdicts refuse a specification that reads
 * one). A lag on such a stream is no lookback (body_max_lookback): an output
 * was chosen before the step it is read at.
 * @param name Stream name.
 * @return `true` iff @p name is a program-set stream.
 */
inline bool is_program_set_stream(const std::string& name) {
	return name.size() > 4 && name.starts_with("w_ps");
}

/**
 * @brief Abstract base class for serialized constant input streams.
 *
 * Consumers read values one at a time via `get()`. An optional time-point
 * overload allows streams that vary by step number.
 */
struct serialized_constant_input_stream {
	virtual ~serialized_constant_input_stream() = default;
	/** @brief Produce a fresh copy of this stream, for a rebuilt
	 *  interpreter (whether it rewinds depends on the stream). */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() = 0;
	/**
	 * @brief Read the next value.
	 * @return The value; an empty string when there is no more input (or no
	 * value yet), which the interpreter takes as the quiet end of the run;
	 * `std::nullopt` on a read failure, which it reports as an error.
	 */
	virtual std::optional<std::string> get() = 0;
	/**
	 * @brief Read the value for @p time_point (default: delegates to `get()`).
	 * @param time_point Simulation step number.
	 * @return As `get()`.
	 */
	virtual std::optional<std::string> get(size_t /*time_point*/) {
		// DBG(LOG_TRACE << "serialized_constant_input_stream::get(time_point: " << time_point << ")";)
		return this->get();
	}
	/**
	 * @brief The value last read for @p time_point was refused (it does not
	 * parse, or the step cannot take it): a step entered again for
	 * @p time_point reads the next value, a correction, not this one. A
	 * stream that hands out each value once has nothing to do.
	 * @param time_point Simulation step number.
	 */
	virtual void reject(size_t /*time_point*/) {}
	/// Whether its values are typed: one that is refused can be asked for again,
	/// and a step reads the streams whose values are not before it asks.
	virtual bool asks_again() const { return false; }
	/// Only a bare answer at a prompt can still be a command.
	virtual bool bare_answer() const { return false; }
};

/**
 * @brief Abstract base class for serialized constant output streams.
 *
 * Consumers write values one at a time via `put()`. An optional time-point
 * overload allows streams that vary by step number.
 */
struct serialized_constant_output_stream {
	virtual ~serialized_constant_output_stream() = default;
	/** @brief Produce a fresh copy of this stream, for a rebuilt
	 *  interpreter (whether it starts empty depends on the stream). */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild() = 0;
	/**
	 * @brief Write @p value to the stream.
	 * @return `true` on success.
	 */
	virtual bool put(const std::string& value) = 0;
	/// Whether a value may carry the terminal codes of syntax highlighting.
	/// A file holds values that read back as an input.
	virtual bool shows_highlighting() const { return false; }
	/**
	 * @brief Write @p value for @p time_point (default: delegates to `put(value)`).
	 * @param value Value to write.
	 * @param time_point Simulation step number.
	 * @return `true` on success.
	 */
	virtual bool put(const std::string& value, size_t /*time_point*/) {
		// DBG(LOG_TRACE << "serialized_constant_output_stream::put(value: " << value << ", time_point: " << time_point << ")";)
		return this->put(value);
	}
	/**
	 * @brief Hold a file whose opening was postponed (file_output_stream,
	 * built for a planned update) open without emptying it. An update
	 * holds every new output this way before it changes anything, empties
	 * them with commit_deferred() once all are held, and releases them
	 * with abandon_deferred() when one cannot be opened.
	 * @return false when the file cannot be opened; true, with nothing
	 * done, for every other stream and for a stream already open.
	 */
	virtual bool prepare_deferred() { return true; }
	/** @brief Empty a file held by prepare_deferred(); the stream is then
	 *  open as usual.
	 *  @return false when the file could not be emptied and stays
	 *  closed; true for every other stream. */
	virtual bool commit_deferred() { return true; }
	/** @brief Release a file held by prepare_deferred(), removing it if
	 *  holding it created it; the stream stays deferred. */
	virtual void abandon_deferred() {}
};

/** @brief Map from IO variable tree nodes to their input stream instances. */
template <NodeType node>
using input_streams = subtree_map<node,
	std::shared_ptr<serialized_constant_input_stream>>;
/** @brief Map from IO variable tree nodes to their output stream instances. */
template <NodeType node>
using output_streams = subtree_map<node,
	std::shared_ptr<serialized_constant_output_stream>>;
/** @brief Map from IO variable name strings to input stream instances. */
using input_streams_remap  = std::map<std::string,
	std::shared_ptr<serialized_constant_input_stream>>;
/** @brief Map from IO variable name strings to output stream instances. */
using output_streams_remap = std::map<std::string,
	std::shared_ptr<serialized_constant_output_stream>>;

/**
 * @brief Input stream that reads from stdin without a prompt.
 */
struct console_input_stream : public serialized_constant_input_stream {
	virtual ~console_input_stream() = default;
	virtual bool asks_again() const override { return true; }
	bool bare_answer() const override { return true; }
	/** @brief Rebuild by returning a new `console_input_stream`. */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() override;
	/** @brief The oldest value that was kept (console_named_lines::values),
	 *  else one line from stdin; "" at end of input, nullopt (with a pending
	 *  report) when the read itself failed. */
	virtual std::optional<std::string> get() override;
};

/**
 * @brief Output stream that writes to stdout without a prompt.
 */
struct console_output_stream : public serialized_constant_output_stream {
	virtual ~console_output_stream() = default;
	/** @brief Rebuild by returning a new `console_output_stream`. */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild() override;
	/** @brief Write @p value and a newline to stdout; false when stdout failed. */
	virtual bool put(const std::string& value) override;
	virtual bool shows_highlighting() const override { return true; }
};

/**
 * @brief Output stream that keeps nothing: for an output of a run whose host
 * takes the values from the result of each step (api::set_console).
 */
struct silent_output_stream : public serialized_constant_output_stream {
	virtual ~silent_output_stream() = default;
	/** @brief Rebuild by returning a new `silent_output_stream`. */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild()
		override { return std::make_shared<silent_output_stream>(); }
	/** @brief Take the value, and nothing more. */
	virtual bool put(const std::string&) override { return true; }
};

/// A line that names the input it is for, as a run prints it: `i2[0] := 3`,
/// also with the type, `i2[0] : bv[3] := 3`.
struct named_input_line {
	std::string stream;  ///< The name of the input stream.
	size_t step = 0;     ///< The step the value is for.
	std::string value;   ///< The text after `:=`.
};

/// @p line as a named_input_line; nullopt when it is not written as one.
inline std::optional<named_input_line> read_named_input_line(const std::string& line);

/**
 * @brief The values a run was given by name before it asked for them.
 *
 * A step asks only for the inputs that something reads there, so a script
 * that gives one bare line for each input and step is a line off after a step
 * that reads fewer. A line that names its stream and step is the value of that
 * read alone, whatever is asked for when it comes: it waits here until the run
 * asks, and is never used when nothing reads it.
 */
struct named_input_lines {
	/// The value given for @p stream at @p step, taken out; nullopt when none
	/// was given.
	std::optional<std::string> take(const std::string& stream, size_t step);
	/// Keeps @p line until its read asks for it; the last one given counts.
	void keep(named_input_line line);
	/// The lines that no read has taken yet and that one from step @p step on
	/// can still take, as they are typed.
	std::vector<std::string> left_from(size_t step) const;
	/// Forgets every line.
	void clear() { waiting_.clear(); }
private:
	std::map<std::pair<std::string, size_t>, std::string> waiting_;
};

/// The lines given by name on the standard input, for the runs that read it
/// themselves (console_prompt_input_stream, interpreter::run_loop), and the
/// names of the streams that do: a line that names none of them is no such
/// line but a value.
struct console_named_lines : named_input_lines {
	std::set<std::string> streams;
	/// Values without a name that came where the run asked for none, at the
	/// question whether to go on after a step without input: the next reads take
	/// them, the oldest first (console_input_stream::get).
	std::deque<std::string> values;
	/// @p line as the value of one of `streams`; nullopt for any other.
	std::optional<named_input_line> read(const std::string& line) const;
	/// Forgets every line.
	void clear() { named_input_lines::clear(); values.clear(); }
};
inline console_named_lines& stdin_named_lines();

/// What was typed for reads from step @p step on and waits for them, separated by
/// commas: the values of @p kept, the oldest first, and the lines of @p named. Empty
/// when nothing waits. A run whose input ended goes on while something does.
inline std::string values_that_wait(const std::deque<std::string>& kept,
	const named_input_lines& named, size_t step);

/// Whether @p line, typed where a run asks for something, is the answer that ends
/// it: `q` or `quit`, with blanks around it and the period that ends a command.
inline bool is_quit_answer(std::string_view line);

/**
 * @brief Input stream that prompts the user before reading from stdin.
 */
struct console_prompt_input_stream : public console_input_stream {
	/** @brief Construct with variable @p name used as the prompt label,
	 *  padded to @p label_width (the label column the streams built
	 *  together share; 0 for no padding). */
	console_prompt_input_stream(const std::string& name,
		size_t label_width = 0);
	virtual ~console_prompt_input_stream() = default;
	bool bare_answer() const override { return !by_name; }
	/** @brief Rebuild by returning a new `console_prompt_input_stream`. */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() override;
	using console_input_stream::get;
	/** @brief Print `name[time_point] := `, then read a line; an empty read
	 *  also ends the prompt line, and a line that no terminal shows is
	 *  printed after the prompt. A line that names another read is kept for
	 *  it and the next one is read (named_input_lines). */
	virtual std::optional<std::string> get(size_t time_point) override;
	/** @brief The value of @p time_point was refused: it is asked for again. */
	virtual void reject(size_t time_point) override;
private:
	std::string name;
	size_t label_width;
	bool by_name = false;
	/// The value last read and its step: a step entered again, as after
	/// another stream's value was refused, does not ask for it again.
	std::optional<std::pair<size_t, std::string>> delivered;
};

/** @brief Non-blocking input stream for the REPL's interactive `run`: holds
 * one `set()` value. `get()` returns it, or (when none is set) marks itself
 * `awaiting()` and returns "" so the step stops cleanly; the REPL then finds
 * the awaiting stream and prompts for a value (no exceptions, for WASM). The
 * prompt label and type handling are the REPL's concern, not the stream's. */
struct repl_pending_input_stream : public serialized_constant_input_stream {
	/// An empty stream with no value set.
	repl_pending_input_stream() = default;
	virtual ~repl_pending_input_stream() = default;
	virtual bool asks_again() const override { return true; }
	/** @brief Rebuild by returning a new `repl_pending_input_stream`. */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() override;
	/** @brief Same as `get(0)`. */
	virtual std::optional<std::string> get() override;
	/** @brief Return the set value (consuming it), the value already handed
	 *  out for this same @p time_point, or "" after flagging `awaiting()`. */
	virtual std::optional<std::string> get(size_t time_point) override;
	/** @brief Set the value the REPL just read from the user. */
	void set(const std::string& value);
	/** @brief True when the last `get()` had no value and wants one. */
	bool awaiting() const { return awaiting_; }
	/** @brief Time point of the awaited value (valid when `awaiting()`). */
	size_t awaiting_time_point() const { return awaiting_time_point_; }
private:
	std::optional<std::string> pending_value;
	// Value already handed out for `delivered_time_point_`, kept so that a
	// step re-entered for another stream's value reads the same input again.
	std::optional<std::string> delivered_value;
	size_t delivered_time_point_ = 0;
	bool awaiting_ = false;
	size_t awaiting_time_point_ = 0;
};

/**
 * @brief Output stream that labels each write with the variable name.
 */
struct console_prompt_output_stream : public console_output_stream {
	/** @brief Construct with variable @p name used as the output label,
	 *  padded to @p label_width (the label column the streams built
	 *  together share; 0 for no padding). */
	console_prompt_output_stream(const std::string& name,
		size_t label_width = 0);
	virtual ~console_prompt_output_stream() = default;
	/** @brief Rebuild by returning a new `console_prompt_output_stream`. */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild() override;
	using console_output_stream::put;
	/** @brief Write `name[time_point] := value` and a newline. */
	virtual bool put(const std::string& value, size_t time_point) override;
private:
	std::string name;
	size_t label_width;
};

/**
 * @brief Input stream that reads values line-by-line from a file.
 */
struct file_input_stream : public serialized_constant_input_stream {
	/** @brief Open the file at @p filename for reading. */
	file_input_stream(const std::string& filename);
	/**
	 * @brief Open @p filename for reading, or return the failure.
	 *
	 * The constructor keeps a failed open on the stream, where `get()`
	 * reports a read failure; this factory reports it instead.
	 */
	static result<std::shared_ptr<file_input_stream>> make(
		const std::string& filename);
	virtual ~file_input_stream();
	/** @brief Rebuild by reopening the file from the beginning; a failed
	 *  reopen is not reported. */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() override;
	/** @brief Read the next line from the file, without a trailing "\r" and,
	 *  on the first row, without a leading UTF-8 byte order mark;
	 *  "" at end of file or at a blank row that only blank rows follow, the
	 *  quiet end of the run; `std::nullopt`, with a pending report, when the
	 *  file never opened, a read fails or a blank row comes before a value. */
	virtual std::optional<std::string> get() override;
	/** @brief Read the row of step @p time_point, as `get()`: the first row
	 *  is that of step 0, and a step that reads nothing leaves its row
	 *  unread, also before the first read. So files written side by side
	 *  stay side by side, whichever of them a step reads and whenever an
	 *  update brings one in. A step entered again for the same
	 *  @p time_point, as the REPL does after prompting for a console value,
	 *  reads the row it already read; an earlier step, as after `restore`,
	 *  reads the file again from its start, and is an error where the file
	 *  cannot be (a pipe). A blank row before a value is the row of its
	 *  step, with no value: an error, also when the step is asked for again.
	 *  The row behind it is that of the next step. */
	virtual std::optional<std::string> get(size_t time_point) override;
	/** @brief The path of the file this stream reads. */
	const std::string& path() const { return filename; }
protected:
	const std::string filename;
	std::ifstream file;
	/// Whether the next row is the first one of the file, which can start
	/// with a UTF-8 byte order mark.
	bool first_row = true;
	/// The value row found after a blank row, which `get()` reported as an
	/// error: it is the next row to read, not lost.
	std::optional<std::string> held_row;
	/// The blank rows between the last one read and `held_row`.
	size_t blank_rows = 0;
	/// The step the next row belongs to: the number of rows read so far.
	size_t next_row = 0;
	/// The row last read by `get(time_point)`, and its step.
	std::optional<std::string> delivered;
	size_t delivered_time_point = 0;
};

/**
 * @brief Output stream that appends values line-by-line to a file.
 *
 * `filename == "/dev/stdout"` (or `"/dev/stderr"`) is special-cased to write
 * through the process's own `std::cout`/`std::cerr` instead of opening a
 * private `std::ofstream` on the same path. Opening `/dev/stdout` normally
 * creates a SECOND, independent kernel file description on the SAME
 * underlying file `std::cout` already writes to (fd 1), with its own
 * separate offset; the default open mode (`ios::out`, i.e. `O_TRUNC`)
 * truncates that shared file out from under `std::cout`, and the two
 * descriptions' independently-tracked offsets then interleave incorrectly
 * once both are eventually flushed to a regular (seekable) file, producing
 * NUL-byte holes where one description's writes land past the other's
 * already-advanced offset. Routing through the SAME `std::cout`/`std::cerr`
 * object sidesteps this entirely (only one writer, one offset, one buffer)
 * without touching the truncate-on-open semantics ordinary named output
 * files still rely on (a fresh run should start with a fresh file).
 */
struct file_output_stream : public serialized_constant_output_stream {
	/**
	 * @brief Open the file at @p filename for writing, which empties it.
	 *
	 * With @p deferred the file is not opened here but by
	 * `prepare_deferred()` and `commit_deferred()`, or the first `put()`,
	 * so a stream built for an update that is then rejected, or for a dry
	 * run (`interpreter::can_extend`), leaves the file as it was.
	 */
	file_output_stream(const std::string& filename, bool deferred = false);
	/**
	 * @brief Open @p filename for writing, or return the failure.
	 *
	 * The constructor keeps a failed open on the stream, where `put()`
	 * reports failure; this factory reports it instead. With @p deferred
	 * the check opens the file for appending, which changes no content, and
	 * removes a file it created; the stream opens the file later, as the
	 * constructor says. A dangling link is not opened by the check, which
	 * would create its target: the directory of the target must exist. A
	 * path that exists and is not a regular file (a pipe, a device) is
	 * opened at once: opening it empties nothing, and a second open would
	 * end the stream for its reader.
	 */
	static result<std::shared_ptr<file_output_stream>> make(
		const std::string& filename, bool deferred = false);
	virtual ~file_output_stream();
	/** @brief Rebuild by reopening (and so truncating) the file; a failed
	 *  reopen is not reported. */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild() override;
	/** @brief Write @p value followed by a newline to the file, opening a
	 *  deferred file first.
	 *  @return false when the file is not open or the write fails. */
	virtual bool put(const std::string& value) override;
	/** @brief Hold the file of a deferred stream open for appending,
	 *  which changes no content. */
	virtual bool prepare_deferred() override;
	/** @brief Empty the held file of a deferred stream through its path;
	 *  the held handle appends, so it then writes from the start. */
	virtual bool commit_deferred() override;
	/** @brief Close the held file, removing the file holding it created. */
	virtual void abandon_deferred() override;
	/** @brief The path of the file this stream writes. */
	const std::string& path() const { return filename; }
protected:
	/** @brief Hold and empty a deferred file at once (a first put() of a
	 *  stream no update held); a failed open stays on the stream, as in
	 *  the constructor. */
	void open_deferred();
	const std::string filename;
	std::ofstream file;
	/// Non-null (aliasing `std::cout`/`std::cerr`, never owned) when
	/// `filename` is `/dev/stdout`/`/dev/stderr`; `file` stays closed then.
	std::ostream* shared_stream = nullptr;
	/// The file is still to be opened (constructed with `deferred`).
	bool deferred = false;
	/// prepare_deferred() holds the file, which commit_deferred() empties.
	bool prepared = false;
	/// The file prepare_deferred() created (the target of a link), which
	/// abandon_deferred() removes; empty when it existed.
	std::string created_path;
};

/**
 * @brief Input stream backed by an in-memory vector of strings.
 *
 * Used for testing or when injecting values via the C++ API.
 */
struct vector_input_stream : public serialized_constant_input_stream {
	/** @brief Construct an empty stream. */
	vector_input_stream();
	/** @brief Construct pre-loaded with @p values. */
	vector_input_stream(const std::vector<std::string>& values);
	/**
	 * @brief Construct sharing ownership of @p values and @p current position.
	 * @param values Shared value store.
	 * @param current Shared read cursor.
	 */
	vector_input_stream(std::shared_ptr<std::vector<std::string>> values,
		std::shared_ptr<size_t> current);
	virtual ~vector_input_stream() = default;
	/** @brief Rebuild SHARING values and cursor -- the copy CONTINUES
	 * where this stream left off; it does not rewind. */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() override;
	/** @brief Return the next value, or "" when exhausted (never nullopt). */
	virtual std::optional<std::string> get() override;
	/** @brief Return the value of the step @p time_point, or "" where the list
	 *  has none yet. The list begins at the first step that is asked for; each
	 *  later step has its value, also one that did not read it. */
	virtual std::optional<std::string> get(size_t time_point) override;
	/** @brief The value @p time_point took was refused: the step entered
	 *  again reads the next value. */
	virtual void reject(size_t time_point) override;
	/** @brief Append @p value to the backing store, visible to every stream
	 *  sharing it. */
	virtual void put(const std::string& value);
protected:
	std::shared_ptr<std::vector<std::string>> values;
	std::shared_ptr<size_t> current;
	/// How far the cursor is ahead of the steps, taken when this stream is
	/// first asked for a step, and one more for each refused value.
	std::optional<int64_t> ahead;
};

/**
 * @brief Output stream that accumulates values in an in-memory vector.
 *
 * Used for testing or when capturing output via the C++ API.
 */
struct vector_output_stream : public serialized_constant_output_stream {
	/** @brief Construct with a fresh empty backing store. */
	vector_output_stream();
	/** @brief Construct sharing @p values as the backing store. */
	vector_output_stream(const std::shared_ptr<std::vector<std::string>>& values);
	virtual ~vector_output_stream() = default;
	/** @brief Rebuild SHARING the backing values (not empty) with a fresh
	 * read cursor at 0. */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild() override;
	/** @brief Append @p value to the backing store; always true. */
	virtual bool put(const std::string& value) override;
	/** @brief Return the next stored value, or `std::nullopt` when exhausted. */
	virtual std::optional<std::string> get();
	/** @brief Return a copy of all stored values. */
	std::vector<std::string> get_values() const;
	/** @brief Clear the backing store and reset the read cursor. */
	virtual void clear();
protected:
	std::shared_ptr<std::vector<std::string>> values;
	std::shared_ptr<size_t> current;
};

/**
 * @brief One flattened member of a tuple-typed io stream, as recorded by the
 * ADT flattener (`adt_flatten_rewrite_io_def`, src/adt/adt_flatten.tmpl.h).
 *
 * `io_var` is the CANONIZED handle of this member's own flattened io var --
 * i.e. `tree<node>::geth(build_canonized_io_var<node>(name))` where `name`
 * is the dotted member name (e.g. `"p.a"`). This is deliberately the same
 * shape `ctx.inputs`/`ctx.outputs` are keyed by (see `adt_stream_layout`'s
 * file comment below) and the same shape `canonize<node>` (ba_types_inference.tmpl.h)
 * produces for a live occurrence of that member: the ADT flattener folds the
 * member path into the io var's OWN `var_name` (`io_var(var_name("p.a"),
 * offset)`), rather than keeping a sibling `member_path` node, specifically
 * so that `canonize<node>` -- which only ever inspects an io_var's own
 * `var_name` child and is otherwise unmodified by the ADT feature -- keeps
 * distinguishing members from each other. The visible cost is cosmetic: the
 * pretty-printer renders this as `p.a[t]` (var_name text, then the offset
 * bracket) rather than the design note's `p[t].a`.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_stream_component {
	std::vector<size_t> path;        ///< Member-name dict ids, outer -> inner.
	htref io_var = nullptr;          ///< Canonized handle of this member's own io var.
	tref  base_type = nullptr;       ///< Member's base BA type tree.
	bool  entry = false;             ///< The last name of `path` is an entry of a function.
};

/**
 * @brief Groups tuple members or function rows into one physical stream.
 *
 * Built by the ADT flattener when a composite `input_def`/`output_def` is
 * expanded (`adt_flatten_rewrite_io_def`); consumed by `adt_tuple_reader`/
 * `adt_tuple_writer` below and by the interpreter's stream construction.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_stream_layout {
	size_t root_name_sid = 0;  ///< Dict id of the stream's root variable name (e.g. `"p"`).
	size_t type_sid = 0;       ///< Dict id of the tuple type name, zero for a function table.
	bool   is_input = true;    ///< `true` for an input stream, `false` for output.
	size_t stream_id = 0;      ///< File name dict id; `0` means console.
	std::vector<adt_stream_component<node>> components; ///< Flattened members, in type order.
	bool typed = false;  ///< A raw registration can be replaced until inference.
};

/**
 * @brief One flattened member of a tuple-typed formal of a definition, as
 * the ADT flattener expanded the definition's head
 * (`adt_flatten_rewrite_ref`, src/adt/adt_flatten.tmpl.h).
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_formal_member {
	std::vector<size_t> path;  ///< Member-name dict ids below the formal, outer -> inner.
	tref base_type = nullptr;  ///< Member's base BA type tree.
};

template <NodeType node> struct stream_layout;

/**
 * @brief Bundles stream mappings and type information for interpreter I/O.
 *
 * Usually populated manually or by Tau tree transformation and type inference.
 * Used by the interpreter as a description of I/O interfaces of a specification.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct io_context {
	subtree_htref_map<node, size_t> types;     ///< IO variable → BA type id.
	/// Source types whose roots disappear before element inference.
	std::map<size_t, std::shared_ptr<const stream_layout<node>>> layouts;
	/// Names of the streams in each definition registered by the API.
	subtree_htref_map<node, std::set<std::string>> rule_streams;
	subtree_htref_map<node, size_t> inputs;    ///< IO variable → input stream name id.
	subtree_htref_map<node, size_t> outputs;   ///< IO variable → output stream name id.
	/// The names of the streams a declaration gave
	/// (`i1 : sbf := in console`), not of those registered by their name
	/// alone (update_types) or as a run reads them: the inputs every
	/// program of a set reads (program_set_declared_inputs), so that an
	/// earlier command that only names a stream does not change them. A
	/// specification's declaration is declared as it is read; a REPL
	/// line's, when its command runs (@ref declare), so a declaration later
	/// on the line, after a `reset.` or refused, reaches no command before
	/// it.
	std::set<std::string> declared;
	/**
	 * @brief Record the stream @p var as declared (@ref declared).
	 * @param var The io variable of the declaration.
	 * @return Whether @p var was not declared before.
	 */
	bool declare(tref var);
	/// Tuple-typed io stream layouts, keyed by the stream's root variable
	/// name dict id (`adt_stream_layout::root_name_sid`). Populated by the
	/// ADT flattener; the root's own entry in `inputs`/`outputs` is removed
	/// once its members are registered there instead (see
	/// `adt_flatten_rewrite_io_def`, src/adt/adt_flatten.tmpl.h).
	std::map<size_t, adt_stream_layout<node>> adt_streams;
	/// Parameter layouts by symbol, number of arguments after spreading,
	/// and number of offsets. A replacement has the same key even when
	/// written with a different number of parameters. The value holds
	/// one list per written parameter, empty for a scalar. An entirely
	/// scalar head needs no lists. A tuple keeps its original members
	/// even when the type is declared again.
	struct parameter_layout {
		std::vector<std::vector<adt_formal_member<node>>> slots;
		// Among overloads of one name a bare literal can leave the
		// width open. Keep the order in which those heads were stated.
		size_t order;
	};
	std::map<std::array<size_t, 3>, parameter_layout> adt_formals;
	input_streams_remap       input_remaps;    ///< Variable name → input stream.
	output_streams_remap      output_remaps;   ///< Variable name → output stream.
	/// Optional override for building a stream-id-0 console input stream;
	/// null keeps the blocking default. The REPL sets a non-blocking one.
	std::function<std::shared_ptr<serialized_constant_input_stream>(
		const std::string& name)> console_input_factory;
	/// The same for a console output stream (stream id 0); null keeps the
	/// one that prints on stdout. api::set_console sets a silent one.
	std::function<std::shared_ptr<serialized_constant_output_stream>(
		const std::string& name)> console_output_factory;
	/// Whether the run touches nothing outside the process
	/// (interpreter::detached): in place of the file a stream names it gets
	/// an input without values or an output that keeps nothing.
	bool detached = false;

	/**
	 * @brief Return the BA type id of IO variable @p var.
	 * @param var IO variable node; canonized before the lookup.
	 * @return BA type identifier, or 0 when @p var has no recorded type.
	 */
	size_t type_of(tref var) const;
	/**
	 * @brief Record type @p type_id of IO variable @p var, which has none.
	 *
	 * A stream can be registered without a type: its declaration gives none
	 * (`o1 := out console`), or a constant of type tau was the first to name
	 * it. A type already recorded stays.
	 */
	void take_type(tref var, size_t type_id);
	/**
	 * @brief Update the BA types of IO variables from @p global_scope.
	 *
	 * Records each io variable's type; one not yet registered as an input or
	 * output becomes a console stream by its name: `this` or `i...` an
	 * input, `u` or `o...` an output. A bare root of a tuple-typed stream
	 * (in `adt_streams`) is skipped.
	 * @param global_scope Map of variable → type id from type inference.
	 * @return The report of an undefined stream name (any other name), or
	 * nothing on success.
	 */
	result<void> update_types(const subtree_map<node, size_t>& global_scope);

	// The add_* members record the io variable @p name with type @p type_id
	// and its stream; a type (take_type) or a stream the variable has already
	// is kept. Each returns the canonized io variable.

	/** @brief Register @p name as a console input (stream id 0). */
	tref add_input_console(const std::string& name, size_t type_id);
	/** @brief Register @p name as a console output (stream id 0). */
	tref add_output_console(const std::string& name, size_t type_id);
	/** @brief Register @p name as an input read from @p filename (opened by the interpreter). */
	tref add_input_file(const std::string& name, size_t type_id, const std::string& filename);
	/** @brief Register @p name as an output written to @p filename (opened by the interpreter). */
	tref add_output_file(const std::string& name, size_t type_id, const std::string& filename);
	/** @brief Register @p name as a console input, remapped to @p stream in `input_remaps`. */
	tref add_input(const std::string& name, size_t type_id, std::shared_ptr<serialized_constant_input_stream> stream);
	/** @brief Register @p name as a console output, remapped to @p stream in `output_remaps`. */
	tref add_output(const std::string& name, size_t type_id, std::shared_ptr<serialized_constant_output_stream> stream);
	/** @brief Remove all registered streams, types, remaps and tuple layouts
	 *  (`console_input_factory` and `console_output_factory` are kept). */
	void clear();
};

/**
 * @brief Pretty-print the I/O context @p ctx to @p os.
 * @return @p os.
 */
template <NodeType node>
std::ostream& operator<<(std::ostream& os, const io_context<node>& ctx);

// -----------------------------------------------------------------------------
// ADT tuple stream reader/writer
//
// One physical stream (console/file/in-memory) carries a JSON-like tuple
// literal per time point for a tuple-typed io stream, while the flattened
// formula only ever sees the flat member io vars (`p.a`, `p.b`, ...). These
// classes
// bridge the two: `adt_tuple_reader`/`adt_tuple_writer` own the ONE physical
// stream and know the stream's `adt_stream_layout`; `adt_member_input_stream`/
// `adt_member_output_stream` are thin per-member adapters -- ordinary
// `serialized_constant_input_stream`/`serialized_constant_output_stream`
// implementations the interpreter can register into its usual `inputs`/
// `outputs` maps exactly like any other stream -- that share one reader/
// writer (and therefore one physical stream) per stream root. See
// io_context.tmpl.h for the wire-format parsing (via `adt_parser`, the wire
// grammar's generated parser) and formatting.
// -----------------------------------------------------------------------------

/**
 * @brief The expected nesting shape of a tuple stream's wire literal,
 * derived from an `adt_stream_layout`'s components (one entry per member
 * name at each nesting level; a leaf marks a flat member's own position).
 * Used by `adt_tuple_reader` to validate a parsed wire literal (unknown/
 * missing key, leaf/object shape mismatch) and to route each leaf to its
 * flat member path.
 */
struct adt_shape_node {
	/// A member's own position (no nested members).
	bool is_leaf = false;
	std::map<size_t, adt_shape_node> children; ///< Keyed by member name dict id.
	/// The member name ids in declaration order.
	std::vector<size_t> order;
};

/**
 * @brief Reads and validates one tuple wire literal per time point for a
 * tuple-typed input stream.
 *
 * Reads are memoized per time point: the first `leaf()` call for a given
 * time point reads and parses the physical stream's line once, validating it
 * against the layout (every component present, no unknown/duplicate key, no
 * leaf/object shape mismatch); later `leaf()` calls for the SAME time point
 * (one per flat member) reuse the parsed result instead of re-reading the
 * physical stream.
 *
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_tuple_reader {
	/**
	 * @brief Wrap @p physical, reading tuple literals validated against @p layout.
	 * @param physical The stream's single underlying physical stream.
	 * @param layout This stream's flattened member layout.
	 */
	adt_tuple_reader(std::unique_ptr<serialized_constant_input_stream> physical,
		const adt_stream_layout<node>& layout);
	/**
	 * @brief Return the raw leaf string at @p path for @p time_point.
	 * @param time_point Simulation step number.
	 * @param path Member path (dict ids, outer -> inner) to read.
	 * @return The leaf string; an empty string if the PHYSICAL stream's own
	 * read for @p time_point was itself empty -- no value yet (the REPL's
	 * `repl_pending_input_stream` flags itself "awaiting" and returns `""`
	 * instead of blocking) or no more input (a console or an exhausted
	 * `vector_input_stream`) -- so `interpreter::read()` takes the same
	 * quiet path as for a plain stream; or an error naming the cause on a
	 * physical read failure, a wire-format parse failure, or a
	 * missing/duplicate/unknown key or leaf/object shape mismatch against
	 * the layout, memoized for this time point until the physical stream
	 * returns a different line.
	 */
	result<std::string> leaf(size_t time_point,
		const std::vector<size_t>& path);
	/**
	 * @brief The value of one member at @p time_point was refused (it
	 * parsed, but the reader of the stream does not take it): the whole
	 * row is, since its members are one value. The memo of the time point
	 * is dropped and the physical row is refused, so the step entered
	 * again reads the next row, a correction, for every member.
	 */
	void reject(size_t time_point);
	/**
	 * @brief The group's single physical stream.
	 *
	 * For callers that need to see past this reader to introspect the
	 * actual physical stream -- e.g. the REPL's `continue_running`
	 * (`repl_evaluator.tmpl.h`), which scans `interpreter::inputs` for an
	 * awaiting `repl_pending_input_stream` and must look through an
	 * `adt_member_input_stream`'s shared reader to find it.
	 */
	std::shared_ptr<serialized_constant_input_stream> physical_stream() const {
		return physical;
	}
private:
	/// @brief `read_time_point`'s outcome for @p time_point: `ok` (parsed
	/// and validated, memoized), `empty` (the physical stream itself had
	/// no value yet/EOF -- deliberately NOT memoized, so a later call for
	/// the same @p time_point re-consults the physical stream once it has
	/// something), or `failed` (a physical read/parse/validation error,
	/// its report in `memo_report` and memoized against `memo_raw_line`).
	enum class read_status { ok, empty, failed };
	/// Read, parse and validate the line for @p time_point, memoizing it.
	read_status read_time_point(size_t time_point);

	std::shared_ptr<serialized_constant_input_stream> physical;
	adt_stream_layout<node> layout;
	adt_shape_node shape; ///< Member-path shape derived from `layout`, built once.
	std::optional<size_t> memo_time_point;
	// The RAW line a memoized `ok`/`failed` result was parsed from. A
	// SUCCESS (`memo_ok`) is reused without ever touching `physical` again
	// (leaf() is called once per flat member of the SAME already-parsed
	// line -- re-reading would wrongly consume a fresh value from a
	// sequential, non-time-point-aware physical stream like
	// vector_input_stream/file_input_stream). A FAILURE is different:
	// read_time_point always re-consults `physical` on the next call (see
	// its own comment) so a REPL retry's corrected resubmission is actually
	// seen -- `memo_raw_line` is what lets it tell "the physical stream
	// handed back a genuinely new line, go parse it" apart from "the exact
	// same malformed text came back again, don't bother re-parsing/
	// re-logging it".
	std::string memo_raw_line;
	bool memo_ok = false;
	std::map<std::vector<size_t>, std::string> memo_leaves;
	/// The report of a memoized failure, which every `leaf()` of the time
	/// point answers with.
	report memo_report;
};

/**
 * @brief Per-member input stream adapter sharing one `adt_tuple_reader` (and
 * therefore one physical stream) with its sibling members.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_member_input_stream : public serialized_constant_input_stream {
	std::shared_ptr<adt_tuple_reader<node>> reader; ///< Shared with sibling members.
	std::vector<size_t> path;                        ///< This member's own path.
	virtual ~adt_member_input_stream() = default;
	/** @brief Rebuild by returning a new adapter sharing the same reader/path
	 *  (its sequential time point restarts at 0). */
	virtual std::shared_ptr<serialized_constant_input_stream> rebuild() override;
	/** @brief Route to `reader->leaf(time_point, path)`; nullopt on a
	 *  failure, whose report goes to the pending report
	 *  (tau_diagnostics.h) for the reader of the stream to take. */
	virtual std::optional<std::string> get(size_t time_point) override;
	/** @brief Sequential variant: reads at an internally tracked, self-advancing time point. */
	virtual std::optional<std::string> get() override;
	/** @brief The member's value at @p time_point was refused: the reader
	 *  refuses the whole row (adt_tuple_reader::reject). */
	virtual void reject(size_t time_point) override;
	virtual bool asks_again() const override {
		return reader->physical_stream()->asks_again(); }
private:
	size_t next_time_point = 0;
};

/**
 * @brief Buffers flat member values per time point for a tuple-typed output
 * stream and formats/writes the nested tuple literal once every member has
 * been collected.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_tuple_writer {
	/**
	 * @brief Wrap @p physical, formatting tuple literals per @p layout.
	 * @param physical The stream's single underlying physical stream.
	 * @param layout This stream's flattened member layout.
	 */
	adt_tuple_writer(std::unique_ptr<serialized_constant_output_stream> physical,
		const adt_stream_layout<node>& layout);
	/**
	 * @brief Build a writer for one interpreter plan.
	 * If a component has no stream in @p outputs, no row can complete.
	 * Keep the physical stream for later plans and discard member values.
	 */
	adt_tuple_writer(std::unique_ptr<serialized_constant_output_stream> physical,
		const adt_stream_layout<node>& layout,
		const subtree_map<node, size_t>& outputs);
	/**
	 * @brief Buffer @p leaf at @p path for @p time_point.
	 *
	 * Once every layout component for @p time_point has been collected,
	 * formats the nested tuple literal (members in layout order, nesting
	 * rebuilt from their paths) and `put()`s it to the physical stream.
	 * A path outside the layout or a second write to the same @p path
	 * drops the pending record of that time point.
	 * @return The report of a foreign path, duplicate write or failed physical `put()`,
	 * or nothing on success.
	 */
	result<void> collect(size_t time_point, const std::vector<size_t>& path,
		const std::string& leaf);
	/**
	 * @brief The group's single physical stream.
	 *
	 * Mirror of `adt_tuple_reader::physical_stream`: lets
	 * `interpreter::rebuild_outputs` carry the group's file-backed
	 * physical stream over into the writer it builds for a revised
	 * specification, so an accepted update does not reopen (and thereby
	 * truncate) the tuple stream's output file.
	 */
	std::shared_ptr<serialized_constant_output_stream> physical_stream() const {
		return physical;
	}
private:
	bool connected = true;

	/// @brief Format @p leaves as one nested tuple literal, members in
	/// layout order, nesting rebuilt from their paths (wire format).
	std::string format(const std::map<std::vector<size_t>, std::string>& leaves) const;

	std::shared_ptr<serialized_constant_output_stream> physical;
	adt_stream_layout<node> layout;
	std::set<std::vector<size_t>> paths;
	std::map<size_t, std::map<std::vector<size_t>, std::string>> pending; ///< time_point -> path -> leaf.
};

/**
 * @brief Per-member output stream adapter sharing one `adt_tuple_writer`
 * (and therefore one physical stream) with its sibling members.
 * @tparam node Tree node type.
 */
template <NodeType node>
struct adt_member_output_stream : public serialized_constant_output_stream {
	std::shared_ptr<adt_tuple_writer<node>> writer; ///< Shared with sibling members.
	std::vector<size_t> path;                        ///< This member's own path.
	virtual ~adt_member_output_stream() = default;
	/** @brief Rebuild by returning a new adapter sharing the same writer/path
	 *  (its sequential time point restarts at 0). */
	virtual std::shared_ptr<serialized_constant_output_stream> rebuild() override;
	/** @brief Route to `writer->collect(time_point, path, value)`; false when
	 *  it reports an error, whose report goes to the pending report
	 *  (tau_diagnostics.h) for the writer of the stream to take. */
	virtual bool put(const std::string& value, size_t time_point) override;
	/** @brief Sequential variant: writes at an internally tracked, self-advancing time point. */
	virtual bool put(const std::string& value) override;
	/** @brief Hold, empty or release the group's physical stream if it
	 *  was deferred. */
	virtual bool prepare_deferred() override {
		if (writer) if (auto p = writer->physical_stream())
			return p->prepare_deferred();
		return true;
	}
	virtual bool commit_deferred() override {
		if (writer) if (auto p = writer->physical_stream())
			return p->commit_deferred();
		return true;
	}
	virtual void abandon_deferred() override {
		if (writer) if (auto p = writer->physical_stream())
			p->abandon_deferred();
	}
private:
	size_t next_time_point = 0;
};

/**
 * @brief Find the `adt_stream_layout` that @p var is a flattened member of.
 *
 * Used by callers that need to go from a member io var (as stored in
 * `interpreter::inputs`/`outputs`) back to its stream's root -- e.g. the
 * REPL's `continue_running`, to label an awaiting console prompt with the
 * tuple stream's own root name rather than one member's dotted name.
 * @param ctx IO context whose `adt_streams` to search.
 * @param var Canonized io var to look up.
 * @return Pointer to the owning layout (borrowed; valid as long as @p ctx
 * outlives it and isn't mutated), or `nullptr` if @p var isn't a member of
 * any tuple-typed stream currently registered in @p ctx.
 */
template <NodeType node>
const adt_stream_layout<node>* find_adt_stream_for_member(
	const io_context<node>& ctx, tref var);

/**
 * @brief Add to @p vars the other entries of every function that an output
 * among them is an entry of.
 *
 * A declared stream writes the entries of a function in one line, so naming
 * one of them (`stock[t].m(0)`) makes each of them an output, and the run
 * plays 0 for one that nothing names. A member of a tuple that @p vars does
 * not name stays out: a tuple without it is never written.
 * @param ctx IO context whose `adt_streams` to search.
 * @param vars Variables that hold streams. An added one has the type of the
 * entry named.
 */
template <NodeType node>
void add_other_entries(const io_context<node>& ctx, trefs& vars);

/**
 * @brief A wire-format-shaped hint for @p layout, with placeholder (empty)
 * leaf values -- e.g. `{ a: "", b: "" }` -- for prompting a tuple-typed
 * stream's whole literal at once (one physical stream, one wire literal per
 * time point; see the section comment above `adt_shape_node`).
 */
template <NodeType node>
std::string adt_wire_hint(const adt_stream_layout<node>& layout);

} // namespace idni::tau_lang

#include "io_context.tmpl.h"

#endif // __IDNI__TAU__IO_CONTEXT_H__
