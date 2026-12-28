// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The time limit of a command reaches the normalization of hsb values. The
// values live in a tree store of their own, which does not poll the limits
// (the tree store of Tau formulas does, for every node it builds), and the
// LRA solver runs in this process: folding two constants of a few
// halfspaces each took over a minute past a time limit of 3 s. A command
// whose time limit has already passed must stop the normalization with
// that limit, where before it ran to its end.

#include "test_init.h"
#include "global_limits.h"
#include "boolean_algebras/hsb/hsb.h"
#include "test_hsb_helpers.h"

using namespace idni::tau_lang;

namespace {

// Two strips of the plane that cross: (x0 + x1 - 1 < 0 | x0 - x1 + 2 <= 0)
// and (-x0 + 2 x1 <= 0 | 2 x0 + x1 - 3 < 0). Its normal form splits x1 on
// the boundaries of all four and checks each cell with the solver.
hsb crossing_strips() {
	return (make_hs({ 1.0, 1.0 }, -1.0) | make_hs({ 1.0, -1.0 }, 2.0))
		& (make_hs({ -1.0, 2.0 }, 0.0) | make_hs({ 2.0, 1.0 }, -3.0));
}

// The limit @p f reached, run as a command whose time limit passed before
// it started, with a whole poll period of polls before the next check;
// none when @p f returned.
template <typename F>
limit_kind past_the_time_limit(F&& f) {
	const size_t saved = time_limit_param;
	time_limit_param = 1;
	limit_kind reached = limit_kind::none;
	{
		limits_scope command;
		limits().deadline = limits_state::clock::now();
		limits_countdown = limits_poll_period;
		try { f(); }
		catch (const limit_reached& e) { reached = e.kind; }
	}
	time_limit_param = saved;
	return reached;
}

// The limit @p f reached, run as a command whose memory limit was passed
// before it started: it may add a byte, and all the process held counts as
// added. @p polls polls come before the next check; none when @p f
// returned.
template <typename F>
limit_kind past_the_memory_limit(uint32_t polls, F&& f) {
	limit_kind reached = limit_kind::none;
	{
		limits_scope command;
		auto& s = limits();
		s.memory = 1;
		s.process_start = s.accounted_start = 0;
		s.next_measure = {};
		limits_countdown = polls;
		try { f(); }
		catch (const limit_reached& e) { reached = e.kind; }
	}
	return reached;
}

} // namespace

TEST_SUITE("hsb: the limits reach the normalization") {

	TEST_CASE("outside a command the normal form is computed") {
		const hsb x = crossing_strips();
		const hsb r = normalize_hsb(x);
		CHECK_FALSE( is_hsb_zero(r) );
		// the normal form is the same set as the value
		CHECK( is_hsb_zero(r ^ x) );
	}

	TEST_CASE("the normalization ends at the memory limit") {
		const hsb x = crossing_strips();
		CHECK( past_the_memory_limit(limits_poll_period, [&] {
			(void) normalize_hsb(x);
		}) == limit_kind::memory );
	}

	TEST_CASE("the normalization ends at the time limit") {
		const hsb x = crossing_strips();
		CHECK( past_the_time_limit([&] {
			(void) normalize_hsb(x);
		}) == limit_kind::time );
	}

	// The DNF of a disjunction walks both sides and appends a clause per
	// halfspace, with no product, no solver call and no node of Tau: the
	// walk itself must poll. Its first poll is the check here.
	TEST_CASE("the DNF of a disjunction ends at the time limit") {
		const hsb x = make_hs({ 1.0, 1.0 }, -1.0)
			| make_hs({ 1.0, -1.0 }, 2.0);
		std::vector<std::vector<tref>> clauses;
		CHECK(past_the_time_limit([&] {
			limits_countdown = 1;
			(void) idni::tau_lang::detail::to_dnf(x.root_ref(), clauses);
		}) == limit_kind::time);
	}

	// Every product of (a | b) & ~a & ~b holds a half-space and its
	// complement, so no solver is asked and no node of Tau is built: the
	// walk itself must poll.
	TEST_CASE("the walk over products ends at the time limit") {
		const hsb a = make_hs({ 1.0, 1.0 }, -1.0);
		const hsb b = make_hs({ 1.0, -1.0 }, 2.0);
		const hsb x = (a | b) & ~a & ~b;
		auto walk = [&x] {
			(void) idni::tau_lang::detail::for_each_product_with_point(
				x.root_ref(), 2, [](const auto&, const auto&) {
					return true; });
		};
		CHECK(past_the_time_limit([&] {
			limits_countdown = 1;
			walk();
		}) == limit_kind::time);
		CHECK(past_the_time_limit(walk) == limit_kind::none);
	}

	// The answer whether an element is empty is kept, and the cases above
	// asked it of crossing_strips(). Only a new element reaches the solver.
	TEST_CASE("a feasibility check ends at the time limit") {
		const hsb x = crossing_strips() & make_hs({ 1.0, 3.0 }, -7.0);
		CHECK( past_the_time_limit([&] {
			(void) is_hsb_zero(x);
		}) == limit_kind::time );
	}
}
