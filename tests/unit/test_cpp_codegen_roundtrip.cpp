// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Round-trip test: emit C++ program from a known hoa_automaton, write it to
// a temp file, compile it with the host C++ compiler, link + run a tiny
// driver, and check runtime behavior matches the synthesized strategy.

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

// CG-N11: per-process scratch directory instead of fixed, predictable /tmp
// names -- concurrent checkouts running this suite used to clobber each
// other's headers/binaries. tau_test_tmp puts it under the platform temp dir
// with a random suffix, so the suite also builds and runs on MinGW and MSVC.
static const std::string& cg_tmp_dir() {
	static const std::string dir = tau_test_tmp("cg_roundtrip").string();
	return dir;
}
static std::string cg_tmp(const std::string& name) {
	return cg_tmp_dir() + "/" + name;
}

using namespace idni::tau_lang;

namespace {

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

bool compile_and_run_echo(const std::string& header_src) {
	const std::string hdr_path = cg_tmp("_tau_codegen_test_ctrl.h");
	const std::string main_path = cg_tmp("_tau_codegen_test_main.cpp");
	const std::string exe_path = cg_tmp("_tau_codegen_test_exe")
		+ tau_test_exe_suffix();

	{
		std::ofstream f(hdr_path);
		f << header_src;
	}
	{
		std::ofstream f(main_path);
		f <<
		    "#include \"_tau_codegen_test_ctrl.h\"\n"
		    "#include <cstdio>\n"
		    "int main() {\n"
		    "  echo_ctrl c;\n"
		    "  echo_ctrl::inputs in;\n"
		    "  in.in_sig = true;\n"
		    "  auto o1 = c.step(in);\n"
		    "  if (!o1.ok || !o1.out_sig) { std::printf(\"FAIL1\\n\"); return 1; }\n"
		    "  in.in_sig = false;\n"
		    "  auto o2 = c.step(in);\n"
		    "  if (!o2.ok || o2.out_sig)  { std::printf(\"FAIL2\\n\"); return 2; }\n"
		    "  std::printf(\"OK\\n\");\n"
		    "  return 0;\n"
		    "}\n";
	}

	// The header is found through -I<scratch dir>, matching the #include.
	auto built = tau_test_compile(exe_path, { main_path }, cg_tmp_dir(), 17,
		/*ndebug=*/false, /*lto=*/true);
	if (!built.ok) { MESSAGE(built.out); return false; }
	auto run = tau_test_run({ exe_path });
	if (run.exit_code != 0) { MESSAGE(run.out << run.err); return false; }
	std::istringstream out(run.out);
	std::string line; std::getline(out, line);
	return line == "OK";
}

// Generic compile+run: writes `header_src` to a uniquely-named header,
// wraps `main_body` (the code inside int main(){...}, referencing the
// header's class directly) with the #include + boilerplate, compiles,
// runs, and returns the first line of stdout (empty string on failure).
std::string compile_and_run(const std::string& header_src,
                             const std::string& main_body,
                             const std::string& tag,
                             const std::string& preamble = "",
                             const std::string& includes = cg_tmp_dir()) {
	std::string hdr_path  = cg_tmp("_tau_cg_rt_" + tag + ".h");
	std::string hdr_name  = std::filesystem::path(hdr_path).filename().string();
	std::string main_path = cg_tmp("_tau_cg_rt_" + tag + "_main.cpp");
	std::string exe_path  = cg_tmp("_tau_cg_rt_" + tag + "_exe")
		+ tau_test_exe_suffix();

	{ std::ofstream f(hdr_path); f << header_src; }
	{
		std::ofstream f(main_path);
		f << "#include \"" << hdr_name << "\"\n"
		     "#include <cstdio>\n"
		     "#include <cstring>\n"
		  << preamble
		  << "int main() {\n" << main_body << "\n}\n";
	}

	if (!tau_test_compile(exe_path, { main_path }, includes).ok)
		return "";
	auto run = tau_test_run({ exe_path });
	if (run.exit_code != 0) return "";
	std::istringstream out(run.out);
	std::string line; std::getline(out, line);
	return line;
}

} // namespace

TEST_SUITE("cpp_codegen_roundtrip") {

	TEST_CASE("a flag-only program linking tau matches its step guards"
		* doctest::skip(!has_cxx())) {
		program_desc d;
		d.class_name = "Stepped";
		d.num_states = 1;
		d.inputs = {{"i", "i"}};
		d.outputs = {{"o", "o"}};
		d.step_guard_ks = {3};
		d.needs_tau_link = true;
		edge_desc e;
		e.guard = {1, -1, 1};
		d.edges = {{e}};
		std::ostringstream os;
		REQUIRE(emit_program(d, os).has_value());
		auto src = std::filesystem::path(__FILE__).parent_path()
			.parent_path().parent_path() / "src";
		CHECK(compile_and_run(os.str(), R"(
			Stepped p;
			if (p.program_aps() != std::vector<std::string>{"i", "__step_ge3", "o"})
				return 1;
			if (p.step({false}).ok) return 2;
			for (int k = 0; k < 3; ++k) {
				auto o = p.step({true});
				if (!o.ok || !o.o || p.state() != 0) return 3;
			}
			if (p.step({true}).ok || p.step({false}).ok) return 4;
			std::puts("OK");
		)", "stepped", "#include \"codegen_strategy.h\"\n", src.string()) == "OK");
	}

	TEST_CASE("a witness-bearing program uses the same guard slots as a flag"
		* doctest::skip(!has_cxx())) {
		program_desc d;
		d.class_name = "Mixed";
		d.num_states = 2;
		d.inputs = {{"i", "i"}};
		d.outputs = {{"f", "f"}, {"w", "w", field_kind::witness}};
		d.step_guard_ks = {2};
		d.needs_tau_link = true;
		edge_desc early, late, fallback;
		early.guard = {1, -1, 1};
		early.witness_ctors = {{"w", "make_w()"}};
		late.guard = {-1, 1, -1};
		late.dst = 1; // Distinguish this edge from the fallback with the same outputs.
		fallback.guard = {0, 0, 0};
		d.edges = {{early, late, fallback}, {}};
		std::ostringstream os;
		os << R"(#include "program_main.h"
static std::int64_t value;
static int calls;
static idni::tref make_w() { ++calls; return &value; }
)";
		REQUIRE(emit_program(d, os).has_value());
		auto src = std::filesystem::path(__FILE__).parent_path()
			.parent_path().parent_path() / "src";
		CHECK(compile_and_run(os.str(), R"(
			Mixed p;
			auto a = p.step({false});
			if (!a.ok || a.f || a.w || p.state() || calls) return 1;
			auto b = p.step({true});
			if (!b.ok || !b.f || b.w != &value || p.state() || calls != 1) return 2;
			auto c = p.step({true});
			if (!c.ok || c.f || c.w || p.state()) return 3;
			auto d = p.step({false});
			if (!d.ok || d.f || d.w || p.state() != 1) return 4;
			auto again = Mixed{}.step({true});
			if (!again.ok || !again.f || again.w != &value || calls != 1) return 5;
			std::puts("OK");
		)", "mixed_slots", "", src.string()) == "OK");
	}

	TEST_CASE("fixed tables take the first matching edge without allocating"
		* doctest::skip(!has_cxx())) {
		std::ostringstream os;
		os << R"(#include "program_main.h"
#include <cstdlib>
static unsigned allocations, calls;
void* operator new(std::size_t n) {
	++allocations;
	if (void* p = std::malloc(n ? n : 1)) return p;
	std::abort();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
static std::int64_t box[7];
static idni::tref make(int k) { ++calls; return &box[k]; }
)";
		program_desc d;
		d.class_name = "Dense";
		d.needs_tau_link = true;
		d.inputs = {{"a", "a"}, {"b", "b"}, {"c", "c"}, {"d", "d"}};
		d.outputs = {{"f", "f"}, {"w", "w", field_kind::witness}};
		d.num_states = 1;
		d.edges.resize(1);
		auto edge = [](size_t key, size_t value) {
			edge_desc e;
			for (size_t bit : {1u, 2u, 4u, 8u, 2u})
				e.guard.push_back(static_cast<std::int8_t>(key & bit ? 1 : -1));
			e.witness_ctors = {{"w", "make(" + std::to_string(value) + ")"}};
			return e;
		};
		// All valuations, in an order different from the input bits.
		for (size_t i = 0; i < 16; ++i) {
			const size_t key = (5 * i + 3) % 16;
			d.edges[0].push_back(edge(key, key % 7));
		}
		REQUIRE(emit_program(d, os).has_value());

		// Still sixteen edges, but two for 3 and none for 14.
		d.class_name = "Hole";
		d.edges[0].back() = edge(3, 0);
		REQUIRE(emit_program(d, os).has_value());

		// No edge for 11. For the other prefixes the first edge tests c,
		// the next takes either c. Only the first changes state.
		d.class_name = "Overlap";
		d.num_states = 2;
		d.initial_state = 1;
		d.edges = {{}, {}};
		for (size_t s : {0u, 1u}) for (size_t key : {2u, 0u, 1u}) {
			auto e = edge(key, 3 * s + key);
			e.guard[2] = 1;
			e.guard[3] = 0;
			e.dst = 1 - s;
			d.edges[s].push_back(e);
			e.guard.resize(2);
			e.witness_ctors.clear();
			e.dst = s;
			d.edges[s].push_back(e);
		}
		REQUIRE(emit_program(d, os).has_value());
		auto src = std::filesystem::path(__FILE__).parent_path()
			.parent_path().parent_path() / "src";
		CHECK(compile_and_run(os.str(), R"(
			const auto before = allocations;
			Dense p;
			Overlap q;
			for (int i = 0; i < 16; ++i) {
				auto o = p.step({bool(i&1), bool(i&2), bool(i&4), bool(i&8)});
				if (!o.ok || o.f != bool(i&2) || o.w != &box[i%7]) return 1;
			}
			if (calls != 7) return 2;
			Hole h;
			if (h.step({false,true,true,true}).ok) return 7;
			auto z = h.step({true,true,false,false});
			if (!z.ok || z.w != &box[3]) return 8;
			for (std::size_t s : {1, 0}) {
				if (q.step({true,true,true,true}).ok || q.state() != s) return 3;
				auto x = q.step({true,false,false,true});
				if (!x.ok || x.f || x.w || q.state() != s) return 4;
				auto y = q.step({false,true,true,true});
				if (!y.ok || !y.f || y.w != &box[3*s+2] || q.state() == s) return 5;
			}
			if (allocations != before) return 6;
			std::puts("OK");
		)", "fixed", "", src.string()) == "OK");
	}

	TEST_CASE("echo spec: emit → host C++ compiler → run passes"
		* doctest::skip(!has_cxx())) {
		auto d = build_program_desc_prop(
			echo_spec(), {"in_sig"}, {"out_sig"}, "echo_ctrl").value();
		REQUIRE_FALSE(d.needs_tau_link);
		std::ostringstream os;
		emit_program(d, os);
		CHECK(compile_and_run_echo(os.str()));
	}

	TEST_CASE("two self-contained classes can use the same strategy declarations"
		* doctest::skip(!has_cxx())) {
		std::ostringstream os;
		for (auto name : {"First", "Second"}) {
			auto d = build_program_desc_prop(echo_spec(), {"in_sig"}, {"out_sig"}, name);
			REQUIRE(d.has_value());
			REQUIRE(emit_program(*d, os).has_value());
		}
		auto result = compile_and_run(os.str(), R"(
			auto a = First{}.step({true});
			auto b = Second{}.step({false});
			if (!a.ok || !b.ok || !a.out_sig || b.out_sig) return 1;
			std::puts("OK");
		)", "two_classes");
		CHECK(result == "OK");
	}

	TEST_CASE("a mixed class sets only the chosen edge's values and advances on success"
		* doctest::skip(!has_cxx())) {
		program_desc d;
		d.class_name = "Mixed";
		d.needs_tau_link = true;
		d.num_states = 2;
		d.inputs = {{"i", "i"}};
		d.step_guard_ks = {2};
		d.outputs = {{"f", "f"}, {"o.a", "o_a", field_kind::witness},
			{"b", "b", field_kind::witness}};
		edge_desc start, repeat, done;
		start.guard = {1, -1, 1};
		start.dst = 1;
		start.witness_ctors = {{"o.a", "make_a()"}};
		repeat.guard = {0, -1, -1};
		repeat.dst = 1;
		repeat.witness_ctors = {{"b", "make_b()"}, {"o.a", "make_a()"}};
		done.guard = {0, 0, 0};
		d.edges = {{start}, {repeat, done}};
		std::ostringstream os;
		os << R"(#include "program_main.h"
static int calls_a, calls_b;
static std::int64_t a, b;
static idni::tref make_a() { ++calls_a; return &a; }
static idni::tref make_b() { ++calls_b; return &b; }
)";
		REQUIRE(emit_program(d, os).has_value());
		auto src = std::filesystem::path(__FILE__).parent_path()
			.parent_path().parent_path() / "src";
		auto result = compile_and_run(os.str(), R"(
			Mixed m;
			if (m.step({false}).ok || m.state() != 0 || calls_a || calls_b) return 1;
			auto x = m.step({true});
			if (!x.ok || !x.f || x.o_a != &a || x.b || m.state() != 1) return 2;
			if (calls_a != 1 || calls_b) return 3;
			auto y = m.step({false});
			if (!y.ok || y.f || y.o_a != &a || y.b != &b || m.state() != 1) return 4;
			auto z = m.step({true});
			if (!z.ok || z.f || z.o_a || z.b || m.state() != 0) return 5;
			if (calls_a != 1 || calls_b != 1) return 6;
			std::puts("OK");
		)", "mixed", "", src.string());
		CHECK(result == "OK");
	}

	// ── Re-ports of the pre-rebase compiled regressions (CG-RT1/CG-RT2/CG-RT5) ──

	// CG-N2 (compiled): the paren'd disjunctive conjunct "(0|1)" must gate
	// the edge -- with a=F,b=F,c=T the edge must NOT fire.
	TEST_CASE("[CG-GUARD-02] compiled: parenthesised disjunctive conjunct must gate the edge"
		* doctest::skip(!has_cxx())) {
		hoa_automaton a;
		a.num_states = 1;
		a.initial_state = 0;
		a.aps = {"a", "b", "c", "o"};
		a.edges.resize(1);
		a.edges[0].push_back(hoa_edge{"(0|1)&2&3", 0, false});
		a.edges[0].push_back(hoa_edge{"!3", 0, false});
		std::ostringstream os;
		auto d = build_program_desc_prop(a, {"a", "b", "c"}, {"o"}, "ParenGate").value();
		emit_program(d, os);
		std::string result = compile_and_run(os.str(),
			"  ParenGate p;\n"
			"  ParenGate::inputs in;\n"
			"  in.a = false; in.b = false; in.c = true;\n"
			"  auto o = p.step(in);\n"
			"  std::printf(\"%s\\n\", (o.ok && !o.o) ? \"OK\" : \"WRONGFIRE\");\n",
			"cgn2");
		CHECK(result == "OK");
	}

	// CG-N9 (compiled): a guard label "f" listed first must never fire.
	TEST_CASE("[CG-GUARD-03] compiled: guard 'f' must never fire"
		* doctest::skip(!has_cxx())) {
		hoa_automaton a;
		a.num_states = 2;
		a.initial_state = 0;
		a.aps = {"o"};
		a.edges.resize(2);
		a.edges[0].push_back(hoa_edge{"f", 0, false}); // must never fire
		a.edges[0].push_back(hoa_edge{"t", 1, false}); // must always fire
		a.edges[1].push_back(hoa_edge{"t", 1, false});
		std::ostringstream os;
		auto d = build_program_desc_prop(a, {}, {"o"}, "DeadGuard").value();
		emit_program(d, os);
		std::string result = compile_and_run(os.str(),
			"  DeadGuard d;\n"
			"  DeadGuard::inputs in;\n"
			"  auto o = d.step(in);\n"
			"  std::printf(\"%s\\n\", (o.ok && d.state() == 1) "
			"? \"OK\" : \"STUCK_AT_Q0\");\n",
			"cgn9");
		CHECK(result == "OK");
	}

	// CG-RT2: multi-state compiled roundtrip -- full cycle plus the
	// no-matching-edge ok==false path.
	TEST_CASE("[CG-RT-02] compiled 3-state roundtrip: full cycle + ok=false on no match"
		* doctest::skip(!has_cxx())) {
		hoa_automaton a;
		a.num_states = 3;
		a.initial_state = 0;
		a.aps = {"i", "o"};
		a.edges.resize(3);
		a.edges[0].push_back(hoa_edge{"0&1",  1, false});  // q0 -[i&o]-> q1
		a.edges[1].push_back(hoa_edge{"!0&1", 2, false});  // q1 -[!i&o]-> q2
		a.edges[2].push_back(hoa_edge{"1",    0, false});  // q2 -[o]-> q0
		std::ostringstream os;
		auto d = build_program_desc_prop(a, {"i"}, {"o"}, "Cycle3").value();
		emit_program(d, os);
		std::string result = compile_and_run(os.str(),
			"  Cycle3 c;\n"
			"  Cycle3::inputs in;\n"
			"  in.i = true;\n"
			"  auto s0 = c.step(in);  // q0 -> q1\n"
			"  in.i = false;\n"
			"  auto s1 = c.step(in);  // q1 -> q2\n"
			"  auto s2 = c.step(in);  // q2 -[o]-> q0 (guard '1' ignores input)\n"
			"  bool cycle_ok = s0.ok && s1.ok && s2.ok "
			"&& c.state() == 0;\n"
			"  in.i = false;\n"
			"  auto s3 = c.step(in);  // q0 requires i&o: fails\n"
			"  std::printf(\"%s\\n\", (cycle_ok && !s3.ok) ? \"OK\" : \"BROKEN\");\n",
			"cgrt02");
		CHECK(result == "OK");
	}

}
