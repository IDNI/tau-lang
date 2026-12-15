// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Standalone replay against either revision's public GA1 worker.
#include "ga1/worker.h"
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace idni::tau_lang;
using namespace ga1;

namespace {
struct sample {
	json load, step;
	worker held;
};

std::string hex_value(unsigned x, int width) {
	std::ostringstream s;
	s << std::setfill('0') << std::setw((width + 3) / 4) << std::hex << x;
	return s.str();
}

json request(const std::string& op, json fields) {
	fields.set("op", json::str(op));
	fields.set("cap", json::integer(100000));
	fields.set("schema", json::str(SCHEMA));
	json req = json::object();
	req.set("call", std::move(fields));
	return req;
}

void check(const json& reply, bool print) {
	const auto* outcome = reply.get("outcome");
	if (!outcome || !outcome->get("status") || outcome->get("status")->s != u"Completed") {
		std::cerr << ga1_wire::dump(reply) << '\n';
		std::exit(EXIT_FAILURE);
	}
	if (print) std::cout << ga1_wire::dump(reply) << '\n';
}

// Three issue #211 thresholds, plus a case with nine irregular-width tests.
sample make_sample(int width, int serial, bool print) {
	json inputs = json::object();
	inputs.set("i1", json::str("123456"));
	std::string test;
	for (int j = (width == 101 ? 8 : 2); j >= 0; --j) {
		const int threshold = width == 101 ? (j + 1) * 1000 :
			j == 2 ? 100000 : j == 1 ? 10000 : 1000;
		const auto name = "i" + std::to_string(18 + j);
		const auto type = ":bv[" + std::to_string(width) + "]";
		const unsigned key = 3 * serial + j + 1;
		inputs.set(name, json::str(hex_value(key + (serial % 3 == 1 && j == 1), width)));
		if (!test.empty()) test += " || ";
		test += "(i1[t]:bv[24] > { #x" + hex_value(threshold, 24)
			+ " }:bv[24] && !(" + name + "[t]" + type + " = { #x"
			+ hex_value(key, width) + " }" + type + "))";
	}
	json build = json::object();
	build.set("format", json::str("packed"));
	build.set("strategy", json::str("dag"));
	build.set("text", json::str("always ( ( " + test + " )\n"
		" ? (o5[t]:bv[24] = { #x000000 }:bv[24]) : (o5[t]:bv[24] = { #x000001 }:bv[24]) )."));
	const auto r = worker{}.request(request("get_interpreter", std::move(build)));
	check(r, print);
	const auto& plan = *r.get("plan");
	json load = json::object(), step = json::object();
	load.set("format", json::str("packed"));
	load.set("bind", *plan.get("digest"));
	load.set("bytes", *plan.get("saved"));
	step.set("inputs", std::move(inputs));
	step.set("state", *r.get("post"));
	step.set("eval", json::str(serial % 2 ? "eager" : "lazy"));
	sample row{request("load", std::move(load)), request("step", std::move(step)), {}};
	check(row.held.request(row.load), print);
	check(row.held.request(row.step), print);
	return row;
}
} // namespace

int main(int argc, char** argv) {
	const bool timed = argc == 2 && std::string_view(argv[1]) == "--time";
	if (!timed && argc != 1) return 2;
	for (int width : {16, 384, 101}) {
		std::vector<sample> cases;
		for (int i = 0; i < 64; ++i) cases.push_back(make_sample(width, i, !timed));
		if (!timed) continue;
		for (bool load : {true, false}) {
			using namespace std::chrono;
			uint64_t sum = 0;
			const auto start = steady_clock::now();
			for (int j = 0; j < 256; ++j) for (auto& row : cases) {
				auto r = load ? worker{}.request(row.load) : row.held.request(row.step);
				const auto* used = r.get("outcome")->get("used");
				if (!used || !used->i64()) return 1;
				sum += *used->i64();
			}
			const auto elapsed = duration_cast<nanoseconds>(steady_clock::now() - start);
			std::cout << width << ',' << (load ? "load" : "step") << ','
				<< elapsed.count() << ',' << sum << '\n';
		}
	}
}
