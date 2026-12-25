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

// @p s as a C++ string literal.
inline std::string quoted(const std::string& s) {
	return "\"" + idni::escapes::encode(s, idni::escapes::c_like) + "\"";
}

// Writes to f a static array of @p type named @p name, one item a line, and
// nothing when there is no item: the program's lists are empty by default.
inline void emit_array(std::ostream& f, const std::string& type,
	const std::string& name, const std::vector<std::string>& items)
{
	if (items.empty()) return;
	f << "static const " << type << " " << name << "[] = {\n";
	for (const auto& i : items) f << "\t" << i << ",\n";
	f << "};\n";
}

// Writes to f the start of every program: the header (program_main.h), and
// the specification of d with its options as the function `spec`.
inline void emit_main_head(const program_desc& d, std::ostream& f) {
	f << "// Generated by tau from the specification below; generate it again "
		"rather than\n// edit it. The tau library it links runs it.\n"
		"#include \"program_main.h\"\n\n"
		"namespace program = ::idni::tau_lang::program;\n\n";
	std::vector<std::string> options;
	for (const auto& [name, text] : d.options)
		options.push_back("{ " + quoted(name) + ", " + quoted(text) + " }");
	emit_array(f, "program::option", "options", options);
	f << "\nstatic program::settings spec() {\n"
		"\tprogram::settings s;\n"
		"\ts.spec = " << quoted(d.spec_src) << ";\n";
	if (!options.empty()) f << "\ts.options = options;\n";
	if (!d.charvar) f << "\ts.charvar = false;\n";
	f << "\treturn s;\n}\n\n";
}

// Writes to f the program of a strategy: the data program::run_table plays,
// with the @p warnings it gives before its first step.
inline void emit_main(const program_desc& d, std::ostream& f,
	const std::vector<std::string>& warnings = {})
{
	emit_main_head(d, f);
	auto number = [](auto n) { return std::to_string(n); };
	auto file = [](const std::string& name) {
		return name.empty() ? std::string("nullptr") : quoted(name);
	};

	std::vector<std::string> types;
	for (const auto& e : d.ba_type_table) {
		const char* kind = e.kind == ba_type_entry::recipe::reserved
			? "reserved" : e.kind == ba_type_entry::recipe::family
			? "family" : "syntactic";
		types.push_back(std::string("{ program::ba_type::") + kind + ", "
			+ quoted(e.name) + ", "
			+ (e.param ? number(int{ *e.param }) : "-1") + ", "
			+ number(e.id) + " }");
	}
	emit_array(f, "program::ba_type", "types", types);

	// Each value once, however many edges give it.
	std::map<std::string, size_t> atom_index;
	std::map<std::pair<std::string, std::string>, size_t> value_index;
	f << "\nstatic void terms(program::term_table& t) {\n";
	if (d.atoms.empty() && d.constants.empty()) f << "\t(void) t;\n";
	for (const auto& a : d.atoms) {
		atom_index.emplace(a.prop, atom_index.size());
		f << "\tt.atom(" << quoted(a.prop) << ", " << a.ground_expr
			<< ");\n";
	}
	for (const auto& from : d.edges)
		for (const auto& e : from)
			for (const auto& w : e.witness_ctors)
				if (value_index.emplace(w, value_index.size()).second)
					f << "\tt.value(" << quoted(w.first) << ", "
						<< w.second << ");\n";
	if (d.data_game) for (const auto& h : d.history)
		f << "\tt.history(" << h << ");\n";
	for (const auto& c : d.constants)
		f << "\tt.constant(" << quoted(c.name) << ", " << c.ba_type << ", "
			<< c.value << ");\n";
	f << "}\n\n";

	const size_t guard_size = d.inputs.size() + d.step_guard_ks.size()
		+ d.flag_output_vars.size();
	std::vector<std::string> edges;
	for (size_t s = 0; s < d.edges.size(); ++s)
		for (const auto& e : d.edges[s]) {
			// a guard shorter than its slots leaves the rest free
			std::string line = number(s) + ", " + number(e.dst) + ", ";
			for (size_t k = 0; k < guard_size; ++k)
				line += " " + number(k < e.guard.size()
					? int{ e.guard[k] } : 0) + ",";
			line += "  " + number(e.witness_ctors.size());
			for (const auto& w : e.witness_ctors)
				line += ", " + number(value_index.at(w));
			line += ",  " + number(e.witness_template_props.size());
			for (size_t k = 0; k < e.witness_template_props.size(); ++k) {
				const bool negated = k < e.witness_template_negated.size()
					&& e.witness_template_negated[k];
				const bool counter
					= k < e.witness_template_is_counter.size()
					&& e.witness_template_is_counter[k];
				line += ", " + number(4 * atom_index.at(
						e.witness_template_props[k])
					+ (negated ? 1 : 0) + (counter ? 2 : 0));
			}
			edges.push_back(std::move(line));
		}
	emit_array(f, "std::int32_t", "edges", edges);

	std::vector<std::string> inputs, step_guards, flags;
	for (const auto& i : d.inputs) inputs.push_back(quoted(i.prop));
	for (auto k : d.step_guard_ks) step_guards.push_back(number(k));
	for (const auto& v : d.flag_output_vars) flags.push_back(quoted(v));
	emit_array(f, "char* const", "inputs", inputs);
	emit_array(f, "std::int32_t", "step_guards", step_guards);
	emit_array(f, "char* const", "flag_outputs", flags);

	auto streams = [&](const std::vector<stream_desc>& from) {
		std::vector<std::string> out;
		for (const auto& s : from)
			out.push_back("{ " + quoted(s.name) + ", " + number(s.ba_type)
				+ ", " + (s.bind == stream_desc::binding::file
					? quoted(s.filename) : "nullptr") + " }");
		return out;
	};
	const auto input_streams = streams(d.input_streams),
		output_streams = streams(d.output_streams);
	emit_array(f, "program::stream", "input_streams", input_streams);
	emit_array(f, "program::stream", "output_streams", output_streams);

	std::vector<std::string> tuples;
	for (size_t i = 0; i < d.adt_streams.size(); ++i) {
		const auto& a = d.adt_streams[i];
		const std::string members = "members_" + number(i);
		std::vector<std::string> items;
		for (size_t k = 0; k < a.members.size(); ++k) {
			const auto& m = a.members[k];
			const std::string path = members + "_" + number(k);
			std::vector<std::string> names;
			for (const auto& p : m.path) names.push_back(quoted(p));
			emit_array(f, "char* const", path, names);
			items.push_back("{ " + (names.empty() ? "{}" : path) + ", "
				+ quoted(m.name) + ", " + number(m.ba_type) + " }");
		}
		emit_array(f, "program::tuple_member", members, items);
		tuples.push_back("{ " + quoted(a.root) + ", " + quoted(a.type)
			+ (a.is_input ? ", true, " : ", false, ") + file(a.filename)
			+ ", " + (items.empty() ? "{}" : members) + " }");
	}
	emit_array(f, "program::tuple_stream", "tuple_streams", tuples);

	std::vector<std::string> said;
	for (const auto& w : warnings) said.push_back(quoted(w));
	emit_array(f, "char* const", "warnings", said);

	f << "\nint main(int argc, char** argv) {\n"
		"\tprogram::table t;\n"
		"\tt.terms = terms;\n"
		"\tt.bool_carrier = " << d.bool_carrier << ";\n"
		"\tt.states = " << d.num_states << ";\n"
		"\tt.initial_state = " << d.initial_state << ";\n";
	auto set = [&](const char* list, const auto& items) {
		if (!items.empty())
			f << "\tt." << list << " = " << list << ";\n";
	};
	set("types", types), set("edges", edges);
	set("inputs", inputs), set("step_guards", step_guards);
	set("flag_outputs", flags), set("input_streams", input_streams);
	set("output_streams", output_streams), set("tuple_streams", tuples);
	set("warnings", said);
	f << "\tt.lookback = " << d.lookback << ";\n"
		"\tt.highest_initial_pos = " << d.highest_initial_pos << ";\n";
	if (d.data_game) f << "\tt.from_start = true;\n";
	f << "\treturn program::run_table(argc, argv, spec(), t);\n}\n";
}

// Writes to f the program of a spec `run` executes by solving as it goes: it
// executes the embedded spec with the same interpreter.
inline void emit_solving_main(const program_desc& d, std::ostream& f) {
	emit_main_head(d, f);
	f << "int main(int argc, char** argv) {\n"
		"\treturn program::run_spec(argc, argv, spec());\n}\n";
}

// Adds to @p said the lines a print of the warnings of @p rep writes, from its
// node @p from on, each line once.
inline void add_warnings(std::vector<std::string>& said, const report& rep,
	size_t from = 0)
{
	for (size_t i = from; i < rep.nodes().size(); ++i)
		if (const auto& n = rep.nodes()[i];
			!n.printed && diag::is_warning(n.tag))
				if (std::string line = rep.format_message(i);
					std::ranges::find(said, line) == said.end())
						said.push_back(std::move(line));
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
	// the update stream u of a revising spec, which a table does not read,
	// and the input this, which is the spec
	const size_t tau_id = get_ba_type_id<Node>(tau_type<Node>());
	for (tref v : tau::get(fm).select_top(is_child<Node, tau::io_var>)) {
		const bool input = tau::get(v).is_input_variable();
		if (get_var_name<Node>(v) != (input ? "this" : "u")
			|| find_ba_type<Node>(v) != tau_id) continue;
		return r.with_error(code::unsupported_operation, input
			? "the spec reads itself through the input this, and a table "
				"has no spec to give it"
			: "the spec revises itself through its update stream u, which "
				"a table does not follow");
	}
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
	auto& ctx = *definitions<Node>::instance().get_io_context();
	// a stream is an output by its declaration, by its name only without
	// one: `o5 := in console` is an input, as `run` reads it
	for (tref v : streams_as_written<Node>(ctx, written)) {
		if (tau::get(v).is_input_variable()
			|| interpreter<Node>::is_excluded_output(v)) continue;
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

// The uninterpreted constants of the specification @p written with the values
// @p run chose, in the order of the text. An unsupported_operation error for
// one that has no value, which the run gives it when an input names it, and
// for a value its algebra does not write.
template <NodeType Node>
result<std::vector<program_desc::chosen_constant>> constants_of_run(
	const interpreter<Node>& run, tref written)
{
	result<std::vector<program_desc::chosen_constant>> r;
	std::vector<program_desc::chosen_constant> out;
	const assignment<Node> chosen = run.chosen_constants();
	for (const std::string& name
		: constants_in_text_order<Node>(trefs{ written }))
	{
		const size_t before = out.size();
		for (const auto& [c, v] : chosen) {
			const auto [of, type] = uconst_name_and_type<Node>(c);
			if (of != name) continue;
			TAU_TRY(std::string value,
				codegen_detail::build_atom_term_expr<Node>(v, type));
			out.push_back({ name, type, std::move(value) });
		}
		if (out.size() == before)
			return r.with_error(code::unsupported_operation,
				"the run chose no value for a constant of the "
				"specification", {{label::name, name}});
	}
	return r.with_value(std::move(out));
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
	std::string early;
	if (early_time_warnings_on()) {
		tau_spec<Node> checked;
		if (checked.parse(spec_src) && checked.get().has_value())
			early = early_time_warning<Node>(checked.as_written());
		if (!early.empty()) r.warning(early);
	}
	// What `run` says before its first step, in its order (get_interpreter).
	// A program with a table does not read the spec, and says it from here.
	std::vector<std::string> warnings;
	const size_t first_warning = r.report().nodes().size();
	const typed_text_scope typed(spec_src, &is_declared_stream<Node>);
	auto read = tau_api::get_spec_as_written(spec_src);
	if (!read.has_value()) {
		r.merge(std::move(read));
		return r;
	}
	tref spec_tree = read.value();
	if (!spec_tree) return r.with_error(code::parse_error,
		verb + ": failed to parse spec");
	// A main part of type tau is the set of programs it denotes: the
	// program plays its compiled specification, as `run` plays it
	// (make_interpreter, verdict_machine), its hidden streams solved and
	// never printed, its universe inputs fed by the program itself.
	// the warnings `run` gives about the spec as written (get_interpreter),
	// and after them those of the reading
	warn_dead_time_constraints<Node>(spec_tree, r);
	warn_next_operator_names<Node>(spec_tree, r);
	warn_implicit_always<Node>(spec_tree, r);
	r.append(std::move(read).report());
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
		TAU_TRY(fm, normalizer_keeping_parts<Node>(applied, true));
	}
	// fm is checked before make_interpreter runs, so it is never a bare-reparsed atom.
	TAU_TRY(bool has_free, has_free_vars<Node>(fm));
	if (has_free) return r.with_error(code::invalid_argument,
		"the specification contains free variables");
	compile_detail::add_warnings(warnings, r.report(), first_warning);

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
	// the output streams `run` prints and the input streams it opens, with
	// their types
	std::vector<std::pair<std::string, size_t>> run_outputs, run_inputs;
	// the last step before which `run` asks nobody whether to go on
	std::optional<int_t> run_unasked;
	// the uninterpreted constants at the values `run` chose
	result<std::vector<program_desc::chosen_constant>> constants(
		std::vector<program_desc::chosen_constant>{});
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
		auto run_r = [&] {
			const program_takes_table_scope table;
			return interpreter<Node>::make_interpreter(fm,
				compile_detail::without_files(
					*definitions<Node>::instance().get_io_context()));
		}();
		if (run_r.has_value()) {
			const auto& run = run_r.value();
			compile_detail::add_warnings(warnings, run_r.report());
			for (const auto& [var, _] : run.outputs)
				if (!interpreter<Node>::is_excluded_output(var))
					run_outputs.emplace_back(get_var_name<Node>(var),
						run.ctx.type_of(var));
			for (const auto& [var, _] : run.inputs)
				run_inputs.emplace_back(get_var_name<Node>(var),
					run.ctx.type_of(var));
			// a run revises its spec with what the update stream u carries,
			// and gives the spec to a reader of the input this: only a
			// solving program has the spec
			auto has_tau_stream = [](const auto& streams, const char* name) {
				return std::ranges::any_of(streams, [&](const auto& s) {
					return s.first == name && s.second
						== get_ba_type_id<Node>(tau_type<Node>()); });
			};
			const bool revises = has_tau_stream(run_outputs, "u");
			const bool reads_itself = has_tau_stream(run_inputs, "this");
			// the edges of the table, one per cube of a guard
			const size_t edges = run.cached_solution
				? codegen_detail::table_edge_count(
					run.cached_solution->aut) : 0;
			const size_t max_edges = compile_max_table_edges;
			const bool has_table = run.plays_data_game()
				&& run.cached_solution && run.cached_solution->data_game;
			if (has_table && !revises && !reads_itself && max_edges > 0
				&& edges <= max_edges)
			{
				sol = *run.cached_solution;
				run_unasked = run.last_unasked_step();
				constants = compile_detail::constants_of_run<Node>(
					run, written);
			} else {
				solves_each_step = true;
				// `run` plays a machine the program does not carry: the
				// program solves as `run` does, and the user is told why.
				if (has_table) {
					const char* why = revises
						? "the spec revises itself through `u`"
						: reads_itself
						? "the spec reads itself through `this`"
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
		if (table.has_value() && !constants.has_value()) table
			= result<program_desc>(std::move(constants).report());
		if (table.has_value()) {
			d = r.merge_take(std::move(table)).value();
			d.constants = std::move(constants.value());
		}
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
	// An input no atom reads is opened too, and widens the prompts.
	auto complete = [](std::vector<stream_desc>& streams,
		const std::vector<std::pair<std::string, size_t>>& of_run,
		const auto& bound)
	{
		for (const auto& [name, type] : of_run) {
			if (std::ranges::any_of(streams,
				[&](const auto& s) { return s.name == name; })) continue;
			stream_desc sd;
			sd.name = name;
			sd.ba_type = type;
			if (auto it = bound.find(build_canonized_io_var<Node>(name));
				it != bound.end() && it->second != 0)
			{
				sd.bind = stream_desc::binding::file;
				sd.filename = dict(it->second);
			}
			streams.push_back(std::move(sd));
		}
	};
	if (sol) {
		const auto& ctx = *definitions<Node>::instance().get_io_context();
		complete(d.output_streams, run_outputs, ctx.outputs);
		complete(d.input_streams, run_inputs, ctx.inputs);
		// `run` asks nobody whether to go on before the last fixed step of
		// the spec it plays, which the run tells: fm still names the fixed
		// steps that the values of the constants settle, and a set of
		// programs keeps its own inside a constant. A machine names none: its
		// atoms read the step played. Without a run fm has to tell.
		d.highest_initial_pos = run_unasked ? static_cast<int>(*run_unasked)
			: std::max(d.highest_initial_pos, static_cast<int>(
				get_max_initial<Node>(tree<Node>::get(fm).select_top(
					is_child<Node, tree<Node>::io_var>))));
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
		if (!early.empty()) warnings.push_back(early);
		if (solves_each_step) compile_detail::emit_solving_main(d, f);
		else compile_detail::emit_main(d, f, warnings);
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
