// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// Unit tests for src/anti_prenex/normalisers/corners.h.
// Spec: anti_prenex.md §3 CALLS_AT_CORNERS.
//
// What the rewrite says is asked of the whole program, with answers from an
// oracle, in tests/repl/commands/test_repl-second_order_independent_calls.cmake.
// Here is what it costs, how many values of a function it writes, and what it
// leaves alone.

#include <algorithm>
#include <set>
#include <string>

#include "test_init.h"
#include "test_tau_helpers.h"
#include "anti_prenex/anti_prenex.h"

using namespace idni::tau_lang;
namespace ap = idni::tau_lang::anti_prenexing;

namespace {

tref parse(const std::string& sample) {
	auto rr = get_nso_rr(sample.c_str());
	REQUIRE(rr.has_value());
	return ap::canonicalise_binder_ids<node_t>(rr.value().main->get());
}

/// @p s with a type at every g and h, so that they are functions.
std::string typed(const std::string& s) {
	std::string out;
	for (size_t i = 0; i < s.size(); ++i) {
		out += s[i];
		if ((s[i] != 'g' && s[i] != 'h') || i + 1 == s.size() || s[i + 1] != '(')
			continue;
		size_t args = 1, depth = 0;
		for (size_t j = i + 1; j < s.size(); ++j) {
			if (s[j] == '(') ++depth;
			else if (s[j] == ')' && !--depth) break;
			else if (s[j] == ',' && depth == 1) ++args;
		}
		out += ":bf<sbf>[" + std::to_string(args) + "->1]";
	}
	return out;
}

/// The different calls in @p n.
size_t calls(tref n) {
	std::set<tref, idni::subtree_less<node_t>> found;
	for (tref call : tau::get(n).select_all(is<node_t, tau::bf_ref>))
		found.insert(tau::get(call).first());
	return found.size();
}

bool quantified(tref n) {
	return tau::get(n).find_top(is_child_quantifier<node_t>) != nullptr;
}

tref eliminated(const std::string& sample) {
	return ap::anti_prenex<node_t>(parse(typed(sample))).value();
}

} // namespace

TEST_SUITE("anti_prenex/normalisers/corners") {

TEST_CASE("nothing to read: the same node") {
	for (const char* s : { "ex x x y = 0.", "g(c) = 0.", "ex x (x y = 0 && g(c) = 0).",
		"ex x p(x).", "ex x (x = y && p(x y)).", "ex x g(x) = a.",
		"(ex x g[2](x) = a) && g[1](c) = 0.", "ex x (g(x) fallback 0) = a." })
	{
		tref fm = parse(s);
		CHECK(ap::calls_at_corners<node_t>(fm) == fm);
	}
}

TEST_CASE("one argument: two values, whatever number of elements stands in it") {
	for (size_t n : std::initializer_list<size_t>{ 1, 2, 4, 8, 16 }) {
		std::string front, sum;
		for (size_t i = 1; i <= n; ++i) {
			const std::string k = std::to_string(i);
			front += "ex x" + k + " ";
			sum += (i > 1 ? " | x" : "x") + k + " & c" + k;
		}
		tref read = ap::calls_at_corners<node_t>(
			parse(typed(front + "g(" + sum + ") = a.")));
		CHECK(calls(read) == 2);
	}
}

TEST_CASE("only independent choices double the values") {
	auto values = [](const char* s) {
		return calls(ap::calls_at_corners<node_t>(parse(typed(s)))); };
	CHECK(values("ex x g(x, c, d) = a.") == 2);
	CHECK(values("ex x ex y g(x, y, d) = a.") == 4);
	CHECK(values("ex x ex y ex z g(x, y, z) = a.") == 8);
	CHECK(values("ex x g(x, x) = a.") == 2);
	CHECK(values("ex x g(x, x', x, x') = a.") == 2);
	CHECK(values("ex x ex y g(x, y, x, y, x, y) = a.") == 4);
	CHECK(values("ex x ex y g(x & y, x & y, (x & y)') = a.") == 2);
	// All these different terms are determined by just x and y.
	CHECK(values("ex x ex y g(x, y, x | y, x & y, x ^ y) = a.") == 4);
	// At x = 0 the tuple is (0,0,c), at x = 1 it is (a,b,1).
	CHECK(values("ex x g(x & a, x & b, x | c) = d.") == 2);
	CHECK(calls(eliminated("ex x g(x, x) = a.")) == 2);
}

TEST_CASE("a repeated argument costs two calls even past the word size") {
	std::string args = "x";
	for (size_t i = 1; i < 70; ++i) args += i % 2 ? ", x'" : ", x";
	CHECK(calls(ap::calls_at_corners<node_t>(
		parse(typed("ex x g(" + args + ") = a.")))) == 2);
}

TEST_CASE("a corner keeps all the positions of every choice") {
	const tref x = tau::build_bf_variable("x", sbf_type_id<node_t>());
	const tref y = tau::build_bf_variable("y", sbf_type_id<node_t>());
	size_t visits = 0;
	const ap::corners_detail::choices<node_t> table({ x, y, x, tau::build_bf_neg(y),
		tau::_0(sbf_type_id<node_t>()), tau::_1(sbf_type_id<node_t>()) });
	ap::over_corners<node_t>(table,
		[&](const std::vector<bool>& bits) {
			++visits;
			CHECK(bool(bits[0]) == bool(bits[2]));
			CHECK(bool(bits[1]) != bool(bits[3]));
			CHECK_FALSE(bits[4]);
			CHECK(bits[5]);
			return x;
		});
	CHECK(visits == 4);
}

TEST_CASE("a function of any number of arguments is read") {
	for (size_t n : std::initializer_list<size_t>{ 6, 7, 9 }) {
		std::string front, args;
		for (size_t i = 1; i <= n; ++i) {
			const std::string x = "x" + std::to_string(i);
			front += "ex " + x + " ";
			args += (i > 1 ? ", " : "") + x;
		}
		CHECK(calls(ap::calls_at_corners<node_t>(
			parse(typed(front + "g(" + args + ") = a.")))) == size_t(1) << n);
	}
}

TEST_CASE("every call of the function is read, and no other one") {
	auto values = [](const char* s) {
		return calls(ap::calls_at_corners<node_t>(parse(typed(s)))); };
	// g(c) is g(1) c | g(0) c', so that it meets the values of g(x)
	CHECK(values("(ex x g(x) = a) && g(c) = 0.") == 2);
	// h(c) is the call of another function
	CHECK(values("(ex x g(x) = a) && h(c) = 0.") == 3);
	// a call in the argument of a call is read before it
	CHECK(values("ex x g(g(x)) = a.") == 2);
}

TEST_CASE("calls in each other: the text does not grow with their number") {
	auto nest = [](size_t n) {
		std::string t = "x | c";
		for (size_t i = 0; i < n; ++i) t = "g(" + t + ")";
		return "ex x " + t + " = a.";
	};
	auto length = [&](size_t n) { return tau::get(
		ap::calls_at_corners<node_t>(parse(typed(nest(n))))).to_str().size(); };
	const size_t few = std::max(length(4), length(5));
	CHECK(length(12) <= 2 * few);
	CHECK(length(25) <= 2 * few);
	CHECK(!quantified(eliminated(nest(25))));
}

TEST_CASE("the elimination leaves no quantifier over an argument") {
	for (const char* s : { "ex x g(x) = a.", "all x g(x) = 0.", "ex x g(x) != 0.",
		"ex x (g(x, c) = 0 && x != 0).", "ex x g(x | c) = a.",
		"ex x (g(x) = a && h(x) = 0).", "ex x g(x) = g(0).",
		"ex x g(g(x)) = a.", "all x (g(x) = a -> x = c)." })
	{
		CAPTURE(s);
		CHECK(!quantified(eliminated(s)));
	}
	// g takes its value at 0
	CHECK(tau::get(eliminated("ex x g(x) = g(0).")).equals_T());
	// Choosing 1 gives exactly the companion call, including its free argument.
	CHECK(tau::get(eliminated("ex x g(x, x & c) = g(1, c).")).equals_T());
}

TEST_CASE("a call whose element has a witness keeps its form") {
	// also of a name without a type
	CHECK(matches_wff_mod_and_or(ap::anti_prenex<node_t>(
		parse("ex x (x = c && g(x) = 0).")).value(), "g(c) = 0"));
}

} // TEST_SUITE
