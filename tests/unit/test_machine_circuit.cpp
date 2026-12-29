// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The circuit of a machine (src/machine_circuit.h), played beside the machine:
// at each step the outputs of the circuit have to meet, with the inputs, the
// first edge of the state that some outputs can meet, and lead where it leads.

#include "test_init.h"

#include <array>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "machine_circuit.h"

using namespace idni::tau_lang;

namespace {

// A circuit in ASCII AIGER, played step by step.
struct player {
	size_t inputs = 0, latches = 0, outputs = 0, ands = 0;
	std::vector<bool> value;
	std::vector<std::pair<size_t, size_t>> latch;
	std::vector<size_t> out;
	std::vector<std::array<size_t, 3>> gate;

	explicit player(const std::string& text) {
		std::istringstream in(text);
		std::string tag;
		size_t vars = 0;
		in >> tag >> vars >> inputs >> latches >> outputs >> ands;
		REQUIRE(tag == "aag");
		REQUIRE(vars == inputs + latches + ands);
		value.assign(vars + 1, false);
		for (size_t i = 0, x = 0; i < inputs; ++i) {
			in >> x;
			REQUIRE(x == 2 * (i + 1));
		}
		latch.resize(latches);
		for (auto& [l, n] : latch) in >> l >> n;
		out.resize(outputs);
		for (auto& o : out) in >> o;
		gate.resize(ands);
		for (auto& g : gate) {
			in >> g[0] >> g[1] >> g[2];
			// a gate reads what is defined before it
			REQUIRE(g[0] > g[1]);
			REQUIRE(g[1] >= g[2]);
		}
		REQUIRE(in);
	}
	bool at(size_t lit) const {
		return value[lit / 2] != ((lit & 1) != 0); }
	std::vector<bool> step(const std::vector<bool>& given) {
		for (size_t i = 0; i < inputs; ++i) value[i + 1] = given[i];
		for (const auto& [g, x, y] : gate) value[g / 2] = at(x) && at(y);
		std::vector<bool> outs, next;
		for (size_t o : out) outs.push_back(at(o));
		for (const auto& l : latch) next.push_back(at(l.second));
		for (size_t j = 0; j < latches; ++j) value[latch[j].first / 2] = next[j];
		return outs;
	}
};

std::string label(std::mt19937& rng, size_t props, int depth) {
	auto pick = [&](size_t n) { return rng() % n; };
	if (depth == 0 || pick(4) == 0) return (pick(2) ? "" : "!")
		+ std::to_string(pick(props));
	return "(" + label(rng, props, depth - 1) + (pick(2) ? "|" : "&")
		+ label(rng, props, depth - 1) + ")";
}

bit_machine random_machine(std::mt19937& rng) {
	bit_machine m;
	const size_t I = rng() % 3, O = 1 + rng() % 3, Q = 1 + rng() % 5;
	for (size_t i = 0; i < I; ++i) m.inputs.push_back("i" + std::to_string(i));
	for (size_t o = 0; o < O; ++o) m.outputs.push_back("o" + std::to_string(o));
	for (size_t x = 0; x < I + O; ++x) for (size_t k = 0; k < 3; ++k) {
		if (k == 0 || rng() % 3 == 0) m.bits.push_back({ x, k });
		if (k && rng() % 2) m.before[{ x, k }] = rng() % 2;
	}
	// half of the propositions are bits, the others formulas over bits
	for (size_t p = 0; p < m.bits.size(); ++p)
		m.propositions.push_back(*hoa_label::read(rng() % 2
			? std::to_string(p) : label(rng, m.bits.size(), 2)));
	m.initial = rng() % Q;
	m.states.resize(Q);
	for (auto& edges : m.states) {
		for (size_t e = rng() % 4; e--; ) {
			auto l = hoa_label::read(label(rng, m.propositions.size(), 3));
			REQUIRE(l.has_value());
			edges.push_back({ std::move(*l), rng() % Q });
		}
		if (rng() % 4) edges.push_back({ *hoa_label::read("t"), rng() % Q });
	}
	return m;
}

} // namespace

TEST_SUITE("the circuit of a machine") {

	TEST_CASE("plays the first edge that some outputs meet") {
		std::mt19937 rng(7);
		size_t made = 0, refused = 0;
		for (int round = 0; round < 3000; ++round) {
			const bit_machine m = random_machine(rng);
			const size_t I = m.inputs.size(), O = m.outputs.size();
			const auto text = machine_circuit(m);
			std::vector<std::vector<bool>> past; // the newest last
			auto bit_at = [&](bit_machine::bit x,
				const std::vector<bool>& now) -> bool
			{
				if (x.back == 0) return now[x.stream];
				if (x.back <= past.size())
					return past[past.size() - x.back][x.stream];
				const auto it = m.before.find(
					{ x.stream, x.back - past.size() });
				return it != m.before.end() && it->second;
			};
			auto holds = [&](const hoa_label::expr& l,
				const std::vector<bool>& now)
			{
				return hoa_label::eval(l, [&](size_t p) {
					return hoa_label::eval(m.propositions[p], [&](size_t x) {
						return bit_at(m.bits[x], now); });
				});
			};
			// the first edge that some outputs meet, -1 when there is none
			auto first_edge = [&](size_t q, std::vector<bool> now) {
				const auto& edges = m.states[q];
				for (size_t e = 0; e < edges.size(); ++e)
					for (size_t v = 0; v < size_t{ 1 } << O; ++v) {
						for (size_t o = 0; o < O; ++o)
							now[I + o] = (v >> o) & 1;
						if (holds(edges[e].label, now)) return int(e);
					}
				return -1;
			};
			if (!text) { ++refused; continue; }
			++made;
			player c(*text);
			REQUIRE(c.inputs == I);
			REQUIRE(c.outputs == O);
			size_t q = m.initial;
			for (int t = 0; t < 30; ++t) {
				std::vector<bool> now;
				for (size_t i = 0; i < I; ++i) now.push_back(rng() % 2);
				const auto outs = c.step(now);
				now.insert(now.end(), outs.begin(), outs.end());
				const int e = first_edge(q, now);
				REQUIRE(e >= 0);
				REQUIRE(holds(m.states[q][size_t(e)].label, now));
				q = m.states[q][size_t(e)].dst;
				past.push_back(now);
			}
		}
		CHECK(made > 1000);
		CHECK(refused > 100);
	}

	TEST_CASE("an output left free is 0") {
		bit_machine m;
		m.inputs = { "i1" };
		m.outputs = { "o1", "o2" };
		m.bits = { { 1, 0 }, { 2, 0 } };
		m.propositions = { *hoa_label::read("0"), *hoa_label::read("1") };
		m.states = { { { *hoa_label::read("0 | 1"), 0 } } };
		const auto text = machine_circuit(m);
		REQUIRE(text.has_value());
		// the first output is 0, so the second one has to be 1
		CHECK(*text == "aag 1 1 0 2 0\n2\n0\n1\ni0 i1\no0 o1\no1 o2\n");
	}

	TEST_CASE("interleaved histories keep their latch order and initial bits") {
		bit_machine m;
		m.inputs = { "i" };
		m.outputs = { "x", "y" };
		m.bits = { { 0, 1 }, { 1, 1 }, { 0, 3 }, { 0, 2 }, { 1, 0 }, { 2, 0 } };
		m.before = { { { 0, 1 }, true }, { { 1, 1 }, true }, { { 0, 3 }, true } };
		for (const char* bit : { "2", "4", "1", "5" })
			m.propositions.push_back(*hoa_label::read(bit));
		// x copies i three steps back, y copies x one step back.
		m.states = { {
			{ *hoa_label::read("0 & 1 & (2 & 3 | !2 & !3)"), 0 },
			{ *hoa_label::read("!1 & (2 & 3 | !2 & !3)"), 0 }
		} };
		const auto text = machine_circuit(m);
		REQUIRE(text.has_value());
		// i[-1], x[-1], i[-2], i[-3] have literals 5, 7, 8, 11.
		// The three complemented latches take the complement on write too.
		CHECK(*text == "aag 5 1 4 2 0\n2\n4 3\n6 10\n8 5\n10 9\n"
			"11\n7\ni0 i\no0 x\no1 y\n");
	}
}
