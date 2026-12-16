// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// The time limit of a command reaches the consistency constraints of the
// LTL(ABA) layer. Their search over subsets of atoms runs on bit masks and
// builds no node, so the polls of the tree store (global_limits.h) never
// reach it: with 29 disjuncts, `realizable` ran 5 s past a time limit of 3 s
// (the option `max-consistency-subsets` is retired, and no count ends the
// search; only these limits do). A command whose time limit has already
// passed must stop the search with that limit, where before it ran to its
// end.

#include "test_init.h"
#include "test_tau_helpers.h"
#include "ltl_aba.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace idni::tau_lang;

namespace {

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

// The minimal infeasible subsets of 22 atoms when an empty set is already
// forbidden: every subset is explored at once, so the search makes no
// solver check and builds no node, and walks the 2^22 masks twice.
void search_all_explored(std::string& skeleton) {
	std::vector<std::pair<tref, std::string>> atoms(22,
		{ tau::_T(), std::string("T") });
	std::vector<std::vector<int>> forbidden{ {} };
	std::function<bool(const std::vector<int>&)> subsumed =
		[](const std::vector<int>&) { return false; };
	auto r = extend_consistency_positive_k_ary_mus<node_t>(atoms, skeleton,
		nullptr, forbidden, subsumed);
	CHECK( r.has_value() );
}

} // namespace

TEST_SUITE("LTL(ABA): the limits reach the consistency search") {

	TEST_CASE("outside a command the search ends without a constraint") {
		std::string skeleton = "T";
		search_all_explored(skeleton);
		CHECK( skeleton == "T" );
	}

	TEST_CASE("the search over subsets ends at the memory limit") {
		std::string skeleton = "T";
		CHECK( past_the_memory_limit(limits_poll_period, [&] {
			search_all_explored(skeleton);
		}) == limit_kind::memory );
	}

	TEST_CASE("the search over subsets ends at the time limit") {
		std::string skeleton = "T";
		CHECK( past_the_time_limit([&] {
			search_all_explored(skeleton);
		}) == limit_kind::time );
	}
}
