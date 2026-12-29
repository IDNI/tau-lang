// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A brute-force oracle for bitvector arithmetic under `overflow off` and
// `overflow on` (overflow_mode.h). Small terms over two variables and every
// operator are generated. Each term t is checked at the input widths 2 and
// 3 (and, under `overflow off`, with one input of width 2 and the other of
// width 3), against the relations `t = c`, `t < c` and `lo <= t <= hi`:
// - Tau decides `ex x ex y (t R c)` and `all x all y (t R c)`, compared
//   with enumerating every value of x and y;
// - Tau decides, in one valid formula per term, its exact value (or that
//   it is 0 or not, where a divisor is 0) at every assignment, with the
//   binders as written and renamed, so a wrong value at one assignment
//   cannot hide behind the aggregates;
// - for terms that divide, two atoms (the second at x') under `||`, `&&`
//   and negation, and as arguments of predicates that read their argument
//   (an argument of width 0 included);
// - one text under binders of two widths, and under a binder that shadows
//   an outer one of the same name;
// - malformed literals and impossible widths are refused.
// The arithmetic is:
// - `overflow off`: exact integer arithmetic, each term of the width the
//   typing rule gives it (the untyped literal `0` adds no width). A division
//   or remainder by 0 can be any number of its type, the same one for equal
//   operands of the same types within one choice of x and y. The oracle tries
//   those numbers: a question that is true with all of them is T, one that is
//   false with all of them F, and every other one is refused;
// - `overflow on`: arithmetic modulo 2^W at the declared width W, `x / 0` is
//   all ones and `x % 0` is x.

#include "test_integration-satisfiability_helper.h"

#include "numeric_oracle/bv_terms.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace bv_oracle {

/// An untyped zero has width 0. A missing width means the term does not type.
std::optional<size_t> width_off(const term& t, widths W) {
	switch (t.o) {
	case op::x: case op::one: return W.x;
	case op::y: return W.y;
	case op::zero: return 0;
	// a shift by a variable amount is refused under `overflow off`; the top
	// is a leaf of the widening oracle only
	case op::shr: case op::shl: case op::top: return {};
	default: break;
	}
	const auto p = width_off(t.ch[0], W);
	if (!p) return {};
	if (t.o == op::narrow) return W.x;
	if (t.ch.size() == 1) {
		if (!*p) return {};
		if (t.o == op::shl1) return *p + 1;
		if (t.o == op::shl2) return *p + 2;
		return p;
	}
	const auto q = width_off(t.ch[1], W);
	if (!q) return {};
	switch (t.o) {
	case op::add: return std::max(*p, *q) + (*p && *q);
	case op::mul: return *p + *q;
	case op::div: return p;
	case op::mod: return q;
	case op::min: case op::max: return std::max(*p, *q);
	case op::band: case op::bor: case op::bxor:
		if (!*p) return q;
		if (!*q) return p;
		[[fallthrough]];
	case op::bnand: case op::bnor: case op::bxnor:
		// Complement needs two operands of one nonzero width.
		return *p && *p == *q ? p : std::nullopt;
	default: return {};
	}
}

std::optional<size_t> width(const term& t, widths W, bool off) {
	auto w = off ? width_off(t, W) : std::optional<size_t>{ W.x };
	return w && *w <= 12 ? w : std::nullopt;
}

/// The numbers chosen for the divisions by 0: one for each operation, width
/// and value of the dividend and width of the divisor.
struct choice {
	using key = std::tuple<op, size_t, u64, size_t>;
	std::map<key, u64> chosen;
	key missing;       // what the last evaluation had no number for
	size_t width = 0;  // of the missing number
};

/// The value of @p t under `overflow off`: nullopt when @p c has no number for
/// a division by 0 in it.
std::optional<u64> eval_off(const term& t, u64 x, u64 y, widths W, choice& c) {
	if (t.o == op::x) return x;
	if (t.o == op::y) return y;
	if (t.o == op::one) return 1;
	if (t.o == op::zero) return 0;
	auto a = eval_off(t.ch[0], x, y, W, c);
	if (!a) return std::nullopt;
	const size_t w = width_off(t, W).value_or(0);
	if (t.o == op::neg) return mask(w) & ~*a;
	if (t.o == op::shl1) return *a << 1;
	if (t.o == op::shl2) return *a << 2;
	if (t.o == op::shr1) return *a >> 1;
	if (t.o == op::shr2) return *a >> 2;
	if (t.o == op::shr3) return *a >> 3;
	if (t.o == op::narrow) return *a & mask(W.x);
	auto b = eval_off(t.ch[1], x, y, W, c);
	if (!b) return std::nullopt;
	if ((t.o == op::div || t.o == op::mod) && *b == 0) {
		const choice::key k{ t.o, width_off(t.ch[0], W).value_or(0), *a,
			width_off(t.ch[1], W).value_or(0) };
		if (auto q = c.chosen.find(k); q != c.chosen.end()) return q->second;
		c.missing = k;
		// a zero without a width takes one from what it meets
		c.width = w > 0 ? w : 1;
		return std::nullopt;
	}
	switch (t.o) {
	case op::add: return *a + *b;
	case op::mul: return *a * *b;
	case op::div: return *a / *b;
	case op::mod: return *a % *b;
	case op::band: return *a & *b;
	case op::bor: return *a | *b;
	case op::bxor: return *a ^ *b;
	case op::bnand: return mask(w) & ~(*a & *b);
	case op::bnor: return mask(w) & ~(*a | *b);
	case op::bxnor: return mask(w) & ~(*a ^ *b);
	case op::min: return std::min(*a, *b);
	case op::max: return std::max(*a, *b);
	default: return std::nullopt;
	}
}

// The generated terms: every operator over the leaves (the literal 0 always
// next to a variable), constant shifts, and two levels of the arithmetic
// operators. The scopes sample every third term, so the order matters.
std::vector<term> terms() {
	auto out = flat_terms(false);
	const term x = leaf(op::x), y = leaf(op::y), one = leaf(op::one);
	const term sum = bin(op::add, x, y), product = bin(op::mul, x, y);
	out.push_back(un(op::neg, x));
	out.push_back(un(op::narrow, sum));
	out.push_back(un(op::narrow, product));
	for (op o : { op::shl1, op::shl2, op::shr1, op::shr2, op::shr3 })
		for (const auto& t : { y, sum, product }) out.push_back(un(o, t));
	const op arith[] = { op::add, op::mul, op::div, op::mod };
	for (op a : arith) for (op b : arith) {
		out.push_back(bin(b, bin(a, x, y), x));
		out.push_back(bin(b, y, bin(a, x, one)));
	}
	out.push_back(un(op::neg, sum));
	out.push_back(bin(op::bnand, sum, bin(op::add, y, x)));
	out.push_back(bin(op::add, bin(op::mul, x, leaf(op::zero)), y));
	return out;
}

/// The value of @p t at x, y in the mode @p off; nullopt when @p c has no
/// number for a division by 0 in it.
std::optional<u64> value_at(const term& t, u64 x, u64 y, widths W, bool off,
	choice& c)
{
	if (off) return eval_off(t, x, y, W, c);
	return modular(t, x, y, W.x);
}

/// Values of the variables, at their widths.
struct point { widths W; u64 x, y; };

std::vector<point> points(widths W) {
	std::vector<point> all;
	for (u64 x = 0; x <= mask(W.x); ++x) for (u64 y = 0; y <= mask(W.y); ++y)
		all.push_back({ W, x, y });
	return all;
}

/// The truth of an atom or of a formula without quantifiers at a point;
/// nullopt when the choice has no number for a division by 0 in it.
using truth = std::function<std::optional<bool>(const point&, choice&)>;

/// Whether some numbers for the divisions by 0 make @p f equal to @p wanted at
/// @p p, beside those that @p c has chosen.
bool can_be(const point& p, const truth& f, bool wanted, choice c = {}) {
	if (const auto v = f(p, c)) return *v == wanted;
	const u64 top = mask(c.width);
	for (u64& q = c.chosen[c.missing] = 0; ; ++q) {
		if (can_be(p, f, wanted, c)) return true;
		if (q == top) return false;
	}
}

/// Which answers the numbers at a divisor 0 can give to a question.
struct outcome { bool can_hold, can_fail; };

/// Of `ex x ex y` over @p f. Each x and y has numbers of its own.
outcome exists_in(const std::vector<point>& at, const truth& f) {
	return { std::ranges::any_of(at, [&](const point& p) {
			return can_be(p, f, true); }),
		std::ranges::all_of(at, [&](const point& p) {
			return can_be(p, f, false); }) };
}

/// Of `all x all y` over @p f.
outcome forall_in(const std::vector<point>& at, const truth& f) {
	return { std::ranges::all_of(at, [&](const point& p) {
			return can_be(p, f, true); }),
		std::ranges::any_of(at, [&](const point& p) {
			return can_be(p, f, false); }) };
}

/// Checks an answer under `overflow off`: where both truth values can be, only
/// the refusal that names the divisor is right.
void check_open_answer(const result<bool>& answer, outcome o) {
	std::ostringstream said;
	said << answer.report();
	CAPTURE(said.str());
	const bool open = o.can_hold && o.can_fail;
	INFO("expected " << (open ? "the divisor can be 0" : o.can_hold ? "T" : "F"));
	INFO("received " << (!answer.has_value() ? "refusal" : answer.value() ? "T" : "F"));
	CHECK(answer.has_value() == !open);
	if (open) CHECK(said.str().find("the divisor can be 0") != std::string::npos);
	else if (answer.has_value()) CHECK(answer.value() == o.can_hold);
}

/// Checks Tau's answer to @p question: under `overflow off` that of the
/// prompt, else that of @p decide.
void check_answer(const std::string& question, outcome o, bool off,
	const std::function<bool(const std::string&)>& decide
		= [](const std::string& q) { return sat_or_fail(q.c_str()); })
{
	CAPTURE(question);
	if (off) check_open_answer(api<node_t>::sat("overflow off. " + question), o);
	else CHECK(decide(question) == o.can_hold);
}

// Checks Tau against enumeration for the term @p t at the widths @p W, under
// @p off, with the relation @p r.
void check(const term& t, widths W, bool off, rel r) {
	const auto w = width(t, W, off);
	if (!w || !*w) return;
	const comparison test{ r, *w };
	const truth holds = [&](const point& p, choice& c) -> std::optional<bool> {
		auto v = value_at(t, p.x, p.y, W, off, c);
		if (!v) return std::nullopt;
		return test.holds(*v);
	};
	const auto atom = test.atom(str(t, W.x, false));
	const auto at = points(W);
	const auto ex = quantified("ex", W, atom) + ".";
	const auto exists = exists_in(at, holds);
	check_answer(ex, exists, off);
	check_answer(quantified("all", W, atom) + ".", forall_in(at, holds), off);
	// The library must give the same answer as the prompt.
	if (off && r == rel::eq) {
		CAPTURE(ex);
		check_open_answer(is_tau_formula_sat<node_t>(spec_or_fail(ex.c_str())), exists);
	}
}

/// The value of @p t at @p p; nullopt when it depends on the number of a
/// division by 0.
std::optional<u64> only_value(const term& t, const point& p, bool off) {
	choice c;
	auto v = value_at(t, p.x, p.y, p.W, off, c);
	for (; !v; v = value_at(t, p.x, p.y, p.W, off, c)) c.chosen[c.missing] = 0;
	const truth same = [&](const point& q, choice& d) -> std::optional<bool> {
		auto u = value_at(t, q.x, q.y, q.W, off, d);
		if (!u) return std::nullopt;
		return *u == *v;
	};
	return can_be(p, same, false) ? std::nullopt : v;
}

// The value of @p t at every assignment, one valid formula per value of x:
// for each y the term has its exact value, or, where that depends on a
// divisor 0, is 0 or not (one number stands for both its occurrences).
// Checked with the binders as written and renamed. A formula per row keeps
// each one small: a single table of all assignments is slow.
void check_values(const term& t, widths W, bool off) {
	const auto wo = width(t, W, off);
	if (!wo) return;
	const size_t w = *wo;
	for (const names& n : { names{}, names{ "u", "v" } }) {
		const std::string ts = "(" + str(t, W.x, false, n) + ")";
		for (u64 x = 0; x <= mask(W.x); ++x) {
			std::string row;
			for (u64 y = 0; y <= mask(W.y); ++y) {
				auto v = only_value(t, { W, x, y }, off);
				const std::string at = n.y + " = " + cst(y, W.y);
				const std::string val = v
					? ts + " = " + cst(*v, w)
					: "(" + ts + " = " + cst(0, w) + " || " + ts
						+ " != " + cst(0, w) + ")";
				row += (row.empty() ? "" : " || ") + ("(" + at + " && " + val + ")");
			}
			const auto body = n.x + " != " + cst(x, W.x) + " || " + row;
			check_answer(quantified("all", W, body, n) + ".", { true, false }, off);
		}
	}
}

// Satisfiability of a spec whose main formula calls its own definitions:
// the definitions are applied first (spec_or_fail keeps the main formula
// only).
bool sat_with_definitions(const std::string& s) {
	auto parsed = tau::get(s.c_str());
	REQUIRE( parsed.has_value() );
	auto nso = get_nso_rr<node_t>(parsed.value());
	REQUIRE( nso.has_value() );
	auto fm = nso_rr_apply<node_t>(nso.value());
	REQUIRE( fm.has_value() );
	return sat_or_fail(fm.value());
}

// Two atoms, `t = c` and `t2 = c` with t2 the term at x' in place of x,
// under `||`, `&&` and negation, and as arguments of a predicate.
void check_pairs(const term& t, widths W, bool off) {
	const auto w = width(t, W, off);
	if (!w) return;
	// Complement preserves the type of x. Both atoms share the same
	// choices for divisions by zero at equal operands.
	const auto s = str(t, W.x, false), other = str(t, W.x, false, { "(x)'", "y" });
	const auto a1 = "(" + s + ") = " + cst(0, *w);
	const auto a2 = "(" + other + ") = " + cst(0, *w);
	using connective = bool (*)(bool, bool);
	auto both = [&](u64 v, connective f) -> truth {
		return [&, v, f](const point& p, choice& c) -> std::optional<bool> {
			auto a = value_at(t, p.x, p.y, W, off, c);
			if (!a) return std::nullopt;
			auto b = value_at(t, mask(W.x) ^ p.x, p.y, W, off, c);
			if (!b) return std::nullopt;
			return f(*a == v, *b == v);
		};
	};
	// A predicate reads its argument: a call says whether the value is the
	// one the predicate asks for. An argument of width 0 (the zero of
	// whatever it meets) is given the parameter's width, W.x.
	// q<w>(a) := a = 1, at width w; for an argument of width 0 the value
	// is 0 unless its divisor is, so the call asks for 0 there (q<w>z).
	const auto pw = std::to_string(*w ? *w : W.x);
	const auto defs = "q" + pw + "z(a:bv[" + pw + "]) := a = {0}:bv[" + pw
		+ "]. q" + pw + "(a:bv[" + pw + "]) := a = {1}:bv[" + pw + "]. ";
	const auto q = "q" + pw + (*w ? "" : "z");
	const connective either = [](bool a, bool b) { return a || b; };
	const auto at = points(W);
	auto ask = [&](const std::string& body, const truth& holds) {
		check_answer(defs + quantified("ex", W, body) + ".",
			exists_in(at, holds), off, sat_with_definitions);
		check_answer(defs + quantified("all", W, body) + ".",
			forall_in(at, holds), off, sat_with_definitions);
	};
	ask("(" + a1 + ") || (" + a2 + ")", both(0, either));
	ask("!(" + a1 + ") && (" + a2 + ")", both(0, [](bool a, bool b) { return !a && b; }));
	ask("!((" + a1 + ") && (" + a2 + "))", both(0, [](bool a, bool b) { return !(a && b); }));
	ask(q + "(" + s + ") || " + q + "(" + other + ")", both(*w ? 1 : 0, either));
}

bool contains_op(const term& t, op o) {
	if (t.o == o) return true;
	for (const auto& c : t.ch) if (contains_op(c, o)) return true;
	return false;
}

// One text under binders of different widths, and under a binder that
// shadows an outer one of the same name: `(t) = 0` (an untyped 0, so the
// text does not fix a width) at x, y of bv[2] and of bv[3]. Two equal
// subtrees that the binders type differently keep their own widths and
// their own divisor conditions.
void check_scopes(const term& t, bool off) {
	if (contains_op(t, op::one)) return;
	const std::string a = "(" + str(t, 2, false) + ") = 0";
	const truth is_0 = [&](const point& p, choice& c) -> std::optional<bool> {
		auto v = value_at(t, p.x, p.y, p.W, off, c);
		if (!v) return std::nullopt;
		return *v == 0;
	};
	const auto at_2 = points({ 2, 2 }), at_3 = points({ 3, 3 });
	for (const widths W : { widths{ 2, 2 }, widths{ 3, 3 } }) {
		if (!width(t, W, off).value_or(0)) return;
	}
	auto at_both = at_2;
	at_both.insert(at_both.end(), at_3.begin(), at_3.end());
	auto bind = [&](const char* q, size_t w) { return quantified(q, { w, w }, a); };
	const std::string f1 = "(" + bind("ex", 2) + ") || (" + bind("ex", 3) + ").";
	const std::string f2 = "(" + bind("all", 2) + ") && (" + bind("all", 3) + ").";
	const std::string f3 = "ex x:bv[3] ex y:bv[3] (x = {5}:bv[3] && y = {6}:bv[3] && "
		+ bind("ex", 2) + ").";
	const std::string f4 = "(" + bind("ex", 3) + ") || (" + bind("ex", 2) + ").";
	check_answer(f1, exists_in(at_both, is_0), off);
	check_answer(f2, forall_in(at_both, is_0), off);
	check_answer(f3, exists_in(at_2, is_0), off);
	check_answer(f4, exists_in(at_both, is_0), off);
}

/// Whether @p s is refused: it does not parse, or does not type.
bool refused(const char* s) {
	auto parsed = tau::get(s);
	if (!parsed.has_value() || !parsed.value()) return true;
	auto nso = get_nso_rr<node_t>(parsed.value());
	return !nso.has_value();
}

// The parts of the oracle, one doctest case each (see TEST_SUITE below).
// Verdicts and pairs run at the widths (2,2) and (3,3); values run at the
// widths @p W only. Inputs of different widths (x and y of different
// widths) are typed by `overflow off` only.
enum class part { verdicts, values, pairs };

void run(bool off, part p, widths W = { 0, 0 }) {
	overflow_mode_scope mode(off);
	CAPTURE(off);
	size_t index = 0;
	for (const auto& t : terms()) {
		++index;
		if (p == part::values) {
			if (W.x != W.y) check(t, W, off, rel::eq);
			check_values(t, W, off);
		} else if (p == part::verdicts) {
			for (size_t w : { 2u, 3u })
				for (rel r : { rel::eq, rel::lt, rel::interval })
					check(t, { w, w }, off, r);
		} else {
			const bool divides = contains_op(t, op::div) || contains_op(t, op::mod);
			if (divides) for (size_t w : { 2u, 3u }) check_pairs(t, { w, w }, off);
			// every term that divides, and every third other one
			if (divides || index % 3 == 0) check_scopes(t, off);
		}
	}
}

} // namespace bv_oracle

// The cases run as separate ctest shards (TAU_TEST_SHARDS_ in
// tests/CMakeLists.txt): one per case, in this order.
TEST_SUITE("overflow oracle") {
	using bv_oracle::part;
	using bv_oracle::run;
	using bv_oracle::refused;

	TEST_CASE("overflow off: verdicts over bv[2] and bv[3]") {
		run(true, part::verdicts);
	}
	TEST_CASE("overflow off: the value at every assignment, bv[2]") {
		run(true, part::values, { 2, 2 });
	}
	TEST_CASE("overflow off: the value at every assignment, bv[3]") {
		run(true, part::values, { 3, 3 });
	}
	TEST_CASE("overflow off: partial atom pairs") {
		run(true, part::pairs);
	}
	TEST_CASE("overflow off: mixed input widths, x:bv[2] and y:bv[3]") {
		run(true, part::values, { 2, 3 });
	}
	TEST_CASE("overflow off: mixed input widths, x:bv[3] and y:bv[2]") {
		run(true, part::values, { 3, 2 });
	}
	TEST_CASE("overflow on: verdicts over bv[2] and bv[3]") {
		run(false, part::verdicts);
	}
	TEST_CASE("overflow on: the value at every assignment, bv[2]") {
		run(false, part::values, { 2, 2 });
	}
	TEST_CASE("overflow on: the value at every assignment, bv[3]") {
		run(false, part::values, { 3, 3 });
	}
	TEST_CASE("overflow on: partial atom pairs") {
		run(false, part::pairs);
	}
	TEST_CASE("overflow off: malformed literals and impossible widths are refused") {
		idni::tau_lang::overflow_mode_scope mode(true);
		for (const char* s : {
			"ex x:bv[2] (x / {4}:bv[2] = 0).",
			"ex x:bv[2] (0 / {4}:bv[2] = 0).",
			"ex x:bv[2] ex y:bv[3] ((x & y) = {1}:bv[2]).",
			"ex x:bv[2] ex y:bv[2] (x + y = {1}:bv[2]).",
			"ex x:bv[2] ex y:bv[2] (x * y = {1}:bv[3]).",
			"ex x:bv[2] ex y:bv[2] (x << y = {1}:bv[2]).",
			"ex x:bv[2] (x << {4}:bv[2] = {1}:bv[6]).",
			"ex x:bv[2] (x - {1}:bv[2] = {1}:bv[3]).",
			"ex x:bv[2] ((0 !& 0) * x = {1}:bv[2]).",
			"ex x:bv[65536] (x = {1}:bv[2]).",
		}) {
			CAPTURE(s);
			CHECK(refused(s));
		}
	}
}
