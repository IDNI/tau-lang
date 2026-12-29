// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "bounded_call.h"

#include <cerrno>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <thread>
#include <vector>
#ifdef __linux__
#include <sys/prctl.h>
#include <sys/wait.h>
#endif

using namespace idni::tau_lang;

TEST_SUITE("bounded_call") {

	TEST_CASE("the child's answer reaches the parent") {
		auto out = run_bounded([] { return uint8_t{42}; }, 10'000);
		CHECK( out.status == bounded_outcome::done );
		CHECK( out.value == 42 );
		CHECK( !out.rep.has_error() );
	}

	TEST_CASE("a bound past the clock leaves time for the child to answer") {
		auto out = run_bounded([] { return uint8_t{7}; }, no_bound_ms - 1);
		CHECK( out.status == bounded_outcome::done );
		CHECK( out.value == 7 );
	}

	TEST_CASE("a ready pipe cannot revive an expired call") {
		if (!bounded_calls_available()) return;
		// The zero bound expired at the start, even if a byte is now waiting.
		auto out = run_bounded([] { return uint8_t{7}; }, 0,
			[](const std::function<bool()>& ended) {
				while (!ended()) std::this_thread::yield();
				return false;
			});
		CHECK( out.status == bounded_outcome::timed_out );
		CHECK( out.rep.has_error() );
	}

	TEST_CASE("the child works on a copy of the parent") {
		int state = 7;
		auto out = run_bounded([&] { state = 9; return (uint8_t)state; },
			10'000);
		CHECK( out.value == 9 );
		CHECK( state == (bounded_calls_available() ? 7 : 9) );
	}

	TEST_CASE("work past the bound is killed at the bound") {
		if (!bounded_calls_available()) return;
		auto out = run_bounded([] {
			for (;;) std::this_thread::sleep_for(
				std::chrono::seconds(1));
			return uint8_t{0};
		}, 300);
		CHECK( out.status == bounded_outcome::timed_out );
		CHECK( out.seconds >= 0.3 );
		CHECK( out.seconds < 5 );
		CHECK( out.rep.has_error() );
		CHECK( report_attr_value(out.rep, tau_lang::label::timeout)
			== 300 );
	}

	// Two ways to one answer: the child has one, the caller the other.
	TEST_CASE("work beside the child ends when the child is through") {
		if (!bounded_calls_available()) return;
		bool stopped = false;
		auto out = run_bounded([] { return uint8_t{ 1 }; }, no_bound_ms,
			[&](const std::function<bool()>& ended) {
				const question_answered_scope stop(ended);
				try { for (;;) check_limits(); }
				catch (const question_answered&) { stopped = true; }
				return false;
			});
		CHECK( stopped );
		CHECK( out.status == bounded_outcome::done );
		CHECK( out.value == 1 );
		// the scope is over: a check of the limits ends nothing
		check_limits();
	}

	TEST_CASE("a child without an answer does not end the work beside it") {
		if (!bounded_calls_available()) return;
		bool answered = false;
		auto out = run_bounded([]() -> uint8_t { throw no_bounded_answer{}; },
			no_bound_ms, [&](const std::function<bool()>& ended) {
				for (int i = 0; i < 100 && !answered; ++i) {
					std::this_thread::sleep_for(
						std::chrono::milliseconds(5));
					answered = ended();
				}
				return false;
			});
		CHECK_FALSE( answered );
		CHECK( out.status == bounded_outcome::failed );
	}

	TEST_CASE("the first of two ways gives the answer") {
		if (!bounded_calls_available()) return;
		auto any = [](int) { return true; };
		int begun = 0;
		// short work here starts no child
		auto r = first_of([&] { return ++begun, 7; }, any, 10,
			[]() -> uint8_t { return 1; });
		CHECK( r.here == 7 );
		CHECK( begun == 1 );
		// work here without an end: the child answers
		begun = 0;
		auto endless = [&]() -> int { for (++begun;;) check_limits(); };
		r = first_of(endless, any, 10, []() -> uint8_t { return 3; });
		CHECK_FALSE( r.here.has_value() );
		CHECK( r.beside == 3 );
		CHECK( begun == 2 );
		// the child has no answer: the work here goes on to its end
		auto long_one = [] { for (int i = 0; i < 100; ++i) check_limits(); return 5; };
		r = first_of(long_one, any, 10,
			[]() -> uint8_t { throw no_bounded_answer{}; });
		CHECK( r.here == 5 );
		// what ends early without an answer is not taken for one
		auto quiet = []() -> int {
			try { for (;;) check_limits(); }
			catch (const question_answered&) { return 0; }
		};
		r = first_of(quiet, [](int v) { return v != 0; }, 10,
			[]() -> uint8_t { return 4; });
		CHECK_FALSE( r.here.has_value() );
		CHECK( r.beside == 4 );
	}

	// Alone each way fits. The child goes, and what works beside it stays.
	TEST_CASE("a child too large beside the work here is ended, not the command") {
		if (!bounded_calls_available() || !process_memory_bytes()) return;
		const limits_state before = limits();
		limits().memory = uint64_t{ 64 } << 20;
		limits().process_start = process_memory_bytes();
		limits().accounted_start = accounted_memory_bytes();
		int rounds = 0;
		auto call = [&] { return run_bounded([]() -> uint8_t {
			std::vector<char> held(size_t{ 200 } << 20);
			// written through volatile: the compiler may drop
			// memory that nobody reads
			volatile char* const p = held.data();
			for (size_t i = 0; i < held.size(); i += 1024) p[i] = 1;
			for (;;) std::this_thread::sleep_for(
				std::chrono::seconds(1));
		}, no_bound_ms, [&](const std::function<bool()>& ended) {
			for (; rounds < 200 && !ended(); ++rounds)
				std::this_thread::sleep_for(
					std::chrono::milliseconds(5));
			return false;
		}); };
		bounded_outcome out;
		CHECK_NOTHROW( out = call() );
		limits() = before;
		CHECK( rounds == 200 );
		CHECK( out.status == bounded_outcome::failed );
	}

	TEST_CASE("the child leaves it to the parent whether its answer is needed") {
		if (!bounded_calls_available()) return;
		bool in_the_child = false;
		const std::function<bool()> asked = [&] { return in_the_child; };
		const question_answered_scope stop(asked);
		auto out = run_bounded([&] {
			in_the_child = true;
			check_limits();
			return uint8_t{ 1 };
		}, no_bound_ms);
		CHECK( out.status == bounded_outcome::done );
		CHECK( out.value == 1 );
	}

	TEST_CASE("a call that waits ends when its question has its answer") {
		if (!bounded_calls_available()) return;
		const auto start = std::chrono::steady_clock::now();
		const std::function<bool()> known = [] { return true; };
		const question_answered_scope stop(known);
		CHECK_THROWS_AS( run_bounded([] {
			for (;;) std::this_thread::sleep_for(
				std::chrono::seconds(1));
			return uint8_t{ 0 };
		}, no_bound_ms), question_answered );
		CHECK( std::chrono::steady_clock::now() - start
			< std::chrono::seconds(5) );
	}

	TEST_CASE("the child ends when the work beside it is through") {
		if (!bounded_calls_available()) return;
		auto out = run_bounded([] {
			for (;;) std::this_thread::sleep_for(
				std::chrono::seconds(1));
			return uint8_t{ 0 };
		}, no_bound_ms, [](const std::function<bool()>&) { return true; });
		CHECK( out.status == bounded_outcome::failed );
		CHECK( out.seconds < 5 );
	}

	TEST_CASE("an exception of the work beside the child ends the child") {
		if (!bounded_calls_available()) return;
		struct own {};
		CHECK_THROWS_AS( run_bounded([] {
			for (;;) std::this_thread::sleep_for(
				std::chrono::seconds(1));
			return uint8_t{ 0 };
		}, no_bound_ms, [](const std::function<bool()>&) -> bool {
			throw own{}; }), own );
	}

	TEST_CASE("a child that dies gives no answer") {
		if (!bounded_calls_available()) return;
		auto out = run_bounded([]() -> uint8_t { std::_Exit(3); },
			10'000);
		CHECK( out.status == bounded_outcome::failed );
		CHECK( out.rep.has_error() );
		CHECK( report_attr_value(out.rep, tau_lang::label::exit_code)
			== 3 );
	}

	TEST_CASE("the reports of every budget that ran out are kept") {
		take_time_budget_exhausted();
		take_time_budget_report();
		diag::report first, second;
		first.error(diag::code::runtime_error, "first child");
		second.error(diag::code::runtime_error, "second child");
		note_time_budget_exhausted("first", std::move(first));
		note_time_budget_exhausted("second", std::move(second));
		CHECK( take_time_budget_exhausted() == "first" );
		auto rep = take_time_budget_report();
		CHECK( rep.has_error() );
		std::ostringstream os;
		rep.print(os);
		CHECK( os.str().find("first child") != std::string::npos );
		CHECK( os.str().find("second child") != std::string::npos );
		CHECK( !take_time_budget_report().has_error() );
	}

#ifdef TAU_HAS_BOUNDED_CALL
	TEST_CASE("the child does not outlive its parent") {
#ifdef __linux__
		// An orphan is handed to the nearest subreaper, else to process 1.
		// Where process 1 never waits for its children (a container started
		// without an init), the killed child stays a zombie, and kill(pid, 0)
		// still succeeds on a zombie: the check below then failed although
		// the child was dead. So this process adopts the orphan and reaps it.
		// The setting found is put back when the case ends, also when a
		// REQUIRE below ends it early.
		struct adopt_orphans {
			int before = 0;
			bool on = false;
			adopt_orphans() {
				on = ::prctl(PR_GET_CHILD_SUBREAPER, &before) == 0
					&& ::prctl(PR_SET_CHILD_SUBREAPER, 1) == 0;
			}
			~adopt_orphans() {
				// a setting that cannot be put back would change every
				// later case of this process: stop here rather than go on
				if (on && ::prctl(PR_SET_CHILD_SUBREAPER, before) != 0)
					std::abort();
			}
		} adopt;
		// Where the kernel or a sandbox refuses the setting (before
		// Linux 3.4, or EPERM), the case goes on as it did before: it
		// then sees a child that process 1 reaps.
#endif
		int p[2];
		REQUIRE( ::pipe(p) == 0 );
		const pid_t helper = ::fork();
		REQUIRE( helper >= 0 );
		if (helper == 0) {
			run_bounded([&] {
				const pid_t me = ::getpid();
				(void)!::write(p[1], &me, sizeof me);
				for (;;) std::this_thread::sleep_for(
					std::chrono::seconds(1));
				return uint8_t{0};
			}, 600'000);
			::_exit(0);
		}
		pid_t child = 0;
		REQUIRE( ::read(p[0], &child, sizeof child) == sizeof child );
		::kill(helper, SIGKILL);
		::waitpid(helper, nullptr, 0);
		bool gone = false;
		for (int i = 0; i < 50 && !gone; ++i) {
			// ESRCH alone means the child is gone: a probe refused with
			// EPERM (a sandbox) is a child that still runs
			gone = ::kill(child, 0) != 0 && errno == ESRCH;
#ifdef __linux__
			gone = gone || (adopt.on
				&& ::waitpid(child, nullptr, WNOHANG) == child);
#endif
			if (!gone) std::this_thread::sleep_for(
				std::chrono::milliseconds(100));
		}
		CHECK( gone );
		if (!gone) {
			::kill(child, SIGKILL);
#ifdef __linux__
			// adopted above: do not leave a zombie
			if (adopt.on)
				while (::waitpid(child, nullptr, 0) < 0 && errno == EINTR);
#endif
		}
		::close(p[0]); ::close(p[1]);
	}
#endif

	TEST_CASE("a handled scope keeps its budgets from the boundary") {
		take_time_budget_exhausted();
		note_time_budget_exhausted("outer");
		{
			time_budget_handled h;
			CHECK( !h.ran_out() );
			note_time_budget_exhausted("inner");
			CHECK( h.ran_out() );
		}
		CHECK( take_time_budget_exhausted() == "outer" );
		{
			time_budget_handled h;
			note_time_budget_exhausted("inner");
		}
		CHECK( take_time_budget_exhausted().empty() );
	}

	TEST_CASE("the first budget noted is the one reported") {
		take_time_budget_exhausted();
		note_time_budget_exhausted("first");
		note_time_budget_exhausted("second");
		CHECK( take_time_budget_exhausted() == "first" );
	}

	// 10^10 s is more nanoseconds than the clock counts, and so is the
	// largest unsigned count of seconds: neither bounds a question.
	TEST_CASE("a budget beyond the clock's range is no bound") {
		using clock = std::chrono::steady_clock;
		REQUIRE( !shared_deadline() );
		CHECK( budget_deadline(std::chrono::seconds(10'000'000'000))
			== clock::time_point::max() );
		CHECK( budget_deadline(std::chrono::duration<uint64_t>(
			std::numeric_limits<uint64_t>::max()))
			== clock::time_point::max() );
		CHECK( budget_deadline(clock::duration::max())
			== clock::time_point::max() );
		const auto before = clock::now();
		const auto minute = budget_deadline(std::chrono::seconds(60));
		CHECK( minute >= before + std::chrono::seconds(60) );
		CHECK( minute < clock::time_point::max() );
	}
}
