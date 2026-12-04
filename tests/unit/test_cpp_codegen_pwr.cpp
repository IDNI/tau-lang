// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests that tau→C++ code generation accepts specs produced by pointwise
// revision before synthesis.  The generated code is still a normal strategy
// header, but the source formula is the PWR output rather than a hand-written
// user spec.

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"
#include "pointwise_revision.h"

#include <cstdlib>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

// CG-N11: per-process scratch directory instead of fixed, predictable /tmp
// names -- concurrent checkouts running this suite used to clobber each
// other's headers/binaries. tau_test_tmp puts it under the platform temp dir
// with a random suffix, so the suite also builds and runs on MinGW and MSVC.
static const std::string& cg_tmp_dir() {
	static const std::string dir = tau_test_tmp("cg_pwr").string();
	return dir;
}
static std::string cg_tmp(const std::string& name) {
	return cg_tmp_dir() + "/" + name;
}


using namespace idni::tau_lang;

namespace {

static tref revise(const char* spec_src, const char* update_src) {
	tref spec = spec_main(spec_src);
	tref update = spec_main(update_src);
	if (!spec || !update) return nullptr;
	auto r = pointwise_revision_temporal<node_t>(spec, update, 0);
	REQUIRE(r.has_value());
	return r.value();
}

static std::optional<std::string> emit_revised_cpp(
	const char* spec_src,
	const char* update_src,
	const std::string& class_name = "pwr_ctrl")
{
	tref revised = revise(spec_src, update_src);
	if (!revised) return std::nullopt;
	auto sat_r = is_tau_formula_sat<node_t>(revised);
	if (!sat_r.has_value() || !sat_r.value()) return std::nullopt;
	auto r = solve_ltl_aba<node_t>(revised);
	REQUIRE(r.has_value()); // undecided is not "unrealizable"
	auto sol = r.value();
	if (!sol) return std::nullopt;
	// revisable=true: this desc's formula came out of pointwise revision,
	// the PWR pipeline's own positive marker (see build_program_desc's own
	// doc comment) -- outside one, an unannotated output atom defaults to
	// the reserved tau type and is ordinary data (routes to
	// witness_template, which this suite's bare emit_program cannot run;
	// see test_cpp_codegen_program_desc.cpp's self-lookback tests).
	auto d = build_program_desc<node_t>(*sol, class_name, /*revisable=*/true);
	if (!d.has_value()) return std::nullopt;
	std::ostringstream out;
	emit_program(*d, out);
	return out.str();
}

// Emit a PWR-capable (revisable) class from a spec string.
static std::optional<std::string> emit_pwr_class(
	const char* spec_src,
	const std::string& class_name = "pwr_tbl")
{
	tref fm = spec_main(spec_src);
	if (!fm) return std::nullopt;
	auto r = solve_ltl_aba<node_t>(fm);
	REQUIRE(r.has_value());
	auto sol = r.value();
	if (!sol) return std::nullopt;
	auto d = build_program_desc_prop(sol->aut, sol->input_props,
		sol->output_props, class_name, /*revisable=*/true).value();
	std::ostringstream out;
	emit_program(d, out);
	return out.str();
}

static bool compile_and_run_ok_step(const std::string& header_src) {
	const std::string hdr = cg_tmp("_tau_codegen_pwr_test.h");
	const std::string main_f = cg_tmp("_tau_codegen_pwr_main.cpp");
	const std::string exe = cg_tmp("_tau_codegen_pwr_exe")
		+ tau_test_exe_suffix();
	{
		std::ofstream f(hdr);
		f << header_src;
	}
	{
		std::ofstream f(main_f);
		f <<
			"#include \"_tau_codegen_pwr_test.h\"\n"
			"#include <cstdio>\n"
			"int main() {\n"
			"  pwr_roundtrip c;\n"
			"  pwr_roundtrip::inputs in;\n"
			"  for (int i = 0; i < 4; ++i) {\n"
			"    auto o = c.step(in);\n"
			"    if (!o.ok) { std::printf(\"FAIL\\n\"); return 1; }\n"
			"  }\n"
			"  std::printf(\"OK\\n\");\n"
			"  return 0;\n"
			"}\n";
	}
	if (!tau_test_compile(exe, { main_f }, cg_tmp_dir()).ok) return false;
	auto run = tau_test_run({ exe });
	if (run.exit_code != 0) return false;
	std::istringstream out(run.out);
	std::string line;
	std::getline(out, line);
	return line == "OK";
}

} // namespace

TEST_SUITE("cpp_codegen_pwr") {

	TEST_CASE("safety PWR result can be synthesized and emitted" * doctest::skip(!ltlsynt_available())) {
		auto generated = emit_revised_cpp(
			"G(o1[t] = 0).",
			"G(o1[t] = 1).");
		REQUIRE(generated.has_value());
		CHECK(has(*generated, "class pwr_ctrl {"));
		CHECK(has(*generated, "struct outputs"));
		CHECK(has(*generated, "outputs step(const inputs&"));
		CHECK(has(*generated, "ok = true"));
	}

	TEST_CASE("temporal PWR result can be synthesized and emitted" * doctest::skip(!ltlsynt_available())) {
		auto generated = emit_revised_cpp(
			"sometimes(o1[t] = 1).",
			"G(o1[t] = 0).",
			"pwr_temporal_ctrl");
		REQUIRE(generated.has_value());
		CHECK(has(*generated, "class pwr_temporal_ctrl {"));
		CHECK(has(*generated, "strategy_step"));
		CHECK(has(*generated, "outputs step(const inputs&"));
	}

	TEST_CASE("PWR-revised generated header compiles and steps" * doctest::skip(!ltlsynt_available())) {
		if (!has_cxx()) { MESSAGE(tau_test_cxx() << " not available, skipping"); return; }
		auto generated = emit_revised_cpp(
			"G(o1[t] = 0).",
			"G(o1[t] = 1).",
			"pwr_roundtrip");
		REQUIRE(generated.has_value());
		CHECK(compile_and_run_ok_step(*generated));
	}
}

// ── PWR-capable (revisable) emitter tests ──────────────────────────────────

TEST_SUITE("cpp_codegen_pwr_table") {

	TEST_CASE("PWR emitter produces revisable class" * doctest::skip(!ltlsynt_available())) {
		auto generated = emit_pwr_class("G(o1[t] = 0).", "pwr_safety");
		REQUIRE(generated.has_value());
		CHECK(has(*generated, "class pwr_safety {"));
		CHECK(has(*generated, "struct edge {"));
		CHECK(has(*generated, "struct strategy {"));
		// CG-N5: refusal is real code, not assert-only -- the emitted
		// revise() validates and returns bool under every build type.
		CHECK(has(*generated, "bool revise("));
		CHECK(has(*generated, "revision_count"));
		CHECK(has(*generated, "load_initial_strategy"));
	}

	TEST_CASE("PWR emitter includes step() and state()" * doctest::skip(!ltlsynt_available())) {
		auto generated = emit_pwr_class("G(o1[t] = 0).", "pwr_step");
		REQUIRE(generated.has_value());
		CHECK(has(*generated, "outputs step(const inputs&"));
		CHECK(has(*generated, "size_t state() const"));
		CHECK(has(*generated, "const tau_codegen_detail::strategy& strategy() const"));
	}

	TEST_CASE("emitted initial strategy embeds num_states/initial_state/edges" * doctest::skip(!ltlsynt_available())) {
		auto generated = emit_pwr_class("G(o1[t] = 0).", "pwr_init");
		REQUIRE(generated.has_value());
		CHECK(has(*generated, "strat_.num_states"));
		CHECK(has(*generated, "strat_.initial_state"));
		CHECK(has(*generated, "strat_.edges"));
		// CG-N5's AP-order embedding is superseded: the emitted strategy
		// carries num_inputs, which revise() verifies unconditionally.
		CHECK(has(*generated, "num_inputs"));
	}

	TEST_CASE("PWR emitter handles input+output spec" * doctest::skip(!ltlsynt_available())) {
		// the output under F: the input comparison is a proposition of its
		// own under either ltl-propositions mode
		tref fm = spec_main("G(i1[t] = 0 -> F(o1[t] = 0)).");
		REQUIRE(fm);
		auto r = solve_ltl_aba<node_t>(fm);
		REQUIRE(r.has_value());
		auto sol = r.value();
		REQUIRE(sol.has_value());
		auto d = build_program_desc_prop(sol->aut, sol->input_props,
			sol->output_props, "pwr_io", /*revisable=*/true).value();
		REQUIRE_FALSE(d.inputs.empty());
		REQUIRE_FALSE(d.outputs.empty());
		std::ostringstream os;
		emit_program(d, os);
		std::string s = os.str();
		CHECK(has(s, "struct inputs"));
		CHECK(has(s, "struct outputs"));
		CHECK(has(s, "bool " + d.inputs[0].cpp_name));
		CHECK(has(s, "bool " + d.outputs[0].cpp_name));
	}

	TEST_CASE("PWR emitter with different spec produces valid class" * doctest::skip(!ltlsynt_available())) {
		// Synthesize two different specs and verify both emit valid PWR classes.
		auto gen1 = emit_pwr_class("G(o1[t] = 0).", "pwr_spec1");
		auto gen2 = emit_pwr_class("G(o1[t] = 1).", "pwr_spec2");
		REQUIRE(gen1.has_value());
		REQUIRE(gen2.has_value());
		CHECK(has(*gen1, "class pwr_spec1 {"));
		CHECK(has(*gen1, "bool revise("));
		CHECK(has(*gen2, "class pwr_spec2 {"));
		CHECK(has(*gen2, "bool revise("));
	}

	TEST_CASE("PWR revisable class compiles and steps" * doctest::skip(!ltlsynt_available())) {
		if (!has_cxx()) { MESSAGE(tau_test_cxx() << " not available, skipping"); return; }
		auto generated = emit_pwr_class("G(o1[t] = 0).", "pwr_tbl_run");
		REQUIRE(generated.has_value());
		const std::string hdr = cg_tmp("_tau_pwr_tbl_test.h");
		const std::string main_f = cg_tmp("_tau_pwr_tbl_main.cpp");
		const std::string exe = cg_tmp("_tau_pwr_tbl_exe")
			+ tau_test_exe_suffix();
		{
			std::ofstream f(hdr);
			f << *generated;
		}
		{
			std::ofstream f(main_f);
			f <<
				"#include \"_tau_pwr_tbl_test.h\"\n"
				"#include <cstdio>\n"
				"int main() {\n"
				"  pwr_tbl_run c;\n"
				"  pwr_tbl_run::inputs in;\n"
				"  for (int i = 0; i < 4; ++i) {\n"
				"    auto o = c.step(in);\n"
				"    if (!o.ok) { std::printf(\"FAIL\\n\"); return 1; }\n"
				"  }\n"
				"  std::printf(\"OK\\n\");\n"
				"  return 0;\n"
				"}\n";
		}
		auto cc = tau_test_compile(exe, { main_f }, cg_tmp_dir());
		CHECK_MESSAGE(cc.ok, cc.out);
		auto run = tau_test_run({ exe });
		CHECK(run.exit_code == 0);
		std::istringstream out(run.out);
		std::string line;
		std::getline(out, line);
		CHECK(line == "OK");
	}

	TEST_CASE("PWR revise() compiles and resets state" * doctest::skip(!ltlsynt_available())) {
		if (!has_cxx()) { MESSAGE(tau_test_cxx() << " not available, skipping"); return; }
		// Generate two strategies from different specs, then revise().
		auto gen1 = emit_pwr_class("G(o1[t] = 0).", "pwr_rev_t");
		REQUIRE(gen1.has_value());

		// Build a second strategy's braced-init text directly from its
		// program_desc's edges (no standalone initializer-emitter exists).
		tref fm2 = spec_main("G(o1[t] = 1).");
		REQUIRE(fm2);
		auto r2 = solve_ltl_aba<node_t>(fm2);
		REQUIRE(r2.has_value());
		auto sol2 = r2.value();
		REQUIRE(sol2.has_value());
		auto d2 = build_program_desc_prop(sol2->aut, sol2->input_props,
			sol2->output_props).value();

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

		const std::string hdr = cg_tmp("_tau_pwr_rev_test.h");
		const std::string main_f = cg_tmp("_tau_pwr_rev_main.cpp");
		const std::string exe = cg_tmp("_tau_pwr_rev_exe")
			+ tau_test_exe_suffix();
		{
			std::ofstream f(hdr);
			f << *gen1;
		}
		{
			std::ofstream f(main_f);
			f << "#include \"_tau_pwr_rev_test.h\"\n"
			     "#include <cstdio>\n"
			     "#include <utility>\n"
			     "int main() {\n"
			     "  pwr_rev_t c;\n"
			     "  pwr_rev_t::inputs in;\n"
			     "  auto o1 = c.step(in);\n"
			     "  if (!o1.ok) { std::printf(\"FAIL step1\\n\"); return 1; }\n"
			     "  if (c.revision_count() != 0) { std::printf(\"FAIL rev0\\n\"); return 1; }\n"
			     "  // Now revise with new strategy\n"
			     "  tau_codegen_detail::strategy s2 = " << strat2.str() << ";\n"
			     "  if (!c.revise(std::move(s2))) { std::printf(\"FAIL revise_refused\\n\"); return 1; }\n"
			     "  if (c.revision_count() != 1) { std::printf(\"FAIL rev1\\n\"); return 1; }\n"
			     "  if (c.state() != c.strategy().initial_state) { std::printf(\"FAIL state\\n\"); return 1; }\n"
			     "  auto o2 = c.step(in);\n"
			     "  if (!o2.ok) { std::printf(\"FAIL step2\\n\"); return 1; }\n"
			     "  std::printf(\"OK\\n\");\n"
			     "  return 0;\n"
			     "}\n";
		}
		auto cc = tau_test_compile(exe, { main_f }, cg_tmp_dir());
		if (!cc.ok) MESSAGE("compile failed: ", cc.out);
		CHECK(cc.ok);
		auto run = tau_test_run({ exe });
		CHECK(run.exit_code == 0);
		std::istringstream out(run.out);
		std::string line;
		std::getline(out, line);
		CHECK(line == "OK");
	}
}



namespace {

// Compiles a program that offers the revise() of the class @p name, emitted
// for G(o1[t] = 0), three malformed strategies (a bad initial_state, an edge
// past the last state, the aps of another program) and then a valid one,
// with -DNDEBUG or with the asserts live, runs it, and returns the first line
// it prints: OK when each malformed strategy is refused with the running
// strategy and state left as they were, and the valid one is taken.
std::string revise_refusal_run(const std::string& name, bool ndebug) {
	auto gen = emit_pwr_class("G(o1[t] = 0).", name);
	REQUIRE(gen.has_value());
	const std::string hdr = cg_tmp("_tau_" + name + "_test.h");
	const std::string main_f = cg_tmp("_tau_" + name + "_main.cpp");
	const std::string exe = cg_tmp("_tau_" + name + "_exe")
		+ tau_test_exe_suffix();
	{ std::ofstream f(hdr); f << *gen; }
	{
		std::ofstream f(main_f);
		f << "#include \"_tau_" << name << "_test.h\"\n"
		     "#include <cstdio>\n"
		     "#include <vector>\n"
		     "using program = " << name << ";\n"
		     "int main() {\n"
		     "  program c;\n"
		     "  program::inputs in;\n"
		     "  auto o0 = c.step(in);\n"
		     "  if (!o0.ok) { std::printf(\"FAIL step0\\n\"); return 1; }\n"
		     "  size_t state_before = c.state();\n"
		     "  // initial_state=99 is out of range for a 1-state strategy.\n"
		     "  program::strategy_type bad;\n"
		     "  bad.num_states = 1;\n"
		     "  bad.initial_state = 99;\n"
		     "  bad.edges.resize(1);\n"
		     "  if (c.revise(std::move(bad))) { std::printf(\"ACCEPTED_INVALID\\n\"); return 1; }\n"
		     "  if (c.revision_count() != 0) { std::printf(\"FAIL revcount\\n\"); return 1; }\n"
		     "  if (c.state() != state_before) { std::printf(\"FAIL state_changed %zu\\n\", c.state()); return 1; }\n"
		     "  auto o1 = c.step(in);\n"
		     "  if (!o1.ok) { std::printf(\"FAIL step_after_refusal\\n\"); return 1; }\n"
		     "  // An edge to a state past the last one is refused too.\n"
		     "  program::strategy_type bad2;\n"
		     "  bad2.num_states = 1;\n"
		     "  bad2.initial_state = 0;\n"
		     "  bad2.edges.resize(1);\n"
		     "  bad2.edges[0].push_back({std::vector<int8_t>(program::program_aps().size(), 0), 7});\n"
		     "  if (c.revise(std::move(bad2))) { std::printf(\"ACCEPTED_BAD_DST\\n\"); return 1; }\n"
		     "  // A non-empty aps list differing from the program's is refused.\n"
		     "  program::strategy_type bad3 = c.strategy();\n"
		     "  bad3.aps = {\"__not_this_programs_ap__\"};\n"
		     "  if (c.revise(std::move(bad3))) { std::printf(\"ACCEPTED_BAD_APS\\n\"); return 1; }\n"
		     "  // A valid revision afterwards still succeeds.\n"
		     "  program::strategy_type good = c.strategy();\n"
		     "  if (!c.revise(std::move(good))) { std::printf(\"FAIL good_refused\\n\"); return 1; }\n"
		     "  if (c.revision_count() != 1) { std::printf(\"FAIL revcount2\\n\"); return 1; }\n"
		     "  auto o2 = c.step(in);\n"
		     "  if (!o2.ok) { std::printf(\"FAIL step_after_good\\n\"); return 1; }\n"
		     "  std::printf(\"OK\\n\");\n"
		     "  return 0;\n"
		     "}\n";
	}
	auto cc = tau_test_compile(exe, { main_f }, cg_tmp_dir(), 17, ndebug);
	REQUIRE_MESSAGE(cc.ok, cc.out);
	auto run = tau_test_run({ exe });
	std::istringstream out(run.out);
	std::string line;
	std::getline(out, line);
	if (run.exit_code != 0 && line.empty())
		line = "exit " + std::to_string(run.exit_code);
	return line;
}

} // namespace

TEST_SUITE("cpp_codegen_pwr_ndebug") {

	// revise() refuses a malformed strategy in every build of the program:
	// compiled with -DNDEBUG, the flag of a release build, and with the
	// asserts live.
	TEST_CASE("[CG-PWR-NDEBUG-01] revise() with an invalid strategy under -DNDEBUG") {
		if (!has_cxx()) { MESSAGE(tau_test_cxx() << " not available, skipping"); return; }
		CHECK(revise_refusal_run("PwrNdebug", /*ndebug=*/true)
			== std::string("OK"));
	}

	TEST_CASE("revise() refuses an invalid strategy with the asserts live") {
		auto gen = emit_pwr_class("G(o1[t] = 0).", "PwrAsserts");
		REQUIRE(gen.has_value());
		// the refusal is the check of revise(), which no assert ends first
		CHECK_FALSE(has(*gen, "assert("));
		if (!has_cxx()) { MESSAGE(tau_test_cxx() << " not available, skipping"); return; }
		CHECK(revise_refusal_run("PwrAsserts", /*ndebug=*/false)
			== std::string("OK"));
	}
}
