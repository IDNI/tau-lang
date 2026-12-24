// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "test_tau_helpers.h"

#include <cstdlib>
#include <new>

using tau_api = api<node_t>;

#ifdef TAU_EXCEPTION_TYPE_NAME
// What MiniSat, inside cvc5, throws when realloc fails: a class of no
// standard base that cvc5's installed headers do not declare. Tau tells it
// by the name of its type, which this declaration shares.
namespace cvc5::internal::Minisat { class OutOfMemoryException {}; }
#endif

namespace {

// Every case here moves a global limit or gc knob, so each restores what it
// found. The suite runs in one process with the rest of the api tests; a
// leaked memory limit would stop every later api call.
struct budget_guard {
	size_t memory = memory_limit_param;
	size_t gc_min = interpreter<node_t>::gc_min_size;
	double gc_growth = interpreter<node_t>::gc_growth_factor;
	~budget_guard() {
		memory_limit_param = memory;
		interpreter<node_t>::gc_min_size = gc_min;
		interpreter<node_t>::gc_growth_factor = gc_growth;
	}
};

// Whether a message of @p rep holds @p text.
[[maybe_unused]] bool says(const report& rep, std::string_view text) {
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find(text) != std::string::npos) return true;
	return false;
}

// Builds trees that nothing holds, a sweep's to free: at least @p n
// formulas, and more until the store takes three quarters of a memory
// limit of @p mb megabytes. Returns the live node count then.
size_t build_garbage(size_t n, size_t mb) {
	const uint64_t near_by = (uint64_t{ mb } << 20) / 4 * 3;
	for (size_t k = 0; k < 200000; ++k) {
		if (k >= n && tree_store_bytes<node_t>() >= near_by) break;
		(void)tau_api::get_formula("x" + std::to_string(k) + " = 0",
			false);
	}
	return tau_api::tref_count();
}

} // namespace

TEST_SUITE("Tau API - memory budget") {

	// The tree store has no budget of its own: the options that set one,
	// with their environment variables and api setters, are gone, and a
	// value left in the environment is read by nothing.
	TEST_CASE("the tree node budget is no option") {
		budget_guard g;
		CHECK_FALSE( idni::options().find("tref-budget") );
		CHECK_FALSE( idni::options().find("tref-budget-soft") );
		for (const auto& l : tau_api::count_limits())
			CHECK( std::string_view(l.name).find("tref")
				== std::string_view::npos );
		setenv("TAU_TREF_BUDGET", "not-a-number", 1);
		setenv("TAU_TREF_BUDGET_SOFT", "500", 1);
		CHECK( idni::options().load_env("TAU_").has_value() );
		unsetenv("TAU_TREF_BUDGET");
		unsetenv("TAU_TREF_BUDGET_SOFT");
		// a call answers whatever the size of the store
		auto ok = tau_api::get_formula("x = 0");
		CHECK( ok.has_value() );
	}

	// The tree store is memory like any other: a command counts it under
	// its memory limit.
	TEST_CASE("the tree store counts under the memory limit") {
		budget_guard g;
		(void)with_budget<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		CHECK( accounted_memory_bytes() >= tree_store_bytes<node_t>() );
		memory_limit_param = 0;
		CHECK_FALSE( tree_store_near_memory_limit<node_t>() );
	}

	// A store near the memory limit is swept at the next step, whatever the
	// growth trigger says: the nodes nothing holds are freed before the
	// limit stops a command over them. With the trigger off, nothing forced
	// a sweep but the tree node budget, so the store only grew. The first
	// step, under no limit, readies the run; the garbage is built after it.
	TEST_CASE("a store near the memory limit is swept with gc off") {
		budget_guard g;
		interpreter<node_t>::gc_growth_factor = 0.0;
		memory_limit_param = 0;
		io_context<node_t> ctx;
		auto made = interpreter<node_t>::make_interpreter(
			spec_or_fail("always o1[t] = 0."), ctx);
		REQUIRE( made.has_value() );
		auto& i = made.value();
		REQUIRE( i.step().has_value() );
		const size_t grown = build_garbage(3000, 1);
		memory_limit_param = 1;
		REQUIRE( tree_store_near_memory_limit<node_t>() );
		// the sweep comes first in the step: what the step does after
		// it, under a limit this small, does not matter here
		(void)i.step();
		CHECK( tau_api::tref_count() < grown );
	}

	// Control: with no memory limit and the growth trigger off, a step
	// sweeps nothing, so the store keeps every node it held.
	TEST_CASE("with gc off and no memory limit a step sweeps nothing") {
		budget_guard g;
		interpreter<node_t>::gc_growth_factor = 0.0;
		memory_limit_param = 0;
		io_context<node_t> ctx;
		auto made = interpreter<node_t>::make_interpreter(
			spec_or_fail("always o1[t] = 0."), ctx);
		REQUIRE( made.has_value() );
		auto& i = made.value();
		REQUIRE( i.step().has_value() );
		const size_t grown = build_garbage(3000, 0);
		CHECK_FALSE( tree_store_near_memory_limit<node_t>() );
		CHECK( i.step().has_value() );
		CHECK( tau_api::tref_count() >= grown );
	}

	// A full bdd node table makes the value of the call unknown: the api
	// must answer with an error and no value, never a T or F, and leave
	// the process ready for the next call.
	TEST_CASE("a call that fills a bdd node table has no value") {
		budget_guard g;
		auto r = with_budget<node_t>([] {
			bdd_node_table_exhausted = true;
			return result<bool>{}.with_value(false);
		});
		CHECK_FALSE( r.has_value() );
		CHECK( r.has_error() );
		// the error names the resource limit, never an unknown result
		CHECK( says(r.report(), "bdd node table exhausted") );
		CHECK_FALSE( says(r.report(), "unknown") );
		CHECK_FALSE( bdd_node_table_exhausted );
		auto next = with_budget<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		REQUIRE( next.has_value() );
		CHECK( next.value() == true );
	}

	// A step of a run is a command of its own (limited_step): one that fills
	// a bdd node table computed unknown values, so it has no value and the
	// run writes nothing of it; the next step starts clean.
	TEST_CASE("a run step that fills a bdd node table has no value") {
		budget_guard g;
		auto r = limited_step<node_t>([] {
			bdd_node_table_exhausted = true;
			return result<bool>{}.with_value(false);
		});
		CHECK_FALSE( r.has_value() );
		CHECK( r.has_error() );
		CHECK( says(r.report(), "bdd node table exhausted") );
		CHECK_FALSE( bdd_node_table_exhausted );
		auto next = limited_step<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		REQUIRE( next.has_value() );
		CHECK( next.value() == true );
	}

	// The outer call cannot turn a nested failure into an answer: the flag
	// stays up until the outermost call has seen it.
	TEST_CASE("a nested bdd table overflow fails the outer call") {
		budget_guard g;
		auto outer = with_budget<node_t>([] {
			auto inner = with_budget<node_t>([] {
				bdd_node_table_exhausted = true;
				return result<bool>{}.with_value(false);
			});
			CHECK_FALSE( inner.has_value() );
			CHECK( bdd_node_table_exhausted );
			return result<bool>{}.with_value(true);
		});
		CHECK_FALSE( outer.has_value() );
		CHECK( outer.has_error() );
		CHECK_FALSE( bdd_node_table_exhausted );
	}

	// Work outside any boundary that filled a table may have left unknown
	// values in the caches: the next call is refused and the caches reset.
	TEST_CASE("a call starting on a full-table flag is refused") {
		budget_guard g;
		bdd_node_table_exhausted = true;
		bool called = false;
		auto r = with_budget<node_t>([&] {
			called = true;
			return result<bool>{}.with_value(true);
		});
		CHECK_FALSE( called );
		CHECK_FALSE( r.has_value() );
		CHECK_FALSE( bdd_node_table_exhausted );
	}

	// A query of a step that passed its time budget left an answer missing:
	// the step is a boundary, so its result is the budget, and the next
	// step starts on a fresh one. A run is one call of with_budget, whose
	// flag stayed up until the run ended, and every later step then read
	// its queries as unknown at once, was answered, and was written.
	TEST_CASE("a step that passed its time budget has no value") {
		budget_guard g;
		auto step = limited_step<node_t>([] {
			note_time_budget_exhausted("test budget");
			return result<bool>{}.with_value(true);
		});
		CHECK_FALSE( step.has_value() );
		CHECK( step.has_error() );
		CHECK( says(step.report(), "test budget") );
		CHECK( time_budget_exhausted().empty() );
		auto next = limited_step<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		REQUIRE( next.has_value() );
		CHECK( next.value() == true );
	}

	// Inside a command the step leaves the budget to the command, whose
	// boundary answers it; the flag stays up for it.
	TEST_CASE("a step inside a command leaves the time budget to it") {
		budget_guard g;
		auto outer = with_budget<node_t>([] {
			auto step = limited_step<node_t>([] {
				note_time_budget_exhausted("test budget");
				return result<bool>{}.with_value(true);
			});
			CHECK( step.has_value() );
			CHECK_FALSE( time_budget_exhausted().empty() );
			return result<bool>{}.with_value(true);
		});
		CHECK_FALSE( outer.has_value() );
		CHECK( says(outer.report(), "test budget") );
		CHECK( time_budget_exhausted().empty() );
	}

	// A failed allocation ends the command at each boundary as its memory
	// limit does. With no memory limit set no limit was reached, and the
	// answer says that the machine ran out of memory: it said "memory limit
	// reached", naming a limit nobody set.
	TEST_CASE("a failed allocation with no memory limit names no limit") {
		budget_guard g;
		memory_limit_param = 0;
		const auto fails = []() -> result<bool> { throw std::bad_alloc{}; };
		auto call = with_budget<node_t>(fails);
		CHECK_FALSE( call.has_value() );
		CHECK( says(call.report(), "the machine ran out of memory") );
		CHECK_FALSE( says(call.report(), "memory limit reached") );
		auto step = limited_step<node_t>(fails);
		CHECK_FALSE( step.has_value() );
		CHECK( says(step.report(), "the machine ran out of memory") );
		CHECK_FALSE( says(step.report(), "memory limit reached") );
		auto build = within_limits(fails);
		CHECK_FALSE( build.has_value() );
		CHECK( says(build.report(), "the machine ran out of memory") );
		CHECK_FALSE( says(build.report(), "memory limit reached") );
	}

	// Under a memory limit the user set, a failed allocation is that limit,
	// and the answer names it.
	TEST_CASE("a failed allocation under a memory limit names the limit") {
		budget_guard g;
		memory_limit_param = 4096;
		const auto fails = []() -> result<bool> { throw std::bad_alloc{}; };
		auto call = with_budget<node_t>(fails);
		CHECK_FALSE( call.has_value() );
		CHECK( says(call.report(), "memory limit reached") );
		auto step = limited_step<node_t>(fails);
		CHECK_FALSE( step.has_value() );
		CHECK( says(step.report(), "memory limit reached") );
		auto next = with_budget<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		REQUIRE( next.has_value() );
		CHECK( next.value() == true );
	}

#ifdef TAU_EXCEPTION_TYPE_NAME
	// A failed allocation in cvc5's SAT solver is the memory limit at each
	// boundary, as std::bad_alloc is, and the next call is answered. It
	// passed every boundary before and ended the process, at an operating
	// system's limit of the address space. With no memory limit set the
	// answer says that the machine ran out of memory.
	TEST_CASE("a failed allocation in cvc5's SAT solver is the memory limit") {
		budget_guard g;
		memory_limit_param = 0;
		const auto fails = []() -> result<bool> {
			throw cvc5::internal::Minisat::OutOfMemoryException{};
		};
		auto call = with_budget<node_t>(fails);
		CHECK_FALSE( call.has_value() );
		CHECK( says(call.report(), "the machine ran out of memory") );
		auto step = limited_step<node_t>(fails);
		CHECK_FALSE( step.has_value() );
		CHECK( says(step.report(), "the machine ran out of memory") );
		auto build = within_limits(fails);
		CHECK_FALSE( build.has_value() );
		CHECK( says(build.report(), "the machine ran out of memory") );
		auto next = with_budget<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		REQUIRE( next.has_value() );
		CHECK( next.value() == true );
	}

	// Any other exception of no standard base still passes the boundary.
	TEST_CASE("an exception of another type passes the boundary") {
		budget_guard g;
		struct other {};
		CHECK_THROWS_AS( with_budget<node_t>([]() -> result<bool> {
			throw other{};
		}), other );
	}
#endif // TAU_EXCEPTION_TYPE_NAME
}
