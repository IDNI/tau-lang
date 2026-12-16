// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "backends/bdds/var_dict.h"

#include <limits>
#include <new>
#include <set>
#include <string>
#include <vector>

// The case below makes the k-th allocation from a point on fail, as a process
// at its memory limit does: every operator new of this suite's process counts
// down fail_allocation_in while it is set. Linux only, and not under the
// address sanitizer, which brings its own operator new.
#if defined(__linux__) && !defined(__EMSCRIPTEN__) \
	&& !defined(__SANITIZE_ADDRESS__)
#	define TAU_TEST_FAILING_NEW
#	if defined(__has_feature)
#		if __has_feature(address_sanitizer)
#			undef TAU_TEST_FAILING_NEW
#		endif
#	endif
#endif

#ifdef TAU_TEST_FAILING_NEW
#include <cstdlib>
#include <new>
namespace { thread_local long fail_allocation_in = 0; }
void* operator new(std::size_t n) {
	if (fail_allocation_in > 0 && --fail_allocation_in == 0)
		throw std::bad_alloc();
	if (void* p = std::malloc(n ? n : 1)) return p;
	throw std::bad_alloc();
}
#endif // TAU_TEST_FAILING_NEW

using namespace idni::tau_lang;

TEST_SUITE("var_dict") {

	TEST_CASE("round trip: name to id and back") {
		sym_t id = var_dict("BA-5-round-trip");
		auto name = var_dict(id);
		REQUIRE(name.has_value());
		CHECK(name.value() == "BA-5-round-trip");
	}

	// BA-5: var_dict(sym_t) used to return a const char* into a
	// function-local static buffer for auto-generated names (ids past the
	// end of the dict), so a second such call overwrote the first call's
	// buffer before it was read. Returning std::string by value fixes
	// this; two consecutive auto-generated-name lookups must both remain
	// valid and distinct.
	TEST_CASE("two consecutive auto-generated names do not clobber each other") {
		sym_t next = var_dict("BA-5-next-marker") + 1;
		auto first_r = var_dict(next);
		auto second_r = var_dict(next + 1);
		REQUIRE(first_r.has_value());
		REQUIRE(second_r.has_value());
		std::string first = first_r.value();
		std::string second = second_r.value();
		CHECK(first != second);
		auto next_again = var_dict(next);
		auto next_plus_1_again = var_dict(next + 1);
		REQUIRE(next_again.has_value());
		REQUIRE(next_plus_1_again.has_value());
		CHECK(next_again.value() == first);
		CHECK(next_plus_1_again.value() == second);
	}

	// A symbol is an int_t. The id of the 2^31-th name used to be cast to
	// it and wrapped negative, which reads as a negated literal. About
	// 100 GB of names reach it, so the check is made on the slot number:
	// the last slot a symbol can number gives that symbol, the next one is
	// a limit (std::bad_alloc, which the command boundary reports as a
	// memory limit) and never a negative symbol.
	TEST_CASE("a slot past the largest symbol is refused, not wrapped") {
		const size_t last = static_cast<size_t>(std::numeric_limits<sym_t>::max());
		CHECK(var_dict_symbol(1) == 1);
		CHECK(var_dict_symbol(last) == std::numeric_limits<sym_t>::max());
		CHECK_THROWS_AS(var_dict_symbol(last + 1), std::bad_alloc);
		if constexpr (sizeof(size_t) > sizeof(sym_t))
			CHECK_THROWS_AS(var_dict_symbol(last + 2), std::bad_alloc);
		// control: a name still gets the next symbol, and back
		const sym_t id = var_dict("R-var-dict-slot-control");
		CHECK(id > 0);
		auto back = var_dict(id);
		REQUIRE(back.has_value());
		CHECK(back.value() == "R-var-dict-slot-control");
	}

#ifdef TAU_TEST_FAILING_NEW
	// A name is added to the name -> id map and to the id -> name table. When
	// the second step failed for want of memory, which a command recovers
	// from, the map kept the name with an id the table did not have, and the
	// next new name got the same id: two atoms became one. Each name below
	// is added with its k-th allocation failing, for every k the addition
	// makes; afterwards every name has an id of its own, which names it.
	TEST_CASE("a failed allocation while a name is added gives no two names one id") {
		std::vector<std::string> names;
		for (long k = 1; k <= 32; ++k) {
			// longer than any short-string buffer, so each copy allocates
			const std::string name = "var-dict-failed-allocation-"
				+ std::to_string(k) + "-of-a-name-that-needs-the-heap";
			fail_allocation_in = k;
			try { var_dict(name); } catch (const std::bad_alloc&) {}
			fail_allocation_in = 0;
			names.push_back(name);
		}
		std::set<sym_t> ids;
		for (const auto& n : names) {
			CAPTURE(n);
			const sym_t id = var_dict(n);
			auto back = var_dict(id);
			REQUIRE(back.has_value());
			CHECK(back.value() == n);
			CHECK(ids.insert(id).second);
		}
	}
#endif // TAU_TEST_FAILING_NEW
}
