// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#pragma once

#include <sstream>
#include <string>
#include <string_view>
#include <utility>

// Whether a node added to a copy of @p rep lands at the top level: no scope
// of @p rep is left open. A release build prints such a report too, with
// every later node nested under the scope.
inline bool no_open_scope(const report& rep) {
	report probe = rep;
	probe.info("probe");
	return probe.nodes().back().parent < 0;
}

// @p rep printed whole. A DBG build asserts on a report with an open scope,
// and an abort inside doctest's report of a failed check hangs the process,
// so such a report is named, not printed.
inline std::string api_report(const report& rep) {
	if (!no_open_scope(rep)) return "(a report with an open scope)";
	std::ostringstream os;
	rep.print(os);
	return os.str();
}

// Return the value itself, including when it owns a handle or a run.
template<typename T>
T api_value(result<T>&& r, std::string_view question) {
	REQUIRE_MESSAGE(r.has_value(), question << " " << api_report(r.report()));
	return std::move(r.value());
}

#define API_VALUE(...) api_value((__VA_ARGS__), #__VA_ARGS__)

inline tref api_term(const std::string& text, bool simplified = true) {
	return api_value(tau_api::get_term(text, simplified), text);
}

inline tref api_formula(const std::string& text, bool simplified = true) {
	return api_value(tau_api::get_formula(text, simplified), text);
}

inline tref api_definition(const std::string& text, bool simplified = true) {
	return api_value(tau_api::get_definition(text, simplified), text);
}

// Keep the call and the expected code in the failure, even for an overload
// that gives no printable value.
#define CHECK_REFUSED(call, expected) do { \
	const auto& reply = (call); \
	INFO(#call << " expected " << #expected << " " << api_report(reply.report())); \
	CHECK_FALSE(reply.has_value()); \
	CHECK(report_has_code(reply.report(), expected)); \
} while (false)

// Also clean up when a REQUIRE interrupts a case.
struct registry_guard {
	registry_guard() { tau_api::reset_definitions(); }
	~registry_guard() { tau_api::reset_definitions(); }
};

struct api_fixture : registry_guard {
        strings terms, formulas, function_defs, predicate_defs, stream_defs, specs;
        api_fixture() :
                terms(init_terms()),
                formulas(init_formulas()),
                function_defs(init_function_defs()),
                predicate_defs(init_predicate_defs()),
                stream_defs(init_stream_defs()),
                specs(init_specs())
        {}

        strings init_terms() {
            return {
                "x",
                "y & 1",
                "z * z",
                "x + y",
                "z * z",
                "x * y",
                "x / y",
                "x % y",
                "xyz",
            };
        }

        strings init_formulas() {
            return {
                "p = 0",
                "F && q = 1",
                "q(x, y) || T",
                "r[t](x, y, z) > x + 1",
                "x = 0 && z = 0 || y = 1",
                "x > y",
                "z < y",
            };
        }

        strings init_function_defs() {
            return {
                "i(x) := x + 1",
                "c(x, y) := xy",
                "f(x) := x + 1",
                "g(x) := x|x^x",
                "o[n](x, y, z) := g(y) | f(z) ^ o[n-1](x, y, z)",
            };
        }

        strings init_predicate_defs() {
            return {
                "P(x) := x > 0",
                "Q[t](x, y) := x = y",
                "R[t](x, y, z) := x > y && y > z",
            };
        }

        strings init_stream_defs() {
            return {
                "i := in file(\"file.txt\")",
                "o := out file(\"file.txt\")",
                "o0 := out console",
            };
        }

        strings init_specs() {
            return {
                "o[t] = i[t].",
                "o[t] = i[t] && o[t-1] = i[t-1].",
                "o[t] = o(i[t]) && o(0) || o(1).",
            };
        }
};
