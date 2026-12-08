// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests for #60: data-atom witness emission in the tau→C++ codegen.
//
// When a spec contains qlt (DLO) output atoms, build_program_desc<node_t> +
// emit_program should:
//   - Emit `tref varname` in outputs instead of `bool o_pN`
//   - Embed an exact-rational witness factory expression (qlt_rational(p,q)
//     via the BA's own ba_constants pool), not a rounded double
//   - Set needs_tau_link=true, since the factory expression links tau

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"
#include "tau_compile.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <regex>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

namespace {

// This suite's scratch directory; the same name gives the same path in one
// process. tau_test_tmp removes it when the process exits.
static const std::filesystem::path& suite_scratch_dir() {
	static const std::filesystem::path dir =
		tau_test_tmp("test_cpp_codegen_data_atoms");
	return dir;
}

// Extract (p, q) from the running artifact's printed "{ p/q }" qlt witness.
static bool extract_printed_qlt(const std::string& s, long long& p, long long& q) {
	std::smatch m;
	if (!std::regex_search(s, m, std::regex(R"(\{\s*(-?\d+)/(\d+)\s*\})")))
		return false;
	p = std::stoll(m[1]); q = std::stoll(m[2]);
	return q != 0;
}

} // namespace

TEST_SUITE("cpp_codegen_data_atoms") {

	// An equality with a constant is an independent proposition, so
	// ltlsynt's strategy over it carries the witness; an order atom is
	// played by the data game, whose program solves each step.
	TEST_CASE("G(o1:qlt = 1/2): emits tref o1 with an exact-rational factory expression") {
		auto sol = synth("G(o1[t]:qlt = {1/2}:qlt)");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		CHECK(d->needs_tau_link);
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		// Must have a tref output field, not bool o_p0.
		CHECK(has(s, "tref o1"));
		CHECK_FALSE(has(s, "bool o_p0"));
		CHECK_FALSE(has(s, "bool o_p"));
		CHECK_FALSE(has(s, "double o1"));
		// The factory expression is baked in, and the assignment reads it back.
		CHECK(has(s, "qlt_rational("));
		CHECK(has(s, "ba_constants<"));
		CHECK(has(s, "ba_descriptor<"));
		CHECK(has(s, "o.o1 ="));
		// State machine structure still present.
		CHECK(has(s, "outputs step("));

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p * 2 == q);  // p/q = 1/2
	}

	// LG-6: a NEGATIVE output-qlt literal on an edge must constrain the
	// embedded witness: G(!(o1 = 2)) rules 2 out, so a positive-only
	// witness computation that ignored the literal could pick it and leave
	// the synthesized strategy while reporting ok=true.
	TEST_CASE("G(!(o1 = 2)): negative literal constrains the witness") {
		auto sol = synth("G(!(o1[t]:qlt = {2}:qlt))");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		CHECK(has(s, "tref o1"));
		REQUIRE(has(s, "o.o1 ="));

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p != 2 * q);  // p/q != 2
	}

	// A two-var data atom's value depends on the step's input, so o1 routes
	// as a witness-template field (solved at runtime by
	// table_step_provider) and the edge records the atom's prop; only the
	// standalone baked step() emitter, which cannot solve, refuses. The data
	// game's view over qlt keeps the order atom.
	TEST_CASE("G(F(o1:qlt > i1:qlt)): output routes as a witness template; the "
	          "standalone emitter refuses") {
		auto sol = synth("G(F(o1[t]:qlt > i1[t]:qlt))");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		REQUIRE(d->atoms.size() == 1);
		CHECK(d->needs_tau_link);
		bool tmpl_field = false;
		for (auto& f : d->outputs)
			if (f.kind == field_kind::witness_template && f.prop == "o1")
				tmpl_field = true;
		CHECK(tmpl_field);
		bool tmpl_edge = false;
		for (auto& es : d->edges) for (auto& e : es)
			if (!e.witness_template_props.empty()) tmpl_edge = true;
		CHECK(tmpl_edge);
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
				CHECK(*name == "o1");
			}
		}
		CHECK(found_summary);
		CHECK(found_name_attr);
	}

	TEST_CASE("G(o1:qlt > 1/2): compile_spec builds and runs, printed witness satisfies the bound") {
		if (!run_sdk_link_test()) {
			MESSAGE("TAU_CODEGEN_RUN_SDK_LINK_TEST not set; skipping the "
				"compile+build+run coverage (structural tests above cover "
				"the emitted text on every run)");
			return;
		}
		namespace stdfs = std::filesystem;
		stdfs::path bdir = suite_scratch_dir() / "test_cpp_codegen_sdk_link.build";
		std::error_code ec;
		stdfs::remove_all(bdir, ec);

		auto res = compile_spec<node_t>("G(o1[t]:qlt > {1/2}:qlt)", "", bdir.string());
		std::ostringstream err; res.print(err);
		REQUIRE_MESSAGE(res.has_value(), err.str());
		REQUIRE_MESSAGE(res.value().ok(), err.str());

		std::string out = run_capture(res.value().exe_path).out;
		CHECK(has(out, "OK"));

		long long p = 0, q = 0;
		REQUIRE(extract_printed_qlt(out, p, q));
		CHECK(q > 0);
		CHECK(p * 2 > q);  // p/q > 1/2

		stdfs::remove_all(bdir, ec);
	}
}
