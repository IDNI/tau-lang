// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "asked_for.h"

#include <string_view>

namespace {

// One key, the specification o = 0. A constant zero output realizes it,
// but the truth of that statement cannot replace the specification.
struct row {
	std::optional<std::string_view> text;
	auto find() const { return text; }
	void keep(std::string_view s) { text = s; }
};

const asked_for form, verdict = asked_for::verdict();
constexpr std::string_view formula = "o = 0", yes = "T";

std::string_view rule(asked_for what) {
	return what.verdict_alone() ? yes : formula;
}

} // namespace

TEST_SUITE("what is asked") {

TEST_CASE("a rule can depart only for a verdict and its row stays there") {
	two_sides<row> memo;
	const auto before = asked_for::departures();
	CHECK(rule(form) == formula);
	CHECK(asked_for::departures() == before);
	memo.keep(verdict, before, rule(verdict));
	CHECK(asked_for::departures() == before + 1);
	CHECK_FALSE(memo.find(form));
	CHECK(memo.find(verdict) == yes);
}

TEST_CASE("asking for a verdict without a departure shares the answer in both orders") {
	for (auto first : {form, verdict}) {
		two_sides<row> memo;
		const auto before = asked_for::departures();
		CHECK_FALSE(memo.find(first));
		memo.keep(first, before, formula);
		CHECK(memo.find(form) == formula);
		CHECK(memo.find(verdict) == formula);
		CHECK(asked_for::departures() == before);
	}
}

TEST_CASE("a verdict-only hit marks its caller even when no rule runs again") {
	two_sides<row> inner, outer;
	const auto start = asked_for::departures();
	inner.keep(verdict, start, rule(verdict));
	const auto before = asked_for::departures();
	const auto hit = inner.find(verdict);
	REQUIRE(hit == yes);
	outer.keep(verdict, before, *hit);
	CHECK(asked_for::departures() == before + 1);
	CHECK_FALSE(outer.find(form));
	CHECK(outer.find(verdict) == yes);
}

TEST_CASE("a decider's report cannot enter an enclosing formula row") {
	two_sides<row> memo;
	const auto before = asked_for::departures();
	const auto line = rule(verdict);
	memo.keep(form, before, line);
	CHECK_FALSE(memo.find(form));
	CHECK_FALSE(memo.find(verdict));
}

TEST_CASE("a shared answer takes priority and leaves its caller shareable") {
	two_sides<row> memo;
	const auto start = asked_for::departures();
	memo.keep(verdict, start, rule(verdict));
	const auto before = asked_for::departures();
	memo.keep(form, before, rule(form));
	CHECK(memo.find(verdict) == formula);
	CHECK(asked_for::departures() == before);
}

TEST_CASE("a reference fill can neither depart nor take a verdict-only hit") {
	two_sides<row> memo;
	const auto start = asked_for::departures();
	memo.keep(verdict, start, rule(verdict));
	const auto before = asked_for::departures();
	const asked_for::form_scope only_forms;
	CHECK_FALSE(memo.find(verdict));
	CHECK(rule(verdict) == formula);
	CHECK(asked_for::departures() == before);
}

}
