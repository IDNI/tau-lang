// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__IO_CONTEXT_TMPL_H__
#define __IDNI__TAU__IO_CONTEXT_TMPL_H__

#include "io_context.h"
#include "engine_streams.h"
#include "utility/term.h"
#include "adt_parser.generated.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "io_context"

namespace idni::tau_lang {

// -----------------------------------------------------------------------------
// constant streams
// -----------------------------------------------------------------------------

// -- console_input_stream --

inline std::shared_ptr<serialized_constant_input_stream>
	console_input_stream::rebuild()
{
	return std::make_shared<console_input_stream>();
}

// The line @p line as it was typed: without the "\r" of a CRLF text, and empty
// when it holds blanks only.
inline void trim_typed_line(std::string& line) {
	if (!line.empty() && line.back() == '\r') line.pop_back();
	if (line.find_first_not_of(" \t\r\v\f") == std::string::npos)
		line.clear();
}

inline std::optional<std::string> console_input_stream::get() {
	std::string line;
	if (auto& kept = stdin_named_lines().values; !kept.empty()) {
		line = std::move(kept.front());
		kept.pop_front();
		return line;
	}
	term::enable_getline_mode();
	{
		// the wait for the user is no time of the command
		limits_pause waiting;
		std::getline(std::cin, line);
	}
	term::disable_getline_mode();
	// Only normal end of input is "". A failed read (stdin is a directory,
	// an I/O error) must not look like it: with cin synced to stdio the
	// error shows on the C stream, not as badbit.
	if (!std::cin && (std::cin.bad() || std::ferror(stdin))) {
		report rep;
		rep.error(code::io_error, "failed to read from the standard input");
		note_pending_report(std::move(rep));
		return std::nullopt;
	}
	// only the first line read from stdin can start the input
	static bool first_line = true;
	if (first_line) first_line = false, term::drop_utf8_bom(line);
	// Read as file_input_stream does, so equal bytes give equal results from
	// both: a CRLF text leaves the "\r" where the line end is "\n", and a
	// row of blanks only is the end of the input, as the empty line is
	// (interpreter::read ends the input only on ""). Unlike a file, stdin
	// cannot be looked ahead without blocking on the user, so a blank row
	// ends the input here at once.
	trim_typed_line(line);
	return line;
}

// -- console_output_stream --

inline std::shared_ptr<serialized_constant_output_stream>
	console_output_stream::rebuild()
{
	return std::make_shared<console_output_stream>();
}

inline bool console_output_stream::put(const std::string& value) {
	std::cout << value << std::endl;
	// a closed pipe or a full disk sets the state: report it as file streams do
	return std::cout.good();
}

// Blanks that pad @p name to @p max_length (none when it is already as long).
inline std::string spacing(const std::string& name, size_t max_length) {
	return (max_length <= name.length())
		? std::string{}
		: std::string(max_length - name.length(), ' ');
}

// -- named input lines --

inline std::optional<named_input_line> read_named_input_line(
	const std::string& line)
{
	auto blank = [](char c) {
		return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
	auto name_char = [](char c) {
		return std::isalnum(static_cast<unsigned char>(c)) || c == '_'
			|| c == '.'; };
	size_t at = 0;
	auto skip = [&]() { while (at < line.size() && blank(line[at])) ++at; };
	skip();
	const size_t name = at;
	while (at < line.size() && name_char(line[at])) ++at;
	if (at == name || std::isdigit(static_cast<unsigned char>(line[name]))
		|| at == line.size() || line[at] != '[') return std::nullopt;
	named_input_line r;
	r.stream = line.substr(name, at - name);
	const size_t digits = ++at;
	while (at < line.size()
		&& std::isdigit(static_cast<unsigned char>(line[at])))
			r.step = r.step * 10 + static_cast<size_t>(line[at++] - '0');
	// a longer number is past every step
	if (at == digits || at - digits > 10 || at == line.size()
		|| line[at] != ']') return std::nullopt;
	++at, skip();
	const size_t assign = line.find(":=", at);
	// between them at most a type: `i2[0] : bv[3] := 3`
	if (assign == std::string::npos
		|| (assign != at && line[at] != ':')) return std::nullopt;
	at = assign + 2;
	skip();
	r.value = line.substr(at);
	while (!r.value.empty() && blank(r.value.back())) r.value.pop_back();
	return r;
}

inline std::optional<std::string> named_input_lines::take(
	const std::string& stream, size_t step)
{
	auto it = waiting_.find({ stream, step });
	if (it == waiting_.end()) return std::nullopt;
	std::string value = std::move(it->second);
	waiting_.erase(it);
	return value;
}

inline void named_input_lines::keep(named_input_line line) {
	waiting_.insert_or_assign({ std::move(line.stream), line.step },
		std::move(line.value));
}

inline std::vector<std::string> named_input_lines::left_from(size_t step) const {
	std::vector<std::string> left;
	for (const auto& [read, value] : waiting_)
		if (read.second >= step) left.push_back(read.first + "["
			+ std::to_string(read.second) + "] := " + value);
	return left;
}

inline std::string values_that_wait(const std::deque<std::string>& kept,
	const named_input_lines& named, size_t step)
{
	std::string all;
	auto add = [&](const std::string& v) {
		all += (all.empty() ? "" : ", ") + v; };
	for (const std::string& v : kept) add(v);
	for (const std::string& v : named.left_from(step)) add(v);
	return all;
}

inline bool is_quit_answer(std::string_view line) {
	auto trim = [](std::string_view s) {
		const size_t b = s.find_first_not_of(" \t\r\n");
		return b == std::string_view::npos ? std::string_view{}
			: s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
	};
	line = trim(line);
	if (line.ends_with('.')) line = trim(line.substr(0, line.size() - 1));
	return line == "q" || line == "quit";
}

inline std::optional<named_input_line> console_named_lines::read(
	const std::string& line) const
{
	auto r = read_named_input_line(line);
	if (r && !streams.contains(r->stream)) r.reset();
	return r;
}

inline console_named_lines& stdin_named_lines() {
	static console_named_lines lines;
	return lines;
}

// -- console_prompt_input_stream --

inline console_prompt_input_stream::console_prompt_input_stream(
	const std::string& name, size_t label_width)
	: name(name), label_width(label_width)
{
	stdin_named_lines().streams.insert(name);
}

inline std::shared_ptr<serialized_constant_input_stream>
	console_prompt_input_stream::rebuild()
{
	return std::make_shared<console_prompt_input_stream>(name,
		label_width);
}

inline std::optional<std::string> console_prompt_input_stream::get(size_t time_point) {
	LOG_TRACE << "get/time_point: " << time_point;
	if (delivered && delivered->first == time_point)
		return delivered->second;

	auto prompt = [&]() {
		std::cout << name << "[" << time_point << "]"
			<< spacing(name, label_width) << " := "; };
	prompt();
	auto& named = stdin_named_lines();
	std::optional<std::string> result = named.take(name, time_point);
	const bool given_before = result.has_value();
	by_name = given_before;
	bool shown = term::is_tty();
	if (given_before) std::cout << *result << "\n";
	else while (true) {
		// a kept value was typed at another place
		if (!named.values.empty()) shown = false;
		result = this->get();
		auto line = result ? named.read(*result) : std::nullopt;
		if (!line) break;
		if (line->stream == name && line->step == time_point) {
			by_name = true;
			result = std::move(line->value);
			break;
		}
		named.keep(std::move(*line));
		prompt();
	}
	// Empty/failed read means read() will treat this as end-of-input: close
	// the dangling prompt line (the newline the user's own ENTER, or the
	// tape's own missing line, never supplied) before anything else prints.
	if (!result.has_value() || result->empty()) std::cout << "\n";
	else {
		delivered = std::make_pair(time_point, *result);
		// Only a terminal shows what is typed. A value from a pipe or a
		// file is written after its prompt, as the REPL does: without it
		// the lines of a step run together, `ask[0] := pay[0] := ok[0] := 5`,
		// and a value that went to another stream than its writer meant
		// cannot be seen. It is flushed, since an error about the value
		// goes to the standard error.
		if (!given_before && !shown)
			std::cout << *result << std::endl;
	}

	LOG_TRACE << "get/result: " << result.value_or(std::string());
	return result;
}

inline void console_prompt_input_stream::reject(size_t time_point) {
	if (delivered && delivered->first == time_point) delivered.reset();
}

// -- repl_pending_input_stream --

inline std::shared_ptr<serialized_constant_input_stream>
	repl_pending_input_stream::rebuild()
{
	return std::make_shared<repl_pending_input_stream>();
}

inline void repl_pending_input_stream::set(const std::string& value) {
	pending_value = value;
	awaiting_ = false;
}

inline std::optional<std::string> repl_pending_input_stream::get() {
	return get(0);
}

inline std::optional<std::string> repl_pending_input_stream::get(
	size_t time_point)
{
	if (pending_value) {
		delivered_value = std::move(*pending_value);
		delivered_time_point_ = time_point;
		pending_value.reset();
		awaiting_ = false;
		return *delivered_value;
	}
	// interpreter::read() aborts the whole step at the first stream without
	// a value, and the REPL then collects exactly one value before entering
	// the step again -- so a step needing several console inputs re-reads
	// the streams that already answered. Hand the same value out again for
	// the same time point; consuming it once made each restart re-prompt the
	// earlier streams and lose their values.
	if (delivered_value && delivered_time_point_ == time_point) {
		awaiting_ = false;
		return *delivered_value;
	}
	// A new time point: the step this value belonged to is done with it.
	delivered_value.reset();
	// no value yet: flag it and return "" so read() stops the step cleanly
	// (the REPL scans for the awaiting stream and prompts for a value)
	awaiting_ = true;
	awaiting_time_point_ = time_point;
	return std::string{};
}

// -- console_prompt_output_stream --

inline console_prompt_output_stream::console_prompt_output_stream(
	const std::string& name, size_t label_width)
	: name(name), label_width(label_width) {}

inline std::shared_ptr<serialized_constant_output_stream>
	console_prompt_output_stream::rebuild()
{
	return std::make_shared<console_prompt_output_stream>(name,
		label_width);
}

inline bool console_prompt_output_stream::put(const std::string& value,
	size_t time_point)
{
	LOG_TRACE << "put/value: " << value;
	LOG_TRACE << "put/time_point: " << time_point;
	std::cout << name << "[" << time_point << "]"
		<< spacing(name, label_width) << " := ";
	bool result = this->put(value);
	return result;
}

// -- file_input_stream --

inline file_input_stream::file_input_stream(const std::string& filename)
	: serialized_constant_input_stream(), filename(filename)
{
	// A failed open stays on the stream: get() reports a read failure.
	// make() turns that state into a report.
	file.open(filename);
}

inline result<std::shared_ptr<file_input_stream>>
	file_input_stream::make(const std::string& filename)
{
	auto stream = std::make_shared<file_input_stream>(filename);
	if (!stream->file.is_open()) {
		result<std::shared_ptr<file_input_stream>> r;
		return r.with_error(code::io_error, "failed to open file",
			{{label::name, filename}});
	}
	result<std::shared_ptr<file_input_stream>> r;
	return r.with_value(stream);
}

inline file_input_stream::~file_input_stream() {
	if (file.is_open()) file.close();
}

inline std::shared_ptr<serialized_constant_input_stream>
	file_input_stream::rebuild()
{
	// a failed reopen stays on the stream and the first get() reports it
	return std::make_shared<file_input_stream>(filename);
}

inline std::optional<std::string> file_input_stream::get() {
	// Both the first read and the scan past blank rows can stop
	// because of a read error. Only normal EOF ends the run quietly.
	auto end_of_input = [&]() -> std::optional<std::string> {
		// a read that failed (reading a directory on Linux sets badbit)
		if (file.bad()) {
			report rep;
			rep.error(code::io_error, "failed to read file",
				{{label::name, filename}});
			note_pending_report(std::move(rep));
			return std::nullopt;
		}
		LOG_DEBUG << "End of the input file " << filename;
		return std::string{};
	};
	auto blank_row = [&]() -> std::optional<std::string> {
		report rep;
		rep.error(code::parse_error, "the input file has a blank row "
			"before a value", {{label::name, filename}});
		note_pending_report(std::move(rep));
		// a row of a step like any other, with no value
		++next_row;
		return std::nullopt;
	};
	if (blank_rows) return --blank_rows, blank_row();
	std::string line;
	if (held_row) {
		// the value row a blank-row error looked ahead to: it is the next
		// row, so a reader that goes on after the error reads it
		line = std::move(*held_row);
		held_row.reset();
	} else if (!std::getline(file, line)) {
		// A file that never opened also reads as end of file to getline;
		// the cause waits for the reader, which drains the pending report.
		if (!file.is_open()) {
			report rep;
			rep.error(code::io_error, "failed to open file",
				{{label::name, filename}});
			note_pending_report(std::move(rep));
			return std::nullopt;
		}
		return end_of_input();
	}
	// A CRLF file read where the line end is "\n" leaves the "\r".
	if (!line.empty() && line.back() == '\r') line.pop_back();
	// only the first row read from the file can start with a byte order
	// mark, as only the first line of stdin does
	if (first_row) first_row = false, term::drop_utf8_bom(line);
	auto blank = [](const std::string& s) {
		return s.find_first_not_of(" \t\r\v\f") == std::string::npos;
	};
	if (blank(line)) {
		// "" is the end of the input, so a blank row is the end only when
		// nothing but blank rows follows it.
		std::string rest;
		for (size_t more = 0; std::getline(file, rest); ++more)
			if (!blank(rest)) {
				// keep the row for the next get(): dropping it would lose
				// the value and shift every later row by one
				held_row = std::move(rest);
				blank_rows = more;
				return blank_row();
			}
		return end_of_input();
	}
	LOG_TRACE << "get/line: " << line;
	++next_row;
	return line;
}

inline std::optional<std::string> file_input_stream::get(size_t time_point) {
	// interpreter::read() stops a step at the first console stream with no
	// value, and the REPL enters the step again once it has one: the row of
	// this step was read then, and the next row belongs to the next step
	if (delivered && delivered_time_point == time_point) return delivered;
	if (time_point < next_row) {
		// the row of an earlier step: the run was put back to it, or
		// another run reads the same stream
		file.clear();
		if (!file.seekg(0)) {
			file.clear();
			report rep;
			rep.error(code::io_error, "the input file cannot be read again "
				"from its start, for the row of an earlier step",
				{{label::name, filename}, {label::time_point, time_point}});
			note_pending_report(std::move(rep));
			return std::nullopt;
		}
		first_row = true;
		held_row.reset();
		blank_rows = 0;
		next_row = 0;
	}
	while (next_row < time_point) {
		const size_t at = next_row;
		auto skipped = get();
		// the row of a step that did not read it need not hold a value
		if (!skipped && next_row != at) (void) take_pending_report();
		else if (!skipped || skipped->empty()) return skipped;
	}
	auto line = get();
	if (line && !line->empty()) {
		delivered = line;
		delivered_time_point = time_point;
	}
	return line;
}

// -- file_output_stream --

inline file_output_stream::file_output_stream(const std::string& filename,
	bool deferred)
	: serialized_constant_output_stream(), filename(filename)
{
	// See the class doc comment (io_context.h) for why /dev/stdout and
	// /dev/stderr specifically route through the process's own std::cout/
	// std::cerr instead of opening a private, same-file ofstream.
	if (filename == "/dev/stdout") { shared_stream = &std::cout; return; }
	if (filename == "/dev/stderr") { shared_stream = &std::cerr; return; }
	if (deferred) { this->deferred = true; return; }
	// A failed open stays on the stream: put() reports failure. make()
	// turns that state into a report.
	file.open(filename);
}

inline result<std::shared_ptr<file_output_stream>>
	file_output_stream::make(const std::string& filename, bool deferred)
{
	namespace fs = std::filesystem;
	// The error codes are not read: a path that does not exist sets one
	// (libstdc++) and its type says not_found; any other failure leaves
	// the type none or unknown, which is not deferred.
	std::error_code ec;
	const auto target = fs::status(filename, ec).type();
	const auto link = fs::symlink_status(filename, ec).type();
	// Deferred only where the check below leaves nothing behind: a regular
	// file, or a path where nothing exists, not even a dangling link (the
	// check would create the link's target and remove only the link).
	const bool absent = target == fs::file_type::not_found
		&& link == fs::file_type::not_found;
	// A dangling link: the check below would create its target and remove
	// only the link. Nothing is opened; the directory the target goes in
	// must exist, and the update that commits the stream opens the file.
	if (deferred && link == fs::file_type::symlink
		&& target == fs::file_type::not_found)
	{
		result<std::shared_ptr<file_output_stream>> r;
		fs::path to = fs::read_symlink(filename, ec);
		if (!ec && to.is_relative())
			to = fs::path(filename).parent_path() / to;
		const fs::path dir = to.parent_path().empty()
			? fs::path(".") : to.parent_path();
		std::error_code dir_ec;
		if (ec || !fs::is_directory(dir, dir_ec))
			return r.with_error(code::io_error, "failed to open file",
				{{label::name, filename}});
		return r.with_value(
			std::make_shared<file_output_stream>(filename, true));
	}
	if (deferred && filename != "/dev/stdout" && filename != "/dev/stderr"
		&& (absent || target == fs::file_type::regular))
	{
		// Opening for appending changes no content.
		bool opened = false;
		{
			std::ofstream check(filename, std::ios::app);
			opened = check.is_open();
		}
		if (opened && absent) fs::remove(filename, ec);
		result<std::shared_ptr<file_output_stream>> r;
		if (!opened) return r.with_error(code::io_error,
			"failed to open file", {{label::name, filename}});
		return r.with_value(
			std::make_shared<file_output_stream>(filename, true));
	}
	auto stream = std::make_shared<file_output_stream>(filename);
	if (!stream->file.is_open() && !stream->shared_stream) {
		result<std::shared_ptr<file_output_stream>> r;
		return r.with_error(code::io_error, "failed to open file",
			{{label::name, filename}});
	}
	result<std::shared_ptr<file_output_stream>> r;
	return r.with_value(stream);
}

inline std::shared_ptr<serialized_constant_output_stream>
	file_output_stream::rebuild()
{
	// a failed reopen stays on the stream and the first put() reports it
	return std::make_shared<file_output_stream>(filename);
}

inline file_output_stream::~file_output_stream() {
	// shared_stream aliases std::cout/std::cerr and is never owned here --
	// nothing to close for it (file stays unopened in that case, so the
	// is_open() check below is already false and a no-op).
	if (file.is_open()) file.close();
}

inline bool file_output_stream::put(const std::string& value) {
	LOG_TRACE << "put/value: " << value;
	if (shared_stream) {
		*shared_stream << value << std::endl;
		return shared_stream->good();
	}
	open_deferred();
	// the cause waits for the writer, which drains the pending report
	if (!file.is_open()) {
		report rep;
		rep.error(code::io_error, "failed to open file",
			{{label::name, filename}});
		note_pending_report(std::move(rep));
		return false;
	}
	file << value << std::endl;
	return file.good();
}

inline bool file_output_stream::prepare_deferred() {
	if (!deferred || prepared) return true;
	namespace fs = std::filesystem;
	std::error_code ec;
	// the file holding the stream may create: the target of a link
	fs::path target = filename;
	if (fs::is_symlink(filename, ec)) {
		fs::path to = fs::read_symlink(filename, ec);
		if (!ec) target = to.is_relative()
			? fs::path(filename).parent_path() / to : to;
	}
	const bool existed = fs::exists(target, ec);
	// appending changes no content
	file.open(filename, std::ios::app);
	if (!file.is_open()) {
		file.clear();
		return false;
	}
	if (!existed) created_path = target.string();
	prepared = true;
	return true;
}

inline bool file_output_stream::commit_deferred() {
	if (!deferred || !prepared) return true;
	std::error_code ec;
	std::filesystem::resize_file(filename, 0, ec);
	// not resizable (it is held, so it exists): reopen, which empties it
	if (ec) { file.close(); file.clear(); file.open(filename); }
	deferred = prepared = false;
	created_path.clear();
	// a failed reopen stays on the stream: put() reports it too
	return file.is_open();
}

inline void file_output_stream::abandon_deferred() {
	if (!prepared) return;
	file.close();
	file.clear();
	std::error_code ec;
	if (!created_path.empty()) std::filesystem::remove(created_path, ec);
	created_path.clear();
	prepared = false;
}

inline void file_output_stream::open_deferred() {
	if (!deferred) return;
	// A failed open stays on the stream: put() reports failure.
	if (prepare_deferred()) commit_deferred();
	else deferred = false;
}

// -- vector_input_stream --

inline vector_input_stream::vector_input_stream(
	const std::vector<std::string>& values)
	: vector_input_stream(
		std::make_shared<std::vector<std::string>>(values),
		std::make_shared<size_t>(0)) {}

inline vector_input_stream::vector_input_stream()
	: vector_input_stream(std::vector<std::string>{}) {}

inline vector_input_stream::vector_input_stream(
	std::shared_ptr<std::vector<std::string>> values,
	std::shared_ptr<size_t> current)
	: serialized_constant_input_stream(), values(values), current(current)
{}

inline std::shared_ptr<serialized_constant_input_stream>
	vector_input_stream::rebuild()
{
	// A new run (an interpreter built from the same context) begins at the
	// shared cursor.
	return std::make_shared<vector_input_stream>(values, current);
}

inline std::optional<std::string> vector_input_stream::get() {
	// Signal exhaustion the way console_input_stream signals EOF: an empty
	// string (the graceful "no more inputs" quit path in interpreter::read),
	// not nullopt (the hard-error path) -- running out of a finite,
	// pre-supplied input list is the expected end of a scripted/test run.
	if (*current >= values->size()) return std::string{};
	LOG_TRACE << "get/result: " << values->at(*current);
	return values->at((*current)++);
}

inline std::optional<std::string> vector_input_stream::get(size_t time_point) {
	const int64_t step = int64_t(time_point);
	if (!ahead) ahead = int64_t(*current) - step;
	*current = size_t(std::clamp(*ahead + step, int64_t(0),
		int64_t(values->size())));
	return get();
}

inline void vector_input_stream::reject(size_t time_point) {
	if (ahead && int64_t(*current) == *ahead + int64_t(time_point) + 1) ++*ahead;
}

inline void vector_input_stream::put(const std::string& value) {
	LOG_TRACE << "put/value: " << value;
	values->push_back(value);
}

// -- vector_output_stream --

inline vector_output_stream::vector_output_stream()
	: serialized_constant_output_stream(),
	values(std::make_shared<std::vector<std::string>>()),
	current(std::make_shared<size_t>(0))
{}

inline vector_output_stream::vector_output_stream(const std::shared_ptr<std::vector<std::string>>& values)
	: serialized_constant_output_stream(),
	values(values),
	current(std::make_shared<size_t>(0))
{}

inline std::shared_ptr<serialized_constant_output_stream>
	vector_output_stream::rebuild()
{
	return std::make_shared<vector_output_stream>(values);
}

inline bool vector_output_stream::put(const std::string& value) {
	LOG_TRACE << "put/value: " << value;
	values->push_back(value);
	return true;
}

inline std::optional<std::string> vector_output_stream::get() {
	if (*current >= values->size()) return {};
	LOG_TRACE << "get/result: " << values->at(*current);
	return values->at((*current)++);
}

inline std::vector<std::string> vector_output_stream::get_values() const {
	return *values;
}

inline void vector_output_stream::clear() {
	values->clear();
	*current = 0;
}

// -----------------------------------------------------------------------------
// IO context
// -----------------------------------------------------------------------------

template <NodeType node>
size_t io_context<node>::type_of(tref var) const {
	if (auto it = types.find(canonize<node>(var));
		it != types.end()) return it->second;
	return 0;
}

template <NodeType node>
void io_context<node>::take_type(tref var, size_t type_id) {
	if (type_of(var)) return;
	types.insert_or_assign(tree<node>::geth(canonize<node>(var)), type_id);
}

template <NodeType node>
result<void> io_context<node>::update_types(
	const subtree_map<node, size_t>& update)
{
	result<void> r;
	// The stream of a var not yet in inputs or outputs is named by its
	// name; nullopt for a name matching neither shape. Of the hidden
	// streams of a compiled value of type tau, the inputs it adds are
	// inputs: as an output the system would choose the value it has to
	// predict, and every intersection with two complements would have a
	// program.
	auto by_name = [](const std::string& name) -> std::optional<bool> {
		if (name == "this" || (!name.empty() && name[0] == 'i')
			|| is_universe_input_name(name)) return true;
		if (name == "u" || (!name.empty() && name[0] == 'o')
			|| is_program_set_stream(name))
			return false;
		return std::nullopt;
	};
	// Every name is checked before anything is written: a rejected update
	// must leave the context as it was, since get_global_scope() feeds
	// types back into the inference of every later spec.
	for (const auto& [var, type] : update) if (is_io_var<node>(var)) {
		std::string name = get_var_name<node>(var);
		if (adt_streams.contains(dict(name))
			|| inputs.contains(var) || outputs.contains(var)
			|| by_name(name)) continue;
		// What is missing is a direction, and any name takes one once it
		// is declared: name both declarations that give it.
		return r.with_error(code::invalid_input_stream,
			"undefined I/O stream " + name + ": declare its direction "
			"first (" + name + " := in console or " + name
			+ " := out console), or use a name starting with 'i' or 'o'");
	}
	// update types of inputs and outputs
	// and create a default console stream if not defined
	for (const auto& [var, type] : update) if (is_io_var<node>(var)) {
		htref hvar = tree<node>::geth(var);
		std::string name = get_var_name<node>(var);
		// A bare occurrence of a tuple stream's own ROOT name (e.g.
		// "p") can reach here for the REPL specifically: def_stream_cmd
		// (repl_evaluator.tmpl.h) keeps the ORIGINAL,
		// un-flattened def node (still carrying its `typed: <ADT name>`
		// annotation) in the tree for echo, alongside the flattener's own
		// real per-member registration (adt_flatten_rewrite_io_def,
		// src/adt/adt_flatten.tmpl.h -- which also erases any prior
		// ctx->types entry for the root, but cannot stop THIS pass, which
		// runs afterward in the SAME parse, from seeing that surviving raw
		// copy). Ordinary (ADT-unaware) BA type inference resolves that
		// surviving root occurrence as if `<ADT name>` (e.g. "Point") were
		// any other opaque custom base type, handing it back here as a
		// plain io var needing a type/stream -- which would otherwise
		// silently recreate the bare root's types/inputs/outputs entries
		// right after the flattener erased them, and keep flowing this
		// phantom BA type into every later reference to the same bare name.
		if (adt_streams.contains(dict(name))) continue;
		types[hvar] = type;
		// If already registered as input or output during parsing, skip name-based categorization.
		if (inputs.contains(var) || outputs.contains(var)) continue;
		const bool is_input = *by_name(name);
		LOG_DEBUG << "Unregistered stream " << name << " is an "
			<< (is_input ? "input" : "output") << " by its name";
		auto& streams = is_input ? inputs : outputs;
		if (streams.find(var) == streams.end()) streams[hvar] = 0;
	}
	for (auto& [_, wire] : adt_streams) wire.typed = true;
	return r.with_value();
}

template <NodeType node>
bool io_context<node>::declare(tref var) {
	return declared.insert(get_var_name<node>(var)).second;
}

template <NodeType node>
tref io_context<node>::add_input_console(const std::string& name, size_t type_id) {
	tref var = build_canonized_io_var<node>(name);
	htref hvar = tree<node>::geth(var);
	take_type(var, type_id);
	inputs.emplace(hvar, 0);
	return var;
}

template <NodeType node>
tref io_context<node>::add_input_file(const std::string& name, size_t type_id, const std::string& filename) {
	tref var = build_canonized_io_var<node>(name);
	htref hvar = tree<node>::geth(var);
	take_type(var, type_id);
	inputs.emplace(hvar, dict(filename));
	return var;
}

template <NodeType node>
tref io_context<node>::add_output_console(const std::string& name, size_t type_id) {
	tref var = build_canonized_io_var<node>(name);
	htref hvar = tree<node>::geth(var);
	take_type(var, type_id);
	outputs.emplace(hvar, 0);
	return var;
}

template <NodeType node>
tref io_context<node>::add_output_file(const std::string& name, size_t type_id, const std::string& filename) {
	tref var = build_canonized_io_var<node>(name);
	htref hvar = tree<node>::geth(var);
	take_type(var, type_id);
	outputs.emplace(hvar, dict(filename));
	return var;
}

template <NodeType node>
tref io_context<node>::add_input(const std::string& name, size_t type_id, std::shared_ptr<serialized_constant_input_stream> stream) {
	tref var = add_input_console(name, type_id);
	input_remaps.emplace(name, stream);
	return var;
}

template <NodeType node>
tref io_context<node>::add_output(const std::string& name, size_t type_id, std::shared_ptr<serialized_constant_output_stream> stream) {
	tref var = add_output_console(name, type_id);
	output_remaps.emplace(name, stream);
	return var;
}

template <NodeType node>
void io_context<node>::clear() {
	layouts.clear();
	rule_streams.clear();
	types.clear();
	inputs.clear();
	outputs.clear();
	declared.clear();
	adt_streams.clear();
	adt_formals.clear();
	input_remaps.clear();
	output_remaps.clear();
}

// -----------------------------------------------------------------------------
// ADT tuple wire format: parsing and shape validation
//
// Not templated on `node`: this only ever deals with plain strings/dict ids
// (member names) and the wire parser's own parse tree (`adt_parser`, from
// parser/adt.tgf), never with a tau tree. Kept as free functions/types at
// namespace scope so `adt_tuple_reader<node>` (templated) can reuse them
// unchanged regardless of `node`.
// -----------------------------------------------------------------------------

/** @brief Build the expected nesting shape from a layout's member paths. */
inline adt_shape_node adt_build_shape(
	const std::vector<std::vector<size_t>>& paths)
{
	adt_shape_node root;
	for (const auto& path : paths) {
		adt_shape_node* cur = &root;
		for (size_t i = 0; i < path.size(); ++i) {
			if (!cur->children.contains(path[i]))
				cur->order.push_back(path[i]);
			auto& child = cur->children[path[i]];
			if (i + 1 == path.size()) child.is_leaf = true;
			cur = &child;
		}
	}
	return root;
}

/** @brief Dotted description of a member path, for error messages. */
inline std::string adt_path_str(const std::vector<size_t>& path) {
	std::string s;
	for (size_t i = 0; i < path.size(); ++i) {
		if (i) s += ".";
		s += dict(path[i]);
	}
	return s;
}

/**
 * @brief A parsed wire literal: either a leaf string or a nested object
 * (member name dict id -> value), mirroring the wire grammar's
 * `leaf_value`/`tuple_value` alternation.
 */
struct adt_wire_value {
	/// A leaf rather than an object.
	bool is_leaf = false;
	/// The leaf text, when is_leaf.
	std::string leaf;
	/// Members, when not is_leaf.
	std::map<size_t, adt_wire_value> object;
	/// The member keys in written order.
	std::vector<size_t> order;
};

// First descendant of @p nt reached by a plain pre-order walk from @p n
// (stopping AT the match, not descending into it). Safe to use for every
// single-slot lookup below (member_name within a member_key, value_chars
// within a leaf_value, and the outermost tuple_value from the parse's
// shaped root) because in adt.tgf's grammar each of those targets is
// reached before any same-typed node that could occur deeper (e.g. inside
// a NESTED tuple_value) -- see the comment of adt_wire_collect_members
// below for the one case (collecting a tuple_value's OWN member_value
// children) that is genuinely order-sensitive and therefore does NOT use
// this helper. NOT safe, and therefore NOT used, for a member_value's own
// key/value slots: see adt_parse_wire_tuple's own direct-children scan and
// its comment for why.
inline tref adt_wire_find(tref n, size_t nt) {
	if (!n) return nullptr;
	const auto& t = adt_parser::tree::get(n);
	if (!t.is_nt()) return nullptr;
	if (t.get_nt() == nt) return n;
	for (tref c : t.get_children())
		if (tref f = adt_wire_find(c, nt); f) return f;
	return nullptr;
}

// Collect @p tuple_value_node's own member_value children WITHOUT
// descending into a member_value's own nested tuple_value (a member whose
// value is itself a nested tuple owns a SEPARATE set of member_value
// children, collected separately when that member's value is processed) --
// unlike adt_wire_find above, this recursion stops precisely AT each
// member_value match rather than at the first node of the target type
// anywhere in the subtree, which is what makes it safe to call on a node
// that (transitively) contains more than one member_value.
//
// This is intentionally generic about what stands between tuple_value and
// its member_values: the grammar's own repetition wrapper nonterminals
// (__E_tuple_value_0/1, spelled out in adt.tgf's generated productions)
// never actually survive shaping -- node_to_inline
// (the parser's parser_result template) unconditionally inlines any
// node whose name contains "__E_" (its EBNF-desugaring prefix), regardless
// of adt.tgf's own shaping_options -- so the real post-shaping structure is
// flatter than the raw grammar suggests (member_values end up interspersed
// with whatever surviving nodes remain, like the `_`/',' siblings, not
// wrapped in the __E_ nodes at all). Recursing generically through whatever
// children are actually there, rather than hardcoding those wrapper names,
// is what keeps this correct regardless.
inline void adt_wire_collect_members(tref n, trefs& out) {
	const auto& t = adt_parser::tree::get(n);
	if (!t.is_nt()) return;
	if (t.get_nt() == adt_parser::member_value) { out.push_back(n); return; }
	for (tref c : t.get_children()) adt_wire_collect_members(c, out);
}

/** @brief Parse one `tuple_value` parse-tree node into an `adt_wire_value`;
 *  an error on a malformed or duplicate key. */
inline result<adt_wire_value> adt_parse_wire_tuple(tref tuple_value_node) {
	result<adt_wire_value> r;
	adt_wire_value parsed;
	trefs members;
	for (tref c : adt_parser::tree::get(tuple_value_node).get_children())
		adt_wire_collect_members(c, members);
	for (tref mv : members) {
		// member_value's key/value slots are found via a DIRECT-CHILDREN
		// scan, not adt_wire_find's "first match anywhere" pre-order search:
		// the parser framework unconditionally auto-inlines every node whose
		// name contains "__E_" (its EBNF-desugaring prefix -- see
		// node_to_inline, the parser's parser_result template --
		// regardless of the shaping_options.to_inline/inline_char_classes
		// settings adt.tgf's own grammar_options configure), so
		// __E_member_value_2 (member_value's grammar-level `leaf_value |
		// tuple_value` alternation wrapper) never actually exists in the
		// shaped tree: its one child is spliced directly into member_value's
		// own children instead. A "first match anywhere" search for
		// leaf_value/tuple_value would therefore be unsafe here in a way it
		// isn't for adt_wire_find's other single-slot lookups: if mv's OWN
		// value is a nested tuple_value, that nested object's member_values
		// each have their own leaf_value/tuple_value descendants, and a
		// recursive "first match" search would find one of THOSE instead of
		// (correctly) concluding mv's own value is the tuple_value it
		// recursed past to get there. Scanning only mv's direct children
		// avoids this entirely.
		tref key_node = nullptr, leaf_node = nullptr, nested_node = nullptr;
		for (tref c : adt_parser::tree::get(mv).get_children()) {
			const auto& ct = adt_parser::tree::get(c);
			if (!ct.is_nt()) continue;
			if (ct.get_nt() == adt_parser::member_key) key_node = c;
			else if (ct.get_nt() == adt_parser::leaf_value) leaf_node = c;
			else if (ct.get_nt() == adt_parser::tuple_value) nested_node = c;
		}
		tref name_node = key_node
			? adt_wire_find(key_node, adt_parser::member_name) : nullptr;
		if (!name_node)
			return r.with_error(code::parse_error,
				"tuple value: malformed member key");
		size_t key_sid = dict(adt_parser::tree::get(name_node).get_terminals());
		if (parsed.object.contains(key_sid))
			return r.with_error(code::parse_error,
				"tuple value: duplicate key", {{label::name, dict(key_sid)}});
		adt_wire_value v;
		if (leaf_node) {
			tref vc = adt_wire_find(leaf_node, adt_parser::value_chars);
			v.is_leaf = true;
			// The grammar admits quotes inside a leaf only in pairs.
			if (vc) {
				const auto text = adt_parser::tree::get(vc).get_terminals();
				for (size_t i = 0; i < text.size(); ++i) {
					v.leaf += text[i];
					if (text[i] == '"') ++i;
				}
			}
		} else {
			if (!nested_node)
				return r.with_error(code::parse_error,
					"tuple value: malformed member value",
					{{label::name, dict(key_sid)}});
			TAU_TRY(v, adt_parse_wire_tuple(nested_node));
		}
		parsed.object.emplace(key_sid, std::move(v));
		parsed.order.push_back(key_sid);
	}
	return r.with_value(std::move(parsed));
}

/** @brief Nesting depth of @p shape: the length of its longest member path. */
inline size_t adt_shape_depth(const adt_shape_node& shape) {
	size_t d = 0;
	for (const auto& [name, child] : shape.children)
		d = std::max(d, 1 + adt_shape_depth(child));
	return d;
}

/** @brief The form of a value of @p shape as it is typed, `...` for each
 *  leaf: `{a:"...",b:{c:"..."}}`. */
inline std::string adt_shape_form(const adt_shape_node& shape) {
	if (shape.is_leaf) return "\"...\"";
	std::string s = "{";
	for (size_t key_sid : shape.order) s += (s.size() > 1 ? "," : "")
		+ dict(key_sid) + ":" + adt_shape_form(shape.children.at(key_sid));
	return s + "}";
}

/** @brief Parse @p src (one wire literal line) into an `adt_wire_value`;
 *  an error, with the wire parser's message, when it does not parse or when
 *  its braces nest deeper than @p max_depth (the type's own nesting depth, so
 *  a literal that cannot match is refused before the recursive parse). */
inline result<adt_wire_value> adt_parse_wire(const std::string& src,
	size_t max_depth)
{
	result<adt_wire_value> r;
	// Braces inside a quoted text do not nest (a doubled quote toggles twice).
	size_t depth = 0;
	bool quoted = false;
	for (char c : src) {
		if (c == '"') quoted = !quoted;
		else if (!quoted && c == '{' && ++depth > max_depth)
			return r.with_error(code::parse_error, "tuple value: nested "
				"deeper than the type allows",
				{{label::value, truncate_for_message(src)}});
		else if (!quoted && c == '}' && depth) --depth;
	}
	auto parsed = adt_parser::instance().parse(src.c_str(), src.size());
	if (!parsed.found)
		return r.with_error(code::parse_error, "tuple value: "
			+ parsed.parse_error.to_str(adt_parser::error::info_lvl::INFO_BASIC));
	tref shaped = parsed.get_shaped_tree2();
	tref tv = adt_wire_find(shaped, adt_parser::tuple_value);
	if (!tv)
		return r.with_error(code::parse_error,
			"tuple value: no tuple literal found",
			{{label::value, truncate_for_message(src)}});
	return adt_parse_wire_tuple(tv);
}

// Validate @p wv against @p shape, collecting every leaf into @p out keyed
// by its full path (built up via @p path as the recursion descends).
// An error on a leaf/object shape mismatch, an unknown key, or a missing
// key.
inline result<void> adt_validate_collect(const adt_shape_node& shape,
	const adt_wire_value& wv, std::vector<size_t>& path,
	std::map<std::vector<size_t>, std::string>& out)
{
	result<void> r;
	if (shape.is_leaf) {
		if (!wv.is_leaf)
			return r.with_error(code::parse_error, "tuple value: expected a "
				"leaf value, got a nested object",
				{{label::path, adt_path_str(path)}});
		// An empty value is no value: interpreter::read() takes an empty
		// leaf for the end of the input, as a plain stream's empty value
		// is refused with a parse error.
		if (wv.leaf.empty())
			return r.with_error(code::parse_error, "tuple value: empty "
				"leaf value", {{label::path, adt_path_str(path)}});
		out[path] = wv.leaf;
		return r.with_value();
	}
	if (wv.is_leaf)
		return r.with_error(code::parse_error, "tuple value: expected a "
			"nested object, got a leaf value",
			{{label::path, adt_path_str(path)}});
	// Keys are checked in written order and missing ones in declared
	// order, so a diagnostic names the same key in every session: the
	// maps are ordered by string ids, which follow the names a session
	// interned first.
	for (size_t key_sid : wv.order) {
		const adt_wire_value& child_val = wv.object.at(key_sid);
		auto it = shape.children.find(key_sid);
		if (it == shape.children.end())
			return r.with_error(code::parse_error, "tuple value: unknown key",
				{{label::name, dict(key_sid)},
				 {label::path, adt_path_str(path)}});
		path.push_back(key_sid);
		auto ok = adt_validate_collect(it->second, child_val, path, out);
		path.pop_back();
		TAU_TRY_VOID(std::move(ok));
	}
	if (wv.object.size() != shape.children.size())
		for (size_t key_sid : shape.order) {
			if (!wv.object.contains(key_sid))
				return r.with_error(code::parse_error,
					"tuple value: missing key",
					{{label::name, dict(key_sid)},
					 {label::path, adt_path_str(path)}});
		}
	return r.with_value();
}

// -----------------------------------------------------------------------------
// ADT tuple wire format: formatting (writer side)
// -----------------------------------------------------------------------------

// Ordered (insertion-order, NOT sorted) nesting tree built from a layout's
// components in layout order, so the formatted literal's member order
// matches the type's declared member order rather than dict-id order.
// key lives on the node itself (rather than in a std::pair sibling) so
// vector<adt_fmt_node> stays a plain self-referential container: some
// libstdc++ versions can't resolve pair<string, T>'s conditionally-explicit
// constructors while T is still an incomplete self-reference.
struct adt_fmt_node {
	std::string key;
	bool is_leaf = false;
	std::string leaf;
	std::vector<adt_fmt_node> children;
};

// Inserts one flattened member's @p leaf value into the nesting tree at the
// position named by @p path (dict ids, outer -> inner), creating the
// intermediate nodes on first use so sibling order stays insertion order.
inline void adt_fmt_insert(adt_fmt_node& node, const std::vector<size_t>& path,
	size_t depth, const std::string& leaf)
{
	if (depth == path.size()) { node.is_leaf = true; node.leaf = leaf; return; }
	std::string key = dict(path[depth]);
	for (auto& child : node.children)
		if (child.key == key) return adt_fmt_insert(child, path, depth + 1, leaf);
	node.children.push_back(adt_fmt_node{key, false, {}, {}});
	adt_fmt_insert(node.children.back(), path, depth + 1, leaf);
}

// Renders a nesting tree as one wire-format literal: a leaf as its quoted
// value, an interior node as `{ key: ..., ... }` in stored (declaration)
// member order.
inline std::string adt_fmt_print(const adt_fmt_node& node) {
	if (node.is_leaf) {
		std::string s(1, '"');
		for (char c : node.leaf) {
			if (c == '"') s += '"';
			s += c;
		}
		s += '"';
		return s;
	}
	std::string s = "{ ";
	bool first = true;
	for (const auto& child : node.children) {
		if (!first) s += ", ";
		first = false;
		s += child.key + ": " + adt_fmt_print(child);
	}
	s += " }";
	return s;
}

// -----------------------------------------------------------------------------
// adt_tuple_reader
// -----------------------------------------------------------------------------

template <NodeType node>
adt_tuple_reader<node>::adt_tuple_reader(
	std::unique_ptr<serialized_constant_input_stream> physical,
	const adt_stream_layout<node>& layout)
	: physical(std::move(physical)), layout(layout)
{
	std::vector<std::vector<size_t>> paths;
	for (const auto& c : this->layout.components) paths.push_back(c.path);
	shape = adt_build_shape(paths);
}

template <NodeType node>
typename adt_tuple_reader<node>::read_status
	adt_tuple_reader<node>::read_time_point(size_t time_point)
{
	// A SUCCESSFULLY parsed time_point is reused without ever touching
	// `physical` again: leaf() is called once per flat member, all sharing
	// the SAME already-parsed line, and re-reading here would wrongly
	// consume a fresh value from a sequential physical stream whose
	// get(time_point) doesn't actually key off time_point (the default
	// serialized_constant_input_stream::get(time_point) just delegates to
	// get(), e.g. vector_input_stream).
	//
	// A FAILED time_point is deliberately NOT short-circuited the same
	// way: re-consulting `physical` below is what lets a REPL retry's
	// corrected resubmission (continue_running re-entering the SAME
	// time_point after repl_pending_input_stream::set() hands out a new
	// pending_value) be seen. The raw-line comparison below tells a repeated
	// (still malformed) resubmission apart from a corrected one.
	if (memo_time_point && *memo_time_point == time_point && memo_ok)
		return read_status::ok;

	auto line = physical->get(time_point);
	if (!line) {
		memo_time_point = time_point;
		memo_raw_line.clear();
		memo_leaves.clear();
		memo_ok = false;
		// a blank row is a row with no value, not a failure to read
		report cause = take_pending_report();
		const bool no_value = report_has_code(cause, code::parse_error)
			&& !report_has_code(cause, code::io_error);
		memo_report = report{};
		memo_report.error(no_value ? code::parse_error : code::io_error,
			"failed to read the tuple stream",
			{{label::time_point, time_point}});
		memo_report.append(std::move(cause));
		return read_status::failed;
	}
	if (line->empty()) {
		// No value YET (a non-blocking console stream -- e.g. the REPL's
		// repl_pending_input_stream -- flags itself "awaiting" and returns
		// "" instead of blocking) or genuinely no more input (a console or
		// an exhausted vector_input_stream signals end-of-input the same
		// way; see those classes' own get()). Either way this is NOT a
		// malformed-wire-literal parse failure, so -- unlike every other
		// path below -- deliberately do NOT memoize it: a later call for
		// the SAME time_point (the REPL resuming this reader's physical
		// stream after the user answers) must re-consult the physical
		// stream, not reuse a stale "no value yet" memo forever. Leaving
		// memo_time_point untouched also means whatever time_point it
		// already held (a prior successful or genuinely-failed read) stays
		// validly memoized for ITS OWN time_point. Returning `empty` (not
		// `failed`) is what lets `leaf()` propagate this quietly instead of
		// logging an error -- see `leaf()`'s own comment.
		return read_status::empty;
	}

	// Already failed THIS time_point, and the physical stream just handed
	// back the EXACT SAME raw line again (a genuinely repeated malformed
	// resubmission, or simply a physical stream that keeps returning the
	// same thing): reuse the memoized failure and its report rather than
	// re-parsing text already known to fail the same way. Anything else
	// here -- an empty memo_raw_line (first attempt) or a DIFFERENT raw
	// line (a correction) -- falls through to parse fresh.
	if (memo_time_point && *memo_time_point == time_point && !memo_ok
		&& *line == memo_raw_line)
	{
		physical->reject(time_point);
		return read_status::failed;
	}

	memo_time_point = time_point;
	memo_raw_line = *line;
	memo_leaves.clear();
	memo_ok = false;
	memo_report = report{};
	// A line that fails is refused, so that a physical stream keeping a
	// step's value for the step entered again (vector_input_stream) hands
	// out the next line, a correction, instead. The error names what is
	// wrong (a duplicate, unknown or missing key, a malformed value); a
	// second one names the row and its time point, for a row that does not
	// parse as for one that does not fit the type.
	auto refuse_row = [&](report&& why) {
		result<void> rr;
		rr.append(std::move(why));
		rr.error(code::parse_error, "tuple value: the row is refused",
			{{label::value, truncate_for_message(*line)},
			 {label::time_point, time_point},
			 {label::expected, truncate_for_message(
				adt_shape_form(shape))}});
		memo_report = std::move(rr).report();
		physical->reject(time_point);
		return read_status::failed;
	};
	auto wv = adt_parse_wire(*line, adt_shape_depth(shape));
	if (!wv.has_value()) return refuse_row(std::move(wv).report());
	std::vector<size_t> path;
	auto valid = adt_validate_collect(shape, wv.value(), path, memo_leaves);
	if (!valid.has_value()) return refuse_row(std::move(valid).report());
	memo_ok = true;
	return read_status::ok;
}

template <NodeType node>
result<std::string> adt_tuple_reader<node>::leaf(size_t time_point,
	const std::vector<size_t>& path)
{
	result<std::string> r;
	switch (read_time_point(time_point)) {
	case read_status::failed:
		// every member of the time point reads the one failure
		r.append(report(memo_report));
		return r;
	case read_status::empty:
		// Propagate the physical stream's own emptiness AS an empty leaf
		// (not a failure): interpreter::read() (interpreter.tmpl.h) treats
		// a present-but-empty value as its quiet "no value yet"/EOF path,
		// like a plain stream's, while a failure is its read error.
		return r.with_value(std::string{});
	case read_status::ok: break;
	}
	auto it = memo_leaves.find(path);
	if (it == memo_leaves.end())
		return r.with_error(code::io_error, "no value for the member of the tuple",
			{{label::path, adt_path_str(path)},
			 {label::time_point, time_point}});
	return r.with_value(it->second);
}

template <NodeType node>
void adt_tuple_reader<node>::reject(size_t time_point) {
	if (memo_time_point && *memo_time_point == time_point) {
		memo_time_point.reset();
		memo_raw_line.clear();
		memo_leaves.clear();
		memo_ok = false;
		memo_report = report{};
	}
	physical->reject(time_point);
}

// -----------------------------------------------------------------------------
// adt_member_input_stream
// -----------------------------------------------------------------------------

template <NodeType node>
std::shared_ptr<serialized_constant_input_stream>
	adt_member_input_stream<node>::rebuild()
{
	auto r = std::make_shared<adt_member_input_stream<node>>();
	r->reader = reader;
	r->path = path;
	return r;
}

template <NodeType node>
std::optional<std::string> adt_member_input_stream<node>::get(size_t time_point) {
	auto leaf = reader->leaf(time_point, path);
	if (leaf.has_value()) return std::move(leaf.value());
	// the stream interface answers nullopt; the cause waits for the
	// reader, which drains the pending report into its own error
	note_pending_report(std::move(leaf).report());
	return std::nullopt;
}

template <NodeType node>
std::optional<std::string> adt_member_input_stream<node>::get() {
	return get(next_time_point++);
}

template <NodeType node>
void adt_member_input_stream<node>::reject(size_t time_point) {
	reader->reject(time_point);
}

// -----------------------------------------------------------------------------
// adt_tuple_writer
// -----------------------------------------------------------------------------

template <NodeType node>
adt_tuple_writer<node>::adt_tuple_writer(
	std::unique_ptr<serialized_constant_output_stream> physical,
	const adt_stream_layout<node>& layout,
	const subtree_map<node, size_t>& outputs)
	: adt_tuple_writer(std::move(physical), layout)
{
	// Each plan builds new adapters. A missing member cannot arrive
	// later on this writer, even if a revision connects that member.
	connected = std::ranges::all_of(layout.components, [&](const auto& c) {
		return c.io_var && outputs.contains(c.io_var->get());
	});
}

template <NodeType node>
adt_tuple_writer<node>::adt_tuple_writer(
	std::unique_ptr<serialized_constant_output_stream> physical,
	const adt_stream_layout<node>& layout)
	: physical(std::move(physical)), layout(layout)
{
	for (const auto& c : layout.components) paths.insert(c.path);
}

template <NodeType node>
std::string adt_tuple_writer<node>::format(
	const std::map<std::vector<size_t>, std::string>& leaves) const
{
	adt_fmt_node root;
	for (const auto& comp : layout.components) {
		auto it = leaves.find(comp.path);
		const std::string& leaf = it != leaves.end() ? it->second : std::string{};
		adt_fmt_insert(root, comp.path, 0, leaf);
	}
	return adt_fmt_print(root);
}

template <NodeType node>
result<void> adt_tuple_writer<node>::collect(size_t time_point,
	const std::vector<size_t>& path, const std::string& leaf)
{
	result<void> r;
	// Completeness is judged by which PATHS have been collected, not by
	// rec.size() alone: a repeated collect() for the same (time_point,
	// path) -- an interpreter retry, a wiring bug, a spec writing the same
	// output var twice in one step -- must never overwrite the original
	// entry in place, since map::operator[] assignment keeps rec.size()
	// unchanged on an overwrite, leaving the record permanently one member
	// short of ever completing. A
	// repeat is treated as record corruption: report it (naming the
	// stream, path, and time point) and discard the ENTIRE pending record
	// for this time point -- no partial trust in a record one of whose
	// members has already proven unreliable, mirroring the reader's own
	// discipline (a duplicate key anywhere in a wire literal fails the
	// WHOLE parse, not just that key). Any components that had already
	// arrived for this time point are lost; if the genuinely-missing
	// member(s) arrive afterward, they start a FRESH record that -- having
	// lost the discarded contributions -- can only complete if every
	// component (including the one that just repeated) is collected again
	// from scratch; in the common case (each output stream calls collect()
	// exactly once per time point) that means the record for this time
	// point is never emitted, which is the intended fail-safe: better a
	// dropped step (reported) than a step written from stale data.
	// A foreign key must never count towards a complete record.
	if (!paths.contains(path)) {
		pending.erase(time_point);
		return r.with_error(code::invalid_argument,
			"unknown member of the tuple output stream",
			{{label::name, dict(layout.root_name_sid)},
			 {label::path, adt_path_str(path)},
			 {label::time_point, time_point}});
	}
	auto pit = pending.find(time_point);
	if (pit != pending.end() && pit->second.contains(path)) {
		pending.erase(pit);
		return r.with_error(code::runtime_error,
			"duplicate write to the tuple stream",
			{{label::name, dict(layout.root_name_sid) + "."
					+ adt_path_str(path)},
			 {label::time_point, time_point}});
	}
	if (!connected) return r.with_value();
	auto& rec = pending[time_point];
	rec[path] = leaf;
	if (rec.size() < layout.components.size())
		return r.with_value(); // still buffering
	std::string literal = format(rec);
	pending.erase(time_point);
	if (!physical->put(literal, time_point))
		return r.with_error(code::io_error,
			"failed to write to the tuple stream",
			{{label::name, dict(layout.root_name_sid)}});
	return r.with_value();
}

// -----------------------------------------------------------------------------
// adt_member_output_stream
// -----------------------------------------------------------------------------

template <NodeType node>
std::shared_ptr<serialized_constant_output_stream>
	adt_member_output_stream<node>::rebuild()
{
	auto r = std::make_shared<adt_member_output_stream<node>>();
	r->writer = writer;
	r->path = path;
	return r;
}

template <NodeType node>
bool adt_member_output_stream<node>::put(const std::string& value, size_t time_point) {
	auto collected = writer->collect(time_point, path, value);
	if (collected.has_value()) return true;
	// the stream interface answers false; the cause waits for the
	// writer, which drains the pending report into its own error
	note_pending_report(std::move(collected).report());
	return false;
}

template <NodeType node>
bool adt_member_output_stream<node>::put(const std::string& value) {
	return put(value, next_time_point++);
}

// -----------------------------------------------------------------------------
// ADT stream introspection helpers (member -> owning layout, wire-shaped hint)
// -----------------------------------------------------------------------------

template <NodeType node>
const adt_stream_layout<node>* find_adt_stream_for_member(
	const io_context<node>& ctx, tref var)
{
	using tau = tree<node>;
	for (const auto& [root_sid, layout] : ctx.adt_streams) {
		(void)root_sid;
		for (const auto& c : layout.components)
			if (tau::subtree_equals(c.io_var->get(), var)) return &layout;
	}
	return nullptr;
}

template <NodeType node>
void add_other_entries(const io_context<node>& ctx, trefs& vars) {
	if (ctx.adt_streams.empty()) return;
	subtree_map<node, size_t> named;
	for (tref v : vars) named.emplace(canonize<node>(v),
		tree<node>::get(v).get_ba_type());
	// The entries of one function follow each other in a layout. Their
	// paths differ in the last name alone.
	auto beside = [](const auto& a, const auto& b) {
		return a.entry && b.entry && a.path.size() == b.path.size()
			&& std::equal(a.path.begin(), a.path.end() - 1, b.path.begin());
	};
	for (const auto& [_, layout] : ctx.adt_streams) {
		if (layout.is_input) continue;
		const auto end = layout.components.end();
		for (auto at = layout.components.begin(); at != end; ) {
			const auto first = at++;
			at = std::find_if_not(at, end,
				[&](const auto& c) { return beside(*first, c); });
			const auto known = std::find_if(first, at, [&](const auto& c) {
				return named.contains(c.io_var->get()); });
			if (known == at) continue;
			const size_t type = named.at(known->io_var->get());
			for (auto c = first; c != at; ++c)
				if (tref v = c->io_var->get(); !named.contains(v))
					vars.push_back(build_out_var_at_n<node>(
						get_var_name<node>(v), 0, type));
		}
	}
}

template <NodeType node>
std::string adt_wire_hint(const adt_stream_layout<node>& layout) {
	adt_fmt_node root;
	for (const auto& c : layout.components)
		adt_fmt_insert(root, c.path, 0, std::string{});
	return adt_fmt_print(root);
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__IO_CONTEXT_TMPL_H__
