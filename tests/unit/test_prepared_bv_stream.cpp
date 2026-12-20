// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include <filesystem>
#include <fstream>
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

TEST_CASE("the generated fee controller keeps state until approval") {
	auto path = std::filesystem::path(__FILE__).parent_path().parent_path()
		.parent_path() / "examples/finite_controller/controller.tau";
	std::ifstream file(path);
	REQUIRE(file.is_open());
	std::string source{std::istreambuf_iterator<char>(file), {}};
	auto made = stream::make(source, {256, 2, 8, 111, 15});
	REQUIRE(made.has_value());
	auto& s = made.value();
	REQUIRE(host::step(s, {{{"i1", 0}, "500"}, {{"i2", 0}, "32768"}}).has_value());
	for (size_t t : {1u, 2u}) {
		auto r = host::step(s, {{{"i3", t}, "11"}, {{"i4", t}, "41"},
			{{"i5", t}, "100"}, {{"i6", t}, "32780"},
			{{"i7", t}, t == 1 ? "0" : "1"}, {{"i8", t}, "1"}}, false);
		REQUIRE(r.has_value());
		const auto& out = r.value();
		CHECK(out.size() == 15);
		CHECK(out.at({"o11", t}) == "3");
		CHECK(out.at({"o12", t}) == "503");
		CHECK(out.at({"o14", t}) == (t == 1 ? "0" : "1"));
		CHECK(out.at({"o1", t}) == (t == 1 ? "500" : "503"));
		CHECK(out.at({"o2", t}) == (t == 1 ? "32768" : "32780"));
	}
}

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

// Three two-bit keys in two rows, padded with the largest key.
std::string rank_program() {
	std::vector<std::string> eq;
	auto out = [](size_t i) { return "o" + std::to_string(i) + "[t]:bv[8]"; };
	auto op = [&](std::string a, char sign, std::string b) {
		auto name = out(5 + eq.size());
		eq.push_back("(" + name + " = (" + a + " " + sign + " " + b + "))");
		return name;
	};
	std::string x = "i2[t]:bv[8]", y = "i3[t]:bv[8]", z = "i4[t]:bv[8]";
	auto lo = op(x, '+', op(y, '*', "{ #x10 }:bv[8]"));
	auto hi = op(z, '+', "{ #x30 }:bv[8]");
	std::vector<std::string> ranks;
	for (auto key : {x, y, z}) {
		auto spread = op(op(key, '+', "{ #x03 }:bv[8]"), '*', "{ #x11 }:bv[8]");
		auto a = op(op(spread, '-', lo), '&', "{ #x44 }:bv[8]");
		auto b = op(op(spread, '-', hi), '&', "{ #x44 }:bv[8]");
		auto total = op(a, '+', b);
		ranks.push_back(op(op(total, '%', "{ #x0F }:bv[8]"), '/', "{ #x04 }:bv[8]"));
	}
	eq.push_back("(o1[t]:bv[8] = i5[t]:bv[8])");
	for (size_t i = 0; i < ranks.size(); ++i) {
		auto lhs = "(" + out(i + 2) + " = ";
		eq.push_back("((o1[t-1]:bv[8] = { 1 }:bv[8]) ? " + lhs + ranks[i]
			+ ") : " + lhs + "{ 0 }:bv[8]))");
	}
	while (eq.size() > 1) {
		std::vector<std::string> next;
		for (size_t i = 0; i < eq.size(); i += 2)
			next.push_back(i + 1 == eq.size() ? eq[i] : "(" + eq[i] + " && " + eq[i + 1] + ")");
		eq = std::move(next);
	}
	return "(o1[0]:bv[8] = i1[0]:bv[8]) && (always " + eq.front() + ").";
}

TEST_CASE("ranking checks the entire block and falls back on escaped keys") {
	host::reset();
	using namespace idni::tau_lang::prepared_bv_detail;
	constexpr stream::layout projected{8, 1, 5, 34, 4}, full{8, 1, 5, 34, 34};
	auto source = rank_program();
	auto parsed = host::get_spec_as_written(source);
	parsed.print_pending();
	REQUIRE(parsed.has_value());
	program p{projected, {}, {}};
	REQUIRE(reader(source, p).read());
	REQUIRE(find_rank_block(p).has_value());
	p.shape = full;
	CHECK_FALSE(find_rank_block(p).has_value());
	auto bad = source;
	bad.replace(bad.find("#x44"), 4, "#x45");
	program other{projected, {}, {}};
	REQUIRE(reader(bad, other).read());
	CHECK_FALSE(find_rank_block(other).has_value());

	auto a = stream::make(source, projected);
	auto b = stream::make(source, full);
	REQUIRE(a.has_value());
	REQUIRE(b.has_value());
	for (auto s : {&a.value(), &b.value()})
		REQUIRE(host::step(*s, {{{"i1", 0}, "1"}}).has_value());
	bool active = true;
	for (size_t t = 1; t <= 125; ++t) {
		size_t keys[] = {(t - 1) % 5, (t - 1) / 5 % 5, (t - 1) / 25};
		frame in{{{"i5", t}, std::to_string(t % 7 != 0)}};
		for (size_t i = 0; i < 3; ++i)
			in[{"i" + std::to_string(i + 2), t}] = std::to_string(keys[i]);
		auto x = host::step(a.value(), in);
		auto y = host::step(b.value(), in);
		REQUIRE(x.has_value());
		REQUIRE(y.has_value());
		for (const auto& [key, value] : x.value()) CHECK(y.value().at(key) == value);
		if (std::ranges::max(keys) < 4) for (size_t i = 0; i < 3; ++i) {
			size_t rank = 0;
			for (auto k : keys) rank += active && k < keys[i];
			CHECK(x.value().at({"o" + std::to_string(i + 2), t}) == std::to_string(rank));
		}
		active = t % 7 != 0;
	}
}

} // namespace
