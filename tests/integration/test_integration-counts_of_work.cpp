// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The counts that bound a quick attempt before a slower exact way is taken
// (how many cases, how many nodes of a diagram, how many clauses are
// compared) may cost time or make a text longer. Two things must hold:
//
//  1. No count changes T, F, unsat or a refusal. Every question below has an
//     answer that is worked out here, by hand or by a small enumeration over
//     all values, never taken from Tau. Each is asked with every count as it
//     is and then with one count after the other at 0, at 1 and very large.
//     An answer that is not reached because of a count is a fault, and the
//     report names the count and the text.
//  2. The same text gives the same program, whatever was asked before it in
//     the same process and whatever the caches hold.
//
// Not written again here: test_integration-fixpoint_route.cpp asks one deep
// specification for its run, then other questions, then the same run again
// ("the same program each time"), and test_integration-program_set.cpp reads
// the compiled formulas of program-set expressions. This file asks the
// answers of closed questions under every count, and the program of
// specifications with several right values under every state.
//
// Counts left out, as no question here can tell them apart or as they change
// what is printed and not what is true:
//  - time_limit_sec, solver_turns, bv_solve_timeout, the time and memory
//    limits: the limits of the user, the only ones that may end a question;
//  - log_max_nodes, qlt_const_output_max: how much of a text is shown;
//  - the counts of the hsb, qlt and nlang algebras: no text below uses them;
//  - bv_max_width, default_bv_size: the widest type, which is a meaning;
//  - the constants of the code (bv_quick_*, data_game_*), which cannot be set,
//    and the retired options that nothing reads.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "api.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace idni::tau_lang;

namespace {

// --- the counts --------------------------------------------------------------

struct knob { const char* name; size_t* where; };

std::vector<knob> knobs() {
	return {
		{ "anti_prenexing::subsume_max", &anti_prenexing::subsume_max },
		{ "anti_prenexing::qbf_node_max", &anti_prenexing::qbf_node_max },
		{ "anti_prenexing::qbf_open_node_max",
			&anti_prenexing::qbf_open_node_max },
		{ "anti_prenexing::case_max", &anti_prenexing::case_max },
		{ "anti_prenexing::accept_growth", &anti_prenexing::accept_growth },
		{ "anti_prenexing::accept_floor", &anti_prenexing::accept_floor },
		{ "anti_prenexing::propagate_growth",
			&anti_prenexing::propagate_growth },
		{ "anti_prenexing::pin_width_max", &anti_prenexing::pin_width_max },
		{ "anti_prenexing::expand_case_max",
			&anti_prenexing::expand_case_max },
		{ "anti_prenexing::absorb_occ_max", &anti_prenexing::absorb_occ_max },
		{ "anti_prenexing::split_world_max",
			&anti_prenexing::split_world_max },
		{ "anti_prenexing::guard_size_max", &anti_prenexing::guard_size_max },
#ifdef TAU_PACK_HAS_BA_BV
		{ "bv_bitblast_max_nodes", &bv_bitblast_max_nodes },
		{ "bv_bitblast_qf_max_nodes", &bv_bitblast_qf_max_nodes },
		{ "bv_bitblast_retry_max_nodes", &bv_bitblast_retry_max_nodes },
		{ "bv_bitblast_max_width", &bv_bitblast_max_width },
#endif
		{ "ba_decision_pins", &ba_decision_pins },
		{ "cache_bound", &cache_bound },
		{ "program_set_max_disjuncts_param",
			&program_set_max_disjuncts_param },
		{ "ltl_route_verdict_work", &ltl_route_verdict_work },
		{ "ltl_game_alone_checks", &ltl_game_alone_checks },
		{ "data_game_test_max_nodes", &data_game_test_max_nodes },
	};
}

// One count at one value for the scope; the count is put back, and the caches
// emptied, also when a check fails and the scope is left by an exception.
struct count_at {
	size_t* where;
	size_t saved;
	count_at(size_t* w, size_t v) : where(w), saved(*w) {
		*where = v;
		tau::clear_caches();
	}
	~count_at() {
		*where = saved;
		tau::clear_caches();
	}
	count_at(const count_at&) = delete;
	count_at& operator=(const count_at&) = delete;
};

std::vector<size_t> count_values() {
	std::vector<size_t> v;
	for (const auto& k : knobs()) v.push_back(*k.where);
	return v;
}

// Big enough to end no quick attempt, small enough that a product of it and a
// size does not wrap around.
constexpr size_t very_large = size_t(1) << 30;

// --- the questions -----------------------------------------------------------

using values = std::vector<uint64_t>;
using body_fn = std::function<bool(const values&)>;

// What a question is and what is right of it. A refused question has no
// answer; the same refusal must come each time.
struct question {
	std::string what, text;
	bool refused = false;
	bool answer = false;
};

std::string number(unsigned w, uint64_t v) {
	return "{ " + std::to_string(v) + " }:bv[" + std::to_string(w) + "]";
}

std::string var(const char* name, unsigned w) {
	return std::string(name) + ":bv[" + std::to_string(w) + "]";
}

std::string joined(const std::vector<std::string>& parts, const char* by) {
	std::string s;
	for (size_t i = 0; i < parts.size(); ++i) s += (i ? by : "") + parts[i];
	return s;
}

// The meaning of the prefix @p q ('A' is all, 'E' is ex) over the values of w
// bits, one value for each letter, by trying all of them.
bool holds_under(const std::string& q, unsigned w, values& v,
	const body_fn& body)
{
	if (v.size() == q.size()) return body(v);
	const bool all_of_them = q[v.size()] == 'A';
	for (uint64_t a = 0; a < (uint64_t(1) << w); ++a) {
		v.push_back(a);
		const bool r = holds_under(q, w, v, body);
		v.pop_back();
		if (all_of_them && !r) return false;
		if (!all_of_them && r) return true;
	}
	return all_of_them;
}

// A closed question over w bits in x, y and z, with the quantifiers of @p q
// in that order, and its answer by enumeration.
question over_bits(const std::string& what, const std::string& q, unsigned w,
	const std::string& body, const body_fn& f)
{
	static const char* names[] = { "x", "y", "z" };
	std::string text;
	for (size_t i = 0; i < q.size(); ++i)
		text += std::string(q[i] == 'A' ? "all " : "ex ")
			+ var(names[i], w) + " ";
	question r;
	values v;
	r.what = what + " over bv[" + std::to_string(w) + "]";
	r.text = text + "(" + body + ")";
	r.answer = holds_under(q, w, v, f);
	return r;
}

question by_hand(const std::string& what, const std::string& text,
	bool answer)
{
	question r;
	r.what = what;
	r.text = text;
	r.answer = answer;
	return r;
}

question refused_text(const std::string& what, const std::string& text) {
	question r = by_hand(what, text, false);
	r.refused = true;
	return r;
}

std::vector<question> questions() {
	std::vector<question> qs;

	// several inequations beside one equation: the count of cases and the removal of subsumed negatives depend on them
	for (unsigned last : { 14u, 15u }) {
		std::vector<std::string> parts;
		for (unsigned i = 1; i <= last; ++i)
			parts.push_back(var("x", 4) + " != " + number(4, i));
		parts.push_back(var("x", 4) + " + " + number(4, 1) + " = " + number(4, 0));
		qs.push_back(over_bits("x is none of 1.." + std::to_string(last)
			+ " and x + 1 = 0", "E", 4, joined(parts, " && "),
			[last](const values& v) {
				if (v[0] >= 1 && v[0] <= last) return false;
				return ((v[0] + 1) & 15) == 0;
			}));
	}
	qs.push_back(over_bits("x != y, both nonzero, x + y = 7", "EE", 3,
		var("x", 3) + " != " + var("y", 3) + " && " + var("x", 3) + " != "
		+ number(3, 0) + " && " + var("y", 3) + " != " + number(3, 0) + " && "
		+ var("x", 3) + " + " + var("y", 3) + " = " + number(3, 7),
		[](const values& v) {
			return v[0] != v[1] && v[0] != 0 && v[1] != 0
				&& ((v[0] + v[1]) & 7) == 7;
		}));
	qs.push_back(over_bits("x != y, x + y = 7, x * y = 1", "EE", 3,
		var("x", 3) + " != " + var("y", 3) + " && " + var("x", 3) + " + "
		+ var("y", 3) + " = " + number(3, 7) + " && " + var("x", 3) + " * "
		+ var("y", 3) + " = " + number(3, 1),
		[](const values& v) {
			return v[0] != v[1] && ((v[0] + v[1]) & 7) == 7
				&& ((v[0] * v[1]) & 7) == 1;
		}));

	// a disjunction of more than sixteen branches, each fixing a variable
	for (unsigned branches : { 17u, 20u }) {
		for (unsigned c : { 21u, 2u }) {
			std::vector<std::string> parts;
			for (unsigned i = 0; i < branches; ++i)
				parts.push_back("(" + var("x", 8) + " = " + number(8, i)
					+ " && " + var("y", 8) + " = " + number(8, 3 * i + 1) + ")");
			qs.push_back(over_bits(std::to_string(branches)
				+ " branches fixing x and y, x + y = " + std::to_string(c),
				"EE", 8, "(" + joined(parts, " || ") + ") && "
				+ var("x", 8) + " + " + var("y", 8) + " = " + number(8, c),
				[branches, c](const values& v) {
					for (unsigned i = 0; i < branches; ++i)
						if (v[0] == i && v[1] == 3 * i + 1)
							return ((v[0] + v[1]) & 255) == c;
					return false;
				}));
		}
	}
	for (unsigned c : { 9u, 2u }) {
		std::vector<std::string> parts;
		for (unsigned i = 0; i < 19; ++i)
			parts.push_back(var("x", 8) + " = " + number(8, i));
		qs.push_back(over_bits("x among 19 values has no square " + std::to_string(c),
			"A", 8, "(" + joined(parts, " || ") + ") -> " + var("x", 8)
			+ " * " + var("x", 8) + " != " + number(8, c),
			[c](const values& v) {
				return v[0] >= 19 || ((v[0] * v[0]) & 255) != c;
			}));
	}

	// products and sums over bv[2] to bv[8]
	for (unsigned w : { 2u, 3u, 5u, 8u }) {
		const uint64_t m = (uint64_t(1) << w) - 1;
		const uint64_t a = 3 & m, b = 5 & m;
		const std::string x = var("x", w), y = var("y", w);
		qs.push_back(over_bits("x * y and x + y of two values", "EE", w,
			x + " * " + y + " = " + number(w, (a * b) & m) + " && " + x
			+ " + " + y + " = " + number(w, (a + b) & m),
			[m, a, b](const values& v) {
				return ((v[0] * v[1]) & m) == ((a * b) & m)
					&& ((v[0] + v[1]) & m) == ((a + b) & m);
			}));
		qs.push_back(over_bits("every x has a y with x * y = 1", "AE", w,
			x + " * " + y + " = " + number(w, 1),
			[m](const values& v) { return ((v[0] * v[1]) & m) == 1; }));
		qs.push_back(over_bits("some x leaves y alone in x + y", "EA", w,
			x + " + " + y + " = " + y,
			[m](const values& v) { return ((v[0] + v[1]) & m) == v[1]; }));
	}
	qs.push_back(over_bits("x * y = 1 and x + y = 0", "EE", 8,
		var("x", 8) + " * " + var("y", 8) + " = " + number(8, 1) + " && "
		+ var("x", 8) + " + " + var("y", 8) + " = " + number(8, 0),
		[](const values& v) {
			return ((v[0] * v[1]) & 255) == 1 && ((v[0] + v[1]) & 255) == 0;
		}));

	// quantifiers nested two and three deep
	{
		const std::string x = var("x", 4), y = var("y", 4), z = var("z", 4);
		qs.push_back(over_bits("all ex all: z * y = z * x", "AEA", 4,
			z + " * " + y + " = " + z + " * " + x,
			[](const values& v) {
				return ((v[2] * v[1]) & 15) == ((v[2] * v[0]) & 15);
			}));
		qs.push_back(over_bits("all ex all: x + y = z", "AEA", 4,
			x + " + " + y + " = " + z,
			[](const values& v) { return ((v[0] + v[1]) & 15) == v[2]; }));
		qs.push_back(over_bits("ex all ex: x * z = y + 1", "EAE", 4,
			x + " * " + z + " = " + y + " + " + number(4, 1),
			[](const values& v) {
				return ((v[0] * v[2]) & 15) == ((v[1] + 1) & 15);
			}));
		qs.push_back(over_bits("ex all ex: x * z = y, z != 0", "EAE", 4,
			x + " * " + z + " = " + y + " && " + z + " != " + number(4, 0),
			[](const values& v) {
				return ((v[0] * v[2]) & 15) == v[1] && v[2] != 0;
			}));
		qs.push_back(over_bits("all all ex: x + z = y", "AAE", 3,
			var("x", 3) + " + " + var("z", 3) + " = " + var("y", 3),
			[](const values& v) { return ((v[0] + v[2]) & 7) == v[1]; }));
		qs.push_back(over_bits("ex ex all: x * z = y * z", "EEA", 3,
			var("x", 3) + " * " + var("z", 3) + " = " + var("y", 3) + " * "
			+ var("z", 3),
			[](const values& v) {
				return ((v[0] * v[2]) & 7) == ((v[1] * v[2]) & 7);
			}));
		qs.push_back(over_bits("all ex: x + y = 0", "AE", 5,
			var("x", 5) + " + " + var("y", 5) + " = " + number(5, 0),
			[](const values& v) { return ((v[0] + v[1]) & 31) == 0; }));
		qs.push_back(over_bits("all ex: x * y = 16", "AE", 5,
			var("x", 5) + " * " + var("y", 5) + " = " + number(5, 16),
			[](const values& v) { return ((v[0] * v[1]) & 31) == 16; }));
	}

	// two types beside each other: the part over bits by enumeration, the
	// part over sbf by hand (it holds two nonzero parts with nothing in
	// common; and no part is nonzero, equal to another and without common
	// part with it)
	for (uint64_t square : { 9u, 3u }) {
		bool some = false;
		for (uint64_t x = 0; x < 16; ++x) some = some || ((x * x) & 15) == square;
		qs.push_back(by_hand("x * x = " + std::to_string(square)
			+ " beside two disjoint nonzero parts",
			"ex " + var("x", 4) + ", a:sbf, b:sbf (" + var("x", 4) + " * "
			+ var("x", 4) + " = " + number(4, square)
			+ " && a != 0 && b != 0 && a & b = 0)", some));
	}
	qs.push_back(by_hand("x * x = 9 beside two equal disjoint nonzero parts",
		"ex " + var("x", 4) + ", a:sbf, b:sbf (" + var("x", 4) + " * "
		+ var("x", 4) + " = " + number(4, 9)
		+ " && a != 0 && b != 0 && a & b = 0 && a = b)", false));
	for (uint64_t square : { 49u, 3u }) {
		bool some_x = false, some_y = false;
		for (uint64_t x = 0; x < 4; ++x) some_x = some_x || ((x + x) & 3) == 2;
		for (uint64_t y = 0; y < 256; ++y)
			some_y = some_y || ((y * y) & 255) == square;
		qs.push_back(by_hand("bv[2] beside bv[8], y * y = " + std::to_string(square),
			"ex " + var("x", 2) + ", " + var("y", 8) + " (" + var("x", 2)
			+ " + " + var("x", 2) + " = " + number(2, 2) + " && " + var("y", 8)
			+ " * " + var("y", 8) + " = " + number(8, square) + ")",
			some_x && some_y));
	}

	// a statement over time with an input and an output; realizable when
	// the program that answers every input exists
	qs.push_back(by_hand("o1 = i1 + 1 always",
		"always (o1[t]:bv[2] = i1[t]:bv[2] + { 1 }:bv[2])", true));
	qs.push_back(by_hand("the input is pinned by the program: not possible",
		"always (i1[t]:bv[2] = { 1 }:bv[2])", false));
	qs.push_back(by_hand("o1 + o2 = i1 always",
		"always (o1[t]:bv[2] + o2[t]:bv[2] = i1[t]:bv[2])", true));
	qs.push_back(by_hand("o1 + o1 = i1 + i1 always",
		"always (o1[t]:bv[3] + o1[t]:bv[3] = i1[t]:bv[3] + i1[t]:bv[3])",
		true));
	qs.push_back(by_hand("2 * o1 = i1 always: an odd input has no answer",
		"always (o1[t]:bv[3] * { 2 }:bv[3] = i1[t]:bv[3])", false));
	qs.push_back(by_hand("o1 copies i1 and is sometimes 0: the input may be 1",
		"(always (o1[t]:bv[1] = i1[t]:bv[1]))"
		" && (sometimes o1[t]:bv[1] = 0)", false));
	qs.push_back(by_hand("o1 is 1 always, whatever the input",
		"(always o1[t]:bv[1] = 1)"
		" && (always (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 1))", true));

	// texts that are refused: a variable that nothing binds, and a text that
	// does not parse
	qs.push_back(refused_text("a free variable",
		"x:bv[4] + { 1 }:bv[4] = { 0 }:bv[4]"));
	qs.push_back(refused_text("a text that stops in its binder",
		"ex x:bv[4] (x = "));

	return qs;
}

// The answer of sat on @p text, with the caches emptied before it: T, F, or
// the text of the refusal.
std::string answer_text(const std::string& text) {
	tau::clear_caches();
	auto r = api<node_t>::sat(text);
	if (r.has_value()) return r.value() ? "T" : "F";
	return "refused: " + report_text_of(r);
}

// Asks every question and checks it against what is right of it. @p base are
// the refusals as they came with every count as it is.
void ask_all(const std::vector<question>& qs,
	const std::vector<std::string>& base, const std::string& under)
{
	for (size_t i = 0; i < qs.size(); ++i) {
		const auto& q = qs[i];
		const std::string got = answer_text(q.text);
		const std::string want = q.refused ? base[i]
			: (q.answer ? "T" : "F");
		const bool right = got == want
			&& (!q.refused || got.rfind("refused", 0) == 0);
		CHECK_MESSAGE(right, (under + ": " + q.what + " [" + q.text
			+ "] gave " + got + " and not " + want));
	}
}

std::vector<std::string> refusals(const std::vector<question>& qs) {
	std::vector<std::string> base;
	for (const auto& q : qs)
		base.push_back(q.refused ? answer_text(q.text) : std::string());
	return base;
}

// --- the programs ------------------------------------------------------------

// What a specification gives a name: a formula to solve for its free
// variables, a formula to normalize, or a run of a few steps.
struct item {
	enum kind_t { solved, normalized, ran } kind;
	std::string text;
	strings inputs;
	size_t steps = 0;
};

std::string render(const item& it) {
	std::string s;
	if (it.kind == item::solved) {
		auto r = api<node_t>::solve(it.text);
		REQUIRE_MESSAGE( r.has_value(), (it.text + "\n" + report_text_of(r)));
		for (const auto& [name, value] : r.value())
			s += name + " = " + value + "\n";
	} else if (it.kind == item::normalized) {
		auto r = api<node_t>::normalize_formula(it.text);
		REQUIRE_MESSAGE( r.has_value(), (it.text + "\n" + report_text_of(r)));
		s = r.value();
	} else {
		interpreter_options options;
		options.input_remaps["i1"]
			= std::make_shared<vector_input_stream>(it.inputs);
		auto o1 = std::make_shared<vector_output_stream>();
		auto o2 = std::make_shared<vector_output_stream>();
		options.output_remaps["o1"] = o1;
		options.output_remaps["o2"] = o2;
		auto i = api<node_t>::get_interpreter(it.text, options);
		REQUIRE_MESSAGE( i.has_value(), it.text);
		auto done = i.value().run_loop(it.steps);
		REQUIRE_MESSAGE( done.has_value(), it.text);
		for (const auto& v : o1->get_values()) s += "o1 = " + v + "\n";
		for (const auto& v : o2->get_values()) s += "o2 = " + v + "\n";
	}
	return s;
}

// Specifications with more than one right value for their outputs.
std::vector<item> items() {
	return {
		// any value but 0 and 1
		{ item::solved, "x:bv[4] != { 0 }:bv[4] && x:bv[4] != { 1 }:bv[4]",
			{}, 0 },
		// two nonzero parts with nothing in common
		{ item::solved, "x:sbf != 0 && y:sbf != 0 && x & y = 0", {}, 0 },
		{ item::normalized, "x:bv[4] * y:bv[4] = { 12 }:bv[4]", {}, 0 },
		{ item::normalized, "ex x:bv[4] (x * x = { 9 }:bv[4]"
			" && y:bv[4] != x)", {}, 0 },
		// each output differs from the input, and from the other output
		{ item::ran, "always (o1[t]:bv[2] != i1[t]:bv[2]"
			" && o2[t]:bv[2] != o1[t]:bv[2]).",
			{ "0", "1", "2", "3", "1", "0" }, 6 },
		// one of two outputs is 1, and o1 is 0 after an input of 1
		{ item::ran, "(always (o1[t]:bv[1] = 1 || o2[t]:bv[1] = 1))"
			" && (always (i1[t]:bv[1] = 1 -> o1[t]:bv[1] = 0)).",
			{ "0", "1", "1", "0", "1", "0" }, 6 },
	};
}

std::vector<std::string> render_all(bool backwards = false) {
	const auto all_items = items();
	std::vector<std::string> out(all_items.size());
	for (size_t k = 0; k < all_items.size(); ++k) {
		const size_t i = backwards ? all_items.size() - 1 - k : k;
		out[i] = render(all_items[i]);
	}
	return out;
}

void same_programs(const std::vector<std::string>& wanted,
	const std::vector<std::string>& got, const std::string& under)
{
	REQUIRE( wanted.size() == got.size() );
	const auto all_items = items();
	for (size_t i = 0; i < wanted.size(); ++i)
		CHECK_MESSAGE( wanted[i] == got[i], (under + ": " + all_items[i].text
			+ "\nfirst:\n" + wanted[i] + "then:\n" + got[i]));
}

} // namespace

TEST_SUITE("counts of work") {

	TEST_CASE("every count as it is: the answers worked out here") {
		const auto qs = questions();
		ask_all(qs, refusals(qs), "with every count as it is");
	}

	TEST_CASE("no count changes an answer, at 0, at 1 and very large") {
		const auto qs = questions();
		const auto base = refusals(qs);
		const auto before = count_values();
		for (const auto& k : knobs())
			for (size_t at : { size_t(0), size_t(1), very_large }) {
				count_at scope(k.where, at);
				ask_all(qs, base, std::string(k.name) + " at "
					+ std::to_string(at));
			}
		// the counts are all put back
		CHECK( count_values() == before );
	}
}

TEST_SUITE("the same text, the same program") {

	TEST_CASE("fresh, after other questions, with the caches emptied") {
		api<node_t>::reset();
		const auto fresh = render_all();

		// the same again, nothing between
		same_programs(fresh, render_all(), "asked a second time");

		// after other questions
		api<node_t>::reset();
		for (const auto& q : questions()) (void) answer_text(q.text);
		same_programs(fresh, render_all(), "after other questions");

		// with the caches emptied between two asks
		api<node_t>::reset();
		(void) render_all();
		tau::clear_caches();
		same_programs(fresh, render_all(), "with the caches emptied");

		// in the other order
		api<node_t>::reset();
		same_programs(fresh, render_all(true), "asked in the other order");
	}

	TEST_CASE("after many nodes were made") {
		api<node_t>::reset();
		const auto fresh = render_all();
		api<node_t>::reset();
		for (unsigned k = 0; k < 300; ++k) {
			auto r = api<node_t>::normalize_formula(
				"ex x:bv[8] (x * " + number(8, k % 256) + " = y:bv[8] + "
				+ number(8, (k * 7 + k / 256) % 256) + ")");
			REQUIRE( r.has_value() );
		}
		same_programs(fresh, render_all(), "after many nodes were made");
		tau::clear_caches();
		same_programs(fresh, render_all(), "after many nodes and the caches emptied");
	}
}
