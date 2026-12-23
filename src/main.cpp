// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <optional>
#include <sstream>

#if defined(_WIN32) && !defined(__CYGWIN__)
#include <io.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
// Where a spec is read from a descriptor, the reading waits for its next
// chunk no longer than the time limit leaves: a producer that is slow or
// never ends cannot hold tau past its limit. Elsewhere (Windows, WebAssembly)
// the limit is checked between chunks.
#if !(defined(_WIN32) && !defined(__CYGWIN__)) && !defined(__EMSCRIPTEN__)
#define TAU_SPEC_READ_POLLS
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#endif
#ifdef TAU_WASM_NODE_CLI
#include <emscripten.h>
#endif
// tau_main runs on a thread whose stack main() sizes (below). Windows
// links its own stack size (cmake/tau-common.cmake), wasm sets STACK_SIZE.
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#define TAU_MAIN_ON_OWN_STACK
#include <pthread.h>
#include <signal.h>
#include <sys/resource.h>
#endif

#include "tau_pack.h"

#ifdef DEBUG
// including nso_ba, sbf_ba and interpreter directly instead of
// #include "tau.h" to avoid error lines pointing to a generated tau.h
#include "boolean_algebras/nso_ba.h"
#include "boolean_algebras/variant_ba.h"
#include "base_ba_dispatcher.h"
#include "api.h"
#else
#	include "tau.h"
#endif // DEBUG
#include "cli_options.h"
#include "env_names.h"
#include "tlsf_import.h"
#include "repl_evaluator.h"
#include "typed_line_note.h"
#include "tau_compile.h"
#include "repl_history_file.h"
// a layered build instantiates the pack's templates in libTAU (-DTAU_PACK_SHARDS)
#include "pack_extern.h"

#undef LOG_CHANNEL_NAME
#define LOG_CHANNEL_NAME "main"

using namespace std;
using namespace idni;
using namespace idni::tau_lang;

using node_t = tau_lang::tau_pack::node_t;
using tau = tree<node_t>;
using tau_api = api<node_t>;
/// @brief Log @p s as an error.
/// @return 1, the exit status of a failed run.
int error(const string& s) { TAU_LOG_ERROR << "" << s; return 1; }

/// @brief The exit code of a command whose answer went to standard output:
/// 0 once the stream took it all, 1 when a full disk, a closed pipe or a
/// failing device refused part of it.
int stdout_status() {
	std::cout.flush();
	return std::cout ? 0 : error("Cannot write to standard output");
}

using limits_clock = limits_state::clock;

/// How the reading of a spec ended.
enum class read_end {
	/// at the end of the input
	done,
	/// at a read error, or the input could not be opened
	failed,
	/// at the deadline, before the end of the input
	deadline
};

#ifdef TAU_SPEC_READ_POLLS
/// @brief Reads the descriptor @p fd to its end into @p out, a chunk at a
/// time. Before each chunk it waits for input no later than @p deadline,
/// and stops there. A read error fails the whole reading, so a read that
/// fails partway never passes for a shorter spec.
read_end read_all(int fd, std::string& out,
	limits_clock::time_point deadline)
{
	out.clear();
	char buf[1 << 16];
	for (;;) {
		if (deadline != limits_clock::time_point::max()) {
			const auto now = limits_clock::now();
			if (now >= deadline) return read_end::deadline;
			const long long left = std::chrono::ceil<
				std::chrono::milliseconds>(deadline - now).count();
			pollfd p{};
			p.fd = fd;
			p.events = POLLIN;
			const int ready = ::poll(&p, 1,
				static_cast<int>(std::min<long long>(left, 60000)));
			if (ready < 0 && errno != EINTR) return read_end::failed;
			// nothing yet: check the deadline again
			if (ready <= 0) continue;
		}
		const ssize_t n = ::read(fd, buf, sizeof buf);
		if (n < 0) {
			if (errno == EINTR) continue;
			return read_end::failed;
		}
		if (n == 0) return read_end::done;
		out.append(buf, static_cast<size_t>(n));
	}
}
#else
/// @brief Reads @p in to its end into @p out, a chunk at a time, and stops
/// at the first chunk that starts after @p deadline. A read error fails the
/// whole reading, so a read that fails partway never passes for a shorter
/// spec.
read_end read_all(std::istream& in, std::string& out,
	limits_clock::time_point deadline)
{
	out.clear();
	char buf[1 << 16];
	for (;;) {
		if (deadline != limits_clock::time_point::max()
			&& limits_clock::now() >= deadline) return read_end::deadline;
		in.read(buf, sizeof buf);
		out.append(buf, static_cast<size_t>(in.gcount()));
		if (!in) break;
	}
	return in.bad() ? read_end::failed : read_end::done;
}
#endif

/// @brief Reads the text of @p spec_file ("-" for stdin) into @p src,
/// stopping at @p deadline.
read_end read_spec_text(const std::string& spec_file, std::string& src,
	limits_clock::time_point deadline)
{
#ifdef TAU_SPEC_READ_POLLS
	if (spec_file == "-") return read_all(STDIN_FILENO, src, deadline);
#else
	if (spec_file == "-") return read_all(std::cin, src, deadline);
#endif
	TAU_LOG_TRACE << "read_spec_file/spec_file: " << spec_file;
	// A directory opens, and on ext4 its end seeks to 2^63 - 1.
	std::error_code ec;
	if (std::filesystem::is_directory(spec_file, ec)) return read_end::failed;
	// Read to the end of the stream instead of sizing the file first: a pipe,
	// a process substitution or a /proc file cannot seek or reports size 0.
#ifdef TAU_SPEC_READ_POLLS
	const int fd = ::open(spec_file.c_str(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) return read_end::failed;
	const read_end end = read_all(fd, src, deadline);
	::close(fd);
	return end;
#else
	std::ifstream ifs(spec_file, std::ios::binary);
	if (!ifs) return read_end::failed;
	return read_all(ifs, src, deadline);
#endif
}

/// The text of a spec file, and how long reading it took.
struct spec_reading {
	/// The whole text, without a UTF-8 byte order mark; empty when the
	/// time limit stopped the reading.
	std::string src;
	/// False when the file names a directory, cannot be opened, or a read
	/// of it failed.
	bool read = false;
	/// Whether the reading took the whole time limit of the command.
	bool time_limit = false;
	/// The time the reading took, which counts in the time of the command
	/// that reads the spec (@ref limits_reading). When the reading took the
	/// whole time limit, at least that limit, so that the command starts
	/// with its time limit reached.
	limits_clock::duration took{};
};

/// @brief Read the spec file @p spec_file; "-" reads stdin.
///
/// `tau gen` and `tau compile` share it with the interpreter's own spec-file
/// path. The time of a command counts from when tau starts to read it: when
/// the spec is read for a command (@p for_command), the reading stops once
/// it has taken the time limit, and the caller charges the time it took to
/// the command (@ref limits_reading).
/// @param spec_file Path of the file, or "-" for stdin.
/// @param for_command Whether the spec is read for a command under the
/// limits.
spec_reading read_spec_file(const std::string& spec_file, bool for_command) {
	spec_reading r;
	const auto start = limits_clock::now();
	const std::chrono::seconds limit(static_cast<std::chrono::seconds::rep>(
		std::min(time_limit_param, time_limit_max)));
	const bool limited = for_command && time_limit_param != 0;
	const auto deadline = limited ? start + limit
		: limits_clock::time_point::max();
	const read_end end = read_spec_text(spec_file, r.src, deadline);
	r.took = limits_clock::now() - start;
	if (end == read_end::failed) {
		r.src.clear();
		return r;
	}
	r.read = true;
	// The command that reads the spec has no time left: what was read of
	// it is not its text.
	if (limited && (end == read_end::deadline || r.took >= limit)) {
		r.time_limit = true;
		r.took = std::max(r.took,
			std::chrono::duration_cast<limits_clock::duration>(limit));
		r.src.clear();
		return r;
	}
	term::drop_utf8_bom(r.src);
	return r;
}

/// @brief Whether the paths @p a and @p b name one file.
///
/// Paths are compared as the file system resolves them, so a symbolic or
/// hard link to a file, or a directory reached through a link, is that file
/// too. A path that does not exist yet is compared by its canonical name.
/// @return False when the paths differ or cannot be resolved.
bool same_file(const std::filesystem::path& a, const std::filesystem::path& b) {
	namespace fs = std::filesystem;
	std::error_code ec;
	if (fs::exists(a, ec) && fs::exists(b, ec))
		return fs::equivalent(a, b, ec) && !ec;
	std::error_code ea, eb;
	auto ca = fs::absolute(a, ea);
	auto cb = fs::absolute(b, eb);
	if (ea || eb) return false;
	ca = fs::weakly_canonical(ca, ea);
	cb = fs::weakly_canonical(cb, eb);
	return !ea && !eb && ca == cb;
}

/// @brief Whether standard input reads the existing regular file @p p, as
/// with `tau gen --aiger - < a.aag`. Always false where the file system
/// gives no identity for a descriptor.
bool stdin_is(const std::filesystem::path& p) {
#if defined(_WIN32) && !defined(__CYGWIN__)
	(void)p;
	return false;
#else
	struct stat in{}, file{};
	return ::fstat(0, &in) == 0 && S_ISREG(in.st_mode)
		&& ::stat(p.c_str(), &file) == 0
		&& in.st_dev == file.st_dev && in.st_ino == file.st_ino;
#endif
}

/// @brief Whether the input @p input ("-" for standard input) is @p path.
bool reads_from(const std::string& input, const std::filesystem::path& path) {
	return input == "-" ? stdin_is(path) : same_file(input, path);
}

/// @brief Split `-DNAME=VALUE` and `-GNinja` after the `compile` verb into
/// the option and its value, in place.
///
/// The cli table has no attached short-option value, and these are the
/// spellings `./dev preset` accepts. Arguments before `compile`, and every
/// argument when there is no `compile`, are left alone.
/// @param args The command line, argv[0] first; modified in place.
void expand_attached_short_values(std::vector<std::string>& args) {
	size_t start = args.size();
	for (size_t i = 1; i < args.size(); ++i)
		if (args[i] == "compile") { start = i + 1; break; }
	for (size_t i = start; i < args.size(); ++i) {
		const std::string& a = args[i];
		if (a.size() <= 2 || a[0] != '-' || (a[1] != 'D' && a[1] != 'G'))
			continue;
		// a aliases args[i]: keep the tail before the element is overwritten.
		std::string value = a.substr(2);
		args[i] = a.substr(0, 2);
		// i is a bounded index; the iterator offset is a difference_type.
		args.insert(args.begin() + static_cast<std::ptrdiff_t>(i + 1),
			std::move(value));
		++i;
	}
}

/// @brief Protect the value of each `-D` / `--define` after the `compile` verb
/// from the list parser of the options repository.
///
/// `define` is a list option, and a list text is split at its commas and
/// trimmed, so `-DCMAKE_CXX_FLAGS=-Wl,--gc-sections` would reach the configure
/// as the two defines `CMAKE_CXX_FLAGS=-Wl` and `--gc-sections`, and the
/// blanks at either end of a value would be lost. A define is one NAME=VALUE
/// per flag, so a value that the list parser would change is wrapped in the
/// double quotes it reads as one entry. A value that starts with `-` stays
/// as it is: it is an option, and the parser reports the missing value. One
/// that starts with `"` is already a quoted entry.
/// @param args The command line, argv[0] first, after
/// expand_attached_short_values; modified in place.
void quote_define_values(std::vector<std::string>& args) {
	auto quote = [](std::string& v) {
		const auto is_blank = [](char c) {
			return std::isspace(static_cast<unsigned char>(c)) != 0;
		};
		if (v.empty() || v[0] == '-' || v[0] == '"') return;
		if (v.find(',') == std::string::npos
			&& !is_blank(v.front()) && !is_blank(v.back())) return;
		std::string quoted = "\"";
		for (const char c : v) {
			if (c == '"' || c == '\\') quoted += '\\';
			quoted += c;
		}
		v = quoted + '"';
	};
	size_t start = args.size();
	for (size_t i = 1; i < args.size(); ++i)
		if (args[i] == "compile") { start = i + 1; break; }
	for (size_t i = start; i < args.size(); ++i) {
		if (args[i] == "-D" || args[i] == "--define") {
			if (i + 1 < args.size()) quote(args[++i]);
		} else if (args[i].rfind("--define=", 0) == 0) {
			std::string value = args[i].substr(9);
			quote(value);
			args[i] = "--define=" + value;
		}
	}
}

/// @brief Attach the command after `-e` / `--evaluate` to its option, as
/// `--evaluate=COMMAND`, when it starts with `-`.
///
/// `-` is the complement of a specification (`-(G(o1[t] = 1)) &&& ...`), and
/// the options repository would read such a command as an option and report
/// the value of `-e` missing. A blank, a parenthesis, a bracket or a brace
/// tells a command from an option: `-X` after `-e` stays an option.
/// @param args The command line, argv[0] first; modified in place.
void attach_evaluated_command(std::vector<std::string>& args) {
	for (size_t i = 1; i + 1 < args.size(); ++i) {
		if (args[i] == "--") break;
		if (args[i] != "-e" && args[i] != "--evaluate") continue;
		const std::string& command = args[i + 1];
		if (!command.starts_with('-')
			|| command.find_first_of(" \t\n([{") == std::string::npos)
		{
			++i;
			continue;
		}
		args[i] = "--evaluate=" + command;
		args.erase(args.begin() + static_cast<std::ptrdiff_t>(i + 1));
	}
}

/// @brief Count the `-e` / `--evaluate` options of the command line @p args.
///
/// A short bundle ending in `e` (`-He`) counts too. The word after each one
/// is its value, so a command that looks like an option is not counted.
/// @param args The command line, argv[0] first.
/// @return The number of evaluate options.
size_t count_evaluate_options(const std::vector<std::string>& args) {
	size_t n = 0;
	for (size_t i = 1; i < args.size(); ++i) {
		const std::string& a = args[i];
		if (a == "--") break;
		if (a.starts_with("--evaluate=")) { ++n; continue; }
		const bool bundle = a.size() >= 2 && a[0] == '-' && a[1] != '-'
			&& std::all_of(a.begin() + 1, a.end(), [](char c) {
				return std::isalpha(static_cast<unsigned char>(c)); });
		if (a == "--evaluate" || (bundle && a.back() == 'e')) ++n, ++i;
	}
	return n;
}

/// @brief Run the specification in @p spec_file with the interpreter until it
/// ends.
///
/// Prints the setup warnings before the run, and the benchmark report (in
/// plain text, to stderr) after it when `--benchmarks` is on. With `--quit`
/// the run ends when no input is left.
/// @param spec_file Path of the spec file, or "-" for stdin.
/// @return 0 when the file is empty or the run succeeded, 1 otherwise.
int run_tau_spec(string spec_file) {
	const bool benchmarks = idni::options().get<bool>("benchmarks");
	report rep;
	auto root = rep.open_if(benchmarks, "run");
	spec_reading spec;
	auto finish = [&](int code) -> int {
		// The root scope must be closed before the report is printed:
		// report::print() rejects a report with open scopes, whose elapsed
		// time is not yet written.
		root.close();
		// Benchmarks stay plain text: the parser's global TC colorizes
		// report::print() output unconditionally, which would corrupt a
		// piped or logged benchmark stream.
		if (benchmarks) {
			bool was_enabled = idni::TC.enabled;
			idni::TC.disable();
			rep.print(std::cerr);
			idni::TC.set(was_enabled);
		}
		return code;
	};
	{
		auto _ = rep.open_if(benchmarks, "reading input");
		spec = read_spec_file(spec_file, true);
		if (!spec.read) return error("Cannot open file " + spec_file);
	}
	if (!spec.time_limit && spec.src.empty()) {
		if (spec_file != "-")
			std::cerr << "Spec file is empty: " << spec_file << "\n";
		return finish(0);
	}
	// The setup of the run is the command that reads the spec: the reading
	// counts in its time, and a reading the time limit stopped answers that
	// limit.
	auto gi = [&] {
		limits_reading charged(spec.took);
		return tau_api::get_interpreter(spec.src);
	}();
	if (!gi.has_value()) {
		// Only finish prints the timings, once and when requested.
		prepare_for_print(gi.report());
		gi.print_pending(std::cerr);
		rep.append(std::move(gi).report());
		return finish(1);
	}
	auto& i = gi.value();
	// Its warnings come before the run; the report prints only with the
	// benchmarks, once the run ends.
	gi.report().print(idni::diagnostics::sinks{
		.error = {}, .warning = &std::cerr, .info = {} });
	rep.append(std::move(gi).report());
	bool quit_on_idle = idni::options().get<bool>("quit");
	// The warnings of a step print at the step; the benchmarks keep the
	// timings of every step for the report printed at the end.
	std::function<void(report&&)> step_report;
	if (benchmarks) step_report = [&rep](report&& step) {
		step.print_pending(idni::diagnostics::sinks{
			.error = {}, .warning = &std::cerr, .info = {} });
		rep.append(std::move(step));
	};
	auto run_ok = tau_api::run(i, quit_on_idle, step_report);
	prepare_for_print(run_ok.report());
	if (!run_ok.has_value()) run_ok.print_pending(std::cerr);
	rep.append(std::move(run_ok).report());
	const bool ok = run_ok.has_value() && run_ok.value();
	if (ok && quit_on_idle) TAU_LOG_INFO << "No more inputs provided."
		<< " Terminating.";
	return finish(ok ? 0 : 1);
}

/// @brief Log the REPL's welcome banner.
void welcome() {
	TAU_LOG_INFO << "Welcome to the " << full_version << " by IDNI AG.\n"
		<< "This product is protected by patents and copyright."
			" By using this product, you agree to the license terms."
			" To view the license run \"tau --license\".\n\n"
		<< "For documentation, open issues and reporting issues "
			"please visit https://github.com/IDNI/tau-lang/\n\n"
		<< "For built-in help, type \"help\" or \"help command\".\n\n";
}

// gcov's dump of the counters. Only a coverage build names it: its link has
// --coverage, which brings the runtime that defines it (libgcov, or the
// profile runtime of clang), and src/CMakeLists.txt defines TAU_COVERAGE there.
// Any other build has no definition, and Apple's linker refuses an undefined
// symbol even when it is declared weak.
#if defined(TAU_COVERAGE) && !defined(_WIN32) && defined(__GNUC__)
#define TAU_GCOV_DUMP
extern "C" void __gcov_dump(void);
#endif

// A build that checks at exit (the address sanitizer's leak check) or runs
// under node ends as usual.
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TAU_FULL_EXIT
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(__EMSCRIPTEN__)
#define TAU_FULL_EXIT
#endif

/// @brief Ends the process with @p code once its output is written.
///
/// A process in which a command reached a limit may hold a large store,
/// whose destruction at exit takes seconds after the answer: it ends
/// without the destructors of its static objects. tau_main returned first,
/// so the objects it made, the REPL and the files it writes among them,
/// are gone already.
int end_process(int code) {
#ifndef TAU_FULL_EXIT
	if (limit_reached_in_process()) {
		std::cout.flush(), std::cerr.flush(), std::clog.flush();
		std::fflush(nullptr);
#ifdef TAU_GCOV_DUMP
		__gcov_dump();
#endif
		std::_Exit(code);
	}
#endif
	return code;
}

/// @brief What to write instead of the refused command line @p args: the
/// names like an option that does not exist, how a command of the REPL is
/// given to tau, or "".
std::string command_line_hint(const options_repository& repo,
	const vector<string>& args)
{
	// the text of `-e` is no argument of its own
	auto text_of_e = [&args](size_t i) {
		return args[i - 1] == "-e" || args[i - 1] == "--evaluate"; };
	for (size_t i = 1; i < args.size() && args[i] != "--"; ++i) {
		const string& a = args[i];
		if (text_of_e(i) || !a.starts_with("--")) continue;
		const string name = a.substr(2, a.find('=') - 2);
		if (repo.find(name)) continue;
		auto known = repo.names();
		std::ranges::sort(known);
		return unknown_option_hint(name, known, "tau --help");
	}
	for (size_t i = 1; i < args.size(); ++i) {
		const string& a = args[i];
		if (text_of_e(i) || a.starts_with("-")) continue;
		// `tau run spec.tau`, `tau sat "x = 0"`
		if (std::ranges::find(repl_command_words, a)
			!= repl_command_words.end())
				return "`" + a + "` is a command of the REPL, which `tau -e "
					"\"" + a + " ...\"` runs; `tau FILE` runs the "
					"specification in a file";
		// a word behind an option may be its value (`--time-limit 5`)
		if (!args[i - 1].starts_with("-")) break;
	}
	return {};
}

// TODO (MEDIUM) add command to read input file,...
/// @brief The work of the tau executable.
///
/// Declares the options, loads the environment and parses the command line
/// with the options repository, then runs one of: the `gen` / `codegen` or
/// `compile` verb, the given spec file, the `--evaluate` REPL command, or the
/// interactive REPL (FTXUI unless `--legacy-repl`).
/// @return The exit status: 0 on success, 1 on an error; for `--evaluate`,
/// the REPL's code (0 done, 1 quit or error with error-quits).
int tau_main(int argc, char** argv) {
	if (int rc = bounded_child_main(argc, argv); rc >= 0) return rc;
	enable_bounded_children();
	auto& repo = idni::options();
	auto init = tau_init<node_t>();
	init.print_pending();
	if (!init.has_value()) return 1;
	auto declared = declare_program_options(repo, tau_cli_option_set,
		tau_surfaces);
	declared.print_pending();
	if (!declared.has_value()) return 1;
	auto env = repo.load_env("TAU_");
	env.print_pending();
	if (!env.has_value()) return 1;
	misspelled_option_variables(repo, "TAU_").print_pending();
	// test hooks that no option reads (ltl_aba_limits.h)
	if (!data_game_test_max_nodes_bad.empty())
		return error("TAU_TEST_DATA_GAME_MAX_NODES="
			+ data_game_test_max_nodes_bad + " is no count");
	if (!data_game_test_no_formulas_bad.empty())
		return error("TAU_TEST_DATA_GAME_NO_FORMULAS="
			+ data_game_test_no_formulas_bad + " is neither 0 nor 1");

	vector<string> args;
	for (int i = 0; i < argc; i++) args.push_back(argv[i]);
	expand_attached_short_values(args);
	quote_define_values(args);
	attach_evaluated_command(args);
	vector<char*> arg_ptrs;
	for (auto& a : args) arg_ptrs.push_back(a.data());
	// a command line never comes near INT_MAX words
	auto parsed = repo.parse_args(static_cast<int>(arg_ptrs.size()),
		arg_ptrs.data(), tau_args_config);
	// a rejected API key is not echoed
	redact_secret_option_values(parsed.report());
	parsed.print_pending();
	if (!parsed.has_value()) {
		if (const std::string hint = command_line_hint(repo, args);
			!hint.empty()) std::cerr << "hint: " << hint << "\n";
		return 1;
	}
	// The options repository keeps the last value of a repeated string
	// option, so a second -e would silently replace the first. The count
	// reads the words as written, so it is taken only of a command line
	// the repository accepted: a mistyped option (`-license`) is reported
	// as what it is, not as a second -e.
	if (count_evaluate_options(args) > 1)
		return error("-e/--evaluate may be given only once; separate "
			"several REPL commands with '.' in one -e");
	const parsed_args& pa = parsed.value();
	const string& cmd = pa.command;
	const vector<string>& files = pa.inputs;

	if (repo.get<bool>("help")) {
		// help prints current values as defaults
		(void) repo.reset_option("help");
		std::ostringstream text;
		repo.help(text, cmd);
		std::cout << retired_options_apart(text.str());
		return stdout_status();
	}
	if (repo.get<bool>("version")) {
		std::cout << full_version << "\n"
			<< "algebras: " << node_t::ba::types_joined() << "\n";
		return stdout_status();
	}
	if (repo.get<bool>("license")) {
		std::cout << license;
		return stdout_status();
	}

	tau_api::set_colors(repo.get<bool>("color"));
	auto sev = severity_codec{}.from_value(repo.value("severity"));
	sev.print_pending();
	if (!sev.has_value()) return 1;
	tau_api::set_severity(sev.value());
	tau_api::set_charvar(repo.get<bool>("charvar"));
	tau_api::set_highlighting(repo.get<bool>("highlighting"));
	tau_api::set_indenting(repo.get<bool>("indenting"));
	pretty_printer_all_types = repo.get<bool>("print-types");

	// -e is the whole input: next to a file or a verb it would be dropped
	// without a word, so the command line is refused instead.
	const bool evaluate_given = std::ranges::any_of(pa.values,
		[](const auto& v) { return v.first == "evaluate"; });
	if (evaluate_given && (!cmd.empty() || !files.empty()))
		return error("-e/--evaluate takes the whole input and cannot be "
			"combined with a specification file or a command");

	// An output option given with an empty value names no path: the
	// default destination is chosen by leaving the option out, not by a
	// script whose path variable is empty. The options are read as texts
	// below, where an empty text means "not given", so it is looked for
	// among the values the command line gave (-o is the same option).
	for (const auto& [name, value] : pa.values)
		if ((name == "output" || name == "output-dir")
			&& std::holds_alternative<std::string>(value)
			&& std::get<std::string>(value).empty())
			return error("--" + name + " is given an empty path; "
				"leave the option out for the default output");

	if (cmd == "gen" || cmd == "codegen") {
		if (files.empty())
			return error("Usage: tau " + cmd + " <spec.tau>... [-o out_dir]");
		size_t dash_count = 0;
		for (const auto& f : files) if (f == "-") ++dash_count;
		if (dash_count > 1)
			return error("tau " + cmd + ": '-' reads the spec from stdin "
				"and may appear only once");
		const std::string out_dir = repo.get<std::string>("output-dir");
		if (!out_dir.empty() && files.size() > 1)
			return error("tau " + cmd + ": -o names one output "
				"directory, but several spec files were given");
		const bool aiger = repo.get<bool>("aiger");
		// spec.tau gives spec.aag or the directory spec.tau.build; stdin
		// gives a.aag or a.build
		auto output_path = [&](const std::string& file) {
			if (!out_dir.empty()) return out_dir;
			if (!aiger)
				return file == "-" ? std::string("a.build") : file + ".build";
			if (file == "-") return std::string("a.aag");
			return (file.size() > 4 && file.ends_with(".tau")
				? file.substr(0, file.size() - 4) : file) + ".aag";
		};
		const std::string what = aiger ? "circuits" : "programs";
		// Check the whole batch before writing the first output. Its
		// default name can be the input of a later command in the batch,
		// and two inputs can name one output.
		{
			std::vector<std::string> outputs;
			for (const auto& file : files) {
				const auto path = output_path(file);
				for (const auto& input : files)
					if (reads_from(input, path))
						return error("tau " + cmd + ": the output path is "
							"the spec path: " + input + " and " + path
							+ ". Choose a different output path");
				for (const auto& output : outputs)
					if (same_file(output, path))
						return error("tau " + cmd + ": two " + what
							+ " have the same output path: " + path);
				outputs.push_back(path);
			}
		}
		// --aiger writes the circuit and no program, so a machine table is
		// never built: a request that is not met is reported, not dropped.
		if (aiger && repo.get<bool>("machine"))
			TAU_LOG_WARNING << "tau " << cmd << ": --machine is ignored "
				"with --aiger: the AIGER circuit is written and no "
				"machine program";
		std::vector<std::string> written;
		for (const auto& spec_file : files) {
			// the generation of each spec is one command under the limits,
			// whose time counts from when its spec starts to be read
			const spec_reading spec = read_spec_file(spec_file, true);
			if (!spec.read)
				return error("Cannot open file: " + spec_file);
			if (!spec.time_limit && spec.src.empty())
				return error("Spec file is empty: " + spec_file);
			const std::string& src = spec.src;
			// A spec file names its own dir; stdin has no name, so it uses
			// the same `a` a compiler gives an unnamed input.
			const std::string path = output_path(spec_file);
			// Once an output exists, equivalent also sees spelling
			// differences on a case-insensitive volume.
			for (const auto& prior : written)
				if (same_file(path, prior))
					return error("tau " + cmd + ": two " + what
						+ " have the same output path: " + path);
			// the command that opens next takes the reading; a reading the
			// time limit stopped makes it answer that limit at once
			limits_reading charged(spec.took);
			if (aiger) {
				auto circuit = tau_api::aiger(src);
				prepare_for_print(circuit.report());
				if (!circuit.has_value()) {
					circuit.print();
					return 1;
				}
				circuit.print_pending();
				// a refused write shows only once the file is closed
				std::ofstream aag(path);
				aag << circuit.value();
				aag.close();
				if (!aag) return error("Cannot write file: " + path);
				written.push_back(path);
				TAU_LOG_INFO << "generated: " << path;
				continue;
			}
			const std::string& dir = path;
			TAU_LOG_INFO << "tau " << cmd << ": " << spec_file;
			auto res = within_limits([&] {
				return gen_spec<node_t>(src, dir, "program", cmd,
					repo.get<bool>("machine"));
			});
			prepare_for_print(res.report());
			if (!res.has_value()) {
				res.print();
				return 1;
			}
			// a success can carry warnings (why a --machine program
			// follows `run`, a demoted candidate)
			res.print_pending();
			written.push_back(dir);
			TAU_LOG_INFO << "generated: " << res.value().exe_path;
		}
		return 0;
	}

	if (cmd == "import-tlsf") {
		if (files.size() != 1)
			return error("Usage: tau import-tlsf <spec.tlsf> [-o out.tau]");
		// the import is no command under the limits
		const spec_reading tlsf = read_spec_file(files.front(), false);
		if (!tlsf.read)
			return error("Cannot open file: " + files.front());
		const std::string& text = tlsf.src;
		const std::string out_file = repo.get<std::string>("output");
		if (!out_file.empty() && reads_from(files.front(), out_file))
			return error("tau import-tlsf: the output path is the "
				"input path: " + files.front() + " and " + out_file
				+ ". Choose a different output path");
		auto spec = tlsf_to_tau(text);
		if (!spec.has_value()) {
			spec.print();
			return 1;
		}
		if (out_file.empty()) {
			std::cout << spec.value();
			return stdout_status();
		}
		std::ofstream out(out_file);
		out << spec.value();
		out.close();
		if (!out) return error("Cannot write file: " + out_file);
		return 0;
	}

	if (cmd == "compile") {
		if (files.empty())
			return error("Usage: tau compile <spec.tau> [-o out_exe] "
				"[--preset <name>] [-D NAME=VALUE]... [-G <gen>]");
		if (files.size() > 1)
			return error("tau compile: exactly one spec file is expected");
		std::string spec_file = files.front();
		std::string out_exe = repo.get<std::string>("output");
		std::string build_dir;
		const std::string preset = repo.get<std::string>("preset");
		std::string platform;
		if (!preset.empty())
			if (auto pl = compile_detail::preset_platform(preset);
				pl.has_value()) platform = pl.value();
		const bool wasm = platform.find("wasm") != std::string::npos;
#ifdef _WIN32
		const bool windows_host = true;
#else
		const bool windows_host = false;
#endif
		// Windows runs a program by its name only with .exe, which gcc
		// appends to an output named without an extension there
		const bool windows = !wasm && (windows_host
			|| platform.find("-w64") != std::string::npos
			|| platform.find("-msvc") != std::string::npos);
		const bool named = !out_exe.empty();
		if (spec_file == "-") {
			// gcc's names for an input read from stdin: a.out (a.exe on
			// Windows) beside a.build/.
			if (!named) {
				out_exe = windows ? "a.exe" : "a.out";
				build_dir = "a.build";
			} else build_dir = out_exe + ".build";
		} else {
			if (!named) {
				std::filesystem::path p(spec_file);
				out_exe = (p.parent_path() / p.stem()).string();
			}
			build_dir = spec_file + ".build";
		}
		if (windows && !std::filesystem::path(out_exe).has_extension())
			out_exe += ".exe";

		// the compilation is one command under the limits, whose time counts
		// from when its spec starts to be read
		const spec_reading spec = read_spec_file(spec_file, true);
		if (!spec.read) return error("Cannot open file: " + spec_file);
		if (!spec.time_limit && spec.src.empty())
			return error("Spec file is empty: " + spec_file);
		const std::string& src = spec.src;

		// A spec with no extension is its own default output; never build a
		// spec over itself. Keep the reservation of the legacy temporary
		// names, including controller.tau-build. A wasm build writes
		// <output>.js and <output>.wasm, any other <output> itself. Paths
		// are compared as the file system resolves them, so a symbolic or
		// hard link to the spec, or a directory reached through a link, is
		// the spec too. Standard input is the spec when it is the regular
		// file about to be replaced, as with `tau compile - < a.out`.
		std::vector<std::string> suffixes = { ".tau-build",
			".tau-build.js", ".tau-build.wasm" };
		if (wasm) suffixes.insert(suffixes.end(), { ".js", ".wasm" });
		else suffixes.insert(suffixes.begin(), "");
		for (const auto& suffix : suffixes) {
			const std::string path = out_exe + suffix;
			if (!reads_from(spec_file, path)) continue;
			if (suffix.empty())
				return error("tau compile: the output path is the "
					"spec path: " + spec_file + " and " + out_exe
					+ "; pass -o <path> to name a different output");
			return error("tau compile: the build writes the spec path: "
				+ spec_file + " is the file " + path + " of the output "
				+ out_exe + "; pass -o <path> to name a different "
				"output");
		}

		std::vector<std::string> configure_args;
		for (const auto& d : repo.get<option_list>("define"))
			configure_args.push_back("-D" + d);
		if (const auto g = repo.get<std::string>("generator"); !g.empty()) {
			configure_args.push_back("-G");
			configure_args.push_back(g);
		}
		TAU_LOG_INFO << "tau compile: " << spec_file;
		// the whole compilation is one command under the limits; it takes
		// the reading, and a reading the time limit stopped makes it answer
		// that limit at once
		limits_reading charged(spec.took);
		auto res = within_limits([&] {
			return compile_spec<node_t>(src, out_exe, build_dir,
				repo.get<std::string>("cxx"),
				repo.get<std::string>("preset"), configure_args,
				repo.get<std::string>("sdk-dir"),
				repo.get<bool>("machine"));
		});
		prepare_for_print(res.report());
		if (!res.has_value()) {
			res.print();
			return 1;
		}
		res.print_pending();
		TAU_LOG_INFO << "compiled: " << res.value().exe_path;
		return 0;
	}

	// Rule counting piggybacks on the benchmarks flag: both paths below
	// (file spec and REPL) read it from the same "benchmarks" option.
	rule_counting = repo.get<bool>("benchmarks");
	fixpoint_lines_on = repo.get<bool>("benchmarks");

	if (files.size() > 1)
		return error("exactly one spec file is expected");
	if (files.size()) {
		TAU_LOG_DEBUG << "Running the specification file: "
			<< files.front();
		return run_tau_spec(files.front());
	}

	repl_evaluator<TAU_PACK_BASE_BAS> re;
	const string e = repo.get<string>("evaluate");
	// an empty -e is an empty input, not a missing -e: it evaluates nothing
	if (evaluate_given && e.empty()) return 0;
	if (e.size()) {
		TAU_LOG_DEBUG << "Evaluating the REPL command: " << e;
		// -e is the whole input and reads no console value: a run that
		// waits for one ends after its command (eval_whole), and one left
		// by any other path when the input ends (end_input)
		int quit = re.eval_whole(e, false).value_or(0);
		if (quit == 0) quit = re.end_input(false).value_or(0);
		return quit == 1 ? re.exit_code() : quit;
	}
	TAU_LOG_DEBUG << "No file or command given, starting the REPL";
	// A REPL writing to a terminal is the one place colors are on by
	// default; a --color on the command line or TAU_COLOR still decides.
#if defined(_WIN32) && !defined(__CYGWIN__)
	const bool terminal = _isatty(_fileno(stdout));
#elif defined(TAU_WASM_NODE_CLI)
	// Emscripten's isatty is true for its stdout even when node writes to
	// a pipe, so node answers.
	const bool terminal = EM_ASM_INT({
		return (typeof process !== 'undefined' && process.stdout
			&& process.stdout.isTTY) ? 1 : 0; });
#else
	const bool terminal = isatty(STDOUT_FILENO);
#endif
	if (terminal && std::ranges::none_of(pa.values,
			[](const auto& v) { return v.first == "color"; })
		&& !std::getenv("TAU_COLOR"))
	{
		auto on = repo.set_text("color", "true");
		on.print_pending();
	}
#if defined(_WIN32) && !defined(__CYGWIN__)
	const bool typed = _isatty(_fileno(stdin));
#else
	const bool typed = isatty(STDIN_FILENO);
#endif
	// Only a session typed at a terminal keeps a history: a piped stdin
	// neither reads nor grows the file (an empty path opens no file), and
	// the file keeps its newest entries.
	const string history = typed ? ".tau_history" : "";
	if (typed) trim_history_file(history, repl_history_max_entries);
	welcome();
#ifdef TAU_PARSER_HAS_FTXUI
	bool use_ftxui = !repo.get<bool>("legacy-repl");
#ifdef TAU_WASM_NODE_CLI
	// repl_ftxui runs interactive under Emscripten whatever stdin is, and
	// waits forever after the first line of a piped stdin.
	if (!typed) use_ftxui = false;
#endif
	if (use_ftxui) {
		repl_ftxui<decltype(re)> rftx(re, "tau> ", history);
		re.reprompt();
		const int rc = rftx.run();
		// a command a piped input left incomplete at its end; one typed
		// at the terminal was abandoned
		if (!rc && !typed) re.end_input();
		return rc ? rc : re.exit_code();
	}
#endif
	repl<decltype(re)> r(re, "tau> ", history);
	re.reprompt();
	const int rc = r.run();
	if (!rc && !typed) re.end_input();
	return rc ? rc : re.exit_code();

}

#ifdef TAU_MAIN_ON_OWN_STACK
// The stack tau_main runs on. Reading a formula takes a native stack frame
// per level of its nesting in walks of the parser library, its extraction of
// the parse tree from the forest (forest::_traverse) among them, so the
// stack bounds how deep a formula the user writes may nest. The 8 MiB of a
// main thread ended a formula in 10000 nested negations with SIGSEGV before
// any answer. 1 GiB takes formulas a hundred times as deep; it is address
// space only, of which a command touches the pages its depth reaches. Under
// an address-space limit (ulimit -v) the stack takes an eighth of it at most,
// so that the reservation does not take the memory a command may use.
inline constexpr size_t tau_main_stack_bytes = size_t{ 1 } << 30;

/// The arguments and the exit status of tau_main on its own thread.
struct tau_main_call {
	int argc;
	char** argv;
	int rc;
};

/// The start routine of the thread that runs tau_main.
void* tau_main_thread(void* p) {
	auto& call = *static_cast<tau_main_call*>(p);
	call.rc = tau_main(call.argc, call.argv);
	return nullptr;
}

/// @brief Runs tau_main on a thread with a stack of up to
/// @ref tau_main_stack_bytes and waits for it.
/// @return Its exit status; nullopt when the main thread may grow as far
/// (a 32-bit process, or a stack limit the user raised that far) or the
/// thread could not be made, and tau_main is to run on the main thread.
std::optional<int> tau_main_on_own_stack(int argc, char** argv) {
	if constexpr (sizeof(void*) < 8) return std::nullopt;
	size_t bytes = tau_main_stack_bytes;
	struct rlimit lim{};
	if (::getrlimit(RLIMIT_AS, &lim) == 0 && lim.rlim_cur != RLIM_INFINITY
		&& lim.rlim_cur / 8 < bytes)
		// a multiple of 64 KiB, so of the page size, as macOS requires
		bytes = static_cast<size_t>(lim.rlim_cur / 8) & ~size_t{ 0xffff };
	if (::getrlimit(RLIMIT_STACK, &lim) == 0
		&& (lim.rlim_cur == RLIM_INFINITY || lim.rlim_cur >= bytes))
		return std::nullopt;
	pthread_attr_t attr;
	if (::pthread_attr_init(&attr) != 0) return std::nullopt;
	tau_main_call call{ argc, argv, 1 };
	pthread_t worker{};
	const bool started = ::pthread_attr_setstacksize(&attr, bytes) == 0
		&& ::pthread_create(&worker, &attr, &tau_main_thread, &call) == 0;
	::pthread_attr_destroy(&attr);
	if (!started) return std::nullopt;
	// The thread took the signal mask it was made with. Blocked in this
	// thread, which only waits, a signal sent to the process (Ctrl-C,
	// SIGTERM) goes to the threads of the work, as it went to the main
	// thread when that did the work: a blocking read is interrupted as before.
	sigset_t all;
	(void) sigfillset(&all);
	::pthread_sigmask(SIG_BLOCK, &all, nullptr);
	::pthread_join(worker, nullptr);
	return call.rc;
}
#endif

/// @brief Entry point of the tau executable: tau_main, on a thread of its
/// own stack where there is one, then end_process.
int main(int argc, char** argv) {
#ifdef TAU_MAIN_ON_OWN_STACK
	if (const auto rc = tau_main_on_own_stack(argc, argv))
		return end_process(*rc);
#endif
	return end_process(tau_main(argc, argv));
}
