// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

#include "test_init.h"
#include "core_deletion.h"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <optional>

namespace {
using indices = std::vector<std::size_t>;
using table = std::uint32_t;

// A monotone predicate on k bits is two monotone predicates on k-1
// bits with the false branch pointwise below the true branch.
std::vector<table> predicates(unsigned k) {
	if (!k) return {0, 1};
	auto rows = predicates(k - 1);
	std::vector<table> out;
	for (table lo : rows)
		for (table hi : rows)
			if (!(lo & ~hi)) out.push_back(lo | (hi << (1u << (k - 1))));
	return out;
}

TEST_SUITE("Ordered deletion of conflicting conjuncts") {
	TEST_CASE("every nonconstant monotone predicate on five positions") {
		const auto all = predicates(5);
		REQUIRE(all.size() == 7581);
		for (table t : all) {
			auto conflict = [t](unsigned m) { return ((t >> m) & 1u) != 0; };
			if (conflict(0) || !conflict(31)) continue;
			indices expected;
			unsigned live = 31;
			for (unsigned i = 0; i < 5; ++i) {
				unsigned rest = live ^ (1u << i);
				if (conflict(rest)) live = rest;
				else expected.push_back(i);
			}
			for (bool batch : {false, true}) {
				size_t calls = 0;
				auto got = api_detail::core_deletion(5, batch,
					[&](const indices& prefix, size_t from) -> std::optional<bool> {
						unsigned mask = 32u - (1u << from);
						for (auto i : prefix) mask |= 1u << i;
						++calls;
						return conflict(mask);
					});
				REQUIRE(got == expected);
				REQUIRE(calls <= 5 + (batch ? std::bit_width(5u) : 0));
			}
		}
	}
	TEST_CASE("an inconclusive range is retried and an inconclusive singleton stays") {
		std::vector<indices> queries;
		auto got = api_detail::core_deletion(6, true,
			[&](const indices& prefix, size_t from) -> std::optional<bool> {
				auto& part = queries.emplace_back(prefix);
				for (auto j = from; j < 6; ++j) part.push_back(j);
				if (queries.size() <= 2) return std::nullopt;
				return part.back() == 5;
			});
		REQUIRE(queries.size() == 7);
		CHECK(queries[0] == indices{5});
		CHECK(queries[1] == indices{1, 2, 3, 4, 5});
		CHECK(got == indices{0, 5});
	}
	TEST_CASE("a scattered triple exhausts the batch credits") {
		const indices core{0, 3, 6};
		for (size_t n = std::bit_ceil(core.back() + 1); n <= 4096; n *= 2) {
			size_t calls = 0;
			auto kept = api_detail::core_deletion(n, true,
				[&](const indices& prefix, size_t from) -> std::optional<bool> {
					++calls;
					return std::all_of(core.begin(), core.end(), [&](size_t i) {
						return i >= from || std::binary_search(prefix.begin(), prefix.end(), i);
					});
				});
			CHECK(kept == core);
			CHECK(calls <= n + size_t(std::countr_zero(n)) - 1);
		}
	}
	TEST_CASE("a late pair needs few checks, a dense core has bounded overhead") {
		for (bool dense : {false, true}) {
			size_t calls = 0;
			auto kept = api_detail::core_deletion(4096, true,
				[&](const indices&, size_t from) -> std::optional<bool> {
					++calls;
					return !dense && from <= 4094;
				});
			CHECK(calls <= (dense ? 4096 + std::bit_width(4096u) : 32));
			if (dense) CHECK(kept.size() == 4096);
			else CHECK(kept == indices{4094, 4095});
		}
	}
}
} // namespace
