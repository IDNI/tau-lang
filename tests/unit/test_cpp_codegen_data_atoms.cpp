// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Tests for #60: data-atom witness emission in the tau→C++ codegen.
//
// When a spec contains qlt (DLO) output atoms, build_program_desc<node_t> +
// emit_program should:
//   - Emit `tref varname` in outputs instead of `bool o_pN`
//   - Embed the witness as the text of an exact rational, p/q, not a rounded
//     double
//   - Set needs_tau_link=true, since the library reads that text

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"
#include "tau_compile.h"

#include <algorithm>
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

// Each edge must set every output once, including a free output.
// Equal values on different edges may share their setter.
static size_t check_assignments(const program_desc& d, const std::string& header,
	std::initializer_list<std::string> names)
{
	size_t edges = 0;
	for (const auto& row : d.edges)
		for (const auto& e : row) {
			++edges;
			for (const auto& name : names)
				CHECK(std::count_if(e.witness_ctors.begin(), e.witness_ctors.end(),
					[&](const auto& w) { return w.first == name; }) == 1);
		}
	for (const auto& name : names) CHECK(has(header, "o." + name + " = v;"));
	std::string pattern = R"(\{)";
	for (size_t i = 0; i < names.size(); ++i) pattern += "w[0-9]+,";
	std::regex assignments(pattern + R"(\},)");
	auto first = std::sregex_iterator(header.begin(), header.end(), assignments);
	CHECK(size_t(std::distance(first, std::sregex_iterator{})) == edges);
	return edges;
}

} // namespace

TEST_SUITE("cpp_codegen_data_atoms") {

	// A synthesized strategy can compare the two outputs and solve them
	// jointly at runtime. Such a table needs the interpreter to play it.
	TEST_CASE("two qlt outputs can be synthesized and described") {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt || o2[t]:qlt > {1/2}:qlt)");
		REQUIRE(sol);
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		REQUIRE(d->outputs.size() == 2);
		std::ostringstream os;
		auto emitted = emit_program(*d, os);
		bool joint = false;
		for (const auto& field : d->outputs)
			joint |= field.kind == field_kind::witness_template;
		if (joint) {
			CHECK_FALSE(emitted.has_value());
			std::ostringstream why;
			emitted.print(why);
			CHECK(has(why.str(), "runtime witness solving"));
		} else CHECK(emitted.has_value());
	}

	// Play the same disjunction with a fixed two-state strategy. Each
	// edge forces just one output. The free field would otherwise keep
	// its initial nullptr, which is no qlt value.
	TEST_CASE("an edge leaving a qlt output free still assigns its witness") {
		auto first = api<node_t>::get_formula("o1[t]:qlt > {1/2}:qlt");
		auto second = api<node_t>::get_formula("o2[t]:qlt > {1/2}:qlt");
		REQUIRE(first.has_value());
		REQUIRE(second.has_value());
		ltl_aba_solution<node_t> sol;
		sol.atoms = {{first.value(), "p0"}, {second.value(), "p1"}};
		sol.output_props = {"p0", "p1"};
		sol.aut.aps = sol.output_props;
		sol.aut.num_states = 2;
		sol.aut.initial_state = 0;
		sol.aut.edges = {{hoa_edge{"0", 1, false}}, {hoa_edge{"1", 0, false}}};
		sol.aut.state_accepting = {false, false};
		auto d = build_program_desc<node_t>(sol);
		REQUIRE(d.has_value());
		std::ostringstream os;
		auto emitted = emit_program(*d, os);
		// the refusal, named when emit_program refuses the description
		std::ostringstream why;
		emitted.print(why);
		INFO(why.str());
		REQUIRE(emitted.has_value());
		CHECK(check_assignments(*d, os.str(), {"o1", "o2"}) == 2);
	}

	// Control: o1 is in every cube, so each edge assigned it already.
	TEST_CASE("G(o1:qlt > 1/2): o1 is in "
	          "every cube and every edge assigns it") {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt)");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		std::ostringstream os;
		REQUIRE(emit_program(*d, os).has_value());
		CHECK(check_assignments(*d, os.str(), {"o1"}) > 0);
	}

	TEST_CASE("G(o1:qlt > 1/2): emits tref o1 with an exact-rational factory expression") {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt)");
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
		CHECK(has(s, "program::constant(\"qlt\", -1, \""));
		CHECK(has(s, "o.o1 ="));
		// State machine structure still present.
		CHECK(has(s, "outputs step("));

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p * 2 > q);  // p/q > 1/2
	}

	// LG-6: a NEGATIVE output-qlt literal on an edge must constrain the
	// embedded witness. G(o1>0 && !(o1<2)) forces o1 >= 2; the old
	// positive-only witness computation picked 1.0 (satisfying o1>0 but
	// violating !(o1<2)), so the generated program left the synthesized
	// strategy while reporting ok=true.
	TEST_CASE("G(o1>0 && !(o1<2)): negative literal constrains the witness") {
		auto sol = synth(
			"G(o1[t]:qlt > {0}:qlt && !(o1[t]:qlt < {2}:qlt))");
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
		CHECK(p >= 2 * q);  // p/q >= 2
	}

	TEST_CASE("G(o1:qlt > 1/4): exact-rational witness satisfies > 1/4") {
		auto sol = synth("G(o1[t]:qlt > {1/4}:qlt)");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		CHECK(has(s, "tref o1"));
		CHECK(has(s, "o.o1 ="));

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p * 4 > q);  // p/q > 1/4
	}

	// A two-var data atom's value depends on the step's input, so o1 routes
	// as a witness-template field (solved at runtime by
	// table_step_provider) and the edge records the atom's prop; only the
	// standalone baked step() emitter, which cannot solve, refuses.
	TEST_CASE("G(o1:bv = i1:bv[8]): output routes as a witness template; the "
	          "standalone emitter refuses") {
		auto sol = synth("G(o1[t]:bv = i1[t]:bv[8])");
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

	TEST_CASE("G(o1:qlt > 1/3 && o1:qlt < 2/3): exact-rational witness stays in (1/3, 2/3)") {
		auto sol = synth("G(o1[t]:qlt > {1/3}:qlt && o1[t]:qlt < {2/3}:qlt)");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();
		CHECK(has(s, "tref o1"));
		CHECK(has(s, "o.o1 ="));
		CHECK(has(s, "ok = true"));

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p * 3 > q);      // p/q > 1/3
		CHECK(p * 3 < q * 2);  // p/q < 2/3
	}

	// Cheap structural checks; the compile+build+run coverage is the opt-in SDK-link test below.

	TEST_CASE("G(o1:qlt > 1/2): exact-rational witness satisfies > 1/2 (structural)") {
		auto sol = synth("G(o1[t]:qlt > {1/2}:qlt)");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol, "witness_gt");
		REQUIRE(d.has_value());
		CHECK(d->needs_tau_link);
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p * 2 > q);  // p/q > 1/2
	}

	TEST_CASE("G(o1:qlt > 1/4 && o1:qlt < 3/4): exact-rational witness stays in (1/4, 3/4) (structural)") {
		auto sol = synth("G(o1[t]:qlt > {1/4}:qlt && o1[t]:qlt < {3/4}:qlt)");
		REQUIRE_MESSAGE(sol, "the spec must parse and be REALIZABLE: an UNREALIZABLE here is the regression this suite exists to catch");
		auto d = build_program_desc<node_t>(*sol, "bounded_witness");
		REQUIRE(d.has_value());
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		CHECK(q > 0);
		CHECK(p * 4 > q);      // p/q > 1/4
		CHECK(p * 4 < q * 3);  // p/q < 3/4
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
