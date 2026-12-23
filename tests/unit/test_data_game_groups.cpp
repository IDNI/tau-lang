// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The codes of a data game are laid out by the groups of streams that some
// comparison reads together, and a step back takes the values of a dense order
// out one at a time, among the points they are compared with (code_window in
// ltl_aba_data_game.tmpl.h). So a specification of many streams costs what its
// comparisons relate, and not the ways to order or tell apart all its values.
// The answers below follow from the types: qlt has no ends and a value between
// any two, bv[8] has a greatest value.

#include <sstream>

#include "test_init.h"
#include "test_tau_helpers.h"

using tau_api = api<node_t>;

namespace {

std::string all_of(size_t n, const std::function<std::string(size_t)>& part) {
	std::string s;
	for (size_t k = 1; k <= n; ++k) s += (k > 1 ? " && " : "") + part(k);
	return s;
}

std::string out(size_t k, const std::string& type, const char* at = "t") {
	return "o" + std::to_string(k) + "[" + at + "]:" + type;
}

// n outputs, each put in relation @p op to its last value while i0 is 1, and
// kept while it is 0.
std::string registers(size_t n, const std::string& type, const std::string& op) {
	return "G ([t > 0] -> (" + all_of(n, [&](size_t k) {
		const std::string now = out(k, type), last = out(k, type, "t-1");
		return "(i0[t]:bv[1] = 1 -> " + now + op + last + ")"
			" && (i0[t]:bv[1] = 0 -> " + now + " = " + last + ")";
	}) + "))";
}

// n outputs in ascending order below 10, each going up while i0 is 1.
std::string ladder(size_t n) {
	return "(G (" + all_of(n, [&](size_t k) {
		return out(k, "qlt") + " < " + (k < n ? out(k + 1, "qlt")
			: "{10}:qlt"); }) + ")) && (G ([t > 0] -> (i0[t]:bv[1] = 1 -> ("
		+ all_of(n, [&](size_t k) {
			return out(k, "qlt") + " > " + out(k, "qlt", "t-1"); })
		+ "))))";
}

std::optional<bool> realizable(const std::string& spec) {
	tau_api::reset_definitions();
	auto r = tau_api::realizable(spec + ".");
	if (!r.has_value()) return std::nullopt;
	return r.value();
}

// The rational a value of qlt is written as: 3, -1/2, {1/2}.
double rational(const std::string& text) {
	std::string s;
	for (char c : text) {
		if (c == '}' || c == ':') break;
		if (c != '{' && c != ' ') s += c;
	}
	std::istringstream in(s);
	double a = 0, b = 1;
	char slash = 0;
	const bool number = (bool)(in >> a);
	CAPTURE( text );
	CHECK( number );
	if (in >> slash >> b) CHECK( slash == '/' );
	return a / b;
}

} // namespace

#if defined(TAU_PACK_HAS_BA_BV) && defined(TAU_PACK_HAS_BA_QLT)
TEST_SUITE("data game: groups of compared streams") {

	TEST_CASE("many streams that no comparison ties"
		* doctest::skip(!ltlsynt_available())) {
		for (size_t n : { 2u, 5u, 16u }) {
			CAPTURE( n );
			// there is always a greater rational, and another value
			CHECK( realizable(registers(n, "qlt", " > "))
				== std::optional<bool>{ true } );
			CHECK( realizable(registers(n, "bv[8]", " != "))
				== std::optional<bool>{ true } );
			CHECK( realizable(registers(n, "sbf", " != "))
				== std::optional<bool>{ true } );
			// 255 has no greater value, and i0 may stay 1
			CHECK( realizable(registers(n, "bv[8]", " > "))
				== std::optional<bool>{ false } );
		}
	}

	TEST_CASE("many streams between the same constants"
		* doctest::skip(!ltlsynt_available())) {
		const auto inside = [](size_t n, const std::string& top) {
			return registers(n, "qlt", " > ") + " && (G ("
				+ all_of(n, [&](size_t k) {
					return out(k, "qlt") + " > {0}:qlt && "
						+ out(k, "qlt") + top; }) + "))";
		};
		// a value can go up for ever below 1; nothing lies above 0 and
		// below 0
		CHECK( realizable(inside(8, " < {1}:qlt"))
			== std::optional<bool>{ true } );
		CHECK( realizable(inside(8, " < {0}:qlt"))
			== std::optional<bool>{ false } );
	}

	TEST_CASE("a chain of comparisons through all streams"
		* doctest::skip(!ltlsynt_available())) {
		for (size_t n : { 2u, 4u, 7u }) {
			CAPTURE( n );
			CHECK( realizable(ladder(n)) == std::optional<bool>{ true } );
			// the lowest would have to reach what the highest is below
			CHECK( realizable(ladder(n) + " && (F ("
				+ out(1, "qlt") + " >= {10}:qlt))")
				== std::optional<bool>{ false } );
		}
	}

	// A comparison with the next input: no value is known to be below it.
	TEST_CASE("streams tied through an input"
		* doctest::skip(!ltlsynt_available())) {
		CHECK( realizable("G (o1[t]:qlt < i1[t]:qlt && i1[t]:qlt < o2[t]:qlt)")
			== std::optional<bool>{ true } );
		CHECK( realizable("G ([t > 0] -> (o1[t-1]:qlt < i1[t]:qlt"
			" || i1[t]:qlt > o2[t]:qlt && o2[t]:qlt > o1[t-1]:qlt))")
			== std::optional<bool>{ false } );
		CHECK( realizable("G ([t > 0] -> (o1[t-1]:qlt < i1[t]:qlt"
			" || i1[t]:qlt < o2[t]:qlt && o2[t]:qlt > o1[t-1]:qlt))")
			== std::optional<bool>{ true } );
	}

	// The outputs a strategy chooses obey the rules when read as numbers:
	// o1 and o2 lie around the input, o3 goes up below 1, o4 follows o1's
	// last value on the side the input says.
	TEST_CASE("the values of a run"
		* doctest::skip(!ltlsynt_available())) {
		tau_api::reset_definitions();
		const std::string spec = "(G (o1[t]:qlt < i1[t]:qlt"
			" && i1[t]:qlt < o2[t]:qlt))"
			" && (G ([t > 0] -> (o3[t]:qlt > o3[t-1]:qlt)))"
			" && (G (o3[t]:qlt < {1}:qlt))"
			" && (G ([t > 0] -> ((i1[t]:qlt > {0}:qlt"
				" -> o4[t]:qlt > o1[t-1]:qlt)"
				" && (i1[t]:qlt <= {0}:qlt -> o4[t]:qlt = o1[t-1]:qlt))))"
			" && (G F (o3[t]:qlt > {0}:qlt && o2[t]:qlt > o4[t]:qlt)).";
		// The last goal: o2 may lie as high as it has to.
		auto i = tau_api::get_interpreter(spec);
		REQUIRE( i.has_value() );
		double last1 = 0, last3 = 0;
		int step = 0;
		for (const std::string x : { "0", "3", "-2", "1/2", "1/2", "-7", "5" }) {
			CAPTURE( step );
			std::map<std::string, std::string> given;
			for (const auto& stream : i.value().inputs)
				given[get_var_name<node_t>(stream.first)] = x;
			auto r = tau_api::take_step(i.value(), given);
			REQUIRE( r.has_value() );
			std::map<std::string, double> o;
			for (const auto& [at, v] : r.value().outputs)
				o[at.name] = rational(v.text);
			const double in = rational(x);
			CHECK( o["o1"] < in );
			CHECK( in < o["o2"] );
			CHECK( o["o3"] < 1 );
			if (step) {
				CHECK( o["o3"] > last3 );
				if (in > 0) CHECK( o["o4"] > last1 );
				else {
					CHECK( o["o4"] >= last1 );
					CHECK( o["o4"] <= last1 );
				}
			}
			last1 = o["o1"], last3 = o["o3"];
			++step;
		}
	}
}
#endif
