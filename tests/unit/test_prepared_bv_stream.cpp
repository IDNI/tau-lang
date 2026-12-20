// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"
#include "prepared_bv_stream.h"

namespace {

using host = api<node_t>;
using stream = prepared_bv_stream<node_t>;
using frame = std::map<stream_at, std::string>;

const std::string seed = "(o1[0]:bv[4] = i1[0]:bv[4]) && (always ";
const std::string recurrence = seed + "(o1[t]:bv[4] = (o1[t-1]:bv[4] + i2[t]:bv[4]))).";
constexpr stream::layout shape{4, 1, 2, 1, 1};

TEST_CASE("prepared inputs and clock survive a rejected frame") {
	auto made = stream::make(recurrence, shape);
	REQUIRE(made.has_value());
	auto& s = made.value();
	REQUIRE(host::step(s, {{{"i1", 0}, "15"}}).has_value());
	for (auto v : {"", "-1", "01", "16", "0x10", " 2"})
		CHECK_FALSE(host::step(s, {{{"i2", 1}, v}}).has_value());
	CHECK_FALSE(host::step(s, {{{"i1", 1}, "1"}}).has_value());
	CHECK_FALSE(host::step(s, {{{"i2", 2}, "1"}}).has_value());
	CHECK_FALSE(host::step(s, {}).has_value());
	auto q = host::get_inputs_for_step(s);
	REQUIRE(q.has_value());
	CHECK(q.value() == std::vector<stream_at>{{"i2", 1}});
	auto r = host::step(s, {{{"i2", 1}, "1"}}, false);
	REQUIRE(r.has_value());
	CHECK(r.value() == frame{{{"o1", 1}, "0"}});
	REQUIRE(s.reset().has_value());
	REQUIRE(host::step(s, {{{"i1", 0}, "4"}}).has_value());
	auto again = host::step(s, {{{"i2", 1}, "1"}});
	REQUIRE(again.has_value());
	CHECK(again.value() == frame{{{"o1", 1}, "5"}});
}

TEST_CASE("global reset invalidates both prompts and execution") {
	auto made = stream::make(recurrence, shape);
	REQUIRE(made.has_value());
	host::reset();
	CHECK_FALSE(host::get_inputs_for_step(made.value()).has_value());
	CHECK_FALSE(host::step(made.value(), {{{"i1", 0}, "2"}}).has_value());
	CHECK_FALSE(made.value().reset().has_value());
}

TEST_CASE("only complete acyclic typed programs can be prepared") {
	for (auto bad : {"o1[t]:bv[4]", "o2[t]:bv[4]", "o1[t-2]:bv[4]", "o1[t-1]:bv[8]",
		"o01[t-1]:bv[4]", "{ #x10 }:bv[4]", "i1[t]:bv[4]"})
		CHECK_FALSE(stream::make(seed + "(o1[t]:bv[4] = (" + bad
			+ " + i2[t]:bv[4]))).", shape).has_value());
	CHECK_FALSE(stream::make(recurrence + recurrence, shape).has_value());
	CHECK_FALSE(stream::make(recurrence, {4, 1, 2, 1, 0}).has_value());
	CHECK_FALSE(stream::make(recurrence, {4, 1, 2, 2, 1}).has_value());
	auto branch = seed + "((o1[t-1]:bv[4] < i2[t]:bv[4]) ? "
		"(o1[t]:bv[4] = { 0 }:bv[4]) : (o2[t]:bv[4] = { 1 }:bv[4]))).";
	CHECK_FALSE(stream::make(branch, shape).has_value());
}

TEST_CASE("all pairs of four-bit operands, including zero divisors") {
	for (char op : std::string("+-*/%&|")) {
		auto spec = seed + "(o1[t]:bv[4] = (o1[t-1]:bv[4] " + op + " i2[t]:bv[4]))).";
		REQUIRE(host::get_spec_as_written(spec).has_value());
		auto made = stream::make(spec, shape);
		REQUIRE(made.has_value());
		auto& s = made.value();
		for (unsigned a = 0; a < 16; ++a) for (unsigned b = 0; b < 16; ++b) {
			REQUIRE(s.reset().has_value());
			REQUIRE(host::step(s, {{{"i1", 0}, std::to_string(a)}}).has_value());
			auto answer = host::step(s, {{{"i2", 1}, std::to_string(b)}});
			REQUIRE(answer.has_value());
			unsigned v = 0;
			switch (op) {
			case '+': v = a + b; break;
			case '-': v = a - b; break;
			case '*': v = a * b; break;
			case '/': v = b ? a / b : 15; break;
			case '%': v = b ? a % b : a; break;
			case '&': v = a & b; break;
			case '|': v = a | b; break;
			}
			CHECK(answer.value() == frame{{{"o1", 1}, std::to_string(v & 15)}});
		}
	}
}

TEST_CASE("prepared and ordinary addition request and return identical frames") {
	host::reset();
	auto old = host::get_interpreter(recurrence);
	auto made = stream::make(recurrence, shape);
	REQUIRE(old.has_value());
	REQUIRE(made.has_value());
	for (size_t t = 0; t < 64; ++t) {
		auto a = host::get_inputs_for_step(old.value());
		auto b = host::get_inputs_for_step(made.value());
		REQUIRE(a.has_value());
		REQUIRE(b.has_value());
		REQUIRE(a.value() == b.value());
		REQUIRE(a.value().size() == 1);
		frame in{{a.value().front(), std::to_string((t * 11 + 8) % 16)}};
		auto x = host::step(old.value(), in, false);
		auto y = host::step(made.value(), in, false);
		REQUIRE(x.has_value());
		REQUIRE(y.has_value());
		CHECK(x.value() == y.value());
	}
}

} // namespace
