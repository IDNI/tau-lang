// To view the license please visit https://github.com/IDNI/tau-lang/blob/main/LICENSE.md

// A table that changes from step to step, kept as a default row and the keys
// whose row differs from it. docs/design/tables.md has the reasons.
//
// A table of arity k over a Boolean algebra B is a Boolean function B^k -> B,
// given by its 2^k minterm coefficients: one row per key, a key being a tuple
// of k values 0 or 1. A step of a specification names a few keys and says one
// thing about every other key:
//
//   - the rows at the named keys are read and written (get, set);
//   - "every other key keeps its row" needs no operation;
//   - "every other key gets s(its row)", s one function of the step, is a
//     bulk step (bulk).
//
// A bulk step is applied to the default row only. Each stored row carries the
// number of bulk steps that had happened when it was written (its stamp), and
// is brought up to date when it is next read, by the functions that came after
// its stamp.
//
// The functions of one table come from a family that is closed under
// composition. They are kept as a tree of partial compositions: block (L, i)
// is the composition of the functions i*2^L .. (i+1)*2^L - 1 and is built when
// its last function arrives, if both its halves are there. So a bulk step
// costs one composition on average, and the functions after any stamp are
// covered by at most 2*log2(E) + 2 blocks, E being their number. The blocks
// kept are those through which the stored rows would be brought up to date
// now, and no others.
//
// Nothing in the engine includes this header yet.

#ifndef __IDNI__TAU__TABLES__STORE_H__
#define __IDNI__TAU__TABLES__STORE_H__

#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace idni::tau_lang::tables {

/// What a table needs to know about the functions of its bulk steps.
/// `compose(later, earlier)` is the function "first earlier, then later";
/// `constant(s)` holds when s forgets its argument, which lets the table drop
/// every stored row.
template <typename F, typename Row>
concept bulk_family = requires(const F& f, const typename F::fn& s,
	const Row& r)
{
	{ f.apply(s, r) } -> std::convertible_to<Row>;
	{ f.compose(s, s) } -> std::convertible_to<typename F::fn>;
	{ f.constant(s) } -> std::convertible_to<bool>;
};

/// The Boolean functions of one row over the algebra 2^w, the bits of an
/// unsigned word: s(p) = s1 & p | s0 & ~p, given by its two minterm
/// coefficients s0 = s(0) and s1 = s(1).
template <std::unsigned_integral W>
struct boolean_functions {
	struct fn { W s0, s1; };
	W apply(const fn& s, W p) const { return (s.s1 & p) | (s.s0 & ~p); }
	/// The coefficients of a composition are the values of the later
	/// function at the coefficients of the earlier one.
	fn compose(const fn& later, const fn& earlier) const {
		return { apply(later, earlier.s0), apply(later, earlier.s1) };
	}
	bool constant(const fn& s) const { return s.s0 == s.s1; }
};

/// The maps p -> a*p + b on numbers modulo 2^w (unsigned arithmetic wraps).
template <std::unsigned_integral W>
struct affine_maps {
	struct fn { W a, b; };
	W apply(const fn& s, W p) const { return static_cast<W>(s.a * p + s.b); }
	fn compose(const fn& later, const fn& earlier) const {
		return { static_cast<W>(later.a * earlier.a),
			static_cast<W>(later.a * earlier.b + later.b) };
	}
	bool constant(const fn& s) const { return s.a == 0; }
};

/// How often a table did what, for tests and measurements.
struct store_counts {
	size_t lookups = 0;      ///< calls of get
	size_t writes = 0;       ///< calls of set
	size_t applications = 0; ///< bulk functions or blocks applied to a row
	size_t compositions = 0; ///< blocks built from two smaller ones
};

/**
 * @brief A table: a default row, the keys that differ from it, and the bulk
 * steps not yet applied to the stored rows.
 *
 * A copy shares nothing with the original: a step of one changes nothing in
 * the other.
 *
 * @tparam Key    A key of the table (the k bits as a number).
 * @tparam Row    The value of one key.
 * @tparam Family The functions of the bulk steps.
 */
template <typename Key, typename Row, typename Family>
	requires bulk_family<Family, Row> && std::equality_comparable<Row>
struct store {
	using fn = typename Family::fn;

	explicit store(Row default_row, Family family = {})
		: fam_(std::move(family)), default_(std::move(default_row)) {}

	/// The row of @p key now. A stored row that is behind is brought up to
	/// date and kept so; one that has become the default row is dropped.
	Row get(const Key& key) {
		++counts_.lookups;
		auto it = rows_.find(key);
		if (it == rows_.end()) return default_;
		if (it->second.stamp < now_) {
			Row r = caught_up(it->second.row, it->second.stamp);
			leave(it->second.stamp);
			if (r == default_) { rows_.erase(it); trim(); return default_; }
			it->second = { std::move(r), now_ };
			enter(now_);
			trim();
		}
		return it->second.row;
	}

	/// Makes @p row the row of @p key. Equal to the default row, the key is
	/// not stored: size() counts the keys that differ.
	void set(const Key& key, Row row) {
		++counts_.writes;
		auto it = rows_.find(key);
		if (it != rows_.end()) leave(it->second.stamp);
		if (row == default_) {
			if (it != rows_.end()) rows_.erase(it);
		} else {
			if (it != rows_.end()) it->second = { std::move(row), now_ };
			else rows_.emplace(key, entry{ std::move(row), now_ });
			enter(now_);
		}
		trim();
	}

	/// Every row r of the table becomes s(r). The rows a step names are set
	/// after this call. One application (the default row); the stored rows
	/// are not touched.
	void bulk(const fn& s) {
		default_ = fam_.apply(s, default_);
		++counts_.applications;
		if (fam_.constant(s)) {
			// every row is the new default row: nothing is left to store,
			// and no function before this one can matter again
			rows_.clear(); live_.clear(); blocks_.clear();
			++now_;
			return;
		}
		if (rows_.empty()) { ++now_; return; } // no row is behind
		size_t level = 0;
		uint64_t i = now_;
		put(level, i, s);
		// two finished neighbours of a level make one block of the next. A
		// left neighbour that is not there (dropped, or never made because
		// no row was stored) starts before every stored row was written,
		// and then so does the larger block. The right neighbour stays for
		// the oldest stored row, which was written after the start of the
		// left one and, the right one having been made, not after its own.
		while (i % 2 == 1) {
			const fn* right = block(level, i);
			const fn* left = block(level, i - 1);
			if (!left) break;
			fn both = fam_.compose(*right, *left);
			++counts_.compositions;
			// a row that could take the left half takes the larger block
			// from now on; the right half stays for a row written inside
			// the larger block
			blocks_[level].erase(i - 1);
			if (!needed(level, i)) blocks_[level].erase(i);
			++level; i /= 2;
			put(level, i, std::move(both));
		}
		++now_;
	}

	const Row& default_row() const { return default_; }

	/// The number of stored keys. A stored row that is behind may equal
	/// the default row by now; it is counted until it is read.
	size_t size() const { return rows_.size(); }

	/// The number of bulk steps so far.
	uint64_t bulk_steps() const { return now_; }

	/// The blocks of bulk functions kept: those that bringing every stored
	/// row up to date now would apply (0 when no stored row is behind).
	size_t blocks_kept() const {
		size_t n = 0;
		for (const auto& l : blocks_) n += l.size();
		return n;
	}

	const store_counts& counts() const { return counts_; }

	/// Calls @p f(key, row) for every stored key whose row differs from the
	/// default row, each row up to date. The table is not changed, and @p f
	/// must not call get, set or bulk of this table.
	template <typename F>
	void for_each(F&& f) const {
		for (const auto& [key, e] : rows_) {
			Row r = e.stamp < now_ ? caught_up_const(e.row, e.stamp) : e.row;
			if (!(r == default_)) f(key, r);
		}
	}

private:
	// The stamp stays with each row (docs/design/tables.md).
	struct entry { Row row; uint64_t stamp; };

	Family fam_;
	Row default_;
	std::unordered_map<Key, entry> rows_;
	/// How many stored rows carry each stamp: the least one tells which
	/// bulk functions can be dropped.
	std::map<uint64_t, size_t> live_;
	/// blocks_[L][i]: the composition of the bulk functions
	/// i*2^L .. (i+1)*2^L - 1.
	std::vector<std::map<uint64_t, fn>> blocks_;
	uint64_t now_ = 0;
	store_counts counts_;

	void enter(uint64_t stamp) { ++live_[stamp]; }
	/// One stored row less carries @p stamp. With the last one go the right
	/// halves that were kept for this stamp alone.
	void leave(uint64_t stamp) {
		auto it = live_.find(stamp);
		if (it == live_.end() || --it->second > 0) return;
		live_.erase(it);
		for (size_t level = 0; level < blocks_.size(); ++level) {
			// the right half, at this level, of the block of the next
			// level that holds the stamp
			const uint64_t i = (stamp >> level) | 1;
			if (((i + 1) << level) <= now_ && !needed(level, i))
				blocks_[level].erase(i);
		}
	}

	/// Whether a stored row takes the block (level, i), i odd, although the
	/// block of the next level around it is finished: a row written after
	/// the start of that larger block and not after the start of this one.
	/// A row written earlier takes the larger block or one around it.
	bool needed(size_t level, uint64_t i) const {
		auto it = live_.upper_bound((i - 1) << level);
		return it != live_.end() && it->first <= (i << level);
	}

	const fn* block(size_t level, uint64_t i) const {
		if (level >= blocks_.size()) return nullptr;
		auto it = blocks_[level].find(i);
		return it == blocks_[level].end() ? nullptr : &it->second;
	}
	void put(size_t level, uint64_t i, fn s) {
		if (level >= blocks_.size()) blocks_.resize(level + 1);
		blocks_[level].insert_or_assign(i, std::move(s));
	}

	/// Drops the blocks that start before the oldest stamp among the stored
	/// rows: a row takes only blocks that start at or after its stamp, and
	/// every later write carries a later stamp.
	void trim() {
		const uint64_t oldest = live_.empty() ? now_ : live_.begin()->first;
		for (size_t level = 0; level < blocks_.size(); ++level) {
			auto& l = blocks_[level];
			while (!l.empty() && (l.begin()->first << level) < oldest)
				l.erase(l.begin());
		}
	}

	/// @p row as it is after the bulk functions stamp .. now - 1, taken in
	/// the largest blocks that start where the last one ended and end by
	/// now.
	template <typename Count>
	Row walk(Row row, uint64_t stamp, Count&& count) const {
		while (stamp < now_) {
			size_t level = 0;
			while (stamp % (uint64_t(2) << level) == 0
				&& stamp + (uint64_t(2) << level) <= now_) ++level;
			// these are the blocks that bulk(), leave() and trim() keep
			// for the stamp of a stored row
			const fn* b = block(level, stamp >> level);
			assert(b);
			row = fam_.apply(*b, row);
			count();
			stamp += uint64_t(1) << level;
		}
		return row;
	}
	Row caught_up(Row row, uint64_t stamp) {
		return walk(std::move(row), stamp,
			[this] { ++counts_.applications; });
	}
	Row caught_up_const(Row row, uint64_t stamp) const {
		return walk(std::move(row), stamp, [] {});
	}
};

} // namespace idni::tau_lang::tables

#endif // __IDNI__TAU__TABLES__STORE_H__
