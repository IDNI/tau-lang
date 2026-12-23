// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// tables::store against the table it stands for. The oracle is the definition:
// one row for every key, and a bulk function applied to every row at once. It
// computes s(p) by its own two lines, not by the family's apply. It also keeps
// which keys the store holds and since which bulk step, and from that alone
// says how many functions a read applies and how many the store keeps.

#include "test_init.h"
#include "tables/store.h"

#include <bit>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <random>
#include <set>
#include <utility>
#include <vector>

using namespace idni::tau_lang::tables;

namespace {

using word = uint8_t;

// The two families, as the oracle computes them.
word boolean_value(word s0, word s1, word p) {
	return static_cast<word>((s1 & p) | (s0 & static_cast<word>(~p)));
}
word affine_value(word a, word b, word p) {
	return static_cast<word>(a * p + b);
}

struct boolean_side {
	using family = boolean_functions<word>;
	static family::fn make(word x, word y) { return { x, y }; }
	static word value(const family::fn& s, word p) {
		return boolean_value(s.s0, s.s1, p);
	}
};
struct affine_side {
	using family = affine_maps<word>;
	static family::fn make(word x, word y) { return { x, y }; }
	static word value(const family::fn& s, word p) {
		return affine_value(s.a, s.b, p);
	}
};

// The most blocks a row needs after e bulk steps: 2*floor(log2(e)) + 2.
size_t most_blocks(uint64_t e) {
	return e ? 2 * size_t(std::bit_width(e) - 1) + 2 : 0;
}

// The blocks through which a row written after `stamp` bulk steps is brought
// up to date after `now` of them, as (L, i) for the functions
// i*2^L .. (i+1)*2^L - 1: each is the largest that starts where the one
// before ended, at a multiple of its size, and ends by `now`.
using block_list = std::vector<std::pair<unsigned, uint64_t>>;
block_list blocks_of(uint64_t stamp, uint64_t now) {
	block_list r;
	while (stamp < now) {
		unsigned level = 0;
		while (stamp % (uint64_t(2) << level) == 0
			&& stamp + (uint64_t(2) << level) <= now) ++level;
		r.emplace_back(level, stamp >> level);
		stamp += uint64_t(1) << level;
	}
	return r;
}

// How many different blocks the rows with these stamps call for.
size_t blocks_called_for(const std::map<uint64_t, uint64_t>& stamps,
	uint64_t now)
{
	std::set<std::pair<unsigned, uint64_t>> all;
	for (const auto& [key, stamp] : stamps)
		for (const auto& b : blocks_of(stamp, now)) all.insert(b);
	return all.size();
}

// The most blocks a table keeps: for each size one for every stored row and
// one more.
template <typename Store>
bool few_blocks(const Store& st) {
	return st.blocks_kept()
		<= (st.size() + 1) * size_t(std::bit_width(st.bulk_steps()));
}

// A bulk function of the run: now and then a constant ("clear"), and for the
// affine maps often a small multiplier, so that information is lost.
template <typename Side>
typename Side::family::fn random_fn(std::mt19937_64& rng) {
	const word x = static_cast<word>(rng()), y = static_cast<word>(rng());
	switch (rng() % 5) {
	case 0: return Side::make(x, x);
	case 1: return Side::make(static_cast<word>(rng() % 4), y);
	default: return Side::make(x, y);
	}
}

// One run over the keys 0 .. keys-1 (listed == true: the oracle holds every
// key) or over 64-bit keys (the oracle holds the keys touched and the default).
// Returns false at the first difference.
template <typename Side>
bool run(uint64_t seed, uint64_t keys, bool listed, size_t steps, size_t m,
	bool copy_each_step)
{
	using family = typename Side::family;
	std::mt19937_64 rng(seed);
	const word d0 = static_cast<word>(rng());
	store<uint64_t, word, family> st(d0);
	std::map<uint64_t, word> oracle;
	word oracle_default = d0;
	std::vector<uint64_t> pool;
	if (listed) for (uint64_t a = 0; a < keys; ++a) oracle[a] = d0;
	else for (size_t i = 0; i < 24; ++i) pool.push_back(rng());
	auto pick = [&] {
		if (listed) return rng() % keys;
		return rng() % 4 ? pool[rng() % pool.size()] : uint64_t(rng());
	};
	auto expected = [&](uint64_t a) {
		auto it = oracle.find(a);
		return it == oracle.end() ? oracle_default : it->second;
	};
	size_t bulks = 0, eager_work = 0;
	// the keys the store holds, each with the number of bulk steps when its
	// row was last read or written: a row equal to the default row is not
	// held, and a constant function leaves none
	std::map<uint64_t, uint64_t> stamps;
	for (size_t step = 0; step < steps; ++step) {
		std::vector<uint64_t> named;
		for (size_t i = 0; i < m; ++i) named.push_back(pick());
		const auto before = st.counts();
		const unsigned kind = rng() % 10;
		// the step reads the rows at the keys it names
		for (uint64_t a : named) {
			const size_t applied = st.counts().applications;
			if (st.get(a) != expected(a)) return false;
			const auto t = stamps.find(a);
			const size_t blocks = t == stamps.end() ? 0
				: blocks_of(t->second, bulks).size();
			if (st.counts().applications - applied != blocks) return false;
			if (t != stamps.end()) {
				if (blocks > most_blocks(bulks - t->second)) return false;
				if (expected(a) == oracle_default) stamps.erase(t);
				else t->second = bulks;
			}
		}
		if (kind < 5) { // the named rows change, every other key keeps its row
			for (uint64_t a : named) {
				const word v = rng() % 3 ? static_cast<word>(rng())
					: expected(a);
				st.set(a, v); oracle[a] = v;
				if (v == oracle_default) stamps.erase(a);
				else stamps[a] = bulks;
			}
			const auto after = st.counts();
			if (after.lookups - before.lookups != m) return false;
			if (after.writes - before.writes != m) return false;
			if (after.compositions != before.compositions) return false;
		} else if (kind < 8) { // every other key gets s(its row)
			const auto s = random_fn<Side>(rng);
			eager_work += st.size() + 1;
			st.bulk(s); ++bulks;
			for (auto& [a, v] : oracle) v = Side::value(s, v);
			oracle_default = Side::value(s, oracle_default);
			if (Side::value(s, 0) == Side::value(s, 0xff)) {
				// a constant: no row and no function is left
				if (st.size() != 0 || st.blocks_kept() != 0) return false;
				stamps.clear();
			}
			for (uint64_t a : named) {
				const word v = static_cast<word>(rng());
				st.set(a, v); oracle[a] = v;
				if (v == oracle_default) stamps.erase(a);
				else stamps[a] = bulks;
			}
		}
		if (st.default_row() != oracle_default) return false;
		// the store holds the keys and keeps the blocks that follow from
		// the reads and writes so far, no more and no fewer
		if (st.size() != stamps.size()) return false;
		if (st.blocks_kept() != blocks_called_for(stamps, bulks)) return false;
		if (!few_blocks(st)) return false;
		if (copy_each_step && listed) {
			// a copy answers for every key and leaves the table as it is.
			// Each read finds the blocks that its stamp calls for, and as
			// many are kept as are called for: the blocks kept are those
			// called for, one by one
			auto copy = st;
			for (uint64_t a = 0; a < keys; ++a) {
				const size_t applied = copy.counts().applications;
				if (copy.get(a) != expected(a)) return false;
				const auto t = stamps.find(a);
				const size_t blocks = t == stamps.end() ? 0
					: blocks_of(t->second, bulks).size();
				if (copy.counts().applications - applied != blocks)
					return false;
			}
			if (st.counts().lookups != copy.counts().lookups - keys)
				return false;
		}
	}
	// one composition per bulk step at most; never more applications at
	// the reads than applying every bulk function to every stored row
	if (st.counts().compositions > bulks) return false;
	if (st.counts().applications - bulks > eager_work) return false;
	// the stored keys, without changing the table
	std::map<uint64_t, word> seen;
	st.for_each([&](uint64_t a, word v) { seen[a] = v; });
	size_t differ = 0;
	for (const auto& [a, v] : seen)
		if (v != expected(a) || v == oracle_default) return false;
	for (const auto& [a, v] : oracle) if (v != oracle_default) {
		++differ;
		if (!seen.contains(a)) return false;
	}
	if (seen.size() != differ) return false;
	for (const auto& [a, v] : oracle) if (st.get(a) != v) return false;
	// every row has been read: the keys stored are those that differ from
	// the default row, and no bulk function is kept
	return st.size() == differ && st.blocks_kept() == 0;
}

} // namespace

TEST_SUITE("tables::store") {

	TEST_CASE("the blocks between a stamp and now, as the test counts them") {
		bool right = true;
		for (uint64_t now = 0; now <= 300; ++now)
			for (uint64_t stamp = 0; stamp <= now; ++stamp)
		{
			const auto blocks = blocks_of(stamp, now);
			uint64_t at = stamp;
			for (const auto& [level, i] : blocks) {
				const uint64_t size = uint64_t(1) << level;
				// it starts where the one before ended
				if (i * size != at) right = false;
				// the block of twice the size around it does not fit
				const uint64_t around = (i / 2) * 2 * size;
				if (around >= stamp && around + 2 * size <= now)
					right = false;
				at += size;
			}
			if (at != now) right = false;
			if (blocks.size() > most_blocks(now - stamp)) right = false;
		}
		CHECK( right );
	}

	TEST_CASE("rows are those of the table listed key by key: Boolean functions") {
		for (uint64_t seed = 1; seed <= 200; ++seed) {
			CHECK( run<boolean_side>(seed, 4, true, 80, 1, seed % 4 == 0) );
			CHECK( run<boolean_side>(seed + 1000, 16, true, 120, 2, seed % 8 == 0) );
			CHECK( run<boolean_side>(seed + 2000, 8, true, 60, 3, seed % 5 == 0) );
		}
	}

	TEST_CASE("rows are those of the table listed key by key: a*p + b") {
		for (uint64_t seed = 1; seed <= 200; ++seed) {
			CHECK( run<affine_side>(seed, 4, true, 80, 1, seed % 4 == 0) );
			CHECK( run<affine_side>(seed + 1000, 16, true, 120, 2, seed % 8 == 0) );
			CHECK( run<affine_side>(seed + 2000, 8, true, 60, 3, seed % 5 == 0) );
		}
	}

	TEST_CASE("keys of 64 bits: the cost does not depend on the number of keys") {
		for (uint64_t seed = 1; seed <= 60; ++seed) {
			CHECK( run<boolean_side>(seed, 0, false, 600, 2, false) );
			CHECK( run<affine_side>(seed, 0, false, 600, 3, false) );
		}
	}

	TEST_CASE("a write after a bulk step that loses information") {
		store<uint64_t, word, boolean_functions<word>> st(0);
		st.set(1, 0b1111);
		st.bulk({ 0, 0b0011 });   // every row is masked: p & 0011
		st.set(2, 0b1100);        // no row r has r & 0011 = 1100
		CHECK( st.get(1) == 0b0011 );
		CHECK( st.get(2) == 0b1100 );
		st.bulk({ 0, 0 });        // clear
		CHECK( st.size() == 0 );
		st.set(3, 7);
		CHECK( st.get(3) == 7 );
		CHECK( st.get(1) == 0 );
		CHECK( st.get(2) == 0 );
	}

	TEST_CASE("a row equal to the default row is not stored") {
		store<uint64_t, word, affine_maps<word>> st(5);
		st.set(10, 5);
		CHECK( st.size() == 0 );
		st.set(10, 6);
		CHECK( st.size() == 1 );
		st.bulk({ 1, 1 });        // p + 1: the default becomes 6, the row 7
		CHECK( st.default_row() == 6 );
		st.set(11, 6);
		CHECK( st.size() == 1 );
		CHECK( st.get(10) == 7 );
		st.bulk({ 0, 9 });        // a constant: nothing is left to store
		CHECK( st.size() == 0 );
		CHECK( st.get(10) == 9 );
	}

	TEST_CASE("the bulk functions are kept only while a stored row is behind") {
		store<uint64_t, word, boolean_functions<word>> st(0);
		for (int i = 0; i < 100; ++i) st.bulk({ 0, 0xff }); // no row stored
		CHECK( st.blocks_kept() == 0 );
		st.set(1, 0xf0);
		for (int i = 0; i < 100; ++i) st.bulk({ 0x01, 0xfe }); // p ^ 1
		CHECK( st.blocks_kept() > 0 );
		const size_t applied = st.counts().applications;
		CHECK( st.get(1) == 0xf0 );
		CHECK( st.counts().applications - applied <= 2 * 7 + 2 );
		CHECK( st.blocks_kept() == 0 );
	}

	TEST_CASE("a row read after many bulk steps") {
		// p + 1 at every bulk step; key 0 is written first and read last
		store<uint64_t, uint64_t, affine_maps<uint64_t>> st(0);
		uint64_t steps = 0;
		st.set(0, 7);
		const std::initializer_list<uint64_t> gaps
			= { 1, 2, 3, 7, 100, 1000, 2625, 7212, 20000 };
		for (uint64_t gap : gaps) {
			st.set(gap, 5);
			for (uint64_t i = 0; i < gap; ++i) st.bulk({ 1, 1 });
			steps += gap;
			CHECK( few_blocks(st) );
			const size_t applied = st.counts().applications;
			CHECK( st.get(gap) == 5 + gap );
			CHECK( st.counts().applications - applied
				== blocks_of(steps - gap, steps).size() );
			CHECK( st.counts().applications - applied <= most_blocks(gap) );
			CHECK( few_blocks(st) );
		}
		CHECK( st.size() == 10 );
		const size_t applied = st.counts().applications;
		CHECK( st.get(0) == 7 + steps );
		CHECK( st.counts().applications - applied
			== blocks_of(0, steps).size() );
		CHECK( st.counts().applications - applied <= most_blocks(steps) );
		// the other rows were read at different steps: all but the last
		// are behind
		for (uint64_t gap : gaps)
			CHECK( st.get(gap) != st.default_row() );
		CHECK( st.blocks_kept() == 0 );
	}

	TEST_CASE("a row that is never read keeps few bulk functions") {
		store<uint64_t, word, boolean_functions<word>> st(0);
		st.set(1, 0xf0);
		for (int i = 0; i < 1 << 16; ++i) st.bulk({ 0x01, 0xfe }); // p ^ 1
		CHECK( st.blocks_kept() == 1 );     // one block of all 2^16
		for (int i = 0; i < 34465; ++i) st.bulk({ 0x01, 0xfe });
		// a row written before the first bulk step: one block for each 1
		// in the number of bulk steps
		CHECK( st.bulk_steps() == 100001 );
		CHECK( st.blocks_kept() == size_t(std::popcount(st.bulk_steps())) );
		st.set(2, 0x0f);                    // written after an odd number
		for (int i = 0; i < 4321; ++i) st.bulk({ 0x01, 0xfe });
		CHECK( few_blocks(st) );
		size_t applied = st.counts().applications;
		CHECK( st.get(1) == 0xf0 );
		CHECK( st.counts().applications - applied
			== size_t(std::popcount(st.bulk_steps())) );
		applied = st.counts().applications;
		CHECK( st.get(2) == 0x0e );
		CHECK( st.counts().applications - applied <= most_blocks(4321) );
		CHECK( st.blocks_kept() == 0 );
	}

	TEST_CASE("rows that are read often beside one that is never read") {
		// p + 1 at every bulk step. Key 0 is written first and read last;
		// the keys 1 .. 3 are read and written again every few steps, so
		// their stamps come and go.
		store<uint64_t, uint64_t, affine_maps<uint64_t>> st(0);
		const uint64_t base = 1000000;
		st.set(0, base);
		uint64_t steps = 0;
		uint64_t value[4] = { 0, 0, 0, 0 }, since[4] = { 0, 0, 0, 0 };
		bool right = true, few = true;
		for (uint64_t round = 0; round < 4000; ++round) {
			const uint64_t k = 1 + round % 3;
			if (value[k] && st.get(k) != value[k] + (steps - since[k]))
				right = false;
			value[k] = base + round; since[k] = steps;
			st.set(k, value[k]);
			for (uint64_t i = 0; i < 1 + round % 5; ++i) st.bulk({ 1, 1 });
			steps += 1 + round % 5;
			if (!few_blocks(st)) few = false;
		}
		CHECK( right );
		CHECK( few );
		CHECK( st.size() == 4 );
		const size_t applied = st.counts().applications;
		CHECK( st.get(0) == base + steps );
		CHECK( st.counts().applications - applied <= most_blocks(steps) );
	}

	TEST_CASE("a copy shares nothing with the original") {
		store<uint64_t, word, affine_maps<word>> st(0);
		st.set(1, 10);
		auto copy = st;
		copy.set(1, 20);
		copy.bulk({ 2, 0 });
		st.bulk({ 1, 3 });
		CHECK( st.get(1) == 13 );
		CHECK( copy.get(1) == 40 );
		CHECK( st.get(2) == 3 );
		CHECK( copy.get(2) == 0 );
	}
}
