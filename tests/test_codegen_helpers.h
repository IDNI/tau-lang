// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#ifndef __IDNI__TAU__TESTS__TEST_CODEGEN_HELPERS_H__
#define __IDNI__TAU__TESTS__TEST_CODEGEN_HELPERS_H__

// Helpers of the code generation suites, over the full pack.
#include "test_tau_helpers.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"

#include <optional>
#include <string>

namespace idni::tau_lang {

// The solution synthesized for @p spec; nullopt when it does not parse or is
// unrealizable. An undecided verdict fails the test.
inline std::optional<ltl_aba_solution<node_t>> synth(const std::string& spec) {
	auto fm = api<node_t>::get_formula(spec);
	if (!fm.has_value()) return std::nullopt;
	auto r = solve_ltl_aba<node_t>(fm.value());
	REQUIRE(r.has_value());
	return r.value();
}

// Whether @p s contains @p pat.
inline bool has(const std::string& s, const std::string& pat) {
	return s.find(pat) != std::string::npos;
}

// Whether a host C++ compiler is there to build an emitted program.
inline bool has_cxx() { return tau_test_cxx_available(tau_test_cxx()); }

// Opt-in: an SDK-link case drives a real, minutes-long cmake configure+build.
inline bool run_sdk_link_test() {
	auto v = test_env("TAU_CODEGEN_RUN_SDK_LINK_TEST");
	v.print_pending();
	REQUIRE(v.has_value());
	return v.value() && !v.value()->empty() && *v.value() != "0";
}

// The call that builds the constant @p text of the type @p family, of
// parameter @p param unless -1, in a generated program (program_main.h).
inline std::string constant_call(const std::string& family, int param,
	const std::string& text)
{
	return "::idni::tau_lang::program::constant(\"" + family + "\", "
		+ std::to_string(param) + ", \"" + text + "\")";
}

// The constant @p cst as the text a generated program holds; it must have one
// that reads back as the same constant.
inline std::string constant_text(tref cst) {
	using tau = tree<node_t>;
	auto text = pack_codegen_constant_text<node_t>(
		tau::get(cst).get_ba_constant());
	REQUIRE(text.has_value());
	REQUIRE(text.value().has_value());
	auto type = tau::get(cst).get_ba_type_tree();
	REQUIRE(type.has_value());
	auto read = pack_codegen_constant<node_t>(type.value(), *text.value());
	REQUIRE(read.has_value());
	CHECK(tau::get_ba_constant(*read, type.value()) == cst);
	return *text.value();
}

// The (p, q) integer components of the LAST qlt constant `p/q` of the
// generated text @p s. Earlier occurrences belong to program_desc::atoms'
// ground-constant rendering (emitted ahead of step()); the witness's own is
// emitted inside step().
inline bool extract_qlt_rational(const std::string& s, long long& p, long long& q) {
	static const std::string tag = "constant(\"qlt\", -1, \"";
	auto pos = s.rfind(tag);
	if (pos == std::string::npos) return false;
	pos += tag.size();
	auto slash = s.find('/', pos);
	if (slash == std::string::npos) return false;
	auto close = s.find('"', slash);
	if (close == std::string::npos) return false;
	try {
		p = std::stoll(s.substr(pos, slash - pos));
		q = std::stoll(s.substr(slash + 1, close - slash - 1));
	} catch (...) { return false; }
	return q != 0;
}

// The combined stdout+stderr of a run and its exit code. spawn_capture
// decides the exit code itself, so only the zero/non-zero distinction is
// meaningful (see tau_test_run).
struct captured_run { std::string out; int exit_code = -1; };

// Runs the artifact @p exe_path with @p stdin_data on its input.
inline captured_run run_capture(const std::string& exe_path,
	const std::string& stdin_data = "")
{
	auto run = tau_test_run({ exe_path }, stdin_data);
	return { run.out + run.err, run.exit_code };
}

} // namespace idni::tau_lang

#endif // __IDNI__TAU__TESTS__TEST_CODEGEN_HELPERS_H__
