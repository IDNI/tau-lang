// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// codegen_witness contract: the witness is an exact rational, and a generated
// program holds it as one, never as a rounded double.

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

// The point the pack gives the only variable of @p atom, read back from the
// text a generated program holds; nullopt when it gives none.
std::optional<qlt_rational> witness_of(const char* atom) {
	using tau = tree<node_t>;
	tref fm = parse_wff_or_fail(atom);
	REQUIRE(fm != nullptr);
	const auto& fv = get_free_vars<node_t>(fm);
	REQUIRE(fv.size() == 1);
	auto w = pack_codegen_witness<node_t>(
		tau::get(fv[0]).get_ba_type(), fv[0], fm);
	if (!w) return std::nullopt;
	auto read = qlt_codegen_constant(constant_text(*w));
	REQUIRE(read.has_value());
	return qlt_point_of(*read);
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

		long long p = 0, q = 0;
		REQUIRE(extract_qlt_rational(s, p, q));
		REQUIRE(q > 0);
		// lo = 1000001/2000000 < p/q < hi = 1000003/2000000, checked by
		// exact integer cross-multiplication -- no floating point at all.
		CHECK(p * 2000000 > 1000001LL * q);
		CHECK(p * 2000000 < 1000003LL * q);
	}

	TEST_CASE("codegen_constant_text: a point is p/q, however large") {
		auto text = [](const qlt_rational& r) {
			return qlt_codegen_constant_text(qlt_point(r)).value_or("");
		};
		CHECK(text(qlt_rational(1, 2)) == "1/2");
		CHECK(text(qlt_rational(-6, 4)) == "-3/2");
		CHECK(text(qlt_rational(std::numeric_limits<long long>::min(), 1))
			== "-9223372036854775808/1");
		CHECK(text(big_gap_witness()) == "2/9223372036854775809");
	}

	TEST_CASE("codegen_constant_text: an interval has no text") {
		qlt_piece p;
		p.lo = qlt_endpoint{ qlt_rational(0, 1), qlt_bound::CLOSED };
		p.hi = qlt_endpoint{ qlt_rational(1, 1), qlt_bound::CLOSED };
		CHECK_FALSE(qlt_codegen_constant_text(qlt{{ p }}).has_value());
	}

	TEST_CASE("codegen_constant: a text that is no point is refused") {
		for (const char* t : { "", "1", "1/0", "1/-2", "/", "a/b", "1/2/3" }) {
			CAPTURE(t);
			CHECK_FALSE(qlt_codegen_constant(t).has_value());
		}
	}

	TEST_CASE("a ray with a representable point yields it") {
		auto w = witness_of("o1[t]:qlt < {-9223372036854775806}:qlt");
		REQUIRE(w.has_value());
		CHECK(*w == qlt_rational(-9223372036854775807LL, 1));
	}

	// The point below the least long long, and the simplest rational
	// between the neighbours 1/(2^62 + 1) and 1/2^62, 2/(2^63 + 1), whose
	// denominator is past long long, are exact.
	TEST_CASE("an open ray below the least long long has a witness past it") {
		auto w = witness_of("o1[t]:qlt < {-9223372036854775808}:qlt");
		REQUIRE(w.has_value());
		CHECK(*w < qlt_rational(std::numeric_limits<long long>::min(), 1));
	}

	TEST_CASE("a gap is witnessed by its simplest rational") {
		auto w = witness_of("o1[t]:qlt > {1/4000000009}:qlt "
			"&& o1[t]:qlt < {1/4000000007}:qlt");
		REQUIRE(w.has_value());
		CHECK(inside_gap(*w));
		CHECK(*w == qlt_rational(1, 4000000008));
	}

	TEST_CASE("a gap whose simplest rational is past long long has it as a witness") {
		auto w = witness_of("o1[t]:qlt > {1/4611686018427387905}:qlt "
			"&& o1[t]:qlt < {1/4611686018427387904}:qlt");
		REQUIRE(w.has_value());
		CHECK(inside_big_gap(*w));
		CHECK(*w == big_gap_witness());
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
		// Every edge sets the output to a point of the gap, and the
		// program holds that witness.
		REQUIRE(d->outputs.size() == 1);
		const std::string& name = d->outputs.front().prop;
		size_t edges = 0;
		for (const auto& out : d->edges)
			for (const auto& e : out) {
				REQUIRE(e.witness_ctors.size() == 1);
				CHECK(e.witness_ctors[0].first == name);
				CHECK(e.witness_ctors[0].second == constant_call(
					"qlt", -1, "2/9223372036854775809"));
				CHECK(has(src, e.witness_ctors[0].second));
				++edges;
			}
		CHECK(edges > 0);
	}
}
