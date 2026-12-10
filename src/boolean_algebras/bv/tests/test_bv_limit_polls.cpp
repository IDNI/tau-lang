// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The time limit of a command reaches work that builds no node. The tree
// store polls the limits for every node it builds (global_limits.h), so a
// computation that only reads trees never sees them: the elimination of
// definitional existentials over a block of a few thousand binders, as the
// fixpoint implication of `always o1[t] = o1[t-2000]` gives, ran for
// minutes past the limit of its command. Each case runs as a command whose
// time limit has already passed: the work must stop with that limit, where
// before it ran to its end.

#include "test_init.h"
#include "test_tau_helpers.h"

#include "boolean_algebras/bv/bv_ba.h"

#include <chrono>
#include <string>

namespace {

// ex x1 (x1 < y && ex x2 (x2 < x1 && ... ex xn (xn < x(n-1) && xn != 0)..)),
// its variables named @p v1, v2, ...: a block of n binders in conjunct
// position, none of which a definition determines. The elimination searches
// every scope of the block for each binder and builds no node. Each case
// takes names of its own, so that no answer a case before it left in a
// cache (contains keeps them) shortens its work.
std::string reader_block(size_t n, const std::string& v) {
	std::string s = v + std::to_string(n) + ":bv[8] != 0";
	for (size_t i = n; i >= 1; --i) {
		const std::string x = v + std::to_string(i) + ":bv[8]";
		const std::string prev = i == 1 ? std::string("y:bv[8]")
			: v + std::to_string(i - 1) + ":bv[8]";
		s = "ex " + x + " (" + x + " < " + prev + " && " + s + ")";
	}
	return s;
}

// The limit @p f reached, run as a command whose time limit passed before
// it started, with @p polls polls of the limits before their next check;
// none when @p f returned.
template <typename F>
limit_kind past_the_time_limit(uint32_t polls, F&& f) {
	const size_t saved = time_limit_param;
	time_limit_param = 1;
	limit_kind reached = limit_kind::none;
	{
		limits_scope command;
		limits().deadline = limits_state::clock::now();
		limits_countdown = polls;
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

TEST_SUITE("bv: the limits reach work that builds no node") {

	TEST_CASE("a block without definitions is left as it is") {
		tref fm = parse_wff_or_fail(reader_block(40, "a"));
		tref r = bv_definitional_block_elimination<node_t>(fm);
		CHECK( tau::get(r) == tau::get(fm) );
	}

	// A whole poll period first: the nodes the work builds alone would
	// need thousands to reach a check.
	TEST_CASE("the definitional elimination ends at the time limit") {
		tref block = parse_wff_or_fail(reader_block(40, "b"));
		CHECK( past_the_time_limit(limits_poll_period, [&] {
			(void) bv_definitional_block_elimination<node_t>(block);
		}) == limit_kind::time );
		tref fm = parse_wff_or_fail(reader_block(40, "c"));
		CHECK( past_the_time_limit(limits_poll_period, [&] {
			(void) bv_eliminate_definitional_existentials<node_t>(fm);
		}) == limit_kind::time );
	}

	// A poll checks the memory limit as well.
	TEST_CASE("the definitional elimination ends at the memory limit") {
		tref block = parse_wff_or_fail(reader_block(40, "e"));
		CHECK( past_the_memory_limit(limits_poll_period, [&] {
			(void) bv_definitional_block_elimination<node_t>(block);
		}) == limit_kind::memory );
	}

	// A search builds no node at all, so its first poll is the check.
	TEST_CASE("a search for a subformula ends at the time limit") {
		tref fm = parse_wff_or_fail(reader_block(40, "d"));
		tref absent = parse_wff_or_fail("z:bv[8] = 0");
		CHECK( past_the_time_limit(1, [&] {
			(void) contains<node_t>(fm, absent);
		}) == limit_kind::time );
	}
}
