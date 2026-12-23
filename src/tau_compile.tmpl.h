// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TAU_COMPILE_TMPL_H__
#define __IDNI__TAU__TAU_COMPILE_TMPL_H__

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

#include "cpp_codegen.h"
#include "definitions.h"
#include "ltl_aba_limits.h"
#include "self_exe_path.h"
#include "tau_artifact_template.h"
#include "tau_pack.h"
#include "utility/escapes.h"

namespace idni::tau_lang {

namespace compile_detail {

// Marks a directory `tau gen` owns, so a later run may write into it and a
// non-empty directory from something else is refused instead of overwritten.
inline constexpr const char* artifact_marker_file = ".tau-artifact";

// RAII: clears definitions<Node>'s process-wide rule table, I/O context and
// type scope for the guard's lifetime and restores the prior state on
// destruction, so a compile starts from and leaves behind a clean type scope.
template <NodeType Node>
struct scoped_clean_definitions {
	scoped_clean_definitions()
		: defs(definitions<Node>::instance()), saved(defs.save()) {
		defs.clear();
	}
	~scoped_clean_definitions() { defs.restore(std::move(saved)); }
	scoped_clean_definitions(const scoped_clean_definitions&) = delete;
	scoped_clean_definitions& operator=(const scoped_clean_definitions&) = delete;
private:
	definitions<Node>& defs;
	typename definitions<Node>::snapshot saved;
};

// An SDK directory always holds TauConfig.cmake; probing only that file keeps
// a directory that merely exists from reading as an SDK.
inline bool has_sdk_config(const std::filesystem::path& dir) {
	std::error_code ec;
	bool found = std::filesystem::exists(dir / "TauConfig.cmake", ec);
	return found && !ec;
}

// The artifact CMakeLists text, from the template compiled into tau, with the
// executable target name substituted. One source of the text for the writer
// and a test that checks the emitted contract.
inline std::string artifact_cmake_text(const std::string& exe_name) {
	std::string text(tau_artifact_cmake_template);
	const std::string placeholder = "@TAU_ARTIFACT_EXE_NAME@";
	for (size_t pos = text.find(placeholder); pos != std::string::npos; ) {
		text.replace(pos, placeholder.size(), exe_name);
		pos = text.find(placeholder, pos + exe_name.size());
	}
	return text;
}

// Writes the artifact CMakeLists from the template compiled into tau,
// substituting the executable target name. The template is one source
// (cmake/tau-artifact-CMakeLists.txt.in), so an installed SDK and the emitted
// artifact state the same build contract.
inline result<bool> write_artifact_cmake(
	const std::string& out_dir, const std::string& exe_name,
	const std::string& verb)
{
	result<bool> r;
	namespace fs = std::filesystem;
	std::ofstream out(fs::path(out_dir) / "CMakeLists.txt");
	if (!out) return r.with_error(code::io_error,
		verb + ": cannot write CMakeLists.txt in " + out_dir);
	out << artifact_cmake_text(exe_name);
	out.close();
	if (!out) return r.with_error(code::io_error,
		verb + ": cannot write CMakeLists.txt in " + out_dir);
	return r.with_value(true);
}

// Writes one compiled-in artifact file. A failed write is the one failure the
// caller can act on, so both the open and the close are checked.
inline result<bool> write_artifact_text(const std::filesystem::path& path,
	std::string_view text, const std::string& verb)
{
	result<bool> r;
	std::ofstream out(path);
	if (!out) return r.with_error(code::io_error,
		verb + ": cannot write " + path.string());
	// the text fits in the stream's buffer, so a refused write shows
	// only once the file is closed
	out << text;
	out.close();
	if (!out) return r.with_error(code::io_error,
		verb + ": cannot write " + path.string());
	return r.with_value(true);
}

// Writes the artifact's preset files from the copies compiled into tau:
// CMakePresets.json, the platforms.json its include names, and the toolchain
// file that names. The artifact therefore carries no path of the machine that
// ran `gen`: the box is found at configure time, in CMakeLists.txt.
inline result<bool> write_artifact_presets(const std::string& out_dir,
	const std::string& verb) {
	namespace fs = std::filesystem;
	result<bool> r;
	fs::path dir(out_dir);
	std::error_code ec;
	fs::create_directories(dir / "cmake" / "toolchains", ec);
	if (ec) return r.with_error(code::io_error,
		verb + ": cannot create " + (dir / "cmake" / "toolchains").string()
		+ ": " + ec.message());
	TAU_TRY(bool presets_written, write_artifact_text(
		dir / "CMakePresets.json", tau_artifact_presets_json, verb));
	(void)presets_written;
	TAU_TRY(bool platforms_written, write_artifact_text(
		dir / "platforms.json", tau_platforms_json, verb));
	(void)platforms_written;
	// The toolchain files platforms.json names, `_toolchain-mingw` and
	// `_toolchain-arm64`.
	TAU_TRY(bool toolchain_written, write_artifact_text(
		dir / "cmake" / "toolchains" / "mingw-w64-x86_64.cmake",
		tau_mingw_toolchain, verb));
	(void)toolchain_written;
	TAU_TRY(bool arm64_written, write_artifact_text(
		dir / "cmake" / "toolchains" / "aarch64-linux-gnu.cmake",
		tau_aarch64_toolchain, verb));
	(void)arm64_written;
	return r.with_assert_check_value(true);
}

// The Emscripten loader asks for the module it was linked with, by name:
// the artifact target is always `program`, so it names `program.wasm`.
// Installing the pair under another name must name the module there as well,
// or the loader looks for a file that is not beside it. Returns `loader` with
// every `program.wasm` replaced by `<name>.wasm`; `name` is written as the
// inside of a JavaScript string, whichever quote the loader uses.
inline std::string retarget_wasm_loader(std::string loader,
	const std::string& name)
{
	if (name == "program") return loader;
	std::string escaped;
	for (char c : name) {
		if (c == '\\' || c == '\'' || c == '"') escaped.push_back('\\');
		if (c == '\n') escaped += "\\n";
		else if (c == '\r') escaped += "\\r";
		else escaped.push_back(c);
	}
	const std::string from = "program.wasm", to = escaped + ".wasm";
	for (size_t at = 0; (at = loader.find(from, at)) != std::string::npos;
		at += to.size())
		loader.replace(at, from.size(), to);
	return loader;
}

// Runs the SDK's build script through the portable process helper. The script
// writes configure.log and build.log into the artifact directory and prints
// the failing stage; its exit code is the verdict. The check that out_exe
// exists only catches a script that reported success without copying. The
// script output goes to compile.log there, and a failure reports its end.
// `native` selects the running tau's own build over a platform preset;
// `target_sdk`, when not empty, is the SDK the configure resolves from.
// The build has no limit of its own: spawn_capture ends the script, and
// throws limit_reached, when the command reaches its time or memory limit.
// Returns the program path: out_exe, or out_exe.js for a wasm build.
inline result<std::string> run_compile_script(const std::string& sdk_dir,
	const std::string& artifact_dir, const std::string& out_exe,
	const std::string& cxx, const std::string& preset,
	const std::vector<std::string>& extra_args, const std::string& target_sdk,
	bool native)
{
	result<std::string> r;
	namespace fs = std::filesystem;
	fs::path script = fs::path(sdk_dir) / "cmake" / "tau-compile.cmake";
	std::error_code ec;
	if (!fs::exists(script, ec) || ec)
		return r.with_error(code::not_found,
			"compile: the SDK has no cmake/tau-compile.cmake at " + sdk_dir);

	// The script reads TAU_EXTRA_ARGS as a cmake list, so a -G <gen> pair and
	// each -D item arrive as separate elements, and a `;` inside one stays
	// in it escaped.
	std::string joined;
	for (const auto& a : extra_args) {
		if (!joined.empty()) joined.push_back(';');
		for (char c : a) {
			if (c == ';') joined.push_back('\\');
			joined.push_back(c);
		}
	}

	// Keep the program beside the destination: the SDK also copies the
	// Windows runtime DLLs to this directory. Reserve all three names
	// exclusively since a preset can produce either a program or a pair.
	// Only remove files this invocation created.
	const auto parent = fs::path(out_exe).parent_path();
	if (!parent.empty()) fs::create_directories(parent, ec);
	if (ec) return r.with_error(code::io_error,
		"compile: cannot create the output directory",
		{{label::path, parent.string()}});
	struct temporary_files {
		std::vector<std::string> owned;
		void clear() {
			std::error_code ignored;
			for (const auto& p : owned)
				if (!p.empty()) fs::remove(p, ignored);
			owned.clear();
		}
		~temporary_files() { clear(); }
	} stage;
	auto& temps = stage.owned;
	for (size_t i = 0; ; ++i) {
		const auto base = out_exe + ".tau-build." + std::to_string(i);
		for (const auto* suffix : { "", ".js", ".wasm" }) {
			const auto name = base + suffix;
			auto* file = std::fopen(name.c_str(), "wbx");
			if (!file) {
				if (errno == EEXIST) break;
				return r.with_error(code::io_error,
					"compile: cannot reserve a build output",
					{{label::path, name}});
			}
			std::fclose(file);
			temps.push_back(name);
		}
		if (temps.size() == 3) break;
		stage.clear();
	}
	const std::string temp_base = temps.front();

	std::vector<std::string> argv = { "cmake" };
	argv.push_back("-DTAU_ARTIFACT_DIR=" + artifact_dir);
	argv.push_back("-DTAU_OUTPUT=" + temp_base);
	if (native) argv.push_back("-DTAU_NATIVE=ON");
	else argv.push_back("-DTAU_PRESET=" + (preset.empty()
		? std::string("release") : preset));
	if (!joined.empty()) argv.push_back("-DTAU_EXTRA_ARGS=" + joined);
	// A platform SDK is passed only when one was found: for a tau preset name
	// that maps to another platform, the script reads it from the artifact's
	// own presets file instead.
	if (!target_sdk.empty()) argv.push_back("-DTAU_SDK_DIR=" + target_sdk);
	if (!cxx.empty()) argv.push_back("-DTAU_CXX=" + cxx);
	fs::path deps = fs::path(target_sdk.empty() ? sdk_dir : target_sdk)
		/ "tau-sdk-deps.cmake";
	if (fs::exists(deps, ec) && !ec)
		argv.push_back("-DTAU_SDK_DEPS=" + deps.string());
	argv.push_back("-P");
	argv.push_back(script.string());

	// cmake -P prints every message on stderr. A report keeps only the
	// start of an output, and the cause of a failure is at its end.
	const std::string script_log = (fs::path(artifact_dir) / "compile.log")
		.string();
	spawn_options opts;
	opts.stderr_path = script_log;
	// No watchdog of its own (timeout 0): a build ends by itself or at the
	// limits of the command, never at a count of seconds the user did not set.
	auto spawned = spawn_capture(argv, 0,
		[](int c) { return c == 0; }, opts);
	if (!spawned.has_value()) {
		r.merge(std::move(spawned));
		// Long enough to hold the cmake error above the call stack of tau_exit.
		const size_t tail_len = 400;
		// The log of a long build is large: read the end of it, not all of
		// it. The window is wider than the tail, for the line ends that are
		// cut off the tail first.
		const std::streamoff window = 4096;
		std::ifstream log_in(script_log, std::ios::binary);
		log_in.seekg(0, std::ios::end);
		const std::streamoff size = std::max<std::streamoff>(0, log_in.tellg());
		auto load = [&](std::streamoff from) {
			std::string text(static_cast<size_t>(size - from), '\0');
			log_in.clear();
			log_in.seekg(from);
			log_in.read(text.data(), static_cast<std::streamsize>(text.size()));
			text.resize(static_cast<size_t>(std::max<std::streamsize>(0,
				log_in.gcount())));
			return text;
		};
		auto trimmed = [](const std::string& text) {
			std::string_view t = text;
			while (!t.empty() && (t.back() == '\n' || t.back() == '\r'))
				t.remove_suffix(1);
			return t;
		};
		std::string log_text = load(std::max<std::streamoff>(0, size - window));
		std::string_view tail = trimmed(log_text);
		// a window that holds less than a tail (mostly line ends) of a larger
		// log: read the whole log, as the tail then reaches before the window
		if (tail.size() < tail_len && size > window) {
			log_text = load(0);
			tail = trimmed(log_text);
		}
		if (tail.size() > tail_len) tail.remove_prefix(tail.size() - tail_len);
		return r.with_error(code::runtime_error,
			"compile: the cmake build failed",
			{{label::path, script_log},
			 {label::value, tail.empty() ? std::string("(no output)")
				: truncate_for_message(tail, tail_len)}});
	}
	// An untouched reservation is empty. Check both halves of a wasm
	// program before publishing either one. Never unlink a destination
	// before rename: a directory or a failed move must leave it intact.
	auto built = [&](const std::string& path) {
		return fs::is_regular_file(path, ec) && fs::file_size(path, ec) > 0
			&& !ec;
	};
	// Moves `from` to `to`; on failure `why` says why and nothing moved.
	std::string why;
	auto install = [&](const std::string& from, const std::string& to) {
		const auto dest = fs::symlink_status(to, ec);
		if (fs::exists(dest) && !fs::is_regular_file(dest)
			&& !fs::is_symlink(dest)) {
			why = "the destination is not a file";
			return false;
		}
		fs::rename(from, to, ec);
		if (!ec) return true;
		why = ec.message();
		return false;
	};
	auto install_error = [&](const std::string& to) {
		r.error(code::io_error, "compile: cannot install the program",
			{{label::path, to}, {label::value, why}});
	};
	if (built(temps[0])) {
		if (install(temps[0], out_exe)) {
			temps[0].clear();
			return r.with_value(out_exe);
		}
		// Keep the program that was built: only the install failed.
		const std::string kept = temps[0];
		temps[0].clear();
		return r.with_error(code::io_error, "compile: cannot move " + kept
			+ " to " + out_exe + " (" + why + "); the program is left there");
	}
	const auto js = out_exe + ".js", wasm = out_exe + ".wasm";
	if (!built(temps[1]) || !built(temps[2]))
		return r.with_error(code::not_found,
			"compile: the cmake build produced no "
				+ (built(temps[1]) ? wasm : out_exe));

	// The loader names its module as built; make it name the installed one.
	{
		std::ifstream in(temps[1], std::ios::binary);
		std::ostringstream text;
		text << in.rdbuf();
		const auto base = fs::path(out_exe).filename().string();
		const auto loader = retarget_wasm_loader(text.str(), base);
		in.close();
		if (loader != text.str()) {
			std::ofstream out(temps[1], std::ios::binary | std::ios::trunc);
			out << loader;
			out.close();
			if (!out) return r.with_error(code::io_error,
				"compile: cannot point the loader at its module",
				{{label::path, temps[1]}});
		}
	}

	// Two publishers must not interleave their renames. Claim this
	// directory only for installation and leave an existing one alone.
	const auto installing = out_exe + ".tau-install";
	if (!fs::create_directory(installing, ec))
		return r.with_error(code::io_error,
			"compile: cannot reserve the WebAssembly output pair; if no "
			"other compile to this output is running, remove the reservation",
			{{label::path, installing}});
	temps.push_back(installing);

	// Refuse a destination that is no file before moving anything.
	for (const auto& to : { js, wasm }) {
		const auto st = fs::symlink_status(to, ec);
		if (fs::exists(st) && !fs::is_regular_file(st) && !fs::is_symlink(st))
			return r.with_error(code::io_error,
				"compile: the output is not a file", {{label::path, to}});
	}
	// The native slot is unused. Save an existing loader there until
	// the second rename succeeds, so a failed move restores the pair.
	const auto previous = fs::symlink_status(js, ec);
	const bool saved = fs::exists(previous);
	if (saved && !install(js, temps[0])) { install_error(js); return r; }
	const bool installed = install(temps[1], js);
	if (installed) temps[1].clear();
	if (!installed || !install(temps[2], wasm)) {
		install_error(installed ? wasm : js);
		if (saved) {
			if (!install(temps[0], js))
				r.error(code::io_error, "compile: previous loader kept here",
					{{label::path, temps[0]}});
			temps[0].clear();
		} else if (installed) {
			std::error_code rm_ec;
			fs::remove(js, rm_ec);
			if (rm_ec) r.error(code::io_error,
				"compile: the new loader is left without its module",
				{{label::path, js}, {label::value, rm_ec.message()}});
		}
		return r;
	}
	temps[2].clear();
	return r.with_value(js);
}

// The options set away from their defaults that decide what a program does:
// all but those of the tau executable itself. A credential never goes into
// generated source, and a tool path belongs to this machine: the program reads
// both from its own environment. The budgets bound the compile command, and
// the strategy export names a file the compile writes: neither is a property
// of the program.
inline std::vector<std::pair<std::string, std::string>>
	generated_under_options()
{
	std::vector<std::pair<std::string, std::string>> options;
	auto& repo = idni::options();
	for (const auto& name : repo.names()) {
		if (std::ranges::any_of(tau_cli_option_set.options,
			[&](const auto& o) { return o.name == name; })) continue;
		if (name.ends_with("-api-key") || name == "spot-bin") continue;
		if (name == "time-limit" || name == "memory-limit"
			|| name == "ltl-export-strategy"
			|| name == "ltl-export-strategy-file") continue;
		if (repo.value(name) == repo.find(name)->fallback) continue;
		auto text = repo.get_text(name);
		if (text.has_value()) options.emplace_back(name, text.value());
	}
	return options;
}

// Writes to f the includes, the embedded spec of d and the option handling
// every artifact main starts with.
inline void emit_main_head(const program_desc& d, std::ostream& f) {
	f <<
		"// Auto-generated driver for a tau-compiled spec.\n"
		"// tau.h first: the amalgamation orders solver/interpreter internals\n"
		"// that piecemeal includes cannot.\n"
		"#include \"tau.h\"\n"
		"#include \"tau_pack.h\"\n"
		"#include \"table_step_provider.h\"\n"
		"#include \"cli_options.h\"\n"
		"#include <chrono>\n"
		"#include <cstdio>\n"
		"#include <cstdlib>\n"
		"#include <functional>\n"
		"#include <iostream>\n"
		"#include <map>\n"
		"#include <memory>\n"
		"#include <string>\n"
		"#include <utility>\n"
		"#include <vector>\n"
		// the SDK the artifact links decides, not the tau that emits it
		"#ifdef TAU_CODEGEN_ARTIFACT_PREINST\n"
		"#include \"artifact_pack_extern.h\"\n"
		"#endif\n"
		"using namespace std;\n"
		"using namespace idni::tau_lang;\n"
		"using node_t = tau_pack::node_t;\n"
		"using tref = ::idni::tref;\n"
		"\n"
		"static const char* spec_src() {\n"
		"\treturn \"" << idni::escapes::encode(d.spec_src,
			idni::escapes::c_like) << "\";\n"
		"}\n"
		"\n"
		"int main(int argc, char** argv) {\n"
		"\tauto& repo = idni::options();\n"
		"\tauto init = tau_init<node_t>();\n"
		"\tinit.print_pending();\n"
		"\tif (!init.has_value()) return 1;\n"
		"\tauto declared = declare_program_options(repo,\n"
		"\t\ttau_artifact_option_set, tau_artifact_surfaces);\n"
		"\tdeclared.print_pending();\n"
		"\tif (!declared.has_value()) return 1;\n"
		"\t// the hook runs on each write, so parse_args() sets the filter\n"
		"\tauto severity = boost::log::trivial::info;\n"
		"\tauto bound = repo.bind(\"severity\", severity, severity_codec{},\n"
		"\t\t[&severity] { logging::set_filter(severity); });\n";
	// before the environment and the arguments, which stay free to change them
	for (const auto& [name, text] : d.options)
		f << "\tbound.merge(repo.set_text(\""
			<< idni::escapes::encode(name, idni::escapes::c_like) << "\", \""
			<< idni::escapes::encode(text, idni::escapes::c_like) << "\"));\n";
	if (!d.charvar) f << "\tapi<node_t>::set_charvar(false);\n";
	f <<
		"\tbound.print_pending();\n"
		"\tif (bound.has_error()) return 1;\n"
		"\tauto env = repo.load_env(\"TAU_\");\n"
		"\tenv.print_pending();\n"
		"\tif (!env.has_value()) return 1;\n"
		"\tauto parsed = repo.parse_args(argc, argv, artifact_args_config);\n"
		"\tparsed.print_pending();\n"
		"\tif (!parsed.has_value()) return 1;\n"
		"\tif (!parsed.value().inputs.empty()) {\n"
		"\t\tcerr << \"program takes no input file: \"\n"
		"\t\t\t<< parsed.value().inputs.front() << \"\\n\";\n"
		"\t\treturn 1;\n"
		"\t}\n"
		"\tif (repo.get<bool>(\"print-spec\")) return puts(spec_src()), 0;\n"
		"\tif (repo.get<bool>(\"help\")) {\n"
		"\t\t(void) repo.reset_option(\"help\");\n"
		"\t\treturn repo.help(cout), 0;\n"
		"\t}\n"
		"\tif (repo.get<bool>(\"version\"))\n"
		"\t\treturn cout << full_version << \"\\n\", 0;\n"
		"\tif (repo.get<bool>(\"license\")) return cout << license, 0;\n"
		"\tbool quit_on_idle = repo.get<bool>(\"quit\");\n"
		"\tbool print_benchmarks = repo.get<bool>(\"benchmarks\");\n"
		"\t// The warnings of a step print at the step; the benchmarks keep\n"
		"\t// the timings of every step for the report printed at the end.\n"
		"\tidni::diagnostics::report step_reports;\n"
		"\tstd::function<void(idni::diagnostics::report&&)> step_report;\n"
		"\tif (print_benchmarks)\n"
		"\t\tstep_report = [&](idni::diagnostics::report&& step) {\n"
		"\t\t\tstep.print_pending(cerr);\n"
		"\t\t\tstep_reports.append(std::move(step));\n"
		"\t\t};\n"
		;
}

// Writes to f the end of every artifact main: prints the errors and
// warnings of the run, its report with the benchmarks, and leaves.
inline void emit_main_tail(std::ostream& f) {
	f <<
		"\trun_r.print_pending(cerr);\n"
		"\t// Plain text: the global colors would corrupt a piped stream.\n"
		"\tif (print_benchmarks) {\n"
		"\t\tbool was_enabled = idni::TC.enabled;\n"
		"\t\tidni::TC.disable();\n"
		"\t\tstep_reports.print(cerr);\n"
		"\t\trun_r.report().print(cerr);\n"
		"\t\tidni::TC.set(was_enabled);\n"
		"\t\tcerr << \"run: \" << std::chrono::duration<double, std::milli>(\n"
		"\t\t\tstd::chrono::steady_clock::now() - run_start).count()\n"
		"\t\t\t<< \" ms\\n\";\n"
		"\t}\n"
		"\tbool run_ok = run_r.has_value() && run_r.value();\n"
		"\t// Flush and leave without running static destructors: the pack's\n"
		"\t// static state (caches, pools, the leaked cvc5 term manager) has no\n"
		"\t// safe cross-TU destruction order, and a buffered-stdout artifact\n"
		"\t// must not lose its written outputs to a teardown crash.\n"
		"\tcout.flush();\n"
		"\tfflush(nullptr);\n"
		"\t_Exit(run_ok ? 0 : 1);\n"
		"}\n";
}

// The artifact's table main: replays the baked ba-type table, rebuilds
// atoms/strategy/templates/witnesses from the desc, and drives the same
// run_loop() the tau binary's own `run` uses. Whether a witness is a baked
// constant (edge_witnesses) or solved per step (edge_witness_templates) is a
// table_step_provider construction detail, not a different main.
inline void emit_main(const program_desc& d, std::ostream& f) {
	emit_main_head(d, f);
	f <<
		"\t// Replay the emitting process's ba-type registry so every baked\n"
		"\t// numeric type id resolves to the same type here; entries the\n"
		"\t// artifact's own static init already registered assert by identity.\n";
	for (auto& e : d.ba_type_table) {
		f << "\t{\n\t\ttref tt = ";
		switch (e.kind) {
		case ba_type_entry::recipe::reserved:
			f << e.name << "_type<node_t>()";
			break;
		case ba_type_entry::recipe::family:
			f << "pack_type_tree<node_t>(\"" << e.name << "\"";
			if (e.param) f << ", (unsigned short)" << *e.param;
			f << ")";
			break;
		case ba_type_entry::recipe::syntactic:
			f << "ba_types_detail::make_syntactic_type_tree"
			     "<node_t>(\"" << e.name << "\")";
			break;
		}
		f << ";\n"
		  << "\t\tif (!tt || ba_types<node_t>::id(tt) != " << e.id
		  << ") {\n"
		  << "\t\t\tfprintf(stderr, \"ba-type replay mismatch for "
		  << e.name;
		if (e.param) f << "[" << (int)*e.param << "]";
		f << " (expected id " << e.id << ")\\n\");\n"
		     "\t\t\treturn 2;\n\t\t}\n\t}\n";
	}
	f << "\t// the carrier the strategy was read with, for the provider and\n"
	     "\t// the interpreter built below\n"
	     "\tbool_carrier_scope<node_t> carrier((size_t)" << d.bool_carrier
	  << ");\n";
	f << "\n\tmap<string, tref> atoms;\n";
	for (auto& a : d.atoms)
		f << "\tatoms[\"" << a.prop << "\"] = " << a.ground_expr << ";\n";
	f << "\n\tcodegen::strategy strat;\n"
	  << "\tstrat.num_states = " << d.num_states << ";\n"
	  << "\tstrat.initial_state = " << d.initial_state << ";\n"
	  << "\tstrat.num_inputs = " << d.inputs.size() + d.step_guard_ks.size() << ";\n"
	  << "\tstrat.edges.resize(" << d.num_states << ");\n"
	  << "\tvector<vector<vector<tref>>> templates("
	  << d.num_states << ");\n"
	  << "\tvector<vector<vector<bool>>> template_is_counter("
	  << d.num_states << ");\n"
	  << "\tvector<vector<vector<pair<string, tref>>>> "
	     "edge_witnesses(" << d.num_states << ");\n"
	  << "\tvector<int_t> step_guard_ks{";
	for (size_t k = 0; k < d.step_guard_ks.size(); ++k)
		f << (k ? ", " : "") << d.step_guard_ks[k];
	f << "};\n";
	for (size_t s = 0; s < d.num_states; ++s) {
		if (s >= d.edges.size()) break;
		for (auto& e : d.edges[s]) {
			f << "\tstrat.edges[" << s << "].push_back({{";
			for (size_t k = 0; k < e.guard.size(); ++k)
				f << (k ? ", " : "") << (int)e.guard[k];
			f << "}, " << e.dst << "});\n";
			f << "\ttemplates[" << s << "].push_back({";
			for (size_t k = 0; k < e.witness_template_props.size(); ++k) {
				const bool neg = k < e.witness_template_negated.size()
					&& e.witness_template_negated[k];
				f << (k ? ", " : "")
				  << (neg ? "tree<node_t>::build_wff_neg(" : "")
				  << "atoms.at(\"" << e.witness_template_props[k] << "\")"
				  << (neg ? ")" : "");
			}
			f << "});\n";
			f << "\ttemplate_is_counter[" << s << "].push_back({";
			for (size_t k = 0; k < e.witness_template_is_counter.size(); ++k)
				f << (k ? ", " : "")
				  << (e.witness_template_is_counter[k] ? "true" : "false");
			f << "});\n";
			f << "\tedge_witnesses[" << s << "].push_back({";
			// a witness names the prop of its output, the output variable
			// edge_witnesses is keyed by
			for (size_t k = 0; k < e.witness_ctors.size(); ++k) {
				const auto& [prop, expr] = e.witness_ctors[k];
				f << (k ? ", " : "") << "{\"" << prop << "\", " << expr
				  << "}";
			}
			f << "});\n";
		}
	}
	f << "\n\tvector<pair<string, tref>> input_atoms;\n";
	for (auto& fld : d.inputs)
		f << "\tinput_atoms.emplace_back(\"" << fld.prop
		  << "\", atoms.at(\"" << fld.prop << "\"));\n";
	f << "\tvector<string> flag_outputs;\n";
	for (auto& v : d.flag_output_vars)
		f << "\tflag_outputs.push_back(\"" << v << "\");\n";
	f << "\n\tio_context<node_t> ctx;\n";
	for (auto& s : d.input_streams) {
		// An input of the universe of programs a compiled value of type
		// tau adds (w_ps_u<j>) is fed by the program itself, as `run`
		// feeds it (universe_input_stream): never asked for.
		if (is_program_set_stream(s.name))
			f << "\tctx.add_input(\"" << s.name << "\", "
			  << s.ba_type << ", make_shared<universe_input_stream>());\n";
		else if (s.bind == stream_desc::binding::file)
			f << "\tctx.add_input_file(\"" << s.name << "\", "
			  << s.ba_type << ", \""
			  << idni::escapes::encode(s.filename, idni::escapes::c_like)
			  << "\");\n";
		else
			f << "\tctx.add_input_console(\"" << s.name << "\", "
			  << s.ba_type << ");\n";
	}
	for (auto& s : d.output_streams) {
		// The warm-up of a clause (pin_written_warm_ups) and the hidden
		// streams of a program-set expression (program_set.h) are solved
		// like any output but never printed, so they get no console label.
		if (s.name == "o__warmup" || is_program_set_stream(s.name))
			f << "\tctx.add_output(\"" << s.name << "\", "
			  << s.ba_type << ", make_shared<vector_output_stream>());\n";
		else if (s.bind == stream_desc::binding::file)
			f << "\tctx.add_output_file(\"" << s.name << "\", "
			  << s.ba_type << ", \""
			  << idni::escapes::encode(s.filename, idni::escapes::c_like)
			  << "\");\n";
		else
			f << "\tctx.add_output_console(\"" << s.name << "\", "
			  << s.ba_type << ");\n";
	}
	// A tuple-typed stream is one stream of tuples, as in `run`: the layout
	// names every member and groups the members registered above. A member
	// no atom reads and `run` writes no stream for stays unregistered, so its
	// tuple is not written either, as in `run`.
	auto quoted = [](const std::string& s) {
		return "\"" + idni::escapes::encode(s, idni::escapes::c_like) + "\"";
	};
	for (const auto& a : d.adt_streams) {
		f << "\t{\n\t\tadt_stream_layout<node_t> l;\n"
		  << "\t\tl.root_name_sid = dict(" << quoted(a.root) << ");\n"
		  << "\t\tl.type_sid = dict(" << quoted(a.type) << ");\n"
		  << "\t\tl.is_input = " << (a.is_input ? "true" : "false") << ";\n"
		  << "\t\tl.stream_id = "
		  << (a.filename.empty() ? "0" : "dict(" + quoted(a.filename) + ")")
		  << ";\n";
		for (const auto& m : a.members) {
			f << "\t\tl.components.push_back({ {";
			for (size_t k = 0; k < m.path.size(); ++k)
				f << (k ? ", " : " ") << "dict(" << quoted(m.path[k]) << ")";
			f << " }, tree<node_t>::geth(build_canonized_io_var<node_t>("
			  << quoted(m.name) << ")), get_ba_type_tree<node_t>("
			  << m.ba_type << ") });\n";
		}
		f << "\t\tauto& slot = ctx.adt_streams[l.root_name_sid];\n"
		     "\t\tslot = std::move(l);\n\t}\n";
	}
	f <<
		"\n\tauto provider = make_shared<table_step_provider<node_t>>(\n"
		"\t\tstd::move(strat), std::move(input_atoms), std::move(flag_outputs),\n"
		"\t\tstd::move(edge_witnesses), std::move(templates), "
		"std::move(template_is_counter),\n"
		"\t\tstd::move(step_guard_ks)";
	if (d.data_game) {
		f << ",\n\t\ttable_step_provider<node_t>::from_start{ {";
		for (size_t k = 0; k < d.history.size(); ++k)
			f << (k ? ",\n\t\t\t" : "\n\t\t\t") << d.history[k];
		f << " }, " << d.lookback << " }";
	}
	f << ");\n"
		// Captured before the move below: step()'s input filter needs this
		// to tell which declared inputs a given step actually consults,
		// the same way the general solve path uses ubt_ctn.
		"\tvector<tref> live_probe_atoms = provider->live_probe_atoms();\n"
		"\tauto interp = interpreter<node_t>::make_table_interpreter(\n"
		"\t\tctx, std::move(provider), " << d.lookback << ", "
		<< d.highest_initial_pos << ", live_probe_atoms);\n"
		"\tif (!interp.has_value()) {\n"
		"\t\tinterp.report().print(cerr);\n"
		"\t\tfprintf(stderr, \"interpreter initialization failed\\n\");\n"
		"\t\treturn 2;\n"
		"\t}\n"
		"\tauto run_start = std::chrono::steady_clock::now();\n"
		"\tauto run_r = interp->run_loop(0, quit_on_idle, {}, step_report);\n"
		;
	emit_main_tail(f);
}

// Writes to f the main of a spec `run` executes by solving as it goes: the
// artifact executes the embedded spec with the same interpreter.
inline void emit_solving_main(const program_desc& d, std::ostream& f) {
	emit_main_head(d, f);
	f <<
		"\tauto gi = api<node_t>::get_interpreter(string(spec_src()));\n"
		"\tif (!gi.has_value()) {\n"
		"\t\tgi.print(cerr);\n"
		"\t\treturn 2;\n"
		"\t}\n"
		"\t// the warnings `run` prints before it starts\n"
		"\tgi.report().print(idni::diagnostics::sinks{\n"
		"\t\t.error = {}, .warning = &cerr, .info = {} });\n"
		"\tauto run_start = std::chrono::steady_clock::now();\n"
		"\tauto run_r = api<node_t>::run(gi.value(), quit_on_idle,\n"
		"\t\tstep_report);\n";
	emit_main_tail(f);
}

// The bit machine of spec_src (bit_machine_of) a table program plays, or an
// error naming why it has none or is too large for a table.
template <NodeType Node>
result<ltl_aba_solution<Node>> bit_machine(const std::string& spec_src) {
	result<ltl_aba_solution<Node>> r;
	if constexpr (!pack_can_host_bool<Node>())
		return r.with_error(code::unsupported_operation,
			"this pack has no type to write a bit in");
	else {
		const size_t carrier = get_ba_type_id<Node>(
			pack_bool_carrier_type<Node>());
		TAU_TRY(tref fm, api<Node>::bit_spec(spec_src));
		// bit_spec warned about the spec as written
		quiet_implicit_always quiet;
		TAU_TRY(tref written, api<Node>::get_spec_as_written(spec_src));
		TAU_TRY(auto sol, bit_machine_of<Node>(fm, written));
		using tau = tree<Node>;
		for (tref v : tau::get(fm).select_top(is_child<Node, tau::io_var>))
			if (find_ba_type<Node>(v) != carrier)
				return r.with_error(code::unsupported_operation,
					"a table writes its bits in the pack's bit type, "
					"which is not bv[1]",
					{{label::name, get_var_name<Node>(v)}});
		const size_t edges = codegen_detail::table_edge_count(sol.aut);
		if (compile_max_table_edges == 0 || edges > compile_max_table_edges)
			return r.with_error(code::unsupported_operation,
				"the machine has more edges than compile-max-table-edges",
				{{label::value, std::to_string(edges)}});
		return r.with_value(std::move(sol));
	}
}

// A copy of ctx whose streams are all console streams: an interpreter
// built from it opens (and so truncates) no file.
template <NodeType Node>
io_context<Node> without_files(const io_context<Node>& ctx) {
	io_context<Node> c = ctx;
	for (auto& [var, sid] : c.inputs) sid = 0;
	for (auto& [var, sid] : c.outputs) sid = 0;
	for (auto& [root, layout] : c.adt_streams) layout.stream_id = 0;
	c.input_remaps.clear();
	c.output_remaps.clear();
	return c;
}

// The machine of the strategy of the game that decides fm, for the program
// of a spec `run` builds none for: the Mealy view of the data game's
// strategy, else the machine of the abstraction's strategy, which
// build_program_desc plays only where it can (playable_table_solution: it
// refines a machine whose claims a step cannot always meet by the data
// game's codes, whose view a program takes unbounded). The game is that of
// the spec `run` plays: a program-set expression is compiled first, as
// make_interpreter compiles it, and the uninterpreted constants take the
// values `run` chooses before its first step (choose_constant_values), so
// the table plays the spec with them in it. @p streams, when given, gets
// the spec the game decides before the values are put in, whose output
// streams the program prints: a value can drop a stream from it. An error
// says why there is no machine: a game that gives no strategy or no values
// of the constants, a strategy with no machine, or a spec a table cannot
// follow.
template <NodeType Node>
result<ltl_aba_solution<Node>> verdict_machine(tref fm,
	tref* streams = nullptr)
{
	using tau = tree<Node>;
	result<ltl_aba_solution<Node>> r;
	// A term of type tau, a set of programs, is played as its compiled
	// specification, whose hidden prediction and selector streams are
	// registered as `run` registers them: outputs a program never prints
	// (is_excluded_output).
	bool hidden_streams = false;
	// the values of the constants are chosen from the text `run` chooses
	// them from (make_interpreter)
	constant_choice_text_scope<Node> choice_text(fm);
	if (tau::get(fm).is(tau::bf)) {
		TAU_TRY(auto expr, program_set_of_term<Node>(fm));
		TAU_TRY(auto compiled, compile_program_set<Node>(expr));
		auto& gctx = *definitions<Node>::instance().get_io_context();
		// the hidden outputs, and the inputs of the universe of programs
		// the run feeds itself (universe_input_stream)
		register_compiled_streams<Node>(gctx, compiled);
		hidden_streams = !compiled.hidden.empty()
			|| !compiled.universe_inputs.empty();
		fm = resolve_io_vars<Node>(gctx, compiled.formula);
	}
	// the update stream u of a revising spec, which a table does not read
	const size_t tau_id = get_ba_type_id<Node>(tau_type<Node>());
	for (tref v : tau::get(fm).select_top(is_child<Node, tau::io_var>))
		if (!tau::get(v).is_input_variable()
			&& get_var_name<Node>(v) == "u"
			&& find_ba_type<Node>(v) == tau_id)
				return r.with_error(code::unsupported_operation, "the spec "
					"revises itself through its update stream u, which a "
					"table does not follow");
	if (streams) *streams = fm;
	// the hidden 0/1 streams in the carrier the spec's types name, as in
	// the run (make_interpreter)
	bool_carrier_scope<Node> carrier(fm);
	// A `{ }` block left reading a constant (block_left_reading_constant)
	// takes the value of the constant as `run` gives it: the game reads the
	// condition the block places on the constant, and the value is put
	// into the block too (make_interpreter).
	const bool in_block = block_left_reading_constant<Node>(fm) != nullptr;
	auto reads_constants = [&](tref f) {
		return tau::get(f).find_top(is_uconst<Node>)
			|| (in_block && block_reading_constant<Node>(f));
	};
	if (reads_constants(fm)) {
		// The values `run` plays the spec with: chosen once, before the
		// first step, from those the game is won for.
		auto cond_r = ltl_constants_condition<Node>(fm);
		tref cond = cond_r.has_value() ? cond_r.value() : nullptr;
		if (!cond || tau::get(cond).equals_F()) {
			r.merge(std::move(cond_r));
			return r.with_error(code::unsupported_operation, cond
				? "the game that decides the spec is lost for every value "
					"of its uninterpreted constants"
				: "the game that decides the spec gives no values of its "
					"uninterpreted constants to play with");
		}
		{
			report rep = std::move(cond_r).report();
			rep.demote_errors_to_warnings();
			r.append(std::move(rep));
		}
		auto values = r.merge_take(choose_constant_values<Node>(cond,
			in_block ? constants_deep<Node>(fm) : constants_of<Node>(fm)));
		if (!values) return r;
		subtree_map<Node, tref> put;
		std::string chosen;
		for (const auto& [c, v] : *values) {
			put.emplace(c->get(), v->get());
			// a choice of a compiled value of type tau is never shown
			if (tref u = tau::get(c->get()).find_top(is_uconst<Node>);
				u && is_hidden_choice_constant_name(
					tau::get(u).get_string())) continue;
			chosen += (chosen.empty() ? "" : ", ")
				+ tau::get(c->get()).to_str() + " := "
				+ tau::get(v->get()).to_str();
		}
		fm = in_block ? read_chosen_constants_deep<Node>(fm, put)
			: rewriter::replace<Node>(fm, put);
		// choose_constant_values gives every constant a value
		if (reads_constants(fm))
			return r.with_error(code::internal_error, "an uninterpreted "
				"constant of the spec got no value before the first step");
		if (!chosen.empty()) r.warning(
			"the table plays the spec with the values chosen for "
			"its uninterpreted constants before the first step",
			{{label::value, chosen}});
	}
	std::shared_ptr<data_game_strategy<Node>> strategy;
	bool unrealizable = false;
	// A compiled program set with hidden streams is played as `run` plays
	// it: on the game skeleton of the default path, since the
	// propositional shortcut gives no machine.
	struct restore_synthesis {
		bool outer;
		~restore_synthesis() { ltl_propositional_synthesis = outer; }
	} restore{ ltl_propositional_synthesis };
	if (hidden_streams) ltl_propositional_synthesis = false;
	auto full = r.merge_take(ltl_to_safety_formula_full<Node>(fm, &strategy,
		true, &unrealizable, true));
	if (!full) return r;
	if (strategy && strategy->view)
		return r.with_value(*strategy->view);
	if (auto& sol = std::get<1>(*full); sol)
		return r.with_value(std::move(*sol));
	return r.with_error(code::unsupported_operation, unrealizable
		? "the game that decides the spec shows it unrealizable"
		: "the strategy of the game that decides the spec has no machine "
			"a table can carry");
}

// The output streams of fm `run` prints, with their types, in the order fm
// names them: those of a program whose run was not built.
template <NodeType Node>
std::vector<std::pair<std::string, size_t>> spec_outputs(tref fm) {
	using tau = tree<Node>;
	std::vector<std::pair<std::string, size_t>> outs;
	for (tref v : tau::get(fm).select_top(is_child<Node, tau::io_var>)) {
		if (tau::get(v).is_input_variable()
			|| interpreter<Node>::is_excluded_output(v)) continue;
		std::string name = get_var_name<Node>(v);
		if (std::ranges::any_of(outs,
			[&](const auto& o) { return o.first == name; })) continue;
		outs.emplace_back(std::move(name), find_ba_type<Node>(v));
	}
	return outs;
}

// Adds to @p outs the output streams the main formula of the spec @p written
// names, as written, that it lacks: the normalization folds a constraint true
// for every value, and its stream with it, which `run` still prints
// (interpreter::keep_written_outputs). A stream inside a constant (`{ ... }`)
// is no stream of the run.
template <NodeType Node>
void add_written_outputs(std::vector<std::pair<std::string, size_t>>& outs,
	tref written)
{
	using tau = tree<Node>;
	using tt = typename tau::traverser;
	if (written && tau::get(written).is(tau::spec))
		written = tt(written) | tau::main | tt::ref;
	if (!written) return;
	auto is_out_var = [](tref n) {
		const auto& tn = tau::get(n);
		return tn.is(tau::variable) && tn.child_is(tau::io_var)
			&& !tn.is_input_variable()
			&& !interpreter<Node>::is_excluded_output(n);
	};
	auto& ctx = *definitions<Node>::instance().get_io_context();
	// a stream is an output by its declaration, by its name only without
	// one: `o5 := in console` is an input, as `run` reads it
	written = resolve_io_vars<Node>(ctx, written);
	for (tref v : tau::get(written).select_all_until(is_out_var,
		is<Node, tau::ba_constant>))
	{
		std::string name = get_var_name<Node>(v);
		if (std::ranges::any_of(outs,
			[&](const auto& o) { return o.first == name; })) continue;
		size_t type = find_ba_type<Node>(v);
		if (type == 0) type = ctx.type_of(v);
		// no type, its own or a declared one: no stream the run writes
		if (type == 0) continue;
		outs.emplace_back(std::move(name), type);
	}
}

// The platform a box serves, read from its layout: <base>/<platform>/sdk in a
// source tree, <prefix>/.../tau/sdk/<platform>/lib/cmake/Tau installed. A box
// whose path names no platform (the flat Windows zip) falls back to the
// marker beside its cmake/.
inline std::string box_platform(const std::filesystem::path& sdk_dir) {
	namespace fs = std::filesystem;
	if (sdk_dir.filename() == "sdk")
		return sdk_dir.parent_path().filename().string();
	if (sdk_dir.filename() == "Tau"
		&& sdk_dir.parent_path().filename() == "cmake"
		&& sdk_dir.parent_path().parent_path().filename() == "lib")
		return sdk_dir.parent_path().parent_path().parent_path()
			.filename().string();
	std::ifstream f(sdk_dir / "cmake" / "tau-this-platform.txt");
	std::string line;
	if (!f || !std::getline(f, line)) return {};
	while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
		line.pop_back();
	return line;
}

// The package that carries a platform's box (tau_sdk_package_suffixes): the
// native box is `tau-sdk` (`tau-sdk-gcc` for the gcc family), a cross one
// `tau-sdk-windows-x86_64-mingw`, `tau-sdk-wasm32-emscripten` or
// `tau-sdk-linux-arm64`, named by the store target. With no platform named,
// the box is the one of the family that built this tau.
inline std::string sdk_package_suffix(const std::string& platform) {
	if (platform.empty()) {
#if defined(__linux__) && defined(__GNUC__) && !defined(__clang__)
		return "-gcc";
#else
		return {};
#endif
	}
	for (const auto& e : tau_sdk_package_suffixes)
		if (e.platform == platform) return std::string(e.suffix);
	return {};
}

// Maps a `--preset` name to the platform it builds in, from the table compiled
// into tau (cmake/tau_artifact_template.h.in). A platform name is its own
// platform, so the bare `--preset release-w64` the docs allow needs no map
// entry. An unknown name fails here, before any SDK is touched, and names the
// platforms.
inline result<std::string> preset_platform(const std::string& preset) {
	result<std::string> r;
	for (const auto& e : tau_preset_platform_map)
		if (e.preset == preset) return r.with_value(std::string(e.platform));
	for (std::string_view p : tau_platform_names)
		if (p == preset) return r.with_value(std::string(p));
	std::string known;
	for (std::string_view p : tau_platform_names) {
		if (!known.empty()) known += ", ";
		known += p;
	}
	return r.with_error(code::invalid_argument,
		"unknown --preset '" + preset + "'; known platforms: " + known);
}

// The build-tree SDK of one platform: <exe_dir>/../<platform>/sdk. Empty when
// the executable runs outside a source tree or that platform was not built.
inline std::string platform_sdk_dir(const std::string& platform) {
#if defined(__EMSCRIPTEN__)
	(void)platform;
	return {};
#else
	if (platform.empty()) return {};
	std::string self = self_exe_path();
	if (self.empty()) return {};
	namespace fs = std::filesystem;
	fs::path dir = fs::path(self).parent_path() / ".." / platform / "sdk";
	if (!has_sdk_config(dir)) return {};
	return dir.lexically_normal().string();
#endif
}

// A native compile takes the SDK of the platform that built this tau.
// A multiarch prefix can hold several copies. Prefer lib, then lib64,
// then multiarch names in lexical order, independently of directory order.
inline std::string find_sdk_box(const std::filesystem::path& exe_dir,
	const std::string& platform)
{
	namespace fs = std::filesystem;
	const std::string want = platform.empty()
		? std::string(tau_build_platform) : platform;
	// A binary in a build tree builds for this machine with the SDK of its
	// own build folder, whatever that folder is called now.
	if (platform.empty() && has_sdk_config(exe_dir / "sdk"))
		return (exe_dir / "sdk").lexically_normal().string();
	std::vector<fs::path> candidates;
	const auto box = fs::path("tau") / "sdk" / want / "lib" / "cmake" / "Tau";
	const auto lib = exe_dir / ".." / "lib";
	candidates.push_back(lib / box);
	candidates.push_back(exe_dir / ".." / "lib64" / box);
	std::vector<fs::path> multi;
	std::error_code ec;
	for (fs::directory_iterator it(lib, ec), end; !ec && it != end;
		it.increment(ec)) {
		std::error_code dir_ec;
		if (it->is_directory(dir_ec) && !dir_ec)
			multi.push_back(it->path() / box);
	}
	std::ranges::sort(multi);
	candidates.insert(candidates.end(), multi.begin(), multi.end());
	if (!platform.empty()) candidates.push_back(exe_dir / "sdk");
	candidates.push_back(exe_dir / "cmake" / "Tau");
	for (const auto& candidate : candidates) {
		if (has_sdk_config(candidate) && box_platform(candidate) == want)
			return candidate.lexically_normal().string();
	}
	return {};
}

} // namespace compile_detail

/** @internal @copydoc resolve_sdk_dir @endinternal */
inline result<std::string> resolve_sdk_dir(const std::string& platform,
	const std::string& sdk_dir)
{
	result<std::string> r;
#if defined(__EMSCRIPTEN__)
	(void)platform;
	(void)sdk_dir;
	return r.with_error(code::unsupported_operation,
		"gen/compile need a process model, unavailable in this build");
#else
	namespace fs = std::filesystem;
	if (!sdk_dir.empty()) {
		fs::path dir(sdk_dir);
		if (compile_detail::has_sdk_config(dir))
			return r.with_value(dir.string());
		return r.with_error(code::not_found,
			"tau SDK not found at --sdk-dir / TAU_SDK_DIR: " + sdk_dir);
	}
	// A source tree keeps every platform's SDK under <exe_dir>/../<platform>.
	if (!platform.empty()) {
		std::string built = compile_detail::platform_sdk_dir(platform);
		if (!built.empty()) return r.with_value(built);
	}
	std::string self = self_exe_path();
	if (self.empty())
		return r.with_error(code::not_found,
			"tau SDK not found and the executable path is unknown; "
			"set --sdk-dir or TAU_SDK_DIR");
	fs::path exe_dir = fs::path(self).parent_path();

	auto found = compile_detail::find_sdk_box(exe_dir, platform);
	if (!found.empty()) return r.with_value(std::move(found));
	return r.with_error(code::not_found,
		"no SDK for " + (platform.empty() ? std::string("this platform")
			: platform) + "; install tau-sdk"
		+ compile_detail::sdk_package_suffix(platform)
		+ " or build it with ./dev preset "
		+ (platform.empty()
			? "release" + compile_detail::sdk_package_suffix(platform)
			: platform));
#endif
}

// Split from compile_spec so `tau gen` stops before the build and
// `tau compile` continues into the SDK's cmake script.
/** @internal @copydoc gen_spec @endinternal */
template <NodeType Node>
result<codegen_result> gen_spec(
	const std::string& spec_src,
	const std::string& out_dir,
	const std::string& exe_name,
	const std::string& verb,
	bool machine)
{
	namespace stdfs = std::filesystem;
	compile_detail::scoped_clean_definitions<Node> clean_defs;
	result<codegen_result> r;

	stdfs::path bdir = out_dir.empty()
		? stdfs::current_path() / "spec.build"
		: stdfs::path(out_dir);
	// The emitted presets and the build step both read this path; an absolute
	// one keeps a relative -o from resolving differently inside the configure.
	if (bdir.is_relative()) bdir = stdfs::current_path() / bdir;
	bdir = bdir.lexically_normal();
	std::error_code ec;
	// A non-empty directory is only an artifact directory when `tau gen` wrote
	// the marker, so `-o .` cannot overwrite a tree's own files.
	if (stdfs::exists(bdir, ec) && !ec) {
		std::error_code mec, eec;
		bool has_marker = stdfs::exists(
			bdir / compile_detail::artifact_marker_file, mec);
		bool empty = stdfs::is_empty(bdir, eec);
		if (eec) return r.with_error(code::io_error,
			verb + ": cannot read " + bdir.string() + ": " + eec.message());
		if (!has_marker && !empty)
			return r.with_error(code::io_error, verb + ": " + bdir.string()
				+ " is not empty and carries no "
				+ std::string(compile_detail::artifact_marker_file));
	}

	// 1. Parse the spec via get_spec -- the interpreter's own grammar
	// (trailing '.', stream/rec-relation definitions) -- through the same
	// nso_rr/normalizer pipeline get_interpreter uses.
	using tau_api = api<Node>;
	// the early-time rule (early_time.h), while its warnings are
	// switched on: a read the rule makes false
	if (early_time_warnings_on()) {
		tau_spec<Node> checked;
		if (checked.parse(spec_src) && checked.get().has_value())
			if (auto w = early_time_warning<Node>(checked.as_written());
				!w.empty()) r.warning(w);
	}
	const typed_text_scope typed(spec_src, &is_declared_stream<Node>);
	TAU_TRY(tref spec_tree, tau_api::get_spec_as_written(spec_src));
	if (!spec_tree) return r.with_error(code::parse_error,
		verb + ": failed to parse spec");
	// A main part of type tau is the set of programs it denotes: the
	// program plays its compiled specification, as `run` plays it
	// (make_interpreter, verdict_machine), its hidden streams solved and
	// never printed, its universe inputs fed by the program itself.
	// the warnings `run` gives about the spec as written (get_interpreter)
	warn_dead_time_constraints<Node>(spec_tree, r);
	warn_next_operator_names<Node>(spec_tree, r);
	warn_implicit_always<Node>(spec_tree, r);
	// As written, as `run` checks it (get_interpreter): a free variable,
	// and a stream that bears a name Tau keeps for its own streams.
	if (auto names = spec_free_variables<Node>(spec_tree); !names.empty())
		return r.with_error(code::invalid_argument,
			spec_free_variables_message(names));
	TAU_TRY([[maybe_unused]] bool accepted,
		tau_api::run_accepts(spec_tree, false));
	// as written, for the outputs `run` prints
	const tref written = spec_tree;
	// The values of the uninterpreted constants are chosen from this text,
	// as `run` chooses them (get_interpreter): the rewriting below changes
	// the order in which the constants stand.
	constant_choice_text_scope<Node> choice_text(written);
	// Each clause keeps the warm-up it is written with.
	TAU_TRY(spec_tree, tau_api::pin_main(spec_tree));
	spec_tree = tree<Node>::reget(spec_tree);
	TAU_TRY(auto nso_rr, get_nso_rr<Node>(spec_tree));
	TAU_TRY(tref applied, nso_rr_apply<Node>(nso_rr));
	// The program has the definitions of the spec only: a call that none
	// of them applies to has none, and is refused as `run` refuses it.
	TAU_TRY(applied, refuse_unresolved_calls<Node>(applied,
		nso_rr.rec_relations));
	// the form `run` builds its program from (run_normal_form)
	tref fm = applied;
	if (!fixpoint_route_plays<Node>(applied)) {
		TAU_TRY(fm, normalizer<Node>(applied));
	}
	// fm is checked before make_interpreter runs, so it is never a bare-reparsed atom.
	TAU_TRY(bool has_free, has_free_vars<Node>(fm));
	if (has_free) return r.with_error(code::invalid_argument,
		"the specification contains free variables");

	// 2. Follow what `run` executes: make_interpreter chooses it, so a
	// program and a run of the spec make the same moves. When the run
	// plays the Mealy view of the data game's strategy, a finite machine
	// of at most compile_max_table_edges edges, the program carries that
	// machine. Otherwise the run solves as it goes (each step, the game or
	// the abstraction when it starts, and a revision when the update
	// stream asks for one), and the program executes the embedded spec the
	// same way. With machine, a spec that has a bit machine plays it
	// instead. When `run` builds no program, the program plays the machine
	// of the strategy of the game that decides the spec (verdict_machine).
	std::optional<ltl_aba_solution<Node>> sol;
	bool solves_each_step = false;
	// `run` builds no program, and sol is the machine of the strategy of
	// the game that decides the spec (verdict_machine)
	bool run_builds_none = false;
	// the output streams `run` prints, with their types
	std::vector<std::pair<std::string, size_t>> run_outputs;
	if (machine) {
		auto played = compile_detail::bit_machine<Node>(spec_src);
		if (played.has_value()) sol = std::move(played.value());
		else {
			auto sc = r.open("rejected candidate");
			r.warning(verb + ": --machine: the spec has no bit machine "
				"to play, so the program follows `run`",
				{{label::value, truncate_for_message(spec_src)}});
			report cand = std::move(played).report();
			cand.demote_errors_to_warnings();
			r.append(std::move(cand));
		}
	}
	if (!sol) {
		auto run_r = interpreter<Node>::make_interpreter(fm,
			compile_detail::without_files(
				*definitions<Node>::instance().get_io_context()));
		if (run_r.has_value()) {
			const auto& run = run_r.value();
			for (const auto& [var, _] : run.outputs)
				if (!interpreter<Node>::is_excluded_output(var))
					run_outputs.emplace_back(get_var_name<Node>(var),
						run.ctx.type_of(var));
			// a run revises its spec with what the update stream u carries,
			// which only a solving program does too
			const bool revises = std::ranges::any_of(run_outputs,
				[](const auto& o) { return o.first == "u"
					&& o.second == get_ba_type_id<Node>(tau_type<Node>()); });
			// the edges of the table, one per cube of a guard
			const size_t edges = run.cached_solution
				? codegen_detail::table_edge_count(
					run.cached_solution->aut) : 0;
			const size_t max_edges = compile_max_table_edges;
			if (run.plays_data_game() && run.cached_solution && !revises
				&& max_edges > 0 && edges <= max_edges)
					sol = *run.cached_solution;
			else {
				solves_each_step = true;
				// `run` plays a machine the program does not carry: the
				// program solves as `run` does, and the user is told why.
				if (run.plays_data_game() && run.cached_solution) {
					const char* why = revises
						? "the spec revises itself through `u`"
						: max_edges == 0
						? "compile-max-table-edges is 0"
						: "the machine has more edges than "
							"compile-max-table-edges";
					r.warning(verb + ": " + why + ", so the program "
						"follows `run`",
						{{label::value, std::to_string(edges)}});
				}
			}
			r.merge(std::move(run_r));
		} else {
			// `run` builds no program for the spec. The program then plays
			// the machine of the strategy of the game that decides it, and
			// `run`'s refusal is a losing candidate. With no such machine
			// the answer follows what `realizable` decides.
			report run_failed = std::move(run_r).report();
			// the spec the game decides, whose outputs the program prints
			tref played_spec = fm;
			auto played = compile_detail::verdict_machine<Node>(fm,
				&played_spec);
			if (played.has_value()) {
				append_rejected_candidate(r, "`run` builds no program for "
					"the spec", tree<Node>::get(fm).to_str(),
					std::move(run_failed));
				sol = std::move(*r.merge_take(std::move(played)));
				run_builds_none = true;
				run_outputs = compile_detail::spec_outputs<Node>(
					played_spec);
				// No program solves each step here, so the table is the
				// program at any size; 0 is the user's choice of none.
				if (compile_max_table_edges == 0)
					return r.with_error(code::unsupported_operation, verb
						+ ": `run` builds no program for the spec, and "
						"compile-max-table-edges 0 allows no table of the "
						"strategy of the game that decides it, so no "
						"program was built");
				// the edges of the table, one per cube of a guard
				const size_t edges =
					codegen_detail::table_edge_count(sol->aut);
				r.warning(verb + ": `run` builds no program for the spec, "
					"so the program plays the machine of the strategy of "
					"the game that decides it",
					{{label::value, std::to_string(edges) + " edges"}});
			} else {
				r.append(std::move(run_failed));
				append_rejected_candidate(r, "the game that decides the "
					"spec gives no machine for a program to play",
					tree<Node>::get(fm).to_str(),
					std::move(played).report());
				// the verdict `realizable` gives, without its decision
				// output
				auto real = [&] {
					struct quiet_decision {
						bool saved = std::exchange(
							ltl_decision_output_on, false);
						~quiet_decision() {
							ltl_decision_output_on = saved;
						}
					} quiet;
					return api<Node>::decide_realizable(fm);
				}();
				if (!real.has_value()) {
					r.merge(std::move(real));
					return close_without_verdict(r, verb + ": ");
				}
				const bool realizable = real.value();
				r.merge(std::move(real));
				if (!realizable) return r.with_error(code::unsat,
					verb + ": spec is UNREALIZABLE");
				return r.with_error(code::unsupported_operation,
					verb + ": the spec is realizable, but neither `run` nor "
					"the game that decides it gives a strategy a program "
					"can play (see above), so no program was built");
			}
		}
	}

	// 3. Build the program_desc of the strategy via the one data-driven
	// emit path (build_program_desc picks flag-only vs witness-bearing
	// itself; this wraps that choice rather than repeating it). A
	// synthesis-time refusal (PWR x witness, or a witness owner that
	// declines) surfaces here as a compile error, not a crash.
	program_desc d;
	if (sol) {
		const std::string class_name = "tau_program";
		auto table = build_program_desc<Node>(*sol, class_name,
			/*revisable=*/false,
			definitions<Node>::instance().get_io_context());
		if (table.has_value()) d = r.merge_take(std::move(table)).value();
		else if (run_builds_none) {
			r.merge(std::move(table));
			return r.with_error(code::unsupported_operation, verb + ": "
				"`run` builds no program for the spec, and the machine of "
				"the strategy of the game that decides it has no table a "
				"program can carry (see above), so no program was built");
		} else if (report_has_code(table.report(),
			code::unsupported_operation))
		{
			// The table cannot be written (an atom holds a constant its
			// algebra cannot write in C++): the program solves each
			// step, as `run` does.
			auto sc = r.open(messages::rejected_candidate);
			r.warning(verb + ": the strategy has no table the program "
				"can carry, so the program follows `run`",
				{{label::value, truncate_for_message(spec_src)}});
			report cand = std::move(table).report();
			cand.demote_errors_to_warnings();
			r.append(std::move(cand));
			sol.reset();
			solves_each_step = true;
		} else {
			r.merge(std::move(table));
			return r;
		}
	}
	d.spec_src = spec_src;
	d.options = compile_detail::generated_under_options();
	d.charvar = pretty_printer_charvar;
	// A stream the strategy reads no atom of still prints, as in `run`, and
	// so does one the spec names that its normalization dropped.
	if (sol) compile_detail::add_written_outputs<Node>(run_outputs, written);
	if (sol) for (const auto& [name, type] : run_outputs) {
		if (std::ranges::any_of(d.output_streams,
			[&](const auto& s) { return s.name == name; })) continue;
		stream_desc sd;
		sd.name = name;
		sd.ba_type = type;
		auto& ctx = *definitions<Node>::instance().get_io_context();
		tref var = build_canonized_io_var<Node>(name);
		if (auto it = ctx.outputs.find(var);
			it != ctx.outputs.end() && it->second != 0)
		{
			sd.bind = stream_desc::binding::file;
			sd.filename = dict(it->second);
		}
		d.output_streams.push_back(std::move(sd));
	}

	// Every flag output field must key its stream on a single variable --
	// emit_main's flag_outputs list has no other way to name its guard slot.
	for (size_t k = 0; k < d.flag_output_vars.size(); ++k)
		if (d.flag_output_vars[k].empty())
			return r.with_error(code::internal_error, verb + ": flag output '"
				+ d.outputs[k].prop + "' has no single variable "
				"to key its stream on; the artifact cannot be emitted");

	// Made only now, so a spec refused above leaves no directory behind.
	stdfs::create_directories(bdir, ec);
	if (ec) return r.with_error(code::io_error,
		verb + ": cannot create output dir " + bdir.string()
		+ ": " + ec.message());

	// The marker first: a write that fails below leaves a directory `tau gen`
	// made, and the marker lets a later `tau gen -o` into it.
	TAU_TRY(bool marker_written, compile_detail::write_artifact_text(
		bdir / compile_detail::artifact_marker_file, "tau artifact\n", verb));
	(void)marker_written;

	// 4. Emit the artifact's main.cpp: the table main playing the
	// strategy, or the solving main.
	{
		std::ofstream f(bdir / "main.cpp");
		if (!f) return r.with_error(code::io_error,
			verb + ": cannot write main.cpp in " + bdir.string());
		if (solves_each_step) compile_detail::emit_solving_main(d, f);
		else compile_detail::emit_main(d, f);
		f.close();
		if (!f) return r.with_error(code::io_error,
			verb + ": cannot write main.cpp in " + bdir.string());
	}

	// 5. Emit CMakeLists.txt from the template compiled into tau.
	TAU_TRY(bool cmake_written, compile_detail::write_artifact_cmake(
		bdir.string(), exe_name, verb));
	(void)cmake_written;

	// 6. Emit the presets, the platform map and the toolchain they name, from
	// the same templates compiled into tau. No SDK is consulted: `tau gen` is
	// code generation only, and the artifact carries no path of this machine.
	TAU_TRY(bool presets_written, compile_detail::write_artifact_presets(
		bdir.string(), verb));
	(void)presets_written;

	codegen_result res;
	res.exe_path = bdir.string();
	return r.with_assert_check_value(std::move(res));
}

/** @internal @copydoc compile_spec @endinternal */
template <NodeType Node>
result<codegen_result> compile_spec(
	const std::string& spec_src,
	const std::string& out_exe,
	const std::string& build_dir,
	const std::string& cxx,
	const std::string& preset,
	const std::vector<std::string>& extra_args,
	const std::string& sdk_dir,
	bool machine)
{
	namespace stdfs = std::filesystem;
	result<codegen_result> r;

	// 1. Emit the artifact (parse, synthesize, write main.cpp and the project
	// files from the templates compiled into tau). The messages name the verb.
	TAU_TRY(auto gen, gen_spec<Node>(spec_src, build_dir, "program",
		"compile", machine));

	// 2. Build through the SDK's cmake script, which writes its logs into the
	// artifact dir and prints the failing stage. Without --preset the build is
	// native: the SDK of the running tau, found by the path of its binary, and
	// the compiler that built it. With --preset the name maps to a platform whose
	// SDK box and toolchain build the artifact.
	std::string dest = out_exe.empty()
		? (stdfs::path(gen.exe_path) / "program").string()
		: out_exe;
	if (preset.empty()) {
		TAU_TRY(std::string found, resolve_sdk_dir("", sdk_dir));
		TAU_TRY(std::string built, compile_detail::run_compile_script(
			found, gen.exe_path, dest, cxx, "", extra_args, found,
			true));
		codegen_result res;
		res.exe_path = std::move(built);
		return r.with_assert_check_value(std::move(res));
	}
	TAU_TRY(std::string platform, compile_detail::preset_platform(preset));
	TAU_TRY(std::string found, resolve_sdk_dir(platform, sdk_dir));
	// The SDK the configure resolves dependencies from is the platform's box
	// when this tree has it, else the box that was found.
	std::string target_sdk = sdk_dir;
	if (target_sdk.empty()) {
		target_sdk = compile_detail::platform_sdk_dir(platform);
		if (target_sdk.empty()) target_sdk = found;
	}
	TAU_TRY(std::string built, compile_detail::run_compile_script(
		found, gen.exe_path, dest, cxx, platform, extra_args, target_sdk,
		false));

	codegen_result res;
	res.exe_path = std::move(built);
	return r.with_assert_check_value(std::move(res));
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TAU_COMPILE_TMPL_H__
