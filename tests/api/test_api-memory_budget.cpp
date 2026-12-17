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

// Every case here moves a global cap, so each restores what it found. The
// suite runs in one process with the rest of the api tests; a leaked budget
// would make every later api call refuse.
struct budget_guard {
	size_t budget = tref_budget_param;
	size_t soft = tref_budget_soft_param;
	size_t memory = memory_limit_param;
	~budget_guard() {
		tref_budget_param = budget;
		tref_budget_soft_param = soft;
		memory_limit_param = memory;
	}
};

// Whether a message of @p rep holds @p text.
[[maybe_unused]] bool says(const report& rep, std::string_view text) {
	for (const auto& n : rep.nodes())
		if (rep.str(n.key).find(text) != std::string::npos) return true;
	return false;
}

} // namespace

TEST_SUITE("Tau API - memory budget") {

	// The shipped default has to be "no budget": a cap that shipped
	// non-zero would refuse calls in every embedder that never asked for
	// one.
	TEST_CASE("unlimited by default") {
		budget_guard g;
		auto spec = idni::options().find("tref-budget");
		REQUIRE( spec );
		CHECK( std::get<std::size_t>(spec->fallback) == 0 );
		tref_budget_param = 0;
		CHECK( tref_budget() == 0 );
		CHECK( tref_soft_mark() == 0 );
		CHECK( over_tref_budget<node_t>() == false );
		CHECK( over_tref_soft_mark<node_t>() == false );
	}

	TEST_CASE("the setter writes after the environment") {
		budget_guard g;
		setenv("TAU_TREF_BUDGET", "4096", 1);
		CHECK( idni::options().load_env("TAU_").has_value() );
		CHECK( tref_budget() == 4096 );
		tau_api::set_tref_budget(99);
		CHECK( tref_budget() == 99 );
		unsetenv("TAU_TREF_BUDGET");
	}

	TEST_CASE("garbage in the environment is an error") {
		budget_guard g;
		tref_budget_param = 0;
		setenv("TAU_TREF_BUDGET", "not-a-number", 1);
		CHECK( !idni::options().load_env("TAU_").has_value() );
		CHECK( tref_budget() == 0 );
		unsetenv("TAU_TREF_BUDGET");
	}

	// cap / 100 * pct truncates to 0 below 100, which would leave a small
	// budget never approaching itself and so never forcing a sweep.
	TEST_CASE("the soft mark is a percentage, not an integer division") {
		budget_guard g;
		tau_api::set_tref_budget(1000);
		tau_api::set_tref_budget_soft_percent(75);
		CHECK( tref_soft_mark() == 750 );
		tau_api::set_tref_budget(4);
		CHECK( tref_soft_mark() == 3 );
		tau_api::set_tref_budget(1);
		tau_api::set_tref_budget_soft_percent(100);
		CHECK( tref_soft_mark() == 1 );
	}

	TEST_CASE("an out-of-range soft percentage falls back to 75") {
		budget_guard g;
		tau_api::set_tref_budget_soft_percent(0);
		CHECK( tref_budget_soft_percent() == 75 );
		tau_api::set_tref_budget_soft_percent(101);
		CHECK( tref_budget_soft_percent() == 75 );
		tau_api::set_tref_budget_soft_percent(50);
		CHECK( tref_budget_soft_percent() == 50 );
	}

	// The point of the whole mechanism: a call that cannot start returns an
	// error rather than a value.
	TEST_CASE("a call starting over the budget is refused") {
		budget_guard g;
		tau_api::set_tref_budget(0);
		auto ok = tau_api::get_formula("x = 0");
		REQUIRE( ok.has_value() );

		// One node is a budget no session can meet.
		tau_api::set_tref_budget(1);
		auto refused = tau_api::get_formula("y = 0");
		CHECK_FALSE( refused.has_value() );
		CHECK( refused.report().has_error() );
	}

	// The rule that makes the budget predictable: permission is decided
	// once, on entry. Work that was allowed to begin is never thrown away
	// for having grown the store past the cap on its way.
	TEST_CASE("a call allowed to start keeps its value even if it overshoots") {
		budget_guard g;
		tau_api::set_tref_budget(0);
		// A cap one node above the current store: this call may start,
		// and parsing will certainly carry the store past it.
		const size_t before = tau_api::tref_count();
		tau_api::set_tref_budget(before + 1);
		auto allowed = tau_api::get_term("(p & q) | (r & s) | (t & u)");
		CHECK( allowed.has_value() );
		CHECK( tau_api::tref_count() > before + 1 );

		// ... and the overshoot is what refuses the next call.
		auto refused = tau_api::get_term("(v & w) | x");
		CHECK_FALSE( refused.has_value() );
	}

	// sat calls simplify, infer and the rest through the api, each a call
	// of its own: none of them is refused once sat was allowed to start.
	// The formula reads no stream, so no self-check runs on the verdict.
	TEST_CASE("a call allowed to start keeps the value of the calls it makes") {
		budget_guard g;
		tau_api::set_tref_budget(0);
		const size_t before = tau_api::tref_count();
		tau_api::set_tref_budget(before + 1);
		auto allowed = tau_api::sat("(ex x:sbf (x & y:sbf = 0 "
			"&& (x | z:sbf) != 0)) && y:sbf != 0");
		INFO(report_text_of(allowed));
		REQUIRE( allowed.has_value() );
		CHECK( allowed.value() );
		CHECK( tau_api::tref_count() > before + 1 );
	}

	TEST_CASE("a refusal is not a verdict: is_term and is_formula refuse") {
		budget_guard g;
		tau_api::set_tref_budget(0);
		CHECK( tau_api::is_term("x & y").value_or(false) );
		CHECK_FALSE( tau_api::is_term("x = 0").value_or(true) );
		CHECK( tau_api::is_formula("x = 0").value_or(false) );

		tau_api::set_tref_budget(1);
		auto term = tau_api::is_term("x");
		CHECK_FALSE( term.has_value() );
		CHECK( term.report().has_error() );
		auto formula = tau_api::is_formula("x = 0");
		CHECK_FALSE( formula.has_value() );
		CHECK( formula.report().has_error() );
	}

	TEST_CASE("a refusal is not a verdict: dnf refuses rather than answering") {
		budget_guard g;
		tau_api::set_tref_budget(0);
		auto fm = tau_api::get_term("(x & y) | z");
		REQUIRE( fm.has_value() );

		tau_api::set_tref_budget(1);
		auto refused = tau_api::dnf(fm.value());
		CHECK_FALSE( refused.has_value() );
	}

	// The entry check keeps no state, so a store back under its cap admits
	// the next call with nothing to reset. A sticky flag would have had to
	// be cleared by hand, and a missed clear poisons the process.
	TEST_CASE("a refusal leaves nothing behind to reset") {
		budget_guard g;
		tau_api::set_tref_budget(1);
		CHECK_FALSE( tau_api::get_formula("x = 0").has_value() );

		// A cap the store already fits under admits the very next call.
		tau_api::set_tref_budget(0);
		CHECK( tau_api::get_formula("x = 0").has_value() );
	}

	// A full bdd node table makes the value of the call unknown: the api
	// must answer with an error and no value, never a T or F, and leave
	// the process ready for the next call.
	TEST_CASE("a call that fills a bdd node table has no value") {
		budget_guard g;
		tau_api::set_tref_budget(0);
		auto r = with_budget<node_t>([] {
			bdd_node_table_exhausted = true;
			return result<bool>{}.with_value(false);
		});
		CHECK_FALSE( r.has_value() );
		CHECK( r.has_error() );
		// the error names the resource limit, never an unknown result
		CHECK( says(r.report(), "32-bit node ids") );
		CHECK_FALSE( says(r.report(), "unknown") );
		CHECK_FALSE( bdd_node_table_exhausted );
		auto next = with_budget<node_t>([] {
			return result<bool>{}.with_value(true);
		});
		REQUIRE( next.has_value() );
		CHECK( next.value() == true );
	}

	// The outer call cannot turn a nested failure into an answer: the flag
	// stays up until the outermost call has seen it.
	TEST_CASE("a nested bdd table overflow fails the outer call") {
		budget_guard g;
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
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
		tau_api::set_tref_budget(0);
		struct other {};
		CHECK_THROWS_AS( with_budget<node_t>([]() -> result<bool> {
			throw other{};
		}), other );
	}
#endif // TAU_EXCEPTION_TYPE_NAME
}
