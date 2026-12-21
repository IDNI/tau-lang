// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Build this same consumer against both revisions. Each load gets a fresh table.
#include "ga1/plan.h"
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace idni::tau_lang;
using namespace ga1;

namespace {
struct account {
	std::string saved, format, digest;
	json load, state, step;
};

std::string hex_value(int x, int width) {
	std::ostringstream s;
	s << std::setfill('0') << std::setw((width + 3) / 4) << std::hex << x;
	return s.str();
}

json call(const char* op) {
	json j = json::object();
	j.set("schema", json::str(SCHEMA));
	j.set("op", json::str(op));
	j.set("cap", json::integer(LOAD_CAP));
	return j;
}

account prepare(int n, int width, const std::string& format) {
	auto build = call("get_interpreter");
	build.set("format", json::str(format));
	build.set("strategy", json::str("dag"));
	json inputs = json::object();
	inputs.set("i1", json::str(hex_value(n % 2 ? 50000 : 150000, 24)));
	std::string test;
	for (int j = 2; j >= 0; --j) {
		const int amount = (j == 2 ? 100000 : j ? 10000 : 1000) + n;
		const auto name = "i" + std::to_string(18 + j);
		const auto type = ":bv[" + std::to_string(width) + "]";
		const int key = (3 * n + j) % 250 + 1;
		inputs.set(name, json::str(hex_value(key + (n % 3 == j && n % 5 != 0), width)));
		if (!test.empty()) test += " || ";
		test += "(i1[t]:bv[24] > { #x" + hex_value(amount, 24)
			+ " }:bv[24] && !(" + name + "[t]" + type + " = { #x"
			+ hex_value(key, width) + " }" + type + "))";
	}
	build.set("text", json::str("always ( ( " + test + " ) ? (o5[t]:bv[24] = {0}:bv[24])"
		" : (o5[t]:bv[24] = {1}:bv[24]) )."));
	auto p = transition(build, {}).prepared;
	if (!p) std::exit(1);
	auto load = call("load"), step = call("step");
	std::string hex;
	for (unsigned char c : p->saved) {
		hex += "0123456789abcdef"[c >> 4];
		hex += "0123456789abcdef"[c & 15];
	}
	load.set("format", json::str(format));
	load.set("bytes", json::str(hex));
	load.set("bind", json::str(p->digest));
	step.set("inputs", std::move(inputs));
	step.set("eval", json::str(n % 2 ? "lazy" : "eager"));
	return {p->saved, format, p->digest, std::move(load), plan_state(p->digest, 3, n), std::move(step)};
}

int64_t used(const json& outcome) {
	auto u = outcome.get("used");
	if (!u || !u->i64() || !outcome.get("status") || outcome.get("status")->s != u"Completed")
		std::exit(1);
	return *u->i64();
}

int64_t replay(const account& a, bool raw, bool step, bool print) {
	plan_table table;
	json out;
	if (raw) out = table.restore(a.saved, a.format, a.digest);
	else {
		auto r = transition(a.load, {});
		table.keep(r.prepared);
		out = std::move(r.outcome);
	}
	auto work = used(out);
	if (table.by_digest.size() != 1) std::exit(1);
	if (print) {
		if (table.by_digest.begin()->second->saved != a.saved) std::exit(1);
		std::cout << ga1_wire::dump(out) << '\n';
	}
	if (step) {
		auto r = transition(a.step, table.attach(&a.state));
		work += used(r.outcome);
		if (!r.post || !r.step) std::exit(1);
		if (print) std::cout << ga1_wire::dump(r.outcome) << '\n' << ga1_wire::dump(*r.post) << '\n';
	}
	return work;
}
} // namespace

int main(int argc, char** argv) {
	using namespace std::chrono;
	const bool timed = argc == 2 && std::string_view(argv[1]) == "--time";
	if (!timed && argc != 1) return 2;
	for (auto format : {"packed", "varint"}) for (int width : {8, 16, 384}) {
		std::vector<account> rows;
		for (int n = 0; n < 1024; ++n) rows.push_back(prepare(n, width, format));
		for (bool raw : {false, true}) for (bool step : {false, true}) {
			int64_t work = 0;
			const int passes = timed ? 8 : 1;
			auto start = steady_clock::now();
			for (int i = 0; i < passes; ++i)
				for (auto& a : rows) work += replay(a, raw, step, !timed);
			auto ns = duration_cast<nanoseconds>(steady_clock::now() - start).count();
			if (timed) std::cout << width << ',' << format << (raw ? "-restore" : "-prebuilt")
				<< (step ? "-step" : "") << ',' << ns / (passes * rows.size()) << ',' << work << '\n';
		}
	}
}
