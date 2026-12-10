// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// codegen_witness contract: the emitted witness is a self-contained tref
// expression built from an exact qlt_rational(p, q), never a rounded double.

#include "test_init.h"
#include "test_codegen_helpers.h"
#include "cpp_codegen.h"
#include "ltl_aba.h"

#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <regex>
#include <sstream>
#include <string>

using namespace idni::tau_lang;

namespace {

// The witness the pack spells for the only variable of @p atom.
std::optional<std::string> witness_of(const char* atom) {
	tref fm = parse_wff_or_fail(atom);
	REQUIRE(fm != nullptr);
	const auto& fv = get_free_vars<node_t>(fm);
	REQUIRE(fv.size() == 1);
	return pack_codegen_witness<node_t>(
		tree<node_t>::get(fv[0]).get_ba_type(), fv[0], fm);
}

// The point a witness builds, read back from its qlt_rational(p, q), a part
// past long long from its digits; nullopt unless the witness is exactly the
// expression qlt_witness_expr spells for that point, so that a stray
// constructor or any text around it fails.
std::optional<qlt_rational> point_of(const std::string& w) {
	static const std::string part =
		R"re((\*::idni::tau_lang::big_int::from_string\("-?[0-9]+"\))re"
		R"re(|\(-9223372036854775807LL - 1\)|-?[0-9]+LL))re";
	static const std::regex ctor("::idni::tau_lang::qlt_rational\\("
		+ part + ", " + part + "\\)");
	std::smatch m;
	if (!std::regex_search(w, m, ctor)) return std::nullopt;
	auto read = [](const std::string& s) -> std::optional<big_int> {
		if (s.front() == '*') {
			const auto l = s.find('"'), r = s.rfind('"');
			return big_int::from_string(s.substr(l + 1, r - l - 1));
		}
		if (s.front() == '(')
			return big_int(std::numeric_limits<long long>::min());
		return big_int::from_string(s.substr(0, s.size() - 2));
	};
	auto p = read(m[1].str()), q = read(m[2].str());
	if (!p || !q || *q <= 0) return std::nullopt;
	qlt_rational x(*p, *q);
	if (w != qlt_witness_expr<node_t>(x)) return std::nullopt;
	return x;
}

// Strictly between the two close reciprocals of the cases below.
bool inside_gap(const qlt_rational& x) {
	return qlt_rational(1, 4000000009) < x && x < qlt_rational(1, 4000000007);
}

// Strictly between 1/(2^62 + 1) and 1/2^62, the gap whose simplest rational,
// 2/(2^63 + 1), has a denominator past long long.
bool inside_big_gap(const qlt_rational& x) {
	return qlt_rational(1, 4611686018427387905LL) < x
		&& x < qlt_rational(1, 4611686018427387904LL);
}
qlt_rational big_gap_witness() {
	return qlt_rational(big_int(2),
		*big_int::from_string("9223372036854775809"));
}

} // namespace

TEST_SUITE("qlt_codegen") {

	// A narrow interval (width 1e-6) whose exact midpoint the old contract
	// would have pushed through a C++ double literal ((double)p/(double)q
	// then %.17g) -- the round-trip that can place a rounded value outside a
	// narrow interval even though the source rational was exactly inside it.
	// The new contract removes that structurally: the witness is an exact
	// qlt_rational(p, q) embedded as integer literals, so it satisfies the
	// interval by construction, not by luck of the rounding.
	TEST_CASE("narrow interval: witness is an exact qlt_rational strictly inside it"
		* doctest::skip(!ltlsynt_available())) {
		auto sol = synth(
			"G(o1[t]:qlt > {1000001/2000000}:qlt "
			"&& o1[t]:qlt < {1000003/2000000}:qlt)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		CHECK(d->needs_tau_link);
		std::ostringstream os;
		emit_program(*d, os);
		std::string s = os.str();

		// The old contract emitted a bare double literal (something like
		// "0.50000099999999995" from %.17g) with no "qlt_rational(" text at
		// all -- this assertion alone would reject that output.
		REQUIRE(has(s, "qlt_rational("));

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		REQUIRE(q > 0);
		// lo = 1000001/2000000 < p/q < hi = 1000003/2000000, checked by
		// exact integer cross-multiplication -- no floating point at all.
		CHECK(p * 2000000 > 1000001LL * q);
		CHECK(p * 2000000 < 1000003LL * q);
	}

	TEST_CASE("the least long long is spelled without an out-of-range literal") {
		CHECK(qlt_ll_literal(std::numeric_limits<long long>::min())
			== "(-9223372036854775807LL - 1)");
		CHECK(qlt_ll_literal(-5) == "-5LL");
		CHECK(qlt_ll_literal(7) == "7LL");
		std::string s = qlt_witness_expr<node_t>(qlt_rational(
			std::numeric_limits<long long>::min(), 1));
		CHECK(has(s, "qlt_rational((-9223372036854775807LL - 1), 1LL)"));
		CHECK_FALSE(has(s, "-9223372036854775808"));
	}

	TEST_CASE("the emitted literals compile warning-free under -Werror"
		* doctest::skip(!tau_test_cxx_available(tau_test_cxx())
			|| tau_test_cxx_is_msvc(tau_test_cxx()))) {
		namespace fs = std::filesystem;
		auto dir = tau_test_tmp("qlt_literal");
		auto src = dir / "lit.cpp";
		{
			std::ofstream f(src);
			f << "#include <climits>\n"
			  << "static_assert(" << qlt_ll_literal(LLONG_MIN)
			  << " == LLONG_MIN);\n"
			  << "static_assert(" << qlt_ll_literal(LLONG_MAX)
			  << " == LLONG_MAX);\n"
			  << "static_assert(" << qlt_ll_literal(-3)
			  << " == -3);\nint main() {}\n";
		}
		auto run = tau_test_run({ tau_test_cxx(), "-std=c++17", "-Wall",
			"-Wextra", "-Werror", "-fsyntax-only", src.string() });
		CHECK_MESSAGE(run.exit_code == 0, run.out << run.err);
	}

	TEST_CASE("a ray with a representable point yields it") {
		auto w = witness_of("o1[t]:qlt < {-9223372036854775806}:qlt");
		REQUIRE(w.has_value());
		CHECK(has(*w, "qlt_rational(-9223372036854775807LL, 1LL)"));
	}

	// The point below the least long long, and the simplest rational
	// between the neighbours 1/(2^62 + 1) and 1/2^62, 2/(2^63 + 1), whose
	// denominator is past long long, are exact: a part that does not fit a
	// long long literal is read from its digits.
	TEST_CASE("an open ray below the least long long has a witness past it") {
		auto w = witness_of("o1[t]:qlt < {-9223372036854775808}:qlt");
		REQUIRE(w.has_value());
		auto x = point_of(*w);
		REQUIRE(x.has_value());
		CHECK(*x < qlt_rational(std::numeric_limits<long long>::min(), 1));
	}

	TEST_CASE("a gap is witnessed by its simplest rational") {
		auto w = witness_of("o1[t]:qlt > {1/4000000009}:qlt "
			"&& o1[t]:qlt < {1/4000000007}:qlt");
		REQUIRE(w.has_value());
		CHECK(has(*w, "qlt_rational(1LL, 4000000008LL)"));
		// the witness read back is the point, inside the gap
		auto x = point_of(*w);
		REQUIRE(x.has_value());
		CHECK(inside_gap(*x));
		CHECK(*x == qlt_rational(1, 4000000008));
	}

	TEST_CASE("a gap whose simplest rational is past long long has it as a witness") {
		auto w = witness_of("o1[t]:qlt > {1/4611686018427387905}:qlt "
			"&& o1[t]:qlt < {1/4611686018427387904}:qlt");
		REQUIRE(w.has_value());
		CHECK(has(*w, "qlt_rational(2LL, "
			"*::idni::tau_lang::big_int::from_string("
			"\"9223372036854775809\"))"));
		auto x = point_of(*w);
		REQUIRE(x.has_value());
		CHECK(inside_big_gap(*x));
		CHECK(*x == big_gap_witness());
	}

	TEST_CASE("an output whose witness is past long long gets it exactly"
		* doctest::skip(!ltlsynt_available())) {
		auto sol = synth("G(o1[t]:qlt > {1/4611686018427387905}:qlt "
			"&& o1[t]:qlt < {1/4611686018427387904}:qlt)");
		REQUIRE(sol.has_value());
		auto d = build_program_desc<node_t>(*sol);
		REQUIRE(d.has_value());
		std::ostringstream os;
		emit_program(*d, os);
		const std::string src = os.str();
		CHECK(has(src, "9223372036854775809"));
		// Every edge sets the output to a point of the gap, and the
		// program holds that witness.
		REQUIRE(d->outputs.size() == 1);
		const std::string& name = d->outputs.front().cpp_name;
		size_t edges = 0;
		for (const auto& out : d->edges)
			for (const auto& e : out) {
				REQUIRE(e.witness_ctors.size() == 1);
				CHECK(e.witness_ctors[0].first == name);
				auto x = point_of(e.witness_ctors[0].second);
				REQUIRE(x.has_value());
				CHECK(inside_big_gap(*x));
				CHECK(*x == big_gap_witness());
				CHECK(has(src, e.witness_ctors[0].second));
				++edges;
			}
		CHECK(edges > 0);
	}
}
