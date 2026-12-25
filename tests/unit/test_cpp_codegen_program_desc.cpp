// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests for the data-driven emit path: program_desc construction,
// emit_program's output, and the codegen::strategy runtime semantics.

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"
#include "codegen_strategy.h"
#include "ltl_aba.h"
#include "tau_compile.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace idni::tau_lang;

namespace {

// This suite's scratch directory; the same name gives the same path in one
// process. tau_test_tmp removes it when the process exits.
static const std::filesystem::path& suite_scratch_dir() {
	static const std::filesystem::path dir =
		tau_test_tmp("test_cpp_codegen_program_desc");
	return dir;
}

hoa_automaton echo_spec() {
	hoa_automaton a;
	a.num_states = 1;
	a.initial_state = 0;
	a.aps = {"in_sig", "out_sig"};
	a.edges.resize(1);
	a.edges[0].push_back(hoa_edge{"0&1",   0, false});
	a.edges[0].push_back(hoa_edge{"!0&!1", 0, false});
	a.state_accepting = {false};
	return a;
}

// Per-process scratch directory, unique per checkout (no fixed /tmp names).
const std::string& cg_tmp_dir() {
	static const std::string dir = tau_test_tmp("cg_program_desc").string();
	return dir;
}
const std::string cg_tmp(const std::string& name) {
	return cg_tmp_dir() + "/" + name;
}

// Write `header_src` + `main_src` to the scratch dir, compile with the host
// compiler, run, return the first stdout line ("" on any failure).
std::string compile_and_run(
    const std::string& header_src,
    const std::string& main_src,
    const std::string& tag)
{
	const std::string hdr  = cg_tmp("_tau_cg_pd_" + tag + ".h");
	const std::string mainf = cg_tmp("_tau_cg_pd_" + tag + "_main.cpp");
	const std::string exe  = cg_tmp("_tau_cg_pd_" + tag + "_exe")
		+ tau_test_exe_suffix();
	{ std::ofstream f(hdr); f << header_src; }
	{ std::ofstream f(mainf); f << main_src; }
	if (!tau_test_compile(exe, { mainf }, cg_tmp_dir(), 23).ok) return "";
	auto run = tau_test_run({ exe });
	if (run.exit_code != 0) return "";
	std::istringstream out(run.out);
	std::string line;
	std::getline(out, line);
	return line;
}

// Read a tests/codegen_specs/<name> fixture, trying both the ctest working
// directory unit tests run under (tests/) and the repo root (a manually
// invoked binary's likely CWD). Returns "" when neither is found.
std::string read_codegen_spec(const std::string& name) {
	for (const char* prefix : {"codegen_specs/", "tests/codegen_specs/"}) {
		std::ifstream f(std::string(prefix) + name);
		if (f) {
			std::ostringstream ss;
			ss << f.rdbuf();
			return ss.str();
		}
	}
	return "";
}

// Parse via the same spec grammar path gen_spec<Node> uses
// (tau_compile.tmpl.h step 1): get_spec -> get_nso_rr -> nso_rr_apply ->
// normalizer, falling back to the bare-formula grammar.
tref parse_like_compile_spec(const std::string& src) {
	if (auto spec_tree_r = api<node_t>::get_spec(src); spec_tree_r.has_value())
		if (auto nso_rr = get_nso_rr<node_t>(spec_tree_r.value());
		    nso_rr.has_value())
			if (auto applied_r = nso_rr_apply<node_t>(*nso_rr);
			    applied_r.has_value() && applied_r.value())
				if (auto fm_r0 = normalizer<node_t>(applied_r.value());
				    fm_r0.has_value() && fm_r0.value())
					return fm_r0.value();
	auto fm_r = api<node_t>::get_formula(src);
	return fm_r.has_value() ? fm_r.value() : nullptr;
}

} // namespace

namespace {

// A stand-in SDK whose cmake/tau-compile.cmake runs @p body instead of a
// build, for the checks of what run_compile_script makes of the result.
std::string fake_sdk(const std::string& tag, const std::string& body) {
	namespace fs = std::filesystem;
	const fs::path sdk = fs::path(cg_tmp("_tau_fake_sdk_" + tag));
	fs::create_directories(sdk / "cmake");
	std::ofstream(sdk / "cmake" / "tau-compile.cmake") << body;
	fs::create_directories(sdk / "artifact");
	return sdk.string();
}

} // namespace

#ifndef __EMSCRIPTEN__
TEST_SUITE("run_compile_script") {

	TEST_CASE("a native compile uses its own SDK even beside a cross SDK") {
		namespace fs = std::filesystem;
		const fs::path root = cg_tmp("_tau_installed_boxes");
		const auto bin = root / "bin";
		fs::create_directories(bin);
		const std::string own(tau_build_platform);
		const auto other = own == "release-arm64" ? "release" : "release-arm64";
		auto make_box = [](const fs::path& dir) {
			fs::create_directories(dir);
			std::ofstream(dir / "TauConfig.cmake") << "# SDK";
		};
		const auto cross = root / "lib" / "tau" / "sdk" / other
			/ "lib" / "cmake" / "Tau";
		const auto native = root / "lib64" / "tau" / "sdk" / own
			/ "lib" / "cmake" / "Tau";
		make_box(cross);
		CHECK(compile_detail::find_sdk_box(bin, "").empty());
		make_box(native);
		CHECK(fs::path(compile_detail::find_sdk_box(bin, "")) == native);
		CHECK(fs::path(compile_detail::find_sdk_box(bin, other)) == cross);
	}

	TEST_CASE("a flat SDK identifies its platform with its marker") {
		namespace fs = std::filesystem;
		const fs::path bin = cg_tmp("_tau_flat_box");
		const auto box = bin / "cmake" / "Tau";
		fs::create_directories(box / "cmake");
		std::ofstream(box / "TauConfig.cmake") << "# SDK";
		CHECK(compile_detail::find_sdk_box(bin, "").empty());
		std::ofstream(box / "cmake" / "tau-this-platform.txt")
			<< tau_build_platform << "\n";
		CHECK(fs::path(compile_detail::find_sdk_box(bin, "")) == box);
	}

	TEST_CASE("installed boxes of one platform are taken in a fixed order") {
		namespace fs = std::filesystem;
		const fs::path root = cg_tmp("_tau_box_order");
		const auto bin = root / "bin";
		fs::create_directories(bin);
		const std::string own(tau_build_platform);
		auto make_box = [&](const fs::path& lib_dir) {
			const auto dir = lib_dir / "tau" / "sdk" / own / "lib"
				/ "cmake" / "Tau";
			fs::create_directories(dir);
			std::ofstream(dir / "TauConfig.cmake") << "# SDK";
			return dir;
		};
		// Multiarch dirs in lexical order, whatever order they were made in.
		make_box(root / "lib" / "z-linux-gnu");
		const auto a = make_box(root / "lib" / "a-linux-gnu");
		CHECK(fs::path(compile_detail::find_sdk_box(bin, "")) == a);
		// lib64 before any multiarch dir, lib before lib64.
		const auto lib64 = make_box(root / "lib64");
		CHECK(fs::path(compile_detail::find_sdk_box(bin, "")) == lib64);
		const auto lib = make_box(root / "lib");
		CHECK(fs::path(compile_detail::find_sdk_box(bin, "")) == lib);
	}

	TEST_CASE("a build tree keeps its own SDK after its folder is renamed") {
		namespace fs = std::filesystem;
		const fs::path bin = cg_tmp("_tau_renamed_tree") + "/not-the-build-name";
		const auto sdk = bin / "sdk";
		fs::create_directories(sdk);
		std::ofstream(sdk / "TauConfig.cmake") << "# SDK";
		CHECK(fs::path(compile_detail::find_sdk_box(bin, "")) == sdk);
		// A named platform still needs that platform's box.
		CHECK(compile_detail::find_sdk_box(bin, "release-arm64").empty());
	}

	TEST_CASE("a native build returns the program path") {
		const std::string sdk = fake_sdk("native",
			"file(WRITE \"${TAU_OUTPUT}\" \"exe\")\n");
		const std::string out = cg_tmp("_tau_fake_native_prog");
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "", {});
		REQUIRE(r.has_value());
		CHECK(r.value() == out);
		CHECK(std::filesystem::exists(out));
	}

	// The script writes a wasm program as TAU_OUTPUT.js and TAU_OUTPUT.wasm.
	TEST_CASE("a wasm build returns the js loader beside its wasm") {
		const std::string sdk = fake_sdk("wasm",
			"file(WRITE \"${TAU_OUTPUT}.js\" \"js\")\n"
			"file(WRITE \"${TAU_OUTPUT}.wasm\" \"wasm\")\n");
		const std::string out = cg_tmp("_tau_fake_wasm_prog");
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "release-wasm", {});
		REQUIRE(r.has_value());
		CHECK(r.value() == out + ".js");
		CHECK(std::filesystem::exists(out + ".js"));
		CHECK(std::filesystem::exists(out + ".wasm"));
		CHECK(!std::filesystem::exists(out));
	}

	// The Emscripten loader names the module it was linked with, program.wasm,
	// so a pair installed under another name must be pointed at its module.
	TEST_CASE("an installed wasm loader names the module beside it") {
		const std::string sdk = fake_sdk("wasm_name",
			"file(WRITE \"${TAU_OUTPUT}.js\" "
			"\"var f = locateFile('program.wasm');\")\n"
			"file(WRITE \"${TAU_OUTPUT}.wasm\" \"wasm\")\n");
		const std::string out = cg_tmp("_tau_fake_wasm_sim");
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "release-wasm", {});
		REQUIRE(r.has_value());
		std::ifstream in(out + ".js");
		std::string loader((std::istreambuf_iterator<char>(in)),
			std::istreambuf_iterator<char>());
		const auto base = std::filesystem::path(out).filename().string();
		CHECK(loader == "var f = locateFile('" + base + ".wasm');");
		CHECK(compile_detail::retarget_wasm_loader("\"program.wasm\"",
			"a'b") == "\"a\\'b.wasm\"");
		CHECK(compile_detail::retarget_wasm_loader("program.wasm", "program")
			== "program.wasm");
	}

	TEST_CASE("a failed compile leaves unrelated temporary names alone") {
		const auto sdk = fake_sdk("reserved",
			"file(WRITE \"${TAU_OUTPUT}\" \"partial\")\n"
			"message(FATAL_ERROR \"expected failure\")\n");
		const auto out = cg_tmp("_tau_reserved");
		const std::vector<std::string> names = { out, out + ".tau-build",
			out + ".tau-build.js", out + ".tau-build.wasm",
			out + ".tau-build.0.js" };
		for (const auto& name : names) std::ofstream(name) << "keep";
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "", {});
		CHECK(r.has_error());
		for (const auto& name : names) {
			CAPTURE(name);
			std::string value;
			std::ifstream(name) >> value;
			CHECK(value == "keep");
		}
		CHECK_FALSE(std::filesystem::exists(out + ".tau-build.0"));
		CHECK_FALSE(std::filesystem::exists(out + ".tau-build.1"));
	}

	TEST_CASE("a failed build reports the end before trailing blank lines") {
		const auto sdk = fake_sdk("log_tail",
			"string(REPEAT \"\\n\" 9000 blank)\n"
			"message(SEND_ERROR \"end of the build\")\n"
			"message(\"${blank}\")\n");
		const auto out = cg_tmp("_tau_log_tail");
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "", {});
		REQUIRE(r.has_error());
		std::ostringstream why;
		r.print(why);
		CHECK(has(why.str(), "end of the build"));
	}

	TEST_CASE("a reserved wasm pair keeps both files and its reservation") {
		namespace fs = std::filesystem;
		const auto sdk = fake_sdk("busy",
			"file(WRITE \"${TAU_OUTPUT}.js\" \"new\")\n"
			"file(WRITE \"${TAU_OUTPUT}.wasm\" \"new\")\n");
		const auto out = cg_tmp("_tau_busy");
		REQUIRE(fs::create_directory(out + ".tau-install"));
		for (auto suffix : { ".js", ".wasm" }) std::ofstream(out + suffix) << "old";
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "release-wasm", {});
		REQUIRE(r.has_error());
		CHECK(fs::is_directory(out + ".tau-install"));
		for (auto suffix : { ".js", ".wasm" }) {
			std::string value;
			std::ifstream(out + suffix) >> value;
			CHECK(value == "old");
		}
	}

	TEST_CASE("a compile never replaces a directory with a program") {
		const auto sdk = fake_sdk("directory",
			"file(WRITE \"${TAU_OUTPUT}\" \"exe\")\n");
		const auto out = cg_tmp("_tau_keep_dir");
		REQUIRE(std::filesystem::create_directory(out));
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "", {});
		CHECK(r.has_error());
		CHECK(std::filesystem::is_directory(out));
	}

	TEST_CASE("a wasm pair whose module cannot be installed leaves the old loader") {
		const auto sdk = fake_sdk("restore",
			"file(WRITE \"${TAU_OUTPUT}.js\" \"new\")\n"
			"file(WRITE \"${TAU_OUTPUT}.wasm\" \"module\")\n");
		const auto out = cg_tmp("_tau_restore_pair");
		std::ofstream(out + ".js") << "old";
		REQUIRE(std::filesystem::create_directory(out + ".wasm"));
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "release-wasm", {});
		CHECK(r.has_error());
		std::string value;
		std::ifstream(out + ".js") >> value;
		CHECK(value == "old");
		CHECK(std::filesystem::is_directory(out + ".wasm"));
	}

	// The retired option compile-build-timeout used to end a build after its
	// count of seconds, whatever limits the user had set; now it has no
	// effect, so a build that takes longer than it still finishes.
	TEST_CASE("the retired build timeout does not stop a build") {
		const std::string sdk = fake_sdk("slow_ok",
			"execute_process(COMMAND \"${CMAKE_COMMAND}\" -E sleep 3)\n"
			"file(WRITE \"${TAU_OUTPUT}\" \"exe\")\n");
		const std::string out = cg_tmp("_tau_fake_slow_ok_prog");
		const size_t saved = compile_build_timeout;
		api<node_t>::set_compile_build_timeout(1);
		auto r = compile_detail::run_compile_script(sdk, sdk + "/artifact",
			out, "", "", {});
		compile_build_timeout = saved;
		REQUIRE(r.has_value());
		CHECK(r.value() == out);
		CHECK(std::filesystem::exists(out));
	}

	// The limits of the command are the only bound of a build: past the
	// time limit it is ended and the command reaches its limit.
	TEST_CASE("the time limit of the command stops a build that runs too long") {
		const std::string sdk = fake_sdk("slow",
			"execute_process(COMMAND \"${CMAKE_COMMAND}\" -E sleep 60)\n"
			"file(WRITE \"${TAU_OUTPUT}\" \"exe\")\n");
		const std::string out = cg_tmp("_tau_fake_slow_prog");
		const size_t saved_limit = time_limit_param;
		time_limit_param = 1;
		limit_kind reached = limit_kind::none;
		const auto start = std::chrono::steady_clock::now();
		{
			limits_scope command;
			try {
				compile_detail::run_compile_script(sdk,
					sdk + "/artifact", out, "", "", {});
			} catch (const limit_reached& e) { reached = e.kind; }
		}
		const auto took = std::chrono::steady_clock::now() - start;
		time_limit_param = saved_limit;
		CHECK(reached == limit_kind::time);
		CHECK(took < std::chrono::seconds(30));
		CHECK(!std::filesystem::exists(out));
	}

#ifndef _WIN32
	// merge_stderr sends the child's stderr into the captured output.
	TEST_CASE("spawn_capture merges stderr into the output when asked") {
		spawn_options opts;
		opts.merge_stderr = true;
		auto r = spawn_capture({ "sh", "-c", "echo to_out; echo to_err 1>&2" },
			10, [](int c) { return c == 0; }, opts);
		REQUIRE(r.has_value());
		CHECK(has(r.value(), "to_out"));
		CHECK(has(r.value(), "to_err"));
	}
#endif
}
#endif

TEST_SUITE("cpp_codegen_program_desc") {

	TEST_CASE("generated_under_options leaves out the compile's budgets and "
		"strategy export but keeps a program option") {
		option_text_guard time_limit("time-limit", "120");
		option_text_guard memory_limit("memory-limit", "4096");
		option_text_guard export_kind("ltl-export-strategy", "hoa");
		option_text_guard export_file("ltl-export-strategy-file",
			"strat.hoa");
		option_text_guard kept("ltl-self-check-steps", "7");
		const auto options = compile_detail::generated_under_options();
		auto has_name = [&](const std::string& name) {
			return std::ranges::any_of(options,
				[&](const auto& o) { return o.first == name; });
		};
		CHECK_FALSE(has_name("time-limit"));
		CHECK_FALSE(has_name("memory-limit"));
		CHECK_FALSE(has_name("ltl-export-strategy"));
		CHECK_FALSE(has_name("ltl-export-strategy-file"));
		CHECK(has_name("ltl-self-check-steps"));
	}

	TEST_CASE("the emitted CMakeLists links the SDK and names the target") {
		const std::string cm = compile_detail::artifact_cmake_text("probe");
		CHECK(cm.find("find_package(Tau") != std::string::npos);
		CHECK(cm.find("TAU::TAU") != std::string::npos);
		CHECK(cm.find("add_executable(${TAU_ARTIFACT_EXE_NAME} main.cpp)")
			!= std::string::npos);
		CHECK(cm.find("set(TAU_ARTIFACT_EXE_NAME \"probe\"")
			!= std::string::npos);
	}

	// The table main replays step guards, a syntactic type, a negated
	// witness template and counter flags, and stops at the edges it has.
	TEST_CASE("emit_main writes the step guards and a syntactic type replay") {
		program_desc d;
		d.num_states = 2;
		d.step_guard_ks = { 2, 5 };
		ba_type_entry te;
		te.kind = ba_type_entry::recipe::syntactic;
		te.name = "probe_type";
		te.id = 7;
		d.ba_type_table.push_back(te);
		d.edges.resize(1);
		edge_desc e;
		e.guard = { 1 };
		e.witness_template_props = { "p0", "p1" };
		e.witness_template_negated = { true };
		e.witness_template_is_counter = { true, false };
		d.edges[0].push_back(e);
		d.atoms = { { "p0", "make_p0()" }, { "p1", "make_p1()" } };
		std::ostringstream os;
		compile_detail::emit_main(d, os);
		const std::string s = os.str();
		CHECK(has(s, "{ program::ba_type::syntactic, \"probe_type\", -1, 7 }"));
		CHECK(has(s, "step_guards[] = {\n\t2,\n\t5,\n};"));
		CHECK(has(s, "t.atom(\"p0\", make_p0());\n\tt.atom(\"p1\", make_p1());"));
		// from 0 to 0, the guards 1 and free, no value, the negation of
		// atom 0 at the counter's step and atom 1
		CHECK(has(s, "edges[] = {\n\t0, 0,  1, 0,  0,  2, 3, 4,\n};"));
	}

	// A witness goes to the output its edge names, also when two outputs
	// give the same C++ name (a tuple member o.a beside a stream o_a).
	TEST_CASE("emit_main writes each witness to the stream of its output") {
		program_desc d;
		d.num_states = 1;
		d.outputs = { { "o.a", "o_a", field_kind::witness },
			{ "o_a", "o_a", field_kind::witness } };
		d.edges.resize(1);
		edge_desc e;
		e.witness_ctors = { { "o.a", "make_a()" }, { "o_a", "make_b()" } };
		d.edges[0].push_back(e);
		std::ostringstream os;
		compile_detail::emit_main(d, os);
		const std::string s = os.str();
		CHECK(has(s, "t.value(\"o.a\", make_a());\n"
			"\tt.value(\"o_a\", make_b());"));
		CHECK(has(s, "edges[] = {\n\t0, 0,   2, 0, 1,  0,\n};"));
	}

	TEST_CASE("emit_main starts at the first edge and shares repeated values") {
		program_desc d;
		d.num_states = 3;
		d.edges.resize(3);
		edge_desc e;
		e.witness_ctors = {{"o", "make_o()"}};
		d.edges[1].push_back(e);
		d.edges[2].push_back(e);
		std::ostringstream os;
		compile_detail::emit_main(d, os);
		const auto s = os.str();
		REQUIRE(has(s, "t.value(\"o\", make_o());"));
		CHECK(s.find("t.value(") == s.rfind("t.value("));
		CHECK(has(s, "edges[] = {\n\t1, 0,   1, 0,  0,\n\t2, 0,   1, 0,  0,\n};"));
		CHECK(has(s, "\tt.edges = edges;\n"));
	}

	// What `run` says before its first step, as strings of C++.
	TEST_CASE("emit_main writes the warnings the program gives") {
		program_desc d;
		d.num_states = 1;
		d.edges.resize(1);
		std::ostringstream os;
		compile_detail::emit_main(d, os, { "write \"1\"", "and {1}" });
		CHECK(has(os.str(),
			"warnings[] = {\n\t\"write \\\"1\\\"\",\n\t\"and {1}\",\n};"));
		CHECK(has(os.str(), "\tt.warnings = warnings;\n"));
		std::ostringstream none;
		compile_detail::emit_main(d, none);
		CHECK_FALSE(has(none.str(), "warnings"));
		CHECK_FALSE(has(none.str(), "edges"));
	}

	// ── (a) build_program_desc_prop + emit_program ──────────────────────────

	TEST_CASE("build_program_desc_prop: structural shape") {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_dd").value();
		CHECK(d.class_name == "echo_dd");
		CHECK(d.num_states == 1);
		CHECK(d.initial_state == 0);
		CHECK(d.inputs.size() == 1);
		CHECK(d.outputs.size() == 1);
		CHECK(d.inputs[0].prop == "in_sig");
		CHECK(d.inputs[0].kind == field_kind::flag);
		CHECK(d.outputs[0].prop == "out_sig");
		CHECK(d.outputs[0].kind == field_kind::flag);
		CHECK_FALSE(d.revisable);
		CHECK_FALSE(d.needs_tau_link);
		REQUIRE(d.edges.size() == 1);
		CHECK(d.edges[0].size() == 2);
		// guard layout: [input][flag outputs] -- 2 entries per edge.
		for (auto& e : d.edges[0]) CHECK(e.guard.size() == 2);
	}

	TEST_CASE("emit_program: echo spec structural checks") {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_dd2").value();
		std::ostringstream os;
		emit_program(d, os);
		std::string s = os.str();
		CHECK(has(s, "class echo_dd2 {"));
		CHECK(has(s, "struct inputs"));
		CHECK(has(s, "struct outputs"));
		CHECK(has(s, "bool in_sig"));
		CHECK(has(s, "bool out_sig"));
		CHECK(has(s, "outputs step(const inputs&"));
		// Flag-only path is table-driven internally.
		CHECK(has(s, "strategy_step"));
		CHECK(has(s, "struct strategy"));
		// No PWR surface requested.
		CHECK_FALSE(has(s, "void revise("));
	}

	TEST_CASE("emit_program: a field name that cannot be a struct member is refused") {
		// The same echo automaton with its output prop renamed: every name
		// below used to be written into `struct outputs` as it stood.
		auto emit_with = [](const std::string& in, const std::string& out) {
			auto a = echo_spec();
			a.aps = {in, out};
			auto d = build_program_desc_prop(a, {in}, {out}, "names_dd")
				.value();
			std::ostringstream os;
			return emit_program(d, os);
		};
		// control: an ordinary name still emits
		CHECK(emit_with("in_sig", "out_sig").has_value());
		// outputs always ends with `bool ok`
		auto ok = emit_with("in_sig", "ok");
		CHECK_FALSE(ok.has_value());
		CHECK(report_has_code(ok.report(), code::invalid_argument));
		// an input called ok is its own struct's member and stays fine
		CHECK(emit_with("ok", "out_sig").has_value());
		// C++ keywords and alternative operator tokens
		for (const char* kw : {"new", "class", "int", "default", "or"}) {
			CHECK_FALSE(emit_with("in_sig", kw).has_value());
			CHECK_FALSE(emit_with(kw, "out_sig").has_value());
		}
		// two props that sanitize alike would merge into one member
		auto two_outputs = [](const std::string& x, const std::string& y) {
			auto a = echo_spec();
			a.aps = {"in_sig", x, y};
			auto d = build_program_desc_prop(
				a, {"in_sig"}, {x, y}, "names_dd").value();
			std::ostringstream os;
			return emit_program(d, os);
		};
		CHECK_FALSE(two_outputs("a-b", "a_b").has_value());
		CHECK(two_outputs("a-b", "a_c").has_value());
	}

	TEST_CASE("emit_program: echo spec compiles and runs (self-contained)"
	          * doctest::skip(!can_spawn_subprocess() || !has_cxx())) {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_dd3").value();
		REQUIRE_FALSE(d.needs_tau_link);
		std::ostringstream os;
		emit_program(d, os);

		std::string main_src =
		    "#include \"_tau_cg_pd_echo.h\"\n"
		    "#include <cstdio>\n"
		    "int main() {\n"
		    "  echo_dd3 c;\n"
		    "  echo_dd3::inputs in;\n"
		    "  in.in_sig = true;\n"
		    "  auto o1 = c.step(in);\n"
		    "  if (!o1.ok || !o1.out_sig) { std::printf(\"FAIL1\\n\"); return 1; }\n"
		    "  in.in_sig = false;\n"
		    "  auto o2 = c.step(in);\n"
		    "  if (!o2.ok || o2.out_sig)  { std::printf(\"FAIL2\\n\"); return 2; }\n"
		    "  std::printf(\"OK\\n\");\n"
		    "  return 0;\n"
		    "}\n";
		auto result = compile_and_run(os.str(), main_src, "echo");
		CHECK(result == "OK");
	}

	// ── (b) PWR x witness refusal ─────────────────────────────────────────

	TEST_CASE("build_program_desc: revisable refuses witness outputs" * doctest::skip(!ltlsynt_available())) {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "refused", /*revisable=*/true);
		CHECK_FALSE(d.has_value());
		CHECK(d.has_error());
		std::ostringstream oss;
		d.print(oss);
		CHECK(has(oss.str(),
			"PWR revision with data-atom outputs is not supported"));
	}

	TEST_CASE("build_program_desc: witness output still builds when not revisable" * doctest::skip(!ltlsynt_available())) {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "witness_ok", /*revisable=*/false);
		REQUIRE(d.has_value());
		bool found_witness = false;
		for (auto& f : d->outputs) if (f.kind == field_kind::witness) found_witness = true;
		CHECK(found_witness);
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		CHECK(has(s, "tref o1"));
		CHECK(has(s, "o.o1 ="));
		CHECK_FALSE(has(s, "void revise("));
	}

	// ── the Mealy view of a strategy of the data game ─────────────────────

	TEST_CASE("build_program_desc: the data game's Mealy view plays from its history") {
		// only the data game decides this spec
		tref fm = parse_like_compile_spec(
			"(sometimes (o2[t]:bv[1] = i2[t-1]:bv[1])) "
			"&& (sometimes ((i1[t-1]:bv[1] = i1[t]:bv[1] "
			"|| i1[t-1]:bv[1] = 1))).");
		REQUIRE(fm != nullptr);
		std::shared_ptr<data_game_strategy<node_t>> data;
		auto full = ltl_to_safety_formula_full<node_t>(fm, &data);
		REQUIRE(full.has_value());
		REQUIRE(data != nullptr);
		REQUIRE(data->view != nullptr);
		auto d = build_program_desc<node_t>(*data->view, "data_game");
		REQUIRE(d.has_value());
		CHECK(d->data_game);
		CHECK(d->history.size() == data->view->history.size());
		std::ostringstream os;
		compile_detail::emit_main(*d, os);
		CHECK(has(os.str(), "t.from_start = true;"));
	}

	TEST_CASE("build_program_desc: a value is held only where no atom of the view leaves a choice") {
		struct { const char* spec; bool held; } cases[] = {
			{ "(always o1[t]:bv[8] = {5}:bv[8]) "
				"&& (sometimes o3[t]:bv[1] = 1).", true },
			{ "(always o1[t]:bv[8] = {0}:bv[8]) "
				"&& (sometimes o3[t]:bv[1] = 1).", true },
			// a value with every bit set is the 1 of its type
			{ "(always o1[t]:bv[8] = {255}:bv[8]) "
				"&& (sometimes o3[t]:bv[1] = 1).", true },
			// up to 16 bits the view chooses the value itself: o1 = {4}
			{ "(always o1[t]:bv[8] & {12}:bv[8] = {4}:bv[8]) "
				"&& (sometimes o3[t]:bv[1] = 1).", true },
			// over it leaves any value whose bits 2 and 3 are 1 and 0
			{ "(always o1[t]:bv[64] & {12}:bv[64] = {4}:bv[64]) "
				"&& (sometimes o3[t]:bv[1] = 1).", false },
			// o2 has one value, and o1 is solved together with it
			{ "(always o1[t]:sbf != i1[t]:sbf) "
				"&& (always o2[t]:bv[8] = {5}:bv[8]) "
				"&& (sometimes o3[t]:bv[1] = 1).", false } };
		for (const auto& c : cases) {
			// o1 and o2 have another type in some of the cases
			compile_detail::scoped_clean_definitions<node_t> clean_defs;
			CAPTURE(c.spec);
			tref fm = parse_like_compile_spec(c.spec);
			REQUIRE(fm != nullptr);
			std::shared_ptr<data_game_strategy<node_t>> data;
			auto full = ltl_to_safety_formula_full<node_t>(fm, &data);
			REQUIRE(full.has_value());
			REQUIRE(data != nullptr);
			REQUIRE(data->view != nullptr);
			auto d = build_program_desc<node_t>(*data->view, "choice");
			REQUIRE(d.has_value());
			for (const auto& f : d->outputs)
				CHECK((f.kind == field_kind::witness_template) != c.held);
			for (const auto& es : d->edges) for (const auto& e : es) {
				CHECK(e.witness_ctors.empty() != c.held);
				CHECK(e.witness_template_props.empty() == c.held);
			}
		}
	}

	// ── a strategy whose atoms read earlier outputs ───────────────────────

	// The solution of spec, whose reads before step 0 the solver chooses
	// the values of. The entries of the api refuse such a statement, so
	// it is read without them.
	std::optional<ltl_aba_solution<node_t>> solved_from_history(
		const std::string& spec)
	{
		io_context<node_t> ctx;
		auto nso = get_nso_rr<node_t>(ctx, tau::get(spec).value_or(nullptr));
		REQUIRE(nso.has_value());
		auto fm = normalizer<node_t>(nso.value().main->get());
		REQUIRE(fm.has_value());
		auto sol = solve_ltl_aba<node_t>(fm.value());
		REQUIRE(sol.has_value());
		return sol.value();
	}

	TEST_CASE("build_program_desc: atoms over earlier outputs play the data game's Mealy view") {
		// the abstraction's table chose o1[0] = 1 and broke the spec at
		// step 2
		const char* specs[] = {
			"always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o3[t]:bv[1] = o2[t-1]:bv[1] && o3[t-1]:bv[1] = 0).",
			"(always o2[t] = o1[t-1]) && (sometimes o1[t-2] = 1)." };
		for (const char* spec : specs) {
			CAPTURE(spec);
			auto sol = solved_from_history(spec);
			REQUIRE(sol);
			CHECK_FALSE(sol->data_game);
			auto d = build_program_desc<node_t>(*sol, "earlier_output");
			REQUIRE(d.has_value());
			CHECK(d->data_game);
			std::ostringstream os;
			compile_detail::emit_main(*d, os);
			CHECK(has(os.str(), "t.from_start = true;"));
			// the standalone class has no values before step 0
			std::ostringstream cls;
			CHECK_FALSE(emit_program(*d, cls).has_value());
		}
	}

	TEST_CASE("build_program_desc: atoms over earlier outputs get a Mealy view whatever the retired bound") {
		auto sol = solved_from_history(
			"always (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o3[t]:bv[1] = o2[t-1]:bv[1] && o3[t-1]:bv[1] = 0).");
		REQUIRE(sol);
		// the retired option is 0 and has no effect: the codes-only game
		// builds the view all the same
		const size_t saved = data_game_mealy_max_states;
		data_game_mealy_max_states = 0;
		auto d = build_program_desc<node_t>(*sol, "view_earlier");
		auto played = playable_table_solution<node_t>(*sol);
		data_game_mealy_max_states = saved;
		REQUIRE(d.has_value());
		CHECK(d->data_game);
		CHECK(played.has_value());
	}

	TEST_CASE("playable_table_solution: atoms over outputs of their own step keep the strategy") {
		auto sol = synth("G(o1[t]:bv[1] = i1[t]:bv[1] && o2[t]:bv[1] = i1[t-1]:bv[1])");
		REQUIRE(sol);
		auto played = playable_table_solution<node_t>(*sol);
		REQUIRE(played.has_value());
		CHECK_FALSE(played.value().data_game);
		CHECK(played.value().aut.num_states == sol->aut.num_states);
	}

	// The main.cpp compile_spec emits for spec; the unusable compiler
	// stops the build right after it is written.
	std::string emitted_main(const std::string& spec, const std::string& tag) {
		namespace stdfs = std::filesystem;
		const stdfs::path dir = suite_scratch_dir() / tag;
		std::error_code ec;
		stdfs::remove_all(dir, ec);
		auto res = compile_spec<node_t>(spec, "", dir.string(),
			"/nonexistent/c++");
		CHECK_FALSE(res.has_value());
		std::ifstream f(dir / "main.cpp");
		std::ostringstream os;
		os << f.rdbuf();
		return os.str();
	}

	TEST_CASE("compile_spec: a data game strategy is carried as a table whatever the retired bound") {
		// the retired option is 0 and has no effect: the codes-only game
		// builds the view, as it does by default
		const size_t saved = data_game_mealy_max_states;
		data_game_mealy_max_states = 0;
		const std::string m = emitted_main(
			"(sometimes (o2[t+1]:bv[1] = i2[t]:bv[1])) "
			"&& (sometimes ((i1[t]:bv[1] = i1[t+1]:bv[1] "
			"|| i1[t]:bv[1] = 1)))", "dg_no_view");
		data_game_mealy_max_states = saved;
		CHECK(has(m, "t.from_start = true;"));
		CHECK_FALSE(has(m, "program::run_spec("));
	}

	TEST_CASE("compile_spec: a rule about the step before is played from step 0 on by its table") {
		// o3 is 0 at every step, so o2 is, and so o1 is, from step 0 on; a
		// strategy that chose o1[0] = 1 could not keep the rule at step 3. The
		// table has one edge, which writes 0 to all three.
		const std::string m = emitted_main(
			"always ([t > 0] -> (o2[t]:bv[1] = o1[t-1]:bv[1] "
			"&& o3[t]:bv[1] = o2[t-1]:bv[1] && o3[t-1]:bv[1] = 0))",
			"rule_of_the_step_before");
		CHECK(has(m, "program::run_table("));
		CHECK(has(m, "edges[] = {\n\t0, 0,  -1, -1, -1,  0,  0,\n};"));
		CHECK_FALSE(has(m, "program::run_spec("));
	}

	TEST_CASE("compile_spec: atoms over earlier outputs are carried as a table") {
		const std::string m = emitted_main(
			"(always ([t > 0] -> o2[t] = o1[t-1])) "
			"&& (sometimes o1[t] = 1).", "earlier_outputs");
		CHECK(has(m, "t.from_start = true;"));
		CHECK_FALSE(has(m, "program::run_spec("));
	}

	TEST_CASE("compile_spec: the data game's Mealy view is carried as a table") {
		const std::string m = emitted_main(
			"(sometimes (o2[t+1]:bv[1] = i2[t]:bv[1])) "
			"&& (sometimes ((i1[t]:bv[1] = i1[t+1]:bv[1] "
			"|| i1[t]:bv[1] = 1)))", "dg_view");
		CHECK(has(m, "t.from_start = true;"));
		CHECK_FALSE(has(m, "program::run_spec("));
	}

	// The view of a strategy on the bits of a bitvector wider than 4 bits
	// reads i1 bit by bit, and o1 is a value of its type.
	TEST_CASE("compile_spec: the data game's Mealy view on bits is carried as a table") {
		const std::string m = emitted_main(
			"(always (i1[t]:bv[8] > {100}:bv[8] -> o1[t]:bv[8] = {7}:bv[8])) "
			"&& (sometimes (i1[t]:bv[8] > {100}:bv[8] "
			"|| o1[t]:bv[8] = {200}:bv[8]))", "dg_view_bits");
		CHECK(has(m, "t.from_start = true;"));
		CHECK_FALSE(has(m, "program::run_spec("));
	}

	// The view of a strategy on the order types of qlt values places each
	// value among the last ones and the constants. Here one value is left to an
	// output in each case, a constant or the input of the step before, or all are
	// and a run takes 0, as for o2 once the goal is met.
	TEST_CASE("compile_spec: the data game's Mealy view on order types is carried as a table") {
		for (const char* spec : {
			"(always (i1[t]:qlt > {3}:qlt -> o1[t]:qlt = {7}:qlt)) "
			"&& (always (i1[t]:qlt <= {3}:qlt -> o1[t]:qlt = {2}:qlt)) "
			"&& (sometimes (i1[t]:qlt > {3}:qlt || o1[t]:qlt = {2}:qlt))",
			"(always ([t > 0] -> o1[t]:qlt = i1[t-1]:qlt)) "
			"&& (always ([t = 0] -> o1[t]:qlt = {2}:qlt)) "
			"&& (sometimes (o1[t]:qlt = {2}:qlt))",
			"(always o1[t]:qlt = i1[t]:qlt) "
			"&& (sometimes (o1[t]:qlt > {2}:qlt || o2[t]:qlt = {7}:qlt))" })
		{
			CAPTURE(spec);
			const std::string m = emitted_main(spec, "dg_view_order");
			CHECK(has(m, "t.from_start = true;"));
			CHECK_FALSE(has(m, "program::run_spec("));
		}
	}

	// A run plays 0 here at each input but 0, and 1 at that one: 0 is no point of
	// the order types, so no case of them has one value. A table that asks for
	// o1 < i1 would play below -3 at the input -3.
	TEST_CASE("compile_spec: a choice among the values of an order type is made step by step") {
		const std::string m = emitted_main(
			"((i1[t]:qlt <= i1[t+1]:qlt && i1[t]:qlt > o1[t]:qlt)) "
			"U ((o1[t+1]:qlt != i1[t+1]:qlt && o1[t]:qlt != i1[t]:qlt))",
			"dg_order_choice");
		CHECK(has(m, "program::run_spec("));
		CHECK_FALSE(has(m, "program::run_table("));
	}

	// Every atom of the view reads the step played, but the strategy
	// reads two steps back (the warm-up of o1[t-2]): the table starts
	// from that lookback, as run does.
	TEST_CASE("compile_spec: a table starts from the lookback of its strategy") {
		const std::string m = emitted_main(
			"(G ([t > 1] -> (o2[t]:tau = 1 && o1[t-2]:tau = o1[t-2]:tau))) "
			"&& (F ([t > 0] && o2[t-1]:tau = 0))", "warm_up_lookback");
		REQUIRE(has(m, "t.from_start = true;"));
		CHECK(has(m, "t.lookback = 2;"));
	}

	// The flags of an sbf-only spec are sbf values: the table opens the
	// carrier its strategy was read with, not the pack's.
	TEST_CASE("compile_spec: a table opens the Boolean carrier of its strategy") {
		const std::string m = emitted_main(
			"G (F (o1[t]:sbf = 1)) && G (F (o1[t]:sbf = 0))", "sbf_flags");
		REQUIRE(has(m, "program::run_table("));
		CHECK(has(m, "t.bool_carrier = "
			+ std::to_string(get_ba_type_id<node_t>(sbf_type<node_t>()))
			+ ";"));
	}

	// A tuple-typed stream is one stream of tuples, as in run: the layout
	// names every member, and o.b, which no atom reads, gets no stream.
	TEST_CASE("compile_spec: a table reads and writes a tuple-typed stream as one") {
		const std::string m = emitted_main(
			"type Point = {a: bv[1], b: bv[1]}. i:Point := in console. "
			"o:Point := out console. (sometimes ([t > 0] && o[t].a = i[t-1].a)) "
			"&& (sometimes ([t > 0] && (i[t-1].b = i[t].b || i[t-1].b = 1)))",
			"tuple_streams");
		REQUIRE(has(m, "program::run_table("));
		const std::string bit = std::to_string(get_ba_type_id<node_t>(
			bv_type<node_t>(1)));
		CHECK(has(m, "{ \"i\", \"Point\", true, nullptr, "));
		CHECK(has(m, "{ \"o\", \"Point\", false, nullptr, "));
		CHECK(has(m, ", \"o.b\", " + bit + " }"));
		CHECK(has(m, "{ \"o.a\", " + bit + ", nullptr }"));
		CHECK_FALSE(has(m, "{ \"o.b\", " + bit + ", nullptr }"));
	}

	// An output atom that also reads its own last value has no constant
	// witness: o2[t] > o2[t-1] is solved each step for the value o2[t-1]
	// holds.
	TEST_CASE("build_program_desc: a self-lookback atom of a type with witnesses is solved at runtime") {
		auto sol = synth("G(o2[t]:qlt > o2[t-1]:qlt)");
		REQUIRE(sol);
		REQUIRE(sol->atoms.size() == 1);
		REQUIRE(get_free_vars<node_t>(sol->atoms[0].first).size() == 2);
		auto d = build_program_desc<node_t>(*sol, "self_lookback_qlt");
		REQUIRE(d.has_value());
		REQUIRE(d->outputs.size() == 1);
		CHECK(d->outputs[0].kind == field_kind::witness_template);
	}

	// The 0 of a bitvector type is a witness like any constant of it.
	TEST_CASE("pack_codegen_witness: a bitvector output equal to 0") {
		tref atom = parse_wff_or_fail("o1[t]:bv[8] = 0");
		REQUIRE(atom != nullptr);
		const auto& fv = get_free_vars<node_t>(atom);
		REQUIRE(fv.size() == 1);
		auto w = pack_codegen_witness<node_t>(
			tau::get(fv[0]).get_ba_type(), fv[0], atom);
		REQUIRE(w.has_value());
		CHECK(constant_text(*w) == "0");
	}

	// ── (b') untyped io var reaching codegen is a hard error ─────────────

	TEST_CASE("build_program_desc: untyped io var is a hard emission error") {
		// A var whose ba_type is 0 (never went through type inference) is
		// hand-built here since it cannot be reached through synth().
		tref untyped_var = build_out_var<node_t>(build_var_name<node_t>("o1"), 0);

		ltl_aba_solution<node_t> sol;
		sol.atoms = {{untyped_var, "o1"}};
		sol.output_props = {"o1"};
		sol.aut.num_states = 1;
		sol.aut.initial_state = 0;
		sol.aut.aps = {"o1"};
		sol.aut.edges.resize(1);
		sol.aut.edges[0].push_back(hoa_edge{"0", 0, false});
		sol.aut.state_accepting = {false};

		auto d = build_program_desc<node_t>(sol, "untyped");
		CHECK_FALSE(d.has_value());
		CHECK(d.has_error());
		CHECK(report_has_code(d.report(), code::missing_type_information));
		bool found_summary = false, found_name_attr = false;
		for (auto& n : d.report().nodes()) {
			if (n.tag != code::missing_type_information) continue;
			if (d.report().str(n.key) ==
				"the variable carries no BA type; the formula did not "
				"go through type inference before reaching "
				"build_program_desc")
				found_summary = true;
			if (auto name = node_attr_text(d.report(), n, tau_lang::label::name)) {
				found_name_attr = true;
				CHECK(*name == "o1");
			}
		}
		CHECK(found_summary);
		CHECK(found_name_attr);
	}

	// ── (c) strategy_step unit cases ─────────────────────────────────────

	TEST_CASE("strategy_step: guard matching, -1/0/+1 semantics") {
		codegen::strategy s;
		s.num_states = 1;
		s.initial_state = 0;
		s.num_inputs = 2;
		s.edges.resize(1);
		// state 0: "ap0 true, ap1 false" -> dst 1; "ap0 false, don't-care ap1" -> dst 2
		s.edges[0].push_back(codegen::edge{{1, -1}, 1});
		s.edges[0].push_back(codegen::edge{{-1, 0}, 2});

		bool ap_match_first[2] = {true, false};
		auto* e1 = codegen::strategy_step(s, 0, ap_match_first);
		REQUIRE(e1 != nullptr);
		CHECK(e1->dst == 1);

		bool ap_match_second_a[2] = {false, true};
		auto* e2 = codegen::strategy_step(s, 0, ap_match_second_a);
		REQUIRE(e2 != nullptr);
		CHECK(e2->dst == 2);  // don't-care on ap1

		bool ap_match_second_b[2] = {false, false};
		auto* e3 = codegen::strategy_step(s, 0, ap_match_second_b);
		REQUIRE(e3 != nullptr);
		CHECK(e3->dst == 2);
	}

	TEST_CASE("strategy_step: no match returns nullptr") {
		codegen::strategy s;
		s.num_states = 1;
		s.initial_state = 0;
		s.num_inputs = 1;
		s.edges.resize(1);
		s.edges[0].push_back(codegen::edge{{1}, 0});  // only matches ap0=true
		bool ap_false[1] = {false};
		CHECK(codegen::strategy_step(s, 0, ap_false) == nullptr);
	}

	TEST_CASE("strategy_step: out-of-range state returns nullptr") {
		codegen::strategy s;
		s.num_states = 1;
		s.initial_state = 0;
		s.num_inputs = 0;
		s.edges.resize(1);
		CHECK(codegen::strategy_step(s, 5, nullptr) == nullptr);
	}

	// ── (d) revisable prop emission exposes revise() ─────────────────────

	TEST_CASE("emit_program: revisable=true exposes revise()/state()/revision_count()") {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_tbl", /*revisable=*/true).value();
		CHECK(d.revisable);
		std::ostringstream os;
		emit_program(d, os);
		std::string s = os.str();
		CHECK(has(s, "bool revise("));
		CHECK(has(s, "revision_count"));
		CHECK(has(s, "size_t state() const"));
		CHECK(has(s, "struct strategy"));
	}

	TEST_CASE("emit_program: revisable=true compiles, steps, and revises"
		* doctest::skip(!has_cxx())) {
		auto d1 = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "tbl_rev_a", /*revisable=*/true).value();
		std::ostringstream os1;
		emit_program(d1, os1);

		auto d2 = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "tbl_rev_a", /*revisable=*/true).value();
		// Flip the strategy: identity -> constant-false output, to prove
		// revise() actually swaps behaviour, not just resets state.
		for (auto& edges : d2.edges) for (auto& e : edges) e.guard[1] = -1;

		std::ostringstream strat2;
		strat2 << "{ " << d2.num_states << ", " << d2.initial_state << ", "
		       << d2.inputs.size() << ", {\n";
		for (auto& edges : d2.edges) {
			strat2 << "{ ";
			for (auto& e : edges) {
				strat2 << "{ {";
				for (size_t k = 0; k < e.guard.size(); ++k) {
					if (k) strat2 << ",";
					strat2 << (int)e.guard[k];
				}
				strat2 << "}, " << e.dst << " }, ";
			}
			strat2 << " },\n";
		}
		strat2 << "} }";

		std::string main_src =
		    "#include \"_tau_cg_pd_tblrev.h\"\n"
		    "#include <cstdio>\n"
		    "#include <utility>\n"
		    "int main() {\n"
		    "  tbl_rev_a c;\n"
		    "  tbl_rev_a::inputs in; in.in_sig = true;\n"
		    "  auto o1 = c.step(in);\n"
		    "  if (!o1.ok || !o1.out_sig) { std::printf(\"FAIL1\\n\"); return 1; }\n"
		    "  if (c.revision_count() != 0) { std::printf(\"FAIL_REV0\\n\"); return 1; }\n"
		    "  tau_codegen_detail::strategy s2 = " + strat2.str() + ";\n" +
		    "  c.revise(std::move(s2));\n"
		    "  if (c.revision_count() != 1) { std::printf(\"FAIL_REV1\\n\"); return 1; }\n"
		    "  auto o2 = c.step(in);\n"
		    "  if (!o2.ok || o2.out_sig) { std::printf(\"FAIL2 %d\\n\", (int)o2.out_sig); return 1; }\n"
		    "  std::printf(\"OK\\n\");\n"
		    "  return 0;\n"
		    "}\n";

		auto result = compile_and_run(os1.str(), main_src, "tblrev");
		CHECK(result == "OK");
	}

	// ── (e) baked auto_continue bounds (lookback / highest_initial_pos) ──

	TEST_CASE("build_program_desc_prop: lookback and highest_initial_pos default to 0") {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_zero").value();
		CHECK(d.lookback == 0);
		CHECK(d.highest_initial_pos == 0);
	}

	TEST_CASE("build_program_desc: positional-only spec bakes highest_initial_pos, no lookback") {
		tref fm = parse_wff_or_fail("(o[0]:bv[1] = { 1 }:bv[1]) && (o[1]:bv[1] = { 0 }:bv[1]) "
		              "&& (o[2]:bv[1] = { 1 }:bv[1])");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "positional");
		REQUIRE(d.has_value());
		// bv[1] is the pack's resolved bool carrier, so this stays flag-only.
		CHECK_FALSE(d->needs_tau_link);
		CHECK(d->highest_initial_pos == 2);
		CHECK(d->lookback == 0);
	}

	// o1[0]=1 relativizes to the same atom as F(o1[t]=1)'s own atom;
	// apply_step_counter_encoding merges the duplicate away, so exactly one
	// output field reaches build_program_desc for "o1", not two.
	TEST_CASE("build_program_desc: positional atom colliding with a same-instant "
	          "natural atom over the same var yields one output, not two") {
		tref p0_atom = parse_wff_or_fail("o1[0]:bv[2] = {1}");
		tref f_atom  = parse_wff_or_fail("F (o1[t]:bv[2] = {1})");
		REQUIRE(p0_atom != nullptr);
		REQUIRE(f_atom != nullptr);
		tref fm = tau::build_wff_and(p0_atom, f_atom);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		auto d = build_program_desc<node_t>(*sol, "positional_dup");
		REQUIRE(d.has_value());
		CHECK(d->outputs.size() == 1);
	}

	TEST_CASE("build_program_desc: relative-only (lookback) spec bakes lookback, no highest_initial_pos" * doctest::skip(!ltlsynt_available())) {
		auto sol = synth("F (o1[t]:bv[8] = i1[t-2]:bv[8])");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "lookback");
		REQUIRE(d.has_value());
		CHECK(d->lookback == 2);
		CHECK(d->highest_initial_pos == 0);
	}

	TEST_CASE("emit_program: emits lookback/highest_initial_pos as baked static constexpr constants") {
		tref fm = parse_wff_or_fail("(o[0]:bv[1] = { 1 }:bv[1]) && (o[1]:bv[1] = { 0 }:bv[1])");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "positional_emit");
		REQUIRE(d.has_value());
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		CHECK(has(s, "static constexpr int lookback = "
			+ std::to_string(d->lookback) + ";"));
		CHECK(has(s, "static constexpr int highest_initial_pos = "
			+ std::to_string(d->highest_initial_pos) + ";"));
	}

	TEST_CASE("emit_program: prop path emits lookback=0/highest_initial_pos=0") {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_consts").value();
		std::ostringstream os;
		emit_program(d, os);
		std::string s = os.str();
		CHECK(has(s, "static constexpr int lookback = 0;"));
		CHECK(has(s, "static constexpr int highest_initial_pos = 0;"));
	}

	// A no-input positional artifact runs exactly highest_initial_pos+1
	// steps and exits cleanly.
	TEST_CASE("emitted driver loop: no-input positional spec runs highest_initial_pos+1 steps"
		* doctest::skip(!has_cxx())) {
		tref fm = parse_wff_or_fail("(o[0]:bv[1] = { 1 }:bv[1]) && (o[1]:bv[1] = { 0 }:bv[1]) "
		              "&& (o[2]:bv[1] = { 1 }:bv[1])");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "positional_run");
		REQUIRE(d.has_value());
		REQUIRE_FALSE(d->needs_tau_link);
		REQUIRE(d->highest_initial_pos == 2);
		std::ostringstream os;
		emit_program(*d, os);

		std::string main_src =
		    "#include \"_tau_cg_pd_posrun.h\"\n"
		    "#include <cstdio>\n"
		    "int main() {\n"
		    "  positional_run prog;\n"
		    "  int t = 0;\n"
		    "  bool auto_continue = true;\n"
		    "  bool ok = true;\n"
		    "  while (auto_continue) {\n"
		    "    positional_run::inputs in;\n"
		    "    auto out = prog.step(in);\n"
		    "    if (!out.ok) { ok = false; break; }\n"
		    "    bool has_input = false;\n"
		    "    auto_continue = has_input || (t < positional_run::highest_initial_pos);\n"
		    "    ++t;\n"
		    "  }\n"
		    "  if (!ok || t != positional_run::highest_initial_pos + 1) {\n"
		    "    std::printf(\"FAIL t=%d\\n\", t); return 1;\n"
		    "  }\n"
		    "  std::printf(\"OK steps=%d\\n\", t);\n"
		    "  return 0;\n"
		    "}\n";
		auto result = compile_and_run(os.str(), main_src, "posrun");
		CHECK(result == "OK steps=3");
	}

	// ── (f) positional chain via the automatic step-counter encoding ──────

	TEST_CASE("build_program_desc: 3-position bv witness spec chains positions+1 states, "
	          "one witness per prefix edge and none on the final self-loop") {
		tref fm = parse_wff_or_fail("(o[0]:bv[8] = {5}) && (o[1]:bv[8] = {6}) && (o[2]:bv[8] = {7})");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		CHECK(sol->aut.num_states == 4);
		auto d = build_program_desc<node_t>(*sol, "pos_witness_chain");
		REQUIRE(d.has_value());
		CHECK(d->needs_tau_link);
		REQUIRE(d->edges.size() == 4);
		for (size_t s = 0; s < 3; ++s) {
			REQUIRE(d->edges[s].size() == 1);
			CHECK(d->edges[s][0].witness_ctors.size() == 1);
			CHECK(d->edges[s][0].dst == s + 1);
		}
		REQUIRE(d->edges[3].size() == 1);
		// After the last position the edge names no o atom; the output still gets
		// a defined value (its zero), so every edge assigns every witness output.
		CHECK(d->edges[3][0].witness_ctors.size() == 1);
		CHECK(d->edges[3][0].dst == 3);
	}

	TEST_CASE("emitted driver loop: 3-position flag spec outputs a distinct "
	          "combination at each step through ordinary edge outputs"
		* doctest::skip(!has_cxx())) {
		tref fm = parse_wff_or_fail("(o[0]:bv[1] = { 1 }:bv[1]) && (o[1]:bv[1] = { 0 }:bv[1]) "
		              "&& (o[2]:bv[1] = { 1 }:bv[1])");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "pos_flag_run");
		REQUIRE(d.has_value());
		REQUIRE_FALSE(d->needs_tau_link);
		REQUIRE(d->outputs.size() == 2);
		std::ostringstream os;
		emit_program(*d, os);

		std::string main_src =
		    "#include \"_tau_cg_pd_posflag.h\"\n"
		    "#include <cstdio>\n"
		    "int main() {\n"
		    "  pos_flag_run prog;\n"
		    "  int t = 0;\n"
		    "  bool auto_continue = true;\n"
		    "  bool ok = true;\n"
		    "  while (auto_continue) {\n"
		    "    pos_flag_run::inputs in;\n"
		    "    auto out = prog.step(in);\n"
		    "    if (!out.ok) { ok = false; break; }\n"
		    "    std::printf(\"%d%d \", (int)out." + d->outputs[0].cpp_name
		            + ", (int)out." + d->outputs[1].cpp_name + ");\n"
		    "    bool has_input = false;\n"
		    "    auto_continue = has_input || (t < pos_flag_run::highest_initial_pos);\n"
		    "    ++t;\n"
		    "  }\n"
		    "  if (!ok || t != pos_flag_run::highest_initial_pos + 1) {\n"
		    "    std::printf(\"FAIL t=%d\\n\", t); return 1;\n"
		    "  }\n"
		    "  std::printf(\"\\n\");\n"
		    "  return 0;\n"
		    "}\n";
		// One field per atom, both over the same variable o, each holding
		// o's value as its own atom decides it: o[0] = 1 and o[2] = 1 share
		// the o = 1 atom, so both fields read 1, 0, 1. (A field is never its
		// prop's truth -- that would print 10 01 10 and write 1 into a
		// stream the spec constrains to 0.)
		auto result = compile_and_run(os.str(), main_src, "posflag");
		CHECK(result == "11 00 11 ");
	}

	// Both positional atoms sit inside an implication -- an implication of
	// purely-positional atoms is a hoistable Boolean shape (max-position
	// hoisting): the whole conjunct's k_max is max(1,3)=3, the input
	// reference relativizes to a lookback (i[t-2]), and the two conjuncts
	// (this branch and its complement) guard the same k_max step, so the
	// strategy branches there on the input AP.
	TEST_CASE("branching example: an implication of positional atoms hoists "
	          "and branches at k_max on the input AP") {
		tref fm = parse_wff_or_fail("((i[1]:bv[2] = {1}) -> (o[3]:bv[2] = {1})) "
		              "&& (!(i[1]:bv[2] = {1}) -> (o[3]:bv[2] = {2}))");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		MESSAGE("branching example automaton state count: ", sol->aut.num_states);
		// No X-placement, ever; the counter's own bits carry the schedule.
		CHECK(sol->skeleton.find("X(p") == std::string::npos);
		CHECK(sol->skeleton.find("o__ltl_ctr") != std::string::npos);

		auto d = build_program_desc<node_t>(*sol, "branch");
		REQUIRE(d.has_value());
		CHECK(d->needs_tau_link);
		CHECK(d->highest_initial_pos == 3);

		// Exactly one state branches (more than one outgoing edge): the
		// k_max step, decided by the input AP -- everywhere else the
		// counter's own deterministic recurrence is the only transition.
		size_t branch_state = 0, branch_count = 0;
		for (size_t s = 0; s < d->num_states; ++s)
			if (d->edges[s].size() > 1) { ++branch_count; branch_state = s; }
		REQUIRE(branch_count == 1);
		REQUIRE(d->edges[branch_state].size() == 2);

		// Both branch edges write "o", with distinct witnesses -- the
		// per-branch values {1} and {2} the spec asked for.
		std::vector<std::string> exprs;
		for (auto& e : d->edges[branch_state]) {
			REQUIRE(e.witness_ctors.size() == 1);
			CHECK(e.witness_ctors[0].first == "o");
			exprs.push_back(e.witness_ctors[0].second);
		}
		CHECK(exprs[0] != exprs[1]);
		CHECK((has(exprs[0], "\"1\"") || has(exprs[1], "\"1\"")));
		CHECK((has(exprs[0], "\"2\"") || has(exprs[1], "\"2\"")));
	}

	// Runs the branching spec through a real interpreter for both input
	// values, then walks program_desc's strategy with the same matching
	// logic the emitted step() uses, and confirms the edge reached at
	// k_max carries the same witness constant the interpreter produced.
#ifdef TAU_PACK_HAS_BA_BV
	TEST_CASE("branching example: artifact program_desc matches the "
	          "interpreter's per-branch output") {
		const char* spec_text =
		    "((i[1]:bv[2] = {1}:bv[2]) -> (o[3]:bv[2] = {1}:bv[2])) && "
		    "((i[1]:bv[2] != {1}:bv[2]) -> (o[3]:bv[2] = {2}:bv[2])).";

		auto interpret_branch = [&](const std::string& tape_val) -> std::string {
			io_context<node_t> ctx;
			auto o = std::make_shared<vector_output_stream>();
			ctx.add_output("o", bv_type_id<node_t>(2), o);
			ctx.add_input("i", bv_type_id<node_t>(2),
			              std::make_shared<vector_input_stream>(strings{tape_val}));
			auto nso = get_nso_rr<node_t>(ctx, tau::get(spec_text).value_or(nullptr));
			REQUIRE(nso.has_value());
			tref fm = nso.value().main->get();
			auto ran = run<node_t>(fm, ctx, 4);
			REQUIRE(ran.has_value());
			auto vals = o->get_values();
			REQUIRE(vals.size() >= 4);
			return vals[3];
		};

		// a bare 1 is all ones: the number one is given braced, and the
		// run writes it braced
		std::string interp_1 = interpret_branch("{1}");  // i[1] == 1
		std::string interp_2 = interpret_branch("2");  // i[1] != 1
		MESSAGE("interpreter o[3] when i[1]=1: ", interp_1);
		MESSAGE("interpreter o[3] when i[1]!=1: ", interp_2);
		CHECK(interp_1 != interp_2);

		tref fm = parse_wff_or_fail("((i[1]:bv[2] = {1}) -> (o[3]:bv[2] = {1})) "
		              "&& (!(i[1]:bv[2] = {1}) -> (o[3]:bv[2] = {2}))");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "branch_match");
		REQUIRE(d.has_value());
		REQUIRE(d->inputs.size() == 1);

		codegen::strategy strat;
		strat.num_states = d->num_states;
		strat.initial_state = d->initial_state;
		strat.num_inputs = d->inputs.size();
		strat.edges.resize(d->num_states);
		for (size_t s = 0; s < d->num_states; ++s)
			for (auto& e : d->edges[s])
				strat.edges[s].push_back({e.guard, e.dst});

		// The counter's own recurrence is input-independent everywhere
		// except the branch state, so walking with a fixed input value the
		// whole way reaches k_max deterministically either way.
		auto witness_at_k3 = [&](bool i_is_one) -> const edge_desc* {
			bool ap[1] = { i_is_one };
			size_t state = strat.initial_state;
			const edge_desc* last = nullptr;
			for (int t = 0; t <= 3; ++t) {
				auto* e = codegen::strategy_step(strat, state, ap);
				REQUIRE(e != nullptr);
				for (auto& de : d->edges[state])
					if (de.dst == e->dst && de.guard == e->guard) { last = &de; break; }
				state = e->dst;
			}
			return last;
		};

		const edge_desc* edge_1 = witness_at_k3(true);
		const edge_desc* edge_2 = witness_at_k3(false);
		REQUIRE(edge_1 != nullptr);
		REQUIRE(edge_2 != nullptr);
		REQUIRE(edge_1->witness_ctors.size() == 1);
		REQUIRE(edge_2->witness_ctors.size() == 1);
		CHECK(edge_1->witness_ctors[0].first == "o");
		CHECK(edge_2->witness_ctors[0].first == "o");
		// the witness spells the number without the braces of a run value
		auto number = [](std::string v) {
			std::erase_if(v, [](char c) {
				return c == '{' || c == '}' || c == ' '; });
			return v;
		};
		CHECK(has(edge_1->witness_ctors[0].second,
			"\"" + number(interp_1) + "\""));
		CHECK(has(edge_2->witness_ctors[0].second,
			"\"" + number(interp_2) + "\""));
	}
#endif // TAU_PACK_HAS_BA_BV

	// Multi-position atom o1[1] = o2[3]: max-position hoisting must give
	// each io_var its own offset (k_max - j), not flatten every io_var to
	// [t]. k_max = max(1,3) = 3; o1 becomes a lookback two steps behind
	// the guard step, o2 stays current-time.
	TEST_CASE("multi-position atom o1[1]=o2[3] hoists with per-variable "
	          "offsets, not a flattened [t]") {
		tref fm = parse_wff_or_fail("o1[1]:bv[2] = o2[3]:bv[2]");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		std::string atom_str = tau::get(sol->atoms[0].first).to_str();
		MESSAGE("relativized atom: ", atom_str);
		CHECK(has(atom_str, "o1[t-2]"));
		CHECK(has(atom_str, "o2[t]"));
		CHECK_FALSE(has(atom_str, "o1[t]")); // not flattened to current-time
		CHECK(sol->skeleton.find("o__ltl_ctr") != std::string::npos);

		// The hoist-introduced offset (o1[t-2]) is a real lookback shift, so
		// compute_auto_continue_bounds must bake it into d->lookback;
		// highest_initial_pos still comes from the pre-rewrite k_max=3.
		auto d = build_program_desc<node_t>(*sol, "multi_pos");
		REQUIRE(d.has_value());
		CHECK(d->lookback == 2);
		CHECK(d->highest_initial_pos == 3);
	}

	// ── (g) hello_world.tau: the 12-position bv canary ────────────────────
	//
	// The compile+build+run coverage below stays opt-in
	// (TAU_CODEGEN_RUN_SDK_LINK_TEST); this structural test only calls
	// solve_ltl_aba/build_program_desc directly, kept fast by the
	// ground-equality consistency fast path.

	TEST_CASE("hello_world.tau: positional bv chain, one witness per prefix "
	          "edge in order, final self-loop assigns the zero, baked bounds") {
		std::string src = read_codegen_spec("hello_world.tau");
		REQUIRE_FALSE(src.empty());
		tref fm = parse_like_compile_spec(src);
		REQUIRE(fm != nullptr);

		auto t0 = std::chrono::steady_clock::now();
		auto r = solve_ltl_aba<node_t>(fm);
		auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - t0).count();
		MESSAGE("hello_world solve_ltl_aba: ", ms, " ms");
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());

		// No X-placement, ever; the counter's own bits carry the schedule.
		CHECK(sol->skeleton.find("X(p") == std::string::npos);
		CHECK(sol->skeleton.find("o__ltl_ctr0__") != std::string::npos);

		auto d = build_program_desc<node_t>(*sol, "hello_world");
		REQUIRE(d.has_value());
		CHECK(d->needs_tau_link);
		CHECK(d->highest_initial_pos == 11);
		CHECK(d->lookback == 0);
		MESSAGE("hello_world automaton state count: ", d->num_states);
		// 12 positions -> 13 states (positions+2), matching the N+1-states
		// pattern verified at N=3 in commit 0d6bc1f5: one prefix-transition
		// edge per position plus the trailing self-loop state.
		CHECK(d->num_states == 13);
		REQUIRE(d->edges.size() == (size_t)d->num_states);

		static const char* const constants[] = {
			"72", "101", "108", "108", "111", "32",
			"87", "111", "114", "108", "100", "33"
		};
		for (size_t s = 0; s < 12; ++s) {
			REQUIRE(d->edges[s].size() == 1);
			REQUIRE(d->edges[s][0].witness_ctors.size() == 1);
			CHECK(d->edges[s][0].witness_ctors[0].first == "o");
			CHECK(d->edges[s][0].dst == s + 1);
			CHECK(has(d->edges[s][0].witness_ctors[0].second,
				std::string("\"") + constants[s] + "\""));
		}
		size_t final_state = d->num_states - 1;
		REQUIRE(d->edges[final_state].size() == 1);
		// After the last position the edge names no o atom; the output still
		// gets a defined value (its zero), so every edge assigns every
		// witness output (0a55471fb).
		REQUIRE(d->edges[final_state][0].witness_ctors.size() == 1);
		CHECK(d->edges[final_state][0].witness_ctors[0].first == "o");
		CHECK(has(d->edges[final_state][0].witness_ctors[0].second,
			std::string("\"0\"")));
		CHECK(d->edges[final_state][0].dst == final_state);
	}

	TEST_CASE("hello_world.tau: compile_spec builds and runs, twelve steps "
	          "print the constants in order, exit code 0") {
		if (!run_sdk_link_test()) {
			MESSAGE("TAU_CODEGEN_RUN_SDK_LINK_TEST not set; skipping the "
				"compile+build+run coverage (a real, minutes-long cmake "
				"configure+build)");
			return;
		}
		namespace stdfs = std::filesystem;
		stdfs::path bdir = suite_scratch_dir() /
			"test_cpp_codegen_hello_world_sdk_link.build";
		std::error_code ec;
		stdfs::remove_all(bdir, ec);

		std::string src = read_codegen_spec("hello_world.tau");
		REQUIRE_FALSE(src.empty());

		auto t0 = std::chrono::steady_clock::now();
		auto res = compile_spec<node_t>(src, "", bdir.string());
		auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - t0).count();
		MESSAGE("hello_world compile_spec (synth+build): ", ms, " ms");
		std::ostringstream err; res.print(err);
		REQUIRE_MESSAGE(res.has_value(), err.str());
		REQUIRE_MESSAGE(res.value().ok(), err.str());

		auto run = run_capture(res.value().exe_path);
		MESSAGE("hello_world artifact output: ", run.out);
		CHECK(run.exit_code == 0);

		// Exactly twelve witness values were printed (one per step).
		int step_count = 0;
		for (size_t pos = 0; (pos = run.out.find("o=", pos)) != std::string::npos; pos += 2)
			++step_count;
		CHECK(step_count == 12);

		// The twelve constants appear, in order (loose substring/ordering
		// check -- the driver's exact rendering is not contract).
		static const char* const constants[] = {
			"72", "101", "108", "108", "111", "32",
			"87", "111", "114", "108", "100", "33"
		};
		size_t pos = 0;
		for (auto* c : constants) {
			auto found = run.out.find(c, pos);
			REQUIRE_MESSAGE(found != std::string::npos,
				"constant '" << c << "' not found in order");
			pos = found + std::string(c).size();
		}

		stdfs::remove_all(bdir, ec);
	}

	// End-to-end: echo has no bakeable witness (each step's value is its own
	// input), so its edge carries a witness_template solved at runtime.
	// The artifact reads i1 from stdin and echoes it to o1 until input ends.
	TEST_CASE("echo.tau: compile_spec emits the artifact, "
	          "piped inputs come back in order, exit code 0"
		* doctest::skip(!has_cxx())) {
		namespace stdfs = std::filesystem;
		stdfs::path bdir = suite_scratch_dir() / "_tau_cg_pd_echo";
		std::error_code ec;
		stdfs::remove_all(bdir, ec);

		std::string src = read_codegen_spec("echo_dot.tau");
		REQUIRE_FALSE(src.empty());

		auto t0 = std::chrono::steady_clock::now();
		auto res = compile_spec<node_t>(src, "", bdir.string());
		auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - t0).count();
		MESSAGE("echo compile_spec (synth+build): ", ms, " ms");
		std::ostringstream err; res.print(err);
		REQUIRE_MESSAGE(res.has_value(), err.str());
		REQUIRE_MESSAGE(res.value().ok(), err.str());

		auto run = run_capture(res.value().exe_path, "2\n7\n4\n");
		MESSAGE("echo artifact output: ", run.out);
		CHECK(run.exit_code == 0);
		// Each piped input value comes back on the o1 stream, in order
		// (loose substring check -- piped stdin is not echoed by a tty,
		// so the values appear in the capture only as written outputs).
		CHECK(run.out.find("o1") != std::string::npos);
		size_t epos = 0;
		for (const std::string v : {"2", "7", "4"}) {
			auto found = run.out.find(v, epos);
			REQUIRE_MESSAGE(found != std::string::npos,
				"echoed value '" << v << "' not found in order");
			epos = found + 1;
		}

		stdfs::remove_all(bdir, ec);
	}

	// ── (h) program_desc::atoms (atom_desc) emission ──────────────────────

	// ground_expr reconstructs a single-variable equality atom via build_bf_eq
	// and the text the literal's algebra writes for it (codegen_constant_text).
	TEST_CASE("build_program_desc: atom_desc captures a ground-equality atom "
	          "over a real BA type" * doctest::skip(!ltlsynt_available())) {
		auto sol = synth("G(o1[t]:qlt = {1/2}:qlt)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "atom_ground");
		REQUIRE(d.has_value());
		REQUIRE(d->atoms.size() == 1);
		CHECK(d->atoms[0].prop == sol->atoms[0].second);
		CHECK(has(d->atoms[0].ground_expr, "build_bf_eq("));
		CHECK(has(d->atoms[0].ground_expr, "build_out_var_at_t("));
		CHECK(has(d->atoms[0].ground_expr, constant_call("qlt", -1, "1/2")));

		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		CHECK(has(s, "struct atom_entry"));
		CHECK(has(s, "static const atom_entry* atoms() noexcept"));
		CHECK(has(s, "atoms_count() noexcept"));
	}

	// A purely-propositional atom (bool-carrier typed) needs no reconstruction
	// -- its value is already fully carried by the edge guard bit.
	TEST_CASE("build_program_desc: atom_desc excludes bool-carrier atoms") {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_atoms").value();
		CHECK(d.atoms.empty());
	}

	// Two-io_var atom, no ground constant: both operands rebuild via the
	// plain-variable branch (one lookback-shifted, one current-time), and
	// both outputs become witness-template fields solved at runtime.
	TEST_CASE("build_program_desc: atom_desc rebuilds a two-variable atom "
	          "with per-variable shifts as a witness template") {
		tref fm = parse_wff_or_fail("o1[1]:bv[2] = o2[3]:bv[2]");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		auto d = build_program_desc<node_t>(*sol, "atom_shift");
		REQUIRE(d.has_value());
		REQUIRE(d->atoms.size() == 1);
		const std::string& e = d->atoms[0].ground_expr;
		CHECK(has(e, "build_bf_eq("));
		CHECK(has(e, "build_out_var_at_t_minus("));
		CHECK(has(e, "\"o1\""));
		CHECK(has(e, "build_out_var_at_t("));
		CHECK(has(e, "\"o2\""));
		size_t tmpl_fields = 0;
		for (auto& f : d->outputs)
			if (f.kind == field_kind::witness_template) ++tmpl_fields;
		CHECK(tmpl_fields == 2);
	}

	// tau's complement operator (`x'`) wrapping a plain variable is neither a
	// ground constant nor a bare variable, so write_atom_expr recurses
	// into its operand and re-wraps with the runtime build_bf_neg counterpart.
	TEST_CASE("build_program_desc: atom_desc rebuilds a tau-BA complement "
	          "operand via build_bf_neg") {
		tref fm = parse_wff_or_fail("o1[t]:tau' = o2[t]:tau");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		auto d = build_program_desc<node_t>(*sol, "atom_complement");
		REQUIRE(d.has_value());
		REQUIRE(d->atoms.size() == 1);
		const std::string& e = d->atoms[0].ground_expr;
		CHECK(has(e, "build_bf_neg("));
		CHECK(has(e, "build_out_var_at_t("));
		CHECK(has(e, "\"o1\""));
		CHECK(has(e, "\"o2\""));
	}

	// apply_step_counter_encoding relativizes every positional atom to a
	// current-time equivalent before it reaches sol.atoms, so a position-0
	// atom rebuilds via the no-shift build_out_var_at_t branch, not
	// build_out_var_at_n; the constant side is what's under test here.
	TEST_CASE("build_program_desc: atom_desc rebuilds a relativized "
	          "positional atom's constant side") {
		tref fm = parse_wff_or_fail("o[0]:bv[8] = {5}:bv[8]");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		auto d = build_program_desc<node_t>(*sol, "atom_pos");
		REQUIRE(d.has_value());
		REQUIRE(d->atoms.size() == 1);
		const std::string& e = d->atoms[0].ground_expr;
		CHECK(has(e, "build_out_var_at_t("));
		CHECK(has(e, "\"o\""));
		CHECK(has(e, constant_call("bv", 8, "5")));
	}

#ifdef TAU_PACK_HAS_BA_QINT
	// constant_text checks that each reads back as the same constant.
	TEST_CASE("codegen_constant_text: a qint is held as its literal") {
		for (const char* text : { "top", "bot", "[0, 1)",
			"[-inf, -1/3) | [0.25, 9223372036854775809)", "[7, +inf)" })
		{
			CAPTURE(text);
			auto x = ba_descriptor<qint, node_t>::parse(text, nullptr);
			REQUIRE(x.has_value());
			CHECK(constant_text(tree<node_t>::get_ba_constant(
				x.value().first, qint_type<node_t>())) == text);
		}
		// no element, and an element in another notation
		for (const char* text : { "", "[1, 0)", "[0,1)", "0", "x" }) {
			CAPTURE(text);
			CHECK_FALSE(ba_descriptor<qint, node_t>::codegen_constant(
				qint_type<node_t>(), text).has_value());
		}
		// a literal of 6000 digits is longer than every stack can read
		auto small = ba_descriptor<qint, node_t>::parse("[0, 1e-6000)",
			nullptr);
		REQUIRE(small.has_value());
		auto none = ba_descriptor<qint, node_t>::codegen_constant_text(
			std::get<qint>(small.value().first));
		REQUIRE(none.has_value());
		CHECK_FALSE(none.value().has_value());
	}
#endif // TAU_PACK_HAS_BA_QINT

	// Owner-without-capability refusal: hsb's output classifies as a
	// witness template but its atom carries a ground constant hsb cannot
	// spell into the atoms table -- a hard build-time error, never a
	// silently-dropped atom. Goes through write_atom_expr's non-carrier
	// refusal, naming hsb, not the carrier's is_one/is_zero marker.
	TEST_CASE("build_program_desc: a data atom over a BA without "
	          "codegen_constant_text is a hard emission error") {
		tref fm = parse_wff_or_fail("o1[t]:hsb = {x[0] < 0}:hsb");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "hsb_refused");
		CHECK_FALSE(d.has_value());
		CHECK(d.has_error());
		CHECK(report_has_code(d.report(), code::unsupported_operation));
		bool found_summary = false, found_type_attr = false;
		for (auto& n : d.report().nodes()) {
			if (n.tag != code::unsupported_operation) continue;
			if (d.report().str(n.key) ==
				"a table holds no constant of this type")
				found_summary = true;
			if (auto tn = node_attr_text(d.report(), n, tau_lang::label::type_name)) {
				found_type_attr = true;
				CHECK(*tn == ":hsb");
			}
		}
		CHECK(found_summary);
		CHECK(found_type_attr);
	}

	// Built with get_raw, not the parser: a real ba_constant folds to a
	// bf_t/bf_f marker on construction once is_one()/is_zero(), so get_raw
	// bypasses that fold to hand build_program_desc a standing ba_constant.
	// tau is not the pack's bool carrier and declares no
	// codegen_constant_text, so this must be refused outright, never
	// falling back to the carrier's bf_t/bf_f marker.
	TEST_CASE("build_program_desc: a tau-typed ba_constant declining "
	          "codegen_constant_text is refused, not emitted as a marker") {
		size_t tau_tid = ba_types<node_t>::id(tau_type<node_t>());
		tref io = build_in_var_at_t<node_t>(
			build_var_name<node_t>("i1"), tau_tid, "t");
		auto packed = node_t::ba::pack_tau_ba(io);
		REQUIRE(packed.has_value());
		tref leaf = tau::get_ba_constant(*packed, tau_tid);
		REQUIRE(tau::get(leaf).is_ba_constant());
		tref cst = tau::get_raw(node_t(tau::bf), &leaf, 1);
		REQUIRE(tree<node_t>::get(tree<node_t>::trim(cst)).is_ba_constant());
		tref atom_ref = build_bf_eq<node_t>(io, cst);

		ltl_aba_solution<node_t> sol;
		sol.atoms = {{atom_ref, "p0"}};
		sol.input_props = {"p0"};
		sol.aut.num_states = 1;
		sol.aut.initial_state = 0;
		sol.aut.aps = {"p0"};
		sol.aut.edges.resize(1);
		sol.aut.edges[0].push_back(hoa_edge{"0", 0, false});
		sol.aut.state_accepting = {false};

		auto d = build_program_desc<node_t>(sol, "tau_const_refused");
		CHECK_FALSE(d.has_value());
		CHECK(d.has_error());
		CHECK(report_has_code(d.report(), code::unsupported_operation));
		bool found_summary = false, found_type_attr = false;
		for (auto& n : d.report().nodes()) {
			if (n.tag != code::unsupported_operation) continue;
			if (d.report().str(n.key) ==
				"a table holds no constant of this type")
				found_summary = true;
			if (auto tn = node_attr_text(d.report(), n, tau_lang::label::type_name)) {
				found_type_attr = true;
				CHECK(*tn == ":tau");
			}
		}
		CHECK(found_summary);
		CHECK(found_type_attr);
	}

	// Same hand-built shape, over the pack's actual bool carrier (bv[1]):
	// the non-carrier gate above must not catch this one. bv answers
	// codegen_constant_text for every value it owns, so this reaches the
	// success path, not the is_one/is_zero marker fallback.
	TEST_CASE("build_program_desc: a bool-carrier ba_constant still emits, "
	          "not refused by the non-carrier gate") {
		size_t carrier_tid = ba_types<node_t>::id(pack_bool_carrier_type<node_t>());
		tref io = build_in_var_at_t<node_t>(
			build_var_name<node_t>("i1"), carrier_tid, "t");
		size_t width = get_bv_size<node_t>(get_ba_type_tree<node_t>(carrier_tid)).value();
		tref leaf = tau::get_ba_constant(
			make_bitvector_value(width, size_t(1)), carrier_tid);
		REQUIRE(tau::get(leaf).is_ba_constant());
		tref cst = tau::get_raw(node_t(tau::bf), &leaf, 1);
		REQUIRE(tree<node_t>::get(tree<node_t>::trim(cst)).is_ba_constant());
		tref atom_ref = build_bf_eq<node_t>(io, cst);

		ltl_aba_solution<node_t> sol;
		sol.atoms = {{atom_ref, "p0"}};
		sol.input_props = {"p0"};
		sol.aut.num_states = 1;
		sol.aut.initial_state = 0;
		sol.aut.aps = {"p0"};
		sol.aut.edges.resize(1);
		sol.aut.edges[0].push_back(hoa_edge{"0", 0, false});
		sol.aut.state_accepting = {false};

		auto d = build_program_desc<node_t>(sol, "carrier_const_ok");
		REQUIRE(d.has_value());
		REQUIRE(d->atoms.size() == 1);
		CHECK(has(d->atoms[0].ground_expr, constant_call("bv", 1, "1")));
	}

	// The same input, over an automaton that carries no AP for it: its
	// slot reads as either value, as make_table_provider reads it.
	TEST_CASE("build_program_desc: an input the automaton carries no AP for "
	          "reads as either value") {
		size_t carrier_tid = ba_types<node_t>::id(pack_bool_carrier_type<node_t>());
		tref io = build_in_var_at_t<node_t>(
			build_var_name<node_t>("i1"), carrier_tid, "t");
		size_t width = get_bv_size<node_t>(get_ba_type_tree<node_t>(carrier_tid)).value();
		tref leaf = tau::get_ba_constant(
			make_bitvector_value(width, size_t(1)), carrier_tid);
		REQUIRE(tau::get(leaf).is_ba_constant());
		tref cst = tau::get_raw(node_t(tau::bf), &leaf, 1);
		tref atom_ref = build_bf_eq<node_t>(io, cst);

		ltl_aba_solution<node_t> sol;
		sol.atoms = {{atom_ref, "p0"}};
		sol.input_props = {"p0"};
		sol.aut.num_states = 1;
		sol.aut.initial_state = 0;
		sol.aut.edges.resize(1);
		sol.aut.edges[0].push_back(hoa_edge{"t", 0, false});
		sol.aut.state_accepting = {false};

		auto d = build_program_desc<node_t>(sol, "input_without_ap");
		REQUIRE(d.has_value());
		REQUIRE(d->inputs.size() == 1);
		CHECK(d->inputs[0].prop == "p0");
		REQUIRE(d->edges.size() == 1);
		REQUIRE(d->edges[0].size() == 1);
		REQUIRE(d->edges[0][0].guard.size() == 1);
		CHECK(d->edges[0][0].guard[0] == 0);
	}

	// A bare literal ("o1[t] = 1", not "o1[t] = {1}") never parses as a
	// ba_constant, so it reaches codegen as a bf_t/bf_f node, typed once
	// type inference assigns it a BA; an untyped one never reaches here
	// since validate_atom_io_types rejects the still-untyped io var first.
	TEST_CASE("build_program_desc: atom_desc emits a bare literal operand "
	          "as its owner's typed bf_t/bf_f constant") {
		tref fm = parse_wff_or_fail("G(i1[t]:bv[8] = 1 -> o1[t] = 1)");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(!sol->atoms.empty());
		auto d = build_program_desc<node_t>(*sol, "bare_literal");
		REQUIRE(d.has_value());
		auto it = std::find_if(d->atoms.begin(), d->atoms.end(),
			[](auto& a) { return has(a.ground_expr, "\"i1\""); });
		REQUIRE(it != d->atoms.end());
		const std::string& e = it->ground_expr;
		CHECK((has(e, "build_bf_eq(") || has(e, "build_bf_neq(")));
		CHECK(has(e, "build_in_var_at_t("));
		CHECK((has(e, "build_bf_t_type(") || has(e, "build_bf_f_type(")));
	}

	TEST_CASE("build_program_desc: an untyped variable is refused before refinement") {
		auto untyped_r = api<node_t>::get_formula("o1[t] = 1", false);
		REQUIRE(untyped_r.has_value());
		tref untyped = untyped_r.value();
		auto fv = get_free_vars<node_t>(untyped);
		REQUIRE(!fv.empty());
		// Sanity: simplified=false really does skip inference entirely, so
		// the annotation-less "o1" is left untyped -- otherwise this test
		// would not be exercising the entry check at all.
		REQUIRE(tree<node_t>::get(fv[0]).get_ba_type() == 0);

		ltl_aba_solution<node_t> sol;
		sol.atoms.push_back({untyped, "o1"});
		auto d = build_program_desc<node_t>(sol, "untyped_refused");
		CHECK_FALSE(d.has_value());
		CHECK(d.has_error());
		CHECK(report_has_code(d.report(), code::missing_type_information));
		bool found_summary = false, found_name_attr = false;
		for (auto& n : d.report().nodes()) {
			if (n.tag != code::missing_type_information) continue;
			if (d.report().str(n.key) ==
				"the variable carries no BA type; the formula did not "
				"go through type inference before reaching "
				"build_program_desc")
				found_summary = true;
			if (auto name = node_attr_text(d.report(), n, tau_lang::label::name)) {
				found_name_attr = true;
				CHECK(*name == "o1");
			}
		}
		CHECK(found_summary);
		CHECK(found_name_attr);
	}

	// A self-lookback atom (o2[t] vs o2[t-1]) is two free-var nodes naming
	// the same variable. Outside a PWR build, tau owns no codegen_witness,
	// so classify_atom_field lands this on witness_template, keyed on the
	// shared name "o2"; the standalone emitter refuses that output kind.
	TEST_CASE("build_program_desc: self-lookback tau-typed atom is "
	          "witness_template outside a PWR build, refused by the "
	          "standalone emitter") {
		tref fm = parse_wff_or_fail("!(o2[t]:tau = o2[t-1]:tau)");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		REQUIRE(get_free_vars<node_t>(sol->atoms[0].first).size() == 2);

		auto d = build_program_desc<node_t>(*sol, "self_lookback_template");
		REQUIRE(d.has_value());
		REQUIRE(d->outputs.size() == 1);
		CHECK(d->outputs[0].kind == field_kind::witness_template);
		CHECK(d->outputs[0].prop == "o2");
		CHECK(d->flag_output_vars.empty());

		std::ostringstream os;
		auto er = emit_program(*d, os);
		CHECK_FALSE(er.has_value());
		CHECK(er.has_error());
		CHECK(report_has_code(er.report(), code::unsupported_operation));
		bool found_summary = false, found_name_attr = false;
		for (auto& n : er.report().nodes()) {
			if (n.tag != code::unsupported_operation) continue;
			if (er.report().str(n.key) ==
				"the output needs runtime witness solving, which the "
				"standalone emitted step() does not support; drive the "
				"program through the interpreter's table step provider")
				found_summary = true;
			if (auto name = node_attr_text(er.report(), n, tau_lang::label::name)) {
				found_name_attr = true;
				CHECK(*name == "o2");
			}
		}
		CHECK(found_summary);
		CHECK(found_name_attr);
	}

	// Same self-lookback shape, inside a PWR build: the guard bit is itself
	// the value, so it stays flag -- keyed on the shared name "o2" instead
	// of refused as multi-variable, and emit_program must succeed cleanly.
	TEST_CASE("build_program_desc: self-lookback tau-typed atom keys its "
	          "flag slot on the shared variable name in a PWR build, not "
	          "refused") {
		tref fm = parse_wff_or_fail("!(o2[t]:tau = o2[t-1]:tau)");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		REQUIRE(sol->atoms.size() == 1);
		REQUIRE(get_free_vars<node_t>(sol->atoms[0].first).size() == 2);

		auto d = build_program_desc<node_t>(*sol, "self_lookback_flag",
			/*revisable=*/true);
		REQUIRE(d.has_value());
		REQUIRE(d->outputs.size() == d->flag_output_vars.size());

		bool found = false;
		for (size_t k = 0; k < d->outputs.size(); ++k) {
			if (d->outputs[k].prop != sol->atoms[0].second) continue;
			found = true;
			CHECK(d->outputs[k].kind == field_kind::flag);
			CHECK(d->flag_output_vars[k] == "o2");
		}
		REQUIRE(found);
		// Mirrors compile_spec's own hard-refusal gate: no flag slot may
		// carry an empty stream key.
		for (auto& v : d->flag_output_vars) CHECK_FALSE(v.empty());

		std::ostringstream os;
		emit_program(*d, os);
		CHECK(has(os.str(), "bool " + d->outputs[0].cpp_name));
	}

	// The ppLTLTT past-operator DFA testers (__past_s*/__past_t*) are
	// automaton bookkeeping in sol.output_props with no backing sol.atoms
	// entry, so there's no io variable to key a flag slot on.
	// build_program_desc must exclude them from Outputs, like the
	// step-counter's o__ltl_ctr bits, instead of an unkeyable flag field.
	TEST_CASE("build_program_desc: ppLTLTT past-operator DFA tester props "
	          "are excluded from Outputs, not emitted as unkeyable flags") {
		tref fm = parse_wff_or_fail(
			"(o1[t]:bv[1] = {1}:bv[1]) since (o2[t]:bv[1] = {1}:bv[1])");
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());

		bool has_tester_prop = false;
		for (auto& p : sol->output_props)
			if (p.rfind("__past_", 0) == 0) has_tester_prop = true;
		REQUIRE(has_tester_prop);

		auto d = build_program_desc<node_t>(*sol, "past_tester_excluded");
		REQUIRE(d.has_value());
		REQUIRE(d->outputs.size() == d->flag_output_vars.size());

		for (auto& f : d->outputs) CHECK(f.prop.rfind("__past_", 0) != 0);
		// Mirrors compile_spec's own hard-refusal gate: no flag slot may
		// carry an empty stream key.
		for (auto& v : d->flag_output_vars) CHECK_FALSE(v.empty());

		std::ostringstream os;
		emit_program(*d, os);
		CHECK_FALSE(has(os.str(), "__past_"));
	}

	// ── (c) file-bound streams (tau_compile.tmpl.h Part C) ─────────────────

	// A spec whose input_def binds i1 to a file must carry that binding
	// through build_program_desc's stream_ctx param into d.input_streams,
	// while a console-bound output stays console -- mirroring how the
	// interpreter itself resolves a stream's binding (interpreter.tmpl.h's
	// rebuild_inputs/rebuild_outputs).
	TEST_CASE("build_program_desc: file-bound input stream is captured "
	          "as binding::file with its filename, console output unchanged") {
		compile_detail::scoped_clean_definitions<node_t> clean_defs;
		// Forward slashes on every host: the emitted string literal escapes
		// a backslash, so only such a name is found in main.cpp as written.
		const std::string stream_file = std::filesystem::path(
			cg_tmp("_tau_cg_pd_stream_test.in")).generic_string();
		std::string src =
			"i1:tau := in file(\"" + stream_file + "\").\n"
			"o1:tau := out console.\n"
			"G(o1[t]:tau = i1[t]:tau).";
		tref fm = parse_like_compile_spec(src);
		REQUIRE(fm != nullptr);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());

		auto d = build_program_desc<node_t>(*sol, "file_stream_test",
			/*revisable=*/false,
			definitions<node_t>::instance().get_io_context());
		REQUIRE(d.has_value());

		REQUIRE(d->input_streams.size() == 1);
		CHECK(d->input_streams[0].name == "i1");
		CHECK(d->input_streams[0].bind == stream_desc::binding::file);
		CHECK(d->input_streams[0].filename == stream_file);

		REQUIRE(d->output_streams.size() == 1);
		CHECK(d->output_streams[0].name == "o1");
		CHECK(d->output_streams[0].bind == stream_desc::binding::console);
		CHECK(d->output_streams[0].filename.empty());

		std::ostringstream os;
		compile_detail::emit_main(*d, os);
		std::string s = os.str();
		CHECK(has(s, "{ \"i1\", "
			+ std::to_string(d->input_streams[0].ba_type)
			+ ", \"" + stream_file + "\" }"));
		CHECK(has(s, "{ \"o1\", "
			+ std::to_string(d->output_streams[0].ba_type)
			+ ", nullptr }"));
	}

	// No stream_ctx given (build_program_desc's default): every stream stays
	// console-bound, matching every existing call site above verbatim.
	TEST_CASE("build_program_desc: without stream_ctx, streams default to console" * doctest::skip(!ltlsynt_available())) {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "no_ctx_default");
		REQUIRE(d.has_value());
		for (auto& s : d->input_streams)
			CHECK(s.bind == stream_desc::binding::console);
		for (auto& s : d->output_streams)
			CHECK(s.bind == stream_desc::binding::console);
	}

	// ── the machine a program plays when `run` builds none ────────────────

	// A program-set expression is played as its compiled specification, as
	// `run` plays it. Before, the game that decides the spec gave no machine
	// for one ("not of a program-set expression"), so gen built no program.
	TEST_CASE("verdict_machine: a program-set expression plays its compiled spec"
		* doctest::skip(!ltlsynt_available())) {
		compile_detail::scoped_clean_definitions<node_t> clean_defs;
		tref fm = parse_like_compile_spec(
			"{ (always o1[t]:bv[1] = i1[t]:bv[1]) "
			"&& (sometimes o2[t]:bv[1] = 1) }:tau.");
		REQUIRE(fm != nullptr);
		REQUIRE(tau::get(fm).is(tau::bf));
		tref played = nullptr;
		auto m = compile_detail::verdict_machine<node_t>(fm, &played);
		REQUIRE_MESSAGE(m.has_value(), report_text_of(m));
		// the program prints the streams of the compiled spec
		REQUIRE(played != nullptr);
		auto outs = compile_detail::spec_outputs<node_t>(played);
		CHECK(std::ranges::any_of(outs,
			[](const auto& o) { return o.first == "o1"; }));
		CHECK(std::ranges::any_of(outs,
			[](const auto& o) { return o.first == "o2"; }));
	}

	// The uninterpreted constants take the values `run` chooses before its
	// first step, and the table plays the spec with them in it. Before, the
	// game gave no machine for a spec that reads one.
	TEST_CASE("verdict_machine: uninterpreted constants are fixed before the table is built"
		* doctest::skip(!ltlsynt_available())) {
		compile_detail::scoped_clean_definitions<node_t> clean_defs;
		tref fm = parse_like_compile_spec(
			"(always o1[t]:bv[8] = <:c>:bv[8]) "
			"&& (sometimes o2[t]:bv[1] = 1).");
		REQUIRE(fm != nullptr);
		REQUIRE(tau::get(fm).find_top(is_uconst<node_t>) != nullptr);
		tref played = nullptr;
		auto m = compile_detail::verdict_machine<node_t>(fm, &played);
		REQUIRE_MESSAGE(m.has_value(), report_text_of(m));
		// no atom of the table reads the constant
		for (const auto& [atom, prop] : m.value().atoms)
			CHECK(tau::get(atom).find_top(is_uconst<node_t>) == nullptr);
		// the streams are those of the spec as written
		REQUIRE(played != nullptr);
		CHECK(tau::get(played).find_top(is_uconst<node_t>) != nullptr);
	}

	// CONTROL: a spec with neither gets its machine, before and after.
	TEST_CASE("verdict_machine: an LTL spec without constants keeps its machine"
		* doctest::skip(!ltlsynt_available())) {
		compile_detail::scoped_clean_definitions<node_t> clean_defs;
		tref fm = parse_like_compile_spec(
			"(always o1[t]:bv[1] = i1[t]:bv[1]) "
			"&& (sometimes o2[t]:bv[1] = 1).");
		REQUIRE(fm != nullptr);
		auto m = compile_detail::verdict_machine<node_t>(fm);
		CHECK_MESSAGE(m.has_value(), report_text_of(m));
	}
}

TEST_SUITE("the reactive_program example") {

	// examples/reactive_program/main.cpp drives the class emit_program writes
	// into the program.h it includes.
	TEST_CASE("its driver builds on the program of program.tau and runs"
		* doctest::skip(!has_cxx())) {
		std::filesystem::path dir;
		for (const char* prefix : { "../examples", "examples" })
			if (std::filesystem::exists(std::string(prefix)
					+ "/reactive_program/main.cpp"))
				dir = std::string(prefix) + "/reactive_program";
		REQUIRE_FALSE(dir.empty());
		std::ifstream spec(dir / "program.tau");
		std::stringstream text;
		text << spec.rdbuf();
		std::string formula = text.str();
		formula.erase(formula.find_last_not_of(" \n.") + 1);
		auto sol = synth(formula);
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol, "tau_program");
		REQUIRE(d.has_value());
		REQUIRE_FALSE(d->needs_tau_link);
		const auto scratch = std::filesystem::path(cg_tmp_dir())
			/ "reactive_program";
		std::filesystem::create_directories(scratch);
		{
			std::ofstream header(scratch / "program.h");
			emit_program(*d, header);
		}
		const auto exe = (scratch / "driver").string() + tau_test_exe_suffix();
		auto cc = tau_test_compile(exe, { (dir / "main.cpp").string() },
			scratch.string());
		REQUIRE_MESSAGE(cc.ok, cc.out);
		auto run = tau_test_run({ exe });
		CHECK(run.exit_code == 0);
		CHECK(has(run.out, "OK: 10 ticks completed"));
		std::filesystem::remove_all(scratch);
	}
}
