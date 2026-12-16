// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <sstream>

#if defined(_WIN32) && !defined(__CYGWIN__)
#include <io.h>
#else
#include <unistd.h>
#endif
#ifdef TAU_WASM_NODE_CLI
#include <emscripten.h>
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

/// @brief Read the spec file @p spec_file into @p src; "-" reads stdin.
///
/// `tau gen` and `tau compile` share it with the interpreter's own spec-file
/// path.
/// @param spec_file Path of the file, or "-" for stdin.
/// @param src Receives the whole content; untouched when the file cannot be
/// opened.
/// @return False when @p spec_file names a directory or cannot be opened.
bool read_spec_file(const std::string& spec_file, std::string& src) {
	if (spec_file == "-") {
		std::ostringstream oss;
		oss << std::cin.rdbuf(), src = oss.str();
		term::drop_utf8_bom(src);
		return true;
	}
	TAU_LOG_TRACE << "read_spec_file/spec_file: " << spec_file;
	// A directory opens, and on ext4 its end seeks to 2^63 - 1.
	std::error_code ec;
	if (std::filesystem::is_directory(spec_file, ec)) return false;
	std::ifstream ifs(spec_file, std::ios::binary | std::ios::ate);
	if (!ifs) return false;
	auto l = ifs.tellg();
	// A spec file's length fits streamsize, which is 32 bits on wasm32.
	auto len = static_cast<std::streamsize>(l);
	// A successfully opened file's tellg is non-negative; resize takes a size_t.
	src.resize(static_cast<size_t>(len));
	if (len > 0) ifs.seekg(0), ifs.read(&src[0], len);
	term::drop_utf8_bom(src);
	return true;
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
	string src;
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
		if (!read_spec_file(spec_file, src))
			return error("Cannot open file " + spec_file);
	}
	if (src.empty()) return finish(0);
	auto gi = tau_api::get_interpreter(src);
	if (!gi.has_value()) {
		// Only finish prints the timings, once and when requested.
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
	// a test hook that no option reads (ltl_aba_limits.h)
	if (!data_game_test_max_nodes_bad.empty())
		return error("TAU_TEST_DATA_GAME_MAX_NODES="
			+ data_game_test_max_nodes_bad + " is no count");

	vector<string> args;
	for (int i = 0; i < argc; i++) args.push_back(argv[i]);
	expand_attached_short_values(args);
	// The options repository keeps the last value of a repeated string
	// option, so a second -e would silently replace the first.
	if (count_evaluate_options(args) > 1)
		return error("-e/--evaluate may be given only once; separate "
			"several REPL commands with '.' in one -e");
	vector<char*> arg_ptrs;
	for (auto& a : args) arg_ptrs.push_back(a.data());
	// a command line never comes near INT_MAX words
	auto parsed = repo.parse_args(static_cast<int>(arg_ptrs.size()),
		arg_ptrs.data(), tau_args_config);
	parsed.print_pending();
	if (!parsed.has_value()) return 1;
	const parsed_args& pa = parsed.value();
	const string& cmd = pa.command;
	const vector<string>& files = pa.inputs;

	if (repo.get<bool>("help")) {
		// help prints current values as defaults
		(void) repo.reset_option("help");
		return repo.help(std::cout, cmd), 0;
	}
	if (repo.get<bool>("version"))
		return std::cout << full_version << "\n"
			<< "algebras: " << node_t::ba::types_joined() << "\n", 0;
	if (repo.get<bool>("license")) return std::cout << license, 0;

	tau_api::set_colors(repo.get<bool>("color"));
	auto sev = severity_codec{}.from_value(repo.value("severity"));
	sev.print_pending();
	if (!sev.has_value()) return 1;
	tau_api::set_severity(sev.value());
	tau_api::set_charvar(repo.get<bool>("charvar"));
	tau_api::set_highlighting(repo.get<bool>("highlighting"));
	tau_api::set_indenting(repo.get<bool>("indenting"));
	pretty_printer_all_types = repo.get<bool>("print-types");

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
		for (const auto& spec_file : files) {
			std::string src;
			if (!read_spec_file(spec_file, src))
				return error("Cannot open file: " + spec_file);
			if (src.empty())
				return error("Spec file is empty: " + spec_file);
			// A spec file names its own dir; stdin has no name, so it uses
			// the same `a` a compiler gives an unnamed input.
			if (repo.get<bool>("aiger")) {
				// spec.tau gives spec.aag; stdin gives a.aag
				std::string path = !out_dir.empty() ? out_dir
					: spec_file == "-" ? std::string("a.aag")
					: (spec_file.size() > 4 && spec_file.ends_with(".tau")
						? spec_file.substr(0, spec_file.size() - 4)
						: spec_file) + ".aag";
				auto circuit = tau_api::aiger(src);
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
				TAU_LOG_INFO << "generated: " << path;
				continue;
			}
			std::string dir = !out_dir.empty() ? out_dir
				: (spec_file == "-" ? "a.build" : spec_file + ".build");
			TAU_LOG_INFO << "tau " << cmd << ": " << spec_file;
			// the generation of each spec is one command under the limits
			auto res = within_limits([&] {
				return gen_spec<node_t>(src, dir, "program", cmd,
					repo.get<bool>("machine"));
			});
			if (!res.has_value()) {
				res.print();
				return 1;
			}
			// a success can carry warnings (why a --machine program
			// follows `run`, a demoted candidate)
			res.print_pending();
			TAU_LOG_INFO << "generated: " << res.value().exe_path;
		}
		return 0;
	}

	if (cmd == "import-tlsf") {
		if (files.size() != 1)
			return error("Usage: tau import-tlsf <spec.tlsf> [-o out.tau]");
		std::string text;
		if (!read_spec_file(files.front(), text))
			return error("Cannot open file: " + files.front());
		auto spec = tlsf_to_tau(text);
		if (!spec.has_value()) {
			spec.print();
			return 1;
		}
		const std::string out_file = repo.get<std::string>("output");
		if (out_file.empty()) {
			std::cout << spec.value();
			return 0;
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

		std::string src;
		if (!read_spec_file(spec_file, src))
			return error("Cannot open file: " + spec_file);
		if (src.empty()) return error("Spec file is empty: " + spec_file);

		// A spec with no extension is its own default output; never build a
		// spec over itself. Every build first removes the temporaries
		// <output>.tau-build, .tau-build.js and .tau-build.wasm and writes
		// one or two of them (run_compile_script): a spec named
		// controller.tau-build was deleted. A wasm build then writes
		// <output>.js and <output>.wasm, any other <output> itself. Paths
		// are compared as the file system resolves them, so a symbolic or
		// hard link to the spec, or a directory reached through a link, is
		// the spec too.
		if (spec_file != "-") {
			namespace fs = std::filesystem;
			auto same_file = [](const fs::path& a, const fs::path& b) {
				std::error_code ec;
				if (fs::exists(a, ec) && fs::exists(b, ec))
					return fs::equivalent(a, b, ec) && !ec;
				std::error_code ea, eb;
				auto ca = fs::weakly_canonical(a, ea);
				auto cb = fs::weakly_canonical(b, eb);
				return !ea && !eb && ca == cb;
			};
			std::vector<std::string> suffixes = { ".tau-build",
				".tau-build.js", ".tau-build.wasm" };
			if (wasm) suffixes.insert(suffixes.end(), { ".js", ".wasm" });
			else suffixes.insert(suffixes.begin(), "");
			for (const auto& suffix : suffixes) {
				const std::string path = out_exe + suffix;
				if (!same_file(spec_file, path)) continue;
				if (suffix.empty())
					return error("tau compile: the output path is the "
						"spec path: " + spec_file + " and " + out_exe
						+ "; pass -o <path> to name a different output");
				return error("tau compile: the build writes the spec path: "
					+ spec_file + " is the file " + path + " of the output "
					+ out_exe + "; pass -o <path> to name a different "
					"output");
			}
		}

		std::vector<std::string> configure_args;
		for (const auto& d : repo.get<option_list>("define"))
			configure_args.push_back("-D" + d);
		if (const auto g = repo.get<std::string>("generator"); !g.empty()) {
			configure_args.push_back("-G");
			configure_args.push_back(g);
		}
		TAU_LOG_INFO << "tau compile: " << spec_file;
		// the whole compilation is one command under the limits
		auto res = within_limits([&] {
			return compile_spec<node_t>(src, out_exe, build_dir,
				repo.get<std::string>("cxx"),
				repo.get<std::string>("preset"), configure_args,
				repo.get<std::string>("sdk-dir"),
				repo.get<bool>("machine"));
		});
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

	if (files.size() > 1)
		return error("exactly one spec file is expected");
	if (files.size()) {
		TAU_LOG_DEBUG << "Running the specification file: "
			<< files.front();
		return run_tau_spec(files.front());
	}

	repl_evaluator<TAU_PACK_BASE_BAS> re;
	const string e = repo.get<string>("evaluate");
	if (e.size()) {
		TAU_LOG_DEBUG << "Evaluating the REPL command: " << e;
		int quit = re.eval_whole(e).value_or(0);
		// -e is the whole input: a run it left waiting for a console
		// value gets none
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

/// @brief Entry point of the tau executable: tau_main, then end_process.
int main(int argc, char** argv) {
	return end_process(tau_main(argc, argv));
}
